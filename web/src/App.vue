<script setup lang="ts">
import { computed, onMounted, onUnmounted, ref } from 'vue'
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
} from './api'

type TabKey = 'overview' | 'curfew' | 'devices' | 'persons' | 'groups' | 'ota'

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

const token = ref(getToken())
const initialClaims = decodeJwtClaims(token.value)
const currentUsername = ref(initialClaims.username)
const currentRole = ref(initialClaims.role || 'SUPER_ADMIN')
const isAdmin = computed(() => currentRole.value === 'SUPER_ADMIN')
const activeTab = ref<TabKey>('overview')
const statusMessage = ref('')
const errorMessage = ref('')
const busy = ref(false)

const loginUsername = ref('')
const loginPassword = ref('')
const showPassword = ref(false)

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
const newUserForm = ref<{ username: string; password: string; role: 'GUARD' | 'SUPER_ADMIN' }>({
  username: '',
  password: '',
  role: 'GUARD',
})
const curfewStats = ref<CurfewStatsResponse | null>(null)
const curfewPolicyLoaded = ref(false)
const curfewPolicyFlags = ref({
  enabled: true,
  block_exit: false,
})
const curfewFilter = ref({
  curfew_time: '23:00',
  morning_time: '05:30',
  absent_days: 2,
  lookback_days: 7,
  building_id: '',
})
const batchZipFile = ref<File | null>(null)
const batchDefaultBuildingId = ref('')
const batchDefaultGroupId = ref('')
const batchImportResult = ref<BatchImportResult | null>(null)

const zoneForm = ref({ code: '', name: '', description: '' })
const buildingForm = ref({ zone_id: '', code: '', name: '', floors: 6, gender_policy: 'MIX' })
const pairForm = ref({ pairing_code: '', device_code: '', name: '', building_id: '', direction: 'IN' })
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
const enrollPhoto = ref<File | null>(null)
const enrollPreviewUrl = ref('')

const groupForm = ref({ name: '', scope_type: 'BUILDING' })
const targetBindForm = ref({ target_type: 'BUILDING', target_id: '' })
const memberBindForm = ref({ person_uuid: '', valid_from: '', valid_to: '', start_time: '', end_time: '' })

const otaForm = ref({ artifact_type: 'APP', version: '', arch: 'linux-arm64', min_compatible_version: '0.2.0' })
const otaFile = ref<File | null>(null)
const selectedRolloutReleaseId = ref('')
const selectedRolloutDeviceIds = ref<string[]>([])

const confirmDeleteDialog = ref<HTMLDialogElement | null>(null)
const pendingDeletePerson = ref<PersonItem | null>(null)

const pairDialog = ref<HTMLDialogElement | null>(null)

const logFilter = ref({ device_id: '', event_type: '', direction: '', keyword: '' })
const personFilter = ref({ keyword: '', building_id: '', status: '' })

const deviceConfigDialog = ref<HTMLDialogElement | null>(null)
const deviceConfigForm = ref({
  device_id: '',
  device_code: '',
  name: '',
  building_id: '',
  direction: 'IN',
  status: 'OFFLINE',
  liveness_threshold: 0.52,
  match_threshold: 0.363,
  cooldown_sec: 4,
})

const editPersonDialog = ref<HTMLDialogElement | null>(null)
const editPersonForm = ref({
  person_uuid: '',
  person_no: '',
  name: '',
  gender: 'M',
  phone_masked: '',
  department: '',
  person_type: 'STUDENT',
  home_building_id: '',
  room_no: '',
  status: 'ACTIVE',
})

const embeddingsDialog = ref<HTMLDialogElement | null>(null)
const activeEmbeddingsPerson = ref<PersonItem | null>(null)
const activeEmbeddings = ref<EmbeddingItem[]>([])
const newEmbeddingPhoto = ref<File | null>(null)

const changePwdDialog = ref<HTMLDialogElement | null>(null)
const changePwdForm = ref({ old_password: '', new_password: '', confirm_password: '' })

let refreshTimer: number | undefined

const unresolvedAlerts = computed(() => alerts.value.filter((a) => !a.resolved))
const curfewBadgeCount = computed(() => (curfewStats.value ? curfewStats.value.late_count + curfewStats.value.absent_count : 0))
const currentTabTitle = computed(() => {
  const titles: Record<TabKey, string> = {
    overview: '总览与告警面板',
    curfew: '晚归与连续未归预警',
    devices: '楼栋与设备配对',
    persons: '人员统一建档',
    groups: '权限与时段组',
    ota: 'OTA 升级中心',
  }
  return titles[activeTab.value]
})

function notify(msg: string) {
  errorMessage.value = ''
  statusMessage.value = msg
}

function notifyError(err: unknown) {
  statusMessage.value = ''
  errorMessage.value = err instanceof Error ? err.message : String(err)
}

function fmtTime(iso: string | number | null | undefined): string {
  if (!iso) return '-'
  const d = typeof iso === 'number' ? new Date(iso * 1000) : new Date(iso)
  if (Number.isNaN(d.getTime())) return String(iso)
  return d.toLocaleString('zh-CN', { hour12: false })
}

async function loadAll() {
  if (!token.value) return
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
  }
}

async function loadGroupDetails() {
  if (!selectedGroupId.value) {
    groupDetails.value = null
    return
  }
  groupDetails.value = await api.groupDetails(selectedGroupId.value)
}

async function handleLogin() {
  busy.value = true
  try {
    const res = await api.login(loginUsername.value.trim(), loginPassword.value)
    setToken(res.access_token)
    token.value = res.access_token
    const claims = decodeJwtClaims(res.access_token)
    currentUsername.value = res.username || claims.username
    currentRole.value = res.role || claims.role || 'SUPER_ADMIN'
    activeTab.value = 'overview'
    loginPassword.value = ''
    notify(`登录成功 (${currentRole.value === 'SUPER_ADMIN' ? '管理员' : '门卫'})`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

function handleLogout() {
  setToken('')
  token.value = ''
  currentUsername.value = ''
  currentRole.value = 'SUPER_ADMIN'
}

function openChangePassword() {
  changePwdForm.value = { old_password: '', new_password: '', confirm_password: '' }
  changePwdDialog.value?.showModal()
}

async function submitChangePassword() {
  if (changePwdForm.value.new_password.length < 8) {
    notifyError(new Error('新密码长度至少 8 位'))
    return
  }
  if (changePwdForm.value.new_password !== changePwdForm.value.confirm_password) {
    notifyError(new Error('两次输入的新密码不一致'))
    return
  }
  busy.value = true
  try {
    await api.changePassword(changePwdForm.value.old_password, changePwdForm.value.new_password)
    changePwdDialog.value?.close()
    notify('管理员密码已更新')
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function submitZone() {
  busy.value = true
  try {
    await api.createZone(zoneForm.value)
    zoneForm.value = { code: '', name: '', description: '' }
    notify('宿舍园区已创建')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function submitBuilding() {
  busy.value = true
  try {
    await api.createBuilding(buildingForm.value)
    buildingForm.value.code = ''
    buildingForm.value.name = ''
    notify('宿舍楼栋已创建')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

function openApprovePairing(p: PendingPairing) {
  pairForm.value.pairing_code = p.pairing_code
  pairForm.value.device_code = ''
  pairForm.value.name = ''
  if (!pairForm.value.building_id && buildings.value.length > 0) {
    pairForm.value.building_id = buildings.value[0].id
  }
  pairDialog.value?.showModal()
}

async function submitApprovePairing() {
  busy.value = true
  try {
    await api.approvePairing(pairForm.value)
    pairDialog.value?.close()
    notify(`设备 ${pairForm.value.device_code} 已完成配对绑定`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function sendDeviceCmd(deviceId: string, action: string, extraParams: Record<string, unknown> = {}) {
  busy.value = true
  try {
    const params = action === 'OPEN_DOOR'
      ? { duration_ms: 3000, operator: currentUsername.value || 'web', ...extraParams }
      : { operator: currentUsername.value || 'web', ...extraParams }
    await api.sendCommand(deviceId, action, params)
    notify(`指令 ${action} 已通过 MQTT 下发`)
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function submitCreateUser() {
  busy.value = true
  try {
    await api.createUser({
      username: newUserForm.value.username.trim(),
      password: newUserForm.value.password,
      role: newUserForm.value.role,
    })
    newUserForm.value = { username: '', password: '', role: 'GUARD' }
    notify('账号已创建')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function removeUser(u: UserItem) {
  if (!window.confirm(`确认删除账号 ${u.username}？`)) return
  busy.value = true
  try {
    await api.deleteUser(u.id)
    notify(`账号 ${u.username} 已删除`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

function formatAlertDetail(a: AlertItem): string {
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

function openDeviceConfig(d: DeviceItem) {
  deviceConfigForm.value = {
    device_id: d.device_id,
    device_code: d.device_code,
    name: d.name,
    building_id: d.building_id,
    direction: d.direction,
    status: d.status === 'DISABLED' ? 'DISABLED' : 'ONLINE',
    liveness_threshold: Number(d.liveness_threshold ?? 0.52),
    match_threshold: Number(d.match_threshold ?? 0.363),
    cooldown_sec: Number(d.cooldown_sec ?? 4),
  }
  deviceConfigDialog.value?.showModal()
}

async function submitDeviceConfig() {
  busy.value = true
  try {
    await api.updateDevice(deviceConfigForm.value.device_id, {
      name: deviceConfigForm.value.name,
      building_id: deviceConfigForm.value.building_id,
      direction: deviceConfigForm.value.direction,
      status: deviceConfigForm.value.status === 'DISABLED' ? 'DISABLED' : 'OFFLINE',
      liveness_threshold: Number(deviceConfigForm.value.liveness_threshold),
      match_threshold: Number(deviceConfigForm.value.match_threshold),
      cooldown_sec: Number(deviceConfigForm.value.cooldown_sec),
    })
    deviceConfigDialog.value?.close()
    notify(`设备 ${deviceConfigForm.value.device_code} 配置已保存并下发`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function removeDevice(d: DeviceItem) {
  busy.value = true
  try {
    await api.deleteDevice(d.device_id)
    notify(`已删除无历史流水的设备 ${d.device_code}`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function applyLogFilter() {
  busy.value = true
  try {
    logs.value = await api.logs(logFilter.value)
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function resetLogFilter() {
  logFilter.value = { device_id: '', event_type: '', direction: '', keyword: '' }
  await applyLogFilter()
}

async function exportLogs() {
  try {
    await api.exportLogsCsv(logFilter.value)
    notify('已导出通行流水 CSV')
  } catch (err) {
    notifyError(err)
  }
}

async function exportCurfew() {
  try {
    await api.exportCurfewCsv(curfewFilter.value)
    notify('已导出晚归与连续未归预警 CSV')
  } catch (err) {
    notifyError(err)
  }
}

async function applyPersonFilter() {
  busy.value = true
  try {
    persons.value = await api.persons(personFilter.value)
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

function openEditPerson(p: PersonItem) {
  editPersonForm.value = {
    person_uuid: p.person_uuid,
    person_no: p.person_no,
    name: p.name,
    gender: p.gender,
    phone_masked: p.phone_masked || '',
    department: p.department || '',
    person_type: p.person_type,
    home_building_id: p.home_building_id || '',
    room_no: p.room_no || '',
    status: p.status || 'ACTIVE',
  }
  editPersonDialog.value?.showModal()
}

async function submitEditPerson() {
  busy.value = true
  try {
    await api.updatePerson(editPersonForm.value.person_uuid, {
      name: editPersonForm.value.name,
      gender: editPersonForm.value.gender,
      phone_masked: editPersonForm.value.phone_masked,
      department: editPersonForm.value.department,
      person_type: editPersonForm.value.person_type,
      home_building_id: editPersonForm.value.home_building_id,
      room_no: editPersonForm.value.room_no,
      status: editPersonForm.value.status,
    })
    editPersonDialog.value?.close()
    notify(`人员 ${editPersonForm.value.name} 资料与状态已更新并触发同步`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function openPersonEmbeddings(p: PersonItem) {
  activeEmbeddingsPerson.value = p
  newEmbeddingPhoto.value = null
  try {
    activeEmbeddings.value = await api.personEmbeddings(p.person_uuid)
    embeddingsDialog.value?.showModal()
  } catch (err) {
    notifyError(err)
  }
}

function onExtraEmbeddingSelected(ev: Event) {
  const input = ev.target as HTMLInputElement
  newEmbeddingPhoto.value = input.files?.[0] ?? null
}

async function submitAddEmbedding() {
  if (!activeEmbeddingsPerson.value || !newEmbeddingPhoto.value) return
  busy.value = true
  try {
    const fd = new FormData()
    fd.append('photo', newEmbeddingPhoto.value)
    await api.addPersonEmbedding(activeEmbeddingsPerson.value.person_uuid, fd)
    newEmbeddingPhoto.value = null
    activeEmbeddings.value = await api.personEmbeddings(activeEmbeddingsPerson.value.person_uuid)
    notify(`已为 ${activeEmbeddingsPerson.value.name} 追加人脸特征并通知门禁同步`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function removeEmbedding(embUuid: string) {
  if (!activeEmbeddingsPerson.value) return
  busy.value = true
  try {
    await api.deletePersonEmbedding(activeEmbeddingsPerson.value.person_uuid, embUuid)
    activeEmbeddings.value = await api.personEmbeddings(activeEmbeddingsPerson.value.person_uuid)
    notify('已移除该特征并下发增量同步')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function removeGroup() {
  if (!selectedGroupId.value) return
  busy.value = true
  try {
    await api.deleteGroup(selectedGroupId.value)
    selectedGroupId.value = ''
    groupDetails.value = null
    notify('权限组已删除并同步回收对应权限')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function unbindTarget(targetId: string) {
  if (!selectedGroupId.value) return
  busy.value = true
  try {
    await api.unbindGroupTarget(selectedGroupId.value, targetId)
    notify('已解绑门禁范围并下发权限回收')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

function onPhotoSelected(ev: Event) {
  const input = ev.target as HTMLInputElement
  const file = input.files?.[0] ?? null
  enrollPhoto.value = file
  if (enrollPreviewUrl.value) URL.revokeObjectURL(enrollPreviewUrl.value)
  enrollPreviewUrl.value = file ? URL.createObjectURL(file) : ''
}

async function loadCurfewStats() {
  busy.value = true
  try {
    curfewStats.value = await api.curfewStats(curfewFilter.value)
    notify('已完成宿舍晚归与连续未归统计分析')
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function saveCurfewPolicy() {
  busy.value = true
  try {
    const saved: CurfewPolicy = await api.updateCurfewPolicy({
      enabled: curfewPolicyFlags.value.enabled,
      curfew_time: curfewFilter.value.curfew_time,
      morning_time: curfewFilter.value.morning_time,
      block_exit: curfewPolicyFlags.value.block_exit,
      absent_threshold: curfewFilter.value.absent_days,
    })
    curfewPolicyFlags.value.enabled = saved.enabled
    curfewPolicyFlags.value.block_exit = saved.block_exit
    curfewFilter.value.curfew_time = saved.curfew_time
    curfewFilter.value.morning_time = saved.morning_time
    curfewFilter.value.absent_days = saved.absent_threshold
    curfewStats.value = await api.curfewStats(curfewFilter.value)
    notify(`全校宵禁策略已保存并下发边缘门禁 (${saved.curfew_time} ~ ${saved.morning_time})`)
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

function onBatchZipSelected(ev: Event) {
  const input = ev.target as HTMLInputElement
  batchZipFile.value = input.files?.[0] ?? null
}

function downloadCsvTemplate() {
  const csv = '\uFEFFperson_no,name,gender,person_type,department,building_code,room_no,phone_masked,photo,group_name\n20260002,李明,M,STUDENT,计算机学院,E3,305,138****0002,20260002.jpg,东3栋学生组\n'
  const blob = new Blob([csv], { type: 'text/csv;charset=utf-8;' })
  const url = URL.createObjectURL(blob)
  const a = document.createElement('a')
  a.href = url
  a.download = 'persons_template.csv'
  a.click()
  URL.revokeObjectURL(url)
}

async function submitBatchImport() {
  if (!batchZipFile.value) {
    notifyError(new Error('请先选择包含 CSV 与照片的 ZIP 压缩包'))
    return
  }
  busy.value = true
  try {
    const fd = new FormData()
    fd.append('file', batchZipFile.value)
    if (batchDefaultBuildingId.value) fd.append('default_building_id', batchDefaultBuildingId.value)
    if (batchDefaultGroupId.value) fd.append('default_group_id', batchDefaultGroupId.value)
    const res = await api.batchImportPersons(fd)
    batchImportResult.value = res
    notify(`批量建档完成：总计 ${res.total} 条，成功 ${res.succeeded}，失败 ${res.failed}`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function submitEnrollPerson() {
  if (!enrollPhoto.value) {
    notifyError(new Error('请先选择人脸照片'))
    return
  }
  busy.value = true
  try {
    const fd = new FormData()
    fd.append('person_no', enrollForm.value.person_no.trim())
    fd.append('name', enrollForm.value.name.trim())
    fd.append('gender', enrollForm.value.gender)
    fd.append('phone_masked', enrollForm.value.phone_masked.trim())
    fd.append('department', enrollForm.value.department.trim())
    fd.append('person_type', enrollForm.value.person_type)
    if (enrollForm.value.home_building_id) fd.append('home_building_id', enrollForm.value.home_building_id)
    if (enrollForm.value.room_no.trim()) fd.append('room_no', enrollForm.value.room_no.trim())
    if (enrollForm.value.group_id) fd.append('group_id', enrollForm.value.group_id)
    fd.append('photo', enrollPhoto.value)

    await api.enrollPerson(fd)
    enrollForm.value.person_no = ''
    enrollForm.value.name = ''
    enrollForm.value.room_no = ''
    enrollPhoto.value = null
    if (enrollPreviewUrl.value) {
      URL.revokeObjectURL(enrollPreviewUrl.value)
      enrollPreviewUrl.value = ''
    }
    notify('建档成功：已完成人脸质量检测、SFace 特征提取并推送给对应门禁')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

function askDeletePerson(p: PersonItem) {
  pendingDeletePerson.value = p
  confirmDeleteDialog.value?.showModal()
}

async function handleConfirmDeleteClose() {
  const dlg = confirmDeleteDialog.value
  if (!dlg) return
  const ret = dlg.returnValue
  dlg.returnValue = ''
  if (ret !== 'delete' || !pendingDeletePerson.value) {
    pendingDeletePerson.value = null
    return
  }
  const target = pendingDeletePerson.value
  pendingDeletePerson.value = null
  busy.value = true
  try {
    await api.deletePerson(target.person_uuid)
    notify(`已注销 ${target.name} 并向边缘门禁下发删除墓碑`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function submitGroup() {
  busy.value = true
  try {
    const created = await api.createGroup(groupForm.value)
    groupForm.value.name = ''
    selectedGroupId.value = created.group_id
    notify(`权限组 ${created.name} 已创建`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function submitBindTarget() {
  if (!selectedGroupId.value) return
  busy.value = true
  try {
    const tid = targetBindForm.value.target_type === 'GLOBAL' ? undefined : targetBindForm.value.target_id
    await api.bindGroupTarget(selectedGroupId.value, targetBindForm.value.target_type, tid)
    notify('已绑定权限组作用范围并触发增量同步')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function submitAddGroupMember() {
  if (!selectedGroupId.value || !memberBindForm.value.person_uuid) return
  busy.value = true
  try {
    const body: { person_uuid: string; valid_from?: number; valid_to?: number; schedule_json?: Record<string, string> } = {
      person_uuid: memberBindForm.value.person_uuid,
    }
    if (memberBindForm.value.valid_from) {
      body.valid_from = Math.floor(new Date(memberBindForm.value.valid_from).getTime() / 1000)
    }
    if (memberBindForm.value.valid_to) {
      body.valid_to = Math.floor(new Date(memberBindForm.value.valid_to).getTime() / 1000)
    }
    if (memberBindForm.value.start_time && memberBindForm.value.end_time) {
      body.schedule_json = { start: memberBindForm.value.start_time, end: memberBindForm.value.end_time }
    }
    await api.addGroupMember(selectedGroupId.value, body)
    notify('已将人员加入权限组并通知边缘端')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function removeMember(personUuid: string) {
  if (!selectedGroupId.value) return
  busy.value = true
  try {
    await api.removeGroupMember(selectedGroupId.value, personUuid)
    notify('已移出权限组并下发同步撤销')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function resolveAlert(alertUuid: string) {
  try {
    await api.resolveAlert(alertUuid)
    await loadAll()
  } catch (err) {
    notifyError(err)
  }
}

function onOtaFileSelected(ev: Event) {
  const input = ev.target as HTMLInputElement
  otaFile.value = input.files?.[0] ?? null
}

async function submitOtaRelease() {
  if (!otaFile.value) {
    notifyError(new Error('请先选择升级包 (.tar.gz)'))
    return
  }
  busy.value = true
  try {
    const fd = new FormData()
    fd.append('artifact_type', otaForm.value.artifact_type)
    fd.append('version', otaForm.value.version.trim())
    fd.append('arch', otaForm.value.arch.trim())
    fd.append('min_compatible_version', otaForm.value.min_compatible_version.trim())
    fd.append('file', otaFile.value)
    const rel = await api.createOtaRelease(fd)
    selectedRolloutReleaseId.value = rel.release_id
    otaForm.value.version = ''
    otaFile.value = null
    notify(`OTA 版本 ${rel.version} 已发布并生成 Ed25519 签名`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function submitOtaRollout() {
  if (!selectedRolloutReleaseId.value || selectedRolloutDeviceIds.value.length === 0) {
    notifyError(new Error('请选择发布版本和至少一台目标设备'))
    return
  }
  busy.value = true
  try {
    await api.rolloutOta(selectedRolloutReleaseId.value, selectedRolloutDeviceIds.value)
    notify(`已向 ${selectedRolloutDeviceIds.value.length} 台设备下发 OTA 升级任务`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

onMounted(() => {
  if (token.value) {
    loadAll()
  }
  refreshTimer = window.setInterval(() => {
    if (token.value) loadAll()
  }, 10000)
})

onUnmounted(() => {
  if (refreshTimer) window.clearInterval(refreshTimer)
})
</script>

<template>
  <div v-if="!token" class="login-shell">
    <main class="card login-card">
      <div class="login-pill">
        <span class="nav-dot" style="background: var(--primary)"></span>
        <span>FaceSentinel Cloud Hub</span>
      </div>
      <h1 style="margin-top: 0; margin-bottom: 0.35rem; font-size: 1.45rem">FaceSentinel 管理中心</h1>
      <p style="color: var(--muted); font-size: 0.9rem; margin-top: 0; margin-bottom: 1.25rem">
        管理员: admin / facesentinel123 · 门卫: guard / guard123
      </p>
      <form @submit.prevent="handleLogin" method="post">
        <div class="field">
          <label for="login-username">账号</label>
          <input
            id="login-username"
            v-model="loginUsername"
            name="username"
            type="text"
            autocomplete="username"
            autocorrect="off"
            autocapitalize="none"
            spellcheck="false"
            enterkeyhint="next"
            required
          />
        </div>
        <div class="field">
          <label for="login-password">密码</label>
          <div class="password-row">
            <input
              id="login-password"
              v-model="loginPassword"
              name="password"
              :type="showPassword ? 'text' : 'password'"
              autocomplete="current-password"
              enterkeyhint="done"
              required
            />
            <button
              type="button"
              class="btn"
              :aria-pressed="showPassword"
              @click="showPassword = !showPassword"
            >
              {{ showPassword ? '隐藏' : '显示' }}
            </button>
          </div>
        </div>
        <div v-if="errorMessage" role="alert" style="color: var(--danger); margin-bottom: 0.75rem; font-size: 0.875rem">
          {{ errorMessage }}
        </div>
        <button type="submit" class="btn btn-primary" style="width: 100%" :disabled="busy">
          {{ busy ? '登录中...' : '登录管理中心' }}
        </button>
      </form>
    </main>
  </div>

  <div v-else class="layout">
    <aside class="sidebar">
      <div class="brand-header">
        <div class="brand-title">FaceSentinel Hub</div>
        <div class="brand-subtitle">校园宿舍门禁管理中心</div>
      </div>

      <nav class="sidebar-nav" aria-label="主导航">
        <button type="button" class="nav-btn" :class="{ active: activeTab === 'overview' }" :aria-current="activeTab === 'overview' ? 'page' : undefined" @click="activeTab = 'overview'">
          <span class="nav-btn-label"><span class="nav-dot" aria-hidden="true"></span><span>总览与告警</span></span>
          <span v-if="unresolvedAlerts.length" class="badge badge-err">{{ unresolvedAlerts.length }}</span>
        </button>
        <button type="button" class="nav-btn" :class="{ active: activeTab === 'curfew' }" :aria-current="activeTab === 'curfew' ? 'page' : undefined" @click="activeTab = 'curfew'">
          <span class="nav-btn-label"><span class="nav-dot" aria-hidden="true"></span><span>晚归与未归预警</span></span>
          <span v-if="curfewBadgeCount" class="badge badge-warn">{{ curfewBadgeCount }}</span>
        </button>
        <button type="button" class="nav-btn" :class="{ active: activeTab === 'devices' }" :aria-current="activeTab === 'devices' ? 'page' : undefined" @click="activeTab = 'devices'">
          <span class="nav-btn-label"><span class="nav-dot" aria-hidden="true"></span><span>{{ isAdmin ? '楼栋与设备' : '门禁远程控制' }}</span></span>
          <span v-if="isAdmin && pendingPairings.length" class="badge badge-warn">{{ pendingPairings.length }}</span>
        </button>
        <button v-if="isAdmin" type="button" class="nav-btn" :class="{ active: activeTab === 'persons' }" :aria-current="activeTab === 'persons' ? 'page' : undefined" @click="activeTab = 'persons'">
          <span class="nav-btn-label"><span class="nav-dot" aria-hidden="true"></span><span>人员统一建档</span></span>
          <span class="badge">{{ persons.length }}</span>
        </button>
        <button v-if="isAdmin" type="button" class="nav-btn" :class="{ active: activeTab === 'groups' }" :aria-current="activeTab === 'groups' ? 'page' : undefined" @click="activeTab = 'groups'">
          <span class="nav-btn-label"><span class="nav-dot" aria-hidden="true"></span><span>权限与时段组</span></span>
          <span class="badge">{{ groups.length }}</span>
        </button>
        <button v-if="isAdmin" type="button" class="nav-btn" :class="{ active: activeTab === 'ota' }" :aria-current="activeTab === 'ota' ? 'page' : undefined" @click="activeTab = 'ota'">
          <span class="nav-btn-label"><span class="nav-dot" aria-hidden="true"></span><span>OTA 升级中心</span></span>
        </button>
      </nav>

      <div class="sidebar-actions">
        <button type="button" class="btn" @click="loadAll">刷新数据</button>
        <button type="button" class="btn" @click="openChangePassword">修改密码</button>
        <button type="button" class="btn" @click="handleLogout">退出登录</button>
      </div>
    </aside>

    <main class="main">
      <header class="panel-header" style="margin-bottom: 0.15rem">
        <h1 style="margin: 0; font-size: 1.35rem; font-weight: 700">{{ currentTabTitle }}</h1>
        <span class="status-pill" style="font-size: 0.78rem; font-weight: 600; color: var(--primary)">
          <span class="nav-dot" :style="{ background: isAdmin ? 'var(--primary)' : 'var(--success)' }" aria-hidden="true"></span>
          <span>{{ currentUsername || 'user' }} · {{ isAdmin ? '管理员 (全部权限)' : '门卫 (执勤控制)' }}</span>
        </span>
      </header>

      <div v-if="statusMessage || errorMessage" role="status" aria-live="polite" class="sr-status">
        <span v-if="statusMessage" style="color: var(--success)">{{ statusMessage }}</span>
        <span v-if="errorMessage" style="color: var(--danger)">{{ errorMessage }}</span>
      </div>

      <!-- Tab 1: Overview & Logs & Alerts -->
      <section v-if="activeTab === 'overview'">
        <div v-if="overview" class="card" style="margin-bottom: 1.15rem">
          <div class="panel-header">
            <h2 class="panel-title">全校门禁运行指标</h2>
            <span class="badge">sync_seq #{{ overview.latest_sync_seq }}</span>
          </div>
          <div class="grid-cards">
            <div class="kpi-well">
              <div class="kpi-label">在线门禁设备</div>
              <div class="kpi-value">{{ overview.online_devices }} / {{ overview.total_devices }}</div>
            </div>
            <div class="kpi-well">
              <div class="kpi-label">统一底库人员</div>
              <div class="kpi-value">{{ overview.total_persons }}</div>
            </div>
            <div class="kpi-well">
              <div class="kpi-label">今日通行 / 假体拦截</div>
              <div class="kpi-value">{{ overview.today_pass_count }} / {{ overview.today_spoof_count }}</div>
            </div>
            <div class="kpi-well">
              <div class="kpi-label">同步游标 (sync_seq)</div>
              <div class="kpi-value">{{ overview.latest_sync_seq }}</div>
            </div>
          </div>
        </div>

        <div class="card" style="margin-bottom: 1rem">
          <h2 id="alerts-caption" style="margin-top: 0; font-size: 1.05rem">设备与安全告警</h2>
          <div tabindex="0" role="region" aria-labelledby="alerts-caption" class="table-wrapper">
            <table>
              <thead>
                <tr>
                  <th>设备</th>
                  <th>楼栋</th>
                  <th>类型</th>
                  <th>级别</th>
                  <th>详情</th>
                  <th>时间</th>
                  <th>状态</th>
                  <th>操作</th>
                </tr>
              </thead>
              <tbody>
                <tr v-for="a in alerts" :key="a.alert_uuid">
                  <th>{{ a.device_code }}</th>
                  <td data-label="楼栋">{{ a.building_name }}</td>
                  <td data-label="类型">{{ a.alert_type }}</td>
                  <td data-label="级别">
                    <span class="badge" :class="a.severity === 'CRITICAL' ? 'badge-err' : 'badge-warn'">{{ a.severity }}</span>
                  </td>
                  <td data-label="详情">{{ formatAlertDetail(a) }}</td>
                  <td data-label="时间">{{ fmtTime(a.occurred_at) }}</td>
                  <td data-label="状态">{{ a.resolved ? '已处理' : '待处理' }}</td>
                  <td data-label="操作">
                    <button v-if="!a.resolved" type="button" class="btn" @click="resolveAlert(a.alert_uuid)">标记已处理</button>
                  </td>
                </tr>
                <tr v-if="alerts.length === 0">
                  <td colspan="8" style="color: var(--muted)">暂无告警记录</td>
                </tr>
              </tbody>
            </table>
          </div>
        </div>

        <div class="card">
          <div style="display: flex; justify-content: space-between; align-items: center; flex-wrap: wrap; gap: 0.75rem; margin-bottom: 0.85rem">
            <h2 id="logs-caption" style="margin: 0; font-size: 1.05rem">全校宿舍实时通行流水</h2>
            <form @submit.prevent="applyLogFilter" style="display: flex; flex-wrap: wrap; gap: 0.5rem; align-items: center">
              <input v-model="logFilter.keyword" type="search" placeholder="姓名 / 设备 / 楼栋" aria-label="流水关键字搜索" />
              <select v-model="logFilter.device_id" aria-label="按设备筛选">
                <option value="">全部设备</option>
                <option v-for="d in devices" :key="d.device_id" :value="d.device_id">{{ d.device_code }}</option>
              </select>
              <select v-model="logFilter.event_type" aria-label="按事件筛选">
                <option value="">全部事件</option>
                <option value="PASS">放行 (PASS)</option>
                <option value="LATE_RETURN">晚归放行 (LATE_RETURN)</option>
                <option value="SPOOF_BLOCKED">假体拦截 (SPOOF_BLOCKED)</option>
                <option value="STRANGER">陌生人 (STRANGER)</option>
                <option value="EXPIRED">授权过期 (EXPIRED)</option>
                <option value="OUT_OF_SCHEDULE">非时段 (OUT_OF_SCHEDULE)</option>
              </select>
              <select v-model="logFilter.direction" aria-label="按方向筛选">
                <option value="">全部方向</option>
                <option value="IN">IN</option>
                <option value="OUT">OUT</option>
                <option value="BOTH">BOTH</option>
              </select>
              <button type="submit" class="btn btn-primary" :disabled="busy">筛选</button>
              <button type="button" class="btn" @click="resetLogFilter">重置</button>
              <button type="button" class="btn" @click="exportLogs">导出 CSV</button>
            </form>
          </div>
          <div tabindex="0" role="region" aria-labelledby="logs-caption" class="table-wrapper">
            <table>
              <thead>
                <tr>
                  <th>时间</th>
                  <th>设备 / 楼栋</th>
                  <th>人员</th>
                  <th>方向</th>
                  <th>事件</th>
                  <th>活体 / 相似度</th>
                  <th>抓拍</th>
                </tr>
              </thead>
              <tbody>
                <tr v-for="l in logs" :key="l.log_uuid">
                  <th>{{ fmtTime(l.occurred_at) }}</th>
                  <td data-label="设备 / 楼栋">{{ l.device_code }} ({{ l.building_name }})</td>
                  <td data-label="人员">{{ l.person_name }}</td>
                  <td data-label="方向">{{ l.direction }}</td>
                  <td data-label="事件">
                    <span class="badge" :class="l.event_type === 'PASS' ? 'badge-ok' : (l.event_type === 'LATE_RETURN' ? 'badge-warn' : 'badge-err')">{{ l.event_type }}</span>
                  </td>
                  <td data-label="活体 / 相似度">{{ l.liveness_status }} ({{ l.liveness_score.toFixed(2) }} / {{ l.similarity_score.toFixed(2) }})</td>
                  <td data-label="抓拍">
                    <a v-if="l.snapshot_path" :href="api.snapshotUrl(l.snapshot_path)" target="_blank" style="color: var(--primary)">查看</a>
                    <span v-else style="color: var(--muted)">-</span>
                  </td>
                </tr>
                <tr v-if="logs.length === 0">
                  <td colspan="7" style="color: var(--muted)">暂无通行流水</td>
                </tr>
              </tbody>
            </table>
          </div>
        </div>
      </section>

      <!-- Tab 1.5: Dorm Curfew & Consecutive Absence Alerts -->
      <section v-if="activeTab === 'curfew'">
        <form class="card" style="margin-bottom: 1rem" @submit.prevent="loadCurfewStats">
          <h2 style="margin-top: 0; font-size: 1.05rem">宿舍晚归 / 连续未归统计规则</h2>
          <div style="display: flex; flex-wrap: wrap; gap: 0.75rem; align-items: flex-end">
            <div class="field" style="margin: 0; min-width: 130px">
              <label for="cf-start">晚归起始时刻</label>
              <input id="cf-start" v-model="curfewFilter.curfew_time" type="time" required />
            </div>
            <div class="field" style="margin: 0; min-width: 130px">
              <label for="cf-end">次日截止时刻</label>
              <input id="cf-end" v-model="curfewFilter.morning_time" type="time" required />
            </div>
            <div class="field" style="margin: 0; min-width: 120px">
              <label for="cf-absent">连续未归天数</label>
              <input id="cf-absent" v-model.number="curfewFilter.absent_days" type="number" min="1" max="30" required />
            </div>
            <div class="field" style="margin: 0; min-width: 120px">
              <label for="cf-lookback">晚归回溯天数</label>
              <input id="cf-lookback" v-model.number="curfewFilter.lookback_days" type="number" min="1" max="30" required />
            </div>
            <div class="field" style="margin: 0; min-width: 170px">
              <label for="cf-bldg">筛选楼栋</label>
              <select id="cf-bldg" v-model="curfewFilter.building_id">
                <option value="">全部楼栋</option>
                <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }}</option>
              </select>
            </div>
            <button type="submit" class="btn btn-primary" :disabled="busy">立即统计分析</button>
            <button v-if="isAdmin" type="button" class="btn" :disabled="busy" @click="saveCurfewPolicy">保存并下发边缘端</button>
            <button type="button" class="btn" @click="exportCurfew">导出预警 CSV</button>
          </div>
          <div style="display: flex; flex-wrap: wrap; gap: 1.25rem; margin-top: 0.75rem; font-size: 0.88rem">
            <label style="display: flex; gap: 0.4rem; align-items: center">
              <input v-model="curfewPolicyFlags.enabled" type="checkbox" />
              <span>启用端侧实时晚归识别与主动告警</span>
            </label>
            <label style="display: flex; gap: 0.4rem; align-items: center">
              <input v-model="curfewPolicyFlags.block_exit" type="checkbox" />
              <span>宵禁时段禁止学生刷脸外出 (OUT)</span>
            </label>
          </div>
        </form>

        <div v-if="curfewStats" class="card" style="margin-bottom: 1.15rem">
          <div class="panel-header">
            <h2 class="panel-title">归寝态势总览</h2>
            <span class="badge">样本 {{ curfewStats.analyzed_students }} 人</span>
          </div>
          <div class="grid-cards">
            <div class="kpi-well">
              <div class="kpi-label">在校生样本数</div>
              <div class="kpi-value">{{ curfewStats.analyzed_students }}</div>
            </div>
            <div class="kpi-well">
              <div class="kpi-label">当前外出未归（最后刷脸为 OUT）</div>
              <div class="kpi-value" style="color: var(--warning)">{{ curfewStats.outside_now_count }}</div>
            </div>
            <div class="kpi-well">
              <div class="kpi-label">近 {{ curfewStats.lookback_days }} 天晚归人次</div>
              <div class="kpi-value" style="color: var(--warning)">{{ curfewStats.late_count }}</div>
            </div>
            <div class="kpi-well">
              <div class="kpi-label">连续未归预警（≥{{ curfewStats.absent_threshold }} 天）</div>
              <div class="kpi-value" style="color: var(--danger)">{{ curfewStats.absent_count }}</div>
            </div>
          </div>
        </div>

        <div class="card" style="margin-bottom: 1rem">
          <h2 id="absent-caption" style="margin-top: 0; font-size: 1.05rem">连续未归 / 长期外出预警名单</h2>
          <div tabindex="0" role="region" aria-labelledby="absent-caption" class="table-wrapper">
            <table>
              <thead>
                <tr>
                  <th>学号</th>
                  <th>姓名</th>
                  <th>楼栋 / 宿舍</th>
                  <th>在寝推算状态</th>
                  <th>最后进门 (IN)</th>
                  <th>最后出门 (OUT)</th>
                  <th>未归天数</th>
                  <th>级别</th>
                </tr>
              </thead>
              <tbody>
                <tr v-for="a in curfewStats?.consecutive_absent ?? []" :key="a.person_uuid">
                  <th>{{ a.person_no }}</th>
                  <td data-label="姓名">{{ a.person_name }}</td>
                  <td data-label="楼栋 / 宿舍">{{ a.building_name }} {{ a.room_no || '-' }}</td>
                  <td data-label="在寝推算状态">{{ a.dorm_state }}</td>
                  <td data-label="最后进门">{{ fmtTime(a.last_in_at) }}</td>
                  <td data-label="最后出门">{{ fmtTime(a.last_out_at) }}</td>
                  <td data-label="未归天数">{{ a.absent_days }} 天</td>
                  <td data-label="级别">
                    <span class="badge" :class="a.severity === 'CRITICAL' ? 'badge-err' : 'badge-warn'">{{ a.severity }}</span>
                  </td>
                </tr>
                <tr v-if="!curfewStats || curfewStats.consecutive_absent.length === 0">
                  <td colspan="8" style="color: var(--muted)">暂无连续未归预警学生</td>
                </tr>
              </tbody>
            </table>
          </div>
        </div>

        <div class="card">
          <h2 id="late-caption" style="margin-top: 0; font-size: 1.05rem">
            晚归通行明细 ({{ curfewStats?.curfew_time ?? '23:00' }} ~ 次日 {{ curfewStats?.morning_time ?? '05:30' }})
          </h2>
          <div tabindex="0" role="region" aria-labelledby="late-caption" class="table-wrapper">
            <table>
              <thead>
                <tr>
                  <th>归寝时间</th>
                  <th>学号</th>
                  <th>姓名</th>
                  <th>楼栋 / 宿舍</th>
                  <th>门禁终端</th>
                  <th>晚归时长</th>
                </tr>
              </thead>
              <tbody>
                <tr v-for="l in curfewStats?.late_returns ?? []" :key="l.log_uuid">
                  <th>{{ l.local_time_str }}</th>
                  <td data-label="学号">{{ l.person_no || '-' }}</td>
                  <td data-label="姓名">{{ l.person_name }}</td>
                  <td data-label="楼栋 / 宿舍">{{ l.building_name }} {{ l.room_no || '-' }}</td>
                  <td data-label="门禁终端">{{ l.device_code }} ({{ l.direction }})</td>
                  <td data-label="晚归时长">
                    <span class="badge badge-warn">晚归 {{ l.late_minutes }} 分钟</span>
                  </td>
                </tr>
                <tr v-if="!curfewStats || curfewStats.late_returns.length === 0">
                  <td colspan="6" style="color: var(--muted)">近期无晚归通行记录</td>
                </tr>
              </tbody>
            </table>
          </div>
        </div>
      </section>

      <!-- Tab 2: Zones, Buildings, Devices & Pairing -->
      <section v-if="activeTab === 'devices'">
        <div v-if="isAdmin && pendingPairings.length > 0" class="card" style="margin-bottom: 1.15rem">
          <div class="panel-header">
            <h2 class="panel-title" style="color: var(--warning)">待认领门禁设备 ({{ pendingPairings.length }})</h2>
            <span class="badge badge-warn">待审批</span>
          </div>
          <div style="display: flex; flex-wrap: wrap; gap: 0.85rem">
            <div v-for="p in pendingPairings" :key="p.hw_uid" class="flat-subcard" style="min-width: 260px">
              <div style="font-size: 1.5rem; font-weight: 700; letter-spacing: 3px; color: var(--warning)">{{ p.pairing_code }}</div>
              <div style="font-size: 0.8rem; color: var(--muted); margin: 0.25rem 0 0.65rem">hw_uid: {{ p.hw_uid }} · IP: {{ p.ip_address }}</div>
              <button type="button" class="btn btn-primary" @click="openApprovePairing(p)">审批并绑定楼栋</button>
            </div>
          </div>
        </div>

        <div v-if="isAdmin" class="grid-2" style="margin-bottom: 1rem">
          <form class="card" @submit.prevent="submitZone">
            <h2 style="margin-top: 0; font-size: 1.05rem">新建宿舍园区</h2>
            <div class="field">
              <label for="z-code">园区编码</label>
              <input id="z-code" v-model="zoneForm.code" type="text" required placeholder="例如 EAST" />
            </div>
            <div class="field">
              <label for="z-name">园区名称</label>
              <input id="z-name" v-model="zoneForm.name" type="text" required placeholder="例如 东区宿舍" />
            </div>
            <button type="submit" class="btn btn-primary" :disabled="busy">创建园区</button>
          </form>

          <form class="card" @submit.prevent="submitBuilding">
            <h2 style="margin-top: 0; font-size: 1.05rem">新建宿舍楼栋</h2>
            <div class="field">
              <label for="b-zone">所属园区</label>
              <select id="b-zone" v-model="buildingForm.zone_id" required>
                <option v-for="z in zones" :key="z.id" :value="z.id">{{ z.name }} ({{ z.code }})</option>
              </select>
            </div>
            <div class="field">
              <label for="b-code">楼栋编码</label>
              <input id="b-code" v-model="buildingForm.code" type="text" required placeholder="例如 E3" />
            </div>
            <div class="field">
              <label for="b-name">楼栋名称</label>
              <input id="b-name" v-model="buildingForm.name" type="text" required placeholder="例如 东区3号楼" />
            </div>
            <div class="field">
              <label for="b-gender">性别门禁策略（防呆校验）</label>
              <select id="b-gender" v-model="buildingForm.gender_policy">
                <option value="M">仅限男生 (M)</option>
                <option value="F">仅限女生 (F)</option>
                <option value="MIX">混合 / 通用 (MIX)</option>
              </select>
            </div>
            <button type="submit" class="btn btn-primary" :disabled="busy">创建楼栋</button>
          </form>
        </div>

        <div class="card">
          <h2 id="devices-caption" style="margin-top: 0; font-size: 1.05rem">已接入门禁终端</h2>
          <div tabindex="0" role="region" aria-labelledby="devices-caption" class="table-wrapper">
            <table>
              <thead>
                <tr>
                  <th>设备编号</th>
                  <th>所属楼栋</th>
                  <th>方向</th>
                  <th>状态</th>
                  <th>同步游标</th>
                  <th>温度 / 版本</th>
                  <th>远程控制</th>
                </tr>
              </thead>
              <tbody>
                <tr v-for="d in devices" :key="d.device_id">
                  <th>{{ d.device_code }}</th>
                  <td data-label="所属楼栋">{{ d.building_name }}</td>
                  <td data-label="方向">{{ d.direction }}</td>
                  <td data-label="状态">
                    <span class="badge" :class="d.status === 'ONLINE' ? 'badge-ok' : (d.status === 'DISABLED' ? 'badge-err' : 'badge-warn')">{{ d.status }}</span>
                  </td>
                  <td data-label="同步游标">{{ d.last_sync_seq }}</td>
                  <td data-label="温度 / 版本">{{ d.cpu_temp_c != null ? d.cpu_temp_c.toFixed(1) + '°C' : '-' }} · v{{ d.app_version || '-' }} / {{ d.model_version || '-' }}</td>
                  <td data-label="远程控制" style="display: flex; gap: 0.4rem; flex-wrap: wrap">
                    <button type="button" class="btn btn-primary" :disabled="d.status === 'DISABLED'" @click="sendDeviceCmd(d.device_id, 'OPEN_DOOR')">远程开门</button>
                    <button type="button" class="btn" :disabled="d.status === 'DISABLED'" @click="sendDeviceCmd(d.device_id, 'LOCK_DOOR')">立即上锁</button>
                    <button type="button" class="btn" :disabled="d.status === 'DISABLED'" @click="sendDeviceCmd(d.device_id, 'TRIGGER_EXIT_BUTTON')">出门按钮</button>
                    <button type="button" class="btn" :disabled="d.status === 'DISABLED'" @click="sendDeviceCmd(d.device_id, 'SET_DIRECTION', { direction: 'IN' })">设进门</button>
                    <button type="button" class="btn" :disabled="d.status === 'DISABLED'" @click="sendDeviceCmd(d.device_id, 'SET_DIRECTION', { direction: 'OUT' })">设出门</button>
                    <button type="button" class="btn" :disabled="d.status === 'DISABLED'" @click="sendDeviceCmd(d.device_id, 'WAKE_SCREEN')">唤醒</button>
                    <button type="button" class="btn" :disabled="d.status === 'DISABLED'" @click="sendDeviceCmd(d.device_id, 'SLEEP_SCREEN')">熄屏</button>
                    <button v-if="isAdmin" type="button" class="btn" :disabled="d.status === 'DISABLED'" @click="sendDeviceCmd(d.device_id, 'SIMULATE_DOOR_OPEN', { open: true })">模拟门开</button>
                    <button v-if="isAdmin" type="button" class="btn" :disabled="d.status === 'DISABLED'" @click="sendDeviceCmd(d.device_id, 'SIMULATE_DOOR_OPEN', { open: false })">模拟门关</button>
                    <button v-if="isAdmin" type="button" class="btn" :disabled="d.status === 'DISABLED'" @click="sendDeviceCmd(d.device_id, 'FORCE_RESYNC')">强制同步</button>
                    <button v-if="isAdmin" type="button" class="btn" @click="openDeviceConfig(d)">参数/状态</button>
                    <button v-if="isAdmin" type="button" class="btn btn-danger" @click="removeDevice(d)">删除</button>
                  </td>
                </tr>
                <tr v-if="devices.length === 0">
                  <td colspan="7" style="color: var(--muted)">暂无已绑定设备</td>
                </tr>
              </tbody>
            </table>
          </div>
        </div>

        <div v-if="isAdmin" class="grid-2" style="margin-top: 1rem">
          <form class="card" @submit.prevent="submitCreateUser">
            <h2 style="margin-top: 0; font-size: 1.05rem">新增门卫 / 管理员账号</h2>
            <div class="field">
              <label for="u-name">用户名</label>
              <input id="u-name" v-model="newUserForm.username" type="text" required placeholder="例如 guard2" />
            </div>
            <div class="field">
              <label for="u-pass">初始密码（至少 6 位）</label>
              <input id="u-pass" v-model="newUserForm.password" type="password" required minlength="6" />
            </div>
            <div class="field">
              <label for="u-role">权限角色</label>
              <select id="u-role" v-model="newUserForm.role">
                <option value="GUARD">门卫 (GUARD · 开锁/上锁/看记录)</option>
                <option value="SUPER_ADMIN">管理员 (SUPER_ADMIN · 全部权限)</option>
              </select>
            </div>
            <button type="submit" class="btn btn-primary" :disabled="busy">创建账号</button>
          </form>

          <div class="card">
            <h2 style="margin-top: 0; font-size: 1.05rem">系统账号与权限列表</h2>
            <div class="table-wrapper">
              <table>
                <thead><tr><th>账号</th><th>角色</th><th>操作</th></tr></thead>
                <tbody>
                  <tr v-for="u in adminUsers" :key="u.id">
                    <td>{{ u.username }}</td>
                    <td>
                      <span class="badge" :class="u.role === 'SUPER_ADMIN' ? 'badge-ok' : 'badge-warn'">
                        {{ u.role === 'SUPER_ADMIN' ? '管理员' : '门卫' }}
                      </span>
                    </td>
                    <td>
                      <button type="button" class="btn btn-danger" :disabled="u.username === currentUsername" @click="removeUser(u)">删除</button>
                    </td>
                  </tr>
                </tbody>
              </table>
            </div>
          </div>
        </div>
      </section>

      <!-- Tab 3: Centralized Face Enrollment -->
      <section v-if="activeTab === 'persons'">
        <div class="grid-2">
          <form class="card" @submit.prevent="submitEnrollPerson">
            <h2 style="margin-top: 0; font-size: 1.05rem">统一人员建档与特征提取</h2>
            <div class="field">
              <label for="p-no">学号 / 工号</label>
              <input id="p-no" v-model="enrollForm.person_no" type="text" required />
            </div>
            <div class="field">
              <label for="p-name">姓名</label>
              <input id="p-name" v-model="enrollForm.name" type="text" autocomplete="name" required />
            </div>
            <div class="field">
              <label for="p-gender">性别（用于楼栋性别隔离校验）</label>
              <select id="p-gender" v-model="enrollForm.gender">
                <option value="M">男 (M)</option>
                <option value="F">女 (F)</option>
                <option value="U">未指定 (U)</option>
              </select>
            </div>
            <div class="field">
              <label for="p-type">人员身份</label>
              <select id="p-type" v-model="enrollForm.person_type">
                <option value="STUDENT">在校学生</option>
                <option value="DORM_STAFF">宿管阿姨/辅导员</option>
                <option value="MAINTENANCE">维修/保洁</option>
                <option value="VISITOR">临时访客</option>
              </select>
            </div>
            <div class="field">
              <label for="p-dept">学院 / 部门</label>
              <input id="p-dept" v-model="enrollForm.department" type="text" />
            </div>
            <div class="field">
              <label for="p-bldg">归属楼栋</label>
              <select id="p-bldg" v-model="enrollForm.home_building_id">
                <option value="">不限</option>
                <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }} ({{ b.gender_policy }})</option>
              </select>
            </div>
            <div class="field">
              <label for="p-room">宿舍号</label>
              <input id="p-room" v-model="enrollForm.room_no" type="text" />
            </div>
            <div class="field">
              <label for="p-group">同时加入权限组</label>
              <select id="p-group" v-model="enrollForm.group_id">
                <option value="">暂不加入</option>
                <option v-for="g in groups" :key="g.group_id" :value="g.group_id">{{ g.name }}</option>
              </select>
            </div>
            <div class="field">
              <label for="p-photo">正脸证件照（将由中心 YuNet+SFace 质检并提取 512B 特征）</label>
              <input id="p-photo" type="file" accept="image/*" required @change="onPhotoSelected" />
              <img v-if="enrollPreviewUrl" :src="enrollPreviewUrl" alt="待录入人像预览" style="max-height: 120px; border-radius: 8px; margin-top: 0.4rem; object-fit: contain" />
            </div>
            <button type="submit" class="btn btn-primary" :disabled="busy">提取特征并下发门禁</button>
          </form>

          <form class="card" @submit.prevent="submitBatchImport">
            <div style="display: flex; justify-content: space-between; align-items: center; gap: 0.5rem; margin-bottom: 0.6rem">
              <h2 style="margin: 0; font-size: 1.05rem">ZIP 照片 + CSV 批量建档导入</h2>
              <button type="button" class="btn" @click="downloadCsvTemplate">下载 CSV 模板</button>
            </div>
            <p style="font-size: 0.82rem; color: var(--muted); margin-top: 0">
              将 <code>persons.csv</code> 与人像照片（如 <code>20260002.jpg</code>）打包为 <code>.zip</code> 上传，系统自动校验性别策略并提取特征下发同步。
            </p>
            <div class="field">
              <label for="b-default-bldg">默认归属楼栋（CSV 未填时生效）</label>
              <select id="b-default-bldg" v-model="batchDefaultBuildingId">
                <option value="">按 CSV 内 building_code 匹配</option>
                <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }} ({{ b.code }} · {{ b.gender_policy }})</option>
              </select>
            </div>
            <div class="field">
              <label for="b-default-group">默认加入权限组（CSV 未填时生效）</label>
              <select id="b-default-group" v-model="batchDefaultGroupId">
                <option value="">暂不默认入组</option>
                <option v-for="g in groups" :key="g.group_id" :value="g.group_id">{{ g.name }}</option>
              </select>
            </div>
            <div class="field">
              <label for="b-zip">选择 ZIP 压缩包</label>
              <input id="b-zip" type="file" accept=".zip" required @change="onBatchZipSelected" />
            </div>
            <button type="submit" class="btn btn-primary" :disabled="busy">上传 ZIP 并批量提取建档</button>

            <div v-if="batchImportResult" style="margin-top: 1rem">
              <div style="font-size: 0.85rem; margin-bottom: 0.5rem">
                导入结果：总计 <strong>{{ batchImportResult.total }}</strong>，
                <span style="color: var(--success)">成功 {{ batchImportResult.succeeded }}</span>，
                <span style="color: var(--danger)">失败 {{ batchImportResult.failed }}</span>
              </div>
              <div class="table-wrapper" style="max-height: 220px; overflow: auto">
                <table>
                  <thead>
                    <tr>
                      <th>行</th>
                      <th>学/工号</th>
                      <th>姓名</th>
                      <th>状态</th>
                      <th>说明</th>
                    </tr>
                  </thead>
                  <tbody>
                    <tr v-for="r in batchImportResult.results" :key="`${r.row}-${r.person_no}`">
                      <td>{{ r.row }}</td>
                      <td>{{ r.person_no || '-' }}</td>
                      <td>{{ r.name || '-' }}</td>
                      <td>
                        <span class="badge" :class="r.status === 'ok' ? 'badge-ok' : 'badge-err'">{{ r.status === 'ok' ? '成功' : '失败' }}</span>
                      </td>
                      <td>{{ r.error || '-' }}</td>
                    </tr>
                  </tbody>
                </table>
              </div>
            </div>
          </form>
        </div>

        <div class="card" style="margin-top: 1rem">
            <div style="display: flex; justify-content: space-between; align-items: center; flex-wrap: wrap; gap: 0.75rem; margin-bottom: 0.85rem">
              <h2 id="persons-caption" style="margin: 0; font-size: 1.05rem">全校人员底库 ({{ persons.length }})</h2>
              <form @submit.prevent="applyPersonFilter" style="display: flex; flex-wrap: wrap; gap: 0.5rem; align-items: center">
                <input v-model="personFilter.keyword" type="search" placeholder="学号 / 姓名 / 宿舍号" aria-label="人员搜索" />
                <select v-model="personFilter.building_id" aria-label="按楼栋筛选人员">
                  <option value="">全部楼栋</option>
                  <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }}</option>
                </select>
                <select v-model="personFilter.status" aria-label="按状态筛选人员">
                  <option value="">全部状态</option>
                  <option value="ACTIVE">在读/正常 (ACTIVE)</option>
                  <option value="SUSPENDED">停用 (SUSPENDED)</option>
                  <option value="GRADUATED">离校 (GRADUATED)</option>
                </select>
                <button type="submit" class="btn btn-primary" :disabled="busy">查询</button>
              </form>
            </div>
            <div tabindex="0" role="region" aria-labelledby="persons-caption" class="table-wrapper">
              <table>
                <thead>
                  <tr>
                    <th>人员</th>
                    <th>学/工号</th>
                    <th>性别 / 身份 / 宿舍</th>
                    <th>状态</th>
                    <th>特征数</th>
                    <th>操作</th>
                  </tr>
                </thead>
                <tbody>
                  <tr v-for="p in persons" :key="p.person_uuid">
                    <th>
                      <div style="display: flex; align-items: center; gap: 0.5rem">
                        <img :src="api.personPhotoUrl(p.person_uuid)" class="avatar" alt="" />
                        <span>{{ p.name }}</span>
                      </div>
                    </th>
                    <td data-label="学/工号">{{ p.person_no }}</td>
                    <td data-label="性别 / 身份 / 宿舍">{{ p.gender }} · {{ p.person_type }} {{ p.room_no ? '· ' + p.room_no : '' }}</td>
                    <td data-label="状态">
                      <span class="badge" :class="p.status === 'ACTIVE' ? 'badge-ok' : (p.status === 'SUSPENDED' ? 'badge-warn' : 'badge-err')">{{ p.status }}</span>
                    </td>
                    <td data-label="特征数">{{ p.embedding_count }}</td>
                    <td data-label="操作" style="display: flex; gap: 0.4rem; flex-wrap: wrap">
                      <button type="button" class="btn" @click="openEditPerson(p)">编辑</button>
                      <button type="button" class="btn" @click="openPersonEmbeddings(p)">特征管理</button>
                      <button type="button" class="btn btn-danger" @click="askDeletePerson(p)">注销</button>
                    </td>
                  </tr>
                  <tr v-if="persons.length === 0">
                    <td colspan="6" style="color: var(--muted)">暂无录入人员</td>
                  </tr>
                </tbody>
              </table>
            </div>
          </div>
      </section>

      <!-- Tab 4: Access Groups & Schedules -->
      <section v-if="activeTab === 'groups'">
        <div class="grid-2" style="margin-bottom: 1rem">
          <form class="card" @submit.prevent="submitGroup">
            <h2 style="margin-top: 0; font-size: 1.05rem">新建门禁权限组</h2>
            <div class="field">
              <label for="g-name">权限组名称</label>
              <input id="g-name" v-model="groupForm.name" type="text" required placeholder="例如 东3栋学生组 / 维修工组" />
            </div>
            <div class="field">
              <label for="g-scope">作用域层级</label>
              <select id="g-scope" v-model="groupForm.scope_type">
                <option value="BUILDING">楼栋级 (BUILDING)</option>
                <option value="ZONE">园区级 (ZONE)</option>
                <option value="GLOBAL">全校级 (GLOBAL)</option>
              </select>
            </div>
            <button type="submit" class="btn btn-primary" :disabled="busy">创建权限组</button>
          </form>

          <div class="card">
            <div style="display: flex; justify-content: space-between; align-items: center; gap: 0.5rem; margin-bottom: 0.6rem">
              <h2 style="margin: 0; font-size: 1.05rem">管理选定权限组</h2>
              <button v-if="selectedGroupId" type="button" class="btn btn-danger" :disabled="busy" @click="removeGroup">删除权限组</button>
            </div>
            <div class="field">
              <label for="sel-group">选择权限组</label>
              <select id="sel-group" v-model="selectedGroupId" @change="loadGroupDetails">
                <option v-for="g in groups" :key="g.group_id" :value="g.group_id">{{ g.name }} ({{ g.member_count }} 人)</option>
              </select>
            </div>

            <form v-if="selectedGroupId" @submit.prevent="submitBindTarget" style="display: flex; gap: 0.5rem; flex-wrap: wrap; margin-bottom: 1rem">
              <select v-model="targetBindForm.target_type" aria-label="目标类型">
                <option value="BUILDING">绑定楼栋</option>
                <option value="ZONE">绑定园区</option>
                <option value="GLOBAL">全校通用</option>
              </select>
              <select v-if="targetBindForm.target_type === 'BUILDING'" v-model="targetBindForm.target_id" aria-label="目标楼栋">
                <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }}</option>
              </select>
              <select v-if="targetBindForm.target_type === 'ZONE'" v-model="targetBindForm.target_id" aria-label="目标园区">
                <option v-for="z in zones" :key="z.id" :value="z.id">{{ z.name }}</option>
              </select>
              <button type="submit" class="btn btn-primary" :disabled="busy">绑定门禁范围</button>
            </form>

            <div v-if="groupDetails" style="font-size: 0.85rem; color: var(--muted); display: flex; flex-wrap: wrap; gap: 0.4rem; align-items: center">
              <span>已覆盖范围：</span>
              <span v-for="t in groupDetails.targets" :key="t.id" class="badge" style="display: inline-flex; align-items: center; gap: 0.3rem">
                <span>{{ t.target_type }}: {{ t.target_name }}</span>
                <button type="button" aria-label="解绑范围" style="background: none; border: none; color: var(--danger); cursor: pointer; padding: 0; font-weight: 700" @click="unbindTarget(t.id)">×</button>
              </span>
              <span v-if="groupDetails.targets.length === 0">尚未绑定门禁范围</span>
            </div>
          </div>
        </div>

        <div v-if="groupDetails" class="grid-2">
          <form class="card" @submit.prevent="submitAddGroupMember">
            <h2 style="margin-top: 0; font-size: 1.05rem">添加组员（支持有效期与每日时段）</h2>
            <div class="field">
              <label for="m-person">选择人员</label>
              <select id="m-person" v-model="memberBindForm.person_uuid" required>
                <option v-for="p in persons" :key="p.person_uuid" :value="p.person_uuid">{{ p.name }} ({{ p.person_no }} · {{ p.gender }})</option>
              </select>
            </div>
            <div class="field">
              <label for="m-vf">生效起期（可选）</label>
              <input id="m-vf" v-model="memberBindForm.valid_from" type="datetime-local" />
            </div>
            <div class="field">
              <label for="m-vt">失效止期（访客到期本地自动失效，可选）</label>
              <input id="m-vt" v-model="memberBindForm.valid_to" type="datetime-local" />
            </div>
            <div class="field">
              <label for="m-start">每日允许时段（例如维修工 08:00 - 18:00，可选）</label>
              <div style="display: flex; gap: 0.5rem; align-items: center">
                <input id="m-start" v-model="memberBindForm.start_time" type="time" />
                <span>至</span>
                <input v-model="memberBindForm.end_time" type="time" aria-label="结束时间" />
              </div>
            </div>
            <button type="submit" class="btn btn-primary" :disabled="busy">授权并下发同步</button>
          </form>

          <div class="card">
            <h2 id="gm-caption" style="margin-top: 0; font-size: 1.05rem">当前组内成员 ({{ groupDetails.members.length }})</h2>
            <div tabindex="0" role="region" aria-labelledby="gm-caption" class="table-wrapper">
              <table>
                <thead>
                  <tr>
                    <th>姓名</th>
                    <th>学/工号</th>
                    <th>有效期至</th>
                    <th>时段</th>
                    <th>操作</th>
                  </tr>
                </thead>
                <tbody>
                  <tr v-for="m in groupDetails.members" :key="m.person_uuid">
                    <th>{{ m.name }}</th>
                    <td data-label="学/工号">{{ m.person_no }}</td>
                    <td data-label="有效期至">{{ fmtTime(m.valid_to) }}</td>
                    <td data-label="时段">{{ m.schedule_json?.start ? `${m.schedule_json.start}-${m.schedule_json.end}` : '全天' }}</td>
                    <td data-label="操作">
                      <button type="button" class="btn btn-danger" @click="removeMember(m.person_uuid)">移出</button>
                    </td>
                  </tr>
                </tbody>
              </table>
            </div>
          </div>
        </div>
      </section>

      <!-- Tab 5: OTA Releases & Rollout -->
      <section v-if="activeTab === 'ota'">
        <div class="grid-2" style="margin-bottom: 1rem">
          <form class="card" @submit.prevent="submitOtaRelease">
            <h2 style="margin-top: 0; font-size: 1.05rem">发布 OTA 升级包（自动 SHA-256 + Ed25519 签名）</h2>
            <div class="field">
              <label for="o-type">制品类型</label>
              <select id="o-type" v-model="otaForm.artifact_type">
                <option value="APP">主程序 (APP)</option>
                <option value="MODEL">ONNX 模型包 (MODEL)</option>
                <option value="CFG">配置包 (CFG)</option>
              </select>
            </div>
            <div class="field">
              <label for="o-ver">版本号</label>
              <input id="o-ver" v-model="otaForm.version" type="text" required placeholder="例如 0.3.0" />
            </div>
            <div class="field">
              <label for="o-arch">目标架构</label>
              <input id="o-arch" v-model="otaForm.arch" type="text" required />
            </div>
            <div class="field">
              <label for="o-file">压缩包文件 (.tar.gz)</label>
              <input id="o-file" type="file" accept=".tar.gz,.tgz" required @change="onOtaFileSelected" />
            </div>
            <button type="submit" class="btn btn-primary" :disabled="busy">上传并签名发布</button>
          </form>

          <form class="card" @submit.prevent="submitOtaRollout">
            <h2 style="margin-top: 0; font-size: 1.05rem">灰度 / 批量下发升级任务</h2>
            <div class="field">
              <label for="o-rel">选择发布版本</label>
              <select id="o-rel" v-model="selectedRolloutReleaseId" required>
                <option v-for="r in otaReleases" :key="r.release_id" :value="r.release_id">
                  [{{ r.artifact_type }}] v{{ r.version }} ({{ r.arch }})
                </option>
              </select>
            </div>
            <div class="field">
              <label>勾选目标设备（建议先选 1~2 台金丝雀设备）</label>
              <div style="display: flex; flex-direction: column; gap: 0.35rem; max-height: 160px; overflow: auto">
                <label v-for="d in devices" :key="d.device_id" style="display: flex; gap: 0.45rem; align-items: center; color: var(--text)">
                  <input type="checkbox" :value="d.device_id" v-model="selectedRolloutDeviceIds" />
                  <span>{{ d.device_code }} ({{ d.building_name }} · {{ d.status }})</span>
                </label>
              </div>
            </div>
            <button type="submit" class="btn btn-primary" :disabled="busy">推送 OTA 指令</button>
          </form>
        </div>

        <div class="card">
          <h2 id="ota-caption" style="margin-top: 0; font-size: 1.05rem">OTA 设备升级状态机追踪</h2>
          <div tabindex="0" role="region" aria-labelledby="ota-caption" class="table-wrapper">
            <table>
              <thead>
                <tr>
                  <th>设备</th>
                  <th>目标版本</th>
                  <th>状态</th>
                  <th>详情</th>
                  <th>更新时间</th>
                </tr>
              </thead>
              <tbody>
                <tr v-for="t in otaTasks" :key="t.task_uuid">
                  <th>{{ t.device_code }}</th>
                  <td data-label="目标版本">[{{ t.artifact_type }}] v{{ t.version }}</td>
                  <td data-label="状态">
                    <span class="badge" :class="t.status === 'HEALTHY' ? 'badge-ok' : (t.status === 'ROLLED_BACK' || t.status === 'FAILED' ? 'badge-err' : 'badge-warn')">{{ t.status }}</span>
                  </td>
                  <td data-label="详情">{{ t.error_msg || '-' }}</td>
                  <td data-label="更新时间">{{ fmtTime(t.updated_at) }}</td>
                </tr>
                <tr v-if="otaTasks.length === 0">
                  <td colspan="5" style="color: var(--muted)">暂无升级任务</td>
                </tr>
              </tbody>
            </table>
          </div>
        </div>
      </section>
    </main>
  </div>

  <!-- Native Modal Dialog: Approve Pairing -->
  <dialog ref="pairDialog" aria-labelledby="pair-dialog-title">
    <h1 id="pair-dialog-title" style="font-size: 1.15rem; margin-top: 0">审批绑定门禁设备</h1>
    <form @submit.prevent="submitApprovePairing">
      <div class="field">
        <label for="pair-code">配对码</label>
        <input id="pair-code" v-model="pairForm.pairing_code" type="text" readonly />
      </div>
      <div class="field">
        <label for="pair-dev-code">分配逻辑编号</label>
        <input id="pair-dev-code" v-model="pairForm.device_code" type="text" required autofocus placeholder="例如 DORM-E3-IN-01" />
      </div>
      <div class="field">
        <label for="pair-dev-name">点位备注名称</label>
        <input id="pair-dev-name" v-model="pairForm.name" type="text" placeholder="例如 东3栋正门进门机" />
      </div>
      <div class="field">
        <label for="pair-bldg">归属楼栋</label>
        <select id="pair-bldg" v-model="pairForm.building_id" required>
          <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }} ({{ b.code }})</option>
        </select>
      </div>
      <div class="field">
        <label for="pair-dir">通行方向</label>
        <select id="pair-dir" v-model="pairForm.direction">
          <option value="IN">进门 (IN)</option>
          <option value="OUT">出门 (OUT)</option>
          <option value="BOTH">双向 (BOTH)</option>
        </select>
      </div>
      <div style="display: flex; justify-content: flex-end; gap: 0.5rem">
        <button type="button" class="btn" @click="pairDialog?.close()">取消</button>
        <button type="submit" class="btn btn-primary" :disabled="busy">确认绑定</button>
      </div>
    </form>
  </dialog>

  <!-- Native Modal Dialog: Confirm Person Delete -->
  <dialog ref="confirmDeleteDialog" aria-labelledby="del-dialog-title" @close="handleConfirmDeleteClose">
    <h1 id="del-dialog-title" style="font-size: 1.15rem; margin-top: 0">确认注销人员？</h1>
    <p style="color: var(--muted); font-size: 0.9rem">
      注销 <strong>{{ pendingDeletePerson?.name }}</strong> 后，中心将写入软删除墓碑并通知所有关联门禁移除该人脸特征。
    </p>
    <form method="dialog" style="display: flex; justify-content: flex-end; gap: 0.5rem">
      <button value="delete" class="btn btn-danger">确认注销</button>
      <button value="cancel" class="btn" autofocus>取消</button>
    </form>
  </dialog>

  <!-- Native Modal Dialog: Device Config -->
  <dialog ref="deviceConfigDialog" aria-labelledby="dev-cfg-title">
    <h1 id="dev-cfg-title" style="font-size: 1.15rem; margin-top: 0">设备参数与状态配置 · {{ deviceConfigForm.device_code }}</h1>
    <form @submit.prevent="submitDeviceConfig">
      <div class="field">
        <label for="dc-name">点位备注名称</label>
        <input id="dc-name" v-model="deviceConfigForm.name" type="text" autofocus />
      </div>
      <div class="field">
        <label for="dc-bldg">归属楼栋</label>
        <select id="dc-bldg" v-model="deviceConfigForm.building_id" required>
          <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }} ({{ b.code }})</option>
        </select>
      </div>
      <div class="field">
        <label for="dc-dir">通行方向</label>
        <select id="dc-dir" v-model="deviceConfigForm.direction">
          <option value="IN">进门 (IN)</option>
          <option value="OUT">出门 (OUT)</option>
          <option value="BOTH">双向 (BOTH)</option>
        </select>
      </div>
      <div class="field">
        <label for="dc-status">设备启停状态</label>
        <select id="dc-status" v-model="deviceConfigForm.status">
          <option value="ONLINE">启用 (NORMAL)</option>
          <option value="DISABLED">禁用 (DISABLED)</option>
        </select>
      </div>
      <div class="field">
        <label for="dc-live">活体判定阈值 (0.20 ~ 0.95)</label>
        <input id="dc-live" v-model.number="deviceConfigForm.liveness_threshold" type="number" step="0.01" min="0.20" max="0.95" required />
      </div>
      <div class="field">
        <label for="dc-match">人脸相似度阈值 (0.20 ~ 0.85)</label>
        <input id="dc-match" v-model.number="deviceConfigForm.match_threshold" type="number" step="0.005" min="0.20" max="0.85" required />
      </div>
      <div class="field">
        <label for="dc-cd">同人识别冷却时间 (1 ~ 60 秒)</label>
        <input id="dc-cd" v-model.number="deviceConfigForm.cooldown_sec" type="number" min="1" max="60" required />
      </div>
      <div style="display: flex; justify-content: flex-end; gap: 0.5rem">
        <button type="button" class="btn" @click="deviceConfigDialog?.close()">取消</button>
        <button type="submit" class="btn btn-primary" :disabled="busy">保存并下发</button>
      </div>
    </form>
  </dialog>

  <!-- Native Modal Dialog: Edit Person -->
  <dialog ref="editPersonDialog" aria-labelledby="edit-person-title">
    <h1 id="edit-person-title" style="font-size: 1.15rem; margin-top: 0">编辑人员资料 · {{ editPersonForm.person_no }}</h1>
    <form @submit.prevent="submitEditPerson">
      <div class="field">
        <label for="ep-name">姓名</label>
        <input id="ep-name" v-model="editPersonForm.name" type="text" required autofocus />
      </div>
      <div class="field">
        <label for="ep-gender">性别</label>
        <select id="ep-gender" v-model="editPersonForm.gender">
          <option value="M">男 (M)</option>
          <option value="F">女 (F)</option>
          <option value="U">未指定 (U)</option>
        </select>
      </div>
      <div class="field">
        <label for="ep-type">身份</label>
        <select id="ep-type" v-model="editPersonForm.person_type">
          <option value="STUDENT">在校学生</option>
          <option value="DORM_STAFF">宿管/辅导员</option>
          <option value="MAINTENANCE">维修/保洁</option>
          <option value="VISITOR">临时访客</option>
        </select>
      </div>
      <div class="field">
        <label for="ep-dept">学院 / 部门</label>
        <input id="ep-dept" v-model="editPersonForm.department" type="text" />
      </div>
      <div class="field">
        <label for="ep-bldg">归属楼栋</label>
        <select id="ep-bldg" v-model="editPersonForm.home_building_id">
          <option value="">不限</option>
          <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }} ({{ b.gender_policy }})</option>
        </select>
      </div>
      <div class="field">
        <label for="ep-room">宿舍号</label>
        <input id="ep-room" v-model="editPersonForm.room_no" type="text" />
      </div>
      <div class="field">
        <label for="ep-status">授权状态（非 ACTIVE 将自动从门禁移除）</label>
        <select id="ep-status" v-model="editPersonForm.status">
          <option value="ACTIVE">正常 (ACTIVE)</option>
          <option value="SUSPENDED">停用 (SUSPENDED)</option>
          <option value="GRADUATED">离校 (GRADUATED)</option>
        </select>
      </div>
      <div style="display: flex; justify-content: flex-end; gap: 0.5rem">
        <button type="button" class="btn" @click="editPersonDialog?.close()">取消</button>
        <button type="submit" class="btn btn-primary" :disabled="busy">保存并同步</button>
      </div>
    </form>
  </dialog>

  <!-- Native Modal Dialog: Person Embeddings -->
  <dialog ref="embeddingsDialog" aria-labelledby="emb-dialog-title">
    <h1 id="emb-dialog-title" style="font-size: 1.15rem; margin-top: 0">多角度人脸特征 · {{ activeEmbeddingsPerson?.name }}</h1>
    <form @submit.prevent="submitAddEmbedding" style="margin-bottom: 1rem">
      <div class="field">
        <label for="emb-file">追加正面/微侧脸照片（提升复杂光线通过率）</label>
        <input id="emb-file" type="file" accept="image/*" required @change="onExtraEmbeddingSelected" />
      </div>
      <button type="submit" class="btn btn-primary" :disabled="busy || !newEmbeddingPhoto">提取并追加特征</button>
    </form>
    <div style="display: flex; flex-direction: column; gap: 0.5rem; max-height: 220px; overflow: auto; margin-bottom: 1rem">
      <div v-for="e in activeEmbeddings" :key="e.embedding_uuid" class="flat-subcard" style="padding: 0.72rem 0.9rem; display: flex; justify-content: space-between; align-items: center; gap: 0.5rem">
        <div style="font-size: 0.82rem">
          <div>{{ e.model_version }} ({{ e.dim }}维) · 质量分 {{ e.quality_score.toFixed(2) }}</div>
          <div style="color: var(--muted)">{{ fmtTime(e.created_at) }}</div>
        </div>
        <button type="button" class="btn btn-danger" :disabled="busy || activeEmbeddings.length <= 1" @click="removeEmbedding(e.embedding_uuid)">移除</button>
      </div>
    </div>
    <div style="display: flex; justify-content: flex-end">
      <button type="button" class="btn" autofocus @click="embeddingsDialog?.close()">关闭</button>
    </div>
  </dialog>

  <!-- Native Modal Dialog: Change Password -->
  <dialog ref="changePwdDialog" aria-labelledby="pwd-dialog-title">
    <h1 id="pwd-dialog-title" style="font-size: 1.15rem; margin-top: 0">修改管理员密码</h1>
    <form @submit.prevent="submitChangePassword">
      <div class="field">
        <label for="cp-old">当前密码</label>
        <input id="cp-old" v-model="changePwdForm.old_password" type="password" autocomplete="current-password" required autofocus />
      </div>
      <div class="field">
        <label for="cp-new">新密码（至少 8 位）</label>
        <input id="cp-new" v-model="changePwdForm.new_password" type="password" autocomplete="new-password" minlength="8" required />
      </div>
      <div class="field">
        <label for="cp-confirm">确认新密码</label>
        <input id="cp-confirm" v-model="changePwdForm.confirm_password" type="password" autocomplete="new-password" minlength="8" required />
      </div>
      <div style="display: flex; justify-content: flex-end; gap: 0.5rem">
        <button type="button" class="btn" @click="changePwdDialog?.close()">取消</button>
        <button type="submit" class="btn btn-primary" :disabled="busy">确认修改</button>
      </div>
    </form>
  </dialog>
</template>
