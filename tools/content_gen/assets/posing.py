"""The animator's tools of the character clips (clips.py): arms and legs placed by inverse kinematics, key poses, and
the motion between them. A pose is (rotations by joint, translations by joint: the pelvis') of the blockout's skeleton;
she faces +Z, +X is her left, +Y up, in inches."""

import math

import numpy as np

from . import quat as Q

# How much later than the hips a joint moves, as a share of the clip: hips, then chest, then arm, then hand.
DRAG = {"spine": 0.004, "chest": 0.010, "clavicle": 0.014, "upper_arm": 0.018, "forearm": 0.032, "hand": 0.046,
        "neck": 0.018, "head": 0.028}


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


# ---- Limbs ----

def _two_bone(sk, rot: dict, trans: dict, upper: str, lower: str, end: str, target, pole, bend_bind) -> None:
    """Points upper and lower at `target` (world) with the middle joint toward `pole`."""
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


def arm(sk, rot: dict, trans: dict, side: str, wrist, elbow, hand=None, level: bool = False) -> None:
    """Places a wrist (inches from the chest joint) with the elbow toward a direction. hand: None (keeps the hand's
    rotation), a local quaternion, or (point, back): the fingers along `point`, the back of the hand facing `back`; a
    staff points where the fingers do, leaning to the thumb. Directions are the chest's, with `level` the world's."""
    wr, wp = sk.fk(rot, trans)
    c = sk.index["chest"]
    frame = Q.IDENTITY if level else wr[c]
    target = wp[c] + Q.rotate(frame, np.asarray(wrist, np.float64))
    _two_bone(sk, rot, trans, f"upper_arm_{side}", f"forearm_{side}", f"hand_{side}", target,
              Q.rotate(frame, np.asarray(elbow, np.float64)), (0.0, 0.0, 1.0))
    if hand is None:
        return
    if isinstance(hand, tuple):
        wr, _ = sk.fk(rot, trans)
        sgn = 1.0 if side == "l" else -1.0
        world = _align((sgn, 0.0, 0.0), (0.0, 1.0, 0.0), Q.rotate(frame, _unit(hand[0])),
                       Q.rotate(frame, _unit(hand[1])))
        hand = Q.mul(Q.conj(wr[sk.index[f"forearm_{side}"]]), world)
    rot[f"hand_{side}"] = Q.normalize(hand)


def world_arm(sk, rot, trans, side, wrist, elbow, hand) -> None:
    """arm() with the wrist and all directions given in the world."""
    _, wp = sk.fk(rot, trans)
    arm(sk, rot, trans, side, np.asarray(wrist, np.float64) - wp[sk.index["chest"]], elbow, hand, level=True)


def leg(sk, rot: dict, trans: dict, side: str, ankle, pitch: float = 0.0, yaw: float = 0.0, knee=None) -> None:
    """Places an ankle (world); the foot's world pitch (+ = toes down) and yaw (+ = toes to her left). The knee points
    where the toes do unless `knee` says otherwise."""
    if knee is None:
        knee = (math.sin(math.radians(yaw)), 0.0, math.cos(math.radians(yaw)))
    _two_bone(sk, rot, trans, f"thigh_{side}", f"shin_{side}", f"foot_{side}", ankle, knee, (0.0, 0.0, -1.0))
    wr, _ = sk.fk(rot, trans)
    world = Q.chain(wr[sk.index["root"]], Q.ry(yaw), Q.rx(pitch))
    rot[f"foot_{side}"] = Q.normalize(Q.mul(Q.conj(wr[sk.index[f"shin_{side}"]]), world))


# ---- Key poses ----

def pose(base: tuple, sk=None, arm_r=None, arm_l=None, pelvis=None, **joints) -> tuple:
    """A copy of `base` with joints replaced (local quaternions), the pelvis moved, and arms set by arm()."""
    rot, trans = dict(base[0]), dict(base[1])
    rot.update({j: Q.IDENTITY if q is None else q for j, q in joints.items()})
    if pelvis is not None:
        trans["pelvis"] = tuple(pelvis)
    for side, spec in (("r", arm_r), ("l", arm_l)):
        if spec is not None:
            arm(sk, rot, trans, side, *spec)
    return rot, trans


def cached(fn):
    """Key poses are solved once per skeleton (they do not depend on time)."""
    store = {}

    def keys(sk):
        k = id(sk)
        if k not in store:
            store[k] = (sk, fn(sk))
        return store[k][1]
    return keys


def blend(a: tuple, b: tuple, s: float) -> tuple:
    """The pose a share `s` of the way from a to b."""
    rot = {k: Q.slerp(a[0].get(k, Q.IDENTITY), b[0].get(k, Q.IDENTITY), s) for k in set(a[0]) | set(b[0])}
    trans = {}
    for k in set(a[1]) | set(b[1]):
        va, vb = (np.asarray(x.get(k, y.get(k)), np.float64) for x, y in ((a[1], b[1]), (b[1], a[1])))
        trans[k] = va + (vb - va) * s
    return rot, trans


HOLD = "hold"  # a key the motion comes to rest in


def _curve(times, values, holds, t: float) -> np.ndarray:
    """A smooth curve through the keys: it runs on through every key that is no hold."""
    if t <= times[0]:
        return values[0]
    if t >= times[-1]:
        return values[-1]
    i = next(k for k in range(1, len(times)) if t <= times[k]) - 1

    def slope(k):
        if k in (0, len(times) - 1) or holds[k]:
            return np.zeros_like(values[0])
        return (values[k + 1] - values[k - 1]) / (times[k + 1] - times[k - 1])
    h = times[i + 1] - times[i]
    s = (t - times[i]) / h
    return ((2 * s**3 - 3 * s**2 + 1) * values[i] + (s**3 - 2 * s**2 + s) * h * slope(i)
            + (3 * s**2 - 2 * s**3) * values[i + 1] + (s**3 - s**2) * h * slope(i + 1))


def flow(keys, t: float, drag: float = 1.0) -> tuple:
    """The motion through keys [(time, pose[, HOLD])] at `t`. Every joint follows its parent a little late (DRAG, times
    `drag`), so a blow starts in the hips and the hand whips after; all are in the last pose at the last key."""
    times = [k[0] for k in keys]
    holds = [len(k) > 2 for k in keys]
    dur = times[-1]
    late = dur * drag * min(1.0, max(0.0, (dur - t) / (0.25 * dur)))
    rot = {}
    for joint in sorted(set().union(*(k[1][0] for k in keys))):
        qs = [np.asarray(k[1][0].get(joint, Q.IDENTITY), np.float64) for k in keys]
        for i in range(1, len(qs)):
            if float(np.dot(qs[i], qs[i - 1])) < 0.0:
                qs[i] = -qs[i]
        kind = joint[:-2] if joint.endswith(("_l", "_r")) else joint
        rot[joint] = Q.normalize(_curve(times, qs, holds, t - late * DRAG.get(kind, 0.0)))
    hips = [np.asarray(k[1][1]["pelvis"], np.float64) for k in keys]
    return rot, {"pelvis": _curve(times, hips, holds, t)}
