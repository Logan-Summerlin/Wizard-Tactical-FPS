"""Star Scholar (Lantern Wardens): a bookish astrologer who charts the sky between fights;
gentle, absent-minded and brilliant. Warden scheme (paint.WARDENS): a white academic robe with
gold constellation embroidery and gold trim, the team's sky blue on her cap, her mantle and hood,
the robe's front panel, the sleeve cuffs and the sash. She reads from a tome.

A slumped velvet scholar's cap with a white band under a square board worn askew, its tassel
ending in a gold star charm that swings beside her right cheek; a pale lilac messy bob with an
ahoge curling out under the front of the cap, and a loose braid from under her left ear over the
shoulder to the hip, tied near the end with a sky-blue ribbon; a pencil tucked
behind her left ear. Big round gold spectacles with a glint over big curious blue eyes, freckles
and a slightly open, distracted mouth. A white high-collared robe to the ankles, embroidered
with gold constellations (dots joined by lines), its front panel and the plastron of the bodice
in the team colour with gold buttons; a short round mantle with a scalloped gold edge and an
academic hood hanging down her back; wide white sleeves with turned-back cuffs over periwinkle gloves; a sash with
tails at her left hip carrying a gold astrolabe in front and a brass telescope behind; a cream
leather satchel on a strap across her chest with rolled star charts sticking out; white
stockings and buckled periwinkle shoes.
"""

from __future__ import annotations

import itertools
import math

import numpy as np

from .. import quat as Q
from . import glove, kit
from . import paint as P
from .rig import Dangle

NAME = "star_scholar"
TEAM = "wardens"
TITLE = "Star Scholar"
BLURB = "An absent-minded astrologer who charts the sky between fights and reads the battle like a star map."
FOCUS = "tome"

BUILD = kit.Build(bust=0.95, waist=0.95, hips=1.0, shoulders=0.97, head=1.05)

HAIR, HAIR_DARK, HAIR_LIGHT = (218, 198, 238), (164, 140, 204), (248, 242, 255)
SKIN, SKIN_SHADE = (255, 232, 214), (238, 192, 182)
CLOTH, CLOTH_SHADE, CLOTH_LIGHT = P.WARDENS.cloth, P.WARDENS.cloth_shade, P.WARDENS.cloth_light
SECOND, SECOND_SHADE = P.WARDENS.second, P.WARDENS.second_shade
GOLD, GOLD_DARK = P.WARDENS.trim, P.WARDENS.trim_shade
TEAM_LIGHT, TEAM_DARK = (224, 224, 224), (170, 170, 178)     # under the team mask: the game tints them sky blue
LEATHER, LEATHER_DARK = (232, 214, 178), (196, 170, 132)
SHOE = (128, 146, 206)
STARLIGHT = (255, 244, 196)
IRIS, IRIS_LIGHT = (78, 104, 210), (178, 214, 255)

SWATCHES = {
    "gold": P.Swatch(GOLD, spec=0.7),
    "brass": P.Swatch(GOLD_DARK, spec=0.7),
    "charm": P.Swatch(STARLIGHT, spec=0.6, illum=0.7),
    "glint": P.Swatch((255, 255, 255), illum=1.0),
    "sash": P.Swatch((0, 0, 0), team=True),
    "lining": SECOND,
    "cloth": CLOTH,
    "leather": LEATHER,
    "strap": LEATHER_DARK,
    "chart": (246, 236, 208),
    "lens": P.Swatch((210, 236, 255), spec=0.8, illum=0.3),
    "pencil": (250, 204, 72),
    "eraser": (246, 150, 160),
    "graphite": (70, 64, 80),
    "shoe": SHOE,
}
# Periwinkle gloves for handling old charts: a gold rim, starlight stitches, a star stone on the back.
GLOVES = glove.Look((142, 160, 214), (102, 120, 184), (190, 204, 240), trim=GOLD, plate=GOLD, gem=STARLIGHT,
                    seam=STARLIGHT)
GLOVE_CUT = glove.Cut(top=26.4, flare=0.45)

# The cap's board: centre, half size, its own axes (turned and tilted: she wears it askew).
BOARD_C, BOARD_HALF, BOARD_YAW, BOARD_ROLL, BOARD_PITCH = (0.2, 75.5, -0.5), 6.7, 14.0, 7.0, -6.0


def _rot(yaw: float, roll: float, pitch: float) -> np.ndarray:
    """Rotation matrix: yaw about Y, then roll about Z, then pitch about X (degrees)."""
    a, b, c = (math.radians(t) for t in (yaw, roll, pitch))
    ry = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]])
    rz = np.array([[math.cos(b), -math.sin(b), 0], [math.sin(b), math.cos(b), 0], [0, 0, 1]])
    rx = np.array([[1, 0, 0], [0, math.cos(c), -math.sin(c)], [0, math.sin(c), math.cos(c)]])
    return rx @ rz @ ry


BOARD_R = _rot(BOARD_YAW, BOARD_ROLL, BOARD_PITCH)


def _board_point(x: float, y: float, z: float) -> np.ndarray:
    """A point in the board's own frame (x across, y up, z forward) in her space."""
    return np.asarray(BOARD_C, np.float64) + BOARD_R @ np.array([x, y, z])


# The tassel hangs from the board's front right corner.
TASSEL_TOP = tuple(_board_point(-BOARD_HALF + 0.3, -0.1, 1.8))
TASSEL_LEN = 6.4
# The low side tail (her left), the satchel at her right hip, the sash tails, the hood, the astrolabe.
TAIL_TIE, TAIL_MID, TAIL_TIP = (4.9, 62.4, -0.6), (6.9, 55.0, 6.9), (6.2, 45.5, 6.0)
HOOD_TOP, HOOD_TIP = (0.0, 58.6, -6.2), (0.0, 41.5, -7.6)
SASH_TOP, SASH_TIP = (6.4, 44.6, 1.6), (7.6, 31.0, 2.4)
ASTRO_TOP, ASTRO_C = (2.9, 43.6, 5.4), (3.0, 39.6, 6.3)

JOINTS = [
    ("tassel", "head", TASSEL_TOP, Dangle(tip=tuple(np.array(TASSEL_TOP) - (0.0, TASSEL_LEN, 0.0)), stiffness=50.0,
                                          damping=4.0, hang=1.0, limit=60.0, radius=0.6)),
    ("tail_1", "head", TAIL_TIE, Dangle(stiffness=55.0, damping=5.0, hang=0.6, limit=40.0, radius=1.4)),
    ("tail_2", "tail_1", TAIL_MID, Dangle(tip=TAIL_TIP, stiffness=40.0, damping=4.5, hang=0.85, limit=50.0,
                                          radius=1.4)),
    ("satchel", "pelvis", (-9.6, 40.6, 0.6), Dangle(tip=(-10.4, 33.0, 0.8), stiffness=90.0, damping=6.0, hang=0.7,
                                                    limit=30.0, radius=1.6)),
    ("hood", "chest", HOOD_TOP, Dangle(tip=HOOD_TIP, stiffness=110.0, damping=7.0, hang=0.5, limit=25.0,
                                       radius=1.2)),
    ("sash", "pelvis", SASH_TOP, Dangle(tip=SASH_TIP, stiffness=60.0, damping=5.0, hang=0.8, limit=45.0,
                                        radius=0.9)),
    ("astrolabe", "pelvis", ASTRO_TOP, Dangle(tip=ASTRO_C, stiffness=80.0, damping=5.0, hang=0.8, limit=35.0,
                                              radius=1.6)),
]

# Head tilted a little to one side, chin down: curious.
STANCE = {"head": Q.chain(Q.rz(-6.0), Q.rx(4.0))}


# --------------------------------------------------------------------------- helpers

def _unit(v) -> np.ndarray:
    v = np.asarray(v, np.float64)
    return v / np.linalg.norm(v)


def _around(az: float, y: float, r: float, zc: float = -0.2) -> np.ndarray:
    """A point r inches from the head's vertical axis at azimuth az and height y (below the skull too)."""
    a = math.radians(az)
    return np.array([r * math.sin(a), y, zc + r * math.cos(a)])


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


# Robe rows: (height, half-width, half-depth, z of the centre), waist to ankles.
ROBE = [(45.0, 5.4, 4.1, 0.15), (41.0, 7.3, 5.3, 0.05), (37.5, 8.3, 6.0, 0.0), (30.0, 8.9, 6.6, -0.1),
        (20.0, 9.8, 7.3, -0.2), (9.0, 11.0, 8.1, -0.3)]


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

# Bangs: (azimuth, how far the tip drops below the cap, width, sideways lean of the tip in degrees).
BANGS = ((-52, 5.4, 2.4, -8), (-36, 3.0, 2.6, -4), (-20, 3.9, 2.4, 2), (-6, 2.6, 2.2, -6), (8, 3.6, 2.6, 4),
         (22, 2.8, 2.4, 8), (38, 3.9, 2.6, 6), (54, 5.8, 2.4, 10))
# The bob: (azimuth, bottom of the lock, how far the tip flicks out).
BOB = ((-72, 61.0, 5.6), (-96, 61.9, 6.3), (-120, 62.4, 6.6), (-145, 62.0, 6.4), (-168, 62.6, 6.2), (168, 62.2, 6.2),
       (145, 62.8, 6.4), (122, 62.0, 6.4), (96, 62.8, 6.2), (72, 61.4, 5.6))


def _bangs(fig: kit.Figure) -> None:
    for k, (az, drop, width, lean) in enumerate(BANGS):
        if fig.lod == 2 and k % 2:
            continue
        root = fig.head_point(az * 0.7, 71.4, 0.55)
        mid = fig.head_point(az + lean * 0.4, 70.0 - drop * 0.35, 1.05)
        tip = fig.head_point(az + lean, 70.6 - drop, 0.65)
        fig.lock([root, mid, tip], width, 0.9, "head", up=(0, 0, 1))
    for az in (-28, 15, 46):                                       # thin stray strands across the cut
        path = [fig.head_point(az * 0.7, 71.2, 0.75), fig.head_point(az + 6, 69.4, 1.25),
                fig.head_point(az + 12, 67.8, 0.9)]
        fig.lock(path, 1.2, 0.5, "head", root=0.8, upto=0)


def _ahoge(fig: kit.Figure) -> None:
    """One stubborn lock that slips out under the front of the cap and curls up in front of the board."""
    path = [fig.head_point(8, 69.6, 0.6), (0.9, 69.4, 6.7), (1.3, 71.2, 7.9), (2.0, 73.4, 8.4), (3.0, 74.5, 7.9),
            (3.7, 74.2, 7.1), (3.8, 73.4, 6.9)]
    fig.lock(path, 1.5, 0.75, "head", up=(0, 0, 1), root=0.9, v=(0.2, 1.0), upto=1)


def _bob(fig: kit.Figure) -> None:
    """A messy jaw-length bob: chunky locks round the sides and back that flick outward."""
    for k, (az, bottom, out) in enumerate(BOB):
        if fig.lod == 2 and k % 2:
            continue
        a = abs(az)
        path = [fig.head_point(az, 70.6, 0.6), fig.head_point(az, 67.6, 1.1),
                _around(az, 64.4, 5.1 + 0.4 * (a > 100)), _around(az * 1.03, bottom + 0.4, out),
                _around(az * 1.05, bottom - 0.3, out + 0.9)]
        up = (math.sin(math.radians(az)), 0.0, math.cos(math.radians(az)))
        fig.lock(path, 3.6 if a > 90 else 3.0, 1.6, ("head", "neck", 0.85), up=up, root=0.75)
    for az in (-108, -158, 132):                                    # a few short wisps on top for the mess
        path = [fig.head_point(az, 68.6, 1.2), _around(az + 8, 64.6, 5.9), _around(az + 16, 62.8, 7.0)]
        fig.lock(path, 1.6, 0.7, "head", root=0.8, upto=0)


def _tail_skin(fig: kit.Figure):
    chain = fig.chain_skin("head", "tail_1", "tail_2")

    def skin(p):
        if p[1] > 63.0:
            return fig.skin("head")
        return chain(p)
    return skin


TAIL_PATH = (TAIL_TIE, (6.0, 60.4, 1.6), (7.0, 57.8, 5.2), TAIL_MID, (6.9, 51.6, 7.2), (6.6, 48.4, 6.8), TAIL_TIP)


def _lerp_path(points, t: float) -> np.ndarray:
    """A point at t (0..1) along a polyline, by length."""
    pts = [np.asarray(p, np.float64) for p in points]
    seg = [float(np.linalg.norm(b - a)) for a, b in itertools.pairwise(pts)]
    goal = t * sum(seg)
    for a, b, d in zip(pts, pts[1:], seg, strict=False):
        if goal <= d:
            return a + (b - a) * (goal / max(d, 1e-9))
        goal -= d
    return pts[-1]


def _side_tail(fig: kit.Figure) -> None:
    """A loose braid from under her left ear, over the shoulder to the hip, tied near the end."""
    skin = _tail_skin(fig)
    gather = [fig.head_point(70, 68.8, 0.7), fig.head_point(95, 65.6, 1.0), np.array(TAIL_TIE)]
    fig.lock(gather, 3.6, 1.8, "head", up=(1, 0, 0), root=0.9, v=(0.1, 0.6))
    if fig.lod == 2:
        fig.sweep(TAIL_PATH, [(1.8, 1.4)] * (len(TAIL_PATH) - 1) + [(1.0, 0.8)], "hair", skin, sides=5, up=(1, 0, 0))
    else:
        count = fig.pick(11, 6, 0)
        for k in range(count):                                  # alternating plaits, slanted left and right
            t0 = 0.02 + 0.84 * k / count
            t1 = t0 + 1.75 / count
            a, m, b = (_lerp_path(TAIL_PATH, t) for t in (t0, (t0 + t1) / 2.0, t1))
            sgn = 1.0 if k % 2 == 0 else -1.0
            off = _unit(np.cross(b - a, (1.0, 0.0, 0.0)) + (0, 0, 1e-6)) * 0.6 * sgn
            taper = 1.0 - 0.3 * k / count
            fig.lock([a + off, m, b - off * 0.7], 3.4 * taper, 2.6 * taper, skin, sides=5, up=(1, 0, 0), root=0.7,
                     v=(0.15, 0.6))
    end = _lerp_path(TAIL_PATH, 0.9)
    fig.ball(end, 0.8, "sash", skin, sides=6, squash=(1.2, 0.7, 1.2))                         # the ribbon tie
    for sgn in (1.0, -1.0):
        loop = [end, end + (0.5, 0.7 * sgn, 1.1), end + (0.7, 1.5 * sgn, 0.3)]
        fig.lock(loop, 1.4, 0.35, skin, rect="sash", sides=4, up=(1, 0, 0), root=1.0, upto=1)
    tip = np.array(TAIL_TIP)
    for dx in (-0.5, 0.0, 0.5):                                 # the loose tuft below the tie
        fig.lock([end, end + (dx * 0.6, -1.6, 0.2), tip + (dx * 1.4, -2.0, 0.0)], 1.5, 1.1, skin, sides=4,
                 up=(1, 0, 0), root=0.8, upto=0)


def _pencil(fig: kit.Figure) -> None:
    """A yellow pencil tucked behind her left ear, the eraser up and forward."""
    if fig.lod > 0:
        return
    top, bottom = np.array([6.15, 69.8, 2.0]), np.array([6.6, 66.4, -2.4])
    axis = _unit(bottom - top)
    fig.sweep([top - axis * 0.5, top], (0.2, 0.2), "eraser", "head", sides=6)
    fig.sweep([top, bottom], (0.2, 0.2), "pencil", "head", sides=6, cap_start=False, cap_end=False)
    fig.sweep([bottom, bottom + axis * 0.7, bottom + axis * 0.95], [(0.2, 0.2), (0.08, 0.08), (0.0, 0.0)], "graphite",
              "head", sides=6, cap_start=False)


# --------------------------------------------------------------------------- the cap

def _cap(fig: kit.Figure) -> None:
    """A soft scholar's cap with a square board on top, worn askew, and a tassel with a star."""
    # a band tilted up at the back (more hair shows there), then a soft velvet crown that puffs out
    # wider than the head and slumps to her right under the board
    soft = [(0.0, 70.6, -0.7), (0.0, 71.6, -0.55), (-0.05, 71.8, -0.5), (-0.4, 73.0, -0.6), (-0.8, 74.0, -0.6),
            (-0.4, 75.0, -0.5)]
    radii = [(5.55, 5.7), (5.7, 5.85), (5.45, 5.6), (6.5, 6.45), (6.3, 6.1), (4.8, 4.7)]
    fig.sweep(soft, radii, "headgear", "head", sides=18, up=(0, 0.2, 1), cap_start=False, v=(0.0, 1.0))
    axes = tuple(tuple(BOARD_R[:, k]) for k in range(3))
    fig.box(BOARD_C, (BOARD_HALF, 0.38, BOARD_HALF), "brim", "head", axes=axes)
    fig.ball(_board_point(0.0, 0.46, 0.0), 0.55, "gold", "head", sides=6, squash=(1.0, 0.5, 1.0), upto=1)   # button
    tassel = fig.chain_skin("head", "tassel")
    top = np.array(TASSEL_TOP)
    with fig.no_outline():
        cord = [_board_point(0.0, 0.48, 0.0), _board_point(-BOARD_HALF * 0.6, 0.46, 1.2),
                _board_point(-BOARD_HALF + 0.1, 0.44, 1.8), top + (0.0, -0.2, 0.0)]
        fig.sweep(cord, (0.12, 0.12), "gold", "head", sides=3, upto=1)
        fig.sweep([top, top - (0.0, 2.2, 0.0)], (0.1, 0.1), "gold", tassel, sides=3, upto=1)
    knot = top - (0.0, 2.4, 0.0)
    fig.ball(knot, 0.38, "gold", tassel, sides=6, upto=1)
    fig.sweep([knot, knot - (0.0, 0.4, 0.0), knot - (0.0, 1.8, 0.0)], [(0.3, 0.3), (0.42, 0.42), (0.62, 0.62)],
              "sash", tassel, sides=6, cap_start=False, upto=1)                                 # the tassel threads
    _star(fig, top - (0.0, TASSEL_LEN - 0.3, 0.0), 1.15, 0.42, "charm", tassel, facing=(-0.5, 0.0, 1.0), upto=2)


# --------------------------------------------------------------------------- face

def _spectacles(fig: kit.Figure) -> None:
    """Big round gold rims in front of the eyes, a bridge, arms back to the ears and a glint."""
    if fig.lod > 1:
        return
    n = fig.pick(14, 8, 0)
    inner, outer = {}, {}
    with fig.no_outline():
        for sgn in (1.0, -1.0):
            c = fig.head_point(sgn * 27.0, 66.2, 0.75)
            f = _unit((sgn * math.sin(math.radians(16.0)), 0.0, math.cos(math.radians(16.0))))
            side = _unit(np.cross((0.0, 1.0, 0.0), f))
            ring = [c + side * math.cos(2 * math.pi * k / n) * 1.75 + np.array([0, 1, 0]) * math.sin(
                2 * math.pi * k / n) * 1.6 for k in range(n + 1)]
            fig.sweep(ring, (0.13, 0.13), "gold", "head", sides=4, up=tuple(f), cap_start=False, cap_end=False)
            pick = sorted(ring[:-1], key=lambda p: sgn * p[0])
            inner[sgn], outer[sgn] = pick[0], pick[-1]
            if fig.lod == 0:
                fig.sweep([outer[sgn], fig.head_point(sgn * 64.0, 66.8, 0.45), fig.head_point(sgn * 88.0, 66.8, 0.3)],
                          (0.09, 0.09), "gold", "head", sides=3)
                glint = [c + f * 0.08 + side * (0.55 * sgn) + np.array([0, 0.95, 0]),
                         c + f * 0.08 + side * (1.15 * sgn) + np.array([0, 0.3, 0])]
                fig.sweep(glint, (0.13, 0.03), "glint", "head", sides=4, up=tuple(f))
        mid = (inner[1.0] + inner[-1.0]) / 2.0 + (0.0, 0.3, 0.3)
        fig.sweep([inner[1.0], mid, inner[-1.0]], (0.11, 0.11), "gold", "head", sides=3)


# --------------------------------------------------------------------------- robe and mantle

def _robe(fig: kit.Figure) -> None:
    fig.shell("torso", 41.5, 58.9, "extra_a", offset=0.28, sides=16)                      # the bodice
    fig.skirt(ROBE, columns=22, hem=lambda az: 0.9 * (1.0 - math.cos(math.radians(az))) / 2.0, under="lining")
    fig.shell("torso", 43.6, 46.6, "sash", offset=1.0, sides=16)                           # the sash
    collar = [fig.ring((0, 59.0, 0.1), 5.0, 3.4, 0.0, ("chest", "neck", 0.9)),
              fig.ring((0, 60.6, 0.25), 2.9, 2.75, 0.5, ("chest", "neck", 0.5)),
              fig.ring((0, 62.2, 0.35), 2.75, 2.65, 1.0, ("neck", "chest", 0.7))]
    fig.tube(collar, 14, (0, 1, 0), (0, 0, 1), "extra_b", cap_end="lining")
    for side, _ in fig.sides:
        fig.shell(f"arm_{side}", 5.4, 23.0, "sleeve", offset=lambda s: 0.35 + 0.55 * s * s, sides=10)
        fig.shell(f"arm_{side}", 21.6, 26.8, "extra_b", offset=lambda s: 0.95 + 0.8 * s, sides=10, cap_hi="lining")
    for side, sgn in fig.sides:                                                             # the stockings and the shoes
        fig.leg(side, lo=3.8, hi=12.0)
        fig.foot(side)
        fig.box((sgn * kit.HIP_X, 2.6, 4.6), (0.75, 0.55, 0.16), "gold", f"foot_{side}",
                axes=((1, 0, 0), (0, 0.55, 0.83), (0, -0.83, 0.55)), upto=0)


def _mantle(fig: kit.Figure) -> None:
    """A short round mantle over the shoulders, scalloped at the hem, two-sided."""
    n = fig.pick(24, 14, 9)
    profile = [(59.9, 5.5, 4.0, 0.1), (58.6, 8.5, 5.0, 0.1), (55.6, 10.5, 6.6, 0.2), (52.4, 11.2, 7.4, 0.2)]
    rows = []
    for i, (y, rs, rf, z) in enumerate(profile):
        s = i / (len(profile) - 1)
        points = []
        for k in range(n):
            a = math.radians(360.0 * k / n)
            drop = s * 0.9 * abs(math.sin(a * 4.0)) ** 0.5
            points.append((rs * math.sin(a), y - drop, z + rf * math.cos(a)))
        rows.append((s, points))
    fig.grid(rows, "cloak", "chest", outward=(0.0, 50.0, 0.0), back_rect="lining", closed=True)
    fig.box((0.0, 59.5, 4.35), (0.75, 0.75, 0.3), "gold", "chest", upto=1)                  # the clasp: a star
    _star(fig, (0.0, 59.5, 4.75), 0.85, 0.25, "charm", "chest", upto=0)


def _hood(fig: kit.Figure) -> None:
    """The academic hood: a pointed team-colour flap down her back over the mantle."""
    skin = fig.chain_skin("chest", "hood")
    rows = []
    heights = (58.8, 55.0, 51.0, 47.0, 42.0)
    for i, y in enumerate(heights):
        s = i / (len(heights) - 1)
        hw = 5.2 * (1.0 - s) ** 0.8 + 0.15
        points = []
        for k in range(5):
            t = -1.0 + 2.0 * k / 4
            x = hw * t
            z = -6.0 - 1.9 * math.sin(math.pi * min(s * 1.7, 1.0)) - 0.6 * s + 0.4 * abs(t) * (1 - s)
            points.append((x, y + 1.6 * (1.0 - abs(t)) * (s < 0.01), z))
        rows.append((s, points))
    fig.grid(rows, "torso", skin, outward=(0.0, 50.0, 0.0), back_rect="lining")


# --------------------------------------------------------------------------- her instruments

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
    # the strap: a slanted loop from her left shoulder (under the mantle) to the bag at her right hip
    n = fig.pick(16, 10, 0)
    if n:
        pts = []
        for k in range(n + 1):
            th = math.radians(36.0 - (36.0 + 216.0) * k / n)
            y = 49.0 + 10.0 * math.sin(th)
            r = _robe_radius(fig, math.degrees(th), y) + (1.4 if 43.0 < y < 47.5 else 0.35)
            pts.append((r * math.sin(th), y, r * math.cos(th)))
        fig.sweep(pts, (0.55, 0.16), "strap", _strap_skin(fig), sides=4, up=(0, 0, 1), upto=1)
    bag = "satchel"
    fig.box((-10.5, 36.0, 0.6), (1.4, 3.0, 3.4), "leather", bag)
    fig.box((-11.0, 37.4, 0.6), (1.05, 1.7, 3.5), "strap", bag, upto=1)                    # the flap
    fig.box((-12.0, 36.6, 0.6), (0.12, 0.45, 0.4), "gold", bag, upto=0)                    # buckle
    for base, top, r in (((-10.0, 37.0, -1.8), (-10.9, 44.2, -3.2), 0.7), ((-10.2, 37.0, -0.4), (-10.6, 43.0, -0.7), 0.6),
                         ((-10.4, 37.0, 1.2), (-10.2, 41.8, 1.9), 0.5)):
        base, top = np.array(base), np.array(top)
        fig.sweep([base, top], (r, r), "chart", bag, sides=7, upto=1)                       # rolled star charts
        fig.sweep([base + (top - base) * 0.62, base + (top - base) * 0.7], (r + 0.06, r + 0.06), "sash", bag,
                  sides=7, upto=0)                                                          # their ribbons


def _astrolabe(fig: kit.Figure) -> None:
    """A gold astrolabe on a short chain at the front of the sash, facing out."""
    skin = "astrolabe"
    c = np.array(ASTRO_C)
    with fig.no_outline():
        fig.sweep([np.array(ASTRO_TOP), c + (0, 1.9, 0)], (0.1, 0.1), "gold", skin, sides=3, upto=1)
    fig.ball(c + (0, 1.95, -0.05), 0.35, "gold", skin, sides=5, upto=0)
    fig.sweep([c + (0, 0, -0.18), c + (0, 0, 0.18)], (1.75, 1.75), "brass", skin, sides=14, up=(0, 1, 0), upto=1)
    fig.disc(c + (0, 0, 0.19), 0.0, 1.6, "extra_c", skin, normal=(0, 0, 1), front=(0, 1, 0), sides=14, upto=1)


def _telescope(fig: kit.Figure) -> None:
    """A brass spyglass slung in the sash behind her left hip, three drawn sections."""
    a, b = np.array([5.8, 46.4, -5.0]), np.array([8.2, 33.2, -6.6])
    axis = _unit(b - a)
    sections = ((0.0, 0.42, 0.62, "extra_b"), (0.40, 0.72, 0.52, "brass"), (0.70, 1.0, 0.42, "gold"))
    length = float(np.linalg.norm(b - a))
    for t0, t1, r, rect in sections:
        fig.sweep([a + axis * length * t0, a + axis * length * t1], (r, r), rect, "pelvis", sides=8)
    fig.sweep([a - axis * 0.2, a + axis * 0.5], (0.72, 0.72), "gold", "pelvis", sides=8, upto=1)    # eyepiece ring


def _sash_tails(fig: kit.Figure) -> None:
    skin = fig.chain_skin("pelvis", "sash")
    top = np.array(SASH_TOP)
    fig.ball(top, 0.9, "sash", "pelvis", sides=6, squash=(0.8, 1.0, 0.8), upto=1)              # the knot
    for dz, length in ((-0.6, 1.0), (0.7, 0.82)):
        path = [top + (0.3, -0.4, dz), top + (0.9, -6.0 * length, dz * 1.3), np.array(SASH_TIP) + (0.0, 13.6 * (1 - length), dz)]
        fig.lock(path, 2.4, 0.4, skin, rect="sash", sides=4, up=(1, 0, 0), root=1.0)


def build(fig: kit.Figure) -> None:
    fig.torso(lo=41.0)
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.hand(side, cut=GLOVE_CUT)
    fig.hair_cap(thick=0.55, hairline=70.6, temple=56.0, ear=76.0, nape=63.2, flare=0.6)
    _bangs(fig)
    _bob(fig)
    _ahoge(fig)
    _side_tail(fig)
    _pencil(fig)
    _cap(fig)
    _spectacles(fig)
    _robe(fig)
    _mantle(fig)
    _hood(fig)
    _satchel(fig)
    _astrolabe(fig)
    _telescope(fig)
    _sash_tails(fig)


# --------------------------------------------------------------------------- texture

def _constellations(rng, u, v, aspect: float, count: int, size: float, v_range=(0.1, 0.8)):
    """(lines, stars, bright stars) masks: little star figures joined by thin lines."""
    lines, stars, bright = (np.zeros_like(u) for _ in range(3))
    for _ in range(count):
        cu, cv = rng.uniform(0.05, 0.95), rng.uniform(*v_range)
        pts = [(cu, cv)]
        for _ in range(int(rng.integers(3, 6))):
            du, dv = rng.uniform(-1.0, 1.0, 2) * size
            pts.append((float(np.clip(pts[-1][0] + du, 0.02, 0.98)), float(np.clip(pts[-1][1] + dv * aspect, 0.02, 0.92))))
        for a, b in itertools.pairwise(pts):
            lines = np.maximum(lines, P.segment(u, v, a, b, size * 0.07, aspect))
        for i, (su, sv) in enumerate(pts):
            mask = P.disc(u, v, su, sv, size * (0.16 if i == 0 else 0.11), size * (0.16 if i == 0 else 0.11) * aspect)
            stars = np.maximum(stars, mask)
            if i == 0:
                bright = np.maximum(bright, P.star(u, v, su, sv, size * 0.42, aspect))
    return lines, stars, bright


def _embroider(img, rng, u, v, aspect, count, size, v_range=(0.1, 0.8), keep=None):
    """Gold constellations stitched on white cloth; `keep` masks where they may go."""
    lines, stars, bright = _constellations(rng, u, v, aspect, count, size, v_range)
    keep = np.ones_like(u) if keep is None else keep
    img = P.mix(img, GOLD_DARK, lines * keep)
    img = P.mix(img, GOLD, np.maximum(stars, bright) * keep)
    return img, bright * keep


def _paint_robe(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("skirt")
    img = P.mix(P.flat(u, CLOTH), CLOTH_SHADE, P.folds(rng, u, v, 14, depth=0.9))
    width = 0.035 + 0.05 * v ** 1.2                                  # the front panel widens to the hem
    panel = np.abs(u - 0.25) < width
    trim = (np.abs(u - 0.25) < width + 0.012) & ~panel
    hem = P.band(v, 0.86, 0.9) + P.band(v, 0.93, 0.96)
    keep = (1.0 - (np.abs(u - 0.25) < width + 0.03)) * P.band(v, 0.0, 0.84)
    img, bright = _embroider(img, rng, u, v, canvas.aspect("skirt"), 14, 0.06, (0.08, 0.78), keep)
    img = P.mix(img, TEAM_LIGHT, panel)
    img = P.mix(img, TEAM_DARK, panel & P.stripes(u * 4.0, 7, 0.3).astype(bool) & (v > 0.4))
    stars = sum(P.star(u, v, 0.25, row, 0.022, canvas.aspect("skirt")) for row in np.arange(0.1, 0.82, 0.11)) * panel
    img = P.mix(img, GOLD, np.clip(stars + trim + hem, 0.0, 1.0))
    canvas.put("skirt", img, spec=0.04)
    canvas.set_spec("skirt", np.clip(trim + hem, 0.0, 1.0), 0.5)
    canvas.set_glow("skirt", bright, 0.5)
    canvas.set_team("skirt", panel * (1.0 - np.clip(stars + hem, 0.0, 1.0)))


def _paint_bodice(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("extra_a")
    img = P.mix(P.flat(u, CLOTH), CLOTH_SHADE, P.band(np.abs(u - 0.5), 0.3, 0.5))
    plastron = np.abs(u - 0.5) < 0.075 + 0.02 * v
    img, _ = _embroider(img, rng, u, v, canvas.aspect("extra_a"), 4, 0.07, (0.15, 0.8),
                        (np.abs(u - 0.5) > 0.14) * (np.abs(u - 0.5) < 0.3))
    img = P.mix(img, TEAM_LIGHT, plastron)
    img = P.mix(img, GOLD, (np.abs(u - 0.5) < 0.09 + 0.02 * v) & ~plastron)
    buttons = sum(P.disc(u, v, 0.5, row, 0.022, 0.022) for row in np.arange(0.1, 0.92, 0.12))
    img = P.mix(img, GOLD, buttons)
    img = P.mix(img, GOLD, P.band(v, 0.0, 0.04))
    canvas.put("extra_a", img)
    canvas.set_spec("extra_a", buttons, 0.6)
    canvas.set_team("extra_a", plastron * (1.0 - buttons))


def _paint_sleeves(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("sleeve")
    img = P.mix(P.flat(u, CLOTH), CLOTH_SHADE, P.band(np.abs(u - 0.5), 0.32, 0.5))
    img, _ = _embroider(img, rng, u, v, canvas.aspect("sleeve"), 3, 0.11, (0.15, 0.8))
    canvas.put("sleeve", img)
    u, v = canvas.uv("extra_b")                                         # turned-back cuffs; the spyglass tube
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_DARK, P.band(np.abs(u - 0.5), 0.32, 0.5))
    edge = P.band(v, 0.0, 0.1) + P.band(v, 0.86, 1.0)
    img = P.mix(img, GOLD, edge)
    img = P.mix(img, GOLD, P.star(u, v, 0.5, 0.48, 0.09, canvas.aspect("extra_b")))
    canvas.put("extra_b", img)
    canvas.set_team("extra_b", (1.0 - edge) * (1.0 - P.star(u, v, 0.5, 0.48, 0.09, canvas.aspect("extra_b"))))


def _paint_mantle(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("cloak")
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_DARK, P.folds(rng, u, v, 10, depth=0.5))
    edge = P.band(v, 0.88, 1.0) + P.band(v, 0.0, 0.05)
    lines, stars, bright = _constellations(rng, u, v, canvas.aspect("cloak"), 6, 0.1, (0.2, 0.7))
    marks = np.clip(edge + stars + bright, 0.0, 1.0)
    canvas.put("cloak", img)
    canvas.set_team("cloak", 1.0 - np.clip(marks + lines, 0.0, 1.0))
    canvas.px("cloak")[...] = P.mix(P.mix(canvas.px("cloak"), CLOTH_LIGHT, lines * (1.0 - marks)), GOLD, marks)
    canvas.set_spec("cloak", edge, 0.5)
    # the hood ('torso' rect: the body under the bodice never shows): team, gold chevron edges
    u, v = canvas.uv("torso")
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_DARK, P.band(np.abs(u - 0.5), 0.36, 0.5))
    edge = P.band(np.abs(u - 0.5), 0.42, 0.5) + P.band(v, 0.0, 0.07)
    star = P.star(u, v, 0.5, 0.5, 0.16, canvas.aspect("torso"))
    canvas.put("torso", P.mix(img, GOLD, np.clip(edge + star, 0.0, 1.0)))
    canvas.set_team("torso", (1.0 - np.clip(edge + star, 0.0, 1.0)))


def _paint_cap(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("headgear")                                         # soft cap: team, gold band at the brow
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_DARK, P.folds(rng, u, v, 8, depth=0.7))
    band = P.band(v, 0.0, 0.22)
    canvas.put("headgear", P.mix(P.mix(img, CLOTH, band), GOLD, P.band(v, 0.0, 0.04) + P.band(v, 0.18, 0.22)))
    canvas.set_team("headgear", 1.0 - band)
    u, v = canvas.uv("brim")                                             # the board: team, a gold border, a star
    img = P.flat(u, TEAM_LIGHT)
    border = 1.0 - P.band(u, 0.07, 0.93) * P.band(v, 0.07, 0.93)
    star = P.star(u, v, 0.5, 0.5, 0.22)
    lines, stars, _ = _constellations(rng, u, v, 1.0, 2, 0.14, (0.2, 0.8))
    marks = np.clip(border + star + stars * P.band(np.abs(u - 0.5), 0.12, 0.4), 0.0, 1.0)
    canvas.put("brim", P.mix(P.mix(img, CLOTH_LIGHT, lines), GOLD, marks))
    canvas.set_team("brim", 1.0 - np.clip(marks + lines, 0.0, 1.0))
    canvas.set_spec("brim", border, 0.5)


def _paint_details(canvas: P.Canvas) -> None:
    u, v = canvas.uv("extra_c")                                          # astrolabe face, also the collar
    r = np.hypot(u - 0.5, v - 0.5) * 2.0
    img = P.mix(P.flat(u, GOLD), GOLD_DARK, P.band(np.abs(r - 0.55), 0.0, 0.05) + P.band(np.abs(r - 0.85), 0.0, 0.04))
    img = P.mix(img, CLOTH_LIGHT, P.disc(u, v, 0.5, 0.5, 0.18))
    img = P.mix(img, GOLD_DARK, P.segment(u, v, (0.2, 0.62), (0.8, 0.38), 0.03))
    img = P.mix(img, STARLIGHT, P.star(u, v, 0.5, 0.5, 0.12))
    canvas.put("extra_c", img, spec=0.6)
    canvas.set_glow("extra_c", P.star(u, v, 0.5, 0.5, 0.12), 0.6)
    canvas.put("lining", P.flat(canvas.uv("lining")[0], SECOND))


def paint(canvas: P.Canvas, rng) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    glove.paint(canvas, GLOVES)
    P.paint_bands(canvas, "leg", [(0.0, 1.0, CLOTH_LIGHT)])
    u, _ = canvas.uv("leg")
    canvas.px("leg")[...] = P.mix(canvas.px("leg"), CLOTH_SHADE, P.band(np.abs(u - 0.5), 0.36, 0.5))
    u, _ = canvas.uv("foot")                                              # buckled periwinkle shoes
    img = P.mix(P.flat(u, SHOE), P.shade(SHOE), P.band(np.abs(u - 0.5), 0.36, 0.5))
    canvas.put("foot", img)
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=IRIS, iris_light=IRIS_LIGHT,
                                eye_shape="round", eye_size=1.12, pupil="round", brow="raised",
                                brow_colour=HAIR_DARK, mouth="open", lip=(206, 110, 118), blush=0.5,
                                eyeshadow=(226, 200, 236), marks=("freckles",), lash=(72, 52, 112)))
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng)
    _paint_robe(canvas, rng)
    _paint_bodice(canvas, rng)
    _paint_sleeves(canvas, rng)
    _paint_mantle(canvas, rng)
    _paint_cap(canvas, rng)
    _paint_details(canvas)
