"""The map kit. Functions return a `Prefab` (world brushes, func_detail brushes, entities) on the integer grid;
`prefab.place(m)` adds it to a MapFile."""

from .arch import (arcade, arch, arch_curve, arch_rise, beams, buttress, column, column_square, door_frame, low_wall,
                   parapet, railing, stair_flight, vault_ribs, window)
from .base import (FACINGS, OPPOSITE, YAW, Frame, Prefab, block, frustum, merge, segment_frame, slab, solid_between)
from .decor import (CLEAR_HEIGHT, chain, cobweb, cornice, crystals, gable_roof, ivy, lamp_post,
                    shield, stalactites, statue, urn, wall_shaft, weapon_rack)
from .gameplay import (AVOID, BOTH, CHOKE, COVENANT, COVER, CROUCH_JUMP_LINK, JUMP_LINK, PLANT, RETAKE, ROUND_TIME,
                       SKILL_TRIM, SNIPER, WARDENS, barricade, buy_zone, crouch_ledge, hints, jump_pad, lava_pool,
                       nav_hint, nexus, push_speed, sandbox_start, skill_gap, spawns, teleporter, water_pool)
from .lights import arcane_lantern, brazier, candles, chandelier, flame, hanging_lantern, wall_torch
from .metrics import (COVER_CROUCH, COVER_HEIGHTS, COVER_STAND, GAP_SKILL, LEDGE_CROUCH_JUMP, LEDGE_FIREBALL,
                      STEP_DEPTH, STEP_HEIGHT)
from .props import (anvil, barrel, barrels, bench, bookshelf, boulder, crate, crate_stack, fence, forge,
                    market_stall, table, tree)
from .signs import banner, decal, floor_inlay, floor_marker, hanging, plaque
