#!/usr/bin/env python3
"""Unit tests for tools/package.py (the playtest package, docs/design/packaging.md),
tools/ci/package_smoke.py and tools/package/make_icon.py: the release layout
inside the Linux tar.gz and the Windows zip, the checksum file, the licences,
the version rules (build id from CMakeCache.txt, mismatch, the default
<milestone>-<date>-<commit>), the refusals (no pack, stale pack, no or a
missing Play Offline map, missing licence), and the smoke test's checks against fake executables. The
build and content directories and the executables are fakes, so no build, GPU
or git history is needed (the smoke test cases are POSIX only).

Usage:
    python3 tools/ci/tests/test_package.py      (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import datetime
import hashlib
import io
import os
import sys
import tarfile
import tempfile
import textwrap
import time
import unittest
import zipfile
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path
from unittest import mock

TOOLS = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(TOOLS / "package"))
sys.path.insert(0, str(TOOLS / "ci"))

import make_icon  # noqa: E402  (path set up above)
import package  # noqa: E402
import package_smoke  # noqa: E402


class PackageTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)
        self.build = self.dir / "build"
        self.content = self.dir / "build" / "base"
        self.out = self.dir / "dist"
        self.make_build("linux", build_id="dev")
        self.make_content()

    def tearDown(self) -> None:
        self.tmp.cleanup()

    # --- fixtures --------------------------------------------------------------

    def make_build(self, platform: str, build_id: str, config: str | None = None) -> None:
        cache = f"VCPKG_TARGET_TRIPLET:STRING=x64-test\nSPELLSTRIKE_BUILD_ID:STRING={build_id}\n"
        self.build.mkdir(parents=True, exist_ok=True)
        (self.build / "CMakeCache.txt").write_text("# comment\n" + cache, encoding="utf-8")
        bindir = self.build / "bin" / config if config else self.build / "bin"
        bindir.mkdir(parents=True, exist_ok=True)
        for exe in package.EXECUTABLES[platform]:
            (bindir / exe).write_bytes(b"\x7fELF fake " + exe.encode())
            (bindir / exe).chmod(0o755)
        for port in package.runtime_ports(package.ROOT / "vcpkg.json"):
            share = self.build / "vcpkg_installed" / "x64-test" / "share" / port
            share.mkdir(parents=True, exist_ok=True)
            (share / "copyright").write_text(f"{port} licence\n", encoding="utf-8")

    def make_content(self) -> None:
        for rel, text in {"default.cfg": "bind w +forward\nui_offline_map      \"ashford_gb\"\n",
                          "coop.cfg": "mp_mode sunder\n", "server.cfg": "hostname x\n", "game.gdf": "manifest 1\n",
                          "maps/ashford_gb.gbsp": "GBSP", "fonts/Mono-OFL.txt": "SIL Open Font License\n",
                          "fonts/Mono.ttf": "ttf"}.items():
            (self.content / rel).parent.mkdir(parents=True, exist_ok=True)
            (self.content / rel).write_text(text, encoding="utf-8")
        old = time.time() - 100
        for f in self.content.rglob("*"):
            os.utime(f, (old, old))
        (self.content / "pak0.gpk").write_bytes(b"GPK fake pack")

    def run_tool(self, *extra: str, platform: str = "linux") -> tuple[int, str]:
        argv = ["--build", str(self.build), "--content", str(self.content), "--out", str(self.out),
                "--platform", platform, *extra]
        out, err = io.StringIO(), io.StringIO()
        with redirect_stdout(out), redirect_stderr(err):
            code = package.main(argv)
        return code, out.getvalue() + err.getvalue()

    # --- layouts ---------------------------------------------------------------

    def test_linux_tarball_layout_and_checksum(self) -> None:
        code, log = self.run_tool("--version", "m1-20261215-abc1234")
        self.assertEqual(code, 0, log)
        archive = self.out / "SPELLSTRIKE-mvp-m1-20261215-abc1234-linux-x64.tar.gz"
        self.assertTrue(archive.is_file(), log)
        with tarfile.open(archive) as t:
            members = {m.name: m for m in t.getmembers()}
            notes = t.extractfile("SPELLSTRIKE/PLAYTEST.md").read().decode()
        for name in ("SPELLSTRIKE/spellstrike", "SPELLSTRIKE/spellstrike_ds", "SPELLSTRIKE/base/pak0.gpk",
                     "SPELLSTRIKE/base/default.cfg", "SPELLSTRIKE/base/server.cfg",
                     "SPELLSTRIKE/base/coop.cfg", "SPELLSTRIKE/HOSTING.md", "SPELLSTRIKE/spike_netsim",
                     "SPELLSTRIKE/PLAYTEST.md", "SPELLSTRIKE/LICENSES/README.txt", "SPELLSTRIKE/LICENSES/sdl3.txt",
                     "SPELLSTRIKE/LICENSES/enet.txt", "SPELLSTRIKE/LICENSES/fonts/Mono-OFL.txt"):
            self.assertIn(name, members)
        self.assertTrue(members["SPELLSTRIKE/spellstrike"].mode & 0o111, "the client must stay executable")
        self.assertNotIn("SPELLSTRIKE/base/maps/ashford_gb.gbsp", members, "loose content ships in the pack only")
        self.assertNotIn("SPELLSTRIKE/LICENSES/doctest.txt", members, "test-only libraries are not shipped")
        self.assertIn("m1-20261215-abc1234", notes)
        self.assertNotIn("@BUILD_ID@", notes)
        self.assertNotIn("SPELLSTRIKE/base/playtest.cfg", members, "the no-argument start is the main menu (M4)")
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        self.assertEqual((self.out / (archive.name + ".sha256")).read_text(), f"{digest}  {archive.name}\n")

    def test_windows_zip_renames_the_client(self) -> None:
        self.make_build("windows", build_id="m2-20270101-1234567", config="Release")
        code, log = self.run_tool(platform="windows")
        self.assertEqual(code, 0, log)
        archive = self.out / "SPELLSTRIKE-mvp-m2-20270101-1234567-windows-x64.zip"
        with zipfile.ZipFile(archive) as z:
            names = set(z.namelist())
        self.assertIn("SPELLSTRIKE/SPELLSTRIKE.exe", names)
        self.assertIn("SPELLSTRIKE/spellstrike_ds.exe", names)
        self.assertIn("SPELLSTRIKE/spike_netsim.exe", names)
        self.assertIn("SPELLSTRIKE/base/pak0.gpk", names)
        self.assertTrue((self.out / (archive.name + ".sha256")).is_file())

    def test_restaging_replaces_the_previous_folder(self) -> None:
        self.assertEqual(self.run_tool("--version", "v1")[0], 0)
        (self.out / "SPELLSTRIKE" / "stale.txt").write_text("old", encoding="utf-8")
        self.assertEqual(self.run_tool("--version", "v2")[0], 0)
        self.assertFalse((self.out / "SPELLSTRIKE" / "stale.txt").exists())

    # --- versions --------------------------------------------------------------

    def test_version_comes_from_the_build_id(self) -> None:
        self.make_build("linux", build_id="m1-20261215-feedbee")
        code, log = self.run_tool()
        self.assertEqual(code, 0, log)
        self.assertTrue((self.out / "SPELLSTRIKE-mvp-m1-20261215-feedbee-linux-x64.tar.gz").is_file())

    def test_version_must_match_the_build_id(self) -> None:
        self.make_build("linux", build_id="m1-20261215-feedbee")
        code, log = self.run_tool("--version", "m1-20261215-other00")
        self.assertEqual(code, 1)
        self.assertIn("SPELLSTRIKE_BUILD_ID", log)

    def test_default_version_from_git(self) -> None:
        with mock.patch.object(package, "git_commit", return_value=("ab12cd3", datetime.date(2027, 2, 10))):
            self.assertEqual(package.resolve_version(None, "dev", "m3"), "m3-20270210-ab12cd3")
            code, log = self.run_tool("--milestone", "m1")
        self.assertEqual(code, 0, log)
        self.assertIn("note: the executables say build 'dev'", log)
        self.assertTrue((self.out / "SPELLSTRIKE-mvp-m1-20270210-ab12cd3-linux-x64.tar.gz").is_file())

    def test_bad_version_and_milestone(self) -> None:
        with self.assertRaises(package.Error):
            package.resolve_version("m1 final", None, "m1")
        with self.assertRaises(package.Error):
            package.resolve_version(None, None, "M1")
        with self.assertRaises(package.Error):
            package.resolve_version(None, None, "1.")

    def test_release_number_milestone(self) -> None:
        # The release workflow takes the milestone from the tag: mvp-1.0 -> 1.0 (MVP_PLAN M9).
        with mock.patch.object(package, "git_commit", return_value=("ab12cd3", datetime.date(2027, 2, 10))):
            self.assertEqual(package.resolve_version(None, None, "1.0"), "1.0-20270210-ab12cd3")

    # --- refusals --------------------------------------------------------------

    def test_missing_pack(self) -> None:
        (self.content / "pak0.gpk").unlink()
        code, log = self.run_tool("--version", "v1")
        self.assertEqual(code, 1)
        self.assertIn("--pack", log)

    def test_stale_pack(self) -> None:
        later = time.time() + 100
        os.utime(self.content / "default.cfg", (later, later))
        code, log = self.run_tool("--version", "v1")
        self.assertEqual(code, 1)
        self.assertIn("default.cfg", log)
        self.assertIn("file times", log)

    def test_content_through_a_tar_keeps_the_pack_newest(self) -> None:
        # Regression: the release workflow moved the content between jobs as a
        # workflow artifact, which rewrote every file time, so pak0.gpk looked
        # older than the loose files. It now travels as a tar (release.yml).
        archive = self.dir / "release-content.tar"
        with tarfile.open(archive, "w") as t:
            t.add(self.content, ".")
        self.content = self.dir / "content-build"
        self.content.mkdir()
        with tarfile.open(archive) as t:
            t.extractall(self.content, filter="data")
        code, log = self.run_tool("--version", "v1")
        self.assertEqual(code, 0, log)

    def test_missing_play_offline_map(self) -> None:
        (self.content / "maps" / "ashford_gb.gbsp").unlink()
        code, log = self.run_tool("--version", "v1")
        self.assertEqual(code, 1)
        self.assertIn("ashford_gb", log)

    def test_no_play_offline_map(self) -> None:
        (self.content / "default.cfg").write_text("bind w +forward\n", encoding="utf-8")
        old = time.time() - 100
        os.utime(self.content / "default.cfg", (old, old))
        code, log = self.run_tool("--version", "v1")
        self.assertEqual(code, 1)
        self.assertIn("ui_offline_map", log)

    def test_missing_licence(self) -> None:
        (self.build / "vcpkg_installed" / "x64-test" / "share" / "sdl3" / "copyright").unlink()
        code, log = self.run_tool("--version", "v1")
        self.assertEqual(code, 1)
        self.assertIn("sdl3", log)

    def test_missing_executable(self) -> None:
        (self.build / "bin" / "spellstrike").unlink()
        code, log = self.run_tool("--version", "v1")
        self.assertEqual(code, 1)
        self.assertIn("spellstrike", log)

    def test_runtime_ports_are_the_client_libraries(self) -> None:
        ports = package.runtime_ports(package.ROOT / "vcpkg.json")
        for port in ("sdl3", "sokol", "miniaudio", "enet", "lz4", "xxhash", "stb"):
            self.assertIn(port, ports)
        for port in ("doctest", "cgltf", "meshoptimizer", "rgbcx", "tracy"):
            self.assertNotIn(port, ports)


# A fake client / dedicated server: prints what the real ones log for each
# step; $FAKE_FAIL injects a failure (exit3, missing, nobots, nomenu).
FAKE_EXE = textwrap.dedent("""\
    #!{python}
    import json, os, sys
    from pathlib import Path
    args, fail = sys.argv[1:], os.environ.get("FAKE_FAIL", "")
    here = Path(__file__).resolve().parent
    def value(flag):
        return args[args.index(flag) + 1] if flag in args else None
    print("fs: base '" + (here / "base").as_posix() + "', 1 pack(s)")
    print("Spellstrike 0.1.0 (build m1-20261215-abc1234), Grimoire engine API 1")
    if "-version" in args:
        sys.exit(0)
    if value("-benchmap"):
        bench = Path(value("-userdir")) / "benchmarks"
        bench.mkdir(parents=True)
        (bench / (value("-benchmap") + ".json")).write_text(json.dumps({{"frames": 10}}))
    elif "+map" in args:
        print("map: " + value("+map") + " ready in 5.0 ms")
        bots = 10 if value("-ticks") else 9
        for i in range(bots - 1 if fail == "nobots" else bots):
            print("bot_add: 'b%d' in slot %d (wander)" % (i, i))
        print("net: connected to loopback:1")
        if value("-ticks"):
            print("ds: " + value("-ticks") + " ticks on ashford_gb: avg 0.1 ms")
    elif fail != "nomenu":
        print("menu: main")
    if fail == "missing":
        print("WARNING: render: texture 'textures/x' not found")
    print("render: shut down (0 graphics validation error(s))")
    sys.exit(3 if fail == "exit3" else 0)
""")


@unittest.skipIf(os.name == "nt", "fake executables are Python scripts (POSIX)")
class PackageSmokeTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.pkg = Path(self.tmp.name) / "SPELLSTRIKE"
        (self.pkg / "base").mkdir(parents=True)
        (self.pkg / "base" / "default.cfg").write_text('// test\nui_offline_map "ashford_gb"\n')
        for exe in ("spellstrike", "spellstrike_ds"):
            (self.pkg / exe).write_text(FAKE_EXE.format(python=sys.executable))
            (self.pkg / exe).chmod(0o755)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def smoke(self, fail: str = "", steps: str = "version,benchmap,menu,playtest,server") -> tuple[int, str]:
        out = io.StringIO()
        with mock.patch.dict(os.environ, {"FAKE_FAIL": fail, "DISPLAY": ":99"}), redirect_stdout(out), \
                redirect_stderr(out):
            code = package_smoke.main(["--package", str(self.pkg), "--build-id", "m1-20261215-abc1234", "--steps",
                                       steps, "--server-seconds", "1", "--timeout", "60"])
        return code, out.getvalue()

    def test_all_steps_pass(self) -> None:
        code, log = self.smoke()
        self.assertEqual(code, 0, log)
        self.assertIn("5/5 step(s) passed", log)
        self.assertTrue((self.pkg.parent / "package_smoke" / "server" / "log.txt").is_file())

    def test_failures_are_reported(self) -> None:
        for fail, needle in (("exit3", "graphics validation"), ("missing", "missing asset 'textures/x'"),
                             ("nobots", "8 bot(s) added, expected 9")):
            code, log = self.smoke(fail, steps="playtest")
            self.assertEqual(code, 1, fail)
            self.assertIn(needle, log)
        code, log = self.smoke("nobots", steps="server")
        self.assertIn("9 bot(s) added, expected 10", log)
        code, log = self.smoke("nomenu", steps="menu")
        self.assertEqual(code, 1)
        self.assertIn("did not open the main menu", log)

    def test_wrong_build_id(self) -> None:
        out = io.StringIO()
        with redirect_stdout(out), redirect_stderr(out):
            code = package_smoke.main(["--package", str(self.pkg), "--build-id", "m9-x", "--steps", "version"])
        self.assertEqual(code, 1)
        self.assertIn("does not name build m9-x", out.getvalue())

    def test_not_a_package(self) -> None:
        (self.pkg / "base" / "default.cfg").unlink()
        code, log = self.smoke(steps="version")
        self.assertEqual(code, 2)
        self.assertIn("not a playtest package", log)


class IconTest(unittest.TestCase):
    def test_committed_icon_is_up_to_date(self) -> None:
        self.assertEqual(make_icon.main(["--check"]), 0,
                         "apps/spellstrike/spellstrike.ico differs: python3 tools/package/make_icon.py")

    def test_icon_directory(self) -> None:
        data = make_icon.build_icon()
        self.assertEqual(data[:6], b"\x00\x00\x01\x00\x03\x00")  # ICO, 3 images
        self.assertEqual([data[6 + 16 * i] for i in range(3)], list(make_icon.SIZES))


if __name__ == "__main__":
    unittest.main()
