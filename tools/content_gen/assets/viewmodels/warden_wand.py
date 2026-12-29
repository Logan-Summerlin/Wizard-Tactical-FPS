"""Warden Wand, the Lantern Wardens' sidearm: pale ash that bends into a sleeping silver moon, and from the moon's horn
hangs a lantern with a star for a flame. It is held like a baton and flicked like a fishing rod: the lantern flies ahead
and swings home; the moon opens an eye for every shot."""

import math

import numpy as np

from .. import models as M, quat as Q
from ..mesh import spline
from . import kit as K, motion as V, paint as X

NAME = "v_warden_wand"
CAST_INTERVAL = 0.43        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.2      # length the recharge clip is authored at
LEFT_HAND = True
IDLE_SECONDS = 4.0

_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))
_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)

# The moon's plane: the way its face looks (to the player), its right and its top.
FACE = Q.normalize(_UP * 0.80 - _D * 0.58)
RIGHT = _SIDE
TOP = Q.normalize(_D - FACE * float(_D @ FACE))
NECK = 7.0                  # inches from the grip to where the shaft meets the moon
MOON_R = 2.15               # the outer radius of the moon
BITE_R, BITE_AT = 1.72, 0.80  # the circle bitten out of it and how far its middle lies toward the mouth
BACK = -30.0                # degrees from RIGHT toward TOP: the way of the moon's back; its mouth is opposite
FOOT = -78.0                # where the shaft holds it
_a = math.radians(FOOT)
_MOON = _G + _D * NECK + _UP * 0.12 - (RIGHT * math.cos(_a) + TOP * math.sin(_a)) * (MOON_R + 0.12)

_UPRIGHT = Q.turn(-RIGHT, TOP, K.WAND_AXES[0], K.WAND_AXES[1])  # others see the moon stand up and look ahead
WORLD_AXES = (Q.rotate(_UPRIGHT, _D), Q.rotate(_UPRIGHT, _UP))


def _on_moon(x: float, y: float, out: float = 0.0) -> np.ndarray:
    """A bind-space point of the moon's plane: inches to the right and up from its middle, `out` toward the player."""
    return _MOON + RIGHT * x + TOP * y + FACE * out


def _round_moon(degrees: float, r: float, out: float = 0.0) -> np.ndarray:
    """The same by the angle from the moon's back (+ toward the upper horn) and the distance from its middle."""
    a = math.radians(BACK + degrees)
    return _on_moon(r * math.cos(a), r * math.sin(a), out)


HOOK_AT = 121.0             # the lantern hangs here, near the end of the upper horn
_HOOK = _round_moon(HOOK_AT, 1.98)
HANG = Q.normalize(-TOP - RIGHT * 0.06)     # the lantern's axis in the bind pose, from the hook down
_LIGHT = _HOOK + HANG * 1.48
EYE_AT = (9.0, 1.49)        # the eye on the moon: degrees from the back, inches from the middle
_EYE = _round_moon(*EYE_AT)
JOINTS = [("lantern", "staff", tuple(_HOOK)), ("cage", "lantern", tuple(_LIGHT)), ("light", "lantern", tuple(_LIGHT)),
          ("eye", "staff", tuple(_EYE))]

RECTS = {
    "moon": (0, 512, 320, 320),     # the moon from the front
    "eye": (320, 512, 96, 96),      # its eye when open
    "star": (320, 608, 64, 64),     # the star in the lantern, a facet from the middle to a point
}

SILVER = X.Tone((218, 226, 246), dark=(158, 170, 216), light=(252, 253, 255), pen=(48, 56, 108))
ASH = X.Tone((234, 220, 194), dark=(186, 162, 148), light=(255, 250, 232), pen=(104, 78, 76))
MOONLIGHT = X.Tone((240, 242, 252), dark=(188, 198, 236), light=(255, 255, 255), pen=(48, 56, 108))
SKY = X.Tone((96, 156, 226), dark=(60, 106, 184), light=(170, 214, 252), pen=(26, 48, 108))
WARM, HOT, DEEP = (255, 208, 92), (255, 250, 214), (242, 150, 50)

PALETTE = {
    "wood": ASH, "wrap": SKY, "metal": SILVER, "trim": X.Tone((240, 204, 120), pen=(110, 70, 44)),
    "crystal": X.Gem(DEEP, WARM, HOT),
    "sleeve": X.Tone((226, 230, 242), dark=(168, 178, 214)),
    "glove": X.Tone((226, 220, 222), dark=(170, 164, 196), pen=(84, 80, 124)),
    "glove_trim": SKY, "glove_metal": SILVER, "glove_gem": X.Gem(DEEP, WARM, HOT), "stitch": (120, 150, 206),
    "ink": (40, 44, 92), "ink_glow": (120, 140, 210),
}

# The moon's profile along the bitten edge: (degrees round the bite from the back, + = up; inches toward the mouth).
PROFILE = ((62.0, 0.0), (42.0, 0.0), (29.0, 0.12), (21.0, 0.16), (13.5, 0.04), (7.0, 0.24), (1.5, 0.44), (-1.5, 0.37),
           (-4.0, 0.09), (-8.0, 0.19), (-10.5, 0.16), (-13.0, 0.05), (-15.5, 0.17), (-18.5, 0.13), (-22.0, 0.03),
           (-29.0, 0.22), (-36.0, 0.14), (-48.0, 0.0), (-62.0, 0.0))


def _moon_outline() -> np.ndarray:
    """The crescent with the profile of a face on its inner edge, in inches from its middle."""
    back = np.array([math.cos(math.radians(BACK)), math.sin(math.radians(BACK))])
    up = np.array([-back[1], back[0]])
    horn = math.degrees(math.acos((BITE_R ** 2 - MOON_R ** 2 - BITE_AT ** 2) / (2.0 * MOON_R * BITE_AT)))
    rim = np.concatenate([[-horn], np.linspace(15.0 - horn, horn - 15.0, 37), [horn]])       # the horns stay sharp
    out = [MOON_R * (back * math.cos(a) + up * math.sin(a)) for a in np.radians(rim)]
    tip = np.array(out[-1]) @ np.column_stack([back, up]) + (BITE_AT, 0.0)
    end = math.degrees(math.atan2(tip[1], tip[0]))
    turns = np.concatenate([np.linspace(end - 19.0, 48.0, 8), np.linspace(44.0, -48.0, 47),
                            np.linspace(-52.0, 19.0 - end, 8)])
    curve = spline(PROFILE, 6)[::-1]
    for turn in turns:
        a, r = math.radians(turn), BITE_R - float(np.interp(turn, curve[:, 0], curve[:, 1], left=0.0, right=0.0))
        out.append(-back * BITE_AT + r * (back * math.cos(a) + up * math.sin(a)))
    return np.array(out)


def _shaft(s) -> None:
    """A slender branch of ash that bends into the plane of the moon, a silver vine round it, a drop at its end."""
    foot = _round_moon(FOOT - BACK, MOON_R - 0.1)
    path = [s.at(2.3), s.at(3.4) - _SIDE * 0.06, s.at(4.6) + _SIDE * 0.10, s.at(5.8) + _SIDE * 0.08 + _UP * 0.02,
            s.at(6.6) + _UP * 0.06, foot]
    s.sweep(path, [0.46, 0.42, 0.38, 0.36, 0.34, 0.26], "wood", "staff", sides=12, up=_UP, v=(0.9, 0.0))
    for k in range(2):
        vine = [s.at(a, 0.46 - 0.018 * (a - 2.6), 180.0 * k + 165.0 * (a - 2.6)) +
                _SIDE * (0.08 * math.sin(1.4 * (a - 2.6))) for a in np.linspace(2.7, 6.9, 19)]
        s.sweep(vine, [0.09] * 17 + [0.07, 0.0], "metal", "staff", sides=5, up=_UP, upto=1)
    for along, az in ((3.4, 20.0), (4.3, 300.0), (5.3, 60.0), (6.1, 320.0)):
        out = s.radial(az)
        root = s.at(along, 0.42, az)
        s.blade([root, root + out * 0.22 + _D * 0.30, root + out * 0.34 + _D * 0.85], [0.06, 0.22, 0.0], 0.08, "metal",
                face=out, upto=1)
    s.wrap(-2.8, 2.3, 0.58)
    s.lathe([(2.15, 0.56), (2.25, 0.74), (2.45, 0.78), (2.6, 0.62), (2.75, 0.50)], "metal", sides=20)
    s.lathe([(-4.9, 0.0), (-4.6, 0.20), (-4.2, 0.42), (-3.8, 0.50), (-3.4, 0.40), (-3.15, 0.44), (-3.0, 0.70),
             (-2.8, 0.72), (-2.65, 0.56)], "metal", sides=20)


def _moon(s) -> None:
    """The moon's plate, rays on its back, leaves that clasp its foot, the eye that comes to the surface."""
    s.plate(_moon_outline(), 0.44, "moon", _MOON, RIGHT, TOP, bevel=0.06, edge="metal")
    for degrees, long in ((2.0, 0.60), (22.0, 0.85), (42.0, 1.10), (62.0, 0.85), (82.0, 0.60)):
        s.blade([_round_moon(degrees, MOON_R - 0.12), _round_moon(degrees, MOON_R + 0.25 * long),
                 _round_moon(degrees, MOON_R + long)], [0.20, 0.17, 0.0], 0.20, "metal", face=FACE)
    for degrees, out in ((-62.0, 0.20), (-34.0, 0.20), (-62.0, -0.20), (-34.0, -0.20)):
        foot = _round_moon(FOOT - BACK, MOON_R + 0.30)
        s.blade([foot, _round_moon(0.5 * (degrees + FOOT - BACK), MOON_R - 0.05, 1.5 * out),
                 _round_moon(degrees, MOON_R - 0.55, 1.35 * out)], [0.16, 0.24, 0.0], 0.14, "metal", face=FACE, upto=1)
    seat = _round_moon(FOOT - BACK, MOON_R + 0.02, 0.26)
    s.lathe([(0.0, 0.30), (0.12, 0.30), (0.18, 0.20)], "trim", base=seat, axis=FACE, sides=16, upto=1)
    s.cut(seat + FACE * 0.18, FACE, 0.22, 0.40, "crystal", upto=1)
    with s.no_outline():
        s.plate(_lens(0.40, 0.27), 0.10, "eye", _EYE, Q.normalize(_EYE - _MOON), _face_up(), "eye", bevel=0.02, upto=0)


def _face_up() -> np.ndarray:
    """The way from the moon's chin to its brow."""
    return _round_moon(90.0, 1.0) - _MOON


def _lens(wide: float, high: float) -> list:
    xs = np.linspace(-1.0, 1.0, 9)
    return [(wide * x, -high * (1.0 - x * x)) for x in xs] + [(wide * x, high * (1.0 - x * x)) for x in xs[-2:0:-1]]


def _lantern(s) -> None:
    """A ring on the horn, a six-sided roof, bowed bars and a cup that ends in a drop; in the cage a star."""
    s.torus(_HOOK + HANG * 0.12, RIGHT, 0.24, 0.055, "metal", "lantern", steps=18, sides=5, upto=1)
    s.torus(_HOOK + HANG * 0.40, FACE, 0.13, 0.05, "metal", "lantern", steps=14, sides=5, upto=1)
    s.lathe([(0.50, 0.05), (0.56, 0.20), (0.72, 0.38), (0.88, 0.74), (0.95, 0.82), (1.02, 0.70)], "metal", "lantern",
            sides=6, base=_HOOK, axis=HANG, smooth=K.CRISP, caps=(None, "trim"))
    s.lathe([(1.93, 0.66), (2.00, 0.75), (2.10, 0.70), (2.28, 0.34), (2.38, 0.16), (2.48, 0.20), (2.80, 0.0)], "metal",
            "cage", sides=6, base=_HOOK, axis=HANG, smooth=K.CRISP, caps=("trim", None), v=(0.8, 0.3))
    for k in range(6):
        a = math.radians(60.0 * k)
        out = FACE * math.cos(a) + np.cross(HANG, FACE) * math.sin(a)
        bar = [_HOOK + HANG * z + out * r
               for z, r in ((0.98, 0.64), (1.22, 0.71), (1.48, 0.74), (1.72, 0.70), (1.98, 0.62))]
        s.sweep(bar, 0.055, "metal", "cage", sides=5, up=out, cap_start=False, cap_end=False)
    with s.no_outline():
        s.cut(_LIGHT, HANG, 0.42, 0.96, "crystal", "light", sides=6)
        s.plate(_sparkle(1.05, 1.18, 0.19), 0.03, "star", _LIGHT + FACE * 0.02, np.cross(HANG, FACE), -HANG, "light",
                bevel=0.004, upto=1)


def _sparkle(high: float, wide: float, waist: float) -> list:
    """A four-pointed star."""
    return [(0.0, -high), (waist, -waist), (wide, 0.0), (waist, waist), (0.0, high), (-waist, waist), (-wide, 0.0),
            (-waist, -waist)]


def build(s):
    """The wand in the hand; returns the focus tip's offset from the grip: the star in the lantern."""
    _shaft(s)
    _moon(s)
    _lantern(s)
    return _LIGHT - _G


# ---- paint ----

def paint(atlas, _rng) -> None:
    """The moon's sleeping face, its open eye, the star."""
    _paint_moon(atlas)
    u, v = K.uv(atlas, "eye")
    x, y = (u - 0.5) * 0.80, (0.5 - v) * 0.54
    r = np.hypot(x + 0.02, y)
    img = X.mix(X.flat(u, HOT), WARM, r < 0.215)
    img = X.mix(X.mix(img, (46, 92, 190), r < 0.17), (24, 34, 104), r < 0.09)
    img = X.mix(img, (255, 255, 255), np.hypot(x + 0.07, y - 0.07) < 0.045)
    lid = 0.27 * (1.0 - (x / 0.40) ** 2)
    atlas.put("eye", X.mix(img, SILVER.pen, np.maximum(y > lid - 0.055, np.abs(x) > 0.365)), illum=0.9, detail=0.5)
    u, v = K.uv(atlas, "star")
    r = np.hypot((u - 0.5) * 2.0, (v - 0.5) * 2.0)
    atlas.put("star", X.mix(X.mix(X.flat(u, WARM), (255, 232, 150), r < 0.62), HOT, r < 0.36), illum=1.0, detail=0.5)


def _paint_moon(atlas) -> None:
    """Silver, in shadow toward its back; an engraved rim, stars, a closed eye with lashes, a warm cheek."""
    outline = _moon_outline()
    u, v = K.uv(atlas, "moon")
    lo, hi = outline.min(axis=0), outline.max(axis=0)
    x, y = lo[0] + u * (hi[0] - lo[0]), hi[1] - v * (hi[1] - lo[1])
    depth = X.depth(x, y, outline)
    a = math.radians(BACK)
    back, up = x * math.cos(a) + y * math.sin(a), y * math.cos(a) - x * math.sin(a)     # the face's own axes
    r = np.hypot(x, y)
    img = X.mix(X.flat(x, MOONLIGHT.base), MOONLIGHT.dark, X.edge(np.hypot(back + 0.30, up - 0.18), 1.80, 0.01))
    rim = X.edge(r, MOON_R - 0.25, 0.008) * X.edge(depth, 0.09, 0.008)
    img = X.mix(X.mix(img, SKY.base, rim), SKY.light,
                rim * X.band((math.degrees(1.0) * np.arctan2(up, back) + 4.0) % 24.0, 0.0, 4.0))
    img = X.mix(img, SILVER.pen, X.edge(-np.abs(r - (MOON_R - 0.27)), -0.018, 0.008) * X.edge(depth, 0.09, 0.01))
    for degrees, size in ((-82.0, 0.10), (-62.0, 0.13), (-40.0, 0.09), (44.0, 0.13), (62.0, 0.10), (78.0, 0.14),
                          (94.0, 0.09)):
        b, far = math.radians(degrees), 1.76 if abs(degrees) > 70.0 else 1.60
        sx, sy = back - far * math.cos(b), up - far * math.sin(b)
        img = X.mix(img, WARM, (np.abs(sx) ** 0.6 + np.abs(sy) ** 0.6 < (1.6 * size) ** 0.6).astype(np.float32))
    b, far = math.radians(EYE_AT[0]), EYE_AT[1]
    ex, ey = back - far * math.cos(b), up - far * math.sin(b)
    lash = 0.075 - 0.16 * (1.0 - (ex / 0.27) ** 2)
    img = X.mix(img, SILVER.pen, X.edge(0.030 - np.abs(ey - lash), 0.0, 0.008) * (np.abs(ex) < 0.27))
    for lx, bend in ((-0.18, -0.07), (0.0, -0.01), (0.16, 0.06)):
        root = 0.075 - 0.16 * (1.0 - (lx / 0.27) ** 2)
        hair = X.edge(0.017 - np.abs(ex - lx - bend * (root - ey) / 0.12), 0.0, 0.006)
        img = X.mix(img, SILVER.pen, hair * (ey < root) * (ey > root - 0.12))
    brow = 0.24 + 0.10 * (1.0 - (ex / 0.32) ** 2)
    img = X.mix(img, SILVER.pen, X.edge(0.020 - np.abs(ey - brow), 0.0, 0.008) * (np.abs(ex - 0.02) < 0.28))
    img = X.mix(img, (246, 190, 190), np.hypot((ex + 0.10) / 0.17, (ey + 0.36) / 0.10) < 1.0)
    mouth = X.edge(0.022 - np.abs(up + 0.36 + 0.10 * (back - 0.80)), 0.0, 0.008) * (back < 0.98)
    atlas.put("moon", X.mix(img, SILVER.pen, mouth), spec=0.4, detail=0.5)


# ---- clips ----

DOWN = np.array([0.0, -1.0, 0.0])
AHEAD = np.array([0.55, 0.60, 0.62])     # the way the lantern flies in a cast
FIRST = _LIGHT - _HOOK                   # from the hook to the star in the bind pose

# A key of the arm: (time, where the grip shows (u, v, depth), the way the moon looks, the way of its top, the shoulders
# (yaw left, roll clockwise, pitch down), their step). The arm passes the keys without a stop.
STILL = ((0.0, 0.0, 0.0), (0.0, 0.0, 0.0))
READY = ((0.80, -1.12, 13.8), (0.10, 0.20, -0.97), (0.16, 0.95, 0.22), *STILL)
# A key of the magic: (time, (the moon's eye open 0..1, the lantern thrown ahead 0..1, turns of the star, of the cage)).
ASLEEP = (0.0, 0.0, 0.0, 0.0)


def _sway(t: float) -> K.Pose:
    """A quiet, exact hand; its first frame lies under every clip."""
    wrist = K.pose({"hand_r": Q.chain(Q.rx(0.6 * K.wave(t, IDLE_SECONDS / 2.0, 0.6)),
                                      Q.rz(1.0 * K.wave(t, IDLE_SECONDS, 0.2)))})
    return K.add(K.breathe(t, IDLE_SECONDS, lift=0.09, pitch=0.4, yaw=0.3), wrist)


def _through(rig, keys, t: float, sway: float = 0.0) -> K.Pose:
    """The arm on its way through the keys, posed by where the moon looks."""
    row = V.flow([(time, np.concatenate(what)) for time, *what in keys], t)
    turn = Q.turn(FACE, TOP, row[3:6], row[6:9])
    body = K.pose({"root": Q.chain(Q.ry(row[9]), Q.rz(row[10]), Q.rx(row[11]))}, {"root": row[12:]})
    return K.add(K.held(rig, K.spot(*row[:3]), Q.rotate(turn, rig.d), Q.rotate(turn, rig.side), body), _sway(sway))


def _idle_arm(rig, t, _dur) -> K.Pose:
    """Upright like a foil, breathing with the sleeping moon."""
    return _through(rig, [(0.0, *READY)], 0.0, t)


IDLE_MAGIC = ((0.0, ASLEEP), (IDLE_SECONDS, ASLEEP))


def _draw_arm(rig, t, dur) -> K.Pose:
    """Moonrise: up from below in one long curve, past its place and back; the moon blinks at the light."""
    return _through(rig, [
        (0.0, (0.98, -1.80, 12.6), (-0.30, 0.55, -0.78), (0.95, 0.25, 0.05), (-2.0, -6.0, 5.0), (0.0, 0.0, -0.6)),
        (0.15, (0.84, -1.20, 13.4), (-0.05, 0.36, -0.93), (0.66, 0.74, 0.20), (0.0, -2.0, 1.0), (0.0, 0.0, 0.0)),
        (0.29, (0.76, -0.96, 14.2), (0.14, 0.12, -0.98), (-0.10, 0.98, 0.15), (0.5, 1.5, -1.0), (0.1, 0.2, 0.2)),
        (0.39, (0.805, -1.15, 13.7), (0.09, 0.22, -0.96), (0.21, 0.94, 0.24), (0.0, -0.4, 0.4), (0.0, -0.08, 0.0)),
        (dur, *READY)], t)


DRAW_MAGIC = ((0.0, ASLEEP), (0.17, (0.0, 0.0, 0.3, 0.2)), (0.24, (1.0, 0.0, 0.6, 0.4)), (0.36, (1.0, 0.0, 1.0, 0.8)),
              (0.43, (0.0, 0.0, 1.0, 0.95)), (K.DEPLOY_SECONDS, (0.0, 0.0, 1.0, 1.0)))


def _cast_arm(rig, t, dur) -> K.Pose:
    """The flick: the wrist cocks for a frame, throws the moon's top at the mark, and lets the kick lift it home."""
    return _through(rig, [
        (0.0, *READY),
        (0.034, (0.84, -1.08, 13.2), (0.12, 0.02, -0.99), (0.02, 0.99, -0.06), (-0.5, -1.0, -1.0), (-0.1, 0.1, -0.5)),
        (0.067, (0.66, -1.02, 15.0), (-0.02, 0.62, -0.78), (0.42, 0.66, 0.62), (1.0, 1.0, 0.5), (0.3, 0.0, 0.8)),
        (0.10, (0.65, -1.05, 15.1), (-0.04, 0.68, -0.73), (0.44, 0.60, 0.67), (1.0, 1.0, 0.8), (0.3, 0.0, 0.9)),
        (0.18, (0.78, -1.00, 13.6), (0.14, 0.08, -0.98), (0.04, 0.98, 0.08), (0.0, -0.8, -0.8), (0.0, 0.15, -0.2)),
        (0.28, (0.80, -1.14, 13.7), (0.09, 0.23, -0.96), (0.18, 0.94, 0.25), (0.0, 0.3, 0.3), (0.0, -0.05, 0.0)),
        (dur, *READY)], t)


CAST_MAGIC = ((0.0, ASLEEP), (0.034, (0.7, -0.35, 0.0, 0.0)), (0.067, (1.0, 0.9, 0.5, 0.2)),
              (0.10, (1.0, 1.0, 0.8, 0.4)), (0.15, (1.0, 0.55, 1.0, 0.7)), (0.24, (1.0, 0.0, 1.0, 0.95)),
              (0.31, (0.0, 0.0, 1.0, 1.0)), (0.4, (0.0, 0.0, 1.0, 1.0)))


def _recharge_arm(rig, t, dur) -> K.Pose:
    """The wand before the face; a shake lets the burnt star fall out of the lantern, the left hand brings a new one,
    and the moon looks on until it burns."""
    return _through(rig, [
        (0.0, *READY),
        (0.22, (0.56, -1.02, 14.4), (0.16, 0.04, -0.98), (-0.06, 0.99, 0.02), *STILL),
        (0.32, (0.54, -1.18, 14.4), (0.12, 0.16, -0.97), (0.16, 0.97, 0.18), (0.0, 0.0, 0.8), (0.0, -0.1, 0.0)),
        (0.60, (0.48, -1.12, 14.6), (0.10, 0.08, -0.99), (0.04, 0.99, 0.08), *STILL),
        (1.00, (0.46, -1.08, 14.6), (0.12, 0.06, -0.99), (0.10, 0.98, 0.08), *STILL),
        (1.12, (0.46, -1.00, 14.4), (0.14, 0.0, -0.99), (-0.04, 0.99, 0.0), (0.0, -0.5, -0.5), (0.0, 0.1, 0.0)),
        (1.30, (0.47, -1.10, 14.4), (0.12, 0.08, -0.98), (0.10, 0.98, 0.10), *STILL),
        (1.62, (0.48, -1.10, 14.4), (0.12, 0.08, -0.98), (0.08, 0.98, 0.10), *STILL),
        (1.92, (0.77, -1.00, 13.9), (0.12, 0.10, -0.98), (0.02, 0.98, 0.12), (0.0, 0.6, -0.8), (0.0, 0.15, 0.0)),
        (2.05, (0.805, -1.14, 13.8), (0.10, 0.22, -0.97), (0.19, 0.94, 0.24), (0.0, -0.2, 0.3), (0.0, -0.05, 0.0)),
        (dur, *READY)], t)


RECHARGE_MAGIC = ((0.0, ASLEEP), (0.70, ASLEEP), (0.80, (1.0, 0.0, 0.0, 0.0)), (1.02, (1.0, 0.0, 0.6, 0.0)),
                  (1.10, (1.0, 0.0, 1.1, 0.1)), (1.55, (1.0, 0.0, 2.0, 1.75)), (1.66, (0.0, 0.0, 2.0, 1.9)),
                  (1.95, (0.0, 0.0, 2.0, 2.0)), (RECHARGE_SECONDS, (0.0, 0.0, 2.0, 2.0)))
FALL = (0.26, 0.62)                 # the burnt star drops out of sight
SET, LEAVE = 1.10, 1.42             # the new one is home, the hand that brought it is gone
FINGERS = 5.7                       # inches from the wrist to where the fingers carry it


def _new_star(rig, p, t: float) -> K.Pose:
    """The star that falls and the one that the fingers of the left hand lift into the lantern."""
    hung, at = rig.frame(p, "lantern")
    home = at + Q.rotate(hung, FIRST)
    place = home
    if FALL[0] < t < FALL[1]:
        place = home + DOWN * (90.0 * (t - FALL[0]) ** 2) + np.array([1.2 * (t - FALL[0]), 0.0, -2.0 * (t - FALL[0])])
    if FALL[1] <= t < LEAVE:
        w = K.track(((FALL[1], 0.0), (0.90, 1.0, K.ease_out), (SET, 1.0), (LEAVE, 0.0, K.ease_in)), t)
        under = home + np.array([0.5, -2.2, -0.3])
        p = K.raise_left(p, V.left_on(rig, p, under, DOWN, np.array([-0.60, 0.42, 0.68]), reach=FINGERS), w)
        if t < SET:
            s = K.smooth((t - 0.90) / (SET - 0.90))
            _, wrist, along, palm, _ = K.LEFT_HAND_FRAME
            hand = rig.at(p, "hand_l", wrist + along * FINGERS + palm * 0.85)
            place = hand + (home - hand) * s + np.array([0.0, 1.1 * (1.0 - s) + 1.2 * s * (1.0 - s), 0.0])
    return K.set_joints(p, None, {"light": Q.rotate(Q.conj(hung), place - at) - FIRST})


def _inspect_arm(rig, t, dur) -> K.Pose:
    """The moon is held up and hums in its sleep; a finger nudges the lantern against its nose; it looks at the player,
    then nods off again, and the wand is twirled back to its place."""
    near = ((0.40, -1.10, 12.8), (0.14, 0.06, -0.99), (0.06, 0.99, 0.06), *STILL)
    arm = _through(rig, [
        (0.0, *READY),
        (0.15, (0.82, -1.18, 13.6), (0.08, 0.28, -0.95), (0.26, 0.92, 0.28), (0.0, 0.4, 0.6), (0.0, -0.1, 0.0)),
        (0.55, *near), (1.18, *near),
        (1.30, (0.42, -1.08, 13.0), (0.16, 0.0, -0.99), (-0.10, 0.99, 0.0), (0.0, 0.0, -0.4), (0.0, 0.0, 0.0)),
        (1.60, (0.38, -1.08, 12.2), (0.34, 0.02, -0.94), (0.16, 0.98, 0.06), *STILL),
        (2.05, (0.39, -1.08, 12.4), (0.02, 0.04, -1.0), (0.0, 0.99, 0.04), *STILL),
        (2.45, (0.40, -1.16, 12.8), (0.10, 0.22, -0.97), (0.24, 0.94, 0.22), *STILL),
        (3.10, (0.76, -1.04, 13.8), (0.10, 0.12, -0.98), (0.04, 0.98, 0.14), (0.0, 0.5, -0.6), (0.0, 0.1, 0.0)),
        (3.40, (0.805, -1.14, 13.8), (0.10, 0.22, -0.97), (0.19, 0.94, 0.24), (0.0, 0.0, 0.2), (0.0, -0.05, 0.0)),
        (dur, *READY)], t)
    return K.add(arm, K.pose({"staff": K.spin(rig, 360.0 * K.smooth((t - 2.46) / 0.66))}))


INSPECT_MAGIC = ((0.0, ASLEEP), (1.20, ASLEEP), (1.28, (1.0, 0.0, 0.1, 0.0)), (1.40, (0.0, 0.0, 0.2, 0.0)),
                 (1.50, (1.0, 0.0, 0.3, 0.0)), (2.10, (1.0, 0.0, 0.7, 0.0)), (2.30, (0.0, 0.0, 0.8, 0.0)),
                 (3.2, (0.0, 0.0, 1.0, 0.0)), (4.0, (0.0, 0.0, 1.0, 0.0)))
NUDGE = 1.16                # seconds: the finger pushes the lantern


def _nudging(rig, p, t: float) -> K.Pose:
    """The left finger tips push the lantern from the left."""
    w = K.track(((0.62, 0.0), (0.98, 1.0, K.ease_out), (1.24, 1.0), (1.56, 0.0, K.ease_in)), t)
    if w <= 0.0:
        return p
    gap = K.track(((0.98, 1.0), (1.06, 1.2), (NUDGE, 0.0, K.ease_in), (1.24, 0.1), (1.40, 1.6, K.ease_out)), t)
    hung, at = rig.frame(p, "lantern")
    left = np.array([1.0, 0.0, 0.0])
    point = at + Q.rotate(hung, FIRST) + left * (0.78 + gap)
    return K.raise_left(p, V.left_on(rig, p, point, left, np.array([-0.20, 0.72, 0.66]), reach=6.4), w)


# ---- the loose parts ----

def _knock(t: float, at: float, size: float) -> float:
    """What a push at the time `at` leaves of a swing: to the right first, dying away."""
    return 0.0 if t <= at else size * math.exp(-2.4 * (t - at)) * math.sin(2.0 * math.pi * (t - at) / 0.62)


def _magic(rig, arm, keys, t: float, dur: float, knock) -> K.Pose:
    """The lantern swings from its horn behind the hand, or flies ahead when it is thrown, and the star leaps out of
    it; the moon opens its eye."""
    loop = arm is _idle_arm
    fade = 0.0 if loop else K.smooth((t - 0.7 * dur) / (0.3 * dur))

    def drag(clip, x, length, loops):
        far = 0.32 * K.lag(rig, clip, "lantern", x, length, 0.62, loops)
        size = float(np.linalg.norm(far))
        rock = np.array([0.05 * K.wave(x, 2.0), 0.0, 0.04 * K.wave(x, 4.0, 0.2)])
        return far * (math.tanh(size) / max(size, 1e-6)) + rock
    eye, thrown, star, cage = V.flow(keys, t)
    way = DOWN + drag(_idle_arm, 0.0, IDLE_SECONDS, True) * fade + drag(arm, t, dur, loop) * (1.0 - fade)
    if knock:
        way = way - np.array([_knock(t, *knock) * (1.0 - fade), 0.0, 0.0])
    world = rig.frame(arm(rig, t, dur))[0]
    way = Q.rotate(Q.conj(world), way + (AHEAD - way) * thrown)
    across = float(np.clip(way @ RIGHT / np.linalg.norm(way), -0.9, 0.22))           # the moon's nose stops it
    flat = Q.normalize(way - RIGHT * float(way @ RIGHT))
    way = flat * math.sqrt(1.0 - across * across) + RIGHT * across
    twinkle = 9.0 * K.wave(t, 2.0) + 4.0 * K.wave(t, 0.8, 0.3) * (1.0 - fade)
    leap = 1.7 * K.smooth(2.0 * thrown - 1.0)
    return K.pose({"lantern": Q.between(HANG, way), "cage": Q.axis_angle(HANG, 360.0 * cage),
                   "light": Q.axis_angle(FACE, 180.0 * star + twinkle)},
                  {"eye": FACE * (0.30 * eye), "light": HANG * leap})


def _clip(arm, magic, left=None, knock=None):
    """A clip of the arm with the lantern, the star, the moon's eye and the left hand."""
    def clip(rig, t, dur):
        p = K.merge(arm(rig, t, dur), _magic(rig, arm, magic, t, dur, knock))
        return left(rig, p, t) if left else p
    return clip


ANIMS = K.clips(
    idle=(IDLE_SECONDS, _clip(_idle_arm, IDLE_MAGIC)), draw=_clip(_draw_arm, DRAW_MAGIC),
    cast=(0.4, _clip(_cast_arm, CAST_MAGIC)),
    recharge=(RECHARGE_SECONDS, _clip(_recharge_arm, RECHARGE_MAGIC, _new_star, (SET, 0.8))),
    inspect=(4.0, _clip(_inspect_arm, INSPECT_MAGIC, _nudging, (NUDGE, 0.9))))
EVENTS = [("cast", 2, "cast_release")]
