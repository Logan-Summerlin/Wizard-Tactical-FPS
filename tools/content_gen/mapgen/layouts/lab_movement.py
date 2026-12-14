"""lab_movement: the movement lab (PROJECT_PLAN §7.8, Phase 1 sprint 3).

One sealed hall, 5248 x 3072 x 640 (ground at z=0, sub-floor to z=-160),
with a spawn hub at the west end and six test lanes running along +X, each
480 units wide and separated by full-height walls:

====  ==================  ===================================================
lane  y range             contents
====  ==================  ===================================================
0     -1536 .. -1024      bunny-hop strip: gb_orange floor stripes every 128
                          units (double width every 1024 units)
1     -1024 .. -512       strafe-jump gaps 96..288 over a 64-deep pit; the pit
                          floor teleports back to the start
2     -512 .. 0           surf corridor: stairs to a z=384 landing, then two
                          facing 60 degree slopes (z 0..320) for 3392 units
3     0 .. 512            crouch-jump ledges 32/40/48/56/64 and staircases
                          with 8/12/16/18/20-unit steps
4     512 .. 1024         ramps of 30/44/46/50 degrees onto a z=128 platform
                          (standable limit: normal z >= 0.7, about 45.57 deg)
5     1024 .. 1536        func_ladder tower (z=320), func_ivy wall (z=256),
                          water pool 512 x 352, 128 deep
====  ==================  ===================================================

Colour code: gb_blue slopes are standable, gb_orange slopes/edges are not
(or are markers).
"""

from __future__ import annotations

from ..brushes import box, hollow_room, ramp, ramp_run, slope_strip, stairs
from ..mapfile import MapFile, brush_entity, point_entity

NAME = "lab_movement"
TITLE = "lab_movement - movement lab"

X0, X1 = -640, 4608          # interior extent along X (hub is x < 0)
Y0, Y1 = -1536, 1536
Z_SUB, Z_TOP = -160, 640     # sub-floor bottom (pit/pool depth) and ceiling
LANES = [-1536, -1024, -512, 0, 512, 1024, 1536]
WALL_HALF = 16
SPAWN_Z = 40

FLOOR = "gb_floor"
EDGE = {"top": "gb_floor", "all": "gb_orange"}
PLATFORM = {"top": "gb_floor", "all": "gb_trim"}


def ground(m: MapFile, x0: float, x1: float, y0: float, y1: float, top: float = 0.0,
           spec: object = FLOOR) -> None:
    """Solid ground from the sub-floor up to ``top``."""
    m.world(box((x0, y0, Z_SUB), (x1, y1, top), spec))


def lane_interior(i: int) -> tuple[float, float]:
    return LANES[i] + WALL_HALF, LANES[i + 1] - WALL_HALF


def build() -> MapFile:
    m = MapFile(TITLE)
    m.worldspawn.set("_minlight", 32)      # 12% floor, see gb_box
    m.worldspawn.set("_bouncescale", 0.5)  # bridge WAD has no pixels, see gb_box

    # Shell and lane walls (walls reach into the sub-floor so pits stay closed).
    m.world(hollow_room((X0, Y0, Z_SUB), (X1, Y1, Z_TOP), 32, floor="gb_floor", walls="gb_wall",
                        ceiling="gb_ceil"))
    for y in LANES[1:-1]:
        m.world(box((0, y - WALL_HALF, Z_SUB), (X1, y + WALL_HALF, Z_TOP), "gb_wall"))
    ground(m, X0, 0, Y0, Y1)  # spawn hub

    _bhop_strip(m, *LANES[0:2])
    _gap_course(m, *LANES[1:3])
    _surf_corridor(m, *LANES[2:4])
    _ledges_and_stairs(m, *LANES[3:5])
    _slopes(m, *LANES[4:6])
    _climb_and_swim(m, *LANES[5:7])

    m.add(point_entity("info_player_start", (-384, 0, SPAWN_Z), angle=0))
    _lights(m)
    return m


# ---------------------------------------------------------------------------
# Lanes
# ---------------------------------------------------------------------------

def _bhop_strip(m: MapFile, y0: float, y1: float) -> None:
    """Flat 4608-unit strip; orange stripes every 128 units are inlaid into
    the floor (separate ground brushes), double width every 1024 units."""
    x = 0.0
    for k in range(1, X1 // 128):
        c = 128.0 * k
        half = 16.0 if k % 8 == 0 else 8.0
        ground(m, x, c - half, y0, y1)
        ground(m, c - half, c + half, y0, y1, spec={"top": "gb_orange", "all": FLOOR})
        x = c + half
    ground(m, x, X1, y0, y1)


GAPS = (96, 128, 160, 192, 224, 256, 288)
PIT_DEPTH = 64


def _gap_course(m: MapFile, y0: float, y1: float) -> None:
    """Platforms separated by growing gaps over a pit that teleports back."""
    iy0, iy1 = lane_interior(1)
    x = 512.0
    ground(m, 0, x, y0, y1, spec=EDGE)
    triggers = []
    for i, gap in enumerate(GAPS):
        ground(m, x, x + gap, y0, y1, top=-PIT_DEPTH, spec={"top": "gb_blue", "all": FLOOR})
        triggers.append(box((x, iy0, -PIT_DEPTH), (x + gap, iy1, -PIT_DEPTH + 40), "trigger"))
        x += gap
        end = X1 if i == len(GAPS) - 1 else x + 256
        ground(m, x, end, y0, y1, spec=EDGE)
        x = end
    m.add(brush_entity("trigger_teleport", triggers, target="gap_start"))
    m.add(point_entity("info_teleport_destination", (256, (iy0 + iy1) / 2, SPAWN_Z), angle=0,
                       targetname="gap_start"))


SURF_HEIGHT = 320
SURF_ANGLE = 60.0


def _surf_corridor(m: MapFile, y0: float, y1: float) -> None:
    iy0, iy1 = lane_interior(2)
    cy = (iy0 + iy1) / 2
    ground(m, 0, X1, y0, y1)
    # 24 steps of 16 up to a launch landing at z=384.
    m.world(stairs((0, cy, 0), "+x", 160, 16, 24, 24, PLATFORM))
    m.world(box((576, cy - 80, 0), (704, cy + 80, 384), PLATFORM))
    run = ramp_run(SURF_HEIGHT, SURF_ANGLE)
    length = 4096 - 704
    slope = {"slope": "gb_orange", "all": "gb_trim"}
    m.world(slope_strip((704, iy1 - run, 0), "+x", length, run, SURF_HEIGHT, True, slope))
    m.world(slope_strip((704, iy0 + run, 0), "+x", length, run, SURF_HEIGHT, False, slope))


LEDGES = (32, 40, 48, 56, 64)
STEP_HEIGHTS = (8, 12, 16, 18, 20)


def _ledges_and_stairs(m: MapFile, y0: float, y1: float) -> None:
    iy0, iy1 = lane_interior(3)
    ground(m, 0, X1, y0, y1)
    for i, h in enumerate(LEDGES):
        x0 = 256 + i * 320
        m.world(box((x0, iy0, 0), (x0 + 192, iy0 + 192, h), EDGE))
    for i, h in enumerate(STEP_HEIGHTS):
        cx = 2048 + i * 320 + 64
        steps = 6
        base_y = iy1 - steps * 32 - 64
        spec = {"top": "gb_floor", "all": "gb_orange" if h > 18 else "gb_trim"}
        m.world(stairs((cx, base_y, 0), "+y", 128, h, 32, steps, spec, landing=64))


SLOPES = (30.0, 44.0, 46.0, 50.0)


def _slopes(m: MapFile, y0: float, y1: float) -> None:
    iy0, iy1 = lane_interior(4)
    ground(m, 0, X1, y0, y1)
    plat_y = iy1 - 128
    m.world(box((384, plat_y, 0), (2560, iy1, 128), PLATFORM))
    for i, angle in enumerate(SLOPES):
        cx = 640 + i * 512
        run = ramp_run(128, angle)
        standable = angle < 45.57
        spec = {"slope": "gb_blue" if standable else "gb_orange", "all": "gb_trim"}
        brush, _ = ramp((cx, plat_y - run, 0), "+y", 192, 128, angle, spec)
        m.world(brush)


POOL = (1792, 2304, 1104, 1456)   # x0, x1, y0, y1
POOL_DEPTH = 128
POOL_SURFACE = -16


def _climb_and_swim(m: MapFile, y0: float, y1: float) -> None:
    iy0, iy1 = lane_interior(5)
    px0, px1, py0, py1 = POOL
    pool_bottom = POOL_SURFACE - POOL_DEPTH
    ground(m, 0, px0, y0, y1)
    ground(m, px1, X1, y0, y1)
    rim = {"top": "gb_floor", "all": "stone_block1"}
    ground(m, px0, px1, y0, py0, spec=rim)
    ground(m, px0, px1, py1, y1, spec=rim)
    m.world(box((px0, py0, Z_SUB), (px1, py1, pool_bottom), "stone_floor1"))
    # Liquid volume: world brush with a '*' texture (all faces).
    m.world(box((px0, py0, pool_bottom), (px1, py1, POOL_SURFACE), "*water1"))

    # Ladder tower: climbable volume protrudes 16 units and reaches 16 above
    # the top so players can climb out onto it.
    m.world(box((512, iy1 - 256, 0), (768, iy1, 320), PLATFORM))
    m.add(brush_entity("func_ladder", box((576, iy1 - 272, 0), (704, iy1 - 256, 336), "ladder1")))
    # Ivy wall: same idea, thinner, ivy texture.
    m.world(box((1024, iy1 - 256, 0), (1280, iy1, 256), PLATFORM))
    m.add(brush_entity("func_ivy", box((1056, iy1 - 264, 0), (1248, iy1 - 256, 272), "grass1")))


def _lights(m: MapFile) -> None:
    neutral = (255, 248, 236)
    for y in (-1024, 0, 1024):
        m.add(point_entity("light", (-320, y, Z_TOP - 64), light=220, wait=0.25, _color=neutral))
    for i in range(6):
        cy = (LANES[i] + LANES[i + 1]) / 2
        for j in range(9):
            m.add(point_entity("light", (256 + 512 * j, cy, Z_TOP - 64), light=200, wait=0.25, _color=neutral))
    # Low fill light over the pool so the water surface reads clearly.
    m.add(point_entity("light", (2048, 1280, 64), light=160, _color=(200, 230, 255)))
