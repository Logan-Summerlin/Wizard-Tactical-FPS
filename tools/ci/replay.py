#!/usr/bin/env python3
"""Replay regression: re-simulates the committed demos and compares their state dumps within tolerance.

  scenarios  tests/golden/replay/*.gdem, by the build's grim_tests_replay (no compiled content needed)
  content    tests/golden/replay/content/*.gdem on the compiled maps, by spellstrike_ds +replay_check; a demo whose
             map is not compiled is reported as skipped

The checkpoints within tolerance are the gate. Tick hashes that differ from the recording (another compiler, a relit
map) are only reported. Goldens change on purpose only: --update --reason "..." records them again, then checks them.
"""
from __future__ import annotations

import re
from pathlib import Path

from common import CONTENT, ROOT, InfraError, Report, arguments, binary, main_status, parse, run

GOLDEN = ROOT / "tests" / "golden" / "replay" / "content"
# Demos recorded on compiled maps by a route bot: name -> (map, route, seconds).
RECORDINGS = {"bhop_ashford_mvp": ("ashford_mvp", "bhop", 16), "bhop_lab_movement": ("lab_movement", "bhop", 20)}


def scenarios(rep: Report, build: Path, out: Path, reason: str) -> None:
    env = {"GRIM_REPLAY_ACTUAL_DIR": str(out)}
    if reason:
        env["GRIM_REPLAY_UPDATE_REASON"] = reason
    p = run([binary(build, "grim_tests_replay"), "--no-intro", *(["--update-goldens"] if reason else [])],
            out / "scenarios", 900, env)
    summary = re.search(r"\[doctest\] test cases:.*", p.log)
    rep.say(f"scenarios: {summary.group(0) if summary else 'no result'}")
    if p.code != 0 or not summary:
        errors = re.findall(r"^\S+:\d+: (?:FATAL )?ERROR: .*(?:\n  .*)*", p.log, re.M)
        rep.fail(f"scenarios: exit status {p.code}, log {out / 'scenarios'}\n" + "\n".join(errors[:5]))


def without_provenance(path: Path) -> str:
    """A checkpoint file without the header lines that say who recorded it and why."""
    return re.sub(r"^(?:reason|recorded_by) .*\n", "", path.read_text(encoding="utf-8"), flags=re.M)


def record(rep: Report, server: list, out: Path, reason: str) -> None:
    """Records the content demos again; a recording that equals the committed golden leaves its files alone."""
    for name, (map_name, route, seconds) in RECORDINGS.items():
        demo, golden = GOLDEN / f"{name}.gdem", GOLDEN / f"{name}.checkpoints"
        interval = re.search(r"^interval (\d+)", golden.read_text(encoding="utf-8"), re.M).group(1)
        d = out / f"record_{name}"
        new_demo, new_golden = d / "user" / "demos" / demo.name, d / golden.name
        p = run([*server, "-userdir", d / "user", "-content", CONTENT, "+demo_bot", map_name, route, seconds, name,
                 "+replay_checkpoints", new_demo, new_golden, interval, reason, "+quit"], d)
        if p.code != 0 or "DETERMINISTIC" not in p.log or not new_golden.is_file():
            rep.fail(f"{name}: recording failed (exit status {p.code}), log {d}")
        elif demo.read_bytes() != new_demo.read_bytes() or without_provenance(golden) != without_provenance(new_golden):
            demo.write_bytes(new_demo.read_bytes())
            golden.write_bytes(new_golden.read_bytes())
            rep.say(f"{name}: recorded")


def content(rep: Report, server: list, out: Path) -> int:
    demos = sorted(GOLDEN.glob("*.gdem"))
    checks = [a for d in demos for a in ("+replay_check", d, d.with_suffix(".checkpoints"), out / f"{d.stem}.actual")]
    p = run([*server, "-userdir", out / "user", *checks, "+quit"], out / "content", 900)
    skipped = 0
    for demo in demos:
        lines = [ln.split("replay_check: ", 1)[1] for ln in p.log.splitlines() if "replay_check: " in ln
                 and str(demo).replace(" ", "_") in ln.replace(" ", "_")]
        result = next((dict(t.split("=", 1) for t in ln.split()[1:]) for ln in lines if ln.startswith("RESULT ")), {})
        status = result.get("status", "missing")
        skipped += status == "skipped"
        rep.say(f"{demo.stem}: {status}, {result.get('checkpoints', 0)} checkpoints, "
                f"{result.get('hash_mismatches', 0)} of {result.get('ticks', 0)} tick hashes differ")
        if status not in ("pass", "skipped"):
            rep.fail(f"{demo.stem}: {status} ({result.get('check', 'no result')})\n" + "\n".join(lines))
    if p.code != 0:
        rep.fail(f"spellstrike_ds: exit status {p.code}, log {out / 'content'}")
    return skipped


def main() -> int:
    ap = arguments(__doc__)
    ap.add_argument("--update", action="store_true", help="record the goldens again (needs --reason)")
    ap.add_argument("--reason", default="", help="why the goldens change; written into their headers")
    a, rep = parse(ap)
    if a.update != bool(a.reason.strip()) or '"' in a.reason:
        raise InfraError('--update and --reason "..." (without double quotes) go together')
    server = [binary(a.build, "spellstrike_ds"), "-basedir", a.build / "base", "-nonet", "-fast"]
    if a.update:
        scenarios(rep, a.build, a.out, a.reason)
        record(rep, server, a.out, a.reason)
    scenarios(rep, a.build, a.out, "")
    skipped = content(rep, server, a.out)
    return rep.finish(f"{len(RECORDINGS)} content demos, {skipped} skipped")


if __name__ == "__main__":
    main_status(main)
