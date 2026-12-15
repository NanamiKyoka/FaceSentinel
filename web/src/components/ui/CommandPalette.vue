<script setup lang="ts">
import { computed, nextTick, onMounted, onUnmounted, ref, watch } from 'vue'
import AppIcon, { type IconName } from './AppIcon.vue'

export interface CommandItem {
  id: string
  group: string
  title: string
  subtitle?: string
  meta?: string
  icon: IconName
  action: () => void
}

const props = defineProps<{
  open: boolean
  items: CommandItem[]
}>()

const emit = defineEmits<{
  (e: 'close'): void
}>()

const query = ref('')
const activeIdx = ref(0)
const inputEl = ref<HTMLInputElement | null>(null)

const filtered = computed(() => {
  const q = query.value.trim().toLowerCase()
  if (!q) return props.items.slice(0, 18)
  return props.items
    .filter(
      (item) =>
        item.title.toLowerCase().includes(q) ||
        (item.subtitle && item.subtitle.toLowerCase().includes(q)) ||
        (item.meta && item.meta.toLowerCase().includes(q)) ||
        item.group.toLowerCase().includes(q),
    )
    .slice(0, 18)
})

watch(
  () => props.open,
  async (val) => {
    if (val) {
      query.value = ''
      activeIdx.value = 0
      await nextTick()
      inputEl.value?.focus()
    }
  },
)

watch(query, () => {
  activeIdx.value = 0
})

function runItem(item: CommandItem | undefined) {
  if (!item) return
  emit('close')
  item.action()
}

function onKeydown(e: KeyboardEvent) {
  if (!props.open) return
  if (e.key === 'Escape') {
    e.preventDefault()
    emit('close')
  } else if (e.key === 'ArrowDown') {
    e.preventDefault()
    if (filtered.value.length > 0) {
      activeIdx.value = (activeIdx.value + 1) % filtered.value.length
    }
  } else if (e.key === 'ArrowUp') {
    e.preventDefault()
    if (filtered.value.length > 0) {
      activeIdx.value = (activeIdx.value - 1 + filtered.value.length) % filtered.value.length
    }
  } else if (e.key === 'Enter') {
    e.preventDefault()
    runItem(filtered.value[activeIdx.value])
  }
}

onMounted(() => window.addEventListener('keydown', onKeydown))
onUnmounted(() => window.removeEventListener('keydown', onKeydown))
</script>

<template>
  <Teleport to="body">
    <div v-if="open" class="cmd-backdrop" @click.self="emit('close')">
      <div class="cmd-dialog" role="dialog" aria-modal="true" aria-label="全局命令面板">
        <div class="cmd-input-row">
          <AppIcon name="search" :size="16" class="cmd-search-icon" />
          <input
            ref="inputEl"
            v-model="query"
            type="text"
            class="cmd-input"
            placeholder="跳转页面、检索设备编号/人员学号、切换主题或表格密度..."
            aria-label="命令搜索"
          />
          <span class="kbd">ESC</span>
        </div>

        <div class="cmd-list" role="listbox">
          <button
            v-for="(item, idx) in filtered"
            :key="item.id"
            type="button"
            role="option"
            :aria-selected="idx === activeIdx"
            class="cmd-item"
            :class="{ active: idx === activeIdx }"
            @mouseenter="activeIdx = idx"
            @click="runItem(item)"
          >
            <span class="cmd-item-left">
              <AppIcon :name="item.icon" :size="15" class="cmd-item-icon" />
              <span class="cmd-item-text">
                <span class="cmd-item-title">{{ item.title }}</span>
                <span v-if="item.subtitle" class="cmd-item-sub mono">{{ item.subtitle }}</span>
              </span>
            </span>
            <span class="cmd-item-right">
              <span v-if="item.meta" class="cmd-item-meta mono">{{ item.meta }}</span>
              <span class="cmd-item-group">{{ item.group }}</span>
            </span>
          </button>

          <div v-if="filtered.length === 0" class="cmd-empty">未找到匹配的页面、记录或操作</div>
        </div>

        <div class="cmd-footer">
          <span><span class="kbd">↑</span> <span class="kbd">↓</span> 选择</span>
          <span><span class="kbd">↵</span> 执行</span>
          <span><span class="kbd">ESC</span> 关闭</span>
        </div>
      </div>
    </div>
  </Teleport>
</template>

<style scoped>
.cmd-backdrop {
  position: fixed;
  inset: 0;
  z-index: 80;
  background-color: var(--backdrop-ink);
  display: flex;
  justify-content: center;
  align-items: flex-start;
  padding: 12vh 16px 24px;
}

.cmd-dialog {
  width: 100%;
  max-width: 560px;
  background-color: var(--surface);
  border: 1px solid var(--border-subtle);
  border-radius: var(--radius-lg);
  box-shadow: var(--shadow-overlay);
  overflow: hidden;
}

.cmd-input-row {
  height: 46px;
  padding: 0 14px;
  border-block-end: 1px solid var(--border-subtle);
  display: flex;
  align-items: center;
  gap: 10px;
}

.cmd-search-icon {
  color: var(--ink-muted);
}

.cmd-input {
  flex: 1;
  border: none;
  background: transparent;
  color: var(--ink-primary);
  font-size: 14px;
  outline: none;
}

.cmd-input::placeholder {
  color: var(--ink-muted);
}

.cmd-list {
  max-height: 360px;
  overflow-y: auto;
  padding: 6px;
  display: flex;
  flex-direction: column;
  gap: 2px;
}

.cmd-item {
  width: 100%;
  padding: 8px 10px;
  border: none;
  border-radius: var(--radius-md);
  background: transparent;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  text-align: left;
  cursor: pointer;
}

.cmd-item.active {
  background-color: var(--surface-subtle);
}

.cmd-item-left {
  display: flex;
  align-items: center;
  gap: 10px;
  min-width: 0;
}

.cmd-item-icon {
  color: var(--ink-secondary);
}

.cmd-item.active .cmd-item-icon {
  color: var(--accent-primary);
}

.cmd-item-text {
  display: flex;
  flex-direction: column;
  min-width: 0;
}

.cmd-item-title {
  font-size: 13px;
  font-weight: 500;
  color: var(--ink-primary);
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}

.cmd-item-sub {
  font-size: 11px;
  color: var(--ink-secondary);
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}

.cmd-item-right {
  display: flex;
  align-items: center;
  gap: 8px;
  flex-shrink: 0;
}

.cmd-item-meta {
  font-size: 11px;
  color: var(--ink-secondary);
}

.cmd-item-group {
  font-size: 11px;
  padding: 1px 6px;
  border-radius: var(--radius-sm);
  border: 1px solid var(--border-subtle);
  background-color: var(--surface-header);
  color: var(--ink-secondary);
}

.cmd-empty {
  padding: 28px 12px;
  text-align: center;
  font-size: 13px;
  color: var(--ink-secondary);
}

.cmd-footer {
  padding: 8px 14px;
  border-block-start: 1px solid var(--border-subtle);
  background-color: var(--surface-header);
  display: flex;
  align-items: center;
  gap: 14px;
  font-size: 11px;
  color: var(--ink-secondary);
}
</style>
