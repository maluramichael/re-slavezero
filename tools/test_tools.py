"""Tests of the logic in machine, check, check_recomp, make_icon and test:

    uv run --no-project --with pillow python -I tools/test_tools.py
"""
from __future__ import annotations

import contextlib
import importlib.util
import io
import os
import struct
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import check
import check_recomp
import machine

# By path: "test" is also a package of the standard library.
_spec = importlib.util.spec_from_file_location("test_runner", TOOLS / "test.py")
test_runner = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(test_runner)

try:
    import make_icon
except ImportError:  # no pillow
    make_icon = None

RECOMP = b'{"game": "g", "system": "s", "type": "port", "status": "playable"%s}'


class Machine(unittest.TestCase):
    @unittest.skipUnless(machine.WINDOWS, "named mutexes")
    def test_a_taken_mutex_stops_after_the_limit_and_a_killed_holder_frees_it(self):
        name = f"re-test-slot-{os.getpid()}"
        hold = (f"import sys, time; sys.path.insert(0, {str(TOOLS)!r}); import machine\n"
                f"with machine.mutex(({name!r},), 10, 'busy'): print('held', flush=True); time.sleep(60)")
        with subprocess.Popen([sys.executable, "-c", hold], stdout=subprocess.PIPE, encoding="utf-8") as holder:
            self.assertEqual(holder.stdout.readline().strip(), "held")
            begin = time.monotonic()
            with self.assertRaisesRegex(SystemExit, "busy"), machine.mutex((name,), 1.5, "busy"):
                pass
            self.assertLess(time.monotonic() - begin, 5)
            holder.kill()
            holder.wait()
        with machine.mutex((name,), 5, "busy"):  # abandoned: ours
            pass


class Check(unittest.TestCase):
    def test_steps(self):
        self.assertEqual(check.options([]).steps, ["format", "tidy", "asan", "affected", "linux"])
        self.assertEqual(check.options(["--full"]).steps, list(check.STEPS))
        self.assertEqual(check.options(["--only", "format,tidy"]).steps, ["format", "tidy"])
        self.assertEqual(check.options(["--fix"]).steps, ["format"])
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            check.options(["--only", "test"])

    def test_leaks(self):
        self.assertEqual(check.leak_problem("x\nleaks: 0 bytes in 3 measurements\n"), "")
        self.assertIn("5 bytes", check.leak_problem("leaks: 5 bytes in 3 measurements\n"))
        self.assertIn("nothing", check.leak_problem("all tests passed\n"))

    def test_settings_are_lines_that_check_sh_can_read(self):
        text = (TOOLS / "check.py").read_text(encoding="utf-8")
        for name in ("ARCH", "FOLDERS", "EXTENSIONS", "TEST_EXE", "BACKGROUND_ENV", "DATA_ENV", "BUILD_TARGET", "TIDY_SKIP"):
            self.assertRegex(text, rf'(?m)^{name} = "', name)

    def test_a_rebased_card_branch_has_only_its_own_file_changed(self):
        with tempfile.TemporaryDirectory() as folder:
            repo = Path(folder)

            def git(*arguments):
                subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", *arguments], cwd=repo, check=True,
                               capture_output=True)

            def commit(file):
                (repo / file).write_text(file, encoding="utf-8")
                git("add", ".")
                git("commit", "-qm", file)

            git("init", "-q", "-b", "karte/1")
            commit("start.cpp")
            git("update-ref", "refs/remotes/origin/master", "HEAD")
            commit("own.cpp")
            checker = check.Check.__new__(check.Check)  # without Visual Studio
            checker.o = check.options([])
            checker.sources = ["start.cpp", "own.cpp"]
            with mock.patch.object(machine, "REPO", repo), mock.patch.object(check, "REPO", repo), \
                    mock.patch.object(check, "git", lambda *a: machine.git(*a, repo=repo)):
                self.assertEqual(["own.cpp"], checker.changed())


class Selection(unittest.TestCase):
    def test_a_test_file_named_after_a_target_belongs_to_it(self):
        cases = {"app_showcase_runs": "app_showcase", "gfx_draws": "gfx"}
        self.assertEqual(test_runner.reached(["app/showcase.cpp"], cases), {"app_showcase_runs"})

    def test_the_command_line_reaches_the_launcher_tests(self):
        cases = {"launcher_writes": "launcher", "gfx_draws": "gfx"}
        self.assertEqual(test_runner.reached(["app/main.cpp"], cases), {"launcher_writes"})

    def test_the_settings_reach_launcher_and_menu_tests(self):
        cases = {"launcher_writes": "launcher", "menu_opens": "menu", "gfx_draws": "gfx"}
        self.assertEqual(test_runner.reached(["engine/game/settings.cpp"], cases), {"launcher_writes", "menu_opens"})


class Order(unittest.TestCase):
    def test_the_slowest_and_the_new_cases_start_first(self):
        seconds = {"quick": 0.2, "slow": 114.0, "middle": 5.0}
        self.assertEqual(test_runner.longest_first(["quick", "middle", "new", "slow"], seconds),
                         ["new", "slow", "middle", "quick"])


class Recomp(unittest.TestCase):
    def test_good_and_bad(self):
        self.assertEqual(check_recomp.problems(RECOMP % b""), [])
        bad = "\n".join(check_recomp.problems(RECOMP % b', "version": "1", "notes": "bring your ISO"'))
        self.assertIn("unknown field 'version'", bad)
        self.assertIn("never ROM, ISO", bad)
        self.assertIn("not valid JSON", check_recomp.problems(b"{")[0])


@unittest.skipUnless(make_icon, "needs pillow")
class Icon(unittest.TestCase):
    @unittest.skipUnless(sys.platform in ("win32", "darwin"), "needs Arial")
    def test_a_family_name_gives_the_bold_face(self):
        self.assertEqual(make_icon.font("Arial").getname(), ("Arial", "Bold"))

    def test_ico_has_all_sizes_as_bmp(self):
        from PIL import Image
        frames = [Image.new("RGBA", (size, size), (1, 2, 3, 255)) for size in make_icon.SIZES]
        data = make_icon.ico(frames)
        self.assertEqual(struct.unpack_from("<HHH", data), (0, 1, 5))
        for i, size in enumerate(make_icon.SIZES):
            width, *_, length, offset = struct.unpack_from("<BBBBHHII", data, 6 + 16 * i)
            self.assertEqual(width, size % 256)
            self.assertEqual(struct.unpack_from("<Iii", data, offset), (40, size, 2 * size))
            self.assertEqual(length, 40 + size * size * 4 + (size + 31) // 32 * 4 * size)


if __name__ == "__main__":
    unittest.main()
