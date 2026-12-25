"""The map kit. Functions return a `Prefab` (world brushes, func_detail brushes, entities) on the integer grid;
`prefab.place(m)` adds it to a MapFile."""

from .arch import arch, arch_rise, beams, door_frame, doorway, parapet, railing, stair_flight, vault_ribs
from .base import FACINGS, OPPOSITE, Frame, Prefab, block, frustum, merge, segment_frame, slab, solid_between
from .cover import GRAY_SKIN, Skin, cover, pier
from .decor import cornice, gable_roof, ivy, pilaster, statue
from .gameplay import (AVOID, BOTH, CHOKE, COVENANT, COVER, CROUCH_JUMP_LINK, JUMP_LINK, PLANT, RETAKE, SKILL_TRIM,
                       SNIPER, WARDENS, barricade, buy_zone, crouch_ledge, hints, jump_pad, lava_pool, nexus,
                       sandbox_start, skill_gap, spawns, teleporter, water_pool)
from .lights import chandelier, hanging_lantern, hearth, wall_torch
from .metrics import COVER_CROUCH, COVER_STAND
from .signs import banner, decal, fitted_box, floor_inlay, floor_marker, hanging, plaque
