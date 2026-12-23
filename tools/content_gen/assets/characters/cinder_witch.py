"""Cinder Witch (Ashen Covenant): a cocky fire witch who has burnt her own hat more than once.
Covenant scheme (paint.COVENANT): black cloth, dark navy sleeves and linings, dark red trim, the
team's crimson on the capelet, the hat's band and brim edge, the bodice's front panel, the
overskirt's lining and the skirt's hem; her ash-white hair and a few small, bright embers (hat
tip, braid end, lantern, scorched hems) are her accents. She holds a staff.

She wears a huge pointed hat tilted to her left: a crumpled crown with a patched, smouldering tip
that kinks back and folds over (it bobs on two swinging joints), a crimson band with a brass
buckle, a wide wavy brim with a burnt, ragged edge and a little lantern hanging off it (it
swings). Her ash-white hair is a layered cut (two layers of pointed bangs, long side locks to the
jaw, two tiers of back locks that flick out over the nape) whose tips redden and then glow like
embers; most of it goes into one thick side braid on her left, tied with a red bow, that hangs
past her waist and ends in a burning tuft (a chain of four swinging joints). Sharp amber cat eyes,
a fanged smirk, a soot smudge on her cheek. A short ragged capelet tied with a crimson bow and
ember brooch over a navy stand collar, a fitted black dress with a laced crimson bodice panel and
a navy button placket, puffed navy sleeves slashed in black, furnace gauntlets, a leather belt
with pouches; a skirt cut short at the front and long at the back (crimson hem, navy lining) under
a black overskirt that is open at the front, its edges turned back to show the crimson lining,
scorched at its hem; black bloomers, black and crimson striped stockings, and tall laced boots
with dark red fold-down tops and buckled ankle straps.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import glove, kit
from . import paint as P
from .rig import Dangle

NAME = "cinder_witch"
TEAM = "covenant"
TITLE = "Cinder Witch"
BLURB = "A cocky fire witch with a smouldering hat she has burnt more than once and a braid that ends in embers."
FOCUS = "staff"

BUILD = kit.Build(bust=1.0, waist=0.95, hips=1.0, head=1.03)

# Her palette: the Covenant's black, navy and dark red; ash-white hair, brass and embers as accents.
SKIN, SKIN_SHADE = (255, 230, 214), (236, 182, 170)
ASH, ASH_MID, ASH_DARK, ASH_LIGHT = (226, 220, 228), (186, 176, 196), (140, 128, 152), (252, 250, 252)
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
    "lining_team": P.Swatch(RED, team=True),    # the overskirt's lining
    "navy": NAVY,
    "gem": P.Swatch(EMBER, illum=1.0),
    "flame": P.Swatch(EMBER_HOT, illum=1.0),
}
# Furnace gauntlets: scorched leather, a brass plate with an ember in it, a brass buckle.
GLOVES = glove.Look((84, 60, 58), LEATHER_DARK, (132, 96, 82), trim=RED, plate=BRASS, gem=EMBER,
                    buckle=BRASS, seam=BONE, team=True)

# --------------------------------------------------------------------------- the hat's frame
# The hat sits tilted to her left (clear of the staff in her raised right hand) and a little back:
# every hat point goes through _hat().
HAT_PIVOT = np.array([0.0, 71.0, 0.0])
_HAT_ROT = Q.to_matrix(Q.chain(Q.rx(-6.0), Q.rz(-7.0)))


def _hat(p) -> np.ndarray:
    return HAT_PIVOT + _HAT_ROT @ (np.asarray(p, np.float64) - HAT_PIVOT)


# The crown, untilted: (centre, (radius across, radius front-back)) from the head up to the tip,
# which folds over to her left.
CROWN = (
    ((0.0, 70.8, 0.0), (5.3, 5.5)), ((0.0, 72.8, -0.2), (5.0, 5.2)), ((0.0, 75.0, -0.4), (4.4, 4.5)),
    ((0.3, 77.0, -0.5), (3.25, 3.35)), ((0.0, 78.8, -1.3), (3.55, 3.4)), ((-0.5, 81.2, -3.0), (2.6, 2.5)),
    ((-0.2, 83.4, -4.8), (1.85, 1.85)), ((1.4, 85.4, -5.9), (1.4, 1.4)), ((3.6, 86.3, -6.2), (1.0, 1.0)),
    ((5.7, 85.6, -5.8), (0.7, 0.7)), ((7.0, 83.9, -5.3), (0.4, 0.4)), ((7.5, 81.8, -5.0), (0.0, 0.0)),
)                                     # a crumpled dent at 77, a kink back at 83, the tip folded over and down
BRIM_IN, BRIM_OUT = 5.35, 14.6
BRIM_WAVES = 5                        # the brim's rim rises and falls this many times round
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
    wave = 0.75 * math.sin(math.radians(az * BRIM_WAVES + 40.0)) * (r - BRIM_IN) / (BRIM_OUT - BRIM_IN)
    y = HAT_PIVOT[1] - 0.2 - _brim_droop(az) * droop_share + wave
    return _hat((r * math.sin(a), y, r * math.cos(a)))


def _lantern_hook() -> np.ndarray:
    return _brim_point(LANTERN_AZ, BRIM_OUT - 1.3, 0.85) + np.array([0.0, -0.3, 0.0])


# Her own joints: (name, parent, bind position, how it swings).
JOINTS = [
    ("hat_mid", "head", tuple(_hat(CROWN[3][0])), Dangle(stiffness=160.0, damping=7.0, hang=0.0, limit=20.0)),
    ("hat_tip", "hat_mid", tuple(_hat(CROWN[7][0])), Dangle(tip=tuple(_hat(CROWN[-1][0])), stiffness=90.0,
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
    fig.sweep(path, [r for _, r in CROWN], "headgear", skin, sides=14, up=(0, 0, 1), cap_start=False)
    axis = _HAT_ROT @ np.array([0.0, 1.0, 0.0])
    band = [fig.ring(_hat((0, 70.9, 0.0)), 5.5, 5.7, 0.0, "head"), fig.ring(_hat((0, 73.6, -0.3)), 4.95, 5.1, 1.0,
                                                                            "head")]
    fig.tube(band, 12, axis, _HAT_ROT @ np.array([0.0, 0.0, 1.0]), "band")
    axes = (_HAT_ROT[:, 0], _HAT_ROT[:, 1], _HAT_ROT[:, 2])     # a square brass buckle with a dark centre
    fig.box(_hat((0.0, 72.25, 5.55)), (1.15, 1.05, 0.14), "brass", "head", axes=axes, upto=2)
    fig.box(_hat((0.0, 72.25, 5.66)), (0.6, 0.55, 0.08), "leather_dark", "head", axes=axes, upto=0)
    fig.gem(_hat((0.0, 72.25, 5.95)), 0.42, "gem", "head", axis=_HAT_ROT[:, 1], length=1.4)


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
    fig.grid(rows, "brim", "head", outward=HAT_PIVOT - (0.0, 40.0, 0.0), back_rect="brim", closed=True,
             smooth_angle=50.0)


def _lantern(fig: kit.Figure) -> None:
    hook = _lantern_hook()
    skin = fig.chain_skin("lantern")
    top = hook + (0.0, -2.0, 0.0)
    with fig.no_outline():
        fig.sweep([hook, top], (0.09, 0.09), "brass", skin, sides=3, upto=0)
    fig.box(top + (0.0, -1.35, 0.0), (0.62, 1.05, 0.62), "lining", skin, upto=0)
    fig.box(top + (0.0, -0.15, 0.0), (0.8, 0.18, 0.8), "brass", skin, upto=0)
    fig.box(top + (0.0, -2.55, 0.0), (0.8, 0.18, 0.8), "brass", skin, upto=0)
    with fig.no_outline():
        fig.ball(top + (0.0, -1.35, 0.0), 0.72, "flame", skin, sides=6, squash=(1.0, 1.25, 1.0), upto=1)


# --------------------------------------------------------------------------- mesh: hair

# Bangs: (azimuth, drop of the tip below the hairline, width, sideways sweep of the tip in
# degrees). Thin pointed locks parted off-centre (at az 10): short over the eyes so both irises stay
# clear (the eyes span |az| 12..48), long between the eyes and at the temples. A wider, shorter
# back layer fills the gaps between them.
BANGS = ((-66, 5.6, 2.0, -4), (-56, 4.0, 1.8, -6), (-46, 2.0, 1.7, -8), (-36, 1.5, 1.7, -8), (-26, 2.1, 1.8, -7),
         (-16, 1.7, 1.7, -6), (-7, 3.6, 1.8, -5), (3, 4.3, 1.7, -3), (14, 1.6, 1.6, 6), (24, 2.0, 1.7, 8),
         (34, 1.5, 1.7, 8), (44, 1.9, 1.7, 9), (55, 3.8, 1.8, 7), (66, 5.2, 2.0, 4))
BANGS_BACK = ((-50, 2.6, 2.8, -4), (-25, 1.3, 3.0, -4), (0, 2.4, 3.0, 0), (25, 1.3, 3.0, 4), (50, 2.4, 2.8, 4))
HAIR_ROOT_Y = 71.8                     # where the bangs leave the cap: the highlight band sits a set distance below


def _length_v(path, v0: float = 0.05) -> tuple:
    """v range of a lock that maps the hair rect by length from the root, so the highlight band
    (v about 0.2) lies at the same distance below the root on every lock: one continuous band."""
    length = sum(float(np.linalg.norm(np.asarray(b) - np.asarray(a))) for a, b in zip(path, path[1:]))
    return (v0, min(v0 + 0.075 * length, 0.62))


def _bangs(fig: kit.Figure) -> None:
    for az, drop, width, sweep in BANGS:
        path = [fig.head_point(az * 0.8, HAIR_ROOT_Y, 0.6),
                fig.head_point(az + sweep * 0.35, 70.2 - drop * 0.3, 0.85),
                fig.head_point(az + sweep * 0.75, 70.1 - drop * 0.75, 0.62),
                fig.head_point(az + sweep, 70.3 - drop, 0.4)]
        keep = 1 if abs(az) < 50 else 0
        fig.lock(path, width, 0.7, "head", sides=4, up=(0, 0, 1), root=0.85, v=_length_v(path), upto=keep)
    for az, drop, width, sweep in BANGS_BACK:
        path = [fig.head_point(az * 0.8, HAIR_ROOT_Y, 0.5), fig.head_point(az + sweep * 0.5, 70.0 - drop * 0.5, 0.75),
                fig.head_point(az + sweep, 70.3 - drop, 0.4)]
        fig.lock(path, width, 0.9, "head", up=(0, 0, 1), root=0.8, v=_length_v(path), upto=2 if abs(az) < 30 else 1)
    # a stray lock that falls from the part across the brow between the eyes
    path = [fig.head_point(12, HAIR_ROOT_Y, 1.0), fig.head_point(4, 70.0, 1.35), fig.head_point(-4, 68.2, 1.1),
            fig.head_point(-1, 66.8, 0.8)]
    fig.lock(path, 1.2, 0.55, "head", sides=4, up=(0, 0, 1), root=0.7, v=_length_v(path), upto=0)


def _side_locks(fig: kit.Figure) -> None:
    """Two locks each side: a long one that frames the cheek down past the jaw (beside the face,
    not over it), a short one before the ear."""
    for _, sgn in fig.sides:
        path = [fig.head_point(sgn * 76, 71.0, 0.7), fig.head_point(sgn * 86, 67.5, 1.1),
                fig.head_point(sgn * 86, 64.2, 1.3), fig.head_point(sgn * 82, 61.4, 1.6),
                fig.head_point(sgn * 78, 59.4, 1.9)]
        fig.lock(path, 2.6, 1.1, "head", up=(sgn, 0, 0), root=0.8, v=_length_v(path, 0.08))
        path = [fig.head_point(sgn * 96, 70.6, 0.7), fig.head_point(sgn * 100, 67.0, 1.2),
                fig.head_point(sgn * 98, 64.0, 1.3)]
        fig.lock(path, 2.4, 1.0, "head", up=(sgn, 0, 0), root=0.8, v=_length_v(path, 0.08), upto=0)


def _back_hair(fig: kit.Figure) -> None:
    """Two tiers of layered locks over the nape that flick out above the collar: volume at the back."""
    for tier, (y_root, y_mid, y_tip, out, azs) in enumerate((
            (69.6, 66.4, 63.6, 2.2, (112, 146, 180, 214, 248)),
            (68.6, 64.6, 61.0, 3.0, (128, 163, 197, 232)))):
        for k, az in enumerate(azs):
            a = math.radians(az)
            root = fig.head_point(az, y_root, 0.3 + 0.2 * tier)       # under the brim
            mid = fig.head_point(az, y_mid, 1.25 + 0.3 * tier)
            tip = np.array([(3.4 + out) * math.sin(a), y_tip, -0.3 + (3.8 + out) * math.cos(a)])
            flick = tip + np.array([0.9 * math.sin(a), -0.6, 0.9 * math.cos(a)])
            keep = (2 if k % 2 == 0 else 1) if tier else (1 if k % 2 else 0)    # the outer tier is the silhouette
            fig.lock([root, mid, tip, flick], 4.4 - 0.3 * tier, 1.3, "head", up=(math.sin(a), 0, math.cos(a)),
                     root=0.8, v=(0.1, 0.6), upto=keep)


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.6, hairline=70.4, temple=58.0, ear=76.0, nape=62.8, flare=0.9)
    _bangs(fig)
    _side_locks(fig)
    _back_hair(fig)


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
    fig.lock([fig.head_point(70, 69.8, 0.3), fig.head_point(96, 68.4, 0.7), np.array(BRAID[0]) + (0.4, -0.6, 0.0)],
             3.8, 2.6, "head", up=(1, 0, 0), root=0.9, v=(0.05, 0.3))
    if fig.lod == 2:
        fig.sweep(list(BRAID) + [BRAID_END], [(1.7, 1.5)] * 6 + [(0.0, 0.0)], "hair", skin, sides=5, up=(1, 0, 0),
                  v=(0.35, 1.0))
    else:
        count = fig.pick(9, 6, 0)
        for i in range(count):
            t0, t1 = (i + 0.1) / count, (i + 1.25) / count
            c0, tan = _braid_frame(t0)
            c1, _ = _braid_frame(min(t1, 1.0))
            side = np.cross(tan, (0.0, 0.0, 1.0) if i % 2 else (1.0, 0.0, 0.3))
            side = side / max(np.linalg.norm(side), 1e-6) * 0.75
            sgn = 1.0 if i % 2 else -1.0
            mid = (c0 + c1) / 2.0
            v0 = 0.3 + 0.55 * i / count
            fig.lock([c0 + side * sgn, mid, c1 - side * sgn], 3.9, 2.9, skin, sides=5, up=(1, 0, 0), root=0.75,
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


def _skirt_point(s: float, az: float, outset: float, rag: float) -> tuple:
    """A point of the skirt's surface at share s (0 waist .. 1 hem) and azimuth az, `outset`
    inches outside the skirt's profile; `rag` inches of extra (torn) length."""
    ys = [r[0] for r in SKIRT]
    y = ys[0] + (ys[-1] - ys[0]) * s
    rs, rf, z = (float(np.interp(-y, [-v for v in ys], [r[k] for r in SKIRT])) for k in (1, 2, 3))
    a = math.radians(az)
    back = ((1.0 - math.cos(a)) / 2.0) ** 1.6
    drop = (SKIRT_BACK * back + rag) * s
    return (max(rs + outset, 1.0) * math.sin(a), y - drop, z + max(rf + outset, 1.0) * math.cos(a))


def _skirt_rows(fig: kit.Figure, outset: float, shares, az0: float = -90.0, span: float = 360.0,
                rag: float = 1.8) -> list:
    """Rows of a skirt layer: `shares` of the skirt from the waist, columns over `span` degrees."""
    closed = span >= 360.0
    n = fig.pick(24, 15, 10) if closed else fig.pick(17, 10, 6)
    rows = []
    for i, s in enumerate(shares):
        last = i == len(shares) - 1
        points = [_skirt_point(s, az0 + span * k / (n if closed else n - 1), outset * (0.4 + 0.6 * s),
                               _rag(k, rag) if last else 0.0) for k in range(n)]
        rows.append((s / shares[-1], points))
    return rows


OVERSKIRT_OPEN = 52.0                # half-angle of the overskirt's opening at the front, degrees
OVERSKIRT_SHARES = (0.0, 0.4, 0.8)
OVERSKIRT_OUTSET = 0.75
REVERS = 26.0                         # how far (degrees) each front edge turns back at the hem


def _overskirt_rows(fig: kit.Figure) -> list:
    """The overskirt round her sides and back; each front edge turns back on itself in a revers
    that is nothing at the waist and widest at the hem, so the crimson lining shows from the front
    as two falling triangles."""
    rows = _skirt_rows(fig, OVERSKIRT_OUTSET, OVERSKIRT_SHARES, OVERSKIRT_OPEN, 360.0 - 2.0 * OVERSKIRT_OPEN, rag=2.6)
    out = []
    for (vv, points), s in zip(rows, OVERSKIRT_SHARES):
        turn = REVERS * s / OVERSKIRT_SHARES[-1]
        lift = 0.5 + 0.6 * s
        left = _skirt_point(s, OVERSKIRT_OPEN + turn, OVERSKIRT_OUTSET * (0.4 + 0.6 * s) + lift, 0.0)
        right = _skirt_point(s, 360.0 - OVERSKIRT_OPEN - turn, OVERSKIRT_OUTSET * (0.4 + 0.6 * s) + lift, 0.0)
        out.append((vv, [left] + list(points) + [right]))
    return out


def _skirt(fig: kit.Figure) -> None:
    """The dress's skirt (crimson hem) with a navy lining, under a shorter black overskirt that
    is open at the front and lined in crimson: two layers that flare out."""
    skin = _skirt_skin(fig)
    centre = (0.0, 34.0, 0.0)
    fig.grid(_skirt_rows(fig, 0.0, (0.0, 1 / 3, 2 / 3, 1.0)), "skirt", skin, outward=centre, closed=True)
    fig.grid(_skirt_rows(fig, -0.16, (2 / 3, 1.0)), "navy", skin, outward=centre, back_rect="navy", closed=True,
             upto=0)
    fig.grid(_overskirt_rows(fig), "extra_b", skin, outward=centre, back_rect="lining_team")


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
    """A short ragged shoulder cloak, open at the front, its top turned up into a collar; crimson
    ribbons tie it in a bow at the collarbone."""
    n = fig.pick(15, 9, 7)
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
    _clasp(fig, np.array(rows[2][1][0]), np.array(rows[2][1][-1]))


BOW = np.array([0.0, 57.9, 4.55])     # the capelet's clasp: a crimson bow at the collarbone


def _clasp(fig: kit.Figure, edge_l: np.ndarray, edge_r: np.ndarray) -> None:
    """A ribbon from each front edge of the capelet into a crimson bow with an ember brooch."""
    for edge in (edge_l, edge_r):
        fig.sweep([edge + (0.0, 0.2, -0.2), (edge + BOW) / 2.0 + (0.0, 0.0, 0.3), BOW], (0.32, 0.1), "band", "chest",
                  sides=4, up=(0, 1, 0), upto=0)
    for dx, dy, length in ((2.0, 0.9, 1.0), (-2.0, 0.9, 1.0), (1.0, -2.8, 1.0), (-1.2, -3.2, 1.0)):
        tip = BOW + (dx, dy, 0.35 if dy > 0 else 0.1)
        bend = (BOW + tip) / 2.0 + (0.0, 0.6 if dy > 0 else 0.0, 0.45)
        fig.lock([BOW, bend, tip], 1.5, 0.45, "chest", rect="band", sides=4, up=(0, 0, 1), root=0.55, v=(0.5, 0.5),
                 upto=1 if dy > 0 else 0)
    fig.gem(BOW + (0.0, 0.0, 0.45), 0.55, "gem", "chest", axis=(0, 1, 0), length=1.5)


def _collar(fig: kit.Figure) -> None:
    """A navy stand collar round the neck, inside the capelet's turned-up collar."""
    rings = [fig.ring((0.0, 59.9, 0.15), 3.45, 2.75, 0.0, ("chest", "neck", 0.7)),
             fig.ring((0.0, 61.7, 0.3), 1.95, 1.95, 1.0, ("neck", "chest", 0.7))]
    fig.tube(rings, 12, (0, 1, 0), (0, 0, 1), "navy", upto=1)


def _pouch(fig: kit.Figure, az: float, size) -> None:
    a = math.radians(az)
    normal = np.array([math.sin(a), 0.0, math.cos(a)])
    tangent = np.array([math.cos(a), 0.0, -math.sin(a)])
    centre = fig.torso_point(az, 40.6, 1.4 + size[2])
    skin, axes = ("pelvis", "spine", 0.8), (tangent, (0, 1, 0), normal)
    fig.box(centre, size, "leather", skin, axes=axes, upto=0)
    flap = centre + normal * (size[2] + 0.05) + (0.0, size[1] * 0.45, 0.0)
    fig.box(flap, (size[0] * 1.04, size[1] * 0.5, 0.08), "leather_dark", skin, axes=axes, upto=0)
    fig.box(flap + normal * 0.1 + (0.0, -size[1] * 0.35, 0.0), (0.2, 0.2, 0.06), "brass", skin, axes=axes, upto=0)


def _outfit(fig: kit.Figure) -> None:
    fig.shell("torso", 42.6, 50.6, "extra_a", offset=0.35, sides=14)            # the laced corset
    fig.shell("torso", 41.8, 43.4, "leather", offset=0.75, sides=14, upto=1)    # the belt over the skirt's top
    fig.box(fig.torso_point(0, 42.6, 0.95), (1.05, 0.95, 0.14), "brass", "spine", upto=1)        # the buckle
    fig.box(fig.torso_point(0, 42.6, 1.08), (0.55, 0.45, 0.06), "leather_dark", "spine", upto=0)
    _pouch(fig, -55.0, (1.0, 1.25, 0.55))
    _pouch(fig, 62.0, (0.8, 1.0, 0.45))
    _skirt(fig)
    _mantle(fig)
    _collar(fig)
    for side, sgn in fig.sides:
        fig.shell(f"arm_{side}", 5.4, 17.8, "sleeve", offset=lambda s: 0.3 + 0.8 * math.sin(math.pi * s ** 0.8),
                  sides=10)                                                       # puffed blouse sleeves
        fig.shell(f"arm_{side}", 17.2, 20.4, "band", offset=lambda s: 0.35 + 0.5 * s, sides=10, upto=1)  # cuffs
        _boot(fig, side, sgn)


def _boot(fig: kit.Figure, side: str, sgn: float) -> None:
    """A tall laced boot with a flared, fold-down top (lined in dark red) and a buckled ankle strap."""
    fig.shell(f"leg_{side}", 3.6, 17.6, "extra_c", offset=lambda s: 0.62 - 0.32 * s, sides=10)
    fig.shell(f"leg_{side}", 15.4, 18.8, "lining", offset=lambda s: 0.85 + 0.5 * s, sides=10, upto=1)
    fig.shell(f"leg_{side}", 6.0, 7.0, "leather_dark", offset=0.62, sides=8, upto=0)
    a = math.radians(70.0)                         # the buckle on the outside of the ankle
    normal = np.array([sgn * math.sin(a), 0.0, math.cos(a)])
    tangent = np.array([sgn * math.cos(a), 0.0, -math.sin(a)])
    fig.box(np.array([sgn * kit.HIP_X, 6.5, 0.0]) + normal * 1.95, (0.35, 0.42, 0.1), "brass", f"shin_{side}",
            axes=(tangent, (0, 1, 0), normal), upto=0)


TORSO_LEN = 60.4 - 33.2               # the torso rect's v runs from the neck (60.4) to the hips (33.2)


def _torso(fig: kit.Figure) -> None:
    """The dress's torso without what the bodice hides (43.0 .. 50.2): the hips under the skirt
    and belt with fewer sides, the bust, shoulders and back at full resolution."""
    for lo, hi, sides, cap_lo, cap_hi in ((33.2, 43.0, (8, 6, 4), "skin", None),
                                          (50.2, 60.4, (20, 10, 6), None, "skin")):
        fig.shell("torso", lo, hi, "torso", sides=sides, v=((60.4 - hi) / TORSO_LEN, (60.4 - lo) / TORSO_LEN),
                  cap_lo=cap_lo, cap_hi=cap_hi)


def build(fig: kit.Figure) -> None:
    _torso(fig)
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.shell(f"arm_{side}", 15.5, kit.ARM_END, "arm", sides=(12, 7, 4))   # under the sleeve above
        fig.hand(side)
        fig.shell(f"leg_{side}", 15.0, 37.6, "leg", sides=(12, 7, 4), cap_lo="skin", cap_hi="skin")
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


def _paint_hair(canvas: P.Canvas) -> None:
    """Ash-white locks: a lilac-grey under-layer on one flank of every lock (u runs round it), a
    zigzag highlight band all round each lock near the root (locks are mapped by length, so it runs
    on as one band across neighbouring locks), and tips that redden, then burn as embers."""
    u, v = canvas.uv("hair")
    flank = (u * 2.0) % 1.0
    img = P.mix(P.flat(u, ASH), ASH_MID, P.band(flank, 0.5, 0.86) * (v > 0.12 + 0.1 * flank))
    img = P.mix(img, ASH_DARK, P.band(flank, 0.6, 0.8) * (v > 0.4 - 0.15 * flank))
    tooth = np.abs(((u * 4.0) % 1.0) - 0.5) * 2.0          # soft teeth: two per side of a lock
    img = P.mix(img, ASH_LIGHT, P.band(v, 0.15 + 0.03 * tooth, 0.21 + 0.04 * tooth))
    red = P.zigzag(u, v, 9, 0.66, 0.08)
    ember = P.zigzag(u + 0.05, v, 9, 0.8, 0.07)
    hot = P.zigzag(u, v, 9, 0.92, 0.04)
    img = P.mix(P.mix(P.mix(img, RED, red), EMBER, ember), EMBER_HOT, hot)
    canvas.put("hair", img, spec=0.1, body=True)
    canvas.set_glow("hair", ember * 0.7 + hot * 0.3)
    us, _ = canvas.uv("scalp")
    canvas.put("scalp", P.flat(us, ASH_DARK), spec=0.05, body=True)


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


def _paint_dress(canvas: P.Canvas) -> None:
    """The dress above the bodice: black with princess seams, a navy placket piped in crimson and
    a row of blackened-silver buttons (the bodice covers v 0.36 .. 0.65)."""
    u, v = canvas.uv("torso")
    x = np.abs(u - 0.5)
    dress = P.mix(P.flat(u, CHAR), CHAR_DARK, P.band(x, 0.33, 0.5))
    dress = P.mix(dress, P.COVENANT.cloth_light, P.band(np.abs(x - 0.2), 0.0, 0.008) * P.band(v, 0.06, 0.4))
    placket = P.band(x, 0.0, 0.07) * P.band(v, 0.0, 0.4)
    dress = P.mix(dress, NAVY, placket)
    dress = P.mix(dress, NAVY_DARK, P.band(x, 0.0, 0.006) * P.band(v, 0.0, 0.4))
    dress = P.mix(dress, RED, P.band(x, 0.07, 0.085) * P.band(v, 0.0, 0.4))
    button, glint = np.zeros_like(u), np.zeros_like(u)
    for vb in (0.1, 0.17, 0.24, 0.31):
        button = np.maximum(button, P.disc(u, v, 0.5, vb, 0.022, 0.022))
        glint = np.maximum(glint, P.disc(u, v, 0.493, vb - 0.007, 0.008, 0.008))
    dress = P.mix(P.mix(dress, P.COVENANT.metal, button), (190, 186, 200), glint)
    canvas.put("torso", dress)
    canvas.set_spec("torso", button, 0.6)


def _paint_outfit(canvas: P.Canvas, rng) -> None:
    _paint_dress(canvas)

    u, v = canvas.uv("extra_a")                    # bodice: black boned sides, a laced crimson front panel
    x = np.abs(u - 0.5)
    edge = 0.21 - 0.05 * v                          # the panel narrows toward the waist
    corset = P.mix(P.flat(u, CHAR), CHAR_DARK, P.band(x, 0.36, 0.5) + P.stripes(u + 0.02, 10, 0.05))
    corset = P.mix(corset, RED, P.band(x, 0.0, edge))
    corset = P.mix(corset, RED_DARK, P.band(x, edge - 0.04, edge))
    corset = P.mix(corset, RED, P.band(x, edge + 0.01, edge + 0.025))           # crimson piping
    lace = P.band(np.abs(x - 0.06 * np.abs(((v * 6) % 1.0) * 2 - 1)), 0.0, 0.012)
    corset = P.mix(corset, CHAR_DARK, P.band(x, 0.0, 0.05))
    corset = P.mix(corset, BONE, lace * P.band(x, 0.0, 0.06))
    canvas.put("extra_a", corset, spec=0.15)
    canvas.set_team("extra_a", P.band(x, 0.075, edge) * (1.0 - np.clip(P.band(v, 0.0, 0.05) + P.band(v, 0.95, 1.0),
                                                                          0.0, 1.0)))
    canvas.px("extra_a")[...] = P.mix(canvas.px("extra_a"), BRASS, P.band(v, 0.0, 0.05) + P.band(v, 0.95, 1.0))

    u, v = canvas.uv("skirt")                                    # skirt: charcoal folds, ember hem, scorch
    skirt = P.mix(P.flat(u, CHAR), CHAR_DARK, P.folds(rng, u, v, 18))
    canvas.put("skirt", skirt)
    hem = P.band(v, 0.76, 1.0)
    canvas.set_team("skirt", hem)
    trim = P.band(v, 0.73, 0.76)
    canvas.px("skirt")[...] = P.mix(P.mix(canvas.px("skirt"), RED, trim), SOOT, P.zigzag(u, v, 26, 0.93, 0.07))

    u, v = canvas.uv("extra_b")                                  # overskirt: black, a scorched, smouldering hem
    over = P.mix(P.flat(u, CHAR), CHAR_DARK, P.folds(rng, u, v, 12, depth=0.85))
    over = P.mix(over, P.COVENANT.cloth_light, P.band(np.abs(((u * 12) % 1.0) - 0.15), 0.0, 0.02) * P.band(v, 0.1, 0.7))
    over = P.mix(over, RED, P.band(v, 0.7, 0.75))
    burnt = P.zigzag(u, v, 21, 0.8, 0.12)
    glints = P.zigzag(u + 0.024, v, 21, 0.77, 0.12) * (1.0 - burnt) * P.stripes(u + 0.01, 7, 0.35)
    over = P.mix(P.mix(over, SOOT, burnt), EMBER, glints)
    canvas.put("extra_b", over)
    canvas.set_glow("extra_b", glints)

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

    u, v = canvas.uv("sleeve")                                   # puffed sleeves: navy, gathered, black slashes
    sleeve = P.mix(P.flat(u, NAVY), NAVY_DARK, P.folds(rng, u, v, 7, depth=1.0) + P.band(np.abs(u - 0.5), 0.38, 0.5))
    slash = P.band(np.abs(((u * 3.0) % 1.0) - 0.5), 0.0, 0.05) * P.band(v, 0.18, 0.82)
    sleeve = P.mix(P.mix(sleeve, CHAR_DARK, slash), RED, P.band(np.abs(((u * 3.0) % 1.0) - 0.5), 0.05, 0.075) *
                   P.band(v, 0.18, 0.82))
    sleeve = P.mix(sleeve, CHAR, P.band(v, 0.0, 0.08) + P.band(v, 0.92, 1.0))     # gathered black bands
    canvas.put("sleeve", sleeve)

    u, v = canvas.uv("extra_c")                                  # boots: laced front, scuffs
    boot = P.mix(P.flat(u, LEATHER), LEATHER_DARK, P.band(np.abs(u - 0.5), 0.34, 0.5))
    laces = P.band(np.abs(np.abs(u - 0.5) - 0.05 * np.abs(((v * 7) % 1.0) * 2 - 1)), 0.0, 0.012)
    boot = P.mix(boot, BONE, laces * P.band(np.abs(u - 0.5), 0.0, 0.06) * P.band(v, 0.1, 0.95))
    boot = P.mix(boot, (150, 108, 88), P.scatter(rng, u, v, 6, 0.05, canvas.aspect("extra_c")))
    boot = P.mix(boot, BRASS, P.band(v, 0.62, 0.66) * P.band(np.abs(u - 0.75), 0.0, 0.08))
    canvas.put("extra_c", boot, spec=0.12)


def _paint_limbs(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    P.paint_bands(canvas, "arm", [(0.0, 1.0, CHAR)])                            # tight black undersleeves
    glove.paint(canvas, GLOVES)
    top = (37.6 - 28.4) / (37.6 - 15.0)          # black bloomers to a crimson ruffle, then striped stockings
    P.paint_bands(canvas, "leg", [(0.0, top, CHAR_DARK), (top - 0.035, top, RED), (top, 1.0, RED),
                                  (top, top + 0.03, BRASS)])
    u, v = canvas.uv("leg")
    canvas.px("leg")[...] = P.mix(canvas.px("leg"), CHAR_DARK, P.band(v, top + 0.03, 1.0) * P.stripes(v - top, 14, 0.5))
    u, v = canvas.uv("foot")
    shoe = P.mix(P.flat(u, LEATHER), LEATHER_DARK, P.band(np.abs(u - 0.5), 0.34, 0.5))
    shoe = P.mix(shoe, (150, 108, 88), P.band(v, 0.8, 0.9) * P.band(np.abs(u - 0.5), 0.0, 0.2))
    canvas.put("foot", shoe, spec=0.12)


TEAM_LIFT = 1.24                      # the team panels are painted lighter than the kit's grey


def _lift_team(canvas: P.Canvas) -> None:
    """Paints every team panel lighter than TEAM_GREY, so the crimson the game multiplies in stays
    a readable red on her black outfit instead of going maroon (in place on the whole atlas)."""
    team = canvas.mp[..., 2:3]
    canvas.img[...] = np.minimum(canvas.img * (1.0 + (TEAM_LIFT - 1.0) * team), 0.97)


def paint(canvas: P.Canvas, rng) -> None:
    _paint_limbs(canvas)
    _paint_face(canvas)
    _paint_hair(canvas)
    _paint_hat(canvas, rng)
    _paint_outfit(canvas, rng)
    _lift_team(canvas)
