"""Arcane Lancet, the Lantern Wardens' rifle: a slender staff of pale wood with a pair of silver wings, and a long
needle of violet crystal in three rings, the first a star to sight through. A little lantern hangs under one wing. It
moves like a fencer: straight, quick and exact."""

import math

import numpy as np

from .. import models as M, quat as Q
from . import kit as K, motion as V, paint as X

NAME = "v_arcane_lancet"
CAST_INTERVAL = 0.46       # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.4     # length the recharge clip is authored at
LEFT_HAND = True
IDLE_SECONDS = 6.0
CAST_SECONDS = 0.46
INSPECT_SECONDS = 4.2
WORLD_REACH = 17.0

# Distances along the grip axis from the grip point G (inches).
MOUNT = (5.1, 8.3)         # the enamelled vase that carries wings and needle, from its foot to its mouth
WINGS = 6.7                # where the wings are hinged
HINGE = 0.80               # ... and how far from the axis
NEEDLE = (7.9, 16.4)       # the glowing needle, from its hidden foot to its point
SHEATHED = -7.6            # offset of the needle when it is dark: inside the shaft
RINGS = (("ring_a", 9.3, 1.22), ("ring_b", 11.0, 0.90), ("ring_c", 12.5, 0.66))   # joint, distance, radius
# The feathers of a wing: (degrees above its hinge line, length, half width).
FEATHERS = ((44.0, 2.75, 0.37), (22.0, 2.95, 0.39), (0.0, 2.40, 0.35), (-24.0, 1.65, 0.28))

SIDES = (("r", 90.0), ("l", 270.0))       # the wings and the way round the axis they point

_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))
_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)


def _radial(az: float) -> np.ndarray:
    a = math.radians(az)
    return _UP * math.cos(a) + _SIDE * math.sin(a)


def _on(along: float, out: float = 0.0, az: float = 0.0) -> np.ndarray:
    return _G + _D * along + _radial(az) * out


_EYE = _on(MOUNT[0] + 0.55, 1.28, 262.0)     # the lantern's hook on the mount, under the left wing
JOINTS = [("needle", "staff", tuple(_on(NEEDLE[0]))), *[(name, "staff", tuple(_on(a))) for name, a, _ in RINGS],
          *[(f"wing_{w}", "staff", tuple(_on(WINGS, HINGE, az))) for w, az in SIDES],
          *[(f"feather_{w}{k}", f"wing_{w}", tuple(_on(WINGS, HINGE, az)))
            for w, az in SIDES for k in range(len(FEATHERS))],
          ("lantern", "staff", tuple(_EYE))]

RECTS = {
    "neck": (0, 512, 256, 128),      # pale wood with the graduated scale, the head's end at the top
    "mount": (0, 640, 256, 128),     # night enamel with gold stars, the mouth at the top
    "feather": (0, 768, 128, 256),   # a feather, tip at the top, its quill at u = 0.5
    "needle": (128, 768, 128, 256),  # the lit crystal, point at the top
    "pane": (256, 512, 128, 64),     # the lantern's glass, six panes round it
}

SILVER = X.Tone((222, 220, 242), dark=(154, 146, 202), light=(255, 253, 255), pen=(54, 42, 98))
GOLD = X.Tone((240, 196, 112), dark=(182, 124, 76), light=(255, 238, 184), pen=(92, 52, 40))
NIGHT = X.Tone((72, 58, 148), dark=(46, 36, 104), light=(128, 112, 214), pen=(24, 18, 58))
ASH = X.Tone((234, 212, 178), dark=(192, 158, 134), light=(255, 243, 218), pen=(110, 74, 66))
VIOLET = X.Gem((104, 44, 214), (176, 112, 255), (240, 222, 255))
WHITE = (255, 255, 255)

PALETTE = {
    "wood": ASH, "wrap": X.Tone((78, 64, 152)), "metal": SILVER, "trim": GOLD, "crystal": VIOLET,
    "sleeve": X.Tone((52, 48, 92)), "glove": X.Tone((108, 104, 152)), "glove_trim": X.Tone((74, 56, 156)),
    "glove_metal": GOLD, "glove_gem": VIOLET, "stitch": (246, 224, 178), "ink": (40, 28, 72),
    "ink_glow": (122, 92, 196), "dark": (44, 30, 84),
}


def _shaft(s) -> None:
    """Slender pale wood, a silver shoe with a point at its lower end."""
    s.lathe([(-24.5, 0.42), (-18.0, 0.52), (-8.0, 0.58), (-3.0, 0.56), (2.9, 0.54)], "wood", sides=18)
    s.wrap(-2.9, 2.5, 0.62)
    s.lathe([(2.9, 0.52), (3.0, 0.50), (4.0, 0.46), (5.3, 0.48)], "neck", sides=20)
    s.lathe([(2.38, 0.62), (2.46, 0.84), (2.60, 0.86), (2.72, 0.72), (2.80, 0.76), (2.92, 0.66), (3.0, 0.50)], "metal")
    s.torus(s.at(2.53), s.rig.d, 0.84, 0.06, "trim")
    s.torus(s.at(4.05), s.rig.d, 0.48, 0.08, "trim")
    s.lathe([(-25.6, 0.14), (-25.2, 0.50), (-24.6, 0.58), (-24.2, 0.64), (-23.8, 0.52)], "metal")
    s.cut(s.at(-26.9), -s.rig.d, 0.30, 3.4, "metal", sides=4, waist=0.2, crown=0.3)


def _mount(s) -> None:
    """The vase of enamel, three silver leaves round its foot and the collar the needle leaves."""
    lo, hi = MOUNT
    s.lathe([(lo, 0.46), (lo + 0.35, 0.68), (lo + 1.2, 0.88), (lo + 2.0, 0.80), (hi - 0.55, 0.56), (hi, 0.44)],
            "mount", sides=24)
    for at, r in ((lo + 0.08, 0.56), (hi - 0.30, 0.54)):
        s.torus(s.at(at), s.rig.d, r, (0.09, 0.12), "trim", steps=24)
    for k in range(3):
        az = 120.0 * k + 30.0
        path = [s.at(lo - 0.45, 0.50, az), s.at(lo + 0.35, 0.80, az), s.at(lo + 1.25, 1.02, az),
                s.at(lo + 2.05, 1.22, az)]
        s.blade(path, [0.0, 0.34, 0.27, 0.0], 0.18, "metal", face=s.radial(az), upto=1)
    s.lathe([(hi - 0.05, 0.42), (hi + 0.05, 0.56), (hi + 0.18, 0.55), (hi + 0.22, 0.30)], "metal", sides=18)


def _wing(s, name: str, az: float) -> None:
    """A wing on its hinge: four silver feathers, each on a joint of its own there, a gold arm and a gem over their
    roots."""
    side, up, ahead = s.radial(az), s.rig.up, s.rig.d
    root = s.at(WINGS) + side * HINGE
    for k, (rise, long, wide) in enumerate(FEATHERS):
        path = []
        for share in (0.0, 0.30, 0.62, 0.86, 1.0):
            a = math.radians(rise + 16.0 * share * share)
            path.append(root + (side * math.cos(a) + up * math.sin(a)) * (long * share)
                        + ahead * (0.60 * long * share + 0.09 * k))
        s.blade(path, [0.13, 0.85 * wide, wide, 0.62 * wide, 0.0], 0.14, "feather", f"feather_{name}{k}", face=-ahead,
                v=(1.0, 0.0))
    arm = [s.at(WINGS - 0.35) + side * 0.6, root - ahead * 0.12, root + side * 0.85 + up * 0.35 + ahead * 0.18,
           root + side * 1.0 + up * 1.05 + ahead * 0.42]
    s.sweep(arm, [0.22, 0.25, 0.15, 0.0], "trim", f"wing_{name}", sides=7, up=up)
    s.cut(root + side * 0.36 + up * 0.10 - ahead * 0.20, -ahead, 0.24, 0.42, "crystal", f"wing_{name}", sides=6,
          waist=0.5, crown=0.6)


def _needle(s) -> None:
    """The needle: dark glass that stays, and over it the lit crystal on its joint."""
    lo, hi = NEEDLE
    s.cut(s.at((lo + hi - 0.8) / 2.0), s.rig.d, 0.20, hi - lo - 0.8, "dark", sides=6, waist=0.1, crown=0.7, upto=0)
    s.cut(s.at((lo + hi) / 2.0), s.rig.d, 0.36, hi - lo, "needle", "needle", sides=6, waist=0.14, crown=0.62)


def _ring(s, name: str, along: float, radius: float) -> None:
    """A gold ring that rides the needle on spokes. The first is the sight, a star of eight silver rays; the others
    carry four stones."""
    centre, d = s.at(along), s.rig.d
    star = name == "ring_a"
    s.torus(centre, d, radius, (0.085, 0.12) if star else (0.06, 0.09), "trim", name, sides=6, steps=32)
    for k in range(4):
        out = s.radial(90.0 * k)
        s.sweep([centre + out * 0.32, centre + out * radius], 0.035, "trim", name, sides=4, upto=1)
        if star:
            for turn, long, wide in ((0.0, 1.0, 0.28), (45.0, 0.55, 0.22)):
                ray = s.radial(90.0 * k + turn)
                s.blade([centre + ray * (radius - 0.02), centre + ray * (radius + 0.24 * long),
                         centre + ray * (radius + long)], [0.5 * wide, wide, 0.0], 0.16, "metal", name, face=-d,
                        curve=False)
        else:
            s.cut(centre + out * (radius + 0.14), out, 0.13, 0.56, "crystal", name, sides=5, upto=1)


def _lantern(s) -> None:
    """The Wardens' sign: a six-sided lantern under a pointed roof, on a short chain."""
    down, joint = V.DOWN, "lantern"
    hook = [s.at(MOUNT[0] + 0.05, 0.60, 262.0), s.at(MOUNT[0] + 0.10, 0.98, 262.0), s.at(MOUNT[0] + 0.45, 1.24, 262.0),
            _EYE - down * 0.12]
    s.sweep(hook, [0.09, 0.07, 0.06, 0.05], "trim", "staff", sides=5, upto=0)
    s.chain([_EYE, _EYE + down * 0.72], 0.12, 0.034, "trim", joint, upto=0)
    top = _EYE + down * 0.74

    def turned(profile, rect, sides=6):
        s.lathe(profile, rect, joint, sides=sides, base=top, axis=down, smooth=K.CRISP, upto=0)
    turned([(0.0, 0.0), (0.10, 0.10), (0.34, 0.40), (0.42, 0.42), (0.44, 0.30)], "trim")
    turned([(0.42, 0.29), (1.02, 0.25)], "pane")
    turned([(1.00, 0.24), (1.02, 0.34), (1.12, 0.34), (1.22, 0.16), (1.46, 0.0)], "trim")


def build(s):
    """The object in the hand; returns the focus tip's offset from the grip (the needle's point)."""
    _shaft(s)
    _mount(s)
    for name, az in SIDES:
        _wing(s, name, az)
    _needle(s)
    for ring in RINGS:
        _ring(s, *ring)
    _lantern(s)
    return s.rig.d * NEEDLE[1]


# ---- painting ----

def paint(atlas, rng) -> None:
    _paint_neck(atlas, rng)
    _paint_mount(atlas, rng)
    _paint_feather(atlas)
    _paint_needle(atlas)
    u, v = K.uv(atlas, "pane")
    x = np.abs((u * 6.0) % 1.0 - 0.5)
    img = X.mix(X.flat(u, VIOLET.mid), VIOLET.light, X.edge(-np.hypot(x * 1.2, v - 0.52), -0.40, 0.02))
    img = X.mix(img, WHITE, X.edge(-np.hypot(x * 1.6, v - 0.55), -0.20, 0.02))
    frame = X.edge(x, 0.42, 0.02)
    atlas.put("pane", X.mix(img, GOLD.pen, frame), spec=0.0, illum=1.0, detail=0.5)


def _paint_neck(atlas, rng) -> None:
    """The scale of a marksman's rifle inlaid in the wood: a rail with ticks, a small lozenge at every fifth."""
    u, v = K.uv(atlas, "neck")
    img = X.wood(rng, u, v, ASH, grain=9, knots=0)
    x = np.abs((u * 3.0) % 1.0 - 0.5) * 2.0        # three scales round the shaft
    pitch = 20.0
    major = np.floor(v * pitch) % 5 == 2
    ticks = X.edge(-np.abs((v * pitch) % 1.0 - 0.5), -0.15, 0.03) * (x < np.where(major, 0.40, 0.24))
    lozenge = x * 1.7 + np.abs(((v * pitch / 5.0) % 1.0) - 0.5) * 5.0
    img = X.mix(img, NIGHT.base, np.maximum(ticks, X.edge(-x, -0.055, 0.01)))
    for tone, size in ((NIGHT.base, 0.62), (GOLD.base, 0.38)):
        img = X.mix(img, tone, X.edge(-lozenge, -size, 0.03))
    atlas.put("neck", img, spec=0.0, detail=0.5)


def _paint_mount(atlas, rng) -> None:
    """A night sky in enamel: gold stars of four rays, a lantern's beams rising from the foot."""
    u, v = K.uv(atlas, "mount")
    img = X.mix(X.flat(u, NIGHT.base), NIGHT.dark, X.edge(v + 0.05 * np.cos(u * 2.0 * math.pi * 6.0), 0.62, 0.008))
    x = np.abs((u * 6.0) % 1.0 - 0.5) * 2.0
    img = X.mix(img, GOLD.base, X.edge(0.34 * (v - 0.42) / 0.58 - np.abs(x - 0.42), 0.0, 0.02) * (v > 0.42))
    for k in range(18):
        cu, cv, size = (k + rng.uniform(0.2, 0.8)) / 18.0, rng.uniform(0.10, 0.48), rng.uniform(0.05, 0.13)
        dx, dy = np.abs((u - cu + 0.5) % 1.0 - 0.5) * 2.0, np.abs(v - cv)
        img = X.mix(img, GOLD.light, X.edge(np.sqrt(size) - np.sqrt(dx) - np.sqrt(dy), 0.0, 0.012))
    atlas.put("mount", img, spec=0.5, detail=0.5)


def _paint_feather(atlas) -> None:
    """Silver barbs that part from a gold quill, one vane in the shade, a violet tip that glows."""
    u, v = K.uv(atlas, "feather")
    x, y = (u - 0.5) * 2.0, 1.0 - v                        # y: 0 at the root, 1 at the tip
    img = X.mix(X.flat(u, SILVER.base), SILVER.dark, X.edge(x, 0.0, 0.01))
    img = X.mix(img, SILVER.light, X.edge(-np.abs(x + 0.42), -0.16, 0.01) * (y > 0.12))
    barb = (y * 11.0 - 1.5 * np.abs(x)) % 1.0
    img = X.mix(img, SILVER.pen, X.edge(barb, 0.93, 0.02) * X.edge(np.abs(x), 0.30, 0.02) * (y < 0.94))
    chevron = y - 0.16 * np.abs(x)
    glow = X.edge(chevron, 0.72, 0.005) - X.edge(chevron, 0.755, 0.005) + X.edge(chevron, 0.79, 0.005)
    img = X.mix(img, VIOLET.mid, glow)
    img = X.mix(img, VIOLET.light, X.edge(chevron, 0.88, 0.005))
    img = X.mix(X.mix(img, GOLD.pen, X.edge(-np.abs(x), -0.12, 0.01) * (y < 0.72)), GOLD.base,
                X.edge(-np.abs(x), -0.075, 0.01) * (y < 0.72))
    atlas.put("feather", img, spec=0.3, detail=0.5)
    atlas.masks("feather")[..., 1] = glow


def _paint_needle(atlas) -> None:
    """Long facets in three violets with white edges, a white-hot core toward the point."""
    u, v = K.uv(atlas, "needle")
    k, x = np.floor(u * 6.0), (u * 6.0) % 1.0
    steps = np.array([X.C.rgb(c) for c in ((112, 50, 224), (152, 86, 252), (194, 142, 255), (232, 208, 255))],
                     np.float32)
    tone = np.array([1, 2, 0, 2, 1, 3])[np.minimum(k.astype(int), 5)]
    tone = np.clip(tone + (v + 0.05 * (k % 2) < 0.34) - (v > 0.80 - 0.05 * (k % 3)), 0, 3)
    img = X.mix(steps[tone], WHITE, X.edge(-np.minimum(x, 1.0 - x), -0.06, 0.012))
    img = X.mix(img, WHITE, X.edge(0.16 - np.abs(x - 0.5) - 0.8 * np.abs(((v * 3.0 + 0.37 * k) % 1.0) - 0.5), 0.0,
                                   0.01))
    atlas.put("needle", img, spec=0.0, illum=1.0, detail=0.5)


# ---- clips ----

HOLD = np.array([-0.95, -0.95, 0.0])                          # the grip's place, from where it is bound
AIM = Q.normalize(_D + np.array([-0.07, 0.05, 0.0]))          # the needle stays clear of the crosshair
HOME = (_G + HOLD, AIM, 0.0)
FOREARM = (-0.40, 0.86, 0.20)                                 # the left forearm comes up from below the screen


def _near(dx=0.0, dy=0.0, dz=0.0, aim=(0.0, 0.0), roll=0.0, thrust=0.0) -> tuple:
    """A key near the hold: the grip moved, pushed `thrust` inches along the needle, the head bent to the left and up,
    the staff rolled."""
    way = Q.normalize(AIM + np.array([*aim, 0.0]))
    return _G + HOLD + (dx, dy, dz) + way * thrust, way, roll


def _body(rig, keys, t: float) -> K.Pose:
    """The staff held through keys (time, grip, aim, roll), over the breath of idle's first frame."""
    return K.add(V.path(rig, keys, t), _breath(0.0))


def _breath(t: float) -> K.Pose:
    """A marksman's: slow and small."""
    return K.breathe(t, IDLE_SECONDS, lift=0.05, pitch=0.3, yaw=0.2)


def _wings(beat) -> K.Pose:
    """The wings: beat(seconds of delay) gives (fold, lift, fan) - degrees they are folded forward along the needle (or
    back, below 0) and raised, and how far the feathers are closed to one another (1) or spread. The lower feathers
    follow late."""
    rot = {}
    for name, az in SIDES:
        sign = 1.0 if name == "r" else -1.0
        fold, lift, _ = beat(0.0)
        rot[f"wing_{name}"] = Q.chain(Q.axis_angle(_UP, sign * fold), Q.axis_angle(_D, -sign * lift))
        for k, (rise, _, _) in enumerate(FEATHERS):
            _, late, fan = beat(0.014 * (k + 1))
            turn = (FEATHERS[1][0] - rise) * 0.8 * fan + 0.6 * (late - lift)
            rot[f"feather_{name}{k}"] = Q.axis_angle(_D, -sign * turn)
    return K.pose(rot)


def _light(needle: float = 0.0, turns=(0.0, 0.0, 0.0), slides=(0.0, 0.0, 0.0)) -> K.Pose:
    """The lit needle moved along its axis (SHEATHED: dark), the rings turned and moved along it."""
    rot = {name: Q.axis_angle(_D, turn) for (name, _, _), turn in zip(RINGS, turns)}
    move = {name: _D * by for (name, _, _), by in zip(RINGS, slides)}
    return rot, {**move, "needle": _D * needle}


def _idle(rig, t, dur):
    """Level and nearly still; the rings turn against one another, the wings breathe."""
    def beat(late):
        return 4.0 * K.wave(t, dur / 2.0), 3.0 * (K.wave(t - late, dur / 2.0, 0.2) - K.wave(-late, dur / 2.0, 0.2)), 0.0
    s = t / dur
    return K.merge(K.add(V.path(rig, [(0.0, *HOME)], t), _breath(t)), _wings(beat),
                   _light(0.0, (90.0 * s, -180.0 * s, 270.0 * s)))


def _draw(rig, t, dur):
    """A sweep from the right to en garde; the wings spread and the needle slides out as the point comes to the line."""
    keys = [(0.0, *_near(-1.6, -4.4, 2.0, (-1.1, 0.30), 70.0)), (0.12, *_near(-0.9, -1.0, 2.6, (-0.72, 0.42), 50.0)),
            (0.25, *_near(0.10, 0.20, 0.4, (0.08, 0.10), 6.0)), (0.34, *_near(0.10, -0.08, 0.2, (0.03, -0.03), -4.0)),
            (0.42, *_near(-0.02, 0.03, 0.0, (0.0, 0.01), 1.0)), (dur, *HOME)]

    def beat(late):
        return V.flow([(0.16, (-72.0, -10.0, 1.0)), (0.29, (22.0, 18.0, -0.25)), (0.38, (-6.0, -5.0, 0.08)),
                       (0.47, (0.0, 0.0, 0.0))], t - late * K.linear((0.5 - t) / 0.03))
    spin = (1.0 - K.linear(t / 0.46)) ** 2.5
    out = 1.0 - K.back_out((t - 0.18) / 0.26)
    needle = SHEATHED * (1.0 - K.back_out((t - 0.17) / 0.17))
    return K.merge(_body(rig, keys, t), _wings(beat), _light(needle, (540.0 * spin, -540.0 * spin, 720.0 * spin),
                                                             (-0.6 * out, -2.1 * out, -3.4 * out)))


def _cast(rig, t, dur):
    """A lunge and a straight recoil along the needle: the wings draw in and are blown open, the needle darts out, the
    rings run up it and click on by a quarter one after the other."""
    keys = [(0.0, *HOME), (0.033, *_near(thrust=-0.45, aim=(0.01, 0.02))),
            (0.067, *_near(thrust=1.25, aim=(0.0, -0.05))),
            (0.105, *_near(thrust=-1.55, dy=0.10, aim=(0.01, 0.075), roll=2.0)),
            (0.17, *_near(thrust=-0.25, aim=(0.0, 0.015))), (0.235, *_near(thrust=0.22, aim=(0.0, -0.012))),
            (0.32, *_near(thrust=-0.04)), (dur, *HOME)]

    def beat(late):
        return V.flow([(0.0, (0.0, 0.0, 0.0)), (0.035, (30.0, -9.0, 0.7)), (0.085, (-34.0, 20.0, -0.40)),
                       (0.18, (13.0, -8.0, 0.18)), (0.29, (-4.0, 3.0, -0.05)), (0.40, (0.0, 0.0, 0.0))],
                      t - late * K.linear((dur - t) / 0.05))
    turns, slides = [], []
    for i, quarter in enumerate((90.0, -90.0, 90.0)):
        lag = 0.022 * i
        turns.append(quarter * K.back_out((t - 0.05 - lag) / 0.12))
        slides.append(V.flow([(0.033, -0.25), (0.085 + lag, 0.75), (0.20 + lag, -0.12), (0.30 + lag, 0.0)], t)[0]
                      * K.linear(t / 0.033))
    needle = V.flow([(0.0, 0.0), (0.033, -0.8), (0.067, 1.7), (0.13, -0.5), (0.21, 0.12), (0.30, 0.0)], t)[0]
    return K.merge(_body(rig, keys, t), _wings(beat), _light(needle, turns, slides))


TWISTS = ((0.60, 0.80), (0.94, 1.14), (1.28, 1.48))   # when the left hand turns each ring home
SLIPPED = (28.0, 36.0, 24.0)                          # the angle a ring has slipped to when the needle is dark
SAG = (-0.25, -0.55, -0.85)                           # how far it has slid down


def _ring_hand(rig, p, t: float) -> K.Pose:
    """The left finger tips on the rim of the ring they turn, or on the way to the next."""
    keys = [(0.35, (238.0, 2.2, RINGS[0][1], RINGS[0][2]))]
    for (a, b), slip, sag, (_, along, radius) in zip(TWISTS, SLIPPED, SAG, RINGS):
        half = (90.0 - slip) / 2.0
        keys += [(a, (272.0 - half, 0.0, along + sag, radius)), (b, (272.0 + half, 0.0, along, radius)),
                 (b + 0.07, (276.0, 0.8, along + 0.5, radius))]
    keys.append((1.75, (300.0, 3.0, RINGS[2][1], 1.0)))
    az, gap, along, radius = V.flow(keys, t)
    out = Q.rotate(rig.frame(p)[0], _radial(az))
    return V.left_on(rig, p, rig.at(p, "staff", _on(along)) + out * (radius + 0.18 + gap), out, FOREARM, reach=6.3)


def _recharge(rig, t, dur):
    """The needle goes dark and the wings fold; the left hand turns ring after ring home; the needle shoots out, the
    wings beat once, and with a fencer's salute the staff comes back to the line."""
    grip, aim = np.array([-4.4, -6.9, 14.6]), np.array([0.30, 0.84, 0.42])
    keys = [(0.0, *HOME), (0.08, *_near(0.0, 0.15, -0.3, (0.0, 0.04))), (0.46, grip, aim, -8.0)]
    for i, (a, b) in enumerate(TWISTS):
        low = np.array([-0.10, -0.30, 0.10]) * i
        keys += [(a, grip + low, aim, -9.0),
                 (b - 0.05, grip + low + (-0.10, -0.06, 0.0), aim + (-0.02, 0.0, 0.02), -3.0)]
    keys += [(1.60, grip + (0.1, -1.0, 0.3), aim + (0.0, 0.0, -0.05), -10.0),
             (1.74, grip + (0.2, 0.5, 0.2), (0.12, 0.95, 0.25), 8.0),
             (2.02, *_near(-0.35, 0.45, 0.0, (-0.05, 0.22), 12.0)),
             (2.16, *_near(0.08, -0.15, 0.5, (0.01, -0.05), -3.0)), (2.28, *_near(0.0, 0.03, 0.0)), (dur, *HOME)]

    def beat(late):
        return V.flow([(0.05, (0.0, 0.0, 0.0)), (0.36, (-74.0, -12.0, 1.0)), (1.58, (-78.0, -14.0, 1.0)),
                       (1.72, (48.0, 26.0, -0.35)), (1.88, (10.0, -18.0, 0.10)), (2.04, (-8.0, 8.0, -0.05)),
                       (2.22, (0.0, 0.0, 0.0))], t - late * K.linear((2.3 - t) / 0.05))
    loose = K.smooth((t - 0.08) / 0.32)
    turns, slides = [], []
    for (a, b), slip, sag in zip(TWISTS, SLIPPED, SAG):
        home = K.smooth((t - a) / (b - a))
        turns.append(slip * loose + (90.0 - slip) * home)
        slides.append(sag * loose * (1.0 - home) + V.flow([(1.62, 0.0), (1.72, 0.5), (1.88, -0.1), (2.0, 0.0)], t)[0])
    needle = SHEATHED * (K.ease_in((t - 0.06) / 0.24) - K.back_out((t - 1.60) / 0.16))
    body = K.merge(_body(rig, keys, t), _wings(beat), _light(needle, turns, slides))
    seen = K.track([(0.24, 0.0), (0.56, 1.0, K.ease_out), (1.50, 1.0), (1.78, 0.0, K.ease_in)], t)
    return K.raise_left(body, _ring_hand(rig, body, t), seen) if seen > 0.0 else body


def _inspect(rig, t, dur):
    """Sighted along the needle through the star; then upright before the face, the wings raised like a coat of arms and
    the rings whirling; a cut through the air and back on guard."""
    keys = [(0.0, *HOME), (0.12, *_near(0.0, -0.2, -0.2, (0.0, -0.03))),
            (0.55, (-1.3, -4.7, 11.6), (0.02, 0.23, 1.0), 0.0), (1.15, (-1.2, -4.6, 11.8), (0.01, 0.22, 1.0), 0.0),
            (1.80, (-2.6, -7.3, 14.2), (0.10, 0.88, 0.46), 8.0), (2.65, (-2.7, -7.1, 14.0), (0.13, 0.87, 0.48), -10.0),
            (2.93, (-3.2, -6.2, 15.0), (-0.42, 0.88, 0.22), -30.0), (3.22, *_near(1.4, 0.1, 2.4, (0.65, 0.10), 20.0)),
            (3.50, *_near(-0.3, 0.05, 0.2, (-0.08, 0.05), -4.0)), (3.75, *_near(0.03, -0.05, 0.0, (0.01, -0.01), 1.0)),
            (dur, *HOME)]

    def beat(late):
        return V.flow([(0.0, (0.0, 0.0, 0.0)), (0.5, (-6.0, -4.0, 0.0)), (0.80, (10.0, 9.0, -0.2)),
                       (1.15, (-4.0, -5.0, 0.0)), (1.72, (24.0, 22.0, -0.30)), (2.05, (4.0, -16.0, 0.12)),
                       (2.32, (22.0, 17.0, -0.25)), (2.66, (12.0, 3.0, -0.05)), (2.95, (30.0, -10.0, 0.6)),
                       (3.25, (-22.0, 14.0, -0.3)), (3.50, (6.0, -4.0, 0.05)), (3.75, (0.0, 0.0, 0.0))],
                      t - late * K.linear((dur - t) / 0.2))
    whirl = V.flow([(0.4, 0.0), (1.2, 30.0), (2.2, 420.0), (3.2, 720.0)], t)[0]
    return K.merge(_body(rig, keys, t), _wings(beat), _light(0.0, (whirl, -whirl, 1.5 * whirl)))


def _hung(clip, breeze: float = 0.0):
    """A clip with the lantern, a pendulum on its hook."""
    return V.swinging(clip, "lantern", 1.5, 0.2, breeze)


ANIMS = K.clips(idle=(IDLE_SECONDS, _hung(_idle, 3.0)), draw=_hung(_draw), cast=(CAST_SECONDS, _hung(_cast)),
                recharge=(RECHARGE_SECONDS, _hung(_recharge)), inspect=(INSPECT_SECONDS, _hung(_inspect)))
EVENTS = [("cast", 2, "cast_release")]
