# re-slavezero

Eigene Engine für Slave Zero (Infogrames, 1999) in C++. Sie liest die Original-Spieldaten und baut das Spiel nach: kein Code aus den Original-Programmen, keine Hooks, keine Original-DLLs. Nur `tools/oracle/` hängt sich in das laufende Original ein, für Vergleichsbilder und das Tonprotokoll und getrennt von der Engine. Stand: Die ersten acht Missionen laufen vom Start bis Sieg oder Niederlage, mit Speichern und Laden (Schritte 1 bis 7 von `docs/plan.md`) und mit Ton (Schritt 8 ohne Vorspann), mit den Kameraszenen.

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

## Original: das Ghidra-Repo

Die Analyse des Originals liegt in einem eigenen, privaten Repo `re-slavezero-ghidra`, als Nachbarordner dieses Repos geklont (Adresse in `CLAUDE.local.md` oder in der Wissensbasis).

- Vor jeder Annahme, wie das Original etwas macht, dort nachsehen: `uv run tools/locate.py <Name>` nennt Programm und Adresse, `uv run tools/ghidra.py find --program <Programm> <0xAdresse>` zeigt Code und Aufrufer.
- Neues sofort zurückschreiben (`tools/ghidra.py name` / `comment`, Strukturen in `types/`, Vermutungen mit `assumption:`), dann mit Adresse in `docs/` hier zusammenfassen.
- Nie in dieses Repo: Ghidra-Projekte oder -Archive (`*.gpr`, `*.rep`, `*.gar`), dekompilierter Code, Originaldateien.

## Wo was liegt

| | |
|---|---|
| Plan, Meilenstein 1 | `docs/plan.md` |
| Daten, Formate, Original-Programm | `docs/exploration.md` |
| Missionen, Waffen, Gegner | `docs/spielwissen.md` |
| Fremde Projekte und Lizenzen | `docs/quellen.md` |
| Aufbau der Engine | `docs/architecture.md` |
| Vergleichsbilder aus dem Original | `tools/oracle.py <Szenario>`, `docs/oracle.md` |
| Ton gegen das Original | erst `tools/oracle.py sound_m01_a`, dann `tools/sounds.py sound_m01_a` |
| Welcher Ton wann, je Level mit Absender | `tools/sound_triggers.py [--silent] [Level]`, `docs/exploration.md` "Ton" |
| Funktionsliste | `progress/features.txt` |
| Fortschritt im README | `tools/progress.py` (`--record` nach einem vollen Testlauf; der Pre-Push-Hook tut das und hält an, wenn sich etwas ändert) |
| Galerie im README | `docs/images/shots.txt`, neu aufnehmen mit `uv run --no-project --with pillow python -I tools/shots.py` (läuft auch auf dem Mac) |
| Menü | `engine/menu/`, Maße in `docs/exploration.md` |
| Sprachen der CD | `engine/assets/language.*`, `docs/exploration.md` "Sprachen"; ein neuer Text, den nur die Engine hat, bekommt dort im selben Commit die vier Übersetzungen |
| Setup, Zip, Release | `setup/`, `docs/installer.md`; Release: Version in `CMakeLists.txt`, dann `pwsh -File tools/release.ps1` |
| XP-Prüfung des Setups | `uv run --no-project python -I tools/xp_check.py <setup.exe>` |
| Launcher | `launcher/` auf `anvil::launcher` (Logik und Fenster nur in anvil, Anleitung dort in `docs/launcher*.md`); neuer Schalter oder neue Einstellung bekommt im selben Commit ein Control in `launcher/slavezero.cpp` |
| Container prüfen | `tools/formats.py` |
| Spieldaten holen | `tools/setup.py <CD-Abbild>`, nach `.local/game` des Hauptarbeitsbaums |
| Bauen und testen | `uv run --no-project python -I tools/build.py [--no-test] [Testname]` |
| Auf dem Mac bauen und testen | `tools/build-mac.sh [-a] [-t [Testname]]`, `docs/macos.md` (Lücken, Vergleich mit Windows) |
| Format, Lint, ASan, Lecks | `pwsh -File tools/check.ps1 [-Fix] [-Full -All]` |
| Python-Prüfungen | `uv run --no-project python -I tools/test_formats.py`, `.../test_sound_triggers.py`, `.../guard.py` |

Hooks je Klon einschalten, mit dem absoluten Pfad des Hauptarbeitsbaums: `git config core.hooksPath "<Hauptbaum>/.githooks"`. Mit dem relativen Pfad hätte ein Worktree eines alten Zweigs keinen `pre-push` und könnte nachgebauten Code veröffentlichen.

Fenster, Tests und `-shot` laufen unsichtbar und stumm (`SLAVEZERO_BACKGROUND`). Neues an der Renderer-Schnittstelle behält `gfx_d3d9_matches_soft`.

Gemeinsames Handbuch im Nachbarordner `../re-playbook` (`HANDBUCH.md`, `templates/`).
