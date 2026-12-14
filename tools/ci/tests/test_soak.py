#!/usr/bin/env python3
"""Unit tests for tools/ci/soak.py: slope fits, map-visit handling, log parsing
and every threshold check of evaluate() on synthetic runs (no server needed).

Usage:
    python3 tools/ci/tests/test_soak.py            (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import random
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import soak  # noqa: E402  (path set up above)
from soak import Limits, RunData, Visit  # noqa: E402


def stats_line(**kv) -> str:
    base = dict(t=0, map="ashford_gb", ticks=320, avg_ms=0.1, p50_ms=0.1, p99_ms=0.3, max_ms=0.5, over2ms=0,
                alloc_ticks=0, alloc_ticks_total=0, run_ticks=320, run_p99_ms=0.3, run_over2ms=0, skips=0,
                heap=20000000, rss=14000000)
    base.update(kv)
    return "ds: stats: " + " ".join(f"{k}={v}" for k, v in base.items())


def healthy_run(minutes: float = 10.0, cycle_s: float = 120.0, maps=("ashford_gb", "lab_movement", "gb_box"),
                level_kib=None, slope_kib_per_min: float = 0.0, noise_kib: float = 0.0, seed: int = 1,
                heap_kib_per_visit: float = 0.0, heap_kib_per_min: float = 0.0) -> RunData:
    """A synthetic run: RSS samples every 5 s, a level per map, an optional
    linear growth and noise; stats lines every 5 s; map visits every cycle_s."""
    rng = random.Random(seed)
    level_kib = level_kib or {"ashford_gb": 14000.0, "lab_movement": 11000.0, "gb_box": 9000.0}
    total = minutes * 60.0
    run = RunData(duration_s=total, exit_code=0, log_path="soak.log")
    t = 0.0
    i = 0
    while t < total:
        end = min(t + cycle_s, total)
        run.visits.append(Visit(maps[i % len(maps)], t, end))
        t = end
        i += 1
    for k in range(int(total // 5)):
        ts = k * 5.0
        idx = next(i for i, v in enumerate(run.visits) if v.start_s <= ts < v.end_s)
        name = run.visits[idx].name
        rss = level_kib[name] + slope_kib_per_min * ts / 60.0 + rng.uniform(-noise_kib, noise_kib)
        run.rss.append((ts, rss))
        heap = 20000000 + 1024.0 * (heap_kib_per_visit * idx + heap_kib_per_min * ts / 60.0)
        line = stats_line(t=ts, map=name, rss=int(rss * 1024), run_ticks=int(ts * 64), heap=int(heap))
        run.stats.append((ts, soak.parse_stats_line(line)))
        run.lines.append((ts, line))
    return run


def checks(findings):
    return sorted({f["check"] for f in findings})


class SlopeTests(unittest.TestCase):
    def test_linear_slope_exact_line(self):
        pts = [(x, 3.0 * x + 7.0) for x in range(10)]
        self.assertAlmostEqual(soak.linear_slope(pts), 3.0)

    def test_linear_slope_degenerate(self):
        self.assertIsNone(soak.linear_slope([]))
        self.assertIsNone(soak.linear_slope([(1.0, 2.0)]))
        self.assertIsNone(soak.linear_slope([(1.0, 2.0), (1.0, 5.0)]))  # no spread in x

    def test_linear_slope_matches_reference_on_noise(self):
        rng = random.Random(7)
        pts = [(float(x), 0.5 * x + rng.gauss(0.0, 3.0)) for x in range(200)]
        # Reference: closed form via sums.
        n = len(pts)
        sx = sum(p[0] for p in pts)
        sy = sum(p[1] for p in pts)
        sxx = sum(p[0] * p[0] for p in pts)
        sxy = sum(p[0] * p[1] for p in pts)
        ref = (n * sxy - sx * sy) / (n * sxx - sx * sx)
        self.assertAlmostEqual(soak.linear_slope(pts), ref, places=9)

    def test_pooled_slope_ignores_level_changes(self):
        # Three flat segments at different levels: an ordinary fit sees a trend, the pooled fit sees none.
        segs = [[(t, 100.0) for t in range(0, 10)], [(t, 50.0) for t in range(10, 20)],
                [(t, 10.0) for t in range(20, 30)]]
        flat = [p for s in segs for p in s]
        self.assertLess(soak.linear_slope(flat), -3.0)
        self.assertAlmostEqual(soak.pooled_slope(segs), 0.0)

    def test_pooled_slope_recovers_common_growth(self):
        segs = [[(t, 1000.0 * k + 2.0 * t) for t in range(10 * k, 10 * k + 10)] for k in range(4)]
        self.assertAlmostEqual(soak.pooled_slope(segs), 2.0)

    def test_pooled_slope_skips_short_segments(self):
        self.assertIsNone(soak.pooled_slope([[(0.0, 1.0)], []]))
        self.assertAlmostEqual(soak.pooled_slope([[(0.0, 1.0)], [(0.0, 0.0), (2.0, 4.0)]]), 2.0)


class ParseTests(unittest.TestCase):
    def test_vmrss(self):
        text = "Name:\tspellstrike_ds\nVmPeak:\t  20000 kB\nVmRSS:\t   14232 kB\nThreads:\t3\n"
        self.assertEqual(soak.parse_vmrss_kib(text), 14232)
        self.assertIsNone(soak.parse_vmrss_kib("Name: x\n"))

    def test_stats_line(self):
        s = soak.parse_stats_line("ds: stats: t=30.0 map=gb_box ticks=128 p99_ms=0.210 heap=123 rss=456")
        self.assertEqual(s["map"], "gb_box")
        self.assertEqual(s["ticks"], 128.0)
        self.assertEqual(s["p99_ms"], 0.21)
        self.assertIsNone(soak.parse_stats_line("map: gb_box ready in 2.0 ms"))

    def test_split_visits_settle_and_warmup(self):
        samples = [(float(t), 1.0) for t in range(0, 100, 5)]
        visits = [Visit("a", 0.0, 50.0), Visit("b", 50.0, 100.0)]
        per = soak.split_visits(samples, visits, settle_s=10.0, from_s=20.0)
        self.assertEqual([p[0] for p in per[0][1]], [20.0, 25.0, 30.0, 35.0, 40.0, 45.0])
        self.assertEqual([p[0] for p in per[1][1]], [60.0, 65.0, 70.0, 75.0, 80.0, 85.0, 90.0, 95.0])

    def test_revisit_growth(self):
        per = [(Visit("a", 0, 10), [(1.0, 100.0), (2.0, 100.0), (3.0, 100.0)]),
               (Visit("b", 10, 20), [(11.0, 50.0), (12.0, 50.0), (13.0, 50.0)]),
               (Visit("a", 120, 130), [(121.0, 300.0), (122.0, 300.0), (123.0, 300.0)])]
        rev = soak.revisit_growth(per)
        self.assertEqual(len(rev), 1)
        self.assertEqual(rev[0]["map"], "a")
        self.assertAlmostEqual(rev[0]["delta_kib"], 200.0)
        self.assertAlmostEqual(rev[0]["kib_per_min"], 100.0)  # 200 KiB over 2 minutes


class EvaluateTests(unittest.TestCase):
    def setUp(self):
        self.lim = Limits(warmup_s=60.0, settle_s=15.0)

    def test_healthy_run_passes(self):
        run = healthy_run(noise_kib=40.0)
        findings, skipped, metrics = soak.evaluate(run, self.lim)
        self.assertEqual(findings, [])
        self.assertEqual(metrics["rss_slope_kib_per_min"] is not None, True)
        self.assertLess(abs(metrics["rss_slope_kib_per_min"]), 60.0)
        # 10 min with a 2 min cycle: every map at most twice -> no RSS revisit after the warm-up visit.
        self.assertEqual({s["what"] for s in skipped}, {"sanitizer reports", "net_clients", "rss_revisit"})
        self.assertEqual(len(metrics["rss_revisits_from_first_visit"]), 2)
        self.assertEqual(len(metrics["heap_tracked_revisits"]), 2)

    def test_long_healthy_run_gates_revisits(self):
        run = healthy_run(minutes=20.0, noise_kib=40.0)
        findings, skipped, metrics = soak.evaluate(run, self.lim)
        self.assertEqual(findings, [])
        self.assertNotIn("rss_revisit", {s["what"] for s in skipped})
        self.assertEqual({r["map"] for r in metrics["rss_revisits"]}, {"ashford_gb", "lab_movement", "gb_box"})

    def test_leak_above_limit_fails_slope_and_revisit(self):
        run = healthy_run(minutes=20.0, slope_kib_per_min=400.0, noise_kib=20.0)
        findings, _, metrics = soak.evaluate(run, self.lim)
        self.assertIn("rss_slope", checks(findings))
        self.assertIn("rss_revisit", checks(findings))
        self.assertAlmostEqual(metrics["rss_slope_kib_per_min"], 400.0, delta=25.0)

    def test_allocator_warmup_on_first_revisit_passes(self):
        # The measured glibc pattern: +2 MiB between the first and the second
        # visit of a map, then flat; the engine heap is flat.
        run = healthy_run(minutes=20.0)
        seen = {}
        visit_of = []
        for v in run.visits:
            seen[v.name] = seen.get(v.name, 0) + 1
            visit_of.append(seen[v.name])
        run.rss = [(t, kib + (2048.0 if visit_of[next(i for i, v in enumerate(run.visits)
                                                      if v.start_s <= t < v.end_s)] > 1 else 0.0))
                   for t, kib in run.rss]
        findings, _, metrics = soak.evaluate(run, self.lim)
        self.assertEqual(findings, [])
        jumps = [r["delta_kib"] for r in metrics["rss_revisits_from_first_visit"]]
        self.assertTrue(all(abs(d - 2048.0) < 1.0 for d in jumps))

    def test_tracked_heap_leak_per_map_change(self):
        run = healthy_run(heap_kib_per_visit=600.0)  # 600 KiB kept per map change
        findings, _, _ = soak.evaluate(run, self.lim)
        self.assertEqual(checks(findings), ["heap_revisit"])

    def test_tracked_heap_slope(self):
        run = healthy_run(heap_kib_per_min=300.0)
        findings, _, metrics = soak.evaluate(run, self.lim)
        self.assertIn("heap_slope", checks(findings))
        self.assertAlmostEqual(metrics["heap_tracked_slope_kib_per_min"], 300.0, delta=1.0)

    def test_leak_below_limit_passes(self):
        run = healthy_run(slope_kib_per_min=100.0)
        findings, _, metrics = soak.evaluate(run, self.lim)
        self.assertEqual(findings, [])
        self.assertAlmostEqual(metrics["rss_slope_kib_per_min"], 100.0, places=3)

    def test_per_map_change_leak_is_caught_by_revisit(self):
        # Flat within each visit, but every map change keeps 1 MiB: only the revisit check sees it.
        run = healthy_run(minutes=20.0)
        run.rss = []
        for k in range(240):
            ts = k * 5.0
            idx = next(i for i, v in enumerate(run.visits) if v.start_s <= ts < v.end_s)
            run.rss.append((ts, 10000.0 + 1024.0 * idx))
        findings, _, metrics = soak.evaluate(run, self.lim)
        self.assertNotIn("rss_slope", checks(findings))
        self.assertIn("rss_revisit", checks(findings))

    def test_rss_budget(self):
        run = healthy_run(level_kib={"ashford_gb": 140 * 1024.0, "lab_movement": 9000.0, "gb_box": 9000.0})
        findings, _, _ = soak.evaluate(run, self.lim)
        self.assertEqual(checks(findings), ["rss_max"])

    def test_tick_p99_alloc_and_skips(self):
        run = healthy_run()
        t, s = run.stats[-1]
        s.update(run_p99_ms=2.5, skips=2.0)
        for i, (ts, st) in enumerate(run.stats):
            if ts >= 60.0 and i % 4 == 0:
                st["alloc_ticks"] = 1.0  # one allocating tick every 20 s = 3 per minute
        findings, _, metrics = soak.evaluate(run, self.lim)
        self.assertEqual(checks(findings), ["alloc_ticks", "skips", "tick_p99"])
        self.assertAlmostEqual(metrics["alloc_ticks_per_min"], 3.0, delta=0.2)

    def test_allocations_during_warmup_do_not_count(self):
        run = healthy_run()
        for ts, st in run.stats:
            if ts < 60.0:
                st["alloc_ticks"] = 50.0
        findings, _, metrics = soak.evaluate(run, self.lim)
        self.assertEqual(findings, [])
        self.assertEqual(metrics["alloc_ticks_after_warmup"], 0)

    def test_p99_at_the_limit_fails(self):
        run = healthy_run()
        run.stats[-1][1]["run_p99_ms"] = 2.0
        findings, _, _ = soak.evaluate(run, self.lim)
        self.assertEqual(checks(findings), ["tick_p99"])  # strict: p99 must be below 2 ms

    def test_crash_exit_errors_and_sanitizer(self):
        run = healthy_run()
        run.died_early = True
        run.exit_code = -11
        run.sanitized = True
        run.lines.append((100.0, "ERROR: map: maps/nope.gbsp not found"))
        run.lines.append((101.0, "==123==ERROR: AddressSanitizer: heap-use-after-free on address 0x1"))
        run.lines.append((102.0, "game/x.cpp:10:5: runtime error: signed integer overflow"))
        findings, skipped, _ = soak.evaluate(run, self.lim)
        self.assertEqual(checks(findings), ["alive", "errors", "sanitizer"])
        self.assertEqual(sum(1 for f in findings if f["check"] == "sanitizer"), 2)
        err = next(f for f in findings if f["check"] == "errors")
        self.assertEqual(err["line"], len(run.lines) - 2)  # 1-based line in the collected log
        self.assertNotIn("sanitizer reports", {s["what"] for s in skipped})

    def test_sanitized_build_skips_rss_and_timing_gates(self):
        run = healthy_run(minutes=20.0, slope_kib_per_min=5000.0,
                          level_kib={"ashford_gb": 300 * 1024.0, "lab_movement": 300 * 1024.0, "gb_box": 300 * 1024.0})
        run.sanitized = True
        run.stats[-1][1]["run_p99_ms"] = 6.0
        findings, skipped, metrics = soak.evaluate(run, self.lim)
        self.assertEqual(findings, [])
        what = {s["what"] for s in skipped}
        self.assertIn("rss_max, rss_slope, rss_revisit", what)
        self.assertIn("tick_p99", what)
        self.assertNotIn("sanitizer reports", what)
        self.assertGreater(metrics["rss_slope_kib_per_min"], 4000.0)  # still measured and reported
        # The tracked heap and allocation gates still apply.
        run2 = healthy_run(heap_kib_per_visit=600.0)
        run2.sanitized = True
        findings2, _, _ = soak.evaluate(run2, self.lim)
        self.assertEqual(checks(findings2), ["heap_revisit"])

    def test_unclean_exit(self):
        run = healthy_run()
        run.exit_code = 1
        findings, _, _ = soak.evaluate(run, self.lim)
        self.assertEqual(checks(findings), ["exit"])

    def test_net_clients(self):
        run = healthy_run()
        run.net_clients = 6
        run.netsim_exit = 1
        findings, skipped, _ = soak.evaluate(run, self.lim)
        self.assertEqual(checks(findings), ["net_clients"])
        self.assertNotIn("net_clients", {s["what"] for s in skipped})
        run.netsim_exit = 0
        findings, _, _ = soak.evaluate(run, self.lim)
        self.assertEqual(findings, [])

    def test_missing_data_is_skipped_not_passed(self):
        run = RunData(duration_s=30.0, exit_code=0)
        findings, skipped, metrics = soak.evaluate(run, self.lim)
        self.assertEqual(findings, [])
        what = {s["what"] for s in skipped}
        self.assertIn("rss_max", what)
        self.assertIn("rss_slope", what)
        self.assertIn("rss_revisit", what)
        self.assertIn("tick_p99, alloc_ticks, skips", what)

    def test_finding_shape(self):
        run = healthy_run()
        run.exit_code = 3
        findings, _, _ = soak.evaluate(run, self.lim, repro="python3 tools/ci/soak.py --build b --base c")
        f = findings[0]
        self.assertEqual(set(f), {"severity", "subsystem", "file", "line", "check", "message", "expected",
                                  "actual", "repro"})
        self.assertEqual(f["repro"], "python3 tools/ci/soak.py --build b --base c")


if __name__ == "__main__":
    unittest.main()
