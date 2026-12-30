[Exploration](../exploration.md)

## Original-Programm

- Engine laut `readme.txt`: "Ecstasy Engine".
- `SlaveZero.exe` (368 KB, Linker 5.10) exportiert 382 Symbole. Keine Videodateien auf der CD; die Zwischensequenzen laufen vermutet in der Engine (`zFMA.dll`, Regionen `r_fma_*`).
- Die Spiellogik steckt in 107 DLLs unter `Scripts/`: je Gegner, Waffe und Ablauf eine (`zPlayer`, `zPath`, `zTrigger`, `zBoss1`, `wHud`, `wCamera` ...). Die Engine schreibt deren Verhalten neu; die Originale werden nur gelesen.
- Renderer als eigene DLLs: `d3d.dll`, `3dfx.dll`, `3DeepGlide.dll`. `szOptions.ini` nennt den Renderer (`Renderer DLL=`), jede exportiert 33 Funktionen `hwAPI_*`.
- Das Original läuft nativ auf heutigem Windows 11, ohne Wine und ohne 3D-Karte: `d3d.dll` über dgVoodoo 2 auf WARP. Nötig ist eine Änderung im Speicher (Taktmessung mit `cli` bei `0x41d840`). Daraus kommen die Vergleichsbilder, siehe `oracle.md`.
- Die Karte steht in `szOptions.ini` unter `Level Zip Name`; leer startet den Vorspann `m00_intro`, `m00_startup` ist das Hauptmenü.

### Funktionen für die Skripte

Stand 22.12.2026. Belegt: Jedes Skript bekommt mit der Nachricht zum Anlegen (0) und zum neuen Setzen (12) einen Zeiger auf eine Tabelle bei `0x4e3358` in `SlaveZero.exe`. Sie wird erst zur Laufzeit gefüllt. Am laufenden Original ausgelesen (`tools/oracle.py script_api`): 369 Einträge, jeder zeigt auf eine exportierte Funktion, die Namen stammen also vom Original. Wichtig für den Ton: `+0x350` bis `+0x3b0` sind die Audio-Funktionen (`AudioUnload` bis `AudioSetListenerOrientation`), `+0x57c` ist `SetSFXVolume`, `+0x584` `SetMusicVolume`. Die ganze Tabelle, die Namen der Funktionen in den Skript-DLLs und das Ghidra-Projekt liegen im privaten Repo `re-slavezero-ghidra`.
