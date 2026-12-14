"""Brush construction helpers.

Every helper returns :class:`mapgen.geometry.Brush` objects (or lists of
them) that are validated convex polyhedra with outward-facing planes and
world-aligned texture axes. Texture arguments accept a
:data:`mapgen.geometry.TexSpec` (one name, or a selector mapping such as
``{"top": "gb_floor", "sides": "gb_wall"}``).

Horizontal directions are written as strings: ``'+x'``, ``'-x'``, ``'+y'``,
``'-y'``. Angles are in degrees.
"""

from __future__ import annotations

import math
from dataclasses import dataclass
from typing import Mapping, Sequence

from .geometry import Brush, TexSpec, Vec3, brush_from_polygons, clean

Vec2 = tuple[float, float]

_DIRS: dict[str, tuple[float, float]] = {
    "+x": (1.0, 0.0),
    "-x": (-1.0, 0.0),
    "+y": (0.0, 1.0),
    "-y": (0.0, -1.0),
}


def direction(name: str) -> tuple[float, float]:
    """Unit 2D vector of a horizontal direction name."""
    try:
        return _DIRS[name]
    except KeyError as exc:
        raise ValueError(f"direction must be one of {list(_DIRS)}, got '{name}'") from exc


class _Frame:
    """Local frame for direction-relative shapes.

    ``s`` runs along the direction, ``t`` to its left (counter-clockwise),
    ``z`` up; ``origin`` is the world position of s = t = z = 0.
    """

    def __init__(self, origin: Vec3, dir_name: str) -> None:
        self.origin = origin
        self.d = direction(dir_name)
        self.p = (-self.d[1], self.d[0])

    def world(self, s: float, t: float, z: float) -> Vec3:
        ox, oy, oz = self.origin
        return (clean(ox + s * self.d[0] + t * self.p[0]),
                clean(oy + s * self.d[1] + t * self.p[1]),
                clean(oz + z))


# ---------------------------------------------------------------------------
# Primitive shapes
# ---------------------------------------------------------------------------

def box(mins: Sequence[float], maxs: Sequence[float], texture: TexSpec,
        offsets: Mapping[str, tuple[float, float]] | None = None) -> Brush:
    """Axis-aligned box. ``texture`` may give a texture per face selector."""
    x0, y0, z0 = mins
    x1, y1, z1 = maxs
    if not (x1 > x0 and y1 > y0 and z1 > z0):
        raise ValueError(f"box has no volume: {mins} {maxs}")
    c = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
         (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    polys = [
        [c[0], c[1], c[2], c[3]],  # -z
        [c[4], c[5], c[6], c[7]],  # +z
        [c[0], c[1], c[5], c[4]],  # -y
        [c[3], c[2], c[6], c[7]],  # +y
        [c[0], c[3], c[7], c[4]],  # -x
        [c[1], c[2], c[6], c[5]],  # +x
    ]
    return brush_from_polygons(polys, texture, offsets)


def extrude(profile: Sequence[Vec2], axis: str, lo: float, hi: float, texture: TexSpec) -> Brush:
    """Extrude a convex 2D ``profile`` along world ``axis`` ('x', 'y' or 'z')
    from ``lo`` to ``hi``.

    Profile coordinates are the remaining two axes in order: (y, z) for 'x',
    (x, z) for 'y', (x, y) for 'z'.
    """
    if hi <= lo:
        raise ValueError("extrude needs hi > lo")

    def lift(a: float, b: float, w: float) -> Vec3:
        if axis == "x":
            return (w, a, b)
        if axis == "y":
            return (a, w, b)
        if axis == "z":
            return (a, b, w)
        raise ValueError(f"bad axis '{axis}'")

    n = len(profile)
    if n < 3:
        raise ValueError("profile needs at least 3 points")
    polys = [[lift(a, b, lo) for a, b in profile], [lift(a, b, hi) for a, b in profile]]
    for i in range(n):
        a0, b0 = profile[i]
        a1, b1 = profile[(i + 1) % n]
        polys.append([lift(a0, b0, lo), lift(a1, b1, lo), lift(a1, b1, hi), lift(a0, b0, hi)])
    return brush_from_polygons(polys, texture)


def wedge(mins: Sequence[float], maxs: Sequence[float], rise: str, texture: TexSpec) -> Brush:
    """Wedge filling the box ``mins..maxs`` whose top slopes up toward ``rise``.

    The low edge sits on the bottom face at the side opposite ``rise``; the
    face at the ``rise`` side is vertical and full height.
    """
    x0, y0, z0 = mins
    x1, y1, z1 = maxs
    if rise == "+x":
        return extrude([(x0, z0), (x1, z0), (x1, z1)], "y", y0, y1, texture)
    if rise == "-x":
        return extrude([(x0, z0), (x1, z0), (x0, z1)], "y", y0, y1, texture)
    if rise == "+y":
        return extrude([(y0, z0), (y1, z0), (y1, z1)], "x", x0, x1, texture)
    if rise == "-y":
        return extrude([(y0, z0), (y1, z0), (y0, z1)], "x", x0, x1, texture)
    raise ValueError(f"bad rise direction '{rise}'")


def ramp_run(height: float, angle_deg: float) -> float:
    """Horizontal run of a ramp of ``height`` at ``angle_deg`` from horizontal."""
    return height / math.tan(math.radians(angle_deg))


def ramp(base: Vec3, dir_name: str, width: float, height: float, angle_deg: float,
         texture: TexSpec) -> tuple[Brush, float]:
    """Ramp with an exact slope angle.

    ``base`` is the middle of the ramp's low edge (on the floor). The ramp
    climbs along ``dir_name`` and ends in a vertical face ``height`` units
    tall. Returns ``(brush, run)``; the high end is ``run`` units from
    ``base`` (generally not an integer for 30 or 60 degree slopes).
    """
    if not 0.0 < angle_deg < 90.0:
        raise ValueError("ramp angle must be between 0 and 90 degrees")
    run = ramp_run(height, angle_deg)
    f = _Frame(base, dir_name)
    hw = width / 2.0
    a_l, a_r = f.world(0, hw, 0), f.world(0, -hw, 0)
    b_l, b_r = f.world(run, hw, 0), f.world(run, -hw, 0)
    c_l, c_r = f.world(run, hw, height), f.world(run, -hw, height)
    polys = [
        [a_l, b_l, b_r, a_r],   # bottom
        [a_l, c_l, c_r, a_r],   # slope
        [b_l, c_l, c_r, b_r],   # high vertical end
        [a_l, b_l, c_l],        # left side
        [a_r, b_r, c_r],        # right side
    ]
    return brush_from_polygons(polys, texture), run


def ridge(start: Vec3, dir_name: str, length: float, height: float, angle_deg: float,
          texture: TexSpec) -> Brush:
    """Triangular prism with two slopes of ``angle_deg`` meeting at a ridge
    ``height`` units up (a classic surf ramp).

    ``start`` is the floor-level point under the ridge at its first end; the
    ridge runs ``length`` units along ``dir_name``.
    """
    half = ramp_run(height, angle_deg)
    f = _Frame(start, dir_name)
    l0, r0, t0 = f.world(0, half, 0), f.world(0, -half, 0), f.world(0, 0, height)
    l1, r1, t1 = f.world(length, half, 0), f.world(length, -half, 0), f.world(length, 0, height)
    polys = [
        [l0, l1, r1, r0],  # bottom
        [l0, l1, t1, t0],  # left slope
        [r0, r1, t1, t0],  # right slope
        [l0, r0, t0],      # start cap
        [l1, r1, t1],      # end cap
    ]
    return brush_from_polygons(polys, texture)


def slope_strip(start: Vec3, dir_name: str, length: float, run: float, height: float,
                rise_left: bool, texture: TexSpec) -> Brush:
    """Wedge lying along ``dir_name`` whose slope faces sideways.

    Used for surf corridors: the slope rises across the corridor (to the left
    of ``dir_name`` if ``rise_left``) from ``start`` (floor, low edge) over
    ``run`` units to ``height``.
    """
    f = _Frame(start, dir_name)
    side = 1.0 if rise_left else -1.0
    a0, b0, c0 = f.world(0, 0, 0), f.world(0, side * run, 0), f.world(0, side * run, height)
    a1, b1, c1 = f.world(length, 0, 0), f.world(length, side * run, 0), f.world(length, side * run, height)
    polys = [
        [a0, a1, b1, b0],  # bottom
        [a0, a1, c1, c0],  # slope
        [b0, b1, c1, c0],  # vertical back
        [a0, b0, c0],      # start cap
        [a1, b1, c1],      # end cap
    ]
    return brush_from_polygons(polys, texture)


def stairs(base: Vec3, dir_name: str, width: float, step_height: float, step_depth: float,
           count: int, texture: TexSpec, landing: float = 0.0) -> list[Brush]:
    """Solid staircase of ``count`` steps.

    ``base`` is the middle of the first riser at floor level. Step ``i``
    (0-based) is a box ``(i + 1) * step_height`` tall and ``step_depth`` deep;
    an optional ``landing`` adds a final top-level box of that depth.
    """
    f = _Frame(base, dir_name)
    hw = width / 2.0
    out: list[Brush] = []
    for i in range(count):
        out.append(_frame_box(f, i * step_depth, (i + 1) * step_depth, -hw, hw, 0, (i + 1) * step_height, texture))
    if landing > 0:
        s0 = count * step_depth
        out.append(_frame_box(f, s0, s0 + landing, -hw, hw, 0, count * step_height, texture))
    return out


def _frame_box(f: _Frame, s0: float, s1: float, t0: float, t1: float, z0: float, z1: float,
               texture: TexSpec) -> Brush:
    a = f.world(s0, t0, z0)
    b = f.world(s1, t1, z1)
    mins = (min(a[0], b[0]), min(a[1], b[1]), min(a[2], b[2]))
    maxs = (max(a[0], b[0]), max(a[1], b[1]), max(a[2], b[2]))
    return box(mins, maxs, texture)


def prism(center: Sequence[float], radius: float, sides: int, z0: float, z1: float,
          texture: TexSpec, rotation_deg: float | None = None, snap: float = 1.0) -> Brush:
    """Vertical n-gon pillar.

    By default the polygon is rotated so a flat side faces +X (an axis-aligned
    square for ``sides == 4``). Vertices are snapped to a ``snap`` grid (set
    0 to keep exact positions).
    """
    if sides < 3:
        raise ValueError("a prism needs at least 3 sides")
    if rotation_deg is None:
        rotation_deg = 180.0 / sides
    cx, cy = center[0], center[1]
    pts: list[Vec2] = []
    for i in range(sides):
        a = math.radians(rotation_deg + 360.0 * i / sides)
        x = cx + radius * math.cos(a)
        y = cy + radius * math.sin(a)
        if snap > 0:
            x = round(x / snap) * snap
            y = round(y / snap) * snap
        pts.append((clean(x), clean(y)))
    return extrude(pts, "z", z0, z1, texture)


# ---------------------------------------------------------------------------
# Rooms
# ---------------------------------------------------------------------------

@dataclass(frozen=True)
class Opening:
    """A rectangular hole in one wall of a :func:`hollow_room`.

    ``wall`` names the wall by its outward side ('+x', '-x', '+y', '-y');
    ``center`` is the world coordinate along the wall (y for x walls, x for
    y walls); ``bottom`` is measured from the room floor.
    """

    wall: str
    center: float
    width: float
    height: float
    bottom: float = 0.0


def hollow_room(mins: Sequence[float], maxs: Sequence[float], thickness: float,
                floor: TexSpec, walls: TexSpec, ceiling: TexSpec,
                openings: Sequence[Opening] = ()) -> list[Brush]:
    """Sealed box room whose *interior* is exactly ``mins..maxs``.

    Floor and ceiling slabs and the four walls are built outside the interior
    with the given ``thickness``. Doorways and windows are made by splitting
    the wall into boxes around each :class:`Opening` (no CSG subtraction).
    """
    x0, y0, z0 = mins
    x1, y1, z1 = maxs
    t = thickness
    out = [
        box((x0 - t, y0 - t, z0 - t), (x1 + t, y1 + t, z0), floor),
        box((x0 - t, y0 - t, z1), (x1 + t, y1 + t, z1 + t), ceiling),
    ]
    # X walls include the corners; Y walls fit between them.
    wall_defs = {
        "-x": ("y", (x0 - t, x0), (y0 - t, y1 + t)),
        "+x": ("y", (x1, x1 + t), (y0 - t, y1 + t)),
        "-y": ("x", (y0 - t, y0), (x0, x1)),
        "+y": ("x", (y1, y1 + t), (x0, x1)),
    }
    for wall, (along, (n0, n1), (lo, hi)) in wall_defs.items():
        holes = sorted((o for o in openings if o.wall == wall), key=lambda o: o.center)
        out += _wall_segments(along, n0, n1, lo, hi, z0, z1, holes, walls)
    unknown = {o.wall for o in openings} - set(wall_defs)
    if unknown:
        raise ValueError(f"unknown wall names in openings: {unknown}")
    return out


def _wall_segments(along: str, n0: float, n1: float, lo: float, hi: float, z0: float, z1: float,
                   holes: Sequence[Opening], texture: TexSpec) -> list[Brush]:
    def wall_box(a0: float, a1: float, b0: float, b1: float) -> Brush:
        if along == "y":
            return box((n0, a0, b0), (n1, a1, b1), texture)
        return box((a0, n0, b0), (a1, n1, b1), texture)

    out: list[Brush] = []
    cur = lo
    for h in holes:
        s, e = h.center - h.width / 2.0, h.center + h.width / 2.0
        bottom, top = z0 + h.bottom, z0 + h.bottom + h.height
        if s < cur - 1e-6 or e > hi + 1e-6 or top > z1 + 1e-6:
            raise ValueError(f"opening {h} overlaps another opening or leaves the wall")
        if s > cur:
            out.append(wall_box(cur, s, z0, z1))
        if bottom > z0:
            out.append(wall_box(s, e, z0, bottom))
        if top < z1:
            out.append(wall_box(s, e, top, z1))
        cur = e
    if cur < hi:
        out.append(wall_box(cur, hi, z0, z1))
    return out
