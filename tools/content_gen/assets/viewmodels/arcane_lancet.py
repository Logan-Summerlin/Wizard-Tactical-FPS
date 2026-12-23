"""Arcane Lancet viewmodel: the Lantern Wardens' rifle, a surveyor's instrument rather than a club.

The object: a slender staff of pale wood with a dark leather grip, a silver sleeve engraved with
graduations and a blade sight, and a tapered silver mount from which a long violet needle crystal
(the lancet) points down-range. Three silver stabiliser rings with glowing violet cross spokes ride
on the needle, each on a joint of its own; their spokes form a reticle when they line up. Under the
glowing needle sits a dim one: the glowing needle (joint `needle`) can slide back into the shaft,
which shows the dim needle, and slide out again, which lights it from the mount to the tip.

How it moves: idle is a marksman's level hold while the rings turn slowly in opposite directions;
draw raises the staff in one line while the needle slides out and the rings spin down into place;
cast darts the needle at the crosshair, pushes the staff straight back along its axis and flicks
each ring a quarter turn into lock (the rings are four-fold, so a quarter turn looks like none);
recharge brings the staff across with the needle dark and the rings slipped, the left hand turns
each ring back into line one after another, the needle lights and the staff is levelled; inspect
sights down the needle, then the left hand spins the middle ring and it runs down to a stop.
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

NAME = "v_arcane_lancet"
SHOWS = "an arcane lancet: a pale staff with a violet needle crystal in a silver mount and three stabiliser rings"
CAST_INTERVAL = 0.46       # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.4     # length the recharge clip is authored at
LEFT_HAND = True
IDLE_SECONDS = 6.0
CAST_SECONDS = 0.46
INSPECT_SECONDS = 4.2

# Distances along the grip axis from the grip point, in inches.
NEEDLE_AT = 8.6            # the needle joint: where the needle leaves the mount
SHEATHED = -8.2            # offset of the glowing needle when dark: inside the shaft and mount
RINGS = (                  # joint, distance, outer radius, quarter turns per idle loop (sign: direction)
    ("ring_a", 10.0, 1.4, 1.0),
    ("ring_b", 11.8, 1.2, -1.0),
    ("ring_c", 13.6, 1.0, 2.0),
)

_G = np.asarray(M.VSTAFF_JOINTS[3][2], np.float64)
_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))    # rig.up and rig.side
JOINTS = [("needle", "staff", tuple(_G + _D * NEEDLE_AT))] + [(n, "staff", tuple(_G + _D * a)) for n, a, _, _ in RINGS]

RECTS = {
    "scale": (0, 144, 32, 64),         # the graduated strip: u across, v along the shaft
    "needle_dim": (64, 144, 32, 32),   # the unlit needle: dark violet glass
}
PALETTE = {
    "sleeve": (46, 54, 76),
    "wrap": (48, 52, 70),
    "wood": [(0.0, (150, 130, 102)), (0.4, (188, 168, 134)), (0.75, (214, 198, 166)), (1.0, (234, 222, 196))],
    "wood_cap": (176, 156, 124),
    "metal": (190, 194, 206),
    "crystal": [(0.0, (64, 30, 150)), (0.5, (138, 98, 240)), (0.8, (178, 140, 255)), (1.0, (232, 220, 255))],
    "crystal_edge": (238, 230, 255),
    # The gloves (glove.py). Dark blue-grey leather, indigo trim, silver.
    "glove": (86, 90, 116), "glove_dark": (50, 54, 76), "glove_trim": (82, 66, 178), "glove_metal": (190, 194, 206),
    "glove_gem": (168, 130, 255), "stitch": (200, 206, 226),
}


# ===========================================================================
# Object
# ===========================================================================

def build(mb, rig):
    """Shaft, grip, silver bands and scale, mount, the two needles and the rings; returns the needle tip."""
    G, d, up = rig.G, rig.d, rig.up
    staff = rig.j("staff")
    M._along(mb, G, d, up, [(-16.0, 0.6, 0.6), (-3.0, 0.58, 0.58), (8.0, 0.5, 0.5)], 10, "wood", staff,
             cap_start="cap_wood")
    M._along(mb, G, d, up, [(-2.8, 0.56, 0.56), (-2.6, 0.67, 0.67), (2.4, 0.67, 0.67), (2.6, 0.56, 0.56)], 10,
             "wrap", staff, cap_start="cap_wood", cap_end="cap_wood")
    for at in (3.05, 6.15):
        M._along(mb, G, d, up, [(at - 0.2, 0.55, 0.55), (at - 0.12, 0.66, 0.66), (at + 0.12, 0.66, 0.66),
                                (at + 0.2, 0.55, 0.55)], 8, "metal", staff)
    _scale(mb, rig)
    M._along(mb, G, d, up, [(6.4, 0.56, 0.56), (6.8, 0.78, 0.78), (7.4, 0.76, 0.76), (8.2, 0.54, 0.54),
                            (8.6, 0.46, 0.46), (8.9, 0.38, 0.38)], 10, "metal", staff, cap_end="cap_metal",
             smooth_angle=40)
    M._along(mb, G, d, up, [(7.6, 0.27, 0.27), (14.2, 0.27, 0.27), (16.2, 0.01, 0.01)], 6, "needle_dim",
             staff, smooth_angle=20)
    base = rig.pos("needle")
    M._along(mb, base, d, up, [(-1.0, 0.31, 0.31), (5.6, 0.31, 0.31), (7.8, 0.012, 0.012)], 6, "crystal",
             rig.j("needle"), smooth_angle=20)
    for name, _, radius, _ in RINGS:
        _ring(mb, rig, name, radius)
    return base - G + d * 7.8


def _scale(mb, rig):
    """A flat silver strip inlaid along the side of the shaft that faces the camera: the graduations."""
    G, d = rig.G, rig.d
    view = -G - d * float(np.dot(-G, d))
    view /= np.linalg.norm(view)
    mb.box(G + d * 4.6 + view * 0.53, (0.14, 0.04, 1.35), axes=(np.cross(d, view), view, d),
           rects={"*": "metal", "+y": "scale"}, joint=rig.skin("staff"))


def _ring(mb, rig, name, radius):
    """A flat silver ring with four glowing spokes toward the needle (four-fold: a quarter turn looks the same)."""
    d, up, side = rig.d, rig.up, rig.side
    centre, joint = rig.pos(name), rig.j(name)
    w, inner = 0.11, radius - 0.15
    prof = [(-w, inner), (-w, radius), (w, radius), (w, inner), (-w, inner)]
    rings = [Ring(tuple(centre + d * a), r, r, i / 4.0, joint) for i, (a, r) in enumerate(prof)]
    mb.tube(rings, 12, d, up, "metal", smooth_angle=50)
    length = inner - 0.38
    for k in range(4):
        ang = math.pi / 2.0 * k
        radial = up * math.cos(ang) + side * math.sin(ang)
        mb.box(centre + radial * (0.38 + length / 2.0), (0.05, length / 2.0 + 0.02, 0.05),
               axes=(np.cross(d, radial), radial, d), rects={"*": "crystal"}, joint=rig.skin(name))


def paint(atlas, rng):
    """The scale (engraved ticks on bright silver) and the dark needle."""
    u, v = K.uv(atlas, "scale")
    h, w = u.shape
    silver = T._metal(rng, h, w, (214, 218, 228))
    step = (v * 24.0) % 1.0
    major = (np.floor(v * 24.0) % 4 == 0)
    ticks = (step < 0.22) & (u < np.where(major, 0.75, 0.4))
    rail = np.abs(u - 0.92) < 0.04
    marks = ((ticks | rail) & (v > 0.03) & (v < 0.97)).astype(np.float32)
    silver = silver * (1.0 - 0.7 * marks)[..., None]
    T._paint(atlas.img, atlas.rects["scale"], silver)
    atlas.masks("scale")[..., 0] = 0.6

    u, v = K.uv(atlas, "needle_dim")
    facets = np.abs(((u * 6.0) % 1.0) - 0.5) * 2.0
    glass = C.ramp(np.clip(0.25 + 0.2 * v - 0.15 * facets, 0.0, 1.0),
                   [(0.0, (26, 16, 44)), (0.5, (56, 38, 92)), (1.0, (96, 72, 150))])
    T._paint(atlas.img, atlas.rects["needle_dim"], glass)
    mp = atlas.masks("needle_dim")
    mp[..., 0] = 0.7
    mp[..., 1] = 0.08


# ===========================================================================
# Pose pieces
# ===========================================================================

def _rings(a, b, c) -> dict:
    """Turns of the three rings about the needle, in degrees."""
    return {name: Q.axis_angle(_D, deg) for (name, _, _, _), deg in zip(RINGS, (a, b, c))}


def _with(base, rot=None, move=None):
    """A copy of a pose with extra joint rotations and offsets."""
    r, m = base
    return {**r, **(rot or {})}, {**m, **(move or {})}


def _needle(offset: float) -> dict:
    """Offset of the glowing needle along its axis (SHEATHED: dark)."""
    return {"needle": _D * offset}


def _slide(offsets) -> dict:
    """Offsets of the three rings along the needle."""
    return {name: _D * off for (name, _, _, _), off in zip(RINGS, offsets)}


def _ramp(t, t0, t1, ease=K.smooth):
    return ease((t - t0) / (t1 - t0))


def _home(rig):
    return idle(rig, 0.0, IDLE_SECONDS)


# ===========================================================================
# Clips
# ===========================================================================

def idle(rig, t, dur):
    """A marksman's level hold: a slow, small breath; the rings turn a quarter (or half) turn per loop."""
    s = t / dur
    body = K.breathe(t, dur, lift=0.05, pitch=0.3, yaw=0.2)
    return _with(body, _rings(*(90.0 * sign * s for _, _, _, sign in RINGS)))


def draw(rig, t, dur):
    """Raised in one line from below; the needle slides out and the rings spin down and spread into place."""
    up_over = K.pose({"root": Q.rx(-1.2), "hand_r": Q.rx(-1.5)}, {"root": (0.0, 0.25, 0.15)})
    body = K.keyframed([(0.0, K.lowered(10.0)), (0.3, up_over, K.ease_out), (dur, _home(rig))], t)
    s = K.linear(t / dur)
    spin = (1.0 - s) ** 2.5
    rot = _rings(620.0 * spin, -560.0 * spin, 700.0 * spin)
    spread = 1.0 - K.back_out(_ramp(t, 0.16, 0.44, K.linear))
    move = {**_slide((-1.0 * spread, -2.4 * spread, -3.8 * spread)),
            **_needle(SHEATHED * (1.0 - K.back_out(_ramp(t, 0.14, 0.34, K.linear))))}
    return _with(body, rot, move)


def cast(rig, t, dur):
    """The needle darts at the crosshair, the staff pushes straight back along its axis, the rings jump up
    the needle and flick a quarter turn into lock one after another; back on target by 0.25 s."""
    home = _home(rig)
    gather = K.add(home, K.pose({"hand_r": Q.rx(0.6)}, {"root": tuple(_D * 0.1)}))
    shot = K.add(home, K.pose({"hand_r": Q.chain(Q.ry(0.8), Q.rx(-1.3)), "arm_r": Q.rx(-0.5)},
                              {"root": tuple(-_D * 0.85)}))
    settle = K.add(home, K.pose({"hand_r": Q.rx(0.3)}, {"root": tuple(_D * 0.1)}))
    body = K.keyframed([(0.0, home), (0.033, gather), (0.067, shot, K.ease_out), (0.15, settle),
                        (0.25, home), (dur, home)], t)
    flicks, jumps = [], []
    for i, (_, _, _, sign) in enumerate(RINGS):
        lag = 0.015 * i
        flicks.append(math.copysign(90.0, sign) * K.back_out(_ramp(t, 0.045 + lag, 0.125 + lag, K.linear)))
        jumps.append(0.5 * _pulse(t - lag, 0.06, 0.2))
    return _with(body, _rings(*flicks), {**_slide(jumps), **_needle(_pulse(t, 0.067, 0.22))})


def _pulse(t, peak, end):
    """0 -> 1 at `peak` (accelerating) -> 0 at `end` with a small undershoot: a dart out and back."""
    if t < peak:
        return K.ease_in(t / peak)
    return 1.0 - K.back_out(_ramp(t, peak, end, K.linear))


# Recharge: when each ring is turned home by the left hand (start, end), the angle it slipped to, how far
# it slid down the needle, and the side of a rim the finger takes (in the bind frame).
TWISTS = ((0.62, 0.86), (1.0, 1.24), (1.38, 1.62))
SLIPPED = (28.0, -34.0, 41.0)
SAG = (-0.35, -0.7, -1.05)
RIM_SIDE = -0.5 * _UP - 0.87 * _SIDE


def recharge(rig, t, dur):
    """Brought across, needle dark, rings slipped; the left hand turns each ring home; the needle lights."""
    home = _home(rig)
    turn = {"root": Q.chain(Q.ry(4.0), Q.rx(7.0)), "arm_r": Q.chain(Q.ry(16.0), Q.rz(18.0)), "hand_r": Q.rx(-6.0)}
    across = K.add(home, K.pose(turn, {"root": (1.2, -0.8, -2.0)}))
    nudge = K.add(across, K.pose({"arm_r": Q.rz(-2.5)}))
    check = K.add(home, K.pose({"root": Q.rx(-1.5), "hand_r": Q.rx(-2.0)}, {"root": (0.2, 0.2, 0.0)}))
    body = K.keyframed([(0.0, home), (0.45, across), (0.74, nudge), (1.12, across), (1.5, nudge),
                        (1.72, across), (2.05, check), (dur, home)], t)
    angles, slides = _recharge_rings(t)
    pose = _with(body, _rings(*angles), {**_slide(slides), **_needle(_recharge_needle(t))})
    w = _ramp(t, 0.3, 0.62) - _ramp(t, 1.66, 2.1)
    arm, hand = Q.chain(Q.ry(-16.0), Q.rx(-18.0)), Q.rz(-10.0 + 25.0 * _twist_phase(t))
    return _with(pose, *_left_on(rig, pose, _contact(rig, pose, t), w, arm, hand))


def _recharge_rings(t):
    """Ring turns and slides: they slip as the light drains, and each comes home under the finger."""
    loose = _ramp(t, 0.1, 0.5)
    angles, slides = [], []
    for (t0, t1), slip, sag in zip(TWISTS, SLIPPED, SAG):
        home = _ramp(t, t0, t1, K.back_out)
        angles.append(slip * loose + (math.copysign(90.0, slip) - slip) * home)
        slides.append(sag * loose * (1.0 - home))
    return angles, slides


def _recharge_needle(t):
    """Dark (drawn into the shaft) from 0.1 s, out and lit at 1.8 s."""
    return SHEATHED * (_ramp(t, 0.08, 0.3) - K.back_out(_ramp(t, 1.66, 1.84, K.linear)))


def _left_on(rig, pose, target, w, arm, hand):
    """The left arm and hand: forearm rotation `arm`, wrist rotation `hand`, and the middle fingertip on
    `target`, blended by w from the stowed arm (0) to the contact (1). Returns (rot, move)."""
    rot = {"arm_l": Q.slerp(Q.IDENTITY, arm, w), "hand_l": Q.slerp(Q.IDENTITY, hand, w)}
    reach = _reach(rig, _with(pose, rot), target)
    stowed = np.asarray(K.LEFT_STOWED, np.float64)
    return rot, {"arm_l": stowed + (reach - stowed) * w}


def _twist_phase(t):
    """0 at the start of each turn, 1 at its end, back to 0 while the hand travels to the next ring."""
    for i, (t0, t1) in enumerate(TWISTS):
        nxt = TWISTS[i + 1][0] if i + 1 < len(TWISTS) else t1 + 0.14
        if t <= t1:
            return _ramp(t, t0, t1)
        if t <= nxt:
            return 1.0 - _ramp(t, t1, nxt)
    return 0.0


def _contact(rig, pose, t):
    """Where the fingertip is: on the rim of the ring it turns, or on its way from one ring to the next."""
    for i, (t0, t1) in enumerate(TWISTS):
        if t <= t1:
            if i == 0 or t >= t0:
                return _rim(rig, pose, RINGS[i])
            prev = _rim(rig, pose, RINGS[i - 1])
            s = _ramp(t, TWISTS[i - 1][1], t0)
            out = prev - _world(rig, pose)[1][rig.j(RINGS[i - 1][0])]
            return prev + (_rim(rig, pose, RINGS[i]) - prev) * s + out * 0.5 * math.sin(math.pi * s)
    return _rim(rig, pose, RINGS[-1])


def _rim(rig, pose, ring, side=RIM_SIDE):
    """A point just outside a ring's rim on `side` (bind frame, toward the left hand); it turns with the ring."""
    name, _, radius, _ = ring
    wr, wp = _world(rig, pose)
    return wp[rig.j(name)] + Q.rotate(wr[rig.j(name)], side * (radius + 0.4))


def _world(rig, pose):
    """World rotations and positions of every joint in a pose."""
    rot, move = pose
    local = rig.sk.local
    trans = {n: local[rig.j(n)] + np.asarray(off, np.float64) for n, off in move.items()}
    return rig.sk.fk(rot, trans)


def _fingertip(rig):
    """The left middle fingertip in the bind pose (the open hand of glove.py)."""
    E, W = rig.pos("arm_l"), rig.pos("hand_l")
    af = (W - E) / np.linalg.norm(W - E)
    normal, across = M._perp_basis(af, np.array([-1.0, -0.2, 0.0]))
    across = -across if across[1] < 0.0 else across
    tip = W + af * 4.2 + across * 0.42
    for bend in (30.0, 46.0, 62.0):
        tip = tip + (af * math.cos(math.radians(bend)) + normal * math.sin(math.radians(bend))) * 1.0
    return tip


def _reach(rig, pose, target):
    """The arm_l offset that puts the left middle fingertip on `target` (the forearm keeps its rotation)."""
    rot, move = pose
    wr, wp = _world(rig, (rot, {**move, "arm_l": (0.0, 0.0, 0.0)}))
    hand = rig.j("hand_l")
    tip = wp[hand] + Q.rotate(wr[hand], _fingertip(rig) - rig.pos("hand_l"))
    return Q.rotate(Q.conj(wr[rig.j("root")]), target - tip)


def inspect(rig, t, dur):
    """Sights down the needle (the rings' spokes line up into a reticle), turns the staff to show its head,
    and the left hand spins the middle ring, which runs down to a stop; then back to the hold."""
    home = _home(rig)
    sight = K.pose({"hand_r": Q.chain(Q.rz(-6.0), Q.between(_D, (0.03, 0.1, 1.0))), "arm_r": Q.ry(4.0)},
                   {"root": (2.4, 1.2, -1.0)})
    sight_late = K.add(sight, K.pose({"root": Q.rx(0.6)}, {"root": (0.0, -0.1, 0.1)}))
    show = K.add(_aim(rig, (0.6, 0.25, 0.76), (-3.6, -5.0, 12.5)), K.pose({"hand_r": Q.rx(-4.0)}))
    watch = K.add(show, K.pose({"root": Q.chain(Q.ry(-3.0), Q.rx(-2.0))}, {"root": (-0.2, 0.3, -0.4)}))
    body = K.keyframed([(0.0, home), (0.55, sight, K.back_out), (1.35, sight_late), (1.85, show),
                        (2.1, show), (3.5, watch), (dur, home)], t)
    pose = _with(body, _rings(0.0, _inspect_spin(t), 0.0))
    held = _with(body, _rings(0.0, _inspect_spin(min(t, 2.05)), 0.0))
    w = _ramp(t, 1.55, 1.95) - _ramp(t, 2.05, 2.6)
    flick = _rim(rig, held, RINGS[1], _UP)
    return _with(pose, *_left_on(rig, pose, flick, w, Q.chain(Q.ry(-24.0), Q.rx(4.0)), Q.rz(-25.0)))


def _inspect_spin(t):
    """The middle ring: dragged a little by the finger, then spinning free and slowing to a stop two turns on."""
    if t < 2.05:
        return -40.0 * K.ease_in(_ramp(t, 1.95, 2.05, K.linear))
    return -40.0 - 680.0 * K.ease_out(_ramp(t, 2.05, 3.65, K.linear))


def _aim(rig, direction, grip_at):
    """The whole view model turned so the needle points along `direction` with the grip at `grip_at`."""
    turn = Q.between(_D, direction)
    return K.pose({"root": turn}, {"root": tuple(np.asarray(grip_at) - Q.rotate(turn, rig.G))})


ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", CAST_SECONDS, False, cast),
    ("recharge", RECHARGE_SECONDS, False, recharge),
    ("inspect", INSPECT_SECONDS, False, inspect),
]
EVENTS = [("cast", 2, "cast_release")]
