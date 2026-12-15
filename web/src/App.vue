<script setup lang="ts">
import { computed, onMounted, onUnmounted, ref } from 'vue'
import { api } from './api'
import AppIcon, { type IconName } from './components/ui/AppIcon.vue'
import BaseButton from './components/ui/BaseButton.vue'
import CommandPalette, { type CommandItem } from './components/ui/CommandPalette.vue'
import ConfirmModal from './components/ui/ConfirmModal.vue'
import StatusBadge from './components/ui/StatusBadge.vue'
import { usePreferences } from './composables/usePreferences'
import { TAB_META, useSentinelState, type TabKey } from './composables/useSentinelState'
import CurfewView from './views/CurfewView.vue'
import DevicesView from './views/DevicesView.vue'
import GroupsView from './views/GroupsView.vue'
import LoginView from './views/LoginView.vue'
import OtaView from './views/OtaView.vue'
import OverviewView from './views/OverviewView.vue'
import PersonsView from './views/PersonsView.vue'

const {
  token,
  currentUsername,
  isAdmin,
  activeTab,
  statusMessage,
  errorMessage,
  busy,
  pendingPairings,
  devices,
  persons,
  groups,
  unresolvedAlerts,
  curfewBadgeCount,
  notify,
  notifyError,
  clearNotice,
  loadAll,
  handleLogout,
} = useSentinelState()

const { theme, sidebarCollapsed, tableDensity, toggleTheme, toggleSidebar, toggleDensity } = usePreferences()

const cmdOpen = ref(false)
const inspectDeviceId = ref<string | undefined>(undefined)
const inspectPersonUuid = ref<string | undefined>(undefined)

const changePwdOpen = ref(false)
const changePwdForm = ref({ old_password: '', new_password: '', confirm_password: '' })

let refreshTimer: number | undefined

interface NavItem {
  key: TabKey
  label: string
  icon: IconName
  badge?: number
  badgeTone?: 'warn' | 'danger'
}

const navItems = computed<NavItem[]>(() => {
  const items: NavItem[] = [
    {
      key: 'overview',
      label: '总览与告警',
      icon: 'overview',
      badge: unresolvedAlerts.value.length || undefined,
      badgeTone: 'danger',
    },
    {
      key: 'curfew',
      label: '晚归与未归预警',
      icon: 'curfew',
      badge: curfewBadgeCount.value || undefined,
      badgeTone: 'warn',
    },
    {
      key: 'devices',
      label: isAdmin.value ? '楼栋与设备' : '门禁远程控制',
      icon: 'devices',
      badge: isAdmin.value && pendingPairings.value.length ? pendingPairings.value.length : undefined,
      badgeTone: 'warn',
    },
  ]

  if (isAdmin.value) {
    items.push(
      { key: 'persons', label: '人员统一建档', icon: 'persons', badge: persons.value.length },
      { key: 'groups', label: '权限与时段组', icon: 'groups', badge: groups.value.length },
      { key: 'ota', label: 'OTA 升级中心', icon: 'ota' },
    )
  }

  return items
})

const currentMeta = computed(() => TAB_META[activeTab.value])

const commandItems = computed<CommandItem[]>(() => {
  const list: CommandItem[] = []

  for (const item of navItems.value) {
    list.push({
      id: `nav-${item.key}`,
      group: '导航',
      title: item.label,
      subtitle: TAB_META[item.key].subtitle,
      icon: item.icon,
      action: () => {
        activeTab.value = item.key
      },
    })
  }

  for (const d of devices.value) {
    list.push({
      id: `dev-${d.device_id}`,
      group: '设备',
      title: `${d.device_code} · ${d.name || d.building_name}`,
      subtitle: `${d.building_name} · ${d.last_ip || '无 IP'}`,
      meta: d.status,
      icon: 'devices',
      action: () => {
        activeTab.value = 'devices'
        inspectDeviceId.value = d.device_id
      },
    })
  }

  if (isAdmin.value) {
    for (const p of persons.value.slice(0, 60)) {
      list.push({
        id: `person-${p.person_uuid}`,
        group: '人员',
        title: `${p.name} (${p.person_no})`,
        subtitle: `${p.department || p.person_type} · ${p.room_no || '-'}`,
        meta: p.status,
        icon: 'persons',
        action: () => {
          activeTab.value = 'persons'
          inspectPersonUuid.value = p.person_uuid
        },
      })
    }
  }

  list.push(
    {
      id: 'act-theme',
      group: '系统',
      title: theme.value === 'dark' ? '切换为温润纸感浅色主题' : '切换为暖石墨深色主题',
      icon: theme.value === 'dark' ? 'sun' : 'moon',
      action: toggleTheme,
    },
    {
      id: 'act-density',
      group: '系统',
      title: tableDensity.value === 'compact' ? '切换表格为标准行高 (44px)' : '切换表格为紧凑行高 (36px)',
      icon: 'density',
      action: toggleDensity,
    },
    {
      id: 'act-sidebar',
      group: '系统',
      title: sidebarCollapsed.value ? '展开左侧导航栏' : '折叠左侧导航栏',
      icon: 'sidebar',
      action: toggleSidebar,
    },
    {
      id: 'act-refresh',
      group: '系统',
      title: '立即刷新全校数据',
      icon: 'refresh',
      action: () => {
        loadAll()
      },
    },
    {
      id: 'act-pwd',
      group: '账户',
      title: '修改当前账户密码',
      icon: 'key',
      action: openChangePassword,
    },
  )

  return list
})

function openChangePassword() {
  changePwdForm.value = { old_password: '', new_password: '', confirm_password: '' }
  changePwdOpen.value = true
}

async function submitChangePassword() {
  if (changePwdForm.value.new_password.length < 8) {
    notifyError(new Error('新密码长度至少 8 位'))
    return
  }
  if (changePwdForm.value.new_password !== changePwdForm.value.confirm_password) {
    notifyError(new Error('两次输入的新密码不一致'))
    return
  }
  busy.value = true
  try {
    await api.changePassword(changePwdForm.value.old_password, changePwdForm.value.new_password)
    changePwdOpen.value = false
    notify('管理员密码已更新')
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

function onGlobalKeydown(e: KeyboardEvent) {
  if (!token.value) return
  if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === 'k') {
    e.preventDefault()
    cmdOpen.value = !cmdOpen.value
  }
}

onMounted(() => {
  window.addEventListener('keydown', onGlobalKeydown)
  if (token.value) {
    loadAll()
  }
  refreshTimer = window.setInterval(() => {
    if (token.value) loadAll()
  }, 10000)
})

onUnmounted(() => {
  window.removeEventListener('keydown', onGlobalKeydown)
  if (refreshTimer) window.clearInterval(refreshTimer)
})
</script>

<template>
  <LoginView v-if="!token" />

  <div v-else class="app-shell">
    <aside class="app-sidebar" :class="{ collapsed: sidebarCollapsed }">
      <div class="sidebar-brand">
        <div class="brand-mark">
          <span class="brand-glyph">FS</span>
          <span v-if="!sidebarCollapsed" class="brand-name">FaceSentinel</span>
        </div>
      </div>

      <nav class="sidebar-nav" aria-label="主导航">
        <div v-if="!sidebarCollapsed" class="sidebar-group-label">门禁与值班控制台</div>
        <button
          v-for="item in navItems"
          :key="item.key"
          type="button"
          class="sidebar-nav-item"
          :class="{ active: activeTab === item.key }"
          :aria-current="activeTab === item.key ? 'page' : undefined"
          :title="sidebarCollapsed ? item.label : undefined"
          @click="activeTab = item.key"
        >
          <span class="sidebar-nav-left">
            <AppIcon :name="item.icon" :size="16" class="nav-icon" />
            <span v-if="!sidebarCollapsed">{{ item.label }}</span>
          </span>
          <span
            v-if="!sidebarCollapsed && item.badge !== undefined"
            class="nav-count"
            :class="item.badgeTone"
          >
            {{ item.badge }}
          </span>
        </button>
      </nav>

      <div class="sidebar-footer">
        <button
          type="button"
          class="sidebar-nav-item"
          :title="sidebarCollapsed ? '刷新数据' : undefined"
          @click="loadAll"
        >
          <span class="sidebar-nav-left">
            <AppIcon name="refresh" :size="16" />
            <span v-if="!sidebarCollapsed">刷新数据</span>
          </span>
        </button>
        <button
          type="button"
          class="sidebar-nav-item"
          :title="sidebarCollapsed ? '修改密码' : undefined"
          @click="openChangePassword"
        >
          <span class="sidebar-nav-left">
            <AppIcon name="key" :size="16" />
            <span v-if="!sidebarCollapsed">修改密码</span>
          </span>
        </button>
        <button
          type="button"
          class="sidebar-nav-item"
          :title="sidebarCollapsed ? '退出登录' : undefined"
          @click="handleLogout"
        >
          <span class="sidebar-nav-left">
            <AppIcon name="logout" :size="16" />
            <span v-if="!sidebarCollapsed">退出登录</span>
          </span>
        </button>
      </div>
    </aside>

    <div class="app-content">
      <header class="topbar">
        <div class="topbar-left">
          <BaseButton
            variant="ghost"
            size="sm"
            icon-only
            :aria-label="sidebarCollapsed ? '展开侧边栏' : '折叠侧边栏'"
            @click="toggleSidebar"
          >
            <AppIcon name="sidebar" :size="16" />
          </BaseButton>
          <nav class="breadcrumb" aria-label="面包屑导航">
            <span>工作区</span>
            <span class="breadcrumb-sep">/</span>
            <span class="breadcrumb-current">{{ currentMeta.title }}</span>
          </nav>
        </div>

        <div class="topbar-right">
          <button type="button" class="cmd-trigger" @click="cmdOpen = true">
            <AppIcon name="search" :size="14" />
            <span>快速检索</span>
            <span class="kbd">⌘K</span>
          </button>

          <BaseButton
            variant="ghost"
            size="sm"
            icon-only
            :aria-label="theme === 'dark' ? '切换浅色模式' : '切换深色模式'"
            :title="theme === 'dark' ? '切换浅色模式' : '切换深色模式'"
            @click="toggleTheme"
          >
            <AppIcon :name="theme === 'dark' ? 'sun' : 'moon'" :size="16" />
          </BaseButton>

          <div class="user-chip">
            <span class="user-avatar-mono">{{ (currentUsername || 'U').slice(0, 1).toUpperCase() }}</span>
            <span class="mono" style="font-weight: 600">{{ currentUsername || 'user' }}</span>
            <StatusBadge :tone="isAdmin ? 'accent' : 'success'" :label="isAdmin ? '管理员' : '门卫'" />
          </div>
        </div>
      </header>

      <main class="workspace">
        <div class="page-header">
          <div>
            <h1 class="page-title">{{ currentMeta.title }}</h1>
            <p class="page-subtitle">{{ currentMeta.subtitle }}</p>
          </div>
        </div>

        <div
          v-if="statusMessage || errorMessage"
          role="status"
          aria-live="polite"
          class="inline-notice"
          :class="errorMessage ? 'danger' : 'success'"
        >
          <span>{{ errorMessage || statusMessage }}</span>
          <BaseButton variant="ghost" size="sm" icon-only aria-label="关闭提示" @click="clearNotice">
            <AppIcon name="close" :size="14" />
          </BaseButton>
        </div>

        <OverviewView v-if="activeTab === 'overview'" />
        <CurfewView v-else-if="activeTab === 'curfew'" />
        <DevicesView
          v-else-if="activeTab === 'devices'"
          :inspect-device-id="inspectDeviceId"
          @inspected="inspectDeviceId = undefined"
        />
        <PersonsView
          v-else-if="activeTab === 'persons' && isAdmin"
          :inspect-person-uuid="inspectPersonUuid"
          @inspected="inspectPersonUuid = undefined"
        />
        <GroupsView v-else-if="activeTab === 'groups' && isAdmin" />
        <OtaView v-else-if="activeTab === 'ota' && isAdmin" />
      </main>
    </div>

    <CommandPalette :open="cmdOpen" :items="commandItems" @close="cmdOpen = false" />

    <ConfirmModal :open="changePwdOpen" title="修改当前账户密码" @close="changePwdOpen = false">
      <form id="change-pwd-form" @submit.prevent="submitChangePassword" style="display: flex; flex-direction: column; gap: 12px">
        <div class="field">
          <label class="field-label" for="cp-old">当前密码</label>
          <input id="cp-old" v-model="changePwdForm.old_password" class="control" type="password" autocomplete="current-password" required />
        </div>
        <div class="field">
          <label class="field-label" for="cp-new">新密码（至少 8 位）</label>
          <input id="cp-new" v-model="changePwdForm.new_password" class="control" type="password" autocomplete="new-password" minlength="8" required />
        </div>
        <div class="field">
          <label class="field-label" for="cp-confirm">确认新密码</label>
          <input id="cp-confirm" v-model="changePwdForm.confirm_password" class="control" type="password" autocomplete="new-password" minlength="8" required />
        </div>
      </form>
      <template #footer>
        <BaseButton variant="secondary" @click="changePwdOpen = false">取消</BaseButton>
        <BaseButton type="submit" form="change-pwd-form" variant="primary" :disabled="busy">确认修改</BaseButton>
      </template>
    </ConfirmModal>
  </div>
</template>
