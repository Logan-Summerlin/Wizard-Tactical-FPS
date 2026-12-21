"""Light fixtures: each places its brushes (func_detail), its ``light``
entity (colour, strength from the lighting recipe, style) and, like the
shipped maps, an ``env_glow`` halo or an ``ambient_sound`` loop.

``wall`` positions are on the wall face at the fixture's height; ``facing``
points away from the wall into the room. Strengths come from a
:class:`mapgen.lighting.Recipe` (``recipe=``), default the indoor recipe.
"""

from __future__ import annotations

from typing import Sequence

from ..brushes import box, prism
from ..mapfile import point_entity
from .. import lighting as L
from .base import Frame, Prefab


def _light(pos, fixture: L.Fixture, colour, style: int = 0):
    keys: dict[str, object] = {"light": fixture.value, "_color": tuple(colour), "wait": fixture.wait}
    if style:
        keys["style"] = style
    return point_entity("light", pos, **keys)


def _glow(pos, colour, scale: float = 0.5, amt: int = 180):
    return point_entity("env_glow", pos, model="sprites/glow_soft", rendercolor=tuple(colour), scale=scale,
                        renderamt=amt)


def wall_torch(wall: Sequence[float], facing: str, recipe: L.Recipe = L.INDOOR, colour=L.TORCH,
               sound: bool = True, texture: str = "wood_beam1") -> Prefab:
    """A wooden sconce with a flickering torch light 32 in front of it and
    a crackle loop. ``wall[2]`` is the sconce top (160 above the floor reads
    well: above head height, P35)."""
    f = Frame(wall, facing)
    det = [f.box(0, 16, -8, 8, -32, 0, texture), f.box(8, 20, -6, 6, 0, 10, "metal_plate1")]
    pos = f.pt(32, 0, 16)
    ents = [_light(pos, recipe.fixture("torch"), colour, L.STYLE_TORCH),
            point_entity("env_sprite", f.pt(14, 0, 18), model="sprites/ember", scale=0.35, framerate=10,
                         rendercolor=(255, 200, 140))]
    if sound:
        ents.append(point_entity("ambient_sound", pos, noise="world/torch_loop", volume=0.5, radius=384))
    return Prefab(detail=det, entities=ents)


def brazier(floor: Sequence[float], recipe: L.Recipe = L.INDOOR, colour=L.TORCH, metal: str = "metal_plate1",
            sound: bool = True) -> Prefab:
    """An iron brazier on a stand (40 tall: crouch cover) with a fire light
    48 above it, a glow and a crackle loop."""
    x, y, z = floor
    det = [prism((x, y), 10, 8, z, z + 28, metal), prism((x, y), 20, 8, z + 28, z + 40, metal)]
    ents = [_light((x, y, z + 88), recipe.fixture("brazier"), colour, L.STYLE_TORCH),
            _glow((x, y, z + 60), colour, 0.6, 200)]
    if sound:
        ents.append(point_entity("ambient_sound", (x, y, z + 64), noise="world/torch_loop", volume=0.6, radius=448))
    return Prefab(detail=det, entities=ents)


def hanging_lantern(ceiling: Sequence[float], drop: float = 64, recipe: L.Recipe = L.INDOOR, colour=L.CANDLE,
                    frame: str = "metal_plate1", glass: str = "rune_glow1") -> Prefab:
    """A lantern on a chain ``drop`` below the ceiling point ``ceiling``,
    with a gently swaying light (style 8)."""
    x, y, z = ceiling
    zl = z - drop
    det = [box((x - 1, y - 1, zl + 16), (x + 1, y + 1, z), frame),
           box((x - 8, y - 8, zl + 14), (x + 8, y + 8, zl + 18), frame),
           box((x - 6, y - 6, zl), (x + 6, y + 6, zl + 14), glass),
           box((x - 8, y - 8, zl - 4), (x + 8, y + 8, zl), frame)]
    ents = [_light((x, y, zl - 16), recipe.fixture("lantern"), colour, L.STYLE_LANTERN),
            _glow((x, y, zl + 7), colour, 0.35, 160)]
    return Prefab(detail=det, entities=ents)


def arcane_lantern(wall: Sequence[float], facing: str, recipe: L.Recipe = L.INDOOR, colour=L.ARCANE,
                   texture: str = "rune_glow1") -> Prefab:
    """A glowing rune block on a wall with a slowly pulsing light (style 2)
    and a halo: the cool site identity of the MVP map."""
    f = Frame(wall, facing)
    det = [f.box(0, 16, -8, 8, -24, 0, texture)]
    ents = [_light(f.pt(32, 0, -8), recipe.fixture("arcane"), colour, L.STYLE_PULSE),
            _glow(f.pt(20, 0, -12), colour, 0.5, 180)]
    return Prefab(detail=det, entities=ents)


def candles(floor: Sequence[float], recipe: L.Recipe = L.INDOOR, colour=L.CANDLE, wax: str = "plaster1") -> Prefab:
    """A cluster of three candles on a surface (``floor`` is its top) with a
    flickering candle light (style 4)."""
    x, y, z = floor
    det = [box((x - 2, y - 2, z), (x + 2, y + 2, z + 12), wax), box((x + 4, y - 6, z), (x + 8, y - 2, z + 8), wax),
           box((x - 8, y + 2, z), (x - 4, y + 6, z + 6), wax)]
    ents = [_light((x, y, z + 32), recipe.fixture("candles"), colour, L.STYLE_CANDLE),
            _glow((x, y, z + 14), colour, 0.2, 140)]
    return Prefab(detail=det, entities=ents)


def chandelier(ceiling: Sequence[float], drop: float = 96, radius: float = 40, recipe: L.Recipe = L.INDOOR,
               colour=L.CANDLE, metal: str = "metal_plate1") -> Prefab:
    """An iron ring on a chain with a static warm light: fills a hall."""
    x, y, z = ceiling
    zl = z - drop
    det = [box((x - 1, y - 1, zl), (x + 1, y + 1, z), metal),
           prism((x, y), radius, 8, zl - 4, zl, metal)]
    ents = [_light((x, y, zl - 24), recipe.fixture("chandelier"), colour),
            _glow((x, y, zl + 4), colour, 0.6, 150)]
    return Prefab(detail=det, entities=ents)


__all__ = ["arcane_lantern", "brazier", "candles", "chandelier", "hanging_lantern", "wall_torch"]
