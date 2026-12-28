"""Pictures and the sound log of the original game, invisible and silent, the same in every run (docs/oracle.md).

uv run --no-project python -I tools/oracle.py <scenario> [<scenario> ...]     run twice each and compare
  --once          run each scenario only once, no comparison

A scenario is a name in tools/oracle/scenarios/ or a path. Pictures and logs land in .local/oracle/runs/<name>-<n>/
of the main work tree. Needs the game data (tools/setup.py), Visual Studio 2022 and dgVoodoo 2 (docs/oracle.md).
"""

import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))  # -I leaves the script folder out
import guard  # noqa: E402
import setup  # noqa: E402

SOURCE = setup.ROOT / "tools" / "oracle"
LOCAL = setup.game_dir().parent
WORK = LOCAL / "oracle"
RUN_GAME = WORK / "game"
BUILD = setup.ROOT / ".local" / "build-oracle"
DGVOODOO = LOCAL / "tools" / "dgvoodoo"
WRAPPER = ("DDraw.dll", "D3DImm.dll")

# 640x480 window, software rendering on the CPU, nothing of its own on the picture.
DGVOODOO_CONF = """Version = 0x279
[General]
OutputAPI = d3d11warp
FullScreenMode = false
CaptureMouse = false
[DirectX]
AppControlledScreenMode = false
dgVoodooWatermark = false
ForceVerticalSync = false
"""


def build():
    """oracle.dll and runner.exe, x86. The compiler runs inside the memory limit of tools/guard.py."""
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    # -products *: without it the Build Tools are not found.
    vs = subprocess.run([str(vswhere), "-latest", "-products", "*", "-version", "[17.0,18.0)", "-property",
                         "installationPath"], capture_output=True, text=True, check=True).stdout.strip()
    BUILD.mkdir(parents=True, exist_ok=True)
    flags = "cl /nologo /W3 /O2 /MT /EHsc /utf-8 /std:c++17"
    script = BUILD / "build.cmd"
    script.write_text(
        "@echo off\n"
        f'call "{vs}\\VC\\Auxiliary\\Build\\vcvars32.bat" >NUL || exit /b 1\n'
        f'{flags} /LD "{SOURCE / "dll.cpp"}" "{SOURCE / "sound.cpp"}" /Fe:oracle.dll '
        '/link user32.lib gdi32.lib winmm.lib dxguid.lib || exit /b 1\n'
        f'{flags} "{SOURCE / "runner.cpp"}" /Fe:runner.exe /link user32.lib ole32.lib || exit /b 1\n',
        encoding="mbcs")
    subprocess.run([sys.executable, "-I", guard.__file__, "cmd", "/c", str(script)], cwd=BUILD, check=True)


def prepare_game(level, options):
    """A copy of the game of its own: the run writes its options, the data folder of the player stays untouched."""
    game = setup.game_dir()
    if not (game / "SlaveZero.exe").is_file():
        raise SystemExit(f"no game data in {game}: uv run --no-project python -I tools/setup.py <disc image>")
    for name in WRAPPER:
        if not (DGVOODOO / name).is_file():
            raise SystemExit(f"{DGVOODOO / name} is missing, see docs/oracle.md")
    # Only what is missing: the game data may have grown since the copy was made (music, speech).
    shutil.copytree(game, RUN_GAME, dirs_exist_ok=True,
                    copy_function=lambda source, to: os.path.exists(to) or shutil.copy2(source, to))
    for name in WRAPPER:
        shutil.copy2(DGVOODOO / name, RUN_GAME / name)
    shutil.copy2(BUILD / "oracle.dll", RUN_GAME / "oracle.dll")
    (RUN_GAME / "dgVoodoo.conf").write_text(DGVOODOO_CONF, encoding="ascii")
    shutil.rmtree(RUN_GAME / "savegame", ignore_errors=True)  # every run starts with the same state

    settings = {
        "Renderer DLL": "d3d.dll",  # relative paths: the game keeps them in short fixed buffers
        "Level Zip Name": level,
        "Gallery Zip Name": "Data\\Gallery.zip",
        "Texture Zip Name": "Data\\textures.zip",
        "Audio Zip Name": "Data\\audio.zip",
        "Music Zip Name": "Data\\music.zip",
        "Dat Zip Name": "Data\\dat.zip",
        "Show Options": 0,
        "Force Feedback Enabled": 0,
        "Mouse Capture": 0,
        "Windowed Mode": 1,
        "Wait For VSync": 0,
        "Use 3Deep": 0,
        "Audio On": 0,
        "Use EAX": 0,
        "Use Hardware": 0,
        "Music On": 0,
        "Ambient On": 0,
        "Fly Mode": 0,  # the camera: 0 follows, 3 looks out of the mech's head
    }
    settings.update(options)
    lines, seen = [], set()
    for line in (game / "szOptions.ini").read_text(encoding="latin-1").splitlines():
        key = line.split("=", 1)[0]
        if key in settings:
            line = f"{key}={settings[key]}"
            seen.add(key)
        lines.append(line)
    missing = set(settings) - seen
    if missing:
        raise SystemExit(f"szOptions.ini lacks {sorted(missing)}")
    (RUN_GAME / "szOptions.ini").write_text("\n".join(lines) + "\n", encoding="latin-1")


def pictures_of(scenario):
    return [line.split()[2] for line in scenario.read_text(encoding="utf-8").splitlines()
            if line[:1].isdigit() and line.split()[1] == "shot"]


def check_picture(path):
    """A picture that is missing or one single colour is not used as a reference."""
    data = path.read_bytes()
    width, height = struct.unpack_from("<ii", data, 18)
    pixels = data[struct.unpack_from("<I", data, 10)[0]:]
    colours = {pixels[i:i + 3] for i in range(0, len(pixels), 4 * 97)}
    if width < 640 or -height < 480 or len(colours) < 8:
        raise SystemExit(f"{path}: {width}x{-height}, {len(colours)} colours: not a picture of the game")


def run(scenario, number):
    lines = scenario.read_text(encoding="utf-8").splitlines()
    level = next((line.split()[1] for line in lines if line.startswith("level ")), "")
    prepare_game(level, dict(line.split(None, 1)[1].split("=", 1) for line in lines if line.startswith("option ")))
    out = WORK / "runs" / f"{scenario.stem}-{number}"
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    environment = dict(os.environ, ORACLE_OUT=str(out), ORACLE_SCENARIO=str(scenario))
    code = subprocess.run([str(BUILD / "runner.exe"), str(RUN_GAME), str(RUN_GAME / "oracle.dll"), "180"],
                          env=environment).returncode
    if code != 0:
        log = out / "game.log"
        print(log.read_text(errors="replace")[-2000:] if log.is_file() else "no game.log")
        raise SystemExit(f"{scenario.stem}: runner ended with {code}")
    for name in pictures_of(scenario):
        check_picture(out / f"{name}.bmp")
    return out


def different_pixels(first, second):
    a, b = first.read_bytes(), second.read_bytes()
    if len(a) != len(b):
        return -1
    return 0 if a == b else sum(a[i:i + 3] != b[i:i + 3] for i in range(54, len(a), 4))


def main():
    arguments = sys.argv[1:]
    once = "--once" in arguments
    scenarios = []
    for argument in (a for a in arguments if a != "--once"):
        path = Path(argument)
        scenarios.append(path.resolve() if path.is_file() else SOURCE / "scenarios" / f"{argument}.txt")
    if not scenarios or not all(s.is_file() for s in scenarios):
        raise SystemExit(__doc__)
    build()
    failed = False
    for scenario in scenarios:
        first = run(scenario, 1)
        if once:
            print(f"{scenario.stem}: pictures in {first}")
            continue
        second = run(scenario, 2)
        for name in pictures_of(scenario):
            count = different_pixels(first / f"{name}.bmp", second / f"{name}.bmp")
            print(f"{scenario.stem}/{name}: {'equal' if count == 0 else f'{count} pixels differ'}")
            failed |= count != 0
        if (first / "sounds.log").is_file():
            same = (first / "sounds.log").read_bytes() == (second / "sounds.log").read_bytes()
            print(f"{scenario.stem}/sounds.log: {'equal' if same else 'differs'}")
            failed |= not same
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
