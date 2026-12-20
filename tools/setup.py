"""Unpack the game data of your own CD into .local/game of the main work tree (never in git).

uv run --no-project python -I tools/setup.py <disc image>

Needs 7-Zip. Worktrees share the folder of the main work tree. Into a folder unpacked before, only the sound
archives that are still missing are added.
"""

import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ON_DISC = "SETUP/InstData/GameData/COMMON"
# The installer puts these into Data as well: the music and, of the languages, the English speech.
SOUND = ("SETUP/InstData/GameData/MUSIC/data/music.zip", "SETUP/InstData/GameData/ENGLISH/data/vo.zip")


def game_dir():
    """.local/game of the main work tree."""
    common = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--path-format=absolute", "--git-common-dir"],
                            capture_output=True, text=True, check=True).stdout.strip()
    return Path(common).parent / ".local" / "game"


def seven_zip():
    found = shutil.which("7z") or "C:/Program Files/7-Zip/7z.exe"
    if not Path(found).is_file():
        raise SystemExit("7-Zip is missing")
    return found


def main():
    if len(sys.argv) != 2 or not Path(sys.argv[1]).is_file():
        raise SystemExit(__doc__)
    game = game_dir()
    sound = [name for name in SOUND if not (game / "Data" / Path(name).name).exists()]
    if game.exists() and not sound:
        raise SystemExit(f"{game} exists already; delete it to unpack again")
    staging = game.parent / "disc"
    wanted = sound if game.exists() else [f"{ON_DISC}/*", *sound]
    subprocess.run([seven_zip(), "x", "-y", "-bso0", "-bsp0", f"-o{staging}", sys.argv[1], *wanted],
                   check=True, timeout=1800)
    if not game.exists():
        (staging / ON_DISC).rename(game)
    for name in sound:
        (staging / name).rename(game / "Data" / Path(name).name)
    shutil.rmtree(staging)
    print(len(list(game.glob("Missions/*.zip"))), "mission archives in", game)


if __name__ == "__main__":
    main()
