"""Table and settings of tools/affected.py for re-slavezero (the engine is a copy of re-playbook templates/tools)."""

import re
from pathlib import Path

EVERYTHING = "*"

SOURCES = r"(engine|app|launcher|setup|tests)/.+\.(cpp|h)$"  # C++ read for the include graph
INCLUDE_DIRS = ("engine", "launcher", "setup", "app", "")  # after the folder of the including file
TESTS = r"tests/test_[^/]+\.cpp$"  # the test sources, each with its cases; platform_*.cpp hold none
# RE_TEST_WINDOWS and RE_TEST_DATA_WINDOWS (tests/platform.h), RE_TEST_CASE_ for the cases that need the pictures of the
# original (tools/oracle.py), RE_TEST_NEEDS with its path after the name.
MACRO = r"^(?:RE_TEST|RE_TEST_DATA|RE_TEST_NEEDS|RE_TEST_WINDOWS|RE_TEST_DATA_WINDOWS|RE_TEST_CASE_)\((\w+)[,)]"


def CASE(text: str) -> list[str]:  # noqa: N802, a setting of tools/affected.py
    """The cases of a test source; REPLAY(m01_a) in tests/test_replay.cpp declares the case replay_m01_a."""
    return re.findall(MACRO, text, re.M) + [f"replay_{s}" for s in re.findall(r"^REPLAY\((\w+)\)", text, re.M)]


# Tests that start a program (tests/platform_win32.cpp run_game, Program; fresh_install; the setup) need all its code.
STARTS = {
    r"tests/test_app(_showcase)?\.cpp$": ("app/main.cpp",),
    r"tests/test_launcher\.cpp$": ("launcher/main.cpp", "app/main.cpp"),
    r"tests/test_setup\.cpp$": ("setup/setup.cpp", "launcher/main.cpp", "app/main.cpp"),
}
SMOKE = ()  # every case without game data runs anyway, in one process
# Cases write slavezero.ini, saved games and logs of fixed names beside the exe and in its temp folder, and start the
# programs beside it: each runs in a folder of its own, as in tools/test.py (slot_folder).
SLOT_FILES = ("*.exe", "*.dll")
# The setup cases share one Apps entry in the registry (setup.cpp, /testroot): one installs over the other's entry.
SERIAL = (r"^tests/test_setup\.cpp$",)

# The normal build of the project, so --run finds what the work before it has built.
PROGRAM = {"win32": ".local/build/bin/Release/slavezero_test.exe", "darwin": ".local/bin-mac/slavezero_test",
           "linux": ".local/bin-linux/slavezero_test"}
BUILD = {"win32": [["uv", "run", "--no-project", "python", "-I", "tools/build.py", "--no-test"]],
         "darwin": [["sh", "tools/build-mac.sh"]], "linux": [["sh", "tools/build-linux.sh"]]}
# --record, Windows only: a Release build of its own with a linker map, which tells what each case ran. v141_xp as the
# normal build: the replays run only there. CMakeLists.txt puts the programs into <build>/bin itself.
RECORD_DIR = ".local/build-record"
RECORD_PROGRAM = f"{RECORD_DIR}/bin/Release/slavezero_test.exe"
RECORD_BUILD = [["cmake", "-S", ".", "-B", RECORD_DIR, "-G", "Visual Studio 17 2022", "-A", "Win32", "-T", "v141_xp",
                 "-DCMAKE_EXE_LINKER_FLAGS_RELEASE=/INCREMENTAL:NO /MAP /OPT:REF /OPT:NOICF"],
                ["cmake", "--build", RECORD_DIR, "--config", "Release", "--target", "slavezero_test", "--", "/nologo",
                 "/v:minimal", "/m:4", "/nodeReuse:false", "/p:XPDeprecationWarning=false"]]
CACHE = {"win32": ".local/build/CMakeCache.txt", "darwin": ".local/build-mac/CMakeCache.txt",
         "linux": ".local/build-linux/CMakeCache.txt"}
GAME = ".local/game"  # in the main work tree
GAME_FILE = "Data/textures.zip"  # RE_TEST_DATA_FILE of tests/CMakeLists.txt
# The autopilot missions play up to an hour alone, longer on a busy machine: --run and --full give a case four hours.
# --record ends it after five minutes, else it holds a build slot for hours; such a case runs with every change. Each of
# the four at once plans on 4 threads (tools/test.py gives a share).
ENV = {"SLAVEZERO_BACKGROUND": "1", "SLAVEZERO_TEST_TIMEOUT_S": "14400", "SLAVEZERO_THREADS": "4"}
RUN_TIMEOUT_S = 14500
CASE_TIMEOUT_S = 300

# (pattern at the start of the path, tests, reason); the first that matches wins. Tests: EVERYTHING, or a tuple of
# test sources and patterns of case names, or a function (root, match) giving one. A C++ source also selects by the
# record or the include graph.
RULES = (
    (r"(docs|progress)/|[^/]+\.md$|\.github/|\.githooks/|\.clang-format$|\.clang-tidy(-befund)?$|"
     r"\.editorconfig$|\.gitignore$|\.recomp\.json$|\.sauber-basis(-posix)?\.json$|tools/release-notes\.md$",
     (), "documentation and settings of the checks"),
    (r"(.*/)?CMakeLists\.txt$|cmake/|\.gitattributes$|tests/lsan\.supp$", EVERYTHING, "build system"),
    (r"tools/(affected|affected_rules|build|test|guard|setup)\.py$|tools/build-(mac|linux)\.sh$", EVERYTHING,
     "builds or runs the tests"),
    (r"tests/replays/(\w+)\.replay$", lambda root, m: (f"^replay_{m[1]}$",), "the recorded run its case plays again"),
    (r"tools/oracle/scenarios/sound_m01_a\.txt$", (r"^app_radio_like_original$",), "the scenario the case plays"),
    (r"tools/", (), "tool, its own tests are tools/test_*.py"),
    (r"app/main\.cpp$|engine/game/settings\.cpp$", ("tests/test_launcher.cpp",), "read as text by the test"),
    (r"launcher/art/", ("tests/test_launcher.cpp", "tests/test_setup.cpp"), "picture built into the launcher"),
    (r"app/slavezero\.ico$", ("tests/test_app.cpp", "tests/test_app_showcase.cpp", "tests/test_launcher.cpp",
                              "tests/test_setup.cpp"), "icon of all three programs"),
    (r"app/slavezero\.rc$", ("tests/test_app.cpp", "tests/test_app_showcase.cpp", "tests/test_launcher.cpp",
                             "tests/test_setup.cpp"), "resources of the game, which these tests start"),
    (r"launcher/launcher\.rc$", ("tests/test_launcher.cpp", "tests/test_setup.cpp"),
     "resources of the launcher, which these tests start"),
    (r"setup/(setup\.rc|setup\.manifest|portable-readme\.txt)$|LICENSE$|NOTICE$", ("tests/test_setup.cpp",),
     "packed into the setup or the portable zip, the setup test installs them"),
)
