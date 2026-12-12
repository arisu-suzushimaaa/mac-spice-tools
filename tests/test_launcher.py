"""Exercise the public menu with stand-ins for both runtimes."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class LauncherTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        shutil.copyfile(Path(__file__).resolve().parents[1] / "spice.command",
                        self.root / "spice.command")
        scripts = self.root / "launch"
        scripts.mkdir()
        (scripts / "crossover.sh").write_text('echo "cx $MWT_ONLINE $DXVK_FRAME_RATE" > result\n')
        (scripts / "wine.sh").write_text('echo "wine ${1:-offline} $DXVK_FRAME_RATE" > result\n')

    def check_menu(self, expected, *args, keys="", status=0):
        result = self.root / "result"
        if result.exists():
            result.unlink()
        run = subprocess.run(["/bin/bash", "spice.command", *args], cwd=self.root,
                             text=True, input=keys, capture_output=True, timeout=5)
        self.assertEqual(run.returncode, status, run.stderr)
        self.assertEqual(result.read_text().strip() if result.exists() else None, expected)
        return run

    def test_modes_and_caps(self):
        for mode, target in enumerate(("cx 0", "cx 1", "wine offline", "wine --online"), 1):
            for fps in ("60", "120"):
                with self.subTest(mode=mode, fps=fps):
                    expected = f"{target} {fps}"
                    self.check_menu(expected, keys=f"{mode}\n{fps}\n")
                    self.check_menu(expected, str(mode), fps)

    def test_defaults_and_retry(self):
        self.check_menu("cx 0 120", keys="\n\n")
        self.check_menu("wine offline 120", "3")
        self.check_menu("wine --online 60", "wine-online", "60")
        self.check_menu("cx 0 60", keys="1\n90\n60\n")

    def test_cancel_and_invalid_arguments(self):
        for keys in ("q\n", "4\nq\n", "3\n"):
            self.check_menu(None, keys=keys)
        self.check_menu(None, "1", "90", status=2)
        self.check_menu(None, "9", "60", status=2)
