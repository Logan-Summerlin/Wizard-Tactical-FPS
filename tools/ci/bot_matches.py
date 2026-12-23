#!/usr/bin/env python3
"""Headless bot matches (MVP_PLAN 5.5, docs/design/bots.md 8).

Runs full Sunder matches of ten Sunder bots on the dedicated server
(spellstrike_ds -nonet -fast -matches 1), one process per match with its own
sv_seed, and checks each match:

  crash      the server exits with status 0 (no crash, no sanitizer report)
  end        the match ends ("match over") within --max-minutes of game time
  stuck      no bot reports being stuck for 10 s ("bots: ... stuck for 10 s")
  still      no round where no bot moved for 30 s ("bots: anomaly: no bot moved")
  economy    no gold outside 0..cap and no unaffordable buy ("bots: anomaly: ...")
  desync     with --demos K: the first K matches are recorded and re-simulated
             by `demo_verify` (DETERMINISTIC)

--game DIR lays a directory over the content, as the client's -game does:
the map that tools/ci/map_report.py just compiled, for example (its --bots).

--map takes one map, a comma-separated list, or "shipped": the maps of
content/defs/maps.gdf (as tools/ci/mem_check.py reads them) that are compiled
in --base. --matches is per map; the skill matches run on the first map.

Balance (reported, and checked with --check-balance):
  sides      over the --difficulty matches of each map, each side wins 35-65%
             of the rounds (reported per site too: rounds, Covenant share,
             plants, seals; a site above 64% is reported, not failed)
  skill      with --skill-matches N, N more matches of five Hard bots against
             five Easy bots: the Hard bots win >= 80% of the rounds
  utility    over the --difficulty matches, bots of that level throw each
             utility (fog, sunburst, fire, thunder, grave_bell; "bots: NAME
             (LEVEL) throws KIND") at least once per match on average (MVP_PLAN
             M6 and M8 exits); Easy bots throw only fog, so the check needs
             normal or hard. The arsenal v2 utilities (rime, sanctuary, snare)
             are reported, not checked
  items      reported: purchases ("bots: NAME (LEVEL) buys ITEM") and uses
             ("bots: NAME (LEVEL) uses ITEM [alt]") per item per match
  signature  with archetypes on (--archetypes 1, the default: the shipped
             server.cfg), bots of that level raise the Barrier and throw the
             Hex Mark ("bots: NAME (LEVEL) raises the barrier" / "throws the
             hex_mark") at least once per match on average (MVP_PLAN M8)

Usage:
  python3 tools/ci/bot_matches.py --build build/linux-gcc --base build/linux-gcc/base
      [--matches 20] [--map ashford_keep|shipped|a,b] [--difficulty normal] [--rounds 24]
      [--skill-matches 4] [--seed 1000] [--demos 2] [--archetypes 1] [--check-balance] [-j 4]
      [--game DIR] [--json out.json] [--keep-logs DIR]

Output: one line per finding, "match N: [check] message", then
"bot_matches: OK (summary)" or "bot_matches: FAIL (summary)". --json writes
{"tool","ok","summary","duration_s","findings","matches","balance"}.
Exit status: 0 ok, 1 failures, 2 usage or infrastructure error.

Python >= 3.10, stdlib only.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import json
import os
import re
import subprocess
import sys
import tempfile
import time
from dataclasses import dataclass, field
from pathlib import Path

EXE = ".exe" if os.name == "nt" else ""
DIFFICULTIES = {"easy": 0, "normal": 1, "hard": 2}

RE_ROUND = re.compile(r"bots: round (\d+) won by (covenant|wardens): (\d+) easy, (\d+) normal, (\d+) hard")
RE_OVER = re.compile(r"sunder: match over after (\d+) rounds: Covenant (\d+) - Wardens (\d+)")
RE_STUCK = re.compile(r"bots: (.+) stuck for 10 s at")
RE_ANOMALY = re.compile(r"bots: anomaly: (.+)")
RE_THROW = re.compile(r"bots: .+ \((easy|normal|hard)\) throws "
                      r"(fog|sunburst|fire|thunder|grave_bell|rime|sanctuary|snare)$")
UTILITIES = ("fog", "sunburst", "fire", "thunder", "grave_bell")  # checked: at least one per match
NEW_UTILITIES = ("rime", "sanctuary", "snare")  # arsenal v2: reported
RE_PLAY = re.compile(r"bots: round (\d+): covenant \w+, \w+ ([AB]) ")
RE_PLANT = re.compile(r"sunder: the Rift Seed is planted at Nexus ([AB])")
RE_RESULT = re.compile(r"sunder: round (\d+) to the (covenant|wardens) \((\w+)\)")
RE_BUY = re.compile(r"bots: .+ \((?:easy|normal|hard)\) buys (\w+)$")
RE_USE = re.compile(r"bots: .+ \((?:easy|normal|hard)\) uses (\w+)( alt)?$")
MAPS_GDF = Path(__file__).resolve().parents[2] / "content" / "defs" / "maps.gdf"


def shipped_maps(path: Path = MAPS_GDF) -> list[str]:
    """The names of the `map <name> { ... }` statements of maps.gdf, in file order (as mem_check.py)."""
    if not path.is_file():
        return []
    text = re.sub(r"//[^\n]*", "", path.read_text(encoding="utf-8"))
    return re.findall(r"^\s*map\s+([A-Za-z0-9_]+)\s*\{", text, flags=re.MULTILINE)


RE_SIGNATURE = re.compile(r"bots: .+ \((easy|normal|hard)\) (?:raises the|throws the) (barrier|hex_mark)$")
SIGNATURES = ("barrier", "hex_mark")
RE_VERIFY = re.compile(r"playdemo .*: (DETERMINISTIC|MISMATCH|incomplete demo)")


@dataclass
class Match:
    index: int
    seed: int
    kind: str  # "normal" (one difficulty) or "skill" (hard vs easy)
    map: str = ""
    rc: int = 0
    seconds: float = 0.0
    ended: bool = False
    rounds: int = 0
    score: tuple[int, int] = (0, 0)
    side_wins: dict[str, int] = field(default_factory=lambda: {"covenant": 0, "wardens": 0})
    skill_wins: dict[str, int] = field(default_factory=lambda: {"easy": 0, "normal": 0, "hard": 0})
    throws: dict[str, dict[str, int]] = field(
        default_factory=lambda: {d: {u: 0 for u in UTILITIES + NEW_UTILITIES} for d in DIFFICULTIES})
    # Per site: rounds played there (the plant's site, else the Covenant's target), Covenant wins,
    # plants, Seals.
    sites: dict[str, dict[str, int]] = field(
        default_factory=lambda: {s: {"rounds": 0, "covenant": 0, "plants": 0, "seals": 0} for s in "AB"})
    buys: dict[str, int] = field(default_factory=dict)
    uses: dict[str, int] = field(default_factory=dict)
    signatures: dict[str, dict[str, int]] = field(
        default_factory=lambda: {d: {s: 0 for s in SIGNATURES} for d in DIFFICULTIES})
    findings: list[str] = field(default_factory=list)
    demo: str | None = None
    deterministic: bool | None = None


def content_args(a: argparse.Namespace) -> list[str]:
    """Where the server finds the maps and definitions."""
    return ["-basedir", a.base] + (["-game", a.game] if a.game else [])


def has_map(a: argparse.Namespace, name: str) -> bool:
    return any((Path(d) / "maps" / f"{name}.gbsp").is_file() for d in (a.base, a.game) if d)


def ds_command(a: argparse.Namespace, m: Match, userdir: Path) -> list[str]:
    ds = str(Path(a.build) / "bin" / ("spellstrike_ds" + EXE))
    ticks = int(a.max_minutes * 60 * 64)
    cmd = [ds, *content_args(a), "-userdir", str(userdir), "-log", str(userdir / "server.log"),
           "-nonet", "-fast", "-matches", "1",
           "-ticks", str(ticks), "+sv_seed", str(m.seed), "+mp_mode", "sunder",
           "+mp_maxrounds", str(a.rounds), "+mp_archetypes", str(a.archetypes), "+map", m.map or a.map]
    if m.kind == "skill":
        # Five Hard bots and five Easy bots; they keep their skill when the sides swap.
        for i in range(5):
            cmd += ["+bot_add", f"Hard{i + 1}", "sunder", "covenant", "2"]
            cmd += ["+bot_add", f"Easy{i + 1}", "sunder", "wardens", "0"]
    else:
        cmd += ["+bot_difficulty", str(DIFFICULTIES[a.difficulty]), "+mp_bots", "1"]
    if m.demo:
        cmd += ["+record", m.demo]
    return cmd


def parse(m: Match, text: str) -> None:
    target = ""  # this round's site: the Covenant's target, then the plant's
    for line in text.splitlines():
        if r := RE_PLAY.search(line):
            target = r.group(2)
        elif r := RE_PLANT.search(line):
            target = r.group(1)
            m.sites[target]["plants"] += 1
        elif r := RE_RESULT.search(line):
            if target in m.sites:
                m.sites[target]["rounds"] += 1
                m.sites[target]["covenant"] += r.group(2) == "covenant"
                m.sites[target]["seals"] += r.group(3) == "seal"
            target = ""
        elif r := RE_BUY.search(line.rstrip()):
            m.buys[r.group(1)] = m.buys.get(r.group(1), 0) + 1
        elif r := RE_USE.search(line.rstrip()):
            key = r.group(1) + (" alt" if r.group(2) else "")
            m.uses[key] = m.uses.get(key, 0) + 1
        elif r := RE_ROUND.search(line):
            m.side_wins[r.group(2)] += 1
            for skill, n in zip(("easy", "normal", "hard"), (r.group(3), r.group(4), r.group(5))):
                if int(n) >= 3:
                    m.skill_wins[skill] += 1
        elif r := RE_THROW.search(line.rstrip()):
            m.throws[r.group(1)][r.group(2)] += 1
        elif r := RE_SIGNATURE.search(line.rstrip()):
            m.signatures[r.group(1)][r.group(2)] += 1
        elif r := RE_OVER.search(line):
            m.ended = True
            m.rounds = int(r.group(1))
            m.score = (int(r.group(2)), int(r.group(3)))
        elif r := RE_STUCK.search(line):
            m.findings.append(f"[stuck] {r.group(1)} was stuck for 10 s: {line.strip()}")
        elif r := RE_ANOMALY.search(line):
            check = "still" if "no bot moved" in line else "economy"
            m.findings.append(f"[{check}] {r.group(1)}")
        elif "AddressSanitizer" in line or "runtime error:" in line:
            m.findings.append(f"[crash] sanitizer: {line.strip()}")


def verify_demo(a: argparse.Namespace, m: Match, userdir: Path) -> None:
    ds = str(Path(a.build) / "bin" / ("spellstrike_ds" + EXE))
    p = subprocess.run([ds, *content_args(a), "-userdir", str(userdir), "-nonet", "-ticks", "1",
                        "+demo_verify", m.demo, "+quit"], capture_output=True, text=True, timeout=a.timeout)
    r = RE_VERIFY.search(p.stdout + p.stderr)
    m.deterministic = bool(r and r.group(1) == "DETERMINISTIC")
    if not m.deterministic:
        m.findings.append(f"[desync] demo_verify {m.demo}: {r.group(1) if r else 'no result'}")


def run_match(a: argparse.Namespace, m: Match) -> Match:
    with tempfile.TemporaryDirectory(prefix="bot_matches_") as tmp:
        userdir = Path(tmp)
        t0 = time.monotonic()
        try:
            p = subprocess.run(ds_command(a, m, userdir), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                               timeout=a.timeout)
        except subprocess.TimeoutExpired:
            m.findings.append(f"[end] the server ran longer than {a.timeout} s (hung)")
            return m
        m.seconds = time.monotonic() - t0
        m.rc = p.returncode
        # The log file keeps the order of the lines; sanitizer reports only reach stderr.
        log = userdir / "server.log"
        text = log.read_text(encoding="utf-8", errors="replace") if log.is_file() else p.stdout
        text += "".join(line + "\n" for line in p.stdout.splitlines() if "Sanitizer" in line or "runtime error" in line)
        if a.keep_logs:
            Path(a.keep_logs).mkdir(parents=True, exist_ok=True)
            (Path(a.keep_logs) / f"match_{m.index:02d}_{m.kind}_{m.map}.log").write_text(text, encoding="utf-8")
        parse(m, text)
        if m.rc != 0:
            m.findings.append(f"[crash] exit status {m.rc}")
        if not m.ended:
            m.findings.append(f"[end] the match did not end within {a.max_minutes} minutes of game time")
        if m.demo and m.rc == 0:
            verify_demo(a, m, userdir)
    return m


def share(wins: int, total: int) -> float:
    return 100.0 * wins / total if total else 0.0


def map_balance(a: argparse.Namespace, name: str, normal: list[Match]) -> tuple[dict, list[str]]:
    """One map's sides and sites."""
    findings = []
    cov = sum(m.side_wins["covenant"] for m in normal)
    war = sum(m.side_wins["wardens"] for m in normal)
    result: dict = {"covenant_rounds": cov, "wardens_rounds": war,
                    "covenant_percent": round(share(cov, cov + war), 1), "sites": {}}
    if a.check_balance and cov + war and not 35.0 <= share(cov, cov + war) <= 65.0:
        findings.append(f"balance: [sides] {name}: the Covenant won {share(cov, cov + war):.1f}% of {cov + war} "
                        f"rounds (35-65% expected at {a.difficulty})")
    for site in "AB":
        t = {k: sum(m.sites[site][k] for m in normal) for k in ("rounds", "covenant", "plants", "seals")}
        t["covenant_percent"] = round(share(t["covenant"], t["rounds"]), 1)
        result["sites"][site] = t
    return result, findings


def balance(a: argparse.Namespace, matches: list[Match]) -> tuple[dict, list[str]]:
    findings = []
    normal = [m for m in matches if m.kind == "normal"]
    cov = sum(m.side_wins["covenant"] for m in normal)
    war = sum(m.side_wins["wardens"] for m in normal)
    result = {"covenant_rounds": cov, "wardens_rounds": war, "covenant_percent": round(share(cov, cov + war), 1)}
    maps = sorted({m.map for m in normal if m.map})
    if maps:
        result["maps"] = {}
        for name in maps:
            result["maps"][name], f = map_balance(a, name, [m for m in normal if m.map == name])
            findings += f
    elif a.check_balance and cov + war and not 35.0 <= share(cov, cov + war) <= 65.0:
        findings.append(f"balance: [sides] the Covenant won {share(cov, cov + war):.1f}% of {cov + war} rounds "
                        f"(35-65% expected at {a.difficulty})")
    if normal:
        per_match = {u: round(sum(m.throws[a.difficulty][u] for m in normal) / len(normal), 2) for u in UTILITIES}
        result["throws_per_match"] = per_match
        result["new_throws_per_match"] = {
            u: round(sum(m.throws[a.difficulty].get(u, 0) for m in normal) / len(normal), 2) for u in NEW_UTILITIES}
        items = sorted({k for m in normal for k in m.buys} | {k for m in normal for k in m.uses})
        result["items_per_match"] = {
            k: {"buys": round(sum(m.buys.get(k, 0) for m in normal) / len(normal), 2),
                "uses": round(sum(m.uses.get(k, 0) for m in normal) / len(normal), 2)} for k in items}
        if a.check_balance and a.difficulty != "easy":
            for u, n in per_match.items():
                if n < 1.0:
                    findings.append(f"balance: [utility] {a.difficulty} bots threw {u} {n:.2f} times per match "
                                    f"(>= 1 expected)")
        if a.archetypes:
            sig = {s: round(sum(m.signatures[a.difficulty][s] for m in normal) / len(normal), 2) for s in SIGNATURES}
            result["signatures_per_match"] = sig
            for s, n in sig.items():
                if a.check_balance and n < 1.0:
                    findings.append(f"balance: [signature] {a.difficulty} bots cast {s} {n:.2f} times per match "
                                    f"(>= 1 expected)")
    skill = [m for m in matches if m.kind == "skill"]
    if skill:
        hard = sum(m.skill_wins["hard"] for m in skill)
        easy = sum(m.skill_wins["easy"] for m in skill)
        result.update(hard_rounds=hard, easy_rounds=easy, hard_percent=round(share(hard, hard + easy), 1))
        if a.check_balance and share(hard, hard + easy) < 80.0:
            findings.append(f"balance: [skill] Hard bots won {share(hard, hard + easy):.1f}% of {hard + easy} "
                            f"rounds against Easy bots (>= 80% expected)")
    return result, findings


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--build", required=True, help="build directory with bin/spellstrike_ds")
    ap.add_argument("--base", required=True, help="compiled content (base/)")
    ap.add_argument("--game", default="", help="a directory laid over --base (its maps/, defs/ ... come first)")
    ap.add_argument("--map", default="ashford_keep")
    ap.add_argument("--matches", type=int, default=20)
    ap.add_argument("--difficulty", choices=sorted(DIFFICULTIES), default="normal")
    ap.add_argument("--rounds", type=int, default=24, help="mp_maxrounds (24 = MR12)")
    ap.add_argument("--skill-matches", type=int, default=0, help="extra Hard-vs-Easy matches")
    ap.add_argument("--seed", type=int, default=1000,
                    help="sv_seed of the first match (the next ones count up; skill matches start 1000 higher)")
    ap.add_argument("--demos", type=int, default=0, help="record and verify the first N matches")
    ap.add_argument("--max-minutes", type=float, default=90.0, help="game time a match may take")
    ap.add_argument("--timeout", type=float, default=600.0, help="wall-clock seconds per server process")
    ap.add_argument("--archetypes", type=int, choices=(0, 1), default=1,
                    help="mp_archetypes (1: passives and signatures, as server.cfg; 0: the Classic rule set)")
    ap.add_argument("--check-balance", action="store_true", help="fail on the side and skill balance checks")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--json")
    ap.add_argument("--keep-logs", help="write each server log to this directory")
    a = ap.parse_args()
    ds = Path(a.build) / "bin" / ("spellstrike_ds" + EXE)
    names = shipped_maps() if a.map == "shipped" else [n for n in a.map.split(",") if n]
    compiled = [n for n in names if has_map(a, n)]
    for n in names:
        if n not in compiled:
            print(f"bot_matches: {n} is not compiled in {a.base}: skipped", file=sys.stderr)
    if not ds.is_file() or not compiled:
        print(f"bot_matches: missing {ds} or the compiled maps {names} in {a.base}/maps", file=sys.stderr)
        return 2
    a.map = compiled[0]

    t0 = time.monotonic()
    plan = []
    for k, name in enumerate(compiled):
        plan += [Match(len(plan) + i, a.seed + 100 * k + i, "normal", name) for i in range(a.matches)]
    plan += [Match(len(plan) + i, a.seed + 1000 + i, "skill", compiled[0]) for i in range(a.skill_matches)]
    for m in plan[:a.demos]:
        m.demo = f"bot_match_{m.index:02d}"
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, a.jobs)) as pool:
        matches = list(pool.map(lambda m: run_match(a, m), plan))

    findings = [f"match {m.index} (seed {m.seed}, {m.kind}): {f}" for m in matches for f in m.findings]
    bal, bal_findings = balance(a, matches)
    findings += bal_findings
    for f in findings:
        print(f)
    rounds = sum(m.rounds for m in matches)
    summary = (f"{len(matches)} match(es), {sum(m.ended for m in matches)} ended, {rounds} rounds; "
               f"covenant {bal['covenant_percent']}% of rounds at {a.difficulty}")
    for name, mb in bal.get("maps", {}).items():
        sites = ", ".join(f"{s} {t['covenant_percent']}% of {t['rounds']} ({t['plants']} plants, {t['seals']} seals)"
                          for s, t in mb["sites"].items())
        summary += f"; {name} {mb['covenant_percent']}% ({sites})"
    if "hard_percent" in bal:
        summary += f"; hard beat easy in {bal['hard_percent']}% of rounds"
    if "throws_per_match" in bal:
        summary += "; throws per match " + " ".join(f"{u} {n:g}" for u, n in bal["throws_per_match"].items())
    if "signatures_per_match" in bal:
        summary += "; signatures per match " + " ".join(f"{s} {n:g}" for s, n in bal["signatures_per_match"].items())
    if a.demos:
        summary += f"; {sum(1 for m in matches if m.deterministic)} of {a.demos} demo(s) deterministic"
    ok = not findings
    print(f"bot_matches: {'OK' if ok else 'FAIL'} ({summary}, {time.monotonic() - t0:.0f} s)")
    if a.json:
        Path(a.json).write_text(json.dumps({
            "tool": "bot_matches", "ok": ok, "summary": summary, "duration_s": round(time.monotonic() - t0, 1),
            "findings": findings, "balance": bal,
            "matches": [{"index": m.index, "seed": m.seed, "kind": m.kind, "rc": m.rc, "ended": m.ended,
                         "rounds": m.rounds, "score": m.score, "side_wins": m.side_wins,
                         "skill_wins": m.skill_wins, "throws": m.throws, "signatures": m.signatures,
                         "map": m.map, "sites": m.sites, "buys": m.buys, "uses": m.uses,
                         "seconds": round(m.seconds, 1),
                         "deterministic": m.deterministic, "findings": m.findings} for m in matches],
        }, indent=2) + "\n", encoding="utf-8")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
