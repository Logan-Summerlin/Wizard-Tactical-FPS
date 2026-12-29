"""Hunter's Longbow: an elven recurve grown rather than made. Its limbs are long leaves of green enamel with a rim of
antler, a stag's crown spreads from the riser, the string is a thread of light and the arrows wear scarlet feathers. It
is held upright in the right fist, the string in the fingers of the left hand.

A clip is a list of beats: a pose of the bow arm, a placement of the left hand and four switches carried as
pseudo-joints through the key blending (`_hold` string in the fingers, `_onbow` arrow on the rest, `_arrow` and `_sheaf`
shown); `_finish` turns them into joint motion."""

import math

import numpy as np

from .. import models as M, quat as Q
from . import kit as K, motion as V, paint as X

NAME = "v_hunters_longbow"
CAST_INTERVAL = 1.2         # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.4      # length the recharge clip is authored at
IDLE_SECONDS = 4.0
INSPECT_SECONDS = 4.2
LEFT_HAND = True
WORLD_SCALE = 1.0

NOCK_VIEW = np.array((-7.2, -4.6, 15.4))        # the nocking point at half-draw
AIM_POINT = np.array((-2.2, -6.2, 60.0))        # the arrow points here: under the crosshair
BOW_LEAN = Q.normalize((-0.50, 0.87, 0.0))      # bow axis at the handle: the top leans right
FOREARM_R = Q.normalize((0.10, 0.80, 0.59))     # bow forearm, elbow to wrist
ELBOW_L = np.array((-9.0, -17.0, 2.0))          # the string forearm points from here to the wrist
REST_S, REST_X = 2.5, 0.8                       # arrow rest: above the fist, beside the riser
DRAW_IDLE = 5.5                                 # half-draw: the nock this far behind the braced string
ARROW_LEN = 22.5
ROLL_L = -50.0                                  # the string hand rolled to show its fingers on the string
# The middle line of a braced limb: (distance along the bow from the handle, how far toward the target).
LIMB = ((3.0, 0.05), (5.0, 0.05), (8.0, -0.5), (11.5, -1.8), (15.0, -3.5), (18.5, -5.0), (21.5, -5.6), (24.0, -5.1),
        (26.0, -3.7), (26.9, -2.1))
WIDTHS = (0.40, 0.60, 0.98, 1.04, 0.80, 0.52, 0.36, 0.30, 0.22, 0.0)    # half widths there
TIP_S, TIP_BACK = 21.5, 5.6                     # where the string is tied, and how far behind the handle it runs


# Bow frame in view space at idle: up the handle, forward to the target, side = screen left.
_F = Q.normalize(AIM_POINT - NOCK_VIEW)
_U = Q.normalize(BOW_LEAN - _F * float(np.dot(BOW_LEAN, _F)))
_S = np.cross(_U, _F)
GRIP_VIEW = NOCK_VIEW - _U * REST_S + _F * (TIP_BACK + DRAW_IDLE)

# Bind skeleton (the shared rig and the left arm) and the grip frame of the bow hand.
_BASE = M.make_skeleton(list(M.VSTAFF_JOINTS) + list(K.LEFT_JOINTS))
_E0, _W0, _G0 = (_BASE.world[_BASE.index[n]] for n in ("arm_r", "hand_r", "staff"))
_EL0, _WL0, _AF_L, _NORMAL_L, _ACROSS_L = K.LEFT_HAND_FRAME
_D0 = M.STAFF_DIR
_PALM0 = M._perp_basis(_D0, _W0 - _G0)[0]       # shaft -> heel of the right hand

# The right fist: the handle along the bow axis, the heel of the hand toward the camera and right.
R_HAND = Q.turn(_D0, _PALM0, _U, -_F * 0.75 - _S * 0.65)
A_ARM = Q.between(Q.normalize(_W0 - _E0), FOREARM_R)
H_HAND = Q.mul(Q.conj(A_ARM), R_HAND)
WRIST_VIEW = GRIP_VIEW - Q.rotate(R_HAND, _G0 - _W0)
ARM_MOVE = WRIST_VIEW - Q.rotate(A_ARM, _W0 - _E0) - _E0

# Bow frame in bind space (the object is built here, skinned to `staff`); up the handle is the grip axis.
BU, BF, BS = (Q.rotate(Q.conj(R_HAND), v) for v in (_U, _F, _S))


def bowv(s: float, f: float = 0.0, x: float = 0.0) -> np.ndarray:
    """An offset in the bow's frame, in bind space: s up the handle, f toward the target, x to the arrow's side."""
    return BU * s + BF * f + BS * x


def bowp(s: float, f: float = 0.0, x: float = 0.0) -> np.ndarray:
    """A point of the bow in bind space, from the grip point."""
    return _G0 + bowv(s, f, x)


STRING0 = bowp(REST_S, -TIP_BACK)                   # the braced nocking point (joint `string`)
NOCK0 = bowp(REST_S, -TIP_BACK - DRAW_IDLE)         # the nock at half-draw (joint `arrow`)
REST0 = bowp(REST_S, 0.0, REST_X)
ARROW_DIR0 = Q.normalize(REST0 - NOCK0)
CHARM0 = bowp(3.3, -0.35, -0.75)                    # the feathers hang here, on the riser's far side

# The left hand: fingers along the arrow, thumb up the string, the string in the curl of the fingers.
HOOK_L0 = _WL0 + _AF_L * 5.45 + _ACROSS_L * 0.85 + _NORMAL_L * 1.25
_ARROW_VIEW = Q.rotate(R_HAND, ARROW_DIR0)
R_LEFT = Q.turn(_AF_L, _ACROSS_L, _ARROW_VIEW, Q.rotate(Q.axis_angle(_ARROW_VIEW, ROLL_L), _U))     # view, at idle
LEFT_REL = Q.mul(Q.conj(R_HAND), R_LEFT)            # left hand relative to the bow
ARROW_IN_HAND = Q.mul(Q.conj(R_LEFT), R_HAND)       # the arrow's turn in the fingers

JOINTS = [
    ("string", "staff", tuple(STRING0)),
    ("tip_u", "staff", tuple(bowp(TIP_S, -TIP_BACK))),
    ("tip_l", "staff", tuple(bowp(-TIP_S, -TIP_BACK))),
    ("arrow", "staff", tuple(NOCK0)),
    ("sheaf", "hand_l", tuple(HOOK_L0)),
    ("charm", "staff", tuple(CHARM0)),
]
HIDDEN_VIEW = np.array((0.0, -40.0, -60.0))         # where a part goes when it is not there


def _world_axes():
    """In the hand of a character a bow stands along Z and looks along -X (assets/foci.py)."""
    up, side = M._perp_basis(_D0, np.array([0.0, 1.0, 0.0]))
    a = math.atan2(float(BF @ side), float(BF @ up))
    return (0.0, 0.0, 1.0), (-math.cos(a), math.sin(a), 0.0)


WORLD_AXES = _world_axes()

RECTS = {
    "limb": (384, 64, 64, 384),         # the belly of a limb, riser at the top: enamel with gold veins, antler rim
    "antler": (448, 64, 64, 192),       # a tine, root at the top
    "leaf": (448, 256, 64, 128),        # a leaf, stalk at the top
    "vane": (0, 512, 64, 128),          # a scarlet feather of an arrow, the nock's end at the top
    "ash": (64, 512, 32, 128),          # an arrow's shaft from the nock
    "plume": (96, 512, 64, 128),        # a feather of the charm, quill at the top
}

LEAF = X.Tone((44, 132, 84), dark=(24, 86, 74), light=(126, 204, 108), pen=(10, 40, 42))
ANTLER = X.Tone((234, 218, 184), dark=(182, 146, 122), light=(255, 248, 226), pen=(74, 46, 40))
GOLD = X.Tone((226, 170, 66), dark=(160, 98, 44), light=(255, 232, 146), pen=(84, 42, 22))
SCARLET = X.Tone((222, 52, 44), dark=(156, 26, 52), light=(255, 128, 88), pen=(72, 10, 30))
CREAM = (255, 240, 214)
GLOW, HOT = (255, 214, 90), (255, 240, 158)

PALETTE = {
    "wood": X.Tone((104, 66, 44)), "wrap": X.Tone((94, 52, 40)), "metal": ANTLER, "trim": GOLD,
    "crystal": X.Gem((170, 84, 8), (244, 182, 48), HOT),
    "sleeve": X.Tone((56, 84, 62)), "glove": X.Tone((152, 102, 62)), "glove_trim": X.Tone((40, 112, 72)),
    "glove_metal": GOLD, "glove_gem": X.Gem((190, 110, 10), GLOW, HOT), "stitch": (244, 218, 160),
    "ink": (34, 22, 26), "ink_glow": (96, 120, 90),
}


# ---- the object ----

def _bend(tip: str):
    """Skin of a limb: the handle's joint at the riser, more and more its tip's joint outward."""
    def skin(p):
        along = abs(float((p - _G0) @ BU))
        return tip, "staff", max(0.0, (along - 4.0) / (TIP_S - 4.0)) ** 1.5
    return skin


def _limb_at(s: float) -> float:
    """How far toward the target the middle line of a limb lies at the distance s from the handle."""
    return float(np.interp(s, *zip(*LIMB)))


def _limb(s, sign: float, tip: str) -> None:
    """One limb (sign +1 upper, -1 lower): a long leaf that bends to the archer and curls away at its end, the horn that
    carries the string, small leaves on its edges."""
    skin, back = _bend(tip), -BF
    s.blade([bowp(sign * a, f) for a, f in LIMB], list(WIDTHS), 0.62, "limb", skin, face=back)
    for at, r in ((TIP_S - 0.5, 0.50), (18.2, 0.60)):
        s.lathe([(-0.30, r * 0.8), (-0.18, r), (0.18, r), (0.30, r * 0.8)], "trim", skin, sides=12,
                base=bowp(sign * at, _limb_at(at)), axis=bowv(sign * 0.9, _limb_at(at + 0.5) - _limb_at(at - 0.5)),
                squash=0.9, upto=1)
    for at, side, size in ((6.6, -1.0, 2.6), (9.6, 1.0, 2.7), (13.0, -1.0, 2.3), (15.8, 1.0, 1.9)):
        f = _limb_at(at)
        x = side * (0.75 if at < 14.0 else 0.5)
        leaf = [bowp(sign * at, f - 0.15, x * 0.7), bowp(sign * (at + 0.45 * size), f - 0.45, x + side * 0.42 * size),
                bowp(sign * (at + 1.05 * size), f - 0.30, x + side * 0.50 * size)]
        s.blade(leaf, [0.06, 0.24 * size, 0.0], 0.14, "leaf", skin, face=back - BS * side * 0.3, upto=1)


def _crown(s, sign: float) -> None:
    """The antlers that spread from the riser at the root of a limb: a beam and its tines on either side."""
    for side in (-1.0, 1.0):
        def path(*points):
            return [bowp(sign * a, f, side * x) for a, f, x in points]
        beam = path((3.2, 0.0, 0.25), (4.0, -0.1, 1.15), (5.4, -0.3, 2.15), (7.4, -0.8, 2.75), (9.6, -1.5, 2.75),
                    (11.4, -2.0, 2.25))
        s.sweep(beam, [(0.34, 0.36), (0.34, 0.33), (0.30, 0.29), (0.25, 0.24), (0.17, 0.17), 0.0], "antler", "staff",
                sides=8, up=-BF)
        s.sweep(path((5.1, -0.25, 1.95), (5.5, 0.0, 2.95), (6.5, 0.2, 3.85), (7.7, 0.2, 4.25)),
                [(0.25, 0.24), (0.22, 0.21), (0.15, 0.15), 0.0], "antler", "staff", sides=6, up=-BF)
        s.sweep(path((7.3, -0.8, 2.72), (8.3, -0.9, 3.45), (9.7, -1.1, 3.85)), [(0.22, 0.20), (0.16, 0.15), 0.0],
                "antler", "staff", sides=6, up=-BF, upto=1)
        s.sweep(path((3.8, -0.1, 0.9), (4.4, -0.7, 1.35), (5.3, -1.1, 1.30)), [(0.20, 0.20), (0.15, 0.15), 0.0],
                "antler", "staff", sides=6, up=-BF, upto=0)
        s.torus(bowp(sign * 4.0, -0.1, side * 1.15), bowv(sign * 0.75, 0.0, side * 0.75), 0.36, (0.09, 0.15), "trim",
                steps=16, upto=1)


def _riser(s) -> None:
    """The grip, its gold collars, a stone in a setting on each, and the shelf the arrow lies on."""
    s.wrap(-2.6, 2.3, 0.62)
    collar = ((2.15, 0.60), (2.25, 0.80), (2.45, 0.82), (2.6, 0.66), (3.0, 0.62), (3.4, 0.74), (3.7, 0.84),
              (3.95, 0.80), (4.3, 0.50))
    s.lathe(list(collar), "trim", sides=18)
    s.lathe([(-a, r) for a, r in reversed(collar)], "trim", sides=18)
    for sign in (1.0, -1.0):
        seat = bowp(sign * 3.35, -0.50)
        s.lathe([(0.0, 0.46), (0.22, 0.50), (0.32, 0.40)], "trim", sides=14, base=seat, axis=-BF, upto=1)
        s.lathe([(0.20, 0.38), (0.42, 0.30), (0.52, 0.0)], "crystal", sides=8, base=seat, axis=-BF, smooth=20.0, upto=1)
        for x, high in ((-0.42, 5.6), (0.42, 5.6), (0.0, 6.6)):
            sepal = [bowp(sign * 3.7, -0.62, x * 0.8), bowp(sign * 4.6, -0.52, x * 1.5),
                     bowp(sign * high, -0.42 - 0.02 * high, x * 1.9)]
            s.blade(sepal, [0.24, 0.36, 0.0], 0.22, "trim", face=-BF + BS * x * 0.6, upto=1)
        _crown(s, sign)
    s.blade([bowp(2.10, 0.15, 0.35), bowp(1.98, 0.20, 1.05), bowp(2.25, 0.35, 1.75)], [0.50, 0.42, 0.0], 0.22, "leaf",
            face=BU, upto=1)


def _string(s) -> None:
    """Two straight runs of light from the tips of the limbs to the nocking point (joint `string`)."""
    with s.no_outline():
        for sign, tip in ((1.0, "tip_u"), (-1.0, "tip_l")):
            end = bowp(sign * TIP_S, -TIP_BACK)
            s.sweep([end, STRING0], 0.07, "glow", lambda p, t=tip: "string" if np.allclose(p, STRING0) else t, sides=4,
                    up=BS, smooth_angle=40.0)
    s.sweep([STRING0 - BU * 0.7, STRING0 + BU * 0.7], 0.10, "trim", "string", sides=6, up=BS, smooth_angle=40.0, upto=0)


def _arrow(s, nock, direction, roll, joint: str) -> None:
    """An arrow from its nock along `direction`: a gold nock, a banded shaft, three scarlet feathers, a leaf-shaped head
    of light."""
    a = Q.normalize(direction)
    roll = Q.normalize(roll - a * float(np.dot(roll, a)))
    flat = np.cross(a, roll)
    s.lathe([(-0.15, 0.13), (0.0, 0.20), (0.5, 0.20), (0.7, 0.14)], "trim", joint, sides=8, base=nock, axis=a, upto=0)
    s.sweep([nock + a * 0.6, nock + a * (ARROW_LEN - 2.9)], 0.14, "ash", joint, sides=8, up=roll, smooth_angle=40.0,
            upto=0)
    for k in range(3):
        ang = 2.0 * math.pi * k / 3.0
        out = roll * math.cos(ang) + flat * math.sin(ang)
        spine = [nock + a * d + out * h for d, h in ((0.9, 0.30), (2.4, 0.46), (4.2, 0.36), (5.6, 0.12))]
        s.blade(spine, [0.28, 0.40, 0.27, 0.0], 0.05, "vane", joint, face=np.cross(out, a), upto=0)
    s.lathe([(-3.4, 0.15), (-3.1, 0.26), (-2.8, 0.24), (-2.4, 0.34), (-2.2, 0.20)], "trim", joint, sides=8,
            base=nock + a * ARROW_LEN, axis=a, upto=0)
    s.cut(nock + a * (ARROW_LEN - 1.15), a, 0.92, 2.7, "crystal", joint, sides=4, waist=0.24, crown=0.32, squash=0.42,
          upto=0)


def _sheaf(s) -> None:
    """Four arrows held through the left fist, heads toward the thumb, fanned a little."""
    for k, (da, dn) in enumerate(((0.0, 0.0), (0.42, 0.12), (-0.40, 0.18), (0.05, -0.40))):
        direction = _ACROSS_L + _AF_L * (0.16 * da) + _NORMAL_L * (0.16 * dn)
        _arrow(s, HOOK_L0 + _AF_L * da + _NORMAL_L * dn - direction * (3.0 + 0.6 * k), direction, _NORMAL_L, "sheaf")


def _charm(s) -> None:
    """Two feathers and a bead that hang from the riser (straight down in the bind pose: motion.swinging)."""
    s.torus(CHARM0, BU, 0.15, 0.05, "trim", "charm", sides=4, steps=12, upto=0)
    s.sweep([CHARM0 + V.DOWN * 0.1, CHARM0 + V.DOWN * 0.9], 0.04, "ash", "charm", sides=4, up=BU, upto=0)
    s.ball(CHARM0 + V.DOWN * 0.95, 0.18, "crystal", "charm", sides=6, upto=0)
    across, face = np.array([-1.0, 0.0, 0.0]), np.array([0.25, 0.1, -1.0])
    for side, length in ((-1.0, 2.5), (1.0, 1.9)):
        root = CHARM0 + V.DOWN * 1.05 + across * 0.08 * side
        s.blade([root, root + V.DOWN * length * 0.45 + across * 0.32 * side,
                 root + V.DOWN * length + across * 0.42 * side],
                [0.10, 0.34, 0.0], 0.07, "plume", "charm", face=face + across * 0.3 * side, upto=0)


def build(s):
    """The bow, its string, the nocked arrow and the sheaf; returns the focus tip's offset from the grip."""
    _riser(s)
    for sign, tip in ((1.0, "tip_u"), (-1.0, "tip_l")):
        _limb(s, sign, tip)
    _string(s)
    _charm(s)
    _arrow(s, NOCK0, ARROW_DIR0, BS, "arrow")
    _sheaf(s)
    return NOCK0 + ARROW_DIR0 * ARROW_LEN - _G0


# ---- the atlas ----

def paint(atlas, rng) -> None:
    """Enamel leaves with gold veins, antler, scarlet feathers, ash with bright bands."""
    del rng
    _paint_limb(atlas)
    _paint_feathers(atlas)
    u, v = K.uv(atlas, "antler")
    img = X.mix(X.flat(u, ANTLER.base), ANTLER.dark, X.edge(u + 0.02 * np.sin(v * 25.0), 0.60, 0.01))
    img = X.mix(img, ANTLER.dark, X.edge(0.22 + 0.08 * np.cos(u * 6.0 * math.pi) - v, 0.0, 0.01))
    img = X.mix(img, ANTLER.light, X.edge(u, 0.16, 0.01) * X.edge(-u, -0.30, 0.01) * (v > 0.12))
    for cu, start, end in ((0.10, 0.16, 0.55), (0.40, 0.08, 0.42), (0.50, 0.40, 0.85), (0.74, 0.12, 0.66),
                           (0.90, 0.30, 0.74)):
        t = np.clip((v - start) / (end - start), 0.0, 1.0)
        line = 0.022 * np.sin(math.pi * t) - np.abs(u - cu - 0.02 * np.sin(v * 18.0))
        img = X.mix(img, ANTLER.pen, 0.85 * X.edge(line, 0.0, 0.006))
    atlas.put("antler", img, spec=0.15, detail=0.5)
    u, v = K.uv(atlas, "leaf")
    x = np.abs(u - 0.5) * 2.0
    img = X.mix(X.flat(u, LEAF.base), LEAF.dark, X.edge(u, 0.5, 0.006))
    vein = np.abs(((v * 5.0 - 1.1 * x) % 1.0) - 0.5)
    img = X.mix(img, LEAF.light, X.edge(0.07 - vein, 0.0, 0.02) * (v > 0.12) * (u < 0.5))
    img = X.mix(img, LEAF.pen, X.edge(0.05 - vein, 0.0, 0.02) * (v > 0.12) * (u >= 0.5))
    atlas.put("leaf", X.mix(img, GOLD.light, X.edge(0.10 * (1.0 - 0.7 * v) - x, 0.0, 0.02)), spec=0.2, detail=0.5)
    u, v = K.uv(atlas, "ash")
    ash = X.mix(X.flat(u, (238, 214, 168)), (186, 140, 104), X.edge(np.abs(u - 0.5), 0.28, 0.01))
    for at, half, colour in ((0.30, 0.03, SCARLET.base), (0.355, 0.010, GOLD.base), (0.40, 0.012, LEAF.dark),
                             (0.85, 0.012, GOLD.base)):
        ash = X.mix(ash, colour, X.edge(half - np.abs(v - at), 0.0, 0.004))
    atlas.put("ash", ash, detail=0.5)


def _paint_limb(atlas) -> None:
    """The belly of a limb: green enamel cut by gold veins that sweep toward the tip, between two rims of antler."""
    u, v = K.uv(atlas, "limb")
    x = np.abs(u - 0.5) * 2.0
    img = X.mix(X.flat(u, LEAF.base), LEAF.dark, X.edge(u, 0.5, 0.006))
    vein = (v * 13.0 - 0.9 * x) % 1.0
    lit = X.edge(vein, 0.12, 0.02) * X.edge(-vein, -0.42, 0.02) * (u < 0.5) * X.edge(x, 0.30, 0.02)
    img = X.mix(img, LEAF.light, lit)
    img = X.mix(img, LEAF.pen, X.edge(0.10 - np.abs(vein - 0.02), 0.0, 0.02))
    img = X.mix(img, GOLD.base, X.edge(0.055 - np.abs(vein - 0.02), 0.0, 0.02))
    img = X.mix(img, GOLD.light, X.edge(0.09 - x, 0.0, 0.01))
    rim = X.mix(X.flat(u, ANTLER.base), ANTLER.dark, X.edge(u, 0.5, 0.006))
    img = X.mix(X.mix(img, LEAF.pen, X.edge(x, 0.66, 0.02)), rim, X.edge(x, 0.71, 0.02))
    img = X.mix(X.mix(img, rim, X.edge(v, 0.80, 0.003)), GOLD.base, X.edge(0.008 - np.abs(v - 0.80), 0.0, 0.002))
    atlas.put("limb", img, spec=0.2, detail=0.5)


def _paint_feathers(atlas) -> None:
    """The vanes of the arrows, cream at the nock, and the plumes of the charm, cream at the tip."""
    for name, pale in (("vane", lambda v, x: 0.26 - v - 0.10 * x), ("plume", lambda v, x: v - 0.12 * x - 0.66)):
        u, v = K.uv(atlas, name)
        x = np.abs(u - 0.5) * 2.0
        img = X.mix(X.flat(u, SCARLET.base), SCARLET.dark, X.edge(u, 0.5, 0.01))
        barb = X.edge(0.07 - np.abs(((v * 7.0 - 0.8 * x) % 1.0) - 0.5), 0.0, 0.03) * X.edge(x, 0.25, 0.02)
        img = X.mix(X.mix(img, SCARLET.pen, barb), CREAM, X.edge(pale(v, x), 0.0, 0.01))
        img = X.mix(img, SCARLET.pen, X.edge(0.02 - np.abs(pale(v, x)), 0.0, 0.006))
        atlas.put(name, X.mix(img, (255, 214, 150), X.edge(0.09 - x, 0.0, 0.02)), detail=0.5)


# ---- poses ----

_GRIP_ARM = GRIP_VIEW - WRIST_VIEW


def _bow(turn=Q.IDENTITY, shift=(0.0, 0.0, 0.0), root=None, root_move=(0.0, 0.0, 0.0), spin: float = 0.0) -> K.Pose:
    """The bow arm: the bow turned by `turn` (view axes) about the grip and moved by `shift`; spin turns it in the
    fist (degrees about the handle, + swings the string toward the forearm)."""
    hand = Q.chain(Q.conj(A_ARM), turn, A_ARM, H_HAND)
    move = ARM_MOVE + _GRIP_ARM - Q.rotate(turn, _GRIP_ARM) + np.asarray(shift, np.float64)
    rot = {"arm_r": A_ARM, "hand_r": hand, "staff": Q.axis_angle(_D0, spin)}
    if root is not None:
        rot["root"] = root
    return K.pose(rot, {"arm_r": move, "root": np.asarray(root_move, np.float64)})


def _shown(rig, at, up, forward) -> K.Pose:
    """The bow arm with the grip at the view-space point `at`, the bow's top toward `up`, its back toward `forward`."""
    turned = Q.turn(BU, BF, up, forward)
    return K.held(rig, at, up, Q.rotate(turned, rig.side))


def _staff_frame(rig, bow_pose):
    """Rotation and position of `staff` in the root's frame."""
    rot, move = bow_pose
    return rig.frame(({k: q for k, q in rot.items() if k != "root"}, {k: v for k, v in move.items() if k != "root"}))


def _left(hook, hand_rot) -> K.Pose:
    """The string hand with its finger curl at `hook` and turned `hand_rot` (both in the root's frame)."""
    wrist = hook - Q.rotate(hand_rot, HOOK_L0 - _WL0)
    arm = Q.mul(Q.between(Q.rotate(hand_rot, _AF_L), Q.normalize(wrist - ELBOW_L)), hand_rot)
    return K.pose({"arm_l": arm, "hand_l": Q.mul(Q.conj(arm), hand_rot)},
                  {"arm_l": wrist - Q.rotate(arm, _WL0 - _EL0) - _EL0})


def _left_on(rig, bow_pose, s: float, f: float, x: float = 0.0, turn=None) -> K.Pose:
    """The string hand placed on the bow: its curl at bow point (s, f, x), turned by `turn`."""
    rs, ps = _staff_frame(rig, bow_pose)
    hand = Q.mul(rs, LEFT_REL)
    if turn is not None:
        hand = Q.mul(turn, hand)
    return _left(ps + Q.rotate(rs, bowp(s, f, x) - _G0), hand)


def _left_view(hook, turn) -> K.Pose:
    """The string hand in view space, turned by `turn` from its idle hold."""
    return _left(np.asarray(hook, np.float64), Q.mul(turn, R_LEFT))


def _beat(bow_pose, left_pose, hold=0.0, onbow=1.0, arrow=1.0, sheaf=0.0) -> K.Pose:
    """One key of a clip: the two arms and the switches `_finish` reads."""
    rot = {**bow_pose[0], **left_pose[0]}
    move = {**bow_pose[1], **left_pose[1]}
    for name, value in (("_hold", hold), ("_onbow", onbow), ("_arrow", arrow), ("_sheaf", sheaf)):
        move[name] = (value, 0.0, 0.0)
    return rot, move


def _drawn(rig, bow_pose, extra: float = 0.0) -> K.Pose:
    """The string held at half-draw (plus `extra` inches)."""
    return _beat(bow_pose, _left_on(rig, bow_pose, REST_S, -TIP_BACK - DRAW_IDLE - extra), hold=1.0)


def _finish(rig, raw: K.Pose, quiver: float = 0.0) -> K.Pose:
    """Turns a blended beat into joint motion: the string follows the fingers."""
    rot, move = dict(raw[0]), dict(raw[1])
    hold, onbow, arrow, sheaf = (float(move.pop(n)[0]) for n in ("_hold", "_onbow", "_arrow", "_sheaf"))
    rs, ps = rig.frame((rot, move))
    rh, ph = rig.frame((rot, move), "hand_l")
    to_staff = Q.conj(rs)
    hooked = Q.rotate(to_staff, ph + Q.rotate(rh, HOOK_L0 - _WL0) - ps)
    rest = STRING0 - _G0
    loose = rest + bowv(0.0, quiver, 0.6 * quiver)
    string = loose + (hooked - loose) * hold
    move["string"] = string - rest
    pull = -float(np.dot(string - rest, BF))
    bend = -0.12 * pull if pull > 0.0 else -0.35 * pull
    move["tip_u"] = bowv(-0.05 * max(pull, 0.0), bend)
    move["tip_l"] = bowv(0.05 * max(pull, 0.0), bend)
    nock_bind = NOCK0 - _G0
    on_rot = Q.between(ARROW_DIR0, (REST0 - _G0) - string)
    in_rot = Q.chain(to_staff, rh, ARROW_IN_HAND)
    rot["arrow"] = Q.slerp(in_rot, on_rot, onbow)
    move["arrow"] = hooked + (string - hooked) * onbow - nock_bind
    if arrow < 0.5:
        move["arrow"] = Q.rotate(to_staff, HIDDEN_VIEW - ps) - nock_bind
    if sheaf < 0.5:
        move["sheaf"] = Q.rotate(Q.conj(rh), HIDDEN_VIEW - ph) - (HOOK_L0 - _WL0)
    return rot, move


def _quiver(t: float, t0: float, amp: float) -> float:
    """The string's buzz after a release at t0: a swing every frame, dying in a quarter second."""
    if t < t0:
        return 0.0
    n = (t - t0) * K.FPS
    return amp * math.cos(math.pi * n) * math.exp(-n / 3.5)


def _play(rig, keys, t: float, quiver=None) -> K.Pose:
    """A clip from its beats; quiver = (release time, amplitude) adds the string's buzz."""
    q = _quiver(t, *quiver) if quiver else 0.0
    return _finish(rig, K.keyframed(keys, t), q)


def _idle_raw(rig, t: float) -> K.Pose:
    """Half-draw with a slow breath; the string hand creeps a quarter inch and back."""
    creep = 0.25 * K.wave(t, IDLE_SECONDS)
    base = _drawn(rig, _bow(), creep)
    p = 2.0 * math.pi * t / IDLE_SECONDS
    sway = K.pose({"root": Q.chain(Q.rx(0.5 * math.sin(p)), Q.ry(0.35 * math.sin(p + 1.1))),
                   "arm_r": Q.rz(0.3 * math.sin(p + 0.5))}, {"root": (0.0, 0.07 * math.sin(p), 0.0)})
    return K.add(base, sway)


def idle(rig, t, dur):
    del dur
    return _finish(rig, _idle_raw(rig, t))


def _home(rig) -> K.Pose:
    return _idle_raw(rig, 0.0)


def _cant(deg: float):
    """Roll of the bow about the arrow line (+: the top leans further right)."""
    return Q.axis_angle(_F, deg)


def _rock(deg: float):
    """Pitch of the bow about its side axis (+: the top tips toward the target)."""
    return Q.axis_angle(_S, deg)


def _left_abs(hook, across, fingers) -> K.Pose:
    """The string hand at `hook` with its thumb side along `across` and its fingers along `fingers`."""
    return _left(np.asarray(hook, np.float64), Q.turn(_ACROSS_L, _AF_L, Q.normalize(across), Q.normalize(fingers)))


def draw(rig, t, dur):
    """The bow swings up from below while the string hand lays the arrow on, nocks and draws."""
    low = _bow(_cant(18.0), root=Q.chain(Q.rx(26.0), Q.rz(-8.0)), root_move=(-1.5, -9.0, -3.0))
    rising = _bow(_cant(6.0), root=Q.rx(8.0), root_move=(-0.4, -2.6, -0.8))
    nocking = _bow(_cant(1.5), root=Q.rx(2.0), root_move=(0.0, -0.6, 0.0))
    over = _bow(root=Q.rx(-1.0), root_move=(0.0, 0.25, 0.1))
    keys = [
        (0.0, _beat(low, _left_on(rig, low, REST_S - 2.5, -TIP_BACK - 4.0, -1.5), onbow=0.0)),
        (0.2, _beat(rising, _left_on(rig, rising, REST_S + 0.6, -TIP_BACK - 1.6, 0.4), onbow=0.0), K.ease_out),
        (0.29, _beat(nocking, _left_on(rig, nocking, REST_S, -TIP_BACK), hold=1.0)),
        (0.42, _drawn(rig, over, 0.5), K.ease_out),
        (dur, _home(rig)),
    ]
    return _play(rig, keys, t)


def _reload(rig, t0: float, lay, scale: float = 1.0):
    """Beats of the string hand coming back from the hip quiver with an arrow (from t0, the hand off screen)."""
    up = Q.axis_angle(_S, -14.0)
    return [
        (t0, _beat(lay, _left_view((-8.0, -19.0, 1.0), Q.axis_angle(_S, -50.0)), onbow=0.0)),
        (t0 + 0.2 * scale, _beat(lay, _left_on(rig, lay, REST_S - 2.2, -TIP_BACK - 4.5, -1.2, up), onbow=0.0),
         K.ease_out),
        (t0 + 0.32 * scale, _beat(lay, _left_on(rig, lay, REST_S + 0.6, -TIP_BACK - 1.4, 0.3), onbow=0.0)),
        (t0 + 0.4 * scale, _beat(_bow(), _left_on(rig, _bow(), REST_S, -TIP_BACK), hold=1.0)),
        (t0 + 0.58 * scale, _drawn(rig, _bow(), 0.45), K.ease_out),
    ]


def cast(rig, t, dur):
    """Frame 0 the fingers tighten; frame 1 the loose. The bow leaps forward and turns over in the open fist, as an
    archer lets it, while the string hand flies back and on down to the quiver; then the next arrow."""
    f1 = 1.0 / K.FPS
    leap = _bow(Q.mul(_rock(8.0), _cant(-3.0)), shift=_F * 1.4 + _U * 0.3, root=Q.rx(-0.8))
    over = _bow(Q.mul(_rock(17.0), _cant(-9.0)), shift=_F * 1.9 - _U * 0.2, root=Q.rx(-0.4), spin=-38.0)
    turned = _bow(Q.mul(_rock(9.0), _cant(-2.0)), shift=_F * 0.8 - _U * 0.7, root=Q.rx(0.4), spin=-62.0)
    relax = _bow(_cant(7.0), shift=-_U * 0.9, spin=-48.0)
    lay = _bow(_cant(4.0), shift=-_U * 0.4, spin=-6.0)
    flick, down = Q.axis_angle(_U, 16.0), Q.axis_angle(_S, -50.0)
    keys = [
        (0.0, _drawn(rig, _bow(), 0.35)),
        (f1, _beat(leap, _left_on(rig, leap, REST_S - 0.2, -TIP_BACK - DRAW_IDLE - 1.6, -0.6, flick), arrow=0.0),
         K.linear),
        (0.09, _beat(over, _left_view((-10.0, -5.0, 11.0), flick), arrow=0.0), K.ease_out),
        (0.20, _beat(turned, _left_view((-11.5, -8.0, 7.5), Q.axis_angle(_S, -20.0)), arrow=0.0), K.ease_out),
        (0.34, _beat(relax, _left_view((-9.5, -15.0, 4.0), down), arrow=0.0)),
        (0.46, _beat(_bow(_cant(6.0), shift=-_U * 0.8, spin=-26.0), _left_view((-8.0, -19.0, 1.0), down), arrow=0.0)),
        *_reload(rig, 0.5, lay),
        (dur, _home(rig)),
    ]
    return _play(rig, keys, t, (f1, 1.7))


def recharge(rig, t, dur):
    """Quiver empty: let down, lower and cant the bow, bring up a sheaf of arrows from below and show it, jog it
    square, stow it in the hip quiver, then take the string again and draw as the bow rises."""
    low = _bow(_cant(24.0), shift=(-1.0, -2.2, -0.5), root=Q.rx(2.5))
    low2 = _bow(_cant(26.0), shift=(-1.1, -2.4, -0.5), root=Q.rx(3.0))
    rise = _bow(_cant(8.0), shift=(-0.3, -0.8, 0.0))
    down = Q.axis_angle(_S, -50.0)
    across, fingers = (0.3, 0.55, 0.75), (-0.6, 0.45, -0.1)

    def show(dy, dz=0.0):
        return _left_abs((-8.2, -2.8 + dy, 16.0 + dz), across, fingers)
    keys = [
        (0.0, _home(rig)),
        (0.3, _beat(low, _left_on(rig, low, REST_S, -TIP_BACK - 0.3), hold=1.0)),
        (0.42, _beat(low, _left_on(rig, low, REST_S - 1.5, -TIP_BACK - 3.0, -1.5))),
        (0.6, _beat(low, _left_view((-8.0, -18.0, 2.0), down)), K.ease_in),
        (0.72, _beat(low, _left_abs((-8.5, -15.0, 13.0), across, fingers), sheaf=1.0)),
        (0.98, _beat(low2, show(0.0), sheaf=1.0), K.ease_out),
        (1.1, _beat(low2, show(-0.9, -0.4), sheaf=1.0), K.ease_in),
        (1.2, _beat(low2, show(0.15), sheaf=1.0), K.back_out),
        (1.38, _beat(low, show(-0.2, 0.3), sheaf=1.0)),
        (1.56, _beat(low, _left_abs((-10.5, -17.0, 10.0), across, fingers), sheaf=1.0), K.ease_in),
        (1.62, _beat(low, _left_abs((-10.5, -19.0, 8.0), across, fingers))),
        (1.86, _beat(rise, _left_on(rig, rise, REST_S - 0.4, -TIP_BACK - 1.0, -0.3)), K.ease_out),
        (1.96, _beat(rise, _left_on(rig, rise, REST_S, -TIP_BACK), hold=1.0)),
        (2.24, _drawn(rig, _bow(root=Q.rx(-0.8)), 0.45), K.ease_out),
        (dur, _home(rig)),
    ]
    return _play(rig, keys, t)


PLUCKED = 1.86                                      # inspect: the string is let go


def inspect(rig, t, dur):
    """Let down and swung round before the face, so that the crown, the leaves and the curve of the limbs show; the
    string is plucked; then the arrow is held up and twirled, and drawn again."""
    side = _shown(rig, (-3.4, -5.0, 19.5), Q.normalize((-0.34, 0.92, 0.20)), (0.76, 0.30, 0.56))
    far = _shown(rig, (-3.0, -4.6, 18.6), Q.normalize((-0.26, 0.95, 0.10)), (0.56, 0.16, 0.81))
    down, low = _bow(_cant(4.0), shift=-_U * 0.5), _bow(_cant(9.0), shift=(-0.5, -1.0, 0.0))
    away = _left_view((-9.0, -17.0, 4.0), Q.axis_angle(_S, -50.0))

    def held(at, direction, roll=0.0):
        aim = Q.between(_ARROW_VIEW, Q.normalize(direction))
        return _beat(low, _left_view(at, Q.mul(Q.axis_angle(direction, roll), aim)), onbow=0.0)

    def on_string(bow, f=0.0, x=0.0, **switches):
        return _beat(bow, _left_on(rig, bow, REST_S - 0.9, -TIP_BACK + f, x), **switches)

    keys = [
        (0.0, _home(rig)),
        (0.24, _beat(down, _left_on(rig, down, REST_S, -TIP_BACK), hold=1.0)),
        (0.29, _beat(down, _left_on(rig, down, REST_S, -TIP_BACK - 0.2, -0.2))),
        (0.46, _beat(K.blend(_bow(), side, 0.35), away), K.ease_in),
        (0.86, _beat(side, away), K.back_out),
        (1.34, _beat(far, away)),
        (1.62, on_string(far, -0.1)),
        (1.68, on_string(far, -0.1, hold=1.0)),
        (PLUCKED - 0.03, on_string(far, -1.5, -0.6, hold=1.0), K.ease_out),
        (PLUCKED, on_string(far, -2.6, -1.6), K.linear),
        (2.14, on_string(far, -3.4, -2.6), K.ease_out),
        (2.42, _beat(low, _left_on(rig, low, REST_S, -TIP_BACK - 0.1))),
        (2.48, _beat(low, _left_on(rig, low, REST_S, -TIP_BACK - 0.8), onbow=0.0)),
        (2.82, held((-4.4, -4.6, 14.6), (0.75, 0.34, 0.56)), K.ease_out),
        (3.0, held((-4.2, -4.4, 14.4), (0.72, 0.42, 0.56), 42.0)),
        (3.2, held((-4.2, -4.3, 14.4), (0.72, 0.46, 0.54), 80.0), K.ease_out),
        (3.46, held((-5.4, -5.6, 13.4), (0.30, 0.20, 0.93), 10.0)),
        *_reload(rig, 3.42, _bow(), 0.8)[2:],
        (dur, _home(rig)),
    ]
    return _play(rig, keys, t, (PLUCKED, 1.3))


def _hung(clip):
    """A clip with the charm swinging after the bow."""
    return V.swinging(clip, "charm", length=2.4)


ANIMS = K.clips(idle=(IDLE_SECONDS, _hung(idle)), draw=_hung(draw), cast=(CAST_INTERVAL, _hung(cast)),
                recharge=(RECHARGE_SECONDS, _hung(recharge)), inspect=(INSPECT_SECONDS, _hung(inspect)))
EVENTS = [("cast", 1, "cast_release")]
