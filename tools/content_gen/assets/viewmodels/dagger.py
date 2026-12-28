"""Dagger: a wicked, recurved athame of night-blue steel with runes that glow in its fuller, golden wings for a guard
and in the guard a living eye, which looks about; a crimson ribbon is tied under it and a ring closes the hilt."""

import math

import numpy as np

from .. import models as M, quat as Q
from ..mesh import spline
from . import kit as K, paint as X

NAME = "v_dagger"
CAST_INTERVAL = 0.4        # seconds between casts (content/defs/items.gdf)
ALT_INTERVAL = 1.0         # seconds between alt casts
RECHARGE_SECONDS = None    # the item has no charges: no recharge clip
IDLE_SECONDS = 4.0
WORLD_AXES = (K.WAND_AXES[0], (0.0, -1.0, 0.0))     # the edge down, the flat to the side
WORLD_SCALE = 1.15

# Distances along the grip axis from the grip point G (inches).
GUARD_AT = 3.30             # the middle of the guard, where the eye sits
BLADE_AT = 3.85             # the blade leaves the guard
KNOT_AT = 2.75              # the ribbon's knot on the collar
EYE_DEEP = 1.3              # the iris turns about a point this far under it, so that it slides between the lids

_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))
_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)
FLOW = Q.normalize((0.80, -1.0, -0.10))    # the way the ribbon hangs: down, and with the wind
_KNOT = _G + _D * KNOT_AT - _SIDE * 0.75
_EYE = _G + _D * GUARD_AT + _UP * 0.60
JOINTS = [("eye", "staff", tuple(_EYE - _UP * EYE_DEEP)),
          ("ribbon", "staff", tuple(_KNOT)), ("ribbon_end", "ribbon", tuple(_KNOT + FLOW * 1.8))]

RECTS = {
    "blade": (384, 64, 128, 448),   # the blade from above, tip at the top
    "feather": (0, 512, 64, 128),   # a feather of the guard, its tip at the top
    "eye": (64, 512, 64, 64),       # u round the pupil, v from it to the lids
    "lids": (64, 576, 64, 64),      # the golden lids from above
    "white": (192, 512, 64, 32),    # the eye between them
    "ribbon": (128, 512, 64, 128),  # the ribbon, its knot at the top
}

STEEL = X.Tone((66, 62, 104), dark=(42, 36, 74), light=(120, 118, 172), pen=(20, 14, 36))
SILVER = X.Tone((206, 210, 236), dark=(140, 142, 190), light=(250, 250, 255), pen=(54, 46, 86))
GOLD = X.Tone((232, 176, 88), dark=(170, 104, 58), light=(255, 234, 164), pen=(84, 38, 30))
CRIMSON = X.Tone((196, 34, 56), dark=(128, 18, 52), light=(246, 92, 92), pen=(64, 8, 30))
GLOW, HOT = (255, 60, 84), (255, 222, 206)

PALETTE = {
    "wrap": X.Tone((112, 26, 44)), "metal": STEEL, "trim": GOLD, "crystal": X.Gem((150, 12, 44), GLOW, HOT),
    "sleeve": X.Tone((58, 44, 66)), "glove": X.Tone((70, 58, 78), light=(120, 104, 128)),
    "glove_trim": X.Tone((168, 28, 48)), "glove_metal": GOLD, "glove_gem": X.Gem((150, 12, 44), GLOW, HOT),
    "stitch": (232, 176, 120), "ink": (30, 14, 34), "ink_glow": (126, 40, 84),
}

# The blade's outline in inches: x to the screen's right, y from the guard; curves that meet in sharp corners.
TIP = (1.70, 8.9)
_BELLY = ([(-0.50, 0.50), (-1.36, 0.42)],
          [(-1.36, 0.42), (-0.98, 1.15), (-0.90, 2.1), (-1.06, 3.3), (-1.16, 4.5), (-0.96, 5.75), (-0.36, 7.0),
           (0.52, 8.05), TIP])
_SPINE = ([TIP, (1.04, 7.6), (0.66, 6.4), (0.52, 5.3)], [(0.52, 5.3), (1.48, 5.85)],
          [(1.48, 5.85), (1.10, 4.8), (0.70, 4.05), (0.54, 3.0), (0.56, 1.9), (0.46, 0.8), (0.46, -0.5)])
_MIDDLE = ((0.0, 0.0), (0.0, 1.2), (-0.16, 2.4), (-0.24, 3.6), (-0.20, 4.8), (0.0, 5.9), (0.42, 7.1), (0.95, 8.0))


IRIS_R = 0.50


def _outline(steps: int = 3) -> np.ndarray:
    """The blade's outline, clockwise from the left end of its root."""
    out = [(-0.46, -0.5)]
    for run in (*_BELLY, *_SPINE):
        curve = spline(run, steps if len(run) > 2 else 1)
        out += [tuple(p) for p in curve[:-1]]
    return np.array(out + [_SPINE[-1][-1]])


def _blade(s) -> None:
    """The forged blade, and the golden sleeve that holds its root."""
    s.plate(_outline(), 0.36, "blade", s.at(BLADE_AT), s.rig.side, s.rig.d, bevel=0.24)
    s.plate(K.mirrored([(0.0, -0.3), (0.66, -0.3), (0.62, 0.30), (0.30, 0.42), (0.0, 0.92)]), 0.52, "lids",
            s.at(BLADE_AT), s.rig.side, s.rig.d, bevel=0.10, upto=1)


def _wing(s, sgn: float) -> None:
    """One wing of the guard: four long feathers, short ones over their roots, an arm that ends in a claw."""
    d, up, side = s.rig.d, s.rig.up, s.rig.side * sgn
    root = s.at(GUARD_AT - 0.05) + side * 0.45
    long_ones = ((50.0, 3.0, 0.42), (70.0, 2.6, 0.40), (90.0, 2.1, 0.36), (110.0, 1.5, 0.30))
    for k, (angle, length, wide) in enumerate(long_ones):
        a = math.radians(angle)
        way, bend = d * math.cos(a) + side * math.sin(a), d * math.sin(a) - side * math.cos(a)
        lift = up * (0.10 - 0.09 * k)
        path = [root + way * (length * t) + bend * (0.55 * t * t) + up * (0.45 * t * t) + lift
                for t in (0.0, 0.35, 0.72, 1.0)]
        s.blade(path, [0.5 * wide, wide, 0.86 * wide, 0.0], 0.16, "feather", face=up, v=(1.0, 0.0))
    for k, (angle, length) in enumerate(((58.0, 1.6), (82.0, 1.3), (106.0, 1.0))):
        a = math.radians(angle)
        way, bend = d * math.cos(a) + side * math.sin(a), d * math.sin(a) - side * math.cos(a)
        path = [root + way * (length * t) + bend * (0.25 * t * t) + up * (0.26 - 0.05 * k + 0.12 * t)
                for t in (0.0, 0.5, 1.0)]
        s.blade(path, [0.20, 0.30, 0.0], 0.14, "feather", face=up, v=(1.0, 0.0), upto=1)
    arm = [s.at(GUARD_AT + 0.1) + side * 0.35 + up * 0.1, root + d * 0.75 + side * 0.55 + up * 0.2,
           root + d * 1.75 + side * 0.95 + up * 0.35, root + d * 2.75 + side * 0.75 + up * 0.55]
    s.sweep(arm, [0.30, 0.24, 0.17, 0.0], "trim", "staff", sides=7, up=up)
    s.lathe([(0.0, 0.30), (0.12, 0.30), (0.16, 0.20)], "trim", base=arm[1] + up * 0.16, axis=up, sides=14, upto=0)
    s.cut(arm[1] + up * 0.32, up, 0.21, 0.36, "crystal", upto=0)


def _lids(wide: float, high: float) -> list:
    """An almond outline round the eye, pointed at both sides, the upper lid heavier than the lower."""
    xs = np.linspace(-1.0, 1.0, 11)
    return [(wide * x, -0.80 * high * (1.0 - abs(x) ** 2.2)) for x in xs] + \
           [(wide * x, high * (1.0 - abs(x) ** 1.8)) for x in xs[-2:0:-1]]


def _guard(s) -> None:
    """The collar, the wings and between two golden lids the eye."""
    s.lathe([(2.45, 0.60), (2.55, 0.72), (2.75, 0.74), (2.9, 0.66), (3.3, 0.70), (3.8, 0.60), (4.1, 0.40), (4.25, 0.0)],
            "trim", sides=22)
    for sgn in (1.0, -1.0):
        _wing(s, sgn)
    centre, up = _EYE, s.rig.up
    s.lathe([(-0.6, 0.62), (-0.1, 0.60), (0.0, 0.40)], "trim", base=centre, axis=up, sides=22)
    s.plate(_lids(1.45, 0.92), 0.26, "lids", centre + up * 0.10, s.rig.side, s.rig.d, bevel=0.09, edge="trim",
            hole=_lids(0.94, 0.62))
    s.plate(_lids(1.08, 0.74), 0.20, "white", centre + up * 0.04, s.rig.side, s.rig.d, bevel=0.10)
    s.lathe([(0.06, IRIS_R), (0.16, 0.92 * IRIS_R), (0.25, 0.70 * IRIS_R), (0.31, 0.38 * IRIS_R), (0.33, 0.0)], "eye",
            "eye", base=centre, axis=up, sides=24, v=(1.0, 0.0))


def _hilt(s) -> None:
    """The bound grip, a collar and the ring that closes it, a spike below."""
    s.wrap(-2.7, 2.5, 0.60)
    s.lathe([(-3.35, 0.30), (-3.1, 0.58), (-2.85, 0.74), (-2.65, 0.70), (-2.5, 0.58)], "trim", sides=20)
    s.torus(s.at(-4.05), s.rig.up, 0.78, (0.20, 0.17), "trim", sides=8, steps=28)
    s.blade([s.at(-4.7), s.at(-5.1), s.at(-5.9)], [0.22, 0.30, 0.0], 0.24, "trim")


def _ribbon(s) -> None:
    """A knot on the collar and two tails that hang from it."""
    knot, fore = _KNOT, np.array([0.0, 0.0, 1.0])
    s.torus(s.at(KNOT_AT), s.rig.d, 0.84, (0.10, 0.18), "ribbon", steps=24, sides=5)
    s.ball(knot, 0.26, "ribbon", "staff", sides=8)
    for turn, z, length, wide in ((4.0, -0.3, 4.4, 0.40), (-16.0, 0.3, 3.5, 0.34)):
        way = Q.rotate(Q.rz(turn), FLOW)

        def skin(p, low=length):
            return ("ribbon_end", "ribbon", float(np.clip((np.linalg.norm(p - knot) - 1.0) / (0.40 * low), 0.0, 1.0)))
        rows, across = [], np.cross(way, fore)
        for i in range(7):
            t = i / 6
            mid = knot + way * (length * t) + np.array([0.0, 0.20 * math.sin(6.0 * t + turn), z * t])
            half = wide * (0.35 + 0.65 * min(1.0, 3.0 * t))
            notch = 0.5 * (t == 1.0)
            rows.append((t, [mid - across * half, mid - way * notch + fore * -0.12, mid + across * half]))
        s.grid(rows, "ribbon", skin, outward=knot + fore * 60.0, back_rect="ribbon")


def build(s):
    """The athame in the fist; returns the blade tip's offset from the grip."""
    _hilt(s)
    _ribbon(s)
    _guard(s)
    _blade(s)
    return s.rig.d * (BLADE_AT + TIP[1]) + s.rig.side * TIP[0]


# ---- paint ----

def paint(atlas, rng) -> None:
    """The blade with its runes, the feathers, the eye and the ribbon."""
    _paint_blade(atlas, rng)
    _paint_feather(atlas)
    _paint_eye(atlas)
    u, v = K.uv(atlas, "lids")
    img = X.mix(X.flat(u, GOLD.base), GOLD.dark, X.edge(v, 0.52, 0.01))
    atlas.put("lids", X.mix(img, GOLD.light, X.edge(-np.abs(v - 0.24 - 0.3 * np.abs(u - 0.5)), -0.05, 0.01)), spec=0.5,
              detail=0.5)
    u, v = K.uv(atlas, "white")
    vein = np.abs(np.sin(u * 26.0 + 5.0 * np.sin(v * 9.0)) * np.abs(u - 0.5)) < 0.03
    atlas.put("white", X.mix(X.mix(X.flat(u, (120, 10, 40)), (70, 4, 32), v < 0.42), (176, 24, 52), vein), illum=0.6,
              detail=0.5)
    u, v = K.uv(atlas, "ribbon")
    img = X.mix(X.flat(u, CRIMSON.base), CRIMSON.dark, X.edge(u + 0.10 * np.sin(v * 14.0), 0.60, 0.01))
    img = X.mix(img, CRIMSON.light, X.edge(-np.abs(u - 0.24 - 0.05 * np.sin(v * 14.0)), -0.05, 0.01))
    img = X.mix(img, GOLD.base, X.edge(np.abs(u - 0.5), 0.42, 0.01))
    atlas.put("ribbon", X.mix(img, GOLD.base, X.edge(-np.abs(v - 0.90), -0.02, 0.004)), detail=0.5)


def _paint_blade(atlas, rng) -> None:
    """Night-blue steel, a bright ground edge along the belly, a fuller full of glowing runes, hard glints."""
    u, v = K.uv(atlas, "blade")
    outline = _outline(8)
    lo, hi = outline.min(axis=0), outline.max(axis=0)
    x, y = lo[0] + u * (hi[0] - lo[0]), hi[1] - v * (hi[1] - lo[1])
    curve = spline(_MIDDLE, 8)
    middle = np.interp(y, curve[:, 1], curve[:, 0])
    depth = X.depth(x, y, outline)
    img = X.mix(X.flat(u, STEEL.base), STEEL.dark, X.edge(x - middle, 0.0, 0.01))
    slash = (y + 1.3 * x) % 4.6
    img = X.mix(img, STEEL.light, X.band(slash, 0.4, 1.1) * (x < middle) + X.band(slash, 1.3, 1.5) * (x < middle))
    ground = 0.40 + 0.05 * np.sin(y * 5.0)
    belly = (x < middle).astype(np.float32)
    rim = np.where(belly > 0.0, ground, 0.17)
    img = X.mix(img, STEEL.pen, X.edge(rim + 0.05 - depth, 0.0, 0.01))
    img = X.mix(img, SILVER.base, X.edge(rim - depth, 0.0, 0.01))
    img = X.mix(img, SILVER.light, X.edge(0.5 * rim - depth, 0.0, 0.01) * belly)
    along = (y - 0.5) / 6.4
    end = np.clip((along - 0.80) / 0.20, 0.0, 1.0)
    half = 0.25 * np.sqrt(1.0 - end ** 2) * (along > 0.0) * (along < 1.0)
    fuller = X.edge(half - np.abs(x - middle), 0.0, 0.01)
    img = X.mix(img, STEEL.pen, X.edge(half + 0.06 * (half > 0.0) - np.abs(x - middle), 0.0, 0.01))
    img = X.mix(img, (92, 10, 44), fuller)
    pitch = (along * 5.0) % 1.0
    dots = X.edge(0.10 - np.abs(x - middle) - 1.28 * np.abs(((pitch + 0.5) % 1.0) - 0.5), 0.0, 0.01)
    letters = X.runes(rng, 0.5 + (x - middle) / 0.62, 1.0 - along, 5, width=0.11, size=(0.56, 0.56))
    rune = np.maximum(dots, letters) * fuller
    line = X.edge(0.022 - np.abs(np.abs(x - middle) - half + 0.045), 0.0, 0.008) * fuller
    glow = np.maximum(rune, line)
    img = X.mix(X.mix(img, GLOW, line), (255, 120, 120), rune)
    atlas.put("blade", img, spec=0.5, detail=0.5)
    masks = atlas.masks("blade")
    masks[..., 0] = 0.5 * (1.0 - fuller)
    masks[..., 1] = np.maximum(glow, 0.45 * fuller)


def _paint_feather(atlas) -> None:
    """A golden feather: one half in shadow, a quill, the slits between its barbs."""
    u, v = K.uv(atlas, "feather")
    x = u - 0.5
    img = X.mix(X.flat(u, GOLD.base), GOLD.dark, X.edge(x, 0.0, 0.01))
    img = X.mix(img, GOLD.light, X.edge(-np.abs(x + 0.30), -0.06, 0.01) * (v < 0.72))
    barb = (v * 6.0 - np.abs(x) * 2.6) % 1.0
    slits = X.edge(0.10 - barb, 0.0, 0.03) * X.edge(np.abs(x), 0.16 + 0.10 * np.sin(v * 40.0), 0.01) * (v > 0.08)
    img = X.mix(img, GOLD.pen, slits)
    img = X.mix(img, GOLD.pen, X.edge(0.055 - np.abs(x), 0.0, 0.01))
    atlas.put("feather", X.mix(img, GOLD.light, X.edge(0.022 - np.abs(x + 0.01), 0.0, 0.006)), spec=0.5, detail=0.5)


def _paint_eye(atlas) -> None:
    """The eye: a crimson iris with a slit pupil along the blade, a dark ring and a glint."""
    u, v = K.uv(atlas, "eye")
    r = np.interp(v, (0.0, 0.074, 0.296, 0.63, 1.0), (0.0, 0.38, 0.70, 0.92, 1.0))   # as the lathe in _guard
    x, y = -r * np.sin(2.0 * math.pi * u), r * np.cos(2.0 * math.pi * u)
    img = X.flat(u, (255, 196, 92))
    ray = np.abs(((u * 18.0) % 1.0) - 0.5) * 2.0
    img = X.mix(img, GLOW, X.edge(r, 0.34 + 0.18 * ray, 0.02))
    img = X.mix(img, (130, 8, 44), X.edge(r, 0.82, 0.02))
    pupil = X.edge(0.15 * (1.0 - np.clip(np.abs(y) / 0.72, 0.0, 1.0) ** 1.5) - np.abs(x), 0.0, 0.02)
    img = X.mix(img, (36, 4, 24), pupil)
    glint = np.hypot(x + 0.28, y - 0.22) < 0.11
    atlas.put("eye", X.mix(img, (255, 255, 255), glint), illum=1.0, detail=0.5)


# ---- clips ----

def _ready(rig) -> K.Pose:
    """Knife up at the right, its flat to the eye, the point leaning in."""
    return K.held(rig, K.spot(0.70, -0.97, 15.2), (0.12, 0.62, 0.78), (-1.0, 0.16, 0.10))


def _idle_arm(rig, t, dur) -> K.Pose:
    """The ready hold: a quick breath, the wrist rolls the knife a few degrees and never quite stops."""
    roll = K.pose({"staff": K.spin(rig, 3.0 * K.wave(t, dur / 2.0) + 1.5 * K.wave(t, dur / 4.0, 0.3)),
                   "hand_r": Q.chain(Q.rx(1.0 * K.wave(t, dur, 0.3)), Q.rz(1.6 * K.wave(t, dur / 2.0, 0.6)))})
    return K.add(K.add(_ready(rig), K.breathe(t, dur, lift=0.09, pitch=0.5, yaw=0.35)), roll)


def _home(rig) -> K.Pose:
    return _idle_arm(rig, 0.0, IDLE_SECONDS)


def _on_home(rig, rot=None, move=None) -> K.Pose:
    """Rotations and offsets layered on idle's first frame."""
    return K.add(_home(rig), K.pose(rot, move))


def _body(yaw: float = 0.0, roll: float = 0.0, pitch: float = 0.0, step=(0.0, 0.0, 0.0)) -> K.Pose:
    """The shoulders behind a blow: yaw left +, roll clockwise +, pitch down +, and a step."""
    return K.pose({"root": Q.chain(Q.ry(yaw), Q.rz(roll), Q.rx(pitch))}, {"root": step})


def _draw_arm(rig, t, dur) -> K.Pose:
    """Up from the hip while the knife whirls once and a half round the hand, caught point up with a snap."""
    low = K.add(_home(rig), _body(-3.0, -10.0, 14.0, (-0.6, -2.6, -1.0)))
    rise = K.add(_home(rig), _body(2.0, 5.0, -3.0, (1.1, 0.8, 1.4)))
    snap = _on_home(rig, {"hand_r": Q.chain(Q.rx(-7.0), Q.rz(-5.0))}, {"root": (0.1, 0.35, 0.3)})
    settle = _on_home(rig, {"hand_r": Q.chain(Q.rx(3.0), Q.rz(2.0))}, {"root": (0.0, -0.15, 0.0)})
    arm = K.keyframed([(0.0, low), (0.2, rise, K.ease_out), (0.3, snap, K.ease_in), (0.4, settle),
                       (dur, _home(rig))], t)
    return K.add(arm, _whirl(rig, arm, 480.0 * (1.0 - K.smooth((t + 0.04) / 0.33))))


def _whirl(rig, arm, degrees: float, flight=(0.0, 0.0, 0.0), about: float = 0.0) -> K.Pose:
    """The knife turned by `degrees` in the plane of the screen about its point `about` along the grip, and moved by
    `flight` out of the fist that `arm` holds up."""
    to_hand = Q.conj(rig.frame(arm, "hand_r")[0])
    turn = Q.axis_angle(Q.rotate(to_hand, (0.0, 0.0, 1.0)), degrees)
    middle = rig.d * about
    return K.pose({"staff": turn}, {"staff": tuple(middle - Q.rotate(turn, middle) + Q.rotate(to_hand, flight))})


def _cast_arm(rig, t, dur) -> K.Pose:
    """The slash: a frame of wind-up at the shoulder, two of a flat arc across the lower middle, the wrist turns over
    and the knife comes home from below."""
    cocked = K.held(rig, K.spot(0.70, -0.72, 13.6), (-0.30, 0.84, 0.42), (-0.9, -0.4, 0.2),
                    _body(-2.0, -2.0, -1.0, (-0.2, 0.2, -0.3)))
    cut = K.held(rig, K.spot(0.44, -0.62, 15.4), (0.36, 0.52, 0.78), (-0.9, 0.45, 0.1),
                 _body(1.0, 1.0, 0.0, (0.2, 0.0, 0.6)))
    past = K.held(rig, K.spot(0.20, -0.74, 15.0), (0.88, 0.16, 0.44), (-0.2, 0.95, 0.1),
                  _body(3.0, 2.0, 0.0, (0.4, 0.0, 0.7)))
    wide = K.held(rig, K.spot(0.10, -0.86, 14.6), (0.92, -0.14, 0.34), (0.1, 0.95, 0.0),
                  _body(4.0, 3.0, 0.5, (0.5, -0.1, 0.6)))
    under = K.held(rig, K.spot(0.50, -1.16, 14.0), (0.55, 0.42, 0.72), (-0.7, 0.6, 0.1),
                   _body(1.0, 1.0, 1.0, (0.0, -0.2, 0.0)))
    over = _on_home(rig, {"hand_r": Q.chain(Q.rx(-4.0), Q.rz(-5.0))}, {"root": (-0.1, 0.25, 0.0)})
    return K.keyframed([(0.0, _home(rig)), (0.033, cocked, K.ease_out), (0.067, cut, K.ease_in), (0.1, past, K.linear),
                        (0.135, wide, K.ease_out), (0.24, under, K.smooth), (0.33, over, K.ease_out),
                        (dur, _home(rig))], t)


def _stab_arm(rig, t, dur) -> K.Pose:
    """The stab: back to the hip with the point on the mark, the whole arm behind the thrust, a twist, torn free."""
    def at(u, v, depth, mark, spine, body):
        """The grip at a place of the screen, the point toward another."""
        grip = K.spot(u, v, depth)
        return K.held(rig, grip, K.spot(*mark) - grip, spine, body)
    hip = at(0.68, -1.04, 10.8, (0.10, -0.10, 40.0), (-1.0, 0.3, 0.0), _body(-5.0, -4.0, 0.0, (-0.4, 0.1, -0.8)))
    thrust = at(0.44, -0.84, 15.4, (0.10, -0.12, 27.0), (-1.0, 0.2, 0.0), _body(1.0, 2.0, 0.0, (0.1, 0.1, 1.0)))
    lunge = at(0.40, -0.80, 16.4, (0.06, -0.08, 28.0), (-1.0, 0.0, 0.0), _body(1.5, 2.0, 0.0, (0.1, 0.1, 1.3)))
    twist = at(0.42, -0.84, 16.0, (0.08, -0.12, 28.0), (-0.1, 1.0, 0.0), _body(1.5, 4.0, 0.0, (0.1, 0.0, 1.2)))
    torn = K.held(rig, K.spot(0.74, -1.06, 11.8), (0.02, 0.36, 0.93), (-0.5, 0.9, 0.0),
                  _body(-3.0, -5.0, 2.0, (-0.3, -0.4, -1.0)))
    over = _on_home(rig, {"hand_r": Q.chain(Q.rx(-5.0), Q.rz(4.0))}, {"root": (0.0, 0.3, 0.2)})
    return K.keyframed([(0.0, _home(rig)), (0.14, hip, K.ease_out), (0.21, thrust, K.ease_in),
                        (0.25, lunge, K.ease_out), (0.34, twist), (0.43, torn, K.ease_in), (0.54, over, K.ease_out),
                        (dur, _home(rig))], t)


def _inspect_arm(rig, t, dur) -> K.Pose:
    """Raised to the face so that the eye and the player look at each other, laid across the view to read the runes,
    tossed end over end, caught."""
    face = K.held(rig, K.spot(0.26, -1.04, 16.6), (-0.10, 0.97, 0.12), (-1.0, -0.05, 0.25))
    nearer = K.held(rig, K.spot(0.22, -1.02, 14.8), (-0.03, 0.99, 0.02), (-1.0, 0.0, -0.12))
    across = K.held(rig, K.spot(0.44, -0.62, 14.0), (0.93, 0.30, 0.18), (-0.3, 0.95, -0.10))
    tilt = K.held(rig, K.spot(0.42, -0.58, 13.4), (0.92, 0.34, 0.20), (-0.3, 0.80, -0.55))
    ready = K.held(rig, K.spot(0.44, -0.72, 14.6), (0.40, 0.75, 0.52), (-0.8, 0.55, 0.0))
    dip = K.add(ready, _body(0.0, 0.0, 3.0, (0.0, -0.9, 0.0)))
    throw = K.add(ready, _body(0.0, 0.0, -3.0, (0.0, 1.0, 0.2)))
    give = K.add(ready, _body(0.0, 0.0, 3.5, (0.0, -1.1, 0.0)))
    over = _on_home(rig, {"hand_r": Q.chain(Q.rx(-4.0), Q.rz(3.0))}, {"root": (0.0, 0.25, 0.0)})
    arm = K.keyframed([(0.0, _home(rig)), (0.42, face, K.ease_out), (0.95, nearer), (1.25, across, K.back_out),
                       (1.8, tilt), (2.1, ready), (2.24, dip, K.ease_out), (2.36, throw, K.ease_in), (2.84, throw),
                       (2.93, give, K.ease_out), (3.25, over), (dur, _home(rig))], t)
    s = K.linear((t - 2.36) / 0.48)
    if not 0.0 < s < 1.0:
        return arm
    rise = 4.0 * s * (1.0 - s)
    return K.add(arm, _whirl(rig, arm, -720.0 * s, (0.6 * rise, 4.8 * rise, 1.6 * rise), 3.0))


# ---- the loose parts: the ribbon trails behind the knife, the eye looks about ----

def _ribbon_pose(rig, arm, t: float, dur: float) -> K.Pose:
    """Both halves of the ribbon hang with the wind and lag behind the hand, the lower one longer."""
    loop = arm is _idle_arm
    fade = 0.0 if loop else K.smooth((t - 0.7 * dur) / (0.3 * dur))
    world, rot = rig.frame(arm(rig, t, dur))[0], {}
    for joint, seconds, gain, period, phase in (("ribbon", 0.36, 0.30, 1.0, 0.0), ("ribbon_end", 0.5, 0.42, 0.8, 0.3)):
        def drift(x):
            return np.array([0.10 * K.wave(x, period, phase), 0.12 * K.wave(x, period * 2.0, phase), 0.0])
        rest = gain * K.lag(rig, _idle_arm, "ribbon", 0.0, IDLE_SECONDS, seconds, True) + drift(0.0)
        way = FLOW + rest * fade + (1.0 - fade) * (gain * K.lag(rig, arm, "ribbon", t, dur, seconds, loop) + drift(t))
        turned = Q.chain(Q.between(Q.rotate(world, FLOW), Q.normalize(way)), world)
        rot[joint] = Q.chain(Q.conj(world), turned)
        world = turned
    return K.pose(rot)


# Where the eye looks, as (seconds, right, up) in degrees off the middle: it darts and holds.
STEADY = (0.0, 0.0, 0.0)
IDLE_LOOK = (STEADY, (1.10, 0.0, 0.0), (1.16, -15.0, 3.0), (1.9, -15.0, 3.0), (1.96, 11.0, 4.0), (2.35, 11.0, 4.0),
             (2.41, 16.0, -1.0), (3.1, 16.0, -1.0), (3.18, 0.0, 0.0))
INSPECT_LOOK = (STEADY, (0.40, 0.0, 0.0), (0.46, -15.0, 0.0), (0.60, -15.0, 0.0), (0.66, 13.0, 2.0), (0.80, 13.0, 2.0),
                (0.86, 0.0, -3.0), (1.15, 0.0, -3.0), (1.21, -12.0, 5.0), (1.60, -12.0, 5.0), (1.66, 14.0, 0.0),
                (2.2, 14.0, 0.0), (2.4, 0.0, 0.0))


def _look(rig, keys, t: float) -> K.Pose:
    right, up = (K.track([(key[0], key[i]) for key in keys], t, K.ease_out) for i in (1, 2))
    return K.pose({"eye": Q.chain(Q.axis_angle(rig.d, -right), Q.axis_angle(rig.side, up))})


def _clip(arm, look):
    """A clip of the arm with its ribbon and its eye."""
    def clip(rig, t, dur):
        return K.merge(arm(rig, t, dur), _ribbon_pose(rig, arm, t, dur), _look(rig, look, t))
    return clip


ANIMS = K.clips(
    idle=(IDLE_SECONDS, _clip(_idle_arm, IDLE_LOOK)), draw=_clip(_draw_arm, (STEADY,)),
    cast=(0.4, _clip(_cast_arm, (STEADY, (0.05, -15.0, 3.0), (0.14, -15.0, 3.0), (0.3, 0.0, 0.0)))),
    cast_alt=(0.62, _clip(_stab_arm, (STEADY, (0.12, 0.0, 6.0), (0.4, 0.0, 6.0), (0.5, 0.0, 0.0)))),
    inspect=(3.5, _clip(_inspect_arm, INSPECT_LOOK)))
EVENTS = [("cast", 2, "cast_release"), ("cast_alt", 7, "cast_release")]
