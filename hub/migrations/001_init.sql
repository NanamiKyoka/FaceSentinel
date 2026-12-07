CREATE EXTENSION IF NOT EXISTS pgcrypto;

CREATE TABLE IF NOT EXISTS zones (
    id          UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    code        VARCHAR(64) NOT NULL UNIQUE,
    name        VARCHAR(128) NOT NULL,
    description TEXT NOT NULL DEFAULT '',
    created_at  TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at  TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE IF NOT EXISTS buildings (
    id            UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    zone_id       UUID NOT NULL REFERENCES zones(id) ON DELETE RESTRICT,
    code          VARCHAR(64) NOT NULL UNIQUE,
    name          VARCHAR(128) NOT NULL,
    floors        INT NOT NULL DEFAULT 6,
    gender_policy VARCHAR(16) NOT NULL DEFAULT 'MIX' CHECK (gender_policy IN ('M', 'F', 'MIX')),
    created_at    TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at    TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE IF NOT EXISTS devices (
    device_id          UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    hw_uid             VARCHAR(128) NOT NULL UNIQUE,
    device_code        VARCHAR(64) NOT NULL UNIQUE,
    name               VARCHAR(128) NOT NULL DEFAULT '',
    building_id        UUID NOT NULL REFERENCES buildings(id) ON DELETE RESTRICT,
    direction          VARCHAR(16) NOT NULL DEFAULT 'IN' CHECK (direction IN ('IN', 'OUT', 'BOTH')),
    token_hash         VARCHAR(128) NOT NULL,
    mqtt_username      VARCHAR(128) NOT NULL DEFAULT '',
    status             VARCHAR(24) NOT NULL DEFAULT 'OFFLINE' CHECK (status IN ('ONLINE', 'OFFLINE', 'DISABLED')),
    last_sync_seq      BIGINT NOT NULL DEFAULT 0,
    app_version        VARCHAR(64) NOT NULL DEFAULT '',
    model_version      VARCHAR(64) NOT NULL DEFAULT 'sface_2021dec',
    liveness_threshold DOUBLE PRECISION NOT NULL DEFAULT 0.52,
    match_threshold    DOUBLE PRECISION NOT NULL DEFAULT 0.363,
    cooldown_sec       INT NOT NULL DEFAULT 5,
    roi_json           JSONB NOT NULL DEFAULT '{}'::jsonb,
    cpu_temp_c         DOUBLE PRECISION,
    last_ip            VARCHAR(64) NOT NULL DEFAULT '',
    last_heartbeat_at  TIMESTAMPTZ,
    created_at         TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at         TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE IF NOT EXISTS device_pairing_sessions (
    id             UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    hw_uid         VARCHAR(128) NOT NULL UNIQUE,
    pairing_code   VARCHAR(16) NOT NULL UNIQUE,
    poll_token     VARCHAR(128) NOT NULL,
    ip_address     VARCHAR(64) NOT NULL DEFAULT '',
    app_version    VARCHAR(64) NOT NULL DEFAULT '',
    status         VARCHAR(24) NOT NULL DEFAULT 'PENDING' CHECK (status IN ('PENDING', 'APPROVED', 'EXPIRED')),
    device_id      UUID REFERENCES devices(device_id) ON DELETE SET NULL,
    issued_token   TEXT NOT NULL DEFAULT '',
    expires_at     TIMESTAMPTZ NOT NULL,
    created_at     TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE IF NOT EXISTS persons (
    person_uuid      UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    person_no        VARCHAR(64) NOT NULL UNIQUE,
    name             VARCHAR(128) NOT NULL,
    gender           VARCHAR(8) NOT NULL DEFAULT 'U' CHECK (gender IN ('M', 'F', 'U')),
    phone_masked     VARCHAR(32) NOT NULL DEFAULT '',
    department       VARCHAR(128) NOT NULL DEFAULT '',
    person_type      VARCHAR(24) NOT NULL DEFAULT 'STUDENT' CHECK (person_type IN ('STUDENT', 'DORM_STAFF', 'MAINTENANCE', 'VISITOR')),
    home_building_id UUID REFERENCES buildings(id) ON DELETE SET NULL,
    room_no          VARCHAR(32) NOT NULL DEFAULT '',
    status           VARCHAR(24) NOT NULL DEFAULT 'ACTIVE' CHECK (status IN ('ACTIVE', 'SUSPENDED', 'GRADUATED')),
    is_deleted       BOOLEAN NOT NULL DEFAULT FALSE,
    sync_seq         BIGINT NOT NULL DEFAULT 0,
    created_at       TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at       TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE IF NOT EXISTS face_embeddings (
    embedding_uuid    UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    person_uuid       UUID NOT NULL REFERENCES persons(person_uuid) ON DELETE CASCADE,
    model_version     VARCHAR(64) NOT NULL DEFAULT 'sface_2021dec',
    dim               INT NOT NULL DEFAULT 128,
    vector_blob       BYTEA NOT NULL,
    quality_score     DOUBLE PRECISION NOT NULL DEFAULT 1.0,
    source_photo_path TEXT NOT NULL DEFAULT '',
    is_deleted        BOOLEAN NOT NULL DEFAULT FALSE,
    sync_seq          BIGINT NOT NULL DEFAULT 0,
    created_at        TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at        TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE INDEX IF NOT EXISTS idx_embeddings_person ON face_embeddings(person_uuid) WHERE is_deleted = FALSE;

CREATE TABLE IF NOT EXISTS access_groups (
    group_id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    name                  VARCHAR(128) NOT NULL UNIQUE,
    scope_type            VARCHAR(24) NOT NULL DEFAULT 'BUILDING' CHECK (scope_type IN ('GLOBAL', 'ZONE', 'BUILDING', 'DEVICE')),
    default_schedule_json JSONB NOT NULL DEFAULT '{}'::jsonb,
    created_at            TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at            TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE IF NOT EXISTS group_members (
    id            UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    group_id      UUID NOT NULL REFERENCES access_groups(group_id) ON DELETE CASCADE,
    person_uuid   UUID NOT NULL REFERENCES persons(person_uuid) ON DELETE CASCADE,
    valid_from    TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    valid_to      TIMESTAMPTZ NOT NULL DEFAULT '2099-12-31T23:59:59Z',
    schedule_json JSONB,
    created_at    TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    UNIQUE (group_id, person_uuid)
);

CREATE TABLE IF NOT EXISTS group_devices (
    id          UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    group_id    UUID NOT NULL REFERENCES access_groups(group_id) ON DELETE CASCADE,
    target_type VARCHAR(24) NOT NULL CHECK (target_type IN ('GLOBAL', 'ZONE', 'BUILDING', 'DEVICE')),
    target_id   UUID,
    created_at  TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE UNIQUE INDEX IF NOT EXISTS idx_group_devices_unique ON group_devices(group_id, target_type, COALESCE(target_id, '00000000-0000-0000-0000-000000000000'::uuid));

CREATE TABLE IF NOT EXISTS sync_change_log (
    sync_seq    BIGSERIAL PRIMARY KEY,
    entity_type VARCHAR(32) NOT NULL CHECK (entity_type IN ('PERSON', 'EMBEDDING', 'ACL')),
    entity_uuid UUID NOT NULL,
    op          VARCHAR(16) NOT NULL CHECK (op IN ('UPSERT', 'DELETE')),
    scope_type  VARCHAR(24) NOT NULL CHECK (scope_type IN ('GLOBAL', 'ZONE', 'BUILDING', 'DEVICE')),
    scope_id    UUID,
    created_at  TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE INDEX IF NOT EXISTS idx_sync_change_log_seq_scope ON sync_change_log(sync_seq, scope_type, scope_id);

CREATE TABLE IF NOT EXISTS access_logs (
    log_uuid          UUID PRIMARY KEY,
    device_id         UUID NOT NULL REFERENCES devices(device_id) ON DELETE RESTRICT,
    person_uuid       UUID REFERENCES persons(person_uuid) ON DELETE SET NULL,
    person_name_snap  VARCHAR(128) NOT NULL DEFAULT '',
    direction         VARCHAR(16) NOT NULL DEFAULT 'IN',
    event_type        VARCHAR(32) NOT NULL CHECK (event_type IN ('PASS', 'LATE_RETURN', 'SPOOF_BLOCKED', 'STRANGER', 'EXPIRED', 'OUT_OF_SCHEDULE')),
    liveness_status   VARCHAR(32) NOT NULL DEFAULT 'UNKNOWN',
    liveness_score    DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    similarity_score  DOUBLE PRECISION NOT NULL DEFAULT 0.0,
    snapshot_path     TEXT NOT NULL DEFAULT '',
    occurred_at       TIMESTAMPTZ NOT NULL,
    received_at       TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE INDEX IF NOT EXISTS idx_access_logs_occurred ON access_logs(occurred_at DESC);
CREATE INDEX IF NOT EXISTS idx_access_logs_person ON access_logs(person_uuid, occurred_at DESC);
CREATE INDEX IF NOT EXISTS idx_access_logs_device ON access_logs(device_id, occurred_at DESC);

CREATE TABLE IF NOT EXISTS device_alerts (
    alert_uuid  UUID PRIMARY KEY,
    device_id   UUID NOT NULL REFERENCES devices(device_id) ON DELETE CASCADE,
    alert_type  VARCHAR(32) NOT NULL CHECK (alert_type IN ('OFFLINE', 'DOOR_TIMEOUT', 'HIGH_TEMP', 'SPOOF_BURST', 'OTA_ROLLBACK', 'LATE_RETURN')),
    severity    VARCHAR(16) NOT NULL DEFAULT 'WARN' CHECK (severity IN ('INFO', 'WARN', 'CRITICAL')),
    detail_json JSONB NOT NULL DEFAULT '{}'::jsonb,
    resolved    BOOLEAN NOT NULL DEFAULT FALSE,
    occurred_at TIMESTAMPTZ NOT NULL,
    created_at  TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE IF NOT EXISTS ota_releases (
    release_id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    artifact_type           VARCHAR(16) NOT NULL CHECK (artifact_type IN ('APP', 'MODEL', 'CFG')),
    version                 VARCHAR(64) NOT NULL,
    arch                    VARCHAR(32) NOT NULL DEFAULT 'linux-arm64',
    min_compatible_version  VARCHAR(64) NOT NULL DEFAULT '0.1.0',
    file_path               TEXT NOT NULL,
    size_bytes              BIGINT NOT NULL DEFAULT 0,
    sha256                  VARCHAR(64) NOT NULL,
    ed25519_sig             TEXT NOT NULL DEFAULT '',
    created_at              TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    UNIQUE (artifact_type, version, arch)
);

CREATE TABLE IF NOT EXISTS ota_device_tasks (
    task_uuid   UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    release_id  UUID NOT NULL REFERENCES ota_releases(release_id) ON DELETE CASCADE,
    device_id   UUID NOT NULL REFERENCES devices(device_id) ON DELETE CASCADE,
    status      VARCHAR(24) NOT NULL DEFAULT 'PENDING' CHECK (status IN ('PENDING', 'DOWNLOADING', 'VERIFYING', 'APPLIED', 'HEALTHY', 'ROLLED_BACK', 'FAILED')),
    error_msg   TEXT NOT NULL DEFAULT '',
    updated_at  TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    created_at  TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    UNIQUE (release_id, device_id)
);

CREATE TABLE IF NOT EXISTS admin_users (
    id            UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    username      VARCHAR(64) NOT NULL UNIQUE,
    password_hash TEXT NOT NULL,
    role          VARCHAR(32) NOT NULL DEFAULT 'SUPER_ADMIN',
    created_at    TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE IF NOT EXISTS system_settings (
    setting_key TEXT PRIMARY KEY,
    value_json  JSONB NOT NULL DEFAULT '{}'::jsonb,
    updated_at  TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
