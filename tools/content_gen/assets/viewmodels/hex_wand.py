"""Hex Wand viewmodel: the Ashen Covenant's starting sidearm, a crooked blackthorn wand.

The object: a knuckle-bone pommel, a sinew-wrapped grip, a crooked thorny blackthorn shaft
with a twist of sinew below the head, and a small bird skull whose open beak clamps a sickly
green crystal (the focus tip); its eye sockets glow the same green. A bone charm on a cord
hangs from the skull's neck on its own joint and swings with the wand's motion (a damped
pendulum simulated per clip).

How it moves: idle holds the wand low and loose with the tip slowly circling like a predator
looking for prey; cast is a whip-crack of the wrist (cock, snap at the crosshair, rebound);
recharge presents the wand, the left palm sweeps under the skull and cradles it, the wand taps
twice into the palm and twirls back ready; inspect rolls it through the fingers, then holds the
skull up so one glowing eye stares at the player while it cocks its head like a bird.
"""

from __future__ import annotations

import math

import numpy as np

from .. import common as C
from .. import models as M
from .. import noise as N
from .. import quat as Q
from ..mesh import Ring
from . import kit as K

NAME = "v_hex_wand"
SHOWS = "a crooked blackthorn hex wand with a bird skull clamping a green crystal"
CAST_INTERVAL = 0.375        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.2       # length the recharge clip is authored at
LEFT_HAND = True
IDLE_SECONDS = 4.0

RECTS = {
    "bone": (192, 128, 64, 64),      # skull, pommel and charm
    "sinew": (0, 144, 64, 32),       # the twist below the head and the charm's cord
    "socket": (64, 144, 16, 16),     # the skull's glowing eye sockets
}
PALETTE = {
    "wood": [(0.0, (16, 12, 13)), (0.4, (32, 24, 24)), (0.75, (50, 38, 34)), (1.0, (70, 54, 46))],
    "wood_cap": (30, 22, 20),
    "wrap": (54, 42, 36),
    "crystal": [(0.0, (34, 72, 18)), (0.5, (106, 184, 62)), (0.8, (160, 232, 118)), (1.0, (226, 255, 200))],
    "crystal_edge": (210, 255, 180),
    # The gloves (glove.py). Moss-brown leather, green trim, bone.
    "sleeve": (56, 54, 46), "glove": (98, 88, 58), "glove_dark": (56, 50, 38), "glove_trim": (62, 104, 44),
    "glove_metal": (200, 188, 152), "glove_gem": (136, 240, 86), "stitch": (206, 200, 150),
}

# Distances along the grip axis from the grip point G, inches.
POMMEL = (-4.1, -2.5)
GRIP = (-2.6, 2.2)
SHAFT_END = 7.7
CRYSTAL = 10.0               # centre of the crystal in the beak
TIP = 11.0                   # the crystal's point: the focus tip
CHARM_AT = 7.6               # the charm hangs from the neck, under the skull


def _charm_pivot():
    """Bind position of the charm joint: under the skull's neck."""
    grip = np.array(dict((name, at) for name, _, at in M.VSTAFF_JOINTS)["staff"])
    up = M._perp_basis(M.STAFF_DIR, np.array([0.0, 1.0, 0.0]))[0]
    return tuple(grip + M.STAFF_DIR * CHARM_AT - up * 0.48)


JOINTS = [("charm", "staff", _charm_pivot())]


# ===========================================================================
# Object
# ===========================================================================

def _rings(rig, prof):
    """Rings along the grip axis: prof = [(distance from G, side r, front r, offset vector), ...]."""
    staff = rig.j("staff")
    a0, a1 = prof[0][0], prof[-1][0]
    return [Ring(tuple(rig.G + rig.d * a + off), rs, rf, (a - a0) / (a1 - a0), staff) for a, rs, rf, off in prof]


def _spike(mb, rig, base, point, radius, rect):
    """A four-sided cone from base to point (a thorn)."""
    staff = rig.j("staff")
    mb.tube([Ring(tuple(base), radius, radius, 0.0, staff), Ring(tuple(point), 0.01, 0.01, 1.0, staff)],
            4, point - base, rig.d, rect, smooth_angle=40)


def _crook(rig, a):
    """Sideways offset of the shaft's centre at distance a: straight in the hand, crooked above."""
    knots = (-5.0, 2.4, 3.7, 5.0, 6.2, 7.4, 12.0)
    ups = (0.0, 0.0, 0.10, -0.08, 0.10, 0.0, 0.0)
    sides = (0.0, 0.0, -0.10, 0.11, -0.05, 0.0, 0.0)
    return rig.up * float(np.interp(a, knots, ups)) + rig.side * float(np.interp(a, knots, sides))


def _shaft_radius(a):
    """Radius of the shaft at distance a: tapering toward the head."""
    return 0.44 - 0.018 * (a - 2.0)


def _shaft(mb, rig):
    """Wrap under the hand, the knuckle-bone pommel, the crooked shaft and its thorns."""
    G, d, up, side = rig.G, rig.d, rig.up, rig.side
    zero = np.zeros(3)
    wrap = [(GRIP[0], 0.56, 0.56, zero), (GRIP[0] + 0.2, 0.66, 0.66, zero), (GRIP[1] - 0.2, 0.66, 0.66, zero),
            (GRIP[1], 0.5, 0.5, zero)]
    mb.tube(_rings(rig, wrap), 12, d, up, "wrap", smooth_angle=60)
    knuckle = [(POMMEL[0], 0.3, 0.22, zero), (-3.85, 0.66, 0.5, zero), (-3.4, 0.78, 0.6, zero),
               (-2.95, 0.6, 0.52, zero), (POMMEL[1], 0.46, 0.46, zero)]
    mb.tube(_rings(rig, knuckle), 10, d, up, "bone", cap_start="bone", smooth_angle=70, bulge_start=0.1)
    nodes = (3.7, 5.0, 6.2)
    prof = []
    for a in (2.0, 2.9, 3.7, 4.4, 5.0, 5.6, 6.2, 6.9, SHAFT_END):
        r = _shaft_radius(a) + (0.07 if a in nodes else 0.0)
        prof.append((a, r, r * 0.93, _crook(rig, a)))
    mb.tube(_rings(rig, prof), 8, d, up, "wood", smooth_angle=55)
    for k, a in enumerate((3.7, 5.0, 6.2, 4.4)):
        ang = 1.9 + 2.4 * k
        radial = up * math.cos(ang) + side * math.sin(ang)
        base = G + d * a + _crook(rig, a) + radial * 0.3
        _spike(mb, rig, base, base + (radial * 0.75 + d * 0.55) * (1.0 if k < 3 else 0.7), 0.12, "wood")


def _sinew(mb, rig):
    """A twist of sinew spiralling up the neck below the skull."""
    G, d, up, side = rig.G, rig.d, rig.up, rig.side
    pts = []
    for i in range(13):
        s = i / 12
        a = 6.3 + 1.35 * s
        ang = 2.0 * math.pi * 2.25 * s
        r = _shaft_radius(a) - 0.01
        pts.append(G + d * a + _crook(rig, a) + (up * math.cos(ang) + side * math.sin(ang)) * r)
    staff = rig.j("staff")
    for i in range(len(pts) - 1):
        seg = [Ring(tuple(p), 0.09, 0.09, (i + k) / 12, staff) for k, p in enumerate(pts[i:i + 2])]
        mb.tube(seg, 3, pts[i + 1] - pts[i], d, "sinew", smooth_angle=70)


def _skull(mb, rig):
    """Bird skull: cranium, glowing eye sockets, an open beak clamping the crystal."""
    G, d, up, side = rig.G, rig.d, rig.up, rig.side
    cranium = [(7.35, 0.3, 0.3, up * 0.0), (7.6, 0.62, 0.6, up * 0.08), (8.0, 0.78, 0.76, up * 0.14),
               (8.5, 0.78, 0.74, up * 0.16), (8.95, 0.6, 0.55, up * 0.14), (9.3, 0.42, 0.36, up * 0.1)]
    mb.tube(_rings(rig, cranium), 10, d, up, "bone", cap_end="bone", smooth_angle=70)
    upper = [(8.9, 0.46, 0.36, up * 0.28), (9.6, 0.38, 0.3, up * 0.4), (10.3, 0.26, 0.2, up * 0.44),
             (10.9, 0.13, 0.12, up * 0.32), (11.35, 0.04, 0.04, up * 0.02)]
    mb.tube(_rings(rig, upper), 6, d, up, "bone", smooth_angle=70)
    lower = [(8.9, 0.38, 0.22, up * -0.3), (9.5, 0.24, 0.14, up * -0.42), (9.95, 0.04, 0.04, up * -0.44)]
    mb.tube(_rings(rig, lower), 6, d, up, "bone", smooth_angle=70)
    for sgn in (1.0, -1.0):
        n = side * (sgn * math.cos(math.radians(35.0))) + up * math.sin(math.radians(35.0))
        c = G + d * 8.6 + up * 0.15
        rings = [Ring(tuple(c + n * 0.6), 0.3, 0.27, 0.0, rig.j("staff")),
                 Ring(tuple(c + n * 0.78), 0.25, 0.22, 1.0, rig.j("staff"))]
        mb.tube(rings, 6, n, d, "bone", cap_end="socket", smooth_angle=50, bulge_end=-0.05)


def _crystal(mb, rig):
    """The green crystal in the beak, its point at TIP."""
    centre = rig.G + rig.d * CRYSTAL
    prof = ((-1.0, 0.05), (-0.55, 0.3), (0.0, 0.36), (0.45, 0.28), (1.0, 0.03))
    rings = [Ring(tuple(centre + rig.d * a), r, r, i / 4, rig.j("staff")) for i, (a, r) in enumerate(prof)]
    mb.tube(rings, 6, rig.d, rig.up, "crystal", cap_start="crystal", cap_end="crystal", smooth_angle=20,
            phase=math.pi / 6)


def _charm(mb, rig):
    """A cord, a finger bone and a green bead hanging straight down from the neck (bind pose)."""
    j = rig.j("charm")
    P = rig.pos("charm")
    down = np.array([0.0, -1.0, 0.0])
    fwd = np.array([0.0, 0.0, 1.0])
    cord = [Ring(tuple(P), 0.05, 0.05, 0.0, j), Ring(tuple(P + down * 1.15), 0.05, 0.05, 1.0, j)]
    mb.tube(cord, 3, down, fwd, "sinew", smooth_angle=70)
    bone = [(1.05, 0.09, 0.08), (1.15, 0.19, 0.16), (1.35, 0.13, 0.12), (1.7, 0.12, 0.11), (1.85, 0.18, 0.15),
            (1.95, 0.08, 0.07)]
    rings = [Ring(tuple(P + down * a), rs, rf, i / (len(bone) - 1), j) for i, (a, rs, rf) in enumerate(bone)]
    mb.tube(rings, 6, down, fwd, "bone", smooth_angle=70)
    bead = [(1.95, 0.03), (2.05, 0.15), (2.2, 0.03)]
    rings = [Ring(tuple(P + down * a), r, r, i / 2, j) for i, (a, r) in enumerate(bead)]
    mb.tube(rings, 6, down, fwd, "crystal", smooth_angle=30)


def build(mb, rig):
    """The object in the hand; returns the focus tip's offset from the grip."""
    _shaft(mb, rig)
    _sinew(mb, rig)
    _skull(mb, rig)
    _crystal(mb, rig)
    _charm(mb, rig)
    return rig.d * TIP


# ===========================================================================
# Atlas
# ===========================================================================

def paint(atlas, rng):
    """Bone (pale, stained at the ends), sinew (twisted, yellowed) and the glowing sockets."""
    u, v = K.uv(atlas, "bone")
    h, w = u.shape
    n = N.fbm(rng, h, w, 6, 4)
    bone = C.rgb((214, 204, 176)) * (0.86 + 0.2 * n[..., None])
    stain = C.smoothstep(0.55, 0.85, N.fbm(rng, h, w, 3, 3)) * 0.35 + 0.25 * np.abs(v - 0.5) * 2.0
    bone = C.lerp(bone, C.rgb((120, 104, 78)), np.clip(stain, 0, 0.6)[..., None])
    cracks = C.smoothstep(0.7, 0.74, N.fbm(rng, h, w, 14, 2))
    bone *= (1.0 - 0.3 * cracks)[..., None]
    atlas.put("bone", bone, spec=0.12)

    u, v = K.uv(atlas, "sinew")
    h, w = u.shape
    twist = 0.5 + 0.5 * np.sin((u * 3.0 + v * 9.0) * 2.0 * math.pi)
    sinew = C.rgb((176, 150, 108)) * (0.7 + 0.35 * twist[..., None]) * (0.9 + 0.15 * N.fbm(rng, h, w, 6, 3)[..., None])
    atlas.put("sinew", sinew, spec=0.08)

    u, v = K.uv(atlas, "socket")
    r = np.sqrt((u - 0.5) ** 2 + (v - 0.5) ** 2) * 2.0
    glow = np.exp(-(r / 0.35) ** 2)[..., None]
    sock = C.lerp(C.rgb((6, 8, 5)), C.rgb((150, 230, 96)), glow)
    atlas.put("socket", sock, illum=0.9)


# ===========================================================================
# Clips
# ===========================================================================

# The idle hold: the wand low and loose under the line of aim, the wrist rolled out.
HOLD = K.pose({"hand_r": Q.chain(Q.rx(4.0), Q.ry(4.0), Q.rz(-10.0))}, {"root": (0.2, -0.5, 0.0)})
CIRCLE_SECONDS = 2.0         # one lap of the tip's prowl (divides IDLE_SECONDS)


def idle(rig, t, dur):
    """Low and loose; the tip prowls in a small uneven circle (slow on top, quick below)."""
    th = 2.0 * math.pi * t / CIRCLE_SECONDS
    th += 0.45 * math.sin(th)
    prowl = K.pose({"hand_r": Q.chain(Q.ry(2.4 * math.cos(th)), Q.rx(1.8 * math.sin(th))),
                    "staff": K.spin(rig, 4.0 * math.sin(th + 0.8))})
    return K.add(K.add(HOLD, K.breathe(t, dur, lift=0.08, pitch=0.5, yaw=0.3)), prowl)


def _home(rig):
    return idle(rig, 0.0, IDLE_SECONDS)


def _on_home(rig, rot=None, move=None):
    """A pose given as rotations and offsets layered on idle's first frame."""
    return K.add(_home(rig), K.pose(rot, move))


def _world(rig, pose_):
    """World rotations and positions of every joint for a pose."""
    rot, move = pose_
    trans = {n: rig.sk.local[rig.j(n)] + np.asarray(o, np.float64) for n, o in move.items()}
    return rig.sk.fk(rot, trans)


AIM_AT = 40.0                # inches down the crosshair the wand points at when it casts


def _pointed(rig, pose_, direction):
    """pose_ with the wrist turned so the wand points along a view-space direction."""
    wr, _ = _world(rig, pose_)
    turn = Q.between(Q.rotate(wr[rig.j("staff")], rig.d), direction)
    parent = wr[rig.j("arm_r")]
    rot, move = pose_
    return {**rot, "hand_r": Q.chain(Q.conj(parent), turn, parent, rot.get("hand_r", Q.IDENTITY))}, move


def _aimed(rig, pose_):
    """pose_ with the wrist turned so the wand points down-range, at the crosshair AIM_AT ahead."""
    _, wp = _world(rig, pose_)
    return _pointed(rig, pose_, np.array([0.0, 0.0, AIM_AT]) - wp[rig.j("staff")])


def draw(rig, t, dur):
    """Swung up from below with the wand drooping and rolling, flicked up into the hold."""
    low = K.add(K.lowered(), K.pose({"hand_r": Q.rx(45.0), "staff": K.spin(rig, -160.0)}))
    rising = _on_home(rig, {"hand_r": Q.rx(9.0), "arm_r": Q.rx(2.0), "staff": K.spin(rig, -70.0)},
                      {"root": (-0.4, -0.5, -0.4)})
    flick = _on_home(rig, {"hand_r": Q.rx(-12.0), "staff": K.spin(rig, 8.0)}, {"root": (0.0, 0.25, 0.3)})
    settle = _on_home(rig, {"hand_r": Q.rx(3.0)})
    return K.keyframed([(0.0, low), (0.17, rising, K.ease_out), (0.3, flick, K.ease_in), (0.4, settle),
                        (dur, _home(rig))], t)


def cast(rig, t, dur):
    """Whip crack: the wrist cocks back for a frame, snaps the tip onto the crosshair (release),
    whips past it, kicks back above the hold and settles."""
    cock = _on_home(rig, {"hand_r": Q.chain(Q.rx(-13.0), Q.ry(-4.0), Q.rz(8.0)), "arm_r": Q.rx(-1.0)},
                    {"root": (0.0, 0.15, -0.4)})
    snap = _aimed(rig, _on_home(rig, {"hand_r": Q.rz(-6.0), "arm_r": Q.rx(-1.5)}, {"root": (-0.1, 0.1, 1.0)}))
    whip = K.add(snap, K.pose({"hand_r": Q.rx(9.0)}, {"root": (0.0, -0.05, 0.25)}))
    kick = _on_home(rig, {"hand_r": Q.rx(-8.0)}, {"root": (0.0, 0.05, 0.2)})
    settle = _on_home(rig, {"hand_r": Q.rx(1.5)})
    return K.keyframed([(0.0, _home(rig)), (1.0 / 30.0, cock, K.ease_out), (2.0 / 30.0, snap, K.ease_in),
                        (0.11, whip, K.ease_out), (0.19, kick), (0.27, settle), (dur, _home(rig))], t)


def _palm(rig):
    """Bind-pose point just off the left palm (where it touches or strokes) and the forearm axis."""
    E, W = rig.pos("arm_l"), rig.pos("hand_l")
    af = (W - E) / np.linalg.norm(W - E)
    normal = M._perp_basis(af, np.array([-1.0, -0.2, 0.0]))[0]
    return W + af * 2.2 + normal * 0.7, af


def _head(rig, pose_, along, off=(0.0, 0.0, 0.0)):
    """World point on the wand `along` inches from the grip, plus a world offset."""
    wr, wp = _world(rig, pose_)
    s = rig.j("staff")
    return wp[s] + Q.rotate(wr[s], rig.d * along) + np.asarray(off, np.float64)


def _left_to(rig, pose_, target, arm_rot):
    """pose_ with the left forearm turned by arm_rot and moved so the palm point lies on `target`."""
    rot, move = pose_
    rot = {**rot, "arm_l": arm_rot}
    move = {**move, "arm_l": np.zeros(3)}
    wr, wp = _world(rig, (rot, move))
    palm, _ = _palm(rig)
    hand = rig.j("hand_l")
    now = wp[hand] + Q.rotate(wr[hand], palm - rig.pos("hand_l"))
    move["arm_l"] = Q.rotate(Q.conj(wr[rig.j("root")]), np.asarray(target) - now)
    return rot, move


def recharge(rig, t, dur):
    """The ritual: the wand is drawn in and presented, the left palm sweeps under the skull while
    the wand rolls over it, settles as a cradle, the wand taps twice into the palm, the hand drops
    away and the wand twirls a full turn back into the hold."""
    _, af = _palm(rig)
    stowed = K.pose(move={"arm_l": K.LEFT_STOWED})
    present = _on_home(rig, {"hand_r": Q.rx(-4.0), "arm_r": Q.rx(-6.0)}, {"root": (0.2, -1.1, -0.4)})
    rolled = K.add(present, K.pose({"staff": K.spin(rig, 40.0)}))
    tap = K.add(present, K.pose({"hand_r": Q.rx(8.0)}))
    palm_up = Q.chain(Q.rx(22.0), Q.ry(-4.0), Q.axis_angle(af, -90.0))
    cradle = _head(rig, tap, 8.3, (0.0, -0.8, 0.0))
    give = np.array([0.0, -0.2, 0.0])
    lift = _on_home(rig, {"hand_r": Q.rx(-9.0)}, {"root": (0.3, 0.1, 0.0)})
    keys = [(0.0, K.add(_home(rig), stowed)),
            (0.25, _left_to(rig, present, cradle + (3.0, -1.5, -0.5), palm_up)),
            (0.7, _left_to(rig, rolled, cradle + (-1.6, 0.1, 0.2), Q.chain(Q.ry(-15.0), palm_up))),
            (0.95, _left_to(rig, present, cradle, palm_up)),
            (1.08, _left_to(rig, tap, cradle + give, palm_up), K.ease_in),
            (1.2, _left_to(rig, present, cradle, palm_up), K.ease_out),
            (1.3, _left_to(rig, tap, cradle + give, palm_up), K.ease_in),
            (1.45, _left_to(rig, present, cradle, palm_up), K.ease_out),
            (1.68, K.add(lift, stowed)),
            (1.98, _on_home(rig, {"hand_r": Q.rx(5.0)})),
            (2.08, _on_home(rig, {"hand_r": Q.rx(-1.5)})),
            (dur, _home(rig))]
    twirl = K.pose({"staff": K.spin(rig, -360.0 * K.back_out((t - 1.5) / 0.5))})
    return K.add(K.keyframed(keys, t), twirl)


def _scalar(keys, t):
    """A keyed number: keys [(time, value, ease), ...] like K.keyframed's (ease shapes the arrival)."""
    if t <= keys[0][0]:
        return keys[0][1]
    for (t0, v0, _), (t1, v1, ease) in zip(keys, keys[1:]):
        if t <= t1:
            return v0 + (v1 - v0) * ease((t - t0) / (t1 - t0))
    return keys[-1][1]


# Inspect's roll of the wand in the fingers, degrees about its axis: two pushes of the thumb,
# three quarters of a turn as it is raised (the skull's face turns to the player), two cocks of
# the head like a curious bird, and a quarter turn back to the hold.
INSPECT_ROLL = [(0.0, 0.0, K.smooth), (0.35, 0.0, K.smooth), (0.8, 220.0, K.ease_out), (1.0, 232.0, K.smooth),
                (1.4, 360.0, K.back_out), (1.95, 630.0, K.smooth), (2.12, 660.0, K.ease_out),
                (2.45, 660.0, K.smooth), (2.56, 604.0, K.ease_out), (2.8, 604.0, K.smooth),
                (2.92, 630.0, K.smooth), (3.6, 720.0, K.smooth)]


def inspect(rig, t, dur):
    """Rolled through the fingers held across the view, raised and turned so the skull stares at
    the player and cocks its head twice, then lowered back into the hold."""
    def held(arm, root, direction):
        return _pointed(rig, _on_home(rig, {"arm_r": arm}, {"root": root}), np.array(direction))

    across = held(Q.chain(Q.ry(10.0), Q.rx(-4.0)), (1.0, 0.0, 2.0), (0.8, 0.35, 0.5))
    across_b = held(Q.chain(Q.ry(12.0), Q.rx(-6.0)), (1.2, 0.3, 2.2), (0.75, 0.42, 0.5))
    upright = held(Q.chain(Q.ry(12.0), Q.rx(-8.0)), (2.0, -3.5, 5.0), (0.3, 0.95, 0.1))
    stare = held(Q.chain(Q.ry(15.0), Q.rx(-10.0)), (2.8, -4.0, 8.0), (-0.15, 0.9, -0.4))
    stare_b = held(Q.chain(Q.ry(15.0), Q.rx(-10.0)), (2.7, -3.9, 7.7), (-0.12, 0.9, -0.43))
    settle = _on_home(rig, {"hand_r": Q.rx(3.0)})
    keys = [(0.0, _home(rig)), (0.35, across), (1.45, across_b), (1.72, upright), (1.95, stare, K.ease_out),
            (2.85, stare_b), (3.15, upright), (3.45, settle, K.ease_out), (dur, _home(rig))]
    thumb = K.pose({"hand_r": Q.rz(5.0 * math.sin(2.0 * math.pi * K.linear((t - 0.35) / 1.05)))})
    roll = K.pose({"staff": K.spin(rig, _scalar(INSPECT_ROLL, t))})
    return K.add(K.add(K.keyframed(keys, t), thumb), roll)


# ===========================================================================
# The charm: a damped pendulum hung from the neck, driven by the clip's motion
# ===========================================================================

CHARM_LENGTH = 1.6           # pivot to the charm's weight, inches
GRAVITY = 240.0              # in/s^2: lighter than real so the swing is slow enough to read
DAMPING = 3.5                # 1/s
STEP = 1.0 / 240.0           # simulation step, seconds
CORD_CLEARANCE = 0.8         # cosine of the narrowest angle between the cord and the wand's axis
BLEND_OUT = 0.3              # a one-shot clip's charm eases onto idle's first frame over this much of it
_tracks: dict = {}


def _constrain(u, v, axis):
    """Keeps the cord out of the shaft and the skull: at least CORD_CLEARANCE off the wand's axis."""
    along = float(u @ axis)
    if abs(along) <= CORD_CLEARANCE:
        return u, v
    u = u - axis * (along - math.copysign(CORD_CLEARANCE, along))
    return u / np.linalg.norm(u), v - axis * float(v @ axis)


def _simulate(rig, fn, dur, u, v, laps):
    """Cord directions over `laps` passes of a clip (the last pass is kept) and the end state."""
    n = int(round(dur / STEP))
    frames = [_world(rig, fn(rig, i * STEP, dur)) for i in range(n + 1)]
    staff, charm = rig.j("staff"), rig.j("charm")
    pivot = np.array([wp[charm] for _, wp in frames])
    acc = np.zeros_like(pivot)
    acc[1:-1] = (pivot[2:] - 2.0 * pivot[1:-1] + pivot[:-2]) / (STEP * STEP)
    gravity = np.array([0.0, -GRAVITY, 0.0])
    out = []
    for _ in range(laps):
        out = []
        for i, (wr, _) in enumerate(frames):
            f = gravity - acc[i] - DAMPING * v
            v = v + (f - u * float(f @ u)) * STEP
            v = v - u * float(v @ u)
            u = u + v * (STEP / CHARM_LENGTH)
            u = u / np.linalg.norm(u)
            q = wr[staff]
            u, v = _constrain(u, v, Q.rotate(q, rig.d))
            out.append((q, u))
    return out, u, v


def _track(rig, name, fn, dur):
    """The charm's local rotations of a clip at STEP and its end state (memoised: every sample of
    a clip shares one run). Idle runs three laps from rest and keeps the last, so it loops; every
    other clip starts from idle's state at its first frame."""
    if (name, dur) not in _tracks:
        if name == "idle":
            start, laps = (np.array([0.0, -1.0, 0.0]), np.zeros(3)), 3
        else:
            start, laps = _track(rig, "idle", idle, IDLE_SECONDS)[1], 1
        sim, u, v = _simulate(rig, fn, dur, *start, laps)
        rots = [Q.chain(Q.conj(q), Q.between(Q.rotate(q, (0.0, -1.0, 0.0)), cord), q) for q, cord in sim]
        _tracks[(name, dur)] = (rots, (u, v))
    return _tracks[(name, dur)]


def _with_charm(name, fn):
    """A clip with the charm's swing added; a one-shot clip's charm lands on idle's first frame."""
    def clip(rig, t, dur):
        rot, move = fn(rig, t, dur)
        track = _track(rig, name, fn, dur)[0]
        q = track[min(len(track) - 1, int(round(t / STEP)))]
        if name != "idle":
            start = dur * (1.0 - BLEND_OUT)
            q = Q.slerp(q, _track(rig, "idle", idle, IDLE_SECONDS)[0][0], K.smooth((t - start) / (dur - start)))
        return {**rot, "charm": q}, move
    return clip


ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, _with_charm("idle", idle)),
    ("draw", K.DEPLOY_SECONDS, False, _with_charm("draw", draw)),
    ("cast", 0.36, False, _with_charm("cast", cast)),
    ("recharge", RECHARGE_SECONDS, False, _with_charm("recharge", recharge)),
    ("inspect", 3.6, False, _with_charm("inspect", inspect)),
]
EVENTS = [("cast", 2, "cast_release")]
