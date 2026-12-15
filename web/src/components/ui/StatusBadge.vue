<script setup lang="ts">
export type BadgeTone = 'neutral' | 'success' | 'warning' | 'danger' | 'info' | 'accent'

withDefaults(
  defineProps<{
    tone?: BadgeTone
    label?: string
    mono?: boolean
  }>(),
  {
    tone: 'neutral',
    label: '',
    mono: false,
  },
)
</script>

<template>
  <span class="fs-badge" :class="[`fs-badge-${tone}`, { mono }]">
    <span class="fs-badge-dot" aria-hidden="true"></span>
    <span class="fs-badge-text"><slot>{{ label }}</slot></span>
  </span>
</template>

<style scoped>
.fs-badge {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  height: 22px;
  padding: 0 8px;
  border-radius: var(--radius-sm);
  border: 1px solid var(--border-subtle);
  background-color: var(--surface-subtle);
  color: var(--ink-secondary);
  font-size: 12px;
  font-weight: 500;
  line-height: 1;
  white-space: nowrap;
}

.fs-badge-dot {
  width: 6px;
  height: 6px;
  border-radius: 50%;
  background-color: var(--ink-muted);
  flex-shrink: 0;
}

.fs-badge-success {
  background-color: var(--status-success-bg);
  border-color: var(--status-success-border);
  color: var(--status-success);
}
.fs-badge-success .fs-badge-dot {
  background-color: var(--status-success);
}

.fs-badge-warning {
  background-color: var(--status-warning-bg);
  border-color: var(--status-warning-border);
  color: var(--status-warning);
}
.fs-badge-warning .fs-badge-dot {
  background-color: var(--status-warning);
}

.fs-badge-danger {
  background-color: var(--status-danger-bg);
  border-color: var(--status-danger-border);
  color: var(--status-danger);
}
.fs-badge-danger .fs-badge-dot {
  background-color: var(--status-danger);
}

.fs-badge-info {
  background-color: var(--status-info-bg);
  border-color: var(--status-info-border);
  color: var(--status-info);
}
.fs-badge-info .fs-badge-dot {
  background-color: var(--status-info);
}

.fs-badge-accent {
  background-color: var(--accent-soft);
  border-color: rgba(22, 91, 70, 0.24);
  color: var(--accent-primary);
}
.fs-badge-accent .fs-badge-dot {
  background-color: var(--accent-primary);
}
</style>
