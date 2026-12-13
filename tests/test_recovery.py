"""Exercise setup in a disposable home. Never start a real USB watcher."""
from pathlib import Path
import plistlib
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from PHOENIXWAN import recovery


class RecoveryTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.home = Path(tmp.name) / "test home"
        self.agent = self.home / "Library/LaunchAgents" / (recovery.LABEL + ".plist")
        self.active = False
        self.fail = False
        self.actions = []
        launch = patch.object(recovery.subprocess, "run", side_effect=self.run_command)
        self.real_run = subprocess.run
        launch.start()
        self.addCleanup(launch.stop)

    def run_command(self, args, **kwargs):
        if args[0] == recovery.LAUNCHCTL:
            if args[1] == "print":
                return subprocess.CompletedProcess(args, int(not self.active))
            self.actions.append(args[1])
            if args[1] == "bootstrap":
                self.assertEqual(args[2:], [recovery.DOMAIN, self.agent])
                if self.fail:
                    raise subprocess.CalledProcessError(5, args)
                self.active = True
            else:
                self.assertEqual(args[1:], ["bootout", recovery.SERVICE])
                self.active = False
            return subprocess.CompletedProcess(args, 0)
        # Only allow compilation and the device-free C state machine test.
        if args[:2] != ["/usr/bin/xcrun", "clang"]:
            self.assertEqual(args[1:], ["--test"])
        return self.real_run(args, **kwargs)

    def test_install_repeat_remove(self):
        recovery.manage("install", self.home)
        cfg = plistlib.loads(self.agent.read_bytes())
        self.assertEqual(cfg["Label"], recovery.LABEL)
        binary = Path(cfg["ProgramArguments"][0])
        self.assertTrue(binary.is_file())
        self.assertEqual(binary.parent, Path(cfg["WorkingDirectory"]))
        self.assertIn(self.home, binary.parents)
        log = binary.parent / "recovery.log"
        log.write_text("keep")
        recovery.manage("install", self.home)
        recovery.manage("uninstall", self.home)
        self.assertEqual(self.actions, ["bootstrap", "bootout"])
        self.assertFalse(binary.exists())
        self.assertFalse(self.agent.exists())
        self.assertEqual(log.read_text(), "keep")

    def test_preserve_other_installation(self):
        self.agent.parent.mkdir(parents=True)
        other = plistlib.dumps(dict(Label=recovery.LABEL, ProgramArguments=["/other/watch"]))
        self.agent.write_bytes(other)
        for action in ("install", "uninstall"):
            with self.assertRaises(ValueError):
                recovery.manage(action, self.home)
        self.assertEqual(self.agent.read_bytes(), other)
        self.assertEqual(self.actions, [])

    def test_bootstrap_failure(self):
        self.fail = True
        with self.assertRaises(subprocess.CalledProcessError):
            recovery.manage("install", self.home)
        self.assertFalse(self.agent.exists())
        self.assertFalse(list(self.home.rglob("watch")))
