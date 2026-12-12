# Discord Key-Management

Slash-Commands fuer Lizenz-Key-Verwaltung direkt aus Discord.

## Commands

| Command | Beschreibung |
|---------|-------------|
| `/key create <label> [produkt] [tage] [geraete]` | Neuen Key erstellen |
| `/key list [status]` | Keys auflisten (aktiv/gesperrt/abgelaufen/alle) |
| `/key info <hint>` | Key-Details anzeigen (Geraete, Ablauf, etc.) |
| `/key block <hint>` | Key sperren |
| `/key unblock <hint>` | Key entsperren |
| `/key delete <hint>` | Key loeschen |

Alle Commands sind nur fuer Admins sichtbar (ADMINISTRATOR-Berechtigung).
Antworten sind ephemeral (nur fuer dich sichtbar).

## Setup

### 1. Command bei Discord registrieren

```bash
DISCORD_BOT_TOKEN=dein-token DISCORD_CLIENT_ID=deine-app-id DISCORD_GUILD_ID=dein-server node discord/register-commands.js
```

### 2. Handler in den zintix-service einbauen

In deinem zintix-service Worker, im Interaction-Handler wo die anderen Commands verarbeitet werden:

```js
// Am Anfang der Datei:
// import { handleKeyCommand } from './key-commands.js';
// oder den Code direkt einfuegen.

// Im interaction handler (wo name === 'gutschein' etc. geprueft wird):
if (name === 'key') {
  // env braucht LICENSE_DB binding zur zintix-licenses D1
  const result = handleKeyCommand(interaction, env);
  return new Response(JSON.stringify(result), {
    headers: { 'Content-Type': 'application/json' }
  });
}
```

### 3. LICENSE_DB Binding hinzufuegen

Im zintix-service Worker Settings ein neues D1-Binding anlegen:
- Name: `LICENSE_DB`
- Database: `zintix-licenses` (db9a6829-e27a-47c1-8aa3-037f0ecdbd77)

Oder den bestehenden `LICENSES` Service-Binding nutzen und die DB-Calls durch fetch-Calls ersetzen.
