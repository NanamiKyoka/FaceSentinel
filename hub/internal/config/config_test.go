package config

import "testing"

func TestLoadStrictSecurityFlag(t *testing.T) {
	t.Setenv("HUB_STRICT_SECURITY", "1")
	t.Setenv("HUB_JWT_SECRET", "")
	cfg := Load()
	if !cfg.StrictSecurity {
		t.Fatalf("expected StrictSecurity=true")
	}
	if cfg.JWTSecret != "" {
		t.Fatalf("expected empty JWTSecret when unset, got %q", cfg.JWTSecret)
	}
}
