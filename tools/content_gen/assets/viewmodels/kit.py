"""Shared kit of the first-person viewmodels: the rig, the atlas, pose and clip helpers, the exporter.

View space (glTF axes, inches; the camera is the model origin): +X = screen LEFT, +Y = up, +Z = away from the
camera, and the crosshair is the +Z axis. A rotation acts about its joint: Q.rx(+a) tips the far end DOWN,
Q.ry(+a) turns it to the screen LEFT, Q.rz(+a) rolls clockwise as the player sees it.

Joints: root (at the camera) > arm_r > hand_r > staff (the held object, at the grip point G); arm_l and hand_l only
with LEFT_HAND = True; then the module's own JOINTS [(name, parent, bind position)]. The object is built around G along
the grip axis `rig.d` (up, forward and a little left); `rig.up` and `rig.side` complete the frame.

An item module defines NAME ("v_<item>"), CAST_INTERVAL, ALT_INTERVAL and RECHARGE_SECONDS as in items.gdf, build(s),
which adds the object to a sculpt.Sculpt `s` and returns the focus tip's offset from the grip, ANIMS (`clips`) with clip
functions (rig, t, dur) -> pose, and EVENTS [(clip, frame, name)]. Optional: RECTS (own atlas rects inside FREE_AREAS),
PALETTE (overrides of paint.PALETTE), paint(atlas, rng), and for the model a third-person character holds
(models/world/w_<item>): WORLD_AXES (the ways the grip axis and its `up` point there), WORLD_REACH (how many inches
longer its shaft is above the hand) and WORLD_SCALE (how much larger the part above the hand is). `check` lists what its
clips must keep."""

import math
from dataclasses import dataclass

import numpy as np

from .. import common as C, layout as L, models as M, modeltex as T, noise as N, quat as Q  # noqa: F401 (N, T: items)
from ..mesh import Mesh, MeshBuilder, ink
from . import glove, paint as X
from .sculpt import CRISP, SOFT, Sculpt, mirrored  # noqa: F401 (items)

# The clips the game client plays (game/client/cl_view.cpp) and when.
CLIPS = ("idle", "draw", "cast", "cast_alt", "recharge", "inspect")
DEPLOY_SECONDS = 0.5
FPS = M.FPS

LEFT_JOINTS = [
    ("arm_l", "root", (7.7, -11.4, -0.4)),       # left elbow: the right arm mirrored
    ("hand_l", "arm_l", (6.1, -6.7, 10.2)),      # left wrist
]
# A pose that does not mention the left arm gets it moved here (offset of arm_l): below the screen.
LEFT_STOWED = (4.0, -16.0, -9.0)
LEFT_DOWN = ({}, {"arm_l": LEFT_STOWED})

# Free areas of the viewmodel atlas for a module's own RECTS.
FREE_AREAS = ((384, 64, 128, 448), (0, 384, 256, 128), (0, 512, 512, 512))
VIEW_FOV = 68.0                       # degrees across the screen that the viewmodels are drawn with (viewmodel_fov)
_UPPER_ARM = 9.0                      # inches from the elbow back to the shoulder that `held` swings the arm from
DARK_PART = 0.13                      # mean luminance under which a part is inked in the 'ink_glow' colour

_ELBOW, _WRIST = (np.array(j[2], np.float64) for j in LEFT_JOINTS)
_FOREARM = Q.normalize(_WRIST - _ELBOW)
_PALM, _THUMB = M._perp_basis(_FOREARM, np.array([-1.0, -0.2, 0.0]))
# The left arm's bind frame: elbow, wrist, forearm axis, the way the palm faces, the thumb side.
LEFT_HAND_FRAME = (_ELBOW, _WRIST, _FOREARM, _PALM, -_THUMB if _THUMB[1] < 0.0 else _THUMB)

Pose = tuple  # (rot: {joint: quaternion}, move: {joint: (x, y, z) offset from the bind position})


@dataclass
class Rig:
    """The skeleton of one viewmodel and the frame of the grip."""
    sk: M.Skeleton
    left: bool

    @property
    def G(self) -> np.ndarray:
        """Grip point: the bind position of `staff`, on the object's axis."""
        return self.sk.world[self.sk.index["staff"]]

    @property
    def d(self) -> np.ndarray:
        """Unit grip axis, from the butt toward the tip."""
        return M.STAFF_DIR

    @property
    def up(self) -> np.ndarray:
        return M._perp_basis(M.STAFF_DIR, np.array([0.0, 1.0, 0.0]))[0]

    @property
    def side(self) -> np.ndarray:
        return M._perp_basis(M.STAFF_DIR, np.array([0.0, 1.0, 0.0]))[1]

    def j(self, name: str) -> int:
        return self.sk.index[name]

    def pos(self, name: str) -> np.ndarray:
        """Bind position of a joint in view space."""
        return self.sk.world[self.sk.index[name]]

    def fk(self, posed: Pose) -> tuple[np.ndarray, np.ndarray]:
        """View-space rotations and positions of every joint in a pose."""
        rot, move = posed
        return self.sk.fk(rot, {n: self.sk.local[self.j(n)] + np.asarray(o, np.float64) for n, o in move.items()})

    def frame(self, posed: Pose, name: str = "staff") -> tuple[np.ndarray, np.ndarray]:
        """View-space rotation and position of one joint in a pose."""
        wr, wp = self.fk(posed)
        return wr[self.j(name)], wp[self.j(name)]

    def at(self, posed: Pose, name: str, point) -> np.ndarray:
        """Where a bind-space point carried by a joint is in a pose."""
        r, p = self.frame(posed, name)
        return p + Q.rotate(r, np.asarray(point, np.float64) - self.pos(name))

    def skin(self, name: str, other: str | None = None, w: float = 1.0) -> tuple:
        """Skin weights (j0, j1, w0) for MeshBuilder.box / sheet / triangles."""
        j0 = self.j(name)
        return (j0, self.j(other) if other else j0, w)


def make_rig(mod) -> Rig:
    left = bool(getattr(mod, "LEFT_HAND", False))
    joints = list(M.VSTAFF_JOINTS) + (LEFT_JOINTS if left else []) + list(getattr(mod, "JOINTS", []))
    names = [j[0] for j in joints]
    if len(set(names)) != len(names):
        raise ValueError(f"{mod.NAME}: duplicate joint names {names}")
    return Rig(M.make_skeleton(joints), left)


def pose(rot: dict | None = None, move: dict | None = None) -> Pose:
    """A pose: rotations (quaternions, Q.rx / Q.ry / Q.rz / Q.axis_angle / Q.chain) and offsets in inches from the
    bind position, both per joint name. Joints left out stay at bind."""
    return (dict(rot or {}), dict(move or {}))


REST: Pose = ({}, {})


def merge(*poses: Pose) -> Pose:
    """Poses side by side; for a joint in more than one the last wins."""
    return {k: q for r, _ in poses for k, q in r.items()}, {k: v for _, m in poses for k, v in m.items()}


def set_joints(p: Pose, rot: dict | None = None, move: dict | None = None) -> Pose:
    """p with the rotations and offsets of some joints replaced."""
    return merge(p, (rot or {}, move or {}))


def left_reach(rig: Rig, p: Pose, contact, target, arm, hand) -> Pose:
    """p with the left forearm turned by `arm`, the wrist by `hand`, and moved so the hand's bind-space point `contact`
    lies on the view-space `target`."""
    p = set_joints(p, {"arm_l": arm, "hand_l": hand}, {"arm_l": (0.0, 0.0, 0.0)})
    root = rig.frame(p, "root")[0]
    return set_joints(p, None, {"arm_l": Q.rotate(Q.conj(root), np.asarray(target) - rig.at(p, "hand_l", contact))})


def raise_left(p: Pose, left: Pose, w: float) -> Pose:
    """p with the left arm blended from below the screen (w = 0) to the pose `left` (1)."""
    return merge(p, blend(LEFT_DOWN, left, w))


def spot(u: float, v: float, depth: float) -> np.ndarray:
    """The view-space point `depth` inches ahead that shows at (u, v): u right and v up, -1..1 at the edges of a 16:9
    screen."""
    across = math.tan(math.radians(VIEW_FOV / 2.0)) * depth
    return np.array([-u * across, v * across * 9.0 / 16.0, depth])


def held(rig: Rig, at, axis, side, body: Pose | None = None) -> Pose:
    """The right arm holding the grip at the view-space point `at`, the object pointing along `axis` with its rig.side
    turned toward `side`. The arm swings from the shoulder, the forearm takes the twist and the wrist the rest. body: a
    pose (of the shoulders: root) layered on top."""
    turned = Q.turn(rig.d, rig.side, axis, side)
    elbow, wrist = rig.pos("arm_r"), rig.pos("hand_r")
    now = np.asarray(at, np.float64) - Q.rotate(turned, rig.G - wrist)
    shoulder = elbow - Q.normalize(wrist - elbow) * _UPPER_ARM
    arm = Q.between(wrist - elbow, now - shoulder)
    arm = Q.chain(arm, _twist(Q.chain(Q.conj(arm), turned), wrist - elbow))
    p = pose({"arm_r": arm, "hand_r": Q.chain(Q.conj(arm), turned)},
             {"arm_r": now - Q.rotate(arm, wrist - elbow) - elbow})
    return add(p, body) if body else p


def _twist(q, axis) -> np.ndarray:
    """The part of the rotation q that turns about `axis`."""
    axis = Q.normalize(axis)
    turn = np.append(axis * float(np.dot(q[:3], axis)), q[3])
    return Q.normalize(turn) if np.linalg.norm(turn) > 1e-9 else Q.IDENTITY


def lag(rig: Rig, clip, joint: str, t: float, dur: float, seconds: float, loop: bool = False) -> np.ndarray:
    """How far (view space, inches) the pivot `joint` of a hanging part was from where it is now, felt through a damped
    swing with the period `seconds`: lean the part along gravity + gain * lag, a longer period for what hangs further
    down. `clip` (rig, t, dur) -> pose moves the hand only; before a one-shot clip the hand is taken to be at rest."""
    ts = np.linspace(0.0, dur, round(dur * 60.0) + 1)
    if (clip, joint, dur) not in _paths:
        _paths[clip, joint, dur] = np.array([rig.frame(clip(rig, x, dur), joint)[1] for x in ts])
    path = _paths[clip, joint, dur]
    back = np.arange(0.0, 1.25 * seconds, 1.0 / 60.0)
    past = (t - back) % dur if loop else np.maximum(t - back, 0.0)
    turn = 2.0 * math.pi / seconds
    weight = np.exp(-0.35 * turn * back) * np.sin(turn * back)
    felt, now = (np.column_stack([np.interp(x, ts, path[:, k]) for k in range(3)]) for x in (past, np.array([t])))
    return weight @ felt / weight.sum() - now[0]


_paths: dict = {}  # the sampled way of a pivot in a clip: {(clip function, joint, seconds): points}


def clips(draw, **timed) -> list[tuple]:
    """A module's ANIMS [(name, seconds, loops, clip)] from name=(seconds, clip): only idle loops."""
    out = [(name, seconds, name == "idle", fn) for name, (seconds, fn) in timed.items()]
    return out[:1] + [("draw", DEPLOY_SECONDS, False, draw)] + out[1:]


def linear(s: float) -> float:
    return min(1.0, max(0.0, s))


def smooth(s: float) -> float:
    return Q.ease(s)


def ease_in(s: float) -> float:
    s = linear(s)
    return s * s


def ease_out(s: float) -> float:
    s = linear(s)
    return 1.0 - (1.0 - s) * (1.0 - s)


def back_out(s: float) -> float:
    """Overshoots the target by about 10% and settles."""
    s = linear(s) - 1.0
    k = 1.70158
    return 1.0 + (k + 1.0) * s ** 3 + k * s * s


def blend(a: Pose, b: Pose, s: float) -> Pose:
    """a at s = 0, b at s = 1 (rotations slerped, offsets lerped; s may overshoot)."""
    ra, ma = a
    rb, mb = b
    rot = {k: Q.slerp(ra.get(k, Q.IDENTITY), rb.get(k, Q.IDENTITY), s) for k in set(ra) | set(rb)}
    move = {}
    for k in set(ma) | set(mb):
        va = np.asarray(ma.get(k, (0.0, 0.0, 0.0)), np.float64)
        vb = np.asarray(mb.get(k, (0.0, 0.0, 0.0)), np.float64)
        move[k] = va + (vb - va) * s
    return rot, move


def add(a: Pose, b: Pose) -> Pose:
    """b layered on a: rotations b * a per joint, offsets summed (a sway over a keyed motion)."""
    ra, ma = a
    rb, mb = b
    rot = {k: Q.chain(rb.get(k, Q.IDENTITY), ra.get(k, Q.IDENTITY)) for k in set(ra) | set(rb)}
    move = {k: np.asarray(ma.get(k, (0.0, 0.0, 0.0)), np.float64) + np.asarray(mb.get(k, (0.0, 0.0, 0.0)))
            for k in set(ma) | set(mb)}
    return rot, move


def keyframed(keys, t: float, ease=smooth) -> Pose:
    """Pose at time t from keys [(time, pose), ...] or [(time, pose, ease), ...]: a key's ease shapes the segment
    that ARRIVES at it (default `ease`). Before the first key and after the last the pose holds."""
    return _between_keys(keys, t, ease, blend)


def track(keys, t: float, ease=smooth) -> float:
    """A number keyed like `keyframed`."""
    return _between_keys(keys, t, ease, lambda a, b, s: a + (b - a) * s)


def _between_keys(keys, t: float, ease, mix):
    if t <= keys[0][0]:
        return keys[0][1]
    for k0, k1 in zip(keys, keys[1:]):
        if t <= k1[0]:
            fn = k1[2] if len(k1) > 2 else ease
            return mix(k0[1], k1[1], fn((t - k0[0]) / (k1[0] - k0[0])))
    return keys[-1][1]


def wave(t: float, period: float, phase: float = 0.0) -> float:
    """sin with a period in seconds: use whole divisors of a loop's length so the loop closes."""
    return math.sin(2.0 * math.pi * (t / period + phase))


def breathe(t: float, dur: float, lift: float = 0.12, pitch: float = 0.6, yaw: float = 0.4) -> Pose:
    """The staff's idle sway (loops over dur): a base to add() an item's own idle motion to."""
    p = 2.0 * math.pi * t / dur
    return pose({"root": Q.chain(Q.rx(pitch * math.sin(p)), Q.ry(yaw * math.sin(p + 1.1))),
                 "arm_r": Q.rz(0.4 * math.sin(p + 0.5))}, {"root": (0.0, lift * math.sin(p), 0.0)})


def lowered(depth: float = 14.0) -> Pose:
    """The item held below the screen: the first key of a draw clip."""
    return pose({"root": Q.chain(Q.rx(38.0), Q.rz(-12.0)), "hand_r": Q.rx(10.0)}, {"root": (-2.0, -depth, -4.0)})


def spin(rig: Rig, degrees: float):
    """Rotation of `staff` about the grip axis (twirls the object in the hand)."""
    return Q.axis_angle(rig.d, degrees)


def rects_of(mod) -> dict:
    """The atlas rects of a viewmodel: the staff atlas's plus the module's RECTS (free areas only)."""
    rects = dict(L.VSTAFF)
    for name, rect in getattr(mod, "RECTS", {}).items():
        x, y, w, h = rect
        inside = any(x >= fx and y >= fy and x + w <= fx + fw and y + h <= fy + fh for fx, fy, fw, fh in FREE_AREAS)
        if name in rects or not inside:
            raise ValueError(f"{mod.NAME}: rect '{name}' {rect} must be new and lie in a free area {FREE_AREAS}")
        rects[name] = rect
    return rects


def _ink_colour(atlas):
    """The rect with the pen line of a part, for mesh.ink: a dark line, or a glowing one round what is dark itself."""
    size = atlas.img.shape[0]

    def pick(_i, part) -> str:
        px = np.clip((np.asarray(part.uv, np.float64) * size).astype(int), 0, size - 1)
        value = float(C.luminance(atlas.img[px[:, 1], px[:, 0]]).mean())
        return "ink_glow" if value < DARK_PART else "ink"
    return pick


def _inked(mb: MeshBuilder, plain: set, atlas) -> Mesh:
    pick = _ink_colour(atlas)
    for r in mb.rims:
        r.rect = "ink"
    return ink(mb.build(), mb, lambda i, p: None if i in plain else pick(i, p))


def build_mesh(mod, rig: Rig) -> tuple[Mesh, np.ndarray]:
    """The viewmodel's mesh in inches, inked, and the focus tip's offset from the grip."""
    s = Sculpt(MeshBuilder(L.VSTAFF_SIZE, rects_of(mod), skinned=True), rig)
    tip = np.asarray(mod.build(s), np.float64)
    glove.right_arm(s.mb, rig.sk, rig.d)
    if rig.left:
        glove.left_arm(s.mb, rig.sk)
    return _inked(s.mb, s._plain, painted(mod)), tip


def uv(atlas, name: str):
    """(u, v) grids of a rect at the painting resolution: u right, v down, both 0..1."""
    return T._uv(atlas.rects[name])


_PAINTED: dict = {}


def painted(mod) -> T._Atlas:
    """The item's atlas: the shared materials and the gloves in its PALETTE, then its own paint(atlas, rng)."""
    if mod.NAME in _PAINTED:
        return _PAINTED[mod.NAME]
    palette = dict(X.PALETTE)
    unknown = set(getattr(mod, "PALETTE", {})) - set(palette) - {"glove_dark"}
    if unknown:
        raise ValueError(f"{mod.NAME}: unknown PALETTE keys {sorted(unknown)} (known: {sorted(palette)})")
    palette.update(getattr(mod, "PALETTE", {}))
    palette.setdefault("glove_dark", X.Tone(palette["glove"].dark))
    atlas = T._Atlas(L.VSTAFF_SIZE, rects_of(mod))
    rng = C.rng_for(f"modeltex/{mod.NAME}")
    X.paint_common(atlas, palette, rng)
    glove.paint(atlas, palette)
    if hasattr(mod, "paint"):
        mod.paint(atlas, rng)
    _PAINTED[mod.NAME] = atlas
    return atlas


def paint_atlas(mod) -> list[str]:
    """textures/models/<NAME>.png and <NAME>_mp.png."""
    return painted(mod).save(mod.NAME, quantise=False)


# ---- The model a third-person character holds ----

STAFF_AXES = ((-1.0, 0.0, 0.5), (0.5, 0.0, 1.0))    # a staff stands steep in the fist
WAND_AXES = ((-1.0, 0.0, 0.28), (0.28, 0.0, 1.0))   # a wand or a blade points ahead
MAX_TRIANGLES, MAX_WORLD_TRIANGLES = 34000, 9000    # with the ink: in the own hands; in another's, both meshes
WORLD_LOD = 0.06                                    # screen height below which its far mesh is drawn
WORLD_SCALE = 1.35                                  # its head is this much larger, to be known across a room
_REACH_FROM = 3.0                                   # inches above the grip where a longer shaft is stretched


def world_mesh(mod, rig: Rig, lod: int) -> tuple[Mesh, np.ndarray]:
    """The object alone in the frame of the character's `focus` attachment, and its tip there; inked at level 1."""
    s = Sculpt(MeshBuilder(L.VSTAFF_SIZE, rects_of(mod), skinned=True), rig, lod)
    tip = np.asarray(mod.build(s), np.float64)
    mesh = _inked(s.mb, s._plain, painted(mod)) if lod == 1 else s.mb.build()
    axis, up = (Q.normalize(np.asarray(a, np.float64)) for a in getattr(mod, "WORLD_AXES", STAFF_AXES))
    up = Q.normalize(up - axis * float(up @ axis))
    turn = np.column_stack([axis, up, np.cross(axis, up)]) @ np.column_stack([rig.d, rig.up, np.cross(rig.d, rig.up)]).T
    reach, scale = float(getattr(mod, "WORLD_REACH", 0.0)), float(getattr(mod, "WORLD_SCALE", WORLD_SCALE))

    def place(p):
        """Above the grip the shaft is stretched by `reach` and everything grows by `scale`."""
        along = p @ rig.d
        above = np.clip(along - _REACH_FROM, 0.0, None)
        blend = np.minimum(above, 1.0)
        far = along + reach * blend + (scale - 1.0) * above
        off = (p - along[:, None] * rig.d) * (1.0 + (scale - 1.0) * blend)[:, None]
        return (off + far[:, None] * rig.d) @ turn.T
    return Mesh(positions=place(mesh.positions - rig.G).astype(np.float32),
                normals=(mesh.normals.astype(np.float64) @ turn.T).astype(np.float32), uvs=mesh.uvs,
                indices=mesh.indices, outline=mesh.outline), place(tip[None])[0]


def write_world(mod) -> list[str]:
    """models/world/w_<item>: what a character holds in the third person, and what lies on the ground when dropped."""
    rig, item = make_rig(mod), mod.NAME.removeprefix("v_")
    meshes = [world_mesh(mod, rig, lod) for lod in (1, 2)]  # it is never as close as the one in the own hands
    return M.write_rigid(f"world/w_{item}", [m for m, _ in meshes], f"models/{mod.NAME}",
                         [("tip", "root", M._to_engine(meshes[0][1]))], lods=(WORLD_LOD,))


def _local_pose(rig: Rig, fn):
    """Adapts a module clip (rig, t, dur) -> Pose to the exporter's (sk, t, dur) -> (rot, absolute local
    translations), and stows a left arm the pose does not use."""
    local = rig.sk.local

    def sample(_sk, t, dur):
        rot, move = fn(rig, t, dur)
        move = dict(move)
        if rig.left and not ({"arm_l", "hand_l"} & (set(rot) | set(move))):
            move["arm_l"] = LEFT_STOWED
        unknown = (set(rot) | set(move)) - set(rig.sk.index)
        if unknown:
            raise ValueError(f"clip uses unknown joints {sorted(unknown)} (rig: {rig.sk.names})")
        trans = {name: local[rig.j(name)] + np.asarray(off, np.float64) for name, off in move.items()}
        return rot, trans
    return sample


def joint_positions(rig: Rig, fn, t: float, dur: float) -> np.ndarray:
    """View-space joint positions and the staff's tip direction of a clip at time t (checks)."""
    rot, trans = _local_pose(rig, fn)(rig.sk, t, dur)
    wr, wp = rig.sk.fk(rot, trans)
    tip = wp[rig.j("staff")] + Q.rotate(wr[rig.j("staff")], rig.d * 10.0)
    return np.vstack([wp, tip])


def check(mod, rig: Rig) -> list[str]:
    """Problems of a module's clips (empty = fine)."""
    out = []
    clips = {name: (dur, loop, fn) for name, dur, loop, fn in mod.ANIMS}
    if len(clips) != len(mod.ANIMS):
        out.append("duplicate clip names")
    wanted = {"idle", "draw", "cast", "inspect"}
    if getattr(mod, "ALT_INTERVAL", None) is not None:
        wanted.add("cast_alt")
    if getattr(mod, "RECHARGE_SECONDS", None) is not None:
        wanted.add("recharge")
    for name in CLIPS:
        if (name in wanted) != (name in clips):
            out.append(f"clip '{name}' is " + ("missing" if name in wanted else "never played for this item"))
    for name in clips:
        if name not in CLIPS:
            out.append(f"clip '{name}' is not one the client plays {CLIPS}")
    if out:
        return out
    for name, (dur, loop, _fn) in clips.items():
        if loop != (name == "idle"):
            out.append(f"{name}: only idle loops")
        if not 0.1 <= dur <= 6.0:
            out.append(f"{name}: {dur} s is outside 0.1-6 s")
    if abs(clips["draw"][0] - DEPLOY_SECONDS) > 1e-6:
        out.append(f"draw must last {DEPLOY_SECONDS} s (the deploy time), not {clips['draw'][0]} s")
    for clip, limit in (("cast", mod.CAST_INTERVAL), ("cast_alt", getattr(mod, "ALT_INTERVAL", None))):
        if clip in clips and clips[clip][0] > limit + 1e-6:
            out.append(f"{clip} lasts {clips[clip][0]} s, longer than the item's interval of {limit} s")
    if "recharge" in clips and abs(clips["recharge"][0] - mod.RECHARGE_SECONDS) > 1e-6:
        out.append(f"recharge must be authored at RECHARGE_SECONDS = {mod.RECHARGE_SECONDS} s")
    idle_dur, _, idle_fn = clips["idle"]
    home = joint_positions(rig, idle_fn, 0.0, idle_dur)
    for name, (dur, loop, fn) in clips.items():
        if loop:
            continue
        end = float(np.abs(joint_positions(rig, fn, dur, dur) - home).max())
        if end > 0.05:
            out.append(f"{name}: ends {end:.2f} in away from idle's first frame (the client cuts to idle there)")
        if name != "draw":
            start = float(np.abs(joint_positions(rig, fn, 0.0, dur) - home).max())
            if start > 0.6:
                out.append(f"{name}: starts {start:.2f} in away from the idle pose (a visible jump)")
    return out


def write(mod, strict: bool = True) -> list[str]:
    """Writes models/viewmodels/<NAME>.glb and .gqc of one module. strict: a clip that breaks the contract (check)
    is an error; the preview tool renders it anyway."""
    rig = make_rig(mod)
    problems = check(mod, rig) if strict else []
    if problems:
        raise ValueError(f"{mod.NAME}: " + "; ".join(problems))
    mesh, tip = build_mesh(mod, rig)
    att = [("focus_tip", "staff", M._to_engine(tip)), ("hand_r", "hand_r", M._to_engine(rig.G - rig.pos("hand_r")))]
    return M.write_skeletal(f"viewmodels/{mod.NAME}", rig.sk, [(mod.NAME, mesh)], f"models/{mod.NAME}",
                            [(name, dur, loop, _local_pose(rig, fn)) for name, dur, loop, fn in mod.ANIMS],
                            attachments=att, events=mod.EVENTS, translate_joints=tuple(rig.sk.names))
