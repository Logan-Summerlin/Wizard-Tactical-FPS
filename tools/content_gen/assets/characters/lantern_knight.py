"""Lantern Knight (Lantern Wardens): the battle-mage captain and the face of the side, upright and earnest; her own
accents are steady teal eyes and the warm glow of her lantern."""

import math

import numpy as np

from .. import quat as Q
from . import glove, kit, paint as P
from .rig import Dangle

NAME = "lantern_knight"
TEAM = "wardens"
HOLDS = "arcane_lancet"

BUILD = kit.Build(bust=0.95, waist=0.98, hips=1.0, shoulders=1.02, head=1.02)

# Her palette: the Wardens' white, gold and sky blue; bright blonde hair, teal eyes, a warm glow.
HAIR, HAIR_DARK, HAIR_LIGHT = (255, 224, 128), (226, 168, 88), (255, 250, 216)
HAIR_TIPS = (246, 196, 104)
SKIN, SKIN_SHADE = (255, 230, 212), (238, 190, 174)
STEEL, STEEL_DARK, STEEL_LIGHT = (240, 242, 248), P.WARDENS.metal_shade, (255, 255, 255)   # white enamel
GOLD, GOLD_DARK = P.WARDENS.trim, P.WARDENS.trim_shade
PEN = P.shade(GOLD_DARK, 0.66)  # the thin dark line beside gold
CLOTH, CLOTH_SHADE = P.WARDENS.cloth, P.WARDENS.cloth_shade
BLUE = P.WARDENS.second
LEATHER = (236, 226, 206)
GLOW = (255, 226, 150)
IRIS = (34, 176, 168)
BROW, LIP = (178, 116, 56), (206, 92, 100)

SWATCHES = {
    "gold": P.Swatch(GOLD, spec=0.7),
    "steel": P.Swatch(STEEL, spec=0.7),
    "inside": STEEL_DARK,
    "cloth": CLOTH,
    "leather": LEATHER,
    "ribbon": P.Swatch((0, 0, 0), team=True),
    "glow": P.Swatch(GLOW, illum=1.0),
}
# White plate gauntlets: a wide flared cuff over the vambrace, gold rims, a lantern stone on the back.
GLOVES = glove.Look(STEEL, STEEL_DARK, STEEL_LIGHT, trim=GOLD, plate=GOLD, gem=GLOW, style="plate", spec=0.7)
GLOVE_CUT = glove.Cut(top=24.4, flare=1.05)

# Her own joints: the ponytail (three), the bow's tails, the cape off her left shoulder (three) and the lantern.
PONY = ((0.0, 72.9, -3.9), (0.0, 72.6, -9.8), (0.0, 62.0, -13.0), (0.0, 45.0, -11.0))
TIE = np.array(PONY[0])
BOW_TIP = (0.0, 63.0, -6.8)
CAPE_JOINTS = ((3.0, 59.0, -5.0), (3.6, 50.0, -7.0), (4.0, 37.0, -9.0), (4.6, 20.0, -11.4))
LANTERN_HOOK, LANTERN_CENTRE = (-8.4, 38.6, -6.6), (-8.5, 31.6, -6.9)

JOINTS = [
    ("pony", "head", PONY[0], Dangle(stiffness=70.0, damping=6.0, hang=0.45, limit=35.0)),
    ("pony2", "pony", PONY[1], Dangle(stiffness=45.0, damping=4.5, hang=0.85, limit=50.0)),
    ("pony3", "pony2", PONY[2], Dangle(tip=PONY[3], stiffness=35.0, damping=4.0, hang=0.9, limit=55.0)),
    ("bow", "head", tuple(TIE), Dangle(tip=BOW_TIP, stiffness=45.0, damping=5.0, hang=0.85, limit=50.0, radius=0.6)),
    ("cape", "chest", CAPE_JOINTS[0], Dangle(stiffness=80.0, damping=7.0, hang=0.6, limit=35.0)),
    ("cape2", "cape", CAPE_JOINTS[1], Dangle(stiffness=65.0, damping=6.0, hang=0.8, limit=40.0, radius=1.0)),
    ("cape3", "cape2", CAPE_JOINTS[2], Dangle(tip=CAPE_JOINTS[3], stiffness=50.0, damping=5.0, hang=0.85, limit=50.0,
                                              radius=3.5)),
    ("lantern", "pelvis", LANTERN_HOOK, Dangle(tip=LANTERN_CENTRE, stiffness=70.0, damping=4.5, hang=0.85, limit=45.0,
                                               radius=1.3)),
]

# Upright: chest out, chin a little up.
STANCE = {"chest": Q.rx(-3.0), "head": Q.rx(-2.0)}


def _unit(v) -> np.ndarray:
    """v at length 1."""
    v = np.asarray(v, np.float64)
    return v / np.linalg.norm(v)


def _halves(fig: kit.Figure, rows, rect: str, skin, outward, back_rect: str | None = None, upto: int = 2) -> None:
    """A sheet as two grids that meet in its middle column, each with the whole rect: the picture is drawn at twice the
    size and mirrored about the seam (u = 1). rows as Figure.grid's."""
    middle = len(rows[0][1]) // 2
    for half in ([(v, p[:middle + 1]) for v, p in rows], [(v, p[middle:][::-1]) for v, p in rows]):
        fig.grid(half, rect, skin, outward=outward, back_rect=back_rect, rim=False, upto=upto)


# ---- hair ----

S = kit.Strand
CROWN = 72.4
# The fringe, parted on her left: an under-layer, then pointed strands that sweep away from the parting, one of them
# down between her brows.
FRINGE_BACK = [S(az, tip, sweep=sw, width=2.8, thick=0.7, lift=0.35, root=CROWN, base=0.4, sides=4, upto=2)
               for az, tip, sw in ((-52, 67.2, -8), (-24, 68.6, -8), (4, 68.8, -6), (34, 68.6, 8), (56, 67.0, 8))]
FRINGE = [S(az, tip, sweep=sw, width=w, thick=0.8, lift=lift, flick=fl, root=CROWN, base=0.35, sides=4)
          for az, tip, sw, w, lift, fl in (
              (-52, 65.2, -16, 2.2, 0.8, 0.25), (-39, 66.9, -16, 2.3, 0.95, 0.1), (-25, 67.6, -16, 2.4, 1.05, 0.05),
              (-11, 67.3, -14, 2.4, 1.15, 0.05), (4, 65.8, -8, 2.2, 1.25, 0.0), (15, 67.6, -5, 2.0, 1.15, 0.05),
              (22, 67.4, 12, 2.3, 1.1, 0.05), (34, 67.2, 17, 2.4, 0.95, 0.1), (47, 65.4, 18, 2.2, 0.85, 0.3))]
LOOSE = [S(12, 66.7, sweep=-15, width=0.9, thick=0.5, lift=1.55, flick=0.1, root=CROWN, base=0.4, sides=4, upto=0),
         S(27, 66.4, sweep=26, width=1.0, thick=0.5, lift=1.4, flick=0.3, root=CROWN, base=0.4, sides=4, upto=0)]
# Before the ears: two layers of long locks that curve in toward the collar. Mirrored.
SIDE = [S(68, 57.6, sweep=1, width=2.5, thick=1.1, lift=0.85, flick=0.3, root=71.4, base=0.45, upto=2),
        S(78, 60.4, sweep=5, width=2.1, thick=1.0, lift=1.0, flick=1.0, root=71.4, base=0.45, sides=4),
        S(62, 62.0, sweep=-2, width=1.3, thick=0.7, lift=1.05, flick=0.2, root=71.4, base=0.45, sides=4, upto=0)]
# Wisps that escape the ponytail at the nape. Mirrored.
NAPE = [S(110, 61.0, sweep=6, width=1.5, thick=0.6, lift=0.25, flick=1.0, root=65.6, base=0.25, sides=4, upto=0),
        S(134, 59.8, sweep=8, width=1.6, thick=0.6, lift=0.25, flick=1.5, root=65.0, base=0.25, sides=4, upto=0),
        S(164, 60.8, sweep=6, width=1.4, thick=0.6, lift=0.25, flick=1.0, root=64.8, base=0.25, sides=4, upto=0)]
# Where the hair that is pulled up into the ponytail starts: (azimuth, height, width).
PULLED = ((0, 71.6, 2.6), (34, 71.5, 2.6), (-34, 71.5, 2.6), (68, 70.6, 2.6), (-68, 70.6, 2.6), (96, 66.0, 3.0),
          (-96, 66.0, 3.0), (124, 63.8, 3.0), (-124, 63.8, 3.0), (152, 63.4, 3.0), (-152, 63.4, 3.0), (180, 63.3, 3.0))


def _pulled_up(fig: kit.Figure) -> None:
    """The hair of the crown, the sides and the back runs up to the tie in smooth locks."""
    for k, (az, y, width) in enumerate(PULLED):
        a = math.radians(az)
        start = fig.head_point(az, y, 0.35)
        if y > 70.0:  # over the crown
            top = np.array([start[0] * 0.55, 73.5 - 0.02 * abs(az), start[2] * 0.4 - 1.4])
            path = [start, fig.head_point(az, 72.0, 0.95), top, TIE + (0.4 * math.sin(a), 0.7, 0.2)]
        else:
            path = [start, fig.head_point(az, (y + 70.6) / 2.0, 1.0),
                    fig.head_point(az * 0.75 + 45.0 * np.sign(az), 70.6, 1.0), TIE + (0.7 * math.sin(a), 0.2, -0.3)]
        fig.lock(path, width, 0.9, "head", up=(math.sin(a), 0.4, math.cos(a)), sides=4, root=0.75, v=(0.05, 0.42),
                 upto=1 if k < 5 or k % 2 else 0)


# The ponytail's middle line and its locks: (sideways, toward the back, x and height of the tip, width, thickness).
TAIL = (TIE, (0.0, 75.3, -6.3), (0.0, 74.4, -9.8), (0.0, 69.8, -12.6), (0.0, 63.0, -13.5), (0.0, 55.6, -12.8))
TAIL_LOCKS = ((0.0, 0.0, 0.5, 42.6, 3.9, 2.8), (1.35, 0.2, 2.6, 46.2, 3.0, 2.0), (-1.35, 0.2, -2.3, 44.6, 3.0, 2.0),
              (0.4, 1.1, 1.0, 50.6, 2.8, 1.6), (-0.5, -1.2, -0.8, 49.0, 2.6, 1.6), (2.1, 0.5, 4.8, 54.6, 1.7, 1.0),
              (-2.0, 0.7, -4.4, 52.4, 1.7, 1.0))


def _ponytail(fig: kit.Figure) -> None:
    """A high, full ponytail that rises off the crown and falls to the waist in pointed locks."""
    skin = fig.chain_skin("head", "pony", "pony2", "pony3")
    for k, (dx, back, x, tip, width, thick) in enumerate(TAIL_LOCKS):
        path = []
        for i, p in enumerate(TAIL):
            spread = min(1.0, 0.45 * i)
            path.append(np.asarray(p, np.float64) + (dx * spread, 0.35 * back * spread, -back * spread))
        path = path[:5 if tip > 51.0 else 6]
        path.append(np.array([x, tip, -11.2 - 1.3 * back]))
        fig.lock(path, width, thick, skin, sides=5 if k < 3 else 4, up=(0, 1, 0), root=0.5, v=(0.05, 0.95),
                 upto=2 if k == 0 else 1 if k < 3 else 0)


def _bow(fig: kit.Figure) -> None:
    """A big team-colour bow at the tie: two loops, a gold knot and two long tails that swing."""
    fig.sweep([TIE + (0, 0.35, 0.5), TIE + (0, 0.9, -0.9)], (1.5, 1.4), "ribbon", "head", sides=6, upto=1)
    fig.ball(TIE + (0, 0.4, 1.35) + (0, -0.6, -3.1), 0.8, "gold", "head", sides=6, squash=(1.0, 1.0, 0.7), upto=1)
    knot = TIE + (0.0, -0.2, -1.7)
    skin = fig.chain_skin("head", "bow")
    for sgn in (1.0, -1.0):
        loop = [knot, knot + (sgn * 2.0, 1.8, 0.1), knot + (sgn * 4.4, 1.6, 0.8), knot + (sgn * 4.3, -0.5, 0.9),
                knot + (sgn * 2.1, -0.7, 0.2), knot]
        fig.sweep(loop, [(w, 0.2) for w in (0.35, 1.0, 1.15, 1.1, 0.8, 0.3)], "ribbon", "head", sides=4, up=(0, 0, 1),
                  upto=1)
        tail = [knot + (sgn * 0.3, -0.2, 0.2), knot + (sgn * 1.9, -3.0, 0.0), knot + (sgn * 2.2, -6.4, -0.6),
                knot + (sgn * 3.6, -9.6, -0.8)]
        fig.lock(tail, 2.0, 0.3, skin, rect="ribbon", sides=4, up=(0, 0, -1), root=0.6, v=(0.5, 0.5), upto=1)


# The feathers of a wing on her circlet: (up, back, out, width, how far it lies on top).
FEATHERS = ((8.6, -3.4, 2.6, 1.9, 0.0), (7.2, -5.8, 2.9, 1.9, 0.0), (4.8, -7.4, 3.0, 1.8, 0.0),
            (2.2, -7.6, 2.8, 1.6, 0.0), (5.0, -2.4, 2.2, 1.5, 0.35), (3.6, -4.2, 2.4, 1.5, 0.35),
            (1.6, -4.6, 2.3, 1.4, 0.35))
FEATHER_LODS = (2, 1, 2, 0, 0, 0, 0)  # the highest LOD that has the feather


def _circlet(fig: kit.Figure) -> None:
    """A gold tiara over the fringe with a glowing crest stone, a white wing at each end."""
    def band(az: float, up: float = 0.0) -> np.ndarray:
        return fig.head_point(az, 70.5 + 1.2 * math.cos(math.radians(az)) + up, 1.45)
    fig.sweep([band(az) for az in range(-84, 85, 21)], (0.42, 0.2), "gold", "head", sides=4, up=(0, 1, 0))
    for sgn in (1.0, -1.0):  # the points beside the stone
        base = band(sgn * 13)
        point = [base, base + (sgn * 0.5, 1.1, 0.0), base + (sgn * 0.9, 2.3, -0.3)]
        fig.sweep(point, [(0.45, 0.16), (0.32, 0.14), 0.0], "gold", "head", sides=4, up=(0, 0, 1), upto=1)
    fig.gem(band(0, 0.6) + (0, 0, 0.25), 0.72, "glow", "head", axis=(0, 1, 0), length=2.1)
    for sgn in (1.0, -1.0):
        root = band(sgn * 86) + (sgn * 0.3, 0.0, 0.0)
        for (up, back, out, width, top), upto in zip(FEATHERS, FEATHER_LODS):
            lift = np.array([sgn * top, 0.0, 0.0])
            path = [root + lift * 0.5, root + (sgn * out * 0.62, up * 0.42, back * 0.55) + lift,
                    root + (sgn * out, up, back) + lift * 0.4]
            fig.lock(path, width, 0.36, "head", rect="brim", sides=4, up=(sgn, 0.0, 0.35), root=0.4, v=(0.0, 1.0),
                     upto=upto)
        fig.ball(root, 0.75, "gold", "head", sides=6, squash=(0.7, 1.0, 1.0), upto=1)


def _hair(fig: kit.Figure) -> None:
    """All of her hair, from the cap outward."""
    fig.hair_cap(thick=0.45, hairline=70.9, temple=58.0, ear=74.0, nape=63.4, v=(0.03, 0.5))
    _pulled_up(fig)
    for layer in (FRINGE_BACK, FRINGE, LOOSE):
        fig.strands(layer)
    fig.strands(SIDE, mirror=True)
    fig.strands(NAPE, mirror=True)
    _ponytail(fig)
    _bow(fig)
    _circlet(fig)


# ---- armour ----

def _torso_skin(fig: kit.Figure):
    """Skin of a plate on the torso, as Figure.shell's."""
    def skin(p):
        row = kit.row_at(fig.torso_rows, float(p[1]))
        return fig.skin(row[4], row[5], row[6])
    return skin


def _breast(az: float, y: float) -> float:
    """How far the breastplate stands off her: one smooth curve with a keel down the middle."""
    fill = 0.55 * math.exp(-(az / 12.0) ** 2) * math.exp(-((y - 51.4) / 2.6) ** 2)
    keel = 0.42 * math.exp(-(az / 5.0) ** 2) * min(1.0, max(0.0, (57.4 - y) / 4.0))
    return 0.5 + fill + keel


def _band_plate(fig: kit.Figure, rows, rect: str, off, columns: int, upto: int = 2) -> None:
    """A plate round the torso: rows of (v, height as a function of the azimuth), standing `off`(az, y) off her."""
    n = fig.pick(columns, 14, 8)
    table = []
    for v, height in rows:
        points = []
        for k in range(n + 1):
            az = -180.0 + 360.0 * k / n
            y = height(az)
            points.append(fig.torso_point(az, y, off(az, y)))
        table.append((v, points))
    _halves(fig, table, rect, _torso_skin(fig), (0.0, 50.0, 0.0), upto=upto)


def _peak(az: float, width: float) -> float:
    """A smooth bump round azimuth 0, 1 at the middle."""
    return math.exp(-(az / width) ** 2)


def _cuirass(fig: kit.Figure) -> None:
    """The breastplate, a pointed plackart over its lower half, two fauld lames and the sword belt."""
    _band_plate(fig, [(t, lambda az, t=t: 57.6 - 12.2 * t) for t in (0.0, 0.14, 0.34, 0.54, 0.74, 1.0)], "extra_a",
                _breast, 20)
    _band_plate(fig, [(0.5 * t, lambda az, t=t: (46.9 + 2.9 * _peak(az, 34.0)) * (1.0 - t) + 42.8 * t)
                      for t in (0.0, 0.5, 1.0)], "torso", lambda az, y: _breast(az, y) + 0.32 + 0.045 * (47.0 - y), 20)
    fig.shell("torso", 41.0, 43.2, "torso", offset=lambda s: 1.15 + 0.5 * s, sides=(16, 10, 6), v=(0.5, 1.0), upto=1)
    fig.shell("torso", 40.4, 41.8, "leather", offset=1.95, sides=(16, 10, 6))  # sword belt
    fig.box((0.0, 41.1, 6.25), (1.25, 1.0, 0.3), "gold", "pelvis", upto=1)  # buckle
    fig.gem((0.0, 41.1, 6.6), 0.62, "glow", "pelvis", axis=(0, 1, 0), length=1.1, upto=0)  # its stone


def _gorget(fig: kit.Figure) -> None:
    """A bib plate that comes to a point on the breastplate and a stand collar."""
    rows = [(0.3, lambda az: 60.5), (0.5, lambda az: 59.4), (0.75, lambda az: 58.2 - 0.4 * _peak(az, 30.0)),
            (1.0, lambda az: 57.2 - 2.0 * _peak(az, 24.0))]
    _band_plate(fig, rows, "headgear", lambda az, y: 1.0 + 0.25 * _peak(az, 6.0), 16)
    rings = [fig.ring((0, 59.9, 0.12), 2.75, 2.6, 0.28, "chest"),
             fig.ring((0, 61.0, 0.2), 2.3, 2.25, 0.14, ("chest", "neck", 0.5)),
             fig.ring((0, 62.1, 0.3), 2.5, 2.45, 0.0, "neck")]
    fig.tube(rings, 14, (0, 1, 0), (0, 0, 1), "headgear", cap_end="cloth")


# The lames of a pauldron from the neck outward: (atlas rect, rows of (x, radius off the arm's axis, v), half-angle
# round the arm, highest LOD).
LAMES = (("extra_c", ((12.0, 3.0, 0.0), (13.4, 3.6, 0.6), (14.2, 3.5, 1.0)), 96.0, 0),
         ("extra_c", ((10.0, 3.5, 0.0), (11.6, 4.15, 0.6), (12.6, 4.0, 1.0)), 102.0, 1),
         ("extra_b", ((4.7, 3.1, 0.0), (6.2, 4.7, 0.25), (8.4, 5.15, 0.6), (10.0, 4.95, 0.88), (10.8, 5.15, 1.0)),
          112.0, 2))


def _pauldrons(fig: kit.Figure) -> None:
    """A domed shoulder plate in the team's enamel over two white lames, a gold star on its crest."""
    for side, sgn in fig.sides:
        skin = (f"upper_arm_{side}", f"clavicle_{side}", 0.7)
        for rect, table, half, upto in LAMES:
            n = fig.pick(10, 8, 6)
            rows = []
            for x, r, v in table:
                points = []
                for k in range(n + 1):
                    a = math.radians(half * (-1.0 + 2.0 * k / n))
                    dip = 0.5 * math.cos(a) if v == 1.0 else 0.0  # the rim comes to a soft point on top
                    points.append((sgn * (x + dip), kit.SHOULDER_Y + r * math.cos(a), r * math.sin(a)))
                rows.append((v, points))
            fig.grid(rows, rect, skin, outward=(sgn * 9.0, kit.SHOULDER_Y - 2.0, 0.0), upto=upto,
                     back_rect="inside" if rect == "extra_b" else None)
        for k in range(4):
            a = math.radians(90.0 * k)
            at = np.array([sgn * math.cos(a), 0.0, math.sin(a)])
            fig.gem(np.array([sgn * 7.9, kit.SHOULDER_Y + 5.2, 0.0]) + at * 0.7, 0.3, "gold", skin, axis=at, length=2.8,
                    upto=0)


def _limbs(fig: kit.Figure) -> None:
    """Vambraces and couters, cuisses, winged knee cops, greaves and pointed sabatons."""
    for side, sgn in fig.sides:
        fig.shell(f"arm_{side}", 19.8, kit.ARM_END, "leg", offset=lambda s: 0.5 - 0.2 * s, sides=(10, 6, 4),
                  v=(0.0, 0.4))
        elbow = (f"upper_arm_{side}", f"forearm_{side}", 0.5)
        fig.ball((sgn * 18.5, kit.SHOULDER_Y, -0.9), 1.65, "steel", elbow, sides=6, squash=(1.0, 1.0, 0.8), upto=1)
        fig.gem((sgn * 18.5, kit.SHOULDER_Y, -2.35), 0.55, "gold", elbow, axis=(0, 1, 0), length=1.5, upto=0)
        fig.shell(f"leg_{side}", 3.8, 19.2, "leg", offset=lambda s: 0.62 - 0.42 * s, sides=(12, 6, 4), v=(0.4, 1.0))
        fig.shell(f"leg_{side}", 22.0, 34.5, "leg", offset=lambda s: 0.4 - 0.15 * s, sides=(10, 6, 4), v=(0.4, 0.0))
        knee = (f"shin_{side}", f"thigh_{side}", 0.5)
        centre = np.array([sgn * 4.0, 20.6, 1.5])
        fig.ball(centre, 2.05, "steel", knee, sides=7, squash=(1.05, 1.2, 0.78))
        fig.sweep([centre + (0, -2.9, 0.2), centre + (0, 0, 1.75), centre + (0, 3.0, 0.4)], [0.0, (0.7, 0.3), 0.0],
                  "gold", knee, sides=4, upto=1)
        for up in (1.7, 0.1):  # the wing on its outer side
            root = centre + (sgn * 1.7, 0.2, -0.3)
            fig.lock([root, root + (sgn * 1.0, up * 0.6, -1.2), root + (sgn * 1.0, up + 0.6, -3.4)], 1.5, 0.4, knee,
                     rect="brim", sides=4, up=(sgn, 0, 0), root=0.6, v=(0.0, 1.0), upto=0)
        toe = [(sgn * 4.0, 1.05, 3.6), (sgn * 4.0, 0.98, 5.4), (sgn * 4.0, 0.7, 8.8)]
        fig.sweep(toe, [(1.66, 0.98), (1.55, 0.86), 0.0], "gold", f"foot_{side}", sides=4, up=(0, 1, 0), upto=1)


# ---- skirt, tabard, cape ----

# (height, half-width, half-depth, z of the centre): the pleated skirt under the plates
SKIRT = ((42.6, 5.7, 4.3, 0.2), (38.0, 7.9, 6.0, 0.0), (32.0, 9.4, 7.3, 0.0), (25.4, 10.9, 8.6, 0.0))
PLEATS = 12
TABARD_HEM = 20.4


def _skirt_at(y: float) -> tuple:
    """(half-width, half-depth, z) of the skirt at height y (held below its hem)."""
    ys = [r[0] for r in SKIRT][::-1]
    return tuple(float(np.interp(y, ys, [r[k] for r in SKIRT][::-1])) for k in (1, 2, 3))


def _skirt(fig: kit.Figure) -> None:
    """The pleated skirt under the tassets."""
    n = fig.pick(2 * PLEATS, 18, 8)
    skin = fig.leg_skin(SKIRT[-1][0], blend=4.0)
    rows = []
    for y, rs, rf, z in SKIRT:
        s = (SKIRT[0][0] - y) / (SKIRT[0][0] - SKIRT[-1][0])
        points = []
        for k in range(n + 1):
            a = math.radians(-180.0 + 360.0 * k / n)
            pleat = 1.0 + (0.05 if k % 2 else -0.05) * min(1.0, 2.0 * s)
            points.append((rs * pleat * math.sin(a), y, z + rf * pleat * math.cos(a)))
        rows.append((s, points))
    _halves(fig, rows, "sleeve", skin, (0.0, 33.0, 0.0))
    with fig.no_outline():
        fig.disc((0.0, SKIRT[-1][0] + 1.0, 0.0), 0.05, 8.2, "inside", skin, normal=(0, -1, 0), squash=1.28)


def _tabard(fig: kit.Figure) -> None:
    """The team-colour front panel with the order's lantern, from the belt to the knees, cut to a point."""
    heights = (40.8, 36.0, 31.0, 26.0, TABARD_HEM)
    n = fig.pick(8, 6, 4)
    rows = []
    for i, y in enumerate(heights):
        s = i / (len(heights) - 1)
        rs, rf, zc = _skirt_at(y)
        half = 3.7 + 1.5 * s
        points = []
        for k in range(n + 1):
            x = half * (-1.0 + 2.0 * k / n)
            z = zc + rf * math.sqrt(max(0.0, 1.0 - (x / (rs + 0.3)) ** 2)) + 1.0 + 1.5 * s * s
            points.append((x, y + (2.6 * abs(x) / half if i == len(heights) - 1 else 0.0), z))
        rows.append((s, points))
    fig.grid(rows, "cloak", fig.leg_skin(SKIRT[-1][0], blend=4.0), outward=(0.0, 30.0, 0.0), back_rect="cloth")


# The plates on each hip, the hindmost first: (height of the point, how far off the skirt, from and to azimuth).
TASSET_TOP = 41.6
TASSETS = ((32.0, 0.9, 104.0, 158.0), (30.2, 1.35, 62.0, 116.0), (31.2, 1.8, 28.0, 76.0))


def _tassets(fig: kit.Figure) -> None:
    """Three overlapping plates on each hip, each coming to a point."""
    skin, top = fig.leg_skin(27.0), TASSET_TOP
    for sgn in (1.0, -1.0):
        for k, (bottom, off, a0, a1) in enumerate(TASSETS):
            rows = []
            for i in range(4):
                s = i / 3
                points = []
                for j in range(5):
                    t = -1.0 + j / 2.0
                    az = math.radians(sgn * ((a0 + a1) / 2.0 + (a1 - a0) / 2.0 * t * (0.8 + 0.2 * s)))
                    y = top + (bottom - top) * s + (1.8 * abs(t) ** 1.5 if i == 3 else 0.0)
                    rs, rf, zc = _skirt_at(y)
                    out = off + 0.3 * s + 0.35 * (1.0 - t * t)
                    points.append(((rs + out) * math.sin(az), y, zc + (rf + out) * math.cos(az)))
                rows.append((s, points))
            fig.grid(rows, "extra_c", skin, outward=(0.0, top, 0.0), upto=2 if k else 1)


# The cape: (height at her left edge, height at its right edge, x of the left edge, x of the right, how far it stands
# off her), from the shoulders to the slanted hem.
CAPE = ((60.4, 59.3, 8.6, -4.6, 0.9), (55.4, 54.4, 9.6, -5.0, 1.2), (47.0, 47.0, 10.4, -5.2, 1.6),
        (38.0, 39.6, 11.6, -5.4, 1.4), (28.6, 32.4, 12.8, -5.8, 2.4), (18.6, 26.0, 14.0, -6.2, 4.0))


def _cape_depth(x: float, y: float) -> float:
    """The z of the outside of her back plates and skirt at (x, y)."""
    if y >= 43.4:
        row = kit.row_at(kit.TORSO, y)
        rs, rf, zc = row[1] + 0.9, row[2] + 0.9, row[3]
    else:
        rs, rf, zc = _skirt_at(y)
        rs, rf = rs + 1.4, rf + 1.4
    return zc - rf * math.sqrt(max(0.04, 1.0 - (x / rs) ** 2))


def _cape(fig: kit.Figure) -> None:
    """A long cape in the team colour that hangs off her left shoulder in deep folds: a white collar roll along its top,
    a gold clasp at each end."""
    n = fig.pick(16, 10, 6)
    rows = []
    for i, (y_l, y_r, x_l, x_r, off) in enumerate(CAPE):
        s = i / (len(CAPE) - 1)
        points = []
        for k in range(n + 1):
            t = k / n
            x, y = x_l + (x_r - x_l) * t, y_l + (y_r - y_l) * t
            fold = 0.75 * s * math.sin(2.0 * math.pi * 3.5 * t + 0.6)
            points.append(np.array([x, y, min(_cape_depth(x, y) - off - fold, -3.4)]))
        rows.append((s, points))
    fig.grid(rows, "skirt", fig.chain_skin("chest", "cape", "cape2", "cape3"), outward=(2.0, 40.0, 0.0),
             back_rect="ribbon")
    collar = [p + (0.0, 0.35, 0.1) for p in rows[0][1][::2]]
    fig.sweep(collar, (0.85, 0.7), "cloth", "chest", sides=fig.pick(5, 4, 3), up=(0, 1, 0), upto=1)
    for at, normal in ((collar[0], (0.5, 0.5, -0.7)), (collar[-1], (-0.2, 0.5, -0.8))):
        out = _unit(normal)
        fig.disc(at + out * 0.75, 0.0, 1.05, "gold", "chest", normal=out, sides=8, upto=1)
        fig.gem(at + out * 0.95, 0.5, "glow", "chest", axis=out, length=0.7, upto=0)


def _lantern(fig: kit.Figure) -> None:
    """A gold bracket off the belt, a chain and a hexagonal lantern with a pagoda roof and a flame in its glass."""
    skin = "lantern"
    hook, c = np.array(LANTERN_HOOK), np.array(LANTERN_CENTRE)
    fig.sweep([fig.torso_point(-118, 41.0, 1.9), (-8.6, 41.2, -5.2), hook + (0, 1.0, 0), hook], 0.24, "gold", "pelvis",
              sides=4, upto=1)
    ring = [c + (0.6 * math.sin(math.radians(a)), 5.6 + 0.6 * math.cos(math.radians(a)), 0) for a in range(0, 361, 60)]
    fig.sweep(ring, 0.14, "gold", skin, sides=3, up=(0, 0, 1), cap_start=False, cap_end=False, upto=0)
    fig.sweep([c + (0, y, 0) for y in (5.0, 4.3, 3.3, 2.75, 2.45)], [0.0, 0.5, 1.05, 1.95, 1.75], "gold", skin, sides=6,
              smooth_angle=30.0)
    fig.sweep([c + (0, 2.5, 0), c + (0, 0.0, 0), c + (0, -2.2, 0)], [1.15, 1.35, 1.1], "glow", skin, sides=6)
    fig.sweep([c + (0, y, 0) for y in (-2.0, -2.35, -2.9, -3.5)], [1.35, 1.7, 1.45, 0.5], "gold", skin, sides=6,
              smooth_angle=30.0)
    for k in range(6):  # the cage
        a = math.radians(60.0 * k)
        off = np.array([1.38 * math.sin(a), 0.0, 1.38 * math.cos(a)])
        fig.sweep([c + off + (0, 2.5, 0), c + off * 1.12, c + off * 0.95 + (0, -2.2, 0)], 0.15, "gold", skin, sides=3,
                  cap_start=False, cap_end=False, smooth_angle=30.0, upto=0)
    end = c + (0.0, -3.4, 0.0)
    fig.sweep([end - (0.0, drop, 0.0) for drop in (0.0, 0.5, 0.8, 3.2)], [0.2, 0.42, 0.28, 0.55], "ribbon", skin,
              sides=5, upto=1)  # a tassel under it


def _body(fig: kit.Figure) -> None:
    """The body where it shows: the plates and the skirt cover the rest."""
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.shell(f"arm_{side}", 6.0, 21.0, "arm", offset=0.1, sides=(12, 7, 4))
        fig.hand(side, cut=GLOVE_CUT)
        fig.shell(f"leg_{side}", 18.0, 22.6, "cloth", sides=(8, 6, 4))
        fig.foot(side, sole=None)


def build(fig: kit.Figure) -> None:
    for step in (_body, _hair, _cuirass, _gorget, _pauldrons, _limbs, _skirt, _tabard, _tassets, _cape, _lantern):
        step(fig)


# ---- painting ----

def _fill(distance, soft: float = 0.05):
    """Coverage of a shape from its signed distance (negative inside), its edge `soft` wide."""
    return P.edge(-distance, 0.0, soft)


def _box(x, y, cx: float, cy: float, half_w, half_h: float):
    """Signed distance of a rectangle; half_w may vary with y."""
    return np.maximum(np.abs(x - cx) - half_w, np.abs(y - cy) - half_h)


def _emblem(x, y, size: float, soft: float) -> tuple:
    """The order's lantern, `size` inches high, about (0, 0) with y up: coverage of (its frame and rays, its glass, its
    flame)."""
    x, y = np.abs(x) / size * 10.0, y / size * 10.0
    soft = soft / size * 10.0
    ring = np.abs(np.hypot(x, y - 4.3) - 0.62) - 0.2
    roof = np.maximum(np.maximum(x - 0.25 - 1.0 * np.clip(3.6 - y, 0.0, 9.0) ** 1.35 * 0.95, y - 3.6), 1.9 - y)
    eaves, foot = _box(x, y, 0.0, 1.75, 2.35, 0.22), _box(x, y, 0.0, -2.55, 1.9, 0.26)
    body = 1.25 + 0.1 * (1.6 - y)
    glass = _box(x, y, 0.0, -0.4, body, 1.95)
    bars = np.maximum(glass, body - 0.34 - x)
    base = _box(x, y, 0.0, -3.1, 1.2, 0.3)
    frame = np.minimum.reduce([ring, roof, eaves, foot, bars, base])
    flame = np.hypot(x / 0.62, (y + 0.9) / 0.8) - 1.0
    tongue = np.maximum(x - 0.55 * np.clip((1.1 - y) / 2.0, 0.0, 1.0) ** 0.8, np.maximum(-0.9 - y, y - 1.1))
    flame = np.minimum(flame, tongue)
    angle = np.degrees(np.arctan2(x, y + 0.4))
    r = np.hypot(x, y + 0.4)
    rays = np.zeros_like(x)
    for at, long in ((42.0, 1.5), (62.0, 1.0), (82.0, 1.5), (102.0, 1.0), (122.0, 1.5)):
        across = np.abs(np.radians(angle - at)) * r
        rays = np.maximum(rays, _fill(np.maximum(across - 0.2 * np.clip((3.7 + long - r) / long, 0.0, 1.0) - 0.02,
                                                 np.maximum(3.6 - r, r - 3.7 - long)), soft))
    return np.maximum(_fill(frame, soft), rays), _fill(glass, soft), _fill(flame, soft)


def _curl(x, y, cx: float, cy: float, r: float, start: float, turns: float, scale: float) -> np.ndarray:
    """A curl of filigree: a tapering line from angle `start` (degrees) that winds in on (cx, cy) by `turns` (negative:
    clockwise). scale: P.stroke's units per inch."""
    t = np.linspace(0.0, 1.0, 12)
    a = np.radians(start) + 2.0 * math.pi * turns * t
    radius = r * (1.0 - 0.82 * t)
    points = [(scale * (cx + q * math.cos(b)), scale * (cy + q * math.sin(b))) for q, b in zip(radius, a)]
    return P.stroke(x * scale, y * scale, points, list(scale * r * (0.10 + 0.22 * np.sin(math.pi * (0.25 + 0.75 * t)))))


def _spray(x, y, cx: float, cy: float, r: float, scale: float, up: float = 1.0) -> np.ndarray:
    """Engraved leafwork growing outward (+x) from (cx, cy): a large curl, a smaller one against it and a leaf."""
    out = _curl(x, up * y, cx + r, up * cy + 0.15 * r, r, 200.0, -1.15, scale)
    out = np.maximum(out, _curl(x, up * y, cx + 2.35 * r, up * cy - 0.35 * r, 0.62 * r, 150.0, 1.1, scale))
    leaf = [(cx + 1.9 * r, up * cy + 0.75 * r), (cx + 2.6 * r, up * cy + 0.95 * r), (cx + 3.5 * r, up * cy + 0.55 * r)]
    return np.maximum(out, P.stroke(x * scale, up * y * scale, [(scale * a, scale * b) for a, b in leaf],
                                    [0.04 * r * scale, 0.42 * r * scale, 0.0]))


def _lozenge(x, y, size: float, hole: float, soft: float = 0.05):
    """A diamond about (0, 0) with a smaller one cut out of it."""
    d = np.abs(x) + np.abs(y)
    return _fill(np.maximum(d - size, hole - d), soft)


def _edged(img, gold, soft_line):
    """Gold over a picture with the thin dark line of a pen round it (soft_line: coverage a little wider)."""
    return P.mix(P.mix(img, PEN, np.clip(soft_line - gold, 0.0, 1.0)), GOLD, gold)


def _enamel(u, shade_from: float = 0.33):
    """White enamel round a limb (u = 0.5 at the front): the sides in shade, a streak of light."""
    across = np.abs(u - 0.5)
    img = P.mix(P.flat(u, STEEL), STEEL_DARK, P.edge(across, shade_from, 0.008))
    return P.mix(img, STEEL_LIGHT, P.line(u, 0.40, 0.025, 0.006))


def _rims(x, at, half: float, soft: float):
    """(gold, dark line) of a gold rim at x = at."""
    return P.line(x, at, half, soft), P.line(x, at, half + 0.6 * half, soft)


def _paint_cuirass(canvas: P.Canvas) -> None:
    """The breastplate, drawn in inches from her front (u = 1): the order's lantern in gold relief under a gold
    neckline, blue enamel at the sides."""
    u, v = canvas.uv("extra_a")
    x, y = (1.0 - u) * 17.0, 57.6 - 12.2 * v
    img = P.mix(P.flat(u, STEEL), STEEL_DARK, P.edge(x, 11.0, 0.1))
    edge = 4.3 + 0.13 * (y - 51.0) ** 2 * (y > 51.0) + 0.05 * (51.0 - y) * (y <= 51.0)  # where the blue panel begins
    panel = P.edge(x, edge, 0.05) * P.edge(-x, -10.2, 0.05)
    img = P.mix(img, (226, 226, 226), panel)
    img = P.mix(img, (186, 186, 196), panel * P.edge(x, edge + 3.4, 0.05))
    gold, dark = np.zeros_like(u), np.zeros_like(u)
    for line, half in ((x - edge, 0.17), (x - 10.2, 0.14), (y - 57.2, 0.4)):
        gold = np.maximum(gold, P.line(line, 0.0, half, 0.05))
        dark = np.maximum(dark, P.line(line, 0.0, half + 0.1, 0.05))
    leaves = np.maximum(_spray(x, y, 4.9, 53.2, 0.8, 0.33), _spray(x, y, 5.0, 49.6, 0.7, 0.33, -1.0))
    gold = np.maximum(gold, panel * leaves)
    frame, glass, flame = _emblem(x, y - 52.2, 6.4, 0.05)
    grown, _, _ = _emblem(x, y - 52.2, 6.4, 0.16)
    img = _edged(img, np.maximum(gold, frame), np.maximum(dark, 0.8 * grown))
    img = P.mix(P.mix(img, (255, 240, 190), glass * (1.0 - frame)), (255, 200, 96), flame * (1.0 - frame))
    canvas.put("extra_a", img, spec=0.5)
    canvas.set_team("extra_a", panel * (1.0 - np.maximum(gold, dark)))
    canvas.set_glow("extra_a", glass * (1.0 - frame), 0.55)


def _paint_waist(canvas: P.Canvas) -> None:
    """The plackart (upper half of the rect, u = 1 at her front) and the fauld lames."""
    u, v = canvas.uv("torso")
    t = np.where(v < 0.5, v * 2.0, v * 2.0 - 1.0)
    x = (1.0 - u) * 16.0
    upper = v < 0.5
    img = P.mix(P.flat(u, STEEL), STEEL_DARK, np.where(upper, P.edge(x, 9.5, 0.1), P.edge(np.abs(u - 0.5), 0.33, 0.01)))
    gold, dark = _rims(t, 0.07, 0.07, 0.012)
    more, line = _rims(t, 0.97, 0.05, 0.012)
    gold, dark = np.maximum(gold, more), np.maximum(dark, line)
    ribs = P.line(x - 0.9 * t, 2.6, 0.07, 0.04) + P.line(x - 1.4 * t, 5.2, 0.07, 0.04)
    img = P.mix(img, STEEL_DARK, np.clip(ribs, 0.0, 1.0) * upper)
    y = (0.5 - t) * 5.6
    gold = np.maximum(gold, _spray(x, y, 0.25, 0.7, 0.62, 0.33) * upper)
    gold = np.maximum(gold, _lozenge(x * 1.9, y + 0.55, 0.95, 0.35) * upper)
    studs = np.hypot((u * 16.0) % 1.0 - 0.5, (t - 0.5) * 1.1) - 0.13
    gold = np.maximum(gold, _fill(studs, 0.03) * ~upper)
    canvas.put("torso", _edged(img, gold, np.maximum(gold, dark)), spec=0.5)


def _paint_gorget(canvas: P.Canvas) -> None:
    """The bib (u = 1 at the front) and its collar, both with v from the top."""
    u, v = canvas.uv("headgear")
    x = (1.0 - u) * 13.0
    img = P.mix(P.flat(u, STEEL), STEEL_DARK, P.edge(x, 8.0, 0.1))
    gold, dark = _rims(v, 0.965, 0.035, 0.005)
    for at, half in ((0.03, 0.028), (0.24, 0.022), (0.32, 0.022)):
        more, line = _rims(v, at, half, 0.005)
        gold, dark = np.maximum(gold, more), np.maximum(dark, line)
    y = (0.93 - v) * 7.0  # inches over the rim of the bib
    gold = np.maximum(gold, _spray(x, y, 0.45, 1.25, 0.6, 0.33))
    gold = np.maximum(gold, _lozenge(x * 2.2, y - 1.3, 1.0, 0.4))
    collar = P.edge(-v, -0.27, 0.004)
    img = P.mix(img, (226, 226, 226), collar)
    canvas.put("headgear", _edged(img, gold, np.maximum(gold, dark)), spec=0.5)
    canvas.set_team("headgear", collar * (1.0 - np.maximum(gold, dark)))


def _paint_plates(canvas: P.Canvas) -> None:
    """The shoulder domes (u round the arm, v from the neck outward), and the white lames and tassets."""
    u, v = canvas.uv("extra_b")
    x, y = (u - 0.5) * 19.0, v * 6.6
    img = P.mix(P.flat(u, (226, 226, 226)), (184, 184, 194), P.edge(np.abs(x), 6.4, 0.08))
    img = P.mix(img, (255, 255, 255), P.line(y - 0.02 * x * x, 1.55, 0.09, 0.05) * P.edge(-np.abs(x + 1.0), -3.0, 0.1))
    gold, dark = np.zeros_like(u), np.zeros_like(u)
    for value, half in ((y - 6.2, 0.42), (y - 5.05, 0.09), (np.abs(x) - 9.2, 0.35), (y - 0.1, 0.2)):
        gold = np.maximum(gold, P.line(value, 0.0, half, 0.04))
        dark = np.maximum(dark, P.line(value, 0.0, half + 0.09, 0.04))
    gold = np.maximum(gold, _spray(np.abs(x), y, 1.5, 3.0, 1.0, 0.33))
    gold = np.maximum(gold, _lozenge(x * 1.4, y - 3.0, 1.25, 0.55))
    canvas.put("extra_b", _edged(img, gold, np.maximum(gold, dark)), spec=0.45)
    canvas.set_team("extra_b", 1.0 - np.maximum(gold, dark))
    u, v = canvas.uv("extra_c")
    across = np.abs(u - 0.5)
    img = P.mix(P.flat(u, STEEL), STEEL_DARK, P.edge(v, 0.62, 0.01) * P.edge(-v, -0.80, 0.01))
    img = P.mix(img, STEEL_LIGHT, P.line(v, 0.22, 0.03, 0.01))
    gold, dark = _rims(v, 0.93, 0.075, 0.01)
    more, line = _rims(across, 0.49, 0.04, 0.006)
    gold, dark = np.maximum(gold, more), np.maximum(dark, line)
    gold = np.maximum(gold, _lozenge(across * 2.2, (v - 0.42) * 2.0, 0.37, 0.31, 0.02))
    gold = np.maximum(gold, _lozenge(across * 2.2, (v - 0.42) * 2.0, 0.22, 0.0, 0.02))
    canvas.put("extra_c", _edged(img, gold, np.maximum(gold, dark)), spec=0.5)


def _paint_limb_plates(canvas: P.Canvas) -> None:
    """Vambraces and cuisses (v 0..0.4, the elbow or the hip side at 0.4 for the cuisse), greaves below them; feathers;
    the sabatons."""
    u, v = canvas.uv("leg")
    img = _enamel(u)
    gold, dark = np.zeros_like(u), np.zeros_like(u)
    for at, half in ((0.02, 0.022), (0.385, 0.018), (0.415, 0.02), (0.98, 0.022), (0.72, 0.010)):
        more, line = _rims(v, at, half, 0.004)
        gold, dark = np.maximum(gold, more), np.maximum(dark, line)
    keel = P.edge(-np.abs(u - 0.5), -0.03 * np.clip((v - 0.44) / 0.1, 0.0, 1.0), 0.006) * P.band(v, 0.44, 0.96)
    keel = np.maximum(keel, _fill(np.abs(u - 0.5) * 4.0 + np.abs(v - 0.2) * 9.0 - 0.55, 0.03))
    gold, dark = np.maximum(gold, keel), np.maximum(dark, P.line(u, 0.5, 0.045, 0.006) * P.band(v, 0.45, 0.96))
    canvas.put("leg", _edged(img, gold, np.maximum(gold, dark)), spec=0.5)
    u, v = canvas.uv("brim")  # feathers: white, a gold quill, barbs drawn in pen, blue tips
    across = np.abs(u - 0.5)
    img = P.mix(P.flat(u, STEEL_LIGHT), STEEL_DARK, P.edge(across, 0.36, 0.01))
    barbs = P.line((v * 7.0 - across * 3.2) % 1.0, 0.5, 0.05, 0.02) * P.edge(across, 0.06, 0.01)
    img = P.mix(img, STEEL_DARK, 0.75 * barbs)
    img = P.mix(img, BLUE, P.edge(v - 0.25 * across, 0.72, 0.01))
    canvas.put("brim", P.mix(img, GOLD, P.edge(-across, -0.035, 0.008) * P.edge(-v, -0.85, 0.01)), spec=0.1)
    u, v = canvas.uv("foot")
    img = _enamel(u, 0.36)
    lames = P.line((v * 9.0 + 1.6 * (u - 0.5) ** 2 * 4.0) % 1.0, 0.5, 0.06, 0.03) * P.band(v, 0.3, 0.82)
    img = P.mix(img, P.shade(STEEL_DARK, 0.8), lames)
    canvas.put("foot", P.mix(img, GOLD, P.edge(v, 0.86, 0.006)), spec=0.5)


def _paint_cloth(canvas: P.Canvas, rng) -> None:
    """The pleated skirt (white over a band in the team colour) and the sleeves."""
    u, v = canvas.uv("sleeve")
    pleat = (u * PLEATS / 2.0) % 1.0
    img = P.mix(P.flat(u, CLOTH), CLOTH_SHADE, P.edge(0.46 * np.clip(v / 0.4, 0.0, 1.0) - pleat, 0.0, 0.012))
    img = P.mix(img, P.shade(CLOTH_SHADE, 0.8), P.line(pleat, 0.01, 0.03, 0.012) * (v > 0.1))
    band = P.band(v, 0.66, 0.90)
    gold = np.maximum(P.line(v, 0.655, 0.012, 0.004), P.line(v, 0.905, 0.014, 0.004))
    gold = np.maximum(gold, _fill(np.abs(pleat - 0.5) * 1.5 + np.abs(v - 0.78) * 9.0 - 0.42, 0.04))
    canvas.put("sleeve", img)
    canvas.set_team("sleeve", band * (1.0 - gold))
    canvas.px("sleeve")[...] = P.mix(canvas.px("sleeve"), GOLD, gold)
    u, v = canvas.uv("arm")
    across = np.abs(u - 0.5)
    img = P.mix(P.flat(u, (226, 226, 226)), (180, 180, 190), P.edge(across, 0.34, 0.01))
    img = P.mix(img, (180, 180, 190), P.folds(rng, u, v, 5, depth=0.5))
    gold = np.maximum(P.line(across, 0.0, 0.03, 0.006), P.line(v, 0.86, 0.02, 0.005))
    canvas.put("arm", P.mix(img, GOLD, gold))
    canvas.set_team("arm", 1.0 - gold)


def _paint_panel(canvas: P.Canvas, name: str, img, x, y, half, hem, emblem) -> None:
    """A hanging in the team colour: a gold border with a white line inside it, the lantern in its field. half: inches
    from the middle to the edge; hem: inches above the hem; emblem = (cx, cy, size)."""
    edge = np.minimum(half - np.abs(x), hem)
    border, line = P.edge(-edge, -0.75, 0.05), P.line(edge, 1.25, 0.1, 0.05)
    studs = _fill(np.hypot((y % 1.6) - 0.8, edge - 0.38) - 0.17, 0.04)
    frame, glass, flame = _emblem(x - emblem[0], y - emblem[1], emblem[2], 0.05 * emblem[2] / 6.0)
    canvas.put(name, img)
    canvas.set_team(name, np.ones_like(x))
    tone = np.clip(canvas.px(name) / P.C.rgb(P.TEAM_GREY), 0.0, 1.0)
    out = P.mix(canvas.px(name), P.C.rgb(CLOTH) * tone, line)
    out = _edged(out, np.maximum(border, frame), np.maximum(P.edge(-edge, -0.9, 0.05), frame))
    out = P.mix(out, GOLD_DARK, studs * border)
    out = P.mix(P.mix(out, (255, 240, 190), glass * (1.0 - frame)), (255, 200, 96), flame * (1.0 - frame))
    canvas.px(name)[...] = out
    canvas.masks(name)[..., 2] *= 1.0 - np.clip(border + line + frame + glass + P.edge(-edge, -0.9, 0.05), 0.0, 1.0)
    canvas.set_spec(name, np.maximum(border, frame), 0.45)
    canvas.set_glow(name, glass * (1.0 - frame), 0.6)


def _paint_hangings(canvas: P.Canvas, rng) -> None:
    """The tabard and the cape (u from her left edge to the right one)."""
    u, v = canvas.uv("cloak")
    half = 3.7 + 1.5 * v
    x, y = (u - 0.5) * 2.0 * half, 40.8 - (40.8 - TABARD_HEM) * v
    img = P.mix(P.flat(u, (232, 232, 232)), (184, 184, 194), P.folds(rng, u, v, 5, depth=0.55))
    hem = y - TABARD_HEM - 2.6 * np.abs(u - 0.5) * 2.0 * v ** 3
    _paint_panel(canvas, "cloak", img, x, y, half, hem, (0.0, 30.4, 7.4))
    u, v = canvas.uv("skirt")
    half = 6.6 + 3.5 * v
    img = P.mix(P.flat(u, (232, 232, 232)), (184, 184, 194), P.folds(rng, u, v, 9, depth=0.85))
    x, y = (u - 0.5) * 2.0 * half, 60.0 - 40.0 * v
    _paint_panel(canvas, "skirt", img, x, y, half, np.minimum(y - 20.0, 99.0), (0.0, 38.5, 11.0))


def _paint_face(canvas: P.Canvas) -> None:
    """A captain's look: level brows, clear eyes, a small confident smile."""
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=IRIS, iris_dark=(18, 78, 104),
                                iris_light=(176, 246, 222), eye_shape="sharp", eye_size=1.08, lash=(58, 38, 44),
                                lash_weight=1.1, brow="stern", brow_colour=BROW, mouth="smile", lip=LIP, blush=0.45,
                                hairline=3.6))


def paint(canvas: P.Canvas, rng) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    _paint_face(canvas)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, tips=(HAIR_TIPS,), tips_at=0.76)
    glove.paint(canvas, GLOVES)
    _paint_cuirass(canvas)
    _paint_waist(canvas)
    _paint_gorget(canvas)
    _paint_plates(canvas)
    _paint_limb_plates(canvas)
    _paint_cloth(canvas, rng)
    _paint_hangings(canvas, rng)
