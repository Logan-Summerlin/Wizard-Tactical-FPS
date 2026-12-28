"""Fireball Staff, the rocket launcher: a thick staff of charred oak bound in iron, and on it a brazier in the shape of
a dragon's claw that holds a small sun. Everything about it moves slowly and heavily."""

import math

import numpy as np

from .. import models as M, quat as Q
from . import kit as K, paint as X

NAME = "v_fireball_staff"
CAST_INTERVAL = 0.75        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.8      # length the recharge clip is authored at
IDLE_SECONDS = 4.0
CAST_SECONDS = 0.75
INSPECT_SECONDS = 4.2
LEFT_HAND = True
WORLD_REACH = 16.0

# Distances along the grip axis from the grip point G (inches).
BOWL_START = 6.6            # the shaft enters the brazier bowl
COAL_BED = 9.0              # the bowl's rim, over a bed of coals
ORB_ALONG = 11.3            # centre of the ember orb, hovering in the claws above the coals
ORB_R = 1.22
SINK = 2.7                  # how far the orb sinks to hide under the coals
RINGS_ALONG = 6.4           # the loose iron rings, hung on `irons`
GRIP_ROLL = 90.0            # the left hand comes at the shaft from below and to the left
GRIP_L = 3.9                # where the left hand takes the shaft in the heave
PETAL_AZ = (0.0, 120.0, 240.0)  # flame tongues around the orb (degrees from `up`)
CLAW_AZ = (60.0, 180.0, 300.0)   # the talons, between the tongues

_D = M.STAFF_DIR
_UP, _SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))
_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)


def _radial(az: float) -> np.ndarray:
    a = math.radians(az)
    return _UP * math.cos(a) + _SIDE * math.sin(a)


def _orb_centre() -> np.ndarray:
    return _G + _D * ORB_ALONG


JOINTS = [("ember", "staff", tuple(_orb_centre())),
          *[(f"petal_{i}", "ember", tuple(_orb_centre() + _D * 0.55 + _radial(az) * 0.8))
            for i, az in enumerate(PETAL_AZ)], ("irons", "staff", tuple(_G + _D * RINGS_ALONG))]

RECTS = {
    "bowl": (0, 512, 256, 128),     # the brazier: u round it, rim at the top
    "coal": (256, 512, 128, 128),   # the bed of coals from above
    "flame": (0, 640, 128, 128),    # a tongue of fire, tip at the top
    "band": (128, 640, 128, 64),    # the iron strip wound round the shaft
}

IRON = X.Tone((78, 70, 82), dark=(48, 40, 54), light=(150, 138, 156), pen=(22, 14, 24))
BRASS = X.Tone((228, 160, 62), dark=(164, 92, 40), light=(255, 224, 138), pen=(86, 36, 20))
EMBER, HOT = (255, 122, 30), (255, 236, 150)

PALETTE = {
    "wood": X.Tone((74, 46, 40), dark=(46, 27, 28), light=(120, 78, 58), pen=(24, 12, 16)),
    "wrap": X.Tone((126, 48, 36)), "metal": IRON, "trim": BRASS,
    "crystal": X.Gem((214, 52, 14), EMBER, HOT),
    "sleeve": X.Tone((86, 40, 44)), "glove": X.Tone((132, 82, 60)), "glove_trim": X.Tone((176, 48, 28)),
    "glove_metal": BRASS, "glove_gem": X.Gem((190, 40, 12), EMBER, HOT), "stitch": (240, 188, 116),
    "ink": (38, 16, 20), "ink_glow": (150, 52, 26),
}


def _shaft(s) -> None:
    """Charred oak, knotty above the hand, an iron strip wound round it under a brass collar."""
    s.lathe([(-24.0, 0.66), (-10.0, 0.64), (-3.4, 0.62), (2.8, 0.60), (3.5, 0.66), (4.1, 0.74), (4.7, 0.66),
             (5.4, 0.70),
             (5.9, 0.78), (6.3, 0.70), (BOWL_START + 0.4, 0.72)], "wood", sides=22, caps=("cap_wood", None))
    s.lathe([(-26.4, 0.0), (-25.2, 0.42), (-24.4, 0.62), (-24.2, 0.84), (-23.4, 0.86), (-23.2, 0.68)], "trim")
    s.wrap(-2.9, 2.7, 0.63)
    knots = ((2.8, 3.5, 4.1, 4.7, 5.4, 5.9), (0.60, 0.66, 0.74, 0.66, 0.70, 0.78))
    turns = [s.at(a, float(np.interp(a, *knots)) + 0.02, 280.0 * (a - 3.2)) for a in np.linspace(3.2, 5.7, 26)]
    s.sweep(turns, (0.17, 0.07), "band", "staff", sides=4, up=s.radial(0.0), smooth_angle=50.0)
    s.lathe([(2.75, 0.70), (2.85, 0.90), (3.05, 0.94), (3.2, 0.80), (3.3, 0.72)], "trim", smooth=K.SOFT)
    s.lathe([(5.75, 0.74), (5.85, 0.95), (6.0, 1.02), (6.15, 0.95), (6.25, 0.80), (6.5, 0.84), (6.75, 0.74)], "trim")


def _irons(s) -> None:
    """Two loose rings under the bowl, a chain with a little flame-shaped charm on one of them."""
    s.torus(s.at(RINGS_ALONG - 0.95) - s.rig.up * 0.18, s.rig.d + s.rig.up * 0.22, 1.02, 0.10, "metal", "irons")
    s.torus(s.at(RINGS_ALONG - 0.55) - s.rig.up * 0.24, s.rig.d - s.rig.up * 0.16, 1.10, 0.09, "trim", "irons")
    top = s.at(RINGS_ALONG - 0.95, 1.05, 100.0)
    down = np.array([0.0, -1.0, 0.0])
    s.chain([top, top + down * 1.25], 0.17, 0.045, "metal", "irons")
    end = top + down * 1.35
    s.blade([end, end + down * 0.45, end + down * 1.15], [0.05, 0.30, 0.0], 0.16, "trim", "irons",
            face=(0.0, 0.0, -1.0))
    s.cut(end + down * 0.45, down, 0.13, 0.42, "crystal", "irons", sides=5)


def _bowl(s) -> None:
    """The brazier: a cast bowl with glowing slits, a brass lip and a crown of short iron flames round it."""
    s.lathe([(BOWL_START, 0.72), (6.95, 1.00), (7.35, 1.30), (7.9, 1.50), (8.45, 1.54), (COAL_BED, 1.42)], "bowl",
            sides=28,
            v=(1.0, 0.0))
    s.lathe([(COAL_BED - 0.12, 1.44), (COAL_BED - 0.02, 1.62), (COAL_BED + 0.14, 1.64), (COAL_BED + 0.22, 1.48),
             (COAL_BED + 0.10, 1.32)], "trim", sides=28)
    s.lathe([(COAL_BED - 0.05, 1.34), (COAL_BED + 0.22, 0.80), (COAL_BED + 0.30, 0.0)], "coal", sides=20, v=(0.0, 1.0))
    for k in range(9):
        az = 40.0 * k + 20.0
        if min(abs((az - c + 180.0) % 360.0 - 180.0) for c in CLAW_AZ) < 15.0:
            continue
        root = [s.at(8.6, 1.50, az), s.at(9.3, 1.86, az), s.at(10.0, 1.92, az + 5.0), s.at(10.7, 1.72, az + 12.0)]
        s.blade(root, [0.30, 0.34, 0.20, 0.0], 0.16, "metal", face=s.radial(az), upto=1)


def _claws(s) -> None:
    """Three talons from the bowl over the orb, a knuckle of brass on each and a spur on its back."""
    for az in CLAW_AZ:
        path = [s.at(7.0, 0.85, az), s.at(7.9, 1.66, az), s.at(9.2, 1.95, az), s.at(10.8, 2.22, az),
                s.at(12.5, 1.92, az), s.at(13.7, 1.02, az),
                s.at(14.2, 0.30, az)]
        s.sweep(path, [(0.20, 0.20), (0.36, 0.30), (0.34, 0.30), (0.27, 0.27), (0.22, 0.24), (0.14, 0.16), 0.0],
                "metal", "staff",
                sides=8, up=s.radial(az))
        s.torus(s.at(10.4, 2.17, az), s.rig.d + s.radial(az) * 0.12, 0.36, (0.10, 0.17), "trim", steps=16, upto=1)
        s.blade([s.at(10.9, 2.35, az), s.at(11.9, 2.95, az), s.at(12.8, 3.05, az)], [0.22, 0.16, 0.0], 0.20, "metal",
                face=s.radial(az + 90.0), upto=1)


def _orb(s) -> None:
    """The small sun on its own joint, and three tongues of fire that hug it, each with a lick beside it."""
    centre = _orb_centre()
    with s.no_outline():
        s.ball(centre, ORB_R, "crystal", "ember", sides=20)
    for i, az in enumerate(PETAL_AZ):
        joint = f"petal_{i}"
        for turn, high, wide in ((0.0, 3.3, 0.72), (38.0, 2.3, 0.46), (-34.0, 1.9, 0.40)):
            a = az + turn
            path = [centre + _D * z + _radial(a + bend) * r for z, r, bend in
                    ((-0.45, 1.02, 0.0), (0.2, 1.34, 4.0), (0.45 * high, 1.16, 14.0), (0.75 * high, 0.86, 6.0),
                     (high, 0.72, 24.0))]
            s.blade(path, [0.30 * wide, wide, 0.78 * wide, 0.36 * wide, 0.0], 0.20, "flame",
                    (joint, "ember", 0.75), face=_radial(a), v=(1.0, 0.0), upto=2 if turn == 0.0 else 1)


def build(s):
    """The object in the hand; returns the focus tip's offset from the grip."""
    _shaft(s)
    _irons(s)
    _bowl(s)
    _claws(s)
    _orb(s)
    return s.rig.d * ORB_ALONG


def paint(atlas, rng) -> None:
    """Embers in the grain of the oak, slits of light in the bowl, coals, tongues of fire."""
    _paint_shaft(atlas)
    _paint_bowl(atlas)
    _paint_coals(atlas, rng)
    u, v = K.uv(atlas, "flame")
    x = np.abs(u - 0.5) * 2.0
    heat = v - 0.75 * x + 0.05 * np.sin(v * 24.0)
    img = X.mix(X.flat(u, (232, 62, 16)), EMBER, X.edge(heat, -0.10, 0.01))
    img = X.mix(X.mix(img, (255, 184, 62), X.edge(heat, 0.24, 0.01)), HOT, X.edge(heat, 0.52, 0.01))
    atlas.put("flame", img, spec=0.0, illum=1.0, detail=0.5)
    u, v = K.uv(atlas, "band")
    band = X.mix(X.flat(u, IRON.base), IRON.light, X.edge(-np.abs(u - 0.5), -0.09, 0.02))
    dots = np.hypot(((v * 14.0) % 1.0) - 0.5, (u - 0.5) * 2.2) < 0.20
    atlas.put("band", X.mix(band, BRASS.base, dots), spec=0.4, detail=0.5)


def _paint_shaft(atlas) -> None:
    """Cracks in the char that glow toward the head."""
    u, v = K.uv(atlas, "wood")
    crack = np.zeros_like(u)
    for cu, top, length, bend in ((0.22, 0.01, 0.12, 2.0), (0.48, 0.03, 0.16, 3.1), (0.80, 0.0, 0.10, 4.0),
                                  (0.63, 0.12, 0.10, 1.2),
                                  (0.35, 0.16, 0.08, 5.0)):
        t = (v - top) / length
        zig = cu + 0.035 * np.sin(v * 95.0 + bend) + 0.02 * np.sin(v * 210.0 * bend)
        crack = np.maximum(crack, X.edge(0.016 * np.sqrt(np.clip(4.0 * t * (1.0 - t), 0.0, 1.0)) - np.abs(u - zig), 0.0,
                                         0.004))
    img = X.mix(atlas.img[K.T._region(atlas.rects["wood"])], EMBER, crack)
    atlas.put("wood", img, spec=0.0, detail=0.5)
    atlas.masks("wood")[..., 1] = crack


def _paint_bowl(atlas) -> None:
    """Cast iron with flame-shaped slits lit from inside, between two brass beads."""
    u, v = K.uv(atlas, "bowl")
    img = X.metal((u * 2.0) % 1.0, v, IRON, lines=False)
    x = ((u * 9.0) % 1.0) - 0.5
    rise = np.clip((v - 0.20) / 0.52, 0.0, 1.0)
    half = 0.24 * np.sin(math.pi * rise ** 0.62) * (v > 0.20) * (v < 0.72)
    slit = X.edge(half - np.abs(x - 0.07 * np.sin(rise * 5.0)), 0.0, 0.012)
    rim = X.edge(half + 0.055 * (half > 0.0) - np.abs(x - 0.07 * np.sin(rise * 5.0)), 0.0, 0.012)
    img = X.mix(img, IRON.pen, rim)
    img = X.mix(X.mix(img, EMBER, slit), HOT, slit * (v > 0.52))
    for at in (0.12, 0.80):
        img = X.mix(img, BRASS.pen, X.edge(-np.abs(v - at), -0.055, 0.006))
        img = X.mix(img, BRASS.base, X.edge(-np.abs(v - at), -0.036, 0.006))
        img = X.mix(img, BRASS.light, X.edge(-np.abs(v - at + 0.012), -0.012, 0.004))
    atlas.put("bowl", img, spec=0.4, detail=0.5)
    atlas.masks("bowl")[..., 1] = slit


def _paint_coals(atlas, rng) -> None:
    """Lumps of coal with fire between them."""
    u, v = K.uv(atlas, "coal")
    f1, f2, cell = K.N.worley(rng, *u.shape, 6, 6)
    lump = X.edge(f2 - f1, 0.16 * f2.max(), 0.02 * f2.max())
    img = X.mix(X.flat(u, EMBER), HOT, X.edge(-(f2 - f1), -0.07 * f2.max(), 0.02 * f2.max()))
    tone = np.where((cell % 3 == 0)[..., None], X.C.rgb((72, 44, 48)), X.C.rgb((44, 28, 36)))
    atlas.put("coal", X.mix(img, tone.astype(np.float32), lump), spec=0.0, detail=0.5)
    atlas.masks("coal")[..., 1] = 1.0 - lump


def _left_onto(rig, p, anchor, point, normal, thumb) -> K.Pose:
    """arm_l placed so the bind-pose hand point `anchor` lands on `point`, the palm faces `normal` and the thumb
    points along `thumb` (view space, for the posed rig p)."""
    elbow, _, af, n_b, a_b = K.LEFT_HAND_FRAME
    n_t = normal / np.linalg.norm(normal)
    a_t = thumb - n_t * float(np.dot(thumb, n_t))
    a_t /= np.linalg.norm(a_t)
    hand = float(np.dot(af, np.cross(n_b, a_b)))
    af_t = np.cross(n_t, a_t) * hand
    q1 = Q.between(af, af_t)
    q = Q.mul(Q.between(Q.rotate(q1, n_b), n_t), q1)
    wr, wp = rig.fk(p)
    root_inv = Q.conj(wr[rig.j("root")])
    elbow_w = point - Q.rotate(q, anchor - elbow)
    local = Q.rotate(root_inv, elbow_w - wp[rig.j("root")])
    return K.pose({"arm_l": Q.mul(root_inv, q)}, {"arm_l": local - elbow})


def _shaft_at(rig, p, along: float):
    """A point of the shaft and the shaft's direction in pose p."""
    wr, wp = rig.fk(p)
    staff = rig.j("staff")
    return wp[staff] + Q.rotate(wr[staff], rig.d * along), Q.rotate(wr[staff], rig.d)


def _grip_left(rig, p, along: float, roll: float = 0.0, gap: float = 0.0) -> K.Pose:
    """The left hand closed over the shaft at `along`, the thumb toward the butt."""
    point, axis = _shaft_at(rig, p, along)
    down = np.array([0.0, -1.0, 0.0])
    below = down - axis * float(np.dot(down, axis))
    below /= np.linalg.norm(below)
    below = Q.rotate(Q.axis_angle(axis, roll), below)
    _, wrist, af, n_b, _ = K.LEFT_HAND_FRAME
    anchor = wrist + af * 4.7 + n_b * 1.3
    return _left_onto(rig, p, anchor, point + below * gap, -below, -axis)


def _fire(rig, rise=0.0, spread=0.0, lift=0.0, spin=0.0, flick=(0.0, 0.0, 0.0), swing=0.0) -> K.Pose:
    """The ember and its rings: rise moves the orb along the shaft."""
    rot = {"ember": K.spin(rig, spin), "irons": Q.axis_angle(rig.side, swing)}
    move = {"ember": rig.d * rise}
    for i, az in enumerate(PETAL_AZ):
        move[f"petal_{i}"] = _radial(az) * (spread + flick[i]) + rig.d * (lift + 0.5 * flick[i])
    return rot, move


HOLD = K.pose({"root": Q.chain(Q.rx(1.0), Q.ry(-1.0)), "hand_r": Q.chain(Q.rx(-6.0), Q.ry(-6.0))},
              {"root": (-0.3, -0.8, -0.3)})


def _idle_fire(rig, t, dur) -> K.Pose:
    """The orb bobbing and turning once per loop, its tongues flickering, the rings swaying."""
    flick = tuple(0.05 * K.wave(t, p, ph) for p, ph in ((0.5, 0.0), (0.8, 0.3), (1.0, 0.6)))
    return _fire(rig, rise=0.07 * K.wave(t, 2.0) + 0.02 * K.wave(t, 0.5, 0.2), spin=360.0 * t / dur,
                 flick=flick, swing=2.5 * K.wave(t, dur, 0.85))


def _breathe(t: float, dur: float) -> K.Pose:
    return K.breathe(t, dur, lift=0.1, pitch=0.5, yaw=0.3)


def idle(rig, t, dur):
    """Low and heavy: a slow breath under the weight while the orb lives in its cage."""
    return K.merge(K.add(HOLD, _breathe(t, dur)), _idle_fire(rig, t, dur))


def _body(keys, t) -> K.Pose:
    """Arm and staff from keys of offsets layered on the hold; None keys stand for idle's first frame (breathing
    included), so a clip that ends on one hands over to idle without a pop."""
    rest = _breathe(0.0, IDLE_SECONDS)
    resolved = [(k[0], rest if k[1] is None else k[1], *k[2:]) for k in keys]
    return K.add(HOLD, K.keyframed(resolved, t))


def _fire_keys(rig, keys, t) -> K.Pose:
    """The ember keyed as _fire arguments [(time, dict), ...]; None stands for idle's first frame."""
    rest = _idle_fire(rig, 0.0, IDLE_SECONDS)
    resolved = [(k[0], rest if k[1] is None else _fire(rig, **k[1]), *k[2:]) for k in keys]
    return K.keyframed(resolved, t)


def _aimed(rig, delta, target) -> K.Pose:
    """delta with the wrist turned so that, layered on the hold, the staff points along target."""
    p = K.add(HOLD, delta)
    wr, _ = rig.fk(p)
    now = Q.rotate(wr[rig.j("staff")], rig.d)
    turn = Q.between(now, np.asarray(target, np.float64))
    arm = wr[rig.j("arm_r")]
    rot = dict(delta[0])
    rot["hand_r"] = Q.mul(Q.mul(Q.conj(arm), Q.mul(turn, arm)), rot.get("hand_r", Q.IDENTITY))
    return rot, delta[1]


def _cast_body(rig):
    """Keys of the heave: wind-back, the shove down-range (the release), the kick, the slow return."""
    heave = _aimed(rig, K.pose({"arm_r": Q.chain(Q.rx(-6.0), Q.ry(4.0))}, {"root": (0.8, 0.9, 3.4)}), (0.12, 0.28, 1.0))
    return [
        (0.0, None),
        (0.05, K.pose({"root": Q.rx(-1.0), "arm_r": Q.rx(4.0), "hand_r": Q.chain(Q.rx(-8.0), Q.ry(-4.0))},
                      {"root": (0.0, 0.3, -0.8)}), K.ease_out),
        (0.1, heave, K.ease_in),
        (0.167, K.pose({"root": Q.rx(-1.5), "arm_r": Q.rx(-2.0), "hand_r": Q.chain(Q.rx(-14.0), Q.ry(-5.0))},
                       {"root": (-0.2, 0.3, -1.9)}), K.back_out),
        (0.32, K.pose({"root": Q.rx(-1.0), "hand_r": Q.rx(-6.0)}, {"root": (0.0, 0.15, -0.7)})),
        (0.5, K.pose({"root": Q.rx(1.0), "arm_r": Q.rx(1.5), "hand_r": Q.rx(2.0)}, {"root": (0.0, -0.4, 0.1)})),
        (CAST_SECONDS, None),
    ]


CAST_FIRE = [
    (0.0, None),
    (0.05, dict(rise=-0.25, spread=-0.1, swing=12.0), K.ease_out),
    (0.1, dict(rise=0.5, spread=0.3, lift=0.5, swing=-25.0), K.ease_in),
    (0.167, dict(rise=-0.5, spread=0.25, lift=0.2, swing=30.0), K.ease_out),
    (0.3, dict(rise=0.15, spread=0.05, swing=-15.0)),
    (0.48, dict(rise=-0.05, swing=6.0)),
    (CAST_SECONDS, None),
]
CAST_LEFT = [(0.0, 0.0), (0.1, 1.0, K.ease_out), (0.22, 1.0), (0.33, 0.0, K.ease_in)]   # in view
CAST_GAP = [(0.0, 2.0), (0.1, 0.0, K.ease_in), (0.2, 0.0), (0.28, 2.0, K.ease_out)]  # off the shaft


def cast(rig, t, dur):
    body = _body(_cast_body(rig), t)
    w = K.track(CAST_LEFT, t)
    if w > 0.0:
        body = K.raise_left(body, _grip_left(rig, body, GRIP_L, roll=GRIP_ROLL, gap=K.track(CAST_GAP, t)), w)
    return K.merge(body, _fire_keys(rig, CAST_FIRE, t))


def _left_cup(rig, p, gap: float = 0.0) -> K.Pose:
    """The left hand cupped round the far side of the brazier from the screen left, `gap` further out."""
    wr, wp = rig.fk(p)
    staff = rig.j("staff")
    centre = wp[staff] + Q.rotate(wr[staff], rig.d * (COAL_BED + 0.6))
    axis = Q.rotate(wr[staff], rig.d)
    side = np.array([0.45, -0.1, 0.9])
    out = side - axis * float(np.dot(side, axis))
    out /= np.linalg.norm(out)
    _, wrist, af, n_b, a_b = K.LEFT_HAND_FRAME
    anchor = wrist + af * 4.0 + n_b * 1.5
    thumb = np.cross(axis, -out) * float(np.dot(af, np.cross(n_b, a_b)))  # so the fingers point up the staff
    return _left_onto(rig, p, anchor, centre + out * (1.7 + gap), -out, thumb)


DRAW_BODY = [
    (0.0, K.pose({"root": Q.chain(Q.rx(11.0), Q.rz(-10.0)), "hand_r": Q.rx(16.0)}, {"root": (-1.5, -3.0, -2.0)})),
    (0.18, K.pose({"root": Q.chain(Q.rx(3.0), Q.rz(-3.0)), "hand_r": Q.rx(9.0)}, {"root": (-0.3, -1.2, -0.6)}),
     K.ease_in),
    (0.33, K.pose({"root": Q.rx(-1.5), "hand_r": Q.rx(-5.0)}, {"root": (0.0, 0.5, 0.2)})),
    (0.43, K.pose({"root": Q.rx(0.8), "hand_r": Q.rx(2.5)}, {"root": (0.0, -0.3, 0.0)})),
    (K.DEPLOY_SECONDS, None),
]
DRAW_FIRE = [
    (0.0, dict(rise=-1.6, spread=-0.15, lift=-0.4, swing=25.0)),
    (0.2, dict(rise=-1.2, spread=-0.1, lift=-0.3, swing=28.0)),
    (0.34, dict(rise=0.35, spread=0.2, lift=0.3, swing=-20.0), K.back_out),
    (0.43, dict(rise=-0.12, spread=0.0, swing=9.0)),
    (K.DEPLOY_SECONDS, None),
]


def draw(rig, t, dur):
    """Hauled up from below: slow to start, a heave over the top, a sag, home; the orb lags and drops in."""
    return K.merge(_body(DRAW_BODY, t), _fire_keys(rig, DRAW_FIRE, t))


def _recharge_body(rig):
    """Planted upright with the dark brazier up by the face, a kick from the flare, shouldered again."""
    plant = _aimed(rig, K.pose({"arm_r": Q.chain(Q.rx(-35.0), Q.rz(8.0))}, {"root": (2.0, -8.0, 6.0)}),
                   (-0.05, 0.85, 0.52))
    lean = K.add(plant, K.pose({"root": Q.ry(1.5), "hand_r": Q.rz(-4.0)}, {"root": (0.2, 0.1, 0.0)}))
    kick = K.add(plant, K.pose({"hand_r": Q.rx(-5.0)}, {"root": (-0.2, 0.4, -0.8)}))
    return [
        (0.0, None),
        (0.4, plant, K.ease_in),
        (0.52, K.add(plant, K.pose(move={"root": (0.0, -0.25, 0.0)})), K.ease_out),
        (0.62, plant),
        (1.55, lean),
        (1.8, kick, K.ease_out),
        (2.05, plant),
        (2.45, K.pose({"root": Q.rx(-1.5), "hand_r": Q.rx(-3.0)}, {"root": (0.0, 0.45, 0.0)}), K.ease_out),
        (2.62, K.pose({"root": Q.rx(0.6), "hand_r": Q.rx(1.0)}, {"root": (0.0, -0.22, 0.0)})),
        (RECHARGE_SECONDS, None),
    ]


DARK = dict(rise=-SINK, spread=-0.35, lift=-0.8)
RECHARGE_FIRE = [
    (0.0, None),
    (0.15, dict(rise=-0.3, spread=-0.1, swing=-8.0)),
    (0.45, dict(DARK, swing=26.0), K.ease_in),
    (0.62, dict(DARK, swing=-12.0)),
    (0.8, dict(DARK, swing=5.0)),
    (1.05, dict(DARK)),
    (1.25, dict(rise=-SINK + 0.9, spread=-0.15, lift=-0.5), K.ease_out),  # the ember catches
    (1.45, dict(rise=-SINK + 1.3, spread=-0.1, lift=-0.3)),
    (1.62, dict(rise=-1.0, spread=0.0, lift=0.0)),
    (1.8, dict(rise=0.3, spread=0.45, lift=0.75, swing=-14.0), K.back_out),  # swells and flares
    (2.05, dict(rise=0.1, spread=0.12, lift=0.2, swing=10.0)),
    (2.45, dict(rise=-0.15, spread=0.0, swing=-12.0)),
    (2.62, dict(rise=0.06, swing=5.0)),
    (RECHARGE_SECONDS, None),
]
RECHARGE_LEFT = [(0.0, 0.0), (0.45, 0.0), (0.75, 1.0, K.ease_out), (1.78, 1.0), (2.05, 0.0, K.ease_in)]
RECHARGE_GAP = [(0.45, 3.0), (0.75, 0.0, K.ease_out), (1.62, 0.0), (1.8, 2.2, K.ease_out)]


def recharge(rig, t, dur):
    body = _body(_recharge_body(rig), t)
    w = K.track(RECHARGE_LEFT, t)
    if w > 0.0:
        fan = 0.45 * max(0.0, math.sin(2.0 * math.pi * (t - 0.8) / 0.27)) if 0.8 < t < 1.61 else 0.0
        body = K.raise_left(body, _left_cup(rig, body, K.track(RECHARGE_GAP, t) + fan), w)
    return K.merge(body, _fire_keys(rig, RECHARGE_FIRE, t))


def _inspect_body(rig):
    """The brazier turned up to the face and rolled in the hand, then the shaft across the view for two knocks of
    the left hand, then home."""
    show = _aimed(rig, K.pose({"arm_r": Q.chain(Q.rx(-30.0), Q.rz(10.0))}, {"root": (2.0, -9.0, 1.0)}),
                  (0.26, 0.87, 0.41))
    knock = _aimed(rig, K.pose({"arm_r": Q.chain(Q.rx(-10.0), Q.ry(15.0))}, {"root": (0.5, 2.0, 1.0)}),
                   (0.5, 0.25, 0.8))
    turned = K.add(show, K.pose({"staff": K.spin(rig, 50.0), "root": Q.ry(1.5)}))
    back = K.add(show, K.pose({"staff": K.spin(rig, -35.0), "root": Q.ry(-1.0)}, {"root": (0.0, 0.2, -0.3)}))
    jolt = K.add(knock, K.pose({"hand_r": Q.rx(4.0)}, {"root": (0.0, -0.25, 0.1)}))
    return [
        (0.0, None),
        (0.6, show),
        (1.3, turned),
        (2.0, back),
        (2.45, knock),
        (2.7, knock),
        (2.76, jolt, K.ease_out),
        (2.98, knock),
        (3.12, knock),
        (3.18, jolt, K.ease_out),
        (3.45, knock),
        (3.85, K.pose({"root": Q.rx(0.8), "hand_r": Q.rx(1.5)}, {"root": (0.0, -0.25, 0.0)})),
        (INSPECT_SECONDS, None),
    ]


INSPECT_FIRE = [
    (0.0, None),
    (0.6, dict(rise=0.15, spread=0.1, lift=0.15, spin=60.0)),
    (2.0, dict(rise=-0.1, spread=0.05, spin=200.0)),
    (2.7, dict(spin=230.0, swing=-10.0)),
    (2.8, dict(rise=-0.3, spin=232.0, swing=22.0), K.ease_out),
    (3.12, dict(rise=0.05, spin=250.0, swing=-12.0)),
    (3.22, dict(rise=-0.3, spin=252.0, swing=24.0), K.ease_out),
    (3.6, dict(rise=0.1, spin=300.0, swing=-9.0)),
    (3.9, dict(spin=340.0, swing=4.0)),
    (INSPECT_SECONDS, None),
]
INSPECT_LEFT = [(0.0, 0.0), (2.1, 0.0), (2.5, 1.0, K.ease_out), (3.3, 1.0), (3.6, 0.0, K.ease_in)]
INSPECT_GAP = [(2.1, 3.0), (2.5, 1.6), (2.62, 1.8), (2.74, 0.0, K.ease_in), (2.92, 1.6, K.ease_out),
               (3.04, 1.8), (3.16, 0.0, K.ease_in), (3.4, 2.5, K.ease_out)]


def inspect(rig, t, dur):
    body = _body(_inspect_body(rig), t)
    w = K.track(INSPECT_LEFT, t)
    if w > 0.0:
        body = K.raise_left(body, _grip_left(rig, body, 4.6, roll=GRIP_ROLL, gap=K.track(INSPECT_GAP, t)), w)
    return K.merge(body, _fire_keys(rig, INSPECT_FIRE, t))


ANIMS = K.clips(idle=(IDLE_SECONDS, idle), draw=draw, cast=(CAST_SECONDS, cast),
                recharge=(RECHARGE_SECONDS, recharge), inspect=(INSPECT_SECONDS, inspect))
EVENTS = [("cast", 3, "cast_release")]
