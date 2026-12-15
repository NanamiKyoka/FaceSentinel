<script setup lang="ts">
import AppIcon from './AppIcon.vue'
import BaseButton from './BaseButton.vue'
import { usePreferences } from '../../composables/usePreferences'

withDefaults(
  defineProps<{
    title?: string
    subtitle?: string
    loading?: boolean
    empty?: boolean
    emptyText?: string
    emptyActionText?: string
    skeletonRows?: number
    colCount?: number
    showDensityToggle?: boolean
    maxHeight?: string
  }>(),
  {
    title: '',
    subtitle: '',
    loading: false,
    empty: false,
    emptyText: '暂无数据记录',
    emptyActionText: '',
    skeletonRows: 5,
    colCount: 6,
    showDensityToggle: true,
    maxHeight: 'min(540px, 68vh)',
  },
)

const emit = defineEmits<{
  (e: 'emptyAction'): void
}>()

const { tableDensity, toggleDensity } = usePreferences()
</script>

<template>
  <div class="dt-container">
    <div v-if="title || $slots['toolbar-left'] || $slots['toolbar-right'] || showDensityToggle" class="dt-header">
      <div class="dt-header-top" v-if="title || subtitle">
        <div>
          <h2 v-if="title" class="panel-title">{{ title }}</h2>
          <p v-if="subtitle" class="panel-desc">{{ subtitle }}</p>
        </div>
        <slot name="header-right" />
      </div>

      <div v-if="$slots['toolbar-left'] || $slots['toolbar-right'] || showDensityToggle" class="dt-toolbar">
        <div class="dt-toolbar-left">
          <slot name="toolbar-left" />
        </div>
        <div class="dt-toolbar-right">
          <slot name="toolbar-right" />
          <BaseButton
            v-if="showDensityToggle"
            variant="ghost"
            size="sm"
            :title="tableDensity === 'compact' ? '切换为标准行高 (44px)' : '切换为紧凑行高 (36px)'"
            @click="toggleDensity"
          >
            <AppIcon name="density" :size="14" />
            <span>{{ tableDensity === 'compact' ? '紧凑' : '标准' }}</span>
          </BaseButton>
        </div>
      </div>
    </div>

    <div class="dt-scroll" :class="`density-${tableDensity}`" :style="{ maxHeight }" tabindex="0" role="region" :aria-label="title || '数据表格'">
      <table class="dt-table">
        <thead>
          <slot name="head" />
        </thead>
        <tbody v-if="loading">
          <tr v-for="idx in skeletonRows" :key="idx" class="dt-skeleton-row">
            <td :colspan="colCount">
              <div class="dt-skeleton-bar"></div>
            </td>
          </tr>
        </tbody>
        <tbody v-else-if="empty">
          <tr>
            <td :colspan="colCount" class="dt-empty-cell">
              <div class="dt-empty">
                <AppIcon name="empty" :size="24" class="dt-empty-icon" />
                <p class="dt-empty-text">{{ emptyText }}</p>
                <BaseButton v-if="emptyActionText" variant="secondary" size="sm" @click="emit('emptyAction')">
                  {{ emptyActionText }}
                </BaseButton>
              </div>
            </td>
          </tr>
        </tbody>
        <tbody v-else>
          <slot name="body" />
        </tbody>
      </table>
    </div>
  </div>
</template>

<style scoped>
.dt-container {
  background-color: var(--surface);
  border: 1px solid var(--border-subtle);
  border-radius: var(--radius-lg);
  overflow: hidden;
}

.dt-header {
  padding: 14px 18px 12px;
  border-block-end: 1px solid var(--border-subtle);
  display: flex;
  flex-direction: column;
  gap: 10px;
}

.dt-header-top {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  flex-wrap: wrap;
}

.dt-toolbar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  flex-wrap: wrap;
  gap: 8px;
}

.dt-toolbar-left,
.dt-toolbar-right {
  display: flex;
  align-items: center;
  flex-wrap: wrap;
  gap: 8px;
}

.dt-scroll {
  overflow: auto;
  width: 100%;
}

.dt-table {
  width: 100%;
  border-collapse: collapse;
  font-size: var(--text-table);
  font-variant-numeric: tabular-nums;
}

.dt-table :deep(thead) {
  position: sticky;
  top: 0;
  z-index: 2;
  background-color: var(--surface-header);
}

.dt-table :deep(thead th) {
  height: 38px;
  padding: 0 14px;
  border-block-end: 1px solid var(--border-subtle);
  font-size: 12px;
  font-weight: 500;
  color: var(--ink-secondary);
  text-align: left;
  white-space: nowrap;
}

.dt-table :deep(thead th.num) {
  text-align: right;
}

.dt-table :deep(tbody tr) {
  border-block-end: 1px solid var(--border-subtle);
  transition: background-color var(--motion-fast);
}

.dt-table :deep(tbody tr:last-child) {
  border-block-end: none;
}

.dt-table :deep(tbody tr:hover) {
  background-color: var(--surface-row-hover);
}

.dt-table :deep(tbody tr.clickable) {
  cursor: pointer;
}

.dt-table :deep(tbody td),
.dt-table :deep(tbody th) {
  padding: 0 14px;
  height: var(--table-row-height);
  color: var(--ink-primary);
  font-weight: 400;
  white-space: nowrap;
  vertical-align: middle;
}

.density-compact .dt-table :deep(tbody td),
.density-compact .dt-table :deep(tbody th) {
  height: var(--table-row-compact);
}

.dt-table :deep(tbody td.num),
.dt-table :deep(tbody th.num) {
  text-align: right;
  font-family: var(--font-mono);
  font-variant-numeric: tabular-nums;
}

.dt-table :deep(tbody td.mono),
.dt-table :deep(tbody th.mono) {
  font-family: var(--font-mono);
  font-variant-numeric: tabular-nums;
}

.dt-table :deep(.row-actions) {
  display: inline-flex;
  align-items: center;
  justify-content: flex-end;
  gap: 4px;
}

.dt-skeleton-row td {
  padding: 0 14px;
}

.dt-skeleton-bar {
  height: 14px;
  width: 100%;
  border-radius: var(--radius-sm);
  background-color: var(--surface-subtle);
  animation: dt-pulse 1.4s ease-in-out infinite;
}

@keyframes dt-pulse {
  0%,
  100% {
    opacity: 0.6;
  }
  50% {
    opacity: 1;
  }
}

.dt-empty-cell {
  height: auto !important;
  padding: 36px 16px !important;
  text-align: center;
}

.dt-empty {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 10px;
}

.dt-empty-icon {
  color: var(--ink-muted);
}

.dt-empty-text {
  font-size: 13px;
  color: var(--ink-secondary);
}
</style>
