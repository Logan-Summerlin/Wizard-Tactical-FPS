"""Hunter's Longbow viewmodel (v_hunters_longbow): the scout's yew longbow, one arrow per press.

The object: a tall yew stave (pale sapwood back, red heartwood belly) with a leather-wrapped
handle in the right fist, horn nocks at the limb tips, a linen string and an ash arrow with
grey fletching and a steel broadhead that carries a small gold rune.

How it is held: the right fist holds the handle upright, the bow canted so its upper limb
leans right, away from the crosshair. The left hand is the string hand: it holds the arrow
at a hunter's half-draw, nock near the cheek, the broadhead just under the crosshair. The
string has a joint at the nocking point (its ends ride on the limb-tip joints, which flex
with the draw); the arrow has a joint of its own and can lie on the bow, sit in the left
hand's fingers, or be hidden behind the camera (it left on the shot).

Clips: idle breathes and creeps the draw; draw raises the bow and lays an arrow on in one
motion; cast is the loose (frame 1) and the reload from the hip quiver; recharge lowers the
bow and refills the quiver with a sheaf; inspect plucks the string and sights along the arrow.

Every clip is a list of beats: a pose of the bow arm, a placement of the left hand (relative
to the bow or to the view) and four switches carried as pseudo-joints through the key
blending (`_hold` string in the fingers, `_onbow` arrow on the rest rather than in the
fingers, `_arrow` and `_sheaf` shown). `_finish` turns them into joint motion.
"""

from __future__ import annotations

import math

import numpy as np

from .. import common as C
from .. import models as M
from .. import noise as N
from .. import quat as Q
from ..mesh import Ring
from . import kit as K

NAME = "v_hunters_longbow"
SHOWS = "a hunter's yew longbow with an arrow nocked at half-draw"
CAST_INTERVAL = 1.2        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.4     # length the recharge clip is authored at
IDLE_SECONDS = 4.0
LEFT_HAND = True

PALETTE = {
    "wrap": (70, 46, 30),
    "wood_cap": (96, 52, 30),
    "metal": (150, 154, 160),
    "crystal": [(0.0, (120, 70, 10)), (0.5, (220, 160, 40)), (0.8, (255, 220, 120)), (1.0, (255, 250, 220))],
    "crystal_edge": (255, 240, 190),
    # The gloves (glove.py). Tan leather, forest-green trim, brass.
    "sleeve": (62, 68, 48), "glove": (130, 92, 58), "glove_dark": (76, 54, 36), "glove_trim": (58, 94, 50),
    "glove_metal": (180, 148, 90), "glove_gem": (255, 200, 90),
}
RECTS = {
    "yew": (192, 128, 64, 128),      # the stave: u around (0.5 = back, toward the target), v tip to tip
    "shaft": (0, 144, 64, 32),       # arrow shaft: v from nock to head, cresting near the nock
    "fletch": (64, 144, 64, 32),     # a vane: u along the shaft, v from the shaft outward
    "horn": (0, 176, 32, 32),        # horn nocks and the arrow's nock
    "string": (32, 176, 16, 16),     # waxed linen
}

# ---------------------------------------------------------------------------
# The hold at idle, in view space (inches; +X screen left, +Y up, +Z forward)
# ---------------------------------------------------------------------------

V = np.asarray


def _unit(v) -> np.ndarray:
    v = V(v, np.float64)
    return v / np.linalg.norm(v)


NOCK_VIEW = V((-6.9, -4.1, 15.0))               # the nocking point at half-draw
AIM_POINT = V((0.0, -2.4, 60.0))                # the arrow points here: just under the crosshair
BOW_LEAN = _unit((-0.5, 0.87, 0.0))             # bow axis at the handle: the top leans right
FOREARM_R = _unit((0.10, 0.80, 0.59))           # bow forearm, elbow to wrist
ELBOW_L = V((-9.0, -17.0, 2.0))                 # the string forearm points from here to the wrist
HALF_LEN = 33.0                                 # handle to limb tip, along the bow
TIP_BACK = 5.5                                  # limb tips (and the braced string) behind the handle
REST_S, REST_X = 2.5, 0.8                       # arrow rest: above the fist, beside the stave
DRAW_IDLE = 5.5                                 # half-draw: the nock this far behind the braced string
ARROW_LEN = 28.0
ROLL_L = -50.0                                  # the string hand rolled to show its fingers on the string


def _frame_rot(a0, b0, a1, b1) -> np.ndarray:
    """The rotation taking direction a0 to a1 and (the part of b0 across a0) to b1."""
    def basis(a, b):
        a = _unit(a)
        b = _unit(b - a * float(np.dot(a, b)))
        return np.column_stack([a, b, np.cross(a, b)])
    m = basis(a1, b1) @ basis(a0, b0).T
    w = math.sqrt(max(0.0, 1.0 + m[0, 0] + m[1, 1] + m[2, 2])) * 0.5
    if w > 1e-4:
        return Q.normalize(V([(m[2, 1] - m[1, 2]) / (4 * w), (m[0, 2] - m[2, 0]) / (4 * w),
                              (m[1, 0] - m[0, 1]) / (4 * w), w]))
    i = int(np.argmax(np.diag(m)))
    j, k = (i + 1) % 3, (i + 2) % 3
    s = math.sqrt(max(0.0, 1.0 + m[i, i] - m[j, j] - m[k, k])) * 2.0
    q = np.zeros(4)
    q[i] = 0.25 * s
    q[j] = (m[j, i] + m[i, j]) / s
    q[k] = (m[k, i] + m[i, k]) / s
    q[3] = (m[k, j] - m[j, k]) / s
    return Q.normalize(q)


def _rot(q, v) -> np.ndarray:
    return Q.rotate(q, V(v, np.float64))


def _inv(q) -> np.ndarray:
    return Q.conj(q)


# Bow frame in view space at idle: up the handle, forward to the target, side = screen left.
_F = _unit(AIM_POINT - NOCK_VIEW)
_U = _unit(BOW_LEAN - _F * float(np.dot(BOW_LEAN, _F)))
_S = np.cross(_U, _F)
GRIP_VIEW = NOCK_VIEW - _U * REST_S + _F * (TIP_BACK + DRAW_IDLE)

# Bind skeleton (the shared rig and the left arm) and the grip frame of the bow hand.
_BASE = M.make_skeleton(list(M.VSTAFF_JOINTS) + list(K.LEFT_JOINTS))
_E0, _W0, _G0 = (_BASE.world[_BASE.index[n]] for n in ("arm_r", "hand_r", "staff"))
_EL0, _WL0 = (_BASE.world[_BASE.index[n]] for n in ("arm_l", "hand_l"))
_D0 = M.STAFF_DIR
_PALM0 = M._perp_basis(_D0, _W0 - _G0)[0]                       # shaft -> heel of the right hand

# The right fist: the handle along the bow axis, the heel of the hand toward the camera and right.
R_HAND = _frame_rot(_D0, _PALM0, _U, -_F * 0.75 - _S * 0.65)
A_ARM = Q.between(_unit(_W0 - _E0), FOREARM_R)
H_HAND = Q.mul(_inv(A_ARM), R_HAND)
WRIST_VIEW = GRIP_VIEW - _rot(R_HAND, _G0 - _W0)
ARM_MOVE = WRIST_VIEW - _rot(A_ARM, _W0 - _E0) - _E0

# Bow frame in bind space (the object is built here, skinned to `staff`).
BU, BF, BS = (_rot(_inv(R_HAND), v) for v in (_U, _F, _S))


def bowp(s: float, f: float = 0.0, x: float = 0.0) -> np.ndarray:
    """A point of the bow in bind space: s along the handle (up), f toward the target, x to the
    arrow side."""
    return _G0 + BU * s + BF * f + BS * x


def bowv(s: float, f: float = 0.0, x: float = 0.0) -> np.ndarray:
    """A direction or an offset in the bow frame, in bind (staff-local) space."""
    return BU * s + BF * f + BS * x


STRING0 = bowp(REST_S, -TIP_BACK)                         # the braced nocking point (joint `string`)
NOCK0 = bowp(REST_S, -TIP_BACK - DRAW_IDLE)               # the nock at half-draw (joint `arrow`)
REST0 = bowp(REST_S, 0.0, REST_X)
ARROW_DIR0 = _unit(REST0 - NOCK0)
TIP_U0, TIP_L0 = bowp(HALF_LEN, -TIP_BACK), bowp(-HALF_LEN, -TIP_BACK)

# The left hand: fingers along the arrow, thumb up the string, the string in the finger curl.
_AF_L = _unit(_WL0 - _EL0)
_NORMAL_L, _ACROSS_L = M._perp_basis(_AF_L, V((-1.0, -0.2, 0.0)))
_ACROSS_L = -_ACROSS_L if _ACROSS_L[1] < 0.0 else _ACROSS_L
HOOK_L0 = _WL0 + _AF_L * 5.35 + _ACROSS_L * 0.85 + _NORMAL_L * 1.45
_ARROW_VIEW = _rot(R_HAND, ARROW_DIR0)
R_LEFT = _frame_rot(_AF_L, _ACROSS_L, _ARROW_VIEW, _rot(Q.axis_angle(_ARROW_VIEW, ROLL_L), _U))  # view, at idle
LEFT_REL = Q.mul(_inv(R_HAND), R_LEFT)                               # left hand relative to the bow
ARROW_IN_HAND = Q.mul(_inv(R_LEFT), R_HAND)                         # the arrow's turn in the fingers
SHEAF_L0 = HOOK_L0 + _NORMAL_L * 0.1

JOINTS = [
    ("string", "staff", tuple(STRING0)),
    ("tip_u", "staff", tuple(TIP_U0)),
    ("tip_l", "staff", tuple(TIP_L0)),
    ("arrow", "staff", tuple(NOCK0)),
    ("sheaf", "hand_l", tuple(SHEAF_L0)),
]
HIDDEN_VIEW = V((0.0, -40.0, -60.0))           # where a part goes when it is not there


# ===========================================================================
# Mesh
# ===========================================================================

def _limb_back(s: float) -> float:
    """How far a point of the braced stave lies behind the handle (the limbs curve to the string)."""
    return -TIP_BACK * (s / HALF_LEN) ** 2


def _stave(mb, rig) -> None:
    """The yew stave in two limbs (each blends from the fist to its tip joint), the handle wrap and
    the horn nocks."""
    staff = rig.j("staff")
    prof = [(0.0, 0.6, 0.62), (2.6, 0.6, 0.62), (4.5, 0.66, 0.66), (8.0, 0.64, 0.62), (13.0, 0.58, 0.55),
            (18.0, 0.52, 0.48), (23.0, 0.45, 0.42), (28.0, 0.38, 0.35), (31.5, 0.32, 0.3), (HALF_LEN, 0.28, 0.27)]
    for sign, tip in ((1.0, "tip_u"), (-1.0, "tip_l")):
        rings = []
        for s, rs, rf in prof:
            w_tip = max(0.0, (s - 4.0) / (HALF_LEN - 4.0)) ** 1.5
            v = 0.5 + 0.5 * sign * s / HALF_LEN
            rings.append(Ring(tuple(bowp(sign * s, _limb_back(s))), rs, rf, v, staff, rig.j(tip), 1.0 - w_tip))
        rings = rings if sign > 0 else rings[::-1]
        mb.tube(rings, 8, BU, BF, "yew", smooth_angle=50)
        _horn_nock(mb, rig, sign, tip)
    M._grip(mb, _G0, _D0, staff, -2.7, 2.4)


def _horn_nock(mb, rig, sign: float, tip: str) -> None:
    """The horn cap of one limb tip (sign +1 upper, -1 lower), skinned to its tip joint."""
    j = rig.j(tip)
    prof = [(HALF_LEN - 1.8, 0.27, 0.26), (HALF_LEN - 1.5, 0.36, 0.34), (HALF_LEN + 0.4, 0.3, 0.28),
            (HALF_LEN + 1.3, 0.1, 0.1)]
    rings = [Ring(tuple(bowp(sign * s, _limb_back(s))), rs, rf, i / 3.0, j) for i, (s, rs, rf) in enumerate(prof)]
    rings = rings if sign > 0 else rings[::-1]
    mb.tube(rings, 6, BU, BF, "horn", cap_start="horn" if sign < 0 else None,
            cap_end="horn" if sign > 0 else None, smooth_angle=60)


def _string(mb, rig) -> None:
    """Two straight runs from the limb tips to the nocking point (joint `string`)."""
    s = rig.j("string")
    for tip, end in (("tip_u", TIP_U0), ("tip_l", TIP_L0)):
        rings = [Ring(tuple(end), 0.065, 0.065, 0.0, rig.j(tip)), Ring(tuple(STRING0), 0.065, 0.065, 1.0, s)]
        mb.tube(rings, 4, STRING0 - end, BS, "string", smooth_angle=80)


def _arrow(mb, nock, direction, roll, joint: int, rune: bool) -> None:
    """An arrow from its nock along `direction`: horn nock, ash shaft, three grey vanes (the cock
    vane toward `roll`), a barbed steel broadhead with its flat across `roll`, and a rune."""
    a = _unit(direction)
    roll = _unit(roll - a * float(np.dot(roll, a)))
    jw = (joint, joint, 1.0)
    M._along(mb, nock, a, roll, [(-0.1, 0.2, 0.2), (0.7, 0.2, 0.2)], 6, "horn", joint, cap_start="horn")
    M._along(mb, nock, a, roll, [(0.7, 0.16, 0.16), (ARROW_LEN - 2.6, 0.16, 0.16)], 6, "shaft", joint)
    head = [(ARROW_LEN - 3.2, 0.2, 0.2), (ARROW_LEN - 2.7, 0.8, 0.07), (ARROW_LEN, 0.02, 0.02)]
    flat = np.cross(a, roll)
    M._along(mb, nock, a, roll, head, 4, "metal", joint, smooth_angle=20)
    for k in range(3):
        ang = 2.0 * math.pi * k / 3.0
        out = roll * math.cos(ang) + flat * math.sin(ang)
        rows = [(0.0, [(nock + a * d + out * 0.15, jw) for d in (1.2, 3.2, 5.4)]),
                (1.0, [(nock + a * d + out * h, jw) for d, h in ((1.0, 0.5), (2.9, 0.52), (5.6, 0.15))])]
        mb.sheet(rows, "fletch", back_rect="fletch")
    if rune:
        c = nock + a * (ARROW_LEN - 1.6)
        for side in (1.0, -1.0):
            n = roll * 0.08 * side
            pts = [c + n + a * 0.45, c + n + flat * 0.22, c + n - a * 0.45, c + n - flat * 0.22]
            uvs = [mb._uv("crystal", u, v) for u, v in ((0.5, 0.0), (1.0, 0.5), (0.5, 1.0), (0.0, 0.5))]
            tris = [(0, 1, 2), (0, 2, 3)] if side > 0 else [(0, 2, 1), (0, 3, 2)]
            mb.triangles(pts, uvs, tris, [jw] * 4)


def _sheaf(mb, rig) -> None:
    """Four arrows held through the left fist, heads toward the thumb, fanned a little."""
    j = rig.j("sheaf")
    for k, (da, dn) in enumerate(((0.0, 0.0), (0.38, 0.12), (-0.36, 0.18), (0.05, -0.36))):
        direction = _ACROSS_L + _AF_L * (0.05 * da / 0.38) + _NORMAL_L * (0.05 * dn / 0.36)
        nock = SHEAF_L0 + _AF_L * da + _NORMAL_L * dn - direction * (3.0 + 0.6 * k)
        _arrow(mb, nock, direction, _NORMAL_L, j, rune=False)


def build(mb, rig):
    """The bow, its string, the nocked arrow and the sheaf; returns the focus tip's offset from the grip."""
    _stave(mb, rig)
    _string(mb, rig)
    _arrow(mb, NOCK0, ARROW_DIR0, BS, rig.j("arrow"), rune=True)
    _sheaf(mb, rig)
    return NOCK0 + ARROW_DIR0 * ARROW_LEN - _G0


# ===========================================================================
# Poses
# ===========================================================================

_GRIP_ARM = GRIP_VIEW - WRIST_VIEW


def _bow(turn=None, shift=(0.0, 0.0, 0.0), root=None, root_move=(0.0, 0.0, 0.0)) -> K.Pose:
    """The bow arm: the bow turned by `turn` (view axes) about the grip and moved by `shift`;
    `root` and `root_move` move the camera's whole rig (both arms)."""
    turn = Q.IDENTITY if turn is None else turn
    hand = Q.chain(_inv(A_ARM), turn, A_ARM, H_HAND)
    move = ARM_MOVE + _GRIP_ARM - _rot(turn, _GRIP_ARM) + V(shift, np.float64)
    rot = {"arm_r": A_ARM, "hand_r": hand}
    if root is not None:
        rot["root"] = root
    return K.pose(rot, {"arm_r": move, "root": V(root_move, np.float64)})


def _staff_frame(rig, bow_pose):
    """World rotation and position of `staff` in the root's frame."""
    rot, move = bow_pose
    rot = {k: q for k, q in rot.items() if k != "root"}
    trans = {k: rig.sk.local[rig.j(k)] + V(m, np.float64) for k, m in move.items() if k != "root"}
    wr, wp = rig.sk.fk(rot, trans)
    return wr[rig.j("staff")], wp[rig.j("staff")]


def _left(hook, hand_rot) -> K.Pose:
    """The string hand with its finger curl at `hook` and turned `hand_rot` (both in the root's
    frame); the forearm hangs from the wrist toward ELBOW_L, below the screen."""
    wrist = hook - _rot(hand_rot, HOOK_L0 - _WL0)
    arm = Q.mul(Q.between(_rot(hand_rot, _AF_L), _unit(wrist - ELBOW_L)), hand_rot)
    return K.pose({"arm_l": arm, "hand_l": Q.mul(_inv(arm), hand_rot)},
                  {"arm_l": wrist - _rot(arm, _WL0 - _EL0) - _EL0})


def _left_on(rig, bow_pose, s: float, f: float, x: float = 0.0, turn=None) -> K.Pose:
    """The string hand placed on the bow: its curl at bow point (s, f, x), turned by `turn`
    (view axes) from the way it holds the string at idle."""
    rs, ps = _staff_frame(rig, bow_pose)
    hand = Q.mul(rs, LEFT_REL)
    if turn is not None:
        hand = Q.mul(turn, hand)
    return _left(ps + _rot(rs, bowp(s, f, x) - _G0), hand)


def _left_view(hook, turn) -> K.Pose:
    """The string hand in view space, turned by `turn` from its idle hold."""
    return _left(V(hook, np.float64), Q.mul(turn, R_LEFT))


def _beat(bow_pose, left_pose, hold=0.0, onbow=1.0, arrow=1.0, sheaf=0.0) -> K.Pose:
    """One key of a clip: the two arms and the switches `_finish` reads."""
    rot = {**bow_pose[0], **left_pose[0]}
    move = {**bow_pose[1], **left_pose[1]}
    for name, value in (("_hold", hold), ("_onbow", onbow), ("_arrow", arrow), ("_sheaf", sheaf)):
        move[name] = (value, 0.0, 0.0)
    return rot, move


def _drawn(rig, bow_pose, extra: float = 0.0) -> K.Pose:
    """The string held at half-draw (plus `extra` inches)."""
    return _beat(bow_pose, _left_on(rig, bow_pose, REST_S, -TIP_BACK - DRAW_IDLE - extra), hold=1.0)


def _finish(rig, raw: K.Pose, quiver: float = 0.0) -> K.Pose:
    """Turns a blended beat into joint motion: the string follows the fingers (or rests, plus
    `quiver`), the limbs flex with the draw, the arrow lies on the rest or in the fingers or is
    hidden, and the sheaf shows or hides."""
    rot, move = dict(raw[0]), dict(raw[1])
    hold, onbow, arrow, sheaf = (float(move.pop(n)[0]) for n in ("_hold", "_onbow", "_arrow", "_sheaf"))
    trans = {k: rig.sk.local[rig.j(k)] + V(m, np.float64) for k, m in move.items()}
    wr, wp = rig.sk.fk(rot, trans)
    rs, ps = wr[rig.j("staff")], wp[rig.j("staff")]
    rh, ph = wr[rig.j("hand_l")], wp[rig.j("hand_l")]
    to_staff = _inv(rs)

    hooked = _rot(to_staff, ph + _rot(rh, HOOK_L0 - _WL0) - ps)
    rest = STRING0 - _G0
    loose = rest + bowv(0.0, quiver, 0.6 * quiver)
    string = loose + (hooked - loose) * hold
    move["string"] = string - rest
    pull = -float(np.dot(string - rest, BF))
    bend = -0.12 * pull if pull > 0.0 else -0.35 * pull
    move["tip_u"] = bowv(-0.05 * max(pull, 0.0), bend)
    move["tip_l"] = bowv(0.05 * max(pull, 0.0), bend)

    nock_bind = NOCK0 - _G0
    on_rot = Q.between(ARROW_DIR0, (REST0 - _G0) - string)
    in_rot = Q.chain(to_staff, rh, ARROW_IN_HAND)
    rot["arrow"] = Q.slerp(in_rot, on_rot, onbow)
    move["arrow"] = hooked + (string - hooked) * onbow - nock_bind
    if arrow < 0.5:
        move["arrow"] = _rot(to_staff, HIDDEN_VIEW - ps) - nock_bind
    if sheaf < 0.5:
        move["sheaf"] = _rot(_inv(rh), HIDDEN_VIEW - ph) - (SHEAF_L0 - _WL0)
    return rot, move


def _quiver(t: float, t0: float, amp: float) -> float:
    """The string's buzz after a release at t0: a swing every frame, dying in a quarter second."""
    if t < t0:
        return 0.0
    n = (t - t0) * K.FPS
    return amp * math.cos(math.pi * n) * math.exp(-n / 3.5)


def _play(rig, keys, t: float, quiver=None) -> K.Pose:
    """A clip from its beats; quiver = (release time, amplitude) adds the string's buzz."""
    q = _quiver(t, *quiver) if quiver else 0.0
    return _finish(rig, K.keyframed(keys, t), q)


# ===========================================================================
# Clips
# ===========================================================================

def _idle_raw(rig, t: float) -> K.Pose:
    """Half-draw with a slow breath; the string hand creeps a quarter inch and back."""
    creep = 0.25 * K.wave(t, IDLE_SECONDS)
    base = _drawn(rig, _bow(), creep)
    p = 2.0 * math.pi * t / IDLE_SECONDS
    sway = K.pose({"root": Q.chain(Q.rx(0.5 * math.sin(p)), Q.ry(0.35 * math.sin(p + 1.1))),
                   "arm_r": Q.rz(0.3 * math.sin(p + 0.5))},
                  {"root": (0.0, 0.07 * math.sin(p), 0.0)})
    return K.add(base, sway)


def idle(rig, t, dur):
    del dur
    return _finish(rig, _idle_raw(rig, t))


def _home(rig) -> K.Pose:
    return _idle_raw(rig, 0.0)


def _cant(deg: float):
    """Roll of the bow about the arrow line (+: the top leans further right)."""
    return Q.axis_angle(_F, deg)


def _rock(deg: float):
    """Pitch of the bow about its side axis (+: the top tips toward the target)."""
    return Q.axis_angle(_S, deg)


def _left_abs(hook, across, fingers) -> K.Pose:
    """The string hand at `hook` with its thumb side along `across` and its fingers along `fingers`."""
    return _left(V(hook, np.float64), _frame_rot(_ACROSS_L, _AF_L, _unit(across), _unit(fingers)))


def draw(rig, t, dur):
    """The bow swings up from below while the string hand lays the arrow on, nocks and draws."""
    low = _bow(_cant(18.0), root=Q.chain(Q.rx(26.0), Q.rz(-8.0)), root_move=(-1.5, -9.0, -3.0))
    rising = _bow(_cant(6.0), root=Q.rx(8.0), root_move=(-0.4, -2.6, -0.8))
    nocking = _bow(_cant(1.5), root=Q.rx(2.0), root_move=(0.0, -0.6, 0.0))
    over = _bow(root=Q.rx(-1.0), root_move=(0.0, 0.25, 0.1))
    keys = [
        (0.0, _beat(low, _left_on(rig, low, REST_S - 2.5, -TIP_BACK - 4.0, -1.5), onbow=0.0)),
        (0.2, _beat(rising, _left_on(rig, rising, REST_S + 0.6, -TIP_BACK - 1.6, 0.4), onbow=0.0), K.ease_out),
        (0.29, _beat(nocking, _left_on(rig, nocking, REST_S, -TIP_BACK), hold=1.0)),
        (0.42, _drawn(rig, over, 0.5), K.ease_out),
        (dur, _home(rig)),
    ]
    return _play(rig, keys, t)


def _reload(rig, t0: float, lay, scale: float = 1.0):
    """Beats of the string hand coming back from the hip quiver with an arrow (from t0, the hand off
    screen): it lays the arrow over the rest, nocks it on the braced string and draws a little
    past half-draw at t0 + 0.58 * scale; the clip then settles on idle."""
    up = Q.axis_angle(_S, -14.0)
    return [
        (t0, _beat(lay, _left_view((-8.0, -19.0, 1.0), Q.axis_angle(_S, -50.0)), onbow=0.0)),
        (t0 + 0.2 * scale, _beat(lay, _left_on(rig, lay, REST_S - 2.2, -TIP_BACK - 4.5, -1.2, up), onbow=0.0),
         K.ease_out),
        (t0 + 0.32 * scale, _beat(lay, _left_on(rig, lay, REST_S + 0.6, -TIP_BACK - 1.4, 0.3), onbow=0.0)),
        (t0 + 0.4 * scale, _beat(_bow(), _left_on(rig, _bow(), REST_S, -TIP_BACK), hold=1.0)),
        (t0 + 0.58 * scale, _drawn(rig, _bow(), 0.45), K.ease_out),
    ]


def cast(rig, t, dur):
    """Frame 0 the fingers tighten; frame 1 the loose: the string buzzes, the arrow is gone, the
    bow rocks forward in the hand and the string hand flicks back. Then the hand drops to the hip
    quiver, returns with an arrow, lays it on, nocks and draws back to idle."""
    f1 = 1.0 / K.FPS
    kick = _bow(Q.mul(_rock(9.0), _cant(-3.0)), shift=_F * 1.2 + _U * 0.3, root=Q.rx(-0.8))
    settle = _bow(_rock(-2.5), shift=_F * -0.25, root=Q.rx(0.3))
    relax = _bow(_cant(6.0), shift=-_U * 0.6)
    lay = _bow(_cant(3.0), shift=-_U * 0.3)
    flick = Q.axis_angle(_U, 12.0)
    down = Q.axis_angle(_S, -50.0)
    keys = [
        (0.0, _drawn(rig, _bow(), 0.35)),
        (f1, _beat(kick, _left_on(rig, kick, REST_S - 0.2, -TIP_BACK - DRAW_IDLE - 1.4, -0.6, flick), arrow=0.0),
         K.linear),
        (0.15, _beat(settle, _left_on(rig, settle, REST_S - 1.8, -TIP_BACK - DRAW_IDLE - 3.5, -2.6, flick),
                     arrow=0.0), K.ease_out),
        (0.32, _beat(relax, _left_view((-9.5, -15.0, 4.0), down), arrow=0.0)),
        (0.44, _beat(relax, _left_view((-8.0, -19.0, 1.0), down), arrow=0.0)),
        *_reload(rig, 0.5, lay),
        (dur, _home(rig)),
    ]
    return _play(rig, keys, t, (f1, 1.6))


def recharge(rig, t, dur):
    """Quiver empty: let down, lower and cant the bow, bring up a sheaf of arrows from below and
    show it, jog it square, stow it in the hip quiver, then take the string again and draw as the
    bow rises."""
    low = _bow(_cant(24.0), shift=(-1.0, -2.2, -0.5), root=Q.rx(2.5))
    low2 = _bow(_cant(26.0), shift=(-1.1, -2.4, -0.5), root=Q.rx(3.0))
    rise = _bow(_cant(8.0), shift=(-0.3, -0.8, 0.0))
    down = Q.axis_angle(_S, -50.0)
    across, fingers = (0.3, 0.55, 0.75), (-0.6, 0.45, -0.1)

    def show(dy, dz=0.0):
        return _left_abs((-8.2, -2.8 + dy, 16.0 + dz), across, fingers)

    keys = [
        (0.0, _home(rig)),
        (0.3, _beat(low, _left_on(rig, low, REST_S, -TIP_BACK - 0.3), hold=1.0)),
        (0.42, _beat(low, _left_on(rig, low, REST_S - 1.5, -TIP_BACK - 3.0, -1.5))),
        (0.6, _beat(low, _left_view((-8.0, -18.0, 2.0), down)), K.ease_in),
        (0.72, _beat(low, _left_abs((-8.5, -15.0, 13.0), across, fingers), sheaf=1.0)),
        (0.98, _beat(low2, show(0.0), sheaf=1.0), K.ease_out),
        (1.1, _beat(low2, show(-0.9, -0.4), sheaf=1.0), K.ease_in),
        (1.2, _beat(low2, show(0.15), sheaf=1.0), K.back_out),
        (1.38, _beat(low, show(-0.2, 0.3), sheaf=1.0)),
        (1.56, _beat(low, _left_abs((-10.5, -17.0, 10.0), across, fingers), sheaf=1.0), K.ease_in),
        (1.62, _beat(low, _left_abs((-10.5, -19.0, 8.0), across, fingers))),
        (1.86, _beat(rise, _left_on(rig, rise, REST_S - 0.4, -TIP_BACK - 1.0, -0.3)), K.ease_out),
        (1.96, _beat(rise, _left_on(rig, rise, REST_S, -TIP_BACK), hold=1.0)),
        (2.24, _drawn(rig, _bow(root=Q.rx(-0.8)), 0.45), K.ease_out),
        (dur, _home(rig)),
    ]
    return _play(rig, keys, t)


def inspect(rig, t, dur):
    """Let down, tip the bow up and run the fingers up the string; pull it aside and let it buzz;
    lift the arrow off, turn it in the fingers and sight down it; lay it back on, nock and draw."""
    show = _bow(Q.mul(_rock(10.0), _cant(4.0)), shift=(0.6, 0.6, -1.0), root=Q.rx(-1.0))
    plucked = 1.3

    def held(hook, direction, roll=0.0):
        aim = Q.between(_ARROW_VIEW, _unit(direction))
        return _left_view(hook, Q.mul(Q.axis_angle(direction, roll), aim))

    def on_string(s, f=0.0, x=0.0, **switches):
        return _beat(show, _left_on(rig, show, REST_S + s, -TIP_BACK + f, x), **switches)

    keys = [
        (0.0, _home(rig)),
        (0.3, _beat(_bow(), _left_on(rig, _bow(), REST_S, -TIP_BACK - 0.2), hold=1.0)),
        (0.45, on_string(0.5, 0.0, -0.35)),
        (0.85, on_string(6.0, 0.0, -0.35)),
        (1.05, on_string(0.6, 0.0, -0.3)),
        (1.15, on_string(0.0, -0.1, hold=1.0)),
        (plucked - 0.03, on_string(0.0, -0.6, -1.4, hold=1.0), K.ease_in),
        (plucked, on_string(-0.6, -2.0, -2.2)),
        (1.62, on_string(-0.6, -2.2, -2.4)),
        (1.85, _beat(_bow(), _left_on(rig, _bow(), REST_S, -TIP_BACK - 0.1))),
        (1.95, _beat(_bow(), _left_on(rig, _bow(), REST_S, -TIP_BACK - 0.8), onbow=0.0)),
        (2.3, _beat(_bow(), held((-4.0, -4.4, 15.0), (0.75, 0.3, 0.6)), onbow=0.0), K.ease_out),
        (2.6, _beat(_bow(), held((-4.0, -4.3, 15.0), (0.75, 0.3, 0.6), 100.0), onbow=0.0)),
        (2.82, _beat(_bow(), held((-2.4, -4.8, 10.0), (0.0, 0.03, 1.0), 60.0), onbow=0.0)),
        (2.98, _beat(_bow(), held((-2.4, -4.8, 10.1), (0.0, 0.03, 1.0), 40.0), onbow=0.0)),
        *_reload(rig, 3.0, _bow(), 0.5)[1:],
        (dur, _home(rig)),
    ]
    return _play(rig, keys, t, (plucked, 1.2))


ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", CAST_INTERVAL, False, cast),
    ("recharge", RECHARGE_SECONDS, False, recharge),
    ("inspect", 3.6, False, inspect),
]
EVENTS = [("cast", 1, "cast_release")]


# ===========================================================================
# Atlas
# ===========================================================================

def paint(atlas, rng):
    """Yew stave, ash shaft with cresting, grey goose vanes, horn and waxed linen."""
    u, v = K.uv(atlas, "yew")
    h, w = u.shape
    grain = C.normalize01(N.spectral(rng, h, w, beta=2.0, aniso=(1.0, 12.0)))
    back = C.smoothstep(0.2, 0.3, u) * C.smoothstep(0.8, 0.7, u)          # sapwood on the back
    heart = C.ramp(grain, [(0.0, (92, 34, 18)), (0.6, (150, 66, 32)), (1.0, (178, 92, 46))])
    sap = C.ramp(grain, [(0.0, (196, 160, 104)), (1.0, (230, 204, 150))])
    yew = C.lerp(heart, sap, back[..., None])
    pins = C.smoothstep(0.82, 0.92, N.fbm(rng, h, w, 3, 2, aspect=0.25))
    atlas.put("yew", yew * (1.0 - 0.35 * pins)[..., None], spec=0.12)

    u, v = K.uv(atlas, "shaft")
    h, w = u.shape
    ash = C.rgb((200, 176, 132)) * (0.9 + 0.12 * N.fbm(rng, h, w, 2, 3, aspect=0.2))[..., None]
    for v0, v1, col in ((0.03, 0.05, (30, 24, 20)), (0.05, 0.08, (150, 30, 26)), (0.08, 0.09, (30, 24, 20)),
                        (0.2, 0.21, (150, 30, 26))):
        ash[(v >= v0) & (v < v1)] = C.rgb(col)
    atlas.put("shaft", ash, spec=0.08)

    u, v = K.uv(atlas, "fletch")
    h, w = u.shape
    barbs = 0.5 + 0.5 * np.sin((u * 3.0 + v * 0.6) * 80.0)
    feather = C.lerp(C.rgb((92, 92, 96)), C.rgb((196, 196, 190)), (0.4 + 0.5 * v)[..., None])
    feather *= (0.85 + 0.15 * barbs)[..., None]
    feather[v < 0.08] = C.rgb((230, 226, 214))                                    # the quill
    atlas.put("fletch", feather)

    u, v = K.uv(atlas, "horn")
    h, w = u.shape
    horn = C.lerp(C.rgb((40, 30, 24)), C.rgb((150, 128, 96)), C.smoothstep(0.0, 1.0, v)[..., None])
    horn *= (0.85 + 0.2 * N.fbm(rng, h, w, 2, 3, aspect=0.2))[..., None]
    atlas.put("horn", horn, spec=0.3)

    u, v = K.uv(atlas, "string")
    twist = 0.5 + 0.5 * np.sin((u + v) * 40.0)
    atlas.put("string", C.lerp(C.rgb((176, 166, 140)), C.rgb((224, 216, 192)), twist[..., None]))
