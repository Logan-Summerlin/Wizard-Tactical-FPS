"""Stormcaller Staff viewmodel: the Ashen Covenant's rifle, a hitscan lightning bolt every 0.5 s.

The object: a long, knotted staff of fire-blackened wood strapped with iron bands, a leather
grip under the right hand, copper wire lashed around the neck and an iron collar from which
three jagged horn-like prongs rise and hook inward. A blue-white crystal shard hangs in the gap
between the prongs on a joint of its own (`crystal`); below the collar a rotor of three iron
vanes tipped with charged stones spins on the shaft (`rotor`).

How it moves: idle holds it like a rifle at the low ready, the crystal trembling and the rotor
turning slowly. A cast is rifle recoil: the head snaps level toward the crosshair and kicks
straight back and up within two frames, the crystal jolts in its gap and the rotor whips a
third of a turn, one fast damped shake, then a clean return well before the next cast.
Recharge tips the staff across the body with the crystal sunk and dead, the left hand cranks
the rotor twice and rips down the copper coil, the crystal stutters back to life and the
staff is shouldered again. Inspect raises the head to look at the prongs, rolls it, and the
left hand flicks the rotor into a long spin.
"""

from __future__ import annotations

import math

import numpy as np

from .. import common as C
from .. import models as M
from .. import modeltex as T
from .. import quat as Q
from ..mesh import Ring
from . import kit as K

NAME = "v_stormcaller_staff"
SHOWS = "a fire-blackened iron-strapped staff with a blue-white crystal held between three horned prongs"
CAST_INTERVAL = 0.5          # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.5       # length the recharge clip is authored at
LEFT_HAND = True
IDLE_SECONDS = 4.0
CAST_SECONDS = 0.42
INSPECT_SECONDS = 4.0

RECTS = {"copper": (0, 144, 32, 32)}
PALETTE = {
    "wrap": (58, 44, 36),
    "wood": [(0.0, (12, 10, 10)), (0.4, (26, 21, 19)), (0.75, (42, 33, 28)), (1.0, (66, 46, 34))],
    "wood_cap": (24, 19, 17),
    "metal": (74, 74, 80),
    "crystal": [(0.0, (40, 58, 170)), (0.5, (116, 144, 255)), (0.8, (192, 210, 255)), (1.0, (246, 250, 255))],
    "crystal_edge": (236, 244, 255),
    # The gloves (glove.py). Storm-grey leather, blue trim, brass.
    "sleeve": (50, 46, 54), "glove": (82, 78, 88), "glove_dark": (46, 44, 54), "glove_trim": (44, 72, 164),
    "glove_metal": (204, 160, 66), "glove_gem": (130, 178, 255), "stitch": (214, 180, 100),
}

# Distances along the grip axis from the grip point G, inches.
BUTT = -26.0
GRIP = (-2.8, 2.6)
BANDS = (-13.0, -6.6, 3.25)
COIL = (3.7, 5.6)
ROTOR = 6.3
COLLAR = (6.8, 8.15)
CRYSTAL = 10.6
VANE_REACH = 1.75            # the stones' distance from the axis
SUNK = 2.6                   # how far a spent crystal sinks into the collar

_G = np.array(M.VSTAFF_JOINTS[-1][2], np.float64)
JOINTS = [
    ("rotor", "staff", tuple(_G + M.STAFF_DIR * ROTOR)),
    ("crystal", "staff", tuple(_G + M.STAFF_DIR * CRYSTAL)),
]


# ===========================================================================
# Object
# ===========================================================================

def _taper(mb, pts, radii, front, rect, joint, sides=4):
    """A thin tapering tube through `pts`, one short tube per segment (the loose wire, the barbs)."""
    for i in range(len(pts) - 1):
        seg = [Ring(tuple(pts[i]), radii[i], radii[i], i / (len(pts) - 1), joint),
               Ring(tuple(pts[i + 1]), radii[i + 1], radii[i + 1], (i + 1) / (len(pts) - 1), joint)]
        mb.tube(seg, sides, pts[i + 1] - pts[i], front, rect, cap_start="cap_metal" if i == 0 else None,
                cap_end="cap_metal" if i == len(pts) - 2 else None, smooth_angle=35)


def _radial(rig, degrees):
    a = math.radians(degrees)
    return rig.up * math.cos(a) + rig.side * math.sin(a)


def _shaft(mb, rig, joint):
    """Knotted, slightly thicker below the hand, thinning into the collar."""
    rng = C.rng_for(f"{NAME}/shaft")
    stations = (BUTT, -20.0, -15.5, -11.0, -8.5, -4.2, 0.0, 3.0, 5.0, COLLAR[0] + 0.5)
    radii = (0.74, 0.76, 0.72, 0.75, 0.7, 0.66, 0.6, 0.6, 0.58, 0.55)
    rings = []
    for i, (a, r) in enumerate(zip(stations, radii)):
        knot = rng.uniform(-0.05, 0.07) if 0 < a < 3.0 or a < GRIP[0] else 0.0
        rings.append(Ring(tuple(rig.G + rig.d * a), r + knot, (r + knot) * rng.uniform(0.92, 1.04),
                          1.0 - i / (len(stations) - 1), joint))
    mb.tube(rings, 9, rig.d, rig.up, "wood", smooth_angle=70)
    M._along(mb, rig.G, rig.d, rig.up, [(GRIP[0], 0.6, 0.6), (GRIP[0] + 0.2, 0.67, 0.67), (GRIP[1] - 0.2, 0.67, 0.67),
                                        (GRIP[1], 0.6, 0.6)], 10, "wrap", joint)


def _irons(mb, rig, joint):
    """Iron bands on the shaft, the rotor's bearing and the collar the prongs grow from."""
    for a in BANDS:
        r = 0.78 if a < 0 else 0.66
        M._along(mb, rig.G, rig.d, rig.up, [(a - 0.24, r - 0.06, r - 0.06), (a, r + 0.1, r + 0.1),
                                            (a + 0.24, r - 0.06, r - 0.06)], 9, "metal", joint, smooth_angle=30)
    M._along(mb, rig.G, rig.d, rig.up, [(ROTOR - 0.35, 0.64, 0.64), (ROTOR, 0.76, 0.76), (ROTOR + 0.35, 0.64, 0.64)],
             9, "metal", joint, smooth_angle=30)
    M._along(mb, rig.G, rig.d, rig.up, [(COLLAR[0], 0.6, 0.6), (7.3, 0.82, 0.82), (7.85, 0.98, 0.98),
                                        (COLLAR[1], 0.84, 0.84)], 9, "metal", joint, cap_end="cap_metal",
             smooth_angle=40)


def _coil(mb, rig, joint):
    """Copper wire lashed around the neck (a painted coil) with a loose end sticking out."""
    a0, a1 = COIL
    M._along(mb, rig.G, rig.d, rig.up, [(a0, 0.6, 0.6), (a0 + 0.12, 0.7, 0.7), (a1 - 0.12, 0.7, 0.7), (a1, 0.6, 0.6)],
             10, "copper", joint, smooth_angle=50)
    out = _radial(rig, 150.0)
    end = rig.G + rig.d * a1 + out * 0.68
    _taper(mb, [end, end + out * 0.5 + rig.d * 0.3, end + out * 0.9 - rig.d * 0.2], (0.07, 0.06, 0.05), rig.d,
           "copper", joint, sides=3)


def _prongs(mb, rig, joint):
    """Three jagged horns from the collar, flaring out and hooking in over the crystal, each
    with a backward barb."""
    path = ((7.7, 0.72, 0.0), (8.9, 1.38, 6.0), (10.3, 1.68, 14.0), (11.8, 1.5, 24.0), (13.0, 1.0, 34.0),
            (13.9, 0.5, 40.0))
    radii = (0.34, 0.29, 0.23, 0.16, 0.09, 0.02)
    for k in range(3):
        base = 30.0 + 120.0 * k
        pts = [rig.G + rig.d * a + _radial(rig, base + twist) * r for a, r, twist in path]
        rings = [Ring(tuple(p), rr, rr * 1.3, i / (len(pts) - 1), joint) for i, (p, rr) in enumerate(zip(pts, radii))]
        mb.tube(rings, 4, rig.d, _radial(rig, base), "metal", cap_start="cap_metal", smooth_angle=35)
        out = _radial(rig, base + 14.0)
        _taper(mb, [pts[2] - rig.d * 0.1, pts[2] + out * 0.75 - rig.d * 0.6], (0.13, 0.02), rig.d, "metal", joint,
               sides=3)


def _crystal(mb, rig):
    """A jagged blue-white shard, flattened a little, on its own joint."""
    joint = rig.j("crystal")
    c = rig.pos("crystal")
    prof = ((-1.55, 0.03, 0.03), (-0.95, 0.34, 0.27), (-0.15, 0.5, 0.38), (0.45, 0.44, 0.34), (1.1, 0.22, 0.18),
            (1.75, 0.02, 0.02))
    rings = [Ring(tuple(c + rig.d * a * 1.15), rs * 1.15, rf * 1.15, i / (len(prof) - 1), joint)
             for i, (a, rs, rf) in enumerate(prof)]
    mb.tube(rings, 6, rig.d, rig.up, "crystal", cap_start="crystal", cap_end="crystal", smooth_angle=20,
            phase=math.pi / 6)


def _stone(mb, c, size, axes, joint):
    """A small octahedral charged stone."""
    a0, a1, a2 = axes
    verts = [c + a0 * size * 1.3, c - a0 * size * 1.3, c + a1 * size, c - a1 * size, c + a2 * size, c - a2 * size]
    uvs = [mb._uv("crystal", 0.5, 0.0), mb._uv("crystal", 0.5, 1.0), mb._uv("crystal", 0.0, 0.5),
           mb._uv("crystal", 1.0, 0.5), mb._uv("crystal", 0.25, 0.5), mb._uv("crystal", 0.75, 0.5)]
    tris = [(0, 2, 4), (0, 4, 3), (0, 3, 5), (0, 5, 2), (1, 4, 2), (1, 3, 4), (1, 5, 3), (1, 2, 5)]
    mb.triangles(verts, uvs, tris, [(joint, joint, 1.0)] * 6, smooth_angle=10)


def _rotor(mb, rig):
    """Three pitched iron vanes around the bearing, each tipped with a charged stone. Exactly
    three-fold symmetric, so a turn of 120 degrees looks like none."""
    joint = rig.j("rotor")
    c = rig.pos("rotor")
    for k in range(3):
        out = _radial(rig, 30.0 + 120.0 * k)
        tangent = np.cross(rig.d, out)
        pitch = Q.axis_angle(out, 30.0)
        mb.box(c + out * 1.15, (0.45, 0.06, 0.32), axes=(out, Q.rotate(pitch, tangent), Q.rotate(pitch, rig.d)),
               rects={"*": "metal"}, joint=(joint, joint, 1.0))
        _stone(mb, c + out * VANE_REACH, 0.2, (out, tangent, rig.d), joint)


def build(mb, rig):
    """The object in the hand; returns the focus tip's offset from the grip (the crystal)."""
    joint = rig.j("staff")
    _shaft(mb, rig, joint)
    _irons(mb, rig, joint)
    _coil(mb, rig, joint)
    _prongs(mb, rig, joint)
    _crystal(mb, rig)
    _rotor(mb, rig)
    return rig.d * CRYSTAL


def paint(atlas, rng):
    """The copper lashing: tight turns of wire with a little verdigris."""
    u, v = K.uv(atlas, "copper")
    h, w = u.shape
    base = T._metal(rng, h, w, (156, 84, 46))
    turns = 0.5 + 0.5 * np.cos(v * 2.0 * math.pi * 14.0 + u * 2.0 * math.pi)
    base *= (0.55 + 0.6 * turns ** 0.6)[..., None]
    green = (rng.random((h, w)) > 0.97).astype(np.float32) * (turns < 0.3)
    base = C.lerp(base, C.rgb((70, 120, 96)), (0.6 * green)[..., None])
    atlas.put("copper", base, spec=0.55)


# ===========================================================================
# Clips
# ===========================================================================

# The low ready: the head down and right of the crosshair.
READY = K.pose({"hand_r": Q.chain(Q.ry(-3.0), Q.rx(4.0))}, {"root": (-0.3, -0.4, 0.0)})


def _spin(rig, degrees):
    """Rotation of a joint about the grip axis (the rotor; `staff` turns in the hand)."""
    return Q.axis_angle(rig.d, degrees)


def _tremble(t, period, amp):
    """The crystal's nervous jitter: an offset that loops over `period` seconds, zero at its start."""
    x = 0.6 * K.wave(t, period / 11) + 0.4 * K.wave(t, period / 29)
    y = 0.5 * K.wave(t, period / 17) - 0.5 * K.wave(t, period / 37)
    z = K.wave(t, period / 13)
    return (amp * x, amp * y, amp * 0.6 * z)


def idle(rig, t, dur):
    rot, move = K.add(READY, K.breathe(t, dur))
    rot["rotor"] = _spin(rig, 120.0 * t / dur)
    move["crystal"] = _tremble(t, dur, 0.035)
    return rot, move


def _home(rig):
    return idle(rig, 0.0, IDLE_SECONDS)


def _at(rig, rot=None, move=None):
    """The idle pose with offsets layered on it."""
    return K.add(_home(rig), K.pose(rot, move))


def _world(rig, body):
    """World rotation and position of every joint for a pose."""
    rot, move = body
    local = rig.sk.local
    trans = {name: local[rig.j(name)] + np.asarray(off, np.float64) for name, off in move.items()}
    return rig.sk.fk(rot, trans)


def _left_on_staff(rig, body, along, around, reach, forearm):
    """arm_l and hand_l placed so the left palm presses on the staff `along` inches from the
    grip, on the side `around` degrees about the shaft and `reach` inches from its axis,
    the forearm along view-space `forearm` and the palm turned toward the axis."""
    wr, wp = _world(rig, body)
    qs, ps = wr[rig.j("staff")], wp[rig.j("staff")]
    radial = Q.rotate(qs, _radial(rig, around))
    fingers = np.asarray(forearm, np.float64) / np.linalg.norm(forearm)
    facing = -radial + fingers * float(np.dot(radial, fingers))
    elbow, wrist = rig.pos("arm_l"), rig.pos("hand_l")
    af = (wrist - elbow) / np.linalg.norm(wrist - elbow)
    palm = M._perp_basis(af, np.array([-1.0, -0.2, 0.0]))[0]
    q1 = Q.between(af, fingers)
    n1 = Q.rotate(q1, palm)
    roll = math.degrees(math.atan2(float(np.dot(np.cross(n1, facing), fingers)), float(np.dot(n1, facing))))
    arm = Q.chain(Q.axis_angle(fingers, roll), q1)
    contact_bind = wrist + af * 3.6 + palm * 0.7
    target = ps + Q.rotate(qs, rig.d * along) + radial * reach
    elbow_world = target - Q.rotate(arm, contact_bind - elbow)
    inv_root = Q.conj(wr[rig.j("root")])
    local_rot = Q.mul(inv_root, arm)
    local_pos = Q.rotate(inv_root, elbow_world - wp[rig.j("root")])
    return K.pose({"arm_l": local_rot, "hand_l": Q.IDENTITY}, {"arm_l": local_pos - elbow})


FOREARM = (-0.3, 0.62, 0.72)   # the left forearm reaches up and away from below the screen
STOWED = K.pose({"arm_l": Q.IDENTITY, "hand_l": Q.IDENTITY}, {"arm_l": K.LEFT_STOWED})


def _with_left(body, left, weight):
    """The body pose with the left arm blended from stowed (0) to `left` (1)."""
    rot, move = body
    lrot, lmove = K.blend(STOWED, left, weight)
    return {**rot, **lrot}, {**move, **lmove}


def _ramp(t, keys, ease=K.smooth):
    """A scalar keyed over time: keys [(time, value), ...]."""
    if t <= keys[0][0]:
        return keys[0][1]
    for (t0, v0), (t1, v1) in zip(keys, keys[1:]):
        if t <= t1:
            return v0 + (v1 - v0) * ease((t - t0) / (t1 - t0))
    return keys[-1][1]


# ----------------------------------------------------------------- draw

def draw(rig, t, dur):
    s = t / dur
    swing = K.pose({"root": Q.chain(Q.rx(12.0), Q.rz(-6.0)), "hand_r": Q.rx(-14.0)}, {"root": (-1.2, -5.0, -1.5)})
    over = _at(rig, {"root": Q.rx(-2.2), "hand_r": Q.rx(-3.0)}, {"root": (0.1, 0.35, 0.25)})
    under = _at(rig, {"root": Q.rx(0.6)}, {"root": (0.0, -0.08, -0.06)})
    rot, move = K.keyframed([(0.0, K.lowered()), (0.18 * dur, K.add(_home(rig), swing), K.ease_in),
                             (0.56 * dur, over, K.ease_out), (0.8 * dur, under), (dur, _home(rig))], t)
    rot["rotor"] = _spin(rig, -360.0 * (1.0 - K.ease_out(s)) ** 2)
    sunk = 1.0 - K.back_out((s - 0.42) / 0.3)
    move["crystal"] = np.asarray(_tremble(t, dur, 0.05 * (1.0 - s))) - rig.d * SUNK * sunk
    return rot, move


# ----------------------------------------------------------------- cast

def cast(rig, t, dur):
    """Rifle recoil: levelled at the crosshair on frame 1 (the bolt leaves), kicked back and
    climbing on frame 2, one damped shake, then a clean return well before the next cast."""
    aim = _at(rig, {"root": Q.rx(-1.5), "arm_r": Q.ry(3.0), "hand_r": Q.chain(Q.ry(-4.0), Q.rx(10.0))},
              {"root": (1.0, 1.4, -0.9)})
    kick = _at(rig, {"root": Q.chain(Q.rx(-3.0), Q.rz(1.5)), "arm_r": Q.chain(Q.rx(-3.0), Q.ry(2.0)),
                     "hand_r": Q.chain(Q.ry(-2.0), Q.rx(5.0))}, {"root": (0.8, 1.0, -1.5)})
    shake = _at(rig, {"root": Q.chain(Q.rx(-1.8), Q.rz(-1.2)), "hand_r": Q.rx(3.0)}, {"root": (0.3, 0.5, -0.9)})
    settle = _at(rig, {"root": Q.chain(Q.rx(-0.5), Q.rz(0.5))}, {"root": (0.1, 0.15, -0.25)})
    rot, move = K.keyframed([(0.0, _home(rig)), (0.033, aim, K.ease_out), (0.066, kick, K.ease_out),
                             (0.11, shake), (0.17, settle), (0.36, _home(rig)), (dur, _home(rig))], t)
    rot["rotor"] = _spin(rig, 120.0 * K.ease_out(t / 0.3))
    jolt = _ramp(t, [(0.0, 0.0), (0.033, -0.55), (0.1, 0.22), (0.16, -0.08), (0.24, 0.0)])
    move["crystal"] = np.asarray(_tremble(t, dur, 0.05 * max(0.0, 1.0 - t / 0.2))) + rig.d * jolt
    return rot, move


# ------------------------------------------------------------- recharge

def _recharge_body(rig, s):
    """The staff tipped across the body, jerked by each crank and by the coil pull."""
    tipped = _at(rig, {"root": Q.chain(Q.rx(-4.0), Q.rz(-6.0)), "arm_r": Q.ry(14.0),
                       "hand_r": Q.chain(Q.ry(18.0), Q.rz(-20.0))}, {"root": (0.5, 0.0, 0.5)})
    crank = K.add(tipped, K.pose({"root": Q.rz(-2.0)}, {"root": (0.15, -0.15, 0.0)}))
    pulled = K.add(tipped, K.pose({"root": Q.rx(2.5)}, {"root": (0.1, -0.5, -0.2)}))
    over = _at(rig, {"root": Q.rx(-1.4), "hand_r": Q.rx(-1.5)}, {"root": (0.0, 0.25, -0.3)})
    return K.keyframed([(0.0, _home(rig)), (0.32, tipped), (0.6, crank), (0.75, tipped), (1.02, crank),
                        (1.17, tipped), (1.5, pulled, K.ease_in), (1.68, tipped), (1.9, tipped),
                        (2.2, over), (2.5, _home(rig))], s)


def _recharge_left(rig, body, s):
    """Push a vane down the near side twice (the rotor coasts on to the next vane between the
    strokes), then grab the copper coil and rip the hand down it, and let go."""
    around = _ramp(s, [(0.36, 270.0), (0.62, 190.0), (0.8, 270.0), (1.06, 190.0), (1.3, 240.0)])
    lift = 0.5 * (math.sin(math.pi * K.linear((s - 0.62) / 0.18)) + math.sin(math.pi * K.linear((s - 1.06) / 0.14)))
    along = _ramp(s, [(1.1, ROTOR), (1.24, COIL[1] - 0.2), (1.32, COIL[1] - 0.2), (1.48, COIL[0] + 0.1)], K.ease_in)
    reach = _ramp(s, [(1.16, VANE_REACH - 0.2), (1.3, 0.8)]) + lift
    weight = _ramp(s, [(0.14, 0.0), (0.36, 1.0), (1.52, 1.0), (1.8, 0.0)])
    return _with_left(body, _left_on_staff(rig, body, along, around, reach, FOREARM), weight)


def _recharge_rotor(s):
    """Follows the hand down each stroke, coasts to the next vane, spins up hard after the pull."""
    stroke = _ramp(s, [(0.36, 0.0), (0.62, -80.0), (0.8, -80.0), (1.06, -160.0)])
    coast = _ramp(s, [(0.62, 0.0), (0.8, -40.0), (1.06, -40.0), (1.24, -80.0)], K.ease_out)
    spin = _ramp(s, [(1.48, 0.0), (2.5, -840.0)], K.ease_out)
    return stroke + coast + spin


def _recharge_crystal(rig, t, s):
    """Sinks dead into the collar, stutters back to life when the coil is ripped down."""
    life = _ramp(s, [(0.0, 1.0), (0.3, 0.0), (1.5, 0.0), (1.55, 0.6), (1.6, 0.25), (1.66, 0.9), (1.72, 0.7),
                     (1.8, 1.08), (1.95, 1.0)], K.ease_out)
    fizz = 0.12 * max(0.0, 1.0 - abs(s - 1.75) / 0.4)
    return np.asarray(_tremble(t, RECHARGE_SECONDS, fizz)) - (rig.d * SUNK + rig.up * 0.25) * (1.0 - life)


def recharge(rig, t, dur):
    s = t * RECHARGE_SECONDS / dur
    body = _recharge_body(rig, s)
    rot, move = _recharge_left(rig, body, s)
    rot["rotor"] = _spin(rig, _recharge_rotor(s))
    move["crystal"] = _recharge_crystal(rig, t, s)
    return rot, move


# -------------------------------------------------------------- inspect

def inspect(rig, t, dur):
    """Raise the head to look at the prongs, roll it, flick the rotor, watch it spin, back."""
    show = _at(rig, {"root": Q.chain(Q.ry(4.0), Q.rz(-10.0)), "hand_r": Q.chain(Q.ry(22.0), Q.rx(-12.0))},
               {"root": (2.4, 0.4, 0.8)})
    tilt = K.add(show, K.pose({"root": Q.rz(-4.0), "hand_r": Q.rx(-4.0)}, {"root": (0.3, 0.3, -0.3)}))
    body = K.keyframed([(0.0, _home(rig)), (0.65, show), (1.6, show), (2.0, tilt), (3.3, tilt),
                        (dur, _home(rig))], t)
    roll = _ramp(t, [(0.2, 0.0), (0.7, -50.0), (1.6, 55.0), (2.0, 20.0), (3.3, 20.0), (dur, 0.0)])
    body = K.add(body, K.pose({"staff": _spin(rig, roll)}))
    sweep = _ramp(t, [(1.62, 215.0), (1.76, 140.0)], K.ease_in)
    left = _left_on_staff(rig, body, ROTOR, sweep, VANE_REACH + 0.15, (-0.15, 0.8, 0.58))
    rot, move = _with_left(body, left, _ramp(t, [(1.3, 0.0), (1.6, 1.0), (1.78, 1.0), (2.15, 0.0)]))
    rot["rotor"] = _spin(rig, _ramp(t, [(1.7, 0.0), (3.7, -840.0)], K.ease_out))
    crackle = 0.03 + 0.12 * _ramp(t, [(1.75, 0.0), (1.85, 1.0), (2.6, 0.0)])
    move["crystal"] = _tremble(t, dur, crackle)
    return rot, move


ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", CAST_SECONDS, False, cast),
    ("recharge", RECHARGE_SECONDS, False, recharge),
    ("inspect", INSPECT_SECONDS, False, inspect),
]
EVENTS = [("cast", 1, "cast_release")]
