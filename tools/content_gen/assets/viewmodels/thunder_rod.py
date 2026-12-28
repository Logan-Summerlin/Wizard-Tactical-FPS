"""Thunder Rod, the Storm school's hand cannon: the thunder god's drum on a short iron haft. The drum's skin bears three
commas of light, claws of black iron grow from its rim round a ball of lightning, and it sits on a spring of copper
that takes the kick. Every shot turns it by a third."""

import math

import numpy as np

from .. import models as M, quat as Q
from . import kit as K, motion as V, paint as X

NAME = "v_thunder_rod"
CAST_INTERVAL = 0.6         # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.2      # length the recharge clip is authored at
IDLE_SECONDS = 4.0
CAST_SECONDS = 0.6
INSPECT_SECONDS = 4.0
LEFT_HAND = True
WORLD_AXES = K.WAND_AXES
WORLD_SCALE = 1.35

# Stations along the grip axis, inches from the grip point G.
SPRING = (2.7, 4.5)         # the copper turns between the guard and the drum
DRUM = 5.0                  # the drum's skin, which faces the player
DRUM_R = 1.86
CORE_AT = 9.0               # the ball of lightning in the claws
CORE_R = 0.78
SINK = 2.5                  # how far the spent core sinks into the drum
MUZZLE = 11.2               # the claws' points: the focus tip
CLAW_AZ = (0.0, 120.0, 240.0)
HINGE = (6.0, 1.45)         # where a claw turns: along the axis and out from it
NOTCH = 120.0               # one shot turns the drum by this
FRAME = 1.0 / K.FPS

_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))
_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)


def _radial(az: float) -> np.ndarray:
    a = math.radians(az)
    return _UP * math.cos(a) + _SIDE * math.sin(a)


JOINTS = [("head", "staff", tuple(_G + _D * SPRING[1])), ("drum", "head", tuple(_G + _D * DRUM)),
          *[(f"claw_{k}", "drum", tuple(_G + _D * HINGE[0])) for k in range(3)],
          ("core", "head", tuple(_G + _D * CORE_AT)), ("arcs", "core", tuple(_G + _D * CORE_AT))]

RECTS = {
    "skin": (0, 512, 256, 256),         # the drum's skin from behind, laid flat
    "rim": (0, 768, 256, 64),           # round the drum: iron between two rows of copper studs
    "coil": (0, 832, 64, 32),           # copper wire: u round the wire
    "arc": (64, 832, 64, 64),           # a bolt of lightning, edge to edge
    "core": (128, 832, 64, 64),         # the ball of lightning
    "claw": (256, 512, 64, 256),        # a claw, root at the top: iron with a vein of light
}

IRON = X.Tone((62, 66, 86), dark=(38, 38, 58), light=(134, 144, 172), pen=(14, 12, 26))
COPPER = X.Tone((222, 124, 66), dark=(150, 66, 50), light=(255, 196, 134), pen=(74, 26, 28))
DEEP, VOLT, WHITE = (22, 78, 190), (84, 190, 255), (226, 248, 255)

PALETTE = {
    "wood": IRON, "wrap": X.Tone((72, 44, 52)), "metal": IRON, "trim": COPPER, "crystal": X.Gem(DEEP, VOLT, WHITE),
    "sleeve": X.Tone((48, 52, 76)), "glove": X.Tone((118, 72, 58)), "glove_trim": X.Tone((58, 72, 122)),
    "glove_metal": COPPER, "glove_gem": X.Gem(DEEP, VOLT, WHITE), "stitch": (246, 196, 132),
    "ink": (22, 16, 30), "ink_glow": (88, 118, 178),
}


# ---- the object ----

def _haft(s) -> None:
    """The pommel, the grip, the guard with its three horns and the core that the drum turns on."""
    s.lathe([(-4.7, 0.0), (-4.45, 0.40), (-4.2, 0.46), (-4.05, 0.72), (-3.6, 0.98), (-3.15, 0.92), (-2.95, 0.70),
             (-2.6, 0.58)], "metal", sides=8, smooth=30.0)
    s.torus(s.at(-3.62), _D, 0.96, (0.09, 0.16), "trim", steps=20)
    s.wrap(-2.75, 2.1, 0.63)
    s.lathe([(2.0, 0.60), (2.1, 0.86), (2.35, 0.98), (2.6, 0.90), (2.72, 0.62)], "metal", sides=20)
    s.torus(s.at(2.36), _D, 0.98, (0.08, 0.13), "trim", steps=24, upto=1)
    s.lathe([(2.6, 0.42), (6.4, 0.42)], "metal", sides=10)
    for az in (60.0, 180.0, 300.0):
        s.blade([s.at(2.35, 0.9, az), s.at(2.2, 1.30, az), s.at(2.75, 1.70, az)], [0.30, 0.24, 0.0], 0.26, "metal",
                face=np.cross(_D, _radial(az)), upto=1)


def _spring(s) -> None:
    """Five heavy turns of copper; they close up when the drum recoils."""
    for k in range(5):
        share = (k + 0.5) / 5.0
        along = SPRING[0] + 0.1 + (SPRING[1] - SPRING[0]) * share
        s.torus(s.at(along), _D + _radial(90.0) * 0.10, 0.56 + 0.02 * k, 0.17, "coil", ("head", "staff", share),
                sides=8, steps=22)


def _drum(s) -> None:
    """The drum: its skin, a hoop of copper round it, the iron barrel and three thunderstones on the rim."""
    ring = [(math.cos(a), math.sin(a)) for a in np.linspace(0.0, 2.0 * math.pi, s.pick(36, 18, 9), endpoint=False)]
    s.plate([(DRUM_R * x, DRUM_R * y) for x, y in ring], 0.10, "skin", s.at(DRUM), _SIDE, _UP, "drum", bevel=0.03,
            hole=[(0.50 * x, 0.50 * y) for x, y in ring[::3]])
    s.torus(s.at(DRUM + 0.02), _D, DRUM_R + 0.04, (0.17, 0.20), "trim", "drum", sides=8, steps=36)
    s.lathe([(DRUM - 0.18, 0.46), (DRUM - 0.16, 0.66), (DRUM + 0.02, 0.68), (DRUM + 0.1, 0.52)], "trim", "drum",
            sides=16)
    s.lathe([(DRUM + 0.05, DRUM_R), (5.35, DRUM_R + 0.12), (5.8, DRUM_R + 0.10), (6.15, DRUM_R - 0.05), (6.40, 1.62),
             (6.55, 1.40), (7.0, 1.28), (7.4, 1.34), (7.55, 1.22)], "rim", "drum", sides=30, v=(0.0, 1.0))
    s.lathe([(7.55, 1.22), (7.35, 1.02), (6.7, 0.80), (6.6, 0.0)], "glow", "drum", sides=16, upto=1)
    for az in (60.0, 180.0, 300.0):
        out = _radial(az)
        s.box(s.at(5.58, DRUM_R + 0.16, az), (0.36, 0.20, 0.46), "trim", "drum", axes=(np.cross(out, _D), out, _D))
        s.cut(s.at(5.58, DRUM_R + 0.48, az), _D, 0.30, 1.25, "crystal", "drum", sides=6, upto=1)


def _claws(s) -> None:
    """Three claws that close over the core, each on its own joint with a copper spur and a copper sleeve; short copper
    prongs between them."""
    for k, az in enumerate(CLAW_AZ):
        joint = (f"claw_{k}", "drum", 1.0)
        out = _radial(az)
        path = [(5.9, 1.65), (6.6, 2.12), (7.8, 2.28), (9.2, 2.06), (10.4, 1.44), (11.2, 0.66)]
        s.sweep([s.at(a, r, az) for a, r in path],
                [(0.40, 0.34), (0.46, 0.36), (0.38, 0.31), (0.30, 0.26), (0.20, 0.18), 0.0], "claw", joint, sides=8,
                up=out)
        s.torus(s.at(9.2, 2.06, az), _D - out * 0.35, 0.33, (0.10, 0.19), "trim", joint, steps=16, upto=1)
        spur = [s.at(7.0, 2.25, az), s.at(7.9, 2.62, az), s.at(8.7, 3.02, az), s.at(9.7, 3.10, az)]
        s.blade(spur, [0.34, 0.30, 0.18, 0.0], 0.26, "trim", joint, face=np.cross(_D, out), upto=1)
        short = [s.at(6.6, 1.35, az + 60.0), s.at(7.2, 1.66, az + 60.0), s.at(7.9, 1.62, az + 60.0),
                 s.at(8.5, 1.30, az + 60.0)]
        s.sweep(short, [(0.24, 0.20), (0.24, 0.19), (0.16, 0.14), 0.0], "trim", "drum", sides=6, up=_radial(az + 60.0),
                upto=1)


def _core(s) -> None:
    """The ball of lightning and the bolts that leap from it."""
    centre = s.at(CORE_AT)
    with s.no_outline():
        s.ball(centre, CORE_R, "core", "core", sides=14)
        for az, tilt, reach in ((20.0, 0.35, 1.95), (95.0, -0.25, 1.70), (150.0, 0.55, 1.75), (215.0, 0.1, 2.00),
                                               (290.0, 0.75, 1.70), (330.0, -0.5, 1.50)):
            out = Q.normalize(_radial(az) + _D * tilt)
            jag = np.cross(out, _D)
            jag /= np.linalg.norm(jag)
            bolt = [centre + out * (0.45 + (reach - 0.45) * f) + jag * j for f, j in
                    ((0.0, 0.0), (0.30, 0.24), (0.42, -0.14), (0.68, 0.18), (0.78, -0.08), (1.0, 0.10))]
            s.blade(bolt, [0.22, 0.19, 0.17, 0.13, 0.10, 0.0], 0.06, "arc", "arcs", face=np.cross(out, jag),
                    curve=False, upto=1)
            fork = [bolt[3], bolt[3] + out * 0.22 - jag * 0.26, bolt[3] + out * 0.50 - jag * 0.24]
            s.blade(fork, [0.12, 0.08, 0.0], 0.05, "arc", "arcs", face=np.cross(out, jag), curve=False, upto=0)


def build(s):
    """The rod in the hand; returns the focus tip's offset from the grip (where the claws meet)."""
    _haft(s)
    _spring(s)
    _drum(s)
    _claws(s)
    _core(s)
    return _D * MUZZLE


# ---- the atlas ----

def paint(atlas, rng) -> None:
    """The commas on the drum's skin, studs round its rim, copper wire, veined iron, lightning."""
    del rng
    _paint_skin(atlas)
    u, v = K.uv(atlas, "rim")
    img = X.mix(X.flat(u, IRON.base), IRON.dark, X.edge(v, 0.60, 0.01))
    for at in (0.14, 0.48):
        img = X.mix(img, IRON.pen, X.edge(0.125 - np.abs(v - at), 0.0, 0.01))
        img = X.mix(img, COPPER.base, X.edge(0.100 - np.abs(v - at), 0.0, 0.01))
        stud = np.hypot((((u * 24.0) % 1.0) - 0.5) * 0.36, v - at)
        img = X.mix(X.mix(img, COPPER.pen, X.edge(0.085 - stud, 0.0, 0.008)), COPPER.light,
                    X.edge(0.060 - stud, 0.0, 0.008))
    img = X.mix(img, IRON.light, X.edge(0.018 - np.abs(v - 0.30), 0.0, 0.006))
    atlas.put("rim", img, spec=0.35, detail=0.5)
    u, v = K.uv(atlas, "coil")
    img = X.mix(X.flat(u, COPPER.base), COPPER.dark, X.edge(np.abs(u - 0.5), 0.27, 0.02))
    img = X.mix(img, COPPER.light, X.edge(0.07 - np.abs(u - 0.60), 0.0, 0.02) * (np.sin(v * 25.0) > -0.6))
    atlas.put("coil", img, spec=0.6, detail=0.5)
    _paint_claw(atlas)
    u, v = K.uv(atlas, "arc")
    x = np.abs(u - 0.5) * 2.0
    atlas.put("arc", X.mix(X.flat(u, VOLT), WHITE, X.edge(0.52 - x, 0.0, 0.03)), illum=1.0, detail=0.5)
    u, v = K.uv(atlas, "core")
    wave = np.sin(v * 17.0 + 2.4 * np.abs(((u * 5.0) % 1.0) * 2.0 - 1.0))
    img = X.mix(X.flat(u, WHITE), VOLT, X.edge(-wave, 0.62, 0.03))
    atlas.put("core", img, illum=1.0, detail=0.5)


def _comma(x, y, start: float) -> np.ndarray:
    """How deep a point lies inside one of the three commas (inches; the drum's radius is 1): a round head at `start`
    degrees and a tail that runs out along the rim."""
    depth = np.full_like(x, -9.0)
    for k in range(72):
        f = k / 71.0
        a, r = math.radians(start + 128.0 * f), 0.50 + 0.25 * f ** 0.8
        depth = np.maximum(depth, 0.21 * (1.0 - f) ** 0.8 - np.hypot(x - r * math.cos(a), y - r * math.sin(a)))
    return depth


def _paint_skin(atlas) -> None:
    """Dark lacquer with a lighter ring of clouds at the edge and three commas of light chasing one another."""
    u, v = K.uv(atlas, "skin")
    x, y = (u - 0.5) * 2.0, (0.5 - v) * 2.0
    r, a = np.hypot(x, y), np.arctan2(y, x)
    img = X.mix(X.flat(u, (46, 42, 78)), (30, 26, 54), X.edge(-y - 0.25 * x, 0.0, 0.004))
    lobes = 0.865 - 0.035 * np.abs(np.sin(a * 9.0))
    img = X.mix(X.mix(img, COPPER.pen, X.edge(r, lobes - 0.022, 0.004)), COPPER.base, X.edge(r, lobes, 0.004))
    img = X.mix(img, COPPER.light, X.edge(r, lobes, 0.004) * (((a / math.pi * 9.0) % 1.0) < 0.35))
    depth = np.maximum.reduce([_comma(x, y, start) for start in (10.0, 130.0, 250.0)])
    glow = X.edge(depth, 0.0, 0.006)
    img = X.mix(img, (12, 14, 40), X.edge(depth, -0.045, 0.006))
    img = X.mix(X.mix(img, VOLT, glow), WHITE, X.edge(depth, 0.095, 0.006))
    atlas.put("skin", img, spec=0.1, detail=0.5)
    atlas.masks("skin")[..., 1] = glow


def _paint_claw(atlas) -> None:
    """Forged iron: a lit ridge, hammered facets as pen strokes, a vein of light that forks toward the point."""
    u, v = K.uv(atlas, "claw")
    img = X.mix(X.flat(u, IRON.base), IRON.dark, X.edge(np.abs(u - 0.42), 0.30, 0.01))
    img = X.mix(img, IRON.light, X.edge(0.035 - np.abs(u - 0.34 - 0.01 * np.sin(v * 40.0)), 0.0, 0.006))
    for cu, cv, length in ((0.18, 0.16, 0.10), (0.72, 0.30, 0.14), (0.26, 0.52, 0.10), (0.66, 0.66, 0.12),
                           (0.84, 0.10, 0.08)):
        t = np.abs(v - cv) / length
        img = X.mix(img, IRON.pen, X.edge(0.014 * np.clip(1.0 - t, 0.0, 1.0) - np.abs(u - cu - 0.10 * (v - cv)), 0.0,
                                          0.005))
    zig = 0.50 + 0.055 * np.abs(((v * 7.0) % 1.0) * 2.0 - 1.0) - 0.03
    vein = X.edge(0.028 * np.clip((v - 0.10) * 6.0, 0.0, 1.0) * np.clip((0.86 - v) * 4.0, 0.0, 1.0) - np.abs(u - zig),
                  0.0, 0.005)
    img = X.mix(img, IRON.pen, X.edge(0.055 * (v > 0.12) * (v < 0.84) - np.abs(u - zig), 0.0, 0.006))
    atlas.put("claw", X.mix(img, VOLT, vein), spec=0.4, detail=0.5)
    atlas.masks("claw")[..., 1] = vein


# ---- parts in motion ----

def _storm(rig, t: float, turn=0.0, slide=0.0, open_=(0.0, 0.0, 0.0), rise=0.0) -> K.Pose:
    """The drum turned by `turn` degrees and slid back on its spring by `slide` inches, the claws opened by degrees, the
    core moved along the axis. Its bolts leap to a new place every other frame, the way lightning is drawn."""
    step = int(t * K.FPS / 2.0 + 1e-6) % round(IDLE_SECONDS * K.FPS / 2.0)
    leap = Q.chain(Q.axis_angle(rig.d, 360.0 * ((0.382 * step) % 1.0)),
                   Q.axis_angle(rig.up, 25.0 * math.sin(2.1 * step)))
    rot = {"drum": Q.axis_angle(rig.d, turn), "arcs": leap,
           "core": Q.axis_angle(rig.d, 90.0 * t)}
    move = {"head": -rig.d * slide, "core": rig.d * rise}
    for k, az in enumerate(CLAW_AZ):
        out = _radial(az)
        q, arm = Q.axis_angle(np.cross(rig.d, out), open_[k]), out * HINGE[1]
        rot[f"claw_{k}"], move[f"claw_{k}"] = q, arm - Q.rotate(q, arm)
    return rot, move


def _ring(t: float, start: float, size: float, fade: float) -> tuple:
    """The claws ringing like a fork from `start`: a swing every other frame, each claw a little after the last."""
    def one(late: float) -> float:
        since = t - start - late
        return 0.0 if since < 0.0 else size * math.exp(-since / fade) * math.cos(math.pi * since * K.FPS / 2.0)
    return one(0.0), one(FRAME), one(2.0 * FRAME)


HOLD = K.pose({"root": Q.chain(Q.rx(1.0), Q.ry(-1.0)), "hand_r": Q.chain(Q.rx(-5.0), Q.ry(-3.0))},
              {"root": (-0.5, -0.9, 0.3)})


def _breath(t: float) -> K.Pose:
    return K.breathe(t, IDLE_SECONDS, lift=0.09, pitch=0.5, yaw=0.35)


def _keyed(keys, t: float) -> K.Pose:
    """Arm and rod from keys of offsets on the hold; None stands for idle's first frame."""
    return K.add(HOLD, K.keyframed([(k[0], _breath(0.0) if k[1] is None else k[1], *k[2:]) for k in keys], t))


def idle(rig, t, dur):
    """A firm, heavy hold: the drum turns by a third in a loop, the claws tremble, the core floats and crackles."""
    hum = tuple(0.8 * K.wave(t, 0.5, k / 3.0) - 0.8 * K.wave(0.0, 0.5, k / 3.0) for k in range(3))
    return K.merge(K.add(HOLD, _breath(t)),
                   _storm(rig, t, turn=NOTCH * t / dur, open_=hum, rise=0.10 * K.wave(t, dur / 2.0)))


def draw(rig, t, dur):
    """Swung up from below with weight: it rises past the hold, sinks under it, settles; the drum spins out."""
    low = K.pose({"root": Q.chain(Q.rx(30.0), Q.rz(-16.0)), "hand_r": Q.chain(Q.rx(16.0), Q.rz(-18.0))},
                 {"root": (-2.4, -9.0, -3.0)})
    over = K.pose({"root": Q.rx(-2.4), "hand_r": Q.chain(Q.rx(-6.0), Q.rz(5.0))}, {"root": (0.0, 0.55, 0.2)})
    sink = K.pose({"root": Q.rx(1.5), "hand_r": Q.chain(Q.rx(3.0), Q.rz(-1.5))}, {"root": (0.0, -0.36, -0.1)})
    body = _keyed([(0.0, low), (0.25, over, K.ease_out), (0.38, sink), (dur, None)], t)
    wide = K.track([(0.0, -9.0), (0.24, -7.0), (0.33, 15.0, K.ease_out), (0.42, -3.0), (dur, 0.0)], t)
    slide = K.track([(0.0, 0.9), (0.2, 0.7), (0.32, -0.3), (0.42, 0.12), (dur, 0.0)], t)
    rise = K.track([(0.0, -SINK), (0.22, -SINK), (0.36, 0.45, K.ease_out), (dur, 0.0)], t)
    return K.merge(body, _storm(rig, t, -480.0 * (1.0 - K.ease_out(t / dur)), slide, (wide,) * 3, rise))


def cast(rig, t, dur):
    """The thunderclap: the drum slams back on its spring and the claws burst open (release frame), the muzzle leaps and
    twists, the drum ratchets on by a third and springs forward past its place, the claws ring."""
    shove = K.pose({"root": Q.rx(-1.0), "arm_r": Q.rx(-1.5), "hand_r": Q.rx(-3.0)}, {"root": (0.0, 0.15, -1.4)})
    kick = K.pose({"root": Q.rx(-2.6), "arm_r": Q.rx(-5.0), "hand_r": Q.chain(Q.rx(-13.0), Q.ry(5.0), Q.rz(9.0))},
                  {"root": (0.0, 0.2, -1.6)})
    hang = K.pose({"root": Q.rx(-2.2), "arm_r": Q.rx(-4.0), "hand_r": Q.chain(Q.rx(-11.0), Q.ry(4.0), Q.rz(7.0))},
                  {"root": (0.0, 0.25, -1.3)})
    dip = K.pose({"root": Q.rx(0.9), "arm_r": Q.rx(1.2), "hand_r": Q.chain(Q.rx(4.0), Q.rz(-2.5))},
                 {"root": (0.05, -0.4, 0.3)})
    body = _keyed([(0.0, None), (FRAME, shove, K.linear), (0.08, kick, K.ease_out), (0.15, hang), (0.36, dip),
                   (0.49, K.blend(dip, _breath(0.0), 1.15)),
                   (dur, None)], t)
    slide = K.track([(0.0, 0.0), (FRAME, 1.25, K.linear), (0.08, 1.35), (0.18, -0.45, K.ease_in), (0.26, 0.16),
                     (0.34, -0.05), (0.42, 0.0)], t)
    burst = K.track([(0.0, 0.0), (FRAME, 27.0, K.linear), (0.1, 20.0), (0.2, -6.0), (0.3, 0.0)], t)
    rise = K.track([(0.0, 0.0), (FRAME, 1.3, K.linear), (0.12, -1.2), (0.28, 0.25), (0.4, 0.0)], t)
    ring = tuple(burst + x for x in _ring(t, 0.2, 5.0, 0.07))
    return K.merge(body, _storm(rig, t, NOTCH * K.back_out((t - 0.08) / 0.24), slide, ring, rise))


# ---- recharge: the left hand winds the drum twice, then strikes it ----

RAKES = (0.44, 0.86)                    # the hand starts to pull the rim down
RAKE_SECONDS, RAKE_TURN = 0.15, 80.0
STRIKE = 1.42                           # the palm lands on the skin


def _wound(t: float) -> float:
    """The turn of the drum in the recharge: with the hand while it rakes, then spinning down; seven notches in all."""
    out = 0.0
    for start, whole, end in zip(RAKES, (360.0, 480.0), (1.0, 1.36)):
        if t > start:
            pulled = RAKE_TURN * K.ease_in((t - start) / RAKE_SECONDS)
            rest = K.linear((t - start - RAKE_SECONDS) / (end - start - RAKE_SECONDS))
            out += pulled + (whole - RAKE_TURN) * (1.0 - (1.0 - rest) ** 2.4)
    return -out


def _rake(rig, body, t: float) -> K.Pose:
    """The left finger tips on the rim: down along it while they pull, up again in an arc clear of it."""
    top, low = -48.0, -48.0 - RAKE_TURN
    keys = [(0.26, -75.0, 2.4), (RAKES[0], top, 0.0), (RAKES[0] + RAKE_SECONDS, low, 0.05), (0.72, -100.0, 1.7),
            (RAKES[1], top, 0.0), (RAKES[1] + RAKE_SECONDS, low, 0.05), (1.14, -110.0, 1.8)]
    az, clear = V.flow([(k[0], k[1:]) for k in keys], t)
    out = Q.rotate(rig.frame(body, "head")[0], _radial(az))
    point = rig.at(body, "head", _G + _D * 5.6) + out * (DRUM_R + 0.3 + clear)
    palm = Q.normalize(np.array([0.80, 0.42, -0.30]) + 0.35 * out)
    return V.left_on(rig, body, point, palm, (-0.42, 0.66, 0.62), Q.chain(Q.rz(16.0), Q.rx(8.0)), reach=6.2)


def _strike(rig, body, t: float) -> K.Pose:
    """The left palm drawn back and brought down flat on the drum's skin."""
    off = K.track([(1.14, 2.8), (1.30, 4.2, K.ease_out), (STRIKE, 0.0, K.ease_in), (1.50, 0.15),
                   (1.70, 3.4, K.ease_out)], t)
    turned = rig.frame(body, "head")[0]
    back = Q.rotate(turned, -_D)
    point = rig.at(body, "head", rig.G + _D * (DRUM - 0.05) - _SIDE * 1.0 + _UP * 0.1)
    lift = np.array([0.55, -0.35, 0.0]) * off
    return V.left_on(rig, body, point + back * off + lift, back, Q.normalize(np.array([-0.45, 0.78, 0.43])),
                     Q.rx(-14.0))


def recharge(rig, t, dur):
    """The core gutters out; tipped up to the left hand, the drum is raked round twice until the core catches, then
    struck: the claws spring open and the lightning stands."""
    up = K.pose({"arm_r": Q.rx(-3.0), "hand_r": Q.chain(Q.rx(-6.0), Q.ry(6.0), Q.rz(7.0))}, {"root": (0.8, -0.5, 1.6)})
    pulled = K.pose({"arm_r": Q.rx(-2.0), "hand_r": Q.chain(Q.rx(-1.0), Q.ry(8.0), Q.rz(-3.0))},
                    {"root": (1.0, -0.9, 1.7)})
    hit = K.pose({"arm_r": Q.rx(-1.0), "hand_r": Q.chain(Q.rx(6.0), Q.ry(3.0), Q.rz(4.0))}, {"root": (0.7, -0.9, 2.9)})
    lift = K.pose({"root": Q.rx(-1.6), "hand_r": Q.chain(Q.rx(-9.0), Q.rz(4.0))}, {"root": (0.1, 0.45, 0.3)})
    dip = K.pose({"root": Q.rx(1.0), "hand_r": Q.rx(3.0)}, {"root": (0.0, -0.3, 0.0)})
    keys = [(0.0, None), (0.30, up)]
    for start in RAKES:
        keys += [(start, up), (start + RAKE_SECONDS, pulled, K.ease_in), (start + 0.34, up)]
    body = _keyed([*keys, (1.32, K.blend(up, hit, -0.35)), (STRIKE + FRAME, hit, K.ease_out), (1.60, up), (1.86, lift),
                   (2.03, dip), (dur, None)], t)
    slide = K.track([(0.0, 0.0), (0.25, 0.35), (STRIKE - 0.02, 0.1), (STRIKE + FRAME, -0.75, K.ease_out), (1.56, 0.4),
                     (1.68, -0.12), (1.8, 0.0)], t)
    rise = K.track([(0.0, 0.0), (0.22, -SINK, K.ease_in), (0.62, -SINK), (0.72, -1.5, K.ease_out), (0.9, -1.9),
                    (1.06, -0.7, K.ease_out), (1.3, -1.0), (STRIKE + 0.06, 0.75, K.ease_out), (1.66, -0.15),
                    (1.85, 0.0)], t)
    wide = K.track([(0.0, 0.0), (0.24, -11.0), (0.95, -9.0), (1.3, -10.0), (STRIKE + FRAME, 30.0, K.ease_out),
                    (1.6, 3.0), (1.75, 0.0)], t)
    storm = _storm(rig, t, _wound(t), slide, tuple(wide + x for x in _ring(t, STRIKE + 0.1, 5.0, 0.12)), rise)
    p = K.merge(body, storm)
    if t < 1.14:
        return K.raise_left(p, _rake(rig, p, max(t, 0.30)), K.track([(0.08, 0.0), (0.36, 1.0, K.ease_out)], t))
    blend = K.smooth((t - 1.14) / 0.2)
    left = K.blend(_rake(rig, p, 1.14), _strike(rig, p, t), blend) if blend < 1.0 else _strike(rig, p, t)
    return K.raise_left(p, left, K.track([(1.55, 1.0), (1.85, 0.0, K.ease_in)], t))


# ---- inspect ----

TOSS, FLIGHT = 2.2, 0.62                # the rod leaves the hand, seconds in the air


def _toss(rig, p, t: float) -> K.Pose:
    """Pose p with the rod thrown up from the hand, over once about its middle, and back into the fist."""
    s = (t - TOSS) / FLIGHT
    if not 0.0 < s < 1.0:
        return p
    spin = Q.axis_angle(rig.up, 360.0 * (s + 0.06 * math.sin(2.0 * math.pi * s)))
    lift = Q.rotate(Q.conj(rig.frame(p, "hand_r")[0]), np.array([0.0, 26.0 * s * (1.0 - s), 0.0]))
    pivot = rig.d * 3.6
    return K.set_joints(p, {"staff": spin}, {"staff": pivot - Q.rotate(spin, pivot) + lift})


def inspect(rig, t, dur):
    """Raised before the face with the claws to the light, rolled over to show the drum's skin, flicked so that the
    claws ring; then thrown up, over once, and caught with its weight driving the hand down."""
    home = K.add(HOLD, _breath(0.0))
    show = K.held(rig, (-3.9, -5.6, 14.6), Q.normalize((0.30, 0.80, 0.52)), (-1.0, 0.2, 0.3))
    skin = K.held(rig, (-3.6, -5.3, 12.8), Q.normalize((0.42, 0.42, 0.80)), (-0.9, 0.45, 0.2))
    flick = K.add(skin, K.pose({"hand_r": Q.rx(-6.0)}, {"arm_r": (0.0, 0.3, -0.3)}))
    ready = K.held(rig, (-4.6, -5.0, 15.0), Q.normalize((0.16, 0.62, 0.77)), (-1.0, 0.0, 0.2))
    cock = K.add(ready, K.pose({"hand_r": Q.rx(9.0)}, {"root": (0.0, -1.0, 0.0)}))
    throw = K.add(ready, K.pose({"hand_r": Q.rx(-8.0)}, {"root": (0.0, 0.8, 0.0)}))
    caught = K.add(ready, K.pose({"root": Q.rx(2.0), "hand_r": Q.rx(9.0)}, {"root": (0.0, -1.3, 0.0)}))
    land = TOSS + FLIGHT
    body = K.keyframed([(0.0, home), (0.5, show, K.back_out), (0.95, K.blend(show, skin, 0.12)), (1.3, skin),
                        (1.42, flick, K.ease_out), (1.6, skin), (1.86, ready), (2.06, cock),
                        (TOSS, throw, K.ease_in), (2.5, ready, K.ease_out), (land - 0.02, ready),
                        (land + 0.09, caught, K.ease_out), (land + 0.34, ready),
                        (dur - 0.36, K.add(home, K.pose({"root": Q.rx(1.0)}, {"root": (0.0, -0.3, 0.0)}))),
                        (dur, home)], t)
    turn = K.track([(0.2, 0.0), (1.42, 140.0), (2.1, 480.0, K.ease_out), (land, 540.0), (dur - 0.3, 720.0, K.ease_out)],
                   t)
    wide = K.track([(0.3, 0.0), (0.62, 12.0, K.back_out), (1.2, 8.0), (1.4, 0.0)], t)
    ring = tuple(wide + a + b for a, b in zip(_ring(t, 1.42, 9.0, 0.2), _ring(t, land, 11.0, 0.14)))
    slide = K.track([(land - 0.02, 0.0), (land + 0.06, 0.9, K.ease_out), (land + 0.18, -0.3), (land + 0.3, 0.0)], t)
    return _toss(rig, K.merge(body, _storm(rig, t, turn, slide, ring,
                                           K.track([(0.3, 0.0), (0.7, 0.3), (1.4, 0.0)], t))), t)


ANIMS = K.clips(idle=(IDLE_SECONDS, idle), draw=draw, cast=(CAST_SECONDS, cast),
                recharge=(RECHARGE_SECONDS, recharge), inspect=(INSPECT_SECONDS, inspect))
EVENTS = [("cast", 1, "cast_release")]
