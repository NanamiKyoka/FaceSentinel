const statPersons = document.getElementById("stat-persons");
const statToday = document.getElementById("stat-today");
const statSpoof = document.getElementById("stat-spoof");
const statTemp = document.getElementById("stat-temp");
const wsStatus = document.getElementById("ws-status");
const logsTbody = document.getElementById("logs-tbody");
const personsTbody = document.getElementById("persons-tbody");

const dialog = document.getElementById("add-person-dialog");
const addForm = document.getElementById("add-person-form");
const dialogError = document.getElementById("dialog-error");

function createCell(text) {
  const td = document.createElement("td");
  td.textContent = text;
  return td;
}

function createEmptyRow(colSpan, message) {
  const tr = document.createElement("tr");
  const td = document.createElement("td");
  td.colSpan = colSpan;
  td.textContent = message;
  tr.appendChild(td);
  return tr;
}

async function fetchJson(url, options) {
  const response = await fetch(url, options);
  if (!response.ok) {
    throw new Error(`HTTP ${response.status}`);
  }
  return response.json();
}

async function refreshStats() {
  const stats = await fetchJson("/api/stats");
  statPersons.textContent = String(stats.person_count);
  statToday.textContent = String(stats.today_access_count);
  statSpoof.textContent = String(stats.spoof_blocked_count);
  statTemp.textContent = stats.cpu_temp_c !== null ? `${stats.cpu_temp_c.toFixed(1)} °C` : "--";
}

async function refreshLogs() {
  const logs = await fetchJson("/api/logs?limit=50");
  logsTbody.replaceChildren();
  if (logs.length === 0) {
    logsTbody.appendChild(createEmptyRow(5, "暂无识别记录"));
    return;
  }

  for (const item of logs) {
    const tr = document.createElement("tr");
    const th = document.createElement("th");
    th.scope = "row";
    th.textContent = item.person_name || "未知人员";
    tr.appendChild(th);

    const statusTd = document.createElement("td");
    const badge = document.createElement("span");
    badge.className = item.liveness_status === "REAL" ? "badge badge-real" : "badge badge-spoof";
    badge.textContent = item.liveness_status;
    statusTd.appendChild(badge);
    tr.appendChild(statusTd);

    tr.appendChild(createCell(Number(item.liveness_score).toFixed(3)));
    tr.appendChild(createCell(Number(item.similarity_score).toFixed(3)));
    tr.appendChild(createCell(item.created_at || "-"));
    logsTbody.appendChild(tr);
  }
}

async function refreshPersons() {
  const persons = await fetchJson("/api/persons?limit=100");
  personsTbody.replaceChildren();
  if (persons.length === 0) {
    personsTbody.appendChild(createEmptyRow(6, "暂无人员建档记录"));
    return;
  }

  for (const p of persons) {
    const tr = document.createElement("tr");
    const th = document.createElement("th");
    th.scope = "row";
    th.textContent = p.name;
    tr.appendChild(th);

    tr.appendChild(createCell(p.employee_code || "-"));
    tr.appendChild(createCell(p.department || "-"));
    tr.appendChild(createCell(String(p.embedding_count)));
    tr.appendChild(createCell(p.created_at || "-"));

    const actionTd = document.createElement("td");
    const delBtn = document.createElement("button");
    delBtn.type = "button";
    delBtn.className = "btn-danger-sm";
    delBtn.textContent = "删除";
    delBtn.addEventListener("click", async () => {
      await fetchJson(`/api/persons/${p.id}`, { method: "DELETE" });
      await refreshAll();
    });
    actionTd.appendChild(delBtn);
    tr.appendChild(actionTd);

    personsTbody.appendChild(tr);
  }
}

async function refreshAll() {
  try {
    await Promise.all([refreshStats(), refreshLogs(), refreshPersons()]);
  } catch (err) {
    console.error("Failed to refresh dashboard:", err);
  }
}

async function connectWebSocket() {
  let wsPort = 8001;
  try {
    const health = await fetchJson("/api/health");
    if (health.ws_port) {
      wsPort = health.ws_port;
    }
  } catch {
    wsPort = 8001;
  }

  const proto = location.protocol === "https:" ? "wss:" : "ws:";
  const socket = new WebSocket(`${proto}//${location.hostname}:${wsPort}`);

  socket.addEventListener("open", () => {
    wsStatus.dataset.state = "connected";
    wsStatus.textContent = "实时通道已连接";
  });

  socket.addEventListener("message", () => {
    refreshAll();
  });

  socket.addEventListener("close", () => {
    wsStatus.dataset.state = "disconnected";
    wsStatus.textContent = "实时通道重连中";
    setTimeout(connectWebSocket, 3000);
  });
}

document.getElementById("refresh-btn").addEventListener("click", refreshAll);

document.getElementById("open-enroll-btn").addEventListener("click", () => {
  dialogError.hidden = true;
  addForm.reset();
  dialog.showModal();
});

document.getElementById("close-dialog-btn").addEventListener("click", () => dialog.close());
document.getElementById("cancel-dialog-btn").addEventListener("click", () => dialog.close());

addForm.addEventListener("submit", async (event) => {
  event.preventDefault();
  dialogError.hidden = true;
  const formData = new FormData(addForm);
  const payload = {
    name: String(formData.get("name") || "").trim(),
    employee_code: String(formData.get("employee_code") || "").trim(),
    department: String(formData.get("department") || "").trim(),
  };

  try {
    await fetchJson("/api/persons", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(payload),
    });
    dialog.close();
    await refreshAll();
  } catch (err) {
    dialogError.textContent = `保存失败: ${err.message}`;
    dialogError.hidden = false;
  }
});

refreshAll();
connectWebSocket();
setInterval(refreshStats, 5000);
