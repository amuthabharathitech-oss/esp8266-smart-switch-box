/*
  ESP8266 4-Channel Smart Switch Box  —  v2
  -----------------------------------------
  - Redesigned mobile web app (Switches + Device pages, icons, rename sheet)
  - Google Home (and Alexa) voice control through Sinric Pro
  - Names/icons stored on the board, so every phone sees the same setup
  - Relay states survive power cuts (EEPROM)
  - Falls back to its own hotspot if Wi-Fi is down, and keeps retrying
    your Wi-Fi in the background (so it recovers after a power cut)

  Board:     NodeMCU 1.0 (ESP-12E) / LOLIN(Wemos) D1 mini
  Libraries: ESP8266 board package + "SinricPro" (Library Manager; it pulls
             in WebSockets and ArduinoJson automatically)
*/

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include <EEPROM.h>
#include <SinricPro.h>
#include <SinricProSwitch.h>

// ================= USER SETTINGS =================
const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";

const char* AP_SSID  = "SwitchBox-Setup";   // fallback hotspot
const char* AP_PASS  = "12345678";          // min 8 chars
const char* HOSTNAME = "switchbox";         // http://switchbox.local

// ---- Google Home via Sinric Pro (https://sinric.pro) ----
// Leave APP_KEY as "YOUR_..." to run without Google Home.
// Leave a device ID as "" to keep that switch local-only
// (Sinric Pro's free plan covers 3 devices).
const char* SINRIC_APP_KEY    = "YOUR_APP_KEY";
const char* SINRIC_APP_SECRET = "YOUR_APP_SECRET";
const char* SINRIC_DEVICE_IDS[4] = {
  "",   // Switch 1  e.g. "65a1b2c3d4e5f60718293a4b"
  "",   // Switch 2
  "",   // Switch 3
  ""    // Switch 4
};

// Safe GPIOs (not used for boot). GPIO numbers work with ANY ESP8266 board setting:
//   GPIO5 = D1,  GPIO4 = D2,  GPIO14 = D5,  GPIO12 = D6  (NodeMCU / Wemos labels)
const uint8_t RELAY_PINS[4] = { 5, 4, 14, 12 };
const bool RELAY_ACTIVE_LOW = true;   // most relay modules are active-LOW
// =================================================

#define NAME_LEN 40
ESP8266WebServer server(80);
bool    relayState[4] = { false, false, false, false };
uint8_t iconIdx[4]    = { 0, 1, 2, 3 };
char    names[4][NAME_LEN + 1];
bool    apMode = false, sinricEnabled = false, sinricConnected = false;

// EEPROM layout: 0 magic | 1-4 states | 5-8 icons | 16.. names (41 bytes each)
const uint8_t EEPROM_MAGIC = 0xB6;

const char PAGE[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0b0d14">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<title>Switch Box</title>
<style>
:root{--bg:#0b0d14;--glass:rgba(255,255,255,.045);--line:rgba(255,255,255,.08);--text:#eef0f6;--mute:#8b91a3;--ok:#34d399;--bad:#f87171;--warn:#fbbf24}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent;margin:0}
html{background:var(--bg)}
body{font-family:-apple-system,"SF Pro Display",system-ui,"Segoe UI",Roboto,sans-serif;color:var(--text);min-height:100vh;
 background:radial-gradient(620px 420px at 0% -10%,rgba(124,92,255,.24),transparent 60%),
            radial-gradient(520px 420px at 110% 5%,rgba(0,190,255,.15),transparent 60%),var(--bg);
 background-attachment:fixed;padding:calc(env(safe-area-inset-top) + 22px) 18px calc(env(safe-area-inset-bottom) + 100px)}
.wrap{max-width:480px;margin:0 auto}
svg{fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round}
.head{display:flex;justify-content:space-between;align-items:flex-end;margin-bottom:20px}
.hello{color:var(--mute);font-size:14px}
h1{font-size:29px;font-weight:700;letter-spacing:-.6px;margin-top:2px}
.pill{display:flex;align-items:center;gap:7px;font-size:12.5px;padding:7px 12px;border-radius:999px;background:var(--glass);border:1px solid var(--line);color:var(--mute);white-space:nowrap}
.dot{width:7px;height:7px;border-radius:50%;background:var(--bad);box-shadow:0 0 0 3px rgba(248,113,113,.18);transition:.3s}
.dot.ok{background:var(--ok);box-shadow:0 0 0 3px rgba(52,211,153,.18)}
.dot.warn{background:var(--warn);box-shadow:0 0 0 3px rgba(251,191,36,.18)}
.hero{display:flex;align-items:center;gap:16px;padding:18px;border-radius:26px;margin-bottom:16px;border:1px solid var(--line);
 background:linear-gradient(135deg,rgba(124,92,255,.2),rgba(0,190,255,.07))}
.ring{width:66px;height:66px;flex:none;position:relative}
.ring svg{transform:rotate(-90deg);stroke-width:7}
.ring circle:last-child{transition:stroke-dashoffset .6s cubic-bezier(.3,1,.4,1)}
.ring b{position:absolute;inset:0;display:grid;place-items:center;font-size:19px}
.hero h2{font-size:17px;font-weight:600}
.hero p{color:var(--mute);font-size:13px;margin-top:4px;line-height:1.4}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.card{--c:#ffb547;position:relative;padding:16px;border-radius:26px;background:var(--glass);border:1px solid var(--line);min-height:172px;
 display:flex;flex-direction:column;cursor:pointer;user-select:none;overflow:hidden;transition:transform .12s,border-color .35s,background .35s}
.card:active{transform:scale(.965)}
.card::before{content:"";position:absolute;top:-70px;right:-70px;width:170px;height:170px;border-radius:50%;background:var(--c);filter:blur(55px);opacity:0;transition:opacity .45s;pointer-events:none}
.card.on{border-color:color-mix(in srgb,var(--c) 55%,transparent);background:color-mix(in srgb,var(--c) 9%,rgba(255,255,255,.03))}
.card.on::before{opacity:.38}
.ic{width:48px;height:48px;border-radius:16px;display:grid;place-items:center;background:rgba(255,255,255,.06);color:var(--mute);transition:.35s;position:relative}
.ic svg{width:25px;height:25px}
.card.on .ic{background:var(--c);color:#16120a;box-shadow:0 10px 26px -8px var(--c)}
.edit{position:absolute;top:12px;right:12px;width:34px;height:34px;border-radius:11px;border:0;background:transparent;color:var(--mute);display:grid;place-items:center;cursor:pointer}
.edit:active{background:rgba(255,255,255,.08)}
.edit svg{width:16px;height:16px}
.nm{font-size:16.5px;font-weight:600;margin-top:auto;padding-top:14px;position:relative;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.row{display:flex;justify-content:space-between;align-items:center;margin-top:5px;position:relative}
.st{font-size:13px;color:var(--mute);transition:color .3s}
.card.on .st{color:var(--c)}
.tg{width:46px;height:27px;border-radius:14px;background:rgba(255,255,255,.12);position:relative;transition:background .3s}
.tg::after{content:"";position:absolute;top:3px;left:3px;width:21px;height:21px;border-radius:50%;background:#fff;box-shadow:0 2px 6px rgba(0,0,0,.35);transition:left .3s cubic-bezier(.3,1.5,.5,1)}
.card.on .tg{background:var(--c)}
.card.on .tg::after{left:22px}
.card.busy .tg{opacity:.45}
.acts{display:grid;grid-template-columns:1fr 1fr;gap:12px;margin-top:12px}
.btn{font:inherit;font-weight:600;font-size:15px;padding:16px;border-radius:20px;border:1px solid var(--line);background:var(--glass);color:var(--text);
 display:flex;align-items:center;justify-content:center;gap:8px;cursor:pointer;transition:transform .1s}
.btn svg{width:18px;height:18px}
.btn.pri{background:linear-gradient(135deg,#7c5cff,#00a8ff);border-color:transparent;box-shadow:0 10px 28px -10px #7c5cff}
.btn:active{transform:scale(.97)}
.lbl{font-size:12px;color:var(--mute);text-transform:uppercase;letter-spacing:1.3px;margin:24px 6px 10px}
.list{border-radius:22px;background:var(--glass);border:1px solid var(--line);overflow:hidden}
.li{display:flex;justify-content:space-between;align-items:center;gap:12px;padding:15px 16px;font-size:15px}
.li+.li{border-top:1px solid var(--line)}
.li>span:last-child{color:var(--mute);text-align:right;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.bars{display:inline-flex;gap:2px;align-items:flex-end;height:14px;margin-left:8px;vertical-align:-1px}
.bars i{width:4px;border-radius:1px;background:rgba(255,255,255,.18)}
.bars i.f{background:var(--ok)}
.gh{display:flex;gap:14px;align-items:center;padding:18px;border-radius:26px;border:1px solid var(--line);
 background:linear-gradient(135deg,rgba(52,211,153,.12),rgba(0,190,255,.06))}
.gh .logo{width:50px;height:50px;border-radius:16px;background:rgba(255,255,255,.08);display:grid;place-items:center;flex:none;color:#fff}
.gh .logo svg{width:26px;height:26px}
.gh h3{font-size:16px;font-weight:600}
.gh p{color:var(--mute);font-size:13px;margin-top:3px;line-height:1.4}
.say{display:grid;gap:8px;margin-top:10px}
.say div{padding:13px 15px;border-radius:18px;background:var(--glass);border:1px solid var(--line);font-size:14.5px;display:flex;gap:10px;align-items:center}
.say svg{width:17px;height:17px;color:#7c9cff;flex:none}
nav{position:fixed;left:50%;transform:translateX(-50%);bottom:calc(env(safe-area-inset-bottom) + 16px);display:flex;gap:4px;padding:6px;border-radius:999px;z-index:5;
 background:rgba(22,25,38,.72);backdrop-filter:blur(20px) saturate(1.4);-webkit-backdrop-filter:blur(20px) saturate(1.4);border:1px solid var(--line);box-shadow:0 12px 34px rgba(0,0,0,.45)}
nav button{font:inherit;font-size:14px;font-weight:600;border:0;background:transparent;color:var(--mute);padding:11px 20px;border-radius:999px;display:flex;align-items:center;gap:8px;cursor:pointer;transition:.25s}
nav button svg{width:19px;height:19px}
nav button.act{background:rgba(255,255,255,.11);color:var(--text)}
.page{display:none}
.page.act{display:block;animation:fade .35s ease}
@keyframes fade{from{opacity:0;transform:translateY(8px)}}
.shade{position:fixed;inset:0;background:rgba(0,0,0,.55);opacity:0;pointer-events:none;transition:.3s;z-index:10}
.sheet{--c:#7c5cff;position:fixed;left:0;right:0;bottom:0;max-width:480px;margin:0 auto;background:#141725;border:1px solid var(--line);border-bottom:0;
 border-radius:30px 30px 0 0;padding:10px 20px calc(env(safe-area-inset-bottom) + 22px);transform:translateY(105%);transition:transform .35s cubic-bezier(.2,.9,.3,1);z-index:11}
body.sheet-open .shade{opacity:1;pointer-events:auto}
body.sheet-open .sheet{transform:none}
.grab{width:42px;height:5px;border-radius:3px;background:rgba(255,255,255,.2);margin:0 auto 18px}
.sheet h3{font-size:19px;margin-bottom:16px}
.sheet label{font-size:12px;color:var(--mute);text-transform:uppercase;letter-spacing:1.2px;display:block;margin:0 0 8px}
.sheet input{width:100%;font:inherit;font-size:16px;padding:15px;border-radius:16px;border:1px solid var(--line);background:rgba(255,255,255,.05);color:var(--text);outline:none;margin-bottom:18px}
.sheet input:focus{border-color:var(--c)}
.icons{display:grid;grid-template-columns:repeat(4,1fr);gap:10px;margin-bottom:22px}
.icons button{aspect-ratio:1;border-radius:18px;border:1px solid var(--line);background:rgba(255,255,255,.04);color:var(--mute);display:grid;place-items:center;cursor:pointer;transition:.2s}
.icons button svg{width:26px;height:26px}
.icons button.sel{border-color:var(--c);color:var(--c);background:color-mix(in srgb,var(--c) 14%,transparent)}
.toast{position:fixed;left:50%;top:calc(env(safe-area-inset-top) + 14px);transform:translate(-50%,-160%);padding:11px 16px;border-radius:14px;z-index:20;
 background:#2a1416;border:1px solid rgba(248,113,113,.35);color:#fecaca;font-size:14px;transition:transform .35s cubic-bezier(.2,.9,.3,1)}
.toast.show{transform:translate(-50%,0)}
</style>
</head>
<body>
<div class="wrap">
  <div class="head">
    <div><div class="hello" id="hello">Hello</div><h1>Switch Box</h1></div>
    <div class="pill"><span class="dot" id="dot"></span><span id="stat">Connecting</span></div>
  </div>

  <section class="page act" id="p-home">
    <div class="hero">
      <div class="ring"><svg viewBox="0 0 66 66" width="66" height="66"><circle cx="33" cy="33" r="28" stroke="rgba(255,255,255,.1)"/>
        <circle id="arc" cx="33" cy="33" r="28" stroke="url(#gr)" stroke-dasharray="175.9" stroke-dashoffset="175.9"/>
        <defs><linearGradient id="gr" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#7c5cff"/><stop offset="1" stop-color="#00c2ff"/></linearGradient></defs></svg>
        <b id="cnt">0</b></div>
      <div><h2 id="sum">Everything is off</h2><p id="sub">Tap a switch to turn it on</p></div>
    </div>
    <div class="grid" id="grid"></div>
    <div class="acts">
      <button class="btn pri" onclick="setAll(1)"><svg viewBox="0 0 24 24"><path d="M12 2v10M6.3 6.3a8 8 0 1 0 11.4 0"/></svg>All on</button>
      <button class="btn" onclick="setAll(0)"><svg viewBox="0 0 24 24"><path d="M18 6 6 18M6 6l12 12"/></svg>All off</button>
    </div>
  </section>

  <section class="page" id="p-dev">
    <div class="gh">
      <div class="logo"><svg viewBox="0 0 24 24"><rect x="9" y="2" width="6" height="12" rx="3"/><path d="M5 11a7 7 0 0 0 14 0M12 18v4"/></svg></div>
      <div><h3>Google Home</h3><p id="ghTxt">Checking…</p></div>
      <span class="dot" id="ghDot" style="margin-left:auto"></span>
    </div>
    <div class="lbl">Try saying</div>
    <div class="say" id="say"></div>
    <div class="lbl">Network</div>
    <div class="list">
      <div class="li"><span>Wi-Fi</span><span id="dSsid">–</span></div>
      <div class="li"><span>Signal</span><span id="dRssi">–</span></div>
      <div class="li"><span>IP address</span><span id="dIp">–</span></div>
      <div class="li"><span>Local address</span><span>switchbox.local</span></div>
    </div>
    <div class="lbl">Device</div>
    <div class="list">
      <div class="li"><span>Uptime</span><span id="dUp">–</span></div>
      <div class="li"><span>Channels on</span><span id="dOn">–</span></div>
      <div class="li"><span>Firmware</span><span>Switch Box v2</span></div>
    </div>
  </section>
</div>

<nav>
  <button class="act" data-p="p-home"><svg viewBox="0 0 24 24"><rect x="3" y="3" width="7.5" height="7.5" rx="2"/><rect x="13.5" y="3" width="7.5" height="7.5" rx="2"/><rect x="3" y="13.5" width="7.5" height="7.5" rx="2"/><rect x="13.5" y="13.5" width="7.5" height="7.5" rx="2"/></svg>Switches</button>
  <button data-p="p-dev"><svg viewBox="0 0 24 24"><path d="M2 8.8a15 15 0 0 1 20 0M5 12.5a10 10 0 0 1 14 0M8.5 16a5 5 0 0 1 7 0"/><circle cx="12" cy="19.5" r=".8"/></svg>Device</button>
</nav>

<div class="shade" onclick="closeSheet()"></div>
<div class="sheet" id="sheet">
  <div class="grab"></div>
  <h3 id="shT">Edit switch</h3>
  <label for="shName">Name</label>
  <input id="shName" maxlength="20" autocomplete="off" enterkeyhint="done">
  <label>Icon</label>
  <div class="icons" id="shIcons"></div>
  <button class="btn pri" style="width:100%" onclick="saveSheet()">Save</button>
</div>
<div class="toast" id="toast"></div>

<script>
const ICONS=[
 '<path d="M9 18h6M10 21.5h4M12 2.5a6.5 6.5 0 0 0-4.2 11.4c.8.8 1.2 1.6 1.2 2.6V17h6v-.5c0-1 .4-1.8 1.2-2.6A6.5 6.5 0 0 0 12 2.5z"/>',
 '<circle cx="12" cy="12" r="1.8"/><path d="M12 10.2C11 6 12 3 15 3c2.2 0 3 2.2 1.8 4S13.5 10 12 10.2zM13.8 12c4.2-1 7.2 0 7.2 3 0 2.2-2.2 3-4 1.8S14 13.5 13.8 12zM12 13.8c1 4.2 0 7.2-3 7.2-2.2 0-3-2.2-1.8-4s3.3-3 4.8-3.2zM10.2 12C6 13 3 12 3 9c0-2.2 2.2-3 4-1.8S10 10.5 10.2 12z"/>',
 '<path d="M9 2.5v5M15 2.5v5M6 7.5h12V12a6 6 0 0 1-12 0V7.5zM12 18v3.5"/>',
 '<path d="M12 2.8C9 7 6 10.4 6 14a6 6 0 0 0 12 0c0-3.6-3-7-6-11.2z"/><path d="M9.5 14.5a2.5 2.5 0 0 0 2.5 2.5"/>',
 '<rect x="2.5" y="4.5" width="19" height="13" rx="2.5"/><path d="M8 21h8M12 17.5V21"/>',
 '<path d="M12 2v20M3.3 7l17.4 10M3.3 17L20.7 7M9 3.5l3 2 3-2M9 20.5l3-2 3 2"/>',
 '<path d="M12 22a7 7 0 0 0 7-7c0-4.2-3-6.3-4-10.5-2 2-3 4.2-3 6.2-1-1-2-2.2-2-4.2C7 9.5 5 12 5 15a7 7 0 0 0 7 7z"/>',
 '<path d="M12 2.5v9M6.3 6.3a8 8 0 1 0 11.4 0"/>'];
const COLORS=['#ffb547','#4cc9f0','#a78bfa','#34d399'];
const PEN='<svg viewBox="0 0 24 24"><path d="M4 20h4L19 9a2.8 2.8 0 0 0-4-4L4 16v4zM13.5 6.5l4 4"/></svg>';
const svg=p=>'<svg viewBox="0 0 24 24">'+p+'</svg>';
const $=id=>document.getElementById(id);
const demo=location.protocol==='file:';
let S={s:[0,0,0,0],n:['Light','Fan','Socket','Pump'],i:[0,1,2,3],gh:2,ip:'192.168.1.50',rssi:-58,up:3725,ssid:'Home WiFi',ap:0};
let ver=0,polling=false,editing=-1,selIcon=0,toastT;

const grid=$('grid');
for(let k=0;k<4;k++){
  const c=document.createElement('div');c.className='card';c.id='c'+k;c.style.setProperty('--c',COLORS[k]);
  c.innerHTML='<div class="ic"></div><button class="edit" aria-label="Edit">'+PEN+'</button>'+
    '<div class="nm"></div><div class="row"><span class="st">Off</span><span class="tg"></span></div>';
  c.addEventListener('click',()=>toggle(k));
  c.querySelector('.edit').addEventListener('click',e=>{e.stopPropagation();openSheet(k);});
  grid.appendChild(c);
}
document.querySelectorAll('nav button').forEach(b=>b.onclick=()=>{
  document.querySelectorAll('nav button,.page').forEach(x=>x.classList.remove('act'));
  b.classList.add('act');$(b.dataset.p).classList.add('act');window.scrollTo(0,0);});

const h=new Date().getHours();
$('hello').textContent=h<5?'Good night':h<12?'Good morning':h<17?'Good afternoon':'Good evening';

function fmtUp(s){const d=Math.floor(s/86400),hh=Math.floor(s%86400/3600),m=Math.floor(s%3600/60);
  return (d?d+'d ':'')+(d||hh?hh+'h ':'')+m+'m';}
function render(){
  let on=0;const onNames=[];
  for(let k=0;k<4;k++){
    const c=$('c'+k),v=!!S.s[k];if(v){on++;onNames.push(S.n[k]);}
    c.classList.toggle('on',v);
    const ic=c.querySelector('.ic');if(ic.dataset.i!=S.i[k]){ic.innerHTML=svg(ICONS[S.i[k]]||ICONS[7]);ic.dataset.i=S.i[k];}
    c.querySelector('.nm').textContent=S.n[k];
    c.querySelector('.st').textContent=v?'On':'Off';
  }
  $('cnt').textContent=on;
  $('arc').style.strokeDashoffset=175.9*(1-on/4);
  $('sum').textContent=on===0?'Everything is off':on===4?'Everything is on':on+' of 4 switches on';
  $('sub').textContent=on?onNames.join(' · '):'Tap a switch to turn it on';
  $('dSsid').textContent=S.ap?'Hotspot: '+S.ssid:S.ssid;
  $('dIp').textContent=S.ip;$('dUp').textContent=fmtUp(S.up);$('dOn').textContent=on+' / 4';
  const q=S.ap?0:S.rssi>-60?4:S.rssi>-70?3:S.rssi>-80?2:1;
  $('dRssi').innerHTML=(S.ap?'Hotspot mode':['','Weak','Fair','Good','Excellent'][q]+' ('+S.rssi+' dBm)')+
    '<span class="bars">'+[5,8,11,14].map((hh,x)=>'<i style="height:'+hh+'px" class="'+(x<q?'f':'')+'"></i>').join('')+'</span>';
  const gh=[['Not set up — add your Sinric Pro keys in the sketch',''],['Set up, connecting to the cloud…','warn'],['Connected · voice control ready','ok']][S.gh];
  $('ghTxt').textContent=S.ap&&S.gh?'Waiting for home Wi-Fi…':gh[0];$('ghDot').className='dot '+gh[1];
  const say=['Hey Google, turn on the '+S.n[0],'Hey Google, turn off the '+S.n[1],'Hey Google, is the '+S.n[2]+' on?'];
  $('say').innerHTML='';say.forEach(t=>{const d=document.createElement('div');d.innerHTML=svg('<rect x="9" y="2" width="6" height="12" rx="3"/><path d="M5 11a7 7 0 0 0 14 0M12 18v4"/>');
    d.appendChild(document.createTextNode('“'+t+'”'));$('say').appendChild(d);});
}
function online(ok){$('dot').className='dot '+(ok?'ok':'');$('stat').textContent=demo?'Demo':ok?(S.ap?'Hotspot':'Online'):'Offline';}
function toast(m){$('toast').textContent=m;$('toast').classList.add('show');clearTimeout(toastT);toastT=setTimeout(()=>$('toast').classList.remove('show'),2600);}
async function api(p){const r=await fetch(p,{cache:'no-store'});if(!r.ok)throw 0;return r.json();}
async function act(path,local){
  ver++;if(navigator.vibrate)navigator.vibrate(12);
  if(demo){local();render();return true;}
  try{S=await api(path);render();online(true);return true;}
  catch(e){online(false);toast('Couldn’t reach the Switch Box');return false;}
}
async function toggle(k){const c=$('c'+k);c.classList.add('busy');
  await act('/toggle?ch='+k,()=>S.s[k]=S.s[k]?0:1);c.classList.remove('busy');}
function setAll(v){act('/all?on='+v,()=>S.s=S.s.map(()=>v));}
async function poll(){
  if(demo){S.up+=2;render();online(true);return;}
  if(polling)return;polling=true;const v=ver;
  try{const j=await api('/state');if(v===ver){S=j;render();}online(true);}catch(e){online(false);}
  polling=false;
}
function openSheet(k){
  editing=k;selIcon=S.i[k];$('sheet').style.setProperty('--c',COLORS[k]);
  $('shT').textContent='Edit switch '+(k+1);$('shName').value=S.n[k];
  $('shIcons').innerHTML='';
  ICONS.forEach((p,x)=>{const b=document.createElement('button');b.innerHTML=svg(p);b.className=x===selIcon?'sel':'';
    b.onclick=()=>{selIcon=x;[...$('shIcons').children].forEach((y,z)=>y.className=z===x?'sel':'');};$('shIcons').appendChild(b);});
  document.body.classList.add('sheet-open');
}
function closeSheet(){document.body.classList.remove('sheet-open');$('shName').blur();}
async function saveSheet(){
  const k=editing,n=$('shName').value.trim()||('Switch '+(k+1)),ic=selIcon;
  if(await act('/name?ch='+k+'&i='+ic+'&n='+encodeURIComponent(n),()=>{S.n[k]=n;S.i[k]=ic;}))closeSheet();
}
$('shName').addEventListener('keydown',e=>{if(e.key==='Enter')saveSheet();});
render();poll();setInterval(poll,2000);
document.addEventListener('visibilitychange',()=>{if(!document.hidden)poll();});
</script>
</body>
</html>)rawliteral";

// ---------------- Storage ----------------
void saveAll() {
  EEPROM.write(0, EEPROM_MAGIC);
  for (uint8_t i = 0; i < 4; i++) {
    EEPROM.write(1 + i, relayState[i] ? 1 : 0);
    EEPROM.write(5 + i, iconIdx[i]);
    for (uint8_t b = 0; b <= NAME_LEN; b++) EEPROM.write(16 + i * (NAME_LEN + 1) + b, names[i][b]);
  }
  EEPROM.commit();
}

void writeRelay(uint8_t i, bool on) {
  relayState[i] = on;
  digitalWrite(RELAY_PINS[i], (on ^ RELAY_ACTIVE_LOW) ? HIGH : LOW);
}

void loadAll() {
  const char* defaults[4] = { "Light", "Fan", "Socket", "Pump" };
  if (EEPROM.read(0) == EEPROM_MAGIC) {
    for (uint8_t i = 0; i < 4; i++) {
      writeRelay(i, EEPROM.read(1 + i) == 1);
      iconIdx[i] = EEPROM.read(5 + i) % 8;
      for (uint8_t b = 0; b <= NAME_LEN; b++) names[i][b] = EEPROM.read(16 + i * (NAME_LEN + 1) + b);
      names[i][NAME_LEN] = 0;
    }
  } else {
    for (uint8_t i = 0; i < 4; i++) {
      writeRelay(i, false);
      iconIdx[i] = i;
      strncpy(names[i], defaults[i], NAME_LEN);
      names[i][NAME_LEN] = 0;
    }
    saveAll();
  }
}

// ---------------- Google Home (Sinric Pro) ----------------
bool hasDeviceId(uint8_t i) { return strlen(SINRIC_DEVICE_IDS[i]) == 24; }

void reportToGoogle(uint8_t i) {
  if (!sinricEnabled || !sinricConnected || !hasDeviceId(i)) return;
  SinricProSwitch& sw = SinricPro[SINRIC_DEVICE_IDS[i]];
  sw.sendPowerStateEvent(relayState[i]);
}

// Single place every change goes through (web, Google, all on/off)
void setRelay(uint8_t i, bool on, bool fromGoogle) {
  if (relayState[i] == on) return;
  writeRelay(i, on);
  if (!fromGoogle) reportToGoogle(i);   // keep the Google Home app in sync
}

bool onPowerState(const String& deviceId, bool& state) {
  for (uint8_t i = 0; i < 4; i++) {
    if (hasDeviceId(i) && deviceId == SINRIC_DEVICE_IDS[i]) {
      setRelay(i, state, true);
      saveAll();
      Serial.printf("Google Home: switch %d -> %s\n", i + 1, state ? "ON" : "OFF");
      return true;
    }
  }
  return false;
}

void setupSinric() {
  if (sinricEnabled || WiFi.status() != WL_CONNECTED) return;
  if (strncmp(SINRIC_APP_KEY, "YOUR", 4) == 0) { Serial.println("Google Home: not configured"); return; }
  bool any = false;
  for (uint8_t i = 0; i < 4; i++) {
    if (!hasDeviceId(i)) continue;
    SinricProSwitch& sw = SinricPro[SINRIC_DEVICE_IDS[i]];
    sw.onPowerState(onPowerState);
    any = true;
  }
  if (!any) { Serial.println("Google Home: no device IDs set"); return; }
  SinricPro.onConnected([]() {
    sinricConnected = true;
    Serial.println("Google Home: connected to Sinric Pro");
    for (uint8_t i = 0; i < 4; i++) reportToGoogle(i);   // push current states
  });
  SinricPro.onDisconnected([]() { sinricConnected = false; Serial.println("Google Home: disconnected"); });
  SinricPro.begin(SINRIC_APP_KEY, SINRIC_APP_SECRET);
  sinricEnabled = true;
}

// ---------------- JSON / HTTP ----------------
String jsonEsc(const char* s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') { o += '\\'; o += *s; }
    else if ((uint8_t)*s < 0x20) o += ' ';
    else o += *s;
  }
  return o;
}

String stateJson() {
  String j = "{\"s\":[";
  for (uint8_t i = 0; i < 4; i++) { j += relayState[i] ? '1' : '0'; if (i < 3) j += ','; }
  j += "],\"i\":[";
  for (uint8_t i = 0; i < 4; i++) { j += iconIdx[i]; if (i < 3) j += ','; }
  j += "],\"n\":[";
  for (uint8_t i = 0; i < 4; i++) { j += '"'; j += jsonEsc(names[i]); j += '"'; if (i < 3) j += ','; }
  j += "],\"ip\":\"";
  j += apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  j += "\",\"ssid\":\"";
  j += jsonEsc(apMode ? AP_SSID : WiFi.SSID().c_str());
  j += "\",\"rssi\":";
  j += apMode ? 0 : WiFi.RSSI();
  j += ",\"ap\":";
  j += apMode ? 1 : 0;
  j += ",\"up\":";
  j += millis() / 1000;
  j += ",\"gh\":";
  bool configured = strncmp(SINRIC_APP_KEY, "YOUR", 4) != 0;
  j += sinricConnected ? 2 : (configured ? 1 : 0);
  j += '}';
  return j;
}

void sendState() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", stateJson());
}

int argChannel() {
  if (!server.hasArg("ch")) return -1;
  int ch = server.arg("ch").toInt();
  return (ch >= 0 && ch <= 3) ? ch : -1;
}

void handleRoot()  { server.send_P(200, "text/html", PAGE); }
void handleState() { sendState(); }

void handleToggle() {
  int ch = argChannel();
  if (ch < 0) { server.send(400, "text/plain", "bad ch"); return; }
  setRelay(ch, !relayState[ch], false);
  saveAll();
  sendState();
}

// /set?ch=0&on=1  (for automations / other apps)
void handleSet() {
  int ch = argChannel();
  if (ch < 0) { server.send(400, "text/plain", "bad ch"); return; }
  setRelay(ch, server.arg("on") == "1", false);
  saveAll();
  sendState();
}

void handleAll() {
  bool on = server.arg("on") == "1";
  for (uint8_t i = 0; i < 4; i++) setRelay(i, on, false);
  saveAll();
  sendState();
}

// /name?ch=0&n=Kitchen%20Light&i=0
void handleName() {
  int ch = argChannel();
  if (ch < 0) { server.send(400, "text/plain", "bad ch"); return; }
  String n = server.arg("n");
  n.trim();
  if (n.length() == 0) n = "Switch " + String(ch + 1);
  size_t len = n.length();
  if (len > NAME_LEN) {                      // cut on a UTF-8 character boundary
    len = NAME_LEN;
    while (len > 0 && ((uint8_t)n[len] & 0xC0) == 0x80) len--;
  }
  for (size_t b = 0; b < len; b++) names[ch][b] = ((uint8_t)n[b] < 0x20) ? ' ' : n[b];
  names[ch][len] = 0;
  if (server.hasArg("i")) iconIdx[ch] = server.arg("i").toInt() % 8;
  saveAll();
  sendState();
}

// ---------------- Wi-Fi ----------------
void startMDNS() {
  MDNS.end();
  if (MDNS.begin(HOSTNAME)) MDNS.addService("http", "tcp", 80);
}

void startWiFi() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.hostname(HOSTNAME);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Connecting to Wi-Fi");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) { delay(400); Serial.print("."); }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Connected! Open http://"); Serial.println(WiFi.localIP());
  } else {
    // Hotspot + keep trying the home Wi-Fi in the background
    apMode = true;
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(AP_SSID, AP_PASS);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    Serial.print("Wi-Fi failed. Hotspot \""); Serial.print(AP_SSID);
    Serial.print("\" started. Open http://"); Serial.println(WiFi.softAPIP());
  }
  startMDNS();
  Serial.printf("Also try http://%s.local\n", HOSTNAME);
}

void checkWiFi() {
  static unsigned long last = 0;
  if (millis() - last < 5000) return;
  last = millis();

  if (apMode && WiFi.status() == WL_CONNECTED) {      // home Wi-Fi came back
    Serial.print("Home Wi-Fi connected: http://"); Serial.println(WiFi.localIP());
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    apMode = false;
    startMDNS();
    setupSinric();
  } else if (!apMode && WiFi.status() != WL_CONNECTED) {
    static unsigned long lastRetry = 0;               // home Wi-Fi dropped: retry every 30 s
    if (millis() - lastRetry > 30000) { lastRetry = millis(); WiFi.reconnect(); }
  }
}

// ---------------- Main ----------------
void setup() {
  Serial.begin(115200);
  delay(100);
  for (uint8_t i = 0; i < 4; i++) {
    digitalWrite(RELAY_PINS[i], RELAY_ACTIVE_LOW ? HIGH : LOW);   // OFF before enabling output
    pinMode(RELAY_PINS[i], OUTPUT);
  }
  EEPROM.begin(256);
  loadAll();

  startWiFi();
  setupSinric();

  server.on("/", handleRoot);
  server.on("/state", handleState);
  server.on("/toggle", handleToggle);
  server.on("/set", handleSet);
  server.on("/all", handleAll);
  server.on("/name", handleName);
  server.onNotFound([]() { server.send(404, "text/plain", "Not found"); });
  server.begin();
  Serial.println("Web server started.");
}

void loop() {
  server.handleClient();
  MDNS.update();
  if (sinricEnabled) SinricPro.handle();
  checkWiFi();
}
