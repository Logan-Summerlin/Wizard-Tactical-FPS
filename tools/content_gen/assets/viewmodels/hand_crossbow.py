"""Hand Crossbow, the silent weapon: a pistol crossbow in the shape of a night owl. Its limbs are spread wings of
forged feathers, its lock is the owl's head, which looks back at the archer, and its bolt has a head of cut light. The
owl sleeps while the string is down: its eyes open when a bolt lies in the groove."""

import math

import numpy as np

from .. import models as M, quat as Q
from ..mesh import spline
from . import kit as K, paint as X

NAME = "v_hand_crossbow"
CAST_INTERVAL = 1.6         # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 1.6      # length the recharge clip is authored at
LEFT_HAND = True
IDLE_SECONDS = 4.0
CAST_SECONDS = 1.6          # the shot, then empty until the recharge starts (one interval after the shot)
INSPECT_SECONDS = 4.0
WORLD_AXES = K.WAND_AXES
WORLD_SCALE = 1.25

_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)
_D = M.STAFF_DIR
_UP_D, _SIDE_D = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))   # _SIDE_D: toward the screen's right
_YAW = Q.axis_angle(_UP_D, -6.0)                                # the bow looks a little to the right of the grip axis
FWD = Q.rotate(_YAW, _D * math.cos(math.radians(8.0)) - _UP_D * math.sin(math.radians(8.0)))    # toward the target
SIDE = Q.rotate(_YAW, _SIDE_D)
UP = np.cross(SIDE, FWD)                                        # the tiller's top
TILLER = _G + _D * 1.9 + _UP_D * 2.55                           # the tiller's axis above the front of the fist


def _at(f: float, u: float = 0.0, s: float = 0.0) -> np.ndarray:
    """A point f along the tiller, u above its axis, s to its right."""
    return TILLER + FWD * f + UP * u + SIDE * s


NUT_F, REST_F, PROD_F = 0.6, 5.7, 7.0   # the string drawn (on the nut), let down, and the prod
BOLT_U, BOLT_LEN = 0.72, 9.8
LIMB_REST = 18.0                        # degrees the wings swing forward when the string is let down
PIVOT = _at(PROD_F, 0.42)               # string and limb joints: the prod's centre
BOLT_PIVOT = _at(PROD_F - 0.4, 0.25)    # bolt joints: inside the yoke
NOCK = _at(NUT_F, BOLT_U)               # the string's centre, drawn
BOLT_GRIP = _at(NUT_F + 3.4, BOLT_U)    # where the left hand pinches the bolt
DRAW = PROD_F - NUT_F                   # the nock's distance from the prod, drawn

# The leading edge of the right wing, a bow's limb: (to the side, along the tiller, above its axis, across, thick).
LIMB = np.array([(0.30, 0.00, 0.25, 0.34, 0.30), (1.05, 0.42, 0.46, 0.36, 0.30), (1.95, 0.52, 0.80, 0.33, 0.29),
                 (2.75, 0.16, 0.98, 0.25, 0.24), (3.40, -0.48, 0.92, 0.17, 0.18), (3.74, -0.98, 0.82, 0.10, 0.11)])
STRING_TIP = (3.62, -0.80, 0.86)
WRIST = (2.0, PROD_F + 0.5, 0.8)        # where the primaries turn: to the side, along the tiller, above its axis

# The owl's head: its centre, the way it looks (at the archer) and the frame of its face.
HEAD = _at(-0.95, 0.16)
HEAD_SIZE = 0.86
LOOK = Q.normalize(-FWD * 0.90 + UP * 0.40 - SIDE * 0.16)
FACE_X = Q.normalize(SIDE - LOOK * float(SIDE @ LOOK))
FACE_Y = np.cross(LOOK, FACE_X)
EYE = (0.43, 0.10)                      # an eye's place on the face
EYE_R = 0.33 * HEAD_SIZE
CHARM = _at(0.1, -0.35, -0.62)          # the ring under the lock plate that the feather charm hangs from


def _face(x: float, y: float, out: float = 0.0) -> np.ndarray:
    """A point of the owl's face: x to the right, y up, `out` toward the archer from the face's plane (before its
    size)."""
    return HEAD + (LOOK * (0.62 + out) + FACE_X * x + FACE_Y * y) * HEAD_SIZE


JOINTS = [(n, "staff", tuple(PIVOT)) for n in ("string_a", "string_b", "limb_l", "limb_r")]
JOINTS += [(f"wing_{n}", f"limb_{n}", tuple(PIVOT)) for n in "lr"]
JOINTS += [(n, "staff", tuple(BOLT_PIVOT)) for n in ("bolt_a", "bolt_b")]
JOINTS += [("lids", "staff", tuple(_face(0.0, EYE[1]))), ("charm", "staff", tuple(CHARM))]

RECTS = {
    "feather": (384, 64, 64, 256),      # a flight feather, root at the top: barred, a pale shaft
    "covert": (448, 64, 64, 128),       # a small feather of the shoulder
    "skull": (256, 512, 128, 64),        # the small feathers of the head, crown at u = 0.5
    "lock": (0, 512, 256, 64),          # the lock plate: gold vines on blue steel, the front end at the right
    "face": (0, 576, 128, 128),         # the owl's face
    "eye": (128, 576, 64, 64),          # an eye from its rim (v = 1) to its middle (v = 0)
    "string": (192, 576, 32, 32), "ash": (224, 576, 32, 64),    # the bow string, the bolt's shaft
    "vane": (192, 608, 32, 32),         # a vane of the bolt: a leaf of light
}

NIGHT = X.Tone((66, 74, 128), dark=(42, 44, 86), light=(140, 156, 214), pen=(18, 16, 40))
GOLD = X.Tone((222, 170, 82), dark=(156, 98, 54), light=(255, 230, 158), pen=(78, 40, 26))
CREAM = X.Tone((236, 224, 204), dark=(178, 158, 166), light=(255, 250, 236), pen=(70, 50, 72))
GLOW, HOT = (246, 200, 34), (255, 250, 180)

PALETTE = {
    "wood": X.Tone((92, 52, 48), dark=(58, 32, 40), light=(146, 90, 70), pen=(32, 16, 24)),
    "wrap": X.Tone((56, 52, 86)), "metal": NIGHT, "trim": GOLD, "crystal": X.Gem((150, 72, 4), (232, 170, 24), HOT),
    "sleeve": X.Tone((52, 52, 84)), "glove": X.Tone((116, 92, 96)), "glove_trim": X.Tone((58, 64, 118)),
    "glove_metal": GOLD, "glove_gem": X.Gem((190, 110, 10), GLOW, HOT), "stitch": (232, 214, 176),
    "ink": (26, 18, 36), "ink_glow": (104, 108, 178),
}


# ---- the object ----

def _stock(s) -> None:
    """The pistol grip with its talon cap, the neck and the tiller with its two rails."""
    s.wrap(-2.7, 2.3, 0.62)
    s.lathe([(-4.5, 0.0), (-4.1, 0.34), (-3.75, 0.50), (-3.5, 0.52), (-3.35, 0.72), (-3.1, 0.80), (-2.85, 0.76),
             (-2.65, 0.60)], "trim", squash=0.9)
    s.sweep([_G + _D * 2.1, _G + _D * 2.7 + _UP_D * 0.7, _G + _D * 2.9 + _UP_D * 1.6, _at(1.6, -0.2)],
            [(0.52, 0.62), (0.46, 0.62), (0.44, 0.62), (0.42, 0.66)], "wood", "staff", sides=10, up=_UP_D)
    s.lathe([(1.95, 0.62), (2.05, 0.78), (2.25, 0.80), (2.4, 0.60)], "trim", smooth=K.SOFT)
    s.sweep([_at(-0.6, 0.02), _at(0.6, 0.0), _at(2.2, -0.02), _at(3.9, 0.12), _at(5.6, 0.16), _at(7.4, 0.14)],
            [(0.46, 0.56), (0.52, 0.62), (0.50, 0.60), (0.36, 0.42), (0.36, 0.42), (0.30, 0.36)], "wood", "staff", sides=10,
            up=UP, v=(1.0, 0.0))
    for side in (-0.27, 0.27):
        s.sweep([_at(0.9, 0.56, side), _at(3.6, 0.52, side), _at(7.9, 0.50, side * 0.9)], [(0.08, 0.11)] * 3, "trim", "staff",
                sides=4, up=UP, smooth_angle=30.0)
    s.sweep([_at(2.9, -0.45), _at(3.2, -1.05), _at(2.9, -1.55), _at(2.3, -1.75)],
            [(0.13, 0.17), (0.11, 0.15), (0.10, 0.13), 0.0], "trim", "staff", sides=6, up=FWD)


def _lock(s) -> None:
    """The engraved lock plates and the nut that holds the string."""
    outline = [(-1.0, -0.05), (-0.6, -0.40), (0.3, -0.52), (1.5, -0.42), (2.2, -0.50), (3.0, -0.26), (3.9, 0.05),
               (3.0, 0.24), (2.2, 0.38), (1.4, 0.34), (0.4, 0.44), (-0.6, 0.36)]
    for side in (-0.52, 0.52):
        s.plate(outline, 0.16, "lock", _at(0.2, 0.0, side), FWD, UP, edge="trim", bevel=0.09)
    s.rivets([(_at(f, u, side * 0.60), SIDE * side) for f, u in ((-0.45, 0.0), (3.35, 0.03)) for side in (-1.0, 1.0)], 0.12,
             "trim")
    s.lathe([(-0.40, 0.0), (-0.40, 0.26), (-0.28, 0.33), (0.28, 0.33), (0.40, 0.26), (0.40, 0.0)], "trim", sides=12,
            base=_at(NUT_F - 0.30, 0.48), axis=SIDE, smooth=30.0)


def _owl(s) -> None:
    """The head at the end of the tiller: skull, face, beak, the horns of its brows, eyes and lids."""
    skull = ((-1.35, 0.45, 0.45), (-0.85, 0.95, 0.86), (-0.30, 1.06, 0.94), (0.0, 0.94, 0.82))
    s.sweep([_face(0.0, 0.0, out) for out, *_ in skull], [(a * HEAD_SIZE, b * HEAD_SIZE) for _, a, b in skull], "skull",
            "staff", sides=16, up=FACE_Y, v=(1.0, 0.0))
    disc = K.mirrored([(x * HEAD_SIZE, y * HEAD_SIZE) for x, y in
                       ((0.0, -0.98), (0.42, -0.86), (0.84, -0.50), (1.08, 0.02), (1.02, 0.48), (0.66, 0.76), (0.0, 0.52))])
    s.plate(spline(np.array(disc), s.pick(3, 1, 1), closed=True), 0.22, "face", _face(0.0, 0.0), FACE_X, FACE_Y, edge="trim", bevel=0.10)
    s.sweep([_face(0.0, 0.16, 0.08), _face(0.0, -0.06, 0.40), _face(0.0, -0.34, 0.46), _face(0.0, -0.62, 0.26)],
            [(0.11, 0.10), (0.18, 0.20), (0.14, 0.17), 0.0], "trim", "staff", sides=6, up=LOOK, smooth_angle=40.0)
    for x in (-1.0, 1.0):
        horn = [_face(0.02 * x, 0.06, 0.26), _face(0.40 * x, 0.42, 0.34), _face(0.86 * x, 0.78, 0.18),
                _face(1.28 * x, 1.24, -0.12), _face(1.46 * x, 1.86, -0.45)]
        s.blade(horn, [0.10, 0.21, 0.27, 0.20, 0.0], 0.22, "metal", face=LOOK + FACE_Y * 0.35)
        back = [_face(0.55 * x, 0.62, 0.0), _face(0.98 * x, 1.05, -0.25), _face(1.10 * x, 1.60, -0.60)]
        s.blade(back, [0.16, 0.20, 0.0], 0.14, "trim", face=LOOK + FACE_Y * 0.35, upto=1)
        eye = _face(EYE[0] * x, EYE[1], 0.02)
        s.torus(eye + LOOK * 0.10, LOOK, EYE_R + 0.03, 0.055, "trim", steps=20, upto=0)
        dome = [(EYE_R * math.sin(a), EYE_R * math.cos(a)) for a in (math.pi * i / 10.0 for i in range(6))]
        s.lathe(dome, "eye", sides=18, base=eye, axis=LOOK, upto=1)
        _lid(s, eye)


def _lid(s, eye) -> None:
    """The upper half of a shell round one eye, on the joint that turns both of them down."""
    rows = []
    for k in range(6):
        b = math.radians(58.0 + 20.0 * k)
        ring = [eye + (EYE_R + 0.045) * (FACE_X * math.cos(a) + (LOOK * math.cos(b) + FACE_Y * math.sin(b)) * math.sin(a))
                for a in (math.pi * i / 6.0 for i in range(7))]
        rows.append((1.0 - k / 5.0, ring))
    s.grid(rows, "skull", "lids", outward=eye, upto=0)


def _limb(t: float) -> np.ndarray:
    """The row of LIMB at a share t of its length."""
    x = t * (len(LIMB) - 1)
    return np.array([np.interp(x, range(len(LIMB)), column) for column in LIMB.T])


def _wing(s, name: str, sign: float) -> None:
    """One limb of the prod as a wing: the leading edge, five primaries that fan out, the secondaries, two rows of
    shoulder feathers. All of it hangs a little under the string's plane."""
    limb, wing = f"limb_{name}", f"wing_{name}"
    path = [_at(PROD_F + f, u, side * sign) for side, f, u, *_ in LIMB]
    s.sweep(path, [(a, b) for *_, a, b in LIMB], "metal", lambda p: (limb, "staff", min(1.0, abs(float((p - PIVOT) @ SIDE)) / 0.9)),
            sides=8, up=UP)
    trail = -FWD * 0.80 - UP * 0.46

    def feather(t, spread, length, width, rect, joint, lift=0.0, upto=2):
        """A feather that starts at the share t of the limb and turns `spread` (0..1) from the trailing way outward."""
        side, f, u, *_ = _limb(t)
        root = _at(PROD_F + f - 0.06, u - 0.14 + lift, side * sign)
        way = Q.normalize(trail * (1.0 - spread) + (SIDE * sign * 1.05 - FWD * 0.30 - UP * 0.02) * spread)
        bend = (SIDE * sign * 0.10 - FWD * 0.12) * length
        spine = [root, root + way * length * 0.35 - bend * 0.35, root + way * length * 0.75 - bend * 0.30, root + way * length]
        s.blade(spine, [0.5 * width, width, 0.92 * width, 0.0], 0.10, rect, joint, face=UP * 0.8 - FWD * 0.5 + SIDE * sign * 0.1,
                upto=upto)
    for k in range(5):
        feather(0.98 - 0.12 * k, 0.90 - 0.17 * k, 1.85 + 0.30 * k - 0.05 * k * k, 0.33 + 0.02 * k, "feather", wing, 0.03 * k)
    for k in range(3):
        feather(0.38 - 0.13 * k, 0.14 - 0.06 * k, 2.10 - 0.18 * k, 0.43, "feather", limb, 0.02 * k, 1)
    for k in range(5):
        t = 0.88 - 0.165 * k
        feather(t, 0.62 - 0.13 * k, 1.05 + 0.04 * k, 0.33, "covert", wing if t > 0.45 else limb, 0.17)
    tip = _at(PROD_F + STRING_TIP[1], STRING_TIP[2], STRING_TIP[0] * sign)
    s.lathe([(-0.14, 0.14), (0.0, 0.19), (0.14, 0.18), (0.42, 0.0)], "trim", limb, sides=8, base=tip,
            axis=SIDE * sign * 0.55 - FWD * 0.8 - UP * 0.2, upto=1)


def _prod(s) -> None:
    """The yoke that carries the wings and the talons under it, which stand on the ground when the bow is spanned."""
    s.lathe([(5.95, 0.40), (6.05, 0.56), (6.25, 0.60), (6.45, 0.52), (6.55, 0.56), (7.05, 0.62), (7.45, 0.56), (7.55, 0.60),
             (7.75, 0.56), (7.85, 0.36)], "trim", sides=16, base=_at(0.0, 0.14), axis=FWD)
    for side in (-1.0, 1.0):
        for out, reach, drop in ((0.42, 1.0, 0.0), (0.12, 0.86, 0.30)):
            claw = [_at(7.2, -0.20 - drop, out * side), _at(7.8, -0.42 - drop, 1.5 * out * side),
                    _at(7.7 + reach, -0.62 - drop, 1.7 * out * side), _at(7.9 + reach, -1.15 - drop, 1.5 * out * side),
                    _at(7.6 + reach, -1.55 - drop, 1.2 * out * side)]
            s.sweep(claw, [(0.18, 0.18), (0.16, 0.18), (0.15, 0.17), (0.09, 0.11), 0.0], "trim", "staff", sides=6, up=UP)
    s.cut(_at(6.75, -0.55), UP, 0.24, 0.5, "crystal", "staff", sides=6, squash=0.9, upto=1)


def _string(s) -> None:
    """Two straight runs from the tips of the limbs to the nock, each point carried by its own joint."""
    for name, sign in (("r", 1.0), ("l", -1.0)):
        tip = _at(PROD_F + STRING_TIP[1], STRING_TIP[2], STRING_TIP[0] * sign)
        s.sweep([tip, NOCK], 0.045, "string", lambda p, n=name: ("string_a", "string_b", 0.5) if np.allclose(p, NOCK)
                else f"limb_{n}", sides=4, up=UP, smooth_angle=40.0)
    s.sweep([NOCK - SIDE * 0.42, NOCK + SIDE * 0.42], 0.08, "string", ("string_a", "string_b", 0.5), sides=6, up=UP)


def _bolt(s) -> None:
    """The bolt in the groove: an ash shaft, two vanes, a collar with barbs and a head of cut light."""
    skin, nock = ("bolt_a", "bolt_b", 0.5), NUT_F + 0.08
    head = nock + BOLT_LEN - 2.7
    s.sweep([_at(nock, BOLT_U), _at(head, BOLT_U)], 0.11, "ash", skin, sides=8, up=UP, smooth_angle=40.0)
    for side in (-1.0, 1.0):
        out = Q.normalize(UP * 0.62 + SIDE * side * 0.78)
        s.blade([_at(nock + 0.3, BOLT_U) + out * 0.24, _at(nock + 1.2, BOLT_U) + out * 0.34, _at(nock + 2.6, BOLT_U) + out * 0.10],
                [0.22, 0.30, 0.0], 0.06, "vane", skin, face=np.cross(out, FWD), upto=1)
    s.lathe([(-0.60, 0.13), (-0.42, 0.24), (-0.05, 0.22), (0.18, 0.36), (0.40, 0.24)], "trim", skin, sides=10, base=_at(head, BOLT_U),
            axis=FWD)
    s.cut(_at(head + 1.40, BOLT_U), FWD, 0.46, 2.6, "crystal", skin, sides=6, waist=0.26, crown=0.36)
    for side in (-1.0, 1.0):
        barb = [_at(head + 0.10, BOLT_U, 0.24 * side), _at(head + 0.40, BOLT_U + 0.05, 0.66 * side), _at(head - 0.60, BOLT_U + 0.05, 1.0 * side)]
        s.blade(barb, [0.16, 0.20, 0.0], 0.10, "trim", skin, face=UP, upto=1)


def _charm(s) -> None:
    """A down feather and a bead on a cord under the lock plate."""
    down = np.array([0.0, -1.0, 0.0])
    s.torus(CHARM, FWD, 0.14, 0.045, "trim", "charm", sides=4, steps=12, upto=0)
    s.sweep([CHARM + down * 0.12, CHARM + down * 0.62], 0.035, "string", "charm", sides=4, up=FWD, upto=1)
    s.ball(CHARM + down * 0.70, 0.15, "crystal", "charm", sides=6, upto=1)
    s.blade([CHARM + down * 0.80, CHARM + down * 1.25 + SIDE * 0.05, CHARM + down * 2.15 - SIDE * 0.10], [0.10, 0.24, 0.0], 0.07, "feather", "charm",
            face=-FWD - SIDE * 0.5, upto=1)


def build(s):
    """The crossbow in the hand; returns the focus tip (the bolt's point) as an offset from the grip."""
    _stock(s)
    _lock(s)
    _owl(s)
    for name, sign in (("r", 1.0), ("l", -1.0)):
        _wing(s, name, sign)
    _prod(s)
    _string(s)
    _bolt(s)
    _charm(s)
    return _at(NUT_F + 0.08 + BOLT_LEN, BOLT_U) - _G


# ---- the atlas ----

def paint(atlas, rng) -> None:
    """Barred feathers, the owl's face and eyes, vines on the lock, string and ash."""
    del rng
    _paint_feathers(atlas)
    _paint_face(atlas)
    u, v = K.uv(atlas, "lock")
    img = X.mix(X.flat(u, NIGHT.base), NIGHT.dark, X.edge(v + 0.10 * np.sin(u * 9.0), 0.62, 0.01))
    vine = X.scroll(v, u, count=4, width=0.05)
    img = X.mix(img, NIGHT.pen, X.scroll(v - 0.03, u - 0.004, count=4, width=0.07))
    atlas.put("lock", X.border(X.mix(img, GOLD.light, vine), u, v, GOLD, 0.02, 4.0), spec=0.4, detail=0.5)
    u, v = K.uv(atlas, "string")
    atlas.put("string", X.mix(X.flat(u, CREAM.light), CREAM.dark, ((u + v * 3.0) % 0.5) < 0.12), detail=0.5)
    u, v = K.uv(atlas, "ash")
    ash = X.mix(X.flat(u, CREAM.base), CREAM.dark, X.edge(np.abs(u - 0.5), 0.30, 0.01))
    u2, v2 = K.uv(atlas, "vane")
    core = 1.0 - np.abs(u2 - 0.5) * 2.0
    barb = (v2 * 7.0 + 1.6 * core) % 1.0
    vane = X.mix(X.mix(X.flat(u2, (214, 132, 10)), GLOW, X.edge(core, 0.22, 0.02)), (166, 84, 8), (barb < 0.16) * (core < 0.86))
    vane = X.mix(vane, HOT, X.edge(core, 0.86, 0.02))
    atlas.put("vane", vane, illum=1.0, detail=0.5)
    for at, half in ((0.40, 0.035), (0.48, 0.015), (0.90, 0.02)):
        ash = X.mix(ash, NIGHT.base, X.edge(half - np.abs(v - at), 0.0, 0.004))
    atlas.put("ash", ash, detail=0.5)


def _paint_feathers(atlas) -> None:
    """The flight feather: barbs drawn as slanted pen strokes, pale bars with a dark edge, a bright shaft."""
    u, v = K.uv(atlas, "feather")
    x = np.abs(u - 0.5) * 2.0
    img = X.mix(X.flat(u, NIGHT.base), NIGHT.dark, X.edge(u, 0.5, 0.004))
    bar = (v * 3.6 - 0.24 * x) % 1.0
    img = X.mix(img, NIGHT.pen, X.edge(bar, 0.60, 0.015) * (v > 0.16))
    img = X.mix(img, CREAM.base, X.edge(bar, 0.645, 0.015) * X.edge(-bar, -0.955, 0.015) * (v > 0.16))
    img = X.mix(img, CREAM.dark, X.edge(bar, 0.645, 0.015) * X.edge(-bar, -0.955, 0.015) * (v > 0.16) * (u > 0.5))
    img = X.mix(img, NIGHT.light, X.edge(x, 0.86, 0.01) * (u < 0.5))
    img = X.mix(img, CREAM.light, X.edge(0.06 * (1.0 - v) + 0.03 - np.abs(u - 0.5), 0.0, 0.006))
    atlas.put("feather", img, spec=0.15, detail=0.5)
    u, v = K.uv(atlas, "covert")
    x = np.abs(u - 0.5) * 2.0
    img = X.mix(X.flat(u, NIGHT.base), NIGHT.dark, X.edge(u, 0.5, 0.006))
    img = X.mix(img, NIGHT.light, X.edge(v + 0.30 * x * x, 0.62, 0.01))
    img = X.mix(img, CREAM.base, X.edge(v + 0.30 * x * x, 0.78, 0.01))
    atlas.put("covert", X.mix(img, NIGHT.pen, X.edge(0.035 - np.abs(u - 0.5), 0.0, 0.008) * (v < 0.70)), spec=0.15, detail=0.5)


def _paint_face(atlas) -> None:
    """Two round discs of pale feathers with a drawn rim, rays from the eyes, a dark mask toward the beak; the eye."""
    u, v = K.uv(atlas, "face")
    x, y = (u - 0.5) * 2.16, 0.76 - v * 1.74
    r = np.hypot(np.abs(x) - EYE[0], y - EYE[1])
    a = np.arctan2(y - EYE[1], np.abs(x) - EYE[0])
    img = X.mix(X.flat(u, CREAM.base), CREAM.dark, X.edge(-y - 0.5 * np.abs(x), 0.40, 0.01))
    ray = np.abs(((a / (2.0 * math.pi) * 22.0) % 1.0) - 0.5)
    img = X.mix(img, CREAM.dark, X.edge(0.16 * np.clip((r - 0.34) / 0.3, 0.0, 1.0) - ray, 0.0, 0.03) * (r < 0.66))
    outer = X.edge(np.abs(x) - 0.45 * y, 0.42, 0.01)
    img = X.mix(img, NIGHT.light, X.edge(r, 0.60, 0.01) * outer)
    img = X.mix(img, NIGHT.pen, X.edge(0.022 - np.abs(r - 0.60), 0.0, 0.01) * outer)
    img = X.mix(img, NIGHT.pen, X.edge(-r, -0.42, 0.01) * X.edge(-(np.abs(x) - 0.10 - 0.2 * (y - EYE[1])), -0.42, 0.01))
    atlas.put("face", img, spec=0.0, detail=0.5)
    u, v = K.uv(atlas, "skull")
    img, row = X.flat(u, NIGHT.dark), np.floor(v * 4.0)
    drop = (v * 4.0) % 1.0 + 1.6 * (((u * 9.0 + 0.5 * (row % 2.0)) % 1.0) - 0.5) ** 2
    img = X.mix(X.mix(img, NIGHT.light, X.edge(drop, 0.80, 0.02)), NIGHT.pen, X.edge(drop, 0.95, 0.02))
    atlas.put("skull", img, spec=0.1, detail=0.5)
    u, v = K.uv(atlas, "eye")
    ring = X.mix(X.flat(u, GLOW), (232, 140, 12), X.edge(v, 0.62, 0.01))
    ring = X.mix(ring, HOT, X.edge(v, 0.16, 0.01) * X.edge(-v, -0.26, 0.01))
    ring = X.mix(ring, (24, 14, 30), X.edge(-v, -0.15, 0.01))
    glint = X.edge(0.085 - np.hypot((u - 0.36) * 0.55, v - 0.15), 0.0, 0.01)
    atlas.put("eye", X.mix(ring, (255, 255, 255), glint), illum=1.0, detail=0.5)


# ---- parts in motion ----

def _string_pose(nock_f: float, pluck: float = 0.0, flap: float = 0.0, flutter: float = 0.0) -> K.Pose:
    """String and wings with the nock at nock_f along the tiller (NUT_F drawn .. REST_F let down). Two joints that turn
    against each other carry the nock along a straight line. pluck tilts it up (degrees), flap lifts the wings, flutter
    turns the primaries after them."""
    a = math.degrees(math.acos(min(1.0, max(0.0, (PROD_F - nock_f) / DRAW))))
    swing = LIMB_REST * (nock_f - NUT_F) / (REST_F - NUT_F)
    tilt = Q.axis_angle(SIDE, -pluck)
    move = {}
    rot = {"string_a": Q.chain(tilt, Q.axis_angle(UP, a)), "string_b": Q.chain(tilt, Q.axis_angle(UP, -a))}
    for name, sign in (("r", 1.0), ("l", -1.0)):
        rot[f"limb_{name}"] = Q.chain(Q.axis_angle(FWD, -sign * flap), Q.axis_angle(UP, sign * swing))
        turn = Q.chain(Q.axis_angle(FWD, -sign * flutter), Q.axis_angle(UP, sign * 0.6 * flutter))
        arm = _at(WRIST[1], WRIST[2], WRIST[0] * sign) - PIVOT
        rot[f"wing_{name}"], move[f"wing_{name}"] = turn, arm - Q.rotate(turn, arm)
    return rot, move


def _bolt_pose(rot=Q.IDENTITY, at=BOLT_PIVOT, fold: float = 0.0) -> K.Pose:
    """The bolt turned by rot about its pivot moved to `at`; fold = 90 folds it away inside the yoke."""
    move = np.asarray(at, np.float64) - BOLT_PIVOT
    return ({"bolt_a": Q.chain(rot, Q.axis_angle(SIDE, fold)), "bolt_b": Q.chain(rot, Q.axis_angle(SIDE, -fold))},
            {"bolt_a": move, "bolt_b": move})


def _small(lids: float, charm: float = 0.0, sway: float = 0.0) -> K.Pose:
    """The owl's lids turned down by `lids` degrees (0 wide open, SHUT closed) and the charm swung along and across."""
    return K.pose({"lids": Q.axis_angle(FACE_X, lids), "charm": Q.chain(Q.axis_angle(SIDE, charm), Q.axis_angle(FWD, sway))})


CALM, SHUT = 14.0, 104.0                # the lids at rest and closed


# ---- the left hand ----

_E_L, _W_L, _AF, _PALM, _THUMB = K.LEFT_HAND_FRAME
SHOULDER = np.array([13.0, -20.0, 3.0])                     # the left forearm comes from down here
GRAB = _W_L + _AF * 5.4 + _THUMB * 0.9 + _PALM * 1.35       # inside the curled fingers, by the thumb


def _hand_rot(fingers, palm):
    """The left hand turned from its bind pose so its fingers point along `fingers` and its palm faces `palm`."""
    return Q.turn(_AF, _PALM, fingers, palm)


HOOK = _hand_rot(SIDE - UP * 0.35 + FWD * 0.25, -FWD - UP * 0.2)    # fingers over the string, palm back
HOLD = _hand_rot(SIDE - UP * 0.5, -UP + SIDE * 0.2)                 # pinching the bolt from above
FLICK = _hand_rot(SIDE * 0.7 + UP * 0.8, -FWD + SIDE * 0.3)         # a finger under the string from the side
REACH = _hand_rot(SIDE * 0.6 + FWD + UP * 0.2, -SIDE)               # open, coming up from below


def _lh(at, rot, reach: float = 1.0):
    """A left-hand key: the grab point at `at` with the hand turned by rot (crossbow frame)."""
    return ({"_lh": rot}, {"_lh": np.asarray(at, np.float64), "_reach": np.array([reach, 0.0, 0.0])})


def _on_string(nock_f: float):
    """The left hand hooked on the string with the nock at nock_f."""
    return _lh(_at(nock_f, BOLT_U + 0.25, 0.1), HOOK)


def _on_bolt(rot=Q.IDENTITY, at=BOLT_PIVOT):
    """The left hand pinching the bolt, the bolt turned by rot and its pivot at `at`."""
    return _lh(at + Q.rotate(rot, BOLT_GRIP - BOLT_PIVOT), Q.chain(rot, HOLD))


def _bolt_from_hand(lh):
    """The bolt held in the hand (inverse of _on_bolt)."""
    rot = Q.chain(lh[0]["_lh"], Q.conj(HOLD))
    return rot, lh[1]["_lh"] - Q.rotate(rot, BOLT_GRIP - BOLT_PIVOT)


def _nock_from_hand(lh) -> float:
    """Where along the tiller the hooked hand holds the nock."""
    return float(np.dot(lh[1]["_lh"] - TILLER, FWD))


def _left_arm(rig, body, lh) -> K.Pose:
    """arm_l and hand_l that put the hand's grab point where lh says, on the posed crossbow."""
    rs, ps = rig.frame(body)
    hand = Q.chain(rs, lh[0]["_lh"])
    wrist = ps + Q.rotate(rs, lh[1]["_lh"] - _G) - Q.rotate(hand, GRAB - _W_L)
    arm = _hand_rot(wrist - SHOULDER, Q.rotate(hand, _PALM))  # the forearm points from the shoulder
    elbow = wrist - Q.rotate(arm, _W_L - _E_L)
    root_r, root_p = rig.frame(body, "root")
    inv = Q.conj(root_r)
    placed = ({"arm_l": Q.chain(inv, arm), "hand_l": Q.chain(Q.conj(arm), hand)},
              {"arm_l": Q.rotate(inv, elbow - root_p) - rig.sk.local[rig.j("arm_l")]})
    return K.blend(_STOWED, placed, K.smooth(float(lh[1]["_reach"][0])))


# ---- clips ----

HOLD_POSE = K.pose({"root": Q.rx(0.5), "hand_r": Q.chain(Q.rx(1.0), Q.rz(-11.0))}, {"root": (-0.9, -0.9, -0.2)})


def _breath(t, dur) -> K.Pose:
    return K.breathe(t, dur, lift=0.08, pitch=0.35, yaw=0.3)


def idle(rig, t, dur):
    """Held canted and ready; a slow breath, the primaries stir, the owl blinks twice in a loop."""
    blink = max(math.exp(-((t - at) / 0.07) ** 2) for at in (1.6, 1.95))
    parts = K.merge(_string_pose(NUT_F, flutter=1.6 * K.wave(t, dur / 2.0)), _bolt_pose(),
                    _small(CALM + (SHUT - CALM) * blink, 3.0 * K.wave(t, dur / 2.0, 0.8), 4.0 * K.wave(t, dur, 0.9)))
    return K.merge(K.add(HOLD_POSE, _breath(t, dur)), parts)


def _body(root=(0.0, 0.0, 0.0), at=(0.0, 0.0, 0.0), arm=(0.0, 0.0, 0.0), hand=(0.0, 0.0, 0.0), spin=0.0) -> K.Pose:
    """An offset from the hold of the right side: (pitch, yaw, roll) triples in degrees, a move of the root and a turn
    of the crossbow in the fist (about the grip; + rolls its top to the right)."""
    def euler(p, y, r):
        return Q.chain(Q.ry(y), Q.rx(p), Q.rz(r))
    return K.pose({"root": euler(*root), "arm_r": euler(*arm), "hand_r": euler(*hand), "staff": Q.axis_angle(_D, spin)},
                  {"root": at})


def _keyed(keys, t) -> K.Pose:
    """The right side from keys of offsets on the hold; None stands for idle's first frame."""
    rest = _breath(0.0, IDLE_SECONDS)
    return K.add(HOLD_POSE, K.keyframed([(k[0], rest if k[1] is None else k[1], *k[2:]) for k in keys], t))


def _decay(t: float, start: float, amp: float, period: float, fade: float) -> float:
    """A vibration that starts at `start` and dies away (zero before)."""
    if t < start:
        return 0.0
    s = t - start
    return amp * math.exp(-s / fade) * math.sin(2.0 * math.pi * s / period)


def draw(rig, t, dur):
    """Swung up from the hip in an arc, the wings pressed back by the air, then spread with a snap as it stops."""
    low = _body(root=(30.0, 4.0, -16.0), at=(-2.5, -9.0, -3.0), hand=(14.0, 0.0, -20.0))
    keys = [(0.0, low), (0.24, _body(root=(-2.2, 0.8, 5.0), at=(-0.2, 0.45, 0.2), hand=(-5.0, 0.0, 6.0)), K.ease_out),
            (0.38, _body(root=(0.7, -0.2, -1.6), at=(0.0, -0.14, 0.0), hand=(1.4, 0.0, -1.6))), (dur, None)]
    flap = K.track([(0.0, -24.0), (0.2, -20.0), (0.34, 7.0, K.back_out), (0.43, -2.0), (dur, 0.0)], t)
    lids = K.track([(0.0, SHUT), (0.26, SHUT), (0.36, 0.0, K.ease_out), (dur, CALM)], t)
    charm = K.track([(0.0, 40.0), (0.24, 30.0), (0.36, -18.0), (0.45, 6.0), (dur, _idle_charm(0))], t)
    parts = K.merge(_string_pose(NUT_F, flap=flap, flutter=1.2 * flap), _bolt_pose(),
                    _small(lids, charm, _idle_charm(1)))
    return K.merge(_keyed(keys, t), parts)


def _idle_charm(axis: int) -> float:
    """The swing of the charm on idle's first frame, along (0) and across (1)."""
    return 3.0 * K.wave(0.0, 1.0, 0.8) if axis == 0 else 4.0 * K.wave(0.0, 1.0, 0.9)


def cast(rig, t, dur):
    """The shot: the wings beat forward and the bolt is gone; the kick, then the bow is turned to look at the empty
    groove while the owl falls asleep. The clip ends spanned down: the recharge takes over from there."""
    del rig
    f1 = 1.0 / K.FPS
    keys = [(0.0, None), (f1, _body(root=(-0.6, 0.0, -0.6), at=(0.0, 0.05, -0.75), hand=(-3.0, 0.0, -1.0)), K.linear),
            (0.09, _body(root=(-1.6, -0.6, -1.4), at=(-0.1, 0.35, -1.15), arm=(-1.0, 0.0, 0.0), hand=(-7.0, 1.0, -4.0)), K.ease_out),
            (0.24, _body(root=(0.6, 0.2, 0.6), at=(0.0, -0.22, 0.15), hand=(1.6, 0.0, 1.6))),
            (0.40, _body(at=(0.0, 0.03, 0.0), hand=(-0.5, 0.0, -0.4))),
            (0.78, _body(at=(0.5, -0.5, 0.4), hand=(-1.5, 5.0, 2.0), spin=-16.0)),
            (1.12, _body(at=(0.5, -0.55, 0.4), hand=(-1.8, 5.5, 2.4), spin=-18.0)), (1.45, None), (dur, None)]
    nock = NUT_F + (REST_F - NUT_F) * K.linear(t / f1) + _decay(t, f1, 0.8, 0.1333, 0.10)
    parts = _string_pose(min(nock, PROD_F - 0.1), _decay(t, f1, 1.4, 0.1, 0.12), _decay(t, f1 / 2.0, 13.0, 0.36, 0.13),
                         _decay(t, f1, 20.0, 0.30, 0.14))
    ahead = K.track([(0.0, 0.0), (f1, 16.0, K.linear), (2.0 * f1, 60.0, K.linear), (3.0 * f1, 0.0, K.linear)], t)
    bolt = _bolt_pose(at=BOLT_PIVOT + FWD * ahead, fold=K.track([(f1, 0.0), (2.0 * f1, 90.0, K.linear)], t))
    lids = K.track([(0.0, CALM), (f1, 0.0, K.linear), (0.45, 4.0), (0.70, 60.0), (0.80, 48.0), (1.05, SHUT, K.ease_in)], t)
    charm = _decay(t, f1, 34.0, 0.62, 0.32) + _idle_charm(0)
    return K.merge(_keyed(keys, t), parts, bolt, _small(lids, charm, _idle_charm(1) + _decay(t, 0.5, 14.0, 0.7, 0.4)))


# Recharge (authored at 1.6 s): the hand's keys and the windows in which it holds the string or the bolt.
HOOK_ON, HOOK_OFF = 0.36, 0.66
CARRY_ON, CARRY_OFF = 0.9, 1.26
_LH_BELOW = _lh(_G + np.array([7.0, -12.0, -2.0]), REACH, 0.0)
_STOWED = K.pose(move={"arm_l": K.LEFT_STOWED})
_LH_KEYS = [
    (0.0, _LH_BELOW),
    (0.22, _lh(_at(REST_F - 1.0, 1.2, -3.2), REACH), K.ease_out),
    (HOOK_ON, _on_string(REST_F)),
    (0.44, _on_string(REST_F - 0.6), K.ease_in),
    (HOOK_OFF - 0.04, _on_string(NUT_F + 0.1), K.ease_out),
    (HOOK_OFF, _on_string(NUT_F)),
    (0.74, _lh(_at(NUT_F - 0.4, 1.6, -2.5), HOOK)),
    (CARRY_ON, _lh(_G + np.array([6.0, -11.0, 1.0]), HOLD)),
    (1.04, _on_bolt(Q.axis_angle(SIDE, -6.0), _at(PROD_F + 0.2, 0.9, -1.5)), K.ease_out),
    (1.14, _on_bolt(Q.axis_angle(SIDE, -3.0), _at(PROD_F + 0.4, 0.4))),
    (1.2, _on_bolt(Q.IDENTITY, _at(PROD_F + 0.1, 0.25))),
    (CARRY_OFF, _on_bolt()),
    (1.4, _lh(_at(1.0, 0.6, -3.8), REACH)),
    (1.6, _LH_BELOW),
]


def _recharge_body(t) -> K.Pose:
    """The right side: tilted toward the left hand, braced against the pull, a jolt at the nut, a dip at the press."""
    tilt = _body(at=(1.6, -1.5, 3.2), arm=(-1.0, 4.0, 0.0), hand=(-3.0, 8.0, 9.0), spin=-24.0)
    pulled = _body(at=(1.9, -1.2, 2.6), arm=(-0.5, 5.0, 0.0), hand=(1.0, 10.0, 7.0), spin=-26.0)
    click = _body(at=(1.5, -1.1, 3.7), arm=(-1.5, 4.0, 0.0), hand=(-6.5, 7.0, 11.0), spin=-21.0)
    load = _body(at=(1.0, -2.3, 3.2), arm=(-1.0, 4.0, 0.0), hand=(-3.5, 7.0, 9.0), spin=-24.0)
    press = _body(at=(1.0, -2.7, 3.4), arm=(-1.0, 4.0, 0.0), hand=(0.5, 7.0, 9.0), spin=-22.0)
    return _keyed([(0.0, None), (0.26, tilt), (0.42, K.blend(tilt, pulled, -0.25)), (HOOK_OFF - 0.04, pulled, K.ease_out),
                   (HOOK_OFF + 0.05, click, K.ease_out), (0.86, tilt), (1.12, load), (CARRY_OFF, press, K.ease_out),
                   (1.44, _body(root=(-0.8, 0.0, -1.0), at=(0.0, 0.25, 0.1), hand=(-3.0, 0.0, -3.0))),
                   (RECHARGE_SECONDS, None)], t)


def _recharge_string(t, lh) -> K.Pose:
    """The string: down, then on the hooked hand, then on the nut, the wings shaken by the click and by the press."""
    shake = _decay(t, HOOK_OFF, 11.0, 0.24, 0.10) + _decay(t, CARRY_OFF, 7.0, 0.24, 0.08)
    if t < HOOK_ON:
        nock = REST_F
    elif t <= HOOK_OFF:
        nock = min(REST_F, max(NUT_F, _nock_from_hand(lh)))
    else:
        nock = NUT_F
    return _string_pose(nock, _decay(t, HOOK_OFF, 0.6, 0.1, 0.06), 0.4 * shake, shake)


def _recharge_bolt(t, lh) -> K.Pose:
    """The bolt: folded away, then in the hand, then loaded."""
    if t < CARRY_ON:
        return _bolt_pose(fold=90.0)
    if t >= CARRY_OFF:
        return _bolt_pose()
    rot, at = _bolt_from_hand(lh)
    return _bolt_pose(rot, at, 90.0 * (1.0 - K.smooth((t - CARRY_ON) / 0.04)))


def recharge(rig, t, dur):
    """Tilt, hook the string and haul it onto the nut, fetch a bolt, lay it in, press it home; the owl wakes."""
    del dur
    body = _recharge_body(t)
    lh = K.keyframed(_LH_KEYS, t)
    lids = K.track([(0.0, SHUT), (HOOK_OFF, SHUT), (HOOK_OFF + 0.05, 30.0, K.ease_out), (0.9, 70.0), (CARRY_OFF - 0.03, 60.0),
                    (CARRY_OFF + 0.04, 0.0, K.ease_out), (1.45, 0.0), (RECHARGE_SECONDS, CALM)], t)
    charm = _decay(t, 0.1, -16.0, 0.6, 0.4) + _decay(t, HOOK_OFF, 24.0, 0.55, 0.3) + _decay(t, CARRY_OFF, 12.0, 0.4, 0.12)
    return K.merge(body, _recharge_string(t, lh), _recharge_bolt(t, lh),
                   _small(lids, charm + _idle_charm(0), _idle_charm(1)), _left_arm(rig, body, lh))


# Inspect: face to face with the owl, which stretches its wings; then rolled over, and the string is flicked.
PLUCK = 2.55
_LH_INSPECT = [
    (0.0, _LH_BELOW), (1.75, _LH_BELOW),
    (2.05, _lh(_at(NUT_F + 2.4, -0.6, -3.4), FLICK), K.ease_out),
    (2.3, _lh(_at(NUT_F + 2.6, BOLT_U - 0.1, -1.9), FLICK)),
    (PLUCK - 0.05, _lh(_at(NUT_F + 2.5, BOLT_U - 0.3, -1.8), FLICK)),
    (PLUCK + 0.1, _lh(_at(NUT_F + 2.4, BOLT_U + 1.1, -2.6), FLICK), K.ease_out),
    (3.15, _LH_BELOW), (INSPECT_SECONDS, _LH_BELOW),
]


def _placed(rig, forward, up, point, where) -> K.Pose:
    """An offset from the hold that points the tiller along `forward`, its top toward `up`, with the crossbow's
    bind-space `point` at `where` in the view."""
    r0, p0 = rig.frame(HOLD_POSE)
    held = HOLD_POSE[1]["root"]
    turn = Q.turn(Q.rotate(r0, FWD), Q.rotate(r0, UP), forward, up)
    at = p0 + Q.rotate(r0, np.asarray(point) - _G) - held
    return K.pose({"root": turn}, {"root": np.asarray(where, np.float64) - held - Q.rotate(turn, at)})


def _inspect_body(rig, t, dur) -> K.Pose:
    """The right side: the owl brought up to the face, tilted this way and that, rolled over to its lock, home."""
    gaze = _placed(rig, (0.16, 0.05, 1.0), (0.10, 1.0, 0.0), HEAD, (-1.5, -1.9, 8.6))
    tilt = _placed(rig, (0.06, 0.12, 1.0), (-0.22, 1.0, 0.0), HEAD, (-1.8, -1.8, 8.4))
    lock = _placed(rig, (0.80, 0.18, 0.62), (0.18, 1.0, -0.20), _at(3.0), (-2.2, -2.6, 13.5))
    lock2 = _placed(rig, (0.74, 0.22, 0.68), (0.26, 1.0, -0.24), _at(3.0), (-2.3, -2.5, 13.3))
    return _keyed([(0.0, None), (0.12, _body(root=(1.0, 0.0, 1.0), at=(-0.1, -0.35, -0.1), hand=(2.0, 0.0, 2.0))),
                   (0.62, gaze, K.back_out), (1.15, K.blend(gaze, tilt, 0.35)), (1.5, tilt), (2.0, lock), (dur - 1.05, lock2),
                   (dur - 0.42, _body(root=(-1.0, 0.0, -2.0), at=(0.0, 0.3, 0.1), hand=(-3.0, 0.0, -5.0))),
                   (dur - 0.2, _body(root=(0.4, 0.0, 0.6), at=(0.0, -0.12, 0.0), hand=(0.8, 0.0, 1.2))), (dur, None)], t)


def inspect(rig, t, dur):
    """The owl looks at its archer, blinks, stretches its wings and folds them; the flick of the string startles it."""
    body = _inspect_body(rig, t, dur)
    flap = K.track([(0.55, 0.0), (0.8, -7.0), (1.05, 17.0, K.back_out), (1.35, 14.0), (1.6, -3.0), (1.8, 0.0)], t)
    late = K.track([(0.62, 0.0), (0.88, -14.0), (1.15, 20.0, K.back_out), (1.42, 14.0), (1.7, -7.0), (1.95, 0.0)], t)
    shake = _decay(t, PLUCK, 9.0, 0.2, 0.16)
    lids = K.track([(0.0, CALM), (0.4, 0.0), (0.62, 0.0), (0.7, SHUT), (0.8, 0.0), (1.7, 24.0), (PLUCK, 40.0),
                    (PLUCK + 0.05, 0.0, K.ease_out), (3.1, 0.0), (3.5, CALM)], t)
    charm = _decay(t, 0.15, 20.0, 0.7, 0.45) + _decay(t, 1.7, -26.0, 0.7, 0.4) + _decay(t, dur - 0.9, 20.0, 0.6, 0.25)
    parts = _string_pose(NUT_F, _decay(t, PLUCK, 2.4, 0.1, 0.18), flap + 0.3 * shake, late + shake)
    settle = K.track([(0.0, 1.0), (dur - 0.3, 1.0), (dur, 0.0)], t)
    return K.merge(body, parts, _bolt_pose(), _small(lids, settle * charm + _idle_charm(0), _idle_charm(1)),
                   _left_arm(rig, body, K.keyframed(_LH_INSPECT, t)))


ANIMS = K.clips(idle=(IDLE_SECONDS, idle), draw=draw, cast=(CAST_SECONDS, cast),
                recharge=(RECHARGE_SECONDS, recharge), inspect=(INSPECT_SECONDS, inspect))
EVENTS = [("cast", 1, "cast_release")]
