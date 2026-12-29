"""Void Lance, the Arcane sniper: a long slotted lance of black metal whose head is a pair of crescent jaws, and between
them a black hole with its bright rim and its whirl of light. A collar on the haft cocks it: the jaws open, the hole
is thrown out, another is let in, the jaws bite shut. Heavy, slow to move and slow to stop."""

import math

import numpy as np

from .. import models as M, quat as Q
from . import kit as K, motion as V, paint as X

NAME = "v_void_lance"
CAST_INTERVAL = 1.5        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 3.6     # length the recharge clip is authored at
IDLE_SECONDS = 4.0
INSPECT_SECONDS = 4.4
LEFT_HAND = True
WORLD_REACH = 14.0
WORLD_SCALE = 1.2

# Distances along the grip axis from the grip point G (inches).
COLLAR = 5.15              # the cocking collar's middle ...
STROKE = 1.35              # ... and how far it is drawn back
YOKE = (6.2, 8.2)          # the block that carries the jaws
HINGE = (7.3, 0.55)        # where the jaws are hinged, and how far from the axis
CORE = 11.7                # the black hole
CORE_R = 0.86
TIP = 19.6
# A jaw: (distance along the axis, distance from it, half width).
JAW = ((6.9, 0.55, 0.42), (8.5, 1.62, 0.60), (10.2, 2.24, 0.60), (12.0, 2.30, 0.54), (13.9, 1.84, 0.44),
       (15.8, 1.20, 0.35), (17.6, 0.74, 0.25), (TIP, 0.40, 0.0))
SIDES = (("r", 1.0), ("l", -1.0))

_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))
_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)


def _radial(az: float) -> np.ndarray:
    a = math.radians(az)
    return _UP * math.cos(a) + _SIDE * math.sin(a)


def _on(along: float, out: float = 0.0, az: float = 0.0) -> np.ndarray:
    return _G + _D * along + _radial(az) * out


_WHIRL = Q.normalize(_UP * 0.85 - _D * 0.15 + _SIDE * 0.45)    # the axis of the whirl: a leaning band to the eye
_TO_EYE = -Q.normalize(_on(CORE))
JOINTS = [("collar", "staff", tuple(_on(COLLAR))), ("core", "staff", tuple(_on(CORE))),
          ("rim", "core", tuple(_on(CORE))), ("whirl", "core", tuple(_on(CORE))), ("debris", "core", tuple(_on(CORE))),
          *[(f"jaw_{name}", "staff", tuple(_on(HINGE[0]) + _SIDE * sign * HINGE[1])) for name, sign in SIDES]]

RECTS = {
    "haft": (0, 512, 256, 256),      # slits of light between the ribs, the head's end at the top
    "yoke": (256, 512, 256, 128),    # the block: a ring of phases of the moon
    "collar": (256, 640, 256, 64),   # the collar: chevrons that point ahead
    "jaw": (0, 768, 128, 256),       # a jaw, point at the top, its inner edge at u = 0
    "streak": (448, 704, 64, 128),   # a streak of the whirl
}

VOID = X.Tone((38, 32, 54), dark=(23, 18, 36), light=(112, 98, 164), pen=(9, 6, 16))
STEEL = X.Tone((176, 166, 214), dark=(104, 92, 156), light=(240, 234, 255), pen=(38, 26, 70))
DEEP, VIOLET, PALE, WHITE = (92, 26, 214), (166, 92, 255), (222, 186, 255), (255, 255, 255)

PALETTE = {
    "wood": VOID, "wrap": X.Tone((66, 48, 104)), "metal": VOID, "trim": STEEL,
    "crystal": X.Gem(DEEP, VIOLET, (246, 234, 255)),
    "sleeve": X.Tone((44, 36, 62)), "glove": X.Tone((84, 72, 112)), "glove_trim": X.Tone((110, 44, 196)),
    "glove_metal": STEEL, "glove_gem": X.Gem(DEEP, VIOLET, WHITE), "stitch": (190, 156, 240),
    "ink": (26, 14, 44), "ink_glow": (138, 82, 232), "dark": (6, 3, 12),
}


def _haft(s) -> None:
    """An eight-sided bar of black metal, four ribs above the hand with light between them, a crescent for a
    counterweight."""
    s.lathe([(-21.0, 0.62), (-12.0, 0.70), (-3.0, 0.62), (2.9, 0.58)], "wood", sides=8, smooth=K.CRISP)
    s.wrap(-2.9, 2.5, 0.62)
    s.lathe([(2.34, 0.62), (2.42, 0.90), (2.60, 0.95), (2.76, 0.90), (2.88, 0.72), (3.0, 0.60)], "trim", sides=20)
    s.lathe([(2.9, 0.54), (3.0, 0.54), (YOKE[0] + 0.1, 0.56)], "haft", sides=16)
    for k in range(4):
        out = s.radial(90.0 * k + 45.0)
        s.box(s.at((3.0 + YOKE[0]) / 2.0) + out * 0.58, (0.13, (YOKE[0] - 3.0) / 2.0, 0.13), "metal", "staff",
              axes=(np.cross(s.rig.d, out), s.rig.d, out))
    s.lathe([(-22.6, 0.0), (-21.9, 0.72), (-21.2, 0.88), (-20.6, 0.66)], "trim", sides=12)
    for sign in (1.0, -1.0):
        side = s.rig.side * sign
        moon = [s.at(-20.9) + side * 0.5, s.at(-20.6) + side * 1.5, s.at(-21.8) + side * 2.2, s.at(-23.6) + side * 1.9,
                s.at(-25.0) + side * 0.9]
        s.blade(moon, [0.30, 0.42, 0.40, 0.26, 0.0], 0.26, "metal", face=s.rig.up)
    s.cut(s.at(-23.6), -s.rig.d, 0.34, 3.4, "trim", sides=4, waist=0.2, crown=0.35)


def _collar(s) -> None:
    """The cocking collar on its joint: a sleeve with chevrons between two flanges, a spur on each side for the hand."""
    lo, hi = COLLAR - 0.62, COLLAR + 0.62
    s.lathe([(lo, 0.86), (hi, 0.86)], "collar", "collar", sides=20)
    for at, r in ((lo, 1.00), (hi, 1.06)):
        s.lathe([(at - 0.13, 0.70), (at - 0.10, r), (at + 0.10, r), (at + 0.13, 0.70)], "trim", "collar", sides=20,
                smooth=K.CRISP)
    for az in (90.0, 270.0):
        path = [s.at(hi, 0.90, az), s.at(hi - 0.05, 1.45, az), s.at(hi - 0.55, 1.90, az)]
        s.blade(path, [0.24, 0.20, 0.0], 0.20, "trim", "collar", face=s.rig.d)


def _yoke(s) -> None:
    """The block of black metal that carries the jaws, a steel lip at each end, a dark mouth."""
    lo, hi = YOKE
    s.lathe([(lo, 0.62), (lo + 0.22, 0.96), (lo + 0.9, 1.12), (lo + 1.5, 1.04), (hi, 0.78)], "yoke", sides=24)
    s.lathe([(lo - 0.10, 0.60), (lo - 0.04, 0.84), (lo + 0.12, 0.90), (lo + 0.24, 0.74)], "trim", sides=20)
    s.lathe([(hi - 0.10, 0.76), (hi - 0.02, 0.92), (hi + 0.12, 0.90), (hi + 0.16, 0.68)], "trim", sides=20)
    s.lathe([(hi + 0.14, 0.70), (hi - 0.4, 0.46), (hi - 0.45, 0.0)], "glow", sides=16)


def _jaw(s, name: str, sign: float) -> None:
    """A crescent jaw on its hinge: the long blade that runs to the point, a horn swept back, a claw that holds the
    hole."""
    side, joint, up = s.rig.side * sign, f"jaw_{name}", s.rig.up
    inner = (1.0, 0.0) if sign > 0.0 else (0.0, 1.0)
    s.blade([s.at(a) + side * r for a, r, _ in JAW], [w for *_, w in JAW], 0.52, "jaw", joint, face=up, u=inner,
            v=(1.0, 0.0))
    horn = [s.at(9.7) + side * 2.30, s.at(9.35) + side * 3.05, s.at(8.3) + side * 3.42, s.at(6.9) + side * 3.18]
    s.blade(horn, [0.30, 0.34, 0.22, 0.0], 0.34, "trim", joint, face=up)
    s.torus(s.at(HINGE[0]) + side * HINGE[1] + up * 0.42, up, 0.30, (0.09, 0.12), "trim", joint, steps=16, upto=1)
    s.cut(s.at(HINGE[0]) + side * HINGE[1] + up * 0.46, up, 0.22, 0.36, "crystal", joint, sides=6, waist=0.5,
          crown=0.6, upto=1)
    for along in (-0.75, 0.75):
        tip, root = s.at(CORE + 0.55 * along) + side * 1.20, s.at(CORE + along) + side * 1.86
        s.blade([root, (root + tip) / 2.0, tip], [0.22, 0.13, 0.0], 0.20, "trim", joint, face=up, upto=1)


def _core(s) -> None:
    """The black hole: a ball without light, a rim that always faces the eye, the whirl of light and stones that fall
    round it."""
    centre, n = s.at(CORE), _WHIRL
    s.ball(centre, CORE_R, "dark", "core", sides=13)
    with s.no_outline():
        s.torus(centre, _TO_EYE, CORE_R + 0.06, (0.075, 0.05), "glow", "rim", sides=4, steps=36, upto=0)
        s.torus(centre, n, 1.13, (0.08, 0.035), "glow", "whirl", sides=4, steps=36)
        a, b = Q.normalize(np.cross(n, _D)), Q.normalize(np.cross(n, np.cross(n, _D)))
        for k in range(3):
            arc = []
            for i in range(8):
                turn = math.radians(120.0 * k + 27.0 * i)
                arc.append(centre + (a * math.cos(turn) + b * math.sin(turn)) * (1.26 + 0.05 * i))
            s.blade(arc, [0.0, 0.07, 0.12, 0.15, 0.15, 0.12, 0.07, 0.0], 0.05, "streak", "whirl", face=n)
    for k, (turn, r, size) in enumerate(((20.0, 1.52, 0.13), (95.0, 1.40, 0.09), (170.0, 1.58, 0.15),
                                         (235.0, 1.42, 0.10), (300.0, 1.55, 0.12))):
        out = _radial(turn)
        s.cut(centre + out * r - s.rig.d * (0.25 - 0.1 * k), out + s.rig.d * (0.6 - 0.3 * k), size, 3.2 * size,
              "crystal", "debris", sides=4, upto=0)


def build(s):
    """The lance in the hand; returns the focus tip's offset from the grip (the end of the slot)."""
    _haft(s)
    _collar(s)
    _yoke(s)
    for name, sign in SIDES:
        _jaw(s, name, sign)
    _core(s)
    return s.rig.d * (TIP - 0.6)


# ---- painting ----

def paint(atlas, rng) -> None:
    _paint_haft(atlas)
    _paint_yoke(atlas)
    _paint_jaw(atlas, rng)
    u, v = K.uv(atlas, "collar")
    img = X.metal((u * 2.0) % 1.0, v, VOID, lines=False)
    x = np.abs((u * 10.0) % 1.0 - 0.5)
    chevron = X.edge(-np.abs(v - 0.28 - 0.75 * x), -0.11, 0.02)
    atlas.put("collar", X.mix(img, VIOLET, chevron), spec=0.4, detail=0.5)
    atlas.masks("collar")[..., 1] = chevron
    u, v = K.uv(atlas, "streak")
    atlas.put("streak", X.mix(X.flat(u, VIOLET), PALE, X.edge(-np.abs(u - 0.42), -0.26, 0.02)), spec=0.0, illum=1.0,
              detail=0.5)
    u, _ = K.uv(atlas, "ink_glow")
    atlas.put("ink_glow", X.flat(u, PALETTE["ink_glow"]), spec=0.0, illum=0.8, detail=0.5)


def _paint_haft(atlas) -> None:
    """The slits between the ribs, bright toward the head; the lower haft with a thin inlaid line on every other
    face."""
    u, v = K.uv(atlas, "haft")
    x = np.abs((u * 4.0) % 1.0 - 0.5) * 2.0
    img = X.mix(X.flat(u, VOID.dark), VOID.base, X.edge(x, 0.62, 0.02))
    bar = (np.abs((v * 6.0) % 1.0 - 0.5) < 0.40).astype(np.float32)
    slit = X.edge(-x, -0.42, 0.02) * bar
    img = X.mix(X.mix(img, VIOLET, slit), PALE, X.edge(-x, -0.20, 0.02) * bar)
    img = X.mix(img, WHITE, X.edge(-x, -0.12, 0.02) * bar * (v < 0.34))
    atlas.put("haft", img, spec=0.3, detail=0.5)
    atlas.masks("haft")[..., 1] = slit
    u, v = K.uv(atlas, "wood")
    face = np.floor(u * 8.0)
    img = X.flat(u, VOID.base)
    for tone, on in ((VOID.dark, (face == 5) | (face == 6)), (VOID.light, face == 1)):
        img = X.mix(img, tone, on.astype(np.float32))
    x = np.abs((u * 8.0) % 1.0 - 0.5)
    line = X.edge(-x, -0.09, 0.02) * (face % 2 == 0) * (np.abs((v * 5.0) % 1.0 - 0.5) < 0.44)
    img = X.mix(X.mix(img, VOID.pen, X.edge(x, 0.46, 0.02)), VIOLET, line)
    atlas.put("wood", img, spec=0.3, detail=0.5)
    atlas.masks("wood")[..., 1] = line


def _paint_yoke(atlas) -> None:
    """The phases of the moon in steel round the block, the new moon rimmed with light."""
    u, v = K.uv(atlas, "yoke")
    img = X.mix(X.metal((u * 2.0) % 1.0, v, VOID, lines=False), VOID.dark, X.edge(v, 0.72, 0.01))
    k = np.floor(u * 8.0)
    x, y = ((u * 8.0) % 1.0 - 0.5) * 2.0, (v - 0.46) * 4.0
    r = np.hypot(x, y)
    img = X.mix(img, VIOLET, X.edge(-np.abs(r - 0.66), -0.10, 0.03))
    shift = np.array([0.0, 0.35, 0.75, 1.2, 9.0, -1.2, -0.75, -0.35])[k.astype(int) % 8]
    moon = X.edge(-r, -0.52, 0.03) * X.edge(np.hypot(x - shift, y), 0.52, 0.03) * (shift != 0.0)
    img = X.mix(img, STEEL.light, moon)
    for at in (0.10, 0.84):
        img = X.mix(img, STEEL.base, X.edge(-np.abs(v - at), -0.018, 0.006))
    atlas.put("yoke", img, spec=0.4, detail=0.5)
    atlas.masks("yoke")[..., 1] = np.maximum(X.edge(-np.abs(r - 0.66), -0.10, 0.03), 0.5 * moon)


def _paint_jaw(atlas, rng) -> None:
    """Black steel with a ground outer edge, runes along the ridge, the light of the slot on the inner edge."""
    u, v = K.uv(atlas, "jaw")
    y = 1.0 - v                                            # 0 at the hinge, 1 at the point
    img = X.mix(X.flat(u, VOID.base), VOID.dark, X.edge(u, 0.5, 0.006))
    img = X.mix(img, VOID.light, X.edge(0.055 - np.abs(u - 0.40 + 0.05 * np.sin(y * 9.0)), 0.0, 0.01)
                * X.edge(np.sin(y * 13.0), -0.2, 0.1))
    ground = u + 0.02 * np.sin(y * 40.0)
    img = X.mix(X.mix(img, STEEL.pen, X.edge(ground, 0.76, 0.006)), STEEL.base, X.edge(ground, 0.80, 0.006))
    img = X.mix(img, STEEL.light, X.edge(u, 0.91, 0.006))
    runes = X.runes(rng, np.clip((u - 0.42) / 0.34, 0.0, 1.0), np.clip((y - 0.16) / 0.5, 0.0, 1.0), 7, width=0.11,
                    size=(0.62, 0.62))
    runes = runes * (u > 0.44) * (u < 0.75) * (y > 0.16) * (y < 0.66)
    edge = X.edge(-u, -0.17 - 0.03 * np.sin(y * 55.0), 0.006)
    img = X.mix(X.mix(X.mix(img, VIOLET, np.maximum(runes, edge)), PALE, X.edge(-u, -0.11, 0.006)), WHITE,
                X.edge(-u, -0.05, 0.006))
    atlas.put("jaw", img, spec=0.4, detail=0.5)
    atlas.masks("jaw")[..., 1] = np.maximum(runes, edge)


# ---- clips ----

HOLD = np.array([-1.0, -0.8, -0.3])                           # the grip's place, from where it is bound
AIM = Q.normalize(_D + np.array([-0.05, 0.0, 0.0]))           # the point stays clear of the crosshair
HOME = (_G + HOLD, AIM, 0.0)
FOREARM = (-0.40, 0.86, 0.20)                                 # the left forearm comes up from below the screen


def _near(dx=0.0, dy=0.0, dz=0.0, aim=(0.0, 0.0), roll=0.0, thrust=0.0) -> tuple:
    """A key near the hold: the grip moved, pushed `thrust` inches along the lance, the head bent to the left and up,
    the lance rolled."""
    way = Q.normalize(AIM + np.array([*aim, 0.0]))
    return _G + HOLD + (dx, dy, dz) + way * thrust, way, roll


def _breath(t: float) -> K.Pose:
    return K.breathe(t, IDLE_SECONDS, lift=0.07, pitch=0.45, yaw=0.3)


def _body(rig, keys, t: float, jaws: float = 0.0, collar: float = 0.0) -> K.Pose:
    """The lance held through keys (time, grip, aim, roll), over the breath of idle's first frame, its jaws opened by
    `jaws` degrees, the collar drawn back by a share of its stroke."""
    works = K.pose({f"jaw_{name}": Q.axis_angle(_UP, -sign * jaws) for name, sign in SIDES},
                   {"collar": -_D * (STROKE * collar)})
    return K.merge(K.add(V.path(rig, keys, t), _breath(0.0)), works)


def _with_core(rig, p, along: float = 0.0, spin: float = 0.0, free=None) -> K.Pose:
    """p with the hole moved along the axis, its whirl turned by `spin`, its rim toward the eye. free = (share, point):
    how far it has left its seat for a view-space point."""
    rot, move = {"whirl": Q.axis_angle(_WHIRL, spin), "debris": Q.axis_angle(_D, -0.5 * spin)}, {"core": _D * along}
    if free is not None:
        share, point = free
        staff, _ = rig.frame(p)
        away = Q.rotate(Q.conj(staff), np.asarray(point) - rig.at(p, "staff", _on(CORE)))
        move["core"] = move["core"] * (1.0 - share) + away * share
        rot["core"] = Q.slerp(Q.IDENTITY, Q.conj(staff), min(1.0, share))
    p = K.merge(p, (rot, move))
    turned, at = rig.frame(p, "core")
    return K.merge(p, K.pose({"rim": Q.mul(Q.conj(turned), Q.between(_TO_EYE, -at))}))


def _collar_hand(rig, p, gap: float) -> K.Pose:
    """The left palm on the collar, `gap` inches off it."""
    out = Q.rotate(rig.frame(p)[0], _radial(296.0))
    return V.left_on(rig, p, rig.at(p, "collar", _on(COLLAR)) + out * (0.95 + gap), out, FOREARM)


def _idle(rig, t, dur):
    """A long, slow breath; the hole drifts between the jaws, which close on it a little and give way."""
    body = K.merge(K.add(V.path(rig, [(0.0, *HOME)], t), _breath(t)),
                   K.pose({f"jaw_{name}": Q.axis_angle(_UP, -sign * 1.6 * K.wave(t, dur / 2.0))
                           for name, sign in SIDES}))
    return _with_core(rig, body, 0.14 * K.wave(t, dur), 360.0 * t / dur)


def _draw(rig, t, dur):
    """Heaved up from below, slow to start, over the top and down again under its own weight; the jaws bite shut."""
    keys = [(0.0, *_near(-1.6, -5.4, -1.6, (0.02, -0.42), -34.0)),
            (0.13, *_near(-1.1, -3.2, -0.8, (0.05, -0.26), -26.0)), (0.30, *_near(0.10, 0.85, 0.5, (0.03, 0.13), 5.0)),
            (0.41, *_near(-0.05, -0.38, -0.1, (0.0, -0.05), -2.0)), (dur, *HOME)]
    jaws = K.track([(0.0, 18.0), (0.20, 21.0), (0.35, -3.0, K.ease_in), (0.42, 1.5), (dur, 0.0)], t)
    along = K.track([(0.0, -2.4), (0.20, -2.6), (0.33, 0.5, K.ease_out), (0.42, -0.15), (dur, 0.0)], t)
    return _with_core(rig, _body(rig, keys, t, jaws), along, -420.0 * (1.0 - t / dur) ** 2)


def _cast(rig, t, dur):
    """The shot throws the lance back and up and springs the jaws; it sinks, slowly, and the left hand works the
    collar: back, the jaws wide, and forward, the hole home, the jaws shut."""
    keys = [(0.0, *HOME), (0.033, *_near(thrust=-1.5, aim=(0.0, 0.05))),
            (0.075, *_near(-0.1, 0.45, 0.0, (0.03, 0.23), 7.0, -3.7)),
            (0.115, *_near(0.05, 0.40, 0.0, (0.02, 0.20), -4.0, -3.4)),
            (0.17, *_near(-0.02, 0.22, 0.0, (0.02, 0.13), 3.0, -2.5)),
            (0.33, *_near(0.10, -0.75, 0.0, (0.0, -0.05), -5.0, -0.4)),
            (0.50, *_near(-0.10, -0.30, 0.0, (-0.03, 0.05), -7.0)),
            (0.57, *_near(-0.10, -0.32, 0.0, (-0.03, 0.05), -7.0)),
            (0.66, *_near(-0.05, -0.55, 0.0, (-0.03, 0.09), -9.0, -0.9)),
            (0.78, *_near(-0.08, -0.45, 0.0, (-0.03, 0.08), -9.0, -0.7)),
            (0.85, *_near(-0.12, -0.20, 0.0, (-0.03, 0.02), -5.0, 0.55)),
            (0.93, *_near(-0.10, -0.36, 0.0, (-0.03, 0.04), -6.0, -0.1)),
            (1.22, *_near(0.0, -0.30, 0.0, (0.0, 0.01), -2.0)), (dur, *HOME)]
    jaws = K.track([(0.0, 0.0), (0.033, 5.0), (0.075, 20.0, K.ease_out), (0.16, 9.0), (0.56, 9.0),
                    (0.66, 19.0, K.back_out), (0.78, 18.0), (0.85, -3.0, K.ease_in), (0.91, 2.0), (0.98, 0.0)], t)
    along = K.track([(0.0, 0.0), (0.033, 1.8), (0.075, -2.5, K.ease_out), (0.17, -1.9), (0.56, -2.1), (0.66, -2.5),
                     (0.78, -2.4), (0.85, 0.6, K.ease_in), (0.93, -0.2), (1.02, 0.0)], t)
    collar = K.track([(0.57, 0.0), (0.65, 1.0, K.ease_out), (0.78, 1.0), (0.84, 0.0, K.ease_in)], t)
    spin = V.flow([(0.0, 0.0), (0.05, 160.0), (0.4, 230.0), (0.8, 250.0), (1.0, 560.0), (dur, 720.0)], t)[0]
    body = _with_core(rig, _body(rig, keys, t, jaws, collar), along, spin)
    seen = K.track([(0.24, 0.0), (0.52, 1.0, K.ease_out), (0.90, 1.0), (1.16, 0.0, K.ease_in)], t)
    if seen <= 0.0:
        return body
    return K.raise_left(body, _collar_hand(rig, body, K.track([(0.36, 1.6), (0.54, 0.0), (0.87, 0.0), (1.0, 1.8)], t)),
                        seen)


THROWN = 0.98              # recharge: the spent hole leaves the jaws,
LEAP = (2.08, 2.27)        # and the new one leaps from the palm into them


def _palm_hand(rig, p, t: float) -> tuple:
    """The left hand that brings a hole above its open palm, and where that floats."""
    palm = V.flow([(1.40, (5.5, -9.5, 13.0)), (1.80, (2.9, -2.7, 16.2)), (LEAP[0] - 0.05, (2.6, -2.5, 16.4)),
                   (LEAP[0] + 0.03, (2.5, -3.0, 16.3)), (LEAP[1] - 0.04, (2.2, -1.9, 16.6)),
                   (2.45, (2.6, -2.8, 16.0))], t)
    left = V.left_on(rig, p, palm, Q.normalize((-0.10, -0.96, 0.25)), (-0.46, 0.30, 0.84), Q.rx(-14.0))
    return left, palm + (0.0, 2.1 + 0.12 * math.sin(9.0 * t), 0.0)


def _flying(t: float, palm):
    """The hole on its way: thrown out to the right and away, back up from below above the palm, and home: (share,
    point) for _with_core."""
    if not THROWN <= t < LEAP[1]:
        return None
    if t < 1.55:
        out = V.flow([(THROWN, (-2.6, 2.6, 21.0)), (THROWN + 0.10, (-6.0, 5.6, 21.0)),
                      (THROWN + 0.22, (-14.5, 5.0, 20.0)), (THROWN + 0.36, (-24.0, -8.0, 18.0)),
                      (THROWN + 0.46, (-10.0, -24.0, 12.0)), (1.55, (6.0, -24.0, 12.0))], t)
        return K.ease_out((t - THROWN) / 0.06), out
    rise = K.smooth((t - 1.55) / 0.12)
    point = np.array([6.0, -24.0, 12.0]) * (1.0 - rise) + palm * rise
    return 1.0 - K.ease_in((t - LEAP[0]) / (LEAP[1] - LEAP[0])), point


def _recharge(rig, t, dur):
    """The collar is drawn back and the jaws open; a jerk throws the spent hole out; the left hand brings another above
    its palm, it leaps between the jaws, they bite shut and shudder; the collar is slapped home."""
    grip, aim = np.array([-5.2, -6.7, 14.8]), np.array([0.26, 0.76, 0.58])
    keys = [(0.0, *HOME), (0.12, *_near(0.0, -0.25, 0.2, (0.0, -0.04), 4.0)), (0.50, grip, aim, -8.0),
            (0.60, grip, aim, -8.0), (0.72, grip + (0.1, -0.55, -0.4), aim + (0.0, 0.05, 0.0), -12.0),
            (0.90, grip + (0.9, -0.5, 0.0), aim + (0.20, 0.0, 0.0), -20.0),
            (1.00, grip + (-1.0, 0.5, 0.3), aim + (-0.26, 0.06, 0.0), 16.0),
            (1.18, grip + (-0.4, -0.3, 0.0), aim + (-0.08, 0.0, 0.0), 2.0), (1.70, grip, aim, -4.0),
            (LEAP[0], grip + (0.2, 0.1, 0.0), aim + (0.02, 0.0, 0.0), -10.0),
            (LEAP[1], grip + (0.15, 0.0, 0.0), aim, -8.0),
            (LEAP[1] + 0.05, grip + (-0.65, -0.65, 0.5), aim + (-0.05, -0.05, 0.0), 6.0),
            (LEAP[1] + 0.12, grip + (0.2, 0.15, -0.1), aim + (0.02, 0.02, 0.0), -11.0),
            (LEAP[1] + 0.22, grip + (-0.1, -0.1, 0.0), aim, -4.0), (2.72, grip, aim, -7.0),
            (2.80, grip + (0.0, -0.2, -0.2), aim, -10.0),
            (2.88, grip + (-0.1, 0.55, 0.5), aim + (0.0, -0.06, 0.05), -1.0),
            (3.18, *_near(-0.1, 0.45, -0.2, (0.0, 0.10), 5.0)), (3.36, *_near(0.0, -0.28, 0.1, (0.0, -0.03), -2.0)),
            (dur, *HOME)]
    collar = K.track([(0.60, 0.0), (0.72, 1.0, K.ease_out), (2.80, 1.0), (2.87, 0.0, K.ease_in)], t)
    jaws = K.track([(0.62, 0.0), (0.76, 29.0, K.back_out), (0.92, 24.0), (1.02, 34.0), (1.25, 22.0), (LEAP[0], 24.0),
                    (LEAP[1] - 0.05, 32.0), (LEAP[1] + 0.02, -4.0, K.ease_in), (LEAP[1] + 0.09, 6.0),
                    (LEAP[1] + 0.17, -2.0), (LEAP[1] + 0.27, 0.0), (2.84, 0.0), (2.90, 4.0), (3.0, 0.0)], t)
    along = K.track([(0.62, 0.0), (0.80, -0.8), (THROWN, -0.3)], t) if t < THROWN else K.track(
        [(LEAP[1], 0.0), (LEAP[1] + 0.05, 0.45), (LEAP[1] + 0.13, -0.25), (LEAP[1] + 0.24, 0.0)], t)
    spin = V.flow([(0.0, 0.0), (0.8, 40.0), (1.6, 60.0), (LEAP[0], 420.0), (2.7, 1250.0), (dur, 1440.0)], t)[0]
    body = _body(rig, keys, t, jaws, collar)
    palm_hand, palm = _palm_hand(rig, body, t)
    body = _with_core(rig, body, along, spin, _flying(t, palm))
    if t < 1.3:
        seen = K.track([(0.22, 0.0), (0.54, 1.0, K.ease_out), (0.80, 1.0), (1.08, 0.0, K.ease_in)], t)
        gap = K.track([(0.36, 1.6), (0.56, 0.0), (0.78, 0.0), (0.94, 1.8)], t)
        return K.raise_left(body, _collar_hand(rig, body, gap), seen) if seen > 0.0 else body
    seen = K.track([(1.40, 0.0), (1.62, 1.0), (2.92, 1.0), (3.16, 0.0, K.ease_in)], t)
    if seen <= 0.0:
        return body
    grab = _collar_hand(rig, body, K.track([(2.3, 2.2), (2.68, 0.35), (2.74, 0.0), (2.88, 0.0), (3.04, 1.8)], t))
    return K.raise_left(body, K.blend(palm_hand, grab, K.smooth((t - 2.32) / 0.36)), seen)


def _inspect(rig, t, dur):
    """Swung across the view in all its length; the jaws open, the hole pulls and whirls, they snap; then it is stood
    up and looks at the player like an eye, and blinks."""
    keys = [(0.0, *HOME), (0.20, *_near(-0.2, -0.4, -0.2, (-0.04, -0.05), 5.0)),
            (0.85, (-7.0, -5.6, 17.5), (0.86, 0.46, 0.16), -14.0),
            (1.55, (-6.7, -5.5, 17.3), (0.87, 0.44, 0.20), 12.0), (1.68, (-7.2, -5.8, 17.5), (0.86, 0.42, 0.18), 6.0),
            (1.80, (-6.7, -5.4, 17.3), (0.86, 0.47, 0.18), 14.0), (2.45, (-4.0, -7.9, 16.4), (0.16, 0.88, 0.42), -4.0),
            (3.25, (-3.9, -7.7, 16.0), (0.13, 0.87, 0.46), -10.0), (3.72, *_near(-0.1, 0.65, 0.3, (0.03, 0.17), 8.0)),
            (3.98, *_near(0.0, -0.36, 0.0, (0.0, -0.05), -3.0)), (dur, *HOME)]
    jaws = K.track([(0.7, 0.0), (1.52, 27.0), (1.62, -4.0, K.ease_in), (1.70, 5.0), (1.80, 0.0), (2.62, 6.0),
                    (2.70, -4.5, K.ease_out), (2.76, -4.5), (2.90, 8.0, K.ease_out), (3.30, 0.0)], t)
    along = K.track([(0.8, 0.0), (1.52, 1.3), (1.62, -0.6, K.ease_in), (1.80, 0.0)], t)
    spin = V.flow([(0.0, 0.0), (0.8, 60.0), (1.5, 500.0), (1.8, 760.0), (2.6, 940.0), (dur, 1080.0)], t)[0]
    return _with_core(rig, _body(rig, keys, t, jaws), along, spin)


ANIMS = K.clips(idle=(IDLE_SECONDS, _idle), draw=_draw, cast=(CAST_INTERVAL, _cast),
                recharge=(RECHARGE_SECONDS, _recharge), inspect=(INSPECT_SECONDS, _inspect))
EVENTS = [("cast", 1, "cast_release")]
