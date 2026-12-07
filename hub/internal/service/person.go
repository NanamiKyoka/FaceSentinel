package service

import (
	"context"
	"encoding/base64"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"time"

	"facesentinel/hub/internal/extractor"
	"facesentinel/hub/internal/mqtt"

	"github.com/google/uuid"
	"github.com/jackc/pgx/v5"
	"github.com/jackc/pgx/v5/pgxpool"
)

var ErrGenderPolicyViolation = errors.New("person gender violates building gender_policy")

type Person struct {
	PersonUUID     uuid.UUID  `json:"person_uuid"`
	PersonNo       string     `json:"person_no"`
	Name           string     `json:"name"`
	Gender         string     `json:"gender"`
	PhoneMasked    string     `json:"phone_masked"`
	Department     string     `json:"department"`
	PersonType     string     `json:"person_type"`
	HomeBuildingID *uuid.UUID `json:"home_building_id,omitempty"`
	RoomNo         string     `json:"room_no"`
	Status         string     `json:"status"`
	EmbeddingCount int        `json:"embedding_count"`
	UpdatedAt      time.Time  `json:"updated_at"`
}

type AccessGroup struct {
	GroupID             uuid.UUID       `json:"group_id"`
	Name                string          `json:"name"`
	ScopeType           string          `json:"scope_type"`
	DefaultScheduleJSON json.RawMessage `json:"default_schedule_json"`
	MemberCount         int             `json:"member_count"`
	CreatedAt           time.Time       `json:"created_at"`
}

type GroupTargetView struct {
	ID         uuid.UUID  `json:"id"`
	TargetType string     `json:"target_type"`
	TargetID   *uuid.UUID `json:"target_id,omitempty"`
	TargetName string     `json:"target_name"`
}

type GroupMemberView struct {
	PersonUUID   uuid.UUID       `json:"person_uuid"`
	PersonNo     string          `json:"person_no"`
	Name         string          `json:"name"`
	Gender       string          `json:"gender"`
	PersonType   string          `json:"person_type"`
	ValidFrom    int64           `json:"valid_from"`
	ValidTo      int64           `json:"valid_to"`
	ScheduleJSON json.RawMessage `json:"schedule_json"`
}

type AccessGroupDetails struct {
	Group   AccessGroup       `json:"group"`
	Targets []GroupTargetView `json:"targets"`
	Members []GroupMemberView `json:"members"`
}

type EnrollInput struct {
	PersonNo       string
	Name           string
	Gender         string
	PhoneMasked    string
	Department     string
	PersonType     string
	HomeBuildingID *uuid.UUID
	RoomNo         string
	GroupID        *uuid.UUID
	ValidFrom      *time.Time
	ValidTo        *time.Time
	PhotoFilename  string
	PhotoBytes     []byte
}

type PersonFilter struct {
	Limit      int
	Keyword    string
	BuildingID *uuid.UUID
	Status     string
}

type UpdatePersonInput struct {
	Name           string
	Gender         string
	PhoneMasked    string
	Department     string
	PersonType     string
	HomeBuildingID *uuid.UUID
	RoomNo         string
	Status         string
}

type EmbeddingView struct {
	EmbeddingUUID   uuid.UUID `json:"embedding_uuid"`
	ModelVersion    string    `json:"model_version"`
	Dim             int       `json:"dim"`
	QualityScore    float64   `json:"quality_score"`
	SourcePhotoPath string    `json:"source_photo_path"`
	CreatedAt       time.Time `json:"created_at"`
}

type PersonService struct {
	pool       *pgxpool.Pool
	extractor  *extractor.Client
	mqtt       *mqtt.Client
	storageDir string
}

func NewPersonService(pool *pgxpool.Pool, ext *extractor.Client, mqttClient *mqtt.Client, storageDir string) *PersonService {
	return &PersonService{
		pool:       pool,
		extractor:  ext,
		mqtt:       mqttClient,
		storageDir: storageDir,
	}
}

func (s *PersonService) ListPersons(ctx context.Context, limit int) ([]Person, error) {
	return s.ListPersonsFiltered(ctx, PersonFilter{Limit: limit})
}

func (s *PersonService) ListPersonsFiltered(ctx context.Context, f PersonFilter) ([]Person, error) {
	limit := f.Limit
	if limit <= 0 || limit > 500 {
		limit = 100
	}
	query := `SELECT p.person_uuid, p.person_no, p.name, p.gender, p.phone_masked, p.department,
		        p.person_type, p.home_building_id, p.room_no, p.status, p.updated_at,
		        (SELECT COUNT(*) FROM face_embeddings e WHERE e.person_uuid = p.person_uuid AND e.is_deleted = FALSE) AS emb_count
		 FROM persons p
		 WHERE p.is_deleted = FALSE`
	var args []any
	idx := 1
	if kw := strings.TrimSpace(f.Keyword); kw != "" {
		query += ` AND (p.person_no ILIKE $` + strconv.Itoa(idx) + ` OR p.name ILIKE $` + strconv.Itoa(idx) + ` OR p.room_no ILIKE $` + strconv.Itoa(idx) + `)`
		args = append(args, "%"+kw+"%")
		idx++
	}
	if f.BuildingID != nil {
		query += ` AND p.home_building_id = $` + strconv.Itoa(idx)
		args = append(args, *f.BuildingID)
		idx++
	}
	if st := strings.ToUpper(strings.TrimSpace(f.Status)); st != "" {
		query += ` AND p.status = $` + strconv.Itoa(idx)
		args = append(args, st)
		idx++
	}
	query += ` ORDER BY p.updated_at DESC LIMIT $` + strconv.Itoa(idx)
	args = append(args, limit)

	rows, err := s.pool.Query(ctx, query, args...)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	out := make([]Person, 0)
	for rows.Next() {
		var p Person
		if err := rows.Scan(
			&p.PersonUUID, &p.PersonNo, &p.Name, &p.Gender, &p.PhoneMasked, &p.Department,
			&p.PersonType, &p.HomeBuildingID, &p.RoomNo, &p.Status, &p.UpdatedAt, &p.EmbeddingCount,
		); err != nil {
			return nil, err
		}
		out = append(out, p)
	}
	return out, rows.Err()
}

func (s *PersonService) EnrollPerson(ctx context.Context, in EnrollInput) (*Person, error) {
	if in.Gender == "" {
		in.Gender = "U"
	}
	if in.PersonType == "" {
		in.PersonType = "STUDENT"
	}

	extRes, err := s.extractor.ExtractFeature(ctx, in.PhotoFilename, in.PhotoBytes)
	if err != nil {
		return nil, err
	}
	vecBytes, err := base64.StdEncoding.DecodeString(extRes.VectorB64)
	if err != nil {
		return nil, fmt.Errorf("decode vector_b64: %w", err)
	}

	tx, err := s.pool.Begin(ctx)
	if err != nil {
		return nil, err
	}
	defer tx.Rollback(ctx)

	if err := s.validateGenderPolicy(ctx, tx, in.Gender, in.HomeBuildingID, in.GroupID); err != nil {
		return nil, err
	}

	var p Person
	err = tx.QueryRow(ctx,
		`INSERT INTO persons (person_no, name, gender, phone_masked, department, person_type, home_building_id, room_no, status, is_deleted)
		 VALUES ($1, $2, $3, $4, $5, $6, $7, $8, 'ACTIVE', FALSE)
		 ON CONFLICT (person_no) DO UPDATE SET
		   name = EXCLUDED.name,
		   gender = EXCLUDED.gender,
		   phone_masked = EXCLUDED.phone_masked,
		   department = EXCLUDED.department,
		   person_type = EXCLUDED.person_type,
		   home_building_id = EXCLUDED.home_building_id,
		   room_no = EXCLUDED.room_no,
		   status = 'ACTIVE',
		   is_deleted = FALSE,
		   updated_at = NOW()
		 RETURNING person_uuid, person_no, name, gender, phone_masked, department, person_type, home_building_id, room_no, status, updated_at`,
		in.PersonNo, in.Name, in.Gender, in.PhoneMasked, in.Department, in.PersonType, in.HomeBuildingID, in.RoomNo,
	).Scan(
		&p.PersonUUID, &p.PersonNo, &p.Name, &p.Gender, &p.PhoneMasked, &p.Department,
		&p.PersonType, &p.HomeBuildingID, &p.RoomNo, &p.Status, &p.UpdatedAt,
	)
	if err != nil {
		return nil, err
	}

	photosDir := filepath.Join(s.storageDir, "photos")
	if err := os.MkdirAll(photosDir, 0o755); err != nil {
		return nil, err
	}
	photoRelPath := filepath.ToSlash(filepath.Join("photos", p.PersonUUID.String()+".jpg"))
	if err := os.WriteFile(filepath.Join(s.storageDir, photoRelPath), in.PhotoBytes, 0o644); err != nil {
		return nil, err
	}

	_, err = tx.Exec(ctx,
		`INSERT INTO face_embeddings (person_uuid, model_version, dim, vector_blob, quality_score, source_photo_path, is_deleted)
		 VALUES ($1, $2, $3, $4, $5, $6, FALSE)`,
		p.PersonUUID, extRes.ModelVersion, extRes.Dim, vecBytes, extRes.QualityScore, photoRelPath,
	)
	if err != nil {
		return nil, err
	}

	if in.GroupID != nil {
		vf := time.Now()
		if in.ValidFrom != nil {
			vf = *in.ValidFrom
		}
		vt := time.Date(2099, 12, 31, 23, 59, 59, 0, time.UTC)
		if in.ValidTo != nil {
			vt = *in.ValidTo
		}
		_, err = tx.Exec(ctx,
			`INSERT INTO group_members (group_id, person_uuid, valid_from, valid_to)
			 VALUES ($1, $2, $3, $4)
			 ON CONFLICT (group_id, person_uuid) DO UPDATE SET
			   valid_from = EXCLUDED.valid_from,
			   valid_to = EXCLUDED.valid_to`,
			*in.GroupID, p.PersonUUID, vf, vt,
		)
		if err != nil {
			return nil, err
		}
	}

	scopes, latestSeq, err := s.appendPersonSyncLogs(ctx, tx, p.PersonUUID, "UPSERT")
	if err != nil {
		return nil, err
	}

	_, _ = tx.Exec(ctx, `UPDATE persons SET sync_seq = $1 WHERE person_uuid = $2`, latestSeq, p.PersonUUID)
	_, _ = tx.Exec(ctx, `UPDATE face_embeddings SET sync_seq = $1 WHERE person_uuid = $2 AND is_deleted = FALSE`, latestSeq, p.PersonUUID)

	if err := tx.Commit(ctx); err != nil {
		return nil, err
	}

	s.notifyScopes(scopes, latestSeq, "PERSON_ENROLL")

	_ = s.pool.QueryRow(ctx,
		`SELECT COUNT(*) FROM face_embeddings WHERE person_uuid = $1 AND is_deleted = FALSE`,
		p.PersonUUID,
	).Scan(&p.EmbeddingCount)

	return &p, nil
}

func (s *PersonService) DeletePerson(ctx context.Context, personUUID uuid.UUID) error {
	tx, err := s.pool.Begin(ctx)
	if err != nil {
		return err
	}
	defer tx.Rollback(ctx)

	scopes, _, err := s.collectPersonScopes(ctx, tx, personUUID)
	if err != nil {
		return err
	}

	tag, err := tx.Exec(ctx,
		`UPDATE persons SET is_deleted = TRUE, status = 'GRADUATED', updated_at = NOW() WHERE person_uuid = $1 AND is_deleted = FALSE`,
		personUUID,
	)
	if err != nil {
		return err
	}
	if tag.RowsAffected() == 0 {
		return pgx.ErrNoRows
	}

	_, err = tx.Exec(ctx,
		`UPDATE face_embeddings SET is_deleted = TRUE, updated_at = NOW() WHERE person_uuid = $1`,
		personUUID,
	)
	if err != nil {
		return err
	}

	if len(scopes) == 0 {
		scopes = []syncScope{{ScopeType: "GLOBAL"}}
	}
	var latestSeq int64
	for _, sc := range scopes {
		err = tx.QueryRow(ctx,
			`INSERT INTO sync_change_log (entity_type, entity_uuid, op, scope_type, scope_id)
			 VALUES ('PERSON', $1, 'DELETE', $2, $3) RETURNING sync_seq`,
			personUUID, sc.ScopeType, sc.ScopeID,
		).Scan(&latestSeq)
		if err != nil {
			return err
		}
	}

	if err := tx.Commit(ctx); err != nil {
		return err
	}

	s.notifyScopes(scopes, latestSeq, "PERSON_DELETE")
	return nil
}

func (s *PersonService) UpdatePerson(ctx context.Context, personUUID uuid.UUID, in UpdatePersonInput) (*Person, error) {
	gender := strings.ToUpper(strings.TrimSpace(in.Gender))
	if gender == "" {
		gender = "U"
	}
	if gender != "M" && gender != "F" && gender != "U" {
		return nil, fmt.Errorf("invalid gender: %s", in.Gender)
	}
	personType := strings.ToUpper(strings.TrimSpace(in.PersonType))
	if personType == "" {
		personType = "STUDENT"
	}
	status := strings.ToUpper(strings.TrimSpace(in.Status))
	if status == "" {
		status = "ACTIVE"
	}
	if status != "ACTIVE" && status != "SUSPENDED" && status != "GRADUATED" {
		return nil, fmt.Errorf("invalid status: %s", in.Status)
	}

	tx, err := s.pool.Begin(ctx)
	if err != nil {
		return nil, err
	}
	defer tx.Rollback(ctx)

	if err := s.validateGenderPolicy(ctx, tx, gender, in.HomeBuildingID, nil); err != nil {
		return nil, err
	}
	groupRows, err := tx.Query(ctx, `SELECT group_id FROM group_members WHERE person_uuid = $1`, personUUID)
	if err != nil {
		return nil, err
	}
	var groupIDs []uuid.UUID
	for groupRows.Next() {
		var gid uuid.UUID
		if err := groupRows.Scan(&gid); err != nil {
			groupRows.Close()
			return nil, err
		}
		groupIDs = append(groupIDs, gid)
	}
	groupRows.Close()
	for _, gid := range groupIDs {
		gidCopy := gid
		if err := s.validateGenderPolicy(ctx, tx, gender, nil, &gidCopy); err != nil {
			return nil, err
		}
	}

	var p Person
	err = tx.QueryRow(ctx,
		`UPDATE persons
		 SET name = $1,
		     gender = $2,
		     phone_masked = $3,
		     department = $4,
		     person_type = $5,
		     home_building_id = $6,
		     room_no = $7,
		     status = $8,
		     updated_at = NOW()
		 WHERE person_uuid = $9 AND is_deleted = FALSE
		 RETURNING person_uuid, person_no, name, gender, phone_masked, department, person_type, home_building_id, room_no, status, updated_at`,
		strings.TrimSpace(in.Name), gender, strings.TrimSpace(in.PhoneMasked), strings.TrimSpace(in.Department),
		personType, in.HomeBuildingID, strings.TrimSpace(in.RoomNo), status, personUUID,
	).Scan(
		&p.PersonUUID, &p.PersonNo, &p.Name, &p.Gender, &p.PhoneMasked, &p.Department,
		&p.PersonType, &p.HomeBuildingID, &p.RoomNo, &p.Status, &p.UpdatedAt,
	)
	if err != nil {
		return nil, err
	}

	op := "UPSERT"
	if status != "ACTIVE" {
		op = "DELETE"
	}
	scopes, latestSeq, err := s.appendPersonSyncLogs(ctx, tx, p.PersonUUID, op)
	if err != nil {
		return nil, err
	}
	_, _ = tx.Exec(ctx, `UPDATE persons SET sync_seq = $1 WHERE person_uuid = $2`, latestSeq, p.PersonUUID)

	if err := tx.Commit(ctx); err != nil {
		return nil, err
	}
	s.notifyScopes(scopes, latestSeq, "PERSON_UPDATE")

	_ = s.pool.QueryRow(ctx,
		`SELECT COUNT(*) FROM face_embeddings WHERE person_uuid = $1 AND is_deleted = FALSE`,
		p.PersonUUID,
	).Scan(&p.EmbeddingCount)
	return &p, nil
}

func (s *PersonService) ListPersonEmbeddings(ctx context.Context, personUUID uuid.UUID) ([]EmbeddingView, error) {
	rows, err := s.pool.Query(ctx,
		`SELECT embedding_uuid, model_version, dim, quality_score, source_photo_path, created_at
		 FROM face_embeddings
		 WHERE person_uuid = $1 AND is_deleted = FALSE
		 ORDER BY created_at DESC`,
		personUUID,
	)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	out := make([]EmbeddingView, 0)
	for rows.Next() {
		var ev EmbeddingView
		if err := rows.Scan(&ev.EmbeddingUUID, &ev.ModelVersion, &ev.Dim, &ev.QualityScore, &ev.SourcePhotoPath, &ev.CreatedAt); err != nil {
			return nil, err
		}
		out = append(out, ev)
	}
	return out, rows.Err()
}

func (s *PersonService) AddPersonEmbedding(ctx context.Context, personUUID uuid.UUID, filename string, photoBytes []byte) (*EmbeddingView, error) {
	var exists bool
	if err := s.pool.QueryRow(ctx, `SELECT EXISTS(SELECT 1 FROM persons WHERE person_uuid = $1 AND is_deleted = FALSE)`, personUUID).Scan(&exists); err != nil {
		return nil, err
	}
	if !exists {
		return nil, pgx.ErrNoRows
	}

	extRes, err := s.extractor.ExtractFeature(ctx, filename, photoBytes)
	if err != nil {
		return nil, err
	}
	vecBytes, err := base64.StdEncoding.DecodeString(extRes.VectorB64)
	if err != nil {
		return nil, fmt.Errorf("decode vector_b64: %w", err)
	}

	embID := uuid.New()
	photosDir := filepath.Join(s.storageDir, "photos")
	if err := os.MkdirAll(photosDir, 0o755); err != nil {
		return nil, err
	}
	photoRelPath := filepath.ToSlash(filepath.Join("photos", fmt.Sprintf("%s_%s.jpg", personUUID.String(), embID.String()[:8])))
	if err := os.WriteFile(filepath.Join(s.storageDir, photoRelPath), photoBytes, 0o644); err != nil {
		return nil, err
	}

	tx, err := s.pool.Begin(ctx)
	if err != nil {
		return nil, err
	}
	defer tx.Rollback(ctx)

	var ev EmbeddingView
	err = tx.QueryRow(ctx,
		`INSERT INTO face_embeddings (embedding_uuid, person_uuid, model_version, dim, vector_blob, quality_score, source_photo_path, is_deleted)
		 VALUES ($1, $2, $3, $4, $5, $6, $7, FALSE)
		 RETURNING embedding_uuid, model_version, dim, quality_score, source_photo_path, created_at`,
		embID, personUUID, extRes.ModelVersion, extRes.Dim, vecBytes, extRes.QualityScore, photoRelPath,
	).Scan(&ev.EmbeddingUUID, &ev.ModelVersion, &ev.Dim, &ev.QualityScore, &ev.SourcePhotoPath, &ev.CreatedAt)
	if err != nil {
		return nil, err
	}

	scopes, latestSeq, err := s.appendPersonSyncLogs(ctx, tx, personUUID, "UPSERT")
	if err != nil {
		return nil, err
	}
	_, _ = tx.Exec(ctx, `UPDATE face_embeddings SET sync_seq = $1 WHERE embedding_uuid = $2`, latestSeq, embID)

	if err := tx.Commit(ctx); err != nil {
		return nil, err
	}
	s.notifyScopes(scopes, latestSeq, "EMBEDDING_ADD")
	return &ev, nil
}

func (s *PersonService) DeletePersonEmbedding(ctx context.Context, personUUID, embeddingUUID uuid.UUID) error {
	tx, err := s.pool.Begin(ctx)
	if err != nil {
		return err
	}
	defer tx.Rollback(ctx)

	var activeCount int
	if err := tx.QueryRow(ctx,
		`SELECT COUNT(*) FROM face_embeddings WHERE person_uuid = $1 AND is_deleted = FALSE`,
		personUUID,
	).Scan(&activeCount); err != nil {
		return err
	}
	if activeCount <= 1 {
		return errors.New("at least one active face embedding must remain")
	}

	tag, err := tx.Exec(ctx,
		`UPDATE face_embeddings SET is_deleted = TRUE, updated_at = NOW()
		 WHERE embedding_uuid = $1 AND person_uuid = $2 AND is_deleted = FALSE`,
		embeddingUUID, personUUID,
	)
	if err != nil {
		return err
	}
	if tag.RowsAffected() == 0 {
		return pgx.ErrNoRows
	}

	scopes, latestSeq, err := s.appendPersonSyncLogs(ctx, tx, personUUID, "UPSERT")
	if err != nil {
		return err
	}
	_, _ = tx.Exec(ctx, `UPDATE face_embeddings SET sync_seq = $1 WHERE embedding_uuid = $2`, latestSeq, embeddingUUID)

	if err := tx.Commit(ctx); err != nil {
		return err
	}
	s.notifyScopes(scopes, latestSeq, "EMBEDDING_DELETE")
	return nil
}

func (s *PersonService) CreateAccessGroup(ctx context.Context, name, scopeType string, defaultSchedule json.RawMessage) (*AccessGroup, error) {
	scopeType = strings.ToUpper(strings.TrimSpace(scopeType))
	if scopeType == "" {
		scopeType = "BUILDING"
	}
	if len(defaultSchedule) == 0 {
		defaultSchedule = json.RawMessage(`{}`)
	}
	tx, err := s.pool.Begin(ctx)
	if err != nil {
		return nil, err
	}
	defer tx.Rollback(ctx)

	var g AccessGroup
	err = tx.QueryRow(ctx,
		`INSERT INTO access_groups (name, scope_type, default_schedule_json)
		 VALUES ($1, $2, $3)
		 RETURNING group_id, name, scope_type, default_schedule_json, created_at`,
		name, scopeType, defaultSchedule,
	).Scan(&g.GroupID, &g.Name, &g.ScopeType, &g.DefaultScheduleJSON, &g.CreatedAt)
	if err != nil {
		return nil, err
	}
	if scopeType == "GLOBAL" {
		if _, err := tx.Exec(ctx,
			`INSERT INTO group_devices (group_id, target_type, target_id) VALUES ($1, 'GLOBAL', NULL) ON CONFLICT DO NOTHING`,
			g.GroupID,
		); err != nil {
			return nil, err
		}
	}
	if err := tx.Commit(ctx); err != nil {
		return nil, err
	}
	return &g, nil
}

func (s *PersonService) ListAccessGroups(ctx context.Context) ([]AccessGroup, error) {
	rows, err := s.pool.Query(ctx,
		`SELECT g.group_id, g.name, g.scope_type, g.default_schedule_json, g.created_at,
		        (SELECT COUNT(*) FROM group_members gm WHERE gm.group_id = g.group_id) AS member_count
		 FROM access_groups g
		 ORDER BY g.name ASC`,
	)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	out := make([]AccessGroup, 0)
	for rows.Next() {
		var g AccessGroup
		if err := rows.Scan(&g.GroupID, &g.Name, &g.ScopeType, &g.DefaultScheduleJSON, &g.CreatedAt, &g.MemberCount); err != nil {
			return nil, err
		}
		out = append(out, g)
	}
	return out, rows.Err()
}

func (s *PersonService) BindGroupTarget(ctx context.Context, groupID uuid.UUID, targetType string, targetID *uuid.UUID) error {
	tx, err := s.pool.Begin(ctx)
	if err != nil {
		return err
	}
	defer tx.Rollback(ctx)

	_, err = tx.Exec(ctx,
		`INSERT INTO group_devices (group_id, target_type, target_id) VALUES ($1, $2, $3) ON CONFLICT DO NOTHING`,
		groupID, targetType, targetID,
	)
	if err != nil {
		return err
	}

	var latestSeq int64
	err = tx.QueryRow(ctx,
		`INSERT INTO sync_change_log (entity_type, entity_uuid, op, scope_type, scope_id)
		 VALUES ('ACL', $1, 'UPSERT', $2, $3) RETURNING sync_seq`,
		groupID, targetType, targetID,
	).Scan(&latestSeq)
	if err != nil {
		return err
	}

	if err := tx.Commit(ctx); err != nil {
		return err
	}

	s.notifyScopes([]syncScope{{ScopeType: targetType, ScopeID: targetID}}, latestSeq, "ACL_TARGET_BOUND")
	return nil
}

func (s *PersonService) UnbindGroupTarget(ctx context.Context, groupID, targetRowID uuid.UUID) error {
	tx, err := s.pool.Begin(ctx)
	if err != nil {
		return err
	}
	defer tx.Rollback(ctx)

	var sc syncScope
	err = tx.QueryRow(ctx,
		`DELETE FROM group_devices WHERE group_id = $1 AND id = $2 RETURNING target_type, target_id`,
		groupID, targetRowID,
	).Scan(&sc.ScopeType, &sc.ScopeID)
	if err != nil {
		return err
	}

	mRows, err := tx.Query(ctx, `SELECT person_uuid FROM group_members WHERE group_id = $1`, groupID)
	if err != nil {
		return err
	}
	var members []uuid.UUID
	for mRows.Next() {
		var pu uuid.UUID
		if err := mRows.Scan(&pu); err != nil {
			mRows.Close()
			return err
		}
		members = append(members, pu)
	}
	mRows.Close()

	var latestSeq int64
	for _, pu := range members {
		err = tx.QueryRow(ctx,
			`INSERT INTO sync_change_log (entity_type, entity_uuid, op, scope_type, scope_id)
			 VALUES ('PERSON', $1, 'DELETE', $2, $3) RETURNING sync_seq`,
			pu, sc.ScopeType, sc.ScopeID,
		).Scan(&latestSeq)
		if err != nil {
			return err
		}
	}

	if err := tx.Commit(ctx); err != nil {
		return err
	}
	if len(members) > 0 {
		s.notifyScopes([]syncScope{sc}, latestSeq, "ACL_TARGET_UNBOUND")
	}
	return nil
}

func (s *PersonService) DeleteGroup(ctx context.Context, groupID uuid.UUID) error {
	tx, err := s.pool.Begin(ctx)
	if err != nil {
		return err
	}
	defer tx.Rollback(ctx)

	tRows, err := tx.Query(ctx, `SELECT target_type, target_id FROM group_devices WHERE group_id = $1`, groupID)
	if err != nil {
		return err
	}
	var scopes []syncScope
	for tRows.Next() {
		var sc syncScope
		if err := tRows.Scan(&sc.ScopeType, &sc.ScopeID); err != nil {
			tRows.Close()
			return err
		}
		scopes = append(scopes, sc)
	}
	tRows.Close()

	mRows, err := tx.Query(ctx, `SELECT person_uuid FROM group_members WHERE group_id = $1`, groupID)
	if err != nil {
		return err
	}
	var members []uuid.UUID
	for mRows.Next() {
		var pu uuid.UUID
		if err := mRows.Scan(&pu); err != nil {
			mRows.Close()
			return err
		}
		members = append(members, pu)
	}
	mRows.Close()

	tag, err := tx.Exec(ctx, `DELETE FROM access_groups WHERE group_id = $1`, groupID)
	if err != nil {
		return err
	}
	if tag.RowsAffected() == 0 {
		return pgx.ErrNoRows
	}

	if len(scopes) == 0 && len(members) > 0 {
		scopes = []syncScope{{ScopeType: "GLOBAL"}}
	}
	var latestSeq int64
	for _, pu := range members {
		for _, sc := range scopes {
			err = tx.QueryRow(ctx,
				`INSERT INTO sync_change_log (entity_type, entity_uuid, op, scope_type, scope_id)
				 VALUES ('PERSON', $1, 'DELETE', $2, $3) RETURNING sync_seq`,
				pu, sc.ScopeType, sc.ScopeID,
			).Scan(&latestSeq)
			if err != nil {
				return err
			}
		}
	}

	if err := tx.Commit(ctx); err != nil {
		return err
	}
	if len(members) > 0 {
		s.notifyScopes(scopes, latestSeq, "GROUP_DELETE")
	}
	return nil
}

func (s *PersonService) AddGroupMember(ctx context.Context, groupID, personUUID uuid.UUID, validFrom, validTo *time.Time, schedule json.RawMessage) error {
	vf := time.Now()
	if validFrom != nil {
		vf = *validFrom
	}
	vt := time.Date(2099, 12, 31, 23, 59, 59, 0, time.UTC)
	if validTo != nil {
		vt = *validTo
	}

	tx, err := s.pool.Begin(ctx)
	if err != nil {
		return err
	}
	defer tx.Rollback(ctx)

	var gender string
	if err := tx.QueryRow(ctx, `SELECT gender FROM persons WHERE person_uuid = $1 AND is_deleted = FALSE`, personUUID).Scan(&gender); err != nil {
		return err
	}
	if err := s.validateGenderPolicy(ctx, tx, gender, nil, &groupID); err != nil {
		return err
	}

	_, err = tx.Exec(ctx,
		`INSERT INTO group_members (group_id, person_uuid, valid_from, valid_to, schedule_json)
		 VALUES ($1, $2, $3, $4, $5)
		 ON CONFLICT (group_id, person_uuid) DO UPDATE SET
		   valid_from = EXCLUDED.valid_from,
		   valid_to = EXCLUDED.valid_to,
		   schedule_json = EXCLUDED.schedule_json`,
		groupID, personUUID, vf, vt, nullableJSON(schedule),
	)
	if err != nil {
		return err
	}

	scopes, latestSeq, err := s.appendGroupTargetSyncLogs(ctx, tx, groupID, personUUID, "UPSERT")
	if err != nil {
		return err
	}
	if err := tx.Commit(ctx); err != nil {
		return err
	}
	s.notifyScopes(scopes, latestSeq, "GROUP_MEMBER_ADD")
	return nil
}

func (s *PersonService) RemoveGroupMember(ctx context.Context, groupID, personUUID uuid.UUID) error {
	tx, err := s.pool.Begin(ctx)
	if err != nil {
		return err
	}
	defer tx.Rollback(ctx)

	tag, err := tx.Exec(ctx, `DELETE FROM group_members WHERE group_id = $1 AND person_uuid = $2`, groupID, personUUID)
	if err != nil {
		return err
	}
	if tag.RowsAffected() == 0 {
		return pgx.ErrNoRows
	}

	scopes, latestSeq, err := s.appendGroupTargetSyncLogs(ctx, tx, groupID, personUUID, "DELETE")
	if err != nil {
		return err
	}
	if err := tx.Commit(ctx); err != nil {
		return err
	}
	s.notifyScopes(scopes, latestSeq, "GROUP_MEMBER_REMOVE")
	return nil
}

func (s *PersonService) GetPersonPhotoPath(ctx context.Context, personUUID uuid.UUID) (string, error) {
	var relPath string
	err := s.pool.QueryRow(ctx,
		`SELECT source_photo_path FROM face_embeddings
		 WHERE person_uuid = $1 AND is_deleted = FALSE AND source_photo_path <> ''
		 ORDER BY created_at DESC LIMIT 1`,
		personUUID,
	).Scan(&relPath)
	if err != nil {
		return "", err
	}
	return filepath.Join(s.storageDir, relPath), nil
}

func (s *PersonService) GetGroupDetails(ctx context.Context, groupID uuid.UUID) (*AccessGroupDetails, error) {
	var g AccessGroup
	err := s.pool.QueryRow(ctx,
		`SELECT g.group_id, g.name, g.scope_type, g.default_schedule_json, g.created_at,
		        (SELECT COUNT(*) FROM group_members gm WHERE gm.group_id = g.group_id)
		 FROM access_groups g WHERE g.group_id = $1`,
		groupID,
	).Scan(&g.GroupID, &g.Name, &g.ScopeType, &g.DefaultScheduleJSON, &g.CreatedAt, &g.MemberCount)
	if err != nil {
		return nil, err
	}

	tRows, err := s.pool.Query(ctx,
		`SELECT gd.id, gd.target_type, gd.target_id,
		        COALESCE(b.name, z.name, d.device_code, '全校通用')
		 FROM group_devices gd
		 LEFT JOIN buildings b ON gd.target_type = 'BUILDING' AND b.id = gd.target_id
		 LEFT JOIN zones z ON gd.target_type = 'ZONE' AND z.id = gd.target_id
		 LEFT JOIN devices d ON gd.target_type = 'DEVICE' AND d.device_id = gd.target_id
		 WHERE gd.group_id = $1`,
		groupID,
	)
	if err != nil {
		return nil, err
	}
	defer tRows.Close()

	targets := make([]GroupTargetView, 0)
	for tRows.Next() {
		var tv GroupTargetView
		if err := tRows.Scan(&tv.ID, &tv.TargetType, &tv.TargetID, &tv.TargetName); err != nil {
			return nil, err
		}
		targets = append(targets, tv)
	}
	tRows.Close()

	mRows, err := s.pool.Query(ctx,
		`SELECT p.person_uuid, p.person_no, p.name, p.gender, p.person_type,
		        EXTRACT(EPOCH FROM gm.valid_from)::BIGINT,
		        EXTRACT(EPOCH FROM gm.valid_to)::BIGINT,
		        COALESCE(gm.schedule_json, '{}'::jsonb)
		 FROM group_members gm
		 INNER JOIN persons p ON p.person_uuid = gm.person_uuid
		 WHERE gm.group_id = $1 AND p.is_deleted = FALSE
		 ORDER BY p.person_no ASC`,
		groupID,
	)
	if err != nil {
		return nil, err
	}
	defer mRows.Close()

	members := make([]GroupMemberView, 0)
	for mRows.Next() {
		var mv GroupMemberView
		if err := mRows.Scan(&mv.PersonUUID, &mv.PersonNo, &mv.Name, &mv.Gender, &mv.PersonType, &mv.ValidFrom, &mv.ValidTo, &mv.ScheduleJSON); err != nil {
			return nil, err
		}
		members = append(members, mv)
	}
	if err := mRows.Err(); err != nil {
		return nil, err
	}

	return &AccessGroupDetails{
		Group:   g,
		Targets: targets,
		Members: members,
	}, nil
}

func (s *PersonService) validateGenderPolicy(ctx context.Context, tx pgx.Tx, gender string, homeBuildingID *uuid.UUID, groupID *uuid.UUID) error {
	if gender != "M" && gender != "F" {
		return nil
	}
	if homeBuildingID != nil {
		var policy string
		err := tx.QueryRow(ctx, `SELECT gender_policy FROM buildings WHERE id = $1`, *homeBuildingID).Scan(&policy)
		if err != nil && !errors.Is(err, pgx.ErrNoRows) {
			return err
		}
		if (policy == "M" || policy == "F") && policy != gender {
			return ErrGenderPolicyViolation
		}
	}
	if groupID != nil {
		rows, err := tx.Query(ctx,
			`SELECT b.gender_policy
			 FROM group_devices gd
			 INNER JOIN buildings b ON b.id = gd.target_id
			 WHERE gd.group_id = $1 AND gd.target_type = 'BUILDING'`,
			*groupID,
		)
		if err != nil {
			return err
		}
		defer rows.Close()
		for rows.Next() {
			var policy string
			if err := rows.Scan(&policy); err != nil {
				return err
			}
			if (policy == "M" || policy == "F") && policy != gender {
				return ErrGenderPolicyViolation
			}
		}
		return rows.Err()
	}
	return nil
}

type syncScope struct {
	ScopeType string
	ScopeID   *uuid.UUID
}

func (s *PersonService) collectPersonScopes(ctx context.Context, tx pgx.Tx, personUUID uuid.UUID) ([]syncScope, bool, error) {
	rows, err := tx.Query(ctx,
		`SELECT DISTINCT gd.target_type, gd.target_id
		 FROM group_members gm
		 INNER JOIN group_devices gd ON gd.group_id = gm.group_id
		 WHERE gm.person_uuid = $1`,
		personUUID,
	)
	if err != nil {
		return nil, false, err
	}
	defer rows.Close()

	var scopes []syncScope
	for rows.Next() {
		var sc syncScope
		if err := rows.Scan(&sc.ScopeType, &sc.ScopeID); err != nil {
			return nil, false, err
		}
		scopes = append(scopes, sc)
	}
	return scopes, len(scopes) > 0, rows.Err()
}

func (s *PersonService) appendPersonSyncLogs(ctx context.Context, tx pgx.Tx, personUUID uuid.UUID, op string) ([]syncScope, int64, error) {
	scopes, hasScopes, err := s.collectPersonScopes(ctx, tx, personUUID)
	if err != nil {
		return nil, 0, err
	}
	if !hasScopes {
		scopes = []syncScope{{ScopeType: "GLOBAL"}}
	}
	var latestSeq int64
	for _, sc := range scopes {
		err = tx.QueryRow(ctx,
			`INSERT INTO sync_change_log (entity_type, entity_uuid, op, scope_type, scope_id)
			 VALUES ('PERSON', $1, $2, $3, $4) RETURNING sync_seq`,
			personUUID, op, sc.ScopeType, sc.ScopeID,
		).Scan(&latestSeq)
		if err != nil {
			return nil, 0, err
		}
	}
	return scopes, latestSeq, nil
}

func (s *PersonService) appendGroupTargetSyncLogs(ctx context.Context, tx pgx.Tx, groupID, personUUID uuid.UUID, op string) ([]syncScope, int64, error) {
	rows, err := tx.Query(ctx,
		`SELECT target_type, target_id FROM group_devices WHERE group_id = $1`,
		groupID,
	)
	if err != nil {
		return nil, 0, err
	}
	defer rows.Close()

	var scopes []syncScope
	for rows.Next() {
		var sc syncScope
		if err := rows.Scan(&sc.ScopeType, &sc.ScopeID); err != nil {
			return nil, 0, err
		}
		scopes = append(scopes, sc)
	}
	if err := rows.Err(); err != nil {
		return nil, 0, err
	}
	if len(scopes) == 0 {
		scopes = []syncScope{{ScopeType: "GLOBAL"}}
	}

	var latestSeq int64
	for _, sc := range scopes {
		err = tx.QueryRow(ctx,
			`INSERT INTO sync_change_log (entity_type, entity_uuid, op, scope_type, scope_id)
			 VALUES ('PERSON', $1, $2, $3, $4) RETURNING sync_seq`,
			personUUID, op, sc.ScopeType, sc.ScopeID,
		).Scan(&latestSeq)
		if err != nil {
			return nil, 0, err
		}
	}
	return scopes, latestSeq, nil
}

func (s *PersonService) notifyScopes(scopes []syncScope, latestSeq int64, reason string) {
	if s.mqtt == nil || !s.mqtt.IsConnected() {
		return
	}
	seen := make(map[string]struct{})
	for _, sc := range scopes {
		sid := ""
		if sc.ScopeID != nil {
			sid = sc.ScopeID.String()
		}
		key := sc.ScopeType + ":" + sid
		if _, ok := seen[key]; ok {
			continue
		}
		seen[key] = struct{}{}
		_ = s.mqtt.PublishSyncHint(sc.ScopeType, sid, latestSeq, reason)
	}
}

func nullableJSON(raw json.RawMessage) any {
	if len(raw) == 0 {
		return nil
	}
	return raw
}
