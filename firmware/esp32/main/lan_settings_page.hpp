#pragma once

// Served only while the 4B's on-screen settings window is open. The code is
// entered by the owner; this page stores no credentials in browser storage.
constexpr char lan_settings_page[] = R"hgweb(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Hermes Gadget settings</title>
<style>
:root{color-scheme:dark;font:16px/1.5 system-ui,sans-serif;background:#101318;color:#eef1f4}
body{max-width:42rem;margin:2rem auto;padding:0 1.2rem}h1{line-height:1.15}
section{border:1px solid #39434c;border-radius:.8rem;padding:1rem;margin:1.2rem 0}
label{display:block;margin:.65rem 0}input,select,button{box-sizing:border-box;width:100%;padding:.65rem;border-radius:.5rem;font:inherit}
input,select{background:#1b222b;color:inherit;border:1px solid #596574}button{background:#aadcc5;color:#10291d;border:0;font-weight:700;cursor:pointer;margin:.4rem 0}
button.secondary{background:#35424a;color:#eef1f4}small,p.hint{color:#bac3cc}.row{display:grid;grid-template-columns:1fr 1fr;gap:.7rem}
#status{min-height:2rem}fieldset{border:0;padding:0;margin:0}
</style><main><p>HERMES GADGET · TOUCH-LCD-4B</p><h1>Device settings</h1>
<p class="hint">On the gadget, open Settings → Web settings &amp; Wi-Fi, then enter its code here. Reopen that menu item whenever you need this page. It closes when you leave that screen or after ten minutes.</p>
<section><label>On-screen code<input id="code" autocomplete="off" autocapitalize="characters" spellcheck="false" maxlength="8"></label><button id="unlock">Unlock settings</button></section>
<div id="settings" hidden>
<section><h2>Hermes connection</h2><p class="hint">This gadget talks to one Hermes gateway at a time. A new gateway will ask you to approve this device.</p>
<label>Active Gadget WebSocket URL<input id="server" maxlength="200" placeholder="ws://100.x.y.z:8765/gadget"></label><button data-save="server">Use this gateway</button>
<h3>Saved machines</h3><div id="machines"></div>
<div class="row"><label>Machine name<input id="machine-name" maxlength="24" placeholder="Homelab"></label>
<label>Gadget WebSocket URL<input id="machine-url" maxlength="200" placeholder="ws://100.x.y.z:8765/gadget"></label></div>
<button id="add-machine" class="secondary">Save machine</button><small>Hermes Cloud and remote webapp sign-in need an authenticated bridge on the Hermes host. This page does not accept or display those tokens.</small></section>
<section><h2>Appearance</h2><div class="row"><label>Name<input id="name" maxlength="40"></label>
<label>Face style<select id="face_style"><option value="mascot">Hermes girl mascot</option><option value="agent">Current agent portrait</option><option value="orb">Orb</option></select></label>
<label>Animation<select id="animation"><option value="on">On</option><option value="off">Off</option></select></label>
<label>Battery indicator<select id="battery_display"><option value="both">Icon and percent</option><option value="icon">Icon</option><option value="percentage">Percent</option><option value="off">Off</option></select></label>
<label>Brightness<input id="brightness" type="number" min="0" max="100"></label>
<label>Screen timeout (seconds)<input id="screen_timeout" type="number" min="0" max="3600"></label></div>
<button id="save-appearance">Save appearance</button></section>
<section><h2>Buttons, touch and voice</h2><p class="hint">BOOT is the talk button. PWR is the other physical button; its long hold still powers the device off in hardware. The speaking voice is chosen by the connected Hermes agent's text-to-speech settings.</p><div class="row"><label>BOOT talk mode<select id="talk_mode"><option value="hold">Hold to talk</option><option value="tap">Tap to start and stop</option></select></label>
<label>Screen touch to talk<select id="touch_talk"><option value="on">On</option><option value="off">Off — button only</option></select></label>
<label>Touch to wake<select id="touch_wake"><option value="on">On</option><option value="off">Off</option></select></label>
<label>BOOT wakes and starts listening<select id="wake_talk"><option value="off">Off</option><option value="on">On</option></select></label>
<label>Double press BOOT goes Home<select id="double_home"><option value="on">On</option><option value="off">Off</option></select></label>
<label>Short press PWR<select id="pwr_short"><option value="screen">Screen on/off</option><option value="sessions">Open sessions</option><option value="settings">Open device settings</option><option value="none">No action</option></select></label>
<label>Volume<input id="volume" type="number" min="0" max="100"></label></div><button id="save-controls">Save controls</button><button id="button-only" class="secondary">Use hold BOOT button only</button></section></div>
<p id="status" role="status" aria-live="polite"></p></main>
<script>
const $=id=>document.getElementById(id), status=$('status');let code='', machines=[];
async function api(method, body){const r=await fetch('/api/settings',{method,cache:'no-store',headers:{'X-Gadget-Code':code,'Content-Type':'application/json'},body:body?JSON.stringify(body):undefined});const d=await r.json();if(!r.ok)throw Error(d.error||'Request failed');return d}
function renderMachines(){const box=$('machines');box.replaceChildren();machines.forEach((m,i)=>{const row=document.createElement('div');row.className='row';const label=document.createElement('p');label.textContent=m.name+' · '+m.url;const buttons=document.createElement('div');const use=document.createElement('button');use.textContent='Connect';use.onclick=async()=>{try{await api('POST',{action:'connect',index:i});$('server').value=m.url;status.textContent='Connecting to '+m.name}catch(e){status.textContent=e.message}};const del=document.createElement('button');del.textContent='Remove';del.className='secondary';del.onclick=async()=>{try{machines.splice(i,1);await api('POST',{action:'machines',machines});renderMachines();status.textContent='Machine removed'}catch(e){status.textContent=e.message}};buttons.append(use,del);row.append(label,buttons);box.append(row)})}
$('unlock').onclick=async()=>{code=$('code').value.trim().toUpperCase();try{const d=await api('GET');$('settings').hidden=false;$('server').value=d.server||'';machines=d.machines||[];renderMachines();for(const key of ['name','face_style','animation','battery_display','brightness','screen_timeout','talk_mode','touch_talk','touch_wake','wake_talk','double_home','pwr_short','volume'])if(d.settings[key])$(key).value=d.settings[key];status.textContent='Settings loaded'}catch(e){status.textContent=e.message}};
async function save(keys){try{for(const key of keys)await api('POST',{action:'setting',key,value:$(key).value});status.textContent='Settings saved'}catch(e){status.textContent=e.message}}
document.querySelector('[data-save="server"]').onclick=()=>save(['server']);
$('save-appearance').onclick=()=>save(['name','face_style','animation','battery_display','brightness','screen_timeout']);
$('save-controls').onclick=()=>save(['talk_mode','touch_talk','touch_wake','wake_talk','double_home','pwr_short','volume']);
$('button-only').onclick=()=>{$('talk_mode').value='hold';$('touch_talk').value='off';save(['talk_mode','touch_talk'])};
$('add-machine').onclick=async()=>{const m={name:$('machine-name').value.trim(),url:$('machine-url').value.trim()};try{const next=machines.filter(x=>x.name!==m.name);next.push(m);await api('POST',{action:'machines',machines:next});machines=next;renderMachines();$('machine-name').value='';$('machine-url').value='';status.textContent='Machine saved'}catch(e){status.textContent=e.message}};
</script></html>)hgweb";
