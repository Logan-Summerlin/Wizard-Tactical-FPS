"""Moon Priestess (Lantern Wardens): the keeper of the order's night shrine. Graceful,
composed, a little mischievous, with a fox spirit's luck.

A thin pale-gold crescent moon stands upright behind her head like a halo, and a white fox
mask is worn tilted on the right side of her head. Long black hair with a violet sheen: a
straight fringe, two side locks bound with white paper ties, the rest gathered low at the
nape in one long tail tied with a big flat bow (team colour) that swings to her hips. Gold
cat eyes with slit pupils and violet eyeshadow, a small knowing smile. A white wrap-over
robe with a violet under-collar, shrine-maiden sleeves that open into deep pouches hanging
well below the wrists (they sway on joints of their own, team-coloured border and lining), a
broad violet sash with a round mirror at the front and two cords with gold bells, and a wide
pleated ankle-length divided skirt in the team colour over white split-toe socks and
lacquered sandals.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import kit
from . import paint as P
from .rig import Dangle

NAME = "moon_priestess"
TEAM = "wardens"
TITLE = "Moon Priestess"
BLURB = "Keeper of the night shrine: a crescent halo, a fox mask and sleeves that sway like lantern light."
SCHEME_PENDING = True     # not yet in her side's new colours: delete this line when she passes the value rule

BUILD = kit.Build(bust=0.96, waist=0.95, hips=1.0, head=1.03)

HAIR, HAIR_DARK, HAIR_LIGHT = (60, 46, 90), (30, 22, 50), (160, 128, 218)
SKIN, SKIN_SHADE = (255, 228, 208), (240, 188, 176)
WHITE, WHITE_SHADE = (246, 244, 250), (204, 198, 224)
VIOLET, VIOLET_DARK = (128, 84, 176), (84, 52, 124)
GOLD, GOLD_PALE = (226, 188, 104), (250, 228, 160)
INK = (34, 28, 44)

SWATCHES = {
    "white": WHITE,
    "violet": VIOLET,
    "gold": P.Swatch(GOLD, spec=0.6),
    "moon": P.Swatch(GOLD_PALE, spec=0.3, illum=0.55),
    "team": P.Swatch((0, 0, 0), team=True),
    "silver": P.Swatch((214, 222, 240), spec=0.8, illum=0.25),
    "ink": INK,
    "paper": (252, 250, 244),
}

ARM_Y = 58.0
# A sleeve, shoulder to cuff: (distance from the body axis, depth of the pouch under the arm, half-depth front
# to back, radius over the arm).
SLEEVE = ((5.6, 3.6, 2.7, 2.6), (9.0, 7.0, 2.9, 2.6), (12.5, 10.6, 3.1, 2.5), (16.0, 13.0, 3.2, 2.4),
          (20.0, 13.5, 3.3, 2.4), (24.5, 13.9, 3.3, 2.3), (28.8, 13.6, 3.3, 2.3))
SLEEVE_BORDER = 3.0           # inches of team colour along the bottom of the sleeve
CUFF_OPEN = 55.0              # the cuff is sewn shut below this height: the pouch

TAIL = ((0.0, 63.0, -5.0), (0.0, 54.5, -6.6), (0.0, 46.0, -7.4))
TAIL_TIP = (0.0, 37.5, -8.0)

JOINTS = [
    ("tail_1", "head", TAIL[0], Dangle(stiffness=50.0, damping=5.0, hang=0.85, limit=45.0)),
    ("tail_2", "tail_1", TAIL[1], Dangle(stiffness=40.0, damping=4.5, hang=0.9, limit=40.0)),
    ("tail_3", "tail_2", TAIL[2], Dangle(tip=TAIL_TIP, stiffness=35.0, damping=4.0, hang=0.9, limit=40.0)),
    ("lock_l", "head", (4.9, 61.8, 2.0), Dangle(tip=(5.2, 53.5, 4.6), stiffness=60.0, damping=6.0, hang=0.7,
                                                limit=30.0)),
    ("lock_r", "head", (-4.9, 61.8, 2.0), Dangle(tip=(-5.2, 53.5, 4.6), stiffness=60.0, damping=6.0, hang=0.7,
                                                 limit=30.0)),
    ("sleeve_up_l", "upper_arm_l", (12.5, 56.5, 0.0), Dangle(tip=(12.5, 46.0, 0.0), stiffness=60.0, damping=5.0,
                                                             hang=0.85, limit=50.0, radius=3.6)),
    ("sleeve_lo_l", "forearm_l", (24.0, 56.5, 0.0), Dangle(tip=(24.0, 44.5, 0.0), stiffness=50.0, damping=4.5,
                                                           hang=0.9, limit=55.0, radius=3.6)),
    ("sleeve_up_r", "upper_arm_r", (-12.5, 56.5, 0.0), Dangle(tip=(-12.5, 46.0, 0.0), stiffness=60.0, damping=5.0,
                                                              hang=0.85, limit=50.0, radius=3.6)),
    ("sleeve_lo_r", "forearm_r", (-24.0, 56.5, 0.0), Dangle(tip=(-24.0, 44.5, 0.0), stiffness=50.0, damping=4.5,
                                                            hang=0.9, limit=55.0, radius=3.6)),
    ("cord_l", "pelvis", (1.2, 43.0, 5.4), Dangle(tip=(2.0, 33.5, 8.4), stiffness=55.0, damping=4.5, hang=0.8,
                                                  limit=45.0)),
    ("cord_r", "pelvis", (-1.2, 43.0, 5.4), Dangle(tip=(-2.4, 35.0, 8.0), stiffness=55.0, damping=4.5, hang=0.8,
                                                   limit=45.0)),
]

# Composed: the head tilted a little to her right, chin a touch down.
STANCE = {"head": Q.chain(Q.rz(-5.0), Q.rx(2.5))}


# --------------------------------------------------------------------------- helpers

def _unit(v) -> np.ndarray:
    v = np.asarray(v, np.float64)
    return v / np.linalg.norm(v)


def _facing_out(rows, centre) -> bool:
    """Whether fig.grid's own winding of these rows faces away from `centre`."""
    pts = [[np.asarray(p, np.float64) for p in r[1]] for r in rows]
    total = 0.0
    for r in range(len(pts) - 1):
        for c in range(len(pts[r]) - 1):
            a, d, e = pts[r][c], pts[r + 1][c], pts[r + 1][c + 1]
            total += float(np.cross(d - a, e - a) @ ((a + d + e) / 3.0 - centre))
    return total > 0.0


def _inward_grid(fig: kit.Figure, rows, rect: str, skin, centre, upto: int = 2) -> None:
    """A sheet that faces toward `centre` (a lining seen from inside)."""
    if _facing_out(rows, np.asarray(centre, np.float64)):
        rows = [(v, list(reversed(points))) for v, points in rows]
    fig.grid(rows, rect, skin, upto=upto)


def _ellipsoid(fig: kit.Figure, centre, front, up, radii, rect: str, skin, sides: int = 10, upto: int = 2) -> None:
    """An ellipsoid turned freely: its poles on the `front` axis (v = 0 at the front pole), u
    starting at `up` and turning toward front x up."""
    c = np.asarray(centre, np.float64)
    a = _unit(front)
    b = _unit(np.asarray(up, np.float64) - a * (a @ np.asarray(up, np.float64)))
    s = np.cross(a, b)
    n = fig.pick(sides, max(6, sides - 4), 5)
    stacks = 6
    rows = []
    for i in range(stacks + 1):
        phi = math.pi * i / stacks
        ring = []
        for k in range(n):
            th = 2.0 * math.pi * k / n
            ring.append(c + a * radii[0] * math.cos(phi)
                        + (b * radii[1] * math.cos(th) + s * radii[2] * math.sin(th)) * math.sin(phi))
        rows.append((i / stacks, ring))
    fig.grid(rows, rect, skin, outward=c, closed=True, smooth_angle=80.0, upto=upto)


# --------------------------------------------------------------------------- sleeves

def _sleeve_profile(x: float, sgn: float, drop: float, half: float, r: float) -> list:
    """One ring of a sleeve at distance x: round over the arm, a flat pouch below it. The
    columns from 5 to 9 are the bottom border (SLEEVE_BORDER above the lowest point)."""
    yb = ARM_Y - drop
    h = float(np.clip(drop - r - 0.3, 0.4, SLEEVE_BORDER))
    yz = [(ARM_Y, -half), (ARM_Y + 0.72 * r, -0.72 * half), (ARM_Y + r, 0.0), (ARM_Y + 0.72 * r, 0.72 * half),
          (ARM_Y, half), (yb + h, 0.97 * half), (yb + 0.25 * h, 0.86 * half), (yb, 0.0), (yb + 0.25 * h, -0.86 * half),
          (yb + h, -0.97 * half)]
    return [np.array([sgn * x, y, z]) for y, z in yz]


def _sleeve_skin(fig: kit.Figure, side: str):
    """Over the arm the sleeve follows the arm; the pouch below hangs from its own joints."""
    upper, fore = f"upper_arm_{side}", f"forearm_{side}"

    def skin(p):
        x, y = abs(float(p[0])), float(p[1])
        bone = upper if x < 18.5 else fore
        hang = float(np.clip((56.6 - y) / 5.0, 0.0, 1.0))
        if hang <= 0.0:
            return fig.skin(fore, upper, float(np.clip((x - 16.5) / 4.0, 0.0, 1.0)))
        return fig.skin(f"sleeve_{'up' if x < 18.5 else 'lo'}_{side}", bone, hang)
    return skin


def _sleeve(fig: kit.Figure, side: str, sgn: float) -> None:
    skin = _sleeve_skin(fig, side)
    rows = [(i / (len(SLEEVE) - 1), _sleeve_profile(x, sgn, d, h, r)) for i, (x, d, h, r) in enumerate(SLEEVE)]
    mid = (sgn * 17.0, ARM_Y - 6.0, 0.0)
    fig.grid(rows, "sleeve", skin, outward=mid, closed=True)
    # the lining, seen through the cuff
    lining = [(i, [p + (np.array([p[0], ARM_Y - 6.0, 0.0]) - p) * np.array([0.0, 0.03, 0.05]) for p in pts])
              for i, pts in rows[-2:]]
    _inward_grid(fig, [(v, pts + [pts[0]]) for v, pts in lining], "team", skin, mid, upto=1)
    # the cuff sewn shut below the opening: white, then the border
    x, _, half, _ = SLEEVE[-1]
    ring = rows[-1][1]
    top = [np.array([sgn * x, CUFF_OPEN, z]) for z in (-half, 0.0, half)]
    border = [ring[9], np.array([sgn * x, ring[5][1], 0.0]), ring[5]]
    low = [ring[8], ring[7], ring[6]]
    out = (sgn * (x - 6.0), CUFF_OPEN - 4.0, 0.0)
    fig.grid([(0.0, top), (1.0, border)], "white", skin, outward=out)
    fig.grid([(0.0, border), (1.0, low)], "team", skin, outward=out)


# --------------------------------------------------------------------------- hair and headgear

def _fringe(fig: kit.Figure) -> None:
    """A straight-cut fringe: one sheet over the forehead, its hem cut in small points."""
    cols = fig.pick(15, 11, 7)
    rows = []
    for v, y, out in ((0.4, 72.3, 0.6), (0.52, 70.8, 0.72), (0.62, 69.4, 0.62), (0.72, 68.1, 0.45)):
        points = []
        for k in range(cols):
            az = -64.0 + 128.0 * k / (cols - 1)
            yy = y
            if v > 0.7:
                yy = y - (0.45 if k % 2 else 0.0) - 1.6 * (abs(az) / 64.0) ** 3
            points.append(fig.head_point(az, yy, out + 0.25 * (abs(az) / 64.0)))
        rows.append((v, points))
    fig.grid(rows, "hair", "head", outward=kit.HEAD_CENTRE)


def _side_locks(fig: kit.Figure) -> None:
    for side, sgn in fig.sides:
        skin = fig.chain_skin("head", f"lock_{side}")
        path = [fig.head_point(sgn * 70, 70.0, 0.5), fig.head_point(sgn * 78, 66.5, 0.9), (sgn * 5.0, 62.5, 2.3),
                (sgn * 5.15, 59.5, 3.2), (sgn * 5.25, 56.5, 4.2), (sgn * 5.3, 53.2, 4.8)]
        fig.lock(path, 2.5, 1.0, skin, sides=5, root=0.75, up=(0, 0, 1))
        tie = [np.array((sgn * 5.1, 60.3, 2.95)), np.array((sgn * 5.15, 59.4, 3.3))]
        fig.sweep(tie, (1.0, 0.62), "paper", skin, sides=8, up=(0, 0, 1), upto=1)


def _back_hair(fig: kit.Figure) -> None:
    """Chunky locks from the crown down to the nape, where everything is gathered."""
    nape = np.array(TAIL[0]) + (0.0, 0.2, 0.2)
    for az in (110, 145, 180, 215, 250):
        root = fig.head_point(az, 72.0, 0.55)
        mid = fig.head_point(180.0 + (az - 180.0) * 0.75, 68.2, 0.95)
        low = fig.head_point(180.0 + (az - 180.0) * 0.4, 65.0, 0.8)
        fig.lock([root, mid, low, nape], 3.4, 1.2, "head", sides=5, root=0.8, up=(0, 1, 0), upto=1)


def _tail(fig: kit.Figure) -> None:
    skin = fig.chain_skin("tail_1", "tail_2", "tail_3")
    path = [np.array(TAIL[0]) + (0, 0.6, 0.4), np.array(TAIL[0]) + (0, -2.0, -0.6), (0.0, 58.0, -6.4), TAIL[1],
            (0.0, 50.0, -7.1), TAIL[2], (0.0, 41.5, -7.8), TAIL_TIP]
    fig.lock(path, 5.0, 2.6, skin, sides=7, root=0.55, up=(0, 0, -1), v=(0.05, 1.0))
    # two thinner strands along its sides
    for sgn in (1.0, -1.0):
        strand = [np.array(p, np.float64) + (sgn * 1.6 * s, 0.0, 0.3) for p, s in
                  zip((TAIL[0], (0.0, 58.0, -6.4), TAIL[1], (0.0, 50.0, -7.1), TAIL[2], (0.0, 43.0, -7.6)),
                      (0.6, 1.0, 1.1, 1.0, 0.8, 0.5))]
        fig.lock(strand, 2.2, 1.4, skin, sides=5, root=0.6, up=(0, 0, -1), upto=1)


def _bow(fig: kit.Figure) -> None:
    """A big flat bow at the nape, in the team colour, its ribbons on the tail."""
    c = np.array(TAIL[0]) + (0.0, 0.2, -1.2)
    for sgn in (1.0, -1.0):
        _ellipsoid(fig, c + (sgn * 2.7, 0.5, -0.1), (sgn, 0.25, 0.0), (0, 0, -1), (2.6, 0.5, 1.5), "team", "head",
                   sides=8)
    fig.ball(c, 0.95, "team", "head", sides=8, squash=(1.0, 1.0, 0.8))
    skin = fig.chain_skin("tail_1", "tail_2")
    for sgn in (1.0, -1.0):
        path = [c + (sgn * 0.5, -0.5, -0.4), c + (sgn * 1.6, -3.5, -0.7), c + (sgn * 2.2, -7.0, -0.9),
                c + (sgn * 2.4, -9.5, -0.8)]
        fig.sweep(path, [(0.8, 0.2), (0.9, 0.2), (0.95, 0.2), (0.6, 0.15)], "team", skin, sides=4, upto=1)


def _crescent(fig: kit.Figure) -> None:
    """The crescent moon behind her head: a thin blade, widest at the upper left."""
    c = np.array([0.5, 70.6, -7.4])
    radius = 8.8
    n = fig.pick(19, 23, 25)
    path, radii = [], []
    for i in range(n):
        t = i / (n - 1)
        phi = math.radians(232.0 - 252.0 * t)
        path.append(c + radius * np.array([math.cos(phi), math.sin(phi), 0.0]))
        w = 1.7 * math.sin(math.pi * t ** 0.8) ** 0.9
        radii.append((max(w, 0.04), 0.32 if 0.0 < t < 1.0 else 0.0))
    fig.sweep(path, radii, "moon", "head", sides=6, up=(0, 0, 1), cap_start=False, cap_end=False)


def _fox_mask(fig: kit.Figure) -> None:
    """A white fox mask worn tilted on the right side of the head."""
    front = _unit((-0.65, 0.3, 0.75))
    up = _unit(np.array([0.35, 1.0, -0.15]))
    up = _unit(up - front * (front @ up))
    side = np.cross(front, up)
    c = fig.head_point(-80.0, 71.0, 1.6)
    _ellipsoid(fig, c, front, up, (1.1, 2.7, 2.3), "extra_b", "head", sides=10)
    snout = [c + front * 0.6 - up * 0.7, c + front * 1.8 - up * 1.1, c + front * 2.9 - up * 1.35]
    fig.sweep(snout, [(1.2, 0.9), (0.7, 0.55), (0.25, 0.22)], "white", "head", sides=6, up=up, cap_start=False)
    fig.ball(snout[-1] + front * 0.12, 0.25, "ink", "head", sides=6, upto=1)
    for sgn in (1.0, -1.0):
        base = c + up * 1.9 + side * sgn * 1.2 + front * 0.1
        ear = [base, base + up * 1.0 + side * sgn * 0.4, base + up * 1.9 + side * sgn * 0.6 - front * 0.1]
        fig.sweep(ear, [(1.25, 0.4), (0.75, 0.3), (0.0, 0.0)], "white", "head", sides=4, up=front, upto=1)


# --------------------------------------------------------------------------- outfit

def _skirt(fig: kit.Figure) -> None:
    """The wide pleated divided skirt: real pleats, pinched between the legs toward the hem."""
    rows_in = ((46.6, 5.4, 4.2, 0.3), (43.0, 5.85, 4.45, 0.2), (40.0, 7.3, 5.5, 0.1), (36.0, 8.9, 6.7, 0.0),
               (29.0, 10.4, 7.8, 0.0), (21.0, 11.5, 8.6, 0.0), (12.0, 12.4, 9.2, 0.0), (4.2, 12.9, 9.6, 0.0))
    n = fig.pick(40, 24, 12)
    skin = fig.hang_skin()
    grid = []
    y_top, y_hem = rows_in[0][0], rows_in[-1][0]
    for y, rs, rf, z in rows_in:
        s = (y_top - y) / (y_top - y_hem)
        points = []
        for k in range(n):
            az = -90.0 + 360.0 * k / n
            a = math.radians(az)
            pleat = 1.0 + (0.05 if k % 2 else -0.02) * min(1.0, s * 3.0)
            split = 1.0 - 0.16 * s * s * math.exp(-((abs(az) if abs(az) < 90 else 180.0 - abs(az)) / 14.0) ** 2)
            r = pleat * split
            points.append((rs * r * math.sin(a), y, z + rf * r * math.cos(a)))
        grid.append((s, points))
    fig.grid(grid, "skirt", skin, outward=(0.0, 25.0, 0.0), closed=True)
    with fig.no_outline():
        fig.disc((0.0, y_hem + 0.6, 0.0), 0.05, 9.2, "ink", skin, normal=(0, -1, 0), squash=12.6 / 9.4)


def _robe(fig: kit.Figure) -> None:
    fig.shell("torso", 43.5, 60.4, "torso", offset=0.25, sides=14, cap_hi="skin")
    # the wrap-over collar: violet under-collar, white collar over it, left panel over the right
    for sgn, top in ((1.0, True), (-1.0, False)):
        under, over = [], []
        for y, x in ((60.3, 2.35), (59.0, 2.25), (56.5, 1.35), (53.5, 0.35), (50.5, -0.6), (48.0, -1.3)):
            xx = sgn * x
            rs, rf, zc = fig.radius("torso", y)
            z = zc + rf * math.sqrt(max(0.0, 1.0 - (xx / rs) ** 2))
            under.append(np.array([xx, y, z + 0.5 + (0.12 if top else 0.0)]))
            over.append(np.array([xx + sgn * 0.75, y, z + 0.62 + (0.12 if top else 0.0)]))
        fig.sweep(under, (0.95, 0.24), "violet", "chest", sides=4, up=(0, 0, 1), upto=1)
        fig.sweep(over, (0.75, 0.26), "white", "chest", sides=4, up=(0, 0, 1))
    # the collar standing round the back of the neck
    back = [np.array([2.35 * math.sin(math.radians(a)), 60.5, 0.3 + 2.1 * math.cos(math.radians(a))])
            for a in range(70, 291, 44)]
    fig.sweep(back, (0.25, 0.75), "white", "chest", sides=4, up=(0, 1, 0))


def _sash(fig: kit.Figure) -> None:
    """A broad violet sash, a round mirror at the front, two cords with bells."""
    fig.shell("torso", 41.6, 47.4, "extra_a", offset=lambda s: 0.8 + 0.75 * s, sides=14)
    z = fig.radius("torso", 44.6)[1] + fig.radius("torso", 44.6)[2] + 1.35
    with fig.no_outline():
        fig.disc((0.0, 44.6, z + 0.12), 0.05, 1.45, "silver", "pelvis", normal=(0, 0, 1), front=(0, 1, 0), sides=12,
                 upto=1)
    fig.disc((0.0, 44.6, z), 1.3, 1.9, "gold", "pelvis", normal=(0, 0, 1), front=(0, 1, 0), sides=12)
    for side, sgn in fig.sides:
        joint = fig.pos(f"cord_{side}")
        dangle_tip = fig.rig.dangles[f"cord_{side}"][1]
        skin = fig.chain_skin("pelvis", f"cord_{side}")
        path = [joint + (0, 0.4, -0.3), joint + (dangle_tip - joint) * 0.5 + (0, 0, 0.3), dangle_tip]
        fig.sweep(path, (0.13, 0.13), "violet", skin, sides=4, upto=1)
        fig.ball(dangle_tip, 0.55, "gold", skin, sides=6)
        tassel = [dangle_tip + (0, -0.45, 0), dangle_tip + (0, -1.6, 0.05), dangle_tip + (0, -3.2, 0.1)]
        fig.sweep(tassel, [(0.25, 0.25), (0.42, 0.42), (0.5, 0.5)], "violet", skin, sides=5, cap_end=True, upto=1)


def _charms(fig: kit.Figure) -> None:
    """A string of paper charms hanging from the sash at her right hip."""
    skin = fig.hang_skin()
    a = math.radians(-62.0)
    for i, (y, r) in enumerate(((39.6, 7.75), (36.4, 9.0), (33.2, 9.75))):
        out = np.array([math.sin(a), 0.0, math.cos(a) * 0.76])
        centre = out * (r + 0.35) + (0.0, y, 0.0)
        tilt = _unit(np.array([math.sin(a) * 0.38, 1.0, math.cos(a) * 0.29]))
        across = _unit(np.cross(tilt, out))
        fig.box(centre, (0.55, 1.35, 0.06), "paper", skin, axes=(tuple(across), tuple(tilt), tuple(_unit(out))),
                upto=1)


def _feet(fig: kit.Figure) -> None:
    """White split-toe socks on lacquered sandals."""
    for side, sgn in fig.sides:
        fig.foot(side)
        fig.box((sgn * kit.HIP_X, 0.3, 2.05), (1.55, 0.3, 4.5), "ink", f"foot_{side}")


def build(fig: kit.Figure) -> None:
    fig.neck()
    fig.head()
    for side, sgn in fig.sides:
        fig.arm(side, lo=15.0)
        fig.hand(side)
        _sleeve(fig, side, sgn)
    _feet(fig)
    _robe(fig)
    _sash(fig)
    _skirt(fig)
    _charms(fig)
    fig.hair_cap(thick=fig.pick(0.5, 0.55, 0.8), hairline=70.8, temple=58.0, ear=76.0)
    _fringe(fig)
    _side_locks(fig)
    _back_hair(fig)
    _tail(fig)
    _bow(fig)
    _crescent(fig)
    _fox_mask(fig)


# --------------------------------------------------------------------------- texture

def _paint_robe(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("torso")
    img = P.flat(u, WHITE)
    img = P.mix(img, WHITE_SHADE, P.band(np.abs(u - 0.5), 0.36, 0.5))                   # sides and back in shade
    img = P.mix(img, WHITE_SHADE, P.folds(rng, u, v, 7, depth=0.5, wobble=0.4) * P.band(np.abs(u - 0.5), 0.12, 0.5))
    vee = P.band(np.abs(u - 0.5), 0.0, np.clip(0.09 - 0.25 * v, 0.0, 1.0) + 1e-6)          # the under-robe in the V
    img = P.mix(img, VIOLET_DARK, vee)
    canvas.put("torso", img)


def _paint_sleeve(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("sleeve")
    img = P.flat(u, WHITE)
    img = P.mix(img, WHITE_SHADE, P.folds(rng, u, v, 9, depth=0.6, wobble=0.4))
    img = P.mix(img, WHITE_SHADE, P.band(u, 0.0, 0.1) + P.band(u, 0.9, 1.0))                # the back of the sleeve
    border = P.band(u, 0.5, 0.9)
    img = P.mix(img, GOLD, P.band(u, 0.5, 0.515) + P.band(u, 0.885, 0.9))
    canvas.put("sleeve", img)
    canvas.set_team("sleeve", border)


def _paint_skirt(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("skirt")
    img = P.flat(u, (226, 226, 226))
    img = P.mix(img, (182, 182, 182), P.stripes(u + 0.5 / 40.0, 20, 0.5) * P.band(v, 0.08, 1.0))
    canvas.put("skirt", img)
    canvas.set_team("skirt", np.ones_like(u))
    hem = P.band(v, 0.9, 0.93)
    cu = (u * 10.0) % 1.0                                            # a row of pale crescents above the hem
    aspect = canvas.aspect("skirt") / 10.0
    moons = P.disc(cu, v, 0.5, 0.82, 0.16, 0.16 * aspect) * (1.0 - P.disc(cu, v, 0.58, 0.8, 0.14, 0.14 * aspect))
    hem = np.clip(hem + moons, 0.0, 1.0)
    canvas.px("skirt")[...] = P.mix(canvas.px("skirt"), GOLD_PALE, hem)
    canvas.masks("skirt")[..., 2] *= 1.0 - hem


def _paint_sash(canvas: P.Canvas) -> None:
    u, v = canvas.uv("extra_a")
    img = P.flat(u, VIOLET)
    img = P.mix(img, VIOLET_DARK, P.band(v, 0.0, 0.1) + P.band(v, 0.9, 1.0))
    img = P.mix(img, GOLD, P.band(v, 0.13, 0.17) + P.band(v, 0.83, 0.87))
    cu = (u * 12.0) % 1.0                                             # a row of small gold crescents
    moons = P.disc(cu, v, 0.5, 0.5, 0.3, 0.16) * (1.0 - P.disc(cu, v, 0.64, 0.46, 0.27, 0.15))
    img = P.mix(img, GOLD_PALE, moons)
    canvas.put("extra_a", img)


def _paint_mask(canvas: P.Canvas) -> None:
    u, v = canvas.uv("extra_b")
    um = np.minimum(u, 1.0 - u)                       # distance round from the top meridian
    img = P.flat(u, WHITE)
    img = P.mix(img, WHITE_SHADE, P.band(v, 0.62, 1.0))
    eye = P.disc(um, v, 0.15, 0.3, 0.07, 0.045)
    img = P.mix(img, VIOLET, eye + P.segment(um, v, (0.12, 0.36), (0.26, 0.24), 0.03))
    img = P.mix(img, GOLD, P.disc(um, v, 0.0, 0.34, 0.035, 0.05))
    img = P.mix(img, VIOLET, P.segment(um, v, (0.33, 0.2), (0.42, 0.36), 0.025))
    canvas.put("extra_b", img)


def _paint_limbs(canvas: P.Canvas) -> None:
    P.paint_bands(canvas, "arm", [(0.0, 1.0, WHITE), (0.82, 0.92, VIOLET)])
    u, v = canvas.uv("foot")
    sock = P.flat(u, WHITE)
    sock = P.mix(sock, WHITE_SHADE, P.band(np.abs(u - 0.5), 0.33, 0.5))
    sock = P.mix(sock, INK, P.band(np.abs(u - 0.47), 0.0, 0.015) * P.band(v, 0.78, 1.0))  # the split toe
    strap = P.segment(u, v, (0.47, 0.8), (0.25, 0.55), 0.06) + P.segment(u, v, (0.47, 0.8), (0.72, 0.55), 0.06)
    sock = P.mix(sock, VIOLET, np.clip(strap, 0.0, 1.0))
    canvas.put("foot", sock)


def paint(canvas: P.Canvas, rng) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR, iris=(240, 190, 70),
                                iris_dark=(168, 104, 40), iris_light=(255, 236, 150), eye_shape="cat", pupil="slit",
                                lash=(30, 22, 44), lash_weight=1.15, eyeshadow=(178, 128, 214), brow="soft",
                                brow_colour=(52, 40, 74), mouth="smirk", lip=(168, 84, 124), blush=0.45,
                                blush_colour=(250, 176, 196), hairline=3.6, marks=("mole_r",)))
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng, ring=0.2)
    _paint_limbs(canvas)
    _paint_robe(canvas, rng)
    _paint_sleeve(canvas, rng)
    _paint_skirt(canvas, rng)
    _paint_sash(canvas)
    _paint_mask(canvas)
