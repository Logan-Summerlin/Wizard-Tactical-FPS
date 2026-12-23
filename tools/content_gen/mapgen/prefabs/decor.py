"""Decoration prefabs: statues, urns, crystals, hanging chains, ivy, cobwebs,
weapon racks, lamp posts, wall shafts, cornices.

Rules every one keeps, so beauty never costs a fight:

* What stands on the floor is cover of a readable height (40 or 96 and
  more, P32) and solid.
* What sticks out of a wall starts above head height (104) or is a *ghost*
  (``Prefab.ghost``: drawn, no collision), so nobody snags on it.
* Nothing thin hangs in the 48-72 band where heads are.
"""

from __future__ import annotations

import math
from typing import Sequence

from ..brushes import box, prism
from ..geometry import Brush, TexSpec
from ..mapfile import point_entity
from ..textures import texture_size
from .. import lighting as L
from .base import Frame, Prefab, segment_frame, solid_between
from .metrics import COVER_CROUCH
from .signs import align_front

#: Wall decoration that players could touch starts here.
CLEAR_HEIGHT = 104


def _taper(cx: float, cy: float, z0: float, z1: float, r0: float, r1: float, sides: int, texture: TexSpec,
           phase: float = 22.5, shift: tuple[float, float] = (0, 0)) -> Brush:
    """An n-sided frustum; ``shift`` leans its top."""
    ring = [(math.cos(math.radians(phase + 360 * i / sides)), math.sin(math.radians(phase + 360 * i / sides)))
            for i in range(sides)]
    return solid_between([(cx + r0 * c, cy + r0 * s, z0) for c, s in ring],
                         [(cx + shift[0] + r1 * c, cy + shift[1] + r1 * s, z1) for c, s in ring], texture)


# ---------------------------------------------------------------------------
# Statues and urns
# ---------------------------------------------------------------------------

class _Figure:
    """Builds a statue's body above its plinth from tapered solids; positions
    are (forward, left, up) from the middle of the plinth's top."""

    def __init__(self, f: Frame, base: float, scale: float, stone: TexSpec, accent: TexSpec):
        self.f, self.base, self.scale, self.stone, self.accent = f, base, scale, stone, accent
        self.solids: list[Brush] = []

    def part(self, s: float, t: float, z0: float, z1: float, r0: float, r1: float, texture: TexSpec | None = None,
             sides: int = 8, top: tuple[float, float] | None = None) -> None:
        """A frustum from height z0 to z1; ``top`` moves its upper end to (s, t): a limb or a leaning hat."""
        k = self.scale
        x, y, z = self.f.pt(s * k, t * k, self.base)
        x1, y1, _ = self.f.pt((top or (s, t))[0] * k, (top or (s, t))[1] * k, 0)
        self.solids.append(_taper(x, y, z + z0 * k, z + z1 * k, r0 * k, r1 * k, sides, texture or self.stone,
                                  shift=(x1 - x, y1 - y)))

    def slab(self, s0: float, s1: float, t0: float, t1: float, z0: float, z1: float,
             texture: TexSpec | None = None) -> None:
        k = self.scale
        self.solids.append(self.f.box(s0 * k, s1 * k, t0 * k, t1 * k, self.base + z0 * k, self.base + z1 * k,
                                      texture or self.accent))


def _mage(b: _Figure) -> None:
    b.part(0, 0, 0, 44, 23, 14)                                     # robe, its front fold
    b.part(8, 0, 0, 40, 14, 5)
    b.part(0, 0, 44, 68, 14, 17)
    b.part(0, 0, 68, 77, 18, 8)                                     # the mantle
    b.part(1, 0, 75, 91, 7, 8)                                      # head and beard
    b.part(10, 0, 50, 82, 1.5, 6, sides=6, top=(6, 0))
    b.part(0, 0, 89, 92, 21, 19, sides=12)                          # the pointed hat
    b.part(0, 0, 92, 110, 11, 6, top=(-3, 0))
    b.part(-3, 0, 110, 126, 6, 1, top=(-10, 3))
    b.part(15, -22, 56, 74, 5, 6, top=(1, -14))                     # the arm with the staff
    b.part(15, -24, 0, 114, 2, 2, b.accent, 6)
    b.part(15, -24, 114, 121, 3, 7, b.accent, 6)
    b.part(15, -24, 121, 132, 7, 1, b.accent, 6)
    b.part(14, 10, 50, 74, 5, 6, top=(1, 14))                       # the arm with the book
    b.slab(14, 19, 2, 18, 46, 62)


def _king(b: _Figure) -> None:
    for t in (-10, 10):
        b.part(2, t, 0, 20, 9, 7)                                   # boots
        b.part(0, 2.3 * t, 55, 73, 11, 6)                           # pauldrons
        b.part(23, t * 0.5, 45, 64, 5, 7, top=(3, 2.2 * t))         # arms, hands on the hammer
    b.part(0, 0, 16, 34, 23, 19)                                    # tunic, belt, chest
    b.part(0, 0, 34, 38, 21, 21, b.accent)
    b.part(0, 0, 38, 62, 19, 24)
    b.part(0, 0, 62, 71, 24, 10)
    b.part(1, 0, 68, 88, 10, 10)                                    # head
    b.part(17, 0, 32, 76, 2, 10, sides=6, top=(6, 0))               # beard
    b.part(1, 0, 86, 94, 11, 13, b.accent)                          # crown and its points
    for i in range(6):
        a = math.radians(60 * i)
        b.part(1 + 10 * math.cos(a), 10 * math.sin(a), 94, 102, 3, 0.8, b.accent, 4)
    b.part(25, 0, 14, 52, 2, 2, b.accent, 6)                        # hammer
    b.slab(15, 34, -13, 13, 0, 15)


def _knight(b: _Figure) -> None:
    for t in (-8, 8):
        b.part(3, t, 0, 6, 8, 6)                                    # legs
        b.part(1, t, 6, 36, 6, 8)
        b.part(0, 2.4 * t, 62, 78, 10, 5)                           # pauldrons
        b.part(20, t * 0.4, 58, 72, 4.5, 6, top=(2, 2.2 * t))       # arms, hands on the sword
    b.part(0, 0, 30, 44, 18, 13)                                    # tassets, belt, breastplate
    b.part(0, 0, 44, 48, 14, 14, b.accent)
    b.part(0, 0, 48, 72, 13, 19)
    b.part(0, 0, 72, 78, 17, 8)
    b.part(-13, 0, 0, 74, 14, 9, top=(-6, 0))                       # cloak
    b.part(1, 0, 77, 93, 9, 10)                                     # helmet, visor, crest
    b.part(1, 0, 93, 100, 10, 4)
    b.slab(8, 12, -7, 7, 84, 87)
    b.slab(-11, 7, -1.5, 1.5, 96, 110)
    b.part(21, 0, 0, 52, 1, 3.5, b.accent, 4)                       # sword, point down
    b.slab(19, 23, -12, 12, 52, 56)
    b.part(21, 0, 56, 70, 2, 2, b.accent, 6)


_STATUES = {"mage": _mage, "king": _king, "knight": _knight}


def statue(floor: Sequence[float], facing: str, kind: str = "mage", stone: str = "stone_block1",
           accent: str = "metal_plate1", plinth: TexSpec | None = None, scale: float = 1.0) -> Prefab:
    """A statue on a 40 plinth 64 wide (standing cover, about 150 tall at
    scale 1): ``mage`` (pointed hat, staff and book), ``king`` (a dwarf with
    crown, beard and hammer), ``knight`` (helmet, cloak and sword)."""
    if kind not in _STATUES:
        raise ValueError(f"unknown statue '{kind}'")
    f = Frame(floor, facing)
    p = COVER_CROUCH
    b = _Figure(f, p, scale, stone, accent)
    b.solids += [f.box(-32, 32, -32, 32, 0, 8, plinth or stone), f.box(-26, 26, -26, 26, 8, p - 6, plinth or stone),
                 f.box(-30, 30, -30, 30, p - 6, p, plinth or stone)]
    _STATUES[kind](b)
    return Prefab(detail=b.solids)


def urn(floor: Sequence[float], stone: str = "stone_block1", plant: str | None = None, radius: float = 20) -> Prefab:
    """A stone urn, 40 tall (crouch cover); with ``plant`` (a leaf texture)
    a bush of leaves above it that hides nobody standing (ghost)."""
    x, y, z = floor
    r = radius
    det = [_taper(x, y, z, z + 6, r * 0.7, r * 0.7, 8, stone),
           _taper(x, y, z + 6, z + 12, r * 0.45, r * 0.45, 8, stone),
           _taper(x, y, z + 12, z + 32, r * 0.5, r, 8, stone),
           _taper(x, y, z + 32, z + COVER_CROUCH, r * 1.1, r * 1.1, 8, stone)]
    out = Prefab(detail=det)
    if plant:
        out.ghost = [_taper(x, y, z + COVER_CROUCH, z + 54, r * 0.7, r * 1.15, 7, plant, 10),
                     _taper(x, y, z + 54, z + 72, r * 1.15, r * 0.3, 7, plant, 10)]
    return out


# ---------------------------------------------------------------------------
# Crystals and stalactites
# ---------------------------------------------------------------------------

def crystals(base: Sequence[float], texture: str = "vt_crystal", size: float = 1.0, down: bool = False,
             colour: Sequence[int] | None = L.COOL, recipe: L.Recipe = L.INDOOR, seed: int = 0) -> Prefab:
    """A cluster of five leaning crystals growing from ``base`` (the floor,
    or the ceiling with ``down``), the tallest 72 * size; with ``colour`` a
    slow pulsing light and a halo. On the floor at size >= 1.35 it is standing
    cover, at 0.55 crouch cover."""
    x, y, z = base
    sign = -1 if down else 1
    det = []
    for i in range(5):
        a = math.radians(seed * 47 + i * 72)
        h = (72, 46, 54, 34, 40)[i] * size
        r = (11, 7, 8, 6, 7)[i] * size
        off = 0 if i == 0 else 13 * size
        cx, cy = x + off * math.cos(a), y + off * math.sin(a)
        lean = (0.0, 0.0) if i == 0 else (0.32 * h * math.cos(a), 0.32 * h * math.sin(a))
        z0, z1, z2 = z, z + sign * h * 0.72, z + sign * h
        mid = (lean[0] * 0.72, lean[1] * 0.72)
        lo, hi = (z0, z1) if sign > 0 else (z1, z0)
        det.append(_taper(cx, cy, lo, hi, r, r, 6, texture, i * 13, mid) if sign > 0
                   else _taper(cx + mid[0], cy + mid[1], lo, hi, r, r, 6, texture, i * 13, (-mid[0], -mid[1])))
        tip = (lean[0] - mid[0], lean[1] - mid[1])
        if sign > 0:
            det.append(_taper(cx + mid[0], cy + mid[1], z1, z2, r, r * 0.12, 6, texture, i * 13, tip))
        else:
            det.append(_taper(cx + lean[0], cy + lean[1], z2, z1, r * 0.12, r, 6, texture, i * 13,
                              (-tip[0], -tip[1])))
    out = Prefab(detail=det)
    if colour:
        fx = recipe.fixture("arcane")
        zl = z + sign * 84 * size
        out.entities = [point_entity("light", (x, y, zl), light=fx.value, _color=tuple(colour), wait=fx.wait,
                                     style=L.STYLE_PULSE),
                        point_entity("env_glow", (x, y, z + sign * 40 * size), model="sprites/glow_soft",
                                     rendercolor=tuple(colour), scale=0.8 * size, renderamt=170)]
    return out


def stalactites(ceiling: Sequence[float], texture: str, length: float = 96, seed: int = 0) -> Prefab:
    """Three rock cones hanging from a cave ceiling (ghosts, so a spell
    never bursts on one; keep 160 of air under them)."""
    x, y, z = ceiling
    out = []
    for i, (k, r) in enumerate(((1.0, 18), (0.6, 13), (0.42, 10))):
        a = math.radians(seed * 61 + i * 130)
        d = 0 if i == 0 else 24
        out.append(_taper(x + d * math.cos(a), y + d * math.sin(a), z - length * k, z, r * 0.12, r, 6, texture, i * 17))
    return Prefab(ghost=out)


# ---------------------------------------------------------------------------
# Hanging things (ghosts)
# ---------------------------------------------------------------------------

def _sheet(f: Frame, s: float, hw: float, z0: float, z1: float, texture: str, scale: float) -> Brush:
    """A 1-unit cut-out sheet seen from the frame's front, its top edge at z1."""
    brush = f.box(s, s + 1, -hw, hw, z0, z1, {f.front: texture, "all": "skip"})
    front = next(fc for fc in brush.faces if tuple(round(c) for c in fc.normal) == (*f.d, 0))
    align_front(front, Frame((*f.pt(0, 0, 0)[:2], f.origin[2] + z0), f.facing), hw, z1 - z0, scale)
    return brush


def ivy(wall: Sequence[float], facing: str, width: float, height: float = 128, texture: str = "{ak_ivy") -> Prefab:
    """Ivy (or icicles, a net) flat on a wall, hanging down ``height`` from ``wall``
    (its top edge's middle, on the wall face). Drawn 2 in front of the wall,
    passed through by everything. The texture repeats sideways."""
    f = Frame(wall, facing)
    return Prefab(ghost=[_sheet(f, 1, width / 2, -height, 0, texture, height / texture_size(texture)[1])])


def shield(wall: Sequence[float], facing: str, texture: str = "{ak_shield", size: float = 48) -> Prefab:
    """A round shield on a wall; ``wall`` is under its bottom middle (hang
    it at 112 or higher: it is a ghost, but it looks solid)."""
    f = Frame(wall, facing)
    return Prefab(ghost=[_sheet(f, 3, size / 2, 0, size, texture, size / texture_size(texture)[1])])


def cobweb(corner: Sequence[float], facing: str, size: float = 48) -> Prefab:
    """A web in a room corner: ``corner`` is the ceiling corner, the sheet
    hangs flat against the wall facing ``facing``, running to the viewer's right."""
    f = Frame(corner, facing)
    mid = f.pt(0, size / 2, 0)
    return Prefab(ghost=[_sheet(Frame(mid, facing), 1, size / 2, -size, 0, "{kit_web",
                                size / texture_size("{kit_web")[1])])


def chain(ceiling: Sequence[float], length: float, load: str | None = None, texture: str = "metal_plate1") -> Prefab:
    """A chain of two crossed sheets (ghost). ``load`` hangs at its end:
    ``hook``, ``cauldron`` (bucket of molten metal: its top is ``ef_ember``),
    ``crate`` or ``cage``. Keep the load's bottom above 112."""
    x, y, z = ceiling
    width = 8
    z0 = z - length
    out = []
    for facing in ("+x", "-x", "+y", "-y"):
        out.append(_sheet(Frame((x, y, z), facing), -0.5, width / 2, -length, 0, "{kit_chain",
                          width / texture_size("{kit_chain")[0]))
    p = Prefab(ghost=out)
    if load == "hook":
        p.ghost += [box((x - 3, y - 3, z0 - 10), (x + 3, y + 3, z0), texture),
                    box((x - 3, y - 3, z0 - 22), (x + 11, y + 3, z0 - 16), texture),
                    box((x - 3, y - 3, z0 - 16), (x + 2, y + 3, z0 - 10), texture),
                    box((x + 6, y - 3, z0 - 16), (x + 11, y + 3, z0 - 8), texture)]
    elif load == "cauldron":
        p.detail += [_taper(x, y, z0 - 40, z0 - 8, 18, 28, 8, {"top": "ef_ember", "all": texture}),
                     box((x - 30, y - 3, z0 - 8), (x + 30, y + 3, z0), texture)]
    elif load == "crate":
        p.detail += [box((x - 24, y - 24, z0 - 48), (x + 24, y + 24, z0), "crate1")]
    elif load == "cage":
        p.detail += [prism((x, y), 18, 8, z0 - 4, z0, texture), prism((x, y), 18, 8, z0 - 52, z0 - 48, texture)]
        for i in range(8):
            a = math.radians(22.5 + 45 * i)
            cx, cy = x + 15 * math.cos(a), y + 15 * math.sin(a)
            p.ghost.append(box((cx - 1, cy - 1, z0 - 48), (cx + 1, cy + 1, z0 - 4), texture))
    elif load is not None:
        raise ValueError(f"unknown chain load '{load}'")
    return p


# ---------------------------------------------------------------------------
# On walls
# ---------------------------------------------------------------------------

def wall_shaft(wall: Sequence[float], facing: str, top: float, width: float = 32, depth: float = 12,
               texture: str = "stone_block1", ends: str | None = None) -> Prefab:
    """A half pillar on a corbel: ``wall`` is the wall foot (floor height),
    the corbel starts at 104, the shaft runs to ``top`` above the floor."""
    f = Frame(wall, facing)
    hw = width / 2
    ends = ends or texture
    z = CLEAR_HEIGHT
    corbel = f.prism_t([(0, z), (depth + 4, z + 24), (depth + 4, z + 32), (0, z + 32)], -hw - 4, hw + 4, ends)
    return Prefab(detail=[corbel, f.box(0, depth, -hw, hw, z + 32, top - 16, texture),
                          f.prism_t([(0, top - 16), (depth, top - 16), (depth + 6, top), (0, top)], -hw - 4, hw + 4,
                                    ends)])


def cornice(a: Sequence[float], b: Sequence[float], facing: str, texture: str, size: float = 16) -> Prefab:
    """A moulding under a ceiling from ``a`` to ``b`` (points on the wall
    face, z = the ceiling), ``size`` high and deep, facing the room (ghost:
    jumping under a low ceiling never bumps it)."""
    f0, length = segment_frame(a, b)
    f = Frame(a, facing)
    end = length * (f0.d[0] * f.p[0] + f0.d[1] * f.p[1])
    prof = [(0, -size), (size * 0.35, -size), (size, -size * 0.3), (size, 0), (0, 0)]
    return Prefab(ghost=[f.prism_t(prof, min(0, end), max(0, end), texture)])


def weapon_rack(floor: Sequence[float], facing: str, texture: str = "ak_rack", width: float = 128,
                frame: str = "wood_beam1") -> Prefab:
    """A rack against a wall (``floor`` = the wall foot), 16 deep, 128 tall."""
    f = Frame(floor, facing)
    scale = 128 / texture_size(texture)[1]
    body = f.box(0, 16, -width / 2, width / 2, 0, 128, {f.front: texture, "all": frame})
    front = next(fc for fc in body.faces if tuple(round(c) for c in fc.normal) == (*f.d, 0))
    align_front(front, f, width / 2, 128, scale)
    return Prefab(detail=[body])


# ---------------------------------------------------------------------------
# Outdoors
# ---------------------------------------------------------------------------

def lamp_post(floor: Sequence[float], height: float = 160, recipe: L.Recipe = L.INDOOR, colour=L.CANDLE,
              metal: str = "metal_plate1", glass: str = "ak_window") -> Prefab:
    """An iron lamp post with a stone foot; the lantern is above head
    height, its light sways a little."""
    x, y, z = floor
    zl = z + height
    det = [prism((x, y), 14, 8, z, z + 16, "stone_block1"), prism((x, y), 4, 6, z + 16, zl - 28, metal),
           box((x - 9, y - 9, zl - 28), (x + 9, y + 9, zl - 24), metal),
           box((x - 7, y - 7, zl - 24), (x + 7, y + 7, zl - 6), glass),
           _taper(x, y, zl - 6, zl, 14, 3, 4, metal, 45)]
    fx = recipe.fixture("lantern")
    ents = [point_entity("light", (x, y, zl + 10), light=fx.value, _color=tuple(colour), wait=fx.wait,
                         style=L.STYLE_LANTERN),
            point_entity("env_glow", (x, y, zl - 14), model="sprites/glow_soft", rendercolor=tuple(colour), scale=0.45,
                         renderamt=170)]
    return Prefab(detail=det, entities=ents)


def gable_roof(mins: Sequence[float], maxs: Sequence[float], ridge: str, texture: TexSpec, gable: TexSpec,
               eaves: float = 16) -> Prefab:
    """A pitched roof on a building block that shows over a yard's wall:
    ``mins..maxs`` is the roof's box (its bottom on the wall top), the ridge
    runs along ``ridge`` ('x' or 'y'). Detail: it does not cut vis."""
    x0, y0, z0 = mins
    x1, y1, z1 = maxs
    if ridge == "x":
        f, length, half = Frame((x0, (y0 + y1) / 2, z0), "+x"), x1 - x0, (y1 - y0) / 2
    else:
        f, length, half = Frame(((x0 + x1) / 2, y0, z0), "+y"), y1 - y0, (x1 - x0) / 2
    h = z1 - z0
    body = f.prism_s([(-half, 0), (half, 0), (0, h - 8)], 0, length, gable)
    out = [body]
    for side in (-1, 1):
        k = eaves / half
        out.append(f.prism_s([(side * (half + eaves), -h * k), (0, h - 8), (0, h), (side * (half + eaves), 8 - h * k)],
                             -eaves / 2, length + eaves / 2, texture))
    return Prefab(detail=out)


__all__ = ["CLEAR_HEIGHT", "chain", "cobweb", "cornice", "crystals", "gable_roof", "ivy", "lamp_post", "shield",
           "stalactites", "statue", "urn", "wall_shaft", "weapon_rack"]
