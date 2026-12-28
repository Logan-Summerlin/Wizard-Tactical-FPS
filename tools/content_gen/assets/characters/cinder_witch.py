"""Cinder Witch (Ashen Covenant): a cocky fire witch who has burnt her own hat more than once; sharp amber cat eyes,
a fanged smirk, a soot smudge on her cheek."""

import math

import numpy as np

from .. import quat as Q
from . import glove, kit, paint as P
from .rig import Dangle

NAME = "cinder_witch"
TEAM = "covenant"
HOLDS = "fireball_staff"

BUILD = kit.Build(bust=1.0, waist=0.95, hips=1.0, head=1.03)

# Her palette: the Covenant's black, navy and dark red; ash-white hair, brass and embers as accents.
SKIN, SKIN_SHADE = (255, 230, 214), (236, 182, 170)
ASH, ASH_MID, ASH_DARK, ASH_LIGHT = (226, 220, 228), (186, 176, 196), (140, 128, 152), (252, 250, 252)
CHAR, CHAR_DARK = P.COVENANT.cloth, P.COVENANT.cloth_shade
NAVY, NAVY_DARK = P.COVENANT.second, P.COVENANT.second_shade
BONE = (206, 192, 184)  # laces and stitches only
RED, RED_DARK = P.COVENANT.trim, P.COVENANT.trim_shade
BRASS, BRASS_DARK = (216, 166, 84), (134, 88, 52)
LEATHER, LEATHER_DARK = (58, 44, 48), (36, 28, 34)
EMBER, EMBER_HOT = (255, 112, 36), (255, 206, 104)
SOOT = (34, 28, 32)

SWATCHES = {
    "brass": P.Swatch(BRASS, spec=0.6),
    "leather": LEATHER,
    "leather_dark": LEATHER_DARK,
    "band": P.Swatch(RED, team=True),  # ribbons: the braid's ties and bow, the clasp's bow
    "lining": RED_DARK,
    "lining_team": P.Swatch(RED, team=True),    # the overskirt's lining
    "navy": NAVY,
    "lace": BONE,                      # laces, the pages of her book
    "emblem": SOOT,                    # the flame on her back
    "gem": P.Swatch(EMBER, illum=1.0),
    "flame": P.Swatch(EMBER_HOT, illum=1.0),
}
# Furnace gauntlets: scorched leather, a brass plate with an ember in it, a brass buckle.
GLOVES = glove.Look((84, 60, 58), LEATHER_DARK, (132, 96, 82), trim=RED, plate=BRASS, gem=EMBER,
                    buckle=BRASS, seam=BONE, team=True)

# The hat sits tilted to her left (clear of the staff in her raised right hand) and a little back: every hat point
# goes through _hat().
HAT_PIVOT = np.array([0.0, 71.0, 0.0])
_HAT_ROT = Q.to_matrix(Q.chain(Q.rx(-6.0), Q.rz(-7.0)))


def _hat(p) -> np.ndarray:
    return HAT_PIVOT + _HAT_ROT @ (np.asarray(p, np.float64) - HAT_PIVOT)


# The crown, untilted: (centre, (radius across, radius front-back)) from the head up to the tip, which folds over to
# her left.
CROWN = (
    ((0.0, 70.8, 0.0), (5.3, 5.5)), ((0.0, 72.8, -0.2), (5.0, 5.2)), ((0.0, 75.0, -0.4), (4.4, 4.5)),
    ((0.3, 77.0, -0.5), (3.25, 3.35)), ((0.0, 78.8, -1.3), (3.55, 3.4)), ((-0.5, 81.2, -3.0), (2.6, 2.5)),
    ((-0.2, 83.4, -4.8), (1.85, 1.85)), ((1.4, 85.4, -5.9), (1.4, 1.4)), ((3.6, 86.3, -6.2), (1.0, 1.0)),
    ((5.7, 85.6, -5.8), (0.7, 0.7)), ((7.0, 83.9, -5.3), (0.4, 0.4)), ((7.5, 81.8, -5.0), (0.0, 0.0)),
)  # a crumpled dent at 77, a kink back at 83, the tip folded over and down
HAT_BAND_V = 0.16                     # share of the headgear rect that holds the ribbon round the crown
BRIM_IN, BRIM_OUT = 5.2, 14.6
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


def _crown(fig: kit.Figure) -> None:
    """The crumpled crown (the top HAT_BAND_V of its rect is the ribbon round it) with a brass buckle in front."""
    skin = fig.chain_skin("head", "hat_mid", "hat_tip")
    path = [_hat(c) for c, _ in CROWN]
    fig.sweep(path, [r for _, r in CROWN], "headgear", skin, sides=11, up=(0, 0, 1), cap_start=False,
              v=(HAT_BAND_V, 1.0))
    axis = _HAT_ROT @ np.array([0.0, 1.0, 0.0])
    rings = ((70.7, 5.55, 5.75, 1.0), (72.3, 5.42, 5.62, 0.5), (74.0, 4.95, 5.1, 0.0))
    band = [fig.ring(_hat((0, y, -0.2 * (y - 70.7))), rs, rf, HAT_BAND_V * v, "head") for y, rs, rf, v in rings]
    fig.tube(band, 16, axis, _HAT_ROT @ np.array([0.0, 0.0, 1.0]), "headgear")
    _buckle(fig, _hat((0.0, 72.3, 5.5)), _HAT_ROT[:, 2], _HAT_ROT[:, 1], (1.2, 1.1), "head", upto=2)
    fig.gem(_hat((0.0, 72.3, 5.95)), 0.42, "gem", "head", axis=_HAT_ROT[:, 1], length=1.4)


def _buckle(fig: kit.Figure, centre, normal, up, half, skin, upto: int = 1) -> None:
    """A square brass buckle with a dark middle, `half` its half-width and half-height."""
    n = np.asarray(normal, np.float64) / np.linalg.norm(normal)
    across = np.cross(np.asarray(up, np.float64), n)
    axes = (across / np.linalg.norm(across), up, n)
    fig.box(centre, (half[0], half[1], 0.14), "brass", skin, axes=axes, upto=upto)
    with fig.no_outline():
        fig.box(np.asarray(centre) + n * 0.1, (half[0] * 0.58, half[1] * 0.55, 0.07), "leather_dark", skin, axes=axes,
                upto=0)


def _brim(fig: kit.Figure) -> None:
    n = fig.pick(26, 18, 12)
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
        fig.sweep([hook, top], 0.09, "brass", skin, sides=3, upto=0)
    fig.box(top + (0.0, -1.35, 0.0), (0.62, 1.05, 0.62), "lining", skin, upto=0)
    fig.box(top + (0.0, -0.15, 0.0), (0.8, 0.18, 0.8), "brass", skin, upto=0)
    fig.box(top + (0.0, -2.55, 0.0), (0.8, 0.18, 0.8), "brass", skin, upto=0)
    with fig.no_outline():
        fig.ball(top + (0.0, -1.35, 0.0), 0.72, "flame", skin, sides=6, squash=(1.0, 1.25, 1.0), upto=1)


S = kit.Strand
# The fringe: an under-layer that closes the gaps, then long pointed strands parted a little to her left, broad and thin
# ones by turns, and one that falls between the eyes.
ROOT = 71.7  # under the hat
FRINGE_BACK = [S(az, tip, sweep=sw, width=3.0, thick=0.8, lift=0.35, root=ROOT, v_end=0.6, upto=2)
               for az, tip, sw in (
                   (-58, 66.6, -8), (-34, 68.4, -9), (-10, 68.7, -5), (16, 68.6, 8), (40, 68.0, 9), (60, 66.4, 8))]
FRINGE = [S(az, tip, sweep=sw, width=w, thick=0.8, lift=lift, flick=0.12,
            root=ROOT if abs(az) < 45 else 70.3, v_end=0.6, upto=1 if w > 1.5 and abs(az) < 50 else 0)
          for az, tip, sw, w, lift in (
              (-62, 65.0, -12, 2.1, 0.8), (-47, 66.6, -13, 2.5, 0.95), (-38, 67.9, -16, 1.2, 1.2),
              (-29, 67.6, -13, 2.6, 1.0), (-14, 67.2, -11, 2.4, 1.05), (-5, 68.2, -12, 1.1, 1.3),
              (2, 65.7, -9, 2.2, 1.1), (11, 67.0, 3, 1.7, 1.05), (22, 67.5, 12, 2.6, 1.0), (31, 68.3, 17, 1.1, 1.25),
              (38, 67.2, 14, 2.4, 0.95), (52, 66.2, 13, 2.2, 0.85), (66, 64.7, 9, 2.0, 0.75))]
# Before the ears: a long strand past the jaw, a shorter one before it and one behind it. Mirrored.
SIDE = [S(78, 58.6, sweep=2, width=2.7, thick=1.1, lift=0.7, flick=0.9, root=69.8, v_end=0.6, upto=2),
        S(69, 62.0, sweep=-4, width=1.5, thick=0.8, lift=0.95, flick=0.3, root=69.8, v_end=0.6, upto=0),
        S(94, 61.2, sweep=6, width=2.6, thick=1.1, lift=0.9, flick=1.1, root=69.6, v_end=0.6)]
# The back: two layers of strands that flick out over the collar. Their roots lie under the brim.
NAPE = [S(az, tip, sweep=sw, width=4.0, thick=1.3, lift=0.5, flick=fl, root=69.4, v_end=0.6,
          upto=2 if k % 2 == 0 else 1)
        for k, (az, tip, sw, fl) in enumerate(((112, 60.6, 4, 1.9), (134, 59.2, 5, 2.6), (157, 60.2, 3, 2.1),
                                               (180, 58.4, -4, 2.8), (203, 60.0, -3, 2.1), (226, 59.0, -5, 2.6),
                                               (248, 60.6, -4, 1.9)))]
NAPE_TOP = [S(az, tip, sweep=sw, width=w, thick=1.0, lift=0.5, flick=1.9, root=69.5, v_end=0.6) for az, tip, sw, w in
            ((122, 62.6, 7, 3.0), (145, 61.4, 6, 2.6), (170, 62.6, 5, 3.2), (195, 61.2, -6, 2.8), (219, 62.4, -7, 3.0),
             (241, 63.0, -6, 2.6))]


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.35, hairline=70.4, temple=58.0, ear=76.0, nape=63.2, flare=0.9)
    for layer in (FRINGE_BACK, FRINGE, NAPE, NAPE_TOP):
        fig.strands(layer)
    fig.strands(SIDE, mirror=True)


def _braid_frame(t: float):
    """Point and tangent of the braid's centre line at arc share t (0 tie .. 1 the braid's end)."""
    pts = kit.spline(BRAID, 4)
    at = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))]) / 1.0
    s = float(np.clip(t, 0.0, 1.0)) * at[-1]
    point = np.array([np.interp(s, at, pts[:, k]) for k in range(3)])
    ahead, behind = (np.array([np.interp(x, at, pts[:, k]) for k in range(3)]) for x in (s + 0.5, s - 0.5))
    return point, (ahead - behind) / np.linalg.norm(ahead - behind)


BRAID_FACE = np.array([0.75, 0.0, 0.66])  # the braid is flat toward here: her left and the front


def _braid(fig: kit.Figure) -> None:
    """The long braid from her left temple: crossing plaits between two red ties, a bow, a tuft like a flame."""
    skin = fig.chain_skin("head", "braid_1", "braid_2", "braid_3", "braid_4")
    # the gathered hair from the side of the head into the tie
    fig.lock([fig.head_point(72, 68.6, 0.3), fig.head_point(96, 67.6, 0.7), np.array(BRAID[0]) + (0.4, -0.6, 0.0)],
             3.8, 2.6, "head", up=(1, 0, 0), root=0.9, v=(0.05, 0.3))
    if fig.lod == 2:
        fig.sweep(list(BRAID) + [BRAID_END], [(1.7, 1.5)] * 6 + [(0.0, 0.0)], "hair", skin, sides=5, up=(1, 0, 0),
                  v=(0.35, 1.0))
    else:
        count = fig.pick(11, 8, 0)
        for i in range(count):  # plaits from either edge, each dipping under the next one
            sgn = 1.0 if i % 2 else -1.0
            (c0, tan), (c1, _), (c2, _) = (_braid_frame(0.05 + 0.95 * (i + d) / count) for d in (-0.2, 0.6, 1.9))
            side = np.cross(tan, BRAID_FACE)
            side = side / np.linalg.norm(side) * sgn * (1.25 - 0.35 * i / count)
            v0 = 0.3 + 0.55 * i / count
            fig.lock([c0 + side * 0.5, c1 + side * 1.1, c2 - side * 0.55], 3.6 - 0.8 * i / count, 3.0 - 0.6 * i / count,
                     skin, sides=6, up=BRAID_FACE, root=0.7, v=(v0, v0 + 0.14))
    tie = fig.pick(10, 7, 5)
    end, tan = np.asarray(BRAID[-1]), _braid_frame(1.0)[1]
    for c, axis, r in ((np.asarray(BRAID[0]) + (0.3, -1.4, -0.5), _braid_frame(0.06)[1], 1.6), (end, tan, 1.35)):
        fig.tube([fig.ring(c - axis * 0.5, r, r * 0.92, 0.0, skin), fig.ring(c + axis * 0.5, r, r * 0.92, 1.0, skin)],
                 tie, axis, (0, 0, 1), "band", upto=1)
    knot = np.asarray(BRAID[0]) + (1.7, -1.3, -0.5)  # a red bow on the tie: two loops, two tails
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


SKIRT = ((42.2, 5.3, 4.0, 0.1), (38.6, 7.7, 5.9, 0.0), (34.2, 9.3, 7.3, -0.3), (30.0, 10.4, 8.4, -0.6))
SKIRT_BACK = 9.0  # how much longer the skirt is at the back than at the front


def _skirt_skin(fig: kit.Figure):
    """Short at the front (follows the thighs); the long back panel swings on its own joint."""
    def skin(p):
        x, y, z = float(p[0]), float(p[1]), float(p[2])
        back = float(np.clip(-z / 6.0, 0.0, 1.0))
        tail = back * float(np.clip((37.0 - y) / 12.0, 0.0, 1.0))
        share = float(np.clip((37.0 - y) / 9.0, 0.0, 1.0)) * 0.9 * (1.0 - back) * (1.0 - tail)
        left = float(np.clip(0.5 + x / 5.0, 0.0, 1.0))
        w = {"pelvis": 1.0 - share - tail, "skirt_tail": tail, "thigh_l": share * left, "thigh_r": share * (1.0 - left)}
        (n0, w0), (n1, w1) = sorted(w.items(), key=lambda kv: -kv[1])[:2]
        return fig.skin(n0, n1, w0 / max(w0 + w1, 1e-9))
    return skin


def _skirt_point(s: float, az: float, outset: float, rag: float) -> tuple:
    """A point of the skirt's surface at share s (0 waist .. 1 hem) and azimuth az, `outset` inches outside the
    skirt's profile; `rag` inches of extra (torn) length."""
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


OVERSKIRT_OPEN = 52.0  # half-angle of the overskirt's opening at the front, degrees
OVERSKIRT_SHARES = (0.0, 0.4, 0.8)
OVERSKIRT_OUTSET = 0.75
REVERS = 26.0  # how far (degrees) each front edge turns back at the hem


def _overskirt_rows(fig: kit.Figure) -> list:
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
    """The dress's skirt (crimson hem, lined in navy) under a shorter black overskirt that is open at the front and
    lined in crimson: two layers that flare out."""
    skin = _skirt_skin(fig)
    centre = (0.0, 34.0, 0.0)
    fig.grid(_skirt_rows(fig, 0.0, (0.0, 1 / 3, 2 / 3, 1.0)), "skirt", skin, outward=centre, closed=True)
    with fig.no_outline():
        inside = _skirt_rows(fig, -0.35, (0.2, 0.55, 0.98))
        fig.grid([(v, points[::-1]) for v, points in inside], "navy", skin, closed=True, smooth_angle=44.0, upto=1)
    fig.grid(_overskirt_rows(fig), "extra_b", skin, outward=centre, back_rect="lining_team")


MANTLE = ((61.6, 4.5, 4.1, -0.3), (59.6, 6.5, 4.7, -0.3), (57.6, 8.7, 5.9, -0.4), (53.6, 10.2, 7.4, -0.6),
          (50.2, 10.8, 8.0, -0.8))
MANTLE_BACK = 3.8                     # how much longer it is behind
TRIM_V = 0.66                         # below here the cloak rect is a trim: gold line, black band, embers
MANTLE_OPEN = 30.0  # half-angle of the opening at the front, degrees


def _mantle_skin(fig: kit.Figure):
    """The front and the shoulders ride on the chest; the back's lower part swings on 'cape'."""
    def skin(p):
        y, z = float(p[1]), float(p[2])
        w = float(np.clip(-z / 6.0, 0.0, 1.0)) * float(np.clip((58.0 - y) / 7.0, 0.0, 1.0))
        return fig.skin("cape", "chest", w) if w > 0.5 else fig.skin("chest", "cape", 1.0 - w)
    return skin


def _mantle(fig: kit.Figure) -> None:
    """A short ragged shoulder cloak, open at the front, its top turned up into a collar."""
    n = fig.pick(15, 9, 7)
    rows = []
    for i, (y, rs, rf, z) in enumerate(MANTLE):
        points = []
        for k in range(n):
            az = MANTLE_OPEN + (360.0 - 2.0 * MANTLE_OPEN) * k / (n - 1)
            a = math.radians(az)
            back = (1.0 - math.cos(a)) / 2.0
            drop = (MANTLE_BACK * back ** 2 + _rag(k, 2.4)) if i == len(MANTLE) - 1 else 0.0
            points.append((rs * math.sin(a), y - drop, z + rf * math.cos(a)))
        rows.append((i / (len(MANTLE) - 1), points))
    fig.grid(rows, "cloak", _mantle_skin(fig), outward=(0.0, 56.0, 0.0), back_rect="lining")
    with fig.no_outline():  # brass piping down the front edges
        for k in (0, -1):
            edge = [np.array(points[k]) + (0.0, 0.0, 0.05) for _, points in rows]
            fig.sweep(edge, 0.13, "brass", _mantle_skin(fig), sides=4, upto=0)
    _emblem(fig)
    _clasp(fig, np.array(rows[2][1][0]), np.array(rows[2][1][-1]))


BOW = np.array([0.0, 57.9, 4.55])  # the capelet's clasp: a crimson bow at the collarbone


def _clasp(fig: kit.Figure, edge_l: np.ndarray, edge_r: np.ndarray) -> None:
    """A ribbon from each front edge of the capelet into a crimson bow with an ember brooch."""
    for edge in (edge_l, edge_r):
        fig.sweep([edge + (0.0, 0.2, -0.2), (edge + BOW) / 2.0 + (0.0, 0.0, 0.3), BOW], (0.32, 0.1), "brass", "chest",
                  sides=4, up=(0, 1, 0), upto=0)
    for dx, dy in ((2.3, 1.0), (-2.3, 1.0), (1.1, -3.4), (-1.3, -3.9)):
        tip = BOW + (dx, dy, 0.35 if dy > 0 else 0.1)
        bend = (BOW + tip) / 2.0 + (0.0, 0.6 if dy > 0 else 0.0, 0.45)
        fig.lock([BOW, bend, tip], 1.7, 0.45, "chest", rect="band", sides=4, up=(0, 0, 1), root=0.55, v=(0.5, 0.5),
                 upto=1 if dy > 0 else 0)
    fig.gem(BOW + (0.0, 0.0, 0.35), 0.78, "brass", "chest", axis=(0, 1, 0), length=1.35)
    fig.gem(BOW + (0.0, 0.0, 0.6), 0.55, "gem", "chest", axis=(0, 1, 0), length=1.4)


def _on_mantle(x: float, y: float, out: float = 0.16) -> np.ndarray:
    """A point on the back of the capelet, x inches to her left of its middle seam and at height y."""
    table = np.array(MANTLE)
    table[-1, 0] -= MANTLE_BACK
    rs, rf, z = (float(np.interp(-y, -table[:, 0], table[:, k])) for k in (1, 2, 3))
    a = math.asin(np.clip(x / rs, -1.0, 1.0))
    return np.array([(rs + out) * math.sin(a), y, z - (rf + out) * math.cos(a)])


# Her mark, in inches round its middle: a flame with three tongues.
FLAME = ((0.0, -1.3), (0.6, -1.15), (1.0, -0.65), (1.05, -0.05), (0.85, 0.45), (1.0, 1.15), (0.55, 0.75), (0.45, 0.95),
         (0.5, 1.5), (0.1, 2.15), (-0.2, 1.5), (-0.25, 0.95), (-0.5, 0.6), (-0.8, 0.9), (-0.8, 0.35), (-1.05, -0.1),
         (-0.95, -0.7), (-0.6, -1.15))


def _emblem(fig: kit.Figure) -> None:
    """Her mark on the back of the capelet, cut out of cloth: a flame in a ring of rays."""
    skin, middle = _mantle_skin(fig), 54.3
    turns = [2.0 * math.pi * k / 32 for k in range(32)]
    ray = [2.45 if k % 4 else 3.05 for k in range(32)]
    circle = np.array([(math.sin(a), math.cos(a)) for a in turns])

    def patch(inner, outer, rect: str, out: float) -> None:
        rows = [(v, [_on_mantle(x, middle + y, out) for x, y in edge]) for v, edge in ((0.0, inner), (1.0, outer))]
        fig.grid(rows, rect, skin, outward=(0.0, middle, 0.0), closed=True, smooth_angle=30.0, upto=0)
    flame = np.array(FLAME)
    with fig.no_outline():
        patch(circle * 2.2, circle * np.array(ray)[:, None], "emblem", 0.28)
        patch(circle * 2.05, circle * 2.2, "brass", 0.29)
        patch(flame * 0.0, flame, "emblem", 0.28)
        patch(flame * 0.0, flame * 0.55 - (0.0, 0.35), "gem", 0.33)


def _collar(fig: kit.Figure) -> None:
    """A navy stand collar round the neck, inside the capelet's turned-up collar, with a brass ring."""
    rings = [fig.ring((0.0, 59.9, 0.15), 3.45, 2.75, 0.0, ("chest", "neck", 0.7)),
             fig.ring((0.0, 61.7, 0.3), 1.95, 1.95, 1.0, ("neck", "chest", 0.7))]
    fig.tube(rings, 12, (0, 1, 0), (0, 0, 1), "navy", upto=1)
    top = [fig.ring((0.0, y, 0.3), 2.02, 2.02, 0.5, ("neck", "chest", 0.7)) for y in (61.45, 61.75)]
    fig.tube(top, 12, (0, 1, 0), (0, 0, 1), "brass", upto=0)


def _pouch(fig: kit.Figure, az: float, size) -> None:
    """A leather pouch on the belt with a buckled flap."""
    a = math.radians(az)
    normal = np.array([math.sin(a), 0.0, math.cos(a)])
    tangent = np.array([math.cos(a), 0.0, -math.sin(a)])
    centre = fig.torso_point(az, 40.4, 1.6 + size[2])
    skin, axes = ("pelvis", "spine", 0.8), (tangent, (0, 1, 0), normal)
    fig.box(centre, size, "leather", skin, axes=axes, upto=0)
    flap = centre + normal * (size[2] + 0.05) + (0.0, size[1] * 0.45, 0.0)
    fig.box(flap, (size[0] * 1.08, size[1] * 0.55, 0.12), "leather_dark", skin, axes=axes, upto=0)
    fig.box(flap + normal * 0.12 + (0.0, -size[1] * 0.4, 0.0), (0.22, 0.28, 0.08), "brass", skin, axes=axes, upto=0)


def _flask(fig: kit.Figure, az: float, liquid: str) -> None:
    """A round flask of liquid fire that hangs from the belt by its neck."""
    skin, top = ("pelvis", "spine", 0.8), fig.torso_point(az, 41.6, 1.9)
    depth, radii = (0.0, -0.9, -1.4, -2.1, -2.8, -3.2), [0.3, 0.3, 0.75, 1.02, 0.7, 0.0]
    fig.sweep([top + (0.0, d, 0.0) for d in depth], radii, liquid, skin, sides=6, smooth_angle=44.5,
              upto=0)
    fig.sweep([top + (0.0, 0.35, 0.0), top + (0.0, -0.35, 0.0)], [0.42, 0.42], "leather_dark", skin, sides=4, upto=0)
    fig.sweep([top + (0.0, -0.75, 0.0), top + (0.0, -1.05, 0.0)], [0.44, 0.5], "brass", skin, sides=6, upto=0)


def _spellbook(fig: kit.Figure, az: float) -> None:
    """A small grimoire on the belt: leather covers, a brass clasp, an ember in its cover."""
    a = math.radians(az)
    normal, tangent = np.array([math.sin(a), 0.0, math.cos(a)]), np.array([math.cos(a), 0.0, -math.sin(a)])
    skin, axes, centre = ("pelvis", "spine", 0.8), (tangent, (0, 1, 0), normal), fig.torso_point(az, 39.6, 2.6)
    fig.box(centre, (1.25, 1.75, 0.42), "lace", skin, axes=axes, upto=0)
    for side in (-1.0, 1.0):
        fig.box(centre + normal * side * 0.45, (1.4, 1.9, 0.12), "lining", skin, axes=axes, upto=0)
    cover = centre + normal * 0.62
    for dx, dy in ((1.15, 1.6), (-1.15, 1.6), (1.15, -1.6), (-1.15, -1.6)):
        fig.box(cover + tangent * dx + (0.0, dy, 0.0), (0.32, 0.36, 0.05), "brass", skin, axes=axes, upto=0)
    fig.gem(cover, 0.5, "gem", skin, axis=(0, 1, 0), length=1.4, upto=0)


LACE_X, LACE_Y = 1.05, (50.0, 48.9, 47.8, 46.7, 45.6, 44.5)  # the eyelets of the corset: half-distance and heights


def _corset(fig: kit.Figure) -> None:
    """The laced corset: its crimson panel is held by a real cord, a pointed frill stands over its top edge."""
    fig.shell("torso", 42.6, 50.6, "extra_a", offset=0.35, sides=14)

    def eyelet(side: float, y: float) -> np.ndarray:
        rs, rf, z = fig.radius("torso", y)
        return np.array([side * LACE_X, y, fig.torso_point(math.degrees(math.asin(LACE_X / rs)), y, 0.5)[2]])
    skin = fig.chain_skin("spine", "chest")
    with fig.no_outline():
        for a, b in zip(LACE_Y, LACE_Y[1:]):
            for side in (-1.0, 1.0):
                middle = (eyelet(side, a) + eyelet(-side, b)) / 2.0 + (0.0, 0.0, 0.12)
                fig.sweep([eyelet(side, a), middle, eyelet(-side, b)], [0.1, 0.13, 0.1], "lace", skin, sides=4,
                          smooth_angle=44.0, upto=0)
    for side in (-1.0, 1.0):  # the bow of the cord
        knot = eyelet(0.0, LACE_Y[-1]) + (0.0, 0.0, 0.2)
        fig.lock([knot, knot + (side * 1.0, 0.55, 0.3), knot + (side * 1.5, -0.3, 0.1)], 0.6, 0.25, skin, rect="lace",
                 sides=4, v=(0.5, 0.5), upto=0)


def _belts(fig: kit.Figure) -> None:
    """The waist belt over the skirt's top, a second one slung over the hips, and what hangs from them."""
    fig.shell("torso", 41.8, 43.4, "leather", offset=0.75, sides=14, upto=1)
    _buckle(fig, fig.torso_point(0, 42.6, 0.95), (0, 0, 1), (0, 1, 0), (1.05, 0.95), "spine")
    turns = [360.0 * k / 14 for k in range(15)]
    sling = [np.array(_skirt_point(0.17 + 0.07 * math.sin(math.radians(az - 20.0)), az, 0.55, 0.0)) for az in turns]
    fig.sweep(sling, (0.55, 0.16), "leather", ("pelvis", "spine", 0.9), sides=4, up=(0, 1, 0), cap_start=False,
              cap_end=False, smooth_angle=44.0, upto=0)
    _pouch(fig, -58.0, (1.05, 1.25, 0.6))
    _flask(fig, -36.0, "gem")
    _flask(fig, 38.0, "flame")
    _spellbook(fig, 66.0)


def _outfit(fig: kit.Figure) -> None:
    _corset(fig)
    _skirt(fig)
    _belts(fig)
    _mantle(fig)
    _collar(fig)
    for y in (57.0, 55.2, 53.4, 51.9):  # brass buttons down the placket
        fig.gem(fig.torso_point(0, y, 0.12), 0.36, "brass", "chest", axis=(0, 0, 1), length=0.6, sides=6, upto=0)
    for side, _ in fig.sides:
        fig.shell(f"arm_{side}", 5.4, 17.8, "sleeve", offset=lambda s: 0.3 + 0.95 * math.sin(math.pi * s ** 0.8),
                  sides=12)  # puffed blouse sleeves
        _cuff(fig, side)
        _boot(fig, side)


def _flounce(fig: kit.Figure, part: str, reach, off, skin, points: float, n: int, back: str = "lining") -> None:
    """A turned-back cuff with a pointed edge, cut from the hem of the capelet's cloth: a flared ring round a limb from
    reach[0] to reach[1], standing off[0] .. off[1] inches off the skin, its points `points` inches long."""
    sgn = 1.0 if part.endswith("_l") else -1.0
    n = fig.pick(n, n // 2, 5)
    rows = []
    for vv in (0.0, 0.45, 1.0):
        at = reach[0] + (reach[1] - reach[0]) * vv
        across, deep, z = fig.radius(part, at)
        out = off[0] + (off[1] - off[0]) * vv ** 0.7
        ring = []
        for k in range(n):
            a = 2.0 * math.pi * (k + 0.5) / n
            tip = math.copysign(points, reach[1] - reach[0]) if vv == 1.0 and k % 2 else 0.0
            u, w = (across + out) * math.sin(a), z + (deep + out) * math.cos(a)
            ring.append((sgn * (at + tip), kit.SHOULDER_Y + u, w) if part.startswith("arm") else
                        (sgn * kit.HIP_X + u, at + tip, w))
        rows.append((TRIM_V + (1.0 - TRIM_V) * vv, ring))
    middle = (reach[0] + reach[1]) / 2.0
    centre = (sgn * middle, kit.SHOULDER_Y, 0.0) if part.startswith("arm") else (sgn * kit.HIP_X, middle, 0.0)
    fig.grid(rows, "cloak", skin, outward=centre, back_rect=back, closed=True, smooth_angle=44.0)


def _cuff(fig: kit.Figure, side: str) -> None:
    """The sleeve's end: a crimson cuff that opens over the elbow, held by a brass band."""
    bend = (f"forearm_{side}", f"upper_arm_{side}", 0.6)
    _flounce(fig, f"arm_{side}", (17.4, 20.6), (0.4, 1.5), bend, 1.1, 14)
    fig.shell(f"arm_{side}", 17.0, 17.7, "brass", offset=0.55, sides=10, upto=0)


def _boot(fig: kit.Figure, side: str) -> None:
    """A tall witch's boot: a laced shaft with two buckled straps, a pointed cuff folded down, a curled toe."""
    sgn, leg, shin = (1.0 if side == "l" else -1.0), f"leg_{side}", f"shin_{side}"
    fig.shell(leg, 3.6, 18.4, "extra_c", offset=lambda s: 0.62 - 0.32 * s, sides=12)
    _flounce(fig, leg, (18.9, 15.6), (0.75, 1.7), (shin, f"thigh_{side}", 0.9), 1.5, 14)
    for y in (12.2, 6.6):
        fig.shell(leg, y - 0.5, y + 0.5, "leather_dark", offset=0.72, sides=10, upto=0)
        across, deep, z = fig.radius(leg, y)
        a = math.radians(48.0)  # the buckles sit on the outside of the shin
        normal = np.array([sgn * math.sin(a), 0.0, math.cos(a)])
        at = np.array([sgn * (kit.HIP_X + (across + 0.75) * math.sin(a)), y, z + (deep + 0.75) * math.cos(a)])
        _buckle(fig, at, normal, (0, 1, 0), (0.62, 0.68), shin, upto=0)
    toe = [(sgn * kit.HIP_X, y, z)
           for y, z in ((1.1, 4.8), (1.05, 6.6), (1.35, 8.2), (2.2, 9.4), (3.3, 9.7), (3.9, 9.2))]
    radii = [(1.62, 0.95), (1.2, 0.82), (0.78, 0.62), (0.5, 0.42), (0.28, 0.26), (0.0, 0.0)]
    fig.sweep(toe, radii, "foot", f"foot_{side}", sides=8, up=(0, 1, 0), v=(0.62, 1.0), upto=1)
    fig.gem((sgn * kit.HIP_X, 3.95, 9.0), 0.4, "brass", f"foot_{side}", axis=(0, 1, 0), length=1.0, sides=5, upto=0)


TORSO_LEN = 60.4 - 33.2  # the torso rect's v runs from the neck (60.4) to the hips (33.2)


def _torso(fig: kit.Figure) -> None:
    """The dress's torso without what the bodice hides (43.0 .. 50.2): the hips under the skirt and belt with fewer
    sides, the bust, shoulders and back at full resolution."""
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
        fig.foot(side, size=0.9, heel=1.3)
    _hair(fig)
    _braid(fig)
    _crown(fig)
    _brim(fig)
    _lantern(fig)
    _outfit(fig)


def _paint_face(canvas: P.Canvas) -> None:
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=ASH_DARK, iris=(255, 166, 40),
                                iris_dark=(170, 62, 22), iris_light=(255, 232, 140), eye_shape="cat", eye_size=1.04,
                                pupil="slit", lash=(46, 30, 36), lash_weight=1.3, eyeshadow=(178, 62, 58),
                                brow="stern", brow_colour=(96, 84, 96), mouth="smirk", lip=(176, 66, 72), blush=0.6,
                                blush_colour=(255, 140, 120), marks=("fangs",)))
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    smudge = np.maximum(P.stroke(X, Y, [(2.7, -2.12), (3.2, -2.0), (3.7, -2.06)], [0.1, 0.34, 0.08]),
                        P.stroke(X, Y, [(2.55, -2.4), (2.95, -2.34)], [0.06, 0.18]))  # soot on her cheek
    img = P.mix(canvas.px("face"), (150, 122, 128), 0.75 * smudge)
    ink = (136, 44, 56)  # a fang over the raised corner of the smirk
    img = P.mix(img, ink, P.stroke(X, Y, [(0.30, -2.44), (0.41, -2.80), (0.52, -2.40)], [0.05, 0.05, 0.05]))
    fang = P.edge(Y, -2.76 + 3.4 * np.abs(X - 0.41), 0.02) * P.edge(-2.42 - Y, 0.0, 0.02)
    img = P.mix(img, (255, 255, 255), fang)
    canvas.px("face")[...] = P.mix(img, ink, P.stroke(X, Y, [(0.56, -2.30), (0.70, -2.16)], [0.08, 0.03]))


def _paint_hair(canvas: P.Canvas) -> None:
    """Ash-white, its ends still smouldering."""
    P.paint_hair(canvas, ASH, ASH_MID, ASH_LIGHT, tips=(RED, EMBER, EMBER_HOT), tips_at=0.66)
    _, v = canvas.uv("hair")
    canvas.set_glow("hair", P.band(v, 0.86, 1.0) * 0.8)


def _paint_hat(canvas: P.Canvas, rng) -> None:
    """The hat: its cone with the ribbon and a stitched patch, and the brim with its burnt edge."""
    u, v = canvas.uv("headgear")
    up = (v - HAT_BAND_V) / (1.0 - HAT_BAND_V)  # from the ribbon to the tip
    crown = P.mix(P.flat(u, CHAR), CHAR_DARK, P.folds(rng, u, up, 6, depth=0.95))
    crown = P.mix(crown, P.COVENANT.cloth_light, P.line(u, 0.36, 0.008) * P.band(up, 0.05, 0.6))
    x, y = (u - 0.44) / 0.07, (up - 0.25) / 0.1  # a crimson patch, sewn on with big stitches
    rim = np.maximum(np.abs(x), np.abs(y))
    stitch = np.zeros_like(u)
    for a, b in ((x, y), (y, x)):
        stitch = np.maximum(stitch, P.line(np.abs(a), 1.0, 0.22, 0.06) * P.line((b * 1.75) % 1.0, 0.5, 0.17, 0.06) *
                            (np.abs(b) < 0.9))
    crown = P.mix(crown, SOOT, P.edge(1.12 - rim, 0.0, 0.04))
    crown = P.mix(P.mix(crown, RED, P.edge(1.0 - rim, 0.0, 0.04)), BONE, stitch)
    burnt = P.zigzag(u, up, 7, 0.62, 0.1)
    embers = P.zigzag(u + 0.07, up, 11, 0.86, 0.06)
    crown = P.mix(P.mix(crown, SOOT, burnt), EMBER, embers)
    ribbon = P.band(v, 0.0, HAT_BAND_V)
    t = v / HAT_BAND_V
    crown = P.mix(crown, (205, 205, 205), ribbon)
    crown = P.mix(crown, (150, 150, 150), ribbon * P.line((u * 9.0) % 1.0, 0.5, 0.05 + 0.1 * t, 0.03))
    canvas.put("headgear", crown)
    canvas.set_team("headgear", ribbon * P.band(t, 0.18, 0.84))
    _gold_line(canvas, "headgear", t, 0.10, 0.075)
    _gold_line(canvas, "headgear", t, 0.90, 0.075)
    canvas.set_glow("headgear", embers)

    u, v = canvas.uv("brim")
    brim = P.mix(P.flat(u, CHAR), CHAR_DARK, P.folds(rng, u, 1.0 - v, 12, depth=0.9))
    brim = P.mix(brim, (205, 205, 205), P.band(v, 0.11, 0.42))
    canvas.put("brim", brim)
    canvas.set_team("brim", P.band(v, 0.11, 0.42))  # a wide crimson band along the rim, burnt outside it
    _gold_line(canvas, "brim", v, 0.43, 0.012)
    canvas.px("brim")[...] = P.mix(canvas.px("brim"), SOOT, P.line(v, 0.06, 0.06))
    _embers(canvas, "brim", u, 1.0 - v, 9)


def _gold_line(canvas: P.Canvas, name: str, x, at: float, half: float) -> None:
    """A brass trim across a rect: a line with a dark one under it."""
    soft = 0.25 * half
    img = P.mix(canvas.px(name), BRASS_DARK, P.line(x, at + half * 0.8, half, soft))
    canvas.px(name)[...] = P.mix(img, BRASS, P.line(x, at, half, soft))
    canvas.masks(name)[..., 2] *= 1.0 - P.line(x, at + half * 0.4, 1.4 * half, soft)


def _embers(canvas: P.Canvas, name: str, u, v, count: int) -> None:
    """The glowing edge of burnt cloth at the bottom of a rect, broken `count` times along it."""
    beat = 0.5 + 0.5 * np.sin(2.0 * math.pi * count * u + 2.0 * np.sin(2.0 * math.pi * 3.0 * u))
    width = 0.045 * np.clip(beat - 0.12, 0.0, 1.0)
    glow, core = P.edge(v, 1.0 - width, 0.004), P.edge(v, 1.0 - 0.45 * width, 0.004)
    canvas.px(name)[...] = P.mix(P.mix(canvas.px(name), EMBER, glow), EMBER_HOT, core * (width > 0.004))
    canvas.set_glow(name, glow)


def _paint_dress(canvas: P.Canvas) -> None:
    """The dress above the corset (which covers v 0.36 .. 0.65): black with princess seams and a navy placket edged
    in crimson and brass."""
    u, v = canvas.uv("torso")
    x, top = np.abs(u - 0.5), P.band(v, 0.0, 0.42)
    dress = P.mix(P.flat(u, CHAR), CHAR_DARK, P.edge(x, 0.33, 0.004))
    dress = P.mix(dress, P.COVENANT.cloth_light, P.line(x, 0.2, 0.003) * top)
    dress = P.mix(dress, NAVY, P.edge(0.085 - x, 0.0, 0.003) * top)
    dress = P.mix(dress, NAVY_DARK, np.maximum(P.line(x, 0.0, 0.004), P.line(x, 0.055, 0.003)) * top)
    dress = P.mix(P.mix(dress, RED, P.line(x, 0.096, 0.011) * top), BRASS, P.line(x, 0.11, 0.003, 0.002) * top)
    canvas.put("torso", dress)


def _paint_corset(canvas: P.Canvas) -> None:
    """Black boned sides and a crimson panel in front, open in the middle under the cord."""
    u, v = canvas.uv("extra_a")
    x, edge = np.abs(u - 0.5), 0.2 - 0.05 * v  # the panel narrows toward the waist
    img = P.mix(P.flat(u, CHAR), CHAR_DARK, P.edge(x, 0.36, 0.004))
    for bone in (0.24, 0.3, 0.38, 0.45):
        img = P.mix(img, CHAR_DARK, P.line(x, bone, 0.005))
        img = P.mix(img, P.COVENANT.cloth_light, P.line(x, bone + 0.011, 0.002, 0.002))
    img = P.mix(img, (205, 205, 205), P.edge(edge - x, 0.0, 0.003))
    img = P.mix(img, (150, 150, 150), np.maximum(P.edge(edge - x, 0.0, 0.003) * P.edge(x, edge - 0.03, 0.003),
                                                 P.line(x, 0.075, 0.003)))
    canvas.put("extra_a", img, spec=0.15)
    canvas.set_team("extra_a", P.edge(edge - x, 0.0, 0.003))
    gap = P.edge(0.022 - x, 0.0, 0.003)
    canvas.px("extra_a")[...] = P.mix(canvas.px("extra_a"), SOOT, gap)
    canvas.masks("extra_a")[..., 2] *= 1.0 - gap
    _gold_line(canvas, "extra_a", x, edge + 0.008, 0.005)
    _gold_line(canvas, "extra_a", v, 0.03, 0.022)
    _gold_line(canvas, "extra_a", v, 0.95, 0.022)


def _paint_skirts(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("skirt")  # the dress's skirt: charcoal folds, a wide crimson hem under two brass lines
    skirt = P.mix(P.flat(u, CHAR), CHAR_DARK, P.folds(rng, u, v, 20))
    hem = P.band(v, 0.68, 1.0)
    skirt = P.mix(skirt, (205, 205, 205), hem)
    skirt = P.mix(skirt, (146, 146, 146), hem * P.folds(rng, u, v, 26, depth=0.6))
    canvas.put("skirt", skirt)
    canvas.set_team("skirt", hem)
    _gold_line(canvas, "skirt", v, 0.675, 0.010)
    _gold_line(canvas, "skirt", v, 0.93, 0.008)

    u, v = canvas.uv("extra_b")  # the overskirt: black, a crimson ribbon, a burnt hem that still glows
    over = P.mix(P.flat(u, CHAR), CHAR_DARK, P.folds(rng, u, v, 14, depth=0.85))
    over = P.mix(over, P.COVENANT.cloth_light, P.line((u * 12) % 1.0, 0.15, 0.02, 0.01) * P.band(v, 0.1, 0.66))
    over = P.mix(over, SOOT, P.edge(v, 0.86, 0.01))
    over = P.mix(over, (205, 205, 205), P.line(v, 0.76, 0.075))
    canvas.put("extra_b", over)
    canvas.set_team("extra_b", P.line(v, 0.76, 0.075))
    _gold_line(canvas, "extra_b", v, 0.685, 0.010)
    _gold_line(canvas, "extra_b", v, 0.835, 0.010)
    _embers(canvas, "extra_b", u, v, 9)


def _paint_mantle(canvas: P.Canvas, rng) -> None:
    """The capelet: crimson down to a brass line, a black band and an edge that still glows. The cuffs of the sleeves
    and the boots are cut from its lower part (TRIM_V)."""
    u, v = canvas.uv("cloak")
    cloak = P.mix(P.flat(u, (205, 205, 205)), (150, 150, 150), P.folds(rng, u, v, 8, depth=0.85) * (v < 0.85))
    cloak = P.mix(cloak, SOOT, P.edge(v, 0.87, 0.004))
    canvas.put("cloak", cloak)
    canvas.set_team("cloak", P.edge(0.87 - v, 0.0, 0.004))
    _gold_line(canvas, "cloak", v, 0.87, 0.011)
    _embers(canvas, "cloak", u, v, 7)


def _paint_outfit(canvas: P.Canvas, rng) -> None:
    _paint_dress(canvas)
    _paint_corset(canvas)
    _paint_skirts(canvas, rng)
    _paint_mantle(canvas, rng)

    u, v = canvas.uv("sleeve")  # puffed sleeves: navy, gathered, slashed in crimson with brass edges
    sleeve = P.mix(P.flat(u, NAVY), NAVY_DARK, np.maximum(P.folds(rng, u, v, 8, depth=1.0),
                                                          P.edge(np.abs(u - 0.5), 0.4, 0.004)))
    x = np.abs(((u * 4.0) % 1.0) - 0.5)
    wide = 0.09 * np.sin(math.pi * np.clip((v - 0.12) / 0.74, 0.0, 1.0)) 
    sleeve = P.mix(sleeve, BRASS, P.edge(wide + 0.03 - x, 0.0, 0.01) * P.band(v, 0.12, 0.86))
    sleeve = P.mix(sleeve, RED, P.edge(wide - x, 0.0, 0.01) * P.band(v, 0.12, 0.86))
    sleeve = P.mix(sleeve, RED_DARK, P.edge(0.4 * wide - np.abs(x - 0.4 * wide), 0.0, 0.01) * P.band(v, 0.2, 0.8))
    canvas.put("sleeve", P.mix(sleeve, CHAR, P.band(v, 0.0, 0.07)))  # gathered into the shoulder seam
    _gold_line(canvas, "sleeve", v, 0.075, 0.008)

    u, v = canvas.uv("extra_c")  # boots: a laced front with a tongue, piped seams, a worn shin
    x = np.abs(u - 0.5)
    boot = P.mix(P.flat(u, LEATHER), LEATHER_DARK, P.edge(x, 0.33, 0.004))
    boot = P.mix(boot, LEATHER_DARK, P.edge(0.07 - x, 0.0, 0.004))
    boot = P.mix(boot, (104, 80, 78), np.maximum(P.line(x, 0.085, 0.006), P.line(x, 0.25, 0.004)))
    cord = P.line(x, 0.062 * np.abs(((v * 7.0) % 1.0) * 2.0 - 1.0), 0.010)
    canvas.put("extra_c", P.mix(boot, BONE, cord * P.band(v, 0.04, 0.97)), spec=0.12)


def _paint_limbs(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    P.paint_bands(canvas, "arm", [(0.0, 1.0, CHAR)])  # tight black undersleeves, wound with crimson ribbon
    u, v = canvas.uv("arm")
    for sgn in (-1.0, 1.0):
        ribbon = P.line((v * 7.0 + sgn * u) % 1.0, 0.5, 0.055, 0.02) * P.band(v, 0.62, 1.0)
        canvas.px("arm")[...] = P.mix(canvas.px("arm"), RED, ribbon)
    glove.paint(canvas, GLOVES)
    top = (37.6 - 28.4) / (37.6 - 15.0)  # black bloomers to a crimson ruffle, then striped stockings
    P.paint_bands(canvas, "leg", [(0.0, top, CHAR_DARK), (top - 0.035, top, RED), (top, 1.0, RED)])
    u, v = canvas.uv("leg")
    stripe = P.line((v - top) * 14.0 % 1.0, 0.5, 0.25, 0.03) * P.band(v, top + 0.03, 1.0)
    canvas.px("leg")[...] = P.mix(canvas.px("leg"), CHAR_DARK, stripe)
    _gold_line(canvas, "leg", v, top + 0.012, 0.010)
    u, v = canvas.uv("foot")
    x = np.abs(u - 0.5)
    shoe = P.mix(P.flat(u, LEATHER), LEATHER_DARK, P.edge(x, 0.34, 0.004))
    shoe = P.mix(shoe, LEATHER_DARK, P.line(v, 0.62 + 0.5 * x * x, 0.02, 0.006))  # the seam of the toe cap
    canvas.put("foot", P.mix(shoe, (104, 80, 78), P.line(v, 0.655 + 0.5 * x * x, 0.012, 0.006)), spec=0.12)


TEAM_LIFT = 1.24  # the team panels are painted lighter than the kit's grey


def _lift_team(canvas: P.Canvas) -> None:
    """Paints every team panel lighter than TEAM_GREY, so the crimson the game multiplies in stays a readable red
    on her black outfit instead of going maroon (in place on the whole atlas)."""
    team = canvas.mp[..., 2:3]
    canvas.img[...] = np.minimum(canvas.img * (1.0 + (TEAM_LIFT - 1.0) * team), 0.97)


def paint(canvas: P.Canvas, rng) -> None:
    _paint_limbs(canvas)
    _paint_face(canvas)
    _paint_hair(canvas)
    _paint_hat(canvas, rng)
    _paint_outfit(canvas, rng)
    _lift_team(canvas)
