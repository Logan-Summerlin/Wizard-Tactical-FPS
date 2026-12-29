"""Shared kit of the roster characters. Model space is glTF's in inches: +Y up, she faces +Z, +X is her LEFT.

A character module defines NAME (its file name), TEAM ("covenant", "wardens" or "none"), HOLDS (the item she carries in
previews; None: nothing), build(fig), which adds her geometry to
a `Figure` once per level of detail, and paint(canvas, rng), which paints her atlas on a paint.Canvas. Optional: BUILD
(proportions), SWATCHES {rect: colour or P.Swatch} for small flat parts, JOINTS
[(name, parent, bind position, Dangle or None)], STANCE {joint: rotation added in every clip but the deaths}, OUTLINE,
OUTLINE_COLOUR and INK_COLOUR. `check` lists the limits she must keep."""

import dataclasses
import math
from dataclasses import dataclass

import numpy as np

from .. import clips as CL, common as C, models as M
from ..mesh import Mesh, MeshBuilder, Ring, ink, spline
from ..shapes import SMOOTH, Shapes, smooth_rings
from . import glove, paint as P, rig as R

TEAMS = ("covenant", "wardens", "none")
LOD_SWITCH = (0.12, 0.04)             # screen-height fractions below which LOD 1 and LOD 2 are drawn
OUTLINE = 1.0                         # default share of the ink line's thickness (engine/render/model.cpp)
OUTLINE_LODS = (0, 1)                 # the LODs that carry the outline shell
MAX_TRIANGLES = (26500, 5000, 1500)   # per LOD, without the outline shell
MIN_TEAM_SHARE = 0.16                 # of the LOD 0 surface (players tell the sides apart by this colour)
MAX_HEIGHT = 88.0                     # tip of the tallest hat
MAX_SINK = 1.2                        # inches a hem or hair end may dip under the floor in a clip (not in death)
MAX_KNEEL_SINK = 5.5                  # ... in a kneeling clip (clips.KNEELING): a long hem lies on the floor
RESERVED_SWATCHES = {"outline": (38, 26, 36), "outline_ink": (38, 26, 36), "shadow": (34, 26, 34)}  # from the scheme
DARK_CLOTH = 0.16                     # mean luminance under which a part is inked in the 'outline' colour
# The value rule: mean luminance of the outfit (everything but skin, hair and eyes), area-weighted over LOD 0, with
# the team colour applied. Light Wardens, dark Covenant.
MIN_WARDEN_VALUE, MAX_COVENANT_VALUE = 0.58, 0.26

# Hanging cloth: above HEM_TOP it follows the hips, below HEM_LOW the feet; HEM_REACH is how far from the middle a hem
# goes with one foot alone.
HEM_TOP, HEM_LOW, HEM_REACH = 36.5, 9.5, 6.0

HEAD_CENTRE = np.array([0.0, 67.3, 0.0])
FACE_HALF_ANGLE = 100.0
# The skull: (y, half-width, front depth, back depth, z of the centre), crown to chin.
SKULL = (
    (72.6, 0.5, 0.5, 0.5, -0.3), (72.0, 2.3, 2.3, 2.6, -0.3), (70.8, 3.6, 3.6, 4.0, -0.2), (69.2, 4.2, 4.2, 4.5, -0.1),
    (67.6, 4.35, 4.4, 4.6, 0.0), (66.2, 4.28, 4.35, 4.4, 0.0), (65.0, 3.85, 4.15, 4.0, 0.1),
    (64.0, 3.0, 3.85, 3.2, 0.3), (63.1, 2.0, 3.25, 2.3, 0.65), (62.3, 0.8, 1.95, 1.0, 1.15),
)
_SKULL_CURVE: list = []                       # SKULL splined, made on first use
SKULL_KEEP = (2, 1, 2, 1, 2, 2, 1, 2, 1, 2)  # highest LOD that still has the row

# Body profiles: (position along the part, radius across, radius front-back, centre offset to the front, joint, second
# joint, weight of the first, highest LOD that keeps the ring).
TORSO = (
    (33.2, 5.6, 3.8, 0.0, "pelvis", "pelvis", 1.0, 2), (35.6, 6.7, 4.4, 0.0, "pelvis", "pelvis", 1.0, 1),
    (38.4, 6.4, 4.3, 0.0, "pelvis", "pelvis", 1.0, 2), (41.0, 5.2, 3.6, 0.0, "pelvis", "spine", 0.5, 1),
    (43.4, 4.5, 3.3, 0.1, "spine", "spine", 1.0, 2), (45.0, 4.65, 3.4, 0.2, "spine", "chest", 0.75, 0),
    (46.5, 4.9, 3.55, 0.3, "spine", "chest", 0.5, 1), (48.1, 5.3, 3.7, 0.4, "chest", "spine", 0.75, 0),
    (49.6, 5.6, 3.85, 0.5, "chest", "chest", 1.0, 2), (52.2, 6.0, 4.05, 0.6, "chest", "chest", 1.0, 1),
    (55.0, 6.4, 3.75, 0.35, "chest", "chest", 1.0, 2), (57.6, 6.9, 3.4, 0.1, "chest", "chest", 1.0, 1),
    (59.4, 4.6, 2.9, 0.0, "chest", "chest", 1.0, 2), (60.4, 2.2, 2.0, 0.1, "chest", "neck", 0.5, 2),
)
ARM = (  # position = distance from the body axis along the arm; radius across = up-down in the T-pose
    (5.4, 2.05, 2.15, 0.0, "upper_arm", "clavicle", 0.4, 2), (7.0, 2.2, 2.25, 0.0, "upper_arm", "clavicle", 0.7, 1),
    (8.6, 2.1, 2.15, 0.05, "upper_arm", "clavicle", 0.9, 0), (11.5, 1.82, 1.9, 0.0, "upper_arm", "upper_arm", 1.0, 2),
    (14.5, 1.62, 1.72, 0.05, "upper_arm", "upper_arm", 1.0, 0),
    (16.6, 1.48, 1.55, 0.0, "upper_arm", "forearm", 0.85, 1),
    (17.7, 1.46, 1.52, 0.0, "upper_arm", "forearm", 0.65, 0), (18.5, 1.52, 1.52, -0.05, "upper_arm", "forearm", 0.5, 2),
    (19.3, 1.48, 1.54, 0.0, "forearm", "upper_arm", 0.65, 0), (20.4, 1.5, 1.6, 0.05, "forearm", "upper_arm", 0.85, 1),
    (22.2, 1.52, 1.68, 0.08, "forearm", "forearm", 1.0, 0), (24.5, 1.36, 1.5, 0.05, "forearm", "forearm", 1.0, 2),
    (26.8, 1.1, 1.3, 0.0, "forearm", "forearm", 1.0, 1), (28.6, 0.98, 1.2, 0.0, "forearm", "hand", 0.5, 2),
)
ARM_END = 26.6  # where a bare arm ends: inside the glove's cuff
LEG = (  # position = height; radius across = side to side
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
BODY_SIDES = {"torso": (32, 14, 6), "arm": (18, 9, 4), "leg": (20, 9, 4), "neck": (16, 8, 4)}

# The shoe: (z, half-width, half-height, centre height, highest LOD that keeps the ring), size 0.86.
_FOOT = ((-2.9, 0.9, 0.9, 1.5, 2), (-2.3, 1.35, 1.45, 1.6, 0), (-1.2, 1.55, 2.05, 2.15, 1), (0.6, 1.6, 2.05, 2.15, 0),
         (2.2, 1.7, 1.75, 1.85, 2), (3.8, 1.78, 1.32, 1.42, 0), (5.2, 1.75, 1.0, 1.1, 1), (6.4, 1.6, 0.85, 0.95, 0),
         (7.2, 1.25, 0.7, 0.8, 2))
HIP_X, SHOULDER_Y = 4.0, glove.SHOULDER_Y
HANG_TOP, KNEE_Y = 37.0, 20.5


@dataclass(frozen=True)
class Build:
    """Proportions, relative to the kit's default (1.0). Keep within about 0.8 .."""
    bust: float = 1.0
    waist: float = 1.0
    hips: float = 1.0
    shoulders: float = 1.0
    arms: float = 1.0                 # thickness
    legs: float = 1.0                 # thickness
    head: float = 1.0                 # size of the skull (0.95 .. 1.1)


def row_at(table, t):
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
    """Inches the torso stands out from its elliptical profile at azimuth az and height y: the bust."""
    b = 0.0
    for c in (22.0, -22.0):
        b += 1.05 * bust * math.exp(-(_angle_off(az, c) / 19.0) ** 2) * math.exp(-((y - 51.4) / 2.2) ** 2)
    for c in (148.0, -148.0):
        b += 0.32 * math.exp(-(_angle_off(az, c) / 22.0) ** 2) * math.exp(-((y - 54.6) / 2.4) ** 2)
        b += 0.28 * math.exp(-(_angle_off(az,
                                          c
                                          + (6.0 if c > 0 else -6.0)) / 30.0) ** 2) * math.exp(-((y - 35.0) / 2.4) ** 2)
    b -= 0.25 * math.exp(-(_angle_off(az, 180.0) / 12.0) ** 2) * math.exp(-((y - 48.0) / 6.0) ** 2)
    return b


@dataclass(frozen=True)
class Strand:
    """A strand of hair for Figure.strand. Angles are azimuths in degrees (0 front, 90 her left), heights in inches
    (hairline about 70.4, eyes 66.3, chin 62.3), sizes in inches."""
    az: float                         # where it leaves the crown
    tip: float                        # height of its tip
    sweep: float = 0.0                # how far round the head the tip lies from the root
    width: float = 2.0
    thick: float = 0.9
    lift: float = 0.55                # how far it arches off the hair cap
    flick: float = 0.0                # how far the tip turns out (+) or in (-)
    root: float = 71.9                # height of the root
    base: float = 0.7                 # share of the width at the root
    skin: object = "head"
    sides: int = 5
    v_end: float = 0.95               # where in the hair rect the tip is at most (dyed ends lie at the bottom)
    upto: int = 1


class Figure(Shapes):
    """One level of detail of a character being built."""
    smooth = True    # its curved parts are splined near by (glove.py asks: the blockout's gloves are not)

    def __init__(self, rig: R.Rig, lod: int, build: Build, rects: dict):
        super().__init__(MeshBuilder(P.SIZE, rects, skinned=True), lod)
        self.rig, self.build = rig, build
        self.torso_rows = self._scaled_torso()

# ---- joints and skin ----
    sides = (("l", 1.0), ("r", -1.0))

    def j(self, name: str) -> int:
        return self.rig.j(name)

    def pos(self, name: str) -> np.ndarray:
        """Bind position of a joint."""
        return self.rig.pos(name)

    def chain_skin(self, *names: str):
        """Skin function for something that runs along a chain of joints (long hair, a tail, a hat tip)."""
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
        """Skin function of a short skirt (hem above the knees)."""
        def skin(p):
            x, y = float(p[0]), float(p[1])
            share = float(np.clip((HANG_TOP - y) / max(HANG_TOP - hem, 1e-6), 0.0, 1.0)) * 0.92
            left = float(np.clip(0.5 + x / (2.0 * blend), 0.0, 1.0))
            w = {"pelvis": 1.0 - share, "thigh_l": share * left, "thigh_r": share * (1.0 - left)}
            (n0, w0), (n1, w1) = sorted(w.items(), key=lambda kv: -kv[1])[:2]
            return self.skin(n0, n1, w0 / max(w0 + w1, 1e-9))
        return skin

    def hang_skin(self):
        """Skin function of a long skirt or robe: it hangs between the hips and the feet, so the hem stays level
        over the floor. Leave the legs out of the mesh under it."""
        def skin(p):
            share = (HEM_TOP - float(p[1])) / (HEM_TOP - HEM_LOW)
            at = float(np.clip(0.5 - p[0] / (2.0 * HEM_REACH), 0.0, 1.0)) * (len(R.HEM) - 1)
            if share < 1.0:
                return self.skin(R.HEM[round(at)], "pelvis", max(share, 0.0))
            k = min(int(at), len(R.HEM) - 2)
            return self.skin(R.HEM[k], R.HEM[k + 1], 1.0 - (at - k))
        return skin

    def back_skin(self):
        """Skin function of cloth lying on the back (a cape): the torso, then as hang_skin."""
        hang = self.hang_skin()

        def skin(p):
            y = float(p[1])
            if y >= 44.5:
                return self.skin("chest", "spine", min((y - 44.5) / 6.0, 1.0))
            if y >= 38.5:
                return self.skin("spine", "pelvis", (y - 38.5) / 6.0)
            return hang(p)
        return skin

# ---- the body ----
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
        """(radius across, radius front-back, centre offset to the front) of a body part at position t."""
        rows, _, _, _, scale = self._part(part)
        row = row_at(rows, t)
        return row[1] * scale, row[2] * scale, row[3]

    def shell(self, part: str, lo: float, hi: float, rect: str, offset=0.0, sides: int = 12, v=(0.0, 1.0),
              cap_lo: str | None = None, cap_hi: str | None = None, upto: int = 2, **kw) -> None:
        """A tube that follows a body part between positions lo and hi, `offset` inches off the skin."""
        if self.lod > upto:
            return
        rows, axis, centre, suffix, scale = self._part(part)
        inner = [r for r in rows if lo < r[0] < hi and r[7] >= self.lod]
        picked = sorted([row_at(rows, lo)] + inner + [row_at(rows, hi)], key=lambda r: r[0])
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
        rings = smooth_rings(rings, min(2, SMOOTH[self.lod]))
        if part == "torso":
            rings.reverse()  # the tube runs up the axis; v still counts from the head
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
                zc = row_at(self.torso_rows, float(p[1]))[3]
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
        self.mb.tube(smooth_rings(self._thin(rings), SMOOTH[self.lod]), self.pick(*BODY_SIDES["neck"]), (0, 1, 0),
                     (0, 0, 1), rect)
        self._mark(start)

    def arm(self, side: str, rect: str = "arm", lo: float = 5.4, hi: float = ARM_END) -> None:
        """The arm, to its end inside the glove's cuff."""
        self.shell(f"arm_{side}", lo, hi, rect, sides=BODY_SIDES["arm"])

    def leg(self, side: str, rect: str = "leg", lo: float = 3.8, hi: float = 37.6) -> None:
        self.shell(f"leg_{side}", lo, hi, rect, sides=BODY_SIDES["leg"], cap_lo="skin", cap_hi="skin")

    def hand(self, side: str, pose: str | None = None, cut: glove.Cut = glove.Cut()) -> None:
        """The gloved hand at the end of the arm, its cuff over the wrist (glove.py). pose: 'grip' (a fist closed
        round what it holds; the right hand's default) or 'open' (relaxed, slightly curled; the left's)."""
        start = len(self.mb.parts)
        glove.add(self, side, pose or ("grip" if side == "r" else "open"), cut)
        self._mark(start)

    def foot(self, side: str, rect: str = "foot", size: float = 0.86, heel: float = 0.0,
             sole: str | None = "shadow") -> None:
        """A shoe with a rounded heel, a high instep and a flat toe box on a sole (its rect; None: barefoot). heel lifts
        the back of the foot; from 0.5 inches it stands on a block."""
        sgn = 1.0 if side == "l" else -1.0
        skin, scale = self.skin(f"foot_{side}"), size / 0.86
        rings, under = [], []
        for z, rs, rf, cy, keep in _FOOT:
            if keep < self.lod:
                continue
            lift = heel * max(0.0, 1.0 - (z + 2.9) / 6.0)
            rings.append(Ring((sgn * HIP_X, cy + lift * 0.5, z * scale), rs * scale, rf + lift * 0.5, (z + 2.9) / 10.6,
                              *skin))
            under.append(Ring((sgn * HIP_X, 0.24 + lift * 0.9, z * scale * 1.02), rs * scale * 1.07, 0.24, 0.5, *skin))
        start = len(self.mb.parts)
        steps = min(2, SMOOTH[self.lod])
        rings = smooth_rings(rings, steps)
        # rounded ends in the colours of the last ring: a cap would show the whole rect in miniature
        for at, z in ((0, -0.05), (len(rings), 0.25)):
            end = rings[min(at, len(rings) - 1)]
            rings.insert(at, dataclasses.replace(end, center=(end.center[0], end.center[1], end.center[2] + z),
                                                 rs=end.rs * 0.05, rf=end.rf * 0.05))
        self.mb.tube(rings, self.pick(14, 9, 4), (0, 0, 1), (0, 1, 0), rect)
        if sole and self.lod == 0:
            self.mb.tube(smooth_rings(under, steps), 10, (0, 0, 1), (0, 1, 0), sole, cap_start=sole, cap_end=sole,
                         bulge_end=0.2)
        for part in self.mb.parts[start:]:  # a flat sole
            part.pos = [np.array([p[0], max(float(p[1]), 0.08), p[2]]) for p in part.pos]
        if sole and heel >= 0.5 and self.lod == 0:
            top = 0.3 + heel * 0.8
            self.mb.tube([Ring((sgn * HIP_X, 0.08, -1.75 * scale), 0.78, 0.8, 0.5, *skin),
                          Ring((sgn * HIP_X, top, -1.9 * scale), 1.12, 1.02, 0.5, *skin)], 10, (0, 1, 0), (0, 0, 1),
                         sole, cap_start=sole)
        self._mark(start)

    def body(self, legs: bool = True, arms: bool = True, torso_lo: float = 33.2) -> None:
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

# ---- the head ----
    def _skull_row(self, y: float):
        """(half-width, front depth, back depth, z of the centre) of the skull at height y, for a head of size 1."""
        if not _SKULL_CURVE:
            _SKULL_CURVE.append(spline(SKULL, 8)[::-1])
        curve = _SKULL_CURVE[0]
        return tuple(float(np.interp(y, curve[:, 0], curve[:, k])) for k in (1, 2, 3, 4))

    def head_point(self, az: float, y: float, out: float = 0.0) -> np.ndarray:
        """A point on the head: azimuth az (0 front, 90 her left), height y (62.3 chin .. 72.6 crown, for the
        default head size), `out` inches off the surface. For placing hair roots, ears, horns and ornaments."""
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
        nf, nb = self.pick(28, 12, 4), self.pick(10, 5, 2)
        rows = [r for r, keep in zip(SKULL, SKULL_KEEP) if keep >= self.lod]
        if self.lod == 0:
            rows = [(y,) for y in spline([r[:1] for r in rows], 2)[:, 0]]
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
        """The mass of hair on the skull: a shell `thick` inches off it, open over the face."""
        ys = [y for y in (72.6, 72.0, 70.8, 69.2, 67.6, 66.2, 65.0, 64.0, 63.2) if y >= nape - 1e-6]
        ys = self._thin(ys)
        n = self.pick(24, 14, 6)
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

    def strand(self, st: "Strand", mirror: bool = False) -> None:
        """One strand of hair (Strand): it leaves the head at the root, swells over the hair cap and runs to its tip."""
        if self.lod > st.upto:
            return
        sgn = -1.0 if mirror else 1.0
        n = self.pick(5, 4, 3)
        points = []
        for i in range(n):
            t = i / (n - 1)
            az = st.az + st.sweep * t ** 1.5
            y = st.root + (st.tip - st.root) * t
            off = 0.55 + st.lift * math.sin(math.pi * t ** 0.8) + st.flick * t ** 3
            points.append(self.head_point(sgn * az, max(y, 64.2), off) + np.array([0.0, min(y - 64.2, 0.0), 0.0]))
        a = math.radians(sgn * (st.az + 0.6 * st.sweep))
        length = sum(float(np.linalg.norm(b - a_)) for a_, b in zip(points, points[1:]))
        self.lock(points, st.width, st.thick, st.skin, sides=st.sides, up=(math.sin(a), 0.0, math.cos(a)), root=st.base,
                  v=(0.04, min(0.04 + 0.075 * length, st.v_end)), upto=st.upto)

    def strands(self, table, mirror: bool = False) -> None:
        """A row of strands; mirror adds each a second time on her other side."""
        for st in table:
            self.strand(st)
            if mirror:
                self.strand(st, mirror=True)

# ---- primitives ----
    def skirt(self, rows, rect: str = "skirt", skin=None, columns: int = 18, hem=None, under: str | None = "shadow",
              upto: int = 2) -> None:
        """A skirt or robe around the body axis: rows of (height, half-width, half-depth, z of the centre) from the
        waist down. skin: fig.leg_skin(hem height) for a short skirt, fig.hang_skin() for one to the ankles (the
        default picks by the hem height). hem(az) gives extra length in inches at azimuth az (points, a longer
        back)."""
        y_top, y_hem = rows[0][0], rows[-1][0]
        skin = skin or (self.leg_skin(y_hem) if y_hem > KNEE_Y - 2.0 else self.hang_skin())
        n = self.pick(columns, max(8, round(columns * 0.6)), 6)
        grid = []
        for y, rs, rf, z in self._thin(list(rows)):
            s = (y_top - y) / (y_top - y_hem)
            points = []
            for k in range(n):
                az = -90.0 + 360.0 * k / n  # from her right side round by the front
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

# ---- Building a character ----

@dataclass
class Built:
    rig: R.Rig
    figures: list                     # one per LOD
    bodies: list                      # Mesh per LOD, without the outline
    meshes: list                      # Mesh per LOD as exported (LOD 0 with the outline shell)
    canvas: P.Canvas
    clips: list


_BUILT: dict = {}
_PAINTED: dict = {}
PREVIEW_CLIPS: set | None = None      # preview.py: bake these clips only (None: all)
_HIT_MESH: list = []


def hit_mesh() -> Mesh:
    """The bare blockout, LOD 0: every character's hit boxes and floor contact come from it."""
    if not _HIT_MESH:
        _HIT_MESH.append(M.build_blockout_mesh(M.make_skeleton(M.BLOCKOUT_JOINTS), 0, bare_hands=True).build())
    return _HIT_MESH[0]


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


def _line_colours(mod, canvas: P.Canvas):
    """The rect with the ink of a part, for mesh.ink. Skin, hair and light cloth take the dark ink, dark cloth the
    side's own bright line: a black line on black would not be seen."""
    size = canvas.img.shape[0]
    team = np.asarray(scheme(mod).team) * 255.0 / np.asarray(P.TEAM_GREY, np.float64)

    def pick(uv) -> str:
        px = np.clip((np.asarray(uv, np.float64) * size).astype(int), 0, size - 1)
        x, y = px[:, 0], px[:, 1]
        if float(canvas.body[y, x].mean()) > 0.5:
            return "outline_ink"
        colour = np.clip(canvas.img[y, x] * (1.0 + canvas.mp[y, x, 2:3] * (team - 1.0)), 0.0, 1.0)
        return "outline" if float(C.luminance(colour).mean()) < DARK_CLOTH else "outline_ink"
    return pick


def _with_ink(mod, fig: Figure, body: Mesh, canvas: P.Canvas) -> Mesh:
    """A level of detail with its ink outline."""
    pick = _line_colours(mod, canvas)
    for r in fig.mb.rims:
        r.rect = pick([fig.mb._uv(r.rect, k / 8.0, 0.5) for k in range(1, 8)])
    return ink(body, fig.mb, lambda i, p: None if i in fig._plain else pick(p.uv),
               getattr(mod, "OUTLINE", OUTLINE))


# Normals bent for cel shading, so that the edge of the shadow is one a hand would draw. The face looks up and forward
# (it is lit whole, or not at all); the hair is shaded as the ball it lies on, each lock a little on its own; a skirt
# as a standing drum, whatever its flare.
FACE_LIGHT = (0.0, 0.8, 0.35)
HAIR_BALL, HAIR_LIGHT = 0.9, (0.0, 0.35, 0.1)
SKIRT_SOFTEN = 0.8
SKIRT_LEVEL = 0.12  # a skirt's normals point at least this much up


def _in_rect(body: Mesh, rect) -> np.ndarray:
    x, y, w, h = rect
    u, v = body.uvs[:, 0] * P.SIZE, body.uvs[:, 1] * P.SIZE
    return (u >= x) & (u < x + w - 0.5) & (v >= y) & (v < y + h - 0.5)


def _unit_rows(a: np.ndarray) -> np.ndarray:
    return a / np.maximum(np.linalg.norm(a, axis=1, keepdims=True), 1e-9)


def _shading_aids(body: Mesh, rects: dict) -> None:
    normals, at = body.normals.astype(np.float64), body.positions.astype(np.float64)
    face, hair, skirt = (_in_rect(body, rects[name]) for name in ("face", "hair", "skirt"))
    normals[face] += np.array(FACE_LIGHT)
    centre = np.stack([np.zeros(hair.sum()), np.minimum(at[hair, 1], HEAD_CENTRE[1]), np.zeros(hair.sum())], axis=1)
    normals[hair] += HAIR_BALL * _unit_rows(at[hair] - centre) + np.array(HAIR_LIGHT)
    normals[skirt] += SKIRT_SOFTEN * _unit_rows(at[skirt] * np.array([1.0, 0.0, 1.0]))
    normals[skirt, 1] = np.maximum(normals[skirt, 1], SKIRT_LEVEL)
    body.normals[:] = _unit_rows(normals).astype(np.float32)


def painted(mod) -> P.Canvas:
    """A character's texture, painted once."""
    if mod.NAME not in _PAINTED:
        canvas = P.Canvas(_swatches(mod))
        mod.paint(canvas, C.rng_for(f"characters/{mod.NAME}"))
        _PAINTED[mod.NAME] = canvas
    return _PAINTED[mod.NAME]


def built(mod) -> Built:
    """Builds a character once: meshes, texture and clips."""
    if mod.NAME in _BUILT:
        return _BUILT[mod.NAME]
    if mod.TEAM not in TEAMS:
        raise ValueError(f"{mod.NAME}: TEAM must be one of {TEAMS}")
    rig, canvas = R.make_rig(mod), painted(mod)
    figures, bodies = [], []
    for lod in range(3):
        fig = Figure(rig, lod, getattr(mod, "BUILD", Build()), canvas.rects)
        mod.build(fig)
        figures.append(fig)
        bodies.append(fig.mb.build())
        _shading_aids(bodies[-1], canvas.rects)
    meshes = [_with_ink(mod, fig, body, canvas) if lod in OUTLINE_LODS else body
              for lod, (fig, body) in enumerate(zip(figures, bodies))]
    out = Built(rig, figures, bodies, meshes, canvas, R.bake_clips(mod, rig, hit_mesh(), PREVIEW_CLIPS))
    _BUILT[mod.NAME] = out
    return out


# ---- Checks ----

def _surface_team_share(body: Mesh, canvas: P.Canvas) -> float:
    tri = body.indices.reshape(-1, 3)
    p = body.positions.astype(np.float64)
    area = np.linalg.norm(np.cross(p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]]), axis=1)
    centre_uv = body.uvs[tri].mean(axis=1)
    return float((area * (canvas.team_share(centre_uv) > 0.5)).sum() / max(area.sum(), 1e-9))


def outfit_value(mod) -> float:
    """The value rule's number: the area-weighted mean luminance."""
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
        return f"outfit value {value:.2f} (a Warden's is at least {MIN_WARDEN_VALUE:g}: white, gold, light blue)"
    if mod.TEAM == "covenant" and value > MAX_COVENANT_VALUE:
        return f"outfit value {value:.2f} (a Covenant's is at most {MAX_COVENANT_VALUE:g}: black, navy, dark red)"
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
    if mod.TEAM != "none" and share < MIN_TEAM_SHARE:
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
    if value:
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
    return lines + [f"  CHECK FAILED: {p}" for p in check(mod)]


# ---- Export ----

def paint_atlas(mod) -> list[str]:
    return painted(mod).save(mod.NAME, quantise=False)


def write(mod, strict: bool = True) -> list[str]:
    """Writes models/characters/<NAME>.glb and .gqc. strict=False writes a character that fails its checks too
    (preview.py: the problems are printed, the picture still helps)."""
    b = built(mod)
    problems = check(mod)
    if strict and problems:
        raise ValueError(f"{mod.NAME}: " + "; ".join(problems))
    # An influence slot without weight names joint 0, whatever joint the module's skin function gave it.
    meshes = [(f"Body_LOD{i}",
               dataclasses.replace(m, joints=np.where(m.weights > 0, m.joints, 0).astype(m.joints.dtype)))
              for i, m in enumerate(b.meshes)]
    return M.write_skeletal(f"characters/{mod.NAME}", b.rig.sk, meshes, f"models/{mod.NAME}", b.clips, LOD_SWITCH,
                            M.character_hitboxes(hit_mesh(), b.rig.base), M.character_attachments(),
                            [e for e in CL.EVENTS if e[0] in {c[0] for c in b.clips}],
                            translate_joints=("root", "pelvis", *R.HEM))
