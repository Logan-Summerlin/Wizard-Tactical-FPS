"""Architectural ornament of the theme sets: large masonry, base courses, carved friezes and panels, coffered
ceilings, laid floors. A painter draws a height field (0..1) and brushwork.carve draws it as a relief."""

import math

import numpy as np
from PIL import Image, ImageDraw

from . import brushwork as B, common as C
from .brushwork import carve, stone, wood
from .paint import calm, per_id, running_bond, sheet


def mask(w, h, draw, wrap=True):
    """An L mask (0..1) drawn by ``draw(dr, ox, oy)``."""
    im = Image.new("L", (w, h), 0)
    dr = ImageDraw.Draw(im)
    for oy in (-h, 0, h) if wrap else (0,):
        for ox in (-w, 0, w) if wrap else (0,):
            draw(dr, ox, oy)
    return np.asarray(im, np.float32) / 255.0


def _bands(h, S, edges):
    """Height profile of horizontal mouldings: ``edges`` lists ``(y0, y1, height)`` in texels from the top."""
    prof = np.zeros(h, np.float32)
    for y0, y1, z in edges:
        prof[int(y0 * S):int(y1 * S)] = z
    return prof


def masonry(rng, W, H, *, palette, rows, widths, mortar, streaks=0.18, moss=None, frost=None, value=0.5,
            contrast=0.07, S=2):
    """Large wall of dressed blocks: courses of different heights (``rows``, summing to ``H``), some blocks with a
    chisel margin, weather streaks. Made at 256 so the repeat is hard to see."""
    if sum(rows) != H:
        raise ValueError(f"courses {rows} do not add up to {H}")
    w, h = W * S, H * S
    ids, dist = _courses(rng, w, h, rows, widths, S)
    d = dist / S
    img = B.laid(rng, ids, d, S, palette, mortar, edge=(1.6, 2.6), cells=8)
    margin = per_id(rng, ids, 0, 1) < 0.35                                      # a sunk line round a dressed face
    line = np.abs(d - 5.5)
    face, _ = B.facing(d)
    img = B.tone(img, margin * B.cut(0.55 - line, 0.0) * (-0.13 * B.cut(face, 0.2) + 0.08 * B.cut(-face, 0.2)))
    img = B.crack(rng, img, S, 8)
    run = B.cloud(rng, w, h, 14, 0.15, 3)
    img = B.tone(img, -0.5 * streaks * B.cut(run, float(np.quantile(run, 0.80))))
    if moss:
        img = B.growth(rng, img, S, moss, np.exp(-np.clip(d - 1, 0, None) / 5.0), 0.5, 9)
    if frost:
        img = B.growth(rng, img, S, frost, np.exp(-np.clip(d, 0, None) / 3.5), 0.42, 12)
    return calm(img, value, contrast), S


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
    """Plaster fallen off in patches: the painter ``coat`` over the painter ``under``, a drawn edge between them."""
    top, _ = coat(rng, W, H, S=S)
    low, _ = under(rng, W, H, S=S)
    w, h = W * S, H * S
    f = B.cloud(rng, w, h, 3, 1.0, 6)
    at = float(np.quantile(f, 1.0 - cover))
    m = B.cut(f, at)
    thick = B.cut(f, at + 0.012)                                                # the broken edge shows the raw coat
    img = C.lerp(B.tone(low, -0.10), B.tone(top, 0.13), m[..., None])
    img = C.lerp(img, top, thick[..., None])
    return calm(carve(img, m, S, depth=3.2, light=0.55, occlusion=0.55), value, contrast), S


def clapboard(rng, W, H, *, paint, wood, row=16, worn=0.35, value=0.5, contrast=0.07, S=2):
    """Overlapping painted boards; the paint is worn to the wood in places."""
    w, h, yy, xx = sheet(W, H, S)
    r = (yy // (row * S)).astype(int)
    y = yy / S - r * row
    img = C.rgb(paint) * per_id(rng, r, 0.94, 1.05)[..., None] * np.ones((h, w, 1), np.float32)
    img = B.daub(rng, img, 4, 0.05, 3, 6.0)
    bare = B.cloud(rng, w, h, 4, 3.5, 4) + 0.14 * np.exp(-(row - y) / 3.0)
    at = float(np.quantile(bare, 1.0 - 0.34 * worn))
    under = B.grain(rng, np.broadcast_to(C.rgb(wood), img.shape).astype(np.float32), S, True, offset=7.3 * r)
    img = B.tone(img, -0.16 * B.cut(bare, at - 0.018))
    img = C.lerp(img, under, B.cut(bare, at)[..., None])
    img = B.grain(rng, img, S, True, spacing=4.0, amount=0.07, offset=3.1 * r, knots=2)
    rough = 0.4 * B.cloud(rng, w, h, 16, 1.0, 2)
    img = B.tone(img, 0.14 * B.cut(1.6 + rough - np.abs(y - 1.2), 0.0) - 0.20 * B.cut(y, row - 2.0 - rough))
    return calm(B.tone(img, -0.42 * B.cut(y, row - 0.75)), value, contrast), S


def base_course(rng, W, H, *, base, block=64, dirt=0.3, inlay=None, value=0.46, contrast=0.09, S=2):
    """The foot of a wall: heavy chamfered blocks under a moulding, darker towards the floor. No joint lies on the edge
    of the texture, where two blocks of different tones would meet."""
    w, h = W * S, H * S
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32) + 0.5
    along = (xx + block * S / 2) % w
    lx = np.minimum(along % (block * S), block * S - along % (block * S)) / S
    top = 14
    ly = np.minimum(yy / S - top, H - yy / S)
    face = (0.45 * C.smoothstep(0.6, 1.6, np.minimum(lx, ly)) + 0.55 * C.smoothstep(4.0, 5.0, np.minimum(lx, ly))) \
        * (yy / S > top)
    prof = _bands(h, S, [(0, 4, 1.0), (4, 7, 0.55), (7, 11, 0.85), (11, 14, 0.2)])[:, None]
    ids = (along // (block * S)).astype(int)
    img = stone(rng, w, h, base) * np.where(yy / S > top, per_id(rng, ids, 0.9, 1.06), 1.06)[..., None]
    if inlay is not None:
        img = B.over(img, inlay, 0.85 * ((yy / S > 7) & (yy / S < 11)))
    img = carve(img, np.maximum(face * 0.8, prof), S, depth=4.0, light=0.55)
    splash = yy / h + 0.55 * B.cloud(rng, w, h, 5, 1.0, 4)
    return calm(B.tone(img, -0.42 * dirt * (B.cut(splash, 0.98) + B.cut(splash, 1.16))), value, contrast), S


def _motif_quatrefoil(dr, S, cx, cy, r):
    k = r * 0.5
    for dx, dy in ((k, 0), (-k, 0), (0, k), (0, -k)):
        dr.ellipse([cx + dx - k, cy + dy - k, cx + dx + k, cy + dy + k], fill=255)
    dr.ellipse([cx - k * 0.45, cy - k * 0.45, cx + k * 0.45, cy + k * 0.45], fill=90)
    dr.ellipse([cx - r * 1.12, cy - r * 1.12, cx + r * 1.12, cy + r * 1.12], outline=230, width=max(1, int(1.6 * S)))


def _motif_arches(dr, S, cx, cy, r):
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


def gilded(rng, img, gild, m):
    """Gold leaf (or bright paint) where ``m``."""
    h, w = m.shape
    return C.lerp(img, B.metal(rng, w, h, gild), (0.92 * m)[..., None])


def frieze(rng, W, H, *, base, motif, pitch=32, ground=None, gild=None, value=0.54, contrast=0.11, S=2):
    """A carved band: mouldings above and below, a row of motifs between."""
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
        img[hol] = C.lerp(img[hol], C.rgb(ground), 0.8)
    if gild is not None:
        img = gilded(rng, img, gild, m)
    img = carve(img, np.maximum(m * 0.9, prof), S, depth=3.4, light=0.6, occlusion=0.5)
    return calm(img, value, contrast), S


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
    """A framed, carved wall panel in stone (``base``) or wood (``timber``: ramp stops). Tiles as a row of panels."""
    w, h, yy, xx = sheet(W, H, S)
    img = stone(rng, w, h, base) if timber is None else wood(rng, w, h, timber)
    e = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy)) / S
    frame = np.where(e < 7, 0.9, 0.0) + np.where((e >= 7) & (e < 9), 0.5, 0.0)
    m = mask(w, h, lambda dr, ox, oy: PANELS[motif](dr, S, w, h), wrap=False)
    if gild is not None:
        img = gilded(rng, img, gild, m)
    return calm(carve(img, np.maximum(frame, 0.8 * m).astype(np.float32), S, depth=2.8, light=0.5), value, contrast), S


def fluted(rng, W, H, *, base, flutes=8, gild=None, value=0.56, contrast=0.1, S=2):
    """A column shaft with vertical flutes and a ring every ``H`` texels."""
    w, h, yy, xx = sheet(W, H, S)
    u = (xx * flutes / w) % 1.0                                                 # across one flute: a hollow, a fillet
    ring = np.minimum(yy, h - yy) / S
    inside = np.minimum(u - 0.12, 0.88 - u) * W / flutes
    ends = np.where(inside > 0, inside, 0.0)
    hollow = B.cut(np.minimum(inside, ring - 9.0 - 0.30 * np.clip(6.0 - ends, 0, 6)), 0.0)
    img = stone(rng, w, h, base)
    img = B.tone(img, hollow * (-0.20 * (u < 0.34) - 0.08 * ((u >= 0.34) & (u < 0.56)) + 0.10 * (u > 0.74)))
    if gild is not None:
        img = gilded(rng, img, gild, (ring < 5).astype(np.float32))
    height = np.where(ring < 5, 1.0, 0.55 - 0.35 * hollow).astype(np.float32)
    return calm(carve(img, height, S, depth=2.4, light=0.5), value, contrast), S


def cover_block(rng, W, H, *, high, base=None, timber=None, edge=(206, 168, 92), value=0.46, contrast=0.062, S=2):
    """One 64 wide side of a piece of cover ``high`` units tall (``H`` texels stand for them): a plinth, two corner
    posts, one recessed panel and, on every map, a bright inlaid line under the cap that shows where the cover ends."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S * (64 / W), yy / h * high  # units from the left and from the top
    side = np.minimum(x, 64 - x)
    foot = high - y
    img = stone(rng, w, h, base) if timber is None else wood(rng, w, h, timber)
    inner = np.minimum(np.minimum(side - 7, y - 13), foot - 12)
    height = np.where(inner > 0, 0.45 * C.smoothstep(2.0, 0.0, inner), 1.0)
    height = np.where((np.abs(y - 9) < 0.7) | (np.abs(foot - 8) < 0.7) | (side < 0.6), 0.25, height)
    line = np.abs(inner - 5) < 0.5
    height = np.where(line, 0.35, height).astype(np.float32)
    img = gilded(rng, img, edge, ((y > 4.5) & (y < 7.5)).astype(np.float32))
    img = B.tone(img, -0.18 * (foot < 8) - 0.05 * (inner > 0))
    return calm(carve(img, height, S, depth=3.0, light=0.42, occlusion=0.4), value, contrast), S


def coffers(rng, W, H, *, cell=64, base=None, timber=None, field=None, boss=None, value=0.42, contrast=0.1, S=2):
    """A coffered ceiling: beams round square fields, a boss in each."""
    w, h, yy, xx = sheet(W, H, S)
    img = stone(rng, w, h, base) if timber is None else wood(rng, w, h, timber)
    c = cell * S
    lx, ly = xx % c, yy % c
    e = np.minimum(np.minimum(lx, c - lx), np.minimum(ly, c - ly)) / S
    r = np.hypot(lx - c / 2, ly - c / 2) / S
    height = np.where(e < 7, 1.0, np.where(e < 11, 0.55, 0.0)).astype(np.float32)
    knob = C.smoothstep(7.5, 5.0, r)
    if field is not None:
        img = B.over(img, field, 0.85 * (e >= 11))
    if boss is not None:
        img = C.lerp(img, np.broadcast_to(C.rgb(boss), img.shape), (0.85 * knob)[..., None])
    return calm(carve(img, np.maximum(height, 0.8 * knob), S, depth=5.0, light=0.45, occlusion=0.7), value, contrast), S


def star_ceiling(rng, W, H, *, night=(34, 44, 92), gold=(214, 178, 96), value=0.36, S=2):
    """Deep blue vault with gold stars and constellation lines."""
    w, h = W * S, H * S
    img = B.daub(rng, np.broadcast_to(C.rgb(night), (h, w, 3)).astype(np.float32), 3, 0.12, 4, 1.4)
    pts = rng.uniform(0.06, 0.94, (13, 2)) * np.array([w, h])

    def stars(dr, ox, oy):
        for i, (x, y) in enumerate(pts):
            q = (5.0 if i % 3 == 0 else 2.6) * S
            dr.polygon([(ox + x + q * (1.0 if k % 2 == 0 else 0.24) * math.sin(k * math.pi / 4),
                         oy + y - q * (1.0 if k % 2 == 0 else 0.24) * math.cos(k * math.pi / 4)) for k in range(8)],
                       fill=255)
        for a, b in ((0, 1), (1, 2), (2, 3), (4, 5), (5, 6), (7, 8)):
            dr.line([(ox + pts[a][0], oy + pts[a][1]), (ox + pts[b][0], oy + pts[b][1])], fill=110,
                    width=max(1, round(0.4 * S)))
    m = mask(w, h, stars)
    return calm(C.lerp(img, C.rgb(gold), (0.9 * m)[..., None]), value, 0.1), S


def tiles(rng, W, H, *, a, b, tile=64, motif="diamond", grout=(80, 74, 66), moss=None, worn=0.5, value=0.5,
          contrast=0.075, S=2):
    """Glazed or cut square tiles with a two-tone inlay per tile, scuffed."""
    w, h, yy, xx = sheet(W, H, S)
    t = tile * S
    lx, ly = (xx % t) / t - 0.5, (yy % t) / t - 0.5
    ids = (yy // t).astype(int) * (w // t) + (xx // t).astype(int)
    if motif == "diamond":
        inlay = (np.abs(lx) + np.abs(ly) < 0.36) & (np.abs(lx) + np.abs(ly) > 0.26) | (np.hypot(lx, ly) < 0.1)
    elif motif == "quarter":  # quarter rings that join into circles over four tiles
        rr = np.hypot(np.abs(lx) - 0.5, np.abs(ly) - 0.5)
        inlay = (np.abs(rr - 0.34) < 0.045) | (np.hypot(lx, ly) < 0.09)
    elif motif == "cross":
        inlay = ((np.abs(lx) < 0.055) | (np.abs(ly) < 0.055)) & (np.maximum(np.abs(lx), np.abs(ly)) < 0.36) \
            | (np.abs(np.maximum(np.abs(lx), np.abs(ly)) - 0.4) < 0.02)
    elif motif == "plain":
        inlay = np.zeros_like(lx, bool)
    else:
        raise ValueError(f"unknown tile motif '{motif}'")
    rub = B.cloud(rng, w, h, 5, 1.0, 5)
    scuff = 1.0 - worn * B.cut(rub, float(np.quantile(rub, 0.62)))
    img = C.rgb(a) * per_id(rng, ids, 0.93, 1.06)[..., None]
    img = B.daub(rng, B.over(img, b, inlay * scuff), 6, 0.045, 3)
    e = np.minimum(np.minimum(xx % t, t - xx % t), np.minimum(yy % t, t - yy % t)) / S
    img = carve(img, C.smoothstep(0.8, 2.6, e), S, depth=1.6, light=0.35)
    if moss:
        img = B.growth(rng, img, S, moss, np.exp(-e / 3.5), 0.5)
    return calm(C.lerp(np.broadcast_to(C.rgb(grout), img.shape), img, C.smoothstep(0.5, 1.2, e)[..., None]), value,
                 contrast), S


def hexes(rng, W, H, *, palette, across=4, joint=(54, 50, 50), stud=None, value=0.44, contrast=0.07, S=2):
    """Hexagonal slabs (``across`` columns, must be even), optional metal studs where three slabs meet."""
    w, h, yy, xx = sheet(W, H, S)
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
    img = B.laid(rng, ids, (second - best) / 2 / S, S, palette, joint, joint=0.8, edge=(1.4, 2.2), rough=0.25)
    if stud is not None:
        knob = B.cut(best / sx, 0.555)
        img = carve(B.over(img, stud, knob), knob, S, depth=1.4, light=0.5)
    return calm(img, value, contrast), S


def herringbone(rng, W, H, *, palette, brick=(32, 8), joint=(90, 80, 66), grained=False, value=0.5, contrast=0.075,
                S=2):
    """Bricks or parquet blocks (``grained``) laid in a herringbone (block L x B, L a multiple of B, W and H multiples
    of 2 L)."""
    w, h = W * S, H * S
    long, short = brick[0] * S, brick[1] * S
    n = long // short
    ids = np.zeros((h, w), np.int32)
    e = np.zeros((h, w), np.float32)
    yy, xx = np.mgrid[0:h, 0:w]
    i, j = xx // short, yy // short
    k = (i - j) % (2 * n)  # position along the zig-zag: 0..n-1 horizontal, n..2n-1 vertical
    horiz = k < n
    x0 = np.where(horiz, (i - k) * short, i * short)
    y0 = np.where(horiz, j * short, (j - (2 * n - 1 - k)) * short)
    lw, lh = np.where(horiz, long, short), np.where(horiz, short, long)
    dx, dy = xx + 0.5 - x0, yy + 0.5 - y0
    e = np.minimum(np.minimum(dx, lw - dx), np.minimum(dy, lh - dy)).astype(np.float32) / S
    keys = ((x0 % w) // short) * 4096 + ((y0 % h) // short) * 2 + horiz
    _, ids = np.unique(keys, return_inverse=True)
    ids = ids.reshape(h, w)
    img = B.laid(rng, ids, e, S, palette, joint, joint=0.5, edge=(0.8, 1.2), rough=0.18, cells=6, relief=0.8)
    if grained:
        lines = [B.grain(rng, img, S, along, amount=0.11, offset=per_id(rng, ids, 0, 60)) for along in (True, False)]
        img = np.where(horiz[..., None], *lines)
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
    img = B.growth(rng, img, S, rust, 0.3 * (1.0 - m), 0.3, 5)
    return calm(carve(img, m, S, depth=1.6, light=0.45), value, contrast), S
