"""Blood Hexer (Ashen Covenant): a haughty curse-caster from an old noble house, gothic and
immaculate, who looks down her nose at everyone. Covenant scheme (paint.COVENANT): black cloth,
dark navy ribbons and linings, dark red trim, and the team's crimson on the three hems of her
dress, the front of her bodice, the band of her hat and the big bow at her back. Her deep wine
hair, her pale skin and a glowing blood-red gem in her cameo are her own accents. She holds a
slender hex wand daintily.

Two big drill ringlets of wine-red hair spiral down from high on the sides of her head (each a
real coil of five turns, tied with a navy bow) and bounce on two swinging joints each; a swept
fringe and long side locks frame a pale face with half-lidded crimson eyes, long lashes, a beauty
mark and a small smirk, chin raised. A small black top hat sits tilted on her crown with a crimson
band, a navy rosette, a black plume and two navy ribbon tails. A high black collar edged in lace
with a cameo brooch, puffed black sleeves with lace frills, long black opera gloves, a black bodice
with a crimson laced stomacher, and a bell-shaped knee-length dress of three black tiers, each with
a deep crimson scalloped lace hem, a navy ribbon above it and a pale picot edge; a very large
crimson bow at the back whose two long tails swing. Black tights and laced heeled boots.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import glove, kit
from . import paint as P
from .rig import Dangle

NAME = "blood_hexer"
TEAM = "covenant"
TITLE = "Blood Hexer"
BLURB = "A haughty noble curse-caster in drill curls, a tilted top hat and a three-tiered gothic dress."
FOCUS = "wand"

BUILD = kit.Build(bust=1.0, waist=0.92, hips=1.0, head=1.03)

# Her palette: the Covenant's black, navy and dark red; wine hair, porcelain skin, a blood-red gem.
HAIR, HAIR_DARK, HAIR_LIGHT = (116, 20, 50), (58, 8, 30), (214, 78, 116)
SKIN, SKIN_SHADE = (252, 236, 232), (222, 186, 198)
BLACK, BLACK_DARK, BLACK_LIGHT = P.COVENANT.cloth, P.COVENANT.cloth_shade, P.COVENANT.cloth_light
NAVY, NAVY_DARK = P.COVENANT.second, P.COVENANT.second_shade
RED, RED_DARK = P.COVENANT.trim, P.COVENANT.trim_shade
SILVER = P.COVENANT.metal
PICOT = (168, 156, 172)                # the pale lace edges: thin lines only
GEM = (255, 48, 72)
BOOT = (30, 26, 34)

SWATCHES = {
    "silver": P.Swatch(SILVER, spec=0.7),
    "band": P.Swatch((0, 0, 0), team=True),        # hat band, the bow and its tails: crimson
    "navy": NAVY,
    "lining": NAVY_DARK,
    "gem": P.Swatch(GEM, illum=1.0, spec=0.6),
    "cameo": RED_DARK,
    "plume": (30, 22, 34),
    "curl": HAIR,                                  # the drill coils (painted as hair in paint())
}
# Black silk opera gloves: sewn points on the back, a cameo, a crimson frill at the wrist.
GLOVES = glove.Look(BLACK, BLACK_DARK, BLACK_LIGHT, trim=RED, plate=RED_DARK, gem=GEM, seam=BLACK_LIGHT, style="silk")
GLOVE_CUT = glove.Cut(top=26.2, flare=0.55)

DRILL_TIP = {"l": (10.4, 46.0, -5.6), "r": (-10.4, 46.0, -5.6)}
TAIL_TIP = {"l": (4.8, 20.5, -13.8), "r": (-4.8, 20.5, -13.8)}

JOINTS = [
    ("drill_l", "head", (6.0, 68.6, -2.6), Dangle(stiffness=75.0, damping=5.0, hang=0.85, limit=40.0)),
    ("drill_l2", "drill_l", (9.8, 58.0, -6.0), Dangle(tip=DRILL_TIP["l"], stiffness=60.0, damping=4.5, hang=0.9,
                                                       limit=45.0, radius=1.6)),
    ("drill_r", "head", (-6.0, 68.6, -2.6), Dangle(stiffness=75.0, damping=5.0, hang=0.85, limit=40.0)),
    ("drill_r2", "drill_r", (-9.8, 58.0, -6.0), Dangle(tip=DRILL_TIP["r"], stiffness=60.0, damping=4.5, hang=0.9,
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
    ("tail_l2", "tail_l", (3.2, 31.5, -11.6), Dangle(tip=TAIL_TIP["l"], stiffness=38.0, damping=4.5, hang=0.6,
                                                      limit=35.0)),
    ("tail_r", "spine", (-0.9, 43.0, -6.9), Dangle(stiffness=45.0, damping=5.0, hang=0.55, limit=35.0)),
    ("tail_r2", "tail_r", (-3.2, 31.5, -11.6), Dangle(tip=TAIL_TIP["r"], stiffness=38.0, damping=4.5, hang=0.6,
                                                       limit=35.0)),
]

# Chin up, head a little to the side: she looks down her nose at you.
STANCE = {"head": Q.chain(Q.rz(-5.0), Q.rx(-8.0)), "chest": Q.rx(-3.0)}

# The dress's tiers, top to bottom: rows of (height, half-width, half-depth), the scallops of the
# hem and how deep they hang. The atlas rect of each is painted alike (_paint_tier).
TIERS = (
    ("skirt", ((43.6, 5.2, 4.0), (40.5, 7.3, 5.8), (37.5, 9.4, 7.6), (34.3, 11.1, 9.2)), 9, 0.9),
    ("cloak", ((38.0, 8.4, 6.7), (35.0, 10.0, 8.2), (32.0, 11.7, 9.8), (28.8, 12.8, 11.0)), 10, 0.9),
    ("extra_c", ((32.5, 10.6, 8.9), (28.5, 12.0, 10.2), (24.5, 13.8, 12.0), (21.2, 14.6, 12.7)), 12, 1.0),
)
BOOT_TOP = 13.2                       # height of the boots' cuffs
GLOVE_TOP = 15.6                      # the gloves' tops (distance from the body axis)
HEM_TOP = 0.58                        # where each tier's crimson hem starts (v of its rect)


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


def _bow_loops(fig: kit.Figure, knot, across, up, size: float, rect: str, skin, squash, upto: int = 2) -> None:
    """A small two-loop ribbon bow at `knot`: loops toward +-across, tilted up; `squash` flattens
    each loop (x, y, z) into a ribbon's lens."""
    across, up = _unit(across), _unit(up)
    for k in (-1.0, 1.0):
        c = np.asarray(knot, np.float64) + across * k * size * 0.9 + up * size * 0.25
        fig.ball(c, size * 0.75, rect, skin, sides=6, squash=squash, upto=upto)


# --------------------------------------------------------------------------- hair

def _coil_rows(fig: kit.Figure, axis: _Polyline, sgn: float):
    """The rows of a drill ringlet: a fat ribbon of hair wound five times round the axis, its
    turns overlapping, so it reads as a stack of curls. Each row is a cross-section (an ellipse
    long along the axis); u runs round it from the outside of the coil."""
    turns = 5.0
    per_turn, ring = fig.pick(8, 8, 9), fig.pick(5, 4, 3)
    total = int(turns * per_turn)
    rows = []
    for i in range(total + 1):
        t = i / total
        s = axis.length * t ** 0.85
        tan = axis.tangent(s)
        e1 = _unit(np.cross(tan, (0.0, 0.0, 1.0)))
        e2 = np.cross(e1, tan)
        th = sgn * 2.0 * math.pi * turns * t
        d = math.cos(th) * e1 + math.sin(th) * e2
        outer = (2.3 + 1.1 * min(1.0, t / 0.15)) * (1.0 - 0.78 * max(0.0, t - 0.15) / 0.85)
        thick = 0.55 * outer * (1.0 - 0.5 * t) + 0.08
        reach = outer - thick
        pitch = 0.85 * axis.length / turns * (1.0 - 0.45 * t) * min(1.0, 0.35 + t * 6.0)
        centre = axis.at(s) + d * reach
        pts = [centre + d * thick * math.cos(2.0 * math.pi * k / ring) + tan * 0.62 * pitch *
               math.sin(2.0 * math.pi * k / ring) for k in range(ring)]
        rows.append((t, pts))
    return rows


def _drill(fig: kit.Figure, side: str, sgn: float) -> None:
    root, mid = fig.pos(f"drill_{side}"), fig.pos(f"drill_{side}2")
    tip = np.asarray(DRILL_TIP[side])
    skin = fig.chain_skin("head", f"drill_{side}", f"drill_{side}2")
    top = root + np.array([sgn * 0.5, -0.9, -0.4])
    axis = _Polyline([top, mid, tip])
    # the hair swept up from the side of the head to the tie
    fig.lock([fig.head_point(sgn * 72, 67.0, 0.3), fig.head_point(sgn * 85, 69.0, 0.9), root + (0, 0.6, 0),
              root + (sgn * 0.6, -0.8, -0.3)], 3.4, 2.4, "head", sides=6, root=0.9, v=(0.1, 0.4))
    fig.sweep([top, mid, tip], [(1.5, 1.5), (1.0, 1.0), (0.2, 0.2)], "hair", skin, sides=5, upto=0)   # the core
    rows = _coil_rows(fig, axis, sgn)
    fig.grid(rows, "curl", skin, outward=axis.at(axis.length * 0.4), closed=True, smooth_angle=75.0)
    # the tie: a silver ring and a navy bow
    fig.sweep([root + (0, 0.5, 0), root + (sgn * 0.3, -0.7, -0.2)], (1.2, 1.2), "cameo", "head", sides=8,
              cap_start=False, cap_end=False, upto=1)
    _bow_loops(fig, root + np.array([sgn * 1.0, 0.2, 0.0]), (0.0, 0.0, 1.0), (sgn, 0.6, 0.0), 1.3, "navy",
               "head", (0.45, 0.75, 1.15), upto=1)


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.55, hairline=70.8, temple=56.0, ear=72.0, nape=63.2)
    # swept fringe parted a little off centre, longer at the sides
    for az, drop, width, curl in ((-56, 6.4, 2.4, -1), (-36, 4.2, 2.6, -1), (-16, 3.4, 2.6, -1), (4, 3.0, 2.4, 1),
                                  (22, 3.6, 2.6, 1), (40, 4.4, 2.6, 1), (58, 6.4, 2.4, 1)):
        root = fig.head_point(az * 0.7 - 6, 71.6, 0.5)
        mid = fig.head_point(az + curl * 3, 70.0 - drop * 0.35, 0.8)
        tip = fig.head_point(az + curl * 8, 70.4 - drop, 0.45)
        fig.lock([root, mid, tip], width, 0.7, "head", up=(0, 0, 1), upto=2 if abs(az) < 30 else 1)
    # long side locks framing the face, curling in under the jaw
    for side, sgn in fig.sides:
        path = [fig.head_point(sgn * 70, 70.0, 0.6), fig.head_point(sgn * 76, 66.0, 1.0),
                fig.head_point(sgn * 72, 62.4, 1.2), fig.head_point(sgn * 58, 59.6, 1.5)]
        fig.lock(path, 2.3, 1.0, ("head", "neck", 0.8), up=(sgn, 0, 0.3), upto=1)
    # back hair to the shoulder blades
    for az in (138, 166, 194, 222):
        sk = lambda p: ("head", "chest", float(np.clip((p[1] - 56.0) / 9.0, 0.0, 1.0)))
        top = fig.head_point(az, 71.5, 0.45)
        p1 = fig.head_point(az, 67.0, 1.0)
        p2 = fig.head_point(az, 64.0, 1.4)
        fig.lock([top, p1, p2 + (0, -1.0, -0.3), p2 + (0, -8.5, -0.4)], 3.4, 1.1, sk, up=(0, 0, -1), upto=1)
    for side, sgn in fig.sides:
        _drill(fig, side, sgn)


# --------------------------------------------------------------------------- hat

def _hat(fig: kit.Figure) -> None:
    """A small top hat tilted to her left: a crimson band, a navy rosette with a gem, a black
    plume sweeping back and two navy ribbon tails."""
    n = _unit((0.30, 0.95, 0.10))
    c0 = np.array([1.6, 72.5, 0.2])
    fr = _unit(np.array([0, 0, 1.0]) - n * n[2])
    sd = np.cross(fr, n)                               # toward her right
    crown = [c0, c0 + n * 2.2, c0 + n * 4.4, c0 + n * 6.3]
    fig.sweep(crown, [(2.85, 2.65), (2.62, 2.42), (2.75, 2.55), (3.15, 2.95)], "headgear", "head", sides=10,
              cap_start=False)
    fig.disc(c0 + n * 0.1, 2.7, 4.9, "brim", "head", under="lining", normal=n, front=(0, 0, 1),
             wave=lambda az: 1.2 * math.sin(math.radians(az)) ** 2, sides=10)
    fig.sweep([c0 + n * 0.25, c0 + n * 1.75], (2.92, 2.72), "band", "head", sides=10, cap_start=False,
              cap_end=False)
    rosette = c0 + n * 1.0 - sd * 2.95 + fr * 0.9
    fig.ball(rosette, 1.05, "navy", "head", sides=8, squash=(0.45, 1.0, 1.0), upto=1)
    with fig.no_outline():
        fig.gem(rosette - sd * 0.6, 0.38, "gem", "head", axis=-sd, length=1.2, upto=1)
    for k, (lift, back, width) in enumerate(((5.6, 6.5, 3.6), (3.8, 7.8, 2.6))):
        root = c0 + n * 1.3 - sd * 2.6 - fr * 0.4
        path = [root, root + n * lift * 0.55 - sd * 0.7 - fr * back * 0.25,
                root + n * lift - sd * 1.5 - fr * back * 0.65, root + n * (lift - 1.2) - sd * 2.0 - fr * back]
        fig.lock(path, width, 0.5, "head", rect="plume", sides=4, up=-sd, root=0.4, v=(0.5, 0.5),
                 upto=1 if k == 0 else 0)
    j = fig.pos("hat_ribbon")
    skin = fig.chain_skin("head", "hat_ribbon")
    for dx, path in ((0.4, [(2.4, 70.0, -5.4), (2.8, 67.2, -6.8), (3.2, 64.6, -7.5)]),
                     (-0.4, [(0.6, 70.2, -5.3), (0.4, 67.4, -6.7), (0.2, 65.4, -7.4)])):
        pts = [j + (dx, 0, 0)] + [np.asarray(p) for p in path]
        fig.sweep(pts, [(0.75, 0.13), (0.8, 0.13), (0.9, 0.13), (0.0, 0.05)], "navy", skin, sides=4,
                  up=(0, 0, -1), upto=1)


# --------------------------------------------------------------------------- outfit

def _collar(fig: kit.Figure) -> None:
    """A high black collar edged in lace (low at the front, under the chin) and a cameo
    brooch with a glowing gem at the throat."""
    n = fig.pick(12, 8, 6)
    rows = []
    for k, (y_front, y_back, r, off) in enumerate(((59.3, 59.3, 2.05, 0.0), (61.0, 62.2, 1.95, 0.0),
                                                  (61.9, 64.8, 2.2, 0.7))):
        pts = []
        for i in range(n):
            a = 2.0 * math.pi * i / n
            back = (1.0 - math.cos(a)) / 2.0
            y = y_front + (y_back - y_front) * back
            rr = r + off * back
            pts.append((rr * math.sin(a), y, 0.2 + rr * math.cos(a)))
        rows.append((1.0 - k / 2.0, pts))             # v = 0 at the top edge, as at a frill's rim
    sk = lambda p: ("neck", "chest", 0.5 if p[1] < 60.0 else 1.0)
    fig.grid(rows, "extra_b", sk, outward=(0.0, 61.0, 0.2), closed=True)
    fig.disc((0.0, 59.0, 3.2), 0.0, 1.05, "silver", "chest", normal=(0, 0.25, 1), front=(0, 1, 0), squash=0.78,
             sides=8, upto=1)
    fig.disc((0.0, 59.03, 3.32), 0.0, 0.82, "cameo", "chest", normal=(0, 0.25, 1), front=(0, 1, 0), squash=0.75,
             sides=8, upto=0)
    with fig.no_outline():
        fig.gem((0.0, 59.05, 3.5), 0.42, "gem", "chest", axis=(0, 1, 0), length=1.4, upto=2)


def _sleeves(fig: kit.Figure) -> None:
    puff = lambda s: 0.3 + 1.5 * math.sin(math.pi * s) ** 0.6
    for side, sgn in fig.sides:
        _arm_tube(fig, side, (5.0, 6.6, 8.3, 10.0, 11.6, 13.2), puff, "sleeve", 10)
        fig.disc((sgn * 13.0, kit.SHOULDER_Y, 0.0), 1.95, 3.0, "extra_b", f"upper_arm_{side}", under="lining",
                 droop=0.9, normal=(-sgn, 0, 0), front=(0, 0, 1), sides=8, upto=1)
        fig.shell(f"arm_{side}", GLOVE_TOP, GLOVE_TOP + 1.0, "band", offset=0.22, sides=10, upto=0)   # glove cuffs


def _tier(fig: kit.Figure, rows, rect: str, lobes: int, depth: float, lining: str | None = None) -> None:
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
            wob = (1.0 + 0.05 * s * (lobe - 0.5)) * fit
            pts.append((rs * wob * math.sin(a), y - depth * s ** 3 * lobe, 0.1 + rf * wob * math.cos(a)))
        grid.append((s, pts))
    fig.grid(grid, rect, skin, outward=(0.0, (y_top + y_hem) / 2.0, 0.0), closed=True)
    if lining:
        with fig.no_outline():
            inside = [(v, pts[::-1]) for v, pts in grid[-2:]]          # u grows to the left seen from outside
            fig.grid(inside, lining, skin, closed=True)


def _dress(fig: kit.Figure) -> None:
    fig.shell("torso", 41.0, 50.8, "extra_a", offset=0.3, sides=14)              # the laced corset
    for rect, rows, lobes, depth in reversed(TIERS):
        _tier(fig, rows, rect, lobes, depth, lining="lining" if rect == "extra_c" else None)


def _bow(fig: kit.Figure) -> None:
    """The very large crimson bow at the back of the waist, a navy knot and two long swinging
    tails."""
    sk = ("spine", "pelvis", 0.7)
    for side, sgn in fig.sides:
        lobe = [(0.8, 44.0, -6.9), (3.0, 45.5, -7.8), (6.2, 47.0, -8.3), (9.0, 46.8, -8.0), (10.4, 45.6, -7.4),
                (10.8, 44.8, -7.2)]
        fig.sweep([(sgn * x, y, z) for x, y, z in lobe],
                  [(0.8, 0.5), (2.1, 0.95), (3.2, 1.2), (3.3, 1.1), (2.3, 0.85), (0.0, 0.0)], "band", sk, sides=6,
                  up=(0, 0, 1))
        skin = fig.chain_skin("spine", f"tail_{side}", f"tail_{side}2")
        j, j2, tip = fig.pos(f"tail_{side}"), fig.pos(f"tail_{side}2"), np.asarray(TAIL_TIP[side])
        path = [j, (j + j2) / 2 + (0, 0, -0.5), j2, (j2 + tip) / 2 + (0, 0, -0.4), tip, tip + (sgn * 0.2, -1.6, 0)]
        fig.sweep(path, [(1.4, 0.3), (1.6, 0.3), (1.9, 0.3), (2.1, 0.3), (2.3, 0.3), (0.0, 0.1)], "band",
                  skin, sides=4, up=(0, 0.3, -1))
    fig.ball((0.0, 44.2, -7.3), 1.55, "navy", sk, sides=6, squash=(1.0, 1.1, 0.75))




def _boots(fig: kit.Figure) -> None:
    """Laced heeled boots to the mid calf (painted on the leg rect) with a dark red cuff."""
    v_top = _v_of("leg", BOOT_TOP)
    for side, _ in fig.sides:
        fig.shell(f"leg_{side}", 3.6, BOOT_TOP, "leg", offset=lambda s: 0.35 + 0.15 * (1.0 - s), sides=10,
                  v=(v_top, 1.0))
        fig.shell(f"leg_{side}", BOOT_TOP - 0.8, BOOT_TOP + 0.6, "cameo", offset=0.62, sides=10, upto=1)


def _v_of(part: str, at: float) -> float:
    """Where a position of a limb lies in its rect: as the kit's whole bare limb maps it."""
    table = kit.ARM if part.startswith("arm") else kit.LEG
    return (at - table[0][0]) / (table[-1][0] - table[0][0])


def _limb(fig: kit.Figure, part: str, lo: float, hi: float) -> None:
    """Part of a bare limb, mapped into its rect where the whole limb would put it (so the
    gloves, tights and boots painted on the rect land where they belong)."""
    kind = "arm" if part.startswith("arm") else "leg"
    v = sorted((_v_of(part, lo), _v_of(part, hi)))
    fig.shell(part, lo, hi, kind, sides=kit.BODY_SIDES[kind], cap_hi="skin", v=tuple(v))


def build(fig: kit.Figure) -> None:
    fig.torso(lo=50.0)                    # under the corset and the dress there is no body
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        _limb(fig, f"arm_{side}", 11.5, kit.ARM_END)                 # under the puffed sleeve
        fig.hand(side, cut=GLOVE_CUT)
        _limb(fig, f"leg_{side}", BOOT_TOP - 1.0, 28.0)                 # under the boots and the dress
        fig.foot(side, heel=1.4)
    _hair(fig)
    _hat(fig)
    _collar(fig)
    _sleeves(fig)
    _dress(fig)
    _bow(fig)
    _boots(fig)


# --------------------------------------------------------------------------- texture

def _lace_edge(u, v, count: int, top: float):
    """(lace band, its pattern, the picot line): a band from `top` to the bottom of a rect with
    a row of small scallops and a row of eyelets in it, a pale picot line along its lower edge."""
    lace = P.band(v, top, 1.01)
    w = (v - top) / (1.0 - top)
    inner = P.scallop(u, w, count * 2, 0.55, 0.12) - P.scallop(u, w, count * 2, 0.62, 0.12)
    eyelets = ((((u * count * 4.0) % 1.0) - 0.5) ** 2 * 4.0 + ((w - 0.35) / 0.07) ** 2) < 1.0
    picot = P.band(v, 0.93, 0.965) * P.stripes(u * count * 6.0, 1, 0.6)
    return lace, np.clip(inner + eyelets, 0.0, 1.0), picot


def _paint_tier(canvas: P.Canvas, rng, rect: str, lobes: int) -> None:
    """A tier: black with soft folds, a navy ribbon, a scalloped crimson lace hem, a picot edge."""
    u, v = canvas.uv(rect)
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.folds(rng, u, v, lobes, depth=0.9, wobble=0.3))
    img = P.mix(img, BLACK_LIGHT, P.band(np.abs(((u * lobes) % 1.0) - 0.25), 0.0, 0.02) * P.band(v, 0.1, HEM_TOP))
    edge = P.scallop(u, v, lobes * 2, HEM_TOP, 0.07)                 # the crimson starts in small scallops
    img = P.mix(img, NAVY, P.band(v, HEM_TOP - 0.07, HEM_TOP - 0.03))
    lace, pattern, picot = _lace_edge(u, v, lobes, HEM_TOP)
    hem = edge * lace
    img = P.mix(img, (205, 205, 205), hem)
    img = P.mix(img, (120, 120, 120), hem * pattern)
    img = P.mix(img, (150, 150, 150), hem * P.band(v, 0.86, 0.93))
    canvas.put(rect, img, spec=0.06)
    canvas.set_team(rect, hem * (1.0 - P.band(v, 0.93, 1.01)))
    canvas.px(rect)[...] = P.mix(P.mix(canvas.px(rect), RED_DARK, P.band(v, 0.93, 1.01)), PICOT, picot)


def _paint_bodice(canvas: P.Canvas) -> None:
    u, v = canvas.uv("torso")                    # black bodice, a crimson stomacher to the collar
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5))
    width = 0.05 + 0.07 * np.clip(v - 0.15, 0.0, 1.0)
    front = P.band(np.abs(u - 0.5), 0.0, width) * P.band(v, 0.16, 1.01)
    img = P.mix(img, BLACK_LIGHT, P.band(np.abs(np.abs(u - 0.5) - width - 0.012), 0.0, 0.01) * P.band(v, 0.16, 1.01))
    img = P.mix(img, (205, 205, 205), front)
    bows = front * (np.hypot((u - 0.5) * 30.0, ((v * 6.0) % 1.0 - 0.5) * 2.2) < 0.55) * P.band(v, 0.3, 1.0)
    img = P.mix(img, NAVY, bows)
    img = P.mix(img, PICOT, P.band(np.abs(u - 0.5), 0.0, 0.11) * P.band(v, 0.0, 0.035))
    canvas.put("torso", img, spec=0.06)
    canvas.set_team("torso", front * (1.0 - bows), keep_shading=False)

    u, v = canvas.uv("extra_a")                  # corset: black boning, the stomacher laced in navy
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5) + P.stripes(u + 0.03, 10, 0.08))
    front = P.band(np.abs(u - 0.5), 0.0, 0.12 - 0.05 * v)
    img = P.mix(img, (205, 205, 205), front)
    lacing = (np.abs(np.abs(((v * 6.0) % 1.0) - 0.5) * 0.16 - np.abs(u - 0.5)) < 0.014) * front
    eyelets = P.band(np.abs(np.abs(u - 0.5) - 0.085 + 0.03 * v), 0.0, 0.012) * P.stripes(v * 6.0 + 0.5, 1, 0.3)
    canvas.put("extra_a", img, spec=0.1)
    canvas.set_team("extra_a", front * (1.0 - lacing))
    img = P.mix(P.mix(canvas.px("extra_a"), NAVY_DARK, lacing), SILVER, eyelets)
    img = P.mix(img, RED_DARK, P.band(v, 0.0, 0.05) + P.band(v, 0.95, 1.0))
    canvas.px("extra_a")[...] = img
    canvas.set_spec("extra_a", eyelets, 0.6)


def _paint_frills(canvas: P.Canvas) -> None:
    u, v = canvas.uv("sleeve")                   # puffed sleeves: black, gathered, a navy slash
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.stripes(u + 0.02, 10, 0.3) * P.band(np.abs(v - 0.5), 0.12, 0.5))
    img = P.mix(img, BLACK_DARK, P.band(np.abs(u - 0.5), 0.36, 0.5))
    img = P.mix(img, NAVY, P.band(np.abs(u - 0.5), 0.0, 0.05) * P.band(np.abs(v - 0.5), 0.0, 0.3))
    img = P.mix(img, BLACK_LIGHT, P.band(np.abs(u - 0.42), 0.0, 0.015) * P.band(np.abs(v - 0.5), 0.0, 0.3))
    canvas.put("sleeve", img, spec=0.08)
    u, v = canvas.uv("extra_b")                  # collar and frills: black lace, a picot edge
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.stripes(u * 3.0, 8, 0.3))
    img = P.mix(img, RED_DARK, P.scallop(u, 1.0 - v, 16, 0.0, 0.0) * P.band(v, 0.0, 0.22))
    img = P.mix(img, PICOT, P.band(v, 0.0, 0.05) * P.stripes(u, 48, 0.6))
    canvas.put("extra_b", img, spec=0.04)


def _paint_hat(canvas: P.Canvas) -> None:
    u, v = canvas.uv("headgear")
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5))
    img = P.mix(img, BLACK_LIGHT, P.band(np.abs(u - 0.38), 0.0, 0.03))
    canvas.put("headgear", img, spec=0.2)
    u, v = canvas.uv("brim")
    canvas.put("brim", P.mix(P.flat(u, BLACK), RED_DARK, P.band(v, 0.0, 0.1)), spec=0.15)


def _paint_limbs(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    glove_top = _v_of("arm", GLOVE_TOP)
    P.paint_bands(canvas, "arm", [(glove_top, 1.0, BLACK)])                   # long opera gloves
    u, v = canvas.uv("arm")
    gloved = P.band(v, glove_top, 1.01)
    canvas.px("arm")[...] = P.mix(P.mix(canvas.px("arm"), BLACK_DARK, gloved * P.band(np.abs(u - 0.5), 0.34, 0.5)),
                                  BLACK_LIGHT, gloved * P.band(np.abs(u - 0.42), 0.0, 0.02))
    glove.paint(canvas, GLOVES)
    P.paint_bands(canvas, "leg", [(0.0, 1.0, (40, 30, 44))])                  # black tights with a sheen
    u, v = canvas.uv("leg")
    tights = P.mix(canvas.px("leg"), (24, 18, 28), P.band(np.abs(u - 0.5), 0.34, 0.5))
    canvas.px("leg")[...] = P.mix(tights, (78, 62, 84), P.band(np.abs(u - 0.44), 0.0, 0.025))
    u, v = canvas.uv("foot")
    shoe = P.mix(P.flat(u, BOOT), BLACK_DARK, P.band(np.abs(u - 0.5), 0.34, 0.5))
    shoe = P.mix(shoe, BLACK_LIGHT, P.band(np.abs(u - 0.5), 0.0, 0.05) * P.band(v, 0.6, 0.9))
    canvas.put("foot", shoe, spec=0.25)


def _paint_boots(canvas: P.Canvas) -> None:
    """The boots on the lower leg rect: black leather, dark red lacing up the front."""
    u, v = canvas.uv("leg")
    top = _v_of("leg", BOOT_TOP)
    P.paint_bands(canvas, "leg", [(top, 1.0, BOOT)])
    boot = P.mix(canvas.px("leg"), BLACK_DARK, P.band(np.abs(u - 0.5), 0.34, 0.5) * P.band(v, top, 1.0))
    lace = P.band(np.abs(np.abs(u - 0.5) - 0.045 * np.abs(((v * 30.0) % 1.0) * 2 - 1)), 0.0, 0.012)
    boot = P.mix(boot, RED, lace * P.band(np.abs(u - 0.5), 0.0, 0.055) * P.band(v, top + 0.02, 0.98))
    canvas.px("leg")[...] = P.mix(boot, BLACK_LIGHT, P.band(np.abs(u - 0.43), 0.0, 0.02) * P.band(v, top, 1.0))


def _paint_face(canvas: P.Canvas) -> None:
    face = P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=(214, 26, 54), iris_dark=(92, 8, 32),
                  iris_light=(255, 126, 146), eye_shape="sharp", eye_size=1.04, pupil="slit", lash=(30, 12, 24),
                  lash_weight=1.5, eyeshadow=(140, 46, 86), brow="raised", brow_colour=HAIR_DARK, mouth="smirk",
                  lip=(150, 28, 58), blush=0.2, blush_colour=(240, 150, 170), marks=("mole_r",))
    P.paint_face(canvas, face)
    _heavy_lids(canvas, face)


def _heavy_lids(canvas: P.Canvas, face: P.Face) -> None:
    """Half-lidded eyes: the upper lid drawn down over the top of each eye along a line that
    rises to the outer corner, the lash line moved down with it (the eye geometry of
    paint.paint_face: eyes 2.1 in either side of the middle, 1.14 by 1.02 in)."""
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    hw, hh = 1.14 * face.eye_size, 1.02 * face.eye_size
    lid_all, lash_all = np.zeros_like(u, bool), np.zeros_like(u, bool)
    for side in (-1.0, 1.0):
        ex = (X - side * 2.1 * face.eye_gap) / hw * side
        ey = Y / hh
        lid = 0.42 + 0.3 * ex
        inside = (np.abs(ex) < 1.0) & (ey < 1.05 + 0.22 * ex)
        lid_all |= inside & (ey > lid)
        lash_all |= (np.abs(ex) < 1.04) & (ey > lid - 0.1 - 0.12 * np.clip(ex, 0.0, 1.0)) & (ey < lid + 0.08)
    img = P.mix(P.mix(canvas.px("face"), SKIN_SHADE, lid_all), face.lash, lash_all)
    canvas.px("face")[...] = img
    canvas.masks("face")[..., 1] *= 1.0 - (lid_all | lash_all)


def _paint_curl(canvas: P.Canvas) -> None:
    """The drill coils: u runs round each turn from its outside: the underside tucked in
    shadow, a glossy band on the upper bulge."""
    u, v = canvas.uv("curl")
    img = P.steps(u, [HAIR, HAIR_DARK, HAIR_DARK, HAIR_DARK, HAIR_DARK, HAIR, HAIR_LIGHT, HAIR])
    canvas.put("curl", img, spec=0.25, body=True)


def paint(canvas: P.Canvas, rng) -> None:
    _paint_limbs(canvas)
    _paint_boots(canvas)
    _paint_face(canvas)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng)
    _paint_curl(canvas)
    _paint_bodice(canvas)
    _paint_frills(canvas)
    for rect, _, lobes, _ in TIERS:
        _paint_tier(canvas, rng, rect, lobes)
    _paint_hat(canvas)
