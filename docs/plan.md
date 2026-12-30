# Plan

## Weg

Eigene Engine, die die Original-Daten liest. Kein Code aus den Original-Programmen, keine Hooks. `SlaveZero.exe` und die Skript-DLLs werden nur gelesen: je Verhalten die Stelle suchen, verstehen, neu schreiben.

## Entscheidungen

| Thema | Entscheidung | Warum |
|---|---|---|
| Sprache, Ziel | C++17, CMake; Windows mit `v141_xp` (Win32), macOS und Linux bauen nativ | Playbook Abschnitt 1: alle Spiele laufen ab XP |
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

Ton und Vorspann stehen im Spiel vorn, werden aber spät gebaut: Sie halten sonst niemanden auf. Beides ist gebaut (`exploration.md`, "Ton" und "Vorspann").

## Nach Meilenstein 1

1. Erledigt: Missionen `m02` bis `m15` (es gibt keine `m10`, `spielwissen.md`), je Mission neue Gegner, Waffen und Skripte. Mission 13 und das Ende von Mission 14 (`m14_c`) hat der Autopilot noch nicht durchgespielt.
2. Offen: Mehrspieler (12 Karten `multi_*`).
3. Erledigt: moderne Steuerung, freie Auflösung, Launcher, Setup, CI, Release.

## Karten

Die Tabellen sind die Geschichte von Meilenstein 1.

Epic #5301, die Karten sind nacheinander gesperrt:

| Schritt | Karte |
|---|---|
| 1 bis 3 | #5302, #5303, #5304 |
| 4, 5, 6 | #5334, #5335, #5336 |
| 7 | #5385, wartet auf #5336 |
| 8 | #5386, wartet auf #5385 |
| 9 | #5337, wartet nur auf Schritt 4, damit er die anderen nicht aufhält |

Schritt 7 ist in Teile zerlegt, jeder wartet auf den vorigen:

| Teil | Karte | Inhalt | Prüfkriterium |
|---|---|---|---|
| 7a | #5394 | `zTrigger`, `zCounter`, `zTimer`, `zPath`, Gegner brechen durch Auslöser auf | Test: ein Auslöser in `m01_a` weckt seine Gegner |
| 7b | #5395 | `zDoor`, `zBuilding`, `zHyena`, `zAnimPlayer` | Tests je Objekt, Autopilot besiegt auch die Hyenas |
| 7c | #5396 | Generatoren, `zLevel`, Meldungen, Sieg, Niederlage, Wechsel nach `m01_b` | Autopilot kommt von `m01_a` nach `m01_b` |
| 7d | #5397 | Titan (`zTitan`), `zWalker` | Autopilot besiegt den Titan |
| Rest | #5385 | Speichern und Laden, Autopilot spielt die ganze Mission | `battle_autopilot_plays_the_first_mission` |

Zum Durchspielen nicht nötig und nicht Teil von Schritt 7: die Kamerafahrten in der Mission (`zFMA`, inzwischen gebaut) sowie Menü im Spiel und Liste der Speicherplätze (#5455).

Schritt 8 legt danach die Zerlegung für `m02` bis `m15` an.

Zu Schritt 9 (#5337): Das Repo ist öffentlich unter github.com/maluramichael/re-slavezero. Die zwei Commits der Machbarkeitsprobe (aus Skript-DLLs nachgebauter Code und seine Entfernung) sind vor der Veröffentlichung aus `master` genommen worden. Der alte Stand liegt nur auf dem eigenen Server, `.githooks/pre-push` lehnt ihn ab.
