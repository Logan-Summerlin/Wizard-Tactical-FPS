"""Gale Staff, the Lantern Wardens' wind shotgun: a staff of white wood whose neck bends up into a winged crescent. In
the crescent a pinwheel of white and jade petals turns round a glowing wind stone, and long silks stream from the neck.
The silks follow a small spring simulation driven by the keyed motion and fade back to their idle drape at the end of
every one-shot clip."""

import math

import numpy as np

from .. import models as M, quat as Q
from . import kit as K, motion as V, paint as X

NAME = "v_gale_staff"
CAST_INTERVAL = 0.75        # seconds between casts (content/defs/items.gdf)
ALT_INTERVAL = 1.2          # seconds between wind leaps
RECHARGE_SECONDS = 0.55     # one charge; the client repeats the clip once per missing charge
IDLE_SECONDS = 4.0
CAST_SECONDS = 0.75
LEAP_SECONDS = 1.0
INSPECT_SECONDS = 4.6
LEFT_HAND = True
WORLD_REACH = 15.0

TIE_AT = 5.9                # inches along the grip axis to the collar the silks are tied to
NECK_AT = 7.9               # ... to where the neck meets the crescent
BEND = 50.0                 # degrees the head is raised from the grip axis: it faces the player
MOON_IN, MOON_OUT, MOON_DROP = 1.66, 2.10, 0.50  # the crescent: its two radii, how far the outer circle hangs down
STONE_R = 0.50              # the wind stone, the pinwheel's hub
PETALS, PETAL_R = 6, 1.56
PETAL_STEP = 120.0          # white and jade petals by turns: the pinwheel looks the same every 120 degrees
IDLE_SPIN = 60.0            # degrees per second of its lazy turn
SHOULDER = (1.92, 0.15)     # where the right wing sits on the head: right of the middle, up

# The silks: name, angle round the shaft, length, width, rect, the way they hang (view space), drift phase.
RIBBONS = (
    ("silk_a", -80.0, 7.6, 0.84, "silk_jade", (0.42, -1.0, -0.10), 0.0),
    ("silk_b", -150.0, 6.2, 0.66, "silk_white", (0.10, -1.0, -0.30), 0.37),
    ("silk_c", 75.0, 6.8, 0.74, "silk_jade", (-0.42, -1.0, 0.10), 0.71),
)
SEGMENTS = 4
SIM_RATE = 240              # simulation steps per second (8 per exported frame)
SPRING = 95.0               # angular pull toward the drape, 1/s^2 (a swing of about 1.5 Hz)
DRAG = 14.0                 # air drag, 1/s: pulls a point's velocity toward the wind's
WIND = Q.normalize(np.array([0.1, 0.75, 1.0]))  # down-range and up, lifting the silks
MAX_BEND = 42.0             # degrees a silk may bend at a knee
FADE = 0.2                  # seconds over which the simulated silks settle onto the idle drape

RECTS = {
    "petal_jade": (0, 512, 96, 160), "petal_white": (96, 512, 96, 160),  # the pinwheel, hub at the bottom
    "feather": (192, 512, 96, 224),     # a wing feather, root at the bottom
    "silk_jade": (288, 512, 96, 384), "silk_white": (384, 512, 96, 384),
    "stone": (0, 672, 192, 128),        # the wind stone: u round it
    "moon": (0, 800, 256, 64),          # the crescent: u from horn to horn, v from the outer to the inner edge
    "inlay": (384, 64, 128, 128),       # the wood between the grip and the neck
}

WHITE = X.Tone((240, 238, 228), dark=(186, 196, 206), light=(255, 255, 252), pen=(66, 82, 104))
GOLD = X.Tone((230, 182, 88), dark=(170, 116, 62), light=(255, 238, 168), pen=(84, 50, 36))
JADE = X.Tone((66, 190, 158), dark=(32, 128, 122), light=(158, 240, 204), pen=(10, 62, 72))
DEEP, BREEZE, PALE = (24, 150, 130), (110, 240, 192), (236, 255, 244)

PALETTE = {
    "wrap": X.Tone((40, 142, 132)), "trim": GOLD, "crystal": X.Gem(DEEP, BREEZE, PALE),
    "sleeve": X.Tone((52, 110, 118)), "glove": X.Tone((224, 206, 176)),
    "glove_dark": X.Tone((150, 120, 96)), "glove_trim": X.Tone((38, 140, 128)), "glove_metal": GOLD,
    "glove_gem": X.Gem(DEEP, BREEZE, PALE), "stitch": (250, 238, 206), "ink": (30, 44, 62), "dark": (24, 60, 66),
}

_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)
_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))


def _radial(degrees: float) -> np.ndarray:
    a = math.radians(degrees)
    return _UP * math.cos(a) + _SIDE * math.sin(a)


# The head's plane as the player sees it: _SIDE to the right, _TOP up; _FACE looks back at the player.
_TOP = _D * math.cos(math.radians(BEND)) + _UP * math.sin(math.radians(BEND))
_FACE = _UP * math.cos(math.radians(BEND)) - _D * math.sin(math.radians(BEND))
_MIDDLE = _G + _D * NECK_AT + _UP * 0.42 + _TOP * (MOON_OUT + MOON_DROP)


def _on_head(x: float, y: float, near: float = 0.0) -> np.ndarray:
    """A point of the head: right of the middle, up, `near` toward the player."""
    return _MIDDLE + _SIDE * x + _TOP * y + _FACE * near


def _hang(spec) -> np.ndarray:
    return Q.normalize(np.asarray(spec[5], np.float64))


def _bind_points(spec) -> list:
    """The knot and the joints of a silk hanging straight in its bind drape."""
    tie, segment = _G + _D * TIE_AT + _radial(spec[1]) * 0.80, spec[2] / SEGMENTS
    return [tie + _hang(spec) * segment * i for i in range(SEGMENTS + 1)]


def _joint_names(spec) -> list:
    return [f"{spec[0]}_{i}" for i in range(SEGMENTS)]


def _silk_joints(spec) -> list:
    names = _joint_names(spec)
    return [(name, parent, tuple(at)) for name, parent, at in zip(names, ["staff", *names], _bind_points(spec))]


JOINTS = [("rotor", "staff", tuple(_MIDDLE)), ("wing_l", "staff", tuple(_on_head(-SHOULDER[0], SHOULDER[1]))),
          ("wing_r", "staff", tuple(_on_head(*SHOULDER))), *(joint for spec in RIBBONS for joint in _silk_joints(spec))]


# ---- the model ----

def _shaft(s) -> None:
    """White wood inlaid with a gold and jade line above the hand, a gold shoe, a wound grip, gold collars."""
    s.lathe([(-24.0, 0.50), (-12.0, 0.56), (-3.4, 0.58), (2.8, 0.56), (3.0, 0.56)], "wood", sides=16)
    s.lathe([(2.9, 0.56), (4.6, 0.50), (6.6, 0.50)], "inlay", sides=20)
    s.lathe([(-26.6, 0.0), (-25.6, 0.30), (-24.8, 0.36), (-24.6, 0.62), (-24.2, 0.70), (-23.4, 0.64), (-23.2, 0.76),
             (-22.9, 0.76), (-22.7, 0.52)], "trim", sides=16)
    s.wrap(-2.8, 2.7, 0.60)
    for lo in (-3.0, 2.65):
        s.lathe([(lo, 0.58), (lo + 0.10, 0.80), (lo + 0.28, 0.84), (lo + 0.42, 0.72), (lo + 0.5, 0.58)], "trim",
                sides=20)
    s.lathe([(4.15, 0.50), (4.22, 0.62), (4.35, 0.62), (4.42, 0.50)], "trim", sides=18, upto=1)
    s.lathe([(TIE_AT - 0.45, 0.50), (TIE_AT - 0.34, 0.78), (TIE_AT - 0.10, 0.70), (TIE_AT + 0.10, 0.70),
             (TIE_AT + 0.34, 0.82), (TIE_AT + 0.46, 0.56)], "trim", sides=20)


def _neck(s) -> None:
    """The gold neck that carries on from the wood and bends up to the crescent, in a cup of sepals."""
    root = s.at(NECK_AT) + _UP * 0.42
    s.sweep([s.at(6.4), s.at(7.0), s.at(7.6) + _UP * 0.14, root + _TOP * 0.10, root + _TOP * 0.55],
            [0.46, 0.50, 0.44, 0.40, 0.24], "trim", "staff", sides=12, up=_UP)
    for k in range(5):
        az = 72.0 * k + 36.0
        out = _SIDE * math.sin(math.radians(az)) + _FACE * math.cos(math.radians(az))
        path = [root - _TOP * 0.30 + out * 0.36, root + _TOP * 0.10 + out * 0.66, root + _TOP * 0.55 + out * 0.62,
                root + _TOP * 1.05 + out * 0.95]
        s.blade(path, [0.20, 0.38, 0.28, 0.0], 0.13, "trim", face=out, upto=1)


def _moon(s) -> None:
    """The crescent, horns up: a bevelled band between two circles, seen from both sides."""
    end = math.pi - math.acos((MOON_OUT ** 2 - MOON_IN ** 2 - MOON_DROP ** 2) / (2.0 * MOON_DROP * MOON_IN))
    horn = math.atan2(MOON_IN * math.sin(end), MOON_IN * math.cos(end) - MOON_DROP)
    for side in (1.0, -1.0):
        rows = []
        for v, high in ((0.0, 0.0), (0.2, 0.17), (0.8, 0.17), (1.0, 0.0)):
            points = []
            for share in np.linspace(-1.0, 1.0, 29):
                outer = np.array([MOON_OUT * math.sin(share * horn), -MOON_OUT * math.cos(share * horn) - MOON_DROP])
                inner = np.array([MOON_IN * math.sin(share * end), -MOON_IN * math.cos(share * end)])
                thick = min(1.0, float(np.linalg.norm(outer - inner)) / 0.3)
                points.append(_on_head(*(outer + (inner - outer) * v), side * high * thick))
            rows.append((v, points))
        s.grid(rows, "moon", "staff", outward=_on_head(0.0, 0.0, -50.0 * side), smooth_angle=K.CRISP)


def _pinwheel(s) -> None:
    """Six petals folded like a paper pinwheel's, white and jade by turns, round the wind stone in its gold star."""
    s.ball(_MIDDLE + _FACE * 0.16, STONE_R, "stone", "rotor", sides=14)
    s.torus(_MIDDLE + _FACE * 0.10, _FACE, STONE_R + 0.03, (0.09, 0.12), "trim", "rotor", steps=24)
    s.sweep([_MIDDLE - _FACE * 0.10, _MIDDLE - _FACE * 0.55], [0.40, 0.0], "trim", "rotor", sides=8, upto=1)
    for k in range(PETALS):
        a = 2.0 * math.pi * k / PETALS + 0.2
        out, lead = _SIDE * math.sin(a) + _TOP * math.cos(a), _SIDE * math.cos(a) - _TOP * math.sin(a)
        rows = []
        for v, share, back, front, lift in ((1.0, 0.22, 0.08, 0.14, 0.0), (0.72, 0.45, 0.20, 0.50, 0.14),
                                            (0.40, 0.72, 0.14, 0.76, 0.30), (0.16, 0.90, 0.02, 0.60, 0.32),
                                            (0.0, 1.0, -0.14, 0.20, 0.16)):
            spine = _MIDDLE + out * share * PETAL_R
            rows.append((v, [spine - lead * back, spine + lead * (front - back) * 0.45 + _FACE * lift * 0.35,
                             spine + lead * front + _FACE * lift]))
        rect = "petal_jade" if k % 2 else "petal_white"
        s.grid(rows, rect, "rotor", back_rect=rect)
    _cross(s)


def _cross(s) -> None:
    """The gold arms behind the pinwheel that hold its axle in the crescent."""
    for side in (-1.0, 1.0):
        s.sweep([_on_head(0.0, 0.0, -0.45), _on_head(side * 0.9, -0.35, -0.42), _on_head(side * 1.72, -0.62, -0.05)],
                [0.16, 0.10, 0.12], "trim", "staff", sides=6, up=_FACE)


def _wings(s) -> None:
    """A fan of four feathers on each side of the crescent, their roots under a gold shoulder with a jewel."""
    for side, joint in ((-1.0, "wing_l"), (1.0, "wing_r")):
        root = s.rig.pos(joint)
        for k, (turn, length, wide) in enumerate(((12.0, 2.35, 0.34), (36.0, 2.20, 0.38), (61.0, 1.75, 0.36),
                                                  (88.0, 1.25, 0.30))):
            a = math.radians(turn)
            way, bend = _SIDE * side * math.sin(a) + _TOP * math.cos(a), _SIDE * side * math.cos(a) - _TOP * math.sin(a)
            deep = root + _FACE * (0.04 + 0.07 * k)
            path = [deep, deep + way * 0.36 * length + bend * 0.14, deep + way * 0.75 * length + bend * 0.08,
                    deep + way * length - bend * 0.20]
            s.blade(path, [0.12, wide, wide * 0.92, 0.0], 0.09, "feather", joint, face=_FACE, v=(1.0, 0.0))
        s.lathe([(-0.20, 0.30), (0.10, 0.40), (0.30, 0.36), (0.40, 0.22), (0.44, 0.0)], "trim", joint, sides=14,
                base=root, axis=_FACE)
        s.cut(root + _FACE * 0.40, _FACE, 0.20, 0.30, "crystal", joint, sides=6, upto=0)


def _silk(s, spec) -> None:
    """A silk with a swallow's tail: two rows to a segment, the joints blended at each knee."""
    _, _, length, width, rect, _, _ = spec
    names, tie, hang = _joint_names(spec), _bind_points(spec)[0], _hang(spec)
    across = Q.normalize(np.cross(hang, -tie))

    def skin(p):
        at = float((np.asarray(p) - tie) @ hang) / length * SEGMENTS
        i = min(max(int(round(at)), 1), SEGMENTS - 1)
        return (names[i], names[i - 1], K.smooth(at - i + 0.5))
    rows = []
    for v in np.linspace(0.0, 1.0, 2 * SEGMENTS + 1):
        half = 0.5 * width * (0.55 + 0.45 * min(1.0, v * 4.0) + 0.15 * v)
        middle = tie + hang * length * v - (hang * 0.8 if v == 1.0 else 0.0)
        rows.append((v, [tie + hang * length * v + across * half, middle, tie + hang * length * v - across * half]))
    s.grid(rows, rect, skin, back_rect=rect)
    s.ball(tie + hang * 0.05, 0.22, rect, "staff", sides=6, upto=0)


def build(s):
    """The object in the hand; returns the focus tip's offset from the grip."""
    _shaft(s)
    _neck(s)
    _moon(s)
    _pinwheel(s)
    _wings(s)
    for spec in RIBBONS:
        _silk(s, spec)
    return _MIDDLE - s.rig.G


# ---- the paint ----

def paint(atlas, rng) -> None:
    """A gold line up the white wood, paper petals, feathers, embroidered silk, the breeze in the stone."""
    u, v = K.uv(atlas, "wood")
    wood = X.mix(X.flat(u, WHITE.base), WHITE.dark, X.edge(np.abs(u - 0.40), 0.30, 0.006))
    atlas.put("wood", X.mix(wood, WHITE.light, X.edge(-np.abs(u - 0.36), -0.05, 0.006)), spec=0.3, detail=0.6)
    u, v = K.uv(atlas, "inlay")
    img = X.mix(X.flat(u, WHITE.base), WHITE.dark, X.edge(np.abs(u - 0.40), 0.30, 0.006))
    line = np.abs(((u - v * 1.6) % 1.0) - 0.5)
    img = X.mix(img, GOLD.pen, X.edge(-line, -0.135, 0.006))
    img = X.mix(img, GOLD.base, X.edge(-line, -0.115, 0.006))
    atlas.put("inlay", X.mix(img, JADE.base, X.edge(-line, -0.045, 0.006)), spec=0.3, detail=0.6)
    _paint_petals(atlas)
    _paint_feather(atlas)
    _paint_silks(atlas, rng)
    _paint_stone(atlas)
    _paint_moon(atlas)


def _paint_petals(atlas) -> None:
    """A paper petal: a fold down the middle, one half in shadow, a gold hem."""
    for name, tone in (("petal_jade", JADE), ("petal_white", WHITE)):
        u, v = K.uv(atlas, name)
        img = X.mix(X.flat(u, tone.base), tone.dark, X.edge(u + 0.10 * v, 0.56, 0.006))
        img = X.mix(img, tone.light, X.edge(-np.abs(u - 0.22 - 0.06 * np.sin(v * 5.0)), -0.05, 0.01) * (v < 0.7))
        img = X.mix(img, tone.pen, X.edge(-np.abs(u + 0.10 * v - 0.56), -0.012, 0.004))
        rim = np.minimum(np.minimum(u, 1.0 - u), v * 1.6)
        img = X.mix(img, GOLD.base, X.edge(-rim, -0.09, 0.006))
        atlas.put(name, X.mix(img, tone.pen, X.edge(-np.abs(rim - 0.10), -0.012, 0.004)), spec=0.1, detail=0.8)


def _paint_feather(atlas) -> None:
    """A wing feather: a gold quill, slanting barbs with a few splits, a jade tip."""
    u, v = K.uv(atlas, "feather")
    side = np.abs(u - 0.5)
    slant = v - 0.55 * side
    img = X.mix(X.flat(u, WHITE.base), WHITE.dark, X.edge(u, 0.5, 0.004) * X.edge(np.sin(slant * 60.0), -0.35, 0.2))
    img = X.mix(img, WHITE.dark, X.edge(np.sin(slant * 60.0), 0.86, 0.06))
    tip = X.edge(0.34 + 0.05 * np.sign(np.sin(slant * 60.0)) - v - 0.35 * side, 0.0, 0.006)
    img = X.mix(X.mix(img, JADE.base, tip), JADE.dark, tip * (u > 0.5))
    for at in (0.42, 0.63, 0.80):
        img = X.mix(img, WHITE.pen, X.edge(-np.abs(slant - at + 0.17), -0.008, 0.003) * (side > 0.16))
    img = X.mix(img, GOLD.pen, X.edge(-side, -0.055 * (0.3 + v), 0.004))
    atlas.put("feather", X.mix(img, GOLD.base, X.edge(-side, -0.034 * (0.3 + v), 0.004)), spec=0.0, detail=0.8)


def _paint_silks(atlas, rng) -> None:
    """Silk with fold shadows, a gold hem and a cloud scroll toward its tail."""
    for name, tone, thread in (("silk_jade", JADE, GOLD.base), ("silk_white", WHITE, JADE.base)):
        u, v = K.uv(atlas, name)
        img = X.cloth(rng, u, v, tone, count=3)
        cloud = X.scroll(u, np.clip((v - 0.55) / 0.36, 0.0, 1.0), 2, 0.05) * (v > 0.55) * (v < 0.91)
        img = X.mix(img, thread, 0.95 * cloud)
        side = np.abs(u - 0.5)
        img = X.mix(img, thread, X.edge(side, 0.40, 0.006) * X.edge(-side, -0.455, 0.006))
        atlas.put(name, img, spec=0.1, detail=0.5)


def _paint_stone(atlas) -> None:
    """The wind stone: pale swirls in jade light."""
    u, v = K.uv(atlas, "stone")
    swirl = (2.0 * u + 1.1 * v + 0.10 * np.sin(v * 9.0 + u * 12.566)) % 1.0
    img = X.mix(X.flat(u, BREEZE), DEEP, X.edge(np.abs(swirl - 0.5), 0.34, 0.01))
    img = X.mix(img, PALE, X.edge(-np.abs(swirl - 0.46), -0.10 * np.sin(math.pi * v), 0.01))
    atlas.put("stone", img, spec=0.3, illum=1.0, detail=0.5)


def _paint_moon(atlas) -> None:
    """The crescent: gold, on its broad part an inlay of jade light with wind marks in it."""
    u, v = K.uv(atlas, "moon")
    away = np.abs(u - 0.5)
    img = X.mix(X.flat(u, GOLD.base), GOLD.dark, X.edge(v, 0.80, 0.02))
    img = X.mix(img, GOLD.light, X.edge(-v, -0.20, 0.02) * (np.sin(u * 40.0) > -0.6))
    half = 0.24 * np.sqrt(np.clip(1.0 - (away / 0.37) ** 2, 0.0, 1.0))
    img = X.mix(img, GOLD.pen, X.edge(half - np.abs(v - 0.5), -0.06, 0.02) * (away < 0.375))
    band = X.edge(half - np.abs(v - 0.5), 0.02, 0.02)
    img = X.mix(img, BREEZE, band)
    img = X.mix(img, PALE, band * X.edge(np.sin(u * 95.0 + (v - 0.5) * 7.0), 0.45, 0.1))
    atlas.put("moon", img, spec=0.5, detail=0.6)
    atlas.masks("moon")[..., 1] = band


# ---- the silks ----

def _drape(t: float) -> list:
    """Segment directions of every silk in the idle drape at idle time t: it lifts away toward its tail as in a light
    breeze, and a wave runs down it and grows."""
    out = []
    for spec in RIBBONS:
        hang, ways = _hang(spec), []
        for i in range(SEGMENTS):
            phase, amp = spec[6] - 0.16 * i, 0.05 + 0.08 * i
            lift = np.array([0.22 * i * hang[0], 0.09 * i, 0.0])
            sway = np.array([K.wave(t, 2.0, phase), 0.4 * K.wave(t, 2.0, phase + 0.25), 0.5 * K.wave(t, 4.0, phase)])
            ways.append(Q.normalize(hang + lift + amp * sway))
        out.append(ways)
    return out


def _flutter(spec, i: int, t: float) -> float:
    """Idle roll of segment i about its length, degrees."""
    return 16.0 * (i + 1) / SEGMENTS * K.wave(t, 2.0, spec[6] - 0.2 * i)


def _lay_silks(rig, p: K.Pose, dirs, rolls) -> K.Pose:
    """p with every silk's segments laid along view-space directions."""
    rot, staff = {}, rig.frame(p)[0]
    for spec, along, turns in zip(RIBBONS, dirs, rolls):
        parent, bind = staff, _hang(spec)
        for name, way, roll in zip(_joint_names(spec), along, turns):
            world = Q.chain(Q.axis_angle(way, roll), Q.between(bind, way))
            rot[name] = Q.mul(Q.conj(parent), world)
            parent = world
    return K.set_joints(p, rot)


def _simulate(rig, base, dur, gust, swirl):
    """Points of the silks [step][silk][point] and the speed of each silk's end; gust: the wind's speed (in/s), swirl:
    the turn of the air with the staff (degrees/s), both over time."""
    dt, rest = 1.0 / SIM_RATE, _drape(0.0)
    points, speeds, x, prev = [], [], None, None
    for n in range(int(round(dur * SIM_RATE)) + 1):
        p = base(rig, n * dt, dur)
        turn, centre = rig.frame(p)
        ties = [centre + Q.rotate(turn, _bind_points(spec)[0] - rig.G) for spec in RIBBONS]
        if x is None:
            x = [np.concatenate([[tie], tie + np.cumsum(np.array(rest[k]) * RIBBONS[k][2] / SEGMENTS, axis=0)])
                 for k, tie in enumerate(ties)]
            prev = [chain.copy() for chain in x]
        spin, blow = Q.rotate(turn, rig.d) * math.radians(K.track(swirl, n * dt)), WIND * K.track(gust, n * dt)
        for k, tie in enumerate(ties):
            air = blow + np.cross(spin, x[k] - centre)
            x[k], prev[k] = _step(x[k], prev[k], tie, rest[k], RIBBONS[k][2] / SEGMENTS, air, dt), x[k]
        points.append([chain.copy() for chain in x])
        speeds.append([float(np.linalg.norm(c[-1] - q[-1])) / dt for c, q in zip(x, prev)])
    return np.array(points), np.array(speeds)


def _step(x, prev, tie, rest, segment: float, air, dt: float) -> np.ndarray:
    """One silk a step later: every point pulled toward the drape, dragged by the air, kept on its length and bend."""
    new = [tie]
    for j in range(1, SEGMENTS + 1):
        velocity = (x[j] - prev[j]) / dt
        force = SPRING * segment * _toward(x[j] - x[j - 1], rest[j - 1]) + DRAG * (air[j] - velocity)
        new.append(x[j] + velocity * dt + force * dt * dt)
    before = None
    for j in range(1, SEGMENTS + 1):
        way = Q.normalize(new[j] - new[j - 1])
        way = way if before is None else _limit_bend(way, before)
        new[j] = new[j - 1] + way * segment
        before = way
    return np.array(new)


def _toward(v, rest) -> np.ndarray:
    """Angular spring of a segment: the tangent that turns v toward `rest`, scaled by the angle in radians."""
    v = Q.normalize(v)
    tangent = rest - v * float(rest @ v)
    size = float(np.linalg.norm(tangent))
    if size < 1e-9:
        return np.zeros(3)
    return tangent / size * math.acos(min(1.0, max(-1.0, float(rest @ v))))


def _limit_bend(v, before) -> np.ndarray:
    """Unit v, turned toward `before` (unit) where the two differ by more than MAX_BEND."""
    angle = math.degrees(math.acos(min(1.0, max(-1.0, float(v @ before)))))
    if angle <= MAX_BEND:
        return v
    return Q.rotate(Q.slerp(Q.IDENTITY, Q.between(before, v), MAX_BEND / angle), before)


def _streaming(gust=((0.0, 0.0),), swirl=((0.0, 0.0),)):
    """Makes a clip out of a keyed one: with simulated silks that settle onto idle's first drape."""
    def wrap(base):
        runs = {}

        def clip(rig, t, dur):
            if dur not in runs:
                runs[dur] = _simulate(rig, base, dur, gust, swirl)
            points, speeds = runs[dur]
            f = min(max(t * SIM_RATE, 0.0), len(points) - 1.0)
            lo, hi = math.floor(f), math.ceil(f)
            now = points[lo] + (points[hi] - points[lo]) * (f - lo)
            loose = 1.0 - K.smooth((t - (dur - FADE)) / FADE)
            dirs, rolls = [], []
            for k, (spec, rest) in enumerate(zip(RIBBONS, _drape(0.0))):
                ways = [Q.normalize(b - a) for a, b in zip(now[k], now[k][1:])]
                dirs.append([Q.normalize(r + (w - r) * loose) for r, w in zip(rest, ways)])
                shake = loose * min(1.0, speeds[lo][k] / 80.0) * 30.0
                rolls.append([_flutter(spec, i, 0.0) + shake * (i + 1) / SEGMENTS * K.wave(t, 1.0 / 6.0, 0.2 * i)
                              for i in range(SEGMENTS)])
            return _lay_silks(rig, base(rig, t, dur), dirs, rolls)
        clip.__doc__ = base.__doc__
        return clip
    return wrap


# ---- the clips ----

_HOLD = K.pose({"hand_r": Q.chain(Q.rx(-7.0), Q.ry(-5.0))}, {"root": (-0.6, -0.4, 1.6)})


def _held(root=None, arm=None, hand=None, move=(0.0, 0.0, 0.0), staff=None) -> K.Pose:
    """A key of the hand, relative to the way the staff is held."""
    turns = {"root": root, "arm_r": arm, "hand_r": hand, "staff": staff}
    return K.add(_HOLD, K.pose({k: q for k, q in turns.items() if q is not None}, {"root": move}))


def _head(p: K.Pose, spin: float, spread: float, fold: float = 0.0) -> K.Pose:
    """p with the pinwheel turned by `spin`, the wings raised by `spread` and folded back by `fold` (degrees)."""
    rot = {"rotor": Q.axis_angle(_FACE, -spin)}
    for side, name in ((-1.0, "wing_l"), (1.0, "wing_r")):
        rot[name] = Q.chain(Q.axis_angle(_TOP, side * fold), Q.axis_angle(_FACE, side * spread))
    return K.set_joints(p, rot)


def _idle_body(t: float) -> K.Pose:
    nod = K.pose({"hand_r": Q.chain(Q.rx(0.8 * K.wave(t, 2.0, 0.2)), Q.rz(1.0 * K.wave(t, 4.0, 0.6)))})
    return K.add(K.add(_HOLD, K.breathe(t, IDLE_SECONDS, lift=0.10, pitch=0.5, yaw=0.35)), nod)


def _idle_wings(t: float) -> float:
    return 3.0 * K.wave(t, 4.0, 0.15) + 1.2 * K.wave(t, 1.0)


def idle(rig, t, dur):
    """The pinwheel turns in a breeze of its own, the wings lift and sink, waves run down the silks."""
    spin = IDLE_SPIN * t + 8.0 * (1.0 - math.cos(2.0 * math.pi * t / 2.0))
    p = _head(_idle_body(t), spin, _idle_wings(t))
    return _lay_silks(rig, p, _drape(t), [[_flutter(spec, i, t) for i in range(SEGMENTS)] for spec in RIBBONS])


_REST = _idle_body(0.0)


def _whirl(t: float, dur: float, kicks) -> float:
    """The pinwheel's angle: its idle turn plus kicks [(start, seconds to the peak, peak degrees per second)], scaled a
    little so that the clip ends where idle begins."""
    def kicked(x):
        total = 0.0
        for start, rise, peak in kicks:
            s = max(0.0, x - start) / rise
            total += peak * rise * math.e * (1.0 - (1.0 + s) * math.exp(-s))
        return total
    target = PETAL_STEP * round((IDLE_SPIN * dur + kicked(dur)) / PETAL_STEP) - IDLE_SPIN * dur
    return IDLE_SPIN * t + kicked(t) * target / kicked(dur)


def _wing_keys(seconds: float, *keys, start=(_idle_wings(0.0), 0.0)) -> list:
    """Keys (time, spread, fold[, ease]) of the wings, from `start` (spread, fold) to idle's first frame."""
    keys = [(0.0, *start), *keys, (seconds, _idle_wings(0.0), 0.0)]
    return [(time, np.array([spread, fold]), *ease) for time, spread, fold, *ease in keys]


DRAW_BODY = [
    (0.0, K.add(K.lowered(10.0), K.pose({"hand_r": Q.rx(22.0), "staff": Q.rz(-14.0)}))),
    (0.15, _held(Q.chain(Q.rx(9.0), Q.rz(-5.0)), hand=Q.rx(-14.0), move=(-1.0, -3.2, -1.2), staff=Q.rz(-6.0)),
     K.ease_out),
    (0.30, _held(Q.rx(-2.4), hand=Q.rx(-6.0), move=(0.3, 0.55, 0.4), staff=Q.rz(3.0)), K.ease_out),
    (0.40, _held(Q.rx(0.7), hand=Q.rx(1.8), move=(0.0, -0.18, 0.0))),
    (K.DEPLOY_SECONDS, _REST),
]
DRAW_WINGS = _wing_keys(K.DEPLOY_SECONDS, (0.20, -50.0, 60.0), (0.30, 22.0, -8.0, K.ease_out), (0.41, -6.0, 4.0),
                        start=(-50.0, 60.0))


@_streaming()
def draw(rig, t, dur):
    """Swept up from below the screen with folded wings; at the top they snap open and the pinwheel whirls."""
    return _head(K.keyframed(DRAW_BODY, t), _whirl(t, dur, [(0.12, 0.10, 1100.0)]), *K.track(DRAW_WINGS, t))


CAST_BODY = [
    (0.0, _REST),
    (0.05, _held(Q.rx(-0.6), Q.rx(-1.5), Q.chain(Q.rx(-5.0), Q.ry(-4.0)), (-0.4, 0.0, -1.0), Q.rz(6.0)), K.ease_out),
    (0.10, _held(Q.ry(0.6), Q.chain(Q.ry(2.0), Q.rx(-1.0)), Q.chain(Q.rx(9.0), Q.ry(2.0)), (0.1, 0.0, 2.8),
                 Q.rz(-3.0)), K.ease_in),
    (0.17, _held(Q.rx(-1.0), Q.rx(-1.0), Q.chain(Q.rx(-6.0), Q.ry(-3.0)), (-0.3, 0.1, -1.4), Q.rz(3.0)), K.ease_out),
    (0.34, _held(Q.rx(0.6), hand=Q.rx(2.2), move=(0.1, -0.25, 0.4))),
    (0.52, _held(Q.rx(-0.3), hand=Q.rx(-0.8), move=(0.0, 0.08, -0.1))),
    (CAST_SECONDS, _REST),
]
CAST_WINGS = _wing_keys(CAST_SECONDS, (0.05, -34.0, 48.0, K.ease_out), (0.10, 26.0, -22.0, K.ease_in),
                        (0.19, 34.0, -10.0, K.ease_out), (0.34, -9.0, 8.0), (0.50, 5.0, -2.0))


@_streaming(gust=((0.0, 0.0), (0.07, 0.0), (0.12, 95.0), (0.17, 95.0), (0.36, 0.0)))
def cast(rig, t, dur):
    """Drawn back with folded wings and thrust down-range: the wings beat open, the blast kicks the staff up."""
    return _head(K.keyframed(CAST_BODY, t), _whirl(t, dur, [(0.07, 0.07, 2200.0)]), *K.track(CAST_WINGS, t))


LEAP_BODY = [
    (0.0, _REST),
    (0.06, _held(Q.rx(-1.5), Q.rx(-2.0), Q.chain(Q.rx(-6.0), Q.rz(-7.0)), (0.0, 0.3, -0.8), Q.rz(-8.0)), K.ease_out),
    (0.13, _held(Q.rx(1.0), Q.chain(Q.rx(2.0), Q.ry(3.0)), Q.chain(Q.rx(20.0), Q.ry(1.0)), (-0.4, 1.4, 2.6),
                 Q.rz(6.0)), K.ease_in),
    (0.26, _held(Q.rx(1.5), Q.chain(Q.rx(2.0), Q.ry(4.0)), Q.chain(Q.rx(15.0), Q.ry(1.0)), (-0.4, 0.9, 1.6),
                 Q.rz(9.0)), K.ease_out),
    (0.50, _held(Q.rx(-1.5), Q.rx(-1.5), Q.chain(Q.rx(-6.0), Q.rz(3.0)), (-0.2, 0.4, -0.4), Q.rz(-3.0))),
    (0.72, _held(Q.rx(0.9), hand=Q.rx(2.0), move=(0.0, -0.28, 0.1))),
    (LEAP_SECONDS, _REST),
]
LEAP_WINGS = _wing_keys(LEAP_SECONDS, (0.06, 38.0, -14.0, K.ease_out), (0.14, -44.0, 30.0, K.ease_in),
                        (0.24, -40.0, 34.0), (0.40, 34.0, -12.0), (0.54, -20.0, 14.0), (0.68, 14.0, -4.0),
                        (0.84, -4.0, 2.0))


@_streaming(gust=((0.0, 0.0), (0.09, 0.0), (0.14, 120.0), (0.24, 90.0), (0.45, 0.0)))
def cast_alt(rig, t, dur):
    """The wind leap: raised, then struck down like a wing beat; the staff trails the jump and the wings beat again."""
    return _head(K.keyframed(LEAP_BODY, t), _whirl(t, dur, [(0.09, 0.09, 2400.0)]), *K.track(LEAP_WINGS, t))


RECHARGE_BODY = [
    (0.0, _REST),
    (0.08, _held(hand=Q.chain(Q.rx(5.0), Q.rz(-4.0)), move=(0.0, -0.28, 0.0)), K.ease_out),
    (0.17, _held(arm=Q.rz(1.5), hand=Q.chain(Q.rx(-8.0), Q.rz(9.0)), move=(-0.2, 0.40, -0.3)), K.ease_in),
    (0.32, _held(hand=Q.chain(Q.rx(1.6), Q.rz(-2.5)), move=(0.0, -0.08, 0.0))),
    (RECHARGE_SECONDS, _REST),
]
RECHARGE_WINGS = _wing_keys(RECHARGE_SECONDS, (0.08, -16.0, 14.0), (0.17, 26.0, -10.0, K.ease_in), (0.32, -7.0, 4.0))


@_streaming()
def recharge(rig, t, dur):
    """A flick of the wrist that catches the wind: a beat of the wings, and the pinwheel whirls again."""
    return _head(K.keyframed(RECHARGE_BODY, t), _whirl(t, dur, [(0.13, 0.06, 1500.0)]), *K.track(RECHARGE_WINGS, t))


FLICK_AT = 1.05                         # inspect: the left finger strikes the pinwheel
TWIRL_START, TWIRL_SECONDS = 2.35, 1.3  # two turns of the staff in the fingers
_NEAR = _held(Q.ry(2.0), Q.rx(-4.0), Q.chain(Q.rx(-6.0), Q.rz(4.0)), (0.6, -1.5, -4.0))
_TWIRL = _held(Q.chain(Q.ry(1.5), Q.rz(-2.0)), Q.rx(-3.0), Q.chain(Q.rx(-6.0), Q.rz(-4.0)), (-0.4, -0.9, -2.0))
INSPECT_BODY = [
    (0.0, _REST), (0.55, _NEAR), (0.95, K.add(_NEAR, K.pose(move={"root": (0.1, -0.1, -0.3)}))),
    (FLICK_AT + 0.06, K.add(_NEAR, K.pose({"hand_r": Q.rz(-3.0)}, {"root": (-0.15, 0.1, 0.4)})), K.ease_out),
    (1.5, _NEAR), (2.1, K.add(_NEAR, K.pose({"root": Q.ry(1.0), "hand_r": Q.rz(4.0)}))),
    (TWIRL_START, _TWIRL), (TWIRL_START + 0.6 * TWIRL_SECONDS, K.add(_TWIRL, K.pose(move={"root": (0.2, 0.5, 0.0)}))),
    (TWIRL_START + TWIRL_SECONDS, _TWIRL), (4.2, _held(Q.rx(0.7), move=(0.0, -0.22, 0.0))), (INSPECT_SECONDS, _REST),
]
INSPECT_WINGS = _wing_keys(INSPECT_SECONDS, (0.55, 10.0, 0.0), (1.0, 8.0, 0.0), (1.2, 30.0, -10.0, K.ease_out),
                           (1.5, 6.0, 4.0), (2.2, 10.0, 0.0), (2.6, -30.0, 40.0), (3.5, -34.0, 46.0),
                           (3.75, 30.0, -10.0, K.ease_out), (4.0, -6.0, 4.0))


def _left_at(rig, p: K.Pose, point, forearm) -> K.Pose:
    """The left finger tips at a point of the head (as `_on_head`), the palm toward it."""
    turn = rig.frame(p)[0]
    return V.left_on(rig, p, rig.at(p, "staff", _on_head(*point)), Q.rotate(turn, _FACE), np.asarray(forearm),
                     reach=6.5)


@_streaming(gust=((0.9, 0.0), (1.1, 55.0), (1.3, 40.0), (1.7, 0.0)),
            swirl=((TWIRL_START, 0.0), (TWIRL_START + 0.4 * TWIRL_SECONDS, 830.0), (TWIRL_START + TWIRL_SECONDS, 0.0)))
def inspect(rig, t, dur):
    """The head brought to the face; the left finger sets the pinwheel whirling, then the staff twirls in the hand."""
    p = K.keyframed(INSPECT_BODY, t)
    p = K.add(p, K.pose({"staff": K.spin(rig, 720.0 * K.smooth((t - TWIRL_START) / TWIRL_SECONDS))}))
    p = _head(p, _whirl(t, dur, [(FLICK_AT, 0.16, 1500.0)]), *K.track(INSPECT_WINGS, t))
    ready, struck = (-2.7, 0.5, 1.0), (-1.2, -0.9, 0.35)
    if 0.4 < t < FLICK_AT + 0.45:
        at = V.flow([(0.4, ready), (0.95, ready), (FLICK_AT, struck), (FLICK_AT + 0.45, (-2.6, -3.0, 1.2))], t)
        shown = K.track([(0.4, 0.0), (0.85, 1.0), (FLICK_AT + 0.05, 1.0), (FLICK_AT + 0.45, 0.0)], t)
        p = K.raise_left(p, _left_at(rig, p, at, (-0.72, 0.62, 0.28)), shown)
    return p


ANIMS = K.clips(idle=(IDLE_SECONDS, idle), draw=draw, cast=(CAST_SECONDS, cast), cast_alt=(LEAP_SECONDS, cast_alt),
                recharge=(RECHARGE_SECONDS, recharge), inspect=(INSPECT_SECONDS, inspect))
EVENTS = [("cast", 3, "cast_release"), ("cast_alt", 4, "cast_release")]
