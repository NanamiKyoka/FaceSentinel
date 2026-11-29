package service

import (
	"archive/zip"
	"bytes"
	"context"
	"crypto/ed25519"
	"crypto/sha256"
	"testing"
	"time"

	"github.com/golang-jwt/jwt/v5"
	"github.com/google/uuid"
)

func TestAuthServiceTokenLifecycle(t *testing.T) {
	svc := NewAuthService(nil, "unit-test-secret-32bytes-minimum")
	uid := uuid.New()
	now := time.Now()
	claims := AdminClaims{
		UserID:   uid,
		Username: "admin",
		Role:     "SUPER_ADMIN",
		RegisteredClaims: jwt.RegisteredClaims{
			IssuedAt:  jwt.NewNumericDate(now),
			ExpiresAt: jwt.NewNumericDate(now.Add(1 * time.Hour)),
		},
	}
	tok, err := jwt.NewWithClaims(jwt.SigningMethodHS256, claims).SignedString([]byte("unit-test-secret-32bytes-minimum"))
	if err != nil {
		t.Fatal(err)
	}

	parsed, err := svc.ParseToken(tok)
	if err != nil {
		t.Fatalf("expected valid token parse, got: %v", err)
	}
	if parsed.UserID != uid || parsed.Username != "admin" {
		t.Fatalf("unexpected parsed claims: %+v", parsed)
	}

	otherSvc := NewAuthService(nil, "wrong-secret")
	if _, err := otherSvc.ParseToken(tok); err == nil {
		t.Fatalf("expected signature failure on mismatched secret")
	}

	if err := svc.ChangePassword(context.Background(), uid, "oldpass123", "short"); err != ErrWeakPassword {
		t.Fatalf("expected ErrWeakPassword for short password, got: %v", err)
	}
}

func TestHashTokenDeterminism(t *testing.T) {
	h1 := HashToken("token-alpha")
	h2 := HashToken("token-alpha")
	h3 := HashToken("token-beta")
	if len(h1) != 64 || h1 != h2 || h1 == h3 {
		t.Fatalf("unexpected hash behavior: %s %s %s", h1, h2, h3)
	}
}

func TestLoadOrCreateEd25519Keys(t *testing.T) {
	dir := t.TempDir()
	priv1, pub1, err := loadOrCreateEd25519Keys(dir)
	if err != nil {
		t.Fatal(err)
	}
	priv2, pub2, err := loadOrCreateEd25519Keys(dir)
	if err != nil {
		t.Fatal(err)
	}
	if !bytes.Equal(priv1, priv2) || !bytes.Equal(pub1, pub2) {
		t.Fatalf("expected persisted keypair reload")
	}
	sum := sha256.Sum256([]byte("ota-payload"))
	sig := ed25519.Sign(priv1, sum[:])
	if !ed25519.Verify(pub2, sum[:], sig) {
		t.Fatalf("expected signature verification to pass")
	}
}

func TestBatchImportZipErrors(t *testing.T) {
	ps := &PersonService{}
	if _, err := ps.BatchImportFromZip(context.Background(), []byte("not-a-zip"), nil, nil); err == nil {
		t.Fatalf("expected invalid zip error")
	}

	var buf bytes.Buffer
	zw := zip.NewWriter(&buf)
	f, err := zw.Create("readme.txt")
	if err != nil {
		t.Fatal(err)
	}
	_, _ = f.Write([]byte("no csv here"))
	_ = zw.Close()

	if _, err := ps.BatchImportFromZip(context.Background(), buf.Bytes(), nil, nil); err == nil {
		t.Fatalf("expected missing csv error")
	}
}
