"""Pictures of the texture sets that are shown once on a panel: painted landscapes, shields, dials, maps, rugs, round and
tall windows, doors, a portcullis. Painters as in surfaces.py."""

import math

import numpy as np

from . import brushwork as B, common as C, hangings as HANG, ornament as ORN
from .paint import per_id, sheet


def _frame(rng, img, S, W, H, colour, wide=7.0, gild=True):
    """A moulded picture frame laid round ``img``."""
    h, w = img.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32) + 0.5
    e = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy)) / S
    m = B.cut(wide - e, 0.0)
    body = B.metal(rng, w, h, colour) if gild else B.stone(rng, w, h, colour)
    img = C.lerp(B.tone(img, -0.30 * B.cut(wide + 2.0 - e, 0.0)), body, m[..., None])
    height = np.where(e < wide, np.where(np.abs(e - 0.55 * wide) < 0.16 * wide, 0.35, 1.0), 0.0).astype(np.float32)
    return B.carve(img, height, S, depth=2.4, light=0.6)


def _ridge(rng, w, S, W, base, rough, waves):
    """A tiling skyline: heights (units from the top) across the picture."""
    x = (np.arange(w) + 0.5) / S / W
    out = np.full(w, float(base))
    for k in range(1, waves + 1):
        out += rough / k * math.sqrt(2.0 / k) * np.sin(2 * np.pi * (k * x + rng.random()))
    return out


def _peaks(rng, w, S, W, base, high, count):
    """A skyline of pointed mountains."""
    x = (np.arange(w) + 0.5) / S
    out = np.full(w, float(base))
    for _ in range(count):
        at, tall = rng.uniform(0, W), high * rng.uniform(0.45, 1.0)
        away = np.abs(x - at)
        away = np.minimum(away, W - away)
        out = np.minimum(out, base - tall + away * rng.uniform(0.75, 1.15))
    return out


def _towers(dr, S, W, ground, scale):
    """A castle on the skyline: towers with pointed roofs, a wall, a flag."""
    cx = 0.62 * W
    for dx, wide, tall in ((-26, 7, 26), (-15, 9, 38), (0, 13, 52), (15, 8, 34), (25, 6, 22)):
        x0, x1 = (cx + (dx - wide / 2) * scale) * S, (cx + (dx + wide / 2) * scale) * S
        top = (ground - tall * scale) * S
        dr.rectangle([x0, top, x1, (ground + 30) * S], fill=255)
        lap = 1.4 * scale * S
        dr.polygon([(x0 - lap, top), (x1 + lap, top), ((x0 + x1) / 2, top - 1.5 * wide * scale * S)], fill=255)
    dr.rectangle([(cx - 30 * scale) * S, (ground - 14 * scale) * S, (cx + 28 * scale) * S, (ground + 30) * S], fill=255)


def _trees(rng, dr, S, W, line, size, count):
    """Pointed firs along a skyline."""
    for _ in range(count):
        x, k = rng.uniform(0, W), size * rng.uniform(0.6, 1.15)
        y = float(line[int(x * S) % len(line)]) + 2.0
        for ox in (-W, 0, W):
            for step in range(3):
                reach = k * (0.20 + 0.13 * step)
                top = y - k * (1.0 - 0.27 * step)
                dr.polygon([((x + ox) * S, top * S), ((x + ox - reach) * S, (top + 0.48 * k) * S),
                            ((x + ox + reach) * S, (top + 0.48 * k) * S)], fill=255)


def _clouds(rng, img, S, colour, low, count):
    """Heaped clouds: flat below, round above, lit from the upper left."""
    h, w = img.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32) + 0.5
    for _ in range(count):
        cx, cy, k = rng.uniform(0, w), rng.uniform(0.35, 1.0) * low * S, rng.uniform(8.0, 17.0) * S
        body = np.full((h, w), -1e9, np.float32)
        for dx, r in ((-1.5, 0.45), (-0.8, 0.72), (0.05, 1.0), (0.95, 0.66), (1.6, 0.4)):
            away = np.abs(xx - cx - dx * k)
            body = np.maximum(body, r * k - np.hypot(np.minimum(away, w - away), yy - cy + 0.35 * r * k))
        m = B.cut(np.minimum(body, cy + 0.18 * k - yy), 0.0)
        lit = B.cut(np.roll(body, (round(0.24 * k), round(0.18 * k)), (0, 1)), 0.0)
        img = B.over(img, colour, m * (0.55 + 0.45 * lit))
    return img


# name of a view: (sky from the top, sun or moon, far, middle, near, water)
VIEWS = {
    "golden": (((74, 116, 178), (250, 206, 138)), (255, 244, 206), (150, 140, 170), (120, 132, 96), (74, 92, 58), None),
    "marsh": (((126, 150, 160), (218, 222, 196)), (255, 252, 232), (150, 168, 162), (98, 122, 96), (58, 80, 58),
              (150, 176, 172)),
    "night": (((18, 24, 74), (116, 96, 176)), (255, 246, 214), (76, 74, 136), (48, 50, 104), (28, 30, 68), None),
    "volcano": (((52, 30, 44), (220, 104, 54)), (255, 206, 120), (112, 62, 60), (74, 46, 50), (42, 30, 36),
                (255, 146, 50)),
    "sea": (((88, 140, 196), (222, 232, 238)), (255, 255, 244), (150, 172, 198), (104, 132, 160), (62, 78, 96),
            (92, 142, 176)),
}


def landscape(rng, W, H, *, view, subject="castle", frame=(206, 160, 84), S=2):
    """A painted landscape in a frame, in flat layers that grow darker toward the front. subject: "castle", "trees",
    "peaks" (snow on them), "ship"."""
    w, h, yy, xx = sheet(W, H, S)
    (high, low), light, far, middle, near, water = VIEWS[view]
    horizon = 0.62 * H
    t = np.clip(yy / S / horizon + 0.05 * B.steps(B.cloud(rng, w, h, 3, 3.0, 3), 3), 0, 1)
    img = C.ramp(np.round(t * 7) / 7, [(0.0, high), (1.0, low)])
    away = np.hypot(xx / S - 0.30 * W, yy / S - 0.26 * H)
    for r, amount in ((0.20 * H, 0.18), (0.145 * H, 0.28), (0.09 * H, 1.0)):
        img = B.over(img, light, amount * B.cut(r - away, 0.0))
    img = _clouds(rng, img, S, light, 0.50 * H, 3 + W // 64)
    y = yy / S
    back = _peaks(rng, w, S, W, horizon + 6, 0.40 * H, 5 + W // 64)
    img = B.over(img, far, B.cut(y - back[None, :], 0.0))
    if subject == "peaks":
        cap = back + 0.09 * H + 3.0 * np.sin(np.arange(w) / S * 0.9)
        img = B.over(img, (244, 246, 252), B.cut(y - back[None, :], 0.0) * B.cut(cap[None, :] - y, 0.0))
    img = B.tone(img, -0.08 * B.cut(y - back[None, :] - 0.10 * H - (xx / S % 23) * 0.3, 0.0) * (y < horizon + 8))
    hills = _ridge(rng, w, S, W, 0.68 * H, 0.05 * H, 4)
    ground = float(hills[int(0.62 * w)])

    def things(dr, ox, oy):
        if ox or oy:
            return
        if subject == "castle":
            _towers(dr, S, W, ground, H / 128)
        elif subject == "trees":
            _trees(rng, dr, S, W, hills, 0.24 * H, W // 9)
    m = ORN.mask(w, h, things)
    body = np.broadcast_to(C.rgb(middle), img.shape)
    img = C.lerp(img, B.tone(body, -0.26), m[..., None])
    if subject == "castle":                                     # lit windows
        img = B.over(img, light, m * (((xx / S) % 4.4 < 1.0) & ((y % 9.0) < 1.7)) * B.cut(ground - 6 - y, 0.0))
    img = C.lerp(img, B.tone(body, 0.07 * B.steps(B.cloud(rng, w, h, 6, 2.5, 3), 3)), B.cut(y - hills[None, :], 0.0)[..., None])
    if water is not None:
        shore = _ridge(rng, w, S, W, 0.78 * H, 0.012 * H, 3)
        img = B.over(img, water, B.cut(y - shore[None, :], 0.0))
        glint = np.abs((y - 0.80 * H) % 5.0 - 2.5) + 2.4 * B.cloud(rng, w, h, 7, 0.12, 3)
        img = B.over(img, light, 0.65 * B.cut(1.15 - glint, 0.0) * B.cut(y - shore[None, :], 1.5))
    if subject == "ship":
        ship = ORN.mask(w, h, lambda dr, ox, oy: HANG.EMBLEMS["ship"](dr, 0.60 * w, 0.66 * h, 0.24 * h), wrap=False)
        img = C.lerp(img, B.tone(np.broadcast_to(C.rgb(near), img.shape), 0.0), ship[..., None])
    front = _ridge(rng, w, S, W, 0.89 * H, 0.035 * H, 5)
    grass = front - 2.6 * np.abs(np.sin(np.arange(w) / S * 1.3 + 2.0 * np.sin(np.arange(w) / S * 0.21)))
    trees = ORN.mask(w, h, lambda dr, ox, oy: None if ox or oy else _trees(rng, dr, S, W, front, 0.30 * H, W // 22))
    img = B.over(img, near, np.maximum(B.cut(y - grass[None, :], 0.0), trees))
    return _frame(rng, img, S, W, H, frame), S


def shield(rng, W, H, *, wall, field, second, charge, emblem, division="plain", rim=(206, 164, 86), S=2):
    """A heraldic shield on a wall panel. division: "plain", "pale" (halved), "chevron", "bend", "quarter"."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = (xx - w / 2) / (0.40 * w), (yy - 0.47 * h) / (0.40 * w)
    straight = 1.0 - np.abs(x)
    curve = 1.42 - np.hypot(np.abs(x) + 0.42, np.maximum(y - 0.10, 0.0) * 0.98)
    inside = np.minimum(np.minimum(straight, curve), y + 1.05 + 0.10 * np.cos(x * np.pi))
    img = B.daub(rng, np.broadcast_to(C.rgb(wall), (h, w, 3)).astype(np.float32), 5, 0.05, 3)
    part = {"plain": np.full_like(x, -1.0), "pale": x, "chevron": 0.24 - np.abs(y - 0.30 - np.abs(x) * 0.8),
            "bend": 0.26 - np.abs(x - y) * 0.7071, "quarter": np.where(x * y > 0, 1.0, -1.0)}[division]
    face = np.broadcast_to(C.rgb(field), img.shape)
    face = B.over(face, second, B.cut(part, 0.0))
    face = B.tone(face, 0.10 * B.cut(-x * 0.8 - y * 0.6, 0.25) - 0.13 * B.cut(x * 0.8 + y * 0.5, 0.42))
    em = ORN.mask(w, h, lambda dr, ox, oy: HANG.EMBLEMS[emblem](dr, w / 2, 0.44 * h, 0.22 * w), wrap=False)
    face = B.tone(face, -0.30 * B.cut(B.blur(em, 0.7 * S), 0.16) * (1 - em))
    face = ORN.gilded(rng, face, charge, em)
    m = B.cut(inside, 0.0)
    img = C.lerp(img, face, m[..., None])
    border = B.cut(0.13 - inside, 0.0) * m
    img = ORN.gilded(rng, img, rim, border)
    stud = np.hypot((np.arctan2(y, x) * 9 / np.pi % 1.0 - 0.5) * 0.28, inside - 0.065) < 0.032
    height = np.maximum(0.6 * m + 0.4 * border, 0.72 * m * em) - 0.25 * stud * border
    return B.carve(img, height.astype(np.float32), S, depth=4.0, light=0.55, occlusion=0.7), S


def dial(rng, W, H, *, face, ink, hand, ring=(206, 164, 86), kind="clock", S=2):
    """A round instrument on the wall. kind: "clock", "astrolabe", "compass"."""
    w, h, yy, xx = sheet(W, H, S)
    cx, cy, r = w / 2, h / 2, 0.45 * min(w, h)
    away, a = np.hypot(xx - cx, yy - cy) / r, np.arctan2(xx - cx, cy - yy) / (2 * np.pi)
    img = B.stone(rng, w, h, tuple(int(c * 0.62) for c in face), 0.25)
    img = C.lerp(img, B.daub(rng, np.broadcast_to(C.rgb(face), img.shape).astype(np.float32), 5, 0.05, 3),
                 B.cut(1.0 - away, 0.0)[..., None])

    def at(k, turn):
        return cx + k * r * math.sin(2 * math.pi * turn), cy - k * r * math.cos(2 * math.pi * turn)

    def marks(dr, ox, oy):
        for i in range(60 if kind != "compass" else 32):
            n = 60 if kind != "compass" else 32
            big = i % (n // 4) == 0 or (kind == "clock" and i % 5 == 0)
            dr.line([at(0.70 if big else 0.77, i / n), at(0.82, i / n)], fill=255,
                    width=round((0.045 if big else 0.012) * r))
        if kind == "compass":
            for i in range(8):
                long = 0.66 if i % 2 == 0 else 0.42
                dr.polygon([at(long, i / 8), at(0.13, (i + 0.5) / 8), (cx, cy)], fill=255)
        elif kind == "astrolabe":
            for k, dx, dy in ((0.44, 0.0, -0.16), (0.30, 0.10, 0.22), (0.62, 0.0, 0.0)):
                dr.ellipse([cx + (dx - k) * r, cy + (dy - k) * r, cx + (dx + k) * r, cy + (dy + k) * r], outline=255,
                           width=round(0.024 * r))
            for i in range(9):
                p = at(0.30 + 0.036 * i, 0.13 * i + 0.05)
                dr.polygon(HANG.star_points(*p, 0.055 * r, 0.02 * r, 4), fill=255)
    m = ORN.mask(w, h, marks, wrap=False)
    img = B.over(img, ink, m)

    def hands(dr, ox, oy):
        turns = {"clock": ((0.62, 0.155), (0.44, 0.83)), "astrolabe": ((0.70, 0.11), (0.70, 0.61)),
                 "compass": ((0.60, 0.04),)}[kind]
        for long, turn in turns:
            dr.polygon([at(long, turn), at(0.075, turn + 0.25), at(0.12, turn + 0.5), at(0.075, turn + 0.75)], fill=255)
        dr.ellipse([cx - 0.075 * r, cy - 0.075 * r, cx + 0.075 * r, cy + 0.075 * r], fill=255)
    needle = ORN.mask(w, h, hands, wrap=False)
    img = B.tone(img, -0.28 * np.roll(needle, (round(1.2 * S), round(0.9 * S)), (0, 1)) * (1 - needle))
    img = ORN.gilded(rng, img, hand, needle)
    rim = B.cut(0.095 - np.abs(away - 0.955), 0.0)
    img = ORN.gilded(rng, img, ring, rim)
    groove = B.cut(0.016 - np.abs(away - 0.955), 0.0)
    return B.carve(img, np.maximum(rim - 0.5 * groove, 0.5 * needle), S, depth=3.0, light=0.6, occlusion=0.6), S


def chart(rng, W, H, *, paper=(222, 202, 158), ink=(104, 70, 52), sea=(140, 172, 176), frame=(120, 84, 56), S=2):
    """An old map: a coast, hills and woods in ink, a route in red, a wind rose."""
    w, h, yy, xx = sheet(W, H, S)
    img = B.daub(rng, np.broadcast_to(C.rgb(paper), (h, w, 3)).astype(np.float32), 4, 0.05, 4)
    f = B.cloud(rng, w, h, 2.4 if W > H else 2, 1.0, 5, 0.5)
    at = float(np.quantile(f, 0.42))
    img = B.over(img, sea, 0.75 * B.cut(-f, -at))
    size = np.maximum(np.hypot(np.roll(f, -1, 0) - np.roll(f, 1, 0), np.roll(f, -1, 1) - np.roll(f, 1, 1)) * 0.5, 1e-5)
    away = (f - at) / size / S
    for k, half in ((0.0, 0.55), (-2.2, 0.22), (-4.2, 0.16)):
        img = B.over(img, ink, 0.85 * B.cut(half - np.abs(np.clip(away - k, -4, 4)), 0.0))

    def signs(dr, ox, oy):
        if ox or oy:
            return
        lw = max(1, round(0.5 * S))
        for _ in range(W * H // 200):
            x, y = rng.uniform(12, W - 12), rng.uniform(12, H - 12)
            if f[int(y * S), int(x * S)] < at + 0.05:
                continue
            q = 3.6 * S
            if rng.random() < 0.5:
                dr.line([(x * S - q, y * S), (x * S, y * S - 1.3 * q), (x * S + q, y * S)], fill=255, width=lw)
                dr.line([(x * S, y * S - 1.3 * q), (x * S + 0.2 * q, y * S - 0.2 * q)], fill=255, width=lw)
            else:
                dr.ellipse([x * S - 0.5 * q, y * S - 1.3 * q, x * S + 0.5 * q, y * S - 0.3 * q], outline=255, width=lw)
                dr.line([(x * S, y * S - 0.3 * q), (x * S, y * S)], fill=255, width=lw)
        cx, cy, r = 0.82 * w, 0.80 * h, 0.10 * min(w, h)
        dr.polygon(HANG.star_points(cx, cy, r, 0.26 * r, 4), fill=255)
        dr.ellipse([cx - 0.7 * r, cy - 0.7 * r, cx + 0.7 * r, cy + 0.7 * r], outline=255, width=lw)
    img = B.over(img, ink, 0.85 * ORN.mask(w, h, signs))
    t = xx / w
    route = np.abs(yy / S - H * (0.70 - 0.42 * t + 0.09 * np.sin(t * 9.0)))
    img = B.over(img, (178, 52, 44), B.cut(0.7 - route, 0.0) * ((xx / S) % 7.0 < 4.2) * (t > 0.16) * (t < 0.74))
    folds = np.minimum(np.abs(xx / w - 0.5) * W, np.abs(yy / h - 0.5) * H)
    img = B.tone(img, -0.07 * B.cut(0.5 - folds, 0.0))
    return _frame(rng, img, S, W, H, frame, 5.0, gild=False), S


def rug(rng, W, H, *, field, border, figure, second, S=2):
    """A knotted rug: borders within borders, a stepped medallion, stars, fringes at both ends."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    img = np.broadcast_to(C.rgb(field), (h, w, 3)).astype(np.float32)
    gx, gy = np.floor(x / 2) * 2 + 1 - W / 2, np.floor(y / 2) * 2 + 1 - H / 2          # drawn on the knots
    for k, colour in ((1.0, border), (0.86, figure), (0.80, second), (0.56, figure), (0.50, border), (0.24, figure)):
        step = np.abs(gx) / (0.36 * W * k) + np.abs(gy) / (0.34 * H * k)
        img = B.over(img, colour, 0.92 * (step < 1.0))
    sx, sy = (gx + W) % 24 - 12, (gy + H) % 24 - 12
    outside = np.abs(gx) / (0.36 * W) + np.abs(gy) / (0.34 * H) > 1.16
    img = B.over(img, second, 0.9 * (np.abs(sx) + np.abs(sy) < 5) * outside)
    img = B.over(img, figure, 0.9 * (np.abs(sx) + np.abs(sy) < 2.2) * outside)
    e = np.minimum(np.minimum(x, W - x), np.minimum(y - 5, H - 5 - y))
    ke = np.floor(e / 2) * 2 + 1
    img = B.over(img, border, 0.95 * (ke < 14))
    along = np.where(np.minimum(x, W - x) < np.minimum(y, H - y), gy, gx)
    zig = np.abs(np.abs(along % 16 - 8) - 0.8 * (ke - 3)) < 1.9
    img = B.over(img, figure, 0.9 * (zig & (ke > 2) & (ke < 12)))
    img = B.over(img, second, 0.9 * ((ke == 13) | (ke == 1)))
    img = B.tone(img, -0.09 * (((x % 2) < 0.5) | ((y % 2) < 0.5)))
    img = B.daub(rng, img, 4, 0.05, 3)
    thread = B.tone(np.broadcast_to(C.rgb((222, 206, 170)), img.shape), -0.45 * ((x % 3.0) < 1.0))
    return C.lerp(img, thread, ((y < 5) | (y > H - 5)).astype(np.float32)[..., None]), S


# ---- Windows ----

def rose_window(rng, W, H, *, palette, stone, petals=12, S=2):
    """A round window: tracery of petals round an eye, in a moulded ring of stone (fullbright)."""
    w, h, yy, xx = sheet(W, H, S)
    r = np.hypot(xx - w / 2, yy - h / 2) / (0.5 * w)
    a = np.arctan2(yy - h / 2, xx - w / 2) / (2 * np.pi)
    lobe = np.abs((a * petals) % 1.0 - 0.5)
    outer = np.abs((a * petals + 0.5) % 1.0 - 0.5)
    gap = np.minimum(np.abs(r - 0.20), np.abs(r - 0.80))
    spoke = np.where((r > 0.20) & (r < 0.62), (0.5 - lobe) * r * 2 * np.pi / petals, 9.0)
    arch = np.abs(np.hypot((outer * r * 2 * np.pi / petals), r - 0.62) - 0.14)
    arch = np.where((r > 0.60) & (r < 0.80), arch, 9.0)
    gap = np.minimum(np.minimum(gap, spoke), arch)
    inner = np.where(r < 0.20, 0, np.where((r < 0.62), 1 + np.floor(a * petals).astype(int) % petals,
                                           40 + np.floor(a * petals + 0.5).astype(int) % petals))
    inner = np.where(np.hypot(outer * r * 2 * np.pi / petals, r - 0.62) < 0.14, 80 + inner, inner)
    colours = np.stack([C.rgb(c) for c in palette])
    img = colours[(inner * 5 + inner // 40) % len(colours)] * (1.18 - 0.42 * r)[..., None]
    img = B.daub(rng, img, 7, 0.10, 3)
    pane = np.minimum(np.abs((r * 9.0) % 1.0 - 0.5) * 0.11, np.abs((a * petals * 2) % 1.0 - 0.5) * r * 0.5)
    img = B.over(img, (34, 26, 34), 0.8 * B.cut(0.008 - pane, 0.0) * (r > 0.20))
    img = B.over(img, (255, 248, 220), 0.55 * B.cut(0.085 - r, 0.0))
    m = np.maximum(B.cut(0.020 - gap, 0.0), B.cut(r, 0.80))
    height = np.where(r > 0.80, np.where(np.abs(r - 0.90) < 0.022, 0.5, 1.0), 0.8 * m).astype(np.float32)
    tracery = B.carve(B.stone(rng, w, h, stone), height, S, depth=2.6, light=0.65)
    return C.lerp(img, tracery, m[..., None]), S


def tall_window(rng, W, H, *, glass, deep, stone, lights=2, S=2):
    """A tall traceried window with lamplight or sky behind it: pointed lights under a quatrefoil (fullbright)."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    t = np.clip(y / H + 0.10 * B.steps(B.cloud(rng, w, h, 3, 1.0, 3), 3), 0, 1)
    img = C.ramp(np.round(t * 6) / 6, [(0.0, deep), (1.0, glass)])
    q = 9.0
    a, b = (x + y) / q, (x - y) / q
    pane = (np.floor(a) * 5 + np.floor(b) * 11).astype(int) % 23
    img = B.tone(img, per_id(rng, pane, -0.10, 0.08))
    lead = np.minimum(np.abs(a % 1.0 - 0.5), np.abs(b % 1.0 - 0.5)) * q
    img = B.over(img, (40, 34, 42), 0.85 * B.cut(0.45 - lead, 0.0))
    wide = (W - 12.0) / lights
    u = np.abs((x - 6.0) % wide - wide / 2)
    spring = 0.42 * H
    head = 1.28 * wide / 2 + wide / 2 - 2.4 - np.hypot(u + 1.28 * wide / 2, np.minimum(y - spring, 0.0))
    opening = np.minimum(np.where(y > spring, wide / 2 - 2.4 - u, head), H - 7.0 - y)
    big = W / 2 - 6.0
    outer = np.where(y > spring, big - np.abs(x - W / 2),
                     0.9 * big + big - np.hypot(np.abs(x - W / 2) + 0.9 * big, np.minimum(y - spring, 0.0)))
    dx, dy = np.abs(x - W / 2), np.abs(y - 0.235 * H)
    foil = np.maximum(0.090 * W - np.hypot(dx - 0.085 * W, dy), 0.090 * W - np.hypot(dx, dy - 0.085 * W))
    hole = np.maximum(np.minimum(opening, outer - 2.0), np.minimum(foil, outer - 2.0))
    m = B.cut(-hole, 0.0)
    frame = B.carve(B.stone(rng, w, h, stone), m, S, depth=2.4, light=0.65)
    return C.lerp(img, B.tone(frame, -0.25 * B.cut(-outer, 1.5)), m[..., None]), S


# ---- Doors ----

def panel_door(rng, W, H, *, stops, iron=(70, 66, 80), gild=None, leaves=2, S=2):
    """A framed door in one or two leaves: carved panels, strap hinges, ring handles."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    wide = W / leaves
    u = x % wide
    side = np.minimum(u, wide - u)
    img = B.wood(rng, w, h, stops, S)
    rows = max(2, round(H / wide / 0.9))
    v = (y / H * rows) % 1.0 * H / rows
    field = np.minimum(side - 5.5, np.minimum(v, H / rows - v) - 4.5)
    star = np.maximum(np.abs(u - wide / 2) / (wide / 2 - 8), np.abs(v - H / rows / 2) / (H / rows / 2 - 7))
    height = np.where(field > 3.0, 0.75, np.where(field > 0, 0.1, 0.9)).astype(np.float32)
    lozenge = np.abs(np.abs(u - wide / 2) / (wide / 2 - 9) + np.abs(v - H / rows / 2) / (H / rows / 2 - 8) - 0.8)
    height = np.where((lozenge < 0.06) & (star < 0.95) & (field > 3.0), 0.0, height)
    img = B.tone(img, -0.10 * ((field > 0) & (field < 3.0)))
    leaf = np.floor(x / wide)
    hinge_x = np.where(leaf % 2 == 0, u, wide - u) if leaves > 1 else u
    strap = np.zeros((h, w), np.float32)
    for at in (0.06, 0.94):
        reach = 0.62 * wide - 2.0 * np.abs(y - at * H)
        strap = np.maximum(strap, B.cut(np.minimum(2.6 - np.abs(y - at * H), reach - hinge_x), 0.0))
    ring = np.abs(np.hypot(wide - hinge_x - 7.0, y - 0.56 * H) - 3.6)
    metal_ = np.maximum(strap, B.cut(1.0 - ring, 0.0))
    img = ORN.gilded(rng, img, iron if gild is None else gild, metal_)
    seam = side < 0.5 if leaves > 1 else np.minimum(x, W - x) < 0.5
    img = B.carve(img, np.maximum(height, metal_), S, depth=2.0, light=0.5)
    return B.tone(img, -0.55 * seam), S


def portcullis(rng, W, H, *, iron=(74, 70, 84), pitch=21.34, S=2):
    """A lowered portcullis before the dark of a gate."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    back = B.daub(rng, np.broadcast_to(C.rgb((34, 30, 40)), (h, w, 3)).astype(np.float32), 4, 0.14, 4)
    u, v = np.abs(x % pitch - pitch / 2), np.abs(y % pitch - pitch / 2)
    spike = (H - y) * 0.42 - u
    upright = np.where(y > H - 12, np.minimum(3.0 - u, spike), 3.0 - u)
    level = np.where(y > H - 14, -1.0, 2.6 - v)
    rivet = B.cut(1.5 - np.hypot(u, v), 0.0) * (y < H - 14)
    m = np.maximum(B.cut(upright, 0.0), B.cut(level, 0.0))
    img = C.lerp(back, B.stone(rng, w, h, iron, 0.25), m[..., None])
    height = np.maximum(np.maximum(0.8 * B.cut(upright, 0.0), 0.5 * B.cut(level, 0.0)), rivet)
    return B.carve(img, height, S, depth=3.4, light=0.7, occlusion=0.8), S


def gears(rng, W, H, *, metal, ground, S=2):
    """A plate of clockwork: toothed wheels that mesh, on a dark ground."""
    w, h, yy, xx = sheet(W, H, S)
    img = B.stone(rng, w, h, ground, 0.3)
    height = np.zeros((h, w), np.float32)
    k = W / 128
    for cx, cy, r, teeth, spokes in ((40, 44, 30, 16, 5), (92, 72, 24, 13, 4), (44, 100, 21, 11, 4), (98, 26, 15, 8, 3),
                                     (94, 112, 13, 7, 3)):
        away = np.hypot(xx / S - cx * k, yy / S - cy * H / 128) / k
        a = np.arctan2(yy / S - cy * H / 128, xx / S - cx * k) / (2 * np.pi)
        tooth = 1.7 * np.clip(np.cos(a * teeth * 2 * np.pi) * 2.2, -1, 1)
        rim = np.minimum(r + tooth - away, away - 0.68 * r)
        spoke = np.minimum(0.11 * r - np.abs((a * spokes) % 1.0 - 0.5) * away * 2 * np.pi / spokes, 0.72 * r - away)
        body = np.maximum(np.maximum(rim, spoke), 0.24 * r - away)
        body = np.minimum(body, away - 0.08 * r)
        m = B.cut(body, 0.0)
        shade = np.roll(m, (round(2.4 * S), round(1.6 * S)), (0, 1))
        img = B.tone(img, -0.32 * shade * (1 - m))
        img = C.lerp(img, B.tone(B.metal(rng, w, h, metal), per_id(rng, np.zeros((1, 1), int), -0.12, 0.1)[0, 0]),
                     m[..., None])
        height = np.maximum(height * (1 - m), m * (0.55 + 0.08 * spokes))
    return B.carve(img, height, S, depth=2.6, light=0.6, occlusion=0.3), S


def shelf(rng, W, H, *, stops, rows=3, colours=((150, 74, 60), (92, 128, 132), (186, 150, 96), (110, 92, 130)),
          back=(58, 42, 40), S=2):
    """Shelves of jars, bottles and boxes."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    img = B.tone(B.wood(rng, w, h, [(0.0, back), (1.0, back)], S), -0.15)
    height = np.zeros((h, w), np.float32)
    row = H / rows
    for r in range(rows):
        foot, at = (r + 1) * row - 4.0, 3.0
        while at < W - 8:
            wide, tall = rng.uniform(7, 14), rng.uniform(0.45, 0.78) * row
            wide = min(wide, W - 3 - at)
            u, v = (x - at - wide / 2) / (wide / 2), (foot - y) / tall
            kind = int(rng.integers(3))
            half = 1.0 if kind == 0 else np.where(v < 0.62, 1.0 - 0.12 * (np.abs(v - 0.3) * 2) ** 2,
                                                  np.clip(1.0 - (v - 0.62) * 4.2, 0.42, 1.0))
            body = np.minimum((half - np.abs(u)) * wide / 2, np.minimum(v, 1 - v) * tall)
            colour = tuple(int(c * rng.uniform(0.85, 1.15)) for c in colours[int(rng.integers(len(colours)))])
            m = B.cut(body, 0.0)
            pot = B.tone(np.broadcast_to(C.rgb(colour), img.shape), 0.22 * B.cut(0.13 - np.abs(u + 0.45), 0.0)
                         - 0.22 * B.cut(u, 0.38) + (0.18 if kind == 2 else 0.0) * B.cut(0.10 - np.abs(v - 0.3), 0.0))
            pot = B.over(pot, (196, 160, 110), (kind != 0) * B.cut(v, 0.86))
            img = C.lerp(img, B.tone(pot, -0.5 * B.cut(0.5 - body, 0.0)), m[..., None])
            at += wide + rng.uniform(0.5, 3.0)
        board = (y > foot) & (y < foot + 4.0)
        plank_ = B.wood(rng, h, w, stops, S).transpose(1, 0, 2)
        img = np.where(board[..., None], plank_, img)
        height = np.maximum(height, board)
    side = np.minimum(x, W - x) < 3.0
    img = np.where(side[..., None], B.wood(rng, w, h, stops, S), img)
    return B.carve(img, np.maximum(height, side).astype(np.float32), S, depth=4.0, light=0.45, occlusion=0.7), S
