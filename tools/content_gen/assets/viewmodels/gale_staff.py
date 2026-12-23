"""Gale Staff viewmodel: the Lantern Wardens' wind shotgun (a cone of nine gusts, six charges).

The object: a light staff of white wood with brass fittings. Its head is an open brass hoop on
three struts; inside it a turbine of six feather vanes round a teal crystal hub turns on its own
joint (`rotor`). Three silk ribbons are tied to a brass collar under the head, each a chain of
three joints.

How it moves: the clips key the arm and the staff. The rotor's angle comes from a speed curve (a
lazy idle turn plus kicks) that lands on a multiple of the vanes' 60 degree symmetry, so every
clip hands over to idle without a jump. The ribbons follow a small deterministic spring
simulation driven by the keyed motion (and by a gust in the cast and the inspect), and fade back
to their idle drape at the end of every one-shot clip.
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

NAME = "v_gale_staff"
SHOWS = "gale staff: a white wood staff with a brass hoop, a spinning feather turbine and three ribbons"
CAST_INTERVAL = 0.75        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 0.55     # one charge; the client repeats the clip once per missing charge
IDLE_SECONDS = 4.0
CAST_SECONDS = 0.75
INSPECT_SECONDS = 4.2

PALETTE = {
    "wrap": (52, 98, 94),
    "wood": [(0.0, (150, 140, 122)), (0.4, (198, 190, 172)), (0.75, (224, 218, 202)), (1.0, (242, 238, 226))],
    "wood_cap": (196, 186, 166),
    "metal": (182, 146, 74),
    "crystal": [(0.0, (40, 118, 112)), (0.5, (120, 208, 196)), (0.8, (190, 240, 230)), (1.0, (240, 255, 250))],
    "crystal_edge": (225, 255, 248),
    # The gloves (glove.py). Pale tan leather, teal trim, brass.
    "sleeve": (58, 88, 86), "glove": (172, 142, 102), "glove_dark": (108, 84, 60), "glove_trim": (36, 128, 118),
    "glove_metal": (190, 152, 80), "glove_gem": (120, 240, 216), "stitch": (234, 214, 172),
}
RECTS = {
    "vane": (0, 144, 64, 64),
    "ribbon_teal": (64, 144, 32, 112),
    "ribbon_white": (96, 144, 32, 112),
}

# Geometry along the grip axis, inches from the grip point.
TIE_AT = 8.9                # brass collar the ribbons are tied to
ROTOR_AT = 12.4             # turbine and hoop plane
HOOP_R = 2.2
VANE_STEP = 60.0            # six vanes: the rotor looks the same every 60 degrees
IDLE_SPIN = 45.0            # degrees per second of the lazy idle turn

# Ribbons: name, angle round the shaft, length, width, rect, hanging direction (view space), drift phase.
RIBBONS = (
    ("rib_a", -95.0, 7.4, 0.8, "ribbon_teal", (0.34, -1.0, -0.22), 0.0),
    ("rib_b", -40.0, 6.0, 0.66, "ribbon_white", (0.04, -1.0, -0.34), 0.37),
    ("rib_c", 20.0, 6.8, 0.74, "ribbon_teal", (-0.3, -1.0, -0.14), 0.71),
)
SEGMENTS = 3
SIM_RATE = 240              # simulation steps per second (8 per exported frame)
SPRING = 95.0               # angular pull toward the drape, 1/s^2 (a swing of about 1.5 Hz)
DRAG = 16.0                 # air drag, 1/s: pulls a point's velocity toward the wind's
WIND = np.array([0.1, 0.75, 1.0]) / np.linalg.norm([0.1, 0.75, 1.0])   # down-range and up, lifting the ribbons
MAX_BEND = 40.0             # degrees a ribbon may bend at a knee
FADE = 0.2                  # seconds over which the simulated ribbons settle onto the idle drape

_STAFF = {name: np.array(p, np.float64) for name, _, p in M.VSTAFF_JOINTS}["staff"]
_UP, _SIDE = M._perp_basis(M.STAFF_DIR, np.array([0.0, 1.0, 0.0]))


def _radial(degrees: float) -> np.ndarray:
    a = math.radians(degrees)
    return _UP * math.cos(a) + _SIDE * math.sin(a)


def _hang(spec) -> np.ndarray:
    v = np.asarray(spec[5], np.float64)
    return v / np.linalg.norm(v)


def _bind_points(spec) -> list:
    """Tie point and the joints of a ribbon hanging straight in its bind drape."""
    tie = _STAFF + M.STAFF_DIR * TIE_AT + _radial(spec[1]) * 0.72
    seg = spec[2] / SEGMENTS
    return [tie + _hang(spec) * seg * i for i in range(SEGMENTS + 1)]


def _joint_names(spec) -> list:
    return [f"{spec[0]}_{i}" for i in range(SEGMENTS)]


def _ribbon_joints() -> list:
    out = []
    for spec in RIBBONS:
        names, pts = _joint_names(spec), _bind_points(spec)
        for i, name in enumerate(names):
            out.append((name, names[i - 1] if i else "staff", tuple(pts[i])))
    return out


JOINTS = [("rotor", "staff", tuple(_STAFF + M.STAFF_DIR * ROTOR_AT))] + _ribbon_joints()


# ===========================================================================
# Mesh
# ===========================================================================

def build(mb, rig):
    """White wood shaft, brass fittings, hoop head with the turbine, three ribbons."""
    joint = rig.j("staff")
    G, d = rig.G, rig.d
    M._grip(mb, G, d, joint)
    M._along(mb, G, d, rig.up, [(-22.0, 0.6, 0.6), (-3.0, 0.6, 0.6), (3.0, 0.57, 0.57), (9.8, 0.46, 0.46)], 12,
             "wood", joint, cap_start="cap_wood")
    for at, r in ((3.2, 0.66), (TIE_AT, 0.74)):
        M._along(mb, G, d, rig.up, [(at - 0.32, 0.5, 0.5), (at - 0.2, r, r), (at + 0.2, r, r), (at + 0.32, 0.5, 0.5)],
                 12, "metal", joint)
    M._along(mb, G, d, rig.up, [(9.6, 0.5, 0.5), (10.1, 0.42, 0.42), (ROTOR_AT - 0.5, 0.2, 0.2)], 8, "metal",
             joint, cap_end="cap_metal")
    _hoop(mb, rig, joint)
    _rotor(mb, rig)
    for spec in RIBBONS:
        _ribbon(mb, rig, spec)
    return d * (ROTOR_AT + 0.8)


def _hoop(mb, rig, joint):
    """An open brass ring in the rotor plane (a closed lathe profile) and its three struts."""
    G, d = rig.G, rig.d
    prof = [(-0.2, HOOP_R - 0.24), (-0.26, HOOP_R - 0.08), (-0.18, HOOP_R + 0.04), (0.18, HOOP_R + 0.04),
            (0.26, HOOP_R - 0.08), (0.2, HOOP_R - 0.24), (-0.2, HOOP_R - 0.24)]
    centre = G + d * ROTOR_AT
    rings = [Ring(tuple(centre + d * a), r, r, i / (len(prof) - 1), joint) for i, (a, r) in enumerate(prof)]
    mb.tube(rings, 20, d, rig.up, "metal", smooth_angle=50)
    for ang in (60.0, 180.0, 300.0):
        e = _radial(ang)
        pts = [G + d * 9.9 + e * 0.42, G + d * 11.0 + e * 1.5, G + d * (ROTOR_AT - 0.2) + e * (HOOP_R - 0.1)]
        M._through(mb, pts, 0.1, d, "metal", joint, sides=5)


def _rotor(mb, rig):
    """Hub, crystal spindle and six pitched feather vanes, all on the rotor joint."""
    joint = rig.j("rotor")
    centre = rig.pos("rotor")
    d = rig.d
    M._along(mb, centre, d, rig.up, [(-0.4, 0.22, 0.22), (-0.28, 0.4, 0.4), (0.12, 0.4, 0.4), (0.22, 0.26, 0.26)],
             8, "metal", joint, cap_start="cap_metal")
    M._crystal(mb, centre + d * 0.75, d, 0.3, joint)
    for k in range(6):
        _vane(mb, rig, centre, VANE_STEP * k + 15.0, joint)


def _vane(mb, rig, centre, angle, joint):
    """One feather blade from the hub to the hoop, pitched 35 degrees like a fan blade."""
    e = _radial(angle)
    t = np.cross(rig.d, e)
    pitch = math.radians(35.0)
    w = t * math.cos(pitch) + rig.d * math.sin(pitch)
    jw = (joint, joint, 1.0)
    prof = ((0.3, 0.05, 0.08), (0.7, 0.13, 0.24), (1.2, 0.17, 0.34), (1.65, 0.14, 0.28), (2.0, 0.02, 0.03))
    rows = []
    for i, (r, lead, trail) in enumerate(prof):
        p = centre + e * r - t * 0.06 * (r - 0.3) ** 2         # the tip sweeps back a little
        rows.append((i / (len(prof) - 1), [(p - w * lead, jw), (p, jw), (p + w * trail, jw)]))
    mb.sheet(rows, "vane", back_rect="vane")


def _ribbon(mb, rig, spec):
    """A silk ribbon with a swallowtail end: two rows per segment, the joints blended at each knee."""
    _, _, length, width, rect, _, _ = spec
    names, pts = _joint_names(spec), _bind_points(spec)
    hang = _hang(spec)
    across = np.cross(hang, -pts[0])
    across /= np.linalg.norm(across)
    rows = []
    n = 2 * SEGMENTS
    for r in range(n + 1):
        s = r / n
        i = min(r // 2, SEGMENTS - 1)
        jw = rig.skin(names[i - 1], names[i], 0.5) if r % 2 == 0 and 0 < r < n else rig.skin(names[i])
        p = pts[0] + hang * length * s
        half = 0.5 * width * (0.85 + 0.15 * s)
        notch = -hang * 0.7 if r == n else 0.0
        rows.append((s, [(p + across * half, jw), (p + notch, jw), (p - across * half, jw)]))
    mb.sheet(rows, rect, back_rect=rect)


# ===========================================================================
# Atlas
# ===========================================================================

def paint(atlas, rng):
    """Feather vanes (ivory with teal tips) and the two silks."""
    u, v = K.uv(atlas, "vane")
    h, w = u.shape
    barbs = 0.5 + 0.5 * np.sin((np.abs(u - 0.5) * 2.0 - v * 0.6) * 70.0)
    feather = C.rgb((238, 240, 232)) * (0.86 + 0.1 * barbs + 0.06 * N.fbm(rng, h, w, 4, 3))[..., None]
    feather = C.lerp(feather, C.rgb((110, 200, 190)), C.smoothstep(0.62, 0.9, v)[..., None])
    feather = C.lerp(feather, C.rgb((176, 150, 100)), (np.abs(u - 0.5) < 0.03).astype(np.float32)[..., None])
    atlas.put("vane", feather, spec=0.06)
    atlas.masks("vane")[..., 1] = 0.25 * C.smoothstep(0.7, 0.95, v)
    for name, base, stripe in (("ribbon_teal", (120, 206, 194), (204, 166, 84)),
                               ("ribbon_white", (236, 238, 230), (96, 186, 176))):
        u, v = K.uv(atlas, name)
        h, w = u.shape
        silk = C.rgb(base) * (0.84 + 0.2 * N.fbm(rng, h, w, 3, 3, aspect=0.25))[..., None]
        edge = ((np.abs(u - 0.5) > 0.32) & (np.abs(u - 0.5) < 0.42)).astype(np.float32)
        silk = C.lerp(silk, C.rgb(stripe), edge[..., None])
        atlas.put(name, silk, spec=0.12)


# ===========================================================================
# Rotor and ribbons
# ===========================================================================

def _gamma(t: float, rise: float) -> float:
    """Integral from 0 to t of a kick of speed (u / rise) * e^(1 - u / rise): peak 1 at u = rise."""
    if t <= 0.0:
        return 0.0
    x = t / rise
    return rise * math.e * (1.0 - (1.0 + x) * math.exp(-x))


def _rotor_angle(t: float, dur: float, kicks) -> float:
    """The idle turn plus kicks [(start, rise, peak degrees per second)], scaled a little so the
    clip ends on a multiple of the vane symmetry (idle starts at angle 0)."""
    def raw(x):
        return sum(peak * _gamma(x - start, rise) for start, rise, peak in kicks)
    base = IDLE_SPIN * dur
    target = VANE_STEP * round((base + raw(dur)) / VANE_STEP)
    return IDLE_SPIN * t + raw(t) * (target - base) / raw(dur)


def _drift(spec, i: int, t: float) -> np.ndarray:
    """The idle drape's slow sway of segment i (periods divide IDLE_SECONDS)."""
    ph, amp = spec[6] + 0.15 * i, 0.07 * (1.0 + 0.8 * i)
    return np.array([amp * K.wave(t, 2.0, ph), 0.0, 0.6 * amp * K.wave(t, 4.0, ph + 0.3)])


def _flutter(spec, i: int, t: float) -> float:
    """Idle roll of segment i about its length, degrees."""
    return 7.0 * (i + 1) / SEGMENTS * K.wave(t, 1.0, spec[6] + 0.25 * i)


def _drape(t: float) -> list:
    """Segment directions of every ribbon in the idle drape at idle time t."""
    out = []
    for spec in RIBBONS:
        dirs = [_hang(spec) + _drift(spec, i, t) for i in range(SEGMENTS)]
        out.append([v / np.linalg.norm(v) for v in dirs])
    return out


def _lay_ribbons(rig, rot, wr, dirs, rolls):
    """Local rotations that lay each ribbon segment along its view-space direction."""
    for spec, sdirs, srolls in zip(RIBBONS, dirs, rolls):
        parent = wr[rig.j("staff")]
        bind = _hang(spec)
        for name, v, roll in zip(_joint_names(spec), sdirs, srolls):
            world = Q.chain(Q.axis_angle(v, roll), Q.between(bind, v))
            rot[name] = Q.mul(Q.conj(parent), world)
            parent = world


def _tie_points(rig, wr, wp) -> list:
    staff = rig.j("staff")
    return [wp[staff] + Q.rotate(wr[staff], _bind_points(spec)[0] - rig.G) for spec in RIBBONS]


def _simulate(rig, base, dur, gust, swirl):
    """Ribbon points [step][ribbon][point] and the speed of each ribbon's end: Verlet chains pulled
    toward the drape, their ties carried by the keyed motion, in air that blows along WIND at
    gust(t) in/s and turns round the staff at swirl(t) degrees per second."""
    dt = 1.0 / SIM_RATE
    rest = _drape(0.0)
    seg = [spec[2] / SEGMENTS for spec in RIBBONS]
    pts, speeds = [], []
    x = prev = None
    staff = rig.j("staff")
    for n in range(int(round(dur * SIM_RATE)) + 1):
        t = n * dt
        wr, wp = _fk(rig, base(rig, t, dur))
        ties = _tie_points(rig, wr, wp)
        if x is None:
            x = [[tie + sum((rest[k][i] * seg[k] for i in range(j)), np.zeros(3)) for j in range(SEGMENTS + 1)]
                 for k, tie in enumerate(ties)]
            prev = [[p.copy() for p in chain] for chain in x]
        spin = Q.rotate(wr[staff], rig.d) * math.radians(swirl(t) if swirl else 0.0)
        blow = WIND * (gust(t) if gust else 0.0)

        def air(p, spin=spin, blow=blow, centre=wp[staff]):
            return blow + np.cross(spin, p - centre)
        for k, tie in enumerate(ties):
            x[k], prev[k] = _step(x[k], prev[k], tie, rest[k], seg[k], air, dt)
        pts.append([[p.copy() for p in chain] for chain in x])
        speeds.append([float(np.linalg.norm(c[-1] - p[-1])) / dt for c, p in zip(x, prev)])
    return np.array(pts), np.array(speeds)


def _fk(rig, pose):
    rot, move = pose
    return rig.sk.fk(rot, {k: rig.sk.local[rig.j(k)] + np.asarray(v) for k, v in move.items()})


def _step(x, prev, tie, rest, seg, air, dt):
    new = [tie.copy()]
    for j in range(1, SEGMENTS + 1):
        velocity = (x[j] - prev[j]) / dt
        acc = SPRING * seg * _toward(x[j] - x[j - 1], rest[j - 1]) + DRAG * (air(x[j]) - velocity)
        new.append(x[j] + velocity * dt + acc * dt * dt)
    before = None
    for j in range(1, SEGMENTS + 1):
        v = (new[j] - new[j - 1]) / np.linalg.norm(new[j] - new[j - 1])
        v = v if before is None else _limit_bend(v, before)
        new[j] = new[j - 1] + v * seg
        before = v
    return new, x


def _toward(v, rest):
    """Angular spring of a segment: the tangent turning v toward `rest`, scaled by the angle in radians."""
    v = v / np.linalg.norm(v)
    tangent = rest - v * float(rest @ v)
    size = float(np.linalg.norm(tangent))
    if size < 1e-9:
        return np.zeros(3)
    return tangent / size * math.acos(min(1.0, max(-1.0, float(rest @ v))))


def _limit_bend(v, before):
    """Unit v, turned toward `before` (unit) where the two differ by more than MAX_BEND."""
    angle = math.degrees(math.acos(min(1.0, max(-1.0, float(v @ before)))))
    if angle <= MAX_BEND:
        return v
    return Q.rotate(Q.slerp(Q.IDENTITY, Q.between(before, v), MAX_BEND / angle), before)


def _with_ribbons(base, gust=None, swirl=None):
    """A one-shot clip: the keyed base pose plus simulated ribbons that settle onto idle's first drape."""
    cache = {}

    def clip(rig, t, dur):
        if cache.get("key") != (id(rig), dur):
            cache["key"], cache["sim"] = (id(rig), dur), _simulate(rig, base, dur, gust, swirl)
        pts, speeds = cache["sim"]
        rot, move = base(rig, t, dur)
        rot = dict(rot)
        f = min(max(t * SIM_RATE, 0.0), len(pts) - 1.0)
        lo, hi = int(math.floor(f)), int(math.ceil(f))
        p = pts[lo] + (pts[hi] - pts[lo]) * (f - lo)
        w = 1.0 - K.smooth((t - (dur - FADE)) / FADE)
        rest = _drape(0.0)
        dirs, rolls = [], []
        for k, spec in enumerate(RIBBONS):
            sim = [(p[k][i + 1] - p[k][i]) / np.linalg.norm(p[k][i + 1] - p[k][i]) for i in range(SEGMENTS)]
            dirs.append([r + (s - r) * w for r, s in zip(rest[k], sim)])
            shake = w * min(1.0, speeds[lo][k] / 80.0) * 28.0
            rolls.append([_flutter(spec, i, 0.0) + shake * (i + 1) / SEGMENTS * K.wave(t, 1.0 / 6.0, 0.2 * i)
                          for i in range(SEGMENTS)])
        wr, _ = _fk(rig, (rot, move))
        _lay_ribbons(rig, rot, wr, [[v / np.linalg.norm(v) for v in ds] for ds in dirs], rolls)
        return rot, move
    return clip


# ===========================================================================
# Clips
# ===========================================================================

def _idle_pose(rig, t, dur=IDLE_SECONDS):
    """The keyed part of idle: breathing, a slow nod of the head in the breeze, the lazy turbine."""
    rot, move = K.add(K.breathe(t, dur, lift=0.08, pitch=0.5, yaw=0.35),
                      K.pose({"hand_r": Q.chain(Q.rx(0.7 * K.wave(t, 2.0, 0.2)), Q.rz(0.8 * K.wave(t, 4.0, 0.6)))}))
    rot["rotor"] = K.spin(rig, IDLE_SPIN * t + 6.0 * (1.0 - math.cos(2.0 * math.pi * t / 2.0)))
    return rot, move


def idle(rig, t, dur):
    rot, move = _idle_pose(rig, t, dur)
    wr, _ = _fk(rig, (rot, move))
    rolls = [[_flutter(spec, i, t) for i in range(SEGMENTS)] for spec in RIBBONS]
    _lay_ribbons(rig, rot, wr, _drape(t), rolls)
    return rot, move


def _home(rig):
    return _idle_pose(rig, 0.0)


def _spun(pose, rig, angle):
    rot, move = pose
    rot = dict(rot)
    rot["rotor"] = K.spin(rig, angle)
    return rot, move


def _draw_base(rig, t, dur):
    """Swept up from below the screen, the head leading, a small overshoot and a settle."""
    low = K.add(K.lowered(10.0), K.pose({"hand_r": Q.rx(22.0), "staff": Q.rz(-14.0)}))
    rising = K.pose({"root": Q.chain(Q.rx(11.0), Q.rz(-5.0)), "hand_r": Q.rx(-16.0), "staff": Q.rz(-6.0)},
                    {"root": (-1.2, -3.6, -1.4)})
    over = K.pose({"root": Q.rx(-2.2), "hand_r": Q.rx(-5.0), "staff": Q.rz(2.0)}, {"root": (0.2, 0.45, 0.3)})
    pose = K.keyframed([(0.0, low), (0.14, rising, K.ease_out), (0.3, over, K.ease_out), (dur, _home(rig))], t)
    return _spun(pose, rig, _rotor_angle(t, dur, [(0.05, 0.12, 900.0)]))


def _cast_base(rig, t, dur):
    """Wind-up, a broad shove forward and across, a springy rebound and a soft settle."""
    wind_up = K.pose({"root": Q.rx(-0.8), "arm_r": Q.rx(-1.5), "hand_r": Q.chain(Q.rx(-6.0), Q.ry(-3.0))},
                     {"root": (-0.3, 0.15, -0.7)})
    shove = K.pose({"root": Q.ry(0.4), "arm_r": Q.chain(Q.ry(1.5), Q.rx(-1.5)),
                    "hand_r": Q.chain(Q.rx(6.0), Q.ry(-1.5))}, {"root": (-0.1, -0.35, 1.6)})
    rebound = K.pose({"root": Q.ry(0.2), "hand_r": Q.chain(Q.rx(-2.5), Q.ry(0.5))}, {"root": (0.1, 0.05, -0.5)})
    again = K.pose({"hand_r": Q.rx(1.0)}, {"root": (0.1, 0.0, 0.25)})
    pose = K.keyframed([(0.0, _home(rig)), (0.045, wind_up), (0.1, shove, K.ease_out), (0.2, rebound),
                        (0.34, again), (dur, _home(rig))], t)
    return _spun(pose, rig, _rotor_angle(t, dur, [(0.06, 0.07, 1800.0)]))


def _cast_gust(t):
    return 70.0 * K.smooth((t - 0.07) / 0.05) * (1.0 - K.smooth((t - 0.14) / 0.2))


def _recharge_base(rig, t, dur):
    """A wrist flick that sets the turbine whirling again: dip, flick up and out, settle."""
    dip = K.pose({"hand_r": Q.chain(Q.rx(4.0), Q.rz(-3.0))}, {"root": (0.0, -0.2, 0.0)})
    flick = K.pose({"arm_r": Q.rz(1.5), "hand_r": Q.chain(Q.rx(-7.0), Q.rz(8.0))}, {"root": (-0.2, 0.3, -0.2)})
    settle = K.pose({"hand_r": Q.chain(Q.rx(1.2), Q.rz(-1.5))})
    pose = K.keyframed([(0.0, _home(rig)), (0.08, dip), (0.16, flick, K.ease_out), (0.3, settle),
                        (dur, _home(rig))], t)
    return _spun(pose, rig, _rotor_angle(t, dur, [(0.13, 0.06, 1300.0)]))


TWIRL_START, TWIRL_SECONDS = 2.0, 1.4      # inspect: two turns of the staff in the fingers


def _twirl_angle(t):
    return 720.0 * K.smooth((t - TWIRL_START) / TWIRL_SECONDS)


def _twirl_speed(t):
    """Degrees per second of the twirl (the air round the staff turns with it)."""
    s = K.linear((t - TWIRL_START) / TWIRL_SECONDS)
    return 720.0 / TWIRL_SECONDS * 6.0 * s * (1.0 - s)


def _inspect_base(rig, t, dur):
    """Bring the head up to the face, blow on the vanes, twirl the staff twice in the fingers, lower."""
    near = K.pose({"root": Q.chain(Q.ry(3.0), Q.rx(1.0)), "hand_r": Q.chain(Q.rx(-12.0), Q.rz(4.0))},
                  {"root": (1.2, 0.3, -1.2)})
    lean = K.pose({"root": Q.chain(Q.ry(3.2), Q.rx(1.2)), "hand_r": Q.chain(Q.rx(-13.0), Q.rz(4.0))},
                  {"root": (1.25, 0.2, -1.6)})
    blown = K.pose({"root": Q.chain(Q.ry(2.8), Q.rx(0.6)), "hand_r": Q.chain(Q.rx(-10.5), Q.rz(3.5))},
                   {"root": (1.15, 0.35, -0.9)})
    twirl = K.pose({"root": Q.chain(Q.ry(2.0), Q.rz(-3.0)), "hand_r": Q.chain(Q.rx(-6.0), Q.rz(-6.0))},
                   {"root": (0.8, 0.3, -0.4)})
    pose = K.keyframed([(0.0, _home(rig)), (0.55, near), (0.85, lean), (1.0, blown, K.ease_out), (1.6, blown),
                        (TWIRL_START, twirl), (TWIRL_START + TWIRL_SECONDS + 0.2, twirl), (dur, _home(rig))], t)
    rot, move = _spun(pose, rig, _rotor_angle(t, dur, [(0.92, 0.12, 1500.0), (2.05, 0.35, 300.0)]))
    rot["staff"] = Q.chain(K.spin(rig, _twirl_angle(t)), rot.get("staff", Q.IDENTITY))
    return rot, move


def _inspect_gust(t):
    return 60.0 * K.smooth((t - 0.88) / 0.08) * (1.0 - K.smooth((t - 1.0) / 0.45))


draw = _with_ribbons(_draw_base)
cast = _with_ribbons(_cast_base, _cast_gust)
recharge = _with_ribbons(_recharge_base)
inspect = _with_ribbons(_inspect_base, _inspect_gust, _twirl_speed)

ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", CAST_SECONDS, False, cast),
    ("recharge", RECHARGE_SECONDS, False, recharge),
    ("inspect", INSPECT_SECONDS, False, inspect),
]
EVENTS = [("cast", 3, "cast_release")]
