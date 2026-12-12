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
	"runtime"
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
	MQTTUser    string `json:"mqtt_user"`
	MQTTPass    string `json:"mqtt_pass"`
}

func (c DeviceConfig) equal(other DeviceConfig) bool {
	return c.DeviceID == other.DeviceID &&
		c.DeviceToken == other.DeviceToken &&
		c.HubURL == other.HubURL &&
		c.MQTTBroker == other.MQTTBroker &&
		c.MQTTUser == other.MQTTUser &&
		c.MQTTPass == other.MQTTPass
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

func isCompatibleArch(manifestArch string) bool {
	norm := strings.ToLower(strings.TrimSpace(manifestArch))
	if norm == "" || norm == "any" || norm == "all" || norm == "noarch" {
		return true
	}
	norm = strings.ReplaceAll(norm, "aarch64", "arm64")
	norm = strings.ReplaceAll(norm, "x86_64", "amd64")
	norm = strings.ReplaceAll(norm, "x64", "amd64")
	hostArch := runtime.GOARCH
	hostOSArch := runtime.GOOS + "-" + runtime.GOARCH
	return norm == hostArch || norm == hostOSArch
}

func defaultHealthEndpoint() string {
	if explicit := strings.TrimSpace(os.Getenv("FACESENTINEL_HEALTH_URL")); explicit != "" {
		return explicit
	}
	port := envOr("FACESENTINEL_PORT", "8000")
	return fmt.Sprintf("http://127.0.0.1:%s/api/health", port)
}

func NewUpdater(baseDir, dataDir, serviceName string) *Updater {
	return &Updater{
		baseDir:     baseDir,
		dataDir:     dataDir,
		serviceName: serviceName,
		httpClient:  &http.Client{Timeout: 60 * time.Second},
		restartService: func(name string) error {
			if customCmd := strings.TrimSpace(os.Getenv("FACESENTINEL_RESTART_CMD")); customCmd != "" {
				if runtime.GOOS == "windows" {
					return exec.Command("cmd", "/C", customCmd).Run()
				}
				return exec.Command("/bin/sh", "-c", customCmd).Run()
			}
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

func fileExists(path string) bool {
	info, err := os.Stat(path)
	return err == nil && !info.IsDir()
}

func dirExists(path string) bool {
	info, err := os.Stat(path)
	return err == nil && info.IsDir()
}

func hasOnnxFiles(dir string) bool {
	entries, err := os.ReadDir(dir)
	if err != nil {
		return false
	}
	for _, e := range entries {
		if !e.IsDir() && strings.EqualFold(filepath.Ext(e.Name()), ".onnx") {
			return true
		}
	}
	return false
}

func copyFileMode(src, dst string, mode os.FileMode) error {
	data, err := os.ReadFile(src)
	if err != nil {
		return err
	}
	if err := os.MkdirAll(filepath.Dir(dst), 0o755); err != nil {
		return err
	}
	return os.WriteFile(dst, data, mode)
}

func ensureBaselineSymlink(linkPath, fallbackDir string) (string, error) {
	info, err := os.Lstat(linkPath)
	if err == nil {
		if info.Mode()&os.ModeSymlink != 0 {
			return os.Readlink(linkPath)
		}
		if info.IsDir() {
			if err := os.MkdirAll(filepath.Dir(fallbackDir), 0o755); err != nil {
				return "", err
			}
			_ = os.RemoveAll(fallbackDir)
			if err := os.Rename(linkPath, fallbackDir); err != nil {
				return "", err
			}
			if err := os.Symlink(fallbackDir, linkPath); err != nil {
				_ = os.Rename(fallbackDir, linkPath)
				return "", err
			}
			return fallbackDir, nil
		}
	}
	return "", nil
}

type cfgBackupEntry struct {
	targetPath string
	existed    bool
	prevData   []byte
	prevMode   os.FileMode
}

func applyCfgDirectory(releaseDir, dataDir string) ([]cfgBackupEntry, error) {
	srcRoot := releaseDir
	if sub := filepath.Join(releaseDir, "data"); dirExists(sub) {
		entries, err := os.ReadDir(releaseDir)
		if err == nil && len(entries) == 1 {
			srcRoot = sub
		}
	}

	if err := os.MkdirAll(dataDir, 0o755); err != nil {
		return nil, err
	}

	var backups []cfgBackupEntry
	err := filepath.Walk(srcRoot, func(srcPath string, info os.FileInfo, walkErr error) error {
		if walkErr != nil {
			return walkErr
		}
		if info.IsDir() {
			return nil
		}
		rel, err := filepath.Rel(srcRoot, srcPath)
		if err != nil {
			return err
		}
		base := filepath.Base(rel)
		if base == "device.json" || strings.HasSuffix(base, ".db") || strings.HasSuffix(base, ".db-wal") || strings.HasSuffix(base, ".db-shm") {
			return nil
		}
		dstPath := filepath.Join(dataDir, rel)
		entry := cfgBackupEntry{targetPath: dstPath}
		if prevInfo, statErr := os.Stat(dstPath); statErr == nil && !prevInfo.IsDir() {
			if prevBytes, readErr := os.ReadFile(dstPath); readErr == nil {
				entry.existed = true
				entry.prevData = prevBytes
				entry.prevMode = prevInfo.Mode()
			}
		}
		backups = append(backups, entry)
		return copyFileMode(srcPath, dstPath, info.Mode()&0o777)
	})
	if err != nil {
		restoreCfgBackup(backups)
		return nil, err
	}
	if len(backups) == 0 {
		return nil, errors.New("cfg package contains no applicable config files")
	}
	return backups, nil
}

func restoreCfgBackup(backups []cfgBackupEntry) {
	for _, b := range backups {
		if b.existed {
			mode := b.prevMode
			if mode == 0 {
				mode = 0o644
			}
			_ = os.WriteFile(b.targetPath, b.prevData, mode)
		} else {
			_ = os.Remove(b.targetPath)
		}
	}
}

func resolveAppReleaseTarget(releaseDir string) (string, error) {
	if fileExists(filepath.Join(releaseDir, "bin", "facesentinel_app")) {
		return releaseDir, nil
	}
	entries, err := os.ReadDir(releaseDir)
	if err != nil {
		return "", err
	}
	if len(entries) == 1 && entries[0].IsDir() {
		sub := filepath.Join(releaseDir, entries[0].Name())
		if fileExists(filepath.Join(sub, "bin", "facesentinel_app")) {
			return sub, nil
		}
	}
	return "", errors.New("app package missing bin/facesentinel_app")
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

	artifactType := strings.ToUpper(strings.TrimSpace(m.ArtifactType))
	if artifactType == "" {
		artifactType = "APP"
	}
	if artifactType == "APP" && !isCompatibleArch(m.Arch) {
		err := fmt.Errorf("incompatible artifact arch %q for %s-%s", m.Arch, runtime.GOOS, runtime.GOARCH)
		u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "FAILED", m.Version, err.Error())
		return err
	}

	u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "DOWNLOADING", m.Version, "")
	archiveBytes, err := u.edgeGet(cfg, m.DownloadURL)
	if err != nil {
		u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "FAILED", m.Version, err.Error())
		return err
	}

	u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "VERIFYING", m.Version, "")
	releaseDir := filepath.Join(u.baseDir, "releases", fmt.Sprintf("%s-%s", strings.ToLower(artifactType), m.Version))
	if err := VerifyAndExtractTarGz(archiveBytes, m.SHA256, m.Ed25519Sig, m.Ed25519Pub, releaseDir); err != nil {
		u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "FAILED", m.Version, err.Error())
		return err
	}

	var rollbackFn func()
	switch artifactType {
	case "APP":
		appTarget, resolveErr := resolveAppReleaseTarget(releaseDir)
		if resolveErr != nil {
			u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "FAILED", m.Version, resolveErr.Error())
			return resolveErr
		}
		currentLink := filepath.Join(u.baseDir, "current")
		prevTarget, swapErr := AtomicSymlinkSwap(currentLink, appTarget)
		if swapErr != nil {
			u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "FAILED", m.Version, swapErr.Error())
			return swapErr
		}
		rollbackFn = func() {
			if prevTarget != "" {
				_, _ = AtomicSymlinkSwap(currentLink, prevTarget)
			}
		}

	case "MODEL":
		modelTarget := releaseDir
		if !hasOnnxFiles(releaseDir) && dirExists(filepath.Join(releaseDir, "models")) && hasOnnxFiles(filepath.Join(releaseDir, "models")) {
			modelTarget = filepath.Join(releaseDir, "models")
		}
		if !hasOnnxFiles(modelTarget) {
			err := errors.New("model package contains no .onnx weights")
			u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "FAILED", m.Version, err.Error())
			return err
		}
		modelsLink := filepath.Join(u.baseDir, "models")
		baselineDir := filepath.Join(u.baseDir, "releases", fmt.Sprintf("model-baseline-%d", time.Now().Unix()))
		if _, baseErr := ensureBaselineSymlink(modelsLink, baselineDir); baseErr != nil {
			u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "FAILED", m.Version, baseErr.Error())
			return baseErr
		}
		prevTarget, swapErr := AtomicSymlinkSwap(modelsLink, modelTarget)
		if swapErr != nil {
			u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "FAILED", m.Version, swapErr.Error())
			return swapErr
		}
		rollbackFn = func() {
			if prevTarget != "" {
				_, _ = AtomicSymlinkSwap(modelsLink, prevTarget)
			}
		}

	case "CFG":
		backups, applyErr := applyCfgDirectory(releaseDir, u.dataDir)
		if applyErr != nil {
			u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "FAILED", m.Version, applyErr.Error())
			return applyErr
		}
		cfgLink := filepath.Join(u.baseDir, "cfg_current")
		prevTarget, _ := AtomicSymlinkSwap(cfgLink, releaseDir)
		rollbackFn = func() {
			restoreCfgBackup(backups)
			if prevTarget != "" {
				_, _ = AtomicSymlinkSwap(cfgLink, prevTarget)
			}
		}

	default:
		err := fmt.Errorf("unsupported artifact_type: %s", artifactType)
		u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "FAILED", m.Version, err.Error())
		return err
	}

	if err := u.restartService(u.serviceName); err != nil {
		if rollbackFn != nil {
			rollbackFn()
			_ = u.restartService(u.serviceName)
		}
		u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "ROLLED_BACK", m.Version, "service restart failed: "+err.Error())
		return err
	}

	u.reportStatus(cfg, m.TaskUUID, m.ReleaseID, "APPLIED", m.Version, "")

	healthEndpoint := m.HealthCheck.Endpoint
	if healthEndpoint == "" {
		healthEndpoint = defaultHealthEndpoint()
	}
	if err := WaitForHealth(ctx, u.httpClient, healthEndpoint, m.HealthCheck.TimeoutSec, m.HealthCheck.RequireEngine); err != nil {
		if rollbackFn != nil {
			rollbackFn()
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

func watchConfigChanges(ctx context.Context, interval time.Duration, current DeviceConfig, loadFn func() (*DeviceConfig, error)) (*DeviceConfig, bool) {
	ticker := time.NewTicker(interval)
	defer ticker.Stop()

	for {
		select {
		case <-ctx.Done():
			return nil, false
		case <-ticker.C:
			next, err := loadFn()
			if err != nil {
				return nil, true
			}
			if next != nil && !current.equal(*next) {
				return next, false
			}
		}
	}
}

func main() {
	baseDir := envOr("FACESENTINEL_BASE_DIR", "/opt/facesentinel")
	dataDir := envOr("FACESENTINEL_DATA_DIR", filepath.Join(baseDir, "data"))
	svcName := envOr("FACESENTINEL_SERVICE", "facesentinel-app")

	u := NewUpdater(baseDir, dataDir, svcName)

	ctx, cancel := signal.NotifyContext(context.Background(), syscall.SIGINT, syscall.SIGTERM)
	defer cancel()

	var pendingCfg *DeviceConfig
	for ctx.Err() == nil {
		cfg := pendingCfg
		pendingCfg = nil
		for attempt := 0; cfg == nil; attempt++ {
			loaded, err := u.loadDeviceConfig()
			if err == nil {
				cfg = loaded
				break
			}
			if attempt == 0 || attempt%12 == 0 {
				log.Printf("waiting for device pairing config (%v)...", err)
			}
			select {
			case <-ctx.Done():
				return
			case <-time.After(5 * time.Second):
			}
		}

		cfgSnapshot := *cfg
		cmdTopic := fmt.Sprintf("campus/edge/%s/cmd", cfgSnapshot.DeviceID)
		opts := pahomqtt.NewClientOptions().
			AddBroker(cfgSnapshot.MQTTBroker).
			SetClientID("fs-updater-" + cfgSnapshot.DeviceID).
			SetAutoReconnect(true).
			SetConnectRetry(true)
		mqttUser := os.Getenv("FACESENTINEL_MQTT_USER")
		mqttPass := os.Getenv("FACESENTINEL_MQTT_PASS")
		if mqttUser == "" {
			mqttUser = cfgSnapshot.MQTTUser
			mqttPass = cfgSnapshot.MQTTPass
		}
		if mqttUser != "" {
			opts.SetUsername(mqttUser)
			opts.SetPassword(mqttPass)
		}
		opts.SetOnConnectHandler(func(c pahomqtt.Client) {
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
				go func(activeCfg DeviceConfig) {
					if err := u.ApplyManifest(ctx, &activeCfg, manifestURL); err != nil {
						log.Printf("ota apply failed: %v", err)
					} else {
						log.Printf("ota apply succeeded: %s", manifestURL)
					}
				}(cfgSnapshot)
			})
		})

		client := pahomqtt.NewClient(opts)
		tok := client.Connect()
		select {
		case <-ctx.Done():
			client.Disconnect(100)
			return
		case <-tok.Done():
			if tok.Error() != nil {
				log.Printf("mqtt initial connect warning (retrying in background): %v", tok.Error())
			}
		}

		log.Printf("facesentinel-updater listening for OTA on %s", cmdTopic)
		nextCfg, unpaired := watchConfigChanges(ctx, 5*time.Second, cfgSnapshot, u.loadDeviceConfig)
		client.Disconnect(250)

		if ctx.Err() != nil {
			return
		}
		if unpaired {
			log.Printf("device unpaired or config incomplete, returning to wait state")
			continue
		}
		if nextCfg != nil {
			log.Printf("device config changed, reloading MQTT session")
			pendingCfg = nextCfg
		}
	}
}
