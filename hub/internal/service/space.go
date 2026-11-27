package service

import (
	"context"
	"time"

	"github.com/google/uuid"
	"github.com/jackc/pgx/v5/pgxpool"
)

type Zone struct {
	ID          uuid.UUID `json:"id"`
	Code        string    `json:"code"`
	Name        string    `json:"name"`
	Description string    `json:"description"`
	CreatedAt   time.Time `json:"created_at"`
}

type Building struct {
	ID           uuid.UUID `json:"id"`
	ZoneID       uuid.UUID `json:"zone_id"`
	ZoneName     string    `json:"zone_name,omitempty"`
	Code         string    `json:"code"`
	Name         string    `json:"name"`
	Floors       int       `json:"floors"`
	GenderPolicy string    `json:"gender_policy"`
	CreatedAt    time.Time `json:"created_at"`
}

type SpaceService struct {
	pool *pgxpool.Pool
}

func NewSpaceService(pool *pgxpool.Pool) *SpaceService {
	return &SpaceService{pool: pool}
}

func (s *SpaceService) CreateZone(ctx context.Context, code, name, desc string) (*Zone, error) {
	var z Zone
	err := s.pool.QueryRow(ctx,
		`INSERT INTO zones (code, name, description)
		 VALUES ($1, $2, $3)
		 RETURNING id, code, name, description, created_at`,
		code, name, desc,
	).Scan(&z.ID, &z.Code, &z.Name, &z.Description, &z.CreatedAt)
	if err != nil {
		return nil, err
	}
	return &z, nil
}

func (s *SpaceService) ListZones(ctx context.Context) ([]Zone, error) {
	rows, err := s.pool.Query(ctx, `SELECT id, code, name, description, created_at FROM zones ORDER BY code ASC`)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	out := make([]Zone, 0)
	for rows.Next() {
		var z Zone
		if err := rows.Scan(&z.ID, &z.Code, &z.Name, &z.Description, &z.CreatedAt); err != nil {
			return nil, err
		}
		out = append(out, z)
	}
	return out, rows.Err()
}

func (s *SpaceService) CreateBuilding(ctx context.Context, zoneID uuid.UUID, code, name string, floors int, genderPolicy string) (*Building, error) {
	if genderPolicy == "" {
		genderPolicy = "MIX"
	}
	if floors <= 0 {
		floors = 6
	}
	var b Building
	err := s.pool.QueryRow(ctx,
		`INSERT INTO buildings (zone_id, code, name, floors, gender_policy)
		 VALUES ($1, $2, $3, $4, $5)
		 RETURNING id, zone_id, code, name, floors, gender_policy, created_at`,
		zoneID, code, name, floors, genderPolicy,
	).Scan(&b.ID, &b.ZoneID, &b.Code, &b.Name, &b.Floors, &b.GenderPolicy, &b.CreatedAt)
	if err != nil {
		return nil, err
	}
	return &b, nil
}

func (s *SpaceService) ListBuildings(ctx context.Context) ([]Building, error) {
	rows, err := s.pool.Query(ctx,
		`SELECT b.id, b.zone_id, z.name, b.code, b.name, b.floors, b.gender_policy, b.created_at
		 FROM buildings b
		 INNER JOIN zones z ON z.id = b.zone_id
		 ORDER BY b.code ASC`,
	)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	out := make([]Building, 0)
	for rows.Next() {
		var b Building
		if err := rows.Scan(&b.ID, &b.ZoneID, &b.ZoneName, &b.Code, &b.Name, &b.Floors, &b.GenderPolicy, &b.CreatedAt); err != nil {
			return nil, err
		}
		out = append(out, b)
	}
	return out, rows.Err()
}
