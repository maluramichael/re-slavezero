[Exploration](../exploration.md)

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

`u32 Breite | u32 Höhe | u32 Bilder | u32 Flags`, danach je Bild alle Bildpunkte. Flags: `0x8` Verkleinerungsstufen (je Seite halbiert, bis beide 1 sind), `0x200` 32 Bit, `0x800` 8 Bit, sonst 16 Bit. Damit passt die Größe aller 1552 Dateien auf das Byte (`tools/formats.py`). Die Zeilen stehen von unten nach oben (belegt an Schrift und Logos).

Farbformate: 32 Bit sind die Bytes B, G, R, A (belegt), `0x80` ist ARGB1555 (belegt an `i_menu_dialogback.tex`). `0x800` ist 8 Bit Graustufe. Weitere Formate kommen in den Daten nicht vor. Flags zum Mischen: `0x1` Alpha, `0x4` addieren, `0x40` halbe Deckung, aber nur ohne True-Color-Texturen (siehe "Zeichnen und Licht").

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
