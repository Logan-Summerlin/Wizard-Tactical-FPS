"""Held foci (content/models/world/w_<class>.gltf and .gqc, textures/models/w_foci.png and
w_foci_mp.png): the small rigid models a third-person character holds, one per focus class
(PREALPHA_PLAN 5): wand, staff, censer, tome, bow, lance, dagger.

Each model's origin is the character's `focus` attachment (the palm of the closed right hand:
hand_r + (-3.2, -0.6, 0) in the bind pose, models.BLOCKOUT_ATTACHMENTS) and its axes are the
hand's bind axes, so the client draws it with the attachment's transform and nothing else. In
the bind pose the arm points along -X, the back of the hand is +Y and the fist closes round an
axis along Z (the thumb toward +Z). In `idle` that puts -X forward and +Z up; in the cast thrust
-X is forward too. So a pointing focus runs along `AIM` (mostly -X, tipped a little toward +Z:
forward and a little up in idle), a bow stands along Z, and a tome and a censer hang below the
fist (-Z).

The crystal or glowing part of every focus is marked in the multipurpose map with B (the client
tints it with the spell school's colour through the team-colour input) and G (it glows). The
`tip` attachment is where a spell leaves the focus.

Glossary: glTF axes, inches; the .gqc scale brings metres back to inches.
"""

from __future__ import annotations

import math

import numpy as np

from . import common as C
from . import models as M
from . import modeltex as T
from .mesh import MeshBuilder, _ortho_frame

FOCI = ("wand", "staff", "censer", "tome", "bow", "lance", "dagger")
ATLAS = "w_foci"
SIZE = 256
RECTS = {
    "wood":    (0, 0, 64, 128),       # shafts: along the shaft = v
    "leather": (64, 0, 32, 64),       # grips
    "gold":    (96, 0, 32, 64),       # fittings, prongs, cover corners
    "steel":   (128, 0, 64, 64),      # blades, the lance head's collar
    "dark":    (64, 64, 64, 64),      # iron, the book's cover
    "paper":   (192, 0, 64, 64),      # page edges
    "crystal": (128, 64, 64, 64),     # glowing, school-coloured (B + G)
    "string":  (192, 64, 64, 32),
}
AIM = np.array([-1.0, 0.0, 0.28]) / math.hypot(1.0, 0.28)        # wand, dagger, lance
STAFF_AIM = np.array([-1.0, 0.0, 0.5]) / math.hypot(1.0, 0.5)    # a staff stands steeper
MAX_TRIANGLES = 400


class _Item:
    """A rigid focus being built: tubes along paths, in the attachment's frame."""

    def __init__(self):
        self.mb = MeshBuilder(SIZE, RECTS, skinned=False)

    def sweep(self, path, radii, rect: str, sides: int = 6, up=(0.0, 1.0, 0.0), caps=(True, True), smooth=60.0,
              phase: float = 0.0) -> None:
        """A tube through `path` with one (across, thick) radius pair per point."""
        pts = [np.asarray(p, np.float64) for p in path]
        length = np.concatenate([[0.0], np.cumsum([np.linalg.norm(b - a) for a, b in zip(pts, pts[1:])])])
        pos, uvs = [], []
        for i, p in enumerate(pts):
            tangent = pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]
            _, front, side = _ortho_frame(tangent, up)
            for k in range(sides + 1):
                th = phase + 2.0 * math.pi * k / sides
                pos.append(p - front * math.cos(th) * radii[i][1] + side * math.sin(th) * radii[i][0])
                uvs.append(self.mb._uv(rect, k / sides, length[i] / max(length[-1], 1e-9)))
        tris = []
        for i in range(len(pts) - 1):
            for k in range(sides):
                a = i * (sides + 1) + k
                tris += [(a, a + 1, a + sides + 1), (a + 1, a + sides + 2, a + sides + 1)]
        for end, flip in ((0, True), (len(pts) - 1, False)):
            if not caps[0 if end == 0 else 1] or max(radii[end]) < 1e-3:
                continue
            centre = len(pos)
            pos.append(pts[end])
            uvs.append(self.mb._uv(rect, 0.5, 0.5))
            base = end * (sides + 1)
            tris += [((centre, base + k + 1, base + k) if flip else (centre, base + k, base + k + 1)) for k in range(sides)]
        self.mb.triangles(pos, uvs, tris, [(0, 0, 1.0)] * len(pos), smooth_angle=smooth)

    def along(self, axis, profile, rect: str, sides: int = 6, up=(0.0, 1.0, 0.0), **kw) -> None:
        """A tube along `axis` from the origin: profile = [(distance, radius), ...]."""
        axis = np.asarray(axis, np.float64)
        self.sweep([axis * d for d, _ in profile], [(r, r) for _, r in profile], rect, sides, up, **kw)

    def gem(self, centre, axis, radius: float, length: float, sides: int = 5) -> None:
        c, a = np.asarray(centre, np.float64), np.asarray(axis, np.float64)
        self.sweep([c - a * length * 0.45, c, c + a * length * 0.55], [(0.0, 0.0), (radius, radius), (0.0, 0.0)],
                   "crystal", sides, smooth=15.0, phase=0.3)

    def box(self, centre, half, axes, rect: str) -> None:
        self.mb.box(centre, half, axes, {"*": rect})


def _wand(it: _Item):
    it.along(AIM, [(-3.2, 0.32), (-2.6, 0.42), (2.4, 0.42), (2.8, 0.36), (10.5, 0.22), (11.2, 0.3)], "wood", 6)
    it.along(AIM, [(-2.4, 0.48), (2.2, 0.48)], "leather", 6, caps=(True, True))
    it.along(AIM, [(-3.9, 0.0), (-3.6, 0.45), (-3.1, 0.4)], "gold", 6)                 # pommel
    it.along(AIM, [(10.9, 0.46), (11.4, 0.58), (11.8, 0.5)], "gold", 6)                # setting
    it.gem(AIM * 12.9, AIM, 0.62, 2.6)
    return AIM * 14.2


def _staff(it: _Item):
    d = STAFF_AIM
    it.along(d, [(-21.0, 0.5), (-20.0, 0.58), (-4.0, 0.62), (14.0, 0.56), (28.0, 0.5), (30.5, 0.55)], "wood", 7)
    it.along(d, [(-2.8, 0.68), (2.8, 0.68)], "leather", 7)
    it.along(d, [(-21.6, 0.0), (-21.2, 0.62), (-20.4, 0.66)], "gold", 7)               # ferrule
    it.along(d, [(30.2, 0.62), (31.2, 1.0), (32.0, 1.2), (32.4, 0.9)], "gold", 7)      # cup
    o, w = np.cross(d, (0.0, 1.0, 0.0)), np.array([0.0, 1.0, 0.0])
    o /= np.linalg.norm(o)
    for k in range(4):                                                                 # claws round the crystal
        a = math.pi / 4 + k * math.pi / 2
        r = o * math.cos(a) + w * math.sin(a)
        path = [d * 32.0 + r * 1.0, d * 33.6 + r * 1.55, d * 35.4 + r * 1.35, d * 36.6 + r * 0.6]
        it.sweep(path, [(0.18, 0.18), (0.17, 0.17), (0.14, 0.14), (0.06, 0.06)], "gold", 4, up=tuple(r),
                 caps=(True, False))
    it.gem(d * 34.6, d, 1.1, 4.6, sides=6)
    return d * 37.4


def _censer(it: _Item):
    """A short handle in the fist, a chain to a lidded censer that hangs below (-Z)."""
    grip = np.array([0.0, 0.0, 1.0])
    it.along(grip, [(-2.6, 0.38), (-2.2, 0.45), (2.4, 0.45), (2.8, 0.38)], "dark", 6)
    it.along(grip, [(-3.2, 0.0), (-2.9, 0.62), (-2.5, 0.5)], "gold", 6)
    top, bowl = np.array([0.0, 0.0, -3.2]), np.array([0.0, 0.0, -8.6])
    it.sweep([top, top + (0.3, 0.0, -1.6), bowl + (0.0, 0.0, 2.0)], [(0.12, 0.12)] * 3, "gold", 3, caps=(False, False))
    it.along(-grip, [(7.0, 0.0), (7.3, 0.9), (8.0, 1.6), (8.6, 1.75)], "gold", 8, up=(1.0, 0.0, 0.0))      # lid
    it.along(-grip, [(8.6, 1.6), (9.1, 1.8), (10.0, 1.7), (10.8, 1.2), (11.3, 0.0)], "dark", 8, up=(1.0, 0.0, 0.0))
    it.along(-grip, [(8.55, 1.62), (8.65, 1.62)], "crystal", 8, up=(1.0, 0.0, 0.0), caps=(False, False))
    it.gem(bowl + (0.0, 0.0, 0.2), -grip, 0.9, 1.8, sides=6)                           # the coal in its window
    return bowl


def _tome(it: _Item):
    """A closed book held by its top edge, hanging below the fist (-Z), spine toward +X."""
    x, z = (-3.6, 3.6), (-10.0, -0.6)
    cx, cz = (x[0] + x[1]) / 2.0, (z[0] + z[1]) / 2.0
    hx, hz = (x[1] - x[0]) / 2.0, (z[1] - z[0]) / 2.0
    ax = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0))
    it.box((cx, -0.6, cz), (hx, 0.95, hz), ax, "dark")                                  # covers
    it.box((cx - 0.15, -0.6, cz), (hx - 0.05, 0.78, hz - 0.25), ax, "paper")           # pages, seen at the edges
    it.box((x[1] + 0.05, -0.6, cz), (0.25, 1.0, hz + 0.05), ax, "dark")                 # spine
    for sz in (z[0] + 0.5, z[1] - 0.5):
        it.box((x[0] + 0.45, -0.6, sz), (0.5, 1.02, 0.5), ax, "gold")                   # corners
    it.box((x[1] + 0.05, -0.6, z[1] - 0.3), (0.3, 0.6, 0.35), ax, "gold")
    it.sweep([(x[0] - 0.05, -0.6, z[0] + 3.0), (x[0] - 0.35, -0.6, z[0] + 2.0), (x[0] - 0.2, -0.4, z[0] - 1.2)],
             [(0.3, 0.05)] * 3, "crystal", 4, up=(1.0, 0.0, 0.0), caps=(False, False))      # bookmark ribbon
    it.sweep([(x[0] - 0.1, 0.45, cz + 1.0), (x[0] - 0.45, -0.6, cz + 1.0), (x[0] - 0.1, -1.65, cz + 1.0)],
             [(0.4, 0.08)] * 3, "leather", 4, up=(1.0, 0.0, 0.0), caps=(False, False))      # clasp strap
    it.gem((cx, 0.55, cz), (0.0, 1.0, 0.0), 0.9, 0.9, sides=4)                          # a sigil stone on the cover
    it.gem((cx, -1.75, cz), (0.0, -1.0, 0.0), 0.9, 0.9, sides=4)
    return np.array([cx, 0.6, cz])


def _bow(it: _Item):
    """A recurve bow standing along Z through the fist, its string on the archer's side (+X)."""
    pts = []
    for i in range(9):
        z = -17.0 + 34.0 * i / 8
        s = abs(z) / 17.0
        pts.append((2.6 * s * s - 4.8 * max(0.0, s - 0.82) ** 2, 0.0, z))          # recurved tips
    radii = [(0.36 * (1.0 - 0.45 * abs(p[2]) / 17.0), 0.62 * (1.0 - 0.45 * abs(p[2]) / 17.0)) for p in pts]
    it.sweep(pts, radii, "wood", 5, up=(1.0, 0.0, 0.0))
    it.along((0.0, 0.0, 1.0), [(-2.4, 0.58), (2.4, 0.58)], "leather", 6)
    tip_a, tip_b = np.array(pts[0]), np.array(pts[-1])
    it.sweep([tip_a, (3.6, 0.0, 0.0), tip_b], [(0.05, 0.05)] * 3, "string", 3, caps=(False, False))
    it.gem((-0.75, 0.0, 3.0), (-1.0, 0.0, 0.0), 0.5, 1.2, sides=4)
    return np.array([-0.6, 0.0, 0.0])


def _lance(it: _Item):
    d = AIM
    it.along(d, [(-13.0, 0.5), (-12.6, 0.58), (2.6, 0.64), (24.0, 0.52), (26.0, 0.5)], "wood", 7)
    it.along(d, [(-2.6, 0.72), (2.4, 0.72)], "leather", 7)
    it.along(d, [(3.0, 0.7), (3.4, 1.6), (4.4, 2.2), (4.9, 1.0)], "steel", 8)          # vamplate
    it.along(d, [(25.6, 0.6), (26.4, 0.95), (27.2, 0.8)], "gold", 7)
    it.sweep([d * 27.0, d * 28.5, d * 36.0], [(0.9, 0.35), (1.05, 0.4), (0.0, 0.0)], "crystal", 4,
             up=(0.0, 1.0, 0.0), smooth=15.0)                                           # the crystal point
    it.along(d, [(-13.6, 0.0), (-13.3, 0.6), (-12.8, 0.62)], "gold", 7)
    return d * 36.0


def _dagger(it: _Item):
    d = AIM
    it.along(d, [(-2.2, 0.36), (0.0, 0.42), (2.0, 0.4)], "leather", 8)
    it.along(d, [(-3.0, 0.0), (-2.8, 0.5), (-2.2, 0.48)], "gold", 6)                   # pommel
    side = np.cross(d, (0.0, 1.0, 0.0))
    it.box(d * 2.3, (1.9, 0.3, 0.35), (side, (0.0, 1.0, 0.0), d), "gold")              # guard
    it.sweep([d * 2.6, d * 4.5, d * 7.0, d * 9.2, d * 10.4], [(0.7, 0.16), (0.72, 0.17), (0.6, 0.15), (0.32, 0.1),
             (0.0, 0.0)], "steel", 4, up=(0.0, 1.0, 0.0), smooth=20.0)
    for sgn in (1.0, -1.0):
        it.along(side, [(sgn * 1.9, 0.32), (sgn * 2.3, 0.32)], "gold", 6)                 # guard ends
    it.gem(d * 2.3 + np.array([0.0, 0.45, 0.0]), (0.0, 1.0, 0.0), 0.36, 0.7, sides=4)
    return d * 10.4


BUILDERS = {"wand": _wand, "staff": _staff, "censer": _censer, "tome": _tome, "bow": _bow, "lance": _lance,
            "dagger": _dagger}


def build(name: str):
    """(mesh, tip) of one focus, in the attachment's frame (inches)."""
    it = _Item()
    tip = BUILDERS[name](it)
    return it.mb.build(), np.asarray(tip, np.float64)


def paint() -> list[str]:
    a = T._Atlas(SIZE, RECTS)
    for name, colour, spec in (("wood", (122, 84, 52), 0.05), ("leather", (70, 48, 40), 0.05),
                               ("gold", (232, 190, 92), 0.7), ("steel", (210, 216, 230), 0.75),
                               ("dark", (52, 44, 58), 0.1), ("paper", (236, 228, 204), 0.02),
                               ("string", (230, 224, 210), 0.02)):
        u, v = T._uv(RECTS[name])
        img = np.broadcast_to(C.rgb(colour), u.shape + (3,)).astype(np.float32).copy()
        if name == "wood":                                       # cel-shaded grain: two dark stripes
            img[(np.abs(u - 0.25) < 0.04) | (np.abs(u - 0.7) < 0.03)] = C.rgb((92, 62, 40))
        if name == "leather":                                    # a spiral wrap
            img[((u + v * 6.0) % 1.0) < 0.22] = C.rgb((48, 32, 30))
        if name in ("gold", "steel"):                            # a bright streak
            img[np.abs(u - 0.4) < 0.06] = np.minimum(img[0, 0] * 1.12, 1.0)
        if name == "dark":                                       # a gold-tooled border
            img[(np.minimum(u, 1 - u) < 0.06) | (np.minimum(v, 1 - v) < 0.06)] = C.rgb((150, 118, 64))
        a.put(name, img, spec=spec, detail=0.0)
    u, _ = T._uv(RECTS["crystal"])
    crystal = np.broadcast_to(C.rgb(T.TEAM_GREY), u.shape + (3,)).astype(np.float32).copy()
    crystal[np.abs(u - 0.35) < 0.08] = C.rgb((250, 250, 250))
    a.put("crystal", crystal, spec=0.6, illum=1.0, team=1.0, detail=0.0)
    return a.save(ATLAS)


def generate() -> list[str]:
    out = []
    for name in FOCI:
        mesh, tip = build(name)
        if mesh.triangle_count > MAX_TRIANGLES:
            raise ValueError(f"w_{name}: {mesh.triangle_count} triangles (limit {MAX_TRIANGLES})")
        p = C.out_path("models", "world", f"w_{name}.gltf")
        M._export_rigid(p, f"w_{name}", mesh, f"models/{ATLAS}", f"../../textures/models/{ATLAS}.png")
        M._write_gqc(p.with_suffix(".gqc"), f"w_{name}", f"models/world/w_{name}.gltf", [(0, f"w_{name}")], [], [],
                     [("tip", "root", M._to_engine(tip))], [],
                     [f"Held focus ({name}), rigid: draw it at a character's 'focus' attachment (the right palm) with",
                      "the attachment's transform; its axes are the hand's bind axes (tools/content_gen/assets/foci.py).",
                      f"Material \"models/{ATLAS}\" -> textures/models/{ATLAS}.png (+ {ATLAS}_mp.png): the crystal has",
                      "the team mask (tint it with the spell school's colour) and glows. 'tip': where a spell leaves it."])
        out += [f"models/world/w_{name}.gltf", f"models/world/w_{name}.gqc"]
    return out
