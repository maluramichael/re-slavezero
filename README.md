# re-slavezero

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-slavezero) [![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-slavezero)
<!-- links:end -->

An own engine for Slave Zero (Infogrames, 1999), to be written in C++ for Windows XP and later. It will read the data files of your own copy of the game. It contains no code from the original programs and no game data.

## Status

Early exploration. There is nothing to play yet: no window, no menu, no engine. What exists:

- a check of the game's data containers (models, level regions, textures)
- notes on the file formats, the missions and a plan up to the end of the first mission

## Tools

The tools are Python scripts run with [uv](https://docs.astral.sh/uv/). `tools/formats.py` needs the game folder of your own copy.

```
uv run --no-project python -I tools/test_formats.py
uv run --no-project python -I tools/formats.py "<game folder>"
```

## Documentation

The notes are in German.

- [docs/exploration.md](docs/exploration.md): game data, file formats, the original program
- [docs/plan.md](docs/plan.md): the way to a playable first mission
- [docs/spielwissen.md](docs/spielwissen.md): missions, weapons and enemies
- [docs/quellen.md](docs/quellen.md): existing projects and their licenses

## Legal

Slave Zero and its trademarks belong to their respective rights holders. This project is not affiliated with or endorsed by them. Licensed under Apache-2.0, see `LICENSE` and `NOTICE`.
