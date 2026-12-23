"""Pictures and cut-outs of the theme sets: floor medallions, rugs,
tapestries, reliefs with a figure, lit windows, shields and racks, crystals,
ivy, chains, nets, icicles and wrought iron.

A picture is shown once on a panel (``mapgen.prefabs`` ``decal`` /
``hanging`` / ``floor_inlay``), so it does not have to tile. A cut-out
returns ``(img, S, alpha)``: name its texture with the ``{`` prefix. All
painters return the image at ``S`` times the target size, like
:mod:`assets.theme_textures`, which registers them.
"""

from __future__ import annotations

import math

import numpy as np

from . import common as C
from . import noise as N
from .ornament import carve, mask, stone
from .paint import grid, planks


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


# ===========================================================================
# Emblems: one silhouette per map, used on medallions, rugs and tapestries
# ===========================================================================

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


# ===========================================================================
# Floor medallions, rugs
# ===========================================================================

def medallion(rng, W, H, *, ground, ring, inlay, accent, emblem, rays=16, S=2):
    """A round floor inlay: rings, a ray wheel and the map's emblem, in cut
    stone or metal. The corners take ``ground``."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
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


def rug(rng, W, H, *, field, border, figure, emblem=None, S=2):
    """A woven rug: two borders with a tooth pattern, a lattice of lozenges
    and the emblem in the middle."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    img = np.broadcast_to(C.rgb(field), (h, w, 3)).copy()
    e = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy)) / S
    along = np.where(np.minimum(xx, w - xx) < np.minimum(yy, h - yy), yy, xx) / S
    lattice = np.abs(((xx + yy) / S) % 32 - 16) + np.abs(((xx - yy) / S) % 32 - 16)
    img[(np.abs(((xx + yy) / S) % 32 - 16) < 1.1) | (np.abs(((xx - yy) / S) % 32 - 16) < 1.1)] *= 0.72
    img[lattice > 29.5] = C.rgb(figure)
    outer = e < 14
    img[outer] = C.rgb(border)
    img[outer & (np.abs(along % 12 - 6) < (e - 3) * 0.55) & (e > 3) & (e < 12)] = C.rgb(figure)
    img[(e > 14) & (e < 16)] = C.rgb(figure)
    img[(e > 18) & (e < 19.5)] = C.rgb(border)
    if emblem:
        r = min(w, h) * 0.24
        disc = C.smoothstep(r * 1.32, r * 1.28, np.hypot(xx - w / 2, yy - h / 2))
        img = _paint(img, disc, border, rng, 1.0)
        em = mask(w, h, lambda dr, ox, oy: EMBLEMS[emblem](dr, w / 2, h / 2, r), wrap=False)
        img = _paint(img, em, figure, rng)
    weave = 0.93 + 0.07 * np.sin(xx * np.pi / S) * np.sin(yy * np.pi / S)
    wear = C.smoothstep(0.55, 0.9, N.fbm(rng, h, w, 4, 5))
    img = C.lerp(img * weave[..., None], C.rgb((120, 108, 92)), (0.3 * wear)[..., None])
    fringe = (np.minimum(yy, h - yy) / S < 4) & ((xx // (1.5 * S)) % 2 == 0)
    img[fringe] = C.rgb((186, 172, 140)) * 0.9
    return img, S


# ===========================================================================
# Wall hangings and reliefs
# ===========================================================================

def tapestry(rng, W, H, *, field, border, figure, second, emblem, S=2):
    """A hanging cloth: rod and rings at the top, borders, the emblem over a
    sprig ground, a scene band below, folds and a fringe."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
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


def _figure_robed(dr, w, h, S):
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


def _figure_king(dr, w, h, S):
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


def _figure_mermaid(dr, w, h, S):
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
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    fig = mask(w, h, lambda dr, ox, oy: FIGURES[figure](dr, w, h, S), wrap=False)
    fig = N.blur_clamp(fig, 1.4 * S)
    inside = (np.abs(xx - w / 2) < w * 0.40) & (yy > h * 0.40) | (np.hypot((xx - w / 2) / (w * 0.40),
                                                                           (yy - h * 0.40) / (h * 0.36)) < 1.0)
    inside &= yy < h * 0.90
    height = np.where(inside, 0.0, 1.0).astype(np.float32)
    e = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy)) / S
    height -= 0.35 * ((e > 4) & (e < 6.5)) * (~inside)
    img = stone(rng, w, h, base)
    img[inside] *= 0.62
    body = stone(rng, w, h, base) * (0.42 + 0.72 * fig)[..., None]     # nearer parts catch more light
    img = C.lerp(img, body, C.smoothstep(0.15, 0.4, fig)[..., None])
    img = carve(img, np.maximum(height, fig * 0.95), S, depth=4.5, light=0.6, occlusion=0.6)
    if gild is not None:
        img = _paint(img, C.smoothstep(0.93, 1.0, fig), gild, rng, 0.8)
    if moss:
        m = C.smoothstep(0.5, 0.8, N.fbm(rng, h, w, 4, 5)) * C.smoothstep(0.2, 0.9, yy / h)
        img = C.lerp(img, C.rgb(moss), (0.55 * m)[..., None])
    return np.clip(img, 0, 1), S


def shield(rng, W, H, *, field, second, rim, emblem, S=4):
    """A round shield painted per pale with the emblem (a cut-out disc)."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    r = np.hypot(xx - w / 2, yy - h / 2) / (w / 2)
    img = np.empty((h, w, 3), np.float32)
    img[xx < w / 2] = C.rgb(field)
    img[xx >= w / 2] = C.rgb(second)
    em = mask(w, h, lambda dr, ox, oy: EMBLEMS[emblem](dr, w / 2, h / 2, w * 0.3), wrap=False)
    img = _paint(img, em, rim, rng)
    band = (r > 0.80).astype(np.float32)
    img = _paint(img, band, rim, rng, 1.0)
    ang = np.arctan2(yy - h / 2, xx - w / 2)
    stud = (np.abs(r - 0.87) < 0.04) & (np.abs(((ang * 12 / (2 * math.pi)) % 1.0) - 0.5) < 0.09)
    img[stud] = C.rgb(rim) * 1.35
    dome = np.sqrt(np.clip(1.0 - r * r, 0.0, 1.0))
    img *= (0.72 + 0.4 * dome)[..., None]
    img = np.clip(carve(img, np.maximum(band, 0.6 * em), S, depth=1.6, light=0.5), 0, 1)
    return img, S, (r < 0.96).astype(np.float32)


def weapon_rack(rng, W, H, *, wood, steel=(150, 154, 160), grip=(96, 62, 40), S=2):
    """Boards with staves, swords and axes held by two rails (a prop face)."""
    w, h = W * S, H * S
    img, _ = planks(rng, W, H, stops=wood, plank=W // 4, vertical=True, nails=False, S=S, quiet=False)
    img = img * 0.62
    n = max(4, W // 18)

    def arms(dr, kind):
        for i in range(n):
            x = w * (i + 0.5) / n
            k = i % 3
            if kind == "steel":
                if k == 0:
                    dr.polygon([(x - 3 * S, h * 0.30), (x, h * 0.08), (x + 3 * S, h * 0.30), (x + 2.4 * S, h * 0.72),
                                (x - 2.4 * S, h * 0.72)], fill=255)
                elif k == 1:
                    dr.pieslice([x - 9 * S, h * 0.10, x + 9 * S, h * 0.34], 290, 430, fill=255)
                    dr.pieslice([x - 9 * S, h * 0.10, x + 9 * S, h * 0.34], 110, 250, fill=255)
                else:
                    dr.polygon([(x - 4 * S, h * 0.24), (x, h * 0.06), (x + 4 * S, h * 0.24)], fill=255)
            else:
                if k == 0:
                    dr.rectangle([x - 6 * S, h * 0.71, x + 6 * S, h * 0.735], fill=255)
                    dr.rectangle([x - 1.6 * S, h * 0.735, x + 1.6 * S, h * 0.88], fill=255)
                else:
                    dr.rectangle([x - 1.6 * S, h * (0.12 if k == 1 else 0.22), x + 1.6 * S, h * 0.92], fill=255)

    shafts = mask(w, h, lambda dr, ox, oy: arms(dr, "grip"), wrap=False)
    blades = mask(w, h, lambda dr, ox, oy: arms(dr, "steel"), wrap=False)
    img = _paint(img, shafts, grip, rng, 1.0)
    img = _paint(img, blades, steel, rng, 1.0)
    yy, xx = grid(h, w)
    rail = ((np.abs(yy / h - 0.45) < 0.028) | (np.abs(yy / h - 0.80) < 0.028)
            | (np.minimum(yy, h - yy) < 4 * S) | (np.minimum(xx, w - xx) < 4 * S)).astype(np.float32)
    img = C.lerp(img, planks(rng, W, H, stops=wood, plank=16, nails=False, S=S, quiet=False)[0], rail[..., None])
    return carve(img, np.maximum(np.maximum(shafts, blades) * 0.7, rail), S, depth=3.0, light=0.5, occlusion=0.8), S


def chart(rng, W, H, *, paper=(204, 184, 140), ink=(84, 62, 44), sea=(150, 160, 146), S=2):
    """A sea chart pinned to a board: coasts, soundings, a compass rose."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    land = N.fbm(rng, h, w, 2, 6)
    img = C.lerp(np.broadcast_to(C.rgb(paper), (h, w, 3)), C.rgb(sea), (0.65 * (land < 0.52))[..., None])
    img = img * (0.92 + 0.12 * N.fbm(rng, h, w, 6, 4))[..., None]
    img[np.abs(land - 0.52) < 0.006] = C.rgb(ink)
    img[(np.abs(land - 0.47) < 0.002)] = C.rgb(ink) * 1.7
    rose = mask(w, h, lambda dr, ox, oy: [
        dr.polygon(_star(w * 0.72, h * 0.72, w * 0.16, w * 0.03, 4), fill=255),
        dr.polygon(_star(w * 0.72, h * 0.72, w * 0.10, w * 0.03, 4, math.pi / 4), fill=180),
        dr.ellipse([w * 0.60, h * 0.60, w * 0.84, h * 0.84], outline=220, width=max(1, S)),
        dr.line([(w * 0.1, h * 0.85), (w * 0.35, h * 0.55), (w * 0.5, h * 0.5), (w * 0.62, h * 0.2)], fill=200,
                width=S)], wrap=False)
    img = C.lerp(img, C.rgb((130, 42, 34)), (0.85 * rose)[..., None])
    e = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy)) / S
    img[(e > 7) & (e < 8.5)] = C.rgb(ink)
    img[e < 3] = C.rgb((78, 56, 36))
    return img, S


# ===========================================================================
# Lit accents
# ===========================================================================

def lit_window(rng, W, H, *, glass=(255, 196, 110), deep=(196, 110, 44), lead=(44, 36, 30), arched=True, S=2):
    """A window with lamplight behind lozenge panes (fullbright accent)."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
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


# ===========================================================================
# Cut-outs (alpha-tested)
# ===========================================================================

def ivy(rng, W, H, *, leaf, dark, bare=0.45, S=4):
    """Climbing leaves that hang from the top edge: thick above, thinning to
    single trails below. Tiles sideways."""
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


def chain(rng, W, H, *, metal=(98, 94, 90), S=8):
    """A hanging chain of alternating round and edge-on links."""
    w, h = W * S, H * S
    pitch = h / max(2, 2 * round(H / 24))

    def links(dr, ox, oy):
        if ox:
            return
        for i in range(int(h / pitch)):
            y = oy + (i + 0.5) * pitch
            if i % 2 == 0:
                dr.ellipse([w * 0.18, y - pitch * 0.72, w * 0.82, y + pitch * 0.72], outline=255, width=int(w * 0.18))
            else:
                dr.rectangle([w * 0.40, y - pitch * 0.72, w * 0.60, y + pitch * 0.72], fill=235)

    m = mask(w, h, links)
    img = stone(rng, w, h, metal, 0.4)
    return carve(img, m, S, depth=1.4, light=0.7), S, (m > 0.4).astype(np.float32)


def web(rng, W, H, *, silk=(176, 176, 172), S=4):
    """A cobweb filling the upper left corner."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    r = np.hypot(xx, yy) / S
    ang = np.arctan2(yy, xx) / (math.pi / 2)
    sag = 0.86 + 0.14 * np.abs(np.cos(ang * math.pi * 6))
    rings = np.abs((r / sag) % 9.0 - 4.5) < 0.55
    spokes = np.abs((ang * 6) % 1.0 - 0.5) > 0.5 - 0.62 / np.maximum(r * math.pi / 12, 0.62)
    m = (rings | spokes) & (r < W * (0.80 + 0.18 * np.cos(ang * math.pi * 12)))
    img = np.broadcast_to(C.rgb(silk), (h, w, 3)) * 0.95
    return img, S, m.astype(np.float32)


def wrought_iron(rng, W, H, *, metal=(74, 72, 74), gild=None, scroll=True, S=4):
    """A wrought-iron grille: bars, two rails, C scrolls and spear heads."""
    w, h = W * S, H * S
    pitch = w / 4

    def bars(dr, ox, oy):
        if oy:
            return
        lw = int(2.2 * S)
        for i in range(4):
            x = ox + (i + 0.5) * pitch
            dr.line([(x, h * 0.10), (x, h)], fill=255, width=lw)
            dr.polygon([(x, 0), (x + 3.4 * S, h * 0.08), (x, h * 0.15), (x - 3.4 * S, h * 0.08)], fill=255)
            if scroll:
                for s in (-1, 1):
                    dr.arc([x + s * pitch * 0.25 - pitch * 0.25, h * 0.40, x + s * pitch * 0.25 + pitch * 0.25,
                            h * 0.40 + pitch * 0.5], 0, 360, fill=250, width=max(1, int(1.4 * S)))
        for y in (0.20, 0.34, 0.92):
            dr.rectangle([ox, h * y, ox + w, h * y + 2.4 * S], fill=255)

    m = mask(w, h, bars)
    img = stone(rng, w, h, metal, 0.35)
    if gild is not None:
        img[: int(h * 0.16)] = C.rgb(gild)
    return carve(img, m, S, depth=1.2, light=0.6), S, (m > 0.45).astype(np.float32)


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


def net(rng, W, H, *, rope=(136, 120, 90), cork=(168, 118, 72), S=4):
    """A fishing net with cork floats along the top. Tiles sideways."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    q = 16.0 * S
    sag = 5.0 * S * np.sin(xx * 2 * np.pi / w)
    m = (np.abs((xx + yy + sag) % q - q / 2) < 0.85 * S) | (np.abs((xx - yy - sag) % q - q / 2) < 0.85 * S)
    top = np.abs(yy - 4 * S) < 1.4 * S
    fl = np.hypot((xx % (32 * S)) - 16 * S, (yy - 4 * S) * 0.9) < 4.4 * S
    img = stone(rng, w, h, rope, 0.4)
    img[fl] = C.rgb(cork)
    return img, S, (m | top | fl).astype(np.float32)
