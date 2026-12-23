"""Thunder Rod viewmodel: the hand cannon of the Storm school, a short, heavy rod of dark iron.

The object, from the butt up the grip axis: a weighted iron pommel with a copper ring, a dark
leather grip, an iron guard, a coil of copper wire round the neck, a flywheel collar with three
copper-capped lugs on its own joint (`collar`, it spins about the rod), and a lightning-rod
fork: an iron yoke with two bowed tines on their own joints (`prong_a` screen right, `prong_b`
screen left, they ring like a tuning fork) and a blue-white crystal between them with a spark
arcing across the tine tips (`spark`, it flickers).

How it moves: the rod is heavy, so it lags and sinks. Idle is a firm hold with a low hum (the
tines and the spark quiver). A cast is a hard recoil: shoved back on the first frame, snapped up
and twisted at the wrist by the second, the tines ring and the collar indexes one notch (a
third of a turn), then the arm hauls it back down past the bead and settles. The draw swings it
up with weight while the collar spins down to rest. The recharge tips the rod up, the left hand
rakes the collar twice to wind it and slaps the fork, and the rod is levelled again. The
inspect raises the rod upright, turns the fork to the light and flicks it so the tines ring,
then tosses it up to turn end over end once (a cartwheel in the plane of the screen) and
catches it.
"""

from __future__ import annotations

import math

import numpy as np

from .. import common as C
from .. import models as M
from .. import modeltex as T
from .. import quat as Q
from ..mesh import Ring
from . import kit as K

NAME = "v_thunder_rod"
SHOWS = "thunder rod: a heavy iron lightning-rod fork with a copper coil and a spinning collar"
CAST_INTERVAL = 0.6        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.2     # length the recharge clip is authored at
IDLE_SECONDS = 2.0
CAST_SECONDS = 0.6
INSPECT_SECONDS = 3.6
LEFT_HAND = True

# Stations along the grip axis, inches from the grip point G.
COLLAR_AT = 5.9
YOKE_AT = 7.2
SPARK_AT = 9.0
GAP_AT = 10.7              # the spark gap between the tine tips: the focus tip
TINE_SPREAD = 1.0          # half the distance between the tines at the yoke
NOTCH = 120.0              # the collar has three lugs: one notch is a third of a turn
FRAME = 1.0 / K.FPS


def _bind(name):
    """Bind position of one of this module's joints in view space, on the rig's grip frame."""
    G = np.array(M.VSTAFF_JOINTS[-1][2])
    d = M.STAFF_DIR
    side = M._perp_basis(d, np.array([0.0, 1.0, 0.0]))[1]
    at = {"collar": d * COLLAR_AT, "prong_a": d * YOKE_AT + side * TINE_SPREAD,
          "prong_b": d * YOKE_AT - side * TINE_SPREAD, "spark": d * SPARK_AT}[name]
    return tuple(float(x) for x in G + at)


JOINTS = [(name, "staff", _bind(name)) for name in ("collar", "prong_a", "prong_b", "spark")]

RECTS = {
    "iron": (0, 144, 64, 64),
    "copper": (64, 144, 64, 64),
    "coil": (0, 208, 64, 48),
    "flywheel": (192, 128, 64, 64),
}
PALETTE = {
    "wrap": (58, 42, 34),
    "metal": (70, 70, 78),
    "crystal": [(0.0, (40, 60, 160)), (0.5, (120, 150, 255)), (0.8, (190, 210, 255)), (1.0, (248, 250, 255))],
    "crystal_edge": (235, 245, 255),
    # The gloves (glove.py). Copper-brown leather, storm-yellow trim.
    "sleeve": (52, 52, 62), "glove": (116, 74, 48), "glove_dark": (66, 44, 34), "glove_trim": (206, 154, 40),
    "glove_metal": (136, 138, 150), "glove_gem": (150, 196, 255), "stitch": (226, 190, 120),
}
IRON = (64, 64, 72)
COPPER = (176, 98, 52)


# ===========================================================================
# Object
# ===========================================================================

def _lathe(mb, rig, joint, prof, rect, sides=12, caps=(None, None)):
    """Turned part on the grip axis; prof = [(distance from G, radius), ...]."""
    M._along(mb, rig.G, rig.d, rig.up, [(a, r, r) for a, r in prof], sides, rect, rig.j(joint),
             cap_start=caps[0], cap_end=caps[1])


def _handle(mb, rig):
    """Pommel, grip, guard, iron core and the copper coil."""
    _lathe(mb, rig, "staff", [(-4.4, 0.15), (-4.25, 0.62), (-3.95, 0.92), (-3.45, 0.95), (-3.1, 0.7),
                              (-2.7, 0.56)], "iron", sides=10, caps=("cap_metal", None))
    _lathe(mb, rig, "staff", [(-3.12, 0.74), (-3.05, 0.84), (-2.85, 0.84), (-2.78, 0.7)], "copper", sides=8)
    _lathe(mb, rig, "staff", [(-2.75, 0.6), (-2.6, 0.67), (2.35, 0.67), (2.5, 0.6)], "wrap", sides=10)
    _lathe(mb, rig, "staff", [(2.4, 0.5), (7.4, 0.46)], "iron", sides=8)
    _lathe(mb, rig, "staff", [(2.95, 0.6), (3.05, 0.88), (3.4, 0.88), (3.5, 0.62)], "iron", sides=10)
    _lathe(mb, rig, "staff", [(3.5, 0.6), (3.6, 0.76), (5.3, 0.76), (5.4, 0.6)], "coil")


def _flywheel(mb, rig):
    """The collar on its own joint: a toothed iron wheel with three copper-capped lugs."""
    _lathe(mb, rig, "collar", [(COLLAR_AT - 0.45, 0.5), (COLLAR_AT - 0.35, 1.22), (COLLAR_AT + 0.35, 1.22),
                               (COLLAR_AT + 0.45, 0.5)], "flywheel")
    centre = rig.G + rig.d * COLLAR_AT
    for k in range(3):
        ang = math.radians(90.0 + k * NOTCH)
        radial = rig.up * math.cos(ang) + rig.side * math.sin(ang)
        tangent = np.cross(rig.d, radial)
        mb.box(centre + radial * 1.45, (0.24, 0.3, 0.32), axes=(tangent, radial, rig.d),
               rects={"*": "iron", "+y": "copper"}, joint=rig.skin("collar"))


def _tine(mb, rig, s):
    """One bowed tine of the fork (s = +1 screen right, -1 left) with its copper electrode."""
    joint = "prong_a" if s > 0 else "prong_b"
    G, d, side = rig.G, rig.d, rig.side
    path = [(YOKE_AT - 0.2, 1.0, 0.27), (8.4, 1.2, 0.24), (9.6, 1.1, 0.2), (GAP_AT - 0.1, 0.78, 0.17)]
    pts = [G + d * a + side * (s * w) for a, w, _ in path]
    for i in range(len(pts) - 1):
        seg = [Ring(tuple(pts[i]), path[i][2], path[i][2], 0.0, rig.j(joint)),
               Ring(tuple(pts[i + 1]), path[i + 1][2], path[i + 1][2], 1.0, rig.j(joint))]
        mb.tube(seg, 6, pts[i + 1] - pts[i], rig.up, "iron", smooth_angle=60)
    inward = -side * s
    M._along(mb, pts[-1] - inward * 0.1, inward, d, [(0.0, 0.2, 0.2), (0.12, 0.3, 0.3), (0.38, 0.28, 0.28),
                                                     (0.5, 0.12, 0.12)], 6, "copper", rig.j(joint),
             cap_start="cap_metal", cap_end="cap_metal")


def _fork(mb, rig):
    """Neck, yoke, both tines and the crystal in the fork."""
    _lathe(mb, rig, "staff", [(COLLAR_AT + 0.45, 0.56), (6.7, 0.66), (YOKE_AT - 0.3, 0.82)], "iron", sides=10)
    mb.box(rig.G + rig.d * YOKE_AT, (TINE_SPREAD + 0.25, 0.36, 0.34), axes=(rig.side, rig.up, rig.d),
           rects={"*": "iron"}, joint=rig.skin("staff"))
    for s in (1.0, -1.0):
        _tine(mb, rig, s)
    M._crystal(mb, rig.G + rig.d * SPARK_AT, rig.d, 0.48, rig.j("spark"))


def _arc(mb, rig):
    """A zigzag bolt across the gap between the electrodes, both faces (glows: crystal rect)."""
    centre = rig.G + rig.d * GAP_AT
    xs = np.linspace(-0.45, 0.45, 6)
    zig = [0.0, 0.24, -0.16, 0.2, -0.14, 0.0]
    width = 0.09
    pos, uvs = [], []
    for i, (x, z) in enumerate(zip(xs, zig)):
        for w in (-width, width):
            pos.append(centre + rig.side * x + rig.up * (z + w))
            uvs.append(mb._uv("crystal", i / 5.0, 0.5 + 4.0 * w))
    tris = []
    for i in range(5):
        a, b, c, e = 2 * i, 2 * i + 1, 2 * i + 2, 2 * i + 3
        tris += [(a, c, b), (b, c, e), (a, b, c), (b, e, c)]
    mb.triangles(pos, uvs, tris, [rig.skin("spark")] * len(pos), smooth_angle=10)


def build(mb, rig):
    """The rod in the hand; returns the focus tip's offset from the grip (the spark gap)."""
    _handle(mb, rig)
    _flywheel(mb, rig)
    _fork(mb, rig)
    _arc(mb, rig)
    return rig.d * GAP_AT


# ===========================================================================
# Atlas
# ===========================================================================

def paint(atlas, rng):
    """Hammered iron, copper, the wound coil and the flywheel's rim with copper index marks."""
    u, v = K.uv(atlas, "iron")
    iron = T._metal(rng, *u.shape, IRON)
    iron *= (0.85 + 0.25 * C.normalize01(np.sin(u * 40.0) * np.sin(v * 37.0)))[..., None]
    atlas.put("iron", iron, spec=0.35)

    u, v = K.uv(atlas, "copper")
    copper = T._metal(rng, *u.shape, COPPER)
    tarnish = C.smoothstep(0.55, 0.8, C.normalize01(T.N.fbm(rng, *u.shape, 6, 4)))
    copper = C.lerp(copper, C.rgb((70, 120, 100)), (0.35 * tarnish)[..., None])
    atlas.put("copper", copper, spec=0.7)

    u, v = K.uv(atlas, "coil")
    turn = (v * 16.0 + u) % 1.0                                   # one wire advances a turn per winding
    wire = C.rgb(COPPER) * (0.45 + 0.75 * np.sin(np.pi * turn))[..., None]
    atlas.put("coil", wire * (0.9 + 0.2 * T._metal(rng, *u.shape, (128, 128, 128))), spec=0.8)

    u, v = K.uv(atlas, "flywheel")
    wheel = T._metal(rng, *u.shape, IRON)
    teeth = (np.abs(((u * 14.0) % 1.0) - 0.5) < 0.12) & (np.abs(v - 0.5) < 0.42)
    wheel[teeth] *= 0.55
    marks = (np.abs(((u * 3.0) % 1.0) - 0.5) < 0.05)
    wheel[marks] = C.rgb(COPPER) * 1.1
    atlas.put("flywheel", wheel, spec=0.45)


# ===========================================================================
# Pose helpers
# ===========================================================================

def _collar(rig, degrees):
    """The collar turned by `degrees` (positive: counter-clockwise as the player sees it)."""
    return {"collar": Q.axis_angle(rig.d, -degrees)}


def _tines(rig, degrees):
    """The tines bent apart by `degrees` each (negative: together), as a tuning fork rings."""
    return {"prong_a": Q.axis_angle(rig.up, -degrees), "prong_b": Q.axis_angle(rig.up, degrees)}


def _on_frame(t):
    """t rounded to the exporter's 30 fps keys (a ring started there is sampled at its peaks)."""
    return round(t / FRAME) * FRAME


def _ring(rig, t, t0, amp, decay):
    """The tines ringing from t0: one swing per frame (15 Hz), decaying."""
    if t < t0:
        return K.REST
    s = t - t0
    return K.pose(_tines(rig, amp * math.exp(-s / decay) * math.cos(math.pi * s / FRAME)))


def _hum(rig, t):
    """The idle hum: the tines and the spark quiver; every period divides IDLE_SECONDS."""
    buzz = math.cos(math.pi * t / FRAME)
    rot = _tines(rig, 0.5 * buzz)
    rot["spark"] = Q.axis_angle(rig.d, 9.0 * K.wave(t, 0.4) + 4.0 * buzz)
    return K.pose(rot)


def idle(rig, t, dur):
    """A firm, heavy hold: a slow, small sway and the hum."""
    return K.add(K.breathe(t, dur, lift=0.08, pitch=0.45, yaw=0.3), _hum(rig, t))


def _home(rig):
    return idle(rig, 0.0, IDLE_SECONDS)


def _with(p, extra_rot=None, extra_move=None):
    """A copy of pose p with some joints set (rotations and offsets replace p's for those joints)."""
    rot, move = dict(p[0]), dict(p[1])
    rot.update(extra_rot or {})
    move.update(extra_move or {})
    return rot, move


# ===========================================================================
# Clips
# ===========================================================================

def draw(rig, t, dur):
    """Swung up from below with weight: it rises past the hold, sinks under it, settles; the
    collar spins down from a full turn to rest."""
    low = K.pose({"root": Q.chain(Q.rx(26.0), Q.rz(-14.0)), "hand_r": Q.chain(Q.rx(14.0), Q.rz(-14.0))},
                 {"root": (-2.0, -8.5, -3.0)})
    over = K.pose({"root": Q.rx(-2.5), "hand_r": Q.chain(Q.rx(-4.0), Q.rz(3.0))}, {"root": (0.0, 0.45, 0.1)})
    sink = K.pose({"root": Q.rx(1.4), "hand_r": Q.rx(2.0)}, {"root": (0.0, -0.3, -0.1)})
    rise = K.blend(low, _home(rig), 0.8)
    keys = [(0.0, low), (0.13, rise, K.ease_in), (0.27, over, K.ease_out), (0.4, sink), (dur, _home(rig))]
    p = K.keyframed(keys, t)
    s = K.linear(t / dur)
    return K.add(p, K.pose(_collar(rig, 360.0 * (1.0 - (1.0 - s) ** 2) - 360.0)))   # decelerates to 0


def _jolt(t, t0, settle):
    """0 until t0, 1 a frame later, back to 0 with a small overshoot over `settle` s."""
    if t < t0 + FRAME:
        return K.linear((t - t0) / FRAME)
    return 1.0 - K.back_out((t - t0 - FRAME) / settle)


def _twist(rig, degrees):
    """The wrist rolled about the forearm (positive: the rod's top falls to the screen right)."""
    return Q.axis_angle(rig.pos("hand_r") - rig.pos("arm_r"), -degrees)


def cast(rig, t, dur):
    """The recoil: shove back (release frame), snap up and twist, ring, haul down, settle."""
    shove = K.pose({"root": Q.rx(-1.0), "arm_r": Q.rx(-1.5), "hand_r": Q.rx(-2.0)},
                   {"root": (0.0, 0.15, -1.3)})
    kick = K.pose({"root": Q.rx(-3.0), "arm_r": Q.rx(-6.0), "hand_r": Q.chain(Q.rx(-15.0), _twist(rig, 12.0))},
                  {"root": (-0.2, 0.6, -1.8)})
    hang = K.pose({"root": Q.rx(-2.6), "arm_r": Q.rx(-5.0), "hand_r": Q.chain(Q.rx(-13.0), _twist(rig, 9.0))},
                  {"root": (-0.15, 0.55, -1.5)})
    dip = K.pose({"root": Q.rx(0.8), "arm_r": Q.rx(1.2), "hand_r": Q.chain(Q.rx(2.5), _twist(rig, -1.5))},
                 {"root": (0.0, -0.3, 0.1)})
    p = K.keyframed([(0.0, _home(rig)), (FRAME, shove, K.linear), (2 * FRAME, kick, K.ease_out),
                     (0.16, hang), (0.4, dip), (dur, _home(rig))], t)
    index = NOTCH * K.back_out((t - FRAME) / 0.12)
    p = K.add(p, K.pose(_collar(rig, index), {"spark": rig.d * (-0.7 * _jolt(t, FRAME, 0.13))}))
    return K.add(p, _ring(rig, t, FRAME, 7.0, 0.09))


# ===========================================================================
# The left hand and the toss: points of the object in view space
# ===========================================================================

def _world(rig, p, joint, point):
    """Where a bind-space point skinned to `joint` is in pose p."""
    rot, move = p
    local = rig.sk.local
    trans = {name: local[rig.j(name)] + np.asarray(off, np.float64) for name, off in move.items()}
    wr, wp = rig.sk.fk(rot, trans)
    j = rig.j(joint)
    return wp[j] + Q.rotate(wr[j], np.asarray(point, np.float64) - rig.pos(joint))


def _pads(rig):
    """The pads of the left hand's curled fingers, in bind space: what touches the rod."""
    E, W = rig.pos("arm_l"), rig.pos("hand_l")
    af = (W - E) / np.linalg.norm(W - E)
    normal = M._perp_basis(af, np.array([-1.0, -0.2, 0.0]))[0]
    return W + af * 5.2 + normal * 1.3


def _on_rod(rig, along, out_side, out_up=0.0):
    """A bind-space point beside the rod: `along` the grip axis, then out to the screen left
    (`out_side`) and up (`out_up`)."""
    return rig.G + rig.d * along - rig.side * out_side + rig.up * out_up


def _reach(rig, p, point, arm, hand):
    """Pose p with the left forearm turned by `arm`, the hand by `hand`, and moved so the finger
    pads lie on `point` (bind space, carried by the rod)."""
    p = _with(p, {"arm_l": arm, "hand_l": hand}, {"arm_l": (0.0, 0.0, 0.0)})
    target = _world(rig, p, "staff", point)
    here = _world(rig, p, "hand_l", _pads(rig))
    root = rig.sk.fk(p[0], {})[0][rig.j("root")]
    return _with(p, None, {"arm_l": Q.rotate(Q.conj(root), target - here)})


def _stowed(p):
    return _with(p, None, {"arm_l": K.LEFT_STOWED})


def _wind(t, start, turns, spin_down):
    """Collar degrees from a rake of the left hand at `start`: full speed at once, then spinning down."""
    s = K.linear((t - start) / spin_down)
    return 360.0 * turns * (1.0 - (1.0 - s) ** 3)


def recharge(rig, t, dur):
    """Tip the rod up to the left hand, rake the collar twice to wind the coil, slap the fork so
    it rings, level the rod. The spark turns with the collar as if geared to it."""
    up = K.pose({"arm_r": Q.rx(-3.0), "hand_r": Q.chain(Q.rx(-9.0), Q.ry(2.0), _twist(rig, -15.0))},
                {"root": (-0.6, -0.4, 1.2)})
    shoved = _with(up, {"hand_r": Q.chain(Q.rx(-6.0), Q.ry(1.0), _twist(rig, -12.0))})
    slapped = _with(up, {"hand_r": Q.chain(Q.rx(-10.0), Q.ry(-4.0), _twist(rig, -10.0))})
    dip = K.pose({"root": Q.rx(1.5), "hand_r": Q.rx(3.0)}, {"root": (0.0, -0.4, 0.0)})
    arm, hand = Q.chain(Q.ry(-10.0), Q.rx(-34.0)), Q.rz(60.0)
    high, low, slap = _on_rod(rig, COLLAR_AT, 2.4, 0.3), _on_rod(rig, COLLAR_AT, 2.2, -1.5), \
        _on_rod(rig, 9.4, 1.9)
    clear = _on_rod(rig, COLLAR_AT, 4.0, 0.6)
    keys = [(0.0, _stowed(_home(rig))),
            (0.32, _reach(rig, up, clear, arm, hand)),
            (0.42, _reach(rig, up, high, arm, hand)),
            (0.56, _reach(rig, shoved, low, arm, hand), K.ease_in),
            (0.74, _reach(rig, up, clear, arm, hand), K.ease_out),
            (0.84, _reach(rig, up, high, arm, hand)),
            (0.98, _reach(rig, shoved, low, arm, hand), K.ease_in),
            (1.16, _reach(rig, up, _on_rod(rig, 9.0, 4.2, 0.5), arm, Q.rz(35.0)), K.ease_out),
            (1.26, _reach(rig, slapped, slap, arm, Q.rz(35.0)), K.ease_in),
            (1.42, _reach(rig, up, _on_rod(rig, 8.0, 4.0, -2.0), arm, hand), K.ease_out),
            (1.75, _stowed(up)),
            (2.0, _stowed(dip)),
            (dur, _stowed(_home(rig)))]
    p = K.keyframed(keys, t)
    collar = _wind(t, 0.42, 1, 1.0) + _wind(t, 0.84, 1, 1.15)
    p = K.add(p, K.pose({**_collar(rig, collar), "spark": Q.axis_angle(rig.d, -0.5 * collar)}))
    return K.add(p, _ring(rig, t, _on_frame(1.26), 6.0, 0.14))


def _toss(rig, p, t, t0, flight, height, centre):
    """Pose p with the rod thrown up from the hand at t0: it rises `height` in and cartwheels
    once about the point `centre` along the grip axis, in the plane of the fork (with the rod held
    upright, the plane of the screen), and is back in the hand after `flight` s."""
    s = (t - t0) / flight
    if not 0.0 < s < 1.0:
        return p
    spin = Q.axis_angle(rig.up, 360.0 * s)
    hand = rig.sk.fk(p[0], {})[0][rig.j("hand_r")]
    lift = Q.rotate(Q.conj(hand), np.array([0.0, height * 4.0 * s * (1.0 - s), 0.0]))
    pivot = rig.d * centre
    return _with(p, {"staff": spin}, {"staff": pivot - Q.rotate(spin, pivot) + lift})


def inspect(rig, t, dur):
    """Raise the rod upright and turn the fork to the light, flick it so the tines ring, then toss
    it up cartwheeling once and catch it with the weight driving the hand down."""
    show = K.pose({"arm_r": Q.rx(-6.0), "hand_r": Q.chain(Q.rx(-32.0), Q.ry(8.0), _twist(rig, -15.0))},
                  {"root": (0.0, -1.8, 2.5)})
    turn = _with(show, {"hand_r": Q.chain(Q.rx(-28.0), Q.ry(4.0), _twist(rig, 55.0))})
    flick = _with(turn, {"hand_r": Q.chain(Q.rx(-36.0), Q.ry(2.0), _twist(rig, 62.0))})
    cock = K.add(show, K.pose({"hand_r": Q.rx(9.0)}, {"root": (0.0, -0.8, 0.0)}))
    throw = K.add(show, K.pose({"hand_r": Q.rx(-8.0)}, {"root": (0.0, 0.7, 0.0)}))
    caught = K.add(show, K.pose({"arm_r": Q.rx(3.0), "hand_r": Q.rx(8.0)}, {"root": (0.0, -1.0, 0.0)}))
    keys = [(0.0, _home(rig)), (0.5, show), (1.15, turn), (1.25, flick, K.ease_out), (1.45, turn),
            (1.75, show), (1.95, cock), (2.05, throw, K.ease_in), (2.3, show, K.ease_out), (2.6, show),
            (2.7, caught, K.ease_out), (2.95, show), (dur, _home(rig))]
    p = K.add(K.keyframed(keys, t), _ring(rig, t, _on_frame(1.25), 5.0, 0.12))
    p = K.add(p, _ring(rig, t, _on_frame(2.66), 4.0, 0.1))
    p = K.add(p, K.pose(_collar(rig, NOTCH * K.ease_out((t - 2.05) / 1.2))))
    return _toss(rig, p, t, 2.05, 0.6, 6.0, 4.0)


ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", CAST_SECONDS, False, cast),
    ("recharge", RECHARGE_SECONDS, False, recharge),
    ("inspect", INSPECT_SECONDS, False, inspect),
]
EVENTS = [("cast", 1, "cast_release")]
