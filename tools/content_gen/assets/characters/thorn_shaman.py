"""Thorn Shaman (Ashen Covenant): a feral bog witch-doctor, gentle and a little unsettling; boughs of dead wood on her
brow, a carved mask pushed to the side of her head, a mantle of feathers, a skirt of leaves and charms everywhere. Her
accents are moss-green eyes and a few glowing seeds."""

import math

import numpy as np

from .. import quat as Q
from . import glove, kit, paint as P
from .rig import Dangle

NAME = "thorn_shaman"
TEAM = "covenant"
HOLDS = "hellfire_censer"

BUILD = kit.Build(bust=1.0, waist=0.96, hips=1.04, shoulders=0.98, arms=0.96, head=1.0)

# Her palette: the Covenant's black, navy and dark red; dead wood and bone; brown skin, hair like moss on a dark pond.
SKIN, SKIN_SHADE = (190, 124, 88), (146, 86, 70)
HAIR, HAIR_DARK, HAIR_LIGHT = (46, 72, 62), (25, 41, 43), (134, 178, 112)
HAIR_TIPS = ((98, 134, 72),)
EYE, EYE_DARK, EYE_LIGHT = (122, 186, 74), (30, 84, 48), (212, 246, 150)
BLACK, BLACK_DARK, BLACK_LIGHT = P.COVENANT.cloth, P.COVENANT.cloth_shade, P.COVENANT.cloth_light
NAVY, NAVY_DARK = P.COVENANT.second, P.COVENANT.second_shade
NAVY_LIGHT = (66, 76, 128)
RED_DARK = P.COVENANT.trim_shade
WOOD, WOOD_DARK, WOOD_LIGHT = (92, 74, 66), (52, 40, 40), (146, 124, 106)
BONE, BONE_DARK = (226, 214, 188), (166, 146, 124)
HIDE, HIDE_DARK, HIDE_LIGHT = (84, 60, 50), (52, 36, 34), (120, 90, 72)
PAINT = (190, 34, 44)  # the warpaint on her skin and on the mask
SEED = (170, 255, 110)

SWATCHES = {
    "bone": P.Swatch(BONE, spec=0.15),
    "wood": WOOD,
    "cord": WOOD_DARK,
    "hide": HIDE,
    "hide_light": HIDE_LIGHT,
    "gourd": (128, 88, 52),
    "herb": (74, 104, 58),
    "black": BLACK_DARK,
    "navy": NAVY,
    "seedglow": P.Swatch(SEED, illum=1.0),
    "team": P.Swatch((0, 0, 0), team=True),
}
# Hide strips wound over the whole hand, a bone tile with a glowing seed on the back, a crimson rim.
GLOVES = glove.Look((78, 56, 50), (44, 32, 32), (112, 84, 70), trim=P.COVENANT.trim, plate=BONE, gem=SEED,
                    style="wraps", team=True)
GLOVE_CUT = glove.Cut(top=26.1, flare=0.5)

# Charm strings hang from the boughs: (joint, anchor). Their tips hang CHARM_DROP below.
CHARMS = (("charm_l", (11.8, 83.6, -1.4)), ("charm_r", (-11.8, 83.6, -1.4)), ("charm_rb", (-10.6, 85.4, -3.3)))
CHARM_DROP = 6.0
# The braid over her left shoulder, from the temple to its tie; the loose hank on the right runs the same way.
BRAID = ((4.7, 66.2, 1.6), (5.9, 63.0, 3.6), (6.3, 59.4, 5.7), (6.1, 55.0, 7.7), (5.8, 50.0, 8.6), (5.5, 45.6, 8.0))
BRAID_TIP = (5.2, 38.6, 7.6)


def _mirror(p, sgn: float) -> np.ndarray:
    return np.array([p[0] * sgn, p[1], p[2]])


JOINTS = [
    ("hb1", "chest", (0.0, 51.0, -7.6), Dangle(stiffness=62.0, damping=6.0, hang=0.6, limit=22.0)),
    ("hb2", "hb1", (0.0, 39.5, -8.8), Dangle(tip=(0.0, 27.0, -8.8), stiffness=40.0, damping=4.5, hang=0.85,
                                             limit=35.0, radius=3.0)),
    ("braid_l", "head", BRAID[0], Dangle(stiffness=50.0, damping=5.5, hang=0.85, limit=35.0)),
    ("braid_l2", "braid_l", BRAID[3], Dangle(tip=BRAID_TIP, stiffness=40.0, damping=4.5, hang=0.9, limit=40.0)),
    ("tangle_r", "head", tuple(_mirror(BRAID[0], -1.0)), Dangle(stiffness=50.0, damping=5.5, hang=0.85, limit=35.0)),
    ("tangle_r2", "tangle_r", tuple(_mirror(BRAID[3], -1.0)),
     Dangle(tip=tuple(_mirror(BRAID_TIP, -1.0)), stiffness=40.0, damping=4.5, hang=0.9, limit=40.0)),
    ("cloak_f", "chest", (0.0, 51.0, 7.0), Dangle(tip=(0.0, 44.0, 8.2), stiffness=80.0, damping=6.5, hang=0.6,
                                                  limit=40.0, radius=2.5)),
    ("cloak_b", "chest", (0.0, 50.0, -5.2), Dangle(tip=(0.0, 36.0, -7.6), stiffness=80.0, damping=6.5,
                                                   hang=0.6, limit=30.0, radius=2.5)),
] + [(name, "head", anchor, Dangle(tip=(anchor[0], anchor[1] - CHARM_DROP, anchor[2]), stiffness=55.0,
                                   damping=4.0, hang=1.0, limit=70.0, radius=0.4)) for name, anchor in CHARMS]

# Head tilted to one side and a little down: gentle, and a little unsettling.
STANCE = {"head": Q.chain(Q.rz(-7.0), Q.rx(4.0)), "neck": Q.rz(-3.0)}


def _clip(x, lo=0.0, hi=1.0):
    return min(max(x, lo), hi)


def _unit(d) -> np.ndarray:
    d = np.asarray(d, np.float64)
    return d / max(float(np.linalg.norm(d)), 1e-9)


# ---- feathers and leaves ----

# The outline of a feather or a leaf: (share of its length, share of its half-width).
BLADE = ((0.0, 0.62), (0.28, 1.0), (0.6, 0.94), (0.84, 0.52), (1.0, 0.03))
PLUME = ((0.0, 0.8), (0.3, 1.0), (0.66, 1.0), (0.88, 0.6), (1.0, 0.03))


def _leaf(fig: kit.Figure, root, way, side, width: float, skin, kind: int, curl: float = 0.0, back: bool = False,
          upto: int = 1) -> None:
    """A pointed leaf from `root` along the vector `way`, its blade across `side`; curl lifts the tip off along the
    normal, in inches. kind: 0 crimson, 1 black (the halves of 'brim')."""
    root, way, side = (np.asarray(p, np.float64) for p in (root, way, _unit(side)))
    normal = _unit(np.cross(side, way))
    rows = []
    for t, w in BLADE:
        mid = root + way * t + normal * (curl * t * t)
        edge = side * (width * 0.5 * w)
        rows.append((t, [mid + edge, mid + normal * 0.14 * width * w * (1.0 - t), mid - edge]))
    fig.grid(rows, "brim", skin, outward=root + way * 0.5 - normal * 9.0, u=(0.5 * kind, 0.5 * kind + 0.5),
             back_rect=("team", "black")[kind] if back else None, smooth_angle=44.0, upto=upto)


# ---- the mantle ----

CLOAK_TOP, CLOAK_DROP = 60.2, 24.0      # collar height; how far the back and shoulder points hang below it
CLOAK_REACH = 17.0                      # how far along the arm the shoulder points reach
# The rows of feathers, top row last so it lies over the others: (count per LOD, s at the root, s at the tip, lift off
# the mantle at the root and the tip (inches), third of the 'sleeve' rect).
FEATHER_ROWS = (
    ((24, 14, 10), 0.46, 1.08, 0.2, 0.35, 0),     # the long lower feathers, crimson with black ends
    ((22, 12, 0), 0.2, 0.76, 0.6, 0.95, 1),       # the middle row, navy
    ((16, 12, 0), 0.0, 0.42, 0.6, 1.4, 2),        # the collar, crimson
)


def _push_out(fig: kit.Figure, p: np.ndarray, margin: float) -> np.ndarray:
    """Moves a point out of the torso and the arms so it lies at least `margin` off the skin."""
    p = np.array(p, np.float64)
    if 33.2 < p[1] < 60.4:
        rs, rf, zc = fig.radius("torso", p[1])
        d = math.hypot(p[0] / (rs + margin), (p[2] - zc) / (rf + margin))
        if 1e-6 < d < 1.0:
            p[0], p[2] = p[0] / d, zc + (p[2] - zc) / d
    t = abs(p[0])
    if 5.4 < t < 29.0:
        rs, rf, _ = fig.radius("arm_l" if p[0] > 0 else "arm_r", t)
        d = math.hypot((p[1] - kit.SHOULDER_Y) / (rs + margin), p[2] / (rf + margin))
        if 1e-6 < d < 1.0:
            p[1], p[2] = kit.SHOULDER_Y + (p[1] - kit.SHOULDER_Y) / d, p[2] / d
    return p


def _arm_top(fig: kit.Figure, x: float) -> float:
    """Height of the mantle where it lies over the shoulder and the arm."""
    if x < 8.0:
        return 60.9
    rs, _, _ = fig.radius("arm_l", x)
    return kit.SHOULDER_Y + rs + 0.6


def _drape(fig: kit.Figure, az: float, s: float) -> np.ndarray:
    """Where the mantle would lie at azimuth az and share s if it had no stiffness: down the chest and the back, out
    along the arms."""
    a = math.radians(az)
    y = CLOAK_TOP - s * CLOAK_DROP
    if y >= 52.2:
        down = fig.torso_point(az, y, 0.55 + 0.2 * (CLOAK_TOP - y) / 8.0)
    else:
        down = fig.torso_point(az, 52.2, 0.75 + 0.12 * (52.2 - y))
        down[1] = y
    x = 2.9 + s * CLOAK_REACH
    along = np.array([math.copysign(x, math.sin(a)), _arm_top(fig, x), 0.4 * math.cos(a)])
    w = abs(math.sin(a)) ** 1.6
    return _push_out(fig, down * (1.0 - w) + along * w, 0.55)


class Mantle:
    """The surface the feathers lie on: _drape at every azimuth and share, its creases smoothed out."""
    TURNS, SHARES = np.linspace(0.0, 360.0, 49), np.linspace(0.0, 1.2, 15)

    def __init__(self, fig: kit.Figure):
        table = np.array([[_drape(fig, az, s) for s in self.SHARES] for az in self.TURNS[:-1]])
        for _ in range(3):
            table = 0.5 * table + 0.25 * (np.roll(table, 1, axis=0) + np.roll(table, -1, axis=0))
            table[:, 1:-1] = 0.5 * table[:, 1:-1] + 0.25 * (table[:, :-2] + table[:, 2:])
        self.table = np.concatenate([table, table[:1]])

    def at(self, az: float, s: float) -> np.ndarray:
        """A point of the mantle at azimuth az, s = 0 at the collar .. 1 at the tips of its points."""
        i = (az % 360.0) / 360.0 * (len(self.TURNS) - 1)
        k = _clip(s / self.SHARES[-1], 0.0, 0.9999) * (len(self.SHARES) - 1)
        i0, k0 = min(int(i), len(self.TURNS) - 2), int(k)
        (a, b), (c, d) = self.table[i0:i0 + 2, k0:k0 + 2]
        u, v = i - i0, k - k0
        return (a * (1.0 - v) + b * v) * (1.0 - u) + (c * (1.0 - v) + d * v) * u

    def over(self, az: float, s: float, lift: float) -> np.ndarray:
        """A point `lift` inches over it."""
        p = self.at(az, s)
        across = self.at(az + 5.0, s) - self.at(az - 5.0, s)
        down = self.at(az, s + 0.05) - self.at(az, max(s - 0.05, 0.0))
        normal = _unit(np.cross(across, down))
        return p + normal * math.copysign(lift, normal @ (p - (0.0, 52.0, 0.0)))


def _cloak_end(az: float) -> float:
    """How far the mantle hangs at azimuth az (share of CLOAK_DROP): four points, the front one short."""
    c = math.cos(math.radians(az))
    scoop = 1.0 - 0.2 * abs(math.sin(math.radians(2.0 * az))) ** 0.8
    return scoop * (1.0 - 0.42 * max(c, 0.0) ** 2)


def _cloak_skin(fig: kit.Figure):
    def skin(p):
        x, y, z = float(p[0]), float(p[1]), float(p[2])
        side = "l" if x > 0.0 else "r"
        arm = _clip((abs(x) - 6.8) / 6.0)
        low = _clip((50.0 - y) / 8.0)
        front, back = low * _clip(z / 2.5), low * _clip(-z / 2.5)
        weights = {"chest": (1.0 - arm) * (1.0 - front - back), f"upper_arm_{side}": arm,
                   "cloak_f": front * (1.0 - arm), "cloak_b": back * (1.0 - arm)}
        (n0, w0), (n1, w1) = sorted(weights.items(), key=lambda kv: -kv[1])[:2]
        return fig.skin(n0, n1, w0 / max(w0 + w1, 1e-9))
    return skin


def _even_azimuths(mantle: Mantle, s: float, count: int, shift: float) -> list:
    """`count` azimuths that lie evenly spaced along the mantle at share s of its length, and one more at each end."""
    turns = np.linspace(-180.0, 180.0, 73)
    line = np.array([mantle.at(az, s * _cloak_end(az)) for az in turns])
    length = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
    at = (np.arange(-1, count + 1) + shift) / count
    return [float(np.interp((t % 1.0) * length[-1], length, turns)) + 360.0 * math.floor(t) for t in at]


def _feather(fig: kit.Figure, mantle: Mantle, azs, s0: float, s1: float, lift, third: int, skin) -> None:
    """One feather lying on the mantle from share s0 to s1; azs = its left edge, its rib and its right edge."""
    rows = []
    for t, w in PLUME:
        s, up = s0 + (s1 - s0) * t, lift[0] + (lift[1] - lift[0]) * t
        rows.append((t, [mantle.over(azs[1] + (az - azs[1]) * w, s, up + ridge)
                         for az, ridge in zip(azs, (0.0, 0.2 * (1.0 - t) + 0.04, 0.0))]))
    fig.grid(rows, "sleeve", skin, outward=(0.0, 52.0, 0.0), u=(third / 3.0, (third + 1) / 3.0), smooth_angle=44.0,
             back_rect="team" if third == 0 else None)


def _cloak(fig: kit.Figure, mantle: Mantle) -> None:
    """Three staggered rows of overlapping feathers; far away, where there are fewer, a navy cape under them."""
    skin = _cloak_skin(fig)
    if fig.lod:
        n = fig.pick(0, 14, 12)
        azs = [-180.0 + 360.0 * k / n for k in range(n)]
        rows = [(s, [mantle.at(az, s * _cloak_end(az) * 0.94) for az in azs]) for s in (0.0, 0.5, 1.0)]
        fig.grid(rows, "navy", skin, outward=(0.0, 52.0, 0.0), back_rect="black", closed=True, smooth_angle=44.0)
    for counts, s0, s1, lift0, lift1, third in FEATHER_ROWS:
        n = fig.pick(*counts)
        spots = _even_azimuths(mantle, 0.5 * (s0 + s1), n, 0.5 * (third % 2)) if n else ()
        for k, (before, az, after) in enumerate(zip(spots, spots[1:], spots[2:])):
            end = _cloak_end(az) * (1.0 + 0.05 * math.sin(k * 2.3 + third))
            edges = (az + 0.68 * (before - az), az, az + 0.68 * (after - az))
            _feather(fig, mantle, edges, s0 * end, s1 * end, (lift0, lift1), third, skin)


def _necklace(fig: kit.Figure, mantle: Mantle) -> None:
    """A cord of wooden beads and teeth over the feathers, and a crescent of bone with a glowing seed in it."""
    def at(az: float, lift: float = 1.6) -> np.ndarray:
        return mantle.over(az, (0.1 + 0.24 * math.cos(math.radians(az * 1.5)) ** 2) * _cloak_end(az), lift)
    cord = [at(az) for az in np.linspace(-58.0, 58.0, 9)]
    fig.sweep(cord, 0.12, "cord", "chest", sides=4, smooth_angle=44.0, cap_start=False, cap_end=False, upto=1)
    for az in (-50.0, -40.0, -31.0, -22.0, 22.0, 31.0, 40.0, 50.0):
        if abs(az) in (22.0, 40.0):
            c = at(az, 1.8)
            fig.sweep([c + (0.0, 0.25, 0.0), c - (0.0, 0.5, 0.0), c + (0.0, -1.9, 0.25)], [0.26, 0.36, 0.0], "bone",
                      "chest", sides=5, smooth_angle=44.0, upto=0)
        else:
            fig.gem(at(az, 1.7), 0.5, "wood", "chest", length=1.0, upto=0)
    c = at(0.0, 1.75) - (0.0, 1.2, 0.0)
    horns = [c + (1.75 * math.sin(a), -1.55 * math.cos(a), 0.0) for a in np.linspace(-2.5, 2.5, 11)]
    fig.sweep(horns, [0.0, 0.18, 0.32, 0.44, 0.53, 0.56, 0.53, 0.44, 0.32, 0.18, 0.0], "bone", "chest", sides=6,
              smooth_angle=44.0, upto=1)
    with fig.no_outline():
        fig.gem(c + (0.0, 0.05, 0.1), 0.6, "seedglow", "chest", length=1.45, sides=6, upto=1)


# ---- hair ----

S = kit.Strand
# The fringe has never seen a comb: an under-layer, broad strands swept to her left, loose ones between them.
BANGS_BACK = [S(az, tip, sweep=sw, width=3.0, thick=0.7, lift=0.3, root=72.0, v_end=0.55, upto=2) for az, tip, sw in
              ((-56, 66.4, -4), (-34, 68.1, -6), (-11, 68.5, 4), (13, 68.4, 7), (36, 68.0, 6), (57, 66.4, 4))]
BANGS = [S(az, tip, sweep=sw, width=w, thick=0.85, lift=lift, flick=fl, root=72.2, v_end=0.55, upto=1 if w > 1.5 else 0)
         for az, tip, sw, w, lift, fl in (
             (-64, 62.6, -5, 2.3, 0.6, 0.5), (-51, 66.3, -9, 2.5, 0.7, 0.3), (-40, 67.0, -14, 1.3, 1.0, 0.4),
             (-30, 67.7, -10, 2.6, 0.85, 0.1), (-17, 67.2, -10, 2.2, 0.85, 0.1), (-7, 64.9, 4, 1.5, 1.05, 0.0),
             (2, 66.7, 6, 2.2, 0.9, 0.0), (12, 68.1, 12, 2.3, 0.85, 0.1), (23, 67.5, 14, 2.6, 0.8, 0.1),
             (33, 68.4, 18, 1.2, 1.1, 0.4), (42, 67.0, 12, 2.5, 0.7, 0.3), (56, 64.4, 6, 2.3, 0.6, 0.5))]
SIDES = [S(72, 60.8, sweep=-4, width=1.9, thick=1.0, lift=0.7, flick=0.5, v_end=0.8),
         S(84, 59.6, sweep=3, width=2.4, thick=1.1, lift=0.8, flick=0.9, v_end=0.85),
         S(98, 60.6, sweep=8, width=2.6, thick=1.1, lift=0.9, flick=1.6, v_end=0.85)]
# Hairs that will not lie flat: (azimuth, height of the root, outward, up, back, width).
TUFTS = ((-74, 71.2, -3.4, 0.9, 0.6, 1.1), (-112, 70.0, -3.0, -0.6, 2.0, 1.2))
# The mane down her back to the thighs, over the mantle: (across the shoulders, height of its end, how far the end
# drifts outward, width, how far it lies over the others, highest LOD).
MANE = ((-7.4, 47.0, -2.8, 3.0, 0.0, 1), (-6.0, 38.0, -2.4, 3.7, 0.2, 2), (-4.3, 30.0, -1.8, 4.1, 0.0, 1),
        (-2.6, 24.5, -1.2, 4.2, 0.3, 2), (-0.8, 28.5, -0.6, 4.0, 0.0, 1), (1.0, 22.5, 0.6, 4.2, 0.3, 2),
        (2.8, 27.5, 1.2, 4.0, 0.0, 1), (4.5, 24.5, 2.0, 4.1, 0.3, 2), (6.0, 34.0, 2.6, 3.7, 0.1, 1),
        (7.4, 44.0, 3.0, 3.0, 0.0, 2), (-3.7, 41.0, -2.6, 1.8, 1.0, 0), (0.0, 36.0, 1.6, 1.9, 1.1, 0),
        (3.5, 39.5, 2.8, 1.8, 1.0, 0))


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.5, hairline=70.5, temple=58.0, ear=82.0, nape=62.8, flare=0.4)
    fig.strands(BANGS_BACK)
    fig.strands(BANGS)
    fig.strands(SIDES, mirror=True)
    for az, y, out, up, back, width in TUFTS:
        root = fig.head_point(az, y, 0.1)
        end = root + np.array([out, up, -back])
        fig.lock([root, root + (0.35 * out, 0.8 * up + 0.3, -0.3 * back), end], width, 0.6, "head", sides=4,
                 up=(0, 0.4, 1), root=0.8, v=(0.3, 0.9), upto=0)
    skin = fig.chain_skin("head", "hb1", "hb2")
    for x, end, drift, width, over, upto in MANE:
        fig.lock(_mane_path(fig, x, end, drift, over), width, 1.5 - 0.4 * (over > 0.9), skin, sides=4, up=(0, 0, -1),
                 root=0.75, v=(0.12 if over > 0.9 else 0.245, 0.99), upto=upto)
    _braid(fig)
    _hank(fig)


def _mane_path(fig: kit.Figure, x: float, end: float, drift: float, over: float) -> list:
    """A lock of the mane: down the back of the head, in at the neck, over the mantle in a slow wave, its end turned
    out."""
    az = 180.0 - x * 9.8
    path = [fig.head_point(az, 71.6, 0.3 + 0.3 * over), fig.head_point(az, 68.0, 1.0 + 0.4 * over),
            fig.head_point(az, 64.4, 0.9 + 0.4 * over)]
    round_back = math.sqrt(1.0 - (x / 12.0) ** 2)
    for i, y in enumerate(np.linspace(59.4, end, 4)):
        t = i / 3.0
        z = -float(np.interp(-y, (-59.5, -52.0, -44.0, -34.0, -24.0), (6.4, 8.0, 9.0, 9.3, 8.8))) * round_back
        wave = 0.95 * math.sin(2.4 * i + 0.8 * x) * (i > 0)
        across = x * (0.86, 1.08, 1.2, 1.28)[i] + drift * t ** 2 + wave
        path.append((across, y, z - 0.6 * over + 0.2 * drift * t ** 3))
    return path


def _braid_frame(t: float):
    """Point and tangent of the braid's middle line at share t of its length."""
    pts = kit.spline(BRAID, 4)
    at = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
    point, ahead, behind = (np.array([np.interp(x, at, pts[:, k]) for k in range(3)])
                            for x in (t * at[-1], t * at[-1] + 0.5, t * at[-1] - 0.5))
    return point, _unit(ahead - behind)


BRAID_FACE = np.array([0.35, 0.0, 0.94])  # the braid lies flat on her chest


def _braid(fig: kit.Figure) -> None:
    """One thick braid over her left shoulder, a leaf and a seed in it, bound with crimson cord above its tuft."""
    skin = fig.chain_skin("head", "braid_l", "braid_l2")
    fig.lock([fig.head_point(60, 70.4, 0.4), fig.head_point(70, 68.2, 0.9), np.array(BRAID[0]) + (0.4, -1.4, 0.4)], 2.6,
             1.8, "head", up=(1, 0, 0.6), root=0.9, v=(0.05, 0.4), upto=1)
    count = fig.pick(12, 7, 0)
    for i in range(count):  # plaits from either edge, each dipping under the next one
        (c0, tan), (c1, _), (c2, _) = (_braid_frame(_clip(0.04 + 0.96 * (i + d) / count)) for d in (-0.2, 0.6, 1.9))
        side = _unit(np.cross(tan, BRAID_FACE)) * (1.0 if i % 2 else -1.0) * (0.95 - 0.25 * i / count)
        v0 = 0.25 + 0.3 * i / count
        fig.lock([c0 + side * 0.5, c1 + side * 1.1, c2 - side * 0.55], 2.7 - 0.6 * i / count, 2.1 - 0.4 * i / count,
                 skin, sides=4, up=BRAID_FACE, root=0.7, v=(v0, v0 + 0.14))
    if fig.lod == 2:
        fig.sweep(list(BRAID), (1.4, 1.1), "hair", skin, sides=5, v=(0.3, 0.6))
    end, tan = np.array(BRAID[-1]), _braid_frame(1.0)[1]
    fig.sweep([end - tan * 0.9, end, end + tan * 0.9], [(1.05, 0.95), (1.25, 1.1), (1.0, 0.9)], "team", skin, sides=7,
              smooth_angle=44.0, upto=1)
    fig.gem(end + BRAID_FACE * 1.1, 0.42, "bone", skin, axis=(1, 0, 0), length=2.4, upto=0)
    for dx, dz, length, width, upto in ((0.1, 0.0, 6.6, 2.0, 2), (1.3, 0.2, 5.0, 1.5, 1), (-1.2, 0.3, 5.4, 1.5, 0)):
        a = end + tan * 0.5
        fig.lock([a, a + tan * length * 0.5 + (0.9 * dx, 0.0, 0.5 + dz), a + tan * length + (1.2 * dx, 0.0, dz)], width,
                 1.3, skin, root=0.7, v=(0.55, 1.0), upto=upto)
    at, _ = _braid_frame(0.5)
    _leaf(fig, at + BRAID_FACE * 0.7 + (0.4, 0.5, 0.0), (1.8, 1.4, 0.2), (0.5, -0.8, 0.0), 1.5, skin, 0, 0.4, back=True,
          upto=0)


# The locks of the hank: (inches inward, inches forward, width, thickness, height of the end, drift of the end inward,
# highest LOD).
HANK = ((0.0, 0.0, 2.7, 1.6, 40.0, -0.6, 2), (1.0, 0.5, 1.7, 1.0, 46.5, 1.8, 1), (-1.0, 0.4, 1.8, 1.0, 43.5, -2.0, 1),
        (0.3, 0.9, 1.0, 0.7, 49.0, 0.9, 0))


def _hank(fig: kit.Figure) -> None:
    """The loose hank over her right shoulder, bound twice with crimson cord."""
    skin = fig.chain_skin("head", "tangle_r", "tangle_r2")
    for dx, dz, width, thick, end, drift, upto in HANK:
        path = [fig.head_point(-58 + 3 * dx, 70.6, 0.4), fig.head_point(-70 + 3 * dx, 67.4, 0.9 + 0.3 * dz)]
        ys = np.linspace(62.6, end, 4)
        for i, y in enumerate(ys):
            x, z = (float(np.interp(-y, [-p[1] for p in BRAID], [p[k] for p in BRAID])) for k in (0, 2))
            spread = 0.35 + 0.65 * i / 3.0
            path.append((-x + dx * spread + drift * (i / 3.0) ** 3, y, z + dz * spread))
        fig.lock(path, width, thick, skin, up=(-0.3, 0, 1), root=0.7, v=(0.04, 0.98), upto=upto)
    for y, r in ((57.4, 1.15), (55.6, 1.1)):
        x, z = (float(np.interp(-y, [-p[1] for p in BRAID], [p[k] for p in BRAID])) for k in (0, 2))
        rings = [fig.ring((-x, y + dy, z + 0.25), k * r, 0.8 * k * r, 0.5, skin) for dy, k in
                 ((0.4, 1.0), (0.0, 1.15), (-0.4, 1.0))]
        fig.tube(rings, 7, (0, -1, 0), (0, 0, 1), "team", upto=1 if y > 57.0 else 0)


# ---- on her head ----

BOUGH = ((2.9, 74.2, -0.4), (4.8, 77.4, -0.8), (6.6, 80.4, -1.6), (8.2, 83.2, -2.6), (9.0, 85.6, -3.6),
         (9.2, 87.4, -4.4))  # the main beam on her left, from the root up
BOUGH_R = (1.05, 0.95, 0.82, 0.7, 0.56, 0.4, 0.0)
FORKS = (  # (from, bend, tip, radius at the root, far LOD)
    ((3.6, 75.4, -0.5), (5.2, 76.9, 1.8), (6.0, 78.6, 4.2), 0.56, 2),       # brow tine, forward
    ((5.5, 78.6, -1.0), (6.6, 81.4, 0.8), (6.6, 84.6, 1.8), 0.52, 2),       # second tine, up
    ((7.3, 81.6, -1.9), (10.2, 82.6, -1.6), (13.0, 84.6, -1.3), 0.5, 2),    # outer fork
    ((8.6, 84.4, -3.0), (10.6, 85.4, -3.3), (11.8, 87.4, -3.6), 0.38, 1),   # crown fork
)


def _berries(fig: kit.Figure, at, skin, count: int = 3) -> None:
    """A cluster of crimson berries; the middle level keeps one bigger berry."""
    c = np.asarray(at, np.float64)
    if fig.lod:
        fig.gem(c, 0.62, "team", skin, length=1.0)
        return
    for k in range(count):
        a = 2.0 * math.pi * k / count
        fig.gem(c + (0.45 * math.cos(a), -0.3 * (k % 2), 0.45 * math.sin(a)), 0.46, "team", skin, length=1.0)


def _bough(fig: kit.Figure, sgn: float) -> None:
    """An antler-shaped bough of dead wood with berries and the last red leaves on it."""
    thick = fig.pick(1.0, 1.2, 1.5)  # the far levels keep the crown readable
    beam = [fig.head_point(sgn * 50.0, 71.0, 0.1)] + [_mirror(p, sgn) for p in BOUGH]
    fig.sweep(beam, [r * thick for r in BOUGH_R], "headgear", "head", sides=6, cap_end=False, smooth_angle=44.0)
    for a, b, c, r, far in FORKS:
        r *= thick
        fig.sweep([_mirror(p, sgn) for p in (a, b, c)], [r, r * 0.62, 0.0], "headgear", "head", sides=5, v=(0.3, 1.0),
                  cap_end=False, upto=far)
    _berries(fig, _mirror((5.6, 79.0, -0.2), sgn), "head")
    _berries(fig, _mirror((7.9, 82.4, -1.5), sgn), "head", 2)
    for at, d, width in (((4.0, 76.2, -0.2), (1.9, 0.5, 1.2), 1.3), ((5.2, 78.2, -0.2), (-1.7, 1.3, 1.0), 1.4),
                         ((7.6, 82.0, -1.4), (0.9, 1.6, 1.8), 1.5), ((8.8, 85.0, -3.2), (-1.6, 1.0, 0.6), 1.2)):
        way = _mirror(d, sgn)
        _leaf(fig, _mirror(at, sgn), way, np.cross(way, (0.2 * sgn, -0.4, 1.0)), width, "head", 0, 0.3, back=True,
              upto=0)


def _circlet(fig: kit.Figure) -> None:
    """A vine of thorns twisted round her head under the boughs."""
    n = fig.pick(16, 9, 0)
    if not n:
        return

    def at(az: float, out: float) -> np.ndarray:
        a = math.radians(az)
        return fig.head_point(az, 70.7 + 0.3 * math.sin(3.0 * a) - 0.6 * math.cos(a), out)
    fig.sweep([at(360.0 * k / n, 1.25) for k in range(n + 1)], 0.3, "headgear", "head", sides=4, up=(0, 1, 0),
              v=(0.0, 0.5), cap_start=False, cap_end=False, smooth_angle=44.0)
    for k in range(10):
        az = 66.0 + 228.0 * k / 9  # none over the fringe
        a = math.radians(az)
        d = np.array([math.sin(a), 0.75 if k % 2 else -0.5, math.cos(a)])
        fig.sweep([at(az, 1.35), at(az, 1.35) + d * 1.0], [0.18, 0.0], "cord", "head", sides=3, upto=0)


# The mask on the left side of her head: (height over its middle, half-width) from the brow to the chin.
MASK_AT, MASK_AZ = 69.6, 86.0
MASK_ROWS = ((2.9, 1.2), (2.2, 1.95), (0.9, 2.3), (-0.5, 2.15), (-1.7, 1.55), (-2.7, 0.55))


def _mask(fig: kit.Figure) -> None:
    """A carved spirit mask pushed to the side of her head, with a crest of red leaves behind it."""
    a = math.radians(MASK_AZ)
    middle = fig.head_point(MASK_AZ, MASK_AT, 1.55)
    face = _unit((math.sin(a), 0.22, math.cos(a)))
    tilt = math.radians(-16.0)
    across = _unit(np.cross((0.0, 1.0, 0.0), face))
    up = np.cross(face, across)
    across, up = across * math.cos(tilt) + up * math.sin(tilt), up * math.cos(tilt) - across * math.sin(tilt)

    def at(x: float, y: float, w: float) -> np.ndarray:
        nose = 0.35 * math.exp(-(x / 0.3) ** 2) * math.exp(-((y + 0.3) / 1.1) ** 2)
        return middle + across * x * w + up * y + face * (0.85 * (1.0 - x * x) - 0.05 * y * y + nose)
    rows = [((2.9 - y) / 5.6, [at(x, y, w) for x in (-1.0, -0.55, 0.0, 0.55, 1.0)]) for y, w in MASK_ROWS]
    fig.grid(rows, "extra_a", "head", outward=middle - face * 9.0, back_rect="wood", smooth_angle=44.0)
    for x, spread, length in ((-0.75, -1.5, 2.6), (0.0, 0.0, 3.0), (0.75, 1.5, 2.6)):
        root = middle + across * x * 1.4 + up * 2.2 - face * 0.05
        _leaf(fig, root, up * length + across * spread - face * 0.3, across - up * 0.5 * spread, 1.7, "head", 0, 0.2,
              back=True)


def _ear_leaves(fig: kit.Figure) -> None:
    """Three red leaves and a sprig of berries tucked behind her right ear."""
    root = fig.head_point(-88.0, 69.2, 1.2)
    for way, width in (((-1.6, 2.4, 0.4), 1.6), ((-2.7, 1.0, -0.4), 1.7), ((-2.2, -0.7, -0.6), 1.5)):
        _leaf(fig, root, way, np.cross(way, (-0.4, 0.0, 1.0)), width, "head", 0, 0.4, back=True)
    _berries(fig, root + (-0.5, 0.2, 0.6), "head")


def _charm(fig: kit.Figure, joint: str, anchor, kind: int) -> None:
    """A string of beads hanging from a bough, ending in a black feather, a bird's skull or a cage of seeds."""
    a = np.asarray(anchor, np.float64)
    end = a - (0.0, 3.2, 0.0)
    fig.sweep([a, end], 0.09, "cord", joint, sides=3, upto=1)
    for k, rect in enumerate(("wood", "bone", "wood")):
        fig.gem(a - (0.0, 0.8 + 0.95 * k, 0.0), 0.34, rect, joint, length=1.7 if rect == "bone" else 1.0, upto=0)
    if kind == 0:
        for dx, length in ((0.0, 4.6), (0.8, 3.4)):
            _leaf(fig, end, (dx, -length, 0.0), (1.0, 0.2 * dx, 0.0), 1.6, joint, 1 if dx == 0.0 else 0, 0.3, back=True)
    elif kind == 1:
        fig.sweep([end + (0.0, 0.3 - y, z) for y, z in ((0.0, -0.8), (0.1, -0.3), (0.5, 0.5), (0.9, 1.2), (1.5, 2.4))],
                  [0.0, 0.75, 0.8, 0.35, 0.0], "bone", joint, sides=6)
        _leaf(fig, end - (0.0, 0.6, 0.3), (0.0, -3.4, 0.0), (1.0, 0.0, 0.0), 1.3, joint, 0, 0.2, back=True)
    else:
        with fig.no_outline():
            fig.gem(end - (0.0, 1.3, 0.0), 0.55, "seedglow", joint, length=1.3, sides=6, upto=2)
        for sgn in (1.0, -1.0):
            fig.sweep([end + (sgn * x, -y, 0.0) for x, y in ((0.0, 0.0), (0.9, 0.7), (0.95, 1.7), (0.0, 2.7))], 0.13,
                      "wood", joint, sides=4, upto=0)


def _headgear(fig: kit.Figure) -> None:
    with fig.no_outline():  # a glowing edge round every fork would turn the crown into a red scribble
        for _, sgn in fig.sides:
            _bough(fig, sgn)
        _circlet(fig)
        for kind, (joint, anchor) in enumerate(CHARMS):
            _charm(fig, joint, anchor, kind)
    _mask(fig)
    _ear_leaves(fig)


# ---- skirt, belt ----

SKIRT = ((41.4, 5.3, 4.0, 0.1), (39.2, 7.3, 5.4, 0.0), (31.0, 9.2, 7.0, 0.0), (22.0, 10.3, 7.9, 0.2),
         (13.8, 11.1, 8.7, 0.3))
TRIM_V = 0.75  # below here the skirt rect is a woven border
SKIRT_COLUMNS = 28


def _skirt_hem(az: float) -> float:
    """Extra length of the skirt: longer behind, cut in points."""
    back = (1.0 - math.cos(math.radians(az))) / 2.0
    return 3.6 * back + 1.5 * abs(math.sin(math.radians((az + 90.0) * SKIRT_COLUMNS / 4.0)))


def _skirt_point(az: float, y: float, out: float) -> np.ndarray:
    """A point `out` inches off the skirt at azimuth az and height y."""
    ys = [r[0] for r in SKIRT][::-1]
    rs, rf, z = (float(np.interp(y, ys, [r[k] for r in SKIRT][::-1])) for k in (1, 2, 3))
    a = math.radians(az)
    return np.array([(rs + out) * math.sin(a), y, z + (rf + out) * math.cos(a)])


def _skirt(fig: kit.Figure) -> None:
    """The navy skirt with its woven border, and a ragged black one under it."""
    hang = fig.hang_skin()
    fig.skirt(SKIRT, skin=hang, columns=SKIRT_COLUMNS, hem=_skirt_hem, under=None)
    n = fig.pick(SKIRT_COLUMNS, 14, 14)
    turns = [-90.0 + 360.0 * (k + 0.5) / n for k in range(n)]
    under = [(s, [_skirt_point(az, y, -0.9) - (0.0, s * (1.4 * _skirt_hem(az) + low + 1.8 * (k % 2)), 0.0)
                  for k, az in enumerate(turns)]) for s, y, low in ((0.0, 28.0, 0.0), (1.0, SKIRT[-1][0], 0.6))]
    fig.grid(under, "black", hang, outward=(0.0, 24.0, 0.0), closed=True, smooth_angle=44.0, upto=1)
    with fig.no_outline():
        fig.grid([(s, points[::-1]) for s, points in under], "black", hang, closed=True, smooth_angle=44.0, upto=1)


def _skirt_leaves(fig: kit.Figure) -> None:
    """Two rows of big leaves that hang from the belt over the skirt, black under crimson, open at the front."""
    hang = fig.hang_skin()
    for kind, n, length, top, out in ((1, 9, 15.5, 41.2, 0.4), (0, 8, 11.0, 41.8, 0.85)):
        for k in range(n):
            az = 34.0 + 292.0 * (k + 0.5) / n
            end = top - length * (1.0 + 0.12 * math.sin(2.7 * k + kind))
            a, rows = math.radians(az), []
            side = np.array([math.cos(a), 0.0, -math.sin(a)])
            for t, w in BLADE:
                y = top + (end - top) * t
                mid = _skirt_point(az, y, out + 0.9 * t * t)
                edge = side * (6.0 - 0.6 * kind) * 0.5 * w * (0.75 + 0.35 * t)
                drop = np.array([math.sin(a), 0.0, math.cos(a)]) * (0.35 * w)
                rows.append((t, [mid + edge - drop, mid + 0.4 * drop, mid - edge - drop]))
            fig.grid(rows, "brim", hang, outward=(0.0, 34.0, 0.0), u=(0.5 * kind, 0.5 * kind + 0.5),
                     back_rect=("team", "black")[kind], smooth_angle=44.0, upto=2 if kind == 0 else 1)


APRON = ((41.6, 3.1), (37.6, 3.5), (32.0, 4.0), (25.5, 4.4), (19.0, 4.8), (13.4, 5.1))  # (height, half-width)


def _apron(fig: kit.Figure) -> None:
    """A crimson panel down her front, bordered in bone thread and cut in three points, a tree sewn on it in bone."""
    skin, cols = fig.hang_skin(), fig.pick(7, 5, 3)

    def at(x: float, y: float, out: float) -> np.ndarray:
        rs = _skirt_point(90.0, y, 0.0)[0]
        return _skirt_point(math.degrees(math.asin(x / (rs + out))), y, out)
    rows = []
    for i, (y, half) in enumerate(APRON):
        s, points = i / (len(APRON) - 1), []
        for c in range(cols):
            x = 2.0 * c / (cols - 1) - 1.0
            tip = 2.0 * abs(math.cos(1.5 * math.pi * x)) if i == len(APRON) - 1 else 0.0
            points.append(at(x * half, y, 0.75 + 0.4 * s) - (0.0, tip, 0.0))
        rows.append((s, points))
    fig.grid(rows, "cloak", skin, outward=(0.0, 30.0, 0.0), back_rect="black")
    middle, rad = 28.8, 2.95
    ring = [at(rad * math.sin(a), middle + rad * math.cos(a), 1.05) for a in np.linspace(0.0, 2.0 * math.pi, 17)]
    fig.sweep(ring, 0.2, "bone", skin, sides=4, smooth_angle=44.0, cap_start=False, cap_end=False, upto=1)
    trunk = [at(0.0, middle + y, 1.05) for y in (-1.7, -0.6, 0.6, 1.5)]
    fig.sweep(trunk, [0.4, 0.32, 0.26, 0.1], "bone", skin, sides=4, smooth_angle=44.0, upto=1)
    for turn, low, width in ((18.0, 0.7, 0.18), (46.0, 0.1, 0.22), (76.0, -0.7, 0.24), (146.0, -1.6, 0.26)):
        for sgn in (1.0, -1.0):  # boughs from either side of the trunk to the ring; the last pair is its roots
            a = math.radians(turn)
            end = np.array([sgn * rad * math.sin(a), middle + rad * math.cos(a)])
            start, knee = np.array([0.0, middle + low]), np.array([0.75 * end[0], middle + low - 0.1])
            curve = [(1 - t) ** 2 * start + 2 * t * (1 - t) * knee + t * t * end for t in (0.0, 0.35, 0.7, 1.0)]
            fig.sweep([at(x, y, 1.05) for x, y in curve], [width, 0.85 * width, 0.65 * width, 0.06], "bone", skin,
                      sides=4, smooth_angle=44.0, upto=1 if turn == 46.0 else 0)
    with fig.no_outline():
        for x, y in ((2.12, 30.85), (-2.12, 30.85), (0.0, 31.75)):  # its fruit
            fig.gem(at(x, y, 1.15), 0.38, "seedglow", skin, length=1.2, upto=0)
    for x in (-0.67, 0.0, 0.67):
        tip = at(x * APRON[-1][1], APRON[-1][0], 1.2) - (0.0, 2.5, 0.0)
        fig.gem(tip, 0.42, "bone", skin, length=1.7, upto=0)


def _belt(fig: kit.Figure) -> None:
    """The crimson sash, a rope wound twice over it, and a carved disc of wood with a seed in it for a buckle."""
    waist = ("spine", "pelvis", 0.6)
    fig.shell("torso", 40.4, 44.4, "extra_b", offset=lambda s: 1.0 + 0.5 * s, sides=16, v=(0.0, 0.5))
    for y, tilt in ((42.9, 0.35), (41.7, -0.3)):
        rope = [fig.torso_point(az, y + tilt * math.sin(math.radians(az)), 1.55) for az in np.linspace(0.0, 360.0, 17)]
        fig.sweep(rope, 0.3, "hide_light", waist, sides=4, up=(0, 1, 0), smooth_angle=44.0, cap_start=False,
                  cap_end=False, upto=0)
    c = fig.torso_point(0.0, 42.3, 2.0)
    for z, r, rect in ((0.0, 1.75, "wood"), (0.25, 1.3, "bone"), (0.45, 0.95, "wood")):
        fig.sweep([c + (0.0, 0.0, z - 0.3), c + (0.0, 0.0, z), c + (0.0, 0.0, z + 0.05)], [r, r, 0.8 * r], rect, waist,
                  sides=8, up=(0, 1, 0), smooth_angle=30.0, upto=1 if r > 1.5 else 0)
    with fig.no_outline():
        fig.gem(c + (0.0, 0.0, 0.6), 0.55, "seedglow", waist, axis=(0, 0, 1), length=0.7, sides=6, upto=1)


def _bead_string(fig: kit.Figure, az: float, length: float) -> None:
    """A string of bone and wooden beads hanging from the belt down the leaves, ending in a feather."""
    skin = fig.hang_skin()
    pts = [_skirt_point(az, y, 1.5) for y in np.linspace(41.0, 41.0 - length, 7)]
    with fig.no_outline():
        fig.sweep([pts[0], pts[3], pts[6]], 0.08, "cord", skin, sides=3, upto=0)
    for k, p in enumerate(pts[1:]):
        fig.gem(p, 0.36, "bone" if k % 3 == 1 else "wood", skin, length=1.7 if k % 3 == 1 else 1.0, upto=0)
    a = math.radians(az)
    _leaf(fig, pts[-1], (0.0, -3.6, 0.0), (math.cos(a), 0.0, -math.sin(a)), 1.4, skin, 1, 0.3, back=True, upto=0)


def _at_hip(az: float, y: float, out: float) -> tuple:
    """A place `out` inches off the skirt, the direction along the belt there and the one away from her."""
    a = math.radians(az)
    along, away = np.array([math.cos(a), 0.0, -math.sin(a)]), np.array([math.sin(a), 0.0, math.cos(a)])
    return _skirt_point(az, y, out), along, away


GOURD = ((2.9, 0.3), (2.2, 0.32), (1.6, 0.7), (1.0, 0.75), (0.4, 0.5), (-0.4, 1.1), (-1.3, 1.25), (-2.2, 0.7),
         (-2.4, 0.0))  # (height, radius) from the neck down
POUCH = ((2.4, 0.7, 0.45), (1.7, 0.95, 0.6), (0.3, 1.7, 1.0), (-1.1, 1.6, 0.95), (-1.9, 0.0, 0.0))


def _pouch_and_gourd(fig: kit.Figure) -> None:
    """On her left hip: a hide pouch tied with crimson and a gourd with a corded waist."""
    c, side, out = _at_hip(104.0, 37.6, 2.2)
    fig.sweep([c + (0.0, y, 0.0) for y, _, _ in POUCH], [(wide, deep) for _, wide, deep in POUCH], "hide", "pelvis",
              sides=6, up=out, upto=1)
    fig.sweep([c + (0.0, 1.95, 0.0), c + (0.0, 1.45, 0.0)], (0.98, 0.68), "team", "pelvis", sides=8, up=out, upto=0)
    _leaf(fig, c + out * 0.9 + (0.0, 1.2, 0.0), (0.0, -2.2, 0.0), side, 1.5, "pelvis", 0, 0.1, upto=0)
    c, _, _ = _at_hip(62.0, 37.2, 2.0)
    fig.sweep([c + (0.0, y, 0.0) for y, _ in GOURD], [r for _, r in GOURD], "gourd", "pelvis", sides=6,
              smooth_angle=44.9, upto=1)
    fig.sweep([c + (0.0, 0.65, 0.0), c + (0.0, 0.2, 0.0)], 0.66, "cord", "pelvis", sides=6, upto=0)


def _herbs_and_skull(fig: kit.Figure) -> None:
    """On her right hip: a bundle of herbs and the skull of a bird."""
    c, side, out = _at_hip(-66.0, 38.2, 1.7)
    for dx, length, rect in ((-0.7, 4.2, "herb"), (0.0, 5.0, "team"), (0.7, 4.0, "herb")):
        stem = [c + side * dx * x + (0.0, y, 0.0) for x, y in ((0.3, 2.2), (0.8, 0.0), (1.9, 2.0 - length))]
        fig.lock(stem, 1.3, 0.8, ("pelvis", "thigh_r", 0.8), rect=rect, sides=4, up=out, root=0.4, v=(0.5, 0.5), upto=0)
    fig.sweep([c + (0.0, 1.5, 0.0), c + (0.0, 0.9, 0.0)], (0.72, 0.6), "cord", "pelvis", sides=6, up=out, upto=0)
    c, side, out = _at_hip(-108.0, 37.8, 1.6)
    fig.sweep([c + (0.0, y, 0.0) + out * z for y, z in ((1.2, 0.0), (0.8, 0.0), (0.0, 0.1), (-0.8, 0.4), (-2.8, 1.1))],
              [0.0, 1.0, 1.2, 0.6, 0.0], "bone", "pelvis", sides=7, up=out, upto=1)
    with fig.no_outline():
        for sgn in (1.0, -1.0):
            fig.gem(c + side * 0.55 * sgn + out, 0.34, "black", "pelvis", axis=out, length=0.6, sides=6, upto=0)


# ---- arms and legs ----

def _ruffle(fig: kit.Figure, part: str, rows, points: float, skin, n: int = 16) -> None:
    """A ring of leaf points round a limb: rows of (position along it, inches off the skin); the last row is cut."""
    n = fig.pick(n, 8, 0)
    if not n:
        return
    arm, sgn = part.startswith("arm"), 1.0 if part.endswith("_l") else -1.0
    grid = []
    for i, (t, out) in enumerate(rows):
        across, deep, z = fig.radius(part, t)
        ring = []
        for k in range(n):
            a, tip = 2.0 * math.pi * k / n, points if i == len(rows) - 1 and k % 2 else 0.0
            x, y = (across + out) * math.cos(a), (deep + out) * math.sin(a)
            ring.append((sgn * (t - tip), kit.SHOULDER_Y + x, z + y) if arm else (sgn * kit.HIP_X + x, t - tip, z + y))
        grid.append((i / (len(rows) - 1), ring))
    t = rows[1][0]
    middle = (sgn * t, kit.SHOULDER_Y, 0.0) if arm else (sgn * kit.HIP_X, t, 0.0)
    fig.grid(grid, "team", skin, outward=middle, back_rect="black", closed=True, smooth_angle=44.0)


def _arms(fig: kit.Figure) -> None:
    """Navy sleeves under the mantle, forearms wrapped in crimson under a ruffle of leaves, bangles."""
    for side, sgn in fig.sides:
        arm = f"arm_{side}"
        fig.shell(arm, 5.4, kit.ARM_END, "arm", sides=8)
        fig.shell(arm, 5.4, 12.4, "extra_c", offset=lambda s: 0.3 + 0.45 * s, sides=8, v=(0.0, 0.4), upto=1)
        fig.shell(arm, 17.6, 24.2, "extra_b", offset=0.26, sides=10, v=(0.5, 1.0))
        _ruffle(fig, arm, ((18.0, 0.3), (17.5, 0.5), (16.9, 0.62)), 1.1, (f"forearm_{side}", f"upper_arm_{side}", 0.5))
        for lo, rect, off in ((24.4, "bone", 0.36), (25.2, "wood", 0.34)):
            fig.shell(arm, lo, lo + 0.6, rect, offset=off, sides=8, upto=0)
    _thorn_bracelet(fig)


def _thorn_bracelet(fig: kit.Figure) -> None:
    """A twisted thorn vine round her left glove's cuff (the right hand stays free for the focus)."""
    t0 = 26.8
    rs, rf, _ = fig.radius("arm_l", t0)

    def at(th: float, out: float) -> np.ndarray:
        return np.array([t0 + 0.35 * math.sin(3.0 * th), kit.SHOULDER_Y + (rs + out) * math.cos(th),
                         (rf + out) * math.sin(th)])
    turns = np.linspace(0.0, 2.0 * math.pi, 13)
    fig.sweep([at(th, 0.62) for th in turns], 0.2, "wood", "forearm_l", sides=4, cap_start=False, cap_end=False,
              smooth_angle=44.0, upto=0)
    for th in np.linspace(0.4, 5.6, 5):
        d = np.array([0.25, math.cos(th), math.sin(th)])
        fig.sweep([at(th, 0.75), at(th, 0.75) + d * 0.7], [0.12, 0.0], "cord", "forearm_l", sides=3, upto=0)


def _boots(fig: kit.Figure) -> None:
    """Black leggings and soft hide boots: a laced shaft, a cuff of red leaves tied with cord, a sewn-on toe."""
    for side, sgn in fig.sides:
        leg, shin = f"leg_{side}", f"shin_{side}"
        fig.foot(side, size=0.88)
        toe = [(sgn * kit.HIP_X, y, z) for y, z in ((1.12, 4.2), (1.12, 5.4), (1.05, 7.0), (1.0, 8.0), (1.5, 8.9))]
        fig.sweep(toe, [(1.9, 1.12), (1.86, 1.1), (1.5, 0.98), (0.8, 0.62), (0.0, 0.0)], "hide", f"foot_{side}",
                  sides=8, up=(0, 1, 0), smooth_angle=44.9, upto=0)
        seam = [(sgn * kit.HIP_X + 1.95 * math.sin(a), 1.12 + 1.2 * math.cos(a), 4.3 + 0.5 * math.cos(a))
                for a in np.linspace(-1.5, 1.5, 7)]
        fig.sweep(seam, 0.13, "hide_light", f"foot_{side}", sides=3, smooth_angle=44.0, upto=0)
        fig.shell(leg, 11.0, 17.6, "leg", sides=9, cap_hi="black", upto=1)
        fig.shell(leg, 3.4, 12.6, "extra_c", offset=lambda s: 0.62 - 0.22 * s, sides=11, v=(0.45, 1.0))
        _ruffle(fig, leg, ((12.9, 0.42), (11.9, 0.8), (10.9, 1.2)), 1.5, shin)
        across, deep, z = fig.radius(leg, 12.3)
        cord = [(sgn * kit.HIP_X + (across + 0.72) * math.sin(a), 12.4, z + (deep + 0.72) * math.cos(a))
                for a in np.linspace(0.0, 2.0 * math.pi, 11)]
        fig.sweep(cord, 0.2, "cord", shin, sides=4, up=(0, 1, 0), smooth_angle=44.0, cap_start=False, cap_end=False,
                  upto=0)
        for k, x in enumerate((-0.5, 0.45)):  # its ends, a bead on each
            top = np.array([sgn * kit.HIP_X + x * 0.6, 12.3, z + deep + 0.95])
            end = top + (x * 1.3, -2.6 - 0.9 * k, 0.45)
            fig.sweep([top, (top + end) / 2.0 + (0.0, 0.0, 0.35), end], 0.11, "cord", shin, sides=3, upto=0)
            fig.gem(end - (0.0, 0.3, 0.0), 0.34, "bone" if k else "wood", shin, length=1.3, upto=0)


def build(fig: kit.Figure) -> None:
    fig.shell("torso", 40.0, 60.4, "torso", offset=0.12, sides=12, cap_hi="skin")
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.hand(side, cut=GLOVE_CUT)
    _hair(fig)
    _headgear(fig)
    mantle = Mantle(fig)
    _cloak(fig, mantle)
    _necklace(fig, mantle)
    _skirt(fig)
    _skirt_leaves(fig)
    _apron(fig)
    _belt(fig)
    _pouch_and_gourd(fig)
    _herbs_and_skull(fig)
    for az, length in ((84.0, 11.0), (-88.0, 12.0)):
        _bead_string(fig, az, length)
    _arms(fig)
    _boots(fig)


# ---- paint ----

FIELD, FIELD_SHADE, FIELD_PEN = (205, 205, 205), (146, 146, 146), (92, 92, 92)  # crimson cloth before the team colour


def _thread(canvas: P.Canvas, name: str, mask, colour=BONE) -> None:
    """Embroidery over a rect: thread keeps its own colour on the team's cloth."""
    canvas.px(name)[...] = P.mix(canvas.px(name), colour, mask)
    canvas.masks(name)[..., 2] *= 1.0 - np.asarray(mask, np.float32)


def _pen(canvas: P.Canvas, name: str, mask, tone=FIELD_PEN) -> None:
    """Lines and shadows on the team's cloth, in darker tones of its own colour."""
    canvas.px(name)[...] = P.mix(canvas.px(name), tone, mask)


def _paint_feathers(canvas: P.Canvas) -> None:
    """'sleeve' holds the feathers of the three rows side by side, roots at the top."""
    u, v = canvas.uv("sleeve")
    third = np.minimum((u * 3.0).astype(int), 2)
    x = np.abs((u * 3.0) % 1.0 - 0.5)  # 0 on the rib
    navy = third == 1
    base, dark = (P.steps((third + 0.5) / 3.0, colours) for colours in ((FIELD, NAVY, FIELD),
                                                                       (FIELD_SHADE, NAVY_DARK, FIELD_SHADE)))
    barbs = P.line((v * 7.0 - x * 2.4) % 1.0, 0.5, 0.05, 0.05) * P.edge(x, 0.08, 0.02) * P.edge(0.3 - x, 0.0, 0.02)
    canvas.put("sleeve", P.mix(base, dark, np.maximum(P.edge(x, 0.33, 0.01), barbs)))
    canvas.set_team("sleeve", ~navy)
    rib = P.line(x, 0.0, 0.05 * (1.0 - 0.8 * v), 0.012)
    edge = P.edge(x + 0.03 * v, 0.455, 0.012)
    _pen(canvas, "sleeve", rib * ~navy)
    _pen(canvas, "sleeve", np.maximum(rib, edge) * navy, NAVY_LIGHT)
    chevron = v - 0.4 * x  # the long feathers end in black under a line of bone
    _thread(canvas, "sleeve", P.edge(chevron, 0.72, 0.006) * (third == 0), BLACK_DARK)
    _thread(canvas, "sleeve", P.line(chevron, 0.72, 0.018, 0.005) * (third == 0))


def _paint_leaves(canvas: P.Canvas) -> None:
    """'brim': a crimson leaf and a black one side by side, stem at the top, ribs and veins drawn in pen."""
    u, v = canvas.uv("brim")
    black = u >= 0.5
    x = np.abs((u * 2.0) % 1.0 - 0.5)
    img = np.where(black[..., None], P.flat(u, BLACK), P.flat(u, FIELD))
    canvas.put("brim", img)
    canvas.set_team("brim", ~black)
    shade_ = P.edge(x, 0.34, 0.01)
    vein = P.line((v * 6.0 - x * 2.6) % 1.0, 0.5, 0.05 * (1.0 - 1.4 * x), 0.03) * P.edge(0.42 - x, 0.0, 0.02)
    rib = P.line(x, 0.0, 0.035 * (1.0 - 0.7 * v), 0.01)
    lines = np.maximum(rib, vein)
    _pen(canvas, "brim", shade_ * ~black, FIELD_SHADE)
    _pen(canvas, "brim", lines * ~black)
    _pen(canvas, "brim", shade_ * black, BLACK_DARK)
    _pen(canvas, "brim", lines * black, BLACK_LIGHT)


def _paint_skirt(canvas: P.Canvas, rng) -> None:
    """The navy skirt; its border: bone lines, crimson with black thorns and a seed of bone over each."""
    u, v = canvas.uv("skirt")
    skirt = P.mix(P.flat(u, NAVY), NAVY_DARK, P.folds(rng, u, v / TRIM_V, 20, depth=0.9) * (v < TRIM_V))
    trim = P.edge(v, TRIM_V, 0.002)
    canvas.put("skirt", P.mix(skirt, FIELD, trim))
    canvas.set_team("skirt", trim)
    t = (v - TRIM_V) / (1.0 - TRIM_V)
    _thread(canvas, "skirt", P.line(t, 0.15, 0.045, 0.02), BLACK_DARK)
    _thread(canvas, "skirt", np.maximum(P.line(t, 0.05, 0.05, 0.02), P.line(t, 0.94, 0.045, 0.02)))
    tooth = np.abs(((u * 28.0) % 1.0) - 0.5) * 2.0
    _thread(canvas, "skirt", P.edge(t, 0.42 + 0.42 * tooth, 0.03) * P.edge(0.9 - t, 0.0, 0.02), BLACK_DARK)
    _thread(canvas, "skirt", P.edge(t, 0.62 + 0.3 * tooth, 0.03) * P.edge(0.84 - t, 0.0, 0.02), RED_DARK)
    cell = (u * 28.0) % 1.0 - 0.5
    _thread(canvas, "skirt", P.edge(1.0 - np.abs(cell) / 0.16 - np.abs(t - 0.3) / 0.13, 0.0, 0.1))


def _paint_apron(canvas: P.Canvas) -> None:
    """The panel down her front: crimson, a border of bone thread and stitches, a zigzag over the points."""
    u, v = canvas.uv("cloak")
    x = np.abs(u - 0.5)
    canvas.put("cloak", P.flat(u, FIELD))
    canvas.set_team("cloak", np.ones_like(u))
    cell, down = (u * 6.0) % 1.0 - 0.5, (v * 13.0) % 1.0 - 0.5  # a lattice woven into the cloth, a seed in every cell
    lattice = np.minimum(np.abs(np.abs(cell) + np.abs(down) - 0.5), np.hypot(cell, down) + 0.02)
    _pen(canvas, "cloak", P.line(lattice, 0.0, 0.05, 0.03) * P.edge(0.77 - v, 0.0, 0.004), FIELD_SHADE)
    _thread(canvas, "cloak", P.edge(x, 0.465, 0.006), BLACK_DARK)
    _thread(canvas, "cloak", P.line(x, 0.43, 0.014, 0.005))
    _thread(canvas, "cloak", P.line(x, 0.375, 0.012, 0.005) * P.line((v * 34.0) % 1.0, 0.5, 0.3, 0.06))
    inside = P.edge(0.41 - x, 0.0, 0.005)
    saw = np.abs(((u * 6.0) % 1.0) - 0.5) * 2.0
    for at, colour in ((0.79, BLACK_DARK), (0.815, BONE), (0.86, BLACK_DARK)):
        _thread(canvas, "cloak", P.line(v, at + 0.05 * saw, 0.009, 0.004) * inside, colour)


def _paint_wraps(canvas: P.Canvas) -> None:
    """'extra_b': the woven sash above, the crimson arm wraps below; 'extra_c': the navy sleeves and the boots."""
    u, v = canvas.uv("extra_b")
    low = v >= 0.5
    turn = ((v - 0.5) * 14.0 + 0.9 * u) % 1.0
    canvas.put("extra_b", P.mix(P.flat(u, FIELD), FIELD_SHADE, P.edge(turn, 0.72, 0.04) * low))
    canvas.set_team("extra_b", np.ones_like(u))
    _pen(canvas, "extra_b", P.line(turn, 0.02, 0.05, 0.03) * low)
    cross = np.minimum(np.abs(((v - 0.5) * 6.0 + 1.5 * u) % 1.0 - 0.5), np.abs(((v - 0.5) * 6.0 - 1.5 * u) % 1.0 - 0.5))
    _thread(canvas, "extra_b", P.line(cross, 0.0, 0.035, 0.02) * low, HIDE_LIGHT)
    edges = np.maximum(P.line(v, 0.02, 0.022, 0.004), P.line(v, 0.48, 0.02, 0.004))
    _thread(canvas, "extra_b", edges)
    u, v = canvas.uv("extra_c")
    x = np.abs(u - 0.5)
    sleeve = P.mix(P.flat(u, NAVY_DARK), NAVY, P.line((u * 6.0) % 1.0, 0.5, 0.12, 0.03))
    boot = P.mix(P.flat(u, HIDE), HIDE_DARK, P.edge(x, 0.34, 0.006))
    t = (v - 0.45) / 0.55
    lace = np.minimum(np.abs(np.abs((t * 5.0) % 1.0 - 0.5) * 0.44 - x), 1.0)  # a cord crossed up the front
    boot = P.mix(boot, HIDE_DARK, P.edge(0.13 - x, 0.0, 0.004))
    boot = P.mix(boot, HIDE_LIGHT, np.maximum(P.line(lace, 0.0, 0.014, 0.005) * P.edge(0.24 - x, 0.0, 0.004),
                                              P.line(x, 0.13, 0.008, 0.004)))
    canvas.put("extra_c", np.where((v < 0.42)[..., None], sleeve, boot), spec=0.05)


def _paint_limbs(canvas: P.Canvas) -> None:
    """Skin with bands of warpaint on the upper arms, the gloves, leggings, the boots' feet."""
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    glove.paint(canvas, GLOVES)
    u, v = canvas.uv("arm")
    arm = canvas.px("arm")
    arm[...] = P.mix(arm, PAINT, np.maximum(P.line(v, 0.39, 0.016, 0.004), P.line(v, 0.45, 0.008, 0.003)))
    P.paint_bands(canvas, "leg", (), base=BLACK)
    u, v = canvas.uv("foot")
    x = np.abs(u - 0.5)
    canvas.put("foot", P.mix(P.flat(u, HIDE), HIDE_DARK, P.edge(x, 0.33, 0.006)), spec=0.05)


def _paint_bodice(canvas: P.Canvas) -> None:
    """A black bodice crossed at the front with cord."""
    u, v = canvas.uv("torso")
    x = np.abs(u - 0.5)
    top = P.mix(P.flat(u, BLACK), BLACK_DARK, P.edge(x, 0.33, 0.004))
    lace = np.abs(np.abs((v * 9.0) % 1.0 - 0.5) * 0.14 - x)
    top = P.mix(top, BLACK_LIGHT, np.maximum(P.line(x, 0.15, 0.003), P.line(x, 0.26, 0.003)))
    top = P.mix(top, HIDE, P.line(v, 0.70 + 0.5 * (x - 0.16), 0.014, 0.003) * P.edge(x, 0.08, 0.003))
    top = P.mix(top, NAVY, P.edge(0.075 - x, 0.0, 0.003))
    top = P.mix(top, HIDE_LIGHT, np.maximum(P.line(lace, 0.0, 0.006, 0.002) * (x < 0.075), P.line(x, 0.078, 0.004)))
    canvas.put("torso", top)


def _paint_wood(canvas: P.Canvas) -> None:
    """Dead wood: long grain, a lit side, knots."""
    u, v = canvas.uv("headgear")
    wood = P.mix(P.flat(u, WOOD), WOOD_DARK, P.edge(np.abs(u - 0.5), 0.3, 0.006))
    for k in range(5):
        at = 0.28 + 0.11 * k + 0.02 * np.sin(v * 17.0 + 2.1 * k)
        gap = np.sin(v * 23.0 + 4.0 * k) > -0.35
        wood = P.mix(wood, WOOD_LIGHT if k in (1, 2) else WOOD_DARK, P.line(u, at, 0.010, 0.004) * gap)
    for cu, cv in ((0.42, 0.22), (0.55, 0.61)):
        ring = np.hypot((u - cu) / 0.05, (v - cv) / 0.04)
        wood = P.mix(P.mix(wood, WOOD_LIGHT, P.edge(1.0 - ring, 0.0, 0.1)), WOOD_DARK, P.edge(0.6 - ring, 0.0, 0.1))
    canvas.put("headgear", wood, spec=0.08)


def _paint_mask(canvas: P.Canvas) -> None:
    """The carved mask: slanted holes for eyes with a green light in them, warpaint, a grin of teeth."""
    u, v = canvas.uv("extra_a")
    X, Y = (u - 0.5) * 5.8, (0.5 - v) * 5.8
    img = P.mix(P.flat(u, BONE), BONE_DARK, P.edge(np.abs(X), 2.35 - 0.05 * Y * Y, 0.02))
    for k in range(6):  # grain
        x0 = -2.0 + 0.8 * k
        line = P.stroke(X, Y, [(x0, 2.6), (x0 + 0.1, 0.9), (0.8 * x0, -2.4)], [0.02, 0.05, 0.02])
        img = P.mix(img, BONE_DARK, 0.6 * line)
    red = np.zeros_like(u)
    ink = np.zeros_like(u)
    glow = np.zeros_like(u)
    for s in (-1.0, 1.0):
        red = np.maximum(red, P.stroke(X, Y, [(s * 0.25, 0.95), (s * 1.1, 1.5), (s * 2.2, 1.95)], [0.1, 0.5, 0.05]))
        for k in range(2):
            red = np.maximum(red, P.stroke(X, Y, [(s * (2.3 - 0.2 * k), -0.35 - 0.5 * k), (s * 1.0, -0.6 - 0.42 * k)],
                                           [0.26, 0.03]))
        ink = np.maximum(ink, P.stroke(X, Y, [(s * 0.4, 0.3), (s * 1.0, 0.58), (s * 1.95, 0.98)], [0.2, 0.86, 0.05]))
        ink = np.maximum(ink, P.stroke(X, Y, [(s * 0.3, -0.62), (s * 0.18, -0.5)], [0.14, 0.05]))  # nostrils
        glow = np.maximum(glow, P.edge(0.24 - np.hypot(X - s * 1.05, Y - 0.6), 0.0, 0.02))
    red = np.maximum(red, P.stroke(X, Y, [(0.0, 2.7), (0.0, 1.5), (0.0, 1.0)], [0.6, 0.3, 0.02]))
    grin = Y + 1.62 - 0.12 * X * X
    ink = np.maximum(ink, P.edge(0.3 - np.abs(grin), 0.0, 0.02) * P.edge(1.35 - np.abs(X), 0.0, 0.02))
    saw = np.abs(((X * 2.2) % 1.0) - 0.5) * 2.0
    teeth = P.edge(0.24 - 0.34 * saw - np.abs(np.abs(grin) - 0.27) * 0.9, 0.0, 0.03)
    teeth *= P.edge(1.2 - np.abs(X), 0.0, 0.02)
    img = P.mix(P.mix(P.mix(img, PAINT, red), (30, 20, 24), ink), BONE, teeth)
    canvas.put("extra_a", P.mix(img, SEED, glow), spec=0.1)
    canvas.set_glow("extra_a", glow)


def _paint_face(canvas: P.Canvas) -> None:
    """Wide, unblinking eyes and a small smile; warpaint over the nose, a fang of it under each eye, dots of bone."""
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=EYE, iris_dark=EYE_DARK,
                                iris_light=EYE_LIGHT, eye_shape="round", eye_size=1.1, pupil="ring",
                                lash=(26, 18, 22), lash_weight=1.25, eyeshadow=(122, 50, 52), brow="raised",
                                brow_colour=HAIR_DARK, mouth="cat", lip=(120, 44, 46), blush=0.35,
                                blush_colour=(206, 92, 78), hairline=3.6))
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    red = P.stroke(X, Y, [(-1.15, -1.0), (0.0, -0.9), (1.15, -1.0)], [0.03, 0.26, 0.03])
    bone = np.zeros_like(u)
    for s in (-1.0, 1.0):
        red = np.maximum(red, P.stroke(X, Y, [(s * 2.05, -1.42), (s * 2.15, -2.35)], [0.42, 0.02]))
        red = np.maximum(red, P.stroke(X, Y, [(s * 2.85, -1.32), (s * 2.95, -1.95)], [0.32, 0.02]))
        for k in range(3):
            far = np.hypot(X - s * (3.62 + 0.24 * k), Y + 0.75 - 0.36 * k)
            bone = np.maximum(bone, P.edge(0.1 - 0.014 * k - far, 0.0, 0.015))
    red = np.maximum(red, P.stroke(X, Y, [(0.0, -3.08), (0.0, -3.7)], [0.3, 0.05]))
    img = canvas.px("face")
    img[...] = P.mix(P.mix(img, PAINT, red), BONE, bone)


def paint(canvas: P.Canvas, rng) -> None:
    _paint_limbs(canvas)
    _paint_face(canvas)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, tips=HAIR_TIPS, tips_at=0.8, rng=rng)
    _paint_bodice(canvas)
    _paint_feathers(canvas)
    _paint_leaves(canvas)
    _paint_skirt(canvas, rng)
    _paint_apron(canvas)
    _paint_wraps(canvas)
    _paint_wood(canvas)
    _paint_mask(canvas)
