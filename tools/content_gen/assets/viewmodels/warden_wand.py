"""Warden Wand viewmodel: the Lantern Wardens' free sidearm (Arcane, violet hitscan bolt).

The object: a straight, slender wand of pale ash with a silver ring pommel, a dark leather
grip, fine silver bands and a silver fork at the tip. The fork holds a gimbal ring on a pin
(`gimbal`, it swivels about the pin), and inside the ring a tiny lantern cage spins on the
wand's axis (`cage`) around a violet crystal.

How it moves: like a duellist's foil. Idle is upright and nearly still, the lantern swaying
on its pin. Draw is a salute (the wand vertical before the face) dropped crisply to guard.
Cast is a fencer's point: a tiny cock back, a clean extension, a small kick of the tip and a
settle; the lantern lags on its pin. Recharge raises the wand, the left hand cups the
lantern and the cage spins up to re-light. Inspect balances the wand across the view and
turns the lantern toward the eye.
"""

from __future__ import annotations

import math

import numpy as np

from .. import models as M
from .. import quat as Q
from ..mesh import Ring
from . import kit as K

NAME = "v_warden_wand"
SHOWS = "the Warden Wand: a pale ash wand with a silver ring pommel and a violet crystal lantern"
CAST_INTERVAL = 0.43        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.2      # length the recharge clip is authored at
LEFT_HAND = True            # the left hand cups the lantern while it re-lights
IDLE_SECONDS = 4.0

PALETTE = {
    "wood": [(0.0, (142, 124, 102)), (0.4, (186, 168, 142)), (0.75, (212, 198, 174)), (1.0, (232, 222, 202))],
    "wood_cap": (168, 150, 124),
    "wrap": (46, 50, 72),
    "metal": (196, 200, 212),
    "crystal": [(0.0, (74, 40, 150)), (0.5, (152, 112, 240)), (0.8, (204, 184, 255)), (1.0, (246, 240, 255))],
    "crystal_edge": (236, 226, 255),
    # The gloves (glove.py). Pale grey leather, violet trim, silver.
    "sleeve": (58, 62, 88), "glove": (156, 152, 160), "glove_dark": (96, 94, 110), "glove_trim": (104, 76, 184),
    "glove_metal": (200, 204, 216), "glove_gem": (190, 158, 255), "stitch": (236, 232, 244),
}

# Distances along the grip axis from the grip point, inches.
LANTERN_AT = 11.2           # the gimbal pin and the centre of the cage
CAGE_R = 0.56               # radius of the cage bars
GIMBAL_R = 0.74             # radius of the gimbal ring
FORK_R = 0.94               # how far the fork's prongs stand off the axis

_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)
_PIN = tuple(_G + M.STAFF_DIR * LANTERN_AT)
JOINTS = [
    ("gimbal", "staff", _PIN),   # swivels about the pin (rig.side)
    ("cage", "gimbal", _PIN),    # spins about the wand's axis
]


# ===========================================================================
# Object
# ===========================================================================

def _hoop(mb, centre, a, b, radius, thick, joint, segments=12):
    """A thin round hoop in the plane of the unit vectors a and b (pommel ring, gimbal ring)."""
    pts = [centre + (a * math.cos(t) + b * math.sin(t)) * radius
           for t in np.linspace(0.0, 2.0 * math.pi, segments + 1)]
    M._through(mb, pts, thick, np.cross(a, b), "metal", joint, sides=4, caps=False)


def _band(mb, G, d, up, at, radius, joint, width=0.12):
    """A fine silver band around the shaft."""
    M._along(mb, G, d, up, [(at - width, radius, radius), (at - width * 0.5, radius + 0.06, radius + 0.06),
                            (at + width * 0.5, radius + 0.06, radius + 0.06), (at + width, radius, radius)],
             8, "metal", joint, smooth_angle=50)


def _handle(mb, rig, joint):
    """Ring pommel, leather grip under the hand, pale shaft with bands, silver collar."""
    G, d, up, side = rig.G, rig.d, rig.up, rig.side
    _hoop(mb, G + d * -4.55, d, side, 0.5, 0.11, joint, segments=8)
    M._along(mb, G, d, up, [(-4.1, 0.14, 0.14), (-3.9, 0.3, 0.3), (-3.65, 0.5, 0.5), (-3.35, 0.56, 0.56)],
             10, "metal", joint, smooth_angle=50)
    M._along(mb, G, d, up, [(-3.4, 0.6, 0.6), (-3.2, 0.64, 0.64), (2.2, 0.64, 0.64), (2.4, 0.56, 0.56)],
             12, "wrap", joint)
    M._along(mb, G, d, up, [(2.3, 0.6, 0.6), (2.5, 0.62, 0.62), (2.9, 0.5, 0.5)], 12, "metal", joint)
    M._along(mb, G, d, up, [(2.8, 0.47, 0.47), (6.0, 0.38, 0.38), (9.6, 0.27, 0.27)], 12, "wood", joint)
    for at, radius in ((3.6, 0.45), (5.9, 0.38), (8.2, 0.31)):
        _band(mb, G, d, up, at, radius, joint)
    M._along(mb, G, d, up, [(9.4, 0.28, 0.28), (9.6, 0.36, 0.36), (9.9, 0.34, 0.34), (10.0, 0.22, 0.22)],
             10, "metal", joint, cap_end="cap_metal", smooth_angle=50)


def _fork(mb, rig, joint):
    """Two prongs from the collar to the gimbal pin on either side."""
    G, d, side = rig.G, rig.d, rig.side
    for s in (-1.0, 1.0):
        pts = [G + d * 9.8 + side * s * 0.22, G + d * 10.3 + side * s * FORK_R,
               G + d * LANTERN_AT + side * s * FORK_R]
        M._through(mb, pts, 0.075, rig.up, "metal", joint, sides=4)


def _gimbal(mb, rig, joint):
    """The ring the cage spins in and its pin stubs into the fork."""
    P = np.asarray(_PIN)
    _hoop(mb, P, rig.side, rig.up, GIMBAL_R, 0.06, joint, segments=12)
    for s in (-1.0, 1.0):
        M._through(mb, [P + rig.side * s * (GIMBAL_R - 0.02), P + rig.side * s * (FORK_R + 0.1)], 0.07,
                   rig.up, "metal", joint, sides=4)


def _cage(mb, rig, joint):
    """Lantern cage: a base cup, four bowed bars, a domed cap with a finial, the crystal inside."""
    P, d, up, side = np.asarray(_PIN), rig.d, rig.up, rig.side
    M._along(mb, P, d, up, [(-1.0, 0.12, 0.12), (-0.86, 0.42, 0.42), (-0.66, 0.6, 0.6), (-0.5, 0.53, 0.53)],
             8, "metal", joint, cap_start="cap_metal", cap_end="cap_metal", phase=math.pi / 8, smooth_angle=50)
    M._along(mb, P, d, up, [(0.5, 0.53, 0.53), (0.66, 0.6, 0.6), (0.86, 0.38, 0.38), (1.05, 0.14, 0.14),
                            (1.4, 0.02, 0.02)], 8, "metal", joint, cap_start="cap_metal", phase=math.pi / 8,
             smooth_angle=50)
    for k in range(4):
        ang = math.pi / 4 + k * math.pi / 2
        radial = up * math.cos(ang) + side * math.sin(ang)
        pts = [P + d * a + radial * r for a, r in ((-0.58, CAGE_R - 0.04), (0.0, CAGE_R + 0.05),
                                                   (0.58, CAGE_R - 0.04))]
        M._through(mb, pts, 0.055, d, "metal", joint, sides=4, caps=False)
    prof = ((-0.5, 0.02), (-0.28, 0.27), (0.05, 0.33), (0.3, 0.25), (0.54, 0.02))
    rings = [Ring(tuple(P + d * a), r, r, i / (len(prof) - 1), joint) for i, (a, r) in enumerate(prof)]
    mb.tube(rings, 6, d, up, "crystal", smooth_angle=20)


def build(mb, rig):
    """The wand in the hand; returns the focus tip's offset from the grip (the crystal)."""
    staff = rig.j("staff")
    _handle(mb, rig, staff)
    _fork(mb, rig, staff)
    _gimbal(mb, rig, rig.j("gimbal"))
    _cage(mb, rig, rig.j("cage"))
    return rig.d * LANTERN_AT


# ===========================================================================
# The lantern: a self-levelling gimbal that lags behind the wand
# ===========================================================================
# Every clip is an arm pose (root, arms, hand, staff) plus the lantern. The gimbal keeps the cage
# upright (its axis toward view-space up) and swings on its pin like a damped pendulum when the
# wand moves: a one-shot clip integrates that swing once and caches it.

SWING_HZ = 2.6              # the lantern's own swing frequency
SWING_DAMPING = 0.24        # damping ratio of the swing
SWING_PUSH = 0.06           # how strongly the fork's acceleration (in/s^2) swings the lantern (rad/s^2 each)
SWING_LIMIT = 38.0          # degrees: the swing never exceeds this
SIM_STEP = 1.0 / 240.0
_swings: dict = {}


def _world(rig, arm):
    """World rotation of the staff and position of the pin for an arm pose."""
    rot, move = arm
    trans = {name: rig.sk.local[rig.j(name)] + np.asarray(off, np.float64) for name, off in move.items()}
    wr, wp = rig.sk.fk(rot, trans)
    staff = rig.j("staff")
    return wr[staff], wp[staff] + Q.rotate(wr[staff], np.asarray(_PIN) - rig.G)


def _level(rig, staff_rot):
    """Gimbal angle (degrees about rig.side) that stands the cage upright."""
    up = Q.rotate(Q.conj(staff_rot), np.array([0.0, 1.0, 0.0]))
    across = np.cross(rig.side, rig.d)
    return math.degrees(math.atan2(float(up @ across), float(up @ rig.d)))


def _swing_track(rig, arm_fn, dur):
    """Swing (degrees off level) of a one-shot clip at SIM_STEP, integrated from rest."""
    n = int(round(dur / SIM_STEP)) + 1
    ts = np.linspace(0.0, dur, n)
    frames = [_world(rig, arm_fn(rig, t, dur)) for t in ts]
    level = np.radians([_level(rig, r) for r, _ in frames])
    pins = np.array([p for _, p in frames])
    omega = 2.0 * math.pi * SWING_HZ
    swing, speed, out = 0.0, 0.0, [0.0]
    for i in range(1, n - 1):
        accel = (pins[i + 1] - 2.0 * pins[i] + pins[i - 1]) / SIM_STEP ** 2
        tilt = Q.rotate(frames[i][0], np.cross(rig.side, rig.d))
        turn = (level[i + 1] - level[i - 1]) / (2.0 * SIM_STEP)
        drag = 2.0 * SWING_DAMPING * omega * (speed + turn)       # the pin's friction against the fork
        speed += (SWING_PUSH * float(accel @ tilt) - omega * omega * swing - drag) * SIM_STEP
        swing += speed * SIM_STEP
        out.append(swing)
    out.append(swing)
    limit = math.radians(SWING_LIMIT)
    return ts, np.degrees(limit * np.tanh(np.array(out) / limit))


def _swing(rig, name, arm_fn, t, dur):
    """The cached swing of a one-shot clip at time t, faded out over its last quarter second."""
    if (name, dur) not in _swings:
        _swings[name, dur] = _swing_track(rig, arm_fn, dur)
    ts, track = _swings[name, dur]
    fade = 1.0 - K.smooth((t - (dur - 0.25)) / 0.25)
    return float(np.interp(t, ts, track)) * fade


def _rock(t):
    """Idle's small rocking of the lantern on its pin (degrees); loops over IDLE_SECONDS."""
    return 2.5 * K.wave(t, IDLE_SECONDS / 2.0, 0.15) + 1.0 * K.wave(t, IDLE_SECONDS / 4.0, 0.4)


def _with_lantern(rig, arm, swing, spin=0.0):
    """The arm pose plus the gimbal (levelled, then swung) and the cage spun about its axis."""
    rot, move = arm
    angle = _level(rig, _world(rig, arm)[0]) + swing
    rot = dict(rot, gimbal=Q.axis_angle(rig.side, angle), cage=K.spin(rig, spin))
    return rot, move


def one_shot(name, arm_fn, spin_fn=None):
    """A one-shot clip from an arm clip: the lantern swings in its wake and settles on idle's rock."""
    def clip(rig, t, dur):
        swing = _rock(0.0) + _swing(rig, name, arm_fn, t, dur)
        return _with_lantern(rig, arm_fn(rig, t, dur), swing, spin_fn(t, dur) if spin_fn else _idle_spin(0.0))
    return clip


# ===========================================================================
# Arm poses
# ===========================================================================

def _idle_spin(t):
    return 5.0 * K.wave(t, IDLE_SECONDS, 0.3)


def _guard():
    """The ready position: the wand upright like a foil, the lantern right of the crosshair."""
    return K.pose({"hand_r": Q.chain(Q.ry(-3.0), Q.rx(-14.0))})


def _idle_arm(rig, t, dur):
    breath = K.breathe(t, dur, lift=0.06, pitch=0.3, yaw=0.2)
    wrist = K.pose({"hand_r": Q.chain(Q.rx(0.4 * K.wave(t, dur / 2.0, 0.6)), Q.rz(0.3 * K.wave(t, dur, 0.2)))})
    return K.add(K.add(_guard(), breath), wrist)


def idle(rig, t, dur):
    """Held like a foil: a slow breath, a precise wrist, the lantern rocking level on its pin."""
    return _with_lantern(rig, _idle_arm(rig, t, dur), _rock(t), _idle_spin(t))


def _home(rig):
    return _idle_arm(rig, 0.0, IDLE_SECONDS)


def _draw_arm(rig, t, dur):
    """A salute: the wand rises vertical before the face, then cuts down to guard."""
    low = K.add(K.lowered(12.0), K.pose({"hand_r": Q.rx(-40.0)}))
    salute = K.pose({"root": Q.rz(-4.0), "arm_r": Q.rx(-8.0), "hand_r": Q.chain(Q.ry(-6.0), Q.rx(-64.0))},
                    {"root": (4.0, -4.2, 6.6)})
    held = K.pose({"root": Q.rz(-3.0), "arm_r": Q.rx(-8.0), "hand_r": Q.chain(Q.ry(-6.0), Q.rx(-62.0))},
                  {"root": (4.0, -4.4, 6.4)})
    cut = K.add(_home(rig), K.pose({"root": Q.rx(1.5), "hand_r": Q.rx(4.0)}, {"root": (0.0, -0.3, 0.2)}))
    return K.keyframed([(0.0, low), (0.17, salute, K.ease_out), (0.25, held), (0.36, cut, K.ease_in),
                        (dur, _home(rig))], t)


def _cast_arm(rig, t, dur):
    """The point: the wrist cocks (1 frame), the arm extends and levels the tip at the crosshair
    (the release frame), the tip kicks up, then settles back to guard."""
    home = _home(rig)
    cock = K.add(home, K.pose({"arm_r": Q.rx(1.0), "hand_r": Q.chain(Q.ry(-2.0), Q.rx(-4.0))},
                              {"root": (-0.1, 0.1, -0.5)}))
    point = K.add(home, K.pose({"arm_r": Q.rx(-2.0), "hand_r": Q.chain(Q.ry(6.0), Q.rx(12.0))},
                               {"root": (0.7, 0.3, 2.3)}))
    kick = K.add(home, K.pose({"arm_r": Q.rx(-1.0), "hand_r": Q.chain(Q.ry(2.0), Q.rx(-3.5))},
                              {"root": (0.3, 0.2, 0.8)}))
    settle = K.add(home, K.pose({"hand_r": Q.rx(1.0)}, {"root": (0.0, -0.05, -0.1)}))
    return K.keyframed([(0.0, home), (1.0 / 30.0, cock, K.ease_out), (2.0 / 30.0, point, K.ease_out),
                        (0.13, kick, K.ease_out), (0.24, settle), (dur, home)], t)


def _raised():
    """The wand held up before the face for the left hand, the lantern just right of centre."""
    return K.pose({"root": Q.rz(-2.0), "arm_r": Q.rx(-6.0), "hand_r": Q.chain(Q.ry(-12.0), Q.rx(-30.0))},
                  {"root": (0.6, -3.2, 3.6)})


def _unit(v):
    v = np.asarray(v, np.float64)
    return v / np.linalg.norm(v)


def _left_palm(rig, arm, palm_at, fingers, faces):
    """arm_l pose that puts the left palm at `palm_at` with the fingers along `fingers` and the palm
    facing `faces` (all view space), under the root of `arm`."""
    root_rot = arm[0].get("root", Q.IDENTITY)
    inv = Q.conj(root_rot)
    f = _unit(Q.rotate(inv, fingers))
    n = Q.rotate(inv, faces)
    n = _unit(n - f * float(n @ f))
    elbow0, wrist0 = rig.pos("arm_l"), rig.pos("hand_l")
    f0 = _unit(wrist0 - elbow0)
    n0 = M._perp_basis(f0, np.array([-1.0, -0.2, 0.0]))[0]       # the palm's normal (glove.open_frame)
    turn = Q.between(f0, f)
    n1 = Q.rotate(turn, n0)
    roll = math.degrees(math.atan2(float(f @ np.cross(n1, n)), float(n1 @ n)))
    q = Q.chain(Q.axis_angle(f, roll), turn)
    palm0 = wrist0 + f0 * 2.4 + n0 * 0.7
    root_at = np.asarray(arm[1].get("root", (0.0, 0.0, 0.0)), np.float64)
    local = Q.rotate(inv, np.asarray(palm_at, np.float64) - root_at)
    elbow = local - Q.rotate(q, palm0 - elbow0)
    return K.pose({"arm_l": q}, {"arm_l": elbow - elbow0})


def _cupping(rig, arm, close):
    """The left hand hoods the lantern from behind, its fingers curled over the top, as `close` goes
    0 .. 1: it rises behind the lantern first, then comes forward over it (and leaves the same way)."""
    pin = _world(rig, arm)[1]
    rise, forward = K.ease_out(close * 1.6), K.smooth(close)
    below = np.array([1.5 * (1.0 - rise), -16.0 * (1.0 - rise), 3.0 * (1.0 - forward)])
    palm_at = pin + np.array([0.4, -1.6, 1.4]) + below
    return _left_palm(rig, arm, palm_at, (-0.15, 0.85, -0.45), (-0.3, -0.3, -0.9))


def _recharge_arm(rig, t, dur):
    """Raise the wand; the left hand hoods the lantern while the wand traces a small circle (the
    cage spinning up), a lift as it re-lights, the hand leaves and the wand drops back to guard."""
    s = t / dur
    arm = K.keyframed([(0.0, _home(rig)), (0.18, _raised()), (0.8, _raised()), (1.0, _home(rig), K.back_out)], s)
    radius = 2.5 * math.sin(math.pi * K.linear((s - 0.2) / 0.55))
    angle = 2.0 * math.pi * K.smooth((s - 0.2) / 0.55)
    lift = math.sin(math.pi * K.linear((s - 0.74) / 0.1))
    trace = K.pose({"hand_r": Q.chain(Q.rx(radius * math.sin(angle)), Q.ry(radius * (math.cos(angle) - 1.0)))},
                   {"root": (0.0, 0.35 * lift, 0.0)})
    arm = K.add(arm, trace)
    if s < 0.1 or s > 0.88:
        return arm
    close = K.ease_out((s - 0.1) / 0.18) if s < 0.5 else 1.0 - K.ease_in((s - 0.72) / 0.16)
    return K.add(arm, _cupping(rig, arm, close))


def _recharge_spin(t, dur):
    """The cage spins up three turns while cupped and stops where idle holds it."""
    return _idle_spin(0.0) + 1080.0 * K.smooth((t / dur - 0.22) / 0.55)


def _balanced(rock):
    """The wand level across the view, rocking about the hand like a balance beam."""
    return K.pose({"root": Q.rz(-3.0), "arm_r": Q.chain(Q.ry(6.0), Q.rx(-4.0)),
                   "hand_r": Q.chain(Q.rz(rock), Q.ry(30.0), Q.rx(16.0))},
                  {"root": (-1.0, 0.0, 4.0)})


def _looking(rig, turn):
    """The wand upright before the eye, turned `turn` degrees about its axis to show the lantern."""
    return K.pose({"root": Q.rz(-3.0), "arm_r": Q.rx(-6.0), "hand_r": Q.chain(Q.ry(4.0), Q.rx(-20.0)),
                   "staff": K.spin(rig, turn)},
                  {"root": (2.6, -2.0, -3.0)})


def _inspect_arm(rig, t, dur):
    """Balance it level (a wobble that dies away), raise it before the eye and turn it to look
    into the lantern, back to guard."""
    wobble = K.linear((t - 0.5) / 1.3)
    rock = 10.0 * math.sin(2.0 * math.pi * 2.5 * wobble) * (1.0 - wobble)
    return K.keyframed([(0.0, _home(rig)), (0.5, _balanced(rock), K.back_out), (1.8, _balanced(rock)),
                        (2.3, _looking(rig, -30.0)), (3.1, _looking(rig, 35.0)), (dur, _home(rig), K.back_out)], t)


def _inspect_spin(t, dur):
    """The cage given a half turn while it is looked at."""
    return _idle_spin(0.0) + 180.0 * K.smooth((t - 2.3) / 1.0)


draw = one_shot("draw", _draw_arm)
cast = one_shot("cast", _cast_arm)
recharge = one_shot("recharge", _recharge_arm, _recharge_spin)
inspect = one_shot("inspect", _inspect_arm, _inspect_spin)

ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", 0.4, False, cast),
    ("recharge", RECHARGE_SECONDS, False, recharge),
    ("inspect", 4.0, False, inspect),
]
EVENTS = [("cast", 2, "cast_release")]
