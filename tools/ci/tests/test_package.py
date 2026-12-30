"""The rules of the playtest package: its version, its libraries, and a pack that matches the content."""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import package  # noqa: E402  (path set up above)


class Version(unittest.TestCase):
    def test_the_build_id_wins(self):
        self.assertEqual(package.resolve_version(None, "m1-20260101-abc1234", "m2"), "m1-20260101-abc1234")
        self.assertEqual(package.resolve_version("m9", "dev", "m2"), "m9")
        self.assertRegex(package.resolve_version(None, "dev", "1.0"), r"^1\.0-\d{8}-[0-9a-f]{7,}$")

    def test_refused(self):
        for requested, build_id, milestone in (("m2", "m1", "m1"), ("a b", "dev", "m1"), (None, "dev", "M1")):
            with self.assertRaises(package.Error):
                package.resolve_version(requested, build_id, milestone)


class Libraries(unittest.TestCase):
    def test_client_libraries(self):
        manifest = {"dependencies": ["zlib", {"name": "gamenetworkingsockets"}],
                    "features": {"client": {"dependencies": ["sdl3"]}, "tests": {"dependencies": ["doctest"]}}}
        self.assertEqual(package.client_libraries(manifest),
                         sorted(["zlib", "gamenetworkingsockets", "sdl3", *package.GNS_LIBRARIES]))


class Content(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.content = Path(tmp.name)
        self.write("default.cfg", 'ui_offline_map "keep"  // the picker\n', 100)
        self.write("maps/keep.gbsp", "", 100)
        self.write("pak0.gpk", "", 200)

    def write(self, name: str, text: str, mtime: int) -> None:
        path = self.content / name
        path.parent.mkdir(exist_ok=True)
        path.write_text(text)
        os.utime(path, (mtime, mtime))

    def test_ok(self):
        self.assertEqual(package.check_content(self.content), self.content / "pak0.gpk")

    def test_stale_pack(self):
        self.write("maps/keep.gbsp", "", 300)
        with self.assertRaisesRegex(package.Error, "older than"):
            package.check_content(self.content)

    def test_missing_offline_map(self):
        (self.content / "maps/keep.gbsp").unlink()
        with self.assertRaisesRegex(package.Error, "keep"):
            package.check_content(self.content)
