"""Hellfire Censer, the Ashen Covenant's flamethrower: a demon's head of red-lacquered iron, horned and fanged, with a
fire in its mouth. It hangs on a chain from a crook wrought like a devil's tail. The keys move only the hand, the jaw
and the fire; chain, head, earrings and tassel are pendulums simulated in view space, so everything loose lags,
overshoots and swings back. The client holds a channelled spell's cast clip at 35% of its length: there the head is
flung out down-range with its jaw wide open."""

import math
from dataclasses import dataclass

import numpy as np

from .. import models as M, quat as Q
from . import kit as K, paint as X

NAME = "v_hellfire_censer"
CAST_INTERVAL = 0.75        # seconds of the cast clip: the stream itself ticks faster and holds one pose of it
ALT_INTERVAL = 1.2          # seconds between lobbed coals (content/defs/items.gdf)
IDLE_SECONDS = 4.0
CAST_SECONDS = 0.75
CAST_ALT_SECONDS = 1.15
HOLD_SECONDS = 0.35 * CAST_SECONDS  # the pose of the cast clip a running stream keeps
INSPECT_SECONDS = 4.0
WORLD_SCALE = 1.65          # a small thing on a short handle: others see it larger

RECTS = {
    "lid": (0, 512, 512, 192),      # the upper head, twice: u round it (0.5 = front), crown at the top
    "jaw": (0, 704, 512, 128),      # the lower head, lip at the top
    "fire": (0, 832, 256, 128),     # what burns inside, seen through the mouth
    "tongue": (256, 832, 128, 128),  # a tongue of fire, tip at the top
    "tail": (384, 64, 64, 448),     # the crook: iron twisted while hot
    "horn": (448, 64, 64, 256),     # horns and fangs, root at the top
    "tassel": (0, 384, 128, 128),   # silk threads under a knot
}

IRON = X.Tone((70, 62, 76), dark=(42, 34, 48), light=(150, 138, 158), pen=(20, 12, 22))
GOLD = X.Tone((224, 166, 72), dark=(158, 98, 48), light=(255, 228, 150), pen=(78, 34, 24))
LACQUER = X.Tone((176, 34, 40), dark=(116, 18, 36), light=(236, 92, 74), pen=(46, 6, 18))
BONE = X.Tone((236, 218, 186), dark=(186, 150, 130), light=(255, 248, 226), pen=(84, 48, 48))
EMBER, HOT, DEEP = (255, 128, 28), (255, 240, 158), (214, 44, 18)

PALETTE = {
    "wrap": X.Tone((64, 50, 58)), "metal": IRON, "trim": GOLD, "wood": X.Tone((58, 40, 46)),
    "crystal": X.Gem(DEEP, EMBER, HOT), "sleeve": X.Tone((52, 42, 50)),
    "glove": X.Tone((104, 92, 98), light=(146, 132, 136)), "glove_trim": X.Tone((150, 28, 36)),
    "glove_metal": GOLD, "glove_gem": X.Gem(DEEP, EMBER, HOT), "stitch": (226, 178, 140),
    "ink": (40, 12, 22), "ink_glow": (150, 46, 40), "dark": (34, 12, 18),
}

_G = np.asarray(M.VSTAFF_JOINTS[3][2], np.float64)
_D = M.STAFF_DIR
_Y = np.array([0.0, 1.0, 0.0])
_DOWN = -_Y
_FRONT = Q.normalize(_Y * _D[1] - _D)            # from the head toward the player
_LEFT = np.cross(_FRONT, _Y)                     # the screen's left, seen from there
_REACH = Q.normalize(np.array([0.80, 0.0, 0.60]))  # level: the way the crook leans out over the head

# ---- the crook and the chain
_FOOT = _G + _D * 4.7                            # the crook leaves the handle
# The crook's centre line from its foot: (along _REACH, up, radius).
_TAIL = ((-0.10, -0.35, 0.40), (-0.22, 0.45, 0.36), (-0.52, 1.55, 0.31), (-0.62, 2.75, 0.28), (-0.34, 3.95, 0.25),
         (0.45, 4.85, 0.23), (1.45, 5.05, 0.21), (2.30, 4.60, 0.19), (2.72, 3.95, 0.17), (3.12, 3.62, 0.16),
         (3.58, 3.78, 0.14), (3.78, 4.30, 0.11), (3.62, 4.78, 0.08))
_LINKS = 0.50                                    # length of the chain one joint carries: two links
_HANG = _FOOT + _REACH * 3.12 + _Y * 3.42        # the first link's top, in the crook's last bend
_CHAIN = ("chain_1", "chain_2", "chain_3", "head")
_TOP = _HANG + _DOWN * 3.0 * _LINKS              # the joint of the head: the ring on its crown
_SIZE = 0.82                                     # of the head: the depths and radii below are inches before it
_DROP = 2.2 * _SIZE                              # the head's centre of mass under its joint
_LENGTHS = (_LINKS, _LINKS, _LINKS, _DROP)

# ---- the head: (depth under its joint, radius), crown to chin
_BODY = ((0.60, 0.66), (0.72, 0.92), (0.92, 1.20), (1.20, 1.44), (1.60, 1.62), (2.05, 1.68), (2.50, 1.62), (2.90, 1.44),
         (3.25, 1.16), (3.55, 0.82), (3.78, 0.50))
_CROWN, _CORNER, _CHIN = 0.60, 1.98, 3.78        # depths of the crown's edge, the corners of the mouth, the chin
_COLUMNS = 24


def _spot(az: float, out: float, depth: float) -> np.ndarray:
    """A point of the head in view space: azimuth from the front (+ = the screen's right), radius, depth."""
    a = math.radians(az)
    return _TOP + _SIZE * (_DOWN * depth + (_FRONT * math.cos(a) - _LEFT * math.sin(a)) * out)


def _outward(az: float) -> np.ndarray:
    a = math.radians(az)
    return _FRONT * math.cos(a) - _LEFT * math.sin(a)


def _radius(depth):
    return np.interp(depth, [d for d, _ in _BODY], [r for _, r in _BODY])


def _gape(az):
    """How far the mouth is open at an azimuth (0..1): a grin at the front, another at the back."""
    return np.cos(np.radians(az)) ** 2


def _upper_lip(az):
    return _CORNER + 0.34 * _gape(az) ** 1.5


def _lower_lip(az):
    return _CORNER + 0.03 + 0.96 * _gape(az) ** 1.2


# What dangles from the head: joint, parent, where, the length of its pendulum.
_DANGLES = (("tassel", "jaw", _spot(0.0, 0.0, 4.05), 0.9), ("ring_l", "head", _spot(-90.0, 1.86, _CORNER), 0.5),
            ("ring_r", "head", _spot(90.0, 1.86, _CORNER), 0.5))
JOINTS = [("chain_1", "staff", tuple(_HANG)), ("chain_2", "chain_1", tuple(_HANG + _DOWN * _LINKS)),
          ("chain_3", "chain_2", tuple(_HANG + _DOWN * 2.0 * _LINKS)), ("head", "chain_3", tuple(_TOP)),
          ("jaw", "head", tuple(_spot(0.0, 0.0, _CORNER))), ("flame", "head", tuple(_spot(0.0, 0.0, 0.9))),
          *((name, parent, tuple(at)) for name, parent, at, _ in _DANGLES)]


# ---- the model ----

def _handle(s) -> None:
    """The wound grip between a clawed pommel and the ferrule the tail grows out of."""
    s.wrap(-2.7, 2.6, 0.58)
    s.lathe([(-4.6, 0.0), (-4.2, 0.16), (-3.7, 0.30), (-3.45, 0.62), (-3.05, 0.74), (-2.75, 0.62), (-2.55, 0.50)],
            "metal", sides=14)
    s.lathe([(-2.85, 0.62), (-2.75, 0.78), (-2.6, 0.78), (-2.5, 0.60)], "trim", sides=14, upto=1)
    s.lathe([(2.45, 0.56), (2.55, 0.78), (2.75, 0.84), (2.95, 0.72), (3.05, 0.58)], "trim")
    s.lathe([(2.95, 0.60), (3.3, 0.70), (3.9, 0.62), (4.5, 0.50), (4.9, 0.36)], "metal", caps=(None, "cap_metal"))
    for k in range(4):  # iron leaves that clasp the root of the tail
        az = 90.0 * k + 45.0
        s.blade([s.at(3.0, 0.62, az), s.at(3.8, 0.86, az), s.at(4.7, 0.62, az), s.at(5.3, 0.66, az)],
                [0.24, 0.38, 0.22, 0.0], 0.14, "metal", face=s.radial(az), upto=1)


def _tail_at(k: int) -> np.ndarray:
    along, up, _ = _TAIL[k]
    return _FOOT + _REACH * along + _Y * up


def _tail(s) -> None:
    """The crook: a devil's tail of twisted iron with thorns down its back and a spade for a tip."""
    across = np.cross(_REACH, _Y)
    path = [_tail_at(k) for k in range(len(_TAIL))]
    s.sweep(path, [t[2] for t in _TAIL], "tail", "staff", sides=8, up=across)
    for k, length in ((2, 0.55), (3, 0.62), (4, 0.62), (5, 0.52)):
        before, after = _tail_at(k - 1), _tail_at(k + 1)
        along = Q.normalize(after - before)
        out = np.cross(along, across)
        out = out if float(out @ _REACH) < 0.0 or k > 4 else -out
        root = path[k] + out * _TAIL[k][2] * 0.6
        s.blade([root - along * 0.10, root + out * 0.55 * length - along * 0.02, root + out * length + along * 0.32],
                [0.22, 0.12, 0.0], 0.18, "metal", face=across, upto=1)
    s.torus(path[1], path[2] - path[0], 0.40, (0.10, 0.14), "trim", steps=20, upto=1)
    s.torus(path[7], path[8] - path[6], 0.24, (0.07, 0.10), "trim", steps=16, upto=1)
    tip = path[-1]
    up = Q.normalize(Q.normalize(path[-1] - path[-2]) + _Y * 0.6)
    s.blade([tip - up * 0.10, tip + up * 0.12, tip + up * 0.42, tip + up * 1.05], [0.05, 0.42, 0.34, 0.0], 0.20,
            "metal", face=across)


def _chain(s) -> None:
    """Two links to each joint of the chain."""
    for name in _CHAIN[:3]:
        top = s.rig.pos(name)
        s.chain([top, top + _DOWN * _LINKS], 0.20, 0.055, "trim", name, upto=1)
        if s.lod == 2:  # far away the links are one rod
            s.sweep([top, top + _DOWN * _LINKS], 0.09, "trim", name, sides=4)


def _wall(s, rect: str, joint: str, edge_above, edge_below) -> None:
    """A wall of the head round the whole circle, between two edges given as depths over the azimuth."""
    rows = []
    for i in range(6):
        share, points = i / 5.0, []
        for k in range(_COLUMNS):
            az = 360.0 * k / _COLUMNS - 180.0
            depth = float(edge_above(az) + (edge_below(az) - edge_above(az)) * share)
            points.append(_spot(az, float(_radius(depth)), depth))
        rows.append((share, points))
    s.grid(rows, rect, joint, outward=_spot(0.0, 0.0, 2.1), closed=True)


def _lip(s, joint: str, edge, thick: float) -> None:
    """The rolled rim of the mouth."""
    ring = [_spot(az, float(_radius(edge(az))) + 0.03, float(edge(az))) for az in np.linspace(-180.0, 180.0, 21)]
    s.sweep(ring, thick, "trim", joint, sides=4, up=_Y, cap_start=False, cap_end=False)


def _fang(s, joint: str, az: float, edge, length: float, width: float) -> None:
    """A tooth on a lip: length > 0 hangs down, < 0 stands up."""
    depth = float(edge(az))
    root = _spot(az, float(_radius(depth)) - 0.02, depth - math.copysign(0.08, length))
    tip = _spot(az * 0.94, float(_radius(depth)) + 0.10, depth + length)
    s.sweep([root, root * 0.45 + tip * 0.55 + _outward(az) * 0.05, tip], [width, width * 0.72, 0.0], "horn", joint,
            sides=4, v=(0.05, 0.5), cap_end=False, upto=1 if abs(length) > 0.3 else 0)


def _face(s, turn: float) -> None:
    """Brows of iron over the painted eyes, a ridge between them, fangs: at the front and (turn = 180) at the back."""
    for side in (-1.0, 1.0):
        brow = [_spot(turn + side * az, float(_radius(d)) + lift, d) for az, d, lift in
                ((5.0, 1.62, 0.06), (18.0, 1.38, 0.14), (36.0, 1.08, 0.16), (54.0, 0.80, 0.30), (66.0, 0.42, 0.62))]
        s.blade(brow, [0.10, 0.17, 0.19, 0.15, 0.0], 0.26, "metal", "head",
                face=_outward(turn + side * 30.0) + _Y * 0.5)
        for az, length, width in ((9.0, 0.24, 0.10), (22.0, 0.30, 0.11), (37.0, 0.66, 0.15), (51.0, 0.26, 0.09)):
            _fang(s, "head", turn + side * az, _upper_lip, length, width)
        for az, length, width in ((14.0, 0.26, 0.10), (28.0, 0.52, 0.14), (44.0, 0.26, 0.10)):
            _fang(s, "jaw", turn + side * az, _lower_lip, -length, width)
    ridge = [_spot(turn, float(_radius(d)) + lift, d) for d, lift in ((0.72, 0.03), (1.05, 0.10), (1.45, 0.14),
                                                                      (1.86, 0.02))]
    s.blade(ridge, [0.10, 0.20, 0.15, 0.0], 0.24, "trim", "head", face=_outward(turn))


def _horns(s) -> None:
    """Two great horns that sweep out, up and in again beside the chain, each in a gold collar."""
    for side in (-1.0, 1.0):
        path = [_spot(side * az, out, depth) for az, out, depth in
                ((72.0, 1.05, 1.25), (74.0, 1.62, 1.02), (76.0, 2.18, 0.62), (74.0, 2.48, 0.00), (68.0, 2.40, -0.68),
                 (60.0, 2.02, -1.28), (52.0, 1.66, -1.62))]
        s.sweep(path, [0.42, 0.40, 0.34, 0.27, 0.19, 0.10, 0.0], "horn", "head", sides=8, up=_outward(side * 74.0))
        s.torus(path[1], path[2] - path[0], 0.35, (0.10, 0.13), "trim", "head", steps=20, upto=1)


def _crown(s) -> None:
    """The smoke hole: a gold band with a ring of iron points round it, a bow over it that the chain holds."""
    s.lathe([(-0.74, 0.86), (-0.66, 1.00), (-0.54, 0.98), (-0.44, 0.80), (-0.46, 0.60)], "trim", "head", base=_TOP,
            axis=_Y, sides=20)
    s.lathe([(-0.62, 0.66), (-0.58, 0.0)], "glow", "head", base=_TOP, axis=_Y, sides=12, upto=1)
    for k in range(8):
        az = 45.0 * k + 22.5
        s.blade([_spot(az, 0.86, 0.62), _spot(az, 0.98, 0.34), _spot(az, 0.92, -0.06)], [0.15, 0.17, 0.0], 0.10,
                "metal", "head", face=_outward(az), upto=1)
    s.torus(_spot(0.0, 0.0, 0.55), _FRONT, 0.42, 0.075, "metal", "head", front=_Y, arc=(-100.0, 100.0), steps=24)
    s.torus(_TOP, _LEFT, 0.17, 0.06, "trim", "head", steps=14, upto=1)


def _hinges(s) -> None:
    """Gold bosses at the corners of the mouth; from each hangs an earring with a drop of fire."""
    for side, joint in ((-1.0, "ring_l"), (1.0, "ring_r")):
        out = _outward(side * 90.0)
        s.lathe([(-0.10, 0.36), (0.06, 0.38), (0.12, 0.26), (0.20, 0.26), (0.30, 0.0)], "trim", "head", sides=14,
                base=_spot(side * 90.0, 1.66, _CORNER), axis=out)
        at = s.rig.pos(joint)
        s.torus(at + _DOWN * 0.24, out, 0.24, 0.05, "trim", joint, steps=18, upto=1)
        s.lathe([(0.44, 0.0), (0.50, 0.13), (0.58, 0.13), (0.62, 0.05)], "trim", joint, sides=8, base=at, axis=_DOWN,
                upto=0)
        s.cut(at + _DOWN * 0.90, _DOWN, 0.15, 0.66, "crystal", joint, sides=6, waist=0.5, crown=0.7, upto=1)


def _jaw(s) -> None:
    """The lower head with an iron goatee, spikes at the corners of the jaw and the tassel under it."""
    _wall(s, "jaw", "jaw", _lower_lip, lambda az: _CHIN)
    _lip(s, "jaw", _lower_lip, 0.075)
    s.lathe([(-_SIZE * d, _SIZE * r) for d, r in ((4.12, 0.0), (4.06, 0.22), (3.95, 0.30), (3.86, 0.60), (3.74, 0.64),
                                                   (3.66, 0.56))], "trim", "jaw", base=_TOP, axis=_Y, sides=16)
    for az, depth, length in ((0.0, 3.22, 0.62), (180.0, 3.22, 0.62), (58.0, 2.78, 0.5), (-58.0, 2.78, 0.5),
                              (122.0, 2.78, 0.5), (-122.0, 2.78, 0.5)):
        r = float(_radius(depth))
        s.sweep([_spot(az, r - 0.08, depth), _spot(az, r + 0.30, depth + 0.12), _spot(az, r + length, depth + 0.42)],
                [0.19, 0.12, 0.0], "metal", "jaw", sides=6, cap_end=False, upto=1)
    knot = s.rig.pos("tassel")
    s.lathe([(0.0, 0.05), (0.10, 0.05), (0.16, 0.17), (0.30, 0.20), (0.40, 0.12), (0.46, 0.17), (0.80, 0.25),
             (1.25, 0.31), (1.55, 0.27)], "tassel", "tassel", sides=14, base=knot, axis=_DOWN, v=(0.0, 1.0),
            caps=(None, "dark"))


def _fire(s) -> None:
    """The fire inside, and the tongues that lick out of the crown (they rise when the censer belches)."""
    with s.no_outline():
        s.lathe([(-_SIZE * d, _SIZE * r) for d, r in ((3.3, 0.6), (3.0, 1.06), (2.6, 1.30), (2.0, 1.40), (1.5, 1.30))],
                "fire", "head", base=_TOP, axis=_Y, sides=20)
        s.lathe([(-_SIZE * 3.10, _SIZE * 1.24), (-_SIZE * 3.02, _SIZE * 0.7), (-_SIZE * 2.96, 0.0)], "fire", "jaw",
                base=_TOP, axis=_Y, sides=16, v=(0.35, 1.0), upto=1)
    centre = s.rig.pos("flame")
    for az, high, wide in ((20.0, 1.55, 0.36), (140.0, 1.25, 0.30), (255.0, 1.35, 0.32)):
        out = _outward(az)
        turn = np.cross(_Y, out)
        path = [centre + out * r + _Y * y + turn * b for r, y, b in
                ((0.10, -0.55, 0.0), (0.20, 0.0, 0.05), (0.26, 0.45 * high, -0.08), (0.18, 0.75 * high, 0.05),
                 (0.24, high, -0.10))]
        s.blade(path, [0.3 * wide, wide, 0.8 * wide, 0.4 * wide, 0.0], 0.16, "tongue", "flame", face=out, v=(1.0, 0.0),
                upto=1)


def build(s):
    """The object in the hand; returns the focus tip: where the head is while a stream runs."""
    _handle(s)
    _tail(s)
    _chain(s)
    _crown(s)
    _wall(s, "lid", "head", lambda az: _CROWN, _upper_lip)
    _lip(s, "head", _upper_lip, 0.085)
    _face(s, 0.0)
    _face(s, 180.0)
    _horns(s)
    _hinges(s)
    _jaw(s)
    _fire(s)
    held = cast(s.rig, HOLD_SECONDS, CAST_SECONDS)
    turn, at = s.rig.frame(held)
    mouth = s.rig.at(held, "head", _spot(0.0, 0.0, 2.4))
    return Q.rotate(Q.conj(turn), mouth - at)


# ---- the paint ----

def paint(atlas, rng) -> None:
    """A lacquered demon's mask, its fire, bone, twisted iron and silk."""
    _paint_lid(atlas)
    _paint_jaw(atlas)
    _paint_fire(atlas, rng)
    _paint_horn(atlas)
    u, v = K.uv(atlas, "tail")
    turn = (v * 26.0 + u * 2.0) % 1.0
    iron = X.mix(X.flat(u, IRON.base), IRON.dark, X.edge(turn, 0.56, 0.04))
    iron = X.mix(iron, IRON.light, X.edge(turn, 0.14, 0.04) * X.edge(-turn, -0.30, 0.04) * (np.abs(u - 0.45) < 0.33))
    atlas.put("tail", X.mix(iron, IRON.pen, X.edge(-np.abs(turn - 0.94), -0.05, 0.03)), spec=0.5, detail=0.5)
    u, v = K.uv(atlas, "tongue")
    heat = v - 0.75 * np.abs(u - 0.5) * 2.0 + 0.05 * np.sin(v * 24.0)
    img = X.mix(X.flat(u, DEEP), EMBER, X.edge(heat, -0.10, 0.01))
    img = X.mix(X.mix(img, (255, 190, 66), X.edge(heat, 0.24, 0.01)), HOT, X.edge(heat, 0.50, 0.01))
    atlas.put("tongue", img, spec=0.0, illum=1.0, detail=0.5)
    u, v = K.uv(atlas, "tassel")
    thread = np.abs(((u * 14.0 + 0.4 * np.sin(v * 9.0)) % 1.0) - 0.5)
    silk = X.mix(X.flat(u, LACQUER.base), LACQUER.dark, X.edge(thread, 0.34, 0.05))
    silk = X.mix(silk, LACQUER.light, X.edge(-thread, -0.10, 0.05) * (v > 0.36) * (v < 0.62))
    silk = X.mix(silk, X.metal(u, v, GOLD, lines=False), X.edge(-np.abs(v - 0.27), -0.045, 0.004))
    atlas.put("tassel", silk, spec=0.0, detail=0.5)


def _face_inches(u):
    """Inches along the head's girth from the middle of the nearer face, + toward the screen's right."""
    return (((u * 2.0 + 0.5) % 1.0) - 0.5) * math.pi * 1.62


def _paint_lid(atlas) -> None:
    """The mask: slanted burning eyes under a heavy shadow, scowling folds, gold inlay on the temples."""
    u, v = K.uv(atlas, "lid")
    x = np.abs(_face_inches(u))
    depth = _CROWN + v * (_upper_lip((u - 0.5) * 360.0) - _CROWN)
    img = X.flat(u, LACQUER.base)
    img = X.mix(img, LACQUER.dark, X.edge(x + 0.35 * np.sin(depth * 2.6), 1.62, 0.02))
    img = X.mix(img, LACQUER.dark, X.stroke(x, depth, [(0.0, 1.62), (0.45, 1.50), (1.35, 0.98)], [0.50, 0.62, 0.05]))
    for points, widths in (([(0.30, 0.78), (0.58, 0.96)], [0.05, 0.16]), ([(0.72, 0.80), (0.86, 0.90)], [0.03, 0.08])):
        img = X.mix(img, LACQUER.light, X.stroke(x, depth, points, widths))
    for points, widths in (([(0.16, 1.90), (0.42, 1.98), (0.80, 1.90), (1.22, 1.62)], [0.0, 0.05, 0.06, 0.0]),
                           ([(1.02, 1.98), (1.34, 1.78), (1.52, 1.48)], [0.0, 0.05, 0.0]),
                           ([(0.0, 1.20), (0.12, 1.62), (0.05, 2.05)], [0.03, 0.05, 0.02])):
        img = X.mix(img, LACQUER.pen, X.stroke(x, depth, points, widths))
    socket = X.stroke(x, depth, [(0.18, 1.80), (0.48, 1.70), (0.84, 1.46), (1.14, 1.10)], [0.12, 0.46, 0.44, 0.06])
    eye = X.stroke(x, depth, [(0.25, 1.80), (0.50, 1.71), (0.82, 1.49), (1.04, 1.22)], [0.03, 0.30, 0.29, 0.0])
    heart = X.stroke(x, depth, [(0.40, 1.78), (0.58, 1.71), (0.78, 1.57)], [0.03, 0.15, 0.05])
    img = X.mix(X.mix(X.mix(img, LACQUER.pen, socket), EMBER, eye), HOT, heart)
    side = np.abs(x - 2.05)
    vents = X.edge(0.10 - np.abs(side - 0.20) - 0.35 * np.maximum(np.abs(depth - 1.52) - 0.18, 0.0), 0.0, 0.01)
    frame = X.edge(0.17 - np.abs(side - 0.20) - 0.35 * np.maximum(np.abs(depth - 1.52) - 0.18, 0.0), 0.0, 0.01)
    img = X.mix(X.mix(img, GOLD.base, frame), EMBER, vents)
    atlas.put("lid", img, spec=0.45, detail=0.5)
    masks = atlas.masks("lid")
    masks[..., 1] = np.maximum(eye, vents)
    masks[..., 0] *= 1.0 - np.maximum(socket, frame)


def _paint_jaw(atlas) -> None:
    """The chin: folds round the mouth, a riveted iron band, a dark throat."""
    u, v = K.uv(atlas, "jaw")
    x = np.abs(_face_inches(u))
    lip = _lower_lip((u - 0.5) * 360.0)
    depth = lip + v * (_CHIN - lip)
    img = X.flat(u, LACQUER.base)
    img = X.mix(img, LACQUER.dark, X.edge(x + 0.25 * np.sin(depth * 3.0), 1.45, 0.02))
    img = X.mix(img, LACQUER.dark, X.edge(depth, 3.12, 0.01))
    img = X.mix(img, LACQUER.light, X.stroke(x, depth, [(0.35, 3.02), (0.62, 2.94), (0.95, 2.74)], [0.0, 0.10, 0.0]))
    for points, widths in (([(0.20, 3.08), (0.55, 3.02), (0.98, 2.80), (1.30, 2.42)], [0.0, 0.045, 0.05, 0.0]),
                           ([(1.36, 2.72), (1.62, 2.30)], [0.05, 0.0])):
        img = X.mix(img, LACQUER.pen, X.stroke(x, depth, points, widths))
    band = X.edge(-np.abs(depth - 3.40), -0.13, 0.006)
    iron = X.mix(X.flat(u, IRON.base), IRON.light, X.edge(-np.abs(depth - 3.35), -0.035, 0.006))
    rivet = X.edge(-np.hypot((((u * 24.0) % 1.0) - 0.5) * 0.30, depth - 3.41), -0.05, 0.006)
    img = X.mix(img, LACQUER.pen, X.edge(-np.abs(depth - 3.40), -0.165, 0.006))
    img = X.mix(X.mix(img, iron, band), GOLD.base, rivet)
    atlas.put("jaw", img, spec=0.45, detail=0.5)


def _paint_fire(atlas, rng) -> None:
    """White heat at the bottom of the mouth, tongues of orange and red above it."""
    u, v = K.uv(atlas, "fire")
    img = X.flat(u, HOT)
    for colour, base, high, count in (((255, 190, 66), 0.62, 0.20, 11), (EMBER, 0.44, 0.20, 9), (DEEP, 0.26, 0.16, 8),
                                      ((108, 16, 20), 0.12, 0.10, 7)):
        x = u * count + rng.uniform(0.0, 1.0)
        tooth = np.abs(((x + 0.18 * np.sin(v * 20.0)) % 1.0) - 0.5) * 2.0
        size = 0.6 + 0.4 * np.sin(np.floor(x) * 2.3)
        img = X.mix(img, colour, X.edge(base + high * (tooth - 0.5) * size - v, 0.0, 0.006))
    atlas.put("fire", img, spec=0.0, illum=1.0, detail=0.5)


def _paint_horn(atlas) -> None:
    """Bone with rings that crowd toward a charred tip."""
    u, v = K.uv(atlas, "horn")
    img = X.mix(X.flat(u, BONE.base), BONE.dark, X.edge(u + 0.04 * np.sin(v * 40.0), 0.60, 0.01) * (u < 0.93))
    img = X.mix(img, BONE.light, X.edge(u, 0.20, 0.01) * X.edge(-u, -0.32, 0.01))
    ring = ((v * 1.5) ** 1.35 * 9.0 + 0.35 * np.sin(u * 6.28)) % 1.0
    img = X.mix(img, BONE.pen, X.edge(-np.abs(ring - 0.5), -0.075, 0.03) * (v < 0.74) * (v > 0.06))
    char = v + 0.05 * np.abs(((u * 5.0) % 1.0) - 0.5) * 2.0
    img = X.mix(img, (96, 28, 34), X.edge(char, 0.72, 0.004))
    img = X.mix(img, IRON.pen, X.edge(char, 0.80, 0.004))
    atlas.put("horn", img, spec=0.2, detail=0.5)


# ---- the pendulums ----

_GRAVITY = 300.0                        # in/s^2: slower than life, so the head looks heavy
_STEP = 1.0 / 480.0
_INV_MASS = (0.0, 3.0, 3.0, 2.0, 1.0)   # the hook (driven), the links, the head's ring, the head
_STIFF = (0.0, 0.35, 0.35, 0.12)        # how hard a joint straightens its chain (per iteration)
_CLEAR = 2.0                            # the head's radius and the crook's
_DOWNRANGE = Q.normalize(np.array([-0.16, 0.0, 1.0]))  # the way the head is flung
_STILL = ((0.0, 0.0),)                  # a track that stays at 0


@dataclass(frozen=True)
class Swing:
    """A one-shot clip: the hand's keys(rig), and tracks [(time, value), ...]: the head's twist about its chain
    (degrees), where the fire drives it (degrees from hanging to straight down-range) and how hard (1/s, 0 = it swings
    free), the jaw's drop and the flames' rise (inches), the air's drag (1/s)."""
    hand: object
    twist: tuple = _STILL
    aim: tuple = _STILL
    drive: tuple = _STILL
    jaw: tuple = _STILL
    flame: tuple = _STILL
    drag: tuple = ((0.0, 2.5),)
    catch: float = 0.25     # seconds at the end in which it eases onto idle's first frame
    hanging: bool = False   # starts with the chain hanging still (draw) rather than in idle's first frame


def _turned(direction, twist: float) -> np.ndarray:
    """View-space rotation of what hangs along `direction`, twisted about it."""
    return Q.mul(Q.between(_DOWN, direction), Q.axis_angle(_DOWN, twist))


def _unit(v) -> np.ndarray:
    return v / np.linalg.norm(v, axis=-1, keepdims=True)


def _constrain(x) -> None:
    """A chain only pulls: its links may bunch up but not stretch; the head is rigid."""
    w = _INV_MASS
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


def _keep_off(rig, hand, x) -> None:
    """Pushes the head out of the handle and of the crook's stem."""
    bones = [rig.at(hand, "staff", p) for p in (_G - _D * 4.4, _FOOT, _tail_at(4))]
    for a, b in zip(bones, bones[1:]):
        u = min(1.0, max(0.0, float((x[4] - a) @ (b - a)) / float((b - a) @ (b - a))))
        off = x[4] - (a + (b - a) * u)
        dist = float(np.linalg.norm(off))
        if dist < _CLEAR:
            x[4] += off * (_CLEAR / dist - 1.0)


def _anchors(x, twist: float, jaw: float) -> list:
    """Where the earrings and the tassel hang when the chain's points are x."""
    down = _unit(x[4] - x[3])
    turn = _turned(down, twist)
    return [x[3] + Q.rotate(turn, at - _TOP) + down * (jaw if parent == "jaw" else 0.0)
            for _, parent, at, _ in _DANGLES]


def _simulate(rig, swing: Swing, dur: float) -> np.ndarray:
    """Directions of the chain's four segments and of what dangles, at every step."""
    keys = swing.hand(rig)
    dirs = np.tile(_DOWN, (4 + len(_DANGLES), 1)) if swing.hanging else _idle_dirs(0.0)
    chain = np.cumsum(dirs[:4] * np.array(_LENGTHS)[:, None], axis=0)
    x = rig.at(keys[0][1], "staff", _HANG) + np.concatenate([[np.zeros(3)], chain])
    twist = K.track(swing.twist, 0.0)
    loose = [a + d * length for a, d, (*_, length) in zip(_anchors(x, twist, 0.0), dirs[4:], _DANGLES)]
    prev, before, out = x.copy(), [p.copy() for p in loose], [dirs]
    reach = sum(_LENGTHS)
    for i in range(1, math.ceil(dur / _STEP) + 1):
        t = i * _STEP
        hand = K.keyframed(keys, t)
        keep, drive = math.exp(-K.track(swing.drag, t) * _STEP), K.track(swing.drive, t)
        fall = _DOWN * (_GRAVITY * _STEP * _STEP)
        nxt = x + (x - prev) * keep * math.exp(-2.0 * drive * _STEP) + fall
        aim = math.radians(K.track(swing.aim, t))
        goal = x[0] + (_DOWN * math.cos(aim) + _DOWNRANGE * math.sin(aim)) * reach
        nxt[4] += (goal - x[4]) * (drive * _STEP) ** 2
        nxt[0] = rig.at(hand, "staff", _HANG)
        _constrain(nxt)
        _keep_off(rig, hand, nxt)
        prev, x = x, nxt
        ends = []
        for k, anchor in enumerate(_anchors(x, K.track(swing.twist, t), K.track(swing.jaw, t))):
            way = _unit(loose[k] + (loose[k] - before[k]) * keep + fall - anchor)
            ends.append((anchor + way * _DANGLES[k][3], way))
        before, loose = loose, [end for end, _ in ends]
        out.append(np.concatenate([_unit(x[1:] - x[:-1]), [way for _, way in ends]]))
    return np.array(out)


_RUNS: dict = {}  # swing -> simulated directions: a clip is sampled many times


def _hang(rig, hand, dirs, twist: float, jaw: float, flame: float) -> K.Pose:
    """The hand's pose with everything that hangs turned to point along dirs (view space)."""
    rot, move = dict(hand[0]), dict(hand[1])
    parent = rig.frame(hand)[0]
    for k, name in enumerate(_CHAIN):
        world = _turned(dirs[k], twist * (k + 1) / len(_CHAIN))
        rot[name] = Q.mul(Q.conj(parent), world)
        parent = world
    for (name, *_), d in zip(_DANGLES, dirs[4:]):
        rot[name] = Q.mul(Q.conj(parent), _turned(d, twist))
    move["jaw"], move["flame"] = (0.0, -jaw, 0.0), (0.0, flame, 0.0)
    return rot, move


def _one_shot(rig, swing: Swing, t: float, dur: float) -> K.Pose:
    """A one-shot clip: the hand's keys, the simulated pendulums, the catch into idle's first frame."""
    if swing not in _RUNS:
        _RUNS[swing] = _simulate(rig, swing, dur)
    run = _RUNS[swing]
    f = min(t / _STEP, len(run) - 1.0)
    i = min(int(f), len(run) - 2)
    dirs = _unit(run[i] + (run[i + 1] - run[i]) * (f - i))
    twist, home = K.track(swing.twist, t), _idle_twist(0.0)
    s = K.smooth((t - (dur - swing.catch)) / swing.catch)
    dirs = _unit(dirs + (_idle_dirs(0.0) - dirs) * s)
    home += 360.0 * round((twist - home) / 360.0)  # a whole turn ends where it began
    return _hang(rig, K.keyframed(swing.hand(rig), t), dirs, twist + (home - twist) * s, K.track(swing.jaw, t),
                 K.track(swing.flame, t) + _flicker(t) * (1.0 - s) + _flicker(0.0) * s)


# ---- the clips ----

_FACING = 8.0  # degrees the head is turned to look at the player
_HOLD = K.pose({"hand_r": Q.chain(Q.rx(-6.0), Q.ry(-5.0))}, {"root": (-1.5, 0.3, 0.4)})


def _held(rot=None, move=None) -> K.Pose:
    """A key of the hand, relative to the way the censer is held."""
    return K.add(_HOLD, K.pose(rot, move))


def _idle_hand(t: float) -> K.Pose:
    return K.add(_HOLD, K.breathe(t, IDLE_SECONDS, lift=0.10, pitch=0.5, yaw=0.35))


def _idle_dirs(t: float) -> np.ndarray:
    """Everything that hangs swaying slowly in a leaning ellipse, each link a little later than the one above."""
    w = 2.0 * math.pi * 3.0 * t / IDLE_SECONDS
    dirs = []
    for k, late in enumerate((0.0, 0.12, 0.24, 0.40, 1.5, 1.3, 1.1)):
        fore, side = 2.2 * math.cos(w - late), 2.0 * math.sin(w - late + 0.5)
        size = 1.0 if k < 4 else 2.2
        dirs.append(Q.rotate(Q.chain(Q.rz(side * size), Q.rx(fore * size)), _DOWN))
    return np.array(dirs)


def _idle_twist(t: float) -> float:
    return _FACING + 7.0 * K.wave(t, IDLE_SECONDS, 0.1)


def _flicker(t: float) -> float:
    return 0.07 * K.wave(t, 0.5) + 0.05 * K.wave(t, 0.8, 0.3)


def idle(rig, t, dur):
    """The head sways on its chain and looks about; its jaw breathes with the fire."""
    jaw = 0.05 + 0.05 * K.wave(t, dur / 2.0, 0.6)
    return _hang(rig, _idle_hand(t), _idle_dirs(t), _idle_twist(t), jaw, _flicker(t))


_REST_JAW = 0.05 + 0.05 * math.sin(2.0 * math.pi * 0.6)


def _draw_hand(rig):
    low = K.pose({"root": Q.chain(Q.rx(24.0), Q.rz(-14.0)), "hand_r": Q.rx(14.0)}, {"root": (-2.6, -7.0, -2.0)})
    high = _held({"root": Q.chain(Q.rx(-2.5), Q.rz(3.0)), "hand_r": Q.rx(-5.0)}, {"root": (0.3, 0.7, 0.3)})
    sag = _held({"root": Q.rx(0.8), "hand_r": Q.rx(1.5)}, {"root": (0.0, -0.22, 0.0)})
    return [(0.0, low), (0.24, high, K.ease_out), (0.38, sag), (K.DEPLOY_SECONDS, _idle_hand(0.0))]


_DRAW = Swing(_draw_hand, twist=((0.0, 95.0), (0.36, _FACING - 9.0, K.ease_out), (0.5, _FACING)),
              jaw=((0.0, 0.0), (0.22, 0.0), (0.30, 0.42, K.ease_out), (0.40, 0.0, K.ease_in), (0.44, 0.09),
                   (0.5, _REST_JAW)),
              flame=((0.0, -0.5), (0.22, -0.4), (0.31, 0.75, K.ease_out), (0.46, 0.0)),
              drive=((0.0, 24.0), (0.2, 14.0), (0.3, 6.0)), catch=0.16, hanging=True)


def draw(rig, t, dur):
    """Swung up from below; the head turns to the player, snaps its jaw and catches fire."""
    return _one_shot(rig, _DRAW, t, dur)


def _cast_hand(rig):
    cock = _held({"root": Q.rx(-1.0), "arm_r": Q.rx(-1.5), "hand_r": Q.chain(Q.rx(-4.5), Q.ry(-3.0))},
                 {"root": (-0.3, 0.1, -0.9)})
    whip = _held({"root": Q.rx(1.0), "arm_r": Q.rx(1.0), "hand_r": Q.chain(Q.rx(6.0), Q.ry(2.0))},
                 {"root": (0.3, 0.3, 2.0)})
    brace = _held({"root": Q.rx(0.4), "hand_r": Q.rx(4.0)}, {"root": (-0.2, 0.2, 1.2)})
    haul = _held({"root": Q.rx(-1.0), "hand_r": Q.rx(-5.0)}, {"root": (-0.1, 0.2, -0.7)})
    sag = _held({"root": Q.rx(0.6), "hand_r": Q.rx(1.5)}, {"root": (0.0, -0.18, 0.1)})
    return [(0.0, _idle_hand(0.0)), (0.045, cock, K.ease_out), (0.10, whip, K.ease_in), (0.17, brace, K.ease_out),
            (0.30, brace), (0.41, haul), (0.57, sag), (CAST_SECONDS, _idle_hand(0.0))]


_CAST = Swing(_cast_hand, twist=((0.0, _FACING), (0.2, 0.0), (0.3, 0.0), (0.6, _FACING)),
              aim=((0.0, 0.0), (0.045, -22.0, K.ease_out), (0.092, 74.0, K.ease_in), (0.17, 36.0), (0.30, 42.0)),
              drive=((0.0, 20.0), (0.04, 130.0), (0.27, 90.0), (0.31, 0.0)),
              jaw=((0.0, _REST_JAW), (0.05, 0.0), (0.10, 0.85, K.ease_out), (0.30, 0.80), (0.37, 0.0, K.ease_in),
                   (0.43, 0.20, K.ease_out), (0.50, 0.0, K.ease_in), (0.75, _REST_JAW)),
              flame=((0.0, 0.0), (0.05, -0.3), (0.11, 1.0, K.ease_out), (0.30, 0.8), (0.46, -0.1), (0.7, 0.0)),
              drag=((0.0, 2.0), (0.33, 1.0), (0.6, 4.0)), catch=0.2)


def cast(rig, t, dur):
    """A flail's blow: cocked, whipped down-range, the head held out by its own fire (the pose a stream keeps), then
    hauled back with its jaw clapping shut."""
    return _one_shot(rig, _CAST, t, dur)


def _cast_alt_hand(rig):
    dip = _held({"root": Q.rx(1.5), "arm_r": Q.rx(3.0), "hand_r": Q.chain(Q.rx(6.0), Q.ry(-4.0))},
                {"root": (-0.5, -0.8, -1.2)})
    scoop = _held({"root": Q.rx(-2.5), "arm_r": Q.rx(-2.0), "hand_r": Q.chain(Q.rx(-4.0), Q.ry(4.0))},
                  {"root": (0.5, 0.2, 1.8)})
    follow = _held({"root": Q.rx(-1.5), "arm_r": Q.rx(-2.0), "hand_r": Q.chain(Q.rx(-4.5), Q.ry(3.0))},
                   {"root": (0.4, 0.2, 0.9)})
    give = _held({"root": Q.rx(1.2), "hand_r": Q.rx(4.0)}, {"root": (0.0, -0.45, 0.2)})
    lift = _held({"root": Q.rx(-0.5), "hand_r": Q.rx(-1.5)}, {"root": (0.0, 0.15, 0.0)})
    return [(0.0, _idle_hand(0.0)), (0.07, dip, K.ease_out), (0.16, scoop, K.ease_in), (0.32, follow, K.ease_out),
            (0.56, give), (0.82, lift), (CAST_ALT_SECONDS, _idle_hand(0.0))]


_CAST_ALT = Swing(_cast_alt_hand, twist=((0.0, _FACING), (0.2, _FACING + 20.0), (0.6, _FACING - 14.0), (1.0, _FACING)),
                  aim=((0.0, 0.0), (0.07, -38.0, K.ease_out), (0.20, 112.0)),
                  drive=((0.0, 25.0), (0.05, 80.0), (0.20, 80.0), (0.25, 0.0)),
                  jaw=((0.0, _REST_JAW), (0.07, 0.0), (0.14, 0.95, K.ease_out), (0.22, 0.6), (0.29, 0.0, K.ease_in),
                       (0.36, 0.24, K.ease_out), (0.44, 0.0, K.ease_in), (1.0, _REST_JAW)),
                  flame=((0.0, 0.0), (0.08, -0.4), (0.15, 0.95, K.ease_out), (0.34, -0.5), (0.62, 0.15), (0.9, 0.0)),
                  drag=((0.0, 1.5), (0.45, 2.0), (0.8, 5.0)), catch=0.35)


def cast_alt(rig, t, dur):
    """A lob: the hand dips and scoops, the head swings high, spits its coal at the top and comes round heavily."""
    return _one_shot(rig, _CAST_ALT, t, dur)


def _inspect_hand(rig):
    near = _held({"root": Q.ry(3.0), "arm_r": Q.rx(-6.0), "hand_r": Q.chain(Q.rx(-4.0), Q.rz(-7.0))},
                 {"root": (-0.5, 0.2, -3.0)})
    tug = K.add(near, K.pose({"hand_r": Q.chain(Q.rx(-5.0), Q.rz(-4.0))}, {"root": (0.0, 0.45, 0.0)}))
    lean = K.add(near, K.pose({"root": Q.ry(1.0), "hand_r": Q.rz(-4.0)}, {"root": (0.2, -0.1, -0.5)}))
    return [(0.0, _idle_hand(0.0)), (0.55, near), (1.55, lean), (1.68, near), (1.80, tug, K.ease_out), (2.1, near),
            (3.2, lean), (3.75, _held({"root": Q.rx(0.6)}, {"root": (0.0, -0.2, 0.0)})),
            (INSPECT_SECONDS, _idle_hand(0.0))]


_INSPECT = Swing(_inspect_hand,
                 twist=((0.0, _FACING), (0.6, _FACING + 16.0), (1.7, _FACING + 6.0), (3.1, _FACING + 372.0, K.ease_out),
                        (3.7, _FACING + 360.0)),
                 jaw=((0.0, _REST_JAW), (0.75, 0.0), (0.88, 0.42, K.ease_out), (0.98, 0.0, K.ease_in),
                      (1.08, 0.36, K.ease_out), (1.17, 0.0, K.ease_in), (1.27, 0.28, K.ease_out),
                      (1.35, 0.0, K.ease_in), (1.9, 0.0), (2.6, 0.5), (3.1, 0.0, K.ease_in), (3.8, _REST_JAW)),
                 flame=((0.0, 0.0), (0.88, 0.45), (0.98, 0.0), (1.08, 0.4), (1.17, 0.0), (1.8, 0.0), (2.4, 0.7),
                        (3.1, 0.0)),
                 drive=((0.0, 9.0), (0.6, 2.0), (3.0, 2.0), (3.5, 6.0)), catch=0.4)


def inspect(rig, t, dur):
    """Held up face to face: the demon chuckles, then a tug at the chain spins it once round."""
    return _one_shot(rig, _INSPECT, t, dur)


ANIMS = K.clips(idle=(IDLE_SECONDS, idle), draw=draw, cast=(CAST_SECONDS, cast), cast_alt=(CAST_ALT_SECONDS, cast_alt),
                inspect=(INSPECT_SECONDS, inspect))
EVENTS = [("cast", 3, "cast_release"), ("cast_alt", 4, "cast_release")]
