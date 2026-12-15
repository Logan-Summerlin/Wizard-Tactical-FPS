#!/usr/bin/env python3
"""Self-test for mapgen: geometry invariants, formatting, layouts.

Run: python3 tools/content_gen/mapgen/selftest.py   (exit status 0 = pass)

Checks plane winding, exact slope angles after the 6-decimal text round
trip, Valve 220 texture axes, hollow-room openings, negative-space solidity,
.map parse round trip, layout determinism and the names-only WAD layout.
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
        expect(0 < n < 1500, f"{layout.NAME}: {n} brushes (budget 1500)")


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
             test_shapes_validate, test_layouts, test_wad]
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
