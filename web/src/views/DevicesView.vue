<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import { api } from '../api'
import AppIcon from '../components/ui/AppIcon.vue'
import BaseButton from '../components/ui/BaseButton.vue'
import ConfirmModal from '../components/ui/ConfirmModal.vue'
import DataTableShell from '../components/ui/DataTableShell.vue'
import SlideOverDrawer from '../components/ui/SlideOverDrawer.vue'
import StatusBadge from '../components/ui/StatusBadge.vue'
import {
  fmtTime,
  useSentinelState,
  type DeviceItem,
  type PendingPairing,
  type UserItem,
} from '../composables/useSentinelState'

const props = defineProps<{
  inspectDeviceId?: string
}>()

const emit = defineEmits<{
  (e: 'inspected'): void
}>()

const {
  isAdmin,
  currentUsername,
  busy,
  initialLoading,
  zones,
  buildings,
  pendingPairings,
  devices,
  adminUsers,
  zoneForm,
  buildingForm,
  pairForm,
  newUserForm,
  notify,
  notifyError,
  loadAll,
} = useSentinelState()

type SubTab = 'terminals' | 'topology' | 'accounts'
const subTab = ref<SubTab>('terminals')

const activeDevice = ref<DeviceItem | null>(null)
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

const pairModalOpen = ref(false)
const confirmDeleteDeviceTarget = ref<DeviceItem | null>(null)
const confirmDeleteUserTarget = ref<UserItem | null>(null)

const deviceKeyword = ref('')
const filteredDevices = computed(() => {
  const q = deviceKeyword.value.trim().toLowerCase()
  if (!q) return devices.value
  return devices.value.filter(
    (d) =>
      d.device_code.toLowerCase().includes(q) ||
      d.name.toLowerCase().includes(q) ||
      d.building_name.toLowerCase().includes(q) ||
      (d.last_ip && d.last_ip.toLowerCase().includes(q)),
  )
})

function openDeviceDrawer(d: DeviceItem) {
  activeDevice.value = d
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
}

watch(
  () => props.inspectDeviceId,
  (id) => {
    if (!id) return
    subTab.value = 'terminals'
    const found = devices.value.find((d) => d.device_id === id)
    if (found) {
      openDeviceDrawer(found)
      emit('inspected')
    }
  },
  { immediate: true },
)

watch(devices, (list) => {
  if (activeDevice.value) {
    const updated = list.find((d) => d.device_id === activeDevice.value?.device_id)
    if (updated) activeDevice.value = updated
  }
})

function deviceStatusTone(status: string) {
  if (status === 'ONLINE') return 'success' as const
  if (status === 'DISABLED') return 'danger' as const
  return 'warning' as const
}

function openApprovePairing(p: PendingPairing) {
  pairForm.value.pairing_code = p.pairing_code
  pairForm.value.device_code = ''
  pairForm.value.name = ''
  if (!pairForm.value.building_id && buildings.value.length > 0) {
    pairForm.value.building_id = buildings.value[0].id
  }
  pairModalOpen.value = true
}

async function submitApprovePairing() {
  busy.value = true
  try {
    await api.approvePairing(pairForm.value)
    pairModalOpen.value = false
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
    const params =
      action === 'OPEN_DOOR'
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
    notify(`设备 ${deviceConfigForm.value.device_code} 配置已保存并下发`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function confirmRemoveDevice() {
  const target = confirmDeleteDeviceTarget.value
  if (!target) return
  confirmDeleteDeviceTarget.value = null
  busy.value = true
  try {
    await api.deleteDevice(target.device_id)
    if (activeDevice.value?.device_id === target.device_id) {
      activeDevice.value = null
    }
    notify(`已删除无历史流水的设备 ${target.device_code}`)
    await loadAll()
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

async function confirmRemoveUser() {
  const u = confirmDeleteUserTarget.value
  if (!u) return
  confirmDeleteUserTarget.value = null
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
</script>

<template>
  <div class="view-stack">
    <div v-if="isAdmin" style="display: flex; align-items: center; justify-content: space-between; flex-wrap: wrap; gap: 12px">
      <div class="subtabs" role="tablist" aria-label="设备管理子视图">
        <button
          type="button"
          role="tab"
          :aria-selected="subTab === 'terminals'"
          class="subtab"
          :class="{ active: subTab === 'terminals' }"
          @click="subTab = 'terminals'"
        >
          门禁终端与配对
        </button>
        <button
          type="button"
          role="tab"
          :aria-selected="subTab === 'topology'"
          class="subtab"
          :class="{ active: subTab === 'topology' }"
          @click="subTab = 'topology'"
        >
          园区与楼栋拓扑
        </button>
        <button
          type="button"
          role="tab"
          :aria-selected="subTab === 'accounts'"
          class="subtab"
          :class="{ active: subTab === 'accounts' }"
          @click="subTab = 'accounts'"
        >
          系统账号与权限
        </button>
      </div>
    </div>

    <template v-if="subTab === 'terminals' || !isAdmin">
      <!-- Pending Pairings Strip -->
      <div v-if="isAdmin && pendingPairings.length > 0" class="panel">
        <div class="panel-head">
          <div>
            <h2 class="panel-title">待认领门禁设备 ({{ pendingPairings.length }})</h2>
            <p class="panel-desc">新接入的边缘门禁正在等待绑定所属楼栋与逻辑编号</p>
          </div>
          <StatusBadge tone="warning" label="待审批" />
        </div>
        <div class="pairing-grid">
          <div v-for="p in pendingPairings" :key="p.hw_uid" class="pairing-item">
            <div>
              <div class="mono" style="font-size: 20px; font-weight: 600; letter-spacing: 0.08em; color: var(--status-warning)">
                {{ p.pairing_code }}
              </div>
              <div class="mono" style="font-size: 12px; color: var(--ink-secondary); margin-top: 4px">
                {{ p.hw_uid }} · {{ p.ip_address }}
              </div>
            </div>
            <BaseButton variant="secondary" size="sm" @click="openApprovePairing(p)">审批绑定</BaseButton>
          </div>
        </div>
      </div>

      <!-- Devices Table -->
      <DataTableShell
        title="已接入门禁终端"
        subtitle="点击任意设备行打开右侧控制与参数配置抽屉"
        :loading="initialLoading && devices.length === 0"
        :empty="filteredDevices.length === 0"
        empty-text="暂无匹配的门禁终端"
        :col-count="8"
      >
        <template #toolbar-left>
          <input
            v-model="deviceKeyword"
            class="control"
            style="width: 240px"
            type="search"
            placeholder="检索设备编号 / 点位 / 楼栋 / IP"
            aria-label="检索设备"
          />
        </template>

        <template #head>
          <tr>
            <th>设备编号</th>
            <th>点位名称</th>
            <th>所属楼栋</th>
            <th>方向</th>
            <th>状态</th>
            <th class="num">同步游标</th>
            <th class="num">CPU 温度 / 版本</th>
            <th class="num">快捷控制</th>
          </tr>
        </template>

        <template #body>
          <tr v-for="d in filteredDevices" :key="d.device_id" class="clickable" @click="openDeviceDrawer(d)">
            <td class="mono" style="font-weight: 600">{{ d.device_code }}</td>
            <td>{{ d.name || '-' }}</td>
            <td>{{ d.building_name }}</td>
            <td>
              <StatusBadge tone="neutral" :label="d.direction" mono />
            </td>
            <td>
              <StatusBadge :tone="deviceStatusTone(d.status)" :label="d.status" mono />
            </td>
            <td class="num">#{{ d.last_sync_seq }}</td>
            <td class="num">
              <span>{{ d.cpu_temp_c != null ? d.cpu_temp_c.toFixed(1) + '°C' : '-' }}</span>
              <span style="color: var(--ink-secondary); margin-left: 6px">v{{ d.app_version || '-' }}</span>
            </td>
            <td class="num" @click.stop>
              <div class="row-actions">
                <BaseButton
                  variant="secondary"
                  size="sm"
                  :disabled="d.status === 'DISABLED' || busy"
                  @click="sendDeviceCmd(d.device_id, 'OPEN_DOOR')"
                >
                  <AppIcon name="door" :size="14" />
                  <span>开门</span>
                </BaseButton>
                <BaseButton variant="ghost" size="sm" @click="openDeviceDrawer(d)">
                  <AppIcon name="sliders" :size="14" />
                  <span>控制台</span>
                </BaseButton>
              </div>
            </td>
          </tr>
        </template>
      </DataTableShell>
    </template>

    <!-- Sub-tab: Zones & Buildings -->
    <template v-else-if="subTab === 'topology' && isAdmin">
      <div class="split-2">
        <form class="panel" @submit.prevent="submitZone">
          <div class="panel-head">
            <div>
              <h2 class="panel-title">新建宿舍园区</h2>
              <p class="panel-desc">园区作为楼栋的上一级逻辑分组</p>
            </div>
          </div>
          <div style="display: flex; flex-direction: column; gap: 12px">
            <div class="field">
              <label class="field-label" for="z-code">园区编码</label>
              <input id="z-code" v-model="zoneForm.code" class="control mono" type="text" required placeholder="例如 EAST" />
            </div>
            <div class="field">
              <label class="field-label" for="z-name">园区名称</label>
              <input id="z-name" v-model="zoneForm.name" class="control" type="text" required placeholder="例如 东区宿舍" />
            </div>
            <div>
              <BaseButton type="submit" variant="secondary" :disabled="busy">创建园区</BaseButton>
            </div>
          </div>
        </form>

        <form class="panel" @submit.prevent="submitBuilding">
          <div class="panel-head">
            <div>
              <h2 class="panel-title">新建宿舍楼栋</h2>
              <p class="panel-desc">配置楼栋编码及性别门禁防呆策略</p>
            </div>
          </div>
          <div class="form-grid">
            <div class="field form-grid-full">
              <label class="field-label" for="b-zone">所属园区</label>
              <select id="b-zone" v-model="buildingForm.zone_id" class="control" required>
                <option v-for="z in zones" :key="z.id" :value="z.id">{{ z.name }} ({{ z.code }})</option>
              </select>
            </div>
            <div class="field">
              <label class="field-label" for="b-code">楼栋编码</label>
              <input id="b-code" v-model="buildingForm.code" class="control mono" type="text" required placeholder="例如 E3" />
            </div>
            <div class="field">
              <label class="field-label" for="b-name">楼栋名称</label>
              <input id="b-name" v-model="buildingForm.name" class="control" type="text" required placeholder="例如 东区3号楼" />
            </div>
            <div class="field form-grid-full">
              <label class="field-label" for="b-gender">性别门禁策略（防呆校验）</label>
              <select id="b-gender" v-model="buildingForm.gender_policy" class="control">
                <option value="M">仅限男生 (M)</option>
                <option value="F">仅限女生 (F)</option>
                <option value="MIX">混合 / 通用 (MIX)</option>
              </select>
            </div>
            <div class="form-grid-full">
              <BaseButton type="submit" variant="primary" :disabled="busy">创建楼栋</BaseButton>
            </div>
          </div>
        </form>
      </div>

      <DataTableShell
        title="已有楼栋列表"
        :subtitle="`共 ${zones.length} 个园区 · ${buildings.length} 栋宿舍楼`"
        :empty="buildings.length === 0"
        empty-text="暂未创建宿舍楼栋"
        :col-count="5"
      >
        <template #head>
          <tr>
            <th>楼栋编码</th>
            <th>楼栋名称</th>
            <th>所属园区</th>
            <th class="num">楼层数</th>
            <th>性别策略</th>
          </tr>
        </template>
        <template #body>
          <tr v-for="b in buildings" :key="b.id">
            <td class="mono" style="font-weight: 600">{{ b.code }}</td>
            <td>{{ b.name }}</td>
            <td>{{ b.zone_name }}</td>
            <td class="num">{{ b.floors }}</td>
            <td>
              <StatusBadge
                :tone="b.gender_policy === 'MIX' ? 'neutral' : 'info'"
                :label="b.gender_policy === 'M' ? '仅男生 (M)' : b.gender_policy === 'F' ? '仅女生 (F)' : '混合 (MIX)'"
              />
            </td>
          </tr>
        </template>
      </DataTableShell>
    </template>

    <!-- Sub-tab: Accounts & Permissions -->
    <template v-else-if="subTab === 'accounts' && isAdmin">
      <div class="split-2">
        <form class="panel" @submit.prevent="submitCreateUser">
          <div class="panel-head">
            <div>
              <h2 class="panel-title">新增门卫 / 管理员账号</h2>
              <p class="panel-desc">分配管理中心登录账号与角色权限</p>
            </div>
          </div>
          <div style="display: flex; flex-direction: column; gap: 12px">
            <div class="field">
              <label class="field-label" for="u-name">用户名</label>
              <input id="u-name" v-model="newUserForm.username" class="control mono" type="text" required placeholder="例如 guard2" />
            </div>
            <div class="field">
              <label class="field-label" for="u-pass">初始密码（至少 6 位）</label>
              <input id="u-pass" v-model="newUserForm.password" class="control" type="password" required minlength="6" />
            </div>
            <div class="field">
              <label class="field-label" for="u-role">权限角色</label>
              <select id="u-role" v-model="newUserForm.role" class="control">
                <option value="GUARD">门卫 (GUARD · 开锁/上锁/看记录)</option>
                <option value="SUPER_ADMIN">管理员 (SUPER_ADMIN · 全部权限)</option>
              </select>
            </div>
            <div>
              <BaseButton type="submit" variant="primary" :disabled="busy">创建账号</BaseButton>
            </div>
          </div>
        </form>

        <DataTableShell
          title="系统账号与权限列表"
          :subtitle="`共 ${adminUsers.length} 个管理账号`"
          :empty="adminUsers.length === 0"
          empty-text="暂无系统账号"
          :col-count="3"
        >
          <template #head>
            <tr>
              <th>账号</th>
              <th>角色</th>
              <th class="num">操作</th>
            </tr>
          </template>
          <template #body>
            <tr v-for="u in adminUsers" :key="u.id">
              <td class="mono" style="font-weight: 600">{{ u.username }}</td>
              <td>
                <StatusBadge
                  :tone="u.role === 'SUPER_ADMIN' ? 'accent' : 'warning'"
                  :label="u.role === 'SUPER_ADMIN' ? '管理员 (SUPER_ADMIN)' : '门卫 (GUARD)'"
                />
              </td>
              <td class="num">
                <BaseButton
                  variant="danger"
                  size="sm"
                  :disabled="u.username === currentUsername || busy"
                  @click="confirmDeleteUserTarget = u"
                >
                  删除
                </BaseButton>
              </td>
            </tr>
          </template>
        </DataTableShell>
      </div>
    </template>

    <!-- Slide-Over Drawer: Device Control & Config -->
    <SlideOverDrawer
      :open="!!activeDevice"
      :title="activeDevice ? `设备控制台 · ${activeDevice.device_code}` : ''"
      :subtitle="activeDevice ? `${activeDevice.building_name} · hw_uid ${activeDevice.hw_uid}` : ''"
      @close="activeDevice = null"
    >
      <template v-if="activeDevice">
        <div class="detail-kv-grid">
          <div>
            <div class="detail-kv-label">在线状态</div>
            <div class="detail-kv-value">
              <StatusBadge :tone="deviceStatusTone(activeDevice.status)" :label="activeDevice.status" mono />
            </div>
          </div>
          <div>
            <div class="detail-kv-label">最近 IP</div>
            <div class="detail-kv-value mono">{{ activeDevice.last_ip || '-' }}</div>
          </div>
          <div>
            <div class="detail-kv-label">最后心跳</div>
            <div class="detail-kv-value mono">{{ fmtTime(activeDevice.last_heartbeat_at) }}</div>
          </div>
          <div>
            <div class="detail-kv-label">同步游标 / 温度</div>
            <div class="detail-kv-value mono">
              #{{ activeDevice.last_sync_seq }} · {{ activeDevice.cpu_temp_c != null ? activeDevice.cpu_temp_c.toFixed(1) + '°C' : '-' }}
            </div>
          </div>
          <div class="form-grid-full">
            <div class="detail-kv-label">程序与模型版本</div>
            <div class="detail-kv-value mono">APP v{{ activeDevice.app_version || '-' }} · MODEL {{ activeDevice.model_version || '-' }}</div>
          </div>
        </div>

        <div class="drawer-section">
          <div class="section-label">MQTT 远程执勤指令</div>
          <div class="cmd-grid">
            <BaseButton
              variant="primary"
              :disabled="activeDevice.status === 'DISABLED' || busy"
              @click="sendDeviceCmd(activeDevice.device_id, 'OPEN_DOOR')"
            >
              <AppIcon name="door" :size="14" />
              <span>远程开门 (3s)</span>
            </BaseButton>
            <BaseButton
              variant="secondary"
              :disabled="activeDevice.status === 'DISABLED' || busy"
              @click="sendDeviceCmd(activeDevice.device_id, 'LOCK_DOOR')"
            >
              <AppIcon name="lock" :size="14" />
              <span>立即上锁</span>
            </BaseButton>
            <BaseButton
              variant="secondary"
              :disabled="activeDevice.status === 'DISABLED' || busy"
              @click="sendDeviceCmd(activeDevice.device_id, 'TRIGGER_EXIT_BUTTON')"
            >
              <span>触发出门按钮</span>
            </BaseButton>
            <BaseButton
              variant="secondary"
              :disabled="activeDevice.status === 'DISABLED' || busy"
              @click="sendDeviceCmd(activeDevice.device_id, 'SET_DIRECTION', { direction: 'IN' })"
            >
              <span>设为进门 (IN)</span>
            </BaseButton>
            <BaseButton
              variant="secondary"
              :disabled="activeDevice.status === 'DISABLED' || busy"
              @click="sendDeviceCmd(activeDevice.device_id, 'SET_DIRECTION', { direction: 'OUT' })"
            >
              <span>设为出门 (OUT)</span>
            </BaseButton>
            <BaseButton
              variant="secondary"
              :disabled="activeDevice.status === 'DISABLED' || busy"
              @click="sendDeviceCmd(activeDevice.device_id, 'WAKE_SCREEN')"
            >
              <span>唤醒屏幕</span>
            </BaseButton>
            <BaseButton
              variant="secondary"
              :disabled="activeDevice.status === 'DISABLED' || busy"
              @click="sendDeviceCmd(activeDevice.device_id, 'SLEEP_SCREEN')"
            >
              <span>熄屏待机</span>
            </BaseButton>
          </div>
        </div>

        <div v-if="isAdmin" class="drawer-section">
          <div class="section-label">调试与同步指令</div>
          <div class="cmd-grid">
            <BaseButton
              variant="secondary"
              size="sm"
              :disabled="activeDevice.status === 'DISABLED' || busy"
              @click="sendDeviceCmd(activeDevice.device_id, 'SIMULATE_DOOR_OPEN', { open: true })"
            >
              模拟门开
            </BaseButton>
            <BaseButton
              variant="secondary"
              size="sm"
              :disabled="activeDevice.status === 'DISABLED' || busy"
              @click="sendDeviceCmd(activeDevice.device_id, 'SIMULATE_DOOR_OPEN', { open: false })"
            >
              模拟门关
            </BaseButton>
            <BaseButton
              variant="secondary"
              size="sm"
              :disabled="activeDevice.status === 'DISABLED' || busy"
              @click="sendDeviceCmd(activeDevice.device_id, 'FORCE_RESYNC')"
            >
              强制全量同步
            </BaseButton>
          </div>
        </div>

        <form v-if="isAdmin" id="device-cfg-form" class="drawer-section" @submit.prevent="submitDeviceConfig">
          <div class="section-label">参数与运行配置</div>
          <div class="form-grid">
            <div class="field form-grid-full">
              <label class="field-label" for="dc-name">点位备注名称</label>
              <input id="dc-name" v-model="deviceConfigForm.name" class="control" type="text" />
            </div>
            <div class="field">
              <label class="field-label" for="dc-bldg">归属楼栋</label>
              <select id="dc-bldg" v-model="deviceConfigForm.building_id" class="control" required>
                <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }} ({{ b.code }})</option>
              </select>
            </div>
            <div class="field">
              <label class="field-label" for="dc-dir">通行方向</label>
              <select id="dc-dir" v-model="deviceConfigForm.direction" class="control">
                <option value="IN">进门 (IN)</option>
                <option value="OUT">出门 (OUT)</option>
                <option value="BOTH">双向 (BOTH)</option>
              </select>
            </div>
            <div class="field">
              <label class="field-label" for="dc-status">设备启停状态</label>
              <select id="dc-status" v-model="deviceConfigForm.status" class="control">
                <option value="ONLINE">启用 (NORMAL)</option>
                <option value="DISABLED">禁用 (DISABLED)</option>
              </select>
            </div>
            <div class="field">
              <label class="field-label" for="dc-cd">识别冷却时间 (1~60秒)</label>
              <input id="dc-cd" v-model.number="deviceConfigForm.cooldown_sec" class="control mono" type="number" min="1" max="60" required />
            </div>
            <div class="field">
              <label class="field-label" for="dc-live">活体阈值 (0.20~0.95)</label>
              <input id="dc-live" v-model.number="deviceConfigForm.liveness_threshold" class="control mono" type="number" step="0.01" min="0.20" max="0.95" required />
            </div>
            <div class="field">
              <label class="field-label" for="dc-match">相似度阈值 (0.20~0.85)</label>
              <input id="dc-match" v-model.number="deviceConfigForm.match_threshold" class="control mono" type="number" step="0.005" min="0.20" max="0.85" required />
            </div>
          </div>
          <div style="display: flex; justify-content: space-between; align-items: center; margin-top: 12px; padding-top: 12px; border-block-start: 1px solid var(--border-subtle)">
            <BaseButton variant="danger" size="sm" @click="confirmDeleteDeviceTarget = activeDevice">
              <AppIcon name="trash" :size="14" />
              <span>删除设备</span>
            </BaseButton>
            <BaseButton type="submit" variant="secondary" :disabled="busy">保存参数并下发</BaseButton>
          </div>
        </form>
      </template>
    </SlideOverDrawer>

    <!-- Modal: Approve Pairing -->
    <ConfirmModal :open="pairModalOpen" title="审批绑定门禁设备" :subtitle="`配对码 ${pairForm.pairing_code}`" @close="pairModalOpen = false">
      <form id="pair-approve-form" @submit.prevent="submitApprovePairing" style="display: flex; flex-direction: column; gap: 12px">
        <div class="field">
          <label class="field-label" for="pair-code">配对码</label>
          <input id="pair-code" v-model="pairForm.pairing_code" class="control mono" type="text" readonly />
        </div>
        <div class="field">
          <label class="field-label" for="pair-dev-code">分配逻辑编号</label>
          <input id="pair-dev-code" v-model="pairForm.device_code" class="control mono" type="text" required placeholder="例如 DORM-E3-IN-01" />
        </div>
        <div class="field">
          <label class="field-label" for="pair-dev-name">点位备注名称</label>
          <input id="pair-dev-name" v-model="pairForm.name" class="control" type="text" placeholder="例如 东3栋正门进门机" />
        </div>
        <div class="form-grid">
          <div class="field">
            <label class="field-label" for="pair-bldg">归属楼栋</label>
            <select id="pair-bldg" v-model="pairForm.building_id" class="control" required>
              <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }} ({{ b.code }})</option>
            </select>
          </div>
          <div class="field">
            <label class="field-label" for="pair-dir">通行方向</label>
            <select id="pair-dir" v-model="pairForm.direction" class="control">
              <option value="IN">进门 (IN)</option>
              <option value="OUT">出门 (OUT)</option>
              <option value="BOTH">双向 (BOTH)</option>
            </select>
          </div>
        </div>
      </form>
      <template #footer>
        <BaseButton variant="secondary" @click="pairModalOpen = false">取消</BaseButton>
        <BaseButton type="submit" form="pair-approve-form" variant="primary" :disabled="busy">确认绑定</BaseButton>
      </template>
    </ConfirmModal>

    <!-- Modal: Confirm Delete Device -->
    <ConfirmModal
      :open="!!confirmDeleteDeviceTarget"
      title="确认删除门禁设备？"
      :subtitle="confirmDeleteDeviceTarget?.device_code"
      @close="confirmDeleteDeviceTarget = null"
    >
      <p style="font-size: 13px; color: var(--ink-secondary)">
        仅支持删除无历史通行流水的设备 <strong>{{ confirmDeleteDeviceTarget?.device_code }}</strong>。此操作不可撤销。
      </p>
      <template #footer>
        <BaseButton variant="secondary" @click="confirmDeleteDeviceTarget = null">取消</BaseButton>
        <BaseButton variant="danger" :disabled="busy" @click="confirmRemoveDevice">确认删除</BaseButton>
      </template>
    </ConfirmModal>

    <!-- Modal: Confirm Delete User -->
    <ConfirmModal
      :open="!!confirmDeleteUserTarget"
      title="确认删除系统账号？"
      :subtitle="confirmDeleteUserTarget?.username"
      @close="confirmDeleteUserTarget = null"
    >
      <p style="font-size: 13px; color: var(--ink-secondary)">
        确认删除账号 <strong>{{ confirmDeleteUserTarget?.username }}</strong>？删除后该账号将无法登录管理中心。
      </p>
      <template #footer>
        <BaseButton variant="secondary" @click="confirmDeleteUserTarget = null">取消</BaseButton>
        <BaseButton variant="danger" :disabled="busy" @click="confirmRemoveUser">确认删除</BaseButton>
      </template>
    </ConfirmModal>
  </div>
</template>

<style scoped>
.view-stack {
  display: flex;
  flex-direction: column;
  gap: 16px;
}

.pairing-grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(280px, 1fr));
  gap: 12px;
}

.pairing-item {
  padding: 12px 14px;
  border: 1px solid var(--border-subtle);
  border-radius: var(--radius-md);
  background-color: var(--surface-header);
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
}

.drawer-section {
  display: flex;
  flex-direction: column;
  gap: 10px;
  padding-top: 14px;
  border-block-start: 1px solid var(--border-subtle);
}

.cmd-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 8px;
}
</style>
