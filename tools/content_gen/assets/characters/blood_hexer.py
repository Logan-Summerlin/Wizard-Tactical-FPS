"""Blood Hexer (Ashen Covenant): a haughty curse-caster from an old noble house, gothic and
immaculate, who looks down on everyone.

Wine-red hair in two big spiral drill ringlets that hang from high on the sides of her head
and bounce, a small black top hat tilted on her crown with an ember band, a rose and two
ribbon tails. Crimson slit-pupil eyes, a beauty mark, a small smirk with a fang. A high
cream lace collar with a choker and a glowing brooch, puffed wine sleeves over tight black
ones with lace cuffs, a laced wine corset, and a bell-shaped knee-length dress of three
ruffled, scalloped tiers (wine, black, ember) with a very large ember bow at the back whose
two long tails swing. Dark tights and buckled heeled ankle boots.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import kit
from . import paint as P
from .rig import Dangle

NAME = "blood_hexer"
TEAM = "covenant"
TITLE = "Blood Hexer"
BLURB = "A haughty noble curse-caster in drill curls, a tilted top hat and a three-tiered gothic dress."
SCHEME_PENDING = True     # not yet in her side's new colours: delete this line when she passes the value rule

BUILD = kit.Build(bust=1.0, waist=0.92, hips=1.0, head=1.03)

HAIR, HAIR_DARK, HAIR_LIGHT = (150, 28, 62), (90, 14, 44), (232, 104, 128)
SKIN, SKIN_SHADE = (255, 230, 216), (236, 182, 182)
BLACK, BLACK_DARK = (52, 38, 50), (30, 22, 32)
WINE, WINE_DARK = (138, 26, 54), (90, 16, 44)
LACE, LACE_DARK = (246, 234, 212), (204, 184, 170)
GOLD, GOLD_DARK = (222, 176, 88), (160, 112, 56)
IRIS = (226, 32, 58)

SWATCHES = {
    "gold": P.Swatch(GOLD, spec=0.6),
    "ribbon": P.Swatch((0, 0, 0), team=True),
    "lining": P.Swatch((0, 0, 0), team=True),
    "gem": P.Swatch((255, 70, 96), illum=1.0, spec=0.6),
    "rose": WINE,
    "boot": (34, 24, 32),
    "choker": BLACK_DARK,
    "curl": HAIR,
}

DRILL_TIP = {"l": (10.0, 47.0, -5.8), "r": (-10.0, 47.0, -5.8)}
TAIL_TIP = {"l": (4.4, 21.5, -13.4), "r": (-4.4, 21.5, -13.4)}

JOINTS = [
    ("drill_l", "head", (6.0, 68.6, -2.6), Dangle(stiffness=75.0, damping=5.0, hang=0.85, limit=40.0)),
    ("drill_l2", "drill_l", (9.6, 58.4, -6.2), Dangle(tip=DRILL_TIP["l"], stiffness=60.0, damping=4.5, hang=0.9,
                                                       limit=45.0, radius=1.6)),
    ("drill_r", "head", (-6.0, 68.6, -2.6), Dangle(stiffness=75.0, damping=5.0, hang=0.85, limit=40.0)),
    ("drill_r2", "drill_r", (-9.6, 58.4, -6.2), Dangle(tip=DRILL_TIP["r"], stiffness=60.0, damping=4.5, hang=0.9,
                                                        limit=45.0, radius=1.6)),
    ("hat_ribbon", "head", (1.5, 72.8, -2.8), Dangle(tip=(2.4, 64.6, -7.4), stiffness=50.0, damping=5.0, hang=0.7,
                                                     limit=45.0)),
    ("skirt_b", "pelvis", (0.0, 36.0, -5.5), Dangle(tip=(0.0, 21.5, -12.5), stiffness=90.0, damping=6.0, hang=0.3,
                                                    limit=55.0, radius=1.0)),
    ("skirt_l", "pelvis", (5.0, 36.0, 0.0), Dangle(tip=(14.0, 21.5, 0.1), stiffness=90.0, damping=6.0, hang=0.3,
                                                   limit=55.0, radius=1.0)),
    ("skirt_r", "pelvis", (-5.0, 36.0, 0.0), Dangle(tip=(-14.0, 21.5, 0.1), stiffness=90.0, damping=6.0, hang=0.3,
                                                    limit=55.0, radius=1.0)),
    ("tail_l", "spine", (0.9, 43.0, -6.9), Dangle(stiffness=45.0, damping=5.0, hang=0.55, limit=35.0)),
    ("tail_l2", "tail_l", (3.0, 32.0, -11.4), Dangle(tip=TAIL_TIP["l"], stiffness=38.0, damping=4.5, hang=0.6,
                                                      limit=35.0)),
    ("tail_r", "spine", (-0.9, 43.0, -6.9), Dangle(stiffness=45.0, damping=5.0, hang=0.55, limit=35.0)),
    ("tail_r2", "tail_r", (-3.0, 32.0, -11.4), Dangle(tip=TAIL_TIP["r"], stiffness=38.0, damping=4.5, hang=0.6,
                                                       limit=35.0)),
]

# Chin up, head a little to the side: she looks down her nose at you.
STANCE = {"head": Q.chain(Q.rz(-5.0), Q.rx(-6.0)), "chest": Q.rx(-3.0)}


# --------------------------------------------------------------------------- helpers

def _unit(v) -> np.ndarray:
    v = np.asarray(v, np.float64)
    return v / max(float(np.linalg.norm(v)), 1e-9)


class _Polyline:
    """A path of points walked by arc length (the axis of a drill curl)."""

    def __init__(self, points):
        self.pts = [np.asarray(p, np.float64) for p in points]
        self.cum = [0.0]
        for a, b in zip(self.pts, self.pts[1:]):
            self.cum.append(self.cum[-1] + float(np.linalg.norm(b - a)))
        self.length = self.cum[-1]

    def at(self, s: float) -> np.ndarray:
        if s >= self.length:
            return self.pts[-1] + _unit(self.pts[-1] - self.pts[-2]) * (s - self.length)
        s = max(s, 0.0)
        for k in range(len(self.pts) - 1):
            if s <= self.cum[k + 1]:
                t = (s - self.cum[k]) / max(self.cum[k + 1] - self.cum[k], 1e-9)
                return self.pts[k] + (self.pts[k + 1] - self.pts[k]) * t
        return self.pts[-1]

    def tangent(self, s: float) -> np.ndarray:
        return _unit(self.at(s + 1.5) - self.at(s - 1.5))


def _bell_skin(fig: kit.Figure):
    """The bell skirt: the pelvis carries it; toward the hem the front follows the thighs by
    half and the sides and the back swing on skirt_l, skirt_r and skirt_b (whose tips stay off
    the floor, so the hem rests on it when she kneels)."""
    def skin(p):
        x, y, z = float(p[0]), float(p[1]), float(p[2]) - 0.1
        share = float(np.clip((37.0 - y) / 12.0, 0.0, 1.0))
        phi = math.degrees(math.atan2(abs(x), z))                 # 0 front .. 180 back
        tent = lambda centre: share * max(0.0, 1.0 - abs(phi - centre) / 90.0)
        left = float(np.clip(0.5 + x / 9.0, 0.0, 1.0))
        thigh = 0.85 * tent(0.0)
        w = {"thigh_l": thigh * left, "thigh_r": thigh * (1.0 - left), "skirt_b": tent(180.0),
             "skirt_l" if x > 0.0 else "skirt_r": tent(90.0)}
        w["pelvis"] = max(0.0, 1.0 - sum(w.values()))
        (n0, w0), (n1, w1) = sorted(w.items(), key=lambda kv: -kv[1])[:2]
        return fig.skin(n0, n1, w0 / max(w0 + w1, 1e-9))
    return skin


def _arm_tube(fig: kit.Figure, side: str, ts, offset, rect: str, sides: int, upto: int = 2) -> None:
    """A tube around an arm through positions ts (distance from the body axis), `offset(s)`
    inches off the skin: finer than fig.shell where the profile matters (a puffed sleeve)."""
    sgn = 1.0 if side == "l" else -1.0
    rings = []
    for i, t in enumerate(ts):
        s = i / (len(ts) - 1)
        rs, rf, _ = fig.radius(f"arm_{side}", t)
        row = kit._lerp_rows(kit.ARM, t)
        skin = (f"{row[4]}_{side}", f"{row[5]}_{side}", row[6])
        off = offset(s)
        rings.append(fig.ring((sgn * t, kit.SHOULDER_Y, 0.0), rs + off, rf + off, s, skin))
    fig.tube(rings, sides, (sgn, 0.0, 0.0), (0.0, 0.0, 1.0), rect, upto=upto)


# --------------------------------------------------------------------------- hair

def _drill_bands(fig: kit.Figure, axis: _Polyline, sgn: float, skin) -> None:
    """A spiral ringlet: a band winding down the axis, each turn a cone that overhangs the next
    (top edge tucked in, bottom edge flared out), so it reads as a stack of curls."""
    turns, per_turn = 5, fig.pick(6, 4, 3)
    chunk = fig.pick(per_turn, 2, 2)                  # grids of at most 3 rows are not thinned further
    total = int(turns * per_turn)
    length = axis.length
    rows = []
    for i in range(total + 1):
        t = i / total
        s = length * t ** 0.85
        tan = axis.tangent(s)
        e1 = _unit(np.cross(tan, (0.0, 0.0, 1.0)))
        e2 = np.cross(e1, tan)
        th = sgn * 2.0 * math.pi * turns * t
        d = math.cos(th) * e1 + math.sin(th) * e2
        r_out = (3.2 - 2.2 * t) * min(1.0, 0.45 + t * 7.0)
        band = 1.3 * length / turns * (1.0 - 0.4 * t)
        rows.append([axis.at(s) + d * r_out * 0.32, axis.at(s + band * 0.45) + d * (r_out * 0.95 + 0.25),
                     axis.at(s + band) + d * r_out])
    for k in range(0, total, chunk):
        part = rows[k:k + chunk + 1]
        centre = axis.at(length * ((k + chunk / 2) / total) ** 0.85 + 2.0)
        fig.grid([(j / chunk, row) for j, row in enumerate(part)], "curl", skin, outward=centre,
                 smooth_angle=70.0)


def _drill(fig: kit.Figure, side: str, sgn: float) -> None:
    root, mid = fig.pos(f"drill_{side}"), fig.pos(f"drill_{side}2")
    tip = np.asarray(DRILL_TIP[side])
    skin = fig.chain_skin("head", f"drill_{side}", f"drill_{side}2")
    top = root + np.array([sgn * 0.5, -0.9, -0.4])
    axis = _Polyline([top, mid, tip])
    # the hair swept up from the side of the head to the tie
    fig.lock([fig.head_point(sgn * 72, 67.0, 0.3), fig.head_point(sgn * 85, 69.0, 0.9), root + (0, 0.6, 0),
              root + (sgn * 0.6, -0.8, -0.3)], 3.4, 2.4, "head", sides=6, root=0.9, v=(0.1, 0.4))
    fig.sweep([top, mid, tip], [(1.4, 1.4), (1.0, 1.0), (0.2, 0.2)], "hair", skin, sides=6, upto=0)
    _drill_bands(fig, axis, sgn, skin)
    # tie: a gold ring and a small ember bow
    fig.sweep([root + (0, 0.5, 0), root + (sgn * 0.3, -0.7, -0.2)], (1.25, 1.25), "gold", "head", sides=8, cap_start=False,
              cap_end=False, upto=1)
    for dz in (-1.0, 1.0):
        fig.ball(root + np.array([sgn * 1.2, 0.6, dz * 1.1]), 0.95, "ribbon", "head", sides=5,
                 squash=(0.6, 0.8, 1.2), upto=1)


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.55, hairline=70.8, temple=56.0, ear=72.0, nape=63.2)
    # swept fringe parted a little off centre, longer at the sides
    for az, drop, width, curl in ((-56, 6.4, 2.4, -1), (-36, 4.2, 2.6, -1), (-16, 3.4, 2.6, -1), (4, 3.0, 2.4, 1),
                                  (22, 3.6, 2.6, 1), (40, 4.4, 2.6, 1), (58, 6.4, 2.4, 1)):
        root = fig.head_point(az * 0.7 - 6, 71.6, 0.5)
        mid = fig.head_point(az + curl * 3, 70.0 - drop * 0.35, 0.8)
        tip = fig.head_point(az + curl * 8, 70.4 - drop, 0.45)
        fig.lock([root, mid, tip], width, 0.7, "head", up=(0, 0, 1), upto=2 if abs(az) < 30 else 1)
    # side locks framing the face, curling in under the jaw
    for side, sgn in fig.sides:
        path = [fig.head_point(sgn * 70, 70.0, 0.6), fig.head_point(sgn * 76, 66.0, 1.0),
                fig.head_point(sgn * 70, 62.8, 1.2), fig.head_point(sgn * 55, 60.6, 1.4)]
        fig.lock(path, 2.2, 1.0, ("head", "neck", 0.8), up=(sgn, 0, 0.3), upto=1)
    # back hair to the shoulder blades
    for az in (138, 166, 194, 222):
        sk = lambda p: ("head", "chest", float(np.clip((p[1] - 56.0) / 9.0, 0.0, 1.0)))
        top = fig.head_point(az, 71.5, 0.45)
        p1 = fig.head_point(az, 67.0, 1.0)
        p2 = fig.head_point(az, 64.0, 1.4)
        fig.lock([top, p1, p2 + (0, -1.0, -0.3), p2 + (0, -8.5, -0.4)], 3.4, 1.1, sk, up=(0, 0, -1), upto=1)
    for side, sgn in fig.sides:
        _drill(fig, side, sgn)


def _hat(fig: kit.Figure) -> None:
    """A small top hat tilted to her left, an ember band, a wine rose and two ribbon tails."""
    n = _unit((0.30, 0.95, 0.10))
    c0 = np.array([1.6, 72.5, 0.2])
    fr = _unit(np.array([0, 0, 1.0]) - n * n[2])
    sd = np.cross(fr, n)
    crown = [c0, c0 + n * 1.9, c0 + n * 3.7, c0 + n * 5.4]
    fig.sweep(crown, [(2.85, 2.65), (2.65, 2.45), (2.8, 2.6), (3.1, 2.9)], "headgear", "head", sides=10,
              cap_start=False)
    fig.disc(c0 + n * 0.1, 2.7, 4.7, "brim", "head", under="shadow", normal=n, front=(0, 0, 1),
             wave=lambda az: 1.0 * math.sin(math.radians(az)) ** 2, sides=10)
    fig.sweep([c0 + n * 0.25, c0 + n * 1.55], (2.92, 2.72), "ribbon", "head", sides=10, cap_start=False,
              cap_end=False)
    rose = c0 + n * 1.0 - sd * 3.0 + fr * 1.0
    fig.ball(rose, 1.05, "rose", "head", sides=8, squash=(1.0, 0.9, 1.0), upto=1)
    for k in (-1.0, 1.0):
        fig.gem(rose - sd * 0.9 + fr * k * 0.9 - n * 0.5, 0.35, "gold", "head", axis=fr * k - sd * 0.5, length=2.0,
                upto=0)
    j = fig.pos("hat_ribbon")
    skin = fig.chain_skin("head", "hat_ribbon")
    for dx, path in ((0.4, [(2.4, 70.0, -5.4), (2.8, 67.2, -6.8), (3.2, 64.6, -7.5)]),
                     (-0.4, [(0.6, 70.2, -5.3), (0.4, 67.4, -6.7), (0.2, 65.4, -7.4)])):
        pts = [j + (dx, 0, 0)] + [np.asarray(p) for p in path]
        fig.sweep(pts, [(0.75, 0.13), (0.8, 0.13), (0.9, 0.13), (0.0, 0.05)], "ribbon", skin, sides=4,
                  up=(0, 0, -1), upto=1)


# --------------------------------------------------------------------------- outfit

def _collar(fig: kit.Figure) -> None:
    """High lace collar (low at the front, under the chin), a choker and a glowing brooch."""
    n = fig.pick(12, 8, 6)
    rows = []
    for k, (y_front, y_back, r, off) in enumerate(((59.3, 59.3, 2.05, 0.0), (61.0, 62.0, 1.95, 0.0),
                                                  (61.9, 64.6, 2.15, 0.6))):
        pts = []
        for i in range(n):
            a = 2.0 * math.pi * i / n
            back = (1.0 - math.cos(a)) / 2.0
            y = y_front + (y_back - y_front) * back
            rr = r + off * back
            pts.append((rr * math.sin(a), y, 0.2 + rr * math.cos(a)))
        rows.append((k / 2.0, pts))
    sk = lambda p: ("neck", "chest", 0.5 if p[1] < 60.0 else 1.0)
    fig.grid(rows, "extra_b", sk, outward=(0.0, 61.0, 0.2), closed=True)
    choker = [fig.ring((0, 60.9, 0.2), 2.12, 2.12, 0.0, "neck"), fig.ring((0, 61.6, 0.2), 2.08, 2.08, 1.0, "neck")]
    fig.tube(choker, 12, (0, 1, 0), (0, 0, 1), "choker", upto=1)
    fig.disc((0.0, 59.2, 3.25), 0.0, 0.95, "gold", "chest", normal=(0, 0.25, 1), front=(0, 1, 0), sides=8, upto=1)
    with fig.no_outline():
        fig.gem((0.0, 59.2, 3.45), 0.55, "gem", "chest", axis=(0, 1, 0), length=1.5, upto=2)
    fig.gem((0.0, 61.25, 2.4), 0.3, "gem", "neck", axis=(0, 1, 0), length=1.6, upto=0)


def _sleeves(fig: kit.Figure) -> None:
    puff = lambda s: 0.3 + 1.45 * math.sin(math.pi * s) ** 0.6
    for side, sgn in fig.sides:
        _arm_tube(fig, side, (5.0, 6.6, 8.3, 10.0, 11.6, 13.2), puff, "sleeve", 10)
        fig.disc((sgn * 13.0, kit.SHOULDER_Y, 0.0), 1.95, 3.0, "extra_b", f"upper_arm_{side}", under="extra_b",
                 droop=0.9, normal=(-sgn, 0, 0), front=(0, 0, 1), sides=8, upto=1)
        fig.disc((sgn * 26.9, kit.SHOULDER_Y, 0.0), 1.35, 2.5, "extra_b", f"forearm_{side}", under="extra_b",
                 droop=1.1, normal=(-sgn, 0, 0), front=(0, 0, 1), sides=8, upto=1)


def _tier(fig: kit.Figure, rows, rect: str, lobes: int, depth: float, ruffle: float, lining: bool = False) -> None:
    """One flared tier of the dress: rows of (height, half-width, half-depth); a ruffled
    surface whose hem hangs in `lobes` scallops `depth` deep."""
    n = fig.pick(lobes * 3, lobes * 2, 12)
    fit = 1.0 / math.cos(math.pi / n)                 # around the circle, not inside it: tiers stay nested
    skin = _bell_skin(fig)
    y_top, y_hem = rows[0][0], rows[-1][0]
    grid = []
    for y, rs, rf in rows:
        s = (y_top - y) / (y_top - y_hem)
        pts = []
        for i in range(n):
            a = -math.pi + 2.0 * math.pi * i / n
            lobe = math.sin(math.pi * ((i * lobes / n) % 1.0))     # 0 between two scallops
            wob = 1.0 + ruffle * s * (lobe - 0.5)
            wob *= fit
            pts.append((rs * wob * math.sin(a), y - depth * s ** 3 * lobe, 0.1 + rf * wob * math.cos(a)))
        grid.append((s, pts))
    fig.grid(grid, rect, skin, outward=(0.0, (y_top + y_hem) / 2.0, 0.0), closed=True)
    if lining:
        with fig.no_outline():
            inside = [(v, pts[::-1]) for v, pts in grid[-2:]]          # u grows to the left seen from outside
            fig.grid(inside, "lining", skin, closed=True)


def _dress(fig: kit.Figure) -> None:
    fig.shell("torso", 41.0, 50.8, "extra_a", offset=0.3, sides=14)              # the laced corset
    _tier(fig, [(32.5, 10.4, 8.7), (28.5, 11.7, 9.9), (24.5, 13.4, 11.6), (21.4, 14.1, 12.2)],
          "extra_c", 12, 1.0, 0.05, lining=True)
    _tier(fig, [(38.0, 8.3, 6.6), (35.0, 9.8, 8.0), (32.0, 11.4, 9.6), (29.0, 12.4, 10.6)], "cloak", 10, 0.9, 0.05)
    _tier(fig, [(43.6, 5.2, 4.0), (40.5, 7.2, 5.7), (37.5, 9.2, 7.4), (34.5, 10.8, 9.0)], "skirt", 9, 0.9, 0.05)


def _bow(fig: kit.Figure) -> None:
    """The very large ember bow at the back of the waist and its two long swinging tails."""
    sk = ("spine", "pelvis", 0.7)
    for side, sgn in fig.sides:
        lobe = [(0.8, 44.0, -6.9), (3.0, 45.3, -7.7), (6.0, 46.5, -8.1), (8.6, 46.3, -7.8), (9.9, 45.3, -7.3),
                (10.3, 44.6, -7.1)]
        fig.sweep([(sgn * x, y, z) for x, y, z in lobe],
                  [(0.8, 0.5), (2.0, 0.9), (3.0, 1.15), (3.1, 1.05), (2.2, 0.8), (0.0, 0.0)], "ribbon", sk, sides=6,
                  up=(0, 0, 1))
        skin = fig.chain_skin("spine", f"tail_{side}", f"tail_{side}2")
        j, j2, tip = fig.pos(f"tail_{side}"), fig.pos(f"tail_{side}2"), np.asarray(TAIL_TIP[side])
        path = [j, (j + j2) / 2 + (0, 0, -0.5), j2, (j2 + tip) / 2 + (0, 0, -0.4), tip, tip + (sgn * 0.2, -1.6, 0)]
        fig.sweep(path, [(1.4, 0.3), (1.6, 0.3), (1.8, 0.3), (2.0, 0.3), (2.2, 0.3), (0.0, 0.1)], "ribbon",
                  skin, sides=4, up=(0, 0.3, -1))
    fig.ball((0.0, 44.0, -7.1), 1.5, "ribbon", sk, sides=6, squash=(1.0, 1.1, 0.75))


def _legs(fig: kit.Figure) -> None:
    for side, sgn in fig.sides:
        fig.shell(f"leg_{side}", 8.0, 9.7, "boot", offset=0.3, sides=10)
        fig.box((sgn * 6.2, 6.4, 0.6), (0.12, 0.55, 0.7), "gold", f"shin_{side}", upto=0)


def build(fig: kit.Figure) -> None:
    fig.torso(lo=50.0)                    # under the corset and the dress there is no body
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.arm(side, lo=11.5)            # under the puffed sleeve
        fig.hand(side)
        fig.leg(side, hi=28.0)
        fig.foot(side, heel=1.4)
    _hair(fig)
    _hat(fig)
    _collar(fig)
    _sleeves(fig)
    _dress(fig)
    _bow(fig)
    _legs(fig)


# --------------------------------------------------------------------------- texture

def _lace(u, v, rows: int = 1, aspect: float = 1.0):
    """Cream lace: a scalloped edge at the bottom, rows of small holes."""
    img = P.flat(u, LACE)
    img = P.mix(img, LACE_DARK, P.stripes(v * 6.0 * rows, 1, 0.12))
    holes = ((((u * 14.0) % 1.0) - 0.5) ** 2 + ((((v * 4.0 * rows) % 1.0) - 0.5) / aspect) ** 2) < 0.05
    return P.mix(img, LACE_DARK, holes)


def _paint_bodice(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("torso")                                     # black blouse, a lace jabot down the front
    img = P.flat(u, BLACK)
    img = P.mix(img, BLACK_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5))
    tier = (v * 11.0) % 1.0                                        # three stacked ruffles, widening down
    jabot = P.band(np.abs(u - 0.5), 0.0, 0.03 + 0.05 * tier) * P.band(v, 0.0, 0.27)
    img = P.mix(img, LACE, jabot)
    img = P.mix(img, LACE_DARK, jabot * P.band(tier, 0.8, 1.0))
    img = P.mix(img, GOLD, P.band(np.abs(np.abs(u - 0.5) - 0.11 - 0.05 * v), 0.0, 0.008) * P.band(v, 0.03, 0.36))
    canvas.put("torso", img, spec=0.05)

    u, v = canvas.uv("extra_a")                                   # corset: wine, black side panels, lacing
    img = P.flat(u, WINE)
    img = P.mix(img, WINE_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5))
    img = P.mix(img, BLACK, P.band(np.abs(np.abs(u - 0.5) - 0.17), 0.0, 0.03))
    front = P.band(np.abs(u - 0.5), 0.0, 0.07)
    img = P.mix(img, BLACK_DARK, front)
    lacing = (np.abs(np.abs(((v * 7.0) % 1.0) - 0.5) * 0.14 - np.abs(u - 0.5)) < 0.012) * front
    img = P.mix(img, LACE, lacing)
    eyelets = P.band(np.abs(np.abs(u - 0.5) - 0.075), 0.0, 0.01) * P.stripes(v * 7.0 + 0.5, 1, 0.3)
    img = P.mix(img, GOLD, eyelets)
    img = P.mix(img, GOLD, P.band(v, 0.0, 0.05) + P.band(v, 0.95, 1.0))
    canvas.put("extra_a", img, spec=0.12)
    canvas.set_spec("extra_a", eyelets, 0.6)


def _paint_tiers(canvas: P.Canvas, rng) -> None:
    for rect, base, dark in (("skirt", WINE, WINE_DARK), ("cloak", BLACK, BLACK_DARK), ("extra_c", (210, 210, 210),
                                                                                       (150, 150, 150))):
        u, v = canvas.uv(rect)
        img = P.mix(P.flat(u, base), dark, P.folds(rng, u, v, 12, depth=0.9, wobble=0.3))
        lace_top = 0.84
        img = P.mix(img, GOLD if rect != "extra_c" else BLACK, P.band(v, lace_top - 0.04, lace_top))
        lace = P.band(v, lace_top, 1.01)
        img = P.mix(img, _lace(u, (v - lace_top) / (1.0 - lace_top), 1, 2.0), lace)
        canvas.put(rect, img, spec=0.05)
        if rect == "extra_c":
            canvas.set_team(rect, P.band(v, 0.0, lace_top - 0.04))
    u, v = canvas.uv("sleeve")                                    # puffed sleeves: wine, gathered
    img = P.mix(P.flat(u, WINE), WINE_DARK, P.stripes(u + 0.02, 10, 0.3) * P.band(np.abs(v - 0.5), 0.12, 0.5))
    img = P.mix(img, WINE_DARK, P.band(np.abs(u - 0.5), 0.36, 0.5))
    canvas.put("sleeve", img, spec=0.08)
    u, v = canvas.uv("extra_b")                                   # lace: collar, frills
    canvas.put("extra_b", P.mix(_lace(u, v, 2), GOLD, P.band(v, 0.0, 0.05)), spec=0.03)


def _paint_hat(canvas: P.Canvas) -> None:
    u, v = canvas.uv("headgear")
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5))
    img = P.mix(img, (90, 70, 92), P.band(np.abs(u - 0.38), 0.0, 0.03))
    canvas.put("headgear", img, spec=0.15)
    u, v = canvas.uv("brim")
    canvas.put("brim", P.mix(P.flat(u, BLACK), GOLD, P.band(v, 0.0, 0.12)), spec=0.15)


def _paint_curl(canvas: P.Canvas) -> None:
    """The drill bands: shadow where a turn tucks under the one above, a glossy highlight on
    the bulge, a dark rim."""
    u, v = canvas.uv("curl")
    img = P.steps(u, [HAIR_DARK, HAIR_DARK, HAIR, HAIR, HAIR_LIGHT, HAIR, HAIR, HAIR_DARK])
    canvas.put("curl", img, spec=0.15)


def paint(canvas: P.Canvas, rng) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE, nails=WINE)
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR, iris=IRIS, iris_dark=(110, 10, 40),
                                eye_shape="sharp", eye_size=1.08, pupil="slit", lash=(40, 20, 34), lash_weight=1.25,
                                eyeshadow=(176, 70, 104), brow="raised", brow_colour=HAIR_DARK, mouth="smirk",
                                lip=(168, 40, 70), blush=0.35, marks=("mole_r", "fangs")))
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng)
    _paint_curl(canvas)
    P.paint_bands(canvas, "arm", [(0.0, 1.0, BLACK)])                           # tight black sleeves
    u, v = canvas.uv("arm")
    canvas.px("arm")[...] = P.mix(canvas.px("arm"), BLACK_DARK, P.band(np.abs(u - 0.5), 0.34, 0.5))
    P.paint_bands(canvas, "leg", [(0.0, 1.0, (66, 34, 54)), (0.83, 1.0, SWATCHES["boot"])])   # tights, boots
    u, v = canvas.uv("leg")
    canvas.px("leg")[...] = P.mix(canvas.px("leg"), (44, 24, 40), P.band(np.abs(u - 0.5), 0.34, 0.5))
    P.paint_bands(canvas, "foot", [(0.0, 1.0, SWATCHES["boot"])])
    _paint_bodice(canvas, rng)
    _paint_tiers(canvas, rng)
    _paint_hat(canvas)
