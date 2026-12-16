#!/usr/bin/env python3
"""Unit tests for tools/setup_env.py (the plan of steps) and
tools/vcpkg_git_assets.py (GitHub archive URLs, the archive prefix, and a
tarball rebuilt from a cached clone).

Usage:
    python3 tools/ci/tests/test_setup_env.py      (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import gzip
import hashlib
import io
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

import setup_env  # noqa: E402  (path set up above)
import vcpkg_git_assets as assets  # noqa: E402


class SetupPlanTests(unittest.TestCase):
    @staticmethod
    def parse(*flags: str):
        ns = setup_env.argparse.Namespace(no_apt=False, no_fetch=False, presets=setup_env.DEFAULT_PRESETS,
                                          git_assets=False, dry_run=True)
        for f in flags:
            setattr(ns, f, True)
        return ns

    def test_default_plan(self) -> None:
        steps = setup_env.plan(self.parse(), is_root=True)
        names = [n for n, _ in steps]
        self.assertEqual(names, ["apt update", "apt install", "fetch tools", "vcpkg cache: linux-gcc",
                                 "vcpkg cache: linux-asan"])
        install = steps[1][1]
        self.assertNotIn("sudo", install)
        self.assertIn("g++-mingw-w64-x86-64-posix", install)
        self.assertIn("xvfb", install)

    def test_sudo_and_skips(self) -> None:
        steps = setup_env.plan(self.parse(), is_root=False)
        self.assertEqual(steps[0][1][0], "sudo")
        ns = self.parse("no_apt", "no_fetch")
        ns.presets = ""
        self.assertEqual(setup_env.plan(ns, is_root=True), [])

    def test_dry_run_runs_nothing(self) -> None:
        with mock.patch.object(setup_env.subprocess, "run") as run, redirect_stdout(io.StringIO()):
            self.assertEqual(setup_env.main(["--dry-run", "--no-apt", "--git-assets"]), 0)
        run.assert_not_called()


class ArchiveUrlTests(unittest.TestCase):
    def test_github_archive_forms(self) -> None:
        a = assets.parse_archive_url("https://github.com/lsalzman/enet/archive/v1.3.18.tar.gz")
        self.assertEqual((a.owner, a.repo, a.ref), ("lsalzman", "enet", "v1.3.18"))
        self.assertEqual(a.prefix, "enet-1.3.18/")
        self.assertEqual(a.clone_url, "https://github.com/lsalzman/enet.git")
        b = assets.parse_archive_url("https://github.com/o/r/archive/refs/tags/release-2.0.tar.gz")
        self.assertEqual((b.ref, b.prefix), ("release-2.0", "r-release-2.0/"))
        sha = "0123456789abcdef0123456789abcdef01234567"
        c = assets.parse_archive_url(f"https://codeload.github.com/o/r/tar.gz/{sha}")
        self.assertEqual((c.owner, c.repo, c.ref, c.prefix), ("o", "r", sha, f"r-{sha}/"))
        # A 'v' that does not start a version number stays.
        self.assertEqual(assets.parse_archive_url("https://github.com/o/r/archive/vulkan.tar.gz").prefix,
                         "r-vulkan/")

    def test_other_urls_are_downloads(self) -> None:
        for url in ("https://github.com/o/r/releases/download/v1/x.tar.gz", "https://example.com/a.tar.gz",
                    "https://gitlab.com/o/r/-/archive/v1/r-v1.tar.gz"):
            self.assertIsNone(assets.parse_archive_url(url), url)


@unittest.skipUnless(shutil.which("git") and shutil.which("gzip"), "needs git and gzip")
class ArchiveFromCloneTests(unittest.TestCase):
    def test_tarball_from_cached_clone(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp) / "work"
            work.mkdir()
            git = ["git", "-c", "user.name=t", "-c", "user.email=t@example.com"]
            subprocess.run(git + ["init", "-q"], cwd=work, check=True)
            (work / "a.txt").write_text("hello\n", encoding="utf-8")
            subprocess.run(git + ["add", "a.txt"], cwd=work, check=True)
            subprocess.run(git + ["commit", "-q", "-m", "c"], cwd=work, check=True)
            subprocess.run(git + ["tag", "v1.0"], cwd=work, check=True)
            cache = Path(tmp) / "cache"
            subprocess.run(["git", "clone", "-q", "--bare", str(work), str(cache / "o" / "proj.git")], check=True)
            tar = subprocess.run(["git", "archive", "--format=tar", "--prefix=proj-1.0/", "v1.0"], cwd=work,
                                 check=True, stdout=subprocess.PIPE).stdout
            gz = subprocess.run(["gzip", "-cn"], input=tar, check=True, stdout=subprocess.PIPE).stdout
            sha = hashlib.sha512(gz).hexdigest()
            dst = Path(tmp) / "out.tar.gz"
            with mock.patch.dict(os.environ, {"GRIM_GIT_ASSET_CACHE": str(cache)}):
                self.assertEqual(assets.fetch("https://github.com/o/proj/archive/v1.0.tar.gz", sha, dst), "")
                self.assertIn("mismatch", assets.fetch("https://github.com/o/proj/archive/v1.0.tar.gz", "00", dst))
            with tarfile.open(dst) as t:
                self.assertIn("proj-1.0/a.txt", t.getnames())
            self.assertEqual(tar, gzip.decompress(dst.read_bytes()))


if __name__ == "__main__":
    unittest.main()
