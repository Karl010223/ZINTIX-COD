# ZINTIX-COD

DMA-Projekt fuer Call of Duty (Warzone).

## Struktur

- `ZintixCod/SDK/CodSDK.h`: Offsets und Entschluesselung (Steam 0x6A6D4AEF).
- `ZintixCod/SDK/Entities.h`: Entity-Helfer, CullTracker (Server-Culling-Erkennung).
- `ZintixCod/ESP/EspMath.h`: W2S-Projektion, Box-Berechnung, Bone-Positionen.
- `ZintixCod/ESP/Renderer.h`: Spieler-ESP (Box/Corner/3D, Skeleton, Name, Distanz, Health, Plates, Weapon, Snaplines), 2D-Radar, FOV-Kreis, World-ESP (Loot, Supply Drops). Server-Culling-aware: stale Spieler werden ghost-gezeichnet oder ausgeblendet.
- `ZintixCod/ESP/Aimbot.h`: Zielauswahl (Fadenkreuz/Distanz/HP), Multi-Bone-Targeting, 3 Smoothing-Modi (Advanced/Basic/Aim-Path), Prediction, Recoil-Kompensation.
- `ZintixCod/UI/zintix_menu.h`: ImGui-Menue mit allen Einstellungen (DE/EN).
- `ZintixCod/Main.cpp`: Probe-Tool. Verbindet per DMA, testet Offsets und Entschluesselung.
- `tests/cull_test.cpp`: Unit-Test fuer CullTracker.

## Server-Culling

Warzone streamt nur Spieler in Reichweite und Sichtlinie. Ferne Spieler fehlen oder behalten eine eingefrorene Position. Der CullTracker erkennt eingefrorene Positionen am Alter der letzten Bewegung:
- unter 2s: normal gezeichnet (kann auch stehender Spieler sein)
- 2-10s: ghost-modus (alpha 30%), wahrscheinlich nicht mehr gestreamt
- ueber 10s: ausgeblendet, server hat aufgehoert zu streamen

## Build

Visual Studio 2022, C++20, x64. `ZintixCod.exe [prozessname]` (Standard `cod.exe`).
CI: Push auf main baut automatisch und postet ins Discord (Webhook als Secret ZINTIX_DISCORD_WEBHOOK).
