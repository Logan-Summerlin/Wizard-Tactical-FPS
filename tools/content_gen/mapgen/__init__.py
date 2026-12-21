"""mapgen: a small library for writing Valve 220 .map files for Spellstrike.

Typical use::

    from mapgen import MapFile, box, ramp, point_entity

    m = MapFile("My test map")
    m.world(box((-64, -64, -16), (64, 64, 0), {"top": "gb_floor", "all": "gb_trim"}))
    m.add(point_entity("info_player_start", (0, 0, 40), angle=0))
    m.write(Path("content/maps/test.map"))

Modules:

* :mod:`mapgen.geometry`  vectors, faces, brushes, texture axes
* :mod:`mapgen.brushes`   box, wedge, ramp, ridge, stairs, prism, hollow_room
* :mod:`mapgen.negspace`  negative-space level builder (air boxes -> sealed solid)
* :mod:`mapgen.mapfile`   Valve 220 writer and a minimal reader
* :mod:`mapgen.textures`  the texture table shared with the bridge checker
* :mod:`mapgen.lighting`  lighting recipes (golden hour, overcast, indoor)
* :mod:`mapgen.prefabs`   the map kit's prefab library (README.md, Part 1)
* :mod:`mapgen.layouts`   the committed maps (gb_box, lab_movement, ashford_gb, ashford_keep)
"""

from .brushes import (Opening, box, direction, extrude, hollow_room, prism, ramp, ramp_run, ridge,
                      slope_strip, stairs, wedge)
from .geometry import Brush, Face, TexSpec, Vec3, brush_from_polygons, resolve_texture, world_axes
from .mapfile import Entity, MapFile, brush_entity, fmt_num, parse_map, point_entity
from .negspace import AirBox, NegativeSpace

#: Spawn points are placed this far above the floor: half the 72-unit
#: standing hull (36) plus 4 units of clearance so the player drops onto the
#: floor instead of starting embedded in it.
SPAWN_Z = 40

__all__ = [
    "AirBox", "Brush", "Entity", "Face", "MapFile", "NegativeSpace", "Opening", "SPAWN_Z", "TexSpec",
    "Vec3", "box", "brush_entity", "brush_from_polygons", "direction", "extrude", "fmt_num",
    "hollow_room", "parse_map", "point_entity", "prism", "ramp", "ramp_run", "resolve_texture", "ridge",
    "slope_strip", "stairs", "wedge", "world_axes",
]
