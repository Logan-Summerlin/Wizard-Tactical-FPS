"""Frostshard Staff, the SMG: white birch bound in silver, and on it a flower that froze as it opened: six big petals of
cut ice round a spike, in a calyx of midnight enamel. Quick and light: the flower clicks round a notch with every cast.
No joint can scale, so a spent petal folds upright and sinks into the calyx, where it cannot be seen."""

import math

import numpy as np

from .. import models as M, quat as Q
from . import kit as K, motion as V, paint as X

NAME = "v_frostshard_staff"
CAST_INTERVAL = 0.3        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.6     # length the recharge clip is authored at
LEFT_HAND = True
IDLE_SECONDS = 4.0
INSPECT_SECONDS = 4.0
WORLD_REACH = 16.0

# Distances along the grip axis from the grip point G (inches).
CALYX = 5.9                # where the shaft swells into the calyx
HUB = 8.4                  # the calyx's mouth: the petals' feet, the joint they turn on
CHARM_ALONG = 4.75         # the loose silver ring with the snowflake
PETALS = 6
NOTCH = 360.0 / PETALS     # one click of the flower: it looks the same after it
PETAL_LEN = 3.45
PETAL_FOOT = 0.50          # distance of a petal's foot from the axis
SPLAY = 53.0               # angle of a petal to the axis
SPIKE_LEN = 5.6            # the spike in the middle: the focus the shards leave from
SUNK = 3.5                 # how far a spent petal or the spike is pulled down

_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))
_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)
_HUB = _G + _D * HUB


def _radial(az: float) -> np.ndarray:
    a = math.radians(az)
    return _UP * math.cos(a) + _SIDE * math.sin(a)


_EYE = _G + _D * (CHARM_ALONG - 0.1) + _radial(285.0) * 0.90      # the ring's eye, from which the snowflake hangs
JOINTS = [("flower", "staff", tuple(_HUB)), *[(f"petal_{k}", "flower", tuple(_HUB)) for k in range(PETALS)],
          ("spike", "flower", tuple(_HUB)), ("charm", "staff", tuple(_EYE))]

RECTS = {
    "neck": (0, 512, 256, 256),     # the birch between hand and calyx, frost creeping down from the top
    "calyx": (256, 512, 256, 128),  # midnight enamel with silver frost ferns, the mouth at the top
    "ice": (0, 768, 128, 256),      # a petal, tip at the top, its ridge at u = 0.5
    "flake": (256, 640, 128, 128),  # the snowflake charm
}

SILVER = X.Tone((204, 214, 238), dark=(132, 144, 192), light=(248, 252, 255), pen=(38, 44, 82))
ENAMEL = X.Tone((44, 66, 138), dark=(28, 40, 96), light=(92, 130, 212), pen=(16, 20, 54))
BIRCH = X.Tone((240, 236, 230), dark=(186, 186, 204), light=(255, 255, 255), pen=(58, 54, 72))
ICE = X.Gem((34, 104, 206), (112, 206, 252), (214, 246, 255))
WHITE = (255, 255, 255)

PALETTE = {
    "wood": BIRCH, "wrap": X.Tone((58, 82, 160)), "metal": SILVER, "trim": ENAMEL, "crystal": ICE,
    "sleeve": X.Tone((58, 72, 118)), "glove": X.Tone((112, 132, 176)), "glove_trim": X.Tone((52, 76, 156)),
    "glove_metal": SILVER, "glove_gem": ICE, "stitch": (232, 242, 255), "ink": (24, 30, 62), "ink_glow": (64, 104, 188),
}


def _petal_az(k: int) -> float:
    return NOTCH * k


def _petal_dir(k: int) -> np.ndarray:
    a = math.radians(SPLAY)
    return _D * math.cos(a) + _radial(_petal_az(k)) * math.sin(a)


def _shaft(s) -> None:
    """Birch, slim above the hand, an icicle in a silver shoe at its lower end."""
    s.lathe([(-24.0, 0.62), (-14.0, 0.60), (-8.0, 0.63), (-3.0, 0.58), (2.9, 0.55)], "wood", sides=20)
    s.wrap(-2.9, 2.5, 0.62)
    s.lathe([(2.9, 0.54), (3.0, 0.53), (4.0, 0.50), (4.5, 0.55), (5.0, 0.50), (5.5, 0.52), (CALYX + 0.3, 0.62)],
            "neck", sides=22)
    s.lathe([(2.38, 0.62), (2.46, 0.86), (2.62, 0.90), (2.72, 0.74), (2.84, 0.80), (2.94, 0.68), (3.0, 0.52)], "metal")
    s.lathe([(-25.6, 0.30), (-25.0, 0.66), (-24.4, 0.70), (-24.0, 0.84), (-23.3, 0.86), (-23.1, 0.62)], "metal")
    s.cut(s.at(-26.6), -s.rig.d, 0.50, 3.4, "crystal", sides=6, waist=0.25, crown=0.35)
    for along, az, size in ((3.75, 318.0, 0.9), (4.15, 350.0, 0.6), (3.95, 285.0, 0.55), (5.35, 60.0, 0.6),
                            (4.2, 120.0, 0.8)):
        out = s.radial(az) * 0.75 + s.rig.d * 0.6
        s.cut(s.at(along, 0.52, az) + out * 0.30 * size, out, 0.17 * size, 1.15 * size, "crystal", sides=5, upto=0)


def _calyx(s) -> None:
    """The cup the flower grows from, on its joint, and six silver sepals that run down the shaft as roots."""
    s.lathe([(CALYX, 0.58), (6.3, 0.78), (6.8, 0.98), (7.4, 1.08), (8.0, 1.04), (HUB, 0.94)], "calyx", "flower",
            sides=24)
    s.lathe([(HUB - 0.08, 0.92), (HUB + 0.02, 1.10), (HUB + 0.14, 1.08), (HUB + 0.16, 0.90)], "metal", "flower",
            sides=24)
    s.lathe([(HUB + 0.16, 0.90), (HUB - 0.20, 0.50), (HUB - 0.25, 0.0)], "trim", "flower", sides=16)
    for k in range(PETALS):
        az = _petal_az(k) + NOTCH / 2.0
        path = [s.at(6.0, 0.72, az), s.at(6.8, 1.04, az), s.at(7.7, 1.16, az), s.at(8.5, 1.34, az), s.at(9.1, 1.86, az)]
        s.blade(path, [0.10, 0.30, 0.36, 0.24, 0.0], 0.20, "metal", "flower", face=s.radial(az))
    for k in range(3):
        az = 120.0 * k + 30.0
        path = [s.at(CALYX + 0.35 - 0.72 * i, 0.70 - 0.05 * min(i, 3), az + 26.0 * i) for i in range(4)]
        s.sweep(path, [0.20, 0.15, 0.10, 0.0], "metal", "staff", sides=6, up=s.radial(az), upto=1)
    s.lathe([(CALYX - 0.35, 0.56), (CALYX - 0.28, 0.80), (CALYX - 0.05, 0.86), (CALYX + 0.12, 0.74)], "metal")


def _petal(s, k: int) -> None:
    """A petal of ice on its joint: one big faceted blade with a spine, two splinters beside its foot."""
    az, joint, out = _petal_az(k), f"petal_{k}", _petal_dir(k)
    foot = _HUB + _radial(az) * PETAL_FOOT
    path = [foot, foot + out * (0.52 * PETAL_LEN), foot + out * PETAL_LEN + _D * 0.35]
    s.blade([path[0], path[1], path[2]], [0.22, 0.84, 0.0], 0.46, "ice", joint, face=_radial(az), v=(1.0, 0.0),
            curve=False)
    side = np.cross(_D, _radial(az))
    for sign, long, turn in ((1.0, 1.75, 0.50), (-1.0, 1.35, 0.62)):
        way = Q.normalize(out + side * (sign * turn) + _D * 0.35)
        s.cut(foot + way * (0.5 * long + 0.1), way, 0.17, long, "crystal", joint, sides=5, waist=0.5, crown=0.62,
              upto=0)


def _spike(s) -> None:
    """The spike: a long six-sided crystal with splinters round its foot."""
    s.cut(_HUB + _D * (SPIKE_LEN / 2.0 - 0.5), _D, 0.42, SPIKE_LEN, "crystal", "spike", sides=6, waist=0.42, crown=0.6)
    for k in range(3):
        way = Q.normalize(_D + _radial(120.0 * k + 90.0) * 0.32)
        s.cut(_HUB + way * 1.2, way, 0.26, 3.2, "crystal", "spike", sides=5, upto=1)


def _charm(s) -> None:
    """A ring round the neck; on the player's side a snowflake hangs from it on a chain."""
    s.torus(s.at(CHARM_ALONG) - s.rig.up * 0.10, s.rig.d + s.rig.up * 0.10, 0.80, 0.075, "metal")
    s.chain([_EYE, _EYE + V.DOWN * 0.75], 0.13, 0.035, "metal", "charm", upto=0)
    face = np.array([0.0, 0.0, -1.0])
    star = [(r * math.sin(math.radians(30.0 * k)), r * math.cos(math.radians(30.0 * k)))
            for k, r in enumerate((0.62, 0.27) * 6)]
    middle = _EYE + V.DOWN * 1.35
    s.plate(star, 0.12, "flake", middle, (-1.0, 0.0, 0.0), -V.DOWN, "charm", bevel=0.05, edge="metal", upto=0)
    s.cut(middle + face * 0.05, face, 0.15, 0.26, "crystal", "charm", sides=6, upto=0)
    s.cut(middle + V.DOWN * 0.95, V.DOWN, 0.10, 0.62, "crystal", "charm", sides=5, upto=0)


def build(s):
    """The object in the hand; returns the focus tip's offset from the grip."""
    _shaft(s)
    _calyx(s)
    for k in range(PETALS):
        _petal(s, k)
    _spike(s)
    _charm(s)
    return s.rig.d * (HUB + SPIKE_LEN - 0.5)


def paint(atlas, rng) -> None:
    _paint_birch(atlas, rng)
    _paint_calyx(atlas)
    _paint_ice(atlas)
    _paint_shards(atlas)
    _paint_flake(atlas)


def _paint_birch(atlas, rng) -> None:
    """White bark with black dashes across it and dark eyes; on the neck frost creeps down in fingers."""
    for name, rows, dashes in (("wood", 34.0, 46), ("neck", 5.0, 15)):
        u, v = K.uv(atlas, name)
        img = X.mix(X.flat(u, BIRCH.base), BIRCH.dark, X.edge(u + 0.02 * np.sin(v * 3.0 * rows), 0.62, 0.005)
                    * X.edge(-u, -0.95, 0.004))
        for _ in range(dashes):
            cu, cv, half = rng.uniform(0.0, 0.95), rng.uniform(0.0, 1.0), rng.uniform(0.03, 0.10)
            t = np.abs(u - cu) / half
            img = X.mix(img, BIRCH.pen,
                        X.edge(np.sqrt(np.clip(1.0 - t, 0.0, 1.0)) * 0.10 - np.abs(v - cv) * rows, 0.0, 0.02))
        for _ in range(3):
            cu, cv = rng.uniform(0.1, 0.9), rng.uniform(0.45, 0.95)
            r = np.hypot((u - cu) / 0.07, (v - cv) * rows / 0.22) + 0.5 * np.clip((v - cv) * rows, 0.0, 1.0)
            img = X.mix(img, BIRCH.pen, X.edge(-np.abs(r - 0.85), -0.24, 0.05))
        atlas.put(name, img, spec=0.0, detail=0.5)
    u, v = K.uv(atlas, "neck")
    reach = 0.30 + 0.16 * np.sin(u * 2.0 * math.pi * 3.0) + 0.10 * np.sin(u * 2.0 * math.pi * 7.0 + 1.0)
    frost, rim = X.edge(reach - v, 0.0, 0.008), X.edge(reach + 0.035 - v, 0.0, 0.008)
    img = X.mix(atlas.img[K.T._region(atlas.rects["neck"])], (120, 196, 240), rim)
    img = X.mix(img, (206, 240, 255), frost)
    img = X.mix(img, WHITE, frost * X.edge(np.sin(u * 40.0 + 30.0 * v), 0.80, 0.03))
    atlas.put("neck", img, spec=0.0, detail=0.5)


def _paint_calyx(atlas) -> None:
    """Enamel with a fern of frost under every petal, a silver bead at the mouth."""
    u, v = K.uv(atlas, "calyx")
    img = X.mix(X.flat(u, ENAMEL.base), ENAMEL.dark, X.edge(v, 0.62, 0.01))
    x, y = ((u * PETALS + 0.5) % 1.0) - 0.5, 1.0 - v  # u = 0 lies under a petal
    fern = np.zeros_like(u)
    for at in np.linspace(0.18, 0.68, 5):
        half = 0.30 * (1.0 - 0.9 * abs(at - 0.36))
        lean = y - at - 0.42 * np.abs(x)
        fern = np.maximum(fern, X.edge(0.030 * (1.0 - np.abs(x) / half) - np.abs(lean), 0.0, 0.006))
    fern = np.maximum(fern, X.edge(0.028 * (1.0 - y / 0.92) - np.abs(x), 0.0, 0.006))
    img = X.mix(img, (190, 226, 255), fern)
    for at, half, tone in ((0.06, 0.07, SILVER.pen), (0.06, 0.05, SILVER.base), (0.045, 0.02, SILVER.light)):
        img = X.mix(img, tone, X.edge(-np.abs(v - at), -half, 0.008))
    atlas.put("calyx", img, spec=0.5, detail=0.5)
    atlas.masks("calyx")[..., 1] = 0.6 * fern


def _paint_ice(atlas) -> None:
    """Six facets in flat blues with white edges, deep at the root, two slanted reflections, a frozen flaw."""
    u, v = K.uv(atlas, "ice")
    x, y = (u - 0.5) * 2.0, 1.0 - v          # -1..1 across, 0 at the foot, 1 at the tip
    left = x < 0.0
    girdle = 0.52 + 0.16 * (1.0 - np.abs(x)) * np.where(left, 1.0, -1.0)
    upper = y > girdle
    img = X.flat(u, (92, 186, 246))
    for where, colour in ((left & upper, (190, 238, 255)), (~left & upper, (104, 198, 252)),
                          (left & ~upper, (84, 174, 246)), (~left & ~upper, (42, 118, 220))):
        img = X.mix(img, colour, where.astype(np.float32))
    img = X.mix(img, (26, 76, 180), X.edge(0.24 + 0.10 * np.where(left, x, -0.6 * x) - y, 0.0, 0.006))
    img = X.mix(img, (232, 251, 255), X.edge(y + 0.35 * x, 0.80, 0.006) * left)
    ridge = np.minimum(np.abs(x), np.abs(y - girdle) * 1.7)
    img = X.mix(img, WHITE, X.edge(-ridge, -0.045, 0.012))
    img = X.mix(img, (232, 251, 255), X.edge(np.abs(x), 0.90, 0.02))
    for at, half in ((0.40, 0.035), (0.50, 0.014)):
        img = X.mix(img, WHITE, X.edge(half - np.abs(y - 0.55 * x - at + 0.05), 0.0, 0.005) * X.edge(x, 0.14, 0.02)
                    * X.edge(-x, -0.72, 0.02))
    atlas.put("ice", img, spec=0.0, illum=0.8, detail=0.5)


def _paint_shards(atlas) -> None:
    """The spike and the splinters: six flat facets, a step deeper toward the foot, white along the edges."""
    u, v = K.uv(atlas, "crystal")
    steps = [(22, 70, 172), (48, 128, 226), (104, 198, 252), (176, 234, 255), (236, 252, 255)]
    tone = np.array([3, 1, 2, 4, 2, 1])[np.minimum((u * 6.0).astype(int), 5)]
    tone = np.clip(tone - (v > 0.60 + 0.07 * (np.floor(u * 6.0) % 2)) - (v > 0.86), 0, 4)
    img = np.array([X.C.rgb(c) for c in steps], np.float32)[tone]
    side = np.minimum((u * 6.0) % 1.0, 1.0 - (u * 6.0) % 1.0)
    atlas.put("crystal", X.mix(img, WHITE, X.edge(-side, -0.055, 0.012)), spec=0.0, illum=0.85, detail=0.5)


def _paint_flake(atlas) -> None:
    """A snowflake cut into silver, six arms with two pairs of barbs."""
    u, v = K.uv(atlas, "flake")
    x, y = (u - 0.5) * 2.0, (v - 0.5) * 2.0
    a = (np.arctan2(y, x) + math.pi / 6.0) % (math.pi / 3.0) - math.pi / 6.0
    r = np.hypot(x, y)
    along, off = r * np.cos(a), np.abs(r * np.sin(a))
    line = np.minimum(off, np.minimum(np.abs(along - 0.40 - off), np.abs(along - 0.62 - off)) + 9.0 * (off > 0.2))
    img = X.mix(X.flat(u, SILVER.base), SILVER.dark, X.edge(x + y, 0.0, 0.01))
    img = X.mix(img, ENAMEL.dark, X.edge(-line, -0.085, 0.012))
    img = X.mix(img, (196, 238, 255), X.edge(-line, -0.045, 0.012))
    atlas.put("flake", img, spec=0.3, detail=0.5)


# ---- clips ----

HOME = (_G + (-0.65, -0.65, 0.2), _D, 0.0)      # where the grip is held, the way the staff points, its roll
FOREARM = (-0.40, 0.86, 0.20)                   # the left forearm comes up from below the screen


def _flower(t: float, turn: float = 0.0, grown=1.0, splay=0.0, spike: float = 0.0) -> K.Pose:
    """The flower turned by `turn` degrees, its petals (one value or one per petal) grown out of the calyx (0 = sunk,
    1 = open) and bent open by `splay` degrees more, the spike moved along by `spike` inches. At rest the petals open
    and close a little, one after the other round the flower."""
    grown = np.broadcast_to(grown, PETALS)
    splay = splay + 2.5 * np.sin(2.0 * math.pi * (t / 2.0 - np.arange(PETALS) / PETALS - turn / 360.0))
    rot, move = {"flower": Q.axis_angle(_D, turn)}, {"spike": _D * spike}
    for k in range(PETALS):
        out = _radial(_petal_az(k))
        fold = Q.between(_petal_dir(k), _D)
        upright = -Q.rotate(fold, out * PETAL_FOOT)
        s = min(1.4, max(0.0, (grown[k] - 0.5) / 0.5))
        rot[f"petal_{k}"] = Q.chain(Q.axis_angle(np.cross(_D, out), splay[k]), Q.slerp(fold, Q.IDENTITY, s))
        move[f"petal_{k}"] = (upright - _D * SUNK * (1.0 - min(1.0, max(0.0, grown[k]) / 0.5))) * max(0.0, 1.0 - s)
    return rot, move


def _breath(t: float) -> K.Pose:
    return K.breathe(t, IDLE_SECONDS, lift=0.08, pitch=0.45, yaw=0.3)


def _body(rig, keys, t: float) -> K.Pose:
    """The staff held through keys (time, grip, aim, roll), over the breath of idle's first frame."""
    return K.add(V.path(rig, keys, t), _breath(0.0))


def _idle(rig, t, dur):
    """A light breath; the flower turns one notch per loop and its petals stir in the draught."""
    return K.merge(K.add(V.path(rig, [(0.0, *HOME)], t), _breath(t)), _flower(t, NOTCH * t / dur))


def _near(dx=0.0, dy=0.0, dz=0.0, aim=(0.0, 0.0, 0.0), roll=0.0) -> tuple:
    """A key near the hold: the grip moved, the head's direction bent and the staff rolled."""
    return _G + (-0.65 + dx, -0.65 + dy, 0.2 + dz), Q.normalize(_D + np.asarray(aim)), roll


def _draw(rig, t, dur):
    """Whipped up from below in an arc from the right, a quarter turn in the fingers; the bud springs open late."""
    keys = [(0.0, *_near(-3.0, -6.2, -2.5, (0.25, -0.45, 0.0), -80.0)),
            (0.11, *_near(-1.9, -2.6, -0.8, (0.10, -0.10, 0.0), -60.0)),
            (0.27, *_near(0.35, 0.75, 0.5, (0.06, 0.24, 0.0), 14.0)),
            (0.38, *_near(-0.05, -0.18, -0.1, (0.0, -0.05, 0.0), -5.0)), (dur, *HOME)]
    grown = [K.track([(0.0, 0.0), (0.17 + 0.018 * k, 0.12), (0.31 + 0.018 * k, 1.16, K.ease_out), (0.44, 1.0)], t)
             for k in range(PETALS)]
    spike = K.track([(0.0, -SUNK), (0.18, -SUNK), (0.29, 0.5, K.ease_out), (0.40, 0.0)], t)
    turn = K.track([(0.0, -150.0), (0.2, -130.0), (0.42, 0.0, K.back_out)], t)
    return K.merge(_body(rig, keys, t), _flower(0.0, turn, grown, spike=spike))


def _cast(rig, t, dur):
    """A flick of the wrist: back for a frame, a stab down-range, the head thrown up; the spike flies off and grows
    again while the flower clicks round to the next petal."""
    keys = [(0.0, *HOME), (0.030, *_near(-0.10, -0.05, -0.55, (0.03, 0.10, 0.0), 5.0)),
            (0.067, *_near(0.45, 0.55, 1.75, (-0.07, -0.24, 0.0), -7.0)),
            (0.115, *_near(0.10, 0.25, -0.55, (0.02, 0.09, 0.0), 6.0)),
            (0.19, *_near(-0.05, -0.12, 0.12, (0.0, -0.02, 0.0), -2.0)), (dur, *HOME)]
    spike = K.track([(0.0, 0.0), (0.030, -0.6), (0.067, 1.5, K.ease_in), (0.10, -SUNK, K.linear), (0.14, -SUNK),
                     (0.24, 0.25, K.ease_out), (dur, 0.0)], t)
    open_by = [V.flow([(0.0, 0.0), (0.030, -13.0), (0.080 + 0.006 * k, 19.0), (0.15 + 0.008 * k, -7.0),
                      (0.22 + 0.006 * k, 2.0), (dur, 0.0)], t)[0] for k in range(PETALS)]
    turn = NOTCH * K.back_out((t - 0.085) / 0.13)
    return K.merge(_body(rig, keys, t), _flower(0.0, turn, 1.0, np.array(open_by), spike))


PLANT = ((-2.5, -6.5, 13.8), (0.04, 0.88, 0.47))    # the grip and the way the staff points while it is wound up
STROKES = (0.64, 1.0, 1.36)                         # when the left hand turns the calyx on by a notch
STROKE = 0.17


def _wound(t: float) -> float:
    """How many notches the calyx has been turned."""
    return sum(K.back_out((t - at) / STROKE) for at in STROKES)


def _calyx_hand(rig, p, t: float) -> K.Pose:
    """The left palm on the calyx: it turns it on by a notch, slips back and takes hold again."""
    keys = [(0.5, (250.0, 1.6))]
    for at in STROKES:
        keys += [(at, (246.0, 0.0)), (at + STROKE, (306.0, 0.0)), (at + STROKE + 0.10, (276.0, 0.55))]
    az, gap = V.flow([*keys[:-1], (STROKES[-1] + STROKE + 0.2, (322.0, 2.6))], t)
    staff, _ = rig.frame(p)
    out = Q.rotate(staff, _radial(az))
    point = rig.at(p, "staff", _G + _D * 7.3) + out * (1.05 + gap)
    return V.left_on(rig, p, point, out, FOREARM)


def _recharge(rig, t, dur):
    """The spent petals shiver and sink; the staff is stood up and the left hand winds the calyx on three times, two
    petals springing out with every notch; then the spike shoots up and the staff is swung home."""
    kick = [k for at in STROKES for k in ((at, (0.0, 0.0)), (at + 0.07, (-7.0, -0.16)),
                                          (at + STROKE + 0.08, (0.0, 0.0)))]
    roll, sag = V.flow(kick, t)
    grip, aim = PLANT
    keys = [(0.0, *HOME), (0.09, *_near(0.0, -0.25, 0.2, (0.02, -0.09, 0.0), -6.0)),
            (0.24, *_near(0.7, 0.7, 0.2, (-0.02, 0.38, 0.0), 14.0)), (0.52, grip, aim, 0.0), (1.53, grip, aim, 6.0),
            (1.68, (-2.3, -5.7, 13.4), (0.0, 0.93, 0.30), 16.0),
            (1.95, (-4.9, -5.4, 12.2), (-0.16, 0.80, 0.62), -36.0),
            (2.17, *_near(0.35, 0.40, 0.3, (0.08, 0.05, 0.0), 6.0)),
            (2.36, *_near(-0.04, -0.17, -0.1, (0.0, -0.02, 0.0), -3.0)), (dur, *HOME)]
    body = K.add(_body(rig, keys, t), K.pose({"staff": K.spin(rig, roll)}, {"root": (0.0, sag, 0.0)}))
    grown = []
    for k in range(PETALS):
        out = STROKES[k // 2] + 0.05 + 0.05 * (k % 2)
        grown.append(K.track([(0.10 + 0.02 * k, 1.0), (0.20 + 0.02 * k, 0.45, K.ease_in), (0.32 + 0.02 * k, 0.0),
                              (out, 0.0), (out + 0.05, 0.4, K.ease_in), (out + 0.12, 1.22, K.ease_out),
                              (out + 0.22, 1.0)], t))
    spike = K.track([(0.08, 0.0), (0.26, -SUNK, K.ease_in), (1.50, -SUNK), (1.61, 1.0, K.ease_out), (1.78, 0.0)], t)
    shiver = 5.0 * math.sin(t * 2.0 * math.pi * 13.0) * max(0.0, 1.0 - abs(t - 0.14) / 0.14)
    splay = shiver + V.flow([(1.5, 0.0), (1.62, 15.0), (1.8, -8.0), (1.98, 3.0), (2.15, 0.0)], t)[0]
    body = K.merge(body, _flower(0.0, NOTCH * _wound(t), np.array(grown), splay, spike))
    seen = K.track([(0.22, 0.0), (0.56, 1.0, K.ease_out), (1.56, 1.0), (1.86, 0.0, K.ease_in)], t)
    return K.raise_left(body, _calyx_hand(rig, body, t), seen) if seen > 0.0 else body


def _inspect(rig, t, dur):
    """The flower raised to the light and its face turned to the player; the left hand sets it spinning, it opens wide
    as it whirls and clicks to a stop; home."""
    keys = [(0.0, *HOME), (0.14, *_near(0.0, -0.3, 0.1, (0.0, -0.06, 0.0), 8.0)),
            (0.62, (-5.6, -6.6, 17.0), (0.36, 0.86, 0.12), -40.0),
            (1.25, (-5.0, -6.2, 18.0), (0.44, 0.72, -0.52), 15.0),
            (1.80, (-4.9, -6.1, 17.8), (0.46, 0.70, -0.56), 24.0),
            (1.95, (-5.1, -6.3, 18.0), (0.40, 0.74, -0.50), 20.0),
            (2.75, (-5.6, -6.6, 16.6), (0.40, 0.84, -0.12), 46.0),
            (3.30, *_near(0.8, 0.9, 1.0, (0.10, 0.34, 0.0), 24.0)),
            (3.66, *_near(0.0, -0.25, 0.0, (0.0, -0.05, 0.0), -5.0)), (dur, *HOME)]
    body = _body(rig, keys, t)
    turn = V.flow([(1.80, 0.0), (1.88, 50.0), (2.3, 490.0), (2.9, 655.0), (3.15, 660.0)], t)[0]
    splay = V.flow([(1.84, 0.0), (2.05, 17.0), (2.4, 12.0), (2.9, -9.0), (3.1, 3.0), (3.3, 0.0)], t)[0]
    body = K.merge(body, _flower(0.0, turn, 1.0, splay, 0.0))
    seen = K.track([(1.30, 0.0), (1.70, 1.0, K.ease_out), (1.92, 1.0), (2.25, 0.0, K.ease_in)], t)
    if seen <= 0.0:
        return body
    sweep, off = V.flow([(1.4, (-62.0, 1.8)), (1.74, (-48.0, 0.3)), (1.80, (-40.0, 0.0)), (1.90, (-4.0, 0.1)),
                         (2.06, (6.0, 1.6))], t)
    staff, _ = rig.frame(body)
    side = Q.rotate(staff, _radial(270.0 + sweep))
    tip = rig.at(body, "flower", _HUB + _D * 1.7) + side * (2.5 + off)
    return K.raise_left(body, V.left_on(rig, body, tip, side, (-0.30, 0.93, 0.20), reach=6.3), seen)


ANIMS = K.clips(idle=(IDLE_SECONDS, V.swinging(_idle, "charm", breeze=3.0)), draw=V.swinging(_draw, "charm"),
                cast=(CAST_INTERVAL, V.swinging(_cast, "charm")),
                recharge=(RECHARGE_SECONDS, V.swinging(_recharge, "charm")),
                inspect=(INSPECT_SECONDS, V.swinging(_inspect, "charm")))
EVENTS = [("cast", 2, "cast_release")]
