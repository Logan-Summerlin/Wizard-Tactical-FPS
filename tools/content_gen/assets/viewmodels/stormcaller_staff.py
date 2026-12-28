"""Stormcaller Staff, the Ashen Covenant's rifle: fire-blackened wood with lightning burnt into it, a copper coil, a
flywheel of charged stones, and three great horns that swirl inward round a captured storm. A paper charm that should
keep the storm quiet hangs from one horn."""

import math

import numpy as np

from .. import models as M, quat as Q
from ..mesh import spline
from . import kit as K, motion as V, paint as X

NAME = "v_stormcaller_staff"
CAST_INTERVAL = 0.5          # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.5       # length the recharge clip is authored at
LEFT_HAND = True
IDLE_SECONDS = 4.0
CAST_SECONDS = 0.42
INSPECT_SECONDS = 4.4
WORLD_REACH = 16.0

# Distances along the grip axis from the grip point G (inches).
COIL = (4.25, 5.75)          # the copper windings
ROTOR = 6.25                 # the flywheel
SOCKET = (6.7, 8.2)          # the iron cup under the storm, from its foot to its rim
STORM = 10.7                 # centre of the storm sphere
STORM_R = 1.28
SUNK = 2.45                  # how far a spent storm sinks into its cup
VANE = 1.64                  # the charged stones' distance from the axis
HORN_AZ = (2.0, 122.0, 242.0)
# A horn: (distance along the axis, distance from it, degrees round it, half width).
HORN = ((6.9, 0.72, 0.0, 0.42), (7.8, 1.42, 5.0, 0.50), (9.0, 2.16, 20.0, 0.48), (10.4, 2.42, 44.0, 0.41),
        (11.8, 2.08, 70.0, 0.31), (12.9, 1.28, 98.0, 0.19), (13.4, 0.50, 128.0, 0.0))

_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))
_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)


def _radial(az: float) -> np.ndarray:
    a = math.radians(az)
    return _UP * math.cos(a) + _SIDE * math.sin(a)


def _on(along: float, out: float = 0.0, az: float = 0.0) -> np.ndarray:
    return _G + _D * along + _radial(az) * out


def _arc_way(k: int) -> np.ndarray:
    """The way arc k points: at the inner side of horn k."""
    return Q.normalize(_radial(HORN_AZ[k] + 46.0) + _D * 0.10)


_EYE = _on(9.3, 2.62, HORN_AZ[2] + 24.0)        # where the charm's cord leaves the left horn
_FOLD = _EYE + V.DOWN * 1.75                    # where the paper bends
JOINTS = [("rotor", "staff", tuple(_on(ROTOR))), ("storm", "staff", tuple(_on(STORM))),
          *[(f"arc_{k}", "storm", tuple(_on(STORM))) for k in range(3)],
          ("charm", "staff", tuple(_EYE)), ("charm_low", "charm", tuple(_FOLD))]

RECTS = {
    "neck": (0, 512, 256, 128),      # the burnt wood above the hand, bolts branch down from the top
    "horn": (0, 640, 128, 256),      # a horn, tip at the top, its outer side at u = 0.5
    "socket": (128, 640, 256, 128),  # the iron cup: runes that glow between copper beads
    "storm": (128, 768, 256, 128),   # the sphere: clouds and bolts
    "coil": (256, 512, 128, 128),    # the copper windings, six turns
    "tag": (384, 512, 64, 128),      # the paper charm
    "bolt": (448, 512, 32, 128),     # an arc of lightning
}

IRON = X.Tone((74, 72, 94), dark=(46, 44, 64), light=(148, 150, 184), pen=(20, 18, 34))
COPPER = X.Tone((222, 126, 70), dark=(150, 70, 50), light=(255, 204, 146), pen=(74, 28, 26))
HORN_TONE = X.Tone((66, 60, 82), dark=(42, 38, 58), light=(134, 130, 166), pen=(20, 16, 32))
BURNT = X.Tone((66, 54, 58), dark=(42, 34, 42), light=(104, 88, 90), pen=(20, 14, 22))
PAPER = X.Tone((244, 232, 206), dark=(206, 184, 164), pen=(112, 74, 62))
NIGHT, BLUE, SKY, WHITE = (26, 34, 128), (62, 104, 240), (146, 200, 255), (246, 252, 255)
SEAL, INK = (196, 40, 44), (40, 34, 60)

PALETTE = {
    "wood": BURNT, "wrap": X.Tone((128, 52, 46)), "metal": IRON, "trim": COPPER, "crystal": X.Gem(NIGHT, BLUE, SKY),
    "sleeve": X.Tone((58, 54, 72)), "glove": X.Tone((96, 92, 112)), "glove_trim": X.Tone((44, 70, 168)),
    "glove_metal": COPPER, "glove_gem": X.Gem(NIGHT, BLUE, WHITE), "stitch": (240, 186, 130),
    "ink": (28, 18, 34), "ink_glow": (74, 78, 142),
}


def _shaft(s) -> None:
    """Knotted, fire-blackened wood; an iron spike on a copper shoe at its lower end."""
    s.lathe([(-24.0, 0.70), (-19.0, 0.74), (-15.5, 0.66), (-11.0, 0.72), (-7.0, 0.64), (-3.0, 0.60), (2.9, 0.58)],
            "wood", sides=18)
    s.wrap(-2.9, 2.5, 0.62)
    s.lathe([(2.9, 0.56), (3.0, 0.56), (4.0, 0.62), (4.4, 0.58)], "neck", sides=20)
    s.lathe([(2.36, 0.62), (2.44, 0.88), (2.62, 0.92), (2.76, 0.88), (2.86, 0.70), (3.0, 0.58)], "metal")
    s.lathe([(-25.4, 0.40), (-25.0, 0.80), (-24.2, 0.86), (-23.7, 0.72)], "trim")
    s.cut(s.at(-26.4), -s.rig.d, 0.52, 3.6, "metal", sides=4, waist=0.2, crown=0.3)


def _coil(s) -> None:
    """Six thick turns of copper between two flanges, a loose end curling away."""
    turns = s.pick(6, 3, 1)
    lo, hi = COIL
    pitch = (hi - lo) / turns
    profile = [(lo, 0.58)]
    for k in range(turns):
        profile += [(lo + pitch * (k + 0.12), 0.70), (lo + pitch * (k + 0.5), 0.84), (lo + pitch * (k + 0.88), 0.70)]
    s.lathe([*profile, (hi, 0.58)], "coil", sides=22)
    for at in (lo - 0.05, hi + 0.05):
        s.lathe([(at - 0.10, 0.60), (at - 0.08, 0.96), (at + 0.08, 0.96), (at + 0.10, 0.60)], "metal", sides=20,
                smooth=K.CRISP)
    loose = [s.at(4.4, 0.80, 300.0), s.at(4.2, 1.05, 312.0), s.at(4.5, 1.32, 322.0), s.at(4.95, 1.30, 326.0),
             s.at(5.0, 1.08, 324.0)]
    s.sweep(loose, 0.055, "trim", "staff", sides=5, upto=0)


def _rotor(s) -> None:
    """The flywheel on its joint: an iron hub, a copper rim and three swept vanes, each with a charged stone."""
    s.lathe([(ROTOR - 0.30, 0.60), (ROTOR - 0.26, 0.84), (ROTOR + 0.26, 0.84), (ROTOR + 0.30, 0.60)], "metal", "rotor",
            sides=18, smooth=K.CRISP)
    s.torus(s.at(ROTOR), s.rig.d, 1.24, (0.10, 0.14), "trim", "rotor", sides=6, steps=30)
    for k in range(3):
        az = 120.0 * k
        path = [s.at(ROTOR, 0.75, az - 34.0), s.at(ROTOR, 1.20, az - 20.0), s.at(ROTOR, 1.58, az - 2.0),
                s.at(ROTOR, 1.98, az + 26.0)]
        s.blade(path, [0.26, 0.30, 0.26, 0.0], 0.20, "metal", "rotor", face=s.rig.d)
        s.torus(s.at(ROTOR, VANE, az), s.rig.d, 0.27, 0.07, "trim", "rotor", steps=14, upto=1)
        s.cut(s.at(ROTOR, VANE, az), s.rig.d, 0.24, 0.62, "crystal", "rotor", sides=6)


def _socket(s) -> None:
    """The iron cup the storm rose from, fitted to its curve, with a copper lip."""
    lo, hi = SOCKET
    s.lathe([(lo - 0.1, 0.66), (lo + 0.15, 0.86), (lo + 0.5, 1.12), (lo + 0.95, 1.28), (hi, 1.32)], "socket", sides=26,
            v=(1.0, 0.0))
    s.lathe([(hi - 0.06, 1.30), (hi, 1.45), (hi + 0.14, 1.45), (hi + 0.18, 1.26)], "trim", sides=26)
    s.lathe([(hi + 0.18, 1.26), (hi - 0.4, 1.06), (hi - 1.0, 0.55), (hi - 1.1, 0.0)], "trim", sides=20)
    s.torus(s.at(lo - 0.05), s.rig.d, 0.76, (0.10, 0.12), "trim", steps=24)


def _horn(s, az: float) -> None:
    """A horn that grows from the cup and swirls inward over the storm: a copper sleeve at its root, a ring at the bend,
    a thorn on its back."""
    path = [s.at(a, r, az + turn) for a, r, turn, _ in HORN]
    curve = spline([(*p, w) for p, (*_, w) in zip(path, HORN)], s.pick(1, 2, 2))   # the far levels thin it out again
    s.sweep(curve[:, :3], [(w * 0.92, w) for w in np.maximum(curve[:, 3], 0.0)], "horn", "staff", sides=9,
            up=s.radial(az), v=(1.0, 0.0))
    s.sweep([s.at(6.95, 0.80, az), s.at(7.75, 1.40, az + 4.5), s.at(8.15, 1.66, az + 9.0)],
            [(0.44, 0.47), (0.57, 0.60), (0.60, 0.63)], "trim", "staff", sides=9, up=s.radial(az))
    a, r, turn, w = HORN[3]
    s.torus(s.at(a, r, az + turn), path[4] - path[2], w + 0.06, (0.08, 0.13), "trim", steps=18, upto=1)
    thorn = [s.at(9.5, 2.50, az + 27.0), s.at(9.35, 3.00, az + 30.0), s.at(8.75, 3.42, az + 38.0)]
    s.blade(thorn, [0.24, 0.17, 0.0], 0.24, "metal", face=s.radial(az + 118.0), upto=1)


def _storm(s) -> None:
    """The captured storm on its joint, and three arcs that leap from it to the horns; an arc not in use is drawn back
    inside."""
    centre = s.at(STORM)
    with s.no_outline():
        s.ball(centre, STORM_R, "storm", "storm", sides=14)
        for k in range(3):
            way = _arc_way(k)
            across = Q.normalize(np.cross(way, s.rig.d))
            path = [centre + way * r + across * off for r, off in
                    ((0.60, 0.0), (1.25, 0.26), (1.34, -0.14), (1.72, 0.28), (1.80, -0.10), (2.45, 0.0))]
            s.blade(path, [0.14, 0.26, 0.22, 0.19, 0.15, 0.0], 0.14, "bolt", f"arc_{k}", face=-s.rig.d, curve=False,
                    upto=1)


def _charm(s) -> None:
    """A strip of paper with a seal, tied to the left horn with a red cord; it bends in the middle."""
    s.torus(_EYE - _radial(HORN_AZ[2] + 24.0) * 0.44, s.at(10.4, 2.42, HORN_AZ[2] + 44.0)
            - s.at(9.0, 2.16, HORN_AZ[2] + 20.0), 0.52, 0.07, "wrap", steps=16, upto=0)
    s.sweep([_EYE - V.DOWN * 0.12, _EYE + V.DOWN * 0.35, _EYE + V.DOWN * 0.62], 0.05, "wrap", "charm", sides=5, upto=0)
    s.ball(_EYE + V.DOWN * 0.62, 0.13, "wrap", "charm", sides=6, upto=0)
    left, near = np.array([1.0, 0.0, 0.0]), np.array([0.0, 0.0, -1.0])

    def skin(p):
        return "charm", "charm_low", 1.0 - K.smooth((float((p - _EYE) @ V.DOWN) - 1.45) / 0.6)
    rows = []
    for at, bow in ((0.70, 0.0), (1.20, 0.05), (1.75, 0.0), (2.25, -0.06), (2.75, 0.04)):
        rows.append(((at - 0.70) / 2.05,
                     [_EYE + V.DOWN * at - left * x + near * (bow - 0.10 * x * x) for x in (-0.46, 0.0, 0.46)]))
    s.grid(rows, "tag", skin, outward=_EYE - near * 50.0, back_rect="tag", upto=0)


def build(s):
    """The object in the hand; returns the focus tip's offset from the grip (the storm)."""
    _shaft(s)
    _coil(s)
    _rotor(s)
    _socket(s)
    for az in HORN_AZ:
        _horn(s, az)
    _storm(s)
    _charm(s)
    return s.rig.d * STORM


# ---- painting ----

def paint(atlas, rng) -> None:
    _paint_neck(atlas, rng)
    _paint_horn(atlas)
    _paint_socket(atlas)
    _paint_storm(atlas, rng)
    _paint_coil(atlas)
    _paint_tag(atlas)
    u, _ = K.uv(atlas, "bolt")
    atlas.put("bolt", X.mix(X.flat(u, SKY), WHITE, X.edge(-np.abs(u - 0.5), -0.24, 0.02)), spec=0.0, illum=1.0,
              detail=0.5)


def _bolt(u, v, points, width: float, aspect: float = 1.0):
    """A mask of a jagged line through `points` (shares of a rect `aspect` times as wide as high), thinner toward its
    end."""
    out = np.zeros_like(u)
    for i, ((x0, y0), (x1, y1)) in enumerate(zip(points, points[1:])):
        dx, dy = (x1 - x0) * aspect, y1 - y0
        t = np.clip(((u - x0) * aspect * dx + (v - y0) * dy) / max(dx * dx + dy * dy, 1e-9), 0.0, 1.0)
        far = np.hypot((u - x0) * aspect - t * dx, v - y0 - t * dy)
        out = np.maximum(out, X.edge(0.5 * width * (1.0 - (i + t) / len(points)) - far, 0.0, 0.006))
    return out


def _forked(rng, u, v, x: float, y: float, long: float, width: float):
    """A mask of a bolt with three twigs from (x, y) along v (upward if `long` is negative), in a rect twice as wide as
    high."""
    points = [(x, y)]
    for _ in range(6):
        x, y = x + rng.uniform(-0.12, 0.12) * abs(long), y + long / 6.0
        points.append((x, y))
    out = _bolt(u, v, points, width, 2.0)
    for k in range(3):
        side, twig = (1.0 if k % 2 else -1.0), [points[1 + k]]
        for _ in range(3):
            twig.append((twig[-1][0] + side * rng.uniform(0.04, 0.08) * abs(long),
                         twig[-1][1] + rng.uniform(0.04, 0.12) * long))
        out = np.maximum(out, _bolt(u, v, twig, width * 0.6, 2.0))
    return out


def _paint_neck(atlas, rng) -> None:
    """The tree that was struck: bolts burnt into the wood, still alight."""
    u, v = K.uv(atlas, "neck")
    glow = np.maximum.reduce([_forked(rng, u, v, x, 0.0, 0.85, 0.06) for x in (0.12, 0.40, 0.66, 0.90)])
    atlas.put("neck", X.mix(X.wood(rng, u, v, BURNT, grain=12, knots=1), SKY, glow), spec=0.0, detail=0.5)
    atlas.masks("neck")[..., 1] = glow


def _paint_horn(atlas) -> None:
    """Growth rings that crowd toward the root, a light down the back, the blue of the storm on the inner side."""
    u, v = K.uv(atlas, "horn")
    back = 1.0 - np.abs(u - 0.5) * 2.0                 # 1 on the outer side, 0 on the inner
    img = X.mix(X.flat(u, HORN_TONE.base), HORN_TONE.dark, X.edge(-back, -0.50, 0.01))
    ring = ((1.0 - v) ** 0.75 * 15.0 + 0.35 * np.cos((u - 0.5) * 2.0 * math.pi)) % 1.0
    img = X.mix(img, HORN_TONE.light, X.edge(back - 0.35 * np.abs(ring - 0.45), 0.72, 0.01)
                * X.edge(-ring, -0.72, 0.03))
    img = X.mix(img, HORN_TONE.pen,
                X.edge(v, 0.16, 0.01) * np.maximum(X.edge(ring, 0.90, 0.03), X.edge(-ring, -0.05, 0.02)))
    glow, tip = X.edge(-back, -0.20 - 0.10 * (1.0 - v), 0.01), X.edge(-v, -0.05, 0.004)
    img = X.mix(X.mix(img, (64, 88, 214), glow), SKY, glow * X.edge(-ring, -0.30, 0.03) * X.edge(-back, -0.09, 0.01))
    atlas.put("horn", X.mix(img, SKY, tip), spec=0.3, detail=0.5)
    atlas.masks("horn")[..., 1] = np.maximum(0.7 * glow, tip)


def _paint_socket(atlas) -> None:
    """Slits in the shape of bolts, lit from inside, between copper beads; a row of rivets."""
    u, v = K.uv(atlas, "socket")
    img = X.metal((u * 2.0) % 1.0, v, IRON, lines=False)
    x = (u * 10.0) % 1.0
    slit = [(0.72, 0.13), (0.34, 0.40), (0.62, 0.36), (0.28, 0.66)]
    img = X.mix(img, IRON.pen, _bolt(x, v, slit, 0.30, 0.5))
    glow = _bolt(x, v, slit, 0.20, 0.5)
    img = X.mix(img, SKY, glow)
    for at in (0.07, 0.75):
        for tone, half in ((COPPER.pen, 0.065), (COPPER.base, 0.045), (COPPER.light, 0.014)):
            img = X.mix(img, tone, X.edge(-np.abs(v - at), -half, 0.006))
    dots = np.hypot(((u * 18.0) % 1.0 - 0.5) / 9.0, (v - 0.90) * 0.5)
    img = X.mix(X.mix(img, IRON.pen, X.edge(-dots, -0.024, 0.003)), COPPER.light, X.edge(-dots, -0.014, 0.003))
    atlas.put("socket", img, spec=0.4, detail=0.5)
    atlas.masks("socket")[..., 1] = glow


def _paint_storm(atlas, rng) -> None:
    """Bands of cloud that curl round the sphere in three blues, white bolts through them."""
    u, v = K.uv(atlas, "storm")
    turn = 2.0 * math.pi * u
    flow = (v - 0.5) * 9.0 + 0.75 * np.sin(2.0 * turn + 4.0 * v) + 0.40 * np.sin(5.0 * turn - 9.0 * v)
    curl = np.sin(flow * 2.0) + 0.45 * np.sin(3.0 * turn + flow)
    img = X.flat(u, NIGHT)
    for tone, at in ((BLUE, -0.25), (SKY, 0.72), (WHITE, 1.18)):
        img = X.mix(img, tone, X.edge(curl, at, 0.03))
    for x, y, long in ((0.10, 0.12, 0.72), (0.42, 0.88, -0.72), (0.60, 0.12, 0.72), (0.85, 0.88, -0.72)):
        img = X.mix(img, WHITE, _forked(rng, u, v, x, y, long, 0.085))
    atlas.put("storm", img, spec=0.0, illum=1.0, detail=0.5)


def _paint_coil(atlas) -> None:
    """Copper wire: a light on the back of every turn, a pen line between them."""
    u, v = K.uv(atlas, "coil")
    turn = (v * 6.0) % 1.0
    img = X.mix(X.flat(u, COPPER.base), COPPER.dark, X.edge(np.abs(turn - 0.40), 0.30, 0.03))
    shine = X.edge(np.sin(u * 2.0 * math.pi * 3.0 + v * 8.0), -0.2, 0.1)
    img = X.mix(img, COPPER.light, X.edge(-np.abs(turn - 0.42), -0.10, 0.03) * shine)
    atlas.put("coil", X.mix(img, COPPER.pen, X.edge(np.abs(turn - 0.5), 0.45, 0.02)), spec=0.5, detail=0.5)


def _paint_tag(atlas) -> None:
    """The paper charm: a red border, a seal with a bolt, one long stroke of the brush through short ones."""
    u, v = K.uv(atlas, "tag")
    img = X.mix(X.flat(u, PAPER.base), PAPER.dark, X.edge(u + 0.08 * np.sin(v * 9.0), 0.84, 0.01))
    frame = np.minimum(np.minimum(u, 1.0 - u), np.minimum(v, 1.0 - v) * 2.0)
    img = X.mix(img, SEAL, X.edge(-np.abs(frame - 0.10), -0.026, 0.008))
    img = X.mix(img, SEAL, X.edge(-np.hypot(u - 0.5, (v - 0.23) * 2.0), -0.27, 0.012))
    img = X.mix(img, PAPER.base, _bolt(u, 2.0 * v, [(0.64, 0.26), (0.38, 0.48), (0.62, 0.46), (0.36, 0.70)], 0.17))
    brush = [((0.52, 0.80), (0.50, 1.40), (0.46, 1.86), (0.36, 1.72)), ((0.24, 0.98), (0.78, 0.92)),
             ((0.30, 1.20), (0.72, 1.15)), ((0.20, 1.44), (0.82, 1.37)), ((0.48, 1.44), (0.22, 1.74)),
             ((0.54, 1.42), (0.80, 1.72))]
    for line in brush:
        img = X.mix(img, INK, _bolt(u, 2.0 * v, list(line), 0.13))
    atlas.put("tag", img, spec=0.0, detail=0.5)


# ---- clips ----

HOLD = np.array([-0.75, -0.8, 0.0])             # the grip's place, from where it is bound
HOME = (_G + HOLD, _D, 0.0)                     # where the grip is held, the way the staff points, its roll
FOREARM = (-0.40, 0.86, 0.20)                   # the left forearm comes up from below the screen


def _near(dx=0.0, dy=0.0, dz=0.0, aim=(0.0, 0.0), roll=0.0) -> tuple:
    """A key near the hold: the grip moved, the head bent to the left and up, the staff rolled."""
    return _G + HOLD + (dx, dy, dz), Q.normalize(_D + np.array([*aim, 0.0])), roll


def _body(rig, keys, t: float) -> K.Pose:
    """The staff held through keys (time, grip, aim, roll), over the breath of idle's first frame."""
    return K.add(V.path(rig, keys, t), K.breathe(0.0, IDLE_SECONDS))


def _tremble(t: float, amount: float) -> np.ndarray:
    """The nervous jitter of the storm: loops over IDLE_SECONDS, zero at its start."""
    x, y, z = (K.wave(t, IDLE_SECONDS / a) + 0.6 * K.wave(t, IDLE_SECONDS / b)
               for a, b in ((11, 29), (17, 37), (13, 23)))
    return amount * np.array([x, y, 0.6 * z])


def _weather(t: float, rise=0.0, turn=0.0, jitter=0.035, arcs=(0.0, 0.0, 0.0), rotor=0.0) -> K.Pose:
    """The storm moved along the axis by `rise` and turned by `turn`, its arcs out (1) or drawn back inside (0), each
    another bolt in every frame; the flywheel turned by `rotor`."""
    rot = {"storm": Q.axis_angle(_D, turn), "rotor": Q.axis_angle(_D, rotor)}
    move = {"storm": _D * rise + _tremble(t, jitter)}
    for k, out in enumerate(arcs):
        way = _arc_way(k)
        rot[f"arc_{k}"] = Q.axis_angle(way, 180.0 * ((round(t * K.FPS) + k) % 2) + 20.0 * k)
        move[f"arc_{k}"] = way * (1.85 * (out - 1.0))
    return rot, move


def _strikes(t: float, times) -> list:
    """The arcs at time t from [(arc, start, seconds), ...]: each leaps out within a frame."""
    out = [0.0, 0.0, 0.0]
    for k, start, seconds in times:
        out[k] = max(out[k], K.track([(start, 0.0), (start + 0.03, 1.1), (start + seconds, 0.9),
                                      (start + seconds + 0.03, 0.0)], t))
    return out


IDLE_STRIKES = ((1, 0.60, 0.13), (2, 0.70, 0.10), (0, 1.73, 0.17), (2, 2.50, 0.07), (2, 2.67, 0.17), (1, 3.40, 0.10))


def _idle(rig, t, dur):
    """The storm turns in its cage and strikes at the horns now and then; the flywheel coasts."""
    return K.merge(K.add(V.path(rig, [(0.0, *HOME)], t), K.breathe(t, dur)),
                   _weather(t, 0.10 * K.wave(t, dur / 2.0), 360.0 * t / dur, arcs=_strikes(t, IDLE_STRIKES),
                            rotor=120.0 * t / dur))


def _draw(rig, t, dur):
    """Thrust up from below, horns first, and tipped forward onto the target; the storm leaps out of its cup late."""
    keys = [(0.0, *_near(-1.6, -7.5, -0.5, (0.05, 1.3), 95.0)), (0.12, *_near(-1.1, -3.0, 0.2, (0.02, 0.95), 70.0)),
            (0.24, *_near(-0.1, 0.55, 0.6, (0.03, 0.28), 12.0)), (0.33, *_near(0.15, -0.30, 0.9, (-0.02, -0.13), -8.0)),
            (0.42, *_near(-0.03, 0.10, -0.1, (0.0, 0.03), 2.0)), (dur, *HOME)]
    rise = K.track([(0.0, -SUNK), (0.20, -SUNK), (0.31, 0.75, K.ease_out), (0.40, -0.18), (dur, 0.0)], t)
    rotor = -300.0 * (1.0 - K.ease_out(t / dur)) ** 2
    arcs = _strikes(t, ((0, 0.27, 0.13), (1, 0.30, 0.13), (2, 0.33, 0.07)))
    return K.merge(_body(rig, keys, t), _weather(t, rise, -200.0 * (1.0 - K.ease_out(t / dur)), 0.05, arcs, rotor))


def _cast(rig, t, dur):
    """A rifle's shot: levelled in one frame, a whip back with a twist, a rattle that dies down; the storm is squeezed
    against its cup, every arc strikes, the flywheel jumps a third of a turn."""
    keys = [(0.0, *HOME), (0.033, *_near(0.30, 0.50, 1.50, (-0.05, -0.17), -5.0)),
            (0.070, *_near(-0.05, 0.60, -1.15, (0.03, 0.17), 9.0)),
            (0.110, *_near(-0.22, 0.22, -1.30, (-0.01, 0.07), -7.0)),
            (0.160, *_near(0.12, -0.10, -0.40, (0.01, -0.03), 4.0)),
            (0.230, *_near(-0.05, -0.12, 0.10, (0.0, -0.01), -2.0)), (0.310, *_near(0.02, 0.03, 0.0, (0.0, 0.0), 0.7)),
            (dur, *HOME)]
    rise = V.flow([(0.0, 0.0), (0.033, 1.0), (0.075, -1.25), (0.13, 0.40), (0.19, -0.15), (0.26, 0.04), (dur, 0.0)],
                  t)[0]
    arcs = _strikes(t, ((0, 0.0, 0.14), (1, 0.0, 0.10), (2, 0.0, 0.20), (1, 0.20, 0.07)))
    return K.merge(_body(rig, keys, t), _weather(t, rise, 360.0 * K.ease_out(t / dur), 0.06 * (1.0 - t / dur), arcs,
                                                 120.0 * K.back_out((t - 0.02) / 0.28)))


CRANKS = (0.46, 0.80)                               # when the left hand pushes the flywheel round
PUSH = 0.20
RIP = 1.36                                          # when it rips down the coil


def _crank_hand(rig, p, t: float) -> K.Pose:
    """The left palm pushes the rim of the flywheel round twice, then takes the coil and rips down it."""
    a, b = CRANKS
    keys = [(a - 0.1, (330.0, 0.7, ROTOR, 1.62)), (a, (318.0, 0.0, ROTOR, 1.62)),
            (a + PUSH, (238.0, 0.0, ROTOR, 1.62)), (a + 0.27, (270.0, 0.7, ROTOR, 1.62)),
            (b, (318.0, 0.0, ROTOR, 1.62)), (b + PUSH, (238.0, 0.0, ROTOR, 1.62)), (1.18, (285.0, 0.5, COIL[1], 1.0)),
            (1.27, (292.0, 0.0, COIL[1] - 0.2, 0.84)), (RIP, (292.0, 0.0, COIL[1] - 0.3, 0.84)),
            (RIP + 0.10, (296.0, 0.0, COIL[0] - 0.2, 0.84)), (RIP + 0.22, (300.0, 1.6, COIL[0] - 3.0, 0.84))]
    az, gap, along, radius = V.flow(keys, t)
    out = Q.rotate(rig.frame(p)[0], _radial(az))
    return V.left_on(rig, p, rig.at(p, "staff", _on(along)) + out * (radius + gap), out, FOREARM)


def _recharge_weather(t: float, dur: float) -> K.Pose:
    """The storm goes down in its cup, the flywheel is cranked up twice; the rip lights it, it stutters and leaps."""
    a, b = CRANKS
    rise = K.track([(0.05, 0.0), (0.30, -SUNK, K.ease_in), (RIP + 0.04, -SUNK), (RIP + 0.10, -1.2, K.ease_out),
                    (RIP + 0.17, -1.9), (RIP + 0.25, -0.5, K.ease_out), (RIP + 0.31, -1.0),
                    (RIP + 0.44, 0.85, K.ease_out), (RIP + 0.62, -0.2), (RIP + 0.80, 0.0)], t)
    rotor = V.flow([(a, 0.0), (a + PUSH, -80.0), (b, -130.0), (b + PUSH, -235.0), (RIP, -300.0), (RIP + 0.1, -330.0),
                    (RIP + 0.5, -960.0), (dur, -1200.0)], t)[0]
    arcs = _strikes(t, ((0, 0.08, 0.10), (2, 0.02, 0.07), (0, RIP + 0.06, 0.07), (2, RIP + 0.20, 0.07),
                        (1, RIP + 0.34, 0.24), (0, RIP + 0.38, 0.14), (2, RIP + 0.42, 0.24), (0, RIP + 0.66, 0.10),
                        (1, RIP + 0.86, 0.07)))
    fizz = 0.13 * max(0.0, 1.0 - abs(t - RIP - 0.35) / 0.4)
    return _weather(t, rise, 720.0 * K.ease_out((t - RIP) / (dur - RIP)), 0.02 + fizz, arcs, rotor)


def _recharge(rig, t, dur):
    """Stood up before the face, cranked twice, started with a rip like an engine, thrown forward again."""
    grip, aim = np.array([-3.3, -6.9, 14.2]), np.array([0.10, 0.88, 0.40])
    keys = [(0.0, *HOME), (0.09, *_near(0.0, 0.25, -0.5, (0.02, 0.08), 6.0)), (0.40, grip, aim, -6.0)]
    for at in CRANKS:
        keys += [(at + 0.02, grip, aim, -8.0),
                 (at + PUSH - 0.04, grip + (-0.18, -0.10, 0.25), aim + (-0.06, 0.0, 0.05), 5.0)]
    keys += [(RIP - 0.04, grip + (0.0, 0.18, 0.0), aim, 0.0),
             (RIP + 0.09, grip + (0.10, -0.85, -0.3), aim + (0.07, 0.0, 0.0), -9.0),
             (RIP + 0.24, grip + (-0.1, 0.35, 0.2), aim + (-0.05, 0.0, -0.10), 8.0),
             (RIP + 0.46, grip + (-0.4, 0.1, 0.0), aim, 14.0), (2.05, *_near(-0.30, 0.55, -0.4, (-0.02, 0.24), 22.0)),
             (2.23, *_near(0.18, -0.28, 0.7, (0.0, -0.08), -5.0)), (2.36, *_near(-0.02, 0.06, 0.0, (0.0, 0.01), 1.0)),
             (dur, *HOME)]
    body = K.merge(_body(rig, keys, t), _recharge_weather(t, dur))
    seen = K.track([(0.14, 0.0), (0.42, 1.0, K.ease_out), (RIP + 0.12, 1.0), (RIP + 0.40, 0.0, K.ease_in)], t)
    return K.raise_left(body, _crank_hand(rig, body, t), seen) if seen > 0.0 else body


ZAP = 2.10                                          # when the storm strikes at the left hand
SHOW = 40.0                                         # the staff's roll that opens the gap between two horns to it


def _curious_spot(rig, p, t: float) -> np.ndarray:
    """Where the left finger tips are: they come close to the storm, are struck and jerk back."""
    far, lift = V.flow([(1.3, (5.6, -2.2)), (1.75, (3.1, -0.6)), (ZAP, (2.75, -0.35)), (ZAP + 0.05, (2.80, -0.35)),
                        (ZAP + 0.16, (4.6, -1.4)), (ZAP + 0.6, (5.4, -2.4))], t)
    return rig.at(p, "storm", _on(STORM)) + Q.normalize((0.93, 0.0, -0.36)) * far + np.array([0.0, lift, 0.0])


def _struck(rig, p, spot, amount: float) -> K.Pose:
    """Two arcs leave their horns for the hand at `spot`."""
    storm, centre = rig.frame(p, "storm")
    rot, move = {}, {}
    for k, off in ((1, 0.25), (2, -0.35)):
        way = Q.normalize(Q.rotate(Q.conj(storm), Q.normalize(spot + (0.0, off, 0.0) - centre)))
        rot[f"arc_{k}"] = Q.between(_arc_way(k), way)
        move[f"arc_{k}"] = way * (1.85 * (amount - 1.0))
    return rot, move


def _inspect(rig, t, dur):
    """The horns are turned to the player to look into the storm; the left hand comes too near and is struck; the staff
    is rolled over once and thrown forward."""
    keys = [(0.0, *HOME), (0.14, *_near(0.0, -0.3, 0.1, (0.0, -0.06), -6.0)),
            (0.62, (-5.2, -7.4, 18.0), (0.34, 0.86, 0.15), 35.0),
            (1.25, (-5.9, -7.0, 19.5), (0.42, 0.72, -0.50), SHOW),
            (ZAP - 0.03, (-5.8, -6.9, 19.3), (0.44, 0.70, -0.54), SHOW - 8.0),
            (ZAP + 0.06, (-6.3, -7.2, 19.7), (0.34, 0.76, -0.50), SHOW),
            (ZAP + 0.20, (-5.8, -6.9, 19.4), (0.43, 0.72, -0.50), SHOW - 6.0),
            (3.05, (-6.0, -7.4, 17.8), (0.46, 0.80, 0.10), 70.0), (3.55, *_near(0.5, 0.7, 0.6, (0.06, 0.34), 30.0)),
            (3.86, *_near(0.1, -0.28, 0.5, (0.0, -0.07), -6.0)), (4.08, *_near(0.0, 0.06, 0.0, (0.0, 0.01), 1.0)),
            (dur, *HOME)]
    arcs = _strikes(t, ((1, 0.45, 0.13), (2, 0.95, 0.10), (0, 1.35, 0.13), (1, 1.62, 0.07), (2, 1.85, 0.07),
                        (0, ZAP + 0.18, 0.17), (1, 2.65, 0.10), (0, 3.10, 0.17), (2, 3.70, 0.10)))
    turn, rotor = V.flow([(0.0, (0.0, 0.0)), (ZAP, (200.0, 160.0)), (ZAP + 0.6, (460.0, 420.0)),
                          (dur, (720.0, 480.0))], t)
    hit = K.track([(ZAP - 0.04, 0.0), (ZAP, 1.2), (ZAP + 0.10, 1.2), (ZAP + 0.13, 0.0)], t)
    body = K.merge(_body(rig, keys, t), _weather(t, 0.0, turn, 0.03 + 0.10 * hit, arcs, rotor))
    seen = K.track([(1.15, 0.0), (1.70, 1.0, K.ease_out), (ZAP + 0.42, 1.0), (ZAP + 0.75, 0.0, K.ease_in)], t)
    if seen <= 0.0:
        return body
    spot = _curious_spot(rig, body, t)
    if hit > 0.0:
        body = K.merge(body, _struck(rig, body, spot, hit))
    shake = 22.0 * math.sin(2.0 * math.pi * 7.0 * (t - ZAP)) * math.exp(-4.0 * (t - ZAP)) if t > ZAP else 0.0
    out = Q.normalize((0.90, 0.10, -0.42))
    return K.raise_left(body, V.left_on(rig, body, spot, out, (-0.42, 0.84, 0.34), Q.rz(shake), 6.3), seen)


def _hung(clip, breeze: float = 0.0):
    """A clip with the paper charm, a pendulum of two parts."""
    return V.swinging(V.swinging(clip, "charm", 2.0, 0.26, breeze), "charm_low", 1.2, 0.26, 2.0 * breeze)


ANIMS = K.clips(idle=(IDLE_SECONDS, _hung(_idle, 3.0)), draw=_hung(_draw), cast=(CAST_SECONDS, _hung(_cast)),
                recharge=(RECHARGE_SECONDS, _hung(_recharge)), inspect=(INSPECT_SECONDS, _hung(_inspect)))
EVENTS = [("cast", 1, "cast_release")]
