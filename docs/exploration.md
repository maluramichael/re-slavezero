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

`u32 Breite | u32 Höhe | u32 Bilder | u32 Flags`, danach je Bild alle Bildpunkte. Flags: `0x8` Verkleinerungsstufen (bis die kürzere Seite 1 ist), `0x200` 32 Bit, `0x800` 8 Bit, sonst 16 Bit. Damit passt die Größe aller 1552 Dateien auf das Byte (`tools/formats.py`). Die Zeilen stehen von unten nach oben (belegt an Schrift und Logos).

Farbformate: 32 Bit sind die Bytes B, G, R, A (belegt), `0x80` ist ARGB1555 (belegt an `i_menu_dialogback.tex`). Laut fremder Quelle (`quellen.md`), noch nicht selbst geprüft: `0x100` ARGB4444, ohne beides RGB565.

### Spielwerte

Die INI-Dateien nennen je Skript einen Abschnitt (`[zPlayer]`, `[zBullet]`, `[zBoss1]` ...). `[Main Options]` legt die Reihenfolge der Karten fest, `[Mission Chunk Names]` die Missionsnamen. Die Engine liest zur Laufzeit die `.dat` aus der Installation.

### Tabellen (`.dat`), belegt an `strings.dat`

Kopf aus sieben `u32` (0, 0, 16, 1, Bytes der Texte, Zahl der Abschnitte, Zahl der Einträge), danach Sätze:

| Satz | Aufbau |
|---|---|
| Abschnitt | `u32 1`, `u32 Länge`, `u32 0`, Name |
| Eintrag | `u32 2`, `u32 Länge Schlüssel`, `u32 Länge Wert`, Schlüssel, Wert |

Die Längen zählen das abschließende Nullbyte mit, Texte sind Latin-1. `strings.dat` hat einen Abschnitt `English` mit 417 Einträgen; die Menütexte heißen `MENU_TEXT_<Name>` und `MENU_HELP_TEXT_<Name>`.

### Schrifttabelle (`Data/i_font_menu.txt`)

Zeile 1 Zellenhöhe, Zeile 2 Breite des Leerzeichens (beide in Texeln von `i_font_menu.tex`), danach je Zeichen `Zeichen x y Breite`. Groß- und Kleinbuchstaben zeigen auf dieselbe Zelle, `^` ist der Mauszeiger des Menüs. Zeilen mit `#` ohne drei Zahlen sind Befehle (Lauftexte, nicht gelesen).

### Menüobjekte in `.reg`

Im Chunk vom Typ 201 steht je Objekt `u32 5`, Name (32 Bytes), 4x4-Matrix aus `float` mit der Lage in der letzten Zeile. Die Engine liest daraus `menu_origin` (Auge) und die Schaltflächen (`main_*`, `new_game_*`, `options_*`) aus `r_startupMenuIncludeRegion.reg`; der Rest des Satzes ist offen.

### Ton

`.wv2` beginnt mit `WAV2`, danach unter anderem die Abtastrate (22050). Kompression: unbekannt. Sprache, Musik und Umgebung hängen daran.

## Original-Programm

- Engine laut `readme.txt`: "Ecstasy Engine".
- `SlaveZero.exe` (368 KB, Linker 5.10) exportiert 382 Symbole. Keine Videodateien auf der CD; die Zwischensequenzen laufen vermutet in der Engine (`zFMA.dll`, Regionen `r_fma_*`).
- Die Spiellogik steckt in 107 DLLs unter `Scripts/`: je Gegner, Waffe und Ablauf eine (`zPlayer`, `zPath`, `zTrigger`, `zBoss1`, `wHud`, `wCamera` ...). Die Engine schreibt deren Verhalten neu; die Originale werden nur gelesen.
- Renderer als eigene DLLs: `d3d.dll`, `3dfx.dll`, `3DeepGlide.dll`. `szOptions.ini` nennt den Renderer (`Renderer DLL=`), jede exportiert 33 Funktionen `hwAPI_*`.
- Das Original läuft nativ auf heutigem Windows 11, ohne Wine und ohne 3D-Karte: `d3d.dll` über dgVoodoo 2 auf WARP. Nötig ist eine Änderung im Speicher (Taktmessung mit `cli` bei `0x41d840`). Daraus kommen die Vergleichsbilder, siehe `oracle.md`.
- Die Karte steht in `szOptions.ini` unter `Level Zip Name`; leer startet den Vorspann `m00_intro`, `m00_startup` ist das Hauptmenü.

## Hauptmenü

Stand 18.12.2026, gemessen an Bildern des Originals (`oracle.md`), umgesetzt in `engine/menu/`.

- Das Menü ist die Karte `m00_startup`: eine 3D-Szene, davor 3D-Texte, die `wHud.dll` erzeugt. Die Kamera blickt von `menu_origin` entlang +x mit 90 Grad Bildwinkel: in Abstand 10 sind es 32 Pixel je Einheit.
- Texel zu Pixel (640x480): Menüeinträge 0,625 breit und 0,625 x 4/3 hoch, Rückfrage 0,7, Hilfetext 0,35, Mauszeiger 1. Einträge stehen mittig auf ihrem Ankerpunkt, der Hilfetext links bei x = 20.
- Das Original (Direct3D 6) tastet Texturen an ganzen Pixelkoordinaten ab, nicht in der Pixelmitte. Ohne das liegt der helle Eintrag um einen halben Pixel daneben.
- Farben (`zButton.dll`, an Pixeln geprüft): gewählt (0,2 | 0,9 | 0), nicht gewählt (0 | 0,25 | 0), Hilfetext (0,2 | 1 | 0), Frage rot. Der Wechsel geht je Bild um ein Drittel zum Ziel.
- Maus wählt, Enter löst aus. Neues Spiel führt zur Schwierigkeit (Easy, Medium, Hard, Back), Beenden fragt nach (vorgewählt "No"). Die Tafel dahinter ist die Farbe aus `i_menu_dialogback.tex`.
- Logo und Rechtszeile sind im Original Objekte der Szene; die Engine zeichnet `i_logo_infogrames_small.tex` und `i_legal.tex` flach an den gemessenen Stellen.
- Abweichungen der Engine: Die 3D-Szene dahinter fehlt noch (Schritt 4). Ein Mausklick löst ebenfalls aus, Esc führt zurück. "Load Game", "Multiplayer" und die drei Seiten der Optionen sind ohne Funktion.

## Offen

- Innerer Aufbau der Chunks (Geometrie, Animation, Kollision, Platzierung der Gegner).
- Farbformate `0x100` und RGB565, 8-Bit-Texturen, Kompression von `.wv2`.
