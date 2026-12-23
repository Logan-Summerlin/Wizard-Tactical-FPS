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
* :mod:`.signs`     team banners, site plaques, site floor markers, wall
                    hangings, floor inlays
* :mod:`.decor`     statues, urns, crystals, chains, ivy, cobwebs, wall shafts,
                    cornices, weapon racks, lamp posts, gable roofs
* :mod:`.gameplay`  spawns, buy zones, sites, hints, water and lava pools,
                    jump pad, teleporter, portcullis, barricade, skill routes
* :mod:`.metrics`   the heights and widths players read (cover, ledges, gaps)
"""

from .arch import (arcade, arch, arch_curve, arch_rise, beams, buttress, column, column_square, door_frame, low_wall,
                   parapet, railing, spiral_stairs, stair_flight, switchback, vault_ribs, window)
from .base import FACINGS, OPPOSITE, YAW, Frame, Prefab, merge, segment_frame, solid_between
from .decor import (CLEAR_HEIGHT, chain, cobweb, cornice, crystals, gable_roof, ivy, lamp_post,
                    shield, stalactites, statue, urn, wall_shaft, weapon_rack)
from .gameplay import (AVOID, BOTH, CHOKE, COVENANT, COVER, CROUCH_JUMP_LINK, JUMP_LINK, PLANT, RETAKE, ROUND_TIME,
                       SKILL_TRIM, SNIPER, WARDENS, barricade, buy_zone, crouch_ledge, fireball_step, hints, jump_pad,
                       lava_pool, nav_hint, nexus, portcullis, push_speed, sandbox_start, skill_gap, spawns,
                       teleporter, water_pool)
from .lights import arcane_lantern, brazier, candles, chandelier, flame, hanging_lantern, wall_torch
from .metrics import (COVER_CROUCH, COVER_HEIGHTS, COVER_STAND, GAP_RUN, GAP_SKILL, LEDGE_CROUCH_JUMP, LEDGE_FIREBALL,
                      LEDGE_JUMP, STEP_DEPTH, STEP_HEIGHT)
from .props import (anvil, barrel, barrels, bench, bookshelf, boulder, bush, crate, crate_stack, fence, forge,
                    market_stall, table, tree)
from .signs import banner, decal, floor_inlay, floor_marker, hanging, plaque

__all__ = [
    "anvil", "arcade", "arcane_lantern", "arch", "arch_curve", "arch_rise", "AVOID", "banner", "barrel", "barrels",
    "barricade", "beams", "bench", "bookshelf", "BOTH", "boulder", "brazier", "bush", "buttress", "buy_zone",
    "candles", "chain", "chandelier", "CHOKE", "CLEAR_HEIGHT", "cobweb", "column", "column_square", "cornice",
    "COVENANT", "COVER", "COVER_CROUCH", "COVER_HEIGHTS", "COVER_STAND", "crate", "crate_stack", "CROUCH_JUMP_LINK",
    "crouch_ledge", "crystals", "decal", "door_frame", "FACINGS", "fence", "flame", "fireball_step", "floor_inlay",
    "floor_marker", "forge", "Frame", "gable_roof", "GAP_RUN", "GAP_SKILL", "hanging", "hanging_lantern", "hints",
    "ivy", "JUMP_LINK", "jump_pad", "lamp_post", "lava_pool", "LEDGE_CROUCH_JUMP", "LEDGE_FIREBALL", "LEDGE_JUMP",
    "low_wall", "market_stall", "merge", "nav_hint", "nexus", "OPPOSITE", "parapet", "PLANT", "plaque", "portcullis",
    "Prefab", "push_speed", "railing", "RETAKE", "ROUND_TIME", "sandbox_start", "segment_frame", "shield",
    "skill_gap", "SKILL_TRIM", "SNIPER", "solid_between", "spawns", "spiral_stairs", "stair_flight", "stalactites",
    "statue", "STEP_DEPTH", "STEP_HEIGHT", "switchback", "table", "teleporter", "tree", "urn", "vault_ribs",
    "wall_shaft", "wall_torch", "WARDENS", "water_pool", "weapon_rack", "window", "YAW"
]
