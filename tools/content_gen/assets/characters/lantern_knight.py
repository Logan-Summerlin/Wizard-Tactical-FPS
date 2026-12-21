"""Lantern Knight: the battle-mage captain of the Lantern Wardens (defenders) and the face of
the side. Upright, earnest, first through the door; she takes her oath very seriously and smiles
anyway. Warden scheme (paint.WARDENS): white-enamelled plate edged with gold over white cloth,
the team's sky blue on the tabard, the waist-cape, the shoulder mantle, the sleeves and the hair
ribbon; bright blonde hair. Her own accents: steady teal eyes and the warm glow of her lantern.
She carries a lance.

Bright blonde hair: layered pointed bangs with one long lock between the brows, long side locks
framing her face, short layered locks at the nape and a high ponytail with volume that rises
from the crown and falls to her waist (a chain of three swinging joints), tied with a big
team-colour bow whose tails swing. A winged gold circlet with a glowing crest stone. Steady teal
eyes, level brows, a small determined smile.

White-enamelled plate edged with gold: a shaped cuirass with a raised centre ridge, rolled rims
and her order's lantern on the chest, a gorget, layered pauldrons with a neck guard, couters,
vambraces with flared cuffs, gauntlets, two fauld lames at the waist, riveted tassets on the
hips, cuisses, greaves with knee cops and pointed sabatons. Under it a white pleated underskirt
with a gold hem. Over it a team-colour tabard at the front and a long team-colour waist-cape at
the back (both gold-bordered, with the lantern emblem; the cape swings on two joints), a short
team-colour mantle off her left shoulder with a white roll collar (it swings on two joints), a
white leather sword belt with a gold buckle and a pouch on her left hip, and a glowing
lantern on a chain at her right hip that swings.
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

# Her palette: the Wardens' white, gold and sky blue; bright blonde hair, teal eyes, a warm glow.
HAIR, HAIR_DARK, HAIR_LIGHT = (252, 218, 120), (214, 160, 84), (255, 248, 210)
SKIN, SKIN_SHADE = (255, 230, 212), (238, 190, 174)
STEEL, STEEL_DARK, STEEL_LIGHT = P.WARDENS.metal, P.WARDENS.metal_shade, (252, 252, 255)   # white enamel
GOLD, GOLD_DARK = P.WARDENS.trim, P.WARDENS.trim_shade
CLOTH, CLOTH_SHADE = P.WARDENS.cloth, P.WARDENS.cloth_shade
LEATHER, LEATHER_DARK = (236, 226, 206), (196, 178, 150)
GLOW = (255, 226, 150)
IRIS = (40, 170, 164)
BROW, LIP = (170, 112, 56), (190, 100, 100)

SWATCHES = {
    "gold": P.Swatch(GOLD, spec=0.7),
    "gold_dark": P.Swatch(GOLD_DARK, spec=0.6),
    "steel": P.Swatch(STEEL, spec=0.7),
    "cloth": CLOTH,
    "leather": LEATHER,
    "ribbon": P.Swatch((0, 0, 0), team=True),
    "glow": P.Swatch(GLOW, illum=1.0),
}

# Her own joints: the ponytail (three), the bow's tails, the mantle (two), the lantern and the
# waist-cape (two).
PONY = ((0.0, 72.9, -3.9), (0.0, 72.6, -9.8), (0.0, 62.0, -12.6), (0.0, 46.0, -10.6))
TIE = np.array(PONY[0])
BOW_TIP = (0.0, 66.4, -6.4)
MANTLE_TOP, MANTLE_MID, MANTLE_TIP = (3.6, 59.4, -5.0), (4.4, 51.0, -6.6), (5.0, 41.0, -7.2)
LANTERN_HOOK, LANTERN_CENTRE = (-7.7, 39.0, -6.9), (-7.8, 32.2, -7.1)
WCAPE_TOP, WCAPE_MID, WCAPE_TIP = (0.0, 40.0, -6.6), (0.0, 28.0, -8.6), (0.0, 15.5, -10.0)

JOINTS = [
    ("pony", "head", PONY[0], Dangle(stiffness=70.0, damping=6.0, hang=0.45, limit=35.0)),
    ("pony2", "pony", PONY[1], Dangle(stiffness=45.0, damping=4.5, hang=0.85, limit=50.0)),
    ("pony3", "pony2", PONY[2], Dangle(tip=PONY[3], stiffness=35.0, damping=4.0, hang=0.9, limit=55.0)),
    ("bow", "head", tuple(TIE), Dangle(tip=BOW_TIP, stiffness=45.0, damping=5.0, hang=0.85, limit=50.0,
                                       radius=0.6)),
    ("mantle", "chest", MANTLE_TOP, Dangle(stiffness=70.0, damping=6.0, hang=0.6, limit=35.0)),
    ("mantle2", "mantle", MANTLE_MID, Dangle(tip=MANTLE_TIP, stiffness=55.0, damping=5.0, hang=0.8, limit=40.0)),
    ("lantern", "pelvis", LANTERN_HOOK, Dangle(tip=LANTERN_CENTRE, stiffness=70.0, damping=4.5, hang=0.85,
                                               limit=45.0, radius=1.3)),
    ("wcape", "pelvis", WCAPE_TOP, Dangle(stiffness=90.0, damping=7.0, hang=0.6, limit=55.0, radius=1.0)),
    ("wcape2", "wcape", WCAPE_MID, Dangle(tip=WCAPE_TIP, stiffness=60.0, damping=6.0, hang=0.8, limit=45.0,
                                          radius=1.0)),
]

# Upright: chest out, chin a little up.
STANCE = {"chest": Q.rx(-3.0), "head": Q.rx(-2.0)}

# The white underskirt: (height, half-width, half-depth, z of the centre).
UNDERSKIRT = ((42.6, 5.7, 4.3, 0.2), (38.0, 7.7, 5.8, 0.0), (33.0, 8.7, 6.7, 0.0), (27.0, 9.7, 7.5, 0.0))


def _skirt_at(y: float) -> tuple:
    """(half-width, half-depth, z) of the underskirt at height y (held below its hem)."""
    ys = [r[0] for r in UNDERSKIRT][::-1]
    return tuple(float(np.interp(y, ys, [r[k] for r in UNDERSKIRT][::-1])) for k in (1, 2, 3))


def _torso_radius(y: float) -> tuple:
    row = kit._lerp_rows(kit.TORSO, y)
    return row[1], row[2], row[3]


# --------------------------------------------------------------------------- hair

# Bangs, left to right: (azimuth, tip height, width). One long lock falls between the brows.
BANGS = ((-50, 67.6, 2.2), (-37, 68.2, 2.5), (-24, 67.7, 2.6), (-9, 66.7, 2.4), (5, 67.9, 2.6), (19, 67.4, 2.6),
         (33, 68.2, 2.5), (47, 67.5, 2.2))
BANGS_BACK = ((-43, 68.9), (-30, 69.0), (-16, 68.7), (12, 68.8), (26, 69.0), (40, 68.9))


def _bangs(fig: kit.Figure) -> None:
    """Layered pointed bangs: a back layer of short wide locks, a front layer of longer ones whose
    tips curve in, so the outlines between them make the anime fringe."""
    for k, (az, tip_y) in enumerate(BANGS_BACK):
        path = [fig.head_point(az * 0.5, 72.3, 0.3), fig.head_point(az, 70.6, 0.55),
                fig.head_point(az * 1.04, tip_y, 0.3)]
        fig.lock(path, 3.0, 0.7, "head", root=0.9, up=(0, 0, 1), upto=1 if k % 2 else 0)
    for k, (az, tip_y, w) in enumerate(BANGS):
        if fig.lod == 2 and k % 2:
            continue
        bend = -0.12 * az
        path = [fig.head_point(az * 0.45, 72.4, 0.55), fig.head_point(az * 0.9, 71.0, 0.95),
                fig.head_point(az + bend * 0.5, 69.4, 0.8), fig.head_point(az + bend, tip_y, 0.42)]
        fig.lock(path, w * fig.pick(1.0, 1.15, 1.5), 0.75, "head", root=0.75, sides=fig.pick(5, 4, 3))


def _side_locks(fig: kit.Figure) -> None:
    """Two long locks on each side framing the face, and a shorter one in front of the ear."""
    for _, sgn in fig.sides:
        front = [fig.head_point(sgn * 55, 71.2, 0.6), fig.head_point(sgn * 66, 68.0, 1.0),
                 fig.head_point(sgn * 68, 65.0, 1.15), np.array([sgn * 4.6, 62.0, 1.9]),
                 np.array([sgn * 4.4, 59.6, 2.4]), np.array([sgn * 3.9, 57.8, 2.9])]
        fig.lock(front, 2.4, 1.0, "head", up=(sgn, 0, 0.5), root=0.8, sides=fig.pick(5, 4, 3))
        mid = [fig.head_point(sgn * 74, 71.0, 0.6), fig.head_point(sgn * 82, 67.5, 1.0),
               fig.head_point(sgn * 84, 64.6, 1.1), np.array([sgn * 4.8, 61.4, 0.2])]
        fig.lock(mid, 2.6, 1.0, "head", up=(sgn, 0, 0.2), root=0.8, upto=1)


NAPE = ((140, 62.6), (158, 62.0), (180, 61.6), (202, 62.0), (220, 62.6))


def _nape(fig: kit.Figure) -> None:
    """Short layered locks at the back of the head, under the ponytail."""
    for k, (az, tip_y) in enumerate(NAPE):
        if fig.lod and k % 2:
            continue
        path = [fig.head_point(az, 69.5, 0.5), fig.head_point(az, 66.0, 0.75), fig.head_point(az, 64.0, 0.75),
                np.asarray(fig.head_point(az, 64.0, 0.6)) + (0.0, tip_y - 64.0, -0.2)]
        fig.lock(path, 2.8, 0.9, "head", root=0.85, up=(0, 0, -1), sides=fig.pick(5, 4, 3), upto=1)


def _ponytail(fig: kit.Figure) -> None:
    """A high ponytail: a rounded volume that rises off the crown, narrow at the tie, thickest a
    third of the way down, that tapers and splits into four pointed lock tips at the waist."""
    skin = fig.chain_skin("head", "pony", "pony2", "pony3")
    path = [TIE + (0, -0.3, 0.9), TIE, (0.0, 75.0, -6.0), (0.0, 74.0, -9.2), (0.0, 70.2, -11.6),
            (0.0, 65.4, -12.6), (0.0, 60.4, -12.5), (0.0, 55.8, -11.9)]
    radii = [(0.9, 0.9), (1.25, 1.2), (1.75, 1.6), (2.15, 1.95), (2.4, 2.2), (2.35, 2.15), (1.95, 1.8), (1.4, 1.3)]
    if fig.lod == 2:                                            # one pointed lock to the waist
        fig.lock(path[1:] + [PONY[3]], 4.6, 4.0, skin, sides=4, up=(0, 1, 0), root=0.5, v=(0.05, 1.0))
        return
    fig.sweep(path, radii, "hair", skin, sides=fig.pick(8, 6, 4), up=(0, 1, 0), v=(0.05, 0.8), smooth_angle=70.0)
    tips = ((-1.4, 0.3, 48.4), (-0.5, -0.5, 45.0), (0.6, -0.3, 46.6), (1.5, 0.4, 49.6))
    for k, (x, dz, tip_y) in enumerate(tips):
        if fig.lod == 1 and k in (0, 3):
            continue
        tip = [(x * 0.6, 60.0, -12.3 + dz * 0.3), (x * 1.1, 55.6, -11.9 + dz * 0.6), (x * 1.2, 51.0, -11.2 + dz),
               (x * 0.9, tip_y, -10.6 + dz)]
        fig.lock(tip, fig.pick(2.2, 3.0, 3.0), 1.9, skin, sides=fig.pick(5, 4, 4), up=(0, 0, -1), root=0.9,
                 v=(0.5, 1.0))


def _bow(fig: kit.Figure) -> None:
    """A big team-colour bow at the tie: two loops, a knot and two tails that swing."""
    fig.ball(TIE + (0, 0.1, -0.5), 1.0, "ribbon", "head", sides=6, squash=(1.0, 1.0, 0.8), upto=1)
    for sgn in (1.0, -1.0):
        loop = [TIE + (sgn * 0.6, 0.3, -0.4), TIE + (sgn * 2.2, 1.9, -1.0), TIE + (sgn * 3.8, 1.5, -1.4),
                TIE + (sgn * 4.0, -0.1, -1.4), TIE + (sgn * 2.4, -0.7, -1.0), TIE + (sgn * 0.6, -0.3, -0.5)]
        fig.sweep(loop, (0.95, 0.22), "ribbon", "head", sides=fig.pick(4, 4, 3), up=(0, 0, 1), upto=1)
    skin = fig.chain_skin("head", "bow")
    for sgn in (1.0, -1.0):
        tail = [TIE + (sgn * 0.5, -0.4, -0.6), TIE + (sgn * 1.4, -2.4, -1.6), TIE + (sgn * 1.9, -4.6, -2.3),
                TIE + (sgn * 1.6, -6.8, -2.6)]
        fig.lock(tail, 1.7, 0.3, skin, rect="ribbon", sides=4, up=(0, 0, -1), root=0.9, upto=0)


def _circlet(fig: kit.Figure) -> None:
    """A gold circlet over the fringe roots with a glowing crest stone and two feathered wings."""
    ring = [fig.head_point(az, 71.0 + 0.6 * math.cos(math.radians(az)), 0.95) for az in range(0, 361, 40)]
    fig.sweep(ring, (0.45, 0.24), "gold", "head", sides=4, up=(0, 0, 1), cap_start=False, cap_end=False)
    fig.gem(fig.head_point(0, 72.2, 1.25), 0.6, "glow", "head", axis=(0, 1, 0), length=1.8)
    for _, sgn in fig.sides:
        root = fig.head_point(sgn * 84, 71.2, 1.1)
        for k, (dy, dz, w) in enumerate(((7.2, -3.0, 2.3), (5.2, -5.6, 2.1), (2.6, -7.2, 1.8))):
            mid = root + (sgn * 1.5, dy * 0.5, dz * 0.4)
            tip = root + (sgn * 2.8, dy, dz)
            fig.lock([root, mid, tip], w, 0.35, "head", rect="brim", sides=4, up=(sgn * 0.8, 0, 0.6), root=0.45,
                     v=(0.0, 1.0), upto=(2, 1, 0)[k])


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.55, hairline=71.0, temple=58.0, ear=72.0, nape=64.0)
    _bangs(fig)
    _side_locks(fig)
    _nape(fig)
    _ponytail(fig)
    _bow(fig)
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
    """Three overlapping lames over a big shoulder plate, a gold stud on top; the middle lame is
    enamelled in the team colour."""
    for side, sgn in fig.sides:
        skin = (f"upper_arm_{side}", f"clavicle_{side}", 0.75)
        _arc_lame(fig, sgn, 12.0, 3.4, 0.95, (-95, 95), "extra_b", skin, n=fig.pick(7, 6, 5), upto=0)
        _arc_lame(fig, sgn, 10.8, 3.8, 1.1, (-100, 100), "extra_b", skin, n=fig.pick(7, 6, 5), upto=1)
        _arc_lame(fig, sgn, 9.2, 4.25, 1.3, (-108, 108), "torso", skin, n=fig.pick(8, 6, 5))   # team enamel
        _arc_lame(fig, sgn, 6.9, 4.75, 1.9, (-120, 120), "extra_b", skin, thick=0.34, n=fig.pick(9, 6, 5))
        fig.ball((sgn * 7.0, kit.SHOULDER_Y + 5.05, 0.0), 0.5, "gold", skin, sides=6, upto=0)


def _gorget(fig: kit.Figure) -> None:
    rings = [fig.ring((0, 56.8, 0.3), 6.8, 4.0, 0.0, "chest"), fig.ring((0, 59.0, 0.1), 4.4, 3.6, 0.4, "chest"),
             fig.ring((0, 60.4, 0.15), 2.5, 2.4, 0.7, ("chest", "neck", 0.5)),
             fig.ring((0, 62.0, 0.3), 2.25, 2.25, 1.0, "neck")]
    fig.tube(rings, 14, (0, 1, 0), (0, 0, 1), "steel", cap_end="cloth")
    fig.tube([fig.ring((0, 61.6, 0.3), 2.32, 2.32, 0.0, "neck"), fig.ring((0, 62.1, 0.3), 2.32, 2.32, 1.0, "neck")],
             14, (0, 1, 0), (0, 0, 1), "gold", upto=1)


def _cuirass(fig: kit.Figure) -> None:
    """The breastplate with rolled gold rims, a fauld lame and the sword belt below."""
    fig.shell("torso", 43.0, 57.2, "extra_a", offset=lambda s: 0.5 + 0.12 * s, sides=(18, 10, 6))
    fig.shell("torso", 56.4, 57.4, "gold", offset=0.78, sides=(16, 10, 6), upto=0)                  # top rim
    fig.shell("torso", 42.8, 43.8, "gold", offset=0.9, sides=(16, 10, 6), upto=0)                   # bottom rim
    fig.shell("torso", 41.6, 43.4, "sleeve", offset=lambda s: 1.05 + 0.25 * s, sides=(16, 10, 6), v=(0.0, 0.5),
              upto=1)                                                                                 # fauld lame
    fig.shell("torso", 40.6, 41.9, "leather", offset=1.7, sides=(16, 10, 6))                        # sword belt
    fig.box((0.0, 41.25, 6.0), (1.15, 0.95, 0.3), "gold", "pelvis", upto=1)                          # buckle
    fig.box((0.0, 41.25, 6.3), (0.55, 0.45, 0.12), "glow", "pelvis", upto=0)                          # its stone


def _limbs(fig: kit.Figure) -> None:
    for side, sgn in fig.sides:
        fig.shell(f"arm_{side}", 20.2, 28.6, "sleeve", offset=lambda s: 0.28 + 0.55 * s ** 3, sides=(9, 6, 4),
                  cap_hi="steel")                                                          # vambrace, flared cuff
        fig.ball((sgn * 18.6, kit.SHOULDER_Y, -0.9), 1.35, "steel", (f"upper_arm_{side}", f"forearm_{side}", 0.5),
                 sides=6, squash=(1.0, 1.0, 0.8), upto=0)                                  # couter
        fig.shell(f"leg_{side}", 4.0, 19.4, "sleeve", offset=lambda s: 0.32 + 0.18 * s, sides=(8, 6, 4))  # greave
        fig.shell(f"leg_{side}", 22.0, 34.5, "sleeve", offset=lambda s: 0.4 - 0.15 * s, sides=(10, 6, 4),
                  v=(0.5, 1.0))                                                            # cuisse
        fig.ball((sgn * 4.0, 20.6, 1.4), 1.9, "steel", (f"shin_{side}", f"thigh_{side}", 0.5), sides=6,
                 squash=(1.05, 1.15, 0.75))                                                # knee cop
        fig.gem((sgn * 4.0, 20.6, 3.0), 0.45, "gold", (f"shin_{side}", f"thigh_{side}", 0.5), axis=(0, 0, 1),
                length=1.0, upto=0)
        fig.sweep([(sgn * 4.0, 1.6, 5.6), (sgn * 4.0, 1.0, 7.8)], [(1.05, 0.5), (0.0, 0.0)], "steel",
                  f"foot_{side}", sides=4, up=(0, 1, 0), upto=0)                           # sabaton point


def _armour(fig: kit.Figure) -> None:
    _cuirass(fig)
    _gorget(fig)
    _pauldrons(fig)
    _limbs(fig)


# --------------------------------------------------------------------------- skirt, tabard, waist-cape, tassets

def _tabard(fig: kit.Figure) -> None:
    """The team-colour front panel, hanging from the belt to below the knees."""
    rows = []
    heights = (41.0, 37.0, 32.0, 27.0, 22.0, 17.0)
    for i, y in enumerate(heights):
        s = i / (len(heights) - 1)
        rs, rf, zc = _skirt_at(y)
        hw = 4.4 + 1.2 * s
        flare = 0.3 + 1.8 * s * s
        points = []
        for k in range(7):
            x = hw * (-1.0 + 2.0 * k / 6)
            yy = y + (1.8 * abs(x) / hw if i == len(heights) - 1 else 0.0)
            z = zc + rf * math.sqrt(max(0.0, 1.0 - (x / (rs + 0.3)) ** 2)) + flare
            points.append((x, yy, z))
        rows.append((s, points))
    with fig.no_outline():                                      # its hull would show between the legs
        fig.grid(rows, "skirt", fig.leg_skin(17.0, blend=5.0), outward=(0.0, 30.0, 0.0), u=(0.0, 0.5))


def _waist_cape(fig: kit.Figure) -> None:
    """A long team-colour cape from the belt at the back, wrapping round the hips, longest in the
    middle; lined in the team colour too."""
    heights = (40.8, 36.0, 31.0, 26.0, 20.5, 15.0)
    n_cols = fig.pick(9, 7, 5)
    rows = []
    for i, y in enumerate(heights):
        s = i / (len(heights) - 1)
        points = []
        for k in range(n_cols):
            t = -1.0 + 2.0 * k / (n_cols - 1)                   # her left (-) .. her right (+), seen from behind
            yy = y + (heights[0] - y) * 0.4 * t * t
            rs, rf, zc = _skirt_at(yy)
            off = 0.8 + 1.4 * s ** 1.3
            az = math.radians(180.0 + t * (58.0 + 8.0 * s))
            points.append(((rs + off) * math.sin(az), yy, zc + (rf + off) * math.cos(az)))
        rows.append((s, points))
    fig.grid(rows, "skirt", fig.chain_skin("pelvis", "wcape", "wcape2"), outward=(0.0, 30.0, 0.0), u=(0.5, 1.0),
             back_rect="ribbon")


def _tassets(fig: kit.Figure) -> None:
    """Two overlapping riveted plates on each hip."""
    skin = fig.leg_skin(27.0)
    for _, sgn in fig.sides:
        for k, (top, bottom, off) in enumerate(((42.0, 35.6, 0.75), (37.0, 30.4, 1.15))):
            rows = []
            for i in range(3):
                s = i / 2
                y = top + (bottom - top) * s
                rs, rf, zc = _skirt_at(y)
                points = []
                for j in range(5):
                    az = math.radians(sgn * (46 + 70 * j / 4))
                    o = off + 0.5 * s
                    points.append(((rs + o) * math.sin(az), y, zc + (rf + o) * math.cos(az)))
                rows.append((s, points))
            fig.grid(rows, "extra_c", skin, outward=(0.0, top, 0.0), u=(0.0, 1.0) if sgn > 0 else (1.0, 0.0),
                     upto=2 if k else 1)


def _pouch(fig: kit.Figure) -> None:
    """A white leather pouch with a gold-clasped flap on the belt at her left hip."""
    az = math.radians(72.0)
    out = np.array([math.sin(az), 0.0, math.cos(az)])
    side = np.array([math.cos(az), 0.0, -math.sin(az)])
    c = np.array([8.0 * math.sin(az), 39.2, 6.0 * math.cos(az)]) + out * 0.9
    axes = (tuple(side), (0, 1, 0), tuple(out))
    fig.box(c, (1.3, 1.5, 0.75), "leather", "pelvis", axes=axes, upto=1)
    fig.box(c + (0, 0.9, 0) + out * 0.25, (1.4, 0.7, 0.75), "gold_dark", "pelvis", axes=axes, upto=0)
    fig.ball(c + out * 1.05 + (0, 0.35, 0), 0.32, "gold", "pelvis", sides=4, upto=0)


def _skirt(fig: kit.Figure) -> None:
    fig.skirt(UNDERSKIRT, rect="headgear", columns=20, under="cloth",
              hem=lambda az: 0.5 * abs(math.sin(math.radians(az * 5))))
    _tabard(fig)
    _waist_cape(fig)
    _tassets(fig)
    _pouch(fig)


# --------------------------------------------------------------------------- mantle and lantern

def _envelope(y: float) -> tuple:
    """(half-width, half-depth, z) of what the mantle must clear at height y."""
    if y >= 43.4:
        rs, rf, zc = _torso_radius(y)
        return rs + 0.9, rf + 0.9, zc
    rs, rf, zc = _skirt_at(y)
    return rs + 1.6, rf + 1.6, zc


def _mantle(fig: kit.Figure) -> None:
    """A short team-colour mantle off the left shoulder, hanging behind with a slanted hem, a
    white roll collar along its top and a gold clasp."""
    top = ((8.8, 60.6), (-3.2, 59.6))
    hem = ((10.4, 38.0), (-5.0, 44.5))
    rows, n_rows, n_cols = [], fig.pick(6, 4, 3), fig.pick(7, 5, 4)
    for i in range(n_rows):
        s = i / (n_rows - 1)
        points = []
        for k in range(n_cols):
            t = k / (n_cols - 1)
            x = (top[0][0] + (top[1][0] - top[0][0]) * t) * (1 - s) + (hem[0][0] + (hem[1][0] - hem[0][0]) * t) * s
            y = (top[0][1] + (top[1][1] - top[0][1]) * t) * (1 - s) + (hem[0][1] + (hem[1][1] - hem[0][1]) * t) * s
            rs, rf, zc = _envelope(y)
            depth = rf * math.sqrt(max(0.04, 1.0 - (x / rs) ** 2))
            z = min(zc - depth - 1.0 - 0.7 * s, -3.4)
            points.append((x, y, z))
        rows.append((s, points))
    skin = fig.chain_skin("chest", "mantle", "mantle2")
    fig.grid(rows, "cloak", skin, outward=(2.0, 50.0, 0.0), back_rect="ribbon")
    collar = [np.asarray(p) + (0.0, 0.5, 0.2) for p in rows[0][1]]
    fig.sweep(collar, (0.85, 0.75), "cloth", "chest", sides=fig.pick(6, 4, 3), up=(0, 1, 0), upto=1)
    fig.disc((7.6, 61.0, -3.0), 0.0, 1.0, "gold", "chest", normal=(0.3, 0.6, -0.75), sides=8, upto=1)   # clasp
    fig.gem((7.75, 61.25, -3.25), 0.4, "glow", "chest", axis=(0.3, 0.6, -0.75), length=0.8, upto=0)


def _lantern(fig: kit.Figure) -> None:
    """A gold hook off the belt, a chain and a hexagonal lantern with a glowing glass."""
    skin = "lantern"
    hook, c = np.array(LANTERN_HOOK), np.array(LANTERN_CENTRE)
    fig.sweep([fig.torso_point(-135, 41.2, 1.6), (-6.8, 40.8, -6.1), hook + (0, 0.5, 0), hook],
              (0.24, 0.24), "gold", "pelvis", sides=4, upto=1)                     # hook off the belt
    with fig.no_outline():
        fig.sweep([hook, c + (0, 4.0, 0)], (0.11, 0.11), "gold_dark", skin, sides=3, upto=1)    # chain
    fig.sweep([c + (0, 4.4, 0), c + (0, 3.6, 0), c + (0, 2.7, 0), c + (0, 2.4, 0)],
              [(0.0, 0.0), (0.75, 0.75), (1.5, 1.5), (1.45, 1.45)], "gold", skin, sides=6)       # roof
    fig.sweep([c + (0, 2.4, 0), c + (0, 0.0, 0), c + (0, -2.2, 0)], [(1.1, 1.1), (1.3, 1.3), (1.1, 1.1)],
              "glow", skin, sides=6)                                                    # glass
    fig.sweep([c + (0, -2.2, 0), c + (0, -2.8, 0), c + (0, -3.3, 0)], [(1.45, 1.45), (1.35, 1.35), (0.6, 0.6)],
              "gold", skin, sides=6)                                                    # base
    for k in range(3):                                                                  # cage bars
        a = math.radians(60 + 120 * k)
        off = np.array([1.28 * math.sin(a), 0.0, 1.28 * math.cos(a)])
        fig.sweep([c + off + (0, 2.4, 0), c + off + (0, -2.2, 0)], (0.16, 0.16), "gold", skin, sides=3,
                  cap_start=False, cap_end=False, upto=0)
    ring = [c + (0.6 * math.sin(math.radians(a)), 5.0 + 0.6 * math.cos(math.radians(a)), 0) for a in
            range(0, 361, 60)]
    fig.sweep(ring, (0.13, 0.13), "gold", skin, sides=3, up=(0, 0, 1), cap_start=False, cap_end=False, upto=0)


def _body(fig: kit.Figure) -> None:
    """The body where it shows: the cuirass and the underskirt (closed at the hem) hide the
    torso, the vambraces the forearms, the cuisses the thighs and the greaves the shins."""
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.arm(side, hi=21.0)
        fig.hand(side)
        fig.leg(side, lo=18.0, hi=22.6)
        fig.foot(side)


def _steps() -> tuple:
    """The build in order (the preview's triangle count per step uses it too)."""
    return (_body, _hair, _armour, _skirt, _mantle, _lantern)


def build(fig: kit.Figure) -> None:
    for step in _steps():
        step(fig)


# --------------------------------------------------------------------------- texture

def _metal(u, v, base=STEEL, dark=STEEL_DARK, light=STEEL_LIGHT):
    """Cel-shaded white enamel: a dark side band and a bright streak."""
    img = P.mix(P.flat(u, base), dark, P.band(np.abs(u - 0.5), 0.3, 0.5))
    return P.mix(img, light, P.band(u, 0.4, 0.46))


def _emblem(X, Y):
    """The order's lantern in panel inches (X across, Y down from the panel top): (frame, glass, flame)."""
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


def _paint_panels(canvas: P.Canvas, rng) -> None:
    """The tabard (u 0..0.5) and the waist-cape (u 0.5..1): team cloth, a gold border with a white
    inner line, the lantern emblem."""
    u, v = canvas.uv("skirt")
    front = u < 0.5
    local = np.where(front, u, u - 0.5) * 2.0                   # 0..1 across one panel
    width = np.where(front, 10.0, 16.0)
    X, Y = (local - 0.5) * width, v * 23.0
    img = P.mix(P.flat(u, (220, 220, 220)), (168, 168, 176), P.folds(rng, u, v, 12, depth=0.6, wobble=0.3))
    edge = width / 2.0 - np.abs(X)
    border = (edge < 0.75) | (v > 0.9)
    inner = ((edge > 1.15) & (edge < 1.4) & (v < 0.83)) | ((v > 0.83) & (v < 0.85) & (edge > 1.15))
    img = P.mix(img, GOLD, border)
    img = P.mix(img, GOLD_DARK, (v > 0.9) & (v < 0.92))
    img = P.mix(img, CLOTH, inner)
    frame, glass, flame = _emblem(X, Y - np.where(front, 0.0, 1.5))
    img = P.mix(img, GOLD, frame)
    img = P.mix(img, CLOTH, glass)
    img = P.mix(img, GLOW, flame)
    canvas.put("skirt", img, spec=0.05)
    canvas.set_spec("skirt", np.maximum(border, frame), 0.5)
    canvas.set_glow("skirt", flame, 0.6)
    canvas.set_team("skirt", 1.0 - np.clip(border + inner + frame + glass + flame, 0, 1))


def _paint_cuirass(canvas: P.Canvas) -> None:
    u, v = canvas.uv("extra_a")
    X, Y = (u - 0.5) * 4.0, v                                          # X ~ radians round the front
    img = P.mix(P.flat(u, STEEL), STEEL_DARK, P.band(np.abs(X), 1.1, 2.0))
    img = P.mix(img, STEEL_LIGHT, (np.abs(X + 0.62 - 0.25 * Y) < 0.06) & (Y > 0.12) & (Y < 0.5))
    plackart = Y > 0.62 + 0.25 * np.abs(X)                              # a pointed lower plate
    img = P.mix(img, STEEL_DARK, plackart & (np.abs(X) > 0.8))
    img = P.mix(img, GOLD, np.abs(Y - (0.62 + 0.25 * np.abs(X))) < 0.025)
    side = (np.abs(X) > 0.58) & (np.abs(X) < 1.32) & (Y < 0.62 + 0.25 * np.abs(X))   # team enamel side panels
    side_edge = side & ((np.abs(np.abs(X) - 0.58) < 0.05) | (np.abs(np.abs(X) - 1.32) < 0.05) | (Y < 0.05))
    img = P.mix(img, (214, 214, 214), side)
    for sgn in (-1.0, 1.0):                                              # the breast plates: a gold rim, a cel shadow
        xs = (X - sgn * 0.3) / 0.46
        arc = 0.5 - 0.16 * xs * xs
        lobe = np.abs(xs) < 1.0
        img = P.mix(img, STEEL_DARK, lobe & (Y > arc + 0.035) & (Y < arc + 0.1) & ~side)
        img = P.mix(img, GOLD_DARK, lobe & (np.abs(Y - arc) < 0.035) & ~side)
    img = P.mix(img, GOLD_DARK, (np.abs(X) < 0.035) & (Y > 0.08) & (Y < 0.46))
    img = P.mix(img, GOLD, side_edge)
    frame, glass, flame = _emblem(X * 5.0, Y * 18.0 - 0.6)          # the lantern in gold on the chest
    img = P.mix(img, GOLD, frame)
    img = P.mix(img, STEEL_LIGHT, glass)
    img = P.mix(img, GLOW, flame)
    canvas.put("extra_a", img, spec=0.7)
    canvas.set_glow("extra_a", flame, 0.5)
    canvas.set_team("extra_a", side & ~side_edge)


def _paint_plates(canvas: P.Canvas) -> None:
    u, v = canvas.uv("extra_b")                                         # pauldron lames: gold edges, rivets
    img = _metal(u, v)
    edge = P.band(np.abs(u - 0.25), 0.0, 0.08) + P.band(np.abs(u - 0.75), 0.0, 0.08)
    img = P.mix(img, GOLD, np.clip(edge, 0, 1))
    rivets = sum(P.disc(u, v, 0.5, c, 0.035, 0.05) for c in (0.12, 0.5, 0.88))
    img = P.mix(img, GOLD_DARK, rivets)
    canvas.put("extra_b", img, spec=0.75)
    u, v = canvas.uv("torso")                                           # the middle lame: team enamel, gold edges
    edge = P.band(np.abs(u - 0.25), 0.0, 0.08) + P.band(np.abs(u - 0.75), 0.0, 0.08)
    rivets = sum(P.disc(u, v, 0.5, c, 0.035, 0.05) for c in (0.12, 0.5, 0.88))
    rim = np.clip(edge + P.band(v, 0.0, 0.05) + P.band(v, 0.95, 1.0), 0, 1)
    img = P.mix(P.mix(P.flat(u, (214, 214, 214)), (168, 168, 176), P.band(np.abs(u - 0.5), 0.3, 0.5)), GOLD, rim)
    img = P.mix(img, GOLD_DARK, rivets)
    canvas.put("torso", img, spec=0.6)
    canvas.set_team("torso", 1.0 - np.clip(rim + rivets, 0, 1))
    u, v = canvas.uv("extra_c")                                         # tassets
    img = P.mix(P.flat(u, STEEL), STEEL_DARK, P.band(v, 0.55, 0.82))
    img = P.mix(img, GOLD, P.band(v, 0.82, 1.0) + P.band(np.abs(u - 0.5), 0.45, 0.5))
    img = P.mix(img, GOLD_DARK, sum(P.disc(u, v, c, 0.2, 0.04, 0.06) for c in (0.2, 0.5, 0.8)))
    canvas.put("extra_c", img, spec=0.7)
    u, v = canvas.uv("sleeve")                                          # vambraces, greaves, cuisses, fauld
    img = _metal(u, v)
    img = P.mix(img, STEEL_DARK, P.band(v, 0.42, 0.5))
    img = P.mix(img, GOLD, P.band(v, 0.0, 0.06) + P.band(v, 0.44, 0.5) + P.band(v, 0.94, 1.0)
                + P.band(np.abs(u - 0.5), 0.0, 0.025))
    canvas.put("sleeve", img, spec=0.7)
    u, v = canvas.uv("brim")                                            # wing feathers: white, gold quill
    img = P.mix(P.flat(u, STEEL_LIGHT), STEEL, P.band(np.abs(u - 0.5), 0.3, 0.5))
    img = P.mix(img, GOLD, P.band(np.abs(u - 0.5), 0.0, 0.07) * P.band(v, 0.0, 0.85))
    canvas.put("brim", img, spec=0.75)


def _paint_cloth(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("headgear")                                        # white pleated underskirt
    img = P.mix(P.flat(u, CLOTH), CLOTH_SHADE, P.folds(rng, u, v, 16, depth=0.9))
    img = P.mix(img, (214, 214, 214), P.band(v, 0.74, 0.86))
    img = P.mix(img, GOLD, P.band(v, 0.86, 0.93))
    img = P.mix(img, P.WARDENS.cloth_light, P.band(v, 0.93, 1.0))
    canvas.put("headgear", img)
    canvas.set_team("headgear", P.band(v, 0.74, 0.86))
    u, v = canvas.uv("cloak")                                           # mantle: team, gold hem and edges
    img = P.mix(P.flat(u, (214, 214, 214)), (160, 160, 168), P.folds(rng, u, v, 6, depth=0.9))
    trim = np.clip(P.band(v, 0.9, 1.0) + P.band(u, 0.0, 0.06) + P.band(u, 0.94, 1.0), 0, 1)
    img = P.mix(img, GOLD, trim)
    line = np.clip(P.band(v, 0.86, 0.88) * (1 - trim), 0, 1)
    img = P.mix(img, CLOTH, line)
    canvas.put("cloak", img)
    canvas.set_team("cloak", 1.0 - np.clip(trim + line, 0, 1))


def _paint_body(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    u, v = canvas.uv("leg")                                             # white hose with a shaded back
    canvas.put("leg", P.mix(P.flat(u, CLOTH), CLOTH_SHADE, P.band(np.abs(u - 0.5), 0.34, 0.5)))
    u, v = canvas.uv("arm")                                             # sleeves in the order's colour, white cuff
    img = P.mix(P.flat(u, (214, 214, 214)), (160, 160, 168), P.band(np.abs(u - 0.5), 0.34, 0.5))
    seam = P.band(np.abs(u - 0.5), 0.0, 0.02) * P.band(v, 0.0, 0.84)
    cuff = P.band(v, 0.84, 1.0)
    img = P.mix(P.mix(img, CLOTH, cuff), GOLD, seam)
    canvas.put("arm", img)
    canvas.set_team("arm", np.clip(1.0 - cuff - seam, 0, 1))
    u, v = canvas.uv("hand")                                            # white gauntlets, gold knuckle band
    img = P.mix(_metal(u, v), STEEL_DARK, P.band(v, 0.55, 1.0) * P.stripes(u, 8, 0.18))
    img = P.mix(img, GOLD, P.band(v, 0.45, 0.53))
    canvas.put("hand", img, spec=0.7)
    u, v = canvas.uv("foot")                                            # sabatons with a gold toe cap
    img = P.mix(_metal(u, v), STEEL_DARK, P.stripes(v, 6, 0.12) * P.band(v, 0.3, 0.75))
    img = P.mix(img, GOLD, P.band(v, 0.78, 1.0) * P.band(np.abs(u - 0.5), 0.0, 0.3))
    img = P.mix(img, P.WARDENS.outline, P.band(np.abs(u - 0.5), 0.42, 0.5))
    canvas.put("foot", img, spec=0.7)


def _paint_expression(canvas: P.Canvas) -> None:
    """A captain's confident smile: the kit's level line widened, her left corner raised higher
    than her right, a soft shadow under the lower lip; and firmer brows, a little heavier and
    lower at the inner ends."""
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    y0 = -2.42
    img = canvas.px("face")
    for sgn, lift in ((1.0, 0.55), (-1.0, 0.25)):                        # +X is her left
        dx = sgn * X - 0.4
        corner = (dx > -0.05) & (dx < 0.24) & (np.abs(Y - (y0 + lift * np.clip(dx, 0.0, 1.0) ** 1.4)) < 0.055)
        img[...] = P.mix(img, LIP, corner)
    img[...] = P.mix(img, LIP, (np.abs(X) < 0.42) & (np.abs(Y - (y0 - 0.02 * (1.0 - (X / 0.42) ** 2))) < 0.055))
    img[...] = P.mix(img, SKIN_SHADE, (np.abs(X - 0.05) < 0.24) & (np.abs(Y - (y0 - 0.32)) < 0.04))
    for sgn in (-1.0, 1.0):
        bx = (X - sgn * 2.1) / (1.25 * 1.06) * sgn                     # -1 inner end .. +1 outer end
        line = 1.8 * 1.06 + 0.12 * bx + 0.2 * (1.0 - bx * bx) - 0.02
        img[...] = P.mix(img, BROW, (np.abs(bx) < 1.0) & (np.abs(Y - line) < 0.11 * (1.3 - 0.5 * bx)))


def paint(canvas: P.Canvas, rng) -> None:
    _paint_body(canvas)
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=IRIS, eye_shape="sharp",
                                eye_size=1.06, brow="flat", brow_colour=BROW, mouth="line", lip=LIP, blush=0.4,
                                hairline=3.0))
    _paint_expression(canvas)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng)
    _paint_cuirass(canvas)
    _paint_plates(canvas)
    _paint_cloth(canvas, rng)
    _paint_panels(canvas, rng)
