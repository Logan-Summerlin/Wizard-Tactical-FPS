#!/usr/bin/env python3
"""Unit tests for tools/ci/map_report.py: the parser of the game's map rules
output (spellstrike_ds +map_rules), "unknown command" detection, and the
source checks that need no compiled map (hint counts, head-peek heights,
doorway widths).

Usage:
    python3 tools/ci/tests/test_map_report.py   (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import map_report  # noqa: E402  (path set up above)
from map_report import Report, parse_map_rules  # noqa: E402

PASS_LOG = """\
[     0.10] I: game: map 'velthar_spire' loaded: 210 entities
[     0.20] I: map_rules: covenant_to_a = 26.4 s [24..31] PASS
[     0.21] I: map_rules: covenant_to_b = 27.9 s [24..31] PASS
[     0.22] I: map_rules: warden_lead_mid = 3.1 [2.5..5] PASS
[     0.23] I: map_rules: spawn_sight_pairs = 0 [0..0] PASS
[     0.30] I: map_rules: PASS
"""

FAIL_LOG = """\
map_rules: envelope_long = 4064 [5300..6400] FAIL
map_rules: warden_to_a = 7.2 s [10..15] FAIL
map_rules: rotation = 16.4 s [16..23] PASS
map_rules: FAIL (2 rule(s))
"""

UNKNOWN_LOG = """\
game: map 'ashford_keep' loaded: 77 entities (144 map), 9 brush models, 11 spawn points
WARNING: Unknown command "map_rules"
ds: 0 ticks on ashford_keep
"""


class ParseMapRules(unittest.TestCase):
    def test_pass(self) -> None:
        r = parse_map_rules(PASS_LOG)
        self.assertTrue(r["available"])
        self.assertTrue(r["ok"])
        self.assertEqual(r["failed"], 0)
        self.assertEqual(len(r["rules"]), 4)
        first = r["rules"][0]
        self.assertEqual((first["key"], first["value"], first["lo"], first["hi"], first["pass"]),
                         ("covenant_to_a", "26.4 s", "24", "31", True))

    def test_fail(self) -> None:
        r = parse_map_rules(FAIL_LOG)
        self.assertTrue(r["available"])
        self.assertFalse(r["ok"])
        self.assertEqual(r["failed"], 2)
        self.assertEqual([x["key"] for x in r["rules"] if not x["pass"]], ["envelope_long", "warden_to_a"])

    def test_unknown_command(self) -> None:
        r = parse_map_rules(UNKNOWN_LOG)
        self.assertFalse(r["available"])
        self.assertIsNone(r["ok"])
        self.assertEqual(r["reason"], "not available in this build")

    def test_no_verdict(self) -> None:
        r = parse_map_rules("game: map 'x' loaded\n")
        self.assertFalse(r["available"])
        self.assertIn("no map_rules verdict", r["reason"])

    def test_rule_without_range(self) -> None:
        r = parse_map_rules("map_rules: navmesh_connected = yes PASS\nmap_rules: PASS\n")
        self.assertEqual(r["rules"][0]["value"], "yes")
        self.assertIsNone(r["rules"][0]["lo"])

    def test_verdict_count_when_lines_missing(self) -> None:
        r = parse_map_rules("map_rules: FAIL (3 rule(s))\n")
        self.assertTrue(r["available"])
        self.assertFalse(r["ok"])
        self.assertEqual(r["failed"], 3)


def _hint(kind: int, team: int, x: float, y: float) -> dict:
    return {"classname": "info_nav_hint", "keys": {"hint": str(kind), "team": str(team), "origin": f"{x} {y} 8"},
            "brushes": []}


class SourceChecks(unittest.TestCase):
    SITES = {"A": ((0, 0, 0), (384, 384, 128)), "B": ((2000, 0, 0), (2400, 384, 128))}

    def test_hints_per_site(self) -> None:
        hints = [_hint(3, 0, 100, 100), _hint(0, 2, 50, 50), _hint(0, 2, 60, 60), _hint(0, 1, 70, 70),
                 _hint(4, 2, 80, 80), _hint(3, 0, 2100, 100), _hint(2, 0, 1000, 0), _hint(1, 0, 1000, 300)]
        report = Report()
        info = map_report._check_hints(hints, self.SITES, report)
        self.assertEqual(info["per_site"]["A"], {"plant": 1, "warden_hold": 2, "post_plant": 1, "retake": 1})
        missing = sorted(f["message"] for f in report.findings)
        self.assertEqual(missing, ["Nexus B: 0 post_plant hint(s) (map rules need >= 1)",
                                   "Nexus B: 0 retake hint(s) (map rules need >= 1)",
                                   "Nexus B: 0 warden_hold hint(s) (map rules need >= 2)"])

    def test_plant_outside_site(self) -> None:
        report = Report()
        map_report._check_hints([_hint(3, 0, 600, 600)], self.SITES, report)
        self.assertTrue(any("outside Nexus A" in f["message"] for f in report.findings))

    def test_head_peek_heights(self) -> None:
        def brush(mins, maxs):
            return (mins, maxs, ["crate1"], [])

        ents = [{"classname": "func_detail", "keys": {}, "brushes": [
            brush((0, 0, 0), (64, 64, 64)),          # head-peek crate: flagged
            brush((100, 0, 0), (164, 64, 40)),       # crouch cover
            brush((200, 0, 0), (264, 64, 96)),       # standing cover
            brush((300, 0, 0), (324, 128, 48)),      # a stair step next to a 32 step: not flagged
            brush((324, 0, 0), (348, 128, 32)),
        ]}]
        report = Report()
        odd = map_report.check_heights(ents, {0.0}, [], report)
        self.assertEqual([o["height"] for o in odd], [64])

    def test_openings(self) -> None:
        class Air:
            def __init__(self, name, mins, maxs):
                self.name, self.mins, self.maxs, self.sky = name, mins, maxs, False

        air = [Air("a", (0, 0, 0), (512, 512, 256)), Air("door", (512, 200, 0), (576, 280, 128)),
               Air("b", (576, 0, 0), (1024, 512, 256))]
        report = Report()
        ops = map_report._openings(air, report)
        self.assertEqual({(o["a"], o["b"], o["width"]) for o in ops}, {("a", "door", 80), ("door", "b", 80)})
        self.assertEqual(sum(1 for f in report.findings if f["check"] == "doorway"), 2)   # 80 is in P7's 64-96 gap


if __name__ == "__main__":
    unittest.main()
