"""The character clips beyond the blockout's first seven (models.py): directional locomotion, air,
upper-body actions per focus class, kneeling actions, deaths and end-of-round poses.

Every character on the blockout's skeleton plays them: the blockout, the two faction mages and
the roster (characters/rig.py adds the swinging joints). The names are a contract with the game
client (docs/design/client.md 4.1, tools/content_gen/assets/characters/README.md):

* locomotion loops: idle_alt, walk_back, run_back, strafe_left, strafe_right, crouch_walk, fall;
* land: a one-shot that ends in the idle pose;
* upper-body actions (cast_wand, cast_stream, cast_tome, cast_bow, cast_throw, melee, recharge,
  flinch): full-body clips with the legs in the idle stance. The client layers them from `spine`
  up over the locomotion legs, so their motion lives in spine, chest, neck, head, clavicles and
  arms; they start and (one-shots) end in the idle pose;
* full body: plant, seal (kneeling loops), death_front, death_left, death_right (next to the
  blockout's `death`, backward), victory and defeat (hold their last frame).

Poses are written with two-bone IK: a wrist target in the chest's frame (inches from the chest
joint, +Z forward, +X her left) and the direction the elbow points; feet are planted by IK so
they never slide. Key poses are blended joint by joint (models._keyframed); planted feet are
solved again on every frame.

Axes are glTF's, in inches: +Y up, +Z forward, +X her left.
"""

from __future__ import annotations

import math

import numpy as np

from . import models as M
from . import quat as Q

FPS = M.FPS
STAND_L, STAND_R = (4.3, M.ANKLE_HEIGHT, 0.8), (-4.3, M.ANKLE_HEIGHT, -0.6)   # the idle's ankles


# ===========================================================================
# IK
# ===========================================================================

def _unit(v):
    v = np.asarray(v, np.float64)
    n = float(np.linalg.norm(v))
    return v / n if n > 1e-9 else v


def _align(x0, z0, x1, z1) -> np.ndarray:
    """The rotation taking direction x0 to x1 and the part of z0 square to x0 to that of z1."""
    def basis(x, z):
        x = _unit(x)
        z = _unit(np.asarray(z, np.float64) - x * float(np.dot(z, x)))
        return np.column_stack([x, np.cross(z, x), z])
    return Q.from_matrix(basis(x1, z1) @ basis(x0, z0).T)


def two_bone(sk, rot: dict, trans: dict, upper: str, lower: str, end: str, target, pole, bend_bind) -> None:
    """Points upper and lower at `target` (world) with the middle joint toward `pole` (a world
    direction). bend_bind is the direction the lower bone swings toward in the bind pose when
    the middle joint bends (+Z for an elbow, -Z for a knee): the joint stays a hinge."""
    wr, wp = sk.fk(rot, trans)
    iu, il, ie = sk.index[upper], sk.index[lower], sk.index[end]
    parent_q = wr[sk.parents[iu]]
    root = wp[iu]
    bind_dir = _unit(sk.world[il] - sk.world[iu])
    l1 = float(np.linalg.norm(sk.world[il] - sk.world[iu]))
    l2 = float(np.linalg.norm(sk.world[ie] - sk.world[il]))
    d = np.asarray(target, np.float64) - root
    dist = min(max(float(np.linalg.norm(d)), abs(l1 - l2) + 1e-3), (l1 + l2) * 0.999)
    t = _unit(d)
    p = np.asarray(pole, np.float64) - t * float(np.dot(pole, t))
    p = _unit(p) if np.linalg.norm(p) > 1e-6 else _unit(np.cross(t, (0.0, 0.0, 1.0)))
    a = math.acos(max(-1.0, min(1.0, (l1 * l1 + dist * dist - l2 * l2) / (2.0 * l1 * dist))))
    elbow = root + l1 * (math.cos(a) * t + math.sin(a) * p)
    u, f = _unit(elbow - root), _unit(root + t * dist - elbow)
    bend = f - u * float(np.dot(f, u))
    bend = _unit(bend) if np.linalg.norm(bend) > 1e-4 else -p
    upper_w = _align(bind_dir, bend_bind, u, bend)
    hinge = np.cross(bind_dir, bend_bind)
    lower_w = _align(bind_dir, hinge, f, Q.rotate(upper_w, hinge))
    rot[upper] = Q.normalize(Q.mul(Q.conj(parent_q), upper_w))
    rot[lower] = Q.normalize(Q.mul(Q.conj(upper_w), lower_w))


def _in_chest(sk, rot, trans, local):
    """A chest-frame point (inches from the chest joint) in world space."""
    wr, wp = sk.fk(rot, trans)
    c = sk.index["chest"]
    return wp[c] + Q.rotate(wr[c], np.asarray(local, np.float64)), wr[c]


def arm(sk, rot: dict, trans: dict, side: str, wrist, elbow, hand=None) -> None:
    """Places a wrist at a chest-frame point with the elbow toward a chest-frame direction.
    hand: None (keeps the hand's rotation), a local quaternion, or ('aim', point, back): the hand
    points along `point` and the back of the hand faces `back` (chest-frame directions)."""
    target, cq = _in_chest(sk, rot, trans, wrist)
    two_bone(sk, rot, trans, f"upper_arm_{side}", f"forearm_{side}", f"hand_{side}", target,
             Q.rotate(cq, np.asarray(elbow, np.float64)), (0.0, 0.0, 1.0))
    if hand is None:
        return
    if isinstance(hand, tuple) and hand[0] == "aim":
        wr, _ = sk.fk(rot, trans)
        sgn = 1.0 if side == "l" else -1.0
        world = _align((sgn, 0.0, 0.0), (0.0, 1.0, 0.0), Q.rotate(cq, _unit(hand[1])), Q.rotate(cq, _unit(hand[2])))
        hand = Q.mul(Q.conj(wr[sk.index[f"forearm_{side}"]]), world)
    rot[f"hand_{side}"] = Q.normalize(hand)


def leg(sk, rot: dict, trans: dict, side: str, ankle, pitch: float = 0.0, knee=(0.0, 0.0, 1.0), roll: float = 0.0):
    """Places an ankle (world) with the knee toward `knee`; the foot's world pitch (+ = toes
    down) and roll (+ = sole toward her left)."""
    two_bone(sk, rot, trans, f"thigh_{side}", f"shin_{side}", f"foot_{side}", ankle, knee, (0.0, 0.0, -1.0))
    wr, _ = sk.fk(rot, trans)
    world = Q.chain(wr[sk.index["root"]], Q.rz(roll), Q.rx(pitch))
    rot[f"foot_{side}"] = Q.normalize(Q.mul(Q.conj(wr[sk.index[f"shin_{side}"]]), world))


def plant(sk, rot: dict, trans: dict, left=STAND_L, right=STAND_R, pitch=(0.0, 0.0)) -> tuple:
    """Feet on the floor at the given ankles (the idle's by default)."""
    rot = dict(rot)
    leg(sk, rot, trans, "l", left, pitch[0])
    leg(sk, rot, trans, "r", right, pitch[1])
    return rot, trans


# ===========================================================================
# Poses
# ===========================================================================

def _rest(sk) -> tuple:
    """The idle pose at t = 0: where every action starts and ends."""
    rot, trans = M._idle_pose(sk)
    return dict(rot), dict(trans)


def pose(base: tuple, sk=None, arm_r=None, arm_l=None, pelvis=None, **joints) -> tuple:
    """A copy of `base` with joints replaced (local quaternions), the pelvis moved, and arms set
    by IK: arm_r / arm_l = (wrist, elbow[, hand]) in the chest's frame (see arm)."""
    rot, trans = dict(base[0]), dict(base[1])
    rot.update(joints)
    if pelvis is not None:
        trans["pelvis"] = tuple(pelvis)
    for side, spec in (("r", arm_r), ("l", arm_l)):
        if spec is not None:
            arm(sk, rot, trans, side, *spec)
    return rot, trans


def _cached(fn):
    """Key poses are solved once per skeleton (they do not depend on time)."""
    store = {}

    def keys(sk):
        k = id(sk)
        if k not in store:
            store[k] = (sk, fn(sk))
        return store[k][1]
    return keys


# Directions in the chest frame, reused by the poses below.
ELBOW_R_DOWN, ELBOW_L_DOWN = (-0.5, -1.0, -0.4), (0.5, -1.0, -0.4)
ELBOW_R_OUT, ELBOW_L_OUT = (-1.0, -0.4, -0.3), (1.0, -0.4, -0.3)
FWD, LEFT, RIGHT = (0.0, 0.0, 1.0), (1.0, 0.0, 0.0), (-1.0, 0.0, 0.0)


# ===========================================================================
# Locomotion
# ===========================================================================

WALK_BACK = M.Gait(stride=7.0, lift=3.0, stance=0.62, height=37.3, bob=0.5, lean=-3.0, twist=4.0, arm_swing=12.0,
                   elbow=26.0)
RUN_BACK = M.Gait(stride=8.0, lift=6.5, stance=0.42, height=36.0, bob=0.9, lean=-5.0, twist=5.0, arm_swing=14.0,
                  elbow=60.0)
STRAFE = M.Gait(stride=7.5, lift=6.0, stance=0.42, height=36.0, bob=1.0, lean=4.0, twist=3.0, arm_swing=0.0,
                elbow=0.0)
CROUCH = M.Gait(stride=6.5, lift=2.6, stance=0.66, height=25.0, bob=0.45, lean=14.0, twist=4.0, arm_swing=0.0,
                elbow=0.0)                    # the arms: _ready_arms


def _ready_arms(sk, rot, trans, bounce: float = 0.0) -> None:
    """Both hands in front, the focus ready (strafes, crouch walk)."""
    arm(sk, rot, trans, "r", (-8.0, -1.5 + bounce, 13.5), ELBOW_R_DOWN, ("aim", (0.1, 0.25, 1.0), RIGHT))
    arm(sk, rot, trans, "l", (9.5, -5.0 + bounce, 9.0), ELBOW_L_DOWN, ("aim", (-0.4, -0.3, 1.0), LEFT))


def _swing_arms(rot, g: M.Gait, ph: float) -> None:
    """Arms swinging against the legs, as the forward gaits swing them."""
    swing_l = -g.arm_swing * math.cos(ph)
    rot["upper_arm_l"] = Q.chain(Q.rx(-swing_l), Q.rz(-76.0))
    rot["upper_arm_r"] = Q.chain(Q.rx(swing_l), Q.rz(76.0))
    rot["forearm_l"] = Q.ry(-(g.elbow + 0.35 * max(0.0, swing_l)))
    rot["forearm_r"] = Q.ry(g.elbow + 0.35 * max(0.0, -swing_l))


def _gait(sk, t: float, dur: float, g: M.Gait, move: str):
    """A gait in any direction: move is 'back' (arms swing), 'left' (strafe toward her left),
    'right' (both: hands ready) or 'crouch' (forward, low; the caller sets the arms). The feet
    follow models._foot_track: planted feet stay put."""
    p = (t / dur) % 1.0
    if move == "back":
        p = (1.0 - p) % 1.0                       # walking backward: the forward gait reversed
    tracks = [M._foot_track(p, g), M._foot_track((p + 0.5) % 1.0, g)]
    ph = 2.0 * math.pi * p
    bob = -g.bob * math.cos(4.0 * math.pi * (p - g.stance / 2.0))
    side = {"left": 1.0, "right": -1.0}.get(move, 0.0)
    rot = {
        "pelvis": Q.chain(Q.ry(g.twist * math.cos(ph)), Q.rx(g.lean * 0.5), Q.rz(1.5 * math.sin(ph) - side * g.lean)),
        "spine": Q.chain(Q.rx(g.lean * 0.35), Q.ry(-g.twist * 0.6 * math.cos(ph)), Q.rz(side * g.lean * 0.6)),
        "chest": Q.chain(Q.rx(g.lean * 0.15), Q.ry(-g.twist * 0.9 * math.cos(ph)), Q.rz(side * g.lean * 0.3)),
        "neck": Q.rx(-g.lean * 0.4),
        "head": Q.rx(-g.lean * 0.3),
        "clavicle_l": Q.ry(-2.0 * math.cos(ph)),
        "clavicle_r": Q.ry(-2.0 * math.cos(ph)),
    }
    trans = {"pelvis": (0.0, g.height + bob, -2.0 if move == "crouch" else 0.0)}
    if move == "back":
        _swing_arms(rot, g, ph)
    if side:
        _ready_arms(sk, rot, trans, bounce=-0.4 * bob)
    for (s, y, pitch), (name, base_x) in zip(tracks, (("l", 4.2), ("r", -4.2))):
        if side:
            lead = (base_x > 0.0) == (side > 0.0)            # the foot on the side she moves to
            swing = y > M.ANKLE_HEIGHT + 0.3
            z = (-2.2 if lead else 2.6) * min(1.0, (y - M.ANKLE_HEIGHT) / 2.0) if swing else 0.0
            ankle = (base_x + side * s * 0.95, max(y, M.ankle_floor(pitch * 0.3)), z + (0.6 if lead else -0.4))
            leg(sk, rot, trans, name, ankle, pitch * 0.3)
        else:
            leg(sk, rot, trans, name, (base_x, y, s), pitch)
    return rot, trans


def anim_walk_back(sk, t, dur):
    return _gait(sk, t, dur, WALK_BACK, "back")


def anim_run_back(sk, t, dur):
    return _gait(sk, t, dur, RUN_BACK, "back")


def anim_strafe_left(sk, t, dur):
    return _gait(sk, t, dur, STRAFE, "left")


def anim_strafe_right(sk, t, dur):
    return _gait(sk, t, dur, STRAFE, "right")


def anim_crouch_walk(sk, t, dur):
    rot, trans = _gait(sk, t, dur, CROUCH, "crouch")
    rot["spine"] = Q.mul(rot["spine"], Q.rx(10.0))
    rot["chest"] = Q.mul(rot["chest"], Q.rx(6.0))
    rot["neck"] = Q.rx(-14.0)
    rot["head"] = Q.rx(-16.0)
    _ready_arms(sk, rot, trans, bounce=0.0)
    return rot, trans


def anim_fall(sk, t, dur):
    """Airborne: knees up, arms out for balance, a slow paddle that loops."""
    ph = 2.0 * math.pi * t / dur
    s, c = math.sin(ph), math.cos(ph)
    rot = {
        "pelvis": Q.rx(4.0 + 2.0 * s), "spine": Q.rx(5.0 + 1.5 * c), "chest": Q.rx(-2.0), "neck": Q.rx(-3.0),
        "head": Q.rx(-6.0 + 2.0 * s),
        "clavicle_l": Q.rz(6.0 + 3.0 * s), "clavicle_r": Q.rz(-6.0 - 3.0 * s),
        "upper_arm_l": Q.chain(Q.rx(-25.0 - 8.0 * s), Q.rz(-38.0 + 6.0 * c)), "forearm_l": Q.ry(-35.0 - 6.0 * c),
        "upper_arm_r": Q.chain(Q.rx(-30.0 + 8.0 * s), Q.rz(42.0 - 6.0 * c)), "forearm_r": Q.ry(55.0 + 6.0 * c),
        "hand_l": Q.rz(-12.0), "hand_r": Q.rx(-8.0),
    }
    trans = {"pelvis": (0.0, 40.0 + 0.6 * s, 0.0)}
    leg(sk, rot, trans, "l", (4.6, 19.0 + 2.0 * s, 6.0 + 1.5 * c), -6.0)
    leg(sk, rot, trans, "r", (-4.4, 15.5 - 2.0 * s, -1.5 - 1.5 * c), 12.0)
    return rot, trans


def anim_land(sk, t, dur):
    """From the fall pose: the feet hit, the knees take it, she rises into the idle pose."""
    rest = _rest(sk)
    air = anim_fall(sk, 0.0, 0.6)
    if t < 0.04:
        return M._keyframed([(0.0, air), (0.04, plant(sk, *pose(air, pelvis=(0.0, 37.0, 0.0))))], t)
    dip = pose(rest, sk, pelvis=(0.0, 31.5, -0.8), spine=Q.rx(10.0), chest=Q.rx(4.0), head=Q.rx(-6.0),
               arm_r=((-10.0, -2.0, 12.0), ELBOW_R_DOWN), arm_l=((11.0, -6.0, 8.0), ELBOW_L_OUT))
    rot, trans = M._keyframed([(0.04, pose(air, pelvis=(0.0, 37.0, 0.0))), (0.11, dip), (0.3, rest)], t)
    return plant(sk, rot, trans)


def anim_idle_alt(sk, t, dur):
    """The idle with a look round: left, then right, a hand to her hair, back to the idle."""
    keys = _idle_alt_keys(sk)
    rot, trans = M._keyframed(keys, t)
    breath = math.sin(2.0 * math.pi * t / 2.0)
    rot = dict(rot)
    rot["chest"] = Q.mul(rot["chest"], Q.rx(-1.2 * breath))
    return plant(sk, rot, trans)


@_cached
def _idle_alt_keys(sk):
    rest = _rest(sk)
    left = pose(rest, sk, pelvis=(1.1, 37.45, 0.0), chest=Q.chain(Q.ry(10.0), Q.rx(-1.0)), neck=Q.ry(12.0),
                head=Q.chain(Q.ry(26.0), Q.rz(-4.0)))
    right = pose(rest, sk, pelvis=(-1.0, 37.45, 0.1), chest=Q.chain(Q.ry(-9.0), Q.rx(-1.0)), neck=Q.ry(-10.0),
                 head=Q.chain(Q.ry(-24.0), Q.rz(3.0)))
    hair = pose(rest, sk, pelvis=(0.3, 37.5, 0.0), chest=Q.rx(-2.0), neck=Q.rz(-4.0), head=Q.chain(Q.rz(-7.0), Q.rx(2.0)),
                arm_l=((6.6, 14.6, 1.8), (1.0, 0.1, -0.2), ("aim", (-0.3, 0.6, 0.2), (0.7, 0.2, -0.6))))
    return [(0.0, rest), (0.7, left), (1.5, left), (2.2, right), (2.7, right), (3.05, hair), (3.45, hair), (4.0, rest)]


# ===========================================================================
# Upper-body actions (legs in the idle stance)
# ===========================================================================

def _upper(keys_fn):
    """A clip of key poses over planted idle legs."""
    keys = _cached(keys_fn)

    def anim(sk, t, dur):
        return M._keyframed(keys(sk), t)
    return anim


def _wand_keys(sk):
    rest = _rest(sk)
    cock = pose(rest, sk, chest=Q.chain(Q.ry(-10.0), Q.rx(-2.0)), head=Q.rx(-1.5),
                arm_r=((-9.5, 9.0, 7.0), (-0.8, -0.6, -0.4), ("aim", (0.1, 1.0, 0.3), RIGHT)))
    flick = pose(rest, sk, spine=Q.rx(3.5), chest=Q.chain(Q.ry(12.0), Q.rx(2.0)), head=Q.chain(Q.ry(-9.0), Q.rx(-3.0)),
                 arm_r=((-4.5, 7.5, 20.5), (-0.6, -0.8, 0.0), ("aim", (0.15, -0.1, 1.0), RIGHT)),
                 arm_l=((11.5, -7.5, 5.0), ELBOW_L_OUT))
    follow = pose(flick, sk, chest=Q.chain(Q.ry(9.0), Q.rx(2.0)),
                  arm_r=((-4.0, 5.0, 19.0), (-0.6, -0.8, 0.0), ("aim", (0.15, -0.45, 1.0), RIGHT)))
    return [(0.0, rest), (0.08, cock), (0.14, flick), (0.21, follow), (0.35, rest)]


def anim_cast_stream(sk, t, dur):
    """Both hands braced forward, pushing a stream; a fast tremble on top. Loops."""
    rot, trans = _stream_pose(sk)
    rot = dict(rot)
    ph = 2.0 * math.pi * t / dur
    tremble = 0.9 * math.sin(7.0 * ph) + 0.5 * math.sin(11.0 * ph + 1.0)
    rot["chest"] = Q.mul(rot["chest"], Q.chain(Q.rx(0.6 * tremble), Q.ry(0.8 * math.sin(2.0 * ph))))
    rot["spine"] = Q.mul(rot["spine"], Q.rx(0.8 * math.sin(ph)))
    rot["head"] = Q.mul(rot["head"], Q.rx(-0.5 * tremble))
    arm(sk, rot, trans, "r", (-3.6, 6.2 + 0.35 * tremble, 18.6 + 0.6 * math.sin(ph)), (-0.9, -0.6, -0.2),
        ("aim", (0.05, 0.05, 1.0), (-0.5, 1.0, 0.0)))
    arm(sk, rot, trans, "l", (3.2, 5.6 - 0.3 * tremble, 17.8 + 0.6 * math.sin(ph)), (0.9, -0.6, -0.2),
        ("aim", (-0.1, 0.4, 1.0), (0.3, -0.2, 0.4)))
    return rot, trans


def _stream_pose(sk):
    rest = _rest(sk)
    return pose(rest, sk, spine=Q.rx(4.0), chest=Q.rx(3.0), neck=Q.rx(-2.0), head=Q.rx(-4.0),
                clavicle_l=Q.ry(6.0), clavicle_r=Q.ry(-6.0))


def anim_cast_tome(sk, t, dur):
    """The right hand (the focus hand: the tome is drawn at her focus attachment) holds the book
    up and flat in front of her chest, the left sweeps over its pages and back. Loops."""
    rest = _rest(sk)
    ph = 2.0 * math.pi * t / dur
    s = 0.5 - 0.5 * math.cos(ph)                      # 0 .. 1 .. 0 over the loop
    rot, trans = pose(rest, sk, spine=Q.rx(2.0), chest=Q.chain(Q.ry(-4.0 + 6.0 * s), Q.rx(-1.0)),
                      neck=Q.rx(3.0), head=Q.chain(Q.ry(-4.0 + 8.0 * s), Q.rx(12.0)))
    arm(sk, rot, trans, "r", (-6.5, 3.0, 10.5), (-1.0, -0.6, -0.3), ("aim", LEFT, (0.0, 1.0, 0.25)))
    arm(sk, rot, trans, "l", (-4.0 + 8.0 * s, 8.0 + 1.2 * math.sin(ph), 17.5 - 1.5 * s), (1.0, -0.4, -0.3),
        ("aim", (-0.8 + 0.4 * s, -0.2, 1.0), (0.0, 1.0, 0.2)))
    return rot, trans


def _bow_keys(sk):
    rest = _rest(sk)
    # the bow is her focus: the right arm holds it out, upright; the left hand draws the string
    turn = dict(spine=Q.ry(6.0), chest=Q.chain(Q.ry(18.0), Q.rx(-2.0)), neck=Q.ry(-8.0), head=Q.chain(Q.ry(-14.0), Q.rz(3.0)))
    bow_arm = ((-3.0, 7.5, 22.0), (-1.0, -0.3, -0.2), ("aim", FWD, RIGHT))
    nock = pose(rest, sk, **turn, arm_r=bow_arm, arm_l=((-0.5, 8.0, 18.0), (1.0, -0.2, -0.2)))
    drawn = pose(rest, sk, **turn, clavicle_l=Q.ry(-10.0), arm_r=bow_arm,
                 arm_l=((4.5, 10.5, 2.5), (1.0, 0.1, -0.8), ("aim", (-0.3, 0.1, 1.0), (0.0, 1.0, 0.0))))
    loose = pose(drawn, sk, arm_l=((9.5, 10.0, -3.5), (1.0, 0.2, -0.6), ("aim", (0.6, 0.3, -0.3), (0.0, 1.0, 0.0))))
    return [(0.0, rest), (0.18, nock), (0.45, drawn), (0.6, drawn), (0.66, loose), (0.75, loose), (0.9, rest)]


def _throw_keys(sk):
    rest = _rest(sk)
    wind = pose(rest, sk, spine=Q.chain(Q.ry(8.0), Q.rx(-3.0)), chest=Q.chain(Q.ry(18.0), Q.rx(-4.0)),
                head=Q.ry(-16.0), arm_l=((10.5, 13.0, -7.0), (1.0, 0.3, 0.4), ("aim", (0.2, 0.9, -0.4), LEFT)),
                arm_r=((-9.0, 1.0, 14.0), ELBOW_R_DOWN))
    release = pose(rest, sk, spine=Q.chain(Q.ry(-6.0), Q.rx(8.0)), chest=Q.chain(Q.ry(-16.0), Q.rx(6.0)),
                   head=Q.chain(Q.ry(12.0), Q.rx(-6.0)),
                   arm_l=((4.5, 13.0, 17.0), (1.0, 0.4, -0.3), ("aim", (-0.1, 0.4, 1.0), (0.0, 1.0, 0.0))),
                   arm_r=((-11.0, -3.0, 9.0), ELBOW_R_OUT))
    follow = pose(rest, sk, spine=Q.chain(Q.ry(-8.0), Q.rx(10.0)), chest=Q.chain(Q.ry(-20.0), Q.rx(7.0)),
                  head=Q.chain(Q.ry(14.0), Q.rx(-8.0)),
                  arm_l=((-2.0, 0.0, 15.0), (1.0, -0.3, -0.2), ("aim", (-0.6, -0.6, 0.6), (0.0, 1.0, 0.0))),
                  arm_r=((-11.5, -4.0, 6.0), ELBOW_R_OUT))
    return [(0.0, rest), (0.2, wind), (0.3, release), (0.4, follow), (0.6, rest)]


def _melee_keys(sk):
    rest = _rest(sk)
    raise_ = pose(rest, sk, spine=Q.ry(-6.0), chest=Q.chain(Q.ry(-16.0), Q.rx(-3.0)), head=Q.ry(10.0),
                  arm_r=((-10.5, 14.0, 4.0), (-1.0, 0.2, -0.4), ("aim", (0.3, 1.0, -0.3), (-1.0, 0.0, 0.0))),
                  arm_l=((10.0, -2.0, 11.0), ELBOW_L_DOWN))
    slash = pose(rest, sk, spine=Q.chain(Q.ry(8.0), Q.rx(6.0)), chest=Q.chain(Q.ry(18.0), Q.rx(5.0)),
                 head=Q.chain(Q.ry(-10.0), Q.rx(-4.0)),
                 arm_r=((4.5, 1.0, 17.0), (-1.0, -0.3, 0.0), ("aim", (1.0, -0.5, 0.6), (0.0, 1.0, 0.0))),
                 arm_l=((11.0, -6.0, 4.0), ELBOW_L_OUT))
    follow = pose(slash, sk, chest=Q.chain(Q.ry(22.0), Q.rx(6.0)),
                  arm_r=((8.0, -3.0, 11.0), (-1.0, -0.5, 0.2), ("aim", (1.0, -0.7, 0.2), (0.0, 1.0, 0.0))))
    return [(0.0, rest), (0.1, raise_), (0.18, slash), (0.26, follow), (0.45, rest)]


def _recharge_keys(sk):
    rest = _rest(sk)
    raised = dict(arm_r=((-4.0, 9.5, 12.5), (-1.0, -0.6, -0.1), ("aim", (0.05, 0.3, 1.0), (-1.0, 0.0, 0.1))))
    up = pose(rest, sk, chest=Q.rx(-2.0), head=Q.rx(4.0), **raised, arm_l=((6.0, 2.0, 12.0), ELBOW_L_DOWN))
    low = pose(up, sk, arm_l=((0.0, 6.0, 15.5), (1.0, -0.6, -0.2), ("aim", (-0.6, 0.6, 0.6), (0.0, 0.2, 1.0))))
    high = pose(up, sk, head=Q.rx(-2.0),
                arm_l=((0.0, 17.0, 14.5), (1.0, -0.3, -0.2), ("aim", (-0.6, 0.6, 0.6), (0.0, 0.2, 1.0))))
    return [(0.0, rest), (0.3, up), (0.55, low), (0.95, high), (1.3, low), (1.6, high), (1.75, up), (2.0, rest)]


def _flinch_keys(sk):
    rest = _rest(sk)
    hit = pose(rest, sk, spine=Q.rx(-6.0), chest=Q.chain(Q.rx(-10.0), Q.rz(4.0)), neck=Q.rx(-6.0),
               head=Q.chain(Q.rx(-12.0), Q.ry(-8.0)), clavicle_l=Q.rz(6.0), clavicle_r=Q.rz(-6.0),
               arm_r=((-12.0, 2.0, 9.0), ELBOW_R_OUT), arm_l=((13.0, -2.0, 6.0), ELBOW_L_OUT))
    recoil = pose(rest, sk, spine=Q.rx(3.0), chest=Q.rx(2.0), head=Q.rx(2.0))
    return [(0.0, rest), (0.06, hit), (0.17, recoil), (0.3, rest)]


anim_cast_wand = _upper(_wand_keys)
anim_cast_bow = _upper(_bow_keys)
anim_cast_throw = _upper(_throw_keys)
anim_melee = _upper(_melee_keys)
anim_recharge = _upper(_recharge_keys)
anim_flinch = _upper(_flinch_keys)


# ===========================================================================
# Kneeling: plant and seal
# ===========================================================================

def _kneel(sk, lean: float = 0.0):
    """crouch_idle's legs (left foot forward, right knee down) under an upright torso."""
    rot, trans = M.anim_crouch_idle(sk, 0.0, 2.0)
    rot = {k: v for k, v in rot.items() if k.startswith(("thigh", "shin", "foot"))}
    rot.update(pelvis=Q.rx(10.0 + lean), spine=Q.rx(8.0 + lean), chest=Q.rx(4.0), neck=Q.rx(-4.0), head=Q.rx(-6.0))
    return rot, {"pelvis": (0.0, 13.5, -6.0)}


def _kneel_legs(sk, rot, trans):
    z_back = M._kneel_ankle_z(sk, rot, trans)
    rot = dict(rot)
    M.solve_leg(sk, rot, trans, "l", (4.6, M.ANKLE_HEIGHT, 6.5), 0.0)
    M.solve_leg(sk, rot, trans, "r", (-4.4, 5.0, z_back), 13.0)
    return rot, trans


def anim_plant(sk, t, dur):
    """Kneeling, both hands at the ground in front, working at something. Loops."""
    ph = 2.0 * math.pi * t / dur
    s = math.sin(ph)
    rot, trans = _kneel(sk, lean=4.0 + 2.0 * s)
    rot["neck"], rot["head"] = Q.rx(2.0), Q.chain(Q.rx(10.0), Q.ry(4.0 * math.sin(ph + 0.5)))
    trans = {"pelvis": (0.0, 13.5 - 0.3 * s, -6.0)}
    rot, trans = _kneel_legs(sk, rot, trans)
    for side, sgn in (("r", -1.0), ("l", 1.0)):
        k = math.sin(2.0 * ph + (0.0 if sgn > 0 else math.pi))
        wrist = np.array([sgn * 4.0 + 0.8 * k, 5.5 + 0.3 * k, 14.5 + 0.5 * k])
        _world_arm(sk, rot, trans, side, wrist, (sgn, -0.3, -0.4), ("aim", (sgn * -0.3, -0.8, 0.6), (0.0, 0.5, 1.0)))
    return rot, trans


def anim_seal(sk, t, dur):
    """Kneeling, both hands raised over a point in front, weaving in opposite circles. Loops."""
    ph = 2.0 * math.pi * t / dur
    rot, trans = _kneel(sk, lean=4.0)
    rot["head"] = Q.chain(Q.rx(10.0), Q.ry(3.0 * math.sin(ph)))
    trans = {"pelvis": (0.0, 13.5 + 0.2 * math.sin(2.0 * ph), -6.0)}
    rot, trans = _kneel_legs(sk, rot, trans)
    for side, sgn in (("r", -1.0), ("l", 1.0)):
        a = ph * 2.0 + (0.0 if sgn > 0 else math.pi)
        wrist = np.array([sgn * (4.0 + 1.6 * math.cos(a)), 33.0 + 2.0 * math.sin(a), 14.0 + 1.2 * math.cos(a)])
        _world_arm(sk, rot, trans, side, wrist, (sgn, -0.5, -0.3), ("aim", (sgn * -0.3, 0.2, 1.0), (0.0, 1.0, -0.4)))
    return rot, trans


def _world_arm(sk, rot, trans, side, wrist_world, elbow_chest, hand) -> None:
    """arm() with the wrist given in world space."""
    wr, wp = sk.fk(rot, trans)
    c = sk.index["chest"]
    local = Q.rotate(Q.conj(wr[c]), np.asarray(wrist_world, np.float64) - wp[c])
    arm(sk, rot, trans, side, local, elbow_chest, hand)


# ===========================================================================
# Deaths, victory, defeat
# ===========================================================================

def _death(direction: str):
    """A fall forward, to her left or to her right: hit, knees buckle, the body drops, a small
    bounce, still. (models.anim_death is the fall backward.)"""
    axis, away = {"front": ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0)), "left": ((0.0, 0.0, -1.0), (1.0, 0.0, 0.0)),
                  "right": ((0.0, 0.0, 1.0), (-1.0, 0.0, 0.0))}[direction]
    away = np.array(away)

    def lean(deg):
        return Q.axis_angle(axis, deg)

    @_cached
    def keys(sk):
        rest = _rest(sk)
        legs_crumple = dict(thigh_l=Q.rx(-30.0), thigh_r=Q.rx(-22.0), shin_l=Q.rx(48.0), shin_r=Q.rx(40.0),
                            foot_l=Q.rx(-10.0), foot_r=Q.rx(-10.0))
        if direction == "front":
            limp_arms = dict(upper_arm_l=Q.chain(Q.ry(-12.0), Q.rz(30.0)), forearm_l=Q.ry(-25.0),
                             upper_arm_r=Q.chain(Q.ry(10.0), Q.rz(-12.0)), forearm_r=Q.ry(15.0))
            flat_legs = dict(thigh_l=Q.rx(-8.0), thigh_r=Q.chain(Q.rz(-6.0), Q.rx(-16.0)), shin_l=Q.rx(12.0),
                             shin_r=Q.rx(30.0), foot_l=Q.rx(60.0), foot_r=Q.rx(50.0))
            head_last = Q.chain(Q.ry(70.0), Q.rx(-10.0))
        else:
            sgn = 1.0 if direction == "left" else -1.0
            # the arm she falls on reaches past her head along the floor, the other drapes forward
            under, over = (Q.rz(70.0 * sgn), Q.chain(Q.ry(40.0 * sgn), Q.rz(60.0 * sgn)))
            limp_arms = dict(upper_arm_l=under if sgn > 0 else over, forearm_l=Q.ry(-20.0 if sgn > 0 else -40.0),
                             upper_arm_r=over if sgn > 0 else under, forearm_r=Q.ry(40.0 if sgn > 0 else 20.0))
            flat_legs = dict(thigh_l=Q.rx(-35.0 if sgn > 0 else -15.0), thigh_r=Q.rx(-15.0 if sgn > 0 else -35.0),
                             shin_l=Q.rx(55.0 if sgn > 0 else 25.0), shin_r=Q.rx(25.0 if sgn > 0 else 55.0),
                             foot_l=Q.rx(20.0), foot_r=Q.rx(20.0))
            head_last = Q.chain(Q.rz(-15.0 * sgn), Q.rx(10.0))
        hit = pose(rest, pelvis=tuple(np.array((0.0, 37.6, 0.0)) - away * 0.8), chest=lean(-12.0), head=lean(-16.0),
                   neck=lean(-6.0), upper_arm_l=Q.chain(Q.rx(10.0), Q.rz(-40.0)), forearm_l=Q.ry(-30.0),
                   upper_arm_r=Q.chain(Q.rx(10.0), Q.rz(40.0)), forearm_r=Q.ry(30.0))
        hit[0]["pelvis"] = lean(-5.0)
        buckle = pose(rest, pelvis=tuple(np.array((0.0, 31.0, 0.0)) + away * 3.5), spine=lean(6.0), chest=lean(8.0),
                      neck=lean(4.0), head=lean(10.0), **legs_crumple,
                      upper_arm_l=Q.chain(Q.rx(20.0), Q.rz(-30.0)), forearm_l=Q.ry(-45.0),
                      upper_arm_r=Q.chain(Q.rx(20.0), Q.rz(30.0)), forearm_r=Q.ry(45.0))
        buckle[0]["pelvis"] = lean(14.0)
        fall = pose(rest, pelvis=tuple(np.array((0.0, 16.0, 0.0)) + away * 12.0), spine=lean(6.0), chest=lean(6.0),
                    neck=lean(-4.0), head=lean(-8.0), **legs_crumple, **limp_arms)
        fall[0]["pelvis"] = lean(60.0)
        impact = pose(rest, pelvis=tuple(np.array((0.0, 6.4, 0.0)) + away * 17.0), spine=Q.IDENTITY, chest=Q.IDENTITY,
                      neck=Q.IDENTITY, head=head_last, clavicle_l=Q.IDENTITY, clavicle_r=Q.IDENTITY,
                      hand_l=Q.IDENTITY, hand_r=Q.IDENTITY, **flat_legs, **limp_arms)
        impact[0]["pelvis"] = lean(90.0)
        bounce = (dict(impact[0]), {"pelvis": tuple(np.array(impact[1]["pelvis"]) + (0.0, 1.4, 0.0))})
        bounce[0]["pelvis"] = lean(86.0)
        return [(0.0, rest), (0.12, hit), (0.38, buckle), (0.78, fall), (0.95, impact), (1.04, bounce), (1.2, impact)]

    def anim(sk, t, dur):
        tk = t
        if 0.38 <= t <= 0.95:                          # gravity: faster toward the floor
            tk = 0.38 + 0.57 * ((t - 0.38) / 0.57) ** 1.6
        rot, trans = M._keyframed(keys(sk), tk)
        w = 1.0 - Q.ease((t - 0.6) / 0.22)             # the feet stay planted until the body tips over
        if w > 0.0:
            ik = plant(sk, rot, trans)[0]
            rot = dict(rot)
            for j in ("thigh_l", "shin_l", "foot_l", "thigh_r", "shin_r", "foot_r"):
                rot[j] = Q.slerp(rot.get(j, Q.IDENTITY), ik[j], w)
        return rot, trans
    return anim


anim_death_front = _death("front")
anim_death_left = _death("left")
anim_death_right = _death("right")


def _victory_keys(sk):
    rest = _rest(sk)
    crouch = pose(rest, sk, pelvis=(0.0, 35.5, -0.4), spine=Q.rx(8.0), chest=Q.rx(5.0), head=Q.rx(6.0),
                  arm_r=((-8.0, -4.0, 10.0), ELBOW_R_DOWN), arm_l=((9.0, -6.0, 8.0), ELBOW_L_DOWN))
    up = pose(rest, sk, pelvis=(0.4, 37.9, 0.2), spine=Q.rx(-3.0), chest=Q.chain(Q.rx(-7.0), Q.ry(-6.0)),
              neck=Q.rx(-4.0), head=Q.chain(Q.rx(-8.0), Q.rz(4.0)),
              arm_r=((-5.0, 25.0, 5.0), (-1.0, 0.0, -0.2), ("aim", (0.1, 1.0, 0.2), (-1.0, 0.0, 0.0))),
              arm_l=((9.0, -10.5, -0.5), (1.0, 0.2, -0.6), ("aim", (-0.4, -0.6, 0.6), (0.6, 0.0, -0.6))))
    settle = pose(up, sk, pelvis=(0.5, 37.6, 0.2), chest=Q.chain(Q.rx(-5.0), Q.ry(-8.0)), head=Q.chain(Q.rx(-4.0), Q.rz(6.0)),
                  arm_r=((-5.5, 24.0, 6.0), (-1.0, 0.0, -0.2), ("aim", (0.1, 1.0, 0.25), (-1.0, 0.0, 0.0))))
    return [(0.0, rest), (0.3, crouch), (0.75, up), (1.1, up), (1.6, settle), (2.5, settle)]


_victory_cached = _cached(_victory_keys)


def anim_victory(sk, t, dur):
    rot, trans = M._keyframed(_victory_cached(sk), t)
    return plant(sk, rot, trans)


@_cached
def _defeat_sag(sk):
    rest = _rest(sk)
    sag = pose(rest, sk, pelvis=(0.0, 36.6, -0.6), spine=Q.rx(10.0), chest=Q.rx(12.0), neck=Q.rx(10.0),
               head=Q.rx(18.0), clavicle_l=Q.rz(-6.0), clavicle_r=Q.rz(6.0),
               arm_r=((-9.0, -10.0, 5.0), (-0.6, -0.6, -0.6)), arm_l=((9.0, -12.0, 3.0), (0.6, -0.6, -0.6)))
    return sag


def anim_defeat(sk, t, dur):
    """Her shoulders drop, then she sinks to both knees, hands on her thighs, head bowed."""
    rest = _rest(sk)
    sag = _defeat_sag(sk)
    if t <= 0.9:
        rot, trans = M._keyframed([(0.0, rest), (0.9, sag)], t)
        return plant(sk, rot, trans)
    kneel = _defeat_kneel(sk)
    s = Q.ease((t - 0.9) / 0.9)
    rot, trans = M._pose_lerp(plant(sk, *sag), kneel, s)
    return rot, trans



@_cached
def _defeat_kneel(sk):
    """Both knees on the floor, sitting back on her heels."""
    rot, trans = pose(_rest(sk), sk, pelvis=(0.0, 12.5, -3.0))
    rot.update(pelvis=Q.rx(-6.0), spine=Q.rx(14.0), chest=Q.rx(14.0), neck=Q.rx(12.0), head=Q.rx(22.0),
               clavicle_l=Q.rz(-6.0), clavicle_r=Q.rz(6.0))
    for side, sgn in (("l", 1.0), ("r", -1.0)):
        leg(sk, rot, trans, side, (sgn * 4.6, 4.2, -13.0), 62.0, knee=(0.0, -0.3, 1.0))
    wr, wp = sk.fk(rot, trans)
    for side, sgn in (("l", 1.0), ("r", -1.0)):
        knee = wp[sk.index[f"shin_{side}"]]
        _world_arm(sk, rot, trans, side, knee + (sgn * 0.5, 3.4, -4.0), (sgn, -0.4, -0.6),
                   ("aim", (0.0, -0.5, 1.0), (sgn * 0.3, 1.0, 0.0)))
    return rot, trans


# ===========================================================================
# The list
# ===========================================================================

NEW_ANIMS = [
    # name, duration (s), loop, function
    ("idle_alt", 4.0, True, anim_idle_alt),
    ("walk_back", 1.0, True, anim_walk_back),
    ("run_back", 0.8, True, anim_run_back),
    ("strafe_left", 0.8, True, anim_strafe_left),
    ("strafe_right", 0.8, True, anim_strafe_right),
    ("crouch_walk", 1.2, True, anim_crouch_walk),
    ("fall", 0.6, True, anim_fall),
    ("land", 0.3, False, anim_land),
    ("cast_wand", 0.35, False, anim_cast_wand),
    ("cast_stream", 1.0, True, anim_cast_stream),
    ("cast_tome", 1.0, True, anim_cast_tome),
    ("cast_bow", 0.9, False, anim_cast_bow),
    ("cast_throw", 0.6, False, anim_cast_throw),
    ("melee", 0.45, False, anim_melee),
    ("recharge", 2.0, False, anim_recharge),
    ("flinch", 0.3, False, anim_flinch),
    ("plant", 2.0, True, anim_plant),
    ("seal", 2.0, True, anim_seal),
    ("death_front", 1.2, False, anim_death_front),
    ("death_left", 1.2, False, anim_death_left),
    ("death_right", 1.2, False, anim_death_right),
    ("victory", 2.5, False, anim_victory),
    ("defeat", 2.5, False, anim_defeat),
]
ANIMS = list(M.BLOCKOUT_ANIMS) + NEW_ANIMS
DEATHS = ("death", "death_front", "death_left", "death_right")
KNEELING = ("crouch_idle", "plant", "seal", "defeat")     # a hem may lie on the floor (characters/kit.py)


def _contacts(name: str, dur: float, g: M.Gait, reverse: bool = False) -> list:
    """footstep events where each foot touches down."""
    first = (1.0 - g.stance) % 1.0 if reverse else 0.0
    return [(name, round(((first + k * 0.5) % 1.0) * dur * FPS) % round(dur * FPS), "footstep") for k in (0, 1)]


NEW_EVENTS = (
    _contacts("walk_back", 1.0, WALK_BACK, True) + _contacts("run_back", 0.8, RUN_BACK, True)
    + _contacts("strafe_left", 0.8, STRAFE) + _contacts("strafe_right", 0.8, STRAFE)
    + _contacts("crouch_walk", 1.2, CROUCH)
    + [("land", 1, "footstep"),
       ("cast_wand", 4, "cast_release"), ("cast_stream", 0, "cast_release"), ("cast_tome", 0, "cast_release"),
       ("cast_bow", 19, "cast_release"), ("cast_throw", 9, "cast_release"), ("melee", 5, "cast_release"),
       ("death_front", 28, "body_drop"), ("death_left", 28, "body_drop"), ("death_right", 28, "body_drop")]
)
EVENTS = list(M.BLOCKOUT_EVENTS) + NEW_EVENTS
