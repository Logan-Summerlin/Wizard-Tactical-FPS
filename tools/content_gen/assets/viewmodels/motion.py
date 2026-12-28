"""Motion of the first-person viewmodels beyond posed keys (kit.keyframed): curves that pass their keys without a stop,
the held object keyed along a path of its own, what hangs from it as a pendulum, the left palm laid on a point."""

import math

import numpy as np

from .. import quat as Q
from . import kit as K

DOWN = np.array([0.0, -1.0, 0.0])


def flow(keys, t: float) -> np.ndarray:
    """Numbers keyed as [(time, values), ...] on a smooth curve that passes the keys without a stop, but rests where a
    value turns round and at both ends."""
    times = [k[0] for k in keys]
    values = np.array([np.atleast_1d(np.asarray(k[1], np.float64)) for k in keys])
    if t <= times[0]:
        return values[0]
    if t >= times[-1]:
        return values[-1]
    i = int(np.searchsorted(times, t, side="right")) - 1
    span = np.diff(times)
    slope = np.diff(values, axis=0) / span[:, None]
    speed = np.zeros_like(values)
    a, b = slope[:-1], slope[1:]
    speed[1:-1] = np.where(a * b > 0.0, 2.0 * a * b / np.where(a + b == 0.0, 1.0, a + b), 0.0)
    h, s = span[i], (t - times[i]) / span[i]
    return ((1.0 + 2.0 * s) * (1.0 - s) ** 2 * values[i] + s * (1.0 - s) ** 2 * h * speed[i]
            + s * s * (3.0 - 2.0 * s) * values[i + 1] + s * s * (s - 1.0) * h * speed[i + 1])


def hold(rig, grip, hand) -> K.Pose:
    """The arm and the fist that hold the staff with its grip point at `grip` (view space), turned by `hand`."""
    return K.held(rig, grip, Q.rotate(hand, rig.d), Q.rotate(hand, rig.side))


def path(rig, keys, t: float) -> K.Pose:
    """`hold` keyed as [(time, grip, aim, roll), ...]: the way the staff points and its turn about itself."""
    rows, last = [], Q.IDENTITY
    for time, grip, aim, roll in keys:
        hand = Q.chain(Q.axis_angle(aim, roll), Q.between(rig.d, aim))
        last = -hand if float(hand @ last) < 0.0 else hand
        rows.append((time, np.concatenate([grip, last])))
    row = flow(rows, t)
    return hold(rig, row[:3], Q.normalize(row[3:]))


def swinging(body, joint: str, length: float = 1.6, loose: float = 0.14, breeze: float = 0.0):
    """The clip `body` with a joint that hangs straight down in the bind pose: a pendulum `length` inches long, dragged
    along by the hand and at rest again at the clip's end. breeze: degrees it sways in a draught (for idle: it loops)."""
    swung: dict = {}

    def way(rig, dur) -> np.ndarray:
        step = 1.0 / 120.0
        times = np.arange(round(dur / step) + 1) * step
        eye = np.array([rig.frame(body(rig, t, dur), joint)[1] for t in times])
        for _ in range(3):
            eye[1:-1] = (eye[:-2] + 2.0 * eye[1:-1] + eye[2:]) / 4.0
        drag = -np.gradient(np.gradient(eye, step, axis=0), step, axis=0)
        drag *= np.minimum(1.0, 1100.0 / np.maximum(np.linalg.norm(drag, axis=1), 1e-6))[:, None]
        at, speed, out = DOWN.copy(), np.zeros(3), []
        for pull in drag:
            out.append(at)
            force = (pull + DOWN * 386.0) / length
            speed = speed + (force - 2.0 * loose * math.sqrt(386.0 / length) * speed) * step
            speed -= at * float(speed @ at)
            at = Q.normalize(at + speed * step)
        return np.array(out)

    def clip(rig, t, dur):
        if dur not in swung:
            swung[dur] = way(rig, dur)
        p = body(rig, t, dur)
        now = swung[dur][min(round(t * 120.0), len(swung[dur]) - 1)]
        rest = K.smooth((t - 0.6 * dur) / (0.4 * dur))
        wind = math.radians(breeze) * np.array([math.sin(4.0 * math.pi * t / dur) + 0.4 * math.sin(6.0 * math.pi * t / dur), 0.0,
                                                0.6 * math.sin(2.0 * math.pi * t / dur)])
        now = Q.normalize(now + (DOWN - now) * rest + wind)
        carrier = rig.frame(p, rig.sk.names[rig.sk.parents[rig.j(joint)]])[0]
        return K.merge(p, K.pose({joint: Q.mul(Q.conj(carrier), Q.between(DOWN, now))}))
    return clip


def left_on(rig, p, point, out, forearm, wrist=Q.IDENTITY, reach: float = 4.1) -> K.Pose:
    """The left arm placed so that its palm (or, with a `reach` of 6.3, its finger tips) lies on `point`, facing against
    `out`, the forearm along `forearm` (all in view space)."""
    _, wrist_at, along, palm, _ = K.LEFT_HAND_FRAME
    arm = Q.mul(Q.conj(rig.frame(p, "root")[0]), Q.turn(along, palm, forearm, -out))
    contact = wrist_at + along * reach + palm * float(np.interp(reach, (4.6, 6.2), (0.85, 1.9)))  # the fingers curl
    rot, move = K.left_reach(rig, p, contact, point, arm, wrist)
    return K.pose({"arm_l": rot["arm_l"], "hand_l": wrist}, {"arm_l": move["arm_l"]})
