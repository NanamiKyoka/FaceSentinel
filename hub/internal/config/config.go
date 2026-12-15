package config

import (
	"os"
	"path/filepath"
	"strings"
)

type Config struct {
	HTTPAddr         string
	PostgresDSN      string
	MQTTBroker       string
	MQTTClientID     string
	MQTTUsername     string
	MQTTPassword     string
	ExtractorURL     string
	JWTSecret        string
	StrictSecurity   bool
	StorageDir       string
	DefaultAdminUser string
	DefaultAdminPass string
	DefaultGuardUser string
	DefaultGuardPass string
	MQTTProxyListen  string
	MQTTProxyTarget  string
}

func Load() Config {
	storageDir := envOr("HUB_STORAGE_DIR", filepath.Join(".", "storage"))
	return Config{
		HTTPAddr:         envOr("HUB_HTTP_ADDR", ":8080"),
		PostgresDSN:      envOr("HUB_PG_DSN", "postgres://facesentinel:facesentinel@127.0.0.1:5432/facesentinel?sslmode=disable"),
		MQTTBroker:       envOr("HUB_MQTT_BROKER", "tcp://127.0.0.1:1883"),
		MQTTClientID:     envOr("HUB_MQTT_CLIENT_ID", "facesentinel-hub"),
		MQTTUsername:     envOr("HUB_MQTT_USER", ""),
		MQTTPassword:     envOr("HUB_MQTT_PASS", ""),
		ExtractorURL:     envOr("HUB_EXTRACTOR_URL", "http://127.0.0.1:9001"),
		JWTSecret:        os.Getenv("HUB_JWT_SECRET"),
		StrictSecurity:   envBool("HUB_STRICT_SECURITY"),
		StorageDir:       storageDir,
		DefaultAdminUser: envOr("HUB_ADMIN_USER", "admin"),
		DefaultAdminPass: envOr("HUB_ADMIN_PASS", "facesentinel123"),
		DefaultGuardUser: envOr("HUB_GUARD_USER", "guard"),
		DefaultGuardPass: envOr("HUB_GUARD_PASS", "guard123"),
		MQTTProxyListen:  envOr("HUB_MQTT_PROXY_LISTEN", ""),
		MQTTProxyTarget:  envOr("HUB_MQTT_PROXY_TARGET", ""),
	}
}

func envOr(key, fallback string) string {
	if v := os.Getenv(key); v != "" {
		return v
	}
	return fallback
}

func envBool(key string) bool {
	v := strings.TrimSpace(strings.ToLower(os.Getenv(key)))
	return v == "1" || v == "true" || v == "yes" || v == "on"
}
