package main

import (
	"archive/tar"
	"bytes"
	"compress/gzip"
	"context"
	"crypto/ed25519"
	"crypto/sha256"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"log"
	"net/http"
	"os"
	"os/exec"
	"os/signal"
	"path/filepath"
	"strings"
	"sync"
	"syscall"
	"time"

	pahomqtt "github.com/eclipse/paho.mqtt.golang"
)

type DeviceConfig struct {
	DeviceID    string `json:"device_id"`
	DeviceCode  string `json:"device_code"`
	DeviceToken string `json:"device_token"`
	HubURL      string `json:"hub_url"`
	MQTTBroker  string `json:"mqtt_broker"`
}

type OtaManifest struct {
	ReleaseID            string `json:"release_id"`
	TaskUUID             string `json:"task_uuid"`
	ArtifactType         string `json:"artifact_type"`
	Version              string `json:"version"`
	Arch                 string `json:"arch"`
	MinCompatibleVersion string `json:"min_compatible_version"`
	DownloadURL          string `json:"download_url"`
	SizeBytes            int64  `json:"size_bytes"`
	SHA256               string `json:"sha256"`
	Ed25519Sig           string `json:"ed25519_sig"`
	Ed25519Pub           string `json:"ed25519_pub"`
	HealthCheck          struct {
		Endpoint      string `json:"endpoint"`
		TimeoutSec    int    `json:"timeout_sec"`
		RequireEngine bool   `json:"require_engine"`
	} `json:"health_check"`
}

type EdgeCommand struct {
	CmdID    string         `json:"cmd_id"`
	Action   string         `json:"action"`
	Params   map[string]any `json:"params"`
	ExpireAt int64          `json:"expire_at"`
}

type Updater struct {
	baseDir        string
	dataDir        string
	serviceName    string
	httpClient     *http.Client
	restartService func(serviceName string) error
	mu             sync.Mutex
}

func NewUpdater(baseDir, dataDir, serviceName string) *Updater {
	return &Updater{
		baseDir:     baseDir,
		dataDir:     dataDir,
		serviceName: serviceName,
		httpClient:  &http.Client{Timeout: 60 * time.Second},
		restartService: func(name string) error {
			return exec.Command("systemctl", "restart", name).Run()
		},
	}
}

func (u *Updater) loadDeviceConfig() (*DeviceConfig, error) {
	raw, err := os.ReadFile(filepath.Join(u.dataDir, "device.json"))
	if err != nil {
		return nil, err
	}
	var cfg DeviceConfig
	if err := json.Unmarshal(raw, &cfg); err != nil {
		return nil, err
	}
	if cfg.DeviceID == "" || cfg.DeviceToken == "" || cfg.HubURL == "" {
		return nil, errors.New("incomplete device.json")
	}
	cfg.HubURL = strings.TrimRight(cfg.HubURL, "/")
	return &cfg, nil
}

func (u *Updater) edgeGet(cfg *DeviceConfig, path string) ([]byte, error) {
	req, err := http.NewRequest(http.MethodGet, cfg.HubURL+path, nil)
	if err != nil {
		return nil, err
	}
	req.Header.Set("Authorization", "Bearer "+cfg.DeviceToken)
	req.Header.Set("X-Device-Id", cfg.DeviceID)
	resp, err := u.httpClient.Do(req)
	if err != nil {
		return nil, err
	}
	defer resp.Body.Close()
	body, err := io.ReadAll(resp.Body)
	if err != nil {
		return nil, err
	}
	if resp.StatusCode != http.StatusOK {
		return nil, fmt.Errorf("GET %s returned %d: %s", path, resp.StatusCode, string(body))
	}
	return body, nil
}

func (u *Updater) reportStatus(cfg *DeviceConfig, taskUUID, releaseID, status, toVersion, errMsg string) {
	if taskUUID == "" {
		return
	}
	payload, _ := json.Marshal(map[string]any{
		"task_uuid":  taskUUID,
		"release_id": releaseID,
		"status":     status,
		"to_version": toVersion,
		"error_msg":  errMsg,
	})
	req, err := http.NewRequest(http.MethodPost, cfg.HubURL+"/api/v1/edge/ota/report", bytes.NewReader(payload))
	if err != nil {
		return
	}
	req.Header.Set("Authorization", "Bearer "+cfg.DeviceToken)
	req.Header.Set("X-Device-Id", cfg.DeviceID)
	req.Header.Set("Content-Type", "application/json")
	resp, err := u.httpClient.Do(req)
	if err == nil {
		resp.Body.Close()
	}
}

func VerifyAndExtractTarGz(archiveBytes []byte, expectedSHA256, sigB64, pubB64, destDir string) error {
	sum := sha256.Sum256(archiveBytes)
	actualHex := hex.EncodeToString(sum[:])
	if !strings.EqualFold(actualHex, expectedSHA256) {
		return fmt.Errorf("sha256 mismatch: expected %s got %s", expectedSHA256, actualHex)
	}

	pubBytes, err := base64.StdEncoding.DecodeString(pubB64)
	if err != nil || len(pubBytes) != ed25519.PublicKeySize {
		return errors.New("invalid ed25519 public key")
	}
	sigBytes, err := base64.StdEncoding.DecodeString(sigB64)
	if err != nil || len(sigBytes) != ed25519.SignatureSize {
		return errors.New("invalid ed25519 signature")
	}
	if !ed25519.Verify(ed25519.PublicKey(pubBytes), sum[:], sigBytes) {
		return errors.New("ed25519 signature verification failed")
	}

	if err := os.RemoveAll(destDir); err != nil {
		return err
	}
	if err := os.MkdirAll(destDir, 0o755); err != nil {
		return err
	}

	gz, err := gzip.NewReader(bytes.NewReader(archiveBytes))
	if err != nil {
		return err
	}
	defer gz.Close()

	tr := tar.NewReader(gz)
	cleanDest := filepath.Clean(destDir) + string(filepath.Separator)

	for {
		hdr, err := tr.Next()
		if errors.Is(err, io.EOF) {
			break
		}
		if err != nil {
			return err
		}
		targetPath := filepath.Clean(filepath.Join(destDir, hdr.Name))
		if !strings.HasPrefix(targetPath, cleanDest) && targetPath != filepath.Clean(destDir) {
			return fmt.Errorf("illegal path in tar: %s", hdr.Name)
		}

		switch hdr.Typeflag {
		case tar.TypeDir:
			if err := os.MkdirAll(targetPath, 0o755); err != nil {
				return err
			}
		case tar.TypeReg:
			if err := os.MkdirAll(filepath.Dir(targetPath), 0o755); err != nil {
				return err
			}
			f, err := os.OpenFile(targetPath, os.O_CREATE|os.O_WRONLY|os.O_TRUNC, os.FileMode(hdr.Mode)&0o777)
			if err != nil {
				return err
			}
			if _, err := io.Copy(f, tr); err != nil {
				f.Close()
				return err
			}
			f.Close()
		}
	}
	return nil
}

func AtomicSymlinkSwap(currentLink, newTarget string) (string, error) {
	prevTarget, _ := os.Readlink(currentLink)
	tmpLink := currentLink + ".tmp"
	_ = os.Remove(tmpLink)
	if err := os.Symlink(newTarget, tmpLink); err != nil {
		return prevTarget, err
	}
	if err := os.Rename(tmpLink, currentLink); err != nil {
		_ = os.Remove(tmpLink)
		return prevTarget, err
	}
	return prevTarget, nil
}

func WaitForHealth(ctx context.Context, client *http.Client, endpoint string, timeoutSec int, requireEngine bool) error {
	if timeoutSec <= 0 {
		timeoutSec = 30
	}
	deadline := time.Now().Add(time.Duration(timeoutSec) * time.Second)
	for time.Now().Before(deadline) {
		select {
		case <-ctx.Done():
			return ctx.Err()
		default:
		}
		resp, err := client.Get(endpoint)
		if err == nil {
			body, _ := io.ReadAll(resp.Body)
			resp.Body.Close()
			if resp.StatusCode == http.StatusOK {
				var h struct {
					Status          string `json:"status"`
					DBReady         bool   `json:"db_ready"`
					DetectorReady   bool   `json:"detector_ready"`
					RecognizerReady bool   `json:"recognizer_ready"`
				}
				if json.Unmarshal(body, &h) == nil && h.Status == "ok" && h.DBReady {
					if !requireEngine || (h.DetectorReady && h.RecognizerReady) {
						return nil
					}
				}
			}
		}
		time.Sleep(1 * time.Second)
	}
	return fmt.Errorf("health check timeout after %ds", timeoutSec)
}

func (u *Updater) ApplyManifest(ctx context.Context, cfg *DeviceConfig, manifestURL string) error {
	u.mu.Lock()
	defer u.mu.Unlock()

	rawManifest, err := u.edgeGet(cfg, manifestURL)
	if err != nil {
		return err
	}
	var m OtaManifest
	if err := json.Unmarshal(rawManifest, &m); err != nil {
		return err
	}

	u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "DOWNLOADING", m.Version, "")
	archiveBytes, err := u.edgeGet(cfg, m.DownloadURL)
	if err != nil {
		u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "FAILED", m.Version, err.Error())
		return err
	}

	u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "VERIFYING", m.Version, "")
	releaseDir := filepath.Join(u.baseDir, "releases", fmt.Sprintf("%s-%s", strings.ToLower(m.ArtifactType), m.Version))
	if err := VerifyAndExtractTarGz(archiveBytes, m.SHA256, m.Ed25519Sig, m.Ed25519Pub, releaseDir); err != nil {
		u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "FAILED", m.Version, err.Error())
		return err
	}

	currentLink := filepath.Join(u.baseDir, "current")
	prevTarget, err := AtomicSymlinkSwap(currentLink, releaseDir)
	if err != nil {
		u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "FAILED", m.Version, err.Error())
		return err
	}

	if err := u.restartService(u.serviceName); err != nil {
		if prevTarget != "" {
			_, _ = AtomicSymlinkSwap(currentLink, prevTarget)
			_ = u.restartService(u.serviceName)
		}
		u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "ROLLED_BACK", m.Version, "service restart failed: "+err.Error())
		return err
	}

	u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "APPLIED", m.Version, "")

	healthEndpoint := m.HealthCheck.Endpoint
	if healthEndpoint == "" {
		healthEndpoint = "http://127.0.0.1:8000/api/health"
	}
	if err := WaitForHealth(ctx, u.httpClient, healthEndpoint, m.HealthCheck.TimeoutSec, m.HealthCheck.RequireEngine); err != nil {
		if prevTarget != "" {
			_, _ = AtomicSymlinkSwap(currentLink, prevTarget)
			_ = u.restartService(u.serviceName)
		}
		u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "ROLLED_BACK", m.Version, err.Error())
		return err
	}

	u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "HEALTHY", m.Version, "")
	return nil
}

func envOr(k, fallback string) string {
	if v := os.Getenv(k); v != "" {
		return v
	}
	return fallback
}

func main() {
	baseDir := envOr("FACESENTINEL_BASE_DIR", "/opt/facesentinel")
	dataDir := envOr("FACESENTINEL_DATA_DIR", filepath.Join(baseDir, "data"))
	svcName := envOr("FACESENTINEL_SERVICE", "facesentinel-app")

	u := NewUpdater(baseDir, dataDir, svcName)

	var cfg *DeviceConfig
	for {
		var err error
		cfg, err = u.loadDeviceConfig()
		if err == nil {
			break
		}
		log.Printf("waiting for device pairing config (%v)...", err)
		time.Sleep(5 * time.Second)
	}

	ctx, cancel := signal.NotifyContext(context.Background(), syscall.SIGINT, syscall.SIGTERM)
	defer cancel()

	cmdTopic := fmt.Sprintf("campus/edge/%s/cmd", cfg.DeviceID)
	opts := pahomqtt.NewClientOptions().
		AddBroker(cfg.MQTTBroker).
		SetClientID("fs-updater-"+cfg.DeviceID).
		SetAutoReconnect(true).
		SetConnectRetry(true).
		SetOnConnectHandler(func(c pahomqtt.Client) {
			c.Subscribe(cmdTopic, 1, func(_ pahomqtt.Client, msg pahomqtt.Message) {
				var cmd EdgeCommand
				if json.Unmarshal(msg.Payload(), &cmd) != nil {
					return
				}
				if cmd.Action != "OTA_UPGRADE" {
					return
				}
				if cmd.ExpireAt > 0 && time.Now().Unix() > cmd.ExpireAt {
					return
				}
				manifestURL, _ := cmd.Params["manifest_url"].(string)
				if manifestURL == "" {
					return
				}
				go func() {
					if err := u.ApplyManifest(ctx, cfg, manifestURL); err != nil {
						log.Printf("ota apply failed: %v", err)
					} else {
						log.Printf("ota apply succeeded: %s", manifestURL)
					}
				}()
			})
		})

	client := pahomqtt.NewClient(opts)
	if tok := client.Connect(); tok.Wait() && tok.Error() != nil {
		log.Fatalf("mqtt connect failed: %v", tok.Error())
	}
	defer client.Disconnect(250)

	log.Printf("facesentinel-updater listening for OTA on %s", cmdTopic)
	<-ctx.Done()
}
