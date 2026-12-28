"""The gloved hands of the roster characters: a fist round the focus (right) or a relaxed open hand (left) with a
flared cuff. `add` builds the glove (Figure.hand calls it), `paint` paints its atlas rect in the character's
`Look`."""

import math
from dataclasses import dataclass

import numpy as np

from .. import models as M
from ..mesh import _ortho_frame, spline
from . import paint as P

WRIST, KNUCKLES = 0.22, 0.56
FINGERS, THUMB = 0.68, 0.78

SHOULDER_Y = 58.0
GRIP = (31.7, -0.6)  # x, y of the shaft in the fist

# Palm rows, wrist to knuckles: (x, y, half thickness, half width, v, highest LOD that keeps the row).
_PALM = ((27.9, 0.0, 0.80, 1.02, WRIST, 1), (28.9, 0.02, 0.92, 1.36, 0.28, 1), (30.2, 0.05, 0.84, 1.72, 0.40, 0),
         (31.5, 0.05, 0.72, 1.80, 0.52, 1), (32.2, 0.02, 0.46, 1.62, KNUCKLES, 0))
# The mittens of LOD 2, the cuff's rim included: (x, y, half thickness, half width, v).
_MITTEN = {"open": ((28.4, 0.0, 0.95, 1.25, WRIST), (31.5, 0.0, 0.85, 1.80, 0.54), (34.4, -0.75, 0.50, 1.40, 1.0)),
           "grip": ((28.4, 0.0, 0.95, 1.25, WRIST), (31.6, -0.3, 1.35, 1.80, 0.54), (33.2, -0.8, 1.10, 1.65, 0.8))}
# The four fingers are one part with a groove between each two. A row runs from the knuckles to the tips: (x, y,
# direction the nails face in degrees from up toward forward, half thickness, half width of all four, v).
_OPEN_ROWS = ((31.3, 0.06, 0.0, 0.56, 1.74, KNUCKLES), (32.7, -0.04, 12.0, 0.58, 1.76, 0.70),
              (33.8, -0.42, 28.0, 0.50, 1.66, 0.84), (34.7, -1.00, 44.0, 0.36, 1.50, 1.0))
_REACH = (0.0, 0.22, 0.05, -0.40)  # how much further than the row each open finger tip reaches, index first


def _curled(degrees: float, radius: float, thick: float, width: float, v: float) -> tuple:
    """A row of the closed fingers at an angle round the grip (0 = above it, 90 = beyond it)."""
    a = math.radians(degrees)
    return (GRIP[0] + radius * math.sin(a), GRIP[1] + radius * math.cos(a), degrees, thick, width, v)


_GRIP_ROWS = (_curled(12, 1.06, 0.46, 1.72, KNUCKLES), _curled(48, 1.28, 0.60, 1.80, 0.64),
              _curled(98, 1.12, 0.54, 1.78, 0.75), _curled(150, 1.10, 0.54, 1.74, 0.87),
              _curled(208, 1.02, 0.46, 1.62, 1.0))
_ROWS = {"open": _OPEN_ROWS, "grip": _GRIP_ROWS}
# The thumb: (x, y, z, radius) from the heel of the hand; closed, it goes round the shaft and lies over the fingers.
_THUMBS = {"open": ((29.1, -0.20, 1.00, 0.52), (30.3, -0.50, 1.95, 0.55), (31.6, -0.80, 2.40, 0.50),
                    (32.7, -1.10, 2.35, 0.36)),
           "grip": ((29.2, -0.30, 1.05, 0.52), (30.2, -1.05, 1.95, 0.56), (31.5, -1.90, 1.95, 0.52),
                    (32.7, -2.20, 1.20, 0.50), (33.3, -1.75, 0.45, 0.38))}


@dataclass(frozen=True)
class Cut:
    """The shape of a cuff: where its rim lies along the arm (x) and how far it stands off the arm there, in inches."""
    top: float = 25.4
    flare: float = 0.62


def _oval(fig, side: str, x: float, y: float, thick: float, width: float, z: float = 0.0, square: float = 2.6) -> list:
    """A rounded-square loop across the arm, from the palm side round by the thumb: u = 0.5 on the back."""
    n = 18 if getattr(fig, "smooth", False) and fig.lod == 0 else fig.pick(8, 6, 4)
    sgn = 1.0 if side == "l" else -1.0
    pts = []
    for k in range(n):
        a = math.pi + 2.0 * math.pi * k / n
        c, s = (math.copysign(abs(f) ** (2.0 / square), f) for f in (math.cos(a), math.sin(a)))
        pts.append(np.array([sgn * x, SHOULDER_Y + y + thick * c, z - width * s]))
    return pts


def _denser(fig, rows: list) -> list:
    """Loops with one more between each two, on splines (near by)."""
    if fig.lod or not getattr(fig, "smooth", False):
        return rows
    loops = spline([np.array(points) for points, _, _ in rows], 2)
    vs = spline([[v] for _, v, _ in rows], 2)[:, 0]
    return [(list(loop), float(v), rows[min((i + 1) // 2, len(rows) - 1)][2]) for i,
            (loop, v) in enumerate(zip(loops, vs))]


def _palm(fig, side: str) -> None:
    hand = fig.skin(f"hand_{side}")
    rows = [(_oval(fig, side, x, y, thick, width), v, hand) for x, y, thick, width, v, keep in _PALM if keep >= fig.lod]
    rows = _denser(fig, rows)
    x, y = _PALM[-1][:2]
    tip = np.array([math.copysign(x + 0.15, rows[-1][0][0][0]), SHOULDER_Y + y, 0.0])
    M.loft(fig.mb, rows, "hand", tip=tip, smooth=60.0)


def _finger_row(fig, sgn: float, row, reach) -> list:
    """One loop round the four fingers: the outside from the index finger to the little one, then the inside."""
    x, y, facing, thick, width, _ = row
    a = math.radians(facing)
    up = np.array([sgn * math.sin(a), math.cos(a), 0.0])
    along = np.array([sgn * math.cos(a), -math.sin(a), 0.0])
    centre = np.array([sgn * x, SHOULDER_Y + y, 0.0])
    side = np.array([0.0, 0.0, 1.0])

    def at(across: float, out: float, ahead: float = 0.0) -> np.ndarray:
        return centre + side * (width * across) + up * (thick * out) + along * ahead
    inside = [at(-1.0, -0.8), at(1.0, -0.8)]
    if fig.lod > 0:
        return [at(1.0, 0.9), at(-1.0, 0.9), at(-1.0, 0.9)] + inside + [at(1.0, 0.9)]
    outside = [at(1.0, 0.25, reach[0])]
    for k in range(4):
        outside.append(at(0.75 - 0.5 * k, 1.0, reach[k]))
        if k < 3:
            outside.append(at(0.5 - 0.5 * k, 0.42, (reach[k] + reach[k + 1]) / 2.0 - 0.1))
    outside.append(at(-1.0, 0.25, reach[3]))
    return outside + [outside[-1]] + inside + [outside[0]]


_FINGER_SIZE = (0.94, 1.0, 0.97, 0.82)    # thickness of the four, index first


def _single_fingers(fig, side: str, pose: str) -> None:
    """Near by each finger is a tube of its own, so an ink line runs between every two."""
    sgn = 1.0 if side == "l" else -1.0
    hand = fig.skin(f"hand_{side}")
    rows = _ROWS[pose]
    tips = _REACH if pose == "open" else (0.0, 0.05, 0.02, -0.12)
    for k, size in enumerate(_FINGER_SIZE):
        table = []
        for i, (x, y, facing, thick, width, v) in enumerate(rows):
            share, a = i / (len(rows) - 1), math.radians(facing)
            reach = tips[k] * share ** 2
            radius = 0.27 * width * size * (1.0 - 0.18 * share)
            table.append((sgn * (x + reach * math.cos(a)), SHOULDER_Y + y - reach * math.sin(a),
                          width * (0.75 - 0.5 * k), radius, min(radius * 1.05, thick * 0.95), v, facing))
        table = spline(table, 3)
        loops = []
        for x, y, z, across, deep, v, facing in table:
            a = math.radians(facing)
            up, across_dir = np.array([sgn * math.sin(a), math.cos(a), 0.0]), np.array([0.0, 0.0, 1.0])
            turns = [2.0 * math.pi * j / 8 for j in range(8)]
            loops.append(([np.array([x, y, z]) - across_dir * across * math.sin(t) - up * deep * math.cos(t)
                           for t in turns], v, hand))
        x, y, z, across, deep, _, facing = table[-1]
        a = math.radians(facing)
        tip = np.array([x + sgn * deep * 0.8 * math.cos(a), y - deep * 0.8 * math.sin(a), z])
        first = 0.01 + (FINGERS - 0.02) * k / 4.0
        u = [first + (FINGERS - 0.02) / 4.0 * j / 8 for j in range(9)]
        M.loft(fig.mb, loops, "hand", u=u, tip=tip, smooth=75.0)


def _fingers(fig, side: str, pose: str) -> None:
    if fig.lod == 0 and getattr(fig, "smooth", False):
        _single_fingers(fig, side, pose)
        return
    sgn = 1.0 if side == "l" else -1.0
    hand = fig.skin(f"hand_{side}")
    rows = _ROWS[pose] if fig.lod == 0 else _ROWS[pose][::2] if pose == "grip" else _ROWS[pose][:1] + _ROWS[pose][2:]
    tips = _REACH if pose == "open" else (0.0,) * 4
    loops = []
    for row in rows:
        share = (row[5] - KNUCKLES) / (1.0 - KNUCKLES)
        loops.append((_finger_row(fig, sgn, row, [r * share ** 2 for r in tips]), row[5], hand))
    outer = len(loops[0][0]) - 4  # points on the outside
    dark = (FINGERS + THUMB) / 2.0
    u = [0.01 + (FINGERS - 0.02) * k / (outer - 1) for k in range(outer)] + [dark] * 4 + [0.01]
    last = rows[-1]
    a = math.radians(last[2])
    tip = np.array([sgn * (last[0] + 0.22 * math.cos(a)), SHOULDER_Y + last[1] - 0.22 * math.sin(a), 0.0])
    M.loft(fig.mb, loops, "hand", u=u, tip=tip, smooth=58.0)


def _thumb(fig, side: str, pose: str) -> None:
    """A tube along the thumb's joints, closed at the tip."""
    sgn = 1.0 if side == "l" else -1.0
    path = _THUMBS[pose] if fig.lod == 0 else _THUMBS[pose][:1] + _THUMBS[pose][-2:]
    if fig.lod == 0 and getattr(fig, "smooth", False):
        path = [tuple(row) for row in spline(path, 3)]
    pts = [np.array([sgn * x, SHOULDER_Y + y, z]) for x, y, z, _ in path]
    n = 8 if getattr(fig, "smooth", False) and fig.lod == 0 else fig.pick(6, 4, 4)
    rows, front = [], np.array([0.0, 0.0, -1.0])
    for i, p in enumerate(pts):
        _, front, across = _ortho_frame(pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)], front)
        angles = [2.0 * math.pi * k / n for k in range(n)]
        loop = [p + path[i][3] * (across * math.sin(a) - front * math.cos(a)) for a in angles]
        rows.append((loop, KNUCKLES + 0.01 + (0.98 - KNUCKLES) * i / (len(pts) - 1), fig.skin(f"hand_{side}")))
    u = [THUMB + 0.01 + (0.98 - THUMB) * k / n for k in range(n + 1)]
    M.loft(fig.mb, rows, "hand", u=u, tip=pts[-1], smooth=70.0)


def _cuff(fig, side: str, cut: Cut) -> None:
    """The cuff: from a lip on the hand back over the wrist to the flared rim, which folds in to the arm."""
    fore, wrist = fig.skin(f"forearm_{side}"), fig.skin(f"forearm_{side}", f"hand_{side}", 0.5)
    middle = (cut.top + 28.8) / 2.0
    rows = []
    for x, off, v, skin, keep in ((29.0, 0.2, WRIST, wrist, 1), (middle, 0.24 + 0.3 * cut.flare, 0.12, fore, 0),
                                  (cut.top, cut.flare, 0.0, fore, 1), (cut.top + 0.5, 0.02, 0.0, fore, 1)):
        if keep >= fig.lod:
            across, deep, z = fig.radius(f"arm_{side}", x)
            rows.append((_oval(fig, side, x, 0.0, across + off, deep + off, z, square=2.1), v, skin))
    M.loft(fig.mb, rows, "hand", smooth=50.0)


def _mitten(fig, side: str, pose: str, cut: Cut) -> None:
    """The far hand: cuff, palm and fingers in one tube."""
    across, deep, z = fig.radius(f"arm_{side}", cut.top)
    fore, hand = fig.skin(f"forearm_{side}"), fig.skin(f"hand_{side}")
    wide = 1.2  # four corners: the arm must not show between them
    rows = [(_oval(fig, side, cut.top, 0.0, wide * (across + cut.flare), wide * (deep + cut.flare), z), 0.02, fore)]
    rows += [(_oval(fig, side, x, y, thick, width), v, hand) for x, y, thick, width, v in _MITTEN[pose]]
    x, y = _MITTEN[pose][-1][:2]
    tip = np.array([math.copysign(x + 0.2, rows[0][0][0][0]), SHOULDER_Y + y, 0.0])
    M.loft(fig.mb, rows, "hand", tip=tip, smooth=70.0)


def add(fig, side: str, pose: str, cut: Cut) -> None:
    """Adds the gloved hand of a side to a figure (kit.Figure.hand)."""
    if fig.lod == 2:
        _mitten(fig, side, pose, cut)
        return
    _cuff(fig, side, cut)
    _palm(fig, side)
    _fingers(fig, side, pose)
    _thumb(fig, side, pose)


STYLES = ("leather", "silk", "plate", "wraps")


@dataclass(frozen=True)
class Look:
    """The materials of a pair of gloves. Colours are (r, g, b); None leaves the part out."""
    leather: tuple                    # the glove itself (or its plates, or its bandages)
    shade: tuple                      # its shadow tone: the palm, the grooves, the creases
    light: tuple                      # raised knuckles and edges
    trim: tuple                       # the rim of the cuff
    plate: tuple | None = None        # the plate or patch on the back of the hand
    gem: tuple | None = None          # a stone in the plate
    buckle: tuple | None = None       # a strap round the wrist with a buckle in this colour
    seam: tuple | None = None         # stitches down the back of the hand
    style: str = "leather"            # leather: padded; silk: thin, plain fingers; plate: lames; wraps: bandages
    team: bool = False                # the rim in the team colour
    spec: float = 0.08


def _line(x, at: float, half: float):
    return P.band(np.abs(x - at), 0.0, half)


def _paint_cuff(img, u, v, look: Look):
    """Rim, seam, panels and the wrist strap."""
    t = v / WRIST
    on = P.band(v, 0.0, WRIST)
    img = P.mix(img, look.shade, on * P.band(np.abs(u - 0.5), 0.33, 0.51))
    img = P.mix(img, look.shade, on * P.band(t, 0.40, 0.72) * _line((u * 6.0) % 1.0, 0.5, 0.06))
    if look.buckle:
        strap = P.band(t, 0.70, 0.96)
        img = P.mix(img, P.shade(look.shade), on * strap)
        img = P.mix(img, look.buckle, on * strap * _line(u, 0.5, 0.075))
        img = P.mix(img, P.shade(look.shade), P.band(t, 0.78, 0.88) * _line(u, 0.5, 0.04))
    img = P.mix(img, look.trim, on * P.band(t, 0.0, 0.32))
    return P.mix(img, P.shade(look.shade), on * P.band(t, 0.32, 0.40))


def _paint_back(img, u, v, look: Look):
    """The dark palm, sewn rays to the knuckles and the plate with its stone."""
    t = (v - WRIST) / (KNUCKLES - WRIST)
    on = P.band(v, WRIST, KNUCKLES)
    across = np.abs(u - 0.5)
    img = P.mix(img, look.shade, on * np.maximum(P.band(across, 0.26, 0.51), P.band(t, 0.0, 0.12)))
    if look.seam:
        for ray in (-0.5, 0.0, 0.5):
            img = P.mix(img, look.seam, on * P.band(t, 0.62, 0.96) * _line(u, 0.5 + ray * (0.10 + 0.13 * t), 0.008))
    if look.plate:
        r = np.maximum(across / 0.135, np.abs(t - 0.46) / 0.32)
        r = np.maximum(r, (across / 0.135 + np.abs(t - 0.46) / 0.32) / 1.5)
        img = P.mix(img, P.shade(look.shade), on * (r < 1.16))
        img = P.mix(img, look.plate, on * (r < 1.0))
        img = P.mix(img, P.shade(look.plate), on * (r < 1.0) * (t > 0.58))
    if look.gem:
        img = P.mix(img, P.shade(look.gem, 0.5), _stone(u, v, 1.3))
        img = P.mix(img, look.gem, _stone(u, v, 1.0))
    return img


def _stone(u, v, size: float):
    t = (v - WRIST) / (KNUCKLES - WRIST)
    return (np.hypot((u - 0.5) / 0.05, (t - 0.46) / 0.15) < size).astype(np.float32)


def _digits(u):
    """Per texel of the finger area: -1..1 across its finger (or the thumb)."""
    fingers = ((u / FINGERS * 4.0) % 1.0) * 2.0 - 1.0
    return np.where(u < FINGERS, fingers, (u - (THUMB + 1.0) / 2.0) / ((1.0 - THUMB) / 2.0))


def _paint_fingers(img, u, v, look: Look):
    """The dark insides of the fingers, a small raised pad on each joint and the creases of the knuckles."""
    t = (v - KNUCKLES) / (1.0 - KNUCKLES)
    on = P.band(v, KNUCKLES, 1.01)
    x = np.abs(_digits(u))
    img = P.mix(img, look.shade, on * P.band(x, 0.66, 1.01))
    pads = look.style in ("leather", "plate")
    for at in (0.16, 0.50):
        if pads:
            pad = np.hypot(x / 0.44, (t - at) / 0.085) < 1.0
            img = P.mix(img, look.light, on * pad)
        img = P.mix(img, P.shade(look.shade), on * _line(t + 0.05 * x * x, at + 0.13, 0.012) * (x < 0.7))
    if look.style == "leather":
        img = P.mix(img, look.shade, on * P.band(t + 0.06 * x * x, 0.86, 1.2))  # reinforced tips
        img = P.mix(img, P.shade(look.shade), on * _line(t + 0.06 * x * x, 0.86, 0.012))
    return P.mix(img, P.shade(look.shade), on * P.band(u, FINGERS, THUMB))


def _paint_wraps(img, u, v, look: Look):
    """Bandages wound round the whole hand: overlapping turns, each with a shadow under its edge."""
    turn = (v * 13.0 + 0.6 * u) % 1.0
    img = P.mix(img, look.light, P.band(turn, 0.18, 0.42))
    return P.mix(img, look.shade, P.band(turn, 0.0, 0.18))


def picture(u, v, look: Look):
    """The glove's colours over the rect 'hand'; u, v = its texture coordinates (0..1)."""
    if look.style not in STYLES:
        raise ValueError(f"glove style '{look.style}' ({', '.join(STYLES)})")
    img = P.flat(u, look.leather)
    if look.style == "wraps":
        img = _paint_wraps(img, u, v, look)
    for part in (_paint_cuff, _paint_back, _paint_fingers):
        img = part(img, u, v, look)
    return img


def paint(canvas: P.Canvas, look: Look) -> None:
    """Paints the rect 'hand' as a glove."""
    u, v = canvas.uv("hand")
    canvas.put("hand", picture(u, v, look), spec=look.spec)
    if look.gem:
        canvas.set_glow("hand", _stone(u, v, 1.0), 0.7)
    if look.team:
        canvas.set_team("hand", P.band(v, 0.0, 0.32 * WRIST))
