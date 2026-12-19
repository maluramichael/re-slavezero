# re-slavezero

Eigene Engine für Slave Zero (Infogrames, 1999) in C++. Sie liest die Original-Spieldaten und baut das Spiel nach: kein Code aus den Original-Programmen, keine Hooks, keine Original-DLLs. Nur `tools/oracle/` hängt sich in das laufende Original ein, für Vergleichsbilder und getrennt von der Engine. Stand: In der ersten Mission läuft, springt und kämpft der Spieler-Mech und die erste Mission läuft bis Sieg oder Niederlage (Schritte 1 bis 6 und Teile 7a bis 7c von `docs/plan.md`), noch ohne Titan, Kamerafahrten und Ton.

## Regeln

- Basisbranch `master`, nur eigene Dateien per Pfad committen (`git add <pfade>`). Keine Merge-Commits, kein Force-Push.
- Alles Eingecheckte ist für die Veröffentlichung gedacht, auch diese Datei: keine Zugangsdaten, Rechnernamen, internen Adressen oder Benutzerpfade (Playbook Abschnitt 33). Was nicht raus soll, liegt unter `.local/` oder in `CLAUDE.local.md`.
- Keine Personen nennen oder erwähnen (außer `LICENSE`, `NOTICE`, Git-Autor).
- `origin` hat zwei Push-Adressen: zuerst der eigene Server, dann das öffentliche Repo github.com/maluramichael/re-slavezero. Jeder Zweig, der nach `origin` geht, ist öffentlich. Zweige aus der Zeit vor der Veröffentlichung enthalten nachgebauten Code und gehen nie dorthin (`.githooks/pre-push` lehnt sie ab).
- Nie einchecken: Spieldateien, Abbilder, entpackte Archive, Exes, DLLs, Speicherabbilder, nachgebauter Code aus den Original-Programmen.
- `docs/` auf Deutsch mit echten Umlauten, ohne Em-Dashes. README, LICENSE und THIRD_PARTY.md englisch. Belegt und vermutet trennen.
- Python nur über `uv run --no-project python -I`.
- Such-, Build- und Parallelläufe setzen eine harte Speichergrenze: in Python `guard.limit()` aus `tools/guard.py`.
- Prozesse nur über die eigene PID beenden, nie nach Namensmuster.

## Wo was liegt

| | |
|---|---|
| Plan, Meilenstein 1 | `docs/plan.md` |
| Daten, Formate, Original-Programm | `docs/exploration.md` |
| Missionen, Waffen, Gegner | `docs/spielwissen.md` |
| Fremde Projekte und Lizenzen | `docs/quellen.md` |
| Aufbau der Engine | `docs/architecture.md` |
| Vergleichsbilder aus dem Original | `tools/oracle.py <Szenario>`, `docs/oracle.md` |
| Funktionsliste | `progress/features.txt` |
| Fortschritt im README | `tools/progress.py` (`--record` nach einem vollen Testlauf; der Pre-Push-Hook tut das und hält an, wenn sich etwas ändert) |
| Galerie im README | `docs/images/shots.txt`, neu aufnehmen mit `pwsh -File tools/shots.ps1` |
| Menü | `engine/menu/`, Maße in `docs/exploration.md` |
| Container prüfen | `tools/formats.py` |
| Spieldaten holen | `tools/setup.py <CD-Abbild>`, nach `.local/game` des Hauptarbeitsbaums |
| Bauen und testen | `uv run --no-project python -I tools/build.py [--no-test] [Testname]` |
| Format, Lint, ASan, Lecks | `pwsh -File tools/check.ps1 [-Fix] [-Full -All]` |
| Python-Prüfungen | `uv run --no-project python -I tools/test_formats.py`, `.../guard.py` |

Hooks je Klon einschalten, mit dem absoluten Pfad des Hauptarbeitsbaums: `git config core.hooksPath "<Hauptbaum>/.githooks"`. Mit dem relativen Pfad hätte ein Worktree eines alten Zweigs keinen `pre-push` und könnte nachgebauten Code veröffentlichen.

Fenster, Tests und `-shot` laufen unsichtbar und stumm (`SLAVEZERO_BACKGROUND`). Neues an der Renderer-Schnittstelle behält `gfx_d3d9_matches_soft`.

Gemeinsames Handbuch im Nachbarordner `../re-playbook` (`HANDBUCH.md`, `templates/`).
