import { beforeEach, describe, expect, it, vi } from 'vitest'
import { api, getToken, setToken } from './api'

const store = new Map<string, string>()

Object.defineProperty(globalThis, 'localStorage', {
  value: {
    getItem: (k: string) => store.get(k) ?? null,
    setItem: (k: string, v: string) => {
      store.set(k, v)
    },
    removeItem: (k: string) => {
      store.delete(k)
    },
  },
  configurable: true,
})

describe('FaceSentinel Web API helper', () => {
  beforeEach(() => {
    store.clear()
    vi.restoreAllMocks()
  })

  it('persists and clears admin token', () => {
    expect(getToken()).toBe('')
    setToken('jwt-abc')
    expect(getToken()).toBe('jwt-abc')
    expect(api.personPhotoUrl('p-1')).toBe('/api/v1/admin/persons/p-1/photo?token=jwt-abc')
    expect(api.snapshotUrl('snapshots/a.jpg')).toBe('/api/v1/admin/snapshots/snapshots/a.jpg?token=jwt-abc')
    setToken('')
    expect(getToken()).toBe('')
  })

  it('attaches bearer token and builds query parameters', async () => {
    setToken('tok-123')
    const fetchMock = vi.fn().mockResolvedValue({
      ok: true,
      status: 200,
      text: async () => JSON.stringify([]),
    })
    vi.stubGlobal('fetch', fetchMock)

    await api.persons({ keyword: '张三', status: 'ACTIVE', limit: 50 })
    const [url, init] = fetchMock.mock.calls[0]
    expect(url).toContain('/api/v1/admin/persons?')
    expect(url).toContain('limit=50')
    expect(url).toContain('status=ACTIVE')
    expect(url).toContain('keyword=')
    expect((init.headers as Headers).get('Authorization')).toBe('Bearer tok-123')
  })

  it('clears token on 401 response for protected endpoints', async () => {
    setToken('expired-tok')
    vi.stubGlobal(
      'fetch',
      vi.fn().mockResolvedValue({
        ok: false,
        status: 401,
        text: async () => JSON.stringify({ detail: 'invalid token' }),
      }),
    )

    await expect(api.overview()).rejects.toThrow('invalid token')
    expect(getToken()).toBe('')
  })
})
