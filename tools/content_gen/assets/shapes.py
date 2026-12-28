"""Curved shapes for the models drawn in ink: tubes along splines, locks of hair, sheets of cloth, balls, gems, boxes,
each with its skin, its level of detail and the thickness of its ink line. Characters (characters/kit.py) and the
objects they hold (viewmodels/sculpt.py) are built from them."""

import math
from contextlib import contextmanager

import numpy as np

from .mesh import MeshBuilder, Rim, Ring, _ortho_frame, spline

SMOOTH = (3, 1, 1)                    # spline samples per segment of a curved part, by LOD


def smooth_rings(rings: list, steps: int) -> list:
    """The rings of a tube with splined ones between them: centres, radii and v on a curve, the skin blended."""
    if steps <= 1 or len(rings) < 3:
        return rings
    rows = spline([(*r.center, r.rs, r.rf, r.v) for r in rings], steps)
    out = []
    for k, row in enumerate(rows):
        i, s = min(k // steps, len(rings) - 2), (k % steps) / steps if k < len(rows) - 1 else 1.0
        weights: dict = {}
        for r, share in ((rings[i], 1.0 - s), (rings[i + 1], s)):
            for joint, w in ((r.j0, r.w0), (r.j1, 1.0 - r.w0)):
                weights[joint] = weights.get(joint, 0.0) + w * share
        (j0, w0), (j1, w1) = (sorted(weights.items(), key=lambda kv: (-kv[1], kv[0])) + [(rings[i].j0, 0.0)])[:2]
        out.append(Ring(tuple(row[:3]), max(row[3], 0.0), max(row[4], 0.0), float(row[5]), j0, j1, w0 / (w0 + w1)))
    return out


def _smooth_sheet(points: np.ndarray, closed: bool) -> np.ndarray:
    """A grid of points (rows, columns, 3) at twice the density, on splines; the heights of the last row stay straight
    between its points, so the corners of a hem survive."""
    if points.shape[1] >= 4:
        hem = points[-1, :, 1]
        ends = np.concatenate([hem, hem[:1]]) if closed else hem
        points = np.stack([spline(row, 2, closed) for row in points])
        straight = np.empty(points.shape[1])
        straight[0::2] = hem
        straight[1::2] = (ends[:-1] + ends[1:]) / 2.0
        points[-1, :, 1] = straight
    return spline(points, 2) if len(points) > 2 else points


class Shapes:
    """Adds shapes to a MeshBuilder at one level of detail. A subclass says which joint a name means (`j`)."""

    def __init__(self, mb: MeshBuilder, lod: int):
        self.mb, self.lod = mb, lod
        self._plain: set[int] = set()  # parts without an outline
        self._outline_on = True

    def j(self, name: str) -> int:
        raise NotImplementedError

# ---- skin ----
    def skin(self, name: str, other: str | None = None, w: float = 1.0) -> tuple:
        """Skin weights (j0, j1, w0): all of `name`, or `w` of it and the rest of `other`."""
        if other is None or w >= 1.0:
            return (self.j(name), self.j(name), 1.0)
        if w <= 0.0:
            return (self.j(other), self.j(other), 1.0)
        return (self.j(name), self.j(other), float(w))

    def _skin_of(self, skin, point):
        """Resolves a skin argument: a joint name, a (name, other, w) tuple or a function of the point."""
        if callable(skin):
            skin = skin(np.asarray(point, np.float64))
        if isinstance(skin, str):
            return self.skin(skin)
        if isinstance(skin[0], str):
            return self.skin(*skin)
        return skin

# ---- level of detail ----
    def pick(self, near, medium, far):
        """One of three values by LOD."""
        return (near, medium, far)[self.lod]


    def _sides(self, n: int) -> int:
        return (round(n * 1.25) if n > 4 else n, max(3, round(n * 0.7)), max(3, round(n * 0.4)))[self.lod]

    def _thin(self, items: list) -> list:
        """Fewer rows for the far levels (always the first and the last)."""
        if self.lod == 0 or len(items) <= 3:
            return list(items)
        step = 2 if self.lod == 1 else 3
        keep = list(range(0, len(items) - 1, step)) + [len(items) - 1]
        return [items[i] for i in keep]

    @contextmanager
    def no_outline(self):
        """Parts added inside are left out of the outline shell (thin or glowing things)."""
        before, self._outline_on = self._outline_on, False
        try:
            yield
        finally:
            self._outline_on = before

    def _mark(self, start: int, force_plain: bool = False):
        if force_plain or not self._outline_on:
            self._plain.update(range(start, len(self.mb.parts)))

# ---- shapes ----
    def tube(self, rings: list, sides: int, axis, front, rect: str, upto: int = 2, **kw) -> None:
        """MeshBuilder.tube: rings of (centre, radius across, radius toward `front`, v, skin), each made with
        fig.ring; u runs around the tube, 0.5 on the `front` side."""
        if self.lod > upto:
            return
        start = len(self.mb.parts)
        self.mb.tube(self._thin(rings), self._sides(sides), axis, front, rect, 0, **kw)
        self._mark(start)

    def ring(self, centre, rs: float, rf: float, v: float, skin) -> Ring:
        return Ring(tuple(float(c) for c in centre), rs, rf, v, *self._skin_of(skin, centre))

    def sweep(self, path, radii, rect: str, skin, sides: int = 6, up=(0.0, 0.0, 1.0), v=(0.0, 1.0),
              u=(0.0, 1.0), cap_start: bool = True, cap_end: bool = True, upto: int = 2, smooth_angle=60.0,
              line=None) -> None:
        """A tube along a curved path: path is a list of points, radii a list with one per point, or one for the
        whole path: a number or an (across, thick) pair. A radius of 0 closes the tube to a point. Unless its
        smooth_angle asks for facets, the tube bends smoothly through the points near by. line(share of the length)
        gives the thickness of its ink line, 0..1."""
        if self.lod > upto:
            return
        rad = [r if isinstance(r, tuple) else (r, r)
               for r in (radii if isinstance(radii, list) else [radii] * len(path))]
        table = [(*(float(c) for c in p), *r) for p, r in zip(path, rad)]
        table = [table[i] for i in self._thin(list(range(len(table))))]
        if smooth_angle >= 45.0:
            table = spline(table, SMOOTH[self.lod])
        table = np.asarray(table, np.float64)
        self.swept(table[:, :3], np.maximum(table[:, 3:], 0.0), rect, skin, self._sides(sides), up, v, u,
                    (cap_start, cap_end), smooth_angle, line)

    def swept(self, pts, rad, rect, skin, n, up, v, u, caps, smooth_angle, line) -> None:
        """The tube of `sweep` through exactly these points with their (across, thick) radii, at every level of
        detail: for what `sweep` would thin too much, such as a knobbed bone or a closed ring."""
        skins = [self._skin_of(skin, p) for p in pts]
        length = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
        share = length / max(length[-1], 1e-9)
        pos, uvs, jw, lines = [], [], [], []
        front = np.asarray(up, np.float64)
        for i, p in enumerate(pts):
            _, front, side = _ortho_frame(pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)], front)
            for k in range(n + 1):
                th = 2.0 * math.pi * k / n
                pos.append(p - front * math.cos(th) * rad[i][1] + side * math.sin(th) * rad[i][0])
                uvs.append(self.mb._uv(rect, u[0] + (u[1] - u[0]) * k / n, v[0] + (v[1] - v[0]) * share[i]))
                jw.append(skins[i])
                lines.append(line(share[i]) if line else 1.0)
        tris = []
        for i in range(len(pts) - 1):
            for k in range(n):
                a = i * (n + 1) + k
                tris += [(a, a + 1, a + n + 1), (a + 1, a + n + 2, a + n + 1)]
        for end, flip in ((0, True), (len(pts) - 1, False)):
            if not caps[0 if end == 0 else 1] or max(rad[end]) < 1e-3:
                continue
            centre = len(pos)
            pos.append(pts[end])
            uvs.append(self.mb._uv(rect, (u[0] + u[1]) / 2.0, v[0] if end == 0 else v[1]))
            jw.append(skins[end])
            lines.append(lines[end * (n + 1)])
            base = end * (n + 1)
            tris += [((centre, base + k + 1, base + k) if flip else (centre, base + k, base + k + 1)) for k in range(n)]
        start = len(self.mb.parts)
        self.mb.triangles(pos, uvs, tris, jw, smooth_angle=smooth_angle, line=lines)
        self._mark(start)

    def lock(self, path, width: float, thick: float, skin, rect: str = "hair", sides: int = 5, up=(0.0, 0.0, 1.0),
             root: float = 0.6, v=(0.3, 1.0), upto: int = 2) -> None:
        """A lock of hair along a path: a flat tube `width` across and `thick` deep that swells after the root and runs
        out to a point like a brush stroke; its ink line is thin at the root, where the locks lie close."""
        if self.lod > upto:
            return
        pts = [np.asarray(p, np.float64) for p in path]
        pts = spline([pts[i] for i in self._thin(list(range(len(pts))))],
                     ({3: 4, 4: 3}.get(len(pts), 2), 2, 1)[self.lod])
        s = np.linspace(0.0, 1.0, len(pts))
        w = (root + (1.0 - root) * np.sin(math.pi * np.minimum(1.0, s * 2.2) / 2.0)) * (1.0 - s ** 2.2)
        self.swept(pts, np.stack([width * 0.5 * w, thick * 0.5 * w], axis=1), rect, skin, self._sides(sides), up, v,
                    (0.0, 1.0), (True, False), 50.0, lambda t: min(1.0, 0.25 + 2.2 * t) * (1.0 - 0.45 * t * t))

    def grid(self, rows, rect: str, skin, outward=None, back_rect: str | None = None, closed: bool = False,
             smooth_angle: float = 60.0, u=(0.0, 1.0), upto: int = 2, rim: bool = True) -> None:
        """A sheet through a grid of points: rows is [(v, [point, ...]), ...], every row with the same number of
        points; u runs along a row. Near by it bends smoothly through the points; the last row keeps its corners (a
        torn or pointed hem). With a back_rect it is cloth seen from both sides, its edges drawn in ink (rim)."""
        if self.lod > upto:
            return
        rows = self._thin(list(rows))
        points = np.array([[np.asarray(p, np.float64) for p in row] for _, row in rows])
        vs = np.array([[float(v)] for v, _ in rows])
        if self.lod == 0 and smooth_angle >= 45.0:
            points, vs = _smooth_sheet(points, closed), spline(vs, 2 if len(vs) > 2 else 1)
        if closed:
            points = np.concatenate([points, points[:, :1]], axis=1)
        nrow, ncol = points.shape[:2]
        pos = list(points.reshape(-1, 3))
        us = [u[0] + (u[1] - u[0]) * k / (ncol - 1) for k in range(ncol)]
        uvs = [self.mb._uv(rect, uu, float(vv)) for vv in vs[:, 0] for uu in us]
        jw = [self._skin_of(skin, p) for p in pos]
        tris = []
        for r in range(nrow - 1):
            for c in range(ncol - 1):
                a, d = r * ncol + c, (r + 1) * ncol + c
                tris += [(a, d, d + 1), (a, d + 1, a + 1)]
        if outward is not None and self._faces(pos, tris, outward) < 0.0:
            tris = [(a, c, b) for a, b, c in tris]
        start = len(self.mb.parts)
        self.mb.triangles(pos, uvs, tris, jw, smooth_angle)
        self._mark(start)
        if back_rect:
            start = len(self.mb.parts)
            back = [self.mb._uv(back_rect, 1.0 - k / (ncol - 1), float(vv)) for vv in vs[:, 0] for k in range(ncol)]
            self.mb.triangles(pos, back, [(a, c, b) for a, b, c in tris], jw, smooth_angle)
            self._mark(start, force_plain=True)
            if rim and self._outline_on:
                self._rims(points, np.array(jw, object).reshape(nrow, ncol, 3), closed, rect)

    @staticmethod
    def _faces(pos, tris, outward) -> float:
        """Positive when the triangles face away from the point `outward`."""
        p, t, ref = np.array(pos), np.array(tris), np.asarray(outward, np.float64)
        normal = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
        return float((normal * (p[t].mean(axis=1) - ref)).sum())

    def _rims(self, points, jw, closed: bool, rect: str) -> None:
        """Ink along the free edges of a sheet: its first and last row and, unless it closes, its two sides."""
        edges = [(points[0], points[0] - points[1], jw[0]), (points[-1], points[-1] - points[-2], jw[-1])]
        if not closed:
            edges += [(points[:, 0], points[:, 0] - points[:, 1], jw[:, 0]),
                      (points[:, -1], points[:, -1] - points[:, -2], jw[:, -1])]
        for at, out, skins in edges:
            out = out / np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-9)
            self.mb.rims.append(Rim(at, out, [tuple(j) for j in skins], rect))

    def disc(self, centre, r_in: float, r_out: float, rect: str, skin, under: str | None = None, droop: float = 0.0,
             normal=(0.0, 1.0, 0.0), front=(0.0, 0.0, 1.0), squash: float = 1.0, wave=None, sides: int = 14,
             v=(0.0, 1.0), upto: int = 2) -> None:
        """A flat ring (a hat brim, a halo, a ruff): from radius r_in to r_out around `centre`, facing `normal`."""
        if self.lod > upto:
            return
        ax, fr, sd = _ortho_frame(normal, front)
        n = self._sides(sides)
        c = np.asarray(centre, np.float64)
        rows = []
        for r, vv, down in ((r_out, v[0], droop), ((r_in + r_out) / 2.0, (v[0] + v[1]) / 2.0, droop * 0.35),
                            (r_in, v[1], 0.0)):
            points = []
            for k in range(n):
                az = 360.0 * k / n
                a = math.radians(az)
                lift = (wave(az) if wave else 0.0) * (r - r_in) / max(r_out - r_in, 1e-6)
                points.append(c + fr * r * math.cos(a) + sd * r * squash * math.sin(a) + ax * (lift - down))
            rows.append((vv, points))
        self.grid(rows, rect, skin, outward=c - ax * 50.0, back_rect=under, closed=True, smooth_angle=50.0)

    def ball(self, centre, radius, rect: str, skin, sides: int = 8, squash=(1.0, 1.0, 1.0), upto: int = 2) -> None:
        """A sphere (a hair bun, a pompom, an orb, a bead). squash scales it along x, y, z."""
        if self.lod > upto:
            return
        c = np.asarray(centre, np.float64)
        n = self._sides(sides)
        stacks = max(3, n // 2 + 1)
        rows = []
        for i in range(stacks + 1):
            phi = math.pi * i / stacks
            turns = [2 * math.pi * k / n for k in range(n)]
            points = [c + radius * np.array([squash[0] * math.sin(phi) * math.sin(a), squash[1] * math.cos(phi),
                                             squash[2] * math.sin(phi) * math.cos(a)]) for a in turns]
            rows.append((i / stacks, points))
        self.grid(rows, rect, skin, outward=c, closed=True, smooth_angle=80.0)

    def gem(self, centre, radius, rect: str, skin, axis=(0.0, 1.0, 0.0), length: float = 1.6, sides: int = 4,
            upto: int = 1) -> None:
        """A faceted crystal: two pyramids base to base, `length` times as long as wide."""
        c, a = np.asarray(centre, np.float64), np.asarray(axis, np.float64)
        a = a / np.linalg.norm(a)
        self.sweep([c - a * radius * length, c, c + a * radius * length], [0.0, radius, 0.0], rect, skin, sides=sides,
                   up=_ortho_frame(a, (0.0, 0.0, 1.0))[1], upto=upto, smooth_angle=20.0)

    def box(self, centre, half, rect: str, skin, axes=((1, 0, 0), (0, 1, 0), (0, 0, 1)), upto: int = 2) -> None:
        if self.lod > upto:
            return
        start = len(self.mb.parts)
        self.mb.box(centre, half, axes, {"*": rect}, self._skin_of(skin, centre))
        self._mark(start)
