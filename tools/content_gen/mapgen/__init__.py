"""A small library for writing Valve 220 .map files: build brushes and entities, add them to a `MapFile`, `write` it.
The maps in mapgen/layouts describe the air (negspace.py) and furnish it with prefabs."""

from .brushes import (Opening, box, direction, extrude, hollow_room, prism, ramp, ramp_run, ridge,
                      slope_strip, stairs, wedge)
from .geometry import Brush, Face, TexSpec, Vec3, brush_from_polygons, resolve_texture, world_axes
from .mapfile import Entity, MapFile, brush_entity, fmt_num, parse_map, point_entity
from .negspace import AirBox, NegativeSpace

# Spawn points are placed this far above the floor: half the 72-unit standing hull (36) plus 4 units of clearance so
# the player drops onto the floor instead of starting embedded in it.
SPAWN_Z = 40
