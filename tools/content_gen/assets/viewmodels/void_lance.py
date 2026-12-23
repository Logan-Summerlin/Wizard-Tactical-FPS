"""Void Lance viewmodel: the big Arcane sniper, a one-hit hitscan bolt with a lingering violet trail.

The object is a long, heavy lance carried along the sight line: a near-black steel haft thicker than
any staff with a counterweight at the butt far below the hand, a ribbed cocking collar that slides on
the haft (joint `collar`), a socket carrying three lens-like stabilisers, and a long spearhead split
down the middle like a tuning fork. A small core of void floats in the slot on a joint of its own
(`core`); it is what fires.

How it moves: everything is slow and heavy except the shot. The cast is a bolt-action cycle: a huge
recoil (driven straight back, head thrown up, the core slammed to the back of the slot), a long sag,
then the left hand comes over the top and pumps the collar back and forward with a clack, the core
slides forward and seats, and the lance comes back on line. The recharge cants the lance across the
body; the left hand pulls the spent core out of the slot, brings a fresh one, seats it with a shudder
and runs the collar.
The left hand is placed by solving the forearm's offset each frame (`_with_left`), so it stays on the
collar or the core however the lance moves; the core rides in the hand the same way.
"""

from __future__ import annotations

import numpy as np

from .. import common as C
from .. import models as M
from .. import modeltex as T
from .. import noise as N
from .. import quat as Q
from ..mesh import Ring
from . import kit as K

NAME = "v_void_lance"
SHOWS = "the Void Lance: a long dark lance with a split head and a void core floating in the slot"
CAST_INTERVAL = 1.5        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 3.6     # length the recharge clip is authored at
IDLE_SECONDS = 4.0
INSPECT_SECONDS = 4.2
LEFT_HAND = True

# Stations along the grip axis, inches from the grip point G (the butt is negative).
BUTT_AT = -17.0
COLLAR_AT = 7.0
SOCKET_AT = 9.2
LENS_AT = 12.0
CORE_AT = 17.2
TIP_AT = 25.5
CORE_SLAM = -3.4           # the core's recoil travel: to the back of the slot
COLLAR_STROKE = -2.2       # the collar's travel when it is worked

_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)
_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))    # _SIDE points to the screen's right
JOINTS = [
    ("collar", "staff", tuple(_G + _D * COLLAR_AT)),
    ("core", "staff", tuple(_G + _D * CORE_AT)),
]
COLLAR_POINT = _G + _D * COLLAR_AT       # where the left hand pumps the collar (bind space)

RECTS = {
    "haft": (0, 144, 32, 112),     # brushed dark steel with glowing inlay, butt at the bottom
    "blade": (32, 144, 32, 112),   # the tines: violet steel, glowing inner edge at u = 0.25
    "lens": (64, 144, 32, 32),     # the stabilisers' faces
}
PALETTE = {
    "wrap": (44, 36, 52),
    "wood_cap": (34, 30, 42),
    "metal": (70, 62, 88),
    "crystal": [(0.0, (34, 6, 80)), (0.45, (110, 40, 220)), (0.75, (190, 140, 255)), (1.0, (250, 244, 255))],
    "crystal_edge": (236, 220, 255),
    # The gloves (glove.py). Black-violet leather, void purple.
    "sleeve": (42, 36, 54), "glove": (74, 62, 92), "glove_dark": (42, 34, 54), "glove_trim": (116, 50, 196),
    "glove_metal": (136, 120, 168), "glove_gem": (188, 104, 255), "stitch": (168, 138, 214),
}


# ===========================================================================
# Object
# ===========================================================================

def _rings(rig, prof, joint):
    """Rings along the grip axis: prof = [(along, side radius, up radius), ...]."""
    a0, a1 = prof[0][0], prof[-1][0]
    return [Ring(tuple(rig.G + rig.d * a), rs, rf, (a - a0) / (a1 - a0), joint) for a, rs, rf in prof]


def _haft(mb, rig, s):
    """Counterweight, haft with the grip recessed in it, and the ferrules either side of the hand."""
    M._grip(mb, rig.G, rig.d, s)
    weight = [(BUTT_AT, 0.3, 0.3), (BUTT_AT + 0.3, 1.05, 1.05), (BUTT_AT + 1.2, 1.3, 1.3),
              (BUTT_AT + 3.0, 1.25, 1.25), (BUTT_AT + 3.8, 0.95, 0.95), (BUTT_AT + 4.2, 0.82, 0.82)]
    mb.tube(_rings(rig, weight, s), 8, rig.d, rig.up, "metal", cap_start="cap_metal", smooth_angle=50)
    for prof in (((BUTT_AT + 4.0, 0.82, 0.82), (-3.4, 0.8, 0.8)), ((2.9, 0.8, 0.8), (SOCKET_AT + 0.2, 0.86, 0.86))):
        mb.tube(_rings(rig, prof, s), 12, rig.d, rig.up, "haft", smooth_angle=50)
    for a in (-3.0, 2.6):
        band = ((a - 0.4, 0.84, 0.84), (a - 0.3, 0.96, 0.96), (a + 0.3, 0.96, 0.96), (a + 0.4, 0.7, 0.7))
        mb.tube(_rings(rig, band, s), 10, rig.d, rig.up, "metal", smooth_angle=40)


def _collar(mb, rig):
    """The cocking collar on its own joint: a ribbed sleeve round the haft that the left hand pumps."""
    ribs = [(-1.3, 0.84), (-1.15, 1.08), (-0.55, 1.08), (-0.45, 0.96), (0.45, 0.96), (0.55, 1.08), (1.15, 1.08),
            (1.3, 0.84)]
    prof = [(COLLAR_AT + a, r, r) for a, r in ribs]
    mb.tube(_rings(rig, prof, rig.j("collar")), 10, rig.d, rig.up, "metal", smooth_angle=35)


def _tine(mb, rig, s, sign):
    """One prong of the split head: a tall blade beside the slot; its inner face carries the glow."""
    a0 = SOCKET_AT + 1.0
    prof = [(a0, 0.36, 0.74, 1.0), (a0 + 3.0, 0.34, 0.7, 1.08), (a0 + 9.0, 0.28, 0.54, 1.0),
            (TIP_AT - 2.6, 0.2, 0.36, 0.84), (TIP_AT, 0.03, 0.05, 0.6)]
    rings = [Ring(tuple(rig.G + rig.d * a + rig.side * sign * off), rs, rf, (a - a0) / (TIP_AT - a0), s)
             for a, rs, rf, off in prof]
    mb.tube(rings, 6, rig.d, rig.up, "blade", cap_start="cap_metal", smooth_angle=35,
            u_range=(0.0, 1.0) if sign > 0 else (1.0, 0.0))


def _stabilisers(mb, rig, s):
    """Three lenses on struts round the socket (right, below, left: the slot stays open), facing down-range."""
    for ang in (0.5 * np.pi, np.pi, 1.5 * np.pi):
        radial = rig.up * np.cos(ang) + rig.side * np.sin(ang)
        centre = rig.G + rig.d * LENS_AT + radial * 1.75
        M._through(mb, [rig.G + rig.d * (LENS_AT - 1.6) + radial * 0.95, centre - radial * 0.45], 0.1, rig.d,
                   "metal", s, sides=4, caps=False)
        disc = [Ring(tuple(centre + rig.d * a), 0.58, 0.58, v, s) for a, v in ((-0.1, 0.0), (0.1, 1.0))]
        mb.tube(disc, 8, rig.d, radial, "metal", cap_start="lens", cap_end="lens", smooth_angle=40)


def _head(mb, rig, s):
    """Socket, stabilisers and the split spearhead."""
    socket = ((SOCKET_AT, 0.86, 0.86), (SOCKET_AT + 0.3, 1.25, 1.2), (SOCKET_AT + 1.4, 1.3, 1.1),
              (SOCKET_AT + 1.9, 1.15, 0.85))
    mb.tube(_rings(rig, socket, s), 12, rig.d, rig.up, "metal", cap_end="cap_metal", smooth_angle=40)
    _stabilisers(mb, rig, s)
    for sign in (1.0, -1.0):
        _tine(mb, rig, s, sign)


def _core(mb, rig):
    """The void core: a small bright bipyramid floating in the slot."""
    M._crystal(mb, rig.G + rig.d * CORE_AT, rig.d, 0.68, rig.j("core"))


def build(mb, rig):
    """The lance in the hand; returns the focus tip's offset from the grip (the end of the slot)."""
    s = rig.j("staff")
    _haft(mb, rig, s)
    _collar(mb, rig)
    _head(mb, rig, s)
    _core(mb, rig)
    return rig.d * (TIP_AT - 1.0)


# ===========================================================================
# Atlas
# ===========================================================================

def _brushed(rng, h, w, colour):
    """Dark steel brushed along v (the length of a part)."""
    streak = C.normalize01(N.spectral(rng, h, w, beta=1.6, aniso=(1.0, 8.0)))
    return T._metal(rng, h, w, colour) * (0.8 + 0.4 * streak)[..., None]


def paint(atlas, rng):
    """The haft, the tines and the lens faces; the inlay, the tines' inner edges and the lenses glow."""
    u, v = K.uv(atlas, "haft")
    haft = _brushed(rng, *u.shape, (34, 30, 44))
    grooves = (np.abs(((v * 7.0) % 1.0) - 0.5) < 0.015).astype(np.float32)
    inlay = (np.abs(u - 0.5) < 0.02).astype(np.float32) * (1.0 - grooves)
    haft *= (1.0 - 0.5 * grooves)[..., None]
    haft = C.lerp(haft, C.rgb((140, 70, 240)), (0.8 * inlay)[..., None])
    T._paint(atlas.img, atlas.rects["haft"], haft)
    atlas.masks("haft")[..., 0] = 0.55
    atlas.masks("haft")[..., 1] = 0.7 * inlay

    u, v = K.uv(atlas, "blade")
    blade = _brushed(rng, *u.shape, (70, 60, 96)) * (0.8 + 0.35 * v)[..., None]
    edge = np.exp(-((u - 0.25) / 0.05) ** 2) * C.smoothstep(0.0, 0.15, v)
    blade = C.lerp(blade, C.rgb((170, 110, 255)), (0.9 * edge)[..., None])
    T._paint(atlas.img, atlas.rects["blade"], blade)
    atlas.masks("blade")[..., 0] = 0.7
    atlas.masks("blade")[..., 1] = 0.8 * edge

    u, v = K.uv(atlas, "lens")
    r = np.sqrt((u - 0.5) ** 2 + (v - 0.5) ** 2) * 2.0
    lens = C.ramp(np.clip(1.0 - r, 0.0, 1.0), [(0.0, (30, 24, 40)), (0.12, (60, 30, 110)), (0.6, (130, 70, 230)),
                                                 (1.0, (225, 200, 255))])
    T._paint(atlas.img, atlas.rects["lens"], lens)
    atlas.masks("lens")[..., 0] = 0.9
    atlas.masks("lens")[..., 1] = 0.55 * np.clip(1.0 - r, 0.0, 1.0)


# ===========================================================================
# Poses
# ===========================================================================

CARRY = (3.0, 11.0, -2.0)                # elbow pitch, wrist pitch and yaw: the lance along the sight line
LIFT = 1.2                               # and the whole view raised so the hand shows
CORE_POINT = _G + _D * CORE_AT           # the core's seat in the slot (bind space)


def _lance(pitch=0.0, yaw=0.0, roll=0.0, at=(0.0, 0.0, 0.0), arm=(0.0, 0.0, 0.0), wrist=(0.0, 0.0, 0.0),
           spin=0.0, core=0.0, collar=0.0):
    """The lance held. pitch / yaw / roll (degrees) and `at` (inches) swing the whole view about the eye;
    arm and wrist (rx, ry, rz) bend the elbow and the wrist on top of the carry; spin turns the lance
    in the closed hand (+ lifts its left side); core and collar slide along the haft (inches, + toward
    the tip)."""
    return K.pose({"root": Q.chain(Q.ry(yaw), Q.rx(pitch), Q.rz(roll)),
                   "arm_r": Q.chain(Q.rx(CARRY[0] + arm[0]), Q.ry(arm[1]), Q.rz(arm[2])),
                   "hand_r": Q.chain(Q.ry(CARRY[2] + wrist[1]), Q.rx(CARRY[1] + wrist[0]), Q.rz(wrist[2])),
                   "staff": Q.axis_angle(_D, spin)},
                  {"root": np.asarray(at, np.float64) + (0.0, LIFT, 0.0), "core": _D * core, "collar": _D * collar})


def _fk(rig, p):
    rot, move = p
    local = rig.sk.local
    return rig.sk.fk(rot, {n: local[rig.j(n)] + np.asarray(o, np.float64) for n, o in move.items()})


def _world(rig, frame, joint, point):
    """A bind-space point carried by `joint`, in view space for the posed frame (world rotations, positions)."""
    wr, wp = frame
    j = rig.j(joint)
    return wp[j] + Q.rotate(wr[j], point - rig.pos(joint))


def _grab_point(rig):
    """Where the open left hand holds something: in front of the palm, inside the curled fingers (bind)."""
    elbow, wrist = rig.pos("arm_l"), rig.pos("hand_l")
    along = (wrist - elbow) / np.linalg.norm(wrist - elbow)
    palm_normal, _ = M._perp_basis(along, np.array([-1.0, -0.2, 0.0]))
    return wrist + along * 2.6 + palm_normal * 1.9


def _place_left(rig, p, target, arm_q, hand_q):
    """Adds the left arm to pose p, its forearm turned by arm_q and the hand by hand_q, offset so the
    hand's grab point lands on `target` (view space)."""
    rot, move = dict(p[0]), dict(p[1])
    wr, wp = _fk(rig, p)
    root_q, root_p = wr[rig.j("root")], wp[rig.j("root")]
    elbow, wrist = rig.pos("arm_l"), rig.pos("hand_l")
    reach = Q.rotate(arm_q, (wrist - elbow) + Q.rotate(hand_q, _grab_point(rig) - wrist))
    rot["arm_l"], rot["hand_l"] = arm_q, hand_q
    move["arm_l"] = Q.rotate(Q.conj(root_q), target - root_p) - reach - rig.sk.local[rig.j("arm_l")]
    return rot, move


def _hand(t, near=(0.0, 0.0, 0.0), far=(0.0, 0.0, 0.0), on=0.0, hold=0.0, arm=(0.0, 0.0, 0.0),
          wrist=(0.0, 0.0, 0.0), ease=K.smooth):
    """A key of the left hand's plan. The hand goes to an anchor: the core's seat (on = 0) or the
    collar (on = 1), plus `near` (side, up, along the lance: inches in the lance's frame) and `far` (inches
    in view space). hold = 1 carries the core in the hand. arm and wrist (rx, ry, rz) turn the forearm
    and the hand."""
    near_v = _SIDE * near[0] + _UP * near[1] + _D * near[2]
    return (t, K.pose({"arm_l": Q.chain(Q.ry(arm[1]), Q.rx(arm[0]), Q.rz(arm[2])),
                       "hand_l": Q.chain(Q.ry(wrist[1]), Q.rx(wrist[0]), Q.rz(wrist[2]))},
                      {"near": near_v, "far": far, "on": (on, 0.0, 0.0), "hold": (hold, 0.0, 0.0)}), ease)


def _with_left(rig, p, plan, t):
    """Pose p with the left hand placed by `plan` (keys from _hand) at time t; the hand carries the core
    while `hold` is up. Outside the plan the left arm stays stowed below the screen."""
    if not plan[0][0] < t < plan[-1][0]:
        return p
    h_rot, h_move = K.keyframed(plan, t)
    frame = _fk(rig, p)
    on, hold = float(h_move["on"][0]), float(h_move["hold"][0])
    seat, collar = _world(rig, frame, "staff", CORE_POINT), _world(rig, frame, "collar", COLLAR_POINT)
    anchor = (1.0 - on) * seat + on * collar
    staff_q = frame[0][rig.j("staff")]
    target = anchor + Q.rotate(staff_q, h_move["near"]) + h_move["far"]
    rot, move = _place_left(rig, p, target, h_rot["arm_l"], h_rot["hand_l"])
    if hold > 0.0:
        core = (1.0 - hold) * _world(rig, frame, "core", CORE_POINT) + hold * target
        staff_p = frame[1][rig.j("staff")]
        move["core"] = Q.rotate(Q.conj(staff_q), core - staff_p) - rig.sk.local[rig.j("core")]
    return rot, move


# ===========================================================================
# Clips
# ===========================================================================

def idle(rig, t, dur):
    """Long, slow breathing; the core drifts and turns in its slot."""
    rot, move = K.add(_lance(), K.breathe(t, dur, lift=0.07, pitch=0.45, yaw=0.3))
    rot["core"] = Q.axis_angle(_D, 360.0 * t / dur)
    move["core"] = _D * (0.2 * K.wave(t, dur) + 0.05 * K.wave(t, dur / 4.0, 0.3)) + _UP * 0.05 * K.wave(t, dur / 2.0)
    return rot, move


def _home(rig):
    return idle(rig, 0.0, IDLE_SECONDS)


def draw(rig, t, dur):
    """Heaved up from below the screen, slow to start, overshooting and sagging under its own weight."""
    keys = [
        (0.0, _lance(pitch=12.0, roll=-14.0, at=(-1.0, -4.2, -1.6), wrist=(12.0, 0.0, 0.0), core=CORE_SLAM)),
        (0.2, _lance(pitch=5.0, roll=-6.0, at=(-0.4, -1.6, -0.6), wrist=(5.0, 0.0, 0.0), core=CORE_SLAM),
         K.ease_in),
        (0.31, _lance(pitch=-2.5, at=(0.0, 0.7, 0.3), wrist=(-2.0, 0.0, 0.0), core=CORE_SLAM * 0.6), K.ease_out),
        (0.42, _lance(pitch=1.0, at=(0.0, -0.35, 0.0), wrist=(1.0, 0.0, 0.0), core=0.3), K.back_out),
        (dur, _home(rig)),
    ]
    return K.keyframed(keys, t)


PUMP = dict(on=1.0, arm=(-35.0, -35.0, 0.0), wrist=(0.0, 0.0, 80.0))   # over the collar, palm down
DROPPED = dict(far=(6.0, -15.0, -5.0), arm=(10.0, -10.0, 0.0))     # the left hand below the screen
CAST_PLAN = [
    _hand(0.3, on=1.0, **DROPPED),
    _hand(0.47, **{**PUMP, "near": (-1.4, 1.6, -1.0)}, ease=K.ease_out),
    _hand(0.53, **PUMP),
    _hand(0.92, **PUMP),
    _hand(1.02, **{**PUMP, "near": (-1.4, 1.8, -0.3)}),
    _hand(1.25, on=1.0, **DROPPED, ease=K.ease_in),
]


def cast(rig, t, dur):
    """The shot (driven back, head thrown up, core slammed back), a long heavy settle, then the action
    worked by the left hand: collar back, collar forward with a clack, the core re-seats; back on line."""
    work = dict(pitch=1.5, roll=-3.0, at=(0.3, -0.4, -0.4), wrist=(2.0, 0.0, 0.0))
    keys = [
        (0.0, _home(rig)),
        (0.033, _lance(pitch=-1.0, at=(0.1, 0.2, -2.2), arm=(-2.0, 0.0, 0.0), wrist=(-3.0, 0.0, 0.0),
                       core=CORE_SLAM * 0.7), K.linear),
        (0.066, _lance(pitch=-3.5, roll=3.0, at=(0.3, 0.5, -3.2), arm=(-6.0, 0.0, 0.0), wrist=(-12.0, 0.0, 0.0),
                       core=CORE_SLAM), K.ease_out),
        (0.16, _lance(pitch=-2.0, roll=2.0, at=(0.2, 0.2, -2.4), arm=(-4.0, 0.0, 0.0), wrist=(-7.0, 0.0, 0.0),
                      core=CORE_SLAM)),
        (0.32, _lance(pitch=1.8, roll=-2.0, at=(0.2, -0.7, -0.9), wrist=(3.0, 0.0, 0.0), core=CORE_SLAM)),
        (0.48, _lance(**work, core=CORE_SLAM)),
        (0.56, _lance(**work, core=CORE_SLAM)),
        (0.66, _lance(**{**work, "at": (0.3, -0.4, -0.6)}, core=CORE_SLAM, collar=COLLAR_STROKE), K.ease_out),
        (0.69, _lance(**{**work, "at": (0.3, -0.5, -0.75)}, core=CORE_SLAM, collar=COLLAR_STROKE)),
        (0.78, _lance(**{**work, "at": (0.3, -0.4, -0.6)}, core=CORE_SLAM, collar=COLLAR_STROKE)),
        (0.84, _lance(**{**work, "at": (0.3, -0.3, -0.15)}, core=CORE_SLAM * 0.5), K.ease_in),
        (0.87, _lance(**{**work, "at": (0.3, -0.45, -0.4)}, core=0.25)),
        (0.96, _lance(**work), K.back_out),
        (1.15, _lance(pitch=0.6, roll=-2.0, at=(0.2, -0.4, -0.3), wrist=(1.5, 0.0, 0.0))),
        (dur, _home(rig)),
    ]
    return _with_left(rig, K.keyframed(keys, t), CAST_PLAN, t)


PLUCK = (-30.0, -10.0, -20.0)             # the left hand over the slot, taking or seating the core
RECHARGE_PLAN = [
    _hand(0.4, **DROPPED),
    _hand(0.75, near=(0.0, 2.5, 0.0), arm=PLUCK, ease=K.ease_out),
    _hand(0.9, arm=PLUCK),
    _hand(0.98, arm=PLUCK, hold=1.0),
    _hand(1.25, near=(0.0, 3.5, -0.5), arm=PLUCK, hold=1.0, ease=K.ease_out),
    _hand(1.6, **DROPPED, hold=1.0, ease=K.ease_in),
    _hand(1.75, **DROPPED, hold=1.0),
    _hand(2.05, near=(0.0, 3.0, -0.5), arm=PLUCK, hold=1.0, ease=K.ease_out),
    _hand(2.2, near=(0.0, 0.8, 0.0), arm=PLUCK, hold=1.0),
    _hand(2.28, arm=PLUCK, hold=1.0, ease=K.ease_in),
    _hand(2.36, near=(0.0, 0.8, 0.0), arm=PLUCK),
    _hand(2.52, **{**PUMP, "near": (-1.4, 1.6, -1.0)}),
    _hand(2.58, **PUMP),
    _hand(2.86, **PUMP),
    _hand(2.96, **{**PUMP, "near": (-1.4, 1.8, -0.3)}),
    _hand(3.15, on=1.0, **DROPPED, ease=K.ease_in),
]


def _canted(roll=8.0, at=(-1.0, -0.6, 0.0), **more):
    """The lance swung across the body, head up and to the left, the slot turned toward the eye."""
    return _lance(roll=roll, at=at, arm=(-4.0, 4.0, 0.0), wrist=(-10.0, 12.0, 0.0), spin=-20.0, **more)


def recharge(rig, t, dur):
    """Canted across the body: the spent core is drawn out and dropped, a fresh one seated with a
    shudder, the collar run back and forward, the lance levelled."""
    keys = [
        (0.0, _home(rig)),
        (0.12, _lance(pitch=-1.0, at=(0.0, 0.3, -0.3))),
        (0.55, _canted(), K.ease_out),
        (2.26, _canted(at=(-1.0, -0.7, 0.1))),
        (2.3, _canted(roll=9.8, at=(-1.0, -0.9, 0.3), core=0.35), K.linear),
        (2.36, _canted(roll=6.8, core=-0.2)),
        (2.42, _canted(roll=8.6, core=0.08)),
        (2.5, _canted()),
        (2.58, _canted()),
        (2.68, _canted(collar=COLLAR_STROKE), K.ease_out),
        (2.74, _canted(collar=COLLAR_STROKE)),
        (2.8, _canted(at=(-1.0, -0.45, 0.3)), K.ease_in),
        (2.9, _canted()),
        (3.25, _lance(pitch=-1.2, at=(0.0, 0.3, 0.2)), K.smooth),
        (dur, _home(rig)),
    ]
    return _with_left(rig, K.keyframed(keys, t), RECHARGE_PLAN, t)


def _shown(spin, core, drift=0.0):
    """The lance swung across the view, head to the left, for the inspect."""
    return _lance(roll=-8.0 + drift, at=(0.0, -0.8 + 0.1 * drift, 1.0), arm=(-6.0, 8.0, 0.0),
                  wrist=(-6.0 - drift, 22.0, 0.0), spin=spin, core=core)


def inspect(rig, t, dur):
    """Swung across the view to look down the split head, rolled over to show the core, and back."""
    keys = [
        (0.0, _home(rig)),
        (0.25, _lance(pitch=1.0, at=(0.0, -0.3, -0.3))),
        (0.95, _shown(-20.0, -0.8), K.back_out),
        (1.8, _shown(-10.0, -0.6, 1.0)),
        (2.5, _shown(150.0, 0.7, 0.5), K.smooth),
        (3.3, _shown(165.0, 0.9, -0.5)),
        (3.75, _lance(pitch=1.5, at=(0.0, -0.5, 0.2), spin=10.0)),
        (dur, _home(rig)),
    ]
    rot, move = K.keyframed(keys, t)
    rot["core"] = Q.axis_angle(_D, 360.0 * K.smooth((t - 0.4) / (dur - 0.8)))
    return rot, move


ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", CAST_INTERVAL, False, cast),
    ("recharge", RECHARGE_SECONDS, False, recharge),
    ("inspect", INSPECT_SECONDS, False, inspect),
]
EVENTS = [("cast", 1, "cast_release")]
