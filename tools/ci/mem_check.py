#!/usr/bin/env python3
"""Memory check of the 2 GB system target: the client's benchmark on each map with a full match of ten players.

Checks peak resident memory (which includes the software renderer's buffers under Xvfb), the memory the engine tracks,
and each category's budget by memory tag (engine/core/memory.h, mem_tag_name). Memory does not depend on the machine's
speed, so this gates everywhere.
"""
from __future__ import annotations

import json
import re
import shutil

from common import arguments, binary, main_status, map_list, need_display, parse, run

RSS_MB, TRACKED_MB, BOTS = 640, 480, 9
BUDGETS_MB: dict[str, tuple[int, tuple[str, ...]]] = {
    "engine core": (32, ("core", "console")),
    "map data": (64, ("map",)),  # a listen server holds the map twice
    "world textures": (64, ("render.textures",)),
    "lightmaps": (32, ("render.lightmaps",)),
    "models": (64, ("models",)),
    "effects": (24, ("effects",)),
    "audio": (64, ("audio.sfx", "audio.stream")),
    "ui": (16, ("ui",)),
    "network": (8, ("network", "demo")),
    "render buffers": (32, ("render.buffers",)),
    "game": (16, ("game",)),
}
UNCHECKED_TAGS = {"temp", "tools"}  # load buffers freed after a load, and offline tools


def usage(bench: dict, rss_mb: float) -> dict[str, tuple[float, int]]:
    """Name -> (used MB, budget MB) from a benchmark result."""
    tags = bench["mem_tags_mb"]
    rows = {name: (sum(tags.get(t, 0.0) for t in names), budget) for name, (budget, names) in BUDGETS_MB.items()}
    known = UNCHECKED_TAGS.union(*(names for _, names in BUDGETS_MB.values()))
    rows |= {f"tag '{t}' without a budget": (mb, 0) for t, mb in tags.items() if t not in known}
    rows["tracked"] = (max(bench["mem_tracked_mb"], bench["peak_mem_mb"]), TRACKED_MB)
    rows["peak RSS"] = (rss_mb, RSS_MB)
    return rows


def main() -> int:
    ap = arguments(__doc__)
    ap.add_argument("--maps", default="shipped", help="comma-separated maps, or shipped (default)")
    ap.add_argument("--seconds", type=int, default=5, help="benchmark seconds per map")
    a, rep = parse(ap)
    need_display()
    table: dict[str, dict[str, tuple[float, int]]] = {}
    for name in map_list(a.maps, [a.build / "base"]):
        out = a.out / name
        shutil.rmtree(out, ignore_errors=True)
        p = run([binary(a.build, "spellstrike"), "-basedir", a.build / "base", "-userdir", out / "user", "-width", 1280,
                 "-height", 720, "-windowed", "-nomessagebox", "-benchmap", name, "-benchseconds", a.seconds,
                 "+mp_mode", "sunder", "+mp_bots", "1", "+mp_team_size", "5"], out, 120 + a.seconds)
        result = out / "user" / "benchmarks" / f"{name}.json"
        problems = [] if p.code == 0 and result.is_file() else [f"exit status {p.code}, or no benchmark result"]
        if not problems:
            bench = json.loads(result.read_text(encoding="utf-8"))
            table[name] = usage(bench, p.rss_mb or bench["rss_peak_mb"])
            problems = [f"{k}: {mb:.1f} MB, budget {limit}" for k, (mb, limit) in table[name].items() if mb > limit]
        bots = len(re.findall(r"^bot_add: ", p.log, re.M))
        problems += [] if bots >= BOTS else [f"{bots} bots joined, the match needs {BOTS}"]
        for problem in problems:
            rep.fail(f"{name}: {problem} (log {out})")
    rep.say(f"{'MB':16} " + " ".join(f"{name:>16}" for name in table))
    for row in dict.fromkeys(row for rows in table.values() for row in rows):
        rep.say(f"{row:16} " + " ".join(f"{rows.get(row, (0,))[0]:16.1f}" for rows in table.values()))
    peak = max((rows["peak RSS"][0] for rows in table.values()), default=0)
    return rep.finish(f"{len(table)} maps, peak RSS at most {peak:.0f} MB of {RSS_MB}", maps=table)


if __name__ == "__main__":
    main_status(main)
