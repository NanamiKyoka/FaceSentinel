<script setup lang="ts">
import { computed, ref } from 'vue'
import { api, type ConsecutiveAbsentItem, type CurfewPolicy } from '../api'
import AppIcon from '../components/ui/AppIcon.vue'
import BaseButton from '../components/ui/BaseButton.vue'
import DataTableShell from '../components/ui/DataTableShell.vue'
import KpiMetricStrip, { type KpiMetricItem } from '../components/ui/KpiMetricStrip.vue'
import SlideOverDrawer from '../components/ui/SlideOverDrawer.vue'
import StatusBadge from '../components/ui/StatusBadge.vue'
import { fmtTime, useSentinelState } from '../composables/useSentinelState'

const {
  isAdmin,
  busy,
  initialLoading,
  buildings,
  curfewStats,
  curfewPolicyFlags,
  curfewFilter,
  notify,
  notifyError,
} = useSentinelState()

const selectedAbsent = ref<ConsecutiveAbsentItem | null>(null)

const kpiItems = computed<KpiMetricItem[]>(() => {
  const cs = curfewStats.value
  return [
    {
      key: 'analyzed',
      label: '在校生样本数',
      value: cs ? cs.analyzed_students : '—',
      delta: cs ? `回溯 ${cs.lookback_days} 天` : undefined,
      tone: 'neutral',
    },
    {
      key: 'outside',
      label: '当前外出未归 (最后 OUT)',
      value: cs ? cs.outside_now_count : '—',
      delta: cs && cs.outside_now_count > 0 ? '实时在寝推算' : '全员在寝',
      tone: cs && cs.outside_now_count > 0 ? 'warning' : 'success',
    },
    {
      key: 'late',
      label: `近 ${cs?.lookback_days ?? curfewFilter.value.lookback_days} 天晚归人次`,
      value: cs ? cs.late_count : '—',
      delta: cs ? `${cs.curfew_time} ~ ${cs.morning_time}` : undefined,
      tone: cs && cs.late_count > 0 ? 'warning' : 'success',
    },
    {
      key: 'absent',
      label: `连续未归预警 (≥${cs?.absent_threshold ?? curfewFilter.value.absent_days} 天)`,
      value: cs ? cs.absent_count : '—',
      delta: cs && cs.absent_count > 0 ? '需宿管重点核实' : '无连续未归人员',
      tone: cs && cs.absent_count > 0 ? 'danger' : 'success',
    },
  ]
})

function dormStateTone(state: ConsecutiveAbsentItem['dorm_state']) {
  if (state === 'IN_DORM') return 'success' as const
  if (state === 'OUTSIDE') return 'warning' as const
  return 'neutral' as const
}

function dormStateLabel(state: ConsecutiveAbsentItem['dorm_state']) {
  if (state === 'IN_DORM') return '在寝 (IN_DORM)'
  if (state === 'OUTSIDE') return '外出 (OUTSIDE)'
  return '无记录 (NO_RECORD)'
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

async function exportCurfew() {
  try {
    await api.exportCurfewCsv(curfewFilter.value)
    notify('已导出晚归与连续未归预警 CSV')
  } catch (err) {
    notifyError(err)
  }
}
</script>

<template>
  <div class="view-stack">
    <form class="panel" @submit.prevent="loadCurfewStats">
      <div class="panel-head">
        <div>
          <h2 class="panel-title">宿舍晚归 / 连续未归统计规则</h2>
          <p class="panel-desc">设置宵禁时段窗口、连续未归阈值并同步下发至边缘门禁</p>
        </div>
        <div style="display: flex; gap: 8px; flex-wrap: wrap">
          <BaseButton variant="secondary" size="sm" @click="exportCurfew">
            <AppIcon name="download" :size="14" />
            <span>导出预警 CSV</span>
          </BaseButton>
          <BaseButton v-if="isAdmin" variant="secondary" size="sm" :disabled="busy" @click="saveCurfewPolicy">
            保存并下发边缘端
          </BaseButton>
          <BaseButton type="submit" variant="primary" size="sm" :disabled="busy">
            立即统计分析
          </BaseButton>
        </div>
      </div>

      <div class="rule-grid">
        <div class="field">
          <label class="field-label" for="cf-start">晚归起始时刻</label>
          <input id="cf-start" v-model="curfewFilter.curfew_time" class="control mono" type="time" required />
        </div>
        <div class="field">
          <label class="field-label" for="cf-end">次日截止时刻</label>
          <input id="cf-end" v-model="curfewFilter.morning_time" class="control mono" type="time" required />
        </div>
        <div class="field">
          <label class="field-label" for="cf-absent">连续未归天数</label>
          <input id="cf-absent" v-model.number="curfewFilter.absent_days" class="control mono" type="number" min="1" max="30" required />
        </div>
        <div class="field">
          <label class="field-label" for="cf-lookback">晚归回溯天数</label>
          <input id="cf-lookback" v-model.number="curfewFilter.lookback_days" class="control mono" type="number" min="1" max="30" required />
        </div>
        <div class="field">
          <label class="field-label" for="cf-bldg">筛选楼栋</label>
          <select id="cf-bldg" v-model="curfewFilter.building_id" class="control">
            <option value="">全部楼栋</option>
            <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }}</option>
          </select>
        </div>
      </div>

      <div style="display: flex; flex-wrap: wrap; gap: 20px; margin-top: 14px; padding-top: 12px; border-block-start: 1px solid var(--border-subtle)">
        <label class="check-row">
          <input v-model="curfewPolicyFlags.enabled" type="checkbox" />
          <span>启用端侧实时晚归识别与主动告警</span>
        </label>
        <label class="check-row">
          <input v-model="curfewPolicyFlags.block_exit" type="checkbox" />
          <span>宵禁时段禁止学生刷脸外出 (OUT)</span>
        </label>
      </div>
    </form>

    <KpiMetricStrip :items="kpiItems" :loading="initialLoading && !curfewStats" />

    <DataTableShell
      title="连续未归 / 长期外出预警名单"
      subtitle="基于最后一次刷脸方向与间隔天数推算"
      :loading="initialLoading && !curfewStats"
      :empty="!curfewStats || curfewStats.consecutive_absent.length === 0"
      empty-text="暂无连续未归预警学生"
      :col-count="8"
    >
      <template #head>
        <tr>
          <th>学号</th>
          <th>姓名</th>
          <th>楼栋 / 宿舍</th>
          <th>在寝推算状态</th>
          <th>最后进门 (IN)</th>
          <th>最后出门 (OUT)</th>
          <th class="num">未归天数</th>
          <th>级别</th>
        </tr>
      </template>
      <template #body>
        <tr
          v-for="a in curfewStats?.consecutive_absent ?? []"
          :key="a.person_uuid"
          class="clickable"
          @click="selectedAbsent = a"
        >
          <td class="mono" style="font-weight: 600">{{ a.person_no }}</td>
          <td>{{ a.person_name }}</td>
          <td>
            <span>{{ a.building_name }}</span>
            <span class="mono" style="color: var(--ink-secondary); margin-left: 6px">{{ a.room_no || '-' }}</span>
          </td>
          <td>
            <StatusBadge :tone="dormStateTone(a.dorm_state)" :label="dormStateLabel(a.dorm_state)" />
          </td>
          <td class="mono">{{ fmtTime(a.last_in_at) }}</td>
          <td class="mono">{{ fmtTime(a.last_out_at) }}</td>
          <td class="num">{{ a.absent_days }} 天</td>
          <td>
            <StatusBadge :tone="a.severity === 'CRITICAL' ? 'danger' : 'warning'" :label="a.severity" mono />
          </td>
        </tr>
      </template>
    </DataTableShell>

    <DataTableShell
      title="晚归通行明细"
      :subtitle="`统计窗口：${curfewStats?.curfew_time ?? '23:00'} ~ 次日 ${curfewStats?.morning_time ?? '05:30'}`"
      :loading="initialLoading && !curfewStats"
      :empty="!curfewStats || curfewStats.late_returns.length === 0"
      empty-text="近期无晚归通行记录"
      :col-count="6"
    >
      <template #head>
        <tr>
          <th>归寝时间</th>
          <th>学号</th>
          <th>姓名</th>
          <th>楼栋 / 宿舍</th>
          <th>门禁终端</th>
          <th class="num">晚归时长</th>
        </tr>
      </template>
      <template #body>
        <tr v-for="l in curfewStats?.late_returns ?? []" :key="l.log_uuid">
          <td class="mono">{{ l.local_time_str }}</td>
          <td class="mono">{{ l.person_no || '-' }}</td>
          <td>{{ l.person_name }}</td>
          <td>
            <span>{{ l.building_name }}</span>
            <span class="mono" style="color: var(--ink-secondary); margin-left: 6px">{{ l.room_no || '-' }}</span>
          </td>
          <td class="mono">{{ l.device_code }} ({{ l.direction }})</td>
          <td class="num">
            <StatusBadge tone="warning" :label="`+${l.late_minutes} 分钟`" mono />
          </td>
        </tr>
      </template>
    </DataTableShell>

    <SlideOverDrawer
      :open="!!selectedAbsent"
      :title="selectedAbsent ? `未归人员详情 · ${selectedAbsent.person_name}` : ''"
      :subtitle="selectedAbsent ? `学号 ${selectedAbsent.person_no}` : ''"
      @close="selectedAbsent = null"
    >
      <template v-if="selectedAbsent">
        <div class="detail-kv-grid">
          <div>
            <div class="detail-kv-label">学号</div>
            <div class="detail-kv-value mono">{{ selectedAbsent.person_no }}</div>
          </div>
          <div>
            <div class="detail-kv-label">姓名</div>
            <div class="detail-kv-value">{{ selectedAbsent.person_name }}</div>
          </div>
          <div>
            <div class="detail-kv-label">楼栋 / 宿舍</div>
            <div class="detail-kv-value">{{ selectedAbsent.building_name }} · {{ selectedAbsent.room_no || '-' }}</div>
          </div>
          <div>
            <div class="detail-kv-label">连续未归天数</div>
            <div class="detail-kv-value mono">{{ selectedAbsent.absent_days }} 天</div>
          </div>
          <div>
            <div class="detail-kv-label">在寝推算状态</div>
            <div class="detail-kv-value">
              <StatusBadge :tone="dormStateTone(selectedAbsent.dorm_state)" :label="dormStateLabel(selectedAbsent.dorm_state)" />
            </div>
          </div>
          <div>
            <div class="detail-kv-label">预警级别</div>
            <div class="detail-kv-value">
              <StatusBadge :tone="selectedAbsent.severity === 'CRITICAL' ? 'danger' : 'warning'" :label="selectedAbsent.severity" mono />
            </div>
          </div>
          <div>
            <div class="detail-kv-label">最后进门时间 (IN)</div>
            <div class="detail-kv-value mono">{{ fmtTime(selectedAbsent.last_in_at) }}</div>
          </div>
          <div>
            <div class="detail-kv-label">最后出门时间 (OUT)</div>
            <div class="detail-kv-value mono">{{ fmtTime(selectedAbsent.last_out_at) }}</div>
          </div>
        </div>
      </template>
      <template #footer>
        <BaseButton variant="secondary" @click="selectedAbsent = null">关闭</BaseButton>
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

.rule-grid {
  display: grid;
  grid-template-columns: repeat(auto-fit, minmax(150px, 1fr));
  gap: 12px;
}
</style>
