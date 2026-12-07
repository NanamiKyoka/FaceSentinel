package service

import (
	"bytes"
	"context"
	"encoding/csv"
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"time"

	"github.com/google/uuid"
	"github.com/jackc/pgx/v5/pgxpool"
)

type LogBatchItem struct {
	LogUUID         uuid.UUID  `json:"log_uuid" binding:"required"`
	PersonUUID      *uuid.UUID `json:"person_uuid"`
	PersonName      string     `json:"person_name"`
	Direction       string     `json:"direction"`
	EventType       string     `json:"event_type" binding:"required"`
	LivenessStatus  string     `json:"liveness_status"`
	LivenessScore   float64    `json:"liveness_score"`
	SimilarityScore float64    `json:"similarity_score"`
	OccurredAt      int64      `json:"occurred_at" binding:"required"`
	HasSnapshot     bool       `json:"has_snapshot"`
}

type LogBatchResult struct {
	AcceptedUUIDs      []uuid.UUID       `json:"accepted_uuids"`
	SnapshotUploadURLs map[string]string `json:"snapshot_upload_urls"`
}

type AlertBatchItem struct {
	AlertUUID  uuid.UUID       `json:"alert_uuid" binding:"required"`
	AlertType  string          `json:"alert_type" binding:"required"`
	Severity   string          `json:"severity"`
	DetailJSON json.RawMessage `json:"detail_json"`
	OccurredAt int64           `json:"occurred_at" binding:"required"`
}

type AccessLogView struct {
	LogUUID         uuid.UUID  `json:"log_uuid"`
	DeviceID        uuid.UUID  `json:"device_id"`
	DeviceCode      string     `json:"device_code"`
	BuildingName    string     `json:"building_name"`
	PersonUUID      *uuid.UUID `json:"person_uuid,omitempty"`
	PersonName      string     `json:"person_name"`
	Direction       string     `json:"direction"`
	EventType       string     `json:"event_type"`
	LivenessStatus  string     `json:"liveness_status"`
	LivenessScore   float64    `json:"liveness_score"`
	SimilarityScore float64    `json:"similarity_score"`
	SnapshotPath    string     `json:"snapshot_path"`
	OccurredAt      time.Time  `json:"occurred_at"`
}

type OverviewStats struct {
	TotalDevices     int   `json:"total_devices"`
	OnlineDevices    int   `json:"online_devices"`
	PendingPairings  int   `json:"pending_pairings"`
	TotalPersons     int   `json:"total_persons"`
	TodayPassCount   int   `json:"today_pass_count"`
	TodaySpoofCount  int   `json:"today_spoof_count"`
	UnresolvedAlerts int   `json:"unresolved_alerts"`
	LatestSyncSeq    int64 `json:"latest_sync_seq"`
}

type DeviceAlertView struct {
	AlertUUID    uuid.UUID       `json:"alert_uuid"`
	DeviceID     uuid.UUID       `json:"device_id"`
	DeviceCode   string          `json:"device_code"`
	BuildingName string          `json:"building_name"`
	AlertType    string          `json:"alert_type"`
	Severity     string          `json:"severity"`
	DetailJSON   json.RawMessage `json:"detail_json"`
	Resolved     bool            `json:"resolved"`
	OccurredAt   time.Time       `json:"occurred_at"`
}

type AuditService struct {
	pool       *pgxpool.Pool
	storageDir string
}

func NewAuditService(pool *pgxpool.Pool, storageDir string) *AuditService {
	return &AuditService{pool: pool, storageDir: storageDir}
}

func (s *AuditService) IngestLogsBatch(ctx context.Context, auth DeviceAuth, items []LogBatchItem) (*LogBatchResult, error) {
	accepted := make([]uuid.UUID, 0, len(items))
	uploadURLs := make(map[string]string)

	for _, item := range items {
		dir := item.Direction
		if dir == "" {
			dir = auth.Direction
		}
		if item.LivenessStatus == "" {
			item.LivenessStatus = "UNKNOWN"
		}
		occurred := time.Unix(item.OccurredAt, 0).UTC()

		_, err := s.pool.Exec(ctx,
			`INSERT INTO access_logs
			   (log_uuid, device_id, person_uuid, person_name_snap, direction, event_type, liveness_status, liveness_score, similarity_score, occurred_at)
			 VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10)
			 ON CONFLICT (log_uuid) DO NOTHING`,
			item.LogUUID, auth.DeviceID, item.PersonUUID, item.PersonName, dir,
			item.EventType, item.LivenessStatus, item.LivenessScore, item.SimilarityScore, occurred,
		)
		if err != nil {
			return nil, err
		}
		accepted = append(accepted, item.LogUUID)
		if item.HasSnapshot {
			uploadURLs[item.LogUUID.String()] = "/api/v1/edge/snapshots/" + item.LogUUID.String()
		}
	}

	return &LogBatchResult{
		AcceptedUUIDs:      accepted,
		SnapshotUploadURLs: uploadURLs,
	}, nil
}

func (s *AuditService) SaveSnapshot(ctx context.Context, auth DeviceAuth, logUUID uuid.UUID, jpegBytes []byte) (string, error) {
	dateDir := time.Now().Format("2006-01-02")
	relPath := filepath.ToSlash(filepath.Join("snapshots", dateDir, auth.DeviceID.String(), logUUID.String()+".jpg"))
	absPath := filepath.Join(s.storageDir, relPath)
	if err := os.MkdirAll(filepath.Dir(absPath), 0o755); err != nil {
		return "", err
	}
	if err := os.WriteFile(absPath, jpegBytes, 0o644); err != nil {
		return "", err
	}
	_, err := s.pool.Exec(ctx,
		`UPDATE access_logs SET snapshot_path = $1 WHERE log_uuid = $2 AND device_id = $3`,
		relPath, logUUID, auth.DeviceID,
	)
	if err != nil {
		return "", err
	}
	return relPath, nil
}

func (s *AuditService) IngestAlertsBatch(ctx context.Context, auth DeviceAuth, items []AlertBatchItem) ([]uuid.UUID, error) {
	accepted := make([]uuid.UUID, 0, len(items))
	for _, item := range items {
		sev := item.Severity
		if sev == "" {
			sev = "WARN"
		}
		detail := item.DetailJSON
		if len(detail) == 0 {
			detail = json.RawMessage(`{}`)
		}
		occurred := time.Unix(item.OccurredAt, 0).UTC()
		_, err := s.pool.Exec(ctx,
			`INSERT INTO device_alerts (alert_uuid, device_id, alert_type, severity, detail_json, occurred_at)
			 VALUES ($1, $2, $3, $4, $5, $6)
			 ON CONFLICT (alert_uuid) DO NOTHING`,
			item.AlertUUID, auth.DeviceID, item.AlertType, sev, detail, occurred,
		)
		if err != nil {
			return nil, err
		}
		accepted = append(accepted, item.AlertUUID)
	}
	return accepted, nil
}

type LogFilter struct {
	Limit     int
	DeviceID  *uuid.UUID
	EventType string
	Direction string
	Keyword   string
	Since     *time.Time
	Until     *time.Time
}

func (s *AuditService) ListRecentLogs(ctx context.Context, limit int) ([]AccessLogView, error) {
	return s.ListRecentLogsFiltered(ctx, LogFilter{Limit: limit})
}

func (s *AuditService) ListRecentLogsFiltered(ctx context.Context, f LogFilter) ([]AccessLogView, error) {
	limit := f.Limit
	if limit <= 0 || limit > 2000 {
		limit = 100
	}
	query := `SELECT l.log_uuid, l.device_id, d.device_code, b.name, l.person_uuid, l.person_name_snap,
		        l.direction, l.event_type, l.liveness_status, l.liveness_score, l.similarity_score,
		        l.snapshot_path, l.occurred_at
		 FROM access_logs l
		 INNER JOIN devices d ON d.device_id = l.device_id
		 INNER JOIN buildings b ON b.id = d.building_id
		 WHERE 1=1`
	var args []any
	idx := 1
	if f.DeviceID != nil {
		query += ` AND l.device_id = $` + strconv.Itoa(idx)
		args = append(args, *f.DeviceID)
		idx++
	}
	if et := strings.ToUpper(strings.TrimSpace(f.EventType)); et != "" {
		query += ` AND l.event_type = $` + strconv.Itoa(idx)
		args = append(args, et)
		idx++
	}
	if dir := strings.ToUpper(strings.TrimSpace(f.Direction)); dir != "" {
		query += ` AND l.direction = $` + strconv.Itoa(idx)
		args = append(args, dir)
		idx++
	}
	if kw := strings.TrimSpace(f.Keyword); kw != "" {
		query += ` AND (l.person_name_snap ILIKE $` + strconv.Itoa(idx) + ` OR d.device_code ILIKE $` + strconv.Itoa(idx) + ` OR b.name ILIKE $` + strconv.Itoa(idx) + `)`
		args = append(args, "%"+kw+"%")
		idx++
	}
	if f.Since != nil {
		query += ` AND l.occurred_at >= $` + strconv.Itoa(idx)
		args = append(args, *f.Since)
		idx++
	}
	if f.Until != nil {
		query += ` AND l.occurred_at <= $` + strconv.Itoa(idx)
		args = append(args, *f.Until)
		idx++
	}
	query += ` ORDER BY l.occurred_at DESC LIMIT $` + strconv.Itoa(idx)
	args = append(args, limit)

	rows, err := s.pool.Query(ctx, query, args...)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	out := make([]AccessLogView, 0)
	for rows.Next() {
		var v AccessLogView
		if err := rows.Scan(
			&v.LogUUID, &v.DeviceID, &v.DeviceCode, &v.BuildingName, &v.PersonUUID, &v.PersonName,
			&v.Direction, &v.EventType, &v.LivenessStatus, &v.LivenessScore, &v.SimilarityScore,
			&v.SnapshotPath, &v.OccurredAt,
		); err != nil {
			return nil, err
		}
		out = append(out, v)
	}
	return out, rows.Err()
}

func (s *AuditService) ExportLogsCSV(ctx context.Context, f LogFilter) ([]byte, error) {
	if f.Limit <= 0 {
		f.Limit = 2000
	}
	items, err := s.ListRecentLogsFiltered(ctx, f)
	if err != nil {
		return nil, err
	}
	loc := loadLocalZone()
	var buf bytes.Buffer
	buf.WriteString("\xEF\xBB\xBF")
	w := csv.NewWriter(&buf)
	_ = w.Write([]string{"发生时间", "设备编号", "所属楼栋", "人员姓名", "方向", "事件类型", "活体状态", "活体分数", "相似度"})
	for _, it := range items {
		_ = w.Write([]string{
			it.OccurredAt.In(loc).Format("2006-01-02 15:04:05"),
			it.DeviceCode,
			it.BuildingName,
			it.PersonName,
			it.Direction,
			it.EventType,
			it.LivenessStatus,
			fmt.Sprintf("%.4f", it.LivenessScore),
			fmt.Sprintf("%.4f", it.SimilarityScore),
		})
	}
	w.Flush()
	if err := w.Error(); err != nil {
		return nil, err
	}
	return buf.Bytes(), nil
}

func (s *AuditService) GetOverview(ctx context.Context) (*OverviewStats, error) {
	var st OverviewStats
	err := s.pool.QueryRow(ctx, `
		SELECT
		  (SELECT COUNT(*) FROM devices),
		  (SELECT COUNT(*) FROM devices WHERE status = 'ONLINE'),
		  (SELECT COUNT(*) FROM device_pairing_sessions WHERE status = 'PENDING' AND expires_at > NOW()),
		  (SELECT COUNT(*) FROM persons WHERE is_deleted = FALSE),
		  (SELECT COUNT(*) FROM access_logs WHERE event_type IN ('PASS', 'LATE_RETURN') AND occurred_at >= date_trunc('day', NOW())),
		  (SELECT COUNT(*) FROM access_logs WHERE event_type = 'SPOOF_BLOCKED' AND occurred_at >= date_trunc('day', NOW())),
		  (SELECT COUNT(*) FROM device_alerts WHERE resolved = FALSE),
		  (SELECT COALESCE(MAX(sync_seq), 0) FROM sync_change_log)
	`).Scan(
		&st.TotalDevices, &st.OnlineDevices, &st.PendingPairings, &st.TotalPersons,
		&st.TodayPassCount, &st.TodaySpoofCount, &st.UnresolvedAlerts, &st.LatestSyncSeq,
	)
	if err != nil {
		return nil, err
	}
	return &st, nil
}

func (s *AuditService) ListAlerts(ctx context.Context, limit int) ([]DeviceAlertView, error) {
	if limit <= 0 || limit > 500 {
		limit = 100
	}
	rows, err := s.pool.Query(ctx,
		`SELECT a.alert_uuid, a.device_id, d.device_code, b.name, a.alert_type, a.severity, a.detail_json, a.resolved, a.occurred_at
		 FROM device_alerts a
		 INNER JOIN devices d ON d.device_id = a.device_id
		 INNER JOIN buildings b ON b.id = d.building_id
		 ORDER BY a.resolved ASC, a.occurred_at DESC
		 LIMIT $1`,
		limit,
	)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	out := make([]DeviceAlertView, 0)
	for rows.Next() {
		var v DeviceAlertView
		if err := rows.Scan(
			&v.AlertUUID, &v.DeviceID, &v.DeviceCode, &v.BuildingName,
			&v.AlertType, &v.Severity, &v.DetailJSON, &v.Resolved, &v.OccurredAt,
		); err != nil {
			return nil, err
		}
		out = append(out, v)
	}
	return out, rows.Err()
}

func (s *AuditService) ResolveAlert(ctx context.Context, alertUUID uuid.UUID) error {
	_, err := s.pool.Exec(ctx, `UPDATE device_alerts SET resolved = TRUE WHERE alert_uuid = $1`, alertUUID)
	return err
}
