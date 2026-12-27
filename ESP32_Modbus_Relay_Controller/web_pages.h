/*
 * web_pages.h — Embedded HTML/CSS/JS (no external CDN: works on the isolated AP network).
 */
#pragma once

static const char LOGIN_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<link rel="icon" type="image/png" href="/logo.png">
<title>Relay Controller - Login</title>
<style>
body{margin:0;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:#0f172a;color:#e2e8f0;
display:flex;align-items:center;justify-content:center;min-height:100vh}
form{background:#1e293b;padding:32px;border-radius:12px;width:300px;box-shadow:0 10px 30px #0006}
h1{font-size:20px;margin:0 0 20px}label{display:block;font-size:13px;color:#94a3b8;margin:12px 0 4px}
input{width:100%;box-sizing:border-box;padding:10px;border-radius:8px;border:1px solid #334155;background:#0f172a;color:#e2e8f0;font-size:15px}
button{margin-top:20px;width:100%;padding:11px;border:0;border-radius:8px;background:#2563eb;color:#fff;font-size:15px;cursor:pointer}
#err{color:#f87171;font-size:13px;min-height:18px;margin-top:12px}
.logo{display:block;margin:0 auto 18px;background:#fff;border-radius:10px;padding:10px 14px;width:132px;height:auto}
</style></head><body>
<form id="f"><img class="logo" src="/logo.png" alt="DEC"><h1>Relay Controller</h1>
<label>Username</label><input name="user" autocomplete="username" required autofocus>
<label>Password</label><input name="pass" type="password" autocomplete="current-password" required>
<button>Sign in</button><div id="err"></div></form>
<script>
document.getElementById('f').onsubmit=async e=>{e.preventDefault();
 const r=await fetch('/api/login',{method:'POST',body:new URLSearchParams(new FormData(e.target))});
 if(r.ok)location='/';else{const j=await r.json().catch(()=>({}));document.getElementById('err').textContent=j.error||'Login failed';}};
</script></body></html>)rawliteral";

static const char APP_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<link rel="icon" type="image/png" href="/logo.png">
<title>Relay Controller</title>
<style>
:root{--bg:#0f172a;--card:#1e293b;--line:#334155;--mut:#94a3b8;--txt:#e2e8f0;--on:#16a34a;--acc:#2563eb;--warn:#b45309;--bad:#dc2626}
*{box-sizing:border-box}body{margin:0;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--txt)}
header{background:var(--card);border-bottom:1px solid var(--line)}
.htop{display:flex;align-items:center;gap:14px;padding:12px 20px}
.hinfo{flex:1;min-width:0}
.hlogo{flex:none;height:54px;width:auto;background:#fff;border-radius:9px;padding:5px 7px}
.loc{font-size:26px;font-weight:700;letter-spacing:.3px}
.sub{color:var(--mut);font-size:13px;margin-top:2px}
.chips{display:flex;flex-wrap:wrap;gap:6px;padding:9px 20px;border-top:1px solid var(--line);background:#172033}
@media(max-width:560px){.htop{gap:10px;padding:10px 14px}.hlogo{height:44px;padding:4px 5px}.loc{font-size:22px}.chips{padding:8px 14px}}
.chip{font-size:12px;padding:3px 9px;border-radius:99px;background:var(--bg);border:1px solid var(--line);color:var(--mut)}
.chip.ok{color:#4ade80;border-color:#166534}.chip.bad{color:#f87171;border-color:#7f1d1d}
nav{display:flex;gap:4px;padding:0 20px;background:var(--card);border-bottom:1px solid var(--line);overflow-x:auto}
nav a{padding:11px 14px;color:var(--mut);text-decoration:none;border-bottom:2px solid transparent;cursor:pointer;white-space:nowrap}
nav a.act{color:var(--txt);border-color:var(--acc)}
main{padding:20px;max-width:1100px;margin:auto}
section{display:none}section.act{display:block}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:16px;margin-bottom:16px}
.card h2{font-size:16px;margin:0 0 12px;display:flex;justify-content:space-between;align-items:center}
.grid{display:grid;grid-template-columns:repeat(8,minmax(0,1fr));gap:8px}
@media(max-width:820px){.grid{grid-template-columns:repeat(4,minmax(0,1fr))}}
.relay{border:1px solid var(--line);background:var(--bg);color:var(--txt);border-radius:10px;padding:12px 10px;text-align:left;cursor:pointer;transition:.15s}
.relay .n{font-size:12px;color:var(--mut)}.relay .s{font-size:18px;font-weight:700;margin-top:4px}
.relay.on{background:#14532d;border-color:var(--on)}.relay.pend{opacity:.55}
.relay .nm{font-size:13px;margin-top:2px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
button.b{padding:8px 14px;border:0;border-radius:8px;background:var(--acc);color:#fff;cursor:pointer;font-size:14px}
button.b.sec{background:#475569}button.b.bad{background:var(--bad)}button.b.ok{background:var(--on)}
button.b:disabled{opacity:.5}#namesGrid input:disabled{opacity:.4;font-style:italic;cursor:not-allowed}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
.banner{background:var(--warn);padding:10px 14px;border-radius:8px;margin-bottom:16px}
#rbo{display:none;position:fixed;inset:0;z-index:99;background:var(--bg);align-items:center;justify-content:center;padding:20px}
#rbo .box{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:28px;max-width:380px;width:100%;text-align:center}
#rbo img{width:110px;background:#fff;border-radius:10px;padding:8px 10px}
#rbo h3{margin:18px 0 6px}#rbL{font-size:13px;margin-top:14px;color:var(--mut);line-height:1.6}#rbL a{color:#60a5fa}
.spin{width:34px;height:34px;margin:18px auto 0;border:4px solid var(--line);border-top-color:var(--acc);border-radius:50%;animation:sp 1s linear infinite}
@keyframes sp{to{transform:rotate(360deg)}}
label.f{display:block;font-size:13px;color:var(--mut);margin:10px 0 4px}
input,select{padding:8px;border-radius:8px;border:1px solid var(--line);background:var(--bg);color:var(--txt);font-size:14px}
input.w,select.w{width:100%}.two{display:grid;grid-template-columns:1fr 1fr;gap:0 16px}
@media(max-width:640px){.two{grid-template-columns:1fr}}
table{width:100%;border-collapse:collapse;font-size:14px}th,td{padding:6px 4px;border-bottom:1px solid var(--line);text-align:left}
th{color:var(--mut);font-weight:500}.days label{font-size:12px;margin-right:4px;white-space:nowrap}
.temp{font-family:monospace;font-size:20px;letter-spacing:1px;background:var(--bg);border:1px solid var(--line);
border-radius:8px;padding:6px 12px;user-select:all;display:inline-block;margin:6px 0}
.mlabel{display:none}
#usersTbl td.u-act{text-align:right;white-space:nowrap}#usersTbl .chip{white-space:nowrap}
#schedHead,#namesHead{flex-wrap:wrap;gap:8px}#schedHead>.row,#namesHead>.row{justify-content:flex-end;margin-left:auto}.mut code{overflow-wrap:anywhere}
/* Schedules on phones: each row becomes a card - controls, then days, then next run */
@media(max-width:700px){
 #schedTbl thead{display:none}
 #schedTbl,#schedTbl tbody{display:block}
 #schedTbl tr{display:flex;flex-wrap:wrap;align-items:center;gap:8px 10px;padding:10px;margin-top:10px;
  border:1px solid var(--line);border-radius:10px}
 #schedTbl td{border:0;padding:0}
 #schedTbl td.c-rel{flex:1 1 120px;min-width:0}
 #schedTbl td.c-rel select{width:100%}
 #schedTbl td.c-del{margin-left:auto}
 #schedTbl td.c-days{order:6;flex-basis:100%;display:flex;flex-wrap:wrap;gap:6px}
 #schedTbl td.c-days label{margin:0;padding:5px 8px;border:1px solid var(--line);border-radius:8px;font-size:13px}
 #schedTbl td.c-next{order:7;flex-basis:100%}
 #schedTbl td.c-next::before{content:'Next run: '}
 #schedTbl .mlabel{display:inline;margin-left:4px;font-size:13px}
 #schedTbl td[colspan]{flex-basis:100%}
 /* Users: name + role on top, buttons on their own line */
 #usersTbl thead{display:none}
 #usersTbl,#usersTbl tbody{display:block}
 #usersTbl tr{display:flex;flex-wrap:wrap;align-items:center;gap:6px 10px;padding:10px 0;border-bottom:1px solid var(--line)}
 #usersTbl td{border:0;padding:0}
 #usersTbl td.u-name{flex:1 1 auto;min-width:0;overflow-wrap:anywhere}
 #usersTbl .mlabel{display:inline;color:var(--mut)}
 #usersTbl td.u-act{flex-basis:100%;display:flex;flex-wrap:wrap;gap:8px;justify-content:flex-end}
 #usersTbl td.u-act:empty{display:none}
}
.mut{color:var(--mut);font-size:13px}.msg{min-height:20px;margin-top:8px;font-size:14px}.msg:empty{display:none}
pre{background:var(--bg);padding:10px;border-radius:8px;white-space:pre-wrap;font-size:13px}
.net{display:flex;justify-content:space-between;align-items:center;width:100%;padding:8px 10px;margin-top:4px;
border:1px solid var(--line);border-radius:8px;background:var(--bg);color:var(--txt);cursor:pointer;font-size:14px;text-align:left}
.net:hover{border-color:var(--acc)}.net.sel{border-color:var(--on);background:#14532d}
.net .bars{font-family:monospace;letter-spacing:-2px;margin-right:8px;color:#4ade80}.net .meta{color:var(--mut);font-size:12px;white-space:nowrap}
#wifiList{max-height:260px;overflow-y:auto;margin-top:6px}
.adm{display:none}body.admin .adm{display:block}body.admin a.adm{display:inline-block}
</style></head><body>
<header>
 <div class="htop">
  <img class="hlogo" src="/logo.png" alt="DEC">
  <div class="hinfo">
   <div class="loc" id="hLoc">&nbsp;</div>
   <div class="sub" id="hSub"></div>
  </div>
 </div>
 <div class="chips" id="chips"></div>
</header>
<nav>
 <a data-t="dash" class="act">Dashboard</a><a data-t="sched">Schedules</a>
 <a data-t="cfg" class="adm">Config</a><a data-t="users" class="adm">Users</a><a data-t="acct">Account</a>
</nav>
<main>
<div class="banner" id="mqWarn" style="display:none;background:#7f1d1d"></div>

<!-- DASHBOARD -->
<section id="dash" class="act">
 <div class="card"><h2>All relays <span class="row">
  <button class="b ok" onclick="allRelays('on')">All ON</button>
  <button class="b sec" onclick="allRelays('off')">All OFF</button></span></h2>
  <div class="mut">All ON / All OFF switch one relay every 0.5 s, and only on boards that are online. Offline boards are skipped.</div>
  <div class="mut" id="restoreMsg"></div></div>
 <div id="modules"></div>
</section>

<!-- SCHEDULES -->
<section id="sched">
 <div class="card"><h2 id="schedHead">Schedules <span class="row"><button class="b sec" onclick="csvDownload()" title="Save the schedules below as a CSV file">&#8595; CSV</button>
  <span class="row adm" style="display:none" id="schedBtns"><button class="b sec" onclick="$('csvFile').click()" title="Load schedules from a CSV file">&#8593; CSV</button>
  <button class="b sec" onclick="addSched()">+ Add</button><button class="b" onclick="saveSched()">Save</button></span></span></h2>
  <input type="file" id="csvFile" accept=".csv,text/csv,text/plain" style="display:none" onchange="csvUpload(this)">
  <div id="schedInfo"></div>
  <div class="banner" id="schedDirty" style="display:none;margin:0 0 8px">Unsaved changes - click <b>Save</b> or they won't run.</div>
  <table id="schedTbl"><thead><tr><th>On</th><th>Relay</th><th>Time</th><th>Action</th><th>Days</th><th>Next run</th><th></th></tr></thead>
  <tbody id="schedBody"></tbody></table><div class="msg" id="schedMsg"></div></div>
</section>

<!-- CONFIG (admin) -->
<section id="cfg">
 <form class="card" id="cfgForm"><h2>Device configuration <button class="b">Save &amp; reboot</button></h2>
  <div class="two">
   <div><label class="f">Physical location (display + heartbeat only)</label><input class="w" name="location" placeholder="Basement-Panel-A"></div>
   <div><label class="f">Device name (display)</label><input class="w" name="deviceName"></div>
   <div><label class="f">Device ID (MQTT namespace + http://ID.local) — a-z 0-9 -</label><input class="w" name="deviceId">
    <div class="mut" id="defId"></div></div>
   <div><label class="f">Restore relay states at power-up (0.5 s stagger)</label>
    <select name="restore"><option value="1">Yes</option><option value="0">No (all OFF)</option></select></div>
  </div>
  <h2 style="margin-top:18px">WiFi</h2>
  <div class="two">
   <div><label class="f">Station SSID — type it, or pick from a scan</label>
    <div class="row" style="flex-wrap:nowrap"><input class="w" name="ssid" style="flex:1" autocomplete="off">
     <button type="button" class="b sec" id="scanBtn" onclick="wifiScan()">&#128246; Scan</button></div>
    <div id="wifiList"></div></div>
   <div><label class="f">Station password <span id="wpSet"></span></label><input class="w" name="wifiPass" type="password" placeholder="leave blank to keep">
    <label class="mut"><input type="checkbox" name="clearWifiPass" value="1"> clear</label></div>
   <div><label class="f">AP password (SSID = MAC, min 8 chars)</label><input class="w" name="apPass" type="password" placeholder="leave blank to keep"></div>
   <div><label class="f">Disable AP 5 min after boot (only when STA connected)</label>
    <select name="apAutoOff"><option value="1">Yes</option><option value="0">No, keep AP+STA</option></select></div>
  </div>
  <h2 style="margin-top:18px">Network</h2>
  <div class="two">
   <div style="grid-column:1/-1"><label class="f">Current</label><div id="ipCur" class="mut"></div></div>
   <div><label class="f">IP addressing</label>
    <select name="ipMode" onchange="ipShow()"><option value="dhcp">DHCP (automatic)</option><option value="static">Static</option></select></div>
   <div id="ipCopyBox" style="display:none"><label class="f">&nbsp;</label>
    <button type="button" class="b sec" onclick="ipCopy()">Copy current settings</button></div>
  </div>
  <div class="two" id="ipStatic" style="display:none">
   <div><label class="f">IP address</label><input class="w" name="ipAddr" placeholder="192.168.1.50" inputmode="decimal"></div>
   <div><label class="f">Subnet mask</label><input class="w" name="ipMask" placeholder="255.255.255.0" inputmode="decimal"></div>
   <div><label class="f">Gateway</label><input class="w" name="ipGw" placeholder="192.168.1.1" inputmode="decimal"></div>
   <div><label class="f">DNS 1 (blank = gateway)</label><input class="w" name="ipDns1" placeholder="192.168.1.1" inputmode="decimal"></div>
   <div><label class="f">DNS 2 (optional)</label><input class="w" name="ipDns2" placeholder="8.8.8.8" inputmode="decimal"></div>
   <div class="mut" style="grid-column:1/-1">Pick an address outside your router's DHCP range (or reserve it in the router).
    After saving, the device reboots and is reachable at the new address. If it can't be reached, connect to its own
    WiFi (SSID = MAC) at http://192.168.4.1 within 5 minutes of power-up and fix the settings.</div>
  </div>
  <div class="msg" id="ipMsg"></div>
  <h2 style="margin-top:18px">MQTT</h2>
  <div class="two">
   <div style="grid-column:1/-1"><label class="f">Status</label><div id="mqStat" class="mut"></div></div>
   <div><label class="f">Enabled</label><select name="mqttEn"><option value="1">Yes</option><option value="0">No</option></select></div>
   <div><label class="f">Broker host / IP (the broker computer's LAN address, not localhost)</label><input class="w" name="mqttHost" placeholder="e.g. 192.168.1.50"></div>
   <div><label class="f">Port</label><input class="w" name="mqttPort" type="number" min="1" max="65535"></div>
   <div><label class="f">Username</label><input class="w" name="mqttUser"></div>
   <div><label class="f">Password <span id="mpSet"></span></label><input class="w" name="mqttPass" type="password" placeholder="leave blank to keep">
    <label class="mut"><input type="checkbox" name="clearMqttPass" value="1"> clear</label></div>
  </div>
  <h2 style="margin-top:18px">Time</h2>
  <div class="two">
   <div><label class="f">Timezone</label><select class="w" id="tzSel" onchange="tzPick()"></select>
    <input class="w" name="tz" id="tzCustom" placeholder="POSIX TZ string, e.g. PHT-8" style="display:none;margin-top:6px">
    <div class="mut" id="tzHint"></div></div>
   <div><label class="f">NTP server (optional)</label><input class="w" name="ntp" placeholder="pool.ntp.org"></div>
   <div><label class="f">MQTT server-time topic (blank = off)</label><input class="w" name="timeTopic" placeholder="server_data/timeSync"></div>
  </div>
  <div class="msg" id="cfgMsg"></div>
 </form>

 <form class="card" id="boardsForm"><h2>Relay boards <button class="b">Save boards</button></h2>
  <div class="row" id="modEnBox"></div><div class="msg" id="boardsMsg"></div></form>

 <form class="card" id="namesForm"><h2 id="namesHead">Relay names <span class="row">
  <button type="button" class="b sec" onclick="namesCsvDownload()" title="Save the names below as a CSV file">&#8595; CSV</button>
  <button type="button" class="b sec" onclick="$('namesFile').click()" title="Load names from a CSV file">&#8593; CSV</button>
  <button class="b">Save names</button></span></h2>
  <input type="file" id="namesFile" accept=".csv,text/csv,text/plain" style="display:none" onchange="namesCsvUpload(this)">
  <div class="grid" id="namesGrid"></div><div class="msg" id="namesMsg"></div></form>

 <div class="card"><h2>Modbus address assignment</h2>
  <div class="row">
   <button class="b sec" onclick="mb('read')">Read address</button>
   <span id="mbIds" class="row"></span>
   <input id="mbCustom" type="number" min="1" max="247" style="width:80px" placeholder="ID"><button class="b sec" onclick="mbSet(+mbCustom.value)">Set</button>
   <button class="b sec" onclick="mb('scan')">Scan 1-8</button></div>
  <pre id="mbOut">Idle</pre></div>

 <div class="card"><h2>System</h2><div class="row">
  <button class="b sec" onclick="sys('reboot')">Reboot</button>
  <button class="b bad" onclick="sys('factory-reset')">Factory reset</button></div>
  <div class="mut" style="margin-top:8px">Factory reset erases WiFi, MQTT, schedules, users (back to admin/admin) and saved relay states.</div></div>
</section>

<!-- USERS (admin) -->
<section id="users">
 <div class="card"><h2>Users</h2>
  <table id="usersTbl"><thead><tr><th>User</th><th>Role</th><th></th></tr></thead><tbody id="usersBody"></tbody></table>
  <div class="msg" id="usersMsg"></div><div id="tempBox"></div>
  <div class="mut" style="margin-top:6px"><b>Reset</b> gives the user a random temporary password, shown once here.
   They can change it on their Account tab. To change your own password, use Account.</div></div>
 <form class="card" id="addUser"><h2>Add / update user <button class="b">Save</button></h2>
  <div class="row"><input name="user" placeholder="username" required>
  <input name="pass" type="password" placeholder="password (min 6)">
  <select name="role"><option value="user">User (control only)</option><option value="admin">Admin (full)</option></select></div>
  <div class="mut" style="margin-top:6px">New user: enter a username, an initial password and a role; they can change the password on their Account tab.
   Existing user: leave the password empty to change only the role.</div></form>
</section>

<!-- ACCOUNT -->
<section id="acct">
 <form class="card" id="pwForm"><h2>Change my password <button class="b">Change</button></h2>
  <div class="row"><input name="old" type="password" placeholder="current password" autocomplete="current-password" required>
  <input name="new" type="password" placeholder="new password (min 6)" autocomplete="new-password" minlength="6" required>
  <input name="confirm" type="password" placeholder="new password again" autocomplete="new-password" required></div>
  <div class="msg" id="pwMsg"></div></form>
 <div class="card"><h2>Session</h2><div class="row"><span class="mut" id="whoami"></span>
  <button class="b sec" onclick="syncTime(true)">Sync device time from this browser</button>
  <button class="b bad" onclick="logout()">Log out</button></div><div class="msg" id="timeMsg"></div></div>
</section>
</main>
<div id="rbo"><div class="box"><img src="/logo.png" alt="DEC"><div class="spin"></div>
 <h3 id="rbT">Rebooting</h3><div class="mut" id="rbS"></div><div id="rbL"></div></div></div>
<script>
const $=id=>document.getElementById(id);
const esc=s=>String(s??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
let S=null, pending={}, isAdmin=false, sched=[], REBOOT=false;
const DAYS=['Su','Mo','Tu','We','Th','Fr','Sa'];

async function api(path,data){
  if(REBOOT)throw 0;                                   // device is rebooting: stop all requests
  const opt=data?{method:'POST',body:new URLSearchParams(data)}:{};
  const r=await fetch(path,opt);
  if(r.status===401){location='/login';throw 0;}
  const j=await r.json().catch(()=>({}));
  if(!r.ok)throw new Error(j.error||('HTTP '+r.status));
  return j;
}
function msg(id,t,bad){const e=$(id);e.textContent=t;e.style.color=bad?'#f87171':'#4ade80';}

// ---------- tabs ----------
document.querySelectorAll('nav a').forEach(a=>a.onclick=()=>{
  document.querySelectorAll('nav a,section').forEach(x=>x.classList.remove('act'));
  a.classList.add('act');$(a.dataset.t).classList.add('act');
  if(a.dataset.t==='sched')loadSched();
  if(a.dataset.t==='cfg')loadCfg();
  if(a.dataset.t==='users')loadUsers();
});

// ---------- dashboard ----------
function fmtUp(s){const d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60);return(d?d+'d ':'')+h+'h '+m+'m';}
const modEn=m=>!S.modEn||S.modEn[m]!==false;       // board enabled (connected) in Config
const relEn=i=>modEn(Math.floor(i/8));
function render(){
  $('hLoc').textContent=S.location||'(no location set)';
  $('hSub').textContent=`${S.name} · ${S.id} · http://${S.id}.local · MAC ${S.mac} · fw ${S.fw}`;
  const c=[];
  c.push(`<span class="chip ${S.timeValid?'ok':'bad'}">&#128337; ${esc(S.time)}</span>`);
  c.push(`<span class="chip ${S.ip?'ok':'bad'}">WiFi ${S.ip?esc(S.ip)+' '+S.rssi+' dBm':'not connected'}</span>`);
  if(S.ap)c.push(`<span class="chip">AP ${esc(S.mac)} active</span>`);
  c.push(`<span class="chip ${S.mqtt?'ok':(S.mqttEn?'bad':'')}" title="${esc(S.mqttStatus||'')}">MQTT ${S.mqtt?'connected':(S.mqttEn?'disconnected':'disabled')}</span>`);
  S.modules.forEach((o,i)=>{if(modEn(i))c.push(`<span class="chip ${o?'ok':'bad'}">Board ID ${i+1} ${o?'online':'offline'}</span>`);});
  c.push(`<span class="chip">up ${fmtUp(S.uptime)}</span>`);
  $('chips').innerHTML=c.join('');
  const mq=$('mqStat');if(mq){mq.textContent=S.mqttStatus||'';mq.style.color=S.mqtt?'#4ade80':(S.mqttEn?'#f87171':'');}
  const mw=$('mqWarn');if(mw){mw.style.display=S.mqttEn&&!S.mqtt&&!/^connecting/.test(S.mqttStatus||'')?'block':'none';mw.textContent='\u26A0 MQTT: '+(S.mqttStatus||'not connected')+'. Check Config → MQTT.';}
  $('restoreMsg').textContent=S.restoring?'Restoring / switching relays sequentially (0.5 s per relay)...':'';
  let h='';
  for(let m=0;m<S.modules.length;m++){
    if(!modEn(m))continue;
    h+=`<div class="card"><h2>Board ${m+1} (Modbus ID ${m+1}) <span class="chip ${S.modules[m]?'ok':'bad'}">${S.modules[m]?'online':'offline'}</span></h2><div class="grid">`;
    for(let c=0;c<8;c++){const i=m*8+c,on=S.relays[i];
      h+=`<button class="relay ${on?'on':''} ${pending[i]?'pend':''}" onclick="toggle(${i})">
        <div class="n">Relay ${i+1}</div><div class="nm">${esc(S.names[i]||'\u00a0')}</div><div class="s">${on?'ON':'OFF'}</div></button>`;}
    h+='</div></div>';
  }
  $('modules').innerHTML=h;
}
// Leave the page while the device reboots, then open the login page once it answers again.
// urls: where it may come back (same address, new Device ID .local name, new static IP...).
function rebootWait(title,urls,hint){
  REBOOT=true;urls=[...new Set(urls.filter(Boolean))];const t0=Date.now();
  $('rbT').textContent=title;$('rbL').innerHTML=hint||'';$('rbo').style.display='flex';
  const probe=u=>new Promise(res=>{const i=new Image();const to=setTimeout(()=>{i.onload=i.onerror=null;res(false);},3000);
    i.onload=()=>{clearTimeout(to);res(true);};i.onerror=()=>{clearTimeout(to);res(false);};i.src=u+'/logo.png?r='+Date.now();});
  const links=()=>urls.map(u=>`<a href="${esc(u)}/login">${esc(u.replace(/^https?:\/\//,''))}</a>`).join(' &middot; ');
  const tick=async()=>{
    const sec=Math.round((Date.now()-t0)/1000);$('rbS').textContent=`Waiting for the device to come back... ${sec} s`;
    if(sec>=6)for(const u of urls)if(await probe(u)){$('rbS').textContent='Back online. Opening the login page...';location.href=u+'/login';return;}
    if(sec>=60&&!hint)$('rbL').innerHTML=`Taking longer than usual. Try ${links()}, or join the device's WiFi (SSID = MAC) and open <a href="http://192.168.4.1/login">192.168.4.1</a>.`;
    setTimeout(tick,2000);};
  setTimeout(tick,1000);
}
async function refresh(){
  try{const s=await api('/api/state');S=s;isAdmin=s.role==='admin';
    document.body.classList.toggle('admin',isAdmin);$('schedBtns').style.display=isAdmin?'contents':'none';
    $('whoami').textContent=`Signed in as ${s.user} (${s.role})`;
    for(const k in pending)if(Date.now()-pending[k]>4000||S.relays[k]===pendingTarget[k])delete pending[k];
    render();
    if($('sched').classList.contains('act'))updateSchedInfo();}catch(e){}
}
let pendingTarget={};
async function toggle(i){pending[i]=Date.now();pendingTarget[i]=S.relays[i]?0:1;render();
  try{await api('/api/relay',{ch:i+1,state:'toggle'});setTimeout(refresh,300);}catch(e){alert(e.message);}}
async function allRelays(st){
  const on=st==='on',boards=S.modules.map((o,m)=>o?m:-1).filter(m=>m>=0);
  if(!boards.length)return alert('No relay board is online - nothing to switch.');
  let n=0;boards.forEach(m=>{for(let c=0;c<8;c++)if(!!S.relays[m*8+c]!==on)n++;});
  if(!n)return alert(`All relays on the online board(s) are already ${on?'ON':'OFF'}.`);
  const off=S.modules.map((o,m)=>o||!modEn(m)?'':`ID ${m+1}`).filter(x=>x);
  if(!confirm(`Switch ${n} relay(s) ${on?'ON':'OFF'} on board ID ${boards.map(m=>m+1).join(', ')}, one every 0.5 s (about ${Math.ceil((n-1)*0.5)} s)?`
     +(off.length?`\n\nOffline board(s) ${off.join(', ')} will be skipped.`:'')))return;
  try{await api('/api/all',{state:st});setTimeout(refresh,300);}catch(e){alert(e.message);}}
async function syncTime(show){try{const j=await api('/api/time',{epoch:Math.floor(Date.now()/1000)});
  if(show)msg('timeMsg','Device time '+j.result+': '+j.time);refresh();}catch(e){if(show)msg('timeMsg',e.message,1);}}

// ---------- schedules ----------
let schedDirty=false;
async function loadSched(){try{sched=await api('/api/schedules');schedDirty=false;drawSched();}catch(e){msg('schedMsg',e.message,1);}}
function dirty(){schedDirty=true;updateSchedInfo();}
function setS(k,f,v){sched[k][f]=v;dirty();}
function setT(k,v){const p=/^(\d{1,2}):(\d{2})/.exec(v||'');if(!p)return;sched[k].h=+p[1];sched[k].m=+p[2];dirty();}
const fmtOff=m=>'UTC'+(m<0?'-':'+')+String(Math.floor(Math.abs(m)/60)).padStart(2,'0')+':'+String(Math.abs(m)%60).padStart(2,'0');
const fmtDur=s=>{const d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60);return d?`${d} d ${h} h`:h?`${h} h ${m} min`:`${Math.max(m,1)} min`;};
// Device local time as a Date whose UTC fields are the device's local fields
function devLocal(){const m=/^(\d+)-(\d+)-(\d+) (\d+):(\d+):(\d+)/.exec(S&&S.time||'');return m?new Date(Date.UTC(+m[1],m[2]-1,+m[3],+m[4],+m[5],+m[6])):null;}
function nextRun(s,dl){
  if(!s.en)return 'disabled';if(!(s.d&127))return 'no days selected';if(!relEn(s.r-1))return 'board disabled in Config';
  for(let dd=0;dd<=7;dd++){const c=new Date(Date.UTC(dl.getUTCFullYear(),dl.getUTCMonth(),dl.getUTCDate()+dd,s.h,s.m,0));
    if(c<=dl||!(s.d&(1<<c.getUTCDay())))continue;
    return `${DAYS[c.getUTCDay()]} ${String(s.h).padStart(2,'0')}:${String(s.m).padStart(2,'0')} (in ${fmtDur((c-dl)/1000)})`;}
  return '-';
}
function updateSchedInfo(){
  if(!S)return;const I=$('schedInfo'),dl=devLocal();$('schedDirty').style.display=schedDirty?'block':'none';
  if(!S.timeValid||!dl){I.innerHTML='<div class="banner" style="background:#7f1d1d">&#9888; Device clock is not set - schedules will not run. '
    +'Open the Dashboard (it sets the clock from this browser), use Account &rarr; Sync time, or configure NTP / MQTT time.</div>';
    I.firstChild.style.margin='0 0 8px';
    sched.forEach((s,k)=>{const e=$('nx'+k);if(e)e.textContent='clock not set';});return;}
  const devOff=Math.round((dl.getTime()-S.epoch*1000)/60000),brOff=-new Date().getTimezoneOffset(),skew=S.epoch-Date.now()/1000;
  let h='';
  if(devOff!==brOff)h=`<div class="banner" style="margin:0 0 8px">&#9888; The device timezone is ${fmtOff(devOff)} but this browser is ${fmtOff(brOff)}, so schedules run at different clock times than you expect. Fix the timezone in Config (Philippines: PHT-8).</div>`;
  else if(Math.abs(skew)>90)h=`<div class="banner" style="margin:0 0 8px">&#9888; The device clock is ${Math.round(Math.abs(skew))} s ${skew>0?'ahead of':'behind'} this browser. Use Account &rarr; Sync time.</div>`;
  I.innerHTML=h;
  sched.forEach((s,k)=>{const e=$('nx'+k);if(e)e.textContent=nextRun(s,dl);});
}
function drawSched(){
  const dis=isAdmin?'':'disabled';
  $('schedBody').innerHTML=sched.map((s,k)=>{
    let rel='';for(let i=1;i<=S.relays.length;i++){if(!relEn(i-1)&&s.r!=i)continue;
      rel+=`<option value="${i}" ${s.r==i?'selected':''}>${i}${S&&S.names[i-1]?' - '+esc(S.names[i-1]):''}${relEn(i-1)?'':' (board disabled)'}</option>`;}
    const days=DAYS.map((d,b)=>`<label><input type="checkbox" ${dis} ${s.d&(1<<b)?'checked':''} onchange="setS(${k},'d',sched[${k}].d^${1<<b})">${d}</label>`).join('');
    const t=String(s.h).padStart(2,'0')+':'+String(s.m).padStart(2,'0');
    return `<tr><td class="c-en"><label><input type="checkbox" ${dis} ${s.en?'checked':''} onchange="setS(${k},'en',this.checked?1:0)"><span class="mlabel">On</span></label></td>
      <td class="c-rel"><select ${dis} onchange="setS(${k},'r',+this.value)">${rel}</select></td>
      <td class="c-time"><input type="time" ${dis} value="${t}" onchange="setT(${k},this.value)" oninput="setT(${k},this.value)"></td>
      <td class="c-act"><select ${dis} onchange="setS(${k},'a',+this.value)"><option value="1" ${s.a?'selected':''}>ON</option><option value="0" ${s.a?'':'selected'}>OFF</option></select></td>
      <td class="days c-days">${days}</td><td class="mut c-next" id="nx${k}"></td>
      <td class="c-del">${isAdmin?`<button class="b bad" onclick="sched.splice(${k},1);schedDirty=true;drawSched()">&times;</button>`:''}</td></tr>`;
  }).join('')||'<tr><td colspan="7" class="mut">No schedules</td></tr>';
  updateSchedInfo();
}
// ---------- schedules CSV ----------
const maxSched=()=>(S&&S.maxSched)||64;
function csvCell(v){v=String(v);return /[",;\r\n]/.test(v)?'"'+v.replace(/"/g,'""')+'"':v;}
function csvDownload(){
  const L=['enabled,relay,name,time,action,days'];
  for(const s of sched)L.push([s.en?1:0,s.r,S.names[s.r-1]||'',String(s.h).padStart(2,'0')+':'+String(s.m).padStart(2,'0'),
    s.a?'ON':'OFF',DAYS.filter((_,b)=>s.d&(1<<b)).join(' ')].map(csvCell).join(','));
  const day=(S.time||'').slice(0,10).replace(/-/g,'');
  const a=document.createElement('a');
  a.href=URL.createObjectURL(new Blob(['\ufeff'+L.join('\r\n')+'\r\n'],{type:'text/csv'}));
  a.download=`schedules-${S.id}${day?'-'+day:''}.csv`;document.body.appendChild(a);a.click();
  setTimeout(()=>{URL.revokeObjectURL(a.href);a.remove();},1000);
  msg('schedMsg',`Downloaded ${sched.length} schedule${sched.length===1?'':'s'}${schedDirty?' (including unsaved changes)':''}.`);
}
function csvParse(t){                       // RFC 4180-ish; also accepts ';' (Excel in some locales)
  t=t.replace(/^\ufeff/,'');
  const first=t.split(/\r?\n/,1)[0],sep=(first.split(';').length>first.split(',').length)?';':',';
  const rows=[];let row=[],f='',q=false;
  for(let i=0;i<t.length;i++){const c=t[i];
    if(q){if(c==='"'){if(t[i+1]==='"'){f+='"';i++;}else q=false;}else f+=c;}
    else if(c==='"')q=true;
    else if(c===sep){row.push(f);f='';}
    else if(c==='\n'||c==='\r'){if(c==='\r'&&t[i+1]==='\n')i++;row.push(f);rows.push(row);row=[];f='';}
    else f+=c;}
  if(f!==''||row.length){row.push(f);rows.push(row);}
  return rows;
}
function csvBool(v,def){v=v.trim().toLowerCase();if(v==='')return def;
  if(['1','on','yes','y','true','enabled','x'].includes(v))return 1;if(['0','off','no','n','false','disabled'].includes(v))return 0;return null;}
function csvTime(v){const m=v.trim().match(/^(\d{1,2})[:.](\d{2})(?:[:.]\d{2})?\s*([ap])?\.?m?\.?$/i);if(!m)return null;
  let h=+m[1];const mi=+m[2],ap=(m[3]||'').toLowerCase();
  if(ap){if(h<1||h>12)return null;h=h%12+(ap==='p'?12:0);}
  return h<=23&&mi<=59?[h,mi]:null;}
function csvDays(v){v=v.trim().toLowerCase();
  if(['daily','all','everyday','every day','*'].includes(v))return 127;if(v==='weekdays')return 62;if(v==='weekends')return 65;
  let d=0;for(const tok of v.split(/[^a-z]+/).filter(Boolean)){const b=DAYS.findIndex(x=>tok.startsWith(x.toLowerCase()));if(b<0)return null;d|=1<<b;}
  return d||null;}
function csvUpload(inp){
  const file=inp.files[0];inp.value='';if(!file)return;
  if(file.size>65536)return msg('schedMsg','That file is too big for a schedule list (max 64 KB).',1);
  const rd=new FileReader();
  rd.onload=()=>{
    const rows=csvParse(String(rd.result)).map((r,i)=>({r,line:i+1})).filter(x=>x.r.some(c=>c.trim()!==''));
    let col=null;                                                // no header: go by column count
    const byCount=n=>n>=6?{enabled:0,relay:1,time:3,action:4,days:5}:n===5?{enabled:0,relay:1,time:2,action:3,days:4}:{enabled:-1,relay:0,time:1,action:2,days:3};
    if(rows.length&&rows[0].r.some(c=>/relay/i.test(c))){        // header row: map columns by name
      const h=rows.shift().r.map(c=>c.trim().toLowerCase());
      const find=(...n)=>h.findIndex(c=>n.some(x=>c.startsWith(x)));
      col={enabled:find('en','on','active'),relay:find('relay','ch'),time:find('time'),action:find('action','state','cmd'),days:find('day')};
      if(col.relay<0||col.time<0||col.action<0||col.days<0)return msg('schedMsg','CSV header must have relay, time, action and days columns.',1);
    }
    const out=[],errs=[];
    for(const {r,line} of rows){
      const cc=col||byCount(r.length);
      const g=k=>cc[k]>=0&&cc[k]<r.length?r[cc[k]]:'';
      const rel=+g('relay').trim(),tm=csvTime(g('time')),act=csvBool(g('action'),null),en=csvBool(g('enabled'),1),d=csvDays(g('days'));
      const bad=[];
      if(!Number.isInteger(rel)||rel<1||rel>S.relays.length)bad.push(`relay "${g('relay')}" (1-${S.relays.length})`);
      if(!tm)bad.push(`time "${g('time')}" (HH:MM)`);
      if(act===null)bad.push(`action "${g('action')}" (ON/OFF)`);
      if(en===null)bad.push(`enabled "${g('enabled')}" (1/0)`);
      if(!d)bad.push(`days "${g('days')}" (e.g. Mo Tu We, Daily)`);
      if(bad.length)errs.push(`line ${line}: ${bad.join(', ')}`);
      else out.push({en,r:rel,h:tm[0],m:tm[1],a:act,d});
    }
    if(errs.length)return msg('schedMsg',`Not loaded - fix ${file.name}: `+errs.slice(0,3).join('; ')+(errs.length>3?` (+${errs.length-3} more)`:''),1);
    if(!out.length)return msg('schedMsg',`No schedule rows found in ${file.name}.`,1);
    if(out.length>maxSched())return msg('schedMsg',`${file.name} has ${out.length} rows; the device holds at most ${maxSched()}.`,1);
    if(!confirm(`Replace the ${sched.length} schedule${sched.length===1?'':'s'} on screen with ${out.length} from ${file.name}?\n\nNothing changes on the device until you click Save.`))return;
    sched=out;schedDirty=true;drawSched();
    msg('schedMsg',`Loaded ${out.length} row${out.length===1?'':'s'} from ${file.name} - check them, then click Save.`);
  };
  rd.onerror=()=>msg('schedMsg','Could not read the file.',1);
  rd.readAsText(file);
}
// ---------- network (DHCP / static) ----------
let ipCurrent={};
function ipShow(){const f=$('cfgForm'),st=f.ipMode.value==='static';
  $('ipStatic').style.display=st?'':'none';$('ipCopyBox').style.display=st&&ipCurrent.ip?'':'none';}
function ipCopy(){const f=$('cfgForm'),k=ipCurrent;f.ipAddr.value=k.ip||'';f.ipMask.value=k.mask||'';f.ipGw.value=k.gw||'';
  f.ipDns1.value=k.dns1||'';f.ipDns2.value=k.dns2||'';msg('ipMsg','Copied - change the IP address if you want a different one.');}
const ipNum=v=>{const m=String(v).trim().match(/^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/);
  if(!m||m.slice(1).some(x=>+x>255))return null;return((+m[1]<<24)>>>0)+(+m[2]<<16)+(+m[3]<<8)+(+m[4]);};
function ipCheck(){                        // same rules as the device; '' = OK
  const f=$('cfgForm');if(f.ipMode.value!=='static')return '';
  const i=ipNum(f.ipAddr.value),m=ipNum(f.ipMask.value),g=ipNum(f.ipGw.value);
  if(i===null)return 'Static IP: the IP address is not valid (e.g. 192.168.1.50)';
  if(m===null)return 'Static IP: the subnet mask is not valid (e.g. 255.255.255.0)';
  if(g===null)return 'Static IP: the gateway is not valid (e.g. 192.168.1.1)';
  for(const [n,l] of [['ipDns1','DNS 1'],['ipDns2','DNS 2']])if(f[n].value.trim()&&ipNum(f[n].value)===null)return `Static IP: ${l} is not valid`;
  const inv=(~m)>>>0;
  if(!m||((inv&(inv+1))>>>0)!==0||inv<3)return 'Static IP: the subnet mask is not valid (e.g. 255.255.255.0)';
  if(((i&m)>>>0)!==((g&m)>>>0))return 'Static IP: the gateway is not in the same subnet as the IP address';
  if(((i&inv)>>>0)===0||((i&inv)>>>0)===inv)return 'Static IP: the IP address is the network or broadcast address of the subnet';
  if(((g&inv)>>>0)===0||((g&inv)>>>0)===inv)return 'Static IP: the gateway is the network or broadcast address of the subnet';
  if(i===g)return 'Static IP: the IP address and the gateway must be different';
  const a=i>>>24;if(a===0||a===127||a>=224)return 'Static IP: the IP address is not usable';
  return '';
}

// ---------- relay boards + names ----------
const NOT_INST='Not Installed';           // shown for relays on boards that are not installed
// Rebuild the names grid. keep=true keeps unsaved edits in boxes that stay editable.
function drawNames(keep){
  const f=$('namesForm'),old={};
  if(keep)for(let i=1;i<=S.names.length;i++){const e=f['n'+i];if(e&&!e.disabled)old[i]=e.value;}
  $('namesGrid').innerHTML=S.names.map((n,i)=>relEn(i)
    ?`<input name="n${i+1}" maxlength="24" placeholder="Relay ${i+1}" value="${esc(i+1 in old?old[i+1]:n)}">`
    :`<input name="n${i+1}" value="${NOT_INST}" disabled title="Board ID ${Math.floor(i/8)+1} is not installed (Relay boards above)">`).join('');
}
$('boardsForm').onsubmit=async e=>{e.preventDefault();
  if(!e.target.querySelector('#modEnBox input:checked'))return msg('boardsMsg','Tick at least one relay board.',1);
  try{await api('/api/boards',Object.fromEntries(new FormData(e.target)));
    await new Promise(r=>setTimeout(r,400));await refresh();drawNames(true);if(sched.length)drawSched();
    msg('boardsMsg','Saved - applied now. Boards that were just ticked get their saved relay states back.');}
  catch(err){msg('boardsMsg',err.message,1);}};

// ---------- relay names CSV ----------
function namesCsvDownload(){
  const f=$('namesForm'),L=['relay,name'];
  for(let i=1;i<=S.relays.length;i++)L.push(i+','+csvCell(f['n'+i].value.trim()));
  const a=document.createElement('a');
  a.href=URL.createObjectURL(new Blob(['\ufeff'+L.join('\r\n')+'\r\n'],{type:'text/csv'}));
  a.download=`relay-names-${S.id}.csv`;document.body.appendChild(a);a.click();
  setTimeout(()=>{URL.revokeObjectURL(a.href);a.remove();},1000);
  msg('namesMsg',`Downloaded ${S.relays.length} relay names.`);
}
function namesCsvUpload(inp){
  const file=inp.files[0];inp.value='';if(!file)return;
  if(file.size>16384)return msg('namesMsg','That file is too big for a list of relay names (max 16 KB).',1);
  const rd=new FileReader();
  rd.onload=()=>{
    const rows=csvParse(String(rd.result)).map((r,i)=>({r,line:i+1})).filter(x=>x.r.some(c=>c.trim()!==''));
    let cr=0,cn=1;
    if(rows.length&&!/^\s*\d+\s*$/.test(rows[0].r[0]||'')){          // header row: find the columns by name
      const h=rows.shift().r.map(c=>c.trim().toLowerCase());
      cr=h.findIndex(c=>c.startsWith('relay')||c.startsWith('ch')||c==='no'||c==='#');cn=h.findIndex(c=>c.startsWith('name')||c.startsWith('label'));
      if(cr<0||cn<0)return msg('namesMsg','CSV header must have relay and name columns (or leave the header out: relay,name).',1);
    }
    const N=S.relays.length,set={},errs=[];
    for(const {r,line} of rows){
      const raw=(r[cr]||'').trim(),rel=+raw,name=(r[cn]||'').trim();
      if(!/^\d+(\.0+)?$/.test(raw)||rel<1||rel>N){errs.push(`line ${line}: relay "${raw}" (1-${N})`);continue;}
      if(rel in set){errs.push(`line ${line}: relay ${rel} listed twice`);continue;}
      if(name.length>24){errs.push(`line ${line}: name "${name}" is longer than 24 characters`);continue;}
      set[rel]=name;
    }
    if(errs.length)return msg('namesMsg',`Not loaded - fix ${file.name}: `+errs.slice(0,3).join('; ')+(errs.length>3?` (+${errs.length-3} more)`:''),1);
    const ks=Object.keys(set);if(!ks.length)return msg('namesMsg',`No relay names found in ${file.name}.`,1);
    const f=$('namesForm');let changed=0,skipped=0;
    for(const k of ks){const e=f['n'+k];if(e.disabled||set[k]===NOT_INST){skipped++;continue;}if(e.value!==set[k]){e.value=set[k];changed++;}}
    msg('namesMsg',`Loaded ${ks.length-skipped} name${ks.length-skipped===1?'':'s'} from ${file.name} (${changed} changed)`
      +(skipped?`, ${skipped} skipped (${NOT_INST})`:'')+' - click Save names to keep them.');
  };
  rd.onerror=()=>msg('namesMsg','Could not read the file.',1);
  rd.readAsText(file);
}
function addSched(){sched.push({en:1,r:1,h:7,m:0,a:1,d:127});schedDirty=true;drawSched();}
async function saveSched(){try{await api('/api/schedules',{data:JSON.stringify(sched)});await loadSched();
  const n=sched.filter(s=>s.en&&(s.d&127)).length;msg('schedMsg',`Saved - ${n} active entr${n===1?'y':'ies'}. Takes effect immediately.`);}
  catch(e){msg('schedMsg',e.message,1);}}

// ---------- config ----------
// Timezones as POSIX TZ strings (what the ESP32 uses); daylight-saving rules are built in.
const TZS=[
 ['Asia / Pacific',[['Philippines - Manila (UTC+8)','PHT-8'],['Singapore (UTC+8)','SGT-8'],['Malaysia - Kuala Lumpur (UTC+8)','MYT-8'],
  ['China - Beijing, Shanghai (UTC+8)','CST-8'],['Hong Kong (UTC+8)','HKT-8'],['Taiwan - Taipei (UTC+8)','CST-8'],['Australia - Perth (UTC+8)','AWST-8'],
  ['Indonesia - Jakarta (UTC+7)','WIB-7'],['Thailand, Vietnam (UTC+7)','ICT-7'],['Bangladesh - Dhaka (UTC+6)','BST-6'],['Nepal (UTC+5:45)','NPT-5:45'],
  ['India, Sri Lanka (UTC+5:30)','IST-5:30'],['Pakistan (UTC+5)','PKT-5'],['Japan - Tokyo (UTC+9)','JST-9'],['Korea - Seoul (UTC+9)','KST-9'],
  ['Australia - Darwin (UTC+9:30)','ACST-9:30'],['Australia - Adelaide (UTC+9:30, DST)','ACST-9:30ACDT,M10.1.0,M4.1.0/3'],
  ['Australia - Brisbane (UTC+10)','AEST-10'],['Australia - Sydney, Melbourne (UTC+10, DST)','AEST-10AEDT,M10.1.0,M4.1.0/3'],
  ['Guam (UTC+10)','ChST-10'],['New Zealand - Auckland (UTC+12, DST)','NZST-12NZDT,M9.5.0,M4.1.0/3']]],
 ['Middle East / Africa',[['UAE - Dubai (UTC+4)','GST-4'],['Iran - Tehran (UTC+3:30)','IRST-3:30'],['Saudi Arabia - Riyadh (UTC+3)','AST-3'],
  ['Turkey - Istanbul (UTC+3)','TRT-3'],['Kenya - Nairobi (UTC+3)','EAT-3'],['Egypt - Cairo (UTC+2, DST)','EET-2EEST,M4.5.5/0,M10.5.4/24'],
  ['South Africa (UTC+2)','SAST-2'],['Nigeria - Lagos (UTC+1)','WAT-1']]],
 ['Europe',[['UK - London (UTC+0, DST)','GMT0BST,M3.5.0/1,M10.5.0'],['Ireland - Dublin (UTC+0, DST)','GMT0IST,M3.5.0/1,M10.5.0'],
  ['Portugal - Lisbon (UTC+0, DST)','WET0WEST,M3.5.0/1,M10.5.0'],['Central Europe - Paris, Berlin, Rome (UTC+1, DST)','CET-1CEST,M3.5.0,M10.5.0/3'],
  ['Eastern Europe - Athens, Kyiv (UTC+2, DST)','EET-2EEST,M3.5.0/3,M10.5.0/4'],['Russia - Moscow (UTC+3)','MSK-3']]],
 ['Americas',[['US Eastern - New York (UTC-5, DST)','EST5EDT,M3.2.0,M11.1.0'],['US Central - Chicago (UTC-6, DST)','CST6CDT,M3.2.0,M11.1.0'],
  ['US Mountain - Denver (UTC-7, DST)','MST7MDT,M3.2.0,M11.1.0'],['US Arizona - Phoenix (UTC-7)','MST7'],['US Pacific - Los Angeles (UTC-8, DST)','PST8PDT,M3.2.0,M11.1.0'],
  ['US Alaska (UTC-9, DST)','AKST9AKDT,M3.2.0,M11.1.0'],['US Hawaii (UTC-10)','HST10'],['Canada Atlantic - Halifax (UTC-4, DST)','AST4ADT,M3.2.0,M11.1.0'],
  ['Canada Newfoundland (UTC-3:30, DST)','NST3:30NDT,M3.2.0,M11.1.0'],['Mexico - Mexico City (UTC-6)','CST6'],['Colombia, Peru (UTC-5)','COT5'],
  ['Brazil - Sao Paulo (UTC-3)','BRT3'],['Argentina - Buenos Aires (UTC-3)','ART3']]],
 ['Fixed UTC offset (no DST)',[['UTC (UTC+0)','UTC0']].concat(Array.from({length:26},(_,i)=>i-12).filter(h=>h).map(h=>[`UTC${h>0?'+':''}${h}`,`UTC${h>0?'-':'+'}${Math.abs(h)}`]))]];
function fillTz(){const S=$('tzSel');if(S.options.length)return;
  S.innerHTML=TZS.map(([g,l])=>`<optgroup label="${g}">`+l.map(([n,v])=>`<option value="${esc(v)}">${esc(n)}</option>`).join('')+'</optgroup>').join('')
   +'<option value="custom">Custom (type a POSIX TZ string)...</option>';}
function setTz(v){fillTz();const S=$('tzSel');S.value=v;if(S.selectedIndex<0||S.value!==v)S.value='custom';$('tzCustom').value=v;tzShow();}
function tzPick(){const S=$('tzSel');if(S.value!=='custom')$('tzCustom').value=S.value;tzShow();if(S.value==='custom')$('tzCustom').focus();}
function tzShow(){const c=$('tzSel').value==='custom';$('tzCustom').style.display=c?'':'none';
  $('tzHint').textContent=c?'e.g. PHT-8, UTC0, CET-1CEST,M3.5.0,M10.5.0/3 (sign is reversed: UTC+8 is written -8)':'';$('tzHint').style.display=c?'':'none';}
async function loadCfg(){try{const c=await api('/api/config');const f=$('cfgForm');
  for(const k of ['deviceId','deviceName','location','ssid','mqttHost','mqttPort','mqttUser','ntp','timeTopic'])f[k].value=c[k]??'';
  setTz(c.tz||'UTC0');
  $('modEnBox').innerHTML=(c.modEn||S.modules.map(()=>true)).map((on,m)=>`<label class="chip" style="padding:6px 10px;border-radius:8px">
    <input type="checkbox" name="mod${m+1}" value="1" ${on?'checked':''}> Board ID ${m+1} &middot; relays ${m*8+1}-${m*8+8}</label>`).join('');
  f.ipMode.value=c.ipMode||'dhcp';
  for(const k of ['ipAddr','ipMask','ipGw','ipDns1','ipDns2'])f[k].value=c[k]??'';
  if(!f.ipMask.value)f.ipMask.value='255.255.255.0';
  ipCurrent=c.ipCur||{};const k=ipCurrent;
  $('ipCur').textContent=k.ip?`${k.mode==='static'?'Static':'DHCP'}: IP ${k.ip} · mask ${k.mask} · gateway ${k.gw}`
    +(k.dns1?` · DNS ${k.dns1}${k.dns2?', '+k.dns2:''}`:''):'Not connected to WiFi';
  ipShow();
  f.restore.value=c.restore?'1':'0';f.apAutoOff.value=c.apAutoOff?'1':'0';f.mqttEn.value=c.mqttEn?'1':'0';
  f.wifiPass.value='';f.mqttPass.value='';f.apPass.value='';
  $('defId').textContent='Default: '+c.defaultId;$('wpSet').textContent=c.wifiPassSet?'(set)':'(not set)';$('mpSet').textContent=c.mqttPassSet?'(set)':'(not set)';
  const nb=S.modules.length;
  $('mbIds').innerHTML=S.modules.map((_,m)=>`<button class="b" onclick="mbSet(${m+1})">Set ID ${m+1}</button>`).join('');
  drawNames(false);
 }catch(e){msg('cfgMsg',e.message,1);}}
$('cfgForm').onsubmit=async e=>{e.preventDefault();
  const ipErr=ipCheck();if(ipErr){msg('ipMsg',ipErr,1);msg('cfgMsg',ipErr,1);return;}msg('ipMsg','');
  if(!confirm('Save configuration and reboot?'))return;
  const fd=new FormData(e.target);if(!fd.has('clearWifiPass'))fd.set('clearWifiPass','0');if(!fd.has('clearMqttPass'))fd.set('clearMqttPass','0');
  try{const j=await api('/api/config',Object.fromEntries(fd));
    rebootWait('Saved. Rebooting...',[location.origin,fd.get('ipMode')==='static'?'http://'+fd.get('ipAddr').trim():'','http://'+j.deviceId+'.local']);
  }catch(err){if(err)msg('cfgMsg',err.message,1);}};
$('namesForm').onsubmit=async e=>{e.preventDefault();try{await api('/api/names',Object.fromEntries(new FormData(e.target)));msg('namesMsg','Saved');refresh();}catch(err){msg('namesMsg',err.message,1);}};

// ---------- WiFi scan ----------
let wifiNets=[];
const bars=r=>r>=-55?'\u2582\u2584\u2586\u2588':r>=-67?'\u2582\u2584\u2586_':r>=-78?'\u2582\u2584__':'\u2582___';
async function wifiScan(){
  const L=$('wifiList'),B=$('scanBtn');
  B.disabled=true;L.innerHTML='<div class="mut">Scanning nearby networks (a few seconds)... If you are on the AP, the page may pause briefly.</div>';
  const fail=t=>{L.innerHTML=`<div class="msg" style="color:#f87171">${esc(t)}</div>`;B.disabled=false;};
  try{await api('/api/wifi/scan',{});}catch(e){return fail(e.message);}
  const t0=Date.now();
  const poll=async()=>{
    let j;try{j=await api('/api/wifi/scan');}catch(e){if(Date.now()-t0<20000)return setTimeout(poll,1000);return fail('Lost connection during scan - try again');}
    if(j.state==='scanning'&&Date.now()-t0<20000)return setTimeout(poll,800);
    B.disabled=false;
    if(j.state!=='done')return fail('Scan failed - try again');
    drawWifi(j.networks);
  };
  setTimeout(poll,1500);
}
function drawWifi(n){
  wifiNets=n;const cur=$('cfgForm').ssid.value;
  $('wifiList').innerHTML=n.length?n.map((w,i)=>`<button type="button" class="net ${w.ssid===cur?'sel':''}" onclick="pickWifi(${i})">
    <span><span class="bars">${bars(w.rssi)}</span>${esc(w.ssid)} ${w.open?'':'&#128274;'}</span>
    <span class="meta">${w.rssi} dBm · ch ${w.ch}${w.ssid===cur?' · selected':''}</span></button>`).join('')
   :'<div class="mut">No networks found. Hidden networks must be typed manually.</div>';
}
function pickWifi(i){
  const w=wifiNets[i],f=$('cfgForm');
  f.ssid.value=w.ssid;drawWifi(wifiNets);
  f.clearWifiPass.checked=!!w.open;   // open network: don't keep a previously saved password
  if(w.open){f.wifiPass.value='';f.wifiPass.placeholder='open network - no password';}
  else{f.wifiPass.placeholder='enter password for '+w.ssid;f.wifiPass.focus();}
}

let mbTimer=null;
async function mb(op,id){try{await api('/api/modbus',id?{op,id}:{op});pollMb();}catch(e){$('mbOut').textContent=e.message;}}
function mbSet(id){if(!(id>=1&&id<=247))return alert('ID 1..247');
  if(confirm(`Set address ${id} on the connected board?\nMake sure ONLY ONE board is connected to the bus.`))mb('set',id);}
async function pollMb(){clearTimeout(mbTimer);try{const j=await api('/api/modbus');$('mbOut').textContent=j.msg;if(j.busy)mbTimer=setTimeout(pollMb,700);}catch(e){}}
async function sys(what){const fr=what!=='reboot';if(!confirm(fr?'ERASE ALL SETTINGS and reboot?':'Reboot now?'))return;
  try{await api('/api/'+what,{});
    if(!fr)rebootWait('Rebooting...',[location.origin]);
    else rebootWait('Factory reset. Rebooting...',[location.origin,'http://192.168.4.1'],
      `WiFi settings were erased. Join the device's WiFi (SSID = MAC, password 12345678) and open <a href="http://192.168.4.1/login">192.168.4.1</a>. Sign in with admin / admin.`);
  }catch(e){if(e)alert(e.message);}}

// ---------- users ----------
async function loadUsers(){try{const u=await api('/api/users');
  const me=S&&S.user;
  $('usersBody').innerHTML=u.map(x=>`<tr><td class="u-name">${esc(x.user)}${x.user===me?' <span class="mut">(you)</span>':''}</td><td class="u-role"><span class="mlabel">Role: </span>${x.role}</td>
   <td class="u-act">${x.user===me?'':`<button class="b sec" onclick="resetPw('${esc(x.user)}')">Reset password</button>
   <button class="b bad" onclick="delUser('${esc(x.user)}')">Delete</button>`}</td></tr>`).join('');}catch(e){msg('usersMsg',e.message,1);}}
async function resetPw(u){
  if(!confirm(`Reset the password of ${u}?\n\nThey will be logged out and get a temporary password, which you then give to them.`))return;
  $('tempBox').innerHTML='';
  try{const j=await api('/api/users/reset',{user:u});msg('usersMsg','');
    $('tempBox').innerHTML=`<div class="banner" style="background:#14532d;margin-top:8px">Temporary password for <b>${esc(u)}</b>:<br>
      <span class="temp">${esc(j.tempPass)}</span><br>Give it to ${esc(u)} now - it is not shown again. They can change it on their Account tab.</div>`;
    loadUsers();}catch(e){msg('usersMsg',e.message,1);}}
async function delUser(u){if(!confirm('Delete user '+u+'?'))return;try{await api('/api/users/delete',{user:u});loadUsers();}catch(e){msg('usersMsg',e.message,1);}}
$('addUser').onsubmit=async e=>{e.preventDefault();try{await api('/api/users',Object.fromEntries(new FormData(e.target)));e.target.reset();msg('usersMsg','Saved');loadUsers();}catch(err){msg('usersMsg',err.message,1);}};

// ---------- account ----------
function pwMatch(){const f=$('pwForm');if(!f.confirm.value)return msg('pwMsg','');
  f.new.value===f.confirm.value?msg('pwMsg','Passwords match'):msg('pwMsg','The new passwords don\'t match',1);}
$('pwForm').new.oninput=pwMatch;$('pwForm').confirm.oninput=pwMatch;
$('pwForm').onsubmit=async e=>{e.preventDefault();const f=e.target;
  if(f.new.value!==f.confirm.value){msg('pwMsg','The new passwords don\'t match - type them again',1);f.confirm.focus();return;}
  try{await api('/api/password',Object.fromEntries(new FormData(f)));f.reset();msg('pwMsg','Password changed');refresh();}catch(err){msg('pwMsg',err.message,1);}};
async function logout(){await fetch('/api/logout',{method:'POST'});location='/login';}

refresh().then(()=>syncTime(false));   // browser clock -> device RTC (applied only if drift > 5 s)
setInterval(refresh,2000);
</script></body></html>)rawliteral";
