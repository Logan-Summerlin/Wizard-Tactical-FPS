"""spike_d: the spell range of the ``spike_d_range`` command. The shooter stands at (-1536, 0); 15 training dummies stand
at 250/500/1000/2000/3000 units (no ward, ward, ward and hood), each on its own bearing so that none hides another.
tests/unit/spells/spell_test_util.h build_range_map() uses the same numbers."""

from __future__ import annotations

import math

from ..brushes import hollow_room
from ..mapfile import MapFile, point_entity

NAME = "spike_d"
TITLE = "spike_d - Spike D spell range"
SHOOTER_X = -1536
SPAWN_Z = 40


def _round(v: float) -> float:
    """Six digits: the coordinates the compiled map and the damage table were made with."""
    return float(f"{v:.6g}")


def build() -> MapFile:
    m = MapFile(TITLE)
    m.worldspawn.set("_minlight", 64)  # the 22% light floor, see gb_box
    m.worldspawn.set("_bouncescale", 0.5)
    m.world(hollow_room((-1700, -2200, 0), (1600, 2200, 640), 32, floor="gb_floor", walls="gb_wall",
                        ceiling="gb_ceil"))
    for y in (0, -160):
        m.add(point_entity("info_player_start", (SHOOTER_X, y, SPAWN_Z), angle=0))
    for i in range(15):
        bearing = -42 + 6 * i
        distance = (250, 500, 1000, 2000, 3000)[i // 3]
        a = math.radians(bearing)
        m.add(point_entity("info_target_dummy",
                           (_round(SHOOTER_X + distance * math.cos(a)), _round(distance * math.sin(a)), SPAWN_Z),
                           angle=180 + bearing, health=100, ward=i % 3, respawn=1))
    for x in range(-1536, 1537, 768):
        for y in range(-1920, 1921, 768):
            m.add(point_entity("light", (x, y, 600), light=350, wait=0.25, _color="255 246 232"))
    return m
