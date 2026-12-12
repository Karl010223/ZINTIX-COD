// Discord Slash Commands fuer Key-Management.
// Registriert die Commands bei Discord und stellt den Interaction-Handler bereit.
//
// Commands:
//   /cod key create <label> [produkt] [tage] [geraete]  — neuen Key erstellen
//   /cod key list [status]                               — Keys auflisten
//   /cod key info <key-hint>                             — Key-Details anzeigen
//   /cod key block <key-hint>                            — Key sperren
//   /cod key unblock <key-hint>                          — Key entsperren
//   /cod key delete <key-hint>                           — Key loeschen
//
// Aufruf aus dem zintix-service Worker:
//   import { handleCodCommand } from './key-commands.js';
//   // im interaction handler:
//   if (name === 'cod') return handleCodCommand(interaction, env);

// --- Command Definition (fuer Discord API POST /commands) ---

export const COD_COMMAND = {
  name: 'cod',
  description: 'Zintix COD verwalten',
  description_localizations: { 'en-US': 'Manage Zintix COD', 'en-GB': 'Manage Zintix COD' },
  default_member_permissions: '8', // ADMINISTRATOR
  dm_permission: false,
  options: [
    {
      type: 2, name: 'key', description: 'Lizenz-Keys verwalten',
      description_localizations: { 'en-US': 'Manage license keys' },
      options: [
    {
      type: 1, name: 'create', description: 'Neuen Key erstellen',
      description_localizations: { 'en-US': 'Create a new key' },
      options: [
        { type: 3, name: 'label', description: 'Kundenname / Label', required: true, max_length: 100 },
        { type: 3, name: 'produkt', description: 'Produkt', required: false, choices: [
          { name: 'Zintix Flasher', value: 'flasher' },
          { name: 'Rob Run', value: 'rob-run' },
          { name: 'Alle Produkte', value: 'all' }
        ]},
        { type: 4, name: 'tage', description: 'Laufzeit in Tagen (Standard: 30)', required: false, min_value: 1, max_value: 36500 },
        { type: 4, name: 'geraete', description: 'Max. Geräte / HWIDs (Standard: 1)', required: false, min_value: 1, max_value: 10 }
      ]
    },
    {
      type: 1, name: 'list', description: 'Keys auflisten',
      description_localizations: { 'en-US': 'List keys' },
      options: [
        { type: 3, name: 'status', description: 'Filter nach Status', required: false, choices: [
          { name: 'Aktiv', value: 'active' },
          { name: 'Gesperrt', value: 'blocked' },
          { name: 'Abgelaufen', value: 'expired' },
          { name: 'Alle', value: 'all' }
        ]}
      ]
    },
    {
      type: 1, name: 'info', description: 'Key-Details anzeigen',
      description_localizations: { 'en-US': 'Show key details' },
      options: [
        { type: 3, name: 'hint', description: 'Die letzten 4 Zeichen des Keys oder das Label', required: true }
      ]
    },
    {
      type: 1, name: 'block', description: 'Key sperren',
      options: [
        { type: 3, name: 'hint', description: 'Key-Hint oder Label', required: true }
      ]
    },
    {
      type: 1, name: 'unblock', description: 'Key entsperren',
      options: [
        { type: 3, name: 'hint', description: 'Key-Hint oder Label', required: true }
      ]
    },
    {
      type: 1, name: 'delete', description: 'Key löschen',
      options: [
        { type: 3, name: 'hint', description: 'Key-Hint oder Label', required: true }
      ]
    }
      ] // end key subcommands
    } // end key group
  ]
};

// --- Interaction Handler ---
// env braucht: LICENSE_DB (d1 binding zur zintix-licenses DB), ZINTIX_KEY_SECRET (fuer key-generierung)

// top-level handler: /cod → routes to subcommand groups
export async function handleCodCommand(interaction, env) {
  const group = interaction.data.options[0]; // 'key'
  if (group.name === 'key') return handleKeySubcommand(group, env);
  return ephemeral('Unbekannte Gruppe: ' + group.name);
}

// /cod key <sub> handler
async function handleKeySubcommand(group, env) {
  const sub = group.options[0]; // 'create', 'list', etc.
  const opts = {};
  for (const o of (sub.options || [])) opts[o.name] = o.value;

  switch (sub.name) {
    case 'create': return createKey(opts, env);
    case 'list':   return listKeys(opts, env);
    case 'info':   return infoKey(opts, env);
    case 'block':  return setStatus(opts, env, 'blocked');
    case 'unblock': return setStatus(opts, env, 'active');
    case 'delete': return deleteKey(opts, env);
    default: return ephemeral('Unbekannter Befehl');
  }
}

// --- Key generieren ---

function generateKey(length = 20) {
  const chars = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789';
  const bytes = new Uint8Array(length);
  crypto.getRandomValues(bytes);
  let key = '';
  for (let i = 0; i < length; i++) {
    if (i > 0 && i % 4 === 0) key += '-';
    key += chars[bytes[i] % chars.length];
  }
  return key;
}

async function sha256(str) {
  const data = new TextEncoder().encode(str);
  const buf = await crypto.subtle.digest('SHA-256', data);
  return [...new Uint8Array(buf)].map(b => b.toString(16).padStart(2, '0')).join('');
}

// --- create ---

async function createKey(opts, env) {
  const label = opts.label;
  const product = opts.produkt || 'flasher';
  const days = opts.tage || 30;
  const maxDevices = opts.geraete || 1;

  const key = generateKey();
  const keyHash = await sha256(key);
  const id = await sha256(key + Date.now());
  const now = Math.floor(Date.now() / 1000);
  const expires = now + days * 86400;

  await env.LICENSE_DB.prepare(
    'INSERT INTO tool_licenses (id, key_hash, hint, label, status, days, max_devices, created, expires, product) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)'
  ).bind(id, keyHash, key.slice(-4), label, 'active', days, maxDevices, now, expires, product).run();

  const expDate = new Date(expires * 1000).toLocaleDateString('de-DE');

  return ephemeral(
    `🔑 **Key erstellt**\n` +
    `\`\`\`${key}\`\`\`\n` +
    `**Label:** ${label}\n` +
    `**Produkt:** ${product}\n` +
    `**Laufzeit:** ${days} Tage (bis ${expDate})\n` +
    `**Max. Geräte:** ${maxDevices}\n\n` +
    `⚠️ Den Key jetzt kopieren — er wird nicht nochmal angezeigt.`
  );
}

// --- list ---

async function listKeys(opts, env) {
  const status = opts.status || 'all';
  const now = Math.floor(Date.now() / 1000);

  let sql, params;
  if (status === 'all') {
    sql = 'SELECT hint, label, status, product, days, expires, created FROM tool_licenses ORDER BY created DESC LIMIT 20';
    params = [];
  } else if (status === 'expired') {
    sql = 'SELECT hint, label, status, product, days, expires, created FROM tool_licenses WHERE expires < ? AND status != ? ORDER BY created DESC LIMIT 20';
    params = [now, 'blocked'];
  } else {
    sql = 'SELECT hint, label, status, product, days, expires, created FROM tool_licenses WHERE status = ? ORDER BY created DESC LIMIT 20';
    params = [status];
  }

  const stmt = env.LICENSE_DB.prepare(sql);
  const rows = params.length ? (await stmt.bind(...params).all()).results : (await stmt.all()).results;

  if (!rows.length) return ephemeral('Keine Keys gefunden.');

  const statusIcon = s => s === 'active' ? '🟢' : s === 'blocked' ? '🔴' : '⚪';
  let msg = `📋 **Keys** (${rows.length})\n\`\`\`\n`;
  for (const r of rows) {
    const exp = r.expires ? new Date(r.expires * 1000).toLocaleDateString('de-DE') : '—';
    const isExpired = r.expires && r.expires < now;
    msg += `${statusIcon(r.status)}${isExpired ? '⏰' : ''} ...${r.hint}  ${(r.label || '').padEnd(20).substring(0, 20)}  ${r.product.padEnd(8)}  bis ${exp}\n`;
  }
  msg += '```';
  return ephemeral(msg);
}

// --- info ---

async function infoKey(opts, env) {
  const hint = opts.hint;
  const row = await env.LICENSE_DB.prepare(
    'SELECT id, hint, label, status, product, days, max_devices, created, expires FROM tool_licenses WHERE hint = ? OR label LIKE ? LIMIT 1'
  ).bind(hint, '%' + hint + '%').first();

  if (!row) return ephemeral('❌ Key nicht gefunden.');

  const devices = await env.LICENSE_DB.prepare(
    'SELECT device, first_seen, last_seen FROM tool_devices WHERE license_id = ?'
  ).bind(row.id).all();

  const created = row.created ? new Date(row.created * 1000).toLocaleString('de-DE') : '—';
  const expires = row.expires ? new Date(row.expires * 1000).toLocaleString('de-DE') : '—';
  const now = Math.floor(Date.now() / 1000);
  const isExpired = row.expires && row.expires < now;
  const daysLeft = row.expires ? Math.max(0, Math.ceil((row.expires - now) / 86400)) : 0;

  let msg = `🔑 **Key-Info: ...${row.hint}**\n\n`;
  msg += `**Label:** ${row.label || '—'}\n`;
  msg += `**Status:** ${row.status}${isExpired ? ' (abgelaufen)' : ''}\n`;
  msg += `**Produkt:** ${row.product}\n`;
  msg += `**Erstellt:** ${created}\n`;
  msg += `**Ablauf:** ${expires}${!isExpired && daysLeft > 0 ? ` (${daysLeft} Tage)` : ''}\n`;
  msg += `**Max. Geräte:** ${row.max_devices}\n`;

  if (devices.results.length) {
    msg += `\n**Geräte (${devices.results.length}):**\n`;
    for (const d of devices.results) {
      const ls = d.last_seen ? new Date(d.last_seen * 1000).toLocaleString('de-DE') : '—';
      msg += `\`${d.device.substring(0, 16)}...\` — zuletzt ${ls}\n`;
    }
  } else {
    msg += `\n**Geräte:** keine aktiviert\n`;
  }

  return ephemeral(msg);
}

// --- block / unblock ---

async function setStatus(opts, env, newStatus) {
  const hint = opts.hint;
  const row = await env.LICENSE_DB.prepare(
    'SELECT id, hint, label FROM tool_licenses WHERE hint = ? OR label LIKE ? LIMIT 1'
  ).bind(hint, '%' + hint + '%').first();

  if (!row) return ephemeral('❌ Key nicht gefunden.');

  await env.LICENSE_DB.prepare('UPDATE tool_licenses SET status = ? WHERE id = ?')
    .bind(newStatus, row.id).run();

  const icon = newStatus === 'blocked' ? '🔴' : '🟢';
  return ephemeral(`${icon} Key **...${row.hint}** (${row.label}) ist jetzt **${newStatus}**.`);
}

// --- delete ---

async function deleteKey(opts, env) {
  const hint = opts.hint;
  const row = await env.LICENSE_DB.prepare(
    'SELECT id, hint, label FROM tool_licenses WHERE hint = ? OR label LIKE ? LIMIT 1'
  ).bind(hint, '%' + hint + '%').first();

  if (!row) return ephemeral('❌ Key nicht gefunden.');

  await env.LICENSE_DB.prepare('DELETE FROM tool_devices WHERE license_id = ?').bind(row.id).run();
  await env.LICENSE_DB.prepare('DELETE FROM tool_licenses WHERE id = ?').bind(row.id).run();

  return ephemeral(`🗑️ Key **...${row.hint}** (${row.label}) wurde gelöscht.`);
}

// --- helper: ephemeral response ---

function ephemeral(content) {
  return {
    type: 4,
    data: { content, flags: 64 } // EPHEMERAL: nur fuer den command-user sichtbar
  };
}

// --- Command Registration Script ---
// Einmal ausfuehren um die Commands bei Discord zu registrieren:
//
//   node -e "
//     const cmd = require('./key-commands.js').KEY_COMMAND;
//     fetch('https://discord.com/api/v10/applications/CLIENT_ID/guilds/GUILD_ID/commands', {
//       method: 'POST',
//       headers: { Authorization: 'Bot TOKEN', 'Content-Type': 'application/json' },
//       body: JSON.stringify(cmd)
//     }).then(r => r.json()).then(console.log);
//   "
//
// Oder im zintix-service Worker in die cmds-Liste einfuegen.
