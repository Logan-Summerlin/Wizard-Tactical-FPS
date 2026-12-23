"""Props built from brushes (all ``func_detail``): crates, barrels, tables,
benches and pews, bookshelves, anvils and forges, market stalls, trees,
bushes, boulders and fences.

Every prop that can be cover is 40 (crouch) or 96 (standing) tall at its
top, never in the 48-72 head-peek band (P32). ``floor`` is a world point on
the floor under the prop's centre; ``facing`` is the prop's front.
"""

from __future__ import annotations

import math
from typing import Sequence

from ..brushes import box, prism
from ..geometry import Brush, TexSpec
from ..mapfile import point_entity
from .. import lighting as L
from .base import Frame, Prefab, segment_frame, solid_between
from .lights import flame
from .metrics import COVER_CROUCH, COVER_STAND


def crate(floor: Sequence[float], size: float = 64, height: float = COVER_CROUCH,
          texture: TexSpec = "crate1") -> Prefab:
    x, y, z = floor
    h = size / 2
    return Prefab(detail=[box((x - h, y - h, z), (x + h, y + h, z + height), texture)])


def crate_stack(floor: Sequence[float], kind: str = "tall", texture: TexSpec = "crate1") -> Prefab:
    """``low``: one 64 crate 40 tall (crouch cover). ``tall``: a 64 crate
    56 tall (a crouch-jump step) under a 48 crate, 96 in all (standing
    cover). ``wide``: two low crates side by side and a third on top, 96
    tall at one end."""
    x, y, z = floor
    if kind == "low":
        return crate(floor, 64, COVER_CROUCH, texture)
    if kind == "tall":
        return Prefab(detail=[box((x - 32, y - 32, z), (x + 32, y + 32, z + 56), texture),
                              box((x - 24, y - 20, z + 56), (x + 24, y + 28, z + COVER_STAND), texture)])
    if kind == "wide":
        return Prefab(detail=[box((x - 64, y - 32, z), (x, y + 32, z + COVER_CROUCH), texture),
                              box((x, y - 32, z), (x + 64, y + 32, z + 56), texture),
                              box((x + 8, y - 24, z + 56), (x + 56, y + 24, z + COVER_STAND), texture)])
    raise ValueError(f"crate_stack kind must be low, tall or wide, got '{kind}'")


def barrel(floor: Sequence[float], radius: float = 16, sides: TexSpec = "wood_beam1",
           top: str = "wood_plank1") -> Prefab:
    """An upright barrel, 40 tall (crouch cover)."""
    x, y, z = floor
    return Prefab(detail=[prism((x, y), radius, 8, z, z + COVER_CROUCH, {"top": top, "bottom": top, "all": sides})])


def barrels(floor: Sequence[float], count: int = 3, radius: float = 16, sides: TexSpec = "wood_beam1",
            top: str = "wood_plank1") -> Prefab:
    """A tight cluster of barrels (1-4) round ``floor``."""
    x, y, z = floor
    offs = [(0, 0), (2 * radius + 2, 0), (radius + 1, 2 * radius), (-radius - 1, 2 * radius)][:count]
    out = Prefab()
    for dx, dy in offs:
        out = out + barrel((x + dx, y + dy, z), radius, sides, top)
    return out


def table(floor: Sequence[float], facing: str = "+x", length: float = 96, width: float = 48,
          top: TexSpec = "wood_plank1", legs: TexSpec = "wood_beam1") -> Prefab:
    """A table 40 tall (its top is crouch cover; one can be seen under it)."""
    f = Frame(floor, facing)
    hl, hw = length / 2, width / 2
    det = [f.box(-hl, hl, -hw, hw, COVER_CROUCH - 6, COVER_CROUCH, top)]
    for s in (-hl + 4, hl - 10):
        for t in (-hw + 4, hw - 10):
            det.append(f.box(s, s + 6, t, t + 6, 0, COVER_CROUCH - 6, legs))
    return Prefab(detail=det)


def bench(floor: Sequence[float], facing: str = "+x", length: float = 128, back: bool = False,
          texture: TexSpec = "wood_plank1", frame: TexSpec = "wood_beam1") -> Prefab:
    """A bench (seat 16 high: a step) or, with ``back``, a pew whose back is
    40 tall (crouch cover); the sitter faces ``facing``."""
    f = Frame(floor, facing)
    hl = length / 2
    det = [f.box(-8, 8, -hl, hl, 12, 16, texture),
           f.box(-8, 8, -hl, -hl + 6, 0, 12, frame), f.box(-8, 8, hl - 6, hl, 0, 12, frame)]
    if back:
        det.append(f.box(-14, -8, -hl, hl, 0, COVER_CROUCH, frame))
    return Prefab(detail=det)


def bookshelf(floor: Sequence[float], facing: str, length: float = 128, height: float = 128, depth: float = 24,
              books: str = "vt_books", frame: TexSpec = "wood_beam1") -> Prefab:
    """A shelf against a wall (``floor`` is the wall foot at its middle,
    ``facing`` into the room), at least 96 tall: standing cover."""
    if height < COVER_STAND:
        raise ValueError("a bookshelf is standing cover: height >= 96")
    f = Frame(floor, facing)
    hl = length / 2
    return Prefab(detail=[f.box(0, depth, -hl, hl, 0, height, {f.front: books, "all": frame})])


def anvil(floor: Sequence[float], facing: str = "+x", metal: TexSpec = "metal_plate1",
          block: TexSpec = "wood_beam1") -> Prefab:
    """A smith's anvil on a wooden block, 40 tall (crouch cover)."""
    f = Frame(floor, facing)
    det = [f.box(-12, 12, -12, 12, 0, 24, block), f.box(-8, 8, -6, 6, 24, 30, metal),
           f.box(-20, 16, -10, 10, 30, COVER_CROUCH, metal),
           f.prism_t([(16, 30), (32, 37), (16, COVER_CROUCH)], -6, 6, metal)]
    return Prefab(detail=det)


def forge(floor: Sequence[float], facing: str = "+x", recipe: L.Recipe = L.INDOOR, brick: str = "ef_brick",
          ember: str = "ef_ember", hood: float | None = None) -> Prefab:
    """A forge hearth 96 x 64 and 40 tall (crouch cover) with glowing coals,
    an orange light, a glow and a crackle; with ``hood`` (the ceiling's
    height above the floor) a brick hood from 128 up to the ceiling."""
    f = Frame(floor, facing)
    det = [f.box(-32, 32, -48, 48, 0, COVER_CROUCH, {"top": ember, "all": brick})]
    if hood:
        det.append(f.box(-40, 40, -56, 56, 128, hood, brick))
    pos = f.pt(0, 0, 80)
    ents = [point_entity("light", pos, light=recipe.fixture("forge").value, _color=L.EMBER,
                         wait=recipe.fixture("forge").wait, style=L.STYLE_TORCH),
            flame(f.pt(-6, -20, COVER_CROUCH - 2), 44), flame(f.pt(4, 16, COVER_CROUCH - 2), 52),
            point_entity("env_glow", f.pt(0, 0, 56), model="sprites/glow_soft", rendercolor=L.EMBER, scale=0.9,
                         renderamt=200),
            point_entity("ambient_sound", f.pt(0, 0, 64), noise="world/torch_loop", volume=0.7, radius=512)]
    return Prefab(detail=det, entities=ents)


def market_stall(floor: Sequence[float], facing: str, width: float = 128, depth: float = 64,
                 counter: TexSpec = "wood_plank1", posts: TexSpec = "wood_beam1",
                 canopy: TexSpec = "fm_canvas") -> Prefab:
    """A stall whose counter (40, crouch cover) faces ``facing``; four posts
    hold a sloping canopy from 112 to 136 (above head height)."""
    f = Frame(floor, facing)
    hw = width / 2
    det = [f.box(depth - 16, depth, -hw, hw, 0, COVER_CROUCH, counter)]
    for s in (0, depth - 8):
        for t in (-hw, hw - 8):
            det.append(f.box(s, s + 8, t, t + 8, 0, 112, posts))
    det.append(f.prism_t([(-8, 132), (depth + 16, 108), (depth + 16, 112), (-8, 136)], -hw - 8, hw + 8, canopy))
    return Prefab(detail=det)


def _frustum(cx: float, cy: float, z0: float, z1: float, r0: float, r1: float, sides: int, texture: TexSpec,
             phase: float = 0.0, shift: tuple[float, float] = (0, 0)) -> Brush:
    lo, hi = [], []
    for i in range(sides):
        a = math.radians(phase + 360.0 * i / sides)
        # Not rounded: the top is an exact scaled copy of the bottom, so every side face stays planar.
        lo.append((cx + r0 * math.cos(a), cy + r0 * math.sin(a), z0))
        hi.append((cx + shift[0] + r1 * math.cos(a), cy + shift[1] + r1 * math.sin(a), z1))
    return solid_between(lo, hi, texture)


def tree(floor: Sequence[float], trunk: float = 12, height: float = 288, canopy: float = 112,
         bark: TexSpec = "wood_beam1", leaves: TexSpec = "ak_grass") -> Prefab:
    """A trunk and a canopy of three stacked frusta whose underside is 128
    above the floor (it never hides a standing player)."""
    x, y, z = floor
    c0 = z + 128
    det = [prism((x, y), trunk, 8, z, c0 + 32, bark),
           _frustum(x, y, c0, c0 + 64, canopy * 0.55, canopy, 8, leaves, 22.5),
           _frustum(x, y, c0 + 64, c0 + 128, canopy, canopy * 0.8, 8, leaves, 22.5),
           _frustum(x, y, c0 + 128, z + height, canopy * 0.8, canopy * 0.3, 8, leaves, 22.5)]
    return Prefab(detail=det)


def bush(floor: Sequence[float], radius: float = 32, texture: TexSpec = "ak_grass") -> Prefab:
    """A low bush 40 tall: solid crouch cover. Keep bushes out of sight
    lines (P36): a bush is cover, not concealment."""
    x, y, z = floor
    return Prefab(detail=[_frustum(x, y, z, z + 24, radius, radius, 8, texture, 22.5),
                          _frustum(x, y, z + 24, z + COVER_CROUCH, radius, radius * 0.6, 8, texture, 22.5)])


def boulder(floor: Sequence[float], radius: float = 48, height: float = COVER_CROUCH, texture: TexSpec = "rock1",
            seed: int = 0) -> Prefab:
    """An irregular rock (6-7 sided frusta with a leaning top), 40 or 96
    tall. ``seed`` varies the shape deterministically."""
    x, y, z = floor
    sides = 6 + seed % 2
    phase = (seed * 37) % 60
    lean = ((seed * 13) % 9 - 4, (seed * 7) % 9 - 4)
    if height == COVER_CROUCH:
        return Prefab(detail=[_frustum(x, y, z, z + height, radius, radius * 0.7, sides, texture, phase, lean)])
    if height == COVER_STAND:
        return Prefab(detail=[_frustum(x, y, z, z + 56, radius, radius * 0.9, sides, texture, phase, lean),
                              _frustum(x + lean[0], y + lean[1], z + 56, z + height, radius * 0.9, radius * 0.5,
                                       sides, texture, phase, lean)])
    raise ValueError("a boulder is 40 (crouch) or 96 (standing) tall")


def fence(a: Sequence[float], b: Sequence[float], height: float = COVER_CROUCH, texture: TexSpec = "wood_beam1",
          post_every: float = 96) -> Prefab:
    """A post-and-rail fence (two rails) with a clip brush along it."""
    f, length = segment_frame(a, b)
    det = [f.box(0, length, -2, 2, height - 8, height, texture), f.box(0, length, -2, 2, 14, 20, texture)]
    n = max(1, int(length // post_every))
    for i in range(n + 1):
        s = min(length - 4, max(4, i * length / n))
        det.append(f.box(s - 4, s + 4, -4, 4, 0, height + 4, texture))
    return Prefab(world=[f.box(0, length, -4, 4, 0, height, "clip")], detail=det)


__all__ = ["anvil", "barrel", "barrels", "bench", "bookshelf", "boulder", "bush", "crate", "crate_stack", "fence",
           "forge", "market_stall", "table", "tree"]
