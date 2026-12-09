#pragma once
#include <string>

inline std::string edgeWebHtml()
{
    static const std::string html =
        std::string(R"HTML(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>FaceSentinel · 门禁闸机 Web 控制台</title>
<style>
:root{--bg:#e6e9ef;--card:#eef1f6;--inset:#dfe3eb;--text:#1e293b;--muted:#64748b;--accent:#4f46e5;--ok:#15803d;--warn:#b45309;--bad:#dc2626;--border:#cbd5e1}
*{box-sizing:border-box}
body{margin:0;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,"PingFang SC","Microsoft YaHei",sans-serif;background:var(--bg);color:var(--text);line-height:1.45}
.wrap{max-width:1180px;margin:0 auto;padding:16px}
.card{background:var(--card);border:1px solid #fff;border-radius:16px;padding:16px;box-shadow:6px 6px 14px #c5cdd9,-6px -6px 14px #fff}
.subcard{background:var(--inset);border:1px solid var(--border);border-radius:12px;padding:12px}
.row{display:flex;gap:12px;align-items:center;flex-wrap:wrap}
.grid{display:grid;grid-template-columns:1.15fr 1fr;gap:16px;margin-top:14px}
@media(max-width:860px){.grid{grid-template-columns:1fr}}
h1,h2,h3{margin:0 0 10px}
h1{font-size:1.15rem}
h2{font-size:1rem}
.badge{display:inline-flex;align-items:center;gap:5px;padding:3px 10px;border-radius:999px;font-size:.78rem;font-weight:600;background:#e2e8f0;color:var(--text)}
.b-ok{background:#dcfce7;color:var(--ok)}.b-warn{background:#fef3c7;color:var(--warn)}.b-bad{background:#fee2e2;color:var(--bad)}.b-acc{background:#e0e7ff;color:var(--accent)}
.btn{cursor:pointer;border:1px solid var(--border);background:var(--card);color:var(--text);padding:8px 13px;border-radius:10px;font-size:.86rem;font-weight:600;transition:.15s}
.btn:hover{filter:brightness(.97)}
.btn:disabled{opacity:.45;cursor:not-allowed}
.btn-p{background:var(--accent);border-color:var(--accent);color:#fff}
.btn-ok{background:var(--ok);border-color:var(--ok);color:#fff}
.btn-warn{background:var(--warn);border-color:var(--warn);color:#fff}
.btn-bad{background:var(--bad);border-color:var(--bad);color:#fff}
input,select{width:100%;padding:8px 10px;border:1px solid var(--border);border-radius:10px;background:#fff;color:var(--text);font-size:.88rem}
label{display:block;font-size:.8rem;color:var(--muted);margin-bottom:4px}
.fg{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.fg3{display:grid;grid-template-columns:repeat(3,1fr);gap:10px}
@media(max-width:520px){.fg,.fg3{grid-template-columns:1fr}}
.cam-box{position:relative;background:#0f172a;border-radius:12px;overflow:hidden;aspect-ratio:4/3;display:flex;align-items:center;justify-content:center;color:#94a3b8}
.cam-box img{width:100%;height:100%;object-fit:contain;display:block}
.cam-tag{position:absolute;left:10px;right:10px;bottom:10px;background:rgba(15,23,42,.82);color:#f8fafc;padding:8px 12px;border-radius:10px;font-size:.88rem;font-weight:600;display:flex;justify-content:space-between;gap:8px}
table{width:100%;border-collapse:collapse;font-size:.84rem}
th,td{padding:8px 6px;border-bottom:1px solid var(--border);text-align:left}
th{color:var(--muted);font-weight:600}
.login-wrap{min-height:100vh;display:flex;align-items:center;justify-content:center;padding:16px}
.login-card{width:100%;max-width:390px}
.hint{font-size:.78rem;color:var(--muted);margin-top:8px}
.msg{margin-top:8px;font-size:.84rem;min-height:20px}
.hidden{display:none!important}
</style>
</head>
<body>
<div id="loginBox" class="login-wrap">
  <form class="card login-card" onsubmit="doLogin(event)">
    <h1 style="margin-bottom:4px">FaceSentinel 边缘闸机控制台</h1>
    <p class="hint" style="margin:0 0 14px">请登录对应角色账号进行门禁仿真与设备管理</p>
    <div style="margin-bottom:10px">
      <label for="u">账号</label>
      <input id="u" autocomplete="username" required placeholder="guard 或 admin">
    </div>
    <div style="margin-bottom:12px">
      <label for="p">密码</label>
      <input id="p" type="password" autocomplete="current-password" required placeholder="输入密码">
    </div>
    <button class="btn btn-p" style="width:100%" type="submit">登录控制台</button>
    <div id="loginErr" class="msg" style="color:var(--bad)"></div>
    <div class="subcard hint" style="margin-top:10px">
      <div><strong>门卫 (GUARD)</strong>：<code>guard</code> / <code>guard123</code>（开门、上锁、进出切换、熄屏/唤醒、查看实时画面与流水）</div>
      <div style="margin-top:4px"><strong>管理员 (ADMIN)</strong>：<code>admin</code> / <code>facesentinel123</code>（全部仿真控制、门磁测试、算法阈值、Hub 配对与底库）</div>
    </div>
  </form>
</div>

<div id="appBox" class="wrap hidden">
  <div class="card row" style="justify-content:space-between">
    <div class="row">
      <h1 style="margin:0">FaceSentinel 边缘控制台</h1>
      <span id="roleBadge" class="badge b-acc"></span>
      <span id="pairBadge" class="badge"></span>
      <span id="dirBadge" class="badge"></span>
      <span id="doorBadge" class="badge"></span>
    </div>
    <div class="row">
      <span id="tempTxt" class="hint" style="margin:0"></span>
      <button class="btn" onclick="logout()">退出登录</button>
    </div>
  </div>

  <div id="toast" class="msg"></div>

  <div class="grid">
    <div class="card">
      <div class="row" style="justify-content:space-between;margin-bottom:10px">
        <h2 style="margin:0">实时视觉监控</h2>
        <span id="camState" class="badge"></span>
      </div>
      <div class="cam-box">
        <img id="camImg" alt="实时画面">
        <div id="camPlaceholder" class="hidden" style="padding:16px;text-align:center"></div>
        <div class="cam-tag">
          <span id="liveText">等待数据...</span>
          <span id="simText">--</span>
        </div>
      </div>

      <div class="subcard" style="margin-top:12px">
        <h3 style="font-size:.92rem">门卫值守操作（门卫 / 管理员）</h3>
        <div class="row">
          <button class="btn btn-ok" onclick="ctrl('/api/control/unlock',{duration_ms:3000})">远程开门 (3秒)</button>
          <button class="btn btn-warn" onclick="ctrl('/api/control/lock',{})">立即上锁</button>
          <button class="btn" onclick="ctrl('/api/control/exit-button',{})">模拟室内出门按钮</button>
          <button id="dirBtn" class="btn btn-p" onclick="toggleDir()">切换进/出通道</button>
          <button class="btn" onclick="ctrl('/api/control/screen',{sleep:false})">唤醒屏幕</button>
          <button class="btn" onclick="ctrl('/api/control/screen',{sleep:true})">立即熄屏</button>
        </div>
      </div>
    </div>

    <div style="display:flex;flex-direction:column;gap:14px">
      <div id="guardNotice" class="card hidden">
        <h2>门卫权限说明</h2>
        <p class="hint" style="margin:0">当前为 <strong>门卫 (GUARD)</strong> 角色，可查看实时画面、识别记录并执行开门、上锁、通道切换、唤醒/熄屏等日常执勤操作。门磁测试、参数调优与中心配对需使用 <strong>管理员 (ADMIN)</strong> 账号。</p>
      </div>

      <div id="adminCard" class="card hidden">
        <h2>管理员高级仿真与硬件控制</h2>
        <div class="row" style="margin-bottom:12px">
          <button id="sensorBtn" class="btn" onclick="toggleSensor()">模拟门磁开/关</button>
          <button id="camToggleBtn" class="btn" onclick="toggleCamera()">启停摄像头</button>
          <button class="btn" onclick="ctrl('/api/control/reload-models',{})">重载 ONNX 模型</button>
        </div>

        <div class="subcard" style="margin-bottom:12px">
          <h3 style="font-size:.9rem">识别与智能熄屏参数</h3>
          <div class="fg3">
            <div><label>活体阈值</label><input id="cfgLive" type="number" step="0.01" min="0.2" max="0.95"></div>
            <div><label>比对阈值</label><input id="cfgMatch" type="number" step="0.01" min="0.2" max="0.85"></div>
            <div><label>冷却(秒)</label><input id="cfgCooldown" type="number" min="1" max="60"></div>
            <div><label>推理上限 FPS</label><input id="cfgFps" type="number" min="1" max="30"></div>
            <div><label>CPU 线程</label><input id="cfgThreads" type="number" min="1" max="6"></div>
            <div><label>熄屏延时(秒, 0=关闭)</label><input id="cfgSleepSec" type="number" min="0" max="300"></div>
          </div>
          <div class="row" style="margin-top:10px;justify-content:flex-end">
            <button class="btn btn-p" onclick="saveConfig()">保存算法参数</button>
          </div>
        </div>

        <div class="subcard">
          <h3 style="font-size:.9rem">中心 Hub 对接与同步</h3>
          <div id="pairInfo" class="hint" style="margin:0 0 8px"></div>
          <div class="fg">
            <div><label>Hub 地址</label><input id="cfgHubUrl" placeholder="http://100.x.x.x:8080"></div>
            <div><label>MQTT Broker</label><input id="cfgMqtt" placeholder="tcp://100.x.x.x:1883"></div>
          </div>
          <div class="row" style="margin-top:10px">
            <button class="btn btn-p" onclick="hubAction('save')">保存地址</button>
            <button class="btn" onclick="hubAction('pair')">申请配对码</button>
            <button class="btn" onclick="hubAction('sync')">立即同步</button>
            <button class="btn" onclick="hubAction('flush')">补传日志</button>
            <button class="btn btn-bad" onclick="hubAction('unpair')">解绑重置</button>
          </div>
        </div>
      </div>
    </div>
  </div>

  <div class="grid" style="margin-top:14px">
    <div class="card">
      <h2>最近通行与拦截流水</h2>
      <div style="overflow:auto;max-height:280px">
        <table>
          <thead><tr><th>人员</th><th>方向</th><th>事件</th><th>活体</th><th>相似度</th><th>状态</th></tr></thead>
          <tbody id="logsBody"></tbody>
        </table>
      </div>
    </div>
    <div id="personsCard" class="card hidden">
      <h2>本地授权底库 (<span id="personCnt">0</span>)</h2>
      <div style="overflow:auto;max-height:280px">
        <table>
          <thead><tr><th>姓名</th><th>学/工号</th><th>类型</th><th>特征数</th></tr></thead>
          <tbody id="personsBody"></tbody>
        </table>
      </div>
    </div>
  </div>
</div>
)HTML") + std::string(R"HTML(
<script>
let token = localStorage.getItem('fs_edge_token') || '';
let userRole = '';
let lastStats = {};
let timer = null;
let cfgDirty = false;

function esc(s){return String(s??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]))}
function showMsg(t,err){const el=document.getElementById('toast');el.style.color=err?'var(--bad)':'var(--ok)';el.textContent=t;}

async function api(url, opts={}){
  const headers = Object.assign({'Content-Type':'application/json'}, opts.headers||{});
  if(token) headers['Authorization'] = 'Bearer ' + token;
  const r = await fetch(url, Object.assign({}, opts, {headers}));
  const data = await r.json().catch(()=>({}));
  if(!r.ok){
    if(r.status===401) logout();
    throw new Error(data.detail || ('HTTP ' + r.status));
  }
  return data;
}

async function doLogin(e){
  e.preventDefault();
  document.getElementById('loginErr').textContent='';
  try{
    const res = await api('/api/auth/login', {
      method:'POST',
      body: JSON.stringify({username:document.getElementById('u').value.trim(), password:document.getElementById('p').value})
    });
    token = res.token;
    localStorage.setItem('fs_edge_token', token);
    document.getElementById('p').value='';
    await enterApp(res.username, res.role);
  }catch(err){
    document.getElementById('loginErr').textContent = err.message;
  }
}

function logout(){
  token = '';
  userRole = '';
  localStorage.removeItem('fs_edge_token');
  if(timer){clearInterval(timer);timer=null;}
  document.getElementById('camImg').src='';
  document.getElementById('appBox').classList.add('hidden');
  document.getElementById('loginBox').classList.remove('hidden');
}

async function enterApp(username, role){
  userRole = role;
  document.getElementById('loginBox').classList.add('hidden');
  document.getElementById('appBox').classList.remove('hidden');
  const isAdmin = (role === 'ADMIN');
  const rb = document.getElementById('roleBadge');
  rb.textContent = username + ' · ' + (isAdmin ? '管理员 ADMIN' : '门卫 GUARD');
  rb.className = 'badge ' + (isAdmin ? 'b-acc' : 'b-ok');
  document.getElementById('adminCard').classList.toggle('hidden', !isAdmin);
  document.getElementById('personsCard').classList.toggle('hidden', !isAdmin);
  document.getElementById('guardNotice').classList.toggle('hidden', isAdmin);
  cfgDirty = false;
  ['cfgLive','cfgMatch','cfgCooldown','cfgFps','cfgThreads','cfgSleepSec','cfgHubUrl','cfgMqtt'].forEach(id=>{
    const el=document.getElementById(id);
    el.oninput=()=>{cfgDirty=true;};
  });
  await refreshAll();
  if(timer) clearInterval(timer);
  timer = setInterval(refreshAll, 2000);
}

async function refreshAll(){
  if(!token) return;
  try{
    const st = await api('/api/stats');
    lastStats = st;
    document.getElementById('pairBadge').textContent = st.paired ? ('已配对 ' + st.device_code) : ('未配对 ' + (st.pairing_code||''));
    document.getElementById('pairBadge').className = 'badge ' + (st.paired ? 'b-ok' : 'b-warn');
    document.getElementById('dirBadge').textContent = st.active_direction === 'OUT' ? '通道: 出门 OUT' : '通道: 进门 IN';
    document.getElementById('dirBadge').className = 'badge ' + (st.active_direction === 'OUT' ? 'b-warn' : 'b-acc');
    document.getElementById('doorBadge').textContent = st.door_status_text || (st.door_unlocked ? '已开锁' : '已上锁');
    document.getElementById('doorBadge').className = 'badge ' + (st.door_alarm_active ? 'b-bad' : (st.door_unlocked ? 'b-ok' : ''));
    document.getElementById('tempTxt').textContent = (st.cpu_temp_c != null ? st.cpu_temp_c.toFixed(1)+'°C' : '--') + ' · ' + (st.hub_online ? 'Hub在线' : '离线自治');
    document.getElementById('liveText').textContent = st.live_liveness_text || '等待识别';
    document.getElementById('simText').textContent = (st.live_similarity > 0 ? ('相似 ' + Number(st.live_similarity).toFixed(2)) : '') + (st.inference_mode ? (' · ' + st.inference_mode) : '');

    const cs = document.getElementById('camState');
    const img = document.getElementById('camImg');
    const ph = document.getElementById('camPlaceholder');
    if(!st.camera_active){
      cs.textContent='摄像头已停止'; cs.className='badge b-warn';
      img.classList.add('hidden'); img.src='';
      ph.textContent='摄像头已停止，请由管理员启动'; ph.classList.remove('hidden');
    }else if(st.screen_off){
      cs.textContent='智能熄屏待机中'; cs.className='badge b-acc';
      img.classList.add('hidden'); img.src='';
      ph.textContent='设备已智能熄屏停止推理 · 点击“唤醒屏幕”或靠近摄像头恢复'; ph.classList.remove('hidden');
    }else{
      cs.textContent='实时采集中'; cs.className='badge b-ok';
      ph.classList.add('hidden'); img.classList.remove('hidden');
      if(!img.getAttribute('src')) img.src='/api/stream';
    }

    const dirBtn = document.getElementById('dirBtn');
    dirBtn.disabled = !st.can_switch_direction;
    dirBtn.textContent = st.active_direction === 'OUT' ? '切换为进门 (IN)' : '切换为出门 (OUT)';

    if(userRole === 'ADMIN'){
      document.getElementById('sensorBtn').textContent = st.door_open ? '模拟关门 (门磁闭合)' : '模拟开门 (测试门超时告警)';
      document.getElementById('camToggleBtn').textContent = st.camera_active ? '暂停摄像头' : '启动摄像头';
      document.getElementById('pairInfo').textContent = (st.sync_status_text || '') + (st.pairing_code ? (' · 配对码: ' + st.pairing_code) : '');
      if(!cfgDirty){
        document.getElementById('cfgLive').value = st.liveness_threshold ?? 0.52;
        document.getElementById('cfgMatch').value = st.match_threshold ?? 0.363;
        document.getElementById('cfgCooldown').value = st.cooldown_sec ?? 4;
        document.getElementById('cfgFps').value = st.inference_fps_limit ?? 8;
        document.getElementById('cfgThreads').value = st.cpu_thread_limit ?? 2;
        document.getElementById('cfgSleepSec').value = st.smart_sleep_enabled ? (st.screen_off_delay_sec ?? 20) : 0;
        document.getElementById('cfgHubUrl').value = st.hub_url || '';
        document.getElementById('cfgMqtt').value = st.mqtt_broker || '';
      }
      const persons = await api('/api/persons?limit=100');
      document.getElementById('personCnt').textContent = persons.length;
      document.getElementById('personsBody').innerHTML = persons.map(p=>
        `<tr><td>${esc(p.name)}</td><td>${esc(p.person_no)}</td><td>${esc(p.person_type)}</td><td>${esc(p.embedding_count)}</td></tr>`
      ).join('') || '<tr><td colspan="4" class="hint">暂无本地底库</td></tr>';
    }

    const logs = await api('/api/logs?limit=25');
    document.getElementById('logsBody').innerHTML = logs.map(l=>
      `<tr><td>${esc(l.person_name)}</td><td>${esc(l.direction)}</td><td>${esc(l.event_type)}</td><td>${esc(l.liveness_status)} (${Number(l.liveness_score||0).toFixed(2)})</td><td>${Number(l.similarity_score||0).toFixed(2)}</td><td>${l.sync_state===1?'已同步':'待补传'}</td></tr>`
    ).join('') || '<tr><td colspan="6" class="hint">暂无通行流水</td></tr>';
  }catch(err){
    showMsg(err.message, true);
  }
}

async function ctrl(url, body){
  try{
    const res = await api(url, {method:'POST', body:JSON.stringify(body)});
    showMsg(res.message || '操作已执行', false);
    await refreshAll();
  }catch(err){
    showMsg(err.message, true);
  }
}

function toggleDir(){
  const next = lastStats.active_direction === 'OUT' ? 'IN' : 'OUT';
  ctrl('/api/control/direction', {direction: next});
}
function toggleSensor(){
  ctrl('/api/control/door-sensor', {open: !lastStats.door_open});
}
function toggleCamera(){
  ctrl('/api/control/camera', {running: !lastStats.camera_active});
}
async function saveConfig(){
  const sleepSec = Number(document.getElementById('cfgSleepSec').value);
  await ctrl('/api/control/config', {
    liveness_threshold: Number(document.getElementById('cfgLive').value),
    match_threshold: Number(document.getElementById('cfgMatch').value),
    cooldown_sec: Number(document.getElementById('cfgCooldown').value),
    inference_fps_limit: Number(document.getElementById('cfgFps').value),
    cpu_thread_limit: Number(document.getElementById('cfgThreads').value),
    smart_sleep_enabled: sleepSec > 0,
    screen_off_delay_sec: sleepSec > 0 ? sleepSec : 20
  });
  cfgDirty = false;
}
async function hubAction(action){
  if(action === 'unpair' && !confirm('确认解绑并重置本地底库？')) return;
  await ctrl('/api/control/hub', {
    action,
    hub_url: document.getElementById('cfgHubUrl').value.trim(),
    mqtt_broker: document.getElementById('cfgMqtt').value.trim()
  });
  cfgDirty = false;
}

if(token){
  api('/api/auth/me').then(me=>enterApp(me.username, me.role)).catch(()=>logout());
}
</script>
</body>
</html>
)HTML");
    return html;
}
