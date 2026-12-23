#!/usr/bin/env python3
"""Unit tests for tools/ci/bot_matches.py: server log parsing (round winners,
match end, stuck bots, anomalies, sanitizer reports, utility throws,
signature casts), the
server command line and the balance checks, on synthetic logs (no server
needed).

Usage:
    python3 tools/ci/tests/test_bot_matches.py   (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import argparse
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import bot_matches  # noqa: E402  (path set up above)
from bot_matches import Match  # noqa: E402

LOG = """\
[     0.10] I: bots: round 1: covenant pistol, site A, default; wardens pistol
[     0.20] I: bots: round 1 won by covenant: 0 easy, 5 normal, 0 hard bot(s)
[     0.30] W: bots: Ash stuck for 10 s at (1 2 3), goal stage (4 5 6), blocked by player Briar, tick 100
[     0.40] I: bots: round 2 won by wardens: 0 easy, 5 normal, 0 hard bot(s)
[     0.50] W: bots: anomaly: no bot moved for 30 s in round 3
[     0.60] W: bots: anomaly: Ash has 17000 gold (cap 16000)
[     0.65] I: bots: Ash (normal) throws fog
[     0.66] I: bots: Briar (normal) throws thunder
[     0.67] I: bots: Cinder (easy) throws fog
[     0.68] I: bots: Dusk (normal) throws grave_bell
[     0.69] I: bots: Ember (normal) raises the barrier
[     0.69] I: bots: Flint (normal) throws the hex_mark
[     0.69] I: bots: Gale (normal) throws the hex_mark
[     0.70] I: bots: round 3 won by wardens: 2 easy, 0 normal, 3 hard bot(s)
[     0.80] I: [tick 900 0:14.06 r3] sunder: match over after 3 rounds: Covenant 1 - Wardens 2
"""


def args(**kv) -> argparse.Namespace:
    base = dict(build="build", base="base", map="ashford_gb", max_minutes=1.0, rounds=24, difficulty="normal",
                check_balance=True, archetypes=1, game="")
    base.update(kv)
    return argparse.Namespace(**base)


class ParseTest(unittest.TestCase):
    def test_rounds_end_and_findings(self) -> None:
        m = Match(0, 1000, "normal")
        bot_matches.parse(m, LOG)
        self.assertTrue(m.ended)
        self.assertEqual(m.rounds, 3)
        self.assertEqual(m.score, (1, 2))
        self.assertEqual(m.side_wins, {"covenant": 1, "wardens": 2})
        # A round counts for a skill level when at least three of its bots were on the winning side.
        self.assertEqual(m.skill_wins, {"easy": 0, "normal": 2, "hard": 1})
        checks = [f.split("]")[0] + "]" for f in m.findings]
        self.assertEqual(checks, ["[stuck]", "[still]", "[economy]"])
        self.assertIn("Ash", m.findings[0])
        self.assertEqual(m.throws["normal"], {"fog": 1, "sunburst": 0, "fire": 0, "thunder": 1, "grave_bell": 1,
                                              "rime": 0, "sanctuary": 0, "snare": 0})
        self.assertEqual(m.signatures["normal"], {"barrier": 1, "hex_mark": 2})
        self.assertEqual(m.throws["easy"]["fog"], 1)

    def test_sanitizer_report_is_a_crash(self) -> None:
        m = Match(0, 1, "normal")
        bot_matches.parse(m, "game/server/x.cpp:12:3: runtime error: signed integer overflow\n")
        self.assertEqual(len(m.findings), 1)
        self.assertTrue(m.findings[0].startswith("[crash]"))

    def test_a_log_without_the_end_line_has_not_ended(self) -> None:
        m = Match(0, 1, "normal")
        bot_matches.parse(m, LOG.splitlines()[0] + "\n")
        self.assertFalse(m.ended)
        self.assertEqual(m.findings, [])


SITE_LOG = """\
[ 1.0] I: bots: round 1: covenant pistol, stack A (route 0), rush; wardens pistol
[ 1.1] I: bots: Ash (normal) buys snare_glyph
[ 1.2] I: bots: Briar (normal) buys stormcaller_staff
[ 1.3] I: bots: Briar (normal) uses stormcaller_staff
[ 1.4] I: bots: Briar (normal) uses frostshard_staff alt
[ 1.5] I: bots: Cinder (normal) throws snare
[ 2.0] I: [tick 1 0:01.00 r1] sunder: round 1 to the wardens (elimination): Covenant 0 - Wardens 1
[ 3.0] I: bots: round 2: covenant eco, split A (routes 0 and 1), default; wardens eco
[ 3.5] I: [tick 2 0:02.00 r2] sunder: the Rift Seed is planted at Nexus B
[ 4.0] I: [tick 3 0:03.00 r2] sunder: round 2 to the wardens (seal): Covenant 0 - Wardens 2
[ 5.0] I: bots: round 3: covenant full, lurk B (route 1, the second group at A route 0), late; wardens full
[ 5.5] I: [tick 4 0:04.00 r3] sunder: the Rift Seed is planted at Nexus B
[ 6.0] I: [tick 5 0:05.00 r3] sunder: round 3 to the covenant (eruption): Covenant 1 - Wardens 2
"""


class SiteAndItemTest(unittest.TestCase):
    def test_sites_plants_seals(self) -> None:
        m = Match(0, 1, "normal", "frostmere_harbor")
        bot_matches.parse(m, SITE_LOG)
        self.assertEqual(m.sites["A"], {"rounds": 1, "covenant": 0, "plants": 0, "seals": 0})
        self.assertEqual(m.sites["B"], {"rounds": 2, "covenant": 1, "plants": 2, "seals": 1})
        self.assertEqual(m.throws["normal"]["snare"], 1)

    def test_buys_and_uses(self) -> None:
        m = Match(0, 1, "normal")
        bot_matches.parse(m, SITE_LOG)
        self.assertEqual(m.buys, {"snare_glyph": 1, "stormcaller_staff": 1})
        self.assertEqual(m.uses, {"stormcaller_staff": 1, "frostshard_staff alt": 1})

    def test_balance_per_map(self) -> None:
        a = Match(0, 1, "normal", "m1")
        a.side_wins = {"covenant": 7, "wardens": 3}
        b = Match(1, 2, "normal", "m2")
        b.side_wins = {"covenant": 5, "wardens": 5}
        for m in (a, b):
            m.throws["normal"] = {u: 1 for u in bot_matches.UTILITIES}
            m.signatures["normal"] = {s: 1 for s in bot_matches.SIGNATURES}
        result, findings = bot_matches.balance(args(), [a, b])
        self.assertEqual(result["maps"]["m1"]["covenant_percent"], 70.0)
        self.assertEqual(result["maps"]["m2"]["covenant_percent"], 50.0)
        self.assertEqual(len(findings), 1)
        self.assertIn("m1", findings[0])

    def test_shipped_maps_from_maps_gdf(self) -> None:
        maps = bot_matches.shipped_maps()
        self.assertIn("ashford_keep", maps)
        self.assertGreaterEqual(len(maps), 5)
        cmd = bot_matches.ds_command(args(), Match(0, 1, "normal", "emberforge"), Path("u"))
        self.assertEqual(cmd[cmd.index("+map") + 1], "emberforge")


class CommandTest(unittest.TestCase):
    def test_a_game_directory_lies_over_the_content(self) -> None:
        with tempfile.TemporaryDirectory() as game:
            a = args(game=game)
            self.assertFalse(bot_matches.has_map(a, "new_map"))
            (Path(game) / "maps").mkdir()
            (Path(game) / "maps" / "new_map.gbsp").touch()
            self.assertTrue(bot_matches.has_map(a, "new_map"))
            cmd = bot_matches.ds_command(a, Match(0, 1, "normal", "new_map"), Path("u"))
            self.assertEqual(cmd[cmd.index("-game") + 1], game)
        self.assertNotIn("-game", bot_matches.ds_command(args(), Match(0, 1, "normal"), Path("u")))

    def test_normal_matches_fill_teams_with_one_difficulty(self) -> None:
        cmd = bot_matches.ds_command(args(difficulty="hard"), Match(0, 1234, "normal"), Path("u"))
        self.assertIn("-nonet", cmd)
        self.assertEqual(cmd[cmd.index("+sv_seed") + 1], "1234")
        self.assertEqual(cmd[cmd.index("+bot_difficulty") + 1], "2")
        self.assertEqual(cmd[cmd.index("+mp_bots") + 1], "1")
        self.assertEqual(cmd[cmd.index("-ticks") + 1], str(60 * 64))
        self.assertEqual(cmd[cmd.index("+mp_archetypes") + 1], "1")
        self.assertLess(cmd.index("+mp_archetypes"), cmd.index("+map"))
        self.assertNotIn("+record", cmd)
        classic = bot_matches.ds_command(args(archetypes=0), Match(0, 1, "normal"), Path("u"))
        self.assertEqual(classic[classic.index("+mp_archetypes") + 1], "0")

    def test_skill_matches_add_five_hard_and_five_easy_bots(self) -> None:
        m = Match(0, 1, "skill")
        m.demo = "d0"
        cmd = bot_matches.ds_command(args(), m, Path("u"))
        adds = [cmd[i + 1:i + 5] for i, c in enumerate(cmd) if c == "+bot_add"]
        self.assertEqual(len(adds), 10)
        self.assertEqual(sum(1 for a in adds if a[2] == "covenant" and a[3] == "2"), 5)
        self.assertEqual(sum(1 for a in adds if a[2] == "wardens" and a[3] == "0"), 5)
        self.assertEqual(cmd[cmd.index("+record") + 1], "d0")


class BalanceTest(unittest.TestCase):
    def matches(self, cov: int, war: int, hard: int = 0, easy: int = 0, throws: int = 1) -> list[Match]:
        n = Match(0, 1, "normal")
        n.side_wins = {"covenant": cov, "wardens": war}
        n.throws["normal"] = {u: throws for u in bot_matches.UTILITIES}
        n.signatures["normal"] = {s: throws for s in bot_matches.SIGNATURES}
        out = [n]
        if hard or easy:
            s = Match(1, 2, "skill")
            s.skill_wins = {"easy": easy, "normal": 0, "hard": hard}
            out.append(s)
        return out

    def test_sides_within_35_to_65_percent(self) -> None:
        result, findings = bot_matches.balance(args(), self.matches(40, 60))
        self.assertEqual(result["covenant_percent"], 40.0)
        self.assertEqual(findings, [])
        _, findings = bot_matches.balance(args(), self.matches(30, 70))
        self.assertEqual(len(findings), 1)
        self.assertIn("[sides]", findings[0])
        _, findings = bot_matches.balance(args(), self.matches(66, 34))
        self.assertIn("[sides]", findings[0])

    def test_hard_beats_easy_80_percent(self) -> None:
        result, findings = bot_matches.balance(args(), self.matches(50, 50, hard=80, easy=20))
        self.assertEqual(result["hard_percent"], 80.0)
        self.assertEqual(findings, [])
        _, findings = bot_matches.balance(args(), self.matches(50, 50, hard=79, easy=21))
        self.assertIn("[skill]", findings[0])

    def test_each_utility_at_least_once_per_match(self) -> None:
        result, findings = bot_matches.balance(args(), self.matches(50, 50))
        self.assertEqual(result["throws_per_match"],
                         {"fog": 1.0, "sunburst": 1.0, "fire": 1.0, "thunder": 1.0, "grave_bell": 1.0})
        self.assertEqual(findings, [])
        m = self.matches(50, 50)
        m[0].throws["normal"]["fire"] = 0
        _, findings = bot_matches.balance(args(), m)
        self.assertEqual(len(findings), 1)
        self.assertIn("[utility]", findings[0])
        self.assertIn("fire", findings[0])
        # Easy bots throw only fog: no utility check at easy (the signature check stays).
        _, findings = bot_matches.balance(args(difficulty="easy", archetypes=0), self.matches(50, 50, throws=0))
        self.assertEqual(findings, [])
        _, findings = bot_matches.balance(args(difficulty="easy"), self.matches(50, 50, throws=0))
        self.assertEqual(len(findings), 2)
        self.assertTrue(all("[signature]" in f for f in findings))

    def test_each_signature_at_least_once_per_match_with_archetypes(self) -> None:
        result, findings = bot_matches.balance(args(), self.matches(50, 50))
        self.assertEqual(result["signatures_per_match"], {"barrier": 1.0, "hex_mark": 1.0})
        self.assertEqual(findings, [])
        m = self.matches(50, 50)
        m[0].signatures["normal"]["barrier"] = 0
        _, findings = bot_matches.balance(args(), m)
        self.assertEqual(len(findings), 1)
        self.assertIn("[signature]", findings[0])
        result, findings = bot_matches.balance(args(archetypes=0), m)
        self.assertNotIn("signatures_per_match", result)
        self.assertEqual(findings, [])

    def test_balance_is_only_reported_without_check_balance(self) -> None:
        _, findings = bot_matches.balance(args(check_balance=False), self.matches(10, 90, hard=1, easy=99))
        self.assertEqual(findings, [])


if __name__ == "__main__":
    unittest.main()
