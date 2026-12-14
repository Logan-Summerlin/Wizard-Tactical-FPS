#!/usr/bin/env python3
"""Unit tests for tools/ci/fuzz.py: argument handling and exit codes, target
discovery, libFuzzer output parsing, crash attribution (first first-party
stack frame), and the replay / fuzz flows against fake fuzz binaries (no
build needed; the fake binaries are Python scripts, POSIX only).

Usage:
    python3 tools/ci/tests/test_fuzz.py      (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import io
import json
import os
import sys
import tempfile
import textwrap
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import fuzz  # noqa: E402  (path set up above)

LIBFUZZER_OK = textwrap.dedent("""\
    INFO: Running with entropic power schedule (0xFF, 100).
    INFO: Seed: 1234
    #2	INITED cov: 292 ft: 984 corp: 13/30Kb exec/s: 0 rss: 33Mb
    #57	NEW    cov: 301 ft: 1001 corp: 14/31Kb lim: 6573 exec/s: 0 rss: 35Mb L: 12/12 MS: 1 ChangeBit-
    #4096	pulse  cov: 350 ft: 1800 corp: 200/90Kb lim: 6573 exec/s: 2048 rss: 100Mb
    #341263	DONE   cov: 392 ft: 2237 corp: 529/682Kb lim: 6573 exec/s: 5689 rss: 413Mb
    Done 341263 runs in 61 second(s)
    stat::number_of_executed_units: 341263
    stat::average_exec_per_sec:     5594
    stat::new_units_added:          2200
    stat::slowest_unit_time_sec:    0
    stat::peak_rss_mb:              413
    """)

CRASH_TEXT = textwrap.dedent("""\
    #42	NEW    cov: 138 ft: 351 corp: 23/10966b lim: 814 exec/s: 0 rss: 35Mb L: 61/814 MS: 1 EraseBytes-
    /src/engine/core/bitstream.cpp:244:35: runtime error: null pointer passed as argument 1, which is declared to never be null
    /usr/include/string.h:90:51: note: nonnull attribute specified here
        #0 0x558f3d94380a in grim::ByteReader::read_cstring() /src/engine/core/bitstream.cpp:244:23
        #1 0x558f3d93e4c4 in (anonymous namespace)::phase_byte_reader(unsigned char const*) /src/tests/fuzz/bitstream_fuzz.cpp:145:46
        #2 0x558f3d93e4c4 in LLVMFuzzerTestOneInput /src/tests/fuzz/bitstream_fuzz.cpp:289:5
    SUMMARY: UndefinedBehaviorSanitizer: undefined-behavior /src/engine/core/bitstream.cpp:244:35
    MS: 1 ChangeBit-; base unit: 0
    artifact_prefix='/b/fuzz/crashes/bitstream/'; Test unit written to /b/fuzz/crashes/bitstream/crash-abc
    """)

ASAN_THIRD_PARTY = textwrap.dedent("""\
    ==1==ERROR: AddressSanitizer: heap-buffer-overflow on address 0x602 at pc 0x55 bp 0x7f sp 0x7f
    READ of size 1 at 0x602 thread T0
        #0 0x55 in stbi__parse_png_file /src/third_party/stb/stb_image.h:5000:3
        #1 0x55 in grim::image_decode_rgba8(void const*, unsigned long) /src/engine/render/texture_codec.cpp:390:22
        #2 0x55 in LLVMFuzzerTestOneInput /src/tests/fuzz/image_fuzz.cpp:30:5
    SUMMARY: AddressSanitizer: heap-buffer-overflow /src/third_party/stb/stb_image.h:5000:3 in stbi__parse_png_file
    """)

# A fake grim_fuzz_<name>: behaves like libFuzzer or the replay driver depending on argv.
FAKE_BINARY = """#!{python}
import os, sys
mode = os.environ.get("FAKE_FUZZ_MODE", "ok")
args = sys.argv[1:]
prefix = next((a.split("=", 1)[1] for a in args if a.startswith("-artifact_prefix=")), "")
if mode == "crash" and prefix:
    path = prefix + "crash-deadbeef"
    open(path, "wb").write(b"boom")
    sys.stderr.write("#2\\tINITED cov: 10 ft: 20 corp: 1/1b exec/s: 0 rss: 30Mb\\n")
    sys.stderr.write("==1==ERROR: AddressSanitizer: heap-buffer-overflow on address 0x1\\n")
    sys.stderr.write("    #0 0x1 in grim::BspMap::load() {root}/engine/bsp/bsp_map.cpp:77:5\\n")
    sys.stderr.write("SUMMARY: AddressSanitizer: heap-buffer-overflow {root}/engine/bsp/bsp_map.cpp:77:5 in load\\n")
    sys.stderr.write("Test unit written to " + path + "\\n")
    sys.exit(1)
if mode == "replay_fail" and "-max_total_time" not in " ".join(args):
    sys.stderr.write("{root}/engine/core/gdf.cpp:12:3: runtime error: shift exponent 40 is too large\\n")
    sys.stderr.write("    #0 0x1 in grim::gdf_parse() {root}/engine/core/gdf.cpp:12:3\\n")
    sys.exit(1)
sys.stderr.write(open(os.environ["FAKE_FUZZ_LOG"]).read() if os.environ.get("FAKE_FUZZ_LOG") else "")
print("ran", " ".join(args))
sys.exit(0)
"""


def make_build(tmp: Path, targets: list[str], fuzz_on: bool) -> Path:
    build = tmp / "build"
    (build / "bin").mkdir(parents=True)
    (build / "CMakeCache.txt").write_text(f"GRIM_FUZZ:BOOL={'ON' if fuzz_on else 'OFF'}\nOTHER:STRING=x\n")
    for t in targets:
        exe = build / "bin" / f"grim_fuzz_{t}"
        exe.write_text(FAKE_BINARY.replace("{python}", sys.executable).replace("{root}", str(fuzz.ROOT)))
        exe.chmod(0o755)
    return build


def run_main(argv: list[str]) -> tuple[int, str, str]:
    out, err = io.StringIO(), io.StringIO()
    with redirect_stdout(out), redirect_stderr(err):
        rc = fuzz.main(argv)
    return rc, out.getvalue(), err.getvalue()


class ParsingTests(unittest.TestCase):
    def test_stats_from_final_output(self):
        st = fuzz.parse_libfuzzer_output(LIBFUZZER_OK)
        self.assertEqual((st.cov_start, st.ft_start), (292, 984))
        self.assertEqual((st.cov_end, st.ft_end), (392, 2237))
        self.assertEqual(st.corpus_end, 529)
        self.assertEqual(st.execs, 341263)
        self.assertEqual(st.exec_per_sec, 5594)
        self.assertEqual(st.peak_rss_mb, 413)

    def test_stats_of_empty_output_are_zero(self):
        st = fuzz.parse_libfuzzer_output("")
        self.assertEqual((st.execs, st.cov_start, st.cov_end), (0, 0, 0))

    def test_artifacts_and_summary(self):
        self.assertEqual(fuzz.artifacts_in_output(CRASH_TEXT), [Path("/b/fuzz/crashes/bitstream/crash-abc")])
        self.assertIn("UndefinedBehaviorSanitizer", fuzz.sanitizer_summary(CRASH_TEXT))
        self.assertEqual(fuzz.sanitizer_summary("nothing here"), "")

    def test_first_party_frame_skips_harness_and_third_party(self):
        f, line, func = fuzz.first_party_frame(CRASH_TEXT, root=Path("/src"))
        self.assertEqual((f, line), ("engine/core/bitstream.cpp", 244))
        self.assertIn("read_cstring", func)
        f, line, _ = fuzz.first_party_frame(ASAN_THIRD_PARTY, root=Path("/src"))
        self.assertEqual((f, line), ("engine/render/texture_codec.cpp", 390))
        self.assertEqual(fuzz.first_party_frame("no frames", root=Path("/src")), (None, None, None))

    def test_artifact_kind(self):
        self.assertEqual(fuzz.artifact_kind(Path("x/leak-12")), "leak")
        self.assertEqual(fuzz.artifact_kind(Path("timeout-1")), "timeout")
        self.assertEqual(fuzz.artifact_kind(Path("oom-1")), "oom")
        self.assertEqual(fuzz.artifact_kind(Path("weird")), "crash")


class MergeTests(unittest.TestCase):
    def test_parse_control_file(self):
        text = "3\n0\n/c/seed_a\n/w/b\n/w/c\nSTARTED 0 10\nFT 0 1 2 3\nCOV 0 1 2\nSTARTED 1 4\nFT 1 3 4\n" \
               "COV 1 4\nSTARTED 2 100\n"
        paths, sizes, feats = fuzz.parse_control_file(text)
        self.assertEqual(paths, ["/c/seed_a", "/w/b", "/w/c"])
        self.assertEqual(sizes, {0: 10, 1: 4, 2: 100})
        self.assertEqual(feats, {0: {1, 2, 3}, 1: {3, 4}})  # input 2 crashed: no features

    def test_greedy_prefers_features_per_byte_within_budget(self):
        cands = {
            "big": (1000, {1, 2, 3, 4, 5, 6}),
            "small1": (10, {1, 2}),
            "small2": (10, {3}),
            "dup": (6, {1}),
            "huge": (5000, {7}),
        }
        covered = {9}
        chosen = fuzz.greedy_select(cands, covered, budget=1100)
        self.assertEqual(chosen[:2], ["small1", "small2"])  # best ratio first; "dup" adds nothing afterwards
        self.assertIn("big", chosen)
        self.assertNotIn("huge", chosen)  # does not fit
        self.assertNotIn("dup", chosen)
        self.assertEqual(covered, {1, 2, 3, 4, 5, 6, 9})
        self.assertLessEqual(sum(cands[c][0] for c in chosen), 1100)

    def test_greedy_is_deterministic_and_respects_zero_budget(self):
        cands = {"b": (10, {1}), "a": (10, {1})}
        self.assertEqual(fuzz.greedy_select(dict(cands), set(), 100), ["a"])
        self.assertEqual(fuzz.greedy_select(dict(cands), set(), 0), [])

    def test_budgets_fit_the_corpus_limit(self):
        targets = fuzz.source_targets()
        total = sum(fuzz.CORPUS_BUDGET.get(t, fuzz.DEFAULT_CORPUS_BUDGET) for t in targets)
        self.assertLess(total, 3 * 1024 * 1024)


class ArgumentTests(unittest.TestCase):
    def test_parse_targets(self):
        known = ["gdf", "gbsp", "net"]
        self.assertEqual(fuzz.parse_targets("gbsp, gdf,gbsp,", known), ["gbsp", "gdf"])
        with self.assertRaises(ValueError):
            fuzz.parse_targets("gdf,nope", known)

    def test_source_targets_match_the_tree(self):
        targets = fuzz.source_targets()
        self.assertIn("gdf", targets)
        self.assertEqual(targets, sorted(targets))
        for t in targets:
            self.assertTrue((fuzz.FUZZ_DIR / f"{t}_fuzz.cpp").is_file())
            self.assertIn(t, fuzz.MAX_LEN, f"{t} needs a max_len entry")

    def test_list(self):
        rc, out, _ = run_main(["--list"])
        self.assertEqual(rc, 0)
        self.assertIn("gdf  max_len=", out)

    def test_usage_errors_exit_2(self):
        with tempfile.TemporaryDirectory() as tmp:
            build = make_build(Path(tmp), ["gdf"], fuzz_on=True)
            cases = [
                [],                                                        # --build missing
                ["--build", str(Path(tmp) / "missing")],                   # no such dir
                ["--build", str(build), "--jobs", "0"],
                ["--build", str(build), "--seconds", "-1"],
                ["--build", str(build), "--targets", "nope"],              # unknown target
                ["--build", str(build), "--targets", "gbsp"],              # known but not built
                ["--build", str(build), "--update-corpus"],                # needs --merge
                ["--build", str(build), "--replay", "--merge"],
                ["--bogus-flag"],
            ]
            for argv in cases:
                rc, _, _ = run_main(argv)
                self.assertEqual(rc, 2, argv)

    def test_fuzzing_needs_a_libfuzzer_build(self):
        with tempfile.TemporaryDirectory() as tmp:
            build = make_build(Path(tmp), ["gdf"], fuzz_on=False)
            rc, out, err = run_main(["--build", str(build), "--targets", "gdf", "--seconds", "1"])
            self.assertEqual(rc, 2)
            self.assertIn("not a GRIM_FUZZ=ON build", err)
            self.assertIn("fuzz: FAIL", out)

    def test_usage_error_writes_json(self):
        with tempfile.TemporaryDirectory() as tmp:
            out_json = Path(tmp) / "r.json"
            rc, _, _ = run_main(["--build", str(Path(tmp) / "missing"), "--json", str(out_json)])
            self.assertEqual(rc, 2)
            doc = json.loads(out_json.read_text())
            self.assertFalse(doc["ok"])

    def test_commands(self):
        b = Path("/b/bin/grim_fuzz_gdf")
        self.assertEqual(fuzz.replay_command(b, "gdf", True), [str(b), "-runs=0", "corpus/gdf", "regressions/gdf"])
        self.assertEqual(fuzz.replay_command(b, "gdf", False), [str(b), "corpus/gdf", "regressions/gdf"])
        # A failing libFuzzer replay must write its artifact into the build, never into tests/fuzz.
        art = Path("/b/fuzz/crashes/gdf")
        self.assertEqual(fuzz.replay_command(b, "gdf", True, art),
                         [str(b), "-runs=0", f"-artifact_prefix={art}{os.sep}", "corpus/gdf", "regressions/gdf"])
        self.assertEqual(fuzz.replay_command(b, "gdf", False, art), [str(b), "corpus/gdf", "regressions/gdf"])
        cmd = fuzz.fuzz_command(b, "gdf", Path("/w"), Path("/c"), 30, 2048, 5)
        self.assertIn("-max_total_time=30", cmd)
        self.assertIn(f"-max_len={fuzz.MAX_LEN['gdf']}", cmd)
        self.assertIn("-rss_limit_mb=2048", cmd)
        self.assertTrue(any(c.startswith("-artifact_prefix=/c") for c in cmd))
        self.assertEqual(cmd[-3], "/w")  # scratch corpus first: libFuzzer writes new inputs there only
        self.assertTrue(cmd[-2].endswith(os.path.join("corpus", "gdf")))


@unittest.skipIf(os.name != "posix", "fake fuzz binaries are Python scripts with a shebang")
class FlowTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.saved = {k: os.environ.get(k) for k in ("FAKE_FUZZ_MODE", "FAKE_FUZZ_LOG")}
        self.addCleanup(self.restore_env)

    def restore_env(self):
        for k, v in self.saved.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v

    def test_replay_ok_and_skips_unbuilt_targets(self):
        build = make_build(Path(self.tmp.name), ["gdf", "net"], fuzz_on=False)
        os.environ["FAKE_FUZZ_MODE"] = "ok"
        out_json = Path(self.tmp.name) / "r.json"
        rc, out, _ = run_main(["--build", str(build), "--replay", "--json", str(out_json)])
        self.assertEqual(rc, 0, out)
        self.assertIn("fuzz: OK (2 target(s) replayed, 0 failed)", out)
        doc = json.loads(out_json.read_text())
        self.assertTrue(doc["ok"])
        self.assertEqual(doc["counts"]["replayed"], 2)
        skipped = {s["what"] for s in doc["skipped"]}
        self.assertIn("target gbsp", skipped)  # defined in tests/fuzz, not built here: skipped, not passed
        self.assertEqual(set(doc), {"tool", "ok", "summary", "duration_s", "counts", "findings", "skipped"})

    def test_replay_failure_is_attributed(self):
        build = make_build(Path(self.tmp.name), ["gdf"], fuzz_on=False)
        os.environ["FAKE_FUZZ_MODE"] = "replay_fail"
        out_json = Path(self.tmp.name) / "r.json"
        rc, out, _ = run_main(["--build", str(build), "--replay", "--targets", "gdf", "--json", str(out_json)])
        self.assertEqual(rc, 1)
        self.assertIn("engine/core/gdf.cpp:12: [fuzz-replay]", out)
        f = json.loads(out_json.read_text())["findings"][0]
        self.assertEqual(f["subsystem"], "engine/core")
        self.assertIn("grim_fuzz_gdf", f["repro"])
        self.assertIn("corpus/gdf", f["repro"])

    def test_fuzz_stats_and_crash_saved_in_build(self):
        build = make_build(Path(self.tmp.name), ["gdf", "gbsp"], fuzz_on=True)
        log = Path(self.tmp.name) / "log.txt"
        log.write_text(LIBFUZZER_OK)
        os.environ["FAKE_FUZZ_LOG"] = str(log)
        os.environ["FAKE_FUZZ_MODE"] = "ok"
        out_json = Path(self.tmp.name) / "r.json"
        rc, out, _ = run_main(["--build", str(build), "--targets", "gdf", "--seconds", "1", "--nice", "0",
                               "--json", str(out_json)])
        self.assertEqual(rc, 0, out)
        doc = json.loads(out_json.read_text())
        self.assertEqual(doc["counts"]["exec_per_sec.gdf"], 5594)
        self.assertEqual(doc["counts"]["cov_end.gdf"], 392)
        self.assertEqual(doc["counts"]["execs_total"], 341263)
        self.assertTrue(all(f["severity"] == "info" for f in doc["findings"]))
        self.assertTrue((build / "fuzz" / "logs" / "gdf.log").is_file())

        os.environ["FAKE_FUZZ_MODE"] = "crash"
        os.environ.pop("FAKE_FUZZ_LOG")
        rc, out, _ = run_main(["--build", str(build), "--targets", "gbsp", "--seconds", "1", "--nice", "0",
                               "--json", str(out_json)])
        self.assertEqual(rc, 1)
        crash = build / "fuzz" / "crashes" / "gbsp" / "crash-deadbeef"
        self.assertTrue(crash.is_file())  # under the build, never in the repository
        self.assertIn("engine/bsp/bsp_map.cpp:77: [fuzz-crash]", out)
        errors = [f for f in json.loads(out_json.read_text())["findings"] if f["severity"] == "error"]
        self.assertEqual(len(errors), 1)
        self.assertIn(str(crash), errors[0]["repro"])
        self.assertIn(f"-artifact_prefix={crash.parent}{os.sep}repro-", errors[0]["repro"])  # not into tests/fuzz
        self.assertEqual(errors[0]["subsystem"], "engine/bsp")


if __name__ == "__main__":
    unittest.main()
