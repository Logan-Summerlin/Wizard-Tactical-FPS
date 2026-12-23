"""Architectural ornament painters of the theme sets: large masonry, base
courses, carved friezes and panels, coffered ceilings, tiled and laid floors.

They complete the plain walls and floors of :mod:`assets.theme_textures`
(which registers them): a wall in three bands (base course, field, frieze),
a ceiling that is not a flat colour and a floor with a pattern.

The relief is painted, not modelled: a painter draws a height field (0..1)
and :func:`carve` shades it as if light fell from the upper left, so a flat
wall reads as cut stone at no geometry cost. Every painter returns
``(img, S)`` like those of theme_textures and tiles in both directions;
friezes and base courses tile sideways and are placed once vertically.
"""

from __future__ import annotations

import numpy as np
from PIL import Image, ImageDraw

from . import common as C
from . import noise as N
from .paint import calm, cracks, grid, per_id, pick, running_bond


# ===========================================================================
# Relief
# ===========================================================================

def mask(w, h, draw, wrap=True):
    """An L mask (0..1) drawn by ``draw(dr, ox, oy)``; with ``wrap`` the
    drawing repeats at the 9 periodic offsets, so shapes may cross an edge."""
    im = Image.new("L", (w, h), 0)
    dr = ImageDraw.Draw(im)
    for oy in (-h, 0, h) if wrap else (0,):
        for ox in (-w, 0, w) if wrap else (0,):
            draw(dr, ox, oy)
    return np.asarray(im, np.float32) / 255.0


def carve(img, height, S, depth=3.0, light=0.55, occlusion=0.35):
    """Shade ``img`` as a relief: ``height`` (0..1) is ``depth`` texels high,
    lit from the upper left; hollows next to high parts get darker."""
    soft = N.blur_wrap(height.astype(np.float32), 0.7 * S)
    gy = np.roll(soft, -1, 0) - np.roll(soft, 1, 0)
    gx = np.roll(soft, -1, 1) - np.roll(soft, 1, 1)
    slope = (0.6 * gx + 0.8 * gy) * 0.5 * depth * S
    hollow = np.clip(N.blur_wrap(soft, 3.0 * S) - soft, 0.0, 1.0)
    shade = 1.0 + light * np.clip(slope, -1.0, 1.0) - occlusion * hollow
    return img * shade[..., None]


def stone(rng, w, h, base, grain=0.18):
    """Worn stone of one colour: the ground friezes and panels are cut from."""
    surf = N.fbm(rng, h, w, 4, 6)
    img = C.rgb(base) * (1.0 - grain / 2 + grain * surf[..., None])
    spots = np.where(rng.random((h, w)) < 0.006, rng.uniform(-0.05, 0.02, (h, w)), 0.0)
    return img + spots[..., None].astype(np.float32)


def wood(rng, w, h, stops):
    """Plain wood without joints, the grain running down: panels, coffers."""
    grain = C.normalize01(N.spectral(rng, h, w, beta=1.6, aniso=(12.0, 1.0)) * 0.6
                          + N.spectral(rng, h, w, beta=2.4, aniso=(10.0, 1.0)) * 0.8)
    return C.ramp(np.clip(0.2 + 0.6 * grain, 0, 1), stops)


def _bands(h, S, edges):
    """Height profile of horizontal mouldings: ``edges`` lists
    ``(y0, y1, height)`` in texels from the top."""
    prof = np.zeros(h, np.float32)
    for y0, y1, z in edges:
        prof[int(y0 * S):int(y1 * S)] = z
    return prof


# ===========================================================================
# Walls
# ===========================================================================

def masonry(rng, W, H, *, palette, rows, widths, mortar, streaks=0.18, moss=None, frost=None, value=0.5,
            contrast=0.07, S=2):
    """Large wall of dressed blocks: courses of different heights (``rows``,
    summing to ``H``), a chisel margin round each block, tonal patches and
    weather streaks. Made at 256 so the repeat is hard to see."""
    if sum(rows) != H:
        raise ValueError(f"courses {rows} do not add up to {H}")
    w, h = W * S, H * S
    ids, dist = _courses(rng, w, h, rows, widths, S)
    d = dist / S + N.spectral(rng, h, w, beta=2.4) * 0.7
    surf = N.fbm(rng, h, w, 6, 6)
    img = pick(rng, ids, palette) * per_id(rng, ids, 0.9, 1.08)[..., None] * (0.86 + 0.26 * surf[..., None])
    img *= (0.94 + 0.12 * N.fbm(rng, h, w, 2, 3))[..., None]
    img *= (1.0 - 0.28 * cracks(rng, w, h, 7, 16, 3.0 * S, max(1, S // 2)))[..., None]
    run = C.normalize01(N.spectral(rng, h, w, beta=1.8, aniso=(9.0, 1.0)))
    img *= (1.0 - streaks * C.smoothstep(0.55, 0.95, run))[..., None]
    face = C.smoothstep(1.0, 3.4, d)
    img = carve(img, face, S, depth=2.4, light=0.4)
    if moss:
        m = C.smoothstep(0.5, 0.8, N.fbm(rng, h, w, 3, 4)) * np.exp(-np.clip(d - 1, 0, None) / 7.0)
        img = C.lerp(img, C.rgb(moss) * (0.8 + 0.4 * surf[..., None]), np.clip(0.75 * m, 0, 1)[..., None])
    if frost:
        m = C.smoothstep(0.5, 0.85, N.fbm(rng, h, w, 4, 5)) * (0.35 + 0.65 * np.exp(-np.clip(d, 0, None) / 6.0))
        img = C.lerp(img, C.rgb(frost), (0.55 * m)[..., None])
    grout = C.rgb(mortar) * (0.85 + 0.3 * N.fbm(rng, h, w, 9, 3)[..., None])
    return calm(C.lerp(grout, img, C.smoothstep(0.7, 1.5, d)[..., None]), value, contrast), S


def _courses(rng, w, h, rows, widths, S):
    """Like theme_textures.running_bond with a height per course."""
    ids = np.zeros((h, w), np.int32)
    dist = np.zeros((h, w), np.float32)
    y = first = 0
    for row in rows:
        rh = row * S
        i, d = running_bond(rng, w, rh, rh, widths, S)
        ids[y:y + rh], dist[y:y + rh] = i + first, d
        first += int(i.max()) + 1
        y += rh
    return ids, dist


def flaked(rng, W, H, *, coat, under, cover=0.62, value=0.58, contrast=0.075, S=2):
    """Plaster fallen off in patches: ``coat(rng, W, H)`` over
    ``under(rng, W, H)`` (both painters), with a lit broken edge."""
    top, s_top = coat(rng, W, H)
    low, s_low = under(rng, W, H)
    if s_top != S or s_low != S:
        raise ValueError("both layers must be painted at the same scale")
    w, h = W * S, H * S
    f = N.warp(N.fbm(rng, h, w, 3, 6), N.spectral(rng, h, w, beta=2.4) * 5 * S,
               N.spectral(rng, h, w, beta=2.4) * 5 * S)
    f = (np.argsort(np.argsort(f.ravel())) / f.size).reshape(f.shape).astype(np.float32)   # rank: exact coverage
    m = C.smoothstep(1.0 - cover - 0.004, 1.0 - cover + 0.004, f)
    img = C.lerp(low * 0.86, top, m[..., None])
    return calm(carve(img, m, S, depth=2.6, light=0.5, occlusion=0.5), value, contrast), S


def clapboard(rng, W, H, *, paint, wood, row=16, worn=0.35, value=0.5, contrast=0.07, S=2):
    """Overlapping painted boards; the paint is worn to the wood in places."""
    w, h = W * S, H * S
    yy = np.mgrid[0:h, 0:w][0].astype(np.float32) + 0.5
    r = (yy // (row * S)).astype(int)
    frac = (yy % (row * S)) / (row * S)
    grain = C.normalize01(N.spectral(rng, h, w, beta=1.6, aniso=(1.0, 14.0)))
    img = C.rgb(paint) * per_id(rng, r, 0.92, 1.06)[..., None] * (0.88 + 0.2 * grain[..., None])
    bare = C.smoothstep(1.0 - worn, 1.0, N.fbm(rng, h, w, 3, 5) * 0.7 + grain * 0.45)
    img = C.lerp(img, C.rgb(wood) * (0.75 + 0.4 * grain[..., None]), (0.8 * bare)[..., None])
    img *= (1.0 - 0.45 * np.exp(-frac * row / 1.6) + 0.10 * C.smoothstep(0.75, 1.0, frac))[..., None]
    return calm(img, value, contrast), S


# ===========================================================================
# Bands: base course and frieze
# ===========================================================================

def base_course(rng, W, H, *, base, block=64, dirt=0.3, inlay=None, value=0.46, contrast=0.09, S=2):
    """The foot of a wall: heavy chamfered blocks under a moulding, darker
    towards the floor. The texture is one band (its top is the band's top)."""
    w, h = W * S, H * S
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32) + 0.5
    lx = np.minimum(xx % (block * S), block * S - xx % (block * S)) / S
    top = 14
    ly = np.minimum(yy / S - top, H - yy / S)
    face = C.smoothstep(1.0, 6.0, np.minimum(lx, ly)) * (yy / S > top)
    prof = _bands(h, S, [(0, 4, 1.0), (4, 7, 0.55), (7, 11, 0.85), (11, 14, 0.2)])[:, None]
    ids = (xx // (block * S)).astype(int)
    img = stone(rng, w, h, base) * np.where(yy / S > top, per_id(rng, ids, 0.9, 1.06), 1.06)[..., None]
    img = carve(img, np.maximum(face * 0.8, prof), S, depth=4.0, light=0.55)
    if inlay is not None:
        band = (yy / S > 7) & (yy / S < 11)
        img[band] = C.lerp(img[band], C.rgb(inlay) * (0.8 + 0.3 * N.fbm(rng, h, w, 9, 3)[band][..., None]), 0.75)
    grime = C.smoothstep(0.45, 1.0, yy / h) * (0.6 + 0.6 * N.fbm(rng, h, w, 5, 4))
    return calm(img * (1.0 - dirt * grime)[..., None], value, contrast), S


def _motif_quatrefoil(dr, S, cx, cy, r):
    k = r * 0.5
    for dx, dy in ((k, 0), (-k, 0), (0, k), (0, -k)):
        dr.ellipse([cx + dx - k, cy + dy - k, cx + dx + k, cy + dy + k], fill=255)
    dr.ellipse([cx - k * 0.45, cy - k * 0.45, cx + k * 0.45, cy + k * 0.45], fill=90)
    dr.ellipse([cx - r * 1.12, cy - r * 1.12, cx + r * 1.12, cy + r * 1.12], outline=230, width=max(1, int(1.6 * S)))


def _motif_arches(dr, S, cx, cy, r):
    """A pointed blind arch with a trefoil head."""
    lw = max(1, int(2.0 * S))
    dr.arc([cx - r, cy - r * 0.9, cx + r * 1.0, cy + r * 1.5], 180, 360, fill=255, width=lw)
    dr.line([(cx - r + lw / 2, cy + r * 0.3), (cx - r + lw / 2, cy + r * 1.3)], fill=255, width=lw)
    dr.line([(cx + r - lw / 2, cy + r * 0.3), (cx + r - lw / 2, cy + r * 1.3)], fill=255, width=lw)
    for dx, dy in ((-0.42, 0.12), (0.42, 0.12), (0, -0.38)):
        q = r * 0.3
        dr.ellipse([cx + dx * r - q, cy + dy * r - q, cx + dx * r + q, cy + dy * r + q], outline=210,
                   width=max(1, lw // 2))


def _motif_meander(dr, S, cx, cy, r):
    lw = max(2, int(3.0 * S))
    x0, x1, y0, y1 = cx - r * 1.35, cx + r * 1.35, cy - r, cy + r
    pts = [(x0, y1), (x0, y0), (cx + r * 0.75, y0), (cx + r * 0.75, cy + r * 0.45), (cx - r * 0.35, cy + r * 0.45),
           (cx - r * 0.35, cy - r * 0.25), (cx + r * 0.2, cy - r * 0.25)]
    dr.line(pts, fill=255, width=lw)
    dr.line([(x0, y1), (x1, y1)], fill=255, width=lw)


def _motif_knot(dr, S, cx, cy, r):
    """Angular interlace: two nested diamonds crossed by a bar."""
    lw = max(2, int(2.6 * S))
    for k, tone in ((1.25, 255), (0.62, 220)):
        q = r * k
        dr.line([(cx - q, cy), (cx, cy - q * 0.8), (cx + q, cy), (cx, cy + q * 0.8), (cx - q, cy)], fill=tone, width=lw)
    dr.line([(cx - r * 1.6, cy - r * 0.8), (cx - r * 0.9, cy), (cx - r * 1.6, cy + r * 0.8)], fill=240, width=lw)
    dr.line([(cx + r * 1.6, cy - r * 0.8), (cx + r * 0.9, cy), (cx + r * 1.6, cy + r * 0.8)], fill=240, width=lw)
    dr.rectangle([cx - r * 0.16, cy - r * 0.16, cx + r * 0.16, cy + r * 0.16], fill=255)


def _motif_waves(dr, S, cx, cy, r):
    """Running dog: a breaking wave."""
    lw = max(2, int(2.6 * S))
    for k in (1.0, 0.55):
        dr.arc([cx - r * k, cy - r * k, cx + r * k, cy + r * k], 200 if k == 1.0 else 150, 470, fill=255, width=lw)
    dr.line([(cx - r * 1.6, cy + r), (cx + r * 1.6, cy + r)], fill=255, width=lw)
    dr.line([(cx + r * 0.2, cy + r), (cx + r * 1.6, cy + r * 0.55)], fill=230, width=lw)


FRIEZE_MOTIFS = {"quatrefoil": _motif_quatrefoil, "arches": _motif_arches, "meander": _motif_meander,
                 "knot": _motif_knot, "waves": _motif_waves}


def frieze(rng, W, H, *, base, motif, pitch=32, ground=None, gild=None, value=0.54, contrast=0.11, S=4):
    """A carved band: mouldings above and below, a row of motifs between.
    ``ground`` tints the hollow, ``gild`` the motif (paint and gold leaf)."""
    w, h = W * S, H * S
    draw = FRIEZE_MOTIFS[motif]
    r = min(pitch * 0.36, (H - 20) / 2 * 0.82) * S

    def shapes(dr, ox, oy):
        if oy:
            return
        for i in range(W // pitch):
            draw(dr, S, ox + (i + 0.5) * pitch * S, h / 2, r)

    m = mask(w, h, shapes)
    prof = _bands(h, S, [(0, 3, 1.0), (3, 6, 0.6), (6, 8, 0.9), (H - 8, H - 6, 0.9), (H - 6, H - 3, 0.6),
                         (H - 3, H, 1.0)])[:, None]
    hollow = (prof == 0) & (m < 0.4)
    img = stone(rng, w, h, base)
    if ground is not None:
        hol = np.broadcast_to(hollow, (h, w))
        img[hol] = C.lerp(img[hol], C.rgb(ground), 0.7)
    if gild is not None:
        img = C.lerp(img, C.rgb(gild) * (0.8 + 0.3 * N.fbm(rng, h, w, 7, 4)[..., None]), (0.8 * m)[..., None])
    img = carve(img, np.maximum(m * 0.9, prof), S, depth=3.4, light=0.6, occlusion=0.5)
    return calm(img, value, contrast), S


# ===========================================================================
# Panels and columns
# ===========================================================================

def _panel_linenfold(dr, S, w, h):
    n = 6
    for i in range(n):
        x = w * (0.16 + 0.68 * (i + 0.5) / n)
        dr.line([(x, h * 0.17), (x, h * 0.83)], fill=255, width=int(w * 0.055))
        for y, s in ((0.17, 1), (0.83, -1)):
            dr.polygon([(x - w * 0.04, h * y), (x + w * 0.04, h * y), (x, h * (y - 0.05 * s))], fill=255)


def _panel_tracery(dr, S, w, h):
    lw = int(3 * S)
    for cx in (0.33, 0.67):
        dr.arc([w * (cx - 0.15), h * 0.34, w * (cx + 0.15), h * 0.74], 180, 360, fill=255, width=lw)
        for s in (-0.145, 0.145):
            dr.line([(w * (cx + s), h * 0.54), (w * (cx + s), h * 0.88)], fill=255, width=lw)
    dr.ellipse([w * 0.36, h * 0.13, w * 0.64, h * 0.41], outline=255, width=lw)
    _motif_quatrefoil(dr, S, w * 0.5, h * 0.27, w * 0.085)
    dr.arc([w * 0.14, h * 0.06, w * 0.86, h * 0.95], 180, 360, fill=255, width=lw)


def _panel_sigil(dr, S, w, h):
    import math
    lw = int(2.4 * S)
    cx, cy, r = w / 2, h / 2, w * 0.34
    dr.ellipse([cx - r, cy - r, cx + r, cy + r], outline=255, width=lw)
    dr.ellipse([cx - r * 0.42, cy - r * 0.42, cx + r * 0.42, cy + r * 0.42], outline=255, width=lw)
    pts = [(cx + r * math.sin(k * 4 * math.pi / 7), cy - r * math.cos(k * 4 * math.pi / 7)) for k in range(8)]
    dr.line(pts, fill=240, width=lw)
    dr.ellipse([cx - r * 0.14, cy - r * 0.14, cx + r * 0.14, cy + r * 0.14], fill=255)


def _panel_hammer(dr, S, w, h):
    dr.rectangle([w * 0.30, h * 0.24, w * 0.70, h * 0.42], fill=255)
    dr.polygon([(w * 0.70, h * 0.24), (w * 0.80, h * 0.33), (w * 0.70, h * 0.42)], fill=230)
    dr.rectangle([w * 0.465, h * 0.42, w * 0.535, h * 0.80], fill=235)
    lw = int(2.4 * S)
    for k in (0.12, 0.17):
        dr.line([(w * k, h * 0.5), (w * 0.5, h * k), (w * (1 - k), h * 0.5), (w * 0.5, h * (1 - k)), (w * k, h * 0.5)],
                fill=200, width=lw)


def _panel_anchor(dr, S, w, h):
    lw = int(5 * S)
    dr.ellipse([w * 0.44, h * 0.16, w * 0.56, h * 0.28], outline=255, width=int(3 * S))
    dr.line([(w * 0.5, h * 0.28), (w * 0.5, h * 0.80)], fill=255, width=lw)
    dr.line([(w * 0.36, h * 0.36), (w * 0.64, h * 0.36)], fill=255, width=lw)
    dr.arc([w * 0.24, h * 0.36, w * 0.76, h * 0.82], 15, 165, fill=255, width=lw)
    for s in (-1, 1):
        x = w * (0.5 + 0.25 * s)
        dr.polygon([(x - w * 0.05, h * 0.66), (x + w * 0.05, h * 0.66), (x + s * w * 0.02, h * 0.56)], fill=255)


PANELS = {"linenfold": _panel_linenfold, "tracery": _panel_tracery, "sigil": _panel_sigil, "hammer": _panel_hammer,
          "anchor": _panel_anchor}


def panel(rng, W, H, *, motif, base=None, timber=None, gild=None, value=0.5, contrast=0.085, S=2):
    """A framed, carved wall panel in stone (``base``) or wood (``timber``:
    ramp stops). Tiles as a row of panels."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    img = stone(rng, w, h, base) if timber is None else wood(rng, w, h, timber)
    e = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy)) / S
    frame = np.where(e < 7, 0.9, 0.0) + np.where((e >= 7) & (e < 9), 0.5, 0.0)
    m = mask(w, h, lambda dr, ox, oy: PANELS[motif](dr, S, w, h), wrap=False)
    if gild is not None:
        img = C.lerp(img, C.rgb(gild) * (0.8 + 0.3 * N.fbm(rng, h, w, 7, 4)[..., None]), (0.75 * m)[..., None])
    return calm(carve(img, np.maximum(frame, 0.8 * m).astype(np.float32), S, depth=2.8, light=0.5), value,
                 contrast), S


def fluted(rng, W, H, *, base, flutes=8, gild=None, value=0.56, contrast=0.1, S=2):
    """A column shaft with vertical flutes and a ring every ``H`` texels."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    wave = 0.5 + 0.5 * np.cos(xx * 2 * np.pi * flutes / w)
    ring = np.minimum(yy, h - yy) / S < 5
    height = np.where(ring, 1.0, 0.75 * np.sqrt(wave)).astype(np.float32)
    img = stone(rng, w, h, base)
    if gild is not None:
        img[ring] = C.rgb(gild) * (0.85 + 0.25 * N.fbm(rng, h, w, 8, 3)[ring][..., None])
    return calm(carve(img, height, S, depth=3.0, light=0.5), value, contrast), S


# ===========================================================================
# Ceilings
# ===========================================================================

def coffers(rng, W, H, *, cell=64, base=None, timber=None, field=None, boss=None, value=0.42, contrast=0.1, S=2):
    """A coffered ceiling: beams round square fields, a boss in each.
    ``field`` paints the fields, ``boss`` the bosses."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    img = stone(rng, w, h, base) if timber is None else wood(rng, w, h, timber)
    c = cell * S
    lx, ly = xx % c, yy % c
    e = np.minimum(np.minimum(lx, c - lx), np.minimum(ly, c - ly)) / S
    r = np.hypot(lx - c / 2, ly - c / 2) / S
    height = np.where(e < 7, 1.0, np.where(e < 11, 0.55, 0.0)).astype(np.float32)
    knob = C.smoothstep(7.5, 5.0, r)
    if field is not None:
        inner = e >= 11
        img[inner] = C.lerp(img[inner], C.rgb(field), 0.75)
    if boss is not None:
        img = C.lerp(img, np.broadcast_to(C.rgb(boss), img.shape), (0.85 * knob)[..., None])
    return calm(carve(img, np.maximum(height, 0.8 * knob), S, depth=5.0, light=0.45, occlusion=0.7), value,
                 contrast), S


def star_ceiling(rng, W, H, *, night=(34, 44, 92), gold=(214, 178, 96), value=0.36, S=2):
    """Deep blue vault with gold stars and constellation lines."""
    w, h = W * S, H * S
    img = C.rgb(night) * (0.8 + 0.4 * N.fbm(rng, h, w, 3, 5)[..., None])
    pts = rng.uniform(0.06, 0.94, (11, 2)) * np.array([w, h])

    def stars(dr, ox, oy):
        for i, (x, y) in enumerate(pts):
            q = (3.6 if i % 3 == 0 else 2.2) * S
            for a, b in ((q, q * 0.28), (q * 0.28, q)):
                dr.ellipse([ox + x - a, oy + y - b, ox + x + a, oy + y + b], fill=255)
        for a, b in ((0, 1), (1, 2), (2, 3), (4, 5), (5, 6), (7, 8)):
            dr.line([(ox + pts[a][0], oy + pts[a][1]), (ox + pts[b][0], oy + pts[b][1])], fill=90, width=max(1, S // 2))

    m = mask(w, h, stars)
    return calm(C.lerp(img, C.rgb(gold), (0.9 * m)[..., None]), value, 0.1), S


# ===========================================================================
# Floors
# ===========================================================================

def tiles(rng, W, H, *, a, b, tile=64, motif="diamond", grout=(80, 74, 66), moss=None, worn=0.5, value=0.5,
          contrast=0.075, S=2):
    """Glazed or cut square tiles with a two-tone inlay per tile, scuffed."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    t = tile * S
    lx, ly = (xx % t) / t - 0.5, (yy % t) / t - 0.5
    ids = (yy // t).astype(int) * (w // t) + (xx // t).astype(int)
    if motif == "diamond":
        inlay = (np.abs(lx) + np.abs(ly) < 0.36) & (np.abs(lx) + np.abs(ly) > 0.26) | (np.hypot(lx, ly) < 0.1)
    elif motif == "quarter":            # quarter rings that join into circles over four tiles
        rr = np.hypot(np.abs(lx) - 0.5, np.abs(ly) - 0.5)
        inlay = (np.abs(rr - 0.34) < 0.045) | (np.hypot(lx, ly) < 0.09)
    elif motif == "cross":
        inlay = ((np.abs(lx) < 0.055) | (np.abs(ly) < 0.055)) & (np.maximum(np.abs(lx), np.abs(ly)) < 0.36) \
            | (np.abs(np.maximum(np.abs(lx), np.abs(ly)) - 0.4) < 0.02)
    elif motif == "plain":
        inlay = np.zeros_like(lx, bool)
    else:
        raise ValueError(f"unknown tile motif '{motif}'")
    surf = N.fbm(rng, h, w, 6, 5)
    scuff = 1.0 - worn * C.smoothstep(0.45, 0.8, N.fbm(rng, h, w, 4, 5))
    img = C.rgb(a) * per_id(rng, ids, 0.92, 1.07)[..., None]
    img = C.lerp(img, C.rgb(b), (inlay * scuff)[..., None].astype(np.float32)) * (0.88 + 0.2 * surf[..., None])
    e = np.minimum(np.minimum(xx % t, t - xx % t), np.minimum(yy % t, t - yy % t)) / S
    img = carve(img, C.smoothstep(0.8, 2.6, e), S, depth=1.6, light=0.35)
    if moss:
        m = C.smoothstep(0.45, 0.75, N.fbm(rng, h, w, 4, 4)) * np.exp(-e / 6.0)
        img = C.lerp(img, C.rgb(moss) * (0.8 + 0.4 * surf[..., None]), (0.8 * m)[..., None])
    return calm(C.lerp(np.broadcast_to(C.rgb(grout), img.shape), img, C.smoothstep(0.5, 1.2, e)[..., None]), value,
                 contrast), S


def hexes(rng, W, H, *, palette, across=4, joint=(54, 50, 50), stud=None, value=0.44, contrast=0.07, S=2):
    """Hexagonal slabs (``across`` columns, must be even), optional metal
    studs where three slabs meet."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    sx = w / across
    rows = max(2, 2 * round(h / (sx * 0.866) / 2))
    sy = h / rows
    best, second = np.full((h, w), 1e9, np.float32), np.full((h, w), 1e9, np.float32)
    ids = np.zeros((h, w), np.int32)
    for r in range(-1, rows + 1):
        for c in range(-1, across + 1):
            cx, cy = (c + (0.5 if r % 2 == 0 else 1.0)) * sx, (r + 0.5) * sy
            d = np.hypot(xx - cx, (yy - cy) * (sx * 0.866 / sy))
            new = d < best
            second = np.where(new, best, np.minimum(second, d))
            ids = np.where(new, (r % rows) * across + c % across, ids)
            best = np.minimum(best, d)
    e = (second - best) / 2 / S
    img = pick(rng, ids, palette) * per_id(rng, ids, 0.9, 1.07)[..., None]
    img *= (0.86 + 0.26 * N.fbm(rng, h, w, 6, 5))[..., None]
    img = carve(img, C.smoothstep(0.8, 3.0, e), S, depth=2.0, light=0.4)
    img = C.lerp(np.broadcast_to(C.rgb(joint), img.shape), img, C.smoothstep(0.5, 1.3, e)[..., None])
    if stud is not None:
        corner = best / S > sx / S * 0.565
        img[corner] = C.rgb(stud)
    return calm(img, value, contrast), S


def herringbone(rng, W, H, *, palette, brick=(32, 8), joint=(90, 80, 66), value=0.5, contrast=0.075, S=2):
    """Bricks or parquet blocks laid in a herringbone (block L x B, L a
    multiple of B, W and H multiples of 2 L)."""
    w, h = W * S, H * S
    L, B = brick[0] * S, brick[1] * S
    n = L // B
    ids = np.zeros((h, w), np.int32)
    e = np.zeros((h, w), np.float32)
    yy, xx = np.mgrid[0:h, 0:w]
    i, j = xx // B, yy // B
    k = (i - j) % (2 * n)              # position along the zig-zag: 0..n-1 horizontal, n..2n-1 vertical
    horiz = k < n
    x0 = np.where(horiz, (i - k) * B, i * B)
    y0 = np.where(horiz, j * B, (j - (2 * n - 1 - k)) * B)
    lw, lh = np.where(horiz, L, B), np.where(horiz, B, L)
    dx, dy = xx + 0.5 - x0, yy + 0.5 - y0
    e = np.minimum(np.minimum(dx, lw - dx), np.minimum(dy, lh - dy)).astype(np.float32) / S
    keys = ((x0 % w) // B) * 4096 + ((y0 % h) // B) * 2 + horiz
    _, ids = np.unique(keys, return_inverse=True)
    ids = ids.reshape(h, w)
    grain = np.where(horiz, N.spectral(rng, h, w, beta=1.7, aniso=(1.0, 8.0)),
                     N.spectral(rng, h, w, beta=1.7, aniso=(8.0, 1.0)))
    img = pick(rng, ids, palette) * per_id(rng, ids, 0.88, 1.08)[..., None] * (1.0 + 0.035 * grain[..., None])
    img = carve(img, C.smoothstep(0.3, 1.6, e), S, depth=1.2, light=0.35)
    img = C.lerp(np.broadcast_to(C.rgb(joint), img.shape), img, C.smoothstep(0.2, 0.8, e)[..., None])
    return calm(img, value, contrast), S


def tread(rng, W, H, *, base, rust=(112, 70, 44), pitch=16, value=0.42, contrast=0.075, S=2):
    """Iron floor plate with raised lozenges, rust in the hollows."""
    w, h = W * S, H * S

    def lozenges(dr, ox, oy):
        q = pitch * S
        for r in range(H // pitch):
            for c in range(W // pitch):
                x, y = ox + (c + 0.5) * q, oy + (r + 0.5) * q
                s = 1 if (r + c) % 2 else -1
                a, b = 5.0 * S, 1.6 * S
                k = 0.7071
                dr.polygon([(x + s * a * k, y + a * k), (x - s * b * k, y + b * k), (x - s * a * k, y - a * k),
                            (x + s * b * k, y - b * k)], fill=255)

    m = mask(w, h, lozenges)
    img = stone(rng, w, h, base, 0.22)
    rm = C.smoothstep(0.45, 0.8, N.fbm(rng, h, w, 4, 5)) * (1.0 - 0.7 * m)
    img = C.lerp(img, C.rgb(rust), (0.45 * rm)[..., None])
    return calm(carve(img, m, S, depth=1.6, light=0.45), value, contrast), S
