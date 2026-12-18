# Exploration

Stand 18.12.2026, Grundlage ist die CD-Fassung. "Belegt" heißt aus den Dateien gelesen, "vermutet" ist eine Annahme.

## Die CD

- Die Spieldaten liegen offen unter `SETUP/InstData/GameData/`: `COMMON/` (Programm, Skripte, Daten, Missionen), je Sprache `data/vo*.zip`, `MUSIC/data/music.zip`.
- `TOOLS/Ini/` enthält die Spielwerte als Klartext (`SlaveZero.ini`, `SlaveZeroEasy.ini`, `SlaveZeroHard.ini`, `SlaveZeroMulti.ini`, `strings.ini`, `audio.ini`, `Emitters.ini`, `reverb.ini`, `szDestructible.ini`), `TOOLS/Tools/` Werkzeuge der Entwickler (`ini2dat`, `MAKEWAD`, `WADEDIT`, `Texer`, `wavebake`). Die Werkzeuge wurden nicht gestartet.
- Die GOG-Fassung ist noch nicht verglichen.

## Daten

| Archiv | Inhalt |
|---|---|
| `Data/textures.zip` | 1552 `.tex` |
| `Data/Gallery.zip` | 661 `.con`, 21 `.reg`, 1 `.bp` (Modelle, vermutet) |
| `Data/dat.zip` | 13 `.dat`, übersetzte Fassungen der INI-Dateien |
| `Data/audio.zip`, `ambient.zip` | `.wav` und `.wv2` |
| `Missions/*.zip` | 51 Archive: je Abschnitt `.reg`, `_uberchunk.con`, `blueprint.bp` |

Alle Archive sind gewöhnliche ZIP-Dateien, die Einträge liegen teils gespeichert, teils gepackt.

## Formate

### Chunk-Container (`.con`, `.reg`, `.bp`), belegt

`"CHCH" | u32 Größe | u32 Typ | Inhalt`, die Größe zählt den ganzen Chunk mit Kopf. Eine Datei ist eine Folge solcher Chunks (`_uberchunk.con` hat viele hintereinander). `tools/formats.py` prüft das über alle 2169 Dateien dieser Art.

| Endung | Typen auf oberster Ebene |
|---|---|
| `.con` | 100, 101 |
| `.reg` | 200, 201, 205, 213 |
| `.bp` | 303 |

Innen (noch nicht gelesen): verschachtelte Paare `u32 Größe | u32 Typ` mit Namen fester Länge (32 Bytes), 3x4- oder 4x4-Matrizen aus `float`. Bedeutung der Typen: offen.

### Texturen (`.tex`), Aufbau belegt

`u32 Breite | u32 Höhe | u32 Bilder | u32 Flags`, danach je Bild alle Bildpunkte. Flags: `0x8` Verkleinerungsstufen (bis die kürzere Seite 1 ist), `0x200` 32 Bit, `0x800` 8 Bit, sonst 16 Bit. Damit passt die Größe aller 1552 Dateien auf das Byte (`tools/formats.py`). Farbreihenfolge laut fremder Quelle (`quellen.md`), noch nicht selbst geprüft: `0x100` ARGB4444, `0x80` ARGB1555, ohne beides RGB565, 32 Bit ARGB8888.

### Spielwerte

Die INI-Dateien nennen je Skript einen Abschnitt (`[zPlayer]`, `[zBullet]`, `[zBoss1]` ...). `[Main Options]` legt die Reihenfolge der Karten fest, `[Mission Chunk Names]` die Missionsnamen. Die Engine liest zur Laufzeit die `.dat` aus der Installation; ihr Aufbau ist offen.

### Ton

`.wv2` beginnt mit `WAV2`, danach unter anderem die Abtastrate (22050). Kompression: unbekannt. Sprache, Musik und Umgebung hängen daran.

## Original-Programm

- Engine laut `readme.txt`: "Ecstasy Engine".
- `SlaveZero.exe` (368 KB, Linker 5.10) exportiert 382 Symbole. Keine Videodateien auf der CD; die Zwischensequenzen laufen vermutet in der Engine (`zFMA.dll`, Regionen `r_fma_*`).
- Die Spiellogik steckt in 107 DLLs unter `Scripts/`: je Gegner, Waffe und Ablauf eine (`zPlayer`, `zPath`, `zTrigger`, `zBoss1`, `wHud`, `wCamera` ...). Die Engine schreibt deren Verhalten neu; die Originale werden nur gelesen.
- Renderer als eigene DLLs: `d3d.dll`, `3dfx.dll`, `3DeepGlide.dll`. `szOptions.ini` nennt den Renderer (`Renderer DLL=`), jede exportiert 33 Funktionen `hwAPI_*`.
- Das Original läuft nativ auf heutigem Windows 11, ohne Wine und ohne 3D-Karte: `d3d.dll` über dgVoodoo 2 auf WARP. Nötig ist eine Änderung im Speicher (Taktmessung mit `cli` bei `0x41d840`). Daraus kommen die Vergleichsbilder, siehe `oracle.md`.
- Die Karte steht in `szOptions.ini` unter `Level Zip Name`; leer startet den Vorspann `m00_intro`, `m00_startup` ist das Hauptmenü.

## Offen

- Innerer Aufbau der Chunks (Geometrie, Animation, Kollision, Platzierung der Gegner).
- Farbformat der Texturen, Aufbau der `.dat`, Kompression von `.wv2`.
