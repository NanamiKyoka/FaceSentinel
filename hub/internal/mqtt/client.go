package mqtt

import (
	"context"
	"encoding/json"
	"fmt"
	"log"
	"strings"
	"time"

	pahomqtt "github.com/eclipse/paho.mqtt.golang"
	"github.com/google/uuid"
	"github.com/jackc/pgx/v5/pgxpool"
)

type Client struct {
	raw  pahomqtt.Client
	pool *pgxpool.Pool
}

type statusPayload struct {
	Status string `json:"status"`
	Reason string `json:"reason"`
	Ts     int64  `json:"ts"`
}

type telemetryPayload struct {
	Ts               int64   `json:"ts"`
	CPUTempC         float64 `json:"cpu_temp_c"`
	LastSyncSeq      int64   `json:"last_sync_seq"`
	LoadedEmbeddings int     `json:"loaded_embeddings"`
	OutboxPending    int     `json:"outbox_pending"`
	AppVersion       string  `json:"app_version"`
	IP               string  `json:"ip"`
}

func NewClient(broker, clientID, username, password string, pool *pgxpool.Pool) (*Client, error) {
	c := &Client{pool: pool}

	opts := pahomqtt.NewClientOptions().
		AddBroker(broker).
		SetClientID(clientID).
		SetAutoReconnect(true).
		SetConnectRetry(true).
		SetConnectRetryInterval(3 * time.Second).
		SetKeepAlive(30 * time.Second).
		SetOnConnectHandler(func(mc pahomqtt.Client) {
			c.subscribeAll(mc)
		})

	if username != "" {
		opts.SetUsername(username)
		opts.SetPassword(password)
	}

	raw := pahomqtt.NewClient(opts)
	token := raw.Connect()
	if !token.WaitTimeout(5 * time.Second) {
		return nil, fmt.Errorf("mqtt connect timeout to %s", broker)
	}
	if err := token.Error(); err != nil {
		return nil, fmt.Errorf("mqtt connect to %s: %w", broker, err)
	}

	c.raw = raw
	return c, nil
}

func (c *Client) Close() {
	if c.raw != nil && c.raw.IsConnected() {
		c.raw.Disconnect(250)
	}
}

func (c *Client) IsConnected() bool {
	return c.raw != nil && c.raw.IsConnected()
}

func (c *Client) subscribeAll(mc pahomqtt.Client) {
	topics := map[string]byte{
		"campus/edge/+/status":    1,
		"campus/edge/+/telemetry": 0,
		"campus/edge/+/cmd/ack":   1,
	}
	mc.SubscribeMultiple(topics, c.handleMessage)
}

func (c *Client) handleMessage(_ pahomqtt.Client, msg pahomqtt.Message) {
	parts := strings.Split(msg.Topic(), "/")
	if len(parts) < 4 || parts[0] != "campus" || parts[1] != "edge" {
		return
	}
	deviceID, err := uuid.Parse(parts[2])
	if err != nil {
		return
	}

	ctx, cancel := context.WithTimeout(context.Background(), 3*time.Second)
	defer cancel()

	switch parts[3] {
	case "status":
		var p statusPayload
		if err := json.Unmarshal(msg.Payload(), &p); err != nil {
			return
		}
		status := "OFFLINE"
		if strings.EqualFold(p.Status, "online") {
			status = "ONLINE"
		}
		_, _ = c.pool.Exec(ctx,
			`UPDATE devices SET status = $1, updated_at = NOW() WHERE device_id = $2 AND status <> 'DISABLED'`,
			status, deviceID,
		)
		if status == "OFFLINE" && p.Reason != "" {
			detail, _ := json.Marshal(p)
			var existingAlertID uuid.UUID
			findErr := c.pool.QueryRow(ctx,
				`SELECT alert_uuid FROM device_alerts
				 WHERE device_id = $1 AND alert_type = 'OFFLINE' AND resolved = FALSE
				 ORDER BY occurred_at DESC LIMIT 1`,
				deviceID,
			).Scan(&existingAlertID)
			if findErr == nil {
				_, _ = c.pool.Exec(ctx,
					`UPDATE device_alerts SET detail_json = $1, occurred_at = NOW() WHERE alert_uuid = $2`,
					detail, existingAlertID,
				)
			} else {
				_, _ = c.pool.Exec(ctx,
					`INSERT INTO device_alerts (alert_uuid, device_id, alert_type, severity, detail_json, occurred_at)
					 VALUES ($1, $2, 'OFFLINE', 'WARN', $3, NOW())`,
					uuid.New(), deviceID, detail,
				)
			}
		}

	case "telemetry":
		var p telemetryPayload
		if err := json.Unmarshal(msg.Payload(), &p); err != nil {
			return
		}
		_, _ = c.pool.Exec(ctx,
			`UPDATE devices
			 SET status = CASE WHEN status = 'DISABLED' THEN 'DISABLED' ELSE 'ONLINE' END,
			     cpu_temp_c = $1,
			     last_sync_seq = GREATEST(last_sync_seq, $2),
			     app_version = CASE WHEN $3 <> '' THEN $3 ELSE app_version END,
			     last_ip = CASE WHEN $4 <> '' THEN $4 ELSE last_ip END,
			     last_heartbeat_at = NOW(),
			     updated_at = NOW()
			 WHERE device_id = $5`,
			p.CPUTempC, p.LastSyncSeq, p.AppVersion, p.IP, deviceID,
		)

	case "cmd":
		if len(parts) == 5 && parts[4] == "ack" {
			log.Printf("mqtt cmd ack from %s: %s", deviceID, string(msg.Payload()))
		}
	}
}

func (c *Client) PublishSyncHint(scopeType, scopeID string, latestSeq int64, reason string) error {
	if !c.IsConnected() {
		return fmt.Errorf("mqtt not connected")
	}

	var topic string
	switch scopeType {
	case "GLOBAL":
		topic = "campus/sync/global"
	case "ZONE":
		topic = fmt.Sprintf("campus/sync/zone/%s", scopeID)
	case "BUILDING":
		topic = fmt.Sprintf("campus/sync/building/%s", scopeID)
	case "DEVICE":
		return c.PublishCommand(scopeID, "FORCE_RESYNC", map[string]any{"latest_seq": latestSeq, "reason": reason}, 300)
	default:
		topic = "campus/sync/global"
	}

	payload, _ := json.Marshal(map[string]any{
		"event":      "sync_hint",
		"latest_seq": latestSeq,
		"reason":     reason,
		"ts":         time.Now().Unix(),
	})
	token := c.raw.Publish(topic, 1, false, payload)
	if !token.WaitTimeout(3 * time.Second) {
		return fmt.Errorf("mqtt publish timeout on %s", topic)
	}
	return token.Error()
}

func (c *Client) PublishCommand(deviceID, action string, params map[string]any, ttlSec int64) error {
	if !c.IsConnected() {
		return fmt.Errorf("mqtt not connected")
	}
	if ttlSec <= 0 {
		ttlSec = 30
	}
	topic := fmt.Sprintf("campus/edge/%s/cmd", deviceID)
	payload, _ := json.Marshal(map[string]any{
		"cmd_id":    "cmd-" + uuid.NewString()[:8],
		"action":    action,
		"params":    params,
		"expire_at": time.Now().Unix() + ttlSec,
	})
	token := c.raw.Publish(topic, 1, false, payload)
	if !token.WaitTimeout(3 * time.Second) {
		return fmt.Errorf("mqtt publish timeout on %s", topic)
	}
	return token.Error()
}
