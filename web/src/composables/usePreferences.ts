import { ref, watch } from 'vue'

export type ThemeMode = 'light' | 'dark'
export type TableDensity = 'standard' | 'compact'

const THEME_KEY = 'fs_theme'
const SIDEBAR_KEY = 'fs_sidebar_collapsed'
const DENSITY_KEY = 'fs_table_density'

function readInitialTheme(): ThemeMode {
  if (typeof document !== 'undefined') {
    const attr = document.documentElement.dataset.theme
    if (attr === 'dark' || attr === 'light') return attr
  }
  if (typeof localStorage !== 'undefined') {
    const saved = localStorage.getItem(THEME_KEY)
    if (saved === 'dark' || saved === 'light') return saved
  }
  if (typeof window !== 'undefined' && window.matchMedia?.('(prefers-color-scheme: dark)').matches) {
    return 'dark'
  }
  return 'light'
}

function readBoolean(key: string, fallback = false): boolean {
  if (typeof localStorage === 'undefined') return fallback
  return localStorage.getItem(key) === 'true'
}

function readDensity(): TableDensity {
  if (typeof localStorage === 'undefined') return 'standard'
  return localStorage.getItem(DENSITY_KEY) === 'compact' ? 'compact' : 'standard'
}

const theme = ref<ThemeMode>(readInitialTheme())
const sidebarCollapsed = ref<boolean>(readBoolean(SIDEBAR_KEY, false))
const tableDensity = ref<TableDensity>(readDensity())

function applyTheme(mode: ThemeMode) {
  if (typeof document === 'undefined') return
  document.documentElement.dataset.theme = mode
  document.documentElement.style.colorScheme = mode
  const meta = document.querySelector('meta[name="theme-color"]')
  if (meta) {
    meta.setAttribute('content', mode === 'dark' ? '#141412' : '#F6F4EF')
  }
}

watch(
  theme,
  (val) => {
    applyTheme(val)
    if (typeof localStorage !== 'undefined') {
      localStorage.setItem(THEME_KEY, val)
    }
  },
  { immediate: true },
)

watch(sidebarCollapsed, (val) => {
  if (typeof localStorage !== 'undefined') {
    localStorage.setItem(SIDEBAR_KEY, String(val))
  }
})

watch(tableDensity, (val) => {
  if (typeof localStorage !== 'undefined') {
    localStorage.setItem(DENSITY_KEY, val)
  }
})

export function usePreferences() {
  function toggleTheme() {
    theme.value = theme.value === 'dark' ? 'light' : 'dark'
  }

  function toggleSidebar() {
    sidebarCollapsed.value = !sidebarCollapsed.value
  }

  function toggleDensity() {
    tableDensity.value = tableDensity.value === 'compact' ? 'standard' : 'compact'
  }

  return {
    theme,
    sidebarCollapsed,
    tableDensity,
    toggleTheme,
    toggleSidebar,
    toggleDensity,
  }
}
