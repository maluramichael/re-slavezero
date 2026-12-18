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

Innen stehen verschachtelte Sätze `u32 Typ | u32 Länge | Daten`, die Länge zählt nur die Daten. Aufbau von `.con` und `.reg` unten.

### Texturen (`.tex`), Aufbau belegt

`u32 Breite | u32 Höhe | u32 Bilder | u32 Flags`, danach je Bild alle Bildpunkte. Flags: `0x8` Verkleinerungsstufen (bis die kürzere Seite 1 ist), `0x200` 32 Bit, `0x800` 8 Bit, sonst 16 Bit. Damit passt die Größe aller 1552 Dateien auf das Byte (`tools/formats.py`). Die Zeilen stehen von unten nach oben (belegt an Schrift und Logos).

Farbformate: 32 Bit sind die Bytes B, G, R, A (belegt), `0x80` ist ARGB1555 (belegt an `i_menu_dialogback.tex`). `0x800` ist 8 Bit Graustufe. Weitere Formate kommen in den Daten nicht vor. Flags zum Mischen: `0x1` Alpha, `0x4` addieren, `0x40` halbe Deckung.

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

### Level (`.reg`)

Kopf `"CHCH" | u32 Dateilänge`, danach Sätze. Belegt: bei allen `.reg` der 51 Missionen stimmt die Länge und jeder Satztyp ist bekannt (Test `level_all_regions_and_textures_load`). Die Typen stammen aus dem Lader des Programms (`0x42fb60`).

| Typ | Inhalt |
|---|---|
| 200 | feste Objekte, je 132 Bytes |
| 201 | bewegliche Objekte, je 132 Bytes |
| 202 | Verweissätze der festen Objekte, je 32 Bytes |
| 203, 204, 205 | Namen: Skripte, Objekte, Sichtlisten |
| 206 | Octree, je 0x60 Bytes |
| 207, 208 | Listen aus `u32` |
| 209, 210 | Lichtkarten: Köpfe je 52 Bytes, Bildpunkte je `u16` |
| 211 | Eckfarben, kommt in den Daten nicht vor |
| 212 | Eigenschaften der Objekte |
| 213 | Umgebung der Region, 24 Bytes |

Objekt (200 und 201):

| Ab Byte | Inhalt |
|---|---|
| 12 | `u32` Flags, `0x40` = wird nicht gezeichnet (`0x431ab7`) |
| 16 | Name des Modells, 32 Bytes |
| 48 | 4x4-Matrix aus `float`, zeilenweise, Lage in der letzten Zeile |
| 112 | beweglich: Index des Skriptnamens (untere 16 Bit) und des Objektnamens (obere) |
| 120 | beweglich: Lage der Eigenschaften in 212 |
| 124 | fest: Index des Verweissatzes |

Verweissatz: ab Byte 16 steht die Nummer der ersten Lichtkarte des Objekts, -1 ohne. Jedes Polygon hat eine eigene. Die Reihenfolge ist die der Polygone, Kindmodelle danach (vermutet, die Bilder passen dazu).

Kopf einer Lichtkarte: `u32` Lage der Bildpunkte in `u16`-Schritten, ab Byte 4 vier Paare (u, v) aus `float` für die Ecken, Byte 44 die Größe (obere vier Bit log2 der Breite, untere log2 der Höhe), Byte 45 Flags (offen). Bildpunkte sind ARGB1555. Welches Paar zu welcher Ecke gehört, wenn ein Polygon mehr als vier hat, ist offen (die Engine zählt reihum).

`r_00_sky.reg` ist der Himmel, er wird zuerst und ohne Tiefe gezeichnet (vermutet). Regionen mit `MenuIncludeRegion` im Namen sind die Menütafeln, sie liegen abseits des Levels.

### Modelle (`.con`)

Blöcke `"CHCH" | u32 Länge des Blocks`, je ein Vorlagensatz (Typ 100 fest, 101 beweglich). Ein Modell kommt nach Namen aus `_uberchunk.con` der Mission, sonst aus `Data/Gallery.zip` als `<Name>.con` (Fahrzeuge, Aufsammelbares, Fußvolk). Sätze im Modell:

| Typ | Inhalt |
|---|---|
| 100, 101 | Kindmodell |
| 102 | Name, 32 Bytes |
| 103 | 4x4-Matrix und `u32` Flags |
| 117 | Polygone je 40 Bytes: Normale (3 `float`) und Abstand, Byte 16 Flags, Byte 17 Zahl der Ecken, ab 20 erste Ecke (`u32`), ab 24 Hüllkugel |
| 118 | Punkte je 24 Bytes: Lage, Normale |
| 119 | Ecken je 12 Bytes: u, v, `u32` Punkt |
| 120 | Texturname je Polygon, 32 Bytes; leer heißt `phoney64` |
| 104 bis 116, 121, 125 | Animation und Weiteres, offen |

Die Matrix der Wurzel ist die Lage beim Bauen und wird nicht angewandt, es gilt die des Objekts. Ein Kind liegt relativ zum Elternteil: `Welt = Kind x Eltern` (Zeilenvektoren).

Polygonflags: `0x4` von beiden Seiten sichtbar, `0x8` halb durchsichtig, `0x10` ohne Licht. Rückseite heißt: `Normale · (Kamera - erste Ecke) <= 0`. Die übrigen Bits sind offen. Die Zeilen der Texturen liegen von unten nach oben, gezeichnet wird mit `1 - v`.

Ohne Modell bleiben in `m01_a` sieben Namen (`flashing light`, `center orange spot`, `oldone chair omni` ...), vermutet Lichtquellen und Helfer.

### Zeichnen und Licht

Aus dem Zeichencode (`0x423070`, `0x423240`) gelesen: Texturflag `0x1` mischt nach Alpha, `0x4` addiert, `0x40` halbiert die Deckung, Polygonflag `0x8` halbiert sie auch.

Gemessen an Bildern des Originals (`oracle.md`):

- Flächen mit Lichtkarte: Textur x Lichtkarte, ohne Verdopplung.
- Flächen ohne Lichtkarte und ohne Flag `0x10` beleuchtet das Original je Eckpunkt aus den Lichtquellen (`0x4347f0`, nicht weiter gelesen). Die Engine rechnet Textur x 0,2.

Offen: animierte Texturen (die Engine zeigt das erste Bild, am Neonschild in `m01_a` sichtbar), Verkleinerungsstufen, Nebel.

### Kamera

Das Original hält sie ab `0x4e28c0`: 4x4-Matrix mit den Spalten rechts, oben, vorne (dort ist y oben), dazu die Lage in Weltkoordinaten (z oben). Bildwinkel 90 Grad in der Breite (Brennweite 320 Pixel bei 640). Das Orakel schreibt sie zu jedem Bild ins Protokoll. Im Menü steht sie auf dem Objekt `menu_start_1` in `r_startup_menu.reg` (erste Zeile vorne, dritte oben).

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

- Das Menü ist die Karte `m00_startup`: eine 3D-Szene (Region `r_startup_menu`), davor 3D-Texte, die `wHud.dll` erzeugt. Die Texte stehen in `r_startupMenuIncludeRegion.reg` (`main_*`, `new_game_*`, `options_*`) vor `menu_origin`, gesehen entlang +x mit 90 Grad Bildwinkel: in Abstand 10 sind es 32 Pixel je Einheit.
- Texel zu Pixel (640x480): Menüeinträge 0,625 breit und 0,625 x 4/3 hoch, Rückfrage 0,7, Hilfetext 0,35, Mauszeiger 1. Einträge stehen mittig auf ihrem Ankerpunkt, der Hilfetext links bei x = 20.
- Das Original (Direct3D 6) tastet Texturen an ganzen Pixelkoordinaten ab, nicht in der Pixelmitte. Ohne das liegt der helle Eintrag um einen halben Pixel daneben.
- Farben (`zButton.dll`, an Pixeln geprüft): gewählt (0,2 | 0,9 | 0), nicht gewählt (0 | 0,25 | 0), Hilfetext (0,2 | 1 | 0), Frage rot. Der Wechsel geht je Bild um ein Drittel zum Ziel.
- Maus wählt, Enter löst aus. Neues Spiel führt zur Schwierigkeit (Easy, Medium, Hard, Back), Beenden fragt nach (vorgewählt "No"). Die Tafel dahinter ist die Farbe aus `i_menu_dialogback.tex`.
- Logo und Rechtszeile sind im Original Objekte der Szene; die Engine zeichnet `i_logo_infogrames_small.tex` und `i_legal.tex` flach an den gemessenen Stellen.
- Abweichungen der Engine: Die Figuren in den Fenstern und die Animationen der Szene fehlen. Ein Mausklick löst ebenfalls aus, Esc führt zurück. "Load Game", "Multiplayer" und die drei Seiten der Optionen sind ohne Funktion.

## Offen

- Innerer Aufbau der Chunks für Animation, Kollision und Skriptwerte.
- Kompression von `.wv2`.
