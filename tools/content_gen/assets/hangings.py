"""Pictures and cut-outs of the theme sets: floor medallions, rugs, tapestries, reliefs, lit windows, shields,
crystals, ivy, chains, nets, icicles, wrought iron. A picture is shown once on a panel, so it does not have to
tile."""

import math

import numpy as np
from PIL import Image, ImageDraw

from . import brushwork as B, common as C, noise as N
from .brushwork import carve, stone
from .mesh import spline
from .ornament import mask
from .paint import per_id, sheet


def _paint(img, m, colour, rng, amount=0.95):
    """Lay ``colour`` in brush patches over ``img`` where ``m``."""
    h, w = m.shape
    body = B.daub(rng, np.broadcast_to(C.rgb(colour), img.shape).astype(np.float32), 6, 0.07, 3, 1.2)
    return C.lerp(img, body, (amount * np.asarray(m, np.float32))[..., None])


def star_points(cx, cy, r0, r1, points, phase=0.0):
    """Polygon of a star with ``points`` tips of radius ``r0``."""
    out = []
    for i in range(points * 2):
        a = phase + math.pi * i / points - math.pi / 2
        r = r0 if i % 2 == 0 else r1
        out.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return out


def _emblem_tower(dr, x, y, r):
    """Ashford: a crenellated keep over a gate."""
    dr.rectangle([x - r * 0.5, y - r * 0.45, x + r * 0.5, y + r * 0.8], fill=255)
    for k in (-0.5, -0.1, 0.3):
        dr.rectangle([x + r * k, y - r * 0.75, x + r * (k + 0.2), y - r * 0.4], fill=255)
    dr.rectangle([x - r * 0.13, y + r * 0.3, x + r * 0.13, y + r * 0.8], fill=0)
    dr.ellipse([x - r * 0.13, y + r * 0.14, x + r * 0.13, y + r * 0.42], fill=0)
    for s in (-0.3, 0.3):
        dr.rectangle([x + r * (s - 0.05), y - r * 0.2, x + r * (s + 0.05), y + r * 0.1], fill=0)


def _emblem_tree(dr, x, y, r):
    """Mirewood: a bare tree with its roots."""
    dr.rectangle([x - r * 0.08, y - r * 0.4, x + r * 0.08, y + r * 0.5], fill=255)
    for s in (-1, 1):
        for y0, dx, dy in ((0.1, 0.62, -0.45), (-0.1, 0.45, -0.6), (-0.3, 0.2, -0.5)):
            dr.line([(x, y + r * y0), (x + s * r * dx, y + r * (y0 + dy))], fill=255, width=max(2, int(r * 0.09)))
            dr.line([(x + s * r * dx * 0.6, y + r * (y0 + dy * 0.6)), (x + s * r * (dx * 0.6 + 0.26),
                                                                       y + r * (y0 + dy * 0.6 - 0.02))],
                    fill=255, width=max(2, int(r * 0.06)))
        dr.line([(x, y + r * 0.45), (x + s * r * 0.5, y + r * 0.8)], fill=255, width=max(2, int(r * 0.08)))


def _emblem_star(dr, x, y, r):
    """Vel'Thar: an eight-pointed star in an orbit."""
    dr.polygon(star_points(x, y, r * 0.85, r * 0.26, 8), fill=255)
    dr.ellipse([x - r * 0.95, y - r * 0.38, x + r * 0.95, y + r * 0.38], outline=255, width=max(2, int(r * 0.06)))
    dr.ellipse([x + r * 0.62, y - r * 0.34, x + r * 0.84, y - r * 0.12], fill=255)


def _emblem_anvil(dr, x, y, r):
    """Emberforge: a hammer over an anvil."""
    dr.polygon([(x - r * 0.8, y + r * 0.05), (x + r * 0.55, y + r * 0.05), (x + r * 0.55, y + r * 0.3),
                (x + r * 0.22, y + r * 0.42), (x + r * 0.22, y + r * 0.6), (x + r * 0.45, y + r * 0.8),
                (x - r * 0.45, y + r * 0.8), (x - r * 0.22, y + r * 0.6), (x - r * 0.22, y + r * 0.42),
                (x - r * 0.4, y + r * 0.3)], fill=255)
    dr.rectangle([x - r * 0.32, y - r * 0.8, x + r * 0.32, y - r * 0.46], fill=255)
    dr.rectangle([x - r * 0.07, y - r * 0.5, x + r * 0.07, y - r * 0.05], fill=255)


def _emblem_ship(dr, x, y, r):
    """Frostmere: a ship under sail on three waves."""
    dr.polygon([(x - r * 0.75, y + r * 0.2), (x + r * 0.8, y + r * 0.2), (x + r * 0.5, y + r * 0.52),
                (x - r * 0.5, y + r * 0.52)], fill=255)
    dr.rectangle([x - r * 0.04, y - r * 0.85, x + r * 0.04, y + r * 0.2], fill=255)
    dr.polygon([(x + r * 0.08, y - r * 0.75), (x + r * 0.62, y + r * 0.08), (x + r * 0.08, y + r * 0.08)], fill=255)
    dr.polygon([(x - r * 0.08, y - r * 0.6), (x - r * 0.52, y + r * 0.08), (x - r * 0.08, y + r * 0.08)], fill=255)
    for k in (-0.5, 0.0, 0.5):
        dr.arc([x + r * (k - 0.26), y + r * 0.58, x + r * (k + 0.26), y + r * 0.88], 200, 340, fill=255,
               width=max(2, int(r * 0.07)))


def smooth_outline(points, steps=6):
    """A closed outline bent smoothly through its points."""
    return [tuple(p) for p in spline(points, steps, closed=True)]


def _emblem_flame(dr, cx, cy, r, fill=255, inner=0):
    """The Covenant's flame: one body with two licks, hollow round a drop."""
    body = [(0.0, -1.25), (0.22, -0.78), (0.62, -0.92), (0.50, -0.42), (0.86, 0.02), (0.74, 0.58), (0.34, 0.92),
            (0.0, 1.0), (-0.34, 0.92), (-0.74, 0.58), (-0.80, 0.0), (-0.44, -0.36), (-0.36, -0.76), (-0.12, -0.70)]
    drop = [(0.02, -0.34), (0.34, 0.20), (0.32, 0.56), (0.0, 0.78), (-0.32, 0.56), (-0.32, 0.22)]
    dr.polygon([(cx + r * x, cy + r * y) for x, y in smooth_outline(body)], fill=fill)
    dr.polygon([(cx + r * x, cy + r * y) for x, y in smooth_outline(drop)], fill=inner)


def _emblem_lantern(dr, cx, cy, r, fill=255, inner=0):
    """The Wardens' lantern: a ring, a cap, a cage with a burning star."""
    dr.ellipse([cx - 0.24 * r, cy - 1.30 * r, cx + 0.24 * r, cy - 0.82 * r], outline=fill,
               width=max(1, round(0.10 * r)))
    dr.polygon([(cx - 0.55 * r, cy - 0.52 * r), (cx, cy - 0.98 * r), (cx + 0.55 * r, cy - 0.52 * r)], fill=fill)
    dr.polygon([(cx - 0.52 * r, cy - 0.46 * r), (cx + 0.52 * r, cy - 0.46 * r), (cx + 0.66 * r, cy + 0.66 * r),
                (cx - 0.66 * r, cy + 0.66 * r)], fill=fill)
    dr.polygon([(cx - 0.36 * r, cy - 0.32 * r), (cx + 0.36 * r, cy - 0.32 * r), (cx + 0.46 * r, cy + 0.52 * r),
                (cx - 0.46 * r, cy + 0.52 * r)], fill=inner)
    dr.polygon(star_points(cx, cy + 0.12 * r, 0.40 * r, 0.14 * r, 4), fill=fill)
    dr.rectangle([cx - 0.74 * r, cy + 0.72 * r, cx + 0.74 * r, cy + 0.92 * r], fill=fill)


EMBLEMS = {"flame": _emblem_flame, "lantern": _emblem_lantern, "tower": _emblem_tower, "tree": _emblem_tree,
           "star": _emblem_star, "anvil": _emblem_anvil,
           "ship": _emblem_ship}


def medallion(rng, W, H, *, ground, ring, inlay, accent, emblem, rays=16, S=2):
    """A round floor inlay: rings, a ray wheel and the map's emblem, in cut stone or metal."""
    w, h, yy, xx = sheet(W, H, S)
    r = np.hypot(xx - w / 2, yy - h / 2) / (w / 2)
    ang = np.arctan2(yy - h / 2, xx - w / 2)
    img = stone(rng, w, h, ground)
    disc = C.smoothstep(0.965, 0.955, r)
    img = _paint(img, disc, ring, rng)
    wheel = ((ang * rays / (2 * math.pi)) % 1.0 < 0.5) & (r < 0.84) & (r > 0.5)
    img = _paint(img, wheel.astype(np.float32), inlay, rng, 0.8)
    img = _paint(img, C.smoothstep(0.5, 0.49, r), inlay, rng, 0.9)
    bands = ((np.abs(r - 0.9) < 0.028) | (np.abs(r - 0.5) < 0.018) | (np.abs(r - 0.84) < 0.009)).astype(np.float32)
    dots = np.zeros((h, w), np.float32)
    for i in range(rays):
        a = 2 * math.pi * (i + 0.5) / rays
        dots = np.maximum(dots, C.smoothstep(0.034, 0.026, np.hypot(xx - w / 2 - 0.9 * w / 2 * math.cos(a),
                                                                    yy - h / 2 - 0.9 * h / 2 * math.sin(a)) / (w / 2)))
    em = mask(w, h, lambda dr, ox, oy: EMBLEMS[emblem](dr, w / 2, h / 2, 0.42 * w / 2), wrap=False)
    img = _paint(img, np.maximum(bands, em), accent, rng)
    img = _paint(img, dots, ring, rng)
    joints = ((np.abs(np.sin(ang * rays / 2)) * r * w / 2 < 0.9 * S) & (r > 0.5) & (r < 0.84)) | \
        (np.abs(r - 0.965) < 0.006)
    img = B.tone(img, -0.42 * joints)
    img = B.daub(rng, img, 5, 0.05, 4)
    img = B.crack(rng, img, S, 7, 14, 0.3)
    return carve(img, np.maximum(bands, em) * 0.7, S, depth=1.6, light=0.45), S


def tapestry(rng, W, H, *, field, border, figure, second, emblem, S=2):
    """A hanging cloth: rod and rings at the top, borders, the emblem in a wreath over a sprig ground, a scene of hills
    below, folds and a fringe."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    img = np.broadcast_to(C.rgb(field), (h, w, 3)).astype(np.float32)
    lx, ly = x % 24 - 12, (y + 12 * (x // 24 % 2)) % 24 - 12
    sprig = np.maximum(2.4 - np.hypot(lx, ly), 1.1 - np.abs(np.hypot(lx, ly + 2) - 4.4) - 3.0 * (ly < 0))
    img = B.over(img, second, 0.85 * B.cut(sprig, 0.0))
    e = np.minimum(x, W - x)
    ridge = H * 0.74 + 5 * np.sin(2 * np.pi * x / W + 1.0) + 3 * np.sin(4 * np.pi * x / W)
    for k, (rise, amount) in enumerate(((0.0, 0.10), (13.0, -0.08), (25.0, -0.24))):
        hill = y - ridge - rise - (4.0 * np.sin(2 * np.pi * x / W * (k + 1) + 2.0 * k) if k else 0.0)
        img = C.lerp(img, B.tone(np.broadcast_to(C.rgb(second), img.shape), amount), B.cut(hill, 0.0)[..., None])
        img = B.over(img, figure, 0.7 * B.cut(0.45 - np.abs(hill), 0.0))
    away = np.hypot(x - W / 2, y - 0.42 * H)
    wreath = W * 0.345
    leaves = np.abs((np.arctan2(y - 0.42 * H, x - W / 2) * 14 / np.pi) % 1.0 - 0.5)
    img = B.over(img, border, B.cut(wreath + 3.5 - away, 0.0))
    img = B.over(img, figure, B.cut(2.6 - 4.2 * leaves - np.abs(away - wreath), 0.0))
    em = mask(w, h, lambda dr, ox, oy: EMBLEMS[emblem](dr, w / 2, h * 0.42, w * 0.25), wrap=False)
    img = _paint(img, em, figure, rng)
    side = np.maximum(np.maximum(9.0 - e, 20.0 - y), y - (H - 24.0))
    img = B.over(img, border, B.cut(side, 0.0))
    img = B.over(img, figure, B.cut(0.9 - np.abs(side + 1.0), 0.0))
    zig = np.abs(np.abs(x % 10 - 5) + np.abs(y % 10 - 5) - 5.0)
    img = B.over(img, second, B.cut(0.8 - zig, 0.0) * (side > 1.5))
    phase = x / 21.0 + 0.4 * B.cloud(rng, w, h, 2, 0.3, 3)
    wave = (np.sin(2 * np.pi * phase) + 0.4 * np.sin(4 * np.pi * phase + 1.0)) * (0.35 + 0.65 * y / H)
    img = B.tone(img, 0.13 * B.cut(wave, 0.55) - 0.15 * B.cut(-wave, 0.42) - 0.12 * B.cut(-wave, 0.85))
    strand = (x % 2.0) < 1.35
    img = C.lerp(img, B.tone(np.broadcast_to(C.rgb(figure), img.shape), -0.55 * (~strand)),
                 B.cut(y, H - 7.0)[..., None])
    rod = B.tone(np.broadcast_to(C.rgb((112, 80, 54)), img.shape), 0.3 * (y < 2.2) - 0.35 * (y > 3.8))
    return C.lerp(img, rod, B.cut(5.0 - y, 0.0)[..., None]), S


def _figure_robed(dr, w, h):
    """A robed figure with a staff: hood, shoulders, robe, book."""
    cx = w * 0.5
    dr.polygon([(cx - w * 0.16, h * 0.30), (cx + w * 0.16, h * 0.30), (cx + w * 0.22, h * 0.88),
                (cx - w * 0.22, h * 0.88)], fill=190)
    dr.ellipse([cx - w * 0.17, h * 0.26, cx + w * 0.17, h * 0.42], fill=200)
    dr.polygon([(cx, h * 0.10), (cx + w * 0.12, h * 0.20), (cx + w * 0.10, h * 0.31), (cx - w * 0.10, h * 0.31),
                (cx - w * 0.12, h * 0.20)], fill=225)
    dr.ellipse([cx - w * 0.055, h * 0.17, cx + w * 0.055, h * 0.27], fill=120)
    dr.line([(cx + w * 0.27, h * 0.14), (cx + w * 0.27, h * 0.88)], fill=240, width=int(w * 0.045))
    dr.ellipse([cx + w * 0.21, h * 0.09, cx + w * 0.33, h * 0.16], fill=255)
    dr.rectangle([cx - w * 0.15, h * 0.44, cx + w * 0.05, h * 0.54], fill=250)
    for k in (-0.1, 0.0, 0.1):
        dr.line([(cx + w * k, h * 0.58), (cx + w * k * 1.6, h * 0.87)], fill=120, width=max(1, int(w * 0.018)))


def _figure_king(dr, w, h):
    """A dwarf king: crown, long beard, hands on a hammer."""
    cx = w * 0.5
    dr.polygon([(cx - w * 0.29, h * 0.34), (cx + w * 0.29, h * 0.34), (cx + w * 0.25, h * 0.88),
                (cx - w * 0.25, h * 0.88)], fill=185)
    dr.rectangle([cx - w * 0.13, h * 0.17, cx + w * 0.13, h * 0.34], fill=215)
    dr.polygon([(cx - w * 0.16, h * 0.18), (cx - w * 0.16, h * 0.10), (cx - w * 0.07, h * 0.14), (cx, h * 0.08),
                (cx + w * 0.07, h * 0.14), (cx + w * 0.16, h * 0.10), (cx + w * 0.16, h * 0.18)], fill=255)
    dr.polygon([(cx - w * 0.15, h * 0.26), (cx + w * 0.15, h * 0.26), (cx + w * 0.06, h * 0.56), (cx, h * 0.62),
                (cx - w * 0.06, h * 0.56)], fill=245)
    for s in (-1, 1):
        dr.rectangle([cx + s * w * 0.07 - w * 0.02, h * 0.215, cx + s * w * 0.07 + w * 0.02, h * 0.235], fill=60)
    dr.rectangle([cx - w * 0.03, h * 0.60, cx + w * 0.03, h * 0.88], fill=235)
    dr.rectangle([cx - w * 0.14, h * 0.78, cx + w * 0.14, h * 0.88], fill=255)


def _figure_mermaid(dr, w, h):
    """A figurehead: a crowned figure rising from a curled tail."""
    cx = w * 0.5
    dr.ellipse([cx - w * 0.09, h * 0.13, cx + w * 0.09, h * 0.24], fill=230)
    dr.polygon(star_points(cx, h * 0.12, w * 0.12, w * 0.05, 5), fill=255)
    dr.polygon([(cx - w * 0.17, h * 0.27), (cx + w * 0.17, h * 0.27), (cx + w * 0.10, h * 0.50),
                (cx - w * 0.10, h * 0.50)], fill=205)
    dr.line([(cx - w * 0.16, h * 0.28), (cx - w * 0.29, h * 0.42), (cx - w * 0.2, h * 0.5)], fill=215,
            width=int(w * 0.05))
    dr.line([(cx + w * 0.16, h * 0.28), (cx + w * 0.30, h * 0.18)], fill=215, width=int(w * 0.05))
    dr.polygon([(cx - w * 0.11, h * 0.48), (cx + w * 0.11, h * 0.48), (cx + w * 0.05, h * 0.74),
                (cx - w * 0.03, h * 0.74)], fill=195)
    dr.arc([cx - w * 0.02, h * 0.62, cx + w * 0.26, h * 0.84], 60, 240, fill=215, width=int(w * 0.07))
    dr.polygon([(cx + w * 0.16, h * 0.76), (cx + w * 0.32, h * 0.70), (cx + w * 0.27, h * 0.80),
                (cx + w * 0.34, h * 0.88)], fill=235)


FIGURES = {"robed": _figure_robed, "king": _figure_king, "mermaid": _figure_mermaid}


def relief(rng, W, H, *, base, figure, moss=None, gild=None, S=2):
    """A niche with a carved figure under a round arch, on a plinth."""
    w, h, yy, xx = sheet(W, H, S)
    fig = mask(w, h, lambda dr, ox, oy: FIGURES[figure](dr, w, h), wrap=False)
    fig = N.blur_clamp(fig, 1.4 * S)
    inside = (np.abs(xx - w / 2) < w * 0.40) & (yy > h * 0.40) | (np.hypot((xx - w / 2) / (w * 0.40),
                                                                           (yy - h * 0.40) / (h * 0.36)) < 1.0)
    inside &= yy < h * 0.90
    height = np.where(inside, 0.0, 1.0).astype(np.float32)
    e = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy)) / S
    height -= 0.35 * ((e > 4) & (e < 6.5)) * (~inside)
    img = stone(rng, w, h, base)
    img[inside] *= 0.62
    near = np.round(fig * 5.0) / 5.0                                 # nearer parts catch more light, in steps
    body = stone(rng, w, h, base) * (0.42 + 0.72 * near)[..., None]
    img = C.lerp(img, body, C.smoothstep(0.15, 0.4, fig)[..., None])
    img = carve(img, np.maximum(height, fig * 0.95), S, depth=4.5, light=0.6, occlusion=0.6)
    if gild is not None:
        img = _paint(img, C.smoothstep(0.93, 1.0, fig), gild, rng, 0.8)
    if moss:
        img = B.growth(rng, img, S, moss, yy / h, 0.4)
    return np.clip(img, 0, 1), S


def lit_window(rng, W, H, *, glass=(255, 196, 110), deep=(196, 110, 44), lead=(44, 36, 30), arched=True, S=2):
    """A window with lamplight behind lozenge panes (fullbright accent)."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    away = np.hypot((x - W / 2) / (W * 0.46),
                    (y - H * 0.60) / (H * 0.44)) + 0.20 * (B.cloud(rng, w, h, 4, 1.0, 3) - 0.5)
    glow = np.round(np.clip(1.25 - away, 0.0, 1.0) * 5.0) / 5.0
    img = C.lerp(np.broadcast_to(C.rgb(deep), (h, w, 3)), C.rgb(glass), glow[..., None])
    img = B.over(img, (255, 246, 206), 0.8 * B.cut(0.34 - away, 0.0))
    q = 13.0
    a, b = (x + 0.62 * y) / q, (x - 0.62 * y) / q
    pane = (np.floor(a) * 5 + np.floor(b) * 11).astype(int) % 23
    img = B.tone(img, per_id(rng, pane, -0.12, 0.08))
    came = np.minimum(np.abs(a % 1.0 - 0.5), np.abs(b % 1.0 - 0.5)) * q
    img = B.tone(img, 0.18 * B.cut(2.0 - came, 0.0))
    img = B.over(img, lead, B.cut(0.8 - came, 0.0))
    edge = np.minimum(np.minimum(x, W - x) - 5.0, np.minimum(y, H - y) - 5.0)
    if arched:                                                                  # a pointed arch
        reach = np.hypot(np.abs(x - W / 2) + 0.36 * W, y - 0.62 * W)
        edge = np.where(y < 0.62 * W, np.minimum(edge, 0.80 * W - reach), edge)
    bars = np.minimum(np.abs(x - W / 2) - 2.0, np.abs(y - H * 0.52) - 2.0)
    m = B.cut(-np.minimum(edge, bars), 0.0)
    frame = carve(stone(rng, w, h, tuple(min(255, int(c * 1.6)) for c in lead)), m, S, depth=1.8, light=0.7)
    return C.lerp(img, frame, m[..., None]), S


def crystal(rng, W, H, *, deep, glow, core, S=2):
    """Facets of a glowing crystal (fullbright accent): flat planes, each with a paler half, and bright edges."""
    w, h, yy, xx = sheet(W, H, S)
    f1, f2, ids = N.worley(rng, h, w, 4, 3, 0.9)
    split = np.sin(per_id(rng, ids, 0, 6.3)) * xx + np.cos(per_id(rng, ids, 0, 6.3)) * yy
    half = (split / S + per_id(rng, ids, 0, 40)) % 40.0 < 20.0
    t = np.round(per_id(rng, ids, 0.0, 0.78) * 5) / 5 + 0.12 * half
    img = C.ramp(np.clip(t, 0, 1), [(0.0, deep), (0.6, glow), (1.0, core)])
    gap = (f2 - f1) * 0.5 / S
    img = B.over(img, core, 0.45 * B.cut(2.0 - gap, 0.0) * B.cut(B.facing(gap)[0], 0.2))
    return B.over(img, core, B.cut(0.5 - gap, 0.0)), S


def _leaf(cx, cy, size, a):
    """The outline of a pointed leaf with two shoulders, and its midrib, turned to angle a."""
    shape = [(0.0, -1.0), (0.42, -0.42), (0.95, -0.30), (0.62, 0.22), (0.30, 0.62), (0.0, 0.80), (-0.30, 0.62),
             (-0.62, 0.22), (-0.95, -0.30), (-0.42, -0.42)]
    c, s = math.cos(a), math.sin(a)
    return [(cx + size * (c * x - s * y), cy + size * (s * x + c * y)) for x, y in shape]


def ivy(rng, W, H, *, leaf, dark, bare=0.45, S=2):
    """Climbing leaves that hang from the top edge: thick above, thinning to single trails below, each leaf with an
    outline and a lighter half. Tiles sideways."""
    w, h = W * S, H * S
    im = Image.new("RGB", (3 * w, h), dark)
    al = Image.new("L", (3 * w, h), 0)
    dr, da = ImageDraw.Draw(im), ImageDraw.Draw(al)
    pen = tuple(int(0.55 * c) for c in dark)
    leaves = []
    for _ in range(W // 7):
        x, y, length = rng.uniform(0, w), 0.0, rng.uniform(0.45, 1.0)
        while y < h * length:
            x1, y1 = x + rng.uniform(-5, 5) * S, y + rng.uniform(3.0, 5.4) * S
            for ox in (0, w, 2 * w):
                for d_, fill in ((dr, tuple(dark)), (da, 255)):
                    d_.line([(x + ox, y), (x1 + ox, y1)], fill=fill, width=max(1, round(0.7 * S)))
            leaves.append((x1, y1, rng.uniform(3.4, 6.0) * S * (1.0 - bare * y / h), rng.uniform(-1.0, 1.0) + math.pi,
                           rng.uniform(0.74, 1.16) * (1.06 - 0.28 * y / h)))
            x, y = x1, y1
    for i in rng.permutation(len(leaves)):
        x, y, size, a, light = leaves[i]
        base = tuple(min(255, int(c * light)) for c in leaf)
        pale = tuple(min(255, int(c * light * 1.24 + 8)) for c in leaf)
        for ox in (0, w, 2 * w):
            outline = _leaf(x + ox, y, size, a)
            da.polygon(_leaf(x + ox, y, size * 1.14, a), fill=255)
            dr.polygon(_leaf(x + ox, y, size * 1.14, a), fill=pen)
            dr.polygon(outline, fill=base)
            dr.polygon(outline[:6], fill=pale)
            dr.line([outline[0], outline[5]], fill=pen, width=max(1, round(0.25 * S)))
    crop = (w, 0, 2 * w, h)
    img = np.asarray(im.crop(crop), np.float32) / 255.0
    return img, S, (np.asarray(al.crop(crop), np.float32) / 255.0 > 0.5).astype(np.float32)


def icicles(rng, W, H, *, ice=(150, 190, 232), core=(232, 244, 255), S=2):
    """A row of icicles hanging from the top edge, each with a shaded side and a light. Tiles sideways."""
    w, h = W * S, H * S
    im = Image.new("RGB", (3 * w, h), ice)
    al = Image.new("L", (3 * w, h), 0)
    dr, da = ImageDraw.Draw(im), ImageDraw.Draw(al)
    shade, x = tuple(int(0.70 * c) for c in ice), 0.0
    drops = []
    while x < w:
        b = float(rng.uniform(3.0, 7.5)) * S
        drops.append((x, b, h * float(rng.uniform(0.35, 0.98))))
        x += b * 0.95
    for x, b, tip in sorted(drops, key=lambda d: d[2]):
        for ox in (0, w, 2 * w):
            q = ox + x
            da.polygon([(q - 0.66 * b, 0), (q + 0.66 * b, 0), (q + 0.05 * b, tip)], fill=255)
            dr.polygon([(q - 0.66 * b, 0), (q + 0.66 * b, 0), (q + 0.05 * b, tip)], fill=ice)
            dr.polygon([(q + 0.22 * b, 0), (q + 0.66 * b, 0), (q + 0.05 * b, tip)], fill=shade)
            dr.polygon([(q - 0.44 * b, 0), (q - 0.16 * b, 0), (q - 0.02 * b, 0.82 * tip)], fill=core)
    da.rectangle([0, 0, 3 * w, 3 * S], fill=255)
    dr.rectangle([0, 0, 3 * w, 3 * S], fill=core)
    crop = (w, 0, 2 * w, h)
    img = np.asarray(im.crop(crop), np.float32) / 255.0
    return img, S, (np.asarray(al.crop(crop), np.float32) / 255.0 > 0.5).astype(np.float32)
