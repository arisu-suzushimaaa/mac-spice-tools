"""Use generated profiles only. No server, installation or credentials required."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from xml.etree import ElementTree as ET

from session_profile import configure


class ProfileTest(unittest.TestCase):
    def profile(self, extra=None):
        root = ET.Element("config")
        other = ET.SubElement(root, "game", name="Other")
        ET.SubElement(other, "option", name="k", value="other.dll")
        game = ET.SubElement(root, "game", name="Example")
        for key in ("url", "p", "card0", "card1", "sp2x-autocard", "ea", "smartea", "input"):
            ET.SubElement(game, "option", name=key, value="example")
        if extra is not None:
            ET.SubElement(game, "option", name="k", value=extra)
        return ET.ElementTree(root)

    def selected(self, tree):
        game = tree.find('./game[@name="Example"]')
        return {opt.get("name"): opt.get("value") for opt in game}

    def test_online_without_optional_modules(self):
        tree = self.profile()
        configure(tree, True, "Example")
        values = self.selected(tree)
        self.assertNotIn("k", values)
        for key in ("ea", "smartea"):
            self.assertEqual(values[key], "")
        for key in ("url", "p", "card0", "card1", "sp2x-autocard", "input"):
            self.assertEqual(values[key], "example")

    def test_offline(self):
        tree = self.profile()
        configure(tree, False, "Example")
        values = self.selected(tree)
        for key in ("url", "p", "card0", "card1", "sp2x-autocard"):
            self.assertEqual(values[key], "")
        self.assertEqual(values["input"], "example")

    def test_only_session_copy_changes(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "original.xml"
            dst = Path(tmp) / "session.xml"
            self.profile("one.dll two.dll").write(src)
            original = src.read_bytes()
            for online in ("0", "1"):
                env = {"MWT_PROFILE": "Example", "MWT_ONLINE": online}
                subprocess.run([sys.executable, "session_profile.py", src, dst], env=env, check=True)
                tree = ET.parse(dst)
                self.assertEqual(self.selected(tree)["k"], "")
                self.assertEqual(tree.find('./game[@name="Other"]/option').get("value"), "other.dll")
                self.assertEqual(src.read_bytes(), original)

    def test_runtime_needs_only_the_application_module(self):
        with tempfile.TemporaryDirectory() as tmp:
            settings = Path(tmp) / "launch.conf"
            settings.write_text("MWT_PROFILE=Example\nMWT_FLAGS=example\nMWT_CABINET=mode\nMWT_MODULE=example.dll\n")
            subprocess.run(["/bin/bash", "-eu", "-c", 'source ./runtime.sh; test "$MWT_MODULE" = example.dll'],
                           env={"HOME": tmp, "MWT_CONFIG": str(settings)}, check=True)

    def test_missing_or_ambiguous_profile(self):
        tree = self.profile()
        with self.assertRaises(SystemExit):
            configure(tree, False, "Missing")
        ET.SubElement(tree.getroot(), "game", name="Example")
        with self.assertRaises(SystemExit):
            configure(tree, True, "Example")
