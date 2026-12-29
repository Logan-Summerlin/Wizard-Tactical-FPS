"""Blood Hexer (Ashen Covenant): a haughty curse-caster from an old noble house, gothic and immaculate: wine-red drill
curls, a small top hat with a rose, a tiered black dress in lace, a great bow and the glowing gem of her cameo."""

import math

import numpy as np

from .. import quat as Q
from . import glove, kit, paint as P
from .rig import Dangle

NAME = "blood_hexer"
TEAM = "covenant"
HOLDS = "hex_wand"

BUILD = kit.Build(bust=1.0, waist=0.92, hips=1.0, head=1.03)

# Her palette: the Covenant's black, navy and dark red; wine hair, porcelain skin, a blood-red gem.
HAIR, HAIR_DARK, HAIR_LIGHT = (142, 26, 62), (84, 10, 42), (240, 112, 146)
SKIN, SKIN_SHADE = (252, 236, 232), (222, 186, 198)
BLACK, BLACK_DARK, BLACK_LIGHT = P.COVENANT.cloth, P.COVENANT.cloth_shade, P.COVENANT.cloth_light
NAVY, NAVY_DARK = P.COVENANT.second, P.COVENANT.second_shade
RED, RED_DARK = P.COVENANT.trim, P.COVENANT.trim_shade
SILVER = (176, 172, 190)
PICOT, PICOT_SHADE = (190, 176, 188), (128, 112, 132)  # the pale lace: thin lines and frills only
GEM = (255, 48, 72)
BOOT = (30, 26, 34)

SWATCHES = {
    "silver": P.Swatch(SILVER, spec=0.7),
    "band": P.Swatch((0, 0, 0), team=True),  # the hat's band, roses, the tops of the gloves: crimson
    "navy": NAVY,
    "navy_dark": NAVY_DARK,
    "gem": P.Swatch(GEM, illum=1.0, spec=0.6),
    "cameo": RED_DARK,
    "plume": BLACK_LIGHT,
    "curl": HAIR,  # the drill coils (painted as hair in paint())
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

# The dress's tiers, top to bottom: rows of (height, half-width, half-depth), the scallops of the hem and how deep
# they hang. Each is SECTORS pieces side by side, so that all share one finely painted rect (_paint_tier).
TIERS = (
    (((43.6, 5.2, 4.0), (40.5, 7.3, 5.8), (37.5, 9.4, 7.6), (34.0, 11.2, 9.3)), 12, 0.9),
    (((37.6, 8.6, 6.9), (35.0, 10.0, 8.2), (32.0, 11.7, 9.8), (28.4, 12.9, 11.1)), 15, 0.9),
    (((32.0, 10.8, 9.1), (28.5, 12.0, 10.2), (24.5, 13.8, 12.0), (21.2, 14.6, 12.7)), 18, 1.0),
)
SECTORS = 3
SWAG_AZ = 40.0                        # the top tier is drawn up at this azimuth on either side, under a bow
BOOT_TOP = 15.2                       # height of the boots' cuffs
GLOVE_TOP = 17.0                      # the gloves' tops (distance from the body axis)
HEM_TOP = 0.50                        # where each tier's crimson hem starts (v of its rect)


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
    """The bell skirt: the pelvis carries it; toward the hem the front follows the thighs by half and the sides and
    the back swing on skirt_l, skirt_r and skirt_b (whose tips stay off the floor, so the hem rests on it when
    she kneels)."""
    def skin(p):
        x, y, z = float(p[0]), float(p[1]), float(p[2]) - 0.1
        share = float(np.clip((37.0 - y) / 12.0, 0.0, 1.0))
        phi = math.degrees(math.atan2(abs(x), z))  # 0 front .. 180 back
        tent = lambda centre: share * max(0.0, 1.0 - abs(phi - centre) / 90.0)
        left = float(np.clip(0.5 + x / 9.0, 0.0, 1.0))
        thigh = 0.85 * tent(0.0)
        w = {"thigh_l": thigh * left, "thigh_r": thigh * (1.0 - left), "skirt_b": tent(180.0),
             "skirt_l" if x > 0.0 else "skirt_r": tent(90.0)}
        w["pelvis"] = max(0.0, 1.0 - sum(w.values()))
        (n0, w0), (n1, w1) = sorted(w.items(), key=lambda kv: -kv[1])[:2]
        return fig.skin(n0, n1, w0 / max(w0 + w1, 1e-9))
    return skin


def _arm_tube(fig: kit.Figure, side: str, ts, offset, rect: str, sides: int, upto: int = 2, cap=None) -> None:
    """A tube around an arm through positions ts (distance from the body axis), `offset(s)` inches off the skin."""
    sgn = 1.0 if side == "l" else -1.0
    rings = []
    for i, t in enumerate(ts):
        s = i / (len(ts) - 1)
        rs, rf, _ = fig.radius(f"arm_{side}", t)
        row = kit.row_at(kit.ARM, t)
        skin = (f"{row[4]}_{side}", f"{row[5]}_{side}", row[6])
        off = offset(s)
        rings.append(fig.ring((sgn * t, kit.SHOULDER_Y, 0.0), rs + off, rf + off, s, skin))
    fig.tube(rings, sides, (sgn, 0.0, 0.0), (0.0, 0.0, 1.0), rect, upto=upto, cap_start=cap)


def _ribbon(fig: kit.Figure, points, across, widths, rect: str, skin, back: str | None = None, fork: float = 0.0,
            upto: int = 2) -> None:
    """A band of cloth along a path. across: the direction of its width; widths: one per point; fork: inches its last
    edge is cut in, like a swallow's tail."""
    across, rows = _unit(across), []
    for k, (p, w) in enumerate(zip(points, widths)):
        cut = _unit(np.subtract(points[-1], points[-2])) * (fork if k == len(points) - 1 else 0.0)
        rows.append((k / (len(points) - 1), [np.asarray(p) + across * w * 0.5 * x - cut * (1.0 - abs(x))
                                            for x in (1.0, 0.0, -1.0)]))
    fig.grid(rows, rect, skin, back_rect=back or rect, upto=upto)


def _bow(fig: kit.Figure, knot, out, up, size: float, rect: str, skin, inside: str, tails: float = 1.0, upto: int = 1,
         gem: str | None = None) -> None:
    """A tied ribbon: two open loops, two short tails and the knot. out: the way it faces; size: the reach of a loop;
    inside: the rect of the ribbon's other side."""
    knot, out = np.asarray(knot, np.float64), _unit(out)
    up = _unit(np.asarray(up, np.float64) - out * float(np.dot(up, out)))
    side = np.cross(up, out)
    n = fig.pick(7 if size > 4.0 else 5, 5, 4)
    for k in (-1.0, 1.0):
        way = _unit(side * k + up * 0.32)
        width = _unit(up - side * k * 0.32) * -k  # the ribbon's right side outward on both loops
        path, widths = [], []
        for t in np.linspace(0.0, 1.0, n):
            path.append(knot + way * size * math.sin(math.pi * t) ** 0.85 + out * 0.34 * size *
                        math.sin(2.0 * math.pi * t))
            widths.append(size * (0.22 + 0.62 * math.sin(math.pi * t) ** 0.6))
        _ribbon(fig, path, width, widths, rect, skin, back=inside, upto=upto)
        if tails > 0.0:
            end = knot + (side * k * 0.55 - up) * size * tails
            _ribbon(fig, [knot, (knot + end) / 2.0 + out * 0.12 * size + side * k * 0.12 * size, end],
                    side + up * 0.45 * k, [0.2 * size, 0.36 * size, 0.46 * size], rect, skin, back=inside,
                    fork=0.22 * size, upto=0)
    fig.gem(knot + out * 0.08 * size, 0.24 * size, gem or inside, skin, axis=out, length=0.8, sides=6, upto=upto)


def _rose(fig: kit.Figure, at, normal, radius: float, skin, upto: int = 1) -> None:
    """A crimson rose: three cups of pointed petals, one inside the other."""
    n = _unit(normal)
    e1 = _unit(np.cross(n, (0.3, 0.9, 0.2)))
    e2 = np.cross(n, e1)
    for k, (size, high, turn) in enumerate(((1.0, 0.18, 0.0), (0.72, 0.42, 0.5), (0.42, 0.62, 0.0))):
        rim = [radius * size * (1.0 if j % 2 else 0.8) for j in range(10)]
        turns = [2.0 * math.pi * (j + turn) / 10 for j in range(10)]
        ways = [math.cos(a) * e1 + math.sin(a) * e2 for a in turns]
        rows = [(0.0, [np.asarray(at) + w * radius * 0.3 * size + n * radius * 0.05 * k for w in ways]),
                (1.0, [np.asarray(at) + w * r + n * radius * high for w, r in zip(ways, rim)])]
        fig.grid(rows, "band", skin, outward=np.asarray(at) - n * 5.0, back_rect="cameo", closed=True,
                 smooth_angle=30.0, upto=upto if k == 0 else 0)
    fig.gem(np.asarray(at) + n * radius * 0.45, radius * 0.26, "cameo", skin, axis=n, length=1.0, sides=5, upto=0)


def _coil_rows(fig: kit.Figure, axis: _Polyline, sgn: float):
    """The rows of a drill ringlet: a fat ribbon of hair wound five times round the axis, its turns overlapping, so
    it reads as a stack of curls."""
    turns = 5.0
    per_turn, ring = fig.pick(7, 8, 9), fig.pick(5, 4, 3)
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
    """A side tail: hair swept up from the temple into a tie with a bow, a drill curl below it, two loose strands."""
    root, mid = fig.pos(f"drill_{side}"), fig.pos(f"drill_{side}2")
    tip = np.asarray(DRILL_TIP[side])
    skin = fig.chain_skin("head", f"drill_{side}", f"drill_{side}2")
    top = root + np.array([sgn * 0.5, -0.9, -0.4])
    axis = _Polyline([top, mid, tip])
    for low, lift, width in ((66.4, 0.7, 2.5), (68.4, 1.0, 2.7), (70.0, 0.9, 2.3)):
        fig.lock([fig.head_point(sgn * 64, low, 0.2), fig.head_point(sgn * 84, (low + 69.4) / 2.0, lift),
                  root + (sgn * 0.2, 0.25 * (low - 68.4), 0.2), root + (sgn * 0.6, -1.0, -0.3)], width, 1.5, "head",
                 sides=5, up=(sgn, 0.3, 0), root=0.8, v=(0.04, 0.36), upto=1 if low > 67 and low < 69 else 0)
    fig.sweep([top, mid, tip], [1.5, 1.0, 0.2], "hair", skin, sides=5, smooth_angle=44.0, upto=0)   # the core
    rows = _coil_rows(fig, axis, sgn)
    fig.grid(rows, "curl", skin, outward=axis.at(axis.length * 0.4), closed=True, smooth_angle=75.0)
    for dx, dz, length in ((1.6, 1.3, 9.0), (-0.4, 1.9, 6.6)):
        fig.lock([root + (sgn * 0.4, -0.4, 0.3), root + (sgn * (1.4 + dx), -0.35 * length, dz),
                  root + (sgn * (2.2 + dx), -0.75 * length, dz * 0.6), root + (sgn * (1.2 + dx), -length, dz * 1.2)],
                 0.9, 0.6, skin, sides=4, up=(sgn, 0, 0), root=0.5, v=(0.2, 0.95), upto=0)
    fig.sweep([root + (sgn * -0.1, 0.45, 0.1), root + (sgn * 0.35, -0.75, -0.2)], 1.3, "band", "head", sides=8,
              cap_start=False, cap_end=False, upto=1)
    _bow(fig, root + (sgn * 1.35, 0.3, 0.5), (sgn, 0.1, 0.45), (0, 1, 0), 2.7, "navy", "head", "navy_dark", tails=1.15,
         gem="silver")


S = kit.Strand
# The fringe falls from a parting over her left eye in long sweeps to either side: an under-layer, broad strands, a few
# thin ones that cross them.
BANGS_BACK = [S(az, tip, sweep=sw, width=3.0, thick=0.7, lift=0.35, v_end=0.62, upto=2) for az, tip, sw in
              ((-58, 65.6, -6), (-36, 67.4, -9), (-14, 68.2, -10), (12, 69.0, 3), (32, 68.0, 9), (56, 65.8, 6))]
BANGS = [S(az, tip, sweep=sw, width=w, thick=0.85, lift=lift, flick=0.12, v_end=0.62, upto=1 if w > 1.5 else 0)
         for az, tip, sw, w, lift in (
             (-62, 62.6, -5, 2.2, 0.8), (-47, 65.2, -13, 2.4, 0.95), (-33, 66.2, -15, 2.6, 1.05),
             (-19, 66.7, -17, 2.7, 1.15), (-6, 67.0, -17, 2.6, 1.25), (6, 67.4, -16, 2.0, 1.35),
             (0, 65.6, -7, 1.3, 1.4), (17, 68.0, 9, 1.9, 1.3), (26, 67.2, 15, 2.6, 1.15), (39, 66.4, 14, 2.6, 1.0),
             (52, 65.2, 11, 2.3, 0.9), (63, 62.8, 5, 2.1, 0.8), (31, 68.2, 21, 1.0, 1.5), (-24, 67.9, -24, 1.0, 1.4))]
# The back hair under the drills: (azimuth, height of the end, width, sideways drift of the end).
BACK = ((118, 57.5, 2.8, 1.0), (136, 53.5, 3.2, 0.9), (155, 55.5, 3.2, -0.6), (172, 51.5, 3.3, 0.7),
        (190, 53.0, 3.3, -0.7), (207, 55.0, 3.2, 0.6), (225, 53.0, 3.2, -0.9), (242, 57.0, 2.8, -1.0))


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.5, hairline=70.8, temple=57.0, ear=74.0, nape=64.0, flare=0.3)
    fig.strands(BANGS_BACK)
    fig.strands(BANGS)
    for side, sgn in fig.sides:  # a lock before each ear that curls in under the jaw, then out over the collar
        path = [fig.head_point(sgn * 68, 70.0, 0.5)] + [np.array([sgn * x, y, z]) for x, y, z in (
            (5.35, 66.6, 1.7), (5.3, 63.6, 1.9), (4.8, 60.8, 3.0), (4.1, 58.6, 4.5), (4.0, 56.6, 5.6))]
        fig.lock(path, 2.3, 1.1, "head", up=(sgn, 0, 0.5), v=(0.04, 0.9))
        fig.lock([p + (sgn * 0.45, 0.0, -0.9) for p in path[:3]] + [np.array([sgn * 5.0, 59.8, 1.2])], 1.7, 0.9, "head",
                 up=(sgn, 0, 0), v=(0.04, 0.7), upto=0)
        _drill(fig, side, sgn)

    def skin(p):
        return "head", "chest", float(np.clip((p[1] - 55.0) / 9.0, 0.0, 1.0))
    for k, (az, end, width, drift) in enumerate(BACK):
        low = fig.head_point(az, 64.0, 1.6)
        fig.lock([fig.head_point(az, 71.6, 0.3), fig.head_point(az, 67.6, 1.0 + 0.3 * (k % 2)), low,
                  low + (drift, 0.55 * (end - 64.0), -0.5), low + (-0.4 * drift, 1.0 * (end - 64.0), -1.3)], width, 1.2,
                 skin, up=(0, 0, -1), v=(0.04, 0.95), upto=1 if k % 2 else 0)


HAT_UP = _unit((0.26, 0.955, 0.13))   # the hat sits tilted to her left
HAT_AT = np.array([1.5, 72.0, 0.4])


def _hat(fig: kit.Figure) -> None:
    """A small top hat with a curled brim and a waisted crown: a crimson band with a silver buckle, a rose and two
    black plumes at its side, two navy ribbons behind."""
    fr = _unit(np.array([0.0, 0.0, 1.0]) - HAT_UP * HAT_UP[2])
    sd = np.cross(HAT_UP, fr)  # toward her left
    crown = ((0.0, 2.95, 2.75), (1.5, 2.72, 2.52), (3.2, 2.66, 2.46), (5.0, 2.95, 2.75), (6.6, 3.4, 3.2))
    fig.sweep([HAT_AT + HAT_UP * h for h, _, _ in crown] + [HAT_AT + HAT_UP * 6.75], [(a, b) for _, a, b in crown] +
              [(3.0, 2.8)], "headgear", "head", sides=10, cap_start=False)
    fig.disc(HAT_AT + HAT_UP * 0.1, 2.7, 5.2, "brim", "head", under="navy_dark", normal=HAT_UP, front=(0, 0, 1),
             wave=lambda az: 1.7 * math.sin(math.radians(az)) ** 2 - 0.35, sides=12)
    buckle = HAT_AT + HAT_UP * 1.15 + fr * 2.72
    for half, rect, out, upto in ((0.85, "silver", 0.0, 1), (0.5, "cameo", 0.08, 0)):
        fig.box(buckle + fr * out, (half, half * 0.95, 0.1), rect, "head", axes=(sd, HAT_UP, fr), upto=upto)
    side = HAT_AT + HAT_UP * 1.9 + sd * 2.7
    _rose(fig, side + fr * 1.0, sd * 0.85 + fr * 0.55 + HAT_UP * 0.1, 1.75, "head")
    for k, (lift, back, width) in enumerate(((7.0, 4.4, 2.6), (4.4, 6.6, 2.3))):
        path = [side - fr * 0.4, side + HAT_UP * lift * 0.5 + sd * 1.2 - fr * back * 0.2,
                side + HAT_UP * lift * 0.92 + sd * 2.0 - fr * back * 0.6,
                side + HAT_UP * lift + sd * 2.2 - fr * back,
                side + HAT_UP * (lift - 1.6) + sd * 2.0 - fr * (back + 1.2)]
        _plume(fig, path, sd, width, upto=1 if k == 0 else 0)
    j, skin = fig.pos("hat_ribbon"), fig.chain_skin("head", "hat_ribbon")
    for dx, path in ((0.5, [(2.5, 70.4, -5.9), (3.3, 67.0, -7.4), (4.2, 62.6, -7.9)]),
                     (-0.5, [(0.7, 70.6, -5.8), (0.2, 67.6, -7.3), (-0.6, 64.4, -7.8)])):
        points = [j + (dx, 0, -0.6)] + [np.asarray(q) for q in path]
        _ribbon(fig, points, (1, 0, 0), [0.9, 1.1, 1.35, 1.6], "navy", skin, back="navy_dark", fork=0.8, upto=1)


def _plume(fig: kit.Figure, path, normal, width: float, upto: int) -> None:
    """A feather: a curved blade with a notched edge on either side of a pale quill."""
    points = kit.spline(path, fig.pick(3, 2, 1))
    rows, n = [], len(points)
    for k, p in enumerate(points):
        t = k / (n - 1)
        tangent = _unit(points[min(k + 1, n - 1)] - points[max(k - 1, 0)])
        edge = _unit(np.cross(tangent, normal)) * width * 0.5 * math.sin(math.pi * min(1.0, 0.08 + t * 0.95)) ** 0.7
        edge *= 1.0 if k % 2 else 0.72
        rows.append((t, [p + edge - tangent * 0.3 * width * (k % 2), p + _unit(normal) * 0.12, p - edge]))
    fig.grid(rows, "plume", "head", back_rect="plume", smooth_angle=30.0, upto=upto)
    with fig.no_outline():
        fig.sweep([p + _unit(normal) * 0.1 for p in path], [0.12, 0.1, 0.08, 0.05, 0.0], "silver", "head", sides=4,
                  smooth_angle=44.0, upto=0)


def _collar(fig: kit.Figure) -> None:
    """A high black collar edged in lace (low at the front, under the chin), a jabot of three lace falls and a cameo
    with a glowing gem at the throat."""
    n = fig.pick(12, 8, 6)
    rows = []
    for k, (y_front, y_back, r, off) in enumerate(((59.0, 59.0, 2.5, 0.0), (61.0, 62.2, 1.95, 0.0),
                                                  (61.9, 64.8, 2.2, 0.7))):
        pts = []
        for i in range(n):
            a = 2.0 * math.pi * i / n
            back = (1.0 - math.cos(a)) / 2.0
            y = y_front + (y_back - y_front) * back
            rr = r + off * back
            pts.append((rr * math.sin(a), y, 0.2 + rr * math.cos(a)))
        rows.append((0.48 * (1.0 - k / 2.0), pts))  # v = 0 at the top edge, as at a frill's rim
    sk = lambda p: ("neck", "chest", 0.5 if p[1] < 60.0 else 1.0)
    fig.grid(rows, "extra_b", sk, outward=(0.0, 61.0, 0.2), closed=True)
    for y, wide, long in ((55.9, 2.7, 2.7), (57.1, 2.3, 2.3), (58.2, 1.8, 1.9)):  # the jabot, from below
        top, low = fig.torso_point(0.0, y, 0.75), fig.torso_point(0.0, y - long, 1.35)
        fall = [(v, [at + (x * w, -0.35 * drop * (1.0 - x * x), 0.22 * z * drop) for x, z in
                     zip(np.linspace(-1.0, 1.0, 9), (-1.0, 0.6, -0.6, 1.0, -0.4, 1.0, -0.6, 0.6, -1.0))])
                for v, at, w, drop in ((0.98, top, 0.5, 0.2), (0.75, (top + low) / 2.0, 0.42 * wide, 0.7),
                                       (0.52, low, 0.56 * wide, 1.0))]
        fig.grid(fall, "extra_b", "chest", outward=(0.0, y, 0.0), back_rect="extra_b", smooth_angle=30.0,
                 upto=1 if long > 2.5 else 0)
    at, tilt = fig.torso_point(0.0, 58.6, 0.95), dict(normal=(0, 0.2, 1), front=(0, 1, 0), squash=0.78, sides=8)
    fig.disc(at, 0.0, 1.15, "silver", "chest", upto=1, **tilt)
    fig.disc(at + (0.0, 0.03, 0.1), 0.0, 0.92, "cameo", "chest", upto=0, **tilt)
    with fig.no_outline():
        fig.gem(at + (0.0, 0.05, 0.24), 0.46, "gem", "chest", axis=(0, 1, 0), length=1.4, upto=2)


def _frill(fig: kit.Figure, part: str, reach, off, skin, n: int, v=(0.98, 0.52), wave: float = 0.35,
           upto: int = 1) -> None:
    """A pleated frill round a limb, from reach[0] to its edge at reach[1], off[0] .. off[1] inches off the skin.
    v: pale lace by default; (0.48, 0.0) is black."""
    sgn, n = (1.0 if part.endswith("_l") else -1.0), fig.pick(n, n // 2, 6)
    rows = []
    for t in (0.0, 1.0):
        at = reach[0] + (reach[1] - reach[0]) * t
        across, deep, z = fig.radius(part, at)
        ring = []
        for k in range(n):
            a = 2.0 * math.pi * (k + 0.5) / n
            out = off[0] + (off[1] - off[0]) * t + (wave * t if k % 2 else 0.0)
            x, w = (across + out) * math.sin(a), z + (deep + out) * math.cos(a)
            ring.append((sgn * at, kit.SHOULDER_Y + x, w) if part.startswith("arm") else (sgn * kit.HIP_X + x, at, w))
        rows.append((v[0] + (v[1] - v[0]) * t, ring))
    middle = sum(reach) / 2.0
    centre = (sgn * middle, kit.SHOULDER_Y, 0.0) if part.startswith("arm") else (sgn * kit.HIP_X, middle, 0.0)
    fig.grid(rows, "extra_b", skin, outward=centre, back_rect="extra_b", closed=True, smooth_angle=30.0, upto=upto)


def _sleeves(fig: kit.Figure) -> None:
    """Short puffed sleeves with slashes, two frills at their ends; the opera gloves' tops with a frill and a bow."""
    puff = lambda s: 0.3 + 1.65 * math.sin(math.pi * s) ** 0.6
    for side, sgn in fig.sides:
        _arm_tube(fig, side, (5.0, 6.6, 8.3, 10.0, 11.6, 13.0), puff, "sleeve", 14, cap="navy_dark")
        upper = f"upper_arm_{side}"
        _frill(fig, f"arm_{side}", (12.9, 14.6), (0.2, 1.35), upper, 22)
        _frill(fig, f"arm_{side}", (12.7, 13.7), (0.4, 1.5), upper, 22, v=(0.48, 0.0), upto=0)
        fig.shell(f"arm_{side}", GLOVE_TOP + 0.4, GLOVE_TOP + 1.4, "band", offset=0.22, sides=10, upto=0)
        _frill(fig, f"arm_{side}", (GLOVE_TOP + 0.5, GLOVE_TOP - 0.7), (0.2, 0.55), upper, 18, wave=0.2, upto=0)


def _tier(fig: kit.Figure, rows, lobes: int, depth: float, swag: float = 0.0) -> None:
    """One flared tier of the dress: rows of (height, half-width, half-depth); a ruffled surface whose hem hangs in
    `lobes` scallops `depth` deep. swag: inches the hem is drawn up at SWAG_AZ on either side."""
    n = fig.pick(lobes * 4, lobes, 12)
    rows = [tuple(r) for r in kit.spline(rows, 2)] if fig.lod == 0 else rows
    fit = 1.0 / math.cos(math.pi / n)  # around the circle, not inside it: tiers stay nested
    skin = _bell_skin(fig)
    y_top, y_hem = rows[0][0], rows[-1][0]
    middle = (0.0, (y_top + y_hem) / 2.0, 0.0)
    for sector in range(SECTORS):
        grid = []
        for y, rs, rf in rows:
            s = (y_top - y) / (y_top - y_hem)
            pts = []
            for i in range(n // SECTORS * sector, n // SECTORS * (sector + 1) + 1):
                a = -math.pi + 2.0 * math.pi * i / n
                lobe = math.sin(math.pi * ((i * lobes / n) % 1.0))  # 0 between two scallops
                lift = swag * s * s * math.exp(-((abs(math.degrees(a)) - SWAG_AZ) / 15.0) ** 2)
                wob = (1.0 + 0.05 * s * (lobe - 0.5) + 0.025 * lift) * fit
                pts.append((rs * wob * math.sin(a), y + lift - depth * s ** 3 * lobe, 0.1 + rf * wob * math.cos(a)))
            grid.append((s, pts))
        fig.grid(grid, "skirt", skin, outward=middle, smooth_angle=44.0)


def _dress(fig: kit.Figure) -> None:
    """The corset and three tiers of skirt; the top one is drawn up under a bow on either side."""
    fig.shell("torso", 41.0, 50.8, "extra_a", offset=0.3, sides=14)
    for y, size in ((51.3, 1.9), (48.7, 1.7), (46.3, 1.5)):  # a ladder of bows down the stomacher
        _bow(fig, fig.torso_point(0.0, y, 0.6), (0, 0, 1), (0, 1, 0), size, "navy", fig.chain_skin("spine", "chest"),
             "navy_dark", tails=0.75, upto=0, gem="silver")
    for k, (rows, lobes, depth) in reversed(list(enumerate(TIERS))):
        _tier(fig, rows, lobes, depth, swag=2.6 if k == 0 else 0.0)
    skin = _bell_skin(fig)
    for sgn in (1.0, -1.0):
        a = math.radians(sgn * SWAG_AZ)
        out = np.array([math.sin(a), 0.25, math.cos(a)])
        _bow(fig, (12.0 * math.sin(a), 36.4, 0.1 + 10.2 * math.cos(a)), out, (0, 1, 0), 2.3, "navy", skin, "navy_dark",
             tails=1.5, gem="gem")
    _, rs, rf = TIERS[-1][0][-1]
    n = fig.pick(30, 16, 8)
    turns = [2.0 * math.pi * k / n for k in range(n)][::-1]
    lining = [(v, [(rs * share * math.sin(a), y, 0.1 + rf * share * math.cos(a)) for a in turns])
              for v, y, share in ((0.0, 27.0, 0.84), (1.0, 21.0, 0.98))]
    with fig.no_outline():
        fig.grid(lining, "navy_dark", skin, closed=True, smooth_angle=44.0)


def _great_bow(fig: kit.Figure) -> None:
    """The very large crimson bow at the back of the waist: two pairs of loops and two long swinging tails."""
    sk, knot = ("spine", "pelvis", 0.7), np.array([0.0, 44.4, -6.9])
    _bow(fig, knot + (0.0, -0.3, 0.3), (0, 0.0, -1), (0, -1, 0), 7.2, "extra_c", sk, "band", tails=0.0, upto=1)
    _bow(fig, knot, (0, 0.1, -1), (0, 1, 0), 9.6, "extra_c", sk, "band", tails=0.0, upto=2, gem="navy")
    fig.gem(knot + (0.0, 0.25, -2.35), 0.85, "gem", sk, axis=(0, 1, 0), length=1.3, upto=0)
    for side, sgn in fig.sides:
        skin = fig.chain_skin("spine", f"tail_{side}", f"tail_{side}2")
        j, j2, tip = fig.pos(f"tail_{side}"), fig.pos(f"tail_{side}2"), np.asarray(TAIL_TIP[side])
        path = [j, (j + j2) / 2 + (0, 0, -0.6), j2, (j2 + tip) / 2 + (0, 0, -0.5), tip + (sgn * 0.4, -1.4, 0)]
        _ribbon(fig, path, (1.0, sgn * 0.12, 0.0), [1.6, 3.2, 3.9, 4.5, 5.0], "extra_c", skin, back="band", fork=2.2)


def _boots(fig: kit.Figure) -> None:
    """Laced heeled boots to the calf with a lace frill round their tops and a bow on the instep."""
    for side, sgn in fig.sides:
        leg, shin = f"leg_{side}", f"shin_{side}"
        fig.shell(leg, 3.6, BOOT_TOP, "cloak", offset=lambda s: 0.35 + 0.15 * (1.0 - s), sides=14)
        _frill(fig, leg, (BOOT_TOP - 0.6, BOOT_TOP + 1.3), (0.4, 1.1), shin, 20)
        fig.shell(leg, BOOT_TOP - 1.0, BOOT_TOP - 0.2, "band", offset=0.62, sides=10, upto=1)
        across, deep, z = fig.radius(leg, BOOT_TOP - 0.6)
        knot = (sgn * (kit.HIP_X + 0.4), BOOT_TOP - 0.6, z + deep + 0.75)
        _bow(fig, knot, (sgn * 0.2, 0, 1), (0, 1, 0), 1.5, "band", shin, "cameo", tails=1.0, upto=0, gem="silver")


def _v_of(part: str, at: float) -> float:
    """Where a position of a limb lies in its rect: as the kit's whole bare limb maps it."""
    table = kit.ARM if part.startswith("arm") else kit.LEG
    return (at - table[0][0]) / (table[-1][0] - table[0][0])


def _limb(fig: kit.Figure, part: str, lo: float, hi: float) -> None:
    """Part of a bare limb, mapped into its rect where the whole limb would put it."""
    kind = "arm" if part.startswith("arm") else "leg"
    v = sorted((_v_of(part, lo), _v_of(part, hi)))
    fig.shell(part, lo, hi, kind, sides=(12, 7, 4), cap_hi="skin", v=tuple(v))


def build(fig: kit.Figure) -> None:
    fig.shell("torso", 50.0, 60.4, "torso", sides=(24, 13, 6), cap_lo="skin", cap_hi="skin")  # below it, only the dress
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        _limb(fig, f"arm_{side}", 11.5, kit.ARM_END)  # under the puffed sleeve
        fig.hand(side, cut=GLOVE_CUT)
        _limb(fig, f"leg_{side}", BOOT_TOP - 1.0, 28.0)  # under the boots and the dress
        fig.foot(side, heel=1.5)
    _hair(fig)
    _hat(fig)
    _collar(fig)
    _sleeves(fig)
    _dress(fig)
    _great_bow(fig)
    _boots(fig)


FIELD, FIELD_SHADE = (205, 205, 205), (150, 150, 150)  # crimson silk and its folds, before the team colour


def _trim(canvas: P.Canvas, name: str, mask, colour) -> None:
    """Something laid over a rect in its own colour, also where the rect is the team's cloth."""
    canvas.px(name)[...] = P.mix(canvas.px(name), colour, mask)
    canvas.masks(name)[..., 2] *= 1.0 - np.asarray(mask, np.float32)


def _lace(u, t, count: int):
    """A strip of lace from its seam (t = 0) to its edge (t = 1) in `count` scallops: (thread, cloth) masks."""
    x = (u * count) % 1.0 - 0.5
    edge = 0.62 + 0.36 * np.sqrt(np.clip(1.0 - (2.0 * x) ** 2, 0.0, 1.0))
    inside = P.edge(edge - t, 0.0, 0.02) * (t > 0.0)
    eye = np.hypot(x / 0.17, (t - 0.62) / 0.13)
    small = np.hypot((np.abs(x) - 0.5) / 0.13, (t - 0.36) / 0.09)
    holes = np.maximum(P.edge(1.0 - eye, 0.0, 0.12), P.edge(1.0 - small, 0.0, 0.12))
    net = P.line((u * count * 4.0) % 1.0, 0.5, 0.24, 0.08) * P.band(t, 0.1, 0.24)
    return inside * (1.0 - np.maximum(holes, net)), inside


def _paint_tier(canvas: P.Canvas, rng) -> None:
    """A piece of the dress's tiers: black with soft folds, a navy ribbon between silver lines, crimson with black
    scrolls, a pale lace edge."""
    u, v = canvas.uv("skirt")
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.folds(rng, u, v / HEM_TOP, 10, depth=0.95) * (v < HEM_TOP))
    img = P.mix(img, BLACK_LIGHT, P.line((u * 5.0) % 1.0, 0.27, 0.014, 0.008) * P.band(v, 0.08, 0.38))
    count = 12
    x = np.abs((u * count) % 1.0 - 0.5)
    crimson = P.edge(v, HEM_TOP + 0.045 * np.sqrt(np.clip(1.0 - 4.0 * x * x, 0.0, 1.0)), 0.004)
    canvas.put("skirt", P.mix(img, FIELD, crimson), spec=0.06)
    canvas.set_team("skirt", crimson)
    folds = P.folds(rng, u, (v - HEM_TOP) / (0.9 - HEM_TOP), 12, depth=0.8)
    canvas.px("skirt")[...] = P.mix(canvas.px("skirt"), FIELD_SHADE, crimson * folds)
    _trim(canvas, "skirt", P.line(v, HEM_TOP - 0.075, 0.026, 0.004), NAVY)
    _trim(canvas, "skirt", np.maximum(P.line(v, HEM_TOP - 0.108, 0.005), P.line(v, HEM_TOP - 0.042, 0.005)),
          SILVER)
    y = (v - 0.695) / 0.075  # a scroll of black thread: a wave with a leaf in each bow
    wave = P.line(y, 0.62 * np.sin(2.0 * math.pi * 6.0 * u), 0.11, 0.06)
    leaf = np.hypot((x - 0.25) / 0.13, (y - 0.62 * np.sign(np.sin(2.0 * math.pi * 6.0 * u)) * -0.45) / 0.36)
    _trim(canvas, "skirt", np.maximum(wave, P.edge(1.0 - leaf, 0.0, 0.1)) * P.band(y, -1.1, 1.1), RED_DARK)
    t = (v - 0.835) / 0.165
    thread, cloth = _lace(u, t, count)
    _trim(canvas, "skirt", P.edge(t, 0.0, 0.02), BLACK_DARK)
    _trim(canvas, "skirt", cloth, PICOT_SHADE)
    _trim(canvas, "skirt", np.maximum(thread, P.line(t, 0.0, 0.05, 0.02)), PICOT)


def _paint_bodice(canvas: P.Canvas) -> None:
    """The bodice over the corset: black silk, a crimson stomacher between silver lines, a yoke of dark lace."""
    for name, wide, narrow in (("torso", 0.115, 0.05), ("extra_a", 0.115, 0.075)):
        u, v = canvas.uv(name)
        x = np.abs(u - 0.5)
        half = narrow + (wide - narrow) * (v if name == "torso" else 1.0 - v)
        img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.edge(x, 0.34, 0.004))
        seams = (0.2, 0.27, 0.42) if name == "torso" else (0.17, 0.22, 0.27, 0.32, 0.38, 0.44)
        for at in seams:
            img = P.mix(P.mix(img, BLACK_DARK, P.line(x, at, 0.004)), BLACK_LIGHT, P.line(x, at + 0.009, 0.002, 0.002))
        front = P.edge(half - x, 0.0, 0.003)
        img = P.mix(img, FIELD, front)
        img = P.mix(img, FIELD_SHADE, front * np.maximum(P.edge(x, half - 0.022, 0.004), P.line(x, 0.03, 0.002, 0.002)))
        canvas.put(name, img, spec=0.08)
        canvas.set_team(name, front)
        _trim(canvas, name, P.line(x, half + 0.012, 0.012), BLACK_DARK)
        _trim(canvas, name, np.maximum(P.line(x, half + 0.003, 0.004, 0.002), P.line(x, half + 0.024, 0.003, 0.002)),
              SILVER)
    u, v = canvas.uv("torso")
    yoke = P.edge(0.15 - v, 0.0, 0.003)
    _trim(canvas, "torso", yoke, NAVY_DARK)
    net = np.maximum(*(P.line((u * 40.0 + way * v * 12.0) % 1.0, 0.5, 0.12, 0.08) for way in (-1.0, 1.0)))
    _trim(canvas, "torso", yoke * net, BLACK_LIGHT)
    _trim(canvas, "torso", P.line(v, 0.155, 0.010), PICOT)
    v = canvas.uv("extra_a")[1]
    for at in (0.03, 0.965):
        _trim(canvas, "extra_a", P.line(v, at, 0.032, 0.004), RED_DARK)
        _trim(canvas, "extra_a", P.line(v, at + (0.036 if at < 0.5 else -0.036), 0.007), SILVER)


def _paint_frills(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("sleeve")  # puffed sleeves: black, gathered at both ends, slashed over crimson
    x = np.abs(((u * 6.0) % 1.0) - 0.5)
    ends = np.abs(v - 0.5) * 2.0
    gathers = P.line((u * 24.0) % 1.0, 0.5, 0.34 * np.clip(ends - 0.45, 0.0, 1.0), 0.05)
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, np.maximum(gathers, P.edge(np.abs(u - 0.5), 0.4, 0.004)))
    slash = 0.13 * np.sin(math.pi * np.clip((v - 0.16) / 0.68, 0.0, 1.0))
    img = P.mix(img, SILVER, P.edge(slash + 0.025 - x, 0.0, 0.01) * P.band(v, 0.17, 0.83))
    canvas.put("sleeve", P.mix(img, FIELD, P.edge(slash - x, 0.0, 0.01) * P.band(v, 0.18, 0.82)), spec=0.08)
    canvas.set_team("sleeve", P.edge(slash - x, 0.0, 0.01) * P.band(v, 0.18, 0.82))
    _trim(canvas, "sleeve", P.line(v, 0.95, 0.05, 0.004), NAVY)
    _trim(canvas, "sleeve", P.line(v, 0.895, 0.008), SILVER)
    u, v = canvas.uv("extra_b")  # frills, their edges at the top: black silk above, pale lace below
    black = P.mix(P.flat(u, BLACK), BLACK_DARK, P.line((u * 24.0) % 1.0, 0.5, 0.2, 0.06))
    black = P.mix(P.mix(black, RED, P.line(v, 0.075, 0.032, 0.004)), PICOT, P.line(v, 0.018, 0.02, 0.004))
    thread, cloth = _lace(u, 1.0 - (v - 0.5) / 0.5, 24)
    pale = P.mix(P.mix(P.flat(u, BLACK_DARK), PICOT_SHADE, cloth), PICOT, thread)
    canvas.put("extra_b", P.mix(black, pale, P.edge(v, 0.5, 0.001)), spec=0.04)


def _paint_ribbon(canvas: P.Canvas) -> None:
    """The great bow: crimson silk, creased toward both ends of the rect, a black and a pale line along its edges."""
    u, v = canvas.uv("extra_c")
    x, near = np.abs(u - 0.5), np.minimum(v, 1.0 - v)
    creases = np.zeros_like(u)
    for at, reach in ((0.08, 0.3), (0.17, 0.2), (0.27, 0.34), (0.36, 0.22)):
        for sgn in (-1.0, 1.0):
            half = 0.022 * np.clip(1.0 - near / reach, 0.0, 1.0)
            creases = np.maximum(creases, P.line(u, 0.5 + sgn * at, half, 0.004) * (near < reach))
    canvas.put("extra_c", P.mix(P.flat(u, FIELD), FIELD_SHADE, creases), spec=0.1)
    canvas.set_team("extra_c", np.ones_like(u))
    _trim(canvas, "extra_c", P.line(x, 0.425, 0.022, 0.004), BLACK_DARK)
    _trim(canvas, "extra_c", np.maximum(P.line(x, 0.455, 0.008), P.line(x, 0.395, 0.006)), SILVER)


def _paint_hat(canvas: P.Canvas) -> None:
    u, v = canvas.uv("headgear")  # the crown: silk with a sharp gleam, a crimson ribbon at the bottom
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.edge(np.abs(u - 0.5), 0.3, 0.004))
    img = P.mix(img, BLACK_LIGHT, np.maximum(P.line(u, 0.37, 0.03, 0.004), P.line(u, 0.42, 0.006)))
    ribbon = P.edge(0.36 - v, 0.0, 0.003)
    canvas.put("headgear", P.mix(img, FIELD, ribbon), spec=0.2)
    canvas.set_team("headgear", ribbon)
    canvas.px("headgear")[...] = P.mix(canvas.px("headgear"), FIELD_SHADE, ribbon * P.line(v, 0.12, 0.02, 0.004))
    _trim(canvas, "headgear", P.line(v, 0.355, 0.016, 0.004), SILVER)
    _trim(canvas, "headgear", P.line(v, 0.97, 0.03, 0.004), NAVY)
    u, v = canvas.uv("brim")
    brim = P.mix(P.flat(u, BLACK), BLACK_LIGHT, P.line(v, 0.45, 0.05, 0.01) * P.line((u * 2.0) % 1.0, 0.3, 0.2, 0.02))
    brim = P.mix(P.mix(brim, RED_DARK, P.edge(0.16 - v, 0.0, 0.004)), SILVER, P.line(v, 0.19, 0.02, 0.004))
    canvas.put("brim", brim, spec=0.15)


def _paint_limbs(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    u, v = canvas.uv("arm")  # long opera gloves with a sewn line
    gloved, x = P.edge(v, _v_of("arm", GLOVE_TOP), 0.002), np.abs(u - 0.5)
    silk = P.mix(P.flat(u, BLACK), BLACK_DARK, P.edge(x, 0.34, 0.004))
    silk = P.mix(silk, BLACK_LIGHT, np.maximum(P.line(u, 0.42, 0.018, 0.006), P.line(u, 0.56, 0.005)))
    canvas.px("arm")[...] = P.mix(canvas.px("arm"), silk, gloved)
    canvas.set_body("arm", 1.0 - gloved)
    glove.paint(canvas, GLOVES)
    u, v = canvas.uv("leg")  # black tights: a sheen on the shin, a clock of crimson lozenges up the outside
    x = np.abs(u - 0.5)
    tights = P.mix(P.flat(u, (44, 34, 50)), (26, 20, 32), P.edge(x, 0.34, 0.004))
    tights = P.mix(tights, (84, 68, 92), P.line(u, 0.44, 0.02, 0.006))
    clock = 1.0 - np.abs(x - 0.25) / 0.045 - np.abs((v * 26.0) % 1.0 - 0.5) / 0.42
    canvas.put("leg", P.mix(tights, RED_DARK, P.edge(clock, 0.0, 0.08)))


def _paint_boots(canvas: P.Canvas) -> None:
    """The boots: black leather laced up the front over a dark tongue, buttons and a scalloped seam beside it."""
    u, v = canvas.uv("cloak")
    x = np.abs(u - 0.5)
    boot = P.mix(P.flat(u, BOOT), BLACK_DARK, P.edge(x, 0.35, 0.004))
    boot = P.mix(boot, (56, 48, 62), P.line(u, 0.36, 0.014, 0.004))
    boot = P.mix(boot, NAVY_DARK, P.edge(0.06 - x, 0.0, 0.003))
    wave = 0.125 + 0.016 * np.abs(np.sin(v * math.pi * 9.0))
    boot = P.mix(boot, (72, 62, 78), P.line(x, wave, 0.004))
    cord = P.line(x, 0.055 * np.abs(((v * 7.0) % 1.0) * 2.0 - 1.0), 0.009) * P.band(v, 0.02, 0.99)
    boot = P.mix(boot, RED, cord)
    eyelets = P.edge(1.0 - np.hypot((x - 0.068) / 0.012, ((v * 14.0) % 1.0 - 0.5) / 0.2), 0.0, 0.1)
    buttons = P.edge(1.0 - np.hypot((x - 0.105) / 0.013, ((v * 9.0) % 1.0 - 0.5) / 0.14), 0.0, 0.1)
    canvas.put("cloak", P.mix(boot, SILVER, np.maximum(eyelets, buttons)), spec=0.2)
    u, v = canvas.uv("foot")
    x = np.abs(u - 0.5)
    shoe = P.mix(P.flat(u, BOOT), BLACK_DARK, P.edge(x, 0.34, 0.004))
    cap = 0.62 + 0.4 * x * x + 0.012 * np.abs(np.sin(u * math.pi * 14.0))
    shoe = P.mix(shoe, (44, 38, 50), P.edge(v, cap, 0.004) * P.edge(0.34 - x, 0.0, 0.004))
    shoe = P.mix(P.mix(shoe, (72, 62, 78), P.line(v, cap, 0.007)), (110, 100, 122), P.line(u, 0.43, 0.02, 0.006) *
                 P.band(v, 0.74, 0.9))
    canvas.put("foot", shoe, spec=0.25)


def _paint_face(canvas: P.Canvas) -> None:
    face = P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=(226, 30, 62), iris_dark=(98, 8, 40),
                  iris_light=(255, 142, 156), eye_shape="sharp", eye_size=1.06, pupil="slit", lash=(34, 12, 28),
                  lash_weight=1.4, eyeshadow=(150, 48, 92), brow="stern", brow_colour=HAIR_DARK, mouth="smirk",
                  lip=(204, 52, 84), blush=0.3, blush_colour=(244, 150, 172), marks=("mole_r",))
    P.paint_face(canvas, face)
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    img = canvas.px("face")
    for sgn in (-1.0, 1.0):
        img[...] = _haughty_lid(img, X, Y, sgn, face)
    img[...] = P.mix(img, SKIN, P.edge(1.0 - np.hypot(X / 0.8, (Y + 2.45) / 0.34), 0.0, 0.05))  # over the kit's mouth
    line = [(-0.46, -2.46), (-0.2, -2.53), (0.04, -2.52), (0.3, -2.46), (0.56, -2.32)]
    upper = P.stroke(X, Y, [(x, y + 0.045) for x, y in line], [0.02, 0.13, 0.08, 0.13, 0.02])
    lower = P.stroke(X, Y, [(-0.26, -2.6), (0.04, -2.65), (0.32, -2.56)], [0.03, 0.17, 0.03])
    img[...] = P.mix(img, face.lip, np.maximum(upper, lower))
    img[...] = P.mix(img, (250, 150, 160), P.stroke(X, Y, [(-0.04, -2.64), (0.1, -2.64)], [0.05, 0.04]))
    img[...] = P.mix(img, (92, 10, 38), P.stroke(X, Y, line, [0.02, 0.05, 0.05, 0.055, 0.03]))


def _haughty_lid(img, X, Y, sgn: float, face: P.Face):
    """An eyelid let down over the top of the kit's eye along a line that rises to the outer corner: she looks down at
    whoever she looks at. Its lash, its crease and a new glint under it."""
    ex, ey = (X - sgn * 2.12) / (1.2 * face.eye_size) * sgn, Y / (1.16 * face.eye_size)

    def lid(a):
        return 0.36 + 0.20 * a - 0.10 * a * a
    over = P.edge(ey, lid(ex), 0.015) * P.edge(1.3 + 0.2 * ex - ey, 0.0, 0.03) * P.edge(1.04 - np.abs(ex), 0.0, 0.02)
    img = P.mix(img, SKIN, over)
    img = P.mix(img, face.eyeshadow, 0.55 * over * np.clip(1.0 - (ey - lid(ex)) / 0.7, 0.0, 1.0))

    def at(a: float, up: float = 0.0) -> tuple:
        return sgn * (2.12 + 1.2 * face.eye_size * a), 1.16 * face.eye_size * (lid(a) + up)
    lash = P.stroke(X, Y, [at(a, 0.05) for a in (-1.02, -0.6, -0.1, 0.4, 0.8, 1.06)] + [at(1.42, 0.22)],
                    [0.05, 0.15, 0.22, 0.28, 0.34, 0.28, 0.02])
    img = P.mix(img, face.lash, lash)
    crease = P.stroke(X, Y, [at(a, 0.44 - 0.1 * abs(a)) for a in (-0.7, -0.2, 0.3, 0.9)], [0.02, 0.055, 0.06, 0.02])
    img = P.mix(img, (150, 70, 104), crease)
    glint = P.edge(1.0 - np.hypot((X - sgn * 2.12 + 0.3) / 0.19, (Y - 0.10) / 0.17), 0.0, 0.12)
    return P.mix(img, (255, 255, 255), glint)


def _paint_curl(canvas: P.Canvas) -> None:
    """The drill coils: u runs round each turn from its outside, v along all five turns. A broad gleam down one side,
    a thin one beside it, pen lines in the grooves."""
    u, v = canvas.uv("curl")
    x = np.abs((u + 0.5) % 1.0 - 0.5)  # 0 on the outside of a turn, 0.5 against the core
    img = P.mix(P.flat(u, HAIR), HAIR_DARK, P.edge(x, 0.2, 0.02))
    img = P.mix(img, P.shade(HAIR_DARK, 0.7), P.edge(x, 0.34, 0.02))
    facing = P.edge(np.sin(2.0 * math.pi * 5.0 * v - 0.6), 0.1, 0.1)
    img = P.mix(img, HAIR_LIGHT, P.line(u, 0.9, 0.055, 0.02) * facing)
    canvas.put("curl", img, spec=0.1, body=True)


def paint(canvas: P.Canvas, rng) -> None:
    _paint_limbs(canvas)
    _paint_boots(canvas)
    _paint_face(canvas)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng)
    _paint_curl(canvas)
    _paint_bodice(canvas)
    _paint_frills(canvas, rng)
    _paint_tier(canvas, rng)
    _paint_ribbon(canvas)
    _paint_hat(canvas)
