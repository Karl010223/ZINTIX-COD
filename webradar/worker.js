// Zintix Web-Radar: Cloudflare Worker + Durable Object.
// DMA-PC sendet spielerdaten per websocket, web-viewer empfaengt sie live.
// Protokoll: JSON-nachrichten mit typ-feld.
//
// Rollen:
//   /ws/feed?key=SECRET   — DMA-feeder: sendet game-state updates
//   /ws/view              — viewer: empfaengt broadcasts, kein auth noetig
//   /                     — statisches web-frontend

import { DurableObject } from "cloudflare:workers";

// --- statisches frontend (inline, wird als response geliefert) ---
const HTML = `<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,user-scalable=no">
<title>Zintix Radar</title>
<style>
*{margin:0;padding:0;box-sizing:border-box}
body{background:#0a1628;color:#c3d4ea;font-family:Inter,system-ui,sans-serif;overflow:hidden;touch-action:none}
canvas{display:block;width:100vw;height:100vh}
#hud{position:fixed;top:12px;left:12px;font-size:13px;opacity:.7;pointer-events:none}
#hud .dot{display:inline-block;width:8px;height:8px;border-radius:50%;margin-right:6px;vertical-align:middle}
#hud .on{background:#22c55e} #hud .off{background:#ef4444}
#status{position:fixed;top:12px;right:12px;font-size:12px;opacity:.5}
</style>
</head>
<body>
<canvas id="c"></canvas>
<div id="hud"><span class="dot off" id="dot"></span><span id="conn">Getrennt</span> · <span id="players">0</span> Spieler</div>
<div id="status">Zintix Radar</div>
<script>
const C = document.getElementById('c');
const ctx = C.getContext('2d');
const dot = document.getElementById('dot');
const connEl = document.getElementById('conn');
const playersEl = document.getElementById('players');

let W, H, scale;
function resize() {
  const dpr = window.devicePixelRatio || 1;
  W = window.innerWidth; H = window.innerHeight;
  C.width = W * dpr; C.height = H * dpr;
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  scale = Math.min(W, H) / 20000; // 20km karte default
}
resize();
window.addEventListener('resize', resize);

// zoom + pan
let viewX = 0, viewY = 0, zoom = 1;
C.addEventListener('wheel', e => { e.preventDefault(); zoom *= e.deltaY > 0 ? 0.9 : 1.1; zoom = Math.max(0.1, Math.min(10, zoom)); });
let dragging = false, dragX, dragY;
C.addEventListener('pointerdown', e => { dragging = true; dragX = e.clientX; dragY = e.clientY; });
C.addEventListener('pointermove', e => { if (!dragging) return; viewX += e.clientX - dragX; viewY += e.clientY - dragY; dragX = e.clientX; dragY = e.clientY; });
C.addEventListener('pointerup', () => dragging = false);

// pinch-to-zoom fuer touch
let lastPinchDist = 0;
C.addEventListener('touchstart', e => { if (e.touches.length === 2) { lastPinchDist = Math.hypot(e.touches[0].clientX - e.touches[1].clientX, e.touches[0].clientY - e.touches[1].clientY); }}, {passive: true});
C.addEventListener('touchmove', e => { if (e.touches.length === 2) { const d = Math.hypot(e.touches[0].clientX - e.touches[1].clientX, e.touches[0].clientY - e.touches[1].clientY); if (lastPinchDist > 0) { zoom *= d / lastPinchDist; zoom = Math.max(0.1, Math.min(10, zoom)); } lastPinchDist = d; }}, {passive: true});

// game state
let state = { players: [], loot: [], local: null, zone: null, ts: 0 };

// websocket
let ws = null;
function connect() {
  const proto = location.protocol === 'https:' ? 'wss:' : 'ws:';
  ws = new WebSocket(proto + '//' + location.host + '/ws/view');
  ws.onopen = () => { dot.className = 'dot on'; connEl.textContent = 'Verbunden'; };
  ws.onclose = () => { dot.className = 'dot off'; connEl.textContent = 'Getrennt'; setTimeout(connect, 2000); };
  ws.onerror = () => ws.close();
  ws.onmessage = e => {
    try {
      const msg = JSON.parse(e.data);
      if (msg.type === 'state') { state = msg.data; playersEl.textContent = state.players ? state.players.length : 0; }
    } catch {}
  };
}
connect();

// world-to-screen (vereinfacht: top-down, zoll -> pixel)
function w2s(x, y) {
  const cx = W / 2, cy = H / 2;
  const lx = state.local ? state.local.x : 0;
  const ly = state.local ? state.local.y : 0;
  const sx = (x - lx) * scale * zoom * 0.0254 + cx + viewX;
  const sy = (y - ly) * scale * zoom * 0.0254 + cy + viewY;
  return [sx, sy];
}

// rendering
function draw() {
  ctx.clearRect(0, 0, W, H);

  // grid
  ctx.strokeStyle = 'rgba(47,155,255,0.06)';
  ctx.lineWidth = 1;
  const gridStep = 1000 / 0.0254; // 1km in zoll
  const cx = W / 2 + viewX, cy = H / 2 + viewY;
  const gs = gridStep * scale * zoom * 0.0254;
  if (gs > 10) {
    for (let i = -20; i <= 20; i++) {
      const gx = cx + i * gs, gy = cy + i * gs;
      ctx.beginPath(); ctx.moveTo(gx, 0); ctx.lineTo(gx, H); ctx.stroke();
      ctx.beginPath(); ctx.moveTo(0, gy); ctx.lineTo(W, gy); ctx.stroke();
    }
  }

  // zone
  if (state.zone && state.zone.radius > 0) {
    const [zx, zy] = w2s(state.zone.x, state.zone.y);
    const zr = state.zone.radius * scale * zoom * 0.0254;
    ctx.beginPath(); ctx.arc(zx, zy, zr, 0, Math.PI * 2);
    ctx.strokeStyle = 'rgba(239,68,68,0.5)'; ctx.lineWidth = 2; ctx.stroke();
    ctx.fillStyle = 'rgba(239,68,68,0.03)'; ctx.fill();
  }

  // loot
  if (state.loot) {
    ctx.fillStyle = 'rgba(250,204,21,0.6)';
    for (const l of state.loot) {
      const [sx, sy] = w2s(l.x, l.y);
      if (sx < -50 || sx > W + 50 || sy < -50 || sy > H + 50) continue;
      ctx.fillRect(sx - 2, sy - 2, 4, 4);
    }
  }

  // spieler
  if (state.players) {
    for (const p of state.players) {
      const [sx, sy] = w2s(p.x, p.y);
      if (sx < -50 || sx > W + 50 || sy < -50 || sy > H + 50) continue;

      // farbe: team=gruen, sichtbar=blau, hidden=rot
      const col = p.tm ? '#22c55e' : (p.vis ? '#2f9bff' : '#ef4444');
      const alpha = p.stale ? 0.3 : 1.0;

      ctx.globalAlpha = alpha;
      // punkt
      ctx.beginPath(); ctx.arc(sx, sy, p.vis ? 5 : 4, 0, Math.PI * 2);
      ctx.fillStyle = col; ctx.fill();

      // richtungslinie
      if (p.yaw !== undefined) {
        const a = p.yaw * Math.PI / 180;
        ctx.beginPath(); ctx.moveTo(sx, sy); ctx.lineTo(sx + Math.cos(a) * 15, sy - Math.sin(a) * 15);
        ctx.strokeStyle = col; ctx.lineWidth = 1.5; ctx.stroke();
      }

      // name
      if (p.name && zoom > 0.5) {
        ctx.font = '11px Inter,system-ui';
        ctx.fillStyle = 'rgba(195,212,234,0.8)';
        ctx.textAlign = 'center';
        ctx.fillText(p.name, sx, sy - 10);
      }

      // distanz + hp
      if (zoom > 0.3) {
        ctx.font = '10px Inter,system-ui';
        ctx.fillStyle = 'rgba(154,171,194,0.6)';
        ctx.textAlign = 'center';
        let info = Math.round(p.dist) + 'm';
        if (p.hp !== undefined && p.hp < 100) info += ' ' + p.hp + 'hp';
        ctx.fillText(info, sx, sy + 16);
      }

      ctx.globalAlpha = 1;
    }
  }

  // eigener punkt
  {
    const [sx, sy] = w2s(state.local ? state.local.x : 0, state.local ? state.local.y : 0);
    ctx.beginPath(); ctx.arc(sx, sy, 6, 0, Math.PI * 2);
    ctx.fillStyle = '#2f9bff'; ctx.fill();
    ctx.strokeStyle = '#fff'; ctx.lineWidth = 2; ctx.stroke();
  }

  requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
</script>
</body>
</html>`;

// --- worker ---
export default {
  async fetch(request, env) {
    const url = new URL(request.url);

    // statisches frontend
    if (url.pathname === '/' || url.pathname === '/index.html') {
      return new Response(HTML, { headers: { 'content-type': 'text/html;charset=utf-8', 'cache-control': 'no-cache' } });
    }

    // websocket-routen -> durable object
    if (url.pathname.startsWith('/ws/')) {
      const upgrade = request.headers.get('Upgrade');
      if (!upgrade || upgrade !== 'websocket') {
        return new Response('Expected WebSocket upgrade', { status: 426 });
      }
      // ein einziger radar-raum pro deployment
      const stub = env.RADAR_ROOM.getByName('zintix-radar-main');
      return stub.fetch(request);
    }

    // health
    if (url.pathname === '/health') {
      return new Response('ok');
    }

    return new Response('Not found', { status: 404 });
  }
};

// --- Durable Object: Radar-Raum ---
export class RadarRoom extends DurableObject {
  constructor(ctx, env) {
    super(ctx, env);
    this.env = env;
    this.ctx.setWebSocketAutoResponse(new WebSocketRequestResponsePair('ping', 'pong'));
  }

  async fetch(request) {
    const url = new URL(request.url);
    const pair = new WebSocketPair();
    const [client, server] = Object.values(pair);

    // rolle bestimmen
    let role = 'viewer';
    if (url.pathname === '/ws/feed') {
      // feeder braucht den richtigen key
      const key = url.searchParams.get('key');
      const expected = this.env.RADAR_KEY || 'zintix-default-key';
      if (key !== expected) {
        return new Response('Unauthorized', { status: 401 });
      }
      role = 'feeder';
    }

    this.ctx.acceptWebSocket(server, [role]);
    return new Response(null, { status: 101, webSocket: client });
  }

  async webSocketMessage(ws, message) {
    const tags = this.ctx.getTags(ws);
    const isFeeder = tags && tags.includes('feeder');

    if (!isFeeder) return; // viewer senden nichts

    // feeder sendet game-state -> broadcast an alle viewer
    try {
      const msg = JSON.parse(message);
      if (msg.type === 'state') {
        const broadcast = JSON.stringify({ type: 'state', data: msg.data });
        const viewers = this.ctx.getWebSockets('viewer');
        for (const v of viewers) {
          try { v.send(broadcast); } catch {}
        }
      }
    } catch {}
  }

  async webSocketClose(ws, code, reason, wasClean) {
    if (code >= 1000 && code < 5000 && ![1004, 1005, 1006, 1015].includes(code)) {
      ws.close(code, reason);
    } else {
      ws.close();
    }
  }
}
