"""Frostshard Staff viewmodel: the SMG of the game, a light birch staff that throws ice shards.

The object: a slender white-birch shaft bound in silver, frost creeping down from the head. On
top a silver crown holds a halo of six long ice shards splayed like a frozen flower around a
central spike. The halo (`halo`) turns about the shaft like a revolver cylinder, and every
shard has a joint of its own (`shard0` .. `shard5`) so it can slide down into the crown and
grow back out. No joint can scale, so a "retracted" shard is folded upright and pulled down
inside the silver ferrule and the shaft, where it cannot be seen.

How it moves: it is light and quick in the hand. Idle is a small breath with the halo turning
very slowly; a cast is a short stab that levels the head down-range while the halo clicks
one notch (60 degrees, so a cast restarted every 0.3 s never pops); a recharge pulls the
staff back and retracts the spent shards; the left palm strokes up over the head while the
halo clicks round, one notch per regrown shard, before the staff snaps back to ready.
"""

from __future__ import annotations

import math

import numpy as np

from .. import common as C
from .. import models as M
from .. import modeltex as T
from .. import noise as N
from .. import quat as Q
from ..mesh import Ring
from . import kit as K

NAME = "v_frostshard_staff"
SHOWS = "frostshard staff: a silver-bound birch staff crowned with a turning halo of ice shards"
CAST_INTERVAL = 0.3        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.6     # length the recharge clip is authored at
LEFT_HAND = True
IDLE_SECONDS = 4.0
INSPECT_SECONDS = 4.0

# The head, in inches along the grip axis from the grip point G.
HUB = 9.0                  # centre of the crown: every halo joint sits here, on the axis
SHARDS = 6
NOTCH = 360.0 / SHARDS     # one click of the halo: the halo looks the same after it
SHARD_LEN = 3.1
SHARD_BASE = 0.3           # distance of a shard's foot from the axis
SPLAY = 34.0               # angle of a shard to the axis
SPIKE_LEN = 4.2            # the central spike: the focus the shards leave from
STOW = SHARD_LEN + 0.25    # how far a retracted shard is pulled down below the hub

_G0 = np.asarray(M.VSTAFF_JOINTS[3][2], np.float64)
_HUB_AT = tuple(_G0 + M.STAFF_DIR * HUB)
JOINTS = [("halo", "staff", _HUB_AT)] + [(f"shard{k}", "halo", _HUB_AT) for k in range(SHARDS)]

PALETTE = {
    "wrap": (176, 182, 190),                     # silver-grey cord under the hand
    "wood": [(0.0, (150, 140, 124)), (0.4, (206, 200, 188)), (0.75, (230, 226, 216)), (1.0, (246, 244, 238))],
    "wood_cap": (196, 186, 168),
    "metal": (196, 202, 212),                    # silver
    "crystal": [(0.0, (40, 110, 160)), (0.45, (110, 200, 245)), (0.75, (175, 236, 255)), (1.0, (246, 252, 255))],
    "crystal_edge": (240, 252, 255),
    # The gloves (glove.py). Slate-blue leather, silver and ice.
    "sleeve": (70, 82, 106), "glove": (104, 120, 148), "glove_dark": (60, 72, 98), "glove_trim": (168, 208, 234),
    "glove_metal": (198, 204, 214), "glove_gem": (110, 214, 255), "stitch": (220, 232, 244),
}


# ===========================================================================
# Geometry
# ===========================================================================

def _radial(rig, k: int) -> np.ndarray:
    """Unit direction from the axis to shard k's foot (bind pose)."""
    ang = math.radians(30.0 + NOTCH * k)
    return rig.up * math.cos(ang) + rig.side * math.sin(ang)


def _shard_dir(rig, k: int) -> np.ndarray:
    a = math.radians(SPLAY)
    return rig.d * math.cos(a) + _radial(rig, k) * math.sin(a)


def _shaft(mb, rig, joint: int) -> None:
    """Birch shaft from below the screen to the crown; v = 0 at the head (the frost end), and the
    part between the hand and the crown gets a third of the texture."""
    prof = [(-26.0, 0.6, 1.0), (-8.0, 0.6, 0.75), (-2.8, 0.6, 0.55), (2.6, 0.55, 0.3), (HUB - 1.2, 0.5, 0.0)]
    rings = [Ring(tuple(rig.G + rig.d * a), r, r, v, joint) for a, r, v in prof]
    mb.tube(rings, 10, rig.d, rig.up, "wood", cap_start="cap_wood", smooth_angle=70)
    M._grip(mb, rig.G, rig.d, joint)
    for a in (-4.0, 3.3):                                            # silver bindings
        M._along(mb, rig.G, rig.d, rig.up, [(a - 0.25, 0.6, 0.6), (a, 0.68, 0.68), (a + 0.25, 0.6, 0.6)], 10,
                 "metal", joint)


def _crown(mb, rig, joint: int) -> None:
    """Silver ferrule and crown cup; a retracted shard hides inside it and the shaft below."""
    prof = [(HUB - 1.5, 0.53, 0.53), (HUB - 1.2, 0.6, 0.6), (HUB - 0.9, 0.55, 0.55), (HUB - 0.35, 0.8, 0.8),
            (HUB, 0.62, 0.62)]
    M._along(mb, rig.G, rig.d, rig.up, prof, 10, "metal", joint, cap_end="cap_metal", smooth_angle=50)


def _spike(mb, rig, joint: int) -> None:
    """The central spike, a long hexagonal crystal on the axis."""
    base = rig.G + rig.d * (HUB - 0.3)
    prof = [(0.0, 0.3), (0.9, 0.36), (2.6, 0.24), (SPIKE_LEN, 0.02)]
    rings = [Ring(tuple(base + rig.d * a), r, r, a / SPIKE_LEN, joint) for a, r in prof]
    mb.tube(rings, 6, rig.d, rig.up, "crystal", smooth_angle=20, phase=math.pi / 6)


def _spur(mb, root, direction, normal, length, width, joint) -> None:
    """A small flat ice barb (three triangles; its open foot sits inside the shard)."""
    side = np.cross(direction, normal)
    verts = [root + side * width, root - side * width, root + normal * width, root + direction * length]
    uvs = [mb._uv("crystal", 0.2, 0.9), mb._uv("crystal", 0.8, 0.9), mb._uv("crystal", 0.5, 0.9),
           mb._uv("crystal", 0.5, 0.1)]
    centre = sum(verts) / 4.0
    tris = []
    for a, b in ((0, 1), (1, 2), (2, 0)):
        n = np.cross(verts[b] - verts[a], verts[3] - verts[a])
        mid = (verts[a] + verts[b] + verts[3]) / 3.0 - centre
        tris.append((a, b, 3) if float(n @ mid) > 0.0 else (b, a, 3))
    mb.triangles(verts, uvs, tris, [(joint, joint, 1.0)] * 4, smooth_angle=10)


def _shard(mb, rig, k: int) -> None:
    """Shard k of the halo: a long five-sided ice needle with two barbs, skinned to its joint."""
    joint = rig.j(f"shard{k}")
    s = _shard_dir(rig, k)
    out = _radial(rig, k)
    foot = rig.G + rig.d * HUB + out * SHARD_BASE
    prof = [(0.0, 0.08), (0.6, 0.2), (2.0, 0.15), (SHARD_LEN, 0.01)]
    rings = [Ring(tuple(foot + s * a), r, r * 0.8, a / SHARD_LEN, joint) for a, r in prof]
    mb.tube(rings, 5, s, out, "crystal", smooth_angle=25)
    normal = np.cross(s, out)
    for sign, at in ((1.0, 1.3), (-1.0, 1.9)):                       # snowflake barbs, one each side
        root = foot + s * at
        barb = s * 0.6 + normal * sign * 0.8
        _spur(mb, root, barb / np.linalg.norm(barb), out, 0.55, 0.07, joint)


def build(mb, rig):
    """The object in the hand; returns the focus tip's offset from the grip."""
    joint = rig.j("staff")
    _shaft(mb, rig, joint)
    _crown(mb, rig, joint)
    _spike(mb, rig, rig.j("halo"))
    for k in range(SHARDS):
        _shard(mb, rig, k)
    return rig.d * (HUB - 0.3 + SPIKE_LEN)


# ===========================================================================
# Texture: birch bark with frost creeping down from the head (v = 0 at the head)
# ===========================================================================

def paint(atlas, rng):
    u, v = K.uv(atlas, "wood")
    h, w = u.shape
    bark = C.ramp(np.clip(0.75 + 0.25 * (N.fbm(rng, h, w, 3, 4) - 0.5), 0, 1), PALETTE["wood"])
    # Lenticels: short dark dashes across the trunk, and a few black knots.
    dash = N.value_noise(rng, h, w, 90, 6)
    lent = C.smoothstep(0.78, 0.86, dash) * C.smoothstep(0.3, 0.7, N.fbm(rng, h, w, 2, 3))
    bark = C.lerp(bark, C.rgb((52, 48, 46)), (0.75 * lent)[..., None])
    for _ in range(5):
        ku, kv = rng.uniform(0.0, 1.0), rng.uniform(0.25, 0.95)
        r = np.sqrt(((u - ku) * 1.4) ** 2 + ((v - kv) * 16.0) ** 2)
        bark = C.lerp(bark, C.rgb((40, 36, 34)), C.smoothstep(0.35, 0.15, r)[..., None])
    # Frost: thick at the head, thinning into fingers that creep down the grain.
    fingers = 0.04 + 0.22 * N.fbm(rng, h, w, 4, 4) ** 3 + 0.04 * np.sin(u * 2.0 * np.pi * 3.0) ** 2
    frost = C.smoothstep(fingers + 0.04, fingers - 0.04, v)
    sparkle = C.smoothstep(0.8, 0.9, N.value_noise(rng, h, w, 120, 24)) * frost
    ice = C.lerp(C.rgb((170, 222, 245)), C.rgb((236, 250, 255)), (0.6 * N.fbm(rng, h, w, 8, 3))[..., None])
    bark = C.lerp(bark, ice, (0.85 * frost)[..., None])
    bark = C.lerp(bark, C.rgb((255, 255, 255)), sparkle[..., None])
    T._paint(atlas.img, atlas.rects["wood"], bark)
    mp = atlas.masks("wood")
    mp[..., 0] = 0.05 + 0.5 * frost
    mp[..., 1] = 0.35 * frost + 0.4 * sparkle


# ===========================================================================
# Poses
# ===========================================================================

def _halo(rig, degrees: float) -> K.Pose:
    return K.pose({"halo": Q.axis_angle(rig.d, degrees)})


def _shard_pose(rig, k: int, grown: float, splay: float = 0.0):
    """(rotation, offset) of shard k: grown 0 = pulled down inside the ferrule, 1 = out (may
    overshoot); it first slides up out of the crown, then splays open."""
    s_dir, out = _shard_dir(rig, k), _radial(rig, k)
    fold = Q.between(s_dir, rig.d)
    upright = Q.rotate(fold, out * SHARD_BASE)
    stowed = (fold, -upright - rig.d * STOW)
    standing = (fold, -upright)
    if grown < 0.6:
        lo, hi, s = stowed, standing, max(0.0, grown) / 0.6
    else:
        lo, hi, s = standing, (Q.IDENTITY, np.zeros(3)), (grown - 0.6) / 0.4
    rot = Q.slerp(lo[0], hi[0], s)
    if splay:
        rot = Q.chain(Q.axis_angle(np.cross(rig.d, out), splay), rot)
    return rot, lo[1] + (hi[1] - lo[1]) * s


def _shards(rig, grown, splay: float = 0.0) -> K.Pose:
    """All shards: grown is one value or a function of the shard index."""
    fn = grown if callable(grown) else (lambda _k: grown)
    rot, move = {}, {}
    for k in range(SHARDS):
        rot[f"shard{k}"], move[f"shard{k}"] = _shard_pose(rig, k, fn(k), splay)
    return rot, move


def _left_hand(rig, target, aim, facing, wrist: float = 0.0) -> K.Pose:
    """The left arm placed so the middle of the open palm lies at `target` (root space) and faces
    `facing`, the forearm pointing along `aim`; `wrist` bends the hand back (-) or in (+)."""
    E, W = rig.pos("arm_l"), rig.pos("hand_l")
    af = (W - E) / np.linalg.norm(W - E)
    normal = M._perp_basis(af, np.array([-1.0, -0.2, 0.0]))[0]          # the way the bind palm faces
    palm = W + af * 2.4 + normal * 0.9
    aim = np.asarray(aim, np.float64) / np.linalg.norm(aim)
    swing = Q.between(af, aim)
    have = Q.rotate(swing, normal)
    want = np.asarray(facing, np.float64) - aim * float(np.dot(facing, aim))
    roll = math.degrees(math.atan2(float(np.dot(np.cross(have, want), aim)), float(np.dot(have, want))))
    q_arm = Q.chain(Q.axis_angle(aim, roll), swing)
    q_hand = Q.rx(wrist)
    reach = W - E + Q.rotate(q_hand, palm - W)
    off = np.asarray(target, np.float64) - E - Q.rotate(q_arm, reach)
    return K.pose({"arm_l": q_arm, "hand_l": q_hand}, {"arm_l": off})


def _staff_in_root(rig, body: K.Pose) -> tuple[np.ndarray, np.ndarray]:
    """The hub and the staff's axis in root space for a body pose."""
    rot, move = body
    rot = {k: v for k, v in rot.items() if k != "root"}
    trans = {n: rig.sk.local[rig.j(n)] + np.asarray(o, np.float64) for n, o in move.items() if n != "root"}
    wr, wp = rig.sk.fk(rot, trans)
    i = rig.j("staff")
    return wp[i] + Q.rotate(wr[i], rig.d * HUB), Q.rotate(wr[i], rig.d)


# ===========================================================================
# Clips
# ===========================================================================

def idle(rig, t, dur):
    """A light breath; the halo turns one notch per loop and the shards flex a little."""
    body = K.breathe(t, dur, lift=0.08, pitch=0.45, yaw=0.3)
    flick = K.pose({"hand_r": Q.chain(Q.rz(0.8 * K.wave(t, dur / 2.0)), Q.rx(0.5 * K.wave(t, dur / 2.0, 0.3)))})
    halo = _halo(rig, NOTCH * t / dur)
    return K.add(K.add(K.add(body, flick), halo), _shards(rig, 1.0, 1.5 * K.wave(t, dur / 2.0, 0.6)))


def _home(rig):
    return idle(rig, 0.0, IDLE_SECONDS)


def draw(rig, t, dur):
    """Comes up from below with a quarter twist; the shards snap out one after another as it
    arrives and the halo spins into place."""
    up = K.pose({"root": Q.chain(Q.rx(-2.0), Q.rz(1.5)), "hand_r": Q.rx(-4.0), "staff": K.spin(rig, -20.0)},
                {"root": (0.0, 0.4, 0.3)})
    body = K.keyframed([(0.0, K.lowered(11.0)), (0.3, up, K.ease_out), (dur, _home(rig))], t)
    spin = _halo(rig, -90.0 * (1.0 - K.ease_out((t - 0.22) / 0.26)))
    shards = _shards(rig, lambda k: K.back_out((t - 0.22 - 0.025 * k) / 0.12))
    return K.add(K.add(body, spin), shards)


def _jab(rig) -> K.Pose:
    """The cast's extended pose: the wrist lifts and pushes so the head levels down-range."""
    return K.pose({"arm_r": Q.chain(Q.ry(2.0), Q.rx(-8.0)), "hand_r": Q.chain(Q.rx(22.0), Q.ry(-6.0))},
                  {"root": (0.0, 0.8, 1.5)})


def cast(rig, t, dur):
    """A short stab: a frame of wind-up, a snap forward that levels the head, a settle with a
    little overshoot; the halo clicks round one notch and the shards flare as it fires."""
    home = _home(rig)
    cock = K.add(home, K.pose({"hand_r": Q.rx(-2.0)}, {"root": (0.0, -0.05, -0.3)}))
    jab = K.add(home, _jab(rig))
    recoil = K.add(home, K.pose({"hand_r": Q.rx(-2.5), "arm_r": Q.rx(1.0)}, {"root": (0.0, -0.08, -0.35)}))
    body = K.keyframed([(0.0, home), (0.025, cock, K.ease_out), (0.067, jab, K.ease_in), (0.14, recoil),
                        (dur, home)], t)
    click = _halo(rig, NOTCH * K.back_out((t - 0.067) / 0.09))
    flare = 9.0 * math.exp(-max(0.0, t - 0.06) / 0.05) * K.linear(t / 0.06)
    return K.add(K.add(body, click), _shards(rig, 1.0, flare))


def _beside(axis) -> np.ndarray:
    """Unit direction to the screen left of a staff axis, square to it."""
    left = np.array([1.0, 0.0, 0.0]) - axis * float(axis[0])
    return left / np.linalg.norm(left)


def _pulled_back(rig) -> K.Pose:
    """The recharge pose: drawn in toward the chest and stood up, the head low and near the centre."""
    return K.add(_home(rig), K.pose({"arm_r": Q.ry(8.0), "hand_r": Q.chain(Q.rx(-16.0), Q.ry(-4.0))},
                                    {"root": (0.0, -1.6, 0.8)}))


def recharge(rig, t, dur):
    """Pull back while the spent shards shiver and sink into the crown; the left palm rises beside
    the crown and strokes up over the head while the halo clicks round, a new shard popping out
    at each notch; the hand leaves and the staff snaps back to ready."""
    home, back = _home(rig), _pulled_back(rig)
    hub, axis = _staff_in_root(rig, back)
    left = _beside(axis)
    reach = np.array([-0.3, 0.6, 0.74])
    cover_in = _left_hand(rig, hub - axis * 1.6 + left * 2.4, reach, -left, wrist=-6.0)
    cover_mid = _left_hand(rig, hub + axis * 0.6 + left * 2.2, reach, -left - axis * 0.3, wrist=0.0)
    cover_out = _left_hand(rig, hub + axis * 3.2 + left * 0.9, reach, -axis - left, wrist=10.0)
    low = K.pose({}, {"arm_l": K.LEFT_STOWED})
    ready = K.add(home, K.pose({"hand_r": Q.rx(2.0)}, {"root": (0.0, 0.15, 0.3)}))
    body = K.keyframed([(0.0, K.add(home, low)), (0.4, K.add(back, low)),
                        (0.72, K.add(back, cover_in), K.back_out), (1.35, K.add(back, cover_mid)),
                        (1.95, K.add(back, cover_out)), (2.2, K.add(back, low), K.ease_in),
                        (2.42, K.add(ready, low), K.ease_out), (dur, K.add(home, low))], t)
    grow_at = [0.88 + 0.18 * k for k in range(SHARDS)]
    shiver = math.sin(t * 2.0 * math.pi * 14.0) * max(0.0, 1.0 - abs(t - 0.22) / 0.2)
    pops = sum(math.exp(-((t - g - 0.05) / 0.04) ** 2) for g in grow_at)
    jolt = K.pose({"hand_r": Q.chain(Q.rz(1.5 * shiver), Q.rx(-1.2 * pops))})
    notches = sum(K.back_out((t - g + 0.06) / 0.1) for g in grow_at)

    def grown(k):
        if t < 0.6:
            return 1.0 - K.smooth((t - 0.12 - 0.04 * k) / 0.16)
        return K.back_out((t - grow_at[k]) / 0.12)
    return K.add(K.add(K.add(body, jolt), _halo(rig, -NOTCH * notches)), _shards(rig, grown))


def _presented(rig) -> K.Pose:
    """The inspect pose: the head brought toward the centre and turned to show the shards."""
    return K.add(_home(rig), K.pose({"arm_r": Q.ry(4.0), "hand_r": Q.chain(Q.rz(-20.0), Q.rx(-22.0), Q.ry(2.0))},
                                    {"root": (1.5, -1.8, -0.8)}))


def inspect(rig, t, dur):
    """Bring the head in and turn it to catch the light, flick the halo round with the left hand,
    watch it spin down, then settle back."""
    home, show = _home(rig), _presented(rig)
    turn = K.add(show, K.pose({"hand_r": Q.rz(30.0), "staff": K.spin(rig, 40.0)}))
    hub, axis = _staff_in_root(rig, turn)
    left = _beside(axis)
    reach = np.array([-0.25, 0.6, 0.76])
    ready = _left_hand(rig, hub - axis * 0.4 + left * 3.0, reach, -left, wrist=-12.0)
    flick = _left_hand(rig, hub + axis * 3.4 + left * 2.2, reach, -left - axis * 0.5, wrist=16.0)
    low = K.pose({}, {"arm_l": K.LEFT_STOWED})
    body = K.keyframed([(0.0, K.add(home, low)), (0.55, K.add(show, low)), (1.35, K.add(turn, low)),
                        (1.7, K.add(turn, ready)), (1.8, K.add(turn, flick), K.ease_in), (2.25, K.add(turn, low)),
                        (3.35, K.add(show, low)), (dur, K.add(home, low))], t)
    spin = NOTCH * 7.0 * K.ease_out((t - 1.76) / 1.7)
    return K.add(body, _halo(rig, -spin))


ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", CAST_INTERVAL, False, cast),
    ("recharge", RECHARGE_SECONDS, False, recharge),
    ("inspect", INSPECT_SECONDS, False, inspect),
]
EVENTS = [("cast", 2, "cast_release")]
