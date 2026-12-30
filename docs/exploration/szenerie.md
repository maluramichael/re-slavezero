[Exploration](../exploration.md)

### Objekte ohne Skript: Autos, Antenne, brennende Bäume

Die vier Autos hinter dem Menü (`v_hovercar_a_live` bis `_live03`) und die Antenne haben kein Skript: sie spielen ab dem Laden die erste Animation ihres Modells in Schleife (`test` 3240 Takte, `testrun` 600, `light_pulse` 312). Die Drehung der Animation kommt auf die Lage des Objekts, ihre Verschiebung auf dessen Ort. An der Antenne schwillt die Reichweite ihrer fünf Lampen nacheinander von 0 auf 80 und zurück, dazu blendet je eine Fläche ein. Verglichen mit Bildern des Originals (Orakel, 40 Bilder über 40 s): mit zwei Bildern Versatz des Orakels liegen Autos, Reflexe und Blinken an derselben Stelle, das Glühen der Antenne in Mitte und Helligkeit innerhalb eines Prozents. Die Lichtkegel der Autos (`box03`, `box13` mit `a_spotlight_beam`) sind zwei flach liegende Streifen mit Teilflag `0x2000`, siehe [Streifen](modelle-und-zeichnen.md#streifen-und-scheinflächen-teilflags-0x2000-und-0x100); gedreht zur Kamera überlappen sie sich zu einem breiten Strahl wie im Original (mittlerer Farbfehler im Strahl bei Bild 90: 3,6 statt 7,4, Test `level_menu_beams_like_original`).

Das gilt in jedem Level (`Scene::play`, nach den Schritten der Mission, im Pausenmenü steht es still): jedes sichtbare Objekt ohne Skript, das keine Zierde ist und dessen erste Animation es bewegt, dreht, in der Größe oder an seinen Lampen ändert. 425 platzierte Objekte, alle Animationen laufen in Schleife (Flags im Animationssatz ab 32 sind 0; `0x004037c0` hielte bei Flag `0x2` am Ende an). Die toten Bäume in `M07_A` und `M08_C` (`p_tree_dead*`, Animation `death`, 560 Takte) verlieren die Krone, der Stamm brennt, ein Stumpf bleibt, dann beginnt alles neu; so auch im Original (Orakel: Flammen bei den Bildern 910 und 1000, bei 975 aus). Dazu kommen schwenkende Scheinwerferziele und Ähnliches. Die Wände eines solchen Objekts bleiben dort, wo es steht. Was eine Kameraszene bewegt, wartet auf seine Szene (vermutet, dass das Original es bis dahin auch spielt).

### Gewitter

Aus `zWeather.dll` und dem Programm gelesen (`0x43e1ab`, `0x424920`). Ein Objekt mit Skript `zweather` handelt, wenn seine eigene Nummer (Wort 0) als Nachricht kommt, meist von einem Auslöser. Seine Werte als `u32`: Wort 13 gleich 0 schaltet den Blitz ein, gleich 1 aus, sonst bleibt er wie er ist; Wort 14 wählt das Muster (0 bis 4), Wörter 16 und 17 sind kürzeste und längste Pause in Sekunden (`float`). Der erste Blitz kommt sofort beim Einschalten, jeder weitere nach einer Pause. Mit jedem Blitz kommt ein Donner, zufällig einer aus vier (`e_thunder_ambient_01` bis `_04`, Namen aus dem Abschnitt `zWeather` in `SlaveZero.dat`, sonst aus dem Skript), ohne Ort und einmal abgespielt. Die Lautstärke kommt aus `audio.dat` (Einträge ` (2D)`, `Volume` 50). Der Regen desselben Objekts steht unter [Regen](#regen).

Ein Blitz ist eine Folge von Farben, jede ein Bild lang, auf jede folgt ein Bild ohne Blitz (`rainTimeSlice` `0x43d340`, Tabellen ab `0x45a6d0`). Das Programm rückt den Zeiger vor, bevor es die Farbe liest, darum endet jede Folge mit der ersten Farbe der nächsten Tabelle. Mit `1` für Weiß, `0` für Bläulich (0,7 / 0,7 / 1) und Lücke für das Bild ohne Blitz: Muster 0 `1 0`, 1 `0 1`, 2 `1 1 1 0`, 3 `0 0 0 0`, 4 `1 0 1 1`.

Licht: In einem Blitzbild hat die Levelgeometrie kein eigenes Licht, Lichtkarte und Grundlicht fallen weg. Jede Fläche bekommt die Blitzfarbe mal `min(nz + 0,2, 0,7)` (`nz` ist der Anteil der Normale nach oben), Böden also 0,7 und Wände 0,2, in den 5 Bit je Kanal einer Lichtkarte (`0x426c40`). Flächen, die weiter als -0,2 nach unten sehen, bleiben wie sie sind (aus dem Programm gelesen, an keinem Bild geprüft). Verglichen mit Blitzbildern aus `m14_a` (`tools/oracle.py weather_m14_a`, Test `level_m14_a_lightning_like_original`): die Engine gleicht ihnen zu 98 %. Figuren beleuchtet das Original je Eckpunkt (`0x424920`, nach oben zeigend das Dreifache), das macht die Engine ebenso, an Bildern geprüft ist es nicht.

In `m14_a` schaltet ihn der Auslöser ein, in dem der Spieler startet (4100), in `M07_B` ein Auslöser unterwegs (4106), in `m15_c` der Auslöser des Endkampfs am Spielerstart (9200) und davor der Vorspann (12033). In `m01_a` gibt es keinen. Annahmen der Engine: Ein Bild des Musters dauert 1/30 s, die Pausen folgen fest aus der Nummer des Blitzes, welcher Donner kommt, folgt ebenfalls fest aus der Nummer des Blitzes, ein späteres Gewitter ersetzt das frühere (im Original blitzen dann beide weiter).

### Regen

Aus `zWeather.dll` (`0x10001370`, `0x100016b0`) und dem Programm gelesen (`0x43dd20`, `0x43d340`, `0x43d9a0`, `0x43db00`). Das Wetterobjekt schaltet mit Wort 1 den Regen: 0 ein, 1 aus, sonst bleibt er wie er ist. Dazu gehören der Ton und die Tropfen.

- **Ton:** die Schleife `e_rain_ambient_01` (`Rain Sound` im Abschnitt `zWeather`), ohne Ort, bis zum Ausschalten.
- **Tropfen:** das Modell `e_raindrop` aus `Gallery.zip`, ein schmales Dreieck von 56 Einheiten Länge. Es fallen nur Tropfen vor der Kamera, im Raum zwischen den Entfernungen aus Wort 4 und 5.

| Wort | Bedeutung | Grenzen |
|---|---|---|
| 2 | Tropfen in der Luft (`u32`) | 5 bis 500 |
| 3 | neue Tropfen je Takt höchstens (`u32`) | 1 bis 100 |
| 4, 5 | nächste und fernste Entfernung (`float`) | 10 bis 200, 201 bis 2000 |
| 6 | Falltempo je Takt (`float`), je Tropfen das 0,8- bis 1,2-fache | 10 bis 60 |

Ein Tropfen beginnt über dem höchsten Punkt des sichtbaren Raums und verschwindet unter dem tiefsten. Verlässt er das Bild seitlich, kommt er auf der anderen Seite wieder herein; kommt ihm die Kamera zu nah, fällt er in der Ferne weiter. Nach dem Ausschalten fallen die letzten zu Ende. Dächer halten ihn nicht auf, dafür schalten Auslöser den Regen in Innenräumen aus.

Regen schalten Objekte in `m03_a`, `m03_c`, `m04_a`, `m05_a`, `m05_b`, `m06_a`, `m07_b`, `m14_a`, `m15_b` und `m15_c` ein. Meist sind es nur 10 bis 40 Tropfen, 200 in `m14_a` ab Nummer 4106, 250 im Vorspann von `m15_c` und 400 in `m03_c`.

Verglichen mit dem Original in `m14_a` (`tools/oracle.py weather_m14_a`, Test `level_m14_a_rain_like_original`): in der Luft sind mit der Einstellung vom Start (20 Tropfen) im Mittel 18,3, nach 4106 (200 Tropfen, 4 neue je Takt) 81,6, in der Engine 18,4 und 81,6. Mehr werden es mit 4 neuen je Takt nicht, weil ein Tropfen nach rund 20 Takten unten ist. Die Zahl liest der Lauf aus dem Speicher (500 Plätze, `0x457678` zählt die freien). Die hellste Farbe eines Tropfens ist in beiden Rot 40, Grün 59, Blau 79: 0,4 der Textur, damit zeichnet die Engine (das Original nimmt vermutlich das Licht des Bodens). Der Timer `h_timer_101` des Levels sendet um Bild 694 noch einmal 4100 und stellt auf 20 Tropfen zurück.

Annahme der Engine: ein Takt ist 1/30 s. Das Original bewegt den Regen einmal je gezeichnetem Bild, er fällt also auf einem schnellen Rechner schneller (Video von `m14_a`, PC).

### Himmel und Nebel

Aus `zWeather.dll` (`0x10001370`, `0x100016b0`), dem Programm (`0x408ab0` `SetSky`, `0x43b300`, `0x43d340`, `0x43dd20`) und `d3d.dll` gelesen.

**Himmel:** Wort 18 des Wetterobjekts schaltet das Objekt `s_sky` des Levels (aus `r_00_sky.reg`): 0 ein, 1 aus, sonst bleibt es wie es ist. Beim Laden eines Levels ist er aus, bis ein Wetterobjekt ihn einschaltet, meist mit dem Auslöser am Spielerstart. Ohne Himmel bleibt der Hintergrund schwarz. Aus geht er in `m03_c`, `m07_c`, `m13_c`, `m15_a` und `m15_b`, soweit dort jemand die Nummer sendet. Auf 4300 in `m03_c` hören zwei Objekte, eines schaltet ein, eines aus: im Video des Originals ist der Himmel zu sehen, also gilt das zuerst platzierte. Vermutet: Neue Objekte kommen im Original vorn in die Liste, das zuerst platzierte hört die Nachricht zuletzt. Die Engine geht deshalb rückwärts durch Objekte mit gleicher Nummer. In der freien Kamera zeigt sie den Himmel immer.

Verglichen in `M07_C` (`tools/oracle.py weather_m07_c`, Test `level_m07_c_sky_like_original`): hoch über dem Start zeigen beide Wolken und die ferne Stadt, nach 5107 ist alles schwarz, die Engine gleicht den Bildern zu 100 %. Nicht gebaut sind die Lichtkegel der Suchscheinwerfer (`zSpotlight`), die im Original über der Zugstrecke stehen.

**Nebel:** Das Original zeichnet mit Direct3D keinen, die Engine darum auch nicht. Die Wörter 7 (0 ein, 1 aus), 8 bis 10 (Rot, Grün, Blau, 0 bis 255), 11 und 12 (nah, fern, `float`) füllen die Leveldaten zwar aus, das Skript reicht sie auch weiter (Wort 7 nicht), aber `SetWeatherState` liest sie nicht: Farbe und Entfernungen im Programm bleiben 0. In `d3d.dll` meldet `hwAPI_CanDoFogging` außerdem immer 0, und `hwAPI_BuildFogTable` schaltet den Nebel von Direct3D nur ab. Der Glide-Renderer `3dfx.dll` könnte Nebel zeichnen, bekommt vom Wetter aber dieselben Nullen (sein Bild ist nicht geprüft). Dazu passt der Vergleich mit dem Original in `m01_a`: Das Level verlangt Nebel von 100 bis 2000, die Bilder gleichen sich ohne Nebel zu über 99 %. Auch im Vorspann (Video, Nebel ab 300 bis 1200 verlangt) stehen ferne Hochhäuser klar im Bild. Wort 15 (Blitz hellt den Nebel auf) bleibt damit ohne Wirkung, es ist in allen Leveln 0.

### Gebäude

Ein Gebäude mit Skript `zbuilding` liegt bis zu dreimal in seiner Region, wenige Einheiten auseinander: das Objekt selbst (ohne Lichtkarten), das stehende Modell mit Lichtkarten (meist `<name>_static`) und `<name>_husk` als Ruine. Solange es steht, zeigt das Original das stehende Modell (gemessen an `m01_a`, `m14_a` und `M09_C`). Die Engine zeichnet Ruine und graues Doppel nicht, solange das Gebäude steht. Wie es fällt, steht unter [Einsturz und Explosionen](einsturz-und-explosionen.md#einsturz-und-explosionen).

All 645 `zbuilding` objects of the shipped levels have a standing model, and `zBuilding.dll` `0x10002bc0` reports an error for one without. So no ruin of a shipped level shows while its building stands. Checked with `d_weird_thing` of `M04_B` against the original, before and after it falls (SLZ-6263). A `_husk` that no building claims is an ordinary static object and goes by its own flags.

### Animierte Texturen

Eine `.tex`-Datei trägt im Kopf die Zahl ihrer Bilder, die Bilder folgen aufeinander, bei Flag `0x8` jedes mit seinen Verkleinerungsstufen. Das Original startet jede mit 15 Bildern je Sekunde (`0x4051da`, Wechsel in `0x403520`); Skripte können das Tempo ändern (vermutet).

Verkleinerungsstufen: `d3d.dll` des Originals nimmt die gespeicherten Stufen und je Bildpunkt die nächste (`D3DTFP_POINT`, mit einer Option in den Einstellungen linear; gelesen ab `0x100065b6`). Die Engine tut das in beiden Renderern. Der Software-Renderer bestimmt die Stufe aus der längeren Achse der Ellipse, die ein Bildpunkt in der Textur abdeckt; das liegt am nächsten an Direct3D 9 auf der geprüften Grafikkarte. Damit gleichen die Bilder aus `m01_a` dem Original zu 99,8 % (Start) und 99,2 % (nach einem Lauf), ohne waren es 97,6 % und 97,7 %.

### Kamera

Das Original hält sie ab `0x4e28c0`: 4x4-Matrix mit den Spalten rechts, oben, vorne (dort ist y oben), dazu die Lage in Weltkoordinaten (z oben). Bildwinkel 90 Grad in der Breite (Brennweite 320 Pixel bei 640). Das Orakel schreibt sie zu jedem Bild ins Protokoll. Im Menü steht sie auf dem Objekt `menu_start_1` in `r_startup_menu.reg` (erste Zeile vorne, dritte oben).
