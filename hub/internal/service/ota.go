package service

import (
	"context"
	"crypto/ed25519"
	"crypto/rand"
	"crypto/sha256"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"time"

	"facesentinel/hub/internal/mqtt"

	"github.com/google/uuid"
	"github.com/jackc/pgx/v5/pgxpool"
)

type OtaRelease struct {
	ReleaseID            uuid.UUID `json:"release_id"`
	ArtifactType         string    `json:"artifact_type"`
	Version              string    `json:"version"`
	Arch                 string    `json:"arch"`
	MinCompatibleVersion string    `json:"min_compatible_version"`
	SizeBytes            int64     `json:"size_bytes"`
	SHA256               string    `json:"sha256"`
	Ed25519Sig           string    `json:"ed25519_sig"`
	Ed25519Pub           string    `json:"ed25519_pub"`
	CreatedAt            time.Time `json:"created_at"`
}

type OtaTaskView struct {
	TaskUUID   uuid.UUID `json:"task_uuid"`
	ReleaseID  uuid.UUID `json:"release_id"`
	Version    string    `json:"version"`
	Type       string    `json:"artifact_type"`
	DeviceID   uuid.UUID `json:"device_id"`
	DeviceCode string    `json:"device_code"`
	Status     string    `json:"status"`
	ErrorMsg   string    `json:"error_msg"`
	UpdatedAt  time.Time `json:"updated_at"`
}

type OtaManifest struct {
	ReleaseID            uuid.UUID `json:"release_id"`
	TaskUUID             uuid.UUID `json:"task_uuid,omitempty"`
	ArtifactType         string    `json:"artifact_type"`
	Version              string    `json:"version"`
	Arch                 string    `json:"arch"`
	MinCompatibleVersion string    `json:"min_compatible_version"`
	DownloadURL          string    `json:"download_url"`
	SizeBytes            int64     `json:"size_bytes"`
	SHA256               string    `json:"sha256"`
	Ed25519Sig           string    `json:"ed25519_sig"`
	Ed25519Pub           string    `json:"ed25519_pub"`
	HealthCheck          struct {
		Endpoint      string `json:"endpoint"`
		TimeoutSec    int    `json:"timeout_sec"`
		RequireEngine bool   `json:"require_engine"`
	} `json:"health_check"`
}

type OtaService struct {
	pool       *pgxpool.Pool
	mqtt       *mqtt.Client
	storageDir string
	privKey    ed25519.PrivateKey
	pubKey     ed25519.PublicKey
}

func NewOtaService(pool *pgxpool.Pool, mqttClient *mqtt.Client, storageDir string) (*OtaService, error) {
	priv, pub, err := loadOrCreateEd25519Keys(filepath.Join(storageDir, "keys"))
	if err != nil {
		return nil, err
	}
	return &OtaService{
		pool:       pool,
		mqtt:       mqttClient,
		storageDir: storageDir,
		privKey:    priv,
		pubKey:     pub,
	}, nil
}

func loadOrCreateEd25519Keys(keysDir string) (ed25519.PrivateKey, ed25519.PublicKey, error) {
	if err := os.MkdirAll(keysDir, 0o700); err != nil {
		return nil, nil, err
	}
	keyPath := filepath.Join(keysDir, "ota_ed25519.key")
	raw, err := os.ReadFile(keyPath)
	if err == nil && len(raw) == ed25519.PrivateKeySize {
		priv := ed25519.PrivateKey(raw)
		pub := priv.Public().(ed25519.PublicKey)
		return priv, pub, nil
	}
	pub, priv, err := ed25519.GenerateKey(rand.Reader)
	if err != nil {
		return nil, nil, err
	}
	if err := os.WriteFile(keyPath, priv, 0o600); err != nil {
		return nil, nil, err
	}
	return priv, pub, nil
}

func (s *OtaService) PublicKeyBase64() string {
	return base64.StdEncoding.EncodeToString(s.pubKey)
}

func (s *OtaService) CreateRelease(ctx context.Context, artifactType, version, arch, minCompat string, fileBytes []byte) (*OtaRelease, error) {
	artifactType = strings.ToUpper(strings.TrimSpace(artifactType))
	if artifactType == "" {
		artifactType = "APP"
	}
	if artifactType != "APP" && artifactType != "MODEL" && artifactType != "CFG" {
		return nil, fmt.Errorf("unsupported artifact_type: %s", artifactType)
	}
	if arch == "" {
		arch = "linux-arm64"
	}
	if minCompat == "" {
		minCompat = "0.1.0"
	}
	if len(fileBytes) == 0 {
		return nil, errors.New("empty ota artifact")
	}

	sum := sha256.Sum256(fileBytes)
	shaHex := hex.EncodeToString(sum[:])
	sig := ed25519.Sign(s.privKey, sum[:])
	sigB64 := base64.StdEncoding.EncodeToString(sig)

	otaDir := filepath.Join(s.storageDir, "ota")
	if err := os.MkdirAll(otaDir, 0o755); err != nil {
		return nil, err
	}
	relPath := filepath.ToSlash(filepath.Join("ota", fmt.Sprintf("%s-%s-%s.tar.gz", artifactType, version, arch)))
	if err := os.WriteFile(filepath.Join(s.storageDir, relPath), fileBytes, 0o644); err != nil {
		return nil, err
	}

	var rel OtaRelease
	err := s.pool.QueryRow(ctx,
		`INSERT INTO ota_releases (artifact_type, version, arch, min_compatible_version, file_path, size_bytes, sha256, ed25519_sig)
		 VALUES ($1, $2, $3, $4, $5, $6, $7, $8)
		 ON CONFLICT (artifact_type, version, arch) DO UPDATE SET
		   min_compatible_version = EXCLUDED.min_compatible_version,
		   file_path = EXCLUDED.file_path,
		   size_bytes = EXCLUDED.size_bytes,
		   sha256 = EXCLUDED.sha256,
		   ed25519_sig = EXCLUDED.ed25519_sig,
		   created_at = NOW()
		 RETURNING release_id, artifact_type, version, arch, min_compatible_version, size_bytes, sha256, ed25519_sig, created_at`,
		artifactType, version, arch, minCompat, relPath, int64(len(fileBytes)), shaHex, sigB64,
	).Scan(
		&rel.ReleaseID, &rel.ArtifactType, &rel.Version, &rel.Arch,
		&rel.MinCompatibleVersion, &rel.SizeBytes, &rel.SHA256, &rel.Ed25519Sig, &rel.CreatedAt,
	)
	if err != nil {
		return nil, err
	}
	rel.Ed25519Pub = s.PublicKeyBase64()
	return &rel, nil
}

func (s *OtaService) ListReleases(ctx context.Context) ([]OtaRelease, error) {
	rows, err := s.pool.Query(ctx,
		`SELECT release_id, artifact_type, version, arch, min_compatible_version, size_bytes, sha256, ed25519_sig, created_at
		 FROM ota_releases
		 ORDER BY created_at DESC`,
	)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	pubB64 := s.PublicKeyBase64()
	out := make([]OtaRelease, 0)
	for rows.Next() {
		var r OtaRelease
		if err := rows.Scan(
			&r.ReleaseID, &r.ArtifactType, &r.Version, &r.Arch,
			&r.MinCompatibleVersion, &r.SizeBytes, &r.SHA256, &r.Ed25519Sig, &r.CreatedAt,
		); err != nil {
			return nil, err
		}
		r.Ed25519Pub = pubB64
		out = append(out, r)
	}
	return out, rows.Err()
}

func (s *OtaService) Rollout(ctx context.Context, releaseID uuid.UUID, deviceIDs []uuid.UUID) ([]OtaTaskView, error) {
	var rel OtaRelease
	err := s.pool.QueryRow(ctx,
		`SELECT release_id, artifact_type, version FROM ota_releases WHERE release_id = $1`,
		releaseID,
	).Scan(&rel.ReleaseID, &rel.ArtifactType, &rel.Version)
	if err != nil {
		return nil, err
	}

	tasks := make([]OtaTaskView, 0, len(deviceIDs))
	for _, devID := range deviceIDs {
		var taskUUID uuid.UUID
		var status string
		var updatedAt time.Time
		err := s.pool.QueryRow(ctx,
			`INSERT INTO ota_device_tasks (release_id, device_id, status, error_msg, updated_at)
			 VALUES ($1, $2, 'PENDING', '', NOW())
			 ON CONFLICT (release_id, device_id) DO UPDATE SET
			   status = 'PENDING',
			   error_msg = '',
			   updated_at = NOW()
			 RETURNING task_uuid, status, updated_at`,
			releaseID, devID,
		).Scan(&taskUUID, &status, &updatedAt)
		if err != nil {
			return nil, err
		}

		tasks = append(tasks, OtaTaskView{
			TaskUUID:  taskUUID,
			ReleaseID: releaseID,
			Version:   rel.Version,
			Type:      rel.ArtifactType,
			DeviceID:  devID,
			Status:    status,
			UpdatedAt: updatedAt,
		})

		if s.mqtt != nil && s.mqtt.IsConnected() {
			_ = s.mqtt.PublishCommand(devID.String(), "OTA_UPGRADE", map[string]any{
				"release_id":   releaseID.String(),
				"task_uuid":    taskUUID.String(),
				"manifest_url": fmt.Sprintf("/api/v1/edge/ota/manifest/%s?task_uuid=%s", releaseID.String(), taskUUID.String()),
			}, 3600)
		}
	}
	return tasks, nil
}

func (s *OtaService) ListTasks(ctx context.Context) ([]OtaTaskView, error) {
	rows, err := s.pool.Query(ctx,
		`SELECT t.task_uuid, t.release_id, r.version, r.artifact_type, t.device_id, d.device_code, t.status, t.error_msg, t.updated_at
		 FROM ota_device_tasks t
		 INNER JOIN ota_releases r ON r.release_id = t.release_id
		 INNER JOIN devices d ON d.device_id = t.device_id
		 ORDER BY t.updated_at DESC
		 LIMIT 100`,
	)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	out := make([]OtaTaskView, 0)
	for rows.Next() {
		var tv OtaTaskView
		if err := rows.Scan(
			&tv.TaskUUID, &tv.ReleaseID, &tv.Version, &tv.Type,
			&tv.DeviceID, &tv.DeviceCode, &tv.Status, &tv.ErrorMsg, &tv.UpdatedAt,
		); err != nil {
			return nil, err
		}
		out = append(out, tv)
	}
	return out, rows.Err()
}

func (s *OtaService) GetManifest(ctx context.Context, releaseID uuid.UUID, taskUUID *uuid.UUID) (*OtaManifest, error) {
	var m OtaManifest
	err := s.pool.QueryRow(ctx,
		`SELECT release_id, artifact_type, version, arch, min_compatible_version, size_bytes, sha256, ed25519_sig
		 FROM ota_releases WHERE release_id = $1`,
		releaseID,
	).Scan(
		&m.ReleaseID, &m.ArtifactType, &m.Version, &m.Arch,
		&m.MinCompatibleVersion, &m.SizeBytes, &m.SHA256, &m.Ed25519Sig,
	)
	if err != nil {
		return nil, err
	}
	if taskUUID != nil {
		m.TaskUUID = *taskUUID
	}
	m.DownloadURL = fmt.Sprintf("/api/v1/edge/ota/files/%s", releaseID.String())
	m.Ed25519Pub = s.PublicKeyBase64()
	m.HealthCheck.Endpoint = "http://127.0.0.1:8000/api/health"
	m.HealthCheck.TimeoutSec = 30
	m.HealthCheck.RequireEngine = true
	return &m, nil
}

func (s *OtaService) GetArtifactPath(ctx context.Context, releaseID uuid.UUID) (string, error) {
	var relPath string
	err := s.pool.QueryRow(ctx, `SELECT file_path FROM ota_releases WHERE release_id = $1`, releaseID).Scan(&relPath)
	if err != nil {
		return "", err
	}
	return filepath.Join(s.storageDir, relPath), nil
}

func (s *OtaService) ReportStatus(ctx context.Context, auth DeviceAuth, taskUUID uuid.UUID, releaseID uuid.UUID, status, toVersion, errMsg string) error {
	var artifactType string
	err := s.pool.QueryRow(ctx,
		`UPDATE ota_device_tasks t
		 SET status = $1, error_msg = $2, updated_at = NOW()
		 FROM ota_releases r
		 WHERE t.release_id = r.release_id AND t.task_uuid = $3 AND t.device_id = $4
		 RETURNING r.artifact_type`,
		status, errMsg, taskUUID, auth.DeviceID,
	).Scan(&artifactType)
	if err != nil {
		return err
	}

	if status == "HEALTHY" && toVersion != "" {
		switch artifactType {
		case "APP":
			_, _ = s.pool.Exec(ctx,
				`UPDATE devices SET app_version = $1, updated_at = NOW() WHERE device_id = $2`,
				toVersion, auth.DeviceID,
			)
		case "MODEL":
			_, _ = s.pool.Exec(ctx,
				`UPDATE devices SET model_version = $1, updated_at = NOW() WHERE device_id = $2`,
				toVersion, auth.DeviceID,
			)
		default:
			_, _ = s.pool.Exec(ctx,
				`UPDATE devices SET updated_at = NOW() WHERE device_id = $1`,
				auth.DeviceID,
			)
		}
	}

	if status == "ROLLED_BACK" || status == "FAILED" {
		detail, _ := json.Marshal(map[string]any{
			"artifact_type": artifactType,
			"release_id":    releaseID.String(),
			"task_uuid":     taskUUID.String(),
			"to_version":    toVersion,
			"error_msg":     errMsg,
		})
		_, _ = s.pool.Exec(ctx,
			`INSERT INTO device_alerts (alert_uuid, device_id, alert_type, severity, detail_json, occurred_at)
			 VALUES ($1, $2, 'OTA_ROLLBACK', 'CRITICAL', $3, NOW())`,
			uuid.New(), auth.DeviceID, detail,
		)
	}
	return nil
}
