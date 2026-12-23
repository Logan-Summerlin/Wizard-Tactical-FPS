#!/usr/bin/env python3
"""Headless matches of ten bots on the dedicated server (-nonet -fast), one process per match with its own sv_seed.

Every match must exit 0, end, and log no stuck bot (10 s), no round without movement for 30 s and no gold anomaly; with
--demos N the first N matches are recorded and must re-simulate to the same state. --check-balance adds, per map, that
the Covenant wins 35-65% of the rounds, and that bots of the level under test throw every utility and cast every
signature at least once per match. --skill-matches N plays five Hard against five Easy bots on the first map: the Hard
bots must win 80% of the rounds. Rounds, plants and seals per site, purchases and uses per item are reported.
"""
from __future__ import annotations

import concurrent.futures
import os
import re
import shutil
from collections import Counter
from dataclasses import dataclass, field
from typing import Any

from common import absolute, arguments, binary, main_status, map_list, parse, run

LEVELS = ("easy", "normal", "hard")
CHECKED = {"throws": ("fog", "sunburst", "fire", "thunder", "grave_bell"), "casts": ("barrier", "hex_mark")}
SIDES_PERCENT = (35.0, 65.0)
SKILL_PERCENT = 80.0

RE_ACTION = re.compile(r"bots: .+ \((easy|normal|hard)\) (buys|uses|throws the|throws|raises the) (\w+(?: alt)?)$")
RE_TARGET = re.compile(r"bots: round \d+: covenant \w+, \w+ ([AB]) ")
RE_PLANT = re.compile(r"sunder: the Rift Seed is planted at Nexus ([AB])")
RE_RESULT = re.compile(r"sunder: round \d+ to the (covenant|wardens) \((\w+)\)")
RE_WINNERS = re.compile(r"bots: round \d+ won by (covenant|wardens): (\d+) easy, (\d+) normal, (\d+) hard")
RE_OVER = re.compile(r"sunder: match over after (\d+) rounds")
RE_TROUBLE = re.compile(r"bots: (.+ stuck for 10 s at.*|anomaly: .+)|(.*(?:AddressSanitizer|runtime error:).*)")
KINDS = {"buys": "buys", "uses": "uses", "throws": "throws", "throws the": "casts", "raises the": "casts"}


@dataclass
class Match:
    index: int
    seed: int
    map: str
    skill: bool = False  # Hard against Easy bots
    demo: str = ""
    rounds: int = 0
    count: Counter = field(default_factory=Counter)  # "covenant", "hard", "A rounds", "normal throws fog", ...
    problems: list[str] = field(default_factory=list)


def server(a: Any, out: Any) -> list[Any]:
    return [binary(a.build, "spellstrike_ds"), "-basedir", a.build / "base", *(["-game", a.game] if a.game else []),
            "-userdir", out / "user", "-nonet"]


def match_argv(a: Any, m: Match, out: Any) -> list[Any]:
    argv = [*server(a, out), "-log", out / "user" / "server.log", "-fast", "-matches", "1",
            "-ticks", a.max_minutes * 60 * 64, "+sv_seed", m.seed, "+mp_mode", "sunder", "+mp_maxrounds", a.rounds,
            "+mp_archetypes", a.archetypes, "+map", m.map]
    if m.skill:
        for i in range(5):  # they keep their level when the sides swap
            argv += ["+bot_add", f"Hard{i}", "sunder", "covenant", "2"]
            argv += ["+bot_add", f"Easy{i}", "sunder", "wardens", "0"]
    else:
        argv += ["+bot_difficulty", LEVELS.index(a.difficulty), "+mp_bots", "1"]
    return argv + (["+record", m.demo] if m.demo else [])


def read_log(m: Match, log: str) -> None:
    site = ""  # of this round: the Covenant's target, then where the seed is planted
    for line in log.splitlines():
        if r := RE_TARGET.search(line):
            site = r[1]
        elif r := RE_PLANT.search(line):
            site = r[1]
            m.count[f"{site} plants"] += 1
        elif r := RE_RESULT.search(line):
            if site:
                m.count.update([f"{site} rounds"] + [f"{site} covenant"] * (r[1] == "covenant")
                               + [f"{site} seals"] * (r[2] == "seal"))
            site = ""
        elif r := RE_WINNERS.search(line):
            m.count[r[1]] += 1
            m.count.update(level for level, n in zip(LEVELS, r.groups()[1:]) if int(n) >= 3)
        elif r := RE_ACTION.search(line):
            m.count[f"{r[1]} {KINDS[r[2]]} {r[3]}"] += 1
        elif r := RE_OVER.search(line):
            m.rounds = int(r[1])
        elif r := RE_TROUBLE.search(line):
            m.problems.append(r[1] or r[2])


def play(a: Any, m: Match) -> Match:
    out = a.out / f"match_{m.index:02}_{m.map}"
    shutil.rmtree(out, ignore_errors=True)
    (out / "user").mkdir(parents=True)
    p = run(match_argv(a, m, out), out, a.timeout)
    log = out / "user" / "server.log"  # keeps the order of the lines; sanitizer reports only reach stderr
    read_log(m, log.read_text(encoding="utf-8", errors="replace") if log.is_file() else "")
    m.problems += [ln for ln in p.log.splitlines() if "Sanitizer" in ln or "runtime error:" in ln]
    if p.code != 0:
        m.problems.append(f"exit status {p.code}")
    if not m.rounds:
        m.problems.append(f"the match did not end within {a.max_minutes} minutes of game time")
    if m.demo and p.code == 0:
        verify = run([*server(a, out), "-ticks", "1", "+demo_verify", m.demo, "+quit"], out / "verify", a.timeout)
        if not re.search(r"playdemo .*: DETERMINISTIC", verify.log):
            m.problems.append(f"the demo does not re-simulate to the same state (log {out / 'verify'})")
    return m


def percent(part: int, whole: int) -> float:
    return round(100.0 * part / whole, 1) if whole else 0.0


def balance(a: Any, matches: list[Match]) -> tuple[dict[str, Any], list[str]]:
    """The shares per map and site and the actions per match, and what is outside the expected range."""
    result: dict[str, Any] = {"maps": {}}
    problems = []
    normal = [m for m in matches if not m.skill]
    for name in dict.fromkeys(m.map for m in normal):
        c = sum((m.count for m in normal if m.map == name), Counter())
        rounds = c["covenant"] + c["wardens"]
        share = percent(c["covenant"], rounds)
        sites = {s: {"covenant_percent": percent(c[f"{s} covenant"], c[f"{s} rounds"]),
                     **{k: c[f"{s} {k}"] for k in ("rounds", "plants", "seals")}} for s in "AB"}
        result["maps"][name] = {"covenant_percent": share, "rounds": rounds, "sites": sites}
        if rounds and not SIDES_PERCENT[0] <= share <= SIDES_PERCENT[1]:
            problems.append(f"{name}: the Covenant won {share}% of {rounds} rounds, expected 35-65%")
    total = sum((m.count for m in normal), Counter())
    result["per_match"] = {k.split(" ", 1)[1]: round(n / len(normal), 2) for k, n in sorted(total.items())
                           if k.startswith(a.difficulty + " ")}
    for kind, names in CHECKED.items():
        if not normal or (a.difficulty == "easy" if kind == "throws" else not a.archetypes):
            continue  # easy bots throw only fog, and the classic rules have no signatures
        problems += [f"{a.difficulty} bots: under one of '{kind} {n}' per match" for n in names
                     if result["per_match"].get(f"{kind} {n}", 0) < 1]
    c = sum((m.count for m in matches if m.skill), Counter())
    if c:
        result["hard_percent"] = percent(c["hard"], c["hard"] + c["easy"])
        if result["hard_percent"] < SKILL_PERCENT:
            problems.append(f"the Hard bots won {result['hard_percent']}% of the rounds, expected {SKILL_PERCENT:g}%")
    return result, problems


def main() -> int:
    ap = arguments(__doc__)
    ap.add_argument("--game", type=absolute, help="a directory laid over base/ (map_report.py: a fresh compile)")
    ap.add_argument("--map", default="shipped", help="a map, a comma-separated list, or shipped (default)")
    ap.add_argument("--matches", type=int, default=20, help="per map")
    ap.add_argument("--skill-matches", type=int, default=0)
    ap.add_argument("--difficulty", choices=LEVELS, default="normal")
    ap.add_argument("--rounds", type=int, default=24, help="mp_maxrounds")
    ap.add_argument("--archetypes", type=int, choices=(0, 1), default=1, help="mp_archetypes (0: the classic rules)")
    ap.add_argument("--seed", type=int, default=1000, help="sv_seed of the first match")
    ap.add_argument("--demos", type=int, default=0)
    ap.add_argument("--max-minutes", type=int, default=90, help="game time a match may take")
    ap.add_argument("--timeout", type=float, default=600, help="wall-clock seconds per server process")
    ap.add_argument("--check-balance", action="store_true")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 2)
    a, rep = parse(ap)
    maps = map_list(a.map, [a.build / "base", *([a.game] if a.game else [])])
    plan = [(a.seed + 100 * k + i, name, False) for k, name in enumerate(maps) for i in range(a.matches)]
    plan += [(a.seed + 1000 + i, maps[0], True) for i in range(a.skill_matches)]
    matches = [Match(i, seed, name, skill, f"match_{i:02}" if i < a.demos else "")
               for i, (seed, name, skill) in enumerate(plan)]
    with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as pool:
        for m in pool.map(lambda m: play(a, m), matches):
            for problem in m.problems:
                rep.fail(f"match {m.index} ({m.map}, seed {m.seed}): {problem}")
    result, problems = balance(a, matches)
    for name, b in result["maps"].items():
        rep.say(f"{name}: Covenant {b['covenant_percent']}% of {b['rounds']} rounds; {b['sites']}")
    rep.say("per match: " + ", ".join(f"{k} {n:g}" for k, n in result["per_match"].items()))
    for problem in problems:
        (rep.fail if a.check_balance else rep.say)(problem)
    skill = f", Hard bots won {result['hard_percent']}%" if "hard_percent" in result else ""
    return rep.finish(f"{len(matches)} matches, {sum(m.rounds for m in matches)} rounds{skill}", balance=result)


if __name__ == "__main__":
    main_status(main)
