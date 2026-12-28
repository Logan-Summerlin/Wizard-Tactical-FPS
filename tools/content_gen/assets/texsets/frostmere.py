"""Frostmere Harbor: a timber harbour in the snow. See texsets/__init__.py.

Painted boards, tarred timber and brick under snow; warm rooms behind them. The west of the town (Nexus A) wears falun
red, mustard, ochre and brick, the east (Nexus B) pale blue, teal, tar and salt-stained stone."""

import math
from functools import partial

import numpy as np

from .. import brushwork as B, common as C, hangings as HANG, noise as N, ornament as ORN, patterns as P, \
    pictures as X, surfaces as F
from ..paint import calm, per_id, sheet, texture as T

FM_TAR = [(0.0, (46, 40, 36)), (0.5, (70, 60, 52)), (1.0, (96, 84, 72))]
FM_STONE = [(122, 128, 134), (110, 116, 124), (130, 134, 138), (104, 110, 118)]
FM_DECK = [(0.0, (82, 70, 58)), (0.5, (114, 100, 82)), (1.0, (138, 122, 100))]
FM_HONEY = [(0.0, (104, 76, 52)), (0.5, (152, 118, 82)), (1.0, (186, 150, 108))]
FM_OAK = [(0.0, (74, 56, 44)), (0.5, (110, 86, 66)), (1.0, (142, 114, 88))]
FM_PINE = [(0.0, (92, 78, 64)), (0.5, (134, 116, 96)), (1.0, (166, 146, 122))]
FM_LOGEND = [(0.0, (120, 102, 82)), (0.5, (154, 134, 110)), (1.0, (182, 162, 136))]
FM_DRYWOOD = [(0.0, (132, 138, 146)), (0.5, (158, 164, 172)), (1.0, (176, 182, 188))]
FM_DRIFT = [(0.0, (122, 114, 104)), (0.5, (156, 148, 136)), (1.0, (180, 172, 160))]
FM_SMOKED = [(0.0, (64, 50, 42)), (0.5, (96, 78, 66)), (1.0, (126, 106, 90))]
FM_WHITEWOOD = [(0.0, (168, 172, 176)), (0.5, (196, 200, 202)), (1.0, (214, 218, 220))]
FM_TEALWOOD = [(0.0, (38, 84, 86)), (0.5, (54, 110, 110)), (1.0, (74, 132, 128))]
FM_REDWOOD = [(0.0, (104, 38, 34)), (0.5, (138, 54, 46)), (1.0, (162, 72, 58))]
FM_BRICK = [(152, 92, 76), (138, 82, 70), (164, 104, 84), (146, 88, 80)]
FM_SAND = [(150, 138, 122), (138, 126, 112), (162, 150, 132)]
SNOW, SNOW_SHADE = (182, 193, 211), (136, 152, 180)
FALUN, MUSTARD, TEAL, PALE = (134, 56, 48), (188, 146, 78), (56, 112, 112), (128, 160, 186)
NAVY, GOLD = (44, 70, 104), (212, 172, 92)


# ---- Snow ----

def _lay_snow(rng, img, S, m):
    """Snow drawn over ``img`` where the hard-edged mask ``m`` is 1: brush patches, a blue lower edge, a cast shadow."""
    body = np.broadcast_to(C.rgb(SNOW), img.shape).astype(np.float32)
    body = B.daub(rng, body, 5, 0.05, 3, 1.8)
    under = m * (1.0 - np.roll(m, (-round(1.6 * S), -round(0.7 * S)), (0, 1)))     # what turns away from the light
    body = B.over(body, SNOW_SHADE, 0.85 * under)
    cast = np.roll(m, (round(1.4 * S), round(0.8 * S)), (0, 1)) * (1.0 - m)
    return C.lerp(B.tone(img, -0.30 * cast), body, m[..., None])


def _snowed(rng, W, H, *, under, cover=0.5, cells=4, stretch=1.6, value=None, contrast=0.08, S=2):
    """The painter ``under`` with snow lying on a part (``cover``) of it."""
    img, S = under(rng, W, H, S=S)
    f = B.cloud(rng, W * S, H * S, cells, stretch, 5)
    img = _lay_snow(rng, img, S, B.cut(f, float(np.quantile(f, 1.0 - cover))))
    return (img if value is None else calm(img, value, contrast)), S


def _snow_ledge(rng, W, H, *, under, at, high=5.0, value=0.56, contrast=0.09, S=2):
    """The painter ``under`` with a cushion of snow on each ledge (``at``: units from the top)."""
    img, S = under(rng, W, H, S=S)
    w, h, yy, _ = sheet(W, H, S)
    heap = high * (0.35 + 1.1 * B.cloud(rng, w, h, 5, 1.0, 3)[:1])                  # one height per column
    m = np.zeros((h, w), np.float32)
    for y in at:
        m = np.maximum(m, B.cut(np.minimum(yy / S - y + heap, y + 0.5 - yy / S), 0.0))
    return calm(_lay_snow(rng, img, S, m), value, contrast), S


def _drift(rng, W, H, S=2):
    """Snow swept against a wall: whole along the top edge, ragged and in patches at the lower. Tiles sideways."""
    w, h, yy, _ = sheet(W, H, S)
    edge = 0.66 + 0.46 * (B.cloud(rng, w, h, 3, 1.0, 4) - 0.5) + 0.36 * (B.cloud(rng, w, h, 9, 1.0, 3) - 0.5)
    f = edge - yy / h
    alpha = (f > 0).astype(np.float32)
    img = np.broadcast_to(C.rgb((176, 188, 206)), (h, w, 3)).astype(np.float32)
    img = B.daub(rng, img, 5, 0.05, 3, 1.8)
    img = B.tone(img, 0.10 * B.cut(0.05 - f, 0.0) - 0.16 * B.cut(0.018 - f, 0.0))
    return img, S, alpha


# ---- Walls ----

def _turned(rng, W, H, *, under, S=2):
    """The painter ``under`` with its rows and columns exchanged: beams along the other way."""
    img, S = under(rng, H, W, S=S)
    return img.transpose(1, 0, 2), S


def _piles(rng, W, H, *, stops, value=0.44, contrast=0.08, S=2):
    """Round posts rammed side by side, every third one bound with rope, salt on their feet."""
    img, S = _turned(rng, W, H, under=lambda r, a, b, S: P.logs(r, a, b, stops=stops, chink=(44, 40, 42), S=S), S=S)
    _, _, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    v = (x / 16.0) % 1.0
    bound = np.floor(x / 16.0).astype(int) % 3 == 0
    around = np.sqrt(np.clip(1.0 - (2.0 * v - 1.0) ** 2, 0.0, 1.0))                  # the coils bend round the post
    for top in (18.0, 82.0):
        t = y - top + 3.0 * around
        coil = bound * B.cut(np.minimum(t, 17.0 - t), 0.0) * B.cut(np.minimum(v, 1 - v), 0.05)
        rope = np.broadcast_to(C.rgb((176, 150, 108)), img.shape).astype(np.float32)
        rope = B.tone(rope, 0.12 * B.cut(0.35 - v, 0.0) - 0.20 * B.cut(v, 0.70))
        rope = B.tone(rope, -0.42 * B.cut(0.45 - np.abs(t % 3.4 - 1.7 + 1.0), 0.0))
        img = B.tone(img, -0.3 * bound * B.cut(np.minimum(t - 1.5, 19.5 - t), 0.0) * (1 - coil))
        img = C.lerp(img, rope, coil[..., None])
    return calm(img, value, contrast), S


def _house_marks(rng, W, H, *, stops, value=0.46, contrast=0.075, S=2):
    """The boards of a warehouse, branded with merchants' house marks and chalked with tallies."""
    img, S = B.planks(rng, W, H, stops=stops, plank=16, S=S, quiet=False)
    w, h, _, _ = sheet(W, H, S)

    def brands(dr, ox, oy):
        if oy:
            return
        lw, r = round(2.0 * S), 13 * S
        for i, lines in enumerate((
                (((0, -1), (0, 1)), ((-.7, -.2), (0, -1), (.7, -.2)), ((-.6, .5), (.6, .5))),
                (((-.7, -1), (.7, 1)), ((.7, -1), (-.7, 1)), ((-.7, 1), (.7, 1))),
                (((0, -1), (.8, 0), (0, 1), (-.8, 0), (0, -1)), ((0, -.45), (0, .45))),
                (((0, 1), (0, -1), (.8, -.1), (-.8, -.1)), ((-.5, 1), (.5, 1))))):
            cx, cy = ox + (32 + 64 * i) * S * W / 256, oy + (34 if i % 2 else 92) * S
            for line in lines:
                dr.line([(cx + x * r, cy + y * r) for x, y in line], fill=255, width=lw)

    def tallies(dr, ox, oy):
        if oy:
            return
        for x0, y0, groups in ((14, 34, 2), (80, 96, 3), (150, 30, 2), (206, 100, 2)):
            for g in range(groups):
                x, y = ox + (x0 + 17 * g) * S * W / 256, oy + y0 * S
                for k in range(4):
                    dr.line([(x + 3 * k * S, y - 6 * S), (x + (3 * k + 0.6) * S, y + 6 * S)], fill=255, width=round(S))
                dr.line([(x - 2 * S, y + 4 * S), (x + 11 * S, y - 4 * S)], fill=255, width=round(S))
    img = B.over(img, (48, 36, 32), 0.62 * ORN.mask(w, h, brands))
    img = B.over(img, (206, 204, 196), 0.60 * ORN.mask(w, h, tallies))
    return calm(img, value, contrast), S


def _delft(rng, W, H, *, tile=16, value=0.62, contrast=0.09, S=2):
    """White glazed tiles, each with a small picture in blue and a quarter flower in every corner."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S % tile, yy / S % tile
    cols, rows = W // tile, H // tile
    ids = (yy / S // tile).astype(int) * cols + (xx / S // tile).astype(int)
    kind = (np.arange(cols * rows) * 3 + np.arange(cols * rows) // cols) % 4

    def pictures(dr, ox, oy):
        if ox or oy:
            return
        for i, k in enumerate(kind):
            cx, cy = (i % cols + 0.5) * tile * S, (i // cols + 0.5) * tile * S
            r = 0.31 * tile * S
            if k < 2:
                HANG.EMBLEMS["ship" if k else "star"](dr, cx, cy, r)
            elif k == 2:
                for a in range(6):
                    t = a * math.pi / 3
                    q = 0.30 * r
                    px, py = cx + 0.55 * r * math.cos(t), cy + 0.55 * r * math.sin(t)
                    dr.ellipse([px - q, py - q, px + q, py + q], fill=255)
            else:
                dr.polygon([(cx, cy - r), (cx + 0.6 * r, cy), (cx, cy + r), (cx - 0.6 * r, cy)], outline=255,
                           width=round(0.16 * r))
                dr.ellipse([cx - 0.2 * r, cy - 0.2 * r, cx + 0.2 * r, cy + 0.2 * r], fill=255)
    img = np.broadcast_to(C.rgb((206, 212, 218)), (h, w, 3)) * per_id(rng, ids, 0.94, 1.05)[..., None]
    img = B.daub(rng, img.astype(np.float32), 6, 0.03, 3)
    img = B.over(img, (62, 96, 146), 0.9 * ORN.mask(w, h, pictures, wrap=False))
    corner = 0.15 * tile - np.hypot(np.minimum(x, tile - x), np.minimum(y, tile - y))
    img = B.over(img, (62, 96, 146), 0.9 * B.cut(corner, 0.0))
    d = np.minimum(np.minimum(x, tile - x), np.minimum(y, tile - y))
    face, _ = B.facing(d)
    img = B.tone(img, B.cut(1.5 - d, 0.0) * (0.10 * B.cut(face, 0.3) - 0.14 * B.cut(-face, 0.25)))
    return calm(B.over(img, (112, 116, 124), B.cut(0.5 - d, 0.0)), value, contrast), S


def _painted_beams(rng, W, H, *, stops, between, flower, leaf, value=0.5, contrast=0.1, S=2):
    """A beamed ceiling whose boards are painted with a running vine of flowers."""
    img, S = P.beams(rng, W, H, stops=stops, between=between, value=0.62, contrast=0.13, S=S)
    _, _, yy, xx = sheet(W, H, S)
    x, y = (xx / S + 16.0) % 32.0 - 16.0, yy / S
    vine = x - 3.6 * np.sin(2 * np.pi * y / 32.0)
    img = B.over(img, leaf, 0.85 * B.cut(0.55 - np.abs(vine), 0.0))
    for side in (1, -1):
        ly = (y + 8.0 - 8.0 * side) % 32.0 - 16.0
        lx = x * side
        img = B.over(img, leaf, 0.85 * B.cut(2.0 - np.abs(lx - 3.4 + 0.5 * ly) - 0.42 * np.abs(ly + lx), 0.0))
        r, a = np.hypot(lx + 4.4, ly), np.arctan2(ly, lx + 4.4)
        img = B.over(img, flower, 0.9 * B.cut(2.7 + 1.0 * np.cos(5 * a) - r, 0.0))
        img = B.over(img, between, 0.9 * B.cut(0.9 - r, 0.0))
    return calm(img, value, contrast), S


# ---- Floors ----

def _end_grain(rng, W, H, *, stops, cells=7, value=0.48, contrast=0.075, S=2):
    """Sawn log ends set upright side by side: rings, a drying crack, trodden dirt between them."""
    w, h = W * S, H * S
    f1, f2, ids = N.worley(rng, h, w, cells, cells, 0.42)
    r = f1 / S + 1.1 * (B.cloud(rng, w, h, 2 * cells, 1.0, 2) - 0.5)
    d = np.minimum((f2 - f1) * 0.5 / S - 0.4, 0.64 * W / cells - r)
    img = C.ramp(per_id(rng, ids, 0.35, 0.8), stops)
    img = B.tone(img, 0.10 * B.cut(0.28 * W / cells - r, 0.0))                         # the pale heart
    img = B.tone(img, -0.20 * B.cut(0.30 - np.abs(r % 2.4 - 1.2), 0.0))
    face, _ = B.facing(d)
    img = B.tone(img, B.cut(1.6 - d, 0.0) * (0.14 * B.cut(face, 0.3) - 0.18 * B.cut(-face, 0.25)))
    img = B.over(img, (62, 50, 42), 0.92 * B.cut(0.5 - d, 0.0))
    return calm(B.crack(rng, img, S, W * H // 1100, 4, 0.4), value, contrast), S


def _fans(rng, W, H, *, palette, gap, frost=None, course=10.667, value=0.5, contrast=0.07, S=2):
    """Setts laid in overlapping fans, each of six courses. Tiles at 128."""
    w, h, yy, xx = sheet(W, H, S)
    x, y, R = xx / S, yy / S, 6 * course
    row = np.floor(y / R).astype(int)
    d = np.full((h, w), 1e3, np.float32)
    keys = np.zeros((h, w), np.int64)
    out = np.full((h, w), 1e3, np.float32)                       # how far outside the fans laid over this one
    todo = np.ones((h, w), bool)
    for back in (0, 1):
        r0 = row - back
        shift = R * (r0 % 2)
        k = np.floor((x - shift) / (2 * R)).astype(int)
        dx, dy = (x - shift) - (k + 0.5) * 2 * R, y - r0 * R
        r = np.hypot(dx, dy)
        on = todo & ((r < R) | (back == 1))
        c = np.floor(r / course)
        n = np.maximum(2.0, np.round(np.pi * (c + 0.5) * course / 11.5))
        t = np.arctan2(dy, dx) / np.pi * n + 0.5 * (c % 2)
        j = np.floor(t)
        side = np.minimum(t - j, 1 - t + j) * np.pi * r / n
        near = np.minimum(np.minimum(r - c * course, (c + 1) * course - r), np.maximum(side, 0.0))
        d = np.where(on, np.minimum(near, out), d)
        cols, rows = max(1, round(W / (2 * R))), max(1, round(H / R))
        key = (((r0 % rows) * 64 + k % cols) * 64 + c.astype(int)) * 64 + j.astype(int) % 64
        keys = np.where(on, key, keys)
        out = np.minimum(out, np.abs(r - R))
        todo &= ~on
    _, ids = np.unique(keys, return_inverse=True)
    ids = ids.reshape(h, w)
    img = B.laid(rng, ids, d, S, palette, gap, joint=0.8, edge=(1.3, 2.0), rough=0.4)
    if frost:
        img = B.growth(rng, img, S, frost, np.exp(-np.clip(d, 0, None) / 1.6), 0.40, 9)
    return calm(img, value, contrast), S


def _ice(rng, W, H, *, deep, pale, value=0.6, contrast=0.06, S=2):
    """Harbour ice: flat blue depths, long white cracks that branch, patches of blown snow."""
    w, h, _, _ = sheet(W, H, S)
    t = 0.5 + 0.34 * B.steps(B.cloud(rng, w, h, 3, 1.5, 4), 5) + 0.08 * B.steps(B.cloud(rng, w, h, 9, 1.8, 2), 3)
    img = C.ramp(np.clip(t, 0, 1), [(0.0, deep), (1.0, pale)])
    f1, f2, _ = N.worley(rng, h, w, 4, 4, 0.95)
    bend = (B.cloud(rng, w, h, 6, 1.0, 4) - 0.5) * 22 * S
    gap = N.warp(f2 - f1, bend, np.roll(bend, h // 3, 0)) * 0.5 / S
    strong = B.cloud(rng, w, h, 5, 1.0, 2)
    img = B.over(img, (206, 226, 246), 0.30 * B.cut(5.0 * strong - 0.4 - gap, 0.0))
    img = B.over(img, (232, 242, 252), 0.9 * B.cut(1.5 * strong - gap, 0.0))
    s1, s2, _ = N.worley(rng, h, w, 9, 9, 0.95)
    hair = N.warp(s2 - s1, bend, np.roll(bend, h // 3, 0)) * 0.5 / S
    img = B.over(img, (214, 230, 246), 0.55 * B.cut(1.1 * strong - 0.35 - hair, 0.0))
    f = B.cloud(rng, w, h, 4, 2.2, 5)
    drift = B.cut(f, float(np.quantile(f, 0.86)))
    img = B.over(img, (214, 224, 240), 0.8 * drift)
    return calm(img, value, contrast), S


def _compass_floor(rng, W, H, *, ground, blue, red, gold, joint, tessera=4, S=2):
    """A wind rose in tesserae: eight points, north in red, in a square border of waves."""
    w, h, yy, xx = sheet(W, H, S)
    k = tessera
    x, y = (np.floor(xx / S / k) + 0.5) * k - W / 2, (np.floor(yy / S / k) + 0.5) * k - H / 2
    r = np.hypot(x, y)
    pick_ = np.zeros((h, w), int)
    for turn, long, wide in ((math.pi / 4, 0.36, 0.085), (0.0, 0.42, 0.095)):          # the four main points on top
        c, s = math.cos(turn), math.sin(turn)
        u, v = x * c + y * s, -x * s + y * c
        for a, b in ((u, v), (v, u)):
            inside = np.abs(b) / (wide * W) + np.abs(a) / (long * W) < 1.0
            half = np.where(a * b > 0, 1, 2)
            pick_ = np.where(inside & (np.abs(a) >= np.abs(b)), half, pick_)
    north = (np.abs(x) / (0.095 * W) + np.abs(y) / (0.42 * W) < 1.0) & (y < -np.abs(x))
    pick_ = np.where(north, np.where(x < 0, 3, 4), pick_)
    pick_[r < 0.035 * W] = 2
    edge = np.maximum(np.abs(x), np.abs(y))
    along = np.where(np.abs(x) > np.abs(y), y, x)
    wave = edge - 0.465 * W - 3.6 * np.sin(2 * np.pi * along / 32.0)
    pick_ = np.where(edge > 0.432 * W, np.where(np.abs(wave) < 2.6, 0, 1), pick_)
    pick_ = np.where((edge > 0.432 * W) & (edge < 0.432 * W + 4), 2, pick_)
    ids = (yy / S // k).astype(int) * (W // k) + (xx / S // k).astype(int)
    img = np.stack([C.rgb(c) for c in (ground, blue, gold, red, tuple(int(0.72 * c) for c in red))])[pick_]
    img = img * (1.0 + per_id(rng, ids, -0.11, 0.11))[..., None]
    d = np.minimum(np.minimum(xx / S % k, k - xx / S % k), np.minimum(yy / S % k, k - yy / S % k))
    d = d + 0.35 * (B.cloud(rng, w, h, W // k, 1.0, 2) - 0.5)
    img = B.tone(img, 0.10 * B.cut(1.0 - d, 0.0) * B.cut(B.facing(d)[0], 0.3))
    return B.daub(rng, B.over(img, joint, 0.8 * B.cut(0.38 - d, 0.0)), 5, 0.04, 3), S


# ---- Pictures and cut-outs ----

def _sash(rng, W, H, *, glass=(255, 208, 128), deep=(214, 130, 58), bars=(226, 226, 220), curtain=(255, 240, 206), S=2):
    """A sash window with lamplight behind eight panes and a parted curtain (fullbright)."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    away = np.hypot((x - 0.52 * W) / (0.55 * W), (y - 0.64 * H) / (0.46 * H))
    away = away + 0.2 * (B.cloud(rng, w, h, 4, 1.0, 3) - 0.5)
    glow = np.round(np.clip(1.25 - away, 0.0, 1.0) * 5.0) / 5.0
    img = C.lerp(np.broadcast_to(C.rgb(deep), (h, w, 3)), C.rgb(glass), glow[..., None])
    img = B.over(img, (255, 247, 212), 0.75 * B.cut(0.32 - away, 0.0))
    side = np.minimum(x, W - x)
    cloth = 7.0 + 0.20 * W * np.exp(-((y - 0.02 * H) / (0.30 * H)) ** 2) - side
    folds = np.sin(side * 1.5 + 0.02 * y)
    drape = B.tone(np.broadcast_to(C.rgb(curtain), img.shape) * 0.86, -0.16 * B.cut(-folds, 0.2))
    img = C.lerp(img, drape, (0.86 * B.cut(cloth, 0.0))[..., None])
    u, v = np.abs((x - 4.0) % ((W - 8) / 2) - (W - 8) / 4), (y - 4.0) % ((H - 8) / 4)
    bar = np.maximum(u - ((W - 8) / 4 - 1.3), 1.3 - np.minimum(v, (H - 8) / 4 - v))
    bar = np.maximum(bar, np.maximum(2.4 - np.abs(y - H / 2), 5.0 - np.minimum(side, np.minimum(y, H - y))))
    m = B.cut(bar, 0.0)
    frame = B.carve(B.stone(rng, w, h, bars, 0.1) * 0.86, m, S, depth=1.6, light=0.7)
    return C.lerp(B.tone(img, -0.25 * np.roll(m, (round(S), round(0.7 * S)), (0, 1))), frame, m[..., None]), S


def _shutter(rng, W, H, *, stops, heart=(40, 34, 36), S=2):
    """One leaf of a window shutter: a frame, slats below, a panel with a cut-out heart above."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    img = B.wood(rng, w, h, stops, S)
    side = np.minimum(np.minimum(x, W - x) - 4.0, np.minimum(np.minimum(y, H - y) - 5.0, np.abs(y - 0.36 * H) - 2.5))
    slat = (y % 6.0) / 6.0
    low = y > 0.36 * H
    height = np.where(side < 0, 1.0, np.where(low, 0.15 + 0.6 * slat, 0.45)).astype(np.float32)
    img = B.tone(img, -0.20 * low * (side >= 0) * B.cut(0.28 - slat, 0.0))
    a, b = (x - W / 2) / (0.17 * W), (y - 0.20 * H) / (0.17 * W)
    cut_ = 1.0 - (a * a + (b * -1.1 + 0.1 - 0.75 * np.sqrt(np.abs(a))) ** 2)
    img = B.carve(img, height, S, depth=1.8, light=0.5)
    return B.over(img, heart, B.cut(cut_, 0.0)), S


def _net(rng, W, H, *, cord=(150, 128, 92), S=2):
    """A fishing net hung up to dry: slack meshes under a rope with cork floats. Tiles sideways."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    sag = 5.0 * np.abs(np.sin(np.pi * x / 64.0)) * np.clip(y / 24.0, 0, 1)
    v = y - sag + 1.2 * np.sin(2 * np.pi * x / 32.0)
    a, b = (x / 8.0 + v / 9.0), (x / 8.0 - v / 9.0)
    mesh = np.minimum(np.abs(a % 1.0 - 0.5), np.abs(b % 1.0 - 0.5)) * 6.0
    knot = np.hypot(np.abs(a % 1.0 - 0.5), np.abs(b % 1.0 - 0.5)) < 0.19
    low = H - 8.0 - 9.0 * np.abs(np.sin(np.pi * x / 64.0 + 0.6))
    alpha = ((mesh < 0.62) | knot) & (y < low)
    rope = np.abs(y - 3.0 - 0.25 * sag)
    corks = np.hypot(((x + 8.0) % 21.33 - 10.67) / 1.5, y - 4.0) < 3.6
    alpha = alpha | (rope < 1.5) | corks | (np.abs(y - low) < 1.0)
    img = np.broadcast_to(C.rgb(cord), (h, w, 3)).astype(np.float32)
    img = B.tone(B.daub(rng, img, 8, 0.12, 3), -0.25 * (rope < 1.5) * (((x + y) % 3.0) < 1.0))
    img = B.over(img, (176, 74, 52), corks)
    return B.tone(img, 0.2 * corks * (y < 3.0) - 0.2 * corks * (y > 5.6)), S, alpha.astype(np.float32)


TEXTURES = [
    # ---- House walls: painted boards, timber framing, logs, tar, brick, stone ----
    T("fm_redboard", 256, 128, "wall", ORN.clapboard, "wood", paint=FALUN, wood=(130, 112, 96), worn=0.06, value=0.42),
    T("fm_blueboard", 256, 128, "wall", ORN.clapboard, "wood", paint=PALE, wood=(140, 132, 122), worn=0.08, value=0.6,
      contrast=0.055),
    T("fm_mustard", 256, 128, "wall", ORN.clapboard, "wood", paint=MUSTARD, wood=(136, 116, 92), worn=0.08,
      value=0.55, contrast=0.055),
    T("fm_tealbatten", 128, 128, "wall", P.batten, "wood", stops=FM_DECK, paint=TEAL, value=0.46),
    T("fm_tarboard", 256, 128, "wall", ORN.clapboard, "wood", paint=(68, 65, 66), wood=(96, 90, 84), worn=0.05,
      value=0.37),
    T("fm_timber", 128, 128, "wall", F.planks, "wood", stops=FM_TAR, plank=16, vertical=True, value=0.38),
    T("fm_logs", 128, 128, "wall", P.logs, "wood", stops=FM_PINE, chink=(178, 176, 170), value=0.48,
      contrast=0.056),
    T("fm_frostlogs", 256, 128, "wall", P.logs, "wood", stops=FM_OAK, chink=(178, 184, 192), frost=SNOW, value=0.5,
      contrast=0.068),
    T("fm_limewash", 256, 256, "wall", F.plaster, "plaster", base=(206, 208, 204), stain=(158, 162, 166), value=0.62),
    T("fm_ochre", 256, 256, "wall", F.plaster, "plaster", base=(208, 176, 126), stain=(180, 142, 96), value=0.6),
    T("fm_ht_white", 128, 128, "wall", _snow_ledge, "plaster", at=(123.0,), value=0.6,
      under=partial(P.half_timber, plaster=(212, 210, 202), stops=FM_TAR, brace="cross")),
    T("fm_ht_ochre", 128, 128, "wall", _snow_ledge, "plaster", at=(123.0,), value=0.58,
      under=partial(P.half_timber, plaster=(212, 166, 98), stops=FM_TAR, brace="herring")),
    T("fm_ht_red", 128, 128, "wall", _snow_ledge, "plaster", at=(123.0,), value=0.6,
      under=partial(P.half_timber, plaster=(212, 210, 196), stops=FM_REDWOOD, brace="knee")),
    T("fm_brick", 256, 256, "wall", P.bond, palette=FM_BRICK, mortar=(188, 172, 150), header=(98, 66, 70),
      brick=(64 / 3, 32 / 3), pattern="diaper", value=0.52),
    T("fm_oldbrick", 128, 128, "wall", P.bond, palette=FM_BRICK, mortar=(178, 164, 146), header=(116, 76, 70),
      brick=(64 / 3, 32 / 3), value=0.48),
    T("fm_stone", 128, 128, "wall", F.ashlar, palette=FM_STONE, row=32, widths=[48, 64, 96], mortar=(88, 94, 104),
      value=0.54),
    T("fm_bigstone", 256, 256, "wall", ORN.masonry, palette=FM_STONE, rows=[48, 64, 32, 64, 48], widths=[48, 72, 104],
      mortar=(86, 92, 104), frost=(204, 216, 232), value=0.55),
    T("fm_piles", 128, 128, "wall", _piles, "wood", stops=FM_DECK, value=0.44, contrast=0.068),
    T("fm_stave", 128, 256, "wall", P.batten, "wood", stops=FM_SMOKED, board=25, value=0.38),
    T("fm_saltstone", 256, 96, "band", ORN.masonry, palette=[(98, 114, 122), (88, 102, 112), (108, 122, 128)],
      rows=[32, 64], widths=[56, 80, 104], mortar=(66, 76, 86), frost=(186, 198, 206), streaks=0.35, value=0.5),
    # ---- Room walls ----
    T("fm_panel", 128, 128, "wall", ORN.panel, "wood", motif="anchor", timber=FM_HONEY, value=0.5),
    T("fm_damask", 128, 128, "wall", P.damask, "carpet", base=(52, 82, 116), figure=(80, 114, 144), value=0.46),
    T("fm_stencil", 128, 128, "wall", P.damask, "plaster", base=(206, 190, 158), figure=(146, 158, 148), pitch=128 / 3,
      trellis=False, value=0.6),
    T("fm_housemark", 256, 128, "wall", _house_marks, "wood", stops=FM_DRIFT, value=0.54, contrast=0.061),
    T("fm_whiteboard", 128, 128, "wall", F.planks, "wood", stops=FM_WHITEWOOD, plank=16, vertical=True, value=0.6),
    T("fm_chapelpan", 128, 128, "wall", ORN.panel, "wood", motif="tracery", timber=FM_SMOKED, value=0.42),
    T("fm_delft", 128, 128, "trim", _delft),
    T("fm_frostrub", 256, 256, "wall", _snowed, cover=0.10, cells=7, value=0.5,
      under=partial(P.rubble, palette=FM_STONE, mortar=(72, 80, 92), cells=9)),
    T("fm_rubble", 256, 128, "wall", P.rubble, palette=FM_SAND, mortar=(92, 86, 80), cells=9, value=0.48),
    # ---- Wall bands: feet, friezes, carved strips ----
    T("fm_base", 128, 64, "band", ORN.base_course, base=(118, 124, 132), value=0.46),
    T("fm_brickbase", 128, 64, "band", ORN.base_course, base=(104, 78, 74), dirt=0.2, inlay=(176, 128, 74),
      value=0.42),
    T("fm_wainteal", 128, 64, "band", F.panelling, "wood", stops=FM_TEALWOOD, value=0.42),
    T("fm_wainred", 128, 64, "band", F.panelling, "wood", stops=FM_REDWOOD, value=0.46),
    T("fm_wainoak", 128, 64, "band", F.panelling, "wood", stops=FM_OAK, value=0.42),
    T("fm_scaletile", 128, 64, "band", P.wall_tiles, colours=[(64, 122, 126), (150, 184, 184), (92, 150, 150)],
      joint=(44, 66, 74), pattern="scale", value=0.54),
    T("fm_frieze", 128, 64, "band", ORN.frieze, "wood", base=(120, 104, 84), motif="waves", ground=(48, 74, 104),
      gild=(212, 204, 184), value=0.54),
    T("fm_knotwork", 128, 64, "band", ORN.frieze, "wood", base=(116, 82, 56), motif="knot", pitch=64,
      ground=(110, 42, 38), gild=GOLD, value=0.52),
    T("fm_rope", 128, 32, "band", P.strip, "wood", base=(182, 152, 106), motif="rope", value=0.56),
    T("fm_eggband", 128, 32, "band", P.strip, base=(176, 182, 188), motif="egg", value=0.6),
    T("fm_leafband", 128, 32, "band", P.strip, "wood", base=(56, 78, 104), motif="leaf", gild=(206, 176, 104),
      value=0.52),
    T("fm_eaves", 128, 32, "band", P.strip, "wood", base=(214, 218, 220), motif="chevron", value=0.57),
    T("fm_eavesred", 128, 32, "band", P.strip, "wood", base=(126, 48, 42), motif="bead", gild=(216, 204, 176),
      value=0.56),
    # ---- Posts, mouldings, ceilings ----
    T("fm_trim", 64, 64, "trim", F.trim, base=(150, 156, 166), value=0.6),
    T("fm_column", 64, 128, "trim", ORN.fluted, base=(140, 146, 154), flutes=2, value=0.56),
    T("fm_woodcol", 64, 128, "trim", ORN.fluted, "wood", base=(150, 104, 62), flutes=4, gild=GOLD, value=0.54),
    T("fm_twist", 32, 128, "trim", _turned, "wood",
      under=partial(P.strip, base=(120, 84, 56), motif="rope", value=0.46)),
    T("fm_whitepost", 64, 128, "prop", F.beam, "wood", stops=FM_DRYWOOD),
    T("fm_oakpost", 64, 128, "prop", F.beam, "wood", stops=FM_OAK),
    T("fm_oakbeam", 128, 64, "prop", _turned, "wood", under=partial(F.beam, stops=FM_OAK)),
    T("fm_tarpost", 64, 128, "prop", F.beam, "wood", stops=FM_TAR),
    T("fm_coffer", 128, 128, "trim", ORN.coffers, "wood", timber=FM_OAK, field=(50, 80, 108), boss=GOLD, value=0.42),
    T("fm_tealcoffer", 128, 128, "trim", ORN.coffers, "wood", timber=FM_HONEY, field=(50, 100, 102), boss=GOLD,
      value=0.46),
    T("fm_joists", 128, 128, "trim", _turned, "wood", under=partial(P.beams, stops=FM_HONEY, value=0.42)),
    T("fm_tarbeams", 128, 128, "trim", P.beams, "wood", stops=FM_TAR, value=0.38),
    T("fm_bluebeams", 128, 128, "trim", _turned, "wood",
      under=partial(P.beams, stops=FM_OAK, between=(120, 152, 172), value=0.5)),
    T("fm_limebeams", 128, 128, "trim", P.beams, "wood", stops=FM_OAK, between=(206, 206, 198), value=0.54),
    T("fm_vinebeams", 128, 128, "trim", _painted_beams, "wood", stops=FM_REDWOOD, between=(218, 204, 166),
      flower=(172, 62, 50), leaf=(58, 112, 104), value=0.56),
    T("fm_starvault", 128, 128, "trim", P.vault, "plaster", web=(44, 70, 112), rib=(142, 100, 64), boss=GOLD,
      star=(232, 210, 150), value=0.46),
    T("fm_ceilboard", 128, 128, "trim", F.planks, "wood", stops=FM_HONEY, plank=16, value=0.5),
    T("fm_canvas", 128, 128, "prop", F.canvas, "carpet", base=(196, 186, 160), value=0.62),
    T("fm_gilt", 64, 64, "trim", P.wall_tiles, "wood", colours=[(206, 156, 74), (184, 132, 60)], joint=(96, 62, 34),
      tile=16, pattern="scale", value=0.66, contrast=0.1),
    # ---- Floors ----
    T("fm_cobble", 256, 256, "floor", F.cobbles, palette=FM_STONE, cells=14, gap=(80, 86, 96), frost=(200, 214, 230),
      value=0.55),
    T("fm_snowcobble", 256, 256, "floor", _snowed, "snow", cover=0.46, cells=4, value=0.62,
      under=partial(F.cobbles, palette=FM_STONE, cells=14, gap=(80, 86, 96))),
    T("fm_fans", 256, 256, "floor", _fans, palette=FM_STONE, gap=(76, 82, 92), frost=(196, 210, 228), value=0.54),
    T("fm_warmfans", 256, 256, "floor", _fans, palette=FM_SAND, gap=(88, 82, 80), frost=(204, 212, 224), value=0.55),
    T("fm_brickpave", 128, 128, "floor", P.bond, palette=[(148, 108, 92), (138, 98, 84), (158, 118, 100)],
      mortar=(124, 112, 104), brick=(64 / 3, 32 / 3), pattern="basket", value=0.5),
    T("fm_snow", 128, 128, "floor", F.ground, "snow", cells=3, value=0.64, contrast=0.04,
      stops=[(0.0, (124, 136, 156)), (0.5, (150, 162, 180)), (1.0, (170, 180, 196))]),
    T("fm_ice", 256, 256, "floor", _ice, "ice", deep=(66, 112, 156), pale=(122, 166, 200), value=0.62),
    T("fm_deck", 128, 128, "floor", F.planks, "wood", stops=FM_DECK, plank=16, value=0.48),
    T("fm_quaydeck", 256, 256, "floor", _snowed, "wood", cover=0.07, cells=5, stretch=3.0, value=0.5,
      under=partial(F.planks, stops=FM_DECK, plank=32)),
    T("fm_shipdeck", 128, 128, "floor", F.planks, "wood", stops=FM_HONEY, plank=8, vertical=True, nails=False,
      tones=(0.5, 0.75), value=0.52),
    T("fm_loftdeck", 256, 256, "floor", F.planks, "wood", stops=FM_OAK, plank=21, value=0.46),
    T("fm_honeydeck", 256, 128, "floor", F.planks, "wood", stops=FM_HONEY, plank=16, value=0.5),
    T("fm_endgrain", 256, 256, "floor", _end_grain, "wood", stops=FM_LOGEND, cells=13, value=0.52,
      contrast=0.064),
    T("fm_slate", 256, 256, "floor", ORN.tiles, a=(116, 124, 136), b=(146, 152, 160), motif="cross",
      grout=(84, 92, 104), worn=0.6, value=0.52),
    T("fm_checker", 128, 128, "floor", F.checker, a=(178, 180, 178), b=(104, 122, 140), value=0.54),
    T("fm_wetflag", 256, 256, "floor", F.flagstones, palette=[(98, 114, 122), (88, 104, 114), (108, 122, 128)],
      cells=6, grout=(62, 74, 84), value=0.46),
    T("fm_cellflag", 256, 256, "floor", _snowed, cover=0.08, cells=6, value=0.5,
      under=partial(F.flagstones, palette=FM_STONE, cells=8, grout=(70, 78, 90))),
    T("fm_herring", 128, 128, "floor", ORN.herringbone, "wood", grained=True, joint=(74, 50, 38),
      palette=[(152, 118, 88), (138, 104, 76), (166, 132, 100)], value=0.5, contrast=0.06),
    T("fm_starparq", 128, 128, "floor", P.parquet, "wood", stops=FM_OAK, pattern="star", inlay=(206, 172, 112),
      value=0.48),
    T("fm_chevron", 128, 128, "floor", P.parquet, "wood", stops=FM_HONEY, pattern="chevron", value=0.5,
      contrast=0.052),
    T("fm_wavemosaic", 128, 128, "floor", P.mosaic, joint=(104, 108, 112), design="waves", value=0.52,
      colours=[(186, 192, 190), (52, 74, 104), (92, 134, 156), (116, 162, 166)]),
    # ---- Roofs ----
    T("fm_shingle", 128, 128, "prop", F.shingles, "wood", palette=[(70, 64, 60), (80, 72, 66), (62, 58, 56)],
      value=0.36),
    T("fm_snowslate", 256, 256, "prop", _snowed, cover=0.55, cells=3, stretch=2.4,
      under=partial(F.shingles, palette=[(92, 104, 120), (82, 94, 110), (102, 112, 126)])),
    T("fm_snowshing", 256, 256, "prop", _snowed, "wood", cover=0.45, cells=3, stretch=2.4,
      under=partial(F.shingles, palette=[(136, 66, 52), (120, 58, 46), (148, 78, 60)])),
    T("fm_snowthatch", 256, 256, "prop", _snowed, "wood", cover=0.45, cells=3, stretch=2.4,
      under=partial(P.thatch, stops=[(0.0, (104, 82, 52)), (0.5, (164, 134, 84)), (1.0, (206, 178, 120))])),
    T("fm_turf", 256, 256, "prop", _snowed, "snow", cover=0.5, cells=4,
      under=partial(F.ground, stops=[(0.0, (74, 78, 52)), (0.5, (108, 108, 68)), (1.0, (142, 136, 88))], cells=5,
                    blades=(164, 156, 104))),
    T("fm_redgable", 128, 128, "prop", F.shingles, "wood", palette=[(146, 58, 48), (132, 50, 42), (158, 68, 56)],
      value=0.52),
    T("fm_tealgable", 128, 128, "prop", F.shingles, "wood", palette=[(56, 110, 110), (48, 98, 100), (68, 122, 120)],
      value=0.44),
    # ---- Pictures ----
    T("fm_medal", 256, 256, "prop", HANG.medallion, ground=(124, 132, 142), ring=(164, 170, 178), inlay=(58, 88, 122),
      accent=(206, 178, 116), emblem="ship", rays=32),
    T("fm_sail", 128, 256, "prop", HANG.tapestry, "carpet", field=(186, 178, 156), border=(56, 82, 114),
      figure=(140, 50, 44), second=(120, 140, 156), emblem="ship"),
    T("fm_seascape", 192, 96, "prop", X.landscape, "wood", view="sea", subject="ship"),
    T("fm_icescape", 192, 96, "prop", X.landscape, "wood", view="sea", subject="peaks", frame=(150, 108, 66)),
    T("fm_chart", 192, 128, "prop", X.chart, "wood"),
    T("fm_seachart", 128, 96, "prop", X.chart, "wood", paper=(206, 214, 210), ink=(48, 70, 100), sea=(104, 148, 172),
      frame=(150, 108, 66)),
    T("fm_compass", 128, 128, "prop", X.dial, "metal", face=(214, 220, 220), ink=NAVY, hand=(178, 54, 48),
      kind="compass"),
    T("fm_clock", 128, 128, "prop", X.dial, "metal", face=(46, 72, 104), ink=(226, 206, 150), hand=(232, 214, 166)),
    T("fm_windrose", 256, 256, "prop", _compass_floor, ground=(184, 188, 184), blue=(52, 84, 118), red=(158, 62, 50),
      gold=(192, 156, 92), joint=(98, 102, 108)),
    T("fm_rug", 128, 256, "prop", X.rug, "carpet", field=(138, 46, 44), border=(36, 66, 86), figure=(222, 200, 150),
      second=(84, 126, 124)),
    T("fm_shipshield", 96, 128, "prop", X.shield, "metal", wall=(92, 72, 58), field=(44, 78, 118),
      second=(206, 212, 214), charge=(230, 192, 104), emblem="ship", division="pale"),
    T("fm_starshield", 96, 128, "prop", X.shield, "metal", wall=(92, 72, 58), field=(142, 46, 42),
      second=(222, 202, 156), charge=(232, 200, 116), emblem="star", division="chevron"),
    T("fm_rosewin", 128, 128, "accent", X.rose_window, "glass", stone=(150, 156, 164),
      palette=[(74, 138, 190), (214, 168, 84), (64, 142, 138), (168, 64, 58), (150, 196, 220)]),
    T("fm_tallwin", 64, 128, "accent", X.tall_window, "glass", glass=(255, 214, 134), deep=(206, 118, 58),
      stone=(150, 156, 164)),
    T("fm_window", 64, 128, "accent", HANG.lit_window, "glass", lead=(58, 52, 50), arched=False),
    T("fm_sash", 64, 128, "accent", _sash, "glass"),
    T("fm_shutteal", 32, 128, "prop", _shutter, "wood", stops=FM_TEALWOOD),
    T("fm_shutred", 32, 128, "prop", _shutter, "wood", stops=FM_REDWOOD),
    T("fm_hatch", 128, 128, "prop", X.panel_door, "wood", stops=FM_TEALWOOD),
    T("fm_shelf", 128, 128, "prop", X.shelf, "wood", stops=FM_OAK),
    T("{fm_icicle", 128, 64, "grate", HANG.icicles, "ice"),
    T("{fm_drift", 128, 64, "grate", _drift, "snow"),
    T("{fm_net", 128, 64, "grate", _net, "carpet"),
    # ---- Cover: one look for the whole map ----
    T("fm_cover_hi", 64, 128, "cover", ORN.cover_block, "wood", high=96, timber=FM_DECK, edge=(206, 216, 226),
      value=0.46),
    T("fm_cover_lo", 64, 64, "cover", ORN.cover_block, "wood", high=40, timber=FM_DECK, edge=(206, 216, 226),
      value=0.46),
]
