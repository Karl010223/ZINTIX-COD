# Discord /cod Command

Slash-Commands fuer Zintix COD direkt aus Discord.

## Commands

| Command | Beschreibung |
|---------|-------------|
| `/cod key create <label> [produkt] [tage] [geraete]` | Neuen Key erstellen |
| `/cod key list [status]` | Keys auflisten (aktiv/gesperrt/abgelaufen/alle) |
| `/cod key info <hint>` | Key-Details anzeigen (Geraete, Ablauf, etc.) |
| `/cod key block <hint>` | Key sperren |
| `/cod key unblock <hint>` | Key entsperren |
| `/cod key delete <hint>` | Key loeschen |

Nur fuer Admins sichtbar. Antworten sind ephemeral.

## Setup

### 1. Command registrieren

```bash
DISCORD_BOT_TOKEN=dein-token DISCORD_CLIENT_ID=deine-app-id DISCORD_GUILD_ID=dein-server node discord/register-commands.js
```

### 2. Handler einbauen

Im zintix-service Worker interaction handler:

```js
// import { handleCodCommand } from './key-commands.js';

if (name === 'cod') {
  const result = handleCodCommand(interaction, env);
  return new Response(JSON.stringify(result), {
    headers: { 'Content-Type': 'application/json' }
  });
}
```

### 3. LICENSE_DB Binding

Workers → zintix-service → Settings → Bindings → D1:
- Name: `LICENSE_DB`
- Database: `zintix-licenses` (db9a6829-e27a-47c1-8aa3-037f0ecdbd77)
