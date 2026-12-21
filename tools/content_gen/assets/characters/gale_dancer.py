"""Gale Dancer (Lantern Wardens): the order's messenger and scout, a cheerful wind mage who
cannot stand still, the youngest of the squad.

Mint hair in two high round buns, each with a very long ribbon-wrapped tail that streams down
past her hips, white feathers tucked into the buns and a cowlick on top; big gold eyes, raised
brows, an open-mouthed grin, a plaster across her nose. A long team-coloured scarf wound
thick around her neck, its two ends trailing behind her to the knees; a short cropped
team-coloured jacket with wide three-quarter sleeves over a white wrap tunic, a broad pale
gold sash knotted at her left hip, puffy soft-grey trousers gathered at the calf, wrapped
shoes, gold bangles and a glass wind chime swinging from her belt.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import kit
from . import paint as P
from .rig import Dangle

NAME = "gale_dancer"
TEAM = "wardens"
TITLE = "Gale Dancer"
BLURB = "The Wardens' wind-footed messenger: twin streaming tails, a scarf that never stops flying."
SCHEME_PENDING = True     # not yet in her side's new colours: delete this line when she passes the value rule

BUILD = kit.Build(bust=0.9, waist=0.94, hips=0.96, shoulders=0.97, arms=0.95, legs=0.95, head=1.06)

HAIR, HAIR_DARK, HAIR_LIGHT = (116, 214, 186), (52, 146, 146), (214, 252, 230)
HAIR_TIP = (226, 250, 238)
SKIN, SKIN_SHADE = (255, 231, 214), (242, 190, 176)
WHITE, WHITE_SH = (246, 246, 240), (196, 204, 218)
GREY, GREY_SH = (208, 212, 218), (156, 162, 180)
GOLD, GOLD_SH = (238, 206, 120), (190, 150, 84)
MINT, MINT_SH = (132, 218, 184), (78, 164, 150)
IRIS = (250, 200, 60)
TEAM_SHADE = (150, 150, 150)

SWATCHES = {
    "gold": P.Swatch(GOLD, spec=0.6),
    "sash": (240, 220, 150),
    "sash_dark": (206, 178, 108),
    "ribbon": P.Swatch((0, 0, 0), team=True),
    "glass": P.Swatch((170, 236, 214), spec=0.7, illum=0.35),
    "paper": WHITE,
    "mint": MINT,
    "string": (90, 110, 120),
    "lining": (150, 166, 196),
    "bun": HAIR,
}

# Her own joints: two hair tails of three joints, two scarf ends of three, the sash ends and the chime.
_TAIL = ((5.3, 71.6, -1.4), (8.9, 60.0, -5.8), (10.6, 46.0, -6.4), (9.4, 27.5, -5.6))
_SCARF_L = ((1.8, 59.2, -3.8), (3.6, 47.6, -8.0), (5.6, 36.6, -11.0), (7.0, 24.0, -13.6))
_SCARF_R = ((-1.8, 59.2, -3.8), (-4.4, 48.4, -8.4), (-7.4, 38.4, -11.6), (-10.0, 28.0, -14.6))
_SASH = ((6.2, 42.4, 2.4), (9.6, 31.0, 3.6))
_CHARM = ((-7.6, 41.0, 1.8), (-8.6, 33.4, 2.4))


def _tail_joints(side: str, sgn: float) -> list:
    p = [(sgn * x, y, z) for x, y, z in _TAIL]
    return [(f"tail_{side}", "head", p[0], Dangle(stiffness=50.0, damping=5.0, hang=0.8, limit=50.0)),
            (f"tail_{side}2", f"tail_{side}", p[1], Dangle(stiffness=40.0, damping=4.5, hang=0.9, limit=60.0)),
            (f"tail_{side}3", f"tail_{side}2", p[2], Dangle(tip=p[3], stiffness=34.0, damping=4.0, hang=0.95,
                                                           limit=70.0, radius=1.6))]


def _scarf_joints(side: str, pts) -> list:
    return [(f"scarf_{side}", "neck", pts[0], Dangle(stiffness=45.0, damping=5.0, hang=0.9, limit=70.0)),
            (f"scarf_{side}2", f"scarf_{side}", pts[1], Dangle(stiffness=36.0, damping=4.0, hang=1.0, limit=75.0)),
            (f"scarf_{side}3", f"scarf_{side}2", pts[2], Dangle(tip=pts[3], stiffness=30.0, damping=3.5, hang=1.0,
                                                               limit=80.0, radius=1.6))]


JOINTS = (_tail_joints("l", 1.0) + _tail_joints("r", -1.0) + _scarf_joints("l", _SCARF_L)
          + _scarf_joints("r", _SCARF_R)
          + [("sash", "pelvis", _SASH[0], Dangle(tip=_SASH[1], stiffness=80.0, damping=6.0, hang=0.5, limit=40.0)),
             ("charm", "pelvis", _CHARM[0], Dangle(tip=_CHARM[1], stiffness=70.0, damping=4.0, hang=0.8,
                                                   limit=55.0, radius=0.5))])

# A cheerful head tilt.
STANCE = {"head": Q.chain(Q.rz(-6.0), Q.rx(-2.0))}


# --------------------------------------------------------------------------- mesh: hair

def _bangs(fig: kit.Figure) -> None:
    """Choppy bangs blown a little to her right, and long side locks framing the face."""
    for az, drop, width, sway in ((-52, 4.2, 2.8, -0.5), (-28, 2.6, 3.0, -0.8), (-6, 3.0, 3.0, -1.0),
                                  (16, 2.2, 2.8, -0.8), (36, 2.8, 2.8, -0.5), (56, 4.0, 2.6, -0.2)):
        root = fig.head_point(az * 0.7, 71.9, 0.5)
        mid = fig.head_point(az + sway * 5, 70.6 - drop * 0.4, 1.0)
        tip = fig.head_point(az + sway * 10, 70.8 - drop, 0.6)
        fig.lock([root, mid, tip], width, 0.9, "head", up=(0, 0, 1), upto=2 if abs(az) < 40 else 1)
    for side, sgn in fig.sides:
        path = [fig.head_point(sgn * 70, 70.5, 0.4), fig.head_point(sgn * 76, 67.0, 0.9),
                fig.head_point(sgn * 72, 64.0, 0.9), fig.head_point(sgn * 64, 61.2, 0.6)]
        fig.lock(path, 2.4, 1.0, "head", up=(sgn, 0, 0.3), root=0.7)
    # a cowlick springing up from the crown
    top = fig.head_point(0, 72.6, 0.3)
    fig.lock([top, top + (0.5, 2.0, 0.8), top + (1.5, 3.2, 2.4), top + (2.6, 2.6, 3.4)], 1.5, 0.7, "head",
             up=(0, 0, 1), root=0.8, upto=1)


def _bun(fig: kit.Figure, centre, radius: float) -> None:
    """A round bun: a sweep up its axis (fig.ball loses its shape at the far levels)."""
    phis = [math.pi * i / 6 for i in range(7)]
    path = [np.asarray(centre) + (0.0, -radius * 0.95 * math.cos(a), 0.0) for a in phis]
    fig.sweep(path, [(radius * math.sin(a), radius * math.sin(a)) for a in phis], "bun", "head", sides=8,
              up=(0, 0, 1), smooth_angle=80.0)


def _buns(fig: kit.Figure) -> None:
    """Two round buns high on the head, tied with team-coloured ribbon, each with a long tail of
    hair wrapped in ribbon and two feathers tucked in."""
    for side, sgn in fig.sides:
        bun = fig.pos(f"tail_{side}")
        _bun(fig, bun, 2.7)
        tie = bun + (-sgn * 0.9, -1.6, -0.6)
        band = [bun + (2.75 * math.sin(math.radians(a)), -0.9 + 0.5 * math.cos(math.radians(a)),
                       2.75 * math.cos(math.radians(a))) for a in range(0, 361, 45)]
        fig.sweep(band, (0.5, 0.4), "ribbon", "head", sides=4, cap_start=False, cap_end=False, upto=1)
        skin = fig.chain_skin("head", f"tail_{side}", f"tail_{side}2", f"tail_{side}3")
        path = [tie + (0.0, 0.4, 0.0), tie + (sgn * 1.0, -2.0, -1.2), (sgn * 8.9, 60.0, -5.8), (sgn * 10.3, 53.0, -6.4),
                (sgn * 10.6, 44.0, -6.4), (sgn * 9.9, 35.0, -6.0), (sgn * 9.1, 26.5, -5.4)]
        fig.lock(path, 5.2, 3.0, skin, rect="extra_b", sides=6, up=(0, 0, -1), root=0.5, v=(0.0, 1.0))
        root = bun + (sgn * 0.8, 1.4, -1.0)
        fig.lock([root, root + (sgn * 1.0, 2.6, -1.2), root + (sgn * 2.6, 4.6, -3.0), root + (sgn * 4.4, 5.4, -5.0)],
                 2.8, 0.45, "head", rect="extra_c", sides=4, up=(0, 0, 1), root=0.45, v=(0.0, 1.0), upto=1)


def _ear_feather(fig: kit.Figure) -> None:
    root = fig.head_point(100, 66.4, 1.0)
    fig.lock([root, root + (0.8, 2.2, -1.4), root + (1.8, 4.0, -3.4)], 2.2, 0.4, "head", rect="extra_c",
             sides=4, up=(0, 0, 1), root=0.5, v=(0.0, 1.0), upto=0)


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.5, hairline=70.6, temple=58.0, ear=80.0, nape=63.6)
    _bangs(fig)
    _buns(fig)
    _ear_feather(fig)


# --------------------------------------------------------------------------- mesh: scarf

def _scarf(fig: kit.Figure) -> None:
    """A thick cowl wound round the neck and two long ends trailing behind."""
    cowl = [(58.3, 5.6, 4.6, 0.2), (59.3, 5.3, 4.5, 0.3), (60.4, 4.4, 4.0, 0.4), (61.5, 3.2, 3.2, 0.4)]
    rings = [fig.ring((0.0, y, z), rs, rf, i / (len(cowl) - 1), ("neck", "chest", 0.3 + 0.2 * i))
             for i, (y, rs, rf, z) in enumerate(cowl)]
    fig.tube(rings, 12, (0, 1, 0), (0, 0, 1), "brim", cap_start="lining", cap_end="brim")
    fig.gem((0.0, 58.6, 5.0), 0.55, "gold", "chest", axis=(0, 1, 0), length=1.4)
    for side, pts in (("l", _SCARF_L), ("r", _SCARF_R)):
        skin = fig.chain_skin("neck", f"scarf_{side}", f"scarf_{side}2", f"scarf_{side}3")
        sgn = 1.0 if side == "l" else -1.0
        path = [np.array(pts[0]) + (0, 0.8, 0.6)] + [np.array(p) for p in pts]
        path.insert(3, (np.array(pts[1]) + np.array(pts[2])) / 2 + (sgn * 1.0, 0, -0.4))
        path.insert(2, (np.array(pts[0]) + np.array(pts[1])) / 2 + (-sgn * 0.4, 0, 0.2))
        widths = [(1.4, 0.35), (1.9, 0.3), (2.3, 0.28), (2.5, 0.28), (2.6, 0.28), (2.6, 0.28), (2.7, 0.28)]
        fig.sweep(path, widths, "headgear", skin, sides=6, up=(0, 0, 1), v=(0.0, 1.0))


# --------------------------------------------------------------------------- mesh: outfit

_SLEEVE = ((5.2, 2.8, 2.8, 0.0), (8.0, 2.9, 2.9, 0.1), (11.5, 2.9, 3.0, 0.3), (15.0, 3.2, 3.3, 0.7),
           (18.0, 3.7, 3.7, 1.2), (20.5, 4.3, 4.1, 1.8), (22.5, 4.8, 4.4, 2.3))


def _arm_skin(side: str):
    """Sleeve cloth follows the upper arm to the elbow, then the forearm."""
    def skin(p):
        t = abs(float(p[0]))
        if t < 8.0:
            return (f"upper_arm_{side}", f"clavicle_{side}", 0.5 + 0.5 * (t - 5.2) / 2.8)
        if t < 17.0:
            return f"upper_arm_{side}"
        return (f"upper_arm_{side}", f"forearm_{side}", float(np.clip((19.0 - t) / 2.0, 0.0, 1.0)))
    return skin


def _sleeve(fig: kit.Figure, side: str, sgn: float) -> None:
    """A wide three-quarter sleeve that hangs open below the elbow (a bell, lower at the cuff),
    with a dark lining inside the bell."""
    skin = _arm_skin(side)
    rings = [fig.ring((sgn * t, 58.0 - drop, 0.0), rz, ry, i / (len(_SLEEVE) - 1), skin)
             for i, (t, ry, rz, drop) in enumerate(_SLEEVE)]
    fig.tube(rings, 10, (sgn, 0, 0), (0, 1, 0), "sleeve")
    n = fig.pick(10, 7, 5)
    rows = []
    for t, ry, rz, drop in _SLEEVE[-3:]:
        pts = [(sgn * t, 58.0 - drop + (ry - 0.15) * math.cos(2 * math.pi * k / n),
                (rz - 0.15) * math.sin(2 * math.pi * k / n)) for k in range(n)]
        rows.append(((t - 18.0) / 4.5, pts))
    fig.grid(rows, "lining", skin, back_rect="lining", closed=True, upto=1)


def _jacket(fig: kit.Figure) -> None:
    fig.shell("torso", 48.6, 58.6, "cloak", offset=lambda s: 0.55 + 0.5 * s * s, sides=14)
    for side, sgn in fig.sides:
        _sleeve(fig, side, sgn)


def _waist(fig: kit.Figure) -> None:
    """The tunic's split hem over the trousers, the sash with its knot and ends, the chime."""
    fig.skirt([(42.0, 5.6, 4.2, 0.1), (38.5, 8.2, 6.1, 0.0), (34.5, 9.4, 7.2, 0.0)],
              hem=lambda az: 4.5 * abs(math.cos(math.radians(az))) ** 6, columns=16)
    fig.shell("torso", 40.2, 45.4, "sash", offset=lambda s: 0.75 + 1.45 * s * s, sides=14)
    knot = np.array(_SASH[0])
    fig.ball(knot, 1.35, "sash_dark", "pelvis", sides=8, squash=(0.8, 1.0, 1.0))
    skin = fig.chain_skin("pelvis", "sash")
    for k, (dx, dz, low) in enumerate(((0.0, 0.0, 0.0), (1.2, -0.9, 3.0))):
        end = np.array(_SASH[1]) + (dx, low, dz)
        path = [knot + (0.3, -0.6, 0.6), (knot + end) / 2 + (0.6 + dx * 0.5, 0, 0.4), end]
        fig.sweep(path, [(0.9, 0.2), (1.3, 0.2), (1.4, 0.2)], "sash" if k == 0 else "sash_dark", skin, sides=4,
                  up=(1, 0, 0), upto=1)
    _charm(fig)


def _charm(fig: kit.Figure) -> None:
    """A glass wind chime on a cord, with a paper strip that catches the wind."""
    top, tip = np.array(_CHARM[0]), np.array(_CHARM[1])
    bell = top + (tip - top) * 0.45
    with fig.no_outline():
        fig.sweep([top, bell + (0, 0.9, 0)], (0.12, 0.12), "string", "charm", sides=3, upto=0)
    fig.ball(bell, 0.95, "glass", "charm", sides=8, squash=(1.0, 0.85, 1.0), upto=1)
    fig.ball(bell + (0, 0.75, 0), 0.4, "gold", "charm", sides=6, upto=0)
    fig.sweep([bell - (0, 0.6, 0), tip], [(0.55, 0.06), (0.6, 0.06)], "paper", "charm", sides=4, up=(0, 0, 1),
              upto=0)


def _legs(fig: kit.Figure) -> None:
    """Puffy trousers gathered at the calf, a mint cuff, bangles on the forearms."""
    knots = ([0.0, 0.25, 0.5, 0.65, 0.8, 0.92, 1.0], [1.0, 1.9, 2.2, 1.9, 1.4, 0.9, 0.35])
    for side, _ in fig.sides:
        fig.shell(f"leg_{side}", 8.0, 37.6, "extra_a", offset=lambda s: float(np.interp(s, *knots)), sides=11)
        fig.shell(f"leg_{side}", 7.4, 8.8, "mint", offset=0.55, sides=10, upto=1)
        fig.shell(f"arm_{side}", 25.0, 25.9, "gold", offset=0.3, sides=8, upto=0)
    fig.shell("torso", 33.2, 40.4, "extra_a", offset=lambda s: 0.5 + 0.6 * s, sides=14, upto=1)


def build(fig: kit.Figure) -> None:
    fig.body()
    _hair(fig)
    _scarf(fig)
    _jacket(fig)
    _waist(fig)
    _legs(fig)


# --------------------------------------------------------------------------- texture

def _paint_face(canvas: P.Canvas) -> None:
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=IRIS,
                                iris_dark=(168, 118, 36), iris_light=(255, 240, 170), eye_shape="round",
                                eye_size=1.12, lash=(36, 70, 76), brow="raised", brow_colour=HAIR_DARK,
                                mouth="line", blush=0.95, hairline=3.9))
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    img = canvas.px("face")
    tilt = Y + 0.12 * X + 1.12                     # a plaster across the bridge of the nose
    img = P.mix(img, (150, 110, 100), (np.abs(X) < 0.92) & (np.abs(tilt) < 0.27))
    img = P.mix(img, (252, 232, 204), (np.abs(X) < 0.84) & (np.abs(tilt) < 0.2))
    img = P.mix(img, (228, 190, 160), (np.abs(X) < 0.24) & (np.abs(tilt) < 0.2))
    x = X / 0.78                                   # a wide open grin: a D-shaped mouth, a pink tongue
    depth = 0.72 * np.sqrt(np.clip(1.0 - x * x, 0.0, 1.0))
    top = -2.3 - 0.1 * (1.0 - x * x)
    mouth = (np.abs(x) < 1.0) & (Y < top) & (Y > top - depth)
    img = P.mix(img, (60, 30, 44), (np.abs(x) < 1.08) & (Y < top + 0.07) & (Y > top - depth - 0.07))
    img = P.mix(img, (150, 50, 70), mouth)
    img = P.mix(img, (240, 128, 140), mouth & (Y < top - depth * 0.55) & (np.hypot(x, 0) < 0.8))
    img = P.mix(img, (255, 255, 255), mouth & (Y > top - 0.12) & (np.abs(x) < 0.7))
    canvas.px("face")[...] = img


def _paint_hair(canvas: P.Canvas, rng) -> None:
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, name="extra_b", ring=0.0, streaks=6, rng=rng)
    u, v = canvas.uv("extra_b")                    # the tails: ribbon wound round, pale tips
    img = P.mix(canvas.px("extra_b"), HAIR_LIGHT, P.band(v, 0.78, 0.88))
    img = P.mix(img, HAIR_TIP, P.band(v, 0.88, 1.0))
    canvas.px("extra_b")[...] = img
    wrap = P.band((v * 7.0 - u) % 1.0, 0.0, 0.2) * P.band(v, 0.04, 0.72)
    canvas.set_team("extra_b", wrap, keep_shading=False)
    u, v = canvas.uv("extra_c")                    # feathers: white vane, mint tip, grey root
    feather = P.steps(v, [WHITE, WHITE, WHITE, WHITE, MINT, MINT_SH])
    canvas.put("extra_c", P.mix(feather, WHITE_SH, P.band(np.abs(u - 0.5), 0.38, 0.5)))


def _team_cloth(canvas: P.Canvas, name: str, rng, count: int) -> None:
    u, v = canvas.uv(name)
    cloth = P.mix(P.flat(u, (220, 220, 220)), TEAM_SHADE, P.folds(rng, u, v, count, depth=0.9))
    canvas.put(name, cloth)
    canvas.set_team(name, np.ones_like(u))


def _paint_scarf(canvas: P.Canvas, rng) -> None:
    _team_cloth(canvas, "brim", rng, 10)
    _team_cloth(canvas, "headgear", rng, 3)
    u, v = canvas.uv("headgear")                   # white bands and a fringe at the ends
    trim = P.band(v, 0.86, 0.885) + P.band(v, 0.9, 0.91)
    fringe = P.band(v, 0.95, 1.0) * P.stripes(u, 12, 0.6)
    canvas.px("headgear")[...] = P.mix(canvas.px("headgear"), WHITE, trim + fringe)
    canvas.masks("headgear")[..., 2] *= 1.0 - np.clip(trim + fringe, 0.0, 1.0)


def _paint_jacket(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("cloak")
    opening = P.band(np.abs(u - 0.5), 0.0, 0.07 + 0.1 * v)
    trim = P.band(np.abs(u - 0.5), 0.07 + 0.1 * v, 0.1 + 0.1 * v) + P.band(v, 0.86, 1.0)
    _team_cloth(canvas, "cloak", rng, 8)
    img = P.mix(canvas.px("cloak"), WHITE, trim)
    img = P.mix(img, GOLD, P.band(v, 0.86, 0.9))
    img = P.mix(img, WHITE, opening)
    img = P.mix(img, GOLD, P.segment(u, v, (0.44, 0.0), (0.56, 1.0), 0.012, canvas.aspect("cloak")) * opening)
    canvas.px("cloak")[...] = img
    canvas.masks("cloak")[..., 2] *= 1.0 - np.clip(trim + opening, 0.0, 1.0)
    _team_cloth(canvas, "sleeve", rng, 6)
    u, v = canvas.uv("sleeve")
    cuff = P.band(v, 0.84, 1.0)
    img = P.mix(canvas.px("sleeve"), WHITE, cuff)
    img = P.mix(img, GOLD, P.band(v, 0.84, 0.87))
    canvas.px("sleeve")[...] = img
    canvas.masks("sleeve")[..., 2] *= 1.0 - cuff


def _paint_clothes(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("torso")                      # the body: a white wrap tunic
    tunic = P.mix(P.flat(u, WHITE), WHITE_SH, P.band(np.abs(u - 0.5), 0.36, 0.5))
    tunic = P.mix(tunic, GOLD, P.segment(u, v, (0.38, 0.05), (0.6, 0.5), 0.02, canvas.aspect("torso")))
    tunic = P.mix(tunic, GREY, P.band(v, 0.74, 1.0))
    canvas.put("torso", tunic)
    u, v = canvas.uv("skirt")                      # the tunic's hem, gold edge
    hem = P.mix(P.flat(u, WHITE), WHITE_SH, P.folds(rng, u, v, 10))
    canvas.put("skirt", P.mix(hem, GOLD, P.band(v, 0.9, 0.95)))
    u, v = canvas.uv("extra_a")                    # trousers: soft grey, gathered folds
    trousers = P.mix(P.flat(u, GREY), GREY_SH, P.folds(rng, u, 1.0 - v, 9, depth=0.6))
    trousers = P.mix(trousers, GREY_SH, P.folds(rng, u, v, 9, depth=0.25))
    canvas.put("extra_a", trousers)


def _paint_limbs(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    u, v = canvas.uv("leg")                        # the calf wrapped in white bands
    wraps = P.mix(P.flat(u, WHITE), WHITE_SH, P.band((v * 18.0 + u * 2.0) % 1.0, 0.0, 0.18))
    canvas.px("leg")[...] = P.mix(P.flat(u, GREY), wraps, P.band(v, 0.8, 1.0))
    u, v = canvas.uv("foot")                       # light wrapped shoes, mint straps
    shoe = P.mix(P.flat(u, WHITE), MINT, P.band((v * 5.0 + np.abs(u - 0.5) * 6.0) % 1.0, 0.0, 0.22))
    canvas.put("foot", P.mix(shoe, GREY_SH, P.band(np.abs(u - 0.5), 0.4, 0.5)))


def paint(canvas: P.Canvas, rng) -> None:
    _paint_limbs(canvas)
    _paint_face(canvas)
    _paint_hair(canvas, rng)
    _paint_scarf(canvas, rng)
    _paint_jacket(canvas, rng)
    _paint_clothes(canvas, rng)
