"""Dressing whole rooms: where a room's walls are free, and what goes there.

A layout names a room (an air box of its :class:`~mapgen.negspace.NegativeSpace`)
and a :class:`Style`; the openings are found from the neighbouring air, so a
cornice stops at a door and a tapestry never hangs over one::

    HALL = Style(cornice="ef_bronze", shaft="ef_column", ends="ef_bronze", beams="ef_timber")
    dress(ns, "foundry", HALL).place(m)
    P.merge(P.hanging((x, y, z), f, "ef_banner") for x, y, z, f in spots(ns, "foundry", 128, z=112)).place(m)

Everything it places on a wall is above head height (104) or a ghost
(:mod:`mapgen.prefabs.decor`).
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Iterator

from . import prefabs as P
from .negspace import AirBox, NegativeSpace

#: (side of the room the wall is on, direction the wall faces, axis it runs along).
_SIDES = (("-x", "+x", 1), ("+x", "-x", 1), ("-y", "+y", 0), ("+y", "-y", 0))


@dataclass(frozen=True)
class Run:
    """A free stretch of wall: seen from the room it faces ``facing``."""

    side: str
    facing: str
    #: The wall plane's coordinate and the stretch along the wall.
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
    """The stretches of the room's walls that are solid from ``z0`` to
    ``z1`` (world heights): no door, window, alcove or other room there."""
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


def spots(ns: NegativeSpace, room: str, width: float, z: float, height: float = 128, spacing: float = 256,
          sides: str = "", margin: float = 24, skip: tuple[int, ...] = ()) -> Iterator[tuple]:
    """Evenly spaced places for things ``width`` wide and ``height`` tall
    whose bottom is ``z`` above the room's floor: ``(x, y, z, facing)``, one
    or more per free wall stretch. ``sides`` limits the walls ("+x-y"),
    ``skip`` leaves out places by their number (0-based)."""
    r = ns.get(room)
    bottom = r.mins[2] + z
    n = 0
    for run in wall_runs(ns, room, bottom, min(bottom + height, r.maxs[2]), width + 2 * margin):
        if sides and run.side not in sides:
            continue
        count = max(1, int((run.length - width - 2 * margin) // spacing) + 1)
        for i in range(count):
            along = round(run.lo + run.length * (i + 0.5) / count)
            if n not in skip:
                yield (*run.point(along, bottom), run.facing)
            n += 1


@dataclass(frozen=True)
class Style:
    """What :func:`dress` adds to a room. A texture of None leaves the part out."""

    #: Moulding under the ceiling (its texture) and its size.
    cornice: str | None = None
    cornice_size: float = 16
    #: Half pillars on corbels (shaft texture, corbel and capital texture), one per ``shaft_every``.
    shaft: str | None = None
    ends: str | None = None
    shaft_every: float = 256
    shaft_width: float = 32
    #: Ceiling beams across the room's short side.
    beams: str | None = None
    beam_every: float = 192
    beam_size: float = 24


def shaft_places(ns: NegativeSpace, room: str, style: Style) -> list[tuple[Run, float]]:
    """The wall shafts of a room: (run, position along it). Every free wall
    stretch of 160 or more gets one near each end and one per ``shaft_every``."""
    r = ns.get(room)
    out = []
    for run in wall_runs(ns, room, r.mins[2] + P.CLEAR_HEIGHT, r.maxs[2], 160):
        inset = style.shaft_width / 2 + 16
        n = max(1, round((run.length - 2 * inset) / style.shaft_every))
        step = (run.length - 2 * inset) / n
        out += [(run, round(run.lo + inset + i * step)) for i in range(n + 1)]
    return out


def dress(ns: NegativeSpace, room: str, style: Style) -> P.Prefab:
    """The architecture of one room: cornice, wall shafts and ceiling beams.
    A room open to the sky or lower than 176 gets no shafts."""
    r = ns.get(room)
    (x0, y0, z0), (x1, y1, z1) = r.mins, r.maxs
    out = P.Prefab()
    if style.shaft and not r.sky and z1 - z0 >= 176:
        drop = style.cornice_size if style.cornice else 0
        for run, along in shaft_places(ns, room, style):
            out += P.wall_shaft(run.point(along, z0), run.facing, z1 - z0 - drop, style.shaft_width,
                                texture=style.shaft, ends=style.ends)
    if style.cornice:
        for run in wall_runs(ns, room, z1 - style.cornice_size, z1):
            out += P.cornice(run.point(run.lo, z1), run.point(run.hi, z1), run.facing, style.cornice,
                             style.cornice_size)
    if style.beams and not r.sky:
        across = "x" if x1 - x0 <= y1 - y0 else "y"
        out += P.beams(r.mins, r.maxs, across, style.beam_every, style.beam_size, style.beam_size,
                       style.beams, corbels=False)
    return out


__all__ = ["Run", "Style", "dress", "shaft_places", "spots", "wall_runs"]
