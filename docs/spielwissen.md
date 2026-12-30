# Slave Zero: Spielwissen

Stand: 22.12.2026.

## Lesehinweis zur Verlässlichkeit

- Die Wege durch die Missionen stammen im Einzelnen weiter aus **einem** russischen Fan-Walkthrough zur Dreamcast-Fassung [PS]. Ziele, Bosse, Reihenfolge und Waffenfunde sind an drei Videos (zweimal PC, einmal Dreamcast) gegengeprüft. Die Marken *(1)* und *(2)* sagen, wie viele Quellen eine Angabe hat.
- Gut abgesichert ist die Gliederung: Die Zahl der Abschnitte je Mission in der DC-Dateiliste passt zum Walkthrough.
- Gegner- und Bossnamen aus Walkthrough und Wikis sind teils Übersetzungen. Interne Namen stehen in `quellen.md`.

## Rahmenhandlung

- 500 Jahre in der Zukunft. Der SovKhan (laut Wikipedia: Lu Chen) regiert mit der First Corporate Dynasty die vertikale Megacity S1-9, umgeben von einer verseuchten Flutebene.
- Die Guardians, ein alter Orden von Krieger-Priestern, leben verbannt in "the Suck", den Abwasserkanälen.
- Slaves sind aus kybernetischen Embryonen gezüchtete Kampfriesen mit Metall-Exoskelett und "Dark Matter" (NTR95879). Ein Embryo reift in zwölf Stunden.
- Die Guardians stehlen einen Slave. Der Pilot Chan verschmilzt mit ihm, daraus wird Slave Zero.
- Funksprüche im Spiel: Commander Li, Old One, Manta-Piloten, dazu der SovKhan (Namen der Sprachdateien: Li in M01, Old One in M01, M12, M14, M15, Manta in M12 und M14).
- Das Ende wird in Kritiken als abrupt beschrieben.

Quellen: Handbuch der Dreamcast-Fassung, https://en.wikipedia.org/wiki/Slave_Zero

## Aus den Spieldaten belegt

Die Erfolgs- und Niederlagetexte der CD (`TOOLS/Ini/strings.ini`) und die Kartenliste in `SlaveZero.ini`, in eigenen Worten. Bei Widerspruch gilt dieser Abschnitt vor den Walkthrough-Angaben darunter.

| Mission | Name im Spiel | Abschnitte | Ziel |
|---|---|---|---|
| 1 | Comm Tower | A, B | Kommunikationsanlage zerstören |
| 2 | Lower City | A, B, C | den äußeren Verteidigungsring zum Laborbezirk durchbrechen |
| 3 | Lab Attack | A, B, C | ersten großen Slave des SovKhan besiegen, die Embryonen entkommen |
| 4 | Sewer War | A, B | Basis der Guardians verteidigen |
| 5 | Escort Run | A, B, C | Konvoi mit Dark Matter durchbringen |
| 6 | (Teil von Escort Run C) | A | zweiter Slave des SovKhan, Gegner heißt Sangonar (im HUD "Sanguinar") |
| 7 | Trainwreck | A, B, C | Züge des Bezirks lahmlegen |
| 8 | Embryos | A, B, C | Embryonen sichern |
| 9 | High Climb | A, B, C | Außenring der Militärfestung, dritter großer Slave fällt |
| 11 | Dropships | A, B, C | Transportschiffe mit Slaves zerstören |
| 12 | Exo Rescue | A, B, C | genug Endoskelette für die eigene Armee sichern |
| 13 | Dmat Rifle | A, B, C | Geheimwaffe des SovKhan erbeuten |
| 14 | Upper City | A, B, C | in die kaiserliche Festung eindringen |
| 15 | Apocalypse | A, B, C, Abspann | den SovKhan vernichten |

## Missionen in Spielreihenfolge

Interne Namen: `M00_INTRO`, `M00_STARTUP`, dann M01 bis M09 und M11 bis M15. **`M10` gibt es nicht.** Die Ergebnistafel im Spiel zählt trotzdem durchgehend: "Mission 10 Success" steht nach den Dropships (`M11`), "Mission 11" nach den Endoskeletten (`M12`), "Mission 13" nach der Upper City (`M14`), gesehen in [V1], für Mission 11 auch in [V3] (Dreamcast). Die Texte darunter zählen nach den Dateien: `strings.dat` hat `END_TEXT_Mission00` bis `09` und `11` bis `15`, kein `10`. [PS] und unsere Überschriften zählen nach den Dateien. Eine Quelle, die "Mission 13" schreibt, kann also `M13` oder `M14` meinen.

Die Buchstaben sind die Abschnitte laut Dateiliste. Die Cheat-Liste von [CB] kennt kein `M02_C` und kein `M05_C`.

**Belege:** *(1)* heißt: nur eine Quelle. *(2)* heißt: mindestens zwei unabhängige Quellen. Ohne Marke stammt eine Angabe allein aus [PS]. Die Videos sind in Stichproben gesichtet (V1 alle zehn Sekunden ein Bild, dazu in V1, V2 und V3 die Einblendungen alle zwei Sekunden): Was dort fehlt, ist kein Gegenbeweis. Links und rechts in [PS] sind nicht nachgeprüft.

| Datei | Tafel | Name | Boss oder Balken im HUD | V1 ab | V3 ab |
|---|---|---|---|---|---|
| M01 | 01 | Comm Tower | Generator One, Two, Three; Titan | 2:14 | 0:00 |
| M02 | 02 | Lower City | keiner | 5:36 | 10:11 |
| M03 | 03 | Lab Attack | Nemesis; Argilus | 9:33 | 16:54 |
| M04 | 04 | Sewer War | Rebel Base (beschützen) | 17:12 | 31:04 |
| M05 | 05 | Escort Run | keiner | 22:34 | 40:10 |
| M06 | 06 | Escort Run | Sanguinar | 31:46 | 49:29 |
| M07 | 07 | Trainwreck | Train Array | 36:16 | 54:15 |
| M08 | 08 | Embryos | Shiva | 43:17 | 1:05:49 |
| M09 | 09 | High Climb | Revenant Prime | 48:45 | 1:15:08 |
| M11 | 10 | Dropships | zwei Schiffe, das zweite heißt Pegasus Two | 54:50 | 1:29:00 |
| M12 | 11 | Exo Rescue | Endoskeleton (beschützen) | 1:03:39 | 1:41:33 |
| M13 | 12 (vermutet) | Dmat Rifle | Generator One, Two; Maloar | 1:12:45 | 1:59:09 |
| M14 | 13 | Upper City | keiner | 1:24:58 | 2:21:53 |
| M15 | 14 (vermutet) | Apocalypse | SovKhan | 1:30:54 | 2:30:50, Endkampf 2:38:27 |

### M01 (A, B): Comm Tower
- **Ziel:** drei Generatoren zerstören, die die Funkanlage versorgen *(2: Handbuch, [V1])*.
- **Weg A:** Straße entlang, Läufer und kleine Panzer einzeln an den Ecken nehmen. Ein Schütze auf einer Brücke fällt mit ihr, wenn eine Rakete sie trifft *(1: [VG])*. Der erste Generator sperrt die Straße, dahinter geht es über eine Stufe bzw. Brücke zum Ausgang *(2: [PS], [VG])*.
- **Weg B:** durch Wasser und über Brücken zum zweiten Generator, dann auf den Platz mit dem Titan. Nach ihm öffnet sich das Tor zum dritten Generator, neue Läufer kommen *(2: [PS], [V1], Handbuch)*.
- **Titan:** Abstand halten, schießen, wenn er für seine Raketen stehen bleibt, Platz wechseln *(2: Handbuch, [PS], [VG])*. Die Häuser am Platz vorher von oben zerstören.
- **Funde:** Iron Roar in A in einem Durchgang rechts des Wegs *(2: Handbuch, [PS])*. Stone Dog am Anfang von B in der Grube mit Wasser hinter einem braunen Block, den man mit der Faust öffnet *(2: [PS], [V2]; das Handbuch deutet ihn an)*. PPR-2 schon in dieser Mission *(1: [V2], schwer)*.
- **Falle:** Abstand zum Generator halten, seine Explosion schadet.

### M02 (A, B, C): Lower City
- **Ziel:** durch den Verteidigungsring zum Laborbezirk (Tafel). Unterwegs die Tore bzw. Aufzüge zerstören, aus denen Sentinels nachkommen *(2: [PS], [VG])*.
- **Weg:** Nach der Szene mit den drei Wachen vom Sims aus die ersten Tore treffen, dann hinunter und mit dem Aufzug hoch, Straße, kleiner Aufzug, Halle, großer Aufzug. Danach Gänge, offene Plätze mit weiteren Toren und eine Insel, breite Straße, Aufzug abwärts, letzte Halle mit vier Toren, Aufzug *(2: [PS], [VG])*.
- **Tipp:** Zuerst die Tore, dann die Gegner. Ein Tor braucht zwei Raketen *(1)*.
- **Funde:** PPR-2 auf der Insel im Wasser. Im Wasser am Anfang wartet eine Spinne.

### M03 (A, B, C): Lab Attack
- **Ziel:** ins Labor eindringen, in dem die Embryonen wachsen. Der erste große Slave fällt, die Embryonen entkommen (Tafel).
- **Weg:** erste fliegende Sentinels, Straßen mit Toren, durch das grüne Wasser in den Abwasserschacht *(2: [PS], [VG])*. Dahinter Plattformen und eine Tür, hinter der die Nemesis steht. Aufzug, Halle mit Fliegern, Aufzug abwärts, zwei Titans zugleich, roter und dann grüner Gang zu Argilus.
- **Nemesis:** ein gelandetes Schiff mit Embryonen und eigenem Lebensbalken *(2: [PS], [V1], [V3])*. Aus der Tür heraus beschießen, dann kommen weniger Sentinels. Der Kampf kostet viel Munition: in [V1] war die ballistische leer.
- **Argilus:** steht in einem Becken in der Mitte des Raums *(2: [PS], [V1])*. Umkreisen, auf den Kopf zielen, Pickups liegen im Raum. Sein Balken steigt offenbar wieder *(1: Videotitel [VB])*.

### M04 (A, B): Sewer War
- **Ziel:** die Basis der Guardians retten *(2: Tafel, [PS])*.
- **Weg:** In A Kanäle und Säulenräume mit Spinnen an Wand und Decke. In B Sprünge über Fässer und Rohre, dann eine Halle, deren Tür zufällt, bis alle Spinnen tot sind.
- **Verteidigung:** Der Balken "Rebel Base" gehört der Basis *(2: [V1], [V2])*. Die Angreifer kommen aus zwei Toren und zielen auf die Basis: so stehen, dass beide Tore im Blick sind.
- **Funde:** PS(7) in einem Seitenraum von A (der Funk schimpft über den Umweg) *(1: [PS])*, in [V1] erst während der Verteidigung.
- **Falle:** Runde Türen öffnen auf Schuss und schließen von selbst, man kann darin eingeklemmt werden *(1: [PS])*.

### M05 (A, B, C): Escort Run
- **Ziel:** den Konvoi mit der Dark Matter durchbringen *(2: Tafel, [PS])*. Verloren ist erst, wenn alle Schiffe sinken, eines genügt.
- **Weg:** Vorauslaufen und jede Halle räumen, bevor der Konvoi kommt. Er hält vor geschlossenen Türen, bis sie aufgehen. An der Gabelung in B fährt er links, der Spieler räumt rechts den Raum voller Spinnen, sonst bleibt die Tür zu. Die letzte Halle öffnet nach dem letzten Gegner.
- **Funde:** Valhalla *(1: [V1] bei 27:50)*, andere finden sie erst in M08.

### M06 (A): Escort Run, Flucht
- **Ziel:** selbst aus der Kanalisation kommen *(2: Tafel von M05, [PS])*.
- **Weg:** Tunnel mit Spinnen an der Decke, Halle mit Spinnen und Fliegern, den Kanal hinab zum Boss.
- **Sanguinar:** So steht der Name im HUD ([V1], [V2], [V3]), der Eintrag in `strings.ini` heißt Sangonar. Schwebt in einem Schacht, in dem Säure steigt *(2: [PS], [V1], [RZ])*. Auf dem Sims in Bewegung bleiben, mit der Säure nach oben, Dauerbeschuss verhindert seine große Plasmawelle. Vor seinen Lenkgeschossen hinter ein Hindernis, die Säure verschluckt Pickups *(1: Suchauszug [TV])*.

### M07 (A, B, C): Trainwreck
- **Ziel:** die Züge des Bezirks lahmlegen *(2: Tafel, [PS])*.
- **Weg:** gepanzerte Wagen, auch von Hubschraubern abgesetzt, dann Hochstraßen mit Titans und Fliegern. In B stürzt nach einer Szene die Brücke ein, der Weg führt darunter durch. In C an den Gleisen entlang in einen blauen Raum *(blauer Gang auch in [V1])*.
- **Train Array:** kein Gegner, sondern die Verladeanlage mit eigenem Balken *(2: [V1], [V2], [V3])*. Die rote Scheibe oben treffen, wenn der Funk es sagt. Titans landen laufend nach, Pickups liegen verteilt.
- **Funde:** Cyclone am Anfang von B *(2: [PS], [V1])*, Hellspike später in B *(2: [PS] ohne Namen, [V3])*.
- **Falle:** Züge töten sofort. Die Flugzeuge am Himmel hören nie auf.

### M08 (A, B, C): Embryos
- **Ziel:** die Embryonen sichern *(2: Tafel, [PS])*.
- **Weg:** A über Plätze und eine Brücke, B durch Zugtunnel und Höfe mit fliegenden Titans, C über Gleise und Bahnsteige zum Zug.
- **Shiva:** Der "erste weiße Riese" aus [PS] trägt am Anfang von C den Balken "Shiva" *(2: [PS], [V1])*. Nicht zum Schuss kommen lassen, sein Strahl hält lange an.
- **Ende:** am Zug Flieger, Titans und Raketenschützen besiegen. Danach stürzt in einer Szene etwas ein, und der SovKhan ist zu sehen *(1: [V1])*.
- **Funde:** Valhalla am Anfang von A *(2: [PS], [V2], [V3])*, PS-400 am Anfang von C *(2: [PS], [V2])*. [PS] meldet, dass B selbst auf die Energiewaffe umschaltet.
- **Tipp:** In den Wagen stecken Pickups. Vor dem Titan über dem Gleis schützen nur Tunnelausgang und Bahnsteig.

### M09 (A, B, C): High Climb
- **Ziel:** in den Außenring der Militärfestung, der dritte große Slave fällt (Tafel).
- **Weg:** Hochstraßen, ein brauner Gang, schmale Brücken, Tor mit Aufzug. Danach Straße, Tunnel, Stufen und Dächer bis zum nächsten Aufzug *(2 im Groben: [PS], [V1])*.
- **Revenant Prime:** zwei fliegende Teile über vier Hochhäusern *(2: [PS], [V1], [TV])*. Sie greifen abwechselnd an. Wenn sie sich vereinen, stehen sie still und sind gut zu treffen, dann zerstören sie das Dach, auf dem man steht: kurz vorher auf ein anderes springen. Jedes Mal bleibt ein Dach weniger.
- **Funde:** PS-400 gleich am Anfang *(2: [V1], [V3])*.

### M11 (A, B, C): Dropships
- **Ziel:** die Schiffe mit den Slaves zerstören *(2: Tafel, [PS])*.
- **Weg:** A durch eine Grube und mit dem Aufzug zum ersten Schiff, B durch Tunnel und Hallen mit Toren zum Aufzug, C durch Gruben und Gänge mit Shivas zum Aufzug vor dem zweiten Schiff.
- **Schiffe:** Beide haben einen Balken und stehen auf Beinen vor dem Spieler *(2: [V1], [V3])*. Zuerst das Tor links zerstören, dann auf den "Kopf". Gefährlich sind die Sentinels, nicht das Schiff.
- **Neue Gegner:** Schildträger und "Skelette". Dass "Slave One" hier auftritt, sagt nur [NW].
- **Funde:** eine neue Kanone und ein neuer Raketenwerfer in A *(1: [PS] ohne Namen, vermutlich Siege Cannon und Zulu)*.

### M12 (A, B, C): Exo Rescue
- **Ziel:** die Endoskelette sichern *(2: Tafel in [V1] und [V3])*. Mehrere Plattformen haben einen eigenen Balken "Endoskeleton" *(2: [V1], [V3])*: Schützen dort zuerst ausschalten. [PS] erklärt es so, dass die eigenen Mantas anfliegen können. Der Verlust eines Skeletts beendet die Mission *(aus den Missionsdaten, [exploration.md](exploration.md))*.
- **Weg:** A Halle, Tunnel und die erste Plattform, B Tore, grüner Gang, Grube und Aufzüge, C Rampe, Halle mit Toren, Grube, Tunnel, Aufzug und letzte Welle aus Fliegern.
- **Kein Boss** *(2: [PS], [V1])*.
- **Funde:** Zulu und danach Siege Cannon *(1: [V3] bei 1:45:06 und 1:49:46)*.

### M13 (A, B, C): Dmat Rifle
- **Ziel:** zwei Generatoren ausschalten und die Geheimwaffe erbeuten *(2: [PS], [V1], Tabelle oben)*.
- **Weg:** A über Rohre und Plattformen durch eine große Grube. B: "Generator One", zurück durch das Wasser, neuer Gang, "Generator Two", dann öffnet die Tür mit dem Energiefeld *(2: [PS], [GO])*. C: zwei Schächte über Plattformen hinab, Gänge, Aufzug.
- **Maloar:** So steht der Name im HUD ([V1], [V3]), "Maldar" bei [NW] ist falsch gelesen. Eine Riesenspinne mit langem Strahl in rundem Raum *(2: [PS], [V1])*. Seitlich ausweichen. Pickups lassen nur die kleinen Spinnen fallen, auch das Dark-Matter-Gewehr, ohne das die Munition kaum reicht. In [V1] und [V3] kommt es bei etwa halbem Balken.

### M14 (A, B, C): Upper City
- **Ziel:** in die kaiserliche Festung *(2: Tafel, [PS])*.
- **Weg:** A Hochstraßen und eine Halle mit vier Toren. B Sprünge über Sockel und schmale Stege nach oben, dann zwei parallele Straßen: das linke der roten Tore nehmen. C Plattformen im Schacht, Aufzug, Bogen zum Palast.
- **Neue Gegner:** Parasiten, Patrouillen mit Lenkraketen, erster roter Riese.
- **Tipp:** Das Dark-Matter-Gewehr trifft auch weit entfernte Gruppen. Raketen stoßen Gegner in den Abgrund. **Kein Boss** *(2)*.

### M15 (A, B, C): Apocalypse
- **Ziel:** den SovKhan töten *(2)*.
- **Weg:** A Palasthof, Keller, Vorratsraum, Höfe, Halle mit zwei roten Riesen. B Kanäle mit Spinnen, dem blauen Band an der Decke folgen, dann der Endkampf in C *(blaues Band und Statuenhalle auch in [V1])*.
- **SovKhan:** Nur der Kopf nimmt Schaden *(2: [PS], [RZ], [ST])*. Das Gebäude in der Mitte ist die Deckung, sein Tritt tötet sofort. Vier Stellen mit je einem Satz Pickups, dazu Vorräte im Gebäude, danach kommt fast nichts nach. Dark-Matter-Gewehr und Valhalla schaden am meisten *(2: [PS] für die Kombination mit Raketen, [ST])*. Kurz vor Schluss steigen violette Lichtsäulen auf *(2: [PS], [V1])*, laut [PS] ruft er "seine Kinder"; was sie bewirken, ist offen.
- **Vorher:** mit voller Munition ankommen, der Kampf ist sonst nicht zu gewinnen. Der Vorratsraum in A hilft.

## Bekannte Fehler des Originals

Aus Foren und Berichten zur PC-Fassung (GOG, Steam). Für uns heißt das: nicht nachbauen, aber beim Vergleich kennen.

| Wo | Fehler | Beleg |
|---|---|---|
| M15 Endkampf | Flugzeuge werfen grüne Kisten ab, die sich weder zerstören noch aufnehmen lassen. Die Munition reicht deshalb nur knapp | (2) [RZ], [ST] |
| M15 Endkampf | Waffen mit fallenden Geschossen (Siege Cannon, Valhalla) erreichen den Kopf bei hoher Bildrate nicht, mit 60 Bildern je Sekunde schon: Flugbahn vermutlich abhängig von der Bildrate | (1) [ST] |
| M15_B, seltener M13 bis M15_A | Absturz, wenn ein bestimmter Gegner stirbt oder ins Bild kommt. Hilft: vorbeilaufen, Level neu starten, dgVoodoo2 als Voodoo Banshee | (2) [GO], [ST], [V1] |
| M13 | Nach beiden Generatoren bleibt eine spätere Tür zu. Älteren Stand laden half | (1) [GO] |
| M09 und jeder Boss | Stirbt man zugleich mit dem Boss, geht es mit 0 % Leben und unverwundbar weiter. [PS] konnte dann nicht mehr speichern | (2) [PS], [CB] |
| M04 | In einer schließenden Tür eingeklemmt, Bildfehler, Kamera springt in die Ich-Sicht | (1) [PS]. Steckenbleiben allgemein auch bei [V2] |
| überall | Fadenkreuz über 640x480 verschoben, die Zulu schaltet dann nur oben links auf | (2) [SW], `quellen.md` |

## Allgemeine Tipps

- Tore immer zuerst zerstören, sonst kommen Gegner nach.
- An Ecken nur kurz heraustreten. Gegen große Gegner in engen Gängen hilft das Gegenteil: Dauerfeuer lässt sie nicht zum Schuss kommen.
- Pickups liegen lassen, bis man sie braucht *(2: Handbuch, [PS])*. Kleine Gebäude und Kisten durchsuchen *(2)*.
- Vor einem Boss liegen meist Vorräte. Nie stehen bleiben *(2: [PS], [RZ])*.
- Gegner an Kanten mit Raketen hinunterstoßen.
- Auf Schwer sind die Bosse vor allem eine Munitionsfrage *(1: [WA])*. [SW] hält dort die Valhalla für nötig.

Quellen der Missionen und Fehler:
- [PS] http://pscd.ru/codes/sdccodes/ssdccodes/2711-slave-zero-prohozhdenie.html (Dreamcast, leicht, vollständig)
- [VG] https://www.video-games-museum.com/en/faqs/Dreamcast/8708-Slave-Zero.pdf (nur M01 bis Anfang M03)
- [V1] https://www.youtube.com/watch?v=knR6zvpDl_0 (PC, ganze Kampagne, Kapitelmarken)
- [V2] https://www.youtube.com/watch?v=XQX61lqeso4 (PC, schwer, M01 bis M08)
- [V3] https://www.youtube.com/watch?v=W7PndCbJfks (Dreamcast, italienisch, ganze Kampagne)
- [VB] https://www.youtube.com/playlist?list=PLkZ_T5ZOnTkKvreVle7iw-b7WSD2Vew7w (PC, ein Video je Mission, nur Titel gelesen)
- [CB] https://www.cheatbook.de/files/slavezero.htm
- [RZ] https://raodaozao.net/2024/11/25/blog-950/
- [WA] https://waltoriouswritesaboutgames.com/2025/03/24/keeping-score-slave-zero/
- [SW] https://strategywiki.org/wiki/Slave_Zero/Weapons
- [ST] https://steamcommunity.com/app/328470/discussions/ ("Is the final fight broken?", "How do I beat Sovkhan?", "Crash issue - Apocalypse B")
- [GO] https://www.gog.com/forum/slave_zero/door_in_mission_13_wont_open , https://www.gog.com/forum/slave_zero/later_game_crashing
- [NW] https://en.namu.wiki/w/%EC%8A%AC%EB%A0%88%EC%9D%B4%EB%B8%8C%20%EC%A0%9C%EB%A1%9C und [TV] https://tvtropes.org/pmwiki/pmwiki.php/VideoGame/SlaveZero (beide gesperrt, nur Suchauszüge)
- Handbuch der PC-Fassung: https://www.mogelpower.de/manuals/Slave_Zero_Manual_Englisch.pdf

## Steuerung

**PC-Standard** (unbestätigt, eine Hauptquelle): W/A/S/D laufen, linke Maustaste Handwaffe, rechte Maustaste Raketen, E Sprung, R Supersprung, C Waffe wechseln, Strg aufheben, Q Brüllen, F Stampfen, Esc Pause. Umbelegbar in `szOptions.ini` unter `[Controls]`.

**Dreamcast** (fünf Belegungen, Standard "Pro Mode 1"): Analogstick drehen und schauen, A/B/X/Y laufen, rechter Trigger Handwaffe und Faustschlag, linker Trigger Raketen, Steuerkreuz oben bzw. links Sprung und unten bzw. rechts Tritt (Quellen widersprechen sich in der Richtung), Richtung plus Trigger für Waffenwechsel und Aufheben/Werfen, Start Pause.

Ansicht: Verfolgerkamera, wahlweise Ich-Perspektive.

Quellen: https://github.com/eugenenuke/glide-ng , Handbuch der Dreamcast-Fassung , [PS]

## HUD

- Leben (bei null tot, mit Warnsymbol und Warnton), Ballistik-Munition, Energiezellen, Raketen.
- Lebensbalken für Bosse und wichtige Gegner sowie für Generatoren.
- Fadenkreuz wird rot auf greifbaren bzw. zerstörbaren Zielen. Lenkraketen zeigen einen roten Aufschaltrahmen.
- Gelbe Pfeile zeigen den Weg.
- Optionen: HUD-Größe, Waffen nur bei Verbesserung oder immer aufnehmen.
- Interne HUD-Texturen: `i_hud_health`, `i_hud_health_warn`, `i_hud_ammo_slugs`, `i_hud_ammo_plasma`, `i_hud_ammo_rockets`, `i_hud_bosshealth`.

Quellen: Handbuch (s. o.), Dateiliste der DC-Fassung , [PS]

## Spielregeln

- Gleichzeitig je eine ballistische Waffe, eine Energiewaffe und ein Raketenwerfer.
- Bessere Waffen ersetzen beim Aufheben die alte.
- Autos und Stahlträger aufheben und werfen, Träger auch als Keule. Kleine Gebäude mit der Faust zerstören, darin liegen Pickups.
- Stampfen ist eine eigene Angriffsart.
- Pickups nur, wenn gebraucht. Kleine Reparatur +20, große füllt auf (+100).
- Munition laut [PS]: Raketenkiste +20, Gurt +90, Energie +70 (unbestätigt). Maxima: 300 / 100 / 50 (belegt, Anzeige des Originals und `[zPlayer]`).
- Schwierigkeit: Easy, Medium, Hard (eigene Werte-Dateien).
- Speichern: Die PC-Fassung speichert jederzeit, auch mitten im Bosskampf (Handbuch, [V2]). Nur auf Abschnittsanfänge legt die Dreamcast-Fassung den Stand (2 VMU-Blöcke).

Quellen: Handbuch, [PS], https://www.cheatbook.de/files/slavezero.htm

## Waffen und Upgrades

Die Spalte "Ab" nennt den frühesten bekannten Fund. Waffen liegen mehrfach: Wer eine auslässt, findet sie später wieder (Stone Dog in M04, PPR-2 in M03, jeweils [V3]).

Start: AVR-9 Avenger und SBR-80 Shrieker.

| Klasse | Waffe (Handbuch) | Verhalten | Ab (laut [PS]) |
|---|---|---|---|
| Ballistik | AVR-9 "Avenger" | leichte Kanone, langsam | Start |
| Ballistik | IR-9000 "Iron Roar" | 100 mm, Salve und Dauerfeuer | M01 |
| Ballistik | CR-80 "Cyclone" | Sättigungsfeuer | M07 |
| Ballistik | SGS-3A "Siege Cannon" (Einblendung im Spiel, [V3]) | schwere Geschosse, langsam | M12 [V3], vermutlich M11 |
| Energie | PPR-2 Plasma Pulse Rifle | kleine Plasmakugeln | M02, versteckt schon M01 [V2] |
| Energie | PS(7) Photon Burst Cannon | 7 Kugeln je Schuss | M04 |
| Energie | XGR-90 Hellspike | Schienenkanone, etwa 2 s Ladezeit | M07 ([V3]) |
| Energie | PS-400 Plasma Stream Ejector (intern `Plasma400`) | Dauerstrahl | M08 C ([V2]), M09 ([V1], [V3]) |
| Energie | Dark-Matter-Gewehr | große violette, halb gelenkte Kugel mit Flächenschaden, 10 Energie | M13 |
| Raketen | SBR-80 "Shrieker" | ungelenkt | Start |
| Raketen | "Stone Dog" | Zielaufschaltung oder frei | M01 |
| Raketen | "Valhalla" | teilt sich in Splittersprengköpfe, zweiter Druck teilt früher | M05 ([V1]), sonst M08 |
| Raketen | "Zulu" (MEMS) | gelenkt, ein starker Sprengkopf; laut [SW] bis zu vier Ziele zugleich | M12 [V3], vermutlich M11 |

Zusätzlich gibt es die Skripte `zTorpedo` und `zFireStreak` (FireStreak gehört laut Handbuch zum Fahrzeug CAV-4).

Quellen: Handbuch, [PS], Dateiliste der DC-Fassung

## Gegner

**Fahrzeuge:** M-99 "Reaper" (Schwebepanzer), CAV-4 "Wolf" (Kampfwagen mit FireStreak-Behälter), AER-23 "Hyena" (Senkrechtstarter), FireFly (Ein-Mann-Gleiter mit MG), STV-43C "Manta" (unbewaffneter Sentinel-Transporter). Intern außerdem Zug, Zeppelin, Kreuzer, Dropship, Zivilverkehr.

**Sentinels:**
- Regulator: Standard, Shrieker-Werfer.
- Arbiter: 75-mm-Waffe und Schild.
- Jammer: leicht und schnell, Plasmagewehr.
- Titan: Hellspike, Lenkraketen, Energieklaue.
- Piranha: erstes Modell der Reihe.
- Black Widow: Jäger, läuft an senkrechten Flächen. Intern auch Variante "Recluse".
- Umber Knight: Verbundschild.
- Raider: fliegt, Raketensalven.

**Weitere:** Blood Knights (Elite der ZODAC-Truppen), Shiva, Spinnen (WolfSpider, GhostSpider), Infanterie, Passanten. Skriptvarianten "Police", "Military", "Industrial", "Sovkhan", "Rebel" deuten auf Fraktionen.

**Spielersicht laut [PS]** (Zuordnung zu den Namen oben unbestätigt): MG-Läufer, Bazooka-Läufer, Schildträger, Laserwerfer (rammt auch), kleiner Flieger, blauer, weißer und roter Riese (Plasma plus Raketensalve, im Hocken), "Skelette" (Nahkampf, zäh), Spinnen, Patrouillen, Parasiten.

Quellen: Handbuch, [PS], Dateiliste der DC-Fassung

## Mehrspieler

- DC: Splitscreen für 2 bis 4. Fraglimit keins/5/10/15/20, Zeitlimit keins/5/10/15/20 Minuten. Start mit Avenger und wenig Munition.
- DC-Karten: 4 Corners, Arena, Box of Fun, Complex, Delta Fab, Grudge Match, The Tower, Tunnels. Die Dateiliste enthält zusätzlich `LABS`, das im Handbuch fehlt.
- PC: LAN bis 4 Spieler erst mit dem offiziellen Update, 12 Karten: 4 Corners, Arena, Box of Fun, Complex, Delta Fab, Grudge Match, House of Chan, Junction, Slayerton, Streets, The Tower, Tunnels.
- Taktikhinweise: Stampfen ist stark, in Tunnels liegt eine Explosivwaffe (eine Quelle).

Quellen: Handbuch, https://www.pcgamingwiki.com/wiki/Slave_Zero , https://www.cheatbook.de/files/slavezero.htm , [VG], Dateiliste

## PC gegen Dreamcast

- Release: PC Nordamerika November 1999, Europa März 2000 laut Wikipedia. Digitale Neuauflage auf GOG und Steam.
- DC ohne Musik im Spiel (unbestätigt), niedrigere Bildrate mit starken Einbrüchen, Abstürze.
- DC mit weniger Polygonen sowie weniger Gegnern, Passanten und Autos (Entwickleraussage nur aus Suchauszug, unbestätigt).
- Mehrspieler: DC Splitscreen, PC LAN. Kartensatz verschieden (siehe oben).
- Wertungsschnitt GameRankings: DC 58 %, PC 72 %.
- "Slave Zero X" (2024) ist ein separates Prequel und gehört nicht dazu.

Quellen: https://classic-games.net/dreamcast/slave-zero/ , https://en.wikipedia.org/wiki/Slave_Zero , Handbuch

## Lücken und wie wir sie schließen

1. Deutsche Missionstexte: aus `GermanStrings.dat` der eigenen Kopie lesen, sobald der `.dat`-Leser steht.
2. Welche Waffe wo liegt, Gegner je Abschnitt: aus den Missionsdaten lesen. Das bestätigt oder widerlegt auch die Funde mit *(1)*.
3. Offen aus den Missionen: was die Lichtsäulen in M15 tun, ob M13 und M15 die Tafeln 12 und 14 zeigen.
4. Zuordnung `zBoss1` bis `zBoss5` zu den Bossen: per Skriptanalyse.
5. Werte (Schaden, Leben, Munition): aus `slavezero.dat`.
