<script setup lang="ts">
import { computed, ref } from 'vue'
import { api } from '../api'
import BaseButton from '../components/ui/BaseButton.vue'
import DataTableShell from '../components/ui/DataTableShell.vue'
import SlideOverDrawer from '../components/ui/SlideOverDrawer.vue'
import StatusBadge from '../components/ui/StatusBadge.vue'
import { fmtTime, useSentinelState, type OtaTask } from '../composables/useSentinelState'

const {
  busy,
  initialLoading,
  devices,
  otaReleases,
  otaTasks,
  otaForm,
  selectedRolloutReleaseId,
  selectedRolloutDeviceIds,
  notify,
  notifyError,
  loadAll,
} = useSentinelState()

const otaFile = ref<File | null>(null)
const selectedTask = ref<OtaTask | null>(null)

const selectedRelease = computed(() =>
  selectedTask.value ? otaReleases.value.find((r) => r.release_id === selectedTask.value?.release_id) ?? null : null,
)

function taskStatusTone(status: string) {
  if (status === 'HEALTHY') return 'success' as const
  if (status === 'ROLLED_BACK' || status === 'FAILED') return 'danger' as const
  return 'warning' as const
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
</script>

<template>
  <div class="view-stack">
    <div class="split-2">
      <form class="panel" @submit.prevent="submitOtaRelease">
        <div class="panel-head">
          <div>
            <h2 class="panel-title">发布 OTA 升级包</h2>
            <p class="panel-desc">自动计算 SHA-256 校验值与 Ed25519 制品签名</p>
          </div>
        </div>
        <div class="form-grid">
          <div class="field">
            <label class="field-label" for="o-type">制品类型</label>
            <select id="o-type" v-model="otaForm.artifact_type" class="control">
              <option value="APP">主程序 (APP)</option>
              <option value="MODEL">ONNX 模型包 (MODEL)</option>
              <option value="CFG">配置包 (CFG)</option>
            </select>
          </div>
          <div class="field">
            <label class="field-label" for="o-ver">版本号</label>
            <input id="o-ver" v-model="otaForm.version" class="control mono" type="text" required placeholder="例如 0.3.0" />
          </div>
          <div class="field">
            <label class="field-label" for="o-arch">目标架构</label>
            <input id="o-arch" v-model="otaForm.arch" class="control mono" type="text" required />
          </div>
          <div class="field">
            <label class="field-label" for="o-min">最低兼容版本</label>
            <input id="o-min" v-model="otaForm.min_compatible_version" class="control mono" type="text" />
          </div>
          <div class="field form-grid-full">
            <label class="field-label" for="o-file">压缩包文件 (.tar.gz)</label>
            <input id="o-file" class="control-file" type="file" accept=".tar.gz,.tgz" required @change="onOtaFileSelected" />
          </div>
          <div class="form-grid-full">
            <BaseButton type="submit" variant="secondary" :disabled="busy">上传并签名发布</BaseButton>
          </div>
        </div>
      </form>

      <form class="panel" @submit.prevent="submitOtaRollout">
        <div class="panel-head">
          <div>
            <h2 class="panel-title">灰度 / 批量下发升级任务</h2>
            <p class="panel-desc">建议先勾选 1~2 台金丝雀设备验证健康上报后再全量推送</p>
          </div>
        </div>
        <div style="display: flex; flex-direction: column; gap: 12px">
          <div class="field">
            <label class="field-label" for="o-rel">选择发布版本</label>
            <select id="o-rel" v-model="selectedRolloutReleaseId" class="control mono" required>
              <option v-for="r in otaReleases" :key="r.release_id" :value="r.release_id">
                [{{ r.artifact_type }}] v{{ r.version }} ({{ r.arch }})
              </option>
            </select>
          </div>
          <div class="field">
            <span class="field-label">目标门禁设备 ({{ selectedRolloutDeviceIds.length }} 台已选)</span>
            <div class="device-checklist">
              <label v-for="d in devices" :key="d.device_id" class="check-row">
                <input v-model="selectedRolloutDeviceIds" type="checkbox" :value="d.device_id" />
                <span class="mono" style="font-size: 12px">{{ d.device_code }}</span>
                <span style="font-size: 12px; color: var(--ink-secondary)">{{ d.building_name }} · {{ d.status }}</span>
              </label>
              <span v-if="devices.length === 0" style="font-size: 12px; color: var(--ink-muted)">暂无可推送设备</span>
            </div>
          </div>
          <div>
            <BaseButton type="submit" variant="primary" :disabled="busy">推送 OTA 指令</BaseButton>
          </div>
        </div>
      </form>
    </div>

    <DataTableShell
      title="OTA 设备升级状态机追踪"
      subtitle="点击任务行查看签名摘要与升级回滚诊断"
      :loading="initialLoading && otaTasks.length === 0"
      :empty="otaTasks.length === 0"
      empty-text="暂无 OTA 升级任务"
      :col-count="5"
    >
      <template #head>
        <tr>
          <th>设备编号</th>
          <th>目标版本</th>
          <th>升级状态</th>
          <th>详情 / 错误信息</th>
          <th>更新时间</th>
        </tr>
      </template>
      <template #body>
        <tr v-for="t in otaTasks" :key="t.task_uuid" class="clickable" @click="selectedTask = t">
          <td class="mono" style="font-weight: 600">{{ t.device_code }}</td>
          <td class="mono">[{{ t.artifact_type }}] v{{ t.version }}</td>
          <td>
            <StatusBadge :tone="taskStatusTone(t.status)" :label="t.status" mono />
          </td>
          <td>{{ t.error_msg || '-' }}</td>
          <td class="mono">{{ fmtTime(t.updated_at) }}</td>
        </tr>
      </template>
    </DataTableShell>

    <SlideOverDrawer
      :open="!!selectedTask"
      :title="selectedTask ? `OTA 任务详情 · ${selectedTask.device_code}` : ''"
      :subtitle="selectedTask ? selectedTask.task_uuid : ''"
      @close="selectedTask = null"
    >
      <template v-if="selectedTask">
        <div class="detail-kv-grid">
          <div>
            <div class="detail-kv-label">目标设备</div>
            <div class="detail-kv-value mono">{{ selectedTask.device_code }}</div>
          </div>
          <div>
            <div class="detail-kv-label">任务状态</div>
            <div class="detail-kv-value">
              <StatusBadge :tone="taskStatusTone(selectedTask.status)" :label="selectedTask.status" mono />
            </div>
          </div>
          <div>
            <div class="detail-kv-label">目标版本</div>
            <div class="detail-kv-value mono">[{{ selectedTask.artifact_type }}] v{{ selectedTask.version }}</div>
          </div>
          <div>
            <div class="detail-kv-label">更新时间</div>
            <div class="detail-kv-value mono">{{ fmtTime(selectedTask.updated_at) }}</div>
          </div>
          <div class="form-grid-full">
            <div class="detail-kv-label">状态说明 / 错误日志</div>
            <div class="detail-kv-value">{{ selectedTask.error_msg || '无异常报错' }}</div>
          </div>
        </div>

        <div v-if="selectedRelease" class="detail-kv-grid">
          <div class="form-grid-full">
            <div class="detail-kv-label">制品包体积 / 架构</div>
            <div class="detail-kv-value mono">{{ selectedRelease.size_bytes }} bytes · {{ selectedRelease.arch }}</div>
          </div>
          <div class="form-grid-full">
            <div class="detail-kv-label">SHA-256</div>
            <div class="detail-kv-value mono">{{ selectedRelease.sha256 }}</div>
          </div>
          <div class="form-grid-full">
            <div class="detail-kv-label">Ed25519 签名</div>
            <div class="detail-kv-value mono">{{ selectedRelease.ed25519_sig }}</div>
          </div>
        </div>
      </template>
      <template #footer>
        <BaseButton variant="secondary" @click="selectedTask = null">关闭</BaseButton>
      </template>
    </SlideOverDrawer>
  </div>
</template>

<style scoped>
.view-stack {
  display: flex;
  flex-direction: column;
  gap: 16px;
}

.device-checklist {
  display: flex;
  flex-direction: column;
  gap: 6px;
  max-height: 164px;
  overflow-y: auto;
  padding: 10px 12px;
  border: 1px solid var(--border-subtle);
  border-radius: var(--radius-md);
  background-color: var(--surface-header);
}
</style>
