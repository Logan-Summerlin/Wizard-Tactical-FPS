"""Storm Oni (Ashen Covenant): a grinning half-ogre storm warlock with a ring of floating drums and lightning between
them; lavender-grey skin, ivory horns, gold eyes and one electric-blue lock are her accents. She wears a drummer's coat
over a wrapped shirt, lamellar shoulder guards and a shrine rope with paper streamers for a belt."""

import math

import numpy as np

from .. import common as C, quat as Q
from . import glove, kit, paint as P
from .rig import Dangle

NAME = "storm_oni"
TEAM = "covenant"
HOLDS = "stormcaller_staff"

BUILD = kit.Build(bust=0.95, waist=1.04, hips=1.0, shoulders=1.06, arms=1.1, legs=1.06, head=1.0)

# Her palette: the Covenant's black, navy and dark red; lavender-grey oni skin, ivory horns, gold eyes and one
# electric-blue lock as accents.
SKIN, SKIN_SHADE = (156, 136, 178), (114, 94, 142)
HAIR, HAIR_SHADE, HAIR_LIGHT = (64, 60, 92), (36, 32, 56), (142, 152, 210)
STREAK, STREAK_SHADE, STREAK_LIGHT = (40, 150, 255), (22, 86, 208), (178, 232, 255)
BLACK, BLACK_DARK, BLACK_LIGHT = P.COVENANT.cloth, P.COVENANT.cloth_shade, P.COVENANT.cloth_light
NAVY, NAVY_DARK = P.COVENANT.second, P.COVENANT.second_shade
RED = P.COVENANT.trim
IRON, IRON_DARK = P.COVENANT.metal, P.COVENANT.metal_shade
IVORY, IVORY_SHADE, HORN_TIP = (230, 218, 196), (186, 166, 146), (110, 58, 60)
BRASS, BRASS_DARK = (206, 160, 84), (124, 84, 48)
PAPER = (204, 198, 212)  # the streamers on her belt, the inner collar
IRIS = (255, 200, 40)
LACQUER = (40, 30, 34)

SWATCHES = {
    "iron": P.Swatch(IRON, spec=0.6),
    "team": P.Swatch(RED, team=True),
    "black": BLACK,
    "navy": NAVY,
    "lacquer": P.Swatch(LACQUER, spec=0.3),
    "gourd": P.Swatch((136, 40, 40), spec=0.3),
    "brass": P.Swatch(BRASS, spec=0.6),
    "paper": PAPER,
    "spark": P.Swatch((96, 196, 255), illum=1.0),
}
# Drummer's gloves: black hide, iron on the knuckles, a storm-blue stone in an iron plate, a crimson rim.
GLOVES = glove.Look(BLACK, BLACK_DARK, IRON, trim=RED, plate=IRON, gem=STREAK, buckle=BRASS, seam=IRON_DARK, team=True)

PONY = ((0.0, 73.4, -3.0), (0.0, 77.2, -6.0), (0.0, 72.4, -9.2))  # tie, crest, back
PONY_END = (0.0, 62.0, -9.8)
# The locks of the ponytail: (end, width, highest LOD, electric blue?): a crest that stands up, wings, a long fall.
PONY_LOCKS = (
    ((0.4, 82.4, -7.6), 3.2, 2, False), ((3.4, 80.6, -8.2), 2.9, 2, False), ((-3.2, 81.2, -7.8), 2.9, 2, False),
    ((5.8, 76.0, -9.4), 2.7, 1, False), ((-6.0, 77.0, -9.2), 2.7, 1, False), ((0.7, 58.8, -10.0), 4.6, 2, False),
    ((3.6, 61.8, -9.8), 4.0, 1, False), ((-3.4, 60.6, -9.8), 4.0, 1, False), ((6.2, 66.4, -9.6), 3.0, 1, False),
    ((-6.4, 65.4, -9.6), 3.0, 1, False), ((-1.8, 62.6, -10.9), 2.2, 0, True), ((2.0, 65.0, -11.0), 2.3, 0, False),
    ((7.0, 71.2, -9.4), 1.7, 0, False), ((-7.2, 71.6, -9.4), 1.7, 0, False))
KNOT_AZ = 78.0  # the belt's knot, on her left hip
TASSEL = ((7.4, 41.6, 1.4), (8.4, 31.0, 1.6))  # left tassel: joint, tip (the right one is beside it)
RING_C, RING_R = np.array([0.0, 55.0, -12.2]), 14.6
DRUM_ANGLES = (6.0, 36.0, 64.0, 116.0, 144.0, 174.0)   # degrees round the ring from her left (0) over the top
DRUM_R, DRUM_DEPTH = 2.35, 1.0


def _ring_point(deg: float) -> np.ndarray:
    a = math.radians(deg)
    return RING_C + RING_R * np.array([math.cos(a), math.sin(a), 0.0])


def _drum_centre(deg: float) -> np.ndarray:
    a = math.radians(deg)
    return _ring_point(deg) + 1.9 * np.array([math.cos(a), math.sin(a), 0.0])


JOINTS = [
    ("pony_1", "head", PONY[0], Dangle(stiffness=80.0, damping=5.0, hang=0.15, limit=25.0, radius=1.2)),
    ("pony_2", "pony_1", PONY[1], Dangle(stiffness=55.0, damping=4.5, hang=0.35, limit=35.0, radius=1.4)),
    ("pony_3", "pony_2", PONY[2], Dangle(tip=PONY_END, stiffness=45.0, damping=4.0, hang=0.55, limit=40.0,
                                         radius=1.4)),
    ("tassel_l", "pelvis", TASSEL[0], Dangle(tip=TASSEL[1], stiffness=50.0, damping=4.5, hang=0.85, limit=50.0)),
    ("tassel_r", "pelvis", (TASSEL[0][0] - 0.2, TASSEL[0][1], TASSEL[0][2] - 1.6),
     Dangle(tip=(TASSEL[1][0] - 0.1, TASSEL[1][1] + 1.5, TASSEL[1][2] - 1.9), stiffness=55.0, damping=4.5, hang=0.85,
            limit=50.0)),
] + [
    (f"drum_{i}", "chest", tuple(_ring_point(a)),
     Dangle(tip=tuple(_drum_centre(a)), stiffness=110.0 + 14.0 * i, damping=3.5, hang=0.0, limit=22.0, radius=2.2))
    for i, a in enumerate(DRUM_ANGLES)
]

# Brash: chin up, head cocked, chest out.
STANCE = {"head": Q.chain(Q.rx(-1.5), Q.rz(-5.0)), "chest": Q.rx(-3.0)}


def _unit(v) -> np.ndarray:
    v = np.asarray(v, np.float64)
    return v / max(float(np.linalg.norm(v)), 1e-9)


def _radial(az: float) -> np.ndarray:
    a = math.radians(az)
    return np.array([math.sin(a), 0.0, math.cos(a)])


def _spike(fig: kit.Figure, az, y, length, lift, back, width, upto=2) -> None:
    """A wild lock of the mane: from the skull outward, back and up or down in a bow, its tip flicked the other way."""
    d = _unit(_radial(az) + np.array([0.0, lift, -back]))
    root = fig.head_point(az, y, -0.2)
    side = _unit(np.cross(d, (0.0, 1.0, 0.0))) if abs(d[1]) < 0.95 else np.array([1.0, 0.0, 0.0])
    up = _unit(np.cross(side, d))
    path = [root, root + d * length * 0.35 + up * 0.13 * length, root + d * length * 0.72 + up * 0.10 * length,
            root + d * length - up * 0.10 * length]
    fig.lock(path, width, 0.42 * width, "head", up=tuple(up), root=0.7, v=(0.04, 0.9), upto=upto)


# (az, root height, length, lift, back, width): wild locks at the temples, behind the ears and at the nape.
MANE = (
    (92, 69.4, 6.2, 0.30, 0.35, 2.8), (-92, 69.0, 5.6, 0.22, 0.30, 2.9), (104, 67.2, 6.4, -0.30, 0.40, 2.9),
    (-104, 67.4, 6.6, -0.22, 0.45, 2.8), (116, 65.4, 5.4, -0.80, 0.40, 2.7), (-116, 65.6, 5.8, -0.70, 0.45, 2.7),
    (126, 69.8, 5.4, 0.50, 0.70, 2.4), (-126, 70.0, 5.0, 0.55, 0.70, 2.4), (134, 64.8, 5.8, -1.0, 0.45, 2.9),
    (-134, 65.0, 5.4, -1.0, 0.50, 2.9), (152, 64.6, 5.0, -1.4, 0.35, 2.8), (-152, 64.4, 5.6, -1.3, 0.35, 2.8),
    (171, 64.6, 5.6, -1.6, 0.30, 2.8), (-171, 64.6, 4.6, -1.7, 0.30, 2.6), (80, 71.0, 4.6, 1.0, 0.35, 2.2),
    (-80, 71.0, 5.0, 0.9, 0.35, 2.2),
)
S = kit.Strand
# The fringe: an under-layer, then jagged strands of every width, open in the middle for the electric-blue lock.
BANGS_BACK = [S(az, tip, sweep=sw, width=3.0, thick=0.7, lift=0.35, v_end=0.62, upto=2) for az, tip, sw in
              ((-58, 65.8, -5), (-34, 67.8, -6), (-10, 68.4, -3), (14, 68.6, 4), (36, 67.8, 6), (58, 65.6, 5))]
BANGS = [S(az, tip, sweep=sw, width=w, thick=0.95, lift=lift, flick=fl, v_end=0.62, upto=1 if w > 2.15 else 0)
         for az, tip, sw, w, lift, fl in (
             (-66, 60.8, -3, 2.3, 0.8, 0.9), (-54, 64.8, -9, 2.2, 1.0, 0.5), (-41, 66.6, -10, 2.5, 1.1, 0.2),
             (-27, 67.1, -8, 2.6, 1.2, 0.1), (-13, 67.3, -7, 2.3, 1.25, 0.1), (-34, 68.0, -17, 1.1, 1.5, 0.3),
             (-3, 67.4, -4, 1.7, 1.3, 0.2), (22, 67.4, 8, 2.2, 1.25, 0.1), (33, 67.0, 9, 2.6, 1.15, 0.1),
             (46, 66.4, 11, 2.3, 1.05, 0.3), (57, 64.4, 8, 2.2, 0.9, 0.5), (67, 60.4, 3, 2.3, 0.8, 0.9),
             (38, 68.2, 18, 1.1, 1.5, 0.3))]
# Over the ears, down to the jaw; mirrored.
SIDES = [S(82, 63.4, sweep=5, width=2.8, thick=1.0, lift=0.7, flick=0.8, root=71.2, v_end=0.7),
         S(103, 64.6, sweep=8, width=3.0, thick=1.0, lift=0.75, flick=1.2, root=71.0, v_end=0.7, upto=0)]


def _streak(fig: kit.Figure) -> None:
    """The electric-blue lock: one broad strand that falls between her eyes, a thin one that springs off it."""
    for az, tip, sweep, width, lift, upto in ((7.5, 65.3, -6.0, 2.0, 1.45, 2), (14.0, 67.6, 6.0, 1.2, 1.6, 0)):
        off = lambda t: 0.6 + lift * math.sin(math.pi * t ** 0.8)
        path = [fig.head_point(az + sweep * t ** 1.5, 71.8 + (tip - 71.8) * t, off(t))
                for t in (0.0, 0.25, 0.5, 0.75, 1.0)]
        fig.lock(path, width, 0.9, "head", rect="sleeve", root=0.75, v=(0.02, 0.8), upto=upto)


def _ponytail(fig: kit.Figure) -> None:
    """A high ponytail: the hair swept up to a crimson cord on the crown, a crest of spikes that stand up over it and a
    long jagged fall behind her head."""
    skin = fig.chain_skin("head", "pony_1", "pony_2", "pony_3")
    tie = np.array(PONY[0])
    for k, az in enumerate((180, 157, 203, 134, 226)):  # the swept-up back hair into the tie
        root, mid = fig.head_point(az, 65.2, 0.5), fig.head_point(az, 69.4, 0.95 + 0.25 * (k % 2))
        fig.lock([root, mid, tie + (0.0, -0.3, 0.0)], 4.2, 1.3, "head", up=tuple(_radial(az)), root=1.0,
                 v=(0.34, 0.05), upto=2 if az == 180 else 1)
    axis = _unit(np.array([0.0, 0.85, -0.55]))
    for at, r, rect, upto in ((0.0, 1.5, "team", 2), (0.75, 1.62, "team", 0), (1.5, 1.45, "brass", 0)):  # the cord
        c = tie + axis * at
        fig.tube([fig.ring(c - axis * 0.34, 0.8 * r, 0.8 * r, 0.0, skin), fig.ring(c, r, r, 0.5, skin),
                  fig.ring(c + axis * 0.34, 0.8 * r, 0.8 * r, 1.0, skin)], 8, axis, (0, 0, -1), rect, upto=upto)
    root = tie + axis * 1.4
    for end, width, upto, blue in PONY_LOCKS:
        e = np.array(end)
        if e[1] > 74.0:  # the crest: up, then out
            path = [root, root + (e - root) * (0.4, 0.55, 0.25), root + (e - root) * (0.75, 0.9, 0.65), e]
        else:            # the fall: over a bow and down
            path = [root, (0.30 * e[0], 78.6, -6.4), (0.72 * e[0], 0.45 * e[1] + 42.0, -9.6),
                    (0.80 * e[0], 0.75 * e[1] + 17.0, e[2] + 0.1), e]
        across = _unit(np.cross(e - root, (1.0, 0.0, 0.0)))
        fig.lock(path, width, 0.5 * width, skin, rect="sleeve" if blue else "hair", up=tuple(across), root=0.6,
                 v=(0.05, 0.95), upto=upto)


def _horn(fig: kit.Figure, sgn: float, broken: bool) -> None:
    """A horn that bows out and forward. The right one is snapped off: an iron band and a crimson cord hold it."""
    base = fig.head_point(sgn * 36, 71.2, -0.6)
    path = [base, base + (sgn * 1.0, 2.7, -0.5), base + (sgn * 2.2, 5.4, -0.5), base + (sgn * 3.2, 8.0, 0.2),
            base + (sgn * 3.3, 10.6, 1.6)]
    radii = [(1.55, 1.6), (1.3, 1.36), (0.98, 1.02), (0.56, 0.6), (0.0, 0.0)]
    if broken:  # a splinter is left
        path = path[:3] + [base + (sgn * 2.5, 6.3, -0.2), base + (sgn * 2.2, 7.4, -0.7)]
        radii = radii[:3] + [(0.8, 0.84), (0.0, 0.0)]
    fig.sweep(path, radii, "headgear", "head", sides=8, v=(0.0, 0.72 if broken else 1.0))
    at = lambda t: np.array([np.interp(t, range(len(path)), [q[k] for q in path]) for k in range(3)])
    size = lambda t: float(np.interp(t, range(len(radii)), [r[0] for r in radii]))
    bands = ((0.5, 0.14, "iron", 1), (1.15, 0.2, "team", 1), (1.45, 0.16, "team", 0)) if broken else (
        (0.62, 0.14, "brass", 1), (1.0, 0.07, "brass", 0))
    for t, half, rect, upto in bands:
        ring = [size(t - half) + 0.12, size(t) + 0.24, size(t + half) + 0.1]
        fig.sweep([at(t - half), at(t), at(t + half)], ring, rect, "head", sides=8, smooth_angle=44.0,
                  cap_start=False, cap_end=False, upto=upto)
    if broken:  # the loose ends of the cord
        p = at(1.3) + (sgn * 0.9, 0.0, 0.6)
        for dx, length in ((1.2, 3.6), (0.5, 2.6)):
            fig.lock([p, p + (sgn * dx * 0.8, -0.3 * length, 0.5), p + (sgn * dx, -length, 0.4)], 0.8, 0.4, "head",
                     rect="team", root=1.0, v=(0.5, 0.5), upto=1 if dx > 1.0 else 0)


def _ears(fig: kit.Figure) -> None:
    """Pointed oni ears poking out of the mane, each with a brass ring."""
    for side, sgn in fig.sides:
        root = fig.head_point(sgn * 88, 66.4, -0.3)
        path = [root, root + (sgn * 1.7, 0.8, -0.5), root + (sgn * 3.4, 2.1, -1.3)]
        fig.lock(path, 2.1, 0.7, "head", rect="skin", up=(0, 0, 1), root=1.0, upto=0)
        c = root + (sgn * 1.0, -1.1, 0.25)
        ring = [c + (0.55 * math.sin(a), 0.62 * math.cos(a), 0.0) for a in np.linspace(0.0, 2.0 * math.pi, 9)]
        fig.sweep(ring, 0.13, "brass", "head", sides=4, up=(0, 0, 1), smooth_angle=44.0, upto=0)


def _head(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.5, hairline=70.4, temple=60.0, ear=80.0, nape=64.0, flare=0.3)
    for az, y, length, lift, back, width in MANE:
        far = 2 if abs(az) in (104, 134, 171) else 1 if width > 2.65 else 0
        _spike(fig, az, y, length, lift, back, width, upto=far)
    fig.strands(BANGS_BACK)
    fig.strands(BANGS)
    fig.strands(SIDES, mirror=True)
    _streak(fig)
    _ponytail(fig)
    _ears(fig)
    _horn(fig, 1.0, broken=False)
    _horn(fig, -1.0, broken=True)


TRIM_V = 0.68  # below here the coat skirt's rect is a trim: brass, crimson with a lightning line, brass, black
COAT_TOP, COAT_WAIST = 60.0, 41.6
# (height, half-angle of the front opening, inches off the body)
COAT_ROWS = ((60.0, 60.0, 0.5), (59.0, 52.0, 0.55), (57.6, 42.0, 0.6), (55.0, 31.0, 0.55), (52.0, 21.0, 0.5),
             (48.5, 12.0, 0.55), (45.0, 7.0, 0.6), (41.6, 5.0, 0.65))


def _coat_skin(fig: kit.Figure):
    def skin(p):
        x, y = float(p[0]), float(p[1])
        if y > 53.0 and abs(x) > 5.0:
            side = "l" if x > 0 else "r"
            return fig.skin("chest", f"clavicle_{side}", 1.0 - 0.5 * min(1.0, (abs(x) - 5.0) / 2.5))
        if y > 50.0:
            return fig.skin("chest")
        return fig.skin("chest", "spine", float(np.clip((y - 44.0) / 6.0, 0.0, 1.0)))
    return skin


def _coat(fig: kit.Figure) -> None:
    """The sleeveless coat, open in a V down to the belt, faced with the lightning trim; under it the crossed collars
    of her shirt."""
    skin, centre = _coat_skin(fig), (0.0, 51.0, 0.0)
    n, table = fig.pick(18, 10, 6), fig._thin(list(COAT_ROWS))
    rows = []
    if fig.lod == 2:  # its few corners must not cut into the body
        table = [(y, opening, out + 0.7) for y, opening, out in table]
    for y, opening, out in table:
        v = (COAT_TOP - y) / (COAT_TOP - COAT_WAIST)
        rows.append((v, [fig.torso_point(opening + (360.0 - 2.0 * opening) * k / n, y, out) for k in range(n + 1)]))
    fig.grid(rows, "cloak", skin, outward=centre)
    for sgn in (1.0, -1.0):  # the facing: v runs across it, u along it
        inner = [fig.torso_point(sgn * opening, y, out + 0.2) for y, opening, out in table]
        wide = [opening + 24.0 - 0.45 * (COAT_TOP - y) for y, opening, _ in table]
        outer = [fig.torso_point(sgn * az, y, out + 0.22) for az, (y, _, out) in zip(wide, table)]
        fig.grid([(1.0, inner), (TRIM_V, outer)], "extra_b", skin, outward=centre)
    if fig.lod < 2:
        _shirt_collar(fig)
    _collar(fig)
    _coat_skirt(fig)


# The crossed collar of her shirt: (azimuth, height) of the edge of its left side, which lies over the right one: from
# the neck past the pit of the throat and on under the coat.
SHIRT_EDGE = ((72.0, 60.3), (52.0, 60.0), (35.0, 59.4), (20.0, 58.4), (7.0, 57.1), (-8.0, 54.9), (-21.0, 52.2),
              (-30.0, 49.6))


def _shirt_collar(fig: kit.Figure) -> None:
    """Two folded bands on either side of the neck, a pale one inside a crimson one."""
    for sgn, out, count in ((-1.0, 0.28, 5), (1.0, 0.36, len(SHIRT_EDGE))):
        for near, far, rect, up, end in ((0.0, 0.75, "paper", 0.05, min(count, 7)), (0.75, 2.1, "team", 0.03, count)):
            rows = [(v, [fig.torso_point(sgn * (az + 5.0 * d), y - 0.75 * d, out + up) for az, y in SHIRT_EDGE[:end]])
                    for v, d in ((0.0, near), (1.0, far))]
            fig.grid(rows, rect, "chest", outward=(0.0, 55.0, 0.0), upto=0 if rect == "paper" else 1)


def _collar(fig: kit.Figure) -> None:
    """A stiff collar that stands up round the back of the neck, in the trim of the coat, lined in black."""
    n = fig.pick(12, 7, 5)
    rows = []
    for v, y, rr in ((1.0, 59.5, 3.4), (TRIM_V, 63.0, 4.1)):
        pts = []
        for k in range(n + 1):
            a = math.radians(66.0 + 228.0 * k / n)
            up = 0.0 if v == 1.0 else 1.0
            pts.append((rr * 1.2 * math.sin(a), y - 0.9 * math.cos(a) * up, -0.1 + rr * math.cos(a)))
        rows.append((v, pts))
    fig.grid(rows, "extra_b", "chest", outward=(0.0, 61.0, 0.0), back_rect="black", smooth_angle=44.0)


# A shoulder guard's lames, shoulder to elbow: (from, to along the arm, inches off it).
LAMES = ((4.9, 8.0, 0.9), (7.3, 10.4, 1.3), (9.7, 12.7, 1.65), (12.0, 14.9, 2.0))


def _shoulder_guard(fig: kit.Figure, side: str, sgn: float) -> None:
    """Four lacquered lames laced in crimson that hang over the upper arm, each over the next, and the cord that ties
    them to the coat."""
    part, n = f"arm_{side}", fig.pick(11, 7, 4)
    for k, (lo, hi, out) in enumerate(LAMES):
        if fig.lod == 2 and k % 2:
            continue
        rows = []
        for v, x, off in ((0.0, lo, out - 0.25), (0.5, (lo + hi) / 2.0, out + 0.15), (1.0, hi, out + 0.3)):
            across, deep, z = fig.radius(part, x)
            ring = []
            for a in np.linspace(math.radians(-104.0), math.radians(104.0), n):
                ring.append((sgn * (x + 0.35 * v * math.cos(a)), kit.SHOULDER_Y + (across + off) * math.cos(a),
                             z + (deep + off) * math.sin(a)))
            rows.append((v, ring))
        skin = (f"upper_arm_{side}", f"clavicle_{side}", min(1.0, 0.5 + 0.2 * k))
        fig.grid(rows, "extra_a", skin, outward=(sgn * (lo + hi) / 2.0, kit.SHOULDER_Y - 1.0, 0.0), back_rect="black",
                 smooth_angle=44.0)
    for z in (1.3, -1.3):  # crimson bows on the strap
        knot = np.array([sgn * 5.6, 61.0, z])
        for dx in (0.95, -0.95):
            fig.sweep([knot, knot + (dx * 0.6, 0.5, 0.3 * dx), knot + (dx, 0.05, 0.5 * dx)], [0.12, 0.36, 0.1], "team",
                      f"clavicle_{side}", sides=4, up=(0, 1, 0), smooth_angle=30.0, upto=0)


# The coat below the belt: (height, half-width, half-depth, z of the centre), a front and a back panel with slits at
# the sides.
COAT_SKIRT = ((42.6, 5.7, 4.3, 0.1), (38.6, 9.0, 6.6, 0.0), (35.0, 10.5, 7.7, -0.2), (31.6, 11.4, 8.3, -0.4))
SLIT = 14.0  # half-angle of each side slit


def _coat_skirt(fig: kit.Figure) -> None:
    skin = fig.leg_skin(COAT_SKIRT[-1][0])
    n = fig.pick(14, 6, 4)
    y_top, y_hem = COAT_SKIRT[0][0], COAT_SKIRT[-1][0]
    for lo, hi, back in ((-90.0 + SLIT, 90.0 - SLIT, 0.0), (90.0 + SLIT, 270.0 - SLIT, 1.6)):
        rows = []
        for y, rs, rf, z in fig._thin(list(COAT_SKIRT)):
            s = (y_top - y) / (y_top - y_hem)
            pts = []
            for k in range(n + 1):
                a = math.radians(lo + (hi - lo) * k / n)
                pts.append((rs * math.sin(a), y - back * s, z + rf * math.cos(a)))
            rows.append((s, pts))
        fig.grid(rows, "extra_b", skin, outward=(0.0, 37.0, 0.0), back_rect="black", smooth_angle=44.0)


def _coat_point(az: float, y: float, out: float) -> np.ndarray:
    """A point on the coat below the belt, `out` inches off it."""
    ys = [-r[0] for r in COAT_SKIRT]
    rs, rf, z = (float(np.interp(-y, ys, [r[k] for r in COAT_SKIRT])) for k in (1, 2, 3))
    a = math.radians(az)
    return np.array([(rs + out) * math.sin(a), y, z + (rf + out) * math.cos(a)])


def _rope_ring(fig: kit.Figure) -> None:
    """The shrine rope round her waist: two thick strands twisted round each other."""
    if fig.lod:
        fig.shell("torso", 41.0, 44.4, "team", offset=lambda s: 0.9 + 0.8 * math.sin(math.pi * s), sides=16)
        return
    turns, count = 7.0, 35
    for phase in (0.0, math.pi):
        path = []
        for k in range(count + 1):
            az, th = 360.0 * k / count + KNOT_AZ, 2.0 * math.pi * turns * k / count + phase
            path.append(fig.torso_point(az, 42.7 + 0.62 * math.sin(th), 1.35 + 0.55 * math.cos(th)))
        fig.sweep(path, 0.84, "team", ("spine", "pelvis", 0.5), sides=5, smooth_angle=44.0, cap_start=False,
                  cap_end=False)


# A streamer's folds, down its middle: (inches down, across, out), for one 5.2 inches long.
STREAMER = ((0.0, 0.0, 0.0), (1.4, -0.6, 0.22), (1.15, 0.25, 0.0), (2.65, -0.35, 0.22), (2.4, 0.5, 0.0),
            (3.95, -0.1, 0.22), (3.7, 0.75, 0.0), (5.2, 0.15, 0.22))


def _streamer(fig: kit.Figure, az: float, length: float) -> None:
    """A folded paper streamer that hangs from the rope like a bolt of lightning."""
    a = math.radians(az)
    across, out = np.array([math.cos(a), 0.0, -math.sin(a)]), np.array([math.sin(a), 0.0, math.cos(a)])
    rows = []
    for k, (down, x, z) in enumerate(STREAMER):
        y = 41.4 - down * length / 5.2
        at = _coat_point(az, y, 0.6 + z) + across * x
        rows.append((k / (len(STREAMER) - 1), [at + across * 0.62, at - across * 0.62]))
    fig.grid(rows, "paper", fig.leg_skin(COAT_SKIRT[-1][0]), outward=_coat_point(az, 38.0, 0.0) - out * 5.0,
             back_rect="paper", smooth_angle=15.0, upto=0)


def _belt(fig: kit.Figure) -> None:
    """The rope belt, knotted on her left hip with two tassels, hung with paper streamers and a gourd."""
    _rope_ring(fig)
    for az, length in ((-34.0, 6.0), (2.0, 7.0), (36.0, 6.0), (150.0, 6.5), (210.0, 6.5)):
        _streamer(fig, az, length)
    knot = fig.torso_point(KNOT_AZ, 42.8, 2.2)
    fig.gem(knot, 1.6, "team", "pelvis", axis=(1, 0, 0), length=0.9, sides=7)
    for dy, dz in ((1.5, 2.0), (1.5, -2.0), (-0.4, 2.7), (-0.4, -2.7)):  # the loops of the knot
        fig.lock([knot, knot + (0.9, dy, dz * 0.7), knot + (0.5, dy * 0.6, dz)], 1.5, 1.2, "pelvis", rect="team",
                 sides=5, up=(1, 0, 0), root=0.8, v=(0.5, 0.5), upto=1 if dy > 0 else 0)
    for side in ("l", "r"):
        joint = f"tassel_{side}"
        skin, top, tip = fig.chain_skin("pelvis", joint), np.array(fig.pos(joint)), np.array(fig.rig.dangles[joint][1])
        fig.sweep([top + (tip - top) * t for t in (0.0, 0.35, 0.62)], 0.38, "team", skin, sides=5, upto=1)
        collar = [top + (tip - top) * t for t in (0.58, 0.62, 0.70, 0.73)]
        fig.sweep(collar, [0.5, 0.85, 0.85, 0.6], "brass", skin, sides=7, smooth_angle=44.0, upto=1)
        for k in range(fig.pick(4, 3, 1)):  # the tassel's strands
            a = 2.0 * math.pi * k / fig.pick(4, 3, 1)
            spread = np.array([math.sin(a), 0.0, math.cos(a)]) * (0.0 if fig.lod == 2 else 1.0)
            fig.lock([top + (tip - top) * 0.70, top + (tip - top) * 0.88 + spread * 0.75, tip + spread * 0.95],
                     1.3 if fig.lod < 2 else 2.4, 1.0, skin, rect="team", sides=4, root=0.6, v=(0.5, 0.5))
    _gourd(fig)


def _gourd(fig: kit.Figure) -> None:
    """A lacquered gourd of something strong that hangs from the rope on her right hip."""
    top, low = fig.torso_point(-74.0, 41.8, 2.4), _coat_point(-74.0, 35.4, 1.6)
    d, skin = _unit(low - top), ("pelvis", "thigh_r", 0.75)
    shape = ((0.0, 0.34), (0.7, 0.36), (1.2, 0.8), (1.9, 0.95), (2.6, 0.7), (3.0, 0.72), (3.9, 1.3), (4.9, 1.35),
             (5.6, 0.8), (5.8, 0.0))
    fig.sweep([top + d * t for t, _ in shape], [r for _, r in shape], "gourd", skin, sides=8, smooth_angle=44.9, upto=1)
    fig.sweep([top - d * 0.45, top + d * 0.2], 0.46, "brass", skin, sides=6, upto=0)
    fig.sweep([top + d * 2.6, top + d * 3.0], 0.92, "team", skin, sides=8, upto=0)


def _trouser_leg(fig: kit.Figure, side: str, sgn: float) -> None:
    th, sh = f"thigh_{side}", f"shin_{side}"
    rows = ((39.0, 3.9, 4.6, 0.0, ("pelvis", th, 0.6)), (36.0, 4.2, 5.0, 0.1, (th, "pelvis", 0.8)),
            (28.5, 5.0, 5.4, 0.25, th), (21.6, 5.2, 5.6, 0.4, (th, sh, 0.55)),
            (18.2, 4.9, 4.7, -0.2, (sh, th, 0.8)), (16.2, 3.6, 3.3, -0.3, sh), (15.6, 2.6, 2.8, -0.2, sh))
    rings = [fig.ring((sgn * (kit.HIP_X + 0.5 * min(1.0, (39.0 - y) / 8.0)), y, z), rs, rf, (39.0 - y) / 23.4, sk)
             for y, rs, rf, z, sk in rows]
    fig.tube(rings, 14, (0, -1, 0), (0, 0, 1), "skirt", cap_end="navy")
    cuff = [fig.ring((sgn * (kit.HIP_X + 0.5), y, -0.25), r, 0.94 * r, 0.5, sh)
            for y, r in ((16.6, 3.3), (15.9, 3.7), (15.2, 3.0))]
    fig.tube(cuff, 12, (0, -1, 0), (0, 0, 1), "team", upto=1)


def _trousers(fig: kit.Figure) -> None:
    fig.shell("torso", 33.2, 45.0, "skirt", offset=0.45, sides=12, v=(0.0, 0.25))
    for side, sgn in fig.sides:
        _trouser_leg(fig, side, sgn)


def _limbs(fig: kit.Figure) -> None:
    """Wrapped forearms and calves under lamellar plates, laced sandals over split-toed socks."""
    for side, sgn in fig.sides:
        _shoulder_guard(fig, side, sgn)
        arm, leg, x = f"arm_{side}", f"leg_{side}", sgn * kit.HIP_X
        fig.shell(arm, 19.4, 27.6, "arm", offset=lambda s: 0.2 + 0.12 * math.sin(math.pi * s), sides=10, v=(0.6, 1.0),
                  upto=0)
        plate = []
        for v, at in ((0.0, 19.6), (0.5, 22.6), (1.0, 25.6)):
            across, deep, z = fig.radius(arm, at)
            plate.append((v, [(sgn * (at + 0.5 * math.cos(a) * (v - 0.5)),
                               kit.SHOULDER_Y + (across + 0.55) * math.cos(a), z + (deep + 0.55) * math.sin(a))
                              for a in np.linspace(-1.15, 1.15, 6)]))
        fig.grid(plate, "extra_a", f"forearm_{side}", outward=(sgn * 22.0, kit.SHOULDER_Y - 2.0, 0.0),
                 smooth_angle=44.0, back_rect="black", u=(0.0, 0.5), upto=0)
        for v0, top, low in ((0.0, 14.6, 10.4), (1.0, 11.0, 5.4)):  # the shin guard's two plates
            guard = []
            for v, y in ((0.0, top), (0.5, (top + low) / 2.0), (1.0, low)):
                across, deep, z = fig.radius(leg, y)
                off = 0.75 - 0.2 * v0 + 0.15 * v
                guard.append((v, [(x + (across + off) * math.sin(a), y - 0.5 * math.cos(a) * v, z + (deep + off) *
                                   math.cos(a)) for a in np.linspace(-1.2, 1.2, 7)]))
            fig.grid(guard, "extra_a", f"shin_{side}", outward=(x, 10.0, -2.0), smooth_angle=44.0, back_rect="black",
                     u=(0.0, 0.5), upto=1)
        foot = f"foot_{side}"
        fig.box((x, 0.38, 2.0), (1.85, 0.38, 5.2), "lacquer", foot)              # sandal sole
        for dx in (1.6, -1.6):  # the thong: from between the toes over the instep to either side
            strap = [(x, 1.5, 5.6), (x + 0.5 * dx, 2.5, 4.0), (x + 0.95 * dx, 2.6, 2.2), (x + 1.12 * dx, 1.0, 0.6)]
            fig.sweep(strap, (0.36, 0.2), "team", foot, sides=5, up=(0, 1, 0), smooth_angle=44.0, upto=0)
        across, deep, z = fig.radius(leg, 4.4)
        ankle = [(x + (across + 0.5) * math.sin(a), 4.5, z + (deep + 0.5) * math.cos(a))
                 for a in np.linspace(0.0, 2.0 * math.pi, 11)]
        fig.sweep(ankle, 0.26, "team", foot, sides=4, up=(0, 1, 0), smooth_angle=44.0, cap_start=False, cap_end=False,
                  upto=0)


def _drums(fig: kit.Figure) -> None:
    """A blackened iron half-ring behind the shoulders carrying six small thunder drums, each bobbing on its own joint;
    lightning jumps from one to the next."""
    arc = [_ring_point(a) for a in np.linspace(-4.0, 184.0, fig.pick(15, 13, 6))]
    fig.sweep(arc, fig.pick(0.32, 0.32, 0.45), "iron", "chest", sides=4, up=(0, 0, 1))
    for i, a in enumerate(DRUM_ANGLES):
        joint = f"drum_{i}"
        c = _drum_centre(a)
        rings = [fig.ring(c + (0, 0, -DRUM_DEPTH), DRUM_R * 0.9, DRUM_R * 0.9, 0.0, joint),
                 fig.ring(c, DRUM_R, DRUM_R, 0.5, joint),
                 fig.ring(c + (0, 0, DRUM_DEPTH), DRUM_R * 0.9, DRUM_R * 0.9, 1.0, joint)]
        fig.tube(rings, 13, (0, 0, 1), (0, 1, 0), "brim", cap_start="extra_c", cap_end="extra_c")
        stem = [_ring_point(a), _ring_point(a) + (c - _ring_point(a)) * 0.6]
        fig.sweep(stem, 0.4, "iron", fig.chain_skin(joint), sides=4, upto=0)
    for a, b in ((0, 1), (1, 2), (2, 3), (3, 4), (4, 5)):
        _bolt(fig, _drum_centre(DRUM_ANGLES[a]), _drum_centre(DRUM_ANGLES[b]))


def _bolt(fig: kit.Figure, start, end) -> None:
    """A jagged bolt of lightning between two drums."""
    along = end - start
    side = _unit(np.cross(along, (0.0, 0.0, 1.0)))
    count = 5 if np.linalg.norm(along) < 11.0 else 9
    path = [start + along * k / (count - 1) + side * (0.0 if k in (0, count - 1) else 0.85 * (-1.0) ** k)
            for k in range(count)]
    with fig.no_outline():
        fig.sweep(path, [(0.12 + 0.12 * (k % 2), 0.12) for k in range(count)], "spark", "chest", sides=4,
                  smooth_angle=20.0, cap_start=False, cap_end=False, upto=1)


TORSO_LO = 44.0  # the trousers cover the body below


def _body(fig: kit.Figure) -> None:
    """The body, without what the clothes hide."""
    fig.shell("torso", TORSO_LO, 60.4, "torso", sides=(26, 14, 6), cap_hi="skin")
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.shell(f"arm_{side}", 5.4, kit.ARM_END, "arm", sides=(13, 8, 4))
        fig.hand(side)
        fig.shell(f"leg_{side}", 3.8, 17.0, "leg", sides=(14, 8, 4))
        fig.foot(side)


def build(fig: kit.Figure) -> None:
    _body(fig)
    _head(fig)
    _coat(fig)
    _trousers(fig)
    _belt(fig)
    _limbs(fig)
    _drums(fig)


def _trim(canvas: P.Canvas, name: str, mask, colour) -> None:
    """Something laid over a rect in its own colour, also where the rect is the team's cloth."""
    canvas.px(name)[...] = P.mix(canvas.px(name), colour, mask)
    canvas.masks(name)[..., 2] *= 1.0 - np.asarray(mask, np.float32)


def _brass_line(canvas: P.Canvas, name: str, x, at: float, half: float) -> None:
    """A brass edge across a rect: a light line with a dark one beside it."""
    _trim(canvas, name, P.line(x, at + 0.9 * half, half, 0.3 * half), BRASS_DARK)
    _trim(canvas, name, P.line(x, at, half, 0.3 * half), BRASS)


def _wraps(u, v, count: float):
    """Bandages wound round a limb: (the shadow under each turn's edge, the light on it)."""
    turn = (v * count + 0.6 * u) % 1.0
    return P.line(turn, 0.06, 0.08, 0.03), P.edge(turn, 0.72, 0.03)


FIELD, FIELD_SHADE = (205, 205, 205), (150, 150, 150)  # crimson cloth and its folds, before the team colour


def _paint_body(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    u, v = canvas.uv("torso")  # a navy wrapped shirt, open in a small V under the crossed collars
    y, az = 60.4 - v * (60.4 - TORSO_LO), np.abs(u - 0.5) * 360.0
    img = P.flat(u, SKIN)
    edge = np.interp(az, [a for a, _ in SHIRT_EDGE[4::-1]], [h for _, h in SHIRT_EDGE[4::-1]])
    shirt = P.edge(edge - y, 0.45, 0.05)
    img = P.mix(img, NAVY, shirt)
    img = P.mix(img, NAVY_DARK, shirt * P.line((y * 0.62 + az * 0.012) % 1.0, 0.5, 0.06, 0.03))
    canvas.put("torso", img)
    canvas.set_body("torso", 1.0 - shirt)
    for name, start, count in (("arm", (19.4 - 5.4) / (28.6 - 5.4), 19.0), ("leg", 0.0, 9.0)):
        u, v = canvas.uv(name)
        on = P.edge(v, start, 0.002)
        shadow, light = _wraps(u, v, count)
        cloth = P.mix(P.mix(P.flat(u, BLACK), BLACK_LIGHT, 0.6 * light), BLACK_DARK, shadow)
        canvas.px(name)[...] = P.mix(canvas.px(name), cloth, on)
        canvas.set_body(name, 1.0 - on)
    glove.paint(canvas, GLOVES)
    u, v = canvas.uv("foot")  # black split-toed socks with brass hooks at the heel
    x = np.abs(u - 0.5)
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.edge(x, 0.34, 0.004))
    img = P.mix(img, BLACK_DARK, P.line(u, 0.46, 0.012) * P.band(v, 0.74, 1.0))
    img = P.mix(img, BLACK_LIGHT, P.line(u, 0.495, 0.006) * P.band(v, 0.74, 1.0))
    canvas.put("foot", img)


def _paint_face(canvas: P.Canvas) -> None:
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR, iris=IRIS, iris_dark=(206, 96, 20),
                                iris_light=(255, 244, 160), eye_shape="cat", eye_size=1.06, pupil="slit",
                                lash=(26, 20, 32), lash_weight=1.3, eyeshadow=(118, 58, 116), brow="stern",
                                brow_colour=HAIR_SHADE, mouth="line", lip=SKIN_SHADE, blush=0.4,
                                blush_colour=(222, 130, 172), hairline=4.3))
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    img = _grin(canvas.px("face"), X, Y)
    for side in (-1.0, 1.0):  # wedge-shaped brows that rise to the outer end
        brow = [(side * 1.0, 1.78), (side * 1.9, 1.98), (side * 3.0, 2.34), (side * 3.5, 2.36)]
        img = P.mix(img, HAIR_SHADE, P.stroke(X, Y, brow, [0.14, 0.3, 0.2, 0.02]))
    canvas.px("face")[...] = img
    paint = np.zeros_like(u)  # war paint: two brush strokes on each cheek in the team colour
    for side in (-1.0, 1.0):
        for y, reach in ((-1.16, 4.3), (-1.68, 3.9)):
            paint = np.maximum(paint, P.stroke(X, Y, [(side * 2.3, y), (side * 3.2, y + 0.16), (side * reach, y + 0.4)],
                                               [0.05, 0.3, 0.12]))
    canvas.set_team("face", paint, keep_shading=False)


def _grin(img, X, Y):
    """A wide lopsided grin full of teeth: a fang on each side and a snaggletooth that stands up from below."""
    ink, white = (62, 20, 36), (252, 250, 246)
    x = np.clip((X - 0.06) / 1.32, -1.0, 1.0)
    top = -2.32 + 0.24 * x * x + 0.06 * x
    low = top - 0.74 * np.sqrt(np.clip(1.0 - x * x, 0.0, 1.0)) ** 1.2
    inside = P.edge(top - Y, 0.0, 0.02) * P.edge(Y, low, 0.02) * (np.abs(X - 0.06) < 1.32)
    img = P.mix(img, (96, 26, 46), inside)
    tongue = P.edge(1.0 - np.hypot((X - 0.1) / 0.62, (Y + 3.12) / 0.3), 0.0, 0.06)
    img = P.mix(img, (214, 104, 126), inside * tongue)
    img = P.mix(img, white, inside * P.edge(Y, top - 0.2, 0.02))
    for at, half, long in ((-0.74, 0.17, 0.46), (0.82, 0.17, 0.46), (-0.4, 0.09, 0.27), (0.48, 0.09, 0.27)):
        img = P.mix(img, white, inside * P.edge(half * (1.0 - (top - Y) / long) - np.abs(X - at), 0.0, 0.02))
    snag = P.edge(0.17 * (1.0 - (Y - low - 0.0) / 0.36) - np.abs(X + 0.3), 0.0, 0.02) * P.edge(Y, low + 0.0, 0.02)
    img = P.mix(img, white, inside * snag)
    at = np.linspace(-1.0, 1.0, 15)
    upper = [(0.06 + 1.32 * a, -2.32 + 0.24 * a * a + 0.06 * a) for a in at]
    lower = [(px, py - 0.74 * max(0.0, 1.0 - a * a) ** 0.6) for (px, py), a in zip(upper, at)]
    img = P.mix(img, ink, P.stroke(X, Y, upper, [0.05 + 0.03 * abs(a) for a in at]))
    img = P.mix(img, ink, P.stroke(X, Y, lower, [0.05] * len(at)))
    for end, way in ((upper[0], -1.0), (upper[-1], 1.0)):  # the corners, drawn up into the cheeks
        corner = [(end[0], end[1] - 0.04), (end[0] + 0.12 * way, end[1] + 0.16)]
        img = P.mix(img, ink, P.stroke(X, Y, corner, [0.09, 0.02]))
    return img


def _paint_hair(canvas: P.Canvas, rng) -> None:
    P.paint_hair(canvas, HAIR, HAIR_SHADE, HAIR_LIGHT, rng=rng)
    P.paint_hair(canvas, STREAK, STREAK_SHADE, STREAK_LIGHT, name="sleeve", rng=rng)
    canvas.set_glow("sleeve", np.ones_like(canvas.uv("sleeve")[0]), 0.3)
    u, v = canvas.uv("headgear")  # a horn: ivory, ridged below, darkening to a red-black tip
    x = np.abs(u - 0.5)
    tone = C.ramp(v, [(0.0, IVORY), (0.5, IVORY), (0.72, (206, 164, 140)), (0.86, (150, 80, 76)), (1.0, HORN_TIP)])
    img = P.mix(tone, IVORY_SHADE, P.edge(x, 0.31, 0.004) * P.edge(0.62 - v, 0.0, 0.02))
    ridge = (v * 11.0 + 0.10 * np.cos(u * 4.0 * math.pi)) % 1.0
    img = P.mix(img, IVORY_SHADE, P.line(ridge, 0.5, 0.07, 0.03) * P.band(v, 0.03, 0.6))
    img = P.mix(img, (250, 244, 230), P.line(ridge, 0.66, 0.05, 0.03) * P.band(v, 0.03, 0.6) * (x < 0.3))
    canvas.put("headgear", img, spec=0.25)


def _paint_coat(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("cloak")  # black coat: folds, seams, the drum crest on the back
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, np.maximum(P.folds(rng, u, v, 9, depth=0.8), P.line(u, 0.5, 0.004)))
    img = P.mix(img, BLACK_LIGHT, P.line(np.abs(u - 0.5), 0.3, 0.003))
    canvas.put("cloak", img)
    X, Y = (u - 0.5) * 34.0, (v - 0.46) * (COAT_TOP - COAT_WAIST)   # inches round the back and down
    r = np.hypot(X, Y)
    canvas.set_team("cloak", P.edge(5.5 - r, 0.0, 0.05), keep_shading=False)
    mark = np.maximum(_tomoe(0.5 + X / 10.6, 0.5 + Y / 10.6, 0.02) * (r < 4.7), P.line(r, 4.75, 0.14, 0.05))
    _trim(canvas, "cloak", mark, BLACK_DARK)
    _brass_line(canvas, "cloak", r, 5.55, 0.12)

    u, v = canvas.uv("extra_b")  # the coat below the belt, and its trim: crimson with a line of lightning
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.folds(rng, u, v / TRIM_V, 8, depth=0.9) * (v < TRIM_V))
    trim = P.edge(v, TRIM_V, 0.001)
    canvas.put("extra_b", P.mix(img, FIELD, trim))
    canvas.set_team("extra_b", trim)
    t = (v - TRIM_V) / (1.0 - TRIM_V)
    saw = (u * 9.0) % 1.0
    bolt = np.where(saw < 0.62, saw / 0.62, 1.0 - (saw - 0.62) / 0.38)  # long strokes and short ones, like lightning
    _trim(canvas, "extra_b", P.line(t - 0.52, 0.34 * (bolt - 0.5), 0.085, 0.03), BLACK_DARK)
    _trim(canvas, "extra_b", P.line(t - 0.52, 0.34 * (bolt - 0.5) - 0.02, 0.028, 0.02), BRASS)
    _trim(canvas, "extra_b", P.edge(t, 0.93, 0.01), BLACK_DARK)
    _brass_line(canvas, "extra_b", t, 0.08, 0.045)
    _brass_line(canvas, "extra_b", t, 0.88, 0.04)


def _paint_plates(canvas: P.Canvas) -> None:
    """A lame of her armour: black lacquered scales laced with crimson cord over a brass-edged border."""
    u, v = canvas.uv("extra_a")
    x = np.abs((u * 10.0) % 1.0 - 0.5)
    img = P.mix(P.flat(u, LACQUER), (92, 78, 90), P.line(x, 0.36, 0.035, 0.02) * P.band(v, 0.08, 0.78))
    img = P.mix(img, (16, 12, 18), P.edge(x, 0.43, 0.02))
    canvas.put("extra_a", img, spec=0.25)
    cross = P.line(x, 0.42 * np.abs(v - 0.44) / 0.17, 0.075, 0.02) * P.band(v, 0.27, 0.61)
    cord = np.maximum(cross, np.maximum(P.line(v, 0.22, 0.05, 0.01), P.line(v, 0.66, 0.05, 0.01)))
    _trim(canvas, "extra_a", cord, FIELD)
    canvas.set_team("extra_a", cord)
    _trim(canvas, "extra_a", P.edge(v, 0.78, 0.004), IRON_DARK)
    _brass_line(canvas, "extra_a", v, 0.80, 0.022)
    _brass_line(canvas, "extra_a", v, 0.955, 0.03)
    _brass_line(canvas, "extra_a", v, 0.03, 0.03)


def _paint_trousers(canvas: P.Canvas, rng) -> None:
    """Navy trousers, a crimson panel down each side between brass lines. u runs round a leg from its back, so the
    outside is at 0.25 on one and at 0.75 on the other: both are painted."""
    u, v = canvas.uv("skirt")
    canvas.put("skirt", P.mix(P.flat(u, NAVY), NAVY_DARK, P.folds(rng, u, v, 14, depth=0.95)))
    x = np.abs(np.abs(u - 0.5) - 0.25)
    panel = P.edge(0.115 - x, 0.0, 0.002)
    canvas.px("skirt")[...] = P.mix(canvas.px("skirt"), FIELD, panel)
    canvas.px("skirt")[...] = P.mix(canvas.px("skirt"), FIELD_SHADE, panel * P.line(x, 0.035, 0.012 * v, 0.003))
    canvas.set_team("skirt", panel)
    _brass_line(canvas, "skirt", x, 0.112, 0.004)
    _trim(canvas, "skirt", P.edge(v, 0.95, 0.002), BLACK)


def _paint_drums(canvas: P.Canvas) -> None:
    u, v = canvas.uv("brim")  # drum shell: navy lacquer, crimson cords in a zigzag, two rows of brass tacks
    img = P.mix(P.flat(u, NAVY), NAVY_DARK, P.line(v, 0.5, 0.08, 0.01))
    img = P.mix(img, BLACK_DARK, P.edge(np.abs(v - 0.5), 0.37, 0.01))
    tooth = np.abs(((u * 9.0) % 1.0) - 0.5)
    img = P.mix(img, RED, P.line(v - 0.5, 1.3 * (tooth - 0.25), 0.05, 0.02))
    tacks = P.edge(1.0 - np.hypot((((u * 18.0) % 1.0) - 0.5) / 0.3, (np.abs(v - 0.5) - 0.43) / 0.045), 0.0, 0.1)
    canvas.put("brim", P.mix(img, BRASS, tacks), spec=0.3)
    u, v = canvas.uv("extra_c")  # drum face: dark navy hide, a glowing crimson tomoe, brass tacks round the rim
    x, y = u - 0.5, v - 0.5
    r, a = np.hypot(x, y), np.arctan2(y, x)
    img = P.mix(P.flat(u, BLACK_DARK), NAVY, P.edge(0.385 - r, 0.0, 0.004))
    img = P.mix(img, (58, 70, 124), P.line(r, 0.345, 0.008))
    beat = (a * 14.0 / (2.0 * math.pi)) % 1.0
    tacks = P.edge(1.0 - np.hypot((beat - 0.5) / 0.3, (r - 0.415) / 0.018), 0.0, 0.1)
    canvas.put("extra_c", P.mix(img, BRASS, tacks))
    mark = _tomoe(u, v, 0.01)
    canvas.set_team("extra_c", mark, keep_shading=False)
    canvas.set_glow("extra_c", mark, 0.45)


def _tomoe(u, v, soft: float):
    """Three commas chasing each other round a disc: a round head, a tail that thins."""
    x, y = u - 0.5, v - 0.5
    r, a = np.hypot(x, y), np.arctan2(y, x)
    out = np.zeros_like(u)
    for k in range(3):
        phi = 2.0 * math.pi * k / 3.0
        head = P.edge(0.095 - np.hypot(x - 0.17 * math.cos(phi), y - 0.17 * math.sin(phi)), 0.0, soft)
        lag = (phi - a) % (2.0 * math.pi)  # angle behind the head
        tail = P.line(r, 0.17 + 0.145 * lag / 2.3, 0.085 * np.clip(1.0 - lag / 2.3, 0.0, 1.0), soft) * (lag < 2.3)
        out = np.maximum(out, np.maximum(head, tail))
    return out


def paint(canvas: P.Canvas, rng) -> None:
    _paint_body(canvas)
    _paint_face(canvas)
    _paint_hair(canvas, rng)
    _paint_coat(canvas, rng)
    _paint_plates(canvas)
    _paint_trousers(canvas, rng)
    _paint_drums(canvas)
