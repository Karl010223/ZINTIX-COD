// Registriert den /cod Slash-Command bei Discord.
// Einmal ausfuehren:  node register-commands.js
//
// Env-Variablen:
//   DISCORD_BOT_TOKEN  — Bot-Token
//   DISCORD_CLIENT_ID  — Application ID
//   DISCORD_GUILD_ID   — Server-ID (optional, fuer guild-commands)

const TOKEN = process.env.DISCORD_BOT_TOKEN;
const APP   = process.env.DISCORD_CLIENT_ID;
const GUILD = process.env.DISCORD_GUILD_ID;

if (!TOKEN || !APP) {
  console.error('DISCORD_BOT_TOKEN und DISCORD_CLIENT_ID muessen gesetzt sein.');
  process.exit(1);
}

const COD_COMMAND = {
  name: 'cod',
  description: 'Zintix COD verwalten',
  description_localizations: { 'en-US': 'Manage Zintix COD', 'en-GB': 'Manage Zintix COD' },
  default_member_permissions: '8',
  dm_permission: false,
  options: [
    {
      type: 2, name: 'key', description: 'Lizenz-Keys verwalten',
      options: [
        {
          type: 1, name: 'create', description: 'Neuen Key erstellen',
          options: [
            { type: 3, name: 'label', description: 'Kundenname / Label', required: true, max_length: 100 },
            { type: 3, name: 'produkt', description: 'Produkt', required: false, choices: [
              { name: 'Zintix Flasher', value: 'flasher' },
              { name: 'Rob Run', value: 'rob-run' },
              { name: 'Alle Produkte', value: 'all' }
            ]},
            { type: 4, name: 'tage', description: 'Laufzeit in Tagen (Standard: 30)', required: false, min_value: 1, max_value: 36500 },
            { type: 4, name: 'geraete', description: 'Max. Geraete (Standard: 1)', required: false, min_value: 1, max_value: 10 }
          ]
        },
        {
          type: 1, name: 'list', description: 'Keys auflisten',
          options: [
            { type: 3, name: 'status', description: 'Filter', required: false, choices: [
              { name: 'Aktiv', value: 'active' }, { name: 'Gesperrt', value: 'blocked' },
              { name: 'Abgelaufen', value: 'expired' }, { name: 'Alle', value: 'all' }
            ]}
          ]
        },
        { type: 1, name: 'info', description: 'Key-Details', options: [
          { type: 3, name: 'hint', description: 'Letzte 4 Zeichen oder Label', required: true }
        ]},
        { type: 1, name: 'block', description: 'Key sperren', options: [
          { type: 3, name: 'hint', description: 'Key-Hint oder Label', required: true }
        ]},
        { type: 1, name: 'unblock', description: 'Key entsperren', options: [
          { type: 3, name: 'hint', description: 'Key-Hint oder Label', required: true }
        ]},
        { type: 1, name: 'delete', description: 'Key loeschen', options: [
          { type: 3, name: 'hint', description: 'Key-Hint oder Label', required: true }
        ]}
      ]
    }
  ]
};

const url = GUILD
  ? `https://discord.com/api/v10/applications/${APP}/guilds/${GUILD}/commands`
  : `https://discord.com/api/v10/applications/${APP}/commands`;

fetch(url, {
  method: 'POST',
  headers: { Authorization: `Bot ${TOKEN}`, 'Content-Type': 'application/json' },
  body: JSON.stringify(COD_COMMAND)
}).then(async r => {
  const body = await r.json();
  if (r.ok) console.log('Command /cod registriert (ID:', body.id + ')');
  else console.error('Fehler:', r.status, body);
});
