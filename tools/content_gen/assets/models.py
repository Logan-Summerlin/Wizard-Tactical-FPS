"""Procedural models and their .gqc sidecars (content/models/**): the blockout, the props, and the skeleton, shapes and
export the other model modules build on. glTF axes: metres, +Y up, faces +Z, +X
is the model's left."""

import dataclasses
import math
from dataclasses import dataclass, field

import numpy as np

from . import common as C, layout as L, quat as Q
from .gltf import GltfBuilder
from .mesh import MeshBuilder, Ring

INCH_TO_M = 1.0 / 39.3701
SCALE_TO_ENGINE = 39.3701
FPS = 30


# ---- Skeleton ----

@dataclass
class Skeleton:
    names: list[str]
    parents: list[int]
    world: np.ndarray  # (J, 3) bind positions, inches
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
        """World rotations and positions for a pose. rot: name -> local quat; trans: name -> local translation."""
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
    """Lowest ankle height that keeps every sole contact point above the ground for a given world foot pitch
    (positive = toes down). Rolling over the heel or the ball of the foot falls out of this automatically."""
    p = math.radians(pitch_deg)
    return max(-(cy * math.cos(p) - cz * math.sin(p)) for cy, cz in FOOT_CONTACTS) + 0.1


# ---- Blockout mesh ----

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
    rings = [Ring((0, y, z), rs, rf, (72.0 - y) / (72.0 - 62.6), hed, hed, 1.0, keep) for y, rs, rf, z, keep in head]
    if lod > 0:
        rings[-2] = Ring((0, 71.7, -0.1), 2.0, 2.3, (72.0 - 71.7) / 9.4, hed, hed, 1.0, 2)
    mb.tube(rings, BODY_SIDES["head"][lod], (0, 1, 0), (0, 0, 1), "head", lod,
            cap_start="cap_skin", cap_end="cap_hair", bulge_start=0.3, bulge_end=0.2)


ARM_ROWS = [
    # x,   rs,  rf,  j0, j1, w0, keep
    (5.0, 3.0, 3.0, "upper_arm", "clavicle", 0.4, 2), (8.0, 2.9, 2.9, "upper_arm", "clavicle", 0.85, 1),
    (11.5, 2.6, 2.7, "upper_arm", "upper_arm", 1.0, 2), (15.0, 2.2, 2.4, "upper_arm", "upper_arm", 1.0, 0),
    (17.3, 2.0, 2.1, "upper_arm", "forearm", 0.75, 1), (18.5, 2.0, 2.05, "upper_arm", "forearm", 0.5, 2),
    (19.7, 2.05, 2.1, "forearm", "upper_arm", 0.75, 1), (23.0, 2.1, 2.2, "forearm", "forearm", 1.0, 0),
    (27.0, 1.5, 1.8, "forearm", "forearm", 1.0, 1), (28.6, 1.4, 1.7, "forearm", "hand", 0.5, 2),
]
ARM_IN_CUFF = (26.3, 1.58, 1.87, "forearm", "forearm", 1.0, 2)  # where the arm ends in a glove


def _add_arm(mb: MeshBuilder, sk: Skeleton, lod: int, side: str, sgn: float, gloved: bool) -> None:
    """Arm (axis along +-X, front +Z), to the wrist or into the glove's cuff."""
    rows = ARM_ROWS[:-2] + [ARM_IN_CUFF] if gloved else ARM_ROWS
    rings = [Ring((sgn * x, 58.0, 0.0), rs, rf, (x - 5.0) / (28.6 - 5.0),
                  _j(sk, f"{j0}_{side}"), _j(sk, f"{j1}_{side}"), w0, keep) for x, rs, rf, j0, j1, w0, keep in rows]
    mb.tube(rings, BODY_SIDES["arm"][lod], (sgn, 0, 0), (0, 0, 1), "arm", lod, cap_end="cap_skin")


def _add_hand(mb: MeshBuilder, sk: Skeleton, lod: int, side: str, sgn: float) -> None:
    """Bare hand (palm down, thickness along Y, width along Z) and thumb: only the hit mesh has them."""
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


@dataclass
class GloveFrame:
    """What characters/glove.py needs to know of a figure."""
    mb: MeshBuilder
    sk: Skeleton
    lod: int

    def pick(self, near, medium, far):
        return (near, medium, far)[self.lod]

    def skin(self, name: str, other: str | None = None, w: float = 1.0) -> tuple:
        return (_j(self.sk, name), _j(self.sk, other or name), w)

    def radius(self, part: str, x: float) -> tuple:
        """(radius across, radius front-back, centre offset) of the arm at x."""
        at = [row[0] for row in ARM_ROWS]
        return (*(float(np.interp(x, at, [row[k] for row in ARM_ROWS])) for k in (1, 2)), 0.0)


def _add_gloves(mb: MeshBuilder, sk: Skeleton, lod: int, top: float, flare: float) -> None:
    """The roster's gloves (characters/glove.py): a fist round the focus and an open left hand."""
    from .characters import glove  # imported here: glove.py builds on this module
    for side, pose in (("l", "open"), ("r", "grip")):
        glove.add(GloveFrame(mb, sk, lod), side, pose, glove.Cut(top=top, flare=flare))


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
    rings = [Ring((sgn * 4.0, cy, z), rs, rf, (z + 2.6) / 10.0, foo, foo, 1.0, keep) for z, rs, rf, cy, keep in foot]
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
    if not BODY_SIDES["belt"][lod]:
        return
    pel, spi = _j(sk, "pelvis"), _j(sk, "spine")
    belt = [Ring((0, 41.2, 0.0), 6.5, 4.45, 0.0, pel, spi, 0.7), Ring((0, 41.2, 0.05), 7.0, 4.95, 0.1, pel, spi, 0.7),
            Ring((0, 39.0, 0.05), 7.3, 5.15, 0.9, pel, pel, 1.0), Ring((0, 39.0, 0.0), 6.85, 4.7, 1.0, pel, pel, 1.0)]
    mb.tube(belt, BODY_SIDES["belt"][lod], (0, -1, 0), (0, 0, 1), "belt", lod, smooth_angle=50)


def _add_tabard(mb: MeshBuilder, sk: Skeleton, lod: int) -> None:
    """Front panel following the body contour (team colour)."""
    pel, spi, che = _j(sk, "pelvis"), _j(sk, "spine"), _j(sk, "chest")
    rows = [(56.0, 2.6, 6.0, che, che, 1.0), (50.0, 3.0, 5.85, che, che, 1.0), (44.5, 3.0, 4.95, spi, spi, 1.0),
            (40.1, 3.1, 5.6, pel, spi, 0.7), (35.0, 3.2, 5.1, pel, pel, 1.0), (29.0, 3.3, 5.0, pel, pel, 1.0)]
    if lod == 2:
        rows = [rows[0], rows[3], rows[5]]
    th = 0.25
    pos, uvs, tris, jw = [], [], [], []
    y_top, y_bot = rows[0][0], rows[-1][0]
    for y, hw, z, j0, j1, w0 in rows:
        v = (y_top - y) / (y_top - y_bot)
        for x, u in ((-hw, 0.0), (hw, 1.0)):  # front face (model right -> left)
            pos.append((x, y, z + th))
            uvs.append(mb._uv("tabard", u, v))
            jw.append((j0, j1, w0))
        for x, u in ((-hw, 0.0), (hw, 1.0)):  # back face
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


def build_blockout_mesh(sk: Skeleton, lod: int, bare_hands: bool = False) -> MeshBuilder:
    """The bare humanoid: trousers, tabard, pauldrons, a belt and gloves."""
    mb = MeshBuilder(L.BLOCKOUT_SIZE, L.BLOCKOUT, skinned=True)
    _add_torso(mb, sk, lod, TORSO_ROWS)
    _add_neck_and_head(mb, sk, lod)
    for side, sgn in (("l", 1.0), ("r", -1.0)):
        _add_arm(mb, sk, lod, side, sgn, gloved=not bare_hands)
        if bare_hands:
            _add_hand(mb, sk, lod, side, sgn)
        _add_leg(mb, sk, lod, side, sgn)
        _add_foot(mb, sk, lod, side, sgn)
        _add_pauldron(mb, sk, lod, side, sgn)
    _add_belt(mb, sk, lod)
    _add_tabard(mb, sk, lod)
    if not bare_hands:
        _add_gloves(mb, sk, min(lod + 1, 2), top=25.6, flare=0.55)
    return mb


# ---- Shared export helpers ----

def ground_clamp(sk: Skeleton, mesh, rot: dict, trans: dict):
    """Lift the pelvis so no skinned LOD0 vertex goes below the floor (y = 0)."""
    wr, wp = sk.fk(rot, trans)
    mats = []
    for i in range(len(sk.names)):
        m = np.eye(4)
        m[:3, :3] = Q.to_matrix(wr[i])
        m[:3, 3] = wp[i] - m[:3, :3] @ sk.world[i]  # world * inverse bind (pure translation)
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


def _sample_anim(sk: Skeleton, func, dur: float, loop: bool, translate_joints=("root", "pelvis")):
    """Sample at 30 fps including both end points (frames = dur*30 + 1)."""
    whole = int(math.floor(dur * FPS + 1e-6))
    times = np.arange(whole + 1, dtype=np.float64) / FPS
    if dur - times[-1] > 1e-6:  # e.g. 0.35 s: keys every 1/30 s plus an exact end key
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


def _new_glb(material: str) -> GltfBuilder:
    g = GltfBuilder()
    g.add_material(material, f"../../textures/{material}.png")
    g.doc["asset"]["extras"] = {"units": "metres", "up": "+Y", "forward": "+Z",
                                "source": "tools/content_gen/assets/models.py"}
    return g


def _metres(mesh):
    return dataclasses.replace(mesh, positions=mesh.positions * INCH_TO_M)


def write_skeletal(rel: str, sk: Skeleton, meshes: list[tuple[str, object]], material: str, anims, lods=(),
                   hitboxes=(), attachments=(), events=(), translate_joints=("root", "pelvis")) -> list[str]:
    """Writes models/<rel>.glb and .gqc: meshes in inches skinned to `sk`, clips [(name, seconds, loops, pose)] sampled
    at 30 fps, `lods` the screen heights at which the second and later meshes take over."""
    g = _new_glb(material)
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
        ibm[i] = m.T  # glTF matrices are column-major
    skin = g.add_skin("Armature", node_of, ibm, node_of[0])
    mesh_nodes = []
    for mname, mesh in meshes:
        mesh_nodes.append(g.add_node(name=mname, mesh=g.add_mesh(mname, _metres(mesh), 0), skin=skin))
    for name, dur, loop, func in anims:
        times, rots, trs = _sample_anim(sk, func, dur, loop, translate_joints)
        channels = []
        for jn in translate_joints:
            channels.append((node_of[sk.index[jn]], "translation", np.array(trs[jn]) * INCH_TO_M))
        for jn in sk.names:
            channels.append((node_of[sk.index[jn]], "rotation", np.array(rots[jn])))
        g.add_animation(name, times, channels)
    g.set_scene_nodes([node_of[0]] + mesh_nodes)
    levels = [(i, name, *lods[i - 1:i]) for i, (name, _) in enumerate(meshes)]
    return _write(g, rel, levels, [(a[0], a[2], a[1]) for a in anims], hitboxes, attachments, events)


def write_rigid(rel: str, meshes, material: str, attachments=(), lods=()) -> list[str]:
    """Writes models/<rel>.glb and .gqc of an unskinned model in inches: one mesh, or one per level of detail with the
    screen heights (`lods`) at which the later ones take over; attachments sit on "root", the model origin."""
    meshes = meshes if isinstance(meshes, list) else [meshes]
    name = rel.rsplit("/", 1)[-1]
    names = [name] + [f"{name}_lod{i}" for i in range(1, len(meshes))]
    g = _new_glb(material)
    children = [g.add_node(name=n, mesh=g.add_mesh(n, _metres(m), 0)) for n, m in zip(names, meshes)]
    g.set_scene_nodes([g.add_node(name="root", children=children)])
    return _write(g, rel, [(i, n, *lods[i - 1:i]) for i, n in enumerate(names)], attachments=attachments)


def _to_engine(v):
    """glTF axes -> engine axes (no scaling): x = z, y = x, z = y."""
    return (v[2], v[0], v[1])


def _fmt(v):
    return " ".join(f"{x:g}" for x in (round(float(c), 2) + 0.0 for c in v))


def _hitbox_from_mesh(mesh, sk: Skeleton, bone: str, extra_bones=(), pad=0.0):
    """Tight AABB (inches, glTF axes) of the LOD0 vertices weighted >= 0.5 to `bone`."""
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


def _write(g: GltfBuilder, rel: str, lods, anims=(), hitboxes=(), attachments=(), events=()) -> list[str]:
    path = C.out_path("models", *f"{rel}.glb".split("/"))
    g.write(path)
    lines = ["// Generated by tools/content_gen/generate_assets.py. Do not edit by hand.", f"model {path.stem} {{",
             f"    source \"models/{rel}.glb\"", f"    scale {SCALE_TO_ENGINE}"]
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
    path.with_suffix(".gqc").write_text("\n".join(lines + ["}", ""]), encoding="utf-8", newline="\n")
    return [f"models/{rel}.glb", f"models/{rel}.gqc"]


# ---- Character blockout ----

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


def _write_character(name: str, sk: Skeleton, meshes, hit_mesh) -> list[str]:
    """A skinned character with the blockout's animations, attachments, events and hit boxes."""
    from . import clips  # imported here: clips.py builds on this module

    def clamped(func):
        return lambda sk_, t, dur: ground_clamp(sk_, hit_mesh, *func(sk_, t, dur))
    return write_skeletal(f"characters/{name}", sk, [(f"Body_LOD{lod}", m) for lod, m in enumerate(meshes)],
                          f"models/{name}", [(n, d, loop, clamped(f)) for n, d, loop, f in clips.ANIMS], (0.25, 0.1),
                          character_hitboxes(hit_mesh, sk), character_attachments(), clips.EVENTS)


def character_hitboxes(hit_mesh, sk: Skeleton) -> list:
    return [(bone, group, *_hitbox_from_mesh(hit_mesh, sk, bone, extra)) for bone, group, extra in BLOCKOUT_HITBOXES]


def character_attachments() -> list:
    return [(name, bone, _to_engine(offset)) for name, bone, offset in BLOCKOUT_ATTACHMENTS]


def generate_blockout() -> list[str]:
    sk = make_skeleton(BLOCKOUT_JOINTS)
    hit_mesh = build_blockout_mesh(sk, 0, bare_hands=True).build()
    meshes = [build_blockout_mesh(sk, lod).build() for lod in range(3)]
    return _write_character("blockout", sk, meshes, hit_mesh)


# ---- What the item viewmodels share ----
# An item is built around the grip point on the grip axis STAFF_DIR, so that the hand closes round it.

VSTAFF_JOINTS = [
    ("root", None, (0.0, 0.0, 0.0)),
    ("arm_r", "root", (-7.7, -11.4, -0.4)),      # elbow pivot
    ("hand_r", "arm_r", (-6.1, -6.7, 10.2)),     # wrist pivot
    ("staff", "hand_r", (-5.4, -5.2, 12.5)),     # grip point on the staff axis
]
STAFF_DIR = np.array([0.15, 0.42, 1.0]) / np.linalg.norm([0.15, 0.42, 1.0])


def around(loop) -> np.ndarray:
    """The texture u (0..1, by length) of each point of a closed loop and of its first point again."""
    steps = [float(np.linalg.norm(b - a)) for a, b in zip(loop, loop[1:] + loop[:1])]
    return np.concatenate([[0.0], np.cumsum(steps)]) / sum(steps)


def loft(mb: MeshBuilder, rows, rect: str, u=None, tip=None, smooth: float = 65.0) -> None:
    """Skins a tube over loops of points: rows = [(points, v, (j0, j1, w0)), ...]. u gives the texture u of each
    point of a loop and of its first point again (default: by length round the widest loop)."""
    n = len(rows[0][0])
    if u is None:
        u = around(max((r[0] for r in rows), key=lambda loop: float(np.ptp(np.array(loop), axis=0).sum())))
    pos, uvs, jw, tris = [], [], [], []
    for points, v, skin in rows:
        for k in range(n + 1):
            pos.append(points[k % n])
            uvs.append(mb._uv(rect, u[k], v))
            jw.append(skin)
    for i in range(len(rows) - 1):
        for k in range(n):
            a = i * (n + 1) + k
            tris += [(a, a + 1, a + n + 1), (a + 1, a + n + 2, a + n + 1)]
    centres = [np.mean(points, axis=0) for points, _, _ in rows]
    facing = 0.0
    for a, b, c in tris:
        i = a // (n + 1)
        out = (pos[a] + pos[b] + pos[c]) / 3.0 - (centres[i] + centres[i + 1]) / 2.0
        facing += float(np.cross(pos[b] - pos[a], pos[c] - pos[a]) @ out)
    if tip is not None:
        pos.append(np.asarray(tip, np.float64))
        uvs.append(mb._uv(rect, float(np.mean(u[:n])), rows[-1][1]))
        jw.append(rows[-1][2])
        base = (len(rows) - 1) * (n + 1)
        tris += [(base + k, base + k + 1, len(pos) - 1) for k in range(n)]
    if facing < 0.0:
        tris = [(a, c, b) for a, b, c in tris]
    mb.triangles(pos, uvs, tris, jw, smooth)


def _perp_basis(d, hint):
    d = d / np.linalg.norm(d)
    o = np.asarray(hint, np.float64) - d * float(np.dot(hint, d))
    o /= np.linalg.norm(o)
    w = np.cross(d, o)
    return o, w


# ---- Rigid props ----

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
    rings = [Ring(tuple(R0 + h * a), r, r, v)
             for a, r, v in ((0.45, 0.78, 0.0), (0.45, 1.0, 0.3), (-0.45, 1.0, 0.7), (-0.45, 0.78, 1.0))]
    mb.tube(rings, 8, -h, (0, 0, 1), "torch_iron", smooth_angle=50)
    # handle
    rings = [Ring(tuple(R0 + h * a), r, r, v)
             for a, r, v in ((-7.0, 0.5, 1.0), (-2.0, 0.6, 0.62), (3.0, 0.68, 0.25), (6.2, 0.72, 0.0))]
    mb.tube(rings, 8, h, (0, 0, 1), "torch_wood", cap_start="torch_wood", smooth_angle=60)
    # pitch-soaked head
    rings = [Ring(tuple(R0 + h * a), r, r, v)
             for a, r, v in ((5.9, 0.8, 1.0), (6.8, 1.1, 0.66), (8.6, 1.18, 0.33), (9.8, 0.9, 0.0))]
    mb.tube(rings, 8, h, (0, 0, 1), "torch_head", cap_end="torch_head", smooth_angle=60, bulge_end=0.3)
    return mb


def build_barrier() -> MeshBuilder:
    """The Arcane Barrier: a slab 256 wide (engine +Y = glTF +X), 16 thick."""
    mb = MeshBuilder(L.BARRIER_SIZE, L.BARRIER, skinned=False)
    mb.box((0.0, 64.0, 0.0), (128.0, 64.0, 8.0), rects={"*": "barrier_edge", "+z": "barrier_face",
                                                         "-z": "barrier_face"})
    return mb


def generate_props() -> list[str]:
    return (write_rigid("props/crate", build_crate().build(), "models/props")
            + write_rigid("props/torch", build_torch().build(), "models/props",
                          [("flame", "root", _to_engine(TORCH_RING + TORCH_AXIS * 10.8))])
            + write_rigid("props/barrier", build_barrier().build(), "models/barrier"))


def generate() -> list[str]:
    from . import characters, viewmodels    # imported here: they build on this module
    return generate_blockout() + characters.generate() + viewmodels.generate() + generate_props()
