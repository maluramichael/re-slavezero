"""Runs the test cases a change can reach, each in a process of its own, several at a time (Windows).

uv run --no-project python -I tools/test.py                    cases the change since origin/master can reach
uv run --no-project python -I tools/test.py <name>...          cases with one of these in their name
uv run --no-project python -I tools/test.py --all              every case, before a release
uv run --no-project python -I tools/test.py --record [m05...]  the autopilot plays missions and records tests/replays
    --list          only name the cases
    --base <ref>    compare with this instead of origin/master

The autopilot missions (battle_autopilot_plays_*) take up to an hour each and run only with --all, --record or by
name. The whole run is held to half of the logical cores at below normal priority, under tools/guard.py, with at most
three missions at once. Build first: tools/build.py.
"""

import ctypes
import json
import os
import queue
import re
import shutil
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor, as_completed, wait
from ctypes import wintypes
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))  # -I leaves the script folder out
import guard  # noqa: E402
import setup  # noqa: E402

ROOT = setup.ROOT
BIN = ROOT / ".local" / "build" / "bin" / "Release"
RUN = ROOT / ".local" / "test-run"
SECONDS = RUN / "seconds.json"  # how long each case took when it last ran, for the order of the next run
MISSION = "battle_autopilot_plays_"
ORDINALS = ["first", "second", "third", "fourth", "fifth", "sixth", "seventh", "eighth", "ninth", "tenth",
            "eleventh", "twelfth", "thirteenth", "fourteenth", "fifteenth"]
MISSIONS_AT_ONCE = 3
ONE_AT_A_TIME = {"app", "launcher", "setup"}  # they start programs with windows

# A changed path and the test files (tests/test_<name>.cpp) it can reach. The first match counts, anything that is not
# listed reaches all of them. `\1` is what the pattern caught.
EVERYTHING = None
REACHES = [
    (r"^(docs|progress|\.github|\.githooks|tools)/|\.md$|^\.", []),
    (r"^tests/replays/(\w+)\.replay$", [r"replay_\1"]),
    (r"^tests/test_(\w+)\.cpp$", [r"\1"]),
    (r"^tests/(mission|replay)\.h$", ["battle", "replay"]),
    (r"^engine/game/autopilot(_aim|_roofs)?\.", ["app", "battle_autopilot_wins"]),  # replays do not plan
    (r"^engine/game/settings\.", ["battle", "player", "replay", "launcher", "menu"]),  # the launcher tests read it
    (r"^engine/game/", ["battle", "player", "replay"]),
    (r"^engine/scene/", ["app", "battle", "gfx", "level", "replay"]),
    (r"^engine/audio/", ["audio", "voice"]),
    (r"^engine/menu/", ["app", "menu"]),
    (r"^engine/gfx/", ["app", "gfx"]),
    (r"^engine/platform/", ["app", "audio", "gfx", "launcher", "setup"]),
    (r"^app/main\.cpp$", ["app", "launcher"]),  # the launcher tests read it
    (r"^app/", ["app"]),
    (r"^launcher/", ["launcher"]),
    (r"^setup/", ["setup"]),
]


def all_cases():
    """Name and test file of every case, as the sources register them."""
    cases = {}
    for source in sorted((ROOT / "tests").glob("test_*.cpp")):
        text = source.read_text(encoding="utf-8")
        group = source.stem.removeprefix("test_")
        for name in re.findall(r"^RE_TEST\w*\((\w+)", text, re.M):
            cases[name] = group
        for level in re.findall(r"^REPLAY\((\w+)\)", text, re.M):
            cases[f"replay_{level}"] = group
    cases.pop("replay_", None)  # the macro's own definition
    return cases


def in_group(group, targets):
    """Whether test_<group>.cpp is one of the targets: app_showcase also belongs to app."""
    return group in targets or group.split("_")[0] in targets


def changed_paths(base):
    def lines(*arguments):
        return subprocess.run(["git", "-C", str(ROOT), *arguments], capture_output=True, text=True,
                              check=True).stdout.splitlines()
    return lines("diff", "--name-only", "--merge-base", base) + lines("ls-files", "--others", "--exclude-standard")


def reached(paths, cases):
    wanted = set()
    for path in paths:
        for pattern, targets in REACHES:
            found = re.search(pattern, path)
            if found:
                wanted.update(found.expand(target) for target in targets)
                break
        else:
            return set(cases)
    # A target is a whole test file or the start of a case name.
    return {name for name, group in cases.items()
            if in_group(group, wanted) or any("_" in target and name.startswith(target) for target in wanted)}


def selected(names, everything, record, base, cases):
    if everything:
        return list(cases)
    if record:
        words = []
        for name in names:
            number = re.fullmatch(r"m(\d\d)(_\w)?", name)
            words.append(f"{MISSION}the_{ORDINALS[int(number[1]) - 1]}_" if number else name)
        return [c for c in cases if c.startswith(MISSION) and (not words or any(w in c for w in words))]
    if names:
        chosen = [c for c in cases if any(name in c for name in names)]
    else:
        chosen = sorted(reached(changed_paths(base), cases))
    if not any(MISSION.rstrip("_") in name or "autopilot_plays" in name for name in names):
        heavy = [c for c in chosen if c.startswith(MISSION)]
        if heavy:
            print(f"{len(heavy)} autopilot missions left out, --record or --all runs them")
        chosen = [c for c in chosen if c not in heavy]
    return chosen


class Accounting(ctypes.Structure):
    _fields_ = [("user", ctypes.c_int64), ("kernel", ctypes.c_int64), ("period_user", ctypes.c_int64),
                ("period_kernel", ctypes.c_int64), ("faults", wintypes.DWORD), ("processes", wintypes.DWORD),
                ("active", wintypes.DWORD), ("terminated", wintypes.DWORD)]


def hold_to(cores):
    """This process and everything it starts run on `cores` of the logical cores, the upper ones."""
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.GetCurrentProcess.restype = wintypes.HANDLE
    kernel.SetProcessAffinityMask.argtypes = [wintypes.HANDLE, ctypes.c_size_t]
    mask = ((1 << cores) - 1) << (os.cpu_count() - cores)
    if not kernel.SetProcessAffinityMask(kernel.GetCurrentProcess(), mask):
        raise ctypes.WinError(ctypes.get_last_error())


def cpu_seconds():
    """Processor time of every process of guard's job so far, the ended ones too."""
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.QueryInformationJobObject.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD,
                                                 ctypes.c_void_p]
    info = Accounting()
    if not kernel.QueryInformationJobObject(guard._job, 1, ctypes.byref(info), ctypes.sizeof(info), None):
        raise ctypes.WinError(ctypes.get_last_error())
    return (info.user + info.kernel) / 1e7


def watch_cpu(load, done):
    before, at = cpu_seconds(), time.monotonic()
    while not done.wait(5):
        now, then = cpu_seconds(), time.monotonic()
        load.append((now - before) / (then - at))
        before, at = now, then


def slot_folder(number):
    """A copy of the programs: cases write settings, saved games and temp files beside the exe."""
    folder = RUN / f"slot{number}"
    folder.mkdir(parents=True, exist_ok=True)
    for source in [*BIN.glob("*.exe"), *BIN.glob("*.dll")]:
        target = folder / source.name
        if not target.exists() or target.stat().st_mtime != source.stat().st_mtime:
            shutil.copy2(source, target)
    return folder


def parse(output, code):
    """Per case of one process: passed, skipped. Then the progress numbers it reported."""
    passed, skipped, progress, name = {}, [], {}, None
    for line in output.splitlines():
        if line.startswith("== "):
            name = line[3:].split(" ")[0]
            if " (übersprungen" in line:
                skipped.append(name)
                name = None
            else:
                passed[name] = True
        elif line.startswith("FAIL") and name:
            passed[name] = False
        elif found := re.match(r"     Fortschritt (\S+): (\d+) von (\d+)", line):
            progress[found[1]] = [int(found[2]), int(found[3])]
    if code and all(passed.values()):  # crashed or timed out
        passed[name or "?"] = False
    return passed, skipped, progress


def run_case(name, slots, environment):
    folder = slots.get()
    try:
        started = time.monotonic()
        done = subprocess.run([str(folder / "slavezero_test.exe"), str(setup.game_dir()), name], cwd=ROOT,
                              env=environment, capture_output=True, stdin=subprocess.DEVNULL,
                              creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
        seconds = time.monotonic() - started
    finally:
        slots.put(folder)
    output = done.stdout.decode("utf-8", "replace") + done.stderr.decode("utf-8", "replace")
    (RUN / "logs" / f"{name}.log").write_text(output, encoding="utf-8")
    return name, seconds, output, done.returncode


def longest_first(chosen, seconds):
    """The slowest cases of the last run first, so that none of them starts last and runs on alone; a case without a
    time is new or was never run, it goes first too."""
    return sorted(chosen, key=lambda name: -seconds.get(name, float("inf")))


def read_seconds():
    try:
        return json.loads(SECONDS.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def run(chosen, cases, record, everything):
    if not (BIN / "slavezero_test.exe").is_file():
        raise SystemExit("not built: uv run --no-project python -I tools/build.py --no-test")
    budget = max(1, os.cpu_count() // 2)
    hold_to(budget)
    (RUN / "logs").mkdir(parents=True, exist_ok=True)
    environment = dict(os.environ, SLAVEZERO_BACKGROUND="1",
                       SLAVEZERO_THREADS=str(max(1, budget // MISSIONS_AT_ONCE)))
    environment.setdefault("SLAVEZERO_TEST_TIMEOUT_S", "7200")
    if record:
        environment["SLAVEZERO_RECORD"] = "1"
    # A filter is a part of a name: a case whose name holds another chosen one runs with that one.
    chosen = [c for c in chosen if not any(other != c and other in c for other in chosen)]
    seconds = read_seconds()
    light = longest_first([c for c in chosen if not c.startswith(MISSION)], seconds)
    missions = [c for c in chosen if c.startswith(MISSION)]
    # One at a time on a lane of their own: waiting for each other they must not hold the slots of the others.
    windows = [c for c in light if in_group(cases[c], ONE_AT_A_TIME)]
    light = [c for c in light if c not in windows]
    workers = min(budget, 8)
    slots = queue.Queue()
    for number in range(workers):
        slots.put(slot_folder(number))  # once: a build during the run does not change what it tests
    passed, skipped, progress, load, over = {}, [], {}, [], threading.Event()
    watcher = threading.Thread(target=watch_cpu, args=(load, over), daemon=True)
    watcher.start()
    started = time.monotonic()
    heavy_workers = min(MISSIONS_AT_ONCE, len(missions), workers)
    lane = 1 if windows else 0
    # A machine with few cores has no worker to spare for the light ones: they wait for a slot.
    with ThreadPoolExecutor(max(1, heavy_workers)) as heavy, ThreadPoolExecutor(1) as one_at_a_time, \
            ThreadPoolExecutor(max(1, workers - heavy_workers - lane)) as pool:
        waiting = [heavy.submit(run_case, c, slots, environment) for c in missions]
        if record:
            wait(waiting)  # the replays read what the missions record
        waiting += [one_at_a_time.submit(run_case, c, slots, environment) for c in windows]
        waiting += [pool.submit(run_case, c, slots, environment) for c in light]
        for future in as_completed(waiting):
            name, took, output, code = future.result()
            seconds[name] = round(took, 1)
            results, left_out, numbers = parse(output, code)
            passed.update(results)
            skipped += left_out
            progress.update(numbers)
            bad = [c for c, ok in results.items() if not ok]
            print(f"{took:7.1f} s  {'FAIL' if bad else 'skip' if not results else 'ok  '} {name}", flush=True)
            if bad:
                print("\n".join("           " + line for line in output.splitlines() if line.startswith("FAIL")))
                print(f"           {RUN / 'logs' / (name + '.log')}")
    over.set()
    watcher.join()
    SECONDS.write_text(json.dumps(seconds, indent=1, sort_keys=True), encoding="utf-8")
    failed = [c for c, ok in passed.items() if not ok]
    peak = max(load, default=0.0)
    print(f"{len(passed)} cases, {len(failed)} failed, {len(skipped)} skipped, "
          f"{time.monotonic() - started:.0f} s; CPU peak {peak:.1f} of {os.cpu_count()} logical cores (limit {budget})")
    if everything:
        results = {"failures": len(failed), "cases": passed, "skipped": skipped, "progress": progress}
        (BIN / "test-results.json").write_text(json.dumps(results, indent=1), encoding="utf-8")
    return 1 if failed else 0


def main(arguments):
    if sys.platform != "win32":
        raise SystemExit("Windows only, on macOS: tools/build-mac.sh -t [name]")
    arguments = list(arguments)

    def flag(name):
        if name in arguments:
            arguments.remove(name)
            return True
        return False

    everything, record, only_list = flag("--all"), flag("--record"), flag("--list")
    base = "origin/master"
    if "--base" in arguments:
        at = arguments.index("--base")
        base = arguments[at + 1]
        del arguments[at:at + 2]
    cases = all_cases()
    chosen = selected(arguments, everything, record, base, cases)
    if only_list:
        print("\n".join(chosen))
        print(f"{len(chosen)} of {len(cases)} cases")
        return 0
    if not chosen:
        print("no test case is reached by this change" if not arguments else "no such test case")
        return 0 if not arguments else 1
    guard.limit()
    if everything:
        (BIN / "test-results.json").unlink(missing_ok=True)  # never leave an older run to be recorded
    return run(chosen, cases, record, everything)


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
