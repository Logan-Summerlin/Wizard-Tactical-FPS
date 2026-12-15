#!/usr/bin/env python3
"""Generates tests/data/maps/test_room.map, the grimc/bsp test fixture.

Two rooms joined by an L-shaped corridor (so the far room is around a
corner and the PVS has something to cull), a func_door in the corridor, a
func_detail crate, a player-clip brush, a wedge (non-axial planes and
bevels), a static light and a light with style 1 (torch flicker, so some
faces land on a dynamic lightmap page).

Plan view (+X right, +Y up)::

              +-------------------+
              |      room_b       |   z 0..256, light style 1
              +--------+ +--------+
                       | |  hall_n
    +---------+        | |
    | room_a  +--------+ |           hall_e holds the door (x 0..16)
    |  spawn  |  hall_e  |
    +---------+----------+

Regenerate (deterministic) and recompile the committed fixtures with::

    python3 tests/data/maps/make_test_room.py
    grimc bridge tests/data/maps/test_room.map -o build/test_room.gbsp \\
        --textures content/textures --ericw tools/bin/ericw-tools \\
        --work build/fixture --keep --lit
    cp build/fixture/test_room/test_room.{bsp,lit} tests/data/maps/

The constants below are mirrored by tests/unit/grimc/fixture_test.cpp.
"""

from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools" / "content_gen"))

from mapgen import MapFile, NegativeSpace, box, brush_entity, point_entity  # noqa: E402
from mapgen.brushes import wedge  # noqa: E402


def build() -> MapFile:
    m = MapFile("test_room - grimc/bsp test fixture")
    m.worldspawn.set("_minlight", 32)
    m.worldspawn.set("_bouncescale", 0.5)

    ns = NegativeSpace((-768, -320, -32), (448, 1024, 288))
    ns.add("room_a", (-704, -256, 0), (-128, 256, 256))
    ns.add("hall_e", (-128, -64, 0), (192, 64, 128))
    ns.add("hall_n", (64, 64, 0), (192, 512, 128))
    ns.add("room_b", (-192, 512, 0), (384, 960, 256), floor="stone_floor1", wall="stone_brick1")
    ns.check_connections([("room_a", "hall_e"), ("hall_e", "hall_n"), ("hall_n", "room_b")])
    m.world(ns.build())

    # A ramp against room_a's south wall: non-axial plane, gets bevels.
    m.world(wedge((-640, -256, 0), (-512, -128, 64), "+x", {"slope": "gb_blue", "all": "gb_trim"}))
    # Detail crate (merged into the world, kContentsDetail).
    m.add(brush_entity("func_detail", box((-320, 128, 0), (-256, 192, 64), "crate1")))
    # Player clip in room_b (world brush, kContentsPlayerClip).
    m.world(box((256, 832, 0), (320, 896, 128), "clip"))
    # The door: model *1.
    m.add(brush_entity("func_door", box((0, -64, 0), (16, 64, 128), "door_wood1"),
                       angle=-1, speed=100, lip=8, wait=-1))

    m.add(point_entity("info_player_start", (-416, 0, 40), angle=0))
    m.add(point_entity("light", (-416, 0, 200), light=300, wait=0.5))
    m.add(point_entity("light", (96, 736, 200), light=300, wait=0.5, style=1, _color=(255, 200, 150)))
    return m


def main() -> int:
    out = Path(__file__).resolve().parent / "test_room.map"
    build().write(out)
    print(f"wrote {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
