"""Pictures and cut-outs of the theme sets: floor medallions, rugs, tapestries, reliefs, lit windows, shields,
crystals, ivy, chains, nets, icicles, wrought iron. A picture is shown once on a panel, so it does not have to
tile."""

import math

import numpy as np

from . import common as C, noise as N
from .ornament import carve, mask, stone
from .paint import sheet


def _paint(img, m, colour, rng, amount=0.95):
    """Lay ``colour`` with a little cloudiness over ``img`` where ``m``."""
    h, w = m.shape
    tone = 0.85 + 0.25 * N.fbm(rng, h, w, 6, 4)
    return C.lerp(img, C.rgb(colour) * tone[..., None], (amount * m)[..., None])


def _star(cx, cy, r0, r1, points, phase=0.0):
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
    dr.polygon(_star(x, y, r * 0.85, r * 0.26, 8), fill=255)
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


EMBLEMS = {"tower": _emblem_tower, "tree": _emblem_tree, "star": _emblem_star, "anvil": _emblem_anvil,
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
    img[joints] *= 0.55
    scuff = C.smoothstep(0.5, 0.9, N.fbm(rng, h, w, 5, 5))
    img *= (1.0 - 0.16 * scuff)[..., None]
    return carve(img, np.maximum(bands, em) * 0.7, S, depth=1.0, light=0.35), S


def tapestry(rng, W, H, *, field, border, figure, second, emblem, S=2):
    """A hanging cloth: rod and rings at the top, borders, the emblem over a sprig ground, a scene band below,
    folds and a fringe."""
    w, h, yy, xx = sheet(W, H, S)
    folds = np.sin(xx * 2 * np.pi / (32.0 * S) + 0.8 * N.spectral(rng, h, w, beta=2.6)) * (0.35 + 0.65 * yy / h)
    img = np.broadcast_to(C.rgb(field), (h, w, 3)).copy()
    e = np.minimum(xx, w - xx) / S
    y = yy / S
    sprig = ((np.abs((xx / S) % 24 - 12) + np.abs((yy / S + 12 * ((xx / S) // 24 % 2)) % 24 - 12)) < 2.6)
    img[sprig] = C.rgb(second)
    side = (e < 9) | (y < 20) | (y > H - 24)
    img[side] = C.rgb(border)
    line = ((e > 9) & (e < 11) & (y > 20) & (y < H - 24)) | (np.abs(y - 21) < 1.2) | (np.abs(y - (H - 25)) < 1.2)
    img[line] = C.rgb(figure)
    zig = side & (np.abs(((xx + yy) / S) % 10 - 5) < 1.0)
    img[zig] = C.rgb(second)
    em = mask(w, h, lambda dr, ox, oy: EMBLEMS[emblem](dr, w / 2, h * 0.42, w * 0.30), wrap=False)
    halo = np.clip(N.blur_wrap(em, 3.0 * S) * 2.2, 0, 1)
    img = C.lerp(img, C.rgb(border), (0.7 * halo)[..., None])
    img = _paint(img, em, figure, rng)
    hills = y > H * 0.74 + 5 * np.sin(xx / S / 17.0) + 3 * np.sin(xx / S / 7.0)
    scene = hills & (e > 11) & (y < H - 26)
    img[scene] = C.rgb(second) * 0.85
    img *= (0.88 + 0.12 * folds + 0.05 * N.fbm(rng, h, w, 18, 3))[..., None]
    fringe = y > H - 6
    img[fringe] = C.rgb(figure) * (0.6 + 0.4 * ((xx // (2 * S)) % 2))[fringe][..., None]
    rod = y < 5
    img[rod] = C.rgb((96, 72, 44)) * (0.7 + 0.5 * (1 - np.abs(y[rod] - 2) / 3))[..., None]
    return np.clip(img, 0, 1), S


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
    dr.polygon(_star(cx, h * 0.12, w * 0.12, w * 0.05, 5), fill=255)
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
    body = stone(rng, w, h, base) * (0.42 + 0.72 * fig)[..., None]  # nearer parts catch more light
    img = C.lerp(img, body, C.smoothstep(0.15, 0.4, fig)[..., None])
    img = carve(img, np.maximum(height, fig * 0.95), S, depth=4.5, light=0.6, occlusion=0.6)
    if gild is not None:
        img = _paint(img, C.smoothstep(0.93, 1.0, fig), gild, rng, 0.8)
    if moss:
        m = C.smoothstep(0.5, 0.8, N.fbm(rng, h, w, 4, 5)) * C.smoothstep(0.2, 0.9, yy / h)
        img = C.lerp(img, C.rgb(moss), (0.55 * m)[..., None])
    return np.clip(img, 0, 1), S


def lit_window(rng, W, H, *, glass=(255, 196, 110), deep=(196, 110, 44), lead=(44, 36, 30), arched=True, S=2):
    """A window with lamplight behind lozenge panes (fullbright accent)."""
    w, h, yy, xx = sheet(W, H, S)
    glow = np.exp(-(((xx - w / 2) / (w * 0.42)) ** 2 + ((yy - h * 0.62) / (h * 0.42)) ** 2))
    pane = N.worley(rng, h, w, 8, 4, 0.2)[2]
    img = C.lerp(np.broadcast_to(C.rgb(deep), (h, w, 3)), C.rgb(glass), glow[..., None])
    img = img * rng.uniform(0.86, 1.06, int(pane.max()) + 1).astype(np.float32)[pane][..., None]
    q = 13.0 * S
    came = (np.abs((xx + yy * 0.62) % q - q / 2) < 0.8 * S) | (np.abs((xx - yy * 0.62) % q - q / 2) < 0.8 * S)
    img[came] = C.rgb(lead) * 1.3
    frame = (np.minimum(xx, w - xx) < 5 * S) | (np.minimum(yy, h - yy) < 5 * S) | (np.abs(xx - w / 2) < 2.2 * S) \
        | (np.abs(yy - h * 0.52) < 2.2 * S)
    if arched:
        top = np.hypot(xx - w / 2, (yy - w * 0.5) * 0.9) > w * 0.44
        frame |= top & (yy < w * 0.5)
    img[frame] = C.rgb(lead) * (0.9 + 0.3 * N.fbm(rng, h, w, 8, 3)[frame])[..., None]
    return img, S


def crystal(rng, W, H, *, deep, glow, core, S=2):
    """Facets of a glowing crystal (fullbright accent)."""
    w, h = W * S, H * S
    f1, f2, cid = N.worley(rng, h, w, 5, 3, 0.9)
    t = rng.uniform(0.0, 1.0, int(cid.max()) + 1).astype(np.float32)[cid]
    img = C.ramp(np.clip(t * 0.75 + 0.25 * N.fbm(rng, h, w, 3, 4), 0, 1), [(0.0, deep), (0.6, glow), (1.0, core)])
    edge = np.exp(-(f2 - f1) / (1.1 * S))
    return C.lerp(img, C.rgb(core), (0.7 * edge)[..., None]), S


def ivy(rng, W, H, *, leaf, dark, bare=0.45, S=4):
    """Climbing leaves that hang from the top edge: thick above, thinning to single trails below. Tiles sideways."""
    w, h = W * S, H * S
    img = np.broadcast_to(C.rgb(dark), (h, w, 3)).copy()
    alpha = np.zeros((h, w), np.float32)
    trails = [(rng.uniform(0, w), rng.uniform(0.45, 1.0)) for _ in range(W // 7)]
    for x0, length in trails:
        x, y = x0, 0.0
        while y < h * length:
            size = rng.uniform(3.2, 5.6) * S * (1.0 - bare * y / h)
            shade = float(rng.uniform(0.7, 1.15))
            a = float(rng.uniform(0, math.pi))

            def one(dr, ox, oy, x=x, y=y, size=size, a=a):
                if oy:
                    return
                dr.polygon([(ox + x + size * math.cos(a + k * 2 * math.pi / 5) * (1.0 if k % 2 else 0.72),
                             y + size * math.sin(a + k * 2 * math.pi / 5)) for k in range(5)], fill=255)
            m = mask(w, h, one)
            img = np.where((m > 0.5)[..., None], C.rgb(leaf) * shade * (1.0 - 0.25 * (y / h)), img)
            alpha = np.maximum(alpha, m)
            x = (x + rng.uniform(-6, 6) * S) % w
            y += rng.uniform(2.6, 5.0) * S
    edge = N.blur_wrap(alpha, 1.0 * S)
    return img * (0.7 + 0.4 * edge)[..., None], S, (alpha > 0.5).astype(np.float32)


def icicles(rng, W, H, *, ice=(168, 202, 232), core=(222, 238, 250), S=4):
    """A row of icicles hanging from the top edge. Tiles sideways."""
    w, h = W * S, H * S

    def drops(dr, ox, oy):
        if oy:
            return
        r = np.random.default_rng(7)
        x = 0.0
        while x < w:
            b = float(r.uniform(3.0, 7.0)) * S
            dr.polygon([(ox + x - b * 0.65, 0), (ox + x + b * 0.65, 0), (ox + x + b * 0.05, h * float(r.uniform(
                0.35, 0.98)))], fill=255)
            x += b * 0.95
        dr.rectangle([ox, 0, ox + w, 3 * S], fill=255)
    m = mask(w, h, drops)
    t = np.clip(0.25 + 0.8 * N.spectral(rng, h, w, beta=2.0, aniso=(6.0, 1.0)) * 0.4 + 0.3 * m, 0, 1)
    return C.lerp(np.broadcast_to(C.rgb(ice), (h, w, 3)), C.rgb(core), t[..., None]), S, (m > 0.5).astype(np.float32)
