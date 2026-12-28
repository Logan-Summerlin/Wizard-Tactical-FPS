"""Repeating patterns of the texture sets beyond plain masonry and boards (surfaces.py, ornament.py): brick bonds,
rubble, tesserae, damask, timber framing, inlaid floors, carpets, vaults, logs, thatch, carved strips. Painters as in
surfaces.py."""


import numpy as np

from . import brushwork as B, common as C, noise as N, ornament as ORN
from .paint import calm, per_id, sheet


def _blend(img, colours, m):
    """Each pixel of ``img`` replaced by its own colour (h, w, 3) where ``m``."""
    return C.lerp(img, colours, np.asarray(m, np.float32)[..., None])


# ---- Walls ----

def bond(rng, W, H, *, palette, mortar, header=None, pattern="english", brick=(32, 16), value=0.5, contrast=0.07, S=2):
    """Brickwork. pattern: "english" (courses of long and of short sides), "flemish" (both in turn), "diaper" (long
    bricks with a lozenge net in ``header``), "basket" (pairs that change direction)."""
    w, h, yy, xx = sheet(W, H, S)
    long, high = brick
    x, y = xx / S, yy / S
    row = np.floor(y / high).astype(int)
    v = y - row * high
    if pattern == "basket":
        cell = np.floor(x / long).astype(int) + np.floor(y / long).astype(int)
        lx, ly = x % long, y % long
        flat_ = cell % 2 == 0
        u, v = np.where(flat_, lx, ly), np.where(flat_, ly % high, lx % high)
        part = np.floor(np.where(flat_, ly, lx) / high).astype(int)
        size = np.full_like(u, long)
        ids = (np.floor(x / long).astype(int) * 31 + np.floor(y / long).astype(int) * 7) * 4 + part
        short = np.zeros_like(flat_)
    else:
        half = long / 2
        if pattern == "english":
            short = row % 2 == 1
            shift, size = np.where(short, half / 2, 0.0), np.where(short, half, float(long))
            k = np.floor((x + shift) / size)
            u = (x + shift) - k * size
        elif pattern == "flemish":
            pair = 1.5 * long
            shifted = x + (row % 2) * 0.75 * long
            k0 = np.floor(shifted / pair)
            u0 = shifted - k0 * pair
            short = u0 >= long
            u, size, k = np.where(short, u0 - long, u0), np.where(short, half, float(long)), 2 * k0 + short
        else:
            shifted = x + (row % 2) * half
            k = np.floor(shifted / long)
            u, size, short = shifted - k * long, np.full_like(x, long), np.zeros_like(x, bool)
        ids = np.floor(((k * 37) % 1009) + (row * 101)).astype(int)
        ids = np.where(x + size - u > W, np.floor((row * 101) + 0 * k).astype(int), ids) if pattern != "diaper" else ids
    _, ids = np.unique(ids, return_inverse=True)
    ids = ids.reshape(h, w)
    d = np.minimum(np.minimum(u, size - u), np.minimum(v, high - v))
    img = B.laid(rng, ids, d, S, palette, mortar, joint=0.75, edge=(1.0, 1.5), rough=0.45, cells=6, vary=0.09)
    if header is not None:
        if pattern == "diaper":
            net = np.abs(((np.floor((x + (row % 2) * long / 2) / long) * 2 + (row % 2)) % 8) - 4) - np.abs(row % 8 - 4)
            chosen = net == 0
        else:
            chosen = short
        tint = np.broadcast_to(C.rgb(header), img.shape) * (img.mean(axis=2) / max(float(img.mean()), 1e-6))[..., None]
        img = _blend(img, tint.astype(np.float32), 0.8 * chosen * B.cut(d, 0.75))
    return calm(B.crack(rng, img, S, max(1, W * H // 9000), 10), value, contrast), S


def rubble(rng, W, H, *, palette, mortar, cells=5, flatness=1.7, moss=None, value=0.48, contrast=0.07, S=2):
    """Fieldstones as they came, flat side down, small ones in the gaps between the large."""
    w, h = W * S, H * S
    f1, f2, ids = N.worley(rng, h, w, max(2, round(cells * h / w * flatness)), cells, 0.95)
    s1, s2, small = N.worley(rng, h, w, max(3, round(cells * 2.2 * h / w * flatness)), round(cells * 2.2), 0.9)
    d, chip = (f2 - f1) * 0.5 / S, (s2 - s1) * 0.5 / S
    gap = d < 2.4
    dist = np.where(gap, np.minimum(chip, 2.4 - d), d - 2.4)
    ids = np.where(gap, int(ids.max()) + 1 + small, ids)
    img = B.laid(rng, ids, dist, S, palette, mortar, joint=0.7, edge=(1.4, 2.4), rough=0.7, vary=0.10)
    if moss:
        img = B.growth(rng, img, S, moss, np.exp(-np.clip(dist, 0, None) / 2.5), 0.5)
    return calm(img, value, contrast), S


def wall_tiles(rng, W, H, *, colours, joint, tile=16, pattern="lozenge", value=0.5, contrast=0.075, S=2):
    """Small glazed tiles, each with a drawn gleam. pattern: "lozenge" (laid on the point, in two colours), "scale"
    (fish scales in rows), "check"."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    if pattern == "scale":
        r = tile / 2
        d = np.full((h, w), -1.0, np.float32)
        ids = np.zeros((h, w), np.int32)
        rows, cols = round(H / r), round(W / tile)
        for k in range(rows, -2, -1):                            # each row lies over the one below it
            shift = r * (k % 2)
            c = np.floor((x - shift) / tile).astype(int)
            away = np.hypot((x - shift) - (c + 0.5) * tile, y - k * r)
            on = (away < r * 1.02) & (y >= k * r)
            d = np.where(on, r * 1.02 - away, d)
            ids = np.where(on, (c % cols) + cols * (k % rows), ids)
        tone_ = ids // cols % len(colours)
        d = np.maximum(d, 0.0)
        u = 0.5 + 0.5 * np.cos(ids * 2.4)
    else:
        a, b = ((x + y) / tile, (x - y) / tile) if pattern == "lozenge" else (x / tile, y / tile)
        ka, kb = np.floor(a), np.floor(b)
        ids = ((ka * 57 + kb * 113) % 997).astype(int)
        if pattern == "lozenge":                                 # ids that wrap with the texture
            cx = ((ka + kb + 1) * tile / 2) % W
            cy = ((ka - kb) * tile / 2) % H
            _, ids = np.unique(np.round(cx * 4) * 4096 + np.round(cy * 4), return_inverse=True)
            ids = ids.reshape(h, w)
        d = np.minimum(np.minimum(a - ka, 1 - a + ka), np.minimum(b - kb, 1 - b + kb)) * tile \
            * (0.7071 if pattern == "lozenge" else 1.0)
        tone_ = (ka + (0 if pattern == "lozenge" else kb)).astype(int) % len(colours)
        u = 0.5 + 0.5 * np.cos(ids * 1.7)
    img = np.stack([C.rgb(c) for c in colours])[tone_] * (1.0 + per_id(rng, ids, -0.07, 0.07))[..., None]
    face, _ = B.facing(d)
    img = B.daub(rng, img, 9, 0.035, 3)
    img = B.tone(img, B.cut(1.9 - d, 0.0) * (0.17 * B.cut(face, 0.3) - 0.15 * B.cut(-face, 0.25)))
    img = B.tone(img, 0.12 * B.cut(0.7 - np.abs(d - 3.2), 0.0) * B.cut(face, 0.75) * (u > 0.45))
    return calm(B.over(img, joint, B.cut(0.55 - d, 0.0)), value, contrast), S


def _palmette(x, y):
    """A field > 0 inside a leaf fan on a stem, in a box of 2 x 2 (y down)."""
    r, a = np.hypot(x, y - 0.35), np.arctan2(x, 0.35 - y)
    fan = 0.30 + 0.48 * np.abs(np.cos(a * 2.5)) ** 0.7 * np.clip(1.25 - 0.35 * np.abs(a), 0, 1.1) - r
    fan = np.where(np.abs(a) < 1.9, fan, -1.0)
    curl = 0.075 - np.abs(np.hypot(np.abs(x) - 0.34, y - 0.62) - 0.20)
    curl = np.where((y > 0.55) | (np.abs(x) > 0.36), curl, -1.0)
    drop = 0.12 - np.hypot(x * 1.5, (y - 0.33) * 0.8)
    return np.maximum(np.maximum(fan - 0.30 * (r < 0.24), curl), drop)


def damask(rng, W, H, *, base, figure, pitch=64, trellis=True, value=0.48, contrast=0.055, S=2):
    """Woven wall cloth: palmettes in an ogee net, one shade off the ground."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S / pitch, yy / S / pitch
    img = B.daub(rng, np.broadcast_to(C.rgb(base), (h, w, 3)).astype(np.float32), 4, 0.03, 3, 0.5)
    m = np.zeros((h, w), np.float32)
    for sx, sy in ((0.0, 0.0), (0.5, 0.5)):
        u, v = ((x + sx) % 1.0 - 0.5) * 2, ((y + sy) % 1.0 - 0.5) * 2
        m = np.maximum(m, B.cut(_palmette(u * 1.55, v * 1.35 + 0.12), 0.0))
        if trellis:
            edge = np.abs(np.abs(u) - 0.5 - 0.5 * np.cos(np.pi * v) * 0.98)
            m = np.maximum(m, B.cut(0.035 - edge, 0.0) * (np.abs(v) < 1.0))
    img = B.over(img, figure, 0.85 * m)
    thread = (yy / S) % 2.0 < 0.6
    return calm(B.tone(img, -0.03 * thread - 0.10 * m * (np.roll(m, round(0.8 * S), 0) < 0.5)), value, contrast), S


def half_timber(rng, W, H, *, plaster, stops, brace="cross", post=10, value=0.52, contrast=0.09, S=2):
    """A bay of timber framing: posts and rails round a plaster panel. brace: "cross", "knee", "herring", "none"."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    side = np.minimum(np.minimum(x, W - x), np.minimum(y, H - y))
    beam = post / 2 - side
    if brace == "cross":
        for s in (1, -1):
            beam = np.maximum(beam, 0.40 * post - np.abs((x - W / 2) * H / W * s - (y - H / 2)) * 0.7071)
    elif brace == "knee":
        away = np.abs(np.hypot(np.minimum(x, W - x), y - 0.10 * H) - 0.42 * min(W, H))
        beam = np.maximum(beam, np.where(y > 0.10 * H, 0.34 * post - away, -9.0))
        beam = np.maximum(beam, 0.38 * post - np.abs(x - W / 2))
    elif brace == "herring":
        beam = np.maximum(beam, 0.36 * post - np.abs((np.abs(x - W / 2) + y) % 32 - 16) * 0.7071)
        beam = np.maximum(beam, 0.38 * post - np.abs(x - W / 2))
    m = B.cut(beam, 0.0)
    panel = B.daub(rng, np.broadcast_to(C.rgb(plaster), (h, w, 3)).astype(np.float32), 4, 0.045, 4)
    panel = B.crack(rng, panel, S, 2, 12, 0.3)
    wood_ = B.wood(rng, w, h, stops, S)
    level = B.wood(rng, h, w, stops, S).transpose(1, 0, 2)
    flat_ = np.minimum(y, H - y) < post / 2
    img = _blend(panel, np.where(flat_[..., None], level, wood_), m)
    img = B.carve(img, m, S, depth=2.6, light=0.5, occlusion=0.5)
    peg = np.hypot(np.minimum(x, W - x) - post * 0.25, np.minimum(y, H - y) - post * 0.25) < 0.9
    return calm(B.tone(img, -0.45 * peg), value, contrast), S


def logs(rng, W, H, *, stops, chink=(176, 166, 148), row=16, frost=None, value=0.44, contrast=0.075, S=2):
    """A wall of round logs with chinking between them."""
    w, h, yy, xx = sheet(W, H, S)
    r = np.floor(yy / S / row).astype(int)
    v = (yy / S - r * row) / row
    img = C.ramp(per_id(rng, r, 0.35, 0.75), stops)
    img = B.grain(rng, img, S, True, spacing=2.8, amount=0.11, offset=per_id(rng, r, 0, 60),
                  knots=max(3, W * H // 3500))
    rough = 0.05 * (B.cloud(rng, w, h, 9, 1.0, 3) - 0.5)
    img = B.tone(img, 0.15 * B.cut(0.09 - np.abs(v + rough - 0.24), 0.0) - 0.11 * B.cut(v + rough, 0.62)
                 - 0.15 * B.cut(v + rough, 0.78))
    edge = np.minimum(v, 1 - v) * row
    gap = B.daub(rng, np.broadcast_to(C.rgb(chink), img.shape).astype(np.float32), 12, 0.07)
    img = _blend(img, gap, B.cut(1.5 + 9 * rough - edge, 0.0))
    img = B.tone(img, -0.42 * B.cut(0.4 - np.abs(edge - 1.5 - 9 * rough), 0.0))
    if frost:
        img = B.growth(rng, img, S, frost, np.exp(-np.abs(v - 0.12) * 7.0), 0.35, 9)
    return calm(img, value, contrast), S


def batten(rng, W, H, *, stops, paint=None, board=21, value=0.46, contrast=0.07, S=2):
    """Upright boards with a narrow batten over every joint, bare or painted. ``W`` is a multiple of ``board`` + 1 or
    the last board is a little wider."""
    w, h, yy, xx = sheet(W, H, S)
    n = max(2, round(W / board))
    u = (xx / w * n) % 1.0
    k = np.floor(xx / w * n).astype(int)
    img = C.ramp(per_id(rng, k, 0.4, 0.7), stops)
    if paint is not None:
        img = C.lerp(img, C.rgb(paint) * (1.0 + per_id(rng, k, -0.05, 0.05))[..., None], 0.88)
    img = B.grain(rng, img, S, False, spacing=3.0, amount=0.07 if paint is not None else 0.11,
                  offset=per_id(rng, k, 0, 60))
    strip = B.cut(3.0 - np.minimum(u, 1 - u) * W / n, 0.0)
    img = B.tone(img, 0.05 * strip)
    nails = strip * (np.abs(yy / S % 64 - 32) < 1.0) * (np.minimum(u, 1 - u) * W / n < 1.0)
    img = B.carve(img, 0.8 * strip, S, depth=1.8, light=0.5)
    return calm(B.tone(img, -0.5 * nails), value, contrast), S


# ---- Floors ----

def mosaic(rng, W, H, *, colours, joint, design="guilloche", tessera=4, value=0.5, contrast=0.075, S=2):
    """Tesserae: ``colours`` = (ground, line, figure, second figure). design: "guilloche" (interlaced rings), "waves",
    "stars", "scales"."""
    w, h, yy, xx = sheet(W, H, S)
    k = tessera
    cx, cy = (np.floor(xx / S / k) + 0.5) * k, (np.floor(yy / S / k) + 0.5) * k   # the colour of a stone: at its middle
    pick_ = _MOSAICS[design](cx, cy, W, H)
    ids = (cy // k).astype(int) * (W // k) + (cx // k).astype(int)
    img = np.stack([C.rgb(c) for c in colours])[np.clip(pick_, 0, len(colours) - 1)]
    img = img * (1.0 + per_id(rng, ids, -0.12, 0.12))[..., None]
    jag = 0.35 * (B.cloud(rng, w, h, W // k, 1.0, 2) - 0.5)
    d = np.minimum(np.minimum(xx / S % k, k - xx / S % k), np.minimum(yy / S % k, k - yy / S % k)) + jag
    img = B.tone(img, 0.10 * B.cut(1.0 - d, 0.0) * B.cut(B.facing(d)[0], 0.3))
    img = B.over(img, joint, 0.8 * B.cut(0.38 - d, 0.0))
    return calm(B.daub(rng, img, 5, 0.04, 3), value, contrast), S


def _mosaic_guilloche(x, y, _w, _h):
    r1 = np.hypot(x % 64 - 32, y % 64 - 32)
    r2 = np.hypot((x + 32) % 64 - 32, (y + 32) % 64 - 32)
    ring1, ring2 = np.abs(r1 - 25) < 4.5, np.abs(r2 - 25) < 4.5
    line = (np.abs(np.abs(r1 - 25) - 5.5) < 1.6) | ((np.abs(np.abs(r2 - 25) - 5.5) < 1.6) & ~ring1)
    return np.where(line, 1, np.where(ring1, 2, np.where(ring2, 3, np.where((r1 < 8) | (r2 < 8), 2, 0))))


def _mosaic_waves(x, y, _w, _h):
    k = np.floor((y + 7 * np.sin(2 * np.pi * x / 64)) / 16).astype(int)
    v = (y + 7 * np.sin(2 * np.pi * x / 64)) % 16
    return np.where(v < 3, 1, np.array([0, 2, 0, 3])[k % 4])


def _mosaic_stars(x, y, _w, _h):
    u, v = np.abs(x % 64 - 32), np.abs(y % 64 - 32)
    star = np.minimum(np.maximum(u, v), (u + v) * 0.7071)
    box = np.maximum(u, v)
    return np.where(np.abs(star - 21) < 2.4, 1,
                    np.where(star < 10, 3, np.where(star < 21, 2, np.where(box > 29, 1, 0))))


def _mosaic_scales(x, y, _w, _h):
    r = np.floor(y / 16)
    a = np.hypot((x + 16 * (r % 2)) % 32 - 16, y - r * 16)
    b = np.hypot((x + 16 * ((r + 1) % 2)) % 32 - 16, y - (r - 1) * 16)
    away = np.where(a < 16, a, b)
    return np.where(np.abs(away - 14.5) < 2.2, 1, np.where(away < 6, 3, np.where((away > 8) & (away < 11), 2, 0)))


_MOSAICS = {"guilloche": _mosaic_guilloche, "waves": _mosaic_waves, "stars": _mosaic_stars, "scales": _mosaic_scales}


def parquet(rng, W, H, *, stops, joint=(60, 40, 32), pattern="basket", cell=32, inlay=None, value=0.46, contrast=0.07,
            S=2):
    """Inlaid wood. pattern: "basket" (squares of strips that change direction), "chevron", "star" (a cut star in
    ``inlay`` on every square)."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    if pattern == "chevron":
        half = cell / 2
        k = np.floor(x / cell).astype(int)
        u = x - k * cell
        slope = np.where(k % 2 == 0, u, cell - u)
        across = (y + slope) % H
        strip = np.floor(across / half * 2).astype(int)
        d = np.minimum(np.minimum(u, cell - u),
                       np.minimum(across % (half / 2), half / 2 - across % (half / 2)) * 0.7071)
        ids, along = strip + 97 * k, None
    else:
        kx, ky = np.floor(x / cell).astype(int), np.floor(y / cell).astype(int)
        along = (kx + ky) % 2 == 0
        lx, ly = x - kx * cell, y - ky * cell
        strips = 4
        s = np.where(along, ly, lx) / (cell / strips)
        ids = np.floor(s).astype(int) + 7 * kx + 101 * ky
        d = np.minimum(np.minimum(lx, cell - lx), np.minimum(ly, cell - ly))
        d = np.minimum(d, np.minimum(s % 1.0, 1 - s % 1.0) * cell / strips)
    _, ids = np.unique(ids, return_inverse=True)
    ids = ids.reshape(h, w)
    img = C.ramp(per_id(rng, ids, 0.32, 0.78), stops)
    offset = per_id(rng, ids, 0, 60)
    if along is None:
        img = B.grain(rng, img, S, False, amount=0.09, offset=offset)
    else:
        img = np.where(along[..., None], B.grain(rng, img, S, True, amount=0.10, offset=offset),
                       B.grain(rng, img, S, False, amount=0.10, offset=offset))
    if inlay is not None:
        u, v = np.abs(x % (2 * cell) - cell), np.abs(y % (2 * cell) - cell)
        star = 0.62 * cell - (np.maximum(u, v) + 1.8 * np.minimum(u, v))
        img = B.over(img, inlay, 0.85 * B.cut(star, 0.0))
        d = np.where(star > -1.0, np.minimum(np.abs(star) * 0.5, np.minimum(np.minimum(u, v), np.abs(u - v)) * 0.8), d)
    face, _ = B.facing(d)
    img = B.tone(img, B.cut(1.1 - d, 0.0) * (0.11 * B.cut(face, 0.3) - 0.12 * B.cut(-face, 0.25)))
    return calm(B.over(img, joint, 0.85 * B.cut(0.36 - d, 0.0)), value, contrast), S


def carpet(rng, W, H, *, field, figure, second, design="lattice", value=0.46, contrast=0.07, S=2):
    """Woven carpet, wall to wall. design: "lattice" (lozenges with a flower), "medallion", "stripe"."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    img = np.broadcast_to(C.rgb(field), (h, w, 3)).astype(np.float32)
    img = B.daub(rng, img, 4, 0.03, 3)
    u, v = np.abs(x % 64 - 32), np.abs(y % 64 - 32)
    r, a = np.hypot(x % 64 - 32, y % 64 - 32), np.arctan2(y % 64 - 32, x % 64 - 32)
    flower = 7.0 + 3.4 * np.cos(a * 6) - r
    if design == "stripe":
        band = x % 64
        img = B.over(img, figure, 0.8 * (B.cut(3.0 - np.abs(band - 12), 0.0) + B.cut(3.0 - np.abs(band - 52), 0.0)))
        img = B.over(img, second, 0.8 * (B.cut(0.9 - np.abs(band - 17), 0.0) + B.cut(0.9 - np.abs(band - 47), 0.0)))
        flower = 5.0 + 2.6 * np.cos(np.arctan2(y % 32 - 16, band - 32) * 4) - np.hypot(band - 32, y % 32 - 16)
    elif design == "medallion":
        img = B.over(img, second, 0.75 * B.cut(26.0 + 2.2 * np.cos(a * 12) - r, 0.0))
        img = B.over(img, field, B.cut(20.0 - r, 0.0))
        img = B.over(img, figure, 0.8 * B.cut(1.1 - np.abs(r - 22.0), 0.0))
        corner = 9.0 - np.hypot(32 - u, 32 - v)
        img = B.over(img, figure, 0.8 * B.cut(corner, 0.0))
    else:
        img = B.over(img, figure, 0.8 * B.cut(1.5 - np.abs(u + v - 32), 0.0))
        img = B.over(img, second, 0.7 * B.cut(0.7 - np.abs(np.abs(u + v - 32) - 4.0), 0.0))
        small = np.hypot(32 - u, 32 - v)
        img = B.over(img, second, 0.8 * B.cut(5.0 - small, 0.0))
    img = B.over(img, figure, 0.9 * B.cut(flower, 0.0))
    img = B.over(img, second, 0.9 * B.cut(2.6 - r, 0.0))
    knot = ((x % 1.5 < 0.45) | (y % 1.5 < 0.45))
    return calm(B.tone(img, -0.06 * knot), value, contrast), S


# ---- Ceilings and roofs ----

def vault(rng, W, H, *, web, rib, boss=None, star=None, value=0.5, contrast=0.1, S=2):
    """One bay of a ribbed vault from below: two crossing ribs and the wall ribs, courses of the web between them, a
    boss where they meet; star: painted stars on the web."""
    w, h, yy, xx = sheet(W, H, S)
    u, v = np.abs(xx / w - 0.5) * 2, np.abs(yy / h - 0.5) * 2
    rise = np.maximum(u, v)                                     # the web climbs to the middle
    img = np.broadcast_to(C.rgb(web), (h, w, 3)).astype(np.float32)
    img = B.tone(B.daub(rng, img, 6, 0.045, 3), -0.10 * B.steps(rise, 5))
    if star is None:
        course = (rise * W / 2 / 9.0) % 1.0
        img = B.tone(img, -0.14 * B.cut(0.055 - np.abs(course - 0.5), 0.0))
    else:
        sx, sy = xx / S % 21.34 - 10.67, yy / S % 21.34 - 10.67
        ray = np.minimum(np.abs(sx) + 4.0 * np.abs(sy), 4.0 * np.abs(sx) + np.abs(sy))
        img = B.over(img, star, B.cut(4.2 - ray, 0.0))
    away = np.minimum(np.abs(u - v) * 0.7071, 1.0 - rise) * W / 2
    height = 0.5 * B.cut(4.6 - away, 0.0) + 0.4 * B.cut(2.4 - away, 0.0)
    r = np.hypot(xx - w / 2, yy - h / 2) / S
    if boss is not None:
        knob = B.cut(9.0 + 1.2 * np.cos(np.arctan2(yy - h / 2, xx - w / 2) * 8) - r, 0.0)
        height = np.maximum(height, knob)
    img = _blend(img, B.stone(rng, w, h, rib), B.cut(4.6 - away, 0.0))
    if boss is not None:
        img = ORN.gilded(rng, img, boss, knob)
        height = np.maximum(height - 0.35 * B.cut(0.8 - np.abs(r - 5.4), 0.0) * knob, 0.0)
    return calm(B.carve(img, height.astype(np.float32), S, depth=4.0, light=0.5, occlusion=0.5), value, contrast), S


def beams(rng, W, H, *, stops, between=None, pitch=32, wide=11, value=0.4, contrast=0.1, S=2):
    """A beamed ceiling: joists every ``pitch`` units with boards or painted plaster (``between``) above them."""
    w, h, yy, xx = sheet(W, H, S)
    u = np.abs((xx / S) % pitch - pitch / 2)
    joist = B.cut(wide / 2 - u, 0.0)
    if between is None:
        back = planks_across(rng, W, H, stops, S)
    else:
        back = B.daub(rng, np.broadcast_to(C.rgb(between), (h, w, 3)).astype(np.float32), 5, 0.05, 4)
    img = _blend(B.tone(back, -0.16), B.wood(rng, w, h, stops, S), joist)
    img = B.carve(img, joist, S, depth=6.0, light=0.45, occlusion=0.75)
    edge = B.cut(0.7 - np.abs(u - wide / 2 + 2.0), 0.0) * joist
    return calm(B.tone(img, -0.16 * edge), value, contrast), S


def planks_across(rng, W, H, stops, S):
    """Boards without nails, uncalmed: a ground for other painters."""
    return B.planks(rng, W, H, stops=stops, plank=16, nails=False, S=S, quiet=False)[0]


def thatch(rng, W, H, *, stops, row=32, value=0.5, contrast=0.08, S=2):
    """Straw in thick overlapping courses, its ends cut in a ragged line."""
    w, h, yy, xx = sheet(W, H, S)
    rag = 5.0 * (B.cloud(rng, w, h, 26, 1.0, 2) - 0.5) + 3.0 * (B.cloud(rng, w, h, 7, 1.0, 2) - 0.5)
    y = yy / S + rag
    v = (y % row) / row
    img = C.ramp(np.clip(0.35 + 0.35 * v + 0.10 * B.steps(B.cloud(rng, w, h, 8, 0.25, 3), 3), 0, 1), stops)
    straw = N.fbm(rng, h, w, 3, 2, aspect=70.0)
    img = B.tone(img, 0.15 * B.cut(straw, 0.62) - 0.20 * B.cut(-straw, -0.36))
    img = B.tone(img, -0.40 * B.cut(0.10 - v, 0.0) - 0.16 * B.cut(0.20 - v, 0.0) + 0.14 * B.cut(v, 0.90))
    return calm(img, value, contrast), S


# ---- Strips ----

def strip(rng, W, H, *, base, motif="rope", gild=None, metal=False, value=0.54, contrast=0.1, S=2):
    """A carved moulding that tiles sideways. motif: "rope", "egg" (egg and dart), "chevron", "bead", "leaf"."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    mid, half = H / 2, H / 2 - 5.0
    lip = B.cut(np.abs(y - mid), half + 1.5)
    v = (y - mid) / half
    if motif == "rope":
        t = (x / (W / round(W / (H * 0.62))) + 0.55 * v) % 1.0
        body = B.cut(np.sqrt(np.clip(1.0 - v * v, 0, 1)) - 0.12, 0.0) * B.cut(np.minimum(t, 1 - t), 0.07)
    elif motif == "egg":
        pitch = W / round(W / (H * 0.8))
        u = (x / pitch) % 1.0 - 0.5
        body = np.maximum(B.cut(0.82 - np.hypot(u * 2.9, v), 0.0),
                          0.8 * B.cut(0.10 * (1.0 - v) - np.abs(np.abs(u) - 0.5), 0))
        body = np.maximum(body, 0.6 * B.cut(0.07 - np.abs(np.hypot(u * 2.5, v * 0.92) - 1.0), 0.0))
    elif motif == "chevron":
        turns = x / (W / round(W / (H * 0.5)))
        body = B.cut(0.30 - np.abs((turns + np.abs(v)) % 1.0 - 0.5), 0.0) * B.cut(1.0 - np.abs(v), 0.0)
    elif motif == "bead":
        pitch = W / round(W / (H * 0.55))
        u = (x / pitch) % 1.0 - 0.5
        body = B.cut(half * 0.62 - np.hypot(u * pitch, y - mid), 0.0)
    elif motif == "leaf":
        pitch = W / round(W / (H * 0.9))
        u = np.abs((x / pitch) % 1.0 - 0.5)
        body = B.cut(0.46 * np.sqrt(np.clip(1.0 - np.abs(v) ** 1.6, 0, 1)) - u - 0.04 * np.cos(v * 14), 0.0)
        body = np.maximum(0.0,
                          body - 0.45 * B.cut(0.022 - np.abs(u - 0.13 * (1.0 - v)), 0.0) - 0.5 * B.cut(0.02 - u, 0))
    else:
        raise ValueError(f"unknown strip motif '{motif}'")
    ground = B.metal(rng, w, h, base) if metal else B.stone(rng, w, h, base)
    img = B.tone(ground, -0.16 * (1.0 - np.maximum(lip, body)))
    if gild is not None:
        img = ORN.gilded(rng, img, gild, body)
    height = np.maximum(lip, 0.9 * body).astype(np.float32)
    return calm(B.carve(img, height, S, depth=2.6, light=0.6, occlusion=0.45), value, contrast), S
