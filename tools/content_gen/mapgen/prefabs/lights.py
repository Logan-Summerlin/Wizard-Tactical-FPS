"""Light fixtures: each places its brushes (func_detail), its ``light``
entity (colour, strength from the lighting recipe, style) and, like the
shipped maps, an ``env_glow`` halo or an ``ambient_sound`` loop.

``wall`` positions are on the wall face at the fixture's height; ``facing``
points away from the wall into the room. Strengths come from a
:class:`mapgen.lighting.Recipe` (``recipe=``), default the indoor recipe.
"""

from __future__ import annotations

import math
from typing import Sequence

from ..brushes import box, prism
from ..mapfile import Entity, point_entity
from .. import lighting as L
from .base import Frame, Prefab, solid_between


def _light(pos, fixture: L.Fixture, colour, style: int = 0):
    keys: dict[str, object] = {"light": fixture.value, "_color": tuple(colour), "wait": fixture.wait}
    if style:
        keys["style"] = style
    return point_entity("light", pos, **keys)


def _glow(pos, colour, scale: float = 0.5, amt: int = 180):
    return point_entity("env_glow", pos, model="sprites/glow_soft", rendercolor=tuple(colour), scale=scale,
                        renderamt=amt)


def flame(foot: Sequence[float], height: float = 32, colour: Sequence[int] = L.TORCH) -> Entity:
    """A burning flame ``height`` units tall standing on ``foot`` (the
    animated ``sprites/flame``, 32 x 64 at scale 1; its blue twin when the
    light's ``colour`` is a cold one). Drawn only: the fixture has the light."""
    x, y, z = foot
    model = "sprites/flame_cold" if colour[2] > colour[0] else "sprites/flame"
    return point_entity("env_sprite", (x, y, round(z + height * 0.47)), model=model,
                        scale=round(height / 64, 3), framerate=12)


def wall_torch(wall: Sequence[float], facing: str, recipe: L.Recipe = L.INDOOR, colour=L.TORCH,
               sound: bool = True, texture: str = "wood_beam1") -> Prefab:
    """A wooden sconce with a flickering torch light 32 in front of it and
    a crackle loop. ``wall[2]`` is the sconce top (160 above the floor reads
    well: above head height, P35)."""
    f = Frame(wall, facing)
    det = [f.box(0, 16, -8, 8, -32, 0, texture), f.box(8, 20, -6, 6, 0, 10, "metal_plate1")]
    pos = f.pt(32, 0, 16)
    ents = [_light(pos, recipe.fixture("torch"), colour, L.STYLE_TORCH),
            flame(f.pt(14, 0, 9), 32, colour), _glow(f.pt(16, 0, 22), colour, 0.5, 110)]
    if sound:
        ents.append(point_entity("ambient_sound", pos, noise="world/torch_loop", volume=0.5, radius=384))
    return Prefab(detail=det, entities=ents)


def brazier(floor: Sequence[float], recipe: L.Recipe = L.INDOOR, colour=L.TORCH, metal: str = "metal_plate1",
            sound: bool = True) -> Prefab:
    """An iron brazier on a stand (40 tall: crouch cover) with a fire light
    48 above it, a glow and a crackle loop."""
    x, y, z = floor
    det = [prism((x, y), 10, 8, z, z + 28, metal), prism((x, y), 20, 8, z + 28, z + 40, metal)]
    ents = [_light((x, y, z + 88), recipe.fixture("brazier"), colour, L.STYLE_TORCH), flame((x, y, z + 38), 56, colour),
            _glow((x, y, z + 60), colour, 0.6, 200)]
    if sound:
        ents.append(point_entity("ambient_sound", (x, y, z + 64), noise="world/torch_loop", volume=0.6, radius=448))
    return Prefab(detail=det, entities=ents)


def _lit(colour) -> str:
    """The fullbright texture of a flame or a pane: amber, or rune blue for a cold light."""
    return "rune_glow1" if colour[2] > colour[0] else "kit_lamp"


def hanging_lantern(ceiling: Sequence[float], drop: float = 64, recipe: L.Recipe = L.INDOOR, colour=L.CANDLE,
                    frame: str = "metal_plate1", glass: str | None = None) -> Prefab:
    """A lantern on a chain ``drop`` below the ceiling point ``ceiling``,
    with a gently swaying light (style 8)."""
    x, y, z = ceiling
    zl = z - drop
    det = [box((x - 1, y - 1, zl + 16), (x + 1, y + 1, z), frame),
           box((x - 8, y - 8, zl + 14), (x + 8, y + 8, zl + 18), frame),
           box((x - 6, y - 6, zl), (x + 6, y + 6, zl + 14), glass or _lit(colour)),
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
               colour=L.CANDLE, metal: str = "metal_plate1", wax: str = "plaster1") -> Prefab:
    """An iron ring on a chain, eight candles on it, with a static warm
    light: fills a hall. The ring hangs ``drop`` below the ceiling."""
    x, y, z = ceiling
    zl = z - drop
    ring = [(math.cos(math.radians(45 * i + 22.5)), math.sin(math.radians(45 * i + 22.5))) for i in range(8)]
    det = [box((x - 1, y - 1, zl), (x + 1, y + 1, z), metal),
           box((x - radius, y - 1.5, zl - 3), (x + radius, y + 1.5, zl), metal),
           box((x - 1.5, y - radius, zl - 3), (x + 1.5, y + radius, zl), metal)]
    for i, (c, s) in enumerate(ring):
        c1, s1 = ring[(i + 1) % 8]
        poly = [(x + r * a, y + r * b) for r, a, b in ((radius, c, s), (radius, c1, s1), (radius - 5, c1, s1),
                                                       (radius - 5, c, s))]
        det.append(solid_between([(px, py, zl - 6) for px, py in poly], [(px, py, zl) for px, py in poly], metal))
        cx, cy = round(x + (radius - 3) * c), round(y + (radius - 3) * s)
        det.append(box((cx - 2, cy - 2, zl), (cx + 2, cy + 2, zl + 9), wax))
        det.append(box((cx - 1, cy - 1, zl + 9), (cx + 1, cy + 1, zl + 14), _lit(colour)))
    ents = [_light((x, y, zl - 24), recipe.fixture("chandelier"), colour),
            _glow((x, y, zl + 8), colour, 0.6, 150)]
    return Prefab(detail=det, entities=ents)


__all__ = ["arcane_lantern", "brazier", "candles", "chandelier", "flame", "hanging_lantern", "wall_torch"]
