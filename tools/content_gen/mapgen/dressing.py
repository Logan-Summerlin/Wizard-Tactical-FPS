"""Dressing whole rooms: where a room's walls are free, and what goes there."""

from dataclasses import dataclass
from typing import Iterable

from . import lighting as L, prefabs as P
from .negspace import AirBox, NegativeSpace

# (side of the room the wall is on, direction the wall faces, axis it runs along).
_SIDES = (("-x", "+x", 1), ("+x", "-x", 1), ("-y", "+y", 0), ("+y", "-y", 0))


@dataclass(frozen=True)
class Run:
    """A free stretch of wall: seen from the room it faces ``facing``."""

    side: str
    facing: str
    # The wall plane's coordinate and the stretch along the wall.
    plane: float
    lo: float
    hi: float

    @property
    def length(self) -> float:
        return self.hi - self.lo

    def point(self, along: float, z: float) -> tuple[float, float, float]:
        """World point on the wall face at ``along`` and height ``z``."""
        return (self.plane, along, z) if self.side in ("-x", "+x") else (along, self.plane, z)


def _cut(spans: list[tuple[float, float]], lo: float, hi: float) -> list[tuple[float, float]]:
    out = []
    for a, b in spans:
        if hi <= a or lo >= b:
            out.append((a, b))
            continue
        if lo > a:
            out.append((a, lo))
        if hi < b:
            out.append((hi, b))
    return out


def wall_runs(ns: NegativeSpace, room: str, z0: float, z1: float, min_length: float = 32) -> list[Run]:
    """The stretches of the room's walls that are solid from ``z0`` to ``z1`` (world heights)."""
    r = ns.get(room)
    out = []
    for side, facing, axis in _SIDES:
        k = 1 - axis
        plane = r.mins[k] if side[0] == "-" else r.maxs[k]
        spans = [(r.mins[axis], r.maxs[axis])]
        for a in ns.air:
            if a.name != room and _opens(a, k, plane, side[0] == "-", z0, z1):
                spans = _cut(spans, a.mins[axis], a.maxs[axis])
        out += [Run(side, facing, plane, lo, hi) for lo, hi in spans if hi - lo >= min_length]
    return out


def _opens(a: AirBox, k: int, plane: float, low_side: bool, z0: float, z1: float) -> bool:
    """Whether air box ``a`` lies behind the wall plane at heights z0..z1."""
    behind = a.mins[k] < plane <= a.maxs[k] if low_side else a.mins[k] <= plane < a.maxs[k]
    return behind and a.mins[2] < z1 and a.maxs[2] > z0


@dataclass(frozen=True)
class Style:
    """What `dress` adds to a room. A texture of None leaves the part out."""

    # Moulding under the ceiling (its texture) and its size.
    cornice: str | None = None
    cornice_size: float = 16
    # Pilasters (shaft texture, foot and capital texture), one per ``bay``, up to the ceiling or ``top`` (a yard whose
    # walls end below its sky).
    pilaster: str | None = None
    ends: str | None = None
    bay: float = 256
    pilaster_width: float = 32
    top: float | None = None
    # Ceiling beams across the room's short side.
    beams: str | None = None
    beam_every: float = 192
    beam_size: float = 24
    # A strip of another floor along the walls.
    border: str | None = None
    border_width: float = 24


def bays(ns: NegativeSpace, room: str, style: Style) -> list[tuple[Run, float]]:
    """The pilasters of a room: (run, position along it). They part its longer stretches of wall into bays; corners and
    door frames need none."""
    r = ns.get(room)
    out = []
    for run in wall_runs(ns, room, r.mins[2], r.maxs[2], style.bay * 1.25):
        n = max(2, round(run.length / style.bay))
        out += [(run, round(run.lo + run.length * i / n)) for i in range(1, n)]
    return out


def dress(ns: NegativeSpace, room: str, style: Style) -> P.Prefab:
    """The architecture of one room: pilasters, cornice, ceiling beams and a border in the floor. Only the beams are
    solid, and they lie under the ceiling."""
    r = ns.get(room)
    (x0, y0, z0), (x1, y1, z1) = r.mins, r.maxs
    out = P.Prefab()
    if style.pilaster:
        drop = style.cornice_size if style.cornice else 0
        high = (style.top or z1) - z0 - drop
        for run, along in bays(ns, room, style):
            out += P.pilaster(run.point(along, z0), run.facing, high, style.pilaster_width, style.pilaster,
                              style.ends)
    if style.cornice:
        for run in wall_runs(ns, room, z1 - style.cornice_size, z1):
            out += P.cornice(run.point(run.lo, z1), run.point(run.hi, z1), run.facing, style.cornice,
                             style.cornice_size)
    if style.border:
        for run in wall_runs(ns, room, z0, z0 + 8):
            f, sign = P.Frame(run.point((run.lo + run.hi) / 2, z0), run.facing), run.length / 2
            out.ghost.append(f.box(0, style.border_width, -sign, sign, 0, 0.5 if run.side[1] == "x" else 0.75,
                                   style.border))
    if style.beams and not r.sky:
        across = "x" if x1 - x0 <= y1 - y0 else "y"
        out += P.beams(r.mins, r.maxs, across, style.beam_every, style.beam_size, style.beam_size,
                       style.beams, corbels=False)
    return out


# A row of a map's table of fires: the point on the wall under the coals, the way it faces, a great one or not.
Fire = tuple[tuple[float, float, float], str, bool]


def fires(table: Iterable[Fire], recipe: L.Recipe, colour: tuple[int, int, int]) -> P.Prefab:
    """The wall torches of one colour: amber leads to Nexus A, blue (witch fire) to Nexus B."""
    return P.merge(P.wall_torch(at, facing, recipe, colour, great) for at, facing, great in table)


def passage(ns: NegativeSpace, name: str, axis: str, wall: str, trim: str, kind: str = "flat") -> P.Prefab:
    """Arches and frames at both mouths of the passage ``name`` one walks through along ``axis``; one through a wall up
    to 96 thick is a single doorway."""
    a = ns.get(name)
    k = "xy".index(axis)
    middle, depth = [(a.mins[i] + a.maxs[i]) / 2 for i in (0, 1)], a.maxs[k] - a.mins[k]
    size = a.maxs[1 - k] - a.mins[1 - k], a.maxs[2] - a.mins[2]
    ends = [(middle[k], depth)] if depth <= 96 else [(a.mins[k] + 12, 24), (a.maxs[k] - 12, 24)]
    out = P.Prefab()
    for at, thick in ends:
        middle[k] = at
        out += P.doorway((*middle, a.mins[2]), "yx"[k], *size, thick, wall, trim, kind)
    return out


__all__ = ["Fire", "Run", "Style", "bays", "dress", "fires", "passage", "wall_runs"]
