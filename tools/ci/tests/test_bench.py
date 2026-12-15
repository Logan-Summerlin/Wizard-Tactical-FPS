#!/usr/bin/env python3
"""Unit tests for tools/ci/bench.py: build-type refusal (exit 2 unless
--force), merging of --repeat runs (per-benchmark minimum of medians, run
spread), the baseline comparison (threshold + noise, per-benchmark
overrides, --informational, machine mismatch, missing / new benchmarks),
--update-baseline keeping thresholds, and the output contract. The
benchmark executables are fake Python scripts (POSIX only), so no build is
needed.

Usage:
    python3 tools/ci/tests/test_bench.py      (or: python3 -m unittest discover -s tools/ci/tests)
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

import bench  # noqa: E402  (path set up above)

FAKE_EXE = textwrap.dedent("""\
    #!{python}
    # Fake grim_bench: medians from $FAKE_BENCH (JSON name -> ns), scaled per run by
    # $FAKE_BENCH_SCALES (comma list, one per call, counter in $FAKE_BENCH_COUNTER file).
    import json, os, sys
    args = sys.argv[1:]
    out = args[args.index("--json") + 1]
    meds = json.loads(os.environ.get("FAKE_BENCH", "{{}}"))
    scales = [float(x) for x in os.environ.get("FAKE_BENCH_SCALES", "1").split(",")]
    counter = os.environ.get("FAKE_BENCH_COUNTER")
    k = 0
    if counter:
        k = int(open(counter).read() or 0) if os.path.exists(counter) else 0
        open(counter, "w").write(str(k + 1))
    scale = scales[min(k, len(scales) - 1)]
    ctx = json.loads(os.environ.get("FAKE_BENCH_CONTEXT", "{{}}"))
    context = {{"cpu_model": "Fake CPU", "compiler": "gcc", "compiler_version": "13.3.0",
               "build_type": "Release", "sanitized": False, "coverage": False, "fuzz": False,
               "ndebug": True, "loadavg_1m_before": 0.5, "loadavg_1m_after": 0.7}}
    context.update(ctx)
    benches = []
    for name, ns in meds.items():
        if ns == "error":
            benches.append({{"name": name, "workload": "w", "error": "boom"}})
            continue
        if ns == "skip":
            benches.append({{"name": name, "workload": "w", "skipped": "no content"}})
            continue
        m = ns * scale
        cv = float(os.environ.get("FAKE_BENCH_CV", "0.01"))
        benches.append({{"name": name, "workload": "w", "iterations": 100, "samples": 15,
                        "ns_per_op": {{"median": m, "mean": m, "p95": m * 1.02, "p99": m * 1.03,
                                      "min": m * 0.99, "max": m * 1.04, "stddev": m * cv, "cv": cv}},
                        "engine_allocs_per_op": 0, "new_allocs_per_op": 0}})
    json.dump({{"schema": "grim-bench-1", "context": context, "benchmarks": benches}}, open(out, "w"))
    sys.exit(1 if any("error" in b for b in benches) else 0)
    """)


def run_main(argv: list[str], env: dict[str, str] | None = None) -> tuple[int, str]:
    old = dict(os.environ)
    if env:
        os.environ.update(env)
    out, err = io.StringIO(), io.StringIO()
    try:
        with redirect_stdout(out), redirect_stderr(err):
            code = bench.main(argv)
    finally:
        os.environ.clear()
        os.environ.update(old)
    return code, out.getvalue() + err.getvalue()


@unittest.skipIf(os.name == "nt", "fake benchmark executables are POSIX scripts")
class BenchTool(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)
        self.build = self.dir / "build"
        (self.build / "bin").mkdir(parents=True)
        self.write_cache("Release")
        for exe in ("grim_bench", "grim_client_bench"):
            p = self.build / "bin" / exe
            p.write_text(FAKE_EXE.format(python=sys.executable))
            p.chmod(0o755)

    def tearDown(self):
        self.tmp.cleanup()

    def write_cache(self, build_type: str, **extra: str) -> None:
        lines = [f"CMAKE_BUILD_TYPE:STRING={build_type}", "GRIM_BUILD_CLIENT:BOOL=ON"]
        lines += [f"{k}:STRING={v}" for k, v in extra.items()]
        (self.build / "CMakeCache.txt").write_text("\n".join(lines) + "\n")

    def bench(self, extra: list[str], meds: dict, **env: str) -> tuple[int, str, dict, dict | None]:
        out = self.dir / "results.json"
        rep = self.dir / "report.json"
        e = {"FAKE_BENCH": json.dumps(meds)} | env
        code, text = run_main(["--build", str(self.build), "--exe", "grim_bench", "--out", str(out),
                               "--json", str(rep)] + extra, e)
        res = json.loads(out.read_text()) if out.is_file() else None
        return code, text, json.loads(rep.read_text()), res

    # -- build refusal ---------------------------------------------------------
    def test_refuses_debug_sanitizer_coverage_fuzz_builds(self):
        for bt, extra in (("Debug", {}), ("RelWithDebInfo", {"GRIM_SANITIZE": "address,undefined"}),
                          ("Debug", {"GRIM_COVERAGE": "ON"}), ("RelWithDebInfo", {"GRIM_FUZZ": "ON"}),
                          ("", {})):
            self.write_cache(bt, **extra)
            code, text, rep, _ = self.bench([], {"a/x": 10.0})
            self.assertEqual(code, 2, (bt, extra, text))
            self.assertFalse(rep["ok"])
            self.assertIn("refusing", text)

    def test_force_runs_and_marks_results(self):
        self.write_cache("Debug")
        code, _, rep, res = self.bench(["--force"], {"a/x": 10.0})
        self.assertEqual(code, 0)
        self.assertTrue(res["forced"])

    def test_executable_reporting_a_sanitizer_build_is_refused(self):
        code, text, _, _ = self.bench([], {"a/x": 10.0}, FAKE_BENCH_CONTEXT=json.dumps({"sanitized": True}))
        self.assertEqual(code, 2)
        self.assertIn("sanitizer", text)

    def test_missing_build_dir_and_executables_exit_2(self):
        code, _ = run_main(["--build", str(self.dir / "nope")])
        self.assertEqual(code, 2)
        for exe in ("grim_bench", "grim_client_bench"):
            (self.build / "bin" / exe).unlink()
        code, text = run_main(["--build", str(self.build), "--out", str(self.dir / "r.json")])
        self.assertEqual(code, 2)
        self.assertIn("no benchmark executable", text)

    def test_usage_errors_exit_2(self):
        self.assertEqual(run_main(["--build", str(self.build), "--repeat", "0"])[0], 2)
        self.assertEqual(run_main(["--build", str(self.build), "--filter", "("])[0], 2)
        self.assertEqual(run_main(["--bogus"])[0], 2)

    # -- running / merging -------------------------------------------------------
    def test_repeat_keeps_minimum_median_and_spread(self):
        counter = self.dir / "counter"
        code, _, rep, res = self.bench(["--repeat", "3"], {"a/x": 100.0},
                                       FAKE_BENCH_SCALES="1.2,1.0,1.1", FAKE_BENCH_COUNTER=str(counter))
        self.assertEqual(code, 0)
        b = res["benchmarks"]["a/x"]
        self.assertAlmostEqual(b["median_ns"], 100.0)
        self.assertEqual(b["runs"], 3)
        for got, want in zip(sorted(b["medians_ns"]), [100.0, 110.0, 120.0]):
            self.assertAlmostEqual(got, want)
        self.assertAlmostEqual(b["run_spread"], 0.2)
        self.assertEqual(res["schema"], bench.RESULTS_SCHEMA)
        self.assertEqual(res["machine"]["cpu_model"], "Fake CPU")
        self.assertEqual(res["repeat"], 3)

    def test_benchmark_errors_fail_and_skips_are_listed(self):
        code, text, rep, res = self.bench([], {"a/x": 10.0, "a/broken": "error", "a/skip": "skip"})
        self.assertEqual(code, 1)
        self.assertIn("a/broken", res["errors"])
        self.assertIn("a/skip", res["skipped"])
        self.assertTrue(any(s["what"] == "a/skip" for s in rep["skipped"]))
        self.assertTrue(any(f["check"] == "bench-error" and f["severity"] == "error" for f in rep["findings"]))

    def test_informational_never_fails_on_benchmark_errors(self):
        code, _, rep, _ = self.bench(["--informational"], {"a/x": 10.0, "a/broken": "error"})
        self.assertEqual(code, 0)
        self.assertTrue(rep["ok"])

    # -- comparison ----------------------------------------------------------------
    def make_baseline(self, meds: dict, cv: float = 0.01, **extra) -> Path:
        code, _, _, res = self.bench([], meds, FAKE_BENCH_CV=str(cv))
        self.assertEqual(code, 0)
        res.update(extra)
        p = self.dir / "baseline.json"
        p.write_text(json.dumps(res))
        return p

    def test_regression_beyond_threshold_plus_noise_fails(self):
        base = self.make_baseline({"a/fast": 100.0, "a/same": 50.0})
        code, text, rep, _ = self.bench(["--compare", str(base)], {"a/fast": 130.0, "a/same": 51.0})
        self.assertEqual(code, 1, text)
        regs = [f for f in rep["findings"] if f["check"] == "bench-regression"]
        self.assertEqual(len(regs), 1)
        self.assertIn("a/fast", regs[0]["message"])
        self.assertEqual(regs[0]["severity"], "error")
        self.assertIn("--compare", regs[0]["repro"])
        self.assertEqual(rep["counts"]["regressions"], 1)
        self.assertTrue(text.strip().splitlines()[-1].startswith("bench: FAIL ("))

    def test_change_inside_noise_is_not_a_regression(self):
        base = self.make_baseline({"a/x": 100.0}, cv=0.08)
        # 15% slower, threshold 10%, noise sqrt(0.08^2 + 0.08^2) = 11.3% -> limit 21.3%.
        code, text, rep, _ = self.bench(["--compare", str(base)], {"a/x": 115.0}, FAKE_BENCH_CV="0.08")
        self.assertEqual(code, 0, text)
        self.assertEqual(rep["counts"]["regressions"], 0)

    def test_per_benchmark_threshold_override_and_cli_default(self):
        base = self.make_baseline({"a/x": 100.0, "a/y": 100.0}, thresholds_pct={"a/x": 50})
        code, _, rep, _ = self.bench(["--compare", str(base)], {"a/x": 130.0, "a/y": 130.0})
        regs = {f["message"].split(":")[0] for f in rep["findings"] if f["check"] == "bench-regression"}
        self.assertEqual(regs, {"a/y"})
        self.assertEqual(code, 1)
        code, _, rep, _ = self.bench(["--compare", str(base), "--threshold", "40"], {"a/x": 130.0, "a/y": 130.0})
        self.assertEqual(code, 0)

    def test_informational_turns_regressions_into_warnings(self):
        base = self.make_baseline({"a/x": 100.0})
        code, text, rep, _ = self.bench(["--compare", str(base), "--informational"], {"a/x": 200.0})
        self.assertEqual(code, 0)
        self.assertTrue(rep["ok"])
        regs = [f for f in rep["findings"] if f["check"] == "bench-regression"]
        self.assertEqual(regs[0]["severity"], "warning")

    def test_improvement_missing_new_and_machine_mismatch(self):
        base = self.make_baseline({"a/x": 100.0, "a/gone": 10.0})
        code, _, rep, _ = self.bench(["--compare", str(base)], {"a/x": 50.0, "a/new": 5.0},
                                     FAKE_BENCH_CONTEXT=json.dumps({"cpu_model": "Other CPU"}))
        checks = {f["check"]: f for f in rep["findings"]}
        self.assertEqual(code, 0)
        self.assertEqual(checks["bench-improvement"]["severity"], "info")
        self.assertEqual(checks["bench-missing"]["severity"], "warning")
        self.assertEqual(checks["bench-new"]["severity"], "info")
        self.assertIn("CPU model", checks["bench-baseline-mismatch"]["message"])

    def test_filtered_out_benchmarks_are_not_missing(self):
        base = self.make_baseline({"a/x": 100.0, "b/y": 10.0})
        code, _, rep, _ = self.bench(["--compare", str(base), "--filter", "^a/"], {"a/x": 100.0})
        self.assertFalse(any(f["check"] == "bench-missing" for f in rep["findings"]))

    def test_bad_baseline_is_an_infrastructure_error(self):
        bad = self.dir / "bad.json"
        bad.write_text("{\"schema\": \"other\"}")
        code, _, rep, _ = self.bench(["--compare", str(bad)], {"a/x": 1.0})
        self.assertEqual(code, 2)

    def test_update_baseline_keeps_thresholds_and_notes(self):
        bp = self.dir / "dev.json"
        bp.write_text(json.dumps({"schema": bench.RESULTS_SCHEMA, "benchmarks": {}, "thresholds_pct": {"a/x": 25},
                                  "default_threshold_pct": 12, "notes": "lab rig 3"}))
        code, _, _, _ = self.bench(["--update-baseline", str(bp)], {"a/x": 7.0})
        self.assertEqual(code, 0)
        doc = json.loads(bp.read_text())
        self.assertEqual(doc["thresholds_pct"], {"a/x": 25})
        self.assertEqual(doc["default_threshold_pct"], 12)
        self.assertEqual(doc["notes"], "lab rig 3")
        self.assertAlmostEqual(doc["benchmarks"]["a/x"]["median_ns"], 7.0)

    def test_output_contract(self):
        code, text, rep, _ = self.bench([], {"a/x": 10.0})
        self.assertEqual(set(rep), {"tool", "ok", "summary", "duration_s", "counts", "findings", "skipped"})
        self.assertEqual(rep["tool"], "bench")
        for f in rep["findings"]:
            self.assertEqual(set(f), {"severity", "subsystem", "file", "line", "check", "message", "expected",
                                      "actual", "repro"})
        self.assertRegex(text.strip().splitlines()[-1], r"^bench: OK \(.*\)$")


class BenchHelpers(unittest.TestCase):
    def test_build_refusal(self):
        self.assertIsNone(bench.build_refusal({"CMAKE_BUILD_TYPE": "Release"}, None))
        self.assertIsNone(bench.build_refusal({"CMAKE_BUILD_TYPE": "RelWithDebInfo", "GRIM_SANITIZE": ""}, None))
        self.assertIsNotNone(bench.build_refusal({"CMAKE_BUILD_TYPE": "Debug"}, None))
        self.assertIsNotNone(bench.build_refusal({"CMAKE_BUILD_TYPE": "Release", "GRIM_COVERAGE": "ON"}, None))
        multi = {"CMAKE_CONFIGURATION_TYPES": "Debug;Release"}
        self.assertIsNone(bench.build_refusal(multi, "Release"))
        self.assertIsNotNone(bench.build_refusal(multi, "Debug"))

    def test_noise_uses_the_larger_of_cv_and_spread(self):
        self.assertAlmostEqual(bench.noise_of({"cv": 0.02, "run_spread": 0.05}), 0.05)
        self.assertAlmostEqual(bench.noise_of({"cv": 0.02, "cv_max": 0.04, "run_spread": 0.01}), 0.04)

    def test_bench_sources_point_at_the_registration(self):
        src = bench.bench_sources()
        if not src:
            self.skipTest("no tests/bench sources in this tree")
        for name, (path, line) in src.items():
            text = (bench.ROOT / path).read_text().splitlines()[line - 1]
            self.assertIn(f'"{name}"', text)


if __name__ == "__main__":
    unittest.main()
