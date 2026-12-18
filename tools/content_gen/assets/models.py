"""Procedural glTF 2.0 models and their .gqc sidecars (content/models/**).

glTF convention: metres, +Y up, +Z forward (the model faces +Z), +X is the
model's left. Geometry is authored here in inches (1 engine unit) and scaled
to metres on export; the .gqc 'scale 39.3701' brings it back. modelc maps
axes with engine.x = gltf.z, engine.y = gltf.x, engine.z = gltf.y.

Every joint has an identity bind rotation (bind pose = pure translations),
so a joint's local frame is parallel to the model axes at bind pose and
"bone space" equals model space shifted to the joint origin. Animation
rotations below are therefore expressed about model axes:
  R_x(+a) pitches +Y toward +Z (leans forward / swings a hanging limb back)
  R_y(+a) turns +Z toward +X (toward the model's left)
  R_z(+a) rolls +X toward +Y

Models
------
characters/blockout.gltf   skinned humanoid, 20 joints, Body_LOD0/1/2, 7 animations
viewmodels/v_staff.gltf    first-person arm + staff, 4 joints, 4 animations
viewmodels/v_<item>.gltf   the staff's arm and animations holding another item (ITEM_VIEWMODELS)
props/crate.gltf           rigid 32x32x32 in crate
props/torch.gltf           rigid wall torch
props/barrier.gltf         rigid Arcane Barrier slab (MVP M8)
characters/covenant.gltf   robed mage on the blockout's rig: deep pointed hood, long cloak (Ashen Covenant, MVP M7)
characters/warden.gltf     robed mage on the blockout's rig: brimmed pointed hat, mantle, cape (Lantern Wardens, MVP M7)
"""

from __future__ import annotations

import math
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

from . import common as C
from . import layout as L
from . import quat as Q
from .gltf import GltfBuilder
from .mesh import MeshBuilder, Ring

INCH_TO_M = 1.0 / 39.3701
SCALE_TO_ENGINE = 39.3701
FPS = 30


# ===========================================================================
# Skeleton / FK / IK
# ===========================================================================

@dataclass
class Skeleton:
    names: list[str]
    parents: list[int]
    world: np.ndarray                     # (J, 3) bind positions, inches
    index: dict = field(default_factory=dict)

    def __post_init__(self):
        self.index = {n: i for i, n in enumerate(self.names)}

    @property
    def local(self) -> np.ndarray:
        out = self.world.copy()
        for i, p in enumerate(self.parents):
            if p >= 0:
                out[i] = self.world[i] - self.world[p]
        return out

    def fk(self, rot: dict, trans: dict):
        """World rotations and positions for a pose. rot: name -> local quat;
        trans: name -> local translation (overrides bind)."""
        loc = self.local
        wr = [None] * len(self.names)
        wp = np.zeros((len(self.names), 3))
        for i, name in enumerate(self.names):
            q = rot.get(name, Q.IDENTITY)
            t = np.asarray(trans.get(name, loc[i]), np.float64)
            p = self.parents[i]
            if p < 0:
                wr[i] = Q.normalize(q)
                wp[i] = t
            else:
                wr[i] = Q.normalize(Q.mul(wr[p], q))
                wp[i] = wp[p] + Q.rotate(wr[p], t)
        return wr, wp


def make_skeleton(spec):
    names = [s[0] for s in spec]
    idx = {n: i for i, n in enumerate(names)}
    parents = [idx[s[1]] if s[1] else -1 for s in spec]
    world = np.array([s[2] for s in spec], np.float64)
    return Skeleton(names, parents, world)


BLOCKOUT_JOINTS = [
    ("root", None, (0.0, 0.0, 0.0)),
    ("pelvis", "root", (0.0, 38.0, 0.0)),
    ("spine", "pelvis", (0.0, 44.0, 0.0)),
    ("chest", "spine", (0.0, 51.0, 0.0)),
    ("neck", "chest", (0.0, 60.5, 0.0)),
    ("head", "neck", (0.0, 64.0, 0.0)),
    ("clavicle_l", "chest", (1.5, 58.0, 0.0)),
    ("upper_arm_l", "clavicle_l", (7.5, 58.0, 0.0)),
    ("forearm_l", "upper_arm_l", (18.5, 58.0, 0.0)),
    ("hand_l", "forearm_l", (28.5, 58.0, 0.0)),
    ("clavicle_r", "chest", (-1.5, 58.0, 0.0)),
    ("upper_arm_r", "clavicle_r", (-7.5, 58.0, 0.0)),
    ("forearm_r", "upper_arm_r", (-18.5, 58.0, 0.0)),
    ("hand_r", "forearm_r", (-28.5, 58.0, 0.0)),
    ("thigh_l", "pelvis", (4.0, 37.0, 0.0)),
    ("shin_l", "thigh_l", (4.0, 20.5, 0.0)),
    ("foot_l", "shin_l", (4.0, 3.5, 0.0)),
    ("thigh_r", "pelvis", (-4.0, 37.0, 0.0)),
    ("shin_r", "thigh_r", (-4.0, 20.5, 0.0)),
    ("foot_r", "shin_r", (-4.0, 3.5, 0.0)),
]

ANKLE_HEIGHT = 3.5
# sole contact points (y, z) relative to the ankle at bind pose: heel, ball, toe tip
FOOT_CONTACTS = ((-3.1, -2.7), (-3.4, 4.0), (-3.4, 7.5))


def ankle_floor(pitch_deg: float) -> float:
    """Lowest ankle height that keeps every sole contact point above the
    ground for a given world foot pitch (positive = toes down). Rolling over
    the heel or the ball of the foot falls out of this automatically."""
    p = math.radians(pitch_deg)
    return max(-(cy * math.cos(p) - cz * math.sin(p)) for cy, cz in FOOT_CONTACTS) + 0.1


def solve_leg(sk: Skeleton, rot: dict, trans: dict, side: str, ankle_target, foot_pitch_world=0.0,
              knee_forward=True):
    """Analytic two-bone IK in the leg's sagittal plane (pelvis frame).
    Writes thigh/shin/foot rotations into rot. foot_pitch_world: degrees,
    positive = toes down, measured in the world sagittal plane."""
    th, sh, ft = f"thigh_{side}", f"shin_{side}", f"foot_{side}"
    wr, wp = sk.fk(rot, trans)
    pel = sk.index["pelvis"]
    hip = wp[sk.index[th]]
    q_pel = wr[pel]
    tgt = Q.rotate(Q.conj(q_pel), np.asarray(ankle_target, np.float64) - hip)
    dy, dz = tgt[1], tgt[2]
    l1 = float(np.linalg.norm(sk.world[sk.index[sh]] - sk.world[sk.index[th]]))
    l2 = float(np.linalg.norm(sk.world[sk.index[ft]] - sk.world[sk.index[sh]]))
    dist = math.hypot(dy, dz)
    dist = min(max(dist, abs(l1 - l2) + 1e-3), (l1 + l2) * 0.9995)
    phi = math.atan2(-dz, -dy)
    cos_a = (l1 * l1 + dist * dist - l2 * l2) / (2 * l1 * dist)
    alpha = math.acos(max(-1.0, min(1.0, cos_a)))
    t_thigh = phi - alpha if knee_forward else phi + alpha
    ky, kz = -l1 * math.cos(t_thigh), -l1 * math.sin(t_thigh)
    # direction from knee to the (clamped) target
    ang_t = math.atan2(-dz, -dy)
    ty, tz = -dist * math.cos(ang_t), -dist * math.sin(ang_t)
    t_shin_abs = math.atan2(-(tz - kz), -(ty - ky))
    rot[th] = Q.rx(math.degrees(t_thigh))
    rot[sh] = Q.rx(math.degrees(t_shin_abs - t_thigh))
    # foot: world orientation = pitch about X (keeps yaw of the root only)
    wr, _ = sk.fk(rot, trans)
    q_parent = wr[sk.index[sh]]
    q_world = Q.mul(wr[sk.index["root"]], Q.rx(foot_pitch_world))
    rot[ft] = Q.normalize(Q.mul(Q.conj(q_parent), q_world))


# ===========================================================================
# Blockout mesh
# ===========================================================================

def _j(sk, name):
    return sk.index[name]


# Tube sides of each body part at LOD 0, 1, 2 (0 = the LOD leaves the part out).
BODY_SIDES = {
    "torso": (14, 7, 7), "neck": (10, 6, 4), "head": (16, 8, 7), "arm": (10, 6, 5),
    "hand": (8, 5, 4), "thumb": (6, 4, 0), "leg": (10, 6, 6), "foot": (8, 5, 4),
    "pauldron": (10, 6, 0), "belt": (14, 8, 0),
}

TORSO_ROWS = [
    # y,    rs,  rf,  z-off, j0, j1, w0, keep
    (32.5, 5.6, 4.2, 0.0, "pelvis", "pelvis", 1.0, 2),
    (35.0, 6.6, 4.6, 0.0, "pelvis", "pelvis", 1.0, 1),
    (38.5, 7.0, 4.8, 0.0, "pelvis", "pelvis", 1.0, 2),
    (41.5, 6.4, 4.4, 0.0, "pelvis", "spine", 0.5, 1),
    (44.5, 6.2, 4.4, 0.1, "spine", "spine", 1.0, 2),
    (47.5, 6.7, 4.8, 0.2, "spine", "chest", 0.5, 1),
    (50.5, 7.4, 5.2, 0.3, "chest", "chest", 1.0, 2),
    (54.0, 8.0, 5.4, 0.4, "chest", "chest", 1.0, 1),
    (57.0, 8.2, 4.9, 0.1, "chest", "chest", 1.0, 2),
    (59.2, 7.0, 4.2, 0.0, "chest", "chest", 1.0, 1),
    (60.6, 3.6, 3.0, 0.0, "chest", "neck", 0.5, 2),
]


def _add_torso(mb: MeshBuilder, sk: Skeleton, lod: int, rows) -> None:
    """Torso tube (axis +Y, front +Z; u = 0.25 on the model's right) through `rows`."""
    y0, y1 = rows[0][0], rows[-1][0]
    rings = [Ring((0.0, y, z), rs, rf, (y1 - y) / (y1 - y0), _j(sk, j0), _j(sk, j1), w0, keep)
             for y, rs, rf, z, j0, j1, w0, keep in rows]
    mb.tube(rings, BODY_SIDES["torso"][lod], (0, 1, 0), (0, 0, 1), "torso", lod,
            cap_start="cap_cloth", cap_end="cap_cloth", bulge_start=0.6, bulge_end=0.3)


def _add_neck_and_head(mb: MeshBuilder, sk: Skeleton, lod: int) -> None:
    che, nec, hed = _j(sk, "chest"), _j(sk, "neck"), _j(sk, "head")
    neck = [Ring((0, 59.5, 0.2), 2.3, 2.4, 0.0, che, nec, 0.5),
            Ring((0, 61.5, 0.3), 2.2, 2.3, 0.5, nec, nec, 1.0, keep=0),
            Ring((0, 63.5, 0.4), 2.3, 2.4, 1.0, nec, hed, 0.5)]
    mb.tube(neck, BODY_SIDES["neck"][lod], (0, 1, 0), (0, 0, 1), "neck", lod)

    # ---- head (v = 0 at the crown, 1 at the chin)
    head = [
        (62.6, 2.4, 2.6, 0.4, 2), (63.6, 3.2, 3.6, 0.6, 1), (65.0, 3.6, 4.0, 0.5, 2),
        (66.7, 3.8, 4.2, 0.3, 1), (68.5, 3.9, 4.3, 0.1, 2), (70.2, 3.5, 3.9, 0.0, 1),
        (71.4, 2.5, 2.8, -0.1, 2), (72.0, 1.2, 1.4, -0.1, 0),
    ]
    rings = [Ring((0, y, z), rs, rf, (72.0 - y) / (72.0 - 62.6), hed, hed, 1.0, keep)
             for y, rs, rf, z, keep in head]
    if lod > 0:
        rings[-2] = Ring((0, 71.7, -0.1), 2.0, 2.3, (72.0 - 71.7) / 9.4, hed, hed, 1.0, 2)
    mb.tube(rings, BODY_SIDES["head"][lod], (0, 1, 0), (0, 0, 1), "head", lod,
            cap_start="cap_skin", cap_end="cap_hair", bulge_start=0.3, bulge_end=0.2)


def _add_arm(mb: MeshBuilder, sk: Skeleton, lod: int, side: str, sgn: float) -> None:
    """Bare arm (axis along +-X, front +Z)."""
    cla, upp, fore, hand = (_j(sk, f"{n}_{side}") for n in ("clavicle", "upper_arm", "forearm", "hand"))
    arm = [
        (5.0, 3.0, 3.0, upp, cla, 0.4, 2), (8.0, 2.9, 2.9, upp, cla, 0.85, 1),
        (11.5, 2.6, 2.7, upp, upp, 1.0, 2), (15.0, 2.2, 2.4, upp, upp, 1.0, 0),
        (17.3, 2.0, 2.1, upp, fore, 0.75, 1), (18.5, 2.0, 2.05, upp, fore, 0.5, 2),
        (19.7, 2.05, 2.1, fore, upp, 0.75, 1), (23.0, 2.1, 2.2, fore, fore, 1.0, 0),
        (27.0, 1.5, 1.8, fore, fore, 1.0, 1), (28.6, 1.4, 1.7, fore, hand, 0.5, 2),
    ]
    rings = [Ring((sgn * x, 58.0, 0.0), rs, rf, (x - 5.0) / (28.6 - 5.0), j0, j1, w0, keep)
             for x, rs, rf, j0, j1, w0, keep in arm]
    mb.tube(rings, BODY_SIDES["arm"][lod], (sgn, 0, 0), (0, 0, 1), "arm", lod, cap_end="cap_skin")


def _add_hand(mb: MeshBuilder, sk: Skeleton, lod: int, side: str, sgn: float) -> None:
    """Hand (palm down, thickness along Y, width along Z) and thumb."""
    fore, hand = _j(sk, f"forearm_{side}"), _j(sk, f"hand_{side}")
    hand_r = [(28.2, 0.9, 1.5, hand, fore, 0.7, 2), (30.0, 1.05, 1.85, hand, hand, 1.0, 1),
              (32.3, 0.95, 1.9, hand, hand, 1.0, 2), (34.2, 0.7, 1.7, hand, hand, 1.0, 1),
              (35.6, 0.4, 1.3, hand, hand, 1.0, 2)]
    rings = [Ring((sgn * x, 58.0, 0.0), rs, rf, (x - 28.2) / (35.6 - 28.2), j0, j1, w0, keep)
             for x, rs, rf, j0, j1, w0, keep in hand_r]
    mb.tube(rings, BODY_SIDES["hand"][lod], (sgn, 0, 0), (0, 0, 1), "hand", lod,
            cap_start="cap_skin", cap_end="cap_skin", bulge_end=0.2)
    if BODY_SIDES["thumb"][lod]:
        a = np.array([sgn * 29.5, 57.6, 1.5])
        b = np.array([sgn * 32.4, 57.3, 3.1])
        ax = b - a
        thumb = [Ring(tuple(a), 0.55, 0.55, 0.0, hand), Ring(tuple((a + b) / 2), 0.5, 0.5, 0.5, hand),
                 Ring(tuple(b), 0.42, 0.42, 1.0, hand)]
        mb.tube(thumb, BODY_SIDES["thumb"][lod], ax, (0, 1, 0), "hand", lod, cap_start="cap_skin",
                cap_end="cap_skin", bulge_end=0.25)


def _add_leg(mb: MeshBuilder, sk: Skeleton, lod: int, side: str, sgn: float) -> None:
    """Trousered leg (axis -Y, front +Z)."""
    pel, thi, shi, foo = _j(sk, "pelvis"), _j(sk, f"thigh_{side}"), _j(sk, f"shin_{side}"), _j(sk, f"foot_{side}")
    leg = [
        (38.5, 4.4, 4.8, 0.0, pel, thi, 0.6, 2), (35.5, 4.3, 4.6, 0.1, thi, pel, 0.8, 1),
        (31.0, 3.9, 4.3, 0.2, thi, thi, 1.0, 2), (26.0, 3.3, 3.6, 0.2, thi, thi, 1.0, 0),
        (22.0, 2.6, 2.9, 0.2, thi, shi, 0.75, 1), (20.5, 2.5, 2.8, 0.25, thi, shi, 0.5, 2),
        (19.0, 2.5, 2.8, 0.1, shi, thi, 0.75, 1), (15.0, 2.5, 3.0, -0.3, shi, shi, 1.0, 2),
        (10.0, 2.0, 2.3, -0.1, shi, shi, 1.0, 0), (5.5, 1.7, 1.9, 0.0, shi, shi, 1.0, 1),
        (3.8, 1.6, 1.8, 0.0, shi, foo, 0.5, 2),
    ]
    rings = [Ring((sgn * 4.0, y, z), rs, rf, (38.5 - y) / (38.5 - 3.8), j0, j1, w0, keep)
             for y, rs, rf, z, j0, j1, w0, keep in leg]
    mb.tube(rings, BODY_SIDES["leg"][lod], (0, -1, 0), (0, 0, 1), "leg", lod, cap_end="cap_leather")


def _add_foot(mb: MeshBuilder, sk: Skeleton, lod: int, side: str, sgn: float) -> None:
    """Boot (axis +Z, front +Y: laces on top at u = 0.5, sole at the seam)."""
    foo = _j(sk, f"foot_{side}")
    foot = [(-2.6, 1.5, 1.6, 2.0, 2), (-1.0, 1.7, 2.1, 2.2, 1), (1.5, 1.8, 1.9, 2.0, 2),
            (4.0, 1.9, 1.5, 1.6, 1), (6.2, 1.8, 1.1, 1.2, 2), (7.4, 1.4, 0.8, 0.9, 2)]
    rings = [Ring((sgn * 4.0, cy, z), rs, rf, (z + 2.6) / 10.0, foo, foo, 1.0, keep)
             for z, rs, rf, cy, keep in foot]
    mb.tube(rings, BODY_SIDES["foot"][lod], (0, 0, 1), (0, 1, 0), "foot", lod,
            cap_start="cap_leather", cap_end="cap_leather", bulge_end=0.3)


def _add_pauldron(mb: MeshBuilder, sk: Skeleton, lod: int, side: str, sgn: float) -> None:
    """Dome over the shoulder (team band in the texture)."""
    if not BODY_SIDES["pauldron"][lod]:
        return
    cla, upp = _j(sk, f"clavicle_{side}"), _j(sk, f"upper_arm_{side}")
    ctr = np.array([sgn * 8.0, 58.4, 0.0])
    a = np.array([sgn * 0.5, 1.0, 0.0])
    a /= np.linalg.norm(a)
    R = 3.9
    rings = []
    for k, phi in enumerate((0.35, 0.85, 1.25, 1.62)):
        rings.append(Ring(tuple(ctr + a * R * math.cos(phi)), R * math.sin(phi), R * math.sin(phi) * 1.05,
                          k / 3.0, upp, cla, 0.5))
    mb.tube(rings, BODY_SIDES["pauldron"][lod], -a, (0, 0, 1), "pauldron", lod,
            cap_start="pauldron", cap_end="cap_leather", bulge_start=0.15, smooth_angle=70)


def _add_belt(mb: MeshBuilder, sk: Skeleton, lod: int) -> None:
    """Closed band around the hips."""
    if not BODY_SIDES["belt"][lod]:
        return
    pel, spi = _j(sk, "pelvis"), _j(sk, "spine")
    belt = [Ring((0, 41.2, 0.0), 6.5, 4.45, 0.0, pel, spi, 0.7), Ring((0, 41.2, 0.05), 7.0, 4.95, 0.1, pel, spi, 0.7),
            Ring((0, 39.0, 0.05), 7.3, 5.15, 0.9, pel, pel, 1.0), Ring((0, 39.0, 0.0), 6.85, 4.7, 1.0, pel, pel, 1.0)]
    mb.tube(belt, BODY_SIDES["belt"][lod], (0, -1, 0), (0, 0, 1), "belt", lod, smooth_angle=50)


def _add_tabard(mb: MeshBuilder, sk: Skeleton, lod: int) -> None:
    """Front panel following the body contour (team colour)."""
    pel, spi, che = _j(sk, "pelvis"), _j(sk, "spine"), _j(sk, "chest")
    rows = [(56.0, 2.6, 6.0, che, che, 1.0), (50.0, 3.0, 5.85, che, che, 1.0),
            (44.5, 3.0, 4.95, spi, spi, 1.0), (40.1, 3.1, 5.6, pel, spi, 0.7),
            (35.0, 3.2, 5.1, pel, pel, 1.0), (29.0, 3.3, 5.0, pel, pel, 1.0)]
    if lod == 2:
        rows = [rows[0], rows[3], rows[5]]
    th = 0.25
    pos, uvs, tris, jw = [], [], [], []
    y_top, y_bot = rows[0][0], rows[-1][0]
    for y, hw, z, j0, j1, w0 in rows:
        v = (y_top - y) / (y_top - y_bot)
        for x, u in ((-hw, 0.0), (hw, 1.0)):          # front face (model right -> left)
            pos.append((x, y, z + th))
            uvs.append(mb._uv("tabard", u, v))
            jw.append((j0, j1, w0))
        for x, u in ((-hw, 0.0), (hw, 1.0)):          # back face
            pos.append((x, y, z - th))
            uvs.append(mb._uv("cap_cloth", u, v))
            jw.append((j0, j1, w0))
    for i in range(len(rows) - 1):
        a = i * 4
        b = a + 4
        # front (+Z facing): rows go downward, x from -hw to +hw
        tris += [(a + 0, b + 0, b + 1), (a + 0, b + 1, a + 1)]
        # back (-Z facing)
        tris += [(a + 2, a + 3, b + 3), (a + 2, b + 3, b + 2)]
        # sides
        tris += [(a + 1, b + 1, b + 3), (a + 1, b + 3, a + 3)]
        tris += [(a + 0, a + 2, b + 2), (a + 0, b + 2, b + 0)]
    last = (len(rows) - 1) * 4
    tris += [(last + 0, last + 2, last + 3), (last + 0, last + 3, last + 1)]   # bottom hem
    tris += [(0, 1, 3), (0, 3, 2)]                                             # top edge
    mb.triangles(pos, uvs, tris, jw, smooth_angle=35)


def build_blockout_mesh(sk: Skeleton, lod: int) -> MeshBuilder:
    """The bare humanoid: trousers, tabard, pauldrons and a belt."""
    mb = MeshBuilder(L.BLOCKOUT_SIZE, L.BLOCKOUT, skinned=True)
    _add_torso(mb, sk, lod, TORSO_ROWS)
    _add_neck_and_head(mb, sk, lod)
    for side, sgn in (("l", 1.0), ("r", -1.0)):
        _add_arm(mb, sk, lod, side, sgn)
        _add_hand(mb, sk, lod, side, sgn)
        _add_leg(mb, sk, lod, side, sgn)
        _add_foot(mb, sk, lod, side, sgn)
        _add_pauldron(mb, sk, lod, side, sgn)
    _add_belt(mb, sk, lod)
    _add_tabard(mb, sk, lod)
    return mb


# ===========================================================================
# Blockout animations
# ===========================================================================

def _base_upper(breath: float = 0.0) -> dict:
    """Ready stance upper body: right hand forward holding a focus."""
    b = breath
    return {
        "spine": Q.rx(2.0 + 0.6 * b),
        "chest": Q.rx(-1.0 - 1.2 * b),
        "neck": Q.rx(1.0 + 0.5 * b),
        "head": Q.rx(-1.5),
        "clavicle_l": Q.rz(1.0 + 1.0 * b),
        "clavicle_r": Q.rz(-1.0 - 1.0 * b),
        "upper_arm_l": Q.chain(Q.rx(-8.0), Q.rz(-74.0)),
        "forearm_l": Q.ry(-25.0),
        "hand_l": Q.rz(-6.0),
        "upper_arm_r": Q.chain(Q.rx(-20.0), Q.rz(75.0)),
        "forearm_r": Q.ry(80.0),
        "hand_r": Q.rx(-8.0),
    }


def _stand(sk: Skeleton, rot: dict, trans: dict, pelvis_drop=0.0, stance=4.3, ankle_z=(0.0, 0.0)):
    trans["pelvis"] = (0.0, 38.0 - pelvis_drop, 0.0)
    solve_leg(sk, rot, trans, "l", (stance, ANKLE_HEIGHT, ankle_z[0]))
    solve_leg(sk, rot, trans, "r", (-stance, ANKLE_HEIGHT, ankle_z[1]))


def anim_idle(sk, t, dur):
    p = t / dur
    b = math.sin(2 * math.pi * p)
    rot = _base_upper(b)
    trans = {}
    _stand(sk, rot, trans, pelvis_drop=0.45 + 0.12 * (0.5 - 0.5 * b), ankle_z=(0.8, -0.6))
    return rot, trans


@dataclass
class Gait:
    stride: float
    lift: float
    stance: float
    height: float     # pelvis joint height
    bob: float
    lean: float
    twist: float
    arm_swing: float
    elbow: float


WALK = Gait(stride=8.5, lift=3.2, stance=0.62, height=37.3, bob=0.55, lean=3.0, twist=5.0, arm_swing=16.0, elbow=22.0)
RUN = Gait(stride=10.5, lift=8.5, stance=0.38, height=35.6, bob=1.1, lean=11.0, twist=8.0, arm_swing=34.0, elbow=78.0)


def _foot_track(phase: float, g: Gait):
    """Ankle (z offset, height) and world foot pitch for a gait phase. Phase 0
    is heel strike with the foot forward."""
    if phase < g.stance:
        q = phase / g.stance
        z = g.stride - 2 * g.stride * q
        if q < 0.12:
            pitch = -14.0 * (1.0 - q / 0.12)                      # heel strike: toes up
        elif q > 0.7:
            pitch = 28.0 * ((q - 0.7) / 0.3) ** 1.5               # heel off: toes down
        else:
            pitch = 0.0
        y = ankle_floor(pitch)                                    # roll over heel / ball
    else:
        q = (phase - g.stance) / (1.0 - g.stance)
        s = Q.ease(q)
        z = -g.stride + 2 * g.stride * s
        pitch = 28.0 * (1.0 - q) ** 2 - 14.0 * Q.ease((q - 0.6) / 0.4)
        y = max(ankle_floor(pitch), ANKLE_HEIGHT + g.lift * math.sin(math.pi * q) ** 1.3)
    return z, y, pitch


def _anim_gait(sk, t, dur, g: Gait):
    p = (t / dur) % 1.0
    zl, yl, pl = _foot_track(p, g)
    zr, yr, pr = _foot_track((p + 0.5) % 1.0, g)
    mid = g.stance / 2.0
    bob = -g.bob * math.cos(4 * math.pi * (p - mid))
    ph = 2 * math.pi * p
    rot = {
        "pelvis": Q.chain(Q.ry(g.twist * math.cos(ph)), Q.rx(g.lean * 0.5), Q.rz(1.5 * math.sin(ph))),
        "spine": Q.chain(Q.rx(g.lean * 0.35), Q.ry(-g.twist * 0.6 * math.cos(ph))),
        "chest": Q.chain(Q.rx(g.lean * 0.15), Q.ry(-g.twist * 0.9 * math.cos(ph))),
        "neck": Q.rx(-g.lean * 0.4),
        "head": Q.rx(-g.lean * 0.3),
    }
    swing_l = -g.arm_swing * math.cos(ph)       # left arm back at left heel strike
    swing_r = -swing_l
    rot["upper_arm_l"] = Q.chain(Q.rx(-swing_l), Q.rz(-76.0))
    rot["upper_arm_r"] = Q.chain(Q.rx(-swing_r), Q.rz(76.0))
    rot["forearm_l"] = Q.ry(-(g.elbow + 0.35 * max(0.0, swing_l)))
    rot["forearm_r"] = Q.ry(g.elbow + 0.35 * max(0.0, swing_r))
    rot["clavicle_l"] = Q.ry(-2.0 * math.cos(ph))
    rot["clavicle_r"] = Q.ry(-2.0 * math.cos(ph))
    trans = {"pelvis": (0.0, g.height + bob, 0.0)}
    solve_leg(sk, rot, trans, "l", (4.2, yl, zl), pl)
    solve_leg(sk, rot, trans, "r", (-4.2, yr, zr), pr)
    return rot, trans


def anim_walk(sk, t, dur):
    return _anim_gait(sk, t, dur, WALK)


def anim_run(sk, t, dur):
    return _anim_gait(sk, t, dur, RUN)


_KNEEL_CACHE: dict = {}


def _kneel_ankle_z(sk, rot, trans) -> float:
    """Back-leg ankle z that rests the right knee on the floor (knee joint
    ~2.8 in up, the knee's radius). Searched once and cached."""
    if "z" not in _KNEEL_CACHE:
        best, best_err = -10.0, 1e9
        for z in np.linspace(-4.0, -18.0, 57):
            r = dict(rot)
            solve_leg(sk, r, trans, "r", (-4.4, 5.0, float(z)), 13.0)
            knee_y = sk.fk(r, trans)[1][sk.index["shin_r"]][1]
            if abs(knee_y - 2.8) < best_err:
                best, best_err = float(z), abs(knee_y - 2.8)
        _KNEEL_CACHE["z"] = best
    return _KNEEL_CACHE["z"]


def anim_crouch_idle(sk, t, dur):
    """One knee down, hunched forward so the head stays close to the 36-unit
    crouched hull (PROJECT_PLAN 7.2)."""
    b = math.sin(2 * math.pi * t / dur)
    rot = {
        "pelvis": Q.rx(22.0),
        "spine": Q.rx(20.0 + 0.6 * b),
        "chest": Q.rx(16.0 - 1.0 * b),
        "neck": Q.rx(-24.0),
        "head": Q.rx(-30.0),
        "clavicle_l": Q.rz(1.0 * b),
        "clavicle_r": Q.rz(-1.0 * b),
        "upper_arm_l": Q.chain(Q.rx(-30.0), Q.rz(-74.0)),
        "forearm_l": Q.ry(-52.0),
        "hand_l": Q.rz(-10.0),
        "upper_arm_r": Q.chain(Q.rx(-40.0), Q.rz(72.0)),
        "forearm_r": Q.ry(58.0),
        "hand_r": Q.rx(-12.0),
    }
    trans = {"pelvis": (0.0, 12.5, -6.0)}
    z_back = _kneel_ankle_z(sk, rot, trans)
    trans = {"pelvis": (0.0, 12.5 + 0.15 * b, -6.0)}
    # left foot planted forward, right knee on the floor with the toes tucked under
    solve_leg(sk, rot, trans, "l", (4.6, ANKLE_HEIGHT, 6.5), 0.0)
    solve_leg(sk, rot, trans, "r", (-4.4, 5.0, z_back), 13.0)
    return rot, trans


def _pose_lerp(a: tuple, b: tuple, s: float):
    ra, ta = a
    rb, tb = b
    rot = {}
    for k in set(ra) | set(rb):
        rot[k] = Q.slerp(ra.get(k, Q.IDENTITY), rb.get(k, Q.IDENTITY), s)
    trans = {}
    for k in set(ta) | set(tb):
        va = np.asarray(ta.get(k, tb.get(k)), np.float64)
        vb = np.asarray(tb.get(k, ta.get(k)), np.float64)
        trans[k] = va + (vb - va) * s
    return rot, trans


def _keyframed(keys, t, easing=Q.ease):
    """keys: [(time, pose)] with poses (rot, trans); eased interpolation."""
    if t <= keys[0][0]:
        return keys[0][1]
    for (t0, p0), (t1, p1) in zip(keys, keys[1:]):
        if t <= t1:
            s = (t - t0) / (t1 - t0)
            return _pose_lerp(p0, p1, easing(s))
    return keys[-1][1]


def _idle_pose(sk):
    return anim_idle(sk, 0.0, 2.0)


def anim_cast(sk, t, dur):
    rest = _idle_pose(sk)
    r0, t0 = rest

    def with_(base, **over):
        rot = dict(base[0])
        rot.update(over)
        return rot, dict(base[1])
    windup = with_(rest,
                   chest=Q.chain(Q.ry(-12.0), Q.rx(-2.0)),
                   upper_arm_r=Q.chain(Q.rx(25.0), Q.rz(68.0)),
                   forearm_r=Q.ry(115.0),
                   hand_r=Q.rx(15.0),
                   upper_arm_l=Q.chain(Q.rx(-18.0), Q.rz(-70.0)))
    thrust = with_(rest,
                   spine=Q.rx(6.0),
                   chest=Q.chain(Q.ry(16.0), Q.rx(3.0)),
                   head=Q.chain(Q.ry(-10.0), Q.rx(-4.0)),
                   upper_arm_r=Q.chain(Q.rx(-6.0), Q.ry(86.0)),
                   forearm_r=Q.ry(6.0),
                   hand_r=Q.rx(-12.0),
                   upper_arm_l=Q.chain(Q.rx(14.0), Q.rz(-72.0)),
                   forearm_l=Q.ry(-35.0))
    hold = with_(thrust, forearm_r=Q.ry(14.0), chest=Q.chain(Q.ry(12.0), Q.rx(2.0)))
    keys = [(0.0, rest), (0.12, windup), (0.21, thrust), (0.32, hold), (0.6, rest)]
    return _keyframed(keys, t)


def anim_death(sk, t, dur):
    rest = _idle_pose(sk)

    def pose(pelvis_rot, pelvis_pos, **over):
        rot = dict(rest[0])
        rot["pelvis"] = pelvis_rot
        rot.update(over)
        return rot, {"pelvis": pelvis_pos}
    hit = pose(Q.rx(-6.0), (0.0, 37.6, -1.5),
               chest=Q.rx(-16.0), neck=Q.rx(-10.0), head=Q.rx(-18.0),
               upper_arm_l=Q.chain(Q.rx(10.0), Q.rz(-40.0)), forearm_l=Q.ry(-30.0),
               upper_arm_r=Q.chain(Q.rx(10.0), Q.rz(40.0)), forearm_r=Q.ry(30.0),
               thigh_l=Q.rx(-4.0), thigh_r=Q.rx(-4.0), shin_l=Q.rx(6.0), shin_r=Q.rx(6.0))
    buckle = pose(Q.rx(-14.0), (0.0, 31.0, -4.5),
                  spine=Q.rx(-6.0), chest=Q.rx(-12.0), neck=Q.rx(-6.0), head=Q.rx(-14.0),
                  upper_arm_l=Q.chain(Q.rx(20.0), Q.rz(-30.0)), forearm_l=Q.ry(-45.0),
                  upper_arm_r=Q.chain(Q.rx(20.0), Q.rz(30.0)), forearm_r=Q.ry(45.0),
                  thigh_l=Q.rx(-30.0), thigh_r=Q.rx(-24.0), shin_l=Q.rx(55.0), shin_r=Q.rx(48.0),
                  foot_l=Q.rx(-12.0), foot_r=Q.rx(-12.0))
    fall = pose(Q.rx(-62.0), (0.0, 15.0, -13.0),
                spine=Q.rx(-8.0), chest=Q.rx(-8.0), neck=Q.rx(4.0), head=Q.rx(8.0),
                upper_arm_l=Q.chain(Q.rx(40.0), Q.rz(-20.0)), forearm_l=Q.ry(-25.0),
                upper_arm_r=Q.chain(Q.rx(40.0), Q.rz(20.0)), forearm_r=Q.ry(25.0),
                thigh_l=Q.rx(-26.0), thigh_r=Q.rx(-18.0), shin_l=Q.rx(40.0), shin_r=Q.rx(30.0),
                foot_l=Q.rx(-6.0), foot_r=Q.rx(-6.0))
    impact = pose(Q.rx(-90.0), (0.0, 5.6, -18.0),
                  spine=Q.rx(0.0), chest=Q.rx(0.0), neck=Q.rx(6.0), head=Q.chain(Q.ry(18.0), Q.rx(6.0)),
                  clavicle_l=Q.rz(0.0), clavicle_r=Q.rz(0.0),
                  upper_arm_l=Q.chain(Q.rx(6.0), Q.rz(-12.0)), forearm_l=Q.ry(-20.0), hand_l=Q.rz(0.0),
                  upper_arm_r=Q.chain(Q.rx(6.0), Q.rz(14.0)), forearm_r=Q.ry(28.0), hand_r=Q.rx(0.0),
                  thigh_l=Q.chain(Q.rz(6.0), Q.rx(-6.0)), thigh_r=Q.chain(Q.rz(-4.0), Q.rx(-14.0)),
                  shin_l=Q.rx(8.0), shin_r=Q.rx(22.0), foot_l=Q.rx(10.0), foot_r=Q.rx(4.0))
    bounce = pose(Q.rx(-85.0), (0.0, 7.2, -18.5), **{k: v for k, v in impact[0].items() if k != "pelvis"})
    settle = impact
    keys = [(0.0, rest), (0.12, hit), (0.38, buckle), (0.78, fall), (0.95, impact), (1.04, bounce), (1.2, settle)]

    def easing(s):
        return Q.ease(s)
    # gravity: accelerate during the fall segment
    tk = t
    if 0.38 <= t <= 0.95:
        a = (t - 0.38) / (0.95 - 0.38)
        tk = 0.38 + (0.95 - 0.38) * (a ** 1.6)
    rot, trans = _keyframed(keys, tk, easing)
    # feet stay planted while the knees buckle, then lift as the body falls
    w = 1.0 - Q.ease((t - 0.62) / 0.22)
    if w > 0.0:
        rot = dict(rot)
        ik = dict(rot)
        solve_leg(sk, ik, trans, "l", (4.3, ANKLE_HEIGHT, 0.8), 0.0)
        solve_leg(sk, ik, trans, "r", (-4.3, ANKLE_HEIGHT, -0.6), 0.0)
        for j in ("thigh_l", "shin_l", "foot_l", "thigh_r", "shin_r", "foot_r"):
            rot[j] = Q.slerp(rot.get(j, Q.IDENTITY), ik[j], w)
    return rot, trans


def _jump_takeoff(sk, t):
    """0 - 0.16 s: dip, then drive up rolling onto the balls of the feet."""
    rest = _idle_pose(sk)
    rot = dict(rest[0])
    if t <= 0.08:
        s = Q.ease(t / 0.08)
        y = 37.55 - 2.4 * s
        pitch = 0.0
        rot["spine"] = Q.slerp(rest[0]["spine"], Q.rx(9.0), s)
        rot["upper_arm_l"] = Q.slerp(rest[0]["upper_arm_l"], Q.chain(Q.rx(25.0), Q.rz(-72.0)), s)
    else:
        s = Q.ease((t - 0.08) / 0.08)
        y = 35.15 + 5.6 * s
        pitch = 38.0 * s
        rot["spine"] = Q.slerp(Q.rx(9.0), Q.rx(-2.0), s)
        rot["upper_arm_l"] = Q.slerp(Q.chain(Q.rx(25.0), Q.rz(-72.0)), Q.chain(Q.rx(-35.0), Q.rz(-62.0)), s)
        rot["upper_arm_r"] = Q.slerp(rest[0]["upper_arm_r"], Q.chain(Q.rx(-40.0), Q.rz(66.0)), s)
    trans = {"pelvis": (0.0, y, 0.0)}
    floor = ankle_floor(pitch)
    solve_leg(sk, rot, trans, "l", (4.3, floor, 0.8), pitch)
    solve_leg(sk, rot, trans, "r", (-4.3, floor, -0.6), pitch)
    return rot, trans


def anim_jump(sk, t, dur):
    if t <= 0.16:
        return _jump_takeoff(sk, t)
    off = _jump_takeoff(sk, 0.16)
    rot = dict(off[0])
    rot.update(spine=Q.rx(6.0), thigh_l=Q.rx(-48.0), thigh_r=Q.rx(-40.0), shin_l=Q.rx(78.0),
               shin_r=Q.rx(70.0), foot_l=Q.rx(6.0), foot_r=Q.rx(10.0),
               upper_arm_l=Q.chain(Q.rx(-20.0), Q.rz(-58.0)), forearm_l=Q.ry(-40.0),
               upper_arm_r=Q.chain(Q.rx(-28.0), Q.rz(66.0)), forearm_r=Q.ry(70.0))
    tuck = (rot, {"pelvis": (0.0, 39.0, 0.0)})
    return _keyframed([(0.16, off), (0.4, tuck)], t)


BLOCKOUT_ANIMS = [
    # name, duration (s), loop, function
    ("idle", 2.0, True, anim_idle),
    ("walk", 1.0, True, anim_walk),
    ("run", 0.8, True, anim_run),
    ("crouch_idle", 2.0, True, anim_crouch_idle),
    ("cast", 0.6, False, anim_cast),
    ("death", 1.2, False, anim_death),
    ("jump", 0.4, False, anim_jump),
]


def ground_clamp(sk: Skeleton, mesh, rot: dict, trans: dict):
    """Lift the pelvis so no skinned LOD0 vertex goes below the floor (y = 0).
    Used on every blockout frame; IK-driven poses are unaffected."""
    wr, wp = sk.fk(rot, trans)
    mats = []
    for i in range(len(sk.names)):
        m = np.eye(4)
        m[:3, :3] = Q.to_matrix(wr[i])
        m[:3, 3] = wp[i] - m[:3, :3] @ sk.world[i]      # world * inverse bind (pure translation)
        mats.append(m)
    mats = np.array(mats)
    p = np.c_[mesh.positions.astype(np.float64), np.ones(len(mesh.positions))]
    y = np.zeros(len(p))
    for c in range(2):
        w = mesh.weights[:, c].astype(np.float64)
        y += w * np.einsum("nj,nj->n", mats[mesh.joints[:, c], 1, :], p)
    low = float(y.min())
    if low < 0.0:
        px, py, pz = trans.get("pelvis", sk.local[sk.index["pelvis"]])
        trans = dict(trans)
        trans["pelvis"] = (px, py - low, pz)
    return rot, trans


# ===========================================================================
# Shared export helpers
# ===========================================================================

def _sample_anim(sk: Skeleton, func, dur: float, loop: bool, translate_joints=("root", "pelvis")):
    """Sample at 30 fps including both end points (frames = dur*30 + 1).
    For loops the last key equals the first, so LINEAR playback wraps
    without a hitch."""
    whole = int(math.floor(dur * FPS + 1e-6))
    times = np.arange(whole + 1, dtype=np.float64) / FPS
    if dur - times[-1] > 1e-6:          # e.g. 0.35 s: keys every 1/30 s plus an exact end key
        times = np.append(times, dur)
    n = len(times)
    rots = {name: [] for name in sk.names}
    trs = {name: [] for name in translate_joints}
    local = sk.local
    for i, t in enumerate(times):
        tt = 0.0 if (loop and i == n - 1) else t
        rot, trans = func(sk, tt, dur)
        for name in sk.names:
            rots[name].append(Q.normalize(rot.get(name, Q.IDENTITY)))
        for name in translate_joints:
            trs[name].append(np.asarray(trans.get(name, local[sk.index[name]]), np.float64))
    # keep consecutive quaternions in the same hemisphere
    for name in sk.names:
        seq = rots[name]
        for i in range(1, len(seq)):
            if float(np.dot(seq[i], seq[i - 1])) < 0:
                seq[i] = -seq[i]
        if loop and float(np.dot(seq[-1], seq[0])) < 0:
            pass  # last == first by construction
    return times, rots, trs


def _export_skeletal(path: Path, sk: Skeleton, meshes: list[tuple[str, object]], material: str,
                     image_uri: str, anims, translate_joints=("root", "pelvis")):
    g = GltfBuilder()
    mat = g.add_material(material, image_uri)
    loc = sk.local * INCH_TO_M
    node_of = []
    for i, name in enumerate(sk.names):
        node_of.append(g.add_node(name=name, translation=list(loc[i])))
    for i, p in enumerate(sk.parents):
        if p >= 0:
            g.doc["nodes"][node_of[p]].setdefault("children", []).append(node_of[i])
    ibm = np.zeros((len(sk.names), 4, 4), np.float32)
    for i in range(len(sk.names)):
        m = np.eye(4, dtype=np.float32)
        m[:3, 3] = -sk.world[i] * INCH_TO_M
        ibm[i] = m.T            # glTF matrices are column-major
    skin = g.add_skin("Armature", node_of, ibm, node_of[0])
    mesh_nodes = []
    for mname, mesh in meshes:
        mi = g.add_mesh(mname, mesh, mat)
        mesh_nodes.append(g.add_node(name=mname, mesh=mi, skin=skin))
    for name, dur, loop, func in anims:
        times, rots, trs = _sample_anim(sk, func, dur, loop, translate_joints)
        channels = []
        for jn in translate_joints:
            channels.append((node_of[sk.index[jn]], "translation", np.array(trs[jn]) * INCH_TO_M))
        for jn in sk.names:
            channels.append((node_of[sk.index[jn]], "rotation", np.array(rots[jn])))
        g.add_animation(name, times, channels)
    g.set_scene_nodes([node_of[0]] + mesh_nodes)
    g.doc["asset"]["extras"] = {"units": "metres", "up": "+Y", "forward": "+Z",
                                "source": "tools/content_gen/assets/models.py"}
    g.write(path)
    return g


def _to_engine(v):
    """glTF axes -> engine axes (no scaling): x = z, y = x, z = y."""
    return (v[2], v[0], v[1])


def _fmt(v):
    return " ".join(f"{x:g}" for x in (round(float(c), 2) + 0.0 for c in v))


def _hitbox_from_mesh(mesh, sk: Skeleton, bone: str, extra_bones=(), pad=0.0):
    """Tight AABB (inches, glTF axes) of the LOD0 vertices weighted >= 0.5 to
    `bone` (or to any of extra_bones), relative to the bone's bind position,
    converted to engine axes. 50/50 blend rings belong to both neighbours, so
    boxes along a limb meet without gaps."""
    ji = sk.index[bone]
    want = [ji] + [sk.index[b] for b in extra_bones]
    sel = np.zeros(len(mesh.positions), bool)
    for j in want:
        sel |= ((mesh.joints[:, 0] == j) & (mesh.weights[:, 0] >= 0.5)) | \
               ((mesh.joints[:, 1] == j) & (mesh.weights[:, 1] >= 0.5))
    pts = mesh.positions[sel].astype(np.float64)
    if len(pts) == 0:
        raise ValueError(f"no vertices for bone {bone}")
    lo = pts.min(axis=0) - pad - sk.world[ji]
    hi = pts.max(axis=0) + pad - sk.world[ji]
    lo_e, hi_e = _to_engine(lo), _to_engine(hi)
    lo_e = [math.floor(c * 10) / 10 for c in lo_e]
    hi_e = [math.ceil(c * 10) / 10 for c in hi_e]
    return lo_e, hi_e


def _write_gqc(path: Path, name: str, source: str, lods, anims, hitboxes, attachments, events, notes):
    lines = [f"// {path.name} -- generated by tools/content_gen/generate_assets.py. Do not edit by hand."]
    lines += [f"// {n}" for n in notes]
    lines += [
        "//",
        "// Units/axes: hitbox mins/maxs and attachment offsets are ENGINE units (inches) on ENGINE axes",
        "// (+X forward, +Y left, +Z up), measured from the bone's bind-pose origin with model-space",
        "// orientation (all bind rotations are identity). modelc converts them to bone space.",
        "",
        f"model {name} {{",
        f"    source \"{source}\"",
        f"    scale {SCALE_TO_ENGINE}",
    ]
    for lod in lods:
        lines.append("    lod " + " ".join(str(x) if not isinstance(x, str) else f"\"{x}\"" for x in lod))
    for a, loop, dur in anims:
        lines.append(f"    anim {a}{' loop' if loop else ''}" + (f"    // {dur:g} s" if dur else ""))
    for bone, group, lo, hi in hitboxes:
        lines.append(f"    hitbox {{ bone {bone}  group {group}  mins {_fmt(lo)}  maxs {_fmt(hi)} }}")
    for aname, bone, off in attachments:
        lines.append(f"    attachment {{ name {aname}  bone {bone}  offset {_fmt(off)} }}")
    for anim, frame, ename in events:
        lines.append(f"    event {{ anim {anim}  frame {frame}  name {ename} }}")
    lines += ["}", ""]
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines), encoding="utf-8", newline="\n")


# ===========================================================================
# Character blockout
# ===========================================================================

BLOCKOUT_HITBOXES = [
    # bone, group, extra bones whose vertices the box also covers
    ("head", "head", ("neck",)), ("chest", "chest", ()), ("spine", "stomach", ()), ("pelvis", "stomach", ()),
    ("upper_arm_l", "arm", ()), ("forearm_l", "arm", ()), ("hand_l", "arm", ()),
    ("upper_arm_r", "arm", ()), ("forearm_r", "arm", ()), ("hand_r", "arm", ()),
    ("thigh_l", "leg", ()), ("shin_l", "leg", ()), ("foot_l", "leg", ()),
    ("thigh_r", "leg", ()), ("shin_r", "leg", ()), ("foot_r", "leg", ()),
]

# name, bone, offset in glTF inches relative to the bone (converted on write)
BLOCKOUT_ATTACHMENTS = [
    ("hand_r", "hand_r", (-3.2, -0.6, 0.0)),
    ("hand_l", "hand_l", (3.2, -0.6, 0.0)),
    ("focus", "hand_r", (-3.2, -0.6, 0.0)),
    ("eyes", "head", (0.0, 3.6, 3.9)),
    ("chest", "chest", (0.0, 3.0, 5.6)),
    ("overhead", "head", (0.0, 11.0, 0.0)),
]

BLOCKOUT_EVENTS = [
    ("walk", 0, "footstep"), ("walk", 15, "footstep"),
    ("run", 0, "footstep"), ("run", 12, "footstep"),
    ("cast", 6, "cast_release"),
    ("death", 28, "body_drop"),
]


def _write_character(name: str, sk: Skeleton, meshes_in, hit_mesh, notes, material: str = "models/blockout"):
    """Writes a skinned character (glTF + .gqc) with the blockout's animations,
    attachments and events. Hit boxes come from `hit_mesh` (the bare blockout),
    so an outfit never changes them: the server traces one hit box table. The
    feet are kept on the floor by `hit_mesh` too, so every character plays the
    same clips."""
    meshes_m = []
    for lod, m in enumerate(meshes_in):
        mm = type(m)(m.positions * INCH_TO_M, m.normals, m.uvs, m.indices, m.joints, m.weights)
        meshes_m.append((f"Body_LOD{lod}", mm))
    path = C.out_path("models", "characters", f"{name}.gltf")

    def clamped(func):
        return lambda sk_, t, dur: ground_clamp(sk_, hit_mesh, *func(sk_, t, dur))
    anims = [(n, d, loop, clamped(f)) for n, d, loop, f in BLOCKOUT_ANIMS]
    _export_skeletal(path, sk, meshes_m, material, f"../../textures/{material}.png", anims)
    hit = []
    for bone, group, extra in BLOCKOUT_HITBOXES:
        lo, hi = _hitbox_from_mesh(hit_mesh, sk, bone, extra)
        hit.append((bone, group, lo, hi))
    att = [(n, b, _to_engine(o)) for n, b, o in BLOCKOUT_ATTACHMENTS]
    _write_gqc(path.with_suffix(".gqc"), name, f"models/characters/{name}.gltf",
               [(0, "Body_LOD0"), (1, "Body_LOD1", 0.25), (2, "Body_LOD2", 0.1)],
               [(a[0], a[2], a[1]) for a in BLOCKOUT_ANIMS], hit, att, BLOCKOUT_EVENTS, notes)
    return [f"models/characters/{name}.gltf", f"models/characters/{name}.gqc"]


def generate_blockout():
    sk = make_skeleton(BLOCKOUT_JOINTS)
    meshes_in = [build_blockout_mesh(sk, lod).build() for lod in range(3)]
    files = _write_character("blockout", sk, meshes_in, meshes_in[0],
                             ["Character blockout: 72 in tall, T-pose bind, 20 joints, 3 LODs bound to one skin.",
                              "Material \"models/blockout\" -> textures/models/blockout.png (+ blockout_mp.png).",
                              "Hitboxes are tight AABBs of the LOD0 vertices dominated by each bone (bind pose)."])
    return files, sk, meshes_in


# ===========================================================================
# Faction characters (MVP M7 temporary art, MVP_PLAN 4.6): robed mages on the
# blockout's skeleton, team colour first. Both wear a floor-length robe with
# wide sleeves (team stripe, cuffs and hem). Ashen Covenant: a deep pointed
# hood in the team colour and a long cloak. Lantern Wardens: a pointed hat
# with a wide brim and a shoulder mantle, both in the team colour, over a
# short pointed cape.
#
# Cloth is skinned to the skeleton as it is (no cloth bones). Below the hips
# it hangs between the pelvis and the feet: the hem follows the feet, so it
# stays level and above the floor in every standing pose, and the legs are
# left out of the mesh (nothing can poke through the skirt).
# ===========================================================================

SKIRT_COLUMNS = (18, 10, 6)       # per LOD; not a multiple of 4, so no column lies on the centre line
SKIRT_ROWS = [
    # y,   rs,   rf,  z-off, keep
    (40.6, 6.8, 4.8, 0.0, 2), (36.5, 7.6, 5.6, 0.0, 1), (30.0, 8.4, 6.3, -0.1, 2), (23.5, 9.0, 6.9, -0.2, 0),
    (17.0, 9.5, 7.4, -0.3, 2), (9.5, 10.0, 7.8, -0.5, 1), (3.0, 10.4, 8.1, -0.6, 2),
]
HANG_TOP, HANG_FEET = 36.5, 9.5   # cloth above HANG_TOP follows the pelvis, below HANG_FEET the feet
HEM_BLEND = 4.0                   # half-width of the band in which the hem blends from one foot to the other


def _blend(j0: int, j1: int, w0: float):
    """Skin weights (j0, j1, w0) with an unused second joint folded away."""
    if w0 >= 1.0:
        return (j0, j0, 1.0)
    if w0 <= 0.0:
        return (j1, j1, 1.0)
    return (j0, j1, w0)


def _hang_weights(sk: Skeleton, x: float, y: float):
    """Skin weights of cloth hanging below the hips at height y (bind pose).
    The share of the feet grows linearly toward the hem. Between the hips and
    the hem a vertex follows the pelvis and the foot of its own side (two
    influences); at the hem it follows only the feet, blended across the
    middle so that the hem line has no step between the legs."""
    share = (HANG_TOP - y) / (HANG_TOP - HANG_FEET)
    pel, foot_l, foot_r = _j(sk, "pelvis"), _j(sk, "foot_l"), _j(sk, "foot_r")
    if share >= 1.0:
        return _blend(foot_l, foot_r, 0.5 + x / (2.0 * HEM_BLEND))
    return _blend(foot_l if x > 0.0 else foot_r, pel, share)


def _back_weights(sk: Skeleton, x: float, y: float):
    """Skin weights of cloth lying on the back at height y: the torso's bone
    at that height, then `_hang_weights` below the hips."""
    pel, spi, che = _j(sk, "pelvis"), _j(sk, "spine"), _j(sk, "chest")
    if y >= 44.5:
        return _blend(che, spi, (y - 44.5) / 6.0)
    if y >= 38.5:
        return _blend(spi, pel, (y - 38.5) / 6.0)
    return _hang_weights(sk, x, y)


def _add_sleeve(mb: MeshBuilder, sk: Skeleton, lod: int, side: str, sgn: float) -> None:
    """Wide sleeve over the whole arm (axis along +-X, front +Z). It opens
    into a bell at the wrist, deeper toward the back: that side hangs below
    the forearm when the elbow is bent. The cuff is closed by a dark hollow
    with the wrist in it."""
    cla, upp, fore, hand = (_j(sk, f"{n}_{side}") for n in ("clavicle", "upper_arm", "forearm", "hand"))
    sleeve = [
        # x,   rs,  rf,  z-off, j0, j1, w0, keep (the first ring stays inside the chest when the arm is raised)
        (2.0, 2.2, 2.6, 0.0, cla, cla, 1.0, 2), (5.0, 2.3, 2.8, 0.0, upp, cla, 0.4, 2),
        (8.0, 2.7, 3.0, 0.0, upp, cla, 0.85, 1),
        (11.5, 2.9, 3.0, 0.0, upp, upp, 1.0, 2), (15.0, 2.8, 3.0, -0.1, upp, upp, 1.0, 0),
        (17.3, 2.8, 3.1, -0.1, upp, fore, 0.75, 1), (18.5, 2.8, 3.2, -0.2, upp, fore, 0.5, 2),
        (19.7, 2.9, 3.3, -0.2, fore, upp, 0.75, 1), (23.0, 3.1, 3.7, -0.4, fore, fore, 1.0, 2),
        (26.4, 3.4, 4.2, -0.7, fore, fore, 1.0, 1), (28.4, 3.6, 4.5, -0.9, fore, fore, 1.0, 2),
    ]
    rings = [Ring((sgn * x, 58.0, z), rs, rf, max(0.0, (x - 5.0) / (28.4 - 5.0)), j0, j1, w0, keep)
             for x, rs, rf, z, j0, j1, w0, keep in sleeve]
    mb.tube(rings, BODY_SIDES["arm"][lod], (sgn, 0, 0), (0, 0, 1), "sleeve", lod, cap_end="shadow",
            bulge_end=-2.4)
    wrist = [Ring((sgn * 25.6, 58.0, 0.0), 1.6, 1.9, 0.0, fore),
             Ring((sgn * 28.6, 58.0, 0.0), 1.4, 1.7, 1.0, fore, hand, 0.5)]
    mb.tube(wrist, BODY_SIDES["hand"][lod], (sgn, 0, 0), (0, 0, 1), "neck", lod)


def _add_skirt(mb: MeshBuilder, sk: Skeleton, lod: int) -> None:
    """The robe from the waist to the ankles, with a dark cap under the hem.
    Columns start at the model's right side and go round by the front."""
    n = SKIRT_COLUMNS[lod]
    y_top, y_hem = SKIRT_ROWS[0][0], SKIRT_ROWS[-1][0]
    rows = []
    for y, rs, rf, z, keep in SKIRT_ROWS:
        if keep < lod:
            continue
        points = []
        for j in range(n + 1):
            th = math.pi / 2 + 2.0 * math.pi * (j % n) / n
            x = -rs * math.sin(th)
            points.append(((x, y, z - rf * math.cos(th)), _hang_weights(sk, x, y)))
        rows.append(((y_top - y) / (y_top - y_hem), points))
    mb.sheet(rows, "skirt")
    hem = rows[-1][1][:n]
    centre = ((0.0, y_hem, SKIRT_ROWS[-1][3]), _hang_weights(sk, 0.0, y_hem))
    pos = [centre[0]] + [p for p, _ in hem]
    jw = [centre[1]] + [w for _, w in hem]
    tris = [(0, 1 + (j + 1) % n, 1 + j) for j in range(n)]
    mb.triangles(pos, [mb._uv("shadow", 0.5, 0.5)] * len(pos), tris, jw)


def _add_cloak(mb: MeshBuilder, sk: Skeleton, lod: int, rows, point: float = 0.0) -> None:
    """Cloak down the back, between the arms, with a lining on the inside.
    rows: (y, half-width, rs, rf, keep): each row is an arc of the ellipse
    (rs, rf) around the body axis. `point`: how far the middle of the hem
    hangs below its corners."""
    n = (8, 6, 4)[lod]                # an even count: no column on the centre line
    y_top, y_hem = rows[0][0], rows[-1][0]
    grid = []
    for y, hw, rs, rf, keep in rows:
        if keep < lod:
            continue
        points = []
        for j in range(n):
            xi = 1.0 - 2.0 * j / (n - 1)          # from the model's left to its right
            x = hw * xi
            py = y - point * (1.0 - abs(xi)) if y == y_hem else y
            points.append(((x, py, -rf * math.sqrt(1.0 - (x / rs) ** 2)), _back_weights(sk, x, py)))
        grid.append(((y_top - y) / (y_top - y_hem), points))
    mb.sheet(grid, "cloak", back_rect="lining")


def _add_hood(mb: MeshBuilder, sk: Skeleton, lod: int) -> None:
    """Deep pointed hood with a cowl over the shoulders. Rows are rings around
    the head, open at the front between the brow and the chin; the rim stands
    in front of the face, and the inside is dark."""
    hed, nec, che = _j(sk, "head"), _j(sk, "neck"), _j(sk, "chest")
    rows = [
        # y, z-off, rs, rf back, rf front, half-opening (degrees), skin, keep
        (77.4, -5.8, 0.3, 0.3, 0.3, 0.0, (hed, hed, 1.0), 2),          # the tip droops backward
        (76.2, -4.4, 1.6, 1.6, 1.6, 0.0, (hed, hed, 1.0), 1),
        (74.6, -2.8, 3.2, 3.1, 3.3, 0.0, (hed, hed, 1.0), 2),
        (73.0, -1.2, 4.5, 4.3, 5.6, 0.0, (hed, hed, 1.0), 1),
        (71.3, -0.4, 5.1, 5.1, 6.6, 26.0, (hed, hed, 1.0), 2),         # brow
        (68.8, 0.0, 5.4, 5.4, 6.5, 41.0, (hed, hed, 1.0), 1),
        (66.2, 0.0, 5.4, 5.4, 6.3, 44.0, (hed, hed, 1.0), 2),
        (64.0, 0.0, 5.2, 5.1, 6.0, 38.0, (hed, hed, 1.0), 1),
        (62.2, 0.0, 5.0, 4.7, 5.5, 20.0, (hed, hed, 1.0), 2),          # chin
        (61.2, 0.1, 6.4, 4.9, 5.3, 0.0, (nec, che, 0.5), 2),
        (60.2, 0.1, 9.6, 5.6, 5.8, 0.0, (che, che, 1.0), 1),           # cowl on the shoulders
        (58.2, 0.2, 11.8, 6.3, 6.4, 0.0, (che, che, 1.0), 2),
        (56.0, 0.2, 12.2, 6.9, 7.0, 0.0, (che, che, 1.0), 2),
    ]
    n = (15, 11, 7)[lod]
    grid = []
    for i, (y, z, rs, rf_back, rf_front, opening, skin, keep) in enumerate(rows):
        if keep < lod:
            continue
        a0 = math.radians(opening)
        points = []
        for j in range(n):
            a = a0 + (2.0 * math.pi - 2.0 * a0) * j / (n - 1)      # from the front by the model's left
            rf = rf_front if math.cos(a) > 0.0 else rf_back
            points.append(((rs * math.sin(a), y, z + rf * math.cos(a)), skin))
        grid.append((i / (len(rows) - 1), points))
    mb.sheet(grid, "headgear", back_rect="shadow", smooth_angle=70)


def _add_hat(mb: MeshBuilder, sk: Skeleton, lod: int) -> None:
    """Pointed hat: a crown whose tip flops backward and a wide, drooping brim."""
    hed = _j(sk, "head")
    sides = (14, 10, 7)[lod]
    crown = [
        # y, rs, rf, z-off, keep
        (69.3, 4.5, 4.7, 0.2, 2), (71.2, 4.2, 4.4, 0.1, 1), (73.6, 3.3, 3.5, -0.3, 2), (76.0, 2.2, 2.3, -1.2, 1),
        (78.0, 1.2, 1.3, -2.6, 2), (79.2, 0.5, 0.5, -4.2, 1), (79.6, 0.1, 0.1, -5.6, 2),
    ]
    rings = [Ring((0.0, y, z), rs, rf, 1.0 - i / (len(crown) - 1), hed, hed, 1.0, keep)
             for i, (y, rs, rf, z, keep) in enumerate(crown)]
    mb.tube(rings, sides, (0, 1, 0), (0, 0, 1), "headgear", lod, smooth_angle=70)
    under = [Ring((0.0, 69.2, 0.2), 4.0, 4.2, 0.0, hed), Ring((0.0, 68.5, 0.3), 9.2, 9.6, 1.0, hed)]
    mb.tube(under, sides, (0, 1, 0), (0, 0, 1), "lining", lod)
    top = [Ring((0.0, 68.5, 0.3), 9.2, 9.6, 0.0, hed), Ring((0.0, 68.9, 0.3), 9.2, 9.6, 0.12, hed),
           Ring((0.0, 69.8, 0.2), 4.4, 4.6, 1.0, hed)]
    mb.tube(top, sides, (0, 1, 0), (0, 0, 1), "brim", lod, smooth_angle=50)


def _add_mantle(mb: MeshBuilder, sk: Skeleton, lod: int) -> None:
    """Shoulder mantle: a cone from the neck over the shoulders, dark underneath."""
    che, nec = _j(sk, "chest"), _j(sk, "neck")
    sides = (14, 10, 7)[lod]
    mantle = [
        # y, rs, rf, z-off, v, j0, j1, w0, keep
        (51.5, 12.4, 7.8, 0.2, 1.0, che, che, 1.0, 2), (55.0, 12.3, 7.5, 0.2, 0.66, che, che, 1.0, 1),
        (58.6, 11.8, 6.7, 0.2, 0.36, che, che, 1.0, 2), (60.6, 9.2, 5.6, 0.1, 0.16, che, che, 1.0, 2),
        (61.9, 4.8, 4.0, 0.1, 0.0, che, nec, 0.5, 2),
    ]
    rings = [Ring((0.0, y, z), rs, rf, v, j0, j1, w0, keep) for y, rs, rf, z, v, j0, j1, w0, keep in mantle]
    mb.tube(rings, sides, (0, 1, 0), (0, 0, 1), "mantle", lod, smooth_angle=70)
    under = [Ring((0.0, 52.8, 0.2), 9.4, 5.6, 0.0, che), Ring((0.0, 51.5, 0.2), 12.4, 7.8, 1.0, che)]
    mb.tube(under, sides, (0, 1, 0), (0, 0, 1), "shadow", lod)


COVENANT_CLOAK = [
    # y, half-width, rs, rf, keep: from under the cowl to the ankles
    (58.5, 8.2, 11.0, 5.4, 2), (54.0, 8.8, 11.5, 6.3, 1), (48.0, 9.0, 11.5, 6.5, 2),
    (42.0, 9.0, 11.3, 6.6, 1), (36.5, 9.2, 11.6, 7.4, 2), (30.0, 9.6, 12.0, 8.2, 0), (23.5, 10.0, 12.4, 8.8, 2),
    (17.0, 10.4, 12.8, 9.3, 1), (9.5, 10.9, 13.3, 9.9, 0), (4.5, 11.2, 13.6, 10.3, 2),
]
WARDEN_CAPE = [
    # from under the mantle to the knees
    (57.5, 8.0, 11.0, 5.6, 2), (52.0, 8.6, 11.5, 6.4, 1), (46.0, 8.8, 11.5, 6.5, 2), (40.0, 8.8, 11.3, 6.7, 1),
    (34.0, 9.0, 11.8, 7.7, 2), (28.0, 9.2, 12.2, 8.4, 1), (22.0, 9.2, 12.5, 8.9, 2),
]


def _covenant_outfit(mb: MeshBuilder, sk: Skeleton, lod: int) -> None:
    _add_hood(mb, sk, lod)
    _add_cloak(mb, sk, lod, COVENANT_CLOAK)


def _warden_outfit(mb: MeshBuilder, sk: Skeleton, lod: int) -> None:
    _add_hat(mb, sk, lod)
    _add_mantle(mb, sk, lod)
    _add_cloak(mb, sk, lod, WARDEN_CAPE, point=6.0)


def build_mage_mesh(sk: Skeleton, lod: int, add_outfit) -> MeshBuilder:
    """A robed mage: the blockout's torso, head, hands and feet under a
    floor-length robe with wide sleeves and a belt; `add_outfit` adds the
    faction's headgear and cloak."""
    mb = MeshBuilder(L.MAGE_SIZE, L.MAGE, skinned=True)
    _add_torso(mb, sk, lod, TORSO_ROWS[2:])      # from the hips up: the skirt replaces the rest
    _add_neck_and_head(mb, sk, lod)
    for side, sgn in (("l", 1.0), ("r", -1.0)):
        _add_sleeve(mb, sk, lod, side, sgn)
        _add_hand(mb, sk, lod, side, sgn)
        _add_foot(mb, sk, lod, side, sgn)
    _add_belt(mb, sk, lod)
    _add_skirt(mb, sk, lod)
    add_outfit(mb, sk, lod)
    return mb


FACTION_CHARACTERS = [
    # name (model and atlas), outfit, note for the .gqc
    ("covenant", _covenant_outfit,
     "Ashen Covenant: robed mage with a deep pointed hood (team colour: ember) and a long cloak."),
    ("warden", _warden_outfit,
     "Lantern Wardens: robed mage with a wide-brimmed pointed hat and a shoulder mantle (team colour: azure)."),
]


def generate_faction_characters(sk: Skeleton, blockout_lod0) -> list[str]:
    out = []
    for name, add_outfit, note in FACTION_CHARACTERS:
        meshes = [build_mage_mesh(sk, lod, add_outfit).build() for lod in range(3)]
        out += _write_character(name, sk, meshes, blockout_lod0,
                                [note, f"Material \"models/{name}\" -> textures/models/{name}.png (+ {name}_mp.png).",
                                 "Same skeleton, animations, attachments and hit boxes as blockout.gqc",
                                 "(hit boxes from the bare blockout: cloth and headgear are not targets)."],
                                material=f"models/{name}")
    return out


# ===========================================================================
# Staff viewmodel
# ===========================================================================

VSTAFF_JOINTS = [
    ("root", None, (0.0, 0.0, 0.0)),
    ("arm_r", "root", (-7.7, -11.4, -0.4)),      # elbow pivot
    ("hand_r", "arm_r", (-6.1, -6.7, 10.2)),     # wrist pivot
    ("staff", "hand_r", (-5.4, -5.2, 12.5)),     # grip point on the staff axis
]
STAFF_DIR = np.array([0.15, 0.42, 1.0]) / np.linalg.norm([0.15, 0.42, 1.0])
STAFF_R = 0.6
CRYSTAL_CENTRE_ALONG = 10.4
CRYSTAL_SCALE = 1.15


def _perp_basis(d, hint):
    d = d / np.linalg.norm(d)
    o = np.asarray(hint, np.float64) - d * float(np.dot(hint, d))
    o /= np.linalg.norm(o)
    w = np.cross(d, o)
    return o, w


def build_v_staff_mesh(sk: Skeleton) -> MeshBuilder:
    mb = MeshBuilder(L.VSTAFF_SIZE, L.VSTAFF, skinned=True)
    staff = sk.index["staff"]
    G = sk.world[staff]
    d = STAFF_DIR
    rng = C.rng_for("model/v_staff")

    # ---- staff shaft: gnarled, tapering, from far behind the camera to the head
    n_rings = 24
    s0, s1 = -24.0, 6.8
    rings = []
    for i in range(n_rings):
        a = s0 + (s1 - s0) * i / (n_rings - 1)
        r = STAFF_R * (1.05 - 0.12 * (a - s0) / (s1 - s0)) + rng.uniform(-0.05, 0.06)
        rings.append(Ring(tuple(G + d * a), r, r * rng.uniform(0.94, 1.04), 1.0 - i / (n_rings - 1), staff))
    mb.tube(rings, 20, d, (0, 1, 0), "wood", cap_start="cap_wood", smooth_angle=70)

    # ---- leather grip wrap
    rings = [Ring(tuple(G + d * a), r, r, (a + 3.0) / 6.0, staff)
             for a, r in ((-3.0, 0.62), (-2.8, 0.72), (-1.6, 0.74), (-0.4, 0.72), (0.8, 0.74), (2.0, 0.72), (2.2, 0.62))]
    mb.tube(rings, 16, d, (0, 1, 0), "wrap", smooth_angle=60)

    # ---- metal bands
    for a0 in (3.3, 5.5):
        rings = [Ring(tuple(G + d * (a0 + da)), r, r, v, staff)
                 for da, r, v in ((-0.35, 0.56, 0.0), (-0.25, 0.74, 0.3), (0.25, 0.74, 0.7), (0.35, 0.56, 1.0))]
        mb.tube(rings, 16, d, (0, 1, 0), "metal", smooth_angle=50)

    # ---- head socket (flared cup)
    rings = [Ring(tuple(G + d * a), r, r, v, staff)
             for a, r, v in ((6.6, 0.58, 0.0), (7.2, 0.72, 0.25), (7.9, 0.98, 0.5), (8.4, 1.1, 0.75), (8.55, 0.85, 1.0))]
    mb.tube(rings, 16, d, (0, 1, 0), "metal", cap_end="cap_metal", smooth_angle=55)

    # ---- crystal: elongated faceted bipyramid
    cc = CRYSTAL_CENTRE_ALONG
    prof = ((-2.3, 0.05), (-1.4, 0.62), (-0.3, 0.9), (0.6, 0.86), (1.7, 0.5), (2.6, 0.05))
    k = CRYSTAL_SCALE
    rings = [Ring(tuple(G + d * (cc + a * k)), r * k, r * k, i / (len(prof) - 1), staff) for i, (a, r) in enumerate(prof)]
    mb.tube(rings, 8, d, (0, 1, 0), "crystal", cap_start="crystal", cap_end="crystal", smooth_angle=20,
            phase=math.pi / 8)

    # ---- four claw prongs gripping the crystal
    o, w = _perp_basis(d, np.array([0.0, 1.0, 0.0]))
    for k in range(4):
        ang = math.pi / 4 + k * math.pi / 2
        radial = o * math.cos(ang) + w * math.sin(ang)
        path = [(-2.3, 0.85, 0.15), (-1.4, 1.2, 0.14), (-0.3, 1.3, 0.12), (0.7, 1.1, 0.1), (1.6, 0.7, 0.08),
                (2.1, 0.4, 0.05)]
        pts = [G + d * (cc + a * CRYSTAL_SCALE) + radial * r * CRYSTAL_SCALE for a, r, _ in path]
        rings = []
        for i, (p, (_, _, rr)) in enumerate(zip(pts, path)):
            rings.append(Ring(tuple(p), rr, rr, i / (len(path) - 1), staff))
        # tube along the average direction; ring centres follow the curve
        mb.tube(rings, 6, pts[-1] - pts[0], radial, "metal", cap_start="cap_metal", cap_end="cap_metal",
                smooth_angle=60)

    # ---- three floating shards orbiting the crystal
    for k in range(3):
        ang = k * 2 * math.pi / 3 + 0.4
        radial = o * math.cos(ang) + w * math.sin(ang)
        c = G + d * (cc + 0.4 * (k - 1)) + radial * 2.0
        s = 0.22
        verts = [c + d * s * 1.6, c - d * s * 1.6, c + radial * s, c - radial * s,
                 c + np.cross(d, radial) * s, c - np.cross(d, radial) * s]
        uv = [mb._uv("crystal", 0.5, 0.0), mb._uv("crystal", 0.5, 1.0), mb._uv("crystal", 0.0, 0.5),
              mb._uv("crystal", 1.0, 0.5), mb._uv("crystal", 0.25, 0.5), mb._uv("crystal", 0.75, 0.5)]
        tris = [(0, 2, 4), (0, 4, 3), (0, 3, 5), (0, 5, 2), (1, 4, 2), (1, 3, 4), (1, 5, 3), (1, 2, 5)]
        # fix winding: make every face point away from the shard centre
        fixed = []
        for a_, b_, c_ in tris:
            n = np.cross(verts[b_] - verts[a_], verts[c_] - verts[a_])
            centre = (verts[a_] + verts[b_] + verts[c_]) / 3 - c
            fixed.append((a_, b_, c_) if float(n @ centre) > 0 else (a_, c_, b_))
        mb.triangles(verts, uv, fixed, [(staff, staff, 1.0)] * 6, smooth_angle=10)

    _v_arm(mb, sk)
    return mb


def _v_arm(mb: MeshBuilder, sk: Skeleton):
    """Sleeved forearm and a hand closed around the grip axis (every viewmodel)."""
    arm, hand, staff = (sk.index[n] for n in ("arm_r", "hand_r", "staff"))
    E = sk.world[arm]
    W = sk.world[hand]
    G = sk.world[staff]
    d = STAFF_DIR

    # ---- forearm sleeve with a flared cuff
    af = (W - E) / np.linalg.norm(W - E)
    L_f = float(np.linalg.norm(W - E))
    sleeve = [(-4.0, 2.4, 2.5), (-2.0, 2.35, 2.4), (0.0, 2.3, 2.35), (2.5, 2.2, 2.25), (5.0, 2.05, 2.1),
              (7.5, 1.85, 1.95), (9.5, 1.7, 1.8), (L_f - 1.2, 1.75, 1.85), (L_f - 0.4, 2.15, 2.25),
              (L_f + 0.25, 2.25, 2.35), (L_f + 0.35, 1.55, 1.6)]
    a0, a1 = sleeve[0][0], sleeve[-1][0]
    rings = [Ring(tuple(E + af * a), rs, rf, (a - a0) / (a1 - a0), arm) for a, rs, rf in sleeve]
    mb.tube(rings, 18, af, (0, 1, 0), "sleeve", cap_start="cap_cloth", smooth_angle=55)

    # ---- wrist (skin under the cuff), blended arm -> hand
    rings = [Ring(tuple(W - af * 1.6), 1.25, 1.35, 0.0, arm), Ring(tuple(W), 1.2, 1.35, 0.5, hand, arm, 0.5),
             Ring(tuple(W + af * 1.2), 1.15, 1.45, 1.0, hand)]
    mb.tube(rings, 10, af, (0, 1, 0), "hand", smooth_angle=60)

    # ---- palm: from the wrist to the knuckle line beside the shaft
    o_palm, w_palm = _perp_basis(d, W - G)                       # o_palm: shaft -> back of hand
    knuckle = G + o_palm * 0.95 + w_palm * 1.05
    ah = knuckle - (W + af * 0.6)
    palm = [(0.0, 1.0, 1.35), (0.35, 0.72, 1.7), (0.7, 0.62, 1.78), (1.0, 0.55, 1.7)]
    start = W + af * 0.6
    rings = [Ring(tuple(start + ah * t), rs, rf, t, hand) for t, rs, rf in palm]
    mb.tube(rings, 10, ah, d, "hand", cap_end="cap_skin", smooth_angle=55)

    # ---- fingers curling around the shaft (index nearest the crystal)
    for k, (axial, length) in enumerate(((1.3, 1.0), (0.43, 1.06), (-0.43, 1.0), (-1.25, 0.86))):
        pts, radii = [], []
        steps = 7
        for i in range(steps):
            t = i / (steps - 1)
            ang = math.radians(48 + 185 * t * length)
            rad = STAFF_R + 0.42 - 0.08 * t
            pts.append(G + d * axial + (o_palm * math.cos(ang) + w_palm * math.sin(ang)) * rad)
            radii.append(0.4 - 0.08 * t)
        rings = [Ring(tuple(p), r * 0.95, r, i / (steps - 1), hand) for i, (p, r) in enumerate(zip(pts, radii))]
        # orient each ring with the local tangent by building short tubes per segment
        for i in range(steps - 1):
            seg = [rings[i], rings[i + 1]]
            mb.tube(seg, 8, pts[i + 1] - pts[i], d, "finger", cap_end="cap_skin" if i == steps - 2 else None,
                    smooth_angle=65, bulge_end=0.15)

    # ---- thumb along the shaft toward the crystal
    tpts = [G + d * 0.2 + (o_palm * math.cos(math.radians(-30)) + w_palm * math.sin(math.radians(-30))) * 1.25,
            G + d * 1.4 + (o_palm * math.cos(math.radians(-70)) + w_palm * math.sin(math.radians(-70))) * 1.05,
            G + d * 2.6 + (o_palm * math.cos(math.radians(-95)) + w_palm * math.sin(math.radians(-95))) * 0.98]
    trad = (0.48, 0.42, 0.36)
    for i in range(2):
        seg = [Ring(tuple(tpts[i]), trad[i], trad[i], i / 2, hand), Ring(tuple(tpts[i + 1]), trad[i + 1], trad[i + 1], (i + 1) / 2, hand)]
        mb.tube(seg, 8, tpts[i + 1] - tpts[i], d, "finger", cap_start="cap_skin" if i == 0 else None,
                cap_end="cap_skin" if i == 1 else None, smooth_angle=65, bulge_end=0.12)


def anim_v_idle(sk, t, dur):
    p = 2 * math.pi * t / dur
    return ({"root": Q.chain(Q.rx(0.6 * math.sin(p)), Q.ry(0.4 * math.sin(p + 1.1))),
             "arm_r": Q.rz(0.4 * math.sin(p + 0.5)),
             "staff": Q.axis_angle(STAFF_DIR, 1.5 * math.sin(p))},
            {"root": (0.0, 0.12 * math.sin(p), 0.0)})


def anim_v_cast(sk, t, dur):
    rest = ({}, {"root": (0.0, 0.0, 0.0)})
    thrust = ({"root": Q.rx(-3.0), "arm_r": Q.rx(-4.0), "hand_r": Q.rx(-3.0)}, {"root": (0.15, 0.25, 1.7)})
    back = ({"root": Q.rx(1.2), "arm_r": Q.rx(1.0)}, {"root": (0.0, -0.1, -0.45)})
    keys = [(0.0, rest), (0.05, thrust), (0.14, back), (0.35, rest)]
    return _keyframed(keys, t)


def anim_v_draw(sk, t, dur):
    down = ({"root": Q.chain(Q.rx(38.0), Q.rz(-12.0)), "hand_r": Q.rx(10.0)}, {"root": (-2.0, -14.0, -4.0)})
    over = ({"root": Q.rx(-1.5)}, {"root": (0.0, 0.35, 0.2)})
    rest = ({}, {"root": (0.0, 0.0, 0.0)})
    keys = [(0.0, down), (0.38, over), (0.5, rest)]
    return _keyframed(keys, t)


def anim_v_inspect(sk, t, dur):
    rest = ({}, {"root": (0.0, 0.0, 0.0)})
    show = ({"root": Q.chain(Q.ry(8.0), Q.rz(-16.0), Q.rx(-4.0)), "hand_r": Q.rz(-10.0)},
            {"root": (1.6, 1.4, 0.6)})
    keys = [(0.0, rest), (0.45, show), (1.5, show), (2.0, rest)]
    rot, trans = _keyframed(keys, t)
    rot = dict(rot)
    # spin the staff in the hand while it is shown (back to 0 by the end)
    spin = 0.0
    if 0.35 < t < 1.75:
        spin = 180.0 * Q.ease((t - 0.35) / 1.4)
        if t > 1.6:
            spin = 180.0 + 180.0 * Q.ease((t - 1.6) / 0.15)
    rot["staff"] = Q.axis_angle(STAFF_DIR, spin % 360.0)
    return rot, trans


VSTAFF_ANIMS = [
    ("idle", 2.0, True, anim_v_idle),
    ("cast", 0.35, False, anim_v_cast),
    ("draw", 0.5, False, anim_v_draw),
    ("inspect", 2.0, False, anim_v_inspect),
]


def generate_v_staff():
    sk = make_skeleton(VSTAFF_JOINTS)
    mesh_in = build_v_staff_mesh(sk).build()
    mm = type(mesh_in)(mesh_in.positions * INCH_TO_M, mesh_in.normals, mesh_in.uvs, mesh_in.indices,
                       mesh_in.joints, mesh_in.weights)
    path = C.out_path("models", "viewmodels", "v_staff.gltf")
    _export_skeletal(path, sk, [("v_staff", mm)], "models/v_staff", "../../textures/models/v_staff.png",
                     VSTAFF_ANIMS, translate_joints=("root",))
    G = sk.world[sk.index["staff"]]
    tip = STAFF_DIR * CRYSTAL_CENTRE_ALONG
    att = [("focus_tip", "staff", _to_engine(tip)),
           ("hand_r", "hand_r", _to_engine(G - sk.world[sk.index["hand_r"]]))]
    _write_gqc(path.with_suffix(".gqc"), "v_staff", "models/viewmodels/v_staff.gltf",
               [(0, "v_staff")], [(a[0], a[2], a[1]) for a in VSTAFF_ANIMS], [], att,
               [("cast", 1, "cast_release")],
               ["First-person staff viewmodel authored for viewmodel_fov 68: the camera is the model origin",
                "looking down glTF +Z (engine +X); the staff sits lower-right of the view.",
                "Material \"models/v_staff\" -> textures/models/v_staff.png. No hitboxes (viewmodel)."])
    return ["models/viewmodels/v_staff.gltf", "models/viewmodels/v_staff.gqc"], sk, mesh_in


# ===========================================================================
# Item viewmodels (MVP M2; temporary art until Phase 3)
# ===========================================================================
#
# Every item viewmodel reuses the staff viewmodel's skeleton, arm, animations
# and texture atlas; only the held object differs. The object is skinned to
# the "staff" joint and built around the grip point G on the grip axis
# STAFF_DIR, so the hand closes around it as it does around the staff.

def _item_frame(sk: Skeleton):
    staff = sk.index["staff"]
    G = sk.world[staff]
    d = STAFF_DIR
    up, side = _perp_basis(d, np.array([0.0, 1.0, 0.0]))
    return staff, G, d, up, side


def _along(mb, base, axis, front, prof, sides, rect, joint, cap_start=None, cap_end=None, phase=0.0,
           smooth_angle=60.0):
    """Tube along `axis` from `base`; prof = [(distance, side radius, front radius), ...]."""
    a0, a1 = prof[0][0], prof[-1][0]
    rings = [Ring(tuple(base + axis * a), rs, rf, (a - a0) / (a1 - a0), joint) for a, rs, rf in prof]
    mb.tube(rings, sides, axis, front, rect, cap_start=cap_start, cap_end=cap_end, phase=phase,
            smooth_angle=smooth_angle)


def _through(mb, points, radius, front, rect, joint, sides=6, caps=True):
    """Thin round tube through `points` (one segment per pair)."""
    for i in range(len(points) - 1):
        seg = [Ring(tuple(points[i]), radius, radius, 0.0, joint),
               Ring(tuple(points[i + 1]), radius, radius, 1.0, joint)]
        start = "cap_metal" if caps and i == 0 else None
        end = "cap_metal" if caps and i == len(points) - 2 else None
        mb.tube(seg, sides, points[i + 1] - points[i], front, rect, cap_start=start, cap_end=end, smooth_angle=60)


def _grip(mb, G, d, joint, a0=-2.8, a1=2.6):
    """Leather wrap under the closed hand (the fingers fit a 0.6 in shaft)."""
    _along(mb, G, d, (0, 1, 0), [(a0, 0.56, 0.56), (a0 + 0.2, 0.66, 0.66), (a1 - 0.2, 0.66, 0.66), (a1, 0.56, 0.56)],
           14, "wrap", joint, cap_start="cap_wood", cap_end="cap_wood")


def _crystal(mb, centre, d, scale, joint):
    prof = ((-2.3, 0.05), (-1.4, 0.62), (-0.3, 0.9), (0.6, 0.86), (1.7, 0.5), (2.6, 0.05))
    rings = [Ring(tuple(centre + d * a * scale), r * scale, r * scale, i / (len(prof) - 1), joint)
             for i, (a, r) in enumerate(prof)]
    mb.tube(rings, 8, d, (0, 1, 0), "crystal", cap_start="crystal", cap_end="crystal", smooth_angle=20,
            phase=math.pi / 8)


def _blade(mb, G, d, up, side, joint, length, width, guard):
    """Guard, flat diamond-section blade and pommel: dagger and sword."""
    _grip(mb, G, d, joint)
    _along(mb, G, d, up, [(-3.8, 0.4, 0.4), (-3.4, 0.85, 0.85), (-2.9, 0.75, 0.75)], 10, "metal", joint,
           cap_start="cap_metal", cap_end="cap_metal")
    mb.box(G + d * 2.95, (guard, 0.45, 0.35), axes=(side, up, d), rects={"*": "metal"}, joint=(joint, joint, 1.0))
    tip = 3.3 + length
    _along(mb, G, d, up, [(3.3, width, 0.18), (3.3 + 0.7 * length, width * 0.85, 0.15),
                          (3.3 + 0.92 * length, width * 0.45, 0.1), (tip, 0.03, 0.03)],
           4, "metal", joint, cap_start="cap_metal", smooth_angle=10)
    return tip


def _v_dagger(mb, sk):
    joint, G, d, up, side = _item_frame(sk)
    return d * _blade(mb, G, d, up, side, joint, 7.5, 0.72, 1.6)


def _v_sword(mb, sk):
    joint, G, d, up, side = _item_frame(sk)
    return d * _blade(mb, G, d, up, side, joint, 17.0, 0.9, 2.6)


def _v_wand(mb, sk):
    joint, G, d, up, side = _item_frame(sk)
    _grip(mb, G, d, joint, -2.6, 2.2)
    _along(mb, G, d, up, [(-3.6, 0.35, 0.35), (-3.3, 0.48, 0.48), (2.4, 0.44, 0.44), (8.2, 0.3, 0.3)], 12, "wood",
           joint, cap_start="cap_wood", cap_end="cap_wood")
    _along(mb, G, d, up, [(7.9, 0.3, 0.3), (8.2, 0.42, 0.42), (8.8, 0.42, 0.42), (9.0, 0.28, 0.28)], 10, "metal",
           joint, cap_end="cap_metal")
    _crystal(mb, G + d * 10.0, d, 0.45, joint)
    return d * 10.0


def _v_lance(mb, sk):
    joint, G, d, up, side = _item_frame(sk)
    _grip(mb, G, d, joint)
    _along(mb, G, d, up, [(-24.0, 0.62, 0.62), (-3.0, 0.6, 0.6), (2.8, 0.58, 0.58), (9.0, 0.52, 0.52)], 14,
           "wood", joint, cap_start="cap_wood")
    _along(mb, G, d, up, [(8.6, 0.56, 0.56), (9.2, 0.95, 0.95), (10.2, 0.8, 0.8), (13.5, 0.35, 0.35),
                          (17.0, 0.03, 0.03)], 6, "metal", joint, smooth_angle=20)
    for k in range(2):
        ang = math.pi / 2 + k * math.pi
        radial = up * math.cos(ang) + side * math.sin(ang)
        _through(mb, [G + d * 9.2 + radial * 0.8, G + d * 10.5 + radial * 1.9, G + d * 12.5 + radial * 1.5],
                 0.14, d, "metal", joint)
    _crystal(mb, G + d * 9.8, d, 0.35, joint)
    return d * 17.0


def _v_tome(mb, sk):
    joint, G, d, up, side = _item_frame(sk)
    _grip(mb, G, d, joint, -2.2, 2.2)
    centre = G + d * 4.9 + up * 0.3
    mb.box(centre, (2.5, 0.7, 2.7), axes=(side, up, d), rects={"*": "wood"}, joint=(joint, joint, 1.0))
    mb.box(centre + up * 0.02, (2.4, 0.58, 2.62), axes=(side, up, d), rects={"*": "cap_cloth"},
           joint=(joint, joint, 1.0))
    for a in (2.6, 7.2):
        mb.box(G + d * a + up * 0.3, (2.6, 0.76, 0.2), axes=(side, up, d), rects={"*": "metal"},
               joint=(joint, joint, 1.0))
    _crystal(mb, centre + up * 0.8, up, 0.3, joint)
    return centre - G + up * 1.2


def _v_censer(mb, sk):
    joint, G, d, up, side = _item_frame(sk)
    _grip(mb, G, d, joint)
    _along(mb, G, d, up, [(-3.4, 0.4, 0.4), (-3.1, 0.5, 0.5), (5.0, 0.42, 0.42)], 12, "wood", joint,
           cap_start="cap_wood")
    _along(mb, G, d, up, [(4.8, 0.45, 0.45), (5.2, 0.7, 0.7), (5.8, 0.5, 0.5)], 10, "metal", joint,
           cap_end="cap_metal")
    hook = G + d * 5.6
    down = np.array([0.0, -1.0, 0.0])
    links = [hook + down * (0.8 * i) + d * (0.15 * i) for i in range(4)]
    _through(mb, links, 0.12, d, "metal", joint, sides=5, caps=False)
    centre = links[-1] + down * 1.4
    prof = [(-1.4, 0.05), (-1.1, 0.8), (-0.45, 1.15), (0.0, 1.2), (0.45, 1.1), (1.05, 0.75), (1.35, 0.28)]
    rings = [Ring(tuple(centre - down * a), r, r, i / (len(prof) - 1), joint) for i, (a, r) in enumerate(prof)]
    mb.tube(rings, 12, -down, d, "metal", cap_start="cap_metal", cap_end="cap_metal", smooth_angle=50)
    band = [Ring(tuple(centre - down * a), r, r, i / 2, joint) for i, (a, r) in enumerate(((-0.2, 1.21),
                                                                                           (0.0, 1.26), (0.2, 1.21)))]
    mb.tube(band, 12, -down, d, "crystal", smooth_angle=50)
    return centre - G


def _v_bow(mb, sk):
    joint, G, d, up, side = _item_frame(sk)
    _grip(mb, G, d, joint, -2.4, 2.4)
    centre = G + d * 0.9
    pts = [centre + up * t - d * (0.012 * t * t) for t in np.linspace(-17.0, 17.0, 13)]
    radii = [0.5 - 0.02 * abs(i - 6) for i in range(13)]
    rings = [Ring(tuple(p), r * 0.9, r * 0.6, i / 12, joint) for i, (p, r) in enumerate(zip(pts, radii))]
    mb.tube(rings, 8, up, d, "wood", cap_start="cap_wood", cap_end="cap_wood", smooth_angle=60)
    _through(mb, [pts[0], centre - d * 4.4, pts[-1]], 0.05, side, "finger", joint, sides=4, caps=False)
    _through(mb, [centre - d * 4.4 + side * 0.2, centre + d * 6.0 + side * 0.2], 0.13, side, "wood", joint)
    return centre + d * 6.0 - G


def _v_crossbow(mb, sk):
    joint, G, d, up, side = _item_frame(sk)
    _grip(mb, G, d, joint, -2.4, 2.4)
    stock_c = G + d * 3.5 + up * 1.4
    mb.box(stock_c, (0.7, 0.65, 7.5), axes=(side, up, d), rects={"*": "wood"}, joint=(joint, joint, 1.0))
    front = G + d * 10.5 + up * 1.6
    pts = [front + side * t - d * (0.05 * t * t) for t in np.linspace(-5.5, 5.5, 9)]
    rings = [Ring(tuple(p), 0.32, 0.5, i / 8, joint) for i, p in enumerate(pts)]
    mb.tube(rings, 6, side, up, "metal", cap_start="cap_metal", cap_end="cap_metal", smooth_angle=60)
    nock = G + d * 4.0 + up * 2.2
    _through(mb, [pts[0], nock, pts[-1]], 0.05, up, "finger", joint, sides=4, caps=False)
    _through(mb, [nock, G + d * 12.5 + up * 2.2], 0.14, up, "wood", joint)
    _along(mb, G + up * 2.2, d, up, [(12.4, 0.2, 0.2), (12.6, 0.3, 0.3), (13.6, 0.02, 0.02)], 4, "metal",
           joint)
    return d * 13.6 + up * 2.2


ITEM_VIEWMODELS = [
    # name, builder, what it shows
    ("v_dagger", _v_dagger, "a dagger"),
    ("v_sword", _v_sword, "a sword"),
    ("v_wand", _v_wand, "a wand"),
    ("v_lance", _v_lance, "a void lance"),
    ("v_tome", _v_tome, "a tome"),
    ("v_censer", _v_censer, "a censer on a chain"),
    ("v_bow", _v_bow, "a longbow"),
    ("v_crossbow", _v_crossbow, "a hand crossbow"),
]


def generate_item_viewmodel(name, builder, shows):
    sk = make_skeleton(VSTAFF_JOINTS)
    mb = MeshBuilder(L.VSTAFF_SIZE, L.VSTAFF, skinned=True)
    tip = builder(mb, sk)
    _v_arm(mb, sk)
    mesh_in = mb.build()
    mm = type(mesh_in)(mesh_in.positions * INCH_TO_M, mesh_in.normals, mesh_in.uvs, mesh_in.indices,
                       mesh_in.joints, mesh_in.weights)
    path = C.out_path("models", "viewmodels", f"{name}.gltf")
    _export_skeletal(path, sk, [(name, mm)], "models/v_staff", "../../textures/models/v_staff.png",
                     VSTAFF_ANIMS, translate_joints=("root",))
    G = sk.world[sk.index["staff"]]
    att = [("focus_tip", "staff", _to_engine(tip)),
           ("hand_r", "hand_r", _to_engine(G - sk.world[sk.index["hand_r"]]))]
    _write_gqc(path.with_suffix(".gqc"), name, f"models/viewmodels/{name}.gltf",
               [(0, name)], [(a[0], a[2], a[1]) for a in VSTAFF_ANIMS], [], att,
               [("cast", 1, "cast_release")],
               [f"First-person viewmodel: {shows}. Temporary art (MVP M2): the staff viewmodel's",
                "skeleton, arm, animations and texture atlas with another object in the hand.",
                "Material \"models/v_staff\" -> textures/models/v_staff.png. No hitboxes (viewmodel)."])
    return [f"models/viewmodels/{name}.gltf", f"models/viewmodels/{name}.gqc"], sk, mesh_in


def generate_item_viewmodels():
    out = []
    for name, builder, shows in ITEM_VIEWMODELS:
        files, _, _ = generate_item_viewmodel(name, builder, shows)
        out += files
    return out


# ===========================================================================
# Rigid props
# ===========================================================================

def _export_rigid(path: Path, mesh_name: str, mesh, material: str, image_uri: str):
    g = GltfBuilder()
    mat = g.add_material(material, image_uri)
    mm = type(mesh)(mesh.positions * INCH_TO_M, mesh.normals, mesh.uvs, mesh.indices)
    mi = g.add_mesh(mesh_name, mm, mat)
    child = g.add_node(name=mesh_name, mesh=mi)
    root = g.add_node(name="root", children=[child])
    g.set_scene_nodes([root])
    g.doc["asset"]["extras"] = {"units": "metres", "up": "+Y", "forward": "+Z",
                                "source": "tools/content_gen/assets/models.py"}
    g.write(path)


def build_crate() -> MeshBuilder:
    mb = MeshBuilder(L.PROPS_SIZE, L.PROPS, skinned=False)
    mb.box((0.0, 16.0, 0.0), (16.0, 16.0, 16.0), rects={"*": "crate", "+y": "crate_top", "-y": "crate_top"})
    return mb


TORCH_AXIS = np.array([0.0, 1.0, 0.36]) / np.linalg.norm([0.0, 1.0, 0.36])
TORCH_RING = np.array([0.0, 1.0, 5.4])


def build_torch() -> MeshBuilder:
    mb = MeshBuilder(L.PROPS_SIZE, L.PROPS, skinned=False)
    j = (0, 0, 1.0)
    # wall plate and arm (origin = wall mount point, wall plane z = 0)
    mb.box((0.0, 0.0, 0.25), (1.6, 3.0, 0.25), rects={"*": "torch_iron"}, joint=j)
    mb.box((0.0, 0.2, 2.9), (0.35, 0.35, 2.45), rects={"*": "torch_iron"}, joint=j)
    h = TORCH_AXIS
    R0 = TORCH_RING
    # holder ring
    rings = [Ring(tuple(R0 + h * a), r, r, v) for a, r, v in ((0.45, 0.78, 0.0), (0.45, 1.0, 0.3), (-0.45, 1.0, 0.7), (-0.45, 0.78, 1.0))]
    mb.tube(rings, 8, -h, (0, 0, 1), "torch_iron", smooth_angle=50)
    # handle
    rings = [Ring(tuple(R0 + h * a), r, r, v) for a, r, v in ((-7.0, 0.5, 1.0), (-2.0, 0.6, 0.62), (3.0, 0.68, 0.25), (6.2, 0.72, 0.0))]
    mb.tube(rings, 8, h, (0, 0, 1), "torch_wood", cap_start="torch_wood", smooth_angle=60)
    # pitch-soaked head
    rings = [Ring(tuple(R0 + h * a), r, r, v) for a, r, v in ((5.9, 0.8, 1.0), (6.8, 1.1, 0.66), (8.6, 1.18, 0.33), (9.8, 0.9, 0.0))]
    mb.tube(rings, 8, h, (0, 0, 1), "torch_head", cap_end="torch_head", smooth_angle=60, bulge_end=0.3)
    return mb


def build_barrier() -> MeshBuilder:
    """The Arcane Barrier (M8): a slab 256 wide (engine +Y = glTF +X), 16 thick
    (engine +X = glTF +Z), 128 tall, origin at the centre of its base."""
    mb = MeshBuilder(L.BARRIER_SIZE, L.BARRIER, skinned=False)
    mb.box((0.0, 64.0, 0.0), (128.0, 64.0, 8.0), rects={"*": "barrier_edge", "+z": "barrier_face",
                                                         "-z": "barrier_face"})
    return mb


def generate_props():
    out = []
    crate = build_crate().build()
    p = C.out_path("models", "props", "crate.gltf")
    _export_rigid(p, "crate", crate, "models/props", "../../textures/models/props.png")
    _write_gqc(p.with_suffix(".gqc"), "crate", "models/props/crate.gltf", [(0, "crate")], [], [], [], [],
               ["Rigid prop: 32 x 32 x 32 in crate, origin at the centre of its base.",
                "Material \"models/props\" -> textures/models/props.png."])
    out += ["models/props/crate.gltf", "models/props/crate.gqc"]
    torch = build_torch().build()
    p = C.out_path("models", "props", "torch.gltf")
    _export_rigid(p, "torch", torch, "models/props", "../../textures/models/props.png")
    flame = TORCH_RING + TORCH_AXIS * 10.8
    _write_gqc(p.with_suffix(".gqc"), "torch", "models/props/torch.gltf", [(0, "torch")], [], [],
               [("flame", "root", _to_engine(flame))], [],
               ["Rigid prop: wall torch. Origin at the wall mount point; the wall plane is glTF z = 0 and",
                "the torch sticks out along +Z (engine +X). 'bone root' on a rigid model = the model origin.",
                "Material \"models/props\" -> textures/models/props.png. Attach a fire sprite/light at 'flame'."])
    out += ["models/props/torch.gltf", "models/props/torch.gqc"]
    barrier = build_barrier().build()
    p = C.out_path("models", "props", "barrier.gltf")
    _export_rigid(p, "barrier", barrier, "models/barrier", "../../textures/models/barrier.png")
    _write_gqc(p.with_suffix(".gqc"), "barrier", "models/props/barrier.gltf", [(0, "barrier")], [], [], [], [],
               ["Rigid prop: the Arcane Barrier (MVP M8), 256 wide along engine +Y, 16 thick along +X,",
                "128 tall; origin at the centre of its base. Material \"models/barrier\" ->",
                "textures/models/barrier.png (violet glyphs; the client draws it fullbright, translucent)."])
    out += ["models/props/barrier.gltf", "models/props/barrier.gqc"]
    return out, crate, torch


def generate() -> list[str]:
    a, sk, meshes = generate_blockout()
    a += generate_faction_characters(sk, meshes[0])
    b, _, _ = generate_v_staff()
    c, _, _ = generate_props()
    return a + b + generate_item_viewmodels() + c
