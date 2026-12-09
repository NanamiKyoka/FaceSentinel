package main

import (
	"context"
	"errors"
	"log"
	"net/http"
	"os"
	"os/signal"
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

func main() {
	cfg := config.Load()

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
	if cfg.JWTSecret == "facesentinel-dev-jwt-secret-change-in-prod" ||
		cfg.JWTSecret == "facesentinel-change-me-in-production" ||
		len(cfg.JWTSecret) < 16 {
		log.Printf("WARNING: HUB_JWT_SECRET is using a weak or default secret; override HUB_JWT_SECRET in production")
	}
	authSvc := service.NewAuthService(pool, cfg.JWTSecret)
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
