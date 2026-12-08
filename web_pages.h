#ifndef WEB_PAGES_H
#define WEB_PAGES_H

// The web pages served by the matrix. They live in flash as plain strings and
// talk to the board through small JSON endpoints (/state, /wifi/info, ...).

// ---------------------------------------------------------------------------
// Main page: what's on the matrix. Configuration sits in collapsed sections.
// ---------------------------------------------------------------------------
static const char CONTROL_PAGE_HTML[] = R"HTML(<!DOCTYPE html>
<html lang="en"><head>
<meta charset="UTF-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>LED Matrix</title>
<style>
:root{--bg:#17181b;--card:#222428;--line:#33363c;--text:#eceef1;--muted:#9aa0a8;--accent:#4caf50;--on:#2e7dff}
*{box-sizing:border-box}
body{margin:0;padding:16px;font-family:system-ui,-apple-system,Segoe UI,Roboto,Arial,sans-serif;background:var(--bg);color:var(--text);max-width:720px;margin:auto}
h1{font-size:22px;margin:4px 0 2px}
#status{color:var(--muted);margin-bottom:16px;min-height:1.3em}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:14px;margin-bottom:14px}
.card h2{font-size:15px;margin:0 0 10px;color:var(--muted);font-weight:600;text-transform:uppercase;letter-spacing:.04em}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(100px,1fr));gap:8px}
button{font:inherit;color:var(--text);background:#2d3036;border:1px solid var(--line);border-radius:9px;padding:10px 12px;cursor:pointer}
button:hover{border-color:#555}
button.primary{background:var(--accent);border-color:var(--accent);color:#fff}
.screen{display:flex;flex-direction:column;align-items:center;gap:2px;padding:12px 6px}
.screen .ico{font-size:22px}
.screen.on{background:var(--on);border-color:var(--on)}
.screen.next{outline:2px dashed var(--on);outline-offset:-4px}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
input[type=text],input[type=password],input[type=number],select{font:inherit;color:var(--text);background:#1b1c20;border:1px solid var(--line);border-radius:8px;padding:9px}
input[type=text]{flex:1;min-width:160px}
.checks{display:grid;grid-template-columns:repeat(auto-fill,minmax(120px,1fr));gap:6px;margin-bottom:10px}
.checks label{display:flex;gap:6px;align-items:center;background:#1b1c20;border:1px solid var(--line);border-radius:8px;padding:7px 9px;cursor:pointer}
.swatch{width:38px;height:38px;padding:0;border-radius:8px}
.swatch.on{outline:3px solid var(--on);outline-offset:2px}
.muted{color:var(--muted);font-size:13px}
details{background:var(--card);border:1px solid var(--line);border-radius:12px;margin-bottom:10px}
summary{cursor:pointer;padding:12px 14px;color:var(--muted);font-weight:600}
details>div{padding:0 14px 14px}
.out{background:#1b1c20;border-radius:8px;padding:9px;margin-top:8px;word-break:break-all;font-size:13px;white-space:pre-wrap;min-height:1em}
.net{display:flex;justify-content:space-between;align-items:center;padding:6px 0;border-bottom:1px solid var(--line)}
.net:last-child{border-bottom:none}
a{color:#7fb2ff}
</style></head><body>

<h1>LED Matrix</h1>
<div id="status">Loading…</div>

<div class="card">
  <h2>Show now</h2>
  <div class="grid" id="screens"></div>
  <p class="muted">Tapping a screen pins it. Use the playlist below to rotate.</p>
</div>

<div class="card">
  <h2>Playlist</h2>
  <div class="checks" id="plChecks"></div>
  <div class="row">
    <label>Each screen for <input type="number" id="dwell" min="3" max="3600" style="width:80px"> seconds</label>
    <button class="primary" onclick="savePlaylist()">▶ Play playlist</button>
  </div>
</div>

<div class="card">
  <h2>Text &amp; color screens</h2>
  <div class="row" style="margin-bottom:10px">
    <input type="text" id="textInput" maxlength="64" placeholder="Text to scroll">
    <button onclick="showText()">Show text</button>
  </div>
  <div class="row" id="swatches"></div>
</div>

<h2 class="muted" style="margin:22px 2px 8px;font-size:13px;text-transform:uppercase;letter-spacing:.04em">Settings</h2>

<details id="wifiBox">
  <summary>📶 WiFi networks</summary>
  <div>
    <p class="muted">The matrix joins whichever saved network is in range. If none are, it starts its own
    <b>LEDMATRIX</b> hotspot (password <b>matrix123</b>) and shows how to set it up on the screen.</p>
    <div id="wifiCurrent" class="muted"></div>
    <div id="wifiSaved"></div>
    <h3 style="font-size:14px;margin:14px 0 8px">Add a network</h3>
    <div class="row" style="margin-bottom:8px">
      <select id="wifiNearby" onchange="if(this.value)document.getElementById('wifiSsid').value=this.value"><option value="">Nearby networks…</option></select>
      <button onclick="loadWifi(true)">↻ Scan</button>
    </div>
    <div class="row">
      <input type="text" id="wifiSsid" placeholder="Network name" maxlength="32">
      <input type="password" id="wifiPass" placeholder="Password" maxlength="63">
      <button class="primary" onclick="addNetwork()">Save</button>
    </div>
    <div class="out" id="wifiOut"></div>
  </div>
</details>

<details>
  <summary>🎵 Spotify setup</summary>
  <div>
    <p><b>1.</b> <button onclick="spotifyAuth()">🔑 Get sign-in link</button></p>
    <div class="out" id="authUrlDisplay"></div>
    <p><b>2.</b> After approving, Spotify sends you to a page that may show an error. That's expected:
    copy the full address from the address bar and paste it here.</p>
    <div class="row">
      <input type="text" id="redirectUrl" placeholder="https://…?code=…">
      <button onclick="submitRedirectURL()">Connect</button>
    </div>
    <div class="out" id="spotifyStatus"></div>
  </div>
</details>

<details>
  <summary>💬 Microsoft Teams setup</summary>
  <div>
    <p>Sign in with Microsoft so the Teams screen can show your presence.</p>
    <button onclick="location.href='/msgraph_auth'">🔑 Authorize Teams</button>
  </div>
</details>

<details>
  <summary>🌤️ Weather debug</summary>
  <div>
    <p class="muted">Cycle the weather screen through every condition to check the animations.</p>
    <div class="row">
      <button onclick="wx('/weather_debug_on')">Auto-cycle</button>
      <button onclick="wx('/weather_debug_next')">Next</button>
      <button onclick="wx('/weather_debug_off')">Stop</button>
    </div>
    <div class="out" id="debugStatus"></div>
  </div>
</details>

<script>
const SCREENS=[[1,'🕒','Clock'],[2,'🌤️','Weather'],[3,'💬','Teams'],[4,'📈','Stocks'],[5,'🎵','Spotify'],
               [6,'🎄','Holiday'],[7,'🌈','Rainbow'],[8,'📝','Text'],[9,'🎨','Color'],[0,'⚫','Off']];
const COLORS=['#000','#f00','#0f0','#00f','#ff0','#f0f','#0ff','#fff'];
const $=id=>document.getElementById(id);
let playlistLoaded=false;

// The board serves one request at a time and can be busy for a few seconds
// (fetching weather, scanning WiFi), so every request gets a timeout.
function req(url,opts){
  const ctl=new AbortController();const t=setTimeout(()=>ctl.abort(),12000);
  return fetch(url,Object.assign({signal:ctl.signal},opts||{}))
    .finally(()=>clearTimeout(t))
    .then(r=>r.ok?r:r.text().then(x=>{throw new Error(x||r.status)}));
}
function post(url,data){return req(url,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(data)})}

// Build the buttons once
SCREENS.forEach(([w,ico,name])=>{
  const b=document.createElement('button');b.className='screen';b.dataset.w=w;
  b.innerHTML='<span class="ico">'+ico+'</span><span>'+name+'</span>';
  b.onclick=()=>req('/widget?w='+w).then(r=>r.json()).then(apply);
  $('screens').appendChild(b);
  if(w){const l=document.createElement('label');
    l.innerHTML='<input type="checkbox" value="'+w+'"> '+ico+' '+name;$('plChecks').appendChild(l);}
});
COLORS.forEach((c,i)=>{const b=document.createElement('button');b.className='swatch';b.style.background=c;
  b.title='Color '+i;b.onclick=()=>req('/color?c='+i).then(r=>r.json()).then(apply);$('swatches').appendChild(b);});

function apply(s){
  $('status').textContent=(s.mode=='cycle'?'▶ Playlist, every '+s.dwell+'s, now showing '+s.name:'📌 Showing '+s.name)
    +(s.ssid?'  ·  on '+s.ssid:'');
  document.querySelectorAll('.screen').forEach(b=>{
    const w=+b.dataset.w;b.classList.toggle('on',w==s.widget);
    b.classList.toggle('next',s.mode=='cycle'&&w!=s.widget&&(s.playlist>>w)&1);});
  document.querySelectorAll('.swatch').forEach((b,i)=>b.classList.toggle('on',s.widget==9&&i==s.color));
  if(!playlistLoaded){
    document.querySelectorAll('#plChecks input').forEach(c=>c.checked=(s.playlist>>c.value)&1);
    $('dwell').value=s.dwell;$('textInput').value=s.text;playlistLoaded=true;}
}
// Status polling: one request at a time, and only complain after two misses
let polling=false,misses=0;
function refresh(){
  if(polling)return;polling=true;
  req('/state').then(r=>r.json()).then(s=>{misses=0;apply(s);})
    .catch(()=>{if(++misses>=2)$('status').textContent='⚠ Matrix not responding… (it reboots itself if stuck)';})
    .finally(()=>polling=false);
}
refresh();setInterval(refresh,4000);

function savePlaylist(){
  let mask=0;document.querySelectorAll('#plChecks input:checked').forEach(c=>mask|=1<<c.value);
  if(!mask){alert('Pick at least one screen for the playlist.');return;}
  post('/playlist',{mask:mask,dwell:$('dwell').value||20}).then(r=>r.json()).then(apply);
}
function showText(){req('/text?msg='+encodeURIComponent($('textInput').value)).then(r=>r.json()).then(apply)}

// ---- WiFi ----
function loadWifi(scan){
  $('wifiOut').textContent=scan?'Scanning…':'';
  req('/wifi/info'+(scan?'?scan=1':'')).then(r=>r.json()).then(d=>{
    $('wifiCurrent').textContent=d.current?'Connected to '+d.current:'';
    const box=$('wifiSaved');box.innerHTML='';
    if(!d.saved.length){box.innerHTML='<p class="muted">No saved networks yet (the ones in credentials.cpp still work).</p>';}
    d.saved.forEach(s=>{const row=document.createElement('div');row.className='net';
      const n=document.createElement('span');n.textContent=s+(s==d.current?'  ✓':'');
      const b=document.createElement('button');b.textContent='Forget';b.onclick=()=>forget(s);
      row.append(n,b);box.appendChild(row);});
    const sel=$('wifiNearby');sel.length=1;
    d.nearby.forEach(n=>{const o=document.createElement('option');o.value=n.ssid;
      o.textContent=n.ssid+'  ('+n.rssi+' dBm'+(n.open?', open':'')+')';sel.appendChild(o);});
    if(scan)$('wifiOut').textContent='Found '+d.nearby.length+' networks';
  }).catch(e=>$('wifiOut').textContent='Error: '+e.message);
}
function addNetwork(){
  const ssid=$('wifiSsid').value.trim();if(!ssid){$('wifiOut').textContent='Enter a network name';return;}
  post('/wifi/save',{ssid:ssid,pass:$('wifiPass').value}).then(r=>r.text()).then(t=>{
    $('wifiOut').textContent=t;$('wifiPass').value='';loadWifi(false);}).catch(e=>$('wifiOut').textContent=e.message);
}
function forget(ssid){
  if(!confirm('Forget "'+ssid+'"?'))return;
  post('/wifi/forget',{ssid:ssid}).then(r=>r.text()).then(t=>{$('wifiOut').textContent=t;loadWifi(false);});
}
$('wifiBox').addEventListener('toggle',e=>{if(e.target.open)loadWifi(false)});

// ---- Spotify ----
function spotifyAuth(){
  req('/spotify_auth').then(r=>r.text()).then(t=>{
    const url=t.split('Spotify Auth URL: ')[1].split('\n')[0].trim();
    const a=document.createElement('a');a.href=url;a.target='_blank';a.textContent='Open Spotify sign-in';
    $('authUrlDisplay').innerHTML='';$('authUrlDisplay').appendChild(a);});
}
function submitRedirectURL(){
  const url=$('redirectUrl').value.trim();
  if(!url.includes('code=')){$('spotifyStatus').textContent='That address should contain "code=".';return;}
  $('spotifyStatus').textContent='Connecting…';
  req('/spotify_url?url='+encodeURIComponent(url)).then(r=>r.text()).then(t=>{
    $('spotifyStatus').textContent=t;if(t.includes('Success!'))$('redirectUrl').value='';});
}

// ---- Weather debug ----
function wx(u){req(u).then(r=>r.text()).then(t=>$('debugStatus').textContent=t)}
</script>
</body></html>
)HTML";

// ---------------------------------------------------------------------------
// Setup page: served on the LEDMATRIX hotspot when no known network is around.
// ---------------------------------------------------------------------------
static const char SETUP_PAGE_HTML[] = R"HTML(<!DOCTYPE html>
<html lang="en"><head>
<meta charset="UTF-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>LED Matrix WiFi setup</title>
<style>
body{margin:0;padding:18px;font-family:system-ui,-apple-system,Segoe UI,Roboto,Arial,sans-serif;background:#17181b;color:#eceef1;max-width:480px;margin:auto}
h1{font-size:22px}
p{color:#9aa0a8}
label{display:block;margin:14px 0 6px;font-weight:600}
select,input{width:100%;box-sizing:border-box;font:inherit;color:#eceef1;background:#1b1c20;border:1px solid #33363c;border-radius:8px;padding:11px}
button{margin-top:18px;width:100%;font:inherit;font-weight:600;color:#fff;background:#4caf50;border:none;border-radius:9px;padding:13px;cursor:pointer}
#out{margin-top:16px;color:#9aa0a8}
</style></head><body>
<h1>📶 Connect the matrix to WiFi</h1>
<p>Pick the network the matrix should join. It saves it, restarts, and joins it automatically from now on.</p>

<label for="nearby">Network</label>
<select id="nearby" onchange="document.getElementById('ssid').value=this.value"><option value="">Loading nearby networks…</option></select>

<label for="ssid">Network name</label>
<input id="ssid" maxlength="32" placeholder="Or type it here">

<label for="pass">Password</label>
<input id="pass" type="password" maxlength="63" placeholder="Leave empty for an open network">

<button onclick="save()">Save &amp; connect</button>
<div id="out"></div>

<script>
const $=id=>document.getElementById(id);
fetch('/wifi/info').then(r=>r.json()).then(d=>{
  const sel=$('nearby');sel.length=0;
  const first=document.createElement('option');first.value='';
  first.textContent=d.nearby.length?'Choose a network…':'No networks found - type one below';sel.appendChild(first);
  d.nearby.forEach(n=>{const o=document.createElement('option');o.value=n.ssid;
    o.textContent=n.ssid+'  ('+n.rssi+' dBm'+(n.open?', open':'')+')';sel.appendChild(o);});
});
function save(){
  const ssid=$('ssid').value.trim();if(!ssid){$('out').textContent='Choose or type a network name.';return;}
  $('out').textContent='Saving…';
  fetch('/wifi/save',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},
    body:new URLSearchParams({ssid:ssid,pass:$('pass').value})})
  .then(r=>r.text()).then(t=>{$('out').textContent=t+' Reconnect your phone to your normal WiFi; the matrix shows its new address when it joins.';})
  .catch(()=>{$('out').textContent='The matrix is restarting. Reconnect your phone to your normal WiFi; the matrix shows its new address when it joins.';});
}
</script>
</body></html>
)HTML";

#endif
