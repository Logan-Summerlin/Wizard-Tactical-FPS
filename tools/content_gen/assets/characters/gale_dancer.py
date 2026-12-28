"""Gale Dancer (Lantern Wardens): the order's messenger and scout, a cheerful wind mage who cannot stand still; white
cloth, gold trim, sky-blue scarf, vest, sash and flying sleeves, feathers wherever they will hold."""

import math

import numpy as np

from .. import quat as Q
from . import glove, kit, paint as P
from .rig import Dangle

NAME = "gale_dancer"
TEAM = "wardens"
HOLDS = "gale_staff"

BUILD = kit.Build(bust=0.9, waist=0.94, hips=0.96, shoulders=0.97, arms=0.95, legs=0.95, head=1.06)

W = P.WARDENS
CLOTH, CLOTH_SH, CLOTH_LIGHT = W.cloth, W.cloth_shade, W.cloth_light
SECOND, SECOND_SH = W.second, W.second_shade
GOLD = W.trim
TEAM_LIGHT, TEAM_SH = (232, 232, 232), (182, 182, 194)  # painted under the team mask (light and fold)

HAIR, HAIR_DARK, HAIR_LIGHT = (150, 232, 186), (76, 180, 148), (232, 255, 236)
HAIR_TIPS = ((196, 246, 190), (244, 252, 206))  # mint that runs out in pale lemon
SKIN, SKIN_SHADE = (255, 231, 214), (242, 190, 176)
IRIS, IRIS_DARK, IRIS_LIGHT = (250, 176, 48), (150, 76, 30), (232, 255, 150)

SWATCHES = {
    "gold": P.Swatch(GOLD, spec=0.65),
    "enamel": P.Swatch(W.metal, spec=0.55),
    "cloth": CLOTH_LIGHT,
    "leather": (214, 176, 124),
    "lining": SECOND_SH,
    "ribbon": P.Swatch((0, 0, 0), team=True),
    "glass": P.Swatch((176, 238, 222), spec=0.7, illum=0.35),
}
# Tan riding gloves with a gold rim, plate and buckle and a wind-glass stone.
GLOVES = glove.Look((186, 134, 86), (134, 90, 62), (222, 176, 122), trim=GOLD, plate=GOLD, gem=(150, 232, 210),
                    buckle=GOLD, seam=(236, 206, 150))

# Her own joints: two hair tails of three, two scarf ends of three, two sash ends of two, a sleeve each, the chime.
_TAIL = ((5.6, 71.0, -1.8), (10.4, 62.0, -5.4), (11.6, 46.0, -7.0), (10.4, 25.0, -7.4))
_SCARF = ((1.8, 59.4, -4.4), (4.0, 49.5, -9.6), (6.2, 38.0, -12.2), (8.0, 25.0, -14.6))
_SASH = ((1.0, 41.6, -5.8), (2.6, 33.0, -9.4), (3.8, 23.0, -12.0))
_CHARM = ((-6.4, 41.0, 4.6), (-8.0, 32.0, 6.6))


def _mirror(points, sgn: float) -> list:
    """Points of her left side on the side `sgn`."""
    return [(sgn * x, y, z) for x, y, z in points]


def _chain(name: str, parent: str, points, dangles) -> list:
    """Joints named name, name2, ... along points; the last point is the tip of the last."""
    out = []
    for k, dangle in enumerate(dangles):
        here = name + (str(k + 1) if k else "")
        out.append((here, parent, points[k], dangle(points[-1] if k == len(dangles) - 1 else None)))
        parent = here
    return out


def _swing(stiffness: float, damping: float, hang: float, limit: float, radius: float = 0.8):
    """What makes a Dangle once the tip of its chain is known (None but for the last joint)."""
    return lambda tip: Dangle(tip=tip, stiffness=stiffness, damping=damping, hang=hang, limit=limit, radius=radius)


def _joints() -> list:
    """All her own joints, both sides."""
    out = []
    for side, sgn in kit.Figure.sides:
        out += _chain(f"tail_{side}", "head", _mirror(_TAIL, sgn),
                      (_swing(50.0, 5.0, 0.8, 45.0), _swing(40.0, 4.5, 0.9, 55.0), _swing(34.0, 4.0, 0.95, 60.0, 1.8)))
        out += _chain(f"scarf_{side}", "neck", _mirror(_SCARF, sgn),
                      (_swing(45.0, 5.0, 0.9, 60.0), _swing(36.0, 4.0, 1.0, 70.0), _swing(30.0, 3.5, 1.0, 75.0, 1.8)))
        out += _chain(f"sash_{side}", "pelvis", _mirror(_SASH, sgn),
                      (_swing(60.0, 5.0, 0.8, 50.0), _swing(40.0, 4.0, 0.95, 65.0, 1.2)))
        out += _chain(f"sleeve_{side}", f"forearm_{side}", _mirror(((23.0, 56.8, 0.0), (23.6, 49.0, 0.0)), sgn),
                      (_swing(50.0, 4.5, 0.9, 55.0, 2.6),))
    return out + _chain("charm", "pelvis", _CHARM, (_swing(70.0, 4.0, 0.8, 55.0, 0.5),))


JOINTS = _joints()

# A cheerful head tilt.
STANCE = {"head": Q.chain(Q.rz(-6.0), Q.rx(-2.0))}


def _unit(v) -> np.ndarray:
    """v at length 1."""
    v = np.asarray(v, np.float64)
    return v / np.linalg.norm(v)


def _halves(fig: kit.Figure, rows, rect: str, skin, outward, back_rect: str | None = None) -> None:
    """A sheet as two grids that meet in its middle column, each with the whole rect: the picture is drawn at twice the
    size and mirrored about the seam (u = 1). rows as Figure.grid's."""
    middle = len(rows[0][1]) // 2
    for half in ([(v, p[:middle + 1]) for v, p in rows], [(v, p[middle:][::-1]) for v, p in rows]):
        fig.grid(half, rect, skin, outward=outward, back_rect=back_rect, rim=False)


def _feathers(fig: kit.Figure, root, sgn: float, table, skin, up=(1.0, 0.0, 0.35), lods=(2, 1, 0)) -> None:
    """A small wing: feathers from `root`, each (up, back, out, width)."""
    root = np.asarray(root, np.float64)
    for k, (dy, dz, dx, width) in enumerate(table):
        mid = root + (sgn * dx * 0.65, dy * 0.45, dz * 0.5)
        fig.lock([root, mid, root + (sgn * dx, dy, dz)], width, 0.36, skin, rect="brim", sides=4,
                 up=(sgn * up[0], up[1], up[2]), root=0.4, v=(0.0, 1.0), upto=lods[min(k, len(lods) - 1)])


def _bead(fig: kit.Figure, centre, r: float, rect: str, skin, upto: int = 0) -> None:
    """A small round bead, bell or knot."""
    c = np.asarray(centre, np.float64)
    fig.sweep([c + (0.0, r * y, 0.0) for y in (1.0, 0.5, -0.5, -1.0)], [0.35 * r, 0.95 * r, 0.95 * r, 0.35 * r],
              rect, skin, sides=5, smooth_angle=44.0, upto=upto)


# ---- hair ----

S = kit.Strand
CROWN = 72.5
# The wind has blown the fringe to her right: strands sweep across her forehead from a parting on her left.
FRINGE_BACK = [S(az, tip, sweep=sw, width=2.8, thick=0.7, lift=0.35, root=CROWN, base=0.4, sides=4, upto=2)
               for az, tip, sw in ((-54, 67.2, -8), (-26, 68.6, -8), (2, 68.8, -6), (30, 68.8, 6), (56, 67.0, 8))]
FRINGE = [S(az, tip, sweep=sw, width=w, thick=0.8, lift=lift, flick=fl, root=CROWN, base=0.35, sides=4,
            upto=2 if k % 2 == 0 else 1)
          for k, (az, tip, sw, w, lift, fl) in enumerate((
              (-46, 65.0, -20, 2.2, 0.85, 0.7), (-34, 66.6, -20, 2.4, 1.0, 0.45), (-20, 67.5, -22, 2.4, 1.1, 0.3),
              (-6, 67.8, -22, 2.4, 1.2, 0.25), (7, 67.4, -20, 2.4, 1.25, 0.2), (17, 67.9, -14, 2.2, 1.15, 0.15),
              (26, 67.2, 6, 2.2, 1.05, 0.15), (36, 67.4, 16, 2.3, 1.0, 0.3), (48, 65.6, 18, 2.2, 0.85, 0.6)))]
LOOSE = [S(12, 66.5, sweep=-19, width=1.0, thick=0.5, lift=1.55, flick=0.3, root=CROWN, base=0.4, sides=4, upto=0),
         S(30, 66.8, sweep=26, width=0.9, thick=0.5, lift=1.4, flick=0.6, root=CROWN, base=0.4, sides=4, upto=0)]
# Before the ears: long wisps that flick forward and out. Mirrored.
SIDE = [S(70, 59.0, sweep=-4, width=2.3, thick=1.0, lift=0.85, flick=1.3, root=71.4, base=0.45, upto=2),
        S(80, 61.4, sweep=6, width=1.9, thick=0.9, lift=0.95, flick=2.2, root=71.4, base=0.45, sides=4)]
NAPE = [S(108, 61.8, sweep=-4, width=1.6, thick=0.7, lift=0.35, flick=1.2, root=66.6, base=0.3, sides=4, upto=0),
        S(140, 61.0, sweep=8, width=1.6, thick=0.7, lift=0.3, flick=1.6, root=65.4, base=0.3, sides=4, upto=0),
        S(171, 61.4, sweep=-5, width=2.6, thick=0.7, lift=0.4, flick=0.9, root=71.6, base=0.45, sides=4, upto=1),
        S(166, 60.2, sweep=6, width=1.5, thick=0.7, lift=0.3, flick=1.3, root=65.0, base=0.3, sides=4, upto=0)]
# Hair drawn from the parting at the back to the ties: (azimuth, height) of the roots.
PULLED = ((24.0, 72.0), (52.0, 71.4), (178.0, 72.0), (177.0, 69.4), (176.0, 66.8), (170.0, 64.4), (148.0, 63.6),
          (128.0, 63.6), (108.0, 63.8), (90.0, 65.4))


def _pulled(fig: kit.Figure, tie, sgn: float) -> None:
    """Locks drawn from the parting and the nape to a tie."""
    for k, (az, y) in enumerate(PULLED):
        a, low = math.radians(sgn * az), az < 130.0 and y < 70.0
        mid = fig.head_point(sgn * (az + 104.0) / 2.0, (y + 71.2) / 2.0 + 0.5, 0.95 if y < 72.0 else 1.1)
        fig.lock([fig.head_point(sgn * az, y, 0.35), mid, tie - (sgn * 0.5, 0.0, 0.0)], 2.7, 0.9, "head", sides=4,
                 up=(math.sin(a), 0.5, math.cos(a)), root=0.75, v=(0.3, 0.6) if low else (0.05, 0.4),
                 upto=0 if k % 2 else 1)


# A tail's middle line from its tie (her left), and its locks: (outward, back, tip, width, thickness, sway).
TAIL_LINE = (_TAIL[0], (7.6, 72.6, -2.6), (10.0, 70.0, -4.4), (11.6, 62.0, -6.2), (12.2, 52.0, -7.2),
             (11.8, 42.0, -7.4))
TAIL_LOCKS = ((0.0, 0.0, (10.6, 23.0, -7.2), 4.5, 3.0, 0.5), (1.5, 0.3, (14.2, 28.6, -6.0), 3.3, 2.2, 0.9),
              (-1.3, 0.8, (7.6, 27.0, -9.6), 3.2, 2.2, -0.7), (0.4, -1.4, (12.6, 32.6, -3.6), 2.8, 1.8, 0.8),
              (2.0, 0.6, (17.2, 38.4, -6.6), 1.9, 1.2, 0.5), (-1.6, 1.4, (8.4, 37.0, -12.0), 1.9, 1.2, -0.6))


def _tail(fig: kit.Figure, side: str, sgn: float) -> None:
    """One very long tail: a mass of locks that leaps up out of its tie, swells and streams out in points."""
    skin = fig.chain_skin("head", f"tail_{side}", f"tail_{side}2", f"tail_{side}3")
    flip = np.array([sgn, 1.0, 1.0])
    for k, (out, back, tip, width, thick, sway) in enumerate(TAIL_LOCKS):
        line = TAIL_LINE if tip[1] < 34.0 else TAIL_LINE[:5]
        path = []
        for i, p in enumerate(line):
            spread = min(1.0, 0.4 * i)
            wave = sway * math.sin(1.3 * i)
            path.append((np.array(p) + (out * spread + wave, 0.0, -back * spread + 0.5 * wave)) * flip)
        path.append(np.array(tip) * flip)
        up = (0.3 * sgn, 0.4, -1.0) if k in (2, 5) else (sgn, 0.4, -0.5 if k == 0 else 0.2)  # its light side
        full = fig.pick(1.0, 1.0, 1.5)  # far away fewer locks have to look as thick
        fig.lock(path, width * full, thick * full, skin, sides=5 if k < 3 else 4, up=up, root=0.42, v=(0.05, 0.96),
                 upto=2 if k < 2 else 1 if k < 3 else 0)


def _tie(fig: kit.Figure, tie, sgn: float) -> None:
    """A gold ring round the root of a tail with a wing on it and two ribbons in the team colour."""
    out = _unit((sgn, 0.55, -0.35))
    for shift, r in ((0.0, 1.35), (0.75, 1.2)):
        c = tie + out * shift
        fig.sweep([c - out * 0.28, c + out * 0.28], r, "gold", "head", sides=6, up=(0, 0, 1),
                  upto=2 if shift == 0.0 else 0)
    root = tie + out * 0.6 + (0.0, 1.0, 0.3)
    _feathers(fig, root, sgn, ((6.6, -1.4, 1.4, 2.0), (5.4, -3.8, 2.0, 1.9), (3.2, -5.4, 2.4, 1.7),
                               (3.8, -0.6, 2.0, 1.5)), "head", lods=(2, 1, 0))
    for dx, dz, drop in ((0.8, 1.8, 5.6), (2.0, 2.6, 4.0)):
        end = tie + (sgn * dx, -drop, dz)
        fig.lock([tie + (0, 0, 0.6), (tie + end) / 2.0 + (sgn * 0.9, 0.3, 0.5), end], 1.4, 0.25, "head", rect="ribbon",
                 sides=4, up=(sgn * 0.5, 0, 1), root=0.55, v=(0.5, 0.5), upto=1 if drop > 5.0 else 0)


def _hair(fig: kit.Figure) -> None:
    """All of her hair, from the cap outward."""
    fig.hair_cap(thick=0.5, hairline=70.8, temple=58.0, ear=78.0, nape=63.4, v=(0.42, 0.6))
    for layer in (FRINGE_BACK, FRINGE, LOOSE):
        fig.strands(layer)
    fig.strands(SIDE, mirror=True)
    fig.strands(NAPE, mirror=True)
    for side, sgn in fig.sides:
        tie = fig.pos(f"tail_{side}")
        _pulled(fig, tie, sgn)
        _tail(fig, side, sgn)
        _tie(fig, tie, sgn)
    curl = [(0.0, 73.0, 0.0), (0.3, 74.3, 0.6), (1.1, 75.2, 1.7), (2.3, 75.1, 2.7), (3.0, 74.2, 3.1)]
    fig.lock(curl, 1.2, 0.6, "head", up=(0, 0, 1), sides=4, root=0.7, v=(0.1, 0.55), upto=1)  # a cowlick


# ---- scarf, vest, sleeves ----

# The turns of the scarf: (half-width, half-depth, height at the front, at the back, z, thickness).
COWL = ((5.5, 4.7, 57.9, 59.6, 0.3, 1.45), (3.9, 3.6, 60.0, 61.2, 0.3, 1.3))


def _scarf(fig: kit.Figure) -> None:
    """A thick scarf wound twice round her neck, a gold feather for a pin, two long ends that stream out behind."""
    n = fig.pick(13, 11, 8)
    for k, (rs, rf, front, back, z, thick) in enumerate(COWL):
        ring = []
        for i in range(n):
            a = math.radians(170.0 + 380.0 * i / (n - 1))  # a full turn and a little more, from the nape
            y = front + (back - front) * (1.0 - math.cos(a)) / 2.0 + 0.25 * math.sin(3.0 * a + k)
            ring.append((rs * math.sin(a), y, z + rf * math.cos(a)))
        fig.sweep(ring, [(thick, thick * (0.8 + 0.12 * (i % 2))) for i in range(n)], "headgear",
                  ("neck", "chest", 0.25 + 0.4 * k), sides=6, up=(0, 1, 0), cap_start=False, cap_end=False)
    pin = np.array([-2.2, 58.0, 6.1])
    _feathers(fig, pin, -1.0, ((-1.6, 0.0, 3.2, 1.2), (-2.6, 0.2, 2.2, 1.1)), "chest", up=(0.0, 0.0, 1.0), lods=(1, 0))
    _bead(fig, pin, 0.62, "gold", "chest", upto=1)
    for side, sgn in fig.sides:
        pts = [np.array(p) for p in _mirror(_SCARF, sgn)]
        skin = fig.chain_skin("neck", f"scarf_{side}", f"scarf_{side}2", f"scarf_{side}3")
        line = [pts[0] + (0, 0.8, 1.0), pts[0], (pts[0] + pts[1]) / 2 + (-sgn * 0.3, 0.6, -0.6), pts[1],
                (pts[1] + pts[2]) / 2 + (sgn * 0.8, 0, -0.4), pts[2], (pts[2] + pts[3]) / 2 + (0, 0, 0.3), pts[3]]
        _band(fig, line, (1.3, 1.6, 2.0, 2.3, 2.5, 2.6, 2.8, 3.0), "cloak", skin, tail=2.4)


def _band(fig: kit.Figure, line, halves, rect: str, skin, tail: float) -> None:
    """A band of cloth along `line`, seen from both sides, half as wide as `halves` says, with a soft fold down it and
    its end cut out by `tail` inches like a swallow's tail."""
    n = fig.pick(4, 2, 2)
    rows = []
    for i, (p, half) in enumerate(zip(line, halves)):
        s = i / (len(line) - 1)
        points = []
        for k in range(n + 1):
            t = -1.0 + 2.0 * k / n
            cut = tail * (1.0 - abs(t)) if i == len(line) - 1 else 0.0
            fold = 0.45 * math.cos(2.2 * t + 3.0 * s) * min(1.0, 3.0 * s)
            points.append(np.asarray(p, np.float64) + (half * t, cut, fold))
        rows.append((s, points))
    fig.grid(rows, rect, skin, outward=(0.0, 45.0, 0.0), back_rect=rect)


VEST_OPEN = 20.0  # half-angle of its opening at the front


def _torso(fig: kit.Figure) -> None:
    """The white tunic with a laced front, and over it a cropped vest in the team colour that ends in two points."""
    fig.shell("torso", 40.0, 60.0, "torso", offset=fig.pick(0.2, 0.0, -0.7), sides=16)
    n = fig.pick(12, 14, 8)
    rows = []

    def skin(p):
        row = kit.row_at(fig.torso_rows, float(p[1]))
        return fig.skin(row[4], row[5], row[6])
    for v, y in ((0.0, 59.2), (0.2, 57.4), (0.55, 52.2), (1.0, 47.0)):
        points = []
        for k in range(n + 1):
            az = VEST_OPEN + (360.0 - 2.0 * VEST_OPEN) * k / n
            front = math.exp(-(min(az, 360.0 - az) - VEST_OPEN) ** 2 / 900.0)
            points.append(fig.torso_point(az, y - (2.6 * front if v == 1.0 else 0.0), 0.65 + 0.2 * v))
        rows.append((v, points))
    _halves(fig, rows, "extra_a", skin, (0.0, 52.0, 0.0), back_rect="lining")


# A sleeve: (distance from the body axis, radius over the arm, depth below it, front to back, v)
SLEEVE = ((11.6, 2.1, 2.1, 2.2, 0.0), (15.0, 2.1, 2.6, 2.3, 0.2), (19.0, 2.3, 4.0, 2.6, 0.46),
          (23.0, 2.7, 6.6, 3.1, 0.74), (26.6, 3.1, 9.6, 3.4, 1.0))


def _arm_skin(fig: kit.Figure, side: str):
    """Sleeve cloth follows the upper arm to the elbow, then the forearm; what hangs swings on its own joint."""
    def skin(p):
        x, y = abs(float(p[0])), float(p[1])
        if x < 17.0:
            return fig.skin(f"upper_arm_{side}")
        if x > 20.0 and y < 55.6:
            return fig.skin(f"sleeve_{side}", f"forearm_{side}", min(1.0, (55.6 - y) / 3.0))
        return fig.skin(f"upper_arm_{side}", f"forearm_{side}", float(np.clip((19.5 - x) / 2.5, 0.0, 1.0)))
    return skin


def _sleeve(fig: kit.Figure, side: str, sgn: float) -> None:
    """A sleeve like a wing, tied above the elbow with a gold band and open at the wrist, its lower corner drawn out;
    feathers on the shoulder over a short white sleeve."""
    skin, n = _arm_skin(fig, side), fig.pick(8, 8, 6)
    rows = []
    for x, up, down, deep, v in SLEEVE:
        points = []
        for k in range(n + 1):  # from over the arm round to the lower edge and back
            a = 2.0 * math.pi * k / n
            y = up * math.cos(a) if math.cos(a) > 0.0 else down * math.cos(a)
            points.append(np.array([sgn * (x + (1.6 if v == 1.0 and k == n // 2 else 0.0)), kit.SHOULDER_Y + y,
                                    sgn * deep * math.sin(a) * (1.0 - 0.45 * max(0.0, -math.cos(a)))]))
        rows.append((v, points))
    inside = (sgn * 18.0, kit.SHOULDER_Y - 1.0, 0.0)
    _halves(fig, rows, "sleeve", skin, inside, back_rect="lining")
    for ring, r in ((rows[0][1], 0.42), (rows[-1][1], 0.2)):
        fig.sweep(ring, r, "gold", skin, sides=4, up=(sgn, 0, 0), cap_start=False, cap_end=False, upto=1)
    _bead(fig, rows[-1][1][n // 2] - (0.0, 0.55, 0.0), 0.5, "gold", skin)
    fig.shell(f"arm_{side}", 5.6, 10.4, "arm", offset=lambda s: 0.55 + 0.75 * math.sin(math.pi * min(1.0, s * 1.15)),
              sides=(12, 8, 4), v=(0.0, 0.4))
    fig.shell(f"arm_{side}", 10.0, kit.ARM_END, "arm", offset=0.08, sides=(10, 6, 4), v=(0.4, 1.0))
    joint = (f"upper_arm_{side}", f"clavicle_{side}", 0.7)
    for dz, reach, drop in ((0.0, 7.2, 0.4), (1.0, 6.2, 1.8), (-1.0, 6.2, 1.8)):  # feathers on the shoulder
        root = np.array([sgn * 5.4, 61.3 - 0.4 * abs(dz), 1.3 * dz])
        tip = np.array([sgn * (5.4 + reach), 61.3 - drop, 4.4 * dz])
        fig.lock([root, (root + tip) / 2.0 + (0, 1.0, 0.5 * dz), tip], 2.9, 0.4, joint, rect="brim", sides=4,
                 up=(0, 1, 0.5 * dz), root=0.5, v=(0.0, 1.0), upto=1)


# ---- skirt, sash, scroll tube, boots ----

# The pleated white skirt: (height, half-width, half-depth, z of the centre)
SKIRT = ((41.6, 5.5, 4.1, 0.1), (38.0, 8.1, 6.1, 0.0), (33.0, 9.7, 7.5, 0.0), (28.0, 10.9, 8.6, 0.0))
SKIRT_BACK = 4.0  # how much longer it is at the back
PLEATS = 14
# The petals of the overskirt: (azimuth, half-angle, length, how far they stand off, highest LOD)
PETALS = ((180.0, 30.0, 17.6, 0.7, 2), (128.0, 30.0, 17.0, 0.7, 2), (-128.0, 30.0, 17.0, 0.7, 2),
          (78.0, 30.0, 14.6, 1.0, 2), (-78.0, 30.0, 14.6, 1.0, 2), (32.0, 27.0, 13.0, 1.3, 2),
          (-32.0, 27.0, 13.0, 1.3, 2))


def _skirt_at(y: float) -> tuple:
    """(half-width, half-depth, z) of the skirt at height y (it goes on widening below its hem)."""
    ys = [r[0] for r in SKIRT][::-1]
    rs, rf, z = (float(np.interp(y, ys, [r[k] for r in SKIRT][::-1])) for k in (1, 2, 3))
    below = max(0.0, SKIRT[-1][0] - y) * 0.22
    return rs + below, rf + below, z


def _skirt(fig: kit.Figure) -> None:
    """White pleats, longer at the back, under petals in the team colour that lift like feathers."""
    skin = fig.leg_skin(27.0, blend=4.0)
    n = fig.pick(2 * PLEATS, 18, 10)
    y_top, y_hem = SKIRT[0][0], SKIRT[-1][0]
    rows = []
    for y, rs, rf, z in SKIRT:
        s = (y_top - y) / (y_top - y_hem)
        points = []
        for k in range(n + 1):
            a = math.radians(-180.0 + 360.0 * k / n)
            pleat = 1.0 + (0.04 if k % 2 else -0.04) * min(1.0, 2.0 * s)
            drop = SKIRT_BACK * ((1.0 - math.cos(a)) / 2.0) ** 1.5 * s
            points.append((rs * pleat * math.sin(a), y - drop, z + rf * pleat * math.cos(a)))
        rows.append((s, points))
    _halves(fig, rows, "extra_b", skin, (0.0, 34.0, 0.0))
    with fig.no_outline():
        fig.disc((0.0, y_hem - 1.5, 0.0), 0.05, 8.2, "lining", skin, normal=(0.0, -1.0, 0.23), sides=12, squash=1.25)
    outline = fig.pick(((0.0, 0.62), (0.35, 0.95), (0.7, 0.9), (1.0, 0.1)), ((0.0, 0.62), (0.6, 1.0), (1.0, 0.1)),
                       ((0.0, 0.62), (0.6, 1.0), (1.0, 0.1)))  # (share of the length, width)
    for az, half, length, off, upto in PETALS:
        petal = []
        for s, width in outline:
            y = 42.2 - length * s
            rs, rf, z = _skirt_at(y)
            out = off + 1.9 * s ** 2.2
            points = []
            for t in (-1.0, 0.0, 1.0):
                a = math.radians(az + half * width * t)
                lift = out + 0.35 * (1.0 - t * t)
                points.append(((rs + lift) * math.sin(a), y, z + (rf + lift) * math.cos(a)))
            petal.append((s, points))
        fig.grid(petal, "skirt", skin, outward=(0.0, 38.0, 0.0), back_rect="lining", upto=upto)


def _sash(fig: kit.Figure) -> None:
    """A sash round the waist, a bow at the back and two long flying ends."""
    fig.shell("torso", 40.6, 45.0, "extra_c", offset=lambda s: 0.75 + 1.1 * s, sides=16)
    knot = np.array((0.0, 43.0, -5.6))
    _bead(fig, knot, 1.0, "ribbon", "pelvis", upto=1)
    for side, sgn in fig.sides:
        loop = [knot, knot + (sgn * 2.2, 2.0, -1.0), knot + (sgn * 5.2, 2.0, -0.8), knot + (sgn * 5.0, -0.6, -0.6),
                knot + (sgn * 2.2, -0.7, -0.8), knot]
        fig.sweep(loop, [(w, 0.18) for w in (0.4, 1.2, 1.4, 1.3, 1.0, 0.4)], "ribbon", "pelvis", sides=4, up=(0, 0, -1),
                  upto=1)
        p = [np.array(q) for q in _mirror(_SASH, sgn)]
        skin = fig.chain_skin("pelvis", f"sash_{side}", f"sash_{side}2")
        line = [knot + (sgn * 0.4, -0.4, -0.3), p[0] + (0, 0, -0.6), (p[0] + p[1]) / 2 + (0, 0, -0.6), p[1],
                (p[1] + p[2]) / 2, p[2]]
        fig.sweep(line, [(0.6, 0.16), (1.0, 0.16), (1.25, 0.16), (1.4, 0.16), (1.5, 0.16), (1.7, 0.1)], "extra_c", skin,
                  sides=4, up=(0, 0, -1), v=(0.3, 1.0))
    buckle = fig.torso_point(0, 42.8, 1.5)
    fig.gem(buckle + (0, 0, 0.1), 0.6, "glass", "spine", axis=(0, 1, 0), length=1.3, upto=0)
    for sgn in (1.0, -1.0):  # a gold wing to either side of the stone
        for up in (0.9, 0.0, -0.8):
            path = [buckle, buckle + (sgn * 1.2, up * 0.8, 0.1), buckle + (sgn * 2.5, up * 1.5 + 0.3, -0.4)]
            fig.lock(path, 0.75, 0.25, "spine", rect="gold", sides=4, root=0.6, v=(0.5, 0.5), upto=0)


def _scroll_tube(fig: kit.Figure) -> None:
    """A white enamel scroll tube with gold caps and a blue band across her back, on a strap over the chest."""
    top, bottom = np.array((-7.4, 57.2, -6.0)), np.array((5.4, 46.6, -6.6))
    axis = _unit(bottom - top)
    fig.sweep([top, bottom], 1.35, "enamel", "chest", sides=7, up=(0, 0, -1))
    middle = (top + bottom) / 2.0
    fig.sweep([middle - axis * 1.6, middle + axis * 1.6], 1.48, "ribbon", "chest", sides=7, up=(0, 0, -1), upto=1)
    for end, d in ((top, -1.0), (bottom, 1.0)):
        fig.sweep([end - axis * d * 0.4, end + axis * d * 0.7, end + axis * d * 1.3], [1.6, 1.6, 0.8], "gold", "chest",
                  sides=7, up=(0, 0, -1), upto=1)
    strap = [np.array((-6.6, 60.0, -1.0))]
    strap += [fig.torso_point(az, y, 1.05) for az, y in ((-40.0, 58.6), (-22.0, 55.9), (-4.0, 53.2), (14.0, 50.5),
                                                         (34.0, 48.4), (62.0, 47.0), (100.0, 46.6), (128.0, 46.6))]
    fig.sweep([top - axis * 0.2, *strap, bottom + axis * 0.2], (0.6, 0.14), "leather", "chest", sides=4, up=(0, 0, 1),
              upto=1)
    fig.box(fig.torso_point(4.0, 52.0, 1.2), (0.75, 0.6, 0.12), "gold", "chest", upto=0)


def _legs(fig: kit.Figure) -> None:
    """White leggings wound with ribbon; white boots with a turned-down cuff, gold bells and a wing at each heel."""
    for side, sgn in fig.sides:
        fig.shell(f"leg_{side}", 10.0, 37.0, "leg", sides=(14, 8, 4), cap_hi="cloth", v=(0.0, 0.66))
        fig.shell(f"leg_{side}", 3.4, 13.0, "leg", offset=lambda s: 0.62 - 0.3 * s, sides=(12, 6, 4), v=(0.70, 1.0))
        fig.shell(f"leg_{side}", 10.6, 13.6, "ribbon", offset=lambda s: 1.25 - 0.35 * s, sides=(12, 6, 4), upto=1)
        fig.shell(f"leg_{side}", 10.0, 10.7, "gold", offset=1.12, sides=(12, 6, 4), upto=0)
        fig.foot(side, size=0.9, heel=0.7, sole="leather")
        for dz in (-0.9, 0.9):
            _bead(fig, (sgn * (kit.HIP_X + 2.5), 9.7, dz), 0.45, "gold", f"shin_{side}")
        heel = (sgn * (kit.HIP_X + 1.5), 5.6, -1.6)
        _feathers(fig, heel, sgn, ((4.4, -3.2, 0.9, 1.7), (2.8, -4.6, 1.1, 1.6), (1.0, -4.8, 0.9, 1.4)),
                  f"shin_{side}", lods=(1, 1, 0))


def _chime(fig: kit.Figure) -> None:
    """A glass wind chime on a gold cord and a paper strip that catches the wind."""
    top, tip = np.array(_CHARM[0]), np.array(_CHARM[1])
    bell = top + (tip - top) * 0.42
    fig.sweep([top, bell + (0, 0.9, 0)], 0.12, "gold", "charm", sides=3, upto=0)
    fig.sweep([bell + (0.0, y, 0.0) for y in (1.1, 0.8, 0.0, -0.8, -1.0)], [0.0, 0.7, 1.15, 1.0, 1.15], "glass",
              "charm", sides=7, cap_end=False, upto=1)
    _bead(fig, bell + (0, 1.15, 0), 0.32, "gold", "charm")
    fig.sweep([bell - (0, 0.6, 0), bell - (0, 2.2, 0), tip], [(0.1, 0.05), (0.7, 0.05), (0.75, 0.05)], "cloth", "charm",
              sides=4, up=(0, 0, 1), upto=1)


def build(fig: kit.Figure) -> None:
    fig.neck()
    fig.head()
    for side, sgn in fig.sides:
        fig.hand(side)
        _sleeve(fig, side, sgn)
    _hair(fig)
    _torso(fig)
    _scarf(fig)
    _skirt(fig)
    _sash(fig)
    _scroll_tube(fig)
    _legs(fig)
    _chime(fig)


# ---- painting ----

def _fill(distance, soft: float = 0.05):
    """Coverage of a shape from its signed distance (negative inside), its edge `soft` wide."""
    return P.edge(-distance, 0.0, soft)


def _gust(x, y, cx: float, cy: float, r: float, turn: float = 0.0, flip: float = 1.0, scale: float = 0.33):
    """A drawn gust of wind about (cx, cy): a line that runs in and curls up, two shorter ones beside it. scale:
    P.stroke's units per inch."""
    a = math.radians(turn)
    dx, dy = x - cx, (y - cy)
    lx, ly = (dx * math.cos(a) + dy * math.sin(a)) / r, flip * (dy * math.cos(a) - dx * math.sin(a)) / r
    t = np.linspace(0.0, 1.0, 14)
    ang, rad = -math.pi / 2.0 + 2.0 * math.pi * 1.2 * t, 0.62 * (1.0 - 0.78 * t)
    curl = [(-2.6, -0.95), (-1.6, -0.62), (-0.7, -0.6)]
    curl += [(q * math.cos(b), q * math.sin(b) + 0.02) for q, b in zip(rad, ang)]
    s = scale * r
    widths = [0.02, 0.10, 0.15] + list(0.16 * np.sin(math.pi * (0.55 + 0.45 * t)) + 0.02)
    out = P.stroke(lx * s, ly * s, [(px * s, py * s) for px, py in curl], [w * s for w in widths])
    for line in (((-2.0, -0.25), (-1.3, -0.12), (-0.85, 0.25)), ((-1.7, -1.35), (-0.4, -1.1), (0.7, -0.75))):
        points = [(px * s, py * s) for px, py in line]
        out = np.maximum(out, P.stroke(lx * s, ly * s, points, [0.02 * s, 0.13 * s, 0.0]))
    return out


def _cloth(canvas: P.Canvas, name: str, img, gold, team, white=None, glint: float = 0.5) -> None:
    """Paints a rect of cloth: its picture, the parts in the team colour, white drawn on them, gold over all."""
    canvas.put(name, img)
    canvas.set_team(name, team * (1.0 - gold))
    if white is not None:
        tone = np.clip(canvas.px(name) / P.C.rgb(P.TEAM_GREY), 0.0, 1.0)
        canvas.px(name)[...] = P.mix(canvas.px(name), P.C.rgb(CLOTH_LIGHT) * tone, white)
        canvas.masks(name)[..., 2] *= 1.0 - white
    canvas.px(name)[...] = P.mix(canvas.px(name), GOLD, gold)
    canvas.masks(name)[..., 2] *= 1.0 - gold
    canvas.set_spec(name, gold, glint)


def _paint_face(canvas: P.Canvas) -> None:
    """Round eyes the colour of a sunrise over grass, freckles, a wide open grin with one sharp tooth."""
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=IRIS, iris_dark=IRIS_DARK,
                                iris_light=IRIS_LIGHT, eye_shape="round", eye_size=1.08, lash=(38, 72, 70),
                                brow="raised", brow_colour=(66, 150, 122), mouth="line", lip=SKIN, blush=0.75,
                                hairline=3.7, marks=("freckles",)))
    u, v = canvas.uv("face")
    x, y = (u - 0.5) * P.FACE_ARC, (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    t = np.clip(x / 0.86, -1.0, 1.0)
    top, low = -2.32 - 0.13 * (1.0 - t * t), -2.32 - 0.86 * np.sqrt(1.0 - np.abs(t) ** 2.3)
    inside = np.maximum(np.maximum(y - top, low - y), np.abs(x) - 0.86)
    img = P.mix(canvas.px("face"), SKIN, _fill(np.maximum(np.abs(x) - 0.6, np.abs(y + 2.5) - 0.3), 0.02))
    img = P.mix(img, (128, 34, 54), _fill(inside - 0.045, 0.012))
    img = P.mix(img, (168, 52, 72), _fill(inside, 0.012))
    tongue = np.maximum(inside + 0.05, np.hypot(x / 0.55, (y + 3.12) / 0.34) - 1.0)
    img = P.mix(img, (246, 138, 146), _fill(tongue, 0.012))
    teeth = np.maximum(inside + 0.03, top - 0.15 - y)
    tooth = np.maximum(inside + 0.03, np.maximum(np.abs(x - 0.5) - 0.13 * (y - top + 0.36) / 0.36, top - 0.36 - y))
    canvas.px("face")[...] = P.mix(img, (255, 255, 255), _fill(np.minimum(teeth, tooth), 0.012))


def _paint_scarf(canvas: P.Canvas) -> None:
    """The turns round her neck (v along them, u across) and the long ends: white bars, gusts of wind, a gold hem."""
    u, v = canvas.uv("headgear")
    across = np.abs(u - 0.5)
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_SH, P.edge(across + 0.03 * np.sin(v * 40.0), 0.34, 0.01))
    for at, bend in ((0.30, 0.5), (0.44, -0.4), (0.60, 0.4), (0.72, -0.5)):  # creases that follow the turn
        crease = P.line(u + 0.05 * np.sin(v * 24.0 + bend * 6.0), at, 0.014, 0.008)
        img = P.mix(img, TEAM_SH, crease * (np.sin(v * 31.0 + at * 40.0) > -0.2))
    edge = P.line(u, 0.36, 0.035, 0.006)
    _cloth(canvas, "headgear", img, P.line(u, 0.315, 0.010, 0.005), np.ones_like(u), white=edge)
    u, v = canvas.uv("cloak")
    half = 1.3 + 1.7 * v
    x, y = (u - 0.5) * 2.0 * half, (1.0 - v) * 38.0
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_SH, P.edge(x - 0.35 * half - 0.4 * np.sin(y * 0.35), 0.0, 0.05))
    rim, end = half - np.abs(x), y - 2.4 * (1.0 - np.abs(u - 0.5) * 2.0) * v ** 8
    white = np.maximum(P.line(end, 6.4, 0.75, 0.06), P.line(end, 4.4, 0.35, 0.06))
    white = np.maximum(white, P.line(rim, 0.55, 0.12, 0.05) * P.edge(end, 7.5, 0.05))
    gold = np.maximum(P.edge(-end, -1.0, 0.06), P.edge(-rim, -0.22, 0.04))
    gold = np.maximum(gold, P.line(end, 5.4, 0.12, 0.05) + P.line(end, 7.5, 0.12, 0.05))
    for cy in (10.0, 12.6, 15.0):  # a flight of birds: chevrons that get smaller
        size = 1.5 - 0.12 * (cy - 10.0)
        white = np.maximum(white, P.line(y - cy + 0.7 * np.abs(x), 0.0, 0.26, 0.05) * P.edge(-np.abs(x), -size, 0.05))
    _cloth(canvas, "cloak", img, np.clip(gold, 0.0, 1.0), np.ones_like(u), white=white)


def _paint_torso(canvas: P.Canvas) -> None:
    """The tunic, drawn in inches: a laced front between gold piping; the vest (u from its front edge to the seam at
    the back): gold edges, gusts of wind."""
    u, v = canvas.uv("torso")
    x, y = np.abs(u - 0.5) * 33.0, 60.0 - 20.0 * v
    img = P.mix(P.flat(u, CLOTH), CLOTH_SH, P.edge(x, 9.5, 0.1))
    img = P.mix(img, SECOND, P.edge(-x, -0.75, 0.05))
    lace = P.line(x, 0.62 * np.abs(((y * 0.62) % 1.0) * 2.0 - 1.0), 0.09, 0.04) * P.edge(-x, -0.75, 0.05)
    img = P.mix(img, CLOTH_LIGHT, lace)
    gold = np.maximum(P.line(x, 0.85, 0.12, 0.05), P.line(x, 1.25, 0.05, 0.04))
    gold = np.maximum(gold, _fill(np.hypot(x - 0.85, ((y * 0.62 + 0.0) % 1.0 - 0.0) / 0.62) - 0.2))
    canvas.put("torso", P.mix(img, GOLD, gold))
    canvas.set_spec("torso", gold, 0.5)
    u, v = canvas.uv("extra_a")
    x, y = u * 16.4, 59.2 - 12.2 * v
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_SH, P.edge(x, 9.4, 0.1))
    img = P.mix(img, TEAM_SH, P.stroke(x * 0.3, y * 0.3, [(1.35, 17.0), (1.5, 15.8), (1.1, 14.4)], [0.0, 0.05, 0.02]))
    hem = P.edge(v, 0.93, 0.01)
    gold = np.maximum(np.maximum(P.edge(-x, -0.36, 0.05), hem), P.line(v, 0.88, 0.008, 0.006))
    gold = np.maximum(gold, P.line(x, 0.75, 0.07, 0.05))
    gold = np.maximum(gold, _gust(x, y, 3.0, 50.6, 0.95, 20.0))
    white = np.maximum(_gust(x, y, 15.2, 53.4, 1.9, 0.0), _gust(x, y, 13.4, 49.4, 1.1, 10.0, -1.0))
    _cloth(canvas, "extra_a", img, gold, np.ones_like(u), white=white)


def _paint_sleeves(canvas: P.Canvas, rng) -> None:
    """The flying sleeves (u = 0.5 along the lower edge, v to the wrist) and the white ones under them."""
    u, v = canvas.uv("sleeve")
    x, y = 11.6 + 15.0 * v, (1.0 - u) * (4.6 + 8.4 * v)  # y: inches from the lower edge up the cloth
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_SH, P.folds(rng, u, v, 3, depth=0.72))
    gold = P.line(x, 24.4, 0.12, 0.05)
    white = P.band(x, 24.5, 26.9)
    gold = np.maximum(gold, white * _fill(np.abs((y % 1.8) - 0.9) + np.abs(x - 25.6) - 0.5))
    gusts = np.maximum(_gust(x, y, 21.6, 5.6, 1.8, 12.0), _gust(x, y, 20.4, 2.2, 1.0, 6.0, -1.0))
    _cloth(canvas, "sleeve", img, gold, np.ones_like(u), white=np.maximum(white, gusts))
    u, v = canvas.uv("arm")
    img = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH_SH, P.edge(np.abs(u - 0.5), 0.33, 0.01))
    img = P.mix(img, CLOTH_SH, P.folds(rng, u, np.clip(v / 0.4, 0.0, 1.0), 7, depth=0.9) * P.band(v, 0.0, 0.36))
    gold = np.maximum(P.line(v, 0.375, 0.022, 0.004), P.line(v, 0.02, 0.02, 0.004))
    canvas.put("arm", P.mix(img, GOLD, gold))


def _paint_skirt(canvas: P.Canvas) -> None:
    """A petal of the overskirt (its rect tapers with it), and the white pleats: a band of blue, a gold hem."""
    u, v = canvas.uv("skirt")
    x = np.abs(u - 0.5) * 2.0
    fold = P.shade(TEAM_LIGHT, 0.88)
    img = P.mix(P.flat(u, TEAM_LIGHT), fold, P.edge(u - 0.5 - 0.16 * v, 0.0, 0.004) * P.edge(v, 0.02, 0.01))
    for at in (0.34, 0.66):  # barbs: thin pen lines from the quill, as on a feather
        barb = P.line((v * 5.0 - x * 1.1 + at) % 1.0, 0.5, 0.022, 0.012)
        img = P.mix(img, P.shade(TEAM_SH, 0.86), 0.8 * barb * P.edge(x, 0.12, 0.02) * P.edge(-x, -0.72, 0.02))
    quill = P.edge(-x, -0.035 * (1.0 - 0.6 * v), 0.008) * P.edge(-v, -0.86, 0.01)
    gold = np.maximum(P.edge(x, 0.92 - 0.10 * v, 0.008), quill)
    white = P.line(x, 0.84 - 0.12 * v, 0.022, 0.007)
    _cloth(canvas, "skirt", img, np.maximum(gold, P.edge(v, 0.95, 0.006)), np.ones_like(u), white=white)
    u, v = canvas.uv("extra_b")
    pleat = (u * PLEATS / 2.0) % 1.0
    img = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH_SH, P.edge(0.45 * np.clip(v / 0.3, 0.0, 1.0) - pleat, 0.0, 0.015))
    img = P.mix(img, P.shade(CLOTH_SH, 0.8), P.line(pleat, 0.02, 0.03, 0.015) * (v > 0.05))
    band = P.band(v, 0.74, 0.90)
    img = P.mix(img, P.mix(P.flat(u, SECOND), SECOND_SH, P.edge(0.45 - pleat, 0.0, 0.015)), band)
    gold = np.maximum(P.line(v, 0.735, 0.012, 0.005), P.line(v, 0.905, 0.012, 0.005))
    gold = np.maximum(gold, _fill(np.abs(pleat - 0.72) * 1.8 + np.abs(v - 0.82) * 10.0 - 0.38, 0.04))
    canvas.put("extra_b", P.mix(img, GOLD, gold))
    canvas.set_spec("extra_b", gold, 0.4)


def _paint_sash(canvas: P.Canvas) -> None:
    """The sash (v 0 to 0.3 of the ends shares it): folds between gold edges; white and gold bars on the ends."""
    u, v = canvas.uv("extra_c")
    img = P.flat(u, TEAM_LIGHT)
    for at, k in ((0.18, 20.0), (0.42, 13.0), (0.62, 17.0)):
        img = P.mix(img, TEAM_SH, P.line(v + 0.03 * np.sin(u * k), at, 0.028, 0.01))
    img = P.mix(img, TEAM_SH, P.edge(np.abs(u - 0.5), 0.36, 0.01))
    gold = np.maximum(P.line(v, 0.05, 0.03, 0.006), P.line(v, 0.95, 0.035, 0.006))
    white = np.maximum(P.line(v, 0.80, 0.03, 0.006), P.line(v, 0.87, 0.014, 0.006))
    _cloth(canvas, "extra_c", img, gold, np.ones_like(u), white=white)


def _paint_feathers(canvas: P.Canvas) -> None:
    """White vanes, a gold quill, barbs drawn in pen, sky-blue tips."""
    u, v = canvas.uv("brim")
    across = np.abs(u - 0.5)
    img = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH_SH, P.edge(across, 0.36, 0.01))
    barbs = P.line((v * 6.0 - across * 3.0) % 1.0, 0.5, 0.05, 0.02) * P.edge(across, 0.06, 0.01)
    img = P.mix(img, CLOTH_SH, 0.8 * barbs)
    tip = P.edge(v - 0.25 * across, 0.66, 0.01)
    quill = P.edge(-across, -0.04, 0.008) * P.edge(-v, -0.85, 0.01)
    _cloth(canvas, "brim", P.mix(img, TEAM_LIGHT, tip), quill, tip, glint=0.4)


def _paint_legs(canvas: P.Canvas) -> None:
    """The leggings with crossed ribbons from the knee (v 0 to 0.66), the boots with their laces."""
    u, v = canvas.uv("leg")
    across, boot = np.abs(u - 0.5), P.edge(v, 0.68, 0.002)
    img = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH_SH, P.edge(across, 0.35, 0.01))
    wound = P.band(v, 0.36, 0.66)
    one, two = (v * 9.0 + 3.0 * u) % 1.0, (v * 9.0 - 3.0 * u) % 1.0
    cross = np.maximum(P.line(one, 0.5, 0.075, 0.015), P.line(two, 0.5, 0.075, 0.015))
    dark = np.maximum(P.line(one, 0.47, 0.11, 0.015), P.line(two, 0.47, 0.11, 0.015))
    img = P.mix(img, CLOTH_SH, dark * wound)
    ribbon = P.mix(P.flat(u, SECOND), SECOND_SH, P.edge(across, 0.35, 0.01))
    img = P.mix(img, ribbon, np.maximum(cross * wound, P.line(v, 0.35, 0.022, 0.004)))
    img = P.mix(img, P.mix(P.flat(u, CLOTH), CLOTH_SH, P.edge(across, 0.33, 0.01)), boot)
    img = P.mix(img, SECOND_SH, boot * P.edge(-across, -0.075, 0.006))
    img = P.mix(img, CLOTH_LIGHT, boot * P.line(across, 0.07 * np.abs(((v * 16.0) % 1.0) * 2.0 - 1.0), 0.014, 0.006))
    img = P.mix(img, GOLD, boot * P.line(across, 0.095, 0.014, 0.005))
    canvas.put("leg", img)
    u, v = canvas.uv("foot")
    across = np.abs(u - 0.5)
    img = P.mix(P.flat(u, CLOTH), CLOTH_SH, P.edge(across, 0.33, 0.01))
    tongue = P.edge(-v, -0.58, 0.005)
    img = P.mix(img, SECOND_SH, P.edge(-across, -0.075, 0.006) * tongue)
    img = P.mix(img, CLOTH_LIGHT, P.line(across, 0.07 * np.abs(((v * 6.0) % 1.0) * 2.0 - 1.0), 0.016, 0.006) * tongue)
    img = P.mix(img, GOLD, np.maximum(P.line(across, 0.095, 0.014, 0.005), 0.0) * tongue)
    toe = v + 0.9 * across ** 2
    img = P.mix(img, SECOND, P.edge(toe, 0.78, 0.006))
    canvas.put("foot", P.mix(img, GOLD, P.line(toe, 0.775, 0.02, 0.005)))


def paint(canvas: P.Canvas, rng) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    glove.paint(canvas, GLOVES)
    _paint_face(canvas)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, tips=HAIR_TIPS, tips_at=0.68)
    _paint_scarf(canvas)
    _paint_torso(canvas)
    _paint_sleeves(canvas, rng)
    _paint_skirt(canvas)
    _paint_sash(canvas)
    _paint_feathers(canvas)
    _paint_legs(canvas)
