"""Decoration that is part of a wall, a ceiling or a roof: pilasters, cornices, ivy, gable roofs; and the statues that
crown a piece of standing cover. Nothing here stands on a floor."""

from typing import Sequence

from ..geometry import Brush, TexSpec
from ..textures import texture_size
from .base import Frame, Prefab, frustum, segment_frame
from .signs import fit_across


class _Figure:
    """Builds a statue's body from tapered solids; positions are (forward, left, up) from the middle of its foot."""

    def __init__(self, f: Frame, base: float, scale: float, stone: TexSpec, accent: TexSpec):
        self.f, self.base, self.scale, self.stone, self.accent = f, base, scale, stone, accent
        self.solids: list[Brush] = []

    def part(self, s: float, t: float, z0: float, z1: float, r0: float, r1: float, texture: TexSpec | None = None,
             sides: int = 8, top: tuple[float, float] | None = None) -> None:
        """A frustum from height z0 to z1; ``top`` moves its upper end to (s, t): a limb or a leaning hat."""
        k = self.scale
        x, y, z = self.f.pt(s * k, t * k, self.base)
        x1, y1, _ = self.f.pt((top or (s, t))[0] * k, (top or (s, t))[1] * k, 0)
        self.solids.append(frustum(x, y, z + z0 * k, z + z1 * k, r0 * k, r1 * k, texture or self.stone, sides, 22.5,
                                   lean=(x1 - x, y1 - y)))

    def slab(self, s0: float, s1: float, t0: float, t1: float, z0: float, z1: float,
             texture: TexSpec | None = None) -> None:
        k = self.scale
        self.solids.append(self.f.box(s0 * k, s1 * k, t0 * k, t1 * k, self.base + z0 * k, self.base + z1 * k,
                                      texture or self.accent))


def _mage(b: _Figure) -> None:
    b.part(0, 0, 0, 44, 23, 14)  # robe, its front fold
    b.part(8, 0, 0, 40, 14, 5)
    b.part(0, 0, 44, 68, 14, 17)
    b.part(0, 0, 68, 77, 18, 8)                                     # the mantle
    b.part(1, 0, 75, 91, 7, 8)                                      # head and beard
    b.part(10, 0, 50, 82, 1.5, 6, sides=6, top=(6, 0))
    b.part(0, 0, 89, 92, 21, 19, sides=12)  # the pointed hat
    b.part(0, 0, 92, 110, 11, 6, top=(-3, 0))
    b.part(-3, 0, 110, 126, 6, 1, top=(-10, 3))
    b.part(15, -22, 56, 74, 5, 6, top=(1, -14))  # the arm with the staff
    b.part(15, -24, 0, 114, 2, 2, b.accent, 6)
    b.part(15, -24, 114, 121, 3, 7, b.accent, 6)
    b.part(15, -24, 121, 132, 7, 1, b.accent, 6)
    b.part(14, 10, 50, 74, 5, 6, top=(1, 14))  # the arm with the book
    b.slab(14, 19, 2, 18, 46, 62)


def _knight(b: _Figure) -> None:
    for t in (-8, 8):
        b.part(3, t, 0, 6, 8, 6)  # legs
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
    b.part(21, 0, 0, 52, 1, 3.5, b.accent, 4)  # sword, point down
    b.slab(19, 23, -12, 12, 52, 56)
    b.part(21, 0, 56, 70, 2, 2, b.accent, 6)


_STATUES = {"mage": _mage, "knight": _knight}


def statue(foot: Sequence[float], facing: str, kind: str = "mage", stone: str = "stone_block1",
           accent: str = "metal_plate1", scale: float = 1.0) -> Prefab:
    """A figure about 110 tall at scale 1 that crowns a piece of standing cover, the landmark of its place; ``foot`` is
    the middle of the cover's top: ``mage`` (pointed hat, staff and book) or ``knight`` (helmet, cloak and sword)."""
    if kind not in _STATUES:
        raise ValueError(f"unknown statue '{kind}'")
    b = _Figure(Frame(foot, facing), 0, scale, stone, accent)
    _STATUES[kind](b)
    return Prefab(detail=b.solids)


def _sheet(f: Frame, s: float, hw: float, z0: float, z1: float, texture: str, scale: float) -> Brush:
    """A 1-unit cut-out sheet seen from the frame's front, its top edge at z1."""
    brush = f.box(s, s + 1, -hw, hw, z0, z1, {f.front: texture, "all": "skip"})
    front = next(fc for fc in brush.faces if tuple(round(c) for c in fc.normal) == (*f.d, 0))
    front.u_axis, front.v_axis = (f.p[0], f.p[1], 0), (0, 0, -1)
    front.scale_u = front.scale_v = scale
    edge = f.pt(0, -hw, 0)
    front.u_offset = 0.25 - (edge[0] * f.p[0] + edge[1] * f.p[1]) / scale
    front.v_offset = 0.25 + (f.origin[2] + z1) / scale
    return brush


def ivy(wall: Sequence[float], facing: str, width: float, height: float = 128, texture: str = "{ak_ivy") -> Prefab:
    """Ivy (or icicles, a net) flat on a wall, hanging down ``height`` from ``wall`` (its top edge's middle, on the
    wall face). Drawn 2 in front of the wall, passed through by everything. The texture repeats sideways."""
    f = Frame(wall, facing)
    return Prefab(ghost=[_sheet(f, 1, width / 2, -height, 0, texture, height / texture_size(texture)[1])])


def pilaster(wall: Sequence[float], facing: str, high: float, width: float = 32, texture: str = "stone_block1",
             ends: str | None = None, depth: float = 8) -> Prefab:
    """A flat half pillar from the floor to ``high``: ``wall`` is the wall foot. It parts a wall into bays and stops
    nobody who runs along it."""
    f = Frame(wall, facing)
    hw = width / 2
    ends = ends or texture
    shaft = f.box(0, depth - 2, -hw, hw, 14, high - 14, texture)
    front = next(fc for fc in shaft.faces if tuple(round(c) for c in fc.normal) == (*f.d, 0))
    fit_across(front, f, -hw, width, 1)
    return Prefab(ghost=[f.box(0, depth, -hw - 4, hw + 4, 0, 14, ends), shaft,
                         f.box(0, depth, -hw - 4, hw + 4, high - 14, high, ends)])


def cornice(a: Sequence[float], b: Sequence[float], facing: str, texture: str, size: float = 16) -> Prefab:
    """A moulding under a ceiling from ``a`` to ``b``."""
    f0, length = segment_frame(a, b)
    f = Frame(a, facing)
    end = length * (f0.d[0] * f.p[0] + f0.d[1] * f.p[1])
    prof = [(0, -size), (size * 0.35, -size), (size, -size * 0.3), (size, 0), (0, 0)]
    return Prefab(ghost=[f.prism_t(prof, min(0, end), max(0, end), texture)])


def gable_roof(mins: Sequence[float], maxs: Sequence[float], ridge: str, texture: TexSpec, gable: TexSpec,
               eaves: float = 16) -> Prefab:
    """A pitched roof on a building block that shows over a yard's wall: ``mins..maxs`` is the roof's box (its
    bottom on the wall top), the ridge runs along ``ridge`` ('x' or 'y'). Detail: it does not cut vis."""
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
