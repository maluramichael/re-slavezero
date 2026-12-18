"""Build with Visual Studio 2022 for Windows XP (Win32, v141_xp) and run the tests.

uv run --no-project python -I tools/build.py [--no-test] [test name filter]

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

ROOT = setup.ROOT
BUILD = ROOT / ".local" / "build"


def cmake_exe():
    found = shutil.which("cmake")
    if not found:
        raise SystemExit("cmake is missing")
    return found


def heavy_build_slot():
    """At most two heavy builds on this machine at a time, across all projects. Freed when the handle closes."""
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateSemaphoreW.restype = wintypes.HANDLE
    kernel.CreateSemaphoreW.argtypes = [ctypes.c_void_p, wintypes.LONG, wintypes.LONG, wintypes.LPCWSTR]
    kernel.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
    kernel.ReleaseSemaphore.argtypes = [wintypes.HANDLE, wintypes.LONG, ctypes.c_void_p]
    slot = kernel.CreateSemaphoreW(None, 2, 2, "re-build")
    if not slot or kernel.WaitForSingleObject(slot, 30 * 60 * 1000) != 0:
        raise SystemExit("two other builds are still running after 30 minutes, try again later")
    return lambda: kernel.ReleaseSemaphore(slot, 1, None)


def main():
    arguments = sys.argv[1:]
    test = "--no-test" not in arguments
    names = [a for a in arguments if a != "--no-test"]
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
    if not test:
        return 0
    return subprocess.run([str(BUILD / "bin" / "Release" / "slavezero_test.exe"), str(setup.game_dir()), *names],
                          cwd=ROOT).returncode


if __name__ == "__main__":
    raise SystemExit(main())
