<script setup lang="ts">
import { ref, watch } from 'vue'
import { api } from '../api'
import AppIcon from '../components/ui/AppIcon.vue'
import BaseButton from '../components/ui/BaseButton.vue'
import ConfirmModal from '../components/ui/ConfirmModal.vue'
import DataTableShell from '../components/ui/DataTableShell.vue'
import SlideOverDrawer from '../components/ui/SlideOverDrawer.vue'
import StatusBadge from '../components/ui/StatusBadge.vue'
import {
  fmtTime,
  useSentinelState,
  type EmbeddingItem,
  type PersonItem,
} from '../composables/useSentinelState'

const props = defineProps<{
  inspectPersonUuid?: string
}>()

const emit = defineEmits<{
  (e: 'inspected'): void
}>()

const {
  busy,
  initialLoading,
  buildings,
  groups,
  persons,
  personFilter,
  enrollForm,
  batchDefaultBuildingId,
  batchDefaultGroupId,
  batchImportResult,
  notify,
  notifyError,
  loadAll,
} = useSentinelState()

type SubTab = 'directory' | 'enroll'
const subTab = ref<SubTab>('directory')

const enrollPhoto = ref<File | null>(null)
const enrollPreviewUrl = ref('')
const batchZipFile = ref<File | null>(null)

const drawerPerson = ref<PersonItem | null>(null)
const drawerTab = ref<'profile' | 'embeddings'>('profile')
const editPersonForm = ref({
  person_uuid: '',
  person_no: '',
  name: '',
  gender: 'M',
  phone_masked: '',
  department: '',
  person_type: 'STUDENT',
  home_building_id: '',
  room_no: '',
  status: 'ACTIVE',
})

const activeEmbeddings = ref<EmbeddingItem[]>([])
const newEmbeddingPhoto = ref<File | null>(null)
const pendingDeletePerson = ref<PersonItem | null>(null)

function personStatusTone(status: string) {
  if (status === 'ACTIVE') return 'success' as const
  if (status === 'SUSPENDED') return 'warning' as const
  return 'danger' as const
}

async function openPersonDrawer(p: PersonItem, tab: 'profile' | 'embeddings' = 'profile') {
  drawerPerson.value = p
  drawerTab.value = tab
  editPersonForm.value = {
    person_uuid: p.person_uuid,
    person_no: p.person_no,
    name: p.name,
    gender: p.gender,
    phone_masked: p.phone_masked || '',
    department: p.department || '',
    person_type: p.person_type,
    home_building_id: p.home_building_id || '',
    room_no: p.room_no || '',
    status: p.status || 'ACTIVE',
  }
  newEmbeddingPhoto.value = null
  try {
    activeEmbeddings.value = await api.personEmbeddings(p.person_uuid)
  } catch (err) {
    notifyError(err)
  }
}

watch(
  () => props.inspectPersonUuid,
  (uuid) => {
    if (!uuid) return
    subTab.value = 'directory'
    const found = persons.value.find((p) => p.person_uuid === uuid)
    if (found) {
      openPersonDrawer(found, 'profile')
      emit('inspected')
    }
  },
  { immediate: true },
)

async function applyPersonFilter() {
  busy.value = true
  try {
    persons.value = await api.persons(personFilter.value)
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

function resetPersonFilter() {
  personFilter.value = { keyword: '', building_id: '', status: '' }
  applyPersonFilter()
}

function onPhotoSelected(ev: Event) {
  const input = ev.target as HTMLInputElement
  const file = input.files?.[0] ?? null
  enrollPhoto.value = file
  if (enrollPreviewUrl.value) URL.revokeObjectURL(enrollPreviewUrl.value)
  enrollPreviewUrl.value = file ? URL.createObjectURL(file) : ''
}

async function submitEnrollPerson() {
  if (!enrollPhoto.value) {
    notifyError(new Error('请先选择人脸照片'))
    return
  }
  busy.value = true
  try {
    const fd = new FormData()
    fd.append('person_no', enrollForm.value.person_no.trim())
    fd.append('name', enrollForm.value.name.trim())
    fd.append('gender', enrollForm.value.gender)
    fd.append('phone_masked', enrollForm.value.phone_masked.trim())
    fd.append('department', enrollForm.value.department.trim())
    fd.append('person_type', enrollForm.value.person_type)
    if (enrollForm.value.home_building_id) fd.append('home_building_id', enrollForm.value.home_building_id)
    if (enrollForm.value.room_no.trim()) fd.append('room_no', enrollForm.value.room_no.trim())
    if (enrollForm.value.group_id) fd.append('group_id', enrollForm.value.group_id)
    fd.append('photo', enrollPhoto.value)

    await api.enrollPerson(fd)
    enrollForm.value.person_no = ''
    enrollForm.value.name = ''
    enrollForm.value.room_no = ''
    enrollPhoto.value = null
    if (enrollPreviewUrl.value) {
      URL.revokeObjectURL(enrollPreviewUrl.value)
      enrollPreviewUrl.value = ''
    }
    notify('建档成功：已完成人脸质量检测、SFace 特征提取并推送给对应门禁')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

function onBatchZipSelected(ev: Event) {
  const input = ev.target as HTMLInputElement
  batchZipFile.value = input.files?.[0] ?? null
}

function downloadCsvTemplate() {
  const csv =
    '\uFEFFperson_no,name,gender,person_type,department,building_code,room_no,phone_masked,photo,group_name\n20260002,李明,M,STUDENT,计算机学院,E3,305,138****0002,20260002.jpg,东3栋学生组\n'
  const blob = new Blob([csv], { type: 'text/csv;charset=utf-8;' })
  const url = URL.createObjectURL(blob)
  const a = document.createElement('a')
  a.href = url
  a.download = 'persons_template.csv'
  a.click()
  URL.revokeObjectURL(url)
}

async function submitBatchImport() {
  if (!batchZipFile.value) {
    notifyError(new Error('请先选择包含 CSV 与照片的 ZIP 压缩包'))
    return
  }
  busy.value = true
  try {
    const fd = new FormData()
    fd.append('file', batchZipFile.value)
    if (batchDefaultBuildingId.value) fd.append('default_building_id', batchDefaultBuildingId.value)
    if (batchDefaultGroupId.value) fd.append('default_group_id', batchDefaultGroupId.value)
    const res = await api.batchImportPersons(fd)
    batchImportResult.value = res
    notify(`批量建档完成：总计 ${res.total} 条，成功 ${res.succeeded}，失败 ${res.failed}`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function submitEditPerson() {
  busy.value = true
  try {
    await api.updatePerson(editPersonForm.value.person_uuid, {
      name: editPersonForm.value.name,
      gender: editPersonForm.value.gender,
      phone_masked: editPersonForm.value.phone_masked,
      department: editPersonForm.value.department,
      person_type: editPersonForm.value.person_type,
      home_building_id: editPersonForm.value.home_building_id,
      room_no: editPersonForm.value.room_no,
      status: editPersonForm.value.status,
    })
    notify(`人员 ${editPersonForm.value.name} 资料与状态已更新并触发同步`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

function onExtraEmbeddingSelected(ev: Event) {
  const input = ev.target as HTMLInputElement
  newEmbeddingPhoto.value = input.files?.[0] ?? null
}

async function submitAddEmbedding() {
  if (!drawerPerson.value || !newEmbeddingPhoto.value) return
  busy.value = true
  try {
    const fd = new FormData()
    fd.append('photo', newEmbeddingPhoto.value)
    await api.addPersonEmbedding(drawerPerson.value.person_uuid, fd)
    newEmbeddingPhoto.value = null
    activeEmbeddings.value = await api.personEmbeddings(drawerPerson.value.person_uuid)
    notify(`已为 ${drawerPerson.value.name} 追加人脸特征并通知门禁同步`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function removeEmbedding(embUuid: string) {
  if (!drawerPerson.value) return
  busy.value = true
  try {
    await api.deletePersonEmbedding(drawerPerson.value.person_uuid, embUuid)
    activeEmbeddings.value = await api.personEmbeddings(drawerPerson.value.person_uuid)
    notify('已移除该特征并下发增量同步')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function confirmDeletePerson() {
  const target = pendingDeletePerson.value
  if (!target) return
  pendingDeletePerson.value = null
  busy.value = true
  try {
    await api.deletePerson(target.person_uuid)
    if (drawerPerson.value?.person_uuid === target.person_uuid) {
      drawerPerson.value = null
    }
    notify(`已注销 ${target.name} 并向边缘门禁下发删除墓碑`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}
</script>

<template>
  <div class="view-stack">
    <div style="display: flex; align-items: center; justify-content: space-between; flex-wrap: wrap; gap: 12px">
      <div class="subtabs" role="tablist" aria-label="人员管理子视图">
        <button
          type="button"
          role="tab"
          :aria-selected="subTab === 'directory'"
          class="subtab"
          :class="{ active: subTab === 'directory' }"
          @click="subTab = 'directory'"
        >
          全校人员底库 ({{ persons.length }})
        </button>
        <button
          type="button"
          role="tab"
          :aria-selected="subTab === 'enroll'"
          class="subtab"
          :class="{ active: subTab === 'enroll' }"
          @click="subTab = 'enroll'"
        >
          单人建档与 ZIP 批量导入
        </button>
      </div>
    </div>

    <template v-if="subTab === 'directory'">
      <DataTableShell
        title="全校人员底库"
        :subtitle="`当前显示 ${persons.length} 人 · 点击行可编辑资料或管理多角度人脸特征`"
        :loading="initialLoading && persons.length === 0"
        :empty="persons.length === 0"
        empty-text="暂无符合条件的人员记录"
        empty-action-text="前往人员建档"
        :col-count="6"
        @empty-action="subTab = 'enroll'"
      >
        <template #toolbar-left>
          <form @submit.prevent="applyPersonFilter" style="display: flex; flex-wrap: wrap; gap: 6px; align-items: center">
            <input
              v-model="personFilter.keyword"
              class="control"
              style="width: 200px"
              type="search"
              placeholder="学号 / 姓名 / 宿舍号"
              aria-label="人员搜索"
            />
            <select v-model="personFilter.building_id" class="control" style="width: 150px" aria-label="按楼栋筛选人员">
              <option value="">全部楼栋</option>
              <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }}</option>
            </select>
            <select v-model="personFilter.status" class="control" style="width: 150px" aria-label="按状态筛选人员">
              <option value="">全部状态</option>
              <option value="ACTIVE">在读/正常 (ACTIVE)</option>
              <option value="SUSPENDED">停用 (SUSPENDED)</option>
              <option value="GRADUATED">离校 (GRADUATED)</option>
            </select>
            <BaseButton type="submit" variant="secondary" :disabled="busy">查询</BaseButton>
            <BaseButton type="button" variant="ghost" @click="resetPersonFilter">重置</BaseButton>
          </form>
        </template>

        <template #toolbar-right>
          <BaseButton variant="primary" size="sm" @click="subTab = 'enroll'">
            <AppIcon name="plus" :size="14" />
            <span>新增建档</span>
          </BaseButton>
        </template>

        <template #head>
          <tr>
            <th>人员</th>
            <th>学 / 工号</th>
            <th>性别 / 身份 / 宿舍</th>
            <th>授权状态</th>
            <th class="num">特征数</th>
            <th class="num">操作</th>
          </tr>
        </template>

        <template #body>
          <tr v-for="p in persons" :key="p.person_uuid" class="clickable" @click="openPersonDrawer(p, 'profile')">
            <td>
              <div style="display: flex; align-items: center; gap: 10px">
                <img :src="api.personPhotoUrl(p.person_uuid)" class="avatar-sm" alt="" />
                <span style="font-weight: 500">{{ p.name }}</span>
              </div>
            </td>
            <td class="mono" style="font-weight: 600">{{ p.person_no }}</td>
            <td>
              <span>{{ p.gender }} · {{ p.person_type }}</span>
              <span v-if="p.room_no" class="mono" style="color: var(--ink-secondary); margin-left: 6px">{{ p.room_no }}</span>
            </td>
            <td>
              <StatusBadge :tone="personStatusTone(p.status)" :label="p.status" mono />
            </td>
            <td class="num">{{ p.embedding_count }}</td>
            <td class="num" @click.stop>
              <div class="row-actions">
                <BaseButton variant="ghost" size="sm" @click="openPersonDrawer(p, 'profile')">
                  <AppIcon name="edit" :size="14" />
                  <span>资料</span>
                </BaseButton>
                <BaseButton variant="ghost" size="sm" @click="openPersonDrawer(p, 'embeddings')">
                  <AppIcon name="photo" :size="14" />
                  <span>特征</span>
                </BaseButton>
                <BaseButton variant="danger" size="sm" @click="pendingDeletePerson = p">注销</BaseButton>
              </div>
            </td>
          </tr>
        </template>
      </DataTableShell>
    </template>

    <template v-else>
      <div class="split-2">
        <form class="panel" @submit.prevent="submitEnrollPerson">
          <div class="panel-head">
            <div>
              <h2 class="panel-title">统一人员建档与特征提取</h2>
              <p class="panel-desc">由中心 YuNet + SFace 质检并提取 512B 特征向量</p>
            </div>
          </div>

          <div class="form-grid">
            <div class="field">
              <label class="field-label" for="p-no">学号 / 工号</label>
              <input id="p-no" v-model="enrollForm.person_no" class="control mono" type="text" required />
            </div>
            <div class="field">
              <label class="field-label" for="p-name">姓名</label>
              <input id="p-name" v-model="enrollForm.name" class="control" type="text" autocomplete="name" required />
            </div>
            <div class="field">
              <label class="field-label" for="p-gender">性别（楼栋隔离校验）</label>
              <select id="p-gender" v-model="enrollForm.gender" class="control">
                <option value="M">男 (M)</option>
                <option value="F">女 (F)</option>
                <option value="U">未指定 (U)</option>
              </select>
            </div>
            <div class="field">
              <label class="field-label" for="p-type">人员身份</label>
              <select id="p-type" v-model="enrollForm.person_type" class="control">
                <option value="STUDENT">在校学生</option>
                <option value="DORM_STAFF">宿管阿姨/辅导员</option>
                <option value="MAINTENANCE">维修/保洁</option>
                <option value="VISITOR">临时访客</option>
              </select>
            </div>
            <div class="field">
              <label class="field-label" for="p-dept">学院 / 部门</label>
              <input id="p-dept" v-model="enrollForm.department" class="control" type="text" />
            </div>
            <div class="field">
              <label class="field-label" for="p-room">宿舍号</label>
              <input id="p-room" v-model="enrollForm.room_no" class="control mono" type="text" />
            </div>
            <div class="field">
              <label class="field-label" for="p-bldg">归属楼栋</label>
              <select id="p-bldg" v-model="enrollForm.home_building_id" class="control">
                <option value="">不限</option>
                <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }} ({{ b.gender_policy }})</option>
              </select>
            </div>
            <div class="field">
              <label class="field-label" for="p-group">同时加入权限组</label>
              <select id="p-group" v-model="enrollForm.group_id" class="control">
                <option value="">暂不加入</option>
                <option v-for="g in groups" :key="g.group_id" :value="g.group_id">{{ g.name }}</option>
              </select>
            </div>
            <div class="field form-grid-full">
              <label class="field-label" for="p-photo">正脸证件照</label>
              <input id="p-photo" class="control-file" type="file" accept="image/*" required @change="onPhotoSelected" />
              <img
                v-if="enrollPreviewUrl"
                :src="enrollPreviewUrl"
                alt="待录入人像预览"
                style="max-height: 120px; border-radius: var(--radius-md); border: 1px solid var(--border-subtle); margin-top: 6px; object-fit: contain"
              />
            </div>
            <div class="form-grid-full">
              <BaseButton type="submit" variant="primary" :disabled="busy">提取特征并下发门禁</BaseButton>
            </div>
          </div>
        </form>

        <form class="panel" @submit.prevent="submitBatchImport">
          <div class="panel-head">
            <div>
              <h2 class="panel-title">ZIP 照片 + CSV 批量建档导入</h2>
              <p class="panel-desc">打包 <code>persons.csv</code> 与人像照片为 <code>.zip</code> 上传</p>
            </div>
            <BaseButton variant="secondary" size="sm" @click="downloadCsvTemplate">
              <AppIcon name="download" :size="14" />
              <span>下载模板</span>
            </BaseButton>
          </div>

          <div style="display: flex; flex-direction: column; gap: 12px">
            <div class="field">
              <label class="field-label" for="b-default-bldg">默认归属楼栋（CSV 未填时生效）</label>
              <select id="b-default-bldg" v-model="batchDefaultBuildingId" class="control">
                <option value="">按 CSV 内 building_code 匹配</option>
                <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }} ({{ b.code }} · {{ b.gender_policy }})</option>
              </select>
            </div>
            <div class="field">
              <label class="field-label" for="b-default-group">默认加入权限组（CSV 未填时生效）</label>
              <select id="b-default-group" v-model="batchDefaultGroupId" class="control">
                <option value="">暂不默认入组</option>
                <option v-for="g in groups" :key="g.group_id" :value="g.group_id">{{ g.name }}</option>
              </select>
            </div>
            <div class="field">
              <label class="field-label" for="b-zip">选择 ZIP 压缩包</label>
              <input id="b-zip" class="control-file" type="file" accept=".zip" required @change="onBatchZipSelected" />
            </div>
            <div>
              <BaseButton type="submit" variant="secondary" :disabled="busy">上传 ZIP 并批量提取建档</BaseButton>
            </div>
          </div>

          <div v-if="batchImportResult" style="margin-top: 16px">
            <div class="mono" style="font-size: 12px; margin-bottom: 8px; color: var(--ink-secondary)">
              总计 {{ batchImportResult.total }} ·
              <span style="color: var(--status-success)">成功 {{ batchImportResult.succeeded }}</span> ·
              <span style="color: var(--status-danger)">失败 {{ batchImportResult.failed }}</span>
            </div>
            <DataTableShell :col-count="5" :show-density-toggle="false" max-height="220px">
              <template #head>
                <tr>
                  <th class="num">行</th>
                  <th>学/工号</th>
                  <th>姓名</th>
                  <th>状态</th>
                  <th>说明</th>
                </tr>
              </template>
              <template #body>
                <tr v-for="r in batchImportResult.results" :key="`${r.row}-${r.person_no}`">
                  <td class="num">{{ r.row }}</td>
                  <td class="mono">{{ r.person_no || '-' }}</td>
                  <td>{{ r.name || '-' }}</td>
                  <td>
                    <StatusBadge :tone="r.status === 'ok' ? 'success' : 'danger'" :label="r.status === 'ok' ? '成功' : '失败'" />
                  </td>
                  <td>{{ r.error || '-' }}</td>
                </tr>
              </template>
            </DataTableShell>
          </div>
        </form>
      </div>
    </template>

    <!-- Slide-Over Drawer: Edit Person & Manage Embeddings -->
    <SlideOverDrawer
      :open="!!drawerPerson"
      :title="drawerPerson ? `人员档案 · ${drawerPerson.name}` : ''"
      :subtitle="drawerPerson ? `学/工号 ${drawerPerson.person_no}` : ''"
      @close="drawerPerson = null"
    >
      <template v-if="drawerPerson">
        <div class="subtabs" role="tablist">
          <button
            type="button"
            class="subtab"
            :class="{ active: drawerTab === 'profile' }"
            @click="drawerTab = 'profile'"
          >
            资料与授权状态
          </button>
          <button
            type="button"
            class="subtab"
            :class="{ active: drawerTab === 'embeddings' }"
            @click="drawerTab = 'embeddings'"
          >
            多角度特征 ({{ activeEmbeddings.length }})
          </button>
        </div>

        <form v-if="drawerTab === 'profile'" id="edit-person-form" @submit.prevent="submitEditPerson" class="form-grid">
          <div class="field form-grid-full">
            <label class="field-label" for="ep-name">姓名</label>
            <input id="ep-name" v-model="editPersonForm.name" class="control" type="text" required />
          </div>
          <div class="field">
            <label class="field-label" for="ep-gender">性别</label>
            <select id="ep-gender" v-model="editPersonForm.gender" class="control">
              <option value="M">男 (M)</option>
              <option value="F">女 (F)</option>
              <option value="U">未指定 (U)</option>
            </select>
          </div>
          <div class="field">
            <label class="field-label" for="ep-type">身份</label>
            <select id="ep-type" v-model="editPersonForm.person_type" class="control">
              <option value="STUDENT">在校学生</option>
              <option value="DORM_STAFF">宿管/辅导员</option>
              <option value="MAINTENANCE">维修/保洁</option>
              <option value="VISITOR">临时访客</option>
            </select>
          </div>
          <div class="field">
            <label class="field-label" for="ep-dept">学院 / 部门</label>
            <input id="ep-dept" v-model="editPersonForm.department" class="control" type="text" />
          </div>
          <div class="field">
            <label class="field-label" for="ep-room">宿舍号</label>
            <input id="ep-room" v-model="editPersonForm.room_no" class="control mono" type="text" />
          </div>
          <div class="field form-grid-full">
            <label class="field-label" for="ep-bldg">归属楼栋</label>
            <select id="ep-bldg" v-model="editPersonForm.home_building_id" class="control">
              <option value="">不限</option>
              <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }} ({{ b.gender_policy }})</option>
            </select>
          </div>
          <div class="field form-grid-full">
            <label class="field-label" for="ep-status">授权状态（非 ACTIVE 将自动从门禁移除）</label>
            <select id="ep-status" v-model="editPersonForm.status" class="control">
              <option value="ACTIVE">正常 (ACTIVE)</option>
              <option value="SUSPENDED">停用 (SUSPENDED)</option>
              <option value="GRADUATED">离校 (GRADUATED)</option>
            </select>
          </div>
          <div class="form-grid-full" style="display: flex; justify-content: space-between; margin-top: 8px">
            <BaseButton variant="danger" size="sm" @click="pendingDeletePerson = drawerPerson">注销人员</BaseButton>
            <BaseButton type="submit" variant="primary" :disabled="busy">保存并同步</BaseButton>
          </div>
        </form>

        <div v-else style="display: flex; flex-direction: column; gap: 14px">
          <form @submit.prevent="submitAddEmbedding" style="display: flex; flex-direction: column; gap: 10px">
            <div class="field">
              <label class="field-label" for="emb-file">追加正面/微侧脸照片（提升复杂光线通过率）</label>
              <input id="emb-file" class="control-file" type="file" accept="image/*" required @change="onExtraEmbeddingSelected" />
            </div>
            <div>
              <BaseButton type="submit" variant="primary" size="sm" :disabled="busy || !newEmbeddingPhoto">
                提取并追加特征
              </BaseButton>
            </div>
          </form>

          <div style="display: flex; flex-direction: column; gap: 8px">
            <div v-for="e in activeEmbeddings" :key="e.embedding_uuid" class="emb-row">
              <div>
                <div class="mono" style="font-size: 12px; font-weight: 600">
                  {{ e.model_version }} ({{ e.dim }}D) · 质量 {{ e.quality_score.toFixed(2) }}
                </div>
                <div class="mono" style="font-size: 11px; color: var(--ink-secondary); margin-top: 2px">
                  {{ fmtTime(e.created_at) }}
                </div>
              </div>
              <BaseButton
                variant="danger"
                size="sm"
                :disabled="busy || activeEmbeddings.length <= 1"
                @click="removeEmbedding(e.embedding_uuid)"
              >
                移除
              </BaseButton>
            </div>
          </div>
        </div>
      </template>
    </SlideOverDrawer>

    <!-- Confirm Modal: Delete Person -->
    <ConfirmModal
      :open="!!pendingDeletePerson"
      title="确认注销人员？"
      :subtitle="pendingDeletePerson ? `${pendingDeletePerson.name} · ${pendingDeletePerson.person_no}` : ''"
      @close="pendingDeletePerson = null"
    >
      <p style="font-size: 13px; color: var(--ink-secondary)">
        注销 <strong>{{ pendingDeletePerson?.name }}</strong> 后，中心将写入软删除墓碑并通知所有关联门禁移除该人脸特征。
      </p>
      <template #footer>
        <BaseButton variant="secondary" @click="pendingDeletePerson = null">取消</BaseButton>
        <BaseButton variant="danger" :disabled="busy" @click="confirmDeletePerson">确认注销</BaseButton>
      </template>
    </ConfirmModal>
  </div>
</template>

<style scoped>
.view-stack {
  display: flex;
  flex-direction: column;
  gap: 16px;
}

.emb-row {
  padding: 10px 12px;
  border: 1px solid var(--border-subtle);
  border-radius: var(--radius-md);
  background-color: var(--surface-header);
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
}
</style>
