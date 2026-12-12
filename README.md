# ZINTIX-COD

DMA-Projekt fuer Call of Duty (Warzone).  Stand: Schritt 1, Probe.

- `ZintixCod/SDK/CodSDK.h`: Offsets und Entschluesselung, unveraendert aus `docs/offsets-source.md`.
- `ZintixCod/UI/zintix_menu.h`: Menue-Vorlage (ImGui), noch nicht eingebunden.
- `ZintixCod/Main.cpp`: Probe. Gibt PE-Zeitstempel, die Entschluesselungskette und die Kamera aus und schreibt `cod-probe.log`.

Start: `ZintixCod.exe [prozessname]` (Standard `cod.exe`) auf dem zweiten PC mit laufendem Spiel.
