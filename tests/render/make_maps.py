#!/usr/bin/env python3
"""Generate the purpose-built render test maps: tests/data/maps/render/rt_*.map.

Each map is tiny (compiles in a few seconds with grimc bridge) and isolates
one group of renderer features (QA principles section 8; tests/render/README.md):

    rt_hall   texture filtering and perspective correction: a 6 000-unit hall
              with a checkerboard floor (rt_checker) running toward the
              horizon; linear fog from info_map_params (r_fog 0 / 1)
    rt_depth  depth buffering and near-plane clipping: interpenetrating brush
              entities (func_wall: no CSG between models, so the depth buffer
              resolves the intersections), a func_wall sunk into the floor
    rt_light  lightmaps and shadows: a white point light behind an occluder
              pillar, red / green / blue lights overlapping on the floor, a
              style-6 light ("zzaaaaaaaa": 'z' at t 0..0.2 s, 'a' after)
    rt_sky    sky cube map: sky walls above a low parapet and a sky ceiling
    rt_trans  transparency: a *water1 pool with an orange block under the
              surface, an alpha-tested {grate1 fence (func_wall) in front of
              an orange wall
    rt_vis    visibility culling: room A, room C directly behind A's east wall,
              connected only by a U-shaped corridor, so C is outside A's PVS

The generator uses tools/content_gen/mapgen (the same library as the shipping
gray-box maps) and is deterministic: the committed .map files must match its
output (--check). Every entity class and key is validated against
editor/trenchbroom/spellstrike.fgd.

Usage:
    python3 tests/render/make_maps.py            # write tests/data/maps/render/*.map
    python3 tests/render/make_maps.py --check    # exit 1 if a committed map is stale
    python3 tests/render/make_maps.py rt_light   # one map

Needs numpy (mapgen.negspace). Camera positions used by the cases are in
tests/render/cases.json; keep them in sync when a layout changes.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "content_gen"))

from mapgen import MapFile, NegativeSpace, box, brush_entity, hollow_room, point_entity, prism, wedge  # noqa: E402
from mapgen import textures as texdb  # noqa: E402
from mapgen.fgd import check_entities, load_fgd  # noqa: E402

OUT = ROOT / "tests" / "data" / "maps" / "render"
SPAWN_Z = 40

# Test-only textures (tests/render/textures/*.png). render_check.py compiles
# them with texc into its game directory and adds them to the texture
# directory grimc reads sizes from.
texdb.WORLD_TEXTURES.setdefault("rt_checker", (128, 128))


def _base(title: str, minlight: int) -> MapFile:
    m = MapFile(title)
    m.worldspawn.set("_minlight", minlight)
    # The bridge WAD has no pixels, so ericw bounces light off white; see gb_box.
    m.worldspawn.set("_bouncescale", 0.5)
    return m


def _light(m: MapFile, pos, value: float, color=(255, 255, 255), style: int = 0, wait: float = 0.5) -> None:
    keys: dict[str, object] = {"light": value, "_color": color, "wait": wait}
    if style:
        keys["style"] = style
    m.add(point_entity("light", pos, **keys))


def rt_hall() -> MapFile:
    m = _base("rt_hall - render test: texture filtering, perspective correction, fog", 96)
    # Interior x -128..6016, y -512..512, z 0..256: the checkerboard (32-unit
    # squares) reaches about 1.5 degrees below the horizon from eye height 24.
    m.world(hollow_room((-128, -512, 0), (6016, 512, 256), 32,
                        floor="rt_checker", walls="gb_wall", ceiling="gb_ceil"))
    for x in range(256, 6016, 1024):
        _light(m, (x, 0, 224), 260, wait=0.4)
    m.add(point_entity("info_player_start", (0, 0, SPAWN_Z), angle=0))
    # Linear fog (render cases switch it with r_fog 0 / 1).
    m.add(point_entity("info_map_params", (0, 0, 128), fog_color=(120, 128, 150), fog_start=256, fog_end=3072))
    return m


def rt_depth() -> MapFile:
    m = _base("rt_depth - render test: depth buffer, interpenetrating brush entities, near plane", 64)
    m.world(hollow_room((-512, -512, 0), (512, 512, 320), 32,
                        floor="gb_floor", walls="gb_wall", ceiling="gb_ceil"))
    # Brush entities are separate BSP models: qbsp does not CSG them against
    # each other or the world, so these intersections are resolved per pixel.
    m.add(brush_entity("func_wall", box((64, -96, 0), (224, 96, 160), "gb_orange")))
    m.add(brush_entity("func_wall", prism((144, 0), 104, 6, 40, 120, "gb_blue")))
    m.add(brush_entity("func_wall", box((-224, -224, -24), (-96, -96, 96), "gb_blue")))   # sunk into the floor
    m.world(box((-192, 160, 0), (-128, 288, 192), "gb_trim"))                          # world pillar ...
    m.add(brush_entity("func_wall", wedge((-288, 128, 0), (-32, 320, 160), "+x", "gb_orange")))  # ... crossed
    _light(m, (0, 0, 288), 320, wait=0.4)
    _light(m, (-320, 320, 224), 220, wait=0.5)
    _light(m, (320, -320, 224), 220, wait=0.5)
    m.add(point_entity("info_player_start", (-400, 0, SPAWN_Z), angle=0))
    return m


def rt_light() -> MapFile:
    m = _base("rt_light - render test: lightmaps, shadows, coloured light, light styles", 8)
    m.world(hollow_room((-512, -384, 0), (512, 384, 256), 32,
                        floor="gb_floor", walls="gb_wall", ceiling="gb_ceil"))
    # West: a white point light and an occluder pillar: shadow on the floor
    # and the wall toward +x.
    m.world(box((-288, -32, 0), (-224, 32, 192), "gb_trim"))
    _light(m, (-416, 0, 96), 320, wait=0.5)
    # East: low red, green and blue lights (reach 180 units) whose pools
    # overlap at the edges (additive mixing: yellow, magenta, cyan).
    _light(m, (192, -160, 64), 360, (255, 32, 32), wait=2.0)
    _light(m, (352, -160, 64), 360, (32, 255, 32), wait=2.0)
    _light(m, (272, -16, 64), 360, (32, 32, 255), wait=2.0)
    # North: style 6 (defs/lightstyles.gdf "zzaaaaaaaa" at 10 Hz).
    _light(m, (0, 320, 96), 260, style=6, wait=0.6)
    m.add(point_entity("info_player_start", (0, -300, SPAWN_Z), angle=90))
    return m


def rt_sky() -> MapFile:
    m = _base("rt_sky - render test: sky cube map", 32)
    # Floor, a 64-unit parapet, sky walls above it and a sky ceiling. qbsp
    # makes a whole brush sky if any face is sky, so sky and wall parts are
    # separate brushes.
    lo, hi, t, top = -256, 256, 32, 384
    m.world(box((lo - t, lo - t, -t), (hi + t, hi + t, 0), "gb_floor"))
    m.world(box((lo - t, lo - t, top), (hi + t, hi + t, top + t), "sky_dusk"))
    walls = [((lo - t, lo - t), (lo, hi + t)), ((hi, lo - t), (hi + t, hi + t)),
             ((lo, lo - t), (hi, lo)), ((lo, hi), (hi, hi + t))]
    for (x0, y0), (x1, y1) in walls:
        m.world(box((x0, y0, 0), (x1, y1, 64), "gb_wall"))
        m.world(box((x0, y0, 64), (x1, y1, top), "sky_dusk"))
    m.add(point_entity("light_environment", (0, 0, 320), angle=225, pitch=-65, _light=180,
                       _color=(165, 175, 255), _ambient=110, _ambient_color=(120, 130, 200)))
    m.add(point_entity("info_map_params", (0, 0, 128), skyname="sky_dusk"))
    m.add(point_entity("info_player_start", (0, 0, SPAWN_Z), angle=0))
    return m


def rt_trans() -> MapFile:
    m = _base("rt_trans - render test: translucent water, alpha-tested grate", 48)
    m.world(hollow_room((-384, -320, -160), (384, 320, 224), 32,
                        floor="gb_floor", walls="gb_wall", ceiling="gb_ceil"))
    # Rim around the pool (x -224..224, y -160..160), top at z 0.
    rim = {"top": "gb_floor", "all": "gb_trim"}
    m.world(box((-384, -320, -160), (384, -160, 0), rim))
    m.world(box((-384, 160, -160), (384, 320, 0), rim))
    m.world(box((-384, -160, -160), (-224, 160, 0), rim))
    m.world(box((224, -160, -160), (384, 160, 0), rim))
    # Water volume (surface 16 below the rim) with an orange block under it.
    m.world(box((-224, -160, -160), (224, 160, -16), "*water1"))
    m.world(box((-48, -48, -160), (48, 48, -96), "gb_orange"))
    # Alpha-tested grate (func_wall) on the north rim, an orange wall behind it.
    m.add(brush_entity("func_wall", box((-160, 200, 0), (160, 208, 160), "{grate1")))
    m.world(box((-128, 288, 0), (128, 320, 128), "gb_orange"))
    _light(m, (0, 0, 192), 300, wait=0.4)
    _light(m, (0, 256, 176), 220, wait=0.5)
    m.add(point_entity("info_player_start", (-300, 0, SPAWN_Z), angle=0))
    return m


def rt_vis() -> MapFile:
    m = _base("rt_vis - render test: PVS culling of closed rooms", 48)
    ns = NegativeSpace((-64, -64, -64), (1600, 1216, 320), filler="gb_wall")
    ns.add("room_a", (0, 0, 0), (512, 512, 256), floor="gb_floor", wall="gb_wall", ceil="gb_ceil")
    ns.add("north", (192, 512, 0), (320, 1024, 128), floor="gb_floor", wall="gb_trim", ceil="gb_ceil")
    ns.add("hall", (192, 1024, 0), (1344, 1152, 128), floor="gb_floor", wall="gb_trim", ceil="gb_ceil")
    ns.add("south", (1216, 512, 0), (1344, 1024, 128), floor="gb_floor", wall="gb_trim", ceil="gb_ceil")
    ns.add("room_c", (1024, 0, 0), (1536, 512, 256), floor="gb_blue", wall="gb_orange", ceil="gb_ceil")
    ns.check_connections([("room_a", "north"), ("north", "hall"), ("hall", "south"), ("south", "room_c")])
    m.world(ns.build())
    _light(m, (256, 256, 224), 300, wait=0.4)
    _light(m, (1280, 256, 224), 300, wait=0.4)
    _light(m, (256, 768, 112), 200, wait=0.5)
    _light(m, (768, 1088, 112), 200, wait=0.5)
    _light(m, (1280, 768, 112), 200, wait=0.5)
    m.add(point_entity("info_player_start", (64, 256, SPAWN_Z), angle=0))
    return m


MAPS = {f.__name__: f for f in (rt_hall, rt_depth, rt_light, rt_sky, rt_trans, rt_vis)}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("maps", nargs="*", help="map names (default: all)")
    ap.add_argument("--out", default=str(OUT), help="output directory (default tests/data/maps/render)")
    ap.add_argument("--check", action="store_true", help="only verify the committed files are up to date")
    args = ap.parse_args()
    unknown = sorted(set(args.maps) - set(MAPS))
    if unknown:
        print(f"unknown map(s): {', '.join(unknown)}; known: {', '.join(MAPS)}")
        return 2
    classes = load_fgd(ROOT / "editor" / "trenchbroom" / "spellstrike.fgd")
    out = Path(args.out)
    bad = 0
    for name, build in MAPS.items():
        if args.maps and name not in args.maps:
            continue
        m = build()
        problems = check_entities(classes, ((e.classname, e.keys.keys(), e.is_brush_entity) for e in m.all_entities()))
        if problems:
            print(f"{name}: entities do not match spellstrike.fgd:\n  " + "\n  ".join(problems))
            bad += 1
            continue
        text = m.to_text()
        path = out / f"{name}.map"
        if args.check:
            current = path.read_text(encoding="ascii") if path.exists() else ""
            if current != text:
                print(f"{path}: STALE (run python3 tests/render/make_maps.py)")
                bad += 1
            else:
                print(f"{path}: up to date")
            continue
        out.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="ascii", newline="\n")
        print(f"wrote {path} ({len(m.all_entities())} entities, {m.brush_count()} brushes)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
