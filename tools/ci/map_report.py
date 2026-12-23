#!/usr/bin/env python3
"""One map, one report: compile a map in a scratch directory and say whether
it is good (PREALPHA_PLAN §4.4, §4.5, §6; docs/design/map-design-principles.md).

Input is a layout (a module name in tools/content_gen/mapgen/layouts, a path
to a layout .py file that exposes ``build()`` and ``NAME``, registered or
not) or a .map file. Nothing in content/ or build/ is written: the map, its
textures and the pictures go to --out.

Steps and checks:

  source     entities against spellstrike.fgd and the entity schema
             (grimc entities); spawns (5 per team) inside their buy zones;
             two sites; info_map_params round time 100 and its sky;
             one light_environment at most; at most one timed gate, opening
             within 12 s (P19); at most two breakables (P29); hint
             counts of map-rules.md (plant spots, Warden holds, Covenant
             post-plants, retakes per site; chokes, sniper spots); cover
             and ledge heights (P22/P32: no 41-55 or 57-79 tops); doorway
             widths and heights from the layout's air boxes (P7); the
             skill-route trim (P23); lights per site warm A / cool B (P37);
             room and yard sizes (P47: no massive rooms); texture variety
             (P48); sky heights (P41); detail share (P42)
  compile    grimc bridge (ericw-tools), as tools/build_content.py does;
             a leak or a tool warning fails. A second report in the same --out
             skips the steps whose input did not change (grimc --reuse):
             moving a spawn or a hint takes seconds, a light the lighting
             alone; --full compiles everything
  validate   grimc validate with the project's budget profile (map data,
             lightmap pages, entities, PVS, navmesh); the brightness band:
             mean luxel 85-150 (128 = full bright)
  light      from the compiled BSP: no more than 1% of the playable-floor
             luxels below 22% (byte 28.2), the darkest floor spots with
             their positions, blown-out luxels, the floor colour on each
             site (A warm, B cool), the floor materials near each site (P38)
  sight      no line of sight between the two buy zones (eye height, every
             64 u), nor from a spawn point into the other buy zone; func_wall
             grates and windows count as open (PREALPHA_PLAN §4.2); no
             spawn point looks at a wall less than 320 u away
  envelope   the extent of the playable floor: long side 2,700-4,300 u,
             short side 2,100-3,600 u (§4.2)
  rules      the game's map rules: spellstrike_ds +map X +map_rules; a
             build without the command reports "not available in this
             build" (not a failure)
  bots       with --bots N: N headless bot matches on this compile
             (tools/ci/bot_matches.py, Normal bots, 24 rounds, about 10 s a
             match). A crash, a stuck bot or a round where nobody moves
             fails; the Covenant's share of the rounds, in all and per
             site, is reported and warned about outside 35-65% (sites:
             over 64%)
  pictures   pace.png (who reaches each place first when both teams rush,
             the front, the engagement areas with the time of the first
             sight), plan.png (rooms, spawns, sites, hints, lights, the viewpoints),
             eye-level screenshots from each spawn, each site, the mid
             choke and every sniper and choke hint (xvfb-run + spellstrike,
             one process at a time) and a contact sheet, contact.png

Usage:
  python3 tools/ci/map_report.py velthar_spire [--out DIR] [--fast]
  python3 tools/ci/map_report.py path/to/layout.py --out /tmp/r --json /tmp/r/report.json
  python3 tools/ci/map_report.py content/maps/ashford_keep.map --no-shots --bots 8

Options: --bin DIR (spellstrike, spellstrike_ds, grimc, texc; default
build/stable/bin), --base DIR (compiled MVP content; default build/stable/base),
--ericw DIR, --threads N, --fast (vis -fast, no -extra4 / -bounce),
--full, --bots N, --bots-seed S, --no-shots, --size WxH, --json PATH.

Output: one line per finding, "map_report: [check] severity: message", the
report sections, then "map_report: OK (summary)" or "map_report: FAIL
(summary)". --json writes {"tool","ok","summary","duration_s","findings",
"metrics","rules","pictures"}. Exit status: 0 ok, 1 failures, 2 usage or
infrastructure error.

Python >= 3.10 with numpy and Pillow (the map generator's dependencies).
"""
from __future__ import annotations

import argparse
import importlib
import importlib.util
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Sequence

ROOT = Path(__file__).resolve().parents[2]
CONTENT_GEN = ROOT / "tools" / "content_gen"
sys.path.insert(0, str(CONTENT_GEN))

TOOL = "map_report"
EXE = ".exe" if os.name == "nt" else ""

#: Visibility rules (PREALPHA_PLAN §6). Luxel bytes: 128 = full bright.
LIGHT_FLOOR = 0.22 * 128.0
MAX_DARK_PERCENT = 1.0
MEAN_BAND = (85.0, 150.0)
BLOWN = 250.0
#: A room's or site's floor mean (luxel bytes): darker reads as a dark corner, brighter as glare.
ROOM_BAND = (70.0, 175.0)
#: P33: brightest-to-darkest lit ratio in a combat area (5th to 95th percentile of its floor luxels).
MAX_CONTRAST = 4.0
MAX_BLOWN_PERCENT = 1.0
#: Size bands (PREALPHA_PLAN §4.2).
LONG_SIDE = (2700.0, 4300.0)
SHORT_SIDE = (2100.0, 3600.0)
#: P47: the largest room and yard (longest side, floor area). Air boxes joined by an opening wider
#: than ROOM_JOIN are one room.
MAX_ROOM = (1152.0, 1_000_000.0)
MAX_YARD = (1408.0, 1_500_000.0)
ROOM_JOIN = 448.0
#: P48: a map draws at least this many different textures.
MIN_TEXTURES = 28

# A spawn point's own view: through a doorway, not at the wall of its room (u).
MIN_SPAWN_VIEW = 320.0

# --bots: the Covenant's share of the rounds, and of one site's (docs/design/bots.md 10; %).
BOT_COVENANT_SHARE = (35.0, 65.0)
BOT_SITE_SHARE = 64.0
BOT_ROUNDS_FOR_BALANCE = 100  # below, chance moves the shares by more than the band
EYE = 64.0
#: Cover and ledge tops players must not meet (P22, P32): heights above the floor.
ODD_HEIGHTS = ((41, 55), (57, 79))
SPAWNS_PER_TEAM = 5

CONTENTS_SOLID, CONTENTS_SKY = -2, -6
NODRAW = {"clip", "skip", "hint", "trigger", "origin", "nodraw"}
LUMPS = ["entities", "planes", "textures", "vertexes", "visibility", "nodes", "texinfo", "faces", "lighting",
         "clipnodes", "leafs", "marksurfaces", "edges", "surfedges", "models"]

RE_RULE = re.compile(r"map_rules: (?P<key>[^=\[\]]+?) = (?P<value>.*?)(?: \[(?P<lo>[^\]]*?)\.\.(?P<hi>[^\]]*?)\])?"
                     r" (?P<status>PASS|FAIL)\s*$")
RE_RULES_END = re.compile(r"map_rules: (?P<status>PASS|FAIL)(?: \((?P<n>\d+) rule\(s\)\))?\s*$")
RE_UNKNOWN = re.compile(r'[Uu]nknown command "?map_rules"?')
RE_LIGHT_FLOOR = re.compile(r"light floor: (\d+) of (\d+) luxels below ([\d.]+) \(([\d.]+)%, limit ([\d.]+)%\); "
                            r"min ([\d.]+), mean ([\d.]+)")


class InfraError(Exception):
    """Missing binaries, tools or a broken input (exit 2)."""


# ---------------------------------------------------------------------------
# Report (tools/ci output contract)
# ---------------------------------------------------------------------------

@dataclass
class Report:
    findings: list[dict[str, Any]] = field(default_factory=list)
    metrics: dict[str, Any] = field(default_factory=dict)
    rules: dict[str, Any] = field(default_factory=dict)
    pictures: list[str] = field(default_factory=list)
    lines: list[str] = field(default_factory=list)

    def add(self, severity: str, check: str, message: str) -> None:
        self.findings.append({"severity": severity, "check": check, "message": message})

    def check(self, ok: bool, check: str, message: str, severity: str = "error") -> bool:
        if not ok:
            self.add(severity, check, message)
        return ok

    def say(self, text: str) -> None:
        self.lines.append(text)

    def errors(self) -> int:
        return sum(1 for f in self.findings if f["severity"] == "error")


# ---------------------------------------------------------------------------
# map_rules output (the game's dedicated-server command)
# ---------------------------------------------------------------------------

def parse_map_rules(log: str) -> dict[str, Any]:
    """Parse ``spellstrike_ds ... +map_rules`` output.

    Returns ``{"available": bool, "ok": bool | None, "failed": int,
    "rules": [{"key", "value", "lo", "hi", "pass"}], "reason": str}``.
    ``available`` is False when the build does not know the command (or
    printed no verdict); ``ok`` is the final verdict when there is one."""
    out: dict[str, Any] = {"available": False, "ok": None, "failed": 0, "rules": [], "reason": ""}
    if RE_UNKNOWN.search(log):
        out["reason"] = "not available in this build"
        return out
    verdict = None
    for raw in log.splitlines():
        line = raw.rstrip()
        m = RE_RULES_END.search(line)
        if m:
            verdict = m
            continue
        m = RE_RULE.search(line)
        if m:
            out["rules"].append({"key": m["key"].strip(), "value": m["value"].strip(),
                                 "lo": None if m["lo"] is None else m["lo"].strip(),
                                 "hi": None if m["hi"] is None else m["hi"].strip(),
                                 "pass": m["status"] == "PASS"})
    if verdict is None:
        out["reason"] = "no map_rules verdict in the server output"
        out["available"] = bool(out["rules"])
        out["failed"] = sum(1 for r in out["rules"] if not r["pass"])
        return out
    out["available"] = True
    out["ok"] = verdict["status"] == "PASS"
    listed = sum(1 for r in out["rules"] if not r["pass"])
    out["failed"] = int(verdict["n"]) if verdict["n"] else listed
    return out


def parse_map_pace(log: str) -> tuple[list[list[float]], list[dict[str, Any]]]:
    """The places and the engagement areas of ``+map_pace`` (game/server/map_rules.h, map_pace_write)."""
    num = r"(-?\d+(?:\.\d+)?)"
    spot = rf"{num} {num} {num}"
    places = [[float(v) for v in m] for m in
              re.findall(rf"map_pace: place {spot} covenant {num} wardens {num}", log)]
    areas = []
    for m in re.findall(rf"map_pace: area {spot} contact {num} from {spot} to {spot}", log):
        v = [float(x) for x in m]
        areas.append({"at": v[0:3], "contact": v[3], "covenant": v[4:7], "warden": v[7:10]})
    return places, areas


# ---------------------------------------------------------------------------
# Source
# ---------------------------------------------------------------------------

@dataclass
class Source:
    name: str
    text: str
    mapfile: Any = None          # mapgen.MapFile when built from a layout
    air: list = field(default_factory=list)   # mapgen.AirBox list when the layout has negative_space()
    path: Path | None = None


def load_source(arg: str) -> Source:
    """A layout name, a layout .py path, or a .map path."""
    p = Path(arg)
    if p.suffix == ".map":
        if not p.is_file():
            raise InfraError(f"no such map: {arg}")
        return Source(p.stem, p.read_text(encoding="ascii", errors="replace"), path=p)
    if p.suffix == ".py":
        if not p.is_file():
            raise InfraError(f"no such layout file: {arg}")
        spec = importlib.util.spec_from_file_location(f"map_report_layout_{p.stem}", p)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)  # type: ignore[union-attr]
    else:
        try:
            mod = importlib.import_module(f"mapgen.layouts.{arg}")
        except ModuleNotFoundError as exc:
            raise InfraError(f"no layout '{arg}' in tools/content_gen/mapgen/layouts ({exc})") from exc
    if not hasattr(mod, "build") or not hasattr(mod, "NAME"):
        raise InfraError(f"{arg}: a layout exposes NAME and build()")
    m = mod.build()
    air = list(mod.negative_space().air) if hasattr(mod, "negative_space") else []
    return Source(mod.NAME, m.to_text(), m, air, p if p.suffix == ".py" else None)


def source_entities(src: Source) -> list[dict[str, Any]]:
    """Entities as {"classname", "keys", "brushes": [(mins, maxs, textures, faces)]} from the source."""
    from mapgen.mapfile import parse_map

    out = []
    if src.mapfile is not None:
        for e in src.mapfile.all_entities():
            brushes = [(b.mins, b.maxs, sorted(b.textures()), [(f.normal, f.texture) for f in b.faces])
                       for b in e.brushes]
            out.append({"classname": e.classname, "keys": dict(e.keys), "brushes": brushes})
        return out
    for e in parse_map(src.text):
        brushes = []
        for lines in e.brushes:
            pts, faces = [], []
            for ln in lines:
                groups = re.findall(r"\(\s*([^)]*?)\s*\)", ln)[:3]
                tri = [tuple(float(c) for c in g.split()) for g in groups]
                pts += tri
                tex = ln.split(")")[3].split()[0]
                a, b, c = tri
                n = _cross(_sub(a, b), _sub(c, b))
                ln_ = math.sqrt(sum(x * x for x in n)) or 1.0
                faces.append((tuple(x / ln_ for x in n), tex))
            mins = tuple(min(p[i] for p in pts) for i in range(3))
            maxs = tuple(max(p[i] for p in pts) for i in range(3))
            brushes.append((mins, maxs, sorted({t for _, t in faces}), faces))
        out.append({"classname": e.classname, "keys": dict(e.keys), "brushes": brushes})
    return out


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _origin(e: dict[str, Any]) -> tuple[float, float, float] | None:
    v = e["keys"].get("origin")
    if not v:
        return None
    x, y, z = (float(c) for c in v.split())
    return (x, y, z)


def _bounds(e: dict[str, Any]):
    mins = tuple(min(b[0][i] for b in e["brushes"]) for i in range(3))
    maxs = tuple(max(b[1][i] for b in e["brushes"]) for i in range(3))
    return mins, maxs


def _inside(p, mins, maxs, pad: float = 0.0) -> bool:
    return all(mins[i] - pad <= p[i] <= maxs[i] + pad for i in range(3))


# ---------------------------------------------------------------------------
# Source checks (principles that can be computed from the map source)
# ---------------------------------------------------------------------------

def check_source(src: Source, ents: list[dict[str, Any]], report: Report) -> dict[str, Any]:
    from mapgen.fgd import check_entities, load_fgd
    from mapgen.lighting import ROUND_TIME

    info: dict[str, Any] = {}
    classes = load_fgd(ROOT / "editor" / "trenchbroom" / "spellstrike.fgd")
    for p in check_entities(classes, ((e["classname"], e["keys"].keys(), bool(e["brushes"])) for e in ents)):
        report.add("error", "fgd", p)
    by_class: dict[str, list] = {}
    for e in ents:
        by_class.setdefault(e["classname"], []).append(e)
    info["entities"] = {k: len(v) for k, v in sorted(by_class.items())}
    info["entity_count"] = len(ents)

    zones = {int(e["keys"].get("team", 0)): _bounds(e) for e in by_class.get("func_buyzone", [])}
    info["buy_zones"] = {str(k): v for k, v in zones.items()}
    for team, cls, tid in (("Covenant", "info_player_covenant", 1), ("Wardens", "info_player_warden", 2)):
        pts = [_origin(e) for e in by_class.get(cls, [])]
        report.check(len(pts) == SPAWNS_PER_TEAM, "spawns", f"{team}: {len(pts)} spawn points (expected 5)")
        if tid not in zones:
            report.add("error", "spawns", f"{team}: no func_buyzone with team {tid}")
            continue
        outside = [p for p in pts if p and not _inside(p, zones[tid][0], zones[tid][1], 1.0)]
        report.check(not outside, "spawns", f"{team}: {len(outside)} spawn point(s) outside the buy zone: {outside}")
    sites = {e["keys"].get("site", "A"): _bounds(e) for e in by_class.get("func_nexus", [])}
    info["sites"] = sites
    report.check(set(sites) == {"A", "B"}, "sites", f"func_nexus sites {sorted(sites)} (expected A and B)")
    for s, (mn, mx) in sites.items():
        size = max(mx[0] - mn[0], mx[1] - mn[1])
        report.check(384 <= size <= 640, "sites", f"Nexus {s} plant area is {size:.0f} across (P13: 384-640)",
                     "warning")

    params = by_class.get("info_map_params", [])
    if report.check(len(params) == 1, "params", f"{len(params)} info_map_params (expected 1)"):
        k = params[0]["keys"]
        report.check(k.get("roundtime") == str(ROUND_TIME), "params",
                     f"round time {k.get('roundtime')} (expected {ROUND_TIME}, PREALPHA_PLAN §4.2)")
        info["sky"] = k.get("skyname", "sky_dusk")
    report.check(len(by_class.get("light_environment", [])) <= 1, "light", "more than one light_environment")
    gates = by_class.get("func_portcullis", [])
    report.check(len(gates) <= 1, "gate", f"{len(gates)} timed gates (P19: one per map at most)")
    for g in gates:
        d = float(g["keys"].get("open_delay", 20))
        report.check(d <= 12, "gate", f"portcullis opens {d:g} s after the freeze (P19: within 12)", "warning")
    report.check(len(by_class.get("func_breakable", [])) <= 2, "breakable",
                 f"{len(by_class.get('func_breakable', []))} breakables (P29: at most 2 routes)", "warning")
    info["hints"] = _check_hints(by_class.get("info_nav_hint", []), sites, report)

    textures: dict[str, int] = {}
    world = detail = 0
    for e in ents:
        for b in e["brushes"]:
            for _, t in b[3]:
                textures[t] = textures.get(t, 0) + 1
            if e["classname"] == "worldspawn":
                world += 1
            elif e["classname"].startswith("func_detail"):
                detail += 1
    info["textures"] = textures
    info["brushes"] = {"world": world, "detail": detail}
    drawn = {t for t in textures if t not in NODRAW and not t.startswith("sky")}
    report.check(len(drawn) >= MIN_TEXTURES, "variety",
                 f"{len(drawn)} different textures (P48: at least {MIN_TEXTURES})")
    info["skill_trim_faces"] = textures.get("kit_skill", 0)
    info["lights"] = _lights(by_class, sites)
    for s, d in info["lights"].items():
        want = "warm" if s == "A" else "cool"
        report.check(d["tone"] in (want, "none"), "site-light",
                     f"lights round Nexus {s} are {d['tone']} (P37: A warm, B cool)", "warning")
    if src.air:
        info["openings"] = _openings(src.air, report)
        info["rooms"] = _rooms(src.air, report)
        info["sky_heights"] = sorted({a.maxs[2] for a in src.air if a.sky})
    return info


def _check_hints(hints: list, sites: dict, report: Report) -> dict[str, Any]:
    kinds = {0: "cover", 1: "sniper", 2: "choke", 3: "plant", 4: "retake", 5: "jump", 6: "crouch_jump", 7: "avoid"}
    counts: dict[str, int] = {}
    per_site: dict[str, dict[str, int]] = {s: {"plant": 0, "warden_hold": 0, "post_plant": 0, "retake": 0}
                                           for s in sites}
    for h in hints:
        k = int(h["keys"].get("hint", 0))
        team = int(h["keys"].get("team", 0))
        counts[kinds.get(k, str(k))] = counts.get(kinds.get(k, str(k)), 0) + 1
        p = _origin(h)
        if not sites or p is None:
            continue
        near = min(sites, key=lambda s: _dist2(p, _centre(*sites[s])))
        if k == 3:
            if _inside(p, sites[near][0], sites[near][1], 8):
                per_site[near]["plant"] += 1
            else:
                report.add("error", "hints", f"plant hint at {p[:2]} is outside Nexus {near}")
        elif k == 0 and team in (0, 2):
            per_site[near]["warden_hold"] += 1
        elif k == 0 and team == 1:
            per_site[near]["post_plant"] += 1
        elif k == 4:
            per_site[near]["retake"] += 1
    for s, c in per_site.items():
        for key, need in (("plant", 1), ("warden_hold", 2), ("post_plant", 1), ("retake", 1)):
            report.check(c[key] >= need, "hints", f"Nexus {s}: {c[key]} {key} hint(s) (map rules need >= {need})")
    for key in ("choke", "sniper"):
        report.check(counts.get(key, 0) >= 1, "hints", f"no {key} hint (map rules need >= 1)")
    return {"kinds": counts, "per_site": per_site}


def _centre(mins, maxs):
    return tuple((mins[i] + maxs[i]) / 2 for i in range(3))


def _dist2(a, b):
    return (a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2


def _lights(by_class: dict, sites: dict) -> dict[str, Any]:
    out = {}
    for s, (mn, mx) in sites.items():
        warm = cool = 0.0
        n = 0
        for e in by_class.get("light", []) + by_class.get("light_spot", []):
            p = _origin(e)
            if p is None or not _inside((p[0], p[1], mn[2]), mn, mx, 384):
                continue
            r, g, b = (float(c) for c in e["keys"].get("_color", "255 255 255").split()[:3])
            v = float(e["keys"].get("light", 300))
            warm += v * r
            cool += v * b
            n += 1
        tone = "none" if n == 0 else ("warm" if warm > cool * 1.05 else "cool" if cool > warm * 1.05 else "neutral")
        out[s] = {"lights": n, "tone": tone}
    return out


def _openings(air: list, report: Report) -> list[dict[str, Any]]:
    """Openings between air boxes that touch (doorways): width and height."""
    out = []
    for i, a in enumerate(air):
        for b in air[i + 1:]:
            ov = [min(a.maxs[k], b.maxs[k]) - max(a.mins[k], b.mins[k]) for k in range(3)]
            if any(o < 0 for o in ov) or sum(1 for o in ov if o > 0) != 2:
                continue
            if ov[2] == 0:
                continue          # stacked boxes (a floor or ceiling contact), not a doorway
            width = ov[0] if ov[0] > 0 else ov[1]
            height = ov[2]
            out.append({"a": a.name, "b": b.name, "width": width, "height": height})
            if 64 < width < 96:
                report.add("warning", "doorway", f"{a.name} <-> {b.name} is {width:g} wide (P7: nothing 64-96)")
            if height < 128 and width >= 96:
                report.add("warning", "doorway", f"{a.name} <-> {b.name} is {height:g} tall (< 128)")
            if width > 576:
                report.add("warning", "doorway", f"{a.name} <-> {b.name} is {width:g} wide (P8: <= 576 to cross)")
    return out


def _joined(a, b) -> bool:
    """Whether two air boxes read as one room: they overlap, or share an opening wider than ROOM_JOIN."""
    ov = [min(a.maxs[k], b.maxs[k]) - max(a.mins[k], b.mins[k]) for k in range(3)]
    if ov[2] <= 0 or min(ov[0], ov[1]) < 0:
        return False
    return max(ov[0], ov[1]) > ROOM_JOIN


def _rooms(air: list, report: Report) -> list[dict[str, Any]]:
    """The map's rooms and yards (groups of joined air boxes) with their size, the largest first (P47)."""
    group = list(range(len(air)))

    def root(i: int) -> int:
        while group[i] != i:
            i = group[i]
        return i

    for i, a in enumerate(air):
        for j in range(i):
            if a.sky == air[j].sky and _joined(a, air[j]):
                group[root(i)] = root(j)
    rooms = []
    for r in sorted({root(i) for i in range(len(air))}):
        boxes = [a for i, a in enumerate(air) if root(i) == r]
        sides = [max(a.maxs[k] for a in boxes) - min(a.mins[k] for a in boxes) for k in (0, 1)]
        area = _floor_area(boxes)
        sky = boxes[0].sky
        names = "+".join(a.name for a in boxes)
        side, most = MAX_YARD if sky else MAX_ROOM
        report.check(max(sides) <= side or min(sides) <= 256, "room",
                     f"{names} is {max(sides):.0f} long (P47: {'yard' if sky else 'room'} <= {side:.0f}, "
                     "or a passage at most 256 wide)")
        report.check(area <= most, "room", f"{names} has {area / 1e3:.0f}k u² of floor (P47: <= {most / 1e3:.0f}k)")
        rooms.append({"name": names, "sky": sky, "size": sides, "area": area})
    return sorted(rooms, key=lambda r: -r["area"])


def _floor_area(boxes: list) -> float:
    """Area covered by the boxes seen from above (overlaps counted once)."""
    xs = sorted({v for a in boxes for v in (a.mins[0], a.maxs[0])})
    ys = sorted({v for a in boxes for v in (a.mins[1], a.maxs[1])})
    return sum((x1 - x0) * (y1 - y0) for x0, x1 in zip(xs, xs[1:]) for y0, y1 in zip(ys, ys[1:])
               if any(a.mins[0] <= x0 and x1 <= a.maxs[0] and a.mins[1] <= y0 and y1 <= a.maxs[1] for a in boxes))


def _is_step(mins, maxs, brushes) -> bool:
    """A stair step: a touching brush on the same floor is one step (<= 18) higher or lower."""
    for bmins, bmaxs, _, _ in brushes:
        if bmins[2] != mins[2] or (bmins, bmaxs) == (mins, maxs) or not 0 < abs(bmaxs[2] - maxs[2]) <= 18:
            continue
        touch = all(bmins[i] <= maxs[i] and mins[i] <= bmaxs[i] for i in range(2))
        if touch:
            return True
    return False


def check_heights(ents: list[dict[str, Any]], floors: set[float], air: list, report: Report) -> list[dict[str, Any]]:
    """Brushes standing on a floor whose top is a head-peek height (P22/P32).

    With the layout's air boxes, a brush stands on a floor when its bottom is
    an air box's floor and its footprint is inside that box (the structural
    fill around the air is skipped); without them, world brushes are skipped
    and the floor heights come from the compiled map."""
    odd = []
    for e in ents:
        if e["classname"] not in ("worldspawn", "func_detail", "func_wall", "func_breakable"):
            continue
        if e["classname"] == "worldspawn" and not air:
            continue
        for mins, maxs, tex, _ in e["brushes"]:
            if any(t in NODRAW for t in tex):
                continue
            if min(maxs[0] - mins[0], maxs[1] - mins[1]) < 24:
                continue
            if air:
                if not any(a.mins[2] == mins[2] and a.mins[0] <= mins[0] and maxs[0] <= a.maxs[0]
                           and a.mins[1] <= mins[1] and maxs[1] <= a.maxs[1] for a in air):
                    continue
            elif mins[2] not in floors:
                continue
            h = maxs[2] - mins[2]
            if any(lo <= h <= hi for lo, hi in ODD_HEIGHTS) and not _is_step(mins, maxs, e["brushes"]):
                odd.append({"height": h, "mins": mins, "maxs": maxs})
    for o in odd[:10]:
        report.add("warning", "heights", f"a brush {o['height']:g} tall stands on the floor at "
                                         f"({o['mins'][0]:g} {o['mins'][1]:g} {o['mins'][2]:g}) (P22/P32: 40, 56, 96)")
    if len(odd) > 10:
        report.add("warning", "heights", f"... and {len(odd) - 10} more")
    return odd


# ---------------------------------------------------------------------------
# Compile
# ---------------------------------------------------------------------------

def run(cmd: Sequence[Any], timeout: float = 900, env: dict | None = None) -> subprocess.CompletedProcess:
    return subprocess.run([str(c) for c in cmd], capture_output=True, text=True, errors="replace", timeout=timeout,
                          env=env)


def compile_map(src: Source, a: argparse.Namespace, out: Path, report: Report) -> Path | None:
    maps = out / "src"
    maps.mkdir(parents=True, exist_ok=True)
    map_path = maps / f"{src.name}.map"
    map_path.write_text(src.text, encoding="ascii", newline="\n")
    grimc = a.bin / f"grimc{EXE}"
    ent = run([grimc, "entities", "--schema", ROOT / "content" / "defs" / "entities.gdf", map_path, "--werror"])
    if ent.returncode != 0:
        for ln in (ent.stdout + ent.stderr).splitlines():
            if ln.strip():
                report.add("error", "schema", ln.strip())
    gbsp = out / "game" / "maps" / f"{src.name}.gbsp"
    gbsp.parent.mkdir(parents=True, exist_ok=True)
    cmd = [grimc, "bridge", map_path, "-o", gbsp, "--textures", ROOT / "content" / "textures", "--ericw", a.ericw,
           "--work", out / "work", "--project", ROOT / "content" / "game.gdf",
           "--schema", ROOT / "content" / "defs" / "entities.gdf", "--threads", a.threads]
    cmd += (["--fast"] if a.fast else []) + ([] if a.full else ["--reuse"])
    t0 = time.monotonic()
    proc = run(cmd)
    (out / "compile.log").write_text(proc.stdout + proc.stderr, encoding="utf-8")
    report.metrics["compile_s"] = round(time.monotonic() - t0, 1)
    if proc.returncode != 0 or not gbsp.exists():
        for ln in compile_troubles(proc.stdout + proc.stderr):
            report.add("error", "compile", ln)
        return None
    for ln in proc.stdout.splitlines():
        if re.match(r"\s+(\d+ faces|\d+ models|reuse:)", ln):
            report.say("compile: " + ln.strip())
    return gbsp


def compile_troubles(output: str) -> list[str]:
    """What a failed grimc says is wrong: its warnings (each names the brush or light at fault) and its
    error; the last lines of the output when there is neither."""
    lines = [ln.strip() for ln in output.splitlines() if ln.strip()]
    told = [ln.split(": ", 1)[1] for ln in lines if ln.startswith(("warning: ", "error: "))]
    return told or ["grimc bridge failed: " + " | ".join(lines[-6:])]


def overlay_assets(src_textures: set[str], a: argparse.Namespace, game: Path, report: Report) -> None:
    """Compile the textures the map uses that the base lacks (or that are
    newer in content/) into the overlay; copy the material and surface defs."""
    from mapgen import textures as texdb

    (game / "defs").mkdir(parents=True, exist_ok=True)
    for gdf in ("materials.gdf", "surfaces.gdf"):
        shutil.copy2(ROOT / "content" / "defs" / gdf, game / "defs" / gdf)
    fullbright = _fullbright()
    texc = a.bin / f"texc{EXE}"
    for name in sorted(src_textures):
        if texdb.is_tool(name):
            continue
        stem = texdb.texture_file(name)
        png = ROOT / "content" / "textures" / f"{stem}.png"
        base = a.base / "textures" / f"{stem}.gtex"
        if not png.exists():
            report.add("warning", "textures", f"texture '{name}' has no PNG in content/textures")
            continue
        if base.exists() and base.stat().st_mtime >= png.stat().st_mtime:
            continue
        outp = game / "textures" / f"{stem}.gtex"
        outp.parent.mkdir(parents=True, exist_ok=True)
        cmd = [texc, png, "-o", outp, "-q"] + (["--fullbright"] if f"textures/{stem}" in fullbright else [])
        if run(cmd).returncode != 0:
            report.add("warning", "textures", f"texc failed for {name}")
    sky_dir = ROOT / "content" / "textures" / "sky"
    for name in sorted(n for n in src_textures if texdb.is_sky(n)):
        if (a.base / "textures" / "sky" / f"{name}.gtex").exists():
            continue
        faces = [sky_dir / f"{name}_{f}.png" for f in ("ft", "bk", "lf", "rt", "up", "dn")]
        if not all(f.exists() for f in faces):
            report.add("warning", "sky", f"sky '{name}' has no cube map yet (content/textures/sky/{name}_*.png)")
            continue
        outp = game / "textures" / "sky" / f"{name}.gtex"
        outp.parent.mkdir(parents=True, exist_ok=True)
        run([texc, "--cubemap", *faces, "-o", outp, "-q"])


def _fullbright() -> set[str]:
    text = re.sub(r"//[^\n]*", "", (ROOT / "content" / "defs" / "materials.gdf").read_text(encoding="utf-8"))
    out = set()
    for m in re.finditer(r'material\s+"[^"]*"\s*\{([^}]*)\}', text):
        flags = re.search(r"^\s*flags\s+([^\n]*)$", m.group(1), re.M)
        albedo = re.search(r'^\s*albedo\s+"([^"]+)"', m.group(1), re.M)
        if flags and albedo and "fullbright" in flags.group(1).split():
            out.add(albedo.group(1).lower())
    return out


def grimc_validate(gbsp: Path, a: argparse.Namespace, report: Report) -> None:
    proc = run([a.bin / f"grimc{EXE}", "validate", gbsp, "--schema", ROOT / "content" / "defs" / "entities.gdf",
                "--project", ROOT / "content" / "game.gdf"])
    text = proc.stdout + proc.stderr
    for ln in text.splitlines():
        s = ln.strip()
        if s.startswith(("budgets:", "light floor:", "spawns:", "pvs:", "navmesh:")):
            report.say("validate: " + s)
    report.check(proc.returncode == 0, "validate", "grimc validate failed: " +
                 " | ".join(ln.strip() for ln in text.splitlines() if "FAIL" in ln or "error" in ln.lower())[-400:])
    m = RE_LIGHT_FLOOR.search(text)
    if m:
        mean = float(m.group(7))
        report.metrics["mean_luxel"] = mean
        report.check(MEAN_BAND[0] <= mean <= MEAN_BAND[1], "brightness",
                     f"mean luxel {mean:.1f} outside {MEAN_BAND[0]:g}-{MEAN_BAND[1]:g} (PREALPHA_PLAN §6)")


# ---------------------------------------------------------------------------
# BSP2 (the ericw-tools output in the work directory)
# ---------------------------------------------------------------------------

class Bsp:
    """The parts of an ericw BSP2 the report needs: planes, nodes, leafs,
    world faces with their RGB lightmaps, texture names."""

    def __init__(self, path: Path) -> None:
        import numpy as np

        data = path.read_bytes()
        if data[:4] != b"BSP2":
            raise InfraError(f"{path}: not a BSP2 file")
        lumps = {n: struct.unpack_from("<ii", data, 4 + i * 8) for i, n in enumerate(LUMPS)}

        def lump(n: str) -> bytes:
            o, s = lumps[n]
            return data[o:o + s]

        pl = np.frombuffer(lump("planes"), dtype=np.dtype([("n", "<f4", 3), ("d", "<f4"), ("t", "<i4")]))
        self.plane_n = pl["n"].astype(np.float64)
        self.plane_d = pl["d"].astype(np.float64)
        nd = np.frombuffer(lump("nodes"), dtype=np.dtype([("p", "<i4"), ("c", "<i4", 2), ("mins", "<f4", 3),
                                                          ("maxs", "<f4", 3), ("ff", "<u4"), ("nf", "<u4")]))
        self.node_plane = nd["p"].astype(np.int64)
        self.node_child = nd["c"].astype(np.int64)
        lf = np.frombuffer(lump("leafs"), dtype=np.dtype([("c", "<i4"), ("v", "<i4"), ("mins", "<f4", 3),
                                                          ("maxs", "<f4", 3), ("fm", "<u4"), ("nm", "<u4"),
                                                          ("a", "u1", 4)]))
        self.leaf_contents = lf["c"].astype(np.int64)
        md = struct.unpack_from("<9f4i3i", lump("models"), 0)
        self.headnode, self.firstface, self.numfaces = md[9], md[14], md[15]
        tex = lump("textures")
        names = []
        for i in range(struct.unpack_from("<i", tex, 0)[0]):
            o = struct.unpack_from("<i", tex, 4 + i * 4)[0]
            names.append("" if o < 0 else tex[o:o + 16].split(b"\0", 1)[0].decode("ascii", "replace").lower())
        self.miptex = names
        self.texinfo = lump("texinfo")
        self.faces = lump("faces")
        self.verts = lump("vertexes")
        self.edges = lump("edges")
        self.surfedges = lump("surfedges")
        self.rgb = None
        end = max(o + s for o, s in lumps.values())
        at = data.find(b"BSPX", (end + 3 & ~3) - 4)
        if at >= 0:
            for i in range(struct.unpack_from("<i", data, at + 4)[0]):
                raw, o, s = struct.unpack_from("<24sii", data, at + 8 + i * 32)
                if raw.split(b"\0", 1)[0] == b"RGBLIGHTING":
                    self.rgb = np.frombuffer(data[o:o + s], dtype=np.uint8)

    def point_contents(self, pts):
        """Leaf contents of many points (N, 3) in the world model."""
        import numpy as np

        n = len(pts)
        node = np.full(n, self.headnode, dtype=np.int64)
        result = np.zeros(n, dtype=np.int64)
        active = np.arange(n)
        while active.size:
            nd = node[active]
            pl = self.node_plane[nd]
            d = (pts[active] * self.plane_n[pl]).sum(axis=1) - self.plane_d[pl]
            child = np.where(d >= 0, self.node_child[nd, 0], self.node_child[nd, 1])
            leaf = child < 0
            result[active[leaf]] = self.leaf_contents[-(child[leaf] + 1)]
            node[active[~leaf]] = child[~leaf]
            active = active[~leaf]
        return result

    def faces_lit(self):
        """Yield (texture, normal, luxel world points (N,3), nominal luma (N,), rgb (N,3)) per lit world face."""
        import numpy as np

        if self.rgb is None:
            return
        for fi in range(self.firstface, self.firstface + self.numfaces):
            planenum, side, fe, ne, ti, s0, s1, s2, s3, lofs = struct.unpack_from("<5i4Bi", self.faces, fi * 28)
            styles = [s for s in (s0, s1, s2, s3) if s != 255]
            if lofs < 0 or not styles:
                continue
            vecs = np.array(struct.unpack_from("<8f", self.texinfo, ti * 40), dtype=np.float64).reshape(2, 4)
            miptex, flags = struct.unpack_from("<ii", self.texinfo, ti * 40 + 32)
            name = self.miptex[miptex] if 0 <= miptex < len(self.miptex) else ""
            if flags & 1 or name in NODRAW:
                continue
            vs = []
            for k in range(ne):
                se = struct.unpack_from("<i", self.surfedges, (fe + k) * 4)[0]
                v0, v1 = struct.unpack_from("<II", self.edges, abs(se) * 8)
                vs.append(struct.unpack_from("<3f", self.verts, (v0 if se >= 0 else v1) * 12))
            vs = np.array(vs, dtype=np.float64)
            st = vs @ vecs[:, :3].T + vecs[:, 3]
            smin, tmin = np.floor(st.min(axis=0) / 16.0)
            smax, tmax = np.ceil(st.max(axis=0) / 16.0)
            w, h = int(smax - smin) + 1, int(tmax - tmin) + 1
            n = w * h
            end = (lofs + len(styles) * n) * 3
            if end > len(self.rgb):
                continue
            layers = self.rgb[lofs * 3:end].reshape(len(styles), n, 3).astype(np.float64)
            rgb = np.minimum(255.0, layers.sum(axis=0))
            luma = rgb @ np.array([0.299, 0.587, 0.114])
            normal = self.plane_n[planenum] * (-1.0 if side else 1.0)
            # luxel centres in world space: solve [S; T; N] p = [s, t, d]
            jj, ii = np.mgrid[0:h, 0:w]
            s = (smin + ii.ravel()) * 16.0 - vecs[0, 3]
            t = (tmin + jj.ravel()) * 16.0 - vecs[1, 3]
            d = np.full(n, self.plane_d[planenum])
            mat = np.stack([vecs[0, :3], vecs[1, :3], self.plane_n[planenum]])
            try:
                pts = np.linalg.solve(mat, np.stack([s, t, d]))
            except np.linalg.LinAlgError:
                continue
            yield name, normal, pts.T, luma, rgb


def light_report(bsp: Bsp, sites: dict, air: list, report: Report) -> dict[str, Any]:
    import numpy as np

    floor_l, floor_p, all_l, floor_rgb, floor_tex = [], [], [], [], []
    floors: set[float] = set()
    for name, normal, pts, luma, rgb in bsp.faces_lit():
        all_l.append(luma)
        if normal[2] > 0.7:
            floor_l.append(luma)
            floor_p.append(pts)
            floor_rgb.append(rgb)
            floor_tex.append(np.full(len(luma), name, dtype=object))
            if normal[2] > 0.999:
                floors.add(round(float(pts[0, 2])))
    out: dict[str, Any] = {"floors": floors}
    if not floor_l:
        report.add("error", "light", "no lit floor faces in the compiled map")
        return out
    fl = np.concatenate(floor_l)
    fp = np.concatenate(floor_p)
    frgb = np.concatenate(floor_rgb)
    ftex = np.concatenate(floor_tex)
    al = np.concatenate(all_l)
    dark = fl < LIGHT_FLOOR
    pct = 100.0 * dark.mean()
    blown = 100.0 * (al >= BLOWN).mean()
    out.update({"floor_luxels": int(fl.size), "floor_dark_percent": round(float(pct), 3),
                "floor_mean": round(float(fl.mean()), 1), "floor_min": round(float(fl.min()), 1),
                "all_mean": round(float(al.mean()), 1), "blown_percent": round(float(blown), 3)})
    report.check(pct <= MAX_DARK_PERCENT, "light-floor",
                 f"{pct:.2f}% of the floor luxels are below 22% (limit {MAX_DARK_PERCENT:g}%)")
    report.check(blown <= MAX_BLOWN_PERCENT, "blown", f"{blown:.2f}% of the luxels are blown out (>= {BLOWN:g})",
                 "warning")
    if dark.any():
        spots = _clusters(fp[dark], fl[dark])
        out["dark_spots"] = spots
        for s in spots[:5]:
            report.add("info", "dark-spot", f"{s['luxels']} dark floor luxels round ({s['x']:.0f} {s['y']:.0f} "
                                            f"{s['z']:.0f}), min {s['min']:.0f}")
    per_site = {}
    for s, (mn, mx) in sites.items():
        sel = (fp[:, 0] >= mn[0]) & (fp[:, 0] <= mx[0]) & (fp[:, 1] >= mn[1]) & (fp[:, 1] <= mx[1]) & \
              (np.abs(fp[:, 2] - mn[2]) < 24)
        if not sel.any():
            continue
        r, g, b = frgb[sel].mean(axis=0)
        tone = "warm" if r > b * 1.05 else "cool" if b > r * 1.05 else "neutral"
        near = (np.hypot(fp[:, 0] - (mn[0] + mx[0]) / 2, fp[:, 1] - (mn[1] + mx[1]) / 2) < 768) & \
            (np.abs(fp[:, 2] - mn[2]) < 32)
        mats = sorted({str(t) for t in ftex[near]})
        mean = float(fl[sel].mean())
        per_site[s] = {"rgb": [round(float(r), 1), round(float(g), 1), round(float(b), 1)], "tone": tone,
                       "floor_mean": round(mean, 1), "floor_materials": mats}
        report.check(ROOM_BAND[0] <= mean <= ROOM_BAND[1], "site-light",
                     f"Nexus {s} floor mean luxel {mean:.0f} outside {ROOM_BAND[0]:g}-{ROOM_BAND[1]:g}", "warning")
        report.check(tone == ("warm" if s == "A" else "cool"), "site-tone",
                     f"Nexus {s} floor light is {tone} (rgb {r:.0f} {g:.0f} {b:.0f}; §14.3: A warm, B cool)",
                     "warning")
    out["sites"] = per_site
    out["rooms"] = _room_light(fp, fl, air, report)
    xy = fp[:, :2]
    lo, hi = xy.min(axis=0), xy.max(axis=0)
    ext = sorted([float(hi[0] - lo[0]), float(hi[1] - lo[1])], reverse=True)
    out["envelope"] = {"long": round(ext[0]), "short": round(ext[1]), "mins": lo.round().tolist(),
                       "maxs": hi.round().tolist()}
    report.check(LONG_SIDE[0] <= ext[0] <= LONG_SIDE[1] and SHORT_SIDE[0] <= ext[1] <= SHORT_SIDE[1], "envelope",
                 f"playable floor {ext[0]:.0f} x {ext[1]:.0f} u (§4.2: long {LONG_SIDE[0]:g}-{LONG_SIDE[1]:g}, "
                 f"short {SHORT_SIDE[0]:g}-{SHORT_SIDE[1]:g})")
    return out


def _room_light(fp, fl, air: list, report: Report) -> dict[str, float]:
    """Mean floor luxel of every air box (rooms, corridors, yards): a dim or
    a hot room is a finding even when the whole map is inside the band; so
    is a room whose 95th / 5th percentile floor light exceeds P33's 4:1."""
    import numpy as np

    out = {}
    for a in air:
        sel = (fp[:, 0] > a.mins[0]) & (fp[:, 0] < a.maxs[0]) & (fp[:, 1] > a.mins[1]) & (fp[:, 1] < a.maxs[1]) & \
              (abs(fp[:, 2] - a.mins[2]) < 4)
        if sel.sum() < 8:
            continue
        mean = float(fl[sel].mean())
        lo, hi = np.percentile(fl[sel], [5, 95])
        ratio = float(hi / max(lo, 1.0))
        out[a.name] = round(mean, 1)
        report.check(ratio <= MAX_CONTRAST, "contrast", f"{a.name}: brightest-to-darkest floor light "
                                                        f"{ratio:.1f}:1 (P33: <= {MAX_CONTRAST:g}:1)", "warning")
        if not ROOM_BAND[0] <= mean <= ROOM_BAND[1]:
            word = "dim" if mean < ROOM_BAND[0] else "hot"
            report.add("warning", "room-light", f"{a.name} is {word}: floor mean luxel {mean:.0f} "
                                                f"(rooms {ROOM_BAND[0]:g}-{ROOM_BAND[1]:g})")
    return out


def _clusters(pts, luma, cell: float = 192.0) -> list[dict[str, Any]]:
    """Group dark luxels into cells, largest groups first."""
    groups: dict[tuple, list[int]] = {}
    for i, p in enumerate(pts):
        groups.setdefault((int(p[0] // cell), int(p[1] // cell), int(p[2] // 64)), []).append(i)
    out = []
    for idx in groups.values():
        sel = pts[idx]
        out.append({"luxels": len(idx), "x": float(sel[:, 0].mean()), "y": float(sel[:, 1].mean()),
                    "z": float(sel[:, 2].mean()), "min": float(luma[idx].min())})
    return sorted(out, key=lambda c: -c["luxels"])


# ---------------------------------------------------------------------------
# Spawn sight
# ---------------------------------------------------------------------------

def _zone_points(mins, maxs, step: float = 64.0, inset: float = 16.0):
    pts = []
    x = mins[0] + inset
    while x <= maxs[0] - inset:
        y = mins[1] + inset
        while y <= maxs[1] - inset:
            pts.append((x, y, mins[2] + EYE))
            y += step
        x += step
    return pts


def visible_pairs(bsp: Bsp, a_pts, b_pts, step: float = 8.0, chunk: int = 400_000) -> list[tuple]:
    """Pairs (a, b) with a clear line through the world hull (solid and sky
    block; func_wall grates, windows and other brush entities do not)."""
    import numpy as np

    a = np.asarray(a_pts, dtype=np.float64)
    b = np.asarray(b_pts, dtype=np.float64)
    if not len(a) or not len(b):
        return []
    pa = np.repeat(a, len(b), axis=0)
    pb = np.tile(b, (len(a), 1))
    length = np.linalg.norm(pb - pa, axis=1)
    k = int(np.ceil(length.max() / step))
    fr = (np.arange(1, k) / k)[None, :, None]
    clear = np.ones(len(pa), dtype=bool)
    rows = max(1, chunk // max(k, 1))
    for i in range(0, len(pa), rows):
        seg = pa[i:i + rows, None, :] + (pb[i:i + rows] - pa[i:i + rows])[:, None, :] * fr
        c = bsp.point_contents(seg.reshape(-1, 3)).reshape(seg.shape[0], -1)
        clear[i:i + rows] = ~np.isin(c, (CONTENTS_SOLID, CONTENTS_SKY)).any(axis=1)
    return [(tuple(float(c) for c in pa[i]), tuple(float(c) for c in pb[i])) for i in np.nonzero(clear)[0]]


def sight_report(bsp: Bsp, ents: list[dict[str, Any]], report: Report) -> dict[str, Any]:
    zones = {int(e["keys"].get("team", 0)): _bounds(e) for e in ents if e["classname"] == "func_buyzone"}
    if 1 not in zones or 2 not in zones:
        return {}
    cov, war = _zone_points(*zones[1]), _zone_points(*zones[2])
    pairs = visible_pairs(bsp, cov, war)
    out = {"zone_pairs": len(cov) * len(war), "zone_visible": len(pairs), "examples": pairs[:3]}
    report.check(not pairs, "spawn-sight", f"{len(pairs)} lines of sight between the buy zones, e.g. "
                                           f"{_fmt_pair(pairs[0]) if pairs else ''} (PREALPHA_PLAN §4.2)")
    spawn_hits = 0
    for cls, other in (("info_player_covenant", war), ("info_player_warden", cov)):
        sp = [_origin(e) for e in ents if e["classname"] == cls]
        sp = [(p[0], p[1], p[2] - 40 + EYE) for p in sp if p]
        hits = visible_pairs(bsp, sp, other)
        spawn_hits += len(hits)
        report.check(not hits, "spawn-sight", f"{len(hits)} lines of sight from {cls} points into the other buy zone"
                                              + (f", e.g. {_fmt_pair(hits[0])}" if hits else ""))
    out["spawn_visible"] = spawn_hits
    return out


def spawn_views(bsp: Bsp, ents: list[dict[str, Any]], report: Report) -> list[float]:
    """The first thing a player sees must be a way out, not a wall: how far each spawn point looks."""
    import numpy as np

    out = []
    for e in ents:
        p = _origin(e)
        if not p or e["classname"] not in ("info_player_covenant", "info_player_warden"):
            continue
        yaw = float(e["keys"].get("angle", 0))
        free = float(_view_lengths(bsp, (p[0], p[1], p[2] - 40 + EYE), np.array([yaw]))[0])
        out.append(free)
        report.check(free >= MIN_SPAWN_VIEW, "spawn-view", f"{e['classname']} at ({p[0]:g} {p[1]:g}) looks at a wall "
                     f"{free:g} u away (at least {MIN_SPAWN_VIEW:g}): turn it to a doorway (prefabs.spawns, exits)")
    return out


def _fmt_pair(p) -> str:
    a, b = p
    return f"({a[0]:.0f} {a[1]:.0f} {a[2]:.0f}) -> ({b[0]:.0f} {b[1]:.0f} {b[2]:.0f})"


# ---------------------------------------------------------------------------
# Map rules (dedicated server)
# ---------------------------------------------------------------------------

def map_rules(name: str, a: argparse.Namespace, game: Path, report: Report) -> dict[str, Any]:
    ds = a.bin / f"spellstrike_ds{EXE}"
    try:
        proc = run([ds, "-basedir", a.base, "-game", game, "-nonet", "+map", name, "+map_rules", "+map_pace", "+quit"],
                   timeout=300)
    except subprocess.TimeoutExpired:
        report.add("error", "rules", "spellstrike_ds +map_rules timed out")
        return {"available": False}
    log = proc.stdout + proc.stderr
    (game.parent / "map_rules.log").write_text(log, encoding="utf-8")
    res = parse_map_rules(log)
    if not res["available"]:
        report.add("info", "rules", f"map rules: {res['reason']}")
        return res
    for r in res["rules"]:
        rng = f" [{r['lo']}..{r['hi']}]" if r["lo"] is not None else ""
        report.say(f"rules: {r['key']} = {r['value']}{rng} {'PASS' if r['pass'] else 'FAIL'}")
        if not r["pass"]:
            report.add("error", "rules", f"{r['key']} = {r['value']}{rng}")
    if res["ok"] is False and not any(not r["pass"] for r in res["rules"]):
        report.add("error", "rules", f"map_rules: FAIL ({res['failed']} rule(s))")
    return res


def bot_matches(name: str, a: argparse.Namespace, game: Path, report: Report) -> dict[str, Any]:
    """--bots: headless matches on the fresh compile."""
    out = game.parent
    result = out / "bots.json"
    result.unlink(missing_ok=True)
    proc = run([sys.executable, ROOT / "tools" / "ci" / "bot_matches.py", "--build", a.bin.parent, "--base", a.base,
                "--game", game, "--map", name, "--matches", a.bots, "--seed", a.bots_seed, "-j", a.threads,
                "--json", result, "--keep-logs", out / "botlogs"], timeout=600 * a.bots)
    if not result.exists():
        report.add("error", "bots", "bot_matches failed: " + (proc.stdout + proc.stderr).strip()[-300:])
        return {}
    data = json.loads(result.read_text(encoding="utf-8"))
    return judge_bots(name, data, report)


def judge_bots(name: str, data: dict[str, Any], report: Report) -> dict[str, Any]:
    """The findings and the shares of bot_matches.py's JSON."""
    for f in data["findings"]:
        report.add("error", "bots", f)
    balance = data["balance"].get("maps", {}).get(name)
    if not balance:
        return {}
    rounds = balance["covenant_rounds"] + balance["wardens_rounds"]
    sites = {s: (d["covenant_percent"], d["rounds"]) for s, d in balance["sites"].items()}
    report.say(f"bots: the Covenant won {balance['covenant_percent']}% of {rounds} rounds in {len(data['matches'])} "
               "matches (" + ", ".join(f"{s} {p}% of {n}" for s, (p, n) in sites.items()) + ")")
    if rounds < BOT_ROUNDS_FOR_BALANCE:
        report.say(f"bots: under {BOT_ROUNDS_FOR_BALANCE} rounds the shares say little; raise --bots")
        return balance
    lo, hi = BOT_COVENANT_SHARE
    if not lo <= balance["covenant_percent"] <= hi:
        report.add("warning", "bots", f"the Covenant won {balance['covenant_percent']}% of the rounds ({lo}-{hi}%)")
    for s, (percent, n) in sites.items():
        if percent > BOT_SITE_SHARE:
            report.add("warning", "bots", f"Nexus {s} went to the Covenant in {percent}% of {n} rounds "
                                          f"(at most {BOT_SITE_SHARE}%)")
    return balance


# ---------------------------------------------------------------------------
# Pictures
# ---------------------------------------------------------------------------

@dataclass
class View:
    label: str
    pos: tuple[float, float, float]     # eye
    yaw: float
    pitch: float = 6.0


def parse_view(text: str) -> View:
    """``--view hall:0,-200,64,90`` or ``hall:0,-200,64,90,-10`` (pitch up)."""
    label, _, numbers = text.partition(":")
    v = [float(x) for x in numbers.split(",")]
    if not re.fullmatch(r"\w+", label) or len(v) not in (4, 5):
        raise ValueError(text)
    return View(label, (v[0], v[1], v[2]), v[3], *v[4:])


def viewpoints(ents: list[dict[str, Any]], sites: dict, bsp: Bsp | None = None) -> list[View]:
    """Eye-level views: each spawn (toward the map's middle), each site
    (toward the attackers and back), the mid choke (toward the Covenant) and
    every sniper and choke hint (toward the middle). With the compiled map,
    each view turns to the most open direction near the one it wants."""
    spawns = {cls: [_origin(e) for e in ents if e["classname"] == cls]
              for cls in ("info_player_covenant", "info_player_warden")}
    centres = {}
    for cls, pts in spawns.items():
        pts = [p for p in pts if p]
        if pts:
            centres[cls] = tuple(sum(p[i] for p in pts) / len(pts) for i in range(3))
    allpts = [p for e in ents for p in [_origin(e)] if p]
    mid = tuple(sum(p[i] for p in allpts) / len(allpts) for i in range(2)) if allpts else (0.0, 0.0)

    def view(label: str, eye, toward_yaw: float) -> View:
        return View(label, eye, _open_yaw(bsp, eye, toward_yaw) if bsp is not None else toward_yaw)

    views: list[View] = []
    for cls, label in (("info_player_covenant", "spawn_cov"), ("info_player_warden", "spawn_war")):
        if cls in centres:
            c = centres[cls]
            views.append(view(label, (c[0], c[1], c[2] - 40 + EYE), _yaw(c, mid)))
    cov = centres.get("info_player_covenant", (mid[0], mid[1], 0))
    for s, (mn, mx) in sorted(sites.items()):
        c = _centre(mn, mx)
        eye = (c[0], c[1], mn[2] + EYE)
        views.append(view(f"site_{s.lower()}", eye, _yaw(c, cov)))
        views.append(view(f"site_{s.lower()}_back", eye, _yaw(c, cov) + 180.0))
    for i, p in enumerate(_origin(e) for e in ents if e["classname"] == "info_player_start"):
        if p and not centres:
            views += [View(f"start{i}_{yaw}", (p[0], p[1], p[2] - 40 + EYE), yaw) for yaw in (0, 90, 180, 270)]
    hints = [(e, _origin(e)) for e in ents if e["classname"] == "info_nav_hint"]
    chokes = [(e, p) for e, p in hints if p and e["keys"].get("hint") == "2"]
    if chokes and len(centres) == 2:
        a, b = centres["info_player_covenant"], centres["info_player_warden"]
        m2 = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        e, p = min(chokes, key=lambda ep: _dist2(ep[1], m2))
        views.append(view("mid_choke", (p[0], p[1], p[2] - 8 + EYE), _yaw(p, a)))
    for i, (e, p) in enumerate(h for h in hints if h[1] and h[0]["keys"].get("hint") in ("1", "2")):
        kind = "sniper" if e["keys"]["hint"] == "1" else "choke"
        eye = (p[0], p[1], p[2] - 8 + EYE)
        if any(v.pos == eye for v in views):
            continue            # the mid choke is already shown
        views.append(view(f"{kind}_{i:02d}", eye, _yaw(p, mid)))
    return views


def _view_lengths(bsp: Bsp, eye, yaws, reach: float = 3000.0):
    """How far a level view from ``eye`` goes in each direction before the world stops it."""
    import numpy as np

    r = np.arange(16.0, reach, 16.0)
    ang = np.radians(yaws)[:, None]
    pts = np.stack([eye[0] + np.cos(ang) * r, eye[1] + np.sin(ang) * r, np.full((len(yaws), len(r)), eye[2])], -1)
    blocked = np.isin(bsp.point_contents(pts.reshape(-1, 3)).reshape(len(yaws), len(r)), (CONTENTS_SOLID, CONTENTS_SKY))
    return np.where(blocked.any(axis=1), blocked.argmax(axis=1), len(r)) * 16.0


def _open_yaw(bsp: Bsp, eye, want: float, steps: int = 24) -> float:
    """The yaw within 90 degrees of ``want`` that sees farthest (ties go to ``want``)."""
    import numpy as np

    yaws = want + np.linspace(-90.0, 90.0, steps // 2 + 1)
    free = _view_lengths(bsp, eye, yaws)
    score = free * (1.0 + 0.5 * np.cos(np.radians(yaws - want)))
    return float(yaws[int(score.argmax())])


def _yaw(a, b) -> float:
    return math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))


def screenshots(name: str, views: list[View], a: argparse.Namespace, game: Path, out: Path,
                report: Report) -> list[Path]:
    if not views:
        return []
    user = out / "user"
    if user.exists():
        shutil.rmtree(user)
    w, h = a.size
    cmd = ["xvfb-run", "-a", "-s", "-screen 0 1280x720x24", a.bin / f"spellstrike{EXE}", "-basedir", a.base,
           "-game", game, "-userdir", user, "-nosound", "-windowed", "-nomessagebox", "-width", w, "-height", h,
           "+sv_cheats", "1", "+map", name, "+r_fixed_time", "0.05", "+cl_drawhud", "0", "+wait", "5"]
    for v in views:
        cmd += ["+setviewpos", f"{v.pos[0]:.0f}", f"{v.pos[1]:.0f}", f"{v.pos[2]:.0f}", f"{v.pitch:g}",
                f"{v.yaw:.0f}", "+wait", "2", "+screenshot", v.label, "+wait", "2"]
    cmd += ["+quit"]
    if shutil.which("xvfb-run") is None:
        report.add("info", "pictures", "xvfb-run not found: no screenshots")
        return []
    try:
        proc = run(cmd, timeout=600)
    except subprocess.TimeoutExpired:
        report.add("warning", "pictures", "the client timed out taking screenshots")
        return []
    (out / "client.log").write_text(proc.stdout + proc.stderr, encoding="utf-8")
    shots = []
    for v in views:
        p = user / "screenshots" / f"{v.label}.png"
        if p.exists():
            dst = out / "shots" / p.name
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(p, dst)
            shots.append(dst)
        else:
            report.add("warning", "pictures", f"no screenshot for {v.label}")
    errors = [ln for ln in (proc.stdout + proc.stderr).splitlines() if ln.startswith(("ERROR:", "FATAL:"))]
    for ln in errors[:5]:
        report.add("warning", "client", ln)
    return shots


def contact_sheet(shots: list[Path], path: Path, title: str) -> None:
    from PIL import Image, ImageDraw

    if not shots:
        return
    tw, th = 480, 270
    cols = 3
    rows = (len(shots) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * tw, rows * (th + 18) + 22), (18, 18, 22))
    d = ImageDraw.Draw(sheet)
    d.text((6, 4), title, fill=(230, 230, 220))
    for i, p in enumerate(shots):
        im = Image.open(p).convert("RGB").resize((tw, th), Image.BILINEAR)
        r, c = divmod(i, cols)
        sheet.paste(im, (c * tw, 22 + r * (th + 18)))
        d.text((c * tw + 4, 22 + r * (th + 18) + th + 2), p.stem, fill=(220, 220, 210))
    sheet.save(path)


def plan_view(src: Source, ents: list[dict[str, Any]], views: list[View], path: Path) -> bool:
    if src.mapfile is None:
        return False
    from mapgen.preview import render_annotated

    render_annotated(src.mapfile, path, src.air, [(v.label, v.pos, v.yaw) for v in views])
    return True


def pace_view(src: Source, log: Path, path: Path) -> bool:
    if src.mapfile is None or not log.exists():
        return False
    from mapgen.preview import render_pace

    return render_pace(src.mapfile, path, src.air, *parse_map_pace(log.read_text(encoding="utf-8")))


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def main(argv: Sequence[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("map", help="layout name, layout .py file or .map file")
    ap.add_argument("--out", help="scratch directory (default: <tmp>/map_report/<name>)")
    ap.add_argument("--bin", default=str(ROOT / "build" / "stable" / "bin"))
    ap.add_argument("--base", default=str(ROOT / "build" / "stable" / "base"))
    ap.add_argument("--ericw", default=str(ROOT / "tools" / "bin" / "ericw-tools"))
    ap.add_argument("--threads", type=int, default=3)
    ap.add_argument("--fast", action="store_true", help="fast compile (vis -fast, no -extra4/-bounce)")
    ap.add_argument("--full", action="store_true", help="compile everything, also what did not change")
    ap.add_argument("--bots", type=int, default=0, metavar="N", help="play N bot matches on the compiled map")
    ap.add_argument("--bots-seed", type=int, default=1000, help="sv_seed of the first bot match")
    ap.add_argument("--no-shots", action="store_true", help="skip the eye-level screenshots")
    ap.add_argument("--view", action="append", default=[], type=parse_view, metavar="NAME:X,Y,Z,YAW[,PITCH]",
                    help="one more eye-level picture (Z is the eye: floor + 64); repeat for more")
    ap.add_argument("--size", default="960x540", help="screenshot size WxH")
    ap.add_argument("--json")
    a = ap.parse_args(argv)
    a.bin, a.base, a.ericw = Path(a.bin), Path(a.base), Path(a.ericw)
    try:
        a.size = tuple(int(v) for v in a.size.lower().split("x"))
    except ValueError:
        print(f"{TOOL}: bad --size {a.size}", file=sys.stderr)
        return 2
    t0 = time.monotonic()
    report = Report()
    try:
        for tool in ("grimc", "texc", "spellstrike_ds", "spellstrike"):
            if not (a.bin / f"{tool}{EXE}").exists():
                raise InfraError(f"missing {a.bin / (tool + EXE)}")
        if not (a.ericw / f"qbsp{EXE}").exists():
            raise InfraError(f"ericw-tools not found in {a.ericw} (python3 tools/fetch_tools.py)")
        src = load_source(a.map)
        out = Path(a.out) if a.out else Path(tempfile.gettempdir()) / "map_report" / src.name
        for part in (ROOT / "content", ROOT / "build"):
            if out.resolve() == part.resolve() or part.resolve() in out.resolve().parents:
                raise InfraError(f"--out must not be inside {part}")
        out.mkdir(parents=True, exist_ok=True)
        run_report(src, a, out, report)
    except InfraError as exc:
        print(f"{TOOL}: {exc}", file=sys.stderr)
        return 2
    for f in report.findings:
        print(f"{TOOL}: [{f['check']}] {f['severity']}: {f['message']}")
    for ln in report.lines:
        print(f"  {ln}")
    n_err = report.errors()
    ok = n_err == 0
    m = report.metrics
    summary = (f"{src.name}: {n_err} error(s), {sum(1 for f in report.findings if f['severity'] == 'warning')} "
               f"warning(s); mean luxel {m.get('mean_luxel', '?')}, dark floor {m.get('floor_dark_percent', '?')}%, "
               f"envelope {m.get('envelope', {}).get('long', '?')} x {m.get('envelope', {}).get('short', '?')}, "
               f"rules {_rules_word(report.rules)}")
    print(f"{TOOL}: {'OK' if ok else 'FAIL'} ({summary}, {time.monotonic() - t0:.0f} s)")
    if a.json:
        Path(a.json).parent.mkdir(parents=True, exist_ok=True)
        Path(a.json).write_text(json.dumps({"tool": TOOL, "ok": ok, "summary": summary,
                                            "duration_s": round(time.monotonic() - t0, 3),
                                            "findings": report.findings, "metrics": _jsonable(report.metrics),
                                            "rules": report.rules, "pictures": report.pictures}, indent=2) + "\n",
                                encoding="utf-8")
    return 0 if ok else 1


def _rules_word(rules: dict[str, Any]) -> str:
    if not rules:
        return "not run"
    if rules.get("reason"):
        return rules["reason"]
    return "PASS" if rules.get("ok") else "FAIL"


def run_report(src: Source, a: argparse.Namespace, out: Path, report: Report) -> None:
    ents = source_entities(src)
    info = check_source(src, ents, report)
    report.metrics["source"] = {k: v for k, v in info.items() if k not in ("textures", "sites", "buy_zones")}
    report.say(f"source: {info['entity_count']} entities, {info['brushes']['world']} world + "
               f"{info['brushes']['detail']} detail brushes, {len(info['textures'])} textures, "
               f"{info['skill_trim_faces']} skill-trim faces; hints {info['hints']['kinds']}")
    for s, d in sorted(info["hints"]["per_site"].items()):
        report.say(f"source: Nexus {s} hints {d}; lights {info['lights'].get(s)}")
    game = out / "game"
    gbsp = compile_map(src, a, out, report)
    if gbsp is None:
        return
    overlay_assets(set(info["textures"]), a, game, report)
    grimc_validate(gbsp, a, report)
    bsp_path = out / "work" / src.name / f"{src.name}.bsp"
    bsp = None
    if bsp_path.exists():
        bsp = Bsp(bsp_path)
        light = light_report(bsp, info["sites"], src.air, report)
        floors = light.pop("floors", set())
        report.metrics.update({k: v for k, v in light.items() if k != "dark_spots"})
        report.metrics["dark_spots"] = light.get("dark_spots", [])[:10]
        report.say(f"light: floor mean {light.get('floor_mean')}, min {light.get('floor_min')}, "
                   f"{light.get('floor_dark_percent')}% under 22%; all faces mean {light.get('all_mean')}; "
                   f"blown {light.get('blown_percent')}%")
        for s, d in light.get("sites", {}).items():
            report.say(f"light: Nexus {s} floor {d['tone']} rgb {d['rgb']}; floor materials within 768 u: "
                       f"{', '.join(d['floor_materials'])}")
        if light.get("rooms"):
            report.say("light: rooms (floor mean) " + ", ".join(f"{k} {v:g}" for k, v in light["rooms"].items()))
        env = light.get("envelope", {})
        report.say(f"envelope: {env.get('long')} x {env.get('short')} u")
        report.metrics["odd_heights"] = len(check_heights(ents, floors, src.air, report))
        report.metrics["sight"] = sight_report(bsp, ents, report)
        report.say(f"sight: {report.metrics['sight']}")
        views = spawn_views(bsp, ents, report)
        report.say(f"sight: a spawn point looks {min(views, default=0):g} u or farther")
    report.rules = map_rules(src.name, a, game, report)
    if a.bots > 0:
        report.metrics["bots"] = bot_matches(src.name, a, game, report)
    views = viewpoints(ents, info["sites"], bsp) + a.view
    if plan_view(src, ents, views, out / "plan.png"):
        report.pictures.append(str(out / "plan.png"))
    if pace_view(src, out / "map_rules.log", out / "pace.png"):
        report.pictures.append(str(out / "pace.png"))
    if not a.no_shots:
        shots = screenshots(src.name, views, a, game, out, report)
        if shots:
            contact_sheet(shots, out / "contact.png", f"{src.name}: eye-level views")
            report.pictures += [str(out / "contact.png")] + [str(s) for s in shots]
    report.say(f"pictures: {out}")


def _jsonable(v):
    if isinstance(v, dict):
        return {str(k): _jsonable(x) for k, x in v.items()}
    if isinstance(v, (list, tuple, set)):
        return [_jsonable(x) for x in v]
    if hasattr(v, "item"):
        return v.item()
    return v


if __name__ == "__main__":
    sys.exit(main())
