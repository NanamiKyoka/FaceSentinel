<script setup lang="ts">
import { ref } from 'vue'
import AppIcon from '../components/ui/AppIcon.vue'
import BaseButton from '../components/ui/BaseButton.vue'
import { useSentinelState } from '../composables/useSentinelState'

const { busy, errorMessage, handleLogin } = useSentinelState()

const username = ref('')
const password = ref('')
const showPassword = ref(false)

async function onSubmit() {
  try {
    await handleLogin(username.value, password.value)
    password.value = ''
  } catch {
    // Error handled in state
  }
}
</script>

<template>
  <div class="login-shell">
    <main class="login-panel">
      <div class="login-header">
        <div class="brand-mark">
          <span class="brand-glyph">FS</span>
          <span class="section-label">FACESENTINEL CLOUD HUB</span>
        </div>
        <h1 class="login-title">校园宿舍人脸门禁管理中心</h1>
        <p class="login-hint">admin / facesentinel123 · guard / guard123</p>
      </div>

      <form @submit.prevent="onSubmit" method="post" style="display: flex; flex-direction: column; gap: 14px">
        <div class="field">
          <label class="field-label" for="login-username">账号</label>
          <input
            id="login-username"
            v-model="username"
            class="control"
            name="username"
            type="text"
            autocomplete="username"
            autocorrect="off"
            autocapitalize="none"
            spellcheck="false"
            enterkeyhint="next"
            required
          />
        </div>

        <div class="field">
          <label class="field-label" for="login-password">密码</label>
          <div style="display: flex; gap: 6px">
            <input
              id="login-password"
              v-model="password"
              class="control"
              name="password"
              :type="showPassword ? 'text' : 'password'"
              autocomplete="current-password"
              enterkeyhint="done"
              required
            />
            <BaseButton
              variant="secondary"
              icon-only
              :aria-pressed="showPassword"
              :aria-label="showPassword ? '隐藏密码' : '显示密码'"
              @click="showPassword = !showPassword"
            >
              <AppIcon :name="showPassword ? 'eye-off' : 'eye'" :size="15" />
            </BaseButton>
          </div>
        </div>

        <div v-if="errorMessage" role="alert" class="inline-notice danger">
          <span>{{ errorMessage }}</span>
        </div>

        <BaseButton type="submit" variant="primary" :disabled="busy" style="width: 100%">
          {{ busy ? '登录中...' : '登录管理中心' }}
        </BaseButton>
      </form>
    </main>
  </div>
</template>
