[Exploration](../exploration.md)

## Düsen des Mechs

Stand 22.12.2026, umgesetzt in `engine/game/zplayer`, `engine/scene` und `app/main.cpp`.

### Belegt (aus `zPlayer.dll`, `Gallery.zip` und einem Video des Originals)

- Die weißen Flammen sind ein eigenes Modell `a_slave0_jets` am Teil `a_slave0_live_point_jets_master` (Rücken). Es spielt die Animation des Mechs gleichen Namens, die Länge und Dicke der Flammen stehen in seinen Skalierungsschlüsseln.
- Beim Start zur Seite: `slave0_strafe_left_launch` oder `_right_launch`, an dessen Ende `_apex` in Schleife. Taste losgelassen, ohne vor oder zurück: `slave0_flaredown`. Beim Hochziehen an einer Kante: `slave0_hoist`. Sonst `slave0_hide`, auch beim Sprung: ein Sprung zündet die Düsen nicht.
- Wer beim Gleiten zur Seite über eine Kante rutscht, behält die Flammen bis zur Landung.
- Im Video sind die Flammen genau bei diesem Gleiten zu sehen, beim Vorwärtslaufen nicht.
- Staub unter den Füßen gibt es nicht: die Vorlagen `e_slave_jump_dust` und `e_slave_step_dust` nennt weder ein Skript noch das Programm, sie liegen nur in der Region `R_RM10`.

### Vermutet oder vereinfacht

- Das Original blendet in 15 bis 70 Ticks von der alten in die neue Animation der Düsen, die Engine schaltet hart um.
- `a_slave0_jets_light` legt das Original beim Start zur Seite an. Es hat keine Flächen und wird nicht nachgebaut.
