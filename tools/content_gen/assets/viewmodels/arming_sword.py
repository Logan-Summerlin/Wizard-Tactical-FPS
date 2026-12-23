"""Arming Sword viewmodel: the Knight's one-handed sword (school martial).

The object: a straight double-edged blade 29 in long with a fuller and an etched
gilt lantern near the hilt, a cruciform guard with knobbed quillons, an oxblood
leather grip and a wheel pommel set with a small amber gem (the Lantern Wardens'
colour). The edges line up with the heel of the hand, so the flat faces the camera.

How it moves: the sword is heavy. Idle holds it upright in a guard in the right
third of the screen, breathing. The slash cocks the blade over the right shoulder
for two frames, cuts from the upper right to the lower left through the screen
centre, carries on out of view with the body behind it and comes back up from
below with an overshoot. The overhead chop rises a hand's breadth, falls through
the centre, bites low and shudders, is wrenched free and swung back up. Inspect
lays the blade across the view and rolls the flat through the light, sights up
the edge and rolls a moulinet in the wrist.

Every pose is authored with _aim: where the grip (or the wrist) is on screen,
where the blade points and which edge leads; it solves the forearm and the wrist.
"""

from __future__ import annotations

import math

import numpy as np

from .. import common as C
from .. import models as M
from .. import modeltex as T
from .. import quat as Q
from . import kit as K

NAME = "v_arming_sword"
SHOWS = "arming sword: a knightly sword with a fuller, cruciform guard and wheel pommel"
CAST_INTERVAL = 0.55       # seconds between casts (content/defs/items.gdf)
ALT_INTERVAL = 1.1         # seconds between alt casts
RECHARGE_SECONDS = None    # the item has no charges: no recharge clip
IDLE_SECONDS = 4.0

RECTS = {"blade": (192, 128, 32, 128)}
PALETTE = {
    "sleeve": (52, 58, 78),            # Warden blue gambeson
    "wrap": (86, 40, 32),              # oxblood leather grip
    "wood_cap": (70, 36, 30),
    "metal": (150, 148, 144),          # bright steel hilt
    "crystal": [(0.0, (120, 50, 10)), (0.5, (220, 130, 30)), (0.8, (255, 200, 110)), (1.0, (255, 245, 220))],
    "crystal_edge": (255, 236, 190),
    # The gloves (glove.py). Brown leather, Warden blue trim, steel.
    "glove": (116, 80, 54), "glove_dark": (68, 46, 34), "glove_trim": (52, 76, 136), "glove_metal": (172, 172, 176),
    "glove_gem": (255, 190, 90),
}

# Along the grip axis, inches from the grip point G.
GRIP = (-2.7, 2.85)
GUARD_AT = 3.2
BLADE_START = 3.45
BLADE_LENGTH = 29.0
POMMEL_AT = -3.55


# ===========================================================================
# Object
# ===========================================================================

def _edge_frame(rig):
    """(flat normal, edge axis): the edges line up with the heel of the closed hand, the flat faces the camera."""
    flat, edge = M._perp_basis(rig.d, rig.pos("hand_r") - rig.G)
    return flat, edge


def _blade_section(width: float, thick: float, fuller: float):
    """Half a cross-section, edge to edge across one flat: [(across -1..1, height)]. `fuller`
    0..1 is the depth of the groove down the middle."""
    floor = thick * (1.0 - 0.45 * fuller)
    return [(-1.0, 0.0), (-0.6, thick), (-0.3, thick), (-0.17, floor), (0.17, floor), (0.3, thick),
            (0.6, thick), (1.0, 0.0)]


# Blade stations: (along from BLADE_START as a fraction of the length, half width, half thickness, fuller).
# The first 11% is the flat ricasso with the etched lantern; the fuller runs out before the point.
_STATIONS = ((0.0, 1.0, 0.17, 0.0), (0.11, 0.97, 0.165, 0.0), (0.16, 0.95, 0.16, 1.0), (0.3, 0.9, 0.15, 1.0),
             (0.55, 0.8, 0.13, 1.0), (0.72, 0.7, 0.12, 0.6), (0.84, 0.56, 0.1, 0.0), (0.93, 0.36, 0.08, 0.0),
             (1.0, 0.025, 0.02, 0.0))


def _blade(mb, rig, flat, edge):
    """The blade: two faces of flat strips with a fuller, hard-edged, one texture rect across."""
    j = rig.skin("staff")
    for side in (1.0, -1.0):
        pos, uvs, tris = [], [], []
        for k, (f, half_w, half_t, fuller) in enumerate(_STATIONS):
            centre = rig.G + rig.d * (BLADE_START + f * BLADE_LENGTH)
            section = _blade_section(half_w, half_t, fuller)
            for i, (s, h) in enumerate(section):
                pos.append(centre + edge * (s * half_w) + flat * (side * h))
                uvs.append(mb._uv("blade", (s + 1.0) * 0.5, 1.0 - f))
            if k:
                n = len(section)
                a0, b0 = (k - 1) * n, k * n
                for i in range(n - 1):
                    quad = (a0 + i, a0 + i + 1, b0 + i + 1, b0 + i)
                    tri = [(quad[0], quad[1], quad[2]), (quad[0], quad[2], quad[3])]
                    tris += tri if side > 0 else [(a, c, b) for a, b, c in tri]
        mb.triangles(pos, uvs, tris, [j] * len(pos), smooth_angle=20.0)
    return BLADE_START + BLADE_LENGTH


def _guard(mb, rig, flat, edge):
    """Cruciform guard: straight quillons with knob ends and a central block (ecusson)."""
    j = rig.j("staff")
    centre = rig.G + rig.d * GUARD_AT
    prof = [(-4.7, 0.05, 0.05), (-4.6, 0.3, 0.3), (-4.3, 0.34, 0.34), (-4.0, 0.2, 0.22), (-1.4, 0.24, 0.3),
            (-0.7, 0.3, 0.38), (0.7, 0.3, 0.38), (1.4, 0.24, 0.3), (4.0, 0.2, 0.22), (4.3, 0.34, 0.34),
            (4.6, 0.3, 0.3), (4.7, 0.05, 0.05)]
    M._along(mb, centre, edge, rig.d, prof, 8, "metal", j, smooth_angle=50.0)
    mb.box(centre + rig.d * 0.05, (0.75, 0.42, 0.36), axes=(edge, flat, rig.d), rects={"*": "metal"},
           joint=rig.skin("staff"))


def _hilt(mb, rig, flat):
    """Leather grip, collars and the wheel pommel with a gem in each face."""
    j = rig.j("staff")
    a0, a1 = GRIP
    M._along(mb, rig.G, rig.d, flat, [(a0, 0.58, 0.58), (a0 + 0.2, 0.64, 0.64), (-0.6, 0.66, 0.66),
                                      (a1 - 0.2, 0.62, 0.62), (a1, 0.56, 0.56)], 14, "wrap", j)
    for at in (a0 - 0.05, a1 + 0.05):
        M._along(mb, rig.G + rig.d * at, rig.d, flat, [(-0.14, 0.6, 0.6), (0.0, 0.72, 0.72), (0.14, 0.6, 0.6)],
                 12, "metal", j)
    centre = rig.G + rig.d * POMMEL_AT
    M._along(mb, centre, flat, rig.d, [(-0.38, 0.72, 0.72), (-0.26, 1.05, 1.05), (0.26, 1.05, 1.05),
                                       (0.38, 0.72, 0.72)], 16, "metal", j, cap_start="cap_metal",
             cap_end="cap_metal", smooth_angle=40.0)
    for side in (1.0, -1.0):
        M._along(mb, centre, flat * side, rig.d, [(0.36, 0.42, 0.42), (0.47, 0.34, 0.34), (0.53, 0.16, 0.16)],
                 8, "crystal", j, cap_end="crystal", smooth_angle=35.0)
    M._along(mb, centre - rig.d * 1.0, rig.d, flat, [(-0.22, 0.12, 0.12), (-0.1, 0.32, 0.32), (0.1, 0.36, 0.36)],
             8, "metal", j, cap_start="cap_metal")


def build(mb, rig):
    """The sword in the hand; returns the blade tip's offset from the grip."""
    flat, edge = _edge_frame(rig)
    _hilt(mb, rig, flat)
    _guard(mb, rig, flat, edge)
    tip = _blade(mb, rig, flat, edge)
    return rig.d * tip


def paint(atlas, rng):
    """The blade: polished bevels, a darker fuller with long polish streaks, bright edges and a
    gilt lantern etched on the ricasso (v = 1 at the hilt, 0 at the point)."""
    u, v = K.uv(atlas, "blade")
    h, w = u.shape
    s = np.abs(u - 0.5) * 2.0                                   # 0 at the spine, 1 at the edges
    steel = T._metal(rng, h, w, (132, 136, 146))
    streak = 0.9 + 0.12 * C.normalize01(np.sin(u * 140.0 + 3.0 * np.sin(v * 7.0)))
    steel *= streak[..., None]
    bevel = C.smoothstep(0.58, 0.62, s)
    steel = C.lerp(steel, steel * 1.35, bevel[..., None])
    fuller = C.smoothstep(0.32, 0.28, s) * C.smoothstep(0.86, 0.83, v) * C.smoothstep(0.22, 0.32, v)
    steel = C.lerp(steel, steel * 0.62, fuller[..., None])
    edge = C.smoothstep(0.92, 0.98, s)
    steel = C.lerp(steel, C.rgb((240, 242, 246)), (0.85 * edge)[..., None])
    gilt = _lantern(u, v)
    steel = C.lerp(steel, C.rgb((214, 168, 70)), gilt[..., None])
    atlas.put("blade", steel, spec=0.85)
    atlas.masks("blade")[..., 0] = 0.85 - 0.35 * gilt


def _lantern(u, v):
    """Mask of a small lantern etched on the ricasso below the fuller, its axis along the blade."""
    x = (u - 0.5) / 0.32                                       # across the blade, -1..1
    y = (v - 0.935) / 0.032                                    # along the blade, hilt-ward positive
    body = (np.abs(x) < 0.7) & (np.abs(y) < 0.7) & ~((np.abs(x) < 0.4) & (np.abs(y) < 0.45))
    cap = (np.abs(x) < 0.45 - 0.3 * (-y - 0.7)) & (y < -0.7) & (y > -1.1)
    ring = (np.abs(np.hypot(x, (y + 1.35) * 1.6) - 0.3) < 0.12)
    flame = (np.hypot(x / 0.22, y / 0.35) < 1.0)
    return (body | cap | ring | flame).astype(np.float32)


# ===========================================================================
# Clips
# ===========================================================================

# The authoring frame: the game draws the viewmodel with viewmodel_fov 68 across a 16:9 view.
_TAN_X = math.tan(math.radians(34.0))
_TAN_Y = _TAN_X * 9.0 / 16.0
UPPER_ARM = 9.0             # inches from the shoulder pivot of _aim to the elbow


def _spot(u: float, v: float, depth: float) -> np.ndarray:
    """A view-space point by where it shows: u right and v up, -1..1 at the screen edges (0, 0 is
    the crosshair), `depth` inches in front of the eye."""
    return np.array([-u * _TAN_X * depth, v * _TAN_Y * depth, depth])


def _unit(v) -> np.ndarray:
    v = np.asarray(v, np.float64)
    return v / np.linalg.norm(v)


def _twist(q, axis):
    """The part of rotation q about `axis` (swing-twist decomposition)."""
    axis = _unit(axis)
    tw = np.append(axis * float(np.dot(q[:3], axis)), q[3])
    return Q.normalize(tw) if np.linalg.norm(tw) > 1e-9 else Q.IDENTITY


def _aim(rig, at, blade, edge, body=None, wrist_at=False):
    """The arm holding the sword's grip at `at` (view space, inches; with `wrist_at` the wrist is
    there and the hand turns about it), the blade pointing along `blade` and the leading edge
    turned toward `edge`. The forearm aims at the wrist and takes the twist (pronation), the wrist
    bends the rest. The forearm points away from a shoulder behind the elbow, so it always reaches
    in from the lower right instead of showing its cut end. `body` (a root pose: the shoulders and
    the step) is layered over it."""
    _, edge_b = _edge_frame(rig)
    blade = _unit(blade)
    point = Q.between(rig.d, blade)
    e_now = Q.rotate(point, edge_b)
    e_want = _unit(np.asarray(edge, np.float64) - blade * float(np.dot(edge, blade)))
    turn = math.degrees(math.atan2(float(np.dot(np.cross(e_now, e_want), blade)), float(np.dot(e_now, e_want))))
    held = Q.chain(Q.axis_angle(blade, turn), point)
    E, W = rig.pos("arm_r"), rig.pos("hand_r")
    wrist = np.asarray(at, np.float64) - (0.0 if wrist_at else Q.rotate(held, rig.G - W))
    shoulder = E - (W - E) * (UPPER_ARM / float(np.linalg.norm(W - E)))
    arm = Q.between(W - E, wrist - shoulder)
    twist = _twist(Q.chain(Q.conj(arm), held), W - E)
    arm = Q.chain(arm, twist)
    elbow = wrist - Q.rotate(arm, W - E)
    pose = K.pose({"arm_r": arm, "hand_r": Q.chain(Q.conj(arm), held)}, {"arm_r": elbow - E})
    return K.add(pose, body) if body else pose


def _guard_pose(rig):
    """Idle's held guard: the grip low at the right, the blade standing up the right third of the
    screen with its point leaning in a little, the flat to the eye."""
    return _aim(rig, _spot(0.62, -0.95, 13.0), (-0.12, 0.6, 0.8), (1.0, 0.1, -0.5))


def idle(rig, t, dur):
    """The guard with slow breathing and the weight of the blade settling in the wrist."""
    sway = K.breathe(t, dur, lift=0.1, pitch=0.5, yaw=0.3)
    wrist = K.pose({"hand_r": Q.chain(Q.rx(0.8 * K.wave(t, dur, 0.3)), Q.rz(0.6 * K.wave(t, dur / 2.0)))})
    return K.add(K.add(_guard_pose(rig), sway), wrist)


def _home(rig):
    return idle(rig, 0.0, IDLE_SECONDS)


def draw(rig, t, dur):
    """Drawn up from the hip: the hilt comes up the right edge first with the blade trailing low,
    the point swings up into the guard, overshoots with the weight and settles."""
    keys = [
        (0.0, _aim(rig, _spot(0.78, -1.5, 11.5), (-0.55, -0.3, 0.78), (0.3, 0.3, 1.0), _body(0.0, -6.0, 8.0))),
        (0.18, _aim(rig, _spot(0.8, -1.15, 12.0), (-0.75, 0.2, 0.63), (0.6, 0.4, 1.0), _body(0.0, -4.0, 3.0)),
         K.ease_in),
        (0.3, _aim(rig, _spot(0.7, -0.95, 13.0), (-0.5, 0.55, 0.67), (1.0, 0.6, 0.0), _body(0.0, -1.0, -0.5)),
         K.linear),
        (0.4, _aim(rig, _spot(0.63, -0.9, 13.0), (-0.04, 0.66, 0.75), (1.0, 0.1, -0.5),
                   _body(0.0, 0.8, -1.5, (0.0, 0.2, 0.0))), K.ease_out),
        (dur, _home(rig)),
    ]
    return K.keyframed(keys, t)


def _body(yaw: float = 0.0, roll: float = 0.0, pitch: float = 0.0, step=(0.0, 0.0, 0.0)):
    """The shoulders and the step behind a blow (root): yaw left +, roll clockwise +, pitch down +."""
    return K.pose({"root": Q.chain(Q.ry(yaw), Q.rz(roll), Q.rx(pitch))}, {"root": step})


def cast(rig, t, dur):
    """Diagonal slash: cock back over the shoulder, cut through the centre to the lower left in
    0.1 s, carry on with the weight, then haul the blade up from below into the guard."""
    keys = [
        (0.0, _home(rig)),
        (0.067, _aim(rig, _spot(0.68, -0.62, 12.5), (-0.4, 0.8, 0.35), (1.0, 0.3, 0.0),
                     _body(-3.0, -2.0, -1.0, (-0.5, 0.4, -0.6)))),
        (0.1, _aim(rig, _spot(0.4, -0.75, 15.0), (0.3, 0.5, 0.8), (1.0, -0.5, 0.0),
                   _body(0.0, 1.0, 0.0, (0.0, 0.0, 0.4))), K.ease_in),
        (0.133, _aim(rig, _spot(0.05, -0.95, 14.0), (0.75, 0.0, 0.65), (0.2, -1.0, 0.0),
                     _body(3.0, 3.0, 1.0, (0.6, -0.3, 0.9))), K.linear),
        (0.167, _aim(rig, _spot(-0.15, -0.92, 14.5), (0.8, -0.35, 0.45), (-0.3, -1.0, 0.0),
                     _body(5.0, 4.0, 6.0, (1.0, -1.0, 1.2))), K.linear),
        (0.21, _aim(rig, _spot(-0.25, -0.95, 14.5), (0.75, -0.5, 0.4), (-0.4, -1.0, 0.0),
                    _body(7.0, 5.0, 15.0, (1.2, -2.0, 1.3))), K.ease_out),
        (0.255, _aim(rig, _spot(0.15, -1.0, 14.0), (0.15, -0.75, 0.65), (-1.0, -0.1, 0.0),
                     _body(4.0, 1.5, 17.0, (0.6, -2.4, 0.6))), K.linear),
        (0.3, _aim(rig, _spot(0.55, -0.95, 13.5), (-0.4, 0.1, 0.9), (0.2, 1.0, 0.0),
                   _body(1.0, -2.0, 16.0, (0.0, -2.5, 0.0)))),
        (0.43, _aim(rig, _spot(0.63, -0.93, 13.0), (-0.15, 0.62, 0.77), (1.0, 0.1, -0.5),
                    _body(0.0, 0.0, -1.2, (0.0, 0.15, 0.0))), K.ease_out),
        (dur, _home(rig)),
    ]
    return K.keyframed(keys, t)


def cast_alt(rig, t, dur):
    """Overhead chop: a short raise over the head, the blade falls through the centre, bites low
    and shudders, is wrenched free with a twist and swung back up the right side into the guard."""
    bite = _aim(rig, _spot(0.62, -0.85, 14.0), (0.12, -0.6, 0.8), (0.7, -1.0, 0.0),
                _body(10.0, 4.0, -8.0, (0.0, 0.3, 1.0)))
    keys = [
        (0.0, _home(rig)),
        (0.08, _aim(rig, _spot(0.56, -0.8, 12.5), (-0.05, 0.97, -0.2), (0.3, 0.0, 1.0),
                    _body(-2.0, -3.0, -7.0, (-0.3, 0.5, -0.8)))),
        (0.13, _aim(rig, _spot(0.48, -0.78, 13.5), (0.08, 0.75, 0.66), (0.5, -0.5, 1.0),
                    _body(2.0, 0.0, -1.0, (0.0, 0.2, 0.4))), K.ease_in),
        (0.167, _aim(rig, _spot(0.6, -0.85, 14.0), (0.14, 0.2, 0.97), (0.7, -1.0, 0.0),
                     _body(8.0, 3.0, -7.0, (0.1, 0.2, 1.0))), K.linear),
        (0.21, bite, K.ease_out),
        (0.25, K.add(bite, _body(0.0, -0.8, -0.6)), K.ease_out),
        (0.3, K.add(bite, _body(0.0, 0.5, 0.3)), K.ease_out),
        (0.4, bite),
        (0.47, _aim(rig, _spot(0.62, -0.85, 13.5), (0.14, -0.45, 0.88), (1.0, -0.2, 0.0),
                    _body(9.0, 1.0, -7.0, (0.0, 0.0, 0.4))), K.ease_in),
        (0.56, _aim(rig, _spot(0.5, -0.8, 13.0), (0.05, 0.2, 0.98), (1.0, 0.0, 0.0),
                    _body(2.0, -2.5, -2.0, (-0.4, 0.3, -0.2))), K.back_out),
        (0.78, _aim(rig, _spot(0.66, -0.9, 13.0), (-0.5, 0.45, 0.72), (1.0, 0.3, 0.0),
                    _body(-0.5, -0.5, 0.5))),
        (0.95, _aim(rig, _spot(0.63, -0.93, 13.0), (-0.14, 0.62, 0.77), (1.0, 0.1, -0.5),
                    _body(0.0, 0.0, -0.8, (0.0, 0.1, 0.0))), K.ease_out),
        (dur, _home(rig)),
    ]
    return K.keyframed(keys, t)


def _moulinet(rig, turn: float):
    """A point of the wrist moulinet: the blade `turn` (0..1) of the way round a circle beside the
    right shoulder (up, down in front, back past the hip, over the shoulder), edge leading."""
    a = 2.0 * math.pi * turn
    up, ahead = _unit((-0.1, 0.8, 0.58)), _unit((0.25, -0.5, 0.8))
    blade = up * math.cos(a) + ahead * math.sin(a)
    lead = -up * math.sin(a) + ahead * math.cos(a)
    wrist = _spot(0.62 + 0.04 * math.sin(a), -1.3 + 0.08 * math.cos(a), 12.0)
    return _aim(rig, wrist, blade, lead, _body(-1.0 * math.sin(a), 1.5 * math.sin(a), 0.0), wrist_at=True)


def inspect(rig, t, dur):
    """Show the sword: lay it across the view and roll the flat through the light, sight down the
    edge toward the point, roll a moulinet in the wrist and settle back into the guard."""
    across = _spot(0.38, -0.62, 13.0)
    lay = _unit((0.88, 0.22, 0.42))
    sight = _aim(rig, _spot(0.24, -0.85, 12.5), (-0.04, 0.68, 0.73), (0.35, -0.2, -1.0), _body(0.0, 0.0, -1.0))
    keys = [
        (0.0, _home(rig)),
        (0.55, _aim(rig, across, lay, (0.0, -1.0, 0.3), _body(-1.0, 1.0, 2.0)), K.back_out),
        (1.0, _aim(rig, across + (0.0, 0.25, 0.0), lay, (0.0, -1.0, -0.7), _body(-1.0, 0.0, 2.0))),
        (1.4, _aim(rig, across, lay, (0.0, -1.0, 0.9), _body(-1.0, 1.0, 2.0))),
        (1.8, sight),
        (2.2, K.add(sight, _body(0.8, -2.0, -0.5))),
    ]
    # Slow over the top and in front, quick round the back where it is out of view.
    keys += [(2.45 + 0.75 * s, _moulinet(rig, i / 8.0), K.linear)
             for i, s in enumerate((0.0, 0.16, 0.32, 0.47, 0.6, 0.7, 0.8, 0.9, 1.0))]
    keys += [(3.45, _home(rig), K.back_out), (dur, _home(rig))]
    return K.keyframed(keys, t)


ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", CAST_INTERVAL, False, cast),
    ("cast_alt", ALT_INTERVAL, False, cast_alt),
    ("inspect", 3.8, False, inspect),
]
EVENTS = [("cast", 3, "cast_release"), ("cast_alt", 6, "cast_release")]
