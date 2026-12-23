"""Convex brush geometry for Valve 220 .map files: vectors, faces (outward planes with texture axes), brushes."""

import itertools
import math
from dataclasses import dataclass, field
from typing import Iterable, Mapping, Sequence, Union

from . import textures as tex

Vec3 = tuple[float, float, float]

# Plane/vertex tolerance in world units. Geometry is usually on the integer grid; ramps with irrational slopes are
# written with 6 decimals.
EPSILON = 1e-4


def v_sub(a: Vec3, b: Vec3) -> Vec3:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v_dot(a: Vec3, b: Vec3) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def v_cross(a: Vec3, b: Vec3) -> Vec3:
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def v_len(a: Vec3) -> float:
    return math.sqrt(v_dot(a, a))


def v_norm(a: Vec3) -> Vec3:
    length = v_len(a)
    if length <= 0.0:
        raise ValueError("cannot normalise a zero vector")
    return (a[0] / length, a[1] / length, a[2] / length)


def v_centroid(points: Iterable[Vec3]) -> Vec3:
    pts = list(points)
    n = float(len(pts))
    return (sum(p[0] for p in pts) / n, sum(p[1] for p in pts) / n, sum(p[2] for p in pts) / n)


def clean(x: float) -> float:
    """Snap values that are within 1e-6 of an integer."""
    r = round(x)
    if abs(x - r) < 1e-6:
        x = float(r)
    return 0.0 if x == 0.0 else x


def clean_vec(a: Sequence[float]) -> Vec3:
    return (clean(a[0]), clean(a[1]), clean(a[2]))


# A texture spec is either one name for every face, or a mapping from face selectors to names.
TexSpec = Union[str, Mapping[str, str]]

_AXIS_SELECTORS = {
    (1, 0, 0): "+x", (-1, 0, 0): "-x",
    (0, 1, 0): "+y", (0, -1, 0): "-y",
    (0, 0, 1): "+z", (0, 0, -1): "-z",
}


def resolve_texture(spec: TexSpec, normal: Vec3) -> str:
    """Pick the texture for a face with outward ``normal`` from ``spec``."""
    if isinstance(spec, str):
        return spec
    axial = None
    for axis, sel in _AXIS_SELECTORS.items():
        if v_dot(axis, normal) > 1.0 - 1e-9:
            axial = sel
            break
    candidates: list[str] = []
    if axial is not None:
        candidates.append(axial)
    else:
        candidates.append("slope")
    ax, ay, az = abs(normal[0]), abs(normal[1]), abs(normal[2])
    if az >= max(ax, ay) - 1e-9:
        candidates.append("top" if normal[2] > 0 else "bottom")
    else:
        candidates.append("sides")
    candidates += ["all", "default"]
    for key in candidates:
        if key in spec:
            return spec[key]
    raise KeyError(f"texture spec {dict(spec)} has no entry for a face with normal {normal}")


def world_axes(normal: Vec3) -> tuple[Vec3, Vec3]:
    """World-aligned (paraxial) Valve 220 texture axes for a face normal."""
    ax, ay, az = abs(normal[0]), abs(normal[1]), abs(normal[2])
    if az >= max(ax, ay) - 1e-6:
        return (1.0, 0.0, 0.0), (0.0, -1.0, 0.0)
    if ax >= ay - 1e-6:
        return (0.0, 1.0, 0.0), (0.0, 0.0, -1.0)
    return (1.0, 0.0, 0.0), (0.0, 0.0, -1.0)


@dataclass
class Face:
    """One brush face: plane points, texture and Valve 220 texture axes."""

    points: tuple[Vec3, Vec3, Vec3]
    texture: str
    u_axis: Vec3
    v_axis: Vec3
    u_offset: float = 0.0
    v_offset: float = 0.0
    rotation: float = 0.0
    scale_u: float = 1.0
    scale_v: float = 1.0

    @property
    def normal(self) -> Vec3:
        p0, p1, p2 = self.points
        return v_norm(v_cross(v_sub(p0, p1), v_sub(p2, p1)))

    @property
    def dist(self) -> float:
        return v_dot(self.normal, self.points[1])


@dataclass
class Brush:
    """A convex brush. ``vertices`` are kept for validation and bounds."""

    faces: list[Face]
    vertices: list[Vec3] = field(default_factory=list)

    @property
    def mins(self) -> Vec3:
        return (min(v[0] for v in self.vertices), min(v[1] for v in self.vertices), min(v[2] for v in self.vertices))

    @property
    def maxs(self) -> Vec3:
        return (max(v[0] for v in self.vertices), max(v[1] for v in self.vertices), max(v[2] for v in self.vertices))

    def textures(self) -> set[str]:
        return {f.texture for f in self.faces}

    def validate(self) -> None:
        """Raise ValueError unless the brush is a closed, convex, non-degenerate polyhedron whose faces all point
        outward."""
        if len(self.faces) < 4:
            raise ValueError("a brush needs at least 4 faces")
        if not self.vertices:
            raise ValueError("brush has no vertices")
        centre = v_centroid(self.vertices)
        for f in self.faces:
            tex.validate_name(f.texture)
            n = f.normal
            d = f.dist
            if v_dot(n, centre) - d >= -EPSILON:
                raise ValueError(f"face {f.points} does not point away from the brush centre")
            for v in self.vertices:
                if v_dot(n, v) - d > 1e-3:
                    raise ValueError(f"vertex {v} lies in front of face plane {f.points}: brush is not convex")
        # Every face plane must be distinct.
        planes = {(round(f.normal[0], 6), round(f.normal[1], 6), round(f.normal[2], 6), round(f.dist, 4))
                  for f in self.faces}
        if len(planes) != len(self.faces):
            raise ValueError("brush has duplicate face planes")


def _best_triangle(poly: Sequence[Vec3]) -> tuple[Vec3, Vec3, Vec3]:
    """Three polygon vertices spanning the largest triangle (well-conditioned plane), in polygon order."""
    best = None
    best_area = -1.0
    # Polygons are tiny (<= 32 vertices); exhaustive search is fine.
    for a, b, c in itertools.combinations(range(len(poly)), 3):
        area = v_len(v_cross(v_sub(poly[b], poly[a]), v_sub(poly[c], poly[a])))
        if area > best_area + 1e-9:
            best_area = area
            best = (poly[a], poly[b], poly[c])
    if best is None or best_area < 1e-6:
        raise ValueError(f"degenerate face polygon {poly}")
    return best


def brush_from_polygons(polygons: Sequence[Sequence[Vec3]], spec: TexSpec,
                        offsets: Mapping[str, tuple[float, float]] | None = None) -> Brush:
    """Build a brush from its face polygons (any winding)."""
    polys = [[clean_vec(p) for p in poly] for poly in polygons]
    verts: list[Vec3] = []
    seen: set[Vec3] = set()
    for poly in polys:
        for p in poly:
            if p not in seen:
                seen.add(p)
                verts.append(p)
    centre = v_centroid(verts)
    faces: list[Face] = []
    for poly in polys:
        p0, p1, p2 = _best_triangle(poly)
        n = v_cross(v_sub(p0, p1), v_sub(p2, p1))
        if v_dot(n, v_sub(centre, p1)) > 0.0:  # points inward: swap winding
            p0, p2 = p2, p0
        normal = v_norm(v_cross(v_sub(p0, p1), v_sub(p2, p1)))
        u_axis, v_axis = world_axes(normal)
        uo, vo = 0.0, 0.0
        if offsets:
            try:
                uo, vo = offsets[_selector_for(offsets, normal)]
            except KeyError:
                pass
        faces.append(Face((p0, p1, p2), resolve_texture(spec, normal), u_axis, v_axis, uo, vo))
    brush = Brush(faces, verts)
    brush.validate()
    return brush


def _selector_for(mapping: Mapping[str, object], normal: Vec3) -> str:
    """Return the key of ``mapping`` that resolve_texture would pick."""
    probe = {k: k for k in mapping}
    return resolve_texture(probe, normal)
