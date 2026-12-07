package service

import (
	"context"
	"encoding/base64"
	"encoding/json"

	"github.com/google/uuid"
	"github.com/jackc/pgx/v5/pgxpool"
)

type ProjectedEmbedding struct {
	EmbeddingUUID uuid.UUID `json:"embedding_uuid"`
	ModelVersion  string    `json:"model_version"`
	Dim           int       `json:"dim"`
	VectorB64     string    `json:"vector_b64"`
}

type ProjectedPerson struct {
	PersonUUID   uuid.UUID       `json:"person_uuid"`
	PersonNo     string          `json:"person_no"`
	Name         string          `json:"name"`
	PersonType   string          `json:"person_type"`
	RoomNo       string          `json:"room_no"`
	ValidFrom    int64           `json:"valid_from"`
	ValidTo      int64           `json:"valid_to"`
	ScheduleJSON json.RawMessage `json:"schedule_json"`
}

type SyncChangeItem struct {
	Seq        int64                `json:"seq"`
	Op         string               `json:"op"`
	PersonUUID uuid.UUID            `json:"person_uuid"`
	Person     *ProjectedPerson     `json:"person,omitempty"`
	Embeddings []ProjectedEmbedding `json:"embeddings,omitempty"`
}

type EdgePolicy struct {
	Direction         string  `json:"direction"`
	LivenessThreshold float64 `json:"liveness_threshold"`
	MatchThreshold    float64 `json:"match_threshold"`
	CooldownSec       int     `json:"cooldown_sec"`
	CurfewEnabled     bool    `json:"curfew_enabled"`
	CurfewStart       string  `json:"curfew_start"`
	CurfewEnd         string  `json:"curfew_end"`
	CurfewBlockExit   bool    `json:"curfew_block_exit"`
}

type SyncChangesResponse struct {
	ServerLatestSeq    int64            `json:"server_latest_seq"`
	NextSeq            int64            `json:"next_seq"`
	HasMore            bool             `json:"has_more"`
	FullResyncRequired bool             `json:"full_resync_required"`
	Policy             *EdgePolicy      `json:"policy,omitempty"`
	Changes            []SyncChangeItem `json:"changes"`
}

type SnapshotItem struct {
	Person     ProjectedPerson      `json:"person"`
	Embeddings []ProjectedEmbedding `json:"embeddings"`
}

type SnapshotResponse struct {
	SnapshotSeq int64          `json:"snapshot_seq"`
	Policy      *EdgePolicy    `json:"policy,omitempty"`
	Items       []SnapshotItem `json:"items"`
}

type SyncService struct {
	pool *pgxpool.Pool
}

func NewSyncService(pool *pgxpool.Pool) *SyncService {
	return &SyncService{pool: pool}
}

func (s *SyncService) GetChanges(ctx context.Context, auth DeviceAuth, sinceSeq int64, limit int) (*SyncChangesResponse, error) {
	if limit <= 0 || limit > 500 {
		limit = 200
	}

	var serverLatest int64
	if err := s.pool.QueryRow(ctx, `SELECT COALESCE(MAX(sync_seq), 0) FROM sync_change_log`).Scan(&serverLatest); err != nil {
		return nil, err
	}

	rows, err := s.pool.Query(ctx,
		`SELECT sync_seq, entity_type, entity_uuid
		 FROM sync_change_log
		 WHERE sync_seq > $1
		   AND (
		     scope_type = 'GLOBAL'
		     OR (scope_type = 'ZONE' AND scope_id = $2)
		     OR (scope_type = 'BUILDING' AND scope_id = $3)
		     OR (scope_type = 'DEVICE' AND scope_id = $4)
		   )
		 ORDER BY sync_seq ASC
		 LIMIT $5`,
		sinceSeq, auth.ZoneID, auth.BuildingID, auth.DeviceID, limit+1,
	)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	type rawChange struct {
		seq        int64
		entityType string
		entityUUID uuid.UUID
	}
	var rawList []rawChange
	for rows.Next() {
		var rc rawChange
		if err := rows.Scan(&rc.seq, &rc.entityType, &rc.entityUUID); err != nil {
			return nil, err
		}
		rawList = append(rawList, rc)
	}
	if err := rows.Err(); err != nil {
		return nil, err
	}

	hasMore := len(rawList) > limit
	if hasMore {
		rawList = rawList[:limit]
	}

	nextSeq := sinceSeq
	if len(rawList) > 0 {
		nextSeq = rawList[len(rawList)-1].seq
	} else if serverLatest > sinceSeq {
		nextSeq = serverLatest
	}

	personSeqMap := make(map[uuid.UUID]int64)
	var orderedPersons []uuid.UUID
	for _, rc := range rawList {
		switch rc.entityType {
		case "PERSON", "EMBEDDING":
			if _, exists := personSeqMap[rc.entityUUID]; !exists {
				orderedPersons = append(orderedPersons, rc.entityUUID)
			}
			personSeqMap[rc.entityUUID] = rc.seq
		case "ACL":
			memberRows, err := s.pool.Query(ctx,
				`SELECT person_uuid FROM group_members WHERE group_id = $1`,
				rc.entityUUID,
			)
			if err != nil {
				return nil, err
			}
			for memberRows.Next() {
				var pu uuid.UUID
				if err := memberRows.Scan(&pu); err != nil {
					memberRows.Close()
					return nil, err
				}
				if _, exists := personSeqMap[pu]; !exists {
					orderedPersons = append(orderedPersons, pu)
				}
				personSeqMap[pu] = rc.seq
			}
			memberRows.Close()
		}
	}

	changes := make([]SyncChangeItem, 0, len(orderedPersons))
	for _, personUUID := range orderedPersons {
		seq := personSeqMap[personUUID]
		proj, embs, allowed, err := s.loadProjectedPersonForDevice(ctx, auth, personUUID)
		if err != nil {
			return nil, err
		}
		if !allowed {
			changes = append(changes, SyncChangeItem{
				Seq:        seq,
				Op:         "DELETE",
				PersonUUID: personUUID,
			})
			continue
		}
		changes = append(changes, SyncChangeItem{
			Seq:        seq,
			Op:         "UPSERT",
			PersonUUID: personUUID,
			Person:     proj,
			Embeddings: embs,
		})
	}

	policy, _ := s.loadEdgePolicy(ctx, auth.DeviceID)

	return &SyncChangesResponse{
		ServerLatestSeq: serverLatest,
		NextSeq:         nextSeq,
		HasMore:         hasMore,
		Policy:          policy,
		Changes:         changes,
	}, nil
}

func (s *SyncService) GetSnapshot(ctx context.Context, auth DeviceAuth) (*SnapshotResponse, error) {
	var snapshotSeq int64
	if err := s.pool.QueryRow(ctx, `SELECT COALESCE(MAX(sync_seq), 0) FROM sync_change_log`).Scan(&snapshotSeq); err != nil {
		return nil, err
	}

	rows, err := s.pool.Query(ctx,
		`SELECT p.person_uuid, p.person_no, p.name, p.person_type, p.room_no,
		        EXTRACT(EPOCH FROM MIN(gm.valid_from))::BIGINT,
		        EXTRACT(EPOCH FROM MAX(gm.valid_to))::BIGINT,
		        COALESCE((ARRAY_AGG(COALESCE(gm.schedule_json, ag.default_schedule_json)))[1], '{}'::jsonb)
		 FROM persons p
		 INNER JOIN group_members gm ON gm.person_uuid = p.person_uuid
		 INNER JOIN access_groups ag ON ag.group_id = gm.group_id
		 INNER JOIN group_devices gd ON gd.group_id = ag.group_id
		 WHERE p.is_deleted = FALSE
		   AND p.status = 'ACTIVE'
		   AND (
		     gd.target_type = 'GLOBAL'
		     OR (gd.target_type = 'ZONE' AND gd.target_id = $1)
		     OR (gd.target_type = 'BUILDING' AND gd.target_id = $2)
		     OR (gd.target_type = 'DEVICE' AND gd.target_id = $3)
		   )
		 GROUP BY p.person_uuid, p.person_no, p.name, p.person_type, p.room_no
		 ORDER BY p.person_no ASC`,
		auth.ZoneID, auth.BuildingID, auth.DeviceID,
	)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	var persons []ProjectedPerson
	for rows.Next() {
		var pp ProjectedPerson
		if err := rows.Scan(
			&pp.PersonUUID, &pp.PersonNo, &pp.Name, &pp.PersonType, &pp.RoomNo,
			&pp.ValidFrom, &pp.ValidTo, &pp.ScheduleJSON,
		); err != nil {
			return nil, err
		}
		persons = append(persons, pp)
	}
	if err := rows.Err(); err != nil {
		return nil, err
	}

	items := make([]SnapshotItem, 0, len(persons))
	for _, pp := range persons {
		embs, err := s.loadEmbeddings(ctx, pp.PersonUUID)
		if err != nil {
			return nil, err
		}
		items = append(items, SnapshotItem{
			Person:     pp,
			Embeddings: embs,
		})
	}

	policy, _ := s.loadEdgePolicy(ctx, auth.DeviceID)

	return &SnapshotResponse{
		SnapshotSeq: snapshotSeq,
		Policy:      policy,
		Items:       items,
	}, nil
}

func (s *SyncService) loadProjectedPersonForDevice(ctx context.Context, auth DeviceAuth, personUUID uuid.UUID) (*ProjectedPerson, []ProjectedEmbedding, bool, error) {
	rows, err := s.pool.Query(ctx,
		`SELECT p.person_uuid, p.person_no, p.name, p.person_type, p.room_no,
		        EXTRACT(EPOCH FROM MIN(gm.valid_from))::BIGINT,
		        EXTRACT(EPOCH FROM MAX(gm.valid_to))::BIGINT,
		        COALESCE((ARRAY_AGG(COALESCE(gm.schedule_json, ag.default_schedule_json)))[1], '{}'::jsonb)
		 FROM persons p
		 INNER JOIN group_members gm ON gm.person_uuid = p.person_uuid
		 INNER JOIN access_groups ag ON ag.group_id = gm.group_id
		 INNER JOIN group_devices gd ON gd.group_id = ag.group_id
		 WHERE p.person_uuid = $1
		   AND p.is_deleted = FALSE
		   AND p.status = 'ACTIVE'
		   AND (
		     gd.target_type = 'GLOBAL'
		     OR (gd.target_type = 'ZONE' AND gd.target_id = $2)
		     OR (gd.target_type = 'BUILDING' AND gd.target_id = $3)
		     OR (gd.target_type = 'DEVICE' AND gd.target_id = $4)
		   )
		 GROUP BY p.person_uuid, p.person_no, p.name, p.person_type, p.room_no`,
		personUUID, auth.ZoneID, auth.BuildingID, auth.DeviceID,
	)
	if err != nil {
		return nil, nil, false, err
	}
	defer rows.Close()

	if !rows.Next() {
		return nil, nil, false, rows.Err()
	}

	var pp ProjectedPerson
	if err := rows.Scan(
		&pp.PersonUUID, &pp.PersonNo, &pp.Name, &pp.PersonType, &pp.RoomNo,
		&pp.ValidFrom, &pp.ValidTo, &pp.ScheduleJSON,
	); err != nil {
		return nil, nil, false, err
	}
	rows.Close()

	embs, err := s.loadEmbeddings(ctx, personUUID)
	if err != nil {
		return nil, nil, false, err
	}
	return &pp, embs, true, nil
}

func (s *SyncService) loadEmbeddings(ctx context.Context, personUUID uuid.UUID) ([]ProjectedEmbedding, error) {
	rows, err := s.pool.Query(ctx,
		`SELECT embedding_uuid, model_version, dim, vector_blob
		 FROM face_embeddings
		 WHERE person_uuid = $1 AND is_deleted = FALSE`,
		personUUID,
	)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	out := make([]ProjectedEmbedding, 0)
	for rows.Next() {
		var pe ProjectedEmbedding
		var blob []byte
		if err := rows.Scan(&pe.EmbeddingUUID, &pe.ModelVersion, &pe.Dim, &blob); err != nil {
			return nil, err
		}
		pe.VectorB64 = base64.StdEncoding.EncodeToString(blob)
		out = append(out, pe)
	}
	return out, rows.Err()
}

func (s *SyncService) loadEdgePolicy(ctx context.Context, deviceID uuid.UUID) (*EdgePolicy, error) {
	var p EdgePolicy
	err := s.pool.QueryRow(ctx,
		`SELECT direction, liveness_threshold, match_threshold, cooldown_sec
		 FROM devices
		 WHERE device_id = $1`,
		deviceID,
	).Scan(&p.Direction, &p.LivenessThreshold, &p.MatchThreshold, &p.CooldownSec)
	if err != nil {
		return nil, err
	}
	curfew := DefaultCurfewPolicy()
	var raw []byte
	if qErr := s.pool.QueryRow(ctx, `SELECT value_json FROM system_settings WHERE setting_key = 'curfew_policy'`).Scan(&raw); qErr == nil {
		var parsed CurfewPolicy
		if json.Unmarshal(raw, &parsed) == nil {
			curfew = normalizeCurfewPolicy(parsed)
		}
	}
	p.CurfewEnabled = curfew.Enabled
	p.CurfewStart = curfew.CurfewTime
	p.CurfewEnd = curfew.MorningTime
	p.CurfewBlockExit = curfew.BlockExit
	return &p, nil
}
