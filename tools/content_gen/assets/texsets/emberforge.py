"""Emberforge: a dwarven forge under a mountain. The painters are what no other theme has: beaten plates, pipes,
clockwork, angular braids, columns of basalt, and the pictures of the halls. See texsets/__init__.py."""

import math

import numpy as np
from PIL import Image, ImageDraw

from .. import brushwork as B, common as C, hangings as HANG, noise as N, ornament as ORN, patterns as PAT, \
    pictures as PIC, surfaces as F
from ..paint import calm, per_id, sheet, texture as T

EF_BASALT = [(88, 86, 90), (78, 76, 82), (96, 92, 94), (72, 72, 78)]
EF_ROCK = [(0.0, (46, 40, 38)), (0.35, (76, 68, 62)), (0.7, (104, 94, 84)), (1.0, (128, 116, 102))]
EF_WOOD = [(0.0, (40, 32, 26)), (0.5, (66, 52, 40)), (1.0, (92, 74, 56))]
EF_OAK = [(0.0, (62, 46, 37)), (0.5, (102, 76, 57)), (1.0, (138, 108, 80))]     # the wood of the halls
EF_PINE = [(0.0, (66, 54, 45)), (0.5, (106, 87, 70)), (1.0, (142, 120, 96))]    # and of the mine
EF_SLATE = [(104, 118, 134), (94, 108, 126), (114, 128, 142), (90, 102, 116)]   # the cooling rooms
IRON, BRASS, COPPER, VERDIGRIS = (92, 94, 104), (200, 152, 78), (158, 112, 86), (92, 146, 130)
OXIDE, CREAM = (138, 62, 46), (216, 196, 156)


def _ef_ore(rng, W, H, S=2):
    """Rough rock with veins of bronze-bright ore."""
    img, S = F.rock(rng, W, H, stops=EF_ROCK, value=0.40, S=S)
    w, h = W * S, H * S
    _, gap, _ = F.facets(rng, w, h, 7, S)
    wide = np.clip(5.0 * B.cloud(rng, w, h, 5, 1.0, 4) - 1.9, 0.0, None)
    vein = wide - gap
    img = B.tone(img, -0.30 * B.cut(vein + 0.8, 0.0))
    img = B.over(img, (202, 134, 66), B.cut(vein, 0.0))
    img = B.tone(img, B.cut(vein, 0.0) * 0.30 * B.steps(B.cloud(rng, w, h, 20, 1.0, 2), 3))
    return calm(img, 0.44, 0.070), S


# ---- Rock and metal ----

def _ef_columns(rng, W, H, *, palette, joint=(44, 42, 50), value=0.44, contrast=0.07, S=2):
    """A cliff of basalt as the lava left it: six-sided prisms side by side, three faces of each in sight, the
    middle one toward us, broken into drums that have slipped a little."""
    w, h, yy, xx = sheet(W, H, S)
    x0, y = xx / S + 1.6 * (B.cloud(rng, w, h, 5, 0.5, 3) - 0.5), yy / S
    n = round(W / 26)
    pitch = W / n
    col0 = np.floor(x0 / pitch).astype(int) % n
    ids, d, u = np.zeros((h, w), np.int32), np.full((h, w), 99.0, np.float32), np.zeros((h, w), np.float32)
    for c in range(n):
        high = rng.uniform(30, 58)
        count = max(3, round(H / high))
        cuts = (np.arange(count) + rng.uniform(-0.25, 0.25, count) + rng.random()) * H / count
        t = (x0 - (c + 0.5) * pitch + W / 2) % W - W / 2                        # from the middle of the column
        bend = np.maximum(np.abs(t) / pitch - 0.24, 0.0) * 9.0      # the side faces turn away: the break rises
        gone = (y[..., None] + bend[..., None] - cuts[None, None, :]) % H
        drum = np.argmin(gone, axis=2)
        t = t - rng.uniform(-1.6, 1.6, count)[drum]
        inside = pitch / 2 + 0.6 - np.abs(t)
        near = np.minimum(inside, np.minimum(gone, H - gone).min(axis=2))
        mine = (col0 == c) | (inside > 2.0)
        ids, u, d = np.where(mine, 32 * c + drum, ids), np.where(mine, t / pitch, u), np.where(mine, near, d)
    ids = np.unique(ids, return_inverse=True)[1].reshape(h, w)
    img = B.laid(rng, ids, d, S, palette, joint, joint=0.5, edge=(0.9, 1.7), rough=0.45, cells=6, vary=0.10)
    img = B.tone(img, 0.15 * B.cut(-u, 0.24) - 0.22 * B.cut(u, 0.24))
    img = B.tone(img, 0.10 * B.cut(0.030 - np.abs(np.abs(u) - 0.24), 0.0) * (d > 1.0) * (u < 0))
    return calm(B.crack(rng, img, S, W * H // 5000, 14), value, contrast), S


def _ef_plates(rng, W, H, *, base, stain=None, much=0.5, plate=64, value=0.46, contrast=0.07, S=2):
    """Beaten plates that overlap like shingles: the marks of the hammer, a row of rivets along every seam."""
    w, h, yy, xx = sheet(W, H, S)
    y = yy / S + plate / 4                                                      # no seam on the texture's own edges
    row = np.floor(y / plate).astype(int) % (H // plate)
    shifted = xx / S + plate / 4 + plate / 2 * (row % 2)
    lx, ly = shifted % plate, y % plate
    ids = row * (W // plate) + np.floor(shifted / plate).astype(int) % (W // plate)
    img = (C.rgb(base) * per_id(rng, ids, 0.92, 1.07)[..., None]).astype(np.float32)
    img = B.daub(rng, img, 4, 0.05, 3, 1.4)
    dent, _, _ = N.worley(rng, h, w, H // 9, W // 9, jitter=0.7)
    face, _ = B.facing(dent)
    near = B.cut(4.0 - np.abs(dent / S), 0.0) * B.cut(dent / S, 1.6)
    img = B.tone(img, near * (0.065 * B.cut(face, 0.55) - 0.065 * B.cut(-face, 0.45)))
    if stain is not None:
        wet = np.exp(-ly / 13.0) + 0.5 * np.exp(-np.minimum(lx, plate - lx) / 4.0)
        img = B.growth(rng, img, S, stain, wet, much, 6)
    side = np.minimum(lx, plate - lx)
    up = np.minimum(np.abs(ly - 5.5), np.abs(ly - plate + 5.5))
    rivet = np.minimum(np.hypot(lx % 16 - 8, up), np.hypot(side - 5.5, ly % 16 - 8))
    height = np.clip(0.30 + 0.45 * ly / plate, 0, 1) - 0.25 * (side < 0.6)      # the foot of a plate lies on the next
    height = np.maximum(height, 0.95 * B.cut(1.9 - rivet, 0.0))
    img = B.carve(img, height.astype(np.float32), S, depth=2.6, light=0.55, occlusion=0.45)
    return calm(B.tone(img, -0.45 * B.cut(0.5 - np.minimum(side, ly), 0.0)), value, contrast), S


def _ef_strong(rng, W, H, *, palette, mortar, strap=IRON, boss=BRASS, value=0.46, contrast=0.07, S=2):
    """The wall of a strongroom: blocks behind a lattice of riveted straps, a boss on every crossing."""
    w, h, yy, xx = sheet(W, H, S)
    img, _ = F.ashlar(rng, W, H, palette=palette, row=32, widths=[64], mortar=mortar, S=S)
    a, b = (xx + yy) / S % 64 - 32, (xx - yy) / S % 64 - 32
    away = np.minimum(np.abs(a), np.abs(b)) * 0.7071
    m = B.cut(4.2 - away, 0.0)
    knob = B.cut(7.0 - np.maximum(np.maximum(np.abs(a), np.abs(b)), 0.7071 * (np.abs(a) + np.abs(b))), 0.0)
    along = np.where(np.abs(a) < np.abs(b), b, a) * 0.7071
    rivet = B.cut(1.2 - np.hypot(np.abs(along) % 15.08 - 7.54, away), 0.0) * (1 - knob)
    img = C.lerp(img, B.stone(rng, w, h, strap, 0.3), m[..., None])
    img = ORN.gilded(rng, img, boss, knob)
    height = np.maximum(np.maximum(0.55 * m, 0.8 * rivet), knob)
    return calm(B.carve(img, height, S, depth=3.0, light=0.5, occlusion=0.5), value, contrast), S


def _ef_girders(rng, W, H, *, base, plate, value=0.42, contrast=0.09, S=2):
    """An iron roof: girders with crossed braces between them under riveted plates."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S % 64 - 32, yy / S % 64 - 32
    img = B.stone(rng, w, h, plate, 0.12)
    side = 32 - np.maximum(np.abs(x), np.abs(y))
    beam, lip = B.cut(6.5 - side, 0.0), B.cut(1.6 - np.abs(side - 5.0), 0.0)
    brace = B.cut(2.6 - np.minimum(np.abs(x + y), np.abs(x - y)) * 0.7071, 0.0)
    hub = B.cut(8.0 - np.maximum(np.maximum(np.abs(x), np.abs(y)), 0.7071 * (np.abs(x) + np.abs(y))), 0.0)
    along = np.where(np.abs(x) > np.abs(y), y, x)
    rivet = np.minimum(np.hypot(np.abs(x) - 4.6, np.abs(y) - 4.6), np.hypot(side - 1.8, along % 16 - 8))
    iron = B.stone(rng, w, h, base, 0.12)
    img = C.lerp(B.tone(img, -0.12), iron, np.maximum(np.maximum(beam, brace), hub)[..., None])
    height = np.maximum(np.maximum(0.45 * brace, 0.6 * hub), 0.8 * beam + 0.2 * lip)
    height = np.maximum(height, B.cut(1.5 - rivet, 0.0))
    return calm(B.carve(img, height, S, depth=5.0, light=0.5, occlusion=0.65), value, contrast), S


# ---- Bands ----

def _lips(yy, S, H, wide=5.0):
    """The height of a plain moulding along both edges of a band."""
    e = np.minimum(yy / S, H - yy / S)
    return np.where(e < wide - 1.6, 1.0, np.where(e < wide, 0.5, 0.0)).astype(np.float32)


def _ef_pipes(rng, W, H, *, back, pipes, value=0.5, contrast=0.1, S=2):
    """Pipes along a wall, with flanges. pipes: (middle, radius, colour, where a flange is) in units."""
    w, h, yy, xx = sheet(W, H, S)
    lip = _lips(yy, S, H)
    img = B.carve(B.tone(B.stone(rng, w, h, back), -0.14 * (lip == 0)), lip, S, depth=3.0)
    for mid, r, colour, at in pipes:
        u = np.abs((xx / S - at + 32) % 64 - 32)                                # from the nearest flange
        reach = np.where(u < 3.4, r + 2.8, np.where(u < 4.6, r + 1.0, r))
        v = (yy / S - mid) / reach
        m = ((np.abs(v) < 1.0)).astype(np.float32)
        img = B.tone(img, -0.40 * np.roll(m, (round(3.2 * S), round(1.8 * S)), (0, 1)) * (1 - m))
        body = B.daub(rng, np.broadcast_to(C.rgb(colour), (h, w, 3)).astype(np.float32), 7, 0.05, 3, 0.3)
        body = B.tone(body, 0.34 * (np.abs(v + 0.44) < 0.13) + 0.10 * (np.abs(v + 0.30) < 0.40) - 0.17 * (v > 0.30)
                      - 0.26 * (v > 0.68))
        bolt = (np.abs(np.abs(v) - 0.55) < 0.12) & (u < 1.3)
        line = (np.abs(u - 3.4) < 0.4) | (np.abs(u - 4.6) < 0.3) | ((1 - np.abs(v)) * reach < 0.6)
        img = C.lerp(img, B.tone(B.tone(body, 0.35 * bolt), -0.50 * line), m[..., None])
    return calm(img, value, contrast), S


def _wheel(x, y, r, teeth, spokes, turn=0.0):
    """A field > 0 inside a toothed wheel round the origin: rim, spokes and hub, with a hole for the axle."""
    away, a = np.hypot(x, y), np.arctan2(y, x) / (2 * np.pi) + turn
    rim = np.minimum(r + 1.6 * np.clip(np.cos(a * teeth * 2 * np.pi) * 2.2, -1, 1) - away, away - 0.70 * r)
    spoke = np.minimum(0.11 * r - np.abs(a * spokes % 1.0 - 0.5) * away * 2 * np.pi / spokes, 0.74 * r - away)
    return np.minimum(np.maximum(np.maximum(rim, spoke), 0.26 * r - away), away - 0.09 * r)


def _ef_train(rng, W, H, *, base, ground, wheels=(BRASS, IRON), value=0.5, contrast=0.11, S=2):
    """A gear train in a groove of the wall: large and small wheels in turn, their teeth in mesh."""
    w, h, yy, xx = sheet(W, H, S)
    y = yy / S - H / 2
    lip = _lips(yy, S, H)
    img = B.stone(rng, w, h, base)
    img = B.over(img, ground, 0.85 * (lip == 0))
    large = B.cut(_wheel((xx / S + 16) % 64 - 32, y, 18.6, 12, 4), 0.0)
    small = B.cut(_wheel((xx / S + 48) % 64 - 32, y, 13.0, 8, 3, 0.5 / 8), 0.0)
    for m, colour in ((small, wheels[1]), (large, wheels[0])):
        img = B.tone(img, -0.34 * np.roll(m, (round(2.4 * S), round(1.6 * S)), (0, 1)) * (1 - m))
        img = ORN.gilded(rng, img, colour, m)
    return calm(B.carve(img, np.maximum(lip, np.maximum(0.8 * large, 0.6 * small)), S, depth=3.0, light=0.6,
                        occlusion=0.4), value, contrast), S


def _ef_braid(rng, W, H, *, base, ground, strands, value=0.5, contrast=0.11, S=2):
    """The great frieze: three square-cut strands woven over and under each other, one turn to the texture, and a stud
    in every opening along the edges."""
    w, h, yy, xx = sheet(W, H, S)
    lip = _lips(yy, S, H, 6.0)
    img = B.over(B.stone(rng, w, h, base), ground, 0.9 * (lip == 0))
    y, high = yy / S - H / 2, H / 2 - 13.0
    flat = 0.25 * W - 0.8 * high                                                # half the straight part of a strand
    fields, depth = [], []
    for i in range(3):
        x = (xx / S + i * W / 3) % W
        path = [(-flat, -high), (flat, -high), (W / 2 - flat, high), (W / 2 + flat, high), (W - flat, -high),
                (W + flat, -high)]
        away = np.min([_from_line(x, y, a, b) for a, b in zip(path, path[1:])], axis=0)
        fields.append(4.6 - away)
        depth.append(np.sin(4 * np.pi * x / W))
    height = lip
    for i in range(3):
        over = np.zeros((h, w), bool)
        for k in range(3):
            over |= (k != i) & (depth[k] > depth[i]) & (fields[k] > -1.4)
        m = B.cut(fields[i], 0.0) * ~over
        img = ORN.gilded(rng, img, strands[i], m)
        height = np.maximum(height, m * (0.92 - 0.45 * B.cut(0.8 - np.abs(fields[i] - 4.6), 0.0)))
    bare = np.max(fields, axis=0) < -2.0
    stud = B.cut(2.6 - np.hypot((xx / S) % (W / 6) - W / 12, np.abs(y) - high), 0.0) * bare
    img = ORN.gilded(rng, img, strands[0], stud)
    return calm(B.carve(img, np.maximum(height, 0.7 * stud).astype(np.float32), S, depth=3.4, light=0.6, occlusion=0.5),
                value, contrast), S


def _from_line(x, y, a, b):
    """The distance of every point to the line from a to b."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = np.clip(((x - a[0]) * dx + (y - a[1]) * dy) / (dx * dx + dy * dy), 0.0, 1.0)
    return np.hypot(x - a[0] - t * dx, y - a[1] - t * dy)


def _ef_wainscot(rng, W, H, *, stops, rail, value=0.44, contrast=0.09, S=2):
    """The foot of a panelled wall: a rail with a metal line over raised fields of wood."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S % 32, yy / S
    field = np.minimum(np.minimum(x, 32 - x) - 3.6, np.minimum(y - 15.0, H - 9.0 - y))
    height = np.where(field > 4.0, 0.8, np.where(field > 0, 0.15, 0.7))
    height = np.where(y < 4, 1.0, np.where(y < 7, 0.55, np.where(y < 11, 0.85, np.where(y < 12.5, 0.2, height))))
    height = np.where(y > H - 6, 0.95, height)
    img = B.tone(B.wood(rng, w, h, stops, S), np.where((field > 0) & (field < 4.0), -0.14, 0.0))
    level = B.wood(rng, h, w, stops, S).transpose(1, 0, 2)
    img = np.where(((y < 13) | (y > H - 6))[..., None], level, img)
    img = ORN.gilded(rng, img, rail, ((y > 7) & (y < 11)).astype(np.float32))
    return calm(B.carve(img, height.astype(np.float32), S, depth=3.0, light=0.5), value, contrast), S


def _hammers(dr, x, y, r):
    """Two crossed hammers."""
    for s in (-1, 1):
        a, c = s * 0.72, math.cos(0.72)
        ux, uy = math.sin(a), -c                                                # along the shaft, to the head
        px, py = -uy, ux
        dr.line([(x - ux * r, y - uy * r), (x + ux * 0.62 * r, y + uy * 0.62 * r)], fill=255, width=round(0.13 * r))
        cx, cy = x + ux * 0.72 * r, y + uy * 0.72 * r
        dr.polygon([(cx + (i * px * 0.40 + j * ux * 0.19) * r, cy + (i * py * 0.40 + j * uy * 0.19) * r)
                    for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))], fill=255)


def _ef_crest(rng, W, H, *, base, field, gild, value=0.48, contrast=0.09, S=2):
    """A carved panel of the kings' hall: crossed hammers and a flame in an eight-sided frame of double bars."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = np.abs(xx / S - W / 2) / (W / 2), np.abs(yy / S - H / 2) / (H / 2)
    eight = np.maximum(np.maximum(x, y), 0.7071 * (x + y) * 1.06)
    side = 1.0 - np.maximum(x, y)

    def figure(dr, ox, oy):
        _hammers(dr, w / 2, 0.59 * h, 0.27 * w)
        flame = [(0.10, -1.45), (0.40, -0.70), (0.62, -0.35), (0.66, -0.80), (0.92, -0.10), (0.78, 0.60), (0.0, 0.95),
                 (-0.78, 0.60), (-0.90, 0.0), (-0.62, -0.62), (-0.42, -0.10), (-0.16, -0.62)]
        dr.polygon([((0.5 + 0.105 * dx) * w, (0.235 + 0.105 * dy) * h) for dx, dy in HANG.smooth_outline(flame)], fill=255)
    em = ORN.mask(w, h, figure, wrap=False)
    img = B.stone(rng, w, h, base)
    img = B.over(img, field, 0.8 * (eight < 0.74))
    bars = np.maximum(B.cut(0.030 - np.abs(eight - 0.80), 0.0), B.cut(0.014 - np.abs(eight - 0.885), 0.0))
    corner = B.cut(0.085 - np.maximum(np.abs(x - 0.80), np.abs(y - 0.80)), 0.0)
    img = ORN.gilded(rng, img, gild, np.maximum(em, bars))
    height = np.maximum(np.maximum(0.9 * bars, 0.75 * em), 0.7 * corner)
    height = np.maximum(height, np.where(side < 0.05, 1.0, np.where(side < 0.075, 0.45, 0.0)))
    height = np.where((eight >= 0.74) & (height == 0), 0.30, height).astype(np.float32)
    return calm(B.carve(img, height, S, depth=3.0, light=0.55, occlusion=0.45), value, contrast), S


# ---- Ceilings and floors ----

def _ef_stars(rng, W, H, *, base, field, star, heart, value=0.44, contrast=0.1, S=2):
    """A coffered ceiling: eight-sided wells, in each an eight-pointed star of metal round an ember."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S % 64 - 32, yy / S % 64 - 32
    box = np.maximum(np.abs(x), np.abs(y))
    eight = np.maximum(box, (np.abs(x) + np.abs(y)) * 0.7071)
    r = np.hypot(x, y)
    rose = 11.0 - np.minimum(box, (np.abs(x) + np.abs(y)) * 0.7071)             # two squares laid across each other
    img = B.stone(rng, w, h, base)
    img = B.over(img, field, 0.9 * (eight < 23.0))
    img = ORN.gilded(rng, img, star, np.maximum(B.cut(1.1 - np.abs(eight - 24.2), 0.0), B.cut(rose, 0.0)))
    small = np.hypot(np.abs(x) - 26.0, np.abs(y) - 26.0)
    img = ORN.gilded(rng, img, star, B.cut(2.4 - small, 0.0))
    line = B.cut(0.6 - np.abs(eight - 8.6), 0.0) * (rose > 1.0)
    height = np.where(box > 29.5, 1.0, np.where(eight > 25.4, 0.72, np.where(eight > 23.0, 0.45, 0.0)))
    height = np.maximum(height, np.maximum(0.62 * B.cut(rose, 0.0) - 0.30 * line, 0.0))
    height = np.maximum(height, 0.95 * B.cut(2.4 - small, 0.0))
    img = B.carve(img, height.astype(np.float32), S, depth=5.0, light=0.5, occlusion=0.6)
    img = B.over(img, heart, B.cut(4.6 - r, 0.0))
    return calm(B.over(img, (255, 226, 150), B.cut(2.4 - np.hypot(x + 0.8, y + 0.9), 0.0)), value, contrast), S


def _ef_inlay(rng, W, H, *, palette, joint, line, second, tile=64, value=0.47, contrast=0.07, S=2):
    """The floor of the anvil hall: large slabs with their corners cut off, a small plate set where four meet, and every
    other slab with a line of metal let into it."""
    w, h, yy, xx = sheet(W, H, S)
    kx, ky = np.floor(xx / S / tile).astype(int), np.floor(yy / S / tile).astype(int)
    x, y = np.abs(xx / S % tile - tile / 2), np.abs(yy / S % tile - tile / 2)
    cut_ = 11.0
    gap = (tile - x - y - cut_) * 0.7071                                        # to the corner plate's edge
    plate = gap < 0
    d = np.where(plate, -gap, np.minimum(np.minimum(tile / 2 - x, tile / 2 - y), gap))
    n = W // tile
    ids = np.where(plate, n * n + (np.floor(yy / S / tile + 0.5).astype(int) % n) * n
                   + np.floor(xx / S / tile + 0.5).astype(int) % n, ky * n + kx)
    img = B.laid(rng, ids, d, S, palette, joint, joint=0.6, edge=(1.1, 1.8), rough=0.22, cells=8)
    img = B.over(img, second, 0.7 * plate * B.cut(d, 0.6))
    inner = np.minimum(np.minimum(tile / 2 - x, tile / 2 - y), gap)
    marked = ((kx + ky) % 2 == 0) & ~plate
    inlay = B.cut(0.9 - np.abs(inner - 8.0), 0.0)
    star = np.abs(np.minimum(np.maximum(x, y), 99) + 1.6 * np.minimum(x, y) - 11.0)
    inlay = np.maximum(inlay, np.maximum(B.cut(0.9 - star, 0.0), B.cut(2.6 - np.maximum(x, y), 0.0))) * marked
    img = B.tone(img, -0.25 * np.roll(inlay, (round(0.6 * S), round(0.5 * S)), (0, 1)) * (1 - inlay))
    return calm(ORN.gilded(rng, img, line, inlay), value, contrast), S


def _worn(rng, w, h, colour):
    """Iron rubbed bright: one colour in brush patches."""
    return B.daub(rng, np.broadcast_to(C.rgb(colour), (h, w, 3)).astype(np.float32), 5, 0.08, 3)


def _ef_track(rng, W, H, *, ground, iron, S=2):
    """A stretch of tramway let into the floor: sleepers in the ballast, two grooved rails. Tiles downwards."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    img, _ = F.cobbles(rng, W, H, palette=ground, cells=7, gap=(66, 60, 58), value=0.42, S=S)
    off = np.abs(y % 32 - 16)
    lean = 0.8 * (B.cloud(rng, w, h, 4, 1.0, 3) - 0.5)
    sleeper = np.minimum(6.2 - off, np.minimum(x, W - x) - 3.0) + lean
    img = B.tone(img, -0.30 * B.cut(sleeper + 1.6, 0.0))
    beam = B.wood(rng, h, w, EF_OAK, S).transpose(1, 0, 2)
    beam = B.tone(beam, 0.14 * B.cut(off * np.sign(16 - y % 32), 3.6) - 0.10)
    img = C.lerp(img, beam, B.cut(sleeper, 0.0)[..., None])
    away = np.abs(np.abs(x - W / 2) - 17.0)
    rail = B.cut(3.4 - away, 0.0)
    img = B.tone(img, -0.34 * np.roll(rail, (0, round(1.6 * S)), (0, 1)) * (1 - rail))
    img = C.lerp(img, _worn(rng, w, h, iron), rail[..., None])
    left = np.abs(x - W / 2) - 17.0
    img = B.tone(img, rail * (0.40 * B.cut(0.7 - np.abs(np.where(x < W / 2, -left, left) + 1.9), 0.0)
                              - 0.55 * B.cut(1.0 - np.abs(left), 0.0)))
    spike = np.hypot(np.abs(away - 5.0), off - 2.2)
    return B.tone(img, -0.5 * B.cut(1.0 - spike, 0.0)), S


def _ef_turntable(rng, W, H, *, plate, rail, rim, S=2):
    """The plate on which an ore cart is turned: grooved rails that cross, a riveted edge with its corners cut off."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = np.abs(xx / S - W / 2), np.abs(yy / S - H / 2)
    edge = np.minimum(W / 2 - np.maximum(x, y), (0.86 * W - x - y) * 0.7071)
    img, _ = ORN.tread(rng, W, H, base=plate, value=0.44, S=S)
    line = np.minimum(np.abs(x - 17.0 * W / 96), np.abs(y - 17.0 * W / 96))
    bars = B.cut(4.5 - line, 0.0)
    frame = B.cut(10.0 - edge, 0.0) * (1 - bars)
    img = C.lerp(img, _worn(rng, w, h, rail), bars[..., None])
    img = ORN.gilded(rng, img, rim, frame)
    along = np.where(x > y, y, x)
    rivet = B.cut(1.8 - np.hypot(along % 16 - 8, edge - 5.0), 0.0) * frame
    hub = B.cut(9.0 - np.maximum(np.maximum(x, y), 0.7071 * (x + y)), 0.0)
    img = ORN.gilded(rng, img, rim, hub)
    height = np.maximum(np.maximum(0.7 * frame + 0.3 * rivet, 0.6 * bars), hub)
    img = B.carve(img, height.astype(np.float32), S, depth=2.4, light=0.55, occlusion=0.5)
    img = B.tone(img, -0.45 * B.cut(0.9 - line, 0.0) * bars * (1 - hub))
    return B.tone(img, -0.6 * B.cut(0.8 - edge, 0.0)), S


# ---- Pictures ----

# The stones of the two mosaics, by number: a cartoon is an image of these.
STONES = [(38, 70, 80), (54, 96, 102), (222, 172, 86), (252, 226, 158), (58, 52, 62), (104, 106, 122), (234, 114, 46),
          (150, 50, 40), (208, 150, 112), (164, 106, 80), (236, 226, 202), (96, 156, 138), (40, 50, 92), (54, 68, 116),
          (128, 178, 200), (66, 118, 150), (62, 112, 106)]
(NIGHT, RAY, GOLD, PALE, COAL, STEEL, FLAME, BLOOD, SKIN, SKIN_DARK, WHITE, GREEN, INDIGO, DUSK, FOAM, SEA,
 MOSS) = range(17)


def _flames(dr, x0, x1, foot, high, colour, count, lean):
    """A row of tongues of fire from x0 to x1 standing on ``foot``."""
    step = (x1 - x0) / count
    for i in range(count):
        x, k = x0 + (i + 0.5) * step, high * (0.62 + 0.38 * math.sin(i * 2.4 + 1.0) ** 2)
        dr.polygon([(x - 0.75 * step, foot), (x - 0.62 * step, foot - 0.35 * k), (x - 0.10 * step, foot - 0.62 * k),
                    (x + lean * step, foot - k), (x + 0.30 * step, foot - 0.55 * k), (x + 0.68 * step, foot - 0.30 * k),
                    (x + 0.75 * step, foot)], fill=colour)


def _god(dr, rng):
    """The god of the forge from the waist up, on rays of night blue: the hammer in one hand, the fire in the other, the
    anvil before him."""
    cx = 128
    dr.rectangle([0, 0, 255, 127], fill=NIGHT)
    for i in range(20):
        a0, a1 = (2 * math.pi * (i + j / 2) / 20 for j in (0, 1))
        dr.polygon([(cx, 43)] + [(cx + 300 * math.cos(a), 43 + 300 * math.sin(a)) for a in (a0, a1)], fill=RAY)
    for i in range(26):                                                         # sparks
        x, y = rng.uniform(10, 246), rng.uniform(8, 70)
        if min(abs(x - 56), abs(x - 200)) > 26:
            dr.polygon([(x - 2.5, y), (x, y - 2.5), (x + 2.5, y), (x, y + 2.5)], fill=GOLD if i % 3 else FLAME)
    dr.ellipse([cx - 41, 2, cx + 41, 84], fill=GOLD)
    dr.ellipse([cx - 37, 6, cx + 37, 80], fill=BLOOD)
    dr.ellipse([cx - 33, 10, cx + 33, 76], fill=COAL)
    _flames(dr, 8, 84, 126, 44, BLOOD, 5, 0.3)
    _flames(dr, 172, 248, 126, 44, BLOOD, 5, -0.3)
    _flames(dr, 10, 78, 126, 30, FLAME, 6, 0.3)
    _flames(dr, 178, 246, 126, 30, FLAME, 6, -0.3)
    _flames(dr, 14, 72, 126, 16, GOLD, 7, 0.2)
    _flames(dr, 184, 242, 126, 16, GOLD, 7, -0.2)
    dr.polygon([(cx - 34, 62), (cx + 34, 62), (cx + 42, 126), (cx - 42, 126)], fill=BLOOD)
    dr.polygon([(cx - 26, 62), (cx + 26, 62), (cx + 30, 126), (cx - 30, 126)], fill=COAL)
    for s in (-1, 1):                                                           # arms, bracers, fists, shoulders
        dr.line([(cx + s * 44, 74), (cx + s * 70, 78)], fill=SKIN_DARK, width=17)
        dr.line([(cx + s * 70, 80), (cx + s * 72, 46)], fill=SKIN, width=15)
        dr.ellipse([cx + s * 70 - 9, 70, cx + s * 70 + 9, 88], fill=SKIN)
        dr.rectangle([cx + s * 71 - 9, 52, cx + s * 71 + 9, 66], fill=GREEN)
        for y in (52, 64):
            dr.rectangle([cx + s * 71 - 9, y, cx + s * 71 + 9, y + 2], fill=GOLD)
        dr.ellipse([cx + s * 72 - 9, 34, cx + s * 72 + 9, 50], fill=SKIN)
        dr.ellipse([cx + s * 40 - 20, 54, cx + s * 40 + 20, 86], fill=GOLD)
        dr.ellipse([cx + s * 40 - 17, 57, cx + s * 40 + 17, 83], fill=STEEL)
        dr.ellipse([cx + s * 40 - 6, 64, cx + s * 40 + 6, 76], fill=GOLD)
    x = cx - 72                                                                 # the hammer
    dr.rectangle([x - 2, 24, x + 2, 62], fill=GOLD)
    dr.rectangle([x - 23, 9, x + 23, 29], fill=STEEL)
    dr.rectangle([x - 23, 9, x + 23, 13], fill=WHITE)
    for a in (-23, -4, 15):
        dr.rectangle([x + a, 9, x + a + 8, 29], fill=GOLD)
    x = cx + 72                                                                 # the fire over the open hand
    for colour, k in ((BLOOD, 1.0), (FLAME, 0.78), (GOLD, 0.52), (PALE, 0.28)):
        dr.polygon([(x + a * k, 38 - b * k) for a, b in
                    ((-14, 4), (-15, 13), (-7, 21), (-8, 27), (1, 33), (3, 25), (8, 28), (9, 19), (15, 12), (14, 4),
                     (0, -2))], fill=colour)
    dr.rectangle([cx - 17, 26, cx + 17, 54], fill=SKIN)                         # the face
    dr.rectangle([cx - 17, 32, cx + 17, 37], fill=SKIN_DARK)
    for s in (-1, 1):
        dr.rectangle([cx + s * 9 - 4, 36, cx + s * 9 + 4, 41], fill=COAL)
        dr.rectangle([cx + s * 9 - 2, 37, cx + s * 9 + 2, 40], fill=PALE)
        dr.polygon([(cx + s * 3, 36), (cx + s * 17, 29), (cx + s * 17, 34), (cx + s * 3, 38)], fill=FLAME)
    dr.polygon([(cx - 3, 36), (cx + 3, 36), (cx + 5, 47), (cx - 5, 47)], fill=SKIN_DARK)
    beard = [(19, 40), (24, 58), (22, 76), (26, 84), (16, 88), (13, 98), (6, 92), (0, 104)]
    dr.polygon([(cx - a, b) for a, b in beard] + [(cx + a, b) for a, b in reversed(beard)]
               + [(cx + 8, 50), (cx, 47), (cx - 8, 50)], fill=FLAME)
    for a, b, c, d in ((-14, 52, -15, 80), (-5, 54, -6, 88), (5, 54, 6, 88), (14, 52, 15, 80)):
        dr.line([(cx + a, b), (cx + c, d)], fill=GOLD, width=3)
    dr.rectangle([cx - 5, 53, cx + 5, 55], fill=COAL)                           # the mouth
    dr.rectangle([cx - 21, 18, cx + 21, 29], fill=GOLD)                         # the crown
    for a, high in ((-17, 11), (0, 5), (17, 11)):
        dr.polygon([(cx + a - 7, 20), (cx + a, high), (cx + a + 7, 20)], fill=GOLD)
    dr.rectangle([cx - 21, 25, cx + 21, 27], fill=BLOOD)
    dr.rectangle([cx - 3, 18, cx + 3, 24], fill=GREEN)
    dr.polygon([(cx - 52, 104), (cx + 40, 104), (cx + 40, 113), (cx + 20, 117), (cx + 20, 122), (cx + 32, 127),
                (cx - 32, 127), (cx - 20, 122), (cx - 20, 117), (cx - 34, 113)], fill=STEEL)
    dr.rectangle([cx - 48, 104, cx + 40, 106], fill=WHITE)
    dr.rectangle([cx - 20, 99, cx + 20, 104], fill=PALE)
    dr.rectangle([cx - 24, 101, cx + 24, 104], fill=FLAME)


def _coil(dr, path, wide, tail):
    """A length of the serpent: ``path`` in points, ``wide`` at its start, ``tail`` at its end, fins along the
    back."""
    pts = np.array(path, np.float32)
    n = len(pts)
    step = np.gradient(pts, axis=0)
    side = np.stack([step[:, 1], -step[:, 0]], 1) / np.maximum(np.hypot(step[:, 0], step[:, 1]), 1e-6)[:, None]
    half = np.linspace(wide, tail, n) / 2
    for i in range(4, n - 4, 7):
        fin = [pts[k] + side[k] * (half[i] + out) for k, out in ((i - 3, 0), (i, 7), (i + 3, 0))]
        dr.polygon([tuple(p) for p in fin], fill=GOLD)
    for colour, out, over in ((COAL, 0.0, 2.0), (GREEN, 0.0, 0.0), (WHITE, -0.55, -4.4)):
        for i in range(n):
            (x, y), r = pts[i] + side[i] * half[i] * out, max(half[i] + over, 1.0)
            dr.ellipse([x - r, y - r, x + r, y + r], fill=colour)
    for i in range(3, n - 2, 5):                                                # the scales: a bar across the back
        a, b = pts[i] + side[i] * half[i] * 0.92, pts[i] - side[i] * half[i] * 0.05
        dr.line([tuple(a), tuple(b)], fill=MOSS, width=2)


def _arc(cx, cy, r, a0, a1, n=40):
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / (n - 1))),
             cy - r * math.sin(math.radians(a0 + (a1 - a0) * i / (n - 1)))) for i in range(n)]


def _serpent(dr, rng):
    """The serpent of the deep under the moon, its coils rising out of the waves."""
    dr.rectangle([0, 0, 255, 127], fill=INDIGO)
    for k in range(9, 0, -1):                                                   # rings of light round the moon
        r = 26 + 22 * k
        dr.ellipse([178 - r, 42 - r, 178 + r, 42 + r], fill=DUSK if k % 2 else INDIGO)
    dr.ellipse([178 - 34, 8, 178 + 34, 76], fill=GOLD)
    dr.ellipse([178 - 31, 11, 178 + 31, 73], fill=WHITE)
    for _ in range(30):
        x, y = rng.uniform(10, 246), rng.uniform(9, 78)
        if abs(x - 178) > 40:
            dr.polygon([(x - 2.5, y), (x, y - 2.5), (x + 2.5, y), (x, y + 2.5)], fill=PALE)
    _coil(dr, _arc(34, 112, 24, 180, 0), 15, 17)
    _coil(dr, _arc(92, 112, 32, 180, 0), 18, 20)
    _coil(dr, _arc(220, 104, 22, 190, 40), 12, 4)
    dr.polygon([(236, 92), (232, 74), (240, 80), (250, 70), (246, 86)], fill=GOLD)      # the fluke of the tail
    neck = _arc(168, 104, 26, 215, 120, 30)
    neck += _arc(141, 60, 26, -58, 30, 26)
    _coil(dr, neck, 20, 13)
    for k, colour in ((0.0, COAL), (1.0, GREEN)):                               # the head, looking left
        g = 2.0 * (1 - k)
        dr.polygon([(172 + g, 30 - g), (158, 27 - g), (140, 34 - g), (124 - g, 42), (126 - g, 47 + g), (146, 47 + g),
                    (152, 52 + g), (172 + g, 54 + g)], fill=colour)
        dr.polygon([(156, 50), (140, 54 - g), (130 - g, 53 - g), (138, 61 + g), (156, 62 + g), (168, 56 + g)],
                   fill=colour)
    dr.polygon([(148, 48), (132, 50), (122, 46), (114, 51), (122, 50), (132, 54), (148, 53)], fill=FLAME)
    for x in (128, 134, 140):
        dr.polygon([(x, 46), (x + 4, 46), (x + 2, 51)], fill=PALE)
    dr.polygon([(164, 30), (184, 12), (190, 14), (176, 34)], fill=GOLD)          # horn, ear fin, eye
    dr.polygon([(168, 40), (190, 32), (184, 41), (194, 46), (180, 50), (170, 52)], fill=GOLD)
    dr.ellipse([148, 33, 156, 41], fill=COAL)
    dr.ellipse([150, 35, 154, 39], fill=PALE)
    for row in range(4):                                                        # the waves, circle over circle
        for i in range(-1, 18):
            x, y = 16 * i + 8 * (row % 2), 112 + 8 * row
            for r, colour in ((11, WHITE), (9, SEA), (6, FOAM), (4, SEA)):
                dr.ellipse([x - r, y - r, x + r, y + r], fill=colour)


def _ef_mosaic(rng, W, H, *, cartoon, border, tessera=2, S=2):
    """A picture of small stones on a wall, 256 x 128 units; ``cartoon(dr, rng)`` draws it in the numbers of STONES."""
    w, h, yy, xx = sheet(W, H, S)
    img = Image.new("L", (256, 128))
    dr = ImageDraw.Draw(img)
    cartoon(dr, rng)
    for wide, colour in ((6, GOLD), (5, border), (2, GOLD)):
        dr.rectangle([0, 0, 256, 128], outline=colour, width=wide)
    cx, cy = np.floor(xx / S / tessera).astype(int), np.floor(yy / S / tessera).astype(int)
    pick = np.asarray(img)[cy * tessera + tessera // 2, cx * tessera + tessera // 2]
    ids = cy * (W // tessera) + cx
    out = np.stack([C.rgb(c) for c in STONES])[pick] * (1.0 + per_id(rng, ids, -0.10, 0.10))[..., None]
    lx, ly = xx / S % tessera, yy / S % tessera
    d = np.minimum(np.minimum(lx, tessera - lx), np.minimum(ly, tessera - ly))
    out = B.tone(out, 0.13 * ((lx < 0.55) | (ly < 0.55)) * (d > 0.2))
    return B.tone(B.daub(rng, out, 5, 0.05, 3), -0.38 * (d < 0.2)), S


def _ef_king(rng, W, H, *, base, gild, S=2):
    """A niche with a carved king of the mountain: a horned helm, a braided beard, the hammer before him."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S * 64 / W, yy / S * 128 / H

    def figure(dr, ox, oy):
        def p(pts, fill):
            dr.polygon([(32 * W / 64 * S + (a - 32) * W / 64 * S, b * H / 128 * S) for a, b in pts], fill=fill)

        def both(pts, fill):
            p(pts, fill)
            p([(64 - a, b) for a, b in pts], fill)
        p([(14, 58), (50, 58), (54, 112), (10, 112)], 60)                      # the cloak
        p([(20, 58), (44, 58), (46, 106), (18, 106)], 95)
        both([(9, 56), (15, 48), (26, 50), (28, 64), (12, 70)], 150)            # shoulders, arms
        both([(11, 68), (20, 66), (28, 82), (23, 90), (12, 80)], 120)
        both([(17, 104), (29, 104), (29, 112), (14, 112)], 165)
        p([(22, 30), (42, 30), (43, 46), (21, 46)], 140)                        # face, eyes, nose
        both([(24, 36), (30, 37), (30, 39.5), (24, 39)], 20)
        p([(30.5, 35), (33.5, 35), (34.5, 44), (29.5, 44)], 200)
        both([(20, 40), (27, 45), (31, 46), (31, 84), (29, 76), (25, 80), (22, 66), (18, 56)], 238)   # the beard
        for a in (21, 27):
            both([(a, 56), (a + 5, 55), (a + 5, 58), (a, 59)], 254)
        p([(20, 34), (21, 24), (27, 18), (37, 18), (43, 24), (44, 34)], 190)    # the helm
        p([(30.5, 12), (33.5, 12), (34, 34), (30, 34)], 255)
        both([(20, 32), (32, 32), (32, 35), (20, 35)], 255)
        both([(21, 30), (13, 26), (11, 14), (17, 21), (22, 24)], 255)
        p([(30, 84), (34, 84), (34, 100), (30, 100)], 255)                      # the hammer, head down
        p([(20, 97), (44, 97), (44, 109), (20, 109)], 255)
        both([(24, 82), (30, 80), (30, 88), (25, 89)], 170)
    fig = ORN.mask(w, h, figure, wrap=False)
    arch = np.where(y > 38, 26.0 - np.abs(x - 32), 26.0 - np.maximum(np.maximum(np.abs(x - 32), 38 - y),
                                                                     0.7071 * (np.abs(x - 32) + 38 - y) * 1.08))
    inside = np.minimum(arch, 113.0 - y)
    img = B.stone(rng, w, h, base)
    img = B.tone(img, -0.46 * B.cut(inside, 0.0) + 0.10 * B.cut(inside, 0.0) * B.cut(y, 86.0))
    m = B.cut(fig, 0.12)
    img = B.tone(img, -0.30 * np.roll(m, (round(2.0 * S), round(1.8 * S)), (0, 1)) * (1 - m) * B.cut(inside, 0.0))
    img = C.lerp(img, B.stone(rng, w, h, base) * (0.46 + 0.78 * np.round(fig * 7) / 7)[..., None], m[..., None])
    gold = np.maximum(B.cut(fig, 0.965), B.cut(0.9 - np.abs(inside + 2.6), 0.0))
    img = ORN.gilded(rng, img, gild, gold)
    height = np.where(inside < 0, 0.75, 0.0) + 0.25 * (inside < -4.4)
    height = np.where(y > 118, 0.9, height)
    height = np.maximum(height, 0.95 * fig).astype(np.float32)
    return np.clip(B.carve(img, height, S, depth=3.6, light=0.55, occlusion=0.5), 0, 1), S


def _ef_gauge(rng, W, H, *, wall, face, ink, hot, hand, ring, S=2):
    """A pressure gauge: a scale round three quarters of the face, its last part red, the needle just short of it."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = (xx - w / 2) / (0.46 * w), (yy - h / 2) / (0.46 * w)
    r, a = np.hypot(x, y), np.arctan2(x, -y) / (2 * np.pi)                      # turns from the top
    img = B.stone(rng, w, h, wall, 0.3)
    img = C.lerp(img, B.daub(rng, np.broadcast_to(C.rgb(face), img.shape).astype(np.float32), 4, 0.05, 3),
                 B.cut(1.0 - r, 0.0)[..., None])
    scale = np.abs(a) < 0.375
    img = B.over(img, ink, scale * B.cut(0.018 - np.abs(r - 0.66), 0.0))
    img = B.over(img, hot, scale * (a > 0.20) * B.cut(0.060 - np.abs(r - 0.71), 0.0))
    for n, inner, wide in ((40, 0.66, 0.012), (8, 0.56, 0.026)):
        t = np.abs((a * n * 4 / 3 + 0.5) % 1.0 - 0.5) * 2 * np.pi * r * 3 / 4 / n
        img = B.over(img, ink, (np.abs(a) < 0.379) * (r > inner) * (r < 0.78) * B.cut(wide - t, 0.0))

    def needle(dr, ox, oy):
        t = 0.155 * 2 * math.pi
        ux, uy, k = math.sin(t), -math.cos(t), 0.46 * w
        dr.polygon([(w / 2 + (0.70 * ux) * k, h / 2 + 0.70 * uy * k), (w / 2 - uy * 0.055 * k, h / 2 + ux * 0.055 * k),
                    (w / 2 - 0.22 * ux * k, h / 2 - 0.22 * uy * k), (w / 2 + uy * 0.055 * k, h / 2 - ux * 0.055 * k)],
                   fill=255)
    hand_ = np.maximum(ORN.mask(w, h, needle, wrap=False), B.cut(0.10 - r, 0.0))
    img = B.tone(img, -0.26 * np.roll(hand_, (round(0.9 * S), round(0.7 * S)), (0, 1)) * (1 - hand_))
    img = B.over(img, hand, hand_)
    rim = B.cut(0.10 - np.abs(r - 0.93), 0.0)
    img = ORN.gilded(rng, img, ring, np.maximum(rim, B.cut(0.045 - r, 0.0)))
    bolt = np.hypot((a * 8 % 1.0 - 0.5) * 2 * np.pi * r / 8, r - 0.93) < 0.045
    return B.carve(img, np.maximum(0.7 * rim + 0.3 * bolt, 0.4 * hand_).astype(np.float32), S, depth=2.4, light=0.6,
                   occlusion=0.6), S


def _ef_vault_door(rng, W, H, *, frame, steel, brass, S=2):
    """The round door of the strongroom: twelve bolts, a hinge, the wheel that draws them."""
    w, h, yy, xx = sheet(W, H, S)
    k = 0.47 * W
    x, y = (xx / S - W / 2) / k, (yy / S - H / 2) / k
    r, a = np.hypot(x, y), np.arctan2(y, x) / (2 * np.pi)
    img = B.stone(rng, w, h, frame, 0.3)
    side = np.minimum(1.0 / 0.94 - np.abs(x), 1.0 / 0.94 - np.abs(y))
    corner = B.cut(0.055 - np.hypot(np.abs(x) - 0.92, np.abs(y) - 0.92), 0.0)
    disc = B.cut(0.86 - r, 0.0)
    img = C.lerp(img, B.metal(rng, w, h, steel), B.cut(1.0 - r, 0.0)[..., None])
    img = B.tone(img, -0.55 * B.cut(0.012 - np.abs(r - 0.86), 0.0))
    along = np.abs((a * 12 % 1.0) - 0.5) * 2 * np.pi * r / 12
    bolts = B.cut(0.052 - along, 0.0) * (r > 0.60) * (r < 0.93)
    collar = B.cut(0.085 - along, 0.0) * (np.abs(r - 0.74) < 0.035)
    ring = B.cut(0.026 - np.abs(r - 0.56), 0.0)
    wheel = B.cut(0.032 - np.abs(r - 0.36), 0.0)
    spoke = B.cut(0.030 - np.abs((a * 5 + 0.25) % 1.0 - 0.5) * 2 * np.pi * r / 5, 0.0) * (r < 0.46)
    knob = B.cut(0.055 - np.hypot(np.abs((a * 5 + 0.25) % 1.0 - 0.5) * 2 * np.pi * r / 5, r - 0.47), 0.0)
    hub = B.cut(0.11 - r, 0.0)
    img = ORN.gilded(rng, img, brass, np.maximum(np.maximum(np.maximum(bolts, ring), np.maximum(wheel, spoke)),
                                                 np.maximum(knob, hub)))
    hinge = B.cut(np.minimum(0.30 - np.abs(np.abs(y) - 0.34) - 0.16, np.minimum(x + 1.03, -0.70 - x)), 0.0)
    img = C.lerp(img, B.stone(rng, w, h, frame, 0.3), hinge[..., None])
    rivet = np.hypot((a * 24 % 1.0 - 0.5) * 2 * np.pi * r / 24, r - 0.965) < 0.017
    height = 0.35 * B.cut(1.0 - r, 0.0) + 0.12 * disc + 0.2 * rivet
    height = np.maximum(height, 0.6 * np.maximum(bolts, ring) + 0.15 * collar)
    height = np.maximum(height, np.maximum(np.maximum(0.85 * wheel, 0.75 * spoke), np.maximum(0.95 * knob, hub)))
    height = np.maximum(np.maximum(height, 0.9 * hinge), np.maximum(0.8 * (side < 0.05), 0.6 * corner))
    return B.carve(img, height.astype(np.float32), S, depth=4.0, light=0.6, occlusion=0.65), S


def _ef_gate(rng, W, H, *, stops, iron, brass, S=2):
    """The gate of the mountain: two leaves of oak in an iron frame, the crossed hammers over the seam."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    u = np.minimum(x, W - x)                                                    # from the hinges
    seam = W / 2 - u
    img, _ = B.planks(rng, W, H, stops=stops, plank=16, vertical=True, nails=False, S=S, quiet=False)
    edge = np.minimum(np.minimum(u, seam), np.minimum(y, H - y))
    frame = B.cut(10.0 - edge, 0.0)
    straps = np.zeros((h, w), np.float32)
    for at in (0.22, 0.50, 0.78):
        reach = 0.90 * W / 2 - 1.8 * np.abs(y - at * H)
        straps = np.maximum(straps, B.cut(np.minimum(6.0 - np.abs(y - at * H), reach - u), 0.0))
    iron_ = np.maximum(frame, straps)
    r = np.hypot(x - W / 2, y - H / 2)
    disc, ring = B.cut(37.0 - r, 0.0), B.cut(2.6 - np.abs(r - 34.0), 0.0)
    img = C.lerp(img, B.stone(rng, w, h, iron, 0.35), np.maximum(iron_, disc)[..., None])
    em = ORN.mask(w, h, lambda dr, ox, oy: _hammers(dr, w / 2, h / 2 + 2 * S, 25 * S), wrap=False)
    img = ORN.gilded(rng, img, brass, np.maximum(em, ring))
    rivet = np.hypot(np.where(edge == np.minimum(u, seam), y % 16 - 8, u % 16 - 8), edge - 5.0)
    for at in (0.22, 0.50, 0.78):
        rivet = np.minimum(rivet, np.hypot(u % 16 - 8, y - at * H) + 9.0 * (straps == 0))
    knob = B.cut(1.8 - rivet, 0.0) * iron_ * (1 - disc)
    height = np.maximum(np.maximum(0.55 * frame, 0.7 * straps), 0.75 * disc)
    height = np.maximum(np.maximum(height, 0.95 * np.maximum(em, ring)), 0.95 * knob)
    img = B.carve(img, height.astype(np.float32), S, depth=3.4, light=0.6, occlusion=0.6)
    return B.tone(img, -0.65 * (seam < 0.8)), S


TEXTURES = [
    # ---- Walls: what the mountain is, what the dwarves made of it ----
    T("ef_basalt", 256, 256, "wall", F.ashlar, palette=EF_BASALT, row=32, widths=[64, 96], mortar=(56, 52, 52),
      soot=0.15, value=0.45),
    T("ef_bigstone", 256, 256, "wall", ORN.masonry,
      palette=[(98, 92, 92), (86, 80, 84), (108, 100, 96), (92, 82, 78)], rows=[64, 64, 32, 64, 32],
      widths=[64, 96, 128], mortar=(56, 50, 50), streaks=0.22, value=0.45),
    T("ef_hallstone", 256, 256, "wall", ORN.masonry,
      palette=[(128, 104, 96), (118, 94, 90), (136, 112, 100), (112, 92, 92)], rows=[96, 32, 96, 32],
      widths=[96, 128], mortar=(70, 56, 54), streaks=0.10, value=0.49),
    T("ef_rubble", 256, 256, "wall", PAT.rubble, palette=[(112, 102, 94), (98, 92, 90), (124, 112, 98), (90, 84, 86)],
      mortar=(66, 60, 58), cells=6, value=0.45),
    T("ef_rock", 256, 256, "wall", F.rock, stops=EF_ROCK, value=0.44),
    T("ef_ore", 256, 256, "wall", _ef_ore),
    T("ef_columns", 256, 256, "wall", _ef_columns,
      palette=[(84, 90, 108), (76, 82, 100), (94, 98, 112), (86, 86, 98)], value=0.46),
    T("ef_brick", 128, 128, "wall", F.ashlar, palette=[(136, 90, 74), (124, 82, 70), (146, 100, 80)], row=16,
      widths=[32, 32, 24], mortar=(84, 72, 64), soot=0.2, value=0.5),
    T("ef_bond", 256, 128, "wall", PAT.bond, palette=[(124, 86, 76), (112, 78, 70), (134, 96, 82)],
      mortar=(80, 72, 70), header=(90, 78, 80), value=0.47),
    T("ef_diaper", 128, 128, "wall", PAT.bond, palette=[(142, 92, 72), (130, 84, 68), (150, 102, 78)],
      mortar=(92, 80, 72), header=(84, 78, 84), pattern="diaper", value=0.48),
    T("ef_chimney", 192, 128, "wall", PAT.bond, palette=[(112, 80, 70), (100, 72, 66), (122, 90, 76)],
      mortar=(70, 62, 60), header=(82, 76, 82), pattern="flemish", value=0.44),
    T("ef_plates", 128, 128, "wall", _ef_plates, surface="metal", base=(98, 100, 110), stain=(124, 80, 54), much=0.35,
      value=0.46),
    T("ef_copper", 128, 128, "wall", _ef_plates, surface="metal", base=COPPER, stain=(96, 142, 128), much=0.7,
      value=0.52),
    T("ef_verdigris", 128, 128, "wall", _ef_plates, surface="metal", base=(88, 136, 126), stain=(136, 100, 76),
      much=0.3, value=0.52),
    T("ef_strong", 128, 128, "wall", _ef_strong, palette=[(118, 106, 98), (108, 98, 94), (126, 114, 102)],
      mortar=(70, 62, 60), value=0.46),
    T("ef_logs", 128, 128, "wall", PAT.logs, surface="wood", stops=EF_PINE, chink=(110, 96, 80), value=0.45,
      contrast=0.056),
    T("ef_plaster", 128, 128, "wall", F.plaster, surface="plaster", base=(198, 176, 146), stain=(146, 112, 82),
      value=0.58),
    T("ef_frame", 128, 128, "wall", PAT.half_timber, surface="plaster", plaster=(198, 176, 146), stops=EF_OAK,
      brace="cross", post=11, value=0.53),
    T("ef_studs", 64, 128, "wall", PAT.half_timber, surface="plaster", plaster=(198, 176, 146), stops=EF_OAK,
      brace="none", post=10, value=0.53),
    T("ef_crest", 128, 128, "wall", _ef_crest, base=(122, 106, 100), field=(82, 60, 58), gild=(196, 142, 76),
      value=0.47, contrast=0.073),
    T("ef_slate", 256, 256, "wall", ORN.masonry, palette=EF_SLATE, rows=[48, 32, 48, 32, 64, 32],
      widths=[48, 80, 112], mortar=(70, 80, 94), streaks=0.16, value=0.52),
    T("ef_scales", 128, 128, "wall", PAT.wall_tiles, colours=[(84, 134, 128), (98, 148, 136), (78, 122, 130)],
      joint=(48, 74, 78), pattern="scale", value=0.50, contrast=0.054),
    T("ef_lozenge", 128, 128, "wall", PAT.wall_tiles, colours=[(92, 136, 132), (140, 156, 158)], joint=(62, 80, 88),
      value=0.53, contrast=0.056),
    # ---- Bands ----
    T("ef_base", 128, 64, "band", ORN.base_course, base=(98, 88, 84), dirt=0.35, inlay=(172, 116, 60), value=0.44),
    T("ef_hallbase", 128, 64, "band", ORN.base_course, block=128, base=(112, 78, 72), dirt=0.12, inlay=(204, 152, 80),
      value=0.49),
    T("ef_ironbase", 128, 64, "band", ORN.base_course, surface="metal", block=32, base=(86, 88, 98), dirt=0.3,
      inlay=(180, 106, 70), value=0.43),
    T("ef_coldbase", 128, 64, "band", ORN.base_course, base=(96, 108, 124), dirt=0.25, inlay=(98, 152, 134),
      value=0.46),
    T("ef_wainscot", 128, 64, "band", _ef_wainscot, surface="wood", stops=EF_OAK, rail=BRASS, value=0.44),
    T("ef_frieze", 128, 64, "band", ORN.frieze, base=(110, 98, 92), motif="knot", pitch=64, ground=(56, 46, 44),
      gild=(196, 130, 66), value=0.5),
    T("ef_braid", 128, 64, "band", _ef_braid, base=(120, 88, 80), ground=(88, 36, 32),
      strands=((214, 166, 86), (214, 166, 86), (184, 112, 70)), value=0.52),
    T("ef_train", 128, 64, "band", _ef_train, base=(100, 98, 104), ground=(52, 48, 54), value=0.5),
    T("ef_pipes", 128, 64, "band", _ef_pipes, surface="metal", back=(94, 86, 84),
      pipes=((20, 8.0, COPPER, 16), (39, 5.0, BRASS, 48), (51, 3.2, IRON, 30)), value=0.5),
    T("ef_coldpipes", 128, 64, "band", _ef_pipes, surface="metal", back=(96, 106, 120),
      pipes=((22, 9.0, VERDIGRIS, 24), (44, 6.0, (146, 158, 170), 56)), value=0.54),
    T("ef_coldfrieze", 128, 64, "band", ORN.frieze, base=(120, 132, 146), motif="meander", pitch=32,
      ground=(56, 92, 92), gild=(176, 192, 178), value=0.54),
    # ---- Floors ----
    T("ef_flag", 256, 256, "floor", F.flagstones, palette=EF_BASALT, cells=6, grout=(52, 48, 50), value=0.45),
    T("ef_setts", 256, 256, "floor", F.cobbles, palette=[(108, 100, 96), (96, 90, 90), (118, 108, 100)], cells=13,
      gap=(66, 60, 58), value=0.46),
    T("ef_herring", 128, 128, "floor", ORN.herringbone, palette=[(122, 84, 72), (104, 78, 74), (132, 94, 78)],
      brick=(32, 16), joint=(70, 60, 58), value=0.45, contrast=0.06),
    T("ef_gravel", 256, 256, "floor", F.ground, surface="dirt",
      stops=[(0.0, (74, 62, 54)), (0.5, (104, 88, 74)), (1.0, (130, 110, 90))], pebbles=(138, 126, 112), cells=5,
      value=0.44),
    T("ef_boards", 128, 128, "floor", F.planks, surface="wood", stops=EF_PINE, plank=16, value=0.45),
    T("ef_timber", 128, 128, "floor", F.planks, surface="wood", stops=EF_WOOD, plank=16, value=0.40),
    T("ef_parquet", 128, 128, "floor", PAT.parquet, surface="wood", stops=EF_OAK, pattern="chevron", value=0.46),
    T("ef_hex", 256, 256, "floor", ORN.hexes,
      palette=[(98, 92, 96), (88, 84, 90), (108, 100, 100), (116, 84, 78), (94, 88, 92), (102, 96, 94)], across=6,
      stud=(186, 132, 72), value=0.45),
    T("ef_causeway", 256, 256, "floor", ORN.hexes,
      palette=[(98, 94, 98), (84, 82, 90), (110, 104, 102), (92, 86, 86)], across=10, joint=(50, 46, 50), value=0.45),
    T("ef_inlay", 256, 256, "floor", _ef_inlay, palette=[(104, 96, 96), (94, 88, 92), (112, 104, 100)],
      joint=(54, 48, 50), line=(196, 142, 78), second=(142, 64, 50), value=0.46),
    T("ef_checker", 256, 256, "floor", F.checker, a=(122, 84, 76), b=(92, 88, 94), tile=64, grout=(56, 46, 46),
      value=0.45),
    T("ef_mosaic", 128, 128, "floor", PAT.mosaic,
      colours=[(152, 142, 126), (64, 60, 68), (86, 128, 120), (186, 142, 90)], joint=(74, 66, 64), value=0.46),
    T("ef_waves", 128, 128, "floor", PAT.mosaic,
      colours=[(168, 176, 174), (60, 88, 100), (86, 142, 136), (112, 150, 166)], joint=(88, 98, 104), design="waves",
      value=0.52),
    T("ef_coldtile", 256, 256, "floor", ORN.tiles, a=(108, 122, 136), b=(92, 146, 134), motif="diamond",
      grout=(70, 82, 96), worn=0.5, value=0.50),
    T("ef_iron", 128, 128, "floor", F.iron, surface="metal", value=0.45),
    T("ef_tread", 128, 128, "floor", ORN.tread, surface="metal", base=(98, 96, 98), value=0.45),
    # ---- Ceilings ----
    T("ef_coffer", 128, 128, "trim", ORN.coffers, base=(92, 84, 82), field=(62, 52, 50), boss=(186, 124, 62),
      value=0.40),
    T("ef_starcoffer", 128, 128, "trim", _ef_stars, base=(108, 92, 88), field=(112, 42, 36), star=(204, 152, 80),
      heart=(255, 132, 48), value=0.46),
    T("ef_girders", 128, 128, "trim", _ef_girders, surface="metal", base=(108, 106, 112), plate=(78, 72, 74),
      value=0.42),
    T("ef_vault", 128, 128, "trim", PAT.vault, web=(140, 122, 112), rib=(104, 92, 90), boss=(204, 150, 78),
      value=0.44),
    T("ef_joists", 128, 128, "trim", PAT.beams, surface="wood", stops=EF_OAK, value=0.40),
    T("ef_plasterceil", 128, 128, "trim", PAT.beams, surface="plaster", stops=EF_OAK, between=(198, 176, 146),
      value=0.50),
    T("ef_coldvault", 128, 128, "trim", PAT.vault, web=(110, 126, 140), rib=(134, 146, 156), boss=(120, 176, 156),
      value=0.48),
    # ---- Trims ----
    T("ef_bronze", 64, 64, "trim", F.trim, metal=True, surface="metal", base=(150, 104, 58), inlay=(90, 60, 34),
      value=0.58),
    T("ef_coppertrim", 64, 64, "trim", F.trim, metal=True, surface="metal", base=(176, 100, 70), inlay=(92, 140, 126),
      dentil=False, value=0.56),
    T("ef_verdtrim", 64, 64, "trim", F.trim, metal=True, surface="metal", base=(112, 162, 146), inlay=(70, 104, 104),
      value=0.56),
    T("ef_irontrim", 64, 64, "trim", F.trim, metal=True, surface="metal", base=(112, 112, 122), dentil=False,
      value=0.48),
    T("ef_column", 64, 128, "trim", ORN.fluted, base=(108, 100, 98), flutes=2, gild=(182, 122, 64), value=0.48),
    T("ef_redcolumn", 64, 128, "trim", ORN.fluted, base=(140, 88, 78), flutes=4, gild=(214, 162, 84), value=0.50),
    T("ef_ironcolumn", 64, 128, "trim", ORN.fluted, surface="metal", base=(104, 104, 114), flutes=2,
      gild=(172, 108, 78), value=0.47),
    T("ef_coldcolumn", 64, 128, "trim", ORN.fluted, base=(124, 138, 150), flutes=4, gild=(104, 160, 142), value=0.54),
    # ---- Glowing and liquid ----
    T("ef_ember", 128, 128, "accent", F.glow_cracks, rock_stops=EF_ROCK, hot=(255, 96, 24), core=(255, 214, 120)),
    T("*ef_lava", 128, 128, "liquid", F.liquid, "water",
      extra=("flags liquid fullbright", "alpha 1", "warp true", "fog_color 0.9 0.3 0.05"),
      stops=[(0.0, (150, 30, 8)), (0.5, (220, 80, 16)), (1.0, (255, 150, 40))], crest=(255, 220, 120), web=0.7),
    T("ef_rune", 128, 32, "accent", F.runes, stone=(52, 44, 42), glow=(255, 110, 32), core=(255, 220, 150)),
    # ---- Pictures: each shown whole, once or twice ----
    T("ef_medal", 256, 256, "prop", HANG.medallion, ground=(88, 82, 82), ring=(116, 106, 100), inlay=(64, 56, 56),
      accent=(192, 128, 64), emblem="anvil", rays=16),
    T("ef_track", 64, 128, "prop", _ef_track, surface="metal", ground=[(108, 98, 90), (94, 86, 82), (118, 106, 96)],
      iron=(126, 122, 124)),
    T("ef_turntable", 128, 128, "prop", _ef_turntable, surface="metal", plate=(98, 96, 98), rail=(120, 122, 132),
      rim=(176, 116, 66)),
    T("ef_rug", 128, 256, "prop", PIC.rug, surface="carpet", field=(118, 44, 36), border=(46, 56, 66),
      figure=(214, 168, 100), second=(84, 130, 120)),
    T("ef_god", 256, 128, "prop", _ef_mosaic, cartoon=_god, border=BLOOD),
    T("ef_serpent", 256, 128, "prop", _ef_mosaic, cartoon=_serpent, border=NIGHT),
    T("ef_king", 64, 128, "prop", _ef_king, base=(136, 122, 114), gild=(206, 150, 78)),
    T("ef_banner", 128, 256, "prop", HANG.tapestry, surface="carpet", field=(108, 46, 32), border=(48, 42, 44),
      figure=(214, 148, 72), second=(150, 92, 50), emblem="anvil"),
    T("ef_volcano", 256, 128, "prop", PIC.landscape, view="volcano", subject="castle"),
    T("ef_shield", 96, 128, "prop", PIC.shield, surface="metal", wall=(122, 106, 98), field=(142, 44, 36),
      second=(60, 56, 64), charge=(224, 176, 94), emblem="anvil", division="chevron"),
    T("ef_chart", 192, 128, "prop", PIC.chart, surface="wood", sea=(120, 158, 152), frame=(104, 74, 54)),
    T("ef_gauge", 64, 64, "prop", _ef_gauge, surface="metal", wall=(86, 82, 84), face=CREAM, ink=(58, 46, 48),
      hot=(190, 60, 38), hand=(52, 44, 52), ring=BRASS),
    T("ef_gears", 128, 128, "prop", PIC.gears, surface="metal", metal=(196, 140, 72), ground=(64, 56, 58)),
    T("ef_vaultdoor", 160, 160, "prop", _ef_vault_door, surface="metal", frame=(96, 92, 98), steel=(136, 140, 152),
      brass=(210, 160, 82)),
    T("ef_gate", 192, 176, "prop", _ef_gate, surface="metal", stops=EF_OAK, iron=(98, 98, 108), brass=(206, 154, 80)),
    T("ef_portcullis", 128, 192, "prop", PIC.portcullis, surface="metal"),
    T("ef_door", 96, 160, "prop", PIC.panel_door, surface="wood", stops=EF_OAK, leaves=1, gild=BRASS),
    # ---- The one look of cover ----
    T("ef_cover_hi", 64, 128, "cover", ORN.cover_block, high=96, base=(92, 86, 88), edge=(226, 140, 62), value=0.42),
    T("ef_cover_lo", 64, 64, "cover", ORN.cover_block, high=40, base=(92, 86, 88), edge=(226, 140, 62), value=0.42),
]
