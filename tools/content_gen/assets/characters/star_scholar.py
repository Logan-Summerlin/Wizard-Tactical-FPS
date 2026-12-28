"""Star Scholar (Lantern Wardens): a bookish, absent-minded astrologer; a white academic gown with gold constellation
embroidery and the night sky for a lining, sky-blue cap, mantle and sash."""

import itertools
import math

import numpy as np

from .. import quat as Q
from . import glove, kit, paint as P
from .rig import Dangle

NAME = "star_scholar"
TEAM = "wardens"
FOCUS = "tome"

BUILD = kit.Build(bust=0.95, waist=0.95, hips=1.0, shoulders=0.97, head=1.05)

HAIR, HAIR_DARK, HAIR_LIGHT = (222, 204, 246), (170, 146, 216), (252, 246, 255)
HAIR_ENDS = ((206, 184, 246), (170, 178, 248))  # the bob and the braid run out in dusk blue
SKIN, SKIN_SHADE = (255, 232, 214), (238, 192, 182)
CLOTH, CLOTH_SHADE, CLOTH_LIGHT = P.WARDENS.cloth, P.WARDENS.cloth_shade, P.WARDENS.cloth_light
GOLD, GOLD_DARK = P.WARDENS.trim, P.WARDENS.trim_shade
TEAM_LIGHT, TEAM_DARK = (232, 232, 232), (186, 186, 196)  # under the team mask: the game tints them sky blue
NIGHT, NIGHT_DEEP = (96, 122, 208), (72, 92, 178)
LEATHER, LEATHER_DARK = (222, 182, 132), (168, 118, 82)
SHOE, SHOE_DARK = (120, 138, 206), (84, 96, 164)
STARLIGHT = (255, 244, 196)
IRIS, IRIS_DARK, IRIS_LIGHT = (92, 116, 226), (48, 46, 138), (190, 220, 255)

SWATCHES = {
    "gold": P.Swatch(GOLD, spec=0.7),
    "brass": P.Swatch(GOLD_DARK, spec=0.7),
    "charm": P.Swatch(STARLIGHT, spec=0.6, illum=0.7),
    "glint": P.Swatch((255, 255, 255), illum=1.0),
    "sash": P.Swatch((0, 0, 0), team=True),
    "night": NIGHT_DEEP,
    "cloth": CLOTH,
    "leather": LEATHER,
    "strap": LEATHER_DARK,
    "chart": (246, 236, 208),
    "lens": P.Swatch((210, 236, 255), spec=0.8, illum=0.3),
    "pencil": (250, 204, 72),
    "eraser": (246, 150, 160),
    "graphite": (70, 64, 80),
}
# Periwinkle gloves for handling old charts: a gold rim, starlight stitches, a star stone on the back.
GLOVES = glove.Look((142, 160, 214), (102, 120, 184), (190, 204, 240), trim=GOLD, plate=GOLD, gem=STARLIGHT,
                    seam=STARLIGHT)
GLOVE_CUT = glove.Cut(top=26.4, flare=0.45)

# The cap is worn askew: every point of it goes through _cap_point. Its board has a corner to the front.
CAP_PIVOT = np.array([0.0, 71.0, 0.0])
CAP_ROT = Q.to_matrix(Q.chain(Q.rz(6.0), Q.rx(-7.0)))
BOARD_Y, BOARD_HALF, BOARD_YAW = 75.4, 6.3, math.radians(38.0)


def _cap_point(x: float, y: float, z: float) -> np.ndarray:
    return CAP_PIVOT + CAP_ROT @ (np.array([x, y, z]) - CAP_PIVOT)


def _board_point(x: float, up: float, z: float) -> np.ndarray:
    """A point on the board, in shares of its half size from its middle, `up` inches over it."""
    x, z = x * BOARD_HALF, z * BOARD_HALF
    c, s = math.cos(BOARD_YAW), math.sin(BOARD_YAW)
    return _cap_point(c * x + s * z, BOARD_Y + up, c * z - s * x - 0.3)


TASSEL_TOP = tuple(_board_point(-0.96, -0.1, -0.96))  # the corner over her right ear
TASSEL_LEN = 7.0
# The braid over her left shoulder, the satchel at her right hip, the sash tails, the hood, the astrolabe.
TAIL_TIE, TAIL_MID, TAIL_TIP = (4.9, 62.4, -0.6), (7.0, 55.0, 7.4), (6.4, 44.0, 6.8)
HOOD_TOP, HOOD_TIP = (0.0, 58.6, -6.2), (0.0, 40.5, -8.6)
SASH_TOP, SASH_TIP = (4.4, 44.4, 5.0), (6.0, 30.0, 9.4)
ASTRO_TOP, ASTRO_C = (-2.6, 43.6, 6.0), (-2.9, 38.6, 8.2)
SATCHEL_TOP, SATCHEL_TIP = (-10.4, 40.6, 0.6), (-11.4, 33.0, 0.8)

JOINTS = [
    ("tassel", "head", TASSEL_TOP, Dangle(tip=tuple(np.array(TASSEL_TOP) - (0.0, TASSEL_LEN, 0.0)), stiffness=50.0,
                                          damping=4.0, hang=1.0, limit=60.0, radius=0.6)),
    ("tail_1", "head", TAIL_TIE, Dangle(stiffness=55.0, damping=5.0, hang=0.6, limit=40.0, radius=1.4)),
    ("tail_2", "tail_1", TAIL_MID, Dangle(tip=TAIL_TIP, stiffness=40.0, damping=4.5, hang=0.85, limit=50.0,
                                          radius=1.4)),
    ("satchel", "pelvis", SATCHEL_TOP, Dangle(tip=SATCHEL_TIP, stiffness=90.0, damping=6.0, hang=0.7, limit=30.0,
                                              radius=1.6)),
    ("hood", "chest", HOOD_TOP, Dangle(tip=HOOD_TIP, stiffness=110.0, damping=7.0, hang=0.5, limit=25.0, radius=1.2)),
    ("sash", "pelvis", SASH_TOP, Dangle(tip=SASH_TIP, stiffness=60.0, damping=5.0, hang=0.8, limit=45.0, radius=0.9)),
    ("astrolabe", "pelvis", ASTRO_TOP, Dangle(tip=ASTRO_C, stiffness=80.0, damping=5.0, hang=0.8, limit=35.0,
                                              radius=1.6)),
]

# Head tilted a little to one side, chin down: curious.
STANCE = {"head": Q.chain(Q.rz(-6.0), Q.rx(4.0))}


def _unit(v) -> np.ndarray:
    v = np.asarray(v, np.float64)
    return v / np.linalg.norm(v)


def _halves(fig: kit.Figure, rows, rect: str, skin, outward, back_rect: str | None = None) -> None:
    """A sheet as two grids that meet in its middle column, each with the whole rect: the picture is drawn at twice the
    size and mirrored about the seam (u = 1). rows as Figure.grid's."""
    middle = len(rows[0][1]) // 2
    for half in ([(v, p[:middle + 1]) for v, p in rows], [(v, p[middle:][::-1]) for v, p in rows]):
        fig.grid(half, rect, skin, outward=outward, back_rect=back_rect, rim=False)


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


# ---- hair ----

S = kit.Strand
ROOT = 70.9  # under the cap
FRINGE_BACK = [S(az, tip, sweep=sw, width=2.9, thick=0.7, lift=0.35, root=ROOT, base=0.6, sides=4, v_end=0.6, upto=2)
               for az, tip, sw in ((-54, 67.0, -6), (-26, 68.7, -5), (2, 68.8, 4), (30, 68.6, 5), (56, 67.0, 6))]
# A fringe that has not seen a comb today: strands of every length, some of them the wrong way.
FRINGE = [S(az, tip, sweep=sw, width=w, thick=0.75, lift=lift, flick=fl, root=ROOT, base=0.6, sides=4, v_end=0.6)
          for az, tip, sw, w, lift, fl in (
              (-60, 64.8, -9, 2.1, 0.8, 0.4), (-48, 66.6, 6, 2.2, 0.95, 0.15), (-37, 67.5, -10, 2.2, 1.0, 0.1),
              (-24, 67.0, 8, 2.3, 1.05, 0.05), (-13, 67.7, -9, 2.2, 1.1, 0.1), (0, 66.4, -5, 2.2, 1.2, 0.05),
              (9, 67.6, 9, 2.2, 1.1, 0.1), (22, 67.2, -7, 2.3, 1.05, 0.05), (32, 67.6, 10, 2.2, 1.0, 0.1),
              (45, 66.5, -4, 2.2, 0.95, 0.15), (58, 64.6, 8, 2.1, 0.8, 0.4))]
SIDE = [S(74, 60.6, sweep=4, width=2.4, thick=1.0, lift=0.9, flick=1.1, root=ROOT, base=0.65, v_end=0.86),
        S(88, 62.6, sweep=6, width=2.2, thick=0.9, lift=1.1, flick=1.7, root=ROOT, base=0.65, sides=4, v_end=0.86)]
# The bob: jaw-length layers that flick out every way.
BOB = [S(az, tip, sweep=sw, width=3.6, thick=1.2, lift=1.0, flick=fl, root=69.8, base=0.6, v_end=0.9,
         sides=5 if k % 2 == 0 else 4, upto=2 if k % 2 == 0 else 1)
       for k, (az, tip, sw, fl) in enumerate((
           (106, 60.8, 7, 2.3), (126, 59.8, -5, 1.6), (146, 60.4, 8, 2.6), (166, 59.4, -4, 1.9), (186, 60.2, 6, 2.6),
           (206, 59.4, -8, 1.9), (226, 60.6, 5, 2.5), (246, 59.8, -7, 1.8), (260, 61.0, -5, 2.4)))]
BOB_TOP = [S(az, tip, sweep=sw, width=2.6, thick=0.9, lift=1.35, flick=fl, root=70.2, base=0.6, sides=4, v_end=0.8,
             upto=0)
           for az, tip, sw, fl in ((114, 63.4, 10, 2.4), (138, 62.6, -9, 2.8), (160, 63.4, 10, 2.2),
                                   (184, 62.4, -10, 2.9), (210, 63.4, 9, 2.3), (236, 62.6, -10, 2.8))]


def _stray(fig: kit.Figure) -> None:
    """One thin strand that has escaped from under the cap and curls up before it."""
    path = [(0.9, 70.0, 5.4), (1.3, 71.2, 7.0), (2.6, 72.5, 7.6), (4.2, 72.6, 7.4), (4.9, 71.7, 7.3)]
    fig.lock(path, 0.95, 0.5, "head", up=(0, 0, 1), sides=4, root=0.8, v=(0.1, 0.5), upto=0)


def _braid_skin(fig: kit.Figure):
    chain = fig.chain_skin("head", "tail_1", "tail_2")
    return lambda p: fig.skin("head") if p[1] > 63.0 else chain(p)


BRAID = (TAIL_TIE, (6.2, 60.2, 2.0), (7.2, 57.6, 5.8), TAIL_MID, (7.0, 51.4, 8.0), (6.7, 47.6, 7.6), TAIL_TIP)


def _along(points, t: float) -> np.ndarray:
    """A point at t (0..1) along a polyline, by length."""
    pts = [np.asarray(p, np.float64) for p in points]
    seg = [float(np.linalg.norm(b - a)) for a, b in itertools.pairwise(pts)]
    goal = t * sum(seg)
    for a, b, d in zip(pts, pts[1:], seg):
        if goal <= d:
            return a + (b - a) * (goal / max(d, 1e-9))
        goal -= d
    return pts[-1]


def _braid(fig: kit.Figure) -> None:
    """A loose braid from behind her left ear, over the shoulder to the waist, tied with a bow and a star."""
    skin = _braid_skin(fig)
    gather = [fig.head_point(80, 69.6, 0.6), fig.head_point(98, 66.0, 1.3), np.array(TAIL_TIE) + (0.3, -0.4, 0.0)]
    fig.lock(gather, 3.8, 2.0, "head", up=(1, 0, 0), root=0.8, v=(0.06, 0.4), upto=1)
    if fig.lod == 2:
        fig.sweep(BRAID, [(1.8, 1.4)] * (len(BRAID) - 1) + [(1.0, 0.8)], "hair", skin, sides=5, up=(1, 0, 0))
    count = fig.pick(10, 6, 0)
    for k in range(count):  # alternating plaits, slanted left and right
        t0, t1 = 0.02 + 0.82 * k / count, 0.02 + 0.82 * (k + 1.35) / count
        a, b = _along(BRAID, t0), _along(BRAID, t1)
        side = _unit(np.cross(b - a, (1.0, 0.0, 0.25))) * (0.8 if k % 2 == 0 else -0.8)
        taper = 1.0 - 0.28 * k / count
        out = np.array([0.35, 0.0, 0.25])
        fig.lock([a + side * taper, (a + b) / 2.0 + out, b - side * taper], 3.5 * taper, 2.7 * taper, skin, sides=5,
                 up=(1, 0, 0.3), root=0.75, v=(0.22 + 0.34 * k / count, 0.34 + 0.34 * k / count))
    end, tip = _along(BRAID, 0.87), np.array(TAIL_TIP)
    fig.ball(end, 0.95, "sash", skin, sides=6, squash=(1.2, 0.7, 1.2), upto=1)
    for dy, dz in ((1.3, 1.9), (1.3, -1.7), (-1.9, 1.4), (-2.2, -1.1)):  # the bow: two loops, two ends
        at = end + (0.6, dy, dz)
        fig.lock([end, (end + at) / 2.0 + (0.6, 0.35, 0.0), at], 1.6, 0.4, skin, rect="sash", sides=4, up=(1, 0, 0),
                 root=0.6, v=(0.5, 0.5), upto=1 if dy > 0 else 0)
    _star(fig, end + (1.15, 0.1, 0.35), 0.8, 0.3, "charm", skin, facing=(1.0, 0.0, 0.6), upto=0)
    for k, (dx, dz, drop) in enumerate(((0.0, 0.0, 3.6), (0.9, 0.6, 2.2), (-0.8, 0.5, 2.6), (0.2, -0.9, 1.9))):
        fig.lock([end, end + (dx * 0.9, -1.8, dz * 0.9), tip + (dx * 0.8, -drop, dz * 0.4)], 2.1, 1.5, skin, sides=4,
                 up=(1, 0, 0), root=0.7, v=(0.6, 0.97), upto=1 if k == 0 else 0)


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.6, hairline=70.4, temple=57.0, ear=76.0, nape=62.8, flare=0.8, v=(0.0, 0.5))
    for layer in (FRINGE_BACK, FRINGE, BOB, BOB_TOP):
        fig.strands(layer)
    fig.strands(SIDE, mirror=True)
    _stray(fig)
    _braid(fig)


# ---- head ----

def _pencil(fig: kit.Figure) -> None:
    """A yellow pencil tucked over her right ear and forgotten, a gold ferrule and the eraser to the back."""
    if fig.lod > 0:
        return
    back, front = np.array([-6.9, 69.0, -3.0]), np.array([-6.3, 66.2, 4.6])
    axis = _unit(front - back)
    parts = ((-0.9, -0.35, 0.3, "eraser"), (-0.35, 0.15, 0.32, "gold"), (0.15, 7.2, 0.27, "pencil"))
    for t0, t1, r, rect in parts:
        fig.sweep([back + axis * t0, back + axis * t1], r, rect, "head", sides=5)
    fig.sweep([back + axis * 7.2, back + axis * 7.8], [0.27, 0.14], "chart", "head", sides=5)
    fig.sweep([back + axis * 7.8, back + axis * 8.2], [0.14, 0.0], "graphite", "head", sides=5)


CAP = ((70.2, 5.75, 5.95, 0.0), (70.9, 5.85, 6.05, 0.12), (72.0, 5.7, 5.85, 0.3), (73.8, 5.7, 5.8, 0.65),
       (75.3, 4.6, 4.6, 1.0))  # its crown, untilted: (height, radius across, front to back, v)


def _cap(fig: kit.Figure) -> None:
    """A scholar's cap worn askew: a white band, a soft crown, the square board and a tassel that ends in a star."""
    n = fig.pick(20, 12, 8)
    rows = []
    for y, rs, rf, v in CAP:
        turns = [2.0 * math.pi * k / n for k in range(n)]
        rows.append((v, [_cap_point(rs * math.sin(a), y, rf * math.cos(a) - 0.2) for a in turns]))
    fig.grid(rows, "headgear", "head", outward=CAP_PIVOT, closed=True, back_rect="night", smooth_angle=70.0)
    c, s = math.cos(BOARD_YAW), math.sin(BOARD_YAW)
    axes = tuple(CAP_ROT @ np.array(a) for a in ((c, 0.0, -s), (0.0, 1.0, 0.0), (s, 0.0, c)))
    fig.box(_board_point(0.0, 0.0, 0.0), (BOARD_HALF, 0.3, BOARD_HALF), "brim", "head", axes=axes)
    fig.ball(_board_point(0.0, 0.42, 0.0), 0.6, "gold", "head", sides=6, squash=(1.0, 0.5, 1.0), upto=1)
    skin, top = fig.chain_skin("head", "tassel"), np.array(TASSEL_TOP)
    cord = [_board_point(0.0, 0.46, 0.0), _board_point(-0.5, 0.48, -0.5), _board_point(-0.98, 0.42, -0.98), top]
    fig.sweep(cord, 0.16, "gold", "head", sides=4, upto=1)
    fig.sweep([top + (0, 0.2, 0), top - (0.0, 2.2, 0.0)], 0.14, "gold", skin, sides=4, upto=1)
    fig.ball(top - (0.0, 2.3, 0.0), 0.5, "gold", skin, sides=5, upto=1)
    fig.sweep([top - (0.0, d, 0.0) for d in (2.6, 3.0, 5.2)], [0.42, 0.55, 0.8], "sash", skin, sides=6, upto=1)
    _star(fig, top - (0.0, TASSEL_LEN - 0.4, 0.0), 1.3, 0.45, "charm", skin, facing=(-0.6, 0.0, 1.0), upto=2)


def _spectacles(fig: kit.Figure) -> None:
    """Big round gold rims in front of the eyes, a bridge, arms back to the ears and a glint."""
    if fig.lod > 1:
        return
    n = fig.pick(14, 8, 0)
    inner = {}
    with fig.no_outline():
        for sgn in (1.0, -1.0):
            c = fig.head_point(sgn * 27.0, 66.15, 0.85)
            f = _unit((sgn * math.sin(math.radians(16.0)), 0.0, math.cos(math.radians(16.0))))
            side = _unit(np.cross((0.0, 1.0, 0.0), f))
            turns = [2.0 * math.pi * k / n for k in range(n + 1)]
            ring = [c + side * math.cos(a) * 1.82 + np.array([0.0, math.sin(a) * 1.68, 0.0]) for a in turns]
            fig.sweep(ring, 0.13, "gold", "head", sides=4, up=tuple(f), cap_start=False, cap_end=False)
            by_x = sorted(ring[:-1], key=lambda p: sgn * p[0])
            inner[sgn] = by_x[0]
            if fig.lod == 0:
                arm = [by_x[-1], fig.head_point(sgn * 64.0, 66.8, 0.5), fig.head_point(sgn * 88.0, 66.8, 0.3)]
                fig.sweep(arm, 0.1, "gold", "head", sides=3)
                glint = [c + f * 0.08 + side * 0.7 + (0, 1.2, 0), c + f * 0.08 + side * 1.35 + (0, 0.55, 0)]
                fig.sweep(glint, (0.12, 0.03), "glint", "head", sides=4, up=tuple(f))
        mid = (inner[1.0] + inner[-1.0]) / 2.0 + (0.0, 0.3, 0.3)
        fig.sweep([inner[1.0], mid, inner[-1.0]], 0.12, "gold", "head", sides=3)


# ---- gown, dress, mantle ----

# The open gown: (height, half-width, half-depth, z of the centre, half-angle of the opening at the front, v).
GOWN = ((59.2, 4.2, 3.2, 0.0, 40.0, 0.0), (57.2, 7.2, 4.3, 0.1, 34.0, 0.03), (52.0, 7.1, 5.6, 0.4, 30.0, 0.10),
        (45.6, 6.8, 5.5, 0.1, 27.0, 0.17), (39.0, 8.7, 6.7, 0.0, 26.0, 0.26), (28.0, 10.9, 8.5, -0.1, 27.0, 0.52),
        (17.0, 12.7, 10.0, -0.3, 29.0, 0.79), (8.4, 13.9, 11.2, -0.5, 31.0, 1.0))
GOWN_DROP = 1.6  # the back of the hem hangs this much lower
# The pleated dress under it: (height, half-width, half-depth, z)
DRESS = ((43.6, 5.4, 4.1, 0.2), (38.0, 7.7, 5.8, 0.05), (28.0, 9.4, 7.3, 0.0), (15.6, 10.9, 8.7, 0.0))
PLEATS = 14


def _hang(fig: kit.Figure):
    """fig.back_skin, but the lower middle front and back blend between the two feet as the hem does."""
    back = fig.back_skin()
    top, feet, blend = 36.5, 9.5, 5.0  # the kit's hanging band (models.HANG_TOP, HANG_FEET)

    def skin(p):
        x, y = float(p[0]), float(p[1])
        if (top - y) / (top - feet) < 0.55 or abs(x) >= blend:
            return back(p)
        return fig.skin("foot_l", "foot_r", float(np.clip(0.5 + x / (2.0 * blend), 0.0, 1.0)))
    return skin


def _gown(fig: kit.Figure) -> None:
    n = fig.pick(18, 14, 8)
    skin = _hang(fig)
    rows = []
    for y, rs, rf, z, opening, v in GOWN:
        points = []
        for k in range(n + 1):
            a = math.radians(opening + (360.0 - 2.0 * opening) * k / n)
            drop = GOWN_DROP * (1.0 - math.cos(a)) / 2.0 * max(0.0, (45.0 - y) / 37.0)
            points.append(np.array([rs * math.sin(a), y - drop, z + rf * math.cos(a)]))
        rows.append((v, points))
    _halves(fig, rows, "skirt", skin, (0.0, 34.0, 0.0), back_rect="extra_c")
    for k in (0, -1):  # a gold cord down each front edge
        edge = [p[k] + _unit(p[k] * (1.0, 0.0, 1.0)) * 0.08 for _, p in rows[1:]]
        fig.sweep(edge, (0.34, 0.16), "gold", skin, sides=4, up=(0, 0, 1), upto=1)
    hem = [p + _unit(p * (1.0, 0.0, 1.0)) * 0.05 for p in rows[-1][1]]
    fig.sweep(hem, 0.2, "gold", skin, sides=3, up=(0, 1, 0), upto=1)


def _dress(fig: kit.Figure) -> None:
    """The dress in the team colour: a buttoned bodice, a wide sash and narrow pleats with stars on the hem."""
    fig.shell("torso", 43.0, 59.8, "extra_a", offset=0.3, sides=14, v=(0.0, 0.7))
    fig.shell("torso", 43.2, 47.0, "extra_a", offset=lambda s: 0.85 + 0.35 * s, sides=14, v=(0.7, 1.0))
    n = fig.pick(2 * PLEATS, 20, 10)
    y_top, y_hem = DRESS[0][0], DRESS[-1][0]
    rows = []
    for y, rs, rf, z in DRESS:
        s = (y_top - y) / (y_top - y_hem)
        points = []
        for k in range(n + 1):
            a = math.radians(-180.0 + 360.0 * k / n)
            pleat = 1.0 + (0.035 if k % 2 else -0.035) * min(1.0, 3.0 * s)
            points.append((rs * pleat * math.sin(a), y, z + rf * pleat * math.cos(a)))
        rows.append((s, points))
    skin = _hang(fig)
    _halves(fig, rows, "extra_b", skin, (0.0, 30.0, 0.0))
    with fig.no_outline():
        fig.disc((0.0, y_hem + 0.8, 0.0), 0.05, 8.3, "night", skin, normal=(0, -1, 0), squash=1.25)


# A bell sleeve: (distance from the body axis, radius up-down, front-back, how far it hangs below the arm, v)
SLEEVE = ((6.2, 1.8, 2.0, 0.0, 0.0), (11.0, 2.3, 2.5, 0.1, 0.24), (17.5, 2.9, 3.0, 0.5, 0.52),
          (22.4, 3.8, 3.6, 1.4, 0.76), (26.6, 5.0, 4.3, 2.6, 1.0))


def _sleeves(fig: kit.Figure) -> None:
    """Wide bell sleeves lined with the night sky over narrow blue ones."""
    n = fig.pick(14, 10, 6)
    for side, sgn in fig.sides:
        def skin(p, side=side):
            x = abs(float(p[0]))
            if x < 8.6:
                return fig.skin(f"upper_arm_{side}", f"clavicle_{side}", float(np.interp(x, [5.4, 8.6], [0.4, 0.95])))
            return fig.skin(f"forearm_{side}", f"upper_arm_{side}", float(np.clip((x - 16.5) / 4.0, 0.0, 1.0)))
        rows = []
        for x, up, deep, hang, v in SLEEVE:
            points = []
            for k in range(n):  # u = 0.5 at the front
                a = 2.0 * math.pi * k / n
                y = kit.SHOULDER_Y - hang + up * math.sin(a - math.pi / 2.0) * 1.0
                points.append(np.array([sgn * x, y, deep * math.sin(a) * sgn]))
            rows.append((v, points))
        centre = (sgn * 14.0, kit.SHOULDER_Y - 1.0, 0.0)
        fig.grid(rows, "sleeve", skin, outward=centre, closed=True)
        rim, x = rows[-1][1], SLEEVE[-1][0]
        inner = [np.array([sgn * (x - 5.0), kit.SHOULDER_Y + (p[1] - kit.SHOULDER_Y) * 0.35, p[2] * 0.4]) for p in rim]
        with fig.no_outline():
            fig.grid([(1.0, rim), (0.55, inner)], "extra_c", skin, outward=(sgn * 12.0, kit.SHOULDER_Y, 0.0), closed=True,
                     upto=1)
        fig.sweep([*rim, rim[0]], 0.2, "gold", skin, sides=3, up=(sgn, 0, 0), cap_start=False, cap_end=False, upto=0)
        fig.shell(f"arm_{side}", 17.0, 27.4, "arm", offset=0.2, sides=(10, 6, 4), v=(0.0, 0.45))


MANTLE = ((60.2, 4.2, 3.4, 0.1), (58.9, 9.2, 5.0, 0.1), (57.0, 11.2, 6.2, 0.2), (52.8, 12.7, 7.6, 0.2))
MANTLE_POINTS = 9


def _mantle(fig: kit.Figure) -> None:
    """A short round mantle over the shoulders, its hem cut in points with a gold star on each, a stand collar and a
    star for a clasp."""
    n = fig.pick(2 * MANTLE_POINTS, 2 * MANTLE_POINTS, 10)
    rows = []
    for i, (y, rs, rf, z) in enumerate(MANTLE):
        points = []
        for k in range(n + 1):  # from the seam at her back round by the front
            a = math.radians(-180.0 + 360.0 * k / n)
            drop = (2.3 if k % 2 else 0.0) if i == len(MANTLE) - 1 else 0.0
            points.append(np.array([rs * math.sin(a), y - drop, z + rf * math.cos(a)]))
        rows.append((i / (len(MANTLE) - 1), points))
    _halves(fig, rows, "cloak", "chest", (0.0, 50.0, 0.0), back_rect="extra_c")
    if fig.lod == 0:
        for p in rows[-1][1][1::2]:
            out = _unit(p * (1.0, 0.0, 1.0))
            _star(fig, p + out * 0.1 - (0.0, 0.5, 0.0), 0.62, 0.22, "charm", "chest", facing=out, upto=0)
    rings = [fig.ring((0, 59.4, 0.1), 3.9, 3.2, 0.62, ("chest", "neck", 0.7)),
             fig.ring((0, 60.7, 0.25), 2.6, 2.5, 0.8, ("chest", "neck", 0.5)),
             fig.ring((0, 62.2, 0.35), 2.75, 2.65, 1.0, ("neck", "chest", 0.7))]
    fig.tube(rings, 14, (0, 1, 0), (0, 0, 1), "arm", cap_end="night")
    clasp = np.array([0.0, 58.6, 5.2])
    _star(fig, clasp, 1.35, 0.45, "gold", "chest", upto=1)
    fig.ball(clasp + (0, 0, 0.45), 0.4, "charm", "chest", sides=5, upto=0)
    for sgn in (1.0, -1.0):  # chains to either side of it
        end = np.array([sgn * 5.0, 58.1, 4.5])
        fig.sweep([clasp, (clasp + end) / 2.0 + (0, -1.1, 0.5), end], 0.12, "gold", "chest", sides=3, upto=0)
        fig.ball(end, 0.35, "gold", "chest", sides=4, upto=0)


def _hood(fig: kit.Figure) -> None:
    """The academic hood down her back: a drape that falls from both shoulders to a point, a star hanging from it."""
    skin = fig.chain_skin("chest", "hood")
    n = fig.pick(8, 6, 4)
    rows = []
    for s in (0.0, 0.2, 0.45, 0.72, 1.0):
        half = 6.2 * (1.0 - s ** 1.7) + 0.2
        points = []
        for k in range(n + 1):
            t = -1.0 + 2.0 * k / n
            y = 59.4 - 18.6 * s - 1.5 * (1.0 - abs(t)) * (1.0 - s)
            z = -5.6 - 2.6 * math.sin(math.pi * min(1.0, 0.15 + s)) - 1.4 * s + (1.5 * t * t) * (1.0 - s)
            points.append((half * t, y, z))
        rows.append((s, points))
    fig.grid(rows, "torso", skin, outward=(0.0, 50.0, 0.0), back_rect="night")
    tip = np.array(rows[-1][1][n // 2])
    fig.sweep([tip + (0, 0.3, 0), tip - (0, 1.0, 0)], 0.14, "gold", skin, sides=4, upto=0)
    _star(fig, tip - (0.0, 1.9, 0.0), 1.1, 0.35, "charm", skin, facing=(0.0, 0.0, -1.0), upto=1)


def _strap_skin(fig: kit.Figure):
    def skin(p):
        y = float(p[1])
        if y >= 50.0:
            return fig.skin("chest")
        if y >= 44.0:
            return fig.skin("chest", "spine", (y - 44.0) / 6.0)
        return fig.skin("spine", "pelvis", float(np.clip((y - 39.0) / 5.0, 0.0, 1.0)))
    return skin


def _satchel(fig: kit.Figure) -> None:
    """A leather satchel on a strap across her, crammed with rolled star charts."""
    n = fig.pick(12, 10, 0)
    if n:
        points, ys = [], [r[0] for r in GOWN][::-1]
        for k in range(n + 1):
            th = math.radians(36.0 - 252.0 * k / n)
            y = 49.0 + 9.6 * math.sin(th)
            rs, rf, z = (float(np.interp(y, ys, [r[i] for r in GOWN][::-1])) + 0.3 * (i < 3) for i in (1, 2, 3))
            points.append((rs * math.sin(th), y, z + rf * math.cos(th)))
        fig.sweep(points, (0.55, 0.18), "strap", _strap_skin(fig), sides=4, up=(0, 0, 1), upto=1)
    bag, out = "satchel", (-1.0, 0.0, 0.0)
    fig.sweep([(-11.3, y, 0.6) for y in (32.6, 33.6, 36.6, 39.0)], [(2.6, 0.9), (3.4, 1.45), (3.4, 1.45), (3.0, 1.0)],
              "leather", bag, sides=8, up=out)
    fig.sweep([(-11.35, y, 0.6) for y in (39.6, 38.4, 36.4, 35.4)], [(2.9, 1.0), (3.6, 1.6), (3.55, 1.62), (2.4, 1.58)],
              "strap", bag, sides=8, up=out, upto=1)  # the flap
    _star(fig, (-13.05, 35.9, 0.6), 0.75, 0.25, "gold", bag, facing=out, upto=0)
    for base, top, r in (((-11.0, 37.0, -1.9), (-11.7, 45.4, -3.4), 0.8), ((-11.4, 37.0, -0.2), (-11.6, 44.0, -0.6), 0.7),
                         ((-11.2, 37.0, 1.5), (-11.0, 42.6, 2.4), 0.6)):
        base, top = np.array(base), np.array(top)
        fig.sweep([base, top], r, "chart", bag, sides=6, upto=1)  # rolled star charts, their ribbons
        fig.sweep([base + (top - base) * 0.62, base + (top - base) * 0.72], r + 0.1, "sash", bag, sides=6, upto=0)


def _instruments(fig: kit.Figure) -> None:
    """A gold astrolabe on a chain from the sash, a brass spyglass thrust through it behind her left hip."""
    skin, c = "astrolabe", np.array(ASTRO_C)
    fig.sweep([np.array(ASTRO_TOP), c + (0, 2.1, 0)], 0.13, "gold", skin, sides=3, upto=1)
    fig.sweep([c + (0, 0, -0.2), c + (0, 0, 0.2)], 1.95, "brass", skin, sides=12, up=(0, 1, 0), upto=1)
    fig.disc(c + (0, 0, 0.22), 0.02, 1.85, "arm", skin, normal=(0, 0, 1), front=(0, 1, 0), sides=14, v=(0.6, 0.46), upto=1)
    a, b = np.array([8.4, 47.6, -4.6]), np.array([12.4, 33.6, -6.4])
    for t0, t1, r, rect in ((0.0, 0.05, 0.95, "gold"), (0.05, 0.42, 0.78, "night"), (0.42, 0.46, 0.92, "gold"),
                            (0.46, 0.72, 0.64, "brass"), (0.72, 0.76, 0.76, "gold"), (0.76, 1.0, 0.5, "brass"),
                            (1.0, 1.05, 0.66, "gold")):
        fig.sweep([a + (b - a) * t0, a + (b - a) * t1], r, rect, "pelvis", sides=6, upto=1)


def _sash_tails(fig: kit.Figure) -> None:
    """The sash is knotted before her left hip: a bow and two long ends."""
    skin = fig.chain_skin("pelvis", "sash")
    top, tip = np.array(SASH_TOP), np.array(SASH_TIP)
    fig.ball(top + (0, 0, 0.3), 0.85, "sash", "pelvis", sides=6, upto=1)
    for dx, dy in ((2.6, 1.0), (-2.2, 1.2)):
        end = top + (dx, dy, 0.6)
        fig.lock([top, (top + end) / 2.0 + (0, 0.7, 0.8), end], 1.9, 0.5, "pelvis", rect="sash", sides=4, up=(0, 0, 1),
                 root=0.6, v=(0.5, 0.5), upto=1)
    for dx, length in ((0.9, 1.0), (-0.9, 0.78)):
        path = [top + (0.2 * dx, -0.3, 0.3), top + (tip - top) * 0.45 * length + (dx, 0, 0.5), top + (tip - top) * length
                + (dx * 1.4, 0, 0)]
        fig.sweep(path, [(0.5, 0.16), (0.95, 0.16), (1.2, 0.12)], "sash", skin, sides=4, up=(0, 0, 1), upto=1)
        _star(fig, np.asarray(path[-1]) - (0.0, 0.6, 0.0), 0.7, 0.25, "charm", skin, upto=0)


def _legs(fig: kit.Figure) -> None:
    """White stockings and laced ankle boots with a turned-down cuff."""
    for side, _ in fig.sides:
        fig.shell(f"leg_{side}", 8.0, 20.0, "leg", sides=(10, 6, 4), v=(0.0, 0.4))
        fig.shell(f"leg_{side}", 3.4, 10.0, "leg", offset=lambda s: 0.55 - 0.15 * s, sides=(12, 6, 4), v=(0.42, 1.0))
        fig.foot(side, size=0.9, sole=None)


def build(fig: kit.Figure) -> None:
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.hand(side, cut=GLOVE_CUT)
    _hair(fig)
    _pencil(fig)
    _cap(fig)
    _spectacles(fig)
    _legs(fig)
    _dress(fig)
    _gown(fig)
    _sleeves(fig)
    _mantle(fig)
    _hood(fig)
    _satchel(fig)
    _instruments(fig)
    _sash_tails(fig)


# ---- painting ----

def _fill(distance, soft: float = 0.06):
    """Coverage of a shape from its signed distance (negative inside), its edge `soft` wide."""
    return P.edge(-distance, 0.0, soft)


# Constellations: (stars (x, y, size), pairs of stars that are joined), about 10 units wide.
SWAN = (((-5.0, 0.4, 1.0), (-2.4, 0.2, 0.7), (0.0, 0.0, 0.9), (2.6, -0.1, 0.6), (5.0, 0.3, 1.2), (0.8, 3.0, 0.7),
         (1.8, 5.2, 0.6), (-0.6, -3.0, 0.7), (-1.8, -5.0, 0.6)),
        ((0, 1), (1, 2), (2, 3), (3, 4), (2, 5), (5, 6), (2, 7), (7, 8)))
WAGON = (((-5.0, 2.0, 0.8), (-3.0, 2.6, 0.7), (-1.2, 1.6, 0.8), (0.6, 0.6, 0.7), (1.2, -1.6, 0.8), (4.4, -2.0, 1.0),
          (4.8, 0.8, 1.2)), ((0, 1), (1, 2), (2, 3), (3, 4), (4, 5), (5, 6), (6, 3)))
QUEEN = (((-5.0, 1.6, 0.9), (-2.4, -1.4, 0.8), (0.2, 0.8, 1.2), (2.6, -1.8, 0.8), (5.0, 1.2, 0.9)),
         ((0, 1), (1, 2), (2, 3), (3, 4)))
LION = (((-5.0, -1.8, 1.0), (-2.2, 0.8, 0.7), (-2.4, -2.2, 0.7), (2.2, -1.6, 1.2), (2.4, 0.8, 0.8), (3.6, 2.4, 0.7),
         (2.6, 3.8, 0.7), (1.4, 3.2, 0.6)), ((0, 1), (0, 2), (1, 4), (2, 3), (3, 4), (4, 5), (5, 6), (6, 7)))


def _figure(x, y, figure, cx: float, cy: float, scale: float, turn: float = 0.0, soft: float = 0.06) -> tuple:
    """A constellation in inches: coverage of (its lines, its stars)."""
    stars, links = figure
    a = math.radians(turn)
    at = [(cx + scale * (sx * math.cos(a) - sy * math.sin(a)), cy + scale * (sx * math.sin(a) + sy * math.cos(a)), r)
          for sx, sy, r in stars]
    lines, points = np.zeros_like(x), np.zeros_like(x)
    for i, j in links:
        (x0, y0, _), (x1, y1, _) = at[i], at[j]
        dx, dy = x1 - x0, y1 - y0
        t = np.clip(((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy), 0.0, 1.0)
        lines = np.maximum(lines, _fill(np.hypot(x - x0 - t * dx, y - y0 - t * dy) - 0.06, soft))
    for sx, sy, r in at:
        size = max(0.2, 0.55 * scale * r)
        dot = P.star(x, y, sx, sy, 1.7 * size) if r > 0.95 else _fill(np.hypot(x - sx, y - sy) - 0.55 * size, soft)
        points = np.maximum(points, dot)
    return lines, points


def _figures(x, y, places, soft: float = 0.06) -> tuple:
    lines, stars = np.zeros_like(x), np.zeros_like(x)
    for figure, cx, cy, scale, turn in places:
        a, b = _figure(x, y, figure, cx, cy, scale, turn, soft)
        lines, stars = np.maximum(lines, a), np.maximum(stars, b)
    return lines, stars


def _sky(x, y, places) -> np.ndarray:
    """Stars at (x, y, size): four points on the large ones, dots for the small."""
    out = np.zeros_like(x)
    for cx, cy, r in places:
        out = np.maximum(out, P.star(x, y, cx, cy, r) if r > 0.45 else _fill(np.hypot(x - cx, y - cy) - 0.5 * r))
    return out


def _put_cloth(canvas: P.Canvas, name: str, img, gold, team, glint: float = 0.5) -> None:
    """Paints a rect of cloth with its gold thread and its panels of team colour."""
    canvas.put(name, img)
    canvas.set_team(name, team * (1.0 - gold))
    canvas.px(name)[...] = P.mix(canvas.px(name), GOLD, gold)
    canvas.masks(name)[..., 2] *= 1.0 - gold
    canvas.set_spec(name, gold, glint)


def _paint_gown(canvas: P.Canvas, rng) -> None:
    """The white gown, drawn in inches from the seam down her back: a great star chart there, constellations round the
    sides, the paths of the planets on a border in the team colour."""
    u, v = canvas.uv("skirt")
    vs = [r[5] for r in GOWN]
    half = np.interp(v, vs, [math.radians(180.0 - r[4]) * (r[1] + r[2]) / 2.0 for r in GOWN])
    x, y = (1.0 - u) * half, np.interp(v, vs, [r[0] for r in GOWN])
    img = P.mix(P.flat(u, CLOTH), CLOTH_SHADE, P.folds(rng, u, v, 8, depth=0.78))
    border = P.edge(-y, -14.6, 0.08)
    gold = np.maximum(P.line(y, 14.7, 0.15, 0.08), P.line(y, 15.5, 0.08, 0.08))
    gold = np.maximum(gold, border * P.line(y - 11.7 - 0.9 * np.sin(x * 0.75), 0.0, 0.08, 0.08))
    for k in range(6):  # planets on their path
        cx, r = 3.2 + 5.6 * k, (0.75, 0.5, 0.95, 0.55, 0.8, 0.5)[k]
        cy = 11.7 + 0.9 * math.sin(cx * 0.75)
        d = np.hypot(x - cx, y - cy)
        img = P.mix(img, (252, 246, 224), border * _fill(d - r))
        gold = np.maximum(gold, border * np.maximum(_fill(np.abs(d - r) - 0.09), _fill(d - 0.4 * r)))
    r, angle = np.hypot(x, y - 28.0), np.degrees(np.arctan2(x, y - 28.0))
    for at, w in ((6.9, 0.13), (6.1, 0.08), (3.6, 0.07)):
        gold = np.maximum(gold, _fill(np.abs(r - at) - w, 0.07))
    ticks = np.abs(((angle + 7.5) % 15.0) - 7.5) * math.pi / 180.0 * r
    gold = np.maximum(gold, _fill(np.maximum(ticks - 0.08, np.maximum(6.1 - r, r - 6.9)), 0.07))
    gold = np.maximum(gold, P.star(x, y, 0.0, 28.0, 2.9))
    lines, stars = _figures(x, y, ((QUEEN, 13.2, 22.4, 0.62, 12.0), (SWAN, 20.6, 28.0, 0.62, 55.0),
                                   (WAGON, 14.0, 34.6, 0.5, -20.0), (LION, 26.4, 20.6, 0.5, 8.0)), 0.07)
    img = P.mix(img, GOLD_DARK, 0.9 * lines)
    gold = np.maximum(gold, stars)
    gold = np.maximum(gold, _sky(x, y, ((9.4, 26.6, 0.8), (9.0, 18.6, 0.6), (18.0, 19.0, 0.7), (24.6, 33.6, 0.8),
                                        (8.6, 36.4, 0.6), (27.4, 28.4, 0.6))))
    _put_cloth(canvas, "skirt", img, gold, border)


def _paint_lining(canvas: P.Canvas) -> None:
    """The night sky inside the gown, the sleeves and the mantle."""
    u, v = canvas.uv("extra_c")
    x, y = u * 24.0, (1.0 - v) * 24.0
    img = P.mix(P.flat(u, NIGHT), NIGHT_DEEP, P.edge(np.sin(x * 0.55 + 1.2) + np.sin(y * 0.4 + 0.5 * x * 0.3), 0.5, 0.05))
    lines, stars = _figures(x, y, ((WAGON, 6.0, 5.0, 0.6, 10.0), (QUEEN, 17.0, 12.0, 0.62, -30.0),
                                   (SWAN, 7.0, 17.0, 0.55, 70.0)), 0.08)
    img = P.mix(img, (176, 194, 250), 0.8 * lines)
    small = _sky(x, y, ((3.0, 11.0, 0.4), (12.4, 8.0, 0.6), (20.6, 5.0, 0.8), (14.0, 2.6, 0.4), (21.0, 19.0, 0.9),
                        (13.4, 21.0, 0.5), (2.2, 21.6, 0.6), (18.4, 22.4, 0.4), (10.6, 12.4, 0.4), (22.6, 10.6, 0.4)))
    canvas.put("extra_c", P.mix(img, STARLIGHT, np.maximum(stars, small)))
    canvas.set_glow("extra_c", np.maximum(stars, small), 0.6)


def _paint_dress(canvas: P.Canvas) -> None:
    """The pleats with a white, starred hem; the bodice with two rows of buttons; the sash."""
    u, v = canvas.uv("extra_b")
    pleat = (u * PLEATS / 2.0) % 1.0
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_DARK, P.edge(0.44 * np.clip(v / 0.25, 0.0, 1.0) - pleat, 0.0, 0.015))
    img = P.mix(img, (150, 154, 180), P.line(pleat, 0.02, 0.035, 0.015) * (v > 0.05))
    hem = P.band(v, 0.83, 0.965)
    gold = np.maximum(P.line(v, 0.825, 0.009), P.line(v, 0.97, 0.009))
    gold = np.maximum(gold, P.star(pleat, v, 0.55, 0.897, 0.34, 7.0 / PLEATS * 2.0 * 0.11))
    canvas.put("extra_b", img)
    canvas.set_team("extra_b", np.ones_like(u))
    tone = np.clip(canvas.px("extra_b") / P.C.rgb(P.TEAM_GREY), 0.0, 1.0)
    out = P.mix(canvas.px("extra_b"), P.C.rgb(CLOTH_LIGHT) * tone, hem)
    canvas.px("extra_b")[...] = P.mix(out, GOLD, gold)
    canvas.masks("extra_b")[..., 2] *= (1.0 - hem) * (1.0 - gold)
    u, v = canvas.uv("extra_a")
    x, y = np.abs(u - 0.5) * 34.0, 59.8 - v / 0.7 * 16.8
    bodice = P.edge(-v, -0.7, 0.002)
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_DARK, P.edge(x, 8.6, 0.1))
    front = P.edge(-x, -1.7, 0.05) * bodice
    img = P.mix(img, CLOTH_LIGHT, front)
    img = P.mix(img, CLOTH_SHADE, front * P.line(x, 0.0, 0.07, 0.05))
    gold = np.maximum(P.line(x, 1.75, 0.12, 0.05), _fill(np.hypot(x - 0.85, ((y + 0.7) % 1.9) - 0.95) - 0.32)) * bodice
    t = np.clip((v - 0.7) / 0.3, 0.0, 1.0)  # the sash: folds round the waist between gold edges
    img = P.mix(img, TEAM_DARK, (1.0 - bodice) * np.maximum(P.line(t - 0.05 * np.sin(u * 20.0), 0.38, 0.05, 0.015),
                                                          P.line(t + 0.05 * np.sin(u * 14.0), 0.68, 0.04, 0.015)))
    gold = np.maximum(gold, (1.0 - bodice) * np.maximum(P.line(t, 0.07, 0.06, 0.015), P.line(t, 0.93, 0.06, 0.015)))
    _put_cloth(canvas, "extra_a", img, gold, 1.0 - front)


def _paint_sleeves(canvas: P.Canvas, rng) -> None:
    """The bell sleeves; the narrow ones with the collar ('arm', v 0.6 to 1) and the face of the astrolabe (0.46 to
    0.6, u round it) in one rect."""
    u, v = canvas.uv("sleeve")
    x, y = (u - 0.5) * 24.0, v * 21.2
    img = P.mix(P.flat(u, CLOTH), CLOTH_SHADE, P.folds(rng, u, v, 6, depth=0.7))
    border = P.edge(y, 17.4, 0.06)
    gold = np.maximum(P.line(y, 17.3, 0.14, 0.05), P.line(y, 16.6, 0.07, 0.05))
    gold = np.maximum(gold, border * P.star(((x + 1.7) % 3.4) - 1.7, y, 0.0, 19.3, 1.2))
    lines, stars = _figures(x, y, ((QUEEN, -3.4, 11.4, 0.46, 80.0), (WAGON, 5.0, 10.0, 0.5, 100.0)))
    img = P.mix(img, GOLD_DARK, 0.9 * lines)
    _put_cloth(canvas, "sleeve", img, np.maximum(gold, stars), border)
    u, v = canvas.uv("arm")
    face, collar = P.band(v, 0.455, 0.605), P.band(v, 0.605, 1.01)
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_DARK, P.edge(np.abs(u - 0.5), 0.34, 0.01) * (1.0 - face))
    gold = np.maximum(P.line(v, 0.985, 0.025, 0.004), P.line(v, 0.76, 0.012, 0.004)) * collar
    canvas.put("arm", img)
    canvas.set_team("arm", (1.0 - face) * (1.0 - gold))
    r = (v - 0.46) / 0.14  # 0 in the middle of the astrolabe, 1 at its rim
    ticks = P.line((u * 24.0) % 1.0, 0.5, 0.09, 0.03) * P.band(r, 0.68, 0.86)
    dial = P.mix(P.flat(u, (252, 232, 170)), GOLD_DARK, np.maximum(ticks, P.line(r, 0.62, 0.035, 0.02)))
    dial = P.mix(dial, GOLD, P.edge(r, 0.88, 0.02))
    dial = P.mix(dial, NIGHT_DEEP, P.edge(-r, -0.16 - 0.34 * np.abs(np.cos(u * math.pi * 4.0)) ** 5, 0.02))
    canvas.px("arm")[...] = np.where(face[..., None] > 0.5, dial, P.mix(canvas.px("arm"), GOLD, gold))


def _paint_mantle(canvas: P.Canvas, rng) -> None:
    """The mantle (u = 0 at the seam down her back, 1 at the front) and the hood."""
    u, v = canvas.uv("cloak")
    half = np.interp(v, (0.0, 0.33, 0.67, 1.0), [math.pi * (r[1] + r[2]) / 2.0 for r in MANTLE])
    x, y = (1.0 - u) * half, (1.0 - v) * 8.6
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_DARK, P.folds(rng, u, v, 8, depth=0.42))
    gold = np.maximum(P.edge(-y, -0.42, 0.05), P.line(y, 0.85, 0.08, 0.05))
    gold = np.maximum(gold, P.line(v, 0.06, 0.02, 0.005))
    lines, stars = _figures(x, y, ((LION, 7.0, 3.9, 0.42, 10.0), (WAGON, 14.4, 4.2, 0.45, -8.0),
                                   (SWAN, 22.0, 4.2, 0.4, 20.0)))
    canvas.put("cloak", img)
    canvas.set_team("cloak", 1.0 - np.maximum(gold, stars))
    img = P.mix(canvas.px("cloak"), CLOTH_LIGHT, 0.9 * lines)
    canvas.px("cloak")[...] = P.mix(img, GOLD, np.maximum(gold, stars))
    canvas.set_spec("cloak", gold, 0.5)
    canvas.masks("cloak")[..., 2] *= 1.0 - lines
    u, v = canvas.uv("torso")  # the hood: a white border round a field of stars
    half = 6.2 * (1.0 - v ** 1.7) + 0.2
    x, y = (u - 0.5) * 2.0 * half, 18.6 * (1.0 - v)
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_DARK, P.edge(np.abs(x) - 0.5 * half, 0.0, 0.05) * P.edge(-v, -0.5, 0.01))
    rim = half - np.abs(x)
    white, gold = P.edge(-rim, -1.25, 0.05), np.maximum(P.line(rim, 1.3, 0.11, 0.05), P.edge(-rim, -0.3, 0.05))
    gold = np.maximum(gold, P.star(x, y, 0.0, 11.4, 2.4))
    gold = np.maximum(gold, _fill(np.abs(np.hypot(x, y - 11.4) - 2.9) - 0.09))
    gold = np.maximum(gold, _sky(x, y, ((0.0, 6.4, 1.0), (-1.6, 8.0, 0.4), (1.7, 7.6, 0.6), (0.0, 16.2, 0.8),
                                        (2.9, 15.0, 0.5), (-2.8, 15.4, 0.6), (0.2, 3.6, 0.5))))
    _put_cloth(canvas, "torso", P.mix(img, CLOTH_LIGHT, white), gold, 1.0 - white)


def _paint_cap(canvas: P.Canvas, rng) -> None:
    """The crown over a white band with gold edges; the board with a compass rose of stars."""
    u, v = canvas.uv("headgear")
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_DARK, P.folds(rng, u, 1.0 - v, 9, depth=0.62))
    band = P.edge(-v, -0.27, 0.005)
    gold = np.maximum(P.line(v, 0.035, 0.03, 0.005), P.line(v, 0.275, 0.022, 0.005))
    gold = np.maximum(gold, band * P.star((u * 12.0) % 1.0, v, 0.5, 0.155, 0.32, 0.27))
    _put_cloth(canvas, "headgear", P.mix(img, CLOTH_LIGHT, band), gold, 1.0 - band)
    u, v = canvas.uv("brim")
    x, y = (u - 0.5) * 12.6, (v - 0.5) * 12.6
    rim = 6.3 - np.maximum(np.abs(x), np.abs(y))
    gold = np.maximum(P.edge(-rim, -0.5, 0.05), P.line(rim, 0.95, 0.08, 0.05))
    r = np.hypot(x, y)
    gold = np.maximum(gold, np.maximum(_fill(np.abs(r - 3.3) - 0.09), P.star(x, y, 0.0, 0.0, 3.1, points=8)))
    gold = np.maximum(gold, _sky(np.abs(x), np.abs(y), ((4.2, 4.2, 0.9), (4.4, 1.4, 0.4), (1.4, 4.4, 0.4))))
    _put_cloth(canvas, "brim", P.flat(u, TEAM_LIGHT), gold, np.ones_like(u))


def _paint_legs(canvas: P.Canvas) -> None:
    """Stockings (v 0 to 0.4), then the boots: a cuff, laces up the front."""
    u, v = canvas.uv("leg")
    across, boot = np.abs(u - 0.5), P.edge(v, 0.41, 0.002)
    img = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH_SHADE, P.edge(across, 0.34, 0.01))
    img = P.mix(img, P.mix(P.flat(u, SHOE), SHOE_DARK, P.edge(across, 0.33, 0.01)), boot)
    tongue = P.edge(-across, -0.075, 0.006) * P.edge(v, 0.56, 0.005)
    img = P.mix(img, SHOE_DARK, tongue)
    lace = P.line(across, 0.07 * np.abs(((v * 11.0) % 1.0) * 2.0 - 1.0), 0.014, 0.006) * P.edge(v, 0.56, 0.005)
    img = P.mix(img, CLOTH_LIGHT, lace)
    cuff = P.band(v, 0.41, 0.55)
    img = P.mix(img, CLOTH_LIGHT, cuff)
    img = P.mix(img, GOLD, np.maximum(P.line(v, 0.545, 0.012, 0.004), P.line(v, 0.425, 0.01, 0.004)))
    canvas.put("leg", img)
    u, v = canvas.uv("foot")
    across = np.abs(u - 0.5)
    img = P.mix(P.flat(u, SHOE), SHOE_DARK, P.edge(across, 0.33, 0.01))
    img = P.mix(img, SHOE_DARK, P.edge(-across, -0.07, 0.006) * P.edge(-v, -0.56, 0.005))
    img = P.mix(img, CLOTH_LIGHT, P.line(across, 0.07 * np.abs(((v * 6.0) % 1.0) * 2.0 - 1.0), 0.016, 0.006)
                * P.band(v, 0.16, 0.55))
    toe = v + 0.8 * across ** 2
    img = P.mix(img, P.shade(SHOE_DARK, 0.75), P.line(toe, 0.755, 0.014, 0.005))
    img = P.mix(img, (150, 168, 226), P.edge(toe, 0.77, 0.006) * P.edge(-across, -0.3, 0.01))
    canvas.put("foot", img, spec=0.1)


def _paint_face(canvas: P.Canvas) -> None:
    """Wide, curious eyes with a star in each, freckles, a small open smile."""
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=IRIS, iris_dark=IRIS_DARK,
                                iris_light=IRIS_LIGHT, eye_shape="round", eye_size=1.06, brow="raised",
                                brow_colour=(142, 116, 192), mouth="open", lip=(214, 104, 116), blush=0.65,
                                marks=("freckles",), lash=(72, 52, 112), hairline=3.6))
    u, v = canvas.uv("face")
    x, y = (u - 0.5) * P.FACE_ARC, (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    stars = np.maximum(P.star(x, y, 2.28, -0.52, 0.36), P.star(x, y, -1.98, -0.52, 0.36))
    canvas.px("face")[...] = P.mix(canvas.px("face"), STARLIGHT, stars)
    canvas.set_glow("face", stars, 0.6)


def paint(canvas: P.Canvas, rng) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    glove.paint(canvas, GLOVES)
    _paint_face(canvas)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, tips=HAIR_ENDS, tips_at=0.62)
    _paint_legs(canvas)
    _paint_dress(canvas)
    _paint_gown(canvas, rng)
    _paint_lining(canvas)
    _paint_sleeves(canvas, rng)
    _paint_mantle(canvas, rng)
    _paint_cap(canvas, rng)
