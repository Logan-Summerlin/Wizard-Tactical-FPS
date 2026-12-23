"""Negative-space level building: describe the air, get sealed solid brushes.

Large layouts are easiest to author as the *spaces* players move through:
rooms, corridors, doorways, yards. :class:`NegativeSpace` takes a set of
axis-aligned air boxes inside an envelope and fills everything else in the
envelope with solid, axis-aligned structural brushes. Because every point of
the envelope that is not air is solid, the result cannot leak, and walls
between areas are exactly as thick as the gap the author left between them.

Algorithm
---------
1. Every distinct x, y and z boundary of the envelope and the air boxes
   defines a non-uniform grid; each grid cell is either inside an air box
   (the first box listed that contains it owns it) or solid.
2. Each solid cell face that touches air gets the texture the neighbouring
   air box asks for: its floor texture for faces pointing up, its ceiling
   (or sky) texture for faces pointing down, its wall texture otherwise.
3. Solid cells are merged greedily into boxes (along X, then Y, then Z). A
   merge is accepted only while every side of the merged box still faces at
   most one texture, so texturing stays exact, and a box that touches sky
   never also touches a non-sky surface (qbsp turns a whole brush into sky
   contents if any face is sky).

Faces that touch other solid or the void are removed by qbsp's CSG and
outside fill, so their texture is irrelevant.

Walls in bands
--------------
``wall`` is one texture, or a :class:`Walls`: a base course along the floor,
the field, and a frieze under the ceiling. The bands are flush (nothing to
snag on): the solid is split at the band heights and each band's texture is
shifted so its top edge meets the band's top, whatever the room's height.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Sequence

import numpy as np

from . import textures as tex
from .brushes import box
from .geometry import Brush, Vec3

# Directions in the order used by the per-direction texture arrays.
_DIRS = ((-1, 0, 0), (1, 0, 0), (0, -1, 0), (0, 1, 0), (0, 0, -1), (0, 0, 1))
_SELECTORS = ("-x", "+x", "-y", "+y", "-z", "+z")


#: A band: (texture, height in units). Its texture is one band high.
Band = tuple[str, float]


@dataclass(frozen=True)
class Walls:
    """The wall textures of an air box from the floor up: an optional base
    course, the field, an optional frieze under the ceiling."""

    field: str
    base: Band | None = None
    frieze: Band | None = None

    def spans(self, z0: float, z1: float) -> list[tuple[float, float, str, bool]]:
        """``(bottom, top, texture, is_band)`` for a wall from z0 to z1. A room too low
        for a field of at least 64 between its bands drops the frieze, then the base."""
        base, frieze = self.base, self.frieze
        room = z1 - z0 - 64
        if frieze and room < frieze[1] + (base[1] if base else 0):
            frieze = None
        if base and room < base[1]:
            base = None
        lo = z0 + (base[1] if base else 0)
        hi = z1 - (frieze[1] if frieze else 0)
        out = [(z0, lo, base[0], True)] if base else []
        out.append((lo, hi, self.field, False))
        if frieze:
            out.append((hi, z1, frieze[0], True))
        return out


@dataclass
class AirBox:
    """An empty region of the level and the textures of its boundaries."""

    name: str
    mins: Vec3
    maxs: Vec3
    floor: str = "gb_floor"
    wall: str | Walls = "gb_wall"
    ceil: str = "gb_ceil"
    sky: bool = False

    def __post_init__(self) -> None:
        if not all(self.maxs[i] > self.mins[i] for i in range(3)):
            raise ValueError(f"air box '{self.name}' has no volume: {self.mins} {self.maxs}")

    def contains(self, p: Sequence[float]) -> bool:
        return all(self.mins[i] <= p[i] <= self.maxs[i] for i in range(3))

    def wall_spans(self) -> list[tuple[float, float, str, bool]]:
        """The wall bands of this box (see :meth:`Walls.spans`)."""
        walls = self.wall if isinstance(self.wall, Walls) else Walls(self.wall)
        return walls.spans(self.mins[2], self.maxs[2])


class NegativeSpace:
    """Collects air boxes and produces the solid brushes around them."""

    def __init__(self, env_mins: Vec3, env_maxs: Vec3, sky_texture: str = "sky_dusk",
                 filler: str = "gb_wall") -> None:
        self.env_mins = env_mins
        self.env_maxs = env_maxs
        self.sky_texture = sky_texture
        self.filler = filler
        self.air: list[AirBox] = []

    def add(self, name: str, mins: Vec3, maxs: Vec3, *, floor: str = "gb_floor",
            wall: str | Walls = "gb_wall", ceil: str = "gb_ceil", sky: bool = False) -> AirBox:
        a = AirBox(name, tuple(mins), tuple(maxs), floor, wall, ceil, sky)
        for i in range(3):
            if not (self.env_mins[i] < a.mins[i] and a.maxs[i] < self.env_maxs[i]):
                raise ValueError(f"air box '{name}' must lie strictly inside the envelope")
        if any(a.name == b.name for b in self.air):
            raise ValueError(f"duplicate air box name '{name}'")
        self.air.append(a)
        return a

    def get(self, name: str) -> AirBox:
        for a in self.air:
            if a.name == name:
                return a
        raise KeyError(name)

    def adjacency(self) -> set[frozenset[str]]:
        """Pairs of air boxes that are connected: they overlap, or touch
        across a face with a positive contact area (an opening)."""
        pairs: set[frozenset[str]] = set()
        for i, a in enumerate(self.air):
            for b in self.air[i + 1:]:
                overlap = [min(a.maxs[k], b.maxs[k]) - max(a.mins[k], b.mins[k]) for k in range(3)]
                if any(o < 0 for o in overlap):
                    continue
                if sum(1 for o in overlap if o > 0) >= 2:
                    pairs.add(frozenset((a.name, b.name)))
        return pairs

    def check_connections(self, expected: Sequence[tuple[str, str]]) -> None:
        """Raise ValueError unless the openings between air boxes are exactly
        ``expected`` (pairs of names; nested boxes such as site markers
        included). Guards against accidental holes between rooms."""
        want = {frozenset(p) for p in expected}
        got = self.adjacency()
        missing = sorted(tuple(sorted(p)) for p in want - got)
        extra = sorted(tuple(sorted(p)) for p in got - want)
        if missing or extra:
            raise ValueError(f"air box connections differ from the plan: missing {missing}, unexpected {extra}")

    # ------------------------------------------------------------------
    def build(self) -> list[Brush]:
        xs = sorted({self.env_mins[0], self.env_maxs[0], *(v for a in self.air for v in (a.mins[0], a.maxs[0]))})
        ys = sorted({self.env_mins[1], self.env_maxs[1], *(v for a in self.air for v in (a.mins[1], a.maxs[1]))})
        zs = sorted({self.env_mins[2], self.env_maxs[2],
                     *(v for a in self.air for lo, hi, _, _ in a.wall_spans() for v in (lo, hi))})
        nx, ny, nz = len(xs) - 1, len(ys) - 1, len(zs) - 1
        xi = {v: i for i, v in enumerate(xs)}
        yi = {v: i for i, v in enumerate(ys)}
        zi = {v: i for i, v in enumerate(zs)}

        owner = np.full((nx, ny, nz), -1, dtype=np.int32)
        # Assign in reverse so the first listed box wins where boxes overlap.
        for idx in range(len(self.air) - 1, -1, -1):
            a = self.air[idx]
            owner[xi[a.mins[0]]:xi[a.maxs[0]], yi[a.mins[1]]:yi[a.maxs[1]], zi[a.mins[2]]:zi[a.maxs[2]]] = idx
        solid = owner < 0

        # Face ids: 0 = no air neighbour; else a (texture, vertical offset) of `faces`.
        faces: list[tuple[str, float] | None] = [None]
        ids: dict[tuple[str, float], int] = {}

        def tid(name: str, v_offset: float = 0.0) -> int:
            key = (name, v_offset)
            if key not in ids:
                tex.validate_name(name)
                ids[key] = len(faces)
                faces.append(key)
            return ids[key]

        floor_id = np.array([tid(a.floor) for a in self.air] or [0], dtype=np.int32)
        wall_id = np.zeros((max(1, len(self.air)), nz), dtype=np.int32)      # per box and layer: walls have bands
        for i, a in enumerate(self.air):
            for lo, hi, name, is_band in a.wall_spans():
                wall_id[i, zi[lo]:zi[hi]] = tid(name, hi % tex.texture_size(name)[1] if is_band else 0.0)
        ceil_id = np.array([tid(self.sky_texture if a.sky else a.ceil) for a in self.air] or [0], dtype=np.int32)
        sky_ids = {i for (name, _), i in ids.items() if tex.is_sky(name)}

        face_tex = np.zeros((6, nx, ny, nz), dtype=np.int32)
        for d, (dx, dy, dz) in enumerate(_DIRS):
            nb = np.full((nx, ny, nz), -1, dtype=np.int32)
            src = owner[max(dx, 0):nx + min(dx, 0), max(dy, 0):ny + min(dy, 0), max(dz, 0):nz + min(dz, 0)]
            nb[max(-dx, 0):nx - max(dx, 0), max(-dy, 0):ny - max(dy, 0), max(-dz, 0):nz - max(dz, 0)] = src
            has_air = nb >= 0
            who = np.maximum(nb, 0)
            if dz == 1:      # solid below air: the air's floor
                t = floor_id[who]
            elif dz == -1:   # solid above air: the air's ceiling or sky
                t = ceil_id[who]
            else:
                t = wall_id[who, np.arange(nz)]
            t = np.where(has_air, t, 0)
            face_tex[d] = np.where(solid, t, 0)

        visited = np.zeros_like(solid)

        def region_free(i0: int, i1: int, j0: int, j1: int, k0: int, k1: int) -> bool:
            return bool(solid[i0:i1, j0:j1, k0:k1].all() and not visited[i0:i1, j0:j1, k0:k1].any())

        def boundary(i0: int, i1: int, j0: int, j1: int, k0: int, k1: int) -> list[int] | None:
            """Per-direction texture id of a candidate box (0 = none), or None
            if a side would face two different textures or mix sky/non-sky."""
            sides = (
                face_tex[0, i0, j0:j1, k0:k1], face_tex[1, i1 - 1, j0:j1, k0:k1],
                face_tex[2, i0:i1, j0, k0:k1], face_tex[3, i0:i1, j1 - 1, k0:k1],
                face_tex[4, i0:i1, j0:j1, k0], face_tex[5, i0:i1, j0:j1, k1 - 1],
            )
            out: list[int] = []
            for s in sides:
                u = np.unique(s)
                u = u[u != 0]
                if len(u) > 1:
                    return None
                out.append(int(u[0]) if len(u) else 0)
            used = [t for t in out if t]
            if any(t in sky_ids for t in used) and not all(t in sky_ids for t in used):
                return None
            return out

        brushes: list[Brush] = []
        for k in range(nz):
            for j in range(ny):
                for i in range(nx):
                    if not solid[i, j, k] or visited[i, j, k]:
                        continue
                    i1, j1, k1 = i + 1, j + 1, k + 1
                    sides = boundary(i, i1, j, j1, k, k1)
                    if sides is None:
                        raise ValueError(f"solid cell at {xs[i]},{ys[j]},{zs[k]} touches sky and a wall; "
                                         "keep every sky-topped air box at the same top height")
                    while i1 < nx and region_free(i1, i1 + 1, j, j1, k, k1):
                        cand = boundary(i, i1 + 1, j, j1, k, k1)
                        if cand is None:
                            break
                        sides, i1 = cand, i1 + 1
                    while j1 < ny and region_free(i, i1, j1, j1 + 1, k, k1):
                        cand = boundary(i, i1, j, j1 + 1, k, k1)
                        if cand is None:
                            break
                        sides, j1 = cand, j1 + 1
                    while k1 < nz and region_free(i, i1, j, j1, k1, k1 + 1):
                        cand = boundary(i, i1, j, j1, k, k1 + 1)
                        if cand is None:
                            break
                        sides, k1 = cand, k1 + 1
                    visited[i:i1, j:j1, k:k1] = True
                    brushes.append(self._make_box((xs[i], ys[j], zs[k]), (xs[i1], ys[j1], zs[k1]), sides, faces,
                                                  sky_ids))
        return brushes

    def _make_box(self, mins: Vec3, maxs: Vec3, sides: list[int], faces: list[tuple[str, float] | None],
                  sky_ids: set[int]) -> Brush:
        used = [t for t in sides if t]
        if any(t in sky_ids for t in used):
            fill = self.sky_texture
        elif used:
            fill = faces[max(set(used), key=used.count)][0]
        else:
            fill = self.filler
        spec = {sel: (faces[t][0] if t else fill) for sel, t in zip(_SELECTORS, sides)}
        offsets = {sel: (0.0, faces[t][1]) for sel, t in zip(_SELECTORS, sides) if t and faces[t][1]}
        return box(mins, maxs, spec, offsets or None)
