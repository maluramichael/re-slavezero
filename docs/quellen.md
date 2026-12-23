# Slave Zero: vorhandene Arbeit, die uns beschleunigt

Stand der Recherche: 18.12.2026, Lösungen und Videos 22.12.2026. Formatangaben fremder Quellen sind nur so weit geprüft, wie `exploration.md` es sagt. Lizenzen per GitHub-API bzw. Repo geprüft, sonst steht "nicht geprüft". Nichts davon heruntergeladen oder ausgeführt außer Textseiten.

Nutzungsregel: MIT/BSD/Apache mit Namensnennung nutzbar. GPL/AGPL nur als Wissensquelle. Ohne Lizenz nur lesen.

## Kurzfazit

- Keine Dekompilierung, keine Recompilation, kein Source Port und keine Engine-Neuimplementierung von Slave Zero gefunden. Kein Eintrag in https://recomp.fyi/data/projects.json.
- Texturformat `.tex`: so gut wie gelöst. Archive sind ZIP.
- Modell-, Animations-, Level- und DAT-Formate: nirgends dokumentiert. Das ist unsere Hauptarbeit.
- Beste Einzelquelle: slave-zero-modern (MIT).

## Die Engine

- Name: "The Ecstasy Engine". Belegt durch das Handbuch der Dreamcast-Fassung und die `readme.txt` der CD, außerdem https://en.wikipedia.org/wiki/Slave_Zero und https://www.pcgamingwiki.com/wiki/Slave_Zero
- Entwickler: Accolade, Vertrieb Infogrames. Copyright-String in der DC-Binary: Accolade Inc. 1997.
- Kein weiteres Spiel auf der Engine bekannt (nur eine schwache Quelle, unbestätigt).
- DC-Binary enthält Kennungen von Sega-Shinobi-Bibliothek und KAMUI2. Die verbreitete Behauptung "DC-Fassung läuft auf Windows CE" ist damit unbelegt.
- Ein Nutzer im XeNTaX-Forum gibt an, die Entwickler hätten mit 3ds Max und eigenen Skripten gearbeitet (unbestätigt).

## Code-Projekte

### slave-zero-modern
- https://github.com/miibrito92/slave-zero-modern
- Lizenz: MIT (geprüft). Nutzbar mit Namensnennung.
- Was es ist: Ersatz nur für die Renderer-DLL (D3D11) plus Fixes und Launcher für die GOG/Steam-EXE. Keine Dekompilierung, kein Port, keine Spieldaten.
- Inhalt:
  - `docs/hwapi.md`: Renderer-Schnittstelle. Die EXE lädt die in `szOptions.ini` unter `Renderer DLL=` genannte DLL und löst 33 `hwAPI_*`-Exporte (`__cdecl`) auf. Dazu Render-Kontext-Offsets, Vertex-, Primitiv- und Textur-Header, Flag-Bits, Lightmaps (ARGB1555), W-Buffer.
  - Spielinterna: Frame-Timer in Ticks von 1/120 s (maximal 120 fps), Input über `Scripts/wInputKBM.dll`, Belegung in `szOptions.ini` `[Controls]`, Controller-Baum mit Skriptnamen, 5 Kameras, Welt mit z nach oben.
  - Bugs: `wHud.dll` rechnet fest mit 640x480 (Fadenkreuz), Pufferüberlauf in `wHud` bei langen Installationspfaden, Savegames speichern rohen Skript-Objektspeicher samt Zeigern, CPU-Takt-Messung mit `cli`/`sti` stürzt unter NT/Wine ab.
  - `tools/make-texture-pack.py`: liest und schreibt `.tex` (Format unten). `tools/ghidra_scripts/ExportDecomp.java` und `tools/decompile.sh`: Ghidra-Export.
- Achtung: Adressen gelten für die GOG-EXE, nicht für unsere CD-Fassung. Seine Rolle für `zShrieker` ("Message-Drohne") widerspricht den DC-Strings, wo es das Raketenwerfer-Skript zu sein scheint.
- Für unsere Engine: Renderer-Schnittstelle und Primitiv-Flags zeigen, was der Originalrenderer können muss.

### berrry-wine, RE-Notizen zur Demo
- https://github.com/vgrichina/berrry-wine/blob/main/docs/re-notes/slave-zero-demo.md
- Lizenz: MIT (geprüft).
- Liefert: Skript-System der Demo. `CreateController` (0x41bb00) lädt das Skriptmodul, Gateway-Export `<SKRIPT>_Gateway_Callback`, `PassMessage` (0x41b920) mit (Controller, Kommando, Nachricht), verzögerte Nachrichtenschlange, Nachrichtenaufbau (+0 Kommando, +0x18 Nutzdaten). Liste der geladenen DLLs, Bug beim Stream-Abbau in `wDSound`.
- Nutzbar mit Namensnennung. Adressen gelten für die Demo.

### glide-ng, Spieleintrag
- https://github.com/eugenenuke/glide-ng (Ordner `docs/catalog/games/slave-zero/`)
- Lizenz: GPL-3.0. Nur Wissen.
- Liefert: GOG v5.7 läuft mit Glide-3.x-Wrapper, `cli`/`sti`-Patch an Datei-Offsets 0x1cc49 und 0x1cc81, Tastenbelegung, Auflösung über `szHardware.ini`.

### reccmp und Flycast
- https://github.com/isledecomp/reccmp (AGPL-3.0-or-later): Vergleichswerkzeug fürs Matching, nutzen wir als Werkzeug, kein Code übernehmen.
- https://github.com/flyinghead/flycast (GPL-2.0): Dreamcast-Emulator, enthält Widescreen-Cheat für die PAL-Fassung T15104D. Als Referenz zum Verhaltensvergleich.

### Kleinere Funde
| URL | Lizenz | Inhalt |
|---|---|---|
| https://github.com/flyingwaff1e/AutoSplitter (`slavezero.asl`) | MIT | Speicher-Offsets in `d3d_SlaveZero.exe`: Levelname 0xDC2C4, Ladezustand 0xE5FCC, Zeiger Endboss-Leben 0xE98F4 (+0x88), Endlevel `M15_C` |
| https://github.com/ElTentakel/Glidulator | GPL-2.0 | Demo läuft mit `Renderer DLL=3dfx.dll`, unter Wine Absturz beim Levelladen |
| https://github.com/Daniel-Lobo/WineHooks | keine Lizenz | Kompatibilitätsnotiz: Mipmaps abschalten führt zum Absturz vor dem Menü, Cheat-Tabellen |
| https://github.com/romhackersbr/romhackersbr-db | keine Lizenz | Hinweis auf "Slave Zero Text Editor" v0.5 (2009) für Spieltexte |
| https://github.com/elbereth/DragonUnPACKer | keine Lizenz im API-Ergebnis | Öffnet die Slave-Zero-`.ZIP` nur mit dem normalen ZIP-Treiber |


## Formatwissen

### Archive (belegt durch DC-Strings, für PC plausibel)
- ZIP: `\data\dat.zip`, `textures.zip`, `music.zip`, `ambient.zip`, `vo.zip` bzw. `vo_gr/sp/it/fr.zip`, dazu je Mission ein ZIP (PC: Unterordner `Missions`).
- DAT: `slavezero.dat`, `SlaveZeroEasy.dat`, `SlaveZeroHard.dat`, `SlaveZeroMulti.dat`, `strings.dat` (plus Sprachfassungen), `audio.dat`, `reverb.dat`, `emitters.dat`, `szDestructible.dat`. Quell-INIs heißen passend (`slavezero.ini`, `audio*.ini`, `emitters*.ini`, `strings.ini`, `szdestructible.ini`).
- Chunk-basiertes Format mit "header chunk", "version chunk", "key chunk".

### Texturen `.tex`
Quelle: `make-texture-pack.py` (MIT) und XeNTaX-Thread.
- Header: 4 x uint32 little endian: Breite, Höhe, Frames, Flags. Pixel ab Offset 16.
- Flags: 0x8 Mipmaps (alle Stufen je Frame am Stück), 0x200 ARGB8888, 0x800 8 Bit Graustufen. Sonst 16 Bit: 0x100 ARGB4444, 0x80 ARGB1555, ohne Flag RGB565.
- ZIP ohne Unterordner. `phoney64.tex` ist Pflicht-Ersatztextur.
- `*_bump1` Farbe ohne Beleuchtung (256x256), `*_bump2` Höhenkarte, nur beim eigenen Mech (`a_Slave0_live_*`). `i_font*` sind Schriften.
- Rund 330 von 1415 Texturen sind 32 Bit.

### Modelle, Animationen, Level
- Keine Dokumentation und kein Extraktor gefunden (XeNTaX, ResHax, ZenHAX). Laut XeNTaX-Thread proprietäres Format, das Modell und Animationen in einer Datei bündelt.
- Hinweise aus den DC-Strings:
  - `blueprint.bp` je Level mit Versionsprüfung ("Out of date mission").
  - "Mission Chunk Names", `preload_%s.txt` mit Einträgen `resourcename.ext`.
  - Level braucht den dynamischen Punkt `player_start_1`, ist in Regionen (Sichtbarkeit) geteilt.
  - Skriptobjekte bekommen Eigenschaften, die ein Export-Werkzeug namens "PIE" schreibt (Annahme: Exporter-Plugin).
  - Namenspräfixe: `a_` Akteure, `v_` Fahrzeuge, `w_` Waffen, `p_` Pickups, `e_` Effekte, `i_` Oberfläche.

### Skripte (DLL je Skript, Namen aus den DC-Strings)
- Spieler und Bosse: `zPlayer`, `zSlave1`, `zBoss1` bis `zBoss5`.
- Fahrzeuge: `zTank zAPC zHyena zFirefly zManta zDropship zCruiser zZeppelin zTrain zTraffic zConvoy zHover zWalker zTurret zCommando`.
- Gegner: `zSentinel1 zArbiter zJammer zTitan zPiranha zBlackWidow zUmberKnight zRaider zShiva zBloodKnight zWolfSpider zGhostSpider zEmbryo zFetus zPed`.
- Waffen: `zAvenger zIronRoar zCyclone zPlasma200 zPlasmaBurstCannon zPlasmaRailCannon zPlasma400 zDmatRifle zSiegeCannon zShrieker zStoneDog zValhalla zTorpedo zFireStreak zZuluMEMS zZulu`.
- Welt: `zLevel zDoor zDestructible zBuilding zTrigger zPath zMessage zCounter zTimer zPickup zSDS zFMA zHealthMeter zSpotlight zWeather zWavyWater zVoiceOver zJukebox zAmbientAudio zReverb zVisibility`.
- `zSDS` spawnt Gegner, `zFMA` steuert Zwischensequenzen (Befehle wie `give_weapon_`, `give_ammo`, `remove_weapons`, `restore_weapons`).
- Balance-Werte stehen als benannte Schlüssel in den Daten (z. B. "Iron Roar Shot Damage").

### DC-Audio und -Grafik
`.ADP`, `.KAT`/`.NAM` (Soundbänke), `.STR` (Streams), `.PVR` (Texturen), VMU-Saves.

### Werte der EAX-Umgebungen

- `include/AL/efx-presets.h` aus https://github.com/kcat/openal-soft (abgerufen 23.12.2026): die Umgebungen von EAX als Zahlen, in der Reihenfolge ihrer Nummern 0 bis 25. Übernommen sind nur die Zahlen (`engine/audio/reverb.cpp`), kein Code; die Datei selbst nennt keine Lizenz.
- Gegenprobe: die Makros `I3DL2_ENVIRONMENT_PRESET_*` in `include/dsound.h` von https://github.com/wine-mirror/wine nennen dieselben Nachhallzeiten.

## Mod- und Format-Foren
- XeNTaX-Spiegel (keine Lizenz, nur lesen): https://github.com/XeNTaXBackup/XeNTaXBackup.github.io
  - "Slave Zero texture files .tex": Daten ab 0x10, Noesis-Python-Skript `tex_SLaveZero_tex.zip` erwähnt, Demo-Texturen weichen von der Verkaufsfassung ab.
  - "Slave Zero (1999) model extraction": ungelöst.
- https://www.gog.com/forum/slave_zero/higher_resolution_texture_for_slave_zero : HD-Tausch der Spielertexturen, Dateien müssen im ZIP-Root liegen. Erwähnt das Werkzeug "Texer" (tga/flc nach tex), es liegt auf der eigenen CD unter `TOOLS/Tools/`. Kein Re-Import-Werkzeug bekannt.

## Patches und Kompatibilität
Quelle: https://www.pcgamingwiki.com/wiki/Slave_Zero (gelesen über die öffentliche Wiki-API, die HTML-Seite blockt Abrufer).
- IDs: GOG 1207662553, Steam 328470. Release Windows 1999-11-19.
- DRM Retail: SafeDisc (Installer verlangt Laufwerk D:), LaserLock in der EU. GOG/Steam bringen nGlide mit. Steam hat laut slave-zero-modern dieselbe EXE und Daten wie GOG.
- Offizielles "Slave Zero Update": LAN bis 4 Spieler, Force Feedback. https://community.pcgamingwiki.com/files/file/544-slave-zero-update/
- DDRAW-FPS-Fix, VOGONS-Patch (vogons.org, f=24 t=53121: erzwungene Auflösung, Fadenkreuz, Rand, Gamma, Tempo), Dinputto8 gegen DirectInput-Probleme (Lizenzen nicht geprüft).
- Konfiguration im Spielordner. Saves in `savegame`. Fenstermodus: `szOptions.ini` mit `Display Mode Wanted=9` und `Windowed Mode=1`. `szHardware.ini` nutzt die Schlüssel `Width` und `Hight` (Tippfehler im Original).
- Bekannte Probleme: Fadenkreuz über 640x480 verschoben, etwa 30 FPS unter Win8 mit D3D, Absturz bei Alt+Tab, True Colour und Bump Mapping nur mit D3D, Probleme bei Installation auf D: (Steam-Nutzer, unbestätigt).
- Ruckeln: `Maximum Texture Usage Per Level` in `szOptions.ini` von etwa 12 MB auf 128 MB (eine Quelle, unbestätigt): https://raodaozao.net/2024/11/25/blog-950/
- Sprachen: EN, FR, DE, IT, ES (Fan: CZ, PT-BR). Audio: A3D, EAX.

## Lösungen, Tipps und Videos

Ausgewertet in `spielwissen.md` (Missionen, Fehler des Originals, Tipps), dort mit Kürzel je Aussage. Eine zweite vollständige Textlösung gibt es offenbar nicht, auch nicht auf Deutsch.

| Quelle | Umfang | Zustand |
|---|---|---|
| http://pscd.ru/codes/sdccodes/ssdccodes/2711-slave-zero-prohozhdenie.html | Dreamcast, russisch, alle Missionen Schritt für Schritt, dazu Tipps | gelesen |
| https://www.video-games-museum.com/en/faqs/Dreamcast/8708-Slave-Zero.pdf | englisch, M01 bis Anfang M03, Mehrspieler | gelesen |
| https://strategywiki.org/wiki/Slave_Zero | nur Übersicht und Waffen, keine Missionsseiten | gelesen (Wiki-API) |
| https://gamefaqs.gamespot.com/dreamcast/198671-slave-zero/faqs/8147 | englisch, laut Liste unvollständig, 9 KB | gesperrt, ungelesen |
| https://www.mogelpower.de/manuals/Slave_Zero_Manual_Englisch.pdf | PC-Handbuch in fünf Sprachen, mit Hinweisen zur ersten Mission | gelesen (englischer Teil) |
| https://www.youtube.com/watch?v=knR6zvpDl_0 | PC, ganze Kampagne, 1:44 h, Kapitel je Mission, Einblendungen gut lesbar | in Stichproben gesichtet |
| https://www.youtube.com/watch?v=XQX61lqeso4 | PC mit Direct3D, schwer, M01 bis M08 | Einblendungen gesichtet |
| https://www.youtube.com/watch?v=W7PndCbJfks | Dreamcast, italienisch, ganze Kampagne, Zeiten in der Beschreibung | Einblendungen gesichtet |
| https://www.youtube.com/playlist?list=PLkZ_T5ZOnTkKvreVle7iw-b7WSD2Vew7w | PC, ein Video je Mission | nur Titel |
| https://www.youtube.com/watch?v=k-YJQzAY300 | Endkampf auf schwer | nur Titel |
| https://www.youtube.com/watch?v=1-6ZAVmGphQ | Dreamcast, 7 h in 4K, für Bildvergleiche | nur Titel |
| https://www.youtube.com/watch?v=yhCJYdWYbo4 | PC, 3 h, 720p ohne Kommentar | nur Titel |

## Speedrun
- Speedrun-Splits mit Missionsabschnitten: https://splits.io/4dr2 (die Schnittstelle der Seite meldete am 22.12.2026 "nicht gefunden")

## Cheats und Debug (nützlich beim Testen gegen das Original)
Quellen: https://www.cheathappens.com/2849-PC-Slave_Zero_cheats , https://www.cheatbook.de/files/slavezero.htm
- `T`, dann: `/goodies` (Waffen), `/i win` (Mission beenden), `/ouch`, `/weezie` (Gegner ignorieren), `/3prong`, `/wilcox`, `/onass`, `/big ass` (Beenden), `/mission NAME`.
- `/debug on`, danach Ctrl+Alt+7, dann Ctrl+Alt+3 (ignorieren), +5 (Munition), +6 (alle Waffen).
- `szOptions.ini` `[Settings]`: `Game Mode=0`, `Gallery Mode=1` (unbegrenzte Munition, R zum Fliegen).
- `/mission`, `/goodies`, `/debug on`, `/debug off` stehen auch in der DC-Binary.

## Lücken
- Modell-, Animations-, Kollisions-, Level- (`blueprint.bp`) und DAT-Format: selbst reverse-engineeren.
- Kein Interview mit Technikdetails lesbar (Seiten tot oder nur im Web-Archiv).
- Gesperrt für den Abruf und daher ungelesen: ModDB, VOGONS, GameFAQs, StrategyWiki, TV Tropes, NamuWiki (nur Suchmaschinen-Auszüge).
