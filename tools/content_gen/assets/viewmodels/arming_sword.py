"""Arming Sword, the knight's: a broad etched blade that grows out of a lantern. The lantern is the guard's heart, a
gothic window with a living flame, between two winged arms of white steel and blue enamel; a tassel hangs from one."""

import math

import numpy as np

from .. import models as M, quat as Q
from ..mesh import spline
from . import kit as K, motion as V, paint as X

NAME = "v_arming_sword"
CAST_INTERVAL = 0.55       # seconds between casts (content/defs/items.gdf)
ALT_INTERVAL = 1.1         # seconds between alt casts
RECHARGE_SECONDS = None    # the item has no charges: no recharge clip
IDLE_SECONDS = 4.0
WORLD_AXES = (K.WAND_AXES[0], (0.0, -1.0, 0.0))     # the edge down, the flat to the side
WORLD_SCALE = 1.15

# Distances along the grip axis from the grip point G (inches).
GUARD_AT = 3.6              # the middle of the cross
BLADE_AT = 4.9              # the blade leaves the lantern's roof
BLADE_LENGTH = 21.5
QUILLON = 4.3               # half the width of the guard

_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))
_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)
DOWN = np.array([0.0, -1.0, 0.0])
_EYELET = _G + _D * (GUARD_AT + 0.55) - _SIDE * (QUILLON - 0.75)      # the tassel's ring in the left arm
_FLAME = _G + _D * (GUARD_AT - 0.55) + _UP * 0.42
JOINTS = [("flame", "staff", tuple(_FLAME)), ("tassel", "staff", tuple(_EYELET)),
          ("tassel_end", "tassel", tuple(_EYELET + DOWN * 1.1))]

RECTS = {
    "blade": (384, 64, 128, 448),   # the blade from above, point at the top
    "guard": (0, 512, 256, 128),    # the cross from above
    "window": (0, 640, 128, 128),   # the lantern's front
    "flame": (128, 640, 64, 128),   # the flame, its tip at the top
    "tassel": (192, 640, 64, 128),  # threads, the knot at the top
    "hearth": (0, 768, 64, 64),     # what glows behind the flame
}

STEEL = X.Tone((188, 198, 222), dark=(126, 136, 178), light=(248, 250, 255), pen=(40, 44, 84))
BLUE = X.Tone((46, 82, 178), dark=(30, 48, 124), light=(108, 152, 236), pen=(14, 18, 56))
GOLD = X.Tone((234, 184, 84), dark=(176, 112, 48), light=(255, 238, 166), pen=(84, 46, 24))
AMBER, HOT = (255, 158, 40), (255, 242, 178)

PALETTE = {
    "wrap": BLUE, "metal": STEEL, "trim": GOLD, "crystal": X.Gem((206, 88, 14), AMBER, HOT),
    "sleeve": X.Tone((58, 72, 118)), "glove": X.Tone((150, 104, 70)), "glove_trim": X.Tone((48, 80, 164)),
    "glove_metal": STEEL, "glove_gem": X.Gem((206, 88, 14), AMBER, HOT), "stitch": (244, 214, 150),
    "ink": (28, 22, 48), "ink_glow": (86, 96, 170),
}


def _blade_outline() -> np.ndarray:
    """The blade from its root (y = 0) to the point: two lugs, a waist, a slow swell and a long point."""
    n = BLADE_LENGTH
    root = [(0.72, -0.4), (0.74, 0.9)]
    lug = [(0.80, 1.0), (1.72, 1.55), (1.06, 2.5)]
    edge = spline([(1.06, 2.5), (0.98, 4.5), (1.02, 8.0), (1.12, 12.0), (1.08, 0.74 * n), (0.72, 0.89 * n),
                   (0.0, n)], 2)
    return np.array(K.mirrored(root + lug + [tuple(p) for p in edge[1:]]))


def _cross_outline() -> np.ndarray:
    """The guard's cross: arms that dip, then sweep up to a flame-shaped end, a cusp on the lower side."""
    lower = spline([(0.0, -1.15), (0.9, -0.85), (1.9, -0.42), (2.75, -0.28)], 3)
    cusp = [(2.75, -0.28), (3.02, -0.86), (3.30, -0.20)]
    tip = spline([(3.30, -0.20), (3.95, 0.35), (QUILLON, 1.25), (4.12, 2.35)], 3)
    upper = spline([(4.12, 2.35), (3.72, 1.45), (3.10, 0.85), (2.2, 0.55), (1.35, 0.72), (1.0, 1.05), (0.0, 1.3)], 3)
    return np.array(K.mirrored([tuple(p) for p in (*lower, *cusp[1:], *tip[1:], *upper[1:])]))


def _arch(wide: float, low: float, shoulder: float, top: float) -> list:
    """A gothic window: straight sides from `low` to `shoulder`, two arcs that meet in a point at `top`."""
    rise = top - shoulder
    arcs = spline([(wide, shoulder), (0.90 * wide, shoulder + 0.36 * rise), (0.60 * wide, shoulder + 0.68 * rise),
                   (0.0, top)], 4)
    return K.mirrored([(wide, low)] + [tuple(p) for p in arcs])


def _blade(s) -> None:
    s.plate(_blade_outline(), 0.42, "blade", s.at(BLADE_AT), s.rig.side, s.rig.d, bevel=0.30)


def _guard(s) -> None:
    """The cross, golden ridges along its arms, the lantern on both faces of it, its roof under the blade."""
    side, d = s.rig.side, s.rig.d
    s.plate(_cross_outline(), 0.46, "guard", s.at(GUARD_AT), side, d, bevel=0.14, edge="metal")
    for face in (1.0, -1.0):
        up = s.rig.up * face
        s.plate(_arch(1.12, -1.35, 0.3, 2.35), 0.34, "window", s.at(GUARD_AT) + up * 0.36, side, d, bevel=0.10,
                edge="trim", hole=_arch(0.70, -0.90, 0.20, 1.50))
        s.plate(_arch(0.80, -1.00, 0.25, 1.62), 0.12, "hearth", s.at(GUARD_AT) + up * 0.26, side, d, bevel=0.03)
        s.lathe([(0.0, 0.34), (0.14, 0.32), (0.20, 0.18)], "trim", base=s.at(GUARD_AT - 1.14) + up * 0.45, axis=up,
                sides=14, upto=1)
    for sgn in (1.0, -1.0):
        ridge = [s.at(GUARD_AT + y) + side * (sgn * x) + s.rig.up * 0.26 for x, y in
                 ((1.05, 0.05), (2.0, 0.06), (2.9, 0.30), (3.6, 0.86), (3.98, 1.75))]
        s.sweep(ridge, [0.15, 0.13, 0.13, 0.11, 0.0], "trim", "staff", sides=6, up=s.rig.up)
    s.lathe([(2.45, 0.60), (2.55, 0.80), (2.72, 0.84), (2.9, 0.62)], "trim", sides=22)


def _flame(s) -> None:
    """The light in the lantern: a tongue of fire that leans on its joint, a lick on either side."""
    side, d, up = s.rig.side, s.rig.d, s.rig.up
    with s.no_outline():
        for x, low, high, wide in ((0.0, -0.15, 1.72, 0.40), (0.24, -0.05, 1.10, 0.24), (-0.26, -0.05, 0.92, 0.22)):
            root = _FLAME + up * (0.06 - 0.04 * abs(x))
            path = [root + d * (low + (high - low) * t) + side * (x + 0.10 * math.sin(4.0 * t + 3.0 * x))
                    for t in (0.0, 0.3, 0.65, 1.0)]
            s.blade(path, [0.4 * wide, wide, 0.6 * wide, 0.0], 0.16, "flame", "flame", face=up, v=(1.0, 0.0))


def _hilt(s) -> None:
    """The grip bound in blue, a golden ring in its middle, and the pommel: a wheel with a sun of amber in it."""
    s.wrap(-2.9, 2.5, 0.60)
    s.lathe([(-3.2, 0.40), (-3.1, 0.62), (-2.95, 0.70), (-2.75, 0.60)], "trim", sides=20)
    centre = s.at(-4.05)
    s.lathe([(-0.42, 0.55), (-0.34, 0.86), (-0.16, 1.08), (0.16, 1.08), (0.34, 0.86), (0.42, 0.55)], "metal",
            base=centre, axis=s.rig.up, sides=24, caps=("cap_metal", "cap_metal"))
    s.torus(centre, s.rig.up, 1.08, (0.09, 0.15), "trim", steps=28)
    for face in (1.0, -1.0):
        s.lathe([(0.40, 0.56), (0.50, 0.52), (0.52, 0.42)], "trim", base=centre, axis=s.rig.up * face, sides=18, upto=1)
        s.cut(centre + s.rig.up * (0.46 * face), s.rig.up, 0.42, 0.62, "crystal", sides=8, upto=1)
    s.lathe([(-5.75, 0.0), (-5.5, 0.22), (-5.3, 0.26), (-5.05, 0.40)], "trim", sides=14)


def _tassel(s) -> None:
    """A cord on a ring in the left arm, a golden bell, blue threads."""
    s.torus(_EYELET + DOWN * 0.14, s.rig.d, 0.20, 0.05, "trim", "tassel", steps=16, sides=5, upto=1)
    s.sweep([_EYELET + DOWN * 0.3, _EYELET + DOWN * 0.7, _EYELET + DOWN * 1.15], 0.06, "trim", "tassel", sides=5)
    top = _EYELET + DOWN * 1.1
    s.lathe([(0.0, 0.08), (0.08, 0.20), (0.20, 0.17), (0.28, 0.26), (0.46, 0.27)], "trim", "tassel_end", base=top,
            axis=DOWN, sides=12)
    s.lathe([(0.40, 0.23), (0.9, 0.30), (1.6, 0.36), (2.15, 0.30), (2.1, 0.0)], "tassel", "tassel_end", base=top,
            axis=DOWN, sides=12, v=(0.0, 0.98))


def build(s):
    """The sword in the hand; returns the point's offset from the grip."""
    _hilt(s)
    _guard(s)
    _flame(s)
    _tassel(s)
    _blade(s)
    return s.rig.d * (BLADE_AT + BLADE_LENGTH)


# ---- paint ----

def _on(atlas, name: str, outline):
    """The places of a plate's texels in inches and how deep they lie inside its outline."""
    u, v = K.uv(atlas, name)
    lo, hi = outline.min(axis=0), outline.max(axis=0)
    x, y = lo[0] + u * (hi[0] - lo[0]), hi[1] - v * (hi[1] - lo[1])
    return x, y, X.depth(x, y, outline)


def paint(atlas, rng) -> None:
    """The etched blade, the enamelled cross, the window, fire and threads."""
    _paint_blade(atlas, rng)
    _paint_guard(atlas)
    x, y, depth = _on(atlas, "window", np.array(_arch(1.12, -1.35, 0.3, 2.35)))
    img = X.mix(X.flat(x, GOLD.base), GOLD.dark, X.edge(x, 0.0, 0.01))
    img = X.mix(img, GOLD.light, X.edge(-np.abs(depth - 0.13), -0.045, 0.01) * (x < 0.2))
    atlas.put("window", X.mix(img, GOLD.pen, X.edge(-np.abs(depth - 0.28), -0.02, 0.008)), spec=0.6, detail=0.5)
    u, v = K.uv(atlas, "hearth")
    near = np.hypot((u - 0.5) * 1.1, (v - 0.66) * 0.9)
    img = X.mix(X.mix(X.flat(u, (92, 26, 22)), (168, 58, 20), near < 0.42), (226, 104, 26), near < 0.27)
    atlas.put("hearth", img, illum=0.9, detail=0.5)
    u, v = K.uv(atlas, "flame")
    heat = v - 0.9 * np.abs(u - 0.5) * 2.0 + 0.05 * np.sin(v * 20.0)
    img = X.mix(X.mix(X.flat(u, (246, 96, 20)), AMBER, X.edge(heat, -0.15, 0.01)), HOT, X.edge(heat, 0.25, 0.01))
    atlas.put("flame", img, illum=1.0, detail=0.5)
    u, v = K.uv(atlas, "tassel")
    thread = (u * 11.0 + 0.3 * np.sin(v * 7.0)) % 1.0
    img = X.mix(X.mix(X.flat(u, BLUE.base), BLUE.dark, thread > 0.6), BLUE.light, (thread > 0.12) & (thread < 0.24))
    atlas.put("tassel", X.mix(img, BLUE.pen, X.edge(0.06 - thread, 0.0, 0.02)), detail=0.5)


def _paint_blade(atlas, rng) -> None:
    """White steel, one half in shadow, hard glints across it; up the middle a blue band with golden letters that
    begins in the lantern's glow."""
    x, y, depth = _on(atlas, "blade", _blade_outline())
    img = X.mix(X.flat(x, STEEL.base), STEEL.dark, X.edge(x, 0.0, 0.01))
    slash = (y + 1.1 * x) % 7.3
    img = X.mix(img, STEEL.light, (X.band(slash, 1.0, 2.6) + X.band(slash, 3.0, 3.3)) * (x < 0.0))
    img = X.mix(img, STEEL.base, X.band(slash, 1.0, 2.2) * (x >= 0.0))
    img = X.mix(img, STEEL.pen, X.edge(-np.abs(depth - 0.34), -0.03, 0.01))
    img = X.mix(img, STEEL.light, X.edge(0.31 - depth, 0.0, 0.01) * (x < 0.0))
    img = X.mix(img, (222, 230, 248), X.edge(0.31 - depth, 0.0, 0.01) * (x >= 0.0))
    top = 0.70 * BLADE_LENGTH
    half = 0.36 * np.sqrt(np.clip((top - y) / 1.8, 0.0, 1.0)) * (y > 0.2)
    band = X.edge(half - np.abs(x), 0.0, 0.01)
    img = X.mix(img, STEEL.pen, X.edge(half + 0.05 * (half > 0.0) - np.abs(x), 0.0, 0.01))
    img = X.mix(X.mix(img, BLUE.base, band), BLUE.dark, band * (x > 0.12))
    letters = X.runes(rng, 0.5 + x / 0.78, 1.0 - (y - 1.4) / (top - 2.6), 11, width=0.10, size=(0.50, 0.58)) * band
    reach = 0.30 * np.clip(1.0 - y / 7.0, 0.0, 1.0) ** 0.7 + 0.05 * np.sin(y * 9.0) * (y < 6.0)
    ray = X.edge(reach - np.abs(x), 0.0, 0.02) * band
    img = X.mix(X.mix(img, GOLD.base, letters), GOLD.light, letters * (x < 0.0))
    img = X.mix(X.mix(img, AMBER, ray), HOT, X.edge(ray - np.abs(x) / 0.12 - y / 7.0, 0.0, 0.03))
    atlas.put("blade", X.mix(img, (150, 62, 20), letters * ray), spec=0.5, detail=0.5)
    masks = atlas.masks("blade")
    masks[..., 0] = 0.5 * (1.0 - band)
    masks[..., 1] = ray


def _paint_guard(atlas) -> None:
    """White steel round a field of blue enamel with golden scrolls."""
    x, y, depth = _on(atlas, "guard", _cross_outline())
    img = X.mix(X.flat(x, STEEL.base), STEEL.light, X.edge(-np.abs(depth - 0.09), -0.03, 0.01))
    field = X.edge(depth, 0.24, 0.01)
    img = X.mix(X.mix(img, STEEL.pen, X.edge(depth, 0.20, 0.01)), BLUE.base, field)
    img = X.mix(img, BLUE.light, field * X.band((np.abs(x) + 0.8 * y) % 1.9, 0.2, 0.55))
    atlas.put("guard", img, spec=0.5, detail=0.5)


# ---- clips ----

# A key of the arm: (time, where the grip shows (u, v, depth), the way of the blade, the way of its right edge, the
# shoulders (yaw left, roll clockwise, pitch down), their step). The arm passes the keys without a stop.
READY = ((0.74, -1.02, 15.0), (0.02, 0.46, 0.89), (-1.0, 0.06, 0.1), (0.0, 0.0, 0.0), (0.0, 0.0, 0.0))


def _sway(t: float) -> K.Pose:
    """The weight of the sword in a calm hand; its first frame lies under every clip."""
    wrist = K.pose({"hand_r": Q.chain(Q.rx(0.9 * K.wave(t, IDLE_SECONDS, 0.3)),
                                      Q.rz(0.7 * K.wave(t, IDLE_SECONDS / 2.0)))})
    return K.add(K.breathe(t, IDLE_SECONDS, lift=0.10, pitch=0.5, yaw=0.3), wrist)


def _through(rig, keys, t: float, sway: float = 0.0) -> K.Pose:
    """The arm on its way through the keys."""
    row = V.flow([(time, np.concatenate(what)) for time, *what in keys], t)
    yaw, roll, pitch = row[9:12]
    body = K.pose({"root": Q.chain(Q.ry(yaw), Q.rz(roll), Q.rx(pitch))}, {"root": row[12:]})
    return K.add(K.held(rig, K.spot(*row[:3]), row[3:6], row[6:9], body), _sway(sway))


def _idle_arm(rig, t, _dur) -> K.Pose:
    """A high guard at the right: a slow breath, the point sinks and rises with the weight."""
    return _through(rig, [(0.0, *READY)], 0.0, t)


def _draw_arm(rig, t, dur) -> K.Pose:
    """Out of the scabbard at the hip: the hilt comes first, the blade follows in an arc and swings past the guard."""
    return _through(rig, [
        (0.0, (0.80, -1.50, 12.0), (-0.40, -0.35, 0.80), (0.2, 0.9, 0.4), (-2.0, -8.0, 8.0), (0.0, 0.0, -1.0)),
        (0.10, (0.62, -1.02, 13.4), (0.55, -0.05, 0.82), (-0.2, 1.0, 0.2), (0.0, -4.0, 3.0), (0.0, 0.0, 0.0)),
        (0.22, (0.60, -0.90, 14.5), (0.62, 0.52, 0.58), (-0.7, 0.8, 0.0), (1.0, 1.0, -0.5), (0.2, 0.1, 0.3)),
        (0.33, (0.72, -0.92, 15.0), (-0.16, 0.62, 0.76), (-1.0, -0.2, 0.1), (0.0, 2.0, -1.5), (0.0, 0.2, 0.2)),
        (0.42, (0.745, -1.05, 15.0), (0.05, 0.43, 0.90), (-1.0, 0.10, 0.1), (0.0, -0.5, 0.4), (0.0, -0.1, 0.0)),
        (dur, *READY)], t)


def _slash_arm(rig, t, dur) -> K.Pose:
    """The cut: back over the shoulder, down through the middle to the lower left, the weight carries it on; it swings
    under and comes up the right side into the guard."""
    return _through(rig, [
        (0.0, *READY),
        (0.055, (0.66, -0.66, 13.4), (-0.42, 0.88, 0.22), (-0.9, -0.5, 0.2), (-3.0, -3.0, -1.5), (-0.5, 0.4, -0.6)),
        (0.1, (0.42, -0.60, 15.5), (0.34, 0.50, 0.80), (-0.8, 0.6, 0.0), (1.0, 1.0, 0.0), (0.2, 0.1, 0.6)),
        (0.133, (0.12, -0.78, 15.5), (0.86, 0.06, 0.50), (-0.1, 1.0, 0.0), (3.0, 3.0, 0.5), (0.6, -0.1, 0.9)),
        (0.17, (0.06, -0.82, 15.2), (0.90, -0.20, 0.38), (0.25, 0.95, 0.0), (3.5, 4.0, 0.5), (0.7, -0.1, 0.8)),
        (0.23, (0.14, -0.96, 14.8), (0.80, -0.22, 0.55), (0.2, 0.95, 0.1), (3.0, 2.0, 1.0), (0.5, -0.2, 0.5)),
        (0.31, (0.50, -1.08, 14.4), (0.42, 0.14, 0.90), (-0.5, 0.9, 0.1), (0.5, 0.0, 1.0), (0.1, -0.2, 0.2)),
        (0.41, (0.78, -1.06, 14.4), (-0.10, 0.52, 0.85), (-1.0, 0.0, 0.1), (-1.0, -1.5, -0.8), (-0.2, 0.1, 0.0)),
        (dur, *READY)], t)


def _chop_arm(rig, t, dur) -> K.Pose:
    """The overhead blow: heaved up over the head, it falls through the middle, bites and shudders, is wrenched free
    with a twist and rolls once round the wrist into the guard."""
    fallen = ((0.42, -0.98, 15.6), (0.14, 0.14, 0.98), (-0.8, 0.6, 0.1), (2.0, 2.0, 1.0), (0.2, -0.3, 1.2))
    jolt = ((0.42, -0.93, 15.4), (0.14, 0.20, 0.97), (-0.8, 0.6, 0.1), (2.0, 0.5, 0.0), (0.2, -0.1, 1.0))
    return _through(rig, [
        (0.0, *READY),
        (0.10, (0.46, -0.42, 12.6), (-0.20, 0.96, -0.18), (-0.9, -0.2, 0.4), (-2.0, -3.0, -5.0), (-0.3, 0.5, -0.9)),
        (0.135, (0.42, -0.40, 13.2), (-0.10, 0.99, 0.06), (-0.9, -0.1, 0.4), (-1.0, -2.0, -4.0), (-0.2, 0.5, -0.5)),
        (0.17, (0.36, -0.56, 15.2), (0.08, 0.66, 0.75), (-0.85, 0.5, 0.2), (1.0, 1.0, -1.0), (0.1, 0.2, 0.6)),
        (0.2, *fallen), (0.235, *jolt), (0.27, *fallen), (0.31, *jolt), (0.42, *fallen),
        (0.50, (0.44, -1.02, 14.6), (0.20, 0.06, 0.98), (-0.2, 1.0, 0.1), (3.0, -2.0, 2.0), (0.1, -0.4, 0.2)),
        (0.60, (0.52, -0.94, 13.6), (0.70, 0.45, 0.55), (-0.4, 0.9, 0.0), (0.0, -2.0, 0.0), (-0.2, 0.0, -0.4)),
        (0.72, (0.70, -0.96, 14.2), (-0.38, 0.70, 0.60), (-0.9, -0.4, 0.2), (-1.0, 1.0, -1.0), (-0.2, 0.2, -0.2)),
        (0.88, (0.75, -1.06, 15.0), (0.05, 0.42, 0.91), (-1.0, 0.12, 0.1), (0.0, -0.4, 0.5), (0.0, -0.1, 0.0)),
        (dur, *READY)], t)


def _inspect_arm(rig, t, dur) -> K.Pose:
    """The salute, the lantern before the eyes, and the sword whirls once about itself; then the blade lies across the
    view and its flats are turned to the light."""
    still = ((0.0, 0.0, 0.0), (0.0, 0.0, 0.0))
    lay = Q.normalize((0.90, 0.22, 0.38))
    arm = _through(rig, [
        (0.0, *READY),
        (0.16, (0.74, -1.14, 14.6), (-0.10, 0.52, 0.84), (-1.0, 0.0, 0.1), (0.0, -1.0, 1.0), (0.0, -0.2, 0.0)),
        (0.50, (0.22, -1.00, 14.4), (0.02, 0.985, 0.10), (-1.0, 0.0, 0.05), *still),
        (0.85, (0.21, -1.02, 13.2), (0.03, 0.99, 0.06), (-1.0, 0.0, 0.32), *still),
        (1.02, (0.21, -1.08, 13.0), (0.04, 0.98, 0.09), (-1.0, 0.0, 0.40), (0.0, 1.0, 0.0), (0.0, 0.0, 0.0)),
        (1.30, (0.22, -0.92, 13.4), (0.00, 0.99, 0.02), (-1.0, 0.0, 0.0), (0.0, -1.0, 0.0), (0.0, 0.0, 0.0)),
        (1.60, (0.22, -0.98, 13.2), (0.03, 0.99, 0.06), (-1.0, 0.0, -0.1), *still),
        (2.05, (0.47, -0.72, 14.4), lay, (-0.3, 1.0, 0.25), (-1.0, 1.0, 0.0), (0.0, 0.0, 0.0)),
        (2.45, (0.47, -0.67, 14.4), lay, (-0.2, 0.7, -0.75), (-1.0, 0.0, 0.0), (0.0, 0.0, 0.0)),
        (2.85, (0.46, -0.70, 14.2), lay, (-0.3, 0.95, 0.35), (-1.0, 1.0, 0.0), (0.0, 0.0, 0.0)),
        (3.25, (0.74, -0.96, 14.6), (-0.10, 0.54, 0.83), (-1.0, -0.05, 0.1), (0.0, -0.6, -0.8), (0.0, 0.1, 0.0)),
        (3.50, (0.745, -1.05, 15.0), (0.05, 0.43, 0.91), (-1.0, 0.10, 0.1), (0.0, 0.0, 0.4), (0.0, -0.1, 0.0)),
        (dur, *READY)], t)
    return K.add(arm, K.pose({"staff": K.spin(rig, 360.0 * K.back_out((t - 1.02) / 0.5) if t > 1.02 else 0.0)}))


# ---- the loose parts ----

def _loose(rig, arm, t: float, dur: float) -> K.Pose:
    """The tassel swings behind the hand, its threads behind the cord; the flame stands up in its window as far as it
    can and flickers."""
    loop = arm is _idle_arm
    fade = 0.0 if loop else K.smooth((t - 0.7 * dur) / (0.3 * dur))
    world, rot = rig.frame(arm(rig, t, dur))[0], {}
    up = Q.rotate(Q.conj(world), (0.0, 1.0, 0.0))
    lean = math.degrees(math.atan2(-float(up @ rig.side), max(float(up @ rig.d), 0.25)))
    flick = 5.0 * K.wave(t, 0.5) + 3.0 * K.wave(t, 0.8, 0.3) * (1.0 - fade)
    rot["flame"] = Q.axis_angle(rig.up, 34.0 * math.tanh(lean / 34.0) + flick)
    for joint, seconds, gain in (("tassel", 0.55, 0.26), ("tassel_end", 0.75, 0.34)):
        def drag(clip, x, length, loops):
            far = gain * K.lag(rig, clip, "tassel", x, length, seconds, loops)
            return far * (1.1 * math.tanh(np.linalg.norm(far) / 1.1) / max(np.linalg.norm(far), 1e-6))
        way = DOWN + drag(_idle_arm, 0.0, IDLE_SECONDS, True) * fade + drag(arm, t, dur, loop) * (1.0 - fade)
        turned = Q.chain(Q.between(Q.rotate(world, DOWN), Q.normalize(way)), world)
        rot[joint] = Q.chain(Q.conj(world), turned)
        world = turned
    return K.pose(rot, {"flame": rig.d * (0.05 * K.wave(t, 0.4) * (1.0 - fade))})


def _clip(arm):
    """A clip of the arm with the flame and the tassel."""
    def clip(rig, t, dur):
        return K.merge(arm(rig, t, dur), _loose(rig, arm, t, dur))
    return clip


ANIMS = K.clips(idle=(IDLE_SECONDS, _clip(_idle_arm)), draw=_clip(_draw_arm), cast=(CAST_INTERVAL, _clip(_slash_arm)),
                cast_alt=(ALT_INTERVAL, _clip(_chop_arm)), inspect=(3.8, _clip(_inspect_arm)))
EVENTS = [("cast", 3, "cast_release"), ("cast_alt", 6, "cast_release")]
