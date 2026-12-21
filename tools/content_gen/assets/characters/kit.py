"""Shared kit of the roster characters (content/models/characters/<name>.*).

One module of this package is one character: her proportions, hair, outfit,
texture and the joints that swing (README.md beside this file is the
authoring guide). This file holds what they share: the anime body, the mesh
primitives, the outline shell, the checks and the exporter. rig.py holds the
skeleton and the clips, paint.py the atlas.

Model space (glTF axes, inches): +Y up, +Z forward (she faces +Z), +X her
LEFT. She is 72 in tall, feet on y = 0, arms out along X in the bind pose (a
T-pose). An azimuth `az` is measured around the body axis in degrees: 0 =
front (+Z), 90 = her left (+X), 180 = back, -90 = her right.

A `Figure` builds one level of detail (fig.lod: 0 near, 1 medium, 2 far).
Every primitive thins itself out for the far levels; `upto=` drops a small
part beyond a level.
"""

from __future__ import annotations

import math
from contextlib import contextmanager
from dataclasses import dataclass

import numpy as np

from .. import clips as CL
from .. import common as C
from .. import models as M
from ..mesh import Mesh, MeshBuilder, Ring, _ortho_frame
from . import paint as P
from . import rig as R

TEAMS = ("covenant", "wardens")
LOD_SWITCH = (0.14, 0.05)             # screen-height fractions below which LOD 1 and LOD 2 are drawn
OUTLINE = 0.17                        # default thickness of the outline shell (inches); LOD 0 only
MAX_TRIANGLES = (6500, 2500, 950)     # per LOD, without the outline shell (PREALPHA_PLAN 5, D-36)
MIN_TEAM_SHARE = 0.16                 # of the LOD 0 surface (players tell the sides apart by this colour)
MAX_HEIGHT = 88.0                     # tip of the tallest hat
MAX_SINK = 0.75                       # inches a hem or hair end may dip under the floor in a clip (not in death)
MAX_KNEEL_SINK = 2.5                  # ... in a kneeling clip (clips.KNEELING): a long hem lies on the floor
RESERVED_SWATCHES = {"outline": (38, 26, 36), "outline_ink": (38, 26, 36), "shadow": (34, 26, 34)}  # from the scheme
# The outline shell takes the 'outline_ink' swatch round these rects and wherever the atlas marks skin or hair
# (canvas.body); the 'outline' swatch everywhere else.
INK_RECTS = ("face", "scalp", "skin", "hand", "hair")
# The value rule (PREALPHA_PLAN 5): mean luminance of the outfit (everything but skin, hair and eyes),
# area-weighted over LOD 0, with the team colour applied. Light Wardens, dark Covenant.
MIN_WARDEN_VALUE, MAX_COVENANT_VALUE = 0.58, 0.26

HEAD_CENTRE = np.array([0.0, 67.3, 0.0])
FACE_HALF_ANGLE = 100.0
# The skull: (y, half-width, front depth, back depth, z of the centre), crown to chin.
SKULL = (
    (72.6, 0.5, 0.5, 0.5, -0.3), (72.0, 2.3, 2.3, 2.6, -0.3), (70.8, 3.6, 3.6, 4.0, -0.2), (69.2, 4.2, 4.2, 4.5, -0.1),
    (67.6, 4.35, 4.4, 4.6, 0.0), (66.2, 4.25, 4.35, 4.4, 0.0), (65.0, 3.9, 4.2, 4.0, 0.1), (64.0, 3.2, 3.9, 3.3, 0.3),
    (63.1, 2.2, 3.3, 2.4, 0.6), (62.3, 0.8, 1.9, 1.1, 1.1),
)
SKULL_KEEP = (2, 1, 2, 1, 2, 2, 1, 2, 1, 2)     # highest LOD that still has the row

# Body profiles: (position along the part, radius across, radius front-back, centre offset to the front,
# joint, second joint, weight of the first, highest LOD that keeps the ring).
TORSO = (
    (33.2, 5.6, 3.8, 0.0, "pelvis", "pelvis", 1.0, 2), (35.6, 6.7, 4.4, 0.0, "pelvis", "pelvis", 1.0, 1),
    (38.4, 6.4, 4.3, 0.0, "pelvis", "pelvis", 1.0, 2), (41.0, 5.2, 3.6, 0.0, "pelvis", "spine", 0.5, 1),
    (43.4, 4.5, 3.3, 0.1, "spine", "spine", 1.0, 2), (45.0, 4.65, 3.4, 0.2, "spine", "chest", 0.75, 0),
    (46.5, 4.9, 3.55, 0.3, "spine", "chest", 0.5, 1), (48.1, 5.3, 3.7, 0.4, "chest", "spine", 0.75, 0),
    (49.6, 5.6, 3.85, 0.5, "chest", "chest", 1.0, 2), (52.2, 6.0, 4.05, 0.6, "chest", "chest", 1.0, 1),
    (55.0, 6.4, 3.75, 0.35, "chest", "chest", 1.0, 2), (57.6, 6.9, 3.4, 0.1, "chest", "chest", 1.0, 1),
    (59.4, 4.6, 2.9, 0.0, "chest", "chest", 1.0, 2), (60.4, 2.2, 2.0, 0.1, "chest", "neck", 0.5, 2),
)
ARM = (     # position = distance from the body axis along the arm; radius across = up-down in the T-pose
    (5.4, 2.05, 2.15, 0.0, "upper_arm", "clavicle", 0.4, 2), (7.0, 2.2, 2.25, 0.0, "upper_arm", "clavicle", 0.7, 1),
    (8.6, 2.1, 2.15, 0.05, "upper_arm", "clavicle", 0.9, 0), (11.5, 1.82, 1.9, 0.0, "upper_arm", "upper_arm", 1.0, 2),
    (14.5, 1.62, 1.72, 0.05, "upper_arm", "upper_arm", 1.0, 0), (16.6, 1.48, 1.55, 0.0, "upper_arm", "forearm", 0.85, 1),
    (17.7, 1.46, 1.52, 0.0, "upper_arm", "forearm", 0.65, 0), (18.5, 1.52, 1.52, -0.05, "upper_arm", "forearm", 0.5, 2),
    (19.3, 1.48, 1.54, 0.0, "forearm", "upper_arm", 0.65, 0), (20.4, 1.5, 1.6, 0.05, "forearm", "upper_arm", 0.85, 1),
    (22.2, 1.52, 1.68, 0.08, "forearm", "forearm", 1.0, 0), (24.5, 1.36, 1.5, 0.05, "forearm", "forearm", 1.0, 2),
    (26.8, 1.1, 1.3, 0.0, "forearm", "forearm", 1.0, 1), (28.6, 0.98, 1.2, 0.0, "forearm", "hand", 0.5, 2),
)
LEG = (     # position = height; radius across = side to side
    (37.6, 2.8, 3.8, 0.0, "pelvis", "thigh", 0.6, 2), (35.0, 3.05, 3.9, 0.1, "thigh", "pelvis", 0.8, 1),
    (32.5, 3.15, 3.75, 0.15, "thigh", "thigh", 1.0, 0), (30.0, 3.1, 3.5, 0.2, "thigh", "thigh", 1.0, 2),
    (26.5, 2.75, 3.05, 0.2, "thigh", "thigh", 1.0, 0), (23.4, 2.3, 2.55, 0.25, "thigh", "shin", 0.9, 1),
    (21.8, 2.18, 2.42, 0.35, "thigh", "shin", 0.7, 0), (20.5, 2.18, 2.42, 0.3, "thigh", "shin", 0.5, 2),
    (19.2, 2.1, 2.36, 0.15, "shin", "thigh", 0.7, 0), (17.6, 2.05, 2.36, -0.1, "shin", "thigh", 0.9, 1),
    (15.0, 2.15, 2.55, -0.35, "shin", "shin", 1.0, 2), (12.5, 1.95, 2.2, -0.25, "shin", "shin", 1.0, 0),
    (9.5, 1.55, 1.75, -0.1, "shin", "shin", 1.0, 1), (6.5, 1.3, 1.45, 0.0, "shin", "shin", 1.0, 0),
    (5.0, 1.22, 1.38, 0.0, "shin", "shin", 1.0, 1), (3.8, 1.2, 1.35, 0.0, "shin", "foot", 0.5, 2),
)
# Tube sides of the bare body at LOD 0, 1, 2.
BODY_SIDES = {"torso": (20, 10, 6), "arm": (14, 7, 4), "leg": (14, 7, 4), "neck": (10, 6, 4)}

# The left hand as built (the right is its mirror), size 0.84: x = distance from the body axis
# (the wrist joint is at 28.5), y up from the shoulder line, z forward. The fist closes round the
# focus attachment (models.BLOCKOUT_ATTACHMENTS: 3.2 beyond the wrist, 0.6 down).
# Palm rows: (x, half-thickness, half-width, y, z, v).
_PALM = ((28.2, 0.86, 1.2, 0.0, 0.0, 0.0), (29.0, 0.78, 1.45, 0.05, 0.05, 0.15), (30.4, 0.62, 1.62, 0.1, 0.0, 0.35),
         (31.7, 0.55, 1.58, 0.12, -0.05, 0.55))
_MITTEN = ((28.2, 0.76, 1.26, 0.0, 0.0, 0.0), (29.7, 0.88, 1.55, 0.0, 0.0, 0.25), (31.6, 0.8, 1.6, 0.0, 0.0, 0.5),
           (33.2, 0.6, 1.43, -0.2, 0.0, 0.8), (34.4, 0.34, 1.1, -0.35, 0.0, 1.0))


def _curl(angles, radii, z, centre=(31.7, -0.6)):
    """Points round the grip axis (along z through `centre`): angle 0 = straight up, 90 = forward
    along the hand."""
    return [(centre[0] + r * math.sin(math.radians(a)), centre[1] + r * math.cos(math.radians(a)), z)
            for a, r in zip(angles, radii)]


_THUMB_OPEN = ((29.3, -0.25, 1.2), (30.5, -0.45, 1.85), (31.7, -0.6, 2.15), (32.6, -0.72, 2.2))
_THUMB_GRIP = ((29.4, -0.3, 1.3), (30.6, -0.15, 1.8), (31.8, -0.3, 1.6), (32.6, -0.65, 1.05))
# Per LOD 0 and 1: (name, half-width, half-thickness, path from the knuckles to the tip).
_OPEN_FINGERS = (
    (("index", 0.33, 0.3, ((31.5, 0.1, 1.0), (32.8, 0.0, 1.08), (34.0, -0.25, 1.1), (34.9, -0.65, 1.08))),
     ("block", 0.95, 0.33, ((31.6, 0.1, -0.5), (32.9, -0.05, -0.55), (34.0, -0.4, -0.6), (34.7, -0.85, -0.6))),
     ("thumb", 0.36, 0.34, _THUMB_OPEN)),
    (("block", 1.4, 0.34, ((31.6, 0.1, 0.1), (33.2, -0.1, 0.1), (34.6, -0.7, 0.1))),
     ("thumb", 0.36, 0.34, _THUMB_OPEN[::2] + _THUMB_OPEN[-1:])),
)
_GRIP_FINGERS = (
    (("index", 0.36, 0.36, _curl((20, 75, 130, 185, 225), (1.0, 1.0, 0.95, 0.9, 0.85), 1.0)),
     ("block", 0.95, 0.4, _curl((20, 75, 130, 185, 225), (1.0, 1.0, 0.95, 0.9, 0.85), -0.5)),
     ("thumb", 0.36, 0.36, _THUMB_GRIP)),
    (("block", 1.45, 0.42, _curl((20, 90, 160, 215), (1.0, 1.0, 0.92, 0.86), 0.15)),
     ("thumb", 0.36, 0.36, _THUMB_GRIP[::2] + _THUMB_GRIP[-1:])),
)
# The shoe: (z, half-width, half-height, centre height, highest LOD that keeps the ring), size 0.86.
_FOOT = ((-2.9, 0.9, 0.9, 1.5, 2), (-2.3, 1.35, 1.45, 1.6, 0), (-1.2, 1.55, 2.05, 2.15, 1), (0.6, 1.6, 2.05, 2.15, 0),
         (2.2, 1.7, 1.75, 1.85, 2), (3.8, 1.78, 1.32, 1.42, 0), (5.2, 1.75, 1.0, 1.1, 1), (6.4, 1.6, 0.85, 0.95, 0),
         (7.2, 1.25, 0.7, 0.8, 2))
HIP_X, SHOULDER_Y = 4.0, 58.0
HANG_TOP, KNEE_Y = 37.0, 20.5


@dataclass(frozen=True)
class Build:
    """Proportions, relative to the kit's default (1.0). Keep within about 0.8 .. 1.25: the
    server's hit boxes are the blockout's whatever she looks like."""
    bust: float = 1.0
    waist: float = 1.0
    hips: float = 1.0
    shoulders: float = 1.0
    arms: float = 1.0                 # thickness
    legs: float = 1.0                 # thickness
    head: float = 1.0                 # size of the skull (0.95 .. 1.1)


def _lerp_rows(table, t):
    """A profile row at position t (radii and offset interpolated, skin of the nearer row)."""
    ts = [r[0] for r in table]
    lo, hi = (min(ts), max(ts))
    t = min(max(t, lo), hi)
    asc = sorted(table, key=lambda r: r[0])
    for a, b in zip(asc, asc[1:]):
        if a[0] <= t <= b[0]:
            s = (t - a[0]) / (b[0] - a[0])
            near = a if s < 0.5 else b
            return (t, a[1] + (b[1] - a[1]) * s, a[2] + (b[2] - a[2]) * s, a[3] + (b[3] - a[3]) * s) + near[4:]
    return asc[-1]


def _angle_off(a: float, b: float) -> float:
    return (a - b + 180.0) % 360.0 - 180.0


def torso_bump(az: float, y: float, bust: float = 1.0) -> float:
    """Inches the torso stands out from its elliptical profile at azimuth az and height y: the
    bust (two lobes), the shoulder blades, the hollow of the spine, the seat. Every torso shell
    follows it, so clothes keep their distance from the body."""
    b = 0.0
    for c in (22.0, -22.0):
        b += 1.05 * bust * math.exp(-(_angle_off(az, c) / 19.0) ** 2) * math.exp(-((y - 51.4) / 2.2) ** 2)
    for c in (148.0, -148.0):
        b += 0.32 * math.exp(-(_angle_off(az, c) / 22.0) ** 2) * math.exp(-((y - 54.6) / 2.4) ** 2)
        b += 0.28 * math.exp(-(_angle_off(az, c + (6.0 if c > 0 else -6.0)) / 30.0) ** 2) * math.exp(-((y - 35.0) / 2.4) ** 2)
    b -= 0.25 * math.exp(-(_angle_off(az, 180.0) / 12.0) ** 2) * math.exp(-((y - 48.0) / 6.0) ** 2)
    return b


class Figure:
    """One level of detail of a character being built."""

    def __init__(self, rig: R.Rig, lod: int, build: Build, rects: dict):
        self.rig, self.lod, self.build = rig, lod, build
        self.mb = MeshBuilder(P.SIZE, rects, skinned=True)
        self._plain: set[int] = set()         # parts without an outline
        self._outline_on = True
        self.torso_rows = self._scaled_torso()

    # ------------------------------------------------------------------ joints and skin
    sides = (("l", 1.0), ("r", -1.0))

    def j(self, name: str) -> int:
        return self.rig.j(name)

    def pos(self, name: str) -> np.ndarray:
        """Bind position of a joint."""
        return self.rig.pos(name)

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

    def chain_skin(self, *names: str):
        """Skin function for something that runs along a chain of joints (long hair, a tail, a
        hat tip): a point follows the joint whose bone it lies on and blends at each joint."""
        pts = [self.pos(n) for n in names]
        last = self.rig.dangles.get(names[-1])
        pts.append(last[1] if last else pts[-1] + (pts[-1] - pts[-2] if len(pts) > 1 else np.array([0.0, -4.0, 0.0])))

        def skin(p):
            best, at = 0, 0.0
            dist = 1e9
            for k in range(len(names)):
                a, b = pts[k], pts[k + 1]
                s = float(np.clip((p - a) @ (b - a) / max(float((b - a) @ (b - a)), 1e-9), 0.0, 1.0))
                d = float(np.linalg.norm(p - (a + (b - a) * s)))
                if d < dist:
                    best, at, dist = k, s, d
            if at < 0.5 and best > 0:
                return self.skin(names[best], names[best - 1], 0.5 + at)
            if at >= 0.5 and best < len(names) - 1:
                return self.skin(names[best], names[best + 1], 1.5 - at)
            return self.skin(names[best])
        return skin

    def leg_skin(self, hem: float, blend: float = 2.5):
        """Skin function of a short skirt (hem above the knees): cloth below the hips follows the
        thigh of its side, more toward the hem; the middle hangs between the two thighs."""
        def skin(p):
            x, y = float(p[0]), float(p[1])
            share = float(np.clip((HANG_TOP - y) / max(HANG_TOP - hem, 1e-6), 0.0, 1.0)) * 0.92
            left = float(np.clip(0.5 + x / (2.0 * blend), 0.0, 1.0))
            w = {"pelvis": 1.0 - share, "thigh_l": share * left, "thigh_r": share * (1.0 - left)}
            (n0, w0), (n1, w1) = sorted(w.items(), key=lambda kv: -kv[1])[:2]
            return self.skin(n0, n1, w0 / max(w0 + w1, 1e-9))
        return skin

    def hang_skin(self):
        """Skin function of a long skirt or robe: it hangs between the hips and the feet, so the
        hem stays level over the floor. Leave the legs out of the mesh under it."""
        return lambda p: M._hang_weights(self.rig.sk, float(p[0]), float(p[1]))

    def back_skin(self):
        """Skin function of cloth lying on the back (a cape): the torso, then as hang_skin."""
        return lambda p: M._back_weights(self.rig.sk, float(p[0]), float(p[1]))

    # ------------------------------------------------------------------ level of detail
    def pick(self, near, medium, far):
        """One of three values by LOD."""
        return (near, medium, far)[self.lod]

    def _sides(self, n: int) -> int:
        return (n, max(3, round(n * 0.65)), max(3, round(n * 0.4)))[self.lod]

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

    # ------------------------------------------------------------------ the body
    def _scaled_torso(self):
        b = self.build
        out = []
        for y, rs, rf, z, j0, j1, w0, keep in TORSO:
            if y <= 39.0:
                rs, rf = rs * b.hips, rf * (0.5 + 0.5 * b.hips)
            elif y <= 47.0:
                rs, rf = rs * b.waist, rf * b.waist
            elif y <= 53.0:
                rf, z = rf * (0.6 + 0.4 * b.bust), z * b.bust
            elif y <= 58.0:
                rs = rs * b.shoulders
            out.append((y, rs, rf, z, j0, j1, w0, keep))
        return tuple(out)

    def _part(self, part: str):
        """(profile rows, axis, centre of a ring at position t, joint suffix, thickness scale)."""
        if part == "torso":
            return self.torso_rows, np.array([0.0, 1.0, 0.0]), lambda t, z: (0.0, t, z), "", 1.0
        kind, side = part.split("_")
        sgn = 1.0 if side == "l" else -1.0
        if kind == "arm":
            return ARM, np.array([sgn, 0.0, 0.0]), lambda t, z: (sgn * t, SHOULDER_Y, z), "_" + side, self.build.arms
        if kind == "leg":
            return LEG, np.array([0.0, -1.0, 0.0]), lambda t, z: (sgn * HIP_X, t, z), "_" + side, self.build.legs
        raise ValueError(f"no body part '{part}' (torso, arm_l, arm_r, leg_l, leg_r)")

    def radius(self, part: str, t: float) -> tuple:
        """(radius across, radius front-back, centre offset to the front) of a body part at
        position t: a height for 'torso' and 'leg_*', a distance from the body axis for 'arm_*'."""
        rows, _, _, _, scale = self._part(part)
        row = _lerp_rows(rows, t)
        return row[1] * scale, row[2] * scale, row[3]

    def shell(self, part: str, lo: float, hi: float, rect: str, offset=0.0, sides: int = 12, v=(0.0, 1.0),
              cap_lo: str | None = None, cap_hi: str | None = None, upto: int = 2, **kw) -> None:
        """A tube that follows a body part between positions lo and hi, `offset` inches off the
        skin (a number or a function of 0..1 along the tube, 0 at the end nearer the head for the
        torso and the legs and nearer the shoulder for the arms). With offset 0 it IS the body
        part: fig.shell('leg_l', 3.8, 37.6, 'leg') is a bare leg; a higher offset makes a boot, a
        bracer, a corset, a puffed or flared sleeve. v maps the tube into the rect."""
        if self.lod > upto:
            return
        rows, axis, centre, suffix, scale = self._part(part)
        inner = [r for r in rows if lo < r[0] < hi and r[7] >= self.lod]
        picked = sorted([_lerp_rows(rows, lo)] + inner + [_lerp_rows(rows, hi)], key=lambda r: r[0])
        head_first = part == "torso" or part.startswith("leg")
        if head_first:
            picked.reverse()
        rings = []
        for row in picked:
            s = abs(row[0] - (hi if head_first else lo)) / max(hi - lo, 1e-6)
            off = offset(s) if callable(offset) else offset
            skin = self.skin(row[4] + suffix if row[4] not in R.BASE_NAMES else row[4],
                             row[5] + suffix if row[5] not in R.BASE_NAMES else row[5], row[6])
            rings.append(Ring(centre(row[0], row[3]), row[1] * scale + off, row[2] * scale + off,
                              v[0] + (v[1] - v[0]) * s, *skin))
        if part == "torso":
            rings.reverse()                   # the tube runs up the axis; v still counts from the head
            cap_lo, cap_hi = cap_lo, cap_hi
        start = len(self.mb.parts)
        first_cap, last_cap = (cap_lo, cap_hi) if part == "torso" or part.startswith("arm") else (cap_hi, cap_lo)
        n = self.pick(*sides) if isinstance(sides, tuple) else self._sides(sides)
        self.mb.tube(rings, n, axis, (0, 0, 1), rect, 0, cap_start=first_cap, cap_end=last_cap, **kw)
        if part == "torso":
            self._bump_torso(start)
        self._mark(start)

    def _bump_torso(self, start: int) -> None:
        """Applies torso_bump to the parts added since `start` (a torso tube and its caps)."""
        for part in self.mb.parts[start:]:
            for i, p in enumerate(part.pos):
                p = np.asarray(p, np.float64)
                zc = _lerp_rows(self.torso_rows, float(p[1]))[3]
                d = np.array([p[0], 0.0, p[2] - zc])
                r = float(np.linalg.norm(d))
                if r < 0.6:
                    continue
                az = math.degrees(math.atan2(d[0], d[2]))
                part.pos[i] = p + d / r * torso_bump(az, float(p[1]), self.build.bust)

    def torso(self, lo: float = 33.2, hi: float = 60.4, rect: str = "torso") -> None:
        self.shell("torso", lo, hi, rect, sides=BODY_SIDES["torso"], cap_lo="skin", cap_hi="skin")

    def neck(self, rect: str = "skin") -> None:
        """The neck, flaring into the trapezius where it meets the shoulders."""
        rings = [Ring((0, 59.0, 0.0), 2.3, 1.9, 0.0, *self.skin("chest")),
                 Ring((0, 60.0, 0.1), 1.62, 1.55, 0.25, *self.skin("chest", "neck", 0.5)),
                 Ring((0, 61.5, 0.2), 1.36, 1.38, 0.55, *self.skin("neck")),
                 Ring((0, 63.8, 0.3), 1.42, 1.42, 1.0, *self.skin("neck", "head", 0.5))]
        start = len(self.mb.parts)
        self.mb.tube(self._thin(rings), self.pick(*BODY_SIDES["neck"]), (0, 1, 0), (0, 0, 1), rect)
        self._mark(start)

    def arm(self, side: str, rect: str = "arm", lo: float = 5.4, hi: float = 28.6) -> None:
        self.shell(f"arm_{side}", lo, hi, rect, sides=BODY_SIDES["arm"], cap_hi="skin")

    def leg(self, side: str, rect: str = "leg", lo: float = 3.8, hi: float = 37.6) -> None:
        self.shell(f"leg_{side}", lo, hi, rect, sides=BODY_SIDES["leg"], cap_lo="skin", cap_hi="skin")

    def hand(self, side: str, rect: str = "hand", size: float = 0.84, pose: str | None = None) -> None:
        """A hand at the end of the arm (palm down, thumb forward in the bind pose): a palm, an
        index finger, the other three fingers as one block and a thumb at LOD 0; a palm, one
        finger block and the thumb at LOD 1; a mitten at LOD 2. pose: 'grip' (a fist closed
        round the focus; the right hand's default: foci.py) or 'open' (relaxed, slightly curled;
        the left's). The rect: wrist at v = 0, knuckles at v = 0.55, finger tips at v = 1."""
        pose = pose or ("grip" if side == "r" else "open")
        sgn = 1.0 if side == "l" else -1.0
        k = size / 0.84
        start = len(self.mb.parts)
        self._palm(side, sgn, k, rect)
        if self.lod < 2:
            fingers = _GRIP_FINGERS if pose == "grip" else _OPEN_FINGERS
            for name, width, thick, path in fingers[self.lod]:
                pts = [np.array([sgn * (28.5 + (x - 28.5) * k), SHOULDER_Y + y * k, z * k]) for x, y, z in path]
                n = len(pts)
                radii = [(width * k * (1.0 - 0.25 * i / (n - 1)), thick * k * (1.0 - 0.2 * i / (n - 1)))
                         for i in range(n)]
                self.sweep(pts, radii, rect, f"hand_{side}", sides=5 if name != "block" else 6,
                           up=(0.0, 1.0, 0.0), v=(0.55, 1.0), smooth_angle=70.0)
        self._mark(start)

    def _palm(self, side: str, sgn: float, k: float, rect: str) -> None:
        fore, hand = f"forearm_{side}", f"hand_{side}"
        rows = _PALM if self.lod < 2 else self._thin(list(_MITTEN))
        rings = [Ring((sgn * (28.5 + (x - 28.5) * k), SHOULDER_Y + y * k, z * k), rs * k, rf * k, v,
                      *self._skin_of((hand, fore, 0.7) if x < 28.8 else hand, None)) for x, rs, rf, y, z, v in rows]
        self.mb.tube(rings, self.pick(8, 6, 4), (sgn, 0, 0), (0, 0, 1), rect, cap_start=rect, cap_end=rect,
                     bulge_end=0.25 if self.lod == 2 else 0.1)

    def foot(self, side: str, rect: str = "foot", size: float = 0.86, heel: float = 0.0) -> None:
        """A shoe with a rounded heel, a high instep and a flat toe box. `heel` lifts the back of
        the sole (a high heel), in inches. The rect: heel at v = 0, toes at v = 1, u = 0.5 on top."""
        sgn = 1.0 if side == "l" else -1.0
        rings = []
        for z, rs, rf, cy, keep in _FOOT:
            if keep < self.lod:
                continue
            lift = heel * max(0.0, 1.0 - (z + 2.9) / 6.0)
            rings.append(Ring((sgn * HIP_X, cy + lift * 0.5, z * size / 0.86), rs * size / 0.86, rf + lift * 0.5,
                              (z + 2.9) / 10.6, *self.skin(f"foot_{side}")))
        start = len(self.mb.parts)
        self.mb.tube(rings, self.pick(10, 6, 4), (0, 0, 1), (0, 1, 0), rect, cap_start=rect, cap_end=rect, bulge_end=0.25)
        for part in self.mb.parts[start:]:                   # a flat sole
            part.pos = [np.array([p[0], max(float(p[1]), 0.08), p[2]]) for p in part.pos]
        self._mark(start)

    def body(self, legs: bool = True, arms: bool = True, torso_lo: float = 33.2) -> None:
        """The whole bare body. Leave the legs out under a long skirt (fig.hang_skin) and the
        arms out under sleeves that cover them; draw the outfit over the rest."""
        self.torso(lo=torso_lo)
        self.neck()
        self.head()
        for side, _ in self.sides:
            if arms:
                self.arm(side)
            self.hand(side)
            if legs:
                self.leg(side)
            self.foot(side)

    # ------------------------------------------------------------------ the head
    def _skull_row(self, y: float):
        """(half-width, front depth, back depth, z of the centre) of the skull at height y,
        for a head of size 1 (unscaled height)."""
        ys = [r[0] for r in SKULL][::-1]
        return tuple(float(np.interp(y, ys, [r[k] for r in SKULL][::-1])) for k in (1, 2, 3, 4))

    def head_point(self, az: float, y: float, out: float = 0.0) -> np.ndarray:
        """A point on the head: azimuth az (0 front, 90 her left), height y (62.3 chin .. 72.6
        crown, for the default head size), `out` inches off the surface. For placing hair roots,
        ears, horns and ornaments."""
        rs, rff, rfb, z = self._skull_row(y)
        a = math.radians(az)
        rf = rff if math.cos(a) >= 0.0 else rfb
        p = np.array([(rs + out) * math.sin(a), y, z + (rf + out) * math.cos(a)])
        return HEAD_CENTRE + (p - HEAD_CENTRE) * self.build.head

    def torso_point(self, az: float, y: float, out: float = 0.0) -> np.ndarray:
        """A point on the torso at azimuth az and height y, `out` inches off the skin."""
        rs, rf, z = self.radius("torso", y)
        a = math.radians(az)
        d = np.array([math.sin(a) * rs, 0.0, math.cos(a) * rf])
        d /= max(float(np.linalg.norm(d)), 1e-9)
        p = np.array([(rs + out) * math.sin(a), y, z + (rf + out) * math.cos(a)])
        return p + d * torso_bump(az, y, self.build.bust)

    def head(self, face: str = "face", scalp: str = "scalp") -> None:
        """The skull: the front 200 degrees take the 'face' rect, the back the 'scalp' rect."""
        nf, nb = self.pick(10, 6, 4), self.pick(6, 4, 2)
        rows = [r for r, keep in zip(SKULL, SKULL_KEEP) if keep >= self.lod]
        front = [-FACE_HALF_ANGLE + 2.0 * FACE_HALF_ANGLE * i / nf for i in range(nf + 1)]
        back = [FACE_HALF_ANGLE + (360.0 - 2.0 * FACE_HALF_ANGLE) * i / nb for i in range(nb + 1)]
        pos, uvs = [], []
        for y, *_ in rows:
            v = (P.FACE_TOP - y) / P.FACE_HEIGHT
            for az in front:
                p = self.head_point(az, y)
                bump = 0.42 * math.exp(-(az / 11.0) ** 2) * math.exp(-((y - 64.85) / 0.75) ** 2)   # the nose
                pos.append(p + np.array([0.0, 0.0, bump * self.build.head]))
                uvs.append(self.mb._uv(face, 0.5 + az / (2.0 * FACE_HALF_ANGLE), v))
            for i, az in enumerate(back):
                pos.append(self.head_point(az, y))
                uvs.append(self.mb._uv(scalp, i / nb, v))
        ncol = nf + nb + 2
        tris = []
        for r in range(len(rows) - 1):
            for c in list(range(nf)) + list(range(nf + 1, nf + 1 + nb)):
                a, d = r * ncol + c, (r + 1) * ncol + c
                tris += [(a, d, d + 1), (a, d + 1, a + 1)]
        start = len(self.mb.parts)
        self.mb.triangles(pos, uvs, tris, [self.skin("head")] * len(pos), smooth_angle=80)
        self._mark(start)

    def hair_cap(self, rect: str = "hair", thick: float = 0.45, hairline: float = 70.5, temple: float = 60.0,
                 ear: float = 80.0, nape: float = 63.2, flare: float = 0.0, v=(0.0, 0.6)) -> None:
        """The mass of hair on the skull: a shell `thick` inches off it, open over the face. The
        opening starts at height `hairline` on the forehead and widens to `temple` degrees either
        side at the brows and `ear` degrees at the ears; the shell ends at height `nape`. `flare`
        makes it stand off further toward the bottom (a bob). Locks and bangs go on top."""
        ys = [y for y in (72.6, 72.0, 70.8, 69.2, 67.6, 66.2, 65.0, 64.0, 63.2) if y >= nape - 1e-6]
        ys = self._thin(ys)
        n = self.pick(16, 10, 6)
        rows = []
        for y in ys:
            if y >= hairline:
                opening = 0.0
            else:
                opening = float(np.interp(y, [66.0, 68.2, hairline], [ear, temple, 0.0]))
            s = (72.6 - y) / (72.6 - nape)
            points = []
            for i in range(n + 1):
                az = opening + (360.0 - 2.0 * opening) * i / n
                edge = opening > 0.0 and i in (0, n)
                out = 0.06 if edge else thick + flare * s * s
                points.append(self.head_point(az, y, out) + np.array([0.0, thick if y > 72.5 else 0.0, 0.0]))
            rows.append((v[0] + (v[1] - v[0]) * s, points))
        self.grid(rows, rect, "head", outward=HEAD_CENTRE, smooth_angle=80)

    # ------------------------------------------------------------------ primitives
    def tube(self, rings: list, sides: int, axis, front, rect: str, upto: int = 2, **kw) -> None:
        """MeshBuilder.tube: rings of (centre, radius across, radius toward `front`, v, skin),
        each made with fig.ring; u runs around the tube, 0.5 on the `front` side."""
        if self.lod > upto:
            return
        start = len(self.mb.parts)
        self.mb.tube(self._thin(rings), self._sides(sides), axis, front, rect, 0, **kw)
        self._mark(start)

    def ring(self, centre, rs: float, rf: float, v: float, skin) -> Ring:
        return Ring(tuple(float(c) for c in centre), rs, rf, v, *self._skin_of(skin, centre))

    def sweep(self, path, radii, rect: str, skin, sides: int = 6, up=(0.0, 0.0, 1.0), v=(0.0, 1.0),
              u=(0.0, 1.0), cap_start: bool = True, cap_end: bool = True, upto: int = 2, smooth_angle=60.0) -> None:
        """A tube along a curved path: path is a list of points, radii one (across, thick) pair
        per point or a single pair for the whole path. `up` is the direction the 'thick' radius
        starts out pointing along (it is carried along the path without twisting). A radius of 0
        closes the tube to a point. Hair locks, horns, tails, hat tips, straps, staffs."""
        if self.lod > upto:
            return
        pts = [np.asarray(p, np.float64) for p in path]
        rad = [tuple(radii)] * len(pts) if isinstance(radii[0], (int, float)) else [tuple(r) for r in radii]
        skins = [self._skin_of(skin, p) for p in pts]
        keep = self._thin(list(range(len(pts))))
        pts, rad, skins = [pts[i] for i in keep], [rad[i] for i in keep], [skins[i] for i in keep]
        n = self._sides(sides)
        length = [0.0]
        for a, b in zip(pts, pts[1:]):
            length.append(length[-1] + float(np.linalg.norm(b - a)))
        total = max(length[-1], 1e-9)
        pos, uvs, jw = [], [], []
        front = np.asarray(up, np.float64)
        for i, p in enumerate(pts):
            tangent = pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]
            ax, front, side = _ortho_frame(tangent, front)
            for k in range(n + 1):
                th = 2.0 * math.pi * k / n
                pos.append(p - front * math.cos(th) * rad[i][1] + side * math.sin(th) * rad[i][0])
                uvs.append(self.mb._uv(rect, u[0] + (u[1] - u[0]) * k / n, v[0] + (v[1] - v[0]) * length[i] / total))
                jw.append(skins[i])
        tris = []
        for i in range(len(pts) - 1):
            for k in range(n):
                a = i * (n + 1) + k
                tris += [(a, a + 1, a + n + 1), (a + 1, a + n + 2, a + n + 1)]
        for end, flip in ((0, True), (len(pts) - 1, False)):
            if not (cap_start if end == 0 else cap_end) or max(rad[end]) < 1e-3:
                continue
            centre = len(pos)
            pos.append(pts[end])
            uvs.append(self.mb._uv(rect, (u[0] + u[1]) / 2.0, v[0] if end == 0 else v[1]))
            jw.append(skins[end])
            base = end * (n + 1)
            tris += [((centre, base + k + 1, base + k) if flip else (centre, base + k, base + k + 1)) for k in range(n)]
        start = len(self.mb.parts)
        self.mb.triangles(pos, uvs, tris, jw, smooth_angle=smooth_angle)
        self._mark(start)

    def lock(self, path, width: float, thick: float, skin, rect: str = "hair", sides: int = 5, up=(0.0, 0.0, 1.0),
             root: float = 0.6, v=(0.3, 1.0), upto: int = 2) -> None:
        """A lock of hair along a path: a flat tube `width` across and `thick` deep that swells
        after the root (`root` = its width there, relative) and ends in a point."""
        n = len(path)
        radii = []
        for i in range(n):
            s = i / (n - 1)
            w = (root + (1.0 - root) * math.sin(math.pi * min(1.0, s * 2.2) / 2.0)) * (1.0 - s ** 2.2)
            radii.append((width * 0.5 * w, thick * 0.5 * w))
        self.sweep(path, radii, rect, skin, sides=sides, up=up, v=v, cap_start=True, cap_end=False, upto=upto,
                   smooth_angle=50.0)

    def grid(self, rows, rect: str, skin, outward=None, back_rect: str | None = None, closed: bool = False,
             smooth_angle: float = 60.0, u=(0.0, 1.0), upto: int = 2) -> None:
        """A sheet through a grid of points: rows is [(v, [point, ...]), ...], every row with the
        same number of points; u runs along a row. The side that faces away from `outward` (a
        point inside the shape: the body axis, the head centre) is the back; without `outward`
        the front is the side that sees u grow to the right and v downward. back_rect paints the
        back too (a lining); such a two-sided sheet gets no outline. closed=True joins the end of
        each row to its start (a skirt)."""
        if self.lod > upto:
            return
        rows = self._thin(list(rows))
        ncol = len(rows[0][1]) + (1 if closed else 0)
        pos, uvs, back_uvs, jw = [], [], [], []
        for vv, points in rows:
            points = list(points) + ([points[0]] if closed else [])
            for k, p in enumerate(points):
                p = np.asarray(p, np.float64)
                uu = u[0] + (u[1] - u[0]) * k / (ncol - 1)
                pos.append(p)
                uvs.append(self.mb._uv(rect, uu, vv))
                jw.append(self._skin_of(skin, p))
                if back_rect:
                    back_uvs.append(self.mb._uv(back_rect, 1.0 - uu, vv))
        tris = []
        for r in range(len(rows) - 1):
            for c in range(ncol - 1):
                a, d = r * ncol + c, (r + 1) * ncol + c
                tris += [(a, d, d + 1), (a, d + 1, a + 1)]
        if outward is not None:
            ref = np.asarray(outward, np.float64)
            facing = 0.0
            for a, b, c in tris:
                nrm = np.cross(pos[b] - pos[a], pos[c] - pos[a])
                facing += float(nrm @ ((pos[a] + pos[b] + pos[c]) / 3.0 - ref))
            if facing < 0.0:
                tris = [(a, c, b) for a, b, c in tris]
        start = len(self.mb.parts)
        self.mb.triangles(pos, uvs, tris, jw, smooth_angle)
        if back_rect:
            self.mb.triangles(pos, back_uvs, [(a, c, b) for a, b, c in tris], jw, smooth_angle)
        self._mark(start, force_plain=bool(back_rect))

    def skirt(self, rows, rect: str = "skirt", skin=None, columns: int = 18, hem=None, under: str | None = "shadow",
              upto: int = 2) -> None:
        """A skirt or robe around the body axis: rows of (height, half-width, half-depth, z of
        the centre) from the waist down. skin: fig.leg_skin(hem height) for a short skirt,
        fig.hang_skin() for one to the ankles (the default picks by the hem height). hem(az)
        gives extra length in inches at azimuth az (points, a longer back). `under` is the rect
        that closes the hem from below (None leaves it open). u is 0.25 at the front."""
        y_top, y_hem = rows[0][0], rows[-1][0]
        skin = skin or (self.leg_skin(y_hem) if y_hem > KNEE_Y - 2.0 else self.hang_skin())
        n = self.pick(columns, max(8, round(columns * 0.6)), 6)
        grid = []
        for y, rs, rf, z in self._thin(list(rows)):
            s = (y_top - y) / (y_top - y_hem)
            points = []
            for k in range(n):
                az = -90.0 + 360.0 * k / n                 # from her right side round by the front
                a = math.radians(az)
                drop = hem(az) * s if hem else 0.0
                points.append((rs * math.sin(a), y - drop, z + rf * math.cos(a)))
            grid.append((s, points))
        self.grid(grid, rect, skin, outward=(0.0, (y_top + y_hem) / 2.0, 0.0), closed=True, upto=upto)
        if under and self.lod <= upto:
            rim = grid[-1][1]
            centre = (0.0, float(np.mean([p[1] for p in rim])) + 0.8, rows[-1][3])
            pos = [centre] + list(rim)
            jw = [self._skin_of(skin, p) for p in pos]
            tris = [(0, 1 + k, 1 + (k + 1) % n) for k in range(n)]
            start = len(self.mb.parts)
            self.mb.triangles(pos, [self.mb._uv(under, 0.5, 0.5)] * len(pos), tris, jw)
            self._mark(start, force_plain=True)

    def cape(self, rows, rect: str = "cloak", lining: str | None = "shadow", skin=None, columns: int = 8,
             point: float = 0.0, upto: int = 2) -> None:
        """A cape down the back: rows of (height, half-width, ellipse half-width, ellipse
        half-depth), each an arc behind the body axis. `point`: how far the middle of the hem
        hangs below its corners. skin defaults to fig.back_skin()."""
        skin = skin or self.back_skin()
        n = self.pick(columns, max(4, columns - 2), 4)
        y_top, y_hem = rows[0][0], rows[-1][0]
        grid = []
        for y, hw, rs, rf in self._thin(list(rows)):
            points = []
            for k in range(n):
                xi = 1.0 - 2.0 * k / (n - 1)               # from her left to her right
                x = hw * xi
                py = y - point * (1.0 - abs(xi)) if y == y_hem else y
                points.append((x, py, -rf * math.sqrt(max(0.0, 1.0 - (x / rs) ** 2))))
            grid.append(((y_top - y) / (y_top - y_hem), points))
        self.grid(grid, rect, skin, outward=(0.0, (y_top + y_hem) / 2.0, 6.0), back_rect=lining, upto=upto)

    def disc(self, centre, r_in: float, r_out: float, rect: str, skin, under: str | None = None, droop: float = 0.0,
             normal=(0.0, 1.0, 0.0), front=(0.0, 0.0, 1.0), squash: float = 1.0, wave=None, sides: int = 14,
             v=(0.0, 1.0), upto: int = 2) -> None:
        """A flat ring (a hat brim, a halo, a ruff): from radius r_in to r_out around `centre`,
        facing `normal`; the rim hangs `droop` inches below the inner edge. squash < 1 makes it
        narrower side to side than front to back; wave(az) adds height at the rim. `under` paints
        the underside (two-sided: no outline). v = 0 at the rim."""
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
            points = [c + radius * np.array([squash[0] * math.sin(phi) * math.sin(2 * math.pi * k / n),
                                             squash[1] * math.cos(phi),
                                             squash[2] * math.sin(phi) * math.cos(2 * math.pi * k / n)]) for k in range(n)]
            rows.append((i / stacks, points))
        self.grid(rows, rect, skin, outward=c, closed=True, smooth_angle=80.0)

    def gem(self, centre, radius, rect: str, skin, axis=(0.0, 1.0, 0.0), length: float = 1.6, sides: int = 4,
            upto: int = 1) -> None:
        """A faceted crystal: two pyramids base to base, `length` times as long as wide."""
        c, a = np.asarray(centre, np.float64), np.asarray(axis, np.float64)
        a = a / np.linalg.norm(a)
        self.sweep([c - a * radius * length, c, c + a * radius * length], [(0.0, 0.0), (radius, radius), (0.0, 0.0)],
                   rect, skin, sides=sides, up=_ortho_frame(a, (0.0, 0.0, 1.0))[1], upto=upto, smooth_angle=20.0)

    def box(self, centre, half, rect: str, skin, axes=((1, 0, 0), (0, 1, 0), (0, 0, 1)), upto: int = 2) -> None:
        if self.lod > upto:
            return
        start = len(self.mb.parts)
        self.mb.box(centre, half, axes, {"*": rect}, self._skin_of(skin, centre))
        self._mark(start)


# ===========================================================================
# Building a character
# ===========================================================================

@dataclass
class Built:
    rig: R.Rig
    figures: list                     # one per LOD
    bodies: list                      # Mesh per LOD, without the outline
    meshes: list                      # Mesh per LOD as exported (LOD 0 with the outline shell)
    canvas: P.Canvas
    clips: list


_BUILT: dict = {}
_HIT_MESH: list = []


def hit_mesh() -> Mesh:
    """The bare blockout, LOD 0: every character's hit boxes and floor contact come from it."""
    if not _HIT_MESH:
        _HIT_MESH.append(M.build_blockout_mesh(M.make_skeleton(M.BLOCKOUT_JOINTS), 0).build())
    return _HIT_MESH[0]


DEFAULT_FOCUS = {"wardens": "staff", "covenant": "wand"}     # what the preview puts in her hand


def focus(mod) -> str:
    """The focus class she is shown with (FOCUS in her module; one of foci.FOCI)."""
    return getattr(mod, "FOCUS", DEFAULT_FOCUS[mod.TEAM])


def scheme(mod) -> P.Scheme:
    """Her side's colours (paint.WARDENS or paint.COVENANT)."""
    return P.SCHEMES[mod.TEAM]


def _swatches(mod) -> dict:
    out = dict(RESERVED_SWATCHES)
    sch = scheme(mod)
    out["outline"] = P.Swatch(getattr(mod, "OUTLINE_COLOUR", sch.outline), illum=sch.outline_glow)
    out["outline_ink"] = P.Swatch(getattr(mod, "INK_COLOUR", sch.ink))
    for name, value in getattr(mod, "SWATCHES", {}).items():
        if name in RESERVED_SWATCHES:
            raise ValueError(f"{mod.NAME}: swatch '{name}' is the kit's (set OUTLINE_COLOUR or INK_COLOUR)")
        out[name] = value
    return out


def _is_ink(part, canvas: P.Canvas) -> bool:
    """Whether a part is skin or hair (inked) rather than outfit: by its rect, or by the
    atlas's body mask under most of its vertices."""
    uv = np.asarray(part.uv, np.float64)
    size = P.SIZE
    centre = uv.mean(axis=0) * size
    for name in INK_RECTS:
        x, y, w, h = canvas.rects[name]
        if x <= centre[0] < x + w and y <= centre[1] < y + h:
            return True
    n = canvas.body.shape[0]
    px = np.clip((uv * n).astype(int), 0, n - 1)
    return float(canvas.body[px[:, 1], px[:, 0]].mean()) > 0.5


def _outline_shell(fig: Figure, body: Mesh, thickness: float, canvas: P.Canvas) -> Mesh:
    """The body with an inverted hull around it: the parts that take an outline, pushed out
    along their normals, facing inward. From outside only its rim shows: a line around every
    silhouette, in the 'outline_ink' swatch round skin and hair and the 'outline' swatch round the
    outfit (so the face and the hair get thin dark ink lines and the clothes the side's colour)."""
    hull = MeshBuilder(P.SIZE, fig.mb.rects, skinned=True)
    for i, p in enumerate(fig.mb.parts):
        if i in fig._plain:
            continue
        uv = fig.mb._uv("outline_ink" if _is_ink(p, canvas) else "outline", 0.5, 0.5)
        hull.parts.append(type(p)(pos=p.pos, uv=[uv] * len(p.pos), jw=p.jw, tris=p.tris, smooth_angle=p.smooth_angle))
    if thickness <= 0.0 or not hull.parts:
        return body
    h = hull.build()
    keys = np.round(h.positions.astype(np.float64), 3)
    _, inverse = np.unique(keys, axis=0, return_inverse=True)
    inverse = inverse.reshape(-1)
    total = np.zeros((inverse.max() + 1, 3))
    np.add.at(total, inverse, h.normals.astype(np.float64))
    smooth = total[inverse]
    length = np.linalg.norm(smooth, axis=1, keepdims=True)
    normal = np.where(length > 0.3, smooth / np.maximum(length, 1e-9), h.normals)
    tris = h.indices.reshape(-1, 3)[:, ::-1] + len(body.positions)
    return Mesh(
        positions=np.concatenate([body.positions, (h.positions + normal * thickness).astype(np.float32)]),
        normals=np.concatenate([body.normals, (-normal).astype(np.float32)]),
        uvs=np.concatenate([body.uvs, h.uvs]),
        indices=np.concatenate([body.indices, tris.reshape(-1).astype(np.uint32)]),
        joints=np.concatenate([body.joints, h.joints]),
        weights=np.concatenate([body.weights, h.weights]),
    )


# Added to the normals of the face before they are normalised again: up and a little forward.
FACE_LIGHT = (0.0, 0.8, 0.25)


# Added to the normals of the hair: a softer lift, so the hair's painted highlight band stays lit.
HAIR_LIGHT = (0.0, 0.45, 0.1)
SKIRT_SOFTEN = 0.8                    # weight of the direction away from the body axis in a skirt's normals


def _in_rect(body: Mesh, rect) -> np.ndarray:
    x, y, w, h = rect
    u, v = body.uvs[:, 0] * P.SIZE, body.uvs[:, 1] * P.SIZE
    return (u >= x) & (u < x + w - 0.5) & (v >= y) & (v < y + h - 0.5)


def _renormal(body: Mesh, sel: np.ndarray, add: np.ndarray) -> None:
    n = body.normals[sel].astype(np.float64) + add
    body.normals[sel] = (n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)).astype(np.float32)


def _shading_aids(body: Mesh, rects: dict) -> None:
    """Normals bent for cel shading. The face's turn toward the light: the cheeks and the jaw
    lean toward the ground, so under light from above the face would shade darker and greyer
    than the neck and the hands next to it; tilted up it takes the light they take, and the
    painted face reads in its own colours. The hair gets a softer lift (its highlight band stays
    lit). A skirt's normals lean away from the body axis, so its folds shade as one soft cone
    instead of a facet per pleat."""
    _renormal(body, _in_rect(body, rects["face"]), np.array(FACE_LIGHT))
    _renormal(body, _in_rect(body, rects["hair"]), np.array(HAIR_LIGHT))
    skirt = _in_rect(body, rects["skirt"])
    radial = body.positions[skirt].astype(np.float64) * np.array([1.0, 0.0, 1.0])
    radial /= np.maximum(np.linalg.norm(radial, axis=1, keepdims=True), 1e-9)
    _renormal(body, skirt, radial * SKIRT_SOFTEN)


def built(mod) -> Built:
    """Builds a character once: meshes, texture and clips."""
    if mod.NAME in _BUILT:
        return _BUILT[mod.NAME]
    if mod.TEAM not in TEAMS:
        raise ValueError(f"{mod.NAME}: TEAM must be one of {TEAMS}")
    rig = R.make_rig(mod)
    canvas = P.Canvas(_swatches(mod))
    figures, bodies = [], []
    for lod in range(3):
        fig = Figure(rig, lod, getattr(mod, "BUILD", Build()), canvas.rects)
        mod.build(fig)
        figures.append(fig)
        bodies.append(fig.mb.build())
        _shading_aids(bodies[-1], canvas.rects)
    mod.paint(canvas, C.rng_for(f"characters/{mod.NAME}"))
    meshes = [_outline_shell(figures[0], bodies[0], getattr(mod, "OUTLINE", OUTLINE), canvas)] + bodies[1:]
    out = Built(rig, figures, bodies, meshes, canvas, R.bake_clips(mod, rig, hit_mesh()))
    _BUILT[mod.NAME] = out
    return out


# ===========================================================================
# Checks
# ===========================================================================

def _surface_team_share(body: Mesh, canvas: P.Canvas) -> float:
    tri = body.indices.reshape(-1, 3)
    p = body.positions.astype(np.float64)
    area = np.linalg.norm(np.cross(p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]]), axis=1)
    centre_uv = body.uvs[tri].mean(axis=1)
    return float((area * (canvas.team_share(centre_uv) > 0.5)).sum() / max(area.sum(), 1e-9))


def outfit_value(mod) -> float:
    """The value rule's number: the area-weighted mean luminance (0..1) of her outfit at LOD 0,
    as the albedo looks with her team's colour on the team panels. Skin, hair and eyes (what
    paint_skin, paint_hair and paint_face paint, or canvas.set_body marks) are left out."""
    b = built(mod)
    body, cv = b.bodies[0], b.canvas
    tri = body.indices.reshape(-1, 3)
    p = body.positions.astype(np.float64)
    area = np.linalg.norm(np.cross(p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]]), axis=1)
    uv = body.uvs[tri].astype(np.float64)
    samples = [uv.mean(axis=1)] + [(uv[:, i] + uv[:, (i + 1) % 3]) / 2.0 for i in range(3)]
    team = np.asarray(scheme(mod).team) * 255.0 / np.asarray(P.TEAM_GREY, np.float64)
    size = cv.img.shape[0]
    lum, outfit = np.zeros(len(tri)), np.zeros(len(tri))
    for s in samples:
        x = np.clip((s[:, 0] * size).astype(int), 0, size - 1)
        y = np.clip((s[:, 1] * size).astype(int), 0, size - 1)
        mask = cv.mp[y, x, 2:3].astype(np.float64)
        colour = np.clip(cv.img[y, x].astype(np.float64) * (1.0 + mask * (team - 1.0)), 0.0, 1.0)
        lum += C.luminance(colour) / len(samples)
        outfit += (1.0 - cv.body[y, x]) / len(samples)
    w = area * outfit
    return float((w * lum).sum() / max(w.sum(), 1e-9))


def _value_problem(mod) -> str | None:
    value = outfit_value(mod)
    if mod.TEAM == "wardens" and value < MIN_WARDEN_VALUE:
        return f"her outfit's value is {value:.2f} (a Warden's is at least {MIN_WARDEN_VALUE:g}: white, gold, light blue)"
    if mod.TEAM == "covenant" and value > MAX_COVENANT_VALUE:
        return f"her outfit's value is {value:.2f} (a Covenant's is at most {MAX_COVENANT_VALUE:g}: black, navy, dark red)"
    return None


def _lowest_points(b: Built) -> dict:
    """Lowest LOD 0 vertex of every clip, inches (negative = under the floor)."""
    out = {}
    for name, dur, _, func in b.clips:
        low = 1e9
        for t in R._frame_times(dur):
            rot, trans = func(b.rig.sk, t, dur)
            low = min(low, float(R.skinned_positions(b.bodies[0], R.skin_matrices(b.rig.sk, rot, trans))[:, 1].min()))
        out[name] = low
    return out


def check(mod) -> list[str]:
    """Problems of a character (an empty list: none)."""
    b = built(mod)
    problems = []
    for attr in ("TITLE", "BLURB"):
        if not getattr(mod, attr, ""):
            problems.append(f"{attr} is missing")
    if len(f"models/{mod.NAME}") > 63:
        problems.append("NAME is too long for a material name")
    for lod, (body, limit) in enumerate(zip(b.bodies, MAX_TRIANGLES)):
        if body.triangle_count > limit:
            problems.append(f"LOD {lod} has {body.triangle_count} triangles (limit {limit})")
        if not np.isfinite(body.positions).all():
            problems.append(f"LOD {lod} has a vertex that is not a number")
        if body.uvs.min() < 0.0 or body.uvs.max() > 1.0:
            problems.append(f"LOD {lod} has texture coordinates outside the atlas")
    if b.bodies[1].triangle_count > 0.62 * b.bodies[0].triangle_count:
        problems.append(f"LOD 1 is {b.bodies[1].triangle_count / b.bodies[0].triangle_count:.0%} of LOD 0 (limit 62%)")
    if b.bodies[2].triangle_count > 0.25 * b.bodies[0].triangle_count:
        problems.append(f"LOD 2 is {b.bodies[2].triangle_count / b.bodies[0].triangle_count:.0%} of LOD 0 (limit 25%)")
    share = _surface_team_share(b.bodies[0], b.canvas)
    if share < MIN_TEAM_SHARE:
        problems.append(f"the team colour covers {share:.0%} of her surface (at least {MIN_TEAM_SHARE:.0%})")
    top = float(b.bodies[0].positions[:, 1].max())
    low = float(b.bodies[0].positions[:, 1].min())
    if top > MAX_HEIGHT:
        problems.append(f"she is {top:.1f} in tall with her headgear (limit {MAX_HEIGHT:g})")
    if top < 70.0:
        problems.append(f"she is only {top:.1f} in tall (the body is 72.6)")
    if low < -0.05:
        problems.append(f"the bind pose reaches {-low:.2f} in under the floor")
    for clip, y in _lowest_points(b).items():
        limit = MAX_KNEEL_SINK if clip in CL.KNEELING else MAX_SINK
        if clip not in CL.DEATHS and y < -limit:
            problems.append(f"clip {clip}: something reaches {-y:.2f} in under the floor")
    if len(b.meshes[0].positions) > 65535:
        problems.append("LOD 0 has more than 65535 vertices")
    value = _value_problem(mod)
    if value and not getattr(mod, "SCHEME_PENDING", False):
        problems.append(value)
    return problems


def report(mod) -> list[str]:
    """What preview.py prints: sizes, the team share and every failed check."""
    b = built(mod)
    extra = [n for n in b.rig.sk.names if n not in R.BASE_NAMES]
    lines = [f"{mod.NAME} ({mod.TEAM}): triangles " +
             ", ".join(f"LOD{i} {m.triangle_count}" for i, m in enumerate(b.bodies)) +
             f"; with the outline shell LOD0 {b.meshes[0].triangle_count}",
             f"  joints: {len(b.rig.sk.names)} ({', '.join(extra) or 'no extra joints'})",
             f"  team colour on {_surface_team_share(b.bodies[0], b.canvas):.0%} of the surface; "
             f"outfit value {outfit_value(mod):.2f}; top at {float(b.bodies[0].positions[:, 1].max()):.1f} in"]
    pending = _value_problem(mod) if getattr(mod, "SCHEME_PENDING", False) else None
    return (lines + [f"  CHECK FAILED: {p}" for p in check(mod)] +
            ([f"  PENDING (SCHEME_PENDING; not yet a failure): {pending}"] if pending else []))


# ===========================================================================
# Export
# ===========================================================================

def paint_atlas(mod) -> list[str]:
    return built(mod).canvas.save(mod.NAME)


def write(mod, strict: bool = True) -> list[str]:
    """Writes models/characters/<NAME>.gltf and .gqc. strict=False writes a character that
    fails its checks too (preview.py: the problems are printed, the picture still helps)."""
    b = built(mod)
    problems = check(mod)
    if strict and problems:
        raise ValueError(f"{mod.NAME}: " + "; ".join(problems))
    base = b.rig.base
    path = C.out_path("models", "characters", f"{mod.NAME}.gltf")
    # An influence slot without weight names joint 0, whatever joint the module's skin function gave it.
    meshes = [(f"Body_LOD{i}", Mesh(m.positions * M.INCH_TO_M, m.normals, m.uvs, m.indices,
                                    np.where(m.weights > 0, m.joints, 0).astype(m.joints.dtype), m.weights))
              for i, m in enumerate(b.meshes)]
    material = f"models/{mod.NAME}"
    M._export_skeletal(path, b.rig.sk, meshes, material, f"../../textures/{material}.png", b.clips)
    hit = [(bone, group, *M._hitbox_from_mesh(hit_mesh(), base, bone, extra)) for bone, group, extra in M.BLOCKOUT_HITBOXES]
    notes = [f"{mod.TITLE} ({'Ashen Covenant' if mod.TEAM == 'covenant' else 'Lantern Wardens'}): {mod.BLURB}",
             f"Generated from tools/content_gen/assets/characters/{mod.__name__.rsplit('.', 1)[-1]}.py.",
             f"Material \"{material}\" -> textures/{material}.png (+ {mod.NAME}_mp.png).",
             "The blockout's joints, clips, attachments, events and hit boxes (the server traces one hit box",
             "table), plus her own swinging joints; LOD 0 carries the outline shell."]
    M._write_gqc(path.with_suffix(".gqc"), mod.NAME, f"models/characters/{mod.NAME}.gltf",
                 [(0, "Body_LOD0"), (1, "Body_LOD1", LOD_SWITCH[0]), (2, "Body_LOD2", LOD_SWITCH[1])],
                 [(a[0], a[2], a[1]) for a in CL.ANIMS], hit,
                 [(n, bone, M._to_engine(o)) for n, bone, o in M.BLOCKOUT_ATTACHMENTS], CL.EVENTS, notes)
    return [f"models/characters/{mod.NAME}.gltf", f"models/characters/{mod.NAME}.gqc"]
