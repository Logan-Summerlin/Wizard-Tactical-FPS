"""Thorn Shaman (Ashen Covenant): a bog witch-doctor who talks to dead trees; soft-spoken,
unsettling, covered in charms.

A crown of bleached antler-branches rises from a thorny circlet on her head, hung with feathers,
a bird skull and seed pods on strings that swing. Moss-green-black hair falls in a messy mass to
her thighs, with two thick braids in front and leaves and beads caught in it. Warm brown skin,
large droopy green eyes that glow faintly, painted bone dots on the cheeks and a rust stripe on
the chin, a small closed smile. A carved wooden mask is pushed aside on her right temple. Over
the shoulders a wide four-pointed poncho of ragged pointed strips in the team colour, with a
dark thorn border, comes to a long point at the front and the back; a necklace of teeth and
seed pods lies on it. Below: a moss wrap skirt to mid-calf, slit on her left, with a tasselled
team-colour fringe band and a cord belt hung with pouches; bare forearms with leather wraps and
bangles, ankle wraps and soft leather shoes.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import kit
from . import paint as P
from .rig import Dangle

NAME = "thorn_shaman"
TEAM = "covenant"
TITLE = "Thorn Shaman"
BLURB = "A bog witch-doctor crowned with dead branches; the trees whisper to her, and she answers."
SCHEME_PENDING = True     # not yet in her side's new colours: delete this line when she passes the value rule

BUILD = kit.Build(bust=1.0, waist=0.96, hips=1.04, shoulders=0.98, arms=0.96, head=1.0)

SKIN, SKIN_SHADE = (178, 116, 82), (136, 82, 64)
HAIR, HAIR_DARK, HAIR_LIGHT = (50, 66, 48), (28, 36, 32), (104, 134, 84)
MOSS, MOSS_DARK = (92, 112, 60), (60, 76, 46)
BARK, BARK_DARK = (92, 62, 44), (60, 40, 34)
BONE, BONE_SHADE = (230, 218, 188), (184, 164, 136)
RUST = (172, 80, 46)
LEATHER = (122, 80, 52)
EYE = (150, 214, 92)

SWATCHES = {
    "bone": P.Swatch(BONE, spec=0.15),
    "rust": RUST,
    "bark": BARK,
    "cord": (128, 92, 58),
    "pod": (74, 50, 36),
    "leaf": (104, 136, 62),
    "seedglow": P.Swatch((176, 255, 120), illum=1.0),
    "feather": P.Swatch((0, 0, 0), team=True),
    "teamcord": P.Swatch((0, 0, 0), team=True),
}

# Charm strings hang from the antlers: (joint, anchor). Their tips hang 4.5 in below.
CHARMS = (("charm_l1", (11.6, 83.6, -1.4)), ("charm_l2", (5.4, 77.6, -0.4)),
          ("charm_r1", (-11.6, 83.6, -1.4)), ("charm_r2", (-5.4, 77.6, -0.4)))
CHARM_DROP = 5.5

JOINTS = [
    ("hb1", "chest", (0.0, 47.0, -5.8), Dangle(stiffness=60.0, damping=6.0, hang=0.6, limit=20.0)),
    ("hb2", "hb1", (0.0, 37.5, -7.1), Dangle(tip=(0.0, 28.0, -7.0), stiffness=40.0, damping=4.5, hang=0.85,
                                             limit=35.0, radius=3.0)),
    ("braid_l", "head", (4.6, 65.0, 1.4), Dangle(stiffness=50.0, damping=5.5, hang=0.85, limit=35.0)),
    ("braid_l2", "braid_l", (5.4, 55.0, 6.2), Dangle(tip=(5.0, 39.0, 6.8), stiffness=40.0, damping=4.5,
                                                     hang=0.9, limit=40.0)),
    ("braid_r", "head", (-4.6, 65.0, 1.4), Dangle(stiffness=50.0, damping=5.5, hang=0.85, limit=35.0)),
    ("braid_r2", "braid_r", (-5.4, 55.0, 6.2), Dangle(tip=(-5.0, 39.0, 6.8), stiffness=40.0, damping=4.5,
                                                      hang=0.9, limit=40.0)),
    ("poncho_f", "chest", (0.0, 50.0, 7.0), Dangle(tip=(0.0, 29.5, 7.8), stiffness=80.0, damping=6.5, hang=0.6,
                                                   limit=40.0, radius=2.5)),
    ("poncho_b", "chest", (0.0, 50.0, -5.2), Dangle(tip=(0.0, 29.5, -8.5), stiffness=80.0, damping=6.5,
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


# --------------------------------------------------------------------------- the poncho

PONCHO_TOP, PONCHO_DROP = 60.2, 30.5     # collar height; how far the front and back points hang below it
PONCHO_REACH = 19.6                     # how far along the arm the shoulder points reach (past the elbow)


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
    """Height of the poncho where it lies over the shoulder and the arm."""
    if x < 8.0:
        return 60.9
    rs, _, _ = fig.radius("arm_l", x)
    return kit.SHOULDER_Y + rs + 0.6


def _poncho_point(fig: kit.Figure, az: float, s: float) -> np.ndarray:
    """A point of the poncho at azimuth az, s = 0 at the collar .. 1 at the tips of the points.
    It blends a path down the torso (front and back) with a path along the arm (the sides)."""
    a = math.radians(az)
    y = PONCHO_TOP - s * PONCHO_DROP
    bulk = (2.3 + 1.3 * s) * max(0.0, -math.cos(a)) ** 1.5         # room for the hair tucked under it
    if y >= 52.2:
        down = fig.torso_point(az, y, 0.65 + 0.2 * (PONCHO_TOP - y) / 8.0 + bulk)
    else:
        down = fig.torso_point(az, 52.2, 0.85 + 0.09 * (52.2 - y) + bulk)
        down[1] = y
    sgn = 1.0 if math.sin(a) >= 0.0 else -1.0
    x = 2.9 + s * PONCHO_REACH
    along = np.array([sgn * x, _arm_top(fig, x), 0.4 * math.cos(a)])
    w = abs(math.sin(a)) ** 1.6
    return _push_out(fig, down * (1.0 - w) + along * w, 0.55)


def _poncho_end(az: float, k: int) -> float:
    """Length of column k at azimuth az: four long points (front, back, shoulders), scooped
    between them, every other strip shorter (the ragged, pointed strips)."""
    scoop = 1.0 - 0.3 * abs(math.sin(math.radians(2.0 * az))) ** 0.8
    ragged = 0.86 if k % 2 else 1.0
    return scoop * ragged * (1.0 + 0.03 * math.sin(k * 2.7))


def _poncho_skin(fig: kit.Figure):
    def skin(p):
        x, y, z = float(p[0]), float(p[1]), float(p[2])
        side = "l" if x > 0.0 else "r"
        arm = _clip((abs(x) - 6.8) / 6.0)
        low = _clip((49.0 - y) / 9.0)
        front, back = low * _clip(z / 2.5), low * _clip(-z / 2.5)
        return _top_two(fig, {"chest": (1.0 - arm) * (1.0 - front - back), f"upper_arm_{side}": arm,
                              "poncho_f": front * (1.0 - arm), "poncho_b": back * (1.0 - arm)})
    return skin


def _poncho(fig: kit.Figure) -> None:
    n = fig.pick(40, 24, 12)
    rows_n = 7
    azs = [-180.0 + 360.0 * k / n for k in range(n)]
    ends = [_poncho_end(az, k) for k, az in enumerate(azs)]
    rows = []
    for i in range(rows_n):
        s = i / (rows_n - 1)
        rows.append((s, [_poncho_point(fig, az, s * e) for az, e in zip(azs, ends)]))
    fig.grid(rows, "cloak", _poncho_skin(fig), outward=(0.0, 52.0, 0.0), closed=True)


def _necklace(fig: kit.Figure) -> None:
    """Teeth and seed pods on a cord, lying on the poncho below the collar."""
    count = 11
    for i in range(count):
        az = -66.0 + 132.0 * i / (count - 1)
        s = 0.12 + 0.07 * math.cos(math.radians(az)) ** 2
        p = _poncho_point(fig, az, s)
        out = _poncho_point(fig, az, s) - _poncho_point(fig, az, s + 0.02)
        normal = np.cross(out, _poncho_point(fig, az + 3.0, s) - p)
        normal = normal / max(np.linalg.norm(normal), 1e-9)
        if normal @ np.array([math.sin(math.radians(az)), 0.0, math.cos(math.radians(az))]) < 0.0:
            normal = -normal
        c = p + normal * 0.55
        if i % 2 == 0:
            fig.gem(c - np.array([0.0, 0.5, 0.0]), 0.32, "bone", "chest", axis=(0, 1, 0), length=2.6, upto=0)
        else:
            fig.gem(c, 0.5 if i != count // 2 else 0.62, "seedglow" if i == count // 2 else "pod", "chest",
                    axis=(0, 1, 0), length=1.3, upto=0)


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
    for side, sgn in fig.sides:
        _braid(fig, side, sgn)
    _hair_trinkets(fig)


def _hair_skin(fig: kit.Figure):
    """Hair that runs from the head into the poncho's collar: the head, then the chest."""
    def skin(p):
        return fig.skin("head", "chest", _clip((float(p[1]) - 58.0) / 4.5))
    return skin


def _back_hair(fig: kit.Figure) -> None:
    """A heavy, messy mass to the thighs in two layers: the top layer falls over the poncho to
    the middle of her back; the under layer is tucked under the poncho and spills out below it
    to the thighs, locks of uneven length whose tips flick apart."""
    upper = _hair_skin(fig)
    for x, end, flick in ((-5.4, 50.5, -1.2), (-2.0, 47.0, -0.3), (1.6, 48.5, 0.4), (5.0, 51.0, 1.3)):
        az = 180.0 - x * 11.0
        path = [fig.head_point(az, 70.6, 0.45), fig.head_point(az, 65.5, 1.1), (x * 1.05, 61.0, -6.6),
                (x * 1.15, 56.0, -8.4), (x * 1.2 + flick * 0.4, end + 3.0, -9.0), (x * 1.2 + flick, end, -8.8)]
        fig.lock(path, 4.6, 1.5, upper, sides=5, up=(0, 0, -1), root=0.8, v=(0.05, 0.75))
    for sgn in (-1.0, 1.0):       # volume over the ears, behind the braids, into the collar
        path = [fig.head_point(sgn * 100.0, 69.5, 0.6), fig.head_point(sgn * 112.0, 65.0, 1.3),
                (sgn * 4.6, 60.5, -2.6), (sgn * 4.4, 57.5, -2.4)]
        fig.lock(path, 3.6, 1.6, upper, sides=5, up=(sgn, 0, 0), root=0.8, v=(0.05, 0.45), upto=1)
    lower = fig.chain_skin("chest", "hb1", "hb2")
    for i, (x, end, flick) in enumerate(((-5.6, 30.0, -2.4), (-2.8, 26.5, -0.8), (0.0, 28.0, 0.2),
                                         (2.8, 25.5, 0.8), (5.6, 29.5, 2.4))):
        path = [(x * 0.7, 49.0, -5.6), (x * 0.95, 42.0, -6.2), (x * 1.1 + flick * 0.3, 35.0, -7.0),
                (x * 1.2 + flick, end + 3.5, -7.3), (x * 1.25 + flick * 2.0, end, -7.0)]
        fig.lock(path, 4.8, 1.6, lower, sides=5, up=(0, 0, -1), root=0.9, v=(0.3, 1.0),
                 upto=2 if i % 2 == 0 else 1)


def _braid(fig: kit.Figure, side: str, sgn: float) -> None:
    """A thick braid from the temple over the poncho, down to the belt: a tube with bulges
    (painted as plaits), tied with a team-colour cord and ending in a tuft."""
    skin = fig.chain_skin("head", f"braid_{side}", f"braid_{side}2")
    pts = [fig.head_point(sgn * 74.0, 67.0, 0.6), (sgn * 5.2, 63.0, 2.6), (sgn * 5.7, 59.0, 4.9),
           (sgn * 5.6, 55.0, 6.3), (sgn * 5.3, 50.0, 6.7), (sgn * 5.0, 45.0, 6.8), (sgn * 4.9, 41.0, 6.9)]
    pts = [np.asarray(p, np.float64) for p in pts]
    path, radii = [], []
    segs = fig.pick(12, 6, 4)
    for i in range(segs + 1):
        t = i / segs * (len(pts) - 1)
        k = min(int(t), len(pts) - 2)
        f = t - k
        path.append(pts[k] + (pts[k + 1] - pts[k]) * f)
        bulge = 1.0 if i % 2 == 0 or fig.lod > 0 else 0.72
        r = (1.15 - 0.25 * i / segs) * bulge
        radii.append((r, r * 0.85))
    radii[0] = (0.8, 0.7)
    fig.sweep(path, radii, "sleeve", skin, sides=5, up=(0, 0, 1))
    tie = path[-1]
    fig.sweep([tie + (0, 0.5, 0), tie - (0, 0.4, 0)], (1.0, 0.95), "teamcord", skin, sides=5, upto=1)
    fig.lock([tie - (0, 0.2, 0), tie - (sgn * 0.3, 2.4, -0.3), tie - (sgn * 0.8, 5.0, -0.5)], 2.0, 1.4, skin,
             sides=5, up=(0, 0, 1), root=0.9, v=(0.5, 1.0))


def _hair_trinkets(fig: kit.Figure) -> None:
    """Leaves and beads caught in the hair."""
    for az, y, tilt, size in ((-38, 71.6, -0.8, 1.0), (150, 69.0, 1.0, 1.1), (110, 70.6, 0.6, 0.9)):
        a = fig.head_point(az, y, 0.9)
        d = np.array([math.sin(math.radians(az)), 0.0, math.cos(math.radians(az))])
        b = a + np.array([tilt, -1.0, 0.0]) * size + d * 0.4
        c = a + np.array([tilt * 1.8, -2.2, 0.0]) * size + d * 0.5
        fig.lock([a, b, c], 1.3 * size, 0.3, "head", rect="leaf", sides=4, up=tuple(d), root=0.4, upto=0)
    for az, y in ((-60, 69.5), (135, 67.0)):
        fig.ball(fig.head_point(az, y, 1.1), 0.42, "rust" if az > 0 else "bone", "head", sides=5, upto=0)


# --------------------------------------------------------------------------- the crown of branches

def _antler(fig: kit.Figure, sgn: float) -> None:
    root = fig.head_point(sgn * 52.0, 71.2, 0.2)
    beam = [root, root + (sgn * 1.1, 2.4, -0.2), (sgn * 4.6, 76.6, -0.3), (sgn * 6.8, 79.6, -0.9),
            (sgn * 9.0, 82.2, -1.8), (sgn * 10.4, 84.6, -3.0), (sgn * 11.0, 86.6, -4.4)]
    radii = [(0.8, 0.8), (0.7, 0.7), (0.58, 0.58), (0.48, 0.48), (0.38, 0.38), (0.26, 0.26), (0.0, 0.0)]
    fig.sweep(beam, radii, "headgear", "head", sides=6, up=(0, 0, 1), cap_end=False)
    tines = (
        ((sgn * 3.4, 74.6, -0.2), (sgn * 4.6, 75.8, 1.6), (sgn * 5.2, 76.2, 3.4), 0.36),     # brow tine, forward
        ((sgn * 4.9, 77.0, -0.3), (sgn * 5.0, 80.0, 0.6), (sgn * 4.4, 83.2, 1.0), 0.34),     # up
        ((sgn * 7.0, 80.0, -1.0), (sgn * 7.6, 83.4, -0.4), (sgn * 7.3, 86.4, -0.6), 0.3),    # up, taller
        ((sgn * 9.0, 82.2, -1.8), (sgn * 10.8, 83.0, -1.5), (sgn * 12.4, 83.8, -1.3), 0.28),  # out
    )
    for a, b, c, r in tines:
        fig.sweep([a, b, c], [(r, r), (r * 0.6, r * 0.6), (0.0, 0.0)], "headgear", "head", sides=4,
                  up=(0, 0, 1), cap_end=False, upto=1 if r < 0.33 else 2)


def _circlet(fig: kit.Figure) -> None:
    """A twisted circlet of thorny vine round the head, under the antlers."""
    n = fig.pick(10, 7, 5)
    path = []
    for k in range(n + 1):
        az = 360.0 * k / n
        path.append(fig.head_point(az, 70.6 + 0.35 * math.sin(math.radians(az * 3.0)) - 0.6 * math.cos(
            math.radians(az)), 0.85))
    fig.sweep(path, (0.32, 0.32), "bark", "head", sides=4, up=(0, 1, 0), cap_start=False, cap_end=False, upto=1)
    for az in (-24, 24):
        a = fig.head_point(az, 70.4, 0.9)
        d = np.array([math.sin(math.radians(az)), 0.5, math.cos(math.radians(az))])
        fig.sweep([a, a + d * 1.1], [(0.18, 0.18), (0.0, 0.0)], "bark", "head", sides=4, upto=0)


def _charm(fig: kit.Figure, joint: str, anchor, kind: int) -> None:
    a = np.asarray(anchor, np.float64)
    end = a - (0.0, 2.6, 0.0)
    with fig.no_outline():
        fig.sweep([a, end], (0.07, 0.07), "cord", joint, sides=3, upto=1)
    if kind == 0:          # a feather under a bone bead
        fig.gem(end, 0.4, "bone", joint, axis=(0, 1, 0), length=1.2)
        fig.lock([end - (0, 0.2, 0), end - (0.15, 2.4, -0.2), end - (0.5, 5.0, -0.3)], 2.0, 0.35, joint,
                 rect="feather", sides=4, up=(1, 0, 0), root=0.35)
    elif kind == 1:        # a little bird skull with a beak
        fig.ball(end - (0, 0.5, 0), 0.8, "bone", joint, sides=6, squash=(0.9, 0.85, 1.0))
        fig.gem(end - (0, 0.9, -0.9), 0.3, "bone", joint, axis=(0, -0.4, 1), length=2.0, upto=0)
        fig.lock([end - (0, 1.2, 0), end - (0.1, 2.8, -0.1), end - (0.2, 4.4, -0.2)], 1.3, 0.3, joint,
                 rect="feather", sides=4, up=(1, 0, 0), root=0.4, upto=1)
    else:                  # seed pods round a glowing bead
        fig.ball(end - (0, 0.3, 0), 0.4, "seedglow", joint, sides=5)
        fig.gem(end - (0.45, 1.2, 0), 0.5, "pod", joint, axis=(0.2, 1, 0), length=1.6)
        fig.gem(end - (-0.45, 1.4, 0), 0.5, "pod", joint, axis=(-0.2, 1, 0), length=1.6)


def _mask(fig: kit.Figure) -> None:
    """A carved wooden face pushed aside onto her right temple."""
    c = fig.head_point(-98.0, 68.8, 2.2)
    fig.ball(c, 2.8, "brim", "head", sides=8, squash=(0.36, 1.15, 0.86))
    fig.sweep([c + (0.3, 2.6, -0.6), c + (-0.2, 3.6, -1.4), c + (-0.4, 4.6, -1.0)], [(0.3, 0.2), (0.24, 0.16),
              (0.0, 0.0)], "rust", "head", sides=4, upto=0)                     # a carved horn nub
    fig.sweep([c + (0.3, 2.6, 0.6), c + (-0.2, 3.6, 1.4), c + (-0.4, 4.6, 1.0)], [(0.3, 0.2), (0.24, 0.16),
              (0.0, 0.0)], "rust", "head", sides=4, upto=0)


def _headgear(fig: kit.Figure) -> None:
    for _, sgn in fig.sides:
        _antler(fig, sgn)
    _circlet(fig)
    for i, (joint, anchor) in enumerate(CHARMS):
        _charm(fig, joint, anchor, (0, 1, 0, 2)[i])
    _mask(fig)


# --------------------------------------------------------------------------- outfit

SKIRT_TOP, SKIRT_HEM = 44.0, 12.0


def _skirt_hem(az: float) -> float:
    """Tassels all round; the slit on her left front rises to the knee."""
    tassel = 1.1 * abs(math.sin(math.radians(az * 8.0)))
    return tassel - 6.5 * math.exp(-((az - 48.0) / 13.0) ** 2)


def _outfit(fig: kit.Figure) -> None:
    fig.skirt([(SKIRT_TOP, 5.0, 3.8, 0.1), (40.0, 7.2, 5.2, 0.0), (30.0, 9.0, 6.8, 0.0),
               (21.0, 9.8, 8.4, 0.6), (SKIRT_HEM, 10.6, 9.0, 0.6)], columns=32, hem=_skirt_hem)
    fig.shell("torso", 41.4, 42.8, "cord", offset=1.45, sides=12)                        # cord belt
    for az, y, kind in ((38.0, 39.4, 0), (100.0, 38.8, 1), (-118.0, 39.2, 0), (-40.0, 39.8, 2)):
        a = math.radians(az)
        r = 7.0
        c = np.array([r * math.sin(a), y, r * 0.78 * math.cos(a)])
        if kind == 2:
            fig.ball(c, 0.9, "bone", "pelvis", sides=6, squash=(1.0, 0.9, 1.0), upto=1)          # a skull-gourd
            fig.ball(c - (0, 0.4, -0.75), 0.18, "pod", "pelvis", sides=4, upto=0)
            continue
        axes = ((math.cos(a), 0, -math.sin(a)), (0, 1, 0), (math.sin(a), 0, math.cos(a)))
        fig.box(c, (1.2 if kind == 0 else 0.9, 1.4, 0.55), "bark" if kind == 0 else "cord", "pelvis", axes=axes,
                upto=1)
        fig.box(c + np.array(axes[2]) * 0.6 + (0, 0.9, 0), (1.25, 0.45, 0.12), "rust", "pelvis", axes=axes, upto=0)
    for side, _ in fig.sides:
        fig.shell(f"arm_{side}", 19.4, 22.2, "extra_b", offset=0.22, sides=8, upto=1)       # forearm wraps
        for lo, rect, off in ((24.2, "bone", 0.32), (25.4, "teamcord", 0.3)):
            fig.shell(f"arm_{side}", lo, lo + 0.6, rect, offset=off, sides=8, upto=0)         # bangles
        fig.shell(f"leg_{side}", 4.0, 9.5, "extra_b", offset=0.22, sides=7, upto=1)         # ankle wraps


def build(fig: kit.Figure) -> None:
    fig.shell("torso", 39.0, 60.4, "torso", sides=12, cap_lo="skin", cap_hi="skin")
    fig.neck()
    fig.head()
    for side, _ in fig.sides:      # the kit's limbs with fewer sides: most of them is under cloth
        fig.shell(f"arm_{side}", 5.4, 28.6, "arm", sides=8, cap_hi="skin")
        fig.hand(side)
        fig.shell(f"leg_{side}", 3.8, 18.0, "leg", sides=8, cap_lo="skin", cap_hi="skin")
        fig.foot(side)
    _hair(fig)
    _headgear(fig)
    _poncho(fig)
    _necklace(fig)
    _outfit(fig)


# --------------------------------------------------------------------------- texture

def _face_paint(canvas: P.Canvas) -> None:
    """Her own marks over the face: bone dots under the eyes, a rust stripe down the chin."""
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    img = canvas.px("face")
    dots = np.zeros_like(u)
    for side in (-1.0, 1.0):
        for k, (dx, dy) in enumerate(((1.7, -1.55), (2.35, -1.72), (3.0, -1.55))):
            dots = np.maximum(dots, P.disc(X, Y, side * dx, dy, 0.17 if k == 1 else 0.13))
    img[...] = P.mix(img, BONE, dots)
    chin = (np.abs(X) < 0.13) & (Y < -2.85) & (Y > -3.75)
    img[...] = P.mix(img, RUST, chin)


def _paint_poncho(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("cloak")
    cloth = P.mix(P.flat(u, (205, 205, 205)), (150, 150, 150), P.folds(rng, u, v, 10, depth=0.7, wobble=0.4))
    canvas.put("cloak", cloth)
    canvas.set_team("cloak", P.band(v, 0.0, 0.86))
    border = P.zigzag(u, v, 40, 0.84, 0.07)                         # dark thorn border, one tooth per strip
    img = canvas.px("cloak")
    img[...] = P.mix(img, BARK_DARK, border)
    img[...] = P.mix(img, RUST, border * (1.0 - P.zigzag(u, v, 40, 0.865, 0.07)))
    vine = P.zigzag(u, v, 20, 0.5, 0.05) * (1.0 - P.zigzag(u, v, 20, 0.515, 0.05))   # a painted thorn vine
    eyes = np.zeros_like(u)
    for k in range(20):                                             # bone dots under its points
        eyes = np.maximum(eyes, P.disc(u, v, (k + 0.5) / 20.0, 0.6, 0.008, 0.016))
    img[...] = P.mix(img, BARK_DARK, vine)
    img[...] = P.mix(img, BONE, eyes)
    collar = P.band(v, 0.0, 0.05)
    img[...] = P.mix(img, BARK, collar)
    mask = canvas.masks("cloak")
    mask[..., 2] *= 1.0 - np.clip(border + eyes + vine + collar, 0.0, 1.0)


def _paint_skirt(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("skirt")
    skirt = P.mix(P.flat(u, MOSS), MOSS_DARK, P.folds(rng, u, v, 18, depth=0.8))
    slit = 0.25 + (48.0 / 360.0)
    skirt = P.mix(skirt, BARK, P.band(np.abs(u - slit + 0.035), 0.0, 0.03))       # the wrap's overlapping edge
    skirt = P.mix(skirt, RUST, P.band(v, 0.70, 0.725) + P.zigzag(u, v, 32, 0.73, 0.03) * P.band(v, 0.0, 0.77))
    skirt = P.mix(skirt, BARK_DARK, P.band(v, 0.77, 0.79))
    canvas.put("skirt", skirt)
    fringe = P.band(v, 0.79, 1.01)
    canvas.set_team("skirt", fringe)
    canvas.px("skirt")[...] = P.mix(canvas.px("skirt"), (150, 150, 150), fringe * P.stripes(u, 144, 0.35))


def _paint_limbs(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE, nails=(96, 60, 52))
    P.paint_bands(canvas, "arm", [(0.0, 0.36, BARK), (0.33, 0.36, BARK_DARK)])          # short sleeves
    P.paint_bands(canvas, "foot", [(0.0, 1.0, LEATHER)])
    u, v = canvas.uv("foot")
    canvas.px("foot")[...] = P.mix(canvas.px("foot"), BARK_DARK, P.band(v, 0.0, 0.12) + P.band(np.abs(u - 0.5),
                                                                                                0.42, 0.5))
    u, v = canvas.uv("extra_b")                                                       # leather wraps
    wrap = P.mix(P.flat(u, LEATHER), BARK_DARK, P.stripes(u * 0.5 + v * 1.5, 6, 0.18))
    wrap = P.mix(wrap, (196, 170, 130), P.stripes(u * 0.5 - v * 1.5 + 0.3, 6, 0.08))
    canvas.put("extra_b", wrap)
    u, v = canvas.uv("torso")                                                         # a wrapped top
    top = P.mix(P.flat(u, BARK), BARK_DARK, P.band(np.abs(u - 0.5), 0.36, 0.5))
    top = P.mix(top, MOSS_DARK, P.band((u + v * 0.6) % 0.5, 0.0, 0.06))
    top = P.mix(top, SKIN, P.band(v, 0.0, 0.07))
    canvas.put("torso", top)


def _paint_headgear(canvas: P.Canvas) -> None:
    u, v = canvas.uv("headgear")                                                      # bleached branches
    wood = P.mix(P.flat(u, BONE), BONE_SHADE, P.band(np.abs(u - 0.5), 0.3, 0.5))
    wood = P.mix(wood, (150, 132, 108), P.band(v, 0.78, 1.01))
    wood = P.mix(wood, RUST, P.band(v, 0.06, 0.12))
    canvas.put("headgear", wood, spec=0.12)
    u, v = canvas.uv("brim")                                                          # the carved mask
    mask = P.mix(P.flat(u, (164, 116, 74)), (126, 86, 58), P.band(np.abs(u - 0.75), 0.2, 0.5))
    face = np.zeros_like(u)
    for side in (-1.0, 1.0):
        cu = 0.75 + side * 0.055
        face = np.maximum(face, P.disc(u, v, cu, 0.43, 0.04, 0.05) * (1.0 - P.disc(u, v, cu, 0.47, 0.045, 0.05)))
        mask = P.mix(mask, RUST, P.segment(u, v, (cu, 0.55), (cu + side * 0.01, 0.68), 0.014, canvas.aspect("brim")))
    face = np.maximum(face, P.disc(u, v, 0.75, 0.7, 0.022, 0.035))
    mask = P.mix(mask, (40, 26, 24), face)
    mask = P.mix(mask, BONE, P.band(np.abs(u - 0.75), 0.0, 0.006) * P.band(v, 0.12, 0.36))
    canvas.put("brim", mask)


def _paint_braid(canvas: P.Canvas) -> None:
    u, v = canvas.uv("sleeve")
    chevron = ((np.abs(u - 0.5) * 2.0 + v * 9.0) % 1.0)
    braid = P.mix(P.flat(u, HAIR), HAIR_DARK, P.band(chevron, 0.0, 0.32))
    braid = P.mix(braid, HAIR_LIGHT, P.band(chevron, 0.55, 0.62) * P.band(np.abs(u - 0.5), 0.0, 0.3))
    canvas.put("sleeve", braid, spec=0.1)


def paint(canvas: P.Canvas, rng) -> None:
    _paint_limbs(canvas)
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=EYE, iris_dark=(40, 98, 52),
                                iris_light=(226, 255, 170), eye_shape="droopy", eye_size=1.08, pupil="ring",
                                lash=(26, 20, 22), lash_weight=1.2, eyeshadow=(120, 64, 54), brow="soft",
                                mouth="smile", lip=(120, 58, 52), blush=0.3, blush_colour=(206, 104, 84),
                                hairline=3.7))
    _face_paint(canvas)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng)
    _paint_braid(canvas)
    _paint_poncho(canvas, rng)
    _paint_skirt(canvas, rng)
    _paint_headgear(canvas)
