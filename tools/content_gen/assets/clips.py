"""The thirty clips every character on the blockout's skeleton plays: standing, running in four directions, in the air,
the upper-body actions of each focus class, kneeling actions, deaths and the end of a round. They are staged like drawn
animation: a pose with a clear line, a wind-up before the action, the body leading and the hand trailing, a held
accent, and a settle back into the stance. The server takes its hit boxes from the first frame of idle, run and
crouch_idle (game/shared/hitbox.cpp), so those frames stay close to an upright body."""

import math
from dataclasses import dataclass

import numpy as np

from . import models as M, quat as Q
from .posing import HOLD, arm, blend, cached, flow, leg, pose, world_arm

FPS = M.FPS
ANKLE = M.ANKLE_HEIGHT
# Directions, reused by the poses below.
ELBOW_R_DOWN, ELBOW_L_DOWN = (-0.5, -1.0, -0.4), (0.5, -1.0, -0.4)
ELBOW_R_OUT, ELBOW_L_OUT = (-1.0, -0.4, -0.3), (1.0, -0.4, -0.3)
UP, FWD, LEFT, RIGHT = (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (1.0, 0.0, 0.0), (-1.0, 0.0, 0.0)


def _wave(t: float, dur: float, late: float = 0.0, times: int = 1) -> float:
    """A sine over the clip, `late` (a share of its period) behind."""
    return math.sin(2.0 * math.pi * (times * t / dur - late))


# ---- Standing ----

STAND_L, STAND_R = (5.0, ANKLE, -3.0), (-4.4, ANKLE, 3.6)   # the ankles: the focus side leads
TURN_L, TURN_R = 30.0, -6.0                                 # which way the toes point


def _plant(sk, rot: dict, trans: dict, pitch: float = 0.0) -> tuple:
    """Feet on the floor in the stance, the heels raised by `pitch`."""
    rot = dict(rot)
    for side, (x, _, z), yaw in (("l", STAND_L, TURN_L), ("r", STAND_R, TURN_R)):
        leg(sk, rot, trans, side, (x, M.ankle_floor(pitch), z), pitch, yaw)
    return rot, trans


def _stance(sk, breath: float = 0.0, sway: float = 0.0, focus: float = 0.0, free: float = 0.0) -> tuple:
    """The ready stance: weight on the back leg, the focus shoulder forward, the focus raised, the free hand open at
    her side. The arguments (-1 .. 1) are the phases of its slow life."""
    rot = {
        "pelvis": Q.chain(Q.ry(17.0), Q.rz(-2.0 - 0.8 * sway)),
        "spine": Q.chain(Q.ry(-6.0), Q.rx(3.0 + 0.8 * breath), Q.rz(1.5 + 0.6 * sway)),
        "chest": Q.chain(Q.ry(-6.0), Q.rx(-2.5 - 1.6 * breath), Q.rz(1.5)),
        "neck": Q.chain(Q.ry(-3.0), Q.rx(1.0 + 0.8 * breath)),
        "head": Q.chain(Q.ry(-2.0 + 1.0 * sway), Q.rx(-1.5), Q.rz(1.5 - 0.8 * sway)),
        "clavicle_l": Q.rz(1.0 + 1.8 * breath), "clavicle_r": Q.rz(-1.0 - 1.8 * breath),
    }
    trans = {"pelvis": (0.6 + 0.35 * sway, 37.25 + 0.16 * breath, -0.3)}
    arm(sk, rot, trans, "r", (-8.2 + 0.2 * sway, -2.4 + 0.55 * focus, 13.2 + 0.2 * breath), ELBOW_R_DOWN,
        ((0.10, 0.34 + 0.03 * focus, 1.0), (-1.0, 0.10, 0.10)))
    arm(sk, rot, trans, "l", (12.2 + 0.3 * free, -9.0 + 0.4 * free, 3.4 - 0.3 * free), (0.7, -0.3, -0.7),
        ((0.18, -1.0, 0.42 + 0.05 * free), (1.0, 0.25, 0.1)))
    return _plant(sk, rot, trans)


@cached
def _rest(sk) -> tuple:
    """The stance at rest: where every action starts and ends."""
    return _stance(sk)


def anim_idle(sk, t, dur):
    def life(late):  # nothing moves at the start, whatever its delay
        return _wave(t, dur, late) - _wave(0.0, dur, late)
    return _stance(sk, life(0.0), life(0.14), 0.7 * life(0.12), 0.7 * life(0.2))


@cached
def _idle_alt_keys(sk):
    rest = _rest(sk)
    # a look round over the shifted hip, then the focus goes to her shoulder and back into the guard
    glance = pose(rest, sk, pelvis=(1.3, 37.2, -0.6), spine=Q.chain(Q.ry(-2.0), Q.rx(2.0), Q.rz(3.0)),
                  chest=Q.chain(Q.ry(4.0), Q.rx(-2.0), Q.rz(3.0)), neck=Q.ry(10.0),
                  head=Q.chain(Q.ry(24.0), Q.rz(-5.0), Q.rx(2.0)),
                  arm_r=((-8.6, -4.6, 12.4), ELBOW_R_DOWN, ((0.1, 0.1, 1.0), (-1.0, 0.1, 0.1))))
    swing = pose(rest, sk, pelvis=(-0.4, 37.0, 0.2), chest=Q.chain(Q.ry(-10.0), Q.rx(-3.0)),
                 head=Q.chain(Q.ry(8.0), Q.rx(3.0)),
                 arm_r=((-9.5, 2.0, 13.5), ELBOW_R_OUT, ((0.0, 1.0, 0.3), (-1.0, 0.0, 0.0))))
    shoulder = pose(rest, sk, pelvis=(-1.2, 37.25, -0.2), spine=Q.chain(Q.ry(-6.0), Q.rx(1.0), Q.rz(-2.0)),
                    chest=Q.chain(Q.ry(-10.0), Q.rx(-4.0), Q.rz(-2.0)), neck=Q.ry(-2.0),
                    head=Q.chain(Q.ry(4.0), Q.rz(6.0), Q.rx(-3.0)),
                    arm_r=((-8.8, 5.6, 9.4), (-0.6, -1.0, 0.1), ((-0.1, 1.0, -0.75), (-1.0, 0.0, 0.2))),
                    arm_l=((9.6, -9.6, -0.6), (1.0, 0.1, -0.6), ((-0.5, -0.6, 0.5), (0.6, 0.1, -0.6))))
    look = pose(shoulder, sk, pelvis=(-1.2, 37.35, -0.2), head=Q.chain(Q.ry(-20.0), Q.rz(3.0), Q.rx(-1.0)),
                neck=Q.ry(-8.0))
    return [(0.0, rest), (0.6, glance, HOLD), (1.15, glance), (1.5, swing), (1.85, shoulder, HOLD), (2.4, look, HOLD),
            (3.1, look), (3.55, swing), (4.0, rest)]


def anim_idle_alt(sk, t, dur):
    rot, trans = flow(_idle_alt_keys(sk), t)
    rot = dict(rot)
    rot["chest"] = Q.mul(rot["chest"], Q.rx(-1.2 * _wave(t, 2.0)))
    return _plant(sk, rot, trans)


# ---- Gaits ----

@dataclass(frozen=True)
class Gait:
    """A cycle of two steps. The path of a foot: planted for `stance` of the cycle from `ahead` to `behind` of the hips,
    then the heel swings up by `kick` and the knee drives forward."""
    ahead: float
    behind: float
    stance: float
    kick: float       # height of the ankle as it passes the hips
    push: float       # degrees the foot rolls over its ball as it leaves
    height: float     # of the hips
    bob: float
    lean: float
    twist: float      # degrees hips and shoulders turn against each other
    width: float = 3.4

    def foot(self, phase: float) -> tuple:
        """Distance ahead of the hips, height of the ankle, pitch of the foot."""
        q = phase / self.stance
        if q < 1.0:
            strike = -16.0 * max(0.0, 1.0 - q / 0.22)
            pitch = strike + self.push * max(0.0, (q - 0.55) / 0.45) ** 1.6
            return self.ahead - (self.ahead + self.behind) * q, M.ankle_floor(pitch), pitch
        q = (phase - self.stance) / (1.0 - self.stance)
        off, land = M.ankle_floor(self.push), M.ankle_floor(-16.0)
        keys = [(0.0, (-self.behind, off, self.push)),
                (0.22, (-self.behind * 0.94, off + 0.72 * (self.kick - off), self.push + 0.34 * self.kick)),
                (0.50, (-0.05 * self.behind, self.kick, 0.45 * self.push)),
                (0.78, (0.92 * self.ahead, land + 0.45 * (self.kick - land), -8.0)), (1.0, (self.ahead, land, -16.0))]
        # the foot arrives and leaves at the speed of the floor
        floor = -(self.ahead + self.behind) / self.stance * (1.0 - self.stance)
        times = [k for k, _ in keys]
        v = [np.asarray(p, np.float64) for _, p in keys]
        i = next(k for k in range(1, len(times)) if q <= times[k] + 1e-9) - 1

        def slope(k):
            if k in (0, len(times) - 1):
                return np.array([0.35 * floor, 0.0, 0.0])
            return (v[k + 1] - v[k - 1]) / (times[k + 1] - times[k - 1])
        h = times[i + 1] - times[i]
        s = (q - times[i]) / h
        z, y, pitch = ((2 * s**3 - 3 * s**2 + 1) * v[i] + (s**3 - 2 * s**2 + s) * h * slope(i)
                       + (3 * s**2 - 2 * s**3) * v[i + 1] + (s**3 - s**2) * h * slope(i + 1))
        return z, max(y, M.ankle_floor(pitch)), pitch


WALK = Gait(ahead=11.0, behind=11.0, stance=0.56, kick=7.0, push=34.0, height=36.6, bob=0.7, lean=5.0, twist=7.0)
RUN = Gait(ahead=12.5, behind=16.5, stance=0.34, kick=15.0, push=52.0, height=36.2, bob=1.4, lean=17.0, twist=11.0,
           width=2.8)
WALK_BACK = Gait(ahead=9.5, behind=9.5, stance=0.58, kick=6.5, push=24.0, height=36.4, bob=0.6, lean=2.0, twist=5.0)
RUN_BACK = Gait(ahead=12.0, behind=12.0, stance=0.38, kick=10.0, push=30.0, height=34.6, bob=1.1, lean=7.0, twist=7.0)
STRAFE = Gait(ahead=13.0, behind=14.0, stance=0.36, kick=11.0, push=40.0, height=35.0, bob=1.2, lean=8.0, twist=5.0,
              width=2.6)
CROUCH = Gait(ahead=9.5, behind=9.5, stance=0.60, kick=6.5, push=26.0, height=20.0, bob=0.5, lean=30.0, twist=4.0,
              width=4.6)


def _legs(sk, rot: dict, trans: dict, g: Gait, p: float, way: float = 0.0, toes: float = 0.0) -> None:
    """Both legs at phase p, travelling `way` degrees to the left of where she looks, the toes turned by `toes`."""
    along = np.array([math.sin(math.radians(way)), 0.0, math.cos(math.radians(way))])
    across = np.array([along[2], 0.0, -along[0]])  # to the left of the way she goes
    hips = np.asarray(trans["pelvis"]) * (1.0, 0.0, 1.0)
    for side, sgn, shift in (("l", 1.0, 0.0), ("r", -1.0, 0.5)):
        z, y, pitch = g.foot((p + shift) % 1.0)
        ankle = hips + along * z + across * (sgn * g.width) + (0.0, y, 0.0)
        leg(sk, rot, trans, side, ankle, pitch * math.cos(math.radians(way - toes)), toes + sgn * 4.0)


def _guard(sk, rot, trans, bounce: float = 0.0, pump: float = 0.0) -> None:
    """The focus held ready before her whatever the body does (directions of the world)."""
    arm(sk, rot, trans, "r", (-8.4 - 0.3 * pump, -2.2 + bounce, 13.4 + 1.6 * pump), ELBOW_R_DOWN,
        ((0.12, 0.30 + 0.05 * bounce, 1.0), (-1.0, 0.10, 0.10)), level=True)


def _swing_free_arm(sk, rot, trans, swing: float, reach: float) -> None:
    """The free arm drives against the leg: swing 1 is the elbow thrown back, -1 the fist before her chest."""
    s = 0.5 + 0.5 * swing
    front, back = np.array([8.2, -2.0, 9.5 * reach]), np.array([12.6, -6.5, -6.5 * reach])
    wrist = front + (back - front) * s + np.array([1.6, -2.4, 0.0]) * 4.0 * s * (1.0 - s)
    arm(sk, rot, trans, "l", wrist, (0.7, -0.6 + 0.5 * s, -0.7),
        ((-0.25, 0.5 - 0.9 * s, 1.0 - 0.4 * s), (1.0, 0.3, 0.0)))


def _stride(sk, t: float, dur: float, g: Gait, reach: float, back: bool = False) -> tuple:
    """Forward or backward: hips and shoulders turn against each other, the chest leads the lean, the head stays."""
    p = (t / dur) % 1.0
    if back:
        p = (1.0 - p) % 1.0
    ph = 2.0 * math.pi * p
    turn, drop = math.cos(ph), math.sin(ph)     # left foot ahead at 1, left hip up while it carries her
    low = math.cos(4.0 * math.pi * (p - 0.5 * g.stance))
    rot = {
        "pelvis": Q.chain(Q.ry(-g.twist * turn), Q.rx(g.lean * 0.45), Q.rz(2.4 * drop)),
        "spine": Q.chain(Q.rx(g.lean * 0.35 + 1.2 * low), Q.ry(g.twist * 0.8 * turn), Q.rz(-1.6 * drop)),
        "chest": Q.chain(Q.rx(g.lean * 0.20), Q.ry(g.twist * 0.9 * turn), Q.rz(-1.4 * drop)),
        "neck": Q.chain(Q.rx(-g.lean * 0.35), Q.ry(-g.twist * 0.4 * turn)),
        "head": Q.chain(Q.rx(-g.lean * 0.45 - 1.4 * low), Q.ry(-g.twist * 0.3 * turn), Q.rz(0.6 * drop)),
        "clavicle_l": Q.chain(Q.ry(3.0 * turn), Q.rz(-1.0 * low)), "clavicle_r": Q.chain(Q.ry(3.0 * turn),
                                                                                      Q.rz(1.0 * low)),
    }
    trans = {"pelvis": (0.5 * drop, g.height - g.bob * low, 0.0)}
    _legs(sk, rot, trans, g, p)
    late = math.cos(4.0 * math.pi * (p - 0.5 * g.stance) - 0.9)  # the arms come down after the body
    _guard(sk, rot, trans, bounce=-0.75 * g.bob * late, pump=-turn * reach)
    _swing_free_arm(sk, rot, trans, turn, reach)
    return rot, trans


def anim_walk(sk, t, dur):
    return _stride(sk, t, dur, WALK, 0.55)


def anim_run(sk, t, dur):
    return _stride(sk, t, dur, RUN, 1.0)


def anim_walk_back(sk, t, dur):
    return _stride(sk, t, dur, WALK_BACK, 0.4, back=True)


def anim_run_back(sk, t, dur):
    return _stride(sk, t, dur, RUN_BACK, 0.6, back=True)


def _strafe(sk, t: float, dur: float, side: float) -> tuple:
    """Running sideways (side 1: to her left): the hips face half the way she goes, the chest keeps the aim."""
    g = STRAFE
    p = (t / dur) % 1.0
    ph = 2.0 * math.pi * p
    turn, low = math.cos(ph), math.cos(4.0 * math.pi * (p - 0.5 * g.stance))
    hips = side * 48.0
    rot = {
        "pelvis": Q.chain(Q.rz(-side * g.lean * 0.6), Q.ry(hips - g.twist * turn), Q.rx(4.0)),
        "spine": Q.chain(Q.ry(-0.42 * hips + 0.6 * g.twist * turn), Q.rx(3.0 + 1.2 * low)),
        "chest": Q.chain(Q.ry(-0.42 * hips + 0.4 * g.twist * turn), Q.rx(2.0)),
        "neck": Q.chain(Q.ry(-0.10 * hips), Q.rx(-3.0)),
        "head": Q.chain(Q.ry(-0.06 * hips), Q.rx(-4.0 - 1.4 * low), Q.rz(side * g.lean * 0.5)),
        "clavicle_l": Q.ry(2.0 * turn), "clavicle_r": Q.ry(2.0 * turn),
    }
    trans = {"pelvis": (0.0, g.height - g.bob * low, 0.0)}
    _legs(sk, rot, trans, g, p, way=side * 90.0, toes=side * 62.0)
    late = math.cos(4.0 * math.pi * (p - 0.5 * g.stance) - 0.9)
    _guard(sk, rot, trans, bounce=-0.75 * g.bob * late, pump=0.3 * turn)
    arm(sk, rot, trans, "l", (12.4, -4.6 - 0.8 * late, 3.6 - 3.0 * turn), ELBOW_L_OUT,
        ((0.15, -0.2, 1.0), (1.0, 0.4, 0.0)))
    return rot, trans


def anim_strafe_left(sk, t, dur):
    return _strafe(sk, t, dur, 1.0)


def anim_strafe_right(sk, t, dur):
    return _strafe(sk, t, dur, -1.0)


def anim_crouch_walk(sk, t, dur):
    """Stalking: folded low over bent knees, the head level, the focus steady."""
    g = CROUCH
    p = (t / dur) % 1.0
    ph = 2.0 * math.pi * p
    turn, low = math.cos(ph), math.cos(4.0 * math.pi * (p - 0.5 * g.stance))
    rot = {
        "pelvis": Q.chain(Q.ry(-g.twist * turn), Q.rx(g.lean * 0.7), Q.rz(2.0 * math.sin(ph))),
        "spine": Q.chain(Q.rx(g.lean * 0.6), Q.ry(g.twist * 0.8 * turn)),
        "chest": Q.chain(Q.rx(g.lean * 0.4), Q.ry(g.twist * 0.5 * turn)),
        "neck": Q.rx(-g.lean * 0.7), "head": Q.chain(Q.rx(-g.lean * 0.85), Q.rz(1.0 * math.sin(ph))),
        "clavicle_l": Q.ry(2.0 * turn), "clavicle_r": Q.ry(2.0 * turn),
    }
    trans = {"pelvis": (0.0, g.height - g.bob * low, -6.0)}
    _legs(sk, rot, trans, g, p)
    arm(sk, rot, trans, "r", (-8.4, -5.0 - 0.3 * low, 12.6), ELBOW_R_OUT, ((0.10, 0.34, 1.0), (-1.0, 0.1, 0.1)),
        level=True)
    arm(sk, rot, trans, "l", (12.0, -8.6 - 0.3 * low, 5.0 - 2.0 * turn), ELBOW_L_OUT,
        ((0.1, -0.7, 0.9), (1.0, 0.4, 0.2)),
        level=True)
    return rot, trans


def anim_crouch_idle(sk, t, dur):
    """One knee down, hunched forward so the head stays close to the 36-unit crouched hull; the focus on guard."""
    b = _wave(t, dur)
    rot = {
        "pelvis": Q.rx(22.0), "spine": Q.rx(20.0 + 0.8 * b), "chest": Q.rx(16.0 - 1.6 * b), "neck": Q.rx(-24.0),
        "head": Q.rx(-30.0 + 0.6 * b), "clavicle_l": Q.rz(1.4 * b), "clavicle_r": Q.rz(-1.4 * b),
    }
    trans = {"pelvis": (0.0, 12.5 + 0.2 * b, -6.0)}
    _kneel_legs(sk, rot, trans)
    late = _wave(t, dur, 0.12) - _wave(0.0, dur, 0.12)
    arm(sk, rot, trans, "r", (-8.6, -5.6 + 0.35 * late, 11.6), ELBOW_R_OUT, ((0.10, 0.36, 1.0), (-1.0, 0.1, 0.1)),
        level=True)
    arm(sk, rot, trans, "l", (9.4, -12.2 + 0.2 * late, 8.0), ELBOW_L_OUT, ((-0.2, -0.5, 1.0), (0.4, 1.0, 0.2)),
        level=True)
    return rot, trans


@cached
def _back_ankle(sk) -> float:
    """How far behind the hips the right ankle is when that knee rests on the floor (its joint 2.8 in up)."""
    trans = {"pelvis": (0.0, 12.5, -6.0)}

    def height(z):
        rot = {"pelvis": Q.rx(22.0)}
        leg(sk, rot, trans, "r", (-4.4, 5.0, float(z)), 13.0)
        return abs(float(sk.fk(rot, trans)[1][sk.index["shin_r"]][1]) - 2.8)
    return min(np.linspace(-4.0, -20.0, 65), key=height)


def _kneel_legs(sk, rot: dict, trans: dict) -> None:
    """The left foot planted forward, the right knee on the floor with the toes tucked under."""
    leg(sk, rot, trans, "l", (4.6, ANKLE, 6.5))
    leg(sk, rot, trans, "r", (-4.4, 5.0, _back_ankle(sk)), 13.0)


# ---- In the air ----

def anim_fall(sk, t, dur):
    """Airborne: one knee up, the other leg trailing, the arms spread; everything drifts. Loops."""
    s, c = _wave(t, dur), _wave(t, dur, -0.25)
    rot = {
        "pelvis": Q.chain(Q.ry(8.0), Q.rx(6.0 + 2.0 * s)), "spine": Q.chain(Q.ry(-4.0), Q.rx(4.0 + 2.0 * c)),
        "chest": Q.chain(Q.ry(-4.0), Q.rx(-5.0 - 1.5 * s)), "neck": Q.rx(1.0), "head": Q.rx(-3.0 + 2.5 * s),
        "clavicle_l": Q.rz(9.0 + 3.0 * s), "clavicle_r": Q.rz(-7.0 - 3.0 * s),
    }
    trans = {"pelvis": (0.0, 40.0 + 0.7 * s, 0.0)}
    leg(sk, rot, trans, "r", (-4.2, 19.5 + 1.6 * s, 7.0 + 1.0 * c), 16.0, -4.0)
    leg(sk, rot, trans, "l", (4.6, 13.5 - 1.6 * s, -7.0 - 1.2 * c), 42.0, 8.0)
    arm(sk, rot, trans, "r", (-12.0, 3.4 + 1.0 * s, 12.5), ELBOW_R_OUT, ((0.0, 0.6, 1.0), (-1.0, 0.3, 0.1)))
    arm(sk, rot, trans, "l", (17.5, 9.5 + 1.4 * s, -1.5 + 0.8 * c), (0.3, -0.6, -0.9),
        ((1.0, 0.45 + 0.2 * s, -0.1), (-0.3, 1.0, 0.0)))
    return rot, trans


@cached
def _jump_keys(sk):
    rest = _rest(sk)
    dip = pose(rest, sk, pelvis=(0.2, 32.6, -1.6), spine=Q.chain(Q.ry(-4.0), Q.rx(13.0)), chest=Q.chain(Q.ry(-4.0),
               Q.rx(7.0)), neck=Q.rx(-6.0), head=Q.rx(-10.0),
               arm_r=((-9.0, -6.5, 10.0), ELBOW_R_DOWN, ((0.05, 0.1, 1.0), (-1.0, 0.1, 0.1))),
               arm_l=((11.5, -8.0, -8.0), (0.8, 0.1, -0.8), ((0.3, -0.8, -0.6), (1.0, 0.3, 0.0))))
    spring = pose(rest, sk, pelvis=(0.0, 41.5, 1.2), spine=Q.rx(-3.0), chest=Q.chain(Q.ry(-6.0), Q.rx(-8.0)),
                  neck=Q.rx(-2.0), head=Q.rx(-5.0),
                  arm_r=((-9.5, 3.0, 14.5), ELBOW_R_OUT, ((0.0, 0.8, 1.0), (-1.0, 0.1, 0.1))),
                  arm_l=((17.0, 9.0, 4.0), (0.6, -0.5, -0.6), ((0.7, 1.0, 0.1), (0.0, 0.4, -1.0))))
    return [(0.0, rest), (0.07, dip, HOLD), (0.16, spring), (0.4, anim_fall(sk, 0.0, 0.6))]


def anim_jump(sk, t, dur):
    """A quick dip, then she springs off the balls of her feet, one knee driving up."""
    rot, trans = flow(_jump_keys(sk), t, drag=0.5)
    if t <= 0.16:
        return _plant(sk, rot, trans, pitch=46.0 * Q.ease((t - 0.09) / 0.07))
    return rot, trans


@cached
def _land_keys(sk):
    rest = _rest(sk)
    air = anim_fall(sk, 0.0, 0.6)
    touch = pose(air, sk, pelvis=(0.0, 36.6, 0.0))
    dip = pose(rest, sk, pelvis=(0.4, 29.0, -2.0), spine=Q.chain(Q.ry(-4.0), Q.rx(15.0)),
               chest=Q.chain(Q.ry(-6.0), Q.rx(8.0)), neck=Q.rx(-6.0), head=Q.rx(-13.0),
               arm_r=((-9.5, -5.0, 12.0), ELBOW_R_OUT, ((0.1, 0.1, 1.0), (-1.0, 0.1, 0.1))),
               arm_l=((15.5, -5.5, 1.5), (0.6, 0.2, -0.8), ((0.8, -0.7, 0.3), (0.4, 1.0, 0.0))))
    return [(0.0, air), (0.04, touch), (0.11, dip, HOLD), (0.3, rest)]


def anim_land(sk, t, dur):
    """The feet hit, the knees take it, the arms balance, she rises into the stance."""
    rot, trans = flow(_land_keys(sk), t, drag=0.5)
    down = _plant(sk, rot, trans)
    return blend((rot, trans), down, Q.ease(t / 0.04)) if t < 0.04 else down


# ---- Actions of the upper body (the legs keep walking under them) ----

def _acted(keys_fn, drag: float = 1.0):
    """A clip of key poses."""
    keys = cached(keys_fn)

    def anim(sk, t, dur):
        return flow(keys(sk), t, drag)
    return anim


def _body(yaw: float, bow: float, tilt: float = 0.0, look: float = 0.0) -> dict:
    """Spine, chest, neck and head: turned by `yaw` and bowed by `bow` in all, the face kept to the front (plus `look`);
    `tilt` leans to her right."""
    return dict(spine=Q.chain(Q.ry(-6.0 + 0.35 * yaw), Q.rx(3.0 + 0.5 * bow), Q.rz(1.5 + 0.5 * tilt)),
                chest=Q.chain(Q.ry(-6.0 + 0.65 * yaw), Q.rx(-2.5 + 0.5 * bow), Q.rz(1.5 + 0.5 * tilt)),
                neck=Q.chain(Q.ry(-3.0 - 0.45 * yaw), Q.rx(1.0 - 0.35 * bow)),
                head=Q.chain(Q.ry(-2.0 - 0.5 * yaw + look), Q.rx(-1.5 - 0.5 * bow), Q.rz(1.5 - 0.6 * tilt)))


def _cast_keys(sk):
    """A staff: swept back over the shoulder, hurled forward with the whole body, held, recovered."""
    rest = _rest(sk)
    wind = pose(rest, sk, **_body(-26.0, -7.0, 4.0), clavicle_r=Q.chain(Q.ry(10.0), Q.rz(-8.0)),
                arm_r=((-13.5, 8.5, 2.0), (-1.0, -0.2, -0.5), ((0.1, 1.0, -0.15), (-1.0, 0.1, 0.3))),
                arm_l=((6.5, 4.0, 16.0), ELBOW_L_DOWN, ((-0.1, 0.5, 1.0), (0.5, 0.9, 0.0))))
    thrust = pose(rest, sk, **_body(30.0, 15.0, -4.0), clavicle_r=Q.chain(Q.ry(-14.0), Q.rz(-3.0)),
                  arm_r=((-3.5, 6.0, 25.5), (-0.8, -0.6, 0.0), ((0.12, -0.62, 1.0), (-1.0, 0.0, 0.1))),
                  arm_l=((14.5, -2.0, -9.0), (0.6, 0.4, -0.7), ((0.8, -0.2, -0.7), (0.3, 1.0, 0.0))))
    hold = pose(thrust, sk, **_body(24.0, 11.0, -3.0),
                arm_r=((-4.2, 7.4, 23.6), (-0.8, -0.6, 0.0), ((0.12, -0.34, 1.0), (-1.0, 0.0, 0.1))),
                arm_l=((14.2, -4.0, -6.0), (0.6, 0.3, -0.7), ((0.8, -0.5, -0.4), (0.3, 1.0, 0.0))))
    return [(0.0, rest), (0.1, wind, HOLD), (0.18, thrust, HOLD), (0.34, hold), (0.6, rest)]


def _wand_keys(sk):
    """A wand: cocked beside her ear, whipped forward from the elbow, kicked up by the shot."""
    rest = _rest(sk)
    cock = pose(rest, sk, **_body(-14.0, -4.0, 2.0), clavicle_r=Q.rz(-6.0),
                arm_r=((-9.0, 9.5, 8.0), (-1.0, -0.5, -0.1), ((0.05, 1.0, -0.25), (-1.0, 0.0, 0.1))),
                arm_l=((10.5, -5.0, 8.0), ELBOW_L_OUT))
    whip = pose(rest, sk, **_body(18.0, 7.0, -2.0), clavicle_r=Q.ry(-10.0),
                arm_r=((-4.6, 5.4, 24.0), (-0.8, -0.7, 0.0), ((0.10, -0.30, 1.0), (-1.0, 0.0, 0.1))),
                arm_l=((13.5, -7.0, -2.0), (0.9, 0.2, -0.6)))
    kick = pose(whip, sk, **_body(10.0, 1.0, -1.0),
                arm_r=((-5.2, 8.0, 20.5), (-0.8, -0.7, 0.0), ((0.08, 0.55, 1.0), (-1.0, 0.0, 0.1))))
    return [(0.0, rest), (0.065, cock, HOLD), (0.13, whip), (0.2, kick), (0.35, rest)]


def anim_cast_stream(sk, t, dur):
    """Braced behind the focus in both hands, pushing the stream out against its shaking. Loops."""
    shake = 0.8 * _wave(t, dur, 0.0, 7) + 0.5 * _wave(t, dur, 0.17, 11)
    push = _wave(t, dur, 0.0, 2)
    b = _body(16.0 + 1.2 * push, 13.0 + 1.2 * _wave(t, dur), -2.0)
    rot, trans = pose(_rest(sk), clavicle_l=Q.chain(Q.ry(10.0), Q.rz(3.0)), clavicle_r=Q.chain(Q.ry(-10.0), Q.rz(-3.0)),
                      **b)
    rot["chest"] = Q.mul(rot["chest"], Q.chain(Q.rx(0.5 * shake), Q.rz(0.4 * shake)))
    rot["head"] = Q.mul(rot["head"], Q.rx(-0.5 * shake))
    arm(sk, rot, trans, "r", (-4.0, 3.6 + 0.35 * shake, 19.4 + 0.7 * push), (-1.0, -0.5, -0.2),
        ((0.10, -0.32 + 0.012 * shake, 1.0), (-0.9, 0.45, 0.0)))
    arm(sk, rot, trans, "l", (4.4, 2.0 - 0.3 * shake, 18.4 + 0.7 * push), (1.0, -0.5, -0.2),
        ((-0.55, 0.45, 1.0), (0.6, -0.1, 0.4)))
    return rot, trans


def anim_cast_tome(sk, t, dur):
    """The focus hand holds the book up and flat before her chest; the other sweeps over its pages, turns up at the end
    of the line and comes back in an arc. Loops."""
    s, up = 0.5 - 0.5 * math.cos(2.0 * math.pi * t / dur), max(0.0, _wave(t, dur, 0.5))
    rot, trans = pose(_rest(sk), clavicle_l=Q.chain(Q.ry(6.0), Q.rz(3.0)), **_body(-8.0 + 12.0 * s, 4.0, 3.0 - 5.0 * s))
    rot["head"] = Q.mul(rot["head"], Q.chain(Q.rx(10.0), Q.ry(-6.0 + 10.0 * s)))
    arm(sk, rot, trans, "r", (-6.5, 2.6 + 0.4 * _wave(t, dur, 0.1), 11.0), (-1.0, -0.6, -0.3), (LEFT, (0.0, 1.0, 0.25)))
    arm(sk, rot, trans, "l", (-4.4 + 9.6 * s, 7.6 + 3.4 * up, 18.0 - 2.0 * s - 1.5 * up), (1.0, -0.4 + 0.4 * up, -0.3),
        ((-0.8 + 0.5 * s, -0.25 + 0.7 * up, 1.0), (0.0, 1.0, 0.2 - 0.6 * up)))
    return rot, trans


def _bow_keys(sk):
    """The focus hand holds the bow out upright; the other nocks, draws past her cheek with the whole back, and springs
    open behind her at the loose."""
    rest = _rest(sk)
    side_on = dict(spine=Q.chain(Q.ry(4.0), Q.rx(1.0)), chest=Q.chain(Q.ry(20.0), Q.rx(-2.0)), neck=Q.ry(-16.0),
                   head=Q.chain(Q.ry(-24.0), Q.rz(3.0)))
    open_ = dict(side_on, spine=Q.chain(Q.ry(7.0), Q.rx(-2.0)), chest=Q.chain(Q.ry(27.0), Q.rx(-5.0)),
                 head=Q.chain(Q.ry(-30.0), Q.rz(4.0)))
    out = (-1.0, -0.3, -0.2)
    nock = pose(rest, sk, **side_on, arm_r=((-6.0, 4.0, 18.5), out, (FWD, RIGHT)),
                arm_l=((-1.5, 4.0, 15.0), (1.0, -0.3, -0.2), ((-0.5, 0.1, 1.0), (0.4, 1.0, 0.0))))
    drawn = pose(rest, sk, **open_, clavicle_l=Q.ry(-12.0), clavicle_r=Q.ry(-6.0),
                 arm_r=((-6.5, 7.6, 24.0), out, (FWD, RIGHT)),
                 arm_l=((3.6, 9.6, 3.0), (1.0, 0.25, -0.8), ((-0.4, 0.1, 1.0), (0.2, 1.0, 0.0))))
    loose = pose(drawn, sk, chest=Q.chain(Q.ry(31.0), Q.rx(-7.0)), clavicle_l=Q.ry(-16.0),
                 arm_r=((-7.0, 7.0, 24.5), out, ((0.0, -0.2, 1.0), RIGHT)),
                 arm_l=((15.5, 11.0, -6.0), (0.8, 0.1, -0.6), ((0.9, 0.4, -0.5), (0.0, 1.0, 0.3))))
    return [(0.0, rest), (0.17, nock), (0.42, drawn, HOLD), (0.6, drawn, HOLD), (0.655, loose), (0.74, loose),
            (0.9, rest)]


def _throw_keys(sk):
    """The free arm winds up behind her head, the chest opens, then everything whips over the front."""
    rest = _rest(sk)
    wind = pose(rest, sk, **_body(30.0, -10.0, -6.0), clavicle_l=Q.chain(Q.ry(-10.0), Q.rz(10.0)),
                arm_l=((13.0, 14.0, -9.0), (1.0, 0.3, 0.3), ((0.1, 0.9, -0.7), (1.0, 0.2, -0.2))),
                arm_r=((-8.0, 3.0, 17.0), ELBOW_R_DOWN))
    release = pose(rest, sk, **_body(-22.0, 14.0, 6.0), clavicle_l=Q.chain(Q.ry(14.0), Q.rz(6.0)),
                   arm_l=((5.5, 12.5, 20.5), (1.0, 0.3, -0.2), ((-0.1, 0.1, 1.0), (0.1, 1.0, 0.0))),
                   arm_r=((-13.5, -3.0, 3.0), ELBOW_R_OUT))
    follow = pose(rest, sk, **_body(-34.0, 20.0, 8.0), clavicle_l=Q.ry(14.0),
                  arm_l=((-3.5, -5.0, 14.5), (1.0, -0.1, -0.1), ((-0.7, -0.8, 0.4), (0.3, 1.0, 0.3))),
                  arm_r=((-14.0, -5.0, -3.0), ELBOW_R_OUT))
    return [(0.0, rest), (0.18, wind, HOLD), (0.29, release), (0.38, follow), (0.6, rest)]


def _melee_keys(sk):
    """A cut from over the shoulder down across the body, the hips first."""
    rest = _rest(sk)
    lift = pose(rest, sk, **_body(-28.0, -8.0, 6.0), clavicle_r=Q.chain(Q.ry(10.0), Q.rz(-12.0)),
                arm_r=((-13.0, 14.5, -1.0), (-1.0, 0.3, 0.2), ((0.0, 0.8, -0.8), (-1.0, 0.3, 0.0))),
                arm_l=((8.0, 0.5, 14.0), ELBOW_L_DOWN))
    cut = pose(rest, sk, **_body(18.0, 14.0, -5.0), clavicle_r=Q.ry(-12.0),
               arm_r=((-1.0, 4.5, 23.0), (-1.0, -0.2, 0.0), ((0.55, -0.15, 1.0), (-0.6, 0.8, 0.4))),
               arm_l=((14.0, -5.0, -3.0), ELBOW_L_OUT))
    through = pose(rest, sk, **_body(38.0, 18.0, -9.0), clavicle_r=Q.ry(-12.0),
                   arm_r=((11.0, -5.5, 14.5), (-0.8, -0.3, 0.6), ((1.0, -0.7, 0.1), (-0.2, 0.7, 0.8))),
                   arm_l=((14.0, -6.0, -8.0), ELBOW_L_OUT))
    return [(0.0, rest), (0.09, lift, HOLD), (0.165, cut), (0.235, through, HOLD), (0.45, rest)]


def _recharge_keys(sk):
    """The focus is lifted before her face, the free hand gathers light low, draws it up the shaft in two strokes and
    sets it with a snap."""
    rest = _rest(sk)
    raised = dict(arm_r=((-4.5, 8.0, 13.0), (-1.0, -0.6, -0.1), ((0.05, 0.75, 0.8), (-1.0, 0.0, 0.1))))
    gather = pose(rest, sk, **_body(6.0, 4.0, -3.0), **raised,
                  arm_l=((11.0, -7.0, 10.0), ELBOW_L_OUT, ((-0.2, -0.2, 1.0), (0.3, -1.0, 0.0))))
    low = pose(rest, sk, **_body(-4.0, 3.0), **raised,
               arm_l=((0.5, 5.5, 16.0), (1.0, -0.6, -0.2), ((-0.7, 0.6, 0.5), (0.2, 0.0, 1.0))))
    high = pose(rest, sk, **_body(-10.0, -6.0, 3.0, look=4.0), **raised, clavicle_l=Q.rz(8.0),
                arm_l=((0.5, 14.0, 16.5), (1.0, -0.5, -0.2), ((-0.5, 0.9, 0.4), (0.2, -0.2, 1.0))))
    away = pose(rest, sk, **_body(8.0, -4.0, -2.0), **raised,
                arm_l=((11.0, 12.0, 13.0), (1.0, -0.3, -0.3), ((0.4, 0.6, 0.6), (0.8, 0.2, -0.4))))
    snap = pose(rest, sk, **_body(16.0, 7.0, -2.0),
                arm_r=((-6.0, 3.0, 19.0), ELBOW_R_DOWN, ((0.10, 0.20, 1.0), (-1.0, 0.1, 0.1))),
                arm_l=((13.5, -3.0, 0.0), ELBOW_L_OUT))
    return [(0.0, rest), (0.28, gather, HOLD), (0.5, low), (0.78, high, HOLD), (0.95, away), (1.12, low),
            (1.4, high, HOLD), (1.62, snap, HOLD), (2.0, rest)]


def _flinch_keys(sk):
    rest = _rest(sk)
    hit = pose(rest, sk, **_body(-12.0, -20.0, 7.0), clavicle_l=Q.rz(10.0), clavicle_r=Q.rz(-10.0),
               arm_r=((-13.0, 1.0, 9.5), ELBOW_R_OUT), arm_l=((14.5, 1.0, 7.5), ELBOW_L_OUT))
    hit[0]["head"] = Q.chain(Q.rx(-14.0), Q.ry(-10.0), Q.rz(-7.0))
    curl = pose(rest, sk, **_body(6.0, 9.0, -3.0), arm_l=((9.5, -3.0, 9.0), ELBOW_L_OUT))
    return [(0.0, rest), (0.05, hit), (0.16, curl), (0.3, rest)]


# ---- Kneeling ----

def _kneeling(sk, lean: float, breath: float) -> tuple:
    """On one knee (crouch_idle's legs) under an upright back."""
    rot = {"pelvis": Q.rx(12.0 + lean), "spine": Q.rx(9.0 + lean), "chest": Q.rx(5.0), "neck": Q.rx(-2.0),
           "head": Q.rx(8.0)}
    trans = {"pelvis": (0.0, 13.5 + 0.3 * breath, -6.0)}
    _kneel_legs(sk, rot, trans)
    return rot, trans


def anim_plant(sk, t, dur):
    """Both hands at the ground, pressing the seed in and drawing the ring round it in turn. Loops."""
    s = _wave(t, dur)
    rot, trans = _kneeling(sk, 5.0 + 2.5 * s, -s)
    rot["chest"] = Q.chain(Q.rx(5.0), Q.ry(7.0 * _wave(t, dur, 0.1, 2)))
    rot["head"] = Q.chain(Q.rx(12.0), Q.ry(-5.0 * _wave(t, dur, 0.15, 2)))
    for side, sgn, late in (("r", -1.0, 0.0), ("l", 1.0, 0.5)):
        a = 2.0 * math.pi * (2.0 * t / dur + late)
        wrist = (sgn * 4.2 + 1.6 * math.cos(a), 6.2 + 1.3 * max(0.0, math.sin(a)), 14.6 + 1.6 * math.sin(a))
        world_arm(sk, rot, trans, side, wrist, (sgn, -0.2, -0.4), ((sgn * -0.3, -0.8, 0.6), (0.0, 0.5, 1.0)))
    return rot, trans


def anim_seal(sk, t, dur):
    """Both hands weave a sign over the rift: wide opposite circles, the palms turned down on it. Loops."""
    rot, trans = _kneeling(sk, 4.0 + 1.0 * _wave(t, dur, 0.0, 2), _wave(t, dur, 0.2, 2))
    rot["chest"] = Q.chain(Q.rx(5.0), Q.ry(5.0 * _wave(t, dur)), Q.rz(2.0 * _wave(t, dur, 0.25)))
    rot["head"] = Q.chain(Q.rx(10.0), Q.ry(-4.0 * _wave(t, dur, 0.05)))
    for side, sgn, late in (("r", -1.0, 0.0), ("l", 1.0, 0.5)):
        a = 2.0 * math.pi * (2.0 * t / dur + late)
        wrist = (sgn * (5.4 + 3.2 * math.cos(a)), 32.0 + 4.0 * math.sin(a), 14.5 + 1.6 * math.cos(a))
        world_arm(sk, rot, trans, side, wrist, (sgn, -0.3, -0.3),
                  ((sgn * -0.25, 0.25 + 0.3 * math.sin(a), 1.0), (sgn * 0.3, 1.0, -0.4)))
    return rot, trans


# ---- Deaths ----

FALLS = {  # which way she falls: (axis of the fall, direction on the floor)
    "back": ((-1.0, 0.0, 0.0), (0.0, 0.0, -1.0)), "front": ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0)),
    "left": ((0.0, 0.0, -1.0), (1.0, 0.0, 0.0)), "right": ((0.0, 0.0, 1.0), (-1.0, 0.0, 0.0))}


def _lying(way: str) -> dict:
    """The limbs once she is down: nothing straight, nothing alike."""
    if way == "front":
        return dict(upper_arm_l=Q.chain(Q.ry(8.0), Q.rz(26.0)), forearm_l=Q.rz(58.0), hand_l=None,
                    upper_arm_r=Q.chain(Q.ry(-8.0), Q.rz(30.0)), forearm_r=Q.rz(-24.0), hand_r=None,
                    thigh_l=Q.rx(2.0), shin_l=Q.rx(6.0), foot_l=Q.rx(62.0), thigh_r=Q.chain(Q.rz(-14.0), Q.rx(-3.0)),
                    shin_r=Q.rx(34.0), foot_r=Q.rx(48.0), neck=Q.ry(12.0), head=Q.chain(Q.ry(58.0), Q.rx(-10.0)))
    if way == "back":
        return dict(upper_arm_l=Q.chain(Q.rx(4.0), Q.ry(12.0), Q.rz(26.0)), forearm_l=Q.ry(-48.0), hand_l=Q.rz(-14.0),
                    upper_arm_r=Q.chain(Q.rx(4.0), Q.rz(22.0)), forearm_r=Q.ry(30.0), hand_r=Q.rx(10.0),
                    thigh_l=Q.chain(Q.rz(8.0), Q.rx(-46.0)), shin_l=Q.rx(74.0), foot_l=Q.rx(26.0),
                    thigh_r=Q.chain(Q.rz(-5.0), Q.rx(-8.0)), shin_r=Q.rx(12.0), foot_r=Q.rx(22.0),
                    neck=Q.rx(4.0), head=Q.chain(Q.ry(34.0), Q.rx(4.0)))
    s = 1.0 if way == "left" else -1.0
    # the arm she falls on reaches past her head along the floor, the other drapes forward
    under, over = Q.rz(97.0 * s), Q.chain(Q.ry(42.0 * s), Q.rz(-18.0 * s))
    near, far = ("l", "r") if s > 0.0 else ("r", "l")
    return {f"upper_arm_{near}": under, f"forearm_{near}": Q.chain(Q.ry(-30.0 * s), Q.rz(4.0 * s)),
            f"hand_{near}": None,
            f"upper_arm_{far}": over, f"forearm_{far}": Q.ry(34.0 * s), f"hand_{far}": None,
            f"thigh_{near}": Q.rx(-14.0), f"shin_{near}": Q.rx(24.0), f"foot_{near}": Q.rx(24.0),
            f"thigh_{far}": Q.rx(-42.0), f"shin_{far}": Q.rx(66.0), f"foot_{far}": Q.rx(20.0),
            "neck": Q.rz(-8.0 * s), "head": Q.chain(Q.rz(-14.0 * s), Q.rx(12.0))}


def _death_keys(sk, way: str) -> list:
    axis, away = FALLS[way]
    away = np.asarray(away)
    rest = _rest(sk)

    def lean(deg):
        return Q.axis_angle(axis, deg)

    def at(height, along, tilt, base=rest, **joints):
        p = pose(base, sk, pelvis=np.array([0.0, height, 0.0]) + away * along, **joints)
        p[0]["pelvis"] = Q.mul(lean(tilt), Q.ry(17.0 * (1.0 - min(1.0, abs(tilt) / 60.0))))
        return p
    slack = dict(thigh_l=Q.rx(-52.0), shin_l=Q.rx(88.0), foot_l=Q.rx(-8.0), thigh_r=Q.rx(-40.0), shin_r=Q.rx(78.0),
                 foot_r=Q.rx(-4.0))
    thrown = dict(upper_arm_l=Q.chain(Q.rx(-24.0), Q.rz(-8.0)), forearm_l=Q.ry(-50.0), hand_l=Q.rz(30.0),
                  upper_arm_r=Q.chain(Q.rx(-24.0), Q.rz(10.0)), forearm_r=Q.ry(56.0), hand_r=Q.rz(-30.0))
    limp = dict(upper_arm_l=Q.chain(Q.rx(24.0), Q.rz(-52.0)), forearm_l=Q.ry(-24.0), hand_l=Q.rz(-34.0),
                upper_arm_r=Q.chain(Q.rx(24.0), Q.rz(52.0)), forearm_r=Q.ry(30.0), hand_r=Q.rz(34.0))
    down = dict(_lying(way), spine=None, chest=None, clavicle_l=None, clavicle_r=None)
    # the blow bends her round it, the head last; the knees go; she tips over them, lands, bounces, lies still
    hit = at(37.0, -1.0, -7.0, spine=lean(-10.0), chest=lean(-16.0), neck=lean(-8.0), head=lean(-18.0), **thrown)
    buckle = at(27.0, 2.0, 12.0, spine=lean(10.0), chest=lean(8.0), neck=lean(10.0), head=lean(16.0), **limp, **slack)
    fall = at(14.5, 11.0, 58.0, spine=lean(9.0), chest=lean(6.0), neck=lean(-4.0), head=lean(-12.0), **slack, **thrown)
    height = {"front": 6.4, "back": 5.6}.get(way, 6.6)
    impact = at(height, 17.0, 90.0, **down)
    bounce = (dict(impact[0]), {"pelvis": np.asarray(impact[1]["pelvis"]) + (0.0, 1.5, 0.0) + away * 0.6})
    bounce[0]["pelvis"] = lean(85.0)
    still = (dict(impact[0]), {"pelvis": np.asarray(impact[1]["pelvis"]) + away * 0.8})
    return [(0.0, rest), (0.09, hit, HOLD), (0.4, buckle), (0.74, fall), (0.94, impact), (1.03, bounce), (1.2, still)]


def _death(way: str):
    """Hit, the knees give, the body tips over them and drops, one small bounce."""
    @cached
    def keys(sk):
        return _death_keys(sk, way)

    def anim(sk, t, dur):
        rot, trans = flow(keys(sk), t, drag=1.3)
        w = 1.0 - Q.ease((t - 0.5) / 0.24)  # the feet stay planted until the body tips over
        if w > 0.0:
            planted = _plant(sk, rot, trans, pitch=24.0 * Q.ease((t - 0.2) / 0.3))[0]
            for j in ("thigh_l", "shin_l", "foot_l", "thigh_r", "shin_r", "foot_r"):
                rot[j] = Q.slerp(rot.get(j, Q.IDENTITY), planted[j], w)
        return rot, trans
    return anim


# ---- The end of a round ----

@cached
def _victory_keys(sk):
    rest = _rest(sk)
    crouch = pose(rest, sk, pelvis=(0.4, 31.5, -1.4), **_body(-10.0, 24.0),
                  arm_r=((-7.0, -5.5, 9.0), ELBOW_R_DOWN, ((0.3, -0.2, 1.0), (-1.0, 0.2, 0.0))),
                  arm_l=((9.0, -8.0, 7.0), ELBOW_L_DOWN))
    raised = (-1.0, 0.0, -0.2)
    leap = pose(rest, sk, pelvis=(0.0, 48.5, 0.5), **_body(-12.0, -14.0, 3.0), clavicle_r=Q.rz(-14.0),
                arm_r=((-6.0, 24.0, 4.5), raised, ((0.0, 1.0, 0.1), (-1.0, 0.0, 0.0))),
                arm_l=((13.0, 9.0, 8.0), ELBOW_L_OUT, ((0.2, 1.0, 0.2), (0.7, 0.0, -0.7))),
                thigh_r=Q.rx(-64.0), shin_r=Q.rx(92.0), foot_r=Q.rx(26.0),
                thigh_l=Q.chain(Q.rz(4.0), Q.rx(8.0)), shin_l=Q.rx(46.0), foot_l=Q.rx(34.0))
    down = pose(rest, sk, pelvis=(0.8, 33.0, -0.8), **_body(-6.0, 10.0, 2.0),
                arm_r=((-6.4, 21.0, 8.0), raised, ((0.1, 1.0, 0.4), (-1.0, 0.0, 0.0))),
                arm_l=((11.0, -9.0, 2.0), (1.0, 0.1, -0.6)))
    proud = pose(rest, sk, pelvis=(1.4, 37.4, -0.2), **_body(-8.0, -9.0, 5.0, look=6.0), clavicle_r=Q.rz(-10.0),
                 arm_r=((-6.0, 24.4, 5.0), raised, ((0.0, 1.0, 0.25), (-1.0, 0.0, 0.0))),
                 arm_l=((10.0, -9.8, -0.6), (1.0, 0.15, -0.6), ((-0.5, -0.6, 0.6), (0.6, 0.1, -0.6))))
    breathe = pose(proud, sk, pelvis=(1.5, 37.1, -0.2), **_body(-10.0, -6.0, 6.0, look=6.0), clavicle_r=Q.rz(-8.0),
                   arm_r=((-6.4, 23.6, 6.0), raised, ((0.0, 1.0, 0.32), (-1.0, 0.0, 0.0))))
    return [(0.0, rest), (0.22, crouch, HOLD), (0.48, leap), (0.74, down), (1.05, proud), (1.6, breathe, HOLD),
            (2.5, proud)]


def anim_victory(sk, t, dur):
    """She gathers herself, leaps with the focus thrown up, lands and stands proud with a hand on her hip."""
    rot, trans = flow(_victory_keys(sk), t, drag=0.4)
    air = Q.ease((t - 0.28) / 0.1) * (1.0 - Q.ease((t - 0.6) / 0.1))
    if air >= 1.0:
        return rot, trans
    ground = _plant(sk, rot, trans, pitch=40.0 * Q.ease((t - 0.24) / 0.08) * (1.0 if t < 0.5 else 0.0))
    return blend(ground, (rot, trans), air)


@cached
def _defeat_keys(sk):
    rest = _rest(sk)
    sag = pose(rest, sk, pelvis=(0.4, 35.4, -0.8), **_body(4.0, 24.0, -3.0), clavicle_l=Q.rz(-7.0),
               clavicle_r=Q.rz(7.0), arm_r=((-9.0, -10.5, 6.0), (-0.6, -0.6, -0.6)),
               arm_l=((9.0, -12.0, 4.0), (0.6, -0.6, -0.6)))
    sag[0]["head"] = Q.rx(20.0)
    kneel = _both_knees(sk)
    drop = blend(_plant(sk, *sag), kneel, 0.55)
    bowed = (dict(kneel[0], spine=Q.rx(17.0), chest=Q.rx(17.0), head=Q.rx(27.0)), kneel[1])
    return [(0.0, rest), (0.75, sag, HOLD), (1.15, drop), (1.45, kneel), (1.9, bowed, HOLD), (2.5, bowed)]


def anim_defeat(sk, t, dur):
    """Her shoulders drop, her knees give way, she sits back on her heels with a bowed head."""
    rot, trans = flow(_defeat_keys(sk), t, drag=0.5)
    return blend(_plant(sk, rot, trans), (rot, trans), Q.ease((t - 0.7) / 0.35))


@cached
def _both_knees(sk) -> tuple:
    """Both knees on the floor, sitting back on her heels over tucked toes, the hands on her thighs."""
    rot, trans = pose(_rest(sk), pelvis=(0.0, 14.5, -7.0))
    rot.update(pelvis=Q.rx(-6.0), spine=Q.rx(14.0), chest=Q.rx(14.0), neck=Q.rx(12.0), head=Q.rx(22.0),
               clavicle_l=Q.rz(-6.0), clavicle_r=Q.rz(6.0))
    for side, sgn in (("l", 1.0), ("r", -1.0)):
        leg(sk, rot, trans, side, (sgn * 4.6, M.ankle_floor(50.0), -10.5), 50.0, knee=(0.0, -0.3, 1.0))
    _, wp = sk.fk(rot, trans)
    for side, sgn in (("l", 1.0), ("r", -1.0)):
        knee = wp[sk.index[f"shin_{side}"]]
        world_arm(sk, rot, trans, side, knee + (sgn * 0.5, 3.4, -4.0), (sgn, -0.4, -0.6),
                  ((0.0, -0.5, 1.0), (sgn * 0.3, 1.0, 0.0)))
    return rot, trans


# ---- The table ----

ANIMS = [
    # name, duration (s), loop, function
    ("idle", 2.0, True, anim_idle),
    ("walk", 0.8, True, anim_walk),
    ("run", 0.6, True, anim_run),
    ("crouch_idle", 2.0, True, anim_crouch_idle),
    ("cast", 0.6, False, _acted(_cast_keys)),
    ("death", 1.2, False, _death("back")),
    ("jump", 0.4, False, anim_jump),
    ("idle_alt", 4.0, True, anim_idle_alt),
    ("walk_back", 0.8, True, anim_walk_back),
    ("run_back", 0.6, True, anim_run_back),
    ("strafe_left", 0.6, True, anim_strafe_left),
    ("strafe_right", 0.6, True, anim_strafe_right),
    ("crouch_walk", 0.9, True, anim_crouch_walk),
    ("fall", 0.6, True, anim_fall),
    ("land", 0.3, False, anim_land),
    ("cast_wand", 0.35, False, _acted(_wand_keys, drag=0.6)),
    ("cast_stream", 1.0, True, anim_cast_stream),
    ("cast_tome", 1.0, True, anim_cast_tome),
    ("cast_bow", 0.9, False, _acted(_bow_keys, drag=0.5)),
    ("cast_throw", 0.6, False, _acted(_throw_keys)),
    ("melee", 0.45, False, _acted(_melee_keys)),
    ("recharge", 2.0, False, _acted(_recharge_keys, drag=0.4)),
    ("flinch", 0.3, False, _acted(_flinch_keys)),
    ("plant", 2.0, True, anim_plant),
    ("seal", 2.0, True, anim_seal),
    ("death_front", 1.2, False, _death("front")),
    ("death_left", 1.2, False, _death("left")),
    ("death_right", 1.2, False, _death("right")),
    ("victory", 2.5, False, anim_victory),
    ("defeat", 2.5, False, anim_defeat),
]
DEATHS = ("death", "death_front", "death_left", "death_right")
KNEELING = ("crouch_idle", "plant", "seal", "defeat")  # a hem may lie on the floor (characters/kit.py)


def _contacts(name: str, dur: float, back: float = 0.0) -> list:
    """footstep events where each foot touches down (`back`: the planted share of a gait played backward)."""
    first = (1.0 - back) % 1.0
    return [(name, round(((first + k * 0.5) % 1.0) * dur * FPS) % round(dur * FPS), "footstep") for k in (0, 1)]


EVENTS = [
    *_contacts("walk", 0.8), *_contacts("run", 0.6), *_contacts("walk_back", 0.8, WALK_BACK.stance),
    *_contacts("run_back", 0.6, RUN_BACK.stance), *_contacts("strafe_left", 0.6), *_contacts("strafe_right", 0.6),
    *_contacts("crouch_walk", 0.9),
    ("land", 1, "footstep"), ("cast", 6, "cast_release"), ("cast_wand", 4, "cast_release"),
    ("cast_stream", 0, "cast_release"), ("cast_tome", 0, "cast_release"), ("cast_bow", 19, "cast_release"),
    ("cast_throw", 9, "cast_release"), ("melee", 5, "cast_release"), *((death, 28, "body_drop") for death in DEATHS)]
