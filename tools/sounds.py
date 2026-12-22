"""What is heard in a scenario: the original against the engine (docs/oracle.md, "Sound log").

uv run --no-project python -I tools/sounds.py <scenario>            play it in the engine and compare
uv run --no-project python -I tools/sounds.py <original> <engine>   compare two logs
uv run --no-project python -I tools/sounds.py --check               self-check of the comparison

The original's log comes from tools/oracle.py <scenario>, which has to run first.
"""

import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))  # -I leaves the script folder out
import guard  # noqa: E402
import setup  # noqa: E402

LOCAL = setup.game_dir().parent / "oracle"
AUDIBLE = -6000  # millibels; quieter than that counts as silent
NEAR = 30  # frames: two starts further apart are not the same event


def read(path):
    """The log as events (frame, kind, id, name, values)."""
    for line in path.read_text(encoding="latin-1").splitlines():
        words = line.split()
        if len(words) < 4 or words[1] not in ("play", "set", "stop", "end") or not words[2].startswith("#"):
            raise SystemExit(f"{path}: not a sound log: {line!r}")
        values = dict(word.split("=", 1) for word in words[4:])
        yield int(words[0]), words[1], words[2], words[3], values


def heard(events):
    """Per name (lower case) every time one sound could be heard: from when to when, how loud, on which side."""
    open_, out = {}, {}
    for frame, kind, voice, name, values in events:
        key = (voice, name.lower())
        loud = kind in ("play", "set") and int(values["vol"]) > AUDIBLE
        if key in open_ and (kind == "play" or not loud):
            open_.pop(key)["to"] = frame
        if loud and key not in open_:
            open_[key] = {"from": frame, "to": None, "vol": int(values["vol"]), "pan": int(values["pan"]),
                          "loop": int(values["loop"]), "at": values.get("at", "")}
            out.setdefault(name.lower(), []).append(open_[key])
    for times in out.values():
        times.sort(key=lambda t: t["from"])
    return out


def pair(original, engine):
    """Starts of one sound that belong together, nearest first; what is left over has no partner."""
    pairs, rest = [], list(engine)
    for one in original:
        near = min(rest, key=lambda other: abs(other["from"] - one["from"]), default=None)
        if near is not None and abs(near["from"] - one["from"]) <= NEAR:
            rest.remove(near)
            pairs.append((one, near))
    return pairs, len(original) - len(pairs), len(rest)


def median(values):
    return sorted(values)[len(values) // 2]


def one_side(title, names, sounds):
    lines = [f"{title}: {len(names)} sounds"]
    for name in sorted(names, key=lambda n: sounds[n][0]["from"]):
        times = sounds[name]
        lines.append(f"  {name:34} {len(times):4}x  first at {times[0]['from']:5}  vol {median([t['vol'] for t in times]):6}"
                     f"  loop {times[0]['loop']}")
    return lines


def compare(original, engine):
    lines = one_side("only the original", set(original) - set(engine), original)
    lines += one_side("only the engine", set(engine) - set(original), engine)
    both = sorted(set(original) & set(engine), key=lambda n: original[n][0]["from"])
    lines.append(f"both: {len(both)} sounds (engine minus original, medians of the starts that pair up)")
    lines.append(f"  {'sound':34} {'orig':>5} {'eng':>5} {'paired':>6} {'frames':>6} {'vol':>6} {'pan':>6} {'end':>6}  loop")
    for name in both:
        pairs, _, _ = pair(original[name], engine[name])
        row = f"  {name:34} {len(original[name]):5} {len(engine[name]):5} {len(pairs):6}"
        if pairs:
            ends = [b["to"] - a["to"] for a, b in pairs if a["to"] is not None and b["to"] is not None]
            row += "".join(f" {median([b[k] - a[k] for a, b in pairs]):+6}" for k in ("from", "vol", "pan"))
            row += f" {median(ends):+6}" if ends else f" {'-':>6}"
            loops = {(a["loop"], b["loop"]) for a, b in pairs}
            row += "  " + ("same" if all(a == b for a, b in loops) else
                           " ".join(f"{a}>{b}" for a, b in sorted(loops) if a != b))
        lines.append(row)
    return "\n".join(lines) + "\n"


def check():
    def log(*lines):
        path = LOCAL / "check.log"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("\n".join(lines), encoding="latin-1")
        out = heard(read(path))
        path.unlink()
        return out

    a = log("5 play #1 Boom loop=0 vol=-200 pan=0", "9 end #1 Boom",
            "5 play #2 hum loop=1 vol=-10000 pan=0", "7 set #2 hum loop=1 vol=-900 pan=10", "20 set #2 hum loop=1 vol=-10000 pan=10")
    assert a["boom"] == [{"from": 5, "to": 9, "vol": -200, "pan": 0, "loop": 0, "at": ""}]
    assert (a["hum"][0]["from"], a["hum"][0]["to"]) == (7, 20)
    b = log("6 play #9 boom loop=0 vol=-300 pan=0", "99 play #8 boom loop=0 vol=-300 pan=0")
    pairs, missing, extra = pair(a["boom"], b["boom"])
    assert (len(pairs), missing, extra) == (1, 0, 1)
    assert "only the original: 1 sounds" in compare(a, b)
    print("ok")


def engine_log(name):
    """Plays the scenario in the engine built by tools/build.py."""
    program = setup.ROOT / ".local" / "build" / "bin" / "Release" / "slavezero.exe"
    scenario = setup.ROOT / "tools" / "oracle" / "scenarios" / f"{name}.txt"
    level = next(line.split()[1] for line in scenario.read_text(encoding="utf-8").splitlines() if line.startswith("level "))
    out = LOCAL / "engine" / f"{name}.log"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.unlink(missing_ok=True)
    guard.limit()
    subprocess.run([str(program), "-data", str(setup.game_dir()), "-level", level, "-background",
                    "-scenario", str(scenario), "-soundlog", str(out)],
                   env=dict(os.environ, SLAVEZERO_BACKGROUND="1"), check=True, timeout=300)
    return out


def main():
    arguments = sys.argv[1:]
    if arguments == ["--check"]:
        return check()
    if len(arguments) == 1:
        original = LOCAL / "runs" / f"{arguments[0]}-1" / "sounds.log"
        if not original.is_file():
            raise SystemExit(f"{original} is missing: uv run --no-project python -I tools/oracle.py {arguments[0]}")
        engine = engine_log(arguments[0])
    elif len(arguments) == 2:
        original, engine = map(Path, arguments)
    else:
        raise SystemExit(__doc__)
    text = compare(heard(read(original)), heard(read(engine)))
    print(text, end="")
    out = LOCAL / "engine" / f"{engine.stem}.diff.txt"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(text, encoding="utf-8")
    print(f"written to {out}")


if __name__ == "__main__":
    main()
