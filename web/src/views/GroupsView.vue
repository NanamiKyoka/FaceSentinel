<script setup lang="ts">
import { ref } from 'vue'
import { api } from '../api'
import AppIcon from '../components/ui/AppIcon.vue'
import BaseButton from '../components/ui/BaseButton.vue'
import ConfirmModal from '../components/ui/ConfirmModal.vue'
import DataTableShell from '../components/ui/DataTableShell.vue'
import StatusBadge from '../components/ui/StatusBadge.vue'
import { fmtTime, useSentinelState } from '../composables/useSentinelState'

const {
  busy,
  initialLoading,
  zones,
  buildings,
  persons,
  groups,
  selectedGroupId,
  groupDetails,
  groupForm,
  targetBindForm,
  memberBindForm,
  notify,
  notifyError,
  loadAll,
  loadGroupDetails,
} = useSentinelState()

const confirmDeleteGroupOpen = ref(false)

async function submitGroup() {
  busy.value = true
  try {
    const created = await api.createGroup(groupForm.value)
    groupForm.value.name = ''
    selectedGroupId.value = created.group_id
    notify(`权限组 ${created.name} 已创建`)
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function confirmRemoveGroup() {
  if (!selectedGroupId.value) return
  confirmDeleteGroupOpen.value = false
  busy.value = true
  try {
    await api.deleteGroup(selectedGroupId.value)
    selectedGroupId.value = ''
    groupDetails.value = null
    notify('权限组已删除并同步回收对应权限')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function submitBindTarget() {
  if (!selectedGroupId.value) return
  busy.value = true
  try {
    const tid = targetBindForm.value.target_type === 'GLOBAL' ? undefined : targetBindForm.value.target_id
    await api.bindGroupTarget(selectedGroupId.value, targetBindForm.value.target_type, tid)
    notify('已绑定权限组作用范围并触发增量同步')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function unbindTarget(targetId: string) {
  if (!selectedGroupId.value) return
  busy.value = true
  try {
    await api.unbindGroupTarget(selectedGroupId.value, targetId)
    notify('已解绑门禁范围并下发权限回收')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function submitAddGroupMember() {
  if (!selectedGroupId.value || !memberBindForm.value.person_uuid) return
  busy.value = true
  try {
    const body: { person_uuid: string; valid_from?: number; valid_to?: number; schedule_json?: Record<string, string> } = {
      person_uuid: memberBindForm.value.person_uuid,
    }
    if (memberBindForm.value.valid_from) {
      body.valid_from = Math.floor(new Date(memberBindForm.value.valid_from).getTime() / 1000)
    }
    if (memberBindForm.value.valid_to) {
      body.valid_to = Math.floor(new Date(memberBindForm.value.valid_to).getTime() / 1000)
    }
    if (memberBindForm.value.start_time && memberBindForm.value.end_time) {
      body.schedule_json = { start: memberBindForm.value.start_time, end: memberBindForm.value.end_time }
    }
    await api.addGroupMember(selectedGroupId.value, body)
    notify('已将人员加入权限组并通知边缘端')
    await loadAll()
  } catch (err) {
    notifyError(err)
  } finally {
    busy.value = false
  }
}

async function removeMember(personUuid: string) {
  if (!selectedGroupId.value) return
  busy.value = true
  try {
    await api.removeGroupMember(selectedGroupId.value, personUuid)
    notify('已移出权限组并下发同步撤销')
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
    <div class="split-2">
      <form class="panel" @submit.prevent="submitGroup">
        <div class="panel-head">
          <div>
            <h2 class="panel-title">新建门禁权限组</h2>
            <p class="panel-desc">按楼栋、园区或全校维度创建门禁通行权限分组</p>
          </div>
        </div>
        <div style="display: flex; flex-direction: column; gap: 12px">
          <div class="field">
            <label class="field-label" for="g-name">权限组名称</label>
            <input id="g-name" v-model="groupForm.name" class="control" type="text" required placeholder="例如 东3栋学生组 / 维修工组" />
          </div>
          <div class="field">
            <label class="field-label" for="g-scope">作用域层级</label>
            <select id="g-scope" v-model="groupForm.scope_type" class="control">
              <option value="BUILDING">楼栋级 (BUILDING)</option>
              <option value="ZONE">园区级 (ZONE)</option>
              <option value="GLOBAL">全校级 (GLOBAL)</option>
            </select>
          </div>
          <div>
            <BaseButton type="submit" variant="secondary" :disabled="busy">
              <AppIcon name="plus" :size="14" />
              <span>创建权限组</span>
            </BaseButton>
          </div>
        </div>
      </form>

      <div class="panel">
        <div class="panel-head">
          <div>
            <h2 class="panel-title">管理选定权限组</h2>
            <p class="panel-desc">绑定门禁作用域范围并同步至对应边缘终端</p>
          </div>
          <BaseButton v-if="selectedGroupId" variant="danger" size="sm" :disabled="busy" @click="confirmDeleteGroupOpen = true">
            删除权限组
          </BaseButton>
        </div>

        <div style="display: flex; flex-direction: column; gap: 12px">
          <div class="field">
            <label class="field-label" for="sel-group">当前权限组</label>
            <select id="sel-group" v-model="selectedGroupId" class="control" @change="loadGroupDetails">
              <option v-for="g in groups" :key="g.group_id" :value="g.group_id">
                {{ g.name }} ({{ g.member_count }} 人 · {{ g.scope_type }})
              </option>
            </select>
          </div>

          <form v-if="selectedGroupId" @submit.prevent="submitBindTarget" style="display: flex; gap: 8px; flex-wrap: wrap">
            <select v-model="targetBindForm.target_type" class="control" style="width: 120px" aria-label="目标类型">
              <option value="BUILDING">绑定楼栋</option>
              <option value="ZONE">绑定园区</option>
              <option value="GLOBAL">全校通用</option>
            </select>
            <select
              v-if="targetBindForm.target_type === 'BUILDING'"
              v-model="targetBindForm.target_id"
              class="control"
              style="flex: 1; min-width: 140px"
              aria-label="目标楼栋"
            >
              <option v-for="b in buildings" :key="b.id" :value="b.id">{{ b.name }}</option>
            </select>
            <select
              v-if="targetBindForm.target_type === 'ZONE'"
              v-model="targetBindForm.target_id"
              class="control"
              style="flex: 1; min-width: 140px"
              aria-label="目标园区"
            >
              <option v-for="z in zones" :key="z.id" :value="z.id">{{ z.name }}</option>
            </select>
            <BaseButton type="submit" variant="secondary" :disabled="busy">绑定范围</BaseButton>
          </form>

          <div v-if="groupDetails" class="target-strip">
            <span class="section-label">已覆盖范围：</span>
            <span v-for="t in groupDetails.targets" :key="t.id" class="target-pill">
              <span class="mono">{{ t.target_type }}</span>
              <span>{{ t.target_name }}</span>
              <button type="button" class="target-remove" aria-label="解绑范围" @click="unbindTarget(t.id)">
                <AppIcon name="close" :size="12" />
              </button>
            </span>
            <span v-if="groupDetails.targets.length === 0" style="font-size: 12px; color: var(--ink-muted)">尚未绑定门禁范围</span>
          </div>
        </div>
      </div>
    </div>

    <div v-if="groupDetails" class="split-2">
      <form class="panel" @submit.prevent="submitAddGroupMember">
        <div class="panel-head">
          <div>
            <h2 class="panel-title">添加组员（有效期与每日时段）</h2>
            <p class="panel-desc">支持临时访客到期自动失效及保洁维修分时段通行</p>
          </div>
        </div>
        <div style="display: flex; flex-direction: column; gap: 12px">
          <div class="field">
            <label class="field-label" for="m-person">选择人员</label>
            <select id="m-person" v-model="memberBindForm.person_uuid" class="control" required>
              <option v-for="p in persons" :key="p.person_uuid" :value="p.person_uuid">
                {{ p.name }} ({{ p.person_no }} · {{ p.gender }})
              </option>
            </select>
          </div>
          <div class="form-grid">
            <div class="field">
              <label class="field-label" for="m-vf">生效起期（可选）</label>
              <input id="m-vf" v-model="memberBindForm.valid_from" class="control mono" type="datetime-local" />
            </div>
            <div class="field">
              <label class="field-label" for="m-vt">失效止期（可选）</label>
              <input id="m-vt" v-model="memberBindForm.valid_to" class="control mono" type="datetime-local" />
            </div>
          </div>
          <div class="field">
            <label class="field-label" for="m-start">每日允许时段（例如 08:00 - 18:00，可选）</label>
            <div style="display: flex; gap: 8px; align-items: center">
              <input id="m-start" v-model="memberBindForm.start_time" class="control mono" type="time" />
              <span style="color: var(--ink-secondary); font-size: 12px">至</span>
              <input v-model="memberBindForm.end_time" class="control mono" type="time" aria-label="结束时间" />
            </div>
          </div>
          <div>
            <BaseButton type="submit" variant="primary" :disabled="busy">授权并下发同步</BaseButton>
          </div>
        </div>
      </form>

      <DataTableShell
        title="当前组内成员"
        :subtitle="`${groupDetails.group.name} · 共 ${groupDetails.members.length} 人`"
        :loading="initialLoading && !groupDetails"
        :empty="groupDetails.members.length === 0"
        empty-text="该权限组暂无授权成员"
        :col-count="5"
      >
        <template #head>
          <tr>
            <th>姓名</th>
            <th>学 / 工号</th>
            <th>有效期至</th>
            <th>每日时段</th>
            <th class="num">操作</th>
          </tr>
        </template>
        <template #body>
          <tr v-for="m in groupDetails.members" :key="m.person_uuid">
            <td style="font-weight: 500">{{ m.name }}</td>
            <td class="mono">{{ m.person_no }}</td>
            <td class="mono">{{ fmtTime(m.valid_to) }}</td>
            <td>
              <StatusBadge
                :tone="m.schedule_json?.start ? 'info' : 'neutral'"
                :label="m.schedule_json?.start ? `${m.schedule_json.start}-${m.schedule_json.end}` : '全天'"
                mono
              />
            </td>
            <td class="num">
              <BaseButton variant="danger" size="sm" :disabled="busy" @click="removeMember(m.person_uuid)">移出</BaseButton>
            </td>
          </tr>
        </template>
      </DataTableShell>
    </div>

    <ConfirmModal
      :open="confirmDeleteGroupOpen"
      title="确认删除权限组？"
      :subtitle="groupDetails?.group.name"
      @close="confirmDeleteGroupOpen = false"
    >
      <p style="font-size: 13px; color: var(--ink-secondary)">
        删除权限组 <strong>{{ groupDetails?.group.name }}</strong> 后，所有关联门禁终端将同步回收对应人员的通行权限。
      </p>
      <template #footer>
        <BaseButton variant="secondary" @click="confirmDeleteGroupOpen = false">取消</BaseButton>
        <BaseButton variant="danger" :disabled="busy" @click="confirmRemoveGroup">确认删除</BaseButton>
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

.target-strip {
  display: flex;
  flex-wrap: wrap;
  gap: 6px;
  align-items: center;
  padding-top: 8px;
  border-block-start: 1px solid var(--border-subtle);
}

.target-pill {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  height: 24px;
  padding: 0 8px;
  border-radius: var(--radius-sm);
  border: 1px solid var(--border-subtle);
  background-color: var(--surface-subtle);
  font-size: 12px;
  color: var(--ink-primary);
}

.target-remove {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  border: none;
  background: transparent;
  color: var(--status-danger);
  cursor: pointer;
  padding: 0;
}
</style>
