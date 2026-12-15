r"""gb_box: the Spike B movement box (PROJECT_PLAN §19.1 Phase 0, §7).

A sealed 2048 x 2048 x 512 room with one example of every basic movement
case: crates of 32/48/64/128, a 30 and a 45 degree ramp onto a 128 platform,
a 60 degree double-sided surf ramp, a staircase of 16-unit steps up to a
256-high walkway, a 40-unit ledge (normal jump) and a 56-unit ledge
(crouch-jump only).

Plan view (+X right, +Y up), interior -1024..1024 on both axes::

    +-----------------------------------------------+
    | stairs ->| walkway z=256 ........................|
    |          |      /\ surf ridge 60 deg (z 0..192)  |
    |  spawn                                          |
    |  spawn                 30/45 deg ramps -> [plat |
    |  crates 32 48 64 128                      z=128]|
    |    [ledge 40]  [ledge 56]                       |
    +-----------------------------------------------+
"""

from __future__ import annotations

import math

from ..brushes import box, hollow_room, ramp, ridge, stairs
from ..mapfile import MapFile, brush_entity, point_entity

NAME = "gb_box"
TITLE = "gb_box - Spike B movement box"

HALF = 1024          # interior half-extent in X and Y
HEIGHT = 512         # interior height
WALL = 32            # shell thickness
SPAWN_Z = 40         # see mapgen.SPAWN_Z

PLATFORM = {"top": "gb_floor", "all": "gb_trim"}
MARKER = {"top": "gb_orange", "all": "gb_trim"}


def build() -> MapFile:
    m = MapFile(TITLE)
    # 12% light floor: ericw stores minlight * 0.5, and 128 == 1.0 in the
    # lightmap, so 32 -> byte 16 -> 12.5% (PROJECT_PLAN §14.3).
    m.worldspawn.set("_minlight", 32)
    # The bridge WAD has no pixels, so ericw bounces light as if every surface
    # were white; halve the bounce to keep the gray-box readable, not washed out.
    m.worldspawn.set("_bouncescale", 0.5)

    m.world(hollow_room((-HALF, -HALF, 0), (HALF, HALF, HEIGHT), WALL,
                        floor="gb_floor", walls="gb_wall", ceiling="gb_ceil"))

    # --- Crates (crate1 is 64x64): 32, 48, 64 and 128 cubes in a row, with a ---
    # 64 cube stacked on the 128 one. Crates are centred on y = -640.
    for x0, size in ((-768, 32), (-640, 48), (-496, 64), (-336, 128)):
        m.world(box((x0, -640 - size / 2, 0), (x0 + size, -640 + size / 2, size), "crate1"))
    m.world(box((-304, -672, 128), (-240, -608, 192), "crate1"))

    # --- Ledges against the south wall: 40 (jump) and 56 (crouch-jump only) --
    m.world(box((-512, -HALF, 0), (-256, -HALF + 128, 40), MARKER))
    m.world(box((-128, -HALF, 0), (128, -HALF + 128, 56), MARKER))

    # --- Platform (z=128) against the east wall with a 30 and a 45 deg ramp --
    plat_x0 = 768
    m.world(box((plat_x0, -768, 0), (HALF, -192, 128), PLATFORM))
    for angle, y in ((30.0, -640.0), (45.0, -320.0)):
        run = 128.0 / math.tan(math.radians(angle))
        brush, _ = ramp((plat_x0 - run, y, 0), "+x", 192, 128, angle, {"slope": "gb_blue", "all": "gb_trim"})
        m.world(brush)

    # --- Staircase of 16-unit steps up to a 256-high walkway (north wall) ----
    m.world(stairs((-640, 928, 0), "+x", 192, 16, 24, 16, PLATFORM))
    m.world(box((-256, 832, 0), (HALF, HALF, 256), PLATFORM))

    # --- 60 degree double-sided surf ridge, peak z=192, parallel to walkway --
    m.world(ridge((-128, 640, 0), "+x", 1024, 192, 60.0, {"slope": "gb_orange", "all": "gb_trim"}))

    # --- Spawns ---------------------------------------------------------------
    m.add(point_entity("info_player_start", (-896, -128, SPAWN_Z), angle=0))
    m.add(point_entity("info_player_start", (-896, 128, SPAWN_Z), angle=0))

    # --- Lights: a 3x3 grid under the ceiling, one flickering (style 1) ------
    for ix, lx in enumerate((-640, 0, 640)):
        for iy, ly in enumerate((-640, 0, 640)):
            keys = {"light": 220, "wait": 0.25, "_color": (255, 248, 236)}
            if (ix, iy) == (1, 1):
                keys.update({"style": 1, "_color": (255, 190, 120)})
            m.add(point_entity("light", (lx, ly, HEIGHT - 64), **keys))

    # One func_detail block so the bridge's detail handling is exercised.
    m.add(brush_entity("func_detail", box((640, 256, 0), (704, 320, 96), "stone_block1")))
    return m
