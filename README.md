# ZINTIX-COD

DMA-Projekt fuer Call of Duty (Warzone).  Stand: Schritt 1, Probe.

- `ZintixCod/SDK/CodSDK.h`: Offsets und Entschluesselung, unveraendert aus `docs/offsets-source.md`.
- `ZintixCod/UI/zintix_menu.h`: Menue-Vorlage (ImGui), noch nicht eingebunden.
- `ZintixCod/Main.cpp`: Probe. Gibt PE-Zeitstempel, Entschluesselungskette, Kamera und eine Spieler-Messung (Server-Culling: Distanz-Buckets, Alter der Position) aus und schreibt `cod-probe.log`.
- `ZintixCod/SDK/Entities.h`: Culling-Helfer (`CullTracker`), getestet mit `tests/cull_test.cpp`.

Start: `ZintixCod.exe [prozessname]` (Standard `cod.exe`) auf dem zweiten PC mit laufendem Spiel.
