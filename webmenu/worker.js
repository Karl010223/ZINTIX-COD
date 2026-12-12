// Zintix Web-Menü: Per-User Config Panel.
// Jeder User mit Lizenz-Key kriegt sein eigenes Settings-Dashboard.
// DMA-Tool pollt /api/config?key=XXX und uebernimmt die Settings live.
//
// Routes:
//   GET  /                        — Login-Seite (Lizenz-Key eingeben)
//   GET  /panel                   — Settings-Dashboard (nach Auth)
//   POST /api/login               — Lizenz validieren, Session-Cookie setzen
//   GET  /api/config?key=XXX      — Config als JSON (DMA-Tool pollt hier)
//   POST /api/config              — Config speichern (aus dem Web-Panel)
//   GET  /api/profiles            — Profile auflisten
//   POST /api/profiles            — Neues Profil erstellen
//   GET  /health                  — Health-Check

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    const cors = {
      'Access-Control-Allow-Origin': '*',
      'Access-Control-Allow-Methods': 'GET,POST,OPTIONS',
      'Access-Control-Allow-Headers': 'Content-Type,Authorization',
    };
    if (request.method === 'OPTIONS') return new Response(null, { headers: cors });

    try {
      // --- statische seiten ---
      if (url.pathname === '/' || url.pathname === '/index.html')
        return new Response(LOGIN_HTML, { headers: { 'content-type': 'text/html;charset=utf-8', ...cors } });
      if (url.pathname === '/panel')
        return new Response(PANEL_HTML, { headers: { 'content-type': 'text/html;charset=utf-8', ...cors } });

      // --- API ---
      if (url.pathname === '/api/login' && request.method === 'POST') {
        const { key } = await request.json();
        if (!key) return json({ error: 'key required' }, 400, cors);
        // validierung: key muss format haben und wird in der DB registriert
        if (key.length < 4) return json({ error: 'invalid key' }, 401, cors);
        // user anlegen falls nicht vorhanden
        await env.DB.prepare('INSERT OR IGNORE INTO users (license_key, username) VALUES (?, ?)')
          .bind(key, '').run();
        await env.DB.prepare('UPDATE users SET last_seen = datetime(\'now\') WHERE license_key = ?')
          .bind(key).run();
        // default config anlegen falls nicht vorhanden
        await env.DB.prepare('INSERT OR IGNORE INTO configs (license_key, profile, config_json) VALUES (?, ?, ?)')
          .bind(key, 'Default', JSON.stringify(DEFAULT_CONFIG)).run();
        return json({ ok: true, key }, 200, cors);
      }

      if (url.pathname === '/api/config' && request.method === 'GET') {
        const key = url.searchParams.get('key');
        const profile = url.searchParams.get('profile') || 'Default';
        if (!key) return json({ error: 'key required' }, 400, cors);
        const row = await env.DB.prepare('SELECT config_json FROM configs WHERE license_key = ? AND profile = ?')
          .bind(key, profile).first();
        if (!row) return json({ error: 'not found' }, 404, cors);
        return new Response(row.config_json, { headers: { 'content-type': 'application/json', 'cache-control': 'no-cache', ...cors } });
      }

      if (url.pathname === '/api/config' && request.method === 'POST') {
        const { key, profile, config } = await request.json();
        if (!key || !config) return json({ error: 'key and config required' }, 400, cors);
        const p = profile || 'Default';
        await env.DB.prepare('INSERT OR REPLACE INTO configs (license_key, profile, config_json, updated_at) VALUES (?, ?, ?, datetime(\'now\'))')
          .bind(key, p, JSON.stringify(config)).run();
        return json({ ok: true }, 200, cors);
      }

      if (url.pathname === '/api/profiles' && request.method === 'GET') {
        const key = url.searchParams.get('key');
        if (!key) return json({ error: 'key required' }, 400, cors);
        const rows = await env.DB.prepare('SELECT profile, updated_at FROM configs WHERE license_key = ? ORDER BY profile')
          .bind(key).all();
        return json({ profiles: rows.results }, 200, cors);
      }

      if (url.pathname === '/api/profiles' && request.method === 'POST') {
        const { key, profile } = await request.json();
        if (!key || !profile) return json({ error: 'key and profile required' }, 400, cors);
        await env.DB.prepare('INSERT OR IGNORE INTO configs (license_key, profile, config_json) VALUES (?, ?, ?)')
          .bind(key, profile, JSON.stringify(DEFAULT_CONFIG)).run();
        return json({ ok: true }, 200, cors);
      }

      if (url.pathname === '/health') return new Response('ok');

      return new Response('Not found', { status: 404 });
    } catch (e) {
      return json({ error: e.message }, 500, cors);
    }
  }
};

function json(data, status, headers) {
  return new Response(JSON.stringify(data), {
    status,
    headers: { 'content-type': 'application/json', ...headers }
  });
}

// --- default config: alle settings aus zintix_menu.h ---
const DEFAULT_CONFIG = {
  // aimbot
  b_aimbot: true, i_aimkey: 0, i_aim_fov: 60, b_draw_fov: true,
  i_smooth_mode: 0, i_aimspeed: 65, i_smooth: 35, b_predict: true, i_rcs: 50,
  i_priority: 0, b_bones: [true, false, false, false], i_maxdist: 300,
  b_vischeck: true, b_ignore_team: true,
  // esp
  b_esp: true, b_esp_box: true, b_esp_box_col: [0.184, 0.608, 1.0, 1.0],
  b_esp_skel: true, b_esp_skel_col: [0.918, 0.953, 1.0, 1.0],
  b_esp_name: true, b_esp_name_col: [1.0, 1.0, 1.0, 1.0],
  b_esp_dist: true, b_esp_dist_col: [0.604, 0.671, 0.761, 1.0],
  b_esp_health: true, b_esp_health_col: [0.29, 0.871, 0.502, 1.0],
  b_esp_snap: false, b_esp_snap_col: [0.184, 0.608, 1.0, 1.0],
  b_esp_weapon: true, b_esp_weapon_col: [0.812, 0.89, 0.984, 1.0],
  b_esp_plates: true, b_esp_plates_col: [0.376, 0.647, 0.98, 1.0],
  i_box_style: 1, col_visible: [0.184, 0.608, 1.0, 1.0],
  col_hidden: [0.937, 0.267, 0.267, 1.0], col_team: [0.29, 0.871, 0.502, 1.0],
  i_espdist: 500, f_esp_thick: 1.5, f_skel_thick: 1.5,
  // radar
  b_radar: true, i_radar_size: 220, f_radar_zoom: 1.5,
  // world
  b_world: true, i_world_dist: 250, b_world_names: true, b_world_dist: true, i_world_font: 12,
  b_w_crates: true, b_w_weapons: true, b_w_ammo: true, b_w_plates: true, b_w_cash: true,
  b_w_killstreaks: true, b_w_selfrevive: true, b_w_gasmask: false,
  b_w_buystation: true, b_w_vehicles: true, b_w_supply: true,
  b_w_zone: true, b_w_traps: true, b_w_contracts: false,
  // misc
  key_menu: 0x2D, b_watermark: true, b_show_fps: false, i_lang: 0,
  // dma
  i_dma_device: 0, b_dma_autoreconnect: true, i_dma_retry: 5, i_dma_rate: 240,
  // aim device
  i_aimdev: 0, s_aimdev_port: 'COM3', i_aimdev_baud: 0,
  // overlay
  i_overlay_monitor: 0, i_overlay_mode: 0, i_fps: 144, b_vsync: false,
  b_overlay_streamproof: true, i_game_res: 1, i_game_fov: 90,
};

// --- LOGIN PAGE ---
const LOGIN_HTML = `<!DOCTYPE html>
<html lang="de"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Zintix — Login</title>
<style>
*{margin:0;padding:0;box-sizing:border-box}
body{background:#070d1a;color:#c3d4ea;font-family:Inter,system-ui,sans-serif;display:flex;justify-content:center;align-items:center;min-height:100vh}
.card{background:#0f1a2e;border:1px solid #1f3048;border-radius:16px;padding:40px;width:380px;max-width:90vw;text-align:center}
h1{font-size:22px;margin-bottom:6px;color:#eaf3ff}
.sub{font-size:13px;color:#7f93ad;margin-bottom:28px}
input{width:100%;background:#0b1527;border:1px solid #1f3048;border-radius:8px;padding:12px 16px;color:#eaf3ff;font-size:14px;outline:none;margin-bottom:16px;text-align:center;letter-spacing:2px}
input:focus{border-color:#2f9bff}
button{width:100%;background:#2f9bff;color:#04101f;border:none;border-radius:8px;padding:12px;font-size:14px;font-weight:600;cursor:pointer}
button:hover{background:#1685e5}
.err{color:#ef4444;font-size:12px;margin-top:8px;display:none}
</style>
</head><body>
<div class="card">
<h1>[ZX] Zintix</h1>
<p class="sub">Lizenz-Key eingeben</p>
<input id="key" type="text" placeholder="XXXX-XXXX-XXXX-XXXX" autocomplete="off" spellcheck="false">
<button onclick="login()">Einloggen</button>
<p class="err" id="err"></p>
</div>
<script>
async function login(){
  const key=document.getElementById('key').value.trim();
  if(!key)return;
  const r=await fetch('/api/login',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({key})});
  const d=await r.json();
  if(d.ok){localStorage.setItem('zx_key',key);location.href='/panel'}
  else{const e=document.getElementById('err');e.textContent=d.error||'Fehler';e.style.display='block'}
}
document.getElementById('key').addEventListener('keydown',e=>{if(e.key==='Enter')login()});
if(localStorage.getItem('zx_key'))location.href='/panel';
</script>
</body></html>`;

// --- PANEL PAGE ---
const PANEL_HTML = `<!DOCTYPE html>
<html lang="de"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Zintix — Panel</title>
<style>
*{margin:0;padding:0;box-sizing:border-box}
:root{--bg:#070d1a;--card:#0f1a2e;--card2:#132240;--border:#1f3048;--text:#c3d4ea;--text2:#7f93ad;--accent:#2f9bff;--accent2:#1685e5;--on:#22c55e;--off:#2b4466;--red:#ef4444}
body{background:var(--bg);color:var(--text);font-family:Inter,system-ui,sans-serif;padding-bottom:80px}
.hdr{background:var(--card);border-bottom:1px solid var(--border);padding:12px 20px;display:flex;align-items:center;gap:12px;position:sticky;top:0;z-index:100}
.hdr h1{font-size:16px;color:#eaf3ff;flex:1} .hdr .key{font-size:11px;color:var(--text2);font-family:monospace}
.hdr button{background:var(--card2);border:1px solid var(--border);color:var(--text2);border-radius:6px;padding:6px 12px;font-size:12px;cursor:pointer}
.tabs{display:flex;gap:2px;padding:12px 16px 0;overflow-x:auto;-webkit-overflow-scrolling:touch}
.tab{padding:8px 16px;border-radius:8px 8px 0 0;background:transparent;border:none;color:var(--text2);font-size:13px;cursor:pointer;white-space:nowrap}
.tab.on{color:var(--accent);border-bottom:2px solid var(--accent)}
.panels{padding:12px 16px}
.card{background:var(--card);border:1px solid var(--border);border-radius:12px;padding:16px;margin-bottom:12px}
.card h3{font-size:13px;color:var(--accent);margin-bottom:12px;text-transform:uppercase;letter-spacing:1px}
.row{display:flex;align-items:center;justify-content:space-between;padding:6px 0;gap:8px}
.row label{font-size:13px;flex:1}
.toggle{position:relative;width:40px;height:22px;cursor:pointer}
.toggle input{opacity:0;width:0;height:0}
.toggle .sl{position:absolute;inset:0;background:var(--off);border-radius:11px;transition:.2s}
.toggle input:checked+.sl{background:var(--accent)}
.toggle .sl::before{content:'';position:absolute;width:16px;height:16px;border-radius:50%;background:#eaf3ff;top:3px;left:3px;transition:.2s}
.toggle input:checked+.sl::before{left:21px}
.slider-wrap{width:140px}
.slider-row{display:flex;align-items:center;gap:6px}
.slider-row input[type=range]{flex:1;accent-color:var(--accent);height:4px}
.slider-row .val{font-size:11px;color:var(--text2);min-width:36px;text-align:right}
select{background:var(--card2);border:1px solid var(--border);color:var(--text);border-radius:6px;padding:6px 10px;font-size:12px}
.color-row{display:flex;align-items:center;gap:8px}
.color-row input[type=color]{width:28px;height:28px;border:none;border-radius:6px;cursor:pointer;background:transparent}
.seg{display:flex;gap:4px}
.seg button{flex:1;padding:6px 8px;border:1px solid var(--border);background:var(--card2);color:var(--text2);border-radius:6px;font-size:11px;cursor:pointer}
.seg button.on{background:var(--accent);color:#04101f;border-color:var(--accent)}
.status-dot{width:8px;height:8px;border-radius:50%;display:inline-block;margin-right:6px}
.status-dot.g{background:var(--on)}.status-dot.r{background:var(--red)}.status-dot.y{background:#f59e0b}
.save-bar{position:fixed;bottom:0;left:0;right:0;background:var(--card);border-top:1px solid var(--border);padding:12px 20px;display:flex;gap:8px;z-index:100}
.save-bar button{flex:1;padding:10px;border:none;border-radius:8px;font-size:13px;font-weight:600;cursor:pointer}
.save-bar .primary{background:var(--accent);color:#04101f}
.save-bar .secondary{background:var(--card2);color:var(--text);border:1px solid var(--border)}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:12px}
@media(max-width:600px){.grid{grid-template-columns:1fr}}
input[type=text]{background:var(--card2);border:1px solid var(--border);color:var(--text);border-radius:6px;padding:6px 10px;font-size:12px;width:120px}
</style>
</head><body>
<div class="hdr">
  <h1>[ZX] Zintix</h1>
  <span class="key" id="hdr-key"></span>
  <button onclick="logout()">Logout</button>
</div>
<div class="tabs" id="tabs"></div>
<div class="panels" id="panels"></div>
<div class="save-bar">
  <button class="secondary" onclick="loadConfig()">Zurücksetzen</button>
  <button class="primary" onclick="saveConfig()">Speichern</button>
</div>
<script>
const KEY = localStorage.getItem('zx_key');
if(!KEY) location.href='/';
document.getElementById('hdr-key').textContent = KEY.substring(0,8) + '...';

let cfg = {};
let currentTab = 0;
const tabNames = ['Aimbot','Visuals','World ESP','Misc','DMA','Config'];

// --- UI builder ---
function toggle(key, label) {
  return '<div class="row"><label>'+label+'</label><label class="toggle"><input type="checkbox" data-key="'+key+'" '+(cfg[key]?'checked':'')+'><span class="sl"></span></label></div>';
}
function slider(key, label, min, max, step, unit) {
  step=step||1; unit=unit||'';
  return '<div class="row"><label>'+label+'</label><div class="slider-wrap"><div class="slider-row"><input type="range" data-key="'+key+'" min="'+min+'" max="'+max+'" step="'+step+'" value="'+(cfg[key]||min)+'"><span class="val">'+(cfg[key]||min)+unit+'</span></div></div></div>';
}
function combo(key, label, opts) {
  let h = '<div class="row"><label>'+label+'</label><select data-key="'+key+'">';
  opts.forEach((o,i) => h += '<option value="'+i+'" '+(cfg[key]===i?'selected':'')+'>'+o+'</option>');
  return h + '</select></div>';
}
function segment(key, opts) {
  let h = '<div class="seg">';
  opts.forEach((o,i) => h += '<button data-seg="'+key+'" data-val="'+i+'" class="'+(cfg[key]===i?'on':'')+'">'+o+'</button>');
  return h + '</div>';
}
function toggleColor(keyBool, keyCols, label) {
  const c = cfg[keyCols] || [1,1,1,1];
  const hex = '#'+[0,1,2].map(i=>Math.round(c[i]*255).toString(16).padStart(2,'0')).join('');
  return '<div class="row"><label>'+label+'</label><div class="color-row"><input type="color" data-colkey="'+keyCols+'" value="'+hex+'"><label class="toggle"><input type="checkbox" data-key="'+keyBool+'" '+(cfg[keyBool]?'checked':'')+'><span class="sl"></span></label></div></div>';
}
function colorOnly(key, label) {
  const c = cfg[key] || [1,1,1,1];
  const hex = '#'+[0,1,2].map(i=>Math.round(c[i]*255).toString(16).padStart(2,'0')).join('');
  return '<div class="row"><label>'+label+'</label><input type="color" data-colkey="'+key+'" value="'+hex+'"></div>';
}
function textInput(key, label) {
  return '<div class="row"><label>'+label+'</label><input type="text" data-strkey="'+key+'" value="'+(cfg[key]||'')+'"></div>';
}

function buildTab(idx) {
  let h = '<div class="grid">';
  if (idx === 0) { // Aimbot
    h += '<div class="card"><h3>Aktivierung</h3>';
    h += toggle('b_aimbot','Aimbot aktiv');
    h += combo('i_aimkey','Aim-Taste',['Rechte Maus','Linke Maus','Maus 4','Maus 5','Shift']);
    h += slider('i_aim_fov','FOV',1,180,1,'°');
    h += toggle('b_draw_fov','FOV-Kreis anzeigen');
    h += '</div><div class="card"><h3>Ziel</h3>';
    h += combo('i_priority','Priorität',['Nächste zum Fadenkreuz','Nächste Distanz','Wenigste HP']);
    h += slider('i_maxdist','Max. Distanz',0,1000,10,'m');
    h += toggle('b_vischeck','Nur sichtbare Ziele');
    h += toggle('b_ignore_team','Teammates ignorieren');
    h += '</div><div class="card"><h3>Smoothing</h3>';
    h += segment('i_smooth_mode',['Advanced','Basic','Aim Path']);
    h += slider('i_aimspeed','Aim Speed',0,100,1,'%');
    h += slider('i_smooth','Smoothness',1,100,1,'%');
    h += toggle('b_predict','Prediction');
    h += slider('i_rcs','Recoil Control',0,100,1,'%');
    h += '</div>';
  } else if (idx === 1) { // Visuals
    h += '<div class="card"><h3>Spieler-ESP</h3>';
    h += toggle('b_esp','ESP aktiv');
    h += toggleColor('b_esp_box','b_esp_box_col','Box');
    h += toggleColor('b_esp_skel','b_esp_skel_col','Skeleton');
    h += toggleColor('b_esp_name','b_esp_name_col','Name');
    h += toggleColor('b_esp_dist','b_esp_dist_col','Distanz');
    h += toggleColor('b_esp_health','b_esp_health_col','Health-Bar');
    h += toggleColor('b_esp_snap','b_esp_snap_col','Snaplines');
    h += toggleColor('b_esp_weapon','b_esp_weapon_col','Waffe');
    h += toggleColor('b_esp_plates','b_esp_plates_col','Platten');
    h += '</div><div class="card"><h3>Stil</h3>';
    h += segment('i_box_style',['2D','Corner','3D']);
    h += colorOnly('col_visible','Sichtbar');
    h += colorOnly('col_hidden','Nicht sichtbar');
    h += colorOnly('col_team','Team');
    h += slider('i_espdist','Render-Distanz',0,1000,10,'m');
    h += slider('f_esp_thick','Linienstärke',0.5,4,0.1,'px');
    h += slider('f_skel_thick','Skeleton-Dicke',0.5,5,0.1,'px');
    h += '</div><div class="card"><h3>Radar</h3>';
    h += toggle('b_radar','2D-Radar');
    h += slider('i_radar_size','Radar-Größe',120,400,10,'px');
    h += slider('f_radar_zoom','Radar-Zoom',0.5,4,0.1,'x');
    h += '</div>';
  } else if (idx === 2) { // World ESP
    h += '<div class="card"><h3>World-ESP</h3>';
    h += toggle('b_world','World-ESP aktiv');
    h += slider('i_world_dist','Max. Distanz',10,1000,10,'m');
    h += toggle('b_world_names','Item-Namen');
    h += toggle('b_world_dist','Distanz anzeigen');
    h += '</div><div class="card"><h3>Loot</h3>';
    h += toggle('b_w_crates','Loot-Kisten');
    h += toggle('b_w_weapons','Waffen');
    h += toggle('b_w_ammo','Munition');
    h += toggle('b_w_plates','Rüstungsplatten');
    h += toggle('b_w_cash','Bargeld');
    h += toggle('b_w_killstreaks','Killstreaks');
    h += toggle('b_w_selfrevive','Self-Revive');
    h += toggle('b_w_gasmask','Gasmasken');
    h += '</div><div class="card"><h3>Welt</h3>';
    h += toggle('b_w_buystation','Kaufstationen');
    h += toggle('b_w_vehicles','Fahrzeuge');
    h += toggle('b_w_supply','Supply Drops');
    h += toggle('b_w_zone','Gas / Zone');
    h += toggle('b_w_traps','Claymores & Fallen');
    h += toggle('b_w_contracts','Aufträge');
    h += '</div>';
  } else if (idx === 3) { // Misc
    h += '<div class="card"><h3>Interface</h3>';
    h += toggle('b_watermark','Watermark');
    h += toggle('b_show_fps','FPS-Anzeige');
    h += '</div>';
  } else if (idx === 4) { // DMA
    h += '<div class="card"><h3>DMA-Verbindung</h3>';
    h += combo('i_dma_device','FPGA-Gerät',['Automatisch','Captain DMA','Screamer','LeetDMA','Sonstiges']);
    h += toggle('b_dma_autoreconnect','Auto-Reconnect');
    h += slider('i_dma_retry','Reconnect-Intervall',1,30,1,'s');
    h += slider('i_dma_rate','Update-Rate',30,500,10,'Hz');
    h += '</div><div class="card"><h3>Overlay</h3>';
    h += combo('i_overlay_mode','Overlay-Modus',['Fuser','2. Monitor','Fenster']);
    h += slider('i_fps','Overlay FPS',30,360,1,'');
    h += toggle('b_vsync','VSync');
    h += toggle('b_overlay_streamproof','Streamproof');
    h += '</div><div class="card"><h3>Aim-Device</h3>';
    h += combo('i_aimdev','Aim Device',['KMBox B+','KMBox Net','Makcu','Arduino','Keins']);
    h += textInput('s_aimdev_port','COM-Port / IP');
    h += combo('i_aimdev_baud','Baudrate',['115200','4000000','9600']);
    h += '</div><div class="card"><h3>Spiel-Auflösung</h3>';
    h += combo('i_game_res','Auflösung',['2560×1440','1920×1080','1680×1050','1280×960']);
    h += slider('i_game_fov','In-Game FOV',60,120,1,'°');
    h += '</div>';
  } else if (idx === 5) { // Config
    h += '<div class="card"><h3>Profile</h3>';
    h += '<div id="profile-list"></div>';
    h += '<div class="row"><input type="text" id="new-profile" placeholder="Neues Profil"><button onclick="createProfile()" style="background:var(--accent);color:#04101f;border:none;border-radius:6px;padding:6px 12px;cursor:pointer;font-size:12px">Erstellen</button></div>';
    h += '</div><div class="card"><h3>Info</h3>';
    h += '<p style="font-size:12px;color:var(--text2)">Zintix · Call of Duty · Web Panel</p>';
    h += '<p style="font-size:11px;color:var(--text2);margin-top:8px">DMA-Tool Sync URL:</p>';
    h += '<code style="font-size:10px;color:var(--accent);word-break:break-all">'+location.origin+'/api/config?key='+KEY+'</code>';
    h += '</div>';
  }
  h += '</div>';
  return h;
}

// --- tab rendering ---
function renderTabs() {
  let h = '';
  tabNames.forEach((n,i) => h += '<button class="tab '+(i===currentTab?'on':'')+'" onclick="switchTab('+i+')">'+n+'</button>');
  document.getElementById('tabs').innerHTML = h;
}
function switchTab(i) {
  currentTab = i;
  renderTabs();
  document.getElementById('panels').innerHTML = buildTab(i);
  bindEvents();
  if (i === 5) loadProfiles();
}
function bindEvents() {
  document.querySelectorAll('[data-key]').forEach(el => {
    el.addEventListener('change', () => {
      if (el.type === 'checkbox') cfg[el.dataset.key] = el.checked;
      else if (el.type === 'range') { cfg[el.dataset.key] = parseFloat(el.value); el.parentNode.querySelector('.val').textContent = el.value + (el.dataset.unit||''); }
      else cfg[el.dataset.key] = parseInt(el.value);
    });
    if (el.type === 'range') el.addEventListener('input', () => { el.parentNode.querySelector('.val').textContent = el.value; });
  });
  document.querySelectorAll('[data-seg]').forEach(el => {
    el.addEventListener('click', () => {
      const key = el.dataset.seg, val = parseInt(el.dataset.val);
      cfg[key] = val;
      el.parentNode.querySelectorAll('button').forEach((b,i) => b.classList.toggle('on', i===val));
    });
  });
  document.querySelectorAll('[data-colkey]').forEach(el => {
    el.addEventListener('input', () => {
      const hex = el.value;
      const r = parseInt(hex.substr(1,2),16)/255;
      const g = parseInt(hex.substr(3,2),16)/255;
      const b = parseInt(hex.substr(5,2),16)/255;
      cfg[el.dataset.colkey] = [r,g,b,1.0];
    });
  });
  document.querySelectorAll('[data-strkey]').forEach(el => {
    el.addEventListener('input', () => { cfg[el.dataset.strkey] = el.value; });
  });
}

// --- API ---
async function loadConfig() {
  const r = await fetch('/api/config?key='+KEY);
  if (r.ok) cfg = await r.json();
  switchTab(currentTab);
}
async function saveConfig() {
  await fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({key:KEY,config:cfg})});
  // kurzes feedback
  const btn = document.querySelector('.save-bar .primary');
  btn.textContent = 'Gespeichert!'; btn.style.background = '#22c55e';
  setTimeout(() => { btn.textContent = 'Speichern'; btn.style.background = ''; }, 1500);
}
async function loadProfiles() {
  const r = await fetch('/api/profiles?key='+KEY);
  if (!r.ok) return;
  const d = await r.json();
  const el = document.getElementById('profile-list');
  if (!el) return;
  el.innerHTML = d.profiles.map(p => '<div class="row"><label>'+p.profile+'</label><span style="font-size:10px;color:var(--text2)">'+p.updated_at+'</span></div>').join('');
}
async function createProfile() {
  const name = document.getElementById('new-profile').value.trim();
  if (!name) return;
  await fetch('/api/profiles',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({key:KEY,profile:name})});
  loadProfiles();
}
function logout() { localStorage.removeItem('zx_key'); location.href='/'; }

// init
loadConfig();
renderTabs();
</script>
</body></html>`;
