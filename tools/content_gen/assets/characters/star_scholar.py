"""Star Scholar (Lantern Wardens): a bookish astrologer who charts the sky between fights;
gentle, absent-minded and brilliant.

She wears a wide, soft, round-brimmed scholar's hat whose tall rounded crown slumps to her right,
with gold stars and a crescent hanging from the brim on threads; a thick indigo braid comes over
her left shoulder and hangs to the hip. Round gold spectacles, golden eyes and freckles. A long
midnight-violet robe-coat to the ankles, buttoned down the front and scattered with painted
constellations (a few stars glow), opening over a cream underdress; a short scalloped shoulder
capelet with a lantern clasp; wide turned-back teal cuffs; a satchel on a strap across her chest,
a thick book at her hip and rolled star charts sticking out of the bag; soft boots. Team colour:
the whole hat, the capelet and the coat's hem band.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import kit
from . import paint as P
from .rig import Dangle

NAME = "star_scholar"
TEAM = "wardens"
TITLE = "Star Scholar"
BLURB = "An absent-minded astrologer who charts the sky between fights and reads the battle like a star map."
SCHEME_PENDING = True     # not yet in her side's new colours: delete this line when she passes the value rule

BUILD = kit.Build(bust=0.95, waist=0.95, hips=1.0, shoulders=0.97, head=1.05)

HAIR, HAIR_DARK, HAIR_LIGHT = (58, 50, 112), (34, 28, 72), (132, 124, 204)
SKIN, SKIN_SHADE = (255, 232, 214), (236, 188, 182)
COAT, COAT_DARK = (60, 50, 112), (40, 33, 80)
CREAM, CREAM_DARK = (246, 236, 212), (214, 198, 182)
GOLD, GOLD_DARK = (236, 196, 104), (184, 138, 74)
TEAL, TEAL_DARK = (150, 214, 206), (98, 158, 168)
STARLIGHT = (255, 246, 200)

SWATCHES = {
    "gold": P.Swatch(GOLD, spec=0.6),
    "charm": P.Swatch((255, 222, 130), spec=0.6, illum=0.6),
    "moon": P.Swatch((200, 246, 236), spec=0.4, illum=0.8),
    "lamp": P.Swatch(STARLIGHT, illum=1.0),
    "lining": (44, 36, 78),
    "belt": (36, 30, 60),
    "cream": CREAM,
    "teal": TEAL,
    "book": (104, 72, 150),
    "pages": (240, 228, 200),
}

# Where the brim of the hat is (her azimuths: 0 front, 90 her left).
BRIM_Y, BRIM_IN, BRIM_OUT, BRIM_DROOP = 70.3, 4.7, 13.0, 2.4
# Charms on threads: (joint, azimuth on the brim, thread length, kind).
CHARMS = (("charm_a", 58.0, 3.4, "star"), ("charm_b", 128.0, 4.4, "moon"), ("charm_c", -72.0, 4.0, "star"),
          ("charm_d", -150.0, 3.0, "star"))


def _brim_wave(az: float) -> float:
    """Extra height of the brim's rim at her azimuth az: up in front, down at the back and sides."""
    a = math.radians(az)
    return 1.0 * math.cos(a) + 0.5 * math.cos(2.0 * a)


def _rim(az: float, r: float = BRIM_OUT) -> np.ndarray:
    """A point on the rim of the brim (her azimuth)."""
    a = math.radians(az)
    lift = _brim_wave(az) * (r - BRIM_IN) / (BRIM_OUT - BRIM_IN)
    down = BRIM_DROOP * (r - BRIM_IN) / (BRIM_OUT - BRIM_IN)
    return np.array([r * math.sin(a), BRIM_Y + lift - down, -0.2 + r * math.cos(a)])


def _charm_joints() -> list:
    out = []
    for name, az, length, _ in CHARMS:
        top = _rim(az, BRIM_OUT - 0.5)
        out.append((name, "head", tuple(top), Dangle(tip=tuple(top - (0.0, length, 0.0)), stiffness=45.0,
                                                     damping=3.5, hang=1.0, limit=60.0, radius=0.5)))
    return out


BRAID_TOP, BRAID_MID, BRAID_TIP = (5.5, 56.6, 7.2), (5.9, 47.0, 6.6), (6.4, 36.0, 5.6)

JOINTS = [
    ("hat_tip", "head", (-0.6, 79.4, -0.6), Dangle(tip=(-7.4, 81.0, -1.0), stiffness=120.0, damping=6.0, hang=0.0,
                                                    limit=28.0, radius=1.5)),
    ("braid_1", "chest", BRAID_TOP, Dangle(stiffness=40.0, damping=4.5, hang=0.85, limit=50.0, radius=1.6)),
    ("braid_2", "braid_1", BRAID_MID, Dangle(tip=BRAID_TIP, stiffness=36.0, damping=4.0, hang=0.9, limit=55.0,
                                             radius=1.6)),
    ("satchel", "pelvis", (-9.6, 40.6, 0.6), Dangle(tip=(-10.4, 33.0, 0.8), stiffness=90.0, damping=6.0, hang=0.7,
                                                    limit=30.0, radius=1.6)),
] + _charm_joints()

# Head tilted a little to one side, chin down: curious.
STANCE = {"head": Q.chain(Q.rz(-6.0), Q.rx(4.0))}


# --------------------------------------------------------------------------- helpers

def _unit(v) -> np.ndarray:
    v = np.asarray(v, np.float64)
    return v / np.linalg.norm(v)


def _star(fig: kit.Figure, centre, r: float, depth: float, rect: str, skin, facing=(0.0, 0.0, 1.0),
          upto: int = 1) -> None:
    """A faceted five-pointed star: two flat pyramids on a star outline."""
    c, f = np.asarray(centre, np.float64), _unit(facing)
    up = _unit(np.array([0.0, 1.0, 0.0]) - f * f[1])
    side = np.cross(up, f)
    outline = []
    for k in range(10):
        a = math.pi / 2.0 + k * math.pi / 5.0
        rad = r if k % 2 == 0 else r * 0.45
        outline.append(c + side * math.cos(a) * rad + up * math.sin(a) * rad)
    rows = [(0.0, [c + f * depth] * 10), (0.5, outline), (1.0, [c - f * depth] * 10)]
    fig.grid(rows, rect, skin, outward=c, closed=True, smooth_angle=20.0, upto=upto)


def _crescent(fig: kit.Figure, centre, r: float, rect: str, skin, facing=(0.0, 0.0, 1.0), upto: int = 1) -> None:
    c, f = np.asarray(centre, np.float64), _unit(facing)
    up = _unit(np.array([0.0, 1.0, 0.0]) - f * f[1])
    side = np.cross(up, f)
    n = 9
    path, radii = [], []
    for i in range(n):
        s = i / (n - 1)
        a = math.radians(70.0 + 220.0 * s)
        path.append(c + side * math.cos(a) * r + up * math.sin(a) * r)
        w = r * 0.42 * math.sin(math.pi * s)
        radii.append((w, max(w * 0.6, 0.0)))
    fig.sweep(path, radii, rect, skin, sides=5, up=tuple(f), upto=upto, smooth_angle=40.0)


def _lerp_path(points, t: float) -> np.ndarray:
    """A point at t (0..1) along a polyline, by length."""
    pts = [np.asarray(p, np.float64) for p in points]
    seg = [float(np.linalg.norm(b - a)) for a, b in zip(pts, pts[1:])]
    goal = t * sum(seg)
    for a, b, d in zip(pts, pts[1:], seg):
        if goal <= d:
            return a + (b - a) * (goal / max(d, 1e-9))
        goal -= d
    return pts[-1]


# Robe rows: (height, half-width, half-depth, z of the centre), waist to ankles.
ROBE = [(45.0, 5.4, 4.1, 0.15), (41.0, 7.3, 5.3, 0.05), (37.5, 8.3, 6.0, 0.0), (30.0, 9.0, 6.6, -0.1),
        (20.0, 10.1, 7.5, -0.2), (10.0, 11.3, 8.3, -0.3), (2.4, 12.5, 9.1, -0.4)]


def _robe_radius(fig: kit.Figure, az: float, y: float) -> float:
    """Distance from the body axis to the outside of the clothes at azimuth az, height y."""
    a = math.radians(az)
    rs, rf, z = fig.radius("torso", y)
    body = math.hypot((rs + 0.3) * math.sin(a), z + (rf + 0.3) * math.cos(a))
    if y > ROBE[0][0]:
        return body
    ys = [r[0] for r in ROBE][::-1]
    rs, rf, z = (float(np.interp(y, ys, [r[k] for r in ROBE][::-1])) for k in (1, 2, 3))
    return max(body, math.hypot(rs * math.sin(a), z + rf * math.cos(a)))


# --------------------------------------------------------------------------- hair

def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.5, hairline=70.4, temple=56.0, ear=76.0, nape=63.2, flare=0.5)
    # bangs: soft, parted a little to her left; the sides frame the face down to the cheeks
    for az, drop, width in ((-50, 6.4, 2.4), (-33, 4.0, 2.6), (-16, 3.3, 2.6), (2, 2.7, 2.4), (14, 3.4, 2.6),
                            (30, 3.9, 2.6), (48, 6.0, 2.4)):
        root = fig.head_point(az * 0.7 + 6.0, 71.6, 0.5)
        mid = fig.head_point(az, 70.0 - drop * 0.3, 1.0)
        tip = fig.head_point(az * 1.08, 70.5 - drop, 0.6)
        fig.lock([root, mid, tip], width, 0.9, "head", up=(0, 0, 1), upto=1)
    # side locks in front of the ears: the right one long, down to the collar
    for sgn, length in ((1.0, 6.0), (-1.0, 10.5)):
        path = [fig.head_point(sgn * 70, 70.5, 0.6), fig.head_point(sgn * 74, 66.5, 1.0),
                fig.head_point(sgn * 70, 63.5, 1.2) + (0, 0, 0.4), (sgn * 4.6, 70.5 - length, 2.8)]
        fig.lock(path, 2.6, 1.2, ("head", "chest", 0.8), up=(sgn, 0, 0.4), upto=1)
    # the back: short locks over the nape
    for az in (125, 155, 180, 205, 235):
        path = [fig.head_point(az, 70.0, 0.5), fig.head_point(az, 66.0, 0.9), fig.head_point(az, 62.4, 0.6)]
        fig.lock(path, 3.4, 1.0, "head", up=(0, 0, -1), upto=1)


def _braid_skin(fig: kit.Figure):
    chain = fig.chain_skin("chest", "braid_1", "braid_2")

    def skin(p):
        if p[1] > 60.0:
            return fig.skin("head", "chest", float(np.clip((p[1] - 60.0) / 4.0, 0.0, 1.0)))
        return chain(p)
    return skin


def _braid(fig: kit.Figure) -> None:
    """A thick braid from behind her left ear, over the shoulder, down the front to the hip."""
    path = [fig.head_point(112, 66.5, 0.4), (5.3, 62.4, 0.6), (5.6, 60.6, 4.6), BRAID_TOP, (5.8, 52.0, 7.4),
            BRAID_MID, (6.2, 41.5, 6.2), BRAID_TIP]
    skin = _braid_skin(fig)
    if fig.lod == 2:
        fig.sweep(path, [(1.9, 1.6)] * (len(path) - 1) + [(1.2, 1.0)], "hair", skin, sides=5, up=(1, 0, 0))
        return
    count = fig.pick(10, 6, 0)
    for k in range(count):
        t0 = 0.04 + 0.86 * k / count
        t1 = t0 + 1.7 / count
        a, m, b = (_lerp_path(path, t) for t in (t0, (t0 + t1) / 2.0, t1))
        sgn = 1.0 if k % 2 == 0 else -1.0
        off = _unit(np.cross(b - a, (0.0, 0.0, 1.0)) + (0, 0, 1e-6)) * 0.55 * sgn
        taper = 1.0 - 0.25 * k / count
        fig.lock([a + off, m, b - off * 0.6], 3.6 * taper, 2.8 * taper, skin, sides=5, up=(0, 0, 1), root=0.7,
                 v=(0.15, 0.6))
    # the tie and the loose tuft below it
    end = _lerp_path(path, 0.92)
    fig.ball(end, 1.0, "teal", skin, sides=6, squash=(1.2, 0.7, 1.2))
    tip = np.asarray(BRAID_TIP, np.float64)
    for dx in (-0.6, 0.0, 0.6):
        fig.lock([end, end + (dx * 0.6, -2.0, 0.2), tip + (dx * 1.6, -2.4, 0.0)], 1.6, 1.2, skin, sides=4,
                 up=(0, 0, 1), root=0.8, upto=0)


# --------------------------------------------------------------------------- hat

def _hat(fig: kit.Figure) -> None:
    tip = fig.chain_skin("head", "hat_tip")
    crown = [(0.0, 69.8, -0.2), (0.0, 73.2, -0.3), (0.1, 76.4, -0.4), (-0.6, 79.4, -0.6), (-2.6, 81.8, -0.8),
             (-5.2, 82.5, -0.9), (-7.4, 81.0, -1.0), (-8.5, 78.9, -1.0), (-8.8, 77.7, -1.0), (-8.85, 77.3, -1.0)]
    radii = [(5.2, 5.2), (5.5, 5.4), (5.5, 5.4), (5.0, 4.9), (4.1, 4.0), (3.3, 3.2), (2.5, 2.4), (1.7, 1.6), (0.9, 0.9),
             (0.0, 0.0)]
    fig.sweep(crown, radii, "headgear", tip, sides=14, up=(0, 0, 1), cap_start=False)
    fig.disc((0.0, BRIM_Y, -0.2), BRIM_IN, BRIM_OUT, "brim", "head", under="lining", droop=BRIM_DROOP,
             wave=lambda az: _brim_wave(-az), sides=18)
    # a gold crescent pinned to the band, over her left brow
    _crescent(fig, (2.6, 72.0, 5.0), 1.1, "moon", "head", facing=(0.45, 0.0, 1.0), upto=1)
    with fig.no_outline():
        for name, az, length, _ in CHARMS:
            top = fig.pos(name)
            fig.sweep([top + (0, 0.6, 0), top, top - (0, length - 0.7, 0)], (0.07, 0.07), "gold",
                      fig.chain_skin("head", name), sides=3, upto=1)
    for name, az, length, kind in CHARMS:
        centre = fig.pos(name) - (0.0, length, 0.0)
        facing = (math.sin(math.radians(az)) * 0.4, 0.0, 1.0)
        if kind == "star":
            _star(fig, centre, 1.05, 0.4, "charm", name, facing=facing)
        else:
            _crescent(fig, centre, 1.0, "moon", name, facing=facing)


# --------------------------------------------------------------------------- face

def _spectacles(fig: kit.Figure) -> None:
    """Round gold rims just in front of the eyes, a bridge over the nose, arms back to the ears."""
    if fig.lod > 0:
        return
    n = 12
    inner, outer = {}, {}
    with fig.no_outline():
        for sgn in (1.0, -1.0):
            c = fig.head_point(sgn * 27.0, 66.25, 0.6)
            f = _unit((sgn * math.sin(math.radians(14.0)), 0.0, math.cos(math.radians(14.0))))
            side = _unit(np.cross((0.0, 1.0, 0.0), f))
            ring = [c + side * math.cos(2 * math.pi * k / n) * 1.5 + np.array([0, 1, 0]) * math.sin(
                2 * math.pi * k / n) * 1.32 for k in range(n + 1)]
            fig.sweep(ring, (0.1, 0.1), "gold", "head", sides=4, up=tuple(f), cap_start=False, cap_end=False)
            pick = sorted(ring[:-1], key=lambda p: sgn * p[0])
            inner[sgn], outer[sgn] = pick[0], pick[-1]
            fig.sweep([outer[sgn], fig.head_point(sgn * 62.0, 66.6, 0.35), fig.head_point(sgn * 86.0, 66.6, 0.2)],
                      (0.08, 0.08), "gold", "head", sides=3)
        mid = (inner[1.0] + inner[-1.0]) / 2.0 + (0.0, 0.25, 0.25)
        fig.sweep([inner[1.0], mid, inner[-1.0]], (0.09, 0.09), "gold", "head", sides=3)


# --------------------------------------------------------------------------- outfit

def _strap_skin(fig: kit.Figure):
    def skin(p):
        y = float(p[1])
        if y >= 50.0:
            return fig.skin("chest")
        if y >= 44.0:
            return fig.skin("chest", "spine", (y - 44.0) / 6.0)
        return fig.skin("spine", "pelvis", float(np.clip((y - 39.0) / 5.0, 0.0, 1.0)))
    return skin


def _coat(fig: kit.Figure) -> None:
    fig.shell("torso", 41.5, 58.9, "extra_a", offset=0.28, sides=14)                       # the coat's body
    fig.skirt(ROBE, columns=20, hem=lambda az: 0.9 * (1.0 - math.cos(math.radians(az))) / 2.0)
    fig.shell("torso", 44.3, 46.9, "belt", offset=1.2, sides=14, upto=1)                     # a sash belt
    collar = [fig.ring((0, 59.0, 0.1), 5.0, 3.4, 0.0, ("chest", "neck", 0.9)),
              fig.ring((0, 60.6, 0.2), 2.8, 2.6, 0.5, ("chest", "neck", 0.5)),
              fig.ring((0, 61.8, 0.3), 2.55, 2.45, 1.0, ("neck", "chest", 0.7))]
    fig.tube(collar, 12, (0, 1, 0), (0, 0, 1), "teal")
    for side, _ in fig.sides:
        fig.shell(f"arm_{side}", 5.4, 25.6, "sleeve", offset=lambda s: 0.35 + 0.3 * s, sides=10)
        fig.shell(f"arm_{side}", 23.6, 28.3, "extra_b", offset=lambda s: 0.85 + 0.9 * s, sides=10, cap_hi="shadow")


def _capelet(fig: kit.Figure) -> None:
    """A short round capelet over the shoulders, scalloped at the hem, two-sided."""
    n = fig.pick(22, 14, 9)
    profile = [(59.7, 5.4, 3.9, 0.1), (58.4, 8.4, 4.9, 0.1), (55.4, 10.4, 6.5, 0.2), (52.6, 11.0, 7.2, 0.2)]
    rows = []
    for i, (y, rs, rf, z) in enumerate(profile):
        s = i / (len(profile) - 1)
        points = []
        for k in range(n):
            az = 360.0 * k / n
            a = math.radians(az)
            drop = s * 0.9 * abs(math.sin(math.radians(az * 3.0))) ** 0.5
            points.append((rs * math.sin(a), y - drop, z + rf * math.cos(a)))
        rows.append((s, points))
    fig.grid(rows, "cloak", "chest", outward=(0.0, 50.0, 0.0), back_rect="lining", closed=True)
    # the clasp: a small gold lantern at the throat
    fig.box((0.0, 59.4, 4.25), (0.55, 0.7, 0.35), "gold", "chest", upto=1)
    fig.ball((0.0, 59.4, 4.65), 0.38, "lamp", "chest", sides=6, upto=1)
    fig.ball((0.0, 60.35, 4.25), 0.3, "gold", "chest", sides=5, upto=0)


def _satchel(fig: kit.Figure) -> None:
    # the strap: a slanted loop from her left shoulder (under the capelet) to the bag at her right hip
    n = fig.pick(16, 10, 0)
    if n:
        pts = []
        for k in range(n + 1):
            th = math.radians(36.0 - (36.0 + 216.0) * k / n)          # from the front left, round by her right
            y = 49.0 + 10.0 * math.sin(th)
            az = math.degrees(th) if k > 0 else 36.0
            r = _robe_radius(fig, az, y) + 0.35
            pts.append((r * math.sin(th), y, r * math.cos(th)))
        fig.sweep(pts, (0.55, 0.16), "belt", _strap_skin(fig), sides=4, up=(0, 0, 1), upto=1)
    bag = "satchel"
    fig.box((-10.5, 36.0, 0.6), (1.4, 3.0, 3.4), "extra_c", bag)
    fig.box((-12.1, 35.2, 0.7), (0.75, 3.3, 2.6), "book", bag, upto=1)               # the thick book
    fig.box((-12.15, 35.2, 0.85), (0.55, 3.1, 2.6), "pages", bag, upto=0)
    fig.box((-10.5, 33.4, 3.95), (0.45, 0.55, 0.12), "gold", bag, upto=0)              # buckle
    for base, top, r, rect in (((-10.0, 37.0, -1.6), (-10.9, 43.6, -3.0), 0.62, "cream"),
                               ((-10.2, 37.0, -0.2), (-10.6, 42.4, -0.4), 0.52, "teal")):
        fig.sweep([base, top], (r, r), rect, bag, sides=7, upto=1)


def build(fig: kit.Figure) -> None:
    fig.body(legs=False, arms=False, torso_lo=41.0)
    _hair(fig)
    _braid(fig)
    _hat(fig)
    _spectacles(fig)
    _coat(fig)
    _capelet(fig)
    _satchel(fig)


# --------------------------------------------------------------------------- texture

def _constellations(rng, u, v, aspect: float, count: int, size: float):
    """(lines, stars, bright stars) masks: little star figures joined by thin lines."""
    lines, stars, bright = (np.zeros_like(u) for _ in range(3))
    for _ in range(count):
        cu, cv = rng.uniform(0.05, 0.95), rng.uniform(0.1, 0.8)
        pts = [(cu, cv)]
        for _ in range(int(rng.integers(3, 6))):
            du, dv = rng.uniform(-1.0, 1.0, 2) * size
            pts.append((float(np.clip(pts[-1][0] + du, 0.02, 0.98)), float(np.clip(pts[-1][1] + dv * aspect, 0.02, 0.9))))
        for a, b in zip(pts, pts[1:]):
            lines = np.maximum(lines, P.segment(u, v, a, b, size * 0.06, aspect))
        for i, (su, sv) in enumerate(pts):
            mask = P.star(u, v, su, sv, size * (0.32 if i == 0 else 0.2), aspect)
            stars = np.maximum(stars, mask)
            if i == 0:
                bright = np.maximum(bright, mask)
    return lines, stars, bright


def _paint_coat(canvas: P.Canvas, rng) -> None:
    # the coat's body: two rows of gold buttons down a placket, constellations
    u, v = canvas.uv("extra_a")
    img = P.mix(P.flat(u, COAT), COAT_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5))
    img = P.mix(img, GOLD, P.band(np.abs(np.abs(u - 0.5) - 0.06), 0.0, 0.008))
    for row in np.arange(0.12, 0.95, 0.12):
        for side in (-1.0, 1.0):
            img = P.mix(img, GOLD, P.disc(u, v, 0.5 + side * 0.035, row, 0.017, 0.017))
    lines, stars, _ = _constellations(rng, u, v, 1.0, 4, 0.08)
    img = P.mix(img, TEAL_DARK, lines * P.band(np.abs(u - 0.5), 0.1, 0.5))
    img = P.mix(img, GOLD, stars * P.band(np.abs(u - 0.5), 0.1, 0.5))
    canvas.put("extra_a", img)
    canvas.put("torso", P.flat(canvas.uv("torso")[0], COAT_DARK))
    # the robe: coat panels with fold shadows, a cream underdress showing in a V at the front,
    # constellations, a gold line and the team-colour hem band
    u, v = canvas.uv("skirt")
    img = P.mix(P.flat(u, COAT), COAT_DARK, P.folds(rng, u, v, 14, depth=0.9))
    lines, stars, bright = _constellations(rng, u, v, 1.37, 12, 0.06)
    img = P.mix(img, TEAL_DARK, lines)
    img = P.mix(img, GOLD, stars)
    img = P.mix(img, STARLIGHT, bright)
    opening = np.abs(u - 0.25) < 0.003 + 0.036 * v ** 1.5
    trim = np.abs(u - 0.25) < 0.011 + 0.036 * v ** 1.5
    img = P.mix(img, GOLD, trim)
    img = P.mix(img, TEAL, opening)
    img = P.mix(img, TEAL_DARK, opening & P.stripes(u, 140, 0.3).astype(bool))
    img = P.mix(img, GOLD, P.band(v, 0.8, 0.82))
    canvas.put("skirt", img)
    canvas.set_glow("skirt", bright * (1.0 - opening))
    canvas.set_team("skirt", P.band(v, 0.82, 1.0) * (1.0 - trim))
    # sleeves, cuffs turned back to the teal lining
    u, v = canvas.uv("sleeve")
    img = P.mix(P.flat(u, COAT), COAT_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5))
    lines, stars, _ = _constellations(rng, u, v, 1.0, 2, 0.1)
    canvas.put("sleeve", P.mix(P.mix(img, TEAL_DARK, lines), GOLD, stars))
    u, v = canvas.uv("extra_b")
    img = P.mix(P.flat(u, TEAL), TEAL_DARK, P.band(np.abs(u - 0.5), 0.32, 0.5))
    img = P.mix(img, GOLD, P.band(v, 0.0, 0.08) + P.band(v, 0.9, 1.0))
    canvas.put("extra_b", img)


def _paint_team(canvas: P.Canvas, rng) -> None:
    # the hat: team colour with a cream band at the bottom of the crown and gold stars
    u, v = canvas.uv("headgear")
    img = P.mix(P.flat(u, (205, 205, 205)), (150, 150, 150), P.folds(rng, u, v, 7, depth=0.8))
    canvas.put("headgear", img)
    canvas.set_team("headgear", P.band(v, 0.1, 1.0))
    stars = P.scatter(rng, u, v, 6, 0.06, canvas.aspect("headgear"), margin=0.15) * P.band(v, 0.2, 0.9)
    band = P.band(v, 0.0, 0.1)
    canvas.px("headgear")[...] = P.mix(P.mix(canvas.px("headgear"), CREAM, band), GOLD,
                                       stars + P.band(v, 0.085, 0.1))
    canvas.masks("headgear")[..., 2] *= 1.0 - np.clip(stars + band, 0.0, 1.0)
    u, v = canvas.uv("brim")
    canvas.put("brim", P.mix(P.flat(u, (210, 210, 210)), (165, 165, 165), P.band(v, 0.12, 0.2)))
    canvas.set_team("brim", P.band(v, 0.07, 1.0))
    canvas.px("brim")[...] = P.mix(canvas.px("brim"), GOLD, P.band(v, 0.0, 0.07))
    # the capelet: team colour, a scalloped gold edge, little gold stars
    u, v = canvas.uv("cloak")
    img = P.mix(P.flat(u, (210, 210, 210)), (160, 160, 160), P.folds(rng, u, v, 10, depth=0.6))
    canvas.put("cloak", img)
    edge = P.band(v, 0.9, 1.0) + P.scallop(u, v, 22, 0.8, 0.1) * P.band(v, 0.0, 0.9) * (1.0 - P.scallop(u, v, 22, 0.84, 0.1))
    edge = np.clip(edge, 0.0, 1.0)
    stars = P.scatter(rng, u, v, 10, 0.035, canvas.aspect("cloak") * 1.3, margin=0.1) * P.band(v, 0.15, 0.75)
    canvas.set_team("cloak", 1.0 - np.clip(edge + stars, 0.0, 1.0))
    canvas.px("cloak")[...] = P.mix(canvas.px("cloak"), GOLD, np.clip(edge + stars, 0.0, 1.0))


def _paint_bag(canvas: P.Canvas) -> None:
    u, v = canvas.uv("extra_c")
    img = P.mix(P.flat(u, TEAL_DARK), P.shade(TEAL_DARK), P.band(v, 0.0, 0.42))
    img = P.mix(img, GOLD, P.band(np.abs(v - 0.42), 0.0, 0.025) + P.band(np.abs(u - 0.5), 0.46, 0.5))
    canvas.put("extra_c", img)


def paint(canvas: P.Canvas, rng) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR, iris=(240, 186, 84),
                                iris_light=(255, 236, 170), eye_shape="gentle", eye_size=1.06, brow="soft",
                                mouth="smile", blush=0.55, eyeshadow=(214, 178, 214), marks=("freckles",),
                                lash=(40, 30, 64)))
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng)
    P.paint_bands(canvas, "foot", [(0.0, 1.0, COAT_DARK), (0.0, 0.25, P.shade(COAT_DARK))])
    _paint_coat(canvas, rng)
    _paint_team(canvas, rng)
    _paint_bag(canvas)
