"""Unpack the game data of your own CD into .local/game of the main work tree (never in git).

uv run --no-project python -I tools/setup.py <disc image>

Needs 7-Zip. Worktrees share the folder of the main work tree.
"""

import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ON_DISC = "SETUP/InstData/GameData/COMMON"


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
    if game.exists():
        raise SystemExit(f"{game} exists already; delete it to unpack again")
    staging = game.parent / "disc"
    subprocess.run([seven_zip(), "x", "-y", "-bso0", "-bsp0", f"-o{staging}", sys.argv[1], f"{ON_DISC}/*"],
                   check=True, timeout=1800)
    (staging / ON_DISC).rename(game)
    shutil.rmtree(staging)
    print(len(list(game.glob("Missions/*.zip"))), "mission archives in", game)


if __name__ == "__main__":
    main()
