"""Installer checks with synthetic inputs and no downloads or Wine processes."""
import contextlib
import hashlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import install


class InstallTest(unittest.TestCase):
    def setUp(self):
        stack = contextlib.ExitStack()
        self.addCleanup(stack.close)
        base = Path(stack.enter_context(tempfile.TemporaryDirectory()))
        stack.enter_context(contextlib.redirect_stdout(io.StringIO()))
        self.root = base / "private home"
        self.content = base / "test contents"
        self.game = self.root / "prefix/drive_c/MWT"
        stack.enter_context(patch.multiple(install, ROOT=self.root, ENGINE=base / "engine",
                                           CACHE=base / "cache", REPO=base / "repo"))
        self.run = stack.enter_context(patch.object(install, "run", side_effect=AssertionError))
        for name in ("dev", "modules", "prop", "data/graphic/0"):
            (self.content / name).mkdir(parents=True)
        (self.content / "data/graphic/0/title.ifs").touch()

    def test_dry_run(self):
        install.install(self.content, False, True)
        self.assertFalse(self.root.exists())
        self.assertFalse(install.CACHE.exists())

    def test_conflict_before_download(self):
        self.game.mkdir(parents=True)
        with self.assertRaisesRegex(SystemExit, "Refusing to overwrite"):
            install.install(self.content, False, False)
        self.assertFalse(install.CACHE.exists())
        self.assertEqual(list(self.game.iterdir()), [])

    def test_existing_settings(self):
        self.root.mkdir()
        config = self.root / "launch.conf"
        config.write_text("MWT_PROFILE=Original\n")
        with self.assertRaisesRegex(SystemExit, "differs"):
            install.check_settings({"MWT_PROFILE": "Other"})
        self.assertEqual(config.read_text(), "MWT_PROFILE=Original\n")

    def test_cache_verification(self):
        install.CACHE.mkdir()
        url = "https://example.org/test.zip"
        payload = b"synthetic"
        digest = hashlib.sha256(payload).hexdigest()
        file = install.CACHE / "test.zip"
        with patch.dict(install.PINNED, {"test": (url, digest)}):
            file.write_bytes(payload)
            self.assertEqual(install.fetch("test"), file)
            file.write_bytes(b"changed")
            with self.assertRaisesRegex(SystemExit, "SHA-256 mismatch"):
                install.fetch("test")

    def test_detect_matching_module(self):
        launcher = self.root / "launcher"
        launcher.mkdir(parents=True)
        (launcher / "options.cpp").write_text(
            '.name = "examplesounddevice", .name = "sp2x-examplemodesubsize", '
            '.game_name = "Example Profile",')
        (launcher / "launcher.cpp").write_text(
            'if (check_dll("main.dll")) { attach_example = true; }')
        modules = self.content / "modules"
        with self.assertRaisesRegex(SystemExit, "single supported module"):
            install.detect(self.root, modules)
        (modules / "main.dll").touch()
        self.assertEqual(install.detect(self.root, modules), {
            "MWT_PROFILE": "Example Profile", "MWT_MODULE": "main.dll",
            "MWT_FLAGS": "example", "MWT_CABINET": "mode"})
