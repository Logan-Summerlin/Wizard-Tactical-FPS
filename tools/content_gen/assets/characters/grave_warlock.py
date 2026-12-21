"""Grave Warlock (Ashen Covenant): a quiet, deadpan necromancer who would rather be asleep.

She wears a deep hood up, its long pointed tail hanging down her back, with a pale deer skull
and its antlers pushed up on the hood's top; under it a straight bone-white hime cut (a blunt
fringe, cheek-length side locks and two long locks in front of the shoulders). Her face is
very pale with half-closed violet eyes and dark lids. A black coat-robe with a tall collar runs
to her ankles over pointed boots, buttoned with bone toggles; long loose sleeves end in pointed
cuffs that hang. A chain belt carries vertebrae and a bone charm on her left hip and a skull
lantern with a sickly green flame on her right. The team colour is the hood and a broad band
down the coat's front and around its hem.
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
SCHEME_PENDING = True     # not yet in her side's new colours: delete this line when she passes the value rule

BUILD = kit.Build(bust=0.9, waist=0.95, hips=0.98, shoulders=0.96, head=1.02)

SKIN, SKIN_SHADE = (246, 236, 236), (206, 192, 212)
HAIR, HAIR_DARK, HAIR_LIGHT = (236, 232, 224), (176, 168, 188), (255, 255, 250)
COAT, COAT_DARK = (40, 36, 48), (24, 22, 32)
SLATE, SLATE_DARK = (88, 88, 102), (60, 60, 74)
VIOLET, VIOLET_DARK = (112, 84, 138), (78, 58, 102)
BONE, BONE_DARK = (232, 222, 196), (176, 162, 140)
GLOW = (150, 255, 120)
IRIS = (168, 112, 224)

SWATCHES = {
    "bone": P.Swatch(BONE, spec=0.15),
    "bone_dark": BONE_DARK,
    "chain": P.Swatch((120, 116, 132), spec=0.7),
    "glow": P.Swatch(GLOW, illum=1.0),
    "trim": VIOLET,
    "boot": (34, 30, 40),
    "team": P.Swatch((0, 0, 0), team=True),
    "socket": (18, 14, 22),
}

HOOD_TAIL = ((0.0, 72.8, -7.0), (0.0, 62.0, -10.2), (0.0, 45.0, -9.8))
LOCK_ROOT, LOCK_MID, LOCK_TIP = (4.6, 63.0, 2.6), (5.2, 54.5, 4.3), (5.0, 46.0, 4.6)
CUFF, CUFF_TIP = (24.5, 55.4, -0.4), (27.0, 47.0, -0.6)
LANTERN, LANTERN_TIP = (-7.6, 38.6, 3.4), (-8.6, 30.0, 4.6)
CHARM, CHARM_TIP = (7.4, 38.4, 2.8), (8.2, 31.5, 3.6)

JOINTS = [
    ("hood_tail", "head", HOOD_TAIL[0], Dangle(stiffness=55.0, damping=5.0, hang=0.7, limit=55.0, radius=1.6)),
    ("hood_tail2", "hood_tail", HOOD_TAIL[1], Dangle(tip=HOOD_TAIL[2], stiffness=40.0, damping=4.5, hang=0.9,
                                                     limit=60.0, radius=1.0)),
    ("lock_l", "head", LOCK_ROOT, Dangle(stiffness=50.0, damping=5.0, hang=0.8, limit=45.0)),
    ("lock_l2", "lock_l", LOCK_MID, Dangle(tip=LOCK_TIP, stiffness=40.0, damping=4.5, hang=0.9, limit=50.0)),
    ("lock_r", "head", (-LOCK_ROOT[0], LOCK_ROOT[1], LOCK_ROOT[2]),
     Dangle(stiffness=50.0, damping=5.0, hang=0.8, limit=45.0)),
    ("lock_r2", "lock_r", (-LOCK_MID[0], LOCK_MID[1], LOCK_MID[2]),
     Dangle(tip=(-LOCK_TIP[0], LOCK_TIP[1], LOCK_TIP[2]), stiffness=40.0, damping=4.5, hang=0.9, limit=50.0)),
    ("cuff_l", "forearm_l", CUFF, Dangle(tip=CUFF_TIP, stiffness=60.0, damping=6.0, hang=1.0, limit=100.0)),
    ("cuff_r", "forearm_r", (-CUFF[0], CUFF[1], CUFF[2]),
     Dangle(tip=(-CUFF_TIP[0], CUFF_TIP[1], CUFF_TIP[2]), stiffness=60.0, damping=6.0, hang=1.0, limit=100.0)),
    ("lantern", "pelvis", LANTERN, Dangle(tip=LANTERN_TIP, stiffness=70.0, damping=4.0, hang=1.0, limit=60.0,
                                          radius=1.4)),
    ("charm", "pelvis", CHARM, Dangle(tip=CHARM_TIP, stiffness=55.0, damping=4.0, hang=1.0, limit=60.0)),
]

# Half asleep on her feet: head tipped to one side, chin down.
STANCE = {"head": Q.chain(Q.rz(-6.0), Q.rx(4.0))}


def _mirror(p, sgn):
    return np.array([p[0] * sgn, p[1], p[2]])


# --------------------------------------------------------------------------- hood

# y, z of the centre, half-width, depth behind, depth in front, half-opening at the front (degrees), skin
HOOD_ROWS = (
    (76.0, -2.8, 2.2, 2.2, 2.4, 0.0, "head"),
    (75.0, -1.8, 3.8, 3.6, 4.4, 0.0, "head"),
    (73.4, -1.0, 5.0, 4.6, 5.9, 0.0, "head"),
    (71.6, -0.4, 5.6, 5.1, 6.6, 30.0, "head"),
    (69.2, -0.1, 5.9, 5.3, 6.6, 44.0, "head"),
    (66.4, 0.0, 5.8, 5.3, 6.3, 46.0, "head"),
    (64.0, 0.0, 5.4, 5.1, 6.0, 40.0, "head"),
    (62.4, 0.1, 5.2, 4.9, 5.8, 24.0, ("head", "neck", 0.6)),
    (61.0, 0.2, 6.4, 5.2, 5.6, 0.0, ("neck", "chest", 0.5)),
    (59.6, 0.2, 9.6, 5.8, 6.1, 0.0, "chest"),
    (57.6, 0.2, 11.6, 6.4, 6.6, 0.0, "chest"),
    (55.2, 0.2, 12.0, 7.0, 7.1, 0.0, "chest"),
)


def _hood_rows(fig: kit.Figure, inset: float, reverse: bool):
    """Rows of the hood from the crown down; the last row (the hem of the cowl) is cut in points."""
    n = fig.pick(25, 13, 9)
    rows = []
    for i, (y, z, rs, rb, rf, opening, _) in enumerate(HOOD_ROWS):
        a0 = math.radians(opening)
        points = []
        for j in range(n):
            a = a0 + (2.0 * math.pi - 2.0 * a0) * j / (n - 1)
            depth = (rf if math.cos(a) > 0.0 else rb) - inset
            drop = 2.4 * (j % 2) if i == len(HOOD_ROWS) - 1 and fig.lod < 2 else 0.0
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
    fig.grid(_hood_rows(fig, 0.18, True), "shadow", _hood_skin, smooth_angle=70.0)
    # a violet trim along the rim of the opening
    edge = []
    for y, z, rs, rb, rf, opening, _ in HOOD_ROWS[2:9]:
        a = math.radians(max(opening, 0.0))
        edge.append(np.array([rs * math.sin(a), y, z + rf * math.cos(a)]))
    path = [_mirror(p, -1.0) for p in reversed(edge)] + edge[1:]
    with fig.no_outline():
        fig.sweep(path, (0.32, 0.32), "trim", _hood_skin, sides=5, cap_start=False, cap_end=False, upto=1)
    # the tail: a long point from the crown down her back, a bone bead at its end
    skin = fig.chain_skin("head", "hood_tail", "hood_tail2")
    tail = [(0.0, 75.4, -2.8), (0.0, 74.6, -5.0), HOOD_TAIL[0], (0.0, 68.0, -9.0), HOOD_TAIL[1], (0.0, 56.0, -10.6),
            (0.0, 50.0, -10.2), HOOD_TAIL[2]]
    radii = [(2.2, 2.0), (1.8, 1.6), (1.45, 1.3), (1.15, 1.0), (0.9, 0.8), (0.65, 0.55), (0.4, 0.35), (0.0, 0.0)]
    fig.sweep(tail, radii, "cloak", skin, sides=8, up=(0, 1, 0), cap_end=False)
    fig.gem(np.array(HOOD_TAIL[2]) + (0.0, -0.6, 0.0), 0.55, "bone", skin, length=1.8, upto=1)


def _skull_mask(fig: kit.Figure) -> None:
    """A deer skull mask pushed up onto the hood: its long face points up, the eye sockets look
    forward and glow, and the antlers spread wide above the hood."""
    c = np.array([0.9, 76.2, 0.4])
    d = np.array([0.2, 0.74, 0.62])
    d /= np.linalg.norm(d)
    face = np.array([0.0, 0.0, 1.0]) - d * d[2]           # the side of the skull that faces forward
    face /= np.linalg.norm(face)
    side = np.cross(d, face)
    fig.ball(c, 2.5, "bone", "head", sides=10, squash=(1.05, 0.95, 0.85))
    path = [c + d * 0.8, c + d * 3.0, c + d * 5.0, c + d * 6.6]
    fig.sweep(path, [(1.95, 1.4), (1.5, 1.15), (1.0, 0.8), (0.55, 0.42)], "extra_a", "head", sides=8,
              up=tuple(face), upto=2)
    for sgn in (1.0, -1.0):
        eye = c + side * sgn * 1.75 + face * 1.0 + d * 0.6
        fig.ball(eye, 0.75, "socket", "head", sides=6, squash=(1.0, 1.0, 0.6), upto=1)
        with fig.no_outline():
            fig.ball(eye + face * 0.4, 0.28, "glow", "head", sides=4, upto=0)
        _antler(fig, c + side * sgn * 1.5 - face * 0.8 + d * 0.5, sgn, side, face)


def _antler(fig: kit.Figure, root, sgn: float, side, face) -> None:
    """A branching antler from the skull, up and out to one side."""
    out, up, back = side * sgn, np.array([0.0, 1.0, 0.0]), -face
    a = root + out * 1.2 + up * 1.4 + back * 0.6
    b = a + out * 1.8 + up * 2.4 + back * 0.6
    c = b + out * 0.6 + up * 2.6 + back * 0.2
    tip = c + out * -0.4 + up * 1.0 - back * 0.4
    fig.sweep([root, a, b, c, tip], [(0.42, 0.42), (0.36, 0.36), (0.3, 0.3), (0.22, 0.22), (0.0, 0.0)], "bone",
              "head", sides=5)
    for start, direction, length, keep in ((a, out * 1.0 + up * 0.5 - back * 0.9, 2.0, 1),
                                           (b, out * 1.2 + up * 0.7, 2.1, 1),
                                           (c, out * 0.7 + up * 0.6 + back * 0.6, 1.5, 0)):
        direction = direction / np.linalg.norm(direction)
        fig.sweep([start, start + direction * length * 0.6, start + direction * length + up * 0.3],
                  [(0.26, 0.26), (0.18, 0.18), (0.0, 0.0)], "bone", "head", sides=4, upto=keep)


# --------------------------------------------------------------------------- hair

def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.4, hairline=70.4, temple=60.0, ear=82.0, nape=64.0)
    # a blunt fringe: flat strands cut straight just above the eyes
    for az in (-44, -28, -13, 0, 13, 28, 44):
        root = fig.head_point(az * 0.7, 71.4, 0.45)
        mid = fig.head_point(az, 69.4, 0.75)
        tip = fig.head_point(az, 67.6, 0.62)
        fig.sweep([root, mid, tip], [(1.2, 0.35), (1.45, 0.42), (1.35, 0.3)], "hair", "head", sides=5,
                  up=(0, 0, 1), v=(0.1, 0.9), upto=1 if abs(az) < 40 else 0)
    for side, sgn in fig.sides:
        # hime side locks, cut straight at the jaw
        root, mid, tip = fig.head_point(sgn * 72, 70.0, 0.5), fig.head_point(sgn * 80, 66.0, 0.8), \
            fig.head_point(sgn * 78, 62.6, 1.0)
        fig.sweep([root, mid, tip], [(1.3, 0.5), (1.7, 0.6), (1.6, 0.5)], "hair", "head", sides=5,
                  up=(sgn, 0, 0.3), v=(0.1, 0.9))
        # the long locks in front of the shoulders
        skin = fig.chain_skin("head", f"lock_{side}", f"lock_{side}2")
        path = [fig.head_point(sgn * 88, 68.4, 0.4), _mirror(LOCK_ROOT, sgn), _mirror((5.1, 58.8, 3.8), sgn),
                _mirror(LOCK_MID, sgn), _mirror((5.15, 50.0, 4.6), sgn), _mirror(LOCK_TIP, sgn)]
        fig.lock(path, 2.8, 1.0, skin, sides=5, up=(0, 0, 1), root=0.8, v=(0.1, 1.0))


# --------------------------------------------------------------------------- coat

def _coat(fig: kit.Figure) -> None:
    fig.shell("torso", 37.0, 59.6, "torso", offset=lambda s: 0.3 + 0.25 * s, sides=14, cap_hi="skin")
    hem = lambda az: 1.8 * (1.0 - math.cos(math.radians(az))) + 0.6 * abs(math.sin(math.radians(az * 3.0)))
    fig.skirt([(41.0, 5.6, 4.2, 0.2), (36.5, 7.8, 5.6, 0.0), (28.0, 9.0, 6.6, 0.0), (18.0, 10.2, 7.6, 0.0),
               (9.0, 11.4, 8.6, 0.0)], rect="skirt", skin=fig.hang_skin(), columns=20, hem=hem)
    # bone toggles down the front
    for y in (55.0, 51.6, 48.2, 44.8):
        p = fig.torso_point(0, y, 0.8)
        fig.box(p, (0.75, 0.26, 0.26), "bone", "chest" if y > 47 else "spine", upto=0)
    # chain belt, low on the hips and slanting
    rows = []
    for k in range(fig.pick(18, 12, 8) + 1):
        az = 360.0 * k / fig.pick(18, 12, 8)
        y = 39.2 - 1.6 * math.sin(math.radians(az))
        rows.append(fig.torso_point(az, y, 0.9) if y > 38.0 else fig.torso_point(az, y, 1.0))
    with fig.no_outline():
        fig.sweep(rows, (0.32, 0.32), "chain", "pelvis", sides=4, cap_start=False, cap_end=False, upto=1)


def _sleeves(fig: kit.Figure) -> None:
    for side, sgn in fig.sides:
        rings = []
        rows = ((5.0, 2.4, 2.6, 0.0, ("upper_arm_" + side, "clavicle_" + side, 0.4)),
                (8.0, 2.6, 2.8, 0.0, ("upper_arm_" + side, "clavicle_" + side, 0.85)),
                (13.0, 2.6, 2.8, 0.0, "upper_arm_" + side),
                (18.5, 2.6, 2.9, -0.2, ("upper_arm_" + side, "forearm_" + side, 0.5)),
                (23.0, 3.0, 3.4, -0.4, "forearm_" + side),
                (27.6, 3.5, 4.0, -0.6, "forearm_" + side))
        for x, rs, rf, dy, skin in rows:
            rings.append(fig.ring((sgn * x, 58.0 + dy, 0.0), rs, rf, (x - 5.0) / 22.6, skin))
        fig.tube(rings, 10, (sgn, 0, 0), (0, 0, 1), "sleeve", cap_end="shadow", bulge_end=-2.0)
        _cuff(fig, side, sgn)


def _cuff(fig: kit.Figure, side: str, sgn: float) -> None:
    """The pointed end of the sleeve that hangs from the cuff."""
    fore, cuff = f"forearm_{side}", f"cuff_{side}"
    top = [(sgn * x, 55.0, z) for x, z in ((21.5, -0.6), (24.0, -0.8), (26.4, -0.9), (27.8, -0.9))]
    mid = [(sgn * x, 51.5, z) for x, z in ((23.6, -0.7), (25.0, -0.9), (26.4, -1.0), (27.4, -1.0))]
    tip = [(sgn * x, 47.0, -0.9) for x in (26.6, 26.8, 27.0, 27.2)]

    def skin(p):
        return fore if p[1] > 54.0 else (cuff, fore, 0.7) if p[1] > 50.0 else cuff
    fig.grid([(0.7, top), (0.85, mid), (1.0, tip)], "sleeve", skin, outward=(sgn * 25.0, 51.0, 3.0),
             back_rect="shadow")


def _boots(fig: kit.Figure) -> None:
    for side, sgn in fig.sides:
        fig.foot(side, rect="foot", heel=1.2)
        fig.shell(f"leg_{side}", 3.6, 10.0, "boot", offset=0.25, sides=8, cap_hi="boot")


# --------------------------------------------------------------------------- charms

def _lantern(fig: kit.Figure) -> None:
    skin = fig.chain_skin("pelvis", "lantern")
    top = np.array(LANTERN)
    skull = np.array(LANTERN_TIP) + np.array([0.0, 2.4, 0.0])
    with fig.no_outline():
        fig.sweep([top, skull + (0, 1.8, 0)], (0.14, 0.14), "chain", skin, sides=3, upto=1)
    fig.ball(skull, 1.8, "extra_c", skin, sides=8, squash=(0.95, 1.0, 1.05))
    fig.box(skull + (0.0, -1.2, 0.5), (0.8, 0.35, 0.7), "bone", skin, upto=1)
    with fig.no_outline():
        fig.gem(skull + (0.0, -2.2, 0.2), 0.55, "glow", skin, length=1.8, upto=1)


def _charms(fig: kit.Figure) -> None:
    skin = fig.chain_skin("pelvis", "charm")
    top, tip = np.array(CHARM), np.array(CHARM_TIP)
    for k in range(fig.pick(5, 3, 0)):
        p = top + (tip - top) * (0.12 + 0.2 * k)
        fig.box(p, (0.55, 0.35, 0.45), "bone", skin, upto=1)
        fig.box(p + (0, 0, -0.5), (0.2, 0.25, 0.3), "bone_dark", skin, upto=0)
    fig.gem(tip + (0.0, 0.2, 0.0), 0.5, "bone", skin, length=2.2, upto=1)
    # a glowing phial at the back of the left hip
    p = fig.torso_point(120, 36.6, 1.6)
    fig.sweep([p + (0, -1.6, 0), p, p + (0, 0.9, 0)], [(0.55, 0.55), (0.6, 0.6), (0.25, 0.25)], "glow", "pelvis",
              sides=6, upto=1)


def build(fig: kit.Figure) -> None:
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.hand(side, rect="hand")
    _boots(fig)
    _coat(fig)
    _sleeves(fig)
    _hood(fig)
    _skull_mask(fig)
    _hair(fig)
    _lantern(fig)
    _charms(fig)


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


def _paint_coat(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("torso")                      # bodice: team band down the front, the sigil on the back
    coat = P.mix(P.flat(u, COAT), COAT_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5))
    coat = P.mix(coat, VIOLET, P.band(np.abs(u - 0.5), 0.065, 0.08))
    sigil = _sigil(np.minimum(u, 1.0 - u), v, 0.0, 0.6, 0.1, canvas.aspect("torso"))
    coat = P.mix(coat, GLOW, sigil)
    canvas.put("torso", coat)
    canvas.set_glow("torso", sigil, 0.7)
    canvas.set_team("torso", P.band(np.abs(u - 0.5), 0.0, 0.065))
    u, v = canvas.uv("skirt")                      # skirt: folds, team band and hem, bone stitches
    skirt = P.mix(P.flat(u, COAT), COAT_DARK, P.folds(rng, u, v, 14, depth=0.8))
    skirt = P.mix(skirt, VIOLET, P.band(np.abs(u - 0.25), 0.04, 0.05) * P.band(v, 0.0, 0.84))
    skirt = P.mix(skirt, VIOLET_DARK, P.band(v, 0.8, 0.84))
    stitch = P.zigzag(u, v, 48, 0.74, 0.03) * P.band(v, 0.0, 0.775)
    skirt = P.mix(skirt, BONE_DARK, stitch)
    canvas.put("skirt", skirt)
    canvas.set_team("skirt", np.maximum(P.band(np.abs(u - 0.25), 0.0, 0.04), P.band(v, 0.84, 1.0)))
    u, v = canvas.uv("sleeve")                     # sleeves: a violet cuff band edged in bone
    sleeve = P.mix(P.flat(u, COAT), COAT_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5))
    sleeve = P.mix(sleeve, VIOLET, P.band(v, 0.84, 0.93))
    sleeve = P.mix(sleeve, BONE_DARK, P.band(v, 0.82, 0.84) + P.band(v, 0.93, 0.945))
    canvas.put("sleeve", sleeve)


def _paint_hood(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("headgear")
    hood = P.mix(P.flat(u, (210, 210, 210)), (150, 150, 150), P.folds(rng, u, v, 7, depth=0.7))
    canvas.put("headgear", hood)
    canvas.set_team("headgear", np.ones_like(u))
    u, v = canvas.uv("cloak")
    tail = P.mix(P.flat(u, (210, 210, 210)), (150, 150, 150), P.band(np.abs(u - 0.5), 0.3, 0.5))
    canvas.put("cloak", tail)
    canvas.set_team("cloak", np.ones_like(u))


def _paint_bones(canvas: P.Canvas) -> None:
    u, v = canvas.uv("extra_a")                    # the deer skull's face: u = 0.5 in front, v up to the nose
    skull = P.mix(P.flat(u, BONE), BONE_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5))
    skull = P.mix(skull, BONE_DARK, P.segment(u, v, (0.5, 0.05), (0.5, 0.75), 0.018))
    for cu in (0.43, 0.57):
        skull = P.mix(skull, (18, 14, 22), P.disc(u, v, cu, 0.9, 0.035, 0.07))
    canvas.put("extra_a", skull)
    u, v = canvas.uv("extra_c")                    # the lantern skull: its face at u = 0 / 1
    w = np.minimum(u, 1.0 - u)
    lantern = P.mix(P.flat(u, BONE), BONE_DARK, P.band(v, 0.72, 1.0))
    eyes = P.disc(w, v, 0.09, 0.52, 0.06, 0.09)
    lantern = P.mix(lantern, GLOW, eyes)
    lantern = P.mix(lantern, (30, 40, 30), P.disc(w, v, 0.0, 0.66, 0.025, 0.05))
    canvas.put("extra_c", lantern)
    canvas.set_glow("extra_c", eyes)


def _paint_face_extras(canvas: P.Canvas) -> None:
    """Dark circles under her eyes and a wider, flatter mouth than the kit's line."""
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    img = canvas.px("face")
    for sgn in (-1.0, 1.0):
        bag = (np.hypot((X - sgn * 2.25) / 1.0, (Y + 0.82) / 0.24) < 1.0) & (Y < -0.7)
        img[...] = P.mix(img, (220, 204, 226), bag)
        img[...] = P.mix(img, (170, 140, 182), np.abs(np.hypot((X - sgn * 2.3) / 0.8, (Y + 0.8) / 0.32) - 1.0) <
                         0.08 * (Y < -0.9))
    for sgn in (-1.0, 1.0):                         # lids half closed over the kit's sleepy eyes
        ex, ey = (X - sgn * 2.1) / 1.14 * sgn, Y / 1.02
        span = np.clip(1.0 - np.abs(ex) ** 2.4, 0.0, 1.0) ** (1.0 / 2.4)
        upper = np.minimum(0.95 * span, 0.42) - 0.06 * ex
        thick = 0.22 * (0.75 + 0.75 * ex ** 2 + 0.5 * np.clip(ex, 0.0, 1.0))
        lid = np.minimum(upper, 0.12 - 0.12 * ex)
        inside = np.abs(ex) < 1.0
        img[...] = P.mix(img, (214, 194, 222), inside & (ey > lid) & (ey < upper + thick + 0.03))
        img[...] = P.mix(img, (40, 30, 52), (np.abs(ex) < 1.04) & (ey > lid - 0.05) & (ey < lid + 0.14 + 0.1 *
                                                                                          np.clip(ex, 0.0, 1.0)))
        img[...] = P.mix(img, (170, 140, 186), inside & (np.abs(ey - (lid + 0.42)) < 0.035) & (np.abs(ex) < 0.75))
        img[...] = P.mix(img, (255, 255, 255), np.hypot((X - sgn * 2.1 + 0.32) / 0.17, (ey + 0.08) / 0.13) < 1.0)
    mouth = (np.abs(X + 0.05) < 0.5) & (np.abs(Y + 2.42 - 0.05 * np.abs(X)) < 0.055)
    img[...] = P.mix(img, (120, 80, 100), mouth)


def paint(canvas: P.Canvas, rng) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE, nails=VIOLET_DARK)
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR, iris=IRIS, eye_shape="sleepy",
                                pupil="round", lash=(40, 30, 52), lash_weight=1.1, eyeshadow=(120, 90, 140),
                                brow="flat", brow_colour=HAIR_DARK, mouth="line", lip=(150, 100, 120), blush=0.0,
                                hairline=3.0, marks=("mole_r",)))
    _paint_face_extras(canvas)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, ring=0.22, rng=rng)
    P.paint_bands(canvas, "foot", [(0.0, 1.0, SWATCHES["boot"]), (0.18, 0.26, VIOLET_DARK)])
    _paint_coat(canvas, rng)
    _paint_hood(canvas, rng)
    _paint_bones(canvas)
