"""Dagger viewmodel: an assassin's athame held in a forward hammer grip at the lower right.

The object: a leaf-shaped, slightly curved steel blade with a fuller whose etched rune glows
ember red, a recurved guard with a garnet set in its collar, a dark leather grip and a ring
pommel. How it moves: idle is a knife fighter's ready hold with a slow wrist roll; draw
whips it up from below the screen laid over to the right and spinning in the fingers, then
flicks it upright; cast is a fast right-to-left slash across the lower middle of the screen
that drops away and comes home from below; cast_alt pulls the knife back to the hip, thrusts
it just under the crosshair, twists it and tears it out; inspect lays the blade across the
view to show the rune, turns its edge to the eye, then tosses it end over end and catches it.
The knife is big for the screen: every move keeps its tip pointing away from the eye, and the
toss spins it in the plane of the screen.
"""

from __future__ import annotations

import math

import numpy as np

from .. import common as C
from .. import models as M
from .. import modeltex as T
from .. import noise as N
from .. import quat as Q
from ..mesh import Ring
from . import kit as K

NAME = "v_dagger"
SHOWS = "an athame: a leaf-bladed ritual dagger with a ring pommel"
CAST_INTERVAL = 0.4        # seconds between casts (content/defs/items.gdf)
ALT_INTERVAL = 1.0         # seconds between alt casts
RECHARGE_SECONDS = None    # the item has no charges: no recharge clip
IDLE_SECONDS = 4.0

RECTS = {"blade": (192, 128, 64, 128)}      # u across the blade (edge to edge), v from the guard to the tip
PALETTE = {
    "sleeve": (44, 40, 46),
    "wrap": (52, 36, 30),
    "wood_cap": (40, 30, 26),
    "metal": (138, 140, 148),
    "crystal": [(0.0, (70, 6, 10)), (0.5, (170, 24, 30)), (0.8, (240, 90, 70)), (1.0, (255, 210, 190))],
    "crystal_edge": (255, 190, 170),
    # The gloves (glove.py). Black leather, oxblood trim, steel.
    "glove": (80, 66, 66), "glove_dark": (44, 36, 38), "glove_trim": (126, 30, 34), "glove_metal": (150, 152, 160),
    "glove_gem": (240, 48, 44), "stitch": (166, 120, 100),
}

BLADE_START = 3.25        # along the grip axis from G: where the blade leaves the guard
BLADE_LENGTH = 8.6
TIP_ALONG = BLADE_START + BLADE_LENGTH
RUNE = (255, 96, 48)      # the glow of the rune in the fuller


# ===========================================================================
# Mesh
# ===========================================================================

def _blade_section(w: float, t: float, fuller: float) -> list[tuple[float, float]]:
    """Cross-section of the blade as (side, up) points, counter-clockwise: two edges, flat
    faces with a fuller groove of depth `fuller` (0..1 of the thickness) down the middle."""
    top = [(w, 0.0), (0.45 * w, t), (0.16 * w, t), (0.0, t * (1.0 - fuller)), (-0.16 * w, t), (-0.45 * w, t)]
    return top + [(-x, -y) for x, y in top]


def _blade_station(s: float) -> tuple[float, float, float, float]:
    """(along, half width, half thickness, fuller depth) at s = 0 (guard) .. 1 (tip): a leaf."""
    width = np.interp(s, (0.0, 0.08, 0.45, 0.72, 0.9, 1.0), (0.36, 0.46, 0.7, 0.6, 0.34, 0.0))
    thick = np.interp(s, (0.0, 1.0), (0.14, 0.05))
    fuller = 0.55 * float(np.clip((0.72 - s) / 0.15, 0.0, 1.0))
    return BLADE_START + s * BLADE_LENGTH, float(width), float(thick), fuller


def _blade(mb, rig) -> None:
    """The leaf blade: lofted sections with hard edges, curving gently to the screen right."""
    G, d, up, side = rig.G, rig.d, rig.up, rig.side
    joint = rig.skin("staff")
    stations = [_blade_station(s) for s in (0.0, 0.08, 0.2, 0.35, 0.5, 0.62, 0.72, 0.82, 0.9, 0.96)]
    pos, uvs, jw, tris = [], [], [], []
    n = len(_blade_section(1.0, 1.0, 0.0)) + 1                    # a seam column closes the loop
    for along, w, t, f in stations:
        s = (along - BLADE_START) / BLADE_LENGTH
        centre = G + d * along + side * (0.45 * s * s)
        section = _blade_section(w, t, f)
        for k in range(n):
            x, y = section[k % (n - 1)]
            pos.append(centre + side * x + up * y)
            uvs.append(mb._uv("blade", 0.5 - 0.5 * x / max(w, 1e-3), s))
            jw.append(joint)
    for i in range(len(stations) - 1):
        for k in range(n - 1):
            a, b = i * n + k, i * n + k + 1
            tris += [(a, b, b + n), (a, b + n, a + n)]
    tip = len(pos)
    pos.append(G + d * TIP_ALONG + side * 0.45)
    uvs.append(mb._uv("blade", 0.5, 1.0))
    jw.append(joint)
    last = (len(stations) - 1) * n
    tris += [(last + k, last + k + 1, tip) for k in range(n - 1)]
    mb.triangles(pos, uvs, tris, jw, smooth_angle=28.0)


def _ring_pommel(mb, rig) -> None:
    """A steel ring at the butt, in the plane of the blade's flat (it reads in the toss)."""
    G, d, side = rig.G, rig.d, rig.side
    centre = G - d * 3.45
    radius, wire, steps = 0.52, 0.15, 12
    pts = [centre + (d * math.cos(a) + side * math.sin(a)) * radius
           for a in (2.0 * math.pi * i / steps for i in range(steps + 1))]
    _taper(mb, pts, (wire,) * len(pts), rig.up, "metal", rig.j("staff"))


def _taper(mb, points, radii, front, rect, joint) -> None:
    """A round rod through `points` whose radius goes through `radii` (one tube per segment)."""
    for i in range(len(points) - 1):
        seg = [Ring(tuple(points[i]), radii[i], radii[i], 0.0, joint),
               Ring(tuple(points[i + 1]), radii[i + 1], radii[i + 1], 1.0, joint)]
        mb.tube(seg, 6, points[i + 1] - points[i], front, rect, smooth_angle=70)


def _guard(mb, rig) -> None:
    """Collar, quillons sweeping forward toward the blade and ending in beads, and a garnet
    cabochon in a bezel on the collar's face."""
    G, d, up, side = rig.G, rig.d, rig.up, rig.side
    joint = rig.j("staff")
    M._along(mb, G, d, up, [(2.55, 0.62, 0.62), (2.75, 0.74, 0.64), (3.2, 0.66, 0.5), (3.4, 0.44, 0.24)], 10,
             "metal", joint, cap_end="cap_metal", smooth_angle=40)
    for sgn in (1.0, -1.0):
        arc = [G + d * (2.95 + 0.13 * k * k) + side * sgn * (0.6 + 0.27 * k) for k in range(5)]
        _taper(mb, arc, (0.24, 0.2, 0.17, 0.14, 0.12), up, "metal", joint)
        bead = arc[-1] + (arc[-1] - arc[-2]) * 0.4
        axis = arc[-1] - arc[-2]
        M._along(mb, bead, axis / np.linalg.norm(axis), up,
                 [(-0.2, 0.06, 0.06), (-0.1, 0.19, 0.19), (0.1, 0.19, 0.19), (0.2, 0.06, 0.06)], 6, "metal", joint)
    seat = G + d * 2.95 + up * 0.5
    M._along(mb, seat, up, d, [(0.0, 0.34, 0.34), (0.16, 0.34, 0.34), (0.2, 0.26, 0.26)], 10, "metal", joint)
    M._along(mb, seat, up, d, [(0.1, 0.27, 0.27), (0.22, 0.25, 0.25), (0.3, 0.16, 0.16), (0.34, 0.04, 0.04)], 10,
             "crystal", joint, smooth_angle=50)


def build(mb, rig):
    """The athame in the fist; returns the blade tip's offset from the grip."""
    G, d, up = rig.G, rig.d, rig.up
    joint = rig.j("staff")
    M._grip(mb, G, d, joint, -2.5, 2.6)
    M._along(mb, G, d, up, [(-2.98, 0.3, 0.3), (-2.85, 0.56, 0.56), (-2.5, 0.68, 0.68), (-2.3, 0.6, 0.6)], 10,
             "metal", joint, cap_start="cap_metal", smooth_angle=40)
    _ring_pommel(mb, rig)
    _guard(mb, rig)
    _blade(mb, rig)
    return d * TIP_ALONG + rig.side * 0.45


def paint(atlas, rng):
    """The blade: brushed steel with bright bevels, a darker fuller and an ember rune in it."""
    u, v = K.uv(atlas, "blade")
    h, w = u.shape
    brushed = N.spectral(rng, h, w, beta=1.2, aniso=(1.0, 12.0))
    steel = C.rgb((150, 154, 164)) * (0.85 + 0.25 * C.normalize01(brushed))[..., None]
    across = np.abs(u - 0.5) * 2.0
    bevel = C.smoothstep(0.62, 0.8, across)
    steel = C.lerp(steel, C.rgb((205, 210, 218)), (0.55 * bevel)[..., None])
    fuller = (1.0 - C.smoothstep(0.1, 0.16, across)) * (1.0 - C.smoothstep(0.66, 0.74, v))
    steel *= (1.0 - 0.35 * fuller)[..., None]
    rune = _rune_mask(u, v) * fuller
    steel = C.lerp(steel, C.rgb(RUNE), rune[..., None])
    T._paint(atlas.img, atlas.rects["blade"], steel)
    mp = atlas.masks("blade")
    mp[..., 0] = 0.75 - 0.3 * fuller
    mp[..., 1] = rune


def _rune_mask(u, v):
    """Glyphs down the fuller: a spine line broken into strokes with short ticks."""
    x = (u - 0.5) * 2.0
    cell = (v * 9.0) % 1.0
    in_run = (v > 0.06) & (v < 0.64)
    spine = (np.abs(x) < 0.035) & (cell > 0.12) & (cell < 0.88)
    tick = (np.abs(cell - 0.5) < 0.05) & (np.abs(x) < 0.09)
    chevron = np.abs(np.abs(x) * 1.6 - (cell - 0.25)) < 0.04
    return ((spine | tick | (chevron & (cell < 0.4))) & in_run).astype(np.float32)


# ===========================================================================
# Poses
# ===========================================================================

def _ready():
    """The ready hold: knife up and canted in, the flat turned a little to the eye."""
    return K.pose({"arm_r": Q.chain(Q.rx(-2.0), Q.ry(-2.0)), "hand_r": Q.chain(Q.rz(-4.0), Q.rx(-8.0))},
                  {"root": (0.3, 0.4, 0.0)})


def idle(rig, t, dur):
    """Ready hold, breathing, with the wrist rolling the blade a few degrees."""
    sway = K.breathe(t, dur, lift=0.08, pitch=0.5, yaw=0.35)
    roll = K.pose({"staff": K.spin(rig, 2.5 * K.wave(t, dur / 2.0)),
                   "hand_r": Q.chain(Q.rx(0.8 * K.wave(t, dur, 0.3)), Q.rz(1.2 * K.wave(t, dur / 2.0, 0.6)))})
    return K.add(K.add(_ready(), sway), roll)


def _home(rig):
    return idle(rig, 0.0, IDLE_SECONDS)


def _hand_rotation(rig, body):
    """World rotation of the right hand in a pose."""
    rot, move = body
    trans = {name: rig.sk.local[rig.j(name)] + np.asarray(off, np.float64) for name, off in move.items()}
    world_rot, _ = rig.sk.fk(rot, trans)
    return world_rot[rig.j("hand_r")]


def _tumble(rig, body, degrees: float, flight):
    """The knife out of the fist of `body`: spun `degrees` in the plane of the screen about its
    middle (end over end, as the player sees it) and moved by `flight` (view-space inches)."""
    to_hand = Q.conj(_hand_rotation(rig, body))
    spin = Q.axis_angle(Q.rotate(to_hand, (0.0, 0.0, 1.0)), degrees)
    middle = rig.d * 4.0
    offset = middle - Q.rotate(spin, middle) + Q.rotate(to_hand, flight)
    return K.pose({"staff": spin}, {"staff": tuple(offset)})


def draw(rig, t, dur):
    """Whipped up from below the screen with the blade laid over to the right and spinning once
    in the fingers; the wrist flicks it upright past the ready hold and settles."""
    home = _home(rig)
    low = K.add(K.lowered(15.0), K.pose({"hand_r": Q.chain(Q.ry(-70.0), Q.rz(40.0), Q.rx(15.0))}))
    rise = K.add(home, K.pose({"arm_r": Q.rx(4.0), "hand_r": Q.chain(Q.ry(-40.0), Q.rz(25.0))},
                              {"root": (2.4, -0.4, -0.4)}))
    flick = K.add(home, K.pose({"arm_r": Q.rx(-2.0), "hand_r": Q.chain(Q.rz(-10.0), Q.rx(-6.0))},
                               {"root": (0.2, 0.4, 0.3)}))
    body = K.keyframed([(0.0, low), (0.17, rise, K.ease_out), (0.27, flick, K.ease_in),
                        (dur, home, K.back_out)], t)
    roll = K.pose({"staff": K.spin(rig, -360.0 * (1.0 - K.ease_out((t - 0.03) / 0.27)))})
    return K.add(body, roll)


def _slash_keys(rig):
    """Wind-up at the right shoulder, the sweep through the lower middle, the follow-through
    and the low point the knife comes home from."""
    home = _home(rig)
    cocked = K.add(home, K.pose({"arm_r": Q.chain(Q.ry(-5.0), Q.rx(-4.0)),
                                 "hand_r": Q.chain(Q.ry(-10.0), Q.rz(14.0), Q.rx(-8.0))},
                                {"root": (-0.6, 0.4, -0.3)}))
    mid = K.add(home, K.pose({"arm_r": Q.chain(Q.ry(6.0), Q.rx(-2.0)),
                              "hand_r": Q.chain(Q.ry(16.0), Q.rz(-35.0), Q.rx(-2.0))},
                             {"root": (1.4, 0.0, 0.6)}))
    through = K.add(home, K.pose({"arm_r": Q.chain(Q.ry(12.0), Q.rx(-4.0)),
                                  "hand_r": Q.chain(Q.ry(26.0), Q.rz(-45.0), Q.rx(-2.0))},
                                 {"root": (2.6, 0.7, 0.6)}))
    past = K.add(through, K.pose({"arm_r": Q.ry(3.0), "hand_r": Q.chain(Q.ry(4.0), Q.rz(-6.0))},
                                 {"root": (0.4, -0.4, 0.0)}))
    low = K.add(home, K.pose({"arm_r": Q.rx(6.0), "hand_r": Q.chain(Q.rz(-6.0), Q.rx(8.0))},
                             {"root": (-0.2, -2.0, 0.0)}))
    return home, cocked, mid, through, past, low


def cast(rig, t, dur):
    """The slash: one frame of wind-up, two frames of sweep, a frame of follow-through, then
    the knife drops and comes home from below over the rest of the clip."""
    home, cocked, mid, through, past, low = _slash_keys(rig)
    return K.keyframed([(0.0, home), (0.033, cocked, K.ease_out), (0.067, mid, K.ease_in),
                        (0.1, through, K.linear), (0.133, past, K.ease_out),
                        (0.25, low, K.smooth), (dur, home, K.smooth)], t)


def cast_alt(rig, t, dur):
    """The stab: back to the hip, thrust at the crosshair, twist, tear free and settle."""
    home = _home(rig)
    aimed = K.add(home, K.pose({"arm_r": Q.chain(Q.ry(4.0), Q.rx(4.0)), "hand_r": Q.chain(Q.rx(26.0), Q.ry(6.0))}))
    hip = K.add(aimed, K.pose({"arm_r": Q.rx(-2.0)}, {"root": (-0.9, 0.5, -2.2)}))
    thrust = K.add(aimed, K.pose({"arm_r": Q.rx(-6.0)}, {"root": (1.0, 1.4, 2.6)}))
    lunge = K.add(thrust, K.pose(move={"root": (0.0, -0.1, 0.7)}))
    twist = K.add(lunge, K.pose({"staff": K.spin(rig, -80.0), "hand_r": Q.rz(-15.0)}))
    torn = K.add(home, K.pose({"staff": K.spin(rig, -30.0), "arm_r": Q.rx(3.0)}, {"root": (0.2, -0.9, -1.2)}))
    return K.keyframed([(0.0, home), (0.14, hip, K.smooth), (0.21, thrust, K.ease_in), (0.25, lunge, K.ease_out),
                        (0.36, twist, K.smooth), (0.46, torn, K.ease_in), (dur, home, K.back_out)], t)


def inspect(rig, t, dur):
    """Lay the blade across the view to show the rune, turn its edge to the eye, then toss it
    end over end and catch it."""
    home = _home(rig)
    show = K.add(home, K.pose({"arm_r": Q.chain(Q.ry(8.0), Q.rx(-4.0)),
                               "hand_r": Q.chain(Q.ry(10.0), Q.rz(-70.0), Q.rx(-6.0))},
                              {"root": (1.0, 1.6, 3.0)}))
    admire = K.add(show, K.pose({"hand_r": Q.chain(Q.rx(-5.0), Q.ry(-4.0))}, {"root": (0.2, 0.2, 0.0)}))
    edge = K.add(show, K.pose({"hand_r": Q.ry(-8.0), "staff": K.spin(rig, 85.0)}, {"root": (-0.2, 0.7, -0.8)}))
    sight = K.add(edge, K.pose({"hand_r": Q.ry(-4.0)}, {"root": (0.0, 0.1, -0.2)}))
    dip = K.add(show, K.pose({"arm_r": Q.rx(4.0), "hand_r": Q.rx(8.0)}, {"root": (0.0, -0.8, 0.0)}))
    toss = K.add(show, K.pose({"arm_r": Q.rx(-5.0), "hand_r": Q.rx(-10.0)}, {"root": (0.0, 0.6, 0.0)}))
    catch = K.add(show, K.pose({"arm_r": Q.rx(5.0), "hand_r": Q.rx(9.0)}, {"root": (0.0, -1.0, 0.0)}))
    under = K.add(K.blend(home, show, 0.2),                    # the way between: the blade passes under the crosshair
                  K.pose({"arm_r": Q.rx(10.0), "hand_r": Q.rx(14.0)}, {"root": (0.0, -1.2, 0.0)}))
    body = K.keyframed([(0.0, home), (0.2, under), (0.5, show), (1.0, admire), (1.45, edge), (2.0, sight),
                        (2.35, show), (2.5, dip), (2.6, toss, K.ease_out), (3.05, catch), (3.25, under),
                        (dur, home, K.back_out)], t)
    s = K.linear((t - 2.6) / 0.45)
    if 0.0 < s < 1.0:
        arc = math.sin(math.pi * s)
        turn = K.smooth((s - 0.1) / 0.8)
        body = K.add(body, _tumble(rig, body, 360.0 * turn, (3.2 * arc, 4.6 * arc, 3.4 * arc)))
    return body


ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", 0.4, False, cast),
    ("cast_alt", 0.62, False, cast_alt),
    ("inspect", 3.5, False, inspect),
]
EVENTS = [("cast", 2, "cast_release"), ("cast_alt", 7, "cast_release")]
