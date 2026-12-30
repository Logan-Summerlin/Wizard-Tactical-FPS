#!/usr/bin/env python3
"""One map, one report: compiles a map in a scratch directory and says whether it is good. Nothing in content/ changes.

The map is a layout (a module of tools/content_gen/mapgen/layouts or a .py file with build() and NAME) or a .map file.
  source    5 spawns per team, two sites, one info_map_params and sky light, gates, breakables, doorways, room and yard
            sizes, cover heights, clutter (solid things that neither hide a player nor belong to a wall), fires within
            reach, textures
  compile   grimc entities, bridge (ericw-tools; steps whose input did not change are reused) and validate
  light     from the compiled BSP: dark floor with positions, glare, contrast and mean per room, warm site A and cool B
  spawns    no spawn point looks at a wall close by
  rules     the game's own map rules on the dedicated server (+map_rules: travel times, hints, sightlines, envelope)
  bots      --bots N: matches on this compile (bot_matches.py), with the Covenant's share per map and site
  pictures  pace.png (who is first where, the engagement areas), plan.png, eye-level screenshots and contact.png

  python3 tools/ci/map_report.py velthar_spire --fast --bots 8 --view hall:0,-200,64,90
"""
from __future__ import annotations

import importlib
import importlib.util
import json
import math
import re
import shutil
import struct
import subprocess
import sys
from collections import defaultdict
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Iterator, Sequence

import numpy as np

from common import (CONTENT, ERICW, ROOT, XVFB, InfraError, Report, arguments, binary, main_status, parse, run,
                    shipped_maps)

sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tools" / "content_gen")]  # build_content, mapgen
from build_content import Builder  # noqa: E402  (path set up above)

Vec = Sequence[float]

ROUND_TIME = 100
MIN_TEXTURES = 90
GATE_SECONDS = 12
SITE_SIDE = (384, 640)
MAX_ROOM, MAX_YARD = (1152, 1.0e6), (1408, 1.5e6)  # longest side, floor area
ROOM_JOIN = 448  # air boxes joined by an opening wider than this are one room
ODD_HEIGHTS = ((41, 55), (57, 79))  # cover tops at which only a head shows
KNEE, HEAD = 18, 104  # what is lower is a step, what is higher over the heads
COVER_WIDTH, SNAG = 48, 24  # the least width that hides a player, the least a solid thing stands out from a wall
HEARTH = 64  # an air box this shallow is the recess of a hearth
EYE = 64.0
MIN_SPAWN_VIEW = 320.0
# Luxel bytes: 128 is full bright.
DARK, BLOWN, MEAN, ROOM_MEAN = 0.22 * 128, 250.0, (85.0, 150.0), (70.0, 175.0)
MAX_DARK_PERCENT, MAX_BLOWN_PERCENT, MAX_CONTRAST = 1.0, 1.0, 4.0
COVENANT_PERCENT, SITE_PERCENT, MIN_BOT_ROUNDS = (35.0, 65.0), 64.0, 100

SPAWNS = {"info_player_covenant": 1, "info_player_warden": 2}
TOOL_TEXTURES = {"clip", "skip", "hint", "trigger", "origin", "nodraw"}
SOLID, SKY = -2, -6  # leaf contents


@dataclass
class Brush:
    mins: Vec
    maxs: Vec
    textures: set[str]


@dataclass
class Ent:
    name: str
    keys: dict[str, str]
    brushes: list[Brush]

    @property
    def origin(self) -> Vec:
        return tuple(float(v) for v in self.keys.get("origin", "0 0 0").split())

    def bounds(self) -> tuple[Vec, Vec]:
        return (tuple(min(b.mins[i] for b in self.brushes) for i in range(3)),
                tuple(max(b.maxs[i] for b in self.brushes) for i in range(3)))


def parse_map(text: str) -> Iterator[tuple[dict[str, str], list[list[str]]]]:
    """(keys, brushes as lists of face lines) of each entity of a .map file."""
    depth, keys, brushes = 0, {}, []
    for line in map(str.strip, text.splitlines()):
        if line == "{":
            depth += 1
            if depth == 1:
                keys, brushes = {}, []
            else:
                brushes.append([])
        elif line == "}":
            depth -= 1
            if depth == 0:
                yield keys, brushes
        elif line.startswith('"'):
            keys.update([line.strip('"').split('" "')])
        elif line.startswith("("):
            brushes[-1].append(line)


@dataclass
class Source:
    name: str
    text: str
    mapfile: Any = None  # the generator's map and air boxes, when the source is a layout
    air: list[Any] = field(default_factory=list)
    ents: dict[str, list[Ent]] = field(default_factory=lambda: defaultdict(list))

    def __post_init__(self) -> None:
        for keys, faces in parse_map(self.text):
            brushes = []
            for lines in faces:
                points = [tuple(map(float, p.split())) for ln in lines for p in re.findall(r"\(([^()]*)\)", ln)[:3]]
                brushes.append(Brush(tuple(map(min, zip(*points))), tuple(map(max, zip(*points))),
                                     {ln.split(')')[3].split()[0] for ln in lines}))
            self.ents[keys["classname"]].append(Ent(keys["classname"], keys, brushes))

    def sites(self) -> dict[str, tuple[Vec, Vec]]:
        return {e.keys.get("site", "A"): e.bounds() for e in self.ents["func_nexus"]}


def load_source(arg: str) -> Source:
    path = Path(arg)
    if path.suffix == ".map":
        return Source(path.stem, path.read_text(encoding="ascii", errors="replace"))
    if path.suffix == ".py":
        spec = importlib.util.spec_from_file_location(path.stem, path)
        layout = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(layout)
    else:
        layout = importlib.import_module(f"mapgen.layouts.{arg}")
    mapfile = layout.build()
    air = list(layout.negative_space().air) if hasattr(layout, "negative_space") else []
    return Source(layout.NAME, mapfile.to_text(), mapfile, air)


class MapReport(Report):
    def expect(self, ok: Any, message: str) -> None:
        if not ok:
            self.fail(message)

    def prefer(self, ok: Any, message: str) -> None:
        if not ok:
            self.say(f"warning: {message}")


# --- the map source ------------------------------------------------------------------------------------------------

def check_source(src: Source, rep: MapReport) -> None:
    ents = src.ents
    for name in SPAWNS:
        rep.expect(len(ents[name]) == 5, f"{len(ents[name])} {name}, expected 5")
    sites = src.sites()
    rep.expect(set(sites) == {"A", "B"}, f"func_nexus sites {sorted(sites)}, expected A and B")
    for name, (mins, maxs) in sites.items():
        side = max(maxs[0] - mins[0], maxs[1] - mins[1])
        rep.prefer(SITE_SIDE[0] <= side <= SITE_SIDE[1], f"Nexus {name} is {side:g} across, expected 384-640")
    params = ents["info_map_params"]
    rep.expect(len(params) == 1, f"{len(params)} info_map_params, expected 1")
    for e in params:
        time = e.keys.get("roundtime")
        rep.expect(time == str(ROUND_TIME), f"round time {time}, expected {ROUND_TIME}")
    rep.expect(len(ents["light_environment"]) <= 1, "more than one light_environment")
    rep.expect(len(ents["func_portcullis"]) <= 1, "more than one timed gate")
    for gate in ents["func_portcullis"]:
        delay = float(gate.keys.get("open_delay", 20))
        rep.prefer(delay <= GATE_SECONDS, f"the gate opens {delay:g} s after the freeze, at most {GATE_SECONDS}")
    rep.prefer(len(ents["func_breakable"]) <= 2, "more than two breakables")
    textures = {t for group in ents.values() for e in group for b in e.brushes for t in b.textures}
    drawn = {t for t in textures if t not in TOOL_TEXTURES and not t.startswith("sky")}
    gray = any(t.startswith("gb_") for t in drawn)  # a gray box has no art to count
    rule = rep.expect if src.name in shipped_maps() else rep.prefer  # the test keep has only what the tests need
    rule(gray or len(drawn) >= MIN_TEXTURES, f"{len(drawn)} different textures, at least {MIN_TEXTURES} expected")
    rep.say(f"source: {sum(map(len, ents.values()))} entities, {len(drawn)} textures, skill routes "
            f"{'marked' if 'kit_skill' in textures else 'not marked'} (kit_skill)")
    check_doorways(src.air, rep)
    check_rooms(src.air, rep)
    check_clutter(src, rep)
    check_fires(src, rep)


def overlap(a: Any, b: Any) -> list[float]:
    return [min(a.maxs[i], b.maxs[i]) - max(a.mins[i], b.mins[i]) for i in range(3)]


def check_doorways(air: list[Any], rep: MapReport) -> None:
    for i, a in enumerate(air):
        for b in air[i + 1:]:
            x, y, height = overlap(a, b)
            if min(x, y) != 0 or max(x, y) <= 0 or height <= 0:
                continue  # not two rooms that share a wall
            width, name = max(x, y), f"doorway {a.name} <-> {b.name}"
            rep.prefer(not 64 < width < 96, f"{name} is {width:g} wide, not between 64 and 96")
            rep.prefer(height >= 128 or width < 96, f"{name} is {height:g} tall, at least 128")
            rep.prefer(width <= 576, f"{name} is {width:g} wide, at most 576 to cross")


def floor_area(boxes: list[Any]) -> float:
    """The area the boxes cover seen from above, overlaps counted once."""
    xs, ys = (sorted({v for b in boxes for v in (b.mins[i], b.maxs[i])}) for i in (0, 1))
    return sum((x1 - x0) * (y1 - y0) for x0, x1 in zip(xs, xs[1:]) for y0, y1 in zip(ys, ys[1:])
               if any(b.mins[0] <= x0 and x1 <= b.maxs[0] and b.mins[1] <= y0 and y1 <= b.maxs[1] for b in boxes))


def check_rooms(air: list[Any], rep: MapReport) -> None:
    """Air boxes that overlap or share a wide opening are one room (or one yard, under the sky)."""
    rooms: list[list[Any]] = []
    for box in air:
        joined = [r for r in rooms if any(box.sky == o.sky and min(o3 := overlap(box, o)) >= 0 and o3[2] > 0
                                          and max(o3[:2]) > ROOM_JOIN for o in r)]
        rooms = [r for r in rooms if r not in joined] + [[box, *(o for r in joined for o in r)]]
    for boxes in rooms:
        sides = [max(b.maxs[i] for b in boxes) - min(b.mins[i] for b in boxes) for i in (0, 1)]
        side, area = MAX_YARD if boxes[0].sky else MAX_ROOM
        name = "+".join(b.name for b in boxes)
        rep.expect(max(sides) <= side or min(sides) <= 256, f"{name} is {max(sides):g} long, at most {side}")
        floor = floor_area(boxes)
        rep.expect(floor <= area, f"{name} has {floor / 1e3:.0f}k of floor, at most {area / 1e3:g}k")


def check_clutter(src: Source, rep: MapReport) -> None:
    """Whatever a player can bump into must be worth it: big enough to hide behind, or part of a wall. Finds the solid
    things between knee and head height that are neither: props, posts, trim that catches a player who runs along a
    wall."""
    solid = [b for name in ("worldspawn", "func_detail", "func_wall", "func_breakable") for e in src.ents[name]
             for b in e.brushes if not b.textures <= TOOL_TEXTURES and not any(t.startswith("sky") for t in b.textures)]
    found: dict[int, tuple[Brush, Any]] = {}
    for a in src.air:
        low, high = a.mins[2] + KNEE, min(a.mins[2] + HEAD, a.maxs[2])
        for b in solid:
            if all(b.mins[i] < a.maxs[i] - 1 and b.maxs[i] > a.mins[i] + 1 for i in (0, 1)) and \
                    b.mins[2] < high and b.maxs[2] > low:
                found.setdefault(id(b), (b, a))
    things: list[list[tuple[Brush, Any]]] = []  # brushes that touch are one thing
    for item in found.values():
        touching = [t for t in things if any(all(item[0].mins[i] <= o.maxs[i] and o.mins[i] <= item[0].maxs[i]
                                                 for i in range(3)) for o, _ in t)]
        things = [t for t in things if t not in touching] + [[item, *(o for t in touching for o in t)]]
    rep.say(f"clutter: {len(things)} solid things stand in {len(src.air)} rooms, yards and passages")
    for thing in things:
        mins = [min(b.mins[i] for b, _ in thing) for i in range(3)]
        maxs = [max(b.maxs[i] for b, _ in thing) for i in range(3)]
        across, along = sorted(maxs[i] - mins[i] for i in (0, 1))
        what = f"a solid thing {across:g} x {along:g} at {fmt(mins)} in {thing[0][1].name}"
        rep.expect(along >= COVER_WIDTH, f"{what} is too small to hide behind: remove it or make it cover")
        for i in (0, 1):
            at_wall = all(mins[i] <= a.mins[i] or maxs[i] >= a.maxs[i] for _, a in thing)
            inner = max(min(maxs[i], a.maxs[i]) - max(mins[i], a.mins[i]) for _, a in thing)
            rep.expect(not at_wall or inner >= SNAG or maxs[1 - i] - mins[1 - i] < SNAG,
                       f"{what} stands {inner:g} out from its wall and only catches players: make it a ghost")


def check_fires(src: Source, rep: MapReport) -> None:
    """Fire hangs on a wall over everybody's head, or burns in the recess of a hearth: nobody runs into one."""
    for e in src.ents["env_sprite"]:
        rooms = [a for a in src.air if all(a.mins[i] <= e.origin[i] <= a.maxs[i] for i in range(3))]
        if "flame" not in e.keys["model"] or any(min(a.maxs[i] - a.mins[i] for i in (0, 1)) <= HEARTH for a in rooms):
            continue
        low = [a.name for a in rooms if e.origin[2] - a.mins[2] < HEAD]
        rep.expect(not low, f"a fire at {fmt(e.origin)} burns within reach in {', '.join(low)}: hang it on a wall")


def check_heights(src: Source, floors: set[float], rep: MapReport) -> None:
    """Cover that stands on a floor and ends at a height where only a head shows. Without air boxes to tell the
    structure from the cover, only the brush entities on the floors of the compiled map are checked."""
    def stands(b: Brush) -> bool:
        if not src.air:
            return b.mins[2] in floors
        return any(a.mins[2] == b.mins[2] and all(a.mins[i] <= b.mins[i] and b.maxs[i] <= a.maxs[i] for i in (0, 1))
                   for a in src.air)

    def is_step(b: Brush, others: list[Brush]) -> bool:
        return any(o.mins[2] == b.mins[2] and 0 < abs(o.maxs[2] - b.maxs[2]) <= 18 and
                   all(o.mins[i] <= b.maxs[i] and b.mins[i] <= o.maxs[i] for i in (0, 1)) for o in others)

    def carries(b: Brush, others: list[Brush]) -> bool:
        return any(o.mins[2] == b.maxs[2] and all(o.mins[i] < b.maxs[i] and b.mins[i] < o.maxs[i] for i in (0, 1))
                   for o in others)

    odd = [b for name in (*(["worldspawn"] if src.air else []), "func_detail", "func_wall", "func_breakable")
           for e in src.ents[name] for b in e.brushes
           if any(lo <= b.maxs[2] - b.mins[2] <= hi for lo, hi in ODD_HEIGHTS) and not b.textures & TOOL_TEXTURES
           and min(b.maxs[0] - b.mins[0], b.maxs[1] - b.mins[1]) >= 24 and stands(b) and not is_step(b, e.brushes)
           and not carries(b, e.brushes)]
    for b in odd[:10]:
        rep.prefer(False, f"cover {b.maxs[2] - b.mins[2]:g} tall at {fmt(b.mins)}: use 40, 56 or 96")
    rep.prefer(len(odd) <= 10, f"... and {len(odd) - 10} more")


def fmt(p: Vec) -> str:
    return "(" + " ".join(f"{v:.0f}" for v in p) + ")"


# --- compile --------------------------------------------------------------------------------------------------------

def compile_map(src: Source, a: Any, rep: MapReport) -> Path | None:
    """Compiles into <out>/game; returns the BSP of ericw-tools, or None after a failure."""
    source, target = a.out / "src" / f"{src.name}.map", a.out / "game" / "maps" / f"{src.name}.gbsp"
    for path in (source, target):
        path.parent.mkdir(parents=True, exist_ok=True)
    source.write_text(src.text, encoding="ascii", newline="\n")
    grimc = binary(a.build, "grimc")
    schema, project = ["--schema", CONTENT / "defs" / "entities.gdf"], ["--project", CONTENT / "game.gdf"]
    p = run([grimc, "entities", *schema, source, "--werror"], a.out / "entities")
    rep.expect(p.code == 0, f"entities:\n{p.log}")
    p = run([grimc, "bridge", source, "-o", target, "--textures", CONTENT / "textures", "--ericw", ERICW, "--work",
             a.out / "work", *project, *schema, "--threads", a.threads, *(["--fast"] if a.fast else []),
             *([] if a.full else ["--reuse"])], a.out / "compile", 1800)
    if p.code != 0:
        told = re.findall(r"(?:warning|error): (.*)", p.log) or p.log.splitlines()[-6:]
        rep.fail("compile: " + "\n  ".join(told))
        return None
    p = run([grimc, "validate", target, *schema, *project], a.out / "validate")
    for line in re.findall(r"^\s*((?:budgets|light floor|spawns|pvs|navmesh):.*)$", p.log, re.M):
        rep.say(line)
    rep.expect(p.code == 0, "validate: " + " | ".join(re.findall(r".*(?:FAIL|error).*", p.log))[-400:])
    mean = re.search(r"light floor: .* mean ([\d.]+)", p.log)
    rep.expect(mean and MEAN[0] <= float(mean[1]) <= MEAN[1], f"mean luxel {mean and mean[1]}, expected {MEAN}")
    return a.out / "work" / src.name / f"{src.name}.bsp"


def overlay_textures(src: Source, a: Any, rep: MapReport) -> None:
    """Builds the map's textures and skies that base/ lacks, or has in an older version, into <out>/game."""
    used = {t.lstrip("*") for group in src.ents.values() for e in group for b in e.brushes for t in b.textures}
    game = Builder(a.build / "bin", a.out / "game", a.threads)
    base = Builder(a.build / "bin", a.build / "base", a.threads)
    jobs = [j for j in base.texture_jobs() if j.output.stem in used and "models" not in j.output.parts]
    game.run_jobs("textures", [j for j in jobs if not base.fresh(j.output, base.key(j.inputs, j.command))])
    for name in ("materials.gdf", "surfaces.gdf"):
        (game.out / "defs").mkdir(parents=True, exist_ok=True)
        shutil.copy2(CONTENT / "defs" / name, game.out / "defs" / name)
    for name in sorted(used - TOOL_TEXTURES - {j.output.stem for j in jobs}):
        rep.prefer(False, f"texture '{name}' has no source in content/textures")


# --- the compiled BSP ------------------------------------------------------------------------------------------------

class Bsp:
    """Planes, nodes, leafs and the world's faces with their RGB lightmaps, from a BSP2 of ericw-tools."""

    def __init__(self, path: Path) -> None:
        data = path.read_bytes()
        if data[:4] != b"BSP2":
            raise InfraError(f"{path} is not a BSP2 file")
        lumps = [struct.unpack_from("<ii", data, 4 + i * 8) for i in range(15)]

        def lump(index: int, dtype: Any) -> Any:
            offset, size = lumps[index]
            return np.frombuffer(data, dtype=np.dtype(dtype), count=size // np.dtype(dtype).itemsize, offset=offset)

        self.planes = lump(1, [("n", "<f4", 3), ("d", "<f4"), ("type", "<i4")])
        self.verts = lump(3, ("<f4", 3))
        self.nodes = lump(5, [("plane", "<i4"), ("child", "<i4", 2), ("bounds", "<f4", 6), ("faces", "<u4", 2)])
        self.texinfo = lump(6, [("vecs", "<f4", (2, 4)), ("miptex", "<i4"), ("flags", "<i4")])
        self.faces = lump(7, [("plane", "<i4"), ("side", "<i4"), ("edge", "<i4"), ("edges", "<i4"), ("texinfo", "<i4"),
                              ("styles", "u1", 4), ("light", "<i4")])
        self.leafs = lump(10, [("contents", "<i4"), ("vis", "<i4"), ("bounds", "<f4", 6), ("marks", "<u4", 2),
                               ("ambient", "u1", 4)])
        self.edges, self.surfedges = lump(12, ("<u4", 2)), lump(13, "<i4")
        world = lump(14, [("bounds", "<f4", 9), ("heads", "<i4", 4), ("leafs", "<i4"), ("face", "<i4"),
                          ("faces", "<i4")])[0]
        self.head, self.first_face, self.face_count = world["heads"][0], world["face"], world["faces"]
        names = data[lumps[2][0]:sum(lumps[2])]
        offsets = struct.unpack_from(f"<{struct.unpack_from('<i', names)[0]}i", names, 4)
        self.textures = [names[o:o + 16].split(b"\0")[0].decode("ascii").lower() if o >= 0 else "" for o in offsets]
        self.rgb = np.zeros((0, 3), dtype=np.uint8)
        bspx = data.find(b"BSPX", max(sum(entry) for entry in lumps))  # extra lumps behind the standard ones
        for i in range(struct.unpack_from("<i", data, bspx + 4)[0] if bspx >= 0 else 0):
            name, offset, size = struct.unpack_from("<24sii", data, bspx + 8 + i * 32)
            if name.rstrip(b"\0") == b"RGBLIGHTING":
                self.rgb = np.frombuffer(data, dtype=np.uint8, count=size, offset=offset).reshape(-1, 3)

    def contents(self, points: Any) -> Any:
        """The leaf contents of (N, 3) points in the world."""
        node = np.full(len(points), self.head, dtype=np.int64)
        while (active := np.nonzero(node >= 0)[0]).size:
            plane = self.planes[self.nodes["plane"][node[active]]]
            front = (points[active] * plane["n"]).sum(axis=1) >= plane["d"]
            node[active] = self.nodes["child"][node[active], np.where(front, 0, 1)]
        return self.leafs["contents"][-(node + 1)]

    def view_lengths(self, eye: Vec, yaws: Any) -> Any:
        """How far level views from `eye` go before the world stops them, at most 3000."""
        r, angle = np.arange(16.0, 3000.0, 16.0), np.radians(yaws)[:, None]
        x, y = eye[0] + np.cos(angle) * r, eye[1] + np.sin(angle) * r
        points = np.stack([x, y, np.full_like(x, eye[2])], -1)
        blocked = np.isin(self.contents(points.reshape(-1, 3)).reshape(x.shape), (SOLID, SKY))
        return np.where(blocked.any(axis=1), blocked.argmax(axis=1), len(r)) * 16.0

    def lit_faces(self) -> Iterator[tuple[str, Any, Any, Any]]:
        """(texture, normal, luxel positions, luxel colours with all light styles on) of the drawn world faces."""
        for f in self.faces[self.first_face:self.first_face + self.face_count]:
            styles, info = int((f["styles"] != 255).sum()), self.texinfo[f["texinfo"]]
            texture = self.textures[info["miptex"]]
            if f["light"] < 0 or not styles or info["flags"] & 1 or texture in TOOL_TEXTURES:
                continue
            walk = self.surfedges[f["edge"]:f["edge"] + f["edges"]]
            corners = self.verts[self.edges[np.abs(walk), np.where(walk < 0, 1, 0)]].astype(np.float64)
            vecs, plane = info["vecs"].astype(np.float64), self.planes[f["plane"]]
            st = corners @ vecs[:, :3].T + vecs[:, 3]
            lo, hi = np.floor(st.min(axis=0) / 16), np.ceil(st.max(axis=0) / 16)
            w, h = (hi - lo).astype(int) + 1
            first = f["light"]
            layers = self.rgb[first:first + styles * w * h].reshape(styles, w * h, 3)
            t, s = np.mgrid[0:h, 0:w]
            # A luxel's position solves [S; T; N] p = [s, t, d].
            rhs = np.stack([(lo[0] + s.ravel()) * 16 - vecs[0, 3], (lo[1] + t.ravel()) * 16 - vecs[1, 3],
                            np.full(w * h, plane["d"])])
            points = np.linalg.solve(np.stack([vecs[0, :3], vecs[1, :3], plane["n"]]), rhs).T
            colours = np.minimum(255.0, layers.sum(axis=0, dtype=float))
            yield texture, plane["n"] * (-1 if f["side"] else 1), points, colours


def check_light(bsp: Bsp, src: Source, rep: MapReport) -> set[float]:
    """Checks the lightmaps; returns the heights of the level floors."""
    faces = [(t, n, p, c, c @ np.array([0.299, 0.587, 0.114])) for t, n, p, c in bsp.lit_faces()]
    floor = [f for f in faces if f[1][2] > 0.7]
    if not floor:
        rep.fail("no lit floor in the compiled map")
        return set()
    at, colour, luma = (np.concatenate([f[i] for f in floor]) for i in (2, 3, 4))
    texture = np.concatenate([np.full(len(f[4]), f[0]) for f in floor])
    everything = np.concatenate([f[4] for f in faces])
    dark, blown = 100 * (luma < DARK).mean(), 100 * (everything >= BLOWN).mean()
    size = np.ptp(at[:, :2], axis=0)
    rep.say(f"light: floor {max(size):.0f} x {min(size):.0f}, mean {luma.mean():.1f}, {dark:.2f}% dark")
    rep.expect(dark <= MAX_DARK_PERCENT, f"{dark:.2f}% of the floor is darker than 22%, at most {MAX_DARK_PERCENT:g}%")
    rep.prefer(blown <= MAX_BLOWN_PERCENT, f"{blown:.2f}% of the luxels are blown out")
    cells, index, counts = np.unique(at[luma < DARK] // (192, 192, 64), axis=0, return_inverse=True, return_counts=True)
    for i in np.argsort(-counts)[:5] if len(cells) else []:
        rep.say(f"dark: {counts[i]} floor luxels round {fmt(at[luma < DARK][index.ravel() == i].mean(axis=0))}")
    for name, (mins, maxs) in src.sites().items():
        inside = ((at[:, :2] >= mins[:2]) & (at[:, :2] <= maxs[:2])).all(axis=1) & (abs(at[:, 2] - mins[2]) < 24)
        if not inside.any():
            continue
        r, _, b = colour[inside].mean(axis=0)
        tone, mean = "warm" if r > b * 1.05 else "cool" if b > r * 1.05 else "neutral", luma[inside].mean()
        near = (np.hypot(*(at[:, :2] - np.add(mins, maxs)[:2] / 2).T) < 768) & (abs(at[:, 2] - mins[2]) < 32)
        rep.say(f"light: Nexus {name} {tone}, floor mean {mean:.0f}, materials {', '.join(np.unique(texture[near]))}")
        rep.prefer(tone == ("warm" if name == "A" else "cool"), f"Nexus {name} is lit {tone} (A warm, B cool)")
        rep.prefer(ROOM_MEAN[0] <= mean <= ROOM_MEAN[1], f"Nexus {name} has a floor mean of {mean:.0f}, not 70-175")
    for box in src.air:
        inside = ((at[:, :2] > box.mins[:2]) & (at[:, :2] < box.maxs[:2])).all(axis=1)
        inside &= abs(at[:, 2] - box.mins[2]) < 4
        if inside.sum() < 8:
            continue
        low, high = np.percentile(luma[inside], [5, 95])
        mean, contrast = luma[inside].mean(), high / max(low, 1.0)
        rep.prefer(contrast <= MAX_CONTRAST, f"{box.name}: floor light {contrast:.1f}:1 between bright and dark")
        rep.prefer(ROOM_MEAN[0] <= mean <= ROOM_MEAN[1], f"{box.name} has a floor mean of {mean:.0f}, not 70-175")
    return {round(float(f[2][0, 2])) for f in floor if f[1][2] > 0.999}


def eye_at(e: Ent, above_floor: float) -> Vec:
    x, y, z = e.origin
    return (x, y, z - above_floor + EYE)


def check_spawn_views(bsp: Bsp, src: Source, rep: MapReport) -> None:
    for e in (e for name in SPAWNS for e in src.ents[name]):
        free = bsp.view_lengths(eye_at(e, 40), np.array([float(e.keys.get("angle", 0))]))[0]
        rep.expect(free >= MIN_SPAWN_VIEW, f"{e.name} at {fmt(e.origin)} looks at a wall {free:g} away, not a way out")


# --- the game: rules, bots, pictures --------------------------------------------------------------------------------

def check_rules(src: Source, a: Any, rep: MapReport) -> str:
    p = run([binary(a.build, "spellstrike_ds"), "-basedir", a.build / "base", "-game", a.out / "game", "-nonet", "+map",
             src.name, "+map_rules", "+map_pace", "+quit"], a.out / "rules", 300)
    for rule, status in re.findall(r"map_rules: (\S+ = .*) (PASS|FAIL)$", p.log, re.M):
        (rep.say if status == "PASS" else rep.fail)(f"rules: {rule}")
    rep.expect(re.search(r"map_rules: (PASS|FAIL)", p.log), f"no map_rules verdict (log {a.out / 'rules'})")
    return p.log


def check_bots(src: Source, a: Any, rep: MapReport) -> None:
    result = a.out / "bots.json"
    result.unlink(missing_ok=True)
    p = subprocess.run([sys.executable, ROOT / "tools/ci/bot_matches.py", "--build", a.build, "--game", a.out / "game",
                        "--map", src.name, "--matches", str(a.bots), "-j", str(a.threads), "--out", a.out / "bots",
                        "--json", result], capture_output=True, text=True)
    if not result.is_file():
        rep.fail(f"bot_matches.py: {(p.stdout + p.stderr)[-500:]}")
        return
    doc = json.loads(result.read_text(encoding="utf-8"))
    for finding in doc["findings"]:
        rep.fail(f"bots: {finding}")
    b = doc["balance"]["maps"][src.name]
    rep.say(f"bots: the Covenant won {b['covenant_percent']}% of {b['rounds']} rounds; {b['sites']}")
    if b["rounds"] < MIN_BOT_ROUNDS:
        rep.say(f"bots: under {MIN_BOT_ROUNDS} rounds the shares say little; raise --bots")
        return
    low, high = COVENANT_PERCENT
    rep.prefer(low <= b["covenant_percent"] <= high, "bots: one side wins too often")
    for name, site in b["sites"].items():
        rep.prefer(site["covenant_percent"] <= SITE_PERCENT, f"bots: Nexus {name} falls too often")


def parse_pace(log: str) -> tuple[list[list[float]], list[dict[str, Any]]]:
    """The sampled places and the engagement areas of +map_pace, for mapgen.preview.render_pace."""
    def numbers(kind: str) -> list[list[float]]:
        lines = re.findall(rf"map_pace: {kind} (.*)", log)
        return [[float(v) for v in re.findall(r"-?\d+(?:\.\d+)?", line)] for line in lines]

    areas = [{"at": v[:3], "contact": v[3], "covenant": v[4:7], "warden": v[7:10]} for v in numbers("area")]
    return numbers("place"), areas


def viewpoints(src: Source, bsp: Bsp) -> list[tuple[str, Vec, float]]:
    """(name, eye, yaw): both spawns, each site toward the attackers and back, and every sniper and choke hint, each
    turned to the most open direction near the one it wants to show."""
    groups = [src.ents[name] or src.ents["info_player_start"] for name in SPAWNS]
    covenant, wardens = (tuple(np.mean([eye_at(e, 40) for e in g], axis=0)) if g else (0.0, 0.0, EYE) for g in groups)
    middle = np.add(covenant, wardens) / 2
    wanted = [("spawn_covenant", covenant, middle), ("spawn_wardens", wardens, middle)]
    for name, (mins, maxs) in sorted(src.sites().items()):
        eye = ((mins[0] + maxs[0]) / 2, (mins[1] + maxs[1]) / 2, mins[2] + EYE)
        wanted += [(f"site_{name}", eye, covenant), (f"site_{name}_back", eye, 2 * np.array(eye) - covenant)]
    for i, e in enumerate(src.ents["info_nav_hint"]):
        if e.keys.get("hint") in ("1", "2"):
            wanted.append((f"{'sniper' if e.keys['hint'] == '1' else 'choke'}_{i:02}", eye_at(e, 8), middle))
    views = []
    for name, eye, target in wanted:
        want = math.degrees(math.atan2(target[1] - eye[1], target[0] - eye[0]))
        yaws = want + np.linspace(-90, 90, 13)
        score = bsp.view_lengths(eye, yaws) * (1 + np.cos(np.radians(yaws - want)) / 2)
        views.append((name.lower(), eye, float(yaws[score.argmax()])))
    return views


def parse_view(text: str) -> tuple[str, Vec, float]:
    name, numbers = text.split(":")
    x, y, z, yaw = map(float, numbers.split(","))
    return name, (x, y, z), yaw


def take_pictures(src: Source, a: Any, views: list[tuple[str, Vec, float]], rules_log: str, rep: MapReport) -> None:
    from mapgen.preview import render_annotated, render_pace
    from PIL import Image, ImageDraw

    if src.mapfile:
        render_annotated(src.mapfile, a.out / "plan.png", src.air, views)
        render_pace(src.mapfile, a.out / "pace.png", src.air, *parse_pace(rules_log))
    if a.no_shots:
        return
    shots = [w for name, eye, yaw in views for w in ("+setviewpos", *(f"{v:.0f}" for v in (*eye, 6, yaw)), "+wait", "2",
                                                      "+screenshot", name, "+wait", "2")]
    p = run([*XVFB, binary(a.build, "spellstrike"), "-basedir", a.build / "base", "-game", a.out / "game", "-userdir",
             a.out / "client" / "user", "-nosound", "-windowed", "-nomessagebox", "-width", 960, "-height", 540,
             "+sv_cheats", 1, "+map", src.name, "+r_fixed_time", 0.05, "+cl_drawhud", 0, "+wait", 5, *shots, "+quit"],
            a.out / "client")
    for problem in p.problems():
        rep.prefer(False, f"client: {problem}")
    width, height, label = 480, 270, 18
    sheet = Image.new("RGB", (3 * width, -(-len(views) // 3) * (height + label)), (18, 18, 22))
    for i, (name, _, _) in enumerate(views):
        shot, x, y = a.out / "client/user/screenshots" / f"{name}.png", i % 3 * width, i // 3 * (height + label)
        if shot.is_file():
            sheet.paste(Image.open(shot).convert("RGB").resize((width, height)), (x, y))
        ImageDraw.Draw(sheet).text((x + 4, y + height + 2), name, fill=(220, 220, 210))
    sheet.save(a.out / "contact.png")


def main() -> int:
    ap = arguments(__doc__)
    ap.add_argument("map", help="layout name, layout .py file or .map file")
    ap.add_argument("--threads", type=int, default=3)
    ap.add_argument("--fast", action="store_true", help="fast compile (vis -fast, no -extra4 or -bounce)")
    ap.add_argument("--full", action="store_true", help="compile everything, also what did not change")
    ap.add_argument("--bots", type=int, default=0, metavar="N", help="play N bot matches on the compiled map")
    ap.add_argument("--no-shots", action="store_true", help="no eye-level screenshots")
    ap.add_argument("--view", action="append", default=[], type=parse_view, metavar="NAME:X,Y,Z,YAW",
                    help="one more eye-level screenshot (Z is the eye: floor + 64)")
    a, _ = parse(ap)
    src = load_source(a.map)
    a.out /= src.name
    rep = MapReport("map_report", a.json)
    check_source(src, rep)
    path = compile_map(src, a, rep)
    if path:
        overlay_textures(src, a, rep)
        bsp = Bsp(path)
        check_heights(src, check_light(bsp, src, rep), rep)
        check_spawn_views(bsp, src, rep)
        rules_log = check_rules(src, a, rep)
        if a.bots:
            check_bots(src, a, rep)
        take_pictures(src, a, viewpoints(src, bsp) + a.view, rules_log, rep)
    return rep.finish(f"{src.name}: {len(rep.findings)} errors, pictures and logs in {a.out}")


if __name__ == "__main__":
    main_status(main)
