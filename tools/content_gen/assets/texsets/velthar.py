"""Spire of Vel'Thar: a mage academy at night. See texsets/__init__.py."""

import math
from functools import partial

import numpy as np

from .. import brushwork as B, common as C, hangings as HANG, ornament as ORN, patterns as P, pictures as X
from .. import surfaces as F
from ..mesh import spline
from ..paint import calm, sheet, texture as T

VT_WOOD = [(0.0, (74, 42, 30)), (0.45, (112, 66, 44)), (0.8, (140, 88, 58)), (1.0, (158, 104, 70))]
VT_WALNUT = [(0.0, (62, 42, 34)), (0.45, (98, 68, 50)), (0.8, (124, 90, 66)), (1.0, (146, 110, 82))]
VT_GOLD = (214, 174, 92)
VT_NIGHT = (44, 54, 108)
VT_VIOLET = (92, 72, 134)
VT_IVORY = (208, 198, 186)
VT_BRICK = [(130, 134, 156), (118, 122, 146), (140, 142, 162)]
# Marbles: (ground, veins).
IVORY_M, GREY_M = ((212, 203, 192), (164, 146, 134)), ((172, 172, 182), (128, 126, 142))
NIGHT_M, WINE_M = ((82, 88, 126), (152, 156, 188)), ((126, 78, 92), (184, 146, 146))


# ---- Marble ----

def _veined(rng, w, h, S, base, vein):
    """Marble in one piece: soft clouds, and veins that swell and break off."""
    img = B.daub(rng, np.broadcast_to(C.rgb(base), (h, w, 3)).astype(np.float32), 4, 0.035, 4, 1.2)
    for cells, half, amount in ((3, 0.85, 0.55), (4, 0.40, 0.40), (6, 0.30, 0.30)):
        f = B.cloud(rng, w, h, cells, 1.0, 5, 0.5)
        slope = np.hypot(np.roll(f, -1, 0) - np.roll(f, 1, 0), np.roll(f, -1, 1) - np.roll(f, 1, 1)) * 0.5
        away = np.abs(f - float(np.median(f))) / np.maximum(slope, 1e-5) / S            # about units from the vein
        swell = 2.8 * B.cloud(rng, w, h, 5, 1.0, 3) - 1.0
        img = B.over(img, vein, amount * B.cut(half * swell - np.minimum(away, 9.0), 0.0))
    return img


def _inlay_cabochon(x, y, _w, _h):
    """Octagons with a small dark square set on its point between every four."""
    u, v = np.abs(x % 64 - 32), np.abs(y % 64 - 32)
    corner = (32 - u) + (32 - v)
    return [(1, 11.0 - corner)], np.where(corner > 11.0, np.minimum(32 - u, 32 - v), 9.0)


def _inlay_opus(x, y, w, h):
    """A pavement of great discs in squares, tied by bands with a small disc at each crossing."""
    u, v = np.abs(x - w / 2), np.abs(y - h / 2)
    r, square = np.hypot(u, v), np.maximum(u, v)
    star = np.minimum(square, (u + v) * 0.7071)
    cross = np.hypot(w / 2 - u, h / 2 - v)
    return [(2, square - 0.43 * w), (0, 0.055 * w - cross), (1, 0.040 * w - cross), (2, 0.375 * w - r),
            (0, 0.325 * w - r), (1, 0.200 * w - star), (3, 0.150 * w - r), (0, 0.055 * w - r),
            (1, 0.046 * w - np.hypot(u - 0.345 * w, v - 0.345 * h))], np.full_like(x, 9.0)


def _inlay_panels(x, y, w, h):
    """A wall of framed slabs: a tall one, a low one under it, a dark skirting."""
    side = w / 4 - np.abs(x % (w / 2) - w / 4)
    tall = np.minimum(side - 8, np.minimum(y - 22, 0.60 * h - y))
    low = np.minimum(side - 8, np.minimum(y - 0.60 * h - 12, h - 30 - y))
    return [(3, y - h + 18.0), (1, np.maximum(tall, low) + 2.6), (2, np.maximum(tall, low))], np.full_like(x, 9.0)


INLAYS = {"cabochon": _inlay_cabochon, "opus": _inlay_opus, "panels": _inlay_panels}


def _vt_inlay(rng, W, H, *, marbles, design, rail=False, value=0.56, contrast=0.075, S=2):
    """Cut marbles laid into each other: ``marbles`` = (ground, veins) by number. rail: a moulding along the top."""
    w, h, yy, xx = sheet(W, H, S)
    layers, joints = INLAYS[design](xx / S, yy / S, W, H)
    slabs = [_veined(rng, w, h, S, *marble) for marble in marbles]
    img, line = slabs[0], B.cut(0.45 - joints, 0.0)
    for k, inside in layers:
        m = B.cut(inside, 0.0)
        img = C.lerp(img, slabs[k], m[..., None])
        line = np.maximum(line * (1.0 - m), B.cut(0.42 - np.abs(inside), 0.0))
        near = B.cut(1.6 - np.abs(inside), 0.0)
        face, _ = B.facing(inside)
        img = B.tone(img, near * (0.08 * B.cut(face, 0.3) - 0.08 * B.cut(-face, 0.3)))
    img = B.tone(img, -0.36 * line)
    if rail:
        img = _moulding(img, yy / S, S)
    return calm(img, value, contrast), S


def _moulding(img, y, S, line=VT_GOLD):
    """A rail along the top edge of a panel or tile dado, with a brass line under it."""
    prof = np.select([y < 4, y < 7, y < 9.5, y < 12], [1.0, 0.55, 0.85, 0.2], 0.0).astype(np.float32)
    img = B.over(img, line, 0.9 * ((y > 7) & (y < 9.5)))
    img = B.tone(img, -0.16 * ((y > 12) & (y < 14)))
    return B.carve(img, prof, S, depth=3.4, light=0.55)


# ---- Panelling and tiles to the height of a rail ----

def _vt_wainscot(rng, W, H, *, stops, tiers=((0.0, 1.0),), wide=32, value=0.43, contrast=0.06, S=2):
    """Panelling from the floor to a rail: raised fields ``wide`` across in ``tiers`` (from, to: shares of
    the height)."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    side = wide / 2 - np.abs(x % wide - wide / 2)
    img = B.wood(rng, w, h, stops, S)
    top, foot = 12.0, H - 9.0
    height = np.where(y > foot, 1.0, 0.55).astype(np.float32)
    for lo, hi in tiers:
        e = np.minimum(side - 4.5, np.minimum(y - top - lo * (foot - top) - 4.5, top + hi * (foot - top) - 4.0 - y))
        height = np.where(e > 0, np.where(e < 2.4, 0.0, np.where(e < 4.2, 0.3, 0.62)), height)
        img = B.tone(img, -0.10 * B.cut(np.minimum(e, 2.4 - e), 0.0) + 0.05 * B.cut(e, 4.2))
    img = B.carve(img, height.astype(np.float32), S, depth=2.6, light=0.5)
    return calm(_moulding(img, y, S), value, contrast), S


def _vt_dado(rng, W, H, *, tiles, foot, value=0.5, contrast=0.07, S=2):
    """The painter ``tiles`` between a moulded rail and a stone foot."""
    w, h, yy, _ = sheet(W, H, S)
    y = yy / S
    img = tiles(rng, W, H, S=S)[0]
    stone_ = B.stone(rng, w, h, foot)
    img = C.lerp(img, stone_, ((y < 12) | (y > H - 10)).astype(np.float32)[..., None])
    img = B.carve(img, (y > H - 10).astype(np.float32), S, depth=2.4)
    return calm(_moulding(img, y, S), value, contrast), S


# ---- Shelves ----

def _spine(img, S, x, y, wide, high, colour, bands, gild):
    """One book: a rounded back with a light and a shade, gilt bands."""
    y0, y1, x0, x1 = (round(v * S) for v in (y, y + high, x, x + wide))
    part = img[y0:y1, x0:x1]
    if not part.size:
        return
    u, v = ((np.arange(n) + 0.5) / n for n in (part.shape[1], part.shape[0]))
    amount = 0.22 * ((u > 0.16) & (u < 0.36)) - 0.26 * (u > 0.74) - 0.6 * ((u > 0.95) | (u < 0.05))
    part[:] = B.tone(np.broadcast_to(C.rgb(colour), part.shape), np.broadcast_to(amount, part.shape[:2]))
    for at in bands:
        part[np.abs(v - at) * high < 0.45] = C.rgb(gild) * 0.96
    part[:S] = B.tone(part[:S], -0.35)


def _vt_volumes(rng, W, H, *, colours, stops, rows=2, series=(3, 7), wide=(5.0, 9.0), gild=(222, 184, 104), S=2):
    """Shelves of bound sets: runs of equal volumes, a pile lying flat here and there."""
    w, h = W * S, H * S
    img = B.tone(B.wood(rng, w, h, [(0.0, (48, 34, 34)), (1.0, (48, 34, 34))], S), -0.15)
    shelf = H / rows
    for r in range(rows):
        foot, x, last = (r + 1) * shelf, 0.0, -1
        while x < W - 2:
            k = int(rng.integers(len(colours)))
            k = (k + 1) % len(colours) if k == last else k
            last, broad = k, float(rng.uniform(*wide))
            high = float(rng.uniform(0.62, 0.84)) * (shelf - 7)
            if rng.random() < 0.16 and W - x > 24:                              # a pile: spines on their side
                for i in range(int(rng.integers(3, 5))):
                    tint = colours[int(rng.integers(len(colours)))]
                    long = float(rng.uniform(17, 21))
                    _spine(img, S, x + 0.5, foot - 6.0 * (i + 1), long, 5.8, tint, (0.5,), gild)
                x += 22.5
                continue
            bands = (0.12, 0.30, 0.36, 0.86) if k % 2 else (0.10, 0.16, 0.50, 0.84, 0.90)
            for _ in range(int(rng.integers(*series))):
                _spine(img, S, x, foot - high, min(broad, W - x), high, colours[k], bands, gild)
                x += broad
            x += float(rng.uniform(0, 2.5))
        _shelf_board(rng, img, S, foot - shelf, stops)
    return img, S


def _shelf_board(rng, img, S, y, stops, thick=7):
    """The edge of a shelf at the height ``y`` and its shadow on what stands below it."""
    h, w = img.shape[:2]
    y0, y1 = round(y * S), round((y + thick) * S)
    img[y0:y1] = B.wood(rng, h, w, stops, S).transpose(1, 0, 2)[y0:y1]
    img[y0:y0 + S] = B.tone(img[y0:y0 + S], 0.25)
    img[y1 - S:y1] = B.tone(img[y1 - S:y1], -0.35)
    img[y1:y1 + 4 * S] = B.tone(img[y1:y1 + 4 * S], -0.42)


def _vt_scrolls(rng, W, H, *, stops, paper=(170, 150, 122), cell=32, S=2):
    """A rack of lozenge pigeonholes, each with the ends of a few rolled scrolls."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    a, b = (x + y) / cell, (x - y) / cell
    d = np.minimum(np.minimum(a % 1.0, 1 - a % 1.0), np.minimum(b % 1.0, 1 - b % 1.0)) * cell * 0.7071
    img = B.tone(B.wood(rng, w, h, [(0.0, (72, 54, 48)), (1.0, (72, 54, 48))], S), -0.2)
    half = cell // 2
    for j in range(-1, H // half + 2):
        for i in range(-1, W // half + 2):
            if (i + j) % 2:                                                     # the middles of the lozenges
                hole = np.random.default_rng(i * half % W * 1024 + j * half % H)     # the same across the seam
                _scroll_ends(hole, img, S, i * half, j * half, half, paper)
    lattice = B.cut(2.0 - d, 0.0)
    img = C.lerp(B.tone(img, -0.35 * B.cut(3.6 - d, 0.0)), B.wood(rng, w, h, stops, S), lattice[..., None])
    return B.carve(img, lattice, S, depth=3.0, light=0.5, occlusion=0.6), S


def _scroll_ends(rng, img, S, cx, cy, half, paper):
    """Up to four rolls seen from their ends, round (cx, cy): spirals of paper."""
    h, w = img.shape[:2]
    y0, y1 = (min(max(v * S, 0), h) for v in (cy - half, cy + half))
    x0, x1 = (min(max(v * S, 0), w) for v in (cx - half, cx + half))
    if y0 == y1 or x0 == x1:
        return
    yy, xx = np.mgrid[y0:y1, x0:x1].astype(np.float32) + 0.5
    part = img[y0:y1, x0:x1]
    for dx, dy, r in ((0.0, 5.2, 4.6), (-5.0, 0.2, 4.2), (4.6, 0.0, 4.4), (0.0, -5.0, 3.8)):
        if rng.random() < 0.22:
            continue
        u, v = xx / S - cx - dx, yy / S - cy - dy
        away = np.hypot(u, v)
        curl = np.abs(((away - 0.16 * np.arctan2(v, u)) / 1.3) % 1.0 - 0.5)
        roll = B.tone(np.broadcast_to(C.rgb(paper), part.shape), float(rng.uniform(-0.18, 0.08)))
        roll = B.tone(roll, -0.30 * (curl < 0.17) - 0.5 * (r - away < 0.5))
        part[away < r] = roll[away < r]


def _framed(rng, img, S, W, H, stops=VT_WALNUT, wide=7.0):
    """A walnut frame with a gilt slip."""
    h, w = img.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32) + 0.5
    e = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy)) / S
    img = B.tone(img, -0.28 * B.cut(wide + 1.8 - e, 0.0))
    img = C.lerp(img, B.wood(rng, w, h, stops, S), B.cut(wide - e, 0.0)[..., None])
    img = ORN.gilded(rng, img, VT_GOLD, B.cut(0.9 - np.abs(e - wide + 1.0), 0.0))
    height = np.where(e < wide, np.where(e < 2.0, 0.6, 1.0), 0.0).astype(np.float32)
    return B.carve(img, height, S, depth=2.4, light=0.55)


def _vt_arms(rng, W, H, *, S=2, **shield):
    """The arms of the academy on cloth, in a frame."""
    return _framed(rng, X.shield(rng, W, H, S=S, **shield)[0], S, W, H, wide=5.0), S


# ---- The sky ----

def _star_shape(dr, x, y, r, points=4):
    dr.polygon(HANG.star_points(x, y, r, 0.26 * r, points), fill=255)


def _constellations(rng, w, h, S, count, step, wrap):
    """(lines, stars): masks of ``count`` figures of stars joined by lines, and of loose small stars between them."""
    figures = []
    for k in range(count):
        x, y = (k + rng.uniform(0.25, 0.75)) / count * w, ((k * 0.618) % 1.0) * h
        a, points = rng.uniform(0, 2 * math.pi), []
        for _ in range(int(rng.integers(4, 7))):
            points.append((x, y))
            a += rng.uniform(-1.1, 1.1)
            far = step * S * rng.uniform(0.7, 1.3)
            x, y = x + math.cos(a) * far, y + math.sin(a) * far
        figures.append(points)
    loose = [(rng.uniform(0, w), rng.uniform(0, h), rng.uniform(0.35, 1.0)) for _ in range(round(w * h / S / S / 420))]

    def lines(dr, ox, oy):
        for points in figures:
            dr.line([(x + ox, y + oy) for x, y in points], fill=255, width=max(1, round(0.55 * S)))

    def stars(dr, ox, oy):
        for points in figures:
            for i, (x, y) in enumerate(points):
                _star_shape(dr, x + ox, y + oy, (4.6 if i % 3 == 0 else 3.0) * S, 8 if i % 3 == 0 else 4)
        for x, y, r in loose:
            q = 0.8 * r * S
            dr.ellipse([x + ox - q, y + oy - q, x + ox + q, y + oy + q], fill=255)
    return ORN.mask(w, h, lines, wrap=wrap), ORN.mask(w, h, stars, wrap=wrap)


def _vt_heaven(rng, W, H, *, night=VT_NIGHT, gold=VT_GOLD, value=0.40, S=2):
    """A painted vault of heaven: figures of stars over the circles of the sky."""
    w, h, yy, xx = sheet(W, H, S)
    img = B.daub(rng, np.broadcast_to(C.rgb(night), (h, w, 3)).astype(np.float32), 3, 0.11, 4, 1.4)
    lines, stars = _constellations(rng, w, h, S, 7, 24.0, True)
    r = np.hypot(xx / S - W / 2, yy / S - H / 2)
    rings = sum(B.cut(0.35 - np.abs(r - k * W), 0.0) for k in (0.22, 0.36, 0.485))
    img = B.over(img, gold, 0.30 * rings)
    img = B.over(img, gold, 0.55 * lines)
    return calm(B.over(img, (236, 214, 156), 0.92 * stars), value, 0.1), S


def _vt_starchart(rng, W, H, *, paper=(50, 60, 116), ink=(226, 206, 150), S=2):
    """A chart of the two halves of the sky, in a walnut frame."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    img = B.daub(rng, np.broadcast_to(C.rgb((86, 78, 128)), (h, w, 3)).astype(np.float32), 5, 0.07, 3)
    lines, stars = _constellations(rng, w, h, S, 8, 15.0, False)
    r0 = 0.235 * W
    for cx in (0.265 * W, 0.735 * W):
        r, a = np.hypot(x - cx, y - H / 2), np.arctan2(y - H / 2, x - cx) / (2 * np.pi)
        disc = B.cut(r0 - r, 0.0)
        img = B.over(img, paper, disc)
        net = np.minimum(np.abs(r % (r0 / 3) - r0 / 6 * 1.0) + 9.0 * (r > r0), np.abs(a * 8 % 1.0 - 0.5) * r * 0.78)
        img = B.over(img, ink, 0.30 * disc * B.cut(0.28 - net, 0.0))
        img = B.over(img, ink, disc * np.maximum(0.7 * lines, stars))
        tick = (np.abs(r - r0 - 2.6) < 1.1) & (np.abs(a * 36 % 1.0 - 0.5) > 0.25)
        img = B.over(img, ink, np.maximum(B.cut(0.7 - np.abs(r - r0), 0.0), tick))
        img = B.over(img, ink, B.cut(0.35 - np.abs(r - r0 - 4.4), 0.0))
    corner = ORN.mask(w, h, lambda dr, ox, oy: [_star_shape(dr, w / 2 + s * 0.0, h * k, 6.5 * S, 8)
                                                for s, k in ((0, 0.16), (0, 0.84))], wrap=False)
    img = ORN.gilded(rng, img, VT_GOLD, corner)
    return _framed(rng, img, S, W, H), S


def _vt_orrery(rng, W, H, *, night=VT_NIGHT, S=2):
    """A ceiling painting: the sun with its rays, the planets on their circles, small stars around."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = (xx - w / 2) / S, (yy - h / 2) / S
    r, a = np.hypot(x, y), np.arctan2(y, x) / (2 * np.pi)
    img = B.daub(rng, np.broadcast_to(C.rgb(night), (h, w, 3)).astype(np.float32), 3, 0.12, 4)
    _, stars = _constellations(rng, w, h, S, 5, 26.0, False)
    img = B.over(img, (232, 216, 170), 0.8 * stars * (r > 0.20 * W))
    orbits = [k * W for k in (0.205, 0.285, 0.365, 0.445)]
    for o in orbits:
        img = B.over(img, VT_GOLD, 0.85 * B.cut(0.6 - np.abs(r - o), 0.0))
    turn = (a * 16) % 1.0 - 0.5 + 0.10 * np.sin(r / W * 60) * ((a * 16) % 2.0 > 1.0)
    ray = (0.165 * W - r) / (0.165 * W) * 0.62 - np.abs(turn)
    sun = np.maximum(B.cut(ray, 0.0) * (r < 0.165 * W), B.cut(0.085 * W - r, 0.0))
    img = ORN.gilded(rng, img, (232, 190, 96), sun)
    img = B.tone(img, -0.28 * B.cut(0.7 - np.abs(r - 0.085 * W), 0.0))
    for o, at, size, colour in zip(orbits, (0.13, 0.62, 0.38, 0.86), (4.5, 7.0, 10.0, 8.0),
                                   ((206, 200, 196), (196, 112, 84), (150, 130, 190), (112, 164, 200))):
        px, py = o * math.cos(2 * math.pi * at), o * math.sin(2 * math.pi * at)
        away = np.hypot(x - px, y - py)
        img = B.over(img, colour, B.cut(size - away, 0.0))
        dark = B.cut(np.hypot(x - px + 0.4 * size, y - py + 0.4 * size), size)
        img = B.tone(img, -0.32 * B.cut(size - away, 0.0) * dark)
        img = B.tone(img, -0.6 * B.cut(0.45 - np.abs(away - size), 0.0))
        if size > 9:
            along, across = (x - px) * 0.94 + (y - py) * 0.34, (y - py) * 0.94 - (x - px) * 0.34
            band = np.abs(np.hypot(along, 3.6 * across) - 1.7 * size)
            img = B.over(img, VT_GOLD, B.cut(1.5 - band, 0.0) * np.maximum(y - py - 0.36 * (x - px) > 0, away > size))
    return img, S


def _vt_moons(rng, W, H, *, base, ground=(36, 44, 88), gild=VT_GOLD, value=0.52, contrast=0.11, S=2):
    """A frieze of the moon's phases with stars between them."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    pitch, r = W / 8, 0.19 * H
    k = np.floor(x / pitch).astype(int)
    u, v = x - (k + 0.5) * pitch, y - H / 2
    phase = (k + 1) / 8.0                                                       # 0.5 is the full moon
    edge = np.sqrt(np.clip(r * r - v * v, 0, None))
    lit = np.where(phase <= 0.5, u - np.cos(2 * np.pi * phase) * edge, -np.cos(2 * np.pi * phase) * edge - u)
    disc = r - np.hypot(u, v)
    prof = np.select([y < 3, y < 6, y < 8, y > H - 3, y > H - 6, y > H - 8], [1.0, 0.6, 0.9, 1.0, 0.6, 0.9], 0.0)
    inner = prof == 0
    img = B.over(B.stone(rng, w, h, base), ground, 0.85 * inner)
    img = B.over(img, tuple(int(c * 1.35) for c in ground), B.cut(disc, 0.0))
    ring = B.cut(0.55 - np.abs(disc + 2.4), 0.0)
    gap = np.abs(np.abs(u) - pitch / 2)
    star = B.cut(4.2 - np.minimum(gap + 3.6 * np.abs(v), 3.6 * gap + np.abs(v)), 0.0)
    gold = np.maximum(np.maximum(B.cut(np.minimum(lit, disc), 0.0), ring), star)
    img = ORN.gilded(rng, img, gild, gold)
    img = B.carve(img, np.maximum(prof, 0.7 * gold).astype(np.float32), S, depth=2.8, light=0.55)
    return calm(img, value, contrast), S


def _vt_ward(rng, W, H, *, deep, glow, core, swirl=False, S=2):
    """A magic circle that shines on dark stone, or (``swirl``) before the whirl of an open portal (fullbright)."""
    w, h, yy, xx = sheet(W, H, S)
    img = B.stone(rng, w, h, deep, 0.3)
    r, a = np.hypot(xx - w / 2, yy - h / 2) / (w / 2), np.arctan2(yy - h / 2, xx - w / 2) / (2 * np.pi)
    if swirl:
        wave = (a * 5 + 1.9 * r ** 0.6 + 0.35 * B.cloud(rng, w, h, 4, 1.0, 3)) % 1.0
        t = np.clip(1.15 - 1.05 * r + 0.24 * (np.abs(wave - 0.5) < 0.14) + 0.12 * (np.abs(wave - 0.5) < 0.27), 0, 1)
        dim = tuple(int(0.62 * c) for c in glow)
        img = C.ramp(np.round(t * 7) / 7, [(0.0, deep), (0.55, dim), (0.85, glow), (1.0, core)])
    return F.magic_circle(img, w / 2, h / 2, 0.80 * w / 2, glow, core), S


# ---- Pictures of people and plants ----

def _cel(img, S, points, colour, dark=-0.24, reach=3.0, pen=0.45):
    """A flat shape with a drawn shadow along its lower right and a pen line round it; ``points`` in units."""
    h, w = img.shape[:2]
    m = ORN.mask(w, h, lambda dr, ox, oy: dr.polygon([(x * S, y * S) for x, y in points], fill=255), wrap=False)
    img = B.tone(img, -0.62 * B.cut(B.blur(m, pen * S), 0.06) * (1.0 - m))
    lit = np.roll(m, (-round(0.8 * reach * S), -round(reach * S)), (0, 1))
    return B.tone(B.over(img, colour, m), dark * m * (1.0 - lit))


def _oval(cx, cy, rx, ry, n=28):
    return [(cx + rx * math.cos(2 * math.pi * k / n), cy + ry * math.sin(2 * math.pi * k / n)) for k in range(n)]


def _curve(*points):
    """An outline bent smoothly through its points."""
    return [tuple(p) for p in spline(points, 6, closed=True)]


def _vt_portrait(rng, W, H, *, wall, robe, hat, hair, beard=True, skin=(222, 180, 148), S=2):
    """A master of the academy, half length, in the hat of the house."""
    w, h, yy, xx = sheet(W, H, S)
    img = B.daub(rng, np.broadcast_to(C.rgb(wall), (h, w, 3)).astype(np.float32), 3, 0.10, 4)
    img = B.tone(img, 0.16 * B.cut(0.36 * W - np.hypot(xx / S - 0.44 * W, yy / S - 0.40 * H), 0.0))
    cx, k = W / 2, W / 96

    def at(points):
        return [(cx + x * k, y * k) for x, y in points]
    img = _cel(img, S, at(_curve((-13, 76), (13, 76), (32, 88), (40, 112), (42, 140), (-42, 140), (-40, 112),
                                 (-32, 88))), robe, reach=5.0)
    img = _cel(img, S, at([(-9, 74), (9, 74), (13, 140), (-13, 140)]), tuple(int(0.72 * c) for c in robe))
    if not beard:
        img = _cel(img, S, at(_curve((-19, 48), (19, 48), (22, 78), (16, 94), (9, 84), (-9, 84), (-16, 94),
                                     (-22, 78))), hair)
    img = _cel(img, S, at(_curve((-14, 46), (14, 46), (15, 60), (10, 73), (0, 80), (-10, 73), (-15, 60))), skin)
    if beard:
        img = _cel(img, S, at(_curve((-16, 54), (-11, 66), (-4, 64), (4, 64), (11, 66), (16, 54), (18, 74), (12, 94),
                                     (3, 112), (-3, 108), (-13, 92), (-18, 74))), hair, reach=4.0)
    for s in (-1, 1):
        eye = [(s * 6 - 2.6, 56.6), (s * 6, 55.4), (s * 6 + 2.6, 56.6), (s * 6, 58.4)]
        img = _cel(img, S, at(eye), (52, 44, 70), pen=0.2)
        img = _cel(img, S, at([(s * 3.0, 53.4), (s * 10, 51.0), (s * 10.4, 53.0), (s * 3.2, 54.6)]), hair, pen=0.2)
    nose = [(-1.6, 57), (0.6, 56), (2.6, 64.4), (-1.0, 65.0)]
    img = _cel(img, S, at(nose), tuple(int(0.92 * c) for c in skin), dark=-0.10, reach=1.0, pen=0.15)
    if not beard:
        img = _cel(img, S, at([(-4.0, 69.4), (0, 68.6), (4.0, 69.4), (0, 71.0)]), (166, 92, 88), pen=0.15)
    img = _cel(img, S, at(_curve((-13, 46), (-9, 30), (-2, 14), (10, 8), (6, 20), (11, 34), (14, 46))), hat, reach=4.0)
    img = _cel(img, S, at([(-14, 40), (13.4, 40), (14.4, 46), (-14.6, 46)]), VT_GOLD)
    img = _cel(img, S, at(_curve((-32, 49), (-14, 44), (14, 44), (32, 47), (16, 51), (-16, 52))), hat)
    img = _cel(img, S, at(HANG.star_points(0, 104 if beard else 100, 6, 2.4, 5)), VT_GOLD, pen=0.25)
    return _framed(rng, img, S, W, H), S


def _vt_herbal(rng, W, H, *, paper=(224, 208, 170), leaf=(104, 130, 92), flower=(126, 96, 164), S=2):
    """A leaf of the great herbal: a pressed plant with its roots, a few lines of writing."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    img = B.daub(rng, np.broadcast_to(C.rgb(paper), (h, w, 3)).astype(np.float32), 4, 0.05, 4)
    script = (np.abs(y % 5.0 - 2.5) < 0.42) * ((x * 0.31 + np.floor(y / 5.0) * 2.7) % 1.0 < 0.78)
    script = script * (y > 0.80 * H) * (y < 0.925 * H) * (np.abs(x - W / 2) < 0.32 * W)
    img = B.over(img, (104, 78, 66), 0.75 * script)

    def stem(t):
        return W / 2 + 4.0 * math.sin(3.0 * t), H * (0.70 - 0.46 * t)
    for s, long in ((-1, 9), (1, 8), (-0.35, 11), (0.4, 10)):                   # roots
        root = [(W / 2 - 1, 0.69 * H), (W / 2 + 1, 0.69 * H), (W / 2 + s * 10, 0.69 * H + long)]
        img = _cel(img, S, root, (150, 116, 84), pen=0.2)
    line = [stem(i / 12) for i in range(13)]
    img = _cel(img, S, [(px - 0.9, py) for px, py in line] + [(px + 0.9, py) for px, py in reversed(line)],
               tuple(int(0.8 * c) for c in leaf), pen=0.25)
    for i in range(6):
        px, py = stem(0.08 + 0.14 * i)
        size = 19.0 - 2.1 * i
        for s in (-1, 1):
            tip = (px + s * size, py - 0.52 * size)
            nx, ny = 0.20 * size * 0.46, 0.20 * size * 0.9 * s
            mid = ((px + tip[0]) / 2, (py + tip[1]) / 2)
            shape = _curve((px, py), (mid[0] - nx * s, mid[1] - ny * s), tip, (mid[0] + nx * s, mid[1] + ny * s))
            img = _cel(img, S, shape, leaf, reach=1.5, pen=0.3)
    px, py = stem(1.0)
    img = _cel(img, S, HANG.star_points(px, py - 5, 12.0, 5.4, 7), flower, reach=2.0, pen=0.35)
    img = _cel(img, S, _oval(px, py - 5, 3.2, 3.2), VT_GOLD, pen=0.25)
    return _framed(rng, img, S, W, H, wide=5.0), S


TEXTURES = [
    # ---- Stone, plaster and cloth of the walls ----
    T("vt_marble", 128, 128, "wall", F.marble, base=(196, 192, 184), vein=(140, 136, 140), value=0.62),
    T("vt_marb_iv", 256, 256, "wall", F.marble, base=IVORY_M[0], vein=IVORY_M[1], value=0.63),
    T("vt_marb_bl", 256, 256, "wall", F.marble, base=(136, 142, 170), vein=(96, 102, 140), value=0.61),
    T("vt_ashlar", 256, 256, "wall", ORN.masonry, palette=[(166, 170, 190), (154, 158, 180), (176, 178, 196)],
      rows=[64, 64, 64, 64], widths=[64, 96, 128], mortar=(112, 116, 140), streaks=0.08, value=0.6),
    T("vt_ivstone", 256, 256, "wall", ORN.masonry, palette=[(208, 198, 182), (198, 188, 174), (216, 206, 192)],
      rows=[48, 48, 64, 48, 48], widths=[64, 96, 128], mortar=(150, 138, 124), streaks=0.06, value=0.62),
    T("vt_brick", 128, 128, "wall", P.bond, palette=VT_BRICK, mortar=(84, 86, 108), header=(152, 148, 170),
      pattern="flemish", brick=(32, 16), value=0.54, contrast=0.062),
    T("vt_rubble", 256, 256, "wall", P.rubble, palette=[(136, 130, 146), (124, 120, 138), (148, 142, 154)],
      mortar=(84, 80, 98), cells=7, value=0.5),
    T("vt_plaster", 128, 128, "wall", F.plaster, surface="plaster", base=(170, 176, 196), stain=(120, 124, 150),
      value=0.62),
    T("vt_ivory", 256, 256, "wall", F.plaster, surface="plaster", base=VT_IVORY, stain=(170, 148, 124), value=0.62),
    T("vt_damask", 128, 128, "wall", P.damask, surface="plaster", base=(60, 70, 124), figure=(92, 102, 156), value=0.5,
      contrast=0.045),
    T("vt_dam_vio", 128, 128, "wall", P.damask, surface="plaster", base=(108, 88, 142), figure=(148, 128, 174),
      value=0.54),
    T("vt_dam_sky", 128, 128, "wall", P.damask, surface="plaster", base=(134, 148, 186), figure=(182, 190, 212),
      value=0.6),
    T("vt_sigil", 128, 128, "wall", ORN.panel, motif="sigil", base=(120, 124, 160), gild=(190, 196, 224), value=0.58,
      contrast=0.055),
    # ---- Woodwork ----
    T("vt_panel", 128, 128, "wall", F.panelling, surface="wood", stops=VT_WOOD, value=0.45),
    T("vt_linen", 128, 128, "wall", ORN.panel, surface="wood", motif="linenfold", timber=VT_WALNUT, value=0.44,
      contrast=0.06),
    T("vt_batten", 128, 128, "wall", P.batten, surface="wood", stops=VT_WALNUT, value=0.42),
    T("vt_wains", 128, 64, "band", _vt_wainscot, surface="wood", stops=VT_WALNUT),
    T("vt_wains_md", 128, 96, "band", _vt_wainscot, surface="wood", stops=VT_WALNUT, wide=64, value=0.42),
    T("vt_wains_hi", 128, 128, "band", _vt_wainscot, surface="wood", stops=VT_WALNUT, tiers=((0.0, 0.66), (0.66, 1.0))),
    # ---- Bands and strips ----
    T("vt_base", 128, 64, "band", ORN.base_course, base=(108, 104, 122), dirt=0.12, inlay=(200, 160, 84), value=0.46),
    T("vt_base_iv", 128, 64, "band", ORN.base_course, base=(184, 172, 156), dirt=0.12, inlay=(128, 60, 74), value=0.55),
    T("vt_base_nt", 128, 64, "band", ORN.base_course, base=(108, 114, 150), dirt=0.1, inlay=(206, 212, 236),
      value=0.53),
    T("vt_marbpan", 128, 192, "band", _vt_inlay, marbles=[IVORY_M, NIGHT_M, GREY_M, NIGHT_M], design="panels",
      rail=True, value=0.6),
    T("vt_dado_gl", 128, 96, "band", _vt_dado, foot=(96, 102, 136), value=0.52,
      tiles=partial(P.wall_tiles, colours=[(74, 96, 158), (158, 168, 196)], joint=(52, 60, 92))),
    T("vt_dado_hb", 128, 96, "band", _vt_dado, foot=(150, 146, 128), value=0.54,
      tiles=partial(P.wall_tiles, colours=[(110, 138, 124), (132, 156, 138)], joint=(66, 84, 82), pattern="scale")),
    T("vt_frieze", 128, 64, "band", ORN.frieze, base=(120, 112, 140), motif="meander", ground=(38, 46, 92),
      gild=(216, 176, 92), value=0.56),
    T("vt_moons", 256, 64, "band", _vt_moons, base=(186, 178, 172)),
    T("vt_fr_quat", 128, 64, "band", ORN.frieze, base=(200, 192, 180), motif="quatrefoil", pitch=64, ground=VT_NIGHT,
      gild=VT_GOLD, value=0.6),
    T("vt_fr_arch", 128, 64, "band", ORN.frieze, base=(208, 194, 168), motif="arches", ground=(128, 70, 84), value=0.6),
    T("vt_fr_knot", 128, 64, "band", ORN.frieze, base=(150, 146, 168), motif="knot", pitch=64, ground=(70, 54, 112),
      gild=VT_GOLD, value=0.54),
    T("vt_darts", 128, 32, "band", P.strip, base=(96, 82, 132), motif="chevron", gild=VT_GOLD, value=0.56),
    T("vt_egg", 128, 32, "band", P.strip, base=(204, 194, 174), motif="egg", value=0.62),
    T("vt_leaf", 128, 32, "band", P.strip, base=(172, 172, 150), motif="leaf", value=0.58),
    T("vt_bead", 128, 32, "band", P.strip, surface="wood", base=(104, 72, 54), motif="bead", gild=VT_GOLD, value=0.48),
    # ---- Shelves ----
    T("vt_books", 128, 128, "prop", F.book_spines, surface="wood"),
    T("vt_folios", 128, 128, "prop", _vt_volumes, surface="wood", stops=VT_WALNUT,
      colours=[(134, 88, 58), (112, 66, 50), (156, 116, 74), (96, 70, 60), (132, 48, 52)]),
    T("vt_annals", 128, 128, "prop", _vt_volumes, surface="wood", stops=VT_WALNUT, series=(5, 10), wide=(4.0, 6.5),
      colours=[(58, 70, 130), (96, 76, 138), (70, 100, 142), (190, 178, 150), (48, 54, 96)]),
    T("vt_scrolls", 128, 128, "prop", _vt_scrolls, surface="wood", stops=VT_WALNUT),
    T("vt_shelf", 128, 96, "prop", X.shelf, surface="wood", stops=VT_WALNUT, rows=2,
      colours=((92, 118, 176), (124, 92, 160), (196, 162, 92), (112, 156, 148), (188, 186, 196))),
    # ---- Floors ----
    T("vt_checker", 128, 128, "floor", F.checker, a=(176, 168, 156), b=(118, 112, 120), value=0.56),
    T("vt_check_nt", 256, 256, "floor", F.checker, a=(170, 176, 196), b=(104, 114, 152), grout=(74, 80, 110),
      value=0.56),
    T("vt_cabochon", 128, 128, "floor", _vt_inlay, marbles=[IVORY_M, WINE_M], design="cabochon", value=0.6),
    T("vt_opus", 256, 256, "floor", _vt_inlay, marbles=[IVORY_M, NIGHT_M, GREY_M, WINE_M], design="opus", value=0.58),
    T("vt_hex", 128, 128, "floor", ORN.hexes, palette=[(176, 170, 164), (150, 148, 160), (164, 156, 158)],
      joint=(108, 104, 112), stud=(190, 152, 82), value=0.56),
    T("vt_hex_iv", 256, 256, "floor", ORN.hexes, palette=[(206, 197, 184), (188, 178, 170), (176, 166, 168)],
      joint=(126, 114, 108), stud=(200, 156, 78), value=0.6),
    T("vt_starmos", 128, 128, "floor", P.mosaic, design="stars", value=0.52, contrast=0.058,
      colours=[(158, 164, 190), (50, 58, 104), (92, 100, 160), (214, 180, 108)], joint=(88, 90, 118)),
    T("vt_slate", 256, 256, "floor", ORN.tiles, a=(122, 126, 154), b=(160, 164, 192), motif="cross",
      grout=(80, 84, 110), worn=0.4, value=0.57),
    T("vt_flag", 256, 256, "floor", F.flagstones, palette=[(136, 138, 156), (122, 124, 146), (148, 148, 162)], cells=5,
      grout=(82, 82, 102), value=0.52),
    T("vt_quarry", 128, 128, "floor", P.bond, palette=[(158, 156, 132), (144, 146, 124), (170, 162, 138)],
      mortar=(104, 102, 90), pattern="basket", value=0.54),
    T("vt_parquet", 128, 128, "floor", F.planks, surface="wood", stops=VT_WOOD, plank=16, nails=False, value=0.48),
    T("vt_herring", 128, 128, "floor", ORN.herringbone, surface="wood", palette=[(142, 90, 58), (124, 76, 50),
      (156, 104, 68)], joint=(80, 52, 38), value=0.48, contrast=0.06),
    T("vt_boards", 256, 256, "floor", F.planks, surface="wood", stops=VT_WALNUT, plank=32, value=0.46),
    T("vt_basket", 128, 128, "floor", P.parquet, surface="wood", stops=VT_WALNUT, value=0.46),
    T("vt_chevron", 128, 128, "floor", P.parquet, surface="wood", stops=VT_WALNUT, pattern="chevron", value=0.47,
      contrast=0.055),
    T("vt_starwood", 256, 256, "floor", P.parquet, surface="wood", stops=VT_WALNUT, pattern="star", cell=64,
      inlay=(178, 142, 98), value=0.47),
    T("vt_carpet", 128, 128, "floor", F.canvas, surface="carpet", base=(128, 52, 64), rope=None, value=0.48),
    T("vt_carp_nt", 128, 128, "floor", F.canvas, surface="carpet", base=(66, 72, 126), rope=None, value=0.48),
    T("vt_carp_lat", 128, 128, "floor", P.carpet, surface="carpet", field=(126, 52, 66), figure=(204, 164, 104),
      second=(78, 62, 116), value=0.48, contrast=0.055),
    T("vt_carp_med", 128, 128, "floor", P.carpet, surface="carpet", field=(56, 66, 124), figure=(204, 176, 118),
      second=(112, 90, 154), design="medallion", value=0.48, contrast=0.055),
    T("vt_carp_str", 128, 128, "floor", P.carpet, surface="carpet", field=(94, 74, 128), figure=(196, 166, 112),
      second=(62, 70, 126), design="stripe", value=0.48, contrast=0.055),
    # ---- Ceilings ----
    T("vt_stars", 128, 128, "trim", ORN.star_ceiling, surface="plaster"),
    T("vt_heaven", 256, 256, "trim", _vt_heaven, surface="plaster"),
    T("vt_vault", 128, 128, "trim", P.vault, web=(204, 196, 184), rib=(176, 164, 150), boss=VT_GOLD, value=0.58),
    T("vt_starvault", 128, 128, "trim", P.vault, web=(58, 64, 128), rib=(168, 166, 184), boss=VT_GOLD,
      star=(232, 208, 140), value=0.5),
    T("vt_coffer", 128, 128, "trim", ORN.coffers, surface="wood", timber=VT_WALNUT, field=(44, 54, 104),
      boss=(214, 174, 92), value=0.42),
    T("vt_cof_marb", 128, 128, "trim", ORN.coffers, base=(196, 190, 182), field=(66, 76, 132), boss=VT_GOLD,
      value=0.56),
    T("vt_cof_vio", 128, 128, "trim", ORN.coffers, surface="wood", timber=VT_WALNUT, field=VT_VIOLET, boss=VT_GOLD,
      value=0.42),
    T("vt_joists", 128, 128, "trim", P.beams, surface="wood", stops=VT_WALNUT, value=0.4),
    T("vt_joist_iv", 128, 128, "trim", P.beams, surface="wood", stops=VT_WALNUT, between=(206, 192, 164), value=0.5),
    # ---- Trim ----
    T("vt_brass", 64, 64, "trim", F.trim, metal=True, surface="metal", base=(176, 142, 74), dentil=False, value=0.62),
    T("vt_column", 64, 128, "trim", ORN.fluted, base=(202, 198, 194), flutes=4, gild=(204, 164, 84), value=0.64),
    T("vt_col_nt", 64, 128, "trim", ORN.fluted, base=(112, 118, 160), flutes=4, gild=(202, 206, 226), value=0.58),
    T("vt_col_wd", 64, 128, "trim", ORN.fluted, surface="wood", base=(110, 76, 56), flutes=4, gild=VT_GOLD, value=0.46),
    T("vt_beam", 64, 128, "prop", F.beam, surface="wood", stops=VT_WALNUT),     # one timber: its edges are no joints
    T("vt_cover_hi", 64, 128, "cover", ORN.cover_block, surface="wood", high=96, timber=VT_WOOD, edge=(222, 184, 104),
      value=0.44),
    T("vt_cover_lo", 64, 64, "cover", ORN.cover_block, surface="wood", high=40, timber=VT_WOOD, edge=(222, 184, 104),
      value=0.44),
    # ---- What glows ----
    T("vt_rune", 128, 32, "accent", F.runes, stone=(40, 44, 62), glow=(90, 150, 255), core=(214, 236, 255)),
    T("vt_rune_vio", 128, 32, "accent", F.runes, stone=(50, 42, 66), glow=(150, 96, 240), core=(236, 218, 255)),
    T("vt_ward", 128, 128, "accent", _vt_ward, deep=(38, 46, 84), glow=(96, 156, 255), core=(222, 238, 255)),
    T("vt_portal", 128, 128, "accent", _vt_ward, deep=(44, 22, 84), glow=(168, 100, 255), core=(244, 226, 255),
      swirl=True),
    T("vt_crystal", 64, 64, "accent", HANG.crystal, surface="glass", deep=(36, 60, 160), glow=(96, 150, 255),
      core=(220, 236, 255)),
    T("vt_window", 64, 128, "accent", F.night_window, surface="glass"),
    T("vt_rose", 128, 128, "accent", X.rose_window, surface="glass", stone=(196, 188, 178),
      palette=[(70, 96, 190), (120, 86, 176), (222, 178, 92), (98, 146, 214), (178, 84, 128)]),
    # ---- Pictures ----
    T("vt_medal", 256, 256, "prop", HANG.medallion, ground=(150, 146, 156), ring=(196, 190, 186), inlay=(62, 72, 122),
      accent=(208, 168, 88), emblem="star", rays=24),
    T("vt_orrery", 256, 256, "prop", _vt_orrery, surface="plaster"),
    T("vt_tapestry", 128, 256, "prop", HANG.tapestry, surface="carpet", field=(40, 50, 104), border=(92, 38, 62),
      figure=(224, 190, 112), second=(104, 128, 176), emblem="star"),
    T("vt_starchart", 192, 128, "prop", _vt_starchart, surface="wood"),
    T("vt_chart", 192, 128, "prop", X.chart, surface="wood", paper=(224, 208, 170), ink=(84, 66, 84),
      sea=(128, 148, 186), frame=(98, 68, 50)),
    T("vt_night", 256, 128, "prop", X.landscape, surface="wood", view="night"),
    T("vt_peaks", 192, 96, "prop", X.landscape, surface="wood", view="night", subject="peaks"),
    T("vt_sails", 192, 96, "prop", X.landscape, surface="wood", view="night", subject="ship"),
    T("vt_master", 96, 128, "prop", _vt_portrait, surface="wood", wall=(92, 82, 132), robe=(58, 70, 130),
      hat=(50, 60, 116), hair=(222, 220, 224)),
    T("vt_mistress", 96, 128, "prop", _vt_portrait, surface="wood", wall=(72, 94, 122), robe=(118, 62, 92),
      hat=(104, 54, 84), hair=(74, 52, 58), beard=False),
    T("vt_herbal", 96, 128, "prop", _vt_herbal, surface="wood"),
    T("vt_founder", 64, 128, "prop", HANG.relief, base=(196, 188, 176), figure="robed", gild=VT_GOLD),
    T("vt_shield", 96, 128, "prop", _vt_arms, surface="wood", wall=(96, 80, 134), field=(48, 60, 122),
      second=(204, 198, 190), charge=(232, 196, 112), emblem="star", division="pale"),
    T("vt_clock", 128, 128, "prop", X.dial, face=(226, 216, 194), ink=(62, 54, 92), hand=(64, 70, 124)),
    T("vt_astrolabe", 128, 128, "prop", X.dial, surface="metal", face=(50, 60, 116), ink=(226, 198, 130),
      hand=(236, 206, 130), kind="astrolabe"),
    T("vt_gears", 128, 128, "prop", X.gears, surface="metal", metal=(200, 154, 78), ground=(58, 58, 92)),
    T("vt_rug_wine", 128, 256, "prop", X.rug, surface="carpet", field=(126, 50, 64), border=(48, 54, 100),
      figure=(222, 196, 140), second=(104, 84, 146)),
    T("vt_rug_blue", 128, 256, "prop", X.rug, surface="carpet", field=(58, 70, 130), border=(92, 66, 116),
      figure=(222, 200, 150), second=(150, 172, 204)),
]
