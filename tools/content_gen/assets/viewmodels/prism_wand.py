"""Prism Wand: a conductor's baton of pearl with a gold lyre at its head. In the lyre stands a prism, and round it turn
six shards, one for each colour that it breaks the light into: the wand's six bolts. It is conducted, not aimed: the
wrist leads, the tip draws arcs and the shards follow late."""

import math

import numpy as np

from .. import models as M, quat as Q
from . import kit as K, motion as V, paint as X

NAME = "v_prism_wand"
CAST_INTERVAL = 0.5         # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.4      # length the recharge clip is authored at
IDLE_SECONDS = 6.0          # one orbit of the shards; every idle period divides it
CAST_SECONDS = 0.45
INSPECT_SECONDS = 4.4
LEFT_HAND = True            # it conducts too
WORLD_AXES = K.WAND_AXES
WORLD_SCALE = 1.3

# Distances along the grip axis from the grip point G, inches.
LYRE = 8.5                  # the shaft ends in the calyx that carries the lyre
PRISM = 11.1                # middle of the prism
TIP = 13.1                  # its point: the focus tip
RING_R = 2.25               # radius of the shards' orbit
SHARDS = 6
STEP = 360.0 / SHARDS
LEAN = 32.0                 # degrees their points lean outward: a crown

_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)
_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))


def _radial(deg: float) -> np.ndarray:
    a = math.radians(deg)
    return _UP * math.cos(a) + _SIDE * math.sin(a)


def _leaned(deg: float, by: float) -> np.ndarray:
    """The rotation that leans the point of a shard at `deg` outward by some degrees."""
    return Q.axis_angle(np.cross(_D, _radial(deg)), by)


def _slot(k: int, angle: float, r: float, a: float) -> np.ndarray:
    """Shard k's centre relative to G: `angle` degrees past its slot, `r` off the axis, `a` along it."""
    return _D * (PRISM + a) + _radial(STEP * k + angle) * r


JOINTS = [("prism", "staff", tuple(_G + _D * PRISM)),
          *[(f"shard_{k}", "staff", tuple(_G + _slot(k, 0.0, RING_R, 0.0))) for k in range(SHARDS)]]

RECTS = {
    "pearl": (384, 64, 64, 256),        # the shaft: pearl with a gold thread, wound round it by the lathe
    "prism": (0, 512, 128, 128),        # the prism: clear facets crossed by a band of the spectrum
    **{f"shard_{k}": (64 * k, 640, 64, 64) for k in range(SHARDS)},
}

GOLD = X.Tone((232, 178, 84), dark=(170, 104, 58), light=(255, 238, 170), pen=(92, 46, 40))
PEARL = X.Tone((240, 232, 240), dark=(186, 168, 206), light=(255, 255, 255), pen=(92, 66, 110))
PLUM = X.Tone((118, 48, 104), dark=(76, 28, 78), light=(196, 104, 170), pen=(42, 12, 48))
# The six colours: (deep, colour, light).
SPECTRUM = (X.Gem((170, 20, 60), (255, 78, 92), (255, 206, 196)), X.Gem((186, 74, 10), (255, 150, 54), (255, 230, 176)),
            X.Gem((190, 134, 0), (255, 222, 70), (255, 252, 206)), X.Gem((8, 132, 84), (82, 226, 130), (214, 255, 214)),
            X.Gem((20, 84, 196), (74, 172, 255), (208, 240, 255)),
            X.Gem((94, 32, 190), (184, 112, 255), (238, 214, 255)))

PALETTE = {
    "wood": PEARL, "wrap": PLUM, "metal": PEARL, "trim": GOLD,
    "crystal": X.Gem((150, 110, 230), (226, 206, 255), (255, 255, 255)),
    "sleeve": X.Tone((52, 40, 72)), "glove": X.Tone((226, 214, 224), dark=(170, 150, 186), light=(255, 252, 255),
                                                    pen=(84, 58, 98)),
    "glove_dark": X.Tone((186, 164, 198), dark=(136, 108, 156), light=(222, 206, 232)),
    "glove_trim": X.Tone((190, 62, 140)), "glove_metal": GOLD,
    "glove_gem": X.Gem((150, 40, 170), (255, 130, 220), (255, 230, 250)), "stitch": (190, 62, 140),
    "ink": (46, 22, 54), "ink_glow": (150, 96, 170),
}


# ---- the object ----

def _handle(s) -> None:
    """The bulb of a baton, wound in plum leather, and a gold tulip that opens round the shaft above the hand."""
    s.lathe([(-4.6, 0.0), (-4.45, 0.26), (-4.2, 0.34), (-4.0, 0.28), (-3.9, 0.52), (-3.5, 0.78), (-3.1, 0.76),
             (-2.8, 0.60), (-2.6, 0.58)],
            "trim", sides=16)
    s.cut(s.at(-4.75), _D, 0.27, 0.9, "crystal", sides=6, upto=1)
    s.wrap(-2.7, 2.2, 0.62)
    s.lathe([(2.05, 0.60), (2.15, 0.80), (2.4, 0.86), (2.6, 0.74), (2.8, 0.50), (3.2, 0.42)], "trim", sides=18)
    for k in range(6):
        az = 60.0 * k + 30.0
        petal = [s.at(2.45, 0.66, az), s.at(2.85, 0.80, az), s.at(3.25, 0.98, az), s.at(3.55, 1.50, az)]
        s.blade(petal, [0.30, 0.42, 0.34, 0.0], 0.14, "trim", face=_radial(az), upto=1)


def _shaft(s) -> None:
    """The stick: pearl, thin toward the head, a gold thread wound round it, turned beads where it swells."""
    rows = s.pick(26, 8, 3)
    places = np.linspace(2.8, LYRE - 0.4, rows)
    stick = list(zip(places, np.interp(places, (2.8, 4.2, 6.0, LYRE), (0.42, 0.44, 0.38, 0.31))))
    s.lathe(stick, "pearl", sides=16, turns=2.0 if s.lod == 0 else 0.0, v=(0.0, 1.0))
    for along, r in ((4.75, 0.54), (LYRE - 1.0, 0.46)):
        s.lathe([(along - 0.24, r * 0.7), (along - 0.10, r), (along + 0.10, r), (along + 0.24, r * 0.7)], "trim",
                sides=14, upto=1)


def _lyre(s) -> None:
    """The calyx, the two arms of the lyre with their scrolls, pearls in the scrolls, and small leaves at its foot."""
    s.lathe([(LYRE - 0.55, 0.30), (LYRE - 0.40, 0.50), (LYRE - 0.1, 0.56), (LYRE + 0.35, 0.80), (LYRE + 0.55, 0.78),
             (LYRE + 0.42, 0.55),
             (LYRE + 0.40, 0.0)], "trim", sides=20)
    for side in (90.0, 270.0):
        arm = [(8.55, 0.40), (9.0, 1.05), (9.9, 1.60), (11.0, 1.62), (12.1, 1.30), (12.9, 1.30), (13.35, 1.64),
               (13.2, 2.04), (12.8, 2.02), (12.75, 1.76)]
        s.sweep([s.at(a, r, side) for a, r in arm], [(0.20, 0.17), (0.27, 0.21), (0.27, 0.21), (0.22, 0.18),
                                                     (0.18, 0.15), (0.16, 0.14),
                (0.14, 0.12), (0.12, 0.10), (0.09, 0.08), 0.0], "trim", "staff", sides=8, up=_UP)
        s.ball(s.at(13.0, 1.72, side), 0.17, "metal", "staff", sides=7, upto=0)
        for a, r, reach in ((9.5, 1.46, 0.85), (10.9, 1.62, 0.70)):
            leaf = [s.at(a, r, side), s.at(a + 0.35 * reach, r + 0.42 * reach, side),
                    s.at(a + 1.1 * reach, r + 0.62 * reach, side)]
            s.blade(leaf, [0.10, 0.20, 0.0], 0.12, "trim", face=_UP, upto=1)
    for az in (0.0, 180.0):
        leaf = [s.at(8.6, 0.62, az), s.at(8.95, 1.00, az), s.at(9.25, 1.55, az)]
        s.blade(leaf, [0.34, 0.36, 0.0], 0.14, "trim", face=_radial(az), upto=1)


def _crystals(s) -> None:
    """The prism in the lyre and the six shards that orbit it, each a dart in its own colour."""
    s.cut(s.at(PRISM), _D, 0.98, 4.1, "prism", "prism", sides=6, waist=0.34, crown=0.58)
    for k in range(SHARDS):
        centre = _G + _slot(k, 0.0, RING_R, 0.0)
        s.cut(centre, Q.rotate(_leaned(STEP * k, LEAN), _D), 0.42, 2.3, f"shard_{k}", f"shard_{k}", sides=5,
              waist=0.32, crown=0.44)


def build(s):
    """The baton and its shards; returns the focus tip's offset from the grip."""
    _handle(s)
    _shaft(s)
    _lyre(s)
    _crystals(s)
    return _D * TIP


# ---- the atlas ----

def paint(atlas, rng) -> None:
    """Pearl with a gold thread, the prism with the spectrum in it, six stones."""
    del rng
    u, v = K.uv(atlas, "pearl")
    img = X.mix(X.flat(u, PEARL.base), PEARL.dark, X.edge(np.abs(((u + 0.25) % 1.0) - 0.5), 0.36, 0.01))
    for at in (0.30, 0.80):
        thread = np.abs(u - at)
        img = X.mix(X.mix(img, GOLD.pen, X.edge(0.085 - thread, 0.0, 0.01)), GOLD.base,
                    X.edge(0.062 - thread, 0.0, 0.01))
        img = X.mix(img, GOLD.light, X.edge(0.018 - np.abs(u - at + 0.02), 0.0, 0.008))
    atlas.put("pearl", img, spec=0.3, detail=0.5)
    for k, gem in enumerate(SPECTRUM):
        u, v = K.uv(atlas, f"shard_{k}")
        atlas.put(f"shard_{k}", _facets(u, v, gem, 5), illum=0.95, detail=0.5)
    u, v = K.uv(atlas, "prism")
    facet = np.floor(u * 6.0)
    glass = X.Gem((176, 156, 232), (226, 220, 255), (255, 255, 255))
    img = _facets(u, v, glass, 6)
    across = (v + 0.07 * np.where(facet % 2.0 == 0.0, 1.0, -1.0) + 0.16 * (((u * 6.0) % 1.0) - 0.5) - 0.36) / 0.44
    for k, gem in enumerate(SPECTRUM):
        img = X.mix(img, gem.mid, X.edge(across, k / 6.0, 0.012) * X.edge(-across, -(k + 1) / 6.0, 0.012))
    x = (u * 6.0) % 1.0
    img = X.mix(img, (255, 255, 255), X.edge(0.05 - np.minimum(x, 1.0 - x), 0.0, 0.02))
    atlas.put("prism", img, illum=0.95, detail=0.5)


def _facets(u, v, gem, count: int):
    """A cut stone in flat facets: deep, coloured and pale by turns, darker below the girdle, white along the edges."""
    k = np.floor(u * count)
    img = X.mix(X.flat(u, gem.mid), gem.light, (k % 3.0) == 0.0)
    img = X.mix(img, gem.deep, ((k % 3.0) == 2.0) * X.edge(v, 0.56, 0.01))
    img = X.mix(img, gem.deep, X.edge(v + 0.10 * (((u * count) % 1.0) - 0.5), 0.80, 0.01))
    x = (u * count) % 1.0
    return X.mix(img, (255, 255, 255), X.edge(0.055 - np.minimum(x, 1.0 - x), 0.0, 0.02) * (v < 0.70))


# ---- the shards in motion ----

def _idle_state(k: int, t: float) -> tuple:
    """One orbit in an idle loop; radius and height bob out of step, two turns of the shard about itself."""
    turn = t / IDLE_SECONDS
    return (360.0 * turn, RING_R + 0.10 * K.wave(t, 3.0, k / 3.0), 0.22 * K.wave(t, 2.0, k / SHARDS), 720.0 * turn,
            LEAN)


def _state(k: int, angle=0.0, r=0.0, a=0.0, spin=0.0, lean=0.0) -> tuple:
    """Idle's first state plus offsets (a one-shot clip that ends on zeros ends on idle): degrees along the orbit,
    inches outward and along the axis, a turn about itself, the point leaned outward by `lean` degrees."""
    s = _idle_state(k, 0.0)
    return s[0] + angle, s[1] + r, s[2] + a, s[3] + spin, s[4] + lean


def _local(k: int, state) -> tuple:
    """Shard k's rotation and its place relative to G."""
    angle, r, a, spin, lean = state
    upright = Q.conj(_leaned(STEP * k, LEAN))
    return Q.chain(_leaned(STEP * k + angle, lean), Q.axis_angle(_D, spin), upright), _slot(k, angle, r, a)


def _crown(states, frames=None) -> K.Pose:
    """The shards' pose from their states; frames = (now, then) are two staff frames (rotation, position): the shards
    hang in the air where the wand was `then`."""
    rot, move = {}, {}
    for k, state in enumerate(states):
        q, p = _local(k, state)
        if frames is not None:
            (r_now, p_now), (r_then, p_then) = frames
            p = Q.rotate(Q.conj(r_now), p_then + Q.rotate(r_then, p) - p_now)
            q = Q.chain(Q.conj(r_now), r_then, q)
        rot[f"shard_{k}"], move[f"shard_{k}"] = q, p - _slot(k, 0.0, RING_R, 0.0)
    return rot, move


def _trailing(rig, arm, states, t: float, lag: float, turn: float = 0.0) -> K.Pose:
    """The arm's pose at t, the prism turned by `turn`, the shards `lag` seconds behind the head."""
    p = arm(rig, t)
    late = rig.frame(arm(rig, max(t - lag, 0.0)))
    return K.merge(p, K.pose({"prism": Q.axis_angle(_D, turn)}), _crown(states, (rig.frame(p), late)))


# ---- clips ----

HOLD = K.pose({"root": Q.chain(Q.rx(1.0), Q.ry(-2.0)), "hand_r": Q.chain(Q.rx(1.0), Q.ry(-6.0))},
              {"root": (-0.8, -1.15, -0.6)})


def _sway(t: float) -> K.Pose:
    """The tip draws a lying eight, as to slow music."""
    return K.add(K.breathe(t, 3.0, lift=0.10, pitch=0.4, yaw=0.3),
                 K.pose({"hand_r": Q.chain(Q.rx(1.1 * K.wave(t, 3.0)), Q.ry(1.3 * K.wave(t, 6.0)),
                                           Q.rz(1.0 * K.wave(t, 6.0)))}))


def _keyed(keys, t: float) -> K.Pose:
    """Arm and wand from keys of offsets on the hold; None stands for idle's first frame."""
    return K.add(HOLD, K.keyframed([(k[0], _sway(0.0) if k[1] is None else k[1], *k[2:]) for k in keys], t))


def idle(rig, t, dur):
    """Held lightly, swaying; the shards go round once, rising and falling one after the other."""
    return K.merge(K.add(HOLD, _sway(t)), K.pose({"prism": Q.axis_angle(_D, 360.0 * t / dur)}),
                   _crown([_idle_state(k, t) for k in range(SHARDS)]))


def _draw_arm(rig, t: float) -> K.Pose:
    del rig
    low = K.pose({"root": Q.chain(Q.rx(28.0), Q.rz(-10.0)), "hand_r": Q.chain(Q.rx(18.0), Q.ry(-14.0), Q.rz(-18.0))},
                 {"root": (-3.4, -9.0, -3.0)})
    over = K.pose({"root": Q.rx(-1.6), "hand_r": Q.chain(Q.rx(-9.0), Q.ry(5.0), Q.rz(5.0))}, {"root": (0.2, 0.4, 0.3)})
    tick = K.pose({"hand_r": Q.chain(Q.rx(4.0), Q.ry(-1.5))}, {"root": (0.0, -0.15, 0.0)})
    return _keyed([(0.0, low), (0.24, over, K.ease_out), (0.37, tick), (0.5, None)], t)


def draw(rig, t, dur):
    """A sweep up from below with a flick at the top, like the lift before the first bar; the shards spiral in late."""
    left = 1.0 - K.ease_out(t / (dur - 0.03))
    wide = K.track([(0.0, 2.2), (0.26, 0.9, K.ease_out), (0.38, -0.35), (dur, 0.0)], t)
    states = [_state(k, -400.0 * left, wide, -1.6 * left + 0.25 * k * left, -600.0 * left,
                     26.0 * left) for k in range(SHARDS)]
    return _trailing(rig, _draw_arm, states, t, 0.05 * K.linear((dur - t) / 0.15), -500.0 * left)


def _cast_arm(rig, t: float) -> K.Pose:
    """A jab of the wrist down the line (release at frame 1), the tip springs up past its place and comes to rest."""
    del rig
    jab = K.pose({"root": Q.rx(-0.6), "arm_r": Q.rx(-4.0), "hand_r": Q.chain(Q.rz(-9.0), Q.rx(19.0), Q.ry(3.0))},
                 {"root": (0.1, 0.35, 2.3)})
    spring = K.pose({"arm_r": Q.rx(1.5), "hand_r": Q.chain(Q.rz(7.0), Q.rx(-13.0), Q.ry(-3.0))},
                    {"root": (-0.05, -0.1, -0.7)})
    dip = K.pose({"hand_r": Q.chain(Q.rz(-2.0), Q.rx(3.5), Q.ry(1.0))}, {"root": (0.0, -0.08, 0.15)})
    return _keyed([(0.0, None), (1.0 / K.FPS, jab, K.ease_out), (0.06, K.blend(_sway(0.0), jab, 0.88)),
                   (0.16, spring, K.ease_out), (0.29, dip),
                   (CAST_SECONDS, None)], t)


def cast(rig, t, dur):
    """The shards are flung forward into a cone round the bolt, whirl once round while they fall back and settle."""
    f1 = 1.0 / K.FPS
    r = K.track([(0.0, 0.0), (f1, -0.75, K.ease_out), (0.10, 0.75), (0.20, 0.25), (0.31, -0.10), (dur, 0.0)], t)
    a = K.track([(0.0, 0.0), (f1, 1.9, K.ease_out), (0.10, 0.9), (0.20, -0.55), (0.31, 0.15), (dur, 0.0)], t)
    lean = K.track([(0.0, 0.0), (f1, -LEAN - 12.0, K.ease_out), (0.10, 30.0), (0.24, 8.0), (dur, 0.0)], t)
    turn = 360.0 * K.ease_out((t - f1) / (dur - f1 - 0.03))
    states = [_state(k, turn, r, a + 0.12 * math.sin(math.pi * min(1.0, t / dur)) * (k % 2), turn,
                     lean) for k in range(SHARDS)]
    return _trailing(rig, _cast_arm, states, t, 0.03 * K.linear((dur - t) / 0.15), 360.0 * K.ease_out(t / dur))


# ---- recharge: the spent shards are shaken off, the prism is turned to the light, six new ones leap out in time ----

RELEASE = 0.22                          # the flick lets go of the spent shards
HIDDEN = 0.66                           # fallen out of view: they wait inside the shaft until they are born
BEATS = tuple(1.08 + 0.145 * k for k in range(SHARDS))      # each new shard leaves the prism
GRAVITY = 320.0                         # in/s^2


def _recharge_arm(rig, t: float) -> K.Pose:
    """A flick to the right, a round loop of the tip with the wand twirled, then held up and beaten six times, the last
    beat wide."""
    cock = K.pose({"hand_r": Q.chain(Q.rx(-10.0), Q.ry(9.0), Q.rz(10.0))}, {"root": (0.5, 0.4, -0.4)})
    flick = K.pose({"arm_r": Q.rz(-3.0), "hand_r": Q.chain(Q.rx(10.0), Q.ry(-13.0), Q.rz(-16.0))},
                   {"root": (-0.5, -0.1, 0.5)})
    show = K.pose({"arm_r": Q.rz(-2.0), "hand_r": Q.chain(Q.rx(-9.0), Q.ry(5.0), Q.rz(9.0))},
                  {"root": (0.5, -0.2, -1.0)})
    end = K.pose({"hand_r": Q.chain(Q.rx(7.0), Q.ry(-4.0), Q.rz(-3.0))}, {"root": (0.0, -0.2, 0.5)})
    base = _keyed([(0.0, None), (0.12, cock), (RELEASE + 0.05, flick, K.ease_out), (0.60, show), (1.98, show),
                   (2.12, end, K.ease_in),
                   (2.24, K.blend(end, _sway(0.0), 1.25), K.ease_out), (RECHARGE_SECONDS, None)], t)
    u = K.linear((t - 0.42) / 0.6)
    size = 9.0 * math.sin(math.pi * u)
    loop = Q.chain(Q.rx(size * math.sin(2.0 * math.pi * u)), Q.ry(size * math.cos(2.0 * math.pi * u)))
    beat = sum((-1.0) ** k * _pulse(t - at, 0.17) for k, at in enumerate(BEATS))
    down = sum(_pulse(t - at, 0.17) for at in BEATS)
    layer = K.pose({"hand_r": Q.chain(Q.rx(5.0 * down), Q.ry(5.0 * beat), loop),
                    "staff": K.spin(rig, 360.0 * K.smooth(u))},
                   {"root": (0.0, -0.10 * down, 0.0)})
    return K.add(base, layer)


def _asked(rig, p, t: float) -> K.Pose:
    """The left hand, palm up, asks for more: it rises from below and lifts a little with every beat, opens at the last
    and sinks away."""
    lift = sum(0.32 * K.smooth((t - at) / 0.12) + 0.45 * _pulse(t - at, 0.17) for at in BEATS)
    away = K.smooth((t - 2.0) / 0.3)
    at = K.spot(-0.30, -0.98, 12.5) + np.array([1.8 * away, lift, 0.6 * lift])
    palm = Q.normalize(np.array([-0.30 + 0.5 * away, 0.88, -0.36]))
    return V.left_on(rig, p, at, -palm, (-0.36, 0.28, 0.89), Q.rx(-14.0 - 4.0 * lift))


def _pulse(t: float, seconds: float) -> float:
    """A quick stroke and its slower return: 0 .. 1 .. 0 over `seconds` (0 outside)."""
    s = t / seconds
    return 0.0 if not 0.0 < s < 1.0 else (K.ease_out(s / 0.3) if s < 0.3 else 1.0 - K.smooth((s - 0.3) / 0.7))


def _born(k: int, t: float) -> tuple:
    """A new shard: up inside the shaft, out of the prism's point, over the top and down into its slot."""
    at = BEATS[k]
    a = K.track([(at - 0.13, -PRISM), (at, 0.6, K.linear), (at + 0.10, 2.5, K.ease_out), (at + 0.40, 0.0)], t)
    r = K.track([(at, 0.0), (at + 0.10, 0.9, K.ease_out), (at + 0.36, RING_R, K.back_out)], t)
    end = _state(k)
    turn = K.track([(at, -220.0), (at + 0.42, 0.0, K.ease_out)], t)
    lean = K.track([(at, 0.0), (at + 0.16, 80.0), (at + 0.42, LEAN)], t)
    return end[0] + turn, end[1] - RING_R + r, end[2] * (r / RING_R) + a, end[3] + 2.0 * turn, lean


def _flung(rig, k: int, t: float, now) -> tuple:
    """A spent shard in the air after the release, as the staff's (rotation, position) `now` sees it."""
    q0, p0 = _local(k, _state(k, r=-0.4, lean=20.0 - LEAN))
    r0, at0 = rig.frame(_recharge_arm(rig, RELEASE))
    r1, at1 = rig.frame(_recharge_arm(rig, RELEASE - 1.0 / K.FPS))
    start = at0 + Q.rotate(r0, p0)
    out = Q.rotate(r0, _radial(STEP * k))
    speed = (start - at1 - Q.rotate(r1, p0)) * K.FPS * 0.9 + out * 16.0 + np.array([0.0, 22.0, 6.0])
    dt = t - RELEASE
    at = start + speed * dt + V.DOWN * (0.5 * GRAVITY * dt * dt)
    tumble = Q.axis_angle(Q.rotate(r0, np.cross(_D, _radial(STEP * k))), 820.0 * dt)
    return Q.chain(Q.conj(now[0]), tumble, r0, q0), Q.rotate(Q.conj(now[0]), at - now[1])


def recharge(rig, t, dur):
    """See RELEASE, HIDDEN and BEATS; the left hand joins for the beats."""
    arm = _recharge_arm(rig, t)
    asking = K.track([(0.70, 0.0), (1.05, 1.0, K.ease_out), (2.08, 1.0), (2.34, 0.0, K.ease_in)], t)
    if asking > 0.0:
        arm = K.raise_left(arm, _asked(rig, arm, t), asking)
    prism = K.pose({"prism": Q.axis_angle(_D, 1440.0 * K.smooth(t / dur))},
                   {"prism": _D * 0.35 * sum(_pulse(t - at, 0.16) for at in BEATS)})
    if t < RELEASE:
        near = K.track([(0.0, 0.0), (RELEASE, 1.0)], t)
        return K.merge(arm, prism, _crown([_state(k, r=-0.4 * near,
                                                       lean=(20.0 - LEAN) * near) for k in range(SHARDS)]))
    if t >= HIDDEN:
        return K.merge(arm, prism, _crown([_born(k, t) for k in range(SHARDS)]))
    now = rig.frame(arm)
    rot, move = {}, {}
    for k in range(SHARDS):
        rot[f"shard_{k}"], p = _flung(rig, k, t, now)
        move[f"shard_{k}"] = p - _slot(k, 0.0, RING_R, 0.0)
    return K.merge(arm, prism, (rot, move))


# ---- inspect: the crown opened before the face, a bar of three-four, and the cut-off ----

# The tip's way through the bar: (time, (degrees down, degrees to the left)): lift, one, two, three, up, the cut-off.
BEAT_PATH = [(1.05, (0.0, 0.0)), (1.30, (-9.0, 2.0)), (1.55, (17.0, 0.0)), (1.68, (8.0, -1.0)), (1.90, (12.0, -19.0)),
             (2.02, (6.0, -15.0)), (2.26, (11.0, 9.0)), (2.38, (5.0, 6.0)), (2.66, (-9.0, 0.0)), (2.84, (-5.0, 12.0)),
             (3.0, (4.0, 9.0)), (3.10, (12.0, -3.0)), (3.22, (4.0, -11.0)), (3.5, (0.0, 0.0))]


def _inspect_arm(rig, t: float) -> K.Pose:
    """Shown, then conducted: `flow` carries the tip through down, out, in and up without a stop."""
    home = K.add(HOLD, _sway(0.0))
    show = K.held(rig, (-3.6, -4.9, 12.6), Q.normalize((0.12, 0.66, 0.74)), (-1.0, 0.1, 0.2))
    turned = K.held(rig, (-3.7, -4.8, 12.4), Q.normalize((0.22, 0.70, 0.68)), (-0.80, 0.55, 0.3))
    base = K.keyframed([(0.0, home), (0.10, K.add(home, K.pose({"hand_r": Q.rx(5.0)}, {"root": (0.0, -0.3, 0.0)}))),
                        (0.52, show, K.back_out),
                        (1.0, turned), (1.35, show), (3.55, show), (4.12, K.add(home, K.pose({"hand_r": Q.rx(2.5)}))),
                        (INSPECT_SECONDS, home)], t)
    rx, ry = V.flow(BEAT_PATH, t)
    p = K.add(base, K.pose({"hand_r": Q.chain(Q.ry(ry), Q.rx(rx)), "arm_r": Q.rx(0.15 * rx)}))
    joins = K.track([(1.0, 0.0), (1.40, 1.0, K.ease_out), (3.25, 1.0), (3.60, 0.0, K.ease_in)], t)
    return K.raise_left(p, _mirrored(rig, p, t), joins) if joins > 0.0 else p


def _mirrored(rig, p, t: float) -> K.Pose:
    """The left hand beats the bar as the right one's mirror image, a breath later, and turns over at the cut-off."""
    rx, ry = V.flow(BEAT_PATH, t - 0.03)
    cut = K.smooth((t - 2.98) / 0.18)
    at = K.spot(-0.44, -0.66, 13.0) + np.array([-0.10 * ry, -0.11 * rx, 0.03 * rx])
    palm = Q.normalize(np.array([-0.45, -0.80 + 1.1 * cut, 0.35 - 0.6 * cut]))
    return V.left_on(rig, p, at, -palm, (-0.30, 0.48, 0.82), Q.chain(Q.rx(0.9 * rx), Q.rz(-0.6 * ry)))


def inspect(rig, t, dur):
    """The shards open into a wide crown, follow the beats late, and shut like a fan at the cut-off."""
    r = K.track([(0.3, 0.0), (0.75, 0.95, K.back_out), (1.25, 0.8), (1.6, 0.1), (3.0, 0.35), (3.16, -0.95, K.ease_out),
                 (3.45, -0.8), (3.8, 0.25), (4.1, 0.0)], t)
    lean = K.track([(0.3, 0.0), (0.75, 34.0, K.back_out), (1.25, 28.0), (1.6, 0.0), (3.1, 6.0), (3.2, -LEAN - 8.0),
                    (3.6, 0.0)], t)
    orbit = K.track([(0.2, 0.0), (1.4, 150.0), (3.1, 420.0), (4.2, 720.0, K.ease_out)], t)
    waves = 0.35 * K.linear(t / 0.5) * K.linear((4.1 - t) / 0.5)
    states = [_state(k, orbit, r, waves * math.sin(math.radians(STEP * k + 3.0 * orbit)), orbit, lean)
              for k in range(SHARDS)]
    return _trailing(rig, _inspect_arm, states, t, 0.055 * K.linear((dur - t) / 0.3), 1.5 * orbit)


ANIMS = K.clips(idle=(IDLE_SECONDS, idle), draw=draw, cast=(CAST_SECONDS, cast), recharge=(RECHARGE_SECONDS, recharge),
                inspect=(INSPECT_SECONDS, inspect))
EVENTS = [("cast", 1, "cast_release")]
