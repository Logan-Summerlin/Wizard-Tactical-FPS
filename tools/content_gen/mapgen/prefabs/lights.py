"""Light fixtures: each places its brushes, its `light` entity and an `env_glow` halo or `ambient_sound` loop. They hang
on walls and ceilings above head height, never stand on a floor. `wall` positions are on the wall face at the fixture's
height; `facing` points away from the wall."""

import math
from typing import Sequence

from ..brushes import box
from ..mapfile import Entity, point_entity
from ..negspace import AirBox
from .. import lighting as L
from .base import Frame, Prefab, frustum, solid_between


def _light(pos, fixture: L.Fixture, colour, style: int = 0):
    keys: dict[str, object] = {"light": fixture.value, "_color": tuple(colour), "wait": fixture.wait}
    if style:
        keys["style"] = style
    return point_entity("light", pos, **keys)


def _glow(pos, colour, scale: float = 0.5, amt: int = 180):
    return point_entity("env_glow", pos, model="sprites/glow_soft", rendercolor=tuple(colour), scale=scale,
                        renderamt=amt)


def flame(foot: Sequence[float], height: float = 32, colour: Sequence[int] = L.TORCH) -> Entity:
    """A burning flame ``height`` units tall standing on ``foot`` (the animated ``sprites/flame``, 32 x 64 at scale
    1; its blue twin when the light's ``colour`` is a cold one). Drawn only: the fixture has the light."""
    x, y, z = foot
    model = "sprites/flame_cold" if colour[2] > colour[0] else "sprites/flame"
    return point_entity("env_sprite", (x, y, round(z + height * 0.47)), model=model,
                        scale=round(height / 64, 3), framerate=12)


def wall_torch(wall: Sequence[float], facing: str, recipe: L.Recipe = L.INDOOR, colour=L.TORCH, great: bool = False,
               metal: str = "metal_plate1") -> Prefab:
    """A fire basket on an iron arm: the way fire is shown on every map, out of everyone's way on a wall. ``wall`` is a
    point on the wall under the coals, about 128 above the floor: the arm hangs over the heads of players. A ``great``
    one burns high and can be heard."""
    f = Frame(wall, facing)
    k = 1.6 if great else 1.0
    reach, r = 20 * k, 11 * k
    x, y, z = f.pt(reach, 0, 0)
    ghost = [f.box(0, 3, -6 * k, 6 * k, -34 * k, 10 * k, metal),
             f.prism_t([(3, -30 * k), (3, -22 * k), (reach + 3, -8 * k), (reach + 3, -14 * k)], -2, 2, metal),
             frustum(x, y, z - 12 * k, z, r * 0.5, r, metal), frustum(x, y, z, z + 3 * k, r + 2, r + 2, metal),
             frustum(x, y, z + 3 * k, z + 6 * k, r * 0.9, r * 0.5, "ef_ember")]
    tongues = [(0, 0, 60), (-9, -5, 38), (8, 6, 44)] if great else [(0, 0, 40)]
    fixture = recipe.fixture("great_torch" if great else "torch")
    ents = [flame((x + dx, y + dy, z + 2), high, colour) for dx, dy, high in tongues]
    ents += [_light(f.pt(reach + 20, 0, 24), fixture, colour, L.STYLE_TORCH),
             _glow((x, y, z + 18 * k), colour, 0.5 * k, 110)]
    if great:
        ents.append(point_entity("ambient_sound", f.pt(reach + 20, 0, 24), noise="world/torch_loop", volume=0.6,
                                 radius=448))
    return Prefab(ghost=ghost, entities=ents)


def hearth(recess: AirBox, facing: str, value: int, stone: str, frame: str, metal: str = "metal_plate1") -> Prefab:
    """A fire behind a grate in a recess of the wall: light and a landmark, and the wall stays flush. ``facing``
    points into the room, ``value`` is the light the fire throws there."""
    mins, maxs = recess.mins, recess.maxs
    k = "xy".index(facing[1])
    middle = [(mins[i] + maxs[i]) / 2 for i in (0, 1)]
    middle[k] = maxs[k] if facing[0] == "+" else mins[k]
    f = Frame((*middle, mins[2]), facing)
    half, high, deep = (maxs[1 - k] - mins[1 - k]) / 2, maxs[2] - mins[2], maxs[k] - mins[k]
    ghost = [f.box(0, 6, -half - 16, -half, -24, high + 20, frame), f.box(0, 6, half, half + 16, -24, high + 20, frame),
             f.box(0, 8, -half - 24, half + 24, high, high + 24, stone), f.box(0, 6, -half, half, -24, 0, frame)]
    across = range(int(-half) + 16, int(half), 32)
    ghost += [f.box(-3, 0, t - 2, t + 2, 0, high, metal) for t in across]
    fire = f.pt(56, 0, 40)
    ents = [flame(f.pt(-deep / 2, t + 8, 0), 56 + 18 * (i % 3)) for i, t in enumerate(across)]
    ents += [_light(f.pt(-8, 0, 60), L.Fixture(260, 1.2), L.EMBER),
             _light(fire, L.Fixture(value, 0.5), L.EMBER, L.STYLE_TORCH),
             point_entity("ambient_sound", fire, noise="world/fire_loop", volume=0.6, radius=448)]
    return Prefab(world=[f.box(-4, 0, -half, half, 0, high, "clip")], ghost=ghost, entities=ents)


def _lit(colour) -> str:
    """The fullbright texture of a flame or a pane: amber, or rune blue for a cold light."""
    return "rune_glow1" if colour[2] > colour[0] else "kit_lamp"


def hanging_lantern(ceiling: Sequence[float], drop: float = 64, recipe: L.Recipe = L.INDOOR, colour=L.CANDLE,
                    frame: str = "metal_plate1", glass: str | None = None) -> Prefab:
    """A lantern on a chain ``drop`` below the ceiling point ``ceiling``, with a gently swaying light (style 8)."""
    x, y, z = ceiling
    zl = z - drop
    det = [box((x - 1, y - 1, zl + 16), (x + 1, y + 1, z), frame),
           box((x - 8, y - 8, zl + 14), (x + 8, y + 8, zl + 18), frame),
           box((x - 6, y - 6, zl), (x + 6, y + 6, zl + 14), glass or _lit(colour)),
           box((x - 8, y - 8, zl - 4), (x + 8, y + 8, zl), frame)]
    ents = [_light((x, y, zl - 16), recipe.fixture("lantern"), colour, L.STYLE_LANTERN),
            _glow((x, y, zl + 7), colour, 0.35, 160)]
    return Prefab(ghost=det, entities=ents)


def chandelier(ceiling: Sequence[float], drop: float = 96, radius: float = 40, recipe: L.Recipe = L.INDOOR,
               colour=L.CANDLE, metal: str = "metal_plate1", wax: str = "plaster1") -> Prefab:
    """An iron ring on a chain, eight candles on it, with a static warm light: fills a hall."""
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
    ents = [_light((x, y, zl - 24), recipe.fixture("chandelier"), colour), _glow((x, y, zl + 8), colour, 0.6, 150)]
    return Prefab(detail=det, entities=ents)
