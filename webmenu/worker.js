// Zintix Web-Menü v2: Per-User Config Panel mit Lizenz-Validierung und WebSocket-Sync.
//
// Lizenz-Keys werden gegen die zintix-licenses D1 gehashed (SHA-256) und validiert.
// Config-Sync per WebSocket: DMA-Tool verbindet sich per WS und kriegt Changes instant.
//
// Bindings:
//   DB        — D1: zintix-webmenu (users, configs)
//   LICENSE_DB — D1: zintix-licenses (tool_licenses fuer key-validierung)
//   CONFIG_ROOM — Durable Object: WebSocket-Sync
//
// Routes:
//   GET  /                 — Login
//   GET  /panel            — Settings-Dashboard
//   POST /api/login        — Lizenz validieren (SHA-256 gegen LICENSE_DB)
//   GET  /api/config       — Config lesen (polling fallback)
//   POST /api/config       — Config speichern + WS-broadcast
//   GET  /api/profiles     — Profile auflisten
//   POST /api/profiles     — Neues Profil
//   GET  /ws/sync?key=XXX  — WebSocket: instant config-sync fuer DMA-Tool
//   GET  /health

import { DurableObject } from "cloudflare:workers";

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
      if (url.pathname === '/' || url.pathname === '/index.html')
        return new Response(LOGIN_HTML, { headers: { 'content-type': 'text/html;charset=utf-8', ...cors } });
      if (url.pathname === '/panel')
        return new Response(PANEL_HTML, { headers: { 'content-type': 'text/html;charset=utf-8', ...cors } });

      // --- login: lizenz gegen echte DB validieren ---
      if (url.pathname === '/api/login' && request.method === 'POST') {
        const { key } = await request.json();
        if (!key || key.length < 4) return json({ error: 'Ungültiger Key' }, 401, cors);

        // SHA-256 hash des keys berechnen
        const hash = await sha256(key);

        // gegen tool_licenses pruefen
        const lic = await env.LICENSE_DB.prepare(
          'SELECT id, status, product, expires FROM tool_licenses WHERE key_hash = ?'
        ).bind(hash).first();

        if (!lic) return json({ error: 'Key nicht gefunden' }, 401, cors);
        if (lic.status === 'blocked' || lic.status === 'revoked')
          return json({ error: 'Key ist gesperrt' }, 403, cors);
        if (lic.expires && lic.expires < Math.floor(Date.now() / 1000))
          return json({ error: 'Key ist abgelaufen' }, 403, cors);

        // key ist gueltig — user in webmenu-DB anlegen
        await env.DB.prepare('INSERT OR IGNORE INTO users (license_key, username) VALUES (?, ?)')
          .bind(hash, '').run();
        await env.DB.prepare("UPDATE users SET last_seen = datetime('now') WHERE license_key = ?")
          .bind(hash).run();
        await env.DB.prepare('INSERT OR IGNORE INTO configs (license_key, profile, config_json) VALUES (?, ?, ?)')
          .bind(hash, 'Default', JSON.stringify(DEFAULT_CONFIG)).run();

        // hash als session-token zurueckgeben (nicht den klartext-key)
        return json({ ok: true, token: hash, product: lic.product, hint: key.slice(-4) }, 200, cors);
      }

      // --- config lesen (polling fallback fuer DMA-tool) ---
      if (url.pathname === '/api/config' && request.method === 'GET') {
        const key = url.searchParams.get('key');
        const profile = url.searchParams.get('profile') || 'Default';
        if (!key) return json({ error: 'key required' }, 400, cors);
        // key kann klartext oder hash sein
        const token = key.length === 64 ? key : await sha256(key);
        const row = await env.DB.prepare('SELECT config_json FROM configs WHERE license_key = ? AND profile = ?')
          .bind(token, profile).first();
        if (!row) return json({ error: 'not found' }, 404, cors);
        return new Response(row.config_json, {
          headers: { 'content-type': 'application/json', 'cache-control': 'no-cache', ...cors }
        });
      }

      // --- config speichern + WS-broadcast ---
      if (url.pathname === '/api/config' && request.method === 'POST') {
        const { token, profile, config } = await request.json();
        if (!token || !config) return json({ error: 'token and config required' }, 400, cors);
        const p = profile || 'Default';
        await env.DB.prepare(
          "INSERT OR REPLACE INTO configs (license_key, profile, config_json, updated_at) VALUES (?, ?, ?, datetime('now'))"
        ).bind(token, p, JSON.stringify(config)).run();

        // broadcast an alle verbundenen DMA-tools dieses users
        try {
          const stub = env.CONFIG_ROOM.getByName('sync-' + token.substring(0, 16));
          await stub.fetch(new Request('http://internal/broadcast', {
            method: 'POST',
            body: JSON.stringify(config)
          }));
        } catch {}

        return json({ ok: true }, 200, cors);
      }

      // --- profiles ---
      if (url.pathname === '/api/profiles' && request.method === 'GET') {
        const key = url.searchParams.get('key');
        if (!key) return json({ error: 'key required' }, 400, cors);
        const rows = await env.DB.prepare(
          'SELECT profile, updated_at FROM configs WHERE license_key = ? ORDER BY profile'
        ).bind(key).all();
        return json({ profiles: rows.results }, 200, cors);
      }

      if (url.pathname === '/api/profiles' && request.method === 'POST') {
        const { token, profile } = await request.json();
        if (!token || !profile) return json({ error: 'token and profile required' }, 400, cors);
        await env.DB.prepare('INSERT OR IGNORE INTO configs (license_key, profile, config_json) VALUES (?, ?, ?)')
          .bind(token, profile, JSON.stringify(DEFAULT_CONFIG)).run();
        return json({ ok: true }, 200, cors);
      }

      // --- websocket config-sync ---
      if (url.pathname === '/ws/sync') {
        if (request.headers.get('Upgrade') !== 'websocket')
          return new Response('Expected WebSocket', { status: 426 });
        const key = url.searchParams.get('key');
        if (!key) return new Response('key required', { status: 400 });
        const token = key.length === 64 ? key : await sha256(key);
        const stub = env.CONFIG_ROOM.getByName('sync-' + token.substring(0, 16));
        return stub.fetch(request);
      }

      if (url.pathname === '/health') return new Response('ok');
      return new Response('Not found', { status: 404 });
    } catch (e) {
      return json({ error: e.message }, 500, cors);
    }
  }
};

// --- Durable Object: Config-Sync Raum ---
export class ConfigRoom extends DurableObject {
  constructor(ctx, env) {
    super(ctx, env);
    this.ctx.setWebSocketAutoResponse(new WebSocketRequestResponsePair('ping', 'pong'));
  }

  async fetch(request) {
    const url = new URL(request.url);

    // interner broadcast-call vom worker
    if (url.pathname === '/broadcast' && request.method === 'POST') {
      const config = await request.text();
      const msg = JSON.stringify({ type: 'config', data: JSON.parse(config) });
      for (const ws of this.ctx.getWebSockets()) {
        try { ws.send(msg); } catch {}
      }
      return new Response('ok');
    }

    // websocket upgrade
    const pair = new WebSocketPair();
    const [client, server] = Object.values(pair);
    this.ctx.acceptWebSocket(server);
    return new Response(null, { status: 101, webSocket: client });
  }

  async webSocketMessage(ws, message) {
    // clients senden nichts relevantes, nur heartbeats
  }

  async webSocketClose(ws, code, reason, wasClean) {
    if (code >= 1000 && code < 5000 && ![1004, 1005, 1006, 1015].includes(code))
      ws.close(code, reason);
    else ws.close();
  }
}

// --- helpers ---

function json(data, status, headers) {
  return new Response(JSON.stringify(data), {
    status, headers: { 'content-type': 'application/json', ...headers }
  });
}

async function sha256(str) {
  const data = new TextEncoder().encode(str);
  const buf = await crypto.subtle.digest('SHA-256', data);
  return [...new Uint8Array(buf)].map(b => b.toString(16).padStart(2, '0')).join('');
}

const DEFAULT_CONFIG = {
  b_aimbot:true,i_aimkey:0,i_aim_fov:60,b_draw_fov:true,i_smooth_mode:0,i_aimspeed:65,
  i_smooth:35,b_predict:true,i_rcs:50,i_priority:0,b_bones:[true,false,false,false],
  i_maxdist:300,b_vischeck:true,b_ignore_team:true,
  b_esp:true,b_esp_box:true,b_esp_box_col:[.184,.608,1,1],b_esp_skel:true,
  b_esp_skel_col:[.918,.953,1,1],b_esp_name:true,b_esp_name_col:[1,1,1,1],
  b_esp_dist:true,b_esp_dist_col:[.604,.671,.761,1],b_esp_health:true,
  b_esp_health_col:[.29,.871,.502,1],b_esp_snap:false,b_esp_snap_col:[.184,.608,1,1],
  b_esp_weapon:true,b_esp_weapon_col:[.812,.89,.984,1],b_esp_plates:true,
  b_esp_plates_col:[.376,.647,.98,1],i_box_style:1,
  col_visible:[.184,.608,1,1],col_hidden:[.937,.267,.267,1],col_team:[.29,.871,.502,1],
  i_espdist:500,f_esp_thick:1.5,f_skel_thick:1.5,b_radar:true,i_radar_size:220,
  f_radar_zoom:1.5,b_world:true,i_world_dist:250,b_world_names:true,b_world_dist:true,
  i_world_font:12,b_w_crates:true,b_w_weapons:true,b_w_ammo:true,b_w_plates:true,
  b_w_cash:true,b_w_killstreaks:true,b_w_selfrevive:true,b_w_gasmask:false,
  b_w_buystation:true,b_w_vehicles:true,b_w_supply:true,b_w_zone:true,b_w_traps:true,
  b_w_contracts:false,key_menu:0x2D,b_watermark:true,b_show_fps:false,i_lang:0,
  i_dma_device:0,b_dma_autoreconnect:true,i_dma_retry:5,i_dma_rate:240,
  i_aimdev:0,s_aimdev_port:'COM3',i_aimdev_baud:0,i_overlay_monitor:0,i_overlay_mode:0,
  i_fps:144,b_vsync:false,b_overlay_streamproof:true,i_game_res:1,i_game_fov:90
};

// --- LOGIN HTML ---
const LOGIN_HTML = `<!DOCTYPE html><html lang=de><head><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1"><title>Zintix</title>
<style>*{margin:0;padding:0;box-sizing:border-box}body{background:#070d1a;color:#c3d4ea;font-family:Inter,system-ui,sans-serif;display:flex;justify-content:center;align-items:center;min-height:100vh}.c{background:#0f1a2e;border:1px solid #1f3048;border-radius:16px;padding:40px;width:380px;max-width:90vw;text-align:center}h1{font-size:22px;margin-bottom:6px;color:#eaf3ff}.s{font-size:13px;color:#7f93ad;margin-bottom:28px}input{width:100%;background:#0b1527;border:1px solid #1f3048;border-radius:8px;padding:12px 16px;color:#eaf3ff;font-size:14px;outline:none;margin-bottom:16px;text-align:center;letter-spacing:2px}input:focus{border-color:#2f9bff}button{width:100%;background:#2f9bff;color:#04101f;border:none;border-radius:8px;padding:12px;font-size:14px;font-weight:600;cursor:pointer}button:hover{background:#1685e5}button:disabled{opacity:.5;cursor:default}.e{color:#ef4444;font-size:12px;margin-top:8px;min-height:18px}</style>
</head><body><div class=c>
<h1>[ZX] Zintix</h1><p class=s>Lizenz-Key eingeben</p>
<input id=k placeholder="XXXX-XXXX-XXXX" autocomplete=off spellcheck=false>
<button id=b onclick=go()>Einloggen</button>
<p class=e id=e></p>
</div><script>
async function go(){const k=document.getElementById('k').value.trim(),b=document.getElementById('b'),e=document.getElementById('e');if(!k)return;b.disabled=true;b.textContent='Prüfe...';e.textContent='';try{const r=await fetch('/api/login',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({key:k})});const d=await r.json();if(d.ok){localStorage.setItem('zx_token',d.token);localStorage.setItem('zx_hint',d.hint);location.href='/panel'}else{e.textContent=d.error||'Fehler'}}catch(x){e.textContent='Verbindungsfehler'}b.disabled=false;b.textContent='Einloggen'}
document.getElementById('k').addEventListener('keydown',e=>{if(e.key==='Enter')go()});
if(localStorage.getItem('zx_token'))location.href='/panel';
</script></body></html>`;

// --- PANEL HTML ---
const PANEL_HTML = `<!DOCTYPE html><html lang=de><head><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1"><title>Zintix Panel</title>
<style>*{margin:0;padding:0;box-sizing:border-box}:root{--bg:#070d1a;--c:#0f1a2e;--c2:#132240;--b:#1f3048;--t:#c3d4ea;--t2:#7f93ad;--a:#2f9bff;--on:#22c55e;--off:#2b4466;--red:#ef4444}body{background:var(--bg);color:var(--t);font-family:Inter,system-ui,sans-serif;padding-bottom:70px}.h{background:var(--c);border-bottom:1px solid var(--b);padding:12px 20px;display:flex;align-items:center;gap:12px;position:sticky;top:0;z-index:99}.h h1{font-size:16px;color:#eaf3ff;flex:1}.h .k{font-size:11px;color:var(--t2);font-family:monospace}.h .ws{width:8px;height:8px;border-radius:50%;background:var(--red)}.h button{background:var(--c2);border:1px solid var(--b);color:var(--t2);border-radius:6px;padding:6px 12px;font-size:12px;cursor:pointer}.ts{display:flex;gap:2px;padding:12px 16px 0;overflow-x:auto}.tb{padding:8px 16px;border-radius:8px 8px 0 0;background:transparent;border:none;color:var(--t2);font-size:13px;cursor:pointer;white-space:nowrap}.tb.on{color:var(--a);border-bottom:2px solid var(--a)}.p{padding:12px 16px}.cd{background:var(--c);border:1px solid var(--b);border-radius:12px;padding:16px;margin-bottom:12px}.cd h3{font-size:13px;color:var(--a);margin-bottom:12px;text-transform:uppercase;letter-spacing:1px}.r{display:flex;align-items:center;justify-content:space-between;padding:6px 0;gap:8px}.r label{font-size:13px;flex:1}.tg{position:relative;width:40px;height:22px;cursor:pointer}.tg input{opacity:0;width:0;height:0}.tg .sl{position:absolute;inset:0;background:var(--off);border-radius:11px;transition:.2s}.tg input:checked+.sl{background:var(--a)}.tg .sl::before{content:'';position:absolute;width:16px;height:16px;border-radius:50%;background:#eaf3ff;top:3px;left:3px;transition:.2s}.tg input:checked+.sl::before{left:21px}.sw{width:140px}.sr{display:flex;align-items:center;gap:6px}.sr input[type=range]{flex:1;accent-color:var(--a);height:4px}.sr .v{font-size:11px;color:var(--t2);min-width:36px;text-align:right}select{background:var(--c2);border:1px solid var(--b);color:var(--t);border-radius:6px;padding:6px 10px;font-size:12px}.cr{display:flex;align-items:center;gap:8px}.cr input[type=color]{width:28px;height:28px;border:none;border-radius:6px;cursor:pointer;background:transparent}.sg{display:flex;gap:4px}.sg button{flex:1;padding:6px 8px;border:1px solid var(--b);background:var(--c2);color:var(--t2);border-radius:6px;font-size:11px;cursor:pointer}.sg button.on{background:var(--a);color:#04101f;border-color:var(--a)}.sb{position:fixed;bottom:0;left:0;right:0;background:var(--c);border-top:1px solid var(--b);padding:12px 20px;display:flex;gap:8px;z-index:99}.sb button{flex:1;padding:10px;border:none;border-radius:8px;font-size:13px;font-weight:600;cursor:pointer}.sb .p1{background:var(--a);color:#04101f}.sb .p2{background:var(--c2);color:var(--t);border:1px solid var(--b)}.g{display:grid;grid-template-columns:1fr 1fr;gap:12px}@media(max-width:600px){.g{grid-template-columns:1fr}}input[type=text]{background:var(--c2);border:1px solid var(--b);color:var(--t);border-radius:6px;padding:6px 10px;font-size:12px;width:120px}</style>
</head><body>
<div class=h><h1>[ZX] Zintix</h1><span class=ws id=ws title="Sync"></span><span class=k id=hk></span><button onclick="localStorage.clear();location.href='/'">Logout</button></div>
<div class=ts id=ts></div><div class=p id=pn></div>
<div class=sb><button class=p2 onclick=lc()>Reset</button><button class=p1 id=sv onclick=sc()>Speichern</button></div>
<script>
const T=localStorage.getItem('zx_token');if(!T)location.href='/';
document.getElementById('hk').textContent='...'+( localStorage.getItem('zx_hint')||'');

// websocket sync
let sock=null;function wsConnect(){const p=location.protocol==='https:'?'wss:':'ws:';sock=new WebSocket(p+'//'+location.host+'/ws/sync?key='+T);sock.onopen=()=>{document.getElementById('ws').style.background='var(--on)'};sock.onclose=()=>{document.getElementById('ws').style.background='var(--red)';setTimeout(wsConnect,3000)};sock.onerror=()=>sock.close();sock.onmessage=e=>{try{const m=JSON.parse(e.data);if(m.type==='config'){c=m.data;st(ct)}}catch{}}}wsConnect();

let c={},ct=0;const tn=['Aimbot','Visuals','World ESP','Misc','DMA','Config'];
function tg(k,l){return '<div class=r><label>'+l+'</label><label class=tg><input type=checkbox data-k='+k+' '+(c[k]?'checked':'')+'><span class=sl></span></label></div>'}
function sl(k,l,mn,mx,s,u){s=s||1;u=u||'';return '<div class=r><label>'+l+'</label><div class=sw><div class=sr><input type=range data-k='+k+' min='+mn+' max='+mx+' step='+s+' value='+(c[k]!=null?c[k]:mn)+'><span class=v>'+(c[k]!=null?c[k]:mn)+u+'</span></div></div></div>'}
function cb(k,l,o){let h='<div class=r><label>'+l+'</label><select data-k='+k+'>';o.forEach((x,i)=>h+='<option value='+i+' '+(c[k]===i?'selected':'')+'>'+x+'</option>');return h+'</select></div>'}
function sg(k,o){let h='<div class=sg>';o.forEach((x,i)=>h+='<button data-sg='+k+' data-v='+i+' class='+(c[k]===i?'on':'')+'>'+x+'</button>');return h+'</div>'}
function tc(kb,kc,l){const v=c[kc]||[1,1,1,1],h='#'+[0,1,2].map(i=>Math.round(v[i]*255).toString(16).padStart(2,'0')).join('');return '<div class=r><label>'+l+'</label><div class=cr><input type=color data-ck='+kc+' value='+h+'><label class=tg><input type=checkbox data-k='+kb+' '+(c[kb]?'checked':'')+'><span class=sl></span></label></div></div>'}
function co(k,l){const v=c[k]||[1,1,1,1],h='#'+[0,1,2].map(i=>Math.round(v[i]*255).toString(16).padStart(2,'0')).join('');return '<div class=r><label>'+l+'</label><input type=color data-ck='+k+' value='+h+'></div>'}
function ti(k,l){return '<div class=r><label>'+l+'</label><input type=text data-sk='+k+' value="'+(c[k]||'')+'"></div>'}
function bt(i){let h='<div class=g>';if(i===0){h+='<div class=cd><h3>Aktivierung</h3>'+tg('b_aimbot','Aimbot aktiv')+cb('i_aimkey','Aim-Taste',['Rechte Maus','Linke Maus','Maus 4','Maus 5','Shift'])+sl('i_aim_fov','FOV',1,180,1,'°')+tg('b_draw_fov','FOV-Kreis')+'</div><div class=cd><h3>Ziel</h3>'+cb('i_priority','Priorität',['Fadenkreuz','Distanz','HP'])+sl('i_maxdist','Max Dist',0,1000,10,'m')+tg('b_vischeck','Nur sichtbare')+tg('b_ignore_team','Team ignorieren')+'</div><div class=cd><h3>Smoothing</h3>'+sg('i_smooth_mode',['Advanced','Basic','Aim Path'])+sl('i_aimspeed','Speed',0,100,1,'%')+sl('i_smooth','Smooth',1,100,1,'%')+tg('b_predict','Prediction')+sl('i_rcs','RCS',0,100,1,'%')+'</div>'}
else if(i===1){h+='<div class=cd><h3>Spieler-ESP</h3>'+tg('b_esp','ESP aktiv')+tc('b_esp_box','b_esp_box_col','Box')+tc('b_esp_skel','b_esp_skel_col','Skeleton')+tc('b_esp_name','b_esp_name_col','Name')+tc('b_esp_dist','b_esp_dist_col','Distanz')+tc('b_esp_health','b_esp_health_col','Health')+tc('b_esp_snap','b_esp_snap_col','Snaplines')+tc('b_esp_weapon','b_esp_weapon_col','Waffe')+tc('b_esp_plates','b_esp_plates_col','Platten')+'</div><div class=cd><h3>Stil</h3>'+sg('i_box_style',['2D','Corner','3D'])+co('col_visible','Sichtbar')+co('col_hidden','Hidden')+co('col_team','Team')+sl('i_espdist','Render-Dist',0,1000,10,'m')+sl('f_esp_thick','Linien',0.5,4,0.1,'px')+sl('f_skel_thick','Skeleton',0.5,5,0.1,'px')+'</div><div class=cd><h3>Radar</h3>'+tg('b_radar','2D-Radar')+sl('i_radar_size','Größe',120,400,10,'px')+sl('f_radar_zoom','Zoom',0.5,4,0.1,'x')+'</div>'}
else if(i===2){h+='<div class=cd><h3>World-ESP</h3>'+tg('b_world','Aktiv')+sl('i_world_dist','Max Dist',10,1000,10,'m')+tg('b_world_names','Namen')+tg('b_world_dist','Distanz')+'</div><div class=cd><h3>Loot</h3>'+tg('b_w_crates','Kisten')+tg('b_w_weapons','Waffen')+tg('b_w_ammo','Ammo')+tg('b_w_plates','Platten')+tg('b_w_cash','Cash')+tg('b_w_killstreaks','Killstreaks')+tg('b_w_selfrevive','Self-Rev')+tg('b_w_gasmask','Gasmasken')+'</div><div class=cd><h3>Welt</h3>'+tg('b_w_buystation','Buy Stations')+tg('b_w_vehicles','Fahrzeuge')+tg('b_w_supply','Supply')+tg('b_w_zone','Zone')+tg('b_w_traps','Traps')+tg('b_w_contracts','Contracts')+'</div>'}
else if(i===3){h+='<div class=cd><h3>Interface</h3>'+tg('b_watermark','Watermark')+tg('b_show_fps','FPS')+'</div>'}
else if(i===4){h+='<div class=cd><h3>DMA</h3>'+cb('i_dma_device','FPGA',['Auto','Captain','Screamer','LeetDMA','Andere'])+tg('b_dma_autoreconnect','Auto-Reconnect')+sl('i_dma_retry','Retry',1,30,1,'s')+sl('i_dma_rate','Rate',30,500,10,'Hz')+'</div><div class=cd><h3>Overlay</h3>'+cb('i_overlay_mode','Modus',['Fuser','2. Monitor','Fenster'])+sl('i_fps','FPS',30,360,1,'')+tg('b_vsync','VSync')+tg('b_overlay_streamproof','Streamproof')+'</div><div class=cd><h3>Aim-Device</h3>'+cb('i_aimdev','Device',['KMBox B+','KMBox Net','Makcu','Arduino','Keins'])+ti('s_aimdev_port','COM/IP')+cb('i_aimdev_baud','Baud',['115200','4000000','9600'])+'</div><div class=cd><h3>Game</h3>'+cb('i_game_res','Auflösung',['2560x1440','1920x1080','1680x1050','1280x960'])+sl('i_game_fov','FOV',60,120,1,'°')+'</div>'}
else if(i===5){h+='<div class=cd><h3>Sync</h3><p style="font-size:12px;color:var(--t2);margin-bottom:8px">DMA-Tool Sync (WebSocket, instant):</p><code style="font-size:10px;color:var(--a);word-break:break-all">'+(location.protocol==='https:'?'wss:':'ws:')+'//'+location.host+'/ws/sync?key='+T+'</code><p style="font-size:12px;color:var(--t2);margin-top:12px">DMA-Tool Sync (HTTP, polling):</p><code style="font-size:10px;color:var(--a);word-break:break-all">'+location.origin+'/api/config?key='+T+'</code><div style="margin-top:12px"><span class=ws id=ws2 style="display:inline-block"></span><span style="font-size:12px;color:var(--t2)" id=wst>Nicht verbunden</span></div></div>'}
return h+'</div>'}
function rt(){let h='';tn.forEach((n,i)=>h+='<button class="tb '+(i===ct?'on':'')+'" onclick=st('+i+')>'+n+'</button>');document.getElementById('ts').innerHTML=h}
function st(i){ct=i;rt();document.getElementById('pn').innerHTML=bt(i);be()}
function be(){document.querySelectorAll('[data-k]').forEach(e=>{e.onchange=()=>{if(e.type==='checkbox')c[e.dataset.k]=e.checked;else if(e.type==='range'){c[e.dataset.k]=parseFloat(e.value);const v=e.parentNode.querySelector('.v');if(v)v.textContent=e.value}else c[e.dataset.k]=parseInt(e.value)};if(e.type==='range')e.oninput=()=>{const v=e.parentNode.querySelector('.v');if(v)v.textContent=e.value}});
document.querySelectorAll('[data-sg]').forEach(e=>{e.onclick=()=>{c[e.dataset.sg]=parseInt(e.dataset.v);e.parentNode.querySelectorAll('button').forEach((b,i)=>b.classList.toggle('on',i===parseInt(e.dataset.v)))}});
document.querySelectorAll('[data-ck]').forEach(e=>{e.oninput=()=>{const h=e.value;c[e.dataset.ck]=[parseInt(h.substr(1,2),16)/255,parseInt(h.substr(3,2),16)/255,parseInt(h.substr(5,2),16)/255,1]}});
document.querySelectorAll('[data-sk]').forEach(e=>{e.oninput=()=>c[e.dataset.sk]=e.value})}
async function lc(){const r=await fetch('/api/config?key='+T);if(r.ok)c=await r.json();st(ct)}
async function sc(){await fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({token:T,config:c})});const b=document.getElementById('sv');b.textContent='OK!';b.style.background='var(--on)';setTimeout(()=>{b.textContent='Speichern';b.style.background=''},1500)}
lc();rt();
</script></body></html>`;
