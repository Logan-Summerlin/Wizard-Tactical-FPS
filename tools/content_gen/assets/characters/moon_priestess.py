"""Moon Priestess (Lantern Wardens): the keeper of the order's night shrine, graceful, composed, a little sly; a
white shrine robe edged in gold and pale blue-silver hair."""

import math

import numpy as np

from .. import quat as Q
from . import glove, kit, paint as P
from .rig import Dangle

NAME = "moon_priestess"
TEAM = "wardens"
FOCUS = "staff"

BUILD = kit.Build(bust=0.96, waist=0.95, hips=1.0, head=1.03)

W = P.WARDENS
HAIR, HAIR_DARK, HAIR_LIGHT = (212, 222, 248), (150, 162, 214), (252, 253, 255)
HAIR_TIPS = (184, 200, 246)
SKIN, SKIN_SHADE = (255, 232, 216), (238, 192, 182)
WHITE, WHITE_SHADE, WHITE_LIGHT = W.cloth, W.cloth_shade, W.cloth_light
BLUE, BLUE_SHADE = W.second, W.second_shade
GOLD, GOLD_SHADE = W.trim, W.trim_shade
GOLD_PALE = (252, 230, 156)
INK = (44, 54, 110)  # her own dark detail: the mask's eyes and nose, glyphs
ROSE = (214, 92, 108)  # the painted corners of her eyes and of the mask's
PAPER = (252, 250, 242)
WOOD, WOOD_DARK = (226, 196, 150), (176, 140, 104)

SWATCHES = {
    "white": WHITE,
    "white_light": WHITE_LIGHT,
    "gold": P.Swatch(GOLD, spec=0.6),
    "gold_dark": GOLD_SHADE,
    "moon": P.Swatch(GOLD_PALE, spec=0.3, illum=0.6),
    "team": P.Swatch((0, 0, 0), team=True),
    "silver": P.Swatch((226, 232, 246), spec=0.85, illum=0.3),
    "ink": INK,
    "paper": PAPER,
    "lining": BLUE_SHADE,
    "wood": WOOD,
    "wood_dark": WOOD_DARK,
}
# Pale blue silk gloves with a gold rim and a moonstone set in gold.
GLOVES = glove.Look(BLUE, BLUE_SHADE, WHITE_LIGHT, trim=GOLD, plate=GOLD, gem=GOLD_PALE, seam=GOLD_SHADE, style="silk")

ARM_Y = 58.0
# A sleeve, shoulder to cuff: (distance from the body axis, depth under the arm, half-depth front to back over the
# arm, radius over the arm). The last rows round off the lower corner of the cuff.
SLEEVE = ((5.0, 3.0, 2.3, 1.7), (8.5, 6.2, 2.7, 2.2), (12.5, 10.8, 3.0, 2.3), (17.0, 13.9, 3.2, 2.3),
          (22.0, 14.8, 3.3, 2.3), (26.6, 14.5, 3.3, 2.3), (28.8, 12.4, 3.2, 2.3))
CUFF_OPEN = 55.0              # the cuff is sewn shut below this height

TIE = (0.0, 50.0, -7.4)       # the paper tie that gathers the back hair
TAIL_MID = (0.0, 41.0, -8.6)
TAIL_TIP = (0.0, 29.5, -10.2)
LOCK_TIE = (5.35, 60.2, 3.2)  # the paper ties of the long locks before her shoulders (her left; the right mirrored)
LOCK_TIP = (5.0, 48.6, 5.6)


def _mirror(p) -> tuple:
    return (-p[0], p[1], p[2])


JOINTS = [
    ("tail_1", "head", (0.0, 63.0, -5.2), Dangle(stiffness=55.0, damping=5.5, hang=0.85, limit=35.0)),
    ("tail_2", "tail_1", TIE, Dangle(stiffness=40.0, damping=4.5, hang=0.9, limit=40.0)),
    ("tail_3", "tail_2", TAIL_MID, Dangle(tip=TAIL_TIP, stiffness=35.0, damping=4.0, hang=0.9, limit=40.0)),
    ("lock_l", "head", (5.1, 63.6, 1.6), Dangle(tip=LOCK_TIP, stiffness=60.0, damping=6.0, hang=0.8, limit=30.0)),
    ("lock_r", "head", (-5.1, 63.6, 1.6), Dangle(tip=_mirror(LOCK_TIP), stiffness=60.0, damping=6.0, hang=0.8,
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


def _unit(v) -> np.ndarray:
    v = np.asarray(v, np.float64)
    return v / np.linalg.norm(v)


def _halves(fig: kit.Figure, rows, rect: str, skin, outward, back_rect: str | None = None,
            closed: bool = False) -> None:
    """A sheet as two grids that meet in its middle column, each with the whole rect: the picture is drawn at twice the
    size and mirrored about the seam. rows as Figure.grid's, u = 1 at the seam. A closed sheet starts at its other
    seam."""
    rows = [(v, list(points) + ([points[0]] if closed else [])) for v, points in rows]
    middle = len(rows[0][1]) // 2
    for half in ([(v, p[:middle + 1]) for v, p in rows], [(v, p[middle:][::-1]) for v, p in rows]):
        fig.grid(half, rect, skin, outward=outward, back_rect=back_rect, rim=False)


def _bell(fig: kit.Figure, top, skin, size: float = 1.0, upto: int = 2) -> None:
    """A small gold shrine bell hanging from `top`, with its clapper peeking out below."""
    top = np.asarray(top, np.float64)
    fig.ball(top + (0.0, -0.5 * size, 0.0), 0.5 * size, "gold", skin, sides=5, squash=(1.0, 0.95, 1.0), upto=upto)
    fig.box(top + (0.0, -0.72 * size, 0.0), (0.52 * size, 0.05, 0.1 * size), "gold_dark", skin, upto=0)


def _tassel(fig: kit.Figure, top, length: float, rect: str, skin, width: float = 0.5, upto: int = 2) -> None:
    """A silk tassel: a bound head and a skirt of threads."""
    top = np.asarray(top, np.float64)
    path = [top, top + (0.0, -0.16 * length, 0.02), top + (0.0, -0.26 * length, 0.03), top + (0.0, -length, 0.06)]
    fig.sweep(path, [0.4 * width, 0.8 * width, 0.5 * width, width], rect, skin, sides=5, upto=upto)


# ---- sleeves ----

def _sleeve_profile(x: float, sgn: float, drop: float, half: float, r: float) -> list:
    """One ring of a sleeve at distance x, from the fold over the arm down its front, round the hem and up its back: a
    pouch that narrows like hanging cloth."""
    yb = ARM_Y - drop
    ym = ARM_Y - 0.42 * drop
    down = [(ARM_Y + r, 0.0), (ARM_Y + 0.62 * r, 0.78 * half), (ARM_Y - 0.1 * r, half), (ym, 0.92 * half),
            (ARM_Y - 0.74 * drop, 0.74 * half), (yb + 0.07 * drop, 0.45 * half), (yb, 0.0)]
    return [np.array([sgn * x, y, z]) for y, z in down + [(y, -z) for y, z in down[-2:0:-1]]]


def _sleeve_skin(fig: kit.Figure, side: str):
    """Over the arm the sleeve follows the arm; the pouch below hangs from its own joints."""
    upper, fore, clavicle = f"upper_arm_{side}", f"forearm_{side}", f"clavicle_{side}"

    def skin(p):
        x, y = abs(float(p[0])), float(p[1])
        if x < 8.6:
            return fig.skin(upper, clavicle, float(np.interp(x, [5.0, 8.6], [0.35, 0.95])))
        bone = upper if x < 18.5 else fore
        hang = float(np.clip((56.6 - y) / 5.0, 0.0, 1.0))
        if hang <= 0.0:
            return fig.skin(fore, upper, float(np.clip((x - 16.5) / 4.0, 0.0, 1.0)))
        return fig.skin(f"sleeve_{'up' if x < 18.5 else 'lo'}_{side}", bone, hang)
    return skin


def _cuff(fig: kit.Figure, ring, sgn: float, skin) -> None:
    """The end of the sleeve: sewn shut below CUFF_OPEN, bound in gold, a bell and a tassel at its corner."""
    x = abs(float(ring[0][0]))
    zc = float(np.interp(CUFF_OPEN, [ring[3][1], ring[2][1]], [ring[3][2], ring[2][2]]))
    rows = [[np.array([sgn * x, CUFF_OPEN, z]) for z in (-zc, 0.0, zc)]]
    rows += [[ring[-k], np.array([sgn * x, ring[k][1], 0.0]), ring[k]] for k in (3, 4, 5)]
    out = (sgn * (x - 6.0), CUFF_OPEN - 4.0, 0.0)
    fig.grid(list(zip((0.0, 0.4, 0.8, 1.0), rows)), "white", skin, outward=out)
    edge = [p + (sgn * 0.05, 0.0, 0.0) for p in list(ring) + [ring[0]]]
    fig.sweep(edge, 0.2, "gold", skin, sides=4, up=(sgn, 0, 0), cap_start=False, cap_end=False, upto=0)
    corner = ring[6] + (sgn * -0.4, 0.0, 0.0)
    _bell(fig, corner + (0, 0.1, 0), skin, size=0.9, upto=1)
    _tassel(fig, corner + (0, -0.9, 0), 3.0, "team", skin, width=0.42, upto=0)


def _sleeve(fig: kit.Figure, side: str, sgn: float) -> None:
    """A wide shrine sleeve, front and back cut from the same embroidered cloth."""
    skin = _sleeve_skin(fig, side)
    rows = [(i / (len(SLEEVE) - 1), _sleeve_profile(x, sgn, d, h, r)) for i, (x, d, h, r) in enumerate(SLEEVE)]
    mid = (sgn * 17.0, ARM_Y - 6.0, 0.0)
    _halves(fig, rows, "sleeve", skin, mid, closed=True)
    lining = [(v, [mid + (p - mid) * (1.0, 0.985, 0.95) for p in points][::-1]) for v, points in rows[-2:]]
    with fig.no_outline():  # seen through the cuff
        fig.grid(lining if sgn < 0.0 else [(v, p[::-1]) for v, p in lining], "team", skin, closed=True, upto=1)
    _cuff(fig, rows[-1][1], sgn, skin)


# ---- hair ----

S = kit.Strand
CROWN = 72.55  # the strands leave the head here
# A level fringe in the old court cut, but of pointed strands; two thin ones cross it.
FRINGE_BACK = [S(az, 68.3, width=2.7, thick=0.7, lift=0.35, root=CROWN, base=0.4, sides=4, upto=2)
               for az in (-56, -28, 0, 28, 56)]
FRINGE = [S(az, tip, sweep=sw, width=w, thick=0.75, lift=lift, flick=0.05, root=CROWN, base=0.35, sides=4)
          for az, tip, sw, w, lift in (
              (-60, 66.9, -5, 2.1, 0.75), (-47, 67.5, 3, 2.2, 0.85), (-35, 67.7, -4, 2.2, 0.95),
              (-23, 67.5, 4, 2.2, 1.0), (-11, 67.8, -4, 2.2, 1.05), (1, 67.4, 3, 2.3, 1.1),
              (13, 67.8, 4, 2.2, 1.05), (25, 67.5, -4, 2.2, 1.0), (37, 67.7, 4, 2.2, 0.95),
              (49, 67.5, -3, 2.2, 0.85), (61, 66.9, 5, 2.1, 0.75))]
LOOSE = [S(-6, 66.3, sweep=9, width=1.0, thick=0.5, lift=1.35, flick=0.1, root=CROWN, base=0.4, sides=4, upto=0),
         S(44, 66.4, sweep=8, width=0.9, thick=0.5, lift=1.25, flick=0.1, root=CROWN, base=0.4, sides=4, upto=0)]
# Cheek locks cut at the jaw, before the long ones. Mirrored.
SIDE = [S(70, 62.7, sweep=-2, width=2.4, thick=1.0, lift=0.75, flick=-0.1, root=CROWN, base=0.45),
        S(80, 61.6, sweep=2, width=2.2, thick=1.0, lift=0.85, flick=0.2, root=CROWN, base=0.45, upto=0)]
# Loose layers over the hair that is gathered on her back, and the crown.
LAYERS = [S(az, tip, sweep=sw, width=3.0, thick=1.0, lift=1.15, flick=fl, root=CROWN, base=0.45, sides=4,
            upto=1 if k % 2 else 0)
          for k, (az, tip, sw, fl) in enumerate((
              (100, 59.5, 6, 1.5), (118, 57.4, 6, 1.9), (138, 59.8, 5, 1.2), (160, 61.4, 5, 0.9),
              (200, 61.4, -5, 0.9), (222, 59.8, -5, 1.2), (242, 57.4, -6, 1.9), (260, 59.5, -6, 1.5)))]


def _long_locks(fig: kit.Figure) -> None:
    """A long lock before each shoulder, bound with a paper tie and two gold cords."""
    for side, sgn in fig.sides:
        skin = fig.chain_skin("head", f"lock_{side}")
        flip = np.array([sgn, 1.0, 1.0])
        tie, tip = np.array(LOCK_TIE) * flip, np.array(LOCK_TIP) * flip
        jaw = fig.head_point(sgn * 82, 65.4, 1.3)
        path = [fig.head_point(sgn * 88, 71.4, 0.5), fig.head_point(sgn * 86, 68.4, 1.2), jaw,
                (tie + jaw) / 2 + (sgn * 0.35, 0, 0), tie]
        fig.sweep(path, [(0.8, 0.4), (1.5, 0.7), (1.55, 0.75), (1.3, 0.7), (0.85, 0.6)], "hair", skin, sides=5,
                  up=(sgn, 0, 0.4), v=(0.08, 0.5), cap_end=False, smooth_angle=50.0)
        for dx, dy, dz, width in ((0.0, 0.0, 0.0, 2.7), (0.9, 3.2, 0.2, 1.7), (-0.8, 4.6, 0.5, 1.5)):
            end = tip + (sgn * dx, dy, dz)
            fig.lock([tie + (0, 0.3, 0), tie * 0.62 + end * 0.38 + (sgn * (0.35 + dx * 0.6), 0, 0.5),
                      tie * 0.25 + end * 0.75 + (sgn * dx * 0.4, 0, 0.25), end], width, 1.1, skin, up=(0.3 * sgn, 0, 1),
                     root=0.55, v=(0.45, 0.95), sides=5 if dx == 0.0 else 4, upto=2 if dx == 0.0 else 0)
        down = _unit(tip - tie)
        fig.sweep([tie - down * 0.8, tie + down * 0.8], (1.02, 0.82), "paper", skin, sides=6, up=(0, 0, 1), upto=1)
        for at in (-0.62, 0.62):
            fig.sweep([tie + down * (at - 0.14), tie + down * (at + 0.14)], (1.12, 0.92), "gold", skin, sides=6,
                      up=(0, 0, 1), upto=0)


def _back_path(fig: kit.Figure, az: float, spread: float) -> list:
    """The middle of a lock of the back hair: from the crown over the back of the head and the shoulders to the tie."""
    tie, fore = np.array(TIE), 0.4 * abs(spread)  # the outer locks come from before the shoulder blades
    return [fig.head_point(180.0 + (az - 180.0) * 0.9, 72.3, 0.5), fig.head_point(az, 69.4, 1.0),
            fig.head_point(az, 65.4, 1.3), np.array([spread * 1.12, 61.0, -5.6 + fore]),
            np.array([spread * 1.05, 56.6, -6.3 + 0.5 * fore]), np.array([spread * 0.6, 53.0, -6.9]),
            tie + (spread * 0.16, 0.2, 0.0)]


def _back_hair(fig: kit.Figure) -> None:
    """The long hair down her back, gathered low between the shoulder blades."""
    skin = fig.chain_skin("head", "tail_1", "tail_2")
    for az, spread, width in ((108, 4.7, 3.4), (138, 3.4, 3.8), (180, 0.0, 4.6), (222, -3.4, 3.8), (252, -4.7, 3.4)):
        path = _back_path(fig, az, spread)
        radii = [(width * 0.3, 0.4), (width * 0.5, 0.8), (width * 0.52, 0.9), (width * 0.52, 0.9),
                 (width * 0.46, 0.85), (width * 0.34, 0.7), (width * 0.16, 0.5)]
        fig.sweep(path, radii, "hair", skin, sides=5, up=(0, 0, -1), v=(0.06, 0.6), cap_end=False, smooth_angle=50.0)
    fig.strands(LAYERS)


# The hair below the tie: (sideways, height and depth of the tip, width, how far it bows out to the side).
TAIL = ((0.0, 29.5, -10.2, 4.6, 0.0), (2.6, 32.0, -9.6, 3.0, 1.3), (-2.8, 33.6, -9.4, 3.0, -1.3),
        (1.4, 36.6, -10.4, 2.4, 0.7), (-1.3, 38.6, -10.4, 2.4, -0.8))


def _tail(fig: kit.Figure) -> None:
    skin = fig.chain_skin("tail_1", "tail_2", "tail_3")
    tie = np.array(TIE)
    for k, (x, y, z, width, bow) in enumerate(TAIL):
        end = np.array([x, y, z])
        path = [tie + (0.12 * x, 0.6, 0.0), tie * 0.72 + end * 0.28 + (bow, 0.0, -0.5),
                tie * 0.35 + end * 0.65 + (bow * 0.9, 0.0, -0.4), end]
        fig.lock(path, width, 1.7 if k < 3 else 1.2, skin, sides=5 if k < 3 else 4, root=0.45, up=(0, 0, -1),
                 v=(0.4, 0.97), upto=2 if k == 0 else 1 if k < 3 else 0)


def _paper_tie(fig: kit.Figure) -> None:
    """A folded white paper wrapped round the hair at the tie, bound with gold cords, its two folded ends standing
    out to the sides like a flat bow, a bell under the knot."""
    skin = fig.chain_skin("tail_1", "tail_2")
    c = np.array(TIE) + (0.0, 0.3, 0.0)
    fig.sweep([c + (0, 1.3, 0.1), c + (0, -1.3, -0.1)], (1.25, 1.0), "paper", skin, sides=6, up=(0, 0, -1))
    for dy in (1.0, -1.0):
        fig.sweep([c + (0, dy + 0.2, 0), c + (0, dy - 0.2, 0)], (1.38, 1.12), "gold", skin, sides=6, up=(0, 0, -1),
                  upto=1)
    for sgn in (1.0, -1.0):
        for lift, reach in ((1.5, 4.0), (-0.9, 3.4)):
            wing = [c + (sgn * 0.4, 0.0, -1.0), c + (sgn * reach * 0.55, 0.45 * lift, -1.5),
                    c + (sgn * reach, lift, -1.2)]
            fig.sweep(wing, [(0.35, 0.1), (0.95, 0.1), (0.7, 0.06)], "paper", skin, sides=4, up=(0, 0, -1), upto=1)
        cord = [c + (sgn * 0.3, -0.4, -1.2), c + (sgn * 1.3, -2.6, -2.0), c + (sgn * 1.2, -5.0, -2.2)]
        fig.sweep(cord, 0.12, "gold", skin, sides=3, upto=0)
        _tassel(fig, cord[-1], 2.2, "team", skin, width=0.4, upto=0)
    _bell(fig, c + (0.0, 0.6, -1.4), skin, size=1.1, upto=0)


def _crown(fig: kit.Figure) -> None:
    """Short strands that fan out from the crown over the roots of the others."""
    for k in range(9):
        az = 40.0 * k + 12.0
        path = [(0.0, 73.45, -0.35), fig.head_point(az, 72.25, 1.0), fig.head_point(az + 5.0, 70.4, 1.35)]
        a = math.radians(az)
        fig.lock(path, 2.3, 0.7, "head", sides=4, up=(math.sin(a), 0.6, math.cos(a)), root=0.4, v=(0.03, 0.3), upto=0)


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.5, hairline=70.8, temple=58.0, ear=76.0, v=(0.02, 0.6))
    _crown(fig)
    for layer in (FRINGE_BACK, FRINGE, LOOSE):
        fig.strands(layer)
    fig.strands(SIDE, mirror=True)
    _long_locks(fig)
    _back_hair(fig)
    _tail(fig)
    _paper_tie(fig)


# ---- the crescent and the mask ----

MOON_AT, MOON_RADIUS = np.array([0.5, 70.9, -7.4]), 9.0


def _moon_at(degrees: float, radius: float = MOON_RADIUS) -> np.ndarray:
    a = math.radians(degrees)
    return MOON_AT + radius * np.array([math.cos(a), math.sin(a), 0.0])


def _crescent(fig: kit.Figure) -> None:
    """The crescent moon behind her head: a blade widest at the upper left, a gold wire along its inside and stars
    hanging from its points."""
    n = fig.pick(15, 31, 31)  # the far levels thin the path: keep it round
    path, radii, wire = [], [], []
    for i in range(n):
        t = i / (n - 1)
        at, w = 232.0 - 252.0 * t, 1.9 * math.sin(math.pi * t ** 0.8) ** 0.9
        path.append(_moon_at(at))
        radii.append((max(w, 0.04), 0.34 if 0.0 < t < 1.0 else 0.0))
        wire.append(_moon_at(at, MOON_RADIUS - w - 0.55))
    fig.sweep(path, radii, "moon", "head", sides=4, up=(0, 0, 1), cap_start=False, cap_end=False)
    fig.sweep(wire, 0.13, "gold", "head", sides=3, upto=0)
    for at, drops in ((232.0, (1.6, 3.4)), (-20.0, (1.8, 3.8, 5.4))):
        top = _moon_at(at)
        with fig.no_outline():
            fig.sweep([top, top - (0.0, drops[-1], 0.0)], 0.06, "gold", "head", sides=3, upto=0)
        for k, drop in enumerate(drops):
            fig.gem(top - (0.0, drop, 0.0), 0.3 + 0.12 * k, "moon", "head", length=1.5, upto=0)


MASK_AT = (-58.0, 71.6, 1.7)  # azimuth, height and distance off the head
# The fox's face from the brow to the chin: (height on it, half-width, how far it stands out in the middle).
MASK_ROWS = ((2.1, 0.7, 0.55), (1.75, 1.75, 0.85), (0.9, 2.3, 1.05), (-0.1, 2.25, 1.25), (-1.0, 1.55, 1.75),
             (-1.75, 0.85, 2.05), (-2.15, 0.35, 1.8))


def _fox_mask(fig: kit.Figure) -> None:
    """A white fox mask pushed up to the right side of her head, tied with a ribbon."""
    front = _unit((-0.72, 0.42, 0.62))
    up = _unit(np.array([0.34, 1.0, -0.2]) - front * (front @ np.array([0.34, 1.0, -0.2])))
    side = np.cross(up, front)
    c = fig.head_point(*MASK_AT)
    n = fig.pick(9, 7, 5)
    rows = []
    for y, half, out in MASK_ROWS:
        points = []
        for k in range(n):
            t = -1.0 + 2.0 * k / (n - 1)
            nose = 0.7 * math.exp(-(t / 0.4) ** 2) * math.exp(-((y + 1.5) / 0.9) ** 2)
            points.append(c + up * y + side * half * t + front * (out * (1.0 - abs(t) ** 2.4) + nose - 0.5 * t * t))
        rows.append(((2.1 - y) / 4.25, points))
    fig.grid(rows, "extra_b", "head", outward=c - front * 6.0, back_rect="white", smooth_angle=70.0)
    fig.ball(c + up * -1.62 + front * 2.75, 0.26, "ink", "head", sides=5, upto=0)
    for sgn in (1.0, -1.0):
        base = c + up * 1.5 + side * sgn * 1.25 + front * 0.3
        tip = base + up * 2.6 + side * sgn * 0.75 - front * 0.2
        fig.sweep([base, (base + tip) / 2 + side * sgn * 0.12, tip], [(0.95, 0.4), (0.66, 0.3), 0.0], "white", "head",
                  sides=4, up=front, upto=2)
        fig.sweep([base + front * 0.3 + up * 0.3, tip - up * 0.7 + front * 0.12], [(0.5, 0.14), 0.0], "team", "head",
                  sides=3, up=front, upto=0)
    knot = c - side * 2.5 - front * 0.3  # the ribbon's knot at its outer cheek
    for dx, dy in ((0.9, -4.6), (-0.4, -5.6)):
        end = knot + (dx * 0.6 - 0.8, dy, dx)
        fig.lock([knot, (knot + end) / 2 + (-0.7, 0.4, 0.2), end], 1.0, 0.2, "head", rect="team", sides=4, up=front,
                 root=0.6, v=(0.5, 0.5), upto=0)
    _bell(fig, knot + (0.0, 0.3, 0.0), "head", size=1.0, upto=0)


# ---- robes ----

SKIRT = ((43.0, 5.85, 4.45, 0.2), (38.0, 8.0, 6.05, 0.1), (30.0, 10.2, 7.7, 0.0), (17.0, 11.95, 8.9, 0.0),
         (4.2, 12.9, 9.6, 0.0))
PLEATS = 16
SKIRT_BAND = 16.0  # the lowest inches of the skirt take the lower half of its rect: the pattern of the hem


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


def _skirt(fig: kit.Figure) -> None:
    """The wide divided skirt: sharp pleats, pinched between the legs toward the hem."""
    n = fig.pick(2 * PLEATS, 24, 12)
    hang = _hang(fig)

    def skin(p):
        return hang(p) if p[1] < 38.0 else fig.skin("pelvis")
    y_top, y_hem = SKIRT[0][0], SKIRT[-1][0]
    rows = []
    for y, rs, rf, z in SKIRT:
        s = (y_top - y) / (y_top - y_hem)
        points = []
        for k in range(n):
            az = -180.0 + 360.0 * k / n
            a = math.radians(az)
            pleat = 1.0 + (0.045 if k % 2 else -0.035) * min(1.0, s * 3.0)
            split = 1.0 - 0.07 * s * s * math.exp(-(min(abs(az), 180.0 - abs(az)) / 14.0) ** 2)
            points.append((rs * pleat * split * math.sin(a), y, z + rf * pleat * split * math.cos(a)))
        v = 0.5 * (y_top - y) / (y_top - y_hem - SKIRT_BAND) if y > y_hem + SKIRT_BAND else \
            1.0 - 0.5 * (y - y_hem) / SKIRT_BAND
        rows.append((v, points))
    _halves(fig, rows, "skirt", skin, (0.0, 25.0, 0.0), closed=True)
    with fig.no_outline():
        fig.disc((0.0, y_hem + 0.6, 0.0), 0.05, 9.2, "lining", skin, normal=(0, -1, 0), squash=12.6 / 9.4)


# The open over-robe: (height, half-width, half-depth, z of the centre, half-angle of the opening at the front, v).
ROBE = ((60.3, 2.9, 2.6, 0.0, 74.0, 0.0), (59.3, 5.0, 3.4, 0.0, 54.0, 0.05), (57.4, 7.4, 4.3, 0.1, 37.0, 0.12),
        (52.0, 7.3, 5.75, 0.4, 32.0, 0.24), (45.0, 7.4, 6.0, 0.0, 32.0, 0.36), (37.0, 9.6, 7.5, -0.1, 32.0, 0.5),
        (26.0, 12.0, 9.2, -0.3, 33.0, 0.74), (15.5, 13.4, 10.5, -0.6, 35.0, 1.0))
ROBE_TAIL = 4.0  # how much longer it is at the back


def _robe_rows(fig: kit.Figure) -> list:
    n = fig.pick(17, 13, 9)
    rows = []
    for i, (y, rs, rf, z, opening, v) in enumerate(ROBE):
        points = []
        for k in range(n):
            a = math.radians(opening + (360.0 - 2.0 * opening) * k / (n - 1))
            back = (1.0 - math.cos(a)) / 2.0
            drop = ROBE_TAIL * back ** 2 * max(0.0, (45.0 - y) / (45.0 - ROBE[-1][0]))
            points.append(np.array([rs * math.sin(a), y - drop, z + rf * math.cos(a)]))
        rows.append((v, points))
    return rows


def _over_robe(fig: kit.Figure) -> None:
    """The dancer's over-robe: white, open at the front, embroidered with the moon over clouds, edged in gold and held
    at the chest by a cord."""
    skin = _hang(fig)
    rows = _robe_rows(fig)
    _halves(fig, rows, "cloak", skin, (0.0, 36.0, 0.0), back_rect="lining")
    for k in (0, -1):
        edge = [points[k] for _, points in rows]
        fig.sweep([p + _unit(p * (1.0, 0.0, 1.0)) * 0.08 for p in edge], (0.42, 0.14), "gold", skin, sides=4,
                  up=(0, 0, 1), upto=1)
    hem = [p + _unit(p * (1.0, 0.0, 1.0)) * 0.05 for p in rows[-1][1]]
    fig.sweep(hem, 0.2, "gold", skin, sides=3, up=(0, 1, 0), upto=1)
    left, right = (np.array(rows[3][1][k]) + (0.0, 1.0, 0.25) for k in (0, -1))
    knot = np.array([0.0, 52.6, 6.75])
    for edge in (left, right):
        fig.sweep([edge, (edge + knot) / 2.0 + (0.0, -0.5, 0.5), knot], 0.2, "gold", "chest", sides=4, upto=1)
        fig.ball(edge, 0.42, "moon", "chest", sides=5, upto=0)
    for sgn in (1.0, -1.0):
        loop = [knot, knot + (sgn * 1.0, 0.75, 0.25), knot + (sgn * 1.75, 0.1, 0.2), knot + (sgn * 0.95, -0.5, 0.25),
                knot]
        fig.sweep(loop, 0.18, "gold", "chest", sides=4, up=(0, 0, 1), upto=0)
        end = knot + (sgn * 0.7, -2.6, -0.35)
        fig.sweep([knot, (knot + end) / 2 + (sgn * 0.15, 0, 0.2), end], 0.15, "gold", "chest", sides=3, upto=0)
        _tassel(fig, end, 2.0, "team", "chest", width=0.36, upto=0)
    fig.ball(knot + (0.0, 0.0, 0.2), 0.36, "gold", "chest", sides=5, upto=0)


def _collars(fig: kit.Figure) -> None:
    """Three wrap-over collars, left over right."""
    layers = ((0.0, 0.42, 0.55, "white_light", 1), (0.7, 0.5, 0.55, "team", 1), (1.5, 0.6, 0.8, "brim", 2))
    for sgn, top in ((1.0, True), (-1.0, False)):
        lift = 0.1 if top else 0.0
        for shift, z_off, width, rect, upto in layers:
            path = []
            for y, x in ((60.4, 2.1), (59.0, 2.15), (56.5, 1.5), (53.5, 0.6), (50.0, -0.5), (46.9, -1.3)):
                xx = sgn * (x + shift * min(1.0, (60.6 - y) / 3.0 + 0.4))
                path.append(fig.torso_point(math.degrees(math.asin(np.clip(xx / 6.2, -1.0, 1.0))), y, z_off + lift))
                path[-1][0] = xx
            fig.sweep(path, (width, 0.2), rect, "chest", sides=4, up=(0, 0, 1), upto=upto)
    back = [np.array([2.45 * math.sin(math.radians(a)), 60.5, 0.3 + 2.2 * math.cos(math.radians(a))])
            for a in range(70, 291, 44)]
    fig.sweep(back, (0.25, 0.8), "white", "chest", sides=4, up=(0, 1, 0))


def _sash(fig: kit.Figure) -> None:
    """A gold brocade sash, a light-blue cord round it, a silver mirror at the front and two gold cords with bells
    and tassels."""
    fig.shell("torso", 41.4, 47.2, "extra_a", offset=lambda s: 0.8 + 0.75 * s, sides=14)
    fig.shell("torso", 44.0, 44.8, "team", offset=1.6, sides=14, upto=0)
    rf, zc = fig.radius("torso", 44.4)[1:]
    z = rf + zc + 1.75
    with fig.no_outline():
        fig.disc((0.0, 44.4, z + 0.12), 0.05, 1.35, "silver", "pelvis", normal=(0, 0, 1), front=(0, 1, 0), sides=12,
                 upto=1)
    fig.disc((0.0, 44.4, z), 1.2, 1.9, "gold", "pelvis", normal=(0, 0, 1), front=(0, 1, 0), sides=12)
    for k in range(8):  # eight points round the mirror
        a = math.radians(45.0 * k)
        at = np.array([math.sin(a), math.cos(a), 0.0])
        fig.gem(np.array([0.0, 44.4, z]) + at * 2.0, 0.24, "gold", "pelvis", axis=at, length=2.0, upto=0)
    for side, _ in fig.sides:
        joint = fig.pos(f"cord_{side}")
        dangle_tip = fig.rig.dangles[f"cord_{side}"][1]
        skin = fig.chain_skin("pelvis", f"cord_{side}")
        path = [joint + (0, 0.4, -0.3), joint + (dangle_tip - joint) * 0.5 + (0, 0, 0.3), dangle_tip]
        fig.sweep(path, 0.16, "gold", skin, sides=4, upto=1)
        _bell(fig, dangle_tip + (0, 0.2, 0), skin, size=1.15)
        _tassel(fig, dangle_tip + (0, -1.0, 0), 3.2, "team", skin, upto=1)


def _feet(fig: kit.Figure) -> None:
    """White split-toe socks on pale wooden sandals with two cross-bars."""
    for side, sgn in fig.sides:
        fig.foot(side, sole=None)
        fig.box((sgn * kit.HIP_X, 0.42, 2.05), (1.65, 0.2, 4.6), "wood", f"foot_{side}")
        for z in (-0.4, 3.9):
            fig.box((sgn * kit.HIP_X, 0.12, z), (1.5, 0.12, 0.45), "wood_dark", f"foot_{side}", upto=0)


def build(fig: kit.Figure) -> None:
    fig.neck()
    fig.head()
    for side, sgn in fig.sides:
        fig.shell(f"arm_{side}", 20.0, kit.ARM_END, "arm", sides=(12, 6, 4))
        fig.hand(side)
        _sleeve(fig, side, sgn)
    _feet(fig)
    fig.shell("torso", 43.5, 60.4, "torso", offset=0.25, sides=14, cap_hi="skin")
    _collars(fig)
    _sash(fig)
    _skirt(fig)
    _over_robe(fig)
    _hair(fig)
    _crescent(fig)
    _fox_mask(fig)


# ---- painting ----

def _fill(distance, soft: float = 0.07):
    """Coverage of a shape from its signed distance (negative inside), its edge `soft` wide."""
    return P.edge(-distance, 0.0, soft)


def _moon(x, y, cx: float, cy: float, r: float, turn: float = 35.0):
    """Signed distance of a crescent moon of radius r, open toward `turn` degrees."""
    a = math.radians(turn)
    whole = np.hypot(x - cx, y - cy) - r
    bite = np.hypot(x - cx - 0.45 * r * math.cos(a), y - cy - 0.45 * r * math.sin(a)) - 0.84 * r
    return np.maximum(whole, -bite)


CLOUD = ((-1.25, 0.05, 0.42), (-0.62, 0.42, 0.62), (0.22, 0.55, 0.72), (0.95, 0.2, 0.52), (1.45, 0.0, 0.3))


def _cloud(x, y, cx: float, cy: float, size: float):
    """Signed distance of a drawn cloud: round lobes on a flat base."""
    d = np.full(np.shape(x), 1e9)
    for dx, dy, r in CLOUD:
        d = np.minimum(d, np.hypot(x - cx - dx * size, y - cy - dy * size) - r * size)
    return np.maximum(d, cy - 0.12 * size - y)


def _bank(x, y, clouds) -> np.ndarray:
    """Signed distance of a bank of clouds (centre, height, size); everything under them belongs to it."""
    d = np.full(np.shape(x), 1e9)
    for cx, cy, size in clouds:
        for dx, dy, r in CLOUD:
            d = np.minimum(d, np.hypot(x - cx - dx * size, y - cy - dy * size) - r * size)
    return np.minimum(d, y - min(cy for _, cy, _ in clouds))


def _embroider(canvas: P.Canvas, name: str, img, gold, team, glint: float = 0.5) -> None:
    """Paints a rect of cloth with its gold thread and its panels of team colour."""
    canvas.put(name, img)
    canvas.set_team(name, team * (1.0 - gold))
    canvas.px(name)[...] = P.mix(canvas.px(name), GOLD, gold)
    canvas.masks(name)[..., 2] *= 1.0 - gold
    canvas.set_spec(name, gold, glint)


def _paint_sleeve(canvas: P.Canvas) -> None:
    """Drawn in inches as the sleeve hangs: clouds in the team colour along the hem, a moon and stars over them, a
    blue cord laced along the cuff."""
    u, v = canvas.uv("sleeve")
    y = np.interp(u * 6.0, range(7), (62.6, 60.5, 58.2, 52.2, 47.6, 44.4, 43.0))
    x = 5.0 + 23.8 * v
    img = P.flat(u, WHITE)
    pens = np.zeros_like(u)
    for pts in (((17.5, 57.8), (15.5, 54.5), (14.6, 51.0)), ((19.2, 57.6), (19.6, 54.0), (18.6, 50.5)),
                ((23.6, 58.0), (24.4, 55.4), (24.2, 53.0))):
        pens = np.maximum(pens, P.stroke(x * 0.15, y * 0.15, [(a * 0.15, b * 0.15) for a, b in pts],
                                         [0.03, 0.045, 0.0]))
    img = P.mix(img, WHITE_SHADE, np.maximum(pens, P.edge(-y, -44.6, 0.1)))
    back = _bank(x, y, ((6.0, 49.6, 1.6), (12.5, 48.2, 1.9), (18.4, 47.6, 2.0), (25.0, 48.3, 2.0)))
    front = _bank(x, y, ((9.0, 46.8, 1.7), (15.4, 45.8, 1.9), (22.2, 45.6, 1.9), (29.0, 46.2, 1.8)))
    img = P.mix(img, BLUE, _fill(back))
    img = P.mix(img, WHITE_LIGHT, _fill(np.abs(back) - 0.10))
    gold = np.maximum(_fill(np.abs(front) - 0.11), _fill(_moon(x, y, 21.4, 53.0, 1.55)))
    for cx, cy, r in ((24.6, 54.6, 0.7), (17.6, 55.2, 0.55), (18.2, 52.0, 0.4), (25.4, 51.4, 0.45), (12.8, 54.2, 0.6)):
        gold = np.maximum(gold, P.star(x, y, cx, cy, r))
    crest = np.hypot(x - 10.8, y - 56.0)  # her crest on the upper arm: a crescent in a ring
    gold = np.maximum(gold, np.maximum(_fill(np.abs(crest - 1.75) - 0.13), _fill(_moon(x, y, 10.7, 56.0, 1.05))))
    seam, fold = P.edge(-x, -7.45, 0.07), P.edge(y, 61.45, 0.05) * P.edge(x, 7.6, 0.07)
    gold = np.maximum(gold, _fill(np.abs(x - 26.2) - 0.12) + _fill(np.abs(x - 7.55) - 0.12))
    gold = np.maximum(gold, _fill(np.abs(y - 61.4) - 0.09, 0.05) * (x > 7.5))
    img = P.mix(img, BLUE, np.maximum(seam, fold))
    img = P.mix(img, WHITE_LIGHT, seam * _fill(np.abs(x - 6.4 - 0.5 * np.sin(y * 2.6)) - 0.14))
    img = P.mix(img, WHITE_LIGHT, fold * _fill(np.abs(y - 62.0 - 0.35 * np.sin(x * 2.2)) - 0.12, 0.05))
    lace = _fill(np.abs(x - 27.3 - 0.35 * np.sign(np.sin(y * 3.2))) - 0.16) * (np.abs(np.sin(y * 3.2)) > 0.35)
    img = P.mix(img, BLUE_SHADE, lace)
    _embroider(canvas, "sleeve", img, np.clip(gold, 0.0, 1.0), _fill(front))


def _robe_inches(u, v):
    """(inches from the seam down her back, height) of the over-robe's rect."""
    vs = [r[5] for r in ROBE]
    half = [math.radians(180.0 - r[4]) * (r[1] + r[2]) / 2.0 for r in ROBE]
    return (1.0 - u) * np.interp(v, vs, half), np.interp(v, vs, [r[0] for r in ROBE])


def _paint_over_robe(canvas: P.Canvas, rng) -> None:
    """A full moon over banks of clouds on her back, streaks of mist and stars to the front, a border in the team
    colour down the front edge."""
    u, v = canvas.uv("cloak")
    x, y = _robe_inches(u, v)
    img = P.flat(u, WHITE)
    img = P.mix(img, WHITE_SHADE, P.folds(rng, u, v, 6, depth=0.58) * P.edge(-y, -45.0, 1.0))
    far = _bank(x, y, ((0.0, 26.4, 3.0), (9.5, 24.6, 2.8), (18.5, 25.4, 2.8), (27.0, 24.0, 2.6)))
    near = _bank(x, y, ((4.5, 20.6, 2.9), (14.0, 19.4, 2.7), (23.0, 20.0, 2.7), (31.0, 19.4, 2.4)))
    moon = np.hypot(x, y - 40.6) - 4.4
    veil = np.minimum(_cloud(x, y, 4.2, 36.4, 1.7), _cloud(x, y, -1.4, 38.4, 1.3))
    img = P.mix(img, GOLD_PALE, _fill(moon, 0.1))
    img = P.mix(img, WHITE_LIGHT, _fill(veil, 0.1))
    img = P.mix(img, BLUE, _fill(far, 0.1))
    img = P.mix(img, WHITE_LIGHT, _fill(np.abs(far) - 0.14, 0.1))
    gold = _fill(np.abs(near) - 0.16, 0.1)
    gold = np.maximum(gold, _fill(np.abs(moon) - 0.14, 0.1) * (1.0 - _fill(veil, 0.1)))
    gold = np.maximum(gold, _fill(np.abs(veil) - 0.11, 0.1))
    for cx, cy, r in ((9.0, 43.0, 0.9), (12.5, 37.6, 0.7), (7.2, 33.0, 0.6), (15.6, 32.4, 1.0), (20.4, 36.0, 0.7),
                      (19.6, 29.6, 0.7), (9.4, 50.6, 0.7), (6.0, 47.6, 0.5), (12.0, 29.0, 0.6)):
        gold = np.maximum(gold, P.star(x, y, cx, cy, r))
    edge = np.interp(v, [r[5] for r in ROBE], [math.radians(180.0 - r[4]) * (r[1] + r[2]) / 2.0 for r in ROBE]) - x
    border = _fill(edge - 1.7, 0.06) * (y < 59.4)
    gold = np.maximum(gold, _fill(np.abs(edge - 1.75) - 0.11, 0.06))
    beads = np.hypot(edge - 0.95, ((y + 0.6) % 1.9) - 0.95) - 0.3
    gold = np.maximum(gold * (1.0 - border), border * np.maximum(_fill(beads, 0.06), _fill(np.abs(edge - 1.72) - 0.1,
                                                                                         0.06)))
    _embroider(canvas, "cloak", img, gold, np.maximum(_fill(near, 0.1), border))


def _paint_skirt(canvas: P.Canvas) -> None:
    """The pleats in two tones with a pen line in each; the moon's phases on a white band at the hem, stars above."""
    u, v = canvas.uv("skirt")
    pleat = (u * PLEATS / 2.0) % 1.0
    t = np.clip(v / 0.12, 0.0, 1.0)
    img = P.flat(u, (232, 232, 232))
    img = P.mix(img, (196, 196, 202), P.edge(0.36 * t - pleat, 0.0, 0.01))
    img = P.mix(img, (158, 160, 176), P.edge(0.035 * t - np.abs(pleat - 0.02), 0.0, 0.01))
    x, y = u * 39.0, np.where(v > 0.5, (1.0 - v) * 2.0 * SKIRT_BAND, SKIRT_BAND + 4.0)  # inches over the hem
    band = _fill(np.abs(y - 2.6) - 1.5)
    gold = np.maximum(_fill(np.abs(np.abs(y - 2.6) - 1.6) - 0.16), _fill(np.abs(y - 0.35) - 0.14))
    cell, k = (x / 2.6) % 1.0, np.floor(x / 2.6)
    dx = (cell - 0.5) * 2.6
    phase = np.where(k % 5 < 4, (k % 5 - 1.5) * 0.62, 9.0)
    disc = np.hypot(dx, y - 2.6) - 0.88
    dark = np.where(phase > 5.0, 1e9, np.hypot(dx - phase, y - 2.6) - 0.80)
    gold = np.maximum(gold, _fill(np.maximum(disc, -dark)))
    for cx, cy, r in ((3.2, 7.0, 0.8), (8.8, 9.4, 0.6), (14.0, 6.4, 0.7), (19.6, 8.6, 0.9), (25.0, 6.6, 0.6),
                      (30.4, 9.2, 0.8), (35.8, 7.0, 0.7), (11.6, 12.6, 0.5), (27.8, 12.8, 0.5)):
        gold = np.maximum(gold, P.star(x, y, cx, cy, r))
    canvas.put("skirt", img)
    canvas.set_team("skirt", np.ones_like(u))
    tone = canvas.px("skirt") / P.C.rgb(P.TEAM_GREY)
    img = P.mix(canvas.px("skirt"), np.clip(P.C.rgb(WHITE_LIGHT) * tone, 0.0, 1.0), band)
    canvas.px("skirt")[...] = P.mix(img, P.C.rgb(GOLD) * np.clip(tone, 0.0, 1.0), gold)
    canvas.masks("skirt")[..., 2] *= (1.0 - band) * (1.0 - gold)
    canvas.set_spec("skirt", gold, 0.45)


def _paint_sash(canvas: P.Canvas) -> None:
    """Gold brocade: a lattice of diamonds between two blue borders."""
    u, v = canvas.uv("extra_a")
    img = P.flat(u, GOLD)
    a, b = (u * 14.0 + v * 2.0) % 1.0, (u * 14.0 - v * 2.0) % 1.0
    lattice = np.maximum(P.edge(-np.abs(a - 0.5), -0.06, 0.02), P.edge(-np.abs(b - 0.5), -0.06, 0.02))
    img = P.mix(img, GOLD_SHADE, lattice)
    studs = np.maximum(np.minimum(np.abs(a), 1.0 - a), np.minimum(np.abs(b), 1.0 - b))
    img = P.mix(img, GOLD_PALE, P.edge(-studs, -0.16, 0.02))
    rim = P.band(v, 0.0, 0.13) + P.band(v, 0.87, 1.01)
    img = P.mix(img, WHITE_LIGHT, rim)
    img = P.mix(img, BLUE_SHADE, P.band(v, 0.05, 0.085) + P.band(v, 0.915, 0.95))
    img = P.mix(img, P.shade(GOLD_SHADE, 0.7), P.band(v, 0.125, 0.15) + P.band(v, 0.85, 0.875))
    canvas.put("extra_a", img)
    canvas.set_spec("extra_a", 1.0 - rim, 0.4)


def _paint_collar(canvas: P.Canvas) -> None:
    """The outer collar (u across it, 0.5 in the middle of its face; v along it): white silk between gold cords, a
    row of small crescents."""
    u, v = canvas.uv("brim")
    x, y = (u - 0.5) * 3.3, v * 15.0
    img = P.flat(u, WHITE_LIGHT)
    img = P.mix(img, BLUE, _fill(np.abs(np.abs(x) - 0.42) - 0.05, 0.02))
    gold = np.maximum(P.edge(np.abs(x), 0.62, 0.02), _fill(_moon(x, (y % 2.2) - 1.1, 0.0, 0.0, 0.3, 90.0), 0.025))
    canvas.put("brim", P.mix(img, GOLD, gold))
    canvas.set_spec("brim", gold, 0.5)


def _paint_mask(canvas: P.Canvas) -> None:
    """The fox mask: v from the brow to the chin; its right half mirrors the left."""
    u, v = canvas.uv("extra_b")
    half = np.interp(v * 4.25, [2.1 - r[0] for r in MASK_ROWS], [r[1] for r in MASK_ROWS])
    x, y = np.abs(u - 0.5) * 2.0 * half, 2.1 - v * 4.25
    img = P.flat(u, WHITE_LIGHT)
    img = P.mix(img, WHITE_SHADE, _fill(0.45 + 0.35 * (y + 2.2) - x, 0.04) * P.edge(-y, 0.6, 0.05))
    eye = [(0.42, -0.02), (0.85, 0.34), (1.45, 0.62)]
    img = P.mix(img, ROSE, P.stroke(x, y, [(0.36, -0.12), (0.9, 0.36), (1.85, 0.86)], [0.1, 0.52, 0.02]))
    img = P.mix(img, INK, P.stroke(x, y, eye, [0.08, 0.26, 0.05]))
    img = P.mix(img, GOLD, P.stroke(x, y, [(0.3, 0.75), (0.75, 1.15), (1.05, 1.1)], [0.05, 0.24, 0.03]))
    crest = np.maximum(_fill(_moon(x, y, 0.0, 1.35, 0.42, 90.0), 0.03), P.stroke(x, y, [(0.0, 0.75), (0.0, 0.2)],
                                                                                [0.14, 0.02]))
    img = P.mix(img, BLUE_SHADE, crest)
    for x0, y0, x1, y1 in ((1.05, -0.5, 1.95, -0.2), (1.0, -0.78, 1.75, -0.72), (0.9, -1.05, 1.5, -1.2)):
        img = P.mix(img, BLUE_SHADE, P.stroke(x, y, [(x0, y0), (x1, y1)], [0.13, 0.02]))
    img = P.mix(img, INK, P.stroke(x, y, [(0.0, -1.95), (0.32, -1.8), (0.55, -1.5)], [0.05, 0.06, 0.02]))
    canvas.put("extra_b", img)


def _paint_limbs(canvas: P.Canvas) -> None:
    P.paint_bands(canvas, "arm", [(0.0, 1.0, WHITE)])
    glove.paint(canvas, GLOVES)
    u, v = canvas.uv("foot")
    sock = P.mix(P.flat(u, WHITE_LIGHT), WHITE_SHADE, P.edge(np.abs(u - 0.5), 0.34, 0.01))
    sock = P.mix(sock, INK, P.edge(-np.abs(u - 0.47), -0.012, 0.005) * P.band(v, 0.8, 1.0))   # the split toe
    strap, seam = (np.maximum(P.segment(u, v, (0.47, 0.8), (0.2, 0.52), width),
                              P.segment(u, v, (0.47, 0.8), (0.77, 0.52), width)) for width in (0.08, 0.02))
    canvas.put("foot", P.mix(P.mix(sock, BLUE_SHADE, strap), GOLD, seam))


def _paint_robe(canvas: P.Canvas, rng) -> None:
    """The under-robe: hardly more than its folds is seen."""
    u, v = canvas.uv("torso")
    img = P.mix(P.flat(u, WHITE), WHITE_SHADE, P.edge(np.abs(u - 0.5), 0.36, 0.01))
    canvas.put("torso", P.mix(img, WHITE_SHADE, P.folds(rng, u, v, 7, depth=0.5) * P.band(np.abs(u - 0.5), 0.14, 0.5)))


def _paint_head(canvas: P.Canvas) -> None:
    """A calm face with lowered lashes; the outer corners of the eyes are painted rose, as the shrine's dancers do."""
    face = P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=(242, 186, 66), iris_dark=(168, 96, 44),
                  iris_light=(255, 240, 164), eye_shape="sharp", eye_size=1.08, pupil="round", lash=(44, 46, 96),
                  lash_weight=1.2, eyeshadow=(236, 164, 168), brow="soft", brow_colour=(118, 128, 184), mouth="smile",
                  lip=(206, 96, 110), blush=0.5, blush_colour=(252, 172, 188), hairline=3.6)
    P.paint_face(canvas, face)
    u, v = canvas.uv("face")
    x, y = (u - 0.5) * P.FACE_ARC, (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    liner = P.stroke(np.abs(x), y, [(3.2, -0.42), (3.55, -0.02), (4.05, 0.5)], [0.05, 0.24, 0.02])
    img = P.mix(canvas.px("face"), ROSE, 0.9 * liner)
    canvas.px("face")[...] = P.mix(img, (84, 48, 56), P.edge(-np.hypot(x + 2.9, y + 1.32), -0.075, 0.012))  # a mole
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, tips=(HAIR_TIPS,), tips_at=0.72)


def paint(canvas: P.Canvas, rng) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    _paint_head(canvas)
    _paint_limbs(canvas)
    _paint_robe(canvas, rng)
    _paint_sleeve(canvas)
    _paint_over_robe(canvas, rng)
    _paint_skirt(canvas)
    _paint_sash(canvas)
    _paint_collar(canvas)
    _paint_mask(canvas)
