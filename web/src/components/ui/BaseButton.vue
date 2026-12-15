<script setup lang="ts">
withDefaults(
  defineProps<{
    variant?: 'primary' | 'secondary' | 'ghost' | 'danger'
    size?: 'md' | 'sm'
    type?: 'button' | 'submit' | 'reset'
    disabled?: boolean
    iconOnly?: boolean
  }>(),
  {
    variant: 'secondary',
    size: 'md',
    type: 'button',
    disabled: false,
    iconOnly: false,
  },
)
</script>

<template>
  <button
    :type="type"
    :disabled="disabled"
    class="fs-btn"
    :class="[`fs-btn-${variant}`, `fs-btn-${size}`, { 'fs-btn-icon': iconOnly }]"
  >
    <slot />
  </button>
</template>

<style scoped>
.fs-btn {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  border-radius: var(--radius-md);
  font-weight: 500;
  white-space: nowrap;
  cursor: pointer;
  border: 1px solid transparent;
  transition:
    background-color var(--motion-fast),
    border-color var(--motion-fast),
    color var(--motion-fast);
}

.fs-btn-md {
  height: 34px;
  padding: 0 12px;
  font-size: 13px;
}

.fs-btn-sm {
  height: 28px;
  padding: 0 10px;
  font-size: 12px;
}

.fs-btn-icon.fs-btn-md {
  width: 34px;
  padding: 0;
}

.fs-btn-icon.fs-btn-sm {
  width: 28px;
  padding: 0;
}

.fs-btn-primary {
  background-color: var(--accent-primary);
  border-color: var(--accent-primary);
  color: var(--accent-fg);
  font-weight: 600;
}

.fs-btn-primary:hover:not(:disabled) {
  background-color: var(--accent-hover);
  border-color: var(--accent-hover);
}

.fs-btn-secondary {
  background-color: var(--surface);
  border-color: var(--border-strong);
  color: var(--ink-primary);
}

.fs-btn-secondary:hover:not(:disabled) {
  background-color: var(--surface-subtle);
}

.fs-btn-ghost {
  background-color: transparent;
  border-color: transparent;
  color: var(--ink-secondary);
}

.fs-btn-ghost:hover:not(:disabled) {
  background-color: var(--surface-subtle);
  color: var(--ink-primary);
}

.fs-btn-danger {
  background-color: var(--surface);
  border-color: var(--status-danger-border);
  color: var(--status-danger);
}

.fs-btn-danger:hover:not(:disabled) {
  background-color: var(--status-danger-bg);
}

.fs-btn:disabled {
  opacity: 0.48;
  cursor: not-allowed;
}
</style>
