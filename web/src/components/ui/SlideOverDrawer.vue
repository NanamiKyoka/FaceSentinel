<script setup lang="ts">
import { onMounted, onUnmounted } from 'vue'
import AppIcon from './AppIcon.vue'
import BaseButton from './BaseButton.vue'

const props = defineProps<{
  open: boolean
  title: string
  subtitle?: string
}>()

const emit = defineEmits<{
  (e: 'close'): void
}>()

function onKeydown(e: KeyboardEvent) {
  if (props.open && e.key === 'Escape') {
    emit('close')
  }
}

onMounted(() => window.addEventListener('keydown', onKeydown))
onUnmounted(() => window.removeEventListener('keydown', onKeydown))
</script>

<template>
  <Teleport to="body">
    <Transition name="drawer-fade">
      <div v-if="open" class="drawer-backdrop" @click.self="emit('close')">
        <aside class="drawer-panel" role="dialog" aria-modal="true" :aria-label="title">
          <header class="drawer-header">
            <div class="drawer-title-wrap">
              <h2 class="drawer-title">{{ title }}</h2>
              <p v-if="subtitle" class="drawer-subtitle mono">{{ subtitle }}</p>
            </div>
            <BaseButton variant="ghost" size="sm" icon-only aria-label="关闭抽屉" @click="emit('close')">
              <AppIcon name="close" :size="16" />
            </BaseButton>
          </header>
          <div class="drawer-body">
            <slot />
          </div>
          <footer v-if="$slots.footer" class="drawer-footer">
            <slot name="footer" />
          </footer>
        </aside>
      </div>
    </Transition>
  </Teleport>
</template>

<style scoped>
.drawer-backdrop {
  position: fixed;
  inset: 0;
  z-index: 60;
  background-color: var(--backdrop-ink);
  display: flex;
  justify-content: flex-end;
}

.drawer-panel {
  width: var(--drawer-width);
  max-width: 100vw;
  height: 100dvh;
  background-color: var(--surface);
  border-inline-start: 1px solid var(--border-subtle);
  box-shadow: var(--shadow-overlay);
  display: flex;
  flex-direction: column;
}

.drawer-header {
  padding: 16px 20px;
  border-block-end: 1px solid var(--border-subtle);
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 12px;
  flex-shrink: 0;
}

.drawer-title-wrap {
  min-width: 0;
}

.drawer-title {
  font-size: 16px;
  font-weight: 600;
  color: var(--ink-primary);
}

.drawer-subtitle {
  margin-top: 4px;
  font-size: 12px;
  color: var(--ink-secondary);
}

.drawer-body {
  flex: 1;
  overflow-y: auto;
  padding: 20px;
  display: flex;
  flex-direction: column;
  gap: 18px;
}

.drawer-footer {
  padding: 12px 20px;
  border-block-start: 1px solid var(--border-subtle);
  background-color: var(--surface-header);
  display: flex;
  align-items: center;
  justify-content: flex-end;
  gap: 8px;
  flex-shrink: 0;
}

.drawer-fade-enter-active,
.drawer-fade-leave-active {
  transition: opacity var(--motion-standard);
}

.drawer-fade-enter-active .drawer-panel,
.drawer-fade-leave-active .drawer-panel {
  transition: transform var(--motion-standard);
}

.drawer-fade-enter-from,
.drawer-fade-leave-to {
  opacity: 0;
}

.drawer-fade-enter-from .drawer-panel,
.drawer-fade-leave-to .drawer-panel {
  transform: translateX(24px);
}
</style>
