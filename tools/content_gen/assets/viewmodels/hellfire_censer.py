"""Hellfire Censer viewmodel: the Ashen Covenant's shotgun, a spiked iron thurible full of coals.

The object: a scorched wooden handle ending in a forged iron crook; from the crook's tip a short
chain (three joints, two links each) holds a pierced, spiked burner (its own joint) whose
piercings glow with the coals inside, and a hidden tongue of flame (`flame`) that the burner
belches out through its lid.

How it moves: the hand only moves the handle. The chain and the burner are a pendulum simulated
in view space (gravity along -Y, light links, a heavy burner), so the burner lags every move of
the handle, overshoots and swings back. Each one-shot clip starts from idle's first frame, lets
the simulation run, and is caught at the end: the chain is eased into idle's first frame.
  idle      the burner sways on its chain, three swings per loop (its natural period)
  draw      lifted from below the screen; the burner trails, swings forward and settles
  cast      the wrist cocks, then whips the handle forward: the burner flies out on its chain
            toward the crosshair, belches flame, swings back and is caught
  recharge  one charge: a short sharp jerk on the chain stokes the coals, which flare
  inspect   the censer is raised to eye level and the burner turns slowly on its chain
"""

from __future__ import annotations

import math
from dataclasses import dataclass

import numpy as np

from .. import common as C
from .. import models as M
from .. import modeltex as T
from .. import noise as N
from .. import quat as Q
from ..mesh import Ring
from . import kit as K

NAME = "v_hellfire_censer"
SHOWS = "hellfire censer: a spiked iron thurible swinging on a chain from a hooked handle"
CAST_INTERVAL = 0.75        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 0.5      # one charge; the client repeats the clip once per missing charge
IDLE_SECONDS = 2.0
CAST_SECONDS = 0.75
INSPECT_SECONDS = 3.6

PALETTE = {
    "sleeve": (60, 55, 54),
    "wrap": (66, 46, 34),
    "wood": [(0.0, (18, 13, 11)), (0.45, (38, 25, 18)), (0.8, (64, 40, 26)), (1.0, (92, 58, 34))],
    "wood_cap": (30, 22, 18),
    "metal": (78, 70, 64),
    "crystal": [(0.0, (160, 34, 8)), (0.45, (255, 112, 28)), (0.8, (255, 184, 72)), (1.0, (255, 238, 176))],
    "crystal_edge": (255, 214, 140),
    # The gloves (glove.py). Charred leather, ember trim, iron.
    "glove": (84, 60, 50), "glove_dark": (46, 34, 30), "glove_trim": (148, 46, 20), "glove_metal": (140, 106, 74),
    "glove_gem": (255, 112, 30), "stitch": (190, 122, 72),
}
RECTS = {"censer": (0, 144, 128, 96)}       # the burner's shell: u around, v from the lid down

# ---------------------------------------------------------------------------
# Layout in view space (inches)
# ---------------------------------------------------------------------------

_G = np.asarray(M.VSTAFF_JOINTS[3][2], np.float64)
_D = M.STAFF_DIR
_Y = np.array([0.0, 1.0, 0.0])
_DOWN = -_Y
_FWD = np.array([_D[0], 0.0, _D[2]]) / math.hypot(_D[0], _D[2])     # the grip axis, levelled
_ACROSS = np.cross(_FWD, _Y)                                          # level, square to _FWD
_ROD = 0.2                  # radius of the iron crook
_LINK = 0.45                # pitch of the chain links
_SEGMENT = 2 * _LINK        # two links per chain joint
_DROP = 1.95                # the burner's centre of mass below its joint (the lid's ring)
_CHAIN = ("chain_1", "chain_2", "chain_3", "burner")


def _crook_path() -> list[np.ndarray]:
    """Centre line of the iron crook: out of the handle's ferrule, up, over forward and down.
    Pieces of (length, heading at the end) in the vertical plane of the grip axis; the heading
    is the angle above level."""
    pos = _G + _D * 5.4
    heading = math.degrees(math.asin(_D[1]))
    pts = [pos]
    for length, end in ((0.4, heading), (0.9, 84.0), (1.7, 84.0), (2.0, -90.0), (0.15, -90.0)):
        steps = max(1, round(length / 0.32))
        start = heading
        for i in range(1, steps + 1):
            heading = start + (end - start) * i / steps
            mid = math.radians(start + (end - start) * (i - 0.5) / steps)
            pos = pos + (_FWD * math.cos(mid) + _Y * math.sin(mid)) * (length / steps)
            pts.append(pos)
    return pts


_CROOK = _crook_path()
_EYE = _CROOK[-1] + _DOWN * 0.22                       # the eye the chain hangs from
_HANG = _EYE + _DOWN * 0.2                              # chain_1: the first link's top
JOINTS = [
    ("chain_1", "staff", tuple(_HANG)),
    ("chain_2", "chain_1", tuple(_HANG + _DOWN * _SEGMENT)),
    ("chain_3", "chain_2", tuple(_HANG + _DOWN * 2 * _SEGMENT)),
    ("burner", "chain_3", tuple(_HANG + _DOWN * 3 * _SEGMENT)),
    ("flame", "burner", tuple(_HANG + _DOWN * (3 * _SEGMENT + 2.0))),
]
_TOP = _HANG + _DOWN * 3 * _SEGMENT                     # the burner's joint
_LENGTHS = (_SEGMENT, _SEGMENT, _SEGMENT, _DROP)

# The burner's lathe profile: (depth below its joint, radius), from the lid's knob to the foot.
_SHELL = ((0.18, 0.08), (0.3, 0.26), (0.5, 0.3), (0.62, 0.5), (0.85, 0.95), (1.15, 1.32), (1.45, 1.56),
          (1.52, 1.74), (1.72, 1.74), (1.8, 1.6), (2.3, 1.58), (2.8, 1.3), (3.2, 0.8), (3.35, 0.5),
          (3.45, 0.62), (3.62, 0.6), (3.68, 0.2))
_SHELL_DEPTH = _SHELL[-1][0]


# ===========================================================================
# Mesh
# ===========================================================================

def _sweep(mb, pts, radius, sides, rect, jw, closed=False, phase=0.0):
    """A round tube along a polyline (rings follow the curve; closed: a loop such as a link)."""
    pts = [np.asarray(p, np.float64) for p in pts]
    n = len(pts)
    tangents = []
    for i in range(n):
        a = pts[i - 1] if (closed or i > 0) else pts[i]
        b = pts[(i + 1) % n] if (closed or i < n - 1) else pts[i]
        tangents.append((b - a) / np.linalg.norm(b - a))
    normal = np.cross(tangents[0], _Y if abs(tangents[0][1]) < 0.9 else _FWD)
    positions, uvs, rows = [], [], n + (1 if closed else 0)
    for i in range(rows):
        t = tangents[i % n]
        normal = normal - t * float(normal @ t)
        normal /= np.linalg.norm(normal)
        binormal = np.cross(normal, t)
        for j in range(sides + 1):
            th = phase + 2.0 * math.pi * j / sides
            positions.append(pts[i % n] + (-normal * math.cos(th) + binormal * math.sin(th)) * radius)
            uvs.append(mb._uv(rect, j / sides, i / (rows - 1)))
    tris = []
    for i in range(rows - 1):
        for j in range(sides):
            a = i * (sides + 1) + j
            d = a + sides + 1
            tris += [(a, a + 1, d), (a + 1, d + 1, d)]
    mb.triangles(positions, uvs, tris, [jw] * len(positions), smooth_angle=70.0)


def _ring(mb, centre, axis_a, axis_b, a, b, wire, jw, samples=6):
    """An oval iron ring in the plane of axis_a (half length a) and axis_b (half width b)."""
    angles = [2 * math.pi * k / samples for k in range(samples)]
    pts = [centre + axis_a * (a * math.cos(ang)) + axis_b * (b * math.sin(ang)) for ang in angles]
    _sweep(mb, pts, wire, 4, "metal", jw, closed=True, phase=math.pi / 4)


def _build_handle(mb, rig):
    """Leather grip on a scorched wooden handle, iron butt cap and ferrule, the crook and its eye."""
    staff = rig.j("staff")
    up = rig.up
    M._grip(mb, rig.G, _D, staff)
    M._along(mb, rig.G, _D, up, [(-4.4, 0.36, 0.36), (-4.2, 0.5, 0.5), (-3.2, 0.54, 0.54), (4.6, 0.46, 0.46)],
             10, "wood", staff, cap_start="cap_wood")
    for a0, a1 in ((-4.6, -4.0), (4.4, 5.6)):                    # iron butt cap and ferrule
        M._along(mb, rig.G, _D, up, [(a0, 0.44, 0.44), (a0 + 0.12, 0.56, 0.56), (a1 - 0.12, 0.56, 0.56),
                                     (a1, 0.36, 0.36)], 10, "metal", staff,
                 cap_start="cap_metal" if a0 < 0 else None, cap_end=None if a0 < 0 else "cap_metal")
    _sweep(mb, _CROOK, _ROD, 6, "metal", rig.skin("staff"))
    _ring(mb, _EYE, _Y, _FWD, 0.24, 0.2, 0.07, rig.skin("staff"))


def _build_chain(mb, rig):
    """Two interlocking links per chain joint, in alternating planes."""
    for k, name in enumerate(_CHAIN[:3]):
        top = rig.pos(name)
        for m in range(2):
            plane = _FWD if (2 * k + m) % 2 else _ACROSS
            _ring(mb, top + _DOWN * (_LINK * (m + 0.5)), _Y, plane, 0.36, 0.17, 0.065, rig.skin(name))


def _build_burner(mb, rig):
    """The pierced shell on its lid ring, eight spikes round the rim, four on the lid, one below."""
    burner = rig.j("burner")
    _ring(mb, _TOP + _DOWN * 0.02, _Y, _FWD, 0.2, 0.17, 0.07, rig.skin("burner"))
    rings = [Ring(tuple(_TOP + _DOWN * h), r, r, h / _SHELL_DEPTH, burner) for h, r in _SHELL]
    mb.tube(rings, 12, _DOWN, _FWD, "censer", cap_end="cap_metal", smooth_angle=48.0, phase=math.pi / 12)
    for k in range(8):
        ang = 2 * math.pi * (k + 0.5) / 8
        radial = _FWD * math.cos(ang) + _ACROSS * math.sin(ang)
        base = _TOP + _DOWN * 1.62 + radial * 1.6
        _spike(mb, base, radial * 0.95 + _DOWN * 0.12, 0.17, burner)
    for k in range(4):
        ang = 2 * math.pi * k / 4
        radial = _FWD * math.cos(ang) + _ACROSS * math.sin(ang)
        _spike(mb, _TOP + _DOWN * 0.95 + radial * 0.92, radial * 0.42 + _Y * 0.36, 0.12, burner)
    _spike(mb, _TOP + _DOWN * 3.6, _DOWN * 0.8, 0.2, burner)


def _spike(mb, base, reach, radius, joint):
    """A four-sided iron spike from base along reach."""
    rings = [Ring(tuple(base), radius, radius, 0.0, joint), Ring(tuple(base + reach), 0.015, 0.015, 1.0, joint)]
    mb.tube(rings, 4, reach, _Y if abs(reach[1]) < 0.9 * np.linalg.norm(reach) else _FWD, "metal",
            smooth_angle=30.0, phase=math.pi / 4)


def _build_flame(mb, rig):
    """Three crossed tongues of fire, hidden inside the burner until a clip moves `flame` up."""
    centre = rig.pos("flame")
    for k in range(3):
        ang = math.pi * k / 3
        side = _FWD * math.cos(ang) + _ACROSS * math.sin(ang)
        pts = [centre + _DOWN * 0.6, centre + side * 0.62 + _Y * 0.2, centre + _Y * 1.6,
               centre - side * 0.62 + _Y * 0.2]
        uvs = [mb._uv("crystal", 0.5, 1.0), mb._uv("crystal", 0.0, 0.5), mb._uv("crystal", 0.5, 0.05),
               mb._uv("crystal", 1.0, 0.5)]
        jw = [rig.skin("flame")] * 4
        mb.triangles(pts, uvs, [(0, 1, 2), (0, 2, 3)], jw, smooth_angle=1.0)
        mb.triangles(pts, uvs, [(0, 2, 1), (0, 3, 2)], jw, smooth_angle=1.0)


def build(mb, rig):
    """The censer; the focus tip (where the pellets leave) is the burner's bind centre."""
    _build_handle(mb, rig)
    _build_chain(mb, rig)
    _build_burner(mb, rig)
    _build_flame(mb, rig)
    return _TOP + _DOWN * _DROP - rig.G


# ===========================================================================
# Texture
# ===========================================================================

_IRON = (66, 60, 56)
_EMBER = [(0.0, (120, 26, 8)), (0.35, (220, 74, 16)), (0.7, (255, 140, 40)), (1.0, (255, 224, 150))]


def _piercings(u, v):
    """Glow (0..1, brightest in the middle of a hole) of the burner's pierced holes: two rows of
    round holes in the lid, staggered, a row of tall arched slots round the bowl and, below them
    on the side that faces the player at rest, one flame-shaped cut (it shows the burner turn)."""
    depth = v * _SHELL_DEPTH                     # the shell's v runs with the depth below its joint
    glow = np.zeros_like(u)
    for row, stagger in ((0.92, 0.0), (1.25, 0.5)):
        du = ((u * 12 + stagger) % 1.0 - 0.5) * 0.75
        r = np.sqrt(du ** 2 + (depth - row) ** 2) / 0.13
        glow = np.maximum(glow, np.clip(1.0 - r, 0.0, 1.0))
    du = ((u * 12) % 1.0 - 0.5) * 0.83 / 0.12
    dv = (depth - 2.16) / 0.3
    arch = np.where(dv < -0.6, np.sqrt(du ** 2 + ((dv + 0.6) / 0.4) ** 2), np.maximum(np.abs(du), np.abs(dv)))
    glow = np.maximum(glow, np.clip(1.0 - arch, 0.0, 1.0))
    x = ((u + 1.0 / 24.0 + 0.5) % 1.0 - 0.5) * 8.2                # inches round the bowl from the front
    y = depth - 2.72
    width = np.where(y > -0.02, np.sqrt(np.clip(0.04 - (y - 0.02) ** 2, 0.0, None)), 0.2 * (y + 0.4) / 0.38)
    flame = np.clip(1.0 - np.abs(x) / np.maximum(width, 1e-3), 0.0, 1.0) * (y > -0.4) * (y < 0.22)
    glow = np.maximum(glow, flame)
    return C.smoothstep(0.0, 0.5, glow) * (0.6 + 0.4 * glow)


def paint(atlas, rng):
    """The burner's shell: sooty blackened iron, a worn rim band with rivets, and the coals'
    glow through the piercings (self-illuminated)."""
    u, v = K.uv(atlas, "censer")
    h, w = u.shape
    depth = v * _SHELL_DEPTH
    iron = T._metal(rng, h, w, _IRON)
    soot = C.smoothstep(0.45, 0.75, N.fbm(rng, h, w, 6, 4)) * 0.5 + 0.25 * C.smoothstep(2.8, 3.6, depth)
    iron *= (1.0 - soot)[..., None]
    band = ((depth > 1.5) & (depth < 1.76)).astype(np.float32)
    rivet = (np.sqrt((((u * 24) % 1.0 - 0.5) * 0.45) ** 2 + (depth - 1.63) ** 2) < 0.05).astype(np.float32)
    iron = C.lerp(iron, iron * 1.45 + 0.03, (0.8 * band + 0.6 * rivet)[..., None])
    hole = _piercings(u, v)
    heat = np.clip(N.blur_wrap(hole, 6.0) * 2.5, 0.0, 1.0)            # the iron round a hole is hot
    iron = C.lerp(iron, C.rgb((130, 52, 20)), (0.35 * heat)[..., None])
    layer = C.lerp(iron, C.ramp(hole, _EMBER), C.smoothstep(0.02, 0.2, hole)[..., None])
    atlas.put("censer", layer, spec=0.3)
    masks = atlas.masks("censer")
    masks[..., 0] = 0.3 * (1.0 - C.smoothstep(0.02, 0.2, hole))
    masks[..., 1] = np.maximum(C.smoothstep(0.02, 0.25, hole), 0.25 * heat)


# ===========================================================================
# The chain: a pendulum simulated in view space
# ===========================================================================

_GRAVITY = 600.0            # in/s^2: a heavier, snappier swing than real gravity's 386
_STEP = 1.0 / 480.0
_INV_MASS = (0.0, 3.0, 3.0, 2.0, 1.0)   # hook (driven), the links, the lid's ring, the burner
_STIFF = (0.0, 0.35, 0.35, 0.12)       # how hard a joint straightens its chain (per iteration)
_BURNER_CLEAR = 2.35                   # the burner's radius and the handle's


@dataclass(frozen=True)
class Swing:
    """How a one-shot clip drives the chain: the hand's motion, the burner's twist about its
    chain (degrees) and the damping (1/s) over time, how far the flame rises out of the lid
    (inches) and how long the catch into idle takes."""
    hand: object
    twist: object
    damping: object
    flame: object
    catch: float
    hanging: bool = False   # starts with the chain hanging still (draw) rather than idle's frame 0


def _fk(rig, rot, move):
    local = rig.sk.local
    trans = {name: local[rig.j(name)] + np.asarray(off, np.float64) for name, off in move.items()}
    return rig.sk.fk(rot, trans)


def _points(rig, pose):
    """The chain's points of a pose: the hook, the three joints below it, the burner's centre."""
    wr, wp = _fk(rig, *pose)
    pts = [wp[rig.j(name)] for name in _CHAIN]
    pts.append(pts[-1] + Q.rotate(wr[rig.j("burner")], _DOWN * _DROP))
    return np.array(pts)


def _start(rig, swing: Swing, dur: float):
    """Positions now and one step ago: idle's frame 0, or the chain hanging still (draw)."""
    if not swing.hanging:
        return (_points(rig, idle(rig, 0.0, IDLE_SECONDS)),
                _points(rig, idle(rig, IDLE_SECONDS - _STEP, IDLE_SECONDS)))
    hook = _points(rig, swing.hand(rig, 0.0, dur))[0]
    x = hook + _DOWN[None, :] * np.concatenate([[0.0], np.cumsum(_LENGTHS)])[:, None]
    return x, x.copy()


def _constrain(x, w):
    """A chain only pulls: its links may bunch up but not stretch; the burner is rigid. Each
    joint also straightens the chain a little."""
    for _ in range(6):
        for k, length in enumerate(_LENGTHS):
            delta = x[k + 1] - x[k]
            dist = float(np.linalg.norm(delta))
            if dist < length and k < 3:
                continue
            share = (dist - length) / (dist * (w[k] + w[k + 1]))
            x[k] += delta * share * w[k]
            x[k + 1] -= delta * share * w[k + 1]
        for k in range(1, 4):
            target = x[k - 1] + (x[k + 1] - x[k - 1]) * (_LENGTHS[k - 1] / (_LENGTHS[k - 1] + _LENGTHS[k]))
            x[k] += (target - x[k]) * _STIFF[k]


def _shaft(rig, pose):
    """The handle's axis in view space, butt to ferrule: the burner knocks against it."""
    wr, wp = _fk(rig, *pose)
    grip, turn = wp[rig.j("staff")], wr[rig.j("staff")]
    return grip + Q.rotate(turn, -_D * 4.4), grip + Q.rotate(turn, _D * 5.6)


def _keep_off(x, shaft):
    """Pushes the burner (and the ring on its lid) out of the handle."""
    a, b = shaft
    for k, clear in ((3, 0.75), (4, _BURNER_CLEAR)):
        u = min(1.0, max(0.0, float((x[k] - a) @ (b - a)) / float((b - a) @ (b - a))))
        off = x[k] - (a + (b - a) * u)
        dist = float(np.linalg.norm(off))
        if dist < clear:
            x[k] += off * (clear / dist - 1.0)


def _simulate(rig, swing: Swing, dur: float) -> np.ndarray:
    """Positions of the chain's points at every step: verlet integration under gravity, the
    hook following the hand, the burner kept off the handle."""
    x, prev = _start(rig, swing, dur)
    w = np.array(_INV_MASS)
    out = [x.copy()]
    for i in range(1, math.ceil(dur / _STEP) + 1):
        t = min(dur, i * _STEP)
        hand = swing.hand(rig, t, dur)
        nxt = x + (x - prev) * math.exp(-swing.damping(t, dur) * _STEP) + _DOWN * (_GRAVITY * _STEP * _STEP)
        nxt[0] = _points(rig, hand)[0]
        _constrain(nxt, w)
        _keep_off(nxt, _shaft(rig, hand))
        prev, x = x, nxt
        out.append(x.copy())
    return np.array(out)


_RUNS: dict = {}            # (clip, seconds) -> simulated points: a clip is sampled many times


def _run(rig, name, swing, dur):
    if (name, dur) not in _RUNS:
        _RUNS[(name, dur)] = _simulate(rig, swing, dur)
    return _RUNS[(name, dur)]


def _directions(pts):
    seg = pts[1:] - pts[:-1]
    return seg / np.linalg.norm(seg, axis=1)[:, None]


def _with_chain(rig, hand, dirs, twist, flame=0.0):
    """The hand's pose plus the chain's joints turned so each segment points along dirs (view
    space); the burner also turns about its chain by twist degrees (spread up the chain)."""
    rot, move = hand
    wr, _ = _fk(rig, rot, move)
    parent = wr[rig.j("staff")]
    rot, move = dict(rot), dict(move)
    for k, name in enumerate(_CHAIN):
        world = Q.mul(Q.between(_DOWN, dirs[k]), Q.axis_angle(_DOWN, twist * (k + 1) / len(_CHAIN)))
        rot[name] = Q.mul(Q.conj(parent), world)
        parent = world
    if flame:
        move["flame"] = (0.0, flame, 0.0)
    return rot, move


def _one_shot(rig, name, swing, t, dur):
    """A one-shot clip: the hand's keys, the simulated chain, the catch into idle's frame 0."""
    run = _run(rig, name, swing, dur)
    f = min(t / _STEP, len(run) - 1.0)
    i = min(int(f), len(run) - 2)
    dirs = _directions(run[i] + (run[i + 1] - run[i]) * (f - i))
    twist = swing.twist(t, dur)
    s = K.smooth((t - (dur - swing.catch)) / swing.catch)
    if s > 0.0:
        dirs = dirs + (_idle_dirs(0.0, IDLE_SECONDS) - dirs) * s
        dirs /= np.linalg.norm(dirs, axis=1)[:, None]
        home = _idle_twist(0.0, IDLE_SECONDS)
        home += 360.0 * round((twist - home) / 360.0)          # a whole turn ends where it began
        twist += (home - twist) * s
    return _with_chain(rig, swing.hand(rig, t, dur), dirs, twist, swing.flame(t, dur))


# ===========================================================================
# Clips
# ===========================================================================

_BASE = K.pose({"hand_r": Q.rx(-3.0)}, {"root": (0.0, 0.5, 0.0)})     # the censer held a little higher


def _held(rot=None, move=None):
    """A key of the hand, relative to the way the censer is held."""
    return K.add(_BASE, K.pose(rot, move))


def _idle_hand(t, dur):
    return K.add(_BASE, K.breathe(t, dur, lift=0.08, pitch=0.5, yaw=0.3))


def _idle_dirs(t, dur):
    """The chain swinging gently at its natural period (four swings per loop), each joint a
    little behind the one above it; frame 0 is the end of a swing (the chain is still)."""
    w = 2 * math.pi * 4 * t / dur
    dirs = []
    for k in range(len(_CHAIN)):
        fore = 3.2 * math.cos(w - 0.12 * k)
        side = 1.6 * math.cos(w - 0.12 * k + 0.25)
        dirs.append(Q.rotate(Q.chain(Q.rz(side), Q.rx(fore)), _DOWN))
    return np.array(dirs)


def _idle_twist(t, dur):
    return 7.0 * math.sin(2 * math.pi * t / dur)


def idle(rig, t, dur):
    return _with_chain(rig, _idle_hand(t, dur), _idle_dirs(t, dur), _idle_twist(t, dur))


def _home(rig):
    return _idle_hand(0.0, IDLE_SECONDS)


def _none(t, dur):
    return 0.0


def _belch(t, start, end, height):
    """The flame's rise out of the lid: up fast at start, sinking back in by end."""
    if not start < t < end:
        return 0.0
    return height * min(K.ease_out((t - start) / 0.05), 1.0 - K.ease_in((t - start - 0.05) / (end - start - 0.05)))


# ---- draw: lifted from below, the burner trailing

def _draw_hand(rig, t, dur):
    rise = _held({"root": Q.chain(Q.rx(-1.5), Q.rz(1.5)), "hand_r": Q.rx(-3.0)}, {"root": (0.2, 0.35, 0.3)})
    low = K.pose({"root": Q.chain(Q.rx(18.0), Q.rz(-8.0)), "hand_r": Q.rx(8.0)}, {"root": (-1.0, -5.0, -2.0)})
    return K.keyframed([(0.0, low), (0.32, rise), (dur, _home(rig))], t)


_DRAW = Swing(_draw_hand, lambda t, dur: 40.0 * (1.0 - K.smooth(t / dur)), lambda t, dur: 3.5, _none, 0.2,
              hanging=True)


def draw(rig, t, dur):
    return _one_shot(rig, "draw", _DRAW, t, dur)


# ---- cast: cock, whip, the burner flies out and belches, swings back, is caught

def _cast_hand(rig, t, dur):
    cock = _held({"root": Q.rx(-0.6), "arm_r": Q.rx(-1.0), "hand_r": Q.rx(-4.0)}, {"root": (0.0, 0.1, -0.3)})
    whip = _held({"root": Q.rx(1.0), "arm_r": Q.rx(1.5), "hand_r": Q.chain(Q.rx(5.0), Q.ry(2.0))},
                 {"root": (0.25, -0.2, 1.0)})
    recoil = _held({"root": Q.rx(-0.5), "hand_r": Q.rx(1.0)}, {"root": (0.05, 0.05, 0.2)})
    return K.keyframed([(0.0, _home(rig)), (0.035, cock), (0.085, whip, K.ease_in), (0.2, recoil, K.ease_out),
                        (dur, _home(rig))], t)


_CAST = Swing(_cast_hand, _none, lambda t, dur: 1.5 + 6.0 * K.smooth((t - 0.26) / 0.22),
              lambda t, dur: _belch(t, 0.07, 0.42, 2.4), 0.24)


def cast(rig, t, dur):
    return _one_shot(rig, "cast", _CAST, t, dur)


# ---- recharge: one sharp jerk on the chain; the coals flare

def _recharge_hand(rig, t, dur):
    dip = _held({"root": Q.rx(0.6), "hand_r": Q.rx(4.0)}, {"root": (0.0, -0.25, 0.0)})
    jerk = _held({"root": Q.rx(-1.0), "arm_r": Q.rz(-1.5), "hand_r": Q.rx(-6.0)}, {"root": (0.2, 0.5, 0.1)})
    return K.keyframed([(0.0, _home(rig)), (0.07, dip), (0.13, jerk, K.ease_in), (0.3, _home(rig)),
                        (dur, _home(rig))], t)


_RECHARGE = Swing(_recharge_hand, _none, lambda t, dur: 3.0, lambda t, dur: _belch(t, 0.13, 0.42, 1.6), 0.2)


def recharge(rig, t, dur):
    return _one_shot(rig, "recharge", _RECHARGE, t, dur)


# ---- inspect: raised to eye level, the burner turns on its chain

def _inspect_hand(rig, t, dur):
    show = _held({"root": Q.ry(3.0), "arm_r": Q.rx(-9.0), "hand_r": Q.chain(Q.rx(-5.0), Q.rz(-8.0))},
                 {"root": (1.3, 0.2, -0.3)})
    look = _held({"root": Q.ry(1.5), "arm_r": Q.rx(-10.0), "hand_r": Q.chain(Q.rx(-6.0), Q.rz(-14.0))},
                 {"root": (1.1, 0.3, -0.4)})
    return K.keyframed([(0.0, _home(rig)), (0.6, show), (dur - 0.9, look), (dur, _home(rig))], t)


_INSPECT = Swing(_inspect_hand, lambda t, dur: 360.0 * K.smooth((t - 0.4) / (dur - 1.0)), lambda t, dur: 1.5,
                 _none, 0.3)


def inspect(rig, t, dur):
    return _one_shot(rig, "inspect", _INSPECT, t, dur)


ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", CAST_SECONDS, False, cast),
    ("recharge", RECHARGE_SECONDS, False, recharge),
    ("inspect", INSPECT_SECONDS, False, inspect),
]
EVENTS = [("cast", 3, "cast_release")]
