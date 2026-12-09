package db

import (
	"context"
	"fmt"
	"time"

	"github.com/jackc/pgx/v5/pgxpool"
	"golang.org/x/crypto/bcrypt"
)

func ConnectAndMigrate(ctx context.Context, dsn string, migrationSQL string, defaultAdminUser, defaultAdminPass string) (*pgxpool.Pool, error) {
	cfg, err := pgxpool.ParseConfig(dsn)
	if err != nil {
		return nil, fmt.Errorf("parse postgres dsn: %w", err)
	}
	cfg.MaxConns = 16
	cfg.MinConns = 2
	cfg.MaxConnLifetime = 30 * time.Minute

	pool, err := pgxpool.NewWithConfig(ctx, cfg)
	if err != nil {
		return nil, fmt.Errorf("connect postgres: %w", err)
	}
	if err := pool.Ping(ctx); err != nil {
		pool.Close()
		return nil, fmt.Errorf("ping postgres: %w", err)
	}

	if _, err := pool.Exec(ctx, migrationSQL); err != nil {
		pool.Close()
		return nil, fmt.Errorf("apply migration: %w", err)
	}

	if err := ensureDefaultAdmin(ctx, pool, defaultAdminUser, defaultAdminPass); err != nil {
		pool.Close()
		return nil, err
	}

	return pool, nil
}

func ensureDefaultAdmin(ctx context.Context, pool *pgxpool.Pool, username, password string) error {
	var count int
	if err := pool.QueryRow(ctx, `SELECT COUNT(*) FROM admin_users`).Scan(&count); err != nil {
		return fmt.Errorf("count admin_users: %w", err)
	}
	if count > 0 {
		return nil
	}
	hash, err := bcrypt.GenerateFromPassword([]byte(password), bcrypt.DefaultCost)
	if err != nil {
		return fmt.Errorf("hash default admin password: %w", err)
	}
	_, err = pool.Exec(ctx,
		`INSERT INTO admin_users (username, password_hash, role) VALUES ($1, $2, 'SUPER_ADMIN') ON CONFLICT (username) DO NOTHING`,
		username, string(hash),
	)
	if err != nil {
		return fmt.Errorf("seed default admin: %w", err)
	}
	return nil
}

func EnsureUserWithRole(ctx context.Context, pool *pgxpool.Pool, username, password, role string) error {
	if username == "" || password == "" {
		return nil
	}
	var count int
	if err := pool.QueryRow(ctx, `SELECT COUNT(*) FROM admin_users WHERE role = $1`, role).Scan(&count); err != nil {
		return fmt.Errorf("count %s users: %w", role, err)
	}
	if count > 0 {
		return nil
	}
	hash, err := bcrypt.GenerateFromPassword([]byte(password), bcrypt.DefaultCost)
	if err != nil {
		return fmt.Errorf("hash %s password: %w", role, err)
	}
	_, err = pool.Exec(ctx,
		`INSERT INTO admin_users (username, password_hash, role) VALUES ($1, $2, $3) ON CONFLICT (username) DO NOTHING`,
		username, string(hash), role,
	)
	return err
}
