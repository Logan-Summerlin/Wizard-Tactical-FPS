"""Grave Warlock (Ashen Covenant): a quiet, deadpan necromancer who would rather be asleep.
Covenant scheme (paint.COVENANT): a black hooded robe with a dark navy lining and underrobe,
blackened-silver keys and lantern; the team's crimson on the hood's facing, the long stole, the
sash and the robe's hem. Her pale accents are a deer skull and a few bone charms; her one bright
accent is the green flame of her grave lantern. She holds a staff (a shepherd's crook).

She slouches in a deep black hood whose long pointed tail hangs down her back; a deer-skull
mask is pushed up onto the hood, its antlers spreading over her head. Out of the hood spill two
loose tails of long black-violet hair, tied under the chin with crimson cords, over messy bangs.
Her face is pale, with half-lidded green eyes, dark circles and a small, sleepy yawn. A crimson
stole hangs from her neck to her knees, ending in bone beads; a crimson sash knotted at her
back trails two tails. Wide bell sleeves with hanging points leave her bandaged forearms bare.
A forged hook on the sash carries the caged lantern in front of her left hip; a ring of old
keys and bone charms swings on her right. Soft wrapped boots peek from under the hem.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import kit
from . import paint as P
from .rig import Dangle

NAME = "grave_warlock"
TEAM = "covenant"
TITLE = "Grave Warlock"
BLURB = "A sleepy necromancer in a deep hood and a deer-skull mask; her lantern burns green."
FOCUS = "staff"

BUILD = kit.Build(bust=0.9, waist=0.95, hips=0.98, shoulders=0.96, head=1.02)

# Her palette: the Covenant's black, navy and dark red; bone, bandages and a green flame as accents.
SKIN, SKIN_SHADE = (244, 232, 234), (206, 188, 208)
HAIR, HAIR_DARK, HAIR_LIGHT = (66, 46, 92), (34, 24, 52), (132, 102, 176)
CLOTH, CLOTH_DARK, CLOTH_LIGHT = P.COVENANT.cloth, P.COVENANT.cloth_shade, P.COVENANT.cloth_light
NAVY, NAVY_DARK = P.COVENANT.second, P.COVENANT.second_shade
RED, RED_DARK = P.COVENANT.trim, P.COVENANT.trim_shade
IRON, IRON_DARK = P.COVENANT.metal, P.COVENANT.metal_shade
BONE, BONE_DARK = (228, 220, 198), (164, 150, 132)
BANDAGE, BANDAGE_DARK = (132, 124, 120), (92, 86, 90)
LEATHER, LEATHER_DARK = (54, 44, 50), (34, 28, 34)
GLOW, FLAME = (120, 250, 120), (214, 255, 196)
IRIS = (112, 196, 140)

SWATCHES = {
    "bone": P.Swatch(BONE, spec=0.15),
    "bone_dark": BONE_DARK,
    "iron": P.Swatch(IRON, spec=0.6),
    "iron_dark": P.Swatch(IRON_DARK, spec=0.4),
    "glow": P.Swatch(GLOW, illum=1.0),
    "flame": P.Swatch(FLAME, illum=1.0),
    "team": P.Swatch((0, 0, 0), team=True),
    "navy": NAVY,
    "socket": (18, 14, 22),
    "leather": LEATHER,
}

HOOD_TAIL = ((0.0, 72.8, -7.0), (0.0, 62.0, -10.2), (0.0, 45.0, -9.8))
TAIL_ROOT, TAIL_MID, TAIL_TIP = (3.9, 62.2, 5.4), (5.3, 53.0, 7.2), (5.0, 41.0, 6.0)
CUFF, CUFF_TIP = (19.8, 54.6, -0.2), (20.6, 46.0, -0.4)
STOLE_X = 3.3
HOOK = (4.6, 40.8, 10.4)                      # the lantern's hook tip (left hip, well in front)
LANTERN_TIP = (4.6, 28.0, 10.4)
KEYS, KEYS_TIP = (-6.2, 39.6, 3.6), (-7.4, 32.0, 4.6)
SASH_KNOT = (5.0, 40.6, -3.6)

JOINTS = [
    ("hood_tail", "head", HOOD_TAIL[0], Dangle(stiffness=55.0, damping=5.0, hang=0.7, limit=55.0, radius=1.6)),
    ("hood_tail2", "hood_tail", HOOD_TAIL[1], Dangle(tip=HOOD_TAIL[2], stiffness=40.0, damping=4.5, hang=0.9,
                                                     limit=60.0, radius=1.0)),
    ("tail_l", "head", TAIL_ROOT, Dangle(stiffness=50.0, damping=5.0, hang=0.8, limit=40.0, radius=1.4)),
    ("tail_l2", "tail_l", TAIL_MID, Dangle(tip=TAIL_TIP, stiffness=40.0, damping=4.5, hang=0.9, limit=45.0,
                                           radius=1.4)),
    ("tail_r", "head", (-TAIL_ROOT[0], TAIL_ROOT[1], TAIL_ROOT[2]),
     Dangle(stiffness=50.0, damping=5.0, hang=0.8, limit=40.0, radius=1.4)),
    ("tail_r2", "tail_r", (-TAIL_MID[0], TAIL_MID[1], TAIL_MID[2]),
     Dangle(tip=(-TAIL_TIP[0], TAIL_TIP[1], TAIL_TIP[2]), stiffness=40.0, damping=4.5, hang=0.9, limit=45.0,
            radius=1.4)),
    ("cuff_l", "forearm_l", CUFF, Dangle(tip=CUFF_TIP, stiffness=60.0, damping=6.0, hang=1.0, limit=100.0)),
    ("cuff_r", "forearm_r", (-CUFF[0], CUFF[1], CUFF[2]),
     Dangle(tip=(-CUFF_TIP[0], CUFF_TIP[1], CUFF_TIP[2]), stiffness=60.0, damping=6.0, hang=1.0, limit=100.0)),
    ("lantern", "pelvis", HOOK, Dangle(tip=LANTERN_TIP, stiffness=70.0, damping=4.0, hang=1.0, limit=50.0,
                                       radius=1.6)),
    ("keys", "pelvis", KEYS, Dangle(tip=KEYS_TIP, stiffness=60.0, damping=4.0, hang=1.0, limit=50.0)),
]

# Half asleep on her feet: shoulders rounded, head tipped to one side, chin down.
STANCE = {"chest": Q.rx(5.0), "head": Q.chain(Q.rz(-7.0), Q.rx(3.0))}


def _mirror(p, sgn):
    return np.array([p[0] * sgn, p[1], p[2]])


def _orb(fig: kit.Figure, centre, radius: float, rect: str, skin, squash=(1.0, 1.0, 1.0)) -> None:
    """A ball near, a double cone at LOD 2 (fig.ball thins a coarse sphere down to its two poles
    there, and it vanishes)."""
    if fig.lod < 2:
        fig.ball(centre, radius, rect, skin, sides=8, squash=squash)
        return
    c, sx, sy, sz = np.asarray(centre, np.float64), *squash
    fig.sweep([c - (0.0, radius * sy, 0.0), c, c + (0.0, radius * sy, 0.0)],
              [(0.0, 0.0), (radius * sx, radius * sz), (0.0, 0.0)], rect, skin, sides=8, up=(0, 0, 1))


# --------------------------------------------------------------------------- hood

# y, z of the centre, half-width, depth behind, depth in front, half-opening at the front (degrees), skin
HOOD_ROWS = (
    (76.0, -2.8, 2.2, 2.2, 2.4, 0.0, "head"),
    (75.0, -1.8, 3.8, 3.6, 4.4, 0.0, "head"),
    (73.4, -1.0, 5.0, 4.6, 5.9, 0.0, "head"),
    (71.6, -0.4, 5.6, 5.1, 6.4, 38.0, "head"),
    (69.2, -0.1, 5.9, 5.3, 6.3, 58.0, "head"),
    (66.4, 0.0, 5.8, 5.3, 6.0, 66.0, "head"),
    (64.0, 0.0, 5.4, 5.1, 5.8, 60.0, "head"),
    (62.4, 0.1, 5.2, 4.9, 5.6, 40.0, ("head", "neck", 0.6)),
    (61.0, 0.2, 6.6, 5.2, 5.6, 0.0, ("neck", "chest", 0.5)),
    (59.6, 0.2, 10.2, 6.0, 6.4, 0.0, "chest"),
    (57.6, 0.2, 12.6, 6.8, 7.0, 0.0, "chest"),
    (55.0, 0.2, 13.4, 7.6, 7.6, 0.0, "chest"),
)
COWL_POINT = 3.4                      # how far every other point of the cowl's hem hangs below the rest


def _hood_rows(fig: kit.Figure, inset: float, reverse: bool):
    """Rows of the hood from the crown down; the last row (the hem of the cowl) is cut in points."""
    n = fig.pick(23, 13, 9)
    rows = []
    for i, (y, z, rs, rb, rf, opening, _) in enumerate(HOOD_ROWS):
        a0 = math.radians(opening)
        points = []
        for j in range(n):
            a = a0 + (2.0 * math.pi - 2.0 * a0) * j / (n - 1)
            depth = (rf if math.cos(a) > 0.0 else rb) - inset
            drop = COWL_POINT * (j % 2) if i == len(HOOD_ROWS) - 1 and fig.lod < 2 else 0.0
            points.append(np.array([(rs - inset) * math.sin(a), y - drop, z + depth * math.cos(a)]))
        if reverse:
            points.reverse()
        rows.append((i / (len(HOOD_ROWS) - 1), points))
    return rows


def _hood_skin(p):
    y = float(p[1])
    return min(HOOD_ROWS, key=lambda r: abs(r[0] - y))[6]


def _hood(fig: kit.Figure) -> None:
    fig.grid(_hood_rows(fig, 0.0, False), "headgear", _hood_skin, outward=kit.HEAD_CENTRE, smooth_angle=70.0)
    fig.grid(_hood_rows(fig, 0.18, True), "navy", _hood_skin, smooth_angle=70.0)
    # a thin crimson piping round the opening
    edge = []
    for y, z, rs, rb, rf, opening, _ in HOOD_ROWS[2:9]:
        a = math.radians(max(opening, 0.0))
        edge.append(np.array([rs * math.sin(a), y, z + rf * math.cos(a)]))
    path = [_mirror(p, -1.0) for p in reversed(edge)] + edge[1:]
    fig.sweep(path, (0.2, 0.2), "team", _hood_skin, sides=4, cap_start=False, cap_end=False, upto=1)
    # the tail: a long point from the crown down her back, a bone bead at its end
    skin = fig.chain_skin("head", "hood_tail", "hood_tail2")
    tail = [(0.0, 75.4, -2.8), (0.0, 74.6, -5.0), HOOD_TAIL[0], (0.0, 68.0, -9.0), HOOD_TAIL[1], (0.0, 56.0, -10.6),
            (0.0, 50.0, -10.2), HOOD_TAIL[2]]
    radii = [(2.6, 2.3), (2.2, 1.9), (1.8, 1.55), (1.45, 1.25), (1.15, 1.0), (0.85, 0.75), (0.55, 0.5), (0.0, 0.0)]
    fig.sweep(tail, radii, "cloak", skin, sides=8, up=(0, 1, 0), cap_end=False)
    fig.gem(np.array(HOOD_TAIL[2]) + (0.0, -0.8, 0.0), 0.85, "bone", skin, length=1.7, upto=2)


def _skull_mask(fig: kit.Figure) -> None:
    """A deer skull mask pushed up onto the hood: its long face points up and forward, the empty
    sockets look ahead, and the antlers spread wide over her head."""
    c = np.array([0.6, 76.0, 0.8])
    d = np.array([0.15, 0.72, 0.68])
    d /= np.linalg.norm(d)
    face = np.array([0.0, 0.0, 1.0]) - d * d[2]           # the side of the skull that faces forward
    face /= np.linalg.norm(face)
    side = np.cross(d, face)
    _orb(fig, c, 2.4, "bone", "head", squash=(1.05, 0.95, 0.85))
    path = [c + d * 0.8, c + d * 2.8, c + d * 4.6, c + d * 6.0]
    fig.sweep(path, [(1.9, 1.35), (1.45, 1.1), (0.95, 0.78), (0.5, 0.42)], "extra_a", "head", sides=8,
              up=tuple(face), upto=2)
    for sgn in (1.0, -1.0):
        eye = c + side * sgn * 1.7 + face * 0.95 + d * 0.6
        fig.ball(eye, 0.72, "socket", "head", sides=6, squash=(1.0, 1.0, 0.6), upto=1)
        _antler(fig, c + side * sgn * 1.45 - face * 0.8 + d * 0.4, sgn, side, face)


def _antler(fig: kit.Figure, root, sgn: float, side, face) -> None:
    """A long antler from the skull, sweeping out to one side and up, with two bold tines: one
    forward over the brow, one straight up from the middle of the beam."""
    out, up, back = side * sgn, np.array([0.0, 1.0, 0.0]), -face
    a = root + out * 1.8 + up * 0.9 + back * 0.5
    b = a + out * 3.2 + up * 2.0 + back * 0.5
    c = b + out * 1.9 + up * 2.8 + back * 0.1
    tip = c + out * 0.2 + up * 2.2 - back * 0.5
    k = fig.pick(1.0, 1.15, 1.5)                          # bolder far away, so the antlers still read at 900 units
    fig.sweep([root, a, b, c, tip], [(0.7 * k, 0.62 * k), (0.6 * k, 0.54 * k), (0.48 * k, 0.44 * k),
                                     (0.34 * k, 0.32 * k), (0.0, 0.0)], "bone", "head", sides=5)
    for start, direction, length in ((a + (b - a) * 0.2, out * 0.4 + up * 0.7 - back * 1.0, 2.8),
                                     (b, out * -0.1 + up * 1.0 - back * 0.15, 3.6)):
        direction = direction / np.linalg.norm(direction)
        fig.sweep([start, start + direction * length * 0.55, start + direction * length + up * 0.4],
                  [(0.44 * k, 0.4 * k), (0.3 * k, 0.28 * k), (0.0, 0.0)], "bone", "head", sides=4)


# --------------------------------------------------------------------------- hair

# (azimuth, tip height, width, sideways sweep of the tip in degrees): messy, uneven bangs
BANGS = ((-50, 67.8, 2.2, -6), (-36, 67.0, 2.5, -8), (-20, 67.6, 2.5, -5), (-6, 66.6, 2.6, 4), (8, 67.4, 2.4, 6),
         (22, 66.9, 2.5, 8), (37, 67.6, 2.4, 6), (51, 68.0, 2.2, 4))


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.45, hairline=70.6, temple=60.0, ear=84.0, nape=63.2)
    for az, tip_y, width, sweep in BANGS:
        root = fig.head_point(az * 0.75, 71.6, 0.5)
        mid = fig.head_point(az + sweep * 0.4, 69.6, 0.95)
        tip = fig.head_point(az + sweep, tip_y, 0.62)
        fig.lock([root, mid, tip], width, 0.8, "head", up=(0, 0, 1), v=(0.05, 0.6), upto=1 if abs(az) < 45 else 0)
    for side, sgn in fig.sides:
        # side locks framing the face, cut a little uneven at the jaw
        for az, tip_y, width in ((74, 61.8, 2.4), (88, 62.6, 2.6)):
            path = [fig.head_point(sgn * (az - 6), 70.6, 0.55), fig.head_point(sgn * az, 66.6, 0.9),
                    fig.head_point(sgn * (az - 4), tip_y, 1.1)]
            fig.lock(path, width, 1.0, "head", up=(sgn, 0, 0.3), v=(0.1, 0.85), upto=1 if az < 80 else 0)
        _tail(fig, side, sgn)


def _tail(fig: kit.Figure, side: str, sgn: float) -> None:
    """A loose tail spilling out of the hood and over the chest: one thick lock and two thinner
    ones, tied under the chin with a crimson cord."""
    skin = fig.chain_skin("head", f"tail_{side}", f"tail_{side}2")
    root = fig.head_point(sgn * 70, 65.0, 0.5)
    main = [root, _mirror((3.6, 63.0, 4.8), sgn), _mirror(TAIL_ROOT, sgn), _mirror((4.8, 58.0, 6.9), sgn),
            _mirror(TAIL_MID, sgn), _mirror((5.4, 47.0, 6.9), sgn), _mirror(TAIL_TIP, sgn)]
    fig.lock(main, 3.4, 1.6, skin, sides=6, up=(0, 0, 1), root=0.85, v=(0.15, 1.0))
    for dx, dz, end, keep in ((1.1, -0.5, 4, 1), (-0.9, 0.4, 5, 0)):
        path = [p + np.array([sgn * dx * min(i, 2) / 2.0, 0.0, dz * min(i, 2) / 2.0]) for i, p in enumerate(main[:end])]
        path[-1] = path[-1] + np.array([sgn * dx * 0.8, -1.5, 0.0])
        fig.lock(path, 2.0, 1.0, skin, sides=5, up=(0, 0, 1), root=0.8, v=(0.2, 0.9), upto=keep)
    tie = _mirror(TAIL_ROOT, sgn) + np.array([0.0, -0.4, 0.0])
    axis = np.array(main[3]) - np.array(main[1])
    axis /= np.linalg.norm(axis)
    fig.tube([fig.ring(tie - axis * 0.35, 1.0, 0.8, 0.0, skin), fig.ring(tie + axis * 0.35, 1.0, 0.8, 1.0, skin)],
             8, axis, (0, 0, 1), "team", upto=1)
    fig.ball(tie + np.array([sgn * 0.9, -0.5, 0.9]), 0.4, "bone", skin, sides=6, upto=0)


# --------------------------------------------------------------------------- robe

ROBE = ((41.0, 5.6, 4.2, 0.2), (36.5, 7.8, 5.6, 0.0), (28.0, 9.0, 6.6, 0.0), (20.0, 10.0, 7.4, 0.0),
        (13.0, 10.8, 8.0, 0.0))


def _robe_hem(az: float) -> float:
    """Extra length of the robe below its last row: short in front (her wrapped boots show),
    long and trailing behind, longer on her right than her left, every other column torn."""
    a = math.radians(az)
    back = (1.0 - math.cos(a)) / 2.0
    return 7.0 * back ** 0.8 + 1.6 * max(0.0, -math.sin(a)) + 1.0 * abs(math.sin(math.radians((az + 90.0) * 5.0)))


def _robe_point(az: float, y: float, out: float) -> np.ndarray:
    """A point on the robe's skirt (before the hem's extra length), `out` inches off it."""
    ys = [r[0] for r in ROBE][::-1]
    rs, rf, z = (float(np.interp(y, ys, [r[k] for r in ROBE][::-1])) for k in (1, 2, 3))
    a = math.radians(az)
    return np.array([(rs + out) * math.sin(a), y, z + (rf + out) * math.cos(a)])


def _robe(fig: kit.Figure) -> None:
    fig.shell("torso", 37.0, 59.6, "torso", offset=lambda s: 0.3 + 0.25 * s, sides=14, cap_hi="skin")
    fig.skirt(ROBE, rect="skirt", skin=fig.hang_skin(), columns=20, hem=_robe_hem, under="navy")
    # the crimson sash round the waist
    fig.shell("torso", 39.6, 43.4, "extra_c", offset=lambda s: 0.75 + 0.75 * s, sides=16, upto=1)


def _sleeves(fig: kit.Figure) -> None:
    """Wide bell sleeves that end past the elbow, a navy lining, a hanging point at the cuff."""
    for side, sgn in fig.sides:
        upper, fore, clav = f"upper_arm_{side}", f"forearm_{side}", f"clavicle_{side}"
        rows = ((5.0, 2.5, 2.7, 0.0, (upper, clav, 0.4)), (8.0, 2.7, 2.9, 0.0, (upper, clav, 0.85)),
                (13.0, 2.8, 3.0, -0.1, upper), (16.5, 3.0, 3.3, -0.3, (upper, fore, 0.7)),
                (19.0, 3.4, 3.7, -0.5, (fore, upper, 0.6)), (21.6, 3.8, 4.1, -0.8, fore))
        rings = [fig.ring((sgn * x, 58.0 + dy, 0.0), rs, rf, (x - 5.0) / 16.6, skin) for x, rs, rf, dy, skin in rows]
        fig.tube(rings, 12, (sgn, 0, 0), (0, 0, 1), "sleeve", cap_end="navy", bulge_end=-2.0)
        # the outer layer: a shorter, wider bell over the upper arm, lined in navy
        rows = ((12.0, 3.1, 3.3, -0.1, upper), (15.5, 3.6, 3.9, -0.3, (upper, fore, 0.8)),
                (18.2, 4.3, 4.6, -0.6, (fore, upper, 0.6)))
        rings = [fig.ring((sgn * x, 58.0 + dy, 0.0), rs, rf, (x - 12.0) / 6.2, skin) for x, rs, rf, dy, skin in rows]
        fig.tube(rings, 12, (sgn, 0, 0), (0, 0, 1), "brim", cap_end="navy", bulge_end=-1.6)
        _cuff(fig, side, sgn)
        fig.arm(side, lo=15.0)


def _cuff(fig: kit.Figure, side: str, sgn: float) -> None:
    """The pointed end of the sleeve that hangs below the cuff."""
    fore, cuff = f"forearm_{side}", f"cuff_{side}"
    top = [(sgn * x, 54.6, z) for x, z in ((17.6, -0.4), (19.0, -0.5), (20.4, -0.5), (21.6, -0.4))]
    mid = [(sgn * x, 50.6, z) for x, z in ((18.8, -0.5), (19.6, -0.6), (20.6, -0.6), (21.4, -0.5))]
    tip = [(sgn * x, 46.0, -0.5) for x in (20.4, 20.55, 20.7, 20.85)]

    def skin(p):
        return fore if p[1] > 54.0 else (cuff, fore, 0.7) if p[1] > 50.0 else cuff
    fig.grid([(0.72, top), (0.86, mid), (1.0, tip)], "sleeve", skin, outward=(sgn * 20.0, 50.0, 3.0),
             back_rect="navy")


def _stole_points(fig: kit.Figure, x: float) -> list:
    """The stole's centre line down the front: over the bust it hangs straight from the apex,
    over the sash, then down the robe to mid-thigh."""
    pts, z_hang = [], -1e9
    for y in (57.0, 54.0, 51.4, 48.0, 44.5, 41.5, 38.0, 33.0, 27.5):
        if y > 42.0:
            rs = fig.radius("torso", y)[0]
            p = fig.torso_point(math.degrees(math.asin(min(x / (rs + 0.5), 0.95))), y, 1.0)
        else:
            rs = float(np.interp(y, [r[0] for r in ROBE][::-1], [r[1] for r in ROBE][::-1]))
            p = _robe_point(math.degrees(math.asin(min(x / rs, 0.95))), y, 1.1)
            if y > 37.0:
                p[2] = max(p[2], fig.torso_point(0, y, 2.0)[2])
        z_hang = max(p[2], z_hang - 0.18 * (pts[-1][1] - y if pts else 0.0))
        pts.append(np.array([x, y, z_hang]))
    return pts


def _stole(fig: kit.Figure) -> None:
    """A long crimson stole hanging from her neck (its middle hidden under the cowl) to mid-thigh,
    ending in a bone bead and two bone charms. Below the sash it lies on the robe and moves with it."""
    hang = fig.hang_skin()

    def skin(p):
        y = float(p[1])
        if y > 47.0:
            return "chest"
        if y > 41.0:
            return ("spine", "chest", (47.0 - y) / 6.0)
        return hang(p)
    for _, sgn in fig.sides:
        pts = _stole_points(fig, sgn * STOLE_X)
        fig.sweep(pts, [(1.75, 0.22)] * (len(pts) - 1) + [(1.4, 0.2)], "extra_b", skin, sides=6, up=(0, 0, 1))
        end = pts[-1]
        fig.gem(end + (0.0, -0.9, 0.0), 0.55, "bone", skin, length=1.6, upto=1)
        for dx in (-0.8, 0.8):
            p = end + np.array([dx, -0.6, 0.0])
            with fig.no_outline():
                fig.sweep([p, p + (0.0, -1.6, 0.0)], (0.07, 0.07), "leather", skin, sides=3, upto=0)
            fig.box(p + (0.0, -2.0, 0.0), (0.22, 0.42, 0.18), "bone", skin, upto=0)


def _sash_tails(fig: kit.Figure) -> None:
    """The sash's knot at her back and its two tails, lying on the robe and moving with it."""
    hang = fig.hang_skin()

    def skin(p):
        return "pelvis" if p[1] > 39.0 else hang(p)
    fig.ball(SASH_KNOT, 1.1, "extra_c", "pelvis", sides=8, squash=(1.2, 0.9, 0.8), upto=1)
    for dx, length, az in ((-0.7, 18.0, 132.0), (1.0, 15.0, 114.0)):
        pts = []
        for k in range(5):
            y = SASH_KNOT[1] - 0.6 - length * k / 4.0
            p = _robe_point(az, y, 1.0) if y < 39.0 else np.array(SASH_KNOT) + (dx, -0.6, -0.6)
            pts.append(p + np.array([dx * 0.3, 0.0, 0.0]))
        fig.sweep(pts, [(1.1, 0.18)] * 4 + [(0.7, 0.15)], "extra_c", skin, sides=6, up=(0, 0, -1), upto=2)


def _boots(fig: kit.Figure) -> None:
    """Soft boots wrapped with straps, and wrapped leggings above them, under the robe's short front."""
    for side, _ in fig.sides:
        fig.foot(side, rect="foot", heel=0.6)
        fig.shell(f"leg_{side}", 3.6, 15.0, "leather", offset=lambda s: 0.55 - 0.3 * s, sides=10, cap_hi="leather")
        fig.shell(f"leg_{side}", 14.0, 27.0, "leg", offset=0.1, sides=8, upto=1)       # wrapped leggings


# --------------------------------------------------------------------------- lantern, keys

def _lantern(fig: kit.Figure) -> None:
    """A forged hook out of the sash and a caged grave lantern hanging from it."""
    root = fig.torso_point(30.0, 41.4, 1.6)
    fig.sweep([root, root + (0.3, 0.8, 2.4), (HOOK[0], HOOK[1] + 1.6, HOOK[2] - 0.4), (HOOK[0], HOOK[1] + 0.4,
                                                                                         HOOK[2] + 0.5)],
              (0.24, 0.24), "iron_dark", "pelvis", sides=4, upto=1)
    skin = fig.chain_skin("lantern")
    top = np.array(HOOK) + (0.0, -1.5, 0.0)
    with fig.no_outline():
        fig.sweep([np.array(HOOK), top], (0.13, 0.13), "iron", skin, sides=3, upto=0)
    fig.gem(top + (0.0, -0.6, 0.0), 1.5, "iron_dark", skin, length=0.55, upto=2)           # the cap
    body = top + (0.0, -3.4, 0.0)
    for k in range(fig.pick(4, 0, 0)):                                                      # the cage's bars
        a = math.radians(45.0 + 90.0 * k)
        off = np.array([math.sin(a) * 1.4, 0.0, math.cos(a) * 1.4])
        fig.sweep([top + off * 0.9 + (0, -0.9, 0), body + off + (0, -2.3, 0)], (0.15, 0.15), "iron", skin, sides=3)
    fig.box(body + (0.0, -2.5, 0.0), (1.25, 0.28, 1.25), "iron_dark", skin, upto=2)        # the base
    with fig.no_outline():
        _orb(fig, body, 1.3, "glow", skin, squash=(1.0, 1.5, 1.0))                          # the green glass
        fig.gem(body + (0.0, 0.3, 0.0), 0.62, "flame", skin, length=2.2, upto=1)           # the flame


def _keys(fig: kit.Figure) -> None:
    """A ring of old keys and bone charms on a cord from her right hip."""
    skin = fig.chain_skin("pelvis", "keys")
    top, tip = np.array(KEYS), np.array(KEYS_TIP)
    with fig.no_outline():
        fig.sweep([top, tip + (0.0, 2.0, 0.0)], (0.08, 0.08), "leather", skin, sides=3, upto=1)
    ring = tip + (0.0, 2.0, 0.0)
    fig.tube([fig.ring(ring + (0, 0, -0.12), 0.75, 0.75, 0.0, skin), fig.ring(ring + (0, 0, 0.12), 0.75, 0.75, 1.0,
                                                                             skin)],
             8, (0, 0, 1), (0, 1, 0), "iron", upto=0)
    for k, (dx, length, rect) in enumerate(((-0.55, 3.0, "iron"), (0.1, 3.6, "iron_dark"), (0.65, 2.6, "bone"))):
        bow = ring + np.array([dx, -0.8, 0.15 * k])
        fig.box(bow, (0.32, 0.32, 0.1), rect, skin, upto=1)
        end = bow + np.array([dx * 0.3, -length, 0.0])
        fig.sweep([bow, end], (0.1, 0.1), rect, skin, sides=4, upto=1)
        fig.box(end + (0.22, 0.25, 0.0), (0.22, 0.28, 0.06), rect, skin, upto=0)
    fig.gem(top + (tip - top) * 0.35 + (0.2, 0.0, 0.3), 0.4, "bone", skin, length=1.6, upto=0)


def build(fig: kit.Figure) -> None:
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.hand(side)
    _boots(fig)
    _robe(fig)
    _sleeves(fig)
    _stole(fig)
    _sash_tails(fig)
    _hood(fig)
    _skull_mask(fig)
    _hair(fig)
    _lantern(fig)
    _keys(fig)


# --------------------------------------------------------------------------- texture

def _sigil(u, v, cu, cv, r, aspect):
    """Her covenant's grave mark: a closed eye with three lashes hanging like drips, a small
    diamond over it."""
    x, y = (u - cu) / r, (v - cv) / (r * aspect)          # y grows downward
    lid = (np.abs(x) < 1.0) & (np.abs(y - 0.45 * (1.0 - x * x)) < 0.09)
    lashes = np.zeros_like(lid)
    for lx in (-0.5, 0.0, 0.5):
        top = 0.45 * (1.0 - lx * lx)
        lashes |= (np.abs(x - lx) < 0.07) & (y > top) & (y < top + 0.55 - 0.25 * abs(lx))
    diamond = (np.abs(x) * 1.6 + np.abs(y + 0.45)) < 0.3
    return (lid | lashes | diamond).astype(np.float32)


def _back_panel(canvas: P.Canvas, name: str, mask, cu: float, cv: float, r: float) -> None:
    """A crimson team panel with her grave sigil and a dashed stitch round it in bone thread."""
    u, v = canvas.uv(name)
    canvas.set_team(name, mask)
    sigil = _sigil(u, v, cu, cv, r, canvas.aspect(name))
    edge = np.clip(mask - P.band(mask, 0.99, 1.01), 0.0, 1.0)
    canvas.px(name)[...] = P.mix(P.mix(canvas.px(name), BONE, sigil * mask), BONE_DARK, edge)
    canvas.masks(name)[..., 2] *= 1.0 - np.maximum(sigil * mask, edge)


def _paint_robe(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("torso")                      # bodice: black, a crimson panel behind
    coat = P.mix(P.flat(u, CLOTH), CLOTH_DARK, P.band(np.abs(u - 0.5), 0.3, 0.42))
    coat = P.mix(coat, CLOTH_LIGHT, P.band(np.abs(u - 0.5), 0.0, 0.008))
    canvas.put("torso", coat)
    canvas.set_team("torso", P.band(np.abs(u - 0.5), 0.38, 0.5) * P.band(v, 0.3, 1.0))

    u, v = canvas.uv("skirt")                      # skirt: folds, a crimson back panel, crimson hem
    skirt = P.mix(P.flat(u, CLOTH), CLOTH_DARK, P.folds(rng, u, v, 16, depth=0.8))
    canvas.put("skirt", skirt)
    hem = P.band(v, 0.8, 1.0)
    canvas.set_team("skirt", hem)
    panel = P.band(np.abs(u - 0.75), 0.0, 0.07) * P.band(v, 0.0, 0.8)
    dashes = P.stripes(v * 3.0, 24, 0.55)
    border = P.band(np.abs(np.abs(u - 0.75) - 0.062), 0.0, 0.004) * P.band(v, 0.03, 0.8) * dashes
    canvas.set_team("skirt", panel)
    sigil = _sigil(u, v, 0.75, 0.3, 0.05, canvas.aspect("skirt"))
    stitch = P.zigzag(u, v, 44, 0.775, 0.02) * P.band(v, 0.755, 0.8)
    runes = (np.abs(((u * 40.0) % 1.0) - 0.5) * 2.2 + np.abs(v - 0.9) * 30.0 < 0.9).astype(np.float32)
    img = P.mix(P.mix(canvas.px("skirt"), BONE_DARK, np.maximum(stitch, border)), RED_DARK, runes)
    canvas.px("skirt")[...] = P.mix(img, BONE, sigil * panel)
    canvas.masks("skirt")[..., 2] *= 1.0 - np.maximum(np.maximum(runes, border), sigil * panel)

    u, v = canvas.uv("sleeve")                     # sleeves: black, a crimson cuff edged in bone
    sleeve = P.mix(P.flat(u, CLOTH), CLOTH_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5) + P.folds(rng, u, v, 5, 0.5))
    sleeve = P.mix(sleeve, BONE_DARK, P.band(v, 0.86, 0.875))
    canvas.put("sleeve", sleeve)
    canvas.set_team("sleeve", P.band(v, 0.875, 1.0))
    u, v = canvas.uv("brim")                       # the outer sleeve: a lighter black, crimson piping
    over = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH, P.band(np.abs(u - 0.5), 0.3, 0.5) + P.folds(rng, u, v, 4, 0.5))
    canvas.put("brim", over)
    canvas.set_team("brim", P.band(v, 0.88, 1.0))


def _paint_hood(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("headgear")                   # the hood a step lighter than the robe; crimson cowl hem
    hood = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH, P.folds(rng, u, v, 9, depth=0.7))
    canvas.put("headgear", hood)
    canvas.set_team("headgear", P.band(v, 0.92, 1.0))
    canvas.px("headgear")[...] = P.mix(canvas.px("headgear"), BONE_DARK, P.band(v, 0.9, 0.915))
    u, v = canvas.uv("cloak")                      # the hood's tail: crimson stripe down the back, crimson tip
    tail = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH, P.band(np.abs(u - 0.5), 0.3, 0.5))
    canvas.put("cloak", tail)
    canvas.set_team("cloak", np.maximum(P.band(v, 0.72, 1.0), P.band(np.abs(u - 0.0), 0.0, 0.06) +
                                        P.band(np.abs(u - 1.0), 0.0, 0.06)))


def _paint_stole_sash(canvas: P.Canvas) -> None:
    for name, marks in (("extra_b", 7), ("extra_c", 0)):
        u, v = canvas.uv(name)
        img = P.mix(P.flat(u, (205, 205, 205)), (150, 150, 150), P.band(np.abs(u - 0.5), 0.3, 0.5))
        canvas.put(name, img)
        border = P.band(np.abs(np.abs(u - 0.5) - 0.2), 0.0, 0.012) if marks else np.zeros_like(u)
        canvas.set_team(name, 1.0 - border)
        canvas.px(name)[...] = P.mix(canvas.px(name), RED_DARK, border)
        if marks:                                  # bone-thread grave marks down the stole
            dots = P.disc(np.abs(u - 0.5), (v * marks) % 1.0, 0.25, 0.5, 0.035, 0.12) * P.band(v, 0.12, 0.92)
            canvas.px(name)[...] = P.mix(canvas.px(name), BONE_DARK, dots)
            canvas.masks(name)[..., 2] *= 1.0 - dots


def _paint_bones(canvas: P.Canvas) -> None:
    u, v = canvas.uv("extra_a")                    # the deer skull's face: u = 0.5 in front, v up to the nose
    skull = P.mix(P.flat(u, BONE), BONE_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5))
    skull = P.mix(skull, BONE_DARK, P.segment(u, v, (0.5, 0.05), (0.5, 0.75), 0.018))
    for cu in (0.43, 0.57):
        skull = P.mix(skull, (18, 14, 22), P.disc(u, v, cu, 0.9, 0.035, 0.07))
    canvas.put("extra_a", skull, spec=0.12)


def _paint_limbs(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE, nails=(70, 40, 80))
    u, v = canvas.uv("arm")                        # bandaged forearms: diagonal wraps, a loose end
    wraps = P.stripes(v * 9.0 + u * 1.0, 1, 0.22)
    arm = P.mix(P.mix(P.flat(u, BANDAGE), BANDAGE_DARK, wraps), BANDAGE_DARK, P.band(np.abs(u - 0.5), 0.36, 0.5))
    canvas.put("arm", arm)
    u, v = canvas.uv("hand")                       # bandaged to the knuckles, finger gaps, dark nails
    hand = P.mix(canvas.px("hand"), SKIN_SHADE, P.stripes(u, 8, 0.14) * P.band(v, 0.6, 1.0))
    hand = P.mix(hand, (70, 40, 80), P.band(v, 0.9, 1.0) * P.stripes(u, 8, 0.6))
    wraps = P.mix(P.flat(u, BANDAGE), BANDAGE_DARK, P.stripes(v * 5.0 + u, 1, 0.25))
    hand = P.mix(hand, wraps, P.band(v, 0.0, 0.55))
    canvas.put("hand", hand)
    canvas.set_body("hand", 1.0 - P.band(v, 0.0, 0.55))
    u, v = canvas.uv("leg")                        # leggings: dark cloth wrapped in leather straps
    leg = P.mix(P.flat(u, CLOTH), LEATHER_DARK, P.stripes(v * 6.0 + u * 0.8, 1, 0.3))
    canvas.put("leg", leg)
    u, v = canvas.uv("foot")                       # soft boots, wrapped with straps
    boot = P.mix(P.flat(u, LEATHER), LEATHER_DARK, P.band(np.abs(u - 0.5), 0.32, 0.5))
    boot = P.mix(boot, CLOTH_DARK, P.band(v, 0.18, 0.24) + P.band(v, 0.4, 0.45))
    canvas.put("foot", boot, spec=0.08)
    u, v = canvas.uv("leather")
    canvas.px("leather")[...] = P.mix(P.mix(P.flat(u, LEATHER), LEATHER_DARK, P.stripes(v * 2.0 + u, 3, 0.3)),
                                      LEATHER_DARK, P.band(np.abs(u - 0.5), 0.35, 0.5))


def _paint_face(canvas: P.Canvas) -> None:
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR, iris=IRIS, iris_dark=(40, 96, 70),
                                iris_light=(196, 250, 200), eye_shape="sleepy", pupil="round", lash=(36, 24, 48),
                                lash_weight=1.15, eyeshadow=(120, 84, 128), brow="flat", brow_colour=HAIR,
                                mouth="line", lip=(150, 100, 120), blush=0.2, blush_colour=(230, 160, 190),
                                hairline=3.0, marks=("mole_r",)))
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    img = canvas.px("face")
    for sgn in (-1.0, 1.0):                        # dark circles under the eyes
        bag = (np.hypot((X - sgn * 2.25) / 1.0, (Y + 0.82) / 0.24) < 1.0) & (Y < -0.7)
        img[...] = P.mix(img, (216, 198, 222), bag)
        img[...] = P.mix(img, (166, 136, 180), np.abs(np.hypot((X - sgn * 2.3) / 0.8, (Y + 0.8) / 0.32) - 1.0) <
                         0.08 * (Y < -0.9))
    for sgn in (-1.0, 1.0):                        # lids half closed over the kit's sleepy eyes
        ex, ey = (X - sgn * 2.1) / 1.14 * sgn, Y / 1.02
        span = np.clip(1.0 - np.abs(ex) ** 2.4, 0.0, 1.0) ** (1.0 / 2.4)
        upper = np.minimum(0.95 * span, 0.42) - 0.06 * ex
        thick = 0.22 * (0.75 + 0.75 * ex ** 2 + 0.5 * np.clip(ex, 0.0, 1.0))
        lid = np.minimum(upper, 0.12 - 0.12 * ex)
        inside = np.abs(ex) < 1.0
        img[...] = P.mix(img, (212, 192, 220), inside & (ey > lid) & (ey < upper + thick + 0.03))
        img[...] = P.mix(img, (36, 24, 48), (np.abs(ex) < 1.04) & (ey > lid - 0.05) &
                         (ey < lid + 0.14 + 0.1 * np.clip(ex, 0.0, 1.0)))
        img[...] = P.mix(img, (166, 136, 182), inside & (np.abs(ey - (lid + 0.42)) < 0.035) & (np.abs(ex) < 0.75))
        img[...] = P.mix(img, (255, 255, 255), np.hypot((X - sgn * 2.1 + 0.32) / 0.17, (ey + 0.08) / 0.13) < 1.0)
    # a small sleepy yawn, a little off centre
    yawn = np.hypot((X + 0.1) / 0.24, (Y + 2.47 + 0.1 * X) / 0.12) < 1.0
    img[...] = P.mix(img, (130, 80, 100), np.hypot((X + 0.1) / 0.3, (Y + 2.47 + 0.1 * X) / 0.17) < 1.0)
    img[...] = P.mix(img, (80, 36, 58), yawn)
    img[...] = P.mix(img, (196, 112, 132), yawn & (Y + 0.1 * X < -2.52))


def paint(canvas: P.Canvas, rng) -> None:
    _paint_limbs(canvas)
    _paint_face(canvas)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, ring=0.2, rng=rng)
    _paint_robe(canvas, rng)
    _paint_hood(canvas, rng)
    _paint_stole_sash(canvas)
    _paint_bones(canvas)
