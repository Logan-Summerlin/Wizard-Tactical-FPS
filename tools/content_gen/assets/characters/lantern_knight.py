"""Lantern Knight: the battle-mage captain of the Lantern Wardens (defenders). Upright,
earnest, first through the door; she takes her oath very seriously. Warden scheme
(paint.WARDENS): white-and-gold plate over white cloth, the team's sky blue on the tabard
panels, the half-cape and the sleeves, golden blonde hair. She carries a lance.

Golden blonde hair with a blunt fringe and two side locks, gathered into a high ponytail that
streams out behind from under a winged circlet and swings (a chain of three joints), tied with a
team-colour ribbon. Sharp teal eyes, stern brows, a set mouth, a small scar on her left cheek.
Light plate in white enamel edged with gold: a shaped breastplate, a high gorget, big layered
pauldrons that stand off the shoulders with a raised neck guard, vambraces with flared gauntlet
cuffs, greaves with knee cops and sabatons. Over a white pleated underskirt hang a front and a
back tabard panel in the team colour carrying her order's lantern emblem, with riveted tassets
at the hips; a team-colour half-cape hangs off her left shoulder and swings, and a pale-gold
glowing lantern hangs on a hook and a short chain at her right hip and swings.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import kit
from . import paint as P
from .rig import Dangle

NAME = "lantern_knight"
TEAM = "wardens"
TITLE = "Lantern Knight"
BLURB = "The Wardens' battle-mage captain: plate, oath and a lantern that never goes out."
FOCUS = "lance"

BUILD = kit.Build(bust=0.95, waist=0.98, hips=1.0, shoulders=1.02, head=1.02)

HAIR, HAIR_DARK, HAIR_LIGHT = (250, 214, 122), (204, 156, 88), (255, 246, 206)
SKIN, SKIN_SHADE = (255, 230, 212), (236, 188, 172)
STEEL, STEEL_DARK, STEEL_LIGHT = P.WARDENS.metal, P.WARDENS.metal_shade, (252, 252, 255)   # white enamel
GOLD, GOLD_DARK = P.WARDENS.trim, P.WARDENS.trim_shade
CLOTH, CLOTH_SHADE = P.WARDENS.cloth, P.WARDENS.cloth_shade
WHITE, WHITE_SHADE = (246, 244, 238), (204, 204, 220)
GLOW = (255, 238, 176)
IRIS = (52, 178, 168)

SWATCHES = {
    "gold": P.Swatch(GOLD, spec=0.7),
    "steel": P.Swatch(STEEL, spec=0.7),
    "cloth": CLOTH,
    "leather": (214, 194, 156),
    "ribbon": P.Swatch((0, 0, 0), team=True),
    "glow": P.Swatch(GLOW, illum=1.0),
}

# Her own joints: the ponytail (three), the half-cape (two), the lantern and the back tabard panel.
PONY = ((0.0, 71.8, -4.6), (0.0, 71.2, -10.8), (0.0, 59.0, -12.8), (0.0, 45.0, -11.0))
CAPE_TOP, CAPE_MID, CAPE_TIP = (3.5, 59.0, -5.0), (4.2, 48.5, -6.6), (5.0, 37.5, -7.2)
LANTERN_HOOK, LANTERN_CENTRE = (-7.6, 39.6, -6.8), (-7.7, 33.6, -7.0)
TABARD_TOP, TABARD_TIP = (0.0, 40.0, -6.4), (0.0, 19.0, -9.0)

JOINTS = [
    ("pony", "head", PONY[0], Dangle(stiffness=70.0, damping=6.0, hang=0.45, limit=35.0)),
    ("pony2", "pony", PONY[1], Dangle(stiffness=45.0, damping=4.5, hang=0.85, limit=50.0)),
    ("pony3", "pony2", PONY[2], Dangle(tip=PONY[3], stiffness=35.0, damping=4.0, hang=0.9, limit=55.0)),
    ("cape", "chest", CAPE_TOP, Dangle(stiffness=70.0, damping=6.0, hang=0.6, limit=40.0)),
    ("cape2", "cape", CAPE_MID, Dangle(tip=CAPE_TIP, stiffness=50.0, damping=5.0, hang=0.8, limit=45.0)),
    ("lantern", "pelvis", LANTERN_HOOK, Dangle(tip=LANTERN_CENTRE, stiffness=80.0, damping=5.0, hang=0.8,
                                               limit=40.0, radius=1.2)),
    ("tabard", "pelvis", TABARD_TOP, Dangle(tip=TABARD_TIP, stiffness=90.0, damping=7.0, hang=0.7, limit=70.0,
                                            radius=1.0)),
]

# Upright: chest out, chin a little up.
STANCE = {"chest": Q.rx(-3.0), "head": Q.rx(-2.0)}

# The navy underskirt: (height, half-width, half-depth, z of the centre).
UNDERSKIRT = ((42.6, 5.7, 4.3, 0.2), (38.0, 7.7, 5.8, 0.0), (33.0, 8.7, 6.7, 0.0), (27.0, 9.7, 7.5, 0.0))


def _skirt_at(y: float) -> tuple:
    """(half-width, half-depth, z) of the underskirt at height y (held below its hem)."""
    ys = [r[0] for r in UNDERSKIRT][::-1]
    return tuple(float(np.interp(y, ys, [r[k] for r in UNDERSKIRT][::-1])) for k in (1, 2, 3))


# --------------------------------------------------------------------------- hair and circlet

def _fringe(fig: kit.Figure) -> None:
    """A blunt fringe cut level at the brows, two short side locks framing the face."""
    for k, az in enumerate((-46, -31, -16, 0, 16, 31, 46)):
        if fig.lod == 2 and k % 2:
            continue
        tip_y = 67.7 + 0.0003 * az * az - 0.35 * (k % 2)
        path = [fig.head_point(az * 0.8, 71.6, 0.45), fig.head_point(az, 70.2, 0.8), fig.head_point(az, 68.9, 0.65),
                fig.head_point(az * 1.02, tip_y, 0.45)]
        fig.sweep(path, [(1.1, 0.25), (1.45, 0.38), (1.3, 0.32), (0.55, 0.15)], "hair", "head", sides=4,
                  v=(0.3, 0.95))
    for az in (-23, 23):                                        # two pointed strands between the cut ones
        path = [fig.head_point(az * 0.8, 71.4, 0.7), fig.head_point(az, 69.6, 1.25), fig.head_point(az, 67.2, 0.95)]
        fig.lock(path, 1.8, 0.6, "head", root=0.8, upto=0)
    for side, sgn in fig.sides:
        path = [fig.head_point(sgn * 60, 70.2, 0.6), fig.head_point(sgn * 66, 67.0, 1.0),
                fig.head_point(sgn * 62, 64.0, 1.1), fig.head_point(sgn * 56, 61.0, 0.9)]
        fig.lock(path, 2.2, 1.1, "head", up=(sgn, 0, 0.4), root=0.8)


def _ponytail(fig: kit.Figure) -> None:
    skin = fig.chain_skin("head", "pony", "pony2", "pony3")
    tie = np.array(PONY[0])
    main = [tie + (0, -0.2, 0.8), tie, (0.0, 73.0, -7.4), (0.0, 71.4, -10.8), (0.0, 66.5, -12.6),
            (0.0, 59.0, -13.1), (0.0, 51.5, -12.3), PONY[3]]
    fig.lock(main, 8.0, 4.2, skin, sides=6, up=(0, 1, 0), root=0.55, v=(0.05, 1.0))
    for sgn in (1.0, -1.0):                                     # two flanking locks for a chunky, layered tail
        path = [tie + (sgn * 0.6, 0.2, -0.2), (sgn * 1.8, 72.6, -7.8), (sgn * 2.6, 69.5, -11.0),
                (sgn * 3.0, 62.0, -12.2), (sgn * 2.4, 53.0, -11.6)]
        fig.lock(path, 3.6, 2.4, skin, sides=5, up=(0, 1, 0), root=0.6, v=(0.1, 1.0), upto=1)
    fig.ball(tie + (0, 0.1, -0.3), 1.2, "ribbon", "head", sides=6, upto=1)
    for sgn in (1.0, -1.0):                                     # ribbon tails
        path = [tie + (sgn * 0.8, 0.0, -0.4), tie + (sgn * 2.6, -1.8, -1.6), tie + (sgn * 3.0, -4.6, -2.6)]
        fig.lock(path, 1.8, 0.35, skin, rect="ribbon", sides=4, up=(0, 0, -1), root=0.8, upto=1)


def _circlet(fig: kit.Figure) -> None:
    """A steel-and-gold circlet over the fringe roots, a glowing crest gem, two small wings."""
    ring = [fig.head_point(az, 70.5 + 0.7 * math.cos(math.radians(az)), 0.75) for az in range(0, 361, 40)]
    fig.sweep(ring, (0.5, 0.22), "gold", "head", sides=4, up=(0, 0, 1), cap_start=False, cap_end=False)
    fig.gem(fig.head_point(0, 71.8, 1.05), 0.6, "glow", "head", axis=(0, 1, 0), length=1.7)
    for _, sgn in fig.sides:
        root = fig.head_point(sgn * 86, 70.9, 0.95)
        for k, (dy, dz, w) in enumerate(((6.4, -3.4, 2.2), (4.4, -5.8, 1.9), (2.0, -7.2, 1.6))):
            mid = root + (sgn * 1.5, dy * 0.5, dz * 0.4)
            tip = root + (sgn * 2.6, dy, dz)
            fig.lock([root, mid, tip], w, 0.35, "head", rect="brim", sides=4, up=(sgn * 0.8, 0, 0.6), root=0.45,
                     v=(0.0, 1.0), upto=1 if k else 2)


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.55, hairline=71.0, temple=58.0, ear=72.0, nape=64.0)
    _fringe(fig)
    _ponytail(fig)
    _circlet(fig)


# --------------------------------------------------------------------------- armour

def _arc_lame(fig, sgn, x, r, half, th, rect, skin, thick=0.26, n=8, upto=2) -> None:
    """A curved plate around the arm axis at distance x: from angle th[0] to th[1] (0 = up,
    + = front), r inches from the axis, `half` inches wide along the arm."""
    path = []
    for i in range(n):
        a = math.radians(th[0] + (th[1] - th[0]) * i / (n - 1))
        path.append((sgn * x, kit.SHOULDER_Y + r * math.cos(a), r * math.sin(a)))
    a0 = math.radians(th[0])
    fig.sweep(path, (half, thick), rect, skin, sides=4, up=(0.0, math.cos(a0), math.sin(a0)), upto=upto)


def _pauldrons(fig: kit.Figure) -> None:
    for side, sgn in fig.sides:
        skin = (f"upper_arm_{side}", f"clavicle_{side}", 0.75)
        _arc_lame(fig, sgn, 11.3, 3.6, 1.0, (-95, 95), "extra_b", skin, upto=1)
        _arc_lame(fig, sgn, 9.5, 4.1, 1.2, (-105, 105), "extra_b", skin)
        _arc_lame(fig, sgn, 6.8, 4.6, 1.85, (-120, 120), "extra_b", skin, thick=0.32)
        _arc_lame(fig, sgn, 5.0, 5.4, 0.24, (-62, 62), "extra_b", skin, thick=1.05, n=6)    # neck guard
        fig.ball((sgn * 6.8, kit.SHOULDER_Y + 5.0, 0.0), 0.5, "gold", skin, sides=6, upto=0)


def _gorget(fig: kit.Figure) -> None:
    rings = [fig.ring((0, 56.8, 0.3), 6.8, 4.0, 0.0, "chest"), fig.ring((0, 59.0, 0.1), 4.4, 3.6, 0.4, "chest"),
             fig.ring((0, 60.4, 0.15), 2.5, 2.4, 0.7, ("chest", "neck", 0.5)),
             fig.ring((0, 62.0, 0.3), 2.25, 2.25, 1.0, "neck")]
    fig.tube(rings, 14, (0, 1, 0), (0, 0, 1), "steel", cap_end="cloth")
    fig.tube([fig.ring((0, 61.6, 0.3), 2.32, 2.32, 0.0, "neck"), fig.ring((0, 62.1, 0.3), 2.32, 2.32, 1.0, "neck")],
             14, (0, 1, 0), (0, 0, 1), "gold", upto=1)


def _limbs(fig: kit.Figure) -> None:
    for side, sgn in fig.sides:
        fig.shell(f"arm_{side}", 20.2, 28.6, "sleeve", offset=lambda s: 0.28 + 0.55 * s ** 3, sides=8,
                  cap_hi="steel")                                                          # vambrace, flared cuff
        fig.ball((sgn * 18.6, kit.SHOULDER_Y, -0.9), 1.35, "steel", (f"upper_arm_{side}", f"forearm_{side}", 0.5),
                 sides=6, squash=(1.0, 1.0, 0.8), upto=0)                                  # elbow cop
        fig.shell(f"leg_{side}", 4.0, 19.4, "sleeve", offset=lambda s: 0.32 + 0.15 * s, sides=9)   # greave
        fig.ball((sgn * 4.0, 20.6, 1.4), 1.9, "steel", (f"shin_{side}", f"thigh_{side}", 0.5), sides=6,
                 squash=(1.05, 1.15, 0.75))                                                # knee cop


def _torso(fig: kit.Figure) -> None:
    fig.shell("torso", 42.4, 57.2, "extra_a", offset=lambda s: 0.45 + 0.15 * s, sides=16)   # breastplate
    fig.shell("torso", 40.6, 43.0, "leather", offset=1.45, sides=14)                       # belt
    fig.box((0.0, 41.8, 6.55), (1.1, 0.9, 0.25), "gold", "pelvis", upto=1)                # buckle
    _gorget(fig)
    _pauldrons(fig)


# --------------------------------------------------------------------------- skirt, tabard, tassets

def _tabard(fig: kit.Figure, front: bool) -> None:
    """A team-colour panel hanging from the belt to below the knees, front or back."""
    sgn_z = 1.0 if front else -1.0
    rows = []
    heights = (41.4, 37.0, 32.0, 27.0, 22.0, 17.0)
    for i, y in enumerate(heights):
        s = i / (len(heights) - 1)
        rs, rf, zc = _skirt_at(y)
        hw = 5.0 + 1.4 * s
        flare = 0.25 + 1.8 * s * s
        points = []
        for k in range(7):
            x = hw * (-1.0 + 2.0 * k / 6) * sgn_z
            yy = y + (1.6 * abs(x) / hw if i == len(heights) - 1 else 0.0)
            z = zc + sgn_z * (rf * math.sqrt(max(0.0, 1.0 - (x / (rs + 0.3)) ** 2)) + flare)
            points.append((x, yy, z))
        rows.append((s, points))
    u = (0.0, 0.5) if front else (0.5, 1.0)
    skin = fig.leg_skin(17.0, blend=5.0) if front else fig.chain_skin("pelvis", "tabard")
    with fig.no_outline():                                      # its hull would show between the legs
        fig.grid(rows, "skirt", skin, outward=(0.0, 30.0, 0.0), u=u)


def _tassets(fig: kit.Figure) -> None:
    """Two overlapping riveted plates on each hip."""
    skin = fig.leg_skin(27.0)
    for _, sgn in fig.sides:
        for k, (top, bottom, off) in enumerate(((42.2, 35.6, 0.65), (37.0, 30.4, 1.05))):
            rows = []
            for i in range(3):
                s = i / 2
                y = top + (bottom - top) * s
                rs, rf, zc = _skirt_at(y)
                points = []
                for j in range(5):
                    az = math.radians(sgn * (48 + 76 * j / 4))
                    o = off + 0.5 * s
                    points.append(((rs + o) * math.sin(az), y, zc + (rf + o) * math.cos(az)))
                rows.append((s, points))
            fig.grid(rows, "extra_c", skin, outward=(0.0, top, 0.0), u=(0.0, 1.0) if sgn > 0 else (1.0, 0.0),
                     upto=2 if k else 1)


def _skirt(fig: kit.Figure) -> None:
    fig.skirt(UNDERSKIRT, rect="headgear", columns=20, under="cloth", hem=lambda az: 0.5 * abs(math.sin(math.radians(az * 5))))
    _tabard(fig, True)
    _tabard(fig, False)
    _tassets(fig)


# --------------------------------------------------------------------------- half-cape and lantern

def _envelope(y: float) -> tuple:
    """(half-width, half-depth, z) of what the cape must clear at height y."""
    if y >= 43.4:
        rs, rf, zc = _torso_radius(y)
        return rs + 0.6, rf + 0.6, zc
    rs, rf, zc = _skirt_at(y)
    return rs + 1.4, rf + 1.4, zc


def _torso_radius(y: float) -> tuple:
    row = kit._lerp_rows(kit.TORSO, y)
    return row[1], row[2], row[3]


def _cape(fig: kit.Figure) -> None:
    """A half-cape off the left shoulder, hanging behind with a slanted hem."""
    top = ((8.4, 60.4), (-3.0, 59.2))
    hem = ((9.6, 28.5), (-5.4, 37.5))
    rows, n_rows, n_cols = [], 6, 7
    for i in range(n_rows):
        s = i / (n_rows - 1)
        points = []
        for k in range(n_cols):
            t = k / (n_cols - 1)
            x = (top[0][0] + (top[1][0] - top[0][0]) * t) * (1 - s) + (hem[0][0] + (hem[1][0] - hem[0][0]) * t) * s
            y = (top[0][1] + (top[1][1] - top[0][1]) * t) * (1 - s) + (hem[0][1] + (hem[1][1] - hem[0][1]) * t) * s
            rs, rf, zc = _envelope(y)
            depth = rf * math.sqrt(max(0.04, 1.0 - (x / rs) ** 2))
            z = min(zc - depth - 1.0 - 0.6 * s, -3.2)
            points.append((x, y, z))
        rows.append((s, points))
    skin = fig.chain_skin("chest", "cape", "cape2")
    fig.grid(rows, "cloak", skin, outward=(2.0, 48.0, 0.0), back_rect="cloak")
    fig.disc((7.4, 60.8, -3.2), 0.0, 0.9, "gold", "chest", normal=(0.3, 0.6, -0.75), sides=8, upto=1)   # clasp


def _lantern(fig: kit.Figure) -> None:
    skin = "lantern"
    hook, c = np.array(LANTERN_HOOK), np.array(LANTERN_CENTRE)
    fig.sweep([fig.torso_point(-135, 41.6, 1.4), (-6.6, 41.4, -5.9), hook + (0, 0.4, 0), hook],
              (0.22, 0.22), "gold", "pelvis", sides=4, upto=1)                     # hook off the belt
    with fig.no_outline():
        fig.sweep([hook, c + (0, 3.4, 0)], (0.1, 0.1), "steel", skin, sides=3, upto=1)    # chain
    fig.sweep([c + (0, 3.9, 0), c + (0, 3.1, 0), c + (0, 2.4, 0)], [(0.0, 0.0), (0.7, 0.7), (1.35, 1.35)], "gold",
              skin, sides=6)                                                            # roof
    fig.sweep([c + (0, 2.4, 0), c + (0, 0.0, 0), c + (0, -2.2, 0)], [(1.05, 1.05), (1.25, 1.25), (1.05, 1.05)],
              "glow", skin, sides=6)                                                    # glass
    fig.sweep([c + (0, -2.2, 0), c + (0, -2.8, 0), c + (0, -3.2, 0)], [(1.35, 1.35), (1.3, 1.3), (0.6, 0.6)],
              "gold", skin, sides=6)                                                    # base
    for k in range(3):                                                                  # cage bars
        a = math.radians(60 + 120 * k)
        off = np.array([1.2 * math.sin(a), 0.0, 1.2 * math.cos(a)])
        fig.sweep([c + off + (0, 2.4, 0), c + off + (0, -2.2, 0)], (0.16, 0.16), "gold", skin, sides=3,
                  cap_start=False, cap_end=False, upto=0)
    ring = [c + (0.55 * math.sin(math.radians(a)), 4.4 + 0.55 * math.cos(math.radians(a)), 0) for a in
            range(0, 361, 60)]
    fig.sweep(ring, (0.13, 0.13), "gold", skin, sides=3, up=(0, 0, 1), cap_start=False, cap_end=False, upto=0)


def _body(fig: kit.Figure) -> None:
    """The body where it shows: the plate hides the chest, the vambraces the forearms, the
    greaves the shins."""
    fig.torso(lo=33.2, hi=43.4)
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.arm(side, hi=21.0)
        fig.hand(side)
        fig.leg(side, lo=18.0)
        fig.foot(side)


def build(fig: kit.Figure) -> None:
    _body(fig)
    _hair(fig)
    _torso(fig)
    _limbs(fig)
    _skirt(fig)
    _cape(fig)
    _lantern(fig)


# --------------------------------------------------------------------------- texture

def _metal(u, v, base=STEEL, dark=STEEL_DARK, light=STEEL_LIGHT):
    """Cel-shaded polished steel: a dark side band and a bright streak."""
    img = P.mix(P.flat(u, base), dark, P.band(np.abs(u - 0.5), 0.3, 0.5))
    return P.mix(img, light, P.band(u, 0.4, 0.46))


def _emblem(X, Y):
    """The order's lantern in panel inches (X across, Y down from the panel top): (frame, light)."""
    ring = np.abs(np.hypot(X, (Y - 3.2)) - 0.8) < 0.22
    roof = (Y > 4.0) & (Y < 5.2) & (np.abs(X) < 1.9 * (Y - 4.0) / 1.2 + 0.15)
    body = (Y >= 5.2) & (Y < 8.8) & (np.abs(X) < 1.35 + 0.1 * (Y - 5.2))
    window = (Y >= 5.6) & (Y < 8.4) & (np.abs(X) < 0.95 + 0.1 * (Y - 5.2)) & (np.abs(X) > 0.12)
    base = (Y >= 8.8) & (Y < 9.5) & (np.abs(X) < 2.0)
    flame = (np.hypot(X / 0.55, (Y - 7.3) / 0.85) < 1.0) | ((Y < 7.3) & (Y > 5.9) & (np.abs(X) < 0.5 * (Y - 5.9) / 1.4))
    rays = np.zeros_like(X, bool)
    for ang in (-60, -30, 0, 30, 60, 120, 150, 180, 210, 240):
        a = math.radians(ang)
        d = X * math.sin(a) - (Y - 7.0) * math.cos(a)
        along = X * math.cos(a) + (Y - 7.0) * math.sin(a)
        rays |= (np.abs(along) < 0.14) & (d > 3.3) & (d < 4.3)
    frame = ring | roof | (body & ~window) | base | rays
    return frame.astype(np.float32), (window & ~flame).astype(np.float32), (window & flame).astype(np.float32)


def _paint_tabard(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("skirt")
    local = np.where(u < 0.5, u, u - 0.5) * 2.0                 # 0..1 across one panel
    X, Y = (local - 0.5) * 10.0, v * 23.0
    img = P.mix(P.flat(u, (220, 220, 220)), (168, 168, 176), P.folds(rng, u, v, 8, depth=0.6, wobble=0.3))
    border = (np.abs(X) > 4.25) | (v > 0.9)
    img = P.mix(img, GOLD, border)
    img = P.mix(img, WHITE, ((np.abs(X) > 3.7) & (np.abs(X) < 3.95)) | ((v > 0.855) & (v < 0.875)))
    frame, glass, flame = _emblem(X, Y)
    img = P.mix(img, GOLD, frame)
    img = P.mix(img, WHITE, glass)
    img = P.mix(img, GLOW, flame)
    canvas.put("skirt", img, spec=0.05)
    canvas.set_spec("skirt", np.maximum(border, frame), 0.5)
    canvas.set_glow("skirt", flame, 0.6)
    cloth = 1.0 - np.clip(border + frame + glass + flame
                          + (((np.abs(X) > 3.7) & (np.abs(X) < 3.95)) | ((v > 0.855) & (v < 0.875))), 0, 1)
    canvas.set_team("skirt", cloth)


def _paint_armour(canvas: P.Canvas) -> None:
    u, v = canvas.uv("extra_a")                                         # breastplate
    X, Y = (u - 0.5) * 4.0, v                                          # X ~ radians round the front
    img = P.mix(P.flat(u, STEEL), STEEL_DARK, P.band(np.abs(X), 1.05, 2.0))
    img = P.mix(img, STEEL_LIGHT, (np.abs(X + 0.62 - 0.25 * Y) < 0.05) & (Y > 0.12) & (Y < 0.5))
    plackart = Y > 0.62 + 0.25 * np.abs(X)                              # a pointed lower plate
    img = P.mix(img, STEEL_DARK, plackart & (np.abs(X) > 0.75))
    img = P.mix(img, GOLD, np.abs(Y - (0.62 + 0.25 * np.abs(X))) < 0.022)
    img = P.mix(img, GOLD, P.band(v, 0.0, 0.05) + P.band(v, 0.94, 1.0))
    frame, glass, flame = _emblem(X * 5.0, Y * 18.0 - 0.6)          # the lantern in gold on the chest
    img = P.mix(img, GOLD, frame)
    img = P.mix(img, STEEL_LIGHT, glass)
    img = P.mix(img, GLOW, flame)
    canvas.put("extra_a", img, spec=0.7)
    canvas.set_glow("extra_a", flame, 0.5)
    u, v = canvas.uv("extra_b")                                         # pauldron lames: gold edges, rivets
    img = _metal(u, v)
    edge = P.band(np.abs(u - 0.25), 0.0, 0.07) + P.band(np.abs(u - 0.75), 0.0, 0.07)
    img = P.mix(img, GOLD, np.clip(edge, 0, 1))
    rivets = sum(P.disc(u, v, 0.5, c, 0.035, 0.05) for c in (0.12, 0.5, 0.88))
    img = P.mix(img, GOLD_DARK, rivets)
    canvas.put("extra_b", img, spec=0.75)
    u, v = canvas.uv("extra_c")                                         # tassets
    img = P.mix(P.flat(u, STEEL), STEEL_DARK, P.band(v, 0.55, 0.85))
    img = P.mix(img, GOLD, P.band(v, 0.85, 1.0) + P.band(np.abs(u - 0.5), 0.45, 0.5))
    img = P.mix(img, GOLD_DARK, sum(P.disc(u, v, c, 0.18, 0.04, 0.05) for c in (0.2, 0.5, 0.8)))
    canvas.put("extra_c", img, spec=0.7)
    u, v = canvas.uv("sleeve")                                          # vambraces and greaves
    img = _metal(u, v)
    img = P.mix(img, GOLD, P.band(v, 0.0, 0.07) + P.band(v, 0.93, 1.0) + P.band(np.abs(u - 0.5), 0.0, 0.025))
    canvas.put("sleeve", img, spec=0.7)
    u, v = canvas.uv("brim")                                            # wing feathers: silver, gold quill
    img = P.mix(P.flat(u, STEEL_LIGHT), STEEL, P.band(np.abs(u - 0.5), 0.3, 0.5))
    img = P.mix(img, GOLD, P.band(np.abs(u - 0.5), 0.0, 0.06) * P.band(v, 0.0, 0.8))
    canvas.put("brim", img, spec=0.75)


def _paint_cloth(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("headgear")                                        # navy pleated underskirt
    img = P.mix(P.flat(u, CLOTH), CLOTH_SHADE, P.folds(rng, u, v, 14, depth=0.9))
    img = P.mix(img, (214, 214, 214), P.band(v, 0.7, 0.84))
    img = P.mix(img, GOLD, P.band(v, 0.84, 0.9))
    img = P.mix(img, WHITE, P.band(v, 0.9, 1.0))
    canvas.put("headgear", img)
    canvas.set_team("headgear", P.band(v, 0.7, 0.84))
    u, v = canvas.uv("cloak")                                           # half-cape: team, gold hem
    img = P.mix(P.flat(u, (214, 214, 214)), (160, 160, 168), P.folds(rng, u, v, 6, depth=0.9))
    trim = P.band(v, 0.92, 1.0) + P.band(u, 0.0, 0.05) + P.band(u, 0.95, 1.0)
    img = P.mix(img, GOLD, np.clip(trim, 0, 1))
    canvas.put("cloak", img)
    canvas.set_team("cloak", 1.0 - np.clip(trim, 0, 1))
    u, v = canvas.uv("torso")                                           # navy arming doublet under the plate
    canvas.put("torso", P.flat(u, CLOTH))


def _paint_body(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    P.paint_bands(canvas, "leg", [(0.0, 1.0, CLOTH)])
    u, v = canvas.uv("arm")                                             # sleeves in the order's colour, navy cuff
    img = P.mix(P.flat(u, (214, 214, 214)), (160, 160, 168), P.band(np.abs(u - 0.5), 0.34, 0.5))
    cuff = P.band(v, 0.86, 1.0)
    canvas.put("arm", P.mix(img, CLOTH, cuff))
    canvas.set_team("arm", 1.0 - cuff)
    u, v = canvas.uv("hand")                                            # steel gauntlets, gold knuckles
    img = P.mix(_metal(u, v), STEEL_DARK, P.band(v, 0.55, 1.0) * P.stripes(u, 8, 0.18))
    img = P.mix(img, GOLD, P.band(v, 0.42, 0.5))
    canvas.put("hand", img, spec=0.7)
    u, v = canvas.uv("foot")                                            # sabatons with a gold toe cap
    img = P.mix(_metal(u, v), STEEL_DARK, P.stripes(v, 6, 0.12) * P.band(v, 0.3, 0.75))
    img = P.mix(img, GOLD, P.band(v, 0.78, 1.0) * P.band(np.abs(u - 0.5), 0.0, 0.3))
    img = P.mix(img, (40, 34, 50), P.band(np.abs(u - 0.5), 0.42, 0.5))
    canvas.put("foot", img, spec=0.7)


def paint(canvas: P.Canvas, rng) -> None:
    _paint_body(canvas)
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=IRIS, eye_shape="sharp",
                                eye_size=1.04, brow="stern", brow_colour=(168, 118, 64), mouth="line",
                                lip=(196, 110, 110), blush=0.35, hairline=3.2, marks=("scar_l",)))
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng)
    _paint_armour(canvas)
    _paint_cloth(canvas, rng)
    _paint_tabard(canvas, rng)
