#!/usr/bin/env python3
"""Self-test for mapgen: geometry invariants, formatting, layouts.

Run: python3 tools/content_gen/mapgen/selftest.py   (exit status 0 = pass)

Checks plane winding, exact slope angles after the 6-decimal text round
trip, Valve 220 texture axes, hollow-room openings, negative-space solidity,
.map parse round trip, layout determinism, the prefab library (every prefab
builds valid brushes and FGD-valid entities, deterministically; cover
heights, arch symmetry, banner texture alignment; nothing with collision
sticks out of a wall below head height), walls in bands, the room dressing
and the names-only WAD layout.
"""

from __future__ import annotations

import math
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

from mapgen import (MapFile, NegativeSpace, Opening, box, hollow_room, parse_map, prism, ramp,  # noqa: E402
                    ridge, stairs, world_axes)
from mapgen.geometry import v_cross, v_dot, v_norm, v_sub  # noqa: E402
from mapgen.layouts import ALL  # noqa: E402
from mapgen.mapfile import face_texture  # noqa: E402
from mapgen.negspace import AirBox, Walls  # noqa: E402

_failures: list[str] = []


def expect(cond: bool, what: str) -> None:
    if not cond:
        _failures.append(what)


def plane_from_line(line: str) -> tuple[tuple[float, float, float], float]:
    """Normal and distance of a written face line (as qbsp reads it)."""
    parts = line.replace("(", " ").replace(")", " ").split()
    p = [tuple(float(v) for v in parts[i:i + 3]) for i in (0, 3, 6)]
    n = v_norm(v_cross(v_sub(p[0], p[1]), v_sub(p[2], p[1])))
    return n, v_dot(n, p[1])


def brush_lines(m: MapFile) -> list[list[str]]:
    return [b for e in parse_map(m.to_text()) for b in e.brushes]


def inside(lines: list[str], point: tuple[float, float, float], eps: float = 1e-3) -> bool:
    for line in lines:
        n, d = plane_from_line(line)
        if v_dot(n, point) - d > -eps:
            return False
    return True


def test_box_winding() -> None:
    m = MapFile()
    m.world(box((-16, -32, 0), (16, 32, 64), "gb_floor"))
    (lines,) = brush_lines(m)
    normals = sorted(tuple(round(c) for c in plane_from_line(l)[0]) for l in lines)
    expect(normals == sorted([(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)]),
           f"box face normals wrong: {normals}")
    expect(inside(lines, (0, 0, 32)), "box centre not inside its planes")
    expect(not inside(lines, (0, 0, 65)), "point above the box reported inside")


def test_exact_slopes() -> None:
    for angle in (20.0, 30.0, 44.0, 45.0, 46.0, 50.0, 60.0):
        m = MapFile()
        brush, run = ramp((0, 0, 0), "+x", 64, 128, angle, {"slope": "gb_blue", "all": "gb_trim"})
        m.world(brush)
        (lines,) = brush_lines(m)
        slope = [l for l in lines if face_texture(l) == "gb_blue"]
        expect(len(slope) == 1, f"ramp {angle}: expected one slope face")
        n, _ = plane_from_line(slope[0])
        got = math.degrees(math.acos(max(-1.0, min(1.0, n[2]))))
        expect(abs(got - angle) < 1e-4, f"ramp {angle}: written slope is {got:.6f} degrees")
        expect(abs(run - 128 / math.tan(math.radians(angle))) < 1e-9, f"ramp {angle}: run")
    r = ridge((0, 0, 0), "+y", 256, 192, 60.0, "gb_orange")
    expect(len(r.faces) == 5, "ridge must have 5 faces")


def test_axes() -> None:
    expect(world_axes((0, 0, 1)) == ((1, 0, 0), (0, -1, 0)), "floor axes")
    expect(world_axes((0, 0, -1)) == ((1, 0, 0), (0, -1, 0)), "ceiling axes")
    expect(world_axes((1, 0, 0)) == ((0, 1, 0), (0, 0, -1)), "x wall axes")
    expect(world_axes((0, -1, 0)) == ((1, 0, 0), (0, 0, -1)), "y wall axes")
    s = math.sqrt(0.5)
    expect(world_axes((s, 0, s)) == ((1, 0, 0), (0, -1, 0)), "45 degree ramp should use floor axes")
    expect(world_axes((math.sin(math.radians(60)), 0, 0.5))[1] == (0, 0, -1), "60 degree slope uses wall axes")


def test_room_openings() -> None:
    m = MapFile()
    m.world(hollow_room((0, 0, 0), (256, 256, 128), 16, "gb_floor", "gb_wall", "gb_ceil",
                        [Opening("+x", 128, 64, 96), Opening("-y", 64, 64, 48, bottom=32)]))
    brushes = brush_lines(m)
    solid = lambda p: any(inside(b, p) for b in brushes)  # noqa: E731
    expect(not solid((264, 128, 48)), "doorway in +x wall is blocked")
    expect(solid((264, 128, 112)), "lintel above the +x doorway missing")
    expect(solid((264, 40, 48)), "+x wall beside the doorway missing")
    expect(not solid((64, -8, 56)), "window in -y wall is blocked")
    expect(solid((64, -8, 16)), "sill under the -y window missing")
    expect(not solid((128, 128, 64)), "room interior is not empty")
    expect(solid((-8, -8, 64)), "corner of the shell missing")


def test_negative_space() -> None:
    ns = NegativeSpace((-256, -256, -64), (768, 256, 320))
    ns.add("room", (-192, -192, 0), (192, 192, 256))
    ns.add("door", (192, -32, 0), (256, 32, 112), wall="gb_trim", ceil="gb_trim")
    ns.add("yard", (256, -192, 0), (704, 192, 256), sky=True)
    ns.check_connections([("room", "door"), ("door", "yard")])
    m = MapFile()
    m.world(ns.build())
    brushes = brush_lines(m)
    solid = lambda p: any(inside(b, p) for b in brushes)  # noqa: E731
    # Odd offsets keep the samples off every box boundary (all multiples of 16).
    samples = [(x, y, z) for x in range(-245, 768, 40) for y in range(-245, 256, 40) for z in range(-53, 320, 40)]
    for p in samples:
        in_air = any(all(a.mins[i] < p[i] < a.maxs[i] for i in range(3)) for a in ns.air)
        expect(solid(p) != in_air, f"negative space wrong at {p}: air={in_air}")
    sky_brushes = [b for b in brushes if any(face_texture(l) == "sky_dusk" for l in b)]
    expect(bool(sky_brushes), "yard has no sky brush")
    for b in sky_brushes:
        expect(all(face_texture(l) == "sky_dusk" for l in b), "sky brush mixes textures")
    try:
        ns.check_connections([("room", "door")])
        expect(False, "check_connections did not flag an unexpected opening")
    except ValueError:
        pass


def test_shapes_validate() -> None:
    stairs((0, 0, 0), "-y", 128, 16, 24, 10, "gb_floor", landing=32)
    prism((0, 0), 32, 8, 0, 128, "stone_block1")
    prism((5, 7), 13, 6, 0, 64, "stone_block1")
    try:
        box((0, 0, 0), (0, 10, 10), "gb_floor")
        expect(False, "degenerate box accepted")
    except ValueError:
        pass
    try:
        box((0, 0, 0), (8, 8, 8), "a_very_long_texture_name")
        expect(False, "texture name over 15 characters accepted")
    except ValueError:
        pass


def test_layouts() -> None:
    for layout in ALL:
        a = layout.build().to_text()
        b = layout.build().to_text()
        expect(a == b, f"{layout.NAME}: output is not deterministic")
        ents = parse_map(a)
        expect(ents[0].get("mapversion") == "220", f"{layout.NAME}: missing mapversion 220")
        expect(a.startswith("// Game: Spellstrike\n// Format: Valve\n"), f"{layout.NAME}: header")
        n = sum(len(e.brushes) for e in ents)
        # Mostly func_detail; `grimc validate` holds the real budget (map data, 26 MB).
        expect(0 < n < 6000, f"{layout.NAME}: {n} brushes (budget 6000)")


def _wall_decor(facing: str) -> list:
    """The wall decoration, hung on a wall through the origin."""
    from mapgen import prefabs as P

    return [P.hanging((0, 0, 112), facing, "ak_tapestry", 160), P.ivy((0, 0, 256), facing, 128),
            P.shield((0, 0, 112), facing), P.cobweb((0, 0, 256), facing), P.wall_shaft((0, 0, 0), facing, 256)]


def _all_prefabs():
    """One of every prefab (both axes / several facings where they have them)."""
    from mapgen import lighting as L
    from mapgen import prefabs as P

    out = []
    for facing in ("+x", "-x", "+y", "-y"):
        out += [P.wall_torch((0, 0, 160), facing), P.arcane_lantern((0, 0, 192), facing), P.table((0, 0, 0), facing),
                P.bench((0, 0, 0), facing, back=True), P.bookshelf((0, 0, 0), facing), P.anvil((0, 0, 0), facing),
                P.forge((0, 0, 0), facing), P.market_stall((0, 0, 0), facing), P.buttress((0, 0, 0), facing),
                P.window((0, 0, 0), facing, 128, 96, 64, 32, pane="{grate1", shaft=(200, (255, 220, 180))),
                P.stair_flight((0, 0, 0), facing, 128, 96, walls="stone_block1", landing=32),
                P.switchback((0, 0, 0), facing, 96, 192), P.banner((0, 0, 128), facing, "covenant"),
                P.plaque((0, 0, 64), facing, "A"), P.crouch_ledge((0, 0, 0), facing),
                P.fireball_step((0, 0, 0), facing), P.skill_gap((0, 0, 0), facing),
                P.teleporter((0, 0, 0), facing, (512, 0, 0), 90, "t"),
                P.weapon_rack((0, 0, 0), facing)] + [P.statue((0, 0, 0), facing, k) for k in ("mage", "king", "knight")]
        out += _wall_decor(facing)
    for across in ("x", "y"):
        out += [P.arch((0, 0, 0), across, 128, 64, 128, 32), P.arch((0, 0, 0), across, 192, 96, 256, 32, "pointed"),
                P.door_frame((0, 0, 0), across, 128, 128, 32), P.portcullis((0, 0, 0), across, 192, 160),
                P.barricade((0, 0, 0), across, 128)]
    out += [P.arcade((0, 0, 0), "+x", 3, 192, 96, 192), P.column((0, 0), 24, 0, 256),
            P.column_square((0, 0), 32, 0, 192), P.beams((0, 0, 0), (512, 384, 256), "x"),
            P.vault_ribs((0, 0, 0), (512, 384, 256), "y"), P.spiral_stairs((0, 0), 0, 256),
            P.railing((0, 0, 0), (256, 0, 0)), P.low_wall((0, 0, 0), (0, 256, 0), P.COVER_STAND),
            P.parapet((0, 0, 0), (512, 0, 0)), P.crate_stack((0, 0, 0), "tall"), P.crate_stack((0, 0, 0), "wide"),
            P.barrels((0, 0, 0), 4), P.tree((0, 0, 0)), P.bush((0, 0, 0)), P.boulder((0, 0, 0), 48, 96, seed=5),
            P.fence((0, 0, 0), (0, 300, 0)), P.brazier((0, 0, 0)), P.hanging_lantern((0, 0, 256)),
            P.candles((0, 0, 40)), P.chandelier((0, 0, 320)), P.floor_marker((0, 0, 0), "B"),
            P.water_pool((0, 0, -64), (128, 128, -8)), P.lava_pool((0, 0, -64), (128, 128, -8)),
            P.jump_pad((0, 0, 0)), P.spawns("wardens", [(0, 0)], [(0, 256), (900, 0)]), P.buy_zone((0, 0, 0), (64, 64, 64), "covenant"),
            P.nexus((0, 0, 0), (384, 384, 128), "A"), P.hints([(P.PLANT, P.BOTH, 0, 0)]),
            P.sandbox_start((0, 0, 0), 0), P.urn((0, 0, 0), plant="ak_grass"), P.crystals((0, 0, 0)),
            P.crystals((0, 0, 256), down=True, seed=2), P.stalactites((0, 0, 256), "rock1"), P.lamp_post((0, 0, 0)),
            P.gable_roof((0, 0, 256), (256, 128, 320), "x", "ak_trim", "ak_wall"),
            P.cornice((0, 0, 256), (256, 0, 256), "+y", "ak_trim"),
            P.floor_inlay((0, 0, 0), "ak_medal", 256, disc=True), P.floor_inlay((0, 0, 0), "ak_rug", 128, "+x")]
    out += [P.chain((0, 0, 256), 96, load) for load in (None, "hook", "cauldron", "crate", "cage")]
    m = MapFile("prefabs")
    L.apply(m, L.GOLDEN_HOUR)
    L.map_params(m, L.GOLDEN_HOUR, (0, 0, 64), "sky_gold")
    L.fill_lights(m, (0, 0, 0), (512, 512, 256), L.INDOOR)
    L.site_light(m, (0, 0, 0), "A", L.INDOOR)
    return out, m


def test_prefabs() -> None:
    from mapgen import prefabs as P
    from mapgen.fgd import check_entities, load_fgd

    prefabs, m = _all_prefabs()
    for p in prefabs:
        p.place(m)
    classes = load_fgd(HERE.parents[2] / "editor" / "trenchbroom" / "spellstrike.fgd")
    problems = check_entities(classes, ((e.classname, e.keys.keys(), e.is_brush_entity) for e in m.all_entities()))
    expect(not problems, f"prefab entities do not match the FGD: {problems[:5]}")
    again = MapFile("prefabs")
    for p in _all_prefabs()[0]:
        p.place(again)
    first = MapFile("prefabs")
    for p in prefabs:
        p.place(first)
    expect(first.to_text() == again.to_text(), "prefab output is not deterministic")
    # Cover tops: 40 or 96 only (P32).
    for kind, top in (("low", 40), ("tall", 96), ("wide", 96)):
        b = P.crate_stack((0, 0, 0), kind).detail
        expect(max(x.maxs[2] for x in b) == top, f"crate_stack {kind} top")
    expect(P.barrel((0, 0, 0)).detail[0].maxs[2] == P.COVER_CROUCH, "barrel height")
    try:
        P.low_wall((0, 0, 0), (64, 0, 0), 64)
        expect(False, "low_wall accepted a 64-unit head-peek height")
    except ValueError:
        pass
    # Arches are symmetric and stay under the doorway top.
    pts = P.arch_curve(192, "pointed")
    expect(all(pts[i][1] == pts[-1 - i][1] for i in range(len(pts))), "pointed arch is not symmetric")
    expect(P.arch_rise(128, "round") == 64, "round arch rise")
    # A banner's front face maps the texture once, left edge at u = 0.
    for facing in ("+x", "-x", "+y", "-y"):
        br = P.banner((100, 200, 128), facing, "wardens").detail[0]
        f = next(fc for fc in br.faces if fc.texture == "kit_ban_war")
        us = [sum(a * b for a, b in zip(v, f.u_axis)) + f.u_offset for v in br.vertices
              if abs(sum(a * b for a, b in zip(v, f.normal)) - f.dist) < 1e-6]
        expect(min(us) == 0 and max(us) == 64, f"banner facing {facing}: u from {min(us)} to {max(us)}")
        d = P.FACINGS[facing]
        right = [v for v in br.vertices if (v[0] - 100) * -d[1] + (v[1] - 200) * d[0] > 0]   # the viewer's right
        expect(all(sum(a * b for a, b in zip(v, f.u_axis)) + f.u_offset == 64 for v in right),
               f"banner facing {facing} is mirrored")
    # Jump pads lift as far as asked (sv_gravity 800).
    expect(P.push_speed(256) == 640, "push_speed(256)")


def _picture_span(brush, texture: str) -> list[tuple[float, float]]:
    """The (min, max) texel range of a picture's u and v over its front face."""
    f = next(fc for fc in brush.faces if fc.texture == texture)
    on = [v for v in brush.vertices if abs(v_dot(v, f.normal) - f.dist) < 1e-6]
    us = [v_dot(v, f.u_axis) / f.scale_u + f.u_offset for v in on]
    vs = [v_dot(v, f.v_axis) / f.scale_v + f.v_offset for v in on]
    return [(min(us), max(us)), (min(vs), max(vs))]


def test_decor() -> None:
    from mapgen import prefabs as P

    # What hangs on a wall has no collision below head height (P49).
    for facing in ("+x", "-x", "+y", "-y"):
        for p in _wall_decor(facing):
            low = [b for b in p.world + p.detail if b.mins[2] < P.CLEAR_HEIGHT]
            expect(not low, f"wall decoration facing {facing} is solid below {P.CLEAR_HEIGHT}")
    # A scaled picture shows its texture once: the whole picture, a quarter texel from its edges at most.
    for p, texture, size in ((P.hanging((100, 200, 112), "-y", "ak_tapestry", 160), "ak_tapestry", (128, 256)),
                             (P.floor_inlay((64, -64, 0), "ak_rug", 96, "+x"), "ak_rug", (128, 256)),
                             (P.jump_pad((32, 8, 0), size=96), "kit_jumppad", (128, 128)),
                             (P.floor_marker((40, 24, 0), "A", 192), "ak_nexus_a", (128, 128))):
        brush = next(b for b in p.world + p.detail + p.ghost if texture in b.textures())
        for (lo, hi), n in zip(_picture_span(brush, texture), size):
            expect(0 <= lo <= 0.5 and n - 0.5 <= hi <= n, f"{texture} shows texels {lo} to {hi} of {n}")


def test_arcade_height() -> None:
    from mapgen import prefabs as P

    # The piers stand on the floor the arcade starts from, whatever its height.
    at0, at64 = (P.arcade((0, 0, z), "+x", 2, 192, 96, 192).detail for z in (0, 64))
    expect([(b.mins[2] + 64, b.maxs[2] + 64) for b in at0] == [(b.mins[2], b.maxs[2]) for b in at64],
           "an arcade on a raised floor is not the same arcade higher up")


def test_wall_bands() -> None:
    walls = Walls("ak_bigstone", ("ak_base", 64), ("ak_frieze", 64))
    expect([s[2] for s in walls.spans(0, 256)] == ["ak_base", "ak_bigstone", "ak_frieze"], "bands of a hall")
    expect([s[2] for s in walls.spans(0, 144)] == ["ak_base", "ak_bigstone"], "a low room drops the frieze")
    expect([s[2] for s in walls.spans(0, 96)] == ["ak_bigstone"], "a crawlspace has no bands")
    ns = NegativeSpace((-256, -256, -64), (256, 256, 320))
    ns.add("room", (-128, -128, 0), (128, 128, 200), floor="ak_tile", wall=walls, ceil="ak_coffer")
    tops = {"ak_base": 64, "ak_frieze": 200}       # where each band ends on the room's walls
    seen = set()
    for b in ns.build():
        for f in b.faces:
            if f.texture not in tops or f.dist != -128:       # only the faces on the room's walls
                continue
            seen.add(f.texture)
            z = tops[f.texture]
            expect(b.mins[2] == z - 64 and b.maxs[2] >= z, f"{f.texture} from {b.mins[2]} to {b.maxs[2]}")
            v = z * f.v_axis[2] / f.scale_v + f.v_offset
            expect(v % 64 == 0, f"{f.texture}: the band's top edge is at texel {v % 64}")
    expect(seen == set(tops), f"bands built: {sorted(seen)}")


def test_dressing() -> None:
    from mapgen import dressing as D

    ns = NegativeSpace((-640, -640, -64), (640, 640, 320))
    ns.add("hall", (-512, -256, 0), (512, 256, 256), floor="ak_tile", wall="ak_wall", ceil="ak_coffer")
    ns.add("door", (-64, 256, 0), (64, 320, 128), floor="ak_tile", wall="ak_wall", ceil="ak_coffer")
    # The door cuts the wall it is in, only up to its height.
    low = [r for r in D.wall_runs(ns, "hall", 0, 64) if r.side == "+y"]
    expect([(r.lo, r.hi) for r in low] == [(-512, -64), (64, 512)], f"wall runs beside a door: {low}")
    high = [r for r in D.wall_runs(ns, "hall", 200, 256) if r.side == "+y"]
    expect([(r.lo, r.hi) for r in high] == [(-512, 512)], f"wall run above a door: {high}")
    # Things never hang over the door, face the room, and `skip` takes one place out.
    places = list(D.spots(ns, "hall", 96, 100, 128, 200))
    expect(all(not (y == 256 and abs(x) < 64 + 48) for x, y, _, _ in places), "a hanging over a door")
    expect(all(f == "-y" for _, y, _, f in places if y == 256), "a hanging that faces the wall")
    fewer = list(D.spots(ns, "hall", 96, 100, 128, 200, skip=(0,)))
    expect(fewer == places[1:], "spots(skip)")
    # The room keeps its walking space: nothing dress() adds reaches below head height.
    from mapgen import prefabs as P
    p = D.dress(ns, "hall", D.Style(cornice="ak_trim", shaft="ak_column", ends="ak_trim", beams="ak_timber"))
    expect(p.detail and all(b.mins[2] >= P.CLEAR_HEIGHT for b in p.world + p.detail), "dress() below head height")


def test_pace_picture() -> None:
    """render_pace: two rooms and a door between them, the front in the door."""
    from PIL import Image

    from mapgen.preview import render_pace

    air = [AirBox("west", (0, 0, 0), (512, 512, 256)), AirBox("door", (512, 192, 0), (576, 320, 128)),
           AirBox("east", (576, 0, 0), (1088, 512, 256))]
    places = [(x, 256, 8, x / 240, (1088 - x) / 240) for x in range(64, 1088, 64)]
    areas = [{"at": [544, 256, 8], "contact": 1.1, "covenant": [256, 256, 8], "warden": [832, 256, 8]}]
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "pace.png"
        expect(render_pace(MapFile("t"), path, air, places, areas), "render_pace draws")
        img = Image.open(path).convert("RGB")
        r, g, b = img.getpixel((28 + 10, 28 + 10))
        expect(r > g and r > b, f"the west room is the Covenant's: {(r, g, b)}")
        r, g, b = img.getpixel((28 + (1088 - 40) // 4, 28 + 10))
        expect(b > r and b > g, f"the east room is the Wardens': {(r, g, b)}")
        expect(not render_pace(MapFile("t"), path, air, [], []), "nothing to draw without samples")


def test_wad() -> None:
    sys.path.insert(0, str(HERE.parent))
    import bridge_check  # noqa: E402

    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "t.wad"
        bridge_check.write_names_only_wad(path, {"gb_floor": (128, 128), "{grate1": (64, 64)})
        data = path.read_bytes()
        magic, count, table = struct.unpack_from("<4sii", data, 0)
        expect(magic == b"WAD2" and count == 2, "WAD header")
        names = {}
        for i in range(count):
            ofs, disk, size, typ, comp, _, _, raw = struct.unpack_from("<iiibbbb16s", data, table + i * 32)
            name, w, h = struct.unpack_from("<16sII", data, ofs)
            expect(typ == 0x44 and comp == 0 and disk == 40, "WAD lump type/size")
            names[raw.split(b"\0")[0].decode()] = (w, h)
            expect(name == raw, "lump name matches miptex name")
        expect(names == {"gb_floor": (128, 128), "{grate1": (64, 64)}, f"WAD contents {names}")


def main() -> int:
    tests = [test_box_winding, test_exact_slopes, test_axes, test_room_openings, test_negative_space,
             test_shapes_validate, test_layouts, test_prefabs, test_decor, test_arcade_height,
             test_wall_bands, test_dressing, test_pace_picture, test_wad]
    for t in tests:
        before = len(_failures)
        t()
        print(f"{'ok  ' if len(_failures) == before else 'FAIL'} {t.__name__}")
    if _failures:
        print("\n".join(f"  - {f}" for f in _failures[:50]))
        return 1
    print(f"mapgen selftest passed ({len(tests)} tests)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
