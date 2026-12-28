"""Frost Oracle (Lantern Wardens): a serene seer from the far north, cold and regal; her silhouette is a crown of ice
spikes over very long silver-white hair."""

import math

import numpy as np

from .. import quat as Q
from . import glove, kit, paint as P
from .rig import Dangle

NAME = "frost_oracle"
TEAM = "wardens"
FOCUS = "staff"

BUILD = kit.Build(bust=0.95, waist=0.92, hips=0.95, shoulders=1.0, arms=0.95, head=1.02)

# Her palette: the Wardens' white, pale blue and gold; silver-white hair that freezes blue at the ends; ice as the
# glowing accent.
W = P.WARDENS
CLOTH, CLOTH_SHADE, CLOTH_LIGHT = W.cloth, W.cloth_shade, W.cloth_light
SECOND, SECOND_SHADE = W.second, W.second_shade
GOLD, GOLD_SHADE = W.trim, W.trim_shade
SKIN, SKIN_SHADE = (255, 240, 234), (236, 206, 214)
HAIR, HAIR_DARK, HAIR_LIGHT = (236, 243, 255), (172, 188, 234), (255, 255, 255)
HAIR_ENDS = ((204, 226, 252), (156, 204, 248))
FUR, FUR_SHADE = (252, 253, 255), (206, 214, 240)
ICE, ICE_DEEP, ICE_LIGHT = (184, 230, 255), (112, 172, 236), (244, 252, 255)
PEARL = (246, 246, 252)

SWATCHES = {
    "gold": P.Swatch(GOLD, spec=0.7),
    "team": P.Swatch((0, 0, 0), team=True),
    "team_gem": P.Swatch((0, 0, 0), illum=0.8, team=True),
    "ice": P.Swatch(ICE, spec=0.6, illum=0.7),
    "lining": (150, 172, 218),
    "fur_shade": FUR_SHADE,
}
# Pale blue suede gloves; the sleeves' fur ring is their cuff's trim. A gold plate with an ice stone.
GLOVES = glove.Look((198, 218, 244), SECOND_SHADE, CLOTH_LIGHT, trim=GOLD, plate=GOLD, gem=ICE, seam=SECOND_SHADE)
GLOVE_CUT = glove.Cut(top=26.9, flare=0.3)

# Her own joints: the long hair down her back (a chain of two on the chest, so it lies along her back when she leans;
# below the hips it hangs with the coat), the two side locks, the earrings, the back of the cape, and the two strings
# of prayer beads.
BEADS = ((4.1, 42.4, 3.9), (6.9, 31.0, 7.4))  # left string: top on the belt, tip of the crystal
JOINTS = [
    ("hair_1", "chest", (0.0, 63.0, -6.4), Dangle(stiffness=80.0, damping=8.0, hang=0.35, limit=25.0, radius=1.0)),
    ("hair_2", "hair_1", (0.0, 50.0, -10.0), Dangle(tip=(0.0, 38.0, -10.1), stiffness=45.0, damping=6.0, hang=0.5,
                                                    limit=35.0, radius=1.0)),
    ("lock_l", "head", (5.7, 63.4, 2.2), Dangle(tip=(5.3, 46.5, 5.4), stiffness=55.0, damping=6.0, hang=0.85,
                                                limit=35.0)),
    ("lock_r", "head", (-5.7, 63.4, 2.2), Dangle(tip=(-5.3, 46.5, 5.4), stiffness=55.0, damping=6.0, hang=0.85,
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


def _unit(v) -> np.ndarray:
    v = np.asarray(v, np.float64)
    return v / np.linalg.norm(v)


def _ellipse(rs: float, rf: float, y: float, z: float, az: float) -> np.ndarray:
    a = math.radians(az)
    return np.array([rs * math.sin(a), y, z + rf * math.cos(a)])


def _halves(fig: kit.Figure, rows, rect: str, skin, outward, back_rect: str | None = None) -> None:
    """A sheet as two grids that meet in its middle column, each with the whole rect: the picture is drawn at twice the
    size and mirrored about the seam (u = 1). rows as Figure.grid's."""
    middle = len(rows[0][1]) // 2
    for half in ([(v, p[:middle + 1]) for v, p in rows], [(v, p[middle:][::-1]) for v, p in rows]):
        fig.grid(half, rect, skin, outward=outward, back_rect=back_rect, rim=False)


# Across a fur trim: (along the axis, off the cloth) in shares of its size; the first and the last row end in tufts.
FUR_ROWS = ((1.05, 0.10), (0.55, 0.80), (-0.40, 0.95), (-1.45, 0.45))


def _fur(fig: kit.Figure, path, size: float, skin, centre, axis=(0.0, 1.0, 0.0), closed: bool = True,
         upto: int = 2) -> None:
    """Fur along a path round `centre`: a soft roll that ends in pointed tufts above and below (against `axis`), one
    to every two points."""
    axis, centre = _unit(axis), np.asarray(centre, np.float64)
    rows = []
    for i, (along, off) in enumerate(FUR_ROWS):
        points = []
        for k, p in enumerate(path):
            out = np.asarray(p, np.float64) - centre
            out = _unit(out - axis * (out @ axis))
            tuft = (0.85 + 0.35 * abs(math.sin(2.39 * k + i))) if k % 2 == 0 else 0.45
            reach = along * (tuft if i in (0, len(FUR_ROWS) - 1) else 1.0)
            points.append(p + axis * reach * size + out * off * size)
        rows.append((i / (len(FUR_ROWS) - 1), points))
    fig.grid(rows, "extra_b", skin, outward=centre, closed=closed, smooth_angle=70.0, upto=upto)


# ---- hair ----

S = kit.Strand
CROWN = 72.5
# Parted in the middle, swept out over the brows and down the temples in three layers; two loose strands fall into her
# forehead. Mirrored but for the loose ones.
BANGS = [S(3, 68.1, sweep=17, width=2.3, thick=0.8, lift=0.85, flick=0.05, root=CROWN, base=0.35, sides=4, upto=2),
         S(8, 68.2, sweep=36, width=2.5, thick=0.75, lift=1.0, root=CROWN, base=0.35, sides=4, upto=2),
         S(20, 66.6, sweep=44, width=2.5, thick=0.75, lift=0.9, root=CROWN, base=0.35, sides=4, upto=2),
         S(36, 64.2, sweep=36, width=2.5, thick=0.85, lift=0.85, flick=0.15, root=CROWN, base=0.4, sides=4),
         S(52, 62.2, sweep=27, width=2.4, thick=1.0, lift=0.8, flick=0.4, root=CROWN, base=0.45)]
LOOSE = [S(-3, 66.6, sweep=8, width=1.0, thick=0.5, lift=1.0, flick=0.1, root=CROWN, base=0.4, sides=4, upto=0),
         S(5, 67.4, sweep=-13, width=0.9, thick=0.5, lift=1.15, flick=0.1, root=CROWN, base=0.4, sides=4, upto=0)]
# Layers over the long hair at the sides and the back of the head, flicking out over the fur collar.
LAYERS = [S(az, tip, sweep=sw, width=3.2, thick=1.1, lift=1.15, flick=fl, root=CROWN, base=0.45, sides=4,
            upto=1 if k % 2 else 0)
          for k, (az, tip, sw, fl) in enumerate((
              (84, 61.0, 6, 1.8), (104, 58.6, 8, 2.6), (126, 61.4, 6, 2.0), (150, 60.2, 6, 2.2),
              (210, 60.2, -6, 2.2), (234, 61.4, -6, 2.0), (256, 58.6, -8, 2.6), (276, 61.0, -6, 1.8)))]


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


# The long hair below the head: (height, half-width, z of its middle).
BACK_SHEET = ((61.0, 5.4, -7.2), (55.0, 7.0, -9.6), (47.0, 7.9, -11.0), (39.0, 8.2, -11.2), (31.0, 8.4, -11.0),
              (24.0, 8.6, -10.8))
# Its locks: (position across the back -1..1, height of the tip, width, sideways bow, how far it lies on top).
BACK_LOCKS = ((0.0, 17.0, 6.6, 0.0, 0.0), (-0.55, 19.6, 5.6, -0.4, 0.15), (0.55, 18.4, 5.6, 0.4, 0.15),
              (-1.0, 23.4, 4.8, -0.9, -0.2), (1.0, 22.2, 4.8, 0.9, -0.2), (-0.3, 24.0, 3.2, 0.9, 0.75),
              (0.28, 26.0, 3.2, -0.8, 0.75), (-0.8, 31.0, 2.8, -1.6, 0.6), (0.8, 33.4, 2.8, 1.6, 0.6))


def _back_hair(fig: kit.Figure) -> None:
    """The long hair falls free to her calves: broad locks that run out in points at different heights, thinner ones
    crossing them."""
    skin = _back_skin(fig)
    for k, (s, tip, width, bow, top) in enumerate(BACK_LOCKS):
        az = 180.0 - 66.0 * s
        path = [fig.head_point(az * 0.98 + 180.0 * 0.02, 72.2, 0.5), fig.head_point(az, 68.6, 0.9 + top),
                fig.head_point(az, 65.0, 1.1 + top)]
        for i, (y, hw, z) in enumerate(BACK_SHEET):
            if y < tip + 4.0:
                break
            wave = bow * math.sin(1.15 * i + 0.5)
            path.append(np.array([hw * s + wave, y, z + 1.3 * s * s - top]))
        path.append(np.array([9.0 * s + bow * 1.3, tip, -11.2 + s * s - top]))
        fig.lock(path, width, 1.5, skin, sides=5 if k < 5 else 4, root=0.5, up=(0, 0, -1), v=(0.05, 0.97),
                 upto=2 if k < 3 else 1 if k < 5 else 0)


def _bow(fig: kit.Figure) -> None:
    """A team-colour bow at the back of her head with a gold snowflake on its knot and two long tails on the hair."""
    skin = _back_skin(fig)
    knot = fig.head_point(180, 69.6, 2.1)
    for sgn in (1.0, -1.0):
        loop = [knot, knot + (sgn * 1.9, 1.5, -0.5), knot + (sgn * 3.9, 1.0, 0.2), knot + (sgn * 3.6, -0.7, 0.4),
                knot + (sgn * 1.7, -0.5, -0.3), knot]
        fig.sweep(loop, [(w, 0.16) for w in (0.35, 0.85, 1.0, 0.95, 0.7, 0.3)], "team", "head", sides=4,
                  up=(0, 0, -1), upto=1)
        tail = [knot + (sgn * 0.3, -0.3, -0.2), knot + (sgn * 1.7, -5.0, -1.1), knot + (sgn * 1.3, -11.0, -4.2),
                knot + (sgn * 2.4, -17.5, -5.6)]
        fig.lock(tail, 1.9, 0.3, skin, rect="team", sides=4, up=(0, 0, -1), root=0.6, v=(0.5, 0.5), upto=1)
    fig.ball(knot + (0, 0, -0.4), 0.55, "gold", "head", sides=6, upto=1)
    for k in range(6):
        a = math.radians(60.0 * k)
        at = np.array([math.sin(a), math.cos(a), 0.0])
        fig.gem(knot + at * 1.05 + (0, 0, -0.7), 0.26, "gold", "head", axis=at, length=2.6, upto=0)
    fig.gem(knot + (0, 0, -0.95), 0.42, "team_gem", "head", length=1.3, upto=0)


def _lock_skin(fig: kit.Figure, side: str):
    """A side lock: the head above the jaw, its swinging joint below."""
    chain = fig.chain_skin("head", f"lock_{side}")
    return lambda p: fig.skin("head") if p[1] > 63.4 else chain(p)


LOCK_PATH = ((6.0, 61.6, 2.9), (6.2, 57.8, 4.6), (5.7, 53.0, 5.9), (5.6, 48.4, 6.2), (4.7, 43.6, 6.0))
LOCK_RINGS = ((0, 1.28, 0.75), (2, 0.98, 0.62))  # gold rings round these points of the path: (point, half sizes)


def _side_locks(fig: kit.Figure) -> None:
    """A long lock before each ear down to the waist, tied with two gold rings, a thinner one beside it."""
    for side, sgn in fig.sides:
        skin = _lock_skin(fig, side)
        low = [np.array([sgn * x, y, z]) for x, y, z in LOCK_PATH]
        path = [fig.head_point(sgn * 72, 71.6, 0.5), fig.head_point(sgn * 77, 68.4, 1.1),
                fig.head_point(sgn * 74, 65.0, 1.35)] + low
        fig.lock(path, 3.0, 1.5, skin, sides=5, up=(sgn * 0.4, 0, 1), root=0.5, v=(0.05, 0.96))
        thin = [p + (sgn * (0.5 + 0.35 * i), 0.0, -0.35) for i, p in enumerate(low[:4])]
        thin[3] = thin[3] + (sgn * 0.8, 2.4, 0.0)
        fig.lock([path[1] + (sgn * 0.3, 0, 0), path[2] + (sgn * 0.5, 0, -0.3), *thin], 1.6, 0.8, skin, sides=4,
                 up=(sgn * 0.4, 0, 1), root=0.5, v=(0.2, 0.9), upto=0)
        for i, across, deep in LOCK_RINGS:
            axis = _unit(low[i + 1] - (low[i - 1] if i else path[2]))
            for shift, grow in ((0.0, 1.0), (0.62, 0.9)):
                c = low[i] + axis * shift
                fig.sweep([c - axis * 0.2, c + axis * 0.2], (across * grow + 0.12, deep * grow + 0.12), "gold", skin,
                          sides=6, up=(sgn * 0.4, 0, 1), upto=1 if shift == 0.0 else 0)


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.5, hairline=71.2, temple=54.0, ear=74.0, nape=63.2, v=(0.03, 0.6))
    for k in range(8):  # short strands fan out from the crown over the roots of the others
        az = 45.0 * k + 22.0
        a = math.radians(az)
        path = [(0.0, 73.4, -0.35), fig.head_point(az, 72.25, 1.0), fig.head_point(az, 70.7, 1.3)]
        fig.lock(path, 2.4, 0.7, "head", sides=4, up=(math.sin(a), 0.6, math.cos(a)), root=0.4, v=(0.03, 0.3), upto=0)
    fig.strands(BANGS, mirror=True)
    fig.strands(LOOSE)
    fig.strands(LAYERS)
    _side_locks(fig)
    _back_hair(fig)
    _bow(fig)


# ---- the crown ----

def _band_point(fig: kit.Figure, az: float, up: float = 0.0, out: float = 1.55) -> np.ndarray:
    """A point on the circlet: it dips to a point over the forehead and climbs to the back."""
    front = max(0.0, 1.0 - abs((az + 180.0) % 360.0 - 180.0) / 38.0)
    return fig.head_point(az, 71.6 - 0.6 * front, out + 0.6 * front) + np.array([0.0, up, 0.0])


# (azimuth, length, lean, width): the crystals that fan up from the circlet, the small ones before the large.
CRYSTALS = ((0, 13.2, 0, 1.15), (-17, 10.4, -14, 0.95), (17, 10.4, 14, 0.95), (-36, 8.0, -28, 0.85),
            (36, 8.0, 28, 0.85), (-56, 5.4, -42, 0.7), (56, 5.4, 42, 0.7), (-9, 5.6, -9, 0.6), (9, 5.0, 11, 0.6),
            (-27, 4.8, -24, 0.55), (27, 5.2, 21, 0.55), (-46, 3.8, -38, 0.5), (46, 3.4, 38, 0.5))


def _crystal(fig: kit.Figure, base, direction, length: float, width: float, upto: int) -> None:
    """One crystal of the crown: a six-sided column with a long point."""
    d = _unit(direction)
    w = width * fig.pick(1.0, 1.1, 1.3)
    shape = ((-0.5 / length, 0.62), (0.2, 1.0), (0.66, 0.7), (1.0, 0.0)) if fig.lod < 2 else \
        ((-0.5 / length, 0.7), (0.4, 1.0), (1.0, 0.0))
    fig.sweep([base + d * length * t for t, _ in shape], [(w * r, 0.75 * w * r) for _, r in shape], "headgear", "head",
              sides=5, up=(0, 0, 1), smooth_angle=10.0, upto=upto)


def _crown(fig: kit.Figure) -> None:
    """A gold circlet with a pearl edge, an ice stone on the forehead and the fan of crystals."""
    ring = [_band_point(fig, az) for az in range(0, 361, 30)]
    fig.sweep(ring, (0.34, 0.3), "gold", "head", sides=fig.pick(5, 4, 3), up=(0, 1, 0), cap_start=False, cap_end=False)
    rim = [_band_point(fig, az, 0.62, 1.42) for az in range(0, 361, 30)]
    fig.sweep(rim, (0.32, 0.2), "team", "head", sides=4, up=(0, 1, 0), cap_start=False, cap_end=False, upto=1)
    for k, (az, length, lean, width) in enumerate(CRYSTALS):
        turn = math.radians(lean)
        near = k >= 7
        base = _band_point(fig, az, 0.5, 1.75 if near else 1.35)
        _crystal(fig, base, (math.sin(turn), math.cos(turn), 0.1 if near else -0.12), length, width,
                 0 if near else 1 if k > 4 else 2)
    for sgn in (1.0, -1.0):
        for az, lean, length, width, upto in ((148, 0.6, 9.4, 0.95, 2), (120, 0.75, 6.0, 0.7, 1),
                                              (168, 0.25, 6.4, 0.7, 0)):
            _crystal(fig, _band_point(fig, sgn * az, 0.5, 1.3), (sgn * lean, 1.0, -0.3), length, width, upto)
    drop = _band_point(fig, 0, -0.45, 1.75)
    fig.gem(drop, 0.62, "team_gem", "head", axis=(0, 1, 0), length=1.9)
    for sgn in (1.0, -1.0):  # gold scrolls that hold the stone
        path = [_band_point(fig, sgn * 27, -0.1, 1.65), _band_point(fig, sgn * 15, -0.75, 1.7),
                drop + (sgn * 0.45, -0.2, 0)]
        fig.sweep(path, [0.05, 0.17, 0.12], "gold", "head", sides=4, up=(0, 0, 1), upto=0)


def _earrings(fig: kit.Figure) -> None:
    for side, sgn in fig.sides:
        top = fig.pos(f"ear_{side}")
        skin = fig.chain_skin("head", f"ear_{side}")
        fig.ball(top + (0, 0.2, 0), 0.32, "gold", "head", sides=5, upto=0)
        fig.sweep([top, top + (0, -1.4, 0.0), top + (sgn * 0.1, -4.4, 0.1)], [0.0, 0.42, 0.0], "ice", skin, sides=4,
                  upto=1, smooth_angle=10.0)


# ---- cape, coat and dress ----

# (s down the cape, half-width, half-depth, z of the centre, half-angle of the opening at the front)
CAPE = ((0.0, 3.4, 3.1, 0.2, 24.0), (0.07, 6.6, 4.3, 0.1, 24.0), (0.17, 9.7, 5.2, 0.0, 26.0),
        (0.34, 11.4, 6.0, -0.1, 31.0), (0.66, 12.7, 6.9, -0.2, 39.0), (1.0, 13.6, 7.6, -0.3, 47.0))
CAPE_TOP = 60.6
CAPE_HEM = (50.6, 46.4)  # height of the hem at the front and at the back


def _cape_hem(az: float) -> float:
    front, back = CAPE_HEM
    return back + (front - back) * (1.0 + math.cos(math.radians(az))) / 2.0


def _cape_skin(fig: kit.Figure):
    """The chest; the back below the shoulder blades swings on the cape joint."""
    def skin(p):
        x, y, z = float(p[0]), float(p[1]), float(p[2])
        if z < -2.0 and y < 54.0:
            return fig.skin("cape", "chest", min(1.0, (54.0 - y) / 9.0))
        if abs(x) > 7.0:
            side = "l" if x > 0 else "r"
            return fig.skin("chest", f"clavicle_{side}", 1.0 - min(0.55, (abs(x) - 7.0) / 6.0))
        return fig.skin("chest")
    return skin


def _cape(fig: kit.Figure) -> None:
    """A shoulder cape of white wool, embroidered in gold over a team-colour border, with a fur collar and hem, held by
    a gold snowflake."""
    skin = _cape_skin(fig)
    n = fig.pick(18, 12, 8)
    rows = []
    for s, rs, rf, z, opening in CAPE:
        azimuths = [opening + (360.0 - 2.0 * opening) * k / n for k in range(n + 1)]
        rows.append((s, [_ellipse(rs, rf, CAPE_TOP - (CAPE_TOP - _cape_hem(az)) * s, z, az) for az in azimuths]))
    _halves(fig, rows, "cloak", skin, (0.0, 54.0, 0.0), back_rect="team")
    _, rs, rf, z, opening = CAPE[-1]
    hem = [_ellipse(rs, rf, _cape_hem(az), z, az)
           for az in np.linspace(opening - 2.0, 362.0 - opening, fig.pick(41, 25, 13))]
    _fur(fig, hem, 0.95, skin, (0.0, 45.0, 0.0), closed=False)
    for k in (0, -1):  # gold braid down the front edges
        edge = [p[k] + _unit(p[k] * (1.0, 0.0, 1.0)) * 0.1 for _, p in rows[1:]]
        fig.sweep(edge, (0.38, 0.16), "gold", skin, sides=4, up=(0, 0, 1), upto=1)
    collar = [_ellipse(4.0, 3.7, 60.0 + 0.9 * (1.0 - math.cos(math.radians(az))) / 2.0, 0.2, az)
              for az in np.arange(0.0, 360.0, 360.0 / fig.pick(26, 16, 8))]
    _fur(fig, collar, 1.35, ("chest", "neck", 0.7), (0.0, 60.0, 0.2))
    with fig.no_outline():  # the fur inside, up to her neck
        fig.disc((0.0, 60.0, 0.2), 1.3, 4.3, "fur_shade", ("chest", "neck", 0.5), droop=-1.2, sides=8, upto=1,
                 wave=lambda az: 0.45 * (1.0 - math.cos(math.radians(az))))
    clasp = np.array([0.0, 57.6, 5.3])
    for sgn in (1.0, -1.0):
        edge = rows[1][1][0 if sgn > 0.0 else -1]
        fig.sweep([edge, (edge + clasp) / 2 + (0, -0.4, 0.3), clasp], 0.17, "gold", "chest", sides=4, upto=1)
    for k in range(6):
        a = math.radians(60.0 * k)
        at = np.array([math.sin(a), math.cos(a), 0.0])
        fig.gem(clasp + at * 0.95 + (0, 0, 0.15), 0.3, "gold", "chest", axis=at, length=2.7, upto=0)
    fig.gem(clasp + (0.0, 0.0, 0.4), 0.62, "team_gem", "chest", axis=(0, 1, 0), length=1.3)


# (height, half-width, half-depth, z, half-angle of the opening at the front): the coat from the waist to the calves
COAT = ((43.6, 5.0, 3.9, 0.15, 7.0), (40.4, 7.1, 5.4, 0.0, 11.0), (35.5, 8.8, 6.7, 0.0, 16.0),
        (27.0, 10.5, 8.2, 0.0, 21.0), (18.0, 12.0, 9.5, 0.0, 25.0), (13.0, 12.8, 10.2, 0.1, 27.0))
COAT_BACK_DROP = 2.0  # the back of the hem hangs this much lower
# (height, half-width, half-depth, z): the pleated dress under it
DRESS = ((41.0, 5.6, 4.2, 0.1), (35.5, 8.0, 5.9, 0.0), (26.0, 9.6, 7.3, 0.0), (15.0, 11.0, 8.7, 0.0),
         (5.6, 12.0, 9.7, 0.0))
DRESS_PLEATS = 12


def _hang(fig: kit.Figure):
    """fig.hang_skin, but the lower middle front and back blend between the two feet as the hem does."""
    hang = fig.hang_skin()
    top, feet, blend = 36.5, 9.5, 5.0  # the kit's hanging band (models.HANG_TOP, HANG_FEET)

    def skin(p):
        x, y = float(p[0]), float(p[1])
        if (top - y) / (top - feet) < 0.55 or abs(x) >= blend:
            return hang(p)
        return fig.skin("foot_l", "foot_r", float(np.clip(0.5 + x / (2.0 * blend), 0.0, 1.0)))
    return skin


def _coat(fig: kit.Figure) -> None:
    """A long white coat, open from the waist, its front edges braided in gold and its hem furred."""
    skin = _hang(fig)
    n = fig.pick(20, 14, 8)
    y_top, y_hem = COAT[0][0], COAT[-1][0]
    rows = []
    for y, rs, rf, z, opening in COAT:
        s = (y_top - y) / (y_top - y_hem)
        azimuths = [opening + (360.0 - 2.0 * opening) * k / n for k in range(n + 1)]
        rows.append((s, [_ellipse(rs, rf, y - COAT_BACK_DROP * s * (1.0 - math.cos(math.radians(az))) / 2.0, z, az)
                         for az in azimuths]))
    _halves(fig, rows, "skirt", skin, (0.0, 28.0, 0.0), back_rect="lining")
    y, rs, rf, z, opening = COAT[-1]
    hem = [_ellipse(rs, rf, y - COAT_BACK_DROP * (1.0 - math.cos(math.radians(az))) / 2.0, z, az)
           for az in np.linspace(opening - 2.0, 362.0 - opening, fig.pick(45, 27, 13))]
    _fur(fig, hem, 1.05, skin, (0.0, 13.0, 0.0), closed=False)
    for k in (0, -1):
        edge = [p[k] + _unit(p[k] * (1.0, 0.0, 1.0)) * 0.1 for _, p in rows]
        fig.sweep(edge, (0.4, 0.16), "gold", skin, sides=4, up=(0, 0, 1), upto=1)


def _dress(fig: kit.Figure) -> None:
    """The dress in the team colour: the bodice, then narrow pleats down to a white border."""
    fig.shell("torso", 42.0, 59.8, "torso", offset=0.25, sides=14)
    n = fig.pick(2 * DRESS_PLEATS, 20, 10)
    y_top, y_hem = DRESS[0][0], DRESS[-1][0]
    rows = []
    for y, rs, rf, z in DRESS:
        s = (y_top - y) / (y_top - y_hem)
        points = []
        for k in range(n + 1):
            pleat = 1.0 + (0.03 if k % 2 else -0.03) * min(1.0, 3.0 * s)
            points.append(_ellipse(rs * pleat, rf * pleat, y, z, -180.0 + 360.0 * k / n))
        rows.append((s, points))
    skin = _hang(fig)
    _halves(fig, rows, "brim", skin, (0.0, 25.0, 0.0))
    with fig.no_outline():
        fig.grid([(v, p[::-1]) for v, p in rows[2:]], "lining", skin, upto=1)  # its inside: crossing legs fold it
        fig.disc((0.0, y_hem + 0.6, 0.0), 0.05, 9.2, "lining", skin, normal=(0, -1, 0), squash=11.4 / 9.2)
    for y in (46.4, 49.2, 54.4):  # gold frog clasps: two loops and a knot
        c = fig.torso_point(0, y, 0.55)
        joint = "chest" if y > 47.0 else "spine"
        fig.ball(c, 0.3, "gold", joint, sides=5, upto=0)
        for sgn in (1.0, -1.0):
            path = [c, c + (sgn * 0.8, 0.28, 0.0), c + (sgn * 1.55, 0.0, -0.12), c + (sgn * 0.8, -0.28, 0.0), c]
            fig.sweep(path, 0.12, "gold", joint, sides=3, up=(0, 0, 1), upto=0)


def _belt(fig: kit.Figure) -> None:
    """The gold filigree belt, a medallion with a team gem, two strings of prayer beads."""
    fig.shell("torso", 41.6, 45.0, "extra_a", offset=lambda s: 0.9 + 0.95 * s, sides=16)
    c = fig.torso_point(0, 43.4, 1.55)
    fig.sweep([c - (0, 0, 0.1), c + (0, 0, 0.25)], 1.25, "gold", "spine", sides=8, up=(0, 1, 0))
    fig.gem(c + (0, 0, 0.35), 0.55, "team_gem", "spine", axis=(0, 1, 0), length=1.4)
    for sgn in (1.0, -1.0):  # small ice stones beside it
        fig.gem(fig.torso_point(sgn * 32, 43.4, 1.6), 0.36, "ice", "spine", axis=(0, 1, 0), length=1.5, upto=0)
    for side, sgn in fig.sides:
        top, tip = np.array(BEADS[0]) * (sgn, 1, 1), np.array(BEADS[1]) * (sgn, 1, 1)
        skin = f"beads_{side}"
        end = tip + (tip - top) / np.linalg.norm(tip - top) * -2.2
        n = fig.pick(11, 6, 3)
        path = [top + (end - top) * i / (n - 1) for i in range(n)]
        radii = [(0.38, 0.38) if i % 2 == 0 else (0.13, 0.13) for i in range(n)] if fig.lod == 0 else (0.28, 0.28)
        fig.sweep(path, radii, "extra_c", skin, sides=fig.pick(4, 4, 3), up=(0, 0, 1), upto=1)
        fig.gem((end + tip) / 2.0, 0.5, "ice", skin, axis=tip - top, length=2.2, upto=1)


# (x, radius up-down, front-back, dy, dz): a bishop sleeve, full and hanging low over the forearm, gathered into a
# narrow cuff at the wrist
SLEEVE = ((13.0, 2.2, 2.3, 0.0, 0.0), (17.0, 2.4, 2.5, 0.0, 0.0), (21.0, 2.9, 3.0, -0.5, -0.2),
          (24.6, 3.4, 3.5, -1.3, -0.4), (26.6, 2.6, 2.8, -0.8, -0.3), (27.7, 1.55, 1.7, -0.1, 0.0))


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
        turns = [2.0 * math.pi * k / fig.pick(14, 8, 4) for k in range(fig.pick(14, 8, 4))]
        cuff = [np.array([sgn * (x - 0.1), 58.0 + dy + rs * math.cos(a), dz + rf * math.sin(a)]) for a in turns]
        _fur(fig, cuff, 0.62, f"forearm_{side}", (sgn * x, 58.0 + dy, dz), axis=(-sgn, 0, 0), upto=1)


def _boots(fig: kit.Figure) -> None:
    """Pale blue boots with a gold toe and a fur top."""
    for side, sgn in fig.sides:
        fig.shell(f"leg_{side}", 3.6, 14.0, "leg", offset=0.3, sides=(10, 6, 4))
        fig.foot(side, size=0.9, sole=None)
        rs, rf, zc = fig.radius(f"leg_{side}", 7.4)
        turns = [2.0 * math.pi * k / fig.pick(10, 8, 4) for k in range(fig.pick(10, 8, 4))]
        centre = np.array([sgn * kit.HIP_X, 7.4, zc])
        ring = [centre + ((rs + 0.4) * math.sin(a), 0.0, (rf + 0.4) * math.cos(a)) for a in turns]
        _fur(fig, ring, 0.8, f"shin_{side}", centre, upto=1)


def build(fig: kit.Figure) -> None:
    fig.neck()  # the bodice is her torso and the dress hides her legs
    fig.head()
    for side, _ in fig.sides:
        fig.shell(f"arm_{side}", 9.0, 16.0, "arm", offset=-0.3, sides=(8, 6, 4), cap_hi="arm")
        fig.hand(side, cut=GLOVE_CUT)
    _boots(fig)
    _hair(fig)
    _crown(fig)
    _earrings(fig)
    _dress(fig)
    _coat(fig)
    _belt(fig)
    _cape(fig)
    _sleeves(fig)


# ---- painting ----

def _fill(distance, soft: float = 0.07):
    """Coverage of a shape from its signed distance (negative inside), its edge `soft` wide."""
    return P.edge(-distance, 0.0, soft)


def _snowflake(x, y, cx: float, cy: float, r: float, width: float = 0.09):
    """Signed distance of a six-armed snowflake: each arm a line with two pairs of barbs and a diamond at its end."""
    dx, dy = (x - cx) / r, (y - cy) / r
    d = np.full(np.shape(x), 1e9)
    for k in range(6):
        a = math.radians(60.0 * k)
        along, across = dx * math.sin(a) + dy * math.cos(a), np.abs(dx * math.cos(a) - dy * math.sin(a))
        arm = np.hypot(along - np.clip(along, 0.0, 0.9), across) - width * 0.6
        for at, reach in ((0.36, 0.2), (0.62, 0.28)):
            t = np.clip(((along - at) + across) / 2.0, 0.0, reach)
            arm = np.minimum(arm, np.hypot(along - at - t, across - t) - width * 0.45)
        d = np.minimum(d, np.minimum(arm, np.abs(along - 0.95) * 0.7 + across * 1.2 - width * 0.9))
    return d * r


def _flakes(x, y, places, soft: float = 0.07) -> np.ndarray:
    out = np.zeros_like(x)
    for cx, cy, r in places:
        out = np.maximum(out, _fill(_snowflake(x, y, cx, cy, r), soft))
    return out


def _scroll(x, y, cx: float, cy: float, r: float, turn: float):
    """Signed distance of a curl: a line that winds in, open toward `turn` degrees."""
    a = np.arctan2(y - cy, x - cx) - math.radians(turn)
    t = (a / (2.0 * math.pi)) % 1.0
    radius = np.hypot(x - cx, y - cy)
    return np.minimum(np.abs(radius - r * (1.0 - 0.55 * t)), np.abs(radius - r * 0.45 * (1.0 - t))) - 0.09


def _embroider(canvas: P.Canvas, name: str, img, gold, team, glint: float = 0.55) -> None:
    """Paints a rect of cloth with its gold thread and its panels of team colour."""
    canvas.put(name, img)
    canvas.set_team(name, team * (1.0 - gold))
    canvas.px(name)[...] = P.mix(canvas.px(name), GOLD, gold)
    canvas.masks(name)[..., 2] *= 1.0 - gold
    canvas.set_spec(name, gold, glint)


EYE_SIZE, LASH = 1.04, (52, 64, 136)
# Her lowered upper lid, drawn over the kit's round one: (across the eye, height, width of the lash there) from the
# inner corner out to the end of the wing, in half eye widths, half eye heights and inches.
LID = ((-1.06, -0.12, 0.03), (-0.92, 0.26, 0.09), (-0.62, 0.52, 0.13), (-0.15, 0.62, 0.17), (0.35, 0.56, 0.20),
       (0.78, 0.34, 0.23), (1.04, 0.08, 0.19), (1.34, 0.08, 0.10), (1.58, 0.26, 0.01))


def _lower_lids(canvas: P.Canvas, x, y) -> None:
    """Half closes her eyes: skin over the upper part, a long lash line that sinks to the outer corner, a pale line of
    white lashes over it and the fold of the lid."""
    img, glow = canvas.px("face"), canvas.masks("face")[..., 1]
    ex, ey = (np.abs(x) - 2.12) / (1.2 * EYE_SIZE), y / (1.16 * EYE_SIZE)
    lid = np.interp(ex, [p[0] for p in LID], [p[1] for p in LID])
    over = _fill(np.maximum(np.maximum(lid - ey, ey - 1.5), np.abs(ex - 0.2) - 1.55), 0.02)
    img[...] = P.mix(img, SKIN, over)
    shadow = _fill(np.maximum(ey - lid - 0.34, 2.0 * np.abs(ex - 0.12) - 2.1), 0.12)  # cool, on the lid
    img[...] = P.mix(img, (214, 210, 238), over * shadow)
    glow *= 1.0 - over
    points = [(p[0] * 1.2 * EYE_SIZE, p[1] * 1.16 * EYE_SIZE) for p in LID]
    at = np.abs(x) - 2.12
    img[...] = P.mix(img, (250, 251, 255), P.stroke(at, y - 0.13, points[1:-1], [0.0, 0.1, 0.12, 0.13, 0.13, 0.1, 0.0]))
    img[...] = P.mix(img, LASH, P.stroke(at, y, points, [p[2] for p in LID]))
    img[...] = P.mix(img, SKIN_SHADE, P.stroke(at, y - 0.46, points[2:6], [0.02, 0.06, 0.06, 0.0]))


def _paint_face(canvas: P.Canvas) -> None:
    """Calm, pale eyes, half closed; a small ice-blue diamond between the brows."""
    face = P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=(134, 192, 246), iris_dark=(62, 88, 186),
                  iris_light=(232, 250, 255), eye_shape="gentle", eye_size=EYE_SIZE, lash=LASH, brow="soft",
                  brow_colour=(158, 172, 218), mouth="smile", lip=(214, 124, 148), blush=0.4,
                  blush_colour=(252, 184, 204), hairline=3.9)
    P.paint_face(canvas, face)
    u, v = canvas.uv("face")
    x, y = (u - 0.5) * P.FACE_ARC, (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    _lower_lids(canvas, x, y)
    mark = np.maximum(_fill(np.abs(x) * 2.2 + np.abs(y - 2.25) - 0.42, 0.02), _fill(np.hypot(x, y - 1.6) - 0.08, 0.02))
    for sgn in (1.0, -1.0):
        mark = np.maximum(mark, _fill(np.abs(x - sgn * 0.36) * 2.2 + np.abs(y - 2.45) - 0.22, 0.02))
    canvas.px("face")[...] = P.mix(canvas.px("face"), (96, 160, 236), mark)
    canvas.set_glow("face", mark, 0.6)


def _paint_coat(canvas: P.Canvas, rng) -> None:
    """White wool (u from the front edge to the seam at the back), drawn in inches: snowflakes scattered above a
    border of the team colour with frost ferns in gold."""
    u, v = canvas.uv("skirt")
    y_top, y_hem = COAT[0][0], COAT[-1][0]
    y = y_top - v * (y_top - y_hem)
    half = np.interp(-y, [-r[0] for r in COAT], [math.radians(180.0 - r[4]) * (r[1] + r[2]) / 2.0 for r in COAT])
    x = u * half
    img = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH_SHADE, P.folds(rng, u, v, 9, depth=0.8))
    border = P.edge(-y, -20.4, 0.06)
    gold = np.maximum(P.line(y, 20.5, 0.16, 0.06), P.line(y, 21.3, 0.09, 0.06))
    gold = np.maximum(gold, P.line(x, 1.15, 0.1, 0.05))
    cell = ((x + 1.9) % 3.8) - 1.9
    gold = np.maximum(gold, border * _fill(_snowflake(cell, y, 0.0, 17.4, 1.55), 0.06))
    for sgn in (1.0, -1.0):
        gold = np.maximum(gold, border * _fill(_scroll(cell * sgn, y, 1.75, 18.0, 0.62, 200.0), 0.05))
    places = [(4.4, 25.6, 1.2), (9.6, 29.4, 0.9), (13.6, 24.6, 1.4), (19.4, 27.4, 1.0), (24.6, 24.4, 1.3),
              (29.0, 28.6, 0.9), (6.4, 34.6, 0.7), (15.8, 33.4, 0.8), (22.6, 34.0, 0.7)]
    img = P.mix(img, SECOND_SHADE, _flakes(x, y, places))
    _embroider(canvas, "skirt", img, gold, border)


def _paint_dress(canvas: P.Canvas) -> None:
    """The dress: a pleated skirt with a white border, and the bodice with its white sides."""
    u, v = canvas.uv("brim")
    pleat = (u * DRESS_PLEATS / 2.0) % 1.0
    img = P.mix(P.flat(u, (232, 232, 232)), (192, 192, 200), P.edge(0.42 - pleat, 0.0, 0.015))
    img = P.mix(img, (150, 154, 176), P.line(pleat, 0.02, 0.035, 0.015))
    hem = P.band(v, 0.86, 1.01)
    gold = np.maximum(P.line(v, 0.86, 0.008), P.line(v, 0.965, 0.006))
    gold = np.maximum(gold, _fill(np.abs(pleat - 0.5) * 1.6 + np.abs(v - 0.913) * 16.0 - 0.45, 0.05))
    flakes = _flakes((1.0 - u) * 33.0, (1.0 - v) * 35.4, ((0.0, 9.4, 1.9), (0.0, 14.6, 1.6), (0.0, 19.2, 1.3),
                                                         (2.6, 11.8, 0.9), (2.4, 16.8, 0.8)), 0.1)
    gold = np.maximum(gold, flakes)
    canvas.put("brim", img)
    canvas.set_team("brim", np.ones_like(u))
    tone = canvas.px("brim") / P.C.rgb(P.TEAM_GREY)
    img = P.mix(canvas.px("brim"), np.clip(P.C.rgb(CLOTH_LIGHT) * tone, 0.0, 1.0), hem)
    canvas.px("brim")[...] = P.mix(img, GOLD, gold)
    canvas.masks("brim")[..., 2] *= (1.0 - hem) * (1.0 - gold)

    u, v = canvas.uv("torso")  # drawn in inches round the body and down it
    x, y = np.abs(u - 0.5) * 34.0, 59.8 - v * 17.8
    img = P.mix(P.flat(u, CLOTH), CLOTH_SHADE, P.edge(x, 10.5, 0.1))
    seam = P.stroke(x * 0.2, y * 0.2, [(1.0, 11.2), (0.92, 10.0), (0.7, 8.9)], [0.0, 0.05, 0.03])
    img = P.mix(img, CLOTH_SHADE, seam)
    width = 1.9 + 0.12 * (y - 44.0)
    panel = P.edge(-x, -width, 0.06)
    img = P.mix(img, (232, 232, 232), panel)
    img = P.mix(img, (196, 196, 204), panel * P.line((y * 0.55 + x * 0.4) % 1.0, 0.5, 0.05, 0.03))  # a quilted front
    img = P.mix(img, (196, 196, 204), panel * P.line((y * 0.55 - x * 0.4) % 1.0, 0.5, 0.05, 0.03))
    gold = np.maximum(P.line(x, width, 0.14, 0.05), P.line(x, width + 0.42, 0.06, 0.05))
    gold = np.maximum(gold, P.line(x, 5.2 + 0.05 * (y - 48.0) ** 2, 0.09, 0.05))
    gold = np.maximum(gold, _fill(_snowflake(x, y, 5.0, 55.0, 1.1), 0.05))
    _embroider(canvas, "torso", img, gold, panel)


def _paint_belt(canvas: P.Canvas) -> None:
    """Gold filigree: scrolls between pearl edges, ice stones."""
    u, v = canvas.uv("extra_a")
    x, y = ((u * 14.0) % 1.0) - 0.5, (v - 0.5) * 1.5
    img = P.mix(P.flat(u, GOLD), GOLD_SHADE, P.edge(np.abs(y), 0.5, 0.02))
    dark = P.shade(GOLD_SHADE, 0.72)
    curl = np.minimum(np.abs(np.hypot(x - 0.24, y - 0.1) - 0.2), np.abs(np.hypot(x + 0.24, y + 0.1) - 0.2)) - 0.035
    img = P.mix(img, dark, _fill(curl, 0.015))
    img = P.mix(img, (255, 238, 176), P.line(y, -0.47, 0.03, 0.01) + P.line(y, 0.44, 0.03, 0.01))
    img = P.mix(img, dark, P.line(y, -0.55, 0.02, 0.01) + P.line(y, 0.53, 0.02, 0.01))
    pearls = np.hypot(((u * 42.0) % 1.0 - 0.5) / 3.0, np.abs(y) - 0.65) - 0.075
    img = P.mix(img, PEARL, _fill(pearls, 0.015))
    canvas.put("extra_a", img, spec=0.6)


def _paint_cape(canvas: P.Canvas, rng) -> None:
    """The cape (u from the front edge to the seam down the back) and the fur."""
    u, v = canvas.uv("cloak")
    half = np.interp(v, [r[0] for r in CAPE], [math.radians(180.0 - r[4]) * (r[1] + r[2]) / 2.0 for r in CAPE])
    x, y = u * half, (1.0 - v) * 12.4  # inches from the front edge and above the hem
    img = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH_SHADE, P.folds(rng, u, v, 7, depth=0.72))
    border = P.edge(-y, -3.9, 0.06)
    gold = np.maximum(P.line(y, 4.0, 0.14, 0.06), P.line(y, 4.6, 0.08, 0.06))
    cell = ((x + 1.6) % 3.8) - 1.9
    gold = np.maximum(gold, border * _fill(_snowflake(cell, y, 0.0, 2.35, 1.25), 0.06))
    gold = np.maximum(gold, border * _fill(np.abs(np.abs(cell) - 1.9) * 1.5 + np.abs(y - 2.35) - 0.5, 0.06))
    img = P.mix(img, SECOND_SHADE, _flakes(x, y, ((3.6, 6.8, 0.9), (8.4, 7.6, 1.2), (13.4, 6.6, 0.9), (18.4, 7.4, 1.1),
                                                  (6.0, 9.8, 0.6), (11.2, 9.8, 0.7))))
    _embroider(canvas, "cloak", img, gold, border)
    u, v = canvas.uv("extra_b")  # fur: v across the roll, a tuft to every cell of u
    t = np.abs(((u * 24.0) % 1.0) - 0.5) * 2.0
    img = P.mix(P.flat(u, FUR), FUR_SHADE, P.edge(v - 0.20 * (1.0 - t), 0.70, 0.02))
    img = P.mix(img, FUR_SHADE, P.edge(0.14 - v, 0.0, 0.02) * P.edge(t, 0.5, 0.05))
    pens = P.line(((u * 24.0 + 0.6 * v) % 1.0), 0.35, 0.05, 0.03) * P.band(v, 0.22, 0.46)
    pens = np.maximum(pens, P.line(((u * 24.0 - 0.5 * v) % 1.0), 0.75, 0.05, 0.03) * P.band(v, 0.48, 0.74))
    canvas.put("extra_b", P.mix(img, P.shade(FUR_SHADE, 0.9), pens * 0.8), spec=0.02)


def _paint_sleeves(canvas: P.Canvas, rng) -> None:
    """Bishop sleeves in the team colour with snowflakes in white thread and a gold band before the cuff."""
    u, v = canvas.uv("sleeve")
    x, y = u * 17.0, v * 14.7
    img = P.mix(P.flat(u, (232, 232, 232)), (184, 184, 194), P.folds(rng, u, v, 7, depth=0.75))
    flakes = _flakes(x, y, ((8.5, 6.0, 1.5), (4.6, 3.6, 0.9), (12.4, 3.6, 0.9), (3.8, 8.2, 1.0), (13.2, 8.2, 1.0),
                            (8.5, 1.9, 0.8)))
    band = P.band(y, 10.6, 11.9)
    gold = np.maximum(P.line(y, 10.55, 0.13, 0.05), P.line(y, 11.95, 0.13, 0.05))
    gold = np.maximum(gold, band * _fill(np.abs((x % 1.7) - 0.85) + np.abs(y - 11.25) - 0.42, 0.05))
    white = np.maximum(flakes, band)
    _embroider(canvas, "sleeve", P.mix(img, CLOTH_LIGHT, white), gold, 1.0 - white)
    u, v = canvas.uv("arm")  # the upper sleeve under the cape
    canvas.put("arm", P.mix(P.flat(u, (232, 232, 232)), (184, 184, 194), P.folds(rng, u, v, 3, depth=0.5)))
    canvas.set_team("arm", np.ones_like(u))


def _paint_boots(canvas: P.Canvas) -> None:
    u, v = canvas.uv("leg")
    side = P.edge(np.abs(u - 0.5), 0.34, 0.01)
    canvas.put("leg", P.mix(P.flat(u, SECOND), SECOND_SHADE, side))
    u, v = canvas.uv("foot")
    across = np.abs(u - 0.5)
    img = P.mix(P.flat(u, SECOND), SECOND_SHADE, P.edge(across, 0.33, 0.01))
    toe = v + 0.9 * across ** 2
    img = P.mix(img, GOLD, P.edge(toe, 0.80, 0.008))
    img = P.mix(img, GOLD_SHADE, P.edge(toe, 0.80, 0.008) * P.edge(across, 0.27, 0.01))
    img = P.mix(img, P.shade(GOLD_SHADE, 0.7), P.line(toe, 0.795, 0.012, 0.005))
    for at in (0.30, 0.42, 0.54):  # laces over the instep
        img = P.mix(img, CLOTH_LIGHT, P.line(v + 0.35 * across, at, 0.018, 0.006) * P.edge(-across, -0.17, 0.01))
    canvas.put("foot", img, spec=0.08)


def _paint_ice(canvas: P.Canvas) -> None:
    """The crown's crystals (u: one facet to a sixth, v from the root to the tip), and the strings of beads."""
    u, v = canvas.uv("headgear")
    facet, k = (u * 6.0) % 1.0, np.floor(u * 6.0).astype(int) % 6
    tones = np.array([0.30, 0.62, 1.0, 0.48, 0.86, 0.14])[k]
    t = np.clip(0.55 * tones + 0.62 * v, 0.0, 1.0)
    img = P.steps(t, [(96, 156, 230), (138, 194, 246), (184, 226, 255), (222, 243, 255), (246, 253, 255)])
    streak = P.line(facet - 0.25 * v, 0.28, 0.05, 0.02) * P.band(v, 0.12, 0.6) * (k % 2 == 0)
    img = P.mix(img, ICE_LIGHT, np.maximum(streak, P.line(facet, 0.0, 0.05, 0.02)))
    img = P.mix(img, ICE_DEEP, 0.7 * P.line(facet, 1.0, 0.05, 0.02) * P.edge(-v, -0.7, 0.05))
    canvas.put("headgear", img, spec=0.6)
    canvas.set_glow("headgear", np.ones_like(u), 0.45)
    u, v = canvas.uv("extra_c")  # pearls between gold
    n = 11
    k = np.clip(np.round(v * (n - 1)).astype(int), 0, n - 1)
    img = np.where((k % 2 == 0)[..., None], P.flat(u, PEARL), P.flat(u, GOLD))
    img = P.mix(img, (200, 208, 236), P.edge(np.abs(u - 0.5), 0.3, 0.02) * (k % 2 == 0))
    canvas.put("extra_c", img, spec=0.5)


def paint(canvas: P.Canvas, rng) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    _paint_face(canvas)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, tips=HAIR_ENDS, tips_at=0.66)
    glove.paint(canvas, GLOVES)
    _paint_coat(canvas, rng)
    _paint_dress(canvas)
    _paint_belt(canvas)
    _paint_cape(canvas, rng)
    _paint_sleeves(canvas, rng)
    _paint_boots(canvas)
    _paint_ice(canvas)
