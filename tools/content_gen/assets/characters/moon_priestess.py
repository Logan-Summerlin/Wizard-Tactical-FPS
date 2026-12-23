"""Moon Priestess (Lantern Wardens): the keeper of the order's night shrine. Graceful,
composed, a little sly, with a fox spirit's luck. Warden scheme (paint.WARDENS): a white
shrine robe edged in gold, the team's sky blue on the divided skirt, the sleeve borders and
linings and the middle collar, pale blue-silver hair. She carries a staff.

A gold crescent moon stands upright behind her head like a halo and glows softly: her
silhouette. A white fox mask with gold eyes and light-blue markings is worn at the right side of
her head. Very long straight pale blue-silver hair: a blunt fringe, two blunt side locks bound
with paper ties, and a broad curtain down her back gathered at the shoulder blades in a folded
paper tie with gold cords, from where one long tail swings to her hips. Gentle, slightly sly
golden eyes and a soft closed-mouth smile. A white wrap-over shrine robe with three layered
collars (white, team, white with a gold edge), very long hanging sleeves on joints of their own
(team border and lining, gold piping, gold crescent crests, a gold bell on a tassel at each
corner) over pale blue silk gloves, a gold brocade sash with a silver mirror and a light-blue cord, two gold cords with
bells and tassels that dangle at the front, paper talismans at her right hip, a white back board
over the wide pleated ankle-length divided skirt (team colour, gold hem with crescents), white
split-toe socks and pale wooden sandals.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import glove, kit
from . import paint as P
from .rig import Dangle

NAME = "moon_priestess"
TEAM = "wardens"
TITLE = "Moon Priestess"
BLURB = "Keeper of the night shrine: a crescent halo, a fox mask and sleeves that sway like lantern light."
FOCUS = "staff"

BUILD = kit.Build(bust=0.96, waist=0.95, hips=1.0, head=1.03)

W = P.WARDENS
HAIR, HAIR_DARK, HAIR_LIGHT = (204, 214, 240), (136, 148, 200), (248, 250, 255)
SKIN, SKIN_SHADE = (255, 232, 216), (238, 192, 182)
WHITE, WHITE_SHADE, WHITE_LIGHT = W.cloth, W.cloth_shade, W.cloth_light
BLUE, BLUE_SHADE = W.second, W.second_shade
GOLD, GOLD_SHADE = W.trim, W.trim_shade
GOLD_PALE = (252, 230, 156)
INK = (44, 54, 110)                   # her own dark detail: the mask's nose, sandal thongs, glyphs
PAPER = (252, 250, 242)
WOOD = (226, 196, 150)

SWATCHES = {
    "white": WHITE,
    "white_light": WHITE_LIGHT,
    "gold": P.Swatch(GOLD, spec=0.6),
    "moon": P.Swatch(GOLD_PALE, spec=0.3, illum=0.6),
    "team": P.Swatch((0, 0, 0), team=True),
    "silver": P.Swatch((226, 232, 246), spec=0.85, illum=0.3),
    "ink": INK,
    "paper": PAPER,
    "lining": BLUE_SHADE,
    "wood": WOOD,
}
# Pale blue silk gloves with a gold rim and a moonstone set in gold.
GLOVES = glove.Look(BLUE, BLUE_SHADE, WHITE_LIGHT, trim=GOLD, plate=GOLD, gem=GOLD_PALE, seam=GOLD_SHADE, style="silk")

ARM_Y = 58.0
# A sleeve, shoulder to cuff: (distance from the body axis, depth under the arm, half-depth front to back over
# the arm, radius over the arm). The last rows round off the lower corner of the cuff.
SLEEVE = ((5.6, 3.6, 2.7, 2.6), (9.0, 7.4, 2.9, 2.6), (12.5, 11.2, 3.1, 2.5), (16.0, 13.6, 3.2, 2.4),
          (20.0, 14.4, 3.3, 2.4), (24.0, 14.8, 3.3, 2.3), (26.9, 14.3, 3.3, 2.3), (28.8, 12.6, 3.2, 2.3))
SLEEVE_BORDER = 3.0           # inches of team colour along the bottom of the sleeve
CUFF_OPEN = 55.0              # the cuff is sewn shut below this height
BORDER_U = (6.0 / 12.0, 10.0 / 12.0)   # the border's columns in the sleeve rect (see _sleeve_profile)

NAPE = (0.0, 63.0, -5.2)
TIE = (0.0, 51.0, -6.9)       # the paper tie that gathers the back hair
TAIL_MID = (0.0, 42.0, -8.1)
TAIL_TIP = (0.0, 31.0, -9.3)

JOINTS = [
    ("tail_1", "head", NAPE, Dangle(stiffness=55.0, damping=5.5, hang=0.85, limit=35.0)),
    ("tail_2", "tail_1", TIE, Dangle(stiffness=40.0, damping=4.5, hang=0.9, limit=40.0)),
    ("tail_3", "tail_2", TAIL_MID, Dangle(tip=TAIL_TIP, stiffness=35.0, damping=4.0, hang=0.9, limit=40.0)),
    ("lock_l", "head", (5.0, 63.0, 1.9), Dangle(tip=(5.4, 56.0, 3.6), stiffness=60.0, damping=6.0, hang=0.7,
                                                limit=30.0)),
    ("lock_r", "head", (-5.0, 63.0, 1.9), Dangle(tip=(-5.4, 56.0, 3.6), stiffness=60.0, damping=6.0, hang=0.7,
                                                 limit=30.0)),
    ("sleeve_up_l", "upper_arm_l", (12.5, 56.5, 0.0), Dangle(tip=(12.5, 46.0, 0.0), stiffness=60.0, damping=5.0,
                                                             hang=0.85, limit=50.0, radius=3.6)),
    ("sleeve_lo_l", "forearm_l", (24.0, 56.5, 0.0), Dangle(tip=(24.0, 43.4, 0.0), stiffness=50.0, damping=4.5,
                                                           hang=0.9, limit=55.0, radius=3.6)),
    ("sleeve_up_r", "upper_arm_r", (-12.5, 56.5, 0.0), Dangle(tip=(-12.5, 46.0, 0.0), stiffness=60.0, damping=5.0,
                                                              hang=0.85, limit=50.0, radius=3.6)),
    ("sleeve_lo_r", "forearm_r", (-24.0, 56.5, 0.0), Dangle(tip=(-24.0, 43.4, 0.0), stiffness=50.0, damping=4.5,
                                                            hang=0.9, limit=55.0, radius=3.6)),
    ("cord_l", "pelvis", (1.6, 42.4, 5.7), Dangle(tip=(2.4, 33.0, 8.6), stiffness=55.0, damping=4.5, hang=0.8,
                                                  limit=45.0)),
    ("cord_r", "pelvis", (-1.6, 42.4, 5.7), Dangle(tip=(-2.6, 34.6, 8.2), stiffness=55.0, damping=4.5, hang=0.8,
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
    stacks = fig.pick(6, 5, 4)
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


def _bell(fig: kit.Figure, top, skin, size: float = 1.0, upto: int = 2) -> None:
    """A small gold shrine bell hanging from `top`, with its clapper peeking out below."""
    top = np.asarray(top, np.float64)
    fig.ball(top + (0.0, -0.5 * size, 0.0), 0.5 * size, "gold", skin, sides=6, squash=(1.0, 0.95, 1.0), upto=upto)
    fig.ball(top + (0.0, -1.0 * size, 0.0), 0.16 * size, "ink", skin, sides=4, upto=min(upto, 0))


def _tassel(fig: kit.Figure, top, length: float, rect: str, skin, width: float = 0.5, upto: int = 2) -> None:
    top = np.asarray(top, np.float64)
    path = [top, top + (0.0, -0.3 * length, 0.03), top + (0.0, -length, 0.06)]
    fig.sweep(path, [(0.18 * width / 0.5, 0.18 * width / 0.5), (0.8 * width, 0.8 * width), (width, width)], rect,
              skin, sides=5, cap_end=True, upto=upto)


# --------------------------------------------------------------------------- sleeves

def _sleeve_profile(x: float, sgn: float, drop: float, half: float, r: float) -> list:
    """One ring of a sleeve at distance x: round over the arm, a pouch below it that narrows
    like hanging cloth. Points 6 to 10 bound the bottom border (SLEEVE_BORDER above the lowest
    point): u from BORDER_U[0] to BORDER_U[1]."""
    yb = ARM_Y - drop
    h = float(np.clip(drop - r - 0.3, 0.4, SLEEVE_BORDER))
    ym = ARM_Y - 0.45 * max(drop - h, 0.0)
    yz = [(ARM_Y, -half), (ARM_Y + 0.72 * r, -0.72 * half), (ARM_Y + r, 0.0), (ARM_Y + 0.72 * r, 0.72 * half),
          (ARM_Y, half), (ym, 0.9 * half), (yb + h, 0.7 * half), (yb + 0.3 * h, 0.52 * half), (yb, 0.0),
          (yb + 0.3 * h, -0.52 * half), (yb + h, -0.7 * half), (ym, -0.9 * half)]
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


def _wall_z(ring, y: float) -> float:
    """Front half-depth of a sleeve ring at height y between the arm line and the border."""
    ys = [ring[6][1], ring[5][1], ring[4][1]]
    zs = [ring[6][2], ring[5][2], ring[4][2]]
    return float(np.interp(y, ys, zs))


def _cuff(fig: kit.Figure, ring, sgn: float, skin) -> None:
    """The end of the sleeve: sewn shut below CUFF_OPEN (white, then the border), gold piping
    round the edge, and a bell on a tassel at the lower corner."""
    x = abs(float(ring[0][0]))
    zc = _wall_z(ring, CUFF_OPEN)
    top = [np.array([sgn * x, CUFF_OPEN, z]) for z in (-zc, 0.0, zc)]
    mid = [ring[11], np.array([sgn * x, ring[5][1], 0.0]), ring[5]]
    border = [ring[10], np.array([sgn * x, ring[6][1], 0.0]), ring[6]]
    low = [ring[9], ring[8], ring[7]]
    out = (sgn * (x - 6.0), CUFF_OPEN - 4.0, 0.0)
    fig.grid([(0.0, top), (0.5, mid), (1.0, border)], "white", skin, outward=out)
    fig.grid([(0.0, border), (1.0, low)], "team", skin, outward=out)
    edge = [p + (sgn * 0.05, 0.0, 0.0) for p in list(ring) + [ring[0]]]
    fig.sweep(edge, (0.2, 0.2), "gold", skin, sides=4, up=(sgn, 0, 0), cap_start=False, cap_end=False, upto=0)
    corner = ring[8] + (sgn * -0.4, 0.0, 0.0)
    fig.sweep([corner + (0, 0.3, 0), corner + (0, -0.9, 0)], (0.09, 0.09), "gold", skin, sides=3, upto=0)
    _bell(fig, corner + (0, -0.9, 0), skin, size=0.9, upto=1)
    _tassel(fig, corner + (0, -1.9, 0), 2.6, "team", skin, width=0.4, upto=0)


def _sleeve(fig: kit.Figure, side: str, sgn: float) -> None:
    skin = _sleeve_skin(fig, side)
    rows = [(i / (len(SLEEVE) - 1), _sleeve_profile(x, sgn, d, h, r)) for i, (x, d, h, r) in enumerate(SLEEVE)]
    mid = (sgn * 17.0, ARM_Y - 6.0, 0.0)
    fig.grid(rows, "sleeve", skin, outward=mid, closed=True)
    # the lining, seen through the cuff
    lining = [(i, [p + (np.array([p[0], ARM_Y - 6.0, 0.0]) - p) * np.array([0.0, 0.03, 0.05]) for p in pts])
              for i, pts in rows[-2:]]
    _inward_grid(fig, [(v, pts + [pts[0]]) for v, pts in lining], "team", skin, mid, upto=1)
    _cuff(fig, rows[-1][1], sgn, skin)


# --------------------------------------------------------------------------- hair

def _fringe(fig: kit.Figure) -> None:
    """A blunt fringe cut level just above the eyes, with two pointed strands between the cuts."""
    for k, az in enumerate((-56, -42, -28, -14, 0, 14, 28, 42, 56)):
        if fig.lod == 2 and k % 2:
            continue
        tip_y = 68.25 + 0.00035 * az * az - 0.3 * (k % 2)
        path = [fig.head_point(az * 0.75, 71.9, 0.45), fig.head_point(az, 70.4, 0.85), fig.head_point(az, 69.2, 0.7),
                fig.head_point(az * 1.02, tip_y, 0.5)]
        fig.sweep(path, [(1.0, 0.25), (1.3, 0.38), (1.2, 0.32), (0.95, 0.16)], "hair", "head", sides=4,
                  v=(0.2, 0.62))
    for az in (-21, 21):
        path = [fig.head_point(az * 0.8, 71.5, 0.75), fig.head_point(az, 69.6, 1.2), fig.head_point(az, 67.5, 0.95)]
        fig.lock(path, 1.7, 0.55, "head", root=0.8, v=(0.2, 0.7), upto=0)


def _side_locks(fig: kit.Figure) -> None:
    """Two blunt side locks before the ears, bound low with a paper tie and a gold cord."""
    for side, sgn in fig.sides:
        skin = fig.chain_skin("head", f"lock_{side}")
        path = [fig.head_point(sgn * 66, 70.6, 0.5), fig.head_point(sgn * 76, 67.0, 1.0), (sgn * 5.05, 63.4, 2.2),
                (sgn * 5.2, 60.4, 2.9), (sgn * 5.35, 57.6, 3.4), (sgn * 5.45, 55.4, 3.7)]
        radii = [(1.0, 0.4), (1.45, 0.55), (1.45, 0.55), (1.15, 0.5), (1.25, 0.5), (1.05, 0.35)]
        fig.sweep(path, radii, "hair", skin, sides=5, up=(0, 0, 1), v=(0.3, 1.0), cap_end=True, smooth_angle=50.0)
        tie = [np.array((sgn * 5.2, 60.6, 2.85)), np.array((sgn * 5.28, 59.3, 3.15))]
        fig.sweep(tie, (1.32, 0.68), "paper", skin, sides=6, up=(0, 0, 1), upto=1)
        fig.sweep([tie[0] + (0, -0.55, 0.12), tie[1] + (0, 0.55, -0.12)], (1.4, 0.74), "gold", skin, sides=6,
                  up=(0, 0, 1), upto=0)


def _back_path(fig: kit.Figure, az: float, spread: float) -> list:
    """A lock of the back curtain: from the crown over the back of the head, down the upper back
    to the tie. `spread` is how far out it lies over the shoulder blades."""
    tie = np.array(TIE)
    return [fig.head_point(180.0 + (az - 180.0) * 0.9, 72.3, 0.7), fig.head_point(az, 69.0, 0.95),
            fig.head_point(az, 65.6, 1.0), np.array([spread * 0.95, 61.4, -4.5]), np.array([spread, 57.4, -4.85]),
            np.array([spread * 0.6, 54.0, -5.8]), tie + (spread * 0.15, 0.2, 0.1)]


def _back_hair(fig: kit.Figure) -> None:
    """The long straight curtain down her back, gathered at the shoulder blades."""
    skin = fig.chain_skin("head", "tail_1", "tail_2")
    for az, spread, width in ((112, 4.4, 3.2), (138, 3.4, 3.6), (180, 0.0, 4.2), (222, -3.4, 3.6),
                              (248, -4.4, 3.2)):
        if fig.lod == 2 and az in (112, 248):
            continue
        path = _back_path(fig, az, spread)
        radii = [(width * 0.35, 0.4), (width * 0.5, 0.7), (width * 0.5, 0.75), (width * 0.5, 0.7),
                 (width * 0.48, 0.65), (width * 0.38, 0.55), (width * 0.18, 0.4)]
        fig.sweep(path, radii, "hair", skin, sides=5, up=(0, 0, -1), v=(0.15, 0.7), cap_end=False,
                  smooth_angle=50.0)
    for az, spread in ((160, 1.8), (200, -1.8)):
        path = _back_path(fig, az, spread)
        path = [p + (0.0, 0.0, -0.35) for p in path]
        fig.lock(path, 2.8, 1.0, skin, sides=4, up=(0, 0, -1), root=0.6, v=(0.15, 0.7), upto=0)


def _tail(fig: kit.Figure) -> None:
    """From the tie down to her hips: one broad tail and two thinner strands."""
    skin = fig.chain_skin("tail_1", "tail_2", "tail_3")
    tie = np.array(TIE)
    path = [tie + (0, 0.8, 0.0), tie, (0.0, 47.0, -7.6), (0.0, 43.0, -8.1), TAIL_MID, (0.0, 37.0, -8.7),
            (0.0, 33.5, -9.1), TAIL_TIP]
    fig.lock(path, 5.0, 2.2, skin, sides=7, root=0.5, up=(0, 0, -1), v=(0.3, 1.0))
    for sgn in (1.0, -1.0):
        strand = [tie + (sgn * 0.3, -0.6, -0.2), (sgn * 1.6, 46.0, -8.0), (sgn * 1.9, 40.0, -8.7),
                  (sgn * 1.5, 35.0, -9.2)]
        fig.lock(strand, 2.0, 1.2, skin, sides=5, root=0.6, up=(0, 0, -1), v=(0.35, 1.0), upto=1)


def _paper_tie(fig: kit.Figure) -> None:
    """A folded white paper wrapped round the hair at the tie, bound with gold cords, its two
    folded ends standing out to the sides like a flat bow."""
    skin = fig.chain_skin("tail_1", "tail_2")
    c = np.array(TIE) + (0.0, 0.3, 0.0)
    fig.sweep([c + (0, 1.3, 0.1), c + (0, -1.3, -0.1)], (1.35, 1.05), "paper", skin, sides=8, up=(0, 0, -1))
    for dy in (1.0, -1.0):
        fig.sweep([c + (0, dy + 0.22, 0), c + (0, dy - 0.22, 0)], (1.45, 1.15), "gold", skin, sides=8,
                  up=(0, 0, -1), upto=1)
    for sgn in (1.0, -1.0):
        wing = [c + (sgn * 0.8, 0.2, -0.9), c + (sgn * 2.4, 0.7, -1.1), c + (sgn * 3.4, 0.2, -1.0)]
        fig.sweep(wing, [(1.0, 0.12), (1.1, 0.12), (0.7, 0.1)], "paper", skin, sides=4, up=(0, 1, 0), upto=1)
        cord = [c + (sgn * 0.5, -0.4, -1.1), c + (sgn * 1.3, -2.4, -1.3), c + (sgn * 1.5, -4.2, -1.2)]
        fig.sweep(cord, (0.12, 0.12), "gold", skin, sides=3, upto=0)
        _tassel(fig, cord[-1], 1.6, "gold", skin, width=0.35, upto=0)


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=fig.pick(0.5, 0.55, 0.8), hairline=70.8, temple=58.0, ear=76.0, v=(0.0, 0.7))
    _fringe(fig)
    _side_locks(fig)
    _back_hair(fig)
    _tail(fig)
    _paper_tie(fig)


# --------------------------------------------------------------------------- headgear

def _crescent(fig: kit.Figure) -> None:
    """The crescent moon behind her head: a blade, widest at the upper left."""
    c = np.array([0.5, 70.6, -7.4])
    radius = 9.0
    n = fig.pick(21, 25, 31)          # the far levels thin the path: keep it round
    path, radii = [], []
    for i in range(n):
        t = i / (n - 1)
        phi = math.radians(232.0 - 252.0 * t)
        path.append(c + radius * np.array([math.cos(phi), math.sin(phi), 0.0]))
        w = 1.85 * math.sin(math.pi * t ** 0.8) ** 0.9
        radii.append((max(w, 0.04), 0.34 if 0.0 < t < 1.0 else 0.0))
    fig.sweep(path, radii, "moon", "head", sides=6, up=(0, 0, 1), cap_start=False, cap_end=False)


def _fox_mask(fig: kit.Figure) -> None:
    """A white fox mask worn at the right side of the head, its snout to the front."""
    front = _unit((-0.62, 0.22, 0.75))
    up = _unit(np.array([0.3, 1.0, -0.1]))
    up = _unit(up - front * (front @ up))
    side = np.cross(front, up)
    c = fig.head_point(-82.0, 70.6, 1.75)
    _ellipsoid(fig, c, front, up, (1.3, 3.1, 2.6), "extra_b", "head", sides=10)
    snout = [c + front * 0.7 - up * 0.8, c + front * 2.1 - up * 1.3, c + front * 3.3 - up * 1.55]
    fig.sweep(snout, [(1.35, 1.0), (0.8, 0.62), (0.3, 0.26)], "white", "head", sides=6, up=up, cap_start=False)
    fig.ball(snout[-1] + front * 0.15, 0.3, "ink", "head", sides=6, upto=1)
    for sgn in (1.0, -1.0):
        base = c + up * 2.2 + side * sgn * 1.35 + front * 0.1
        ear = [base, base + up * 1.2 + side * sgn * 0.45, base + up * 2.3 + side * sgn * 0.7 - front * 0.15]
        fig.sweep(ear, [(1.4, 0.45), (0.85, 0.35), (0.0, 0.0)], "white", "head", sides=4, up=front, upto=1)
        inner = [base + front * 0.32, base + up * 1.1 + side * sgn * 0.42 + front * 0.3,
                 base + up * 1.85 + side * sgn * 0.6 + front * 0.18]
        fig.sweep(inner, [(0.8, 0.12), (0.45, 0.1), (0.0, 0.0)], "team", "head", sides=3, up=front, upto=0)
    cord = [c - front * 0.9 + up * 1.3] + [fig.head_point(az, 71.0, 0.72) for az in range(-125, 136, 26)]
    fig.sweep(cord, (0.13, 0.13), "gold", "head", sides=3, upto=0)          # its string round the head


# --------------------------------------------------------------------------- outfit

def _skirt_skin(fig: kit.Figure):
    """fig.hang_skin, but the lower middle front and back blend between the two feet as the hem
    does: there each side followed its own foot, so the two halves crossed (and the skirt turned
    inside out) when one foot crossed in front of the other in the strafes."""
    hang = fig.hang_skin()
    top, feet, blend = 36.5, 9.5, 5.0          # the kit's hanging band (models.HANG_TOP, HANG_FEET)

    def skin(p):
        x, y = float(p[0]), float(p[1])
        if (top - y) / (top - feet) < 0.55 or abs(x) >= blend:
            return hang(p)
        return fig.skin("foot_l", "foot_r", float(np.clip(0.5 + x / (2.0 * blend), 0.0, 1.0)))
    return skin


def _skirt(fig: kit.Figure) -> None:
    """The wide pleated divided skirt: real pleats, pinched between the legs toward the hem."""
    rows_in = ((46.6, 5.4, 4.2, 0.3), (43.0, 5.85, 4.45, 0.2), (40.0, 7.3, 5.5, 0.1), (36.0, 8.9, 6.7, 0.0),
               (29.0, 10.4, 7.8, 0.0), (21.0, 11.5, 8.6, 0.0), (12.0, 12.4, 9.2, 0.0), (4.2, 12.9, 9.6, 0.0))
    n = fig.pick(40, 24, 12)
    skin = _skirt_skin(fig)
    grid = []
    y_top, y_hem = rows_in[0][0], rows_in[-1][0]
    for y, rs, rf, z in rows_in:
        s = (y_top - y) / (y_top - y_hem)
        points = []
        for k in range(n):
            az = -90.0 + 360.0 * k / n
            a = math.radians(az)
            pleat = 1.0 + (0.05 if k % 2 else -0.02) * min(1.0, s * 3.0)
            split = 1.0 - 0.07 * s * s * math.exp(-((abs(az) if abs(az) < 90 else 180.0 - abs(az)) / 14.0) ** 2)
            r = pleat * split
            points.append((rs * r * math.sin(a), y, z + rf * r * math.cos(a)))
        grid.append((s, points))
    fig.grid(grid, "skirt", skin, outward=(0.0, 25.0, 0.0), closed=True)
    with fig.no_outline():
        fig.disc((0.0, y_hem + 0.6, 0.0), 0.05, 9.2, "lining", skin, normal=(0, -1, 0), squash=12.6 / 9.4)


def _back_board(fig: kit.Figure) -> None:
    """The stiff white board at the back of the divided skirt, over the sash."""
    rows = []
    for i, (y, hw) in enumerate(((47.8, 3.0), (44.6, 3.7), (41.2, 4.4))):
        rs, rf, zc = fig.radius("torso", y)
        points = []
        for k in range(5):
            x = hw * (-1.0 + 2.0 * k / 4)
            depth = (rf + 1.75) * math.sqrt(max(0.0, 1.0 - (x / (rs + 2.6)) ** 2))
            points.append((x, y, zc - depth))
        rows.append((i / 2, points))
    fig.grid(rows, "brim", "pelvis", outward=(0.0, 44.0, 0.0))


def _collars(fig: kit.Figure) -> None:
    """Three wrap-over collars, left over right: white under-robe, the team layer, the white robe
    collar with a gold edge."""
    layers = ((0.0, 0.42, 0.5, "white_light", 1), (0.6, 0.55, 0.55, "team", 1), (1.3, 0.68, 0.7, "white", 2))
    for sgn, top in ((1.0, True), (-1.0, False)):
        lift = 0.12 if top else 0.0
        for shift, z_off, width, rect, upto in layers:
            path = []
            for y, x in ((60.3, 2.35), (59.0, 2.25), (56.5, 1.35), (53.5, 0.35), (50.5, -0.6), (47.6, -1.4)):
                xx = sgn * (x + shift * min(1.0, (60.6 - y) / 3.0 + 0.4))
                rs, rf, zc = fig.radius("torso", y)
                z = zc + rf * math.sqrt(max(0.0, 1.0 - (xx / rs) ** 2))
                path.append(np.array([xx, y, z + z_off + lift]))
            fig.sweep(path, (width, 0.24), rect, "chest", sides=4, up=(0, 0, 1), upto=upto)
            if rect == "white":
                edge = [p + (sgn * (width + 0.05), 0.0, 0.12) for p in path]
                fig.sweep(edge, (0.13, 0.13), "gold", "chest", sides=3, up=(0, 0, 1), upto=0)
    back = [np.array([2.45 * math.sin(math.radians(a)), 60.5, 0.3 + 2.2 * math.cos(math.radians(a))])
            for a in range(70, 291, 44)]
    fig.sweep(back, (0.25, 0.8), "white", "chest", sides=4, up=(0, 1, 0))


def _robe(fig: kit.Figure) -> None:
    fig.shell("torso", 43.5, 60.4, "torso", offset=0.25, sides=14, cap_hi="skin")
    _collars(fig)


def _sash(fig: kit.Figure) -> None:
    """A gold brocade sash, a light-blue cord round it, a silver mirror at the front and two
    gold cords with bells and tassels."""
    fig.shell("torso", 41.6, 47.4, "extra_a", offset=lambda s: 0.8 + 0.75 * s, sides=14)
    fig.shell("torso", 44.3, 44.9, "team", offset=1.55, sides=14, upto=0)
    rf, zc = fig.radius("torso", 44.6)[1:]
    z = rf + zc + 1.7
    with fig.no_outline():
        fig.disc((0.0, 44.6, z + 0.12), 0.05, 1.45, "silver", "pelvis", normal=(0, 0, 1), front=(0, 1, 0), sides=12,
                 upto=1)
    fig.disc((0.0, 44.6, z), 1.3, 1.95, "gold", "pelvis", normal=(0, 0, 1), front=(0, 1, 0), sides=12)
    for side, _ in fig.sides:
        joint = fig.pos(f"cord_{side}")
        dangle_tip = fig.rig.dangles[f"cord_{side}"][1]
        skin = fig.chain_skin("pelvis", f"cord_{side}")
        path = [joint + (0, 0.4, -0.3), joint + (dangle_tip - joint) * 0.5 + (0, 0, 0.3), dangle_tip]
        fig.sweep(path, (0.15, 0.15), "gold", skin, sides=4, upto=1)
        _bell(fig, dangle_tip + (0, 0.2, 0), skin, size=1.15)
        _tassel(fig, dangle_tip + (0, -1.0, 0), 3.0, "team", skin, upto=1)


def _talismans(fig: kit.Figure) -> None:
    """Paper talismans on a gold cord from the sash at her right hip."""
    skin = fig.hang_skin()
    a = math.radians(-62.0)
    out = np.array([math.sin(a), 0.0, math.cos(a) * 0.76])
    fig.sweep([out * 8.0 + (0, 42.0, 0), out * 8.4 + (0, 40.8, 0)], (0.12, 0.12), "gold", skin, sides=3, upto=0)
    for y, r in ((39.0, 7.95), (35.8, 9.2), (32.6, 9.95)):
        centre = out * (r + 0.35) + (0.0, y, 0.0)
        tilt = _unit(np.array([math.sin(a) * 0.38, 1.0, math.cos(a) * 0.29]))
        across = _unit(np.cross(tilt, out))
        fig.box(centre, (0.6, 1.4, 0.06), "extra_c", skin, axes=(tuple(across), tuple(tilt), tuple(_unit(out))),
                upto=0)


def _feet(fig: kit.Figure) -> None:
    """White split-toe socks on pale wooden sandals with a light-blue thong."""
    for side, sgn in fig.sides:
        fig.foot(side)
        fig.box((sgn * kit.HIP_X, 0.3, 2.05), (1.6, 0.3, 4.55), "wood", f"foot_{side}")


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
    _back_board(fig)
    _talismans(fig)
    _hair(fig)
    _crescent(fig)
    _fox_mask(fig)


# --------------------------------------------------------------------------- texture

def _crescents(u, v, count: int, cv: float, r: float, aspect: float):
    """A row of `count` small crescent moons at height cv: radius r of one cell's width; aspect is
    the width / height of the (u, v) domain."""
    cu = (u * count) % 1.0
    ra = r * aspect / count
    return P.disc(cu, v, 0.5, cv, r, ra) * (1.0 - P.disc(cu, v, 0.5 + 0.35 * r, cv - 0.2 * ra, 0.85 * r, 0.85 * ra))


def _paint_robe(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("torso")
    img = P.flat(u, WHITE)
    img = P.mix(img, WHITE_SHADE, P.band(np.abs(u - 0.5), 0.36, 0.5))                   # sides and back in shade
    img = P.mix(img, WHITE_SHADE, P.folds(rng, u, v, 7, depth=0.5, wobble=0.4) * P.band(np.abs(u - 0.5), 0.14, 0.5))
    vee = P.band(np.abs(u - 0.5), 0.0, np.clip(0.09 - 0.25 * v, 0.0, 1.0) + 1e-6)          # the under-robe in the V
    img = P.mix(img, WHITE_LIGHT, vee)
    canvas.put("torso", img)


def _paint_sleeve(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("sleeve")
    lo, hi = BORDER_U
    img = P.flat(u, WHITE)
    back = P.band(u, 0.0, 0.08) + P.band(u, hi, 1.0)                                       # the back of the sleeve
    img = P.mix(img, WHITE_SHADE, np.clip(back, 0, 1))
    creases = P.stripes(v + rng.uniform(0, 0.2), 5, 0.07) * P.band(u, 0.38, lo)
    img = P.mix(img, WHITE_SHADE, creases * P.band(v, 0.15, 0.95))
    crest = _crescents(u - 0.42 + 0.5, v, 1, 0.42, 0.06, canvas.aspect("sleeve"))         # one crest each face
    crest = np.maximum(crest, _crescents(u - 0.92 + 0.5, v, 1, 0.42, 0.06, canvas.aspect("sleeve")))
    img = P.mix(img, GOLD, crest)
    border = P.band(u, lo, hi)
    lines = P.band(u, lo, lo + 0.018) + P.band(u, hi - 0.018, hi)
    moons = _crescents(v, (u - lo) / (hi - lo), 6, 0.5, 0.22, 1.0 / (canvas.aspect("sleeve") * (hi - lo))) * border
    img = P.mix(img, GOLD, np.clip(lines + moons, 0, 1))
    canvas.put("sleeve", img)
    canvas.set_team("sleeve", border * (1.0 - np.clip(lines + moons, 0, 1)))
    canvas.set_spec("sleeve", np.clip(lines + moons + crest, 0, 1), 0.5)


def _paint_skirt(canvas: P.Canvas) -> None:
    u, v = canvas.uv("skirt")
    img = P.flat(u, (228, 228, 228))
    img = P.mix(img, (200, 200, 204), P.stripes(u + 0.5 / 40.0, 20, 0.42) * P.band(v, 0.12, 1.0))
    canvas.put("skirt", img)
    canvas.set_team("skirt", np.ones_like(u))
    hem = P.band(v, 0.9, 0.935) + P.band(v, 0.955, 0.965)
    moons = _crescents(u, v, 12, 0.82, 0.16, canvas.aspect("skirt"))
    trim = np.clip(hem + moons, 0.0, 1.0)
    canvas.px("skirt")[...] = P.mix(canvas.px("skirt"), GOLD, trim)
    canvas.masks("skirt")[..., 2] *= 1.0 - trim
    canvas.set_spec("skirt", trim, 0.45)


def _paint_sash(canvas: P.Canvas) -> None:
    u, v = canvas.uv("extra_a")
    img = P.flat(u, GOLD)
    img = P.mix(img, GOLD_SHADE, P.band(v, 0.0, 0.1) + P.band(v, 0.9, 1.0))
    img = P.mix(img, WHITE_LIGHT, P.band(v, 0.13, 0.17) + P.band(v, 0.83, 0.87))
    diamonds = (np.abs(((u * 16.0) % 1.0) - 0.5) * 2.0 + np.abs(v - 0.5) * 6.0) < 0.55
    img = P.mix(img, GOLD_PALE, diamonds.astype(np.float32) * P.band(v, 0.2, 0.8))
    canvas.put("extra_a", img, spec=0.5)


def _paint_mask(canvas: P.Canvas) -> None:
    """The fox mask: v = 0 at the snout, u round from the top; markings mirrored about the top."""
    u, v = canvas.uv("extra_b")
    um = np.minimum(u, 1.0 - u)                       # distance round from the top meridian
    img = P.flat(u, WHITE_LIGHT)
    img = P.mix(img, WHITE_SHADE, P.band(v, 0.6, 1.0))
    eye = P.disc(um, v, 0.16, 0.3, 0.085, 0.05)
    img = P.mix(img, GOLD, eye)
    img = P.mix(img, INK, P.disc(um, v, 0.16, 0.3, 0.02, 0.035))
    flame = P.segment(um, v, (0.1, 0.22), (0.22, 0.12), 0.035) + P.segment(um, v, (0.22, 0.12), (0.3, 0.2), 0.03)
    cheek = P.segment(um, v, (0.3, 0.32), (0.42, 0.24), 0.03) + P.segment(um, v, (0.3, 0.38), (0.43, 0.34), 0.03)
    img = P.mix(img, BLUE_SHADE, np.clip(flame + cheek, 0, 1))
    img = P.mix(img, GOLD, P.disc(um, v, 0.0, 0.2, 0.04, 0.06))
    canvas.put("extra_b", img)
    canvas.set_spec("extra_b", eye, 0.5)


def _paint_paper(canvas: P.Canvas) -> None:
    """Talismans: paper with a gold border and a blue brushed glyph."""
    u, v = canvas.uv("extra_c")
    img = P.flat(u, PAPER)
    img = P.mix(img, GOLD, P.band(np.abs(u - 0.5), 0.4, 0.5) + P.band(np.abs(v - 0.5), 0.44, 0.5))
    glyph = P.segment(u, v, (0.5, 0.14), (0.5, 0.86), 0.07)
    glyph += P.segment(u, v, (0.28, 0.3), (0.72, 0.3), 0.06) + P.segment(u, v, (0.3, 0.55), (0.7, 0.62), 0.06)
    glyph += P.disc(u, v, 0.5, 0.45, 0.14, 0.09) * (1.0 - P.disc(u, v, 0.56, 0.43, 0.12, 0.08))
    img = P.mix(img, BLUE_SHADE, np.clip(glyph, 0, 1))
    canvas.put("extra_c", img)


def _paint_board(canvas: P.Canvas) -> None:
    u, v = canvas.uv("brim")
    img = P.flat(u, WHITE)
    edge = P.band(np.abs(u - 0.5), 0.42, 0.5) + P.band(v, 0.0, 0.08) + P.band(v, 0.92, 1.0)
    img = P.mix(img, GOLD, np.clip(edge, 0, 1))
    moon = P.disc(u, v, 0.5, 0.5, 0.17, 0.26) * (1.0 - P.disc(u, v, 0.58, 0.44, 0.15, 0.23))
    img = P.mix(img, GOLD, moon)
    canvas.put("brim", img)
    canvas.set_spec("brim", np.clip(edge + moon, 0, 1), 0.5)


def _paint_limbs(canvas: P.Canvas) -> None:
    P.paint_bands(canvas, "arm", [(0.0, 1.0, WHITE)])
    glove.paint(canvas, GLOVES)
    u, v = canvas.uv("foot")
    sock = P.flat(u, WHITE_LIGHT)
    sock = P.mix(sock, WHITE_SHADE, P.band(np.abs(u - 0.5), 0.33, 0.5))
    sock = P.mix(sock, WHITE_SHADE, P.band(np.abs(u - 0.47), 0.0, 0.02) * P.band(v, 0.76, 1.0))   # the split toe
    strap = P.segment(u, v, (0.47, 0.8), (0.25, 0.55), 0.07) + P.segment(u, v, (0.47, 0.8), (0.72, 0.55), 0.07)
    sock = P.mix(sock, BLUE_SHADE, np.clip(strap, 0.0, 1.0))
    canvas.put("foot", sock)


def paint(canvas: P.Canvas, rng) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=(238, 184, 70),
                                iris_dark=(160, 100, 40), iris_light=(255, 238, 160), eye_shape="sleepy",
                                eye_size=1.06, pupil="round", lash=(40, 44, 92), lash_weight=1.15,
                                eyeshadow=(232, 176, 170), brow="soft", brow_colour=(118, 128, 180), mouth="smile",
                                lip=(206, 110, 120), blush=0.45, blush_colour=(252, 180, 196), hairline=3.6,
                                marks=("mole_r",)))
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng, ring=0.34, streaks=3)
    _paint_limbs(canvas)
    _paint_robe(canvas, rng)
    _paint_sleeve(canvas, rng)
    _paint_skirt(canvas)
    _paint_sash(canvas)
    _paint_mask(canvas)
    _paint_paper(canvas)
    _paint_board(canvas)
