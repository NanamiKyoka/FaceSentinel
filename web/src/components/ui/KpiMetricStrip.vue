<script setup lang="ts">
export interface KpiMetricItem {
  key: string
  label: string
  value: string | number
  delta?: string
  tone?: 'neutral' | 'success' | 'warning' | 'danger' | 'info'
}

defineProps<{
  items: KpiMetricItem[]
  loading?: boolean
}>()
</script>

<template>
  <div class="kpi-strip" :style="{ '--kpi-cols': Math.max(1, items.length) }">
    <div v-for="item in items" :key="item.key" class="kpi-cell">
      <div class="kpi-label">{{ item.label }}</div>
      <div v-if="loading" class="kpi-skeleton" aria-hidden="true"></div>
      <div v-else class="kpi-value mono">{{ item.value }}</div>
      <div v-if="item.delta && !loading" class="kpi-delta" :class="`kpi-delta-${item.tone || 'neutral'}`">
        {{ item.delta }}
      </div>
    </div>
  </div>
</template>

<style scoped>
.kpi-strip {
  display: grid;
  grid-template-columns: repeat(var(--kpi-cols, 4), minmax(0, 1fr));
  background-color: var(--surface);
  border: 1px solid var(--border-subtle);
  border-radius: var(--radius-lg);
  overflow: hidden;
}

.kpi-cell {
  padding: 14px 18px;
  display: flex;
  flex-direction: column;
  gap: 6px;
  min-width: 0;
}

.kpi-cell + .kpi-cell {
  border-inline-start: 1px solid var(--border-subtle);
}

.kpi-label {
  font-size: 12px;
  font-weight: 500;
  color: var(--ink-secondary);
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}

.kpi-value {
  font-size: 26px;
  font-weight: 600;
  line-height: 1.2;
  letter-spacing: -0.02em;
  color: var(--ink-primary);
}

.kpi-delta {
  font-size: 12px;
  font-family: var(--font-mono);
  font-variant-numeric: tabular-nums;
  color: var(--ink-secondary);
}

.kpi-delta-success {
  color: var(--status-success);
}

.kpi-delta-warning {
  color: var(--status-warning);
}

.kpi-delta-danger {
  color: var(--status-danger);
}

.kpi-delta-info {
  color: var(--status-info);
}

.kpi-skeleton {
  height: 30px;
  width: 64%;
  border-radius: var(--radius-sm);
  background-color: var(--surface-subtle);
  animation: kpi-pulse 1.4s ease-in-out infinite;
}

@keyframes kpi-pulse {
  0%,
  100% {
    opacity: 0.65;
  }
  50% {
    opacity: 1;
  }
}

@media (max-width: 900px) {
  .kpi-strip {
    grid-template-columns: repeat(2, minmax(0, 1fr));
  }
  .kpi-cell:nth-child(n + 3) {
    border-block-start: 1px solid var(--border-subtle);
  }
  .kpi-cell:nth-child(odd) {
    border-inline-start: none;
  }
}

@media (max-width: 520px) {
  .kpi-strip {
    grid-template-columns: 1fr;
  }
  .kpi-cell + .kpi-cell {
    border-inline-start: none;
    border-block-start: 1px solid var(--border-subtle);
  }
}
</style>
