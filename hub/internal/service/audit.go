package service

import (
	"context"
	"encoding/json"
	"os"
	"path/filepath"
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

func (s *AuditService) ListRecentLogs(ctx context.Context, limit int) ([]AccessLogView, error) {
	if limit <= 0 || limit > 500 {
		limit = 100
	}
	rows, err := s.pool.Query(ctx,
		`SELECT l.log_uuid, l.device_id, d.device_code, b.name, l.person_uuid, l.person_name_snap,
		        l.direction, l.event_type, l.liveness_status, l.liveness_score, l.similarity_score,
		        l.snapshot_path, l.occurred_at
		 FROM access_logs l
		 INNER JOIN devices d ON d.device_id = l.device_id
		 INNER JOIN buildings b ON b.id = d.building_id
		 ORDER BY l.occurred_at DESC
		 LIMIT $1`,
		limit,
	)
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
