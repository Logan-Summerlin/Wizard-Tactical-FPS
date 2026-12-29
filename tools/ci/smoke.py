#!/usr/bin/env python3
"""End-to-end smoke test of a build with content: the client, modelview and the dedicated server, one process per step.

  client_<map>     flies the benchmark path of each map with graphics validation on and takes a screenshot: exit 0, no
                   error line, no validation error, no missing asset, frames > 0, peak memory under --max-rss-mb
  selftest         negative control: r_gfx_selftest under -gfxstrict must exit 3 with exactly one validation error
  modelview        models, animation, effects and a viewmodel on the first map, with a screenshot
  modelview_bench  the stress scene
  two_worlds       ten bots on one map, then on another in the same process, then a restart: nothing of the old world may
                   be used in the new one
  items            every item is held once; no model may be read from the disk after the map is ready
  server           spellstrike_ds on a loopback port for 5 s
  timedemo         the first demo of base/demos
"""
from __future__ import annotations

import json
import re
import shutil
from pathlib import Path
from typing import Any

from common import CONTENT, arguments, binary, main_status, map_list, need_display, parse, run, shipped_maps

TEST_MAPS = ("gb_box", "lab_movement", "ashford_gb", "ashford_mvp")
MODELVIEW = ("mv_model characters/blockout 4", "mv_anim run all", "mv_team ember all", "mv_props",
             "mv_fx explosion_fire", "mv_beam", "mv_fireball", "mv_storm", "mv_dlight 1 0.5 0.2 300",
             "mv_viewmodel viewmodels/v_fireball_staff idle", "wait 60", "screenshot shot", "wait 2", "quit")


# The client logs this when the models of a map are in memory.
MODELS_READY = "client: models of the map are loaded"


def frames(report: Path) -> int:
    return int(json.loads(report.read_text(encoding="utf-8")).get("frames", 0)) if report.is_file() else 0


def blank(screenshot: Path) -> str:
    from PIL import Image, ImageStat

    if not screenshot.is_file():
        return "no screenshot"
    with Image.open(screenshot) as im:
        return "the screenshot is blank" if ImageStat.Stat(im.convert("L")).stddev[0] < 2.0 else ""


def main() -> int:
    ap = arguments(__doc__)
    ap.add_argument("--maps", default=",".join([*TEST_MAPS, *shipped_maps()]))
    ap.add_argument("--seconds", type=int, default=4, help="benchmark seconds per map")
    # An early warning well under the ceiling that mem_check.py holds with ten players.
    ap.add_argument("--max-rss-mb", type=float, default=400.0)
    ap.add_argument("--steps", default="", help="comma-separated steps (default: all)")
    a, rep = parse(ap)
    need_display()
    base = a.build / "base"
    maps = map_list(a.maps, [base])
    client = [binary(a.build, "spellstrike"), "-windowed", "-nomessagebox"]
    modelview = [binary(a.build, "modelview")]
    items = re.findall(r"^item (\w+)", (CONTENT / "defs" / "items.gdf").read_text(encoding="utf-8"), re.M)
    demo = min((base / "demos").glob("*.gdem")).stem
    match = "+mp_mode sunder +mp_bots 1 +mp_archetypes 1 +mp_match_countdown 0 +mp_freezetime 0".split()
    scene = [w for c in MODELVIEW for w in ("+" + c).split()]
    steps: dict[str, list[Any]] = {
        **{f"client_{m}": [*client, "-benchmap", m, "-benchseconds", a.seconds, "+screenshot", "shot"] for m in maps},
        "selftest": [*client, "+sv_cheats", "1", "+r_gfx_selftest", "+wait", "5", "+quit"],
        "modelview": [*modelview, "-map", maps[0], *scene],
        "modelview_bench": [*modelview, "-bench", "120"],
        "two_worlds": [*client, "-nosound", *match, "+map", maps[0], "+wait", "150", "+map", maps[-1], "+wait", "150",
                       "+map_restart", "+wait", "100", "+screenshot", "shot", "+wait", "2", "+quit"],
        "items": [*client, "-nosound", "+developer", "1", "+sv_cheats", "1", "+map", maps[0], "+wait", "30",
                  *(w for i in items for w in ("+give", i, "+wait", "4")), "+quit"],
        "server": [binary(a.build, "spellstrike_ds"), "-ip", "127.0.0.1", "-port", "0", "-ticks", "320", "+map",
                   maps[0]],
        "timedemo": [*client, "+timedemo", demo],
    }
    selected = [n for n in steps if not a.steps or n in a.steps.split(",") or n.split("_")[0] in a.steps.split(",")]
    for name in selected:
        out = a.out / name
        shutil.rmtree(out, ignore_errors=True)
        user = out / "user"
        graphics = [] if name == "server" else ["-width", "1280", "-height", "720", "-gfxdebug", "-gfxstrict"]
        exe, *rest = steps[name]
        p = run([exe, "-basedir", base, "-userdir", user, *graphics, *rest], out, 120 + a.seconds)
        problems = p.problems(3 if name == "selftest" else 0)
        note = ""
        if name == "selftest":
            problems += [] if p.gfx_errors == 1 else [f"{p.gfx_errors} validation errors, expected exactly 1"]
        elif name != "server":
            problems += p.render_problems()
        if name.startswith("client_") or name in ("modelview", "two_worlds"):
            problems += filter(None, [blank(user / "screenshots" / "shot.png")])
        if name.startswith("client_") or name == "timedemo":
            result = f"timedemo_{demo}.json" if name == "timedemo" else f"{name.removeprefix('client_')}.json"
            n = frames(user / "benchmarks" / result)
            note = f", {n} frames"
            problems += [] if n > 0 else ["no benchmark with frames > 0"]
        if name == "items":
            _, ready, after = p.log.partition(MODELS_READY)
            late = re.findall(r"models: loaded (\S+)", after)
            problems += [] if ready else ["the client did not say that the models are loaded"]
            problems += [f"{m} was loaded in the round" for m in late]
        if name == "modelview_bench" and not re.search(r"modelview bench: \d+ frames", p.log):
            problems.append("no benchmark summary")
        if p.rss_mb and p.rss_mb > a.max_rss_mb and name not in ("server", "two_worlds"):
            problems.append(f"peak memory {p.rss_mb:.0f} MB, at most {a.max_rss_mb:.0f} expected")
        rep.say(f"{name}: {p.seconds:.1f} s, peak {p.rss_mb or 0:.0f} MB{note}")
        for problem in problems:
            rep.fail(f"{name}: {problem} (log {out})")
    return rep.finish(f"{len(selected)} steps")


if __name__ == "__main__":
    main_status(main)
