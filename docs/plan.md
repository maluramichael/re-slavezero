# Plan

## Weg

Eigene Engine, die die Original-Daten liest. Kein Code aus den Original-Programmen, keine Hooks. `SlaveZero.exe` und die Skript-DLLs werden nur gelesen: je Verhalten die Stelle suchen, verstehen, neu schreiben.

## Entscheidungen

| Thema | Entscheidung | Warum |
|---|---|---|
| Sprache, Ziel | C++17, CMake, Win32, `v141_xp` | Playbook Abschnitt 1: alle Spiele laufen ab XP |
| Gemeinsamer Code | anvil, fester Tag | Abschnitt 27 |
| Renderer | Schnittstelle mit Direct3D 9 und Software-Rückfall | Abschnitt 3, das Spiel ist echtes 3D |
| Daten | ZIP direkt lesen, keine Umwandlung; CD zuerst, GOG danach prüfen | Archive sind gewöhnliche ZIPs |
| Spielwerte | aus den `.dat` der Installation, nichts davon im Repo | Spieldaten bleiben beim Spieler |
| Skripte | je Skript-DLL ein Modul in `engine/game/` mit demselben Namen | so bleibt der Vergleich mit dem Original einfach |
| Orakel | Original nativ auf verstecktem Desktop | Abschnitt 24 |
| Reihenfolge | Slice in Spielreihenfolge | Abschnitt 23 |

## Meilenstein 1: vom Start bis zum Ende der ersten Mission

Fertig heißt: Start ohne Argumente, Hauptmenü, neues Spiel, erste Mission ("Comm Tower", Abschnitte `m01_a` und `m01_b`) mit Bewegung, Kampf, Sieg oder Niederlage. Ein Autopilot spielt das mit echten Eingaben durch, die Bilder halten den Vergleich mit dem Original.

| Schritt | Inhalt | Prüfkriterium |
|---|---|---|
| 1 Gerüst | `engine/`, `app/`, `tests/`, ZIP- und Chunk-Leser in C++, Fenster mit beiden Renderern, Hintergrundmodus, Hooks, Icon, `progress/features.txt` | Test liest alle 51 Missionsarchive; `-shot` liefert mit beiden Renderern das gleiche Bild |
| 2 Orakel | Original unsichtbar und stumm starten, Bilder aus dem Spiel, Szenario als Textdatei | zwei Läufe mit gleichem Szenario liefern gleiche Standbilder |
| 3 Hauptmenü | Menü, Schriften, Texte aus den Spieldaten, neues Spiel, Beenden | Menübild gegen Orakel |
| 4 Karte sehen | `.reg` und `.con` lesen, Texturen, Modelle, freie Kamera | `m01_a` an festen Kamerapunkten gegen Orakel |
| 5 Spielfigur | Laufen, Springen, Kollision, Kamera, Animationen | Test läuft feste Wege kopflos; Tempo und Sprunghöhe wie im Original |
| 6 Kampf | Waffen und Nahkampf der ersten Mission, Gegner, Schaden, Beute, HUD | Autopilot besiegt die Gegner aus `m01_a` mit echten Eingaben |
| 7 Missionsablauf | Auslöser, Wege, Zähler, Meldungen, Wechsel `m01_a` nach `m01_b`, Sieg, Niederlage, Speichern | Autopilot spielt die Mission ohne Eingriffe durch |
| 8 Ton und Vorspann | `.wv2`, Musik, Sprache, Vorspann `m00_intro`; "Filme überspringen", Standard an | dekodierter Ton gegen Aufnahme des Originals |
| 9 Veröffentlichen | README mit Bildern, erster Push nach GitHub, `.recomp.json` | Freigabe, History geprüft |

Ton und Vorspann stehen im Spiel vorn, werden aber spät gebaut: Sie halten sonst niemanden auf.

## Nach Meilenstein 1

1. Missionen `m02` bis `m15` (es gibt keine `m10`, `spielwissen.md`), je Mission neue Gegner, Waffen und Skripte, Autopilot bis dorthin.
2. Mehrspieler (12 Karten `multi_*`).
3. Moderne Steuerung, freie Auflösung, Launcher, Setup, CI, Release.

## Karten

Epic #5301. Angelegt und nacheinander gesperrt: #5302 (Schritt 1), #5303 (Schritt 2), #5304 (Schritt 3).

**Noch ohne Karte: Schritte 4 bis 9.** Das Board lässt je Sitzung nur wenige neue Karten in Folge zu. Deshalb:

| Wer | legt vor dem eigenen Abschluss an |
|---|---|
| Sitzung von #5304 (Schritt 3) | Schritte 4, 5, 6 und 9 |
| Sitzung der Karte zu Schritt 6 | Schritte 7 und 8 |

Alle als Kinder von #5301. Schritte 4 bis 8 jeweils durch den vorigen gesperrt, Schritt 9 nur durch Schritt 4, damit er die anderen nicht aufhält. Je Karte: Warum, Was gebaut wird, Prüfkriterien, Grenzen aus der Tabelle oben, dazu:

- Schritt 4: Innenaufbau von `.reg` und `.con` dokumentieren. Alle `.reg` aller Missionen laden ohne Fehler.
- Schritt 5: Verhalten aus `wCamera.dll` und `zPlayer.dll`, Originalbelegung (`szOptions.ini`, `[Controls]`) und moderne Steuerung (Playbook 9).
- Schritt 6: Werte aus `SlaveZero.dat` (`[zPlayer]`, `[zBullet]` ...), HUD aus `wHud.dll`.
- Schritt 7: `zTrigger`, `zPath`, `zCounter`, `zMessage`, `zLevel`, `zDoor`, Speichern und Laden. Zu groß für eine Sitzung: in Kinder zerlegen.
- Schritt 8: Kompression von `.wv2` zuerst klären. Danach die Zerlegung für `m02` bis `m15` anlegen.
- Schritt 9: README mit Bildern, `.recomp.json`, ganze History prüfen (Playbook 15 und 33). **Vor dem ersten Push nach GitHub Freigabe einholen.** Dabei klären: Die History enthält `c77afb4` (Machbarkeitsprobe mit aus drei Skript-DLLs nachgebautem Code, liegt auch auf `karte/3953`) und `18edbab` (nimmt ihn aus dem Stand). Empfehlung: beide vorher entfernen (`git rebase --onto dfe6f66 18edbab`), das braucht die Zustimmung zum Force-Push. Danach zwei Push-Adressen, Repo öffentlich, Projektseite und Discord-Kanal (Playbook 23, 38), auch die erst nach Freigabe.
