[Exploration](../exploration.md)

### Ton

Die Archive unter `Data/`: `audio.zip` (Geräusche, `.wav` mit PCM), `ambient.zip` (Umgebung), `music.zip` (Musik) und `vo.zip` (Sprache), die letzten drei `.wv2`. `music.zip` und die Sprache liegen auf der CD getrennt, `tools/setup.py` holt sie mit (Sprache: Englisch; welches Archiv gilt: "Sprachen").

**`.wv2`** (belegt, aus `wDSound.dll` gelesen): IMA/DVI-ADPCM, 4 Bit je Wert, oberes Halbbyte zuerst. Kopf zu 28 Byte:

| Offset | Inhalt |
|---|---|
| 0 | `WAV2` |
| 4 | u32 Art: `0xC0000001` ADPCM, `0x80000001` PCM |
| 8 | u32 Länge dekodiert |
| 12 | u16 Kanäle, u16 Bits (16) |
| 16 | u32 Abtastrate (11025 oder 22050) |
| 20 | u32 Länge dekodiert, u32 Länge der Daten |

Die Daten stehen in Blöcken zu 500 Byte, bei Stereo ist die erste Hälfte jedes Blocks links, die zweite rechts. Vorhersage und Index beginnen bei 0 und laufen über die Blöcke weiter. Der Decoder der Engine (`engine/assets/sound.cpp`) wurde auf allen 652 `.wv2` mit dem Decoder des Originals (Funktion bei `0x10001580`) verglichen: Wert für Wert gleich. Fünf Musikstücke tragen 47 Byte mehr Daten, als der Kopf angibt; die Engine hört bei der angegebenen Länge auf. Was das laufende Original wann wie laut spielt, schreibt das Orakel mit (`docs/oracle.md`, "Tonprotokoll").

**Prüfen ohne Ton** (belegt, Lauf der Exe): Im Hintergrundmodus und ohne Soundkarte wird im Takt der Karte gemischt und das Ergebnis verworfen. Nach jeder Kameraszene steht `scene sound: x of y s` im Log, `x` sind die Sekunden, in denen der Mischer nicht nur Stille geliefert hat. Ein Lauf durch Vorspann und Eröffnung von `m01_a` ergibt 69,8 von 69,8, 61,5 von 61,5 und 20,7 von 20,7 s. Der Test `app_new_game_plays_the_intro` hält das auf dem Weg des Spielers fest (Hauptmenü, neues Spiel). Ungeprüft bleibt nur die Ausgabe über die Soundkarte selbst.

**Welcher Ton wann** (belegt, wo nichts anderes steht: aus den Skript-DLLs, `wDSound.dll`, `SlaveZero.exe` und den Leveldateien gelesen, nicht am laufenden Original gemessen; Adressen in Klammern; 120 Ticks sind eine Sekunde). Was je Level spielt und welches Objekt die Zahl dazu schickt, listet `tools/sound_triggers.py [Level ...]`, mit `--silent` nur das, was niemand startet.

- `SlaveZero.dat` nennt je Abschnitt die Geräusche (`FireSound`, `Death Sound`, `Step Sound`, `Ouch Sound 1` bis `4` ...). Die Modelle tragen Animationsereignisse (`left_step`, `right_step`, `step` ...), daran hängen die Schritte.
- `szOptions.ini`, `[Audio]`: `Audio On`, `Music On`, `Ambient On`, `Music Volume`, `SFX Volume`.

Die Skriptobjekte im Level (Werte als u32, Namen ab dem genannten Byte):

| Skript | Werte | Verhalten |
|---|---|---|
| `zJukeBox` | Wort 0 Startnummer, Byte 4 das Stück, Wort 9 Stoppnummer; Wort 10 (1 bis 10 als float) liest das Skript nicht | läuft in Schleife ohne Überblendung; die Stoppnummer entfernt das Objekt, es startet nie wieder (`0x10001390`). Mehrere Stücke laufen unabhängig, wer wechseln will, stoppt das alte mit derselben Zahl |
| `zVoiceOver` | Wort 0 Startnummer, Wort 1 Musik absenken (nur ob, nicht wie viel; keine Lautstärke der Zeile), Wort 2 Rang, Byte 12 die Zeile, Wort 11 wiederholbar, Wort 12 Nummer danach, Wort 13 Pause in Sekunden (float) | siehe unten (`0x10001410`, `0x100015b0`) |
| `zAmbientAudio` | Wort 0 nur nach vorn hörbar, Wort 1 Winkel dazu (90 Grad zu jeder Seite), Wort 2 volle Lautstärke bis, Wort 3 Hörweite (beide float, Wort 1 auch), Byte 16 der Ton | keine Startnummer: läuft in Schleife, solange die Kamera in Hörweite ist (`0x10001460`), immer mittig. Nur ein Objekt von 244 hat Wort 0 ungleich 0 |
| `z3DAudio` | Wort 0 Start, Wort 1 Stopp, Byte 8 der Ton, Byte 40 der Name des Objekts, von dem er kommt, Wort 18 Höhe darüber, Wort 19 Schleife, Wort 20 wiederholbar | folgt dem Objekt, endet mit dessen Zerstörung (`0x10001410`, `0x10001510`) |
| `zReverb` | Wort 4 Startnummer; Worte 0 bis 3 vermutet Hallwerte, das Skript nutzt sie nicht erkennbar | schaltet den Hall aus `reverb.dat`, Abschnitt mit dem Namen des Objekts (`EAX Environment`); immer nur einer (`0x100012f0`). Im Original nur mit 3D-Hardware zu hören, in der Engine mit der Option `Reverb` (siehe "Hall und Verdeckung") |
| `zWeather` | Wort 0 Startnummer, Wort 1 Regen (0 an, 1 aus, sonst unverändert), Wort 13 Gewitter (ebenso), Worte 16 und 17 Sekunden zwischen den Donnern | Regen `e_rain_ambient_01` in Schleife; der erste Donner sofort, dann in zufälligem Abstand einer von vier gleich wahrscheinlichen (`0x100012b0`, `0x100016b0`) |

Musik und Umgebung schließen sich aus: Umgebung und ihre Ton-Ströme spielen nur, wenn die Musik aus und `Ambient On` an ist (`zAmbientAudio` `0x10001460`, `wDSound.dll` `0x10004bd0`). Der Regler im Menü kennt vier Arten: Musik, Umgebung, nur Geräusche, alles aus (`SetAudioMode`, `SlaveZero.exe` `0x439430`).

Musik (belegt aus den Skript-DLLs, `wDSound.dll`, `SlaveZero.exe` und dem Tonprotokoll, umgesetzt):

- Jedes `zJukeBox` gilt für sich: Die Startnummer erreicht es nur, solange es noch nicht gespielt hat, die Stoppnummer beendet es für den Rest des Levels, auch wenn es noch wartet. Stücke wechseln hart, ohne Überblendung. Die Schleife beginnt am Ende der Datei nahtlos von vorn (`wDSound.dll` `0x10006970`).
- Die Musik endet mit dem Level: `UnloadLevel` (`SlaveZero.exe` `0x424200`) löscht alle Objekte. Auch zwischen den Abschnitten einer Mission trägt sich nichts weiter; das neue Level ist still, bis eine seiner Zahlen kommt. Nach dem Laden eines Spielstands beginnt das laufende Stück von vorn (`zJukeBox` `0x10001300`).
- Im Menü einer Mission läuft die Musik weiter, Geräusche und Sprache halten an (Tonprotokoll `sound_music`). Angehalten wird die Musik nur, wenn das Fenster den Fokus verliert (Nachricht 0x430).
- Kein Kampf und kein Boss wechselt die Musik von sich aus, nur die Zahlen der Level. Tod, Sieg und Niederlage schicken keine, die Musik läuft weiter.
- Der Regler wirkt mit 3322 · log10(Wert) Millibel, also 10 dB je Halbierung (`wDSound.dll` `0x100070c0`), dazu kommen `Volume` − `Base Volume`: voll aufgedreht -400, halb -1400.
- **Fehler des Originals:** Eine Kameraszene stellt die Musik auf 0,5 und am Ende auf den Wert der Optionen zurück. `wDSound.dll` schreibt aber jeden gesetzten Wert in eben diese Optionen (`0x1000806c`): Zurückgestellt wird auf 0,5. Ab der ersten Szene bleibt die Musik 10 dB leiser, auch in den folgenden Levels, bis der Spieler den Regler bewegt (Tonprotokoll: in `m01_a` durchgehend -1399, in `m01_b` ohne Szene -400). Die Engine spielt es genauso, ändert aber die gespeicherte Einstellung nicht und macht eine leiser gestellte Musik nicht lauter.

Sprache (`zVoiceOver`):

- Eine Zeile hört auf ihre Startnummer nur, solange sie ruht: nicht, während sie spricht oder ohne Wiederholbarkeit ihre Pause abwartet (Zustand 1 in `0x10001410`).
- Rang: je kleiner die Zahl, desto wichtiger. Eine neue Zeile unterbricht eine laufende mit gleicher oder größerer Zahl; ist die laufende wichtiger, fällt die neue weg und wird nicht nachgeholt.
- Nach dem Ende einer Zeile, auch einer unterbrochenen, vergeht die Pause (Sekunden mal 120 Ticks), dann schickt sie ihre Nummer danach, wenn diese größer als 0 ist. So hängen die Funksprüche aneinander.
- Ohne Nummer danach und ohne Wiederholung ist das Objekt nach dem Ende weg, die Zeile kommt also einmal.
- Die Zahl 17005 bricht die laufende Zeile samt Folge ab; bereits laufende Pausen gehen weiter. Sie kommt aus den Animationen von Kameraszenen (`trigger_17005` in Direktor-Modellen, etwa `m00_intro`, `m01_a`, `m02_a`), keine Skript-DLL außer `zvoiceover.dll` kennt die Zahl. Pause und Fortsetzen folgen dem Menü.
- Nach dem Laden eines Spielstands spielt eine Zeile, die gerade lief, wieder von vorn (vermutet: Nachricht 0x850 lädt und startet sie, `0x10001340`).
- Auf dem HUD zeigt eine Sprachzeile nichts: Das Skript ruft nur Tonfunktionen und schickt seine Nummer. Die Missionsmeldungen sind ein eigenes Skript (`zMessage`).
- Die Figur schickt 17004 beim Tod (`zPlayer::StartDeath` `0x1000cfc0`); in `m01_b` hängt daran `vo_m1cgw_li_12`.
- Die Absenkung der Musik kommt aus `audio.dat` (`VO Volume Decrement`) und steht dort auf 0: Sie ist in den Daten abgeschaltet.
- Wer spricht, sagt nur der Dateiname (`vo_m2_li_03a`: Li, `oldone`, `sentinel`, `sovkhan` ...). Belegt ist damit der Name, nicht die Stimme.

**In der Engine** (`engine/game/zvoiceover.cpp`): Die Zeilen sind Teil der Spiellogik und nicht der Tonausgabe, weil andere Skripte auf die Folgenummern warten (Trigger, Zähler, Türen, Warnleuchten und das Levelende in `m05_a`, `m05_b`, `m06_a`, `m11_a`, `m11_b`, `m14_c`) und ein Spielstand sie auf denselben Schritt zurückbringen muss. Die Länge einer Zeile kommt aus `vo.zip`. Der Test `voice_lines_of_every_level` hält für alle 51 Level fest, welche Zeilen die Engine auslösen kann. Die übrigen haben entweder keinen Absender (nächster Absatz) oder einen, dessen Skript oder Ereignis noch fehlt:

| Level | Absender, der in der Engine fehlt |
|---|---|
| `m05_a`, `m05_b`, `m09_b`, `m09_c`, `m11_a` bis `m13_b`, `m03_b` | Ereignisse auf Wegen (`zPath`) von Fahrzeugen und Gegnern, die es noch nicht gibt (Konvoi, Manta, UmberKnight, Landeschiff, Nemesis) |
| `m15_c` | Phasen des Endgegners (`zBoss5`) |

In `m01_a` und `m01_b` fehlt kein Absender. Gegen das Tonprotokoll des Originals (`sound_m01_a`) setzen alle sechs Funksprüche der Eröffnung höchstens ein Bild versetzt ein und sind gleich laut (Test `app_radio_like_original`).

Zahlen ohne Absender: In 35 der 51 Level haben zusammen 290 Einträge von `zVoiceOver` eine Startnummer, die kein Objekt des Levels schickt (`--silent`). Dem Anschein nach sind es Reste kopierter Sätze, etwa die Spottzeilen `vo_mx_titan_*` und `vo_mx_umberknight_*` in den Missionen 11 bis 13 und in `m01_a` die Zahlen 2512 bis 2517. Keine der Skript-DLLs enthält diese Zahlen, `vo_`-Namen oder Rechnungen, die sie ergäben: Vermutet wird deshalb, dass das Original sie nie spielt. `m01_a`: Die dritte Musik (5902) startet niemand, und die zweite stoppt niemand.

Töne der Spielskripte:

| Skript | Ton und Auslöser |
|---|---|
| `zDoor` (`0x100013d0`, `0x100016d0`, `0x100020d0`) | Wort 4: 0 Tor (Auftakt, danach Schleife, am Ende der Animation Abschluss, je für Öffnen und Schließen), 1 Irisblende (ein Ton je Richtung). Beim Ereignis `door_halt` in `door_open` hört die Schleife auf, der Klemmton spielt und das Tor steht, bis seine Zahl noch einmal kommt; dann geht es mit dem Auftakt von dort weiter. In `door_close` tut das Ereignis nichts. Kein Level hat ein Tor mit `door_halt` |
| `zPlayer` Schritte (`0x100049a0`) | Ereignisse `left_step` und `right_step`, Abspielrate zufällig um −4000 bis +3000 Hz versetzt; steht der Fuß im Wasser, `WaterStepSoundLeft` und `Right` |
| `zPlayer` Boden (`0x10005b90`) | `LandSound` bei jeder Bodenberührung |
| `zPlayer` Strafe (`0x1000e770`, `0x10002080`) | `StrafeIntroSound`, nach der Animation `StrafeLoopSound` bis zum Ende; derselbe Auftakt beim Hochziehen (`0x10006f90`) |
| `zPlayer` Faust (`0x10008810`, `0x10008a70`, `0x10008e70`) | Luftton `Punch 1` bis `4 Whiff` je nach Schlag, mit Träger `Girder Whiff`; Treffer `Punch n Hit` oder `Girder Hit`; Rate −3000 bis +1000 Hz |
| `zPlayer` Stampfen (`0x10009170`) | beim Ereignis `stomp` einer der Treffertöne der Faust, ohne versetzte Rate; die Stelle des Landegeräuschs wird gesetzt, gespielt wird es nicht |
| `zPlayer` Treffer und Tod (`0x1000caa0`, `0x1000cfc0`) | einer von vier `Ouch Sound` mit gleicher Wahrscheinlichkeit und zufälliger Rate; `DeathSound` |
| `wHud` (`0x10003fb0`, `0x100043a0`, `0x10002d90`) | alles ohne Ort: `i_hud_reticule_track` einmal je neuem Ziel, `i_hud_reticule_lock` in Schleife, sobald die Marke nach 60 Ticks sitzt; `i_hud_display` je Meldung; `i_hud_health_warn` immer wieder, solange die Panzerung bei höchstens 20 liegt. In Kameraszenen still |
| `zPlayer` Visier (`0x10009b00`) | `ReticuleChangeSound`, wenn sich die Art des Ziels ändert |
| `zTraffic` (`0x10002100`) | Hupe: eine von zweien, beim Laden je zur Hälfte gelost; hupt im Fahren, wenn ein Objekt näher als 60 Einheiten ist oder die Figur nah vor ihm steht, und nur, wo die Kamera hinsieht |
| `zHover` (`0x10001b70`) | `v_hovercar_A_doppler`, solange die Figur auf 500 Einheiten heran ist: Das Skript ruft das Abspielen jedes Bild ohne Schleife auf, der Ton (0,93 s) beginnt also nach seinem Ende neu und klingt nach dem Entfernen aus. Er folgt dem Wagen. Abgeschossen `e_explosion_small_01` bei jeder Explosion |
| `zPickup` (`0x100013b0`, `0x10001730`) | Heilkugeln: `p_health_idle_loop` dauernd; beim Aufnehmen `PickupHealthSound` oder `PickupSound` |
| `zDestructible` (`0x10001640`, `0x10001d20`) | ab Byte 16 ein Dauerton ab Levelstart (so brummen die Generatoren); den Ton ab Byte 48 gibt es an seine Explosionen weiter und spielt ihn beim Ereignis `play_death_audio` selbst, nur wenn er `e_explosion_generator` heißt |
| `zAnimPlayer` (`0x100019d0`, `0x10001670`) | ab Byte 48 Schleife während der Animation, ab Byte 80 Ton am Ende oder bei `anim_halt` |
| `zBuilding` (`0x10001820`), `zConvoy`, `zZeppelin` | ab Byte 12 der Einsturz; ab Byte 56 und 32 der Motor in Schleife |
| `zExplosion` (`0x100012b0`, `0x100014c0`) | Flag 0x2 einmal, mit −3000 bis +2000 Hz; Flag 0x40 in Schleife. Explosionen, die eine Explosion nachzieht (Ereignisse `explosion_<Vorlage>`), erben den Ton und klingen jede selbst |
| `zBullet` (`0x100022d0`, `0x10001450`) | ohne eigenen Treffer-Ton der Waffe einer von drei Querschlägern, Rate −4000 bis +2000 Hz, und nur bei jedem fünften Einschlag (ein Zähler für alle Geschosse, auch Treffer auf Gegner). Im Wasser derselbe Ton mit `_w`, mit eigenem Zähler. Mit eigenem Treffer-Ton bei jedem Einschlag, −100 bis +100 Hz |
| `zPed`, `zDriver` | Schrei, einer von zehn, beim Laden gelost: wenn die Figur näher als 80 Einheiten und zu sehen ist; ein Platschen beim Zertreten |
| `zTrain` (`0x10001c30`) | Motor in Schleife vom Anfang bis zum Ende des Wegs |
| `zDarkTarget` | nennt ab Byte 4 einen Ton, liest ihn aber nach dem Laden nicht mehr |
| `zFMA` (`0x100012b0`) | siehe [Kameraszenen](kameraszenen.md#kameraszenen): stellt für die Szene auf Musik (außer bei ganz ausgeschaltetem Ton) und deren Lautstärke auf 0,5 |

`RoarSound` und `StrafeOutroSound` stehen in `SlaveZero.dat`, `zPlayer.dll` liest sie nicht.

Waffen der Figur: Ein Ton je Schuss, der den vorigen abbricht: Avenger (das Kettengewehr), Plasma 200, Plasmasalve, Plasma-Rail, Shrieker, Valhalla, Belagerungskanone, StoneDog, Zulu, die mit Plasma, Shrieker, Valhalla und Rail mit zufälliger Rate. Schleife beim Feuern und Abschluss beim Loslassen: Cyclone, Ironroar, Plasma 400, DMAT-Gewehr. Dazu Ziehen, Wegstecken und Leerklicken (nur, wenn es nicht schon klickt). Raketen und Plasmageschosse tragen im Flug eine Schleife und haben einen Trefferton.

Gegner: Die Namen stehen im Abschnitt des Gegners in `SlaveZero.dat`, je Bezirk ein eigener. Gemeinsames Muster: Schritt am Ereignis der Animation, ein Ton je Treffer und Tod.

| Skript | Darüber hinaus |
|---|---|
| `zPiranha` | Schleife beim Feuern (`0x10007ef0`), Abschluss am Ende der Salve (`0x10003980`) |
| `zSentinel1`, `zUmberKnight`, `zArbiter`, `zJammer`, `zRaider` | ein Ton je Schuss. Dazu Schild an, getroffen und zerstört (`zArbiter` `0x100037a0`, `zUmberKnight` an), Düsen (`zArbiter`, `zJammer`), Flug in Schleife (`zRaider`) |
| `zBlackWidow` | Schleife und Abschluss (`0x10005f30`), Aufrichten und Absenken |
| `zBlackWidow`, `zBloodKnight`, `zWolfSpider` | zwei Treffertöne, einer davon gelost |
| `zWolfSpider`, `zGhostSpider` | beim Loslassen einer Ghost Spider `a_wolf_fire`; der `Fire Sound` der Wolfsspinne wird geladen und nie gespielt. Ghost Spider: Schritte in Schleife, `a_ghost_beep` in Schleife während des Sprungs, angeklammert still, Explosion (belegt aus den DLLs) |
| `zTitan` | Aufladen, Schuss, Raketen, Armhieb und Landung (`0x10003ac0`, `0x10005ab0`, `0x10005c90`, `0x10003db0`, `0x10005ed0`) |
| `zShiva` | Aufladen in Schleife, Schuss, Raketen |
| `zTank`, `zHyena`, `zAPC`, `zFireFly`, `zManta`, `zCruiser` | Motor in Schleife ab der Startzahl; `zAPC` außerdem Türen auf und zu und das Absetzen |
| `zCommando` | Schuss; `a_ped_squish` bei jedem Tod, ob Schuss, Stampfen oder Explosion, und wenn etwas in ihn hineinläuft (`0x10001830`, `0x10001960`) |
| `zTurret`, `zSDS` | Schuss; Schleife der Bewegung und Abschluss |
| `zBoss1` bis `zBoss5` | eigene Sätze je Angriff und Phase, die Zahlen stehen in `SlaveZero.dat` |

Wer die Zahlen schickt (0x3f9, siehe [Auslöser](ausloeser.md#auslöser)): Außer den dort genannten Skripten sind es beim Tod `zArbiter` Wort 9, `zBlackWidow` 9, `zBloodKnight` 6, `zConvoy` 2, `zDropShip` 1, `zEmbryo` 11, `zJammer` 7, `zManta` 34, `zRaider` 2, `zSDS` 12, `zShiva` 16, `zSlave1` 11, `zTitan` 10, `zTrain` 11, `zTurret` 19, `zUmberKnight` 19 und `zWolfSpider` 7, bei `zLevel` Wort 0 zum Levelstart und bei `zVoiceOver` Wort 12. Die Bosse nehmen ihre aus `SlaveZero.dat`. Die Figur schickt 17001 beim Todessturz und 17004 beim Tod. Dazu kommen die Ereignisse `trigger_<Zahl>`.

Lautstärke und Ort (`wDSound.dll`):

- `audio.dat` hat je Ton `Volume` (Millibel), `MinDis` (sonst 300), `MaxDis` (sonst 1500), `Priority`, `Allow Cut Off`, `Streamed Audio`, `Music Stream`, `Ambient Stream`, `Never Unload`, `Force Software` und `Enabled` (`0x100040c0`). Einträge mit ` (2D)` gelten für Töne ohne Ort. `loop` und `DCVolume` liest kein Programm des PC: Ob ein Ton in Schleife läuft, bestimmt das Skript beim Abspielen.
- Millibel = `Volume` + Regler − `Base Volume` (400) + Entfernung. Erst die Summe wird auf −10000 bis 0 begrenzt (`0x10004bd0`, `0x10004e90`): Ein Ton mit `Volume` über 400 ist bei halbem Regler leiser als seine Datei, nicht erst ab der Summe aller Abzüge darunter.
- Regler (`SFX Volume` für alles außer Musik, auch die Umgebung; `Music Volume` für die Musik): 3322 · log10(Stellung) Millibel, halb sind also −10 dB (`0x10005ca0`, `0x10005c50`). Die Logarithmen kommen aus einer Tabelle in Tausendstelschritten, Nachkommastellen fallen weg (`0x100070c0`, `0x10007070`).
- Hörer ist die Kamera, nicht die Figur: Entfernung im Raum und Richtung zählen von ihr aus.
- Entfernung (`0x10005680`): 3322 · log10(`MinDis` / Entfernung) Millibel, also 10 dB leiser je Verdopplung, bis `MinDis` voll und ab `MaxDis` stumm.
- Links/rechts (`0x10005460`): nur die Himmelsrichtung zählt, nicht die Höhe. Mit dem Winkel a weg von der Linie vorn–hinten, höchstens 90 − `Pan Skew` (25) = 65 Grad, verliert das ferne Ohr −3322 · log10(1 − a/90) Millibel (höchstens 1846), das nahe bleibt voll. Vorn und hinten klingen gleich.
- Umgebung (`zAmbientAudio` `0x10001460`): `MinDis` und `MaxDis` sind die Worte 2 und 3 des Objekts, `Volume` aus dem Eintrag `(2D)`. Das Skript stellt den Ton jedes Bild in seiner Entfernung gerade vor die Kamera: immer mittig.
- `z3DAudio` setzt den Ton um Wort 18 über sein Objekt und führt ihn mit (`0x10001510`). Die Engine nimmt den Ort des Objekts beim Levelstart.
- Die Abspielrate ist die der Datei plus der genannte Versatz in Hz (`0x10005110`).
- **Nachgerechnet** (belegt, Test `audio_mix_like_original`): `tools/oracle.py sound_mix` schreibt zu jedem Ton die Kamera desselben Bildes mit. Die Mischung der Engine kommt bei 2921 von 2932 Tönen auf höchstens 25 mB Unterschied in der Lautstärke und 60 mB in der Balance (im Median 1 bis 3 mB). Die übrigen 11 sind das erste Abspielen des Generatorbrummens, das das Original startet, bevor es ihm den Ort nennt.

**Hall und Verdeckung** (belegt, `wDSound.dll` `0x10002ce0`): Beide gibt es nur mit 3D-Hardware, also Hardware-Stimmen mit den Eigenschaftssätzen von EAX 2.0 oder I3DL2, oder über A3D. Auf einer gewöhnlichen DirectSound-Karte und ab Windows Vista ohne Zusatzprogramm spielt das Original weder das eine noch das andere. Die CD bringt `Use EAX=1`, `Use Hardware=1` und `Use Occlusion=0` mit. Hall: `zReverb` schaltet auf sein Signal die Vorgabe seines Namens aus `reverb.dat`. Verdeckung (`0x10005a60`): frei, Sicht verdeckt (−2800 mB) oder außerhalb des sichtbaren Bereichs (−6400 mB, Werte in `audio.dat`). Die Engine baut die Verdeckung nicht und den Hall nur als Option.

**Hall im Original** (belegt):

- `reverb.dat` hat je Raum nur eine Zahl, `EAX Environment` 0 bis 25 (Schreibweise von Schlüssel und Namen schwankt). Fehlt der Raum, etwa `h_reverb_start` in `m01_a`, ist es 0 (`zreverb.dll` `0x10001380`). Vor dem ersten Signal ist der Hall aus (Raum auf −10000 mB). Über 25 meldet das Original einen Fehler und lässt alles, wie es ist.
- `ApplyReverbSetting` (`wDSound.dll` `0x10003990`) hat zwei Wege. Mit EAX geht nur die Nummer an die Karte (Eigenschaft 11 des Hörers), die Klangwerte stehen in der Karte. Mit I3DL2, das zuerst gefragt wird, gehen zwölf Werte aus einer eigenen Tabelle hinaus (`0x1000b2c8`, Schritt 0x30).
- Hall bekommen nur Töne mit Ort im Level: Sie liegen in 3D-Puffern der Hardware (`0x10003b90`, Schalter 0x200b4). Töne aus einem Eintrag `(2D)` und solche mit `Force Software` liegen in Software-Puffern ohne 3D (0xe8) und bleiben trocken, also die eigenen Töne der Figur, der Funk und die Umgebung.

**Hall in der Engine** (Tests `audio_reverb`, `audio_reverb_of_a_level`): Option `Reverb` im Menü "Audio", im Launcher und in `slavezero.ini`, ab Werk aus. Sie wirkt nur zusammen mit `Modern Controls`; ohne sie ist die Mischung Wert für Wert die alte. `Use EAX` aus `szOptions.ini` schaltet sie nicht ein. Welcher Raum gilt und welche Töne hallen, ist wie im Original.

- Der Klang ist ein eigener Software-Hall (`engine/audio/reverb.cpp`): sechs erste Echos und acht verkoppelte Verzögerungen, gemischt in Mono und auf beide Ohren verteilt. Die Werte je Nummer sind die veröffentlichten der EAX-Umgebungen (`docs/quellen.md`), nicht die Tabelle aus `wDSound.dll`, die in den Pegeln abweicht.
- Vermutet, weil keine Aufnahme mit EAX-Karte vorliegt: die Lautstärke des Halls gegen den trockenen Ton und dass er mit der Entfernung genauso leiser wird wie dieser.
- Nicht umgesetzt: Dichte und Modulation der Vorgaben. Ein `Decay HF Ratio` über 1 zählt als 1.

Fahrzeuge (belegt, `GetRandomExplosionName`): `Explosion Type` (bei `zFireFly` `Explosion Sound Type`) im Abschnitt von `SlaveZero.dat` wählt den Topf, 0 `e_explosion_small_01` bis `05`, 1 `e_explosion_glass_01` bis `03`, 2 `e_explosion_big_01` bis `05`; das Original lost je Objekt beim Laden. Das gilt für Autos, Läufer, `zAPC`, `zHyena`, `zFireFly`; `zPiranha` und `zTank` nennen keinen Typ. `v_car_crash` nennt kein Programm und kein Level.

In der Engine (belegt, Tests `battle_noises`, `battle_steps_sound_and_splash`, `battle_punch_and_stomp_sound_where_they_land`, `battle_visor_sounds_on_an_enemy`, `battle_doors_orbs_and_machines_sound`, `battle_a_car_hoots_at_who_is_in_its_way`, `battle_a_shot_car_blows_up_and_falls_over`, `battle_fallen_building_throws_out_its_girder`, `battle_stuck_gate_sounds`, `battle_launchers_sound_when_taken_and_when_empty`, `battle_commandos_squish`, `battle_titan_drops_and_lands`, `battle_bomber_blows_up_with_the_sound_of_its_bombs`, `battle_hovercars_rush_by`, `audio_intros_channels_and_placed_loops`): alle Zeilen der Tabellen oben für Figur, Visier, Tore, Verkehr, Heilkugeln, Zerstörbares, Gebäude, Explosionen und die gebauten Waffen. Abweichungen:

- Schwebeautos: Der Ton läuft als Schleife und hört bei 500 Einheiten auf, statt auszuklingen.
- Kommandos: Nur die Figur läuft einen um. Im Original zählt jedes Objekt, auch ein Fahrzeug.
- Hupe: "gesehen" ist freie Sicht vom Kopf der Figur zum Wagen, das Original fragt die sichtbare Menge der Kamera. Der Fahrer, der danach aussteigt, fehlt.
- Raketenwerfer: Der Bereit-Ton kommt beim Aufnehmen (ein Shrieker liegt in `m05_a`, `m07_b`, `m09_a` und `m15_b`), in Szenen nicht (Wort `+0x98` der Figur ist dann 0). Ihren `StowSound` laden `zShrieker` und `zStoneDog` und spielen ihn nie, die Nachricht 0x5dd kennt keins der beiden Skripte (`0x10001600`, `0x10001650`).
- `zHyena`: Was eine Hyena abfeuert, steht in Wort 11, welche Töne sie lädt, in Wort 12 (je 0 Streifen, 1 Torpedo, 2 Bombe; `0x100012b0`, `0x10001520`, `0x10002a70`). Wort 9 ist nicht die Waffe, sondern die Angriffsgruppe zu Wort 0 = 2. In allen Levels ist Wort 11 null: Keine Hyena des Spiels wirft Torpedos oder Bomben. Nur zwei in `m15_a` laden die Töne der Torpedos (Wort 12 = 1): ihre eigene Explosion ist `e_explosion_generic_01`, sie feuern trotzdem Streifen. Eine Bombe ist beim Abwurf stumm und klingt beim Einschlag wie jedes Geschoss von `zBullet`.
- Ohne die Animationen (Tests auf gemachten Daten) treffen Faust und Stampfen sofort.
- Gegner: Die Werte `Fire Pitch Min` und `Max` und `Hit Pitch Min` und `Max` versetzen die Rate (vermutet; `zPiranha.dll` und `zSentinel1.dll` nennen die Schlüssel). `zPiranha` spielt je Schuss den Abschluss statt Schleife und Abschluss.
- Das Ziel des Visiers ist der Gegner unter dem Fadenkreuz, Autos und Läufer zählen nicht (vermutet).
- Die Ton-Auswahl hat eigene Zufallszahlen und ändert den Kampf nicht.

Nie gespielte Geräusche aus `audio.zip`, nach Grund (belegt: welche Skript-DLL, Tabelle oder welches Level den Namen nennt; "ungenutzt" ist vermutet, weil ein Name auch zusammengesetzt werden kann):

| Gruppe | Grund |
|---|---|
| `mp_*` | Mehrspieler, nicht gebaut; kein Skript nennt sie |
| `b_boss1_intro_raise`, `b_boss3_plasma_storm`, `a_blackwidow_rise`, `a_blackwidow_lower`, `e_sdl_alarm_loop` | Gegner gebaut, aber die Engine liest den Schlüssel aus `SlaveZero.dat` nicht (`Intro Rise Sound`, `plasma storm`, `Rise Sound`, `Lower Sound`, bei `zSDS` `Move Loop Sound` und `Warning Sound`) |
| `a_ped_scream_*`, `a_ped_splat`, `w_slave0_pipe_*` | Schreie, Platschen und Träger-Töne: nicht gebaut (`Scream1Sound`, `Splat Sound`, `Girder Whiff`, `Girder Hit` liest die Engine nicht) |
| `e_blackwidow_step`, `a_umberknight_*`, `a_slivergun_*`, `a_sovkhan_*`, `a_spawn_*`, `a_spotlight_death`, `a_slave0_surf_*`, `v_truck_*`, `v_cruiser_*` | `SlaveZero.dat` nennt sie nicht; wer sie im Original spielt und ob die Engine sie spielt, ist nicht geprüft |
| `a_wolf_step`, `a_ghost_step_water_loop`, `w_plasmaburst_bullet_hit` | geladen, im Original ohne Anlass: die Animationen der Wolfsspinne haben kein Ereignis, die anderen liest kein Code (belegt) |
| `e_swr_door_jaw_open_stuck` | gebaut, aber ohne Anlass: Kein Level hat ein Tor mit `door_halt` |
| `w_stonedog_dry`, `w_stonedog_ready`, `w_stonedog_stow`, `w_stonedog_reload`, `w_stonedog_gun_dry`, `_fire`, `_ready`, `_stow` | `SlaveZero.dat` nennt für den StoneDog andere: Leerklicken und Schuss des Shrieker, zum Laden `w_stonedog_gun_reload` |
| `v_car_a_loop`, `v_car_b_loop`, `a_slave0_strafe_outro`, `w_avenger_gun_fire_loop`, `_outro` | in einer Tabelle oder nur im Archiv, kein Programm liest sie |
| `v_car_crash`, `v_car_crushed`, `e_building_*_death_*`, `e_crate_death_*`, `claxon`, `e_claxon_loop`, `e_fire_*`, `e_flavor_glass_shatter`, `m_m1_comm_signal_*`, `m_m1_comm_thrum`, `a_slave0_hit_slug`, `a_slave0_land_water`, `a_enemy_*`, `i_hud_pickup_*`, `i_splashscreen_intro`, `e_explosion_*_w`, `w_firestreak_bullet_hit*`, `w_ironroar_shell_land`, `w_weapon_stow` (`zAvenger` und `zPlasma200` laden `StowSound` und spielen ihn nie), `w_avenger_gun_reload` und die übrigen `_reload`, `_stow`, `_ready` ohne Tabelleneintrag | im Original vermutlich ungenutzt |

Alles Übrige mit `e_`, `m_` und `vo_` hängt an Objekten der Level (Umgebung, `z3DAudio`, Explosionen) und spielt, sobald das Level gebaut ist.

Offen: was die Worte 0 bis 3 von `zReverb` und Wort 10 von `zJukeBox` bedeuten sollten, ob der Warnton bei wenig Panzerung noch an einer zweiten Bedingung hängt (vermutet: die Figur lebt) und was die 3D-Hardware aus den Entfernungen macht.

Vergleich mit dem Tonprotokoll des Originals (`sound_m01_a`, die ersten 46 s von `m01_a`, belegt):

- Gleich: Kettengewehr (28 von 28 Schüssen), Schritte samt 5 und 5 Wasserschritten in der Eröffnungsszene, Landung, Schrei, Funksprüche, Raketenwerfer, Generatorbrummen.
- Nur im Original: 36 mal `e_explosion_small_01`. Dort stehen am Anfang Autos ineinander und gehen hoch, weil das Orakel den Zufall durch einen Zähler ersetzt; die Engine kennt keine Zusammenstöße.
- Nur in der Engine oder anders oft: `v_car_a_honk` (dort hupen wegen des Zählers alle mit `v_car_b_honk`), andere `Ouch Sound` und Querschläger (Auslosung), häufigere Treffer an der Figur (Verhalten der Gegner).
