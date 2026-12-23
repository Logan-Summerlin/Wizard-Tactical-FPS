"""Chain Lightning Tome viewmodel: the Storm school's heavy beam weapon.

The object: a thick grimoire held open in the right hand from below by an iron spine handle. Indigo
leather boards with iron corners and a clasp, a block of parchment on each board with glowing
blue-white script and a lightning sigil, three loose leaves on hinges of their own (`leaf_1..3`,
riding on the left board) and a storm crystal floating over the head of the book (`orb`). The
boards hinge on the spine (`cover_l`, `cover_r`): 0 degrees lies flat open, 90 is shut.

How it moves: in idle the book breathes on the hand, the top leaf lifts in the draught and falls
back, the crystal bobs and turns. The draw brings it up shut and lets it fall open. While the beam
is on the client restarts `cast` every damage tick, so its first 0.05 s is the channel: the book
cracked wide and rolled toward the crosshair, the leaves standing on end and shuddering. The rest of
the cast is the release: the leaves slap down, the book kicks back and settles. The overheat
(`recharge`) slams the book shut; the left hand fans the heat off the venting covers, then pulls
the cover open and the book settles. Inspect tips the book up to read; the left hand flicks the
three leaves over one by one, and they riffle back when it lets go.
"""

from __future__ import annotations

import math
from itertools import pairwise

import numpy as np

from .. import common as C
from .. import models as M
from .. import modeltex as T
from .. import noise as N
from .. import quat as Q
from . import kit as K

NAME = "v_chain_lightning_tome"
SHOWS = "the Chain Lightning Tome, a grimoire held open in the right hand"
CAST_INTERVAL = 0.5        # seconds between casts (content/defs/items.gdf)
RECHARGE_SECONDS = 2.5     # the overheat lock the recharge clip is authored at
LEFT_HAND = True
IDLE_SECONDS = 4.0
INSPECT_SECONDS = 4.0

# ---- the book's frame: spine axis A (the grip axis), page normal N_ (rolled toward the player),
# across S (toward the fore edge of the right half, screen right). Inches.
ROLL = -30.0                    # the page normal turned from rig.up toward the screen centre
HINGE_LIFT = 2.15               # hinge line (page surface over the spine) above the grip axis
PAGE_LEN, PAGE_W = 4.8, 3.0     # a page along the spine and across
BLOCK_T, BOARD_T = 0.5, 0.14    # page block and board thickness
LIP, GUTTER = 0.16, 0.06        # board overhang; gap between a block and the hinge line
SPINE_MID = 3.1                 # the book's middle along the spine, from the grip point
OPEN = 9.0                      # idle: each half raised this far from flat (a shallow V)
SHUT = 90.0                     # a board raised this far closes the book
EDGE = GUTTER + PAGE_W + LIP    # the fore edge of a board, across from the hinge
LEAVES = ("leaf_1", "leaf_2", "leaf_3")
BASE = (-0.4, 1.0, 0.0)         # root offset of the held position: the book higher in view than a staff

_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)
A = M.STAFF_DIR
_UP = M._perp_basis(A, np.array([0.0, 1.0, 0.0]))[0]
N_ = Q.rotate(Q.axis_angle(A, ROLL), _UP)
S = np.cross(A, N_)
HINGE = _G + N_ * HINGE_LIFT + A * SPINE_MID
ORB = HINGE + A * (PAGE_LEN / 2 + 0.5) + N_ * 1.3

JOINTS = [("cover_l", "staff", tuple(HINGE)), ("cover_r", "staff", tuple(HINGE))]
JOINTS += [(name, "cover_l", tuple(HINGE)) for name in LEAVES]
JOINTS += [("orb", "staff", tuple(ORB))]

RECTS = {
    "tome_page": (0, 144, 64, 64),       # an open page: script around a lightning sigil
    "tome_leaf": (64, 144, 64, 64),      # a loose leaf: lines of script
    "tome_edge": (0, 208, 64, 16),       # the paper edges of the blocks
    "tome_leather": (192, 128, 64, 64),  # a board: tooled border and a bolt
}
PALETTE = {
    "wrap": (54, 40, 34),
    "metal": (74, 76, 84),
    "crystal": [(0.0, (40, 60, 170)), (0.5, (110, 140, 250)), (0.8, (190, 210, 255)), (1.0, (245, 250, 255))],
    "crystal_edge": (235, 242, 255),
    # The gloves (glove.py). Navy leather, storm-blue trim, silver.
    "sleeve": (44, 48, 70), "glove": (74, 84, 122), "glove_dark": (42, 48, 76), "glove_trim": (58, 96, 204),
    "glove_metal": (158, 164, 180), "glove_gem": (150, 200, 255), "stitch": (196, 208, 236),
}
STORM = (140, 166, 255)


# ===========================================================================
# Mesh
# ===========================================================================

def _at(a: float, s: float, n: float) -> np.ndarray:
    """A point in the book frame: along the spine, across, along the page normal from the hinge."""
    return HINGE + A * a + S * s + N_ * n


def _half(mb, rig, joint: str, side: float) -> None:
    """One half of the open book: the board, its page block and two iron corners (side +1 right)."""
    jw = rig.skin(joint)
    mid = GUTTER + PAGE_W / 2
    mb.box(_at(0.0, side * mid, -BLOCK_T / 2), (PAGE_W / 2, BLOCK_T / 2, PAGE_LEN / 2), axes=(S, N_, -A),
           rects={"*": "tome_edge", "+y": "tome_page"}, joint=jw)
    mb.box(_at(0.0, side * (mid + LIP / 2), -BLOCK_T - BOARD_T / 2), (PAGE_W / 2 + LIP / 2, BOARD_T / 2,
           PAGE_LEN / 2 + LIP), axes=(S, N_, -A), rects={"*": "tome_leather"}, joint=jw)
    for end in (-1.0, 1.0):
        corner = _at(end * (PAGE_LEN / 2 + LIP - 0.35), side * (GUTTER + PAGE_W + LIP - 0.35), -BLOCK_T - BOARD_T / 2)
        mb.box(corner, (0.42, BOARD_T / 2 + 0.05, 0.42), axes=(S, N_, -A), rects={"*": "metal"}, joint=jw)


def _spine(mb, rig) -> None:
    """The rounded leather spine under the gutter: hidden by the blocks while open, it closes the
    back of the book when the boards are shut. It stops short of the hand under the book's near end."""
    r = BLOCK_T + BOARD_T
    jw = rig.skin("staff")
    rows = []
    for v, a in ((0.0, PAGE_LEN / 2 + LIP), (1.0, -PAGE_LEN / 2 + 0.8)):
        arc = [math.radians(-80.0 + 160.0 * k / 6) for k in range(7)]
        rows.append((v, [(_at(a, r * math.sin(t), -r * math.cos(t)), jw) for t in arc]))
    mb.sheet(rows, "tome_leather", smooth_angle=70.0)


def _clasp(mb, rig) -> None:
    """A leather strap off the left board's fore edge with an iron tongue; its catch on the right."""
    edge = GUTTER + PAGE_W + LIP
    n = -BLOCK_T - BOARD_T / 2
    mb.box(_at(0.0, -edge - 0.7, n), (0.75, 0.05, 0.42), axes=(S, N_, -A), rects={"*": "tome_leather"},
           joint=rig.skin("cover_l"))
    mb.box(_at(0.0, -edge - 1.45, n), (0.12, 0.09, 0.5), axes=(S, N_, -A), rects={"*": "metal"},
           joint=rig.skin("cover_l"))
    mb.box(_at(0.0, edge + 0.05, n), (0.12, 0.2, 0.55), axes=(S, N_, -A), rects={"*": "metal"},
           joint=rig.skin("cover_r"))


def _leaf(mb, rig, name: str, k: int) -> None:
    """A loose leaf on the left block, curling from its hinge (skinned to the board near the
    gutter, to its own joint further out)."""
    lift = 0.012 * (k + 1)
    w_leaf = (0.0, 0.6, 0.9, 1.0, 1.0)
    rows = []
    for v, a in ((0.0, PAGE_LEN / 2 - 0.12), (1.0, -PAGE_LEN / 2 + 0.12)):
        pts = []
        for j, w in enumerate(w_leaf):
            s = -GUTTER - (PAGE_W - 0.1) * j / (len(w_leaf) - 1)
            pts.append((_at(a, s, lift), rig.skin(name, "cover_l", w)))
        rows.append((v, pts))
    mb.sheet(rows, "tome_leaf", back_rect="tome_leaf", smooth_angle=80.0)


def _handle(mb, rig) -> None:
    """The iron spine handle the right hand closes on, and the brackets up to the spine."""
    G, d = rig.G, rig.d
    M._grip(mb, G, d, rig.j("staff"), -2.3, 5.4)
    top = HINGE_LIFT - BLOCK_T - BOARD_T
    for a in (3.3, 5.1):
        mb.box(G + d * a + N_ * (top + 0.5) / 2, (0.22, (top - 0.4) / 2 + 0.1, 0.2), axes=(S, N_, -A),
               rects={"*": "metal"}, joint=rig.skin("staff"))


def build(mb, rig):
    """The tome in the hand; returns the focus tip (the floating crystal) from the grip."""
    _handle(mb, rig)
    _spine(mb, rig)
    _half(mb, rig, "cover_l", -1.0)
    _half(mb, rig, "cover_r", 1.0)
    _clasp(mb, rig)
    for k, name in enumerate(LEAVES):
        _leaf(mb, rig, name, k)
    M._crystal(mb, ORB, N_, 0.3, rig.j("orb"))
    _shards(mb, rig)
    return ORB - rig.G


def _shards(mb, rig) -> None:
    """Three splinters of crystal circling the floating one (they turn with it)."""
    w = np.cross(N_, S)
    corners = ((0.5, 0.0), (0.5, 1.0), (0.0, 0.5), (1.0, 0.5), (0.25, 0.5), (0.75, 0.5))
    uvs = [mb._uv("crystal", u, v) for u, v in corners]
    tris = [(0, 2, 4), (0, 4, 3), (0, 3, 5), (0, 5, 2), (1, 4, 2), (1, 3, 4), (1, 5, 3), (1, 2, 5)]
    for k in range(3):
        ang = k * 2.0 * math.pi / 3.0 + 0.5
        radial = S * math.cos(ang) + w * math.sin(ang)
        side = np.cross(N_, radial)
        c = ORB + N_ * (0.35 * (k - 1)) + radial * 1.15
        verts = [c + N_ * 0.36, c - N_ * 0.36, c + radial * 0.13, c - radial * 0.13, c + side * 0.13, c - side * 0.13]
        mb.triangles(verts, uvs, tris, [rig.skin("orb")] * 6, smooth_angle=10.0)


# ===========================================================================
# Atlas
# ===========================================================================

def _segments_mask(h: int, w: int, segs, width: float) -> np.ndarray:
    """Anti-aliased strokes: segs [(x0, y0, x1, y1)] in pixels, `width` the stroke radius."""
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    mask = np.zeros((h, w), np.float32)
    for x0, y0, x1, y1 in segs:
        dx, dy = x1 - x0, y1 - y0
        t = np.clip(((xx - x0) * dx + (yy - y0) * dy) / max(dx * dx + dy * dy, 1e-6), 0.0, 1.0)
        dist = np.hypot(xx - (x0 + t * dx), yy - (y0 + t * dy))
        mask = np.maximum(mask, np.clip(width + 0.5 - dist, 0.0, 1.0))
    return mask


def _script(rng, x0, x1, y0, y1, line_h):
    """Strokes of an invented runic script filling the box, one glyph per cell."""
    pts = [(0.0, 0.0), (0.5, 0.0), (1.0, 0.0), (0.0, 0.5), (1.0, 0.5), (0.0, 1.0), (0.5, 1.0), (1.0, 1.0)]
    segs = []
    cell = line_h * 0.62
    y = y0
    while y + cell <= y1:
        x = x0 + rng.uniform(0.0, cell * 0.6)
        while x + cell <= x1:
            for _ in range(int(rng.integers(2, 4))):
                i, j = rng.choice(len(pts), 2, replace=False)
                segs.append((x + pts[i][0] * cell, y + pts[i][1] * cell, x + pts[j][0] * cell, y + pts[j][1] * cell))
            x += cell * (1.35 if rng.uniform() > 0.15 else 2.3)
        y += line_h
    return segs


def _bolt(cx, cy, size):
    """A zigzag lightning bolt centred on (cx, cy)."""
    zig = [(0.15, -0.5), (-0.2, -0.02), (0.12, 0.0), (-0.15, 0.5)]
    return [(cx + a[0] * size, cy + a[1] * size, cx + b[0] * size, cy + b[1] * size) for a, b in pairwise(zig)]


def _paper(rng, h, w, u, v, colour):
    """Aged parchment, darker toward its edges."""
    n = N.fbm(rng, h, w, 4, 4)
    img = C.rgb(colour) * (0.86 + 0.2 * n[..., None])
    edge = np.minimum(np.minimum(u, 1.0 - u), np.minimum(v, 1.0 - v))
    return img * (0.72 + 0.28 * C.smoothstep(0.0, 0.12, edge))[..., None]


def _glow(atlas, name, img, ink, halo_w=2.0):
    """Puts a page: the script glows storm blue-white with a faint halo (illum)."""
    halo = np.clip(N.blur_clamp(ink, halo_w) * 1.6, 0.0, 1.0)
    img = C.lerp(img, C.rgb((120, 150, 235)), (0.35 * halo)[..., None])
    img = C.lerp(img, C.rgb((215, 228, 255)), ink[..., None])
    atlas.put(name, img, spec=0.03)
    atlas.masks(name)[..., 1] = np.maximum(ink, 0.45 * halo)


def _paint_page(atlas, rng) -> None:
    """The open pages: two blocks of script around a ringed bolt."""
    u, v = K.uv(atlas, "tome_page")
    h, w = u.shape
    img = _paper(rng, h, w, u, v, (190, 176, 140))
    ring = np.abs(np.hypot(u - 0.5, v - 0.5) - 0.2)
    segs = _script(rng, 0.1 * w, 0.9 * w, 0.08 * h, 0.27 * h, 0.075 * h)
    segs += _script(rng, 0.1 * w, 0.9 * w, 0.74 * h, 0.93 * h, 0.075 * h)
    segs += _bolt(0.5 * w, 0.5 * h, 0.3 * h)
    ink = np.maximum(_segments_mask(h, w, segs, 1.0), np.clip(1.6 - ring * w, 0.0, 1.0))
    _glow(atlas, "tome_page", img, ink)


def _paint_leaf(atlas, rng) -> None:
    """A loose leaf: script edge to edge (both sides use it)."""
    u, v = K.uv(atlas, "tome_leaf")
    h, w = u.shape
    img = _paper(rng, h, w, u, v, (204, 192, 160))
    ink = _segments_mask(h, w, _script(rng, 0.12 * w, 0.88 * w, 0.1 * h, 0.9 * h, 0.085 * h), 1.0)
    _glow(atlas, "tome_leaf", img, ink, 1.5)


def _paint_edge(atlas, rng) -> None:
    """The edges of the page blocks: stacked paper lines."""
    u, v = K.uv(atlas, "tome_edge")
    h, w = u.shape
    img = _paper(rng, h, w, u, v, (176, 162, 128))
    lines = 0.85 + 0.15 * np.sin(v * 2.0 * math.pi * 7.0 + N.fbm(rng, h, w, 3, 3) * 2.0)
    atlas.put("tome_edge", img * lines[..., None], spec=0.02)


def _paint_leather(atlas, rng) -> None:
    """Indigo leather with a tooled double border and a glowing bolt."""
    u, v = K.uv(atlas, "tome_leather")
    h, w = u.shape
    img = T._leather(rng, h, w, (44, 46, 72))
    edge = np.minimum(np.minimum(u, 1.0 - u), np.minimum(v, 1.0 - v))
    tooled = (np.abs(edge - 0.1) < 0.012) | (np.abs(edge - 0.14) < 0.008)
    img[tooled] *= 0.55
    bolt = _segments_mask(h, w, _bolt(0.5 * w, 0.5 * h, 0.55 * h), 2.2)
    img = C.lerp(img, C.rgb(STORM), (0.8 * bolt)[..., None])
    atlas.put("tome_leather", img, spec=0.12)
    atlas.masks("tome_leather")[..., 1] = 0.7 * bolt


def paint(atlas, rng):
    """The tome's own rects (RECTS); the staff atlas's metal and crystal come in PALETTE colours."""
    _paint_page(atlas, rng)
    _paint_leaf(atlas, rng)
    _paint_edge(atlas, rng)
    _paint_leather(atlas, rng)


# ===========================================================================
# Poses
# ===========================================================================

def _book(open_l=OPEN, open_r=OPEN, leaves=(0.0, 0.0, 0.0), roll=0.0, orb=0.0, orb_spin=0.0):
    """The book's own joints: each board raised from flat (90 = shut), each leaf raised from the
    left block (180 = turned onto the right), the book rolled about its spine toward the crosshair,
    the crystal lifted along the page normal and turned about it."""
    rot = {"cover_l": Q.axis_angle(A, open_l), "cover_r": Q.axis_angle(A, -open_r),
           "staff": Q.axis_angle(A, roll), "orb": Q.axis_angle(N_, orb_spin)}
    for name, deg in zip(LEAVES, leaves):
        rot[name] = Q.axis_angle(A, deg)
    return K.pose(rot, {"orb": tuple(N_ * orb)})


def _euler(r) -> np.ndarray:
    """rx, then ry, then rz (degrees) as one rotation."""
    return Q.chain(Q.rx(r[0]), Q.ry(r[1]), Q.rz(r[2]))


def _body(root=(0.0, 0.0, 0.0), move=(0.0, 0.0, 0.0), arm=(0.0, 0.0, 0.0), hand=(0.0, 0.0, 0.0)):
    """The right arm: root, elbow and wrist rotations (rx, ry, rz in degrees) and a root offset,
    both from the held position (BASE: the book raised into view)."""
    return K.pose({"root": _euler(root), "arm_r": _euler(arm), "hand_r": _euler(hand)}, {"root": np.add(BASE, move)})


def _world(rig, p):
    """World rotations and positions of a pose."""
    rot, move = p
    local = rig.sk.local
    trans = {name: local[rig.j(name)] + np.asarray(off, np.float64) for name, off in move.items()}
    return rig.sk.fk(rot, trans)


def _point(rig, p, joint: str, bind_point) -> np.ndarray:
    """Where a point given in bind space and skinned to `joint` is in the pose p."""
    wr, wp = _world(rig, p)
    i = rig.j(joint)
    return wp[i] + Q.rotate(wr[i], np.asarray(bind_point, np.float64) - rig.pos(joint))


def _pinch(rig) -> np.ndarray:
    """Bind position of the point between the left thumb and index finger."""
    W, E = rig.pos("hand_l"), rig.pos("arm_l")
    af = (W - E) / np.linalg.norm(W - E)
    normal = M._perp_basis(af, np.array([-1.0, -0.2, 0.0]))[0]
    return W + af * 4.6 + normal * 1.1


def _grab(joint: str, point, roll=0.0, hand=(0.0, 0.0, 0.0), elbow=(-1.0, -4.0, 4.0)):
    """A left-hand key: the pinch on `point` (book frame: along, across, normal) carried by `joint`,
    the forearm rolled about itself (degrees; + turns the palm down), the wrist bent (rx, ry, rz) and
    the elbow moved from its bind position (lower and forward: the forearm comes up from below)."""
    return (joint, _at(*point), roll, hand, np.asarray(elbow, np.float64))


STOW = None   # a left-hand key: the arm below the screen


def _left(rig, p, key):
    """The left arm's joints for one key in the body pose p: the wrist bent, the forearm aimed from
    the elbow at the key's point (wherever the book is in p) and rolled, then slid along its length
    so that the pinch lands on it."""
    if key is STOW:
        return K.pose(move={"arm_l": K.LEFT_STOWED})
    joint, point, roll, hand, shift = key
    elbow, wrist = rig.pos("arm_l"), rig.pos("hand_l")
    q_hand = _euler(hand)
    reach = wrist - elbow + Q.rotate(q_hand, _pinch(rig) - wrist)
    wr, wp = _world(rig, p)
    q_root = Q.conj(wr[rig.j("root")])
    target = _point(rig, p, joint, point)
    aim = Q.rotate(q_root, target - wp[rig.j("root")]) - elbow - shift
    q_arm = Q.chain(Q.between(reach, aim), Q.axis_angle(reach, roll))
    slide = aim - Q.rotate(q_arm, reach) + shift
    return K.pose({"arm_l": q_arm, "hand_l": q_hand}, {"arm_l": slide})


def _with_left(rig, p, keys, t):
    """p with the left hand keyed: [(time, key), ...]; both keys of a segment are solved in the
    current pose, so a hand on the book follows it."""
    if t <= keys[0][0] or t >= keys[-1][0]:
        key = keys[0][1] if t <= keys[0][0] else keys[-1][1]
        return K.add(p, _left(rig, p, key)) if key is not STOW else p
    for (t0, k0), (t1, k1) in pairwise(keys):
        if t <= t1:
            arm = K.blend(_left(rig, p, k0), _left(rig, p, k1), K.smooth((t - t0) / (t1 - t0)))
            return K.add(p, arm)
    return p


# ===========================================================================
# Clips
# ===========================================================================

def _idle_body(t, dur):
    """The arm in idle: the staff's breathing, quieter, around the held position."""
    return K.add(K.breathe(t, dur, lift=0.08, pitch=0.5, yaw=0.35), _body())


def _idle_book(t, dur):
    """The book in idle: the boards flex, the top leaf lifts, the crystal bobs and turns."""
    lift = _leaf_lift(t)
    flutter = 2.0 + 2.0 * K.wave(t, dur / 4.0)
    return _book(open_l=OPEN + 0.6 * K.wave(t, dur, 0.25), open_r=OPEN + 0.6 * K.wave(t, dur, 0.25),
                 leaves=(0.0, flutter * 0.5, lift + flutter), orb=0.12 * K.wave(t, dur / 2.0),
                 orb_spin=360.0 * t / dur)


def idle(rig, t, dur):
    """The open book breathes on the hand; the top leaf lifts in the draught and falls back; the
    crystal bobs and its splinters circle it once per loop."""
    return K.add(_idle_body(t, dur), _idle_book(t, dur))


def _leaf_lift(t: float) -> float:
    """The top leaf's lift in idle, degrees: rises slowly, drops, bounces once."""
    keys = [(0.0, 0.0), (1.1, 0.0), (1.9, 32.0), (2.55, 0.0), (2.8, 6.0), (3.05, 0.0)]
    for (t0, v0), (t1, v1) in pairwise(keys):
        if t <= t1:
            fall = v1 < v0
            s = (t - t0) / (t1 - t0)
            return v0 + (v1 - v0) * (K.ease_in(s) if fall else K.smooth(s))
    return 0.0


def _home(rig):
    return idle(rig, 0.0, IDLE_SECONDS)


def draw(rig, t, dur):
    """Brought up shut and leaning away; the wrist tosses it, the boards fall open (the leaves left
    standing by the swing), bounce and settle."""
    low = K.add(K.lowered(13.0), _book(SHUT, SHUT, roll=-30.0, orb=-0.6))
    rise = K.add(_body((-2.0, 0.0, -5.0), (-0.8, -1.8, -0.6), hand=(4.0, 0.0, 0.0)),
                 _book(SHUT, SHUT, roll=-26.0, orb=-0.4))
    toss = K.add(_body((-2.5, 0.0, -1.0), (-0.7, -0.1, 0.1), hand=(-7.0, 0.0, 0.0)),
                 _book(SHUT - 8.0, SHUT - 8.0, roll=-18.0, orb=0.3, orb_spin=-10.0))
    fall = K.add(_body((0.8, 0.0, 0.5), (0.0, -0.2, 0.0), hand=(2.0, 0.0, 0.0)),
                 _book(-8.0, -6.0, (35.0, 60.0, 85.0), roll=2.0, orb=-0.1, orb_spin=-25.0))
    bounce = K.add(_body((-0.4, 0.0, 0.0), (0.0, 0.08, 0.0)),
                   _book(OPEN + 6.0, OPEN + 5.0, (8.0, 20.0, 34.0), roll=-1.0, orb=0.08, orb_spin=-35.0))
    settle = K.add(_body((0.15, 0.0, 0.0)), _book(OPEN - 1.5, OPEN - 1.0, (0.0, 2.0, 6.0), orb_spin=-40.0))
    return K.keyframed([(0.0, low), (0.15, rise, K.ease_out), (0.24, toss), (0.3, fall, K.ease_in),
                        (0.37, bounce, K.ease_out), (0.44, settle), (dur, _home(rig))], t)


def _tremble(t: float, phase: float) -> float:
    """+-1 on alternate 30 fps samples: a buzz that survives the client restarting the clip."""
    return math.cos(math.pi * 30.0 * t + phase)


def _channel(t, fade=1.0):
    """The beam: book cracked flat open and rolled toward the crosshair, leaves on end, everything
    shuddering (fade 1 full, 0 still)."""
    j = [_tremble(t, ph) * fade for ph in (0.0, 2.2, 4.1)]
    body = _body((-0.4 + 0.2 * j[0], 0.15 * j[1], 0.3 * j[2]), (0.1, 0.12 + 0.04 * j[1], 0.28 + 0.04 * j[0]),
                 hand=(-0.5, 0.0, 0.5 * j[0]))
    book = _book(-3.0 + 2.0 * j[1], -3.0 + 2.0 * j[2], (62.0 + 9.0 * j[0], 92.0 + 8.0 * j[1], 118.0 + 9.0 * j[2]),
                 roll=5.0 + 1.0 * j[0], orb=0.2 + 0.08 * j[1], orb_spin=30.0 * j[2])
    return K.add(body, book)


def cast(rig, t, dur):
    """0-0.05 s (replayed on every tick while the beam is on): the channel. After the last tick:
    the leaves slap down, the book kicks back and settles on the hand."""
    if t <= 0.1:
        return _channel(t)
    slap = K.add(_body((1.6, 0.0, -0.6), (0.0, -0.15, -0.45), hand=(1.5, 0.0, 0.0)),
                 _book(OPEN + 5.0, OPEN + 5.0, (-2.0, 4.0, 10.0), roll=3.0, orb=-0.1))
    over = K.add(_body((-0.4, 0.0, 0.2), (0.0, 0.04, 0.08)),
                 _book(OPEN - 1.5, OPEN - 1.5, (0.0, 0.0, 3.0), orb=0.05))
    return K.keyframed([(0.1, _channel(0.1, 0.5)), (0.17, slap, K.ease_in), (0.31, over),
                        (dur, _home(rig))], t)


def _recharge_book(rig, t, dur):
    """The overheat without the left hand: a spasm, the slam shut, the covers puffing as the heat
    vents, the left board pulled open (the hand drives it), the right falling after, the settle."""
    home = _home(rig)
    spasm = K.add(_body((-1.5, 0.0, 0.5), (0.0, 0.2, 0.15)), _book(-5.0, -5.0, (25.0, 45.0, 70.0), orb=0.35))
    slam = K.add(_body((4.0, 0.0, -1.0), (-0.3, -1.4, -0.6), hand=(6.0, 0.0, 0.0)),
                 _book(SHUT, SHUT, roll=-30.0, orb=-0.2))
    kick = K.add(_body((1.2, 0.0, 0.0), (-0.3, -1.0, -0.4), hand=(2.0, 0.0, 0.0)),
                 _book(SHUT - 7.0, SHUT - 7.0, roll=-33.0, orb=0.1))
    shut = K.add(_body((2.0, 0.0, 0.0), (-0.3, -1.2, -0.5), hand=(3.0, 0.0, 0.0)), _book(SHUT, SHUT, roll=-32.0))
    puff = K.add(_body((1.6, 0.0, 0.4), (-0.3, -1.1, -0.5), hand=(3.0, 0.0, 0.0)),
                 _book(SHUT - 16.0, SHUT - 10.0, roll=-30.0, orb=0.15))
    pull = K.add(_body((-1.0, 0.0, 1.5), (0.0, 0.0, 0.0)), _book(-6.0, SHUT - 10.0, roll=-4.0, orb=0.2))
    flop = K.add(_body((0.8, 0.0, 0.0), (0.0, -0.1, 0.0)), _book(OPEN + 4.0, -4.0, (30.0, 50.0, 75.0), orb=-0.1))
    bounce = K.add(_body((-0.3, 0.0, 0.0)), _book(OPEN - 1.0, OPEN + 6.0, (4.0, 12.0, 22.0), orb=0.05))
    keys = [(0.0, home), (0.07, spasm, K.ease_out), (0.2, slam, K.ease_in), (0.28, kick, K.ease_out),
            (0.38, shut), (0.6, shut), (0.67, puff, K.ease_out), (0.8, shut, K.ease_in), (0.95, puff, K.ease_out),
            (1.07, shut, K.ease_in), (1.45, shut), (1.75, pull), (1.92, flop, K.ease_in), (2.08, bounce),
            (2.3, K.add(_body(), _book(OPEN, OPEN, (0.0, 2.0, 4.0)))), (dur, home)]
    heat = 1.0 - K.smooth((t - 0.3) / 1.2) if 0.3 < t < 1.5 else 0.0     # the hot book shudders, cooling
    rattle = K.pose({"staff": Q.axis_angle(A, 2.5 * heat * _tremble(t, 0.0)),
                     "hand_r": Q.rz(0.8 * heat * _tremble(t, 1.3))})
    return K.add(K.keyframed(keys, t), rattle)


def recharge(rig, t, dur):
    """Overheated: the book slams shut and vents; the left hand fans the heat off the cover, then
    takes the top board by its edge and pulls the book open; it falls open and settles."""
    fan_hi = _grab("staff", (3.0, -3.0, EDGE + 2.6), roll=40.0, hand=(-25.0, 0.0, -20.0))
    fan_lo = _grab("staff", (-0.5, -1.6, EDGE + 3.4), roll=95.0, hand=(25.0, 0.0, 25.0))
    edge = _grab("cover_l", (0.4, -EDGE, -BLOCK_T - BOARD_T), roll=60.0)
    keys = [(0.3, STOW), (0.52, fan_hi), (0.66, fan_lo), (0.8, fan_hi), (0.94, fan_lo), (1.08, fan_hi),
            (1.22, fan_lo), (1.5, edge), (1.78, edge), (2.05, STOW)]
    return _with_left(rig, _recharge_book(rig, t, dur), keys, t)


TURNS = (0.8, 1.55, 2.3)        # inspect: when the left hand starts turning leaf_3, leaf_2, leaf_1
TURN = 0.5                      # seconds a turn takes
TURNED = 176.0 - 2.0 * OPEN     # a turned leaf lies on the right block (both boards stand OPEN)
FLICK = 105.0                   # the hand lets a leaf go when it stands this far past flat
LOW_ELBOW = (-1.0, -5.0, 5.0)   # inspect: the left elbow a little lower, so the forearm hides less


def _turned(t: float, start: float) -> float:
    """A leaf turned from start: the hand lifts it past upright and lets go; it falls over onto the
    right block and bounces once."""
    s = (t - start) / TURN
    if s <= 0.6:
        return FLICK * K.smooth(s / 0.6)
    if s <= 0.85:
        return FLICK + (TURNED - FLICK) * K.ease_in((s - 0.6) / 0.25)
    return TURNED - 9.0 * math.sin(math.pi * min(1.0, (s - 0.85) / 0.3))


def _riffle(t: float, start: float) -> float:
    """A turned leaf springing back to the left block from start, with one small bounce."""
    s = (t - start) / 0.22
    if s <= 1.0:
        return TURNED * (1.0 - K.ease_in(s))
    return 7.0 * math.sin(math.pi * min(1.0, (s - 1.0) / 0.9))


def _inspect_leaves(t: float):
    """The leaves in inspect: turned one by one, riffling back together at the end."""
    leaves = []
    for k, start in enumerate(TURNS):                      # leaf_3 first: the top one
        back = 3.05 + 0.07 * k
        angle = _turned(t, start) if t < back else _riffle(t, back)
        leaves.append(angle)
    return tuple(reversed(leaves))


def _inspect_book(t, dur):
    """Lifted and tipped toward the eye to read, a small lean with each new page, put back."""
    read = _body((-2.5, 1.5, 3.0), (0.3, 0.5, -0.8), hand=(-14.0, 0.0, 4.0))
    lean = _body((-3.0, 2.5, 5.0), (0.4, 0.6, -0.8), hand=(-16.0, 0.0, 6.0))
    rest = _idle_body(0.0, IDLE_SECONDS)
    body = K.keyframed([(0.0, rest), (0.55, read, K.back_out), (1.5, lean), (2.3, read), (3.0, lean),
                        (3.2, _body((-2.0, 1.0, 2.0), (0.2, 0.4, -0.5), hand=(-8.0, 0.0, 2.0))),
                        (3.55, _body((1.0, 0.0, -0.5)), K.ease_in),
                        (3.75, _body((-0.3, 0.0, 0.0))), (dur, rest)], t)
    held = K.smooth(t / 0.4) * (1.0 - K.smooth((t - 3.5) / 0.5))       # 0 at both ends: the idle book
    book = K.blend(_idle_book(0.0, IDLE_SECONDS),
                   _book(leaves=_inspect_leaves(t), roll=-14.0, orb=0.1 * K.wave(t, 1.0), orb_spin=-120.0), held)
    return K.add(body, book)


def inspect(rig, t, dur):
    """Tilts the book up to read; the left hand flicks three leaves over one after another (it pinches
    the far corner, lifts the leaf past upright and lets it fall); it draws back and the leaves riffle
    home; the book goes down."""
    corner = (PAGE_LEN / 2 - 0.35, -(GUTTER + PAGE_W - 0.25), 0.04)
    hover = _grab("cover_l", (PAGE_LEN / 2 - 0.2, -(GUTTER + PAGE_W - 0.6), 1.4), roll=45.0, elbow=LOW_ELBOW)
    keys = [(0.3, STOW)]
    for leaf, start in zip(reversed(LEAVES), TURNS):
        keys += [(start - 0.12, _grab(leaf, corner, roll=55.0, hand=(10.0, 0.0, 0.0), elbow=LOW_ELBOW)),
                 (start + 0.6 * TURN, _grab(leaf, corner, roll=35.0, hand=(-15.0, 0.0, 0.0), elbow=LOW_ELBOW)),
                 (start + 0.6 * TURN + 0.15, hover)]
    keys += [(3.4, STOW)]
    return _with_left(rig, _inspect_book(t, dur), keys, t)


ANIMS = [
    # name, seconds, loops, clip
    ("idle", IDLE_SECONDS, True, idle),
    ("draw", K.DEPLOY_SECONDS, False, draw),
    ("cast", CAST_INTERVAL, False, cast),
    ("recharge", RECHARGE_SECONDS, False, recharge),
    ("inspect", INSPECT_SECONDS, False, inspect),
]
EVENTS = [("cast", 0, "cast_release")]
