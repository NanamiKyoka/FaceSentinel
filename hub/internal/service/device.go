package service

import (
	"context"
	"crypto/rand"
	"crypto/sha256"
	"encoding/hex"
	"errors"
	"fmt"
	"math/big"
	"strings"
	"time"

	"facesentinel/hub/internal/mqtt"

	"github.com/google/uuid"
	"github.com/jackc/pgx/v5"
	"github.com/jackc/pgx/v5/pgxpool"
)

var (
	ErrUnauthorizedDevice = errors.New("unauthorized device")
	ErrPairingInvalid     = errors.New("invalid or expired pairing code")
	ErrDeviceHasLogs      = errors.New("device has historical access logs; disable it instead")
)

type UpdateDeviceInput struct {
	Name              *string    `json:"name"`
	Direction         *string    `json:"direction"`
	BuildingID        *uuid.UUID `json:"building_id"`
	Status            *string    `json:"status"`
	LivenessThreshold *float64   `json:"liveness_threshold"`
	MatchThreshold    *float64   `json:"match_threshold"`
	CooldownSec       *int       `json:"cooldown_sec"`
}

type DeviceAuth struct {
	DeviceID   uuid.UUID
	BuildingID uuid.UUID
	ZoneID     uuid.UUID
	Direction  string
	DeviceCode string
}

type Device struct {
	DeviceID          uuid.UUID  `json:"device_id"`
	HwUID             string     `json:"hw_uid"`
	DeviceCode        string     `json:"device_code"`
	Name              string     `json:"name"`
	BuildingID        uuid.UUID  `json:"building_id"`
	BuildingName      string     `json:"building_name"`
	ZoneID            uuid.UUID  `json:"zone_id"`
	Direction         string     `json:"direction"`
	Status            string     `json:"status"`
	LastSyncSeq       int64      `json:"last_sync_seq"`
	AppVersion        string     `json:"app_version"`
	ModelVersion      string     `json:"model_version"`
	LivenessThreshold float64    `json:"liveness_threshold"`
	MatchThreshold    float64    `json:"match_threshold"`
	CooldownSec       int        `json:"cooldown_sec"`
	CPUTempC          *float64   `json:"cpu_temp_c"`
	LastIP            string     `json:"last_ip"`
	LastHeartbeatAt   *time.Time `json:"last_heartbeat_at"`
}

type PairingSession struct {
	PairingCode string    `json:"pairing_code"`
	PollToken   string    `json:"poll_token"`
	ExpiresIn   int64     `json:"expires_in"`
	ExpiresAt   time.Time `json:"expires_at"`
}

type PendingPairingView struct {
	HwUID       string    `json:"hw_uid"`
	PairingCode string    `json:"pairing_code"`
	IPAddress   string    `json:"ip_address"`
	AppVersion  string    `json:"app_version"`
	ExpiresAt   time.Time `json:"expires_at"`
	CreatedAt   time.Time `json:"created_at"`
}

type PairingStatus struct {
	Status      string              `json:"status"`
	Credentials *DeviceCredentials  `json:"credentials,omitempty"`
}

type DeviceCredentials struct {
	DeviceID    uuid.UUID `json:"device_id"`
	DeviceCode  string    `json:"device_code"`
	BuildingID  uuid.UUID `json:"building_id"`
	ZoneID      uuid.UUID `json:"zone_id"`
	Direction   string    `json:"direction"`
	DeviceToken string    `json:"device_token"`
}

type DeviceService struct {
	pool *pgxpool.Pool
	mqtt *mqtt.Client
}

func NewDeviceService(pool *pgxpool.Pool, mqttClient *mqtt.Client) *DeviceService {
	return &DeviceService{pool: pool, mqtt: mqttClient}
}

func HashToken(raw string) string {
	sum := sha256.Sum256([]byte(raw))
	return hex.EncodeToString(sum[:])
}

func randomHex(n int) (string, error) {
	b := make([]byte, n)
	if _, err := rand.Read(b); err != nil {
		return "", err
	}
	return hex.EncodeToString(b), nil
}

func randomSixDigits() (string, error) {
	n, err := rand.Int(rand.Reader, big.NewInt(900000))
	if err != nil {
		return "", err
	}
	return fmt.Sprintf("%06d", n.Int64()+100000), nil
}

func (s *DeviceService) RequestPairing(ctx context.Context, hwUID, ip, appVersion string) (*PairingSession, error) {
	code, err := randomSixDigits()
	if err != nil {
		return nil, err
	}
	pollToken, err := randomHex(24)
	if err != nil {
		return nil, err
	}
	expiresAt := time.Now().Add(10 * time.Minute)

	_, err = s.pool.Exec(ctx,
		`INSERT INTO device_pairing_sessions (hw_uid, pairing_code, poll_token, ip_address, app_version, status, device_id, issued_token, expires_at)
		 VALUES ($1, $2, $3, $4, $5, 'PENDING', NULL, '', $6)
		 ON CONFLICT (hw_uid) DO UPDATE SET
		   pairing_code = EXCLUDED.pairing_code,
		   poll_token = EXCLUDED.poll_token,
		   ip_address = EXCLUDED.ip_address,
		   app_version = EXCLUDED.app_version,
		   status = 'PENDING',
		   device_id = NULL,
		   issued_token = '',
		   expires_at = EXCLUDED.expires_at,
		   created_at = NOW()`,
		hwUID, code, pollToken, ip, appVersion, expiresAt,
	)
	if err != nil {
		return nil, err
	}

	return &PairingSession{
		PairingCode: code,
		PollToken:   pollToken,
		ExpiresIn:   600,
		ExpiresAt:   expiresAt,
	}, nil
}

func (s *DeviceService) PollPairingStatus(ctx context.Context, hwUID, pollToken string) (*PairingStatus, error) {
	var status string
	var deviceID *uuid.UUID
	var issuedToken string
	var expiresAt time.Time

	err := s.pool.QueryRow(ctx,
		`SELECT status, device_id, issued_token, expires_at
		 FROM device_pairing_sessions
		 WHERE hw_uid = $1 AND poll_token = $2`,
		hwUID, pollToken,
	).Scan(&status, &deviceID, &issuedToken, &expiresAt)
	if errors.Is(err, pgx.ErrNoRows) {
		return nil, ErrPairingInvalid
	}
	if err != nil {
		return nil, err
	}

	if status == "PENDING" && time.Now().After(expiresAt) {
		_, _ = s.pool.Exec(ctx, `UPDATE device_pairing_sessions SET status = 'EXPIRED' WHERE hw_uid = $1`, hwUID)
		return &PairingStatus{Status: "EXPIRED"}, nil
	}

	if status != "APPROVED" || deviceID == nil || issuedToken == "" {
		return &PairingStatus{Status: status}, nil
	}

	var creds DeviceCredentials
	err = s.pool.QueryRow(ctx,
		`SELECT d.device_id, d.device_code, d.building_id, b.zone_id, d.direction
		 FROM devices d
		 INNER JOIN buildings b ON b.id = d.building_id
		 WHERE d.device_id = $1`,
		*deviceID,
	).Scan(&creds.DeviceID, &creds.DeviceCode, &creds.BuildingID, &creds.ZoneID, &creds.Direction)
	if err != nil {
		return nil, err
	}
	creds.DeviceToken = issuedToken

	return &PairingStatus{
		Status:      "APPROVED",
		Credentials: &creds,
	}, nil
}

func (s *DeviceService) ApprovePairing(ctx context.Context, pairingCode, deviceCode, name string, buildingID uuid.UUID, direction string) (*Device, error) {
	if direction == "" {
		direction = "IN"
	}

	tx, err := s.pool.Begin(ctx)
	if err != nil {
		return nil, err
	}
	defer tx.Rollback(ctx)

	var hwUID, ip, appVer, status string
	var expiresAt time.Time
	err = tx.QueryRow(ctx,
		`SELECT hw_uid, ip_address, app_version, status, expires_at
		 FROM device_pairing_sessions
		 WHERE pairing_code = $1 FOR UPDATE`,
		pairingCode,
	).Scan(&hwUID, &ip, &appVer, &status, &expiresAt)
	if errors.Is(err, pgx.ErrNoRows) || status != "PENDING" || time.Now().After(expiresAt) {
		return nil, ErrPairingInvalid
	}
	if err != nil {
		return nil, err
	}

	rawToken, err := randomHex(32)
	if err != nil {
		return nil, err
	}
	tokenHash := HashToken(rawToken)

	var devID uuid.UUID
	err = tx.QueryRow(ctx,
		`INSERT INTO devices (hw_uid, device_code, name, building_id, direction, token_hash, status, app_version, last_ip)
		 VALUES ($1, $2, $3, $4, $5, $6, 'OFFLINE', $7, $8)
		 ON CONFLICT (hw_uid) DO UPDATE SET
		   device_code = EXCLUDED.device_code,
		   name = EXCLUDED.name,
		   building_id = EXCLUDED.building_id,
		   direction = EXCLUDED.direction,
		   token_hash = EXCLUDED.token_hash,
		   app_version = CASE WHEN EXCLUDED.app_version <> '' THEN EXCLUDED.app_version ELSE devices.app_version END,
		   last_ip = CASE WHEN EXCLUDED.last_ip <> '' THEN EXCLUDED.last_ip ELSE devices.last_ip END,
		   updated_at = NOW()
		 RETURNING device_id`,
		hwUID, deviceCode, name, buildingID, direction, tokenHash, appVer, ip,
	).Scan(&devID)
	if err != nil {
		return nil, err
	}

	_, err = tx.Exec(ctx,
		`UPDATE device_pairing_sessions
		 SET status = 'APPROVED', device_id = $1, issued_token = $2
		 WHERE pairing_code = $3`,
		devID, rawToken, pairingCode,
	)
	if err != nil {
		return nil, err
	}

	if err := tx.Commit(ctx); err != nil {
		return nil, err
	}

	return s.GetDevice(ctx, devID)
}

func (s *DeviceService) GetDevice(ctx context.Context, deviceID uuid.UUID) (*Device, error) {
	var d Device
	err := s.pool.QueryRow(ctx,
		`SELECT d.device_id, d.hw_uid, d.device_code, d.name, d.building_id, b.name, b.zone_id,
		        d.direction, d.status, d.last_sync_seq, d.app_version, d.model_version,
		        d.liveness_threshold, d.match_threshold, d.cooldown_sec, d.cpu_temp_c, d.last_ip, d.last_heartbeat_at
		 FROM devices d
		 INNER JOIN buildings b ON b.id = d.building_id
		 WHERE d.device_id = $1`,
		deviceID,
	).Scan(
		&d.DeviceID, &d.HwUID, &d.DeviceCode, &d.Name, &d.BuildingID, &d.BuildingName, &d.ZoneID,
		&d.Direction, &d.Status, &d.LastSyncSeq, &d.AppVersion, &d.ModelVersion,
		&d.LivenessThreshold, &d.MatchThreshold, &d.CooldownSec, &d.CPUTempC, &d.LastIP, &d.LastHeartbeatAt,
	)
	if err != nil {
		return nil, err
	}
	return &d, nil
}

func (s *DeviceService) ListPendingPairings(ctx context.Context) ([]PendingPairingView, error) {
	rows, err := s.pool.Query(ctx,
		`SELECT hw_uid, pairing_code, ip_address, app_version, expires_at, created_at
		 FROM device_pairing_sessions
		 WHERE status = 'PENDING' AND expires_at > NOW()
		 ORDER BY created_at DESC`,
	)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	out := make([]PendingPairingView, 0)
	for rows.Next() {
		var item PendingPairingView
		if err := rows.Scan(&item.HwUID, &item.PairingCode, &item.IPAddress, &item.AppVersion, &item.ExpiresAt, &item.CreatedAt); err != nil {
			return nil, err
		}
		out = append(out, item)
	}
	return out, rows.Err()
}

func (s *DeviceService) ListDevices(ctx context.Context) ([]Device, error) {
	rows, err := s.pool.Query(ctx,
		`SELECT d.device_id, d.hw_uid, d.device_code, d.name, d.building_id, b.name, b.zone_id,
		        d.direction, d.status, d.last_sync_seq, d.app_version, d.model_version,
		        d.liveness_threshold, d.match_threshold, d.cooldown_sec, d.cpu_temp_c, d.last_ip, d.last_heartbeat_at
		 FROM devices d
		 INNER JOIN buildings b ON b.id = d.building_id
		 ORDER BY d.device_code ASC`,
	)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	out := make([]Device, 0)
	for rows.Next() {
		var d Device
		if err := rows.Scan(
			&d.DeviceID, &d.HwUID, &d.DeviceCode, &d.Name, &d.BuildingID, &d.BuildingName, &d.ZoneID,
			&d.Direction, &d.Status, &d.LastSyncSeq, &d.AppVersion, &d.ModelVersion,
			&d.LivenessThreshold, &d.MatchThreshold, &d.CooldownSec, &d.CPUTempC, &d.LastIP, &d.LastHeartbeatAt,
		); err != nil {
			return nil, err
		}
		out = append(out, d)
	}
	return out, rows.Err()
}

func (s *DeviceService) AuthenticateDevice(ctx context.Context, deviceID uuid.UUID, rawToken string) (*DeviceAuth, error) {
	var auth DeviceAuth
	var tokenHash, status string
	err := s.pool.QueryRow(ctx,
		`SELECT d.device_id, d.building_id, b.zone_id, d.direction, d.device_code, d.token_hash, d.status
		 FROM devices d
		 INNER JOIN buildings b ON b.id = d.building_id
		 WHERE d.device_id = $1`,
		deviceID,
	).Scan(&auth.DeviceID, &auth.BuildingID, &auth.ZoneID, &auth.Direction, &auth.DeviceCode, &tokenHash, &status)
	if errors.Is(err, pgx.ErrNoRows) {
		return nil, ErrUnauthorizedDevice
	}
	if err != nil {
		return nil, err
	}
	if status == "DISABLED" || HashToken(rawToken) != tokenHash {
		return nil, ErrUnauthorizedDevice
	}
	return &auth, nil
}

func (s *DeviceService) SendCommand(ctx context.Context, deviceID uuid.UUID, action string, params map[string]any, ttlSec int64) error {
	var exists bool
	if err := s.pool.QueryRow(ctx, `SELECT EXISTS(SELECT 1 FROM devices WHERE device_id = $1)`, deviceID).Scan(&exists); err != nil {
		return err
	}
	if !exists {
		return pgx.ErrNoRows
	}
	if s.mqtt == nil {
		return fmt.Errorf("mqtt client unavailable")
	}
	return s.mqtt.PublishCommand(deviceID.String(), action, params, ttlSec)
}

func (s *DeviceService) UpdateDeviceConfig(ctx context.Context, deviceID uuid.UUID, in UpdateDeviceInput) (*Device, error) {
	cur, err := s.GetDevice(ctx, deviceID)
	if err != nil {
		return nil, err
	}

	name := cur.Name
	if in.Name != nil {
		name = strings.TrimSpace(*in.Name)
	}
	direction := cur.Direction
	if in.Direction != nil {
		d := strings.ToUpper(strings.TrimSpace(*in.Direction))
		if d != "IN" && d != "OUT" && d != "BOTH" {
			return nil, fmt.Errorf("invalid direction: %s", d)
		}
		direction = d
	}
	buildingID := cur.BuildingID
	if in.BuildingID != nil && *in.BuildingID != uuid.Nil {
		buildingID = *in.BuildingID
	}
	status := cur.Status
	if in.Status != nil {
		st := strings.ToUpper(strings.TrimSpace(*in.Status))
		if st != "ONLINE" && st != "OFFLINE" && st != "DISABLED" {
			return nil, fmt.Errorf("invalid status: %s", st)
		}
		status = st
	}
	liveness := cur.LivenessThreshold
	if in.LivenessThreshold != nil {
		if *in.LivenessThreshold < 0.2 || *in.LivenessThreshold > 0.95 {
			return nil, errors.New("liveness_threshold must be between 0.20 and 0.95")
		}
		liveness = *in.LivenessThreshold
	}
	match := cur.MatchThreshold
	if in.MatchThreshold != nil {
		if *in.MatchThreshold < 0.2 || *in.MatchThreshold > 0.85 {
			return nil, errors.New("match_threshold must be between 0.20 and 0.85")
		}
		match = *in.MatchThreshold
	}
	cooldown := cur.CooldownSec
	if in.CooldownSec != nil {
		if *in.CooldownSec < 1 || *in.CooldownSec > 60 {
			return nil, errors.New("cooldown_sec must be between 1 and 60")
		}
		cooldown = *in.CooldownSec
	}

	_, err = s.pool.Exec(ctx,
		`UPDATE devices
		 SET name = $1, direction = $2, building_id = $3, status = $4,
		     liveness_threshold = $5, match_threshold = $6, cooldown_sec = $7, updated_at = NOW()
		 WHERE device_id = $8`,
		name, direction, buildingID, status, liveness, match, cooldown, deviceID,
	)
	if err != nil {
		return nil, err
	}

	updated, err := s.GetDevice(ctx, deviceID)
	if err != nil {
		return nil, err
	}

	if s.mqtt != nil && s.mqtt.IsConnected() && status != "DISABLED" {
		_ = s.mqtt.PublishCommand(deviceID.String(), "UPDATE_CONFIG", map[string]any{
			"direction":          updated.Direction,
			"liveness_threshold": updated.LivenessThreshold,
			"match_threshold":    updated.MatchThreshold,
			"cooldown_sec":       updated.CooldownSec,
		}, 120)
	}
	return updated, nil
}

func (s *DeviceService) DeleteDevice(ctx context.Context, deviceID uuid.UUID) error {
	var hasLogs bool
	if err := s.pool.QueryRow(ctx, `SELECT EXISTS(SELECT 1 FROM access_logs WHERE device_id = $1)`, deviceID).Scan(&hasLogs); err != nil {
		return err
	}
	if hasLogs {
		return ErrDeviceHasLogs
	}
	_, _ = s.pool.Exec(ctx, `UPDATE device_pairing_sessions SET device_id = NULL WHERE device_id = $1`, deviceID)
	tag, err := s.pool.Exec(ctx, `DELETE FROM devices WHERE device_id = $1`, deviceID)
	if err != nil {
		return err
	}
	if tag.RowsAffected() == 0 {
		return pgx.ErrNoRows
	}
	return nil
}
