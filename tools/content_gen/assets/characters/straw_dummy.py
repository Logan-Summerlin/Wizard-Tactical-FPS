"""Straw Dummy (belongs to whoever ties a scarf round its neck): the training dummy of the wizards' practice yard.
Sacking stuffed with straw, a target on the chest, a sack for a head with a face some apprentice drew on it, an old
pointed hat, wooden forearms, straw hands, clogs, and a board on its back that keeps count of the hits."""

import math

import numpy as np

from .. import quat as Q
from . import kit, paint as P
from .rig import Dangle

NAME = "straw_dummy"
TEAM = "none"
HOLDS = None

BUILD = kit.Build(bust=0.0, arms=1.1, legs=1.0)

# Its palette: sacking, straw, rope and wood; a plum hat, a mustard patch and the brick red of the target.
SACK, SACK_SHADE = (214, 178, 122), (166, 126, 90)
STITCH = (104, 70, 58)
STRAW, STRAW_DARK, STRAW_LIGHT = (244, 208, 98), (196, 142, 62), (255, 238, 164)
ROPE, ROPE_DARK = (180, 140, 96), (112, 78, 62)
WOOD, WOOD_DARK, WOOD_LIGHT = (154, 104, 70), (104, 66, 54), (188, 138, 94)
HAT, HAT_DARK, HAT_LIGHT = (116, 86, 128), (80, 58, 98), (146, 114, 150)
MUSTARD, TROUSERS, TROUSERS_DARK = (212, 152, 58), (140, 128, 88), (102, 90, 70)
BRICK, CREAM = (196, 72, 58), (244, 232, 206)
INK, SOOT = (54, 38, 46), (74, 56, 58)

SWATCHES = {
    "stitch": STITCH,
    "wood_dark": WOOD_DARK,
    "wood_end": (206, 162, 112),
    "sack_dark": SACK_SHADE,
    "hat_lining": HAT_DARK,
    "brick": BRICK,
}

HAT_AT = np.array([0.0, 70.4, 0.0])
_HAT_ROT = Q.to_matrix(Q.chain(Q.rx(-7.0), Q.rz(8.0)))


def _hat(p) -> np.ndarray:
    """A point of the hat, worn askew."""
    return HAT_AT + _HAT_ROT @ np.asarray(p, np.float64)


# The hat's crown, before it is tilted: (centre above the brim, (radius across, radius front to back)); it is broken
# over halfway and the tip hangs to its right.
CROWN = (((0.0, 0.0, 0.0), (4.9, 5.0)), ((0.0, 1.6, 0.0), (4.6, 4.7)), ((0.1, 3.8, -0.1), (3.7, 3.8)),
         ((0.3, 6.2, -0.3), (2.7, 2.8)), ((0.0, 8.2, -0.7), (2.5, 2.4)), ((-0.9, 10.2, -1.6), (1.9, 1.85)),
         ((-2.6, 11.6, -2.4), (1.35, 1.3)), ((-4.7, 11.5, -2.7), (0.85, 0.85)), ((-6.4, 10.2, -2.6), (0.0, 0.0)))
SCARF = ((3.7, 59.6, 3.5), (5.7, 54.6, 5.0), (6.1, 48.4, 5.6))
SCARF_BACK = (4.8, 45.6, -6.4)     # the other end, over its left shoulder
SIGN, SIGN_TIP = (0.0, 57.4, -5.6), (0.0, 47.6, -7.0)
ROPE_END, ROPE_TIP = (-3.6, 42.2, 5.2), (-4.0, 34.0, 7.0)

JOINTS = [
    ("hat_mid", "head", tuple(_hat(CROWN[3][0])), Dangle(stiffness=130.0, damping=6.0, hang=0.0, limit=22.0)),
    ("hat_tip", "hat_mid", tuple(_hat(CROWN[5][0])), Dangle(tip=tuple(_hat(CROWN[-1][0])), stiffness=80.0, damping=4.5,
                                                            hang=0.2, limit=45.0, radius=0.4)),
    ("scarf", "chest", SCARF[0], Dangle(stiffness=55.0, damping=5.0, hang=0.8, limit=50.0, radius=0.6)),
    ("scarf2", "scarf", SCARF[1], Dangle(tip=SCARF[2], stiffness=42.0, damping=4.5, hang=0.9, limit=55.0, radius=0.8)),
    ("scarf_b", "chest", (4.4, 58.4, -4.6), Dangle(tip=SCARF_BACK, stiffness=50.0, damping=4.5, hang=0.8, limit=50.0,
                                                   radius=0.8)),
    ("sign", "chest", SIGN, Dangle(tip=SIGN_TIP, stiffness=70.0, damping=5.0, hang=0.8, limit=35.0, radius=0.9)),
    ("rope", "pelvis", ROPE_END, Dangle(tip=ROPE_TIP, stiffness=60.0, damping=4.5, hang=0.9, limit=50.0, radius=0.5)),
]

# It hangs in its ropes: the head lolls, the shoulders droop.
STANCE = {"head": Q.chain(Q.rz(-10.0), Q.rx(3.0)), "chest": Q.rz(3.0), "clavicle_l": Q.rz(-4.0),
          "clavicle_r": Q.rz(3.0)}


def _unit(v) -> np.ndarray:
    v = np.asarray(v, np.float64)
    return v / max(float(np.linalg.norm(v)), 1e-9)


def _radial(az: float) -> np.ndarray:
    a = math.radians(az)
    return np.array([math.sin(a), 0.0, math.cos(a)])


def _chance(k: float, seed: float) -> float:
    """A fixed random number 0 .. 1 for the k-th of something."""
    x = math.sin(12.9898 * k + 78.233 * seed) * 43758.5453
    return x - math.floor(x)


# ---- straw and rope ----

def _stalk(fig: kit.Figure, path, width: float, skin, up, rect: str = "sleeve", v=(0.0, 1.0)) -> None:
    """A few stalks of straw that hold together: a flat blade along three points, broad in the middle."""
    pts = kit.spline([np.asarray(p, np.float64) for p in path], fig.pick(2, 1, 1))
    s = np.linspace(0.0, 1.0, len(pts))
    wide = width * 0.5 * (0.7 + 0.5 * np.sin(math.pi * np.minimum(1.0, 1.5 * s))) * (1.0 - s ** 2.6)
    fig._swept(pts, np.stack([wide, 0.42 * wide], axis=1), rect, skin, 3, up, v, (0.0, 1.0), (False, False), 60.0,
               lambda t: 0.8 - 0.4 * t)


def _burst(fig: kit.Figure, centre, axis, radius: float, spread: float, length: float, count: int, skin, seed: float,
           width: float = 0.75, droop: float = 0.1, upto: int = 2) -> None:
    """Straw that bursts out of something: stalks from a ring of `radius` round `centre` along `axis`, spread out by
    `spread`."""
    if fig.lod > upto:
        return
    axis = _unit(axis)
    side = _unit(np.cross(axis, (0.0, 0.0, 1.0)) if abs(axis[2]) < 0.9 else np.cross(axis, (0.0, 1.0, 0.0)))
    other = np.cross(side, axis)
    n = fig.pick(count, max(3, round(count * 0.5)), max(3, round(count * 0.3)))
    width *= fig.pick(1.0, 1.6, 2.6)
    for k in range(n):
        a = 2.0 * math.pi * (k + 0.7 * _chance(k, seed)) / n
        out = side * math.cos(a) + other * math.sin(a)
        long = length * (0.72 + 0.5 * _chance(k, seed + 1.0))
        way = _unit(axis + out * spread * (0.6 + 0.8 * _chance(k, seed + 2.0)))
        root = np.asarray(centre) + out * radius * (0.75 + 0.3 * _chance(k, seed + 3.0))
        path = [root - axis * 0.3, root + way * long * 0.5 + axis * 0.12 * long,
                root + way * long - (0.0, droop * long, 0.0)]
        _stalk(fig, path, width, skin, tuple(np.cross(way, out) + out * 0.8))


def _rope(fig: kit.Figure, path, r: float, skin, closed: bool = False, upto: int = 2, sides: int = 6) -> None:
    """A twisted rope along a path; a `closed` one laps over its own beginning."""
    if fig.lod > upto:
        return
    pts = [np.asarray(p, np.float64) for p in path]
    pts = np.array(pts + pts[:2]) if closed else kit.spline(pts, fig.pick(2, 1, 1))
    length = float(np.linalg.norm(np.diff(pts, axis=0), axis=1).sum())
    fig._swept(pts, np.full((len(pts), 2), r), "brim", skin, fig.pick(sides, 4, 3), (0.0, 1.0, 0.3),
               (0.0, min(1.0, length / 42.0 / r)), (0.0, 1.0), (not closed, not closed), 75.0, None)


def _limb_rope(fig: kit.Figure, part: str, at: float, off: float, r: float, skin, turns=(0.0,), upto: int = 1) -> None:
    """Rope wound round a limb at position `at` (kit.ARM, kit.LEG), `off` inches off it: a ring for each of `turns`."""
    kind, side = part.split("_")
    sgn = 1.0 if side == "l" else -1.0
    n = fig.pick(12, 8, 5)
    for step in turns:
        across, deep, z = fig.radius(part, at + step)
        path = []
        for k in range(n):
            a = 2.0 * math.pi * k / n
            up, out = (across + off) * math.cos(a), (deep + off) * math.sin(a)
            path.append((sgn * (at + step), kit.SHOULDER_Y + up, z + out) if kind == "arm" else
                        (sgn * kit.HIP_X + up, at + step, z + out))
        _rope(fig, path, r, skin, closed=True, upto=upto)


# ---- the body ----

# The stuffed sack: (height, half-width, half-depth), collar to belt, then the skirt of it below the belt.
SACK_ROWS = ((60.6, 2.6, 2.4), (59.6, 4.8, 3.6), (58.0, 6.2, 4.4), (55.4, 6.9, 4.9), (52.0, 7.3, 5.4), (48.4, 7.5, 5.7),
             (45.4, 6.9, 5.3), (43.0, 5.4, 4.2))
SKIRT_ROWS = ((43.0, 5.4, 4.2), (41.0, 7.0, 5.2), (37.6, 8.1, 6.0), (34.2, 8.5, 6.4), (31.0, 8.6, 6.6))
SKIRT_LOW = 31.0
HEM = (0.3, 2.9, 0.0, 1.8, 3.8, 0.4, 2.4, 1.0, 3.4, 0.0, 1.4, 2.8)      # how long its frayed hem hangs


def _lump(az: float, y: float) -> float:
    """How far the stuffing pushes the sacking out."""
    a = math.radians(az)
    return 0.2 * math.sin(3.0 * a + 0.5 * y) + 0.14 * math.sin(5.0 * a - 0.8 * y + 1.0)


def _sack_point(az: float, y: float, out: float = 0.0) -> np.ndarray:
    """A point on the stuffed body at azimuth az and height y."""
    table = (SKIRT_ROWS[::-1] + SACK_ROWS[-2::-1])
    rs, rf = (float(np.interp(y, [r[0] for r in table], [r[k] for r in table])) for k in (1, 2))
    a, out = math.radians(az), out + _lump(az, y)
    return np.array([(rs + out) * math.sin(a), y, (rf + out) * math.cos(a) + 0.1])


def _body_skin(fig: kit.Figure):
    def skin(p):
        x, y = abs(float(p[0])), float(p[1])
        if y > 53.0:
            side = "l" if p[0] > 0.0 else "r"
            return fig.skin("chest", f"clavicle_{side}", 1.0 - 0.5 * float(np.clip((x - 4.5) / 2.5, 0.0, 1.0)))
        if y > 47.5:
            return fig.skin("chest", "spine", (y - 47.5) / 5.5 * 0.5 + 0.5)
        return fig.skin("spine", "pelvis", float(np.clip((y - 40.0) / 7.0, 0.0, 1.0)))
    return skin


def _body(fig: kit.Figure) -> None:
    """The sack, tied at the waist, its frayed skirt over the legs, straw pushing out wherever it can."""
    skin, legs = _body_skin(fig), fig.leg_skin(SKIRT_LOW)
    n = fig.pick(16, 11, 7)
    turns = [360.0 * k / n - 180.0 for k in range(n)]
    for table, rect, how in ((SACK_ROWS, "skirt", skin), (SKIRT_ROWS, "torso", legs)):
        rows = []
        for y, _, _ in table:
            drop = [HEM[(5 * k) % len(HEM)] if y == SKIRT_LOW and fig.lod < 2 else 0.0 for k in range(n)]
            rows.append(((table[0][0] - y) / (table[0][0] - table[-1][0]),
                         [_sack_point(az, y) - (0.0, d, 0.0) for az, d in zip(turns, drop)]))
        fig.grid(rows, rect, how, outward=(0.0, table[-1][0] + 1.0, 0.0), closed=True, smooth_angle=70.0,
                 back_rect="sack_dark" if rect == "torso" else None)
    belt = [_sack_point(az, 43.0, 0.35) for az in np.linspace(180.0, 540.0, fig.pick(18, 10, 6), endpoint=False)]
    waist = ("spine", "pelvis", 0.5)
    _rope(fig, belt, fig.pick(0.62, 0.62, 0.8), waist, closed=True)
    _rope(fig, [p + (0.0, 1.05, 0.0) for p in belt], 0.55, waist, closed=True, upto=0)
    _knot(fig)
    if fig.lod < 2:  # straw under the hem
        count = fig.pick(17, 9, 0)
        for k in range(count):
            az = 360.0 * (k + 0.6 * _chance(k, 3.0)) / count
            root, low = _sack_point(az, 33.5, -1.4), _sack_point(az + 9.0 * (_chance(k, 4.0) - 0.5), SKIRT_LOW, -1.2)
            tip = low - _radial(az) * 0.5 - (0.0, 2.4 + 3.2 * _chance(k, 5.0), 0.0)
            _stalk(fig, [root, low, tip], fig.pick(0.95, 1.6, 0.0), legs, tuple(_radial(az)))


def _knot(fig: kit.Figure) -> None:
    """The belt's knot, its two ends hanging."""
    knot, skin = _sack_point(-36.0, 43.4, 0.9), fig.chain_skin("pelvis", "rope")
    fig.ball(knot, 1.05, "brim", "pelvis", sides=6, squash=(1.1, 0.9, 0.8))
    top, tip = np.array(ROPE_END), np.array(ROPE_TIP)
    for dx, share, upto in ((0.0, 1.0, 1), (1.2, 0.72, 0)):
        end = top + (tip - top) * share + (dx, 0.0, 0.0)
        path = [knot, knot + (dx * 0.5, -1.2, 0.9), top + (end - top) * 0.45 + (dx * 0.8, 0.0, 0.3), end]
        _rope(fig, path, 0.42, skin, upto=upto, sides=5)
        _burst(fig, end, (0.0, -1.0, 0.0), 0.2, 0.35, 1.7, 4, skin, 5.0 + dx, width=0.5, upto=0)


def _round_patch(fig: kit.Figure, az: float, y: float, r: float, rect: str, skin, upto: int = 1) -> None:
    """A round piece of canvas sewn on the sack: a flat picture of the whole rect, wrapped round the body."""
    if fig.lod > upto:
        return
    n, rings = fig.pick(20, 12, 8), fig.pick((0.34, 0.67, 1.0), (0.5, 1.0), (1.0,))
    width = SACK_ROWS[4][1] + 0.3
    pos, uvs = [], []
    for s, a in [(0.0, 0.0)] + [(s, 2.0 * math.pi * k / n) for s in rings for k in range(n)]:
        x, dy = s * math.cos(a), s * math.sin(a)
        pos.append(_sack_point(az + math.degrees(x * r / width), y + dy * r, 0.14))
        uvs.append(fig.mb._uv(rect, 0.5 + 0.49 * x, 0.5 - 0.49 * dy))
    tris = [(0, 1 + k, 1 + (k + 1) % n) for k in range(n)]
    for i in range(len(rings) - 1):
        for k in range(n):
            a, b = 1 + i * n + k, 1 + i * n + (k + 1) % n
            tris += [(a, a + n, b + n), (a, b + n, b)]
    start = len(fig.mb.parts)
    fig.mb.triangles(pos, uvs, tris, [fig._skin_of(skin, p) for p in pos], smooth_angle=80.0)
    fig._mark(start)


def _target(fig: kit.Figure) -> None:
    """The target on its chest, with straw coming out of the holes, and a square patch over an older wound."""
    skin = _body_skin(fig)
    _round_patch(fig, -6.0, 51.6, 4.1, "extra_a", skin, upto=2)
    for x, y, seed in ((-2.3, 52.5, 11.0), (1.5, 49.8, 12.0)):
        at = _sack_point(math.degrees(x / 7.4), y, 0.1)
        _burst(fig, at, _unit((x * 0.1, -0.15, 1.0)), 0.25, 0.7, 1.7, 5, skin, seed, width=0.5, upto=0)
    rows = [(v, [_sack_point(az, y + 0.03 * (az - 62.0), 0.16) for az in (44.0, 56.0, 68.0, 80.0)])
            for v, y in ((0.0, 49.2), (0.5, 47.2), (1.0, 45.2))]
    fig.grid(rows, "extra_c", skin, outward=(0.0, 47.0, 0.0), u=(0.0, 0.5), upto=0)
    _lacing(fig)
    tear = _sack_point(-74.0, 50.5, -0.2)
    _burst(fig, tear, _unit((-1.0, -0.2, 0.35)), 0.7, 0.6, 2.6, 8, skin, 13.0, upto=1)


def _lacing(fig: kit.Figure) -> None:
    """Three crossed laces that close the belly under the target like a shoe."""
    if fig.lod:
        return
    for y in (46.7, 45.6, 44.5):
        for way in (1.0, -1.0):
            path = [_sack_point(-6.0 + 5.5 * way * t, y + 0.45 * t, 0.1 + 0.12 * (1.0 - abs(t)) * (way > 0.0))
                    for t in (-1.0, 0.0, 1.0)]
            fig.sweep(path, 0.13, "stitch", ("spine", "chest", 0.6), sides=4, smooth_angle=44.0)


# ---- arms and legs ----

def _log(fig: kit.Figure, a, b, r0: float, r1: float, skin, upto: int = 2) -> None:
    """A piece of a branch, not quite straight, with pale sawn ends."""
    a, b = np.asarray(a, np.float64), np.asarray(b, np.float64)
    bow = np.array([0.0, 0.12, 0.16])
    path = [a, a + (b - a) * 0.3 + bow, a + (b - a) * 0.7 - bow, b]
    fig.sweep(path, [r0, 0.5 * (r0 + r1) - 0.06, 0.5 * (r0 + r1) + 0.05, r1], "hand", skin, sides=6,
              cap_start=False, cap_end=False, upto=upto)
    way = _unit(b - a)
    for end, out, r in ((a, -way, r0), (b, way, r1)):
        fig.sweep([end - out * 0.02, end + out * 0.16], [r, 0.8 * r], "wood_end", skin, sides=6, up=(0.0, 0.0, 1.0),
                  smooth_angle=30.0, upto=0)


# A stuffed sleeve: (distance along the arm, radius): from inside the shoulder to the rope and the frayed end.
SLEEVE = ((4.6, 0.0), (5.2, 1.7), (6.6, 2.65), (8.6, 2.95), (10.8, 2.7), (12.4, 2.1), (13.2, 1.7), (14.0, 1.95),
          (15.0, 2.5))


def _arms(fig: kit.Figure) -> None:
    """A stuffed sleeve to above the elbow, a branch for the rest, bound with rope, and a hand of straw."""
    for side, sgn in fig.sides:
        part, upper, fore, hand = f"arm_{side}", f"upper_arm_{side}", f"forearm_{side}", f"hand_{side}"
        clav = f"clavicle_{side}"

        def shoulder(p, upper=upper, clav=clav):
            return fig.skin(upper, clav, float(np.clip(0.35 + (abs(p[0]) - 5.0) / 5.5, 0.0, 1.0)))
        table = SLEEVE if fig.lod < 2 else SLEEVE[1::3] + SLEEVE[-1:]
        pts = kit.spline([(sgn * x, 58.0, 0.0, r, 0.95 * r) for x, r in table], fig.pick(2, 1, 1))
        fig._swept(pts[:, :3], np.maximum(pts[:, 3:], 0.0), "arm", shoulder, fig.pick(12, 8, 5), (0.0, 0.0, 1.0),
                   (0.0, 1.0), (0.0, 1.0), (False, False), 60.0, None)
        fig.sweep([(sgn * 14.9, 58.0, 0.0), (sgn * 14.2, 58.0, 0.0)], [2.42, 1.0], "sack_dark", upper, sides=8,
                  cap_start=False, cap_end=False, upto=1)
        _limb_rope(fig, part, 13.2, 0.12, 0.36, upper, turns=(0.0, -0.66) if fig.lod == 0 else (0.0,))
        _burst(fig, (sgn * 14.2, 58.0, 0.0), (sgn, 0.0, 0.0), 1.5, 0.75, 3.6, 13, upper, 20.0 + sgn, droop=0.0)
        _log(fig, (sgn * 13.0, 58.0, 0.0), (sgn * 18.9, 58.0, -0.3), 1.0, 1.12, upper)
        _log(fig, (sgn * 17.6, 58.0, 0.35), (sgn * 28.6, 58.0, 0.0), 1.15, 0.95, fore)
        for x, lean in ((18.0, 0.5), (18.7, -0.4)):  # the elbow, lashed crosswise
            ring = [(sgn * (x + lean * math.cos(a)), 58.0 + 1.62 * math.cos(a), 1.75 * math.sin(a))
                    for a in np.linspace(0.0, 2.0 * math.pi, 12, endpoint=False)]
            _rope(fig, ring, 0.34, (upper, fore, 0.5), closed=True, upto=1 if lean > 0.0 else 0)
        _straw_hand(fig, sgn, fore, hand)


# The stalks of a hand: (reach, height of the tip, z of the tip), index finger first; the last two are the thumb.
STALKS = ((6.9, -1.4, 1.9), (7.4, -0.9, 0.9), (7.2, -1.6, -0.1), (7.3, -0.8, -1.0), (6.5, -1.5, -2.0), (5.6, 0.6, 1.4),
          (5.8, 0.5, -1.0), (6.2, -2.4, 0.4), (4.6, -0.9, 3.4), (4.0, -1.8, 3.0))


def _straw_hand(fig: kit.Figure, sgn: float, fore: str, hand: str) -> None:
    """A bundle of straw tied over the end of the branch: the stalks stand apart like fingers."""
    for k, (reach, y, z) in enumerate(STALKS):
        if fig.lod and k not in ((0, 2, 4, 8) if fig.lod == 1 else (1, 3)):
            continue
        root = (sgn * 27.4, 58.0 + 0.5 * math.sin(2.4 * k), 0.35 * z)
        bend = (sgn * (28.2 + 0.5 * reach), 58.35 + 0.25 * y, 0.75 * z)
        path = [root, bend, (sgn * (28.2 + reach), 58.0 + y, z)]
        _stalk(fig, path, fig.pick(1.25, 1.8, 2.8), hand, (0.0, 1.0, 0.0))
    _burst(fig, (sgn * 27.6, 58.0, 0.0), (-sgn, 0.0, 0.0), 0.9, 0.55, 2.5, 8, fore, 30.0 + sgn, width=0.65, droop=0.0,
           upto=0)
    for x in fig.pick((27.9, 28.55), (28.2,), (28.2,)):
        ring = [(sgn * x, 58.0 + 1.18 * math.cos(a), 1.32 * math.sin(a))
                for a in np.linspace(0.0, 2.0 * math.pi, fig.pick(11, 7, 7), endpoint=False)]
        _rope(fig, ring, 0.34, (hand, fore, 0.5), closed=True, upto=1)


LEG_TOP = 36.0


def _leg_offset(s: float) -> float:
    """How far a stuffed leg stands off the body from the hip to the ankle: slim under the skirt, tied off at the
    knee and over the ankle."""
    y = LEG_TOP - s * (LEG_TOP - 5.2)
    slim, frayed = np.clip((y - 30.0) / 4.0, 0.0, 1.0), np.clip((6.8 - y) / 1.6, 0.0, 1.0)
    tied = 0.75 * math.exp(-((y - 20.5) / 1.1) ** 2) + 0.45 * math.exp(-((y - 7.6) / 0.9) ** 2)
    return float(0.55 - slim - tied + 0.5 * math.exp(-((y - 12.0) / 3.0) ** 2) + 0.9 * frayed)


def _legs(fig: kit.Figure) -> None:
    """Stuffed legs, tied off at the knee and the ankle, straw spilling over a pair of clogs."""
    for side, sgn in fig.sides:
        part, thigh, shin, foot, x = f"leg_{side}", f"thigh_{side}", f"shin_{side}", f"foot_{side}", sgn * kit.HIP_X
        fig.shell(part, 5.2, LEG_TOP, "leg", offset=_leg_offset, sides=(12, 8, 4), cap_lo="sack_dark")
        _limb_rope(fig, part, 20.5, 0.1, 0.42, (thigh, shin, 0.5), turns=(0.35, -0.4) if fig.lod == 0 else (0.0,))
        _limb_rope(fig, part, 7.4, 0.35, 0.36, shin, turns=(0.3, -0.35) if fig.lod == 0 else (0.0,))
        _burst(fig, (x, 6.2, 0.0), (0.0, -1.0, 0.0), 1.7, 0.8, 4.0, 14, (shin, foot, 0.4), 40.0 + sgn, width=0.85,
               droop=-0.12)
        _burst(fig, (x, 19.6, 0.2), (0.0, -1.0, 0.0), 2.0, 0.8, 1.7, 6, shin, 44.0 + sgn, width=0.6, upto=0)
        _clog(fig, x, foot)
    rows = []
    for v, y in ((0.0, 28.4), (0.5, 26.0), (1.0, 23.6)):  # a patch over its left knee
        across, deep, z = fig.radius("leg_l", y)
        rows.append((v, [(kit.HIP_X + (across + 0.72) * math.sin(a), y + 0.4 * a, z + (deep + 0.72) * math.cos(a))
                         for a in (-0.45, 0.0, 0.45, 0.9)]))
    fig.grid(rows, "extra_c", "thigh_l", outward=(kit.HIP_X, 26.0, 0.0), u=(0.5, 1.0), upto=1)


# A clog: (z, half-width, half-height, height of the middle).
CLOG = ((-3.3, 0.0, 0.0, 1.9), (-3.1, 1.2, 1.0, 1.5), (-1.6, 1.75, 1.45, 1.5), (0.6, 1.95, 1.75, 1.75),
        (2.6, 2.0, 1.75, 1.75), (4.6, 1.85, 1.5, 1.5), (6.2, 1.3, 1.05, 1.5), (7.4, 0.62, 0.5, 2.0),
        (8.0, 0.0, 0.0, 2.6))


def _clog(fig: kit.Figure, x: float, foot: str) -> None:
    """A carved wooden shoe with a turned-up toe."""
    start = len(fig.mb.parts)
    fig.sweep([(x, y, z) for z, _, _, y in CLOG], [(w, h) if w else 0.0 for _, w, h, _ in CLOG], "foot", foot, sides=8,
              up=(0.0, 1.0, 0.0))
    for part in fig.mb.parts[start:]:  # flat underneath
        part.pos = [np.array([p[0], max(float(p[1]), 0.08), p[2]]) for p in part.pos]


# ---- the head ----

# The sack over the head: (height, half-width, depth to the front, depth to the back).
SACK_HEAD = ((72.4, 0.0, 0.0, 0.0), (72.0, 2.6, 2.6, 2.7), (70.8, 3.9, 3.9, 4.0), (69.2, 4.5, 4.35, 4.5),
             (67.4, 4.7, 4.5, 4.7), (65.6, 4.65, 4.55, 4.6), (64.2, 4.2, 4.3, 4.2), (63.0, 3.3, 3.5, 3.4),
             (61.9, 2.2, 2.3, 2.2), (60.6, 1.7, 1.8, 1.7))
# The face rect shows the front of the sack, azimuths to +-FACE_SPAN degrees, between its shares 1 - FACE_U and FACE_U.
FACE_SPAN, FACE_U = 92.0, 0.955
FACE_TALL = P.FACE_TOP - 60.6      # inches from the top of the face rect to the neck
FACE_INCH = math.radians(FACE_SPAN) * 4.6 / (FACE_U - 0.5)    # inches of the sack per rect width


def _head_point(az: float, y: float, out: float = 0.0) -> np.ndarray:
    ys = [-r[0] for r in SACK_HEAD]
    rs, rf, rb = (float(np.interp(-y, ys, [r[k] for r in SACK_HEAD])) for k in (1, 2, 3))
    a = math.radians(az)
    out += 0.12 * math.sin(3.0 * a + 1.3 * y) * min(1.0, max(0.0, (72.0 - y) / 2.0))
    return np.array([(rs + out) * math.sin(a), y, (rf if math.cos(a) > 0.0 else rb) * math.cos(a) + out * math.cos(a)])


def _head(fig: kit.Figure) -> None:
    """The sack for a head: the front carries the drawn face, the back is plain; both lie in the face rect."""
    ys = fig.pick([r[0] for r in SACK_HEAD], [72.0, 70.0, 67.4, 65.0, 63.0, 60.6], [71.6, 69.4, 67.0, 65.0, 63.0, 60.6])
    skin = fig.chain_skin("neck", "head")
    for lo, hi, n, u in ((-FACE_SPAN, FACE_SPAN, fig.pick(9, 10, 5), (1.0 - FACE_U, FACE_U)),
                         (FACE_SPAN, 360.0 - FACE_SPAN, fig.pick(5, 6, 3), (0.965, 0.995))):
        rows = [((P.FACE_TOP - y) / FACE_TALL, [_head_point(az, y) for az in np.linspace(lo, hi, n + 1)]) for y in ys]
        fig.grid(rows, "face", skin, outward=(0.0, 66.0, 0.0), u=u, smooth_angle=80.0)
    _nose(fig)
    fig.sweep([_head_point(180.0, y, 0.05) for y in (69.6, 67.5, 65.5, 63.2)], (0.07, 0.05), "stitch", "head", sides=3,
              up=(0.0, 0.0, -1.0), upto=0)
    for y in (69.0, 67.4, 65.8, 64.2):  # the seam behind, sewn in big stitches
        at = [_head_point(180.0 + d, y + 0.35 * s, 0.08) for d, s in ((-9.0, 1.0), (0.0, 0.0), (9.0, -1.0))]
        fig.sweep(at, (0.13, 0.08), "stitch", "head", sides=4, up=(0.0, 0.0, -1.0), smooth_angle=44.0, upto=0)


def _nose(fig: kit.Figure) -> None:
    """A stub of red cloth for a nose."""
    c = _head_point(0.0, 65.35, 0.35)
    fig.ball(c, 0.72, "brick", "head", sides=7, squash=(1.1, 0.9, 0.8))


# Straw hair that sticks out from under the hat: (azimuth, height of the tip, sweep, width, how far the tip stands off,
# highest LOD).
HAIR = ((-54, 67.6, -8, 1.3, 1.5, 1), (-43, 68.3, -6, 1.1, 1.3, 0), (-31, 68.0, -8, 1.4, 1.2, 2),
        (-19, 68.9, 5, 1.1, 1.3, 0), (-8, 68.4, -5, 1.4, 1.1, 1), (4, 69.0, 7, 1.1, 1.4, 0),
        (15, 68.3, 5, 1.4, 1.1, 2), (28, 68.7, 9, 1.1, 1.3, 0), (40, 68.1, 6, 1.4, 1.2, 1), (52, 67.6, 9, 1.1, 4.4, 0),
        (66, 65.6, 7, 1.4, 2.4, 1), (78, 64.2, 10, 1.6, 2.0, 2), (91, 67.0, -9, 1.2, 7.6, 0),
        (103, 64.0, 8, 1.6, 2.4, 1), (117, 65.9, 12, 1.3, 6.2, 0), (131, 63.8, -6, 1.6, 2.0, 1),
        (146, 65.4, 9, 1.4, 2.8, 0), (160, 64.0, 6, 1.6, 1.8, 2), (175, 65.8, -8, 1.4, 2.6, 0),
        (189, 63.9, 7, 1.6, 1.8, 1), (204, 65.2, -9, 1.4, 2.9, 0), (219, 64.2, 6, 1.6, 2.0, 1),
        (233, 66.4, -11, 1.3, 6.8, 0), (246, 63.8, -6, 1.6, 2.2, 2), (259, 66.8, 9, 1.2, 8.0, 0),
        (271, 64.6, -8, 1.6, 2.2, 1), (284, 65.8, -7, 1.4, 2.6, 0), (296, 66.8, -6, 1.3, 2.0, 1))


def _hair(fig: kit.Figure) -> None:
    for az, tip, sweep, width, off, upto in HAIR:
        if fig.lod <= upto:
            path = [_head_point(az, 71.0, 0.1), _head_point(az + 0.35 * sweep, 0.55 * tip + 31.8, 0.75),
                    _head_point(az + sweep, tip, 0.45 * off)]
            _stalk(fig, path, width * fig.pick(1.1, 1.7, 2.8), "head", tuple(_radial(az)), rect="hair")


BRIM_IN, BRIM_OUT = 4.6, 9.6


def _hat_brim(fig: kit.Figure) -> None:
    """A floppy brim with a bite out of it, straw poking through."""
    n = fig.pick(20, 12, 7)
    rows = []
    for v, share in ((0.0, 1.0), (0.5, 0.5), (1.0, 0.0)):
        points = []
        for k in range(n):
            az = 360.0 * k / n
            bite = 2.6 * math.exp(-((az - 306.0) / 13.0) ** 2) if fig.lod < 2 else 0.0
            r = BRIM_IN + (BRIM_OUT - bite - BRIM_IN) * share
            droop = 1.5 * share ** 2 * (1.0 - 0.9 * max(0.0, math.cos(math.radians(az)))) \
                + 0.6 * share * math.sin(math.radians(3.0 * az + 50.0))
            points.append(_hat(_radial(az) * r + (0.0, 0.2 - droop, 0.0)))
        rows.append((v, points))
    fig.grid(rows, "skin", "head", outward=HAT_AT - (0.0, 40.0, 0.0),
             back_rect="hat_lining", closed=True, smooth_angle=50.0)


def _hat_crown(fig: kit.Figure) -> None:
    """The crown, broken over halfway, a rope for a band and a patch on it; straw comes out at the break."""
    skin = fig.chain_skin("head", "hat_mid", "hat_tip")
    fig.sweep([_hat(c) for c, _ in CROWN], [r if r[0] else 0.0 for _, r in CROWN], "headgear", skin, sides=11,
              up=(0.0, 0.0, 1.0), cap_start=False)
    band = [_hat(_radial(az) * (4.95, 0.0, 5.05) + (0.0, 1.0, 0.0))
            for az in np.linspace(180.0, 540.0, fig.pick(18, 10, 6), endpoint=False)]
    _rope(fig, band, 0.5, "head", closed=True, upto=1)
    rows = []
    for v, y, r in ((0.0, 5.9, 3.0), (0.5, 4.2, 3.72), (1.0, 2.5, 4.4)):
        rows.append((v, [_hat(_radial(az + 2.5 * v) * r + (0.2, y, -0.1)) for az in (14.0, 30.0, 46.0, 62.0)]))
    fig.grid(rows, "extra_c", skin, outward=_hat((0.0, 3.0, 0.0)), u=(0.0, 0.5), upto=1)
    _burst(fig, _hat((1.7, 8.0, 0.4)), _HAT_ROT @ _unit((0.9, 0.6, 0.35)), 0.35, 0.6, 2.4, 6, skin, 60.0, width=0.7,
           upto=1)


# ---- what hangs on it ----

def _scarf(fig: kit.Figure) -> None:
    """A knitted scarf wound round the neck, one end down its left side, one over the shoulder: the colours of the side
    it stands for."""
    n = fig.pick(12, 9, 6)
    for y, r, thick, tilt in ((61.0, 3.1, 1.15, 0.5), (59.9, 3.7, 1.1, -0.5))[:fig.pick(2, 1, 1)]:
        path = []
        for k in range(n + 2):  # it laps over itself under the knot
            a = 2.0 * math.pi * k / n + 0.8
            path.append((r * 1.12 * math.sin(a), y + tilt * math.sin(a) - 0.35 * math.cos(a), r * math.cos(a) + 0.1))
        pts = kit.spline(path, fig.pick(2, 1, 1))
        fig._swept(pts, np.tile((0.95 * thick, 0.85 * thick), (len(pts), 1)), "cloak", ("chest", "neck", 0.55),
                   fig.pick(8, 5, 4), (0.0, 1.0, 0.0), (0.0, 0.62), (0.0, 0.5), (False, False), 60.0, None)
    knot = np.array(SCARF[0])
    fig.ball(knot + (0.0, 0.2, 0.1), 1.35, "cloak", "chest", sides=6, squash=(1.0, 0.95, 0.75), upto=1)
    middle = np.array(SCARF[1])
    front = [knot + (0.0, -0.3, 0.3), 0.5 * (knot + middle) + (0.3, 0.2, 0.5), middle, 0.5 * (middle + SCARF[2]),
             np.array(SCARF[2])]
    behind = [np.array(p) for p in ((3.4, 60.0, -1.4), (4.3, 60.3, -3.8), (4.6, 57.0, -5.9), (4.8, 51.5, -6.6),
                                    SCARF_BACK)]
    _scarf_end(fig, front, _unit((1.0, 0.0, -0.45)), 3.0, fig.chain_skin("chest", "scarf", "scarf2"))
    _scarf_end(fig, behind, _unit((-1.0, 0.0, -0.2)), 3.0, fig.chain_skin("chest", "scarf_b"))


def _scarf_end(fig: kit.Figure, points, across, width: float, skin) -> None:
    """One hanging end of the scarf with its fringe."""
    rows = []
    for i, c in enumerate(points):
        wide = width * (0.6 + 0.1 * i) / 2.0
        rows.append((0.04 + 0.15 * i, [c + across * wide, c - across * 0.05 * wide + (0.0, 0.0, 0.12),
                                       c - across * wide]))
    fig.grid(rows, "cloak", skin, outward=(0.0, 52.0, 0.0), back_rect="cloak", u=(0.5, 1.0))
    if fig.lod:
        return
    for q in np.linspace(-0.85, 0.85, 6):
        root = points[-1] + across * 0.5 * width * q + (0.0, 0.2, 0.0)
        _stalk(fig, [root, root + across * 0.1 * q - (0.0, 0.9, 0.0), root + across * 0.25 * q - (0.0, 1.9, 0.0)], 0.6,
               skin, (0.0, 0.0, 1.0), rect="cloak", v=(0.97, 0.99))


def _tally(fig: kit.Figure) -> None:
    """The board on its back, hung round the neck on a rope: every hit it took, chalked up in fives."""
    top, tip = np.array(SIGN), np.array(SIGN_TIP)
    down = _unit(tip - top)
    across = _unit((1.0, 0.06, 0.0))
    out = _unit(np.cross(down, across))
    out = out if out[2] < 0.0 else -out
    centre = top + down * 6.4 + out * 0.5
    skin = fig.chain_skin("chest", "sign")
    half = (4.7, 3.1, 0.34)
    if fig.lod == 2:
        fig.box(centre, half, "wood_dark", "sign", axes=(across, -down, out), upto=2)
    else:
        jag = ((-1.0, -1.0), (-1.03, 0.1), (-0.97, 1.0), (1.02, 1.03), (0.98, -0.2), (1.03, -0.97))
        front = [centre + across * x * half[0] + down * y * half[1] for x, y in jag]
        _board(fig, front, out, half[2], "sign")
    for sgn in (1.0, -1.0):
        hole = centre + across * 3.7 * sgn - down * 2.5 + out * 0.35
        path = [hole, hole - down * 1.4 - out * 0.25, np.array([sgn * 3.9, 57.8, -4.6]),
                np.array([sgn * 3.6, 60.2, -1.6])]
        _rope(fig, path, 0.3, skin, upto=1, sides=5)
        fig.ball(hole + out * 0.2, 0.55, "brim", "sign", sides=5, upto=0)


def _board(fig: kit.Figure, corners, out, half: float, joint: str) -> None:
    """A flat board: its face shows the whole of 'extra_b'; corners from the upper right one round."""
    n = len(corners)
    c = np.mean(corners, axis=0)
    face, back = [p + out * half for p in corners], [p - out * half for p in corners]
    lo, hi = np.min(face, axis=0), np.max(face, axis=0)

    def uv(p):  # seen from behind the dummy, x runs the other way
        return fig.mb._uv("extra_b", (hi[0] - p[0]) / (hi[0] - lo[0]), (hi[1] - p[1]) / (hi[1] - lo[1]))
    pos = [c + out * half, *face, *face, *back]
    uvs = [uv(p) for p in (c, *face)] + [fig.mb._uv("wood_dark", 0.5, 0.5)] * (2 * n)
    tris = [(0, 1 + k, 1 + (k + 1) % n) for k in range(n)]
    for k in range(n):
        a, b = 1 + n + k, 1 + n + (k + 1) % n
        tris += [(a, a + n, b + n), (a, b + n, b)]
    tris += [(1 + 2 * n, 1 + 2 * n + k + 1, 1 + 2 * n + k) for k in range(1, n - 1)]
    normal = np.cross(pos[2] - pos[1], pos[3] - pos[1])
    if normal @ out < 0.0:
        tris = [(a, c_, b) for a, b, c_ in tris]
    start = len(fig.mb.parts)
    fig.mb.triangles(pos, uvs, tris, [fig.skin(joint)] * len(pos), smooth_angle=20.0)
    fig._mark(start)


def build(fig: kit.Figure) -> None:
    for step in (_body, _target, _arms, _legs, _head, _hair, _hat_brim, _hat_crown, _scarf, _tally):
        step(fig)


# ---- paint ----

def _weave(u, v, wide: float, tall: float, rng, count: int):
    """Sacking as a pen suggests it: here and there a few threads that cross. wide x tall inches is the rect's size."""
    out = np.zeros_like(u)
    x, y = u * wide, v * tall
    for _ in range(count):
        cx, cy = rng.uniform(0.0, wide), rng.uniform(0.0, tall)
        for k in (-1, 0, 1):
            reach = rng.uniform(0.35, 0.6)
            out = np.maximum(out, P.line(x, cx + 0.32 * k, 0.045, 0.03) * P.edge(reach - np.abs(y - cy), 0.0, 0.05))
            out = np.maximum(out, P.line(y, cy + 0.32 * k, 0.045, 0.03) * P.edge(reach - np.abs(x - cx), 0.0, 0.05))
    return out


def _stitches(along, away, pitch: float, long: float, half: float, soft: float = 0.03):
    """Stitches across a seam: `away` inches from it, `along` inches along it."""
    return P.line((along / pitch) % 1.0, 0.5, half / pitch, soft / pitch) * P.edge(long - np.abs(away), 0.0, soft)


def _sacking(canvas: P.Canvas, name: str, wide: float, tall: float, rng, count: int, base=SACK, seams=()) -> None:
    """A rect of sacking with sewn seams at the given u."""
    u, v = canvas.uv(name)
    dark = P.shade(base, 0.8, (90, 50, 60))
    img = P.mix(P.flat(u, base), dark, 0.75 * _weave(u, v, wide, tall, rng, count))
    for at in seams:
        away = (u - at) * wide
        img = P.mix(img, dark, P.edge(away, 0.0, 0.03) * P.edge(0.55 + 0.2 * np.sin(v * tall) - away, 0.0, 0.03))
        img = P.mix(img, STITCH, np.maximum(P.line(away, 0.0, 0.07, 0.03), _stitches(v * tall, away, 1.1, 0.42, 0.09)))
    canvas.put(name, img)


def _paint_body(canvas: P.Canvas, rng) -> None:
    _sacking(canvas, "skirt", 40.0, 17.4, rng, 30, seams=(0.27, 0.73, 0.02))
    u, v = canvas.uv("skirt")  # folds that run into the belt, and the soot of a spell that went wide
    x = (u - 0.5) * 40.0
    img = P.mix(canvas.px("skirt"), SACK_SHADE, P.folds(rng, u, v, 16, depth=0.3))
    y = v * 17.6
    for x0, y0, x1, y1, w in ((8.6, 4.4, 5.6, 5.6, 0.5), (9.0, 5.8, 6.8, 7.4, 0.4), (-8.6, 4.6, -5.4, 6.2, 0.5),
                              (-9.0, 6.4, -7.0, 8.2, 0.36), (3.6, 13.0, 6.4, 12.2, 0.34),
                              (-5.0, 13.6, -7.4, 12.6, 0.34)):
        middle = (0.55 * x0 + 0.45 * x1, 0.45 * y0 + 0.55 * y1)     # creases that run out of the armpits
        img = P.mix(img, SACK_SHADE, P.stroke(x, y, [(x0, y0), middle, (x1, y1)], [w, 0.7 * w, 0.03]))
    sx, sy = x - 13.2, (v - 0.36) * 17.4
    scorch = np.hypot(sx / 3.4, sy / 2.7) + 0.13 * np.sin(6.0 * np.arctan2(sy, sx))
    img = P.mix(img, SACK_SHADE, P.edge(1.1 - scorch, 0.0, 0.02))
    img = P.mix(img, SOOT, P.edge(0.8 - scorch, 0.0, 0.02))
    canvas.px("skirt")[...] = img
    _sacking(canvas, "torso", 46.0, 12.0, rng, 24)
    u, v = canvas.uv("torso")
    img = P.mix(canvas.px("torso"), SACK_SHADE, P.folds(rng, u, v, 18, depth=1.0) * P.edge(0.72 - v, 0.0, 0.03))
    threads = P.line((u * 64.0 + 0.3 * np.sin(v * 9.0)) % 1.0, 0.5, 0.09, 0.05) * \
        P.edge(v, 0.84 + 0.05 * np.sin(u * 60.0), 0.01)
    canvas.px("torso")[...] = P.mix(img, SACK_SHADE, threads)
    _sacking(canvas, "arm", 13.0, 23.0, rng, 16, seams=(0.02,))
    _sacking(canvas, "leg", 18.0, 32.4, rng, 26, base=TROUSERS, seams=(0.02,))
    for name, at in (("arm", (0.78,)), ("leg", (0.5, 0.93))):  # creases that run to where a limb is tied off
        u, v = canvas.uv(name)
        img = canvas.px(name)
        for v0 in at:
            tooth = np.abs(((u * 9.0) % 1.0) - 0.5) * 2.0
            crease = P.edge(0.055 * (1.0 - tooth) ** 2 + 0.012 - np.abs(v - v0), 0.0, 0.003)
            img[...] = P.mix(img, TROUSERS_DARK if name == "leg" else SACK_SHADE, crease)


def _paint_target(canvas: P.Canvas, rng) -> None:
    """The target: rings slapped on with a wide brush, the paint has run, holes where it was hit."""
    u, v = canvas.uv("extra_a")
    x, y = (u - 0.5) * 8.4, (v - 0.5) * 8.4
    turn = np.arctan2(y, x)
    r = np.hypot(x, y) + 0.07 * np.sin(3.0 * turn + 0.6) + 0.04 * np.sin(8.0 * turn)
    img = P.mix(P.flat(u, CREAM), P.shade(CREAM, 0.84), 0.8 * _weave(u, v, 8.4, 8.4, rng, 7))
    rings = np.maximum(P.band(r, 2.5, 3.35), P.band(r, 0.85, 1.7))
    for x0, y0, long in ((-1.9, 2.6, 0.95), (1.1, 2.9, 0.7), (2.4, 1.9, 0.6), (-0.6, 1.4, 0.8)):  # drips
        drip = P.edge(0.16 - np.abs(x - x0), 0.0, 0.03) * P.band(y, y0 - 0.5, y0 + long)
        rings = np.maximum(rings, np.maximum(drip, P.edge(0.2 - np.hypot(x - x0, y - y0 - long), 0.0, 0.03)))
    dry = P.line((r * 7.0 + 0.4 * turn) % 1.0, 0.5, 0.06, 0.04) * (np.sin(turn * 2.0 + 1.0) > 0.55)
    img = P.mix(img, BRICK, rings * (1.0 - 0.8 * dry))
    img = P.mix(img, MUSTARD, P.edge(0.5 - r, 0.0, 0.03))
    for hx, hy, size in ((-1.5, -0.9, 0.3), (2.3, 1.8, 0.27), (0.5, 0.3, 0.2), (-2.6, 1.0, 0.16)):
        hole = np.hypot((x - hx) / 1.2, y - hy) + 0.08 * np.sin(6.0 * np.arctan2(y - hy, x - hx))
        img = P.mix(P.mix(img, SACK_SHADE, P.edge(size + 0.13 - hole, 0.0, 0.03)), INK, P.edge(size - hole, 0.0, 0.03))
    edge = np.hypot(x, y)
    img = P.mix(img, STITCH, P.line((turn * 4.1 / 0.95) % 1.0, 0.5, 0.11, 0.04) * P.band(edge, 3.6, 4.05))
    canvas.put("extra_a", img)
    u, v = canvas.uv("extra_c")  # two patches: mustard with a star, sacking in red checks
    x, y = ((u * 2.0) % 1.0 - 0.5) * 4.0, (v - 0.5) * 4.0
    left = u < 0.5
    img = np.where(left[..., None], P.flat(u, MUSTARD), P.flat(u, SACK))
    check = np.maximum(P.line((x * 1.4) % 1.0, 0.5, 0.14, 0.03), P.line((y * 1.4) % 1.0, 0.5, 0.14, 0.03))
    img = P.mix(img, BRICK, check * ~left)
    img = P.mix(img, CREAM, P.star(x / 4.0, y / 4.0, 0.0, 0.0, 0.32, points=5) * left)
    sewn = np.maximum(_stitches(y, np.abs(x) - 1.72, 0.72, 0.2, 0.09), _stitches(x, np.abs(y) - 1.72, 0.72, 0.2, 0.09))
    img = P.mix(img, STITCH, sewn)
    canvas.put("extra_c", img)


def _paint_face(canvas: P.Canvas, rng) -> None:
    """The face, drawn with a burnt stick: one eye round and surprised, one crossed out, a wide crooked mouth sewn
    across, the tongue out."""
    u, v = canvas.uv("face")
    X = (u - 0.5) * FACE_INCH
    Y = (P.FACE_TOP - P.FACE_EYES) - v * FACE_TALL
    img = P.mix(P.flat(u, SACK), P.shade(SACK, 0.8, (90, 50, 60)), 0.75 * _weave(u, v, FACE_INCH, 12.0, rng, 12))
    seam = np.abs(X) - 5.75
    img = P.mix(img, STITCH, np.maximum(P.line(seam, 0.0, 0.05, 0.03), _stitches(Y, seam, 0.95, 0.36, 0.07)) *
                (np.abs(X) < 7.0))
    for side in (-1.0, 1.0):  # red cheeks, scribbled round and round
        x, y = X - side * 3.75, Y + 1.35
        r, a = np.hypot(x, y * 1.1), np.arctan2(y, x)
        scrawl = P.line((r / 0.36 - a * side / (2.0 * math.pi)) % 1.0, 0.5, 0.2, 0.05) * (r < 0.95)
        img = P.mix(P.mix(img, (232, 150, 112), 0.55 * P.edge(1.0 - r, 0.0, 0.05)), BRICK, 0.85 * scrawl)
    img = _round_eye(img, X - 2.05, Y - 0.45)
    for a, b in (((-1.0, 1.05), (0.95, -0.95)), ((0.9, 1.1), (-0.95, -0.85))):  # the crossed one
        pts = [(-2.1 + a[0] * 1.05, 0.35 + a[1] * 0.95), (-2.02, 0.42), (-2.1 + b[0] * 1.05, 0.35 + b[1] * 0.95)]
        img = P.mix(img, INK, P.stroke(X, Y, pts, [0.2, 0.36, 0.16]))
    for points in ([(1.0, 2.1), (2.0, 2.62), (3.2, 2.35)], [(-3.35, 1.75), (-2.3, 2.15), (-1.1, 1.75)]):  # brows
        img = P.mix(img, INK, P.stroke(X, Y, points, [0.12, 0.3, 0.1]))
    canvas.put("face", _paint_mouth(img, X, Y), body=True)


def _round_eye(img, x, y):
    """A wobbly circle that nobody quite closed, a small dot that looks at its own nose."""
    r = np.hypot(x, y / 1.06) + 0.05 * np.sin(3.0 * np.arctan2(y, x) + 0.5)
    img = P.mix(img, CREAM, P.edge(1.18 - r, 0.0, 0.03))
    ring = [(1.2 * math.cos(a) * (1.0 + 0.012 * k), 1.27 * math.sin(a) * (1.0 + 0.012 * k))
            for k, a in enumerate(np.linspace(1.2, 1.2 + 2.0 * math.pi + 0.35, 22))]
    img = P.mix(img, INK, P.stroke(x, y, ring, [0.13 + 0.1 * abs(math.sin(0.4 * k)) for k in range(22)]))
    dot = P.edge(0.42 - np.hypot(x + 0.38, y + 0.28), 0.0, 0.03)
    return P.mix(P.mix(img, INK, dot), CREAM, P.edge(0.13 - np.hypot(x + 0.5, y + 0.12), 0.0, 0.03))


def _paint_mouth(img, X, Y):
    at = np.linspace(-1.0, 1.0, 17)
    line = [(2.75 * a + 0.1, -2.35 - 0.62 * (1.0 - a * a) + 0.28 * a + 0.07 * math.sin(9.0 * a)) for a in at]
    under = Y < np.interp(X, [p[0] for p in line], [p[1] for p in line])
    lick = np.maximum(np.abs(X - 1.35), np.hypot(X - 1.35, np.minimum(Y + 3.2, 0.0)))   # the tongue hangs out of it
    shape, rim = (P.edge(r - lick, 0.0, 0.03) * under for r in (0.5, 0.62))
    img = P.mix(P.mix(img, INK, rim), (222, 104, 96), shape)
    img = P.mix(img, BRICK, P.line(X, 1.35, 0.05, 0.03) * P.band(Y, -3.45, -2.8))
    img = P.mix(img, INK, P.stroke(X, Y, line, [0.13 + 0.14 * (1.0 - a * a) for a in at]))
    for a in (-0.82, -0.5, -0.18, 0.12, 0.78):  # sewn shut, not very well
        x, y = float(np.interp(a, at, [p[0] for p in line])), float(np.interp(a, at, [p[1] for p in line]))
        img = P.mix(img, INK, P.stroke(X, Y, [(x - 0.05, y + 0.42), (x + 0.06, y - 0.42)], [0.09, 0.15]))
    for end, way in ((line[0], -1.0), (line[-1], 1.0)):
        img = P.mix(img, INK, P.stroke(X, Y, [(end[0] - 0.12 * way, end[1] + 0.3),
                                              (end[0] + 0.12 * way, end[1] - 0.26)], [0.08, 0.2]))
    return img


def _paint_straw(canvas: P.Canvas, rng) -> None:
    """Straw: a bundle of stalks, dark between them, paler toward the tips."""
    for name in ("hair", "sleeve"):
        u, v = canvas.uv(name)
        across = (np.abs(u - 0.5) * 2.0)
        img = P.mix(P.flat(u, STRAW), STRAW_LIGHT, P.edge(v, 0.55 + 0.12 * np.sin(u * 40.0), 0.02) * (across < 0.6))
        img = P.mix(img, STRAW_DARK, P.edge(0.14 - v + 0.1 * np.sin(u * 50.0), 0.0, 0.01))
        for at in (0.2, 0.36, 0.52, 0.69, 0.84):
            wander = at + 0.02 * math.sin(20.0 * at) * v
            img = P.mix(img, STRAW_DARK, P.line(u, wander, 0.022 * (1.0 - 0.6 * v), 0.006))
        canvas.put(name, img)
    u, v = canvas.uv("scalp")
    canvas.put("scalp", P.flat(u, STRAW_DARK))


def _paint_rope(canvas: P.Canvas) -> None:
    """Rope: strands that wind round it; u round it, v along it."""
    u, v = canvas.uv("brim")
    twist = (v * 36.0 + u * 2.0) % 1.0
    img = P.mix(P.flat(u, ROPE), (212, 176, 128), P.line(twist, 0.42, 0.16, 0.05))
    canvas.put("brim", P.mix(img, ROPE_DARK, P.edge(np.abs(twist - 0.5), 0.38, 0.05)))


def _grain(u, v, wide: float, rng, knots: int):
    """Lines of wood grain along v, bent round a few knots. Returns (lines, knots)."""
    x = u * wide
    knot, bend = np.zeros_like(u), np.zeros_like(u)
    for _ in range(knots):
        cu, cv = rng.uniform(0.15, 0.85), rng.uniform(0.15, 0.85)
        d = np.hypot((u - cu) * wide, (v - cv) * wide * 1.6)
        bend += 0.45 * np.sign(u - cu) * np.exp(-(d / 0.8) ** 2)
        knot = np.maximum(knot, np.maximum(P.edge(0.2 - d, 0.0, 0.04), P.line(d, 0.42, 0.05, 0.04)))
    thick = 0.05 + 0.05 * np.sin(v * 17.0 + 3.0 * x) ** 2
    lines = P.line((x * 0.9 + bend + 0.18 * np.sin(v * 11.0 + x)) % 1.0, 0.5, thick, 0.03)
    return lines * (np.sin(v * 23.0 + np.floor(x * 0.9 + bend) * 2.3) > -0.55), knot


def _paint_wood(canvas: P.Canvas, rng) -> None:
    for name, wide, knots in (("hand", 7.0, 3), ("foot", 5.0, 1)):  # the branches, the clogs
        u, v = canvas.uv(name)
        lines, knot = _grain(u, v, wide, rng, knots)
        base = WOOD if name == "hand" else (178, 126, 82)
        img = P.mix(P.flat(u, base), WOOD_LIGHT if name == "hand" else (206, 156, 104), P.line(u, 0.44, 0.07, 0.006))
        canvas.put(name, P.mix(img, WOOD_DARK, np.maximum(lines, knot)), spec=0.05)
    u, v = canvas.uv("foot")  # a carved line round the clog's mouth
    x = np.abs(u - 0.5)
    canvas.px("foot")[...] = P.mix(canvas.px("foot"), WOOD_DARK, P.line(v, 0.58 - 1.4 * x * x, 0.012, 0.004) *
                                   (x < 0.36))
    u, v = canvas.uv("extra_b")  # the board: two planks, chalk marks in fives
    lines, knot = _grain(v, u, 6.0, rng, 2)
    x, y = u * 9.6, v * 6.4
    img = P.mix(P.flat(u, WOOD), WOOD_LIGHT, P.line(v, 0.2, 0.06, 0.006))
    joint = P.line(y, 3.3 + 0.03 * np.sin(x * 2.0), 0.06, 0.02)  # between the two planks
    img = P.mix(img, WOOD_DARK, np.maximum(np.maximum(0.8 * lines, knot), joint))
    chalk = np.zeros_like(u)
    for row, groups in ((1.75, ((1.7, 4), (4.3, 4), (6.9, 4))), (4.85, ((1.7, 4), (4.3, 3)))):
        for x0, count in groups:
            for k in range(count):
                at = x0 - 0.7 + 0.45 * k
                mark = [(at, row - 0.85), (at + 0.1 * math.sin(5.0 * at), row + 0.85)]
                chalk = np.maximum(chalk, P.stroke(x, y, mark, [0.17, 0.13]))
            if count == 4:
                chalk = np.maximum(chalk, P.stroke(x, y, [(x0 - 1.1, row + 0.55), (x0 + 1.05, row - 0.6)],
                                                   [0.13, 0.18]))
    canvas.put("extra_b", P.mix(img, (246, 240, 226), chalk))


FIELD, FIELD_SHADE = (205, 205, 205), (160, 160, 160)  # wool that takes the side's colour, and its folds


def _paint_cloth(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("cloak")  # the scarf, knitted in stripes: wide ones in the side's colour, cream between them
    wool = P.mix(P.flat(u, FIELD), FIELD_SHADE, P.line((u * 10.0) % 1.0, 0.5, 0.08, 0.05))
    canvas.put("cloak", wool)
    canvas.set_team("cloak", np.ones_like(u))
    stripe = np.maximum(P.line((v * 7.5) % 1.0, 0.12, 0.13, 0.02), P.edge(v, 0.95, 0.004)) * 1.0
    cream = P.mix(P.flat(u, CREAM), P.shade(CREAM, 0.82), P.line((u * 10.0) % 1.0, 0.5, 0.08, 0.05))
    canvas.px("cloak")[...] = P.mix(canvas.px("cloak"), cream, stripe)
    canvas.masks("cloak")[..., 2] *= 1.0 - stripe
    u, v = canvas.uv("headgear")  # the hat: worn felt, wrinkled where it broke over
    img = P.mix(P.flat(u, HAT), HAT_DARK, P.edge(np.abs(u - 0.5), 0.34 + 0.02 * np.sin(v * 14.0), 0.004))
    for at, reach in ((0.42, 0.05), (0.5, 0.06), (0.57, 0.045), (0.74, 0.03)):
        bend = at + 0.03 * np.sin(2.0 * math.pi * u + 9.0 * at)
        fold = 0.6 * reach * np.clip(np.sin(2.0 * math.pi * (u - at)), 0.0, 1.0) ** 2
        img = P.mix(img, HAT_DARK, P.edge(fold - np.abs(v - bend), 0.0, 0.004))
    for cu, cv, r in ((0.62, 0.22, 0.02), (0.44, 0.35, 0.026), (0.3, 0.15, 0.018), (0.55, 0.68, 0.022),
                      (0.36, 0.6, 0.016)):
        img = P.mix(img, HAT_LIGHT, P.disc(u, v, cu, cv, r, r * canvas.aspect("headgear")))     # worn to the thread
    seam = (u - 0.72) * 30.0
    img = P.mix(img, HAT_LIGHT, _stitches(v * 20.0, seam, 0.9, 0.3, 0.12) * (v < 0.5))
    canvas.put("headgear", img)


def _paint_brim(canvas: P.Canvas) -> None:
    """The hat's brim (v from the rim to the crown) with a stitched edge."""
    u, v = canvas.uv("skin")
    img = P.mix(P.flat(u, HAT), HAT_DARK, P.edge(v, 0.86, 0.02))
    canvas.put("skin", P.mix(img, HAT_LIGHT, P.line(v, 0.14, 0.035, 0.02) * P.line((u * 30.0) % 1.0, 0.5, 0.28, 0.08)))


def paint(canvas: P.Canvas, rng) -> None:
    _paint_body(canvas, rng)
    _paint_target(canvas, rng)
    _paint_face(canvas, rng)
    _paint_straw(canvas, rng)
    _paint_rope(canvas)
    _paint_wood(canvas, rng)
    _paint_cloth(canvas, rng)
    _paint_brim(canvas)
