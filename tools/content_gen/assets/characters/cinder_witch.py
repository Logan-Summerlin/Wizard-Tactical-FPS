"""Cinder Witch (Ashen Covenant): a cocky fire witch who has burnt her own hat more than once.
Covenant scheme (paint.COVENANT): black cloth, dark navy linings, dark red trim, the team's
crimson on the capelet, the hat's band and brim and the skirt's hem; her ash-white hair and a few
small, bright embers are her accents. She holds a wand.

She wears a huge tattered pointed hat, tilted to one side, with a wide ragged brim, a crooked
scorched tip that still smoulders (it bobs on two swinging joints) and a little lantern hanging
off the brim (it swings). Her ash-white hair turns deep red and then glowing ember at the tips;
most of it goes into one thick side braid on her left that hangs past her waist and ends in a
burning tuft (a chain of four swinging joints). Sharp amber cat eyes, a fanged smirk, a soot
smudge on her cheek. A short ragged capelet over a high flared collar (team colour), a black
dress with a deep-red laced corset over a navy blouse with puffed black sleeves, fingerless
gloves, a black leather belt with pouches, and a skirt cut short at the front and long and
ragged at the back with a navy lining and a team hem, over black and dark red striped stockings
and scuffed buckled black boots.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import kit
from . import paint as P
from .rig import Dangle

NAME = "cinder_witch"
TEAM = "covenant"
TITLE = "Cinder Witch"
BLURB = "A cocky fire witch with a smouldering hat she has burnt more than once and a braid that ends in embers."
FOCUS = "wand"

BUILD = kit.Build(bust=1.0, waist=0.95, hips=1.0, head=1.03)

# Her palette: the Covenant's black, navy and dark red; ash-white hair, brass and embers as accents.
SKIN, SKIN_SHADE = (255, 230, 214), (236, 182, 170)
ASH, ASH_DARK, ASH_LIGHT = (202, 194, 198), (128, 118, 132), (242, 238, 238)
CHAR, CHAR_DARK = P.COVENANT.cloth, P.COVENANT.cloth_shade
NAVY, NAVY_DARK = P.COVENANT.second, P.COVENANT.second_shade
BONE = (226, 216, 200)                # laces and stitches only
RED, RED_DARK = P.COVENANT.trim, P.COVENANT.trim_shade
BRASS = (216, 166, 84)
LEATHER, LEATHER_DARK = (58, 44, 48), (36, 28, 34)
EMBER, EMBER_HOT = (255, 112, 36), (255, 206, 104)
SOOT = (34, 28, 32)

SWATCHES = {
    "brass": P.Swatch(BRASS, spec=0.6),
    "leather": LEATHER,
    "leather_dark": LEATHER_DARK,
    "band": P.Swatch(RED, team=True),          # hat band, braid ties and bow, cuffs: crimson
    "lining": RED_DARK,
    "brim_under": (88, 30, 38),
    "bone": BONE,
    "navy": NAVY,
    "gem": P.Swatch(EMBER, illum=1.0),
    "flame": P.Swatch(EMBER_HOT, illum=1.0),
}

# --------------------------------------------------------------------------- the hat's frame
# The hat sits tilted to her right and a little back: every hat point goes through _hat().
HAT_PIVOT = np.array([0.0, 71.0, 0.0])
_HAT_ROT = Q.to_matrix(Q.chain(Q.rx(-6.0), Q.rz(7.0)))


def _hat(p) -> np.ndarray:
    return HAT_PIVOT + _HAT_ROT @ (np.asarray(p, np.float64) - HAT_PIVOT)


# The crown, untilted: (centre, (radius across, radius front-back)) from the head up to the tip,
# which folds over to her left.
CROWN = (
    ((0.0, 70.8, 0.0), (5.3, 5.5)), ((0.0, 72.8, -0.2), (4.9, 5.1)), ((0.0, 75.6, -0.6), (4.0, 4.2)),
    ((0.0, 78.4, -1.4), (3.2, 3.3)), ((0.2, 81.0, -2.4), (2.5, 2.55)), ((0.6, 83.2, -3.5), (1.9, 1.9)),
    ((1.4, 85.0, -4.5), (1.45, 1.45)), ((3.0, 86.2, -5.4), (1.05, 1.05)), ((4.8, 86.4, -6.0), (0.7, 0.7)),
    ((6.3, 85.5, -6.3), (0.38, 0.38)), ((7.0, 84.2, -6.4), (0.0, 0.0)),
)
BRIM_IN, BRIM_OUT = 5.35, 13.8
LANTERN_AZ = -128.0                   # where the lantern hangs off the brim (her right, behind)

# The braid's centre line: from the tie behind her left ear down past her hip.
BRAID = ((5.3, 68.0, -1.2), (7.2, 64.0, -2.8), (8.0, 59.6, -4.6), (8.4, 52.0, -4.5), (8.9, 44.6, -4.1),
         (9.6, 38.0, -3.8))
BRAID_END = (10.0, 34.6, -3.6)


def _brim_droop(az: float) -> float:
    """How far the brim's rim hangs below its inner edge: floppy at the sides, the front lifted."""
    c = math.cos(math.radians(az))
    return 2.5 - 2.0 * max(c, 0.0) ** 2 - 0.5 * max(-c, 0.0)


def _brim_point(az: float, r: float, droop_share: float) -> np.ndarray:
    a = math.radians(az)
    y = HAT_PIVOT[1] - 0.2 - _brim_droop(az) * droop_share
    return _hat((r * math.sin(a), y, r * math.cos(a)))


def _lantern_hook() -> np.ndarray:
    return _brim_point(LANTERN_AZ, BRIM_OUT - 1.3, 0.85) + np.array([0.0, -0.3, 0.0])


# Her own joints: (name, parent, bind position, how it swings).
JOINTS = [
    ("hat_mid", "head", tuple(_hat(CROWN[3][0])), Dangle(stiffness=160.0, damping=7.0, hang=0.0, limit=20.0)),
    ("hat_tip", "hat_mid", tuple(_hat(CROWN[6][0])), Dangle(tip=tuple(_hat(CROWN[-1][0])), stiffness=90.0,
                                                            damping=5.0, hang=0.15, limit=40.0, radius=0.5)),
    ("lantern", "head", tuple(_lantern_hook()), Dangle(tip=tuple(_lantern_hook() + (0.0, -4.6, 0.0)), stiffness=50.0,
                                                       damping=4.0, hang=1.0, limit=45.0, radius=1.0)),
    ("braid_1", "head", BRAID[0], Dangle(stiffness=70.0, damping=6.0, hang=0.6, limit=35.0, radius=1.4)),
    ("braid_2", "braid_1", BRAID[2], Dangle(stiffness=50.0, damping=5.0, hang=0.85, limit=45.0, radius=1.4)),
    ("braid_3", "braid_2", BRAID[3], Dangle(stiffness=42.0, damping=4.5, hang=0.9, limit=45.0, radius=1.4)),
    ("braid_4", "braid_3", BRAID[4], Dangle(tip=BRAID_END, stiffness=36.0, damping=4.0, hang=0.95, limit=50.0,
                                            radius=1.4)),
    ("skirt_tail", "pelvis", (0.0, 35.0, -5.5), Dangle(tip=(0.0, 21.0, -8.6), stiffness=90.0, damping=6.0,
                                                       hang=0.5, limit=40.0, radius=1.0)),
    ("cape", "chest", (0.0, 57.5, -4.6), Dangle(tip=(0.0, 46.0, -7.4), stiffness=70.0, damping=6.0, hang=0.6,
                                                limit=45.0)),
]

# Attitude: head cocked to one side, chin a touch up.
STANCE = {"head": Q.chain(Q.rz(-5.0), Q.rx(-2.0))}


def _rag(k: int, depth: float) -> float:
    """A deterministic ragged length for column k (every other column torn shorter)."""
    if k % 2 == 0:
        return 0.0
    return depth * (0.55 + 0.45 * abs(math.sin(k * 2.39 + 0.7)))


# --------------------------------------------------------------------------- mesh: hat

def _crown(fig: kit.Figure) -> None:
    skin = fig.chain_skin("head", "hat_mid", "hat_tip")
    path = [_hat(c) for c, _ in CROWN]
    fig.sweep(path, [r for _, r in CROWN], "headgear", skin, sides=12, up=(0, 0, 1), cap_start=False)
    axis = _HAT_ROT @ np.array([0.0, 1.0, 0.0])
    band = [fig.ring(_hat((0, 70.9, 0.0)), 5.45, 5.65, 0.0, "head"), fig.ring(_hat((0, 72.5, -0.18)), 5.05, 5.25, 1.0,
                                                                              "head")]
    fig.tube(band, 12, axis, _HAT_ROT @ np.array([0.0, 0.0, 1.0]), "band")
    buckle = _hat((0.0, 71.7, 5.6))
    fig.box(buckle, (0.75, 0.7, 0.12), "brass", "head", axes=(_HAT_ROT[:, 0], _HAT_ROT[:, 1], _HAT_ROT[:, 2]),
            upto=1)
    fig.gem(_hat((0.0, 71.7, 5.85)), 0.42, "gem", "head", axis=_HAT_ROT[:, 1], length=1.4)


def _brim(fig: kit.Figure) -> None:
    n = fig.pick(30, 18, 12)
    rows = []
    for vv, share in ((0.0, 1.0), (0.5, 0.35), (1.0, 0.0)):
        points = []
        for k in range(n):
            az = 360.0 * k / n
            r = BRIM_IN + (BRIM_OUT - BRIM_IN) * (1.0 - vv)
            if vv == 0.0:
                r -= _rag(k, 2.8)
            points.append(_brim_point(az, r, share))
        rows.append((vv, points))
    fig.grid(rows, "brim", "head", outward=HAT_PIVOT - (0.0, 40.0, 0.0), back_rect="brim_under", closed=True,
             smooth_angle=50.0)


def _lantern(fig: kit.Figure) -> None:
    hook = _lantern_hook()
    skin = fig.chain_skin("lantern")
    top = hook + (0.0, -2.0, 0.0)
    with fig.no_outline():
        fig.sweep([hook, top], (0.09, 0.09), "brass", skin, sides=3, upto=0)
    fig.box(top + (0.0, -1.35, 0.0), (0.62, 1.05, 0.62), "lining", skin, upto=1)
    fig.box(top + (0.0, -0.15, 0.0), (0.8, 0.18, 0.8), "brass", skin, upto=1)
    fig.box(top + (0.0, -2.55, 0.0), (0.8, 0.18, 0.8), "brass", skin, upto=1)
    with fig.no_outline():
        fig.ball(top + (0.0, -1.35, 0.0), 0.72, "flame", skin, sides=6, squash=(1.0, 1.25, 1.0), upto=1)


# --------------------------------------------------------------------------- mesh: hair

BANGS = ((-60, 6.8, 2.4, -4), (-40, 3.4, 2.7, -7), (-20, 3.0, 2.7, -9), (0, 4.8, 2.4, -6), (18, 2.9, 2.7, -8),
         (36, 3.2, 2.6, -6), (58, 6.2, 2.4, -2))


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.5, hairline=70.4, temple=58.0, ear=76.0, nape=62.8, flare=0.4)
    for az, drop, width, sweep in BANGS:
        root = fig.head_point(az * 0.8, 71.4, 0.5)
        mid = fig.head_point(az + sweep * 0.5, 70.0 - drop * 0.35, 0.95)
        tip = fig.head_point(az + sweep, 70.4 - drop, 0.55)
        fig.lock([root, mid, tip], width, 0.85, "head", up=(0, 0, 1), v=(0.05, 0.62), upto=1)
    for side, sgn in fig.sides:                       # side locks framing the face
        path = [fig.head_point(sgn * 78, 70.6, 0.6), fig.head_point(sgn * 84, 66.5, 1.0),
                fig.head_point(sgn * 80, 63.0, 1.2), fig.head_point(sgn * 74, 60.6, 1.5)]
        fig.lock(path, 2.6, 1.1, "head", up=(sgn, 0, 0), v=(0.1, 0.9), upto=1)
    for az in (128, 154, 180, 206, 232):              # short layered back hair over the nape
        a = math.radians(az)
        root = fig.head_point(az, 70.0, 0.5)
        mid = fig.head_point(az, 65.5, 0.95)
        tip = np.array([3.3 * math.sin(a), 61.8, -0.2 + 3.9 * math.cos(a)])
        fig.lock([root, mid, tip], 3.4, 1.2, "head", up=(math.sin(a), 0, math.cos(a)), v=(0.1, 0.75),
                 upto=1 if az % 2 else 2)


def _braid_frame(t: float):
    """Point and tangent of the braid's centre line at arc share t (0 tie .. 1 the braid's end)."""
    pts = [np.asarray(p, np.float64) for p in BRAID]
    seg = [float(np.linalg.norm(b - a)) for a, b in zip(pts, pts[1:])]
    at = t * sum(seg)
    for a, b, length in zip(pts, pts[1:], seg):
        if at <= length or b is pts[-1]:
            s = min(at / length, 1.0)
            return a + (b - a) * s, (b - a) / length
        at -= length
    return pts[-1], (pts[-1] - pts[-2]) / seg[-1]


def _braid(fig: kit.Figure) -> None:
    skin = fig.chain_skin("head", "braid_1", "braid_2", "braid_3", "braid_4")
    # the gathered hair from the side of the head into the tie
    fig.lock([fig.head_point(70, 71.2, 0.3), fig.head_point(96, 69.4, 0.9), np.array(BRAID[0]) + (0.4, -0.4, 0.0)],
             4.4, 2.8, "head", up=(1, 0, 0), root=0.9, v=(0.05, 0.3))
    if fig.lod == 2:
        fig.sweep(list(BRAID) + [BRAID_END], [(1.5, 1.4)] * 6 + [(0.0, 0.0)], "hair", skin, sides=5, up=(1, 0, 0),
                  v=(0.35, 1.0))
    else:
        count = fig.pick(10, 6, 0)
        for i in range(count):
            t0, t1 = (i + 0.1) / count, (i + 1.25) / count
            c0, tan = _braid_frame(t0)
            c1, _ = _braid_frame(min(t1, 1.0))
            side = np.cross(tan, (0.0, 0.0, 1.0) if i % 2 else (1.0, 0.0, 0.3))
            side = side / max(np.linalg.norm(side), 1e-6) * 0.75
            sgn = 1.0 if i % 2 else -1.0
            mid = (c0 + c1) / 2.0
            v0 = 0.3 + 0.55 * i / count
            fig.lock([c0 + side * sgn, mid, c1 - side * sgn], 3.4, 2.6, skin, sides=5, up=(1, 0, 0), root=0.75,
                     v=(v0, v0 + 0.1))
    tie = fig.pick(10, 7, 5)
    end, tan = np.asarray(BRAID[-1]), _braid_frame(1.0)[1]
    for c, axis, r in ((np.asarray(BRAID[0]) + (0.3, -1.4, -0.5), _braid_frame(0.06)[1], 1.6), (end, tan, 1.35)):
        fig.tube([fig.ring(c - axis * 0.5, r, r * 0.92, 0.0, skin), fig.ring(c + axis * 0.5, r, r * 0.92, 1.0, skin)],
                 tie, axis, (0, 0, 1), "band", upto=1)
    knot = np.asarray(BRAID[0]) + (1.7, -1.3, -0.5)            # a red bow on the tie: two loops, two tails
    for dz, dy, length in ((2.4, 1.0, 1.0), (-2.4, 1.0, 1.0), (1.2, -3.2, 1.0), (-0.8, -3.6, 1.0)):
        tip = knot + (0.5, dy, dz)
        fig.lock([knot, (knot + tip) / 2.0 + (0.5, 0.4, 0.0), tip], 1.8, 0.7, skin, rect="band", sides=4,
                 up=(1, 0, 0), root=0.5, v=(0.5, 0.5), upto=1 if dy > 0 else 0)
    # the tuft: flame-shaped locks spilling out under the end band
    for k, (dx, dz, length) in enumerate(((0.0, 0.0, 4.6), (1.0, 0.6, 3.4), (-0.9, 0.5, 3.6), (0.5, -0.9, 3.2),
                                          (-0.3, 1.0, 3.0))):
        if fig.lod == 2 and k:
            break
        a = end + tan * 0.3
        tip = end + tan * length + (dx, 0.0, dz)
        fig.lock([a, (a + tip) / 2.0 + (dx * 0.5, 0.0, dz * 0.5), tip], 2.4, 2.0, skin, sides=5, up=(1, 0, 0),
                 v=(0.62, 1.0), upto=1 if k else 2)


# --------------------------------------------------------------------------- mesh: outfit

SKIRT = ((42.2, 5.3, 4.0, 0.1), (38.6, 7.7, 5.9, 0.0), (34.2, 9.3, 7.3, -0.3), (30.0, 10.4, 8.4, -0.6))
SKIRT_BACK = 9.0                     # how much longer the skirt is at the back than at the front


def _skirt_skin(fig: kit.Figure):
    """Short at the front (follows the thighs); the long back panel swings on its own joint."""
    def skin(p):
        x, y, z = float(p[0]), float(p[1]), float(p[2])
        back = float(np.clip(-z / 6.0, 0.0, 1.0))
        tail = back * float(np.clip((37.0 - y) / 12.0, 0.0, 1.0))
        share = float(np.clip((37.0 - y) / 9.0, 0.0, 1.0)) * 0.9 * (1.0 - back) * (1.0 - tail)
        left = float(np.clip(0.5 + x / 5.0, 0.0, 1.0))
        w = {"pelvis": 1.0 - share - tail, "skirt_tail": tail, "thigh_l": share * left,
             "thigh_r": share * (1.0 - left)}
        (n0, w0), (n1, w1) = sorted(w.items(), key=lambda kv: -kv[1])[:2]
        return fig.skin(n0, n1, w0 / max(w0 + w1, 1e-9))
    return skin


def _skirt_rows(fig: kit.Figure, inset: float) -> list:
    n = fig.pick(24, 15, 10)
    y_top, y_hem = SKIRT[0][0], SKIRT[-1][0]
    rows = []
    for i, (y, rs, rf, z) in enumerate(SKIRT):
        s = (y_top - y) / (y_top - y_hem)
        points = []
        for k in range(n):
            az = -90.0 + 360.0 * k / n
            a = math.radians(az)
            back = ((1.0 - math.cos(a)) / 2.0) ** 1.6
            drop = (SKIRT_BACK * back + (_rag(k, 1.8) if i == len(SKIRT) - 1 else 0.0)) * s
            points.append((max(rs - inset, 1.0) * math.sin(a), y - drop, z + max(rf - inset, 1.0) * math.cos(a)))
        rows.append((s, points))
    return rows


def _skirt(fig: kit.Figure) -> None:
    skin = _skirt_skin(fig)
    centre = (0.0, 34.0, 0.0)
    fig.grid(_skirt_rows(fig, 0.0), "skirt", skin, outward=centre, closed=True)
    fig.grid(_skirt_rows(fig, 0.16)[-2:], "extra_b", skin, outward=centre, back_rect="extra_b", closed=True, upto=1)


MANTLE = ((61.6, 4.5, 4.1, -0.3), (59.6, 6.5, 4.7, -0.3), (57.6, 8.7, 5.9, -0.4), (53.6, 10.2, 7.4, -0.6),
          (50.2, 10.8, 8.0, -0.8))
MANTLE_OPEN = 30.0                    # half-angle of the opening at the front, degrees


def _mantle_skin(fig: kit.Figure):
    """The front and the shoulders ride on the chest; the back's lower part swings on 'cape'."""
    def skin(p):
        y, z = float(p[1]), float(p[2])
        w = float(np.clip(-z / 6.0, 0.0, 1.0)) * float(np.clip((58.0 - y) / 7.0, 0.0, 1.0))
        return fig.skin("cape", "chest", w) if w > 0.5 else fig.skin("chest", "cape", 1.0 - w)
    return skin


def _mantle(fig: kit.Figure) -> None:
    """A short ragged shoulder cloak, open at the front, its top turned up into a collar; a brass
    chain with an ember gem closes it over the blouse."""
    n = fig.pick(19, 11, 7)
    rows = []
    for i, (y, rs, rf, z) in enumerate(MANTLE):
        points = []
        for k in range(n):
            az = MANTLE_OPEN + (360.0 - 2.0 * MANTLE_OPEN) * k / (n - 1)
            a = math.radians(az)
            back = (1.0 - math.cos(a)) / 2.0
            drop = (3.8 * back ** 2 + _rag(k, 2.4)) if i == len(MANTLE) - 1 else 0.0
            points.append((rs * math.sin(a), y - drop, z + rf * math.cos(a)))
        rows.append((i / (len(MANTLE) - 1), points))
    fig.grid(rows, "cloak", _mantle_skin(fig), outward=(0.0, 56.0, 0.0), back_rect="lining")
    edge = [np.array(rows[2][1][0]), np.array(rows[2][1][-1])]
    chain = [edge[0] + (0.0, 0.3, -0.3), (1.8, 57.0, 4.3), (0.0, 56.7, 4.2), (-1.8, 57.0, 4.3),
             edge[1] + (0.0, 0.3, -0.3)]
    with fig.no_outline():
        fig.sweep(chain, (0.13, 0.13), "brass", "chest", sides=4, upto=0)
    fig.gem((0.0, 56.5, 4.45), 0.6, "gem", "chest", axis=(0, 1, 0), length=1.5)


def _pouch(fig: kit.Figure, az: float, size) -> None:
    a = math.radians(az)
    normal = np.array([math.sin(a), 0.0, math.cos(a)])
    tangent = np.array([math.cos(a), 0.0, -math.sin(a)])
    centre = fig.torso_point(az, 40.6, 1.4 + size[2])
    fig.box(centre, size, "leather", ("pelvis", "spine", 0.8), axes=(tangent, (0, 1, 0), normal), upto=1)
    fig.box(centre + normal * (size[2] + 0.05) + (0.0, size[1] * 0.45, 0.0), (size[0] * 1.02, size[1] * 0.45, 0.08),
            "leather_dark", ("pelvis", "spine", 0.8), axes=(tangent, (0, 1, 0), normal), upto=0)


def _outfit(fig: kit.Figure) -> None:
    fig.shell("torso", 42.6, 50.6, "extra_a", offset=0.35, sides=14)            # the laced corset
    fig.shell("torso", 41.8, 43.4, "leather", offset=0.75, sides=14, upto=1)    # the belt over the skirt's top
    fig.box(fig.torso_point(0, 42.6, 0.95), (0.7, 0.75, 0.12), "brass", "spine", upto=1)
    _pouch(fig, -55.0, (1.0, 1.25, 0.55))
    _pouch(fig, 62.0, (0.8, 1.0, 0.45))
    _skirt(fig)
    _mantle(fig)
    for side, _ in fig.sides:
        fig.shell(f"arm_{side}", 5.4, 17.8, "sleeve", offset=lambda s: 0.3 + 0.8 * math.sin(math.pi * s ** 0.8),
                  sides=10)                                                       # puffed blouse sleeves
        fig.shell(f"arm_{side}", 17.2, 20.4, "band", offset=lambda s: 0.35 + 0.5 * s, sides=10, upto=1)  # cuffs
        fig.shell(f"leg_{side}", 3.6, 17.6, "extra_c", offset=lambda s: 0.62 - 0.32 * s, sides=10)        # boots
        fig.shell(f"leg_{side}", 16.4, 18.6, "leather_dark", offset=0.95, sides=10, upto=1)          # boot cuffs


def build(fig: kit.Figure) -> None:
    fig.torso()
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.arm(side, lo=15.5)
        fig.hand(side)
        fig.leg(side, lo=15.0)
        fig.foot(side, size=0.9, heel=0.8)
    _hair(fig)
    _braid(fig)
    _crown(fig)
    _brim(fig)
    _lantern(fig)
    _outfit(fig)


# --------------------------------------------------------------------------- texture

def _paint_face(canvas: P.Canvas) -> None:
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=ASH_DARK, iris=(255, 166, 40),
                                iris_dark=(170, 62, 22), iris_light=(255, 232, 140), eye_shape="cat", eye_size=1.04,
                                pupil="slit", lash=(46, 30, 36), lash_weight=1.3, eyeshadow=(178, 62, 58),
                                brow="raised", brow_colour=(96, 84, 96), mouth="smirk", lip=(176, 66, 72), blush=0.45,
                                blush_colour=(255, 140, 120), marks=("fangs",)))
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    smudge = ((np.hypot((X - 3.1) / 0.5, (Y + 2.0 + 0.15 * (X - 3.1)) / 0.16) < 1.0) |
              (np.hypot((X - 2.7) / 0.22, (Y + 2.25) / 0.1) < 1.0))                 # a soot smudge
    img = P.mix(canvas.px("face"), (196, 170, 172), smudge)
    y0 = -2.42 - 0.015                                             # the smirk's line under the fang
    fang = (Y < y0) & (Y > y0 - 0.3 + np.abs(X - 0.32) * 2.2)
    rim = (Y < y0 + 0.02) & (Y > y0 - 0.37 + np.abs(X - 0.32) * 2.2) & (np.abs(X - 0.32) < 0.17)
    corner = (np.abs(X - 0.68) < 0.035) & (Y > -2.42 + 0.06) & (Y < -2.42 + 0.2)
    img = P.mix(P.mix(img, (150, 56, 64), rim | corner), (255, 255, 255), fang)
    canvas.px("face")[...] = img


def _paint_hair(canvas: P.Canvas, rng) -> None:
    P.paint_hair(canvas, ASH, ASH_DARK, ASH_LIGHT, ring=0.2, streaks=9, rng=rng)
    u, v = canvas.uv("hair")
    img = canvas.px("hair")
    red = P.zigzag(u, v, 9, 0.66, 0.08)
    ember = P.zigzag(u + 0.05, v, 9, 0.8, 0.07)
    hot = P.zigzag(u, v, 9, 0.92, 0.04)
    img[...] = P.mix(P.mix(P.mix(img, RED, red), EMBER, ember), EMBER_HOT, hot)
    canvas.set_glow("hair", ember * 0.7 + hot * 0.3)


def _paint_hat(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("headgear")
    crown = P.mix(P.flat(u, CHAR), CHAR_DARK, P.folds(rng, u, v, 5, depth=0.9))
    crown = P.mix(crown, P.COVENANT.cloth_light, P.band(np.abs(u - 0.38), 0.0, 0.025) * P.band(v, 0.05, 0.6))
    canvas.put("headgear", crown)
    canvas.set_team("headgear", P.band(v, 0.03, 0.17))           # a crimson band round the crown
    burnt = P.zigzag(u, v, 7, 0.6, 0.1)
    patch = P.band(np.abs(u - 0.42), 0.0, 0.07) * P.band(v, 0.2, 0.36)
    stitch = (P.band(np.abs(np.abs(u - 0.42) - 0.07), 0.0, 0.008) * P.band(v, 0.2, 0.36) +
              P.band(np.abs(u - 0.42), 0.0, 0.07) * (P.band(np.abs(v - 0.2), 0.0, 0.006) +
                                                      P.band(np.abs(v - 0.36), 0.0, 0.006))) * P.stripes(u + v, 60)
    img = P.mix(P.mix(canvas.px("headgear"), RED_DARK, patch), BONE, np.clip(stitch, 0, 1))
    canvas.masks("headgear")[..., 2] *= 1.0 - patch
    embers = P.zigzag(u + 0.07, v, 11, 0.86, 0.06)
    img = P.mix(P.mix(img, CHAR_DARK, burnt), EMBER, embers)
    canvas.px("headgear")[...] = img
    canvas.set_glow("headgear", embers)

    u, v = canvas.uv("brim")
    brim = P.mix(P.flat(u, CHAR), CHAR_DARK, P.folds(rng, u, v, 10, depth=0.9))
    canvas.put("brim", brim)
    ember_band = P.band(v, 0.1, 0.36)                            # a wide team band round the outer brim
    canvas.set_team("brim", ember_band)
    canvas.px("brim")[...] = P.mix(P.mix(canvas.px("brim"), RED, P.band(v, 0.36, 0.4)), SOOT,
                                   1.0 - P.zigzag(u, v, 15, 0.08, 0.1))
    canvas.masks("brim")[..., 2] *= P.zigzag(u, v, 15, 0.08, 0.1)


def _paint_outfit(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("torso")                                    # the dress: blouse front over the bust
    dress = P.mix(P.flat(u, CHAR), CHAR_DARK, P.band(np.abs(u - 0.5), 0.33, 0.5))
    blouse = P.band(np.abs(u - 0.5), 0.0, 0.09) * P.band(v, 0.0, 0.4)
    dress = P.mix(dress, NAVY, blouse)
    dress = P.mix(dress, BRASS, blouse * (np.hypot((u - 0.5) * 24, ((v * 14) % 1.0) - 0.5) < 0.28))
    canvas.put("torso", dress)

    u, v = canvas.uv("extra_a")                                  # corset: deep red, bones, front lacing
    corset = P.mix(P.flat(u, RED), RED_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5) + P.stripes(u + 0.02, 8, 0.06))
    lace = P.band(np.abs(np.abs(u - 0.5) - 0.06 * np.abs(((v * 6) % 1.0) * 2 - 1)), 0.0, 0.012)
    corset = P.mix(corset, CHAR_DARK, P.band(np.abs(u - 0.5), 0.0, 0.05))
    corset = P.mix(corset, BONE, lace * P.band(np.abs(u - 0.5), 0.0, 0.06))
    canvas.put("extra_a", corset, spec=0.15)
    canvas.set_team("extra_a", 1.0 - np.clip(P.band(np.abs(u - 0.5), 0.0, 0.06) + P.band(v, 0.0, 0.05) +
                                             P.band(v, 0.95, 1.0), 0.0, 1.0))      # the corset is a team panel
    canvas.px("extra_a")[...] = P.mix(canvas.px("extra_a"), BRASS, P.band(v, 0.0, 0.05) + P.band(v, 0.95, 1.0))

    u, v = canvas.uv("skirt")                                    # skirt: charcoal folds, ember hem, scorch
    skirt = P.mix(P.flat(u, CHAR), CHAR_DARK, P.folds(rng, u, v, 18))
    canvas.put("skirt", skirt)
    hem = P.band(v, 0.76, 1.0)
    canvas.set_team("skirt", hem)
    trim = P.band(v, 0.73, 0.76)
    canvas.px("skirt")[...] = P.mix(P.mix(canvas.px("skirt"), RED, trim), SOOT, P.zigzag(u, v, 26, 0.93, 0.07))

    u, v = canvas.uv("extra_b")                                  # skirt lining: navy
    canvas.put("extra_b", P.mix(P.flat(u, NAVY), NAVY_DARK, P.folds(rng, u, v, 14)))

    u, v = canvas.uv("cloak")                                    # capelet and collar: team colour, a sigil
    cloak = P.mix(P.flat(u, (205, 205, 205)), (150, 150, 150), P.folds(rng, u, v, 6, depth=0.8))
    canvas.put("cloak", cloak)
    canvas.set_team("cloak", np.ones_like(u))
    X, Y = (u - 0.5) * 55.0, v * 11.4                            # inches across the back and down
    r = np.hypot(X, Y - 5.6)
    ring = np.abs(r - 2.5) < 0.22
    rise = np.clip((Y - 3.9) / 3.4, 0.0, 1.0)
    flame = (np.abs(X - 0.35 * np.sin(rise * 6.0)) < 1.0 * np.sin(rise * math.pi * 0.92) ** 0.8) & (Y < 7.3)
    rays = (r > 2.95) & (r < 3.7) & (np.cos(8.0 * np.arctan2(Y - 5.6, X)) > 0.8)
    sigil = (ring | flame | rays).astype(np.float32)
    scorch = P.zigzag(u, v, 13, 0.86, 0.1)
    canvas.px("cloak")[...] = P.mix(P.mix(canvas.px("cloak"), CHAR_DARK, sigil), SOOT, scorch)
    canvas.masks("cloak")[..., 2] *= (1.0 - sigil) * (1.0 - scorch)

    u, v = canvas.uv("sleeve")                                   # puffed sleeves: black, a navy slash
    sleeve = P.mix(P.flat(u, CHAR), CHAR_DARK, P.folds(rng, u, v, 7, depth=1.0) + P.band(np.abs(u - 0.5), 0.38, 0.5))
    sleeve = P.mix(sleeve, NAVY, P.band(np.abs(u - 0.5), 0.0, 0.06) * P.band(v, 0.15, 0.85))
    canvas.put("sleeve", P.mix(sleeve, P.COVENANT.cloth_light, P.band(np.abs(u - 0.42), 0.0, 0.015)))

    u, v = canvas.uv("extra_c")                                  # boots: laced front, scuffs
    boot = P.mix(P.flat(u, LEATHER), LEATHER_DARK, P.band(np.abs(u - 0.5), 0.34, 0.5))
    laces = P.band(np.abs(np.abs(u - 0.5) - 0.05 * np.abs(((v * 7) % 1.0) * 2 - 1)), 0.0, 0.012)
    boot = P.mix(boot, BONE, laces * P.band(np.abs(u - 0.5), 0.0, 0.06) * P.band(v, 0.1, 0.95))
    boot = P.mix(boot, (150, 108, 88), P.scatter(rng, u, v, 6, 0.05, canvas.aspect("extra_c")))
    boot = P.mix(boot, BRASS, P.band(v, 0.62, 0.66) * P.band(np.abs(u - 0.75), 0.0, 0.08))
    canvas.put("extra_c", boot, spec=0.12)


def _paint_limbs(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    P.paint_bands(canvas, "arm", [(0.0, 1.0, CHAR), (0.86, 0.9, RED)])          # fingerless gloves
    P.paint_bands(canvas, "hand", [(0.0, 0.55, CHAR), (0.0, 0.06, RED)])
    stocking_top = (37.6 - 28.4) / (37.6 - 15.0)
    P.paint_bands(canvas, "leg", [(stocking_top, 1.0, RED_DARK), (stocking_top, stocking_top + 0.04, BRASS)])
    u, v = canvas.uv("leg")
    canvas.px("leg")[...] = P.mix(canvas.px("leg"), CHAR, P.band(v, stocking_top + 0.04, 1.0) * P.stripes(v, 16, 0.5))
    u, v = canvas.uv("foot")
    shoe = P.mix(P.flat(u, LEATHER), LEATHER_DARK, P.band(np.abs(u - 0.5), 0.34, 0.5))
    shoe = P.mix(shoe, (150, 108, 88), P.band(v, 0.8, 0.9) * P.band(np.abs(u - 0.5), 0.0, 0.2))
    canvas.put("foot", shoe, spec=0.12)


def paint(canvas: P.Canvas, rng) -> None:
    _paint_limbs(canvas)
    _paint_face(canvas)
    _paint_hair(canvas, rng)
    _paint_hat(canvas, rng)
    _paint_outfit(canvas, rng)
