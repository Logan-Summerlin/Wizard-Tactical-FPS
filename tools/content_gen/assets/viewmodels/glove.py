"""The gloved arms of every first-person model: a sleeve, a flared gauntlet cuff with a buckled
wrist strap, and a chunky leather glove, closed round the grip (right hand) or open (left hand).

Nobody's skin shows: palm, fingers and thumb are one painted leather glove with raised knuckles
and a back plate that carries a gem in the item's accent colour. `right_arm` and `left_arm` add
the geometry, `paint` paints its atlas rects (layout.VSTAFF, glove_* and gauntlet) in the item's
PALETTE. README.md, "The gloves", is the contract.

A hand is built in its own frame (`_Frame`): a point (x, y, z) lies x inches toward the back of
the hand, y toward the side the fingers curl to and z toward the thumb side. The right fist's
origin is the grip point and its z axis the grip axis.
"""

from __future__ import annotations

import math
from dataclasses import dataclass

import numpy as np

from .. import common as C
from .. import layout as L
from .. import models as M
from .. import modeltex as T
from .. import noise as N

# How far the fist is turned round the grip, in degrees: 0 shows the player the finger tips, 90 the
# thumb and the web of the hand, 180 the back of the hand.
FIST_ROLL = 122.0


@dataclass(frozen=True)
class _Frame:
    """Origin and axes of a hand in view space: back of the hand, finger side, thumb side."""
    origin: np.ndarray
    axes: np.ndarray                  # columns: x, y, z

    def at(self, p) -> np.ndarray:
        return self.origin + self.axes @ np.asarray(p, np.float64)


def _unit(v) -> np.ndarray:
    v = np.asarray(v, np.float64)
    return v / np.linalg.norm(v)


# ===========================================================================
# Sections and fingers
# ===========================================================================

def _section(centre, out, side, thick: float, width: float, sides: int, square: float = 2.7) -> list:
    """A rounded-square loop round `centre`: `thick` is its half size along `out` (where u = 0.5
    lands), `width` along `side`; square 2 is an ellipse, more is boxier."""
    pts = []
    for k in range(sides):
        a = math.pi + 2.0 * math.pi * k / sides
        c, s = (math.copysign(abs(f) ** (2.0 / square), f) for f in (math.cos(a), math.sin(a)))
        pts.append(np.asarray(centre, np.float64) + out * (thick * c) + side * (width * s))
    return pts


def _digit(mb, frame: _Frame, rings, outward, skin, rect: str, sides: int = 8) -> None:
    """A finger: rings = [((x, y, z), half thickness, half width, v), ...] from the knuckle to the
    tip, its nail side (u = 0.5) facing outward(p); the tip is rounded off."""
    pts = [np.asarray(r[0], np.float64) for r in rings]
    rows = []
    for i, (p, thick, width, v) in enumerate(rings):
        p = pts[i]
        along = _unit(pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)])
        out = np.asarray(outward(p), np.float64)
        out = _unit(out - along * float(out @ along))
        side = np.cross(along, out)
        rows.append(([frame.at(q) for q in _section(p, out, side, thick, width, sides)], v, skin))
    end = p + along * (thick * 0.55)
    rows.append(([frame.at(q) for q in _section(end, out, side, thick * 0.7, width * 0.7, sides)], 1.0, skin))
    M.loft(mb, rows, rect, tip=frame.at(end + along * (thick * 0.25)))


# ===========================================================================
# The right hand: a fist round the grip axis
# ===========================================================================

# A finger curled round the grip: (angle from the back of the hand, radius of its centre line,
# half thickness, half width, v). The knuckle, the middle joint and the end joint swell.
_CURL = ((-12, 1.05, 0.36, 0.42, 0.0), (15, 1.24, 0.44, 0.46, 0.04), (36, 1.60, 0.62, 0.49, 0.12),
         (74, 1.30, 0.50, 0.47, 0.28), (104, 1.44, 0.57, 0.49, 0.42), (134, 1.16, 0.47, 0.46, 0.58),
         (164, 1.22, 0.50, 0.47, 0.70), (194, 1.09, 0.45, 0.44, 0.84), (212, 1.06, 0.42, 0.42, 0.93))
# (place along the grip, size) of the index, middle, ring and little finger.
_FIST_FINGERS = ((1.42, 0.98), (0.49, 1.04), (-0.44, 1.0), (-1.32, 0.92))
# The thumb: up from the wrist, over the grip and down onto the finger tips.
_FIST_THUMB = (((0.95, -0.80, -1.45), 0.60, 0.70, 0.0), ((0.60, -1.28, -0.40), 0.66, 0.70, 0.18),
               ((0.10, -1.55, 0.55), 0.60, 0.60, 0.38), ((-0.55, -1.60, 1.05), 0.50, 0.52, 0.54),
               ((-1.18, -1.32, 1.22), 0.55, 0.52, 0.68), ((-1.66, -0.70, 1.10), 0.47, 0.48, 0.84),
               ((-1.80, -0.28, 0.95), 0.43, 0.45, 0.93))
# The palm and the back of the hand, wrist to thumb side: (z, x, y, half thickness, half width, v).
# The first rows are a ball round the wrist joint, inside the cuff, so that no bend opens a gap.
_FIST_BACK = ((-3.60, -0.31, 0.50, 0.85, 0.85, 0.0), (-3.20, -0.31, 0.50, 1.16, 1.16, 0.04),
              (-2.77, -0.27, 0.50, 1.26, 1.26, 0.09), (-2.35, 0.00, 0.44, 1.20, 1.28, 0.15),
              (-1.72, 0.88, 0.12, 0.91, 1.34, 0.27), (-0.60, 1.10, 0.0, 0.68, 1.36, 0.50),
              (0.60, 1.12, 0.0, 0.64, 1.32, 0.76), (1.25, 1.08, 0.0, 0.56, 1.18, 0.90),
              (1.62, 1.00, 0.0, 0.36, 0.86, 1.0))


def fist_frame(grip, axis, wrist) -> _Frame:
    """The frame of the fist closed round `axis` (toward the thumb side) at `grip`."""
    axis = _unit(axis)
    away = np.asarray(wrist, np.float64) - grip
    away = _unit(away - axis * float(away @ axis))
    a = math.radians(FIST_ROLL)
    back = away * math.cos(a) - np.cross(axis, away) * math.sin(a)
    return _Frame(np.asarray(grip, np.float64), np.column_stack([back, np.cross(axis, back), axis]))


def _fist(mb, frame: _Frame, skin) -> None:
    for z, size in _FIST_FINGERS:
        reach = (1.0 + size) / 2.0
        rings = [((r * reach * math.cos(math.radians(a)), r * reach * math.sin(math.radians(a)), z),
                  thick * size, width * size, v) for a, r, thick, width, v in _CURL]
        _digit(mb, frame, rings, lambda p: (p[0], p[1], 0.0), skin, "glove_finger")
    _digit(mb, frame, _FIST_THUMB, lambda p: (p[0], p[1], 0.0), skin, "glove_thumb")
    x, y = np.array([1.0, 0.0, 0.0]), np.array([0.0, 1.0, 0.0])
    rows = [([frame.at(q) for q in _section((cx, cy, z), x, y, thick, width, 12)], v, skin)
            for z, cx, cy, thick, width, v in _FIST_BACK]
    M.loft(mb, rows, "glove_back", tip=frame.at((0.98, 0.0, 1.74)))
    _back_plate(mb, frame, _FIST_PLATE, x, y, np.array([0.0, 0.0, 1.0]), skin)


# Where the back plate sits on the fist and on the open hand (its base, in the hand's frame).
_FIST_PLATE = (1.66, -0.22, -0.50)
_OPEN_PLATE = (0.80, 1.72, 0.05)
# The plate, base to top: (height over the leather, half width, half length).
_PLATE = ((-0.06, 0.68, 0.84), (0.13, 0.66, 0.82), (0.22, 0.52, 0.68))
_GEM = ((0.0, 0.29), (0.11, 0.26), (0.19, 0.14))           # base to top: (height over the plate, radius)


def _back_plate(mb, frame: _Frame, centre, up, side, along, skin) -> None:
    """A bevelled plate on the back of the hand with a round gem in it. `along` runs to the fingers' end."""
    centre = np.asarray(centre, np.float64)
    pos, uvs, tris = [], [], []
    n = 12
    for height, half_side, half_along in _PLATE:
        for q in _section(centre + up * height, along, side, half_along, half_side, n, 3.4):
            pos.append(frame.at(q))
            uvs.append(mb._uv("glove_plate", 0.5 + 0.5 * float((q - centre) @ side) / _PLATE[0][1],
                              0.5 + 0.5 * float((q - centre) @ along) / _PLATE[0][2]))
    top = (len(_PLATE) - 1) * n
    for i in range(len(_PLATE) - 1):
        for k in range(n):
            a, b = i * n + k, i * n + (k + 1) % n
            tris += [(a, b, a + n), (b, b + n, a + n)]
    tris += [(top, top + k, top + k + 1) for k in range(1, n - 1)]
    out = frame.axes @ up
    a, b, c = tris[-1]
    if float(np.cross(pos[b] - pos[a], pos[c] - pos[a]) @ out) < 0.0:
        tris = [(a, c, b) for a, b, c in tris]
    mb.triangles(pos, uvs, tris, [skin] * len(pos), 30.0)
    seat = centre + up * _PLATE[-1][0]
    rows = [([frame.at(q) for q in _section(seat + up * h, along, side, r, r, 8, 2.0)], h / 0.24, skin)
            for h, r in _GEM]
    M.loft(mb, rows, "glove_gem", tip=frame.at(seat + up * 0.24), smooth=40.0)


# ===========================================================================
# Sleeve and gauntlet
# ===========================================================================

# Along the forearm from the wrist (+ toward the hand): (at, half width, half height, v). It ends in
# a lip just past the wrist joint, turned in; the hand moves inside it.
_GAUNTLET = ((-4.1, 1.85, 1.95, 0.0), (-4.85, 2.60, 2.70, 0.0), (-4.75, 2.76, 2.86, 0.04), (-3.6, 2.34, 2.44, 0.28),
             (-2.2, 1.88, 1.98, 0.55), (-1.0, 1.54, 1.64, 0.78), (-0.1, 1.44, 1.54, 0.93), (0.22, 1.52, 1.62, 0.98),
             (0.28, 1.38, 1.46, 0.99), (-0.4, 1.26, 1.34, 1.0))
_SLEEVE = ((-16.0, 2.4, 2.5), (-11.7, 2.3, 2.35), (-7.0, 2.1, 2.15), (-3.0, 1.75, 1.85))
# The wrist strap over the cuff: (at, inches added to the cuff's narrowest half width and height).
_STRAP = ((-0.94, 0.06), (-0.87, 0.21), (-0.27, 0.17), (-0.20, 0.02))


def _forearm(mb, elbow, wrist, up, arm: int) -> None:
    """The sleeve, the flared cuff over it and the strap round the wrist, its buckle toward `up`: all
    on the forearm's joint."""
    skin = (arm, arm, 1.0)
    along = _unit(np.asarray(wrist) - elbow)
    up = _unit(np.asarray(up, np.float64) - along * float(np.asarray(up) @ along))
    side = np.cross(along, up)
    length = _SLEEVE[-1][0] - _SLEEVE[0][0]
    rows = [(_section(wrist + along * at, up, side, rf, rs, 14, 2.0), (at - _SLEEVE[0][0]) / length, skin)
            for at, rs, rf in _SLEEVE]
    M.loft(mb, rows, "sleeve")
    rows = [(_section(wrist + along * at, up, side, rf, rs, 16, 2.2), v, skin)
            for at, rs, rf, v in _GAUNTLET]
    M.loft(mb, rows, "gauntlet")
    rows = [(_section(wrist + along * at, up, side, 1.55 + out, 1.45 + out, 16, 2.2), i / (len(_STRAP) - 1), skin)
            for i, (at, out) in enumerate(_STRAP)]
    M.loft(mb, rows, "glove_strap", smooth=40.0)
    mb.box(wrist - along * 0.57 + up * 1.80, (0.46, 0.10, 0.42), axes=(side, up, -along), rects={"*": "glove_metal"},
           joint=skin)


def right_arm(mb, sk, axis) -> None:
    """The right forearm and the fist closed round the grip axis."""
    elbow, wrist, grip = (sk.world[sk.index[n]] for n in ("arm_r", "hand_r", "staff"))
    arm, hand = sk.index["arm_r"], sk.index["hand_r"]
    frame = fist_frame(grip, axis, wrist)
    _forearm(mb, elbow, wrist, -frame.axes[:, 1], arm)
    _fist(mb, frame, (hand, hand, 1.0))


# ===========================================================================
# The left hand: open, the fingers a little curled
# ===========================================================================

# Palm rows as in _FIST_BACK, wrist to knuckles: (y, half thickness, half width, v).
_OPEN_PALM = ((-1.45, 0.85, 0.85, 0.0), (-1.05, 1.16, 1.16, 0.05), (-0.6, 1.26, 1.26, 0.11), (0.0, 1.10, 1.32, 0.20),
              (0.6, 0.90, 1.50, 0.32), (1.4, 0.80, 1.80, 0.52), (2.6, 0.72, 1.92, 0.78),
              (3.5, 0.60, 1.86, 0.92), (3.95, 0.36, 1.62, 1.0))
KNUCKLES_Y = 3.6
# (place across the hand, length, size) of the index, middle, ring and little finger.
_OPEN_FINGERS = ((1.33, 2.75, 1.0), (0.45, 3.0, 1.04), (-0.45, 2.8, 1.0), (-1.30, 2.25, 0.88))
_OPEN_BENDS = (30.0, 46.0, 62.0)      # of the three finger bones, from the palm's plane
_OPEN_THUMB = (((0.05, -0.30, 0.45), 0.55, 0.55, 0.0), ((0.05, 0.35, 1.02), 0.68, 0.68, 0.1),
               ((-0.05, 1.00, 1.70), 0.66, 0.66, 0.2), ((-0.35, 1.80, 2.32), 0.56, 0.56, 0.42),
               ((-0.60, 2.35, 2.55), 0.49, 0.50, 0.56),
               ((-0.85, 2.85, 2.66), 0.52, 0.50, 0.70), ((-1.10, 3.35, 2.68), 0.44, 0.45, 0.88))


def open_frame(elbow, wrist) -> _Frame:
    """The frame of the open left hand: the palm faces the screen centre, the thumb is up. y runs
    along the forearm, from the heel of the hand."""
    along = _unit(np.asarray(wrist, np.float64) - elbow)
    palm = np.array([-1.0, -0.2, 0.0])
    palm = _unit(palm - along * float(palm @ along))
    thumb = np.cross(along, palm)
    thumb = -thumb if thumb[1] < 0.0 else thumb
    return _Frame(np.asarray(wrist, np.float64) + along * 0.6, np.column_stack([-palm, along, thumb]))


def _open_finger(z: float, length: float, size: float) -> list:
    """The rings of an open finger (see _digit): each joint and the middle of each bone."""
    joints = [np.array([0.0, KNUCKLES_Y, z])]
    for bend in _OPEN_BENDS:
        a = math.radians(bend)
        joints.append(joints[-1] + np.array([-math.sin(a), math.cos(a), 0.0]) * (length / 3.0))
    k, p, d, tip = joints
    return [(q, thick * size, width * size, v) for q, thick, width, v in (
        (k - np.array([0.0, 0.6, 0.0]), 0.50, 0.48, 0.0), (k, 0.60, 0.49, 0.10), ((k + p) / 2, 0.49, 0.46, 0.27),
        (p, 0.54, 0.48, 0.42), ((p + d) / 2, 0.46, 0.45, 0.57), (d, 0.49, 0.46, 0.70),
        ((d + tip * 2) / 3, 0.42, 0.42, 0.9))]


def _open_hand(mb, frame: _Frame, skin) -> None:
    back = np.array([1.0, 0.0, 0.0])
    for z, length, size in _OPEN_FINGERS:
        _digit(mb, frame, _open_finger(z, length, size), lambda p: back, skin, "glove_finger")
    _digit(mb, frame, _OPEN_THUMB, lambda p: (0.6, 0.0, 0.8), skin, "glove_thumb")
    rows = [([frame.at(q) for q in _section((0.0, y, 0.0), back, np.array([0.0, 0.0, 1.0]), thick, width, 12)], v, skin)
            for y, thick, width, v in _OPEN_PALM]
    M.loft(mb, rows, "glove_open", tip=frame.at((0.0, 4.1, 0.0)))
    _back_plate(mb, frame, _OPEN_PLATE, back, np.array([0.0, 0.0, 1.0]), np.array([0.0, 1.0, 0.0]), skin)


def left_arm(mb, sk) -> None:
    """The left forearm (joint arm_l) and the open hand (hand_l). In the bind pose the right arm
    mirrored; clips bring it into view."""
    elbow, wrist = (sk.world[sk.index[n]] for n in ("arm_l", "hand_l"))
    arm, hand = sk.index["arm_l"], sk.index["hand_l"]
    frame = open_frame(elbow, wrist)
    _forearm(mb, elbow, wrist, frame.axes[:, 0], arm)
    _open_hand(mb, frame, (hand, hand, 1.0))


# ===========================================================================
# Paint
# ===========================================================================

def _leather(rng, u, colour, grain: float = 0.10):
    """Leather in `colour` with a soft mottle and fine grain."""
    h, w = u.shape
    mottle = N.fbm(rng, h, w, 5, 4)
    fine = N.spectral(rng, h, w, beta=0.6, fmin=0.15)
    return C.rgb(colour) * ((1.0 - grain + 2.0 * grain * mottle) * (1.0 + 0.03 * fine))[..., None]


def _times(img, factor):
    return img * np.asarray(factor)[..., None]


def _ridge(x, half: float):
    """A soft line at x = 0: 1 on it, gone at about twice `half`."""
    return np.exp(-(x / half) ** 2)


def _seam(img, across, along, half: float, pitch: float, thread, depth: float = 0.5):
    """A sewn seam: a dark groove where across = 0 and a dashed row of light stitches in it."""
    img = _times(img, 1.0 - depth * _ridge(across, half * 2.6))
    dash = C.smoothstep(half * 1.35, half * 0.65, np.abs(across)) * (((along / pitch) % 1.0) < 0.58)
    return C.lerp(img, C.rgb(thread), (0.8 * dash)[..., None])


def _pad(img, u, v, centre, size):
    """A raised pad (a knuckle): lighter, lit from the wrist side, a dark rim round it."""
    x, y = (u - centre[0]) / size[0], (v - centre[1]) / size[1]
    r = (np.abs(x) ** 2.6 + np.abs(y) ** 2.6) ** (1.0 / 2.6)
    lit = C.smoothstep(1.02, 0.86, r) * (0.24 - 0.16 * np.clip(y, -1.0, 1.0))
    return _times(img, (1.0 - 0.45 * _ridge(r - 1.06, 0.10)) * (1.0 + lit))


def _paint_digit(rng, u, v, palette, pads, creases, tip: float):
    """One finger: rounded shading (the sides fall into the gaps between the fingers), a pad on each
    knuckle, dark creases behind the joints, side seams and a reinforced tip."""
    side = np.abs(u - 0.5)
    outer = C.smoothstep(0.34, 0.12, side)
    cap = C.smoothstep(tip - 0.01, tip + 0.01, v)[..., None]
    img = C.lerp(_leather(rng, u, palette["glove"]), _leather(rng, u, palette["glove_dark"]), cap)
    img = _times(img, 1.16 - 0.66 * C.smoothstep(0.03, 0.30, side))
    img = _times(img, 1.0 - 0.3 * C.smoothstep(0.08, 0.0, v))                  # it dips under the palm
    for at in creases:
        img = _times(img, 1.0 - 0.42 * _ridge(v - at, 0.022) * outer + 0.16 * _ridge(v - at - 0.05, 0.02) * outer)
    for at, half in pads:
        img = _pad(img, u, v, (0.5, at), (0.135, half))
    img = _seam(img, side - 0.22, v, 0.008, 0.032, palette["stitch"], depth=0.35)
    return _seam(img, v - tip, u, 0.005, 0.07, palette["stitch"])


def _across(u, thick: float, width: float):
    """Inches from the middle of the back of a 12-sided hand section, per texel (the palm mirrors it)."""
    zero, out, side = np.zeros(3), np.array([1.0, 0.0, 0.0]), np.array([0.0, 1.0, 0.0])
    loop = _section(zero, out, side, thick, width, 12)
    return np.interp(u, M.around(loop), [p[1] for p in loop + loop[:1]])


def _paint_back(rng, u, palette, y, z, plate, knuckle_y: float):
    """The back and the palm of a hand from the texels' places in its frame, in inches: y toward the
    knuckles, z toward the thumb side. `plate` = (y, z, half size along y, half size along z). An
    inlay in the trim colour frames the plate, sewn rays run from it to between the knuckles, a
    dark gusset joins the thumb and the palm is dark."""
    back = C.smoothstep(0.31, 0.29, np.abs(u - 0.5))
    py, pz, hy, hz = plate
    img = _times(_leather(rng, u, palette["glove"]), 1.14 - 0.34 * C.smoothstep(0.5, 2.3, np.hypot(y - py, z - pz)))
    r = (np.abs((y - py) / hy) ** 3.4 + np.abs((z - pz) / hz) ** 3.4) ** (1.0 / 3.4)
    inlay = C.smoothstep(1.34, 1.31, r)
    img = C.lerp(img, _leather(rng, u, palette["glove_trim"]), inlay[..., None])
    img = _seam(img, r - 1.38, np.arctan2(y - py, z - pz), 0.030, 0.10, palette["stitch"], depth=0.45)
    img = _times(img, 1.0 - 0.5 * C.smoothstep(1.16, 0.98, r))
    places = [f[0] for f in _FIST_FINGERS]
    for a, b in zip(places, places[1:]):                                       # rays between the knuckles
        gap = (a + b) / 2.0
        s = np.clip((y - py - hy) / (knuckle_y - py - hy), 0.0, 1.0)
        on = (y > py + 1.42 * hy) & (y < knuckle_y - 0.1)
        img = _seam(img, np.where(on, z - (pz + (gap - pz) * (0.5 + 0.5 * s)), 9.0), y, 0.030, 0.13, palette["stitch"])
    for at in places:                                                         # the leather rises to each knuckle
        ring = np.hypot(y - knuckle_y, (z - at) * 1.05)
        img = _times(img, 1.0 - 0.38 * _ridge(ring - 0.60, 0.10) * (y < knuckle_y + 0.2))
    return C.lerp(_paint_palm(rng, u, palette, y, z, knuckle_y), img, back[..., None])


def _paint_palm(rng, u, palette, y, z, knuckle_y: float):
    """The palm: dark leather, a lighter worn pad under the fingers and one under the thumb."""
    img = _leather(rng, u, palette["glove_dark"]) * 0.92
    for cy, cz, ry, rz in ((knuckle_y - 0.55, -0.1, 0.42, 1.35), (knuckle_y - 2.3, 0.75, 0.85, 0.62)):
        r = (np.abs((y - cy) / ry) ** 2.6 + np.abs((z - cz) / rz) ** 2.6) ** (1.0 / 2.6)
        img = _times(img, 1.0 + 0.30 * C.smoothstep(1.02, 0.9, r) - 0.35 * _ridge(r - 1.06, 0.07))
    return img


def _paint_fist(rng, u, v, palette):
    z = np.interp(v, [row[5] for row in _FIST_BACK], [row[0] for row in _FIST_BACK])
    y = _across(u, 0.68, 1.36)
    _, py, pz = _FIST_PLATE
    img = _paint_back(rng, u, palette, y, z, (py, pz, _PLATE[0][1], _PLATE[0][2]), 1.28)
    img = _times(img, 1.0 - 0.4 * C.smoothstep(-1.6, -2.3, z))                 # under the cuff
    return _seam(img, np.where(np.abs(u - 0.5) < 0.31, y + 1.10, 9.0), z, 0.030, 0.13, palette["stitch"])


def _paint_open(rng, u, v, palette):
    y = np.interp(v, [row[3] for row in _OPEN_PALM], [row[0] for row in _OPEN_PALM])
    z = _across(u, 0.75, 1.88)
    _, py, pz = _OPEN_PLATE
    img = _paint_back(rng, u, palette, y, z, (py, pz, _PLATE[0][2], _PLATE[0][1]), KNUCKLES_Y)
    return _times(img, 1.0 - 0.4 * C.smoothstep(0.5, -0.3, y))


def _paint_gauntlet(rng, u, v, palette):
    """The cuff: a bound rim, a band of lozenges under it, darts down its panels, folds at the wrist."""
    img = _times(_leather(rng, u, palette["glove"]), 0.78 + 0.36 * C.smoothstep(1.0, 0.15, v))
    panel = ((u * 8.0) % 1.0) - 0.5
    img = _times(img, 1.0 - 0.18 * np.abs(panel) * 2.0)
    img = _seam(img, np.where(v > 0.36, 0.5 - np.abs(panel), 1.0), v, 0.028, 0.03, palette["stitch"], depth=0.4)
    trim = _leather(rng, u, palette["glove_trim"])
    band = C.smoothstep(0.345, 0.335, v) * C.smoothstep(0.155, 0.165, v)
    img = C.lerp(img, trim * 0.62, band[..., None])
    lozenge = np.abs(((u * 16.0) % 1.0) - 0.5) * 2.0 + np.abs(v - 0.25) / 0.065
    img = C.lerp(img, C.rgb(palette["glove_metal"]), (0.9 * C.smoothstep(1.05, 0.9, lozenge))[..., None])
    rim = C.smoothstep(0.15, 0.14, v)
    img = C.lerp(img, _times(trim, 1.12 - 1.6 * np.abs(v - 0.075)), rim[..., None])
    for at in (0.15, 0.35):
        img = _seam(img, v - at, u, 0.007, 1.0 / 64.0, palette["stitch"])
    wave = np.sin(v * 60.0 + 1.3 * np.sin(u * 25.1) + 0.8 * np.sin(u * 12.6 + 2.0))
    return _times(img, 1.0 + 0.13 * wave * C.smoothstep(0.62, 0.8, v))


def _paint_strap(rng, u, v, palette):
    """The wrist strap: light edges, a stitched border and the holes beside the buckle."""
    img = _times(_leather(rng, u, palette["glove_dark"]), 0.85 + 0.45 * C.smoothstep(0.32, 0.5, np.abs(v - 0.5)))
    img = _seam(img, np.abs(v - 0.5) - 0.3, u, 0.025, 1.0 / 32.0, palette["stitch"], depth=0.3)
    for k in range(3):
        hole = np.hypot((u - 0.60 - 0.035 * k) * 4.0, v - 0.5)
        img = _times(img, 1.0 - 0.7 * C.smoothstep(0.075, 0.05, hole))
    return img


def _paint_plate(rng, u, v, palette):
    """The plate: a bright bevel, an engraved ring round the gem and rays to the edge."""
    x, y = (u - 0.5) * 2.0, (v - 0.5) * 2.0
    r = (np.abs(x) ** 3.4 + np.abs(y) ** 3.4) ** (1.0 / 3.4)
    img = T._metal(rng, *u.shape, palette["glove_metal"])
    img = _times(img, 0.92 + 0.42 * C.smoothstep(0.74, 0.84, r) * C.smoothstep(1.0, 0.9, r) - 0.16 * y)
    img = _times(img, 1.0 - 0.55 * _ridge(r - 0.74, 0.035))
    d, a = np.hypot(x, y), np.arctan2(y, x)
    rays = _ridge(np.abs(np.sin(a * 4.0)) * d, 0.055) * C.smoothstep(0.44, 0.5, d) * C.smoothstep(0.72, 0.66, r)
    return _times(img, (1.0 - 0.5 * rays) * (1.0 - 0.65 * _ridge(d - 0.42, 0.045)))


def _paint_gem(_rng, u, v, palette):
    """The gem, rim (v = 0) to top: a deep rim, a bright heart, facets."""
    facet = np.abs(((u * 8.0) % 1.0) - 0.5)
    tone = np.clip(0.30 + 0.62 * v - 0.25 * facet, 0.0, 1.0)
    colour = palette["glove_gem"]
    return C.ramp(tone, [(0.0, tuple(int(c * 0.25) for c in colour)), (0.6, colour),
                         (1.0, tuple(int(c + (255 - c) * 0.7) for c in colour))])


def _paint_buckle(rng, u, v, palette):
    """The buckle from above: a frame round the dark strap, the prong across it."""
    x, y = np.abs(u - 0.5) * 2.0, np.abs(v - 0.5) * 2.0
    edge = np.maximum(x, y)
    metal = _times(T._metal(rng, *u.shape, palette["glove_metal"]), 1.15 - 0.3 * _ridge(edge - 0.8, 0.2))
    strap = _leather(rng, u, palette["glove_dark"]) * 0.7
    inside = C.smoothstep(0.62, 0.56, edge) * (1.0 - C.smoothstep(0.17, 0.12, y))
    return C.lerp(metal, strap, inside[..., None])


def paint(img, palette: dict, rng) -> None:
    """Paints the glove rects of a viewmodel atlas image (at the painting resolution)."""
    def put(name, painter, *args):
        rect = L.VSTAFF[name]
        u, v = T._uv(rect)
        T._paint(img, rect, np.clip(painter(rng, u, v, palette, *args), 0.0, 1.0))

    put("glove_back", _paint_fist)
    put("glove_open", _paint_open)
    put("glove_finger", _paint_digit, ((0.10, 0.07), (0.42, 0.06), (0.70, 0.045)), (0.25, 0.55), 0.80)
    put("glove_thumb", _paint_digit, ((0.38, 0.08), (0.69, 0.055)), (0.24, 0.54), 0.80)
    put("gauntlet", _paint_gauntlet)
    put("glove_strap", _paint_strap)
    put("glove_plate", _paint_plate)
    put("glove_gem", _paint_gem)
    put("glove_metal", _paint_buckle)
