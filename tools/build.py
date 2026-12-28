"""Build with Visual Studio 2022 for Windows XP (Win32, v141_xp) and run the tests.

uv run --no-project python -I tools/build.py [--no-test] [what tools/test.py takes]

Without a name it runs the cases the change since origin/master can reach, with --all every case.

Everything lands in .local/build; the program is .local/build/bin/slavezero.exe.
"""

import ctypes
import shutil
import subprocess
import sys
from ctypes import wintypes
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))  # -I leaves the script folder out
import guard  # noqa: E402
import setup  # noqa: E402
import test  # noqa: E402

ROOT = setup.ROOT
BUILD = ROOT / ".local" / "build"


def cmake_exe():
    found = shutil.which("cmake")
    if not found:
        raise SystemExit("cmake is missing")
    return found


def heavy_build_slot():
    """At most two heavy builds on this machine at a time, across all projects. Freed when the handle closes."""
    # Mutexes, not a semaphore: the slot of a killed process passes on as "abandoned" instead of being lost.
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateMutexW.restype = wintypes.HANDLE
    kernel.CreateMutexW.argtypes = [ctypes.c_void_p, wintypes.BOOL, wintypes.LPCWSTR]
    kernel.WaitForMultipleObjects.restype = wintypes.DWORD
    kernel.WaitForMultipleObjects.argtypes = [wintypes.DWORD, ctypes.POINTER(wintypes.HANDLE), wintypes.BOOL,
                                              wintypes.DWORD]
    kernel.ReleaseMutex.argtypes = [wintypes.HANDLE]
    slots = (wintypes.HANDLE * 2)(*(kernel.CreateMutexW(None, False, f"re-build-slot-{n}") for n in (1, 2)))
    got = kernel.WaitForMultipleObjects(2, slots, False, 30 * 60 * 1000) if all(slots) else 0xFFFFFFFF
    if got not in (0, 1, 0x80, 0x81):  # 0x80 and up: abandoned by a dead process, ours now
        raise SystemExit("two other builds are still running after 30 minutes, try again later")
    return lambda: kernel.ReleaseMutex(slots[got & 1])


def main():
    arguments = sys.argv[1:]
    build_only = "--no-test" in arguments
    guard.limit()
    cmake = cmake_exe()
    subprocess.run([cmake, "-S", str(ROOT), "-B", str(BUILD), "-G", "Visual Studio 17 2022", "-A", "Win32",
                    "-T", "v141_xp"], check=True)
    release = heavy_build_slot()
    try:
        # No node reuse: MSBuild processes must not outlive this job.
        subprocess.run([cmake, "--build", str(BUILD), "--config", "Release", "--", "/m:4", "/nodeReuse:false",
                        "/p:XPDeprecationWarning=false", "/v:minimal", "/nologo"], check=True)
    finally:
        release()
    return 0 if build_only else test.main(arguments)


if __name__ == "__main__":
    raise SystemExit(main())
