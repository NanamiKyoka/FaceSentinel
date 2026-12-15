import { computed, ref } from 'vue'
import {
  api,
  getToken,
  setToken,
  type AccessGroup,
  type AccessLogItem,
  type AlertItem,
  type BatchImportResult,
  type Building,
  type CurfewPolicy,
  type CurfewStatsResponse,
  type DeviceItem,
  type EmbeddingItem,
  type GroupDetails,
  type OtaRelease,
  type OtaTask,
  type OverviewStats,
  type PendingPairing,
  type PersonItem,
  type UserItem,
  type Zone,
} from '../api'

export type TabKey = 'overview' | 'curfew' | 'devices' | 'persons' | 'groups' | 'ota'

export const TAB_META: Record<TabKey, { title: string; subtitle: string; adminOnly?: boolean }> = {
  overview: { title: '总览与告警面板', subtitle: '全校门禁运行态势、设备告警与实时通行流水' },
  curfew: { title: '晚归与连续未归预警', subtitle: '宿舍归寝规则、未归名单推算与晚归通行明细' },
  devices: { title: '楼栋与设备', subtitle: '园区楼栋拓扑、终端配对审批与远程控制' },
  persons: { title: '人员统一建档', subtitle: '单人建档、批量导入与底库特征管理', adminOnly: true },
  groups: { title: '权限与时段组', subtitle: '门禁作用范围绑定与人员通行时段授权', adminOnly: true },
  ota: { title: 'OTA 升级中心', subtitle: '签名固件包发布、灰度下发与状态机追踪', adminOnly: true },
}

function decodeJwtClaims(tok: string): { username: string; role: string } {
  try {
    const part = tok.split('.')[1]
    if (!part) return { username: '', role: '' }
    const b64 = part.replace(/-/g, '+').replace(/_/g, '/')
    const jsonStr = decodeURIComponent(
      atob(b64)
        .split('')
        .map((c) => '%' + ('00' + c.charCodeAt(0).toString(16)).slice(-2))
        .join(''),
    )
    const obj = JSON.parse(jsonStr)
    return { username: obj.username || '', role: obj.role || '' }
  } catch {
    return { username: '', role: '' }
  }
}

export function fmtTime(iso: string | number | null | undefined): string {
  if (!iso) return '-'
  const d = typeof iso === 'number' ? new Date(iso * 1000) : new Date(iso)
  if (Number.isNaN(d.getTime())) return String(iso)
  return d.toLocaleString('zh-CN', { hour12: false })
}

export function formatAlertDetail(a: AlertItem): string {
  const d = a.detail_json || {}
  if (a.alert_type === 'HIGH_TEMP' && d.cpu_temp_c !== undefined) return `温度 ${Number(d.cpu_temp_c).toFixed(1)}°C`
  if (a.alert_type === 'DOOR_TIMEOUT' && d.open_seconds !== undefined) return `门开启 ${d.open_seconds} 秒`
  if (a.alert_type === 'SPOOF_BURST' && d.spoof_count !== undefined) return `60秒内拦截 ${d.spoof_count} 次 (${d.latest_type ?? '-'})`
  if (a.alert_type === 'LATE_RETURN') return `${d.person_name ?? '-'} 晚归 ${d.late_minutes ?? 0} 分钟`
  if (a.alert_type === 'OTA_ROLLBACK') return `${d.artifact_type ?? 'APP'} ${d.to_version ?? ''} · ${d.error_msg ?? '回滚'}`
  if (a.alert_type === 'OFFLINE' && d.reason) return `原因: ${d.reason}`
  const text = JSON.stringify(d)
  return text === '{}' ? '-' : text
}

const token = ref(getToken())
const initialClaims = decodeJwtClaims(token.value)
const currentUsername = ref(initialClaims.username)
const currentRole = ref(initialClaims.role || 'SUPER_ADMIN')
const isAdmin = computed(() => currentRole.value === 'SUPER_ADMIN')
const activeTab = ref<TabKey>('overview')
const statusMessage = ref('')
const errorMessage = ref('')
const busy = ref(false)
const initialLoading = ref(false)
const hasLoadedOnce = ref(false)

const overview = ref<OverviewStats | null>(null)
const zones = ref<Zone[]>([])
const buildings = ref<Building[]>([])
const pendingPairings = ref<PendingPairing[]>([])
const devices = ref<DeviceItem[]>([])
const persons = ref<PersonItem[]>([])
const groups = ref<AccessGroup[]>([])
const selectedGroupId = ref('')
const groupDetails = ref<GroupDetails | null>(null)
const logs = ref<AccessLogItem[]>([])
const alerts = ref<AlertItem[]>([])
const otaReleases = ref<OtaRelease[]>([])
const otaTasks = ref<OtaTask[]>([])
const adminUsers = ref<UserItem[]>([])
const curfewStats = ref<CurfewStatsResponse | null>(null)
const curfewPolicyLoaded = ref(false)
const curfewPolicyFlags = ref({ enabled: true, block_exit: false })
const curfewFilter = ref({
  curfew_time: '23:00',
  morning_time: '05:30',
  absent_days: 2,
  lookback_days: 7,
  building_id: '',
})

const logFilter = ref({ device_id: '', event_type: '', direction: '', keyword: '' })
const personFilter = ref({ keyword: '', building_id: '', status: '' })

const zoneForm = ref({ code: '', name: '', description: '' })
const buildingForm = ref({ zone_id: '', code: '', name: '', floors: 6, gender_policy: 'MIX' })
const pairForm = ref({ pairing_code: '', device_code: '', name: '', building_id: '', direction: 'IN' })
const newUserForm = ref<{ username: string; password: string; role: 'GUARD' | 'SUPER_ADMIN' }>({
  username: '',
  password: '',
  role: 'GUARD',
})
const enrollForm = ref({
  person_no: '',
  name: '',
  gender: 'M',
  phone_masked: '',
  department: '',
  person_type: 'STUDENT',
  home_building_id: '',
  room_no: '',
  group_id: '',
})
const groupForm = ref({ name: '', scope_type: 'BUILDING' })
const targetBindForm = ref({ target_type: 'BUILDING', target_id: '' })
const memberBindForm = ref({ person_uuid: '', valid_from: '', valid_to: '', start_time: '', end_time: '' })
const otaForm = ref({ artifact_type: 'APP', version: '', arch: 'linux-arm64', min_compatible_version: '0.2.0' })
const selectedRolloutReleaseId = ref('')
const selectedRolloutDeviceIds = ref<string[]>([])
const batchDefaultBuildingId = ref('')
const batchDefaultGroupId = ref('')
const batchImportResult = ref<BatchImportResult | null>(null)

const unresolvedAlerts = computed(() => alerts.value.filter((a) => !a.resolved))
const curfewBadgeCount = computed(() => (curfewStats.value ? curfewStats.value.late_count + curfewStats.value.absent_count : 0))

function notify(msg: string) {
  errorMessage.value = ''
  statusMessage.value = msg
}

function notifyError(err: unknown) {
  statusMessage.value = ''
  errorMessage.value = err instanceof Error ? err.message : String(err)
}

function clearNotice() {
  statusMessage.value = ''
  errorMessage.value = ''
}

async function loadGroupDetails() {
  if (!selectedGroupId.value) {
    groupDetails.value = null
    return
  }
  groupDetails.value = await api.groupDetails(selectedGroupId.value)
}

async function loadAll() {
  if (!token.value) return
  if (!hasLoadedOnce.value) {
    initialLoading.value = true
  }
  try {
    const me = await api.me()
    currentUsername.value = me.username
    currentRole.value = me.role
    const admin = me.role === 'SUPER_ADMIN'
    if (!admin && (activeTab.value === 'persons' || activeTab.value === 'groups' || activeTab.value === 'ota')) {
      activeTab.value = 'overview'
    }

    const [ov, zs, bs, ds, ps, ls, als, cs, cp] = await Promise.all([
      api.overview(),
      api.zones(),
      api.buildings(),
      api.devices(),
      api.persons(personFilter.value),
      api.logs(logFilter.value),
      api.alerts(),
      api.curfewStats(curfewFilter.value),
      api.curfewPolicy(),
    ])
    const [pp, gs, rels, tks, us] = admin
      ? await Promise.all([
          api.pendingPairings(),
          api.groups(),
          api.otaReleases(),
          api.otaTasks(),
          api.users(),
        ])
      : [[], [], [], [], []]

    overview.value = ov
    zones.value = zs
    buildings.value = bs
    pendingPairings.value = pp
    devices.value = ds
    persons.value = ps
    groups.value = gs
    logs.value = ls
    alerts.value = als
    otaReleases.value = rels
    otaTasks.value = tks
    adminUsers.value = us
    curfewStats.value = cs
    hasLoadedOnce.value = true

    if (!curfewPolicyLoaded.value) {
      curfewPolicyLoaded.value = true
      curfewPolicyFlags.value.enabled = cp.enabled
      curfewPolicyFlags.value.block_exit = cp.block_exit
      curfewFilter.value.curfew_time = cp.curfew_time
      curfewFilter.value.morning_time = cp.morning_time
      curfewFilter.value.absent_days = cp.absent_threshold
    }

    if (!buildingForm.value.zone_id && zs.length > 0) buildingForm.value.zone_id = zs[0].id
    if (!pairForm.value.building_id && bs.length > 0) pairForm.value.building_id = bs[0].id
    if (!targetBindForm.value.target_id && bs.length > 0) targetBindForm.value.target_id = bs[0].id
    if (!selectedGroupId.value && gs.length > 0) {
      selectedGroupId.value = gs[0].group_id
      await loadGroupDetails()
    } else if (selectedGroupId.value) {
      await loadGroupDetails()
    }
    if (!selectedRolloutReleaseId.value && rels.length > 0) {
      selectedRolloutReleaseId.value = rels[0].release_id
    }
  } catch (err) {
    if (!getToken()) {
      token.value = ''
    } else {
      notifyError(err)
    }
  } finally {
    initialLoading.value = false
  }
}

async function handleLogin(username: string, password: string) {
  busy.value = true
  try {
    const res = await api.login(username.trim(), password)
    setToken(res.access_token)
    token.value = res.access_token
    const claims = decodeJwtClaims(res.access_token)
    currentUsername.value = res.username || claims.username
    currentRole.value = res.role || claims.role || 'SUPER_ADMIN'
    activeTab.value = 'overview'
    hasLoadedOnce.value = false
    notify(`登录成功 (${currentRole.value === 'SUPER_ADMIN' ? '管理员' : '门卫'})`)
    await loadAll()
  } catch (err) {
    notifyError(err)
    throw err
  } finally {
    busy.value = false
  }
}

function handleLogout() {
  setToken('')
  token.value = ''
  currentUsername.value = ''
  currentRole.value = 'SUPER_ADMIN'
  hasLoadedOnce.value = false
  clearNotice()
}

export function useSentinelState() {
  return {
    token,
    currentUsername,
    currentRole,
    isAdmin,
    activeTab,
    statusMessage,
    errorMessage,
    busy,
    initialLoading,
    overview,
    zones,
    buildings,
    pendingPairings,
    devices,
    persons,
    groups,
    selectedGroupId,
    groupDetails,
    logs,
    alerts,
    otaReleases,
    otaTasks,
    adminUsers,
    curfewStats,
    curfewPolicyFlags,
    curfewFilter,
    logFilter,
    personFilter,
    zoneForm,
    buildingForm,
    pairForm,
    newUserForm,
    enrollForm,
    groupForm,
    targetBindForm,
    memberBindForm,
    otaForm,
    selectedRolloutReleaseId,
    selectedRolloutDeviceIds,
    batchDefaultBuildingId,
    batchDefaultGroupId,
    batchImportResult,
    unresolvedAlerts,
    curfewBadgeCount,
    notify,
    notifyError,
    clearNotice,
    loadAll,
    loadGroupDetails,
    handleLogin,
    handleLogout,
  }
}

export type {
  AccessGroup,
  AccessLogItem,
  AlertItem,
  Building,
  CurfewPolicy,
  DeviceItem,
  EmbeddingItem,
  OtaRelease,
  OtaTask,
  PendingPairing,
  PersonItem,
  UserItem,
  Zone,
}
