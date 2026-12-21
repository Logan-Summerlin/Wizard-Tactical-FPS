"""Frost Oracle (Lantern Wardens): a serene seer from the far north who speaks rarely and is
always right; cold and regal, kind underneath.

She wears a crown of upright ice crystals that fan up from a silver circlet (the tallest in the
middle, two more rising behind her head), very long straight ice-blue hair that falls to her
knees in one sheet at the back and in two long locks in front, icicle earrings, a thick
fur-trimmed shoulder mantle in the team colour that makes her shoulders broad, team-colour bell
sleeves with fur cuffs, a belt of silver discs and a slim navy gown to the floor that flares into a fur hem,
with a team-colour panel down the front and a team-colour band of embroidered snowflakes above the hem.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import kit
from . import paint as P
from .rig import Dangle

NAME = "frost_oracle"
TEAM = "wardens"
TITLE = "Frost Oracle"
BLURB = "A serene seer of the far north under a crown of ice: she speaks rarely and is always right."
SCHEME_PENDING = True     # not yet in her side's new colours: delete this line when she passes the value rule

BUILD = kit.Build(bust=0.95, waist=0.92, hips=0.95, shoulders=1.0, arms=0.95, head=1.02)

SKIN, SKIN_SHADE = (255, 236, 228), (234, 198, 210)
HAIR = ((184, 202, 244), (206, 222, 252), (228, 238, 255), (246, 250, 255))   # roots to tips
HAIR_DARK, HAIR_LIGHT = (144, 158, 216), (255, 255, 255)
NAVY, NAVY_DARK = (40, 46, 98), (26, 28, 66)
LAVENDER, LAVENDER_DARK = (206, 196, 238), (160, 148, 206)
SILVER, SILVER_DARK = (214, 222, 238), (150, 160, 192)
FUR, FUR_SHADE = (246, 248, 255), (196, 202, 232)
ICE = (176, 226, 255)

SWATCHES = {
    "silver": P.Swatch(SILVER, spec=0.7),
    "navy": NAVY_DARK,
    "team": P.Swatch((0, 0, 0), team=True),
    "team_gem": P.Swatch((0, 0, 0), illum=0.8, team=True),
    "ice": P.Swatch(ICE, spec=0.6, illum=0.7),
}

OUTLINE_COLOUR = (32, 34, 70)

# Her own joints: the back sheet of hair (a chain of two on the chest, so it lies along her back when she leans;
# below the hips the sheet hangs with the gown and pools like the hem when she crouches), the two front locks,
# the earrings.
JOINTS = [
    ("hair_1", "chest", (0.0, 63.0, -6.4), Dangle(stiffness=80.0, damping=8.0, hang=0.35, limit=25.0, radius=1.0)),
    ("hair_2", "hair_1", (0.0, 50.0, -10.0), Dangle(tip=(0.0, 38.0, -10.1), stiffness=45.0, damping=6.0, hang=0.5,
                                                    limit=35.0, radius=1.0)),
    ("lock_l", "head", (5.0, 63.4, 2.0), Dangle(tip=(4.8, 45.5, 4.4), stiffness=55.0, damping=6.0, hang=0.85,
                                                limit=35.0)),
    ("lock_r", "head", (-5.0, 63.4, 2.0), Dangle(tip=(-4.8, 45.5, 4.4), stiffness=55.0, damping=6.0, hang=0.85,
                                                 limit=35.0)),
    ("ear_l", "head", (5.0, 65.0, 0.2), Dangle(tip=(5.1, 60.6, 0.3), stiffness=140.0, damping=6.0, hang=0.8,
                                               limit=40.0, radius=0.4)),
    ("ear_r", "head", (-5.0, 65.0, 0.2), Dangle(tip=(-5.1, 60.6, 0.3), stiffness=140.0, damping=6.0, hang=0.8,
                                                limit=40.0, radius=0.4)),
]

# Regal: chin a touch down, the head tilted as if listening.
STANCE = {"head": Q.chain(Q.rz(-3.0), Q.rx(4.0))}


# --------------------------------------------------------------------------- helpers

def _fur(fig: kit.Figure, path, r: float, skin, sides: int = 6, upto: int = 2) -> None:
    """A chunky scalloped fur roll along a path: the radius swells and dips at every point."""
    radii = [(r * (1.0 if i % 2 == 0 else 0.72), r * (0.9 if i % 2 == 0 else 0.66)) for i in range(len(path))]
    fig.sweep(path, radii, "extra_b", skin, sides=sides, up=(0, 1, 0), cap_start=False, cap_end=False, upto=upto)


def _ellipse(rs: float, rf: float, y: float, z: float, az: float, out: float = 0.0) -> np.ndarray:
    a = math.radians(az)
    return np.array([(rs + out) * math.sin(a), y, z + (rf + out) * math.cos(a)])


def _shard(fig: kit.Figure, base, direction, length: float, width: float) -> None:
    """One crystal of the crown: a four-sided spike, widest a third of the way up."""
    d = np.asarray(direction, np.float64)
    d = d / np.linalg.norm(d)
    path = [base - d * 0.4, base + d * length * 0.3, base + d * length]
    fig.sweep(path, [(width * 0.45, width * 0.35), (width, width * 0.62), (0.0, 0.0)], "headgear", "head", sides=4,
              up=(0, 0, 1), smooth_angle=10.0)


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
BACK_SHEET = ((61.0, 5.0, -6.8), (56.0, 6.3, -8.8), (49.0, 6.8, -10.6), (39.0, 6.7, -10.5), (30.0, 6.4, -10.1))


def _back_hair(fig: kit.Figure) -> None:
    """The sheet down the back: strips side by side, the middle ones longest (a soft U)."""
    skin = _back_skin(fig)
    n = fig.pick(6, 5, 4)
    for i in range(n):
        s = -1.0 + 2.0 * i / (n - 1)
        az = 180.0 - 64.0 * s
        path = [fig.head_point(az * 0.98 + 180 * 0.02, 71.0, 0.6), fig.head_point(az, 68.0, 0.75),
                fig.head_point(az, 65.0, 0.9)]
        for y, hw, z in BACK_SHEET:
            path.append(np.array([hw * s, y, z + 1.0 * s * s]))
        end = 20.5 + 2.6 * s * s
        path += [np.array([6.3 * s, end + 3.0, -10.1 + s * s]), np.array([6.2 * s, end, -10.2 + s * s])]
        w = fig.pick(3.0, 3.6, 4.4)
        radii = [(w * 0.5, 0.45)] * (len(path) - 1) + [(w * 0.12, 0.2)]
        fig.sweep(path, radii, "hair", skin, sides=4, up=(0, 0, -1), v=(0.05, 1.0), cap_end=True)


def _bangs(fig: kit.Figure) -> None:
    """A centre parting: curtain bangs that sweep aside and frame the forehead."""
    for _, sgn in fig.sides:
        for root_az, root_y, mid_az, mid_y, tip_az, tip_y, width in (
                (3, 72.1, 20, 69.8, 30, 67.8, 2.5), (10, 71.8, 34, 68.8, 46, 66.2, 2.7),
                (20, 71.2, 50, 67.6, 60, 64.6, 2.6), (34, 70.4, 64, 66.4, 72, 63.2, 2.4)):
            path = [fig.head_point(sgn * root_az, root_y, 0.5),
                    fig.head_point(sgn * (root_az + mid_az) / 2, (root_y + mid_y) / 2 + 0.3, 0.95),
                    fig.head_point(sgn * mid_az, mid_y, 0.95), fig.head_point(sgn * tip_az, tip_y, 0.6)]
            fig.lock(path, width, 0.65, "head", up=(0, 0, 1), root=0.8, upto=1 if root_az > 15 else 2)


def _lock_skin(fig: kit.Figure, side: str):
    """A front lock: the head above the jaw, its swinging joint below."""
    chain = fig.chain_skin("head", f"lock_{side}")
    return lambda p: fig.skin("head") if p[1] > 63.4 else chain(p)


def _front_locks(fig: kit.Figure) -> None:
    """Two long straight locks from the temples down over the chest to the waist."""
    for side, sgn in fig.sides:
        path = [fig.head_point(sgn * 62, 69.8, 0.5), fig.head_point(sgn * 80, 66.8, 0.9),
                np.array([sgn * 5.0, 63.5, 2.0]), np.array([sgn * 5.3, 60.6, 3.4]), np.array([sgn * 5.4, 57.0, 4.5]),
                np.array([sgn * 5.3, 53.0, 5.3]), np.array([sgn * 5.0, 49.0, 5.0]), np.array([sgn * 4.8, 45.5, 4.4])]
        fig.lock(path, 2.3, 1.1, _lock_skin(fig, side), sides=5, up=(0, 0, 1), root=0.7, v=(0.15, 1.0))


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.5, hairline=71.2, temple=54.0, ear=74.0, nape=63.2)
    _bangs(fig)
    _front_locks(fig)
    _back_hair(fig)


# --------------------------------------------------------------------------- crown and earrings

def _band_y(az: float) -> float:
    return 71.2 + 0.7 * (1.0 - math.cos(math.radians(az))) * 0.5


def _crown(fig: kit.Figure) -> None:
    ring = [fig.head_point(az, _band_y(az), 1.0) for az in range(0, 361, 20)]
    fig.sweep(ring, (0.32, 0.26), "team", "head", sides=fig.pick(5, 4, 3), up=(0, 1, 0), cap_start=False,
              cap_end=False)
    with fig.no_outline():
        for az, length, lean, width in ((0, 12.6, 0, 0.95), (-20, 9.4, -16, 0.8), (20, 9.4, 16, 0.8),
                                        (-40, 6.4, -32, 0.65), (40, 6.4, 32, 0.65)):
            base = fig.head_point(az, _band_y(az), 1.1)
            lean_r = math.radians(lean)
            _shard(fig, base, (math.sin(lean_r), math.cos(lean_r), -0.12), length, width * fig.pick(1.0, 1.15, 1.3))
        for sgn in (1.0, -1.0):
            base = fig.head_point(sgn * 148, _band_y(148), 1.1)
            _shard(fig, base, (sgn * 0.62, 1.0, -0.35), 9.6, 0.85)
    fig.gem(fig.head_point(0, _band_y(0) + 0.1, 1.5), 0.55, "team_gem", "head", axis=(0, 1, 0), length=1.8)


def _earrings(fig: kit.Figure) -> None:
    for side, sgn in fig.sides:
        top = fig.pos(f"ear_{side}")
        skin = fig.chain_skin("head", f"ear_{side}")
        fig.ball(top + (0, 0.2, 0), 0.32, "silver", "head", sides=6, upto=0)
        with fig.no_outline():
            fig.sweep([top, top + (0, -1.4, 0.0), top + (sgn * 0.1, -4.4, 0.1)], [(0.0, 0.0), (0.42, 0.42), (0.0, 0.0)],
                      "ice", skin, sides=4, upto=1, smooth_angle=10.0)


# --------------------------------------------------------------------------- outfit

# (height, half-width, half-depth, z of the centre, opening at the front in degrees): the mantle
MANTLE = ((60.8, 3.3, 3.0, 0.2, 26.0), (59.0, 8.0, 4.8, 0.0, 34.0), (56.0, 10.6, 5.9, -0.2, 46.0),
          (51.5, 11.6, 6.7, -0.3, 54.0), (46.5, 12.2, 7.1, -0.3, 58.0))


def _mantle(fig: kit.Figure) -> None:
    n = fig.pick(16, 10, 8)
    rows = []
    for y, rs, rf, z, opening in MANTLE:
        s = (MANTLE[0][0] - y) / (MANTLE[0][0] - MANTLE[-1][0])
        rows.append((s, [_ellipse(rs, rf, y, z, opening + (360.0 - 2.0 * opening) * k / n) for k in range(n + 1)]))
    fig.grid(rows, "cloak", "chest", outward=(0.0, 54.0, 0.0), back_rect="cloak")
    y, rs, rf, z, opening = MANTLE[-1]
    hem = [_ellipse(rs, rf, y - 0.2, z, opening + (360.0 - 2.0 * opening) * k / 16, 0.35) for k in range(17)]
    _fur(fig, hem, 1.05, "chest")
    collar = [_ellipse(4.1, 3.8, 60.5, 0.3, az) for az in range(0, 361, 30)]
    _fur(fig, collar, 1.35, ("chest", "neck", 0.7))
    fig.gem((0.0, 58.6, 5.0), 0.75, "team_gem", "chest", axis=(0, 1, 0), length=1.5)           # the clasp


# (height, half-width, half-depth, z): the gown from the waist to the floor
GOWN = ((44.6, 4.6, 3.6, 0.15), (40.5, 6.7, 4.9, 0.0), (37.0, 7.6, 5.6, 0.0), (30.0, 8.5, 6.5, 0.0),
        (20.0, 9.5, 7.4, 0.0), (10.0, 11.0, 8.6, 0.0), (3.4, 12.8, 10.0, 0.2))


def _gown(fig: kit.Figure) -> None:
    fig.shell("torso", 42.0, 59.8, "extra_a", offset=0.25, sides=14)               # bodice
    fig.skirt(GOWN, skin=fig.hang_skin(), columns=20)
    y, rs, rf, z = GOWN[-1]
    hem = [_ellipse(rs, rf, y, z, az, 0.2) for az in range(-90, 271, 20)]
    _fur(fig, hem, 1.2, fig.hang_skin())
    fig.shell("torso", 42.8, 44.8, "silver", offset=lambda s: 0.75 + 0.25 * s, sides=14, upto=1)   # belt
    for az in range(-135, 136, 45):
        c = fig.torso_point(az, 43.6, 1.25)
        nrm = c - np.array([0.0, 43.6, 0.0])
        nrm[1] = 0.0
        nrm /= np.linalg.norm(nrm)
        size = 0.95 if az == 0 else 0.62
        fig.sweep([c - nrm * 0.15, c + nrm * 0.15], (size, size), "silver", "spine", sides=6 if az else 8,
                  up=(0, 1, 0), upto=0)


def _sleeves(fig: kit.Figure) -> None:
    """Bell sleeves from above the elbow, wider and lower toward the wrist, with fur cuffs."""
    rows = ((13.0, 2.2, 2.3, 0.0, 0.0), (17.0, 2.4, 2.5, 0.0, 0.0), (21.0, 2.9, 3.1, -0.4, -0.2),
            (25.0, 3.6, 3.9, -1.0, -0.5), (28.8, 4.3, 4.6, -1.6, -0.8))
    for side, sgn in fig.sides:
        rings = []
        for i, (x, rs, rf, dy, dz) in enumerate(rows):
            skin = (f"upper_arm_{side}" if x < 17.5 else f"forearm_{side}" if x > 19.5
                    else (f"upper_arm_{side}", f"forearm_{side}", 0.5))
            rings.append(fig.ring((sgn * x, 58.0 + dy, dz), rs + 0.2, rf + 0.2, i / (len(rows) - 1), skin))
        fig.tube(rings, 12, (sgn, 0, 0), (0, 0, 1), "sleeve", cap_end="navy")
        x, rs, rf, dy, dz = rows[-1]
        cuff = [np.array([sgn * x, 58.0 + dy + (rs + 0.25) * math.cos(math.radians(a)),
                          dz + (rf + 0.25) * math.sin(math.radians(a))]) for a in range(0, 361, 40)]
        _fur(fig, cuff, 0.95, f"forearm_{side}", sides=5, upto=1)


def build(fig: kit.Figure) -> None:
    fig.neck()                    # the bodice is her torso and the gown hides her feet
    fig.head()
    for side, _ in fig.sides:
        fig.arm(side, hi=16.0)
        fig.hand(side)
    _hair(fig)
    _crown(fig)
    _earrings(fig)
    _gown(fig)
    _mantle(fig)
    _sleeves(fig)


# --------------------------------------------------------------------------- texture

def _snowflake(u, v, cu, cv, r, aspect=1.0, width=0.22):
    """A six-armed snowflake: three crossing bars with a diamond at the centre."""
    x, y = (u - cu) / r, (v - cv) / (r * aspect)
    out = np.zeros_like(u)
    for k in range(3):
        a = math.radians(90.0 + 60.0 * k)
        along = x * math.cos(a) + y * math.sin(a)
        across = -x * math.sin(a) + y * math.cos(a)
        out = np.maximum(out, ((np.abs(along) < 1.0) & (np.abs(across) < width * 0.5)).astype(np.float32))
        for sgn in (1.0, -1.0):                                       # the little V at each end
            t = sgn * along - 0.62
            out = np.maximum(out, ((t > 0.0) & (t < 0.3) & (np.abs(np.abs(across) - t * 1.2) < width * 0.4))
                             .astype(np.float32))
    return out


def _paint_face(canvas: P.Canvas) -> None:
    face = P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR[0], iris=(150, 192, 236), iris_dark=(74, 92, 168),
                  iris_light=(232, 244, 255), eye_shape="sleepy", pupil="ring", lash=(92, 98, 158), lash_weight=1.0,
                  eyeshadow=(212, 194, 238), brow="soft", brow_colour=(176, 184, 222), mouth="smile",
                  lip=(204, 128, 160), blush=0.35, blush_colour=(250, 184, 206), hairline=4.5)
    P.paint_face(canvas, face)
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    flake = _snowflake(X, -Y, 0.0, -2.75, 0.5)
    canvas.px("face")[...] = P.mix(canvas.px("face"), (96, 146, 222), flake)
    canvas.set_glow("face", flake, 0.6)


def _paint_hair(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("hair")
    img = P.steps(v, HAIR)
    img = P.mix(img, HAIR_DARK, P.folds(rng, u, v, 7, depth=0.9, wobble=0.5))
    tooth = np.abs(((u * 10) % 1.0) - 0.5) * 2.0
    img = P.mix(img, HAIR_LIGHT, P.band(v, 0.2 + 0.03 * tooth, 0.25 + 0.02 * tooth))
    canvas.put("hair", img, spec=0.12)
    us, _ = canvas.uv("scalp")
    canvas.put("scalp", P.flat(us, HAIR[0]), spec=0.05)


def _paint_gown(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("extra_a")                                       # bodice: navy, a lavender plastron
    front = np.abs(u - 0.5)
    img = P.mix(P.flat(u, NAVY), NAVY_DARK, P.band(front, 0.3, 0.5))
    img = P.mix(img, LAVENDER, P.band(front, 0.0, 0.1 + 0.05 * v))
    img = P.mix(img, SILVER, P.band(np.abs(front - (0.1 + 0.05 * v)), 0.0, 0.012))
    for cv, r in ((0.2, 0.05), (0.45, 0.04), (0.68, 0.035)):          # snowflakes down the plastron
        img = P.mix(img, NAVY, _snowflake(u, v, 0.5, cv, r, canvas.aspect("extra_a")))
    canvas.put("extra_a", img)

    u, v = canvas.uv("skirt")                                         # skirt: navy, team panel, snowflakes
    img = P.mix(P.flat(u, NAVY), NAVY_DARK, P.folds(rng, u, v, 18, depth=0.95))
    panel = np.maximum((np.abs(u - 0.25) < 0.07 + 0.06 * v), P.band(v, 0.66, 0.9)).astype(np.float32)
    img = P.mix(img, (220, 220, 220), panel)
    img = P.mix(img, (176, 176, 176), panel * P.folds(rng, u, v, 18, depth=0.95))
    edge = (np.abs(np.abs(u - 0.25) - (0.07 + 0.06 * v)) < 0.006) * (v < 0.66)
    img = P.mix(img, SILVER, edge + P.band(v, 0.9, 0.93) + P.band(v, 0.64, 0.66))
    canvas.put("skirt", img)
    canvas.set_team("skirt", panel)
    flakes = np.zeros_like(u)
    for k in range(16):
        cu = (k + 0.5) / 16
        flakes = np.maximum(flakes, _snowflake(u, v, cu, 0.78 - 0.04 * (k % 2), 0.022, canvas.aspect("skirt")))
    canvas.px("skirt")[...] = P.mix(canvas.px("skirt"), FUR, flakes)
    canvas.masks("skirt")[..., 2] *= 1.0 - flakes


def _paint_cloth(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("cloak")                                         # the mantle: team colour
    img = P.mix(P.flat(u, (220, 220, 220)), (160, 160, 160), P.folds(rng, u, v, 7, depth=0.8))
    canvas.put("cloak", img)
    canvas.set_team("cloak", np.ones_like(u))

    u, v = canvas.uv("extra_b")                                       # fur: tufts across the roll
    img = P.mix(P.flat(u, FUR), FUR_SHADE, P.band(np.abs(u - 0.5), 0.3, 0.5))
    img = P.mix(img, FUR_SHADE, P.stripes(v * 3.0 + 0.2 * P.stripes(u, 4), 6, 0.18))
    canvas.put("extra_b", img, spec=0.05)

    u, v = canvas.uv("sleeve")                                        # bell sleeves: team colour, navy border
    img = P.mix(P.flat(u, (220, 220, 220)), (168, 168, 168), P.band(np.abs(u - 0.5), 0.32, 0.5))
    img = P.mix(img, NAVY, P.band(v, 0.78, 1.0))
    img = P.mix(img, SILVER, P.band(v, 0.76, 0.79))
    canvas.put("sleeve", img)
    canvas.set_team("sleeve", P.band(v, 0.0, 0.76))

    u, v = canvas.uv("headgear")                                      # ice crystals: lighter to the tips
    img = P.steps(v, [(120, 176, 230), (162, 208, 246), (206, 234, 255), (244, 252, 255)])
    img = P.mix(img, (110, 150, 214), P.band((u * 2.0) % 1.0, 0.5, 1.0) * P.band(v, 0.0, 0.75))
    canvas.put("headgear", img, spec=0.6)
    canvas.set_glow("headgear", np.ones_like(u), 0.55)


def paint(canvas: P.Canvas, rng) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    _paint_face(canvas)
    _paint_hair(canvas, rng)
    P.paint_bands(canvas, "arm", [(0.0, 1.0, NAVY)])
    u, _ = canvas.uv("torso")
    canvas.put("torso", P.flat(u, NAVY))
    P.paint_bands(canvas, "foot", [(0.0, 1.0, NAVY_DARK)])
    _paint_gown(canvas, rng)
    _paint_cloth(canvas, rng)
