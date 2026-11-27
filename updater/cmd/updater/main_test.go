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
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

func buildSignedTarGz(t *testing.T, content string) ([]byte, string, string, string) {
	t.Helper()
	var buf bytes.Buffer
	gw := gzip.NewWriter(&buf)
	tw := tar.NewWriter(gw)
	data := []byte(content)
	if err := tw.WriteHeader(&tar.Header{
		Name: "bin/facesentinel_app",
		Mode: 0o755,
		Size: int64(len(data)),
	}); err != nil {
		t.Fatal(err)
	}
	if _, err := tw.Write(data); err != nil {
		t.Fatal(err)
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
