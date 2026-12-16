#!/usr/bin/env python3
"""Unit tests for tools/ci/replay.py: argument handling, GDEM header and
checkpoint header reading, parsing of the doctest and spellstrike_ds output,
and the whole flow (findings, skips, exit codes, JSON) against fake
grim_tests_replay / spellstrike_ds executables (no build needed).

Usage:
    python3 tools/ci/tests/test_replay.py      (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import io
import json
import os
import struct
import sys
import tempfile
import textwrap
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import replay  # noqa: E402  (path set up above)

DOCTEST_PASS = textwrap.dedent("""\
    [doctest] doctest version is "2.4.12"
    ===============================================================================
    /src/tests/unit/replay/replay_golden_test.cpp:226: MESSAGE: REPLAY scenario=bhop_corridor status=pass ticks=960 checkpoints=16 compared=16 failed=0 identical=16 hash_mismatches=0 deterministic=1 live_failed=0 live_identical_demo=1 drift=0 final_hash=0x1 recorded_final_hash=0x1 max_position_diff=0 recorded_by=gcc_13.3.0 built_by=gcc_13.3.0
    /src/tests/unit/replay/replay_golden_test.cpp:226: MESSAGE: REPLAY scenario=spells status=pass ticks=960 checkpoints=16 compared=16 failed=0 identical=0 hash_mismatches=12 deterministic=1 live_failed=0 live_identical_demo=1 drift=0 final_hash=0x2 recorded_final_hash=0x3 max_position_diff=0.0001 recorded_by=gcc_13.3.0 built_by=msvc_19.40
    /src/tests/unit/replay/replay_golden_test.cpp:203: MESSAGE: REPLAY-NOTE scenario=spells: spell definitions changed since the recording (hash 0x2, recorded 0x1)
    [doctest] test cases:  15 |  15 passed | 0 failed | 1 skipped
    [doctest] assertions: 2669 | 2669 passed | 0 failed |
    [doctest] Status: SUCCESS!
    """)

DOCTEST_FAIL = textwrap.dedent("""\
    ===============================================================================
    /src/tests/unit/replay/replay_golden_test.cpp:241:
    TEST CASE:  replay: movers_triggers (door, plat, push, teleport, hurt)

    /src/tests/unit/replay/replay_golden_test.cpp:182: ERROR: CHECK( cmp.ok() ) is NOT correct!
      values: CHECK( false )
      logged: scenario movers_triggers: door ...
              replay of movers_triggers.gdem: 3/16 checkpoints within tolerance
                first difference: tick 192: mover 35 (func_door) offset[2] [position]: expected 248, actual 240

    /src/tests/unit/replay/replay_golden_test.cpp:226: MESSAGE: REPLAY scenario=movers_triggers status=fail ticks=960 checkpoints=16 compared=16 failed=13 identical=3 hash_mismatches=900 deterministic=1 live_failed=13 live_identical_demo=0 drift=0 final_hash=0x5 recorded_final_hash=0x6 max_position_diff=8 recorded_by=gcc_13.3.0 built_by=gcc_13.3.0

    [doctest] test cases:  15 |  14 passed | 1 failed | 1 skipped
    [doctest] Status: FAILURE!
    """)

DS_OUTPUT = textwrap.dedent("""\
    I spells: 16 built-in hit boxes
    WARNING: replay_check: NOTE /g/a.gdem: maps/lab_movement.gbsp is another build of the recorded map (relit); replayed
    replay_check: /g/a.gdem: 1280 ticks, 6/6 checkpoints within tolerance
    replay_check: RESULT status=pass check=checkpoints demo=/g/a.gdem map=lab_movement ticks=1280 checkpoints=6 compared=6 failed=0 identical=6 missing=0 hash_mismatches=1280 first_hash_mismatch=0 final_hash=0x1 recorded_final_hash=0x2 drift=0 spells_changed=0 map_relit=1 recorded_by=gcc_13.3.0 built_by=gcc_13.3.0
    ERROR: replay_check: FIRST /g/b.gdem: tick 256: pmove 0 (player 'runner') origin[0] [position]: expected 1, actual 2
    replay_check: RESULT status=fail check=checkpoints demo=/g/b.gdem map=ashford_gb ticks=1280 checkpoints=6 compared=6 failed=2 identical=1 missing=0 hash_mismatches=800 first_hash_mismatch=255 final_hash=0x3 recorded_final_hash=0x4 drift=0 spells_changed=0 map_relit=0 recorded_by=gcc_13.3.0 built_by=clang_18.1.3
    ERROR: replay_check: ERROR /g/c.gdem: demo: map 'gb_box' differs from the recording: geometry or entities changed (simulation hash 1, recorded 2)
    replay_check: RESULT status=error check=map-changed demo=/g/c.gdem map=gb_box ticks=0 checkpoints=6
    WARNING: replay_check: SKIPPED /g/d.gdem: maps/x.gbsp is not in the base directory (compile the content first)
    replay_check: RESULT status=skipped check=map-missing demo=/g/d.gdem map=x ticks=0
    """)


def gdem_header(name: str = "ashford_gb", checksum: int = 0x1122334455667788, magic: int = replay.GDEM_MAGIC,
                version: int = 1) -> bytes:
    head = struct.pack("<6I", magic, version, 200, 1, 64, 0)
    head += struct.pack("<4Q", 0x5350454C4C534545, checksum, 0, 0)
    head += name.encode().ljust(64, b"\0")
    return head + b"\0" * 32


FAKE_TESTS = """#!{python}
import os, sys
mode = os.environ.get("FAKE_TESTS_MODE", "pass")
if "--update-goldens" in sys.argv:
    print("MESSAGE: REPLAY-UPDATED scenario=bhop_corridor ticks=960 final_hash=0x1")
    print("reason=" + os.environ.get("GRIM_REPLAY_UPDATE_REASON", ""))
sys.stdout.write(open(os.environ["FAKE_TESTS_OUTPUT_" + mode.upper()]).read())
sys.exit(0 if mode == "pass" else 1)
"""

FAKE_DS = """#!{python}
import os, sys
mode = os.environ.get("FAKE_DS_MODE", "pass")
args = sys.argv[1:]
i = 0
while i < len(args):
    if args[i] == "+replay_check":
        demo = args[i + 1]
        if mode == "fail":
            print("ERROR: replay_check: FIRST " + demo + ": tick 64: pmove 0 origin[2] [position]: expected 36, actual 40")
            print("replay_check: RESULT status=fail check=checkpoints demo=" + demo +
                  " map=m ticks=1280 checkpoints=6 compared=6 failed=1 identical=5 missing=0 hash_mismatches=3"
                  " recorded_by=gcc built_by=gcc map_relit=0")
        else:
            print("replay_check: RESULT status=pass check=checkpoints demo=" + demo +
                  " map=m ticks=1280 checkpoints=6 compared=6 failed=0 identical=6 missing=0 hash_mismatches=0"
                  " recorded_by=gcc built_by=gcc map_relit=0")
        i += 4
    else:
        i += 1
# Like spellstrike_ds: exit 0 after the checks, whatever they found ("leak": a
# sanitizer report at exit after passing checks).
if mode == "leak":
    print("==1==ERROR: LeakSanitizer: detected memory leaks")
    sys.exit(23)
"""


class ParsingTests(unittest.TestCase):
    def test_parse_kv(self):
        self.assertEqual(replay.parse_kv("a=1 b=x=y junk c="), {"a": "1", "b": "x=y", "c": ""})

    def test_doctest_pass(self):
        r = replay.parse_doctest(DOCTEST_PASS)
        self.assertTrue(r.have_summary)
        self.assertEqual((r.cases, r.passed, r.failed, r.skipped), (15, 15, 0, 1))
        self.assertEqual([s["scenario"] for s in r.scenarios], ["bhop_corridor", "spells"])
        self.assertEqual(r.scenarios[1]["hash_mismatches"], "12")
        self.assertEqual(r.scenarios[1]["built_by"], "msvc_19.40")  # spaces in values are underscores
        self.assertEqual(r.notes, ["REPLAY-NOTE scenario=spells: spell definitions changed since the recording "
                                   "(hash 0x2, recorded 0x1)"])
        self.assertEqual(r.failures, [])

    def test_doctest_failure_block(self):
        r = replay.parse_doctest(DOCTEST_FAIL)
        self.assertEqual(r.failed, 1)
        self.assertEqual(len(r.failures), 1)
        f = r.failures[0]
        self.assertEqual((f.file, f.line), ("/src/tests/unit/replay/replay_golden_test.cpp", 182))
        self.assertIn("replay: movers_triggers", f.test_case)
        self.assertIn("first difference: tick 192: mover 35 (func_door) offset[2]", f.message)
        self.assertNotIn("values:", f.message)
        self.assertEqual(r.scenarios[0]["status"], "fail")

    def test_doctest_update_lines(self):
        out = ("x.cpp:1: MESSAGE: REPLAY-UPDATED scenario=spells ticks=960 final_hash=0x1\n"
               "x.cpp:1: MESSAGE: REPLAY-UNCHANGED scenario=arsenal final_hash=0x2\n"
               "[doctest] test cases: 2 | 2 passed | 0 failed | 0 skipped\n")
        r = replay.parse_doctest(out)
        self.assertEqual([u["scenario"] for u in r.updated], ["spells"])
        self.assertEqual([u["scenario"] for u in r.unchanged], ["arsenal"])

    def test_same_golden_content_ignores_provenance_only(self):
        old = "replay-checkpoints 2\nticks 10\nrecorded_by gcc 13\nreason first\nstatedump 1\ntick 0\nend\n"
        new = old.replace("gcc 13", "clang 18").replace("reason first", "reason second")
        self.assertTrue(replay.same_golden_content(old, new))
        self.assertTrue(replay.same_golden_content(old, new.replace("\n", "\r\n")))
        self.assertFalse(replay.same_golden_content(old, new.replace("ticks 10", "ticks 11")))
        self.assertFalse(replay.same_golden_content(old, new.replace("tick 0", "tick 1")))
        # A dump line that happens to start with "reason " is content, not provenance.
        self.assertFalse(replay.same_golden_content(old + "reason x\n", old + "reason y\n"))

    def test_doctest_without_summary(self):
        self.assertFalse(replay.parse_doctest("Segmentation fault\n").have_summary)

    def test_ds_output(self):
        checks = {c.result["demo"]: c for c in replay.parse_ds(DS_OUTPUT)}
        self.assertEqual(sorted(checks), ["/g/a.gdem", "/g/b.gdem", "/g/c.gdem", "/g/d.gdem"])
        self.assertEqual(checks["/g/a.gdem"].result["map_relit"], "1")
        self.assertTrue(any(n.startswith("NOTE") for n in checks["/g/a.gdem"].notes))
        self.assertIn("origin[0] [position]", checks["/g/b.gdem"].first)
        self.assertEqual(checks["/g/c.gdem"].result["check"], "map-changed")
        self.assertIn("geometry or entities changed", checks["/g/c.gdem"].error)
        self.assertTrue(checks["/g/d.gdem"].notes[0].startswith("SKIPPED"))

    def test_gdem_header(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "x.gdem"
            p.write_bytes(gdem_header())
            self.assertEqual(replay.read_gdem_map(p), ("ashford_gb", 0x1122334455667788))
            p.write_bytes(gdem_header(magic=0x12345678))
            with self.assertRaises(ValueError):
                replay.read_gdem_map(p)
            p.write_bytes(gdem_header(version=2))
            with self.assertRaises(ValueError):
                replay.read_gdem_map(p)
            p.write_bytes(b"GDEM")
            with self.assertRaises(ValueError):
                replay.read_gdem_map(p)

    def test_committed_content_demos_name_their_maps(self):
        names = {n: m for n, m, _, _ in replay.CONTENT_DEMOS}
        for demo, cp in replay.content_specs():
            self.assertTrue(cp.is_file(), cp)
            self.assertEqual(replay.read_gdem_map(demo)[0], names[demo.stem])
            header = replay.checkpoint_header(cp)
            self.assertEqual(header["interval"], str(replay.CONTENT_INTERVAL))
            self.assertTrue(header["final_hash"].startswith("0x"))

    def test_checkpoint_header(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "x.checkpoints"
            p.write_text("replay-checkpoints 1\n# c\ndemo x.gdem\nreason a b c\nstatedump 1\ntick 0\nend\n")
            h = replay.checkpoint_header(p)
            self.assertEqual(h["reason"], "a b c")
            self.assertNotIn("tick", h)
            self.assertEqual(replay.checkpoint_header(Path(d) / "missing"), {})


def run_main(argv: list[str]) -> tuple[int, str, str]:
    out, err = io.StringIO(), io.StringIO()
    with redirect_stdout(out), redirect_stderr(err):
        code = replay.main(argv)
    return code, out.getvalue(), err.getvalue()


class ArgumentTests(unittest.TestCase):
    def test_usage_errors(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(run_main([])[0], 2)
            self.assertEqual(run_main(["--build", str(Path(d) / "nope")])[0], 2)
            self.assertEqual(run_main(["--build", d, "--update"])[0], 2)
            self.assertEqual(run_main(["--build", d, "--update", "--reason", "short"])[0], 2)
            self.assertEqual(run_main(["--build", d, "--update", "--reason", 'has "quotes" in it'])[0], 2)
            self.assertEqual(run_main(["--build", d, "--reason", "a reason without update"])[0], 2)
            self.assertEqual(run_main(["--build", d, "--only", "everything"])[0], 2)
            self.assertEqual(run_main(["--help"])[0], 0)


@unittest.skipIf(os.name == "nt", "fake executables use a #! line")
class FlowTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        self.build = root / "build"
        (self.build / "bin").mkdir(parents=True)
        self.base = root / "base"
        (self.base / "maps").mkdir(parents=True)
        for _, map_name, _, _ in replay.CONTENT_DEMOS:
            (self.base / "maps" / f"{map_name}.gbsp").write_bytes(b"fake")
        for name, text in (("grim_tests_replay", FAKE_TESTS), ("spellstrike_ds", FAKE_DS)):
            exe = self.build / "bin" / name
            exe.write_text(text.replace("{python}", sys.executable))
            exe.chmod(0o755)
        outputs = {"PASS": DOCTEST_PASS, "FAIL": DOCTEST_FAIL}
        self.env_backup = dict(os.environ)
        for mode, text in outputs.items():
            p = root / f"tests_{mode}.txt"
            p.write_text(text)
            os.environ[f"FAKE_TESTS_OUTPUT_{mode}"] = str(p)
        os.environ["FAKE_TESTS_MODE"] = "pass"
        os.environ["FAKE_DS_MODE"] = "pass"
        self.json = root / "out.json"

    def tearDown(self):
        os.environ.clear()
        os.environ.update(self.env_backup)
        self.tmp.cleanup()

    def report(self) -> dict:
        return json.loads(self.json.read_text())

    def test_all_pass(self):
        code, out, _ = run_main(["--build", str(self.build), "--base", str(self.base), "--json", str(self.json)])
        self.assertEqual(code, 0, out)
        self.assertIn("replay: OK (ctest 2/2 scenarios passed", out)
        doc = self.report()
        self.assertTrue(doc["ok"])
        self.assertEqual(set(doc), {"tool", "ok", "summary", "duration_s", "counts", "findings", "skipped"})
        self.assertEqual(doc["tool"], "replay")
        self.assertEqual(doc["counts"]["content_passed"], len(replay.content_specs()))
        self.assertEqual(doc["counts"]["hash_mismatch_ticks"], 12)
        infos = [f for f in doc["findings"] if f["check"] == "hash-informational"]
        self.assertEqual(len(infos), 1)
        self.assertEqual(infos[0]["severity"], "info")
        notes = [f for f in doc["findings"] if f["check"] == "replay-note"]
        self.assertEqual(len(notes), 1)
        self.assertEqual(notes[0]["severity"], "info")
        self.assertEqual(notes[0]["file"], "tests/golden/replay/spells.checkpoints")
        self.assertEqual(doc["skipped"], [])

    def test_ctest_failure_is_reported_with_location(self):
        os.environ["FAKE_TESTS_MODE"] = "fail"
        code, out, _ = run_main(["--build", str(self.build), "--base", str(self.base), "--only", "ctest",
                                 "--json", str(self.json)])
        self.assertEqual(code, 1)
        self.assertIn("/src/tests/unit/replay/replay_golden_test.cpp:182: [ctest-replay]", out)
        self.assertIn("replay: FAIL", out)
        errors = [f for f in self.report()["findings"] if f["severity"] == "error"]
        self.assertEqual(len(errors), 1)
        self.assertIn("grim_tests_replay", errors[0]["repro"])

    def test_content_failure_names_first_difference(self):
        os.environ["FAKE_DS_MODE"] = "fail"
        code, out, _ = run_main(["--build", str(self.build), "--base", str(self.base), "--only", "content",
                                 "--json", str(self.json)])
        self.assertEqual(code, 1)
        errors = [f for f in self.report()["findings"] if f["check"] == "content-checkpoints"]
        self.assertEqual(len(errors), len(replay.content_specs()))
        self.assertIn("first difference: tick 64: pmove 0 origin[2]", errors[0]["message"])
        self.assertIn("+replay_check", errors[0]["repro"])

    def test_content_server_failing_after_passing_checks_is_a_failure(self):
        os.environ["FAKE_DS_MODE"] = "leak"
        code, out, _ = run_main(["--build", str(self.build), "--base", str(self.base), "--only", "content",
                                 "--json", str(self.json)])
        self.assertEqual(code, 1, out)
        errors = [f for f in self.report()["findings"] if f["severity"] == "error"]
        self.assertEqual([f["check"] for f in errors], ["content-run"])
        self.assertIn("exited with 23", errors[0]["message"])

    def test_missing_maps_and_binaries_are_skipped_not_passed(self):
        empty_base = Path(self.tmp.name) / "empty"
        empty_base.mkdir()
        code, out, _ = run_main(["--build", str(self.build), "--base", str(empty_base), "--only", "content",
                                 "--json", str(self.json)])
        self.assertEqual(code, 0)
        doc = self.report()
        self.assertEqual(len(doc["skipped"]), len(replay.content_specs()))
        self.assertIn("is not compiled", doc["skipped"][0]["reason"])
        self.assertEqual(doc["counts"].get("content_passed", 0), 0)
        self.assertIn("nothing ran", doc["summary"])
        (self.build / "bin" / "grim_tests_replay").unlink()
        code, out, _ = run_main(["--build", str(self.build), "--only", "ctest", "--json", str(self.json)])
        self.assertEqual(code, 0)
        self.assertIn("not built", self.report()["skipped"][0]["reason"])

    def test_tests_crashing_is_a_failure(self):
        exe = self.build / "bin" / "grim_tests_replay"
        exe.write_text(f"#!{sys.executable}\nimport sys\nprint('Segmentation fault')\nsys.exit(139)\n")
        code, out, _ = run_main(["--build", str(self.build), "--only", "ctest"])
        self.assertEqual(code, 1)
        self.assertIn("[ctest-run]", out)


if __name__ == "__main__":
    unittest.main()
