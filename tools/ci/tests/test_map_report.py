#!/usr/bin/env python3
"""Unit tests for tools/ci/map_report.py: the parser of the game's map rules
output (spellstrike_ds +map_rules), "unknown command" detection, and the
source checks that need no compiled map (hint counts, head-peek heights,
doorway widths, room sizes), and the --view option.

Usage:
    python3 tools/ci/tests/test_map_report.py   (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import map_report  # noqa: E402  (path set up above)
from map_report import Report, parse_map_rules  # noqa: E402

PASS_LOG = """\
[     0.10] I: game: map 'velthar_spire' loaded: 210 entities
[     0.20] I: map_rules: covenant_to_a = 14.4 s [12..18] PASS
[     0.21] I: map_rules: covenant_to_b = 15.9 s [12..18] PASS
[     0.22] I: map_rules: warden_lead_mid = 1.1 [0..2.5] PASS
[     0.23] I: map_rules: spawn_sight_pairs = 0 [0..0] PASS
[     0.30] I: map_rules: PASS
"""

FAIL_LOG = """\
map_rules: envelope_long = 5064 [2800..4200] FAIL
map_rules: warden_to_a = 11.2 s [5..10] FAIL
map_rules: rotation = 10.4 s [7..14] PASS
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
                         ("covenant_to_a", "14.4 s", "12", "18", True))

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


class SpawnViews(unittest.TestCase):
    def test_a_spawn_that_looks_at_a_wall_fails(self) -> None:
        class OneWall:
            """Solid from x = 200 on."""
            def point_contents(self, pts):
                return np.where(pts[:, 0] >= 200, map_report.CONTENTS_SOLID, -1)

        def spawn(angle: int) -> dict:
            return {"classname": "info_player_warden", "keys": {"origin": "0 0 40", "angle": str(angle)}, "brushes": []}

        report = Report()
        lengths = map_report.spawn_views(OneWall(), [spawn(0), spawn(90)], report)
        self.assertLess(lengths[0], 224)
        self.assertGreater(lengths[1], 1000)
        self.assertEqual([f["check"] for f in report.findings], ["spawn-view"])


class CompileTroubles(unittest.TestCase):
    def test_every_warning_and_the_error(self) -> None:
        self.assertEqual(map_report.compile_troubles(
            "grimc bridge x.map\n  qbsp: 0.1 s\nwarning: light at (0 0 -10) is inside brush b\n"
            "error: 1 light(s) of 'x' stand inside solid brushes\n"),
            ["light at (0 0 -10) is inside brush b", "1 light(s) of 'x' stand inside solid brushes"])

    def test_a_crash_shows_the_last_lines(self) -> None:
        self.assertEqual(map_report.compile_troubles("a\n\nb\n"), ["grimc bridge failed: a | b"])


class ParseMapPace(unittest.TestCase):
    def test_places_and_areas(self) -> None:
        places, areas = map_report.parse_map_pace(
            "[ 1.0] I: map_pace: place -128 64 8 covenant 6.31 wardens 5.90\n"
            "[ 1.0] I: map_pace: place 0 64.5 8 covenant 7 wardens 5\n"
            "[ 1.0] I: map_pace: area 0 64 8 contact 7.12 from -300 64 8 to 300 0 -8\n"
            "[ 1.0] I: map_rules: PASS\n")
        self.assertEqual(places, [[-128, 64, 8, 6.31, 5.9], [0, 64.5, 8, 7, 5]])
        self.assertEqual(areas, [{"at": [0, 64, 8], "contact": 7.12, "covenant": [-300, 64, 8],
                                  "warden": [300, 0, -8]}])

    def test_a_build_without_the_command(self) -> None:
        self.assertEqual(map_report.parse_map_pace("unknown command: map_pace\n"), ([], []))


def _bots(covenant: int, wardens: int, a: float, b: float, findings=()) -> dict:
    half = (covenant + wardens) // 2
    return {"findings": list(findings), "matches": [{}] * 8, "balance": {"maps": {"m": {
        "covenant_rounds": covenant, "wardens_rounds": wardens,
        "covenant_percent": round(100 * covenant / (covenant + wardens), 1),
        "sites": {"A": {"rounds": half, "covenant_percent": a}, "B": {"rounds": half, "covenant_percent": b}}}}}}


class JudgeBots(unittest.TestCase):
    def test_a_fair_map_passes(self) -> None:
        report = Report()
        map_report.judge_bots("m", _bots(95, 105, 45.0, 50.0), report)
        self.assertEqual(report.findings, [])
        self.assertTrue(any("47.5% of 200 rounds" in ln for ln in report.lines))

    def test_a_stuck_bot_fails_and_a_lopsided_map_warns(self) -> None:
        report = Report()
        map_report.judge_bots("m", _bots(140, 60, 66.0, 74.0, ["match 0: [stuck] Ash was stuck"]), report)
        self.assertEqual(report.errors(), 1)
        self.assertEqual([f["severity"] for f in report.findings], ["error", "warning", "warning", "warning"])

    def test_a_few_rounds_say_nothing_about_balance(self) -> None:
        report = Report()
        map_report.judge_bots("m", _bots(30, 5, 90.0, 80.0), report)
        self.assertEqual(report.findings, [])


class Air:
    """An air box as the checks read it (mapgen.negspace.AirBox)."""

    def __init__(self, name, mins, maxs):
        self.name, self.mins, self.maxs, self.sky = name, mins, maxs, False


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
        air = [Air("a", (0, 0, 0), (512, 512, 256)), Air("door", (512, 200, 0), (576, 280, 128)),
               Air("b", (576, 0, 0), (1024, 512, 256))]
        report = Report()
        ops = map_report._openings(air, report)
        self.assertEqual({(o["a"], o["b"], o["width"]) for o in ops}, {("a", "door", 80), ("door", "b", 80)})
        self.assertEqual(sum(1 for f in report.findings if f["check"] == "doorway"), 2)   # 80 is in P7's 64-96 gap

    def test_room_size(self) -> None:
        def rooms(*air):
            report = Report()
            return map_report._rooms(list(air), report), [f["message"] for f in report.findings]

        # Two rooms with a doorway between them stay two rooms, each small enough.
        sizes, problems = rooms(Air("a", (0, 0, 0), (900, 900, 256)), Air("door", (900, 300, 0), (964, 556, 160)),
                                Air("b", (964, 0, 0), (1864, 900, 256)))
        self.assertEqual([r["area"] for r in sizes], [810000, 810000, 64 * 256])
        self.assertEqual(problems, [])
        # The same rooms joined along their whole side are one massive room.
        sizes, problems = rooms(Air("a", (0, 0, 0), (900, 900, 256)), Air("b", (900, 0, 0), (1800, 900, 256)))
        self.assertEqual((sizes[0]["name"], sizes[0]["area"]), ("a+b", 1620000))
        self.assertEqual(len(problems), 2)         # too long, too much floor
        # A long passage is not a massive room; a yard may be larger than a room.
        self.assertEqual(rooms(Air("way", (0, 0, 0), (1800, 256, 160)))[1], [])
        yard = Air("yard", (0, 0, 0), (1300, 1100, 512))
        self.assertEqual(len(rooms(yard)[1]), 2)
        yard.sky = True
        self.assertEqual(rooms(yard)[1], [])

    def test_floor_area_counts_overlaps_once(self) -> None:
        air = [Air("a", (0, 0, 0), (100, 100, 128)), Air("b", (50, 50, 0), (150, 150, 128))]
        self.assertEqual(map_report._floor_area(air), 17500)

    def test_view_option(self) -> None:
        v = map_report.parse_view("hall:0,-200,64,90")
        self.assertEqual((v.label, v.pos, v.yaw), ("hall", (0, -200, 64), 90))
        self.assertEqual(map_report.parse_view("up:0,0,64,90,-20").pitch, -20)
        with self.assertRaises(ValueError):
            map_report.parse_view("../x:1,2,3,4")


if __name__ == "__main__":
    unittest.main()
