<div align="center">

<img src="docs/images/banner.jpg" alt="Slave Zero, unofficial fan-made engine written in C++. The mech, half wireframe, half finished" width="100%">

# re-slavezero

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-slavezero) [![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-slavezero) [![Join the Discord](https://malura.de/assets/badge/discord.svg)](https://malura.de/go/discord?ref=re-slavezero)
<!-- links:end -->
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)

**An unofficial fan-made engine for Slave Zero (1999), open source and written from scratch in C++.**

Built by fans of the game, with no connection to the original developers or publishers.

You are a 60-foot mech in a city that belongs to the SOVkhan.<br>
Bring your own copy of the game, the engine does the rest.

**[Download](https://github.com/maluramichael/re-slavezero/releases/latest)** · [Manual](docs/manual.md) · [Help test](docs/testing.md) · [Build it](docs/building.md) · [Progress](docs/progress.md) · [Roadmap](https://github.com/maluramichael/re-games) · [All our games](https://games.devnetik.de)

</div>

> [!NOTE]
> **This is an unofficial fan project.** It is not affiliated with or endorsed by the original developers or publishers. All game names and trademarks belong to their owners.
>
> The engine is new C++ code, written from scratch. This repository contains no game files: the engine reads your own copy of the game.

> [!WARNING]
> **Brand new and barely tested.** We are pushing hard to get this playable, so expect bugs, crashes and things that feel wrong.
>
> **How far can you play?** Probably almost all of it, from Comm Tower to the credits. Our autopilot gets through everything but mission 13 and the end of mission 14, partly with extra health and ammo or weaker bosses. No multiplayer.
>
> **Testers and helpers wanted.** Do you remember how Slave Zero felt? Play a level next to the original and tell us what is off: the weight of the mech, speeds, health and damage, enemies, or the texts and speech in your language. You need your copy of the game, no code. [How to help with testing](docs/testing.md), or come and say hi on [Discord](https://malura.de/go/discord?ref=re-slavezero).

## What you get

- **The missions from Comm Tower to the end credits**, with camera scenes and bosses.
- **The original feel**: walking speed, jump height and weapon values are measured against the original or read from your copy.
- **Modern screens**: high resolutions, widescreen, windowed or fullscreen.
- **Modern controls**: mouse and keyboard, every key can be changed, the original bindings still work.
- **Saves**: named slots, quick save and a save at each new section.
- **A launcher** with a control for every setting. No admin rights needed.

## Status

<!-- status:start -->
**99 of 106 known features tested.** As of 30 Dec 2026, details in [docs/progress.md](docs/progress.md).

<p align="center">
<picture>
<source media="(prefers-color-scheme: dark)" srcset="docs/progress-dark.svg">
<img src="docs/progress.svg" alt="99 of 106 known features tested" width="100%">
</picture>
</p>
<!-- status:end -->

Take these numbers with a grain of salt. "Known" is our own list of what the game can do, and we have surely missed things. "Tested" means an automated test passes, not that it feels like the original. Found something that is not on the list? Tell us.

Still missing: multiplayer, missile lock-on, and picking things up to throw them. Enemies behave more simply than in the original.

## Your ideas wanted

This is our own engine, so we can build whatever we want. Tell us what you would love to see, on [Discord](https://malura.de/go/discord?ref=re-slavezero) or as an [issue](https://github.com/maluramichael/re-slavezero/issues/new/choose). No idea is too weird.

The goal: as close to the original as we can get, with cool extras you can switch on if you like, and everything open to extend. What we are aiming for:

- **Mods**: change and extend the game without touching the engine.
- **Modern systems**: today's screens, controls and hardware.
- **Quality of life**: the small things you always missed back then.
- **Runs everywhere**: from Windows XP up to current Windows, plus Linux and macOS.

## Screenshots

<!-- gallery:start -->
<table>
<tr>
<td width="50%"><img src="docs/images/combat.jpg" alt="The mech under fire in Comm Tower"><br>The mech under fire in Comm Tower</td>
<td width="50%"><img src="docs/images/miniboss.jpg" alt="The mini boss of the first mission"><br>The mini boss of the first mission</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/generator.jpg" alt="A generator to destroy, with its health bar"><br>A generator to destroy, with its health bar</td>
<td width="50%"><img src="docs/images/scene.jpg" alt="A camera scene of the opening"><br>A camera scene of the opening</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/menu.jpg" alt="Main menu in front of its 3D scene"><br>Main menu in front of its 3D scene</td>
<td width="50%"><img src="docs/images/m08.jpg" alt="Embryos, the eighth mission"><br>Embryos, the eighth mission</td>
</tr>
</table>
<!-- gallery:end -->

The pictures are from the engine itself and show data of the original game.

## Get started

1. Download `re-slavezero-setup.exe` or the portable zip from the [latest release](https://github.com/maluramichael/re-slavezero/releases/latest).
2. Point it to your game: the CD, its image, or an installed copy.
3. Start the launcher and press Play.

It is made for Windows XP and later. It is developed against the CD version; other releases are not tested. An XP machine has not been tried yet. Windows SmartScreen may warn about the unsigned file: "More info", then "Run anyway". Everything else is in the [manual](docs/manual.md).

## Documentation

Every document is listed in the [docs index](docs/README.md).

| Document | What is in it |
|---|---|
| [Manual](docs/manual.md) | setup, launcher, keys, options, saves |
| [Building](docs/building.md) | tools, command line, tests, folders |
| [Architecture](docs/architecture.md) | how the engine is built |
| [Installer](docs/installer.md), [macOS](docs/macos.md), [Linux](docs/linux.md) | setup and release, native builds for Mac and Linux |
| [Exploration](docs/exploration.md), [Missions](docs/spielwissen.md), [Plan](docs/plan.md) | file formats, weapons, enemies (German) |
| [Sources](docs/quellen.md) | other projects and their licenses (German) |

## Contributors

Playing a level and writing down what is off counts as much as code. Everyone who helps gets a place here.

AI tools are welcome, for code, texts and research. The same rules hold as without them: you have run it, you can explain it, and the code is written for this engine, not pasted from a decompiler.

<!-- contributors: one <td> per person, GitHub login and what they did (code, testing, translation, research). Ask first. -->
<table>
<tr>
<td align="center"><a href="https://github.com/maluramichael"><img src="https://github.com/maluramichael.png?size=96" width="72" height="72" alt="maluramichael"><br><sub><b>maluramichael</b></sub></a><br><sub>code</sub></td>
<td align="center"><a href="docs/testing.md"><b>You?</b></a><br><sub>testing, code,<br>translation</sub></td>
</tr>
</table>

## More games

Slave Zero is one of the classics we write fan engines for. You can find all of them on [games.devnetik.de](https://games.devnetik.de). The [roadmap](https://github.com/maluramichael/re-games) shows what works in which game and what is planned.

## Legal

This repository contains no code from the original programs and no game files; the banner and the screenshots show artwork of the original game. Slave Zero and its trademarks belong to their respective rights holders. This project is not affiliated with or endorsed by them.

Licensed under Apache-2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Built on [anvil](https://github.com/maluramichael/anvil) and zlib, see [THIRD_PARTY.md](THIRD_PARTY.md).
