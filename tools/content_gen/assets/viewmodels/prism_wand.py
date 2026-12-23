"""Prism Wand viewmodel (the baton the MVP's Arcane Darts had): a bought sidearm, a conductor's baton.

The object: a short baton of dark lacquered wood with a brass pommel and ferrule, a brass tip
collar whose three swept barbs hold a violet crystal bead (the focus tip), and three dart-shaped
crystal shards floating in a ring around the tip, each on a joint of its own (shard_0..2).

How it moves: idle holds the baton poised while the shards orbit the tip once per loop, spinning
and bobbing out of step. One press fires three darts 0.05 s apart and the client restarts `cast`
at each, so cast spends its first 0.05 s on a short punch of the wrist with a little roll (the
shards tighten and jab ahead of the tip) and the rest on the recovery: three restarts read as a
rapid triple flick. Draw swirls the shards in from a wide spiral as the baton rises. Recharge
flicks the spent shards off (they fall away under gravity), twirls the baton while its tip draws
a loop, and condenses three new shards out of the bead one, two, three, each on a small beat of
the wrist. Inspect conducts a bar of three-four and a cut-off, the shards trailing the tip.
"""

from __future__ import annotations

import math

import numpy as np

from .. import models as M
from .. import quat as Q
from ..mesh import Ring
from . import kit as K

NAME = "v_prism_wand"
SHOWS = "a lacquered conductor's baton with a violet crystal tip and three orbiting crystal darts"
CAST_INTERVAL = 0.5          # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.4       # length the recharge clip is authored at
IDLE_SECONDS = 6.0           # one orbit of the shards; every idle period divides it

PALETTE = {
    "wood": [(0.0, (12, 7, 9)), (0.4, (28, 12, 16)), (0.75, (46, 20, 24)), (1.0, (72, 34, 34))],
    "wood_cap": (34, 18, 18),
    "wrap": (52, 32, 46),
    "metal": (178, 136, 62),
    # The gloves (glove.py). Plum leather, magenta trim, gold.
    "sleeve": (60, 42, 56), "glove": (102, 60, 84), "glove_dark": (60, 36, 52), "glove_trim": (150, 50, 128),
    "glove_metal": (198, 154, 74), "glove_gem": (255, 150, 226), "stitch": (228, 180, 190),
}

# Distances along the grip axis from the grip point G, inches.
TIP = 12.2                   # point of the crystal bead: the focus tip
BEAD = 11.2                  # centre of the bead
RING_AT = 11.0               # plane of the shards' orbit
RING_R = 1.2                 # radius of the orbit
SHARDS = ("shard_0", "shard_1", "shard_2")
SLOT_DEG = (90.0, 210.0, 330.0)   # bind angle of each shard about the axis (0 = rig.up, 90 = rig.side)

_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)
_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))


def _radial(deg: float) -> np.ndarray:
    a = math.radians(deg)
    return _UP * math.cos(a) + _SIDE * math.sin(a)


def _slot(k: int, angle: float, r: float, a: float) -> np.ndarray:
    """Shard k's centre relative to G: `angle` degrees past its slot, `r` off the axis, `a` along it."""
    return _D * (RING_AT + a) + _radial(SLOT_DEG[k] + angle) * r


JOINTS = [(name, "staff", tuple(_G + _slot(k, 0.0, RING_R, 0.0))) for k, name in enumerate(SHARDS)]


# ===========================================================================
# Object
# ===========================================================================

def _shard(mb, centre, joint):
    """A dart of crystal along the axis: a faceted head, a narrow waist and a short tail."""
    prof = [(1.3, 0.01), (0.35, 0.18), (-0.1, 0.23), (-0.55, 0.1), (-0.9, 0.16), (-1.15, 0.01)]
    rings = [Ring(tuple(centre + _D * a), r, r, i / (len(prof) - 1), joint) for i, (a, r) in enumerate(prof)]
    mb.tube(rings, 6, _D, _UP, "crystal", smooth_angle=20)


def _barbs(mb, G, joint):
    """Three swept brass claws from the tip collar around the bead, between the shards' slots."""
    for k in range(3):
        radial = _radial(SLOT_DEG[k] + 60.0)
        pts = [G + _D * 10.1 + radial * 0.28, G + _D * 10.7 + radial * 0.56, G + _D * 11.5 + radial * 0.48,
               G + _D * 12.0 + radial * 0.7]
        M._through(mb, pts, 0.07, _D, "metal", joint, sides=5)


def build(mb, rig):
    """The baton and its shards; returns the focus tip's offset from the grip."""
    joint, G, d, up, _side = M._item_frame(rig.sk)
    M._along(mb, G, d, up, [(-3.95, 0.18, 0.18), (-3.8, 0.42, 0.42), (-3.4, 0.52, 0.52), (-3.0, 0.44, 0.44),
                            (-2.65, 0.58, 0.58)], 10, "metal", joint, cap_start="cap_metal")
    M._grip(mb, G, d, joint, -2.65, 2.2)
    M._along(mb, G, d, up, [(2.15, 0.62, 0.62), (2.35, 0.66, 0.66), (2.75, 0.56, 0.56), (2.95, 0.44, 0.44)],
             10, "metal", joint)
    M._along(mb, G, d, up, [(2.9, 0.44, 0.44), (5.5, 0.37, 0.37), (8.3, 0.3, 0.3), (10.0, 0.26, 0.26)],
             10, "wood", joint)
    M._along(mb, G, d, up, [(9.75, 0.26, 0.26), (9.95, 0.35, 0.35), (10.35, 0.35, 0.35), (10.5, 0.27, 0.27)],
             8, "metal", joint)
    M._crystal(mb, G + d * BEAD, d, 0.4, joint)
    _barbs(mb, G, joint)
    for k, name in enumerate(SHARDS):
        _shard(mb, G + _slot(k, 0.0, RING_R, 0.0), rig.j(name))
    return d * TIP


def paint(atlas, rng):
    """Lacquer: the wood takes a glossy highlight."""
    del rng
    atlas.masks("wood")[..., 0] = 0.4


# ===========================================================================
# Shards: a state per shard (angle past its slot, radius, distance along the axis, spin about it)
# ===========================================================================

def _track(keys, t: float, ease=K.smooth) -> float:
    """A scalar keyed like K.keyframed: [(time, value), ...] or [(time, value, ease), ...]."""
    if t <= keys[0][0]:
        return keys[0][1]
    for k0, k1 in zip(keys, keys[1:]):
        if t <= k1[0]:
            fn = k1[2] if len(k1) > 2 else ease
            return k0[1] + (k1[1] - k0[1]) * fn((t - k0[0]) / (k1[0] - k0[0]))
    return keys[-1][1]


def _idle_state(k: int, t: float) -> tuple:
    """Orbit once per idle loop; radius and height bob out of step; two spins per loop."""
    turn = t / IDLE_SECONDS
    return (360.0 * turn, RING_R + 0.06 * K.wave(t, 2.0, k / 3.0), 0.12 * K.wave(t, 3.0, k / 3.0), 720.0 * turn)


def _offset_state(k: int, angle=0.0, r=0.0, a=0.0, spin=0.0) -> tuple:
    """Idle's first state plus offsets (a one-shot clip that ends on zeros ends on idle)."""
    s = _idle_state(k, 0.0)
    return (s[0] + angle, s[1] + r, s[2] + a, s[3] + spin)


def _local(k: int, state) -> tuple:
    """Shard k's local rotation and its position relative to the staff joint."""
    angle, r, a, spin = state
    return Q.axis_angle(_D, spin), _slot(k, angle, r, a)


def _shard_pose(rig, states, world_lag=None) -> K.Pose:
    """The shards' pose from their states. world_lag = (now, then): two staff frames (rotation,
    position); each shard sits where the staff of `then` would hold it (it trails the tip)."""
    rot, move = {}, {}
    for k, name in enumerate(SHARDS):
        q, p = _local(k, states[k])
        if world_lag is not None:
            (wr_now, wp_now), (wr_then, wp_then) = world_lag
            world = wp_then + Q.rotate(wr_then, p)
            p = Q.rotate(Q.conj(wr_now), world - wp_now)
            q = Q.chain(Q.conj(wr_now), wr_then, q)
        rot[name] = q
        move[name] = p - (rig.pos(name) - rig.G)
    return rot, move


def _staff_frame(rig, arm: K.Pose) -> tuple:
    """World rotation and position of the staff joint under an arm pose."""
    rot, move = arm
    trans = {n: rig.sk.local[rig.j(n)] + np.asarray(v, np.float64) for n, v in move.items()}
    wr, wp = rig.sk.fk(rot, trans)
    return wr[rig.j("staff")], wp[rig.j("staff")]


def _merge(arm: K.Pose, shards: K.Pose) -> K.Pose:
    return {**arm[0], **shards[0]}, {**arm[1], **shards[1]}


def _with_trail(rig, arm_fn, states, t: float, lag: float) -> K.Pose:
    """Arm pose at t with shards that follow the tip `lag` seconds late."""
    arm = arm_fn(rig, t)
    frames = (_staff_frame(rig, arm), _staff_frame(rig, arm_fn(rig, t - lag)))
    return _merge(arm, _shard_pose(rig, states, frames))


# ===========================================================================
# Clips
# ===========================================================================

def _idle_arm(rig, t: float) -> K.Pose:
    del rig
    poise = K.pose({"hand_r": Q.chain(Q.rx(0.5 * K.wave(t, 6.0)), Q.ry(0.4 * K.wave(t, 3.0, 0.25)))})
    return K.add(K.breathe(t, 3.0), poise)


def idle(rig, t, dur):
    del dur
    return _merge(_idle_arm(rig, t), _shard_pose(rig, [_idle_state(k, t) for k in range(3)]))


def _home(rig) -> K.Pose:
    return _idle_arm(rig, 0.0)


# ---- draw: the baton rises, the shards spiral in and settle --------------------------------

def _draw_arm(rig, t: float) -> K.Pose:
    over = K.pose({"root": Q.rx(-2.0), "hand_r": Q.chain(Q.rx(-6.0), Q.rz(4.0))}, {"root": (0.1, 0.4, 0.3)})
    return K.keyframed([(0.0, K.lowered()), (0.3, over, K.ease_out), (0.44, _home(rig)), (0.5, _home(rig))], t)


def draw(rig, t, dur):
    del dur
    swirl = _track([(0.0, -480.0), (0.44, 0.0, K.ease_out)], t)
    spread = _track([(0.0, 1.8), (0.3, 0.25, K.ease_out), (0.44, 0.0, K.back_out)], t)
    states = [_offset_state(k, swirl, spread, -1.2 * spread, 1.5 * swirl) for k in range(3)]
    return _with_trail(rig, _draw_arm, states, t, 0.06)


# ---- cast: a punch of the wrist in the first 0.05 s, then the recovery ------------------------

def _cast_arm(rig, t: float) -> K.Pose:
    jab = K.pose({"arm_r": Q.rx(-5.0), "hand_r": Q.chain(Q.rz(-8.0), Q.rx(18.0)), "root": Q.rx(-0.6)},
                 {"root": (0.05, 0.2, 1.9)})
    held = K.blend(_home(rig), jab, 0.88)
    recoil = K.pose({"arm_r": Q.rx(1.5), "hand_r": Q.chain(Q.rz(2.0), Q.rx(-4.0))}, {"root": (0.0, -0.1, -0.35)})
    home = _home(rig)
    return K.keyframed([(0.0, home), (0.03, jab, K.ease_out), (0.05, held), (0.13, recoil),
                        (0.26, K.blend(home, recoil, -0.15)), (0.4, home)], t)


def cast(rig, t, dur):
    del dur
    r = _track([(0.0, 0.0), (0.03, -0.5, K.ease_out), (0.05, -0.45), (0.28, 0.0, K.back_out)], t)
    a = _track([(0.0, 0.0), (0.03, 1.5, K.ease_out), (0.05, 1.3), (0.15, -0.2), (0.32, 0.0)], t)
    spin = _track([(0.0, 0.0), (0.05, 60.0, K.ease_out), (0.36, 120.0)], t)
    states = [_offset_state(k, 0.0, r, a, spin) for k in range(3)]
    return _merge(_cast_arm(rig, t), _shard_pose(rig, states))


# ---- recharge: flick the spent shards off, twirl and loop, condense three new ones -----------

RELEASE = 0.2                 # the flick lets go of the spent shards
HIDDEN = 0.62                 # fallen out of view: parked inside the grip until they condense
CONDENSE = (1.3, 1.6, 1.9)    # each new shard leaves the bead
GRAVITY = 320.0               # in/s^2, view-space down


def _present(rig) -> K.Pose:
    del rig
    return K.pose({"arm_r": Q.rz(-2.0), "hand_r": Q.chain(Q.rx(-2.0), Q.rz(7.0))}, {"root": (-0.2, 0.4, -0.6)})


def _recharge_base(rig, t: float) -> K.Pose:
    home = _home(rig)
    cock = K.pose({"hand_r": Q.chain(Q.rx(-9.0), Q.ry(4.0), Q.rz(8.0))}, {"root": (0.2, 0.3, -0.3)})
    flick = K.pose({"arm_r": Q.rz(-3.0), "hand_r": Q.chain(Q.rx(7.0), Q.ry(-12.0), Q.rz(-14.0))},
                   {"root": (-0.4, 0.1, 0.4)})
    present = _present(rig)
    return K.keyframed([(0.0, home), (0.1, cock), (RELEASE + 0.04, flick, K.ease_out), (0.55, present),
                        (2.05, present), (2.3, home), (2.4, home)], t)


def _recharge_arm(rig, t: float) -> K.Pose:
    """The base keys, a loop drawn by the tip while the baton twirls, and a beat per new shard."""
    base = _recharge_base(rig, t)
    u = K.linear((t - 0.5) / 0.8)
    env = math.sin(math.pi * u)
    loop = Q.chain(Q.rx(6.0 * env * math.sin(2.0 * math.pi * u)), Q.ry(6.0 * env * math.cos(2.0 * math.pi * u)))
    beat = sum(math.sin(math.pi * K.linear((t - c) / 0.16)) for c in CONDENSE)
    layer = K.pose({"hand_r": Q.chain(Q.rx(-5.0 * beat), loop), "staff": K.spin(rig, 360.0 * K.smooth(u))},
                   {"root": (0.0, 0.12 * beat, 0.0)})
    return K.add(base, layer)


def _condensing(k: int, t: float) -> tuple:
    """Hidden in the grip, up the inside of the shaft, out of the bead and out to its slot."""
    c = CONDENSE[k]
    final = _offset_state(k)
    a = _track([(c - 0.14, -RING_AT), (c, -0.4, K.linear), (c + 0.1, 0.9, K.ease_out), (c + 0.34, final[2])], t)
    r = _track([(c, 0.0), (c + 0.1, 0.3, K.ease_out), (c + 0.32, final[1], K.back_out)], t)
    spin = _track([(c, 0.0), (c + 0.34, 240.0, K.ease_out)], t)
    return (final[0], r, a, final[3] + spin)


def _fling(rig, k: int, t: float, now) -> tuple:
    """A spent shard in flight after the release, as a local (rotation, position) of the staff at `now`."""
    q0, p0 = _local(k, _offset_state(k, r=-0.2))
    wr0, wp0 = _staff_frame(rig, _recharge_arm(rig, RELEASE))
    wr1, wp1 = _staff_frame(rig, _recharge_arm(rig, RELEASE - 1.0 / 30.0))
    start = wp0 + Q.rotate(wr0, p0)
    before = wp1 + Q.rotate(wr1, p0)
    outward = Q.rotate(wr0, _radial(SLOT_DEG[k]))
    vel = (start - before) * 30.0 * 1.2 + outward * 14.0
    dt = t - RELEASE
    world = start + vel * dt + np.array([0.0, -0.5 * GRAVITY * dt * dt, 0.0])
    tumble = Q.axis_angle(np.cross(_D, _radial(SLOT_DEG[k])), 900.0 * dt)
    wr_now, wp_now = now
    return Q.chain(Q.conj(wr_now), wr0, tumble, q0), Q.rotate(Q.conj(wr_now), world - wp_now)


def recharge(rig, t, dur):
    del dur
    arm = _recharge_arm(rig, t)
    if t < RELEASE:
        squeeze = _track([(0.0, 0.0), (RELEASE, -0.2)], t)
        return _merge(arm, _shard_pose(rig, [_offset_state(k, r=squeeze) for k in range(3)]))
    if t >= HIDDEN:
        return _merge(arm, _shard_pose(rig, [_condensing(k, t) for k in range(3)]))
    now = _staff_frame(rig, arm)
    rot, move = {}, {}
    for k, name in enumerate(SHARDS):
        rot[name], p = _fling(rig, k, t, now)
        move[name] = p - (rig.pos(name) - rig.G)
    return _merge(arm, (rot, move))


# ---- inspect: a bar of three-four and a cut-off, the shards trailing the tip ---------------

def _inspect_arm(rig, t: float) -> K.Pose:
    home = _home(rig)
    show = K.pose({"root": Q.chain(Q.ry(3.0), Q.rx(-2.0)), "arm_r": Q.rz(-4.0), "hand_r": Q.chain(Q.rx(-6.0),
                                                                                                  Q.rz(-10.0))},
                  {"root": (-0.4, 0.9, -0.8)})

    def beat(rx, ry, arm=0.0):
        return K.add(show, K.pose({"hand_r": Q.chain(Q.ry(ry), Q.rx(rx)), "arm_r": Q.rx(arm)}))

    return K.keyframed([
        (0.0, home), (0.4, show), (0.6, beat(-10.0, 0.0, -1.5)),
        (0.88, beat(15.0, 0.0, 2.0), K.ease_in), (0.98, beat(7.0, 0.0, 1.0), K.ease_out),       # one: down
        (1.26, beat(12.0, -17.0, 1.5), K.ease_in), (1.36, beat(6.0, -13.0, 0.8), K.ease_out),   # two: out
        (1.64, beat(9.0, -3.0, 1.0), K.ease_in), (1.74, beat(4.0, -2.0, 0.5), K.ease_out),      # three: in
        (2.02, beat(-10.0, -2.0, -2.0), K.ease_out),                                             # up to the top
        (2.32, beat(-6.0, 3.0, -1.0)), (2.46, beat(14.0, -3.0, 2.0), K.ease_in),                # cut-off loop
        (2.6, beat(9.0, 0.0, 1.0), K.back_out), (3.1, home), (3.4, home),
    ], t)


def inspect(rig, t, dur):
    del dur
    orbit = _track([(0.3, 0.0), (3.1, 360.0)], t)
    states = [_offset_state(k, orbit, 0.0, 0.0, 2.0 * orbit) for k in range(3)]
    return _with_trail(rig, _inspect_arm, states, t, 0.05)


ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", 0.4, False, cast),
    ("recharge", RECHARGE_SECONDS, False, recharge),
    ("inspect", 3.4, False, inspect),
]
EVENTS = [("cast", 1, "cast_release")]
