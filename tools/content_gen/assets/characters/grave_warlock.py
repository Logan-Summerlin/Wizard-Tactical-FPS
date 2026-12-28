"""Grave Warlock (Ashen Covenant): a quiet, deadpan necromancer who would rather be asleep; a black hooded robe under a
deer's skull with a corpse-light in its eyes, a crimson stole and sash worked in bone thread, keys and a lantern."""

import math

import numpy as np

from .. import quat as Q
from . import glove, kit, paint as P
from .rig import Dangle

NAME = "grave_warlock"
TEAM = "covenant"
HOLDS = "void_lance"

BUILD = kit.Build(bust=0.9, waist=0.95, hips=0.98, shoulders=0.96, head=1.02)

# Her palette: the Covenant's black, navy and dark red; bone, bandages and a green flame as accents.
SKIN, SKIN_SHADE = (244, 232, 234), (206, 188, 208)
HAIR, HAIR_DARK, HAIR_LIGHT = (84, 62, 128), (48, 34, 80), (164, 136, 214)
CLOTH, CLOTH_DARK, CLOTH_LIGHT = P.COVENANT.cloth, P.COVENANT.cloth_shade, P.COVENANT.cloth_light
NAVY, NAVY_DARK = P.COVENANT.second, P.COVENANT.second_shade
RED_DARK = P.COVENANT.trim_shade
IRON, IRON_DARK = P.COVENANT.metal, P.COVENANT.metal_shade
BONE, BONE_DARK = (228, 220, 198), (164, 150, 132)
BANDAGE, BANDAGE_DARK = (132, 124, 120), (92, 86, 90)
LEATHER, LEATHER_DARK = (54, 44, 50), (34, 28, 34)
GLOW = (120, 250, 120)
IRIS = (92, 206, 146)

SWATCHES = {
    "bone": P.Swatch(BONE, spec=0.15),
    "bone_dark": BONE_DARK,
    "bandage": BANDAGE,
    "iron": P.Swatch(IRON, spec=0.6),
    "iron_dark": P.Swatch(IRON_DARK, spec=0.4),
    "glow": P.Swatch(GLOW, illum=1.0),
    "team": P.Swatch((0, 0, 0), team=True),
    "navy": NAVY,
    "socket": (18, 14, 22),
    "leather": LEATHER,
}
# Hands bandaged to the finger tips under a leather cuff, a bone plate with a corpse-light in it.
GLOVES = glove.Look(BANDAGE, BANDAGE_DARK, (164, 156, 148), trim=RED_DARK, plate=BONE, gem=GLOW, buckle=IRON,
                    style="wraps")

HOOD_TAIL = ((0.0, 72.8, -7.0), (0.0, 62.0, -10.2), (0.0, 45.0, -9.8))
TAIL_ROOT, TAIL_MID, TAIL_TIP = (3.9, 62.2, 5.4), (5.3, 53.0, 7.2), (5.0, 41.0, 6.0)
CUFF, CUFF_TIP = (19.8, 54.6, -0.2), (20.6, 46.0, -0.4)
STOLE_X = 3.45
HOOK = (4.6, 40.8, 10.4)  # the lantern's hook tip (left hip, well in front)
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
HOOD_V = (0.0, 0.05, 0.12, 0.19, 0.26, 0.34, 0.42, 0.48, 0.53, 0.60, 0.76, 1.0)  # texture v of the rows: a large cowl
COWL_POINT = 3.4  # how far every other point of the cowl's hem hangs below the rest


def _hood_rows(fig: kit.Figure, inset: float, n: int):
    """Rows of the hood from the crown down, n points each; the last row (the hem of the cowl) is cut in points."""
    rows = []
    for v, (y, z, rs, rb, rf, opening, _) in zip(HOOD_V, HOOD_ROWS):
        a0 = math.radians(opening)
        points = []
        for j in range(n):
            a = a0 + (2.0 * math.pi - 2.0 * a0) * j / (n - 1)
            depth = (rf if math.cos(a) > 0.0 else rb) - inset
            drop = COWL_POINT * (j % 2) if v == 1.0 and fig.lod < 2 else 0.0
            points.append(np.array([(rs - inset) * math.sin(a), y - drop, z + depth * math.cos(a)]))
        rows.append((v, points))
    return rows


def _hood_skin(p):
    y = float(p[1])
    return min(HOOD_ROWS, key=lambda r: abs(r[0] - y))[6]


def _hood(fig: kit.Figure) -> None:
    """The hood and its pointed cowl, lined in navy, with a crimson roll round the opening and a long tail."""
    outside = _hood_rows(fig, 0.0, fig.pick(23, 13, 9))
    fig.grid(outside, "headgear", _hood_skin, outward=kit.HEAD_CENTRE, smooth_angle=70.0)
    lining = [(v, points[::-1]) for v, points in _hood_rows(fig, 0.2, fig.pick(23, 13, 9))]
    with fig.no_outline():
        fig.grid(lining, "navy", _hood_skin, smooth_angle=44.0)
    if fig.lod == 0:  # a bone bead on every point of the cowl
        for p in outside[-1][1][1::2]:
            fig.gem(np.array(p) + (0.0, -0.35, 0.0), 0.3, "bone", "chest", length=1.7)
    edge = []
    for y, z, rs, rb, rf, opening, _ in HOOD_ROWS[2:9]:
        a = math.radians(max(opening, 0.0))
        edge.append(np.array([rs * math.sin(a), y, z + rf * math.cos(a)]))
    path = [_mirror(p, -1.0) for p in reversed(edge)] + edge[1:]
    fig.sweep(path, 0.28, "team", _hood_skin, sides=4, cap_start=False, cap_end=False, upto=1)
    _hood_tail(fig)


def _hood_tail(fig: kit.Figure) -> None:
    """A long point from the crown down her back, two iron rings and a bone at its end."""
    skin = fig.chain_skin("head", "hood_tail", "hood_tail2")
    tail = [(0.0, 75.4, -2.8), (0.0, 74.6, -5.0), HOOD_TAIL[0], (0.0, 68.0, -9.0), HOOD_TAIL[1], (0.0, 56.0, -10.6),
            (0.0, 50.0, -10.2), HOOD_TAIL[2]]
    radii = [(2.6, 2.3), (2.2, 1.9), (1.8, 1.55), (1.45, 1.25), (1.15, 1.0), (0.85, 0.75), (0.55, 0.5), (0.25, 0.25)]
    fig.sweep(tail, radii, "cloak", skin, sides=8, up=(0, 1, 0), cap_end=False)
    for y, z, r in ((53.6, -10.5, 0.95), (52.4, -10.45, 0.88)):
        fig.tube([fig.ring((0.0, y + 0.3, z), r, r, 0.0, skin), fig.ring((0.0, y - 0.3, z), r, r, 1.0, skin)], 8,
                 (0, -1, 0), (0, 0, 1), "iron", upto=0)
    fig.gem(np.array(HOOD_TAIL[2]) + (0.0, -0.8, 0.0), 0.85, "bone", skin, length=1.7, upto=2)


# The deer's skull lies on the front of the hood like a mask pushed up. Along its axis from the back of the cranium to
# the nose: (inches, half-width, half-depth).
SKULL_AT, SKULL_AXIS = np.array([0.3, 78.3, 1.0]), np.array([0.02, -0.74, 0.67])
SKULL_SHAPE = ((-1.9, 0.0, 0.0), (-1.5, 1.2, 0.95), (-0.3, 2.1, 1.55), (1.0, 2.2, 1.55), (2.1, 1.75, 1.3),
               (3.4, 1.15, 1.05), (4.9, 0.98, 0.85), (6.1, 0.95, 0.66), (6.8, 0.5, 0.35))


def _skull_mask(fig: kit.Figure) -> None:
    d = SKULL_AXIS / np.linalg.norm(SKULL_AXIS)
    face = np.array([0.0, 0.0, 1.0]) - d * d[2]  # the side of the skull that faces forward
    face /= np.linalg.norm(face)
    side = np.cross(d, face)
    path = [SKULL_AT + d * t for t, _, _ in SKULL_SHAPE]
    fig.sweep(path, [(w, deep) for _, w, deep in SKULL_SHAPE], "extra_a", "head", sides=8, up=tuple(face))
    for sgn in (1.0, -1.0):
        eye = SKULL_AT + d * 1.35 + side * sgn * 1.42 + face * 0.92
        out = face * 0.9 + side * sgn * 0.44
        with fig.no_outline():  # a dark socket with a green light deep in it
            fig.gem(eye, 0.92, "socket", "head", axis=out, length=0.5, sides=8, upto=1)
            fig.gem(eye + out * 0.36, 0.4, "glow", "head", axis=out, length=0.4, sides=6, upto=1)
        brow = [eye - d * 0.95 - side * sgn * 0.7 + face * 0.1, eye - d * 0.95 + face * 0.25, eye + side * sgn * 0.85 -
                d * 0.2 + face * 0.0, eye + side * sgn * 0.5 + d * 0.9]
        fig.sweep(brow, [0.12, 0.3, 0.28, 0.1], "bone", "head", sides=4, upto=0)
        _antler(fig, SKULL_AT + side * sgn * 1.5 - face * 0.4 - d * 0.3, sgn, side, face)


def _antler(fig: kit.Figure, root, sgn: float, side, face) -> None:
    """An antler that sweeps out and up in one bow, with a brow tine and two tall ones."""
    out, up, front = side * sgn, np.array([0.0, 1.0, 0.0]), face
    beam = [root, root + out * 2.0 + up * 0.7 - front * 0.4, root + out * 4.6 + up * 1.7 - front * 0.8,
            root + out * 6.9 + up * 3.9 - front * 0.9, root + out * 7.6 + up * 6.6 - front * 0.3,
            root + out * 6.9 + up * 8.6 + front * 0.3]
    k = fig.pick(1.0, 1.15, 1.5)  # bolder far away, so the antlers still read at 900 units
    fig.sweep(beam, [(r * k, 0.92 * r * k) for r in (0.78, 0.66, 0.56, 0.46, 0.32)] + [0.0], "bone", "head", sides=5)
    ring = root + out * 0.7 + up * 0.15
    fig.gem(ring, 1.0, "bone_dark", "head", axis=out, length=0.35, sides=6, upto=0)  # the burr at its root
    for start, way, length, upto in ((beam[1], out * 0.1 + up * 0.55 + front * 0.9, 2.6, 2),
                                     (beam[2], out * -0.25 + up * 1.0 + front * 0.15, 4.2, 2),
                                     (beam[3], out * 0.95 + up * 0.7 + front * 0.1, 2.7, 1),
                                     (beam[4], out * 0.8 + up * 0.55 - front * 0.1, 1.9, 0)):
        way = way / np.linalg.norm(way)
        fig.sweep([start, start + way * length * 0.55, start + way * length + (up - out * 0.3) * 0.5],
                  [(0.44 * k, 0.4 * k), (0.3 * k, 0.28 * k), 0.0], "bone", "head", sides=4, upto=upto)


S = kit.Strand
# Heavy, uneven bangs that she has not combed: an under-layer, broad strands, thin ones that have come loose.
BANGS_BACK = [S(az, tip, sweep=sw, width=3.0, thick=0.7, lift=0.3, root=72.0, v_end=0.62, upto=2) for az, tip, sw in
              ((-54, 66.8, -4), (-32, 68.0, -6), (-10, 68.4, 4), (14, 68.2, 7), (37, 67.8, 6), (56, 66.6, 4))]
BANGS = [S(az, tip, sweep=sw, width=w, thick=0.8, lift=lift, flick=0.1, root=72.2, v_end=0.62, upto=1 if w > 1.5 else 0)
         for az, tip, sw, w, lift in (
             (-60, 64.6, -4, 2.2, 0.55), (-46, 66.9, -7, 2.4, 0.65), (-34, 66.3, -10, 1.4, 0.85),
             (-25, 67.3, -8, 2.7, 0.75), (-10, 66.6, -5, 2.5, 0.8), (-2, 65.2, 3, 1.3, 1.0), (6, 67.2, 6, 2.3, 0.8),
             (18, 66.8, 9, 2.6, 0.75), (28, 67.8, 14, 1.3, 0.95), (36, 66.7, 9, 2.6, 0.7), (50, 66.9, 7, 2.1, 0.6),
             (61, 64.2, 4, 2.2, 0.55))]
# Long hair that spills out of the hood over her chest: (inches outward, inches forward, width, thickness, height of the
# end, how far the end drifts outward, highest LOD).
FALLS = ((0.0, 0.0, 2.7, 1.5, 40.0, 0.3, 2), (1.35, -0.5, 2.1, 1.2, 45.5, 1.5, 1), (-1.0, 0.3, 1.9, 1.1, 48.0, -0.9, 1),
         (0.5, 0.75, 1.3, 0.8, 51.5, 1.0, 0), (-0.55, 0.65, 0.9, 0.6, 43.0, -0.9, 0))


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.4, hairline=70.6, temple=62.0, ear=84.0, nape=65.0)
    fig.strands(BANGS_BACK)
    fig.strands(BANGS)
    for side, sgn in fig.sides:
        _fall(fig, side, sgn)


def _fall(fig: kit.Figure, side: str, sgn: float) -> None:
    """The hair of one side, from the temple out of the hood and down over the chest, tied with crimson cord."""
    skin = fig.chain_skin("head", f"tail_{side}", f"tail_{side}2")
    centre = [(3.9, 62.2, 5.4), (4.7, 58.0, 6.9), TAIL_MID, (5.4, 47.0, 6.9), TAIL_TIP, (4.8, 38.0, 5.8)]
    ys = [-c[1] for c in centre]
    for k, (dx, dz, width, thick, end, drift, upto) in enumerate(FALLS):
        end += 2.2 * (sgn > 0.0) * (1.0 if k % 2 else -0.6)  # the two sides differ
        path = [fig.head_point(sgn * (64 + 5.0 * dx), 69.8, 0.45), fig.head_point(sgn * (68 + 5.0 * dx), 65.8, 0.75 +
                                                                                 0.4 * max(dz, 0.0))]
        for i, y in enumerate(np.linspace(61.6, end, 4)):
            x, z = (np.interp(-y, ys, [c[a] for c in centre]) for a in (0, 2))
            share = min(1.0, (i + 1) / 2.0)
            path.append(_mirror((x + dx * share + drift * (i / 3.0) ** 2, y, z + dz * share), sgn))
        fig.lock(path, width, thick, skin, sides=6 if k == 0 else 5, up=(sgn * 0.35, 0, 1), root=0.7, v=(0.04, 0.97),
                 upto=upto)
    x, z = (float(np.interp(-55.2, ys, [c[a] for c in centre])) for a in (0, 2))
    at = _mirror((x + 0.05, 55.2, z), sgn)
    tie = [fig.ring(at + (0.0, dy, 0.0), r, 0.66 * r, 0.5, skin) for dy, r in ((0.5, 1.25), (0.0, 1.42), (-0.5, 1.25))]
    fig.tube(tie, 9, (0, -1, 0), (0, 0, 1), "team", upto=1)
    fig.gem(at + (0.0, -0.1, 1.05), 0.42, "bone", skin, length=1.5, upto=0)


ROBE = ((41.0, 5.6, 4.2, 0.2), (36.5, 7.8, 5.6, 0.0), (28.0, 9.0, 6.6, 0.0), (20.0, 10.0, 7.4, 0.0),
        (13.0, 10.8, 8.0, 0.0))
TRIM_V = 0.735  # below here the skirt rect is a trim: bone thread, a black line, crimson with grave marks


def _robe_hem(az: float) -> float:
    """Extra length of the robe below its last row: short in front, cut in points."""
    a = math.radians(az)
    back = (1.0 - math.cos(a)) / 2.0
    return 6.6 * back ** 0.8 + 1.6 * max(0.0, -math.sin(a)) + 1.7 * abs(math.sin(math.radians((az + 90.0) * 6.0)))


def _robe_point(az: float, y: float, out: float) -> np.ndarray:
    """A point on the robe's skirt (before the hem's extra length), `out` inches off it."""
    ys = [r[0] for r in ROBE][::-1]
    rs, rf, z = (float(np.interp(y, ys, [r[k] for r in ROBE][::-1])) for k in (1, 2, 3))
    a = math.radians(az)
    return np.array([(rs + out) * math.sin(a), y, z + (rf + out) * math.cos(a)])


def _robe(fig: kit.Figure) -> None:
    fig.shell("torso", 37.0, 59.6, "torso", offset=lambda s: 0.3 + 0.25 * s, sides=14, cap_hi="skin")
    hang = fig.hang_skin()
    fig.skirt(ROBE, rect="skirt", skin=hang, columns=24, hem=_robe_hem, under=None)
    n = fig.pick(24, 14, 6)
    turns = [-90.0 + 360.0 * k / n for k in range(n)][::-1]
    lining = [(s, [_robe_point(az, y, -0.35) - (0.0, _robe_hem(az) * s - 0.3, 0.0) for az in turns])
              for s, y in ((0.0, 38.0), (0.5, 26.0), (1.0, 13.0))]
    with fig.no_outline():
        fig.grid(lining, "navy", hang, closed=True, smooth_angle=44.0)
    for y in (53.6, 51.0, 48.4, 45.8):  # the robe is closed with bones
        z = fig.torso_point(16.0, y, 1.3)[2]
        path = [(x, y - 0.12 * math.cos(x), z + 0.1 * math.cos(x)) for x in (-1.75, -1.4, -0.6, 0.6, 1.4, 1.75)]
        fig.sweep(path, [0.12, 0.36, 0.17, 0.17, 0.36, 0.12], "bone", fig.chain_skin("spine", "chest"), sides=5,
                  smooth_angle=44.0, upto=0)


def _ribbon(fig: kit.Figure, points: list, across, width: float, rect: str, skin, v=(0.0, 1.0), point: float = 0.0,
            upto: int = 2) -> None:
    """A band of cloth down a path, `width` wide along `across`, its end cut to a point `point` inches long."""
    across = np.asarray(across, np.float64) * width / 2.0
    rows = []
    for k, p in enumerate(points):
        s, tip = k / (len(points) - 1), point if k == len(points) - 1 else 0.0
        rows.append((v[0] + (v[1] - v[0]) * s, [np.asarray(p) + across * x - (0.0, tip * (1.0 - abs(x)), 0.0)
                                               for x in (1.0, 0.0, -1.0)]))
    away = np.mean(points, axis=0) * np.array([0.0, 1.0, 0.0])
    fig.grid(rows, rect, skin, outward=away, back_rect=rect, upto=upto)


def _stole_points(fig: kit.Figure, x: float, heights) -> list:
    """Points of a stole's middle line at the given heights: on the bodice, then on the robe, never falling back
    toward the body steeply."""
    pts, z_hang = [], -1e9
    for y in heights:
        if y > 42.0:  # flat across, so its inner edge lies on the bust
            rs = fig.radius("torso", y)[0]
            p = max((fig.torso_point(math.degrees(math.asin(min(at / (rs + 0.5), 0.95))), y, 0.95)
                     for at in (abs(x) - 1.8, abs(x))), key=lambda q: q[2])
        else:
            rs = float(np.interp(y, [r[0] for r in ROBE][::-1], [r[1] for r in ROBE][::-1]))
            p = _robe_point(math.degrees(math.asin(min(x / rs, 0.95))), y, 1.1)
            if y > 37.0:
                p[2] = max(p[2], fig.torso_point(0, y, 2.0)[2])
        z_hang = max(p[2], z_hang - 0.18 * (pts[-1][1] - y if pts else 0.0))
        pts.append(np.array([x, y, z_hang]))
    return pts


def _stole(fig: kit.Figure) -> None:
    """The stole: two bands down her front, tucked under the sash and hanging on below it."""
    hang = fig.hang_skin()

    def skin(p):
        y = float(p[1])
        if y > 47.0:
            return "chest"
        return ("spine", "chest", (47.0 - y) / 6.0) if y > 41.0 else hang(p)
    for _, sgn in fig.sides:
        across = (1.0, 0.0, 0.0)
        _ribbon(fig, _stole_points(fig, sgn * STOLE_X, (57.5, 54.4, 51.4, 48.0, 44.8, 42.0)), across, 3.8, "extra_b",
                skin, v=(0.0, 0.62))
        low = _stole_points(fig, sgn * STOLE_X, (41.5, 38.0, 34.0, 30.0, 25.5))
        _ribbon(fig, low, across, 4.0, "extra_b", skin, v=(0.2, 1.0), point=2.0)
        end = low[-1] - (0.0, 2.0, 0.0)
        fig.gem(end + (0.0, -0.7, 0.0), 0.5, "bone", skin, length=1.6)
        with fig.no_outline():
            for x in (-0.28, 0.0, 0.28):  # its tassel
                fig.sweep([end + (x * 0.5, -1.3, 0.0), end + (x * 1.6, -3.6, 0.0)], [0.2, 0.1], "team", skin, sides=4,
                          upto=0)


def _back_panel(fig: kit.Figure) -> None:
    """A crimson panel down the back of the robe with her mark on it in bone: a closed eye with three lashes."""
    skin = fig.hang_skin()
    points = [_robe_point(180.0, y, 0.75) for y in (40.0, 36.0, 31.0, 26.0, 21.0, 16.5)]
    _ribbon(fig, points, (1.0, 0.0, 0.0), 6.4, "extra_c", skin, point=2.4)

    def at(x: float, y: float) -> np.ndarray:
        return _robe_point(180.0, y, 0.95) + (x, 0.0, 0.0)
    lid = [at(x, 30.2 + 0.32 * (x * x - 4.0) + 0.6) for x in (-2.2, -1.5, -0.6, 0.6, 1.5, 2.2)]
    fig.sweep(lid, [0.05, 0.2, 0.26, 0.26, 0.2, 0.05], "bone", skin, sides=4, upto=1)
    for x, length in ((-1.3, 1.5), (0.0, 2.3), (1.3, 1.5)):
        y = 30.2 + 0.32 * (x * x - 4.0) + 0.6
        fig.sweep([at(x, y), at(x * 1.1, y - length)], [0.18, 0.04], "bone", skin, sides=4, upto=0)
    fig.gem(at(0.0, 32.6), 0.5, "bone", skin, length=1.7, upto=1)


def _sash(fig: kit.Figure) -> None:
    """The wide crimson sash, a cord over it with a little skull for a buckle, a knot and two tails behind."""
    fig.shell("torso", 39.3, 43.7, "skirt", offset=lambda s: 1.25 + 0.45 * s, sides=16, v=(TRIM_V, 1.0), upto=1)
    waist = ("spine", "pelvis", 0.6)
    cord = [fig.torso_point(az, 41.7, 1.62) for az in np.linspace(0.0, 360.0, 17)]
    fig.sweep(cord, 0.24, "bone_dark", waist, sides=4, up=(0, 1, 0), smooth_angle=44.0, cap_start=False, cap_end=False,
              upto=0)
    skull = fig.torso_point(0.0, 41.9, 2.1)
    fig.sweep([skull + (0.0, y, 0.0) for y in (1.05, 0.75, 0.1, -0.35, -0.55, -1.0)],
              [0.0, (0.75, 0.6), (0.95, 0.75), (0.75, 0.62), (0.5, 0.5), (0.42, 0.4)], "bone", waist, sides=8, upto=0)
    for x in (-0.36, 0.36):
        with fig.no_outline():
            fig.gem(skull + (x, -0.05, 0.62), 0.27, "socket", waist, axis=(0, 0, 1), length=0.6, sides=6, upto=0)
    hang = fig.hang_skin()

    def skin(p):
        return "pelvis" if p[1] > 39.0 else hang(p)
    for dx, dy in ((1.7, 0.9), (-1.7, 0.7)):  # the loops of the knot
        knot = np.array(SASH_KNOT)
        fig.lock([knot, knot + (dx * 0.8, dy, -0.8), knot + (dx * 1.5, dy * 0.2, -0.4)], 2.2, 0.9, "pelvis",
                 rect="team", sides=6, up=(0, 0, -1), root=0.5, v=(0.5, 0.5), upto=1)
    fig.gem(np.array(SASH_KNOT) + (0.0, 0.0, -0.7), 0.7, "bone", "pelvis", axis=(0, 1, 0), length=1.0, upto=0)
    for dx, length, az in ((-0.7, 18.0, 132.0), (1.0, 14.0, 112.0)):
        a = math.radians(az)
        pts = [_robe_point(az, y, 1.0) if y < 39.0 else np.array(SASH_KNOT) + (dx, -0.6, -0.6)
               for y in np.linspace(SASH_KNOT[1] - 0.6, SASH_KNOT[1] - length, 5)]
        _ribbon(fig, pts, (math.cos(a), 0.0, -math.sin(a)), 2.3, "extra_b", skin, v=(0.3, 1.0), point=1.4)


def _sleeves(fig: kit.Figure) -> None:
    """Wide sleeves that open past the elbow, lined in navy, their lower edge drawn out into a long point; a shorter
    bell with a pointed edge over the upper arm."""
    for side, sgn in fig.sides:
        upper, fore, clav, cuff = f"upper_arm_{side}", f"forearm_{side}", f"clavicle_{side}", f"cuff_{side}"

        def skin(p, upper=upper, fore=fore, clav=clav, cuff=cuff):
            x, y = abs(float(p[0])), float(p[1])
            if y < 54.0:
                return cuff, fore, min(1.0, 0.25 + (54.0 - y) / 3.0)
            return (upper, clav, min(1.0, 0.4 + 0.15 * (x - 5.0))) if x < 12.0 else (fore, upper, np.clip(
                (x - 14.0) / 7.0, 0.0, 1.0))
        long = ((5.0, 2.5, 2.7, 0.0, 0.0), (9.0, 2.7, 2.9, 0.0, 0.0), (13.5, 2.9, 3.1, -0.1, 0.0),
                (17.0, 3.1, 3.3, -0.3, 0.0), (19.4, 3.7, 3.9, -0.6, 2.8), (21.4, 4.3, 4.5, -0.9, 8.4))
        _bell(fig, sgn, long, "sleeve", skin, 20, 0.0)
        _bell(fig, sgn, ((11.5, 3.2, 3.4, -0.1, 0.0), (14.0, 3.8, 4.1, -0.2, 0.0), (16.2, 4.6, 4.9, -0.4, 0.0)), "brim",
              skin, 18, 1.4)
        fig.shell(f"arm_{side}", 16.0, kit.ARM_END, "arm", sides=(14, 7, 4))
        for dz, length in ((0.3, 3.6), (-0.5, 2.6)):  # loose ends of the bandage
            at = np.array([sgn * 24.3, 56.7, dz])
            _ribbon(fig, [at, at + (sgn * 0.2, -length * 0.5, 0.2 * dz), at + (sgn * -0.1, -length, 0.5 * dz)],
                    (1.0, 0.0, 0.0), 0.75, "bandage", (fore, cuff, 0.7), point=0.5, upto=0)


def _bell(fig: kit.Figure, sgn: float, table, rect: str, skin, n: int, points: float) -> None:
    """A sleeve round the arm: rows of (x, half-height, half-depth, height of the centre, how far its underside hangs);
    every other column of the edge ends in a point."""
    n, rows = fig.pick(n, 10, 6), []
    for i, (x, ry, rz, dy, droop) in enumerate(table):
        ring = []
        for k in range(n):
            a = 2.0 * math.pi * (k + 0.5) / n
            low = max(0.0, -math.cos(a)) ** 3
            tip = points if i == len(table) - 1 and k % 2 else 0.0
            ring.append((sgn * (x + tip), kit.SHOULDER_Y + dy + ry * math.cos(a) - droop * low,
                         rz * math.sin(a) * (1.0 - 0.45 * low * min(droop / 8.0, 1.0))))
        rows.append(((x - table[0][0]) / (table[-1][0] - table[0][0]), ring))
    middle = (sgn * (table[0][0] + table[-1][0]) / 2.0, kit.SHOULDER_Y, 0.0)
    fig.grid(rows, rect, skin, outward=middle, back_rect="navy", closed=True, smooth_angle=44.0)


def _boots(fig: kit.Figure) -> None:
    """Pointed boots with a folded cuff and two buckled straps over wrapped leggings, under the robe's short front."""
    for side, sgn in fig.sides:
        leg, shin, x = f"leg_{side}", f"shin_{side}", sgn * kit.HIP_X
        fig.foot(side, rect="foot", size=0.88, heel=1.1)
        toe = [(x, y, z) for y, z in ((1.1, 4.6), (1.05, 6.4), (0.95, 8.4), (1.5, 10.0))]
        fig.sweep(toe, [(1.66, 0.98), (1.3, 0.86), (0.66, 0.5), (0.0, 0.0)], "foot", f"foot_{side}", sides=8,
                  up=(0, 1, 0), v=(0.66, 1.0), upto=1)
        fig.shell(leg, 3.6, 15.4, "leg", offset=lambda s: 0.6 - 0.3 * s, sides=12, v=(0.5, 1.0))
        fig.shell(leg, 14.0, 17.4, "leg", offset=0.1, sides=10, v=(0.35, 0.5), cap_hi="leather", upto=1)
        n = fig.pick(14, 8, 5)
        cuff = []
        for v, y, out in ((TRIM_V, 15.6, 0.62), (0.9, 14.4, 1.05), (1.0, 12.9, 1.3)):
            across, deep, z = fig.radius(leg, y)
            turns = [2.0 * math.pi * k / n for k in range(n)]
            tips = [1.2 if v == 1.0 and k % 2 else 0.0 for k in range(n)]
            cuff.append((v, [(x + (across + out) * math.sin(a), y - tip, z + (deep + out) * math.cos(a))
                             for a, tip in zip(turns, tips)]))
        fig.grid(cuff, "skirt", shin, outward=(x, 14.0, 0.0), back_rect="leather", closed=True, smooth_angle=44.0)
        for y in (9.2, 6.0):
            fig.shell(leg, y - 0.42, y + 0.42, "leather", offset=0.72, sides=10, upto=0)
            across, deep, z = fig.radius(leg, y)
            normal = np.array([0.74 * sgn, 0.0, 0.67])
            at = np.array([x, y, z]) + normal * (across + 0.8, 0, deep + 0.8)
            axes = ((0.67, 0, -0.74 * sgn), (0, 1, 0), normal)
            fig.box(at, (0.55, 0.62, 0.12), "iron", shin, axes=axes, upto=0)
            fig.box(at + normal * 0.08, (0.3, 0.33, 0.08), "socket", shin, axes=axes, upto=0)


def _lantern(fig: kit.Figure) -> None:
    """A forged hook out of the sash and a grave lantern on it: a little ghost light sits in the cage."""
    root = fig.torso_point(30.0, 41.4, 1.6)
    fig.sweep([root, root + (0.3, 0.8, 2.4), (HOOK[0], HOOK[1] + 1.6, HOOK[2] - 0.4),
               (HOOK[0], HOOK[1] + 0.4, HOOK[2] + 0.5)], 0.24, "iron_dark", "pelvis", sides=4, upto=1)
    skin = fig.chain_skin("lantern")
    top = np.array(HOOK) + (0.0, -1.3, 0.0)
    fig.tube([fig.ring(top + (0, 0.35, z), 0.5, 0.5, 0.5, skin) for z in (-0.1, 0.1)], 8, (0, 0, 1), (0, 1, 0),
             "iron", upto=0)
    roof = ((0.0, 0.0), (-0.3, 0.45), (-0.7, 0.55), (-1.5, 1.95), (-1.9, 1.95), (-1.95, 1.2))
    fig.sweep([top + (0.0, y, 0.0) for y, _ in roof], [r for _, r in roof], "iron_dark", skin, sides=6,
              smooth_angle=30.0)
    body = top + (0.0, -4.3, 0.0)
    for k in range(fig.pick(4, 0, 0)):  # the cage's bars
        a = math.radians(45.0 + 90.0 * k)
        off = np.array([math.sin(a), 0.0, math.cos(a)])
        bar = [top + off * 1.35 + (0, -1.8, 0), body + off * 1.75, body + off * 1.35 + (0, -2.5, 0)]
        fig.sweep(bar, 0.13, "iron", skin, sides=4, smooth_angle=44.0)
    fig.sweep([body + (0.0, y, 0.0) for y in (-2.4, -2.8, -3.1, -3.9)], [1.6, 1.75, 1.0, 0.0], "iron_dark", skin,
              sides=6, smooth_angle=30.0)
    with fig.no_outline():
        ghost = ((-1.9, 0.0), (-1.7, 0.8), (-0.8, 1.2), (0.2, 1.05), (1.0, 0.6), (1.7, 0.25), (2.2, 0.0))
        fig.sweep([body + (0.12 * math.sin(3.0 * y), y, 0.0) for y, _ in ghost], [r for _, r in ghost], "glow", skin,
                  sides=8)
        for x in (-0.42, 0.42):  # its eyes
            fig.gem(body + (x, -0.3, 1.1), 0.32, "socket", skin, axis=(0, 0, 1), length=0.5, sides=6, upto=0)


def _keys(fig: kit.Figure) -> None:
    """A ring of old keys and bone charms on a cord from her right hip."""
    skin = fig.chain_skin("pelvis", "keys")
    top, tip = np.array(KEYS), np.array(KEYS_TIP)
    with fig.no_outline():
        fig.sweep([top, tip + (0.0, 2.4, 0.0)], 0.1, "leather", skin, sides=3, upto=1)
    ring = tip + (0.0, 2.0, 0.0)
    fig.tube([fig.ring(ring + (0, 0, -0.14), 0.95, 0.95, 0.0, skin),
              fig.ring(ring + (0, 0, 0.14), 0.95, 0.95, 1.0, skin)], 8, (0, 0, 1), (0, 1, 0), "iron", upto=0)
    for k, (dx, length, rect) in enumerate(((-0.7, 3.4, "iron"), (0.1, 4.2, "bone"), (0.85, 3.0, "iron"))):
        bow = ring + np.array([dx, -1.1, 0.15 * k])
        fig.gem(bow, 0.52, rect, skin, axis=(0, 0, 1), length=0.3, sides=6)
        end = bow + np.array([dx * 0.3, -length, 0.0])
        fig.sweep([bow, end], 0.14, rect, skin, sides=4, upto=1)
        for up in (0.25, 0.95):
            fig.box(end + (0.36, up, 0.0), (0.3, 0.2, 0.09), rect, skin, upto=0)
    fig.gem(top + (tip - top) * 0.35 + (0.2, 0.0, 0.3), 0.45, "bone", skin, length=1.6, upto=0)


def build(fig: kit.Figure) -> None:
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.hand(side)
    _boots(fig)
    _robe(fig)
    _stole(fig)
    _back_panel(fig)
    _sash(fig)
    _sleeves(fig)
    _hood(fig)
    _skull_mask(fig)
    _hair(fig)
    _lantern(fig)
    _keys(fig)


FIELD, FIELD_SHADE = (205, 205, 205), (150, 150, 150)  # crimson cloth and its folds, before the team colour


def _thread(canvas: P.Canvas, name: str, mask, colour=BONE) -> None:
    """Embroidery over a rect: thread keeps its own colour on the team's cloth."""
    canvas.px(name)[...] = P.mix(canvas.px(name), colour, mask)
    canvas.masks(name)[..., 2] *= 1.0 - np.asarray(mask, np.float32)


def _paint_robe(canvas: P.Canvas, rng) -> None:
    """The bodice, the skirt with its border of grave marks and the two pairs of sleeves."""
    u, v = canvas.uv("torso")  # bodice: black, a navy placket, seams
    x = np.abs(u - 0.5)
    coat = P.mix(P.flat(u, CLOTH), CLOTH_DARK, P.edge(x, 0.33, 0.004))
    coat = P.mix(coat, NAVY, P.edge(0.06 - x, 0.0, 0.003))
    coat = P.mix(coat, NAVY_DARK, P.line(x, 0.0, 0.006))
    coat = P.mix(coat, CLOTH_LIGHT, np.maximum(P.line(x, 0.21, 0.0025), P.line(x, 0.42, 0.0025)))
    canvas.put("torso", coat)

    u, v = canvas.uv("skirt")
    skirt = P.mix(P.flat(u, CLOTH), CLOTH_DARK, P.folds(rng, u, v / TRIM_V, 22, depth=0.9) * (v < TRIM_V))
    skirt = P.mix(skirt, CLOTH_LIGHT, P.line((u * 11.0) % 1.0, 0.3, 0.02, 0.012) * P.band(v, 0.1, 0.7))
    trim = P.band(v, TRIM_V, 1.0)
    canvas.put("skirt", P.mix(skirt, FIELD, trim))
    canvas.set_team("skirt", trim)
    t = (v - TRIM_V) / (1.0 - TRIM_V)
    _thread(canvas, "skirt", P.line(t, 0.17, 0.05, 0.02), CLOTH_DARK)
    _thread(canvas, "skirt", np.maximum(P.line(t, 0.06, 0.055, 0.02), P.line(t, 0.93, 0.045, 0.02)))
    cell = ((u * 34.0) % 1.0 - 0.5) * 2.0  # grave marks: lozenges with a bone knot between them
    lozenge = 0.52 - np.abs(cell) - np.abs(t - 0.55) / 0.42
    _thread(canvas, "skirt", P.edge(lozenge, 0.0, 0.06) * trim, RED_DARK)
    _thread(canvas, "skirt", P.edge(0.18 - np.hypot(np.abs(cell) - 1.0, (t - 0.55) / 0.42), 0.0, 0.05) * trim)

    for name, count in (("sleeve", 7), ("brim", 6)):  # long sleeves, and a lighter bell over the upper arm
        u, v = canvas.uv(name)
        light, dark = (CLOTH, CLOTH_DARK) if name == "sleeve" else (CLOTH_LIGHT, CLOTH)
        edge = 0.76 if name == "sleeve" else 0.62
        img = P.mix(P.flat(u, light), dark, P.folds(rng, u, v, count, 0.7) * (v < edge))
        canvas.put(name, P.mix(img, FIELD, P.edge(v, edge, 0.004)))
        canvas.set_team(name, P.edge(v, edge, 0.004))
        _thread(canvas, name, P.line(v, edge + 0.03, 0.014, 0.004), CLOTH_DARK)
        _thread(canvas, name, np.maximum(P.line(v, edge, 0.016, 0.004), P.line(v, 0.975, 0.012, 0.004)))


def _paint_hood(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("headgear")  # the hood a step lighter than the robe; crimson round the opening and on the cowl
    hood = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH, P.folds(rng, u, v / 0.8, 11, depth=0.8) * (v < 0.8))
    hood = P.mix(hood, CLOTH, P.line(u, 0.5, 0.004) * (v < 0.8))
    front = np.minimum(u, 1.0 - u)
    reach = 0.052 * (1.0 - np.clip((v - 0.5) / 0.1, 0.0, 1.0))
    facing = P.edge(reach - front, 0.0, 0.004)
    cowl = P.edge(v, 0.80, 0.004)
    canvas.put("headgear", P.mix(hood, FIELD, np.maximum(facing, cowl)))
    canvas.set_team("headgear", np.maximum(facing, cowl))
    _thread(canvas, "headgear", P.line(v, 0.775, 0.012, 0.004), CLOTH_DARK)
    _thread(canvas, "headgear", np.maximum(P.line(v, 0.80, 0.011, 0.004), P.line(v, 0.95, 0.009, 0.004)))
    _thread(canvas, "headgear", P.line(front, reach + 0.004, 0.005, 0.003) * P.band(v, 0.0, 0.6))
    dot = np.hypot((front - 0.026) / 0.011, (((v * 22.0) % 1.0) - 0.5) / 0.28)
    _thread(canvas, "headgear", P.edge(1.0 - dot, 0.0, 0.12) * P.band(v, 0.1, 0.5))
    u, v = canvas.uv("cloak")  # the hood's tail: a seam, crimson from the rings down
    tail = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH, P.edge(np.abs(u - 0.5), 0.3, 0.004))
    canvas.put("cloak", P.mix(tail, FIELD, P.edge(v, 0.6, 0.004)))
    canvas.set_team("cloak", P.edge(v, 0.6, 0.004))
    _thread(canvas, "cloak", P.line((v * 26.0) % 1.0, 0.5, 0.28, 0.06) * P.line(np.minimum(u, 1.0 - u), 0.0, 0.022))


def _paint_stole(canvas: P.Canvas) -> None:
    """The stole and the back panel: crimson, bordered in bone thread; the stole with a column of closed eyes,
    lozenges and bars."""
    u, v = canvas.uv("extra_b")
    x, y = u - 0.5, (v * 6.0) % 1.0 - 0.5
    canvas.put("extra_b", P.mix(P.flat(u, FIELD), FIELD_SHADE, P.edge(np.abs(x), 0.43, 0.01)))
    canvas.set_team("extra_b", np.ones_like(u))
    _thread(canvas, "extra_b", P.line(np.abs(x), 0.37, 0.028, 0.008))
    _thread(canvas, "extra_b", P.line(np.abs(x), 0.30, 0.013, 0.008), RED_DARK)
    eye = P.edge(np.floor(v * 6.0) % 2.0, 0.5, 0.01)
    lid = P.line(y, 0.16 - 2.6 * x * x, 0.05, 0.02) * P.edge(0.21 - np.abs(x), 0.0, 0.01)
    for lx in (-0.12, 0.0, 0.12):
        lid = np.maximum(lid, P.line(x, lx, 0.014, 0.006) * P.band(y, 0.1, 0.36 - 1.2 * abs(lx)))
    lozenge = np.abs(np.abs(x) / 0.17 + np.abs(y) / 0.34 - 0.8)
    rune = np.maximum(P.edge(0.16 - lozenge, 0.0, 0.05), P.edge(0.05 - np.hypot(x, y * 0.5), 0.0, 0.01))
    _thread(canvas, "extra_b", np.where(eye > 0.5, lid, rune) * P.band(v, 0.0, 0.93))
    u, v = canvas.uv("extra_c")
    x = np.abs(u - 0.5)
    canvas.put("extra_c", P.mix(P.flat(u, FIELD), FIELD_SHADE, P.line(x, 0.18, 0.03 * v, 0.006)))
    canvas.set_team("extra_c", np.ones_like(u))
    _thread(canvas, "extra_c", P.edge(x, 0.47, 0.006), CLOTH_DARK)
    _thread(canvas, "extra_c", np.maximum(P.line(x, 0.44, 0.016, 0.006), P.line(x, 0.37, 0.016, 0.006) *
                                          P.line((v * 30.0) % 1.0, 0.5, 0.3, 0.06)))


def _paint_bones(canvas: P.Canvas) -> None:
    """The deer's skull: u = 0.5 along its brow, v from the back of the cranium to the nose."""
    u, v = canvas.uv("extra_a")
    x = np.abs(u - 0.5)
    skull = P.mix(P.flat(u, BONE), BONE_DARK, P.edge(x, 0.3, 0.004))
    seam = 0.006 * np.sin(v * 60.0)
    skull = P.mix(skull, BONE_DARK, P.line(u, 0.5 + seam, 0.007) * P.band(v, 0.08, 0.62))
    skull = P.mix(skull, BONE_DARK, P.line(v, 0.27 + 0.9 * x * x + 0.4 * seam, 0.006) * (x < 0.3))
    for y0, length in ((0.1, 0.1), (0.2, 0.07), (0.44, 0.09)):  # cracks
        skull = P.mix(skull, BONE_DARK, P.line(x, 0.13 + 0.3 * (v - y0), 0.004) * P.band(v, y0, y0 + length))
    nose = P.edge(1.0 - np.hypot((x - 0.055) / (0.02 + 0.12 * (v - 0.68)), (v - 0.83) / 0.12), 0.0, 0.05)
    skull = P.mix(skull, (18, 14, 22), nose)
    skull = P.mix(skull, BONE_DARK, P.line(x, 0.36, 0.006) * P.band(v, 0.5, 0.96))
    teeth = P.line((v * 34.0) % 1.0, 0.5, 0.2, 0.08) * P.band(x, 0.36, 0.42) * P.band(v, 0.55, 0.8)
    canvas.put("extra_a", P.mix(skull, (18, 14, 22), teeth), spec=0.12)


def _paint_limbs(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    u, v = canvas.uv("arm")  # bandaged forearms: each turn overlaps the next, a line under its edge
    turn = (v * 13.0 + 0.7 * u) % 1.0
    arm = P.mix(P.flat(u, BANDAGE), (164, 156, 148), P.edge(turn, 0.62, 0.03))
    arm = P.mix(arm, BANDAGE_DARK, np.maximum(P.line(turn, 0.05, 0.10, 0.03), P.edge(np.abs(u - 0.5), 0.37, 0.004)))
    canvas.put("arm", arm)
    glove.paint(canvas, GLOVES)
    u, v = canvas.uv("leg")  # leggings wound with straps above, the boots' shafts below
    x = np.abs(u - 0.5)
    strap = np.maximum(P.line((v * 12.0 + u) % 1.0, 0.5, 0.12, 0.03), P.line((v * 12.0 - u) % 1.0, 0.5, 0.12, 0.03))
    leg = P.mix(P.flat(u, NAVY), CLOTH_DARK, strap)
    boot = P.mix(P.flat(u, LEATHER), LEATHER_DARK, P.edge(x, 0.33, 0.004))
    boot = P.mix(P.mix(boot, LEATHER_DARK, P.line(x, 0.0, 0.01)), BONE_DARK, P.line(x, 0.05, 0.006) *
                 P.line((v * 44.0) % 1.0, 0.5, 0.28, 0.06))
    canvas.put("leg", P.mix(leg, boot, P.edge(v, 0.5, 0.002)), spec=0.05)
    u, v = canvas.uv("foot")  # soft boots: a seam round the toe, a strap over the instep
    x = np.abs(u - 0.5)
    boot = P.mix(P.flat(u, LEATHER), LEATHER_DARK, np.maximum(P.edge(x, 0.33, 0.004), P.line(v, 0.36, 0.05, 0.006)))
    stitches = P.line((u * 24.0) % 1.0, 0.5, 0.3, 0.06)
    boot = P.mix(boot, BONE_DARK, P.line(v, 0.62 + 0.6 * x * x, 0.012, 0.005) * stitches)
    canvas.put("foot", boot, spec=0.08)


def _heavy_lid(img, X, Y, sgn: float):
    """An eyelid that has sunk half over the kit's open eye, with its lash, its crease and a new glint under it."""
    ex, ey = (X - sgn * 2.12) / 1.22 * sgn, Y / 1.18
    low = 0.30 - 0.13 * ex - 0.16 * ex * ex
    over = P.edge(ey, low, 0.015) * P.edge(1.36 - ey, 0.0, 0.03)
    img = P.mix(img, SKIN, over * P.edge(1.5 - np.abs(ex), 0.0, 0.02))
    shadow = np.clip(1.0 - (ey - low) / 0.75, 0.0, 1.0) * P.edge(1.02 - np.abs(ex), 0.0, 0.03)
    img = P.mix(img, (196, 158, 212), over * shadow)

    def at(a: float, up: float = 0.0) -> tuple:
        return sgn * (2.12 + 1.22 * a), 1.18 * (0.30 - 0.13 * a - 0.16 * a * a + up)
    lash = P.stroke(X, Y, [at(a, 0.05) for a in (-1.04, -0.6, -0.1, 0.4, 0.8, 1.05)] + [at(1.4, 0.24)],
                    [0.05, 0.15, 0.22, 0.27, 0.32, 0.26, 0.02])
    lash = np.maximum(lash, P.stroke(X, Y, [at(0.9, -0.06), at(1.22, 0.0), at(1.36, 0.06)], [0.16, 0.09, 0.01]))
    img = P.mix(img, (44, 28, 62), lash)
    crease = P.stroke(X, Y, [at(a, 0.42 - 0.1 * abs(a)) for a in (-0.7, -0.2, 0.3, 0.85)], [0.02, 0.055, 0.06, 0.02])
    img = P.mix(img, (158, 118, 176), crease)
    glint = P.edge(1.0 - np.hypot((X - sgn * 2.12 + 0.3) / 0.19, (Y - 0.03) / 0.17), 0.0, 0.12)
    return P.mix(img, (255, 255, 255), glint)


def _paint_face(canvas: P.Canvas) -> None:
    """Half asleep: heavy lids, dark circles, a small yawn."""
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR, iris=IRIS, iris_dark=(30, 104, 92),
                                iris_light=(206, 255, 206), eye_shape="sleepy", eye_size=1.02, pupil="round",
                                lash=(44, 28, 62), lash_weight=1.2, eyeshadow=(170, 132, 190), brow="worried",
                                brow_colour=HAIR_DARK, mouth="line", lip=(150, 100, 120), blush=0.35,
                                blush_colour=(236, 160, 196), hairline=3.0, marks=("mole_r",)))
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    img = canvas.px("face")
    for sgn in (-1.0, 1.0):
        img[...] = _heavy_lid(img, X, Y, sgn)
    for sgn in (-1.0, 1.0):  # dark circles: a soft tone and one pen line
        bag = np.exp(-(((X - sgn * 2.2) / 0.95) ** 2 + ((Y + 1.12) / 0.2) ** 2) * 1.4)
        img[...] = P.mix(img, (188, 160, 204), 0.7 * bag)
        line = P.stroke(X, Y, [(sgn * 1.5, -1.16), (sgn * 2.1, -1.32), (sgn * 2.8, -1.2)], [0.02, 0.07, 0.02])
        img[...] = P.mix(img, (150, 116, 166), 0.8 * line)
    mouth = np.hypot((X + 0.06) / 0.27, (Y + 2.5) / 0.17)
    img[...] = P.mix(img, SKIN, P.edge(0.62 - np.hypot(X, (Y + 2.46) / 0.7), 0.0, 0.05))  # over the kit's line
    img[...] = P.mix(img, (126, 58, 84), P.edge(1.0 - mouth, 0.0, 0.08))
    img[...] = P.mix(img, (206, 112, 136), P.edge(0.72 - mouth, 0.0, 0.08) * P.edge(-2.52 - Y, 0.0, 0.03))


def paint(canvas: P.Canvas, rng) -> None:
    _paint_limbs(canvas)
    _paint_face(canvas)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng)
    _paint_robe(canvas, rng)
    _paint_hood(canvas, rng)
    _paint_stole(canvas)
    _paint_bones(canvas)
