"""Skeleton and animation of the roster characters: the blockout's 20 joints and the shared clips (so hit boxes,
attachments and clip names agree on every model), the joints of the hem, and each character's own swinging joints."""

import math
from dataclasses import dataclass

import numpy as np

from .. import clips as CL, models as M, quat as Q

FPS = M.FPS
MAX_JOINTS = 48  # gmdl::kMaxBones
BASE_NAMES = tuple(j[0] for j in M.BLOCKOUT_JOINTS)
# Joints a STANCE may turn: the legs are placed by IK and the pelvis carries them.
STANCE_JOINTS = ("spine", "chest", "neck", "head", "clavicle_l", "clavicle_r", "upper_arm_l", "upper_arm_r",
                 "forearm_l", "forearm_r", "hand_l", "hand_r")
STANCE_LIMIT_DEG = 25.0  # the picture has to stay on the blockout's hit boxes
# The joints a long hem hangs on: a row from the left foot to the right one, so that the cloth between two crossing feet
# stays between them (a vertex has two joints at most). They follow the feet with half their roll.
HEM = tuple(f"hem_{k}" for k in range(5))
HEM_ROLL = 0.5
SUBSTEPS = 3
SETTLE_FRAMES = 45                    # a one-shot clip starts with its cloth at rest in the first pose
LOOP_PASSES = 3                       # a loop is recorded on its third pass, when the swing repeats

# Spheres that swinging joints stay out of: (joint, centre offset from the joint, radius).
BODY_SPHERES = (("head", (0.0, 3.4, 0.0), 4.5), ("chest", (0.0, 2.5, 0.3), 6.0), ("spine", (0.0, 1.5, 0.0), 4.9),
                ("pelvis", (0.0, -0.5, 0.0), 6.3))


@dataclass(frozen=True)
class Dangle:
    """How a joint swings."""
    tip: tuple | None = None
    stiffness: float = 60.0
    damping: float = 6.0
    hang: float = 0.6
    limit: float = 70.0
    radius: float = 0.8


@dataclass
class Rig:
    sk: M.Skeleton                    # the blockout's joints, then the character's own
    base: M.Skeleton                  # the blockout's joints alone
    dangles: dict                     # joint name -> (Dangle, bind tip position)

    def j(self, name: str) -> int:
        return self.sk.index[name]

    def pos(self, name: str) -> np.ndarray:
        return self.sk.world[self.sk.index[name]]


def make_rig(mod) -> Rig:
    """The character's skeleton. mod.JOINTS: [(name, parent, bind position, Dangle or None)]."""
    extra = list(getattr(mod, "JOINTS", []))
    feet = {n: np.asarray(pos) for n, _, pos in M.BLOCKOUT_JOINTS if n in ("foot_l", "foot_r")}
    hem = [(n, "pelvis", tuple(feet["foot_l"] + (feet["foot_r"] - feet["foot_l"]) * k / (len(HEM) - 1)))
           for k, n in enumerate(HEM)]
    spec = list(M.BLOCKOUT_JOINTS) + hem + [(n, p, pos) for n, p, pos, _ in extra]
    names = [s[0] for s in spec]
    if len(set(names)) != len(names):
        raise ValueError(f"{mod.NAME}: duplicate joint names")
    if len(names) > MAX_JOINTS:
        raise ValueError(f"{mod.NAME}: {len(names)} joints (the engine holds {MAX_JOINTS})")
    for n, p, _, _ in extra:
        if p not in names[:names.index(n)]:
            raise ValueError(f"{mod.NAME}: joint {n} must come after its parent {p}")
    sk = M.make_skeleton(spec)
    dangles = {}
    for n, _, _, dangle in extra:
        if dangle is None:
            continue
        tip = dangle.tip
        if tip is None:
            kids = [c for c, p, _, _ in extra if p == n]
            if not kids:
                raise ValueError(f"{mod.NAME}: joint {n} swings but has neither a tip nor a child")
            tip = sk.world[sk.index[kids[0]]]
        tip = np.asarray(tip, np.float64)
        if np.linalg.norm(tip - sk.world[sk.index[n]]) < 0.2:
            raise ValueError(f"{mod.NAME}: joint {n}: the tip is on the joint")
        dangles[n] = (dangle, tip)
    return Rig(sk, M.make_skeleton(M.BLOCKOUT_JOINTS), dangles)


def _stance(mod) -> dict:
    stance = dict(getattr(mod, "STANCE", {}))
    for name, q in stance.items():
        if name not in STANCE_JOINTS:
            raise ValueError(f"{mod.NAME}: STANCE may turn {', '.join(STANCE_JOINTS)}; not {name}")
        if Q.angle_deg(q, Q.IDENTITY) > STANCE_LIMIT_DEG:
            raise ValueError(f"{mod.NAME}: STANCE turns {name} more than {STANCE_LIMIT_DEG:g} degrees")
    return stance


def _frame_times(dur: float) -> list[float]:
    whole = int(math.floor(dur * FPS + 1e-6))
    times = [i / FPS for i in range(whole + 1)]
    if dur - times[-1] > 1e-6:
        times.append(dur)
    return times


def _base_frames(rig: Rig, hit_mesh, stance: dict, name: str, dur: float, loop: bool, func) -> list:
    """(rot, trans) of the blockout's joints at every sampled time."""
    frames = []
    times = _frame_times(dur)
    for i, t in enumerate(times):
        pose = func(rig.base, 0.0 if loop and i == len(times) - 1 else t, dur)
        rot, trans = M.ground_clamp(rig.base, hit_mesh, *pose)
        rot = dict(rot)
        if name not in CL.DEATHS:
            for joint, q in stance.items():
                rot[joint] = Q.normalize(Q.mul(rot.get(joint, Q.IDENTITY), q))
        frames.append(_hang_hem(rig.base, rot, dict(trans)))
    return frames


def _hang_hem(sk: M.Skeleton, rot: dict, trans: dict) -> tuple:
    """The pose with the joints of HEM between its feet."""
    wr, wp = sk.fk(rot, trans)
    hips, left, right = (sk.index[n] for n in ("pelvis", "foot_l", "foot_r"))
    back = Q.conj(wr[hips])
    for k, name in enumerate(HEM):
        s = k / (len(HEM) - 1)
        roll = Q.slerp(Q.IDENTITY, Q.slerp(wr[left], wr[right], s), HEM_ROLL)
        rot[name] = Q.normalize(Q.mul(back, roll))
        trans[name] = Q.rotate(back, wp[left] + (wp[right] - wp[left]) * s - wp[hips])
    return rot, trans


def _unit(v):
    n = float(np.linalg.norm(v))
    return v / n if n > 1e-9 else np.array([0.0, -1.0, 0.0])


class _Swing:
    """The pendulums of one character, stepped frame by frame."""

    def __init__(self, rig: Rig):
        self.rig = rig
        sk = rig.sk
        self.order = [n for n in sk.names if n in rig.dangles]
        self.bone = {n: rig.dangles[n][1] - sk.world[sk.index[n]] for n in self.order}
        self.local = sk.local
        self.tip = {}  # world tip position
        self.prev = {}

    def _joint_world(self, name, wr, wp):
        """World position of a swinging joint and world rotation of its parent."""
        sk = self.rig.sk
        i = sk.index[name]
        p = sk.parents[i]
        return wp[p] + Q.rotate(wr[p], self.local[i]), wr[p]

    def step(self, frame, dt: float, settle: bool = False) -> dict:
        """Advances every pendulum to `frame` and returns its local rotations."""
        rig, sk = self.rig, self.rig.sk
        rot, trans = frame
        wr, wp = sk.fk(rot, trans)  # swinging joints at rest; fixed up below, parents first
        wr, wp = list(wr), np.array(wp)
        spheres = [(wp[sk.index[j]] + Q.rotate(wr[sk.index[j]], np.asarray(off)), r) for j, off, r in BODY_SPHERES]
        out = {}
        for name in self.order:
            dangle = rig.dangles[name][0]
            i = sk.index[name]
            pos, parent_q = self._joint_world(name, wr, wp)
            bone = self.bone[name]
            length = float(np.linalg.norm(bone))
            follow = _unit(Q.rotate(parent_q, bone))
            upright = _unit(Q.rotate(wr[0], bone))
            rest = _unit(follow + (upright - follow) * dangle.hang)
            if name not in self.tip or settle:
                self.tip[name] = pos + rest * length
                self.prev[name] = self.tip[name].copy()
            x, prev = self.tip[name], self.prev[name]
            h = dt / SUBSTEPS
            for _ in range(SUBSTEPS):
                vel = (x - prev) / h
                acc = dangle.stiffness * (pos + rest * length - x) - dangle.damping * vel
                prev = x
                x = x + vel * h + acc * h * h
                x = self._constrain(x, pos, length, follow, dangle, spheres)
            self.tip[name], self.prev[name] = x, prev
            q = Q.between(_unit(bone), Q.rotate(Q.conj(parent_q), _unit(x - pos)))
            out[name] = q
            wr[i] = Q.normalize(Q.mul(parent_q, q))
            wp[i] = pos
        return out

    @staticmethod
    def _constrain(x, pos, length, follow, dangle: Dangle, spheres):
        for centre, radius in spheres:
            d = x - centre
            dist = float(np.linalg.norm(d))
            if dist < radius + dangle.radius:
                x = centre + _unit(d) * (radius + dangle.radius)
        if x[1] < dangle.radius:
            x = np.array([x[0], dangle.radius, x[2]])
        d = _unit(x - pos)
        cos_lim = math.cos(math.radians(dangle.limit))
        c = float(d @ follow)
        if c < cos_lim:  # pull back onto the cone around the rest direction
            side = _unit(d - follow * c)
            d = follow * cos_lim + side * math.sin(math.radians(dangle.limit))
        return pos + d * length


def _lay_down(frames: list, times: list[float], joints) -> None:
    """The last picture of a death stays on the floor: her hair and cloth come to lie along the body, not in the air."""
    for (rot, _), t in zip(frames, times):
        s = Q.ease((t / times[-1] - 0.55) / 0.45)
        for j in joints:
            rot[j] = Q.slerp(rot[j], Q.IDENTITY, s)


def bake_clips(mod, rig: Rig, hit_mesh, only=None) -> list:
    """The character's clips as M.write_skeletal wants them: (name, duration, loop, function). `only` limits them to
    some names (a quick preview)."""
    stance = _stance(mod)
    clips = []
    for name, dur, loop, func in (c for c in CL.ANIMS if only is None or c[0] in only):
        base = _base_frames(rig, hit_mesh, stance, name, dur, loop, func)
        frames = [(dict(r), t) for r, t in base]
        if rig.dangles:
            swing = _Swing(rig)
            dt = 1.0 / FPS
            if loop:
                cycle = base[:-1]
                for _ in range(LOOP_PASSES - 1):
                    for f in cycle:
                        swing.step(f, dt)
                for i, f in enumerate(cycle):
                    frames[i][0].update(swing.step(f, dt))
                frames[-1] = frames[0]
            else:
                for _ in range(SETTLE_FRAMES):
                    swing.step(base[0], dt, settle=False)
                for i, f in enumerate(base):
                    frames[i][0].update(swing.step(f, dt))
                if name in CL.DEATHS:
                    _lay_down(frames, _frame_times(dur), swing.order)
        clips.append((name, dur, loop, _lookup(frames, dur)))
    return clips


def _lookup(frames: list, dur: float):
    times = _frame_times(dur)

    def at(_sk, t, _dur):
        i = min(range(len(times)), key=lambda k: abs(times[k] - t))
        return frames[i]
    return at


def skin_matrices(sk: M.Skeleton, rot: dict, trans: dict) -> np.ndarray:
    """(J, 4, 4) skinning matrices (world * inverse bind) of a pose."""
    wr, wp = sk.fk(rot, trans)
    mats = np.zeros((len(sk.names), 4, 4))
    for i in range(len(sk.names)):
        m = np.eye(4)
        m[:3, :3] = Q.to_matrix(wr[i])
        m[:3, 3] = wp[i] - m[:3, :3] @ sk.world[i]
        mats[i] = m
    return mats


def skinned_positions(mesh, mats: np.ndarray) -> np.ndarray:
    p = np.c_[mesh.positions.astype(np.float64), np.ones(len(mesh.positions))]
    out = np.zeros((len(p), 3))
    for c in range(2):
        w = mesh.weights[:, c].astype(np.float64)[:, None]
        out += w * np.einsum("nij,nj->ni", mats[mesh.joints[:, c], :3, :], p)
    return out
