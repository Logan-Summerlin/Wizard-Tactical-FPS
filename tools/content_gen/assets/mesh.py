"""Mesh building blocks: elliptical tubes with per-ring skin weights, caps, boxes, cloth sheets and free triangles,
UV-mapped into atlas rects. Normals are computed with an auto-smooth angle per part."""

import dataclasses
import math
from dataclasses import dataclass, field

import numpy as np

from . import layout as L


@dataclass
class Ring:
    center: tuple
    rs: float            # radius along the tube's side axis
    rf: float            # radius along the tube's front axis
    v: float             # texture v inside the part's rect (0 top .. 1 bottom)
    j0: int = 0          # skin joint (index into the skin's joint list)
    j1: int = 0
    w0: float = 1.0      # weight of j0; j1 gets 1 - w0
    keep: int = 2        # highest LOD index that still uses this ring


@dataclass
class Mesh:
    positions: np.ndarray
    normals: np.ndarray
    uvs: np.ndarray
    indices: np.ndarray
    joints: np.ndarray | None = None
    weights: np.ndarray | None = None
    line: np.ndarray | None = None       # per vertex, while a model is built: share of the ink line's thickness
    outline: np.ndarray | None = None    # per vertex of a model with an ink shell (`ink`): 0 = surface, else the share

    @property
    def triangle_count(self) -> int:
        return len(self.indices) // 3


@dataclass
class _Part:
    pos: list = field(default_factory=list)
    uv: list = field(default_factory=list)
    jw: list = field(default_factory=list)  # (j0, j1, w0)
    tris: list = field(default_factory=list)
    smooth_angle: float = 60.0
    line: list | None = None              # share of the ink line's thickness per vertex (None: 1 everywhere)


@dataclass
class Rim:
    """The inked edge of a sheet of cloth: points along it, the ways out of the sheet, their skins, the ink's rect."""
    points: np.ndarray
    out: np.ndarray
    jw: list
    rect: str


def _ortho_frame(axis, front_hint):
    a = np.asarray(axis, np.float64)
    a = a / np.linalg.norm(a)
    f = np.asarray(front_hint, np.float64)
    f = f - a * float(f @ a)
    if np.linalg.norm(f) < 1e-6:
        f = np.cross(a, (1.0, 0.0, 0.0))
        if np.linalg.norm(f) < 1e-6:
            f = np.cross(a, (0.0, 1.0, 0.0))
    f = f / np.linalg.norm(f)
    s = np.cross(f, a)
    return a, f, s / np.linalg.norm(s)


class MeshBuilder:
    def __init__(self, atlas_size: int, rects: dict, skinned: bool = True):
        self.atlas_size = atlas_size
        self.rects = rects
        self.skinned = skinned
        self.parts: list[_Part] = []
        self.rims: list[Rim] = []

    def _uv(self, rect_name, u, v):
        return L.uv_in(self.rects[rect_name], self.atlas_size, u, v)

    def tube(self, rings: list[Ring], sides: int, axis, front, rect: str, lod: int = 0, cap_start: str | None = None,
             cap_end: str | None = None, phase: float = 0.0, smooth_angle: float = 60.0, bulge_start: float = 0.0,
             bulge_end: float = 0.0, u_range=(0.0, 1.0)):
        """Elliptical tube through ring centres. Triangles are counter-clockwise seen from outside."""
        rings = [r for r in rings if r.keep >= lod]
        if len(rings) < 2:
            return
        ax, fr, sd = _ortho_frame(axis, front)
        part = _Part(smooth_angle=smooth_angle)
        nrow = sides + 1
        for r in rings:
            c = np.asarray(r.center, np.float64)
            for j in range(nrow):
                th = phase + 2.0 * math.pi * j / sides
                p = c + fr * (-math.cos(th)) * r.rf + sd * math.sin(th) * r.rs
                part.pos.append(p)
                u = u_range[0] + (u_range[1] - u_range[0]) * j / sides
                part.uv.append(self._uv(rect, u, r.v))
                part.jw.append((r.j0, r.j1, r.w0))
        for i in range(len(rings) - 1):
            for j in range(sides):
                a = i * nrow + j
                b = a + 1
                c_ = a + nrow + 1
                d = a + nrow
                part.tris.append((a, b, d))
                part.tris.append((b, c_, d))
        self.parts.append(part)
        if cap_start:
            self._cap(rings[0], sides, ax, fr, sd, phase, cap_start, start=True, bulge=bulge_start)
        if cap_end:
            self._cap(rings[-1], sides, ax, fr, sd, phase, cap_end, start=False, bulge=bulge_end)

    def _cap(self, ring, sides, ax, fr, sd, phase, rect, start, bulge):
        part = _Part(smooth_angle=50.0)
        c = np.asarray(ring.center, np.float64)
        centre = c + ax * (-bulge if start else bulge)
        part.pos.append(centre)
        part.uv.append(self._uv(rect, 0.5, 0.5))
        part.jw.append((ring.j0, ring.j1, ring.w0))
        for j in range(sides):
            th = phase + 2.0 * math.pi * j / sides
            p = c + fr * (-math.cos(th)) * ring.rf + sd * math.sin(th) * ring.rs
            part.pos.append(p)
            part.uv.append(self._uv(rect, 0.5 + 0.45 * math.sin(th), 0.5 - 0.45 * math.cos(th)))
            part.jw.append((ring.j0, ring.j1, ring.w0))
        for j in range(sides):
            a = 1 + j
            b = 1 + (j + 1) % sides
            part.tris.append((0, b, a) if start else (0, a, b))
        self.parts.append(part)

    def box(self, center, half, axes=((1, 0, 0), (0, 1, 0), (0, 0, 1)), rects=None,
            joint=(0, 0, 1.0), smooth_angle=30.0):
        """Oriented box. rects: dict face -> rect name for faces '+x','-x','+y','-y','+z','-z'."""
        c = np.asarray(center, np.float64)
        ex, ey, ez = (np.asarray(a, np.float64) / np.linalg.norm(a) for a in axes)
        hx, hy, hz = half
        faces = {
            "+x": (ex * hx, -ez * hz, ey * hy), "-x": (-ex * hx, ez * hz, ey * hy),
            "+y": (ey * hy, ex * hx, -ez * hz), "-y": (-ey * hy, ex * hx, ez * hz),
            "+z": (ez * hz, ex * hx, ey * hy), "-z": (-ez * hz, -ex * hx, ey * hy),
        }
        part = _Part(smooth_angle=smooth_angle)
        for name, (n, u_ax, v_ax) in faces.items():
            rect = rects.get(name, rects.get("*")) if rects else None
            base = len(part.pos)
            # corners: (-u,-v) (+u,-v) (+u,+v) (-u,+v); image v grows downward
            for su, sv in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                part.pos.append(c + n + u_ax * su + v_ax * sv)
                part.uv.append(self._uv(rect, 0.5 + 0.5 * su, 0.5 - 0.5 * sv))
                part.jw.append(joint)
            part.tris.append((base, base + 1, base + 2))
            part.tris.append((base, base + 2, base + 3))
        self.parts.append(part)

    def sheet(self, rows, rect: str, back_rect: str | None = None, smooth_angle: float = 60.0):
        """Cloth: a grid of quads with skin weights per vertex. rows is [(v, [(position, (j0, j1, w0)), ...]), ...]
        from the top edge down, every row with the same number of points; u runs along a row from 0 to 1."""
        ncol = len(rows[0][1])
        pos, jw, front_uv, back_uv, tris = [], [], [], [], []
        for v, points in rows:
            for j, (p, w) in enumerate(points):
                u = j / (ncol - 1)
                pos.append(p)
                jw.append(w)
                front_uv.append(self._uv(rect, u, v))
                if back_rect:
                    back_uv.append(self._uv(back_rect, 1.0 - u, v))
        for i in range(len(rows) - 1):
            for j in range(ncol - 1):
                a = i * ncol + j
                d = a + ncol
                tris += [(a, d, d + 1), (a, d + 1, a + 1)]
        self.triangles(pos, front_uv, tris, jw, smooth_angle)
        if back_rect:
            self.triangles(pos, back_uv, [(a, c, b) for a, b, c in tris], jw, smooth_angle)

    def triangles(self, positions, uvs, tris, jw, smooth_angle=30.0, line=None):
        part = _Part(smooth_angle=smooth_angle, line=None if line is None else list(line))
        part.pos = [np.asarray(p, np.float64) for p in positions]
        part.uv = list(uvs)
        part.jw = list(jw)
        part.tris = list(tris)
        self.parts.append(part)

    def build(self, scale: float = 1.0) -> Mesh:
        P, N, UV, J, W, I, O = [], [], [], [], [], [], []
        for part in self.parts:
            pos = np.array(part.pos, np.float64)
            tris = np.array(part.tris, np.int64)
            fn = np.cross(pos[tris[:, 1]] - pos[tris[:, 0]], pos[tris[:, 2]] - pos[tris[:, 0]])
            area = np.linalg.norm(fn, axis=1)
            keep = area > 1e-12
            tris, fn, area = tris[keep], fn[keep], area[keep]
            unit = fn / area[:, None]
            key = [tuple(np.round(p, 4)) for p in pos]
            groups: dict = {}
            for t, tri in enumerate(tris):
                for v in tri:
                    groups.setdefault(key[v], []).append(t)
            cos_lim = math.cos(math.radians(part.smooth_angle))
            out_index: dict = {}
            for t, tri in enumerate(tris):
                new_tri = []
                for v in tri:
                    acc = np.zeros(3)
                    for t2 in groups[key[v]]:
                        if float(unit[t2] @ unit[t]) >= cos_lim:
                            acc += fn[t2]
                    n = acc / max(np.linalg.norm(acc), 1e-12)
                    k = (int(v), tuple(np.round(n, 3)))
                    if k not in out_index:
                        out_index[k] = len(P)
                        P.append(pos[v] * scale)
                        N.append(n)
                        UV.append(part.uv[v])
                        O.append(1.0 if part.line is None else part.line[v])
                        j0, j1, w0 = part.jw[v]
                        if w0 <= 0.0:  # all of it on the second joint: one influence
                            j0, w0 = j1, 1.0
                        if w0 >= 1.0 or j0 == j1:
                            J.append((j0, 0, 0, 0))
                            W.append((1.0, 0.0, 0.0, 0.0))
                        else:
                            J.append((j0, j1, 0, 0))
                            W.append((w0, 1.0 - w0, 0.0, 0.0))
                    new_tri.append(out_index[k])
                I.extend(new_tri)
        mesh = Mesh(positions=np.array(P, np.float32), normals=np.array(N, np.float32), uvs=np.array(UV, np.float32),
                    indices=np.array(I, np.uint32))
        if self.skinned:
            mesh.joints = np.array(J, np.uint8)
            w = np.array(W, np.float32)
            w[:, 1] = np.where(w[:, 1] > 0, 1.0 - w[:, 0], 0.0)   # exact sums in float32
            mesh.weights = w
        mesh.line = np.array(O, np.float32)
        return mesh


MIN_LINE = 0.02    # a share of 0 would mark a vertex of the shell as one of the surface


def ink(body: Mesh, builder: MeshBuilder, colour_of, thickness: float = 1.0) -> Mesh:
    """`body` (built from `builder`) with the ink outline: a second, inverted copy of its parts, which the engine
    pushes out by a line's width (gmdl::Vertex::outline). colour_of(part index, part) names the atlas rect that holds a
    part's line colour, or None for a part without a line."""
    hull = MeshBuilder(builder.atlas_size, builder.rects, builder.skinned)
    for i, p in enumerate(builder.parts):
        rect = colour_of(i, p)
        if rect is not None:
            hull.parts.append(dataclasses.replace(p, uv=[builder._uv(rect, 0.5, 0.5)] * len(p.pos)))
    surface = dataclasses.replace(body, outline=np.zeros(len(body.positions), np.float32))
    if not hull.parts or thickness <= 0.0:
        return surface
    shell = _shell(hull.build(), thickness)
    rims = [_rim_mesh(builder, r, thickness) for r in builder.rims]
    out = surface
    for m in [shell, *rims]:
        out = _joined(out, m)
    return out


def _joined(a: Mesh, b: Mesh) -> Mesh:
    def both(x, y):
        return None if x is None else np.concatenate([x, y])
    return Mesh(positions=both(a.positions, b.positions), normals=both(a.normals, b.normals), uvs=both(a.uvs, b.uvs),
                indices=np.concatenate([a.indices, b.indices + len(a.positions)]).astype(np.uint32),
                joints=both(a.joints, b.joints), weights=both(a.weights, b.weights),
                outline=both(a.outline, b.outline))


def _rim_mesh(builder: MeshBuilder, r: Rim, thickness: float) -> Mesh:
    """A strip along a rim that the engine opens to the line's width, seen from both sides."""
    n = len(r.points)
    uv = np.array(builder._uv(r.rect, 0.5, 0.5), np.float32)
    strip = np.array([(k, k + n, k + 1) for k in range(n - 1)] + [(k + 1, k + n, k + n + 1) for k in range(n - 1)])
    joints, weights = np.zeros((2 * n, 4), np.uint8), np.zeros((2 * n, 4), np.float32)
    for k, (j0, j1, w0) in enumerate(list(r.jw) * 2):
        same = w0 >= 1.0 or j0 == j1
        joints[k, :2] = (j0, 0) if same else (j1, 0) if w0 <= 0.0 else (j0, j1)
        weights[k, :2] = (1.0, 0.0) if same or w0 <= 0.0 else (w0, 1.0 - w0)
    share = np.concatenate([np.full(n, MIN_LINE), np.full(n, thickness)])
    return Mesh(positions=np.tile(r.points, (2, 1)).astype(np.float32),
                normals=np.tile(r.out, (2, 1)).astype(np.float32),
                uvs=np.tile(uv, (2 * n, 1)),
                indices=np.concatenate([strip, strip[:, ::-1]]).reshape(-1).astype(np.uint32),
                joints=joints, weights=weights, outline=np.clip(share, MIN_LINE, 1.0).astype(np.float32))


def _shell(h: Mesh, thickness: float) -> Mesh:
    """The parts of `h` turned inside out."""
    # One normal per position, so the shell has no gaps at hard edges.
    _, inverse = np.unique(np.round(h.positions.astype(np.float64), 3), axis=0, return_inverse=True)
    inverse = inverse.reshape(-1)
    total = np.zeros((inverse.max() + 1, 3))
    np.add.at(total, inverse, h.normals.astype(np.float64))
    length = np.linalg.norm(total[inverse], axis=1, keepdims=True)
    normals = np.where(length > 0.3, total[inverse] / np.maximum(length, 1e-9), h.normals).astype(np.float32)
    return dataclasses.replace(h, normals=normals, indices=h.indices.reshape(-1, 3)[:, ::-1].reshape(-1),
                               outline=np.clip(h.line * thickness, MIN_LINE, 1.0))


def spline(points, steps: int, closed: bool = False) -> np.ndarray:
    """A smooth curve through `points` (rows of any width), `steps` samples per segment: Catmull-Rom."""
    p = np.asarray(points, np.float64)
    if steps <= 1 or len(p) < 3:
        return p
    n = len(p)
    if closed:
        ext = np.concatenate([p[-1:], p, p[:2]])
        segments = n
    else:
        ext = np.concatenate([2.0 * p[:1] - p[1:2], p, 2.0 * p[-1:] - p[-2:-1]])
        segments = n - 1
    t = np.arange(steps) / steps
    basis = 0.5 * np.stack([-t + 2 * t ** 2 - t ** 3, 2 - 5 * t ** 2 + 3 * t ** 3, t + 4 * t ** 2 - 3 * t ** 3,
                            -t ** 2 + t ** 3], axis=1)
    out = [basis @ ext[i:i + 4].reshape(4, -1) for i in range(segments)]
    flat = np.concatenate(out + ([] if closed else [p[-1:].reshape(1, -1)]))
    return flat.reshape((-1,) + p.shape[1:])
