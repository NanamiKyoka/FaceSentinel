export interface OverviewStats {
  total_devices: number
  online_devices: number
  pending_pairings: number
  total_persons: number
  today_pass_count: number
  today_spoof_count: number
  unresolved_alerts: number
  latest_sync_seq: number
}

export interface Zone {
  id: string
  code: string
  name: string
  description: string
}

export interface Building {
  id: string
  zone_id: string
  zone_name: string
  code: string
  name: string
  floors: number
  gender_policy: 'M' | 'F' | 'MIX'
}

export interface PendingPairing {
  hw_uid: string
  pairing_code: string
  ip_address: string
  app_version: string
  expires_at: string
}

export interface DeviceItem {
  device_id: string
  hw_uid: string
  device_code: string
  name: string
  building_id: string
  building_name: string
  direction: string
  status: string
  last_sync_seq: number
  app_version: string
  model_version: string
  liveness_threshold: number
  match_threshold: number
  cooldown_sec: number
  cpu_temp_c: number | null
  last_ip: string
  last_heartbeat_at: string | null
}

export interface EmbeddingItem {
  embedding_uuid: string
  model_version: string
  dim: number
  quality_score: number
  source_photo_path: string
  created_at: string
}

export interface PersonItem {
  person_uuid: string
  person_no: string
  name: string
  gender: 'M' | 'F' | 'U'
  phone_masked: string
  department: string
  person_type: string
  home_building_id?: string
  room_no: string
  status: string
  embedding_count: number
  updated_at: string
}

export interface AccessGroup {
  group_id: string
  name: string
  scope_type: string
  member_count: number
}

export interface GroupDetails {
  group: AccessGroup
  targets: Array<{ id: string; target_type: string; target_id?: string; target_name: string }>
  members: Array<{
    person_uuid: string
    person_no: string
    name: string
    gender: string
    person_type: string
    valid_from: number
    valid_to: number
    schedule_json: Record<string, string>
  }>
}

export interface AccessLogItem {
  log_uuid: string
  device_code: string
  building_name: string
  person_name: string
  direction: string
  event_type: string
  liveness_status: string
  liveness_score: number
  similarity_score: number
  snapshot_path: string
  occurred_at: string
}

export interface AlertItem {
  alert_uuid: string
  device_code: string
  building_name: string
  alert_type: string
  severity: string
  detail_json: Record<string, unknown>
  resolved: boolean
  occurred_at: string
}

export interface OtaRelease {
  release_id: string
  artifact_type: string
  version: string
  arch: string
  size_bytes: number
  sha256: string
  ed25519_sig: string
  created_at: string
}

export interface OtaTask {
  task_uuid: string
  release_id: string
  version: string
  artifact_type: string
  device_id: string
  device_code: string
  status: string
  error_msg: string
  updated_at: string
}

export interface LateReturnItem {
  log_uuid: string
  person_uuid: string
  person_no: string
  person_name: string
  building_name: string
  room_no: string
  device_code: string
  direction: string
  occurred_at: string
  local_time_str: string
  late_minutes: number
}

export interface ConsecutiveAbsentItem {
  person_uuid: string
  person_no: string
  person_name: string
  building_name: string
  room_no: string
  dorm_state: 'IN_DORM' | 'OUTSIDE' | 'NO_RECORD'
  last_in_at?: string
  last_out_at?: string
  absent_days: number
  severity: 'WARN' | 'CRITICAL'
}

export interface CurfewStatsResponse {
  curfew_time: string
  morning_time: string
  absent_threshold: number
  lookback_days: number
  analyzed_students: number
  late_count: number
  absent_count: number
  outside_now_count: number
  late_returns: LateReturnItem[]
  consecutive_absent: ConsecutiveAbsentItem[]
}

export interface UserItem {
  id: string
  username: string
  role: 'SUPER_ADMIN' | 'GUARD'
  created_at: string
}

export interface CurfewPolicy {
  enabled: boolean
  curfew_time: string
  morning_time: string
  block_exit: boolean
  absent_threshold: number
}

export interface BatchImportRowResult {
  row: number
  person_no: string
  name: string
  status: 'ok' | 'error'
  error?: string
  person_uuid?: string
}

export interface BatchImportResult {
  total: number
  succeeded: number
  failed: number
  results: BatchImportRowResult[]
}

const TOKEN_KEY = 'facesentinel_admin_token'

export function getToken(): string {
  return localStorage.getItem(TOKEN_KEY) ?? ''
}

export function setToken(token: string) {
  if (token) {
    localStorage.setItem(TOKEN_KEY, token)
  } else {
    localStorage.removeItem(TOKEN_KEY)
  }
}

async function request<T>(path: string, init: RequestInit = {}): Promise<T> {
  const headers = new Headers(init.headers)
  const token = getToken()
  if (token) {
    headers.set('Authorization', `Bearer ${token}`)
  }
  const resp = await fetch(`/api/v1${path}`, { ...init, headers })
  const text = await resp.text()
  const data = text ? JSON.parse(text) : {}
  if (!resp.ok) {
    if (resp.status === 401 && path !== '/admin/login') {
      setToken('')
    }
    throw new Error(data.detail || `请求失败 (${resp.status})`)
  }
  return data as T
}

export async function downloadBlob(path: string, filename: string): Promise<void> {
  const headers = new Headers()
  const token = getToken()
  if (token) {
    headers.set('Authorization', `Bearer ${token}`)
  }
  const resp = await fetch(`/api/v1${path}`, { headers })
  if (!resp.ok) {
    throw new Error(`导出失败 (${resp.status})`)
  }
  const blob = await resp.blob()
  const url = URL.createObjectURL(blob)
  const a = document.createElement('a')
  a.href = url
  a.download = filename
  a.click()
  URL.revokeObjectURL(url)
}

export const api = {
  login: (username: string, password: string) =>
    request<{ access_token: string; username?: string; role?: string }>('/admin/login', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ username, password }),
    }),
  me: () => request<{ user_id: string; username: string; role: string }>('/admin/me'),
  users: () => request<UserItem[]>('/admin/users'),
  createUser: (body: { username: string; password: string; role: 'SUPER_ADMIN' | 'GUARD' }) =>
    request<UserItem>('/admin/users', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body),
    }),
  deleteUser: (userId: string) =>
    request<{ deleted: string }>(`/admin/users/${userId}`, { method: 'DELETE' }),
  changePassword: (old_password: string, new_password: string) =>
    request<{ changed: boolean }>('/admin/change-password', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ old_password, new_password }),
    }),
  overview: () => request<OverviewStats>('/admin/overview'),
  zones: () => request<Zone[]>('/admin/zones'),
  createZone: (body: { code: string; name: string; description: string }) =>
    request<Zone>('/admin/zones', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body),
    }),
  buildings: () => request<Building[]>('/admin/buildings'),
  createBuilding: (body: { zone_id: string; code: string; name: string; floors: number; gender_policy: string }) =>
    request<Building>('/admin/buildings', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body),
    }),
  devices: () => request<DeviceItem[]>('/admin/devices'),
  updateDevice: (
    deviceId: string,
    body: {
      name?: string
      direction?: string
      building_id?: string
      status?: string
      liveness_threshold?: number
      match_threshold?: number
      cooldown_sec?: number
    },
  ) =>
    request<DeviceItem>(`/admin/devices/${deviceId}`, {
      method: 'PATCH',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body),
    }),
  deleteDevice: (deviceId: string) =>
    request<{ deleted: string }>(`/admin/devices/${deviceId}`, { method: 'DELETE' }),
  pendingPairings: () => request<PendingPairing[]>('/admin/devices/pairing'),
  approvePairing: (body: { pairing_code: string; device_code: string; name: string; building_id: string; direction: string }) =>
    request<DeviceItem>('/admin/devices/pair/approve', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body),
    }),
  sendCommand: (deviceId: string, action: string, params: Record<string, unknown> = {}) =>
    request<{ dispatched: boolean }>(`/admin/devices/${deviceId}/command`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ action, params, ttl_sec: 30 }),
    }),
  persons: (params: { keyword?: string; building_id?: string; status?: string; limit?: number } = {}) => {
    const qs = new URLSearchParams()
    qs.set('limit', String(params.limit ?? 200))
    if (params.keyword?.trim()) qs.set('keyword', params.keyword.trim())
    if (params.building_id) qs.set('building_id', params.building_id)
    if (params.status) qs.set('status', params.status)
    return request<PersonItem[]>(`/admin/persons?${qs.toString()}`)
  },
  enrollPerson: (form: FormData) =>
    request<PersonItem>('/admin/persons/enroll', { method: 'POST', body: form }),
  updatePerson: (
    personUuid: string,
    body: {
      name: string
      gender: string
      phone_masked: string
      department: string
      person_type: string
      home_building_id: string
      room_no: string
      status: string
    },
  ) =>
    request<PersonItem>(`/admin/persons/${personUuid}`, {
      method: 'PUT',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body),
    }),
  personEmbeddings: (personUuid: string) =>
    request<EmbeddingItem[]>(`/admin/persons/${personUuid}/embeddings`),
  addPersonEmbedding: (personUuid: string, form: FormData) =>
    request<EmbeddingItem>(`/admin/persons/${personUuid}/embeddings`, { method: 'POST', body: form }),
  deletePersonEmbedding: (personUuid: string, embeddingUuid: string) =>
    request<{ deleted: string }>(`/admin/persons/${personUuid}/embeddings/${embeddingUuid}`, { method: 'DELETE' }),
  batchImportPersons: (form: FormData) =>
    request<BatchImportResult>('/admin/persons/batch-import', { method: 'POST', body: form }),
  deletePerson: (personUuid: string) =>
    request<{ deleted: string }>(`/admin/persons/${personUuid}`, { method: 'DELETE' }),
  personPhotoUrl: (personUuid: string) =>
    `/api/v1/admin/persons/${personUuid}/photo?token=${encodeURIComponent(getToken())}`,
  groups: () => request<AccessGroup[]>('/admin/groups'),
  createGroup: (body: { name: string; scope_type: string }) =>
    request<AccessGroup>('/admin/groups', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body),
    }),
  deleteGroup: (groupId: string) =>
    request<{ deleted: string }>(`/admin/groups/${groupId}`, { method: 'DELETE' }),
  groupDetails: (groupId: string) => request<GroupDetails>(`/admin/groups/${groupId}/details`),
  bindGroupTarget: (groupId: string, target_type: string, target_id?: string) =>
    request<{ bound: boolean }>(`/admin/groups/${groupId}/targets`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ target_type, target_id: target_id || null }),
    }),
  unbindGroupTarget: (groupId: string, targetId: string) =>
    request<{ unbound: boolean }>(`/admin/groups/${groupId}/targets/${targetId}`, { method: 'DELETE' }),
  addGroupMember: (groupId: string, body: { person_uuid: string; valid_from?: number; valid_to?: number; schedule_json?: Record<string, string> }) =>
    request<{ added: boolean }>(`/admin/groups/${groupId}/members`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body),
    }),
  removeGroupMember: (groupId: string, personUuid: string) =>
    request<{ removed: boolean }>(`/admin/groups/${groupId}/members/${personUuid}`, { method: 'DELETE' }),
  logs: (params: { device_id?: string; event_type?: string; direction?: string; keyword?: string; limit?: number } = {}) => {
    const qs = new URLSearchParams()
    qs.set('limit', String(params.limit ?? 100))
    if (params.device_id) qs.set('device_id', params.device_id)
    if (params.event_type) qs.set('event_type', params.event_type)
    if (params.direction) qs.set('direction', params.direction)
    if (params.keyword?.trim()) qs.set('keyword', params.keyword.trim())
    return request<AccessLogItem[]>(`/admin/logs?${qs.toString()}`)
  },
  exportLogsCsv: (params: { device_id?: string; event_type?: string; direction?: string; keyword?: string } = {}) => {
    const qs = new URLSearchParams()
    if (params.device_id) qs.set('device_id', params.device_id)
    if (params.event_type) qs.set('event_type', params.event_type)
    if (params.direction) qs.set('direction', params.direction)
    if (params.keyword?.trim()) qs.set('keyword', params.keyword.trim())
    const suffix = qs.toString() ? `?${qs.toString()}` : ''
    return downloadBlob(`/admin/logs/export${suffix}`, 'access_logs.csv')
  },
  exportCurfewCsv: (params: {
    curfew_time?: string
    morning_time?: string
    absent_days?: number
    lookback_days?: number
    building_id?: string
  } = {}) => {
    const qs = new URLSearchParams()
    if (params.curfew_time) qs.set('curfew_time', params.curfew_time)
    if (params.morning_time) qs.set('morning_time', params.morning_time)
    if (params.absent_days) qs.set('absent_days', String(params.absent_days))
    if (params.lookback_days) qs.set('lookback_days', String(params.lookback_days))
    if (params.building_id) qs.set('building_id', params.building_id)
    const suffix = qs.toString() ? `?${qs.toString()}` : ''
    return downloadBlob(`/admin/dorm/curfew-stats/export${suffix}`, 'dorm_curfew_report.csv')
  },
  alerts: () => request<AlertItem[]>('/admin/alerts?limit=100'),
  resolveAlert: (alertUuid: string) =>
    request<{ resolved: boolean }>(`/admin/alerts/${alertUuid}/resolve`, { method: 'POST' }),
  snapshotUrl: (relPath: string) =>
    `/api/v1/admin/snapshots/${relPath}?token=${encodeURIComponent(getToken())}`,
  otaReleases: () => request<OtaRelease[]>('/admin/ota/releases'),
  createOtaRelease: (form: FormData) =>
    request<OtaRelease>('/admin/ota/releases', { method: 'POST', body: form }),
  rolloutOta: (releaseId: string, device_ids: string[]) =>
    request<OtaTask[]>(`/admin/ota/releases/${releaseId}/rollout`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ device_ids }),
    }),
  otaTasks: () => request<OtaTask[]>('/admin/ota/tasks'),
  curfewStats: (params: {
    curfew_time?: string
    morning_time?: string
    absent_days?: number
    lookback_days?: number
    building_id?: string
  } = {}) => {
    const qs = new URLSearchParams()
    if (params.curfew_time) qs.set('curfew_time', params.curfew_time)
    if (params.morning_time) qs.set('morning_time', params.morning_time)
    if (params.absent_days) qs.set('absent_days', String(params.absent_days))
    if (params.lookback_days) qs.set('lookback_days', String(params.lookback_days))
    if (params.building_id) qs.set('building_id', params.building_id)
    const suffix = qs.toString() ? `?${qs.toString()}` : ''
    return request<CurfewStatsResponse>(`/admin/dorm/curfew-stats${suffix}`)
  },
  curfewPolicy: () => request<CurfewPolicy>('/admin/dorm/curfew-policy'),
  updateCurfewPolicy: (body: CurfewPolicy) =>
    request<CurfewPolicy>('/admin/dorm/curfew-policy', {
      method: 'PUT',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body),
    }),
}
