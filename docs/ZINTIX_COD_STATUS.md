# ZINTIX COD — Status & Offsets

## Build: 0x6B0296AE (Steam, 22.11.2026)

### Funktionierende Offsets (Dev + Vyper bestätigt)

| Kategorie | Offset | Wert | Quelle | Typ |
|-----------|--------|------|--------|-----|
| player::size | Struct-Schrittweite | 0x3080 | Dev | - |
| player::valid | Spieler aktiv | 0x10B5 | Dev | uint8 |
| player::pos | Zeiger auf Position | 0x8B0 | Dev | uint64 ptr |
| player::pos_data | vec3 bei *pos+X | 0xF8 | Dev | vec3 |
| player::team | Team-Nummer | 0x88C | Dev | uint8 |
| player::name_index | Index in name_array | 0x3038 | Dev | int32 |
| camera::base | Global → Zeiger | 0xE30ADE0 | Dev+Vyper | uint64 ptr |
| camera::pos | camPtr + X → vec3 | 0x20C | Dev | vec3 direkt |
| camera::angles | camPtr + X → vec2 | 0x218 | Dev | vec2 direkt |
| local::index | clientInfo + X → Zeiger | 0x138EA0 | Dev | uint64 ptr |
| local::index_pos | *zeiger + X → int | 0x470 | Dev | int32 |
| ref_def | Global | 0xE7C8828 | Vyper | Key3 |
| name_array::ptr | Global (unbestätigt) | 0xE87E168 | Vyper | uint64 ptr |
| name_array::size | Entry-Größe | 0xD0 | Dev | - |
| name_array::entry_name | char[36] | 0x10 | Dev | string |
| name_array::entry_health | int32, 0-250 | 0x90 | Dev | int32 |
| name_array::entry_alive | int (prestige) | 0x78 | Dev | int32 |
| bone::base_pos | clientInfo + X → vec3 | 0x16E78 | Dev | vec3 |
| bone::size | DObj Schrittweite | 0x1D8 | Dev | - |
| bone::offset | Zeiger in Bildpuffer | 0xE0 | Dev | uint64 ptr |
| bone::timestamp | Bildtakt (Frische) | 0xDC | Dev | int32 |

### Bone-Indizes
HELMET=8, HEAD=7, NECK=6, CHEST=5, MID=4, TUMMY=3, PELVIS=2

### Decrypt
- **client_info**: Direkte Arithmetik, kein switch
- **client_base**: switch((peb >> 0x1E) & 0xF), 16 cases
- **bone_base**: switch((~peb >> 0xC) & 0xF), 16 cases
- **BUGFIX**: bone_base case 0 braucht `neg rdx` (fehlte im Fremdsatz)
- **Camera**: DIREKT lesen, NICHT verschlüsselt!
- **Health**: Im name_array, NICHT im Player-Struct!

### Nicht verfügbar
- player::stance — Quelle markiert als "error dont used"
- player::weapon_index — Struct umgebaut, alte Offsets nicht ableitbar

### Wichtige Hinweise vom Dev
1. Camera pos ist DIREKT bei camPtr+0x20C, viewAngles bei +0x218
2. Local index: ZWEI Schritte (Zeiger lesen, dann int bei +0x470)
3. Health im name_array bei +0x90, Band 0-250 (Perk geht bis 150)
4. Bone base_pos (0x16E78) ist in clientInfo, NICHT im bone entry
5. Bone Bildpuffer wechselt JEDES Bild → Zeitstempel-Gate bei +0xDC nötig
6. name_array::ptr (0xE87E168) ist UNBESTÄTIGT — Test: entry+0x10 als Text lesen

### Architektur
- DMA via FPGA (MemProcFS/vmmdll)
- DirectX11 Overlay mit ImGui
- Config-Sync per WebSocket vom Cloudflare Webmenu
- Aim Device: KMBox B+/Net, Makcu, Arduino (Serial)

### Git Repo
- https://github.com/Karl010223/ZINTIX-COD
- CI: GitHub Actions → Discord Webhook

### Webmenu
- URL: https://zintix-webmenu.karlhecht10.workers.dev
- Lizenz-Key: siehe Cloudflare D1 (zintix-licenses)
