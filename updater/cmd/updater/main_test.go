package main

import (
	"archive/tar"
	"bytes"
	"compress/gzip"
	"context"
	"crypto/ed25519"
	"crypto/rand"
	"crypto/sha256"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"errors"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"sync/atomic"
	"testing"
	"time"
)

func buildSignedTarGzFiles(t *testing.T, files map[string]string) ([]byte, string, string, string) {
	t.Helper()
	var buf bytes.Buffer
	gw := gzip.NewWriter(&buf)
	tw := tar.NewWriter(gw)
	for name, content := range files {
		data := []byte(content)
		if err := tw.WriteHeader(&tar.Header{
			Name: name,
			Mode: 0o644,
			Size: int64(len(data)),
		}); err != nil {
			t.Fatal(err)
		}
		if _, err := tw.Write(data); err != nil {
			t.Fatal(err)
		}
	}
	tw.Close()
	gw.Close()

	archive := buf.Bytes()
	sum := sha256.Sum256(archive)
	pub, priv, err := ed25519.GenerateKey(rand.Reader)
	if err != nil {
		t.Fatal(err)
	}
	sig := ed25519.Sign(priv, sum[:])

	return archive,
		hex.EncodeToString(sum[:]),
		base64.StdEncoding.EncodeToString(sig),
		base64.StdEncoding.EncodeToString(pub)
}

func buildSignedTarGz(t *testing.T, content string) ([]byte, string, string, string) {
	t.Helper()
	return buildSignedTarGzFiles(t, map[string]string{"bin/facesentinel_app": content})
}

func TestVerifyAndExtractTarGz(t *testing.T) {
	archive, shaHex, sigB64, pubB64 := buildSignedTarGz(t, "binary-v1.2.0")
	dest := filepath.Join(t.TempDir(), "release")

	if err := VerifyAndExtractTarGz(archive, shaHex, sigB64, pubB64, dest); err != nil {
		t.Fatalf("expected valid verify+extract, got: %v", err)
	}
	extracted, err := os.ReadFile(filepath.Join(dest, "bin", "facesentinel_app"))
	if err != nil || string(extracted) != "binary-v1.2.0" {
		t.Fatalf("unexpected extracted content: %q err=%v", string(extracted), err)
	}

	tampered := append([]byte(nil), archive...)
	tampered[len(tampered)-1] ^= 0xff
	if err := VerifyAndExtractTarGz(tampered, shaHex, sigB64, pubB64, dest+"-bad"); err == nil {
		t.Fatalf("expected sha256 mismatch error")
	}

	badSig := base64.StdEncoding.EncodeToString(make([]byte, ed25519.SignatureSize))
	if err := VerifyAndExtractTarGz(archive, shaHex, badSig, pubB64, dest+"-badsig"); err == nil {
		t.Fatalf("expected ed25519 verification failure")
	}
}

func TestApplyManifestAutoRollbackOnUnhealthy(t *testing.T) {
	if runtime.GOOS == "windows" {
		t.Skip("symlink test requires posix symlink permissions")
	}

	baseDir := t.TempDir()
	dataDir := filepath.Join(baseDir, "data")
	_ = os.MkdirAll(dataDir, 0o755)
	prevDir := filepath.Join(baseDir, "releases", "app-0.2.0")
	_ = os.MkdirAll(filepath.Join(prevDir, "bin"), 0o755)
	currentLink := filepath.Join(baseDir, "current")
	if err := os.Symlink(prevDir, currentLink); err != nil {
		t.Fatal(err)
	}

	archive, shaHex, sigB64, pubB64 := buildSignedTarGz(t, "broken-v0.3.0")

	var reportedStatuses []string
	var srv *httptest.Server
	srv = httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		switch {
		case r.URL.Path == "/api/v1/edge/ota/manifest/rel-1":
			m := OtaManifest{
				ReleaseID:    "rel-1",
				TaskUUID:     "task-1",
				ArtifactType: "APP",
				Version:      "0.3.0",
				DownloadURL:  "/api/v1/edge/ota/files/rel-1",
				SHA256:       shaHex,
				Ed25519Sig:   sigB64,
				Ed25519Pub:   pubB64,
			}
			m.HealthCheck.Endpoint = srv.URL + "/unhealthy"
			m.HealthCheck.TimeoutSec = 2
			m.HealthCheck.RequireEngine = true
			_ = json.NewEncoder(w).Encode(m)
		case r.URL.Path == "/api/v1/edge/ota/files/rel-1":
			_, _ = w.Write(archive)
		case r.URL.Path == "/api/v1/edge/ota/report":
			var body struct {
				Status string `json:"status"`
			}
			_ = json.NewDecoder(r.Body).Decode(&body)
			reportedStatuses = append(reportedStatuses, body.Status)
			w.WriteHeader(http.StatusOK)
		case r.URL.Path == "/unhealthy":
			w.WriteHeader(http.StatusServiceUnavailable)
		}
	}))
	defer srv.Close()

	u := NewUpdater(baseDir, dataDir, "facesentinel-app")
	u.restartService = func(string) error { return nil }
	cfg := &DeviceConfig{
		DeviceID:    "dev-1",
		DeviceToken: "tok-1",
		HubURL:      srv.URL,
	}

	err := u.ApplyManifest(context.Background(), cfg, "/api/v1/edge/ota/manifest/rel-1")
	if err == nil {
		t.Fatalf("expected error on unhealthy rollout")
	}

	finalTarget, _ := os.Readlink(currentLink)
	if finalTarget != prevDir {
		t.Fatalf("expected rollback to %s, got %s", prevDir, finalTarget)
	}
	joined := strings.Join(reportedStatuses, ",")
	if !strings.Contains(joined, "ROLLED_BACK") {
		t.Fatalf("expected ROLLED_BACK report, got: %s", joined)
	}
}

func TestApplyManifestModelAndCfgRolloutAndRollback(t *testing.T) {
	if runtime.GOOS == "windows" {
		t.Skip("symlink test requires posix symlink permissions")
	}

	baseDir := t.TempDir()
	dataDir := filepath.Join(baseDir, "data")
	_ = os.MkdirAll(dataDir, 0o755)
	_ = os.WriteFile(filepath.Join(dataDir, "edge.env"), []byte("FACESENTINEL_HUB_URL=http://old:8080\n"), 0o644)
	_ = os.WriteFile(filepath.Join(dataDir, "device.json"), []byte(`{"device_id":"dev-1"}`), 0o644)

	modelsDir := filepath.Join(baseDir, "models")
	_ = os.MkdirAll(modelsDir, 0o755)
	_ = os.WriteFile(filepath.Join(modelsDir, "yunet.onnx"), []byte("old-onnx"), 0o644)

	modelArc, modelSha, modelSig, modelPub := buildSignedTarGzFiles(t, map[string]string{
		"models/yunet.onnx": "new-onnx-v2",
	})
	cfgArc, cfgSha, cfgSig, cfgPub := buildSignedTarGzFiles(t, map[string]string{
		"data/edge.env":    "FACESENTINEL_HUB_URL=http://new:8080\n",
		"data/device.json": `{"device_id":"hacked"}`,
	})

	healthy := true
	var reported []string
	var srv *httptest.Server
	srv = httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		switch r.URL.Path {
		case "/api/v1/edge/ota/manifest/model-ok":
			m := OtaManifest{
				ReleaseID:    "model-ok",
				TaskUUID:     "task-m1",
				ArtifactType: "MODEL",
				Version:      "2026.01",
				DownloadURL:  "/files/model-ok",
				SHA256:       modelSha,
				Ed25519Sig:   modelSig,
				Ed25519Pub:   modelPub,
			}
			m.HealthCheck.Endpoint = srv.URL + "/health"
			m.HealthCheck.TimeoutSec = 2
			m.HealthCheck.RequireEngine = true
			_ = json.NewEncoder(w).Encode(m)
		case "/files/model-ok":
			_, _ = w.Write(modelArc)
		case "/api/v1/edge/ota/manifest/cfg-bad":
			m := OtaManifest{
				ReleaseID:    "cfg-bad",
				TaskUUID:     "task-c1",
				ArtifactType: "CFG",
				Version:      "0.3.1",
				DownloadURL:  "/files/cfg-bad",
				SHA256:       cfgSha,
				Ed25519Sig:   cfgSig,
				Ed25519Pub:   cfgPub,
			}
			m.HealthCheck.Endpoint = srv.URL + "/health"
			m.HealthCheck.TimeoutSec = 1
			m.HealthCheck.RequireEngine = true
			_ = json.NewEncoder(w).Encode(m)
		case "/files/cfg-bad":
			_, _ = w.Write(cfgArc)
		case "/health":
			if healthy {
				_, _ = w.Write([]byte(`{"status":"ok","db_ready":true,"detector_ready":true,"recognizer_ready":true}`))
			} else {
				w.WriteHeader(http.StatusServiceUnavailable)
			}
		case "/api/v1/edge/ota/report":
			var body struct {
				Status string `json:"status"`
			}
			_ = json.NewDecoder(r.Body).Decode(&body)
			reported = append(reported, body.Status)
			w.WriteHeader(http.StatusOK)
		}
	}))
	defer srv.Close()

	u := NewUpdater(baseDir, dataDir, "facesentinel-app")
	u.restartService = func(string) error { return nil }
	cfg := &DeviceConfig{DeviceID: "dev-1", DeviceToken: "tok-1", HubURL: srv.URL}

	if err := u.ApplyManifest(context.Background(), cfg, "/api/v1/edge/ota/manifest/model-ok"); err != nil {
		t.Fatalf("expected MODEL upgrade to succeed, got: %v", err)
	}
	modelContent, err := os.ReadFile(filepath.Join(baseDir, "models", "yunet.onnx"))
	if err != nil || string(modelContent) != "new-onnx-v2" {
		t.Fatalf("expected switched model content, got %q err=%v", string(modelContent), err)
	}

	healthy = false
	if err := u.ApplyManifest(context.Background(), cfg, "/api/v1/edge/ota/manifest/cfg-bad"); err == nil {
		t.Fatalf("expected unhealthy CFG upgrade to roll back")
	}
	envContent, _ := os.ReadFile(filepath.Join(dataDir, "edge.env"))
	if string(envContent) != "FACESENTINEL_HUB_URL=http://old:8080\n" {
		t.Fatalf("expected edge.env rollback, got %q", string(envContent))
	}
	devContent, _ := os.ReadFile(filepath.Join(dataDir, "device.json"))
	if string(devContent) != `{"device_id":"dev-1"}` {
		t.Fatalf("device.json should never be overwritten by CFG OTA, got %q", string(devContent))
	}
	if !strings.Contains(strings.Join(reported, ","), "HEALTHY") || !strings.Contains(strings.Join(reported, ","), "ROLLED_BACK") {
		t.Fatalf("unexpected reports: %v", reported)
	}
}

func TestIsCompatibleArchAndDefaultHealthEndpoint(t *testing.T) {
	if !isCompatibleArch("") || !isCompatibleArch("noarch") || !isCompatibleArch("ANY") {
		t.Fatalf("expected wildcard arch values to match")
	}
	if !isCompatibleArch(runtime.GOARCH) || !isCompatibleArch(runtime.GOOS+"-"+runtime.GOARCH) {
		t.Fatalf("expected host arch %s-%s to match", runtime.GOOS, runtime.GOARCH)
	}
	if isCompatibleArch("plan9-riscv64") {
		t.Fatalf("unexpected match for foreign arch")
	}

	t.Setenv("FACESENTINEL_PORT", "8123")
	t.Setenv("FACESENTINEL_HEALTH_URL", "")
	if got := defaultHealthEndpoint(); got != "http://127.0.0.1:8123/api/health" {
		t.Fatalf("unexpected port-derived endpoint: %s", got)
	}
	t.Setenv("FACESENTINEL_HEALTH_URL", "http://127.0.0.1:9999/custom")
	if got := defaultHealthEndpoint(); got != "http://127.0.0.1:9999/custom" {
		t.Fatalf("unexpected explicit health url: %s", got)
	}
}

func TestResolveAppReleaseTarget(t *testing.T) {
	flatDir := filepath.Join(t.TempDir(), "flat")
	if err := os.MkdirAll(filepath.Join(flatDir, "bin"), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(flatDir, "bin", "facesentinel_app"), []byte("app"), 0o755); err != nil {
		t.Fatal(err)
	}
	got, err := resolveAppReleaseTarget(flatDir)
	if err != nil || got != flatDir {
		t.Fatalf("expected flat dir %s, got %s err=%v", flatDir, got, err)
	}

	nestedRoot := filepath.Join(t.TempDir(), "nested")
	nestedPkg := filepath.Join(nestedRoot, "facesentinel-edge-linux-arm64")
	if err := os.MkdirAll(filepath.Join(nestedPkg, "bin"), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(nestedPkg, "bin", "facesentinel_app"), []byte("app"), 0o755); err != nil {
		t.Fatal(err)
	}
	got, err = resolveAppReleaseTarget(nestedRoot)
	if err != nil || got != nestedPkg {
		t.Fatalf("expected nested dir %s, got %s err=%v", nestedPkg, got, err)
	}

	emptyDir := filepath.Join(t.TempDir(), "empty")
	if err := os.MkdirAll(emptyDir, 0o755); err != nil {
		t.Fatal(err)
	}
	if _, err := resolveAppReleaseTarget(emptyDir); err == nil {
		t.Fatalf("expected error for missing bin/facesentinel_app")
	}
}

func TestApplyManifestAppNestedRootAndMissingBin(t *testing.T) {
	if runtime.GOOS == "windows" {
		t.Skip("symlink test requires posix symlink permissions")
	}

	baseDir := t.TempDir()
	dataDir := filepath.Join(baseDir, "data")
	_ = os.MkdirAll(dataDir, 0o755)
	prevDir := filepath.Join(baseDir, "releases", "app-0.2.0")
	_ = os.MkdirAll(filepath.Join(prevDir, "bin"), 0o755)
	currentLink := filepath.Join(baseDir, "current")
	if err := os.Symlink(prevDir, currentLink); err != nil {
		t.Fatal(err)
	}

	nestedArc, nestedSha, nestedSig, nestedPub := buildSignedTarGzFiles(t, map[string]string{
		"facesentinel-edge-linux-arm64/bin/facesentinel_app": "app-v0.4.0",
	})
	badArc, badSha, badSig, badPub := buildSignedTarGzFiles(t, map[string]string{
		"README.txt": "missing binary",
	})

	var reported []string
	var srv *httptest.Server
	srv = httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		switch r.URL.Path {
		case "/manifest/nested":
			m := OtaManifest{
				ReleaseID:    "rel-nested",
				TaskUUID:     "task-n1",
				ArtifactType: "APP",
				Version:      "0.4.0",
				DownloadURL:  "/files/nested",
				SHA256:       nestedSha,
				Ed25519Sig:   nestedSig,
				Ed25519Pub:   nestedPub,
			}
			m.HealthCheck.Endpoint = srv.URL + "/health"
			m.HealthCheck.TimeoutSec = 2
			m.HealthCheck.RequireEngine = true
			_ = json.NewEncoder(w).Encode(m)
		case "/files/nested":
			_, _ = w.Write(nestedArc)
		case "/manifest/bad":
			m := OtaManifest{
				ReleaseID:    "rel-bad",
				TaskUUID:     "task-b1",
				ArtifactType: "APP",
				Version:      "0.4.1",
				DownloadURL:  "/files/bad",
				SHA256:       badSha,
				Ed25519Sig:   badSig,
				Ed25519Pub:   badPub,
			}
			m.HealthCheck.Endpoint = srv.URL + "/health"
			m.HealthCheck.TimeoutSec = 2
			_ = json.NewEncoder(w).Encode(m)
		case "/files/bad":
			_, _ = w.Write(badArc)
		case "/health":
			_, _ = w.Write([]byte(`{"status":"ok","db_ready":true,"detector_ready":true,"recognizer_ready":true}`))
		case "/api/v1/edge/ota/report":
			var body struct {
				Status string `json:"status"`
			}
			_ = json.NewDecoder(r.Body).Decode(&body)
			reported = append(reported, body.Status)
			w.WriteHeader(http.StatusOK)
		}
	}))
	defer srv.Close()

	u := NewUpdater(baseDir, dataDir, "facesentinel-app")
	u.restartService = func(string) error { return nil }
	cfg := &DeviceConfig{DeviceID: "dev-1", DeviceToken: "tok-1", HubURL: srv.URL}

	if err := u.ApplyManifest(context.Background(), cfg, "/manifest/nested"); err != nil {
		t.Fatalf("expected nested APP rollout to succeed, got: %v", err)
	}
	expectedTarget := filepath.Join(baseDir, "releases", "app-0.4.0", "facesentinel-edge-linux-arm64")
	finalTarget, _ := os.Readlink(currentLink)
	if finalTarget != expectedTarget {
		t.Fatalf("expected symlink %s, got %s", expectedTarget, finalTarget)
	}

	reported = nil
	if err := u.ApplyManifest(context.Background(), cfg, "/manifest/bad"); err == nil {
		t.Fatalf("expected error for missing facesentinel_app")
	}
	afterBadTarget, _ := os.Readlink(currentLink)
	if afterBadTarget != expectedTarget {
		t.Fatalf("expected current symlink unchanged (%s), got %s", expectedTarget, afterBadTarget)
	}
	if !strings.Contains(strings.Join(reported, ","), "FAILED") {
		t.Fatalf("expected FAILED report, got: %v", reported)
	}
}

func TestWatchConfigChanges(t *testing.T) {
	base := DeviceConfig{
		DeviceID:    "dev-1",
		DeviceToken: "tok-1",
		HubURL:      "http://100.96.0.105:8080",
		MQTTBroker:  "tcp://100.96.0.105:1883",
	}

	var calls atomic.Int32
	next, unpaired := watchConfigChanges(context.Background(), 5*time.Millisecond, base, func() (*DeviceConfig, error) {
		if calls.Add(1) < 3 {
			cp := base
			return &cp, nil
		}
		changed := base
		changed.DeviceID = "dev-2"
		changed.MQTTBroker = "tcp://100.96.0.106:1883"
		return &changed, nil
	})
	if unpaired || next == nil || next.DeviceID != "dev-2" {
		t.Fatalf("expected reloaded config dev-2, got next=%v unpaired=%v", next, unpaired)
	}

	next, unpaired = watchConfigChanges(context.Background(), 5*time.Millisecond, base, func() (*DeviceConfig, error) {
		return nil, errors.New("incomplete device.json")
	})
	if !unpaired || next != nil {
		t.Fatalf("expected unpaired=true on load error, got next=%v unpaired=%v", next, unpaired)
	}

	ctx, cancel := context.WithTimeout(context.Background(), 20*time.Millisecond)
	defer cancel()
	next, unpaired = watchConfigChanges(ctx, 5*time.Millisecond, base, func() (*DeviceConfig, error) {
		cp := base
		return &cp, nil
	})
	if unpaired || next != nil {
		t.Fatalf("expected nil/false on context cancel, got next=%v unpaired=%v", next, unpaired)
	}
}
