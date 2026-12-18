"""Shared kit of the per-item first-person viewmodels (content/models/viewmodels/v_<item>.*).

One module of this package is one item's viewmodel: the object in the hand,
its texture regions and its animation clips (README.md beside this file is
the authoring guide). This file holds what they share: the rig, the arms,
the atlas, pose helpers, the clip contract and the exporter.

View space (glTF axes, inches). The camera is the model origin and looks down
+Z; the crosshair is the +Z axis:
    +X = screen LEFT      +Y = screen UP      +Z = away from the camera
A rotation acts about the joint it is set on (its bind position):
    Q.rx(+a)  tips the far end DOWN      (rx(-a): up)
    Q.ry(+a)  turns the far end to the screen LEFT   (ry(-a): right)
    Q.rz(+a)  rolls clockwise as the player sees it  (the left side rises)
`root` sits at the camera, so rotating it swings everything around the eye.

Rig, in bind pose (a right hand holding the item at the lower right):
    root                    (0, 0, 0)
      arm_r                 elbow            (-7.7, -11.4, -0.4)
        hand_r              wrist            (-6.1,  -6.7, 10.2)
          staff             grip point G     (-5.4,  -5.2, 12.5): the held object
      arm_l, hand_l         only with LEFT_HAND = True: a mirrored left forearm and an open hand
      ...                   the module's own JOINTS (a bow string, a chain link, a book cover)
The held object is built around G along the grip axis `rig.d` (it points up,
forward and a little to the left: the tip ends right of and below the
crosshair); `rig.up` and `rig.side` complete the frame.
"""

from __future__ import annotations

import math
from dataclasses import dataclass

import numpy as np

from .. import common as C
from .. import layout as L
from .. import models as M
from .. import modeltex as T
from .. import quat as Q
from ..mesh import Mesh, MeshBuilder, Ring

# The clips the game client plays (game/client/cl_view.cpp) and when.
#   idle      loop, whenever nothing else plays
#   draw      the item is selected; the item can cast after DEPLOY_SECONDS
#   cast      every primary cast of the local player (restarts on the next cast)
#   cast_alt  the alt cast, for a module with ALT_INTERVAL (Dagger stab, Arming Sword overhead)
#   recharge  a recharge starts, for a module with RECHARGE_SECONDS; the client stretches the
#             clip to the recharge's real length, and repeats it per charge on a per-charge item
#   inspect   the player presses the inspect key while idle
CLIPS = ("idle", "draw", "cast", "cast_alt", "recharge", "inspect")
DEPLOY_SECONDS = 0.5
FPS = M.FPS

LEFT_JOINTS = [
    ("arm_l", "root", (7.7, -11.4, -0.4)),       # left elbow: the right arm mirrored
    ("hand_l", "arm_l", (6.1, -6.7, 10.2)),      # left wrist
]
# A pose that does not mention the left arm gets it moved here (offset of arm_l): below the screen.
LEFT_STOWED = (4.0, -16.0, -9.0)

# Free areas of the 256 x 256 viewmodel atlas for a module's own RECTS.
FREE_AREAS = ((0, 144, 128, 112), (192, 128, 64, 128))

Pose = tuple  # (rot: {joint: quaternion}, move: {joint: (x, y, z) offset from the bind position})


# ===========================================================================
# Rig
# ===========================================================================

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


# ===========================================================================
# Poses and clips
# ===========================================================================

def pose(rot: dict | None = None, move: dict | None = None) -> Pose:
    """A pose: rotations (quaternions, Q.rx / Q.ry / Q.rz / Q.axis_angle / Q.chain) and offsets
    in inches from the bind position, both per joint name. Joints left out stay at bind."""
    return (dict(rot or {}), dict(move or {}))


REST: Pose = ({}, {})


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
    """Pose at time t from keys [(time, pose), ...] or [(time, pose, ease), ...]: a key's ease
    shapes the segment that ARRIVES at it (default `ease`). Before the first key and after the
    last the pose holds."""
    if t <= keys[0][0]:
        return keys[0][1]
    for k0, k1 in zip(keys, keys[1:]):
        if t <= k1[0]:
            fn = k1[2] if len(k1) > 2 else ease
            return blend(k0[1], k1[1], fn((t - k0[0]) / (k1[0] - k0[0])))
    return keys[-1][1]


def wave(t: float, period: float, phase: float = 0.0) -> float:
    """sin with a period in seconds: use whole divisors of a loop's length so the loop closes."""
    return math.sin(2.0 * math.pi * (t / period + phase))


def breathe(t: float, dur: float, lift: float = 0.12, pitch: float = 0.6, yaw: float = 0.4) -> Pose:
    """The staff's idle sway (loops over dur): a base to add() an item's own idle motion to."""
    p = 2.0 * math.pi * t / dur
    return pose({"root": Q.chain(Q.rx(pitch * math.sin(p)), Q.ry(yaw * math.sin(p + 1.1))),
                 "arm_r": Q.rz(0.4 * math.sin(p + 0.5))},
                {"root": (0.0, lift * math.sin(p), 0.0)})


def lowered(depth: float = 14.0) -> Pose:
    """The item held below the screen: the first key of a draw clip."""
    return pose({"root": Q.chain(Q.rx(38.0), Q.rz(-12.0)), "hand_r": Q.rx(10.0)},
                {"root": (-2.0, -depth, -4.0)})


def spin(rig: Rig, degrees: float):
    """Rotation of `staff` about the grip axis (twirls the object in the hand)."""
    return Q.axis_angle(rig.d, degrees)


# ===========================================================================
# Mesh
# ===========================================================================

def _left_arm(mb: MeshBuilder, rig: Rig) -> None:
    """Left forearm in the right arm's sleeve and an open hand, fingers a little curled, palm
    toward the screen centre. Bind pose: the right arm mirrored; clips bring it into view."""
    arm, hand = rig.j("arm_l"), rig.j("hand_l")
    E, W = rig.pos("arm_l"), rig.pos("hand_l")
    af = (W - E) / np.linalg.norm(W - E)
    length = float(np.linalg.norm(W - E))
    sleeve = [(-4.0, 2.4, 2.5), (-2.0, 2.35, 2.4), (0.0, 2.3, 2.35), (2.5, 2.2, 2.25), (5.0, 2.05, 2.1),
              (7.5, 1.85, 1.95), (9.5, 1.7, 1.8), (length - 1.2, 1.75, 1.85), (length - 0.4, 2.15, 2.25),
              (length + 0.25, 2.25, 2.35), (length + 0.35, 1.55, 1.6)]
    a0, a1 = sleeve[0][0], sleeve[-1][0]
    rings = [Ring(tuple(E + af * a), rs, rf, (a - a0) / (a1 - a0), arm) for a, rs, rf in sleeve]
    mb.tube(rings, 18, af, (0, 1, 0), "sleeve", cap_start="cap_cloth", smooth_angle=55)
    rings = [Ring(tuple(W - af * 1.6), 1.25, 1.35, 0.0, arm), Ring(tuple(W), 1.2, 1.35, 0.5, hand, arm, 0.5),
             Ring(tuple(W + af * 1.2), 1.15, 1.45, 1.0, hand)]
    mb.tube(rings, 10, af, (0, 1, 0), "hand", smooth_angle=60)
    # Palm frame: `across` runs toward the thumb (up), `normal` is the way the palm faces (screen right).
    normal, across = M._perp_basis(af, np.array([-1.0, -0.2, 0.0]))
    across = -across if across[1] < 0.0 else across
    start = W + af * 0.6
    palm = [(0.0, 1.35, 0.95), (1.2, 1.75, 0.7), (2.6, 1.85, 0.6), (3.6, 1.75, 0.5)]
    rings = [Ring(tuple(start + af * a), rs, rf, a / 3.6, hand) for a, rs, rf in palm]
    mb.tube(rings, 10, af, normal, "hand", cap_end="cap_skin", smooth_angle=55)
    knuckles = start + af * 3.6
    for k, (offset, reach) in enumerate(((1.25, 2.7), (0.42, 3.0), (-0.42, 2.8), (-1.2, 2.2))):
        base = knuckles + across * offset
        pts = [base]
        for i in range(1, 4):                                   # three segments curling toward the palm
            bend = math.radians(14.0 + 16.0 * i)
            pts.append(pts[-1] + (af * math.cos(bend) + normal * math.sin(bend)) * (reach / 3.0))
        for i in range(3):
            r0, r1 = 0.42 - 0.05 * i, 0.37 - 0.05 * i
            seg = [Ring(tuple(pts[i]), r0, r0, i / 3.0, hand), Ring(tuple(pts[i + 1]), r1, r1, (i + 1) / 3.0, hand)]
            mb.tube(seg, 6, pts[i + 1] - pts[i], normal, "finger", cap_end="cap_skin" if i == 2 else None,
                    smooth_angle=65, bulge_end=0.12)
    tpts = [start + af * 1.0 + across * 1.5, start + af * 2.1 + across * 2.3 + normal * 0.5,
            start + af * 3.2 + across * 2.6 + normal * 1.0]
    for i in range(2):
        r0, r1 = 0.5 - 0.06 * i, 0.44 - 0.06 * i
        seg = [Ring(tuple(tpts[i]), r0, r0, i / 2.0, hand), Ring(tuple(tpts[i + 1]), r1, r1, (i + 1) / 2.0, hand)]
        mb.tube(seg, 6, tpts[i + 1] - tpts[i], normal, "finger", cap_start="cap_skin" if i == 0 else None,
                cap_end="cap_skin" if i == 1 else None, smooth_angle=65, bulge_end=0.12)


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


def build_mesh(mod, rig: Rig) -> tuple[Mesh, np.ndarray]:
    """The viewmodel's mesh in inches and the focus tip's offset from the grip."""
    mb = MeshBuilder(L.VSTAFF_SIZE, rects_of(mod), skinned=True)
    tip = np.asarray(mod.build(mb, rig), np.float64)
    if getattr(mod, "RIGHT_HAND", True):
        M._v_arm(mb, rig.sk)
    if rig.left:
        _left_arm(mb, rig)
    return mb.build(), tip


# ===========================================================================
# Atlas
# ===========================================================================

def uv(atlas, name: str):
    """(u, v) grids of a rect at the painting resolution: u right, v down, both 0..1."""
    return T._uv(atlas.rects[name])


def paint_atlas(mod) -> list[str]:
    """textures/models/<NAME>.png and <NAME>_mp.png: the staff atlas in the module's PALETTE,
    then the module's own paint(atlas, rng). Crystal texels glow (multipurpose G)."""
    rng = C.rng_for(f"modeltex/{mod.NAME}")
    palette = dict(T.VSTAFF_PALETTE)
    unknown = set(getattr(mod, "PALETTE", {})) - set(palette)
    if unknown:
        raise ValueError(f"{mod.NAME}: unknown PALETTE keys {sorted(unknown)} (known: {sorted(palette)})")
    palette.update(getattr(mod, "PALETTE", {}))
    atlas = T._Atlas(L.VSTAFF_SIZE, rects_of(mod))
    atlas.img[:] = T.paint_v_staff_image(mod.NAME, palette)
    atlas.mp[..., 3] = 1.0
    atlas.masks("metal")[..., 0] = 0.5
    crystal = atlas.masks("crystal")
    crystal[..., 0] = 0.6
    crystal[..., 1] = 1.0
    if hasattr(mod, "paint"):
        mod.paint(atlas, rng)
    return atlas.save(mod.NAME)


# ===========================================================================
# Clips
# ===========================================================================

def _local_pose(rig: Rig, fn):
    """Adapts a module clip (rig, t, dur) -> Pose to the exporter's (sk, t, dur) -> (rot,
    absolute local translations), and stows a left arm the pose does not use."""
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
    """Problems of a module's clips (empty = fine): the clips the client plays for this item,
    their lengths, and no pop when a one-shot clip hands over to idle."""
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
            out.append(f"clip '{name}' is missing" if name in wanted else f"clip '{name}' is never played for this item")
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


# ===========================================================================
# Export
# ===========================================================================

def write(mod, strict: bool = True) -> list[str]:
    """Writes models/viewmodels/<NAME>.gltf and .gqc of one module. strict: a clip that breaks
    the contract (check) is an error; the preview tool renders it anyway."""
    rig = make_rig(mod)
    problems = check(mod, rig) if strict else []
    if problems:
        raise ValueError(f"{mod.NAME}: " + "; ".join(problems))
    mesh, tip = build_mesh(mod, rig)
    scaled = Mesh(mesh.positions * M.INCH_TO_M, mesh.normals, mesh.uvs, mesh.indices, mesh.joints, mesh.weights)
    path = C.out_path("models", "viewmodels", f"{mod.NAME}.gltf")
    anims = [(name, dur, loop, _local_pose(rig, fn)) for name, dur, loop, fn in mod.ANIMS]
    M._export_skeletal(path, rig.sk, [(mod.NAME, scaled)], f"models/{mod.NAME}",
                       f"../../textures/models/{mod.NAME}.png", anims, translate_joints=tuple(rig.sk.names))
    att = [("focus_tip", "staff", M._to_engine(tip)),
           ("hand_r", "hand_r", M._to_engine(rig.G - rig.pos("hand_r")))]
    M._write_gqc(path.with_suffix(".gqc"), mod.NAME, f"models/viewmodels/{mod.NAME}.gltf", [(0, mod.NAME)],
                 [(name, loop, dur) for name, dur, loop, _ in mod.ANIMS], [], att, list(mod.EVENTS),
                 [f"First-person viewmodel: {mod.SHOWS}.",
                  "Generated from tools/content_gen/assets/viewmodels/" + mod.__name__.rsplit(".", 1)[-1] + ".py",
                  f"Material \"models/{mod.NAME}\" -> textures/models/{mod.NAME}.png (+ _mp). No hitboxes."])
    return [f"models/viewmodels/{mod.NAME}.gltf", f"models/viewmodels/{mod.NAME}.gqc"]
