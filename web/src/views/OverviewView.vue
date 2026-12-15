<script setup lang="ts">
import { computed, ref } from 'vue'
import { api } from '../api'
import AppIcon from '../components/ui/AppIcon.vue'
import BaseButton from '../components/ui/BaseButton.vue'
import DataTableShell from '../components/ui/DataTableShell.vue'
import KpiMetricStrip, { type KpiMetricItem } from '../components/ui/KpiMetricStrip.vue'
import SlideOverDrawer from '../components/ui/SlideOverDrawer.vue'
import StatusBadge from '../components/ui/StatusBadge.vue'
import {
  fmtTime,
  formatAlertDetail,
  useSentinelState,
  type AccessLogItem,
  type AlertItem,
} from '../composables/useSentinelState'

const {
  busy,
  initialLoading,
  overview,
  devices,
  logs,
  alerts,
  unresolvedAlerts,
  logFilter,
  notify,
  notifyError,
  loadAll,
} = useSentinelState()

const selectedLog = ref<AccessLogItem | null>(null)
const selectedAlert = ref<AlertItem | null>(null)

const kpiItems = computed<KpiMetricItem[]>(() => {
  const ov = overview.value
  return [
    {
      key: 'devices',
      label: '在线门禁设备',
      value: ov ? `${ov.online_devices} / ${ov.total_devices}` : '—',
      delta: ov && ov.pending_pairings > 0 ? `待配对 ${ov.pending_pairings} 台` : '设备全量托管',
      tone: ov && ov.online_devices < ov.total_devices ? 'warning' : 'success',
    },
    {
      key: 'persons',
      label: '统一底库人员',
      value: ov ? ov.total_persons : '—',
      delta: '中心 SFace 底库已同步',
      tone: 'neutral',
    },
    {
      key: 'pass',
      label: '今日通行 / 假体拦截',
      value: ov ? `${ov.today_pass_count} / ${ov.today_spoof_count}` : '—',
      delta: ov && ov.today_spoof_count > 0 ? `活体拦截 ${ov.today_spoof_count} 次` : '今日零假体攻击',
      tone: ov && ov.today_spoof_count > 0 ? 'warning' : 'success',
    },
    {
      key: 'alerts',
      label: '待处理告警 · 同步游标',
      value: ov ? `${unresolvedAlerts.value.length} · #${ov.latest_sync_seq}` : '—',
      delta: unresolvedAlerts.value.length > 0 ? '需值班核查' : '系统运行平稳',
      tone: unresolvedAlerts.value.length > 0 ? 'danger' : 'success',
    },
  ]
})

function logEventTone(eventType: string) {
  if (eventType === 'PASS') return 'success' as const
  if (eventType === 'LATE_RETURN') return 'warning' as const
  return 'danger' as const
}

function logEventLabel(eventType: string) {
  const map: Record<string, string> = {
    PASS: '放行',
    LATE_RETURN: '晚归放行',
    SPOOF_BLOCKED: '假体拦截',
    STRANGER: '陌生人',
    EXPIRED: '授权过期',
    OUT_OF_SCHEDULE: '非时段',
  }
  return map[eventType] ? `${map[eventType]} (${eventType})` : eventType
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

async function resolveAlert(alertUuid: string) {
  try {
    await api.resolveAlert(alertUuid)
    if (selectedAlert.value?.alert_uuid === alertUuid) {
      selectedAlert.value = { ...selectedAlert.value, resolved: true }
    }
    notify('告警已标记为已处理')
    await loadAll()
  } catch (err) {
    notifyError(err)
  }
}
</script>

<template>
  <div class="view-stack">
    <KpiMetricStrip :items="kpiItems" :loading="initialLoading && !overview" />

    <DataTableShell
      title="设备与安全告警"
      :subtitle="`未处理 ${unresolvedAlerts.length} 条 · 共 ${alerts.length} 条记录`"
      :loading="initialLoading && alerts.length === 0"
      :empty="alerts.length === 0"
      empty-text="当前无设备异常或安全告警记录"
      :col-count="8"
      max-height="300px"
    >
      <template #head>
        <tr>
          <th>设备编号</th>
          <th>楼栋</th>
          <th>告警类型</th>
          <th>级别</th>
          <th>详情摘要</th>
          <th>发生时间</th>
          <th>状态</th>
          <th class="num">操作</th>
        </tr>
      </template>
      <template #body>
        <tr v-for="a in alerts" :key="a.alert_uuid" class="clickable" @click="selectedAlert = a">
          <td class="mono" style="font-weight: 600">{{ a.device_code }}</td>
          <td>{{ a.building_name }}</td>
          <td class="mono">{{ a.alert_type }}</td>
          <td>
            <StatusBadge :tone="a.severity === 'CRITICAL' ? 'danger' : 'warning'" :label="a.severity" mono />
          </td>
          <td>{{ formatAlertDetail(a) }}</td>
          <td class="mono">{{ fmtTime(a.occurred_at) }}</td>
          <td>
            <StatusBadge :tone="a.resolved ? 'success' : 'warning'" :label="a.resolved ? '已处理' : '待处理'" />
          </td>
          <td class="num" @click.stop>
            <div class="row-actions">
              <BaseButton v-if="!a.resolved" variant="secondary" size="sm" @click="resolveAlert(a.alert_uuid)">
                标记已处理
              </BaseButton>
              <BaseButton variant="ghost" size="sm" @click="selectedAlert = a">详情</BaseButton>
            </div>
          </td>
        </tr>
      </template>
    </DataTableShell>

    <DataTableShell
      title="全校宿舍实时通行流水"
      subtitle="点击任意通行记录行可在右侧抽屉核查抓拍图像与活体/相似度分值"
      :loading="initialLoading && logs.length === 0"
      :empty="logs.length === 0"
      empty-text="暂无符合筛选条件的通行流水"
      empty-action-text="重置筛选条件"
      :col-count="8"
      @empty-action="resetLogFilter"
    >
      <template #toolbar-left>
        <form @submit.prevent="applyLogFilter" style="display: flex; flex-wrap: wrap; gap: 6px; align-items: center">
          <input
            v-model="logFilter.keyword"
            class="control"
            style="width: 180px"
            type="search"
            placeholder="姓名 / 设备 / 楼栋"
            aria-label="流水关键字搜索"
          />
          <select v-model="logFilter.device_id" class="control" style="width: 140px" aria-label="按设备筛选">
            <option value="">全部设备</option>
            <option v-for="d in devices" :key="d.device_id" :value="d.device_id">{{ d.device_code }}</option>
          </select>
          <select v-model="logFilter.event_type" class="control" style="width: 160px" aria-label="按事件筛选">
            <option value="">全部事件</option>
            <option value="PASS">放行 (PASS)</option>
            <option value="LATE_RETURN">晚归放行 (LATE_RETURN)</option>
            <option value="SPOOF_BLOCKED">假体拦截 (SPOOF_BLOCKED)</option>
            <option value="STRANGER">陌生人 (STRANGER)</option>
            <option value="EXPIRED">授权过期 (EXPIRED)</option>
            <option value="OUT_OF_SCHEDULE">非时段 (OUT_OF_SCHEDULE)</option>
          </select>
          <select v-model="logFilter.direction" class="control" style="width: 110px" aria-label="按方向筛选">
            <option value="">全部方向</option>
            <option value="IN">IN</option>
            <option value="OUT">OUT</option>
            <option value="BOTH">BOTH</option>
          </select>
          <BaseButton type="submit" variant="primary" size="md" :disabled="busy">筛选</BaseButton>
          <BaseButton type="button" variant="ghost" size="md" @click="resetLogFilter">重置</BaseButton>
        </form>
      </template>

      <template #toolbar-right>
        <BaseButton variant="secondary" size="sm" @click="exportLogs">
          <AppIcon name="download" :size="14" />
          <span>导出 CSV</span>
        </BaseButton>
      </template>

      <template #head>
        <tr>
          <th>通行时间</th>
          <th>设备编号</th>
          <th>楼栋</th>
          <th>人员</th>
          <th>方向</th>
          <th>判定事件</th>
          <th class="num">活体 / 相似度</th>
          <th class="num">抓拍</th>
        </tr>
      </template>

      <template #body>
        <tr v-for="l in logs" :key="l.log_uuid" class="clickable" @click="selectedLog = l">
          <td class="mono">{{ fmtTime(l.occurred_at) }}</td>
          <td class="mono" style="font-weight: 600">{{ l.device_code }}</td>
          <td>{{ l.building_name }}</td>
          <td>{{ l.person_name }}</td>
          <td>
            <StatusBadge tone="neutral" :label="l.direction" mono />
          </td>
          <td>
            <StatusBadge :tone="logEventTone(l.event_type)" :label="logEventLabel(l.event_type)" />
          </td>
          <td class="num">
            <span style="color: var(--ink-secondary); margin-right: 6px">{{ l.liveness_status }}</span>
            <span>{{ l.liveness_score.toFixed(2) }} / {{ l.similarity_score.toFixed(2) }}</span>
          </td>
          <td class="num">
            <BaseButton variant="ghost" size="sm" @click.stop="selectedLog = l">
              {{ l.snapshot_path ? '查看抓拍' : '详情' }}
            </BaseButton>
          </td>
        </tr>
      </template>
    </DataTableShell>

    <!-- Slide-Over Drawer: Access Log Detail -->
    <SlideOverDrawer
      :open="!!selectedLog"
      :title="selectedLog ? `通行记录详情 · ${selectedLog.person_name}` : ''"
      :subtitle="selectedLog ? selectedLog.log_uuid : ''"
      @close="selectedLog = null"
    >
      <template v-if="selectedLog">
        <div class="detail-kv-grid">
          <div>
            <div class="detail-kv-label">通行时间</div>
            <div class="detail-kv-value mono">{{ fmtTime(selectedLog.occurred_at) }}</div>
          </div>
          <div>
            <div class="detail-kv-label">判定结果</div>
            <div class="detail-kv-value">
              <StatusBadge :tone="logEventTone(selectedLog.event_type)" :label="logEventLabel(selectedLog.event_type)" />
            </div>
          </div>
          <div>
            <div class="detail-kv-label">设备 / 楼栋</div>
            <div class="detail-kv-value mono">{{ selectedLog.device_code }} · {{ selectedLog.building_name }}</div>
          </div>
          <div>
            <div class="detail-kv-label">通行方向</div>
            <div class="detail-kv-value mono">{{ selectedLog.direction }}</div>
          </div>
          <div>
            <div class="detail-kv-label">活体检测</div>
            <div class="detail-kv-value mono">{{ selectedLog.liveness_status }} ({{ selectedLog.liveness_score.toFixed(3) }})</div>
          </div>
          <div>
            <div class="detail-kv-label">特征相似度</div>
            <div class="detail-kv-value mono">{{ selectedLog.similarity_score.toFixed(3) }}</div>
          </div>
        </div>

        <div class="field">
          <span class="field-label">现场抓拍影像</span>
          <img
            v-if="selectedLog.snapshot_path"
            :src="api.snapshotUrl(selectedLog.snapshot_path)"
            alt="通行现场抓拍"
            class="snapshot-frame"
          />
          <div v-else class="panel" style="color: var(--ink-secondary); font-size: 13px">本次通行未上传抓拍影像</div>
        </div>
      </template>
      <template #footer>
        <a
          v-if="selectedLog?.snapshot_path"
          :href="api.snapshotUrl(selectedLog.snapshot_path)"
          target="_blank"
          style="text-decoration: none"
        >
          <BaseButton variant="secondary" size="md">新窗口打开原图</BaseButton>
        </a>
        <BaseButton variant="secondary" size="md" @click="selectedLog = null">关闭</BaseButton>
      </template>
    </SlideOverDrawer>

    <!-- Slide-Over Drawer: Alert Detail -->
    <SlideOverDrawer
      :open="!!selectedAlert"
      :title="selectedAlert ? `告警详情 · ${selectedAlert.alert_type}` : ''"
      :subtitle="selectedAlert ? selectedAlert.alert_uuid : ''"
      @close="selectedAlert = null"
    >
      <template v-if="selectedAlert">
        <div class="detail-kv-grid">
          <div>
            <div class="detail-kv-label">设备编号</div>
            <div class="detail-kv-value mono">{{ selectedAlert.device_code }}</div>
          </div>
          <div>
            <div class="detail-kv-label">所属楼栋</div>
            <div class="detail-kv-value">{{ selectedAlert.building_name }}</div>
          </div>
          <div>
            <div class="detail-kv-label">告警级别</div>
            <div class="detail-kv-value">
              <StatusBadge :tone="selectedAlert.severity === 'CRITICAL' ? 'danger' : 'warning'" :label="selectedAlert.severity" mono />
            </div>
          </div>
          <div>
            <div class="detail-kv-label">处理状态</div>
            <div class="detail-kv-value">
              <StatusBadge :tone="selectedAlert.resolved ? 'success' : 'warning'" :label="selectedAlert.resolved ? '已处理' : '待处理'" />
            </div>
          </div>
          <div class="form-grid-full">
            <div class="detail-kv-label">发生时间</div>
            <div class="detail-kv-value mono">{{ fmtTime(selectedAlert.occurred_at) }}</div>
          </div>
          <div class="form-grid-full">
            <div class="detail-kv-label">摘要说明</div>
            <div class="detail-kv-value">{{ formatAlertDetail(selectedAlert) }}</div>
          </div>
        </div>

        <div class="field">
          <span class="field-label">原始载荷 (detail_json)</span>
          <pre
            class="mono"
            style="margin: 0; padding: 12px; border: 1px solid var(--border-subtle); border-radius: var(--radius-md); background: var(--surface-subtle); font-size: 12px; overflow: auto"
          >{{ JSON.stringify(selectedAlert.detail_json || {}, null, 2) }}</pre>
        </div>
      </template>
      <template #footer>
        <BaseButton variant="secondary" @click="selectedAlert = null">关闭</BaseButton>
        <BaseButton
          v-if="selectedAlert && !selectedAlert.resolved"
          variant="primary"
          @click="resolveAlert(selectedAlert.alert_uuid)"
        >
          标记为已处理
        </BaseButton>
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
</style>
