"""Frost Oracle (Lantern Wardens): a serene seer from the far north who speaks rarely and is
always right; cold and regal, kind underneath. Warden scheme (paint.WARDENS): a white coat-dress
with white fur, gold clasps and a gold filigree belt, the team's sky blue on the coat's front and
back panels, the bodice panel, the cape's lining and band, the sleeves and the hair ribbon. She
carries a staff.

Her silhouette is a crown of ice: tall pale-blue crystal spikes that fan up from a team-colour
circlet edged in gold, the tallest in the middle, two more rising behind her head, all softly
glowing. Very long straight silver-white hair: bangs parted in the middle in broad pointed locks of
different lengths, cheek-length side pieces, two long side locks tied with gold rings that swing
over her chest, and four broad masses down her back to the backs of her knees, gathered low by a
team-colour ribbon (a chain of two swinging joints). Calm half-lowered pale blue eyes with a dark
lash line and white lashes, softly arched brows, a small closed smile, a small ice-blue mark
between her brows; icicle earrings. A short fur-lined shoulder cape (white outside with a broad
team band, team lining, a gold-embroidered snowflake on the back) over a high fur collar with a
team gem clasp; team sleeves that billow below the forearm and gather into narrow white fur cuffs;
pale blue gloves with an ice stone; a white bodice with a team panel closed by gold frog clasps; a gold filigree
belt with a medallion and two strings of pearl-and-gold prayer beads ending in ice crystals (they
swing); a white coat skirt to mid-calf with team panels front and back, gold borders, embroidered
snowflakes and a fur hem; pale blue fur-topped boots.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import glove, kit
from . import paint as P
from .rig import Dangle

NAME = "frost_oracle"
TEAM = "wardens"
TITLE = "Frost Oracle"
BLURB = "A serene seer of the far north under a crown of ice: she speaks rarely and is always right."
FOCUS = "staff"

BUILD = kit.Build(bust=0.95, waist=0.92, hips=0.95, shoulders=1.0, arms=0.95, head=1.02)

# Her palette: the Wardens' white, pale blue and gold; silver-white hair; ice as the glowing accent.
W = P.WARDENS
CLOTH, CLOTH_SHADE, CLOTH_LIGHT = W.cloth, W.cloth_shade, W.cloth_light
SECOND, SECOND_SHADE = W.second, W.second_shade
GOLD, GOLD_SHADE = W.trim, W.trim_shade
SKIN, SKIN_SHADE = (255, 240, 234), (234, 208, 216)
HAIR_DARK, HAIR_LIGHT = (172, 182, 216), (255, 255, 255)
HAIR_STEPS = ((206, 214, 236), (220, 226, 242), (232, 238, 250), (242, 246, 255))     # roots to tips
FUR, FUR_SHADE = (250, 251, 255), (206, 212, 236)
ICE, ICE_DEEP = (184, 230, 255), (120, 176, 232)
PEARL = (246, 246, 252)

SWATCHES = {
    "gold": P.Swatch(GOLD, spec=0.7),
    "team": P.Swatch((0, 0, 0), team=True),
    "team_gem": P.Swatch((0, 0, 0), illum=0.8, team=True),
    "ice": P.Swatch(ICE, spec=0.6, illum=0.7),
    "lining": (128, 148, 198),
    "coat_in": SECOND,
}
# Pale blue suede gloves; the sleeves' fur ring is their cuff's trim. A gold plate with an ice stone.
GLOVES = glove.Look((198, 218, 244), SECOND_SHADE, CLOTH_LIGHT, trim=GOLD, plate=GOLD, gem=ICE, seam=SECOND_SHADE)
GLOVE_CUT = glove.Cut(top=26.9, flare=0.3)

# Her own joints: the back sheet of hair (a chain of two on the chest, so it lies along her back when
# she leans; below the hips it hangs with the coat), the two long side locks, the earrings, the back
# of the cape, and the two strings of prayer beads.
BEADS = ((4.1, 42.4, 3.6), (6.9, 31.0, 6.3))          # left string: top on the belt, tip of the crystal
JOINTS = [
    ("hair_1", "chest", (0.0, 63.0, -6.4), Dangle(stiffness=80.0, damping=8.0, hang=0.35, limit=25.0, radius=1.0)),
    ("hair_2", "hair_1", (0.0, 50.0, -10.0), Dangle(tip=(0.0, 38.0, -10.1), stiffness=45.0, damping=6.0, hang=0.5,
                                                    limit=35.0, radius=1.0)),
    ("lock_l", "head", (5.7, 63.4, 2.2), Dangle(tip=(5.3, 46.5, 4.6), stiffness=55.0, damping=6.0, hang=0.85,
                                                limit=35.0)),
    ("lock_r", "head", (-5.7, 63.4, 2.2), Dangle(tip=(-5.3, 46.5, 4.6), stiffness=55.0, damping=6.0, hang=0.85,
                                                 limit=35.0)),
    ("ear_l", "head", (5.0, 65.0, 0.2), Dangle(tip=(5.1, 60.6, 0.3), stiffness=140.0, damping=6.0, hang=0.8,
                                               limit=40.0, radius=0.4)),
    ("ear_r", "head", (-5.0, 65.0, 0.2), Dangle(tip=(-5.1, 60.6, 0.3), stiffness=140.0, damping=6.0, hang=0.8,
                                                limit=40.0, radius=0.4)),
    ("cape", "chest", (0.0, 54.0, -6.4), Dangle(tip=(0.0, 43.0, -8.6), stiffness=90.0, damping=7.0, hang=0.45,
                                                limit=30.0, radius=1.0)),
    ("beads_l", "pelvis", BEADS[0], Dangle(tip=BEADS[1], stiffness=70.0, damping=5.0, hang=0.8, limit=40.0,
                                           radius=0.5)),
    ("beads_r", "pelvis", (-BEADS[0][0],) + BEADS[0][1:], Dangle(tip=(-BEADS[1][0],) + BEADS[1][1:], stiffness=70.0,
                                                                 damping=5.0, hang=0.8, limit=40.0, radius=0.5)),
]

# Serene: chin a touch down, the head tilted as if listening.
STANCE = {"head": Q.chain(Q.rz(-3.0), Q.rx(4.0))}


# --------------------------------------------------------------------------- helpers

def _fur(fig: kit.Figure, path, r: float, skin, sides: int = 6, upto: int = 2) -> None:
    """A soft scalloped fur roll along a path: the radius swells and dips at every point."""
    radii = [(r * (1.0 if i % 2 == 0 else 0.78), r * (0.92 if i % 2 == 0 else 0.72)) for i in range(len(path))]
    fig.sweep(path, radii, "extra_b", skin, sides=sides, up=(0, 1, 0), cap_start=False, cap_end=False, upto=upto)


def _ellipse(rs: float, rf: float, y: float, z: float, az: float, out: float = 0.0) -> np.ndarray:
    a = math.radians(az)
    return np.array([(rs + out) * math.sin(a), y, z + (rf + out) * math.cos(a)])


def _strand(fig: kit.Figure, path, width: float, thick: float, skin, sides: int = 5, up=(0.0, 0.0, 1.0),
            v=(0.1, 1.0), upto: int = 2) -> None:
    """A lock of straight hair cut blunt: narrow at the root, full along its length, square at the end."""
    n = len(path)
    radii = []
    for i in range(n):
        s = i / (n - 1)
        w = 0.65 + 0.35 * min(1.0, s * 4.0)
        radii.append((width * 0.5 * w, thick * 0.5 * w))
    radii[-1] = (radii[-1][0] * 0.85, radii[-1][1] * 0.6)
    fig.sweep(path, radii, "hair", skin, sides=sides, up=up, v=v, cap_start=True, cap_end=True, upto=upto,
              smooth_angle=50.0)


def _shard(fig: kit.Figure, base, direction, length: float, width: float, upto: int = 2) -> None:
    """One crystal of the crown: a four-sided spike, widest a third of the way up."""
    d = np.asarray(direction, np.float64)
    d = d / np.linalg.norm(d)
    path = [base - d * 0.4, base + d * length * 0.3, base + d * length]
    fig.sweep(path, [(width * 0.45, width * 0.35), (width, width * 0.62), (0.0, 0.0)], "headgear", "head", sides=4,
              up=(0, 0, 1), smooth_angle=10.0, upto=upto)


# --------------------------------------------------------------------------- hair

def _back_skin(fig: kit.Figure):
    chain, hang = fig.chain_skin("hair_1", "hair_2"), fig.hang_skin()

    def skin(p):
        y = float(p[1])
        if y > 66.0:
            return fig.skin("head")
        if y > 62.0:
            return fig.skin("hair_1", "head", (66.0 - y) / 4.0)
        if y > 38.0:
            return chain(p)
        if y > 30.0:
            return fig.skin("hair_2", "pelvis", (y - 30.0) / 8.0)
        return hang(p)
    return skin


# (height, half-width of the sheet, z of its middle): the sheet of hair below the head
# (height, half-width of the sheet, z of its middle): the sheet of hair below the head, gathered by the
# ribbon at RIBBON_Y and flaring a little below it
BACK_SHEET = ((61.0, 5.3, -6.9), (56.0, 6.7, -9.0), (49.0, 7.2, -10.8), (40.0, 6.9, -10.7), (33.0, 5.4, -10.5),
              (28.0, 6.1, -10.3))
RIBBON_Y = 33.0
# (position across the back -1..1, where the mass ends, width): four broad masses, the middle ones longest
BACK_MASSES = ((-1.0, 25.6, 5.0), (-0.34, 22.0, 5.4), (0.34, 23.2, 5.4), (1.0, 26.4, 5.0))


def _back_hair(fig: kit.Figure) -> None:
    """The straight sheet down the back: four broad masses that taper to points at different lengths,
    gathered low by a team-colour ribbon."""
    skin = _back_skin(fig)
    masses = BACK_MASSES if fig.lod < 2 else BACK_MASSES[::3] + ((0.0, 22.4, 7.0),)
    for i, (s, end, w) in enumerate(masses):
        az = 180.0 - 64.0 * s
        lift = 0.35 * (i % 2)                                         # the inner masses lie on top
        path = [fig.head_point(az * 0.98 + 180 * 0.02, 71.4, 0.6), fig.head_point(az, 68.2, 0.85 + lift),
                fig.head_point(az, 65.0, 1.0 + lift)]
        for y, hw, z in BACK_SHEET:
            path.append(np.array([hw * s, y, z + 1.1 * s * s - lift]))
        path += [np.array([6.4 * s, end + 3.0, -10.2 + s * s - lift]), np.array([6.2 * s, end, -10.2 + s * s - lift])]
        n = len(path)
        radii = [(w * 0.5, 0.6)] * n
        radii[0] = (w * 0.3, 0.4)
        radii[-3], radii[-2], radii[-1] = (w * 0.45, 0.55), (w * 0.3, 0.45), (0.0, 0.0)
        fig.sweep(path, radii, "hair", skin, sides=fig.pick(6, 4, 4), up=(0, 0, -1), v=(0.12, 1.0))
    _ribbon(fig, skin)


def _ribbon(fig: kit.Figure, skin) -> None:
    """A wide team-colour ribbon round the back hair at its lower third, with two tails."""
    _, hw, z = BACK_SHEET[4]
    rings = [fig.ring((0.0, RIBBON_Y + dy, z + 0.6), hw + 1.0, 1.55, t, skin) for dy, t in ((0.9, 0.0), (-0.9, 1.0))]
    fig.tube(rings, 10, (0, -1, 0), (0, 0, -1), "team", cap_start="team", cap_end="team")
    knot = np.array([0.0, RIBBON_Y, z - 0.95])
    fig.ball(knot, 0.75, "team", skin, sides=6, squash=(1.3, 1.0, 0.7), upto=1)
    for sgn in (1.0, -1.0):
        path = [knot + (sgn * 0.4, -0.3, -0.1), knot + (sgn * 1.6, -3.0, -0.35), knot + (sgn * 2.2, -6.5, -0.2),
                knot + (sgn * 2.0, -9.0, 0.0)]
        fig.sweep(path, [(0.7, 0.12), (0.95, 0.14), (1.05, 0.14), (0.0, 0.0)], "team", skin, sides=4,
                  up=(0, 0, -1), upto=1)


# (root azimuth, tip azimuth, tip height, width): the bangs part in the middle and sweep outward
BANGS = ((7, 18, 68.2, 3.4), (26, 40, 69.1, 3.3), (44, 56, 67.3, 3.0))


def _bangs(fig: kit.Figure) -> None:
    """Bangs parted in the middle: three broad pointed locks either side, of clearly different
    lengths, curving outward; a cheek-length piece either side."""
    for _, sgn in fig.sides:
        for root_az, tip_az, tip_y, width in BANGS:
            mid_az = root_az + (tip_az - root_az) * 0.45
            path = [fig.head_point(sgn * root_az, 72.2, 0.4), fig.head_point(sgn * mid_az, 71.0, 0.85),
                    fig.head_point(sgn * (mid_az + tip_az) / 2, (71.0 + tip_y) / 2, 0.8),
                    fig.head_point(sgn * tip_az, tip_y, 0.45)]
            fig.lock(path, width, 0.6, "head", up=(0, 0, 1), root=0.55, v=(0.3, 0.9))
        path = [fig.head_point(sgn * 54, 71.4, 0.5), fig.head_point(sgn * 60, 68.8, 1.0),
                fig.head_point(sgn * 62, 66.0, 1.05), fig.head_point(sgn * 63, 63.6, 0.95)]
        _strand(fig, path, 2.4, 0.9, "head", sides=4, up=(sgn, 0, 0.5), upto=1)


def _lock_skin(fig: kit.Figure, side: str):
    """A side lock: the head above the jaw, its swinging joint below."""
    chain = fig.chain_skin("head", f"lock_{side}")
    return lambda p: fig.skin("head") if p[1] > 63.4 else chain(p)


LOCK_PATH = ((5.8, 62.0, 2.3), (5.9, 59.0, 3.2), (5.8, 55.0, 4.3), (5.6, 51.5, 4.9), (5.4, 48.5, 4.9),
             (5.3, 46.3, 4.7))
LOCK_RINGS = (1, 4)                                                   # gold rings round these points of the path


def _side_locks(fig: kit.Figure) -> None:
    """Two long straight locks in front of the ears down to the chest, each tied with two gold rings."""
    for side, sgn in fig.sides:
        skin = _lock_skin(fig, side)
        low = [np.array([sgn * x, y, z]) for x, y, z in LOCK_PATH]
        path = [fig.head_point(sgn * 66, 70.4, 0.5), fig.head_point(sgn * 76, 67.6, 1.0),
                fig.head_point(sgn * 80, 64.8, 1.25)] + low
        _strand(fig, path, 2.5, 1.15, skin, sides=6, up=(0, 0, 1))
        for i in LOCK_RINGS:
            c = low[i]
            axis = low[i + 1] - low[i - 1]
            axis /= np.linalg.norm(axis)
            rings = [fig.ring(c - axis * 0.35, 1.42, 0.8, 0.0, skin), fig.ring(c + axis * 0.35, 1.42, 0.8, 1.0, skin)]
            fig.tube(rings, 8, axis, (0, 0, 1), "gold", upto=1, cap_start="gold", cap_end="gold")


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.5, hairline=71.4, temple=54.0, ear=74.0, nape=63.2)
    _bangs(fig)
    _side_locks(fig)
    _back_hair(fig)


# --------------------------------------------------------------------------- crown and earrings

def _band_y(az: float) -> float:
    return 71.4 + 0.7 * (1.0 - math.cos(math.radians(az))) * 0.5


# (azimuth, length, lean, width): the crystals that fan up from the circlet
CRYSTALS = ((0, 13.0, 0, 1.0), (-15, 10.4, -13, 0.85), (15, 10.4, 13, 0.85), (-30, 7.8, -26, 0.72),
            (30, 7.8, 26, 0.72), (-45, 5.2, -38, 0.6), (45, 5.2, 38, 0.6))


def _crown(fig: kit.Figure) -> None:
    ring = [fig.head_point(az, _band_y(az), 1.0) for az in range(0, 361, 20)]
    fig.sweep(ring, (0.42, 0.26), "team", "head", sides=fig.pick(5, 4, 3), up=(0, 1, 0), cap_start=False,
              cap_end=False)
    rim = [fig.head_point(az, _band_y(az) - 0.42, 1.05) for az in range(0, 361, 30)]   # a gold rim under the band
    fig.sweep(rim, (0.14, 0.14), "gold", "head", sides=3, up=(0, 1, 0), cap_start=False, cap_end=False, upto=0)
    with fig.no_outline():
        for k, (az, length, lean, width) in enumerate(CRYSTALS):
            base = fig.head_point(az, _band_y(az), 1.1)
            lean_r = math.radians(lean)
            _shard(fig, base, (math.sin(lean_r), math.cos(lean_r), -0.12), length, width * fig.pick(1.0, 1.15, 1.3),
                   upto=2 if k < 5 else 1)
        for sgn in (1.0, -1.0):
            base = fig.head_point(sgn * 148, _band_y(148), 1.1)
            _shard(fig, base, (sgn * 0.62, 1.0, -0.35), 9.6, 0.85)
            base = fig.head_point(sgn * 115, _band_y(115), 1.1)
            _shard(fig, base, (sgn * 0.8, 1.0, -0.1), 5.0, 0.6, upto=0)
    fig.gem(fig.head_point(0, _band_y(0) + 0.1, 1.5), 0.6, "team_gem", "head", axis=(0, 1, 0), length=1.8)


def _earrings(fig: kit.Figure) -> None:
    for side, sgn in fig.sides:
        top = fig.pos(f"ear_{side}")
        skin = fig.chain_skin("head", f"ear_{side}")
        fig.ball(top + (0, 0.2, 0), 0.32, "gold", "head", sides=6, upto=0)
        with fig.no_outline():
            fig.sweep([top, top + (0, -1.4, 0.0), top + (sgn * 0.1, -4.4, 0.1)], [(0.0, 0.0), (0.42, 0.42), (0.0, 0.0)],
                      "ice", skin, sides=4, upto=1, smooth_angle=10.0)


# --------------------------------------------------------------------------- the shoulder cape

# (s down the cape, half-width, half-depth, z of the centre, opening at the front in degrees)
CAPE = ((0.0, 3.4, 3.1, 0.2, 26.0), (0.13, 8.2, 4.9, 0.0, 36.0), (0.34, 10.8, 6.0, -0.2, 48.0),
        (0.65, 11.8, 6.8, -0.3, 56.0), (1.0, 12.3, 7.2, -0.3, 60.0))
CAPE_TOP = 60.8


def _cape_hem(az: float) -> float:
    """Height of the cape's hem: short at the front, long at the back."""
    return 45.0 - 2.6 * math.cos(math.radians(az))


def _cape_skin(fig: kit.Figure):
    """The chest; the back below the shoulder blades swings on the cape joint; over the shoulders it
    follows the collarbone a little, so a raised arm lifts it."""
    def skin(p):
        x, y, z = float(p[0]), float(p[1]), float(p[2])
        if z < -2.0 and y < 54.0:
            return fig.skin("cape", "chest", min(1.0, (54.0 - y) / 9.0))
        if abs(x) > 7.0:
            side = "l" if x > 0 else "r"
            return fig.skin("chest", f"clavicle_{side}", 1.0 - min(0.55, (abs(x) - 7.0) / 6.0))
        return fig.skin("chest")
    return skin


def _cape_rows(fig: kit.Figure, out: float = 0.0) -> list:
    n = fig.pick(18, 10, 8)
    rows = []
    for s, rs, rf, z, opening in CAPE:
        points = []
        for k in range(n + 1):
            az = opening + (360.0 - 2.0 * opening) * k / n
            y = CAPE_TOP - (CAPE_TOP - _cape_hem(az)) * s
            points.append(_ellipse(rs, rf, y, z, az, out))
        rows.append((s, points))
    return rows


def _cape(fig: kit.Figure) -> None:
    """A short shoulder cape, open at the front: white outside, the team colour inside, fur at the
    hem and down the front edges, a high fur collar and a team gem clasp."""
    skin = _cape_skin(fig)
    rows = _cape_rows(fig)
    fig.grid(rows, "cloak", skin, outward=(0.0, 54.0, 0.0), back_rect="brim")
    hem = [p for p in _cape_rows(fig, 0.35)[-1][1]]
    hem = [p - np.array([0.0, 0.2, 0.0]) for p in hem]
    _fur(fig, hem, 1.0, skin)
    for k in (0, -1):                                                  # fur down the front edges
        edge = [row[1][k] for row in rows[1:]]
        _fur(fig, edge, 0.75, skin, sides=5, upto=1)
    collar = [_ellipse(4.1, 3.8, 60.5, 0.3, az) for az in range(0, 361, 30)]
    _fur(fig, collar, 1.35, ("chest", "neck", 0.7))
    fig.sweep([(0.0, 58.7, 4.6), (0.0, 58.7, 5.0)], (1.0, 1.0), "gold", "chest", sides=8, up=(0, 1, 0), upto=1)
    fig.gem((0.0, 58.7, 5.3), 0.7, "team_gem", "chest", axis=(0, 1, 0), length=1.5)


# --------------------------------------------------------------------------- the coat-dress

# (height, half-width, half-depth, z): the coat skirt from the waist to mid-calf
COAT = ((43.6, 5.0, 3.9, 0.15), (40.5, 7.0, 5.2, 0.0), (37.0, 7.9, 5.9, 0.0), (30.0, 8.9, 6.8, 0.0),
        (22.0, 9.9, 7.7, 0.0), (15.0, 10.8, 8.5, 0.05), (12.6, 11.2, 8.9, 0.1))
COAT_BACK_DROP = 1.4                  # the back of the hem hangs this much lower


def _coat_hem_drop(az: float) -> float:
    return COAT_BACK_DROP * (1.0 - math.cos(math.radians(az))) * 0.5


def _coat(fig: kit.Figure) -> None:
    fig.shell("torso", 42.0, 59.8, "torso", offset=0.25, sides=14)                   # bodice
    _coat_skirt(fig, COAT[:4])
    with fig.no_outline():                    # a crossing leg folds the lower coat: its shell would show
        _coat_skirt(fig, COAT[3:])
    y, rs, rf, z = COAT[-1]
    hem = [_ellipse(rs, rf, y - _coat_hem_drop(az), z, az, 0.25) for az in range(-90, 271, 20)]
    _fur(fig, hem, 1.2, fig.hang_skin())
    _coat_lining(fig)
    for y in (46.2, 48.7, 54.6, 57.0):                                 # gold frog clasps on the bodice panel
        c = fig.torso_point(0, y, 0.45)
        fig.box(c, (0.95, 0.16, 0.14), "gold", "chest" if y > 47.0 else "spine", upto=0)


def _coat_skirt(fig: kit.Figure, rows) -> None:
    """Part of the coat skirt (as fig.skirt, in bands so that only the upper band takes the outline)."""
    n = fig.pick(24, 14, 6)
    y_top, y_hem = COAT[0][0], COAT[-1][0]
    grid = []
    for y, rs, rf, z in rows:
        s = (y_top - y) / (y_top - y_hem)
        points = []
        for k in range(n):
            az = -90.0 + 360.0 * k / n
            a = math.radians(az)
            points.append((rs * math.sin(a), y - _coat_hem_drop(az) * s, z + rf * math.cos(a)))
        grid.append((s, points))
    fig.grid(grid, "skirt", fig.hang_skin(), outward=(0.0, (rows[0][0] + rows[-1][0]) / 2.0, 0.0), closed=True)


def _coat_lining(fig: kit.Figure) -> None:
    """A pale lining just inside the lower coat, facing inward: where a crossing leg in a strafe turns
    the coat's front inside out, it shows the lining instead of the outline shell behind it."""
    if fig.lod > 1:
        return
    n = fig.pick(24, 14, 6)
    y_top, y_hem = COAT[0][0], COAT[-1][0]
    rows = []
    for y, rs, rf, z in COAT[3:]:
        s = (y_top - y) / (y_top - y_hem)
        points = []
        for k in range(n):
            az = -90.0 + 360.0 * k / n
            a = math.radians(az)
            points.append(((rs - 0.2) * math.sin(a), y - _coat_hem_drop(az) * s, z + (rf - 0.2) * math.cos(a)))
        rows.append((s, points))
    start = len(fig.mb.parts)
    with fig.no_outline():
        fig.grid(rows, "coat_in", fig.hang_skin(), outward=(0.0, 25.0, 0.0), closed=True)
    for part in fig.mb.parts[start:]:
        part.tris = [(a, c, b) for a, b, c in part.tris]


def _belt(fig: kit.Figure) -> None:
    """The gold filigree belt, a medallion with a team gem, two strings of prayer beads."""
    fig.shell("torso", 41.8, 45.0, "extra_a", offset=lambda s: 0.85 + 0.9 * s, sides=16)
    c = fig.torso_point(0, 43.4, 1.45)
    fig.sweep([c - (0, 0, 0.1), c + (0, 0, 0.25)], (1.15, 1.15), "gold", "spine", sides=8, up=(0, 1, 0))
    fig.gem(c + (0, 0, 0.35), 0.45, "team_gem", "spine", axis=(0, 1, 0), length=1.4)
    for side, sgn in fig.sides:
        top, tip = np.array(BEADS[0]) * (sgn, 1, 1), np.array(BEADS[1]) * (sgn, 1, 1)
        skin = f"beads_{side}"
        end = tip + (tip - top) / np.linalg.norm(tip - top) * -2.2
        n = fig.pick(11, 6, 3)
        path = [top + (end - top) * i / (n - 1) for i in range(n)]
        radii = [(0.36, 0.36) if i % 2 == 0 else (0.14, 0.14) for i in range(n)] if fig.lod == 0 else (0.28, 0.28)
        fig.sweep(path, radii, "extra_c", skin, sides=fig.pick(5, 4, 3), up=(0, 0, 1), upto=1)
        with fig.no_outline():
            fig.gem((end + tip) / 2.0, 0.5, "ice", skin, axis=tip - top, length=2.2, upto=1)


# (x, radius up-down, front-back, dy, dz): a bishop sleeve, full and hanging low over the forearm,
# gathered into a narrow cuff at the wrist
SLEEVE = ((13.0, 2.2, 2.3, 0.0, 0.0), (17.0, 2.4, 2.5, 0.0, 0.0), (21.0, 2.9, 3.0, -0.5, -0.2),
          (24.6, 3.3, 3.4, -1.2, -0.4), (26.6, 2.6, 2.8, -0.8, -0.3), (27.7, 1.55, 1.7, -0.1, 0.0))


def _sleeves(fig: kit.Figure) -> None:
    """Team sleeves that billow below the forearm and gather into a narrow fur cuff at the wrist."""
    for side, sgn in fig.sides:
        rings = []
        for i, (x, rs, rf, dy, dz) in enumerate(SLEEVE):
            skin = (f"upper_arm_{side}" if x < 17.5 else f"forearm_{side}" if x > 19.5
                    else (f"upper_arm_{side}", f"forearm_{side}", 0.5))
            rings.append(fig.ring((sgn * x, 58.0 + dy, dz), rs + 0.2, rf + 0.2, i / (len(SLEEVE) - 1), skin))
        fig.tube(rings, 12, (sgn, 0, 0), (0, 0, 1), "sleeve", cap_end="lining")
        x, rs, rf, dy, dz = SLEEVE[-1]
        cuff = [np.array([sgn * x, 58.0 + dy + (rs + 0.3) * math.cos(math.radians(a)),
                          dz + (rf + 0.3) * math.sin(math.radians(a))]) for a in range(0, 361, 30)]
        _fur(fig, cuff, 0.55, f"forearm_{side}", sides=5, upto=1)


def _boots(fig: kit.Figure) -> None:
    """Pale blue boots under the coat with a fur top just below its hem."""
    for side, sgn in fig.sides:
        fig.shell(f"leg_{side}", 3.8, 17.0, "leg", sides=(10, 6, 4), cap_lo="foot", cap_hi="leg")
        fig.foot(side, heel=0.5)
        rs, rf, zc = fig.radius(f"leg_{side}", 9.0)
        ring = [np.array([sgn * kit.HIP_X + (rs + 0.45) * math.sin(math.radians(a)), 9.0,
                          zc + (rf + 0.45) * math.cos(math.radians(a))]) for a in range(0, 361, 30)]
        _fur(fig, ring, 0.9, f"shin_{side}", sides=5, upto=1)


def build(fig: kit.Figure) -> None:
    fig.neck()                    # the bodice is her torso and the coat hides her thighs
    fig.head()
    for side, _ in fig.sides:
        fig.shell(f"arm_{side}", 5.4, 16.0, "arm", sides=(8, 6, 4), cap_hi="arm")
        fig.hand(side, cut=GLOVE_CUT)
    _boots(fig)
    _hair(fig)
    _crown(fig)
    _earrings(fig)
    _coat(fig)
    _belt(fig)
    _cape(fig)
    _sleeves(fig)


# --------------------------------------------------------------------------- texture

def _snowflake(u, v, cu, cv, r, aspect=1.0, width=0.22):
    """A six-armed snowflake: three crossing bars with a little V at each end."""
    x, y = (u - cu) / r, (v - cv) / (r * aspect)
    out = np.zeros_like(u)
    for k in range(3):
        a = math.radians(90.0 + 60.0 * k)
        along = x * math.cos(a) + y * math.sin(a)
        across = -x * math.sin(a) + y * math.cos(a)
        out = np.maximum(out, ((np.abs(along) < 1.0) & (np.abs(across) < width * 0.5)).astype(np.float32))
        for sgn in (1.0, -1.0):
            t = sgn * along - 0.62
            out = np.maximum(out, ((t > 0.0) & (t < 0.3) & (np.abs(np.abs(across) - t * 1.2) < width * 0.4))
                             .astype(np.float32))
    return out


IRIS, IRIS_DARK, IRIS_LIGHT = (164, 206, 242), (78, 112, 188), (236, 248, 255)
LASH_LINE, LASH = (62, 76, 132), (232, 238, 252)      # the dark line that edges the eye; her white lashes above it
BROW = (176, 188, 224)


def _paint_face(canvas: P.Canvas) -> None:
    face = P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_STEPS[0], iris=IRIS, eye_shape="gentle",
                  mouth="line", lip=(214, 134, 156), blush=0.3, blush_colour=(250, 190, 210), hairline=3.6)
    P.paint_face(canvas, face)
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    img = canvas.px("face")
    glow = canvas.masks("face")[..., 1]
    for side in (-1.0, 1.0):                                          # the kit's eyes and brows, painted out
        clear = (np.abs(X - side * 2.1) < 1.75) & (Y > -0.95) & (Y < 2.4)
        img[...] = P.mix(img, SKIN, clear)
        glow *= 1.0 - clear
    mouth = (np.abs(X) < 0.6) & (np.abs(Y + 2.45) < 0.14)
    img[...] = P.mix(img, SKIN, mouth)
    for side in (-1.0, 1.0):
        _serene_eye(canvas, X, Y, side)
    x = X / 0.36                                                      # a small soft closed smile
    smile = (np.abs(x) < 1.0) & (np.abs(Y - (-2.44 - 0.09 * (1.0 - x * x))) < 0.045)
    img[...] = P.mix(img, (206, 120, 142), smile)
    mark = (np.abs(X) * 2.4 + np.abs(Y - 1.25)) < 0.3                  # a small ice-blue diamond between the brows
    dot = np.hypot(X, Y - 0.82) < 0.07
    img[...] = P.mix(img, (96, 156, 230), mark | dot)
    canvas.set_glow("face", (mark | dot).astype(np.float32), 0.6)


def _serene_eye(canvas: P.Canvas, X, Y, side: float) -> None:
    """One calm, half-lowered eye on the kit's eye geometry (2.1 in from the middle, 1.14 by 1.02 in):
    a thin upper lid on a gentle high arc edged by a dark lash line with white lashes over it, a large
    highlight, a soft brow arched high above."""
    img = canvas.px("face")
    ex = (X - side * 2.1) / 1.14 * side                               # -1 inner corner .. +1 outer corner
    ey = Y / 1.02
    span = np.clip(1.0 - ex * ex, 0.0, 1.0)
    upper = 0.58 * span ** 0.55 - 0.04 * ex + 0.04
    lower = -0.6 * span ** 0.6 + 0.05 * ex
    inside = (np.abs(ex) < 1.0) & (ey < upper) & (ey > lower)
    ix, iy = ex + 0.04, ey + 0.08
    iris_r = np.hypot(ix / 0.6, iy / 0.86)
    iris = inside & (iris_r < 1.0)
    pupil = iris & (np.abs(np.hypot(ix / 0.27, iy / 0.38) - 0.8) < 0.22)
    glint = inside & (np.hypot((ix * side + 0.22) / 0.24, (iy - 0.2) / 0.26) < 1.0)
    glint2 = inside & (np.hypot((ix * side - 0.26) / 0.11, (iy + 0.4) / 0.11) < 1.0)
    lash_w = 0.1 + 0.08 * np.clip(ex, 0.0, 1.0)
    line = (np.abs(ex) < 1.05) & (ey >= upper - 0.04) & (ey < upper + lash_w)
    wing = (ex > 0.85) & (ex < 1.25) & (np.abs(ey - (upper + 0.02 - 0.25 * (ex - 1.0))) < 0.06)
    lashes = (np.abs(ex) < 1.0) & (ex > -0.4) & (ey >= upper + lash_w) & (ey < upper + lash_w + 0.1) & \
        (((ex * 7.0) % 1.0) < 0.45)
    low = (ex > 0.2) & (ex < 0.95) & (np.abs(ey - lower) < 0.04)
    lid = (np.abs(ex) < 0.75) & (np.abs(ey - (upper + 0.42)) < 0.03)
    bx = (X - side * 2.0) / 1.3 * side
    brow = (np.abs(bx) < 1.0) & (np.abs(Y - (2.2 + 0.3 * (1.0 - bx * bx) - 0.12 * bx)) < 0.07 * (1.2 - 0.5 * bx))
    for mask, colour in ((lid, SKIN_SHADE), (inside, (250, 250, 255)), (inside & (ey > upper - 0.22), (212, 220, 240)),
                         (iris, IRIS), (iris & (iy > 0.2), IRIS_DARK),
                         (iris & (np.hypot(ix / 0.42, (iy + 0.45) / 0.32) < 1.0), IRIS_LIGHT),
                         (iris & (iris_r > 0.86), IRIS_DARK), (pupil, (52, 72, 140)), (glint | glint2, (255, 255, 255)),
                         (line | wing, LASH_LINE), (lashes, LASH), (low, (150, 162, 204)), (brow, BROW)):
        img[...] = P.mix(img, colour, mask)
    canvas.set_glow("face", (iris * 0.35 + (glint | glint2) * 0.4).astype(np.float32))


def _paint_hair(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("hair")
    img = P.steps(v, HAIR_STEPS)
    img = P.mix(img, HAIR_DARK, P.folds(rng, u, v, 3, depth=0.55, wobble=0.3))
    tooth = np.abs(((u * 10) % 1.0) - 0.5) * 2.0
    img = P.mix(img, HAIR_LIGHT, P.band(v, 0.2 + 0.03 * tooth, 0.25 + 0.02 * tooth))
    canvas.put("hair", img, spec=0.12, body=True)
    us, _ = canvas.uv("scalp")
    canvas.put("scalp", P.flat(us, HAIR_STEPS[0]), spec=0.05, body=True)


def _cloth(rng, u, v, count, depth=0.8):
    """White cloth with hard-edged fold shadows."""
    return P.mix(P.flat(u, CLOTH), CLOTH_SHADE, P.folds(rng, u, v, count, depth=depth))


def _team_cloth(rng, u, v, count, depth=0.8):
    """Team-panel cloth before set_team: a light grey with fold shadows (the shading is kept)."""
    return P.mix(P.flat(u, (224, 224, 224)), (170, 170, 176), P.folds(rng, u, v, count, depth=depth))


def _paint_coat(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("skirt")                                         # the coat skirt
    asp = canvas.aspect("skirt")
    shading = P.folds(rng, u, v, 14, depth=0.6)
    img = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH_SHADE, shading)
    front_w = 0.045 + 0.04 * v
    back_w = 0.04 + 0.03 * v
    front = np.abs(u - 0.25) < front_w
    back = np.abs(u - 0.75) < back_w
    panel = (front | back) & (v < 0.86)
    img = P.mix(img, (224, 224, 224), panel)
    img = P.mix(img, (170, 170, 176), panel * shading)
    flakes = np.zeros_like(u)
    for cu in (0.25, 0.75):
        for cv in (0.18, 0.4, 0.62):
            flakes = np.maximum(flakes, _snowflake(u, v, cu, cv, 0.02 + 0.012 * cv, asp))
    img = P.mix(img, CLOTH_LIGHT, flakes)
    edge = ((np.abs(np.abs(u - 0.25) - front_w) < 0.006) | (np.abs(np.abs(u - 0.75) - back_w) < 0.006)) & (v < 0.86)
    hem = P.band(v, 0.86, 0.875) + P.band(v, 0.93, 0.945)
    diamonds = P.band(v, 0.875, 0.93) * ((np.abs(((u * 48) % 1.0) - 0.5) * 2.0 * 0.0275
                                          + np.abs(v - 0.9025)) < 0.02)
    gold = np.clip(edge + hem + diamonds, 0, 1)
    img = P.mix(img, GOLD, gold)
    canvas.put("skirt", img)
    canvas.set_team("skirt", panel * (1.0 - flakes))
    canvas.set_spec("skirt", gold, 0.6)

    u, v = canvas.uv("torso")                                         # the bodice: team panel, gold frogs
    pw = 0.06
    img = P.mix(P.flat(u, CLOTH), CLOTH_SHADE, P.band(np.abs(u - 0.5), 0.3, 0.5))
    panel = np.abs(u - 0.5) < pw
    img = P.mix(img, (224, 224, 224), panel)
    frogs = np.zeros_like(u)
    for cv in (0.17, 0.3, 0.63, 0.77):
        frogs = np.maximum(frogs, (np.abs(v - cv) < 0.018) & (np.abs(u - 0.5) < pw + 0.035))
        frogs = np.maximum(frogs, P.disc(u, v, 0.5 + pw + 0.035, cv, 0.012, 0.03) + P.disc(u, v, 0.5 - pw - 0.035, cv,
                                                                                            0.012, 0.03))
    edge = np.abs(np.abs(u - 0.5) - pw) < 0.008
    gold = np.clip(frogs + edge + P.band(v, 0.0, 0.04), 0, 1)
    img = P.mix(img, GOLD, gold)
    canvas.put("torso", img)
    canvas.set_team("torso", panel * (1.0 - gold))
    canvas.set_spec("torso", gold, 0.6)

    u, v = canvas.uv("extra_a")                                       # gold filigree belt
    img = P.mix(P.flat(u, GOLD), GOLD_SHADE, P.band(v, 0.86, 1.0))
    x = ((u * 16) % 1.0) - 0.5
    lozenge = np.abs(np.abs(x) * 1.2 + np.abs(v - 0.5) * 0.9 - 0.32) < 0.05
    dots = P.disc(np.abs(x), v, 0.5, 0.5, 0.06, 0.12)
    img = P.mix(img, GOLD_SHADE, lozenge + dots)
    img = P.mix(img, (255, 236, 170), P.band(v, 0.08, 0.14) + P.band(v, 0.0, 0.03))
    img = P.mix(img, ICE_DEEP, P.disc(x, v, 0.0, 0.5, 0.07, 0.14))
    canvas.put("extra_a", img, spec=0.7)


def _paint_cape(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("cloak")                                         # outside: white, gold border, a snowflake
    asp = canvas.aspect("cloak")
    img = _cloth(rng, u, v, 9, depth=0.8)
    border = P.band(v, 0.9, 0.94) + P.band(u, 0.025, 0.05) + P.band(u, 0.95, 0.975)
    img = P.mix(img, GOLD, np.clip(border, 0, 1))
    flake = _snowflake(u, v, 0.5, 0.55, 0.11, asp, width=0.16)
    ring = np.abs(np.hypot((u - 0.5), (v - 0.55) * asp) - 0.15) < 0.008
    img = P.mix(img, GOLD, np.maximum(flake, ring))
    canvas.put("cloak", img)
    canvas.set_team("cloak", P.band(v, 0.77, 0.89))                  # a broad team band above the hem
    canvas.set_spec("cloak", np.clip(border + flake + ring, 0, 1), 0.55)

    u, v = canvas.uv("brim")                                          # lining: team colour
    canvas.put("brim", _team_cloth(rng, u, v, 7))
    canvas.set_team("brim", np.ones_like(u))

    u, v = canvas.uv("extra_b")                                       # fur: tufts across the roll
    img = P.mix(P.flat(u, FUR), FUR_SHADE, P.band(np.abs(u - 0.5), 0.32, 0.5))
    img = P.mix(img, FUR_SHADE, P.stripes(v * 3.0 + 0.2 * P.stripes(u, 4), 6, 0.14) * P.band(np.abs(u - 0.5), 0.2, 0.5))
    canvas.put("extra_b", img, spec=0.05)


def _paint_sleeves(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("sleeve")                                        # bell sleeves: team, a gold band
    img = _team_cloth(rng, u, v, 6, depth=0.7)
    img = P.mix(img, (168, 168, 176), P.band(np.abs(u - 0.5), 0.34, 0.5))
    gold = P.band(v, 0.78, 0.81) + P.band(v, 0.86, 0.89)
    flakes = np.zeros_like(u)
    for k in range(6):
        flakes = np.maximum(flakes, _snowflake(u, v, (k + 0.5) / 6, 0.835, 0.03, canvas.aspect("sleeve")))
    canvas.put("sleeve", P.mix(P.mix(img, CLOTH_LIGHT, P.band(v, 0.81, 0.86)), GOLD, gold))
    canvas.px("sleeve")[...] = P.mix(canvas.px("sleeve"), SECOND_SHADE, flakes * P.band(v, 0.81, 0.86))
    canvas.set_team("sleeve", P.band(v, 0.0, 0.78) + P.band(v, 0.89, 1.0))
    canvas.set_spec("sleeve", gold, 0.6)

    u, v = canvas.uv("arm")                                           # the upper sleeve under the cape: team
    canvas.put("arm", _team_cloth(rng, u, v, 3, depth=0.5))
    canvas.set_team("arm", np.ones_like(u))


def _paint_limbs(canvas: P.Canvas) -> None:
    glove.paint(canvas, GLOVES)
    u, v = canvas.uv("leg")                                           # pale blue boots
    img = P.mix(P.flat(u, SECOND), SECOND_SHADE, P.band(np.abs(u - 0.5), 0.34, 0.5))
    img = P.mix(img, GOLD, P.band(v, 0.86, 0.88) + P.band(np.abs(u - 0.5), 0.0, 0.012) * P.band(v, 0.6, 0.86))
    canvas.put("leg", img)
    u, v = canvas.uv("foot")
    img = P.mix(P.flat(u, SECOND), SECOND_SHADE, P.band(np.abs(u - 0.5), 0.36, 0.5))
    img = P.mix(img, GOLD, P.band(v, 0.8, 1.0) * P.band(np.abs(u - 0.5), 0.0, 0.3))
    img = P.mix(img, CLOTH_LIGHT, P.band(np.abs(u - 0.5), 0.44, 0.5))
    canvas.put("foot", img, spec=0.2)

    u, v = canvas.uv("extra_c")                                       # prayer beads: pearls between gold
    n = 11
    k = np.clip(np.round(v * (n - 1)).astype(int), 0, n - 1)
    img = np.where((k % 2 == 0)[..., None], P.flat(u, PEARL), P.flat(u, GOLD))
    img = P.mix(img, (206, 210, 230), P.band(np.abs(u - 0.5), 0.34, 0.5) * (k % 2 == 0))
    canvas.put("extra_c", img, spec=0.6)

    u, v = canvas.uv("headgear")                                      # ice crystals: faceted, lighter to the tips
    img = P.steps(v, [(132, 186, 236), (168, 214, 248), (206, 236, 255), (240, 250, 255)])
    facet = (u * 4.0) % 1.0
    img = P.mix(img, ICE_DEEP, P.band(facet, 0.55, 1.0) * P.band(v, 0.0, 0.8))
    img = P.mix(img, (250, 254, 255), P.band(facet, 0.1, 0.22) * P.band(v, 0.15, 0.95))
    canvas.put("headgear", img, spec=0.7)
    canvas.set_glow("headgear", np.ones_like(u), 0.55)


def paint(canvas: P.Canvas, rng) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    _paint_face(canvas)
    _paint_hair(canvas, rng)
    _paint_coat(canvas, rng)
    _paint_cape(canvas, rng)
    _paint_sleeves(canvas, rng)
    _paint_limbs(canvas)
