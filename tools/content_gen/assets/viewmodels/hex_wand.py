"""Hex Wand, the Ashen Covenant's sidearm: crooked blackthorn that ends in the skull of a raven, which bites on a
sickly green crystal; feathers stand round its neck and a paper talisman hangs from it. It moves like a bird: it cocks
its head, pecks, and its beak opens for every hex."""

import math

import numpy as np

from .. import models as M, quat as Q
from . import kit as K, motion as V, paint as X

NAME = "v_hex_wand"
CAST_INTERVAL = 0.375       # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.2      # length the recharge clip is authored at
LEFT_HAND = True
IDLE_SECONDS = 4.0

DOWN = np.array([0.0, -1.0, 0.0])
_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))
_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)

# The skull's own frame: the way of the beak, the crown, and the cheek that the player sees.
_CHEEK = Q.normalize(_UP * 0.80 - _D * 0.58)
BEAK = Q.normalize(np.cross(_CHEEK, _SIDE) * 0.42 - _SIDE * 0.90)
BEAK = Q.normalize(BEAK - _CHEEK * float(BEAK @ _CHEEK))
CROWN = np.cross(BEAK, _CHEEK) * (1.0 if float(np.cross(BEAK, _CHEEK) @ _D) > 0.0 else -1.0)
_UPRIGHT = Q.turn(BEAK, CROWN, K.WAND_AXES[0], K.WAND_AXES[1])   # others see the beak point ahead, not the shaft
WORLD_AXES = (Q.rotate(_UPRIGHT, _D), Q.rotate(_UPRIGHT, _UP))
_SKULL = _G + _D * 8.6 + _UP * 0.25     # the middle of the brain case


def _on_skull(ahead: float, up: float = 0.0, cheek: float = 0.0) -> np.ndarray:
    """A bind-space point of the skull: inches toward the beak, the crown and the visible cheek."""
    return _SKULL + BEAK * ahead + CROWN * up + _CHEEK * cheek


# The shaft's bends: (distance along the grip axis, up, to the right).
SHAFT = ((2.4, 0.0, 0.0), (3.3, 0.10, -0.12), (4.2, -0.10, -0.30), (5.1, 0.06, 0.05), (6.0, 0.14, 0.34),
         (6.9, 0.10, 0.22), (7.8, 0.20, 0.05))
_NECK = _G + _D * 6.4 + _UP * 0.1 - _SIDE * 0.25    # where the talisman's cord is tied
JOINTS = [("jaw", "staff", tuple(_on_skull(0.05, -0.48))), ("crystal", "staff", tuple(_on_skull(2.5, -0.42))),
          ("crest", "staff", tuple(_on_skull(-0.55, 0.62))),
          ("charm", "staff", tuple(_NECK)), ("charm_end", "charm", tuple(_NECK + DOWN * 2.0))]

RECTS = {
    "bone": (0, 512, 128, 128),     # u round the skull from its underside, v from the nape to the brow
    "beak": (128, 512, 128, 128),   # u round the beak from its underside, v from the root to the point
    "feather": (256, 512, 64, 128),  # a feather, its tip at the top
    "paper": (320, 512, 128, 192),  # the talisman, its cord at the top
    "socket": (0, 640, 64, 64),     # the eye: u round it, v from the middle to the rim
}

BONE = X.Tone((226, 212, 184), dark=(158, 134, 136), light=(255, 248, 228), pen=(58, 40, 50))
THORN = X.Tone((74, 58, 90), dark=(46, 34, 62), light=(126, 106, 148), pen=(22, 14, 30))
PLUME = X.Tone((48, 42, 74), dark=(30, 25, 50), light=(92, 86, 136), pen=(14, 9, 24))
GREEN, HOT = (128, 236, 62), (236, 255, 176)

PALETTE = {
    "wood": THORN, "wrap": X.Tone((116, 100, 92)), "metal": BONE, "trim": X.Tone((150, 122, 86)),
    "crystal": X.Gem((20, 110, 52), GREEN, HOT),
    "sleeve": X.Tone((54, 46, 66)), "glove": X.Tone((104, 92, 70)), "glove_trim": X.Tone((78, 50, 100)),
    "glove_metal": BONE, "glove_gem": X.Gem((20, 110, 52), GREEN, HOT), "stitch": (210, 198, 150),
    "ink": (26, 14, 30), "ink_glow": (92, 82, 128),
}


def _shaft_at(along: float) -> np.ndarray:
    """The middle of the crooked shaft at a distance from the grip."""
    a, up, side = zip(*SHAFT)
    return _G + _D * along + _UP * float(np.interp(along, a, up)) + _SIDE * float(np.interp(along, a, side))


def _shaft(s) -> None:
    """Blackthorn with knots and thorns, a twig that curls away behind the skull, a claw round a bead below."""
    points = [_G + _D * a + _UP * u + _SIDE * r for a, u, r in SHAFT]
    s.sweep(points, [0.56, 0.50, 0.54, 0.44, 0.50, 0.46, 0.50], "wood", "staff", sides=12, up=_UP, v=(0.9, 0.0))
    for along, az, long in ((3.6, 60.0, 1.0), (4.3, 215.0, 1.1), (5.2, 20.0, 0.9), (5.7, 130.0, 1.1)):
        out = s.radial(az)
        root = _shaft_at(along) + out * 0.30
        s.sweep([root, root + out * (0.45 * long) + _D * (0.12 * long),
                 root + out * (0.80 * long) + _D * (0.62 * long)],
                [0.21, 0.13, 0.0], "wood", "staff", sides=6, up=_D, v=(0.5, 0.3))
    twig = [_shaft_at(5.0) + _SIDE * 0.1, s.at(5.9, 1.10, 78.0), s.at(7.2, 1.95, 74.0), s.at(8.8, 2.30, 66.0),
            s.at(10.2, 1.85, 58.0), s.at(11.0, 1.05, 50.0)]
    s.sweep(twig, [0.30, 0.25, 0.21, 0.17, 0.11, 0.0], "wood", "staff", sides=8, up=_D, v=(0.6, 0.0))
    for along, out, az, way in ((6.6, 1.65, 76.0, 0.9), (8.2, 2.25, 69.0, 0.8), (9.5, 2.15, 62.0, 0.6)):
        root = s.at(along, out, az)
        s.sweep([root, root + s.radial(az + 20.0) * (0.4 * way) + _D * 0.05,
                 root + s.radial(az + 30.0) * way + _D * 0.45], [0.15, 0.09, 0.0],
                "wood", "staff", sides=5, up=_D, upto=1)
    s.wrap(-2.8, 2.5, 0.60)
    s.lathe([(-3.6, 0.30), (-3.4, 0.62), (-3.1, 0.70), (-2.8, 0.62), (-2.6, 0.54)], "wood", sides=14, v=(1.0, 0.9))
    for az in (30.0, 150.0, 270.0):
        s.sweep([s.at(-3.2, 0.45, az), s.at(-3.9, 0.78, az), s.at(-4.7, 0.66, az), s.at(-5.2, 0.10, az)],
                [0.24, 0.20, 0.13, 0.0], "metal", "staff", sides=6, up=s.radial(az))
    s.cut(s.at(-4.2), _D, 0.40, 1.0, "crystal")


def _skull(s) -> None:
    """The brain case, the beak on it, brows, the sockets with their light, the jaw on its hinge."""
    case = ((-1.18, -0.10, 0.0, 0.0), (-1.05, -0.06, 0.46, 0.44), (-0.70, 0.04, 0.82, 0.80), (-0.15, 0.10, 0.96, 0.92),
            (0.40, 0.08, 0.84, 0.80), (0.85, 0.02, 0.60, 0.56), (1.10, 0.0, 0.46, 0.44))
    s.sweep([_on_skull(a, u) for a, u, _, _ in case], [(w, h) for _, _, w, h in case], "bone", "staff", sides=16,
            up=CROWN)
    beak = ((0.62, 0.06, 0.62, 0.52), (0.95, 0.12, 0.58, 0.50), (1.5, 0.16, 0.45, 0.42), (2.1, 0.10, 0.33, 0.34),
            (2.65, -0.06, 0.20, 0.24), (2.98, -0.34, 0.10, 0.12), (3.05, -0.62, 0.0, 0.0))
    s.sweep([_on_skull(a, u) for a, u, _, _ in beak], [(w, h) for _, _, w, h in beak], "beak", "staff", sides=12,
            up=CROWN)
    for sign in (1.0, -1.0):
        out = Q.normalize(_CHEEK * (0.92 * sign) + CROWN * 0.22 + BEAK * 0.20)
        socket = _on_skull(0.30, 0.16, 0.70 * sign)
        s.lathe([(0.0, 0.52), (0.18, 0.50), (0.26, 0.42), (0.22, 0.34)], "metal", base=socket, axis=out, sides=16,
                v=(0.6, 0.5))
        s.lathe([(0.12, 0.40), (0.17, 0.22), (0.20, 0.0)], "socket", base=socket, axis=out, sides=16)
        brow = [_on_skull(1.05, 0.30, 0.34 * sign), _on_skull(0.70, 0.62, 0.72 * sign),
                _on_skull(0.15, 0.80, 0.78 * sign), _on_skull(-0.45, 0.86, 0.62 * sign)]
        s.sweep(brow, [0.05, 0.16, 0.15, 0.0], "metal", "staff", sides=6, up=out, v=(0.6, 0.5), upto=1)
    jaw = ((-0.15, -0.60, 0.40, 0.14), (0.45, -0.80, 0.52, 0.17), (1.2, -0.88, 0.36, 0.17), (1.9, -0.84, 0.22, 0.13),
           (2.45, -0.70, 0.0, 0.0))
    s.sweep([_on_skull(a, u) for a, u, _, _ in jaw], [(w, h) for _, _, w, h in jaw], "beak", "jaw", sides=10, up=CROWN)


def _crystal(s) -> None:
    """The crystal in the beak, two splinters beside it."""
    s.cut(_on_skull(2.55, -0.42), BEAK - CROWN * 0.10, 0.44, 2.7, "crystal", "crystal", sides=6, waist=0.30, crown=0.52)
    for up, cheek, length in ((-0.12, 0.34, 1.3), (-0.62, 0.24, 1.0)):
        s.cut(_on_skull(2.0, up, cheek), BEAK + _CHEEK * 0.42 + CROWN * (0.4 * (up + 0.4)), 0.20, length, "crystal",
              "crystal", sides=5, upto=1)


def _feathers(s) -> None:
    """A ruff round the neck and a crest that the bird can raise."""
    base = _shaft_at(7.1)
    for k in range(11):
        az = 360.0 * k / 11 + 12.0
        out, long = s.radial(az), 1.75 + 0.45 * math.sin(2.4 * k)
        path = [base + out * 0.30 + _D * 0.35, base + out * (0.45 * long) - _D * 0.02,
                base + out * (0.80 * long) - _D * (0.28 * long), base + out * (0.95 * long) - _D * (0.62 * long)]
        s.blade(path, [0.22, 0.42, 0.34, 0.0], 0.10, "feather", face=out + _D, v=(1.0, 0.0), upto=1 if k % 2 else 2)
    for k, (turn, long) in enumerate(((-26.0, 2.1), (-9.0, 2.9), (8.0, 3.2), (25.0, 2.5), (42.0, 1.8))):
        a = math.radians(turn + 118.0)
        way = BEAK * math.cos(a) + CROWN * math.sin(a)
        bend = -BEAK * math.sin(a) + CROWN * math.cos(a)
        root = _on_skull(-0.45 - 0.08 * k, 0.62 - 0.14 * k, 0.10 * (k % 2))
        path = [root + way * (long * t) + bend * (0.42 * long * t * t) + _CHEEK * (0.18 * (k % 2) + 0.25 * t)
                for t in (0.0, 0.35, 0.72, 1.0)]
        s.blade(path, [0.16, 0.36, 0.30, 0.0], 0.12, "feather", "crest", face=_CHEEK, v=(1.0, 0.0))


def _charm(s) -> None:
    """A cord round the neck, on it a slip of paper with a hex and a bone bead."""
    s.torus(_shaft_at(6.3), _D, 0.52, 0.11, "trim", steps=20, sides=5)
    s.torus(_shaft_at(6.5), _D + _UP * 0.2, 0.50, 0.10, "trim", steps=20, sides=5)
    end = _NECK - _SIDE * 0.55
    s.sweep([_NECK - _SIDE * 0.15, end + DOWN * 0.10, end + DOWN * 0.50, end + DOWN * 0.95], 0.06, "trim", "charm",
            sides=5)
    top = end + DOWN * 0.85
    s.ball(top + DOWN * 0.02, 0.20, "metal", "charm", sides=8)
    left, fore = np.array([1.0, 0.0, 0.0]), np.array([0.0, 0.0, 1.0])

    def skin(p):
        return ("charm_end", "charm", float(np.clip((_NECK[1] - p[1] - 1.3) / 1.4, 0.0, 1.0)))
    rows = []
    for i in range(6):
        t = i / 5
        mid = top + DOWN * (0.12 + 2.75 * t) + fore * (0.14 * math.sin(4.0 * t))
        tear = (0.10, -0.16, 0.12, -0.08, 0.16) if i == 5 else (0.0,) * 5
        rows.append((t, [mid + left * (0.62 * x) + DOWN * tear[k] + fore * (0.06 * x * x)
                         for k, x in enumerate((-1.0, -0.5, 0.0, 0.5, 1.0))]))
    s.grid(rows, "paper", skin, outward=top + fore * 60.0, back_rect="paper")


def build(s):
    """The object in the hand; returns the focus tip's offset from the grip: the crystal's point."""
    _shaft(s)
    _skull(s)
    _crystal(s)
    _feathers(s)
    _charm(s)
    return _on_skull(3.8, -0.55) - _G


# ---- paint ----

def paint(atlas, rng) -> None:
    """Bone with cracks, the horn of the beak, plumes, the light in the sockets, the hex on its paper."""
    u, v = K.uv(atlas, "bone")
    under = np.maximum(X.edge(np.abs(u - 0.5), 0.40, 0.006), X.edge(-v, -0.13, 0.01))
    img = X.mix(X.flat(u, BONE.base), BONE.dark, under)
    img = X.mix(img, BONE.light, X.edge(-np.hypot((u - 0.42) / 0.13, (v - 0.42) / 0.10), -1.0, 0.05))
    atlas.put("bone", _cracked(img, u, v, ((0.60, 0.25, 0.25), (0.36, 0.55, 0.22), (0.52, 0.62, 0.15))), detail=0.5)
    u, v = K.uv(atlas, "beak")
    img = X.mix(X.flat(u, BONE.base), BONE.dark, X.edge(np.abs(u - 0.5), 0.27 + 0.04 * np.sin(v * 9.0), 0.006))
    horn = X.edge(v + 0.10 * np.sin(u * 25.0) * (v > 0.3), 0.46, 0.01)
    img = X.mix(X.mix(img, (120, 92, 104), horn), THORN.dark, X.edge(v + 0.07 * np.sin(u * 31.0 + 1.0), 0.66, 0.01))
    img = X.mix(img, BONE.light, X.edge(-np.abs(u - 0.46), -0.025, 0.006) * (v < 0.60))
    nostril = np.hypot((np.abs(u - 0.5) - 0.17) / 0.045, (v - 0.27) / 0.055) < 1.0
    atlas.put("beak", X.mix(img, BONE.pen, nostril), spec=0.3, detail=0.5)
    _paint_feather(atlas)
    _paint_paper(atlas, rng)
    u, v = K.uv(atlas, "socket")
    img = X.mix(X.mix(X.flat(u, (16, 10, 22)), (26, 104, 44), v < 0.62), GREEN, v < 0.44)
    atlas.put("socket", X.mix(img, HOT, v < 0.24), illum=1.0, detail=0.5)


def _cracked(img, u, v, cracks):
    """Bone with zigzag cracks: (u, v, length)."""
    for cu, cv, length in cracks:
        t = np.clip((v - cv) / length, 0.0, 1.0)
        zig = cu + 0.035 * np.sin(t * 17.0) + 0.05 * t
        img = X.mix(img, BONE.pen, X.edge(0.012 * np.sqrt(4.0 * t * (1.0 - t)) - np.abs(u - zig), 0.0, 0.004))
    return img


def _paint_feather(atlas) -> None:
    """A raven's plume: night blue, one half in shadow, slits in the vane, a green sheen at the tip."""
    u, v = K.uv(atlas, "feather")
    x = u - 0.5
    img = X.mix(X.flat(u, PLUME.base), PLUME.dark, X.edge(x, 0.0, 0.01))
    img = X.mix(img, (54, 108, 84), X.edge(0.30 + 0.12 * np.abs(x) - v, 0.0, 0.01) * X.edge(-x, 0.0, 0.01))
    img = X.mix(img, PLUME.light, X.edge(-np.abs(x + 0.28), -0.05, 0.01) * X.band(v, 0.34, 0.86))
    barb = (v * 5.0 - np.abs(x) * 2.4) % 1.0
    img = X.mix(img, PLUME.pen, X.edge(0.10 - barb, 0.0, 0.03) * X.edge(np.abs(x), 0.20, 0.01) * (v > 0.1))
    atlas.put("feather", X.mix(img, PLUME.light, X.edge(0.03 - np.abs(x), 0.0, 0.01)), spec=0.3, detail=0.5)


def _paint_paper(atlas, rng) -> None:
    """Old paper with a red border; an eye in a ring, runes under it, a scorched hem."""
    u, v = K.uv(atlas, "paper")
    img = X.mix(X.flat(u, (232, 214, 164)), (196, 168, 124), X.edge(u + 0.05 * np.sin(v * 13.0), 0.72, 0.01))
    frame = np.minimum(np.minimum(u, 1.0 - u), np.minimum(v, 0.94 - v) * 1.5)
    red, ink = (150, 34, 40), (40, 18, 44)
    img = X.mix(img, red, X.edge(-np.abs(frame - 0.09), -0.018, 0.006))
    x, y = (u - 0.5) * 2.0, (v - 0.29) * 3.0
    r = np.hypot(x, y)
    img = X.mix(img, ink, X.edge(-np.abs(r - 0.60), -0.05, 0.02))
    lid = 0.34 * (1.0 - np.clip(np.abs(x) / 0.52, 0.0, 1.0) ** 1.7)
    img = X.mix(img, ink, X.edge(lid - np.abs(y), 0.0, 0.02))
    glow = X.edge(0.20 - r, 0.0, 0.02)
    img = X.mix(X.mix(img, GREEN, glow), ink, X.edge(0.05 - np.abs(x), 0.0, 0.02) * glow)
    for column in (0.32, 0.68):
        marks = X.runes(rng, u, (v - 0.50) / 0.40, 4, across=column, width=0.05, size=(0.20, 0.62))
        img = X.mix(img, ink, marks * X.band(v, 0.50, 0.90))
    img = X.mix(img, (92, 58, 56), X.edge(v + 0.02 * np.sin(u * 23.0), 0.955, 0.006))
    atlas.put("paper", img, detail=0.5)
    atlas.masks("paper")[..., 1] = glow


# ---- clips ----

_HINGE = Q.normalize(np.cross(BEAK, -CROWN))    # the jaw opens about this axis

# A key of the arm: (time, where the grip shows (u, v, depth), the way of the beak, the way of the crown, the shoulders
# (yaw left, roll clockwise, pitch down), their step). The arm passes the keys without a stop.
STILL = ((0.0, 0.0, 0.0), (0.0, 0.0, 0.0))
READY = ((0.80, -1.10, 13.8), (0.93, 0.20, 0.30), (-0.20, 0.95, 0.22), *STILL)
SHUT = (0.0, 0.0, 0.0)      # a key of the bird: (time, (jaw open, crest raised: degrees, crystal pushed out: inches))


def _sway(t: float) -> K.Pose:
    """A loose wrist in a low, prowling hand; its first frame lies under every clip."""
    prowl = 2.0 * math.pi * t / 2.0 + 0.45 * math.sin(2.0 * math.pi * t / 2.0)      # slow on top, quick below
    wrist = K.pose({"hand_r": Q.chain(Q.ry(1.3 * math.cos(prowl)), Q.rx(1.1 * math.sin(prowl)))})
    return K.add(K.breathe(t, IDLE_SECONDS, lift=0.09, pitch=0.5, yaw=0.3), wrist)


def _through(rig, keys, t: float, sway: float = 0.0) -> K.Pose:
    """The arm on its way through the keys, posed by where the bird looks."""
    row = V.flow([(time, np.concatenate(what)) for time, *what in keys], t)
    turn = Q.turn(BEAK, CROWN, row[3:6], row[6:9])
    body = K.pose({"root": Q.chain(Q.ry(row[9]), Q.rz(row[10]), Q.rx(row[11]))}, {"root": row[12:]})
    return K.add(K.held(rig, K.spot(*row[:3]), Q.rotate(turn, rig.d), Q.rotate(turn, rig.side), body), _sway(sway))


def _bird(keys, t: float) -> K.Pose:
    jaw, crest, out = V.flow(keys, t)
    return K.pose({"jaw": Q.axis_angle(_HINGE, jaw), "crest": Q.axis_angle(_HINGE, -crest)}, {"crystal": BEAK * out})


def _idle_arm(rig, t, _dur) -> K.Pose:
    """Low and loose; now and then the bird cocks its head, quick as birds are."""
    cocked = ((0.80, -1.10, 13.8), (0.90, 0.24, 0.36), (-0.34, 0.92, 0.12), *STILL)
    return _through(rig, [(0.0, *READY), (1.30, *READY), (1.42, *cocked), (2.30, *cocked), (2.44, *READY),
                          (IDLE_SECONDS, *READY)], t, t)


IDLE_BIRD = ((0.0, SHUT), (1.28, SHUT), (1.42, (0.0, 13.0, 0.0)), (1.8, (0.0, 5.0, 0.0)), (2.5, SHUT), (3.05, SHUT),
             (3.13, (13.0, 6.0, 0.0)), (3.20, SHUT), (3.28, (9.0, 5.0, 0.0)), (3.36, SHUT), (IDLE_SECONDS, SHUT))


def _draw_arm(rig, t, dur) -> K.Pose:
    """Swung up from the hip with the beak down, thrown past the hold, and the bird looks round for its prey."""
    return _through(rig, [
        (0.0, (0.90, -1.75, 12.0), (0.40, -0.80, 0.45), (0.70, 0.60, 0.35), (-2.0, -8.0, 6.0), (0.0, 0.0, -0.8)),
        (0.13, (0.84, -1.22, 13.0), (0.80, -0.55, 0.25), (0.45, 0.85, 0.25), (0.0, -3.0, 1.0), (0.0, 0.0, 0.0)),
        (0.25, (0.76, -0.92, 14.0), (0.80, 0.58, 0.15), (-0.60, 0.80, 0.05), (1.0, 2.0, -1.0), (0.1, 0.2, 0.3)),
        (0.36, (0.80, -1.13, 13.7), (0.90, 0.05, 0.42), (-0.05, 0.98, 0.15), (0.0, -0.5, 0.5), (0.0, -0.1, 0.0)),
        (dur, *READY)], t)


DRAW_BIRD = ((0.0, (0.0, -8.0, -0.6)), (0.15, (6.0, -14.0, -0.5)), (0.27, (34.0, 30.0, 0.2)), (0.33, SHUT),
             (0.38, (0.0, 12.0, 0.0)), (K.DEPLOY_SECONDS, SHUT))


def _cast_arm(rig, t, dur) -> K.Pose:
    """The peck: the head goes back for a frame, then the beak strikes round at the mark and is thrown up by the
    hex that leaves it."""
    return _through(rig, [
        (0.0, *READY),
        (0.034, (0.84, -1.05, 13.2), (0.94, 0.40, 0.02), (-0.40, 0.90, 0.10), (-1.0, -1.5, -1.0), (-0.1, 0.1, -0.5)),
        (0.067, (0.44, -0.98, 14.4), (0.36, 0.06, 0.93), (-0.10, 0.99, 0.0), (1.0, 1.5, 0.5), (0.3, 0.0, 0.8)),
        (0.10, (0.42, -1.04, 14.6), (0.35, -0.06, 0.93), (-0.05, 0.99, 0.08), (1.0, 1.5, 0.8), (0.3, 0.0, 0.9)),
        (0.17, (0.66, -0.93, 13.4), (0.66, 0.46, 0.60), (-0.40, 0.88, -0.14), (0.0, -1.0, -0.8), (0.0, 0.2, -0.3)),
        (0.26, (0.80, -1.12, 13.7), (0.93, 0.10, 0.34), (-0.12, 0.97, 0.18), (0.0, 0.4, 0.3), (0.0, -0.05, 0.0)),
        (dur, *READY)], t)


CAST_BIRD = ((0.0, SHUT), (0.034, (8.0, -12.0, -0.5)), (0.067, (36.0, 30.0, 0.5)), (0.10, (38.0, 40.0, 0.35)),
             (0.17, (22.0, 24.0, -0.1)), (0.225, (0.0, 10.0, 0.0)), (0.29, (4.0, 4.0, 0.0)), (0.36, SHUT))


def _recharge_arm(rig, t, dur) -> K.Pose:
    """The bird is taken before the face and swallows the spent crystal, holds up its throat to be stroked, coughs up
    a new one, shakes itself and goes back to its perch."""
    held = ((0.46, -1.12, 14.6), (0.95, 0.10, -0.12), (-0.12, 0.98, 0.10), *STILL)
    throat = ((0.45, -1.14, 14.4), (0.80, 0.56, -0.20), (-0.55, 0.82, 0.10), *STILL)
    keys = [
        (0.0, *READY),
        (0.30, *held),
        (0.42, (0.46, -1.18, 14.4), (0.92, -0.30, -0.10), (0.25, 0.95, 0.10), (0.0, 0.0, 1.0), (0.0, -0.2, 0.0)),
        (0.62, *throat), (1.12, (0.44, -1.10, 14.2), (0.76, 0.62, -0.18), (-0.60, 0.78, 0.10), *STILL),
        (1.24, (0.44, -1.18, 14.0), (0.90, 0.36, -0.10), (-0.36, 0.93, 0.10), (0.0, 0.0, 0.8), (0.0, -0.1, -0.2)),
        (1.33, (0.42, -0.98, 14.8), (0.96, -0.05, 0.10), (0.0, 0.99, 0.10), (0.0, 1.0, -1.0), (0.2, 0.3, 0.4))]
    for k, roll in enumerate((0.42, -0.36, 0.28, -0.18)):       # it shakes itself: the crown to and fro
        keys.append((1.47 + 0.085 * k, (0.45, -1.06, 14.5), (0.95, 0.12, 0.0), (-0.10, 0.95, roll), *STILL))
    keys += [(1.95, (0.76, -0.98, 13.9), (0.90, 0.36, 0.22), (-0.38, 0.90, 0.12), (0.0, 0.5, -0.8), (0.0, 0.15, 0.0)),
             (2.07, (0.80, -1.12, 13.8), (0.93, 0.13, 0.32), (-0.13, 0.96, 0.22), (0.0, 0.0, 0.3), (0.0, -0.05, 0.0)),
             (dur, *READY)]
    return _through(rig, keys, t)


RECHARGE_BIRD = (
    (0.0, SHUT), (0.24, (4.0, -10.0, 0.0)), (0.34, (32.0, 16.0, 0.35)), (0.46, (26.0, -8.0, -2.7)),
    (0.54, (0.0, -14.0, -2.7)), (1.12, (0.0, -14.0, -2.7)), (1.24, (9.0, -16.0, -2.5)), (1.33, (40.0, 40.0, 0.7)),
    (1.44, (20.0, 34.0, -0.15)), (1.52, (0.0, 26.0, 0.0)), (1.60, (8.0, 34.0, 0.0)), (1.68, (0.0, 22.0, 0.0)),
    (1.95, (0.0, 4.0, 0.0)), (RECHARGE_SECONDS, SHUT))
RECHARGE_RAISED = ((0.0, 0.0), (0.38, 0.0), (0.66, 1.0, K.ease_out), (1.27, 1.0), (1.52, 0.0, K.ease_in))
# Where the fingers scratch: inches toward the beak.
RECHARGE_STROKE = ((0.0, 0.1), (0.66, 0.1), (0.78, 1.0), (0.89, 0.1), (1.01, 1.1), (1.12, 0.1), (1.24, 0.8))


def _stroking(rig, p, t: float) -> K.Pose:
    """The finger tips of the left hand under the bird's beak, scratching its throat, then a tap that makes it cough."""
    w = K.track(RECHARGE_RAISED, t)
    if w <= 0.0:
        return p
    ahead = K.track(RECHARGE_STROKE, t)
    world = rig.frame(p)[0]
    aside = Q.chain(Q.conj(world), Q.rz(-34.0 * w), world, p[0]["charm"])
    p = K.set_joints(p, {"charm": aside})       # the hand pushes the talisman out of its way
    point = rig.at(p, "staff", _on_skull(ahead, -0.92 - 0.5 * K.smooth((t - 1.3) / 0.1)))
    out = Q.rotate(world, -CROWN)
    return K.raise_left(p, V.left_on(rig, p, point, out, np.array([-0.62, 0.42, 0.66]), reach=6.3), w)


def _inspect_arm(rig, t, dur) -> K.Pose:
    """The bird turns round to look at the player, cocks its head to one side and the other, snaps at the player's
    nose, and is twirled back to its perch."""
    def stare(roll, beak=(0.62, -0.06, -0.78), at=(0.32, -1.14, 14.6)):
        return at, beak, (roll, 0.98, 0.10), *STILL
    arm = _through(rig, [
        (0.0, *READY),
        (0.15, (0.82, -1.16, 13.6), (0.92, 0.0, 0.40), (0.0, 0.98, 0.10), (0.0, 0.5, 0.8), (0.0, -0.1, 0.0)),
        (0.48, *stare(-0.10)), (0.80, *stare(-0.08)), (0.90, *stare(0.46)), (1.18, *stare(0.44)),
        (1.28, *stare(-0.52)), (1.62, *stare(-0.50)),
        (1.80, *stare(-0.05, (0.60, 0.26, -0.75), (0.36, -1.08, 15.8))),
        (1.89, *stare(0.0, (0.42, -0.22, -0.88), (0.26, -1.16, 12.4))),
        (2.02, *stare(-0.08, (0.62, 0.05, -0.78), (0.31, -1.10, 14.4))),
        (2.45, *stare(-0.12)),
        (3.05, (0.77, -1.04, 13.9), (0.92, 0.30, 0.24), (-0.30, 0.93, 0.18), (0.0, 0.5, -0.6), (0.0, 0.1, 0.0)),
        (3.28, (0.80, -1.12, 13.8), (0.93, 0.15, 0.31), (-0.15, 0.96, 0.22), (0.0, 0.0, 0.2), (0.0, -0.05, 0.0)),
        (dur, *READY)], t)
    return K.add(arm, K.pose({"staff": K.spin(rig, -360.0 * K.smooth((t - 2.42) / 0.62))}))


INSPECT_BIRD = (
    (0.0, SHUT), (0.50, (0.0, 12.0, 0.0)), (0.80, SHUT), (0.92, (0.0, 14.0, 0.0)), (1.18, (0.0, 4.0, 0.0)),
    (1.30, (0.0, 16.0, 0.0)), (1.62, (0.0, 4.0, 0.0)), (1.80, (38.0, -10.0, -0.2)), (1.90, (30.0, 40.0, 0.1)),
    (1.94, SHUT), (2.02, (0.0, 22.0, 0.0)), (2.12, (12.0, 10.0, 0.0)), (2.18, SHUT), (2.8, (0.0, -12.0, 0.0)),
    (3.2, (0.0, 8.0, 0.0)), (3.6, SHUT))


def _loose(rig, arm, t: float, dur: float) -> K.Pose:
    """The talisman swings behind the wand, its paper behind the cord, and flutters."""
    loop = arm is _idle_arm
    fade = 0.0 if loop else K.smooth((t - 0.7 * dur) / (0.3 * dur))
    world, rot = rig.frame(arm(rig, t, dur))[0], {}
    for joint, seconds, gain, period in (("charm", 0.5, 0.30, 2.0), ("charm_end", 0.65, 0.42, 0.8)):
        def drag(clip, x, length, loops):
            far = gain * K.lag(rig, clip, "charm", x, length, seconds, loops)
            size = float(np.linalg.norm(far))
            flutter = np.array([0.07 * K.wave(x, period), 0.0, 0.10 * K.wave(x, period, 0.3)])
            return far * (1.1 * math.tanh(size / 1.1) / max(size, 1e-6)) + flutter
        way = DOWN + drag(_idle_arm, 0.0, IDLE_SECONDS, True) * fade + drag(arm, t, dur, loop) * (1.0 - fade)
        turned = Q.chain(Q.between(Q.rotate(world, DOWN), Q.normalize(way)), world)
        rot[joint] = Q.chain(Q.conj(world), turned)
        world = turned
    return K.pose(rot)


def _clip(arm, bird, left=None):
    """A clip of the arm with the bird's jaw, crest and crystal, the talisman and the left hand."""
    def clip(rig, t, dur):
        body = K.merge(arm(rig, t, dur), _bird(bird, t), _loose(rig, arm, t, dur))
        return left(rig, body, t) if left else body
    return clip


ANIMS = K.clips(
    idle=(IDLE_SECONDS, _clip(_idle_arm, IDLE_BIRD)), draw=_clip(_draw_arm, DRAW_BIRD),
    cast=(0.36, _clip(_cast_arm, CAST_BIRD)),
    recharge=(RECHARGE_SECONDS, _clip(_recharge_arm, RECHARGE_BIRD, _stroking)),
    inspect=(3.6, _clip(_inspect_arm, INSPECT_BIRD)))
EVENTS = [("cast", 2, "cast_release")]
