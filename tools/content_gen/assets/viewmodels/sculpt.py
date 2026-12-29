"""The modelling tools of the held objects: turned, bent, forged and cut shapes placed on the frame of the grip. An
item's `build(s)` adds its object to a `Sculpt` `s`; the same call makes the first-person model (level of detail 0)
and the one a third-person character holds."""

import math

import numpy as np

from .. import quat as Q
from ..mesh import MeshBuilder, _ortho_frame
from ..shapes import Shapes, spline

CRISP = 32.0     # smoothing angle of forged edges and cut stones
SOFT = 65.0      # ... of turned and cast parts


class Sculpt(Shapes):
    """The object of one item at a level of detail. Distances are inches from the grip point along the grip axis
    (+ toward the tip); azimuths are degrees round it (0 = up, 90 = the screen's right as the item is held)."""

    def __init__(self, mb: MeshBuilder, rig, lod: int = 0):
        super().__init__(mb, lod)
        self.rig = rig

    def j(self, name: str) -> int:
        return self.rig.j(name)

    # ---- places ----
    def at(self, along: float, out: float = 0.0, az: float = 0.0) -> np.ndarray:
        """The point `along` the grip axis and `out` from it at azimuth `az`."""
        return self.rig.G + self.rig.d * along + self.radial(az) * out

    def radial(self, az: float) -> np.ndarray:
        a = math.radians(az)
        return self.rig.up * math.cos(a) + self.rig.side * math.sin(a)

    # ---- shapes ----
    def lathe(self, profile, rect: str, joint="staff", sides: int = 24, base=None, axis=None, v=(1.0, 0.0),
              smooth: float = SOFT, caps=(None, None), squash: float = 1.0, turns: float = 0.0, upto: int = 2) -> None:
        """A turned part: profile = [(distance along the axis, radius), ...]; v runs from the first to the last. The
        axis is the grip's unless given with its base point; squash flattens it across the screen. turns twists the
        texture round it (a spiral)."""
        if self.lod > upto:
            return
        base = self.rig.G if base is None else np.asarray(base, np.float64)
        axis = Q.normalize(np.asarray(self.rig.d if axis is None else axis, np.float64))
        n = self.pick(sides, max(6, round(sides * 0.4)), max(4, round(sides * 0.25)))
        _, up, side = _ortho_frame(axis, self.rig.up)
        low, high = profile[0][0], profile[-1][0]
        pos, uvs, jw, skin = [], [], [], self._skin_of(joint, base)
        for a, r in profile:
            share = (a - low) / ((high - low) or 1.0)
            for k in range(n + 1):
                t = 2.0 * math.pi * (k / n + turns * share)
                pos.append(base + axis * a - up * (r * math.cos(t)) + side * (r * squash * math.sin(t)))
                uvs.append(self.mb._uv(rect, k / n, v[0] + (v[1] - v[0]) * share))
                jw.append(skin)
        tris = []
        for i in range(len(profile) - 1):
            for k in range(n):
                a = i * (n + 1) + k
                tris += [(a, a + 1, a + n + 1), (a + 1, a + n + 2, a + n + 1)]
        for cap, row, flip in ((caps[0], 0, True), (caps[1], len(profile) - 1, False)):
            if cap:
                tris += self._cap(pos, uvs, jw, skin, base + axis * profile[row][0], row * (n + 1), n, cap, flip)
        self._add(pos, uvs, tris, jw, smooth)

    def _cap(self, pos, uvs, jw, skin, centre, first: int, n: int, rect: str, flip: bool) -> list:
        """A flat end over the ring of n points that starts at `first`: its triangles (adds its own vertices)."""
        start = len(pos)
        for k in range(n):
            t = 2.0 * math.pi * k / n
            pos.append(pos[first + k])
            uvs.append(self.mb._uv(rect, 0.5 + 0.48 * math.sin(t), 0.5 - 0.48 * math.cos(t)))
            jw.append(skin)
        pos.append(centre)
        uvs.append(self.mb._uv(rect, 0.5, 0.5))
        jw.append(skin)
        fan = [(start + n, start + k, start + (k + 1) % n) for k in range(n)]
        return [(a, c, b) for a, b, c in fan] if flip else fan

    def _add(self, pos, uvs, tris, jw, smooth: float) -> None:
        start = len(self.mb.parts)
        self.mb.triangles(pos, uvs, tris, jw, smooth)
        self._mark(start)

    def torus(self, centre, normal, radius: float, thick, rect: str, joint="staff", sides: int = 6, steps: int = 32,
              arc=(0.0, 360.0), front=None, tiles: float = 1.0, upto: int = 2) -> None:
        """A ring (or an arc of one, in degrees from `front`) round `normal`: thick is a radius or an (across, deep)
        pair, across lying in the ring's plane."""
        if self.lod > upto:
            return
        c = np.asarray(centre, np.float64)
        ax, fr, sd = _ortho_frame(normal, self.rig.up if front is None else front)
        n = max(3, round(self.pick(steps, steps * 0.5, steps * 0.35) * (arc[1] - arc[0]) / 360.0))
        whole = arc[1] - arc[0] >= 359.9
        turns = [math.radians(arc[0] + (arc[1] - arc[0]) * i / n) for i in range(n + 1)]
        m = self.pick(sides, 4, 3)
        wide, deep = thick if isinstance(thick, tuple) else (thick, thick)
        skin = self._skin_of(joint, c)
        pos, uvs, tris = [], [], []
        for i, t in enumerate(turns):
            out = fr * math.cos(t) + sd * math.sin(t)
            for k in range(m + 1):
                a = 2.0 * math.pi * k / m
                pos.append(c + out * (radius + wide * math.cos(a)) + ax * (deep * math.sin(a)))
                uvs.append(self.mb._uv(rect, k / m, (i / n * tiles) % 1.0 if tiles != 1.0 else i / n))
        for i in range(n):
            for k in range(m):
                a = i * (m + 1) + k
                tris += [(a, a + 1, a + m + 1), (a + 1, a + m + 2, a + m + 1)]
        jw = [skin] * len(pos)
        if not whole:
            for row, flip in ((0, True), (n, False)):
                first = row * (m + 1)
                fan = [(first, first + k, first + k + 1) for k in range(1, m - 1)]
                tris += [(a, c_, b) for a, b, c_ in fan] if flip else fan
        self._add(pos, uvs, tris, jw, SOFT)

    def blade(self, spine, widths, thick: float, rect: str, joint="staff", face=None, bevel: float = 0.0,
              u=(0.0, 1.0), v=(0.0, 1.0), curve: bool = True, upto: int = 2) -> None:
        """A forged, leaf-like shape: a flat bar along `spine` with sharp edges and a ridge down the middle, `widths` =
        half widths (a number or a (left, right) pair) at its points, 0 = a point. bevel (0..1) flattens the ridge into
        a fuller of that share of the width. `face` is the way the flat side looks (default: up). u runs edge to edge,
        v along the spine."""
        if self.lod > upto:
            return
        pairs = [w if isinstance(w, tuple) else (w, w) for w in widths]
        table = np.array([(*np.asarray(p, np.float64), *w) for p, w in zip(spine, pairs)])
        if curve and len(table) > 2:
            table = spline(table, self.pick(4, 2, 1))
        face = np.asarray(self.rig.up if face is None else face, np.float64)
        pts, wide = table[:, :3], np.maximum(table[:, 3:], 0.0)
        length = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
        across = (-1.0, -bevel, bevel, 1.0) if bevel > 0.0 else (-1.0, 0.0, 1.0)
        m = len(across)
        for sign in (1.0, -1.0):  # the two flat sides, sharp against each other
            pos, uvs, jw, tris = [], [], [], []
            for i, p in enumerate(pts):
                _, up, side = _ortho_frame(pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)], face)
                slim = min(1.0, float(wide[i].sum()) / max(float(wide.sum(axis=1).max()), 1e-9) * 1.6)
                for x in across:
                    half = wide[i][0] if x < 0.0 else wide[i][1]
                    high = 0.0 if abs(x) == 1.0 else 0.5 * thick * slim
                    pos.append(p + side * (x * half) + up * (sign * high))
                    uvs.append(self.mb._uv(rect, u[0] + (u[1] - u[0]) * (0.5 + 0.5 * x),
                                           v[0] + (v[1] - v[0]) * length[i] / max(length[-1], 1e-9)))
                    jw.append(self._skin_of(joint, p))
            for i in range(len(pts) - 1):
                for k in range(m - 1):
                    a = i * m + k
                    quad = [(a, a + 1, a + m), (a + 1, a + m + 1, a + m)]
                    tris += quad if sign < 0.0 else [(a_, c, b) for a_, b, c in quad]
            self._add(pos, uvs, self._outward(pos, tris, pts, sign, face), jw, CRISP)

    @staticmethod
    def _outward(pos, tris, pts, sign: float, face) -> list:
        """The triangles of one flat side, wound to look along sign * face."""
        p, t = np.array(pos), np.array(tris)
        normal = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]).sum(axis=0)
        return tris if float(normal @ np.asarray(face, np.float64)) * sign > 0.0 else [(a, c, b) for a, b, c in tris]

    def plate(self, outline, thick: float, rect: str, origin, x_axis, y_axis, joint="staff", bevel: float = 0.12,
              edge: str | None = None, hole=None, upto: int = 2) -> None:
        """A cut plate: `outline` = [(x, y), ...] in inches (counter-clockwise, may be concave) in the plane of the two
        axes round `origin`, its rim bevelled inward by `bevel`. The rect lies over its bounding box; edge = the rect
        of its side. hole = a second outline cut out of it (one hole)."""
        if self.lod > upto:
            return
        o, ex, ey = (np.asarray(a, np.float64) for a in (origin, x_axis, y_axis))
        ex, ey = Q.normalize(ex), Q.normalize(ey - ex * float(ey @ ex) / float(ex @ ex))
        normal = np.cross(ex, ey)
        ring = _counter_clockwise(np.asarray(outline, np.float64))
        inner = None if hole is None else _counter_clockwise(np.asarray(hole, np.float64))
        lo, size = ring.min(axis=0), np.maximum(np.ptp(ring, axis=0), 1e-9)
        skin = self._skin_of(joint, o)

        def add(points, height, tris, rect_, smooth=CRISP):
            pos = [o + ex * x + ey * y + normal * h for (x, y), h in zip(points, height)]
            uvs = [self.mb._uv(rect_, *(float(c) for c in (np.array((x, y)) - lo) / size * (1, -1) + (0, 1)))
                   for x, y in points]
            self._add(pos, uvs, tris, [skin] * len(pos), smooth)
        top = _inset(ring, bevel)
        rim = None if inner is None else _inset(inner, -bevel)
        flat = top if rim is None else _bridged(top, rim)
        fan = _ear_clip(flat)
        for sign in (1.0, -1.0):
            tris = fan if sign > 0 else [(a, c, b) for a, b, c in fan]
            add(flat, [sign * thick / 2] * len(flat), tris, rect)
            for outer, lip, inward in ((ring, top, False), (inner, rim, True)):
                if outer is None:
                    continue
                k = len(outer)
                quads = [t for i in range(k) for t in ((i, (i + 1) % k, k + i), ((i + 1) % k, k + (i + 1) % k, k + i))]
                if (sign < 0) != inward:
                    quads = [(a, c, b) for a, b, c in quads]
                add(np.concatenate([outer, lip]), [0.0] * k + [sign * thick / 2] * k, quads, edge or rect)

    def cut(self, centre, axis, radius: float, length: float, rect: str, joint="staff", sides: int = 6,
            waist: float = 0.35, crown: float = 0.55, twist: float = 0.0, squash: float = 1.0, upto: int = 2) -> None:
        """A cut crystal with flat facets along `axis`: points at both ends, a girdle between `waist` and `crown`
        (shares of the length, from the lower end). Its rect's v runs from the lower to the upper point."""
        if self.lod > upto:
            return
        c, a = np.asarray(centre, np.float64), Q.normalize(np.asarray(axis, np.float64))
        _, up, side = _ortho_frame(a, self.rig.up)
        base = c - a * (length * 0.5)
        n = max(3, self.pick(sides, min(sides, 5), 4))
        levels = [(0.0, 0.0), (waist, 1.0), (crown, 0.94), (1.0, 0.0)]
        pos, uvs, tris = [], [], []
        for i, (share, r) in enumerate(levels):
            for k in range(n + 1):
                t = 2.0 * math.pi * (k + 0.5 * (i % 2)) / n + math.radians(twist) * share
                pos.append(base + a * (length * share) + (up * math.cos(t) + side * (squash * math.sin(t)))
                           * (r * radius))
                uvs.append(self.mb._uv(rect, k / n, 1.0 - share))
        for i in range(3):
            for k in range(n):
                q = i * (n + 1) + k
                tris += [(q, q + n + 1, q + 1), (q + 1, q + n + 1, q + n + 2)]
        mid = np.array(pos)
        t = np.array(tris)
        out = float((np.cross(mid[t[:, 1]] - mid[t[:, 0]], mid[t[:, 2]] - mid[t[:, 0]])
                     * (mid[t].mean(axis=1) - c)).sum())
        self._add(pos, uvs, tris if out > 0 else [(x, z, y) for x, y, z in tris], [self._skin_of(joint, c)] * len(pos),
                  12.0)

    def rivets(self, places, radius: float, rect: str, joint="staff", upto: int = 0) -> None:
        """Round heads: places = [(point, the way it looks), ...]."""
        for point, out in places:
            out = Q.normalize(np.asarray(out, np.float64))
            self.lathe([(0.0, radius), (radius * 0.55, radius * 0.8), (radius * 0.9, 0.0)], rect, joint, sides=8,
                       base=point, axis=out, upto=upto)

    def chain(self, points, link: float, wire: float, rect: str, joint="staff", upto: int = 1) -> None:
        """Oval links along a path, each turned a quarter to the next."""
        pts = np.asarray([np.asarray(p, np.float64) for p in points])
        length = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
        count = max(1, round(length[-1] / (link * 1.3)))
        for i in range(count):
            at = (i + 0.5) / count * length[-1]
            p = np.array([np.interp(at, length, pts[:, k]) for k in range(3)])
            q = np.array([np.interp(min(at + 0.05, length[-1]), length, pts[:, k]) for k in range(3)])
            b = np.array([np.interp(max(at - 0.05, 0.0), length, pts[:, k]) for k in range(3)])
            axis = Q.normalize(q - b)
            _, up, side = _ortho_frame(axis, self.rig.up)
            flat = up if i % 2 else side
            loop = [p + axis * (link * math.cos(a)) + flat * (link * 0.62 * math.sin(a))
                    for a in (2.0 * math.pi * k / 8 for k in range(8))]
            self.sweep(loop + loop[:1], wire, rect, joint, sides=4, up=np.cross(axis, flat), cap_start=False,
                       cap_end=False, upto=upto)

    def wrap(self, lo: float, hi: float, radius: float, rect: str = "wrap", joint="staff") -> None:
        """The binding under the hand: a slight barrel between two lips (the fist fits a radius of about 0.6)."""
        r = radius
        self.lathe([(lo, r * 0.86), (lo + 0.12, r * 1.04), (lo + 0.35, r), ((lo + hi) / 2, r * 1.05), (hi - 0.35, r),
                    (hi - 0.12, r * 1.04), (hi, r * 0.86)], rect, joint, sides=20)


# ---- plane figures ----

def _counter_clockwise(p: np.ndarray) -> np.ndarray:
    x, y = p[:, 0], p[:, 1]
    return p if float((x * np.roll(y, -1) - np.roll(x, -1) * y).sum()) > 0.0 else p[::-1]


def _inset(p: np.ndarray, by: float) -> np.ndarray:
    """The outline moved inward by about `by` (less at sharp corners, so that it never crosses itself)."""
    before, after = p - np.roll(p, 1, axis=0), np.roll(p, -1, axis=0) - p
    length = np.minimum(np.linalg.norm(before, axis=1), np.linalg.norm(after, axis=1))
    normal = np.zeros_like(p)
    for d in (before, after):
        d = d / np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
        normal += np.column_stack([-d[:, 1], d[:, 0]])
    normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 0.35)
    step = np.sign(by) * np.minimum(abs(by), 0.45 * length)
    return p + normal * step[:, None]


def _bridged(outer: np.ndarray, hole: np.ndarray) -> np.ndarray:
    """One outline out of a ring and the hole in it, joined by a cut."""
    far = np.linalg.norm(outer[:, None] - hole[None], axis=2)
    i, k = np.unravel_index(int(far.argmin()), far.shape)
    back = np.roll(hole, -k, axis=0)[::-1]
    back = np.roll(back, 1, axis=0)
    return np.concatenate([outer[:i + 1], back, back[:1], outer[i:]])


def _ear_clip(p: np.ndarray) -> list:
    """Triangles of a counter-clockwise outline."""
    left, out = list(range(len(p))), []

    def cross(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    while len(left) > 3:
        for i in range(len(left)):
            a, b, c = left[i - 1], left[i], left[(i + 1) % len(left)]
            if cross(p[a], p[b], p[c]) <= 1e-12:
                continue
            inside = any(cross(p[a], p[b], p[q]) > 1e-9 and cross(p[b], p[c], p[q]) > 1e-9
                         and cross(p[c], p[a], p[q]) > 1e-9 for q in left if q not in (a, b, c))
            if not inside:
                out.append((a, b, c))
                del left[i]
                break
        else:
            break  # what is left has no area
    return out + ([tuple(left)] if len(left) == 3 else [])


def mirrored(points) -> list:
    """A half outline (x >= 0, from the bottom to the top) completed by its mirror image."""
    half = [tuple(p) for p in points]
    return half + [(-x, y) for x, y in reversed(half) if abs(x) > 1e-9]
