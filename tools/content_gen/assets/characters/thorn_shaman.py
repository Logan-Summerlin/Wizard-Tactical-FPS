"""Thorn Shaman (Ashen Covenant): a feral bog witch-doctor who talks to dead trees; soft-spoken,
unsettling, covered in charms. Covenant scheme (paint.COVENANT): black feathers and bodice first,
then a dark navy wrap dress, dark red trim and dead wood; the team's crimson on the feather tips,
the sash, the beaded apron (front and back), the warpaint band round the dress's hem, the arm
wraps, the braid's tie and the berries in her crown. Her own accents are small: moss-green eyes
and a few glowing seeds. She swings a censer.

Two antler-shaped boughs of dead wood, each with four bold forks, rise from a low thorn circlet,
hung with crimson berries, dark red leaves and three swinging charm strings of bone and wooden
beads ending in a feather, a bird skull and seed pods. Long tangled green-black hair with twigs
caught in it falls to her thighs in locks of uneven length; one thick braid hangs over her left
shoulder, a loose tangle over her right. Warm brown skin, wide unblinking moss-green eyes,
crimson warpaint (a bar across the nose, claw stripes on the cheeks, a chin stripe), a small
secretive smile. Over the shoulders a black feather cloak: three staggered rows of pointed
feathers with pale ribs and crimson tips, short at the front so the black collar and a necklace
of teeth, wooden beads and a glowing seed show. Below: a black bodice, a dark navy wrap dress to
mid-calf slit on her left, a crimson sash with pouches and bead strings, a beaded apron painted
with warpaint; navy cap sleeves, crimson forearm wraps, bone and wooden bangles, gloves of
wound hide strips with a bone tile on the back, a thorn vine round the left cuff; dark foot
wraps on thin soles with bare toes and bead anklets.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import glove, kit
from . import paint as P
from .rig import Dangle

NAME = "thorn_shaman"
TEAM = "covenant"
TITLE = "Thorn Shaman"
BLURB = "A bog witch-doctor crowned with dead branches; the trees whisper to her, and she answers."
FOCUS = "censer"

BUILD = kit.Build(bust=1.0, waist=0.96, hips=1.04, shoulders=0.98, arms=0.96, head=1.0)

# Her palette: the Covenant's black, navy and dark red; dead wood; brown skin, green-black hair.
SKIN, SKIN_SHADE = (172, 110, 80), (130, 78, 62)
HAIR, HAIR_DARK, HAIR_LIGHT = (40, 54, 46), (20, 27, 26), (84, 114, 86)
EYE, EYE_DARK, EYE_LIGHT = (122, 176, 74), (36, 78, 40), (200, 236, 150)
BLACK, BLACK_DARK, BLACK_LIGHT = P.COVENANT.cloth, P.COVENANT.cloth_shade, P.COVENANT.cloth_light
NAVY, NAVY_DARK = P.COVENANT.second, P.COVENANT.second_shade
RED, RED_DARK = P.COVENANT.trim, P.COVENANT.trim_shade
WOOD, WOOD_DARK, WOOD_LIGHT = (82, 68, 62), (48, 38, 38), (132, 114, 102)
BONE = (214, 200, 176)
PAINT = (178, 30, 40)                 # her warpaint on the skin
SEED = (170, 255, 110)
NAILS = (70, 30, 36)

SWATCHES = {
    "bone": P.Swatch(BONE, spec=0.15),
    "wood": WOOD,
    "cord": WOOD_DARK,
    "pod": (58, 40, 34),
    "leaf": RED,
    "wrap": (38, 30, 32),
    "seedglow": P.Swatch(SEED, illum=1.0),
    "feather": BLACK,
    "berry": P.Swatch((0, 0, 0), team=True),
    "teamcord": P.Swatch((0, 0, 0), team=True),
}
# Hide strips wound over the whole hand, a bone tile with a glowing seed on the back, a crimson rim.
GLOVES = glove.Look((78, 56, 50), (44, 32, 32), (112, 84, 70), trim=RED, plate=BONE, gem=SEED, style="wraps", team=True)
GLOVE_CUT = glove.Cut(top=26.1, flare=0.5)

# Charm strings hang from the boughs: (joint, anchor). Their tips hang CHARM_DROP below.
CHARMS = (("charm_l", (11.8, 83.6, -1.4)), ("charm_r", (-11.8, 83.6, -1.4)), ("charm_rb", (-10.6, 85.4, -3.3)))
CHARM_DROP = 6.0

JOINTS = [
    ("hb1", "chest", (0.0, 47.0, -5.8), Dangle(stiffness=60.0, damping=6.0, hang=0.6, limit=20.0)),
    ("hb2", "hb1", (0.0, 37.5, -7.1), Dangle(tip=(0.0, 28.0, -7.0), stiffness=40.0, damping=4.5, hang=0.85,
                                             limit=35.0, radius=3.0)),
    ("braid_l", "head", (4.6, 65.0, 1.4), Dangle(stiffness=50.0, damping=5.5, hang=0.85, limit=35.0)),
    ("braid_l2", "braid_l", (5.4, 55.0, 6.2), Dangle(tip=(5.0, 39.0, 6.8), stiffness=40.0, damping=4.5,
                                                     hang=0.9, limit=40.0)),
    ("tangle_r", "head", (-4.6, 65.0, 1.4), Dangle(stiffness=50.0, damping=5.5, hang=0.85, limit=35.0)),
    ("tangle_r2", "tangle_r", (-5.4, 55.0, 6.0), Dangle(tip=(-5.2, 42.0, 6.6), stiffness=40.0, damping=4.5,
                                                        hang=0.9, limit=40.0)),
    ("cloak_f", "chest", (0.0, 51.0, 7.0), Dangle(tip=(0.0, 44.0, 8.2), stiffness=80.0, damping=6.5, hang=0.6,
                                                  limit=40.0, radius=2.5)),
    ("cloak_b", "chest", (0.0, 50.0, -5.2), Dangle(tip=(0.0, 36.0, -8.5), stiffness=80.0, damping=6.5,
                                                   hang=0.6, limit=40.0, radius=2.5)),
] + [(name, "head", anchor, Dangle(tip=(anchor[0], anchor[1] - CHARM_DROP, anchor[2]), stiffness=55.0,
                                   damping=4.0, hang=1.0, limit=70.0, radius=0.4)) for name, anchor in CHARMS]

# Head tilted to one side and a little down: gentle, and a little unsettling.
STANCE = {"head": Q.chain(Q.rz(-7.0), Q.rx(4.0)), "neck": Q.rz(-3.0)}


def _clip(x, lo=0.0, hi=1.0):
    return min(max(x, lo), hi)


def _top_two(fig: kit.Figure, weights: dict) -> tuple:
    """Skin weights from a {joint: weight} dict: the two largest, normalised."""
    (n0, w0), (n1, w1) = sorted(weights.items(), key=lambda kv: -kv[1])[:2]
    return fig.skin(n0, n1, w0 / max(w0 + w1, 1e-9))


def _outward(p: np.ndarray, du: np.ndarray, ds: np.ndarray, centre=(0.0, 52.0, 0.0)) -> np.ndarray:
    """Unit normal of a sheet at p (from two tangents), turned away from `centre`."""
    normal = np.cross(du, ds)
    normal = normal / max(np.linalg.norm(normal), 1e-9)
    return -normal if normal @ (p - np.asarray(centre)) < 0.0 else normal


# --------------------------------------------------------------------------- the feather cloak

CLOAK_TOP, CLOAK_DROP = 60.2, 24.0      # collar height; how far the back and shoulder points hang below it
CLOAK_REACH = 17.0                      # how far along the arm the shoulder points reach
# The rows of feathers, top row last so it lies over the others: (count per LOD, s at the root, s at
# the tip, lift off the mantle at the root and the tip (inches), third of the 'cloak' rect).
FEATHER_ROWS = (
    ((24, 14, 10), 0.52, 1.07, 0.35, 0.7, 2),     # the long lower feathers, crimson tips
    ((22, 12, 0), 0.26, 0.74, 0.75, 1.05, 1),     # the middle row, crimson tips
    ((20, 12, 0), 0.0, 0.44, 0.6, 1.35, 0),       # the collar, dark red tips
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
    """Height of the cloak where it lies over the shoulder and the arm."""
    if x < 8.0:
        return 60.9
    rs, _, _ = fig.radius("arm_l", x)
    return kit.SHOULDER_Y + rs + 0.6


def _cloak_point(fig: kit.Figure, az: float, s: float) -> np.ndarray:
    """A point of the mantle at azimuth az, s = 0 at the collar .. 1 at the tips of the points.
    It blends a path down the torso (front and back) with a path along the arm (the sides)."""
    a = math.radians(az)
    y = CLOAK_TOP - s * CLOAK_DROP
    bulk = (2.3 + 1.3 * s) * max(0.0, -math.cos(a)) ** 1.5         # room for the hair tucked under it
    if y >= 52.2:
        down = fig.torso_point(az, y, 0.65 + 0.2 * (CLOAK_TOP - y) / 8.0 + bulk)
    else:
        down = fig.torso_point(az, 52.2, 0.85 + 0.12 * (52.2 - y) + bulk)
        down[1] = y
    sgn = 1.0 if math.sin(a) >= 0.0 else -1.0
    x = 2.9 + s * CLOAK_REACH
    along = np.array([sgn * x, _arm_top(fig, x), 0.4 * math.cos(a)])
    w = abs(math.sin(a)) ** 1.6
    return _push_out(fig, down * (1.0 - w) + along * w, 0.55)


def _mantle_normal(fig: kit.Figure, az: float, s: float) -> np.ndarray:
    p = _cloak_point(fig, az, s)
    du = _cloak_point(fig, az + 2.0, s) - _cloak_point(fig, az - 2.0, s)
    ds = _cloak_point(fig, az, s + 0.02) - p
    return _outward(p, du, ds)


def _over_cloak(fig: kit.Figure, az: float, s: float, lift: float) -> np.ndarray:
    """A point `lift` inches over the mantle at azimuth az and share s."""
    return _cloak_point(fig, az, s) + _mantle_normal(fig, az, s) * lift


def _cloak_end(az: float) -> float:
    """How far the cloak hangs at azimuth az (share of CLOAK_DROP): long points at the back and
    over the shoulders, short at the front so the black collar and the necklace show."""
    c = math.cos(math.radians(az))
    scoop = 1.0 - 0.3 * abs(math.sin(math.radians(2.0 * az))) ** 0.8
    return scoop * (1.0 - 0.42 * max(c, 0.0) ** 2)


def _cloak_skin(fig: kit.Figure):
    def skin(p):
        x, y, z = float(p[0]), float(p[1]), float(p[2])
        side = "l" if x > 0.0 else "r"
        arm = _clip((abs(x) - 6.8) / 6.0)
        low = _clip((50.0 - y) / 8.0)
        front, back = low * _clip(z / 2.5), low * _clip(-z / 2.5)
        return _top_two(fig, {"chest": (1.0 - arm) * (1.0 - front - back), f"upper_arm_{side}": arm,
                              "cloak_f": front * (1.0 - arm), "cloak_b": back * (1.0 - arm)})
    return skin


def _mantle(fig: kit.Figure) -> None:
    """The black under-layer the feathers lie on (it closes the gaps between them)."""
    n = fig.pick(20, 14, 12)
    azs = [-180.0 + 360.0 * k / n for k in range(n)]
    rows_n = fig.pick(4, 3, 3)
    rows = [(i / (rows_n - 1), [_cloak_point(fig, az, i / (rows_n - 1) * _cloak_end(az) * 0.94) for az in azs])
            for i in range(rows_n)]
    fig.grid(rows, "extra_c", _cloak_skin(fig), outward=(0.0, 52.0, 0.0), closed=True)


def _feather(fig: kit.Figure, az: float, half: float, s0: float, s1: float, lift, third: int, skin) -> None:
    """One pointed feather lying on the mantle from share s0 to s1: a tapered strip with a raised
    rib, its tip standing off a little more than its root."""
    sm = s0 + (s1 - s0) * 0.55
    lm = lift[0] + (lift[1] - lift[0]) * 0.55
    rows = [(0.0, [_over_cloak(fig, az - half, s0, lift[0]), _over_cloak(fig, az, s0, lift[0] + 0.1),
                   _over_cloak(fig, az + half, s0, lift[0])]),
            (0.55, [_over_cloak(fig, az - half * 1.08, sm, lm), _over_cloak(fig, az, sm, lm + 0.22),
                    _over_cloak(fig, az + half * 1.08, sm, lm)]),
            (1.0, [_over_cloak(fig, az - half * 0.12, s1, lift[1]), _over_cloak(fig, az, s1, lift[1] + 0.05),
                   _over_cloak(fig, az + half * 0.12, s1, lift[1])])]
    fig.grid(rows, "cloak", skin, outward=(0.0, 52.0, 0.0), u=(third / 3.0, (third + 1) / 3.0))


def _cloak(fig: kit.Figure) -> None:
    """A black feather cloak: an under-layer and three staggered rows of overlapping feathers."""
    _mantle(fig)
    skin = _cloak_skin(fig)
    for counts, s0, s1, lift0, lift1, third in FEATHER_ROWS:
        n = fig.pick(*counts)
        for k in range(n):
            az = -180.0 + 360.0 * (k + 0.5 * (third % 2)) / n
            end = _cloak_end(az) * (1.0 + 0.06 * math.sin(k * 2.3 + third))
            _feather(fig, az, 360.0 / n * 0.62, s0 * end, s1 * end, (lift0, lift1), third, skin)


def _necklace(fig: kit.Figure) -> None:
    """Teeth, wooden beads and a glowing seed on a cord, lying on the feather collar."""
    count = 9
    for i in range(count):
        az = -36.0 + 72.0 * i / (count - 1)
        s = 0.12 + 0.06 * math.cos(math.radians(az)) ** 2
        c = _over_cloak(fig, az, s * _cloak_end(az), 1.75)
        if i == count // 2:
            fig.gem(c, 0.62, "seedglow", "chest", axis=(0, 1, 0), length=1.3, upto=1)
        elif i % 2 == 0:
            fig.gem(c - np.array([0.0, 0.5, 0.0]), 0.32, "bone", "chest", axis=(0, 1, 0), length=2.6, upto=0)
        else:
            fig.gem(c, 0.45, "wood", "chest", axis=(0, 1, 0), length=1.1, upto=0)


# --------------------------------------------------------------------------- hair

def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.55, hairline=70.4, temple=56.0, ear=82.0, nape=62.8, flare=0.5)
    # messy bangs, parted a little to her left, uneven lengths
    for az, drop, width in ((-64, 6.2, 2.2), (-44, 4.4, 2.4), (-24, 3.6, 2.5), (-6, 4.4, 2.3), (12, 2.9, 2.4),
                            (30, 3.9, 2.4), (48, 5.0, 2.3), (66, 6.6, 2.1)):
        root = fig.head_point(az * 0.75 + 6.0, 71.6, 0.5)
        mid = fig.head_point(az, 70.2 - drop * 0.3, 1.0)
        tip = fig.head_point(az * 1.08 - 3.0, 70.6 - drop, 0.6)
        fig.lock([root, mid, tip], width * (1.0 if fig.lod < 2 else 1.6), 0.85, "head", up=(0, 0, 1),
                 upto=2 if az in (-44, 12, 48) else 1)
    _back_hair(fig)
    _braid(fig)
    _tangle(fig)
    _hair_twigs(fig)


def _hair_skin(fig: kit.Figure):
    """Hair that runs from the head into the cloak's collar: the head, then the chest."""
    def skin(p):
        return fig.skin("head", "chest", _clip((float(p[1]) - 58.0) / 4.5))
    return skin


def _back_hair(fig: kit.Figure) -> None:
    """A heavy, messy mass to the thighs in two layers: the top layer falls over the cloak to
    the middle of her back; the under layer is tucked under the cloak and spills out below it
    to the thighs, locks of uneven length whose tips flick apart."""
    upper = _hair_skin(fig)
    for x, end, flick, width in ((-5.4, 51.5, -1.6, 4.4), (-2.0, 45.0, -0.3, 4.9), (1.6, 48.5, 0.6, 4.5),
                                 (5.0, 53.0, 1.6, 4.2)):
        az = 180.0 - x * 11.0
        path = [fig.head_point(az, 70.6, 0.45), fig.head_point(az, 65.5, 1.1), (x * 1.05, 61.0, -7.4),
                (x * 1.15, 56.0, -10.0), (x * 1.2 + flick * 0.4, end + 3.0, -10.6), (x * 1.2 + flick, end, -10.4)]
        fig.lock(path, width, 1.5, upper, sides=5, up=(0, 0, -1), root=0.8, v=(0.05, 0.75))
    for sgn in (-1.0, 1.0):       # volume over the ears, behind the braid, into the collar
        path = [fig.head_point(sgn * 100.0, 69.5, 0.6), fig.head_point(sgn * 112.0, 65.0, 1.3),
                (sgn * 4.6, 60.5, -2.6), (sgn * 4.4, 57.5, -2.4)]
        fig.lock(path, 3.6, 1.6, upper, sides=5, up=(sgn, 0, 0), root=0.8, v=(0.05, 0.45), upto=1)
    lower = fig.chain_skin("chest", "hb1", "hb2")
    for i, (x, end, flick, width) in enumerate(((-5.8, 32.5, -2.8, 4.2), (-2.9, 24.0, -1.0, 5.0),
                                                (0.0, 28.5, 0.3, 4.4), (2.9, 22.5, 1.2, 5.2), (5.8, 31.0, 2.8, 4.0))):
        path = [(x * 0.7, 49.0, -5.6), (x * 0.95, 42.0, -6.4), (x * 1.1 + flick * 0.3, 35.0, -7.2),
                (x * 1.2 + flick, end + 3.5, -7.4), (x * 1.25 + flick * 2.0, end, -7.0)]
        fig.lock(path, width, 1.6, lower, sides=5, up=(0, 0, -1), root=0.9, v=(0.3, 1.0),
                 upto=2 if i % 2 == 0 else 1)


def _front_path(fig: kit.Figure, sgn: float) -> list:
    """From the temple over the feather collar (clear of the feathers and the necklace) down the
    front of the dress to the sash."""
    pts = [fig.head_point(sgn * 74.0, 67.0, 0.6), np.array([sgn * 5.6, 63.4, 2.8])]
    for az, s in ((48.0, 0.07), (46.0, 0.27), (44.0, 0.47)):
        pts.append(_over_cloak(fig, sgn * az, s * _cloak_end(az), 2.7))
    pts += [fig.torso_point(sgn * 42.0, 45.0, 2.9), fig.torso_point(sgn * 40.0, 41.0, 2.6)]
    return [np.asarray(p, np.float64) for p in pts]


def _braid(fig: kit.Figure) -> None:
    """One thick braid over her left shoulder down to the belt: a tube with bulges (painted as
    plaits), tied with a team-colour cord and ending in a tuft."""
    skin = fig.chain_skin("head", "braid_l", "braid_l2")
    pts = _front_path(fig, 1.0)
    path, radii = [], []
    segs = fig.pick(12, 6, 4)
    for i in range(segs + 1):
        t = i / segs * (len(pts) - 1)
        k = min(int(t), len(pts) - 2)
        path.append(pts[k] + (pts[k + 1] - pts[k]) * (t - k))
        bulge = 1.0 if i % 2 == 0 or fig.lod > 0 else 0.72
        r = (1.2 - 0.25 * i / segs) * bulge
        radii.append((r, r * 0.85))
    radii[0] = (0.8, 0.7)
    fig.sweep(path, radii, "sleeve", skin, sides=5, up=(0, 0, 1))
    tie = path[-1]
    fig.sweep([tie + (0, 0.5, 0), tie - (0, 0.4, 0)], (1.05, 1.0), "teamcord", skin, sides=5, upto=1)
    fig.gem(tie + (0.0, -0.9, 1.0), 0.35, "bone", skin, axis=(0, 1, 0), length=1.6, upto=0)
    fig.lock([tie - (0, 0.2, 0), tie - (0.3, 2.4, -0.3), tie - (0.8, 5.0, -0.5)], 2.0, 1.4, skin,
             sides=5, up=(0, 0, 1), root=0.9, v=(0.5, 1.0))


def _tangle(fig: kit.Figure) -> None:
    """A loose, tangled hank over her right shoulder: two locks that part and cross."""
    skin = fig.chain_skin("head", "tangle_r", "tangle_r2")
    base = _front_path(fig, -1.0)[:-1]
    for k, (dx, width, end) in enumerate(((0.0, 3.0, 0), (1.0, 2.2, 1))):
        path = [p + np.array([dx * math.sin(i * 1.3) * 0.9 - dx * 0.4, 0.0, 0.3 * dx]) for i, p in enumerate(base)]
        if end:
            path = path[:-1]
        fig.lock(path, width, 1.3, skin, sides=5, up=(0, 0, 1), root=0.7, v=(0.1, 0.95), upto=2 if k == 0 else 1)


def _hair_twigs(fig: kit.Figure) -> None:
    """Little dead twigs caught in the hair."""
    for az, y, d in ((-118.0, 66.0, (-1.4, 1.6, -0.6)), (150.0, 64.5, (1.2, 1.0, -1.4)), (96.0, 64.0, (1.6, 0.6, 0.4))):
        a = fig.head_point(az, y, 1.4)
        b = a + np.asarray(d)
        fig.sweep([a, b, b + np.asarray(d) * 0.6], [(0.16, 0.16), (0.12, 0.12), (0.0, 0.0)], "wood", "head",
                  sides=3, upto=0)
        fig.sweep([b, b + (0.2, 1.1, 0.0)], [(0.1, 0.1), (0.0, 0.0)], "wood", "head", sides=3, upto=0)


# --------------------------------------------------------------------------- the crown of dead branches
# Two antler-shaped boughs of dead wood and a low thorn circlet. No outline: the bold shapes carry
# the silhouette, and a glowing edge round every fork turns the crown into a red scribble.

BOUGH = ((2.9, 74.2, -0.4), (4.8, 77.4, -0.8), (6.6, 80.4, -1.6), (8.2, 83.2, -2.6), (9.0, 85.6, -3.6),
         (9.2, 87.4, -4.4))                          # the main beam on her left, from the root up
BOUGH_R = (1.05, 0.95, 0.82, 0.7, 0.56, 0.4, 0.0)
FORKS = (                                             # (from, bend, tip, radius at the root, far LOD)
    ((3.6, 75.4, -0.5), (5.2, 76.9, 1.8), (6.0, 78.6, 4.2), 0.56, 2),       # brow tine, forward
    ((5.5, 78.6, -1.0), (6.6, 81.4, 0.8), (6.6, 84.6, 1.8), 0.52, 2),       # second tine, up
    ((7.3, 81.6, -1.9), (10.2, 82.6, -1.6), (13.0, 84.6, -1.3), 0.5, 2),    # outer fork
    ((8.6, 84.4, -3.0), (10.6, 85.4, -3.3), (11.8, 87.4, -3.6), 0.38, 1),   # crown fork
)


def _berries(fig: kit.Figure, at, skin, count: int = 3) -> None:
    """A cluster of crimson berries (the team colour); the far level keeps one bigger berry."""
    c = np.asarray(at, np.float64)
    if fig.lod > 0:
        fig.ball(c, 0.62, "berry", skin, sides=4, upto=1)
        return
    for k in range(count):
        a = 2.0 * math.pi * k / count
        fig.ball(c + (0.4 * math.cos(a), -0.25 * (k % 2), 0.4 * math.sin(a)), 0.36, "berry", skin, sides=4)


def _bough(fig: kit.Figure, sgn: float) -> None:
    thick = fig.pick(1.0, 1.2, 1.5)                     # the far levels keep the crown readable
    flip = np.array([sgn, 1.0, 1.0])
    beam = [fig.head_point(sgn * 50.0, 71.0, 0.1)] + [np.asarray(p) * flip for p in BOUGH]
    fig.sweep(beam, [(r * thick, r * thick) for r in BOUGH_R], "headgear", "head", sides=6, up=(0, 0, 1),
              v=(0.0, 1.0), cap_end=False)
    for a, b, c, r, far in FORKS:
        r *= thick
        fig.sweep([np.asarray(a) * flip, np.asarray(b) * flip, np.asarray(c) * flip],
                  [(r, r), (r * 0.62, r * 0.62), (0.0, 0.0)], "headgear", "head", sides=5, up=(0, 0, 1),
                  v=(0.3, 1.0), cap_end=False, upto=far)
    _berries(fig, np.array([5.6, 79.0, -0.4]) * flip, "head")
    _berries(fig, np.array([7.9, 82.4, -1.7]) * flip, "head", 2)
    for at, d in (((7.6, 82.0, -1.4), (0.7, 1.2, 1.4)), ((5.2, 78.2, -0.2), (-0.9, 1.0, 1.3))):
        root = np.asarray(at) * flip
        d = np.asarray(d) * flip
        fig.lock([root, root + d * 0.55, root + d], 1.3, 0.25, "head", rect="leaf", sides=4, up=(0, 0, 1),
                 root=0.4, upto=0)


def _circlet(fig: kit.Figure) -> None:
    """A low twisted circlet of thorny vine round the head, under the boughs."""
    n = fig.pick(10, 7, 5)
    path = []
    for k in range(n + 1):
        az = 360.0 * k / n
        path.append(fig.head_point(az, 70.6 + 0.35 * math.sin(math.radians(az * 3.0)) - 0.6 * math.cos(
            math.radians(az)), 0.85))
    fig.sweep(path, (0.36, 0.36), "headgear", "head", sides=4, up=(0, 1, 0), v=(0.0, 0.25), cap_start=False,
              cap_end=False, upto=1)
    for k in range(9):
        az = -150.0 + 300.0 * k / 8
        if abs(az) < 20.0:
            continue
        a = math.radians(az)
        root = fig.head_point(az, 70.7 - 0.6 * math.cos(a), 1.05)
        d = np.array([math.sin(a), 0.75, math.cos(a)])
        fig.sweep([root, root + d * 1.1], [(0.17, 0.17), (0.0, 0.0)], "cord", "head", sides=3, upto=0)


def _charm(fig: kit.Figure, joint: str, anchor, kind: int) -> None:
    """A string of bone and wooden beads hanging from a bough, ending in a feather, a bird skull
    or seed pods."""
    a = np.asarray(anchor, np.float64)
    end = a - (0.0, 3.4, 0.0)
    fig.sweep([a, end], (0.07, 0.07), "cord", joint, sides=3, upto=1)
    for k, rect in enumerate(("wood", "bone", "wood")):
        c = a - (0.0, 0.8 + 0.95 * k, 0.0)
        fig.gem(c, 0.28 if rect == "bone" else 0.32, rect, joint, axis=(0, 1, 0), length=1.8 if rect == "bone" else 1.0,
                upto=0)
    if kind == 0:          # a black feather with a crimson tip
        fig.lock([end - (0, 0.1, 0), end - (0.15, 2.4, -0.2), end - (0.5, 5.0, -0.3)], 2.0, 0.35, joint,
                 rect="feather", sides=4, up=(1, 0, 0), root=0.35)
    elif kind == 1:        # a little bird skull with a beak and a crimson feather
        fig.ball(end - (0, 0.5, 0), 0.8, "bone", joint, sides=6, squash=(0.9, 0.85, 1.0))
        fig.gem(end - (0, 0.9, -0.9), 0.3, "bone", joint, axis=(0, -0.4, 1), length=2.0, upto=0)
        fig.lock([end - (0, 1.2, 0), end - (0.1, 2.8, -0.1), end - (0.2, 4.4, -0.2)], 1.3, 0.3, joint,
                 rect="berry", sides=4, up=(1, 0, 0), root=0.4, upto=1)
    else:                  # seed pods round a glowing seed
        fig.ball(end - (0, 0.3, 0), 0.4, "seedglow", joint, sides=5)
        fig.gem(end - (0.45, 1.2, 0), 0.5, "pod", joint, axis=(0.2, 1, 0), length=1.6)
        fig.gem(end - (-0.45, 1.4, 0), 0.5, "pod", joint, axis=(-0.2, 1, 0), length=1.6)


def _headgear(fig: kit.Figure) -> None:
    with fig.no_outline():
        for _, sgn in fig.sides:
            _bough(fig, sgn)
        _circlet(fig)
        for kind, (joint, anchor) in enumerate(CHARMS):
            _charm(fig, joint, anchor, kind)


# --------------------------------------------------------------------------- the dress, apron and sash

SKIRT = ((44.0, 5.0, 3.8, 0.1), (40.0, 7.2, 5.2, 0.0), (30.0, 9.0, 6.8, 0.0), (21.0, 9.8, 8.4, 0.6),
         (12.0, 10.6, 9.0, 0.6))
SASH_LO, SASH_HI = 41.4, 42.9


def _skirt_hem(az: float) -> float:
    """A ragged hem; the slit on her left front rises to the knee."""
    rag = 1.1 * abs(math.sin(math.radians(az * 8.0)))
    return rag - 6.5 * math.exp(-((az - 48.0) / 13.0) ** 2)


def _skirt_at(y: float):
    """(half-width, half-depth, z of the centre) of the skirt at height y."""
    ys = [r[0] for r in SKIRT][::-1]
    return tuple(float(np.interp(y, ys, [r[i] for r in SKIRT][::-1])) for i in (1, 2, 3))


def _apron_point(x: float, y: float, sgn: float, off: float) -> np.ndarray:
    """A point just off the skirt's front (sgn 1) or back (sgn -1) at x, y."""
    rs, rf, zc = _skirt_at(y)
    rs, rf = rs + off, rf + off
    z = zc + sgn * rf * math.sqrt(max(0.0, 1.0 - (x / rs) ** 2))
    return np.array([x, y, z])


def _apron(fig: kit.Figure, sgn: float, hem: float, top_w: float, hem_w: float) -> None:
    """A beaded apron panel hanging from the sash over the skirt, ending in a row of points."""
    cols = fig.pick(9, 5, 3)
    ys = [SASH_LO + 0.4, 38.0, 32.0, 26.0, hem + 2.5, hem]
    rows = []
    for i, y in enumerate(ys):
        s = (ys[0] - y) / (ys[0] - hem)
        w = top_w + (hem_w - top_w) * s
        points = []
        for c in range(cols):
            x = sgn * w * (2.0 * c / (cols - 1) - 1.0)
            drop = 1.6 if i == len(ys) - 1 and c % 2 == 0 else 0.0
            points.append(_apron_point(x, y - drop, sgn, 0.45 + 0.25 * s))
        rows.append((s, points))
    u = (0.0, 0.5) if sgn > 0 else (0.5, 1.0)
    fig.grid(rows, "extra_a", fig.hang_skin(), outward=(0.0, 30.0, 0.0), u=u)


def _bead_string(fig: kit.Figure, az: float, length: float) -> None:
    """A string of bone and wooden beads hanging from the sash down the skirt."""
    a = math.radians(az)
    top = SASH_LO
    pts = []
    for k in range(5):
        y = top - length * k / 4
        rs, rf, zc = _skirt_at(y)
        pts.append(np.array([(rs + 0.35) * math.sin(a), y, zc + (rf + 0.35) * math.cos(a)]))
    skin = fig.hang_skin()
    with fig.no_outline():
        fig.sweep(pts, (0.07, 0.07), "cord", skin, sides=3, upto=0)
    for k in range(7):
        t = (k + 0.6) / 7.0 * 4.0
        i = min(int(t), 3)
        c = pts[i] + (pts[i + 1] - pts[i]) * (t - i)
        normal = np.array([math.sin(a), 0.15, math.cos(a)])
        if k % 3 == 1:
            fig.gem(c + normal * 0.25, 0.26, "bone", skin, axis=pts[i + 1] - pts[i], length=1.9, upto=0)
        else:
            fig.gem(c + normal * 0.25, 0.32, "wood", skin, axis=pts[i + 1] - pts[i], length=1.0, upto=0)


def _pouches(fig: kit.Figure) -> None:
    for az, y, kind in ((-62.0, 39.4, 0), (112.0, 38.8, 1), (-128.0, 39.2, 0), (58.0, 39.6, 2)):
        a = math.radians(az)
        rs, rf, zc = _skirt_at(y)
        c = np.array([(rs + 0.55) * math.sin(a), y, zc + (rf + 0.55) * math.cos(a)])
        if kind == 2:
            fig.ball(c, 0.9, "bone", "pelvis", sides=6, squash=(1.0, 0.9, 1.0), upto=1)          # a skull-gourd
            fig.ball(c + (0.0, -0.3, 0.0) + np.array([math.sin(a), 0.0, math.cos(a)]) * 0.8, 0.18, "pod",
                     "pelvis", sides=4, upto=0)
            continue
        axes = ((math.cos(a), 0, -math.sin(a)), (0, 1, 0), (math.sin(a), 0, math.cos(a)))
        fig.box(c, (1.2 if kind == 0 else 0.9, 1.4, 0.55), "wrap", "pelvis", axes=axes, upto=1)
        fig.box(c + np.array(axes[2]) * 0.6 + (0, 0.9, 0), (1.25, 0.45, 0.12), "wood", "pelvis", axes=axes, upto=0)


def _thorn_bracelet(fig: kit.Figure) -> None:
    """A twisted thorn vine round her left glove's cuff (the right hand stays free for the focus)."""
    t0 = 26.8
    rs, rf, _ = fig.radius("arm_l", t0)
    n = fig.pick(10, 6, 0)
    if not n:
        return
    path = []
    for k in range(n + 1):
        th = 2.0 * math.pi * k / n
        path.append((t0 + 0.35 * math.sin(3.0 * th), kit.SHOULDER_Y + (rs + 0.62) * math.cos(th),
                     (rf + 0.62) * math.sin(th)))
    fig.sweep(path, (0.2, 0.2), "wood", "forearm_l", sides=4, cap_start=False, cap_end=False, upto=1)
    for k in range(5):
        th = 2.0 * math.pi * (k + 0.3) / 5
        d = np.array([0.25, math.cos(th), math.sin(th)])
        c = np.array((t0, kit.SHOULDER_Y + (rs + 0.75) * math.cos(th), (rf + 0.75) * math.sin(th)))
        fig.sweep([c, c + d * 0.7], [(0.12, 0.12), (0.0, 0.0)], "cord", "forearm_l", sides=3, upto=0)


def _outfit(fig: kit.Figure) -> None:
    fig.skirt(list(SKIRT), columns=28, hem=_skirt_hem)
    fig.shell("torso", SASH_LO, SASH_HI, "teamcord", offset=1.45, sides=12)               # the crimson sash
    _apron(fig, 1.0, 17.0, 3.4, 5.0)
    _apron(fig, -1.0, 22.0, 3.6, 4.6)
    _pouches(fig)
    for az, length in ((78.0, 11.0), (-96.0, 9.0), (150.0, 10.0)):
        _bead_string(fig, az, length)
    for side, _ in fig.sides:
        fig.shell(f"arm_{side}", 5.4, 12.0, "arm", offset=lambda s: 0.3 + 0.35 * s, sides=8, v=(0.0, 0.28),
                  upto=1)                                                                    # navy cap sleeves
        fig.shell(f"arm_{side}", 16.8, 24.0, "extra_b", offset=0.24, sides=8)               # crimson arm wraps
        for lo, rect, off in ((24.4, "bone", 0.32), (25.2, "wood", 0.3)):
            fig.shell(f"arm_{side}", lo, lo + 0.6, rect, offset=off, sides=8, upto=0)         # bangles
        fig.shell(f"leg_{side}", 4.0, 8.8, "wrap", offset=0.22, sides=7, upto=1)            # ankle wraps
        for lo, rect in ((4.2, "bone"), (5.2, "teamcord")):
            fig.shell(f"leg_{side}", lo, lo + 0.55, rect, offset=0.42, sides=7, upto=0)       # bead anklets
    _thorn_bracelet(fig)


def build(fig: kit.Figure) -> None:
    fig.shell("torso", 39.0, 60.4, "torso", sides=12, cap_lo="skin", cap_hi="skin")
    fig.neck()
    fig.head()
    for side, _ in fig.sides:      # the kit's limbs with fewer sides: most of them is under cloth
        fig.shell(f"arm_{side}", 5.4, kit.ARM_END, "arm", sides=8)
        fig.hand(side, cut=GLOVE_CUT)
        fig.shell(f"leg_{side}", 3.8, 18.0, "leg", sides=8, cap_lo="skin", cap_hi="skin")
        fig.foot(side)
    _hair(fig)
    _headgear(fig)
    _cloak(fig)
    _necklace(fig)
    _outfit(fig)


# --------------------------------------------------------------------------- texture

def _face_paint(canvas: P.Canvas) -> None:
    """Her warpaint: a bar across the bridge of the nose, three claw stripes down each cheek, a
    stripe on the chin."""
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    paint = (np.abs(Y + 1.12) < 0.12) & (np.abs(X) < 1.05)
    for side in (-1.0, 1.0):
        for k in range(3):
            x0, y0 = side * (1.75 + 0.5 * k), -1.25 - 0.05 * k
            dx, dy = side * 0.35, -0.8 + 0.1 * k              # each stripe runs down and out
            t = np.clip(((X - x0) * dx + (Y - y0) * dy) / (dx * dx + dy * dy), 0.0, 1.0)
            paint |= np.hypot(X - x0 - t * dx, Y - y0 - t * dy) < 0.1 * (1.0 - 0.5 * t)
    paint |= (np.abs(X) < 0.14) & (Y < -2.8) & (Y > -3.75)
    img = canvas.px("face")
    img[...] = P.mix(img, PAINT, paint)


def _feathers(u, v, count: int, rows, colours, quill, tips=True):
    """Rows of overlapping pointed feathers: rows = v of each row's top; colours alternate per
    row (light edge, body, shade); a quill line down every feather."""
    light, body, dark = colours
    img = P.flat(u, body)
    for r, top in enumerate(rows):
        off = 0.5 / count if r % 2 else 0.0
        below = P.zigzag(u + off, v, count, top, 0.06)
        img = P.mix(img, dark if r % 2 else body, below)
        edge = below * (1.0 - P.zigzag(u + off, v, count, top + 0.02, 0.06))
        img = P.mix(img, light, edge)
    quills = P.band(np.abs(((u * count) % 1.0) - 0.5), 0.0, 0.035) * P.band(v, rows[0], 1.01)
    img = P.mix(img, quill, quills)
    if tips:
        img = P.mix(img, dark, P.band(np.abs(((u * count) % 1.0) - 0.5), 0.36, 0.5) * P.band(v, 0.9, 1.01))
    return img


def _paint_cloak(canvas: P.Canvas) -> None:
    """'cloak' holds three feathers side by side (lower, middle, collar row): black vanes with a
    pale rib and slanted barbs; crimson tips (the team colour) on the lower two, dark red on
    the collar's. 'extra_c' is the black under-layer, painted with rows of feathers."""
    u, v = canvas.uv("cloak")
    third = np.minimum((u * 3.0).astype(int), 2)
    x = (u * 3.0) % 1.0 - 0.5                     # across one feather, 0 on the rib
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.band(np.abs(x), 0.36, 0.51))
    img = P.mix(img, BLACK_DARK, P.stripes(v * 7.0 + np.abs(x) * 1.6, 1, 0.18) * P.band(np.abs(x), 0.06, 0.36))
    img = P.mix(img, BLACK_LIGHT, P.band(np.abs(x), 0.0, 0.045) * P.band(v, 0.0, 0.9))
    tip = P.band(v, 0.6 - 0.25 * np.abs(x), 1.01) * (third < 2) + \
        P.band(v, 0.72 - 0.25 * np.abs(x), 1.01) * (third == 2)
    canvas.put("cloak", img)
    canvas.set_team("cloak", tip)
    cl = canvas.px("cloak")
    cl[...] = P.mix(cl, BLACK_DARK, tip * P.band(np.abs(x), 0.0, 0.04))
    canvas.masks("cloak")[..., 2] *= 1.0 - tip * P.band(np.abs(x), 0.0, 0.04)
    u, v = canvas.uv("extra_c")
    under = _feathers(u, v, 20, (0.25, 0.5, 0.75), (BLACK_LIGHT, BLACK, BLACK_DARK), BLACK_LIGHT)
    canvas.put("extra_c", P.mix(under, WOOD_DARK, P.band(v, 0.0, 0.06)))
    canvas.set_team("extra_c", P.band(v, 0.7, 1.01))             # its edge peeks out between the long feathers


def _paint_dress(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("skirt")                     # navy wrap dress, crimson warpaint band at the hem
    skirt = P.mix(P.flat(u, NAVY), NAVY_DARK, P.folds(rng, u, v, 18, depth=0.8))
    slit = 0.25 + (48.0 / 360.0)
    skirt = P.mix(skirt, RED_DARK, P.band(np.abs(u - slit + 0.035), 0.0, 0.025))      # the wrap's overlapping edge
    skirt = P.mix(skirt, RED, P.band(v, 0.59, 0.61))
    canvas.put("skirt", skirt)
    hem = P.band(v, 0.62, 1.01)
    canvas.set_team("skirt", hem)
    pattern = P.zigzag(u, v, 24, 0.76, 0.07) * (1.0 - P.zigzag(u, v, 24, 0.8, 0.07))
    dots = np.zeros_like(u)
    for k in range(24):
        dots = np.maximum(dots, P.disc(u, v, (k + 0.5) / 24.0, 0.92, 0.006, 0.02))
    img = canvas.px("skirt")
    img[...] = P.mix(img, RED_DARK, pattern + dots)
    canvas.masks("skirt")[..., 2] *= 1.0 - np.clip(pattern + dots, 0.0, 1.0)
    u, v = canvas.uv("torso")                     # the bodice: a black wrap, crossed at the front
    top = P.mix(P.flat(u, BLACK), BLACK_DARK, P.band(np.abs(u - 0.5), 0.36, 0.5))
    top = P.mix(top, RED_DARK, P.band(np.abs(np.abs(u - 0.5) - 0.12 * (1.0 - v)), 0.0, 0.02) * P.band(v, 0.0, 0.5))
    top = P.mix(top, SKIN, P.band(v, 0.0, 0.07))
    canvas.put("torso", top)
    canvas.set_body("torso", P.band(v, 0.0, 0.07))


def _paint_apron(canvas: P.Canvas) -> None:
    """The beaded apron: team colour with dark warpaint chevrons and a bead-fringe hem."""
    u, v = canvas.uv("extra_a")
    uc = (u * 2.0) % 1.0                           # each half of the rect is one panel
    img = P.flat(u, (205, 205, 205))
    canvas.put("extra_a", img)
    canvas.set_team("extra_a", np.ones_like(u))
    chevrons = P.band(np.abs(((v * 4.0 + np.abs(uc - 0.5) * 1.6) % 1.0) - 0.5), 0.0, 0.05) * P.band(v, 0.1, 0.78)
    eye = P.disc(uc, v, 0.5, 0.3, 0.09, 0.05)
    border = P.band(np.abs(uc - 0.5), 0.44, 0.5) + P.band(v, 0.0, 0.06)
    beads = P.band(v, 0.82, 1.01) * P.stripes(uc, 12, 0.5)
    img = canvas.px("extra_a")
    dark = np.clip(chevrons + border + eye, 0.0, 1.0)
    img[...] = P.mix(P.mix(img, BLACK_DARK, dark), WOOD, beads)
    img[...] = P.mix(img, BONE, P.disc(uc, v, 0.5, 0.3, 0.03, 0.018) + beads * P.band(v, 0.86, 0.9))
    canvas.masks("extra_a")[..., 2] *= 1.0 - np.clip(dark + beads + P.disc(uc, v, 0.5, 0.3, 0.03, 0.018), 0.0, 1.0)


def _paint_limbs(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    glove.paint(canvas, GLOVES)
    _paint_feet(canvas)
    u, v = canvas.uv("extra_b")                  # crimson arm wraps, bound with dark cord
    canvas.put("extra_b", P.flat(u, (205, 205, 205)))
    canvas.set_team("extra_b", np.ones_like(u))
    cords = P.stripes(u * 0.5 + v * 1.5, 5, 0.14) + P.band(v, 0.0, 0.07) + P.band(v, 0.93, 1.01)
    canvas.px("extra_b")[...] = P.mix(canvas.px("extra_b"), WOOD_DARK, np.clip(cords, 0.0, 1.0))
    canvas.masks("extra_b")[..., 2] *= 1.0 - np.clip(cords, 0.0, 1.0)


def _paint_feet(canvas: P.Canvas) -> None:
    """Foot wraps: dark cloth bound with cord over the heel and the instep, a thin leather sole,
    bare toes with painted nails."""
    u, v = canvas.uv("foot")
    x = u - 0.5                                   # 0 on top of the foot, +-0.5 under the sole
    toes = P.band(v, 0.64, 1.01) * P.band(np.abs(x), 0.0, 0.36)
    foot = P.mix(P.flat(u, SKIN), SKIN_SHADE, P.band(np.abs(x), 0.26, 0.5))
    foot = P.mix(foot, (92, 58, 48), toes * P.band(v, 0.8, 1.01) * P.stripes(x * 5.0 + 0.5, 1, 0.14))
    for k in range(5):
        foot = P.mix(foot, NAILS, P.disc(u, v, 0.5 + (k - 2) * 0.12, 0.945, 0.035, 0.03))
    wrap = 1.0 - toes
    foot = P.mix(foot, (38, 30, 32), wrap)
    foot = P.mix(foot, WOOD, wrap * P.stripes(v * 2.5 + np.abs(x) * 1.2, 4, 0.18))
    foot = P.mix(foot, (24, 20, 22), P.band(np.abs(x), 0.4, 0.51))
    canvas.put("foot", foot, spec=0.04)
    canvas.set_body("foot", toes)


def _paint_headgear(canvas: P.Canvas) -> None:
    u, v = canvas.uv("headgear")                  # dead, blackened wood with a pale grain
    wood = P.mix(P.flat(u, WOOD), WOOD_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5))
    wood = P.mix(wood, WOOD_LIGHT, P.band(np.abs(u - 0.6), 0.0, 0.07))
    wood = P.mix(wood, WOOD_DARK, P.stripes(v + 0.1 * u, 9, 0.12))
    canvas.put("headgear", wood, spec=0.08)


def _paint_braid(canvas: P.Canvas) -> None:
    u, v = canvas.uv("sleeve")
    chevron = ((np.abs(u - 0.5) * 2.0 + v * 9.0) % 1.0)
    braid = P.mix(P.flat(u, HAIR), HAIR_DARK, P.band(chevron, 0.0, 0.32))
    braid = P.mix(braid, HAIR_LIGHT, P.band(chevron, 0.55, 0.62) * P.band(np.abs(u - 0.5), 0.0, 0.3))
    canvas.put("sleeve", braid, spec=0.1, body=True)


def paint(canvas: P.Canvas, rng) -> None:
    _paint_limbs(canvas)
    P.paint_bands(canvas, "arm", [(0.0, 0.3, NAVY)])
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=EYE, iris_dark=EYE_DARK,
                                iris_light=EYE_LIGHT, eye_shape="round", eye_size=1.14, pupil="round",
                                lash=(22, 18, 20), lash_weight=1.25, eyeshadow=(96, 40, 44), brow="flat",
                                mouth="smile", lip=(110, 44, 44), blush=0.0, hairline=3.7))
    _face_paint(canvas)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng)
    _paint_braid(canvas)
    _paint_cloak(canvas)
    _paint_dress(canvas, rng)
    _paint_apron(canvas)
    _paint_headgear(canvas)
