"""The prefab container and the local frame prefabs are built in: `s` runs along `facing`, `t` to its left, `z` up."""

import math
from dataclasses import dataclass, field
from typing import Iterable, Sequence

from ..brushes import box
from ..geometry import Brush, TexSpec, Vec3, brush_from_polygons, clean
from ..mapfile import Entity, MapFile, brush_entity

FACINGS: dict[str, tuple[int, int]] = {"+x": (1, 0), "-x": (-1, 0), "+y": (0, 1), "-y": (0, -1)}
OPPOSITE = {"+x": "-x", "-x": "+x", "+y": "-y", "-y": "+y"}
# Yaw in degrees of each facing (entity ``angle`` keys).
YAW = {"+x": 0, "+y": 90, "-x": 180, "-y": 270}

Vec2 = tuple[float, float]


@dataclass
class Prefab:
    """Brushes and entities that belong together; see the module docstring."""

    world: list[Brush] = field(default_factory=list)
    detail: list[Brush] = field(default_factory=list)
    entities: list[Entity] = field(default_factory=list)
    ghost: list[Brush] = field(default_factory=list)

    def __add__(self, other: "Prefab") -> "Prefab":
        return Prefab(self.world + other.world, self.detail + other.detail, self.entities + other.entities,
                      self.ghost + other.ghost)

    def place(self, m: MapFile) -> None:
        """Add everything to ``m``: world brushes to worldspawn, detail brushes as one ``func_detail``, ghost
        brushes as one ``func_detail_illusionary``, then the entities in order."""
        if self.world:
            m.world(self.world)
        if self.detail:
            m.add(brush_entity("func_detail", self.detail))
        if self.ghost:
            m.add(brush_entity("func_detail_illusionary", self.ghost))
        for e in self.entities:
            m.add(e)


def merge(prefabs: Iterable[Prefab]) -> Prefab:
    """One prefab from many (one func_detail entity for all their detail)."""
    out = Prefab()
    for p in prefabs:
        out = out + p
    return out


class Frame:
    """Local coordinates (s along ``facing``, t to its left, z up) at ``origin``."""

    def __init__(self, origin: Sequence[float], facing: str) -> None:
        if facing not in FACINGS:
            raise ValueError(f"facing must be one of {list(FACINGS)}, got '{facing}'")
        self.origin = (float(origin[0]), float(origin[1]), float(origin[2]) if len(origin) > 2 else 0.0)
        self.facing = facing
        self.d = FACINGS[facing]
        self.p = (-self.d[1], self.d[0])

    # -- names of the world faces seen from the frame -----------------------
    @property
    def front(self) -> str:
        return self.facing

    @property
    def back(self) -> str:
        return OPPOSITE[self.facing]

    @property
    def left(self) -> str:
        return _name(self.p)

    @property
    def right(self) -> str:
        return OPPOSITE[self.left]

    @property
    def yaw(self) -> int:
        return YAW[self.facing]

    # -- coordinates --------------------------------------------------------
    def pt(self, s: float, t: float, z: float = 0.0) -> Vec3:
        ox, oy, oz = self.origin
        return (clean(ox + s * self.d[0] + t * self.p[0]), clean(oy + s * self.d[1] + t * self.p[1]), clean(oz + z))

    def box(self, s0: float, s1: float, t0: float, t1: float, z0: float, z1: float, texture: TexSpec) -> Brush:
        """Axis-aligned box given by local ranges (any order)."""
        a, b = self.pt(s0, t0, z0), self.pt(s1, t1, z1)
        return box((min(a[0], b[0]), min(a[1], b[1]), min(a[2], b[2])),
                   (max(a[0], b[0]), max(a[1], b[1]), max(a[2], b[2])), texture)

    def prism_z(self, poly_st: Sequence[Vec2], z0: float, z1: float, texture: TexSpec) -> Brush:
        """Convex polygon in (s, t) extruded vertically from z0 to z1."""
        lo = [self.pt(s, t, z0) for s, t in poly_st]
        hi = [self.pt(s, t, z1) for s, t in poly_st]
        return solid_between(lo, hi, texture)

    def prism_t(self, poly_sz: Sequence[Vec2], t0: float, t1: float, texture: TexSpec) -> Brush:
        """Convex polygon in (s, z) extruded across t from t0 to t1."""
        lo = [self.pt(s, t0, z) for s, z in poly_sz]
        hi = [self.pt(s, t1, z) for s, z in poly_sz]
        return solid_between(lo, hi, texture)

    def prism_s(self, poly_tz: Sequence[Vec2], s0: float, s1: float, texture: TexSpec) -> Brush:
        """Convex polygon in (t, z) extruded along s from s0 to s1."""
        lo = [self.pt(s0, t, z) for t, z in poly_tz]
        hi = [self.pt(s1, t, z) for t, z in poly_tz]
        return solid_between(lo, hi, texture)


def _name(v: tuple[int, int]) -> str:
    for name, d in FACINGS.items():
        if d == v:
            return name
    raise ValueError(v)


def solid_between(lo: Sequence[Vec3], hi: Sequence[Vec3], texture: TexSpec) -> Brush:
    """Convex brush between two parallel polygons with corresponding vertices."""
    if len(hi) != len(lo):
        raise ValueError("solid_between needs two polygons of the same size")
    keep = [i for i in range(len(lo)) if (lo[i], hi[i]) != (lo[i - 1], hi[i - 1])]   # drop repeated vertices
    lo, hi = [lo[i] for i in keep], [hi[i] for i in keep]
    n = len(lo)
    if n < 3:
        raise ValueError("solid_between needs two polygons of the same size (>= 3 vertices)")
    polys = [list(lo), list(hi)]
    for i in range(n):
        j = (i + 1) % n
        polys.append([lo[i], lo[j], hi[j], hi[i]])
    return brush_from_polygons(polys, texture)


def segment_frame(a: Sequence[float], b: Sequence[float]) -> tuple[Frame, float]:
    """Frame running from ``a`` to ``b`` (an axis-aligned segment on the floor) and its length."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    if dx and dy:
        raise ValueError(f"segment {a} -> {b} must be axis-aligned")
    if not (dx or dy):
        raise ValueError("segment has no length")
    facing = ("+x" if dx > 0 else "-x") if dx else ("+y" if dy > 0 else "-y")
    z = a[2] if len(a) > 2 else 0.0
    return Frame((a[0], a[1], z), facing), abs(dx or dy)


def frustum(x: float, y: float, z0: float, z1: float, r0: float, r1: float, texture: TexSpec, sides: int = 8,
            phase: float | None = None, lean: tuple[float, float] = (0, 0)) -> Brush:
    """An upright n-gon with radius r0 at z0 and r1 at z1; ``phase`` is the angle of its first corner (default: a flat
    side to +x), ``lean`` moves its top."""
    turns = [math.radians((180 / sides if phase is None else phase) + 360 * i / sides) for i in range(sides)]
    return solid_between([(x + r0 * math.cos(a), y + r0 * math.sin(a), z0) for a in turns],
                         [(x + lean[0] + r1 * math.cos(a), y + lean[1] + r1 * math.sin(a), z1) for a in turns], texture)


def block(mins: Sequence[float], maxs: Sequence[float], texture: TexSpec) -> Prefab:
    return Prefab(detail=[box(mins, maxs, texture)])


def slab(mins: Sequence[float], maxs: Sequence[float], texture: TexSpec) -> Prefab:
    """One structural box: what players stand on or hide behind."""
    return Prefab(world=[box(mins, maxs, texture)])
