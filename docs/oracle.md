# Orakel: Vergleichsbilder und Tonprotokoll aus dem Original

Stand 22.12.2026, CD-Fassung 1.0. Das Original läuft nativ auf einem eigenen, unsichtbaren Desktop und liefert Standbilder und ein Protokoll seiner Töne, gegen die die Engine verglichen wird (Playbook Abschnitt 24). Nichts davon ist Teil der Engine.

## Aufruf

```
uv run --no-project python -I tools/oracle.py menu m01_a          # je zwei Läufe, Bildvergleich
uv run --no-project python -I tools/oracle.py menu --once         # ein Lauf
```

Die Bilder (BMP, 640x480) und das Protokoll `game.log` landen unter `.local/oracle/runs/<Szenario>-<n>/` des Hauptarbeitsbaums. Ein Lauf dauert hier 2 bis 8 Sekunden, dazu kommt das Übersetzen. Zu jedem Bild stehen Kamera (`camera <Bild> x y z matrix ...`) und Projektion (`perspective <Bild> ...`) im Protokoll, so nimmt die Engine denselben Blick (`exploration.md`, "Kamera"; Test `level_m01_a_like_original`).

Voraussetzungen:

- Spieldaten: `tools/setup.py <CD-Abbild>`.
- Visual Studio 2022 mit C++ (x86).
- dgVoodoo 2: `DDraw.dll` und `D3DImm.dll` (beide x86) nach `.local/tools/dgvoodoo/` des Hauptarbeitsbaums.

`tools/oracle.py` arbeitet auf einer eigenen Kopie des Spiels in `.local/oracle/game`; die Daten in `.local/game` bleiben unverändert.

## Szenario

Textdatei in `tools/oracle/scenarios/`. `level <Name>` wählt die Karte aus `Missions/` (ohne Angabe startet der Vorspann `m00_intro`), `option <Name>=<Wert>` setzt eine Zeile der `szOptions.ini` des Laufs (etwa `option Fly Mode=3`, die Ich-Ansicht), jede Zeile, die mit einer Zahl beginnt, ist ein Schritt: `<Bild> <Befehl> [Werte]`.

| Befehl | Wirkung |
|---|---|
| `shot <Name>` | Bild speichern |
| `key <Taste>` | Windows-Tastencode drei Bilder lang drücken (13 Enter, 40 Pfeil ab, 87 W) |
| `down <Taste>`, `up <Taste>` | halten und loslassen (1 linke, 2 rechte Maustaste) |
| `click` | linke Maustaste drei Bilder lang |
| `move <x> <y>` | Maus bewegen; das Spiel folgt der zurückgelegten Strecke, der Start ist 320 240 |
| `track <Name>` | ab hier je Bild die Kamera als `camera <Name>-<Bild>` ins Protokoll, damit misst man Tempo und Sprung |
| `eye <x>,<y>,<z>` | die Kamera ab hier an diesem Ort halten, wohin sie blickt, bleibt beim Spiel (Szenario `m01_a_sight`) |
| `pointers <Adresse> <Bytes>` | jeden Zeiger in diesem Speicherbereich als Modul und Versatz ins Protokoll, Adresse in Hex, Länge dezimal (Szenario `script_api`) |
| `send <Zahl>` | die Zahl an das Level schicken wie ein Auslöser (`BroadcastMessage` `0x41d040`, Nachricht `0x3f9`), etwa an ein Wetterobjekt. The number 0 is dropped by the program: an object waiting for 0 cannot be triggered this way |
| `peek <Adresse>` | den 32-Bit-Wert an dieser Adresse (hex) ins Protokoll |
| `quit` | Lauf beenden |

Im Hauptmenü wählt die Maus den Eintrag aus, ausgelöst wird er mit Enter (13). Ein Mausklick hat dort in der Probe nichts bewirkt; die Ursache ist nicht untersucht. Im Level feuert die Maustaste ebenfalls nicht: Feuer mit `option FIRE1_1=G` auf eine Taste legen.

## Wie es funktioniert

- `tools/oracle/runner.cpp` legt den Desktop an, startet das Spiel angehalten in einem Job (1536 MB, ein Prozess) und lädt `oracle.dll` hinein. Ein Wächter auf dem sichtbaren Desktop beendet den Lauf bei Fenster, Fokus, geändertem Anzeigemodus oder Tonsitzung.
- `tools/oracle/dll.cpp` ersetzt `hwAPI_ShowViewSurface` aus `d3d.dll`: Statt anzuzeigen zählt es das Bild, führt das Szenario aus und liest auf Wunsch den Back Buffer. Das Original dieser Funktion läuft nie, auf den Bildschirm kommt nichts.
- Gezeichnet wird mit `d3d.dll` des Spiels über dgVoodoo 2 auf WARP, also auf dem Prozessor.
- Ton, Meldungsfenster, Moduswechsel, Mausfang und die echten Eingabegeräte sind gesperrt. DirectSound ist eine Attrappe, die nur mitschreibt ("Tonprotokoll"). DirectInput ist eine Attrappe mit Maus und Tastatur, die nur das Szenario kennen.

### Damit zwei Läufe gleich sind

- Die Uhr des Spiels (`GetTickCount`, `timeGetTime`, `QueryPerformanceCounter`) läuft je Bild um 1/30 Sekunde weiter, nur für Code aus dem Spielordner. Fragt das Spiel 100-mal ohne Bild nach der Zeit, rückt sie um 1 ms vor, damit Warteschleifen enden.
- `time()` liefert immer denselben Wert.
- Die Skript-DLLs bilden den Startwert des Zufalls je Objekt aus `time()` und der Speicheradresse. Die Adresse ist in jedem Lauf anders, Funken und Licht wichen deshalb ab. `0x4048c0` (Zufallszahl in einem Bereich) bekommt statt eines neuen Startwerts eine laufende Nummer.

Die Zufallszahlen und das Zeitverhalten sind damit anders als beim Spielen. Die Bilder taugen als Maßstab für Aufbau, Modelle, Texturen und Oberfläche, nicht für die Lage einzelner Funken.

### Änderungen am laufenden Programm

Die Dateien bleiben unverändert. Im Speicher, jeweils erst nach Prüfung der erwarteten Bytes:

| Stelle | Grund |
|---|---|
| `0x41d840` | misst den Prozessortakt zwischen `cli` und `sti`; Windows NT beendet den Prozess dabei |
| `0x4048c0` | Startwert des Zufalls, siehe oben |
| `0x40bd61` | der Aufruf, mit dem die Regionssuche die Kamera holt: dort greift `eye` |

Außerdem meldet `GetModuleFileNameA` dem Spiel als seinen Ordner `.`: Es baut Pfade wie `<Ordner>\prologue.txt` in Puffern von 64 Byte zusammen und stürzt bei einem tiefen Ordner in `wHud.dll` ab (belegt).

## Tonprotokoll

```
uv run --no-project python -I tools/oracle.py sound_m01_a      # Original: zwei Läufe, die Protokolle müssen gleich sein
uv run --no-project python -I tools/build.py --no-test         # Engine bauen
uv run --no-project python -I tools/sounds.py sound_m01_a      # Engine spielt dasselbe Szenario, dann der Vergleich
```

`sound_music` statt `sound_m01_a` geht in `m01_a` ins Menü und zurück: daran sieht man, was die Musik im Menü tut.

Das Original schreibt `sounds.log` neben seine Bilder, die Engine `.local/oracle/engine/<Szenario>.log`, der Vergleich `<Szenario>.diff.txt` daneben. Alles bleibt unter `.local/`. Ein Protokoll entsteht nur, wenn das Szenario den Ton einschaltet (`option Audio On=1`, für Musik und Umgebung auch `Music On` und `Ambient On`, dazu `option Use Hardware=0`).

Das Szenario `sound_mix` schreibt mit `track ear` zu jedem Bild die Kamera ins Protokoll (Musik aus, Effektregler auf halb, mit Schritten und Drehungen). Daran rechnet der Test `audio_mix_like_original` die Mischung der Engine gegen die des Originals nach (`exploration.md`, "Ton").

Eine Zeile je Ereignis, in beiden gleich: `<Bild> <play|set|stop|end> #<Stimme> <Name> loop=<0|1> vol=<mB> pan=<mB> [rate=<Hz>] [at=x,y,z]` (`stop` und `end` ohne Werte). `vol` und `pan` sind Hundertstel Dezibel wie bei DirectSound, `pan` positiv heißt nach rechts. `set` steht nur, wenn sich bei einem hörbaren Ton etwas ändert. `end` ist ein Ton, der zu Ende gespielt hat.

Die Szenario-Zeile `engine <Bild>` nennt das Bild des Originals, in dem der erste Schritt der Engine liegt (bei `m01_a` 121: 120 Bilder Ladebild). Die Engine spielt das Szenario mit `-scenario <Datei> -soundlog <Ziel>` ohne zu zeichnen ab, mit den `option`-Zeilen des Szenarios über ihrer `szOptions.ini`.

Im Original:

- `tools/oracle/sound.cpp` ersetzt `DirectSoundCreate`. Die Attrappe öffnet kein Gerät, die Puffer laufen mit den Bildern weiter. Weil sie keine Hardware-Stimmen meldet, rechnet `wDSound.dll` Entfernung und Seite selbst aus und setzt Lautstärke und Balance je Puffer: genau das steht im Protokoll.
- Die Namen kommen aus den Nachrichten des Spiels an seine Ton-Bibliothek (`WDSOUND_Gateway_Callback` von `wDSound.dll`: `0x838` legt einen Ton mit Namen an, `0x839` spielt ihn mit dem Schleifen-Flag, `0x83c` setzt seinen Ort). `at` ist dieser Ort.
- Der Wächter des Runners bleibt an: eine Tonsitzung des Spiels würde den Lauf beenden.

Der Vergleich (`tools/sounds.py`) zählt, wann ein Ton zu hören ist (leiser als -6000 mB gilt als still), und paart die Einsätze, die höchstens 30 Bilder auseinander liegen. `frames`, `vol`, `pan` und `end` sind Engine minus Original. Zufällig gewählte Töne (Treffer am Mech) und alles, was von der Lage der Gegner abhängt, weichen auch dann ab, wenn die Engine richtig liegt.

## dgVoodoo 2

Grafik-Wrapper von Dege, nicht quelloffen, kostenlos. Er liegt nicht im Repo und wird nicht weitergegeben; Bezug beim Autor: <https://github.com/dege-diosg/dgVoodoo2/releases>. Geprüft mit Dateiversion 4.7.1.3000:

| Datei | SHA-256 |
|---|---|
| `DDraw.dll` | `d45dd48cc4d3ea48bf3b1dda79c11cc75bd5f219d749f8f271e42e3ed6addded` |
| `D3DImm.dll` | `dcac7eee656c660b081430ed2c6142726fd608e7a335f3dd9651619d42a0408e` |

## Geprüft und offen

Belegt:

- `sound_m01_a` (22.12.2026): zwei Läufe mit Byte für Byte gleichem `sounds.log` (Musik, Funksprüche, Umgebung, Schritte, Waffen, Treffer), alle Stimmen mit Namen; zwei Läufe der Engine ebenso. Die erste Musik und die Funksprüche setzen in beiden im selben Bild ein (höchstens 2 Bilder Abweichung).

- `menu` (Hauptmenü `m00_startup`, Maus auf "Options", Optionsmenü, Schwierigkeit, Rückfrage beim Beenden) und `m01_a` (Ladebild, Eröffnungsszene, Spielbeginn, einige Schritte vorwärts): alle neun Bilder in zwei Läufen Byte für Byte gleich, auf demselben Rechner. Der Testfall `menu_picture_like_original` vergleicht die Menübilder der Engine mit `menu-1`; fehlen sie, wird er als übersprungen gemeldet.

- `weather_m14_a` (Regen mit 20 und 200 Tropfen, Gewitter) und `weather_m07_c` (Himmel an und aus), 23.12.2026: zwei Läufe mit gleichen Bildern. Die Testfälle `level_m14_a_rain_like_original`, `level_m14_a_lightning_like_original` und `level_m07_c_sky_like_original` vergleichen die Engine damit. Die Ergebnisse stehen in `exploration.md`, "Gewitter", "Regen" und "Himmel und Nebel".

- `pause_menu` (Menü im Spiel, Speichern auf einen Platz, Rückfrage, Ladeliste, Löschen): alle Bilder in zwei Läufen Byte für Byte gleich. Die Listen des Originals reagieren nur auf Pfeiltasten und Tab, nicht auf die Maustaste. Der Testfall `menu_pause_picture_like_original` vergleicht die Engine mit `pause_menu-1`.

Offen:

- Der Ton mit Hardware-Stimmen (`Use Hardware=1` und eine Soundkarte, die welche meldet) ist nicht aufgenommen, ebenso Hall und Verdeckung (EAX, A3D).
- Ob ein anderer Rechner dieselben Pixel liefert, ist nicht geprüft.
- In der Eröffnungsszene von `m01_a` liegen um einige Figuren rechteckige Flecken. Ob das am Wrapper liegt oder im Original so ist, ist nicht geprüft.
- `3dfx.dll` und die GOG-Fassung sind nicht probiert.
