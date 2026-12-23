"""Gale Dancer (Lantern Wardens): the order's messenger and scout, a cheerful wind mage who
cannot stand still, the youngest of the squad. She carries the gale staff. Warden scheme
(paint.WARDENS): white cloth, gold trim, the team's sky blue on the scarf, the vest, the sash,
the outer skirt panels and the detached sleeves.

Pale mint hair swept from a centre parting into two very long twin tails tied high on the head:
each gathers out of a gold tie (a white-and-gold wing clip on it), swells a third of the way
down and ends in three pointed locks; layered choppy bangs blown to her right, long side
locks, a cowlick. Big round amber eyes, raised brows, a wide open grin, freckles. A long
team-coloured scarf wound thick round her neck, its two fringed ends streaming behind her to
the knees; a cropped team vest with a rolled white collar and a gold hem, open in a gold-edged
V with gold frog ties over a white tunic; detached team-coloured bell sleeves with white cuffs
and gold armlets; tan riding gloves; a team sash with a bow at the back whose two long ends fly; a short two-tier
skirt (crisp team pleats split over white pleats that fall into a long tail at the back, both
lined pale blue) over white leggings; pale-blue criss-cross calf wraps, gold anklets with
little bells, white ankle boots with small gold-tipped wings. A white scroll tube with gold
caps on her back on a strap across the chest, and a glass wind chime swinging from her right
hip.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import glove, kit
from . import paint as P
from .rig import Dangle

NAME = "gale_dancer"
TEAM = "wardens"
TITLE = "Gale Dancer"
BLURB = "The Wardens' wind-footed messenger: twin streaming tails, a scarf that never stops flying."
FOCUS = "staff"

BUILD = kit.Build(bust=0.9, waist=0.94, hips=0.96, shoulders=0.97, arms=0.95, legs=0.95, head=1.06)

W = P.WARDENS
CLOTH, CLOTH_SH, CLOTH_LIGHT = W.cloth, W.cloth_shade, W.cloth_light
SECOND, SECOND_SH = W.second, W.second_shade
GOLD, GOLD_SH = W.trim, W.trim_shade
ENAMEL = W.metal
TEAM_LIGHT, TEAM_SH = (224, 224, 224), (160, 160, 168)      # painted under the team mask (light and fold)

HAIR, HAIR_DARK, HAIR_LIGHT = (150, 226, 198), (76, 170, 164), (228, 255, 240)
HAIR_TIP = (236, 252, 244)
SKIN, SKIN_SHADE = (255, 231, 214), (242, 190, 176)
IRIS = (250, 190, 60)

SWATCHES = {
    "gold": P.Swatch(GOLD, spec=0.65),
    "enamel": P.Swatch(ENAMEL, spec=0.55),
    "boot": CLOTH,
    "collar": CLOTH_LIGHT,
    "leather": (226, 206, 166),
    "lining": SECOND_SH,
    "glass": P.Swatch((176, 238, 222), spec=0.7, illum=0.35),
    "paper": CLOTH_LIGHT,
    "string": (120, 136, 150),
}
# Tan riding gloves with a gold rim, plate and buckle and a wind-glass stone.
GLOVES = glove.Look((172, 122, 78), (122, 82, 56), (212, 164, 110), trim=GOLD, plate=GOLD, gem=(150, 232, 210),
                    buckle=GOLD, seam=(236, 206, 150))

# Her own joints: two hair tails of three, two scarf ends of three, two sash ends of two, the chime.
_TAIL = ((5.6, 71.4, -1.6), (9.2, 61.0, -5.6), (10.8, 45.0, -6.6), (9.8, 25.0, -6.0))
_SCARF = ((1.8, 59.4, -3.9), (4.0, 49.5, -9.0), (6.2, 38.0, -11.6), (8.0, 25.0, -14.0))
_SASH = ((1.0, 41.6, -5.4), (2.6, 33.0, -7.6), (3.8, 24.0, -9.0))
_CHARM = ((-7.6, 40.6, 2.0), (-8.6, 33.0, 2.6))


def _mirror(points, sgn: float) -> list:
    return [(sgn * x, y, z) for x, y, z in points]


def _tail_joints(side: str, sgn: float) -> list:
    p = _mirror(_TAIL, sgn)
    return [(f"tail_{side}", "head", p[0], Dangle(stiffness=50.0, damping=5.0, hang=0.8, limit=45.0)),
            (f"tail_{side}2", f"tail_{side}", p[1], Dangle(stiffness=40.0, damping=4.5, hang=0.9, limit=55.0)),
            (f"tail_{side}3", f"tail_{side}2", p[2], Dangle(tip=p[3], stiffness=34.0, damping=4.0, hang=0.95,
                                                           limit=60.0, radius=1.8))]


def _scarf_joints(side: str, sgn: float) -> list:
    p = _mirror(_SCARF, sgn)
    return [(f"scarf_{side}", "neck", p[0], Dangle(stiffness=45.0, damping=5.0, hang=0.9, limit=60.0)),
            (f"scarf_{side}2", f"scarf_{side}", p[1], Dangle(stiffness=36.0, damping=4.0, hang=1.0, limit=70.0)),
            (f"scarf_{side}3", f"scarf_{side}2", p[2], Dangle(tip=p[3], stiffness=30.0, damping=3.5, hang=1.0,
                                                               limit=75.0, radius=1.8))]


def _sash_joints(side: str, sgn: float) -> list:
    p = _mirror(_SASH, sgn)
    return [(f"sash_{side}", "pelvis", p[0], Dangle(stiffness=60.0, damping=5.0, hang=0.8, limit=50.0)),
            (f"sash_{side}2", f"sash_{side}", p[1], Dangle(tip=p[2], stiffness=40.0, damping=4.0, hang=0.95,
                                                           limit=65.0, radius=1.2))]


JOINTS = (_tail_joints("l", 1.0) + _tail_joints("r", -1.0) + _scarf_joints("l", 1.0) + _scarf_joints("r", -1.0)
          + _sash_joints("l", 1.0) + _sash_joints("r", -1.0)
          + [("charm", "pelvis", _CHARM[0], Dangle(tip=_CHARM[1], stiffness=70.0, damping=4.0, hang=0.8,
                                                   limit=55.0, radius=0.5))])

HIP = kit.HIP_X

# A cheerful head tilt.
STANCE = {"head": Q.chain(Q.rz(-6.0), Q.rx(-2.0))}


# --------------------------------------------------------------------------- mesh: hair

def _bangs(fig: kit.Figure) -> None:
    """Choppy layered bangs blown a little to her right, long side locks framing the face."""
    for az, drop, width, sway in ((-52, 4.2, 2.8, -0.5), (-30, 2.6, 3.0, -0.8), (-10, 3.2, 3.0, -1.0),
                                  (10, 2.2, 2.8, -0.8), (30, 3.0, 2.8, -0.5), (52, 4.0, 2.6, -0.2)):
        root = fig.head_point(az * 0.7, 71.9, 0.5)
        mid = fig.head_point(az + sway * 5, 70.6 - drop * 0.4, 1.0)
        tip = fig.head_point(az + sway * 10, 70.8 - drop, 0.6)
        fig.lock([root, mid, tip], width, 0.9, "head", up=(0, 0, 1), upto=2 if abs(az) < 40 else 1)
    for side, sgn in fig.sides:
        path = [fig.head_point(sgn * 68, 70.6, 0.4), fig.head_point(sgn * 76, 67.0, 1.0),
                fig.head_point(sgn * 72, 63.6, 1.0), fig.head_point(sgn * 62, 59.8, 0.8)]
        fig.lock(path, 2.6, 1.1, "head", up=(sgn, 0, 0.3), root=0.7)
    top = fig.head_point(0, 72.6, 0.3)                      # a cowlick springing up from the crown
    fig.lock([top, top + (0.5, 2.0, 0.8), top + (1.5, 3.2, 2.4), top + (2.6, 2.6, 3.4)], 1.5, 0.7, "head",
             up=(0, 0, 1), root=0.8, upto=1)


def _wing_clip(fig: kit.Figure, root, sgn: float) -> None:
    """A small white-and-gold wing on the tie of a tail, sweeping up and back."""
    for k, (dy, dz, w) in enumerate(((6.4, -2.6, 2.4), (4.6, -5.2, 2.2), (2.0, -6.6, 1.8))):
        mid = root + (sgn * 1.6, dy * 0.55, dz * 0.4)
        tip = root + (sgn * 3.0, dy, dz)
        fig.lock([root, mid, tip], w, 0.4, "head", rect="brim", sides=4, up=(sgn * 0.8, 0, 0.6), root=0.45,
                 v=(0.0, 1.0), upto=2 if k == 0 else 1)


# A tail's body: (offset from the tie or absolute point, (across, thick)) from inside the tie down.
_TAIL_BODY = (((-0.8, 0.0, 0.0), (0.75, 0.75)), ((0.5, 0.0, -0.1), (0.95, 0.95)), ((1.6, -0.5, -1.0), (1.9, 1.7)),
              ((7.4, 66.0, -4.6), (2.9, 2.1)), ((9.4, 59.0, -6.0), (3.3, 2.3)), ((10.6, 50.5, -6.6), (3.1, 2.2)),
              ((10.9, 42.5, -6.6), (2.6, 1.9)), ((10.6, 35.5, -6.3), (2.0, 1.5)))
# The split end: (start offset from the last body point, tip, width, thick, highest LOD).
_TAIL_ENDS = (((0.0, 1.6, 0.0), (9.8, 23.5, -6.0), 2.8, 1.9, 2), ((0.9, 1.4, 0.7), (11.8, 27.0, -4.6), 2.2, 1.5, 1),
              ((-0.9, 1.4, -0.7), (8.6, 28.0, -8.0), 2.2, 1.5, 0))


def _tail_point(tie, entry, sgn: float) -> np.ndarray:
    x, y, z = entry
    if y > 10.0:                                            # an absolute point (her left side)
        return np.array((sgn * x, y, z))
    return tie + (sgn * x, y, z)


def _tail(fig: kit.Figure, side: str, sgn: float) -> None:
    """One tail: a rounded gather out of the gold tie, an elliptical body thickest a third of the
    way down, and an end split into three pointed locks."""
    tie = fig.pos(f"tail_{side}")
    skin = fig.chain_skin("head", f"tail_{side}", f"tail_{side}2", f"tail_{side}3")
    path = [_tail_point(tie, p, sgn) for p, _ in _TAIL_BODY]
    fig.sweep(path, [r for _, r in _TAIL_BODY], "extra_b", skin, sides=8, up=(0, 0, -1), v=(0.0, 0.78),
              smooth_angle=70.0)
    end = path[-1]
    for start, tip, width, thick, upto in _TAIL_ENDS:
        a = end + (sgn * start[0], start[1], start[2])
        b = np.array((sgn * tip[0], tip[1], tip[2]))
        mid = (a + b) / 2.0 + (sgn * 0.3, 0.0, 0.0)
        fig.lock([a, mid, b], width, thick, skin, rect="extra_b", sides=6, up=(0, 0, -1), root=0.95,
                 v=(0.74, 1.0), upto=upto)
    fig.ball(tie + (sgn * 0.2, 0.0, 0.0), 1.15, "gold", "head", sides=6, squash=(0.6, 1.0, 1.0), upto=1)


def _back_sweep(fig: kit.Figure, side: str, sgn: float) -> None:
    """Raised locks from the centre parting and the nape that sweep up to the tie."""
    tie_az = sgn * 104.0
    for k, (az, y, out) in enumerate(((168.0, 72.0, 0.45), (170.0, 69.6, 0.5), (168.0, 66.8, 0.5),
                                      (150.0, 64.2, 0.45))):
        root = fig.head_point(sgn * az, y, out)
        mid = fig.head_point(sgn * (az + 104.0) / 2.0 * 1.06, (y + 71.4) / 2.0 + 0.4, out + 0.35)
        end = fig.head_point(tie_az, 71.2, 0.6)
        fig.lock([root, mid, end], 2.6, 0.8, "head", sides=4, up=(-sgn * 0.3, 0.2, -1.0), root=0.9,
                 v=(0.05, 0.6), upto=0 if k % 2 else 1)


def _tails(fig: kit.Figure) -> None:
    """Two very long tails tied high on the sides of the head, a gold tie and a wing clip on each."""
    for side, sgn in fig.sides:
        _tail(fig, side, sgn)
        _back_sweep(fig, side, sgn)
        _wing_clip(fig, fig.pos(f"tail_{side}") + (sgn * 0.6, 0.6, -0.4), sgn)


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.55, hairline=70.6, temple=58.0, ear=80.0, nape=63.4, flare=0.4)
    _bangs(fig)
    _tails(fig)


# --------------------------------------------------------------------------- mesh: scarf, sash, scroll tube

def _scarf(fig: kit.Figure) -> None:
    """A thick cowl wound round the neck, a gold pin, two long ends streaming behind."""
    cowl = [(58.2, 5.8, 4.7, 0.2), (59.3, 5.5, 4.6, 0.3), (60.5, 4.5, 4.1, 0.4), (61.6, 3.3, 3.3, 0.4)]
    rings = [fig.ring((0.0, y, z), rs, rf, i / (len(cowl) - 1), ("neck", "chest", 0.3 + 0.2 * i))
             for i, (y, rs, rf, z) in enumerate(cowl)]
    fig.tube(rings, 14, (0, 1, 0), (0, 0, 1), "cloak", cap_start="lining", cap_end="cloak")
    fig.gem((-1.6, 58.8, 5.0), 0.6, "gold", "chest", axis=(0, 1, 0), length=1.4)
    for side, sgn in fig.sides:
        pts = [np.array(p) for p in _mirror(_SCARF, sgn)]
        skin = fig.chain_skin("neck", f"scarf_{side}", f"scarf_{side}2", f"scarf_{side}3")
        path = [pts[0] + (0, 0.8, 0.8), pts[0], (pts[0] + pts[1]) / 2 + (-sgn * 0.3, 0, 0.0), pts[1],
                (pts[1] + pts[2]) / 2 + (sgn * 0.8, 0, -0.4), pts[2], pts[3]]
        widths = [(1.5, 0.35), (2.0, 0.3), (2.4, 0.28), (2.6, 0.28), (2.7, 0.28), (2.8, 0.28), (3.0, 0.28)]
        fig.sweep(path, widths, "headgear", skin, sides=6, up=(0, 0, 1), v=(0.0, 1.0))


def _sash(fig: kit.Figure) -> None:
    """A team sash round the waist, a bow at the back and two long flying ends."""
    fig.shell("torso", 40.0, 45.2, "extra_c", offset=lambda s: 0.8 + 1.2 * s * s, sides=16)
    knot = np.array((0.0, 42.6, -5.2))
    fig.ball(knot, 1.2, "extra_c", "pelvis", sides=8, squash=(1.0, 0.9, 0.7))
    for side, sgn in fig.sides:
        loop = [knot + (sgn * 0.6, 0.2, -0.2), knot + (sgn * 2.4, 1.6, -0.9), knot + (sgn * 3.6, 0.6, -0.8),
                knot + (sgn * 2.8, -0.8, -0.5)]
        fig.sweep(loop, [(0.9, 0.3), (1.4, 0.3), (1.3, 0.3), (0.8, 0.3)], "extra_c", "pelvis", sides=4,
                  up=(0, 0, -1), v=(0.1, 0.3), upto=1)
        p = [np.array(q) for q in _mirror(_SASH, sgn)]
        skin = fig.chain_skin("pelvis", f"sash_{side}", f"sash_{side}2")
        path = [knot + (sgn * 0.4, -0.6, -0.4), p[0], (p[0] + p[1]) / 2, p[1], (p[1] + p[2]) / 2, p[2]]
        fig.sweep(path, [(0.9, 0.18), (1.1, 0.18), (1.25, 0.18), (1.35, 0.18), (1.4, 0.18), (1.5, 0.18)],
                  "extra_c", skin, sides=4, up=(0, 0, -1), v=(0.3, 1.0))


def _strap_path(fig: kit.Figure) -> list:
    """The scroll tube's strap: over the right shoulder, across the chest to the left hip."""
    front = [fig.torso_point(-40.0 + 90.0 * s, 58.2 - 14.0 * s, 0.35) for s in np.linspace(0.0, 1.0, 7)]
    return [np.array((-5.8, 59.8, -1.0))] + front


def _scroll_tube(fig: kit.Figure) -> None:
    """A white enamel scroll tube with gold caps across her back, on a strap over the chest."""
    top, bottom = np.array((-6.6, 56.4, -5.4)), np.array((5.0, 45.8, -5.4))
    axis = (bottom - top) / np.linalg.norm(bottom - top)
    fig.sweep([top, bottom], (1.25, 1.25), "enamel", "chest", sides=8, up=(0, 0, -1))
    for end, d in ((top, -1.0), (bottom, 1.0)):
        fig.sweep([end - axis * d * 0.2, end + axis * d * 0.7], (1.45, 1.45), "gold", "chest", sides=8,
                  up=(0, 0, -1), upto=1)
    fig.sweep([top - axis * 0.4, (-6.4, 59.0, -3.0), (-5.8, 59.8, -1.0)], (0.55, 0.12), "leather", "chest",
              sides=4, up=(0, 1, 0), upto=1)
    fig.sweep(_strap_path(fig), (0.55, 0.12), "leather", "chest", sides=4, up=(0, 0, 1), upto=1)


# --------------------------------------------------------------------------- mesh: sleeves and limbs

_SLEEVE = ((12.0, 2.15, 2.2, 0.0), (15.0, 2.0, 2.05, 0.15), (18.0, 2.15, 2.2, 0.45), (21.0, 2.7, 2.7, 0.9),
           (23.5, 3.4, 3.2, 1.5), (25.8, 4.1, 3.7, 2.2))


def _arm_skin(side: str):
    """Sleeve cloth follows the upper arm to the elbow, then the forearm."""
    def skin(p):
        t = abs(float(p[0]))
        if t < 17.0:
            return f"upper_arm_{side}"
        return (f"upper_arm_{side}", f"forearm_{side}", float(np.clip((19.5 - t) / 2.5, 0.0, 1.0)))
    return skin


def _sleeve(fig: kit.Figure, side: str, sgn: float) -> None:
    """A detached bell sleeve from above the elbow, open and lower at the cuff, lined inside."""
    skin = _arm_skin(side)
    rings = [fig.ring((sgn * t, kit.SHOULDER_Y - drop, 0.0), rz, ry, i / (len(_SLEEVE) - 1), skin)
             for i, (t, ry, rz, drop) in enumerate(_SLEEVE)]
    fig.tube(rings, 10, (sgn, 0, 0), (0, 1, 0), "sleeve")
    n = fig.pick(10, 7, 5)
    rows = []
    for t, ry, rz, drop in _SLEEVE[-3:]:
        pts = [(sgn * t, kit.SHOULDER_Y - drop + (ry - 0.15) * math.cos(2 * math.pi * k / n),
                (rz - 0.15) * math.sin(2 * math.pi * k / n)) for k in range(n)]
        rows.append(((t - 21.0) / 4.8, pts))
    fig.grid(rows, "lining", skin, back_rect="lining", closed=True, upto=0)
    fig.shell(f"arm_{side}", 11.6, 12.6, "gold", offset=0.55, sides=10, upto=1)        # the sleeve's gold band
    fig.shell(f"arm_{side}", 8.6, 9.4, "gold", offset=0.18, sides=10, upto=0)          # armlet


def _skirt_rows(fig: kit.Figure, rows, back: float, rag: float) -> list:
    n = fig.pick(20, 12, 8)
    y_top, y_hem = rows[0][0], rows[-1][0]
    grid = []
    for i, (y, rs, rf, z) in enumerate(rows):
        s = (y_top - y) / (y_top - y_hem)
        points = []
        for k in range(n):
            a = math.radians(-90.0 + 360.0 * k / n)
            drop = back * ((1.0 - math.cos(a)) / 2.0) ** 1.5 + (rag * (k % 2) if i == len(rows) - 1 else 0.0)
            points.append((rs * math.sin(a), y - drop * s, z + rf * math.cos(a)))
        grid.append((s, points))
    return grid


UNDER = ((41.6, 5.5, 4.1, 0.1), (38.4, 8.0, 6.0, 0.0), (34.4, 9.4, 7.2, 0.0), (30.4, 10.5, 8.1, 0.0))
OVER = ((42.4, 5.9, 4.5, 0.1), (39.0, 8.7, 6.6, 0.0), (35.4, 10.2, 7.8, 0.0), (32.4, 11.2, 8.6, 0.0))


def _skirt(fig: kit.Figure) -> None:
    """Two tiers: white pleats under split team panels that hang longer at the back."""
    skin = fig.leg_skin(30.0, blend=3.0)
    centre = (0.0, 36.0, 0.0)
    fig.grid(_skirt_rows(fig, UNDER, 6.0, 0.0), "extra_a", skin, outward=centre,
             back_rect="lining" if fig.lod == 0 else None, closed=True)
    fig.grid(_skirt_rows(fig, OVER, 5.0, 0.8), "skirt", skin, outward=centre, closed=True)
    inset = [(y, rs - 0.15, rf - 0.15, z) for y, rs, rf, z in OVER]          # a lining inside the hem
    fig.grid(_skirt_rows(fig, inset, 5.0, 0.8)[-2:], "lining", skin, outward=centre, back_rect="lining",
             closed=True, upto=0)


def _boots(fig: kit.Figure) -> None:
    """White ankle boots with a cuff, a gold anklet with bells and a small wing on the outside."""
    for side, sgn in fig.sides:
        fig.shell(f"leg_{side}", 3.4, 8.6, "boot", offset=lambda s: 0.55 - 0.25 * s, sides=10)
        fig.shell(f"leg_{side}", 8.2, 9.0, "gold", offset=0.62, sides=10, upto=1)
        fig.ball((sgn * (HIP + 1.4), 7.6, 0.6), 0.42, "gold", f"shin_{side}", sides=5, upto=0)   # a bell
        root = np.array((sgn * (HIP + 1.6), 6.6, -0.6))
        for k, (dy, dz, w) in enumerate(((2.8, -2.2, 1.3), (1.6, -3.0, 1.1))):
            fig.lock([root, root + (sgn * 0.6, dy * 0.5, dz * 0.4), root + (sgn * 0.9, dy, dz)], w, 0.3,
                     f"shin_{side}", rect="brim", sides=4, up=(sgn, 0, 0), root=0.45, v=(0.0, 1.0), upto=0)


def _charm(fig: kit.Figure) -> None:
    """A glass wind chime on a cord, a gold bell and a paper strip that catches the wind."""
    top, tip = np.array(_CHARM[0]), np.array(_CHARM[1])
    bell = top + (tip - top) * 0.45
    with fig.no_outline():
        fig.sweep([top, bell + (0, 0.9, 0)], (0.12, 0.12), "string", "charm", sides=3, upto=0)
    fig.ball(bell, 0.95, "glass", "charm", sides=6, squash=(1.0, 0.85, 1.0), upto=1)
    fig.ball(bell + (0, 0.75, 0), 0.4, "gold", "charm", sides=6, upto=0)
    fig.sweep([bell - (0, 0.6, 0), tip], [(0.55, 0.06), (0.6, 0.06)], "paper", "charm", sides=4, up=(0, 0, 1),
              upto=0)


def _body(fig: kit.Figure) -> None:
    """The body; above the waist the vest is the torso (the tunic shows below it). The arm is left
    out inside the tight part of the detached sleeve, the legs inside the boots."""
    fig.shell("torso", 33.2, 47.0, "torso", sides=kit.BODY_SIDES["torso"], cap_lo="skin", cap_hi="skin",
              v=(0.5, 1.0))
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.arm(side, hi=12.8)                     # the sleeve hides the arm from 12 to the forearm
        fig.arm(side, lo=19.6)
        fig.hand(side)
        fig.leg(side, lo=7.6)                      # the boot covers the ankle
        fig.foot(side)


def _vest(fig: kit.Figure) -> None:
    """A cropped team vest over the tunic, a rolled white collar under the cowl, gold hem bands."""
    fig.shell("torso", 45.8, 60.4, "torso", offset=lambda s: 0.3 + 0.25 * s, sides=16, v=(0.0, 0.5))
    fig.shell("torso", 45.4, 46.6, "gold", offset=0.62, sides=16, upto=0)
    collar = [(56.5, 7.05, 4.85, 0.3), (57.6, 7.0, 4.9, 0.25), (58.4, 6.0, 4.4, 0.25)]   # bottom up
    fig.tube([fig.ring((0.0, y, z), rs, rf, i / 2.0, "chest") for i, (y, rs, rf, z) in enumerate(collar)], 16,
             (0, 1, 0), (0, 0, 1), "collar")
    low = collar[0]
    fig.tube([fig.ring((0.0, low[0] - 0.35, low[3]), low[1] - 0.05, low[2] - 0.05, 0.0, "chest"),
              fig.ring((0.0, low[0] + 0.25, low[3]), low[1] + 0.12, low[2] + 0.12, 1.0, "chest")], 16,
             (0, 1, 0), (0, 0, 1), "gold", upto=0)


def build(fig: kit.Figure) -> None:
    _body(fig)
    _vest(fig)
    _hair(fig)
    _scarf(fig)
    for side, sgn in fig.sides:
        _sleeve(fig, side, sgn)
    _skirt(fig)
    _sash(fig)
    _scroll_tube(fig)
    _boots(fig)
    _charm(fig)


# --------------------------------------------------------------------------- texture

def _paint_face(canvas: P.Canvas) -> None:
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR_DARK, iris=IRIS,
                                iris_dark=(168, 108, 30), iris_light=(255, 238, 160), eye_shape="round",
                                eye_size=1.14, lash=(36, 66, 76), brow="raised", brow_colour=HAIR_DARK,
                                mouth="line", lip=SKIN, blush=0.95, hairline=3.9, marks=("freckles",)))
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    x = X / 0.8                                    # a wide open grin: a D-shaped mouth, a pink tongue
    depth = 0.74 * np.sqrt(np.clip(1.0 - x * x, 0.0, 1.0))
    top = -2.3 - 0.12 * (1.0 - x * x)
    mouth = (np.abs(x) < 1.0) & (Y < top) & (Y > top - depth)
    img = P.mix(canvas.px("face"), (70, 32, 46), (np.abs(x) < 1.08) & (Y < top + 0.07) & (Y > top - depth - 0.07))
    img = P.mix(img, (150, 50, 70), mouth)
    img = P.mix(img, (240, 128, 140), mouth & (Y < top - depth * 0.55) & (np.abs(x) < 0.8))
    img = P.mix(img, (255, 255, 255), mouth & (Y > top - 0.13) & (np.abs(x) < 0.72))
    canvas.px("face")[...] = img


def _paint_hair(canvas: P.Canvas, rng) -> None:
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng)
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, name="extra_b", ring=0.1, streaks=6, rng=rng)
    u, v = canvas.uv("extra_b")                    # the tails: gold binding near the end, pale tips
    img = P.mix(canvas.px("extra_b"), HAIR_LIGHT, P.band(v, 0.8, 0.9))
    img = P.mix(img, HAIR_TIP, P.band(v, 0.9, 1.0))
    img = P.mix(img, GOLD, P.band(v, 0.7, 0.725) + P.band(v, 0.745, 0.77))
    canvas.px("extra_b")[...] = img
    canvas.set_body("extra_b", 1.0 - P.band(v, 0.7, 0.77))
    canvas.set_spec("extra_b", P.band(v, 0.7, 0.77), 0.6)


def _team_cloth(canvas: P.Canvas, name: str, rng, count: int, depth: float = 0.9) -> None:
    u, v = canvas.uv(name)
    canvas.put(name, P.mix(P.flat(u, TEAM_LIGHT), TEAM_SH, P.folds(rng, u, v, count, depth=depth)))
    canvas.set_team(name, np.ones_like(u))


def _overpaint(canvas: P.Canvas, name: str, layers) -> None:
    """Paints (colour, mask) layers over a team rect and takes them out of the team mask."""
    img, cut = canvas.px(name), np.zeros(canvas.px(name).shape[:2], np.float32)
    for colour, mask in layers:
        img[...] = P.mix(img, colour, mask)
        cut = np.maximum(cut, np.clip(mask, 0.0, 1.0))
    canvas.masks(name)[..., 2] *= 1.0 - cut


def _paint_scarf(canvas: P.Canvas, rng) -> None:
    _team_cloth(canvas, "cloak", rng, 10)
    u, v = canvas.uv("cloak")                      # the cowl: the wraps and a white edge at the top
    wrap = P.band((v * 2.0 + u * 1.5) % 1.0, 0.0, 0.05)
    _overpaint(canvas, "cloak", [(CLOTH, P.band(v, 0.86, 1.0)), (GOLD, P.band(v, 0.82, 0.86)),
                                 (CLOTH_SH, wrap * P.band(v, 0.0, 0.82))])
    _team_cloth(canvas, "headgear", rng, 3, 0.6)
    u, v = canvas.uv("headgear")                   # the ends: white bands, a gold line and a fringe
    _overpaint(canvas, "headgear", [(CLOTH, P.band(v, 0.8, 0.86) + P.band(v, 0.89, 0.92)),
                                    (GOLD, P.band(v, 0.86, 0.89)),
                                    (CLOTH_LIGHT, P.band(v, 0.95, 1.0) * P.stripes(u, 12, 0.6))])


def _swirl(u, v, cu, cv, r):
    """A gold wind swirl: a spiral line."""
    du, dv = (u - cu) / r, (v - cv) / r
    rad, ang = np.hypot(du, dv), np.arctan2(dv, du)
    phase = (rad - (ang + math.pi) / (2.0 * math.pi) * 0.33) % 0.33
    return ((rad < 1.0) & (phase < 0.08)).astype(np.float32)


def _paint_tunic(canvas: P.Canvas) -> None:
    """The torso rect: the cropped team vest on top (v < 0.5: neck to y 46) open over the white
    tunic in a gold-edged V with two gold frog ties and a wind swirl; the white tunic below."""
    u, v = canvas.uv("torso")
    vest = v < 0.5
    y = np.where(vest, 60.4 - v * 2.0 * 14.6, 47.0 - (v - 0.5) * 2.0 * 13.8)
    front = np.abs(u - 0.5)
    half = 0.025 + 0.055 * np.clip((60.0 - y) / 14.0, 0.0, 1.0)
    opening = vest & (front < half)
    edge = vest & (front >= half) & (front < half + 0.018)
    img = P.flat(u, CLOTH)
    img = P.mix(img, CLOTH_SH, (~vest) & (np.minimum(u, 1.0 - u) < 0.05))
    img = P.mix(img, GOLD, (~vest) & (np.abs(y - 45.6) < 0.25))
    canvas.put("torso", img)
    team = vest & ~opening & ~edge
    canvas.set_team("torso", team.astype(np.float32))
    seam = vest & (np.minimum(np.abs(u - 0.25), np.abs(u - 0.75)) < 0.008)
    ties = opening & ((np.abs(y - 52.5) < 0.22) | (np.abs(y - 49.5) < 0.22))
    swirl = _swirl(u, v * 2.0, 0.5, 2.0 * (60.4 - 55.4) / 29.2, 0.025) * opening
    _overpaint(canvas, "torso", [(TEAM_SH, seam.astype(np.float32)), (GOLD, edge.astype(np.float32)),
                                 (GOLD, ties.astype(np.float32)), (GOLD, swirl)])
    canvas.set_spec("torso", (edge | ties).astype(np.float32), 0.5)


def _paint_sleeves(canvas: P.Canvas, rng) -> None:
    _team_cloth(canvas, "sleeve", rng, 6)
    u, v = canvas.uv("sleeve")                     # white cuff, gold lines, a swirl on the outside
    swirl = _swirl(u, v * 0.75, 0.25, 0.42, 0.06) + _swirl(u, v * 0.75, 0.75, 0.42, 0.06)
    _overpaint(canvas, "sleeve", [(CLOTH, P.band(v, 0.78, 1.0)), (GOLD, P.band(v, 0.78, 0.81) + P.band(v, 0.95, 1.0)),
                                  (GOLD, np.clip(swirl, 0, 1))])


def _paint_skirt(canvas: P.Canvas) -> None:
    u, v = canvas.uv("skirt")                      # crisp pleats: a lit face, a shaded face, a dark crease
    x = (u * 20.0) % 1.0
    img = P.mix(P.flat(u, TEAM_LIGHT), TEAM_SH, (x > 0.6).astype(np.float32))
    img = P.mix(img, (112, 112, 124), (np.abs(x - 0.6) < 0.05).astype(np.float32) * P.band(v, 0.08, 1.0))
    canvas.put("skirt", img)
    canvas.set_team("skirt", np.ones_like(u))
                                                   # split panels: white gaps opening toward the hem
    x = (u * 10.0) % 1.0
    open_ = 0.3 * np.clip((v - 0.2) / 0.8, 0.0, 1.0) ** 0.8
    gap = np.abs(x - 0.5) < open_
    seam = (np.abs(x - 0.5) < open_ + 0.04) & ~gap & (v > 0.18)
    gap_shade = gap & (x > 0.5)
    _overpaint(canvas, "skirt", [(CLOTH, gap.astype(np.float32)), (CLOTH_SH, gap_shade.astype(np.float32)),
                                 (GOLD, seam.astype(np.float32)),
                                 (GOLD, P.band(v, 0.9, 0.95) * ~gap), (CLOTH_LIGHT, P.band(v, 0.95, 1.0) * ~gap),
                                 (GOLD, P.band(v, 0.0, 0.04))])
    u, v = canvas.uv("extra_a")                    # white pleats, a pale-blue band, a gold hem
    img = P.mix(P.flat(u, CLOTH), CLOTH_SH, P.stripes(u + 0.02, 20, 0.3) * P.band(v, 0.15, 1.0))
    img = P.mix(img, SECOND, P.band(v, 0.78, 0.9))
    canvas.put("extra_a", P.mix(img, GOLD, P.band(v, 0.92, 0.97)))


def _paint_sash(canvas: P.Canvas, rng) -> None:
    _team_cloth(canvas, "extra_c", rng, 4, 0.5)
    u, v = canvas.uv("extra_c")
    _overpaint(canvas, "extra_c", [(GOLD, P.band(v, 0.06, 0.1) + P.band(v, 0.9, 0.94)),
                                   (CLOTH, P.band(v, 0.94, 1.0))])
    canvas.set_spec("extra_c", P.band(v, 0.06, 0.1) + P.band(v, 0.9, 0.94), 0.5)


def _paint_wings(canvas: P.Canvas) -> None:
    u, v = canvas.uv("brim")                       # feathers: white vane, gold quill, pale-blue tip
    img = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH_SH, P.band(np.abs(u - 0.5), 0.4, 0.5))
    img = P.mix(img, GOLD, P.band(v, 0.8, 1.0))
    img = P.mix(img, GOLD, P.band(np.abs(u - 0.5), 0.0, 0.08) * P.band(v, 0.0, 0.85))
    canvas.put("brim", img, spec=0.4)
    canvas.set_spec("brim", P.band(v, 0.8, 1.0) + P.band(np.abs(u - 0.5), 0.0, 0.08), 0.6)


def _paint_limbs(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    glove.paint(canvas, GLOVES)
    u, v = canvas.uv("leg")                        # white leggings, pale-blue calf wraps from the knee
    legs = P.mix(P.flat(u, CLOTH_LIGHT), CLOTH_SH, P.band(np.abs(u - 0.5), 0.38, 0.5))
    cross = P.band((v * 14.0 + u * 2.0) % 1.0, 0.0, 0.3) + P.band((v * 14.0 - u * 2.0) % 1.0, 0.0, 0.3)
    wraps = P.mix(legs, SECOND, np.clip(cross, 0.0, 1.0))
    wraps = P.mix(wraps, SECOND_SH, P.band(np.abs(u - 0.5), 0.38, 0.5) * np.clip(cross, 0.0, 1.0))
    canvas.px("leg")[...] = P.mix(legs, wraps, P.band(v, 0.52, 1.0))
    canvas.set_body("leg", 0.0)
    u, v = canvas.uv("foot")                       # white boots: gold toe cap, pale-blue laces, a sole line
    shoe = P.mix(P.flat(u, CLOTH), CLOTH_SH, P.band(np.abs(u - 0.5), 0.36, 0.5))
    shoe = P.mix(shoe, SECOND_SH, P.band(np.abs(u - 0.5), 0.0, 0.12) * P.stripes(v * 1.0, 6, 0.4) * P.band(v, 0.2, 0.6))
    shoe = P.mix(shoe, GOLD, P.band(v, 0.82, 1.0) * P.band(np.abs(u - 0.5), 0.0, 0.3))
    canvas.put("foot", P.mix(shoe, GOLD_SH, P.band(np.abs(u - 0.5), 0.45, 0.5)), spec=0.2)


def paint(canvas: P.Canvas, rng) -> None:
    _paint_limbs(canvas)
    _paint_face(canvas)
    _paint_hair(canvas, rng)
    _paint_scarf(canvas, rng)
    _paint_tunic(canvas)
    _paint_sleeves(canvas, rng)
    _paint_skirt(canvas)
    _paint_sash(canvas, rng)
    _paint_wings(canvas)
