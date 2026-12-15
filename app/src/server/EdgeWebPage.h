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
<script>
try {
  if (localStorage.getItem('fs_edge_theme') === 'dark') {
    document.documentElement.setAttribute('data-theme', 'dark');
  }
} catch (_) {}
</script>
<style>
:root{
  color-scheme:light;
  --canvas:#F6F4EF;--surface:#FFFFFF;--surface-subtle:#EFECE5;--surface-header:#F9F8F5;--surface-hover:#EAE6DD;--surface-row:#FAF9F6;
  --border-subtle:#E6E2D8;--border-strong:#CFC9BC;
  --ink-primary:#181816;--ink-secondary:#57554E;--ink-muted:#8C887E;
  --accent-primary:#165B46;--accent-hover:#114736;--accent-soft:#E7F1ED;--accent-fg:#FFFFFF;
  --ok:#1A7A52;--ok-bg:#E9F5EF;--ok-bd:rgba(26,122,82,.22);
  --warn:#A6630B;--warn-bg:#FDF3E3;--warn-bd:rgba(166,99,11,.24);
  --bad:#BD3528;--bad-bg:#FDECEB;--bad-bd:rgba(189,53,40,.24);
  --info:#295C82;--info-bg:#EAF2F8;--info-bd:rgba(41,92,130,.22);
  --camera-well:#1C1B18;
  --font-sans:'Inter','PingFang SC','Hiragino Sans GB','Microsoft YaHei',system-ui,sans-serif;
  --font-mono:'JetBrains Mono','Geist Mono','Cascadia Mono','Consolas',ui-monospace,monospace;
  --r-sm:4px;--r-md:6px;--r-lg:8px;
  --motion:120ms cubic-bezier(0.2,0,0,1);
}
[data-theme='dark']{
  color-scheme:dark;
  --canvas:#141412;--surface:#1C1B18;--surface-subtle:#24231F;--surface-header:#21201C;--surface-hover:#2C2B26;--surface-row:#25241F;
  --border-subtle:#2E2D28;--border-strong:#45433C;
  --ink-primary:#F2F0E9;--ink-secondary:#A6A298;--ink-muted:#706D65;
  --accent-primary:#2F9E7A;--accent-hover:#3BB58D;--accent-soft:#172E26;--accent-fg:#0E1A15;
  --ok:#45B884;--ok-bg:#162820;--ok-bd:rgba(69,184,132,.28);
  --warn:#E09B3D;--warn-bg:#2A2115;--warn-bd:rgba(224,155,61,.28);
  --bad:#E6685C;--bad-bg:#2C1816;--bad-bd:rgba(230,104,92,.30);
  --info:#629FCA;--info-bg:#17242E;--info-bd:rgba(98,159,202,.28);
  --camera-well:#141412;
}
*,*::before,*::after{box-sizing:border-box}
html,body{margin:0;padding:0;background:var(--canvas);color:var(--ink-primary);font-family:var(--font-sans);font-size:14px;line-height:1.6;-webkit-font-smoothing:antialiased}
h1,h2,h3{margin:0;color:var(--ink-primary);font-weight:600;line-height:1.25;letter-spacing:-0.02em}
h1{font-size:16px}h2{font-size:15px}h3{font-size:13px}
button,input,select{font:inherit;color:inherit}
:focus-visible{outline:2px solid var(--accent-primary);outline-offset:2px}
.mono{font-family:var(--font-mono);font-variant-numeric:tabular-nums}
.num{font-family:var(--font-mono);font-variant-numeric:tabular-nums;text-align:right}
code{font-family:var(--font-mono);font-size:12px;background:var(--surface-subtle);color:var(--ink-primary);border:1px solid var(--border-subtle);border-radius:var(--r-sm);padding:1px 6px}

.topbar{position:sticky;top:0;z-index:20;height:48px;background:var(--surface);border-bottom:1px solid var(--border-subtle);padding:0 24px;display:flex;align-items:center;justify-content:space-between;gap:12px}
.topbar-left,.topbar-right{display:flex;align-items:center;gap:10px;flex-wrap:wrap;min-width:0}
.brand-mark{width:24px;height:24px;border-radius:var(--r-sm);background:var(--accent-primary);color:var(--accent-fg);display:grid;place-items:center;font-family:var(--font-mono);font-size:11px;font-weight:700;flex-shrink:0}
.wrap{max-width:1320px;margin:0 auto;padding:20px 24px 32px}
.subbar{display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap;margin-bottom:16px}
.subtabs{display:inline-flex;align-items:center;gap:2px;padding:2px;background:var(--surface-subtle);border:1px solid var(--border-subtle);border-radius:var(--r-md)}
.subtab{height:30px;padding:0 12px;border:1px solid transparent;border-radius:var(--r-sm);background:transparent;color:var(--ink-secondary);font-size:13px;font-weight:500;cursor:pointer;transition:background-color var(--motion),color var(--motion)}
.subtab:hover{color:var(--ink-primary);background:var(--surface-hover)}
.subtab.active{background:var(--surface);color:var(--ink-primary);border-color:var(--border-subtle);font-weight:600}

.panel{background:var(--surface);border:1px solid var(--border-subtle);border-radius:var(--r-lg);padding:16px 20px}
.panel-head{display:flex;align-items:center;justify-content:space-between;gap:12px;padding-bottom:12px;margin-bottom:14px;border-bottom:1px solid var(--border-subtle)}
.well{background:var(--surface-subtle);border:1px solid var(--border-subtle);border-radius:var(--r-md);padding:14px}
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
.grid-main{display:grid;grid-template-columns:1.15fr 1fr;gap:16px;align-items:start}
.grid-2{display:grid;grid-template-columns:1fr 1fr;gap:16px;align-items:start}
@media(max-width:960px){.grid-main,.grid-2{grid-template-columns:1fr}.topbar{height:auto;padding:10px 14px}.wrap{padding:16px 14px}}

.kpi-strip{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));background:var(--surface);border:1px solid var(--border-subtle);border-radius:var(--r-lg);margin-bottom:16px;overflow:hidden}
.kpi-cell{padding:14px 16px;border-right:1px solid var(--border-subtle)}
.kpi-cell:last-child{border-right:none}
.kpi-label{font-size:12px;font-weight:500;color:var(--ink-secondary)}
.kpi-val{margin-top:4px;font-family:var(--font-mono);font-variant-numeric:tabular-nums;font-size:24px;font-weight:600;line-height:1.2;color:var(--ink-primary)}

.badge{display:inline-flex;align-items:center;gap:6px;height:24px;padding:0 8px;border-radius:var(--r-sm);border:1px solid var(--border-subtle);background:var(--surface-subtle);color:var(--ink-secondary);font-size:12px;font-weight:500;white-space:nowrap}
.badge::before{content:'';width:6px;height:6px;border-radius:50%;background:var(--ink-secondary);flex-shrink:0}
.badge-accent{background:var(--accent-soft);border-color:rgba(22,91,70,.24);color:var(--accent-primary)}
.badge-accent::before{background:var(--accent-primary)}
.badge-ok{background:var(--ok-bg);border-color:var(--ok-bd);color:var(--ok)}
.badge-ok::before{background:var(--ok)}
.badge-warn{background:var(--warn-bg);border-color:var(--warn-bd);color:var(--warn)}
.badge-warn::before{background:var(--warn)}
.badge-bad{background:var(--bad-bg);border-color:var(--bad-bd);color:var(--bad)}
.badge-bad::before{background:var(--bad)}

.btn{display:inline-flex;align-items:center;justify-content:center;gap:6px;height:34px;padding:0 14px;border:1px solid var(--border-strong);border-radius:var(--r-md);background:var(--surface);color:var(--ink-primary);font-size:13px;font-weight:500;cursor:pointer;transition:background-color var(--motion),border-color var(--motion),color var(--motion);white-space:nowrap}
.btn:hover:not(:disabled){background:var(--surface-subtle)}
.btn:disabled{opacity:.45;cursor:not-allowed}
.btn-primary{background:var(--accent-primary);border-color:var(--accent-primary);color:var(--accent-fg);font-weight:600}
.btn-primary:hover:not(:disabled){background:var(--accent-hover);border-color:var(--accent-hover)}
.btn-ghost{background:transparent;border-color:transparent;color:var(--ink-secondary)}
.btn-ghost:hover:not(:disabled){background:var(--surface-subtle);color:var(--ink-primary)}
.btn-danger{background:var(--surface);border-color:var(--bad-bd);color:var(--bad)}
.btn-danger:hover:not(:disabled){background:var(--bad-bg)}
.btn-sm{height:28px;padding:0 10px;font-size:12px}

label{display:block;font-size:12px;font-weight:500;color:var(--ink-secondary);margin-bottom:5px}
input:not([type='file']),select{width:100%;height:34px;padding:0 10px;border:1px solid var(--border-strong);border-radius:var(--r-md);background:var(--surface);color:var(--ink-primary);font-size:13px;line-height:1.25;transition:border-color var(--motion),box-shadow var(--motion)}
select{appearance:none;-webkit-appearance:none;padding-right:28px;line-height:32px;cursor:pointer;background-image:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='12' height='12' viewBox='0 0 24 24' fill='none' stroke='%2357554E' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'%3E%3Cpath d='m6 9 6 6 6-6'/%3E%3C/svg%3E");background-repeat:no-repeat;background-position:right 10px center;background-size:12px 12px}
[data-theme='dark'] select{background-image:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='12' height='12' viewBox='0 0 24 24' fill='none' stroke='%23A6A298' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'%3E%3Cpath d='m6 9 6 6 6-6'/%3E%3C/svg%3E")}
input:not([type='file']):focus,select:focus{outline:none;border-color:var(--accent-primary);box-shadow:0 0 0 2px var(--accent-soft)}
input[type='file']{width:100%;padding:6px 8px;border:1px solid var(--border-strong);border-radius:var(--r-md);background:var(--surface);color:var(--ink-secondary);font-size:12px}

.fg{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.fg3{display:grid;grid-template-columns:repeat(3,1fr);gap:12px}
@media(max-width:560px){.fg,.fg3{grid-template-columns:1fr}}

.cam-frame{position:relative;background:var(--camera-well);border:1px solid var(--border-subtle);border-radius:var(--r-md);overflow:hidden;aspect-ratio:4/3;display:flex;align-items:center;justify-content:center;color:#A6A298}
.cam-frame img{width:100%;height:100%;object-fit:contain;display:block}
.cam-overlay{position:absolute;left:10px;right:10px;bottom:10px;background:rgba(20,20,18,.88);border:1px solid rgba(242,240,233,.14);color:#F2F0E9;padding:8px 12px;border-radius:var(--r-sm);font-size:13px;font-weight:500;display:flex;justify-content:space-between;align-items:center;gap:8px}

.table-wrap{border:1px solid var(--border-subtle);border-radius:var(--r-lg);overflow:auto;background:var(--surface)}
table{width:100%;border-collapse:collapse;font-size:13px}
thead th{height:38px;padding:0 12px;background:var(--surface-header);border-bottom:1px solid var(--border-subtle);color:var(--ink-secondary);font-size:12px;font-weight:500;text-align:left;white-space:nowrap}
tbody td{height:44px;padding:0 12px;border-bottom:1px solid var(--border-subtle);color:var(--ink-primary);vertical-align:middle}
tbody tr:last-child td{border-bottom:none}
tbody tr:hover{background:var(--surface-row)}

.login-wrap{min-height:100dvh;display:grid;place-items:center;padding:24px;background:var(--canvas)}
.login-card{width:100%;max-width:400px;background:var(--surface);border:1px solid var(--border-subtle);border-radius:var(--r-lg);padding:28px}
.login-head{padding-bottom:16px;margin-bottom:18px;border-bottom:1px solid var(--border-subtle)}
.hint{font-size:12px;color:var(--ink-secondary);margin-top:6px}
.msg{font-size:13px;font-weight:500;min-height:20px}
.hidden{display:none!important}
</style>
</head>
<body>
<div id="loginBox" class="login-wrap">
  <form class="login-card" onsubmit="doLogin(event)">
    <div class="login-head">
      <span class="badge badge-accent mono">FACESENTINEL · EDGE</span>
      <h1 style="font-size:20px;margin-top:10px">智能门禁边缘控制台</h1>
      <p class="hint" style="margin-top:4px">门卫执勤开门与管理员建档仿真统一入口</p>
    </div>
    <div style="margin-bottom:12px">
      <label for="u">账号</label>
      <input id="u" autocomplete="username" required placeholder="guard 或 admin">
    </div>
    <div style="margin-bottom:16px">
      <label for="p">密码</label>
      <input id="p" type="password" autocomplete="current-password" required placeholder="输入密码">
    </div>
    <button class="btn btn-primary" style="width:100%" type="submit">登录控制台</button>
    <div id="loginErr" class="msg" style="color:var(--bad);margin-top:10px"></div>
    <div class="well hint" style="margin-top:14px">
      <div><strong>门卫 (GUARD)</strong>：<code>guard</code> · <strong>管理员 (ADMIN)</strong>：<code>admin</code></div>
      <div style="margin-top:4px">初始密码由部署环境变量 <code>FACESENTINEL_WEB_ADMIN_PASS</code> / <code>FACESENTINEL_WEB_GUARD_PASS</code> 指定</div>
    </div>
  </form>
</div>
)HTML") + std::string(R"HTML(
<div id="appBox" class="hidden">
  <header class="topbar">
    <div class="topbar-left">
      <div class="brand-mark">FS</div>
      <h1>FaceSentinel 边缘控制台</h1>
      <span id="roleBadge" class="badge badge-accent"></span>
      <span id="pairBadge" class="badge mono"></span>
      <span id="dirBadge" class="badge mono"></span>
      <span id="doorBadge" class="badge"></span>
    </div>
    <div class="topbar-right">
      <span id="tempTxt" class="hint mono" style="margin:0"></span>
      <button id="themeBtn" class="btn btn-ghost btn-sm" type="button" onclick="toggleTheme()">暖墨暗色</button>
      <button class="btn btn-sm" type="button" onclick="logout()">退出登录</button>
    </div>
  </header>

  <main class="wrap">
    <div class="subbar">
      <div id="tabBar" class="subtabs">
        <button id="t-monitor" class="subtab active" type="button" onclick="switchTab('monitor')">实时监控与门禁执勤</button>
        <button id="t-enroll" class="subtab hidden" type="button" onclick="switchTab('enroll')">人脸录入与底库管理</button>
        <button id="t-admin" class="subtab hidden" type="button" onclick="switchTab('admin')">高级仿真与参数配置</button>
      </div>
      <div id="toast" class="msg"></div>
    </div>

    <section id="sec-monitor" class="grid-main">
      <div class="panel">
        <div class="panel-head">
          <h2>实时视觉监控</h2>
          <span id="camState" class="badge"></span>
        </div>
        <div class="cam-frame">
          <img id="camImg" alt="实时画面">
          <div id="camPlaceholder" class="hidden" style="padding:18px;text-align:center;font-size:13px"></div>
          <div class="cam-overlay">
            <span id="liveText">等待数据...</span>
            <span id="simText" class="mono" style="font-size:12px;color:#A6A298">--</span>
          </div>
        </div>

        <div class="well" style="margin-top:14px">
          <h3 style="margin-bottom:10px;color:var(--ink-secondary)">门卫值守操作（门卫 / 管理员）</h3>
          <div class="row">
            <button class="btn btn-primary" type="button" onclick="ctrl('/api/control/unlock',{duration_ms:3000})">远程开门 (3秒)</button>
            <button class="btn" type="button" onclick="ctrl('/api/control/lock',{})">立即上锁</button>
            <button class="btn" type="button" onclick="ctrl('/api/control/exit-button',{})">模拟出门按钮</button>
            <button id="dirBtn" class="btn" type="button" onclick="toggleDir()">切换进/出通道</button>
            <button class="btn" type="button" onclick="ctrl('/api/control/screen',{sleep:false})">唤醒屏幕</button>
            <button class="btn" type="button" onclick="ctrl('/api/control/screen',{sleep:true})">立即熄屏</button>
          </div>
        </div>
      </div>

      <div>
        <div class="kpi-strip">
          <div class="kpi-cell">
            <div class="kpi-label">授权底库</div>
            <div id="kpiPersons" class="kpi-val">0 人</div>
          </div>
          <div class="kpi-cell">
            <div class="kpi-label">今日识别</div>
            <div id="kpiToday" class="kpi-val" style="color:var(--accent-primary)">0 次</div>
          </div>
          <div class="kpi-cell">
            <div class="kpi-label">拦截假体</div>
            <div id="kpiSpoof" class="kpi-val" style="color:var(--bad)">0 次</div>
          </div>
        </div>

        <div class="panel" style="padding:0;overflow:hidden">
          <div class="panel-head" style="margin:0;padding:14px 16px">
            <h2>最近通行与拦截流水</h2>
            <span class="hint mono" style="margin:0">LATEST 25</span>
          </div>
          <div style="overflow:auto;max-height:400px">
            <table>
              <thead>
                <tr>
                  <th>人员</th>
                  <th>方向</th>
                  <th>事件</th>
                  <th>活体核验</th>
                  <th class="num">相似度</th>
                  <th>同步</th>
                </tr>
              </thead>
              <tbody id="logsBody"></tbody>
            </table>
          </div>
        </div>
      </div>
    </section>

    <section id="sec-enroll" class="grid-2 hidden">
      <form class="panel" onsubmit="submitEnroll(event)">
        <div class="panel-head">
          <h2>本机人脸建档（单机即可演示识别开门）</h2>
        </div>
        <div class="fg" style="margin-bottom:12px">
          <div><label for="epNo">学号 / 工号</label><input id="epNo" class="mono" placeholder="例如 2022001"></div>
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
        <div class="well" style="margin-bottom:14px">
          <label for="epFile">方式一：上传人脸照片（可选）</label>
          <input id="epFile" type="file" accept="image/*">
          <div class="hint">方式二：不选照片时，可直接点击下方「抓拍当前镜头录入」，人员正对摄像头即可一键建档。</div>
        </div>
        <div class="row">
          <button type="button" class="btn btn-primary" onclick="enrollFromCamera()">抓拍当前镜头录入</button>
          <button type="submit" class="btn">使用上传照片录入</button>
        </div>
      </form>

      <div class="panel" style="padding:0;overflow:hidden">
        <div class="panel-head" style="margin:0;padding:14px 16px">
          <h2>本地授权人员底库 (<span id="personCnt" class="mono">0</span>)</h2>
        </div>
        <div style="overflow:auto;max-height:440px">
          <table>
            <thead>
              <tr>
                <th>姓名</th>
                <th>学 / 工号</th>
                <th>身份</th>
                <th class="num">特征数</th>
                <th class="num">操作</th>
              </tr>
            </thead>
            <tbody id="personsBody"></tbody>
          </table>
        </div>
      </div>
    </section>

    <section id="sec-admin" class="grid-2 hidden">
      <div class="panel">
        <div class="panel-head">
          <h2>硬件仿真与算法参数</h2>
        </div>
        <div class="row" style="margin-bottom:14px">
          <button id="sensorBtn" class="btn" type="button" onclick="toggleSensor()">模拟门磁开/关</button>
          <button id="camToggleBtn" class="btn" type="button" onclick="toggleCamera()">启停摄像头</button>
          <button class="btn" type="button" onclick="ctrl('/api/control/reload-models',{})">重载 ONNX 模型</button>
        </div>
        <div class="well">
          <div class="fg3">
            <div><label>活体阈值</label><input id="cfgLive" class="mono" type="number" step="0.01" min="0.2" max="0.95"></div>
            <div><label>比对阈值</label><input id="cfgMatch" class="mono" type="number" step="0.01" min="0.2" max="0.85"></div>
            <div><label>冷却(秒)</label><input id="cfgCooldown" class="mono" type="number" min="1" max="60"></div>
            <div><label>推理上限 FPS</label><input id="cfgFps" class="mono" type="number" min="1" max="30"></div>
            <div><label>CPU 线程</label><input id="cfgThreads" class="mono" type="number" min="1" max="6"></div>
            <div><label>智能熄屏(秒,0关)</label><input id="cfgSleepSec" class="mono" type="number" min="0" max="300"></div>
          </div>
          <div class="row" style="margin-top:14px;justify-content:flex-end">
            <button class="btn btn-primary" type="button" onclick="saveConfig()">保存参数配置</button>
          </div>
        </div>
      </div>

      <div class="panel">
        <div class="panel-head">
          <h2>中心 Hub 对接与增量同步</h2>
        </div>
        <div id="pairInfo" class="well hint mono" style="margin:0 0 14px"></div>
        <div class="fg" style="margin-bottom:14px">
          <div><label>Hub HTTP 地址</label><input id="cfgHubUrl" class="mono" placeholder="http://192.168.x.x:8080"></div>
          <div><label>MQTT Broker</label><input id="cfgMqtt" class="mono" placeholder="tcp://192.168.x.x:1883"></div>
        </div>
        <div class="row">
          <button class="btn btn-primary" type="button" onclick="hubAction('save')">保存地址</button>
          <button class="btn" type="button" onclick="hubAction('pair')">申请配对码</button>
          <button class="btn" type="button" onclick="hubAction('sync')">立即同步</button>
          <button class="btn" type="button" onclick="hubAction('flush')">补传日志</button>
          <button class="btn btn-danger" type="button" onclick="hubAction('unpair')">解绑重置</button>
        </div>
      </div>
    </section>
  </main>
</div>
)HTML") + std::string(R"HTML(
<script>
let token = localStorage.getItem('fs_edge_token') || '';
let userRole = '';
let lastStats = {};
let timer = null;
let cfgDirty = false;
let currentTab = 'monitor';

function syncThemeBtn(){
  const dark = document.documentElement.getAttribute('data-theme') === 'dark';
  const b = document.getElementById('themeBtn');
  if(b) b.textContent = dark ? '纸感浅色' : '暖墨暗色';
}
function toggleTheme(){
  const dark = document.documentElement.getAttribute('data-theme') === 'dark';
  if(dark){
    document.documentElement.removeAttribute('data-theme');
    localStorage.setItem('fs_edge_theme','light');
  }else{
    document.documentElement.setAttribute('data-theme','dark');
    localStorage.setItem('fs_edge_theme','dark');
  }
  syncThemeBtn();
}
syncThemeBtn();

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
    document.getElementById('pairBadge').className = 'badge mono ' + (st.paired ? 'badge-ok' : 'badge-warn');
    document.getElementById('dirBadge').textContent = st.active_direction === 'OUT' ? '出门 OUT' : '进门 IN';
    document.getElementById('dirBadge').className = 'badge mono ' + (st.active_direction === 'OUT' ? 'badge-warn' : 'badge-accent');
    document.getElementById('doorBadge').textContent = st.door_status_text || (st.door_unlocked ? '已开锁' : '已上锁');
    document.getElementById('doorBadge').className = 'badge ' + (st.door_alarm_active ? 'badge-bad' : (st.door_unlocked ? 'badge-ok' : ''));
    document.getElementById('tempTxt').textContent = (st.cpu_temp_c != null ? st.cpu_temp_c.toFixed(1)+'°C' : '--') + ' · ' + (st.hub_online ? 'Hub在线' : '单机离线');
    document.getElementById('liveText').textContent = st.live_liveness_text || '等待识别';
    document.getElementById('simText').textContent = (st.live_similarity > 0 ? ('SIM ' + Number(st.live_similarity).toFixed(2)) : '--') + (st.inference_mode ? (' · ' + st.inference_mode) : '');
    document.getElementById('kpiPersons').textContent = (st.person_count ?? 0) + ' 人';
    document.getElementById('kpiToday').textContent = (st.today_access_count ?? 0) + ' 次';
    document.getElementById('kpiSpoof').textContent = (st.spoof_blocked_count ?? 0) + ' 次';

    const cs = document.getElementById('camState');
    const img = document.getElementById('camImg');
    const ph = document.getElementById('camPlaceholder');
    if(!st.camera_active){
      cs.textContent='摄像头已停止'; cs.className='badge badge-warn';
      img.classList.add('hidden'); img.src='';
      ph.textContent='摄像头已停止，请在管理页启动'; ph.classList.remove('hidden');
    }else if(st.screen_off){
      cs.textContent='智能熄屏待机'; cs.className='badge';
      img.classList.add('hidden'); img.src='';
      ph.textContent='设备已智能熄屏停止推理 · 点击“唤醒屏幕”或靠近摄像头恢复'; ph.classList.remove('hidden');
    }else{
      cs.textContent='实时采集中'; cs.className='badge badge-ok';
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
        `<tr><td style="font-weight:500">${esc(p.name)}</td><td class="mono">${esc(p.person_no||'-')}</td><td>${esc(p.person_type)}</td><td class="num">${esc(p.embedding_count)}</td><td class="num"><button class="btn btn-danger btn-sm" type="button" onclick="delPerson('${esc(p.person_uuid)}')">删除</button></td></tr>`
      ).join('') || '<tr><td colspan="5" class="hint" style="text-align:center">暂无本地底库，请先在左侧录入人脸</td></tr>';
    }

    const logs = await api('/api/logs?limit=25');
    document.getElementById('logsBody').innerHTML = logs.map(l=>
      `<tr><td style="font-weight:500">${esc(l.person_name)}</td><td class="mono">${esc(l.direction)}</td><td class="mono">${esc(l.event_type)}</td><td><span class="badge mono ${l.liveness_status==='REAL'?'badge-ok':'badge-bad'}">${esc(l.liveness_status)} ${Number(l.liveness_score||0).toFixed(2)}</span></td><td class="num">${Number(l.similarity_score||0).toFixed(2)}</td><td><span class="badge ${l.sync_state===1?'badge-ok':'badge-warn'}">${l.sync_state===1?'已同步':'待传'}</span></td></tr>`
    ).join('') || '<tr><td colspan="6" class="hint" style="text-align:center">暂无通行流水</td></tr>';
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
    showMsg('请先选择人脸照片，或点击“抓拍当前镜头录入”', true);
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
