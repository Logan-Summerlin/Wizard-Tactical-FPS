"""Hand Crossbow viewmodel: a one-shot pistol crossbow and the reload after every bolt.

The object: a leather-wrapped pistol grip (the shaft the right hand closes around) under a
walnut tiller that runs level toward the target; a recurved dark-steel prod through the front
of the tiller, a waxed string, a steel nut that holds the string drawn, a trigger lever and a
foot stirrup; one bolt (steel head with a small rune, grey fletching) lies in the groove.

How it moves: idle holds it cocked and loaded, very still. The shot snaps the string forward,
the bolt is gone, the limbs and string quiver while the crossbow kicks up and back; it then
stays empty until the recharge: the crossbow tilts toward the left hand, which hooks the
string and hauls it back onto the nut, drops away for a bolt, lays it in the groove, presses
it home and leaves. Inspect sights along the bolt, then rolls it over and flicks the string.
The cast clip lasts the whole cast interval: the automatic recharge starts only once the
interval has passed (game/shared/spell_cast.cpp), and a shorter clip would cut back to a
loaded idle in between.

Parts are hidden and moved with rotations only, so the clip checks (which compare joint
positions) see a loaded crossbow at every clip boundary:
  * the string's nock is skinned half to `string_a` and half to `string_b`, both on the
    prod's centre; turning them by +a and -a about the tiller's up axis pulls the nock
    straight toward the prod by cos(a) (the side swings cancel): cos(a) = 1 is drawn;
  * the bolt is skinned the same way to `bolt_a` / `bolt_b` in the prod binding; +90 / -90
    degrees about the side axis folds it into the binding, where it cannot be seen;
  * `limb_l` / `limb_r` swing the prod's arms forward when the string is let down.
"""

from __future__ import annotations

import math

import numpy as np

from .. import models as M
from .. import modeltex as T
from .. import quat as Q
from ..mesh import Ring
from . import kit as K

NAME = "v_hand_crossbow"
SHOWS = "a hand crossbow: walnut tiller, steel prod, one bolt in the groove"
CAST_INTERVAL = 1.6        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 1.6     # length the recharge clip is authored at
LEFT_HAND = True
IDLE_SECONDS = 2.0
CAST_SECONDS = 1.6         # the shot, then empty until the recharge starts (one interval after the shot)
INSPECT_SECONDS = 4.0

# ---------------------------------------------------------------------------
# The object's frame (view space, inches, bind pose). The grip runs along the rig's grip axis;
# the tiller is tilted down from it so that it lies level.
# ---------------------------------------------------------------------------
_G = np.array([p for n, _, p in M.VSTAFF_JOINTS if n == "staff"][0], np.float64)
_D = M.STAFF_DIR
_UP_D, SIDE = M._perp_basis(_D, np.array([0.0, 1.0, 0.0]))     # SIDE: toward the screen's right
_TILT = math.radians(10.0)
_YAW = 8.0                                                      # degrees turned right of the grip axis
FWD = Q.rotate(Q.axis_angle(_UP_D, -_YAW), _D * math.cos(_TILT) - _UP_D * math.sin(_TILT))   # toward the target
SIDE = Q.rotate(Q.axis_angle(_UP_D, -_YAW), SIDE)
UP = np.cross(SIDE, FWD)                                        # the tiller's top
TILLER = _G + _D * 1.9 + _UP_D * 2.15                           # the tiller's axis above the front of the fist


def _at(f: float, u: float = 0.0, s: float = 0.0) -> np.ndarray:
    """A point f along the tiller, u above its axis, s to its right."""
    return TILLER + FWD * f + UP * u + SIDE * s


TILLER_TOP = 0.42
NUT_F, REST_F, PROD_F = 0.4, 5.9, 7.2       # the string drawn (on the nut), let down, and the prod
PROD_U, PROD_SPAN, PROD_SWEEP = 0.36, 4.6, 1.35
BOLT_U, BOLT_LEN = 0.72, 8.0
LIMB_REST = 9.0                             # degrees the limbs swing forward when the string is let down
PIVOT = _at(PROD_F, PROD_U)                 # string and limb joints: the prod's centre
BOLT_PIVOT = _at(PROD_F, 0.25)              # bolt joints: inside the prod binding
NOCK = _at(NUT_F, BOLT_U)                   # the string's centre, drawn
BOLT_GRIP = _at(NUT_F + 3.4, BOLT_U)        # where the left hand pinches the bolt
DRAW = PROD_F - NUT_F                       # the nock's distance from the prod, drawn

JOINTS = [(n, "staff", tuple(PIVOT)) for n in ("string_a", "string_b", "limb_l", "limb_r")]
JOINTS += [(n, "staff", tuple(BOLT_PIVOT)) for n in ("bolt_a", "bolt_b")]

RECTS = {
    "string": (0, 144, 16, 32),        # waxed linen: u around, v along
    "fletch": (16, 144, 32, 32),       # a grey goose vane: u along the bolt, v out from the shaft
    "bolt": (48, 144, 16, 64),         # pale ash shaft, nock at the top, head at the bottom
}
PALETTE = {
    "metal": (70, 72, 78),             # dark steel: prod, nut, plates, stirrup
    "wrap": (84, 56, 36),
    "wood": [(0.0, (34, 22, 16)), (0.4, (60, 38, 26)), (0.75, (84, 56, 36)), (1.0, (104, 72, 48))],
    # The gloves (glove.py). Tan leather, dark brown trim, steel.
    "sleeve": (58, 56, 50), "glove": (126, 94, 60), "glove_dark": (74, 52, 36), "glove_trim": (82, 48, 30),
    "glove_metal": (138, 140, 148), "glove_gem": (186, 140, 255),
}


# ===========================================================================
# Object
# ===========================================================================

def _tube(mb, points, radii, rect, skin, sides=8, front=None, caps=(None, None), smooth=60.0):
    """A tube through `points` with (side, front) radii per point, all skinned to `skin`."""
    axis = points[-1] - points[0]
    rings = [Ring(tuple(p), rs, rf, i / (len(points) - 1), *skin) for i, (p, (rs, rf)) in enumerate(zip(points, radii))]
    mb.tube(rings, sides, axis, UP if front is None else front, rect, cap_start=caps[0], cap_end=caps[1],
            smooth_angle=smooth)


def _box(mb, centre, half, rect, skin):
    """A box in the tiller's frame: half sizes across, up and along."""
    mb.box(centre, half, axes=(SIDE, UP, FWD), rects={"*": rect}, joint=skin)


def _grip_and_tiller(mb, rig):
    """Pistol grip, pommel, the neck up to the tiller, the tiller with its groove rails."""
    staff = rig.skin("staff")
    M._grip(mb, _G, _D, rig.j("staff"), -2.6, 2.3)
    _tube(mb, [_G + _D * a for a in (-3.35, -3.15, -2.6)], [(0.32, 0.32), (0.66, 0.66), (0.6, 0.6)], "metal",
          staff, 10, front=_UP_D, caps=("cap_metal", None))
    neck = [_G + _D * 2.2, _G + _D * 2.6 + _UP_D * 0.9, _at(1.5, -0.25)]
    _tube(mb, neck, [(0.5, 0.62), (0.48, 0.55), (0.4, 0.45)], "wood", staff, 8, front=FWD, caps=("cap_wood", None))
    prof = [(-2.0, 0.24, 0.3), (-1.7, 0.36, 0.46), (-0.9, 0.4, 0.46), (6.6, 0.38, 0.42), (8.0, 0.3, 0.34)]
    _tube(mb, [_at(f) for f, _, _ in prof], [(s, u) for _, s, u in prof], "wood", staff, 8,
          caps=("cap_wood", "cap_wood"), smooth=50.0)
    for s in (-0.25, 0.25):
        _box(mb, _at(3.6, TILLER_TOP + 0.04, s), (0.09, 0.08, 3.3), "wood", staff)


def _lock(mb, rig):
    """Steel side plates, the nut that holds the drawn string, and the trigger lever."""
    staff = rig.skin("staff")
    for s in (-0.42, 0.42):
        _box(mb, _at(NUT_F + 0.3, 0.02, s), (0.03, 0.38, 1.0), "metal", staff)
    _tube(mb, [_at(NUT_F - 0.25, 0.48, -0.36), _at(NUT_F - 0.25, 0.48, 0.36)], [(0.28, 0.28)] * 2, "metal", staff,
          10, front=UP, caps=("cap_metal", "cap_metal"))
    lever = [_at(2.6, -0.3), _at(2.4, -0.85), _at(1.95, -1.15)]
    for a, b in zip(lever, lever[1:]):
        _tube(mb, [a, b], [(0.09, 0.14)] * 2, "metal", staff, 5, front=FWD, caps=("cap_metal", "cap_metal"))


def _prod_point(s: float) -> np.ndarray:
    return _at(PROD_F - PROD_SWEEP * (s / PROD_SPAN) ** 2, PROD_U, s)


def _prod(mb, rig):
    """The recurved steel prod (each arm bends with its limb joint), its binding and the stirrup."""
    staff = rig.j("staff")
    for limb, sign in (("limb_r", 1.0), ("limb_l", -1.0)):
        ss = [sign * PROD_SPAN * i / 7 for i in range(8)]
        pts = [_prod_point(s) for s in ss]
        rings = [Ring(tuple(p), 0.15 - 0.05 * i / 7, 0.27 - 0.1 * i / 7, i / 7, rig.j(limb), staff,
                      min(1.0, (i / 7) ** 1.4)) for i, p in enumerate(pts)]
        mb.tube(rings, 6, SIDE * sign, UP, "metal", cap_end="cap_metal", smooth_angle=55)
    _box(mb, _at(PROD_F, PROD_U - 0.05), (0.56, 0.38, 0.4), "wrap", rig.skin("staff"))
    stirrup = [_at(7.6, -0.1, -0.4), _at(8.5, -0.3, -0.72), _at(9.3, -0.42, -0.55), _at(9.6, -0.46, 0.0),
               _at(9.3, -0.42, 0.55), _at(8.5, -0.3, 0.72), _at(7.6, -0.1, 0.4)]
    M._through(mb, stirrup, 0.08, UP, "metal", staff, sides=5)


def _string(mb, rig):
    """Two straight runs from the limb tips to the nock (half string_a, half string_b)."""
    nock = (rig.j("string_a"), rig.j("string_b"), 0.5)
    for limb, sign in (("limb_r", 1.0), ("limb_l", -1.0)):
        tip = _prod_point(sign * PROD_SPAN) - FWD * 0.05
        rings = [Ring(tuple(tip), 0.05, 0.05, 0.0, rig.j(limb)), Ring(tuple(NOCK), 0.05, 0.05, 1.0, *nock)]
        mb.tube(rings, 4, NOCK - tip, UP, "string", smooth_angle=70)
    _box(mb, NOCK, (0.35, 0.07, 0.07), "string", nock)                 # the serving at the nock


def _bolt(mb, rig):
    """The bolt in the groove: shaft, steel head with a rune band, two vanes in a V."""
    skin = (rig.j("bolt_a"), rig.j("bolt_b"), 0.5)
    f0 = NUT_F + 0.05
    head = f0 + BOLT_LEN - 1.3
    _tube(mb, [_at(f0, BOLT_U), _at(head + 0.05, BOLT_U)], [(0.11, 0.11)] * 2, "bolt", skin, 6, caps=("cap_wood", None))
    _tube(mb, [_at(head - 0.25, BOLT_U), _at(head, BOLT_U)], [(0.125, 0.125)] * 2, "crystal", skin, 6)
    tip = [(head, 0.13), (head + 0.15, 0.2), (head + 0.7, 0.14), (head + 1.3, 0.01)]
    _tube(mb, [_at(f, BOLT_U) for f, _ in tip], [(r, r) for _, r in tip], "metal", skin, 4, smooth=20.0)
    for side in (-1.0, 1.0):
        out = UP * math.cos(math.radians(50.0)) + SIDE * side * math.sin(math.radians(50.0))
        base = _at(f0 + 0.35, BOLT_U)
        quad = [base + FWD * f + out * r for f, r in ((0.0, 0.1), (1.9, 0.1), (1.5, 0.42), (0.2, 0.4))]
        uvs = [mb._uv("fletch", u, v) for u, v in ((0.0, 1.0), (1.0, 1.0), (0.8, 0.0), (0.1, 0.0))]
        mb.triangles(quad, uvs, [(0, 1, 2), (0, 2, 3), (0, 2, 1), (0, 3, 2)], [skin] * 4, smooth_angle=10.0)


def build(mb, rig):
    """The crossbow in the hand; returns the focus tip (the bolt's point) as an offset from the grip."""
    _grip_and_tiller(mb, rig)
    _lock(mb, rig)
    _prod(mb, rig)
    _string(mb, rig)
    _bolt(mb, rig)
    return _at(NUT_F + 0.05 + BOLT_LEN, BOLT_U) - _G


def paint(atlas, rng):
    """The string, the vanes and the bolt shaft."""
    u, v = K.uv(atlas, "string")
    h, w = u.shape
    twist = 0.88 + 0.12 * np.sin((u * 2.0 + v * 6.0) * 2.0 * np.pi)
    atlas.put("string", T._cloth(rng, h, w, (196, 184, 152), var=0.06, weave=False) * twist[..., None], spec=0.12)
    u, v = K.uv(atlas, "fletch")
    h, w = u.shape
    barbs = 0.85 + 0.15 * np.sin((u * 3.0 + v * 1.2) * 18.0 * np.pi)
    vane = T._cloth(rng, h, w, (150, 150, 146), var=0.08, weave=False) * barbs[..., None]
    band = (np.abs(u - 0.62) < 0.1)[..., None]
    atlas.put("fletch", np.where(band, vane * 0.35, vane), spec=0.02)
    u, v = K.uv(atlas, "bolt")
    h, w = u.shape
    shaft = T._cloth(rng, h, w, (156, 126, 88), var=0.08, weave=False)
    shaft *= (0.9 + 0.1 * np.sin(u * 7.0 * np.pi))[..., None]
    atlas.put("bolt", np.where((v < 0.05)[..., None], shaft * 0.4, shaft), spec=0.06)


# ===========================================================================
# Parts: string, limbs and bolt as joint rotations
# ===========================================================================

def _string_pose(nock_f: float, pluck: float = 0.0):
    """String and limbs with the nock at nock_f along the tiller (NUT_F drawn .. REST_F let down);
    pluck tilts the nock up (degrees about the prod) for a vibration."""
    a = math.degrees(math.acos(min(1.0, max(0.0, (PROD_F - nock_f) / DRAW))))
    let_down = (nock_f - NUT_F) / (REST_F - NUT_F)
    tilt = Q.axis_angle(SIDE, -pluck)
    return {"string_a": Q.chain(tilt, Q.axis_angle(UP, a)), "string_b": Q.chain(tilt, Q.axis_angle(UP, -a)),
            "limb_r": Q.axis_angle(UP, LIMB_REST * let_down), "limb_l": Q.axis_angle(UP, -LIMB_REST * let_down)}


def _bolt_pose(rot=Q.IDENTITY, at=BOLT_PIVOT, fold: float = 0.0):
    """The bolt turned by rot about its pivot moved to `at`; fold 90 hides it in the binding."""
    move = np.asarray(at, np.float64) - BOLT_PIVOT
    return ({"bolt_a": Q.chain(rot, Q.axis_angle(SIDE, fold)), "bolt_b": Q.chain(rot, Q.axis_angle(SIDE, -fold))},
            {"bolt_a": move, "bolt_b": move})


def _merge(*poses):
    """Poses of different joints combined into one."""
    rot, move = {}, {}
    for r, m in poses:
        rot.update(r)
        move.update(m)
    return rot, move


# ===========================================================================
# Left hand: placed by its grab point, in the crossbow's frame
# ===========================================================================

_E_L = np.array(K.LEFT_JOINTS[0][2], np.float64)
_W_L = np.array(K.LEFT_JOINTS[1][2], np.float64)
_AF = (_W_L - _E_L) / np.linalg.norm(_W_L - _E_L)
_PALM, _THUMB = M._perp_basis(_AF, np.array([-1.0, -0.2, 0.0]))
_THUMB = -_THUMB if _THUMB[1] < 0.0 else _THUMB
SHOULDER = np.array([6.0, -28.0, 8.0])                  # the left forearm comes from down here
GRAB = _W_L + _AF * 5.0 + _THUMB * 0.9 + _PALM * 1.2     # inside the curled fingers, by the thumb


def _turn(axis0, side0, axis, side):
    """The rotation that takes direction axis0 to `axis` and turns side0 (perpendicular to it)
    toward `side`."""
    axis = np.asarray(axis, np.float64) / np.linalg.norm(axis)
    q1 = Q.between(axis0, axis)
    n = Q.rotate(q1, side0)
    p = np.asarray(side, np.float64) - axis * float(np.dot(side, axis))
    ang = math.degrees(math.atan2(float(np.dot(np.cross(n, p), axis)), float(np.dot(n, p))))
    return Q.chain(Q.axis_angle(axis, ang), q1)


def _hand_rot(fingers, palm):
    """The left hand turned from its bind pose so its fingers point along `fingers` and its palm
    faces `palm`."""
    return _turn(_AF, _PALM, fingers, palm)


HOOK = _hand_rot(SIDE - UP * 0.35 + FWD * 0.25, -FWD - UP * 0.2)  # fingers over the string, palm back
HOLD = _hand_rot(SIDE - UP * 0.5, -UP + SIDE * 0.2)                 # pinching the bolt from above
REACH = _hand_rot(SIDE * 0.6 + FWD + UP * 0.2, -SIDE)               # open, coming up from below


def _lh(at, rot, reach: float = 1.0):
    """A left-hand key: the grab point at `at` with the hand turned by rot (crossbow frame);
    reach 0 leaves the arm stowed below the screen as idle has it."""
    return ({"_lh": rot}, {"_lh": np.asarray(at, np.float64), "_reach": np.array([reach, 0.0, 0.0])})


def _on_string(nock_f: float):
    """The left hand hooked on the string with the nock at nock_f."""
    return _lh(_at(nock_f, BOLT_U + 0.25, 0.1), HOOK)


def _on_bolt(rot=Q.IDENTITY, at=BOLT_PIVOT):
    """The left hand pinching the bolt, the bolt turned by rot and its pivot at `at`."""
    return _lh(at + Q.rotate(rot, BOLT_GRIP - BOLT_PIVOT), Q.chain(rot, HOLD))


def _bolt_from_hand(lh):
    """The bolt held in the hand (inverse of _on_bolt)."""
    rot = Q.chain(lh[0]["_lh"], Q.conj(HOLD))
    return rot, lh[1]["_lh"] - Q.rotate(rot, BOLT_GRIP - BOLT_PIVOT)


def _nock_from_hand(lh) -> float:
    """Where along the tiller the hooked hand holds the nock."""
    return float(np.dot(lh[1]["_lh"] - TILLER, FWD))


def _world(rig, pose):
    """World rotations and positions of every joint for a pose."""
    rot, move = pose
    local = rig.sk.local
    trans = {n: local[rig.j(n)] + np.asarray(m, np.float64) for n, m in move.items()}
    return rig.sk.fk(rot, trans)


def _left_arm(rig, body, lh):
    """arm_l and hand_l that put the hand's grab point where lh says, on the posed crossbow."""
    wr, wp = _world(rig, body)
    rs, ps = wr[rig.j("staff")], wp[rig.j("staff")]
    hand = Q.chain(rs, lh[0]["_lh"])
    wrist = ps + Q.rotate(rs, lh[1]["_lh"] - _G) - Q.rotate(hand, GRAB - _W_L)
    arm = _hand_rot(wrist - SHOULDER, Q.rotate(hand, _PALM))       # the forearm points from the shoulder
    elbow = wrist - Q.rotate(arm, _W_L - _E_L)
    root_r, root_p = wr[rig.j("root")], wp[rig.j("root")]
    inv = Q.conj(root_r)
    placed = ({"arm_l": Q.chain(inv, arm), "hand_l": Q.chain(Q.conj(arm), hand)},
              {"arm_l": Q.rotate(inv, elbow - root_p) - rig.sk.local[rig.j("arm_l")]})
    return K.blend(_STOWED, placed, K.smooth(float(lh[1]["_reach"][0])))


# ===========================================================================
# Clips
# ===========================================================================

def idle(rig, t, dur):
    """Cocked and loaded, held level; a slow, small breath."""
    return K.breathe(t, dur, lift=0.07, pitch=0.35, yaw=0.25)


def _home(rig):
    return idle(rig, 0.0, IDLE_SECONDS)


def _body(root=(0.0, 0.0, 0.0), at=(0.0, 0.0, 0.0), arm=(0.0, 0.0, 0.0), hand=(0.0, 0.0, 0.0), spin=0.0):
    """A right-side pose from (pitch, yaw, roll) triples in degrees, a root offset and a turn of
    the crossbow in the fist (about the grip; + rolls its top to the right)."""
    def euler(p, y, r):
        return Q.chain(Q.ry(y), Q.rx(p), Q.rz(r))
    return K.pose({"root": euler(*root), "arm_r": euler(*arm), "hand_r": euler(*hand), "staff": Q.axis_angle(_D, spin)},
                  {"root": at})


def draw(rig, t, dur):
    """Swung up from the hip already loaded, rolling level with a small overshoot."""
    up = _body(root=(-1.2, 0.5, 5.0), at=(-0.2, 0.2, 0.15), hand=(-2.5, 0.0, 3.0))
    under = _body(root=(0.5, 0.0, -1.2), at=(0.0, -0.08, 0.0), hand=(0.8, 0.0, -0.8))
    keys = [(0.0, K.lowered()), (0.26, up, K.ease_out), (0.38, under), (dur, _home(rig))]
    return K.keyframed(keys, t)


def _quiver(t: float, start: float, amp: float, period: float = 0.1333, decay: float = 0.09) -> float:
    """A decaying vibration that starts at `start` (zero before)."""
    if t < start:
        return 0.0
    s = t - start
    return amp * math.exp(-s / decay) * math.sin(2.0 * math.pi * s / period)


def _kick(t):
    """The recoil: a squeeze, a sharp kick up and back, a small dip under and the settle."""
    squeeze = _body(hand=(0.6, 0.0, 0.0), at=(0.0, -0.04, 0.04))
    kick = _body(root=(-1.2, -0.3, -0.8), at=(-0.05, 0.12, -0.9), arm=(-0.8, 0.0, 0.0), hand=(-3.5, 0.0, -1.5))
    dip = _body(root=(0.3, 0.1, 0.3), at=(0.0, -0.04, 0.12), hand=(0.6, 0.0, 0.3))
    keys = [(0.0, K.REST), (0.025, squeeze), (0.05, kick, K.ease_out), (0.2, dip), (0.5, K.REST)]
    return K.keyframed(keys, t)


def cast(rig, t, dur):
    """The shot: the string slams forward, the bolt is gone, the prod quivers. The crossbow then
    stays empty (and alive) until the recharge starts one interval after the shot; the last
    frame is idle's first frame."""
    if t >= dur - 1e-6:
        return _home(rig)
    body = K.add(idle(rig, t, IDLE_SECONDS), _kick(t))
    if t < 0.03:
        return body
    nock = REST_F + _quiver(t, 0.03, 0.55)
    parts = _merge((_string_pose(min(nock, PROD_F - 0.2), _quiver(t, 0.03, 1.2, 0.1, 0.12)), {}),
                   _bolt_pose(fold=90.0))
    return _merge(body, parts)


# Recharge (authored at 1.6 s): the hand's keys and the windows in which it holds the string or the bolt.
HOOK_ON, HOOK_OFF = 0.36, 0.66
CARRY_ON, CARRY_OFF = 0.9, 1.26
_LH_BELOW = _lh(_G + np.array([7.0, -12.0, -2.0]), REACH, 0.0)
_STOWED = K.pose(move={"arm_l": K.LEFT_STOWED})
_LH_KEYS = [
    (0.0, _LH_BELOW),
    (0.22, _lh(_at(REST_F - 1.0, -0.6, -3.5), REACH), K.ease_out),
    (HOOK_ON, _on_string(REST_F)),
    (0.44, _on_string(REST_F - 0.6), K.ease_in),
    (HOOK_OFF - 0.04, _on_string(NUT_F + 0.1), K.ease_out),
    (HOOK_OFF, _on_string(NUT_F)),
    (0.74, _lh(_at(NUT_F - 0.4, 0.4, -2.5), HOOK)),
    (CARRY_ON, _lh(_G + np.array([6.0, -11.0, 1.0]), HOLD)),
    (1.04, _on_bolt(Q.axis_angle(SIDE, -10.0), _at(PROD_F + 0.4, 1.3, -1.4)), K.ease_out),
    (1.14, _on_bolt(Q.axis_angle(SIDE, -3.0), _at(PROD_F + 0.6, 0.3))),
    (1.2, _on_bolt(Q.IDENTITY, _at(PROD_F + 0.4, 0.25))),
    (CARRY_OFF, _on_bolt()),
    (1.4, _lh(_at(1.0, -0.6, -3.5), REACH)),
    (1.6, _LH_BELOW),
]


def _recharge_body(rig, s):
    """The right side: tilted toward the left hand, braced against the pull, a dip at the press."""
    tilt = _body(at=(1.2, -1.2, 3.5), arm=(-1.0, 4.0, 0.0), hand=(-4.0, 8.0, 5.0), spin=-30.0)
    pulled = _body(at=(1.4, -1.3, 3.9), arm=(-0.5, 5.0, 0.0), hand=(-3.0, 9.0, 5.0), spin=-30.0)
    click = _body(at=(1.1, -1.1, 3.3), arm=(-1.5, 4.0, 0.0), hand=(-5.5, 8.0, 6.0), spin=-29.0)
    load = _body(at=(1.1, -1.1, 3.5), arm=(-1.0, 4.0, 0.0), hand=(-3.0, 7.0, 5.0), spin=-30.0)
    press = _body(at=(1.1, -1.35, 3.6), arm=(-1.0, 4.0, 0.0), hand=(-1.5, 7.0, 5.0), spin=-29.0)
    keys = [(0.0, _home(rig)), (0.26, tilt), (HOOK_OFF - 0.04, pulled), (HOOK_OFF + 0.04, click, K.ease_out),
            (0.9, tilt), (1.12, load), (CARRY_OFF, press, K.ease_out), (1.6, _home(rig))]
    return K.keyframed(keys, s)


def _recharge_parts(s, lh):
    """String and bolt: let down, then on the hand, then drawn; hidden, then in the hand, then loaded."""
    if s < HOOK_ON:
        string = _string_pose(REST_F)
    elif s <= HOOK_OFF:
        string = _string_pose(max(NUT_F, _nock_from_hand(lh)))
    else:
        string = _string_pose(NUT_F, _quiver(s, HOOK_OFF, 0.5, 0.1, 0.06))
    if s < CARRY_ON:
        bolt = _bolt_pose(fold=90.0)
    elif s < CARRY_OFF:
        rot, at = _bolt_from_hand(lh)
        bolt = _bolt_pose(rot, at, 90.0 * (1.0 - K.smooth((s - CARRY_ON) / 0.04)))
    else:
        bolt = _bolt_pose()
    return _merge((string, {}), bolt)


def recharge(rig, t, dur):
    """Tilt, hook the string and haul it onto the nut, fetch a bolt, lay it in, press it home."""
    s = t * RECHARGE_SECONDS / dur
    if s >= RECHARGE_SECONDS - 1e-6:
        return _home(rig)
    body = _recharge_body(rig, s)
    lh = K.keyframed(_LH_KEYS, s)
    return _merge(body, _recharge_parts(s, lh), _left_arm(rig, body, lh))


# Inspect: sight along it, then roll it over and flick the string.
PLUCK = 2.5
_LH_INSPECT = [
    (0.0, _LH_BELOW), (1.55, _LH_BELOW),
    (1.95, _lh(_at(NUT_F + 1.8, -0.4, -3.2), REACH), K.ease_out),
    (2.2, _lh(_at(NUT_F + 0.9, BOLT_U + 0.3, 0.1), HOOK)),
    (PLUCK - 0.05, _lh(_at(NUT_F + 0.75, BOLT_U + 0.2, 0.25), HOOK)),
    (PLUCK + 0.1, _lh(_at(NUT_F + 0.9, BOLT_U + 1.3, -0.8), HOOK), K.ease_out),
    (3.15, _LH_BELOW), (INSPECT_SECONDS, _LH_BELOW),
]


def _sighting(drift: float):
    """The crossbow brought up to the eye, the bolt pointing at the crosshair (root only: the
    whole arm swings with it); drift adds a slow wander."""
    rot = Q.chain(Q.ry(-drift), Q.rx(-0.6 * drift), _turn(FWD, UP, (0.0, 0.06, 1.0), (0.04, 1.0, 0.0)))
    at = np.array([0.3, -1.6, 11.5]) - Q.rotate(rot, NOCK)
    return K.pose({"root": rot, "hand_r": Q.rz(4.0 * drift)}, {"root": at})


def _inspect_body(rig, t, dur):
    """The right side: up to the eye, a slow wander, rolled over toward the left hand, back."""
    show = _body(at=(1.0, -1.2, 3.5), arm=(-1.0, 4.0, 0.0), hand=(-6.0, 9.0, 4.0), spin=-45.0)
    show2 = _body(at=(1.1, -1.3, 3.7), arm=(-1.0, 4.5, 0.0), hand=(-5.0, 10.0, 4.0), spin=-48.0)
    keys = [(0.0, _home(rig)), (0.6, _sighting(0.0), K.back_out), (1.35, _sighting(1.0)), (1.85, show),
            (2.95, show2), (3.5, _body(root=(0.8, 0.0, 1.5), hand=(1.0, 0.0, 2.0)), K.back_out), (dur, _home(rig))]
    return K.keyframed(keys, t)


def inspect(rig, t, dur):
    """Brought up to the eye to sight along the bolt, then rolled over; the left fingers press
    the drawn string, flick it and let it hum."""
    if t >= dur - 1e-6:
        return _home(rig)
    body = _inspect_body(rig, t, dur)
    lh = K.keyframed(_LH_INSPECT, t)
    string = _string_pose(NUT_F, _quiver(t, PLUCK, 2.5, 0.1, 0.2))
    return _merge(body, (string, {}), _left_arm(rig, body, lh))


ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", CAST_SECONDS, False, cast),
    ("recharge", RECHARGE_SECONDS, False, recharge),
    ("inspect", INSPECT_SECONDS, False, inspect),
]
EVENTS = [("cast", 1, "cast_release")]
