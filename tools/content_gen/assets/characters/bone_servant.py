"""Bone Servant (fights for whoever raised it): a skeleton that a death mage calls out of the ground with a grave bell.
Soul fire burns in its ribs, in its eyes and out of a hole in its skull. It still wears what is left of the order that
buried it: a torn cape and cowl, one rusty shoulder plate, a broken belt with a rag and a cracked bell. No weapon: it
slashes with its claws."""

import math

import numpy as np

from .. import quat as Q
from . import kit, paint as P
from .rig import Dangle

NAME = "bone_servant"
TEAM = "none"
HOLDS = None

# Its palette: old bone, dusty plum grave cloth, rust, tarnished bronze and the green of the death school.
BONE, BONE_SHADE, BONE_LIGHT = (238, 229, 202), (190, 172, 156), (252, 247, 228)
BONE_LINE, SOCKET = (108, 88, 92), (30, 22, 38)
CLOTH, CLOTH_DARK, CLOTH_LIGHT = (112, 98, 112), (78, 66, 86), (144, 128, 138)
RUST, RUST_DARK, STEEL, STEEL_LIGHT = (170, 98, 58), (112, 60, 48), (128, 122, 132), (182, 178, 180)
LINEN, LINEN_DARK, LINEN_LIGHT = (176, 160, 142), (112, 94, 94), (206, 192, 168)
LEATHER, LEATHER_DARK = (104, 74, 58), (70, 48, 46)
BRONZE, BRONZE_DARK, VERDIGRIS = (184, 146, 78), (124, 90, 56), (104, 158, 128)
GLOW, GLOW_DEEP, GLOW_CORE = (142, 222, 92), (34, 130, 66), (232, 255, 176)

SWATCHES = {
    "bone": BONE,
    "bone_shade": BONE_SHADE,
    "tooth": (252, 247, 228),
    "claw": (96, 80, 84),
    "line": BONE_LINE,
    "socket": SOCKET,
    "cloth": CLOTH,
    "lining": CLOTH_DARK,
    "linen": LINEN,
    "rust": P.Swatch(RUST, spec=0.15),
    "rust_dark": RUST_DARK,
    "leather": LEATHER,
    "bronze": P.Swatch(BRONZE, spec=0.4),
    "glow": P.Swatch(GLOW, illum=1.0),
    "glow_deep": P.Swatch(GLOW_DEEP, illum=1.0),
    "core": P.Swatch(GLOW_CORE, illum=1.0),
}

CAPE = ((1.0, 58.0, -4.0), (1.6, 48.0, -6.2), (2.4, 36.0, -7.0), (3.6, 15.0, -8.0))
RAG = ((-0.3, 40.6, 4.6), (-0.3, 33.0, 5.7), (-0.3, 24.0, 6.0))
BELL, BELL_TIP = (-6.3, 39.6, 2.4), (-6.7, 32.4, 2.6)
FLAME = ((1.9, 70.9, 1.5), (2.2, 76.0, 0.4), (2.4, 81.6, -3.2))
SOUL, SOUL_TIP = (0.0, 49.6, 0.4), (0.0, 57.6, 0.4)
_THROUGH = -7.0  # radius of a joint that swings inside the body: the spheres that keep cloth out do not hold it

JOINTS = [
    ("jaw", "head", (0.0, 65.2, 0.4), Dangle(tip=(0.0, 62.0, 4.2), stiffness=150.0, damping=5.0, hang=0.0, limit=13.0)),
    ("flame", "head", FLAME[0], Dangle(stiffness=90.0, damping=8.0, hang=0.8, limit=26.0)),
    ("flame2", "flame", FLAME[1], Dangle(tip=FLAME[2], stiffness=65.0, damping=6.5, hang=0.8, limit=38.0)),
    ("soul", "chest", SOUL, Dangle(tip=SOUL_TIP, stiffness=60.0, damping=4.0, hang=1.0, limit=24.0, radius=_THROUGH)),
    ("cape", "chest", CAPE[0], Dangle(stiffness=70.0, damping=6.5, hang=0.7, limit=35.0)),
    ("cape2", "cape", CAPE[1], Dangle(stiffness=55.0, damping=5.5, hang=0.85, limit=40.0, radius=1.0)),
    ("cape3", "cape2", CAPE[2], Dangle(tip=CAPE[3], stiffness=45.0, damping=4.5, hang=0.9, limit=70.0, radius=2.4)),
    ("rag", "pelvis", RAG[0], Dangle(stiffness=60.0, damping=5.0, hang=0.8, limit=45.0, radius=0.0)),
    ("rag2", "rag", RAG[1], Dangle(tip=RAG[2], stiffness=45.0, damping=4.5, hang=0.9, limit=50.0, radius=0.2)),
    ("bell", "pelvis", BELL, Dangle(tip=BELL_TIP, stiffness=70.0, damping=3.5, hang=1.0, limit=55.0, radius=1.0)),
]

# A hunched prowl: the back bent, the skull pushed forward and cocked like a curious dog's.
STANCE = {"spine": Q.rx(5.0), "chest": Q.rx(8.0), "neck": Q.rx(6.0), "head": Q.chain(Q.rx(-15.0), Q.rz(7.0)),
          "clavicle_l": Q.ry(-6.0), "clavicle_r": Q.ry(6.0)}

SPINE_SKIN = ("pelvis", "spine", "chest", "neck", "head")


def _unit(v) -> np.ndarray:
    v = np.asarray(v, np.float64)
    return v / max(float(np.linalg.norm(v)), 1e-9)


def _radial(az: float) -> np.ndarray:
    a = math.radians(az)
    return np.array([math.sin(a), 0.0, math.cos(a)])


def _bump(x: float, at: float, width: float) -> float:
    return math.exp(-((x - at) / width) ** 2)


# ---- bones ----

# How thick a long bone is along its length: (share of the length, share of the end's knob, share of the shaft).
_LONG = (((0.0, 0.62, 0.0), (0.035, 0.96, 0.0), (0.085, 0.98, 0.0), (0.15, 0.55, 0.5), (0.26, 0.0, 1.06), (0.5, 0.0, 0.94),
          (0.74, 0.0, 1.06), (0.85, 0.55, 0.5), (0.915, 0.98, 0.0), (0.965, 0.96, 0.0), (1.0, 0.62, 0.0)),
         ((0.0, 0.9, 0.0), (0.16, 0.2, 0.85), (0.84, 0.2, 0.85), (1.0, 0.9, 0.0)),
         ((0.0, 0.85, 0.0), (0.5, 0.0, 1.35), (1.0, 0.85, 0.0)))


def _long_bone(fig: kit.Figure, a, b, knobs, shaft: float, skin, rect: str = "arm", bow=(0.0, 0.0, 0.0), sides: int = 6,
               up=(0.0, 0.0, 1.0), upto: int = 2) -> None:
    """A bone from a to b with a knob at either end (their radii) and a thin shaft that bows by `bow` in the middle."""
    if fig.lod > upto:
        return
    a, b, bow = (np.asarray(p, np.float64) for p in (a, b, bow))
    table = _LONG[fig.lod]
    pts = np.array([a + (b - a) * t + bow * math.sin(math.pi * t) for t, _, _ in table])
    radii = np.array([k * knobs[0 if t < 0.5 else 1] + s * shaft for t, k, s in table])
    fig._swept(pts, np.stack([radii, radii], axis=1), rect, skin, fig._sides(sides), up, (0.0, 1.0), (0.0, 1.0),
               (True, True), 60.0, None)


def _spine_at(y: float) -> np.ndarray:
    """The middle of the backbone at height y: hollow at the waist, round at the shoulders."""
    ys = (38.0, 41.0, 44.0, 48.0, 53.0, 57.0, 60.0, 62.5, 64.6)
    zs = (-2.3, -1.6, -0.9, -1.3, -2.5, -2.2, -1.1, -0.4, -0.3)
    return np.array([0.0, y, float(np.interp(y, ys, zs))])


VERTEBRAE = tuple((41.2 + 1.62 * k, 1.12 - 0.02 * k) for k in range(11)) + ((59.1, 0.84), (60.5, 0.78), (61.8, 0.74),
                                                                            (63.0, 0.72))


def _spine(fig: kit.Figure) -> None:
    """The backbone: a spool for every vertebra, each with a thorn that points back and down."""
    skin = fig.chain_skin(*SPINE_SKIN)
    if fig.lod:
        ys = np.linspace(39.6, 64.4, fig.pick(0, 19, 5))
        radii = [[(0.7, 1.15)[k % 2]] * 2 for k in range(len(ys))] if fig.lod == 1 else np.full((len(ys), 2), 0.95)
        fig._swept(np.array([_spine_at(y) for y in ys]), np.asarray(radii), "torso", skin, fig.pick(0, 5, 3),
                   (0.0, 0.0, 1.0), (0.0, 1.0), (0.0, 1.0), (False, False), 60.0, None)
        return
    for k, (y, r) in enumerate(VERTEBRAE):
        c, half = _spine_at(y), 0.62 if k < 11 else 0.5
        lean = _unit(_spine_at(y + 0.5) - _spine_at(y - 0.5))
        at = [c + lean * half * t for t in (-1.0, -0.72, 0.0, 0.72, 1.0)]
        fig.sweep(at, [(0.72 * r, 0.62 * r), (r, 0.86 * r), (0.72 * r, 0.62 * r), (r, 0.86 * r), (0.72 * r, 0.62 * r)],
                  "torso", skin(c), sides=6, smooth_angle=44.0, v=(0.1, 0.3))
        back = c + (0.0, -0.1, -0.4 * r)
        long = 1.7 if k < 11 else 1.1
        fig.sweep([back, back + (0.0, -0.35, -0.7 * long), back + (0.0, -0.95, -1.15 * long)],
                  [(0.34, 0.5), (0.26, 0.4), 0.0], "bone", skin(c), sides=4, smooth_angle=44.0)
        if 1 <= k < 11:  # the stubs at its sides
            for sgn in (1.0, -1.0):
                fig.sweep([c + (sgn * 0.5 * r, 0.0, -0.2), c + (sgn * 1.75 * r, 0.12, -0.75)], [(0.34, 0.3), (0.2, 0.2)],
                          "bone", skin(c), sides=4, smooth_angle=44.0)


# The ribs from the collar down: (height at the spine, half-width, depth to the front, how far the front end hangs
# below the spine's, azimuth where it ends: 14 = at the breastbone, 60 = a floating rib).
RIBS = ((58.4, 3.7, 2.5, 1.2, 15.0), (56.8, 4.9, 3.1, 1.7, 14.0), (55.1, 5.7, 3.6, 2.1, 13.0), (53.4, 6.1, 3.9, 2.5, 13.0),
        (51.7, 6.1, 4.0, 2.6, 18.0), (50.0, 5.8, 3.9, 2.9, 30.0), (48.4, 5.2, 3.6, 3.1, 62.0))
RIB_LODS = (2, 0, 2, 1, 2, 1, 2)      # highest LOD that keeps the rib


def _ribcage(fig: kit.Figure) -> None:
    """Seven pairs of ribs round nothing but air and fire, the breastbone, and one rib of its left side broken off."""
    for k, ((y, w, d, drop, end), keep) in enumerate(zip(RIBS, RIB_LODS)):
        if fig.lod > keep:
            continue
        for side, sgn in fig.sides:
            stop = 74.0 if (k, side) == (4, "l") else end
            path, radii = [], []
            turns = np.linspace(174.0, stop, fig.pick(7, 5, 4))
            for i, az in enumerate(turns):
                t = (174.0 - az) / (174.0 - end)
                a = math.radians(sgn * az)
                hang = drop * (t ** 1.3 if t < 0.8 else 0.75 - 0.9 * (t - 0.8))
                z = _spine_at(y)[2] * 0.55 + 0.55
                path.append((w * math.sin(a), y - hang, z + (d if az < 90.0 else d + 0.4) * math.cos(a)))
                radii.append((0.5 if 0 < i < len(turns) - 1 else 0.36, 0.3))
            pts = np.array(path)
            if fig.lod == 0:
                table = kit.spline(np.concatenate([pts, np.array(radii)], axis=1), 2)
                pts, radii = table[:, :3], table[:, 3:]
            thick = fig.pick(1.0, 1.15, 1.6)
            fig._swept(pts, np.asarray(radii) * thick, "torso", "chest", fig.pick(5, 4, 3), _radial(174.0 * sgn),
                       (0.35, 1.0), (0.0, 1.0), (True, True), 60.0, lambda t: 0.8)
    plate = ((58.4, 1.35, 1.9), (57.3, 1.5, 2.45), (56.3, 0.95, 2.85), (54.4, 0.98, 3.35), (52.4, 1.05, 3.75),
             (51.0, 0.7, 3.95), (49.8, 0.0, 4.0))
    fig.sweep([(0.0, y, z + 0.1) for y, _, z in plate], [(w, 0.42) if w else 0.0 for _, w, _ in plate], "torso", "chest",
              sides=6, v=(0.0, 0.3))


def _girdle(fig: kit.Figure) -> None:
    """Collar bones and shoulder blades."""
    for side, sgn in fig.sides:
        clav = f"clavicle_{side}"

        def skin(p, clav=clav):
            return fig.skin(clav, "chest", float(np.clip((abs(p[0]) - 0.5) / 3.0, 0.0, 1.0)))
        path = [(sgn * 0.9, 58.6, 2.5), (sgn * 2.8, 59.2, 2.6), (sgn * 5.0, 59.8, 1.2), (sgn * 7.2, 59.6, 0.1)]
        fig.sweep(path, [0.62, 0.44, 0.46, 0.72], "arm", skin, sides=6, upto=1)
        blade = [(sgn * 6.8, 59.3, -1.3), (sgn * 5.2, 58.4, -2.9), (sgn * 4.2, 56.4, -3.9), (sgn * 3.6, 53.6, -4.2),
                 (sgn * 3.4, 51.8, -4.0)]
        fig.sweep(blade, [(0.7, 0.5), (1.5, 0.34), (1.75, 0.32), (1.0, 0.3), 0.0], "arm", (clav, "chest", 0.5), sides=5,
                  up=(0, 0, -1), upto=1)
        fig.sweep([(sgn * 3.0, 57.4, -3.9), (sgn * 5.2, 58.6, -3.3), (sgn * 7.2, 59.8, -1.2)], [0.2, 0.42, 0.5], "arm",
                  (clav, "chest", 0.5), sides=5, upto=0)


def _joint_fire(fig: kit.Figure, at, r: float, skin) -> None:
    """A spark of soul fire that holds two bones together."""
    with fig.no_outline():
        fig.gem(at, r, "glow", skin, length=1.3, sides=5, upto=0)


def _arms(fig: kit.Figure) -> None:
    for side, sgn in fig.sides:
        upper, fore = f"upper_arm_{side}", f"forearm_{side}"
        _long_bone(fig, (sgn * 7.0, 58.0, 0.0), (sgn * 17.9, 58.0, 0.0), (1.5, 1.3), 0.78, upper, bow=(0.0, 0.0, -0.35))
        _long_bone(fig, (sgn * 18.2, 58.0, -0.75), (sgn * 28.4, 57.9, -0.72), (1.05, 0.62), 0.5, fore,
                   bow=(0.0, 0.0, -0.55), sides=6)
        _long_bone(fig, (sgn * 19.0, 58.1, 0.7), (sgn * 28.5, 58.1, 0.62), (0.78, 0.82), 0.48, fore,
                   bow=(0.0, 0.1, 0.6), sides=6)
        _joint_fire(fig, (sgn * 18.4, 58.0, 0.4), 0.85, (upper, fore, 0.5))
        _joint_fire(fig, (sgn * 6.5, 58.4, 0.0), 0.8, f"clavicle_{side}")
        _claw_hand(fig, side, sgn)


# The fingers, index first: (z at the knuckle, how far it spreads, length of the claw); the thumb by its points.
FINGERS = ((1.35, 1.9, 1.0), (0.48, 0.62, 1.12), (-0.42, -0.6, 1.06), (-1.25, -1.85, 0.92))
# Along a finger: (inches out from the wrist's bones, height, share of the spread, radius)
FINGER = ((0.0, 0.0, 0.15, 0.46), (0.45, 0.1, 0.3, 0.32), (2.2, 0.3, 0.72, 0.34), (2.65, 0.3, 0.82, 0.52),
          (3.05, 0.2, 0.9, 0.34), (4.05, -0.2, 1.0, 0.32), (4.4, -0.4, 1.02, 0.46), (4.75, -0.75, 1.03, 0.33),
          (5.35, -1.6, 1.04, 0.36))


def _claw_hand(fig: kit.Figure, side: str, sgn: float) -> None:
    """A bony hand: a cluster of wrist bones, four spread fingers and a thumb, bent like a rake, with long claws."""
    hand, x0 = f"hand_{side}", 28.9
    fig.ball((sgn * 29.0, 58.0, 0.0), 1.12, "bone", hand, sides=6, squash=(0.8, 0.72, 1.12))
    if fig.lod == 2:
        for z, spread, _ in FINGERS[::2]:
            path = [(sgn * 29.2, 58.0, 0.3 * z), (sgn * 31.6, 58.3, z), (sgn * 35.4, 56.0, spread * 1.1)]
            fig.sweep(path, [0.6, 0.72, 0.0], "bone", hand, sides=3, cap_start=False)
        return
    for z, spread, claw in FINGERS:
        path = [np.array([sgn * (x0 + x), 58.0 + y, z * share + (spread - z) * max(0.0, share - 0.5) * 2.0])
                for x, y, share, _ in FINGER]
        radii = [r for *_, r in FINGER]
        if fig.lod == 1:
            path, radii = path[::4], [0.42, 0.42, 0.3]
        fig.sweep(path, radii, "bone", hand, sides=5, smooth_angle=44.0, cap_start=False)
        end = path[-1]
        tip = end + (sgn * 0.5, -2.1 * claw, 0.05 * spread)
        fig.sweep([end + (sgn * -0.08, 0.2, 0.0), end + (sgn * 0.55 * claw, -0.8 * claw, 0.0), tip], [0.42, 0.32, 0.0],
                  "claw", hand, sides=4, smooth_angle=44.0, cap_start=False)
    thumb = [(29.0, 57.8, 0.8), (29.9, 57.6, 1.9), (30.3, 57.5, 2.3), (30.7, 57.3, 2.6), (31.7, 56.7, 3.0),
             (32.1, 56.3, 3.05)]
    fig.sweep([(sgn * x, y, z) for x, y, z in thumb], [0.42, 0.32, 0.5, 0.33, 0.3, 0.36], "bone", hand, sides=5,
              smooth_angle=44.0, cap_start=False, upto=0)
    fig.sweep([(sgn * 32.0, 56.4, 3.05), (sgn * 32.5, 55.8, 3.0), (sgn * 32.6, 55.0, 2.8)], [0.4, 0.3, 0.0], "claw",
              hand, sides=5, smooth_angle=44.0, cap_start=False, upto=0)


def _pelvis(fig: kit.Figure) -> None:
    """The two wings of the hip bone, open like a butterfly, the sacrum between them and the arch in front."""
    for _, sgn in fig.sides:
        crest = [(0.9, 41.4, -3.3), (2.8, 42.7, -3.4), (4.9, 43.0, -1.9), (6.1, 42.3, 0.3), (6.0, 40.9, 2.3)]
        waist = [(0.8, 39.8, -3.0), (2.0, 40.2, -2.9), (3.6, 40.3, -1.5), (4.6, 40.0, 0.3), (4.9, 39.7, 1.9)]
        socket = [(1.3, 38.2, -2.6), (2.2, 38.0, -2.0), (3.2, 37.6, -0.9), (3.7, 37.4, 0.2), (3.8, 37.8, 1.3)]
        rows = [(v, [(sgn * x, y, z) for x, y, z in row]) for v, row in ((0.0, crest), (0.5, waist), (1.0, socket))]
        fig.grid(rows, "leg", "pelvis", outward=(0.0, 44.0, 2.0), back_rect="bone_shade")
        fig.sweep([(sgn * x, y, z) for x, y, z in crest], [(0.45, 0.42), 0.55, 0.62, 0.62, 0.5], "bone", "pelvis",
                  sides=4, upto=1)
        fig.ball((sgn * 4.1, 37.4, 0.2), 1.75, "bone", "pelvis", sides=6, squash=(0.8, 1.0, 1.0))
        arch = [(sgn * 4.0, 38.0, 1.2), (sgn * 2.4, 37.6, 2.7), (sgn * 0.35, 36.9, 3.3)]
        fig.sweep(arch, [0.72, 0.52, 0.72], "bone", "pelvis", sides=4)
        loop = [(sgn * 3.9, 36.6, 0.0), (sgn * 3.0, 34.6, -0.4), (sgn * 1.7, 34.8, 1.4), (sgn * 0.45, 36.5, 3.0)]
        fig.sweep(loop, [0.7, 0.72, 0.5, 0.5], "bone", "pelvis", sides=4, upto=1)
    tail = [(0.0, 41.4, -2.0), (0.0, 39.8, -2.9), (0.0, 37.8, -3.3), (0.0, 36.0, -2.7), (0.0, 35.2, -2.0)]
    fig.sweep(tail, [(1.35, 0.9), (1.6, 0.8), (1.1, 0.6), (0.5, 0.42), 0.0], "torso", "pelvis", sides=7, up=(0, 0, -1),
              v=(0.1, 0.5), upto=1)


def _legs(fig: kit.Figure) -> None:
    for side, sgn in fig.sides:
        thigh, shin, x = f"thigh_{side}", f"shin_{side}", sgn * kit.HIP_X
        fig.sweep([(x, 37.4, 0.4), (x + sgn * 0.8, 37.1, 0.2), (x + sgn * 1.75, 36.0, 0.0)], [1.25, 0.85, 1.15], "bone",
                  (thigh, "pelvis", 0.8), sides=7, upto=1)
        _long_bone(fig, (x + sgn * 1.2, 37.0, 0.0), (x, 20.9, 0.1), (1.2, 1.75), 0.95, thigh, rect="leg",
                   bow=(0.0, 0.0, 0.7), sides=7)
        _long_bone(fig, (x - sgn * 0.1, 20.2, 0.0), (x, 3.7, -0.1), (1.62, 1.12), 0.84, shin, rect="leg",
                   bow=(0.0, 0.0, 0.35), sides=7)
        _long_bone(fig, (x + sgn * 1.45, 18.8, -0.7), (x + sgn * 1.05, 4.0, -0.5), (0.62, 0.72), 0.36, shin, rect="leg",
                   bow=(sgn * 0.35, 0.0, -0.2), sides=5, upto=1)
        fig.ball((x, 20.9, 1.75), 0.92, "bone", (thigh, shin, 0.5), sides=6, squash=(1.0, 1.05, 0.6), upto=1)
        _joint_fire(fig, (x, 20.5, 0.3), 1.0, (thigh, shin, 0.5))
        _foot_bones(fig, side, sgn, x)


# The toes, big toe first: (inches from the middle of the foot toward its inside, reach, radius).
TOES = ((1.15, 6.9, 0.52), (0.5, 7.2, 0.4), (-0.12, 7.0, 0.38), (-0.72, 6.5, 0.36), (-1.3, 5.9, 0.36))


def _foot_bones(fig: kit.Figure, side: str, sgn: float, x: float) -> None:
    """Heel and ankle, and five long toes with claws that splay on the floor."""
    foot = f"foot_{side}"
    heel = [(x, 3.3, 0.6), (x, 2.7, -0.4), (x, 1.75, -1.7), (x, 1.1, -2.7)]
    fig.sweep(heel, [(1.0, 0.9), (1.2, 1.2), (1.05, 1.2), (0.75, 0.8)], "bone", foot, sides=6, up=(0, 1, 0))
    if fig.lod == 2:
        fig.sweep([(x, 2.6, 0.4), (x, 1.3, 3.6), (x, 0.35, 7.2)], [(1.2, 0.8), (1.6, 0.6), (1.3, 0.2)], "bone", foot,
                  sides=4, up=(0, 1, 0))
        return
    for inside, reach, r in TOES if fig.lod == 0 else TOES[::2]:
        r = r * fig.pick(1.0, 1.35, 1.0)
        at = lambda t: x - sgn * inside * (0.62 + 0.48 * t)
        path = [(at(0.0), 2.3, 0.8), (at(0.15), 2.25, 1.5), (at(0.5), 1.15, 4.0), (at(0.6), 0.85, 4.6), (at(0.7), 0.95, 5.2),
                (at(0.85), 0.8, reach - 0.9), (at(0.9), 0.45, reach - 0.3)]
        fig.sweep(path, [1.15 * r, 0.8 * r, 0.8 * r, 1.25 * r, 0.8 * r, 0.95 * r, 0.7 * r], "bone", foot, sides=4,
                  up=(0, 1, 0), smooth_angle=44.0)
        fig.sweep([(at(0.88), 0.6, reach - 0.5), (at(0.98), 0.45, reach + 0.25), (at(1.05), 0.08, reach + 0.85)],
                  [0.85 * r, 0.6 * r, 0.0], "claw", foot, sides=4, up=(0, 1, 0), smooth_angle=44.0, upto=0)


# ---- the skull ----

# The cranium: (y, half-width, front depth, back depth, z of the centre), crown to the tips of the upper teeth.
SKULL = ((72.6, 0.0, 0.0, 0.0, -0.5), (72.1, 2.3, 2.25, 2.6, -0.5), (70.9, 3.85, 3.75, 4.2, -0.4),
         (69.3, 4.45, 4.3, 4.75, -0.3), (67.8, 4.5, 4.35, 4.8, -0.2), (66.4, 4.25, 4.35, 4.5, -0.1),
         (65.2, 3.85, 4.3, 3.8, 0.1), (64.2, 2.95, 4.2, 2.8, 0.4), (63.05, 2.45, 4.1, 1.9, 0.7))
SKULL_CURVE = kit.spline(SKULL, 6)[::-1]
SKULL_ROWS = ((72.6, 72.5, 72.2, 71.7, 71.0, 70.1, 69.1, 68.3, 67.6, 67.0, 66.4, 65.8, 65.2, 64.6, 63.9, 63.05),
              (72.6, 71.9, 70.0, 67.8, 66.4, 65.0, 63.05), (72.6, 70.9, 67.6, 65.2, 63.05))
EYE_AZ, EYE_Y = 26.5, 66.35       # the middle of an eye socket
_AZ_INCH = P.FACE_ARC / (2.0 * kit.FACE_HALF_ANGLE)   # inches of the face rect per degree


def _socket_distance(X, Y, side: float):
    """How far (X, Y) in inches on the face lies inside (< 1) or outside an eye socket: large, round, its brow drawn
    down toward the nose."""
    ex, ey = (X * side - EYE_AZ * _AZ_INCH) / 1.62, (Y - (EYE_Y - P.FACE_EYES)) / 1.5
    lid = ey - 0.42 * ex - 0.78     # above this slanted line is the brow
    return np.maximum(np.abs(np.hypot(ex, ey + 0.1 * ex)), 1.0 + 1.1 * lid)


def _skull_point(az: float, y: float) -> np.ndarray:
    """A point on the skull: cheekbones and brows stand out, sockets, nose and temples are pressed in."""
    rs, rff, rfb, z = (float(np.interp(y, SKULL_CURVE[:, 0], SKULL_CURVE[:, k])) for k in (1, 2, 3, 4))
    X, Y, side = az * _AZ_INCH, y - P.FACE_EYES, 1.0 if az >= 0.0 else -1.0
    inside = float(np.clip((1.12 - _socket_distance(X, Y, side)) / 0.42, 0.0, 1.0))
    out = -1.25 * inside * inside * (3.0 - 2.0 * inside)
    a = abs(az)
    out += (1.0 - inside) * (0.42 * _bump(y, 68.0 + 0.012 * a, 0.55) * _bump(a, 26.0, 26.0) +
                             0.62 * _bump(y, 65.25, 0.55) * _bump(a, 50.0, 15.0))
    out -= 0.45 * _bump(y, 67.6, 1.1) * _bump(a, 72.0, 13.0) + 0.55 * _bump(y, 64.1, 0.55) * _bump(a, 60.0, 14.0)
    out -= 0.5 * _bump(y, 65.0, 0.5) * _bump(a, 0.0, 6.0)
    r, out = math.radians(az), out if y < 72.0 else 0.0
    return np.array([(rs + out) * math.sin(r), y, z + ((rff if a < 90.0 else rfb) + out) * math.cos(r)])


def _skull_height(az: float, y: float) -> float:
    """The height of a row at azimuth az: behind the teeth the skull ends higher up."""
    rise = float(np.clip((abs((az + 180.0) % 360.0 - 180.0) - 40.0) / 34.0, 0.0, 1.0))
    return y + 1.3 * rise * rise * (3.0 - 2.0 * rise) * max(0.0, (65.2 - y) / 2.15)


def _skull_u(az: float) -> float:
    """Where azimuth az (0 .. 360) lies across the face rect: the front at the kit's scale, the plain back squeezed into
    its two edges."""
    away = min(az, 360.0 - az)
    reach = away / (2.0 * kit.FACE_HALF_ANGLE) if away < 85.0 else 0.425 + 0.07 * (away - 85.0) / 95.0
    return 0.5 + (reach if az <= 180.0 else -reach)


def _skull(fig: kit.Figure) -> None:
    """The cranium with the upper teeth, all of it in the 'face' rect."""
    ys = SKULL_ROWS[fig.lod]
    half = fig.pick([5.0 * k for k in range(21)] + [118.0, 136.0, 157.0, 180.0],
                    [12.5 * k for k in range(9)] + [140.0, 180.0], [25.0 * k for k in range(5)] + [180.0])
    turns = half + [360.0 - az for az in half[::-1]]  # from the front round by its left; the back edge is there twice
    pos, uvs, tris, ncol = [], [], [], len(turns)
    for row in ys:
        for k, az in enumerate(turns):
            y = _skull_height(az, row)
            pos.append(_skull_point((az + 180.0) % 360.0 - 180.0, y))
            u = _skull_u(az) if k != len(half) else 0.005
            uvs.append(fig.mb._uv("face", u, (P.FACE_TOP - y) / P.FACE_HEIGHT))
    for r in range(len(ys) - 1):
        for c in range(ncol - 1):
            a, d = r * ncol + c, (r + 1) * ncol + c
            tris += [(a, d, d + 1), (a, d + 1, a + 1)]
    start = len(fig.mb.parts)
    fig.mb.triangles(pos, uvs, tris, [fig.skin("head")] * len(pos), smooth_angle=80)
    fig._mark(start)
    rim = pos[-ncol:] + [np.array([0.0, 65.0, 0.4])]  # the roof of the mouth: dark
    with fig.no_outline():
        start = len(fig.mb.parts)
        fig.mb.triangles(rim, [fig.mb._uv("socket", 0.5, 0.5)] * len(rim),
                         [(ncol, k + 1, k) for k in range(ncol - 1)], [fig.skin("head")] * len(rim))
        fig._mark(start)
    seam = [_skull_point((az + 180.0) % 360.0 - 180.0, y) for az, y in
            ((128, 67.4), (141, 68.6), (150, 68.3), (161, 69.6), (170, 69.2), (180, 70.3), (191, 69.3), (201, 69.5),
             (211, 68.2), (221, 68.5), (233, 67.2))]
    with fig.no_outline():  # the seam of the skull behind
        fig.sweep(seam, (0.08, 0.05), "line", "head", sides=3, up=(0, 0, -1), smooth_angle=44.0, upto=0)
    for sgn in (1.0, -1.0):  # its fangs
        root = _skull_point(sgn * 25.0, 63.5)
        fig.sweep([root - _radial(sgn * 25.0) * 0.1, root + (0.0, -0.55, 0.0), root + (0.0, -1.15, -0.1)],
                  [(0.34, 0.26), (0.3, 0.24), 0.0], "tooth", "head", sides=5, up=tuple(_radial(sgn * 25.0)),
                  smooth_angle=44.0, upto=0)


# The lower jaw from the ear to the chin: points of its middle line; its half-height and half-thickness there.
JAW = ((3.72, 65.6, 0.7), (3.5, 64.3, 0.9), (2.95, 63.05, 1.5), (2.2, 62.4, 2.85), (1.2, 62.05, 3.8), (0.0, 61.95, 4.1))
JAW_SIZE = ((0.5, 0.3), (1.05, 0.34), (1.15, 0.38), (0.84, 0.42), (0.78, 0.46), (0.9, 0.52))
LOWER_TEETH_V = 0.934             # below here the face rect holds the lower teeth


def _jaw(fig: kit.Figure) -> None:
    """The lower jaw on a joint of its own, so it clacks when it walks, and its teeth."""
    half = [np.array(p) for p in JAW]
    path = half[:-1] + [p * (-1.0, 1.0, 1.0) for p in half[::-1]]
    size = list(JAW_SIZE[:-1]) + list(JAW_SIZE[::-1])
    fig.sweep(path, size, "torso", "jaw", sides=7, up=(1.0, 0.0, 0.0), v=(0.0, 0.3))
    near = path[1:-1]  # the dark of the mouth, from the jaw up to the cheekbones
    dark = [(0.0, [p * (0.78, 1.0, 0.9) + (0.0, 65.0 - p[1], 0.0) for p in near]), (1.0, [p * (0.93, 1.0, 0.95) for p in near])]
    with fig.no_outline():
        fig.grid(dark, "socket", lambda p: "head" if p[1] > 64.6 else "jaw", outward=(0.0, 63.0, 0.0), back_rect="socket",
                 smooth_angle=44.0, upto=1)
    rows, n = [], fig.pick(9, 5, 3)
    for v, y, out in ((LOWER_TEETH_V + 0.003, 62.92, 0.0), (0.997, 62.3, 0.06)):
        turns = np.linspace(-46.0, 46.0, n)
        rows.append((v, [((2.75 + out) * math.sin(math.radians(a)), y, 0.55 + (3.75 + out) * math.cos(math.radians(a)))
                         for a in turns]))
    fig.grid(rows, "face", "jaw", outward=(0.0, 62.6, 0.0), back_rect="socket", u=(0.29, 0.71), upto=1, rim=False)


def _ember(fig: kit.Figure, centre, side, out, size: float, tail: float, rect: str, upto: int) -> None:
    """A flat drop of fire: round below, drawn out to a point that licks up and to its `side`."""
    if fig.lod > upto:
        return
    turns = fig.pick((0.0, 0.2, 0.5, 0.95, 1.5, 2.1, 2.7, 3.6, 4.2, 4.8, 5.33, 5.78, 6.08), (0.0, 0.5, 1.5, 2.6, 3.7, 4.8, 5.78),
                     (0.0, 0.9, 2.3, 4.0, 5.4))
    pts = [np.asarray(centre)]
    for t in turns:
        away = min(t, 2.0 * math.pi - t)
        r = size * (1.0 + tail * math.exp(-(away / 0.42) ** 2))
        a = 0.55 + t + 0.18 * (r / size - 1.0)  # measured from straight up toward `side`, the point bent on
        pts.append(centre + side * (r * math.sin(a)) + np.array([0.0, r * math.cos(a), 0.0]))
    n = len(turns)
    tris = [(0, 1 + k, 1 + (k + 1) % n) for k in range(n)]
    normal = np.cross(pts[2] - pts[1], pts[3] - pts[1])
    if fig._faces(pts, tris, np.asarray(centre) - out) < 0.0 or normal @ normal == 0.0:
        tris = [(a, c, b) for a, b, c in tris]
    start = len(fig.mb.parts)
    fig.mb.triangles(pts, [fig.mb._uv(rect, 0.5, 0.5)] * len(pts), tris, [fig.skin("head")] * len(pts))
    fig._mark(start, force_plain=True)


def _eyes(fig: kit.Figure) -> None:
    """Soul fire deep in the sockets: an ember with a white heart in each, the left one larger."""
    for sgn, size in ((1.0, 0.84), (-1.0, 0.68)):
        out = _unit(_radial(sgn * 14.0))
        side = sgn * np.array([out[2], 0.0, -sgn * abs(out[0]) * sgn])
        c = _skull_point(sgn * EYE_AZ, EYE_Y - 0.15) + out * 0.5 - side * 0.12
        _ember(fig, c, side, out, size * 1.2, 1.15, "glow_deep", 1)
        _ember(fig, c + out * 0.14, side, out, size * 0.95, 1.05, "glow", 2)
        _ember(fig, c + out * 0.26 - (0.0, 0.05, 0.0), side, out, size * 0.45, 0.8, "core", 1)


# The flame out of the hole in its skull: (end, width, highest LOD, how far its middle bows to its left).
FLAME_LOCKS = (((2.4, 82.6, -3.6), 3.2, 1, 0.5), ((5.2, 78.6, -2.2), 2.3, 1, 1.0), ((-0.2, 78.8, -2.6), 2.2, 1, -0.7),
               ((3.9, 80.4, -5.0), 1.9, 0, 0.8), ((0.9, 76.0, 0.8), 1.4, 0, -0.5), ((4.4, 75.4, 0.6), 1.4, 0, 0.7))


def _head_fire(fig: kit.Figure) -> None:
    skin = fig.chain_skin("head", "flame", "flame2")
    root = np.array(FLAME[0])
    with fig.no_outline():
        if fig.lod == 2:
            fig.sweep([root, root + (0.3, 3.2, -0.6), FLAME_LOCKS[0][0]], [0.5, (1.7, 1.3), 0.0], "sleeve", skin, sides=4)
            return
        for (x, y, z), width, upto, bow in FLAME_LOCKS:
            end = np.array([x, y, z])
            path = [root + (0.12 * (x - 2.0), -0.3, 0.0), root + (end - root) * (0.5, 0.33, 0.12) + (bow, 0.0, 0.0),
                    root + (end - root) * (0.55, 0.68, 0.5) + (0.5 * bow, 0.0, 0.0), end]
            fig.lock(path, width, 0.9 * width, skin, rect="sleeve", up=(0.0, 0.25, 1.0), root=0.35, v=(0.0, 1.0),
                     sides=5, upto=upto)


def _soul(fig: kit.Figure) -> None:
    """The fire in its ribs: a flame with a bright heart where a heart was."""
    skin = fig.chain_skin("soul")
    with fig.no_outline():
        body = ((49.4, 0.0), (49.9, 1.1), (51.0, 1.95), (52.4, 1.9), (54.0, 1.25), (55.6, 0.65), (57.6, 0.0))
        fig.sweep([(0.35 * math.sin(1.1 * (y - 49.0)), y, 0.5) for y, _ in body], [(r, 0.8 * r) for _, r in body],
                  "sleeve", skin, sides=6)
        for x, y, z, width in ((2.5, 55.4, 0.2, 1.4), (-2.5, 54.2, 0.8, 1.4), (1.4, 53.4, 2.4, 1.1), (-0.9, 56.2, -0.9, 1.2)):
            path = [(0.25 * x, 50.4, 0.5), (0.95 * x, 0.5 * (y + 50.4), 0.5 + 0.6 * z), (x, y, z)]
            fig.lock(path, width, 0.8 * width, skin, rect="sleeve", root=0.8, v=(0.1, 1.0), upto=0)


# ---- what is left of its order's gear ----

COWL = ((62.1, 2.5, 2.4, 2.4, 0.0), (62.9, 3.5, 3.2, 3.3, 0.0), (62.0, 4.6, 4.0, 4.3, -0.1), (60.4, 6.0, 4.6, 5.0, -0.2),
        (58.9, 7.8, 4.9, 5.4, -0.2), (57.6, 8.8, 5.2, 5.7, -0.2))
TATTERS = (0.0, 2.0, 0.5, 2.8, 0.9, 1.6, 0.2, 3.3, 1.2, 2.2, 0.0, 1.5, 0.6, 2.9, 1.0, 1.9)   # lengths of a torn hem


def _cowl_skin(fig: kit.Figure):
    def skin(p):
        if p[1] > 61.0:
            return fig.skin("chest", "neck", 0.55)
        side = "l" if p[0] > 0.0 else "r"
        return fig.skin("chest", f"clavicle_{side}", 1.0 - 0.6 * float(np.clip((abs(p[0]) - 3.5) / 4.0, 0.0, 1.0)))
    return skin


def _cowl(fig: kit.Figure) -> None:
    """A hood long since torn off its head: the folds that are left lie round the neck, the hem in tatters."""
    n = fig.pick(16, 12, 7)
    rows = []
    for i, (y, rs, rf, rb, z) in enumerate(COWL):
        points = []
        for k in range(n):
            az = 360.0 * k / n
            a = math.radians(az)
            wave = 0.22 * math.sin(3.0 * a + i) if 0 < i < len(COWL) - 1 else 0.0
            drop = TATTERS[(5 * k) % len(TATTERS)] * fig.pick(1.0, 0.8, 0.0) if i == len(COWL) - 1 else 0.0
            sag = (1.1 if math.cos(a) > 0.0 else 1.9) * abs(math.cos(a)) ** 3 * min(1.0, i / 3.0)
            points.append((rs * math.sin(a), y + wave - drop - sag, z + (rf if math.cos(a) > 0.0 else rb) * math.cos(a)))
        rows.append((i / (len(COWL) - 1), points))
    fig.grid(rows, "headgear", _cowl_skin(fig), outward=(0.0, 58.0, 0.0), back_rect="lining", closed=True)
    c, out = np.array([0.0, 58.2, 4.75]), _unit((0.0, 0.25, 1.0))  # the clasp: a bronze boss with a green stone
    fig.sweep([c - out * 0.1, c + out * 0.2, c + out * 0.34], [1.1, 1.1, 0.8], "bronze", "chest", sides=9,
              up=(0.0, 1.0, 0.0), smooth_angle=44.0, upto=1)
    with fig.no_outline():
        fig.gem(c + out * 0.4, 0.5, "glow", "chest", axis=out, length=0.6, sides=6, upto=0)


# The strips of the torn cape, her left one first: (x of its edges at the top, x of its edges at the end, height of
# the end, jags of the end).
STRIPS = ((7.8, 3.4, 11.6, 6.4, 17.5, (0.0, 3.4, 0.8, 4.4, 1.0)), (3.5, 0.2, 5.9, 2.2, 22.5, (1.0, 4.6, 0.0, 2.4, 3.6)),
          (0.3, -3.3, 1.5, -3.0, 30.5, (2.6, 0.0, 3.6, 0.6, 2.8)), (-3.2, -7.4, -3.4, -7.2, 42.0, (0.6, 3.2, 0.0, 2.6, 0.4)))


def _cape(fig: kit.Figure) -> None:
    """A cape torn into four strips, long on its left and hardly there on its right, so the ribs show."""
    skin = fig.chain_skin("chest", "cape", "cape2", "cape3")
    ys, zs = [-p[1] for p in CAPE], [p[2] for p in CAPE]
    ncol = fig.pick(5, 5, 3)
    for s, (x0, x1, e0, e1, low, jags) in enumerate(STRIPS):
        rows, nrow = [], fig.pick(5, 5, 3)
        for i in range(nrow):
            t = i / (nrow - 1)
            points = []
            for k in range(ncol):
                q = k / (ncol - 1)
                y = 58.6 + (low - 58.6) * t - (jags[k * 4 // (ncol - 1)] if i == nrow - 1 else 0.0)
                x = (x0 + (x1 - x0) * q) * (1.0 - t) + (e0 + (e1 - e0) * q) * t
                z = float(np.interp(-y, ys, zs)) + 0.03 * (x - 1.0) ** 2 * (1.0 - 0.5 * t)
                fold = 0.45 * t * math.sin(2.4 * x + 1.7 * s) + 0.35 * t * (s % 2)
                points.append((x, y, z - fold))
            rows.append(((58.6 - (58.6 + (low - 58.6) * t)) / 47.0, points))
        fig.grid(rows, "cloak", skin, outward=(0.0, 40.0, 0.0), back_rect="lining",
                 u=(0.5 - x0 / 16.0, 0.5 - x1 / 16.0))


# The shoulder plate's lames, neck to elbow: (from, to along the arm, inches off it).
LAMES = ((4.2, 9.0, 1.2), (8.0, 11.4, 1.75), (10.4, 13.8, 2.05))


def _shoulder_plate(fig: kit.Figure) -> None:
    """One rusty shoulder plate of three lames on its left arm, notched by old blows, and the strap that holds it."""
    part, n = "arm_l", fig.pick(13, 7, 5)
    for k, (lo, hi, out) in enumerate(LAMES):
        if fig.lod == 2 and k == 1:
            continue
        rows = []
        for v, x, off in ((0.0, lo, out - 0.7 if k == 0 else out - 0.2), (0.45, (lo + hi) / 2.0, out + 0.3),
                          (1.0, hi, out + 0.45)):
            across, deep, z = fig.radius(part, x)
            ring = []
            for i, a in enumerate(np.linspace(math.radians(-112.0), math.radians(112.0), n)):
                notch = 0.0 if v < 1.0 or fig.lod else (0.0, 0.5, 0.0, 0.0, 0.9, 0.1)[(i + 3 * k) % 6]
                ring.append((x + 0.5 * v * math.cos(a) - notch, kit.SHOULDER_Y + (across + off) * math.cos(a) +
                             (0.6 if k == 0 else 0.0) * (1.0 - v), z + (deep + off) * math.sin(a)))
            rows.append((v, ring))
        skin = ("upper_arm_l", "clavicle_l", min(1.0, 0.45 + 0.25 * k))
        fig.grid(rows, "extra_a", skin, outward=((lo + hi) / 2.0, kit.SHOULDER_Y - 1.0, 0.0), back_rect="rust_dark",
                 smooth_angle=44.0)
    strap = [(6.0, 60.2, 2.2), (4.2, 57.4, 4.2), (1.6, 54.2, 4.75), (-1.8, 51.2, 4.75), (-4.6, 49.0, 3.3),
             (-6.2, 48.2, 0.4), (-4.8, 49.6, -3.6), (-1.0, 53.0, -4.7), (3.0, 57.4, -4.6), (5.8, 60.0, -2.6)]
    fig.sweep(strap, (0.62, 0.16), "leather", "chest", sides=4, up=(1.0, 0.6, 1.0), cap_start=False, cap_end=False, upto=1)


def _belt(fig: kit.Figure) -> None:
    """The belt, slipped down on one hip, its end torn through and hanging; the rag on it, and a cracked grave bell."""
    n = fig.pick(13, 11, 7)
    path = []
    for az in np.linspace(-158.0, 196.0, n):
        a = math.radians(az)
        path.append((6.75 * math.sin(a), 41.0 - 1.1 * math.sin(a) + 0.4 * math.cos(a), 0.0 + 4.7 * math.cos(a)))
    fig.sweep(path, [(0.95, 0.3)] * n, "brim", "pelvis", sides=4, up=(-0.4, 0.0, -0.9), v=(0.0, 1.0),
              smooth_angle=60.0 if fig.lod == 0 else 44.0)
    _buckle(fig)
    end = [np.array(p) for p in ((3.6, 40.6, 4.3), (4.7, 38.6, 5.3), (5.0, 35.8, 5.5), (4.7, 33.4, 5.3))]
    fig.sweep(end, [(0.9, 0.26), (0.9, 0.24), (0.8, 0.22), (0.25, 0.14)], "leather", ("pelvis", "thigh_l", 0.6), sides=4,
              up=(0.3, 0.0, 1.0), upto=0)
    skin = fig.chain_skin("pelvis", "rag", "rag2")
    rows, ncol = [], fig.pick(7, 5, 3)
    for i, (y, z, wide) in enumerate(((41.0, 5.0, 2.2), (37.6, 5.5, 2.5), (34.0, 5.8, 2.6), (30.6, 6.0, 2.7),
                                      (27.0, 6.1, 2.8))):
        points = []
        for k in range(ncol):
            q = k / (ncol - 1)
            jag = (0.4, 3.6, 1.2, 4.8, 0.0, 2.8, 0.8)[k * 6 // (ncol - 1)] if i == 4 else 0.0
            fold = 0.3 * math.sin(9.0 * q + 0.5) * i / 4.0
            points.append((-0.3 + wide * (1.0 - 2.0 * q), y - jag, z + fold - 0.12 * wide * (2.0 * q - 1.0) ** 2))
        rows.append((i / 4.0, points))
    fig.grid(rows, "extra_b", skin, outward=(0.0, 34.0, 0.0), back_rect="lining")
    _bell(fig)


def _buckle(fig: kit.Figure) -> None:
    """A square bronze buckle, askew on the belt."""
    c = np.array([2.7, 40.95, 4.62])
    x, y = _unit((0.93, -0.12, -0.36)), _unit((0.12, 0.99, 0.0))
    square = [c + x * a * 1.2 + y * b * 1.35 for a, b in ((1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1), (0, -1), (1, -1),
                                                          (1, 0), (1, 1))]
    fig.sweep(square, 0.27, "bronze", "pelvis", sides=4, smooth_angle=44.0, cap_start=False, cap_end=False, upto=1)
    fig.sweep([c - x * 1.2 + (0, 0, 0.2), c + x * 1.5 + (0, 0, 0.2)], 0.17, "bronze", "pelvis", sides=4, upto=0)


def _bell(fig: kit.Figure) -> None:
    """A cracked hand bell of tarnished bronze on its right hip, a finger bone for a clapper."""
    skin = fig.chain_skin("pelvis", "bell")
    top, tip = np.array(BELL), np.array(BELL_TIP)
    d = _unit(tip - top)
    fig.sweep([top + (0.3, 1.0, -0.2), top + d * 1.6], 0.2, "leather", skin, sides=4, upto=0)
    shape = ((1.3, 0.0), (1.45, 0.5), (1.9, 0.95), (2.6, 1.25), (3.8, 1.45), (4.9, 1.85), (5.4, 2.3), (5.7, 2.2),
             (5.5, 0.0))
    fig.sweep([top + d * t for t, _ in shape], [r for _, r in shape], "foot", skin, sides=9, smooth_angle=44.9)
    fig.sweep([top + d * 5.2, top + d * 6.3], [0.24, 0.24], "bone", skin, sides=5, upto=0)
    fig.gem(top + d * 6.6, 0.5, "bone", skin, length=0.9, sides=6, upto=0)


def _wraps(fig: kit.Figure) -> None:
    """Rags of the grave cloth it was buried in: round its right wrist and its left shin, their ends loose."""
    def swell(s):
        return 0.2 + 0.22 * abs(math.sin(2.0 * math.pi * s)) + 0.1 * s
    fig.shell("arm_r", 24.4, 27.2, "hand", offset=swell, sides=9, upto=1)
    fig.shell("leg_l", 7.4, 12.2, "hand", offset=swell, sides=9, upto=1)
    for path, skin in ((((-25.4, 56.6, 0.4), (-25.6, 54.6, 0.7), (-25.2, 52.6, 0.4)), "forearm_r"),
                       (((5.6, 9.0, 0.6), (6.7, 7.6, 1.0), (6.9, 5.4, 0.7)), "shin_l")):
        fig.lock(path, 0.95, 0.25, skin, rect="linen", root=0.9, v=(0.5, 0.5), sides=4, upto=0)


def build(fig: kit.Figure) -> None:
    for step in (_spine, _ribcage, _girdle, _arms, _pelvis, _legs, _skull, _jaw, _eyes, _head_fire, _soul, _cowl, _cape,
                 _shoulder_plate, _belt, _wraps):
        step(fig)


# ---- paint ----

def _own(canvas: P.Canvas, name: str, mask, colour) -> None:
    """Something laid over a rect in its own colour, also where the rect is the team's cloth."""
    canvas.px(name)[...] = P.mix(canvas.px(name), colour, mask)
    canvas.masks(name)[..., 2] *= 1.0 - np.asarray(mask, np.float32)


def _crack(X, Y, points, width: float):
    """A crack: a pen line through points that thins out."""
    return P.stroke(X, Y, points, list(np.linspace(width, 0.02, len(points))))


def _paint_skull(canvas: P.Canvas) -> None:
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    ax = np.abs(X)
    # shadows as pen and brush would set them: along the temple, under the cheekbone
    hollow = P.edge(1.0 - np.hypot((ax - 4.7) / 1.8, (Y + 2.2) / 0.85), 0.0, 0.02)
    temple = P.stroke(ax, Y, [(4.3, 3.6), (4.75, 2.6), (4.6, 1.5), (4.95, 0.5)], [0.03, 0.26, 0.34, 0.05])
    img = P.mix(P.flat(u, BONE), BONE_SHADE, np.maximum(temple, hollow))
    img = P.mix(img, BONE_LIGHT, P.edge(1.0 - np.hypot((X + 1.7) / 1.25, (Y - 3.95 + 0.12 * (X + 1.7) ** 2) / 0.5), 0.0, 0.02))
    glow = np.zeros_like(u)
    for side in (-1.0, 1.0):
        d = _socket_distance(X, Y, side) + 0.02 * np.sin(5.0 * X + 3.0 * Y)
        img = P.mix(img, BONE_SHADE, P.edge(1.24 - d, 0.0, 0.012) * P.edge(Y, -0.2, 0.05))  # under the brow
        img = P.mix(img, BONE_LINE, P.edge(1.06 - d, 0.0, 0.012))
        img = P.mix(img, SOCKET, P.edge(1.0 - d, 0.0, 0.012))
        lit = P.edge(0.98 - d, 0.0, 0.012) * P.edge(-0.55 - 0.12 * ax - Y, 0.0, 0.02)       # the fire on its floor
        img = P.mix(img, (36, 78, 56), lit)
        glow = np.maximum(glow, 0.4 * lit)
    img = P.mix(img, BONE_LINE, _nose(X, Y, 1.2))
    img = P.mix(img, SOCKET, _nose(X, Y, 1.0))
    img = _paint_teeth(img, X, Y)
    img, hole = _skull_cracks(img, X, Y)
    canvas.put("face", img, spec=0.03, body=True)
    canvas.set_glow("face", np.maximum(glow, hole))


# Its teeth from the right to the left: (middle, half-width, how much of it is left), above and below.
UPPER_TEETH = ((-2.72, 0.27, 0.8), (-2.05, 0.34, 1.0), (-1.32, 0.33, 0.95), (-0.52, 0.42, 1.0), (0.4, 0.42, 1.0),
               (1.2, 0.33, 0.42), (1.93, 0.34, 1.0), (2.62, 0.28, 0.85))
LOWER_TEETH = ((-2.45, 0.34, 0.8), (-1.68, 0.36, 1.0), (-0.88, 0.36, 0.85), (-0.1, 0.35, 1.0), (1.45, 0.36, 0.9),
               (2.25, 0.36, 1.0))


def _paint_teeth(img, X, Y):
    """Two rows of teeth like piano keys, a chipped one above, a gap below; the dark of the mouth between them."""
    white, shade_ = (252, 247, 228), (206, 190, 176)
    split = (P.FACE_TOP - P.FACE_EYES) - LOWER_TEETH_V * P.FACE_HEIGHT
    gum = -2.3 - 0.05 * np.cos(X * 8.0) + 0.018 * X * X
    img = P.mix(img, SOCKET, P.edge(gum - Y, 0.0, 0.02) * (np.abs(X) < 3.1))
    img = P.mix(img, SOCKET, P.edge(split - Y, 0.0, 0.004))
    low = split - 0.68
    for table, root, tip in ((UPPER_TEETH, -2.36, split + 0.02), (LOWER_TEETH, low, split)):
        way = 1.0 if tip < root else -1.0
        for x0, half, left in table:
            end = root + (tip - root) * left
            x, along = np.abs(X - x0) / half, (root - Y) * way            # inches from the root
            shape = np.minimum(1.0 - (x ** 4 + np.clip(along / abs(end - root) - 0.35, 0.0, 1.0) ** 4 * 4.0), along * 6.0)
            img = P.mix(img, white, P.edge(shape, 0.0, 0.05))
            img = P.mix(img, shade_, P.edge(shape, 0.0, 0.05) * P.edge((X - x0) / half, 0.5, 0.05))
    return img


def _nose(X, Y, size: float):
    """The nose: a heart upside down."""
    x, y = np.abs(X) / size, (Y + 1.28) / size
    lobe = np.hypot((x - 0.24) / 0.3, (y + 0.24) / 0.32) - 1.0
    top = np.maximum(x - 0.42 * np.clip(0.62 - y, 0.0, 1.0) / 0.86 - 0.02, -0.26 - y)
    return P.edge(-np.minimum(lobe * 0.3, top), 0.0, 0.02)


def _skull_cracks(img, X, Y):
    """The hole the fire comes out of, high on its left, the cracks that run from it, and a scratch over the other eye.
    Returns the picture and what of it glows."""
    x, y = X - 2.75, Y - 4.75
    turn = np.arctan2(y, x)
    ragged = np.hypot(x / 1.75, y / 1.05) + 0.13 * np.sin(7.0 * turn) + 0.07 * np.sin(12.0 * turn + 1.0)
    img = P.mix(img, BONE_LINE, P.edge(1.13 - ragged, 0.0, 0.02))
    hole = P.edge(1.0 - ragged, 0.0, 0.02)
    img = P.mix(P.mix(img, GLOW_DEEP, hole), (18, 66, 48), P.edge(0.8 - ragged, 0.0, 0.02))
    lines = [([(2.4, 3.9), (2.8, 3.3), (2.4, 2.9), (2.75, 2.4), (2.6, 1.95)], 0.17), ([(2.4, 2.9), (1.7, 2.6), (1.4, 2.1)], 0.1),
             ([(4.2, 4.2), (4.9, 3.7), (4.9, 3.0), (5.6, 2.5)], 0.13), ([(1.1, 4.6), (0.2, 4.4), (-0.4, 3.8)], 0.11),
             ([(-3.4, 3.3), (-3.0, 2.5), (-3.2, 1.9)], 0.11), ([(3.6, -1.35), (4.1, -1.7), (4.0, -2.1)], 0.08)]
    for points, width in lines:
        img = P.mix(img, BONE_LINE, _crack(X, Y, points, width))
    return img, hole


def _paint_bones(canvas: P.Canvas, rng) -> None:
    """Long bones ('arm', 'leg') and the flat ones ('torso'): u = 0.5 in front, v along the bone."""
    for name in ("arm", "leg", "torso"):
        u, v = canvas.uv(name)
        img = P.mix(P.flat(u, BONE), BONE_SHADE, P.edge(np.abs(u - 0.5), 0.36 + 0.02 * np.sin(v * 16.0), 0.006))
        if name != "torso":
            for end in (0.125, 0.875):  # where the knob meets the shaft
                bend = end + 0.018 * np.cos(4.0 * math.pi * u)
                img = P.mix(img, BONE_SHADE, P.line(v, bend, 0.014, 0.004))
            img = P.mix(img, BONE_LINE, P.line(u, 0.5, 0.012) * P.band(v, 0.93, 1.0))
        for _ in range(7 if name != "torso" else 0):
            cu, cv, long = rng.uniform(0.2, 0.8), rng.uniform(0.2, 0.7), rng.uniform(0.05, 0.12)
            turns = [(cu, cv), (cu + 0.05, cv + 0.3 * long), (cu - 0.01, cv + 0.55 * long), (cu + 0.04, cv + long)]
            for width, a, b in zip((0.022, 0.016, 0.01), turns, turns[1:]):
                img = P.mix(img, BONE_LINE, P.segment(u, v, a, b, width, canvas.aspect(name)))
        canvas.put(name, img, body=True)


def _paint_fire(canvas: P.Canvas) -> None:
    """Soul fire as an animator paints it: flat bands from a white heart to a deep green edge. A tongue's outline lies at
    u = 0.25 and 0.75, its root at the top."""
    u, v = canvas.uv("sleeve")
    inside = np.abs(np.abs(u - 0.5) - 0.25) * 4.0             # 0 on the outline, 1 on the middle line of either side
    lick = 0.05 * np.sin(v * 21.0 + 3.0 * u)
    heat = 1.0 * inside - 1.15 * v + 0.2 + lick
    img = P.flat(u, GLOW_DEEP)
    img = P.mix(img, (84, 188, 78), P.edge(heat, -0.40, 0.01))
    img = P.mix(img, GLOW, P.edge(heat, 0.02, 0.01))
    img = P.mix(img, (190, 244, 124), P.edge(heat, 0.42, 0.01))
    img = P.mix(img, GLOW_CORE, P.edge(heat, 0.78, 0.01))
    canvas.put("sleeve", img, illum=1.0)


def _bell_mark(x, y, r: float):
    """The order's sign: a bell with a clapper under a ring. x, y in the same unit as its half-height r, y down."""
    x, y = np.abs(x) / r, y / r
    flare = 0.46 + 0.10 * np.clip(y + 0.3, 0.0, 1.0) + 0.30 * np.clip((y - 0.1) / 0.45, 0.0, 1.0) ** 2
    dome = np.where(y < -0.3, np.hypot(x, y + 0.3) - 0.46, x - flare)
    body = P.edge(-dome, 0.0, 0.02) * P.band(y, -0.8, 0.62) * (1.0 - P.line(y, 0.34, 0.035, 0.02))
    loop = P.line(np.hypot(x, y + 0.84), 0.13, 0.05, 0.02) * (y < -0.7)
    clapper = P.edge(0.2 - np.hypot(x, y - 0.7), 0.0, 0.02) * (y > 0.68)
    return np.maximum(np.maximum(body, loop), clapper)


FIELD, FIELD_SHADE = (205, 205, 205), (158, 158, 158)  # cloth that takes the owner's colour, and its folds


def _paint_cloth(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("headgear")  # the cowl: folds run round it, a darned seam, a worn pale hem
    img = P.flat(u, CLOTH)
    for at, reach, phase in ((0.3, 0.05, 0.3), (0.48, 0.07, 2.0), (0.68, 0.06, 4.1)):
        fold = at + 0.035 * np.sin(6.0 * math.pi * u + phase)
        swell = reach * (0.5 + 0.5 * np.sin(4.0 * math.pi * u + phase)) * 0.8 + 0.008
        img = P.mix(img, CLOTH_DARK, P.edge(swell - np.abs(v - fold), 0.0, 0.004))
    img = P.mix(img, CLOTH_LIGHT, P.line(v, 0.86 + 0.01 * np.sin(20.0 * u), 0.01, 0.004) * P.line((u * 40.0) % 1.0, 0.5, 0.3, 0.08))
    canvas.put("headgear", img)
    u, v = canvas.uv("cloak")  # the cape: a field in its owner's colour with the order's sign between two lines
    img = P.mix(P.flat(u, CLOTH), CLOTH_DARK, P.folds(rng, u, v, 9, depth=0.95))
    band = P.band(v, 0.63, 0.8)
    cloth = P.mix(P.flat(u, FIELD), FIELD_SHADE, P.folds(rng, u, v, 11, depth=0.95))
    canvas.put("cloak", P.mix(img, cloth, band))
    canvas.set_team("cloak", band)
    for at in (0.63, 0.8):
        _own(canvas, "cloak", P.line(v, at, 0.007, 0.002), BRONZE_DARK)
    for at in (0.605, 0.825):
        _own(canvas, "cloak", P.line(v, at, 0.004, 0.002) * P.line((u * 30.0) % 1.0, 0.5, 0.32, 0.06), BRONZE)
    sign = _bell_mark((u - 0.5) * 16.0 + 1.6, (v - 0.36) * 47.0, 5.2)
    canvas.px("cloak")[...] = P.mix(canvas.px("cloak"), FIELD, sign)
    canvas.set_team("cloak", sign)
    u, v = canvas.uv("extra_b")  # the rag: all in its owner's colour, the sign half worn off
    img = P.mix(P.flat(u, FIELD), FIELD_SHADE, P.folds(rng, u, v, 6, depth=0.95))
    canvas.put("extra_b", img)
    canvas.set_team("extra_b", np.ones_like(u))
    _own(canvas, "extra_b", P.line(np.abs(u - 0.5), 0.42, 0.018, 0.006), CLOTH_DARK)
    worn = 1.0 - P.line(v, 0.47 + 0.05 * np.sin(u * 9.0), 0.012, 0.003) - P.line(u - 0.3 * v, 0.42, 0.02, 0.006)
    _own(canvas, "extra_b", _bell_mark((u - 0.5) * 5.4, (v - 0.38) * 17.0, 2.5) * np.clip(worn, 0.0, 1.0), CLOTH_DARK)
    _own(canvas, "extra_b", P.line(v, 0.72, 0.012, 0.004), CLOTH_DARK)


def _paint_metal(canvas: P.Canvas) -> None:
    u, v = canvas.uv("extra_a")  # a lame of the shoulder plate: rust that has eaten the steel, a rim, rivets, scratches
    eaten = 0.42 + 0.10 * np.sin(u * 23.0) + 0.07 * np.sin(u * 41.0 + 1.3) + 0.04 * np.sin(u * 77.0)
    img = P.mix(P.flat(u, RUST), STEEL, P.edge(eaten - v, 0.0, 0.008))
    img = P.mix(img, STEEL_LIGHT, P.line(v, 0.05, 0.03, 0.006))
    for x0, y0, x1, y1 in ((0.2, 0.3, 0.27, 0.7), (0.24, 0.26, 0.3, 0.55), (0.66, 0.24, 0.72, 0.6)):  # old blows
        img = P.mix(img, RUST_DARK, P.segment(u, v, (x0, y0), (x1, y1), 0.012))
    for cu, cv, r in ((0.42, 0.62, 0.03), (0.52, 0.7, 0.018), (0.85, 0.66, 0.028), (0.1, 0.68, 0.02)):  # pits
        img = P.mix(img, RUST_DARK, P.disc(u, v, cu, cv, r, 2.0 * r))
    img = P.mix(img, RUST_DARK, P.edge(v, 0.84, 0.006))
    img = P.mix(img, (206, 136, 84), P.line(v, 0.93, 0.045, 0.008))
    rivet = np.hypot((((u * 9.0) % 1.0) - 0.5) / 0.2, (v - 0.17) / 0.06)
    img = P.mix(P.mix(img, RUST_DARK, P.edge(1.35 - rivet, 0.0, 0.1)), (214, 178, 138), P.edge(0.8 - rivet, 0.0, 0.1))
    canvas.put("extra_a", img, spec=0.12)
    u, v = canvas.uv("foot")  # the bell: bronze with verdigris in the lines, two rings and a crack
    img = P.mix(P.flat(u, BRONZE), BRONZE_DARK, P.edge(np.abs(u - 0.5), 0.33, 0.006))
    for at in (0.36, 0.74):
        img = P.mix(P.mix(img, BRONZE_DARK, P.line(v, at, 0.03, 0.006)), VERDIGRIS, P.line(v, at + 0.045, 0.014, 0.006))
    img = P.mix(img, SOCKET, P.line(u, 0.56 + 0.02 * np.sign(np.sin(v * 50.0)), 0.016 * np.clip((v - 0.4) * 3.0, 0.0, 1.0), 0.004))
    canvas.put("foot", P.mix(img, SOCKET, P.edge(v, 0.955, 0.004)), spec=0.35)
    u, v = canvas.uv("brim")  # the belt: cracked leather, stitched along both edges
    x = np.abs((u * 2.0) % 1.0 - 0.5)
    img = P.mix(P.flat(u, LEATHER), LEATHER_DARK, P.edge(x, 0.42, 0.01))
    img = P.mix(img, (150, 118, 90), P.line(x, 0.33, 0.03, 0.01) * P.line((v * 60.0) % 1.0, 0.5, 0.28, 0.06))
    canvas.put("brim", P.mix(img, LEATHER_DARK, P.line((v * 15.0) % 1.0, 0.5, 0.05, 0.02) * (x < 0.14)))


def _paint_wraps(canvas: P.Canvas) -> None:
    """Strips of linen wound round a bone: each turn lies over the last one and throws a line of shadow."""
    u, v = canvas.uv("hand")
    turn = (v * 4.0 + 0.8 * u + 0.05 * np.sin(12.0 * u)) % 1.0
    img = P.mix(P.flat(u, LINEN), LINEN_LIGHT, P.edge(turn, 0.6, 0.03))
    img = P.mix(img, LINEN_DARK, np.maximum(P.line(turn, 0.06, 0.09, 0.03), P.line((turn - 0.35 - 0.6 * u) % 1.0, 0.5, 0.03, 0.02)))
    canvas.put("hand", img)


def paint(canvas: P.Canvas, rng) -> None:
    _paint_skull(canvas)
    _paint_bones(canvas, rng)
    _paint_fire(canvas)
    _paint_cloth(canvas, rng)
    _paint_metal(canvas)
    _paint_wraps(canvas)
