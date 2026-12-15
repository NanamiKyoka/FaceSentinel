<script setup lang="ts">
import { onMounted, onUnmounted } from 'vue'
import AppIcon from './AppIcon.vue'
import BaseButton from './BaseButton.vue'

const props = withDefaults(
  defineProps<{
    open: boolean
    title: string
    subtitle?: string
    width?: string
  }>(),
  {
    subtitle: '',
    width: '440px',
  },
)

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
    <div v-if="open" class="modal-backdrop" @click.self="emit('close')">
      <div class="modal-panel" :style="{ maxWidth: width }" role="dialog" aria-modal="true" :aria-label="title">
        <header class="modal-header">
          <div>
            <h2 class="modal-title">{{ title }}</h2>
            <p v-if="subtitle" class="modal-subtitle mono">{{ subtitle }}</p>
          </div>
          <BaseButton variant="ghost" size="sm" icon-only aria-label="关闭弹窗" @click="emit('close')">
            <AppIcon name="close" :size="16" />
          </BaseButton>
        </header>
        <div class="modal-body">
          <slot />
        </div>
        <footer v-if="$slots.footer" class="modal-footer">
          <slot name="footer" />
        </footer>
      </div>
    </div>
  </Teleport>
</template>

<style scoped>
.modal-backdrop {
  position: fixed;
  inset: 0;
  z-index: 70;
  background-color: var(--backdrop-ink);
  display: grid;
  place-items: center;
  padding: 20px;
}

.modal-panel {
  width: 100%;
  background-color: var(--surface);
  border: 1px solid var(--border-subtle);
  border-radius: var(--radius-lg);
  box-shadow: var(--shadow-overlay);
  overflow: hidden;
}

.modal-header {
  padding: 16px 20px;
  border-block-end: 1px solid var(--border-subtle);
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 12px;
}

.modal-title {
  font-size: 15px;
  font-weight: 600;
  color: var(--ink-primary);
}

.modal-subtitle {
  margin-top: 3px;
  font-size: 12px;
  color: var(--ink-secondary);
}

.modal-body {
  padding: 18px 20px;
}

.modal-footer {
  padding: 12px 20px;
  border-block-end: none;
  border-block-start: 1px solid var(--border-subtle);
  background-color: var(--surface-header);
  display: flex;
  justify-content: flex-end;
  gap: 8px;
}
</style>
