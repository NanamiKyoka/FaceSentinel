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
<title>FaceSentinel · 边缘门禁控制台</title>
<style>
:root{
  --bg:#E6E9EF;--surface:#E6E9EF;--inset:#DFE3EB;--hi:#FFFFFF;--sh:#A3B1C6;
  --accent:#4F46E5;--text:#2E3440;--body:#3B4252;--muted:#556075;
  --ok:#15803D;--warn:#B45309;--bad:#DC2626;
  --neu:-6px -6px 12px var(--hi),6px 6px 12px var(--sh);
  --neu-sm:-4px -4px 8px var(--hi),4px 4px 8px var(--sh);
  --neu-in:inset 4px 4px 8px var(--sh),inset -4px -4px 8px var(--hi);
}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--body);font-family:"Inter","Poppins","PingFang SC","Microsoft YaHei",system-ui,sans-serif;line-height:1.5;-webkit-font-smoothing:antialiased}
.wrap{max-width:1240px;margin:0 auto;padding:20px}
.neu-card{background:var(--surface);border-radius:20px;padding:20px;box-shadow:var(--neu);border:1px solid rgba(255,255,255,.72)}
.neu-well{background:var(--inset);border-radius:16px;padding:14px;box-shadow:var(--neu-in);border:1px solid rgba(255,255,255,.55)}
.row{display:flex;gap:12px;align-items:center;flex-wrap:wrap}
.grid-main{display:grid;grid-template-columns:1.15fr 1fr;gap:20px;margin-top:18px}
.grid-2{display:grid;grid-template-columns:1fr 1fr;gap:20px;margin-top:18px}
.kpi-grid{display:grid;grid-template-columns:repeat(3,1fr);gap:12px;margin-bottom:16px}
@media(max-width:900px){.grid-main,.grid-2{grid-template-columns:1fr}.kpi-grid{grid-template-columns:repeat(2,1fr)}}
h1,h2,h3{margin:0 0 10px;color:var(--text);font-weight:700;letter-spacing:-.01em}
h1{font-size:1.25rem}h2{font-size:1.05rem}h3{font-size:.92rem}
.pill{display:inline-flex;align-items:center;gap:6px;padding:5px 12px;border-radius:999px;font-size:.8rem;font-weight:600;background:var(--surface);color:var(--body);box-shadow:var(--neu-sm)}
.pill-accent{background:var(--accent);color:#fff;box-shadow:4px 4px 10px rgba(79,70,229,.35),-3px -3px 8px var(--hi)}
.pill-ok{color:var(--ok)}.pill-warn{color:var(--warn)}.pill-bad{color:var(--bad)}
.btn{cursor:pointer;border:1px solid rgba(255,255,255,.75);background:var(--surface);color:var(--body);padding:9px 15px;border-radius:14px;font-size:.86rem;font-weight:600;box-shadow:var(--neu-sm);transition:transform .12s,box-shadow .12s}
.btn:hover{color:var(--text)}
.btn:active,.btn.active{box-shadow:var(--neu-in);transform:translateY(1px);color:var(--accent)}
.btn:disabled{opacity:.45;cursor:not-allowed}
.btn-accent{background:var(--accent);color:#fff;border-color:rgba(255,255,255,.22);box-shadow:5px 5px 12px rgba(79,70,229,.35),-4px -4px 10px var(--hi)}
.btn-accent:hover{color:#fff;filter:brightness(1.06)}
.btn-danger{color:var(--bad)}
input,select{width:100%;padding:10px 12px;border:none;border-radius:14px;background:var(--inset);color:var(--text);font-size:.88rem;box-shadow:var(--neu-in);outline:none}
input:focus,select:focus{box-shadow:var(--neu-in),0 0 0 2px rgba(79,70,229,.35)}
label{display:block;font-size:.8rem;color:var(--muted);margin-bottom:5px;font-weight:600}
.fg{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.fg3{display:grid;grid-template-columns:repeat(3,1fr);gap:12px}
@media(max-width:540px){.fg,.fg3{grid-template-columns:1fr}}
.cam-frame{position:relative;background:#182030;border-radius:16px;overflow:hidden;aspect-ratio:4/3;display:flex;align-items:center;justify-content:center;color:#94A3B8;box-shadow:var(--neu-in)}
.cam-frame img{width:100%;height:100%;object-fit:contain;display:block}
.cam-overlay{position:absolute;left:12px;right:12px;bottom:12px;background:rgba(15,23,42,.84);color:#F8FAFC;padding:9px 14px;border-radius:12px;font-size:.88rem;font-weight:600;display:flex;justify-content:space-between;gap:8px}
table{width:100%;border-collapse:collapse;font-size:.84rem}
th,td{padding:9px 8px;border-bottom:1px solid rgba(163,177,198,.35);text-align:left;color:var(--body)}
th{color:var(--muted);font-weight:600}
.login-wrap{min-height:100vh;display:flex;align-items:center;justify-content:center;padding:20px}
.login-card{width:100%;max-width:420px}
.hint{font-size:.8rem;color:var(--muted);margin-top:6px}
.msg{margin-top:10px;font-size:.86rem;min-height:20px;font-weight:600}
.hidden{display:none!important}
.nav-tabs{display:flex;gap:10px;flex-wrap:wrap;margin-top:16px}
</style>
</head>
<body>
<div id="loginBox" class="login-wrap">
  <form class="neu-card login-card" onsubmit="doLogin(event)">
    <div class="pill pill-accent" style="margin-bottom:12px">FaceSentinel · 新拟态边缘端</div>
    <h1 style="margin-bottom:4px">智能门禁终端控制台</h1>
    <p class="hint" style="margin:0 0 16px">门卫执勤开门与管理员建档仿真统一入口</p>
    <div style="margin-bottom:12px">
      <label for="u">账号</label>
      <input id="u" autocomplete="username" required placeholder="guard 或 admin">
    </div>
    <div style="margin-bottom:16px">
      <label for="p">密码</label>
      <input id="p" type="password" autocomplete="current-password" required placeholder="输入密码">
    </div>
    <button class="btn btn-accent" style="width:100%" type="submit">登录控制台</button>
    <div id="loginErr" class="msg" style="color:var(--bad)"></div>
    <div class="neu-well hint" style="margin-top:12px">
      <div><strong>门卫 (GUARD)</strong>：<code>guard</code> / <code>guard123</code>（开门、上锁、进出切换、熄屏唤醒）</div>
      <div style="margin-top:5px"><strong>管理员 (ADMIN)</strong>：<code>admin</code> / <code>facesentinel123</code>（本机录入人脸、门磁仿真、阈值调优、Hub 配对）</div>
    </div>
  </form>
</div>
)HTML") + std::string(R"HTML(
<div id="appBox" class="wrap hidden">
  <div class="neu-card row" style="justify-content:space-between">
    <div class="row">
      <h1 style="margin:0">FaceSentinel 边缘控制台</h1>
      <span id="roleBadge" class="pill pill-accent"></span>
      <span id="pairBadge" class="pill"></span>
      <span id="dirBadge" class="pill"></span>
      <span id="doorBadge" class="pill"></span>
    </div>
    <div class="row">
      <span id="tempTxt" class="hint" style="margin:0"></span>
      <button class="btn" onclick="logout()">退出登录</button>
    </div>
  </div>

  <div id="tabBar" class="nav-tabs">
    <button id="t-monitor" class="btn active" onclick="switchTab('monitor')">实时监控与门禁执勤</button>
    <button id="t-enroll" class="btn hidden" onclick="switchTab('enroll')">人脸录入与底库管理</button>
    <button id="t-admin" class="btn hidden" onclick="switchTab('admin')">高级仿真与参数配置</button>
  </div>

  <div id="toast" class="msg"></div>

  <section id="sec-monitor" class="grid-main">
    <div class="neu-card">
      <div class="row" style="justify-content:space-between;margin-bottom:12px">
        <h2 style="margin:0">实时视觉监控</h2>
        <span id="camState" class="pill"></span>
      </div>
      <div class="cam-frame">
        <img id="camImg" alt="实时画面">
        <div id="camPlaceholder" class="hidden" style="padding:18px;text-align:center"></div>
        <div class="cam-overlay">
          <span id="liveText">等待数据...</span>
          <span id="simText">--</span>
        </div>
      </div>

      <div class="neu-well" style="margin-top:16px">
        <h3>门卫值守操作（门卫 / 管理员）</h3>
        <div class="row">
          <button class="btn btn-accent" onclick="ctrl('/api/control/unlock',{duration_ms:3000})">远程开门 (3秒)</button>
          <button class="btn" onclick="ctrl('/api/control/lock',{})">立即上锁</button>
          <button class="btn" onclick="ctrl('/api/control/exit-button',{})">模拟出门按钮</button>
          <button id="dirBtn" class="btn" onclick="toggleDir()">切换进/出通道</button>
          <button class="btn" onclick="ctrl('/api/control/screen',{sleep:false})">唤醒屏幕</button>
          <button class="btn" onclick="ctrl('/api/control/screen',{sleep:true})">立即熄屏</button>
        </div>
      </div>
    </div>

    <div class="neu-card">
      <div class="kpi-grid">
        <div class="neu-well">
          <div class="hint" style="margin:0">授权底库</div>
          <div id="kpiPersons" style="font-size:1.35rem;font-weight:700;color:var(--text)">0 人</div>
        </div>
        <div class="neu-well">
          <div class="hint" style="margin:0">今日识别</div>
          <div id="kpiToday" style="font-size:1.35rem;font-weight:700;color:var(--accent)">0 次</div>
        </div>
        <div class="neu-well">
          <div class="hint" style="margin:0">拦截假体</div>
          <div id="kpiSpoof" style="font-size:1.35rem;font-weight:700;color:var(--bad)">0 次</div>
        </div>
      </div>

      <h2>最近通行与拦截流水</h2>
      <div class="neu-well" style="overflow:auto;max-height:360px">
        <table>
          <thead><tr><th>人员</th><th>方向</th><th>事件</th><th>活体</th><th>相似</th><th>状态</th></tr></thead>
          <tbody id="logsBody"></tbody>
        </table>
      </div>
    </div>
  </section>

  <section id="sec-enroll" class="grid-2 hidden">
    <form class="neu-card" onsubmit="submitEnroll(event)">
      <h2>本机人脸建档（单机即可演示识别开门）</h2>
      <div class="fg" style="margin-bottom:12px">
        <div><label for="epNo">学号 / 工号</label><input id="epNo" placeholder="例如 2022001"></div>
        <div><label for="epName">姓名 *</label><input id="epName" required placeholder="输入姓名"></div>
      </div>
      <div class="fg" style="margin-bottom:12px">
        <div>
          <label for="epType">人员身份</label>
          <select id="epType">
            <option value="STUDENT">在校学生</option>
            <option value="DORM_STAFF">宿管 / 教师</option>
            <option value="MAINTENANCE">维修 / 保洁</option>
            <option value="VISITOR">临时访客</option>
          </select>
        </div>
        <div><label for="epRoom">宿舍 / 部门</label><input id="epRoom" placeholder="例如 E3-402"></div>
      </div>
      <div class="neu-well" style="margin-bottom:14px">
        <label for="epFile">方式一：上传人脸照片（可选）</label>
        <input id="epFile" type="file" accept="image/*" style="box-shadow:none;padding:6px 0">
        <div class="hint">方式二：不选照片时，可直接点击下方「抓拍树莓派当前镜头录入」，人员正对树莓派摄像头即可一键建档。</div>
      </div>
      <div class="row">
        <button type="button" class="btn btn-accent" onclick="enrollFromCamera()">抓拍树莓派当前镜头录入</button>
        <button type="submit" class="btn">使用上传照片录入</button>
      </div>
    </form>

    <div class="neu-card">
      <h2>本地授权人员底库 (<span id="personCnt">0</span>)</h2>
      <div class="neu-well" style="overflow:auto;max-height:420px">
        <table>
          <thead><tr><th>姓名</th><th>学/工号</th><th>身份</th><th>特征</th><th>操作</th></tr></thead>
          <tbody id="personsBody"></tbody>
        </table>
      </div>
    </div>
  </section>

  <section id="sec-admin" class="grid-2 hidden">
    <div class="neu-card">
      <h2>硬件仿真与算法参数</h2>
      <div class="row" style="margin-bottom:14px">
        <button id="sensorBtn" class="btn" onclick="toggleSensor()">模拟门磁开/关</button>
        <button id="camToggleBtn" class="btn" onclick="toggleCamera()">启停摄像头</button>
        <button class="btn" onclick="ctrl('/api/control/reload-models',{})">重载 ONNX 模型</button>
      </div>
      <div class="neu-well">
        <div class="fg3">
          <div><label>活体阈值</label><input id="cfgLive" type="number" step="0.01" min="0.2" max="0.95"></div>
          <div><label>比对阈值</label><input id="cfgMatch" type="number" step="0.01" min="0.2" max="0.85"></div>
          <div><label>冷却(秒)</label><input id="cfgCooldown" type="number" min="1" max="60"></div>
          <div><label>推理上限 FPS</label><input id="cfgFps" type="number" min="1" max="30"></div>
          <div><label>CPU 线程</label><input id="cfgThreads" type="number" min="1" max="6"></div>
          <div><label>智能熄屏(秒,0关)</label><input id="cfgSleepSec" type="number" min="0" max="300"></div>
        </div>
        <div class="row" style="margin-top:14px;justify-content:flex-end">
          <button class="btn btn-accent" onclick="saveConfig()">保存参数配置</button>
        </div>
      </div>
    </div>

    <div class="neu-card">
      <h2>中心 Hub 对接与同步（Tailscale 内网）</h2>
      <div id="pairInfo" class="neu-well hint" style="margin:0 0 14px"></div>
      <div class="fg" style="margin-bottom:14px">
        <div><label>Hub HTTP 地址</label><input id="cfgHubUrl" placeholder="http://100.x.x.x:8080"></div>
        <div><label>MQTT Broker</label><input id="cfgMqtt" placeholder="tcp://100.x.x.x:1883"></div>
      </div>
      <div class="row">
        <button class="btn btn-accent" onclick="hubAction('save')">保存地址</button>
        <button class="btn" onclick="hubAction('pair')">申请配对码</button>
        <button class="btn" onclick="hubAction('sync')">立即同步</button>
        <button class="btn" onclick="hubAction('flush')">补传日志</button>
        <button class="btn btn-danger" onclick="hubAction('unpair')">解绑重置</button>
      </div>
    </div>
  </section>
</div>
)HTML") + std::string(R"HTML(
<script>
let token = localStorage.getItem('fs_edge_token') || '';
let userRole = '';
let lastStats = {};
let timer = null;
let cfgDirty = false;
let currentTab = 'monitor';

function esc(s){return String(s??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]))}
function showMsg(t,err){const el=document.getElementById('toast');el.style.color=err?'var(--bad)':'var(--ok)';el.textContent=t;}

function switchTab(name){
  currentTab = name;
  ['monitor','enroll','admin'].forEach(t=>{
    document.getElementById('sec-'+t).classList.toggle('hidden', t !== name);
    const btn = document.getElementById('t-'+t);
    if(btn) btn.classList.toggle('active', t === name);
  });
}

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
  document.getElementById('t-enroll').classList.toggle('hidden', !isAdmin);
  document.getElementById('t-admin').classList.toggle('hidden', !isAdmin);
  switchTab('monitor');
  cfgDirty = false;
  ['cfgLive','cfgMatch','cfgCooldown','cfgFps','cfgThreads','cfgSleepSec','cfgHubUrl','cfgMqtt'].forEach(id=>{
    document.getElementById(id).oninput=()=>{cfgDirty=true;};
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
    document.getElementById('pairBadge').className = 'pill ' + (st.paired ? 'pill-ok' : 'pill-warn');
    document.getElementById('dirBadge').textContent = st.active_direction === 'OUT' ? '出门 OUT' : '进门 IN';
    document.getElementById('dirBadge').className = 'pill ' + (st.active_direction === 'OUT' ? 'pill-warn' : '');
    document.getElementById('doorBadge').textContent = st.door_status_text || (st.door_unlocked ? '已开锁' : '已上锁');
    document.getElementById('doorBadge').className = 'pill ' + (st.door_alarm_active ? 'pill-bad' : (st.door_unlocked ? 'pill-ok' : ''));
    document.getElementById('tempTxt').textContent = (st.cpu_temp_c != null ? st.cpu_temp_c.toFixed(1)+'°C' : '--') + ' · ' + (st.hub_online ? 'Hub在线' : '单机离线');
    document.getElementById('liveText').textContent = st.live_liveness_text || '等待识别';
    document.getElementById('simText').textContent = (st.live_similarity > 0 ? ('相似 ' + Number(st.live_similarity).toFixed(2)) : '') + (st.inference_mode ? (' · ' + st.inference_mode) : '');
    document.getElementById('kpiPersons').textContent = (st.person_count ?? 0) + ' 人';
    document.getElementById('kpiToday').textContent = (st.today_access_count ?? 0) + ' 次';
    document.getElementById('kpiSpoof').textContent = (st.spoof_blocked_count ?? 0) + ' 次';

    const cs = document.getElementById('camState');
    const img = document.getElementById('camImg');
    const ph = document.getElementById('camPlaceholder');
    if(!st.camera_active){
      cs.textContent='摄像头已停止'; cs.className='pill pill-warn';
      img.classList.add('hidden'); img.src='';
      ph.textContent='摄像头已停止，请在管理页启动'; ph.classList.remove('hidden');
    }else if(st.screen_off){
      cs.textContent='智能熄屏待机'; cs.className='pill';
      img.classList.add('hidden'); img.src='';
      ph.textContent='设备已智能熄屏停止推理 · 点击“唤醒屏幕”或靠近摄像头恢复'; ph.classList.remove('hidden');
    }else{
      cs.textContent='实时采集中'; cs.className='pill pill-ok';
      ph.classList.add('hidden'); img.classList.remove('hidden');
      if(!img.getAttribute('src')) img.src='/api/stream';
    }

    const dirBtn = document.getElementById('dirBtn');
    dirBtn.disabled = !st.can_switch_direction;
    dirBtn.textContent = st.active_direction === 'OUT' ? '切为进门 (IN)' : '切为出门 (OUT)';

    if(userRole === 'ADMIN'){
      document.getElementById('sensorBtn').textContent = st.door_open ? '模拟关门 (闭合)' : '模拟开门 (门磁告警测试)';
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
        `<tr><td>${esc(p.name)}</td><td>${esc(p.person_no||'-')}</td><td>${esc(p.person_type)}</td><td>${esc(p.embedding_count)}</td><td><button class="btn btn-danger" style="padding:4px 10px" onclick="delPerson('${esc(p.person_uuid)}')">删除</button></td></tr>`
      ).join('') || '<tr><td colspan="5" class="hint">暂无本地底库，请先在左侧录入人脸</td></tr>';
    }

    const logs = await api('/api/logs?limit=25');
    document.getElementById('logsBody').innerHTML = logs.map(l=>
      `<tr><td>${esc(l.person_name)}</td><td>${esc(l.direction)}</td><td>${esc(l.event_type)}</td><td>${esc(l.liveness_status)} (${Number(l.liveness_score||0).toFixed(2)})</td><td>${Number(l.similarity_score||0).toFixed(2)}</td><td>${l.sync_state===1?'已同步':'本地'}</td></tr>`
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

function toggleDir(){ctrl('/api/control/direction', {direction: lastStats.active_direction === 'OUT' ? 'IN' : 'OUT'});}
function toggleSensor(){ctrl('/api/control/door-sensor', {open: !lastStats.door_open});}
function toggleCamera(){ctrl('/api/control/camera', {running: !lastStats.camera_active});}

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

function readFileAsBase64(file){
  return new Promise((resolve, reject)=>{
    const fr = new FileReader();
    fr.onload = ()=>resolve(String(fr.result||''));
    fr.onerror = ()=>reject(new Error('读取图片失败'));
    fr.readAsDataURL(file);
  });
}

async function enrollFromCamera(){
  await ctrl('/api/persons/enroll', {
    person_no: document.getElementById('epNo').value.trim(),
    name: document.getElementById('epName').value.trim(),
    person_type: document.getElementById('epType').value,
    department: document.getElementById('epRoom').value.trim(),
    use_camera: true
  });
}

async function submitEnroll(e){
  e.preventDefault();
  const file = document.getElementById('epFile').files[0];
  if(!file){
    showMsg('请先选择人脸照片，或点击“抓拍树莓派当前镜头录入”', true);
    return;
  }
  try{
    const image_base64 = await readFileAsBase64(file);
    await ctrl('/api/persons/enroll', {
      person_no: document.getElementById('epNo').value.trim(),
      name: document.getElementById('epName').value.trim(),
      person_type: document.getElementById('epType').value,
      department: document.getElementById('epRoom').value.trim(),
      use_camera: false,
      image_base64
    });
    document.getElementById('epFile').value='';
  }catch(err){
    showMsg(err.message, true);
  }
}

async function delPerson(uuid){
  if(!confirm('确认从本地底库删除该人员？')) return;
  await ctrl('/api/persons/delete', {person_uuid: uuid});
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
