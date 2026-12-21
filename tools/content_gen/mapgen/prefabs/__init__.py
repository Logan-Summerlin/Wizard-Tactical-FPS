"""mapgen.prefabs: the map kit's prefab library (PREALPHA_PLAN §4.4).

Functions return a :class:`Prefab` (world brushes, ``func_detail`` brushes,
entities); ``prefab.place(m)`` adds it to a :class:`mapgen.MapFile`. Every
prefab is on the integer grid, textured with sensible defaults (pass a
theme's names), detail where it should not cut vis (P42), and light fixtures
bring their own lights. The authoring guide is tools/content_gen/mapgen/README.md.

Modules:

* :mod:`.arch`      arches, arcades, columns, buttresses, beams, vault ribs,
                    windows, door frames, stairs, railings, low walls, parapets
* :mod:`.props`     crates, barrels, tables, benches, shelves, anvil, forge,
                    market stall, trees, bushes, boulders, fences
* :mod:`.lights`    wall torch, brazier, hanging lantern, arcane lantern,
                    candles, chandelier
* :mod:`.signs`     team banners, site plaques, site floor markers
* :mod:`.gameplay`  spawns, buy zones, sites, hints, water and lava pools,
                    jump pad, teleporter, portcullis, barricade, skill routes
* :mod:`.metrics`   the heights and widths players read (cover, ledges, gaps)
"""

from .arch import (arcade, arch, arch_curve, arch_rise, beams, buttress, column, column_square, door_frame, low_wall,
                   parapet, railing, spiral_stairs, stair_flight, switchback, vault_ribs, window)
from .base import FACINGS, OPPOSITE, YAW, Frame, Prefab, merge, segment_frame, solid_between
from .gameplay import (AVOID, BOTH, CHOKE, COVENANT, COVER, CROUCH_JUMP_LINK, JUMP_LINK, PLANT, RETAKE, ROUND_TIME,
                       SKILL_TRIM, SNIPER, WARDENS, barricade, buy_zone, crouch_ledge, fireball_step, hints, jump_pad,
                       lava_pool, nav_hint, nexus, portcullis, push_speed, sandbox_start, skill_gap, spawns,
                       teleporter, water_pool)
from .lights import arcane_lantern, brazier, candles, chandelier, hanging_lantern, wall_torch
from .metrics import (COVER_CROUCH, COVER_HEIGHTS, COVER_STAND, GAP_RUN, GAP_SKILL, LEDGE_CROUCH_JUMP, LEDGE_FIREBALL,
                      LEDGE_JUMP, STEP_DEPTH, STEP_HEIGHT)
from .props import (anvil, barrel, barrels, bench, bookshelf, boulder, bush, crate, crate_stack, fence, forge,
                    market_stall, table, tree)
from .signs import banner, decal, floor_marker, plaque

__all__ = [
    "anvil", "arcade", "arcane_lantern", "arch", "arch_curve", "arch_rise", "AVOID", "banner", "barrel", "barrels",
    "barricade", "beams", "bench", "bookshelf", "BOTH", "boulder", "brazier", "bush", "buttress", "buy_zone",
    "candles", "chandelier", "CHOKE", "column", "column_square", "COVENANT", "COVER", "COVER_CROUCH", "COVER_HEIGHTS",
    "COVER_STAND", "crate", "crate_stack", "CROUCH_JUMP_LINK", "crouch_ledge", "decal", "door_frame", "FACINGS",
    "fence", "fireball_step", "floor_marker", "forge", "Frame", "GAP_RUN", "GAP_SKILL", "hanging_lantern", "hints",
    "JUMP_LINK", "jump_pad", "lava_pool", "LEDGE_CROUCH_JUMP", "LEDGE_FIREBALL", "LEDGE_JUMP", "low_wall",
    "market_stall", "merge", "nav_hint", "nexus", "OPPOSITE", "parapet", "PLANT", "plaque", "portcullis", "Prefab",
    "push_speed", "railing", "RETAKE", "ROUND_TIME", "sandbox_start", "segment_frame", "skill_gap", "SKILL_TRIM",
    "SNIPER", "solid_between", "spawns", "spiral_stairs", "stair_flight", "STEP_DEPTH", "STEP_HEIGHT", "switchback",
    "table", "teleporter", "tree", "vault_ribs", "wall_torch", "WARDENS", "water_pool", "window", "YAW",
]
