package main

import (
	"context"
	"crypto/rand"
	"encoding/hex"
	"errors"
	"log"
	"net/http"
	"os"
	"os/signal"
	"path/filepath"
	"strings"
	"syscall"
	"time"

	"facesentinel/hub/internal/config"
	"facesentinel/hub/internal/db"
	"facesentinel/hub/internal/extractor"
	"facesentinel/hub/internal/mqtt"
	"facesentinel/hub/internal/service"
	httptransport "facesentinel/hub/internal/transport/http"
	"facesentinel/hub/migrations"
)

func isWeakSecret(s string) bool {
	trimmed := strings.TrimSpace(s)
	if len(trimmed) < 32 {
		return true
	}
	switch trimmed {
	case "facesentinel-dev-jwt-secret-change-in-prod",
		"facesentinel-change-me-in-production",
		"replace-with-random-32-byte-secret":
		return true
	default:
		return false
	}
}

func resolveJWTSecret(cfg config.Config) string {
	if cfg.JWTSecret != "" {
		if isWeakSecret(cfg.JWTSecret) {
			if cfg.StrictSecurity {
				log.Fatalf("HUB_STRICT_SECURITY=1: HUB_JWT_SECRET must be >= 32 characters and not a placeholder")
			}
			log.Printf("WARNING: HUB_JWT_SECRET is weak (<32 chars or placeholder); override HUB_JWT_SECRET in production")
		}
		return cfg.JWTSecret
	}

	if cfg.StrictSecurity {
		log.Fatalf("HUB_STRICT_SECURITY=1: HUB_JWT_SECRET is required")
	}

	secretPath := filepath.Join(cfg.StorageDir, ".jwt_secret")
	if b, err := os.ReadFile(secretPath); err == nil {
		if s := strings.TrimSpace(string(b)); len(s) >= 32 {
			return s
		}
	}

	buf := make([]byte, 32)
	if _, err := rand.Read(buf); err != nil {
		log.Fatalf("failed to generate JWT secret: %v", err)
	}
	generated := hex.EncodeToString(buf)
	_ = os.MkdirAll(cfg.StorageDir, 0o755)
	if err := os.WriteFile(secretPath, []byte(generated+"\n"), 0o600); err != nil {
		log.Printf("WARNING: failed to persist auto-generated JWT secret to %s: %v", secretPath, err)
	}
	log.Printf("INFO: generated random JWT signing key in %s (set HUB_JWT_SECRET for fixed secret)", secretPath)
	return generated
}

func validatePasswords(cfg config.Config) {
	weakAdmin := cfg.DefaultAdminPass == "facesentinel123" || len(cfg.DefaultAdminPass) < 8
	weakGuard := cfg.DefaultGuardPass == "guard123" || len(cfg.DefaultGuardPass) < 8
	if cfg.StrictSecurity && (weakAdmin || weakGuard) {
		log.Fatalf("HUB_STRICT_SECURITY=1: HUB_ADMIN_PASS and HUB_GUARD_PASS must be >= 8 characters and not default values")
	}
	if weakAdmin || weakGuard {
		log.Printf("WARNING: default admin/guard passwords are active; override HUB_ADMIN_PASS and HUB_GUARD_PASS before public deployment")
	}
}

func main() {
	cfg := config.Load()
	validatePasswords(cfg)
	jwtSecret := resolveJWTSecret(cfg)

	ctx, cancel := context.WithTimeout(context.Background(), 15*time.Second)
	pool, err := db.ConnectAndMigrate(ctx, cfg.PostgresDSN, migrations.InitSQL, cfg.DefaultAdminUser, cfg.DefaultAdminPass)
	if err == nil {
		err = db.EnsureUserWithRole(ctx, pool, cfg.DefaultGuardUser, cfg.DefaultGuardPass, "GUARD")
	}
	cancel()
	if err != nil {
		log.Fatalf("database init failed: %v", err)
	}
	defer pool.Close()

	var mqttProxyCloser interface{ Close() error }
	if cfg.MQTTProxyListen != "" && cfg.MQTTProxyTarget != "" {
		proxyCtx, proxyCancel := context.WithCancel(context.Background())
		defer proxyCancel()
		c, err := mqtt.StartTCPProxy(proxyCtx, cfg.MQTTProxyListen, cfg.MQTTProxyTarget)
		if err != nil {
			log.Printf("warning: mqtt tcp proxy failed on %s -> %s (%v)", cfg.MQTTProxyListen, cfg.MQTTProxyTarget, err)
		} else {
			mqttProxyCloser = c
			defer mqttProxyCloser.Close()
		}
	}

	var mqttClient *mqtt.Client
	mqttClient, err = mqtt.NewClient(cfg.MQTTBroker, cfg.MQTTClientID, cfg.MQTTUsername, cfg.MQTTPassword, pool)
	if err != nil {
		log.Printf("warning: mqtt unavailable at startup (%v)", err)
	} else {
		defer mqttClient.Close()
	}

	extClient := extractor.NewClient(cfg.ExtractorURL)
	authSvc := service.NewAuthService(pool, jwtSecret)
	spaceSvc := service.NewSpaceService(pool)
	deviceSvc := service.NewDeviceService(pool, mqttClient)
	personSvc := service.NewPersonService(pool, extClient, mqttClient, cfg.StorageDir)
	syncSvc := service.NewSyncService(pool)
	auditSvc := service.NewAuditService(pool, cfg.StorageDir)
	otaSvc, err := service.NewOtaService(pool, mqttClient, cfg.StorageDir)
	if err != nil {
		log.Fatalf("ota service init failed: %v", err)
	}

	router := httptransport.NewRouter(
		pool,
		mqttClient,
		extClient,
		authSvc,
		spaceSvc,
		deviceSvc,
		personSvc,
		syncSvc,
		auditSvc,
		otaSvc,
		cfg.StorageDir,
	)

	srv := &http.Server{
		Addr:              cfg.HTTPAddr,
		Handler:           router,
		ReadHeaderTimeout: 10 * time.Second,
	}

	go func() {
		log.Printf("facesentinel-hub listening on %s", cfg.HTTPAddr)
		if err := srv.ListenAndServe(); err != nil && !errors.Is(err, http.ErrServerClosed) {
			log.Fatalf("http server error: %v", err)
		}
	}()

	sigCh := make(chan os.Signal, 1)
	signal.Notify(sigCh, syscall.SIGINT, syscall.SIGTERM)
	<-sigCh

	shutdownCtx, shutdownCancel := context.WithTimeout(context.Background(), 10*time.Second)
	defer shutdownCancel()
	_ = srv.Shutdown(shutdownCtx)
}
