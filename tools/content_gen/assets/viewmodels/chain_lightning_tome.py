"""Chain Lightning Tome, the Storm school's beam weapon: a thick grimoire in indigo leather and gilt corners, borne open
on an iron handle under its spine. Over the spread a storm crystal floats in a ring of runes and throws sparks at the
pages. The boards hinge on `cover_l` and `cover_r`: 0 degrees lies flat open, 90 is shut. The client holds a channelled
spell's cast clip at 35% of its length: there the leaves stand on end and the ring faces down-range before the stone."""

import math
from itertools import pairwise

import numpy as np

from .. import models as M, quat as Q
from . import kit as K, motion as V, paint as X

NAME = "v_chain_lightning_tome"
CAST_INTERVAL = 0.5         # seconds of the cast clip: the beam itself ticks faster and holds one pose of it
CAST_SECONDS = 0.5
HOLD_SECONDS = 0.35 * CAST_SECONDS  # the pose of the cast clip a running beam keeps
LEFT_HAND = True
IDLE_SECONDS = 4.0
INSPECT_SECONDS = 5.0
WORLD_SCALE = 1.15

# ---- the book's frame: along the spine _A (the grip axis), the page normal _N (rolled toward the player), across _S
# (toward the fore edge of the right half, screen right). Inches, from the hinge line in the middle of the spine.
_G = np.array(M.VSTAFF_JOINTS[3][2], np.float64)
_A = M.STAFF_DIR
_N = Q.rotate(Q.axis_angle(_A, -30.0), M._perp_basis(_A, np.array([0.0, 1.0, 0.0]))[0])
_S = np.cross(_A, _N)
HINGE_LIFT, SPINE_MID = 2.35, 3.2                # the hinge over the grip axis, the middle of the book ahead of the grip
LENGTH, WIDTH = 4.4, 2.8                         # a page along the spine and across
BLOCK, BOARD = 0.60, 0.16                        # thickness of half the pages and of a board
LIP = 0.22                                       # how far the boards stand out past the pages
EDGE = WIDTH + LIP                               # the fore edge of a board, from the hinge
OPEN, SHUT = 9.0, 90.0                           # degrees a board is raised: held open in a shallow V, closed
_HINGE = _G + _N * HINGE_LIFT + _A * SPINE_MID
LEAVES = ("leaf_1", "leaf_2", "leaf_3")
RUNES = 6                                        # stones on the ring
_HALO = 1.25                                     # its radius


def _at(a: float, s: float, n: float) -> np.ndarray:
    """A point of the book: along the spine, across, along the page normal."""
    return _HINGE + _A * a + _S * s + _N * n


_STONE = _at(2.15, 0.0, 1.95)                    # the storm crystal over the head of the spine
_CLASPS = {f"clasp_{k}": _at(a, -EDGE, -BLOCK - BOARD / 2.0) for k, a in enumerate((-1.25, 1.25))}  # their hinges
_MARK = _at(-LENGTH / 2.0 - 0.02, -1.5, 0.02)    # where the bookmark leaves the pages
_DOWN = np.array([0.0, -1.0, 0.0])
_MARK_LENGTH = 1.35                              # of each of the ribbon's two joints

JOINTS = [("cover_l", "staff", tuple(_HINGE)), ("cover_r", "staff", tuple(_HINGE)),
          *((name, "cover_l", tuple(_HINGE)) for name in LEAVES), ("orb", "staff", tuple(_STONE)),
          ("halo", "staff", tuple(_STONE)), ("spark_1", "orb", tuple(_STONE)), ("spark_2", "orb", tuple(_STONE)),
          *((name, "cover_l", tuple(at)) for name, at in _CLASPS.items()), ("mark_1", "cover_l", tuple(_MARK)),
          ("mark_2", "mark_1", tuple(_MARK + _DOWN * _MARK_LENGTH))]

RECTS = {
    "page_r": (0, 512, 224, 320),       # the right page: the great sigil; gutter on the left
    "page_l": (224, 512, 224, 320),     # a leaf: script, an initial, the spell's figure; gutter on the right
    "cover": (0, 832, 304, 192),        # a board, lying: u along the spine, v from the fore edge to the spine
    "spine": (304, 832, 128, 96),       # the back of the book: v along it
    "leaves": (304, 928, 128, 32),      # the edges of the pages
    "rune_a": (448, 512, 64, 64), "rune_b": (448, 576, 64, 64), "rune_c": (448, 640, 64, 64),  # the ring's stones
    "ribbon": (448, 704, 64, 224),      # the bookmark
    "spark": (448, 928, 64, 32),        # lightning: u from edge to edge
}

HIDE = X.Tone((58, 62, 132), dark=(36, 36, 92), light=(112, 126, 208), pen=(16, 14, 46))
GILT = X.Tone((232, 180, 84), dark=(166, 108, 62), light=(255, 236, 164), pen=(82, 42, 34))
STEEL = X.Tone((104, 112, 150), dark=(64, 66, 104), light=(180, 192, 224), pen=(24, 22, 48))
PAPER = X.Tone((244, 230, 198), dark=(212, 186, 158), light=(255, 248, 226), pen=(120, 88, 92))
SILK = X.Tone((126, 62, 178), dark=(80, 36, 128), light=(190, 130, 234), pen=(34, 14, 60))
INDIGO = (62, 52, 128)                           # the ink of the script
DEEP, VOLT, HOT = (44, 86, 236), (84, 206, 255), (236, 252, 255)

PALETTE = {
    "wrap": X.Tone((86, 64, 112)), "metal": STEEL, "trim": GILT, "crystal": X.Gem(DEEP, VOLT, HOT),
    "sleeve": X.Tone((50, 48, 92)), "glove": X.Tone((76, 82, 138)), "glove_trim": X.Tone((58, 128, 214)),
    "glove_metal": GILT, "glove_gem": X.Gem(DEEP, VOLT, HOT), "stitch": (206, 216, 244),
    "ink": (26, 18, 52), "ink_glow": (92, 98, 196), "dark": (22, 18, 44),
}


# ---- the model ----

def _arch(s: float) -> float:
    """The height of an open page over the plane of the hinge, `s` from the spine: out of the gutter, over, and down."""
    return 0.40 * math.sin(math.pi * min(1.0, max(0.0, s) / WIDTH) ** 0.55) - 0.34 * math.exp(-max(0.0, s) / 0.16)


def _across() -> np.ndarray:
    """Where the page is sampled, from just past the hinge (so that the halves of the open book meet) to its edge."""
    return np.linspace(-0.08, WIDTH, 10)


def _handle(s) -> None:
    """The iron handle under the spine: a wound grip, two arched arms up to the book, a hooked end."""
    s.wrap(-2.6, 2.5, 0.58)
    s.lathe([(-4.3, 0.0), (-4.0, 0.20), (-3.6, 0.32), (-3.3, 0.62), (-2.95, 0.72), (-2.6, 0.62), (-2.5, 0.50)], "trim",
            sides=16)
    s.lathe([(2.4, 0.56), (2.5, 0.76), (2.75, 0.80), (2.9, 0.62)], "trim", sides=18)
    s.sweep([s.at(2.7, 0.0), s.at(4.2, 0.0), s.at(5.6, 0.05), s.at(6.5, 0.40), s.at(6.9, 1.05), s.at(6.5, 1.45)],
            [0.46, 0.38, 0.30, 0.24, 0.17, 0.0], "metal", "staff", sides=8)
    under = HINGE_LIFT - BLOCK - BOARD
    for a, lean in ((3.5, -0.3), (5.6, 0.3)):
        root, top = _G + _A * a, _G + _A * (a + lean) + _N * (under + 0.05)
        s.sweep([root, root * 0.6 + top * 0.4 - _A * lean * 0.5, top], [0.30, 0.20, 0.34], "metal", "staff", sides=8)
        s.torus((root + top) / 2.0 - _A * lean * 0.2, top - root, 0.24, (0.09, 0.12), "trim", steps=16, upto=1)


def _spine(s) -> None:
    """The rounded back of the book and the raised gilt bands over its cords."""
    r = BLOCK + BOARD
    rows = [(v, [_at(a, r * math.sin(t), -r * math.cos(t)) for t in np.radians(np.linspace(-84.0, 84.0, 9))])
            for v, a in zip((0.0, 0.33, 0.67, 1.0), np.linspace(LENGTH / 2.0 + LIP, -LENGTH / 2.0 + 0.1, 4))]
    s.grid(rows, "spine", "staff", outward=_at(0.0, 0.0, 0.5), back_rect="dark")
    for a in (-1.85, -0.65, 0.65, 1.85):
        s.torus(_at(a, 0.0, 0.0), _A, r + 0.02, (0.09, 0.14), "trim", front=-_N, arc=(-82.0, 82.0), steps=36, upto=1)


def _pages(s, joint: str, side: float) -> None:
    """Half the pages: the open page arched over the gutter, the edges of the leaves on three sides."""
    across = _across() if side > 0.0 else _across()[::-1]
    middle = _at(0.0, side * 0.5 * WIDTH, -BLOCK * 0.7)
    rows = [(v, [_at(a, side * d, _arch(d)) for d in across]) for v, a in
            zip((0.0, 0.33, 0.67, 1.0), np.linspace(LENGTH / 2.0, -LENGTH / 2.0, 4))]
    s.grid(rows, "page_r" if side > 0.0 else "page_l", joint, outward=middle)
    for a in (LENGTH / 2.0, -LENGTH / 2.0):
        rows = [(0.0, [_at(a, side * d, _arch(d)) for d in across]), (1.0, [_at(a, side * d, -BLOCK) for d in across])]
        s.grid(rows, "leaves", joint, outward=middle)
    fore = [(v, [_at(a, side * (WIDTH - dip), n) for a in np.linspace(-LENGTH / 2.0, LENGTH / 2.0, 4)])
            for v, n, dip in ((0.0, 0.0, 0.0), (0.5, -BLOCK / 2.0, 0.08), (1.0, -BLOCK, 0.0))]
    s.grid(fore, "leaves", joint, outward=middle)


def _board(s, joint: str, side: float) -> None:
    """A board: tooled leather with a gilt rim, horned corner plates, a boss with a storm stone on its outside."""
    n, a = -BLOCK - BOARD / 2.0, LENGTH / 2.0 + LIP
    outline = [(-a, 0.12), (a, 0.12), (a, EDGE - 0.30), (a - 0.30, EDGE), (-a + 0.30, EDGE), (-a, EDGE - 0.30)]
    s.plate(outline, BOARD, "cover", _at(0.0, 0.0, n), _A, _S * side, joint, bevel=0.05, edge="trim")
    half = [(-0.12, -0.12), (0.42, -0.16), (0.95, -0.12), (1.50, -0.20), (1.18, 0.12), (0.82, 0.24), (0.66, 0.44)]
    corner = half + [(y, x) for x, y in reversed(half[1:])]
    for end in (-1.0, 1.0):
        at = _at(end * a, side * EDGE, n)
        s.plate(corner, BOARD + 0.20, "trim", at, -_A * end, -_S * side, joint, bevel=0.10)
        s.rivets([(at - _A * end * 0.34 - _S * side * 0.34 + _N * k * (BOARD / 2.0 + 0.08), _N * k) for k in (-1.0, 1.0)],
                 0.13, "metal", joint)
    boss = _at(0.0, side * (EDGE / 2.0 + 0.1), n - BOARD / 2.0)
    s.lathe([(-0.02, 0.98), (0.08, 0.92), (0.12, 0.74), (0.22, 0.66), (0.22, 0.50)], "trim", joint, sides=20, base=boss,
            axis=-_N)
    s.cut(boss - _N * 0.10, _N, 0.52, 0.72, "crystal", joint, sides=8, waist=0.42, crown=0.58)


def _clasps(s) -> None:
    """Two straps off the left board's fore edge with gilt tongues; their studs on the right board."""
    turned = Q.normalize(_S * (1.0, 0.0, 1.0) + (0.0, 0.0, 0.9))  # they show the player their flat side
    for name, top in _CLASPS.items():
        path = [top + _S * 0.10, top - _S * 0.10 + _DOWN * 0.10, top - _S * 0.10 + _DOWN * 0.50, top + _DOWN * 0.95]
        s.sweep(path, (0.22, 0.05), "wrap", name, sides=4, up=turned, smooth_angle=46.0)
        s.blade([path[-1] - _DOWN * 0.12, path[-1] + _DOWN * 0.16, path[-1] + _DOWN * 0.60], [0.22, 0.32, 0.0], 0.16,
                "trim", name, face=turned)
        s.lathe([(-0.05, 0.20), (0.12, 0.20), (0.18, 0.30), (0.26, 0.28), (0.32, 0.0)], "trim", "cover_r", sides=10,
                base=top + _S * (2.0 * EDGE - 0.05), axis=_S, upto=1)


def _loose_leaf(s, name: str, k: int) -> None:
    """The k-th leaf over the left half (0 = the lowest, a little smaller than those on it)."""
    inset = 0.03 * (len(LEAVES) - k)
    rows = [(v, [_at(a, -d * (1.0 - 0.5 * inset), _arch(d) + 0.018 * (k + 1) * min(1.0, abs(d) * 4.0))
                 for d in _across()[::-1]])
            for v, a in zip((0.0, 0.33, 0.67, 1.0), np.linspace(LENGTH / 2.0 - inset, -LENGTH / 2.0 + inset, 4))]
    s.grid(rows, "page_l", name, outward=_at(0.0, -0.5 * WIDTH, -BLOCK), back_rect="page_r")


def _bookmark(s) -> None:
    """A silk ribbon out of the pages, over the edge of the board and down, with a swallow's tail."""
    def skin(p):
        return ("mark_2", "mark_1", K.smooth((float((np.asarray(p) - _MARK) @ _DOWN) / _MARK_LENGTH - 0.75) * 2.0))
    lip = _at(-LENGTH / 2.0 - LIP - 0.10, -1.5, -0.30)
    rows = []
    for i, share in enumerate(np.linspace(0.0, 1.0, 7)):
        p = _MARK * (1.0 - min(1.0, share * 5.0)) + lip * min(1.0, share * 5.0) + _DOWN * max(0.0, share - 0.12) * 2.9
        half = 0.27 + 0.07 * share
        notch = -_DOWN * 0.40 if i == 6 else np.zeros(3)
        rows.append((share, [p - _S * half, p + notch - _A * 0.05 * math.sin(6.0 * share), p + _S * half]))
    s.grid(rows, "ribbon", skin, back_rect="ribbon")


def _stone(s) -> None:
    """The storm crystal and the splinters that circle it."""
    s.cut(_STONE, _N, 0.44, 1.65, "crystal", "orb", sides=6, waist=0.40, crown=0.62)
    for k in range(3):
        out = Q.rotate(Q.axis_angle(_N, 120.0 * k + 20.0), _S)
        s.cut(_STONE + out * 0.78 + _N * 0.22 * (k - 1), _N + out * 0.35, 0.12, 0.56, "crystal", "orb", sides=5, upto=1)


def _halo(s) -> None:
    """The ring round the stone: gilt, with six runes in glowing lozenges and thorns between them."""
    s.torus(_STONE, _N, _HALO, (0.07, 0.09), "trim", "halo", steps=48, sides=5)
    for k in range(RUNES):
        out, thorn = (Q.rotate(Q.axis_angle(_N, 360.0 * at / RUNES), _S) for at in (k, k + 0.5))
        lozenge = [(-0.34, 0.0), (0.0, -0.44), (0.34, 0.0), (0.0, 0.44)]
        s.plate(lozenge, 0.16, f"rune_{'abc'[k % 3]}", _STONE + out * (_HALO + 0.02), np.cross(_N, out), out, "halo",
                bevel=0.04, edge="trim")
        s.blade([_STONE + thorn * (_HALO + r) for r in (-0.02, 0.18, 0.42)], [0.12, 0.08, 0.0], 0.10, "trim", "halo", face=_N,
                upto=1)


_FACE = np.array([0.18, 0.25, -1.0])             # sparks lie flat to the player
_ZIGZAG = ((0.0, 0.0, 0.07), (0.17, 0.26, 0.13), (0.30, -0.10, 0.11), (0.52, 0.27, 0.13), (0.63, -0.16, 0.10),
           (0.84, 0.08, 0.07), (1.0, 0.0, 0.0))  # a spark: (share of its length, inches aside, half width)


def _spark(s, joint: str, target, aside: float) -> None:
    """A crooked bolt from the stone to a point of the page, a twig on its elbow."""
    way = np.asarray(target) - _STONE
    side = Q.normalize(np.cross(way, _FACE)) * aside
    path = [_STONE + way * share + side * off for share, off, _ in _ZIGZAG]
    twig = [path[3], path[3] + way * 0.14 + side * 0.34, path[3] + way * 0.30 + side * 0.36]
    with s.no_outline():
        s.blade(path, [half for *_, half in _ZIGZAG], 0.06, "spark", joint, face=_FACE, curve=False)
        s.blade(twig, [0.10, 0.08, 0.0], 0.05, "spark", joint, face=_FACE, curve=False, upto=0)


def build(s):
    """The object in the hand; returns the focus tip: where the stone is while a beam runs."""
    _handle(s)
    _spine(s)
    for joint, side in (("cover_l", -1.0), ("cover_r", 1.0)):
        _pages(s, joint, side)
        _board(s, joint, side)
    _clasps(s)
    for k, name in enumerate(LEAVES):
        _loose_leaf(s, name, k)
    _bookmark(s)
    _stone(s)
    _halo(s)
    _spark(s, "spark_1", _at(0.8, 1.35, 0.25), 1.0)
    _spark(s, "spark_2", _at(1.0, -1.25, 0.30), -1.0)
    held = cast(s.rig, HOLD_SECONDS, CAST_SECONDS)
    turn, at = s.rig.frame(held)
    return Q.rotate(Q.conj(turn), s.rig.frame(held, "orb")[1] - at)


# ---- the paint ----

_PAGE_W, _PAGE_H = 3.2, 5.0                      # the units the pages are drawn in

_BOLT = ((0.16, -0.52), (-0.17, 0.02), (0.15, -0.04), (-0.16, 0.54))   # the sign of the storm, in a unit box


def _bolt(x, y, cx: float, cy: float, size: float, width: float = 0.17):
    """A mask of the storm's sign, `size` high."""
    return X.stroke(x, y, [(cx + a * size, cy + b * size) for a, b in _BOLT],
                    [width * size * w for w in (0.55, 1.0, 1.0, 0.0)])


def _ring(x, y, cx: float, cy: float, radius: float, half: float):
    return X.edge(half - np.abs(np.hypot(x - cx, y - cy) - radius), 0.0, 0.008)


def _script(rng, x, y, box, lines: int, letters: int):
    """Lines of runic script in box = (left, top, right, bottom), in the pages' inches: words of uneven length."""
    left, top, right, bottom = box
    out, pitch = np.zeros_like(x), (bottom - top) / lines
    for k in range(lines):
        row = (y[:, 0] >= top + k * pitch) & (y[:, 0] < top + (k + 1) * pitch)
        u, v = (y[row] - top - k * pitch) / pitch, (x[row] - left) / (right - left)
        text = X.runes(rng, u, v, letters, width=0.10, size=(0.62, 0.66))
        gap = rng.integers(2, letters - 1)
        end = 1.0 if k < lines - 1 else 0.62
        out[row] = text * (np.floor(v * letters) != gap) * (v < end)
    return out


def _paper(u, v, gutter: float):
    """A leaf: flat parchment, the shadow of the gutter, a worn edge."""
    from_spine = np.abs(u - gutter) + 0.012 * np.sin(v * 23.0)
    img = X.mix(X.flat(u, PAPER.base), PAPER.dark, X.edge(-from_spine, -0.13, 0.004))
    img = X.mix(img, PAPER.light, X.edge(from_spine, 0.30, 0.004) * X.edge(-from_spine, -0.44, 0.004))
    rim = np.minimum(np.minimum(v, 1.0 - v) * _PAGE_H, (1.0 - from_spine) * _PAGE_W)
    return X.mix(img, PAPER.dark, X.edge(-rim + 0.03 * np.sin((u + v) * 60.0), -0.07, 0.008))


def _put_page(atlas, name: str, img, ink, glow, core) -> None:
    """A page with its script in ink and its living signs drawn in light, white-hot where `core` is 1."""
    atlas.put(name, X.mix(X.mix(X.mix(img, INDIGO, ink), VOLT, glow), HOT, core), spec=0.0, detail=0.5)
    atlas.masks(name)[..., 1] = glow


def _paint_right(atlas, rng) -> None:
    """The great sigil: the storm's sign in a double ring with a star of six and runes, script over and under it."""
    u, v = K.uv(atlas, "page_r")
    x, y = u * _PAGE_W, v * _PAGE_H
    cx, cy, r = 1.66, 2.46, 1.24
    ink = _script(rng, x, y, (0.55, 0.28, 2.95, 0.98), 3, 13)
    ink = np.maximum(ink, _script(rng, x, y, (0.55, 3.98, 2.95, 4.70), 3, 13))
    points = [(cx + 0.90 * math.cos(a), cy + 0.90 * math.sin(a)) for a in np.radians(np.arange(0, 360, 60) + 30.0)]
    for start in (0, 1):
        star = [points[(start + 2 * k) % 6] for k in range(4)]
        ink = np.maximum(ink, X.stroke(x, y, star, [0.035] * 4))
    for a in np.radians(np.arange(0, 360, 30)):
        ink = np.maximum(ink, X.stroke(x, y, [(cx + rr * math.cos(a), cy + rr * math.sin(a)) for rr in (r - 0.24, r - 0.10)],
                                       [0.07, 0.03]))
    img = _paper(u, v, 0.0)
    disc = X.edge(r - np.hypot(x - cx, y - cy), 0.0, 0.008)
    img = X.mix(img, (196, 214, 240), 0.55 * disc)
    glow = np.maximum(_ring(x, y, cx, cy, r, 0.045), _ring(x, y, cx, cy, r - 0.32, 0.022))
    sign = _bolt(x, y, cx, cy, 1.42, 0.19)
    img = X.mix(img, DEEP, np.maximum(_bolt(x, y, cx, cy, 1.52, 0.27), X.edge(0.10 - np.abs(np.hypot(x - cx, y - cy) - r), 0.0, 0.008)))
    _put_page(atlas, "page_r", img, ink * (1.0 - _bolt(x, y, cx, cy, 1.52, 0.27)), np.maximum(glow, sign),
              _bolt(x, y, cx, cy, 1.36, 0.09))


def _paint_left(atlas, rng) -> None:
    """A page of script with a gilt initial, and the spell's figure: a bolt that leaps from man to man."""
    u, v = K.uv(atlas, "page_l")
    x, y = u * _PAGE_W, v * _PAGE_H
    ink = _script(rng, x, y, (1.22, 0.36, 2.72, 1.30), 4, 8)
    ink = np.maximum(ink, _script(rng, x, y, (0.28, 1.42, 2.72, 2.84), 6, 13))
    ink = np.maximum(ink, _script(rng, x, y, (0.28, 4.30, 2.72, 4.76), 2, 13))
    img = _paper(u, v, 1.0)
    square = np.maximum(np.abs(x - 0.70), np.abs(y - 0.82))
    img = X.mix(X.mix(img, GILT.pen, X.edge(-square, -0.45, 0.008)), GILT.base, X.edge(-square, -0.41, 0.008))
    img = X.mix(X.mix(img, GILT.light, X.edge(-square, -0.41, 0.008) * (x + y < 1.26)), HIDE.base, X.edge(-square, -0.32, 0.008))
    glow = _bolt(x, y, 0.70, 0.82, 0.56, 0.20)
    foes = ((0.55, 3.72), (1.52, 3.26), (2.44, 3.76))
    for a, b in pairwise(foes):
        mid = ((a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0)
        glow = np.maximum(glow, X.stroke(x, y, [a, (mid[0] - 0.04, mid[1] - 0.20), (mid[0] + 0.05, mid[1] + 0.16), b],
                                         [0.06, 0.09, 0.09, 0.05]))
    for fx, fy in foes:
        spot = np.hypot(x - fx, y - fy)
        img = X.mix(img, DEEP, X.edge(-spot, -0.27, 0.008))
        glow = np.maximum(glow * (spot > 0.27), X.edge(-np.abs(spot - 0.21), -0.035, 0.008))
        ink = np.maximum(ink, _ring(x, y, fx, fy, 0.34, 0.015))
        glow = np.maximum(glow, X.edge(-spot, -0.09, 0.008))
    _put_page(atlas, "page_l", img, ink, glow, _bolt(x, y, 0.70, 0.82, 0.50, 0.08))


def _paint_cover(atlas) -> None:
    """A board: a gilt frame, scrolls of cloud above and below a sunburst of bolts round the boss."""
    v, u = K.uv(atlas, "cover")  # the rect lies on its side: from here u runs along the spine, v across the board
    along, across = v * (LENGTH + 2.0 * LIP), (1.0 - u) * EDGE
    img = X.mix(X.flat(u, HIDE.base), HIDE.dark, X.edge(along * 0.7 + across + 0.2 * np.sin(along * 3.0), 4.2, 0.01))
    img = X.mix(img, HIDE.light, X.stroke(along, across, [(0.6, 2.75), (1.7, 3.02)], [0.02, 0.09]))
    cx, cy = (LENGTH + 2.0 * LIP) / 2.0, EDGE / 2.0 + 0.1
    gilt = np.zeros_like(u)
    for low, high in ((0.42, 1.72), (LENGTH + 2.0 * LIP - 1.72, LENGTH + 2.0 * LIP - 0.42)):
        inside = (along > low) & (along < high) & (across > 0.6) & (across < 2.9)
        gilt = np.maximum(gilt, X.scroll((along - low) / (high - low), np.clip((across - 0.6) / 2.3, 0.0, 1.0), 2, 0.055) * inside)
    for k in range(8):
        a = math.radians(45.0 * k + 22.5)
        way, side = np.array([math.cos(a), math.sin(a)]), np.array([-math.sin(a), math.cos(a)])
        points = [np.array([cx, cy]) + way * r + side * o for r, o in ((0.95, 0.0), (1.18, 0.07), (1.22, -0.05), (1.52, 0.0))]
        gilt = np.maximum(gilt, X.stroke(along, across, points, [0.13, 0.12, 0.10, 0.0]))
    rim = np.minimum(np.minimum(along, LENGTH + 2.0 * LIP - along), np.minimum(across - 0.12, EDGE - across))
    gilt = np.maximum(gilt, np.maximum(X.edge(-np.abs(rim - 0.24), -0.035, 0.008), X.edge(-np.abs(rim - 0.34), -0.015, 0.008)))
    img = X.mix(img, GILT.pen, X.edge(gilt, 0.02, 0.02))
    atlas.put("cover", X.mix(img, GILT.base, X.edge(gilt, 0.7, 0.2)), spec=0.2, detail=0.5)


def _paint_small(atlas, rng) -> None:
    """The spine, the edges of the pages, the ring's runes, the ribbon."""
    u, v = K.uv(atlas, "spine")
    img = X.mix(X.flat(u, HIDE.base), HIDE.dark, X.edge(np.abs(u - 0.45), 0.30, 0.01))
    img = X.mix(img, HIDE.light, X.edge(-np.abs(u - 0.38), -0.03, 0.006))
    panel = np.maximum(np.abs(u - 0.5) * 2.2, np.abs(((v * 5.0) % 1.0) - 0.5) * 3.0)
    atlas.put("spine", X.mix(img, GILT.base, X.edge(-np.abs(panel - 0.72), -0.05, 0.02)), spec=0.2, detail=0.5)
    u, v = K.uv(atlas, "leaves")
    img = X.mix(X.flat(u, PAPER.base), PAPER.dark, X.edge(np.sin(v * 58.0 + 1.5 * np.sin(u * 9.0)), 0.35, 0.10))
    atlas.put("leaves", X.mix(img, PAPER.pen, X.edge(np.sin(v * 23.0 + np.sin(u * 14.0)), 0.965, 0.01)), spec=0.0, detail=0.5)
    for name in ("rune_a", "rune_b", "rune_c"):
        u, v = K.uv(atlas, name)
        sign = X.runes(rng, u, v, 1, width=0.09, size=(0.34, 0.46))
        frame = np.abs(u - 0.5) + np.abs(v - 0.5)
        img = X.mix(X.flat(u, DEEP), GILT.base, X.edge(frame, 0.40, 0.01))
        atlas.put(name, X.mix(img, HOT, sign), spec=0.0, detail=0.5)
        atlas.masks(name)[..., 1] = np.maximum(sign, 0.8 * (frame < 0.40))
    u, v = K.uv(atlas, "spark")
    img = X.mix(X.mix(X.flat(u, DEEP), VOLT, X.edge(-np.abs(u - 0.5), -0.36, 0.01)), HOT, X.edge(-np.abs(u - 0.5), -0.24, 0.01))
    atlas.put("spark", img, spec=0.0, illum=1.0, detail=0.5)
    u, v = K.uv(atlas, "ribbon")
    img = X.cloth(rng, u, v, SILK, count=3)
    img = X.mix(img, GILT.base, X.edge(-np.abs(np.abs(u - 0.5) - 0.36), -0.045, 0.008))
    atlas.put("ribbon", X.mix(img, GILT.base, _bolt(u, v * 4.0, 0.5, 3.0, 0.62, 0.20)), spec=0.1, detail=0.5)


def paint(atlas, rng) -> None:
    """Script and living signs on parchment, tooled and gilt leather, runes."""
    _paint_right(atlas, rng)
    _paint_left(atlas, rng)
    _paint_cover(atlas)
    _paint_small(atlas, rng)


# ---- the clips ----

# The state of the book, a vector: the boards raised from flat (90 = shut), each leaf raised from the left half, the roll
# of the book about its spine (degrees); the stone's way along the page normal and along the spine (inches), the turn of
# stone and ring about the normal and how far the ring is tipped up to face down-range (degrees).
_FIELDS = ("left", "right", "leaf_1", "leaf_2", "leaf_3", "roll", "lift", "push", "spin", "face")
_HELD = dict.fromkeys(_FIELDS, 0.0) | {"left": OPEN, "right": OPEN, "face": -24.0}


def _state(**change) -> np.ndarray:
    return np.array([(_HELD | change)[name] for name in _FIELDS])


def _dice(k: int, salt: float) -> float:
    """-1..1 out of a number, the same every time."""
    x = math.sin(k * 127.1 + salt * 311.7) * 43758.5453
    return 2.0 * (x - math.floor(x)) - 1.0


def _book(state, t: float, power: float = 0.0) -> K.Pose:
    """The book's joints in a state; the sparks jump to a new place fifteen times a second, further with `power`."""
    s = dict(zip(_FIELDS, state))
    step = round(t * 30.0) // 2 % 60
    rot = {"cover_l": Q.axis_angle(_A, s["left"]), "cover_r": Q.axis_angle(_A, -s["right"]),
           "staff": Q.axis_angle(_A, s["roll"]), "orb": Q.axis_angle(_N, s["spin"]),
           "halo": Q.chain(Q.axis_angle(_S, -s["face"]), Q.axis_angle(_N, -s["spin"]))}
    for name in LEAVES:
        rot[name] = Q.axis_angle(_A, s[name])
    for salt, name in enumerate(("spark_1", "spark_2")):
        wide = 16.0 + 60.0 * power
        jump = Q.chain(Q.axis_angle(_A, wide * _dice(step, 1.0 + salt)), Q.axis_angle(_S, wide * _dice(step, 3.0 + salt)))
        rot[name] = Q.mul(Q.axis_angle(_N, -s["spin"]), jump)
    place = tuple(_N * s["lift"] + _A * s["push"])
    return K.pose(rot, {"orb": place, "halo": place})


def _body(root=(0.0, 0.0, 0.0), move=(0.0, 0.0, 0.0), arm=(0.0, 0.0, 0.0), hand=(0.0, 0.0, 0.0)) -> K.Pose:
    """The right arm from the way the book is held: rotations (rx, ry, rz) of root, elbow and wrist, the root's offset."""
    def turn(r):
        return Q.chain(Q.rx(r[0]), Q.ry(r[1]), Q.rz(r[2]))
    return K.pose({"root": turn(root), "arm_r": turn(arm), "hand_r": turn(np.add(hand, (-9.0, 0.0, 0.0)))},
                  {"root": np.add(move, (-1.1, 0.6, 2.0))})


def _idle_body(t: float) -> K.Pose:
    return K.add(_body(), K.breathe(t, IDLE_SECONDS, lift=0.10, pitch=0.5, yaw=0.35))


def _idle_state(t: float) -> np.ndarray:
    """The boards breathe, the top leaf lifts in the draught and falls back, the stone bobs and turns with its ring."""
    draught = V.flow([(0.0, 0.0), (1.1, 0.0), (1.9, 30.0), (2.15, 26.0), (2.55, 0.0), (2.8, 6.0), (3.05, 0.0), (4.0, 0.0)], t)[0]
    flutter = 2.0 + 2.0 * K.wave(t, 1.0)
    breath = 0.8 * K.wave(t, IDLE_SECONDS, 0.25)
    return _state(left=OPEN + breath, right=OPEN + breath, leaf_2=0.4 * flutter, leaf_3=draught + flutter,
                  lift=0.12 * K.wave(t, 2.0), spin=360.0 * t / IDLE_SECONDS, face=-24.0 + 7.0 * K.wave(t, 4.0, 0.3))


def idle(rig, t, dur):
    """The open book breathes on the hand while the stone turns in its ring and spits sparks at the pages."""
    p = K.add(_idle_body(t), _book(_idle_state(t), t))
    for late, (joint, _) in enumerate(_LOOSE):
        sway = Q.chain(Q.rx(2.5 * K.wave(t, 2.0) * (1.0 + 0.4 * late)), Q.rz(3.0 * K.wave(t, 4.0)))
        parent = rig.frame(p, rig.sk.names[rig.sk.parents[rig.j(joint)]])[0]
        p = K.set_joints(p, {joint: Q.mul(Q.conj(parent), sway)})
    return p


_LOOSE = (*((name, 1.1) for name in _CLASPS), ("mark_1", 1.6), ("mark_2", 1.2))  # what hangs, its pendulum's length


def _hanging(clip):
    """A clip with the clasps and the two halves of the bookmark swinging as pendulums."""
    for joint, length in _LOOSE:
        clip = V.swinging(clip, joint, length)
    return clip


def _home_state(spin: float = 0.0) -> np.ndarray:
    state = _idle_state(0.0)
    state[_FIELDS.index("spin")] = spin
    return state


@_hanging
def draw(rig, t, dur):
    """Tossed up shut from below; the boards fall open with a clap, the leaves flop over and the stone leaps out."""
    body = K.keyframed([(0.0, K.add(K.lowered(13.0), _body())), (0.15, _body((-2.0, 0.0, -5.0), (-0.6, -2.0, -0.6), hand=(4.0, 0.0, 0.0)), K.ease_out),
                        (0.24, _body((-2.5, 0.0, -1.0), (-0.4, 0.2, 0.1), hand=(-7.0, 0.0, 0.0))),
                        (0.31, _body((1.4, 0.0, 0.5), (0.0, -0.45, 0.0), hand=(3.0, 0.0, 0.0)), K.ease_in),
                        (0.39, _body((-0.5, 0.0, 0.0), (0.0, 0.12, 0.0))), (dur, _idle_body(0.0))], t)
    shut = dict(left=SHUT, right=SHUT, lift=-1.2, push=0.6, spin=-300.0)
    book = K.track([(0.0, _state(**shut, roll=-34.0)), (0.15, _state(**shut, roll=-28.0)),
                    (0.23, _state(**(shut | {"left": 78.0, "right": 82.0}), roll=-18.0)),
                    (0.30, _state(left=-8.0, right=-6.0, leaf_1=35.0, leaf_2=62.0, leaf_3=88.0, lift=0.9, spin=-150.0, face=60.0), K.ease_in),
                    (0.38, _state(left=OPEN + 6.0, right=OPEN + 5.0, leaf_1=6.0, leaf_2=18.0, leaf_3=36.0, lift=-0.15, spin=-60.0), K.ease_out),
                    (0.45, _state(left=OPEN - 1.5, right=OPEN - 1.0, leaf_3=8.0, spin=-12.0)), (dur, _home_state())], t)
    return K.add(body, _book(book, t, 0.8 * (1.0 - K.smooth((t - 0.3) / 0.2))))


@_hanging
def cast(rig, t, dur):
    """The book is thrown open down-range: leaves on end, the ring swung up before the stone (the pose a beam keeps);
    then it kicks, the leaves slap down and the ring spins out."""
    def shake(k):
        return _dice(round(t * 30.0), float(k))
    body = K.keyframed([(0.0, _idle_body(0.0)), (0.04, _body((1.0, 0.0, 0.0), (0.0, -0.2, -0.5), hand=(3.0, 0.0, 0.0)), K.ease_out),
                        (0.10, _body((-1.4, 0.6, 1.0), (0.2, 0.55, 1.1), hand=(-5.0, 0.0, 2.0)), K.ease_in),
                        (0.175, _body((-0.8, 0.4, 0.6), (0.15, 0.35, 0.7), hand=(-3.5, 0.0, 1.0))),
                        (0.25, _body((1.8, 0.0, -0.8), (0.0, -0.2, -0.7), hand=(2.5, 0.0, 0.0)), K.ease_in),
                        (0.36, _body((-0.5, 0.0, 0.2), (0.0, 0.08, 0.12))), (dur, _idle_body(0.0))], t)
    book = K.track([(0.0, _home_state()), (0.04, _state(left=OPEN + 9.0, right=OPEN + 9.0, leaf_3=6.0, lift=-0.4, spin=-20.0)),
                    (0.10, _state(left=-6.0, right=-6.0, leaf_1=52.0, leaf_2=84.0, leaf_3=116.0, roll=5.0, lift=0.35, push=0.7, spin=80.0, face=74.0), K.ease_in),
                    (0.175, _state(left=-3.0, right=-3.0, leaf_1=60.0, leaf_2=92.0, leaf_3=122.0, roll=4.0, lift=0.25, push=0.5, spin=120.0, face=64.0)),
                    (0.26, _state(left=OPEN + 6.0, right=OPEN + 6.0, leaf_1=-1.0, leaf_2=6.0, leaf_3=14.0, roll=2.0, lift=-0.25, spin=270.0, face=0.0), K.ease_in),
                    (0.37, _state(left=OPEN - 1.5, right=OPEN - 1.5, leaf_3=3.0, lift=0.08, spin=345.0, face=18.0)), (dur, _home_state(360.0))], t)
    power = K.track([(0.0, 0.0), (0.09, 1.0), (0.18, 1.0), (0.35, 0.0)], t)
    buzz = K.pose({"staff": Q.axis_angle(_A, 1.4 * power * shake(1)), "root": Q.rx(0.25 * power * shake(2))})
    return K.add(K.add(body, _book(book, t, power)), buzz)


TURNS = (0.75, 1.40)            # inspect: when the left hand takes the top leaf and the one under it
TURN = 0.5                      # seconds a turn takes
TURNED = 176.0 - 2.0 * OPEN     # a turned leaf lies on the right half


def _turned(t: float, start: float) -> float:
    """A leaf turned from `start`: the hand lifts it past upright and lets go, it falls and springs once."""
    return K.track([(start, 0.0), (start + 0.45 * TURN, 66.0, K.ease_in), (start + 0.6 * TURN, 112.0, K.linear), (start + 0.85 * TURN, TURNED, K.ease_in),
                    (start + TURN, TURNED - 9.0, K.ease_out), (start + 1.2 * TURN, TURNED, K.ease_in)], t)


def _inspect_book(t: float) -> np.ndarray:
    """Pages turned, the book clapped shut to show its cover, and shaken open again."""
    leaves = dict(leaf_2=_turned(t, TURNS[1]), leaf_3=_turned(t, TURNS[0]))
    if t > 2.6:
        leaves = dict.fromkeys(leaves, 0.0)
    read = dict(roll=-12.0, lift=-0.2, push=0.5)
    shut = dict(left=SHUT, right=SHUT, lift=-0.7, push=1.5)
    return K.track([(0.0, _home_state()), (0.5, _state(**read, **leaves, spin=60.0)), (2.15, _state(**read, **leaves, spin=200.0)),
                    (2.30, _state(**(read | {"left": 2.0, "right": 2.0}), **leaves, spin=230.0)),
                    (2.48, _state(**shut, leaf_2=0.0, leaf_3=0.0, roll=48.0, spin=330.0, face=30.0), K.ease_in),
                    (2.60, _state(**(shut | {"left": 84.0, "right": 84.0}), roll=56.0, spin=350.0), K.ease_out),
                    (2.72, _state(**shut, roll=60.0, spin=360.0)), (3.70, _state(**shut, roll=66.0, spin=480.0)),
                    (3.85, _state(**shut, roll=44.0, spin=500.0)),
                    (4.02, _state(left=-8.0, right=-6.0, leaf_1=30.0, leaf_2=60.0, leaf_3=90.0, lift=0.7, spin=580.0, face=60.0), K.ease_in),
                    (4.18, _state(left=OPEN + 6.0, right=OPEN + 5.0, leaf_2=14.0, leaf_3=30.0, lift=-0.1, spin=660.0), K.ease_out),
                    (4.40, _state(left=OPEN - 1.0, right=OPEN - 1.0, leaf_3=4.0, spin=705.0)), (INSPECT_SECONDS, _home_state(720.0))], t)


def _inspect_body(t: float) -> K.Pose:
    read = _body((-2.0, 1.0, 2.0), (0.7, 0.3, -1.6), hand=(-12.0, 0.0, 3.0))
    lean = _body((-2.4, 1.8, 3.4), (0.8, 0.4, -1.8), hand=(-14.0, 0.0, 5.0))
    show = _body((-3.0, 2.0, -2.0), (2.7, -1.5, -2.6), hand=(-10.0, 0.0, -4.0))
    clap = K.add(show, K.pose({"hand_r": Q.rx(4.0)}, {"root": (0.0, -0.4, 0.0)}))
    tilt = K.add(show, K.pose({"root": Q.ry(2.0), "hand_r": Q.rz(5.0)}, {"root": (0.2, 0.2, -0.3)}))
    return K.keyframed([(0.0, _idle_body(0.0)), (0.5, read), (1.1, lean), (1.75, read), (2.25, lean), (2.48, clap, K.ease_in), (2.7, show, K.ease_out),
                        (3.6, tilt), (3.82, _body((-2.0, 0.0, 0.0), (0.2, 0.5, 0.0), hand=(-6.0, 0.0, 0.0))),
                        (4.02, _body((1.6, 0.0, 0.4), (0.0, -0.5, 0.1), hand=(3.0, 0.0, 0.0)), K.ease_in), (4.25, _body((-0.5, 0.0, 0.0), (0.0, 0.12, 0.0))),
                        (INSPECT_SECONDS, _idle_body(0.0))], t)


def _left_key(rig, p: K.Pose, key) -> K.Pose:
    """The left arm for a key (joint, bind point, side of the leaf the fingers lie on, forearm), or out of view (None)."""
    if key is None:
        return K.LEFT_DOWN
    joint, point, out, forearm = key
    turn = rig.frame(p, joint)[0]
    return V.left_on(rig, p, rig.at(p, joint, point), Q.rotate(turn, out), np.asarray(forearm), reach=6.5)


def _with_left(rig, p: K.Pose, keys, t: float) -> K.Pose:
    """p with the left hand on its way between keys [(time, key), ...]."""
    for (t0, a), (t1, b) in pairwise(keys):
        if t0 <= t <= t1:
            return K.merge(p, K.blend(_left_key(rig, p, a), _left_key(rig, p, b), K.smooth((t - t0) / (t1 - t0))))
    return p


@_hanging
def inspect(rig, t, dur):
    """Read: the left hand turns two leaves; then the book claps shut, shows its cover and falls open again."""
    p = K.add(_inspect_body(t), _book(_inspect_book(t), t, 0.6 * K.smooth((t - 3.9) / 0.1) * (1.0 - K.smooth((t - 4.1) / 0.4))))
    corner = _at(-LENGTH / 2.0 + 0.9, -WIDTH + 0.25, 0.05)
    over = _at(-LENGTH / 2.0 + 0.6, -WIDTH - 0.4, 1.5)
    keys = [(0.2, None)]
    for leaf, start in zip(("leaf_3", "leaf_2"), TURNS):
        keys += [(start - 0.15, ("cover_l", over, _N, (-0.50, 0.80, 0.34))), (start, (leaf, corner, _N, (-0.50, 0.80, 0.34))),
                 (start + 0.45 * TURN, (leaf, corner, _N, (-0.58, 0.80, 0.10)))]
    keys += [(TURNS[1] + 0.45 * TURN + 0.2, ("cover_l", over, _N, (-0.50, 0.80, 0.34))), (2.3, None)]
    return _with_left(rig, p, keys, t)


ANIMS = K.clips(idle=(IDLE_SECONDS, idle), draw=draw, cast=(CAST_SECONDS, cast), inspect=(INSPECT_SECONDS, inspect))
EVENTS = [("cast", 0, "cast_release")]
