#!/usr/bin/env python3
"""Unit tests for tools/ci/mem_check.py: the tag-to-category table, the
budget checks on a benchmark JSON (peak RSS, tracked memory, categories,
unknown tags), the sky line of the client log, the table and the output
contract of --from-json. No build is needed.

Usage:
    python3 tools/ci/tests/test_mem_check.py      (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import io
import json
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import mem_check  # noqa: E402  (path set up above)
from check_arch import Report  # noqa: E402

# The MVP baseline (spellstrike -benchmap ashford_keep under Xvfb/llvmpipe).
BASELINE = {
    "map": "ashford_keep", "mem_tracked_mb": 100.03, "peak_mem_mb": 100.5, "rss_peak_mb": 184.0,
    "mem_tags_mb": {"core": 10.18, "console": 0.25, "map": 36.54, "render.textures": 2.42, "render.lightmaps": 1.46,
                    "render.buffers": 4.46, "models": 13.08, "effects": 13.1, "audio.sfx": 7.1, "audio.stream": 0.61,
                    "ui": 4.73, "network": 3.42, "game": 1.6, "temp": 1.09},
}


def checks(rep: Report) -> list[str]:
    return sorted(f["check"] for f in rep.findings if f["severity"] == "error")


class CategoryTest(unittest.TestCase):
    def test_every_engine_tag_has_a_category(self):
        tags = ["core", "console", "map", "render.textures", "render.lightmaps", "render.buffers", "models", "effects",
                "audio.sfx", "audio.stream", "ui", "network", "demo", "game", "tools", "temp"]
        rows, unknown = mem_check.categorize({t: 1.0 for t in tags})
        self.assertEqual(unknown, [])
        by_name = {name: (used, budget) for name, used, budget in rows}
        self.assertEqual(by_name["audio"], (2.0, 64.0))      # sfx + stream
        self.assertEqual(by_name["network"], (2.0, 8.0))     # network + demo
        self.assertEqual(by_name["engine core"], (2.0, 32.0))
        self.assertEqual(by_name["map data"], (1.0, 64.0))
        self.assertEqual(sum(used for _, used, _ in rows), 14.0)  # temp and tools are not counted

    def test_unknown_tag_is_reported(self):
        _, unknown = mem_check.categorize({"core": 1.0, "render.voxels": 3.0})
        self.assertEqual(unknown, ["render.voxels"])


class CheckTest(unittest.TestCase):
    def test_baseline_passes(self):
        rep = Report("mem_check")
        e = mem_check.check_result(rep, "ashford_keep", BASELINE, 189.0)
        self.assertTrue(rep.ok, rep.findings)
        self.assertEqual(e["rss_peak_mb"], 189.0)
        self.assertEqual(e["tracked_mb"], 100.5)  # the larger of current and peak
        self.assertEqual(e["categories"]["map data"], {"mb": 36.54, "budget_mb": 64.0})

    def test_rss_from_json_when_no_rusage(self):
        rep = Report("mem_check")
        e = mem_check.check_result(rep, "m", BASELINE, None)
        self.assertEqual(e["rss_peak_mb"], 184.0)

    def test_over_budget(self):
        doc = json.loads(json.dumps(BASELINE))
        doc["mem_tags_mb"]["map"] = 64.5
        doc["mem_tags_mb"]["network"] = 5.0
        doc["mem_tags_mb"]["demo"] = 3.5
        doc["peak_mem_mb"] = 481.0
        rep = Report("mem_check")
        mem_check.check_result(rep, "m", doc, 641.0)
        self.assertEqual(checks(rep), ["mem-category", "mem-category", "mem-rss", "mem-tracked"])
        msgs = " ".join(f["message"] for f in rep.findings)
        self.assertIn("map data 64.50 MB over its 64 MB budget", msgs)
        self.assertIn("network 8.50 MB over its 8 MB budget", msgs)

    def test_missing_rss_is_an_error(self):
        doc = {k: v for k, v in BASELINE.items() if k != "rss_peak_mb"}
        rep = Report("mem_check")
        mem_check.check_result(rep, "m", doc, None)
        self.assertEqual(checks(rep), ["mem-rss"])

    def test_unknown_tag_warns_only(self):
        doc = json.loads(json.dumps(BASELINE))
        doc["mem_tags_mb"]["render.voxels"] = 1.0
        rep = Report("mem_check")
        mem_check.check_result(rep, "m", doc, 100.0)
        self.assertTrue(rep.ok)
        self.assertEqual([f["check"] for f in rep.findings], ["mem-unknown-tag"])


class LogAndTableTest(unittest.TestCase):
    def test_sky_line(self):
        log = "x\nworld: sky textures/sky/sky_gold (512x512 faces, 10 mips)\ny\n"
        sky = mem_check.sky_from_log(log)
        self.assertEqual(sky["face"], 512)
        self.assertAlmostEqual(sky["mb"], 8.0, delta=0.01)  # 6 x 512^2 x 4 bytes x 4/3
        self.assertIsNone(mem_check.sky_from_log("no sky here"))

    def test_match_commands(self):
        self.assertEqual(mem_check.match_commands(10),
                         ["+mp_mode", "sunder", "+mp_bots", "1", "+mp_team_size", "5"])
        self.assertEqual(mem_check.match_commands(1)[3], "0")

    def test_table(self):
        rep = Report("mem_check")
        e = mem_check.check_result(rep, "ashford_keep", BASELINE, 189.0)
        e["sky"] = {"name": "textures/sky/sky_gold", "face": 256, "mb": 2.0}
        table = mem_check.format_table([e])
        self.assertIn("map data", table)
        self.assertIn("36.54", table)
        self.assertIn("2.00 (256px)", table)
        self.assertIn("189.0", table)


class ContractTest(unittest.TestCase):
    def run_main(self, args: list[str]) -> tuple[int, str, dict]:
        with tempfile.TemporaryDirectory() as tmp:
            out_json = Path(tmp) / "report.json"
            buf = io.StringIO()
            with redirect_stdout(buf):
                code = mem_check.main(args + ["--json", str(out_json)])
            return code, buf.getvalue(), json.loads(out_json.read_text(encoding="utf-8"))

    def test_from_json_ok_and_fail(self):
        with tempfile.TemporaryDirectory() as tmp:
            good = Path(tmp) / "good"
            good.mkdir()
            (good / "ashford_keep.json").write_text(json.dumps(BASELINE), encoding="utf-8")
            code, out, doc = self.run_main(["--from-json", str(good)])
            self.assertEqual(code, 0)
            self.assertTrue(doc["ok"])
            self.assertIn("mem_check: OK", out)
            bad = Path(tmp) / "bad"
            bad.mkdir()
            over = dict(BASELINE, rss_peak_mb=700.0)
            (bad / "ashford_keep.json").write_text(json.dumps(over), encoding="utf-8")
            code, out, doc = self.run_main(["--from-json", str(bad)])
            self.assertEqual(code, 1)
            self.assertFalse(doc["ok"])
            self.assertIn("mem_check: FAIL", out)

    def test_infrastructure_errors(self):
        code, _, doc = self.run_main([])  # neither --build nor --from-json
        self.assertEqual(code, 2)
        with tempfile.TemporaryDirectory() as tmp:
            code, _, _ = self.run_main(["--build", tmp])  # no client
            self.assertEqual(code, 2)
            code, _, _ = self.run_main(["--from-json", tmp])  # nothing to check
            self.assertEqual(code, 2)


class ShippedMapsTest(unittest.TestCase):
    def test_the_default_maps_are_the_map_statements_of_maps_gdf(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "maps.gdf"
            path.write_text("// map commented_out {\nmap first_map {\n    title \"A\"\n}\n\n"
                            "map second { title \"B\" }\n", encoding="utf-8")
            self.assertEqual(mem_check.shipped_maps(path), ["first_map", "second"])
            self.assertEqual(mem_check.shipped_maps(Path(tmp) / "missing.gdf"), [])

    def test_the_project_lists_the_shipped_map(self):
        self.assertIn("ashford_keep", mem_check.shipped_maps())


if __name__ == "__main__":
    unittest.main()
