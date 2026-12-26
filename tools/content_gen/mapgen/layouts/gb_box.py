"""gb_box, the movement box: a sealed room with one example of every basic movement case (cover to crouch and to stand
behind, a pier, 30 and 45 degree ramps, a 60 degree surf ridge, stairs, a 40 ledge to jump, a 56 ledge to crouch-jump)
and of the movers no shipped map has (a door, a lift)."""

import math

from .. import prefabs as P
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
    # The light floor of every map, 22%: ericw stores minlight * 0.5, and 128 == 1.0 in the lightmap, so 64 -> byte 32
    # -> 25%.
    m.worldspawn.set("_minlight", 64)
    # The bridge WAD has no pixels, so ericw bounces light as if every surface were white; halve the bounce to keep
    # the gray-box readable, not washed out.
    m.worldspawn.set("_bouncescale", 0.5)

    m.world(hollow_room((-HALF, -HALF, 0), (HALF, HALF, HEIGHT), WALL,
                        floor="gb_floor", walls="gb_wall", ceiling="gb_ceil"))
    # --- Cover: the two heights of every map, crouching and standing, and a pier that carries the ceiling ----
    P.merge([P.cover((-768, -664), (-640, -616), P.COVER_CROUCH, P.GRAY_SKIN),
             P.cover((-512, -664), (-384, -616), P.COVER_STAND, P.GRAY_SKIN),
             P.pier((-224, -640), (64, 64), 0, HEIGHT, P.GRAY_SKIN)]).place(m)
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
    # --- Movers: a door in a wall, touched to open, and a lift onto the platform (it waits lowered) ----------
    for mins, maxs in (((-HALF, 384, 0), (-864, 416, 160)), ((-736, 384, 0), (-576, 416, 160)),
                       ((-864, 384, 128), (-736, 416, 160))):
        m.world(box(mins, maxs, PLATFORM))
    m.add(brush_entity("func_door", box((-864, 392, 0), (-736, 408, 128), "metal_plate1"), angle=-1, speed=128, lip=8,
                       wait=3, sounds=2))
    m.add(brush_entity("func_plat", box((832, -192, 8), (960, -64, 128), {"top": "metal_plate1", "all": "gb_trim"}),
                       height=120, speed=150, sounds=1))
    return m
