"""Fireball Staff viewmodel: the heavy weapon, a rocket launcher that throws slow fireballs.

The object: a thick staff of charred oak, scorched black toward the head and shod with
blackened iron. Its head is an iron brazier bowl full of coals with three curved claws
holding a burning ember orb wrapped in three flame tongues; two loose iron rings hang
on the shaft under the bowl and rattle. The orb (`ember`) bobs and turns on its own
joint, its flame tongues (`petal_0..2`) open to swell and flare, and it can sink under
the coals so the cage goes dark. The rings swing on `irons`.

How it moves: everything is heavy. The idle hangs low and slow while the orb bobs and
turns in its cage. The draw hauls the staff up from below, overshoots and sags under its
weight while the orb drops into the cage. The cast is a two-handed heave: a short
wind-back, the left hand slams onto the shaft above the right and both shove the head
at the crosshair, then the fireball kicks the staff hard up and back and it sinks
slowly home. The recharge tips the dark brazier toward the player, the left hand cups
and fans it until the ember catches, swells and flares, and the staff is shouldered
again. The inspect turns the brazier to watch the orb, then knocks ash off the shaft.
"""

from __future__ import annotations

import math

import numpy as np

from .. import common as C
from .. import models as M
from .. import modeltex as T
from .. import noise as N
from .. import quat as Q
from ..mesh import Ring
from . import kit as K

NAME = "v_fireball_staff"
SHOWS = "fireball staff: a charred oak staff with an iron brazier head holding a burning ember"
CAST_INTERVAL = 0.75        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.8      # length the recharge clip is authored at
IDLE_SECONDS = 4.0
CAST_SECONDS = 0.75
INSPECT_SECONDS = 4.2
LEFT_HAND = True

# Distances along the grip axis from the grip point G (inches).
BOWL_START = 6.9            # the shaft enters the brazier bowl
COAL_BED = 9.15             # the bowl's rim, capped by a bed of coals
ORB_ALONG = 11.3            # centre of the ember orb, hovering in the claws above the coals
ORB_R = 1.05
SINK = 3.2                  # how far the orb sinks to hide under the coals
RING_ALONG = (6.2, 6.6)     # the loose iron rings, hung on `irons`
GRIP_ROLL = 90.0            # the left hand comes at the shaft from below and to the left
GRIP_L = 3.9                # where the left hand takes the shaft in the heave
PETAL_AZ = (0.0, 120.0, 240.0)  # flame tongues around the orb (degrees from `up`)
CLAW_AZ = (60.0, 180.0, 300.0)   # the claws, between the tongues

_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))
_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)


def _radial(az: float) -> np.ndarray:
    a = math.radians(az)
    return _UP * math.cos(a) + _SIDE * math.sin(a)


def _orb_centre() -> np.ndarray:
    return _G + _D * ORB_ALONG


JOINTS = [
    ("ember", "staff", tuple(_orb_centre())),
    *[(f"petal_{i}", "ember", tuple(_orb_centre() + _D * 0.55 + _radial(az) * 0.8)) for i, az in enumerate(PETAL_AZ)],
    ("irons", "staff", tuple(_G + _D * 6.4)),
]

RECTS = {"coal": (0, 144, 32, 32)}

PALETTE = {
    "wood": [(0.0, (22, 15, 12)), (0.45, (50, 34, 24)), (0.8, (84, 58, 40)), (1.0, (112, 80, 54))],
    "wood_cap": (30, 22, 18),
    "metal": (60, 56, 54),
    "crystal": [(0.0, (255, 250, 200)), (0.3, (255, 210, 90)), (0.65, (255, 140, 50)), (1.0, (200, 50, 20))],
    "crystal_edge": (255, 236, 170),
    # The gloves (glove.py). Dark leather, ember trim.
    "sleeve": (66, 46, 42), "glove": (98, 64, 46), "glove_dark": (54, 36, 30), "glove_trim": (158, 50, 26),
    "glove_metal": (178, 124, 62), "glove_gem": (255, 150, 50), "stitch": (208, 150, 92),
}


# ===========================================================================
# Object
# ===========================================================================

def _shaft(mb, rig) -> None:
    """Charred oak: thin enough under the hand, knotty and thick above it, into the bowl."""
    rng = C.rng_for(f"model/{NAME}/shaft")
    prof = [(-24.0, 0.66), (-12.0, 0.64), (-4.0, 0.62), (-2.6, 0.6), (2.4, 0.6), (3.6, 0.7), (4.4, 0.66),
            (5.6, 0.72), (6.4, 0.68), (BOWL_START + 0.3, 0.7)]
    a0, a1 = prof[0][0], prof[-1][0]
    rings = []
    for a, r in prof:
        jitter = 0.0 if -3.0 < a < 2.6 else rng.uniform(-0.03, 0.05)
        rings.append(Ring(tuple(rig.G + rig.d * a), r + jitter, r - jitter, (a1 - a) / (a1 - a0), rig.j("staff")))
    mb.tube(rings, 10, rig.d, rig.up, "wood", cap_start="cap_wood", smooth_angle=70)


def _iron_band(mb, rig, along: float, joint: int, tilt: float = 0.0, drop: float = 0.0) -> None:
    """An iron ring around the shaft; tilt and drop hang a loose one off the shaft."""
    axis = Q.rotate(Q.axis_angle(rig.side, tilt), rig.d)
    centre = rig.G + rig.d * along - rig.up * drop
    prof = [(-0.13, 0.84), (-0.08, 0.98), (0.08, 0.98), (0.13, 0.84)]
    rings = [Ring(tuple(centre + axis * a), r, r, i / 3, joint) for i, (a, r) in enumerate(prof)]
    mb.tube(rings, 8, axis, rig.up, "metal", smooth_angle=50)


def _bowl(mb, rig) -> None:
    """The brazier bowl on the shaft, its open top capped by a bed of coals."""
    prof = [(BOWL_START, 0.7, 0.0), (7.3, 1.0, 0.25), (7.9, 1.17, 0.5), (8.6, 1.22, 0.75), (9.0, 1.18, 0.9),
            (COAL_BED, 1.0, 1.0)]
    rings = [Ring(tuple(rig.G + rig.d * a), r, r, v, rig.j("staff")) for a, r, v in prof]
    mb.tube(rings, 10, rig.d, rig.up, "metal", cap_end="coal", smooth_angle=55)


def _claws(mb, rig) -> None:
    """Three iron claws from the bowl's rim curving up and in over the orb."""
    path = [(8.9, 1.12, 0.17), (10.2, 1.5, 0.15), (11.4, 1.55, 0.13), (12.5, 1.1, 0.1), (13.0, 0.55, 0.06)]
    for az in CLAW_AZ:
        out = _radial(az)
        pts = [rig.G + rig.d * a + out * r for a, r, _ in path]
        for i in range(len(pts) - 1):
            seg = [Ring(tuple(pts[i]), path[i][2], path[i][2], 0.0, rig.j("staff")),
                   Ring(tuple(pts[i + 1]), path[i + 1][2], path[i + 1][2], 1.0, rig.j("staff"))]
            mb.tube(seg, 5, pts[i + 1] - pts[i], out, "metal", cap_end="cap_metal" if i == len(pts) - 2 else None,
                    smooth_angle=70)


def _orb(mb, rig) -> None:
    """The ember: a glowing ball (yellow on top, deep orange below) on its own joint."""
    centre = _orb_centre()
    prof = [-0.95, -0.7, -0.25, 0.25, 0.7, 0.95]
    rings = []
    for i, a in enumerate(prof):
        r = math.sqrt(max(ORB_R * ORB_R - (a * ORB_R) ** 2, 0.0)) if abs(a) < 0.95 else 0.18
        rings.append(Ring(tuple(centre + rig.d * a * ORB_R), r, r, 1.0 - i / (len(prof) - 1), rig.j("ember")))
    mb.tube(rings, 8, rig.d, rig.up, "crystal", cap_start="crystal", cap_end="crystal", smooth_angle=80)


def _petals(mb, rig) -> None:
    """Three flame tongues hugging the orb: the root rides the orb, the body its own joint."""
    centre = _orb_centre()
    for i, az in enumerate(PETAL_AZ):
        out = _radial(az)
        joint = rig.j(f"petal_{i}")
        spec = [(-0.5, 0.9, 0.42, rig.j("ember"), 0.95), (0.35, 1.0, 0.4, joint, 0.55), (1.1, 0.7, 0.26, joint, 0.25),
                (1.8, 0.15, 0.04, joint, 0.0)]
        rings = [Ring(tuple(centre + rig.d * a + out * r), w, w * 0.4, v, j) for a, r, w, j, v in spec]
        mb.tube(rings, 6, rig.d, out, "crystal", smooth_angle=70)


def build(mb, rig):
    """The object in the hand; returns the focus tip's offset from the grip."""
    irons = rig.j("irons")
    _shaft(mb, rig)
    _iron_band(mb, rig, RING_ALONG[0], irons, tilt=14.0, drop=0.22)
    _iron_band(mb, rig, RING_ALONG[1], irons, tilt=-10.0, drop=0.26)
    _bowl(mb, rig)
    _claws(mb, rig)
    _orb(mb, rig)
    _petals(mb, rig)
    return rig.d * ORB_ALONG


# ===========================================================================
# Texture
# ===========================================================================

def paint(atlas, rng) -> None:
    """Charred, cracked oak with ember glints toward the head; the swirling orb; the coal bed."""
    _paint_wood(atlas, rng)
    _paint_orb(atlas, rng)
    _paint_coal(atlas, rng)


def _paint_wood(atlas, rng) -> None:
    u, v = K.uv(atlas, "wood")
    h, w = u.shape
    base = T._grain(rng, h, w, along_x=False, stretch=16.0, rings=2 * np.pi / (3.0 * T.S))
    wood = C.ramp(np.clip(0.35 + (base - 0.5) * 0.9, 0, 1), PALETTE["wood"])
    f1, f2, _ = N.worley(rng, h, w, 18, 5)
    crack = 1.0 - C.smoothstep(0.0, 2.2 * T.S, f2 - f1)
    scorch = C.smoothstep(0.75, 0.05, v) * (0.6 + 0.4 * N.fbm(rng, h, w, 3, 4))
    wood *= (1.0 - 0.55 * scorch)[..., None]
    wood *= (1.0 - 0.6 * crack * (0.4 + scorch))[..., None]
    glint = crack * C.smoothstep(0.35, 0.0, v) * C.smoothstep(0.62, 0.8, N.fbm(rng, h, w, 6, 3))
    wood = C.lerp(wood, C.rgb((255, 120, 30)), glint[..., None])
    T._paint(atlas.img, atlas.rects["wood"], wood)
    atlas.masks("wood")[..., 1] = glint


def _paint_orb(atlas, rng) -> None:
    u, v = K.uv(atlas, "crystal")
    h, w = u.shape
    swirl = N.fbm(rng, h, w, 3, 4, aspect=2.0)
    bands = 0.5 + 0.5 * np.sin(2 * np.pi * (u * 3.0 + v * 1.5 + swirl * 1.2))
    heat = np.clip(v * 0.85 + 0.25 * (bands - 0.5) + 0.15 * (swirl - 0.5), 0, 1)
    T._paint(atlas.img, atlas.rects["crystal"], C.ramp(heat, PALETTE["crystal"]))


def _paint_coal(atlas, rng) -> None:
    u, v = K.uv(atlas, "coal")
    h, w = u.shape
    f1, f2, _ = N.worley(rng, h, w, 5, 5)
    lump = C.smoothstep(0.0, 3.0 * T.S, f2 - f1)
    coal = C.rgb((22, 16, 14)) * (0.6 + 0.6 * lump[..., None]) * (0.8 + 0.4 * N.fbm(rng, h, w, 4, 3)[..., None])
    glow = (1.0 - lump) * (0.4 + 0.6 * N.fbm(rng, h, w, 2, 3))
    coal = C.lerp(coal, C.rgb((230, 90, 25)), glow[..., None])
    T._paint(atlas.img, atlas.rects["coal"], coal)
    atlas.masks("coal")[..., 1] = 0.8 * glow


# ===========================================================================
# Pose helpers
# ===========================================================================

def _world(rig, p):
    """World (view-space) rotations and positions of every joint in pose p."""
    rot, move = p
    local = rig.sk.local
    trans = {name: local[rig.j(name)] + np.asarray(off, np.float64) for name, off in move.items()}
    return rig.sk.fk(rot, trans)


def _left_frame():
    """The left hand's bind frame: forearm axis, palm normal and thumb side (glove.open_frame)."""
    elbow, wrist = (np.array(j[2], np.float64) for j in K.LEFT_JOINTS)
    af = (wrist - elbow) / np.linalg.norm(wrist - elbow)
    normal, across = M._perp_basis(af, np.array([-1.0, -0.2, 0.0]))
    across = -across if across[1] < 0.0 else across
    return elbow, wrist, af, normal, across


def _left_onto(rig, p, anchor, point, normal, thumb) -> K.Pose:
    """arm_l placed so the bind-pose hand point `anchor` lands on `point`, the palm faces `normal`
    and the thumb points along `thumb` (view space, for the posed rig p)."""
    elbow, _, af, n_b, a_b = _left_frame()
    n_t = normal / np.linalg.norm(normal)
    a_t = thumb - n_t * float(np.dot(thumb, n_t))
    a_t /= np.linalg.norm(a_t)
    hand = float(np.dot(af, np.cross(n_b, a_b)))
    af_t = np.cross(n_t, a_t) * hand
    q1 = Q.between(af, af_t)
    q = Q.mul(Q.between(Q.rotate(q1, n_b), n_t), q1)
    wr, wp = _world(rig, p)
    root_inv = Q.conj(wr[rig.j("root")])
    elbow_w = point - Q.rotate(q, anchor - elbow)
    local = Q.rotate(root_inv, elbow_w - wp[rig.j("root")])
    return K.pose({"arm_l": Q.mul(root_inv, q)}, {"arm_l": local - elbow})


def _shaft_at(rig, p, along: float):
    """A point of the shaft and the shaft's direction in pose p."""
    wr, wp = _world(rig, p)
    staff = rig.j("staff")
    return wp[staff] + Q.rotate(wr[staff], rig.d * along), Q.rotate(wr[staff], rig.d)


def _grip_left(rig, p, along: float, roll: float = 0.0, gap: float = 0.0) -> K.Pose:
    """The left hand closed over the shaft at `along`, the thumb toward the butt; roll turns it
    about the shaft from straight below, gap holds it off the shaft (reaching in, letting go)."""
    point, axis = _shaft_at(rig, p, along)
    down = np.array([0.0, -1.0, 0.0])
    below = down - axis * float(np.dot(down, axis))
    below /= np.linalg.norm(below)
    below = Q.rotate(Q.axis_angle(axis, roll), below)
    _, wrist, af, n_b, _ = _left_frame()
    anchor = wrist + af * 4.7 + n_b * 1.3
    return _left_onto(rig, p, anchor, point + below * gap, -below, -axis)


def _stowed() -> K.Pose:
    return K.pose({"arm_l": Q.IDENTITY}, {"arm_l": K.LEFT_STOWED})


def _with_left(p, left, w: float) -> K.Pose:
    """p with the left arm blended from below the screen (w = 0) to `left` (w = 1)."""
    rot, move = K.blend(_stowed(), left, w)
    return {**p[0], **rot}, {**p[1], **move}


def _merge(*poses) -> K.Pose:
    """Poses of different joints side by side."""
    rot, move = {}, {}
    for r, m in poses:
        rot.update(r)
        move.update(m)
    return rot, move


def _fire(rig, rise=0.0, spread=0.0, lift=0.0, spin=0.0, flick=(0.0, 0.0, 0.0), swing=0.0) -> K.Pose:
    """The ember and its rings: rise moves the orb along the shaft (negative sinks it under the
    coals), spread and lift open the flame tongues, spin turns the orb, flick opens each tongue
    on its own, swing tips the loose rings (degrees)."""
    rot = {"ember": K.spin(rig, spin), "irons": Q.axis_angle(rig.side, swing)}
    move = {"ember": rig.d * rise}
    for i, az in enumerate(PETAL_AZ):
        move[f"petal_{i}"] = _radial(az) * (spread + flick[i]) + rig.d * (lift + 0.5 * flick[i])
    return rot, move


# ===========================================================================
# Clips
# ===========================================================================

HOLD = K.pose({"root": Q.chain(Q.rx(1.0), Q.ry(-1.0)), "hand_r": Q.chain(Q.rx(-6.0), Q.ry(-6.0))},
              {"root": (-0.3, -0.8, -0.3)})


def _idle_fire(rig, t, dur) -> K.Pose:
    """The orb bobbing and turning once per loop, its tongues flickering, the rings swaying."""
    flick = tuple(0.05 * K.wave(t, p, ph) for p, ph in ((0.5, 0.0), (0.8, 0.3), (1.0, 0.6)))
    return _fire(rig, rise=0.07 * K.wave(t, 2.0) + 0.02 * K.wave(t, 0.5, 0.2), spin=360.0 * t / dur,
                 flick=flick, swing=2.5 * K.wave(t, dur, 0.85))


def _breathe(t: float, dur: float) -> K.Pose:
    return K.breathe(t, dur, lift=0.1, pitch=0.5, yaw=0.3)


def idle(rig, t, dur):
    """Low and heavy: a slow breath under the weight while the orb lives in its cage."""
    return _merge(K.add(HOLD, _breathe(t, dur)), _idle_fire(rig, t, dur))


def _curve(keys, t: float, ease=K.smooth) -> float:
    """A number keyed like K.keyframed: [(time, value), ...] or [(time, value, ease), ...]."""
    if t <= keys[0][0]:
        return keys[0][1]
    for k0, k1 in zip(keys, keys[1:]):
        if t <= k1[0]:
            fn = k1[2] if len(k1) > 2 else ease
            return k0[1] + (k1[1] - k0[1]) * fn((t - k0[0]) / (k1[0] - k0[0]))
    return keys[-1][1]


def _body(keys, t) -> K.Pose:
    """Arm and staff from keys of offsets layered on the hold; None keys stand for idle's first
    frame (breathing included), so a clip that ends on one hands over to idle without a pop."""
    rest = _breathe(0.0, IDLE_SECONDS)
    resolved = [(k[0], rest if k[1] is None else k[1], *k[2:]) for k in keys]
    return K.add(HOLD, K.keyframed(resolved, t))


def _fire_keys(rig, keys, t) -> K.Pose:
    """The ember keyed as _fire arguments [(time, dict), ...]; None stands for idle's first frame."""
    rest = _idle_fire(rig, 0.0, IDLE_SECONDS)
    resolved = [(k[0], rest if k[1] is None else _fire(rig, **k[1]), *k[2:]) for k in keys]
    return K.keyframed(resolved, t)


def _aimed(rig, delta, target) -> K.Pose:
    """delta with the wrist turned so that, layered on the hold, the staff points along target."""
    p = K.add(HOLD, delta)
    wr, _ = _world(rig, p)
    now = Q.rotate(wr[rig.j("staff")], rig.d)
    turn = Q.between(now, np.asarray(target, np.float64))
    arm = wr[rig.j("arm_r")]
    rot = dict(delta[0])
    rot["hand_r"] = Q.mul(Q.mul(Q.conj(arm), Q.mul(turn, arm)), rot.get("hand_r", Q.IDENTITY))
    return rot, delta[1]


def _cast_body(rig):
    """Keys of the heave: wind-back, the shove down-range (the release), the kick, the slow return."""
    heave = _aimed(rig, K.pose({"arm_r": Q.chain(Q.rx(-6.0), Q.ry(4.0))}, {"root": (0.8, 0.9, 3.4)}),
                   (0.12, 0.28, 1.0))
    return [
        (0.0, None),
        (0.05, K.pose({"root": Q.rx(-1.0), "arm_r": Q.rx(4.0), "hand_r": Q.chain(Q.rx(-8.0), Q.ry(-4.0))},
                      {"root": (0.0, 0.3, -0.8)}), K.ease_out),
        (0.1, heave, K.ease_in),
        (0.167, K.pose({"root": Q.rx(-1.5), "arm_r": Q.rx(-2.0), "hand_r": Q.chain(Q.rx(-14.0), Q.ry(-5.0))},
                       {"root": (-0.2, 0.3, -1.9)}), K.back_out),
        (0.32, K.pose({"root": Q.rx(-1.0), "hand_r": Q.rx(-6.0)}, {"root": (0.0, 0.15, -0.7)})),
        (0.5, K.pose({"root": Q.rx(1.0), "arm_r": Q.rx(1.5), "hand_r": Q.rx(2.0)}, {"root": (0.0, -0.4, 0.1)})),
        (CAST_SECONDS, None),
    ]


CAST_FIRE = [
    (0.0, None),
    (0.05, dict(rise=-0.25, spread=-0.1, swing=12.0), K.ease_out),
    (0.1, dict(rise=0.5, spread=0.3, lift=0.5, swing=-25.0), K.ease_in),
    (0.167, dict(rise=-0.5, spread=0.25, lift=0.2, swing=30.0), K.ease_out),
    (0.3, dict(rise=0.15, spread=0.05, swing=-15.0)),
    (0.48, dict(rise=-0.05, swing=6.0)),
    (CAST_SECONDS, None),
]
CAST_LEFT = [(0.0, 0.0), (0.1, 1.0, K.ease_out), (0.22, 1.0), (0.33, 0.0, K.ease_in)]   # in view
CAST_GAP = [(0.0, 2.0), (0.1, 0.0, K.ease_in), (0.2, 0.0), (0.28, 2.0, K.ease_out)]         # off the shaft


def cast(rig, t, dur):
    body = _body(_cast_body(rig), t)
    w = _curve(CAST_LEFT, t)
    if w > 0.0:
        body = _with_left(body, _grip_left(rig, body, GRIP_L, roll=GRIP_ROLL, gap=_curve(CAST_GAP, t)), w)
    return _merge(body, _fire_keys(rig, CAST_FIRE, t))


def _left_cup(rig, p, gap: float = 0.0) -> K.Pose:
    """The left hand cupped round the far side of the brazier from the screen left, `gap` further out."""
    wr, wp = _world(rig, p)
    staff = rig.j("staff")
    centre = wp[staff] + Q.rotate(wr[staff], rig.d * (COAL_BED + 0.6))
    axis = Q.rotate(wr[staff], rig.d)
    side = np.array([0.45, -0.1, 0.9])
    out = side - axis * float(np.dot(side, axis))
    out /= np.linalg.norm(out)
    _, wrist, af, n_b, a_b = _left_frame()
    anchor = wrist + af * 4.0 + n_b * 1.5
    thumb = np.cross(axis, -out) * float(np.dot(af, np.cross(n_b, a_b)))     # so the fingers point up the staff
    return _left_onto(rig, p, anchor, centre + out * (1.7 + gap), -out, thumb)


# ---------------------------------------------------------------- draw

DRAW_BODY = [
    (0.0, K.pose({"root": Q.chain(Q.rx(11.0), Q.rz(-10.0)), "hand_r": Q.rx(16.0)}, {"root": (-1.5, -3.0, -2.0)})),
    (0.18, K.pose({"root": Q.chain(Q.rx(3.0), Q.rz(-3.0)), "hand_r": Q.rx(9.0)}, {"root": (-0.3, -1.2, -0.6)}),
     K.ease_in),
    (0.33, K.pose({"root": Q.rx(-1.5), "hand_r": Q.rx(-5.0)}, {"root": (0.0, 0.5, 0.2)})),
    (0.43, K.pose({"root": Q.rx(0.8), "hand_r": Q.rx(2.5)}, {"root": (0.0, -0.3, 0.0)})),
    (K.DEPLOY_SECONDS, None),
]
DRAW_FIRE = [
    (0.0, dict(rise=-1.6, spread=-0.15, lift=-0.4, swing=25.0)),
    (0.2, dict(rise=-1.2, spread=-0.1, lift=-0.3, swing=28.0)),
    (0.34, dict(rise=0.35, spread=0.2, lift=0.3, swing=-20.0), K.back_out),
    (0.43, dict(rise=-0.12, spread=0.0, swing=9.0)),
    (K.DEPLOY_SECONDS, None),
]


def draw(rig, t, dur):
    """Hauled up from below: slow to start, a heave over the top, a sag, home; the orb lags and drops in."""
    return _merge(_body(DRAW_BODY, t), _fire_keys(rig, DRAW_FIRE, t))


# ---------------------------------------------------------------- recharge

def _recharge_body(rig):
    """Planted upright with the dark brazier up by the face, a kick from the flare, shouldered again."""
    plant = _aimed(rig, K.pose({"arm_r": Q.chain(Q.rx(-35.0), Q.rz(8.0))}, {"root": (2.0, -8.0, 6.0)}),
                   (-0.05, 0.85, 0.52))
    lean = K.add(plant, K.pose({"root": Q.ry(1.5), "hand_r": Q.rz(-4.0)}, {"root": (0.2, 0.1, 0.0)}))
    kick = K.add(plant, K.pose({"hand_r": Q.rx(-5.0)}, {"root": (-0.2, 0.4, -0.8)}))
    return [
        (0.0, None),
        (0.4, plant, K.ease_in),
        (0.52, K.add(plant, K.pose(move={"root": (0.0, -0.25, 0.0)})), K.ease_out),
        (0.62, plant),
        (1.55, lean),
        (1.8, kick, K.ease_out),
        (2.05, plant),
        (2.45, K.pose({"root": Q.rx(-1.5), "hand_r": Q.rx(-3.0)}, {"root": (0.0, 0.45, 0.0)}), K.ease_out),
        (2.62, K.pose({"root": Q.rx(0.6), "hand_r": Q.rx(1.0)}, {"root": (0.0, -0.22, 0.0)})),
        (RECHARGE_SECONDS, None),
    ]


DARK = dict(rise=-SINK, spread=-0.35, lift=-0.8)
RECHARGE_FIRE = [
    (0.0, None),
    (0.15, dict(rise=-0.3, spread=-0.1, swing=-8.0)),
    (0.45, dict(DARK, swing=26.0), K.ease_in),
    (0.62, dict(DARK, swing=-12.0)),
    (0.8, dict(DARK, swing=5.0)),
    (1.05, dict(DARK)),
    (1.25, dict(rise=-SINK + 0.9, spread=-0.15, lift=-0.5), K.ease_out),        # the ember catches
    (1.45, dict(rise=-SINK + 1.3, spread=-0.1, lift=-0.3)),
    (1.62, dict(rise=-1.0, spread=0.0, lift=0.0)),
    (1.8, dict(rise=0.3, spread=0.45, lift=0.75, swing=-14.0), K.back_out),      # swells and flares
    (2.05, dict(rise=0.1, spread=0.12, lift=0.2, swing=10.0)),
    (2.45, dict(rise=-0.15, spread=0.0, swing=-12.0)),
    (2.62, dict(rise=0.06, swing=5.0)),
    (RECHARGE_SECONDS, None),
]
RECHARGE_LEFT = [(0.0, 0.0), (0.45, 0.0), (0.75, 1.0, K.ease_out), (1.78, 1.0), (2.05, 0.0, K.ease_in)]
RECHARGE_GAP = [(0.45, 3.0), (0.75, 0.0, K.ease_out), (1.62, 0.0), (1.8, 2.2, K.ease_out)]


def recharge(rig, t, dur):
    body = _body(_recharge_body(rig), t)
    w = _curve(RECHARGE_LEFT, t)
    if w > 0.0:
        fan = 0.45 * max(0.0, math.sin(2.0 * math.pi * (t - 0.8) / 0.27)) if 0.8 < t < 1.61 else 0.0
        body = _with_left(body, _left_cup(rig, body, _curve(RECHARGE_GAP, t) + fan), w)
    return _merge(body, _fire_keys(rig, RECHARGE_FIRE, t))


# ---------------------------------------------------------------- inspect

def _inspect_body(rig):
    """The brazier turned up to the face and rolled in the hand, then the shaft across the view for
    two knocks of the left hand, then home."""
    show = _aimed(rig, K.pose({"arm_r": Q.chain(Q.rx(-30.0), Q.rz(10.0))}, {"root": (2.0, -9.0, 1.0)}),
                  (0.26, 0.87, 0.41))
    knock = _aimed(rig, K.pose({"arm_r": Q.chain(Q.rx(-10.0), Q.ry(15.0))}, {"root": (0.5, 2.0, 1.0)}),
                   (0.5, 0.25, 0.8))
    turned = K.add(show, K.pose({"staff": K.spin(rig, 50.0), "root": Q.ry(1.5)}))
    back = K.add(show, K.pose({"staff": K.spin(rig, -35.0), "root": Q.ry(-1.0)}, {"root": (0.0, 0.2, -0.3)}))
    jolt = K.add(knock, K.pose({"hand_r": Q.rx(4.0)}, {"root": (0.0, -0.25, 0.1)}))
    return [
        (0.0, None),
        (0.6, show),
        (1.3, turned),
        (2.0, back),
        (2.45, knock),
        (2.7, knock),
        (2.76, jolt, K.ease_out),
        (2.98, knock),
        (3.12, knock),
        (3.18, jolt, K.ease_out),
        (3.45, knock),
        (3.85, K.pose({"root": Q.rx(0.8), "hand_r": Q.rx(1.5)}, {"root": (0.0, -0.25, 0.0)})),
        (INSPECT_SECONDS, None),
    ]


INSPECT_FIRE = [
    (0.0, None),
    (0.6, dict(rise=0.15, spread=0.1, lift=0.15, spin=60.0)),
    (2.0, dict(rise=-0.1, spread=0.05, spin=200.0)),
    (2.7, dict(spin=230.0, swing=-10.0)),
    (2.8, dict(rise=-0.3, spin=232.0, swing=22.0), K.ease_out),
    (3.12, dict(rise=0.05, spin=250.0, swing=-12.0)),
    (3.22, dict(rise=-0.3, spin=252.0, swing=24.0), K.ease_out),
    (3.6, dict(rise=0.1, spin=300.0, swing=-9.0)),
    (3.9, dict(spin=340.0, swing=4.0)),
    (INSPECT_SECONDS, None),
]
INSPECT_LEFT = [(0.0, 0.0), (2.1, 0.0), (2.5, 1.0, K.ease_out), (3.3, 1.0), (3.6, 0.0, K.ease_in)]
INSPECT_GAP = [(2.1, 3.0), (2.5, 1.6), (2.62, 1.8), (2.74, 0.0, K.ease_in), (2.92, 1.6, K.ease_out),
               (3.04, 1.8), (3.16, 0.0, K.ease_in), (3.4, 2.5, K.ease_out)]


def inspect(rig, t, dur):
    body = _body(_inspect_body(rig), t)
    w = _curve(INSPECT_LEFT, t)
    if w > 0.0:
        body = _with_left(body, _grip_left(rig, body, 4.6, roll=GRIP_ROLL, gap=_curve(INSPECT_GAP, t)), w)
    return _merge(body, _fire_keys(rig, INSPECT_FIRE, t))


ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", CAST_SECONDS, False, cast),
    ("recharge", RECHARGE_SECONDS, False, recharge),
    ("inspect", INSPECT_SECONDS, False, inspect),
]
EVENTS = [("cast", 3, "cast_release")]
