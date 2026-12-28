"""The painters of the plain surfaces and pictures of the texture sets (texsets/): walls, floors, roofs, liquids, glowing
things, doors, banners. A painter is ``fn(rng, W, H, *, S, options)``: it paints W x H units at S samples per unit and
returns (image, S). Carved work: ornament.py; hangings, windows, plants: hangings.py; how it is drawn: brushwork.py."""

import numpy as np
from PIL import Image, ImageDraw

from . import brushwork as B, common as C, hangings as HANG, noise as N, ornament as ORN
from .brushwork import planks
from .mesh import spline
from .paint import calm, grid, per_id, running_bond, sheet


# ---- Parametric painters ----

def ashlar(rng, W, H, *, palette, row, widths, mortar, joint=1.0, moss=None, soot=0.0, value=0.5, contrast=0.07, S=2):
    """Cut-stone wall in running bond."""
    w, h = W * S, H * S
    ids, dist = running_bond(rng, w, h, row * S, widths, S)
    d = dist / S
    img = B.laid(rng, ids, d, S, palette, mortar, joint=joint, edge=(1.1, 1.7) if row <= 16 else (1.5, 2.4))
    img = B.crack(rng, img, S, max(1, W * H // 5500))
    if moss:
        img = B.growth(rng, img, S, moss[0], np.exp(-np.clip(d - joint, 0, None) / 5.0), moss[1])
    if soot:
        img = B.daub(rng, img, 2, 0.6 * soot, 4, 0.5)
    return calm(img, value, contrast), S


def flagstones(rng, W, H, *, palette, cells, grout, grout_w=1.1, moss=None, value=0.5, contrast=0.07, S=2):
    """Irregular flagstone floor (cellular)."""
    w, h = W * S, H * S
    d, ids = slabs(rng, w, h, cells, S)
    img = B.laid(rng, ids, d, S, palette, grout, joint=grout_w, edge=(1.3, 2.0), rough=0.7)
    img = B.crack(rng, img, S, max(1, W * H // 4500), 12)
    if moss:
        img = B.growth(rng, img, S, moss[0], np.exp(-np.clip(d - grout_w, 0, None) / 2.5), moss[1])
    return calm(img, value, contrast), S


def slabs(rng, w, h, cells, S, jitter=0.75):
    """(distance to the joint in units, id) of irregular slabs, ``cells`` to a side."""
    f1, f2, ids = N.worley(rng, h, w, max(2, round(cells * h / w)), cells, jitter=jitter)
    return (f2 - f1) * 0.5 / S, ids


def cobbles(rng, W, H, *, palette, cells, gap, frost=None, value=0.5, contrast=0.07, S=2):
    """Rounded cobbles (setts): each a dome with a light on its shoulder."""
    w, h = W * S, H * S
    d, ids = slabs(rng, w, h, cells, S, 0.7)
    img = B.laid(rng, ids, d, S, palette, gap, joint=0.9, edge=(1.6, 2.6), rough=0.35, relief=1.15)
    if frost:
        img = B.growth(rng, img, S, frost, np.exp(-np.clip(d, 0, None) / 1.6), 0.55)
    return calm(img, value, contrast), S


def ground(rng, W, H, *, stops, cells=4, pebbles=None, blades=None, value=0.45, contrast=0.06, S=2):
    """Natural ground (mud, snow, grass) in brush patches, with pebbles or tufts of grass."""
    w, h = W * S, H * S
    t = 0.5 + 0.22 * B.steps(B.cloud(rng, w, h, cells, 1.3, 4), 5) + 0.07 * B.steps(B.cloud(rng, w, h, cells * 4, 1.8), 3)
    img = C.ramp(np.clip(t, 0, 1), stops)
    if pebbles:
        f1, _, ids = N.worley(rng, h, w, 14, 14, jitter=0.95)
        size = np.where(per_id(rng, ids, 0, 1) < 0.30, per_id(rng, ids, 1.2, 2.9), 0.0)
        height = np.clip(size - f1 / S, 0.0, 1.0)
        face, _ = B.facing(f1)
        img = B.tone(img, -0.22 * B.cut(np.roll(height, (round(0.7 * S), round(0.5 * S)), (0, 1)), 0.4))
        img = B.over(img, pebbles, B.cut(height, 0.3))
        img = B.tone(img, B.cut(height, 0.3) * (0.16 * B.cut(-face, 0.25) - 0.20 * B.cut(face, 0.25)))
    if blades:
        img = tufts(rng, img, S, blades, round(W * H / 170))
    return calm(img, value, contrast), S


def tufts(rng, img, S, colour, count):
    """Tufts of grass: three to five strokes that spread from a root, dark at the foot and light at the tips."""
    h, w = img.shape[:2]
    dark, light = Image.new("L", (w, h), 0), Image.new("L", (w, h), 0)
    dd, dl = ImageDraw.Draw(dark), ImageDraw.Draw(light)
    for _ in range(count):
        x, y, n = rng.random() * w, rng.random() * h, int(rng.integers(3, 6))
        dr = dl if rng.random() < 0.6 else dd
        for k in range(n):
            lean = (k - (n - 1) / 2 + rng.uniform(-0.3, 0.3)) * 1.5 * S
            up = rng.uniform(3.5, 6.0) * S
            for oy in (-h, 0, h):
                for ox in (-w, 0, w):
                    at = (x + ox, y + oy)
                    dr.polygon([(at[0] - 0.55 * S, at[1]), (at[0] + 0.55 * S, at[1]),
                                (at[0] + 0.7 * lean + 0.35 * S, at[1] - 0.6 * up), (at[0] + lean, at[1] - up),
                                (at[0] + 0.5 * lean - 0.35 * S, at[1] - 0.6 * up)], fill=255)
    img = B.tone(img, -0.20 * np.asarray(dark, np.float32) / 255.0)
    return B.over(img, colour, 0.8 * np.asarray(light, np.float32) / 255.0)


def plaster(rng, W, H, *, base, stain, value=0.55, contrast=0.05, S=2):
    """Lime plaster: broad trowel patches, stains with a tide mark, a few cracks."""
    w, h = W * S, H * S
    img = np.broadcast_to(C.rgb(base), (h, w, 3)).astype(np.float32)
    img = B.daub(rng, img, 3, 0.045, 4, 1.8)
    img = B.daub(rng, img, 9, 0.022, 3, 2.6)
    f = B.cloud(rng, w, h, 3, 0.7, 5, 0.55)
    at = float(np.quantile(f, 0.76))
    img = B.over(img, stain, 0.15 * B.cut(f, at) + 0.11 * B.cut(f, at + 0.06))
    img = B.tone(img, -0.05 * B.cut(0.005 - np.abs(f - at), 0.0))
    return calm(B.crack(rng, img, S, max(2, W * H // 7000), 16, 0.32), value, contrast), S


def _veins(rng, img, S, colour, cells=3, amount=0.55):
    """Marble: flat clouds and drawn veins that swell, break off and branch."""
    h, w = img.shape[:2]
    reach = 0.16 * w
    f = N.warp(B.cloud(rng, w, h, cells, 1.0, 4), (B.cloud(rng, w, h, 3) - 0.5) * 2 * reach,
               (B.cloud(rng, w, h, 3) - 0.5) * 2 * reach)
    img = B.tone(img, 0.035 * B.steps(f, 4))
    yy, xx = grid(h, w)
    for turns, half, strength in (((1, 2), 0.95, 1.0), ((2, 3), 0.45, 0.8), ((-3, 2), 0.32, 0.6)):
        bend = 1.5 * B.cloud(rng, w, h, 2, 1.0, 4) + 0.5 * B.cloud(rng, w, h, 7, 1.0, 3)
        phase = (turns[0] * xx / w + turns[1] * yy / h + bend) % 1.0
        away = np.abs(phase - 0.5) * w / max(abs(turns[0]), abs(turns[1])) / S      # about units from the vein
        swell = 2.6 * B.cloud(rng, w, h, 5, 1.0, 3) - 0.9                       # nothing is drawn where it is negative
        img = B.over(img, colour, amount * strength * B.cut(half * swell - away, 0.0))
    return img


def checker(rng, W, H, *, a, b, tile=64, grout=(70, 66, 60), value=0.5, contrast=0.08, S=2):
    """Marble checker floor: two mid tones close in value (calm, readable)."""
    w, h, yy, xx = sheet(W, H, S)
    t = tile * S
    parity = ((xx // t + yy // t) % 2).astype(int)
    img = np.stack([C.rgb(a), C.rgb(b)])[parity]
    img = _veins(rng, img, S, tuple(int(0.62 * c) for c in b), 4, 0.35)
    return calm(_edged(img, xx % t, yy % t, t, t, S, grout), value, contrast), S


def _edged(img, lx, ly, wide, high, S, grout, joint=0.6):
    """Polished slabs of one size: a light along the upper edges, a shade along the lower, a thin joint."""
    d = np.minimum(np.minimum(lx, wide - lx), np.minimum(ly, high - ly)) / S
    face, _ = B.facing(d)
    near = B.cut(joint + 1.2 - d, 0.0)
    img = B.tone(img, near * (0.11 * B.cut(face, 0.3) - 0.14 * B.cut(-face, 0.3)))
    return B.over(img, grout, B.cut(joint - d, 0.0))


def marble(rng, W, H, *, base, vein, blocks=64, value=0.55, contrast=0.06, S=2):
    """Polished marble ashlar with drawn veins."""
    w, h = W * S, H * S
    ids, dist = running_bond(rng, w, h, blocks * S, [64, 96, 128], S)
    img = _veins(rng, C.rgb(base) * per_id(rng, ids, 0.96, 1.04)[..., None], S, vein)
    d = dist / S
    face, _ = B.facing(d)
    img = B.tone(img, B.cut(1.8 - d, 0.0) * (0.10 * B.cut(face, 0.3) - 0.12 * B.cut(-face, 0.3)))
    return calm(B.tone(img, -0.34 * B.cut(0.5 - d, 0.0)), value, contrast), S


def panelling(rng, W, H, *, stops, frame=10, value=0.42, contrast=0.07, S=2):
    """Wood panelling: rails and stiles round raised fields."""
    w, h, yy, xx = sheet(W, H, S)
    pw = (W // 2) * S
    lx, ly = xx % pw, yy
    e = np.minimum(np.minimum(lx, pw - lx), np.minimum(ly, h - ly)) / S
    height = np.where(e < frame, 1.0, np.where(e < frame + 5, 0.15, 0.7)).astype(np.float32)
    img = B.wood(rng, w, h, stops, S)
    img = B.tone(img, np.where(e < frame, 0.05, np.where(e < frame + 5, -0.10, 0.0)))
    return calm(B.carve(img, height, S, depth=2.6, light=0.45), value, contrast), S


def iron(rng, W, H, *, base=(84, 86, 92), rust=(118, 72, 44), plate=64, rust_amt=0.4, value=0.42, contrast=0.07, S=2):
    """Riveted plates: brushed glints across them, rust that creeps from the seams."""
    w, h, yy, xx = sheet(W, H, S)
    p = plate * S
    lx, ly = xx % p, yy % p
    pid = (yy // p).astype(int) * (w // p) + (xx // p).astype(int)
    img = C.rgb(base) * per_id(rng, pid, 0.95, 1.05)[..., None]
    img = B.daub(rng, img, 4, 0.05, 3, 1.4)
    shine = ((lx + ly) / S + 14.0 * per_id(rng, pid, 0, 1)) % 46.0
    img = B.tone(img, 0.07 * B.cut(5.0 - np.abs(shine - 14.0), 0.0) + 0.05 * B.cut(1.0 - np.abs(shine - 22.0), 0.0))
    seam = np.minimum(np.minimum(lx, p - lx), np.minimum(ly, p - ly)) / S
    img = B.growth(rng, img, S, rust, np.exp(-seam / 4.0), rust_amt * 0.7)
    cell = 16 * S
    rx, ry = np.abs(lx % cell - cell / 2), np.abs(ly % cell - cell / 2)
    knob = np.where((seam > 4.0) & (seam < 12.0), np.clip(2.3 - np.hypot(rx, ry) / S, 0.0, 1.0), 0.0)
    height = np.maximum(0.5 * np.clip((seam - 0.6) / 1.2, 0.0, 1.0), knob).astype(np.float32)
    img = B.carve(img, height, S, depth=1.8, light=0.55)
    return calm(B.tone(img, -0.5 * B.cut(0.55 - seam, 0.0)), value, contrast), S


def trim(rng, W, H, *, base, dentil=True, inlay=None, metal=False, value=0.55, contrast=0.08, S=2):
    """Moulding strip: bevelled bands every 32 units, dentils or a coloured inlay between them."""
    w, h, yy, xx = sheet(W, H, S)
    lv = (yy % (32 * S)) / S
    height = np.where((lv < 4) | (lv > 28), 1.0, np.where((lv < 7) | (lv > 25), 0.5, 0.0))
    if dentil:
        height = np.where((((xx / S) % 16) < 9) & (lv > 16) & (lv < 25), 0.8, height)
    img = B.metal(rng, w, h, base) if metal else B.stone(rng, w, h, base)
    if inlay is not None:
        img = B.over(img, inlay, 0.8 * ((lv > 10) & (lv < 15)))
    return calm(B.carve(img, height.astype(np.float32), S, depth=2.6, light=0.5), value, contrast), S


def facets(rng, w, h, cells, S, jitter=0.95):
    """(tone -1..1, distance to the edge in units, id) of the flat faces of broken rock: each looks its own way."""
    f1, f2, ids = N.worley(rng, h, w, max(2, round(cells * h / w)), cells, jitter=jitter)
    wx, wy = ((B.cloud(rng, w, h, cells * 2) - 0.5) * 0.45 * w / cells for _ in range(2))
    gap = N.warp(f2 - f1, wx, wy) * 0.5 / S
    ids = N.warp_nearest(ids, wx, wy)
    return np.round(per_id(rng, ids, -1.49, 1.49)) / 1.5, gap, ids


def rock(rng, W, H, *, stops, value=0.42, contrast=0.07, S=2):
    """Rough rock face: large and small facets, pen lines where they break."""
    w, h = W * S, H * S
    big, gap, _ = facets(rng, w, h, max(3, W // 36), S)
    small, chip, _ = facets(rng, w, h, max(6, W // 15), S)
    img = C.ramp(np.clip(0.5 + 0.17 * big + 0.09 * small, 0, 1), stops)
    img = B.daub(rng, img, 10, 0.03, 3, 1.3)
    face, _ = B.facing(gap)
    broken = B.cloud(rng, w, h, 9, 1.0, 2)
    img = B.tone(img, 0.16 * B.cut(1.5 * broken - gap + 0.3, 0.0) * B.cut(face, 0.25))
    img = B.tone(img, -0.12 * B.cut(0.30 * broken - chip, 0.0))
    return calm(B.tone(img, -0.42 * B.cut(0.95 * broken - gap, 0.0)), value, contrast), S


# ---- Special painters ----

def _glow(img, m, S, colour, amounts=((4.2, 0.22), (2.2, 0.36), (1.0, 0.55))):
    """A drawn halo round the shapes ``m``: rings of light with hard edges (radius in units, strength)."""
    for radius, strength in amounts:
        soft = B.blur(m, radius * S)
        img = B.over(img, colour, strength * B.cut(soft, 0.10))
    return img


def glow_cracks(rng, W, H, *, rock_stops, hot, core, S=2):
    """Dark stone floor split by glowing cracks (fullbright accent)."""
    w, h = W * S, H * S
    tint, gap, _ = facets(rng, w, h, 5, S, 0.85)
    img = C.ramp(np.clip(0.38 + 0.12 * tint, 0, 1), rock_stops) * 0.7
    img = B.daub(rng, img, 11, 0.06, 3)
    wide = 0.6 + 1.2 * B.cloud(rng, w, h, 6, 1.0, 3)
    for reach, colour, strength in ((3.4, hot, 0.25), (2.1, hot, 0.55), (1.25, hot, 0.95), (0.55, core, 1.0)):
        img = B.over(img, colour, strength * B.cut(reach * wide - gap, 0.0))
    return img, S


def liquid(rng, W, H, *, stops, crest, web=0.55, S=2):
    """A drawn liquid surface (water, murky water, lava): flat swells under a net of crests."""
    w, h = W * S, H * S
    img = C.ramp(np.clip(0.5 + 0.30 * B.steps(B.cloud(rng, w, h, 3, 1.6, 4), 5), 0, 1), stops)
    f1, f2, _ = N.worley(rng, h, w, 6, 5, jitter=0.9)
    wx, wy = ((B.cloud(rng, w, h, 7) - 0.5) * 22 * S for _ in range(2))
    gap = N.warp(f2 - f1, wx, wy) * 0.5 / S
    wide = B.cloud(rng, w, h, 5, 1.0, 3)
    img = B.over(img, crest, 0.45 * web * B.cut(3.2 * wide - gap, 0.0))
    return B.over(img, crest, web * B.cut(1.5 * wide - gap, 0.0)), S


def runes(rng, W, H, *, stone, glow, core, S=2):
    """Dark stone band with a row of original glowing glyphs (fullbright)."""
    w, h = W * S, H * S
    img = ORN.stone(rng, w, h, stone)
    im = Image.new("L", (w, h), 0)
    dr = ImageDraw.Draw(im)
    lw = max(1, round(1.5 * S))
    n = W // 32
    for i in range(n):
        cx, cy = (i + 0.5) * w / n, h / 2
        r = 9.5 * S
        dr.ellipse([cx - r, cy - r, cx + r, cy + r], outline=255, width=lw)
        kind = int(rng.integers(0, 4))
        if kind == 0:
            dr.line([(cx, cy - 1.25 * r), (cx, cy + 1.25 * r)], fill=255, width=lw)
            dr.polygon([(cx, cy - 4 * S), (cx + 4 * S, cy), (cx, cy + 4 * S), (cx - 4 * S, cy)], fill=255)
        elif kind == 1:
            for a in (0, 120, 240):
                dr.arc([cx - r + 3 * S, cy - r + 3 * S, cx + r - 3 * S, cy + r - 3 * S], a - 90, a, fill=255, width=lw)
            dr.ellipse([cx - 2 * S, cy - 2 * S, cx + 2 * S, cy + 2 * S], fill=255)
        elif kind == 2:
            for k in range(4):
                a = np.pi / 2 * k
                dr.polygon([(cx + 7 * S * np.cos(a), cy + 7 * S * np.sin(a)),
                            (cx + 1.6 * S * np.cos(a + 0.8), cy + 1.6 * S * np.sin(a + 0.8)),
                            (cx + 1.6 * S * np.cos(a - 0.8), cy + 1.6 * S * np.sin(a - 0.8))], fill=255)
        else:
            dr.ellipse([cx - 3.4 * S, cy - 3.4 * S, cx + 5.8 * S, cy + 5.8 * S], fill=255)
            dr.ellipse([cx - 1.2 * S, cy - 4.0 * S, cx + 6.6 * S, cy + 4.0 * S], fill=0)
        for s_ in (-1, 1):
            q = cx + s_ * 16 * S
            dr.polygon([(q, cy - 2 * S), (q + 1.6 * S, cy), (q, cy + 2 * S), (q - 1.6 * S, cy)], fill=255)
    for y in (2.5 * S, h - 2.5 * S):
        dr.line([(0, y), (w, y)], fill=255, width=max(1, round(1.2 * S)))
    m = np.asarray(im, np.float32) / 255.0
    return B.over(_glow(img, m, S, glow, ((3.6, 0.22), (2.0, 0.35), (0.9, 0.7))), core, m), S


def stained_glass(rng, W, H, *, palette, lead=(30, 26, 32), S=2):
    """Leaded glass (lit from behind: fullbright): a rose of petals over a field of quarries, each pane with a drawn
    light."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = (xx - w / 2) / S, yy / S
    r, a = np.hypot(x, y - 0.27 * H), np.arctan2(y - 0.27 * H, x)
    big, small = 0.42 * W, 0.16 * W
    petal = np.floor((a / (2 * np.pi) + 0.5) * 8).astype(int) % 8
    side, down = np.floor((x + W) / 13).astype(int), np.floor(y / 17).astype(int)
    ids = np.where(r < small, 0, np.where(r < big, 1 + petal + 8 * (r > 0.30 * W), 20 + side + 16 * down))
    colours = np.stack([C.rgb(c) for c in palette])
    img = colours[(ids * 7 + (ids // 8)) % len(colours)] * per_id(rng, ids, 0.86, 1.12)[..., None]
    img = B.daub(rng, img, 6, 0.10, 3, 0.8)
    turn = np.abs(((a / (2 * np.pi) + 0.5) * 8) % 1.0 - 0.5)
    ring = np.minimum(np.minimum(np.abs(r - small), np.abs(r - big)), np.abs(r - 0.30 * W))
    spoke = np.where((r > small) & (r < big), (0.5 - turn) * r * 2 * np.pi / 8, 9.0)
    quarry = np.where(r > big, np.minimum(np.abs((x + W) % 13 - 6.5) * -1 + 6.5, np.abs(y % 17 - 8.5) * -1 + 8.5), 9.0)
    gap = np.minimum(np.minimum(ring, spoke), quarry)
    img = B.tone(img, 0.28 * B.cut(2.6 - gap, 0.0) * B.cut(B.facing(gap)[0], 0.2))
    frame = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy)) / S < 3.2
    return B.over(img, lead, np.maximum(B.cut(0.85 - gap, 0.0), frame)), S


def night_window(rng, W, H, S=2):
    """Mullioned window onto a starry night sky with a moon (fullbright accent)."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    t = np.clip(y / H + 0.10 * B.steps(B.cloud(rng, w, h, 3, 2.0, 3), 3), 0, 1)
    img = C.ramp(np.round(t * 6) / 6, [(0.0, (16, 22, 62)), (0.6, (40, 52, 118)), (1.0, (92, 84, 160))])
    f1, _, ids = N.worley(rng, h, w, 14, 7, jitter=0.95)
    img = B.over(img, (236, 240, 255), B.cut(per_id(rng, ids, 0.0, 1.0) ** 3 * 1.1 - f1 / S, 0.0))
    moon = np.minimum(8.5 - np.hypot(x - 0.70 * W, y - 0.20 * H), np.hypot(x - 0.76 * W, y - 0.175 * H) - 7.0)
    img = B.over(img, (255, 244, 206), B.cut(moon, 0.0))
    bars = np.minimum(np.minimum(np.abs(x - W / 2) - 2.2, np.abs(y - 0.4 * H) - 2.2),
                      np.minimum(np.minimum(x, W - x), np.minimum(y, H - y)) - 4.5)
    m = B.cut(-bars, 0.0)
    wood_ = B.stone(rng, w, h, (96, 72, 58))
    return C.lerp(img, B.carve(wood_, m, S, depth=1.6, light=0.6), m[..., None]), S


BOOKS = [(128, 48, 46), (50, 84, 66), (62, 68, 118), (142, 108, 58), (96, 62, 50), (92, 58, 96), (118, 104, 84)]


def book_spines(rng, W, H, S=2):
    """Two shelves of books on dark wood (a prop face: muted colours): some lean, some lie, gold bands and labels."""
    w, h = W * S, H * S
    img = B.tone(ORN.wood(rng, w, h, [(0.0, (40, 26, 24)), (1.0, (74, 48, 38))]), -0.35)
    shelf = H // 2
    for s in range(2):
        foot, x = (s + 1) * shelf, 0.0
        while x < W - 2:
            wide = float(rng.integers(5, 12))
            wide = min(wide, W - x)
            high = float(rng.uniform(0.60, 0.84)) * shelf
            colour = tuple(int(c * rng.uniform(0.86, 1.12)) for c in BOOKS[int(rng.integers(len(BOOKS)))])
            _book(img, S, x, foot - high, wide, high, colour, rng)
            x += wide + (float(rng.uniform(2, 6)) if rng.random() < 0.08 else 0.0)
        y0, y1 = round((foot - shelf) * S), round((foot - shelf + 7) * S)
        board = ORN.wood(rng, h, w, [(0.0, (92, 58, 42)), (1.0, (140, 94, 62))]).transpose(1, 0, 2)
        img[y0:y1] = B.tone(board[y0:y1], 0.0)
        img[y0:y0 + S] = B.tone(img[y0:y0 + S], 0.25)
        img[y1 - S:y1] = B.tone(img[y1 - S:y1], -0.35)
        img[y1:y1 + 4 * S] = B.tone(img[y1:y1 + 4 * S], -0.42)
    return img, S


def _book(img, S, x, y, wide, high, colour, rng) -> None:
    """One spine: a rounded back with a light and a shade, bands, a label."""
    x0, x1, y0, y1 = (round(v * S) for v in (x, x + wide, y, y + high))
    part = img[y0:y1, x0:x1]
    if part.size == 0:
        return
    u = (np.arange(x1 - x0) + 0.5) / (x1 - x0)
    v = (np.arange(y1 - y0) + 0.5) / (y1 - y0)
    amount = 0.24 * ((u > 0.16) & (u < 0.34)) - 0.26 * (u > 0.74) - 0.6 * ((u > 0.94) | (u < 0.05))
    part[:] = B.tone(np.broadcast_to(C.rgb(colour), part.shape), np.broadcast_to(amount, part.shape[:2]))
    gold = C.rgb((222, 182, 96))
    for at in (0.10, 0.16, 0.84) if rng.random() < 0.6 else (0.12, 0.88):
        part[np.abs(v - at) < 0.010] = gold * 0.95
    if wide > 7 and rng.random() < 0.7:
        label = (v > 0.26) & (v < 0.44)
        part[np.ix_(label, (u > 0.12) & (u < 0.90))] = C.rgb((226, 208, 170))
        part[np.ix_((np.abs(v - 0.33) < 0.012) | (np.abs(v - 0.38) < 0.012), (u > 0.25) & (u < 0.75))] = C.rgb((90, 60, 50))
    part[:S] = B.tone(part[:S], -0.35)


def shingles(rng, W, H, *, palette, row=16, value=0.42, contrast=0.08, S=2):
    """Overlapping roof tiles with rounded tails: each row throws a shadow on the next."""
    w, h, yy, xx = sheet(W, H, S)
    wide, rows = row * 0.75, H // row
    n = round(W / wide)
    wide = W / n
    img = np.zeros((h, w, 3), np.float32)
    depth = np.full((h, w), 99.0, np.float32)
    x, y = xx / S, yy / S
    for r in range(-1, rows + 1):                               # upper rows lie over the lower ones
        shift = 0.5 * (r % 2)
        k = np.floor(x / wide - shift).astype(int)
        u = (x / wide - shift) - k - 0.5
        ids = (k % n) + n * (r % rows)
        jag = per_id(np.random.default_rng(int(rng.integers(1 << 30)) if r == -1 else 17), ids, -0.9, 0.9)
        tail = (r + 1) * row + 0.5 * row + jag - 0.42 * row * (2.0 * np.abs(u)) ** 2.4
        on = (y < tail) & (depth > 50.0)
        depth = np.where(on, tail - y, depth)
        colour = np.stack([C.rgb(c) for c in palette])[(ids * 7919 % 101) % len(palette)]
        shade = 0.10 * (((ids * 104729) % 17) / 16.0 - 0.5)
        flat_ = B.tone(colour, shade.astype(np.float32))
        side = 0.5 - np.abs(u)
        flat_ = B.tone(flat_, (0.10 * ((u < -0.18) & (u > -0.36)) - 0.42 * (side * wide < 0.5)).astype(np.float32))
        img = np.where(on[..., None], flat_, img)
    img = B.tone(img, 0.16 * B.cut(depth, 0.7) * B.cut(-depth, -1.8) - 0.45 * B.cut(-depth, -0.7))
    over_ = np.roll(depth, round(2.4 * S), 0)
    img = B.tone(img, -0.24 * (over_ < 2.4) * (depth > 2.4))
    return calm(B.daub(rng, img, 5, 0.05, 3), value, contrast), S


def canvas(rng, W, H, *, base, rope=(120, 98, 66), value=0.5, contrast=0.06, S=2):
    """Woven cloth in broad folds, with an optional rope seam every 64 units."""
    w, h, yy, xx = sheet(W, H, S)
    img = np.broadcast_to(C.rgb(base), (h, w, 3)).astype(np.float32)
    img = B.daub(rng, img, 3, 0.05, 4, 2.6)
    thread = ((xx / S) % 2.0 < 0.5) | ((yy / S) % 2.0 < 0.5)
    img = B.tone(img, -0.035 * thread)
    if rope is not None:
        at = np.abs((yy / S) % 64 - 32)
        img = B.tone(img, -0.18 * B.cut(5.0 - at, 0.0))
        twist = ((xx + 1.2 * yy) / S) % 5.0
        cord = B.tone(np.broadcast_to(C.rgb(rope), img.shape), 0.22 * (twist < 1.8) - 0.40 * (twist > 4.2))
        img = C.lerp(img, cord, B.cut(2.8 - at, 0.0)[..., None])
    return calm(img, value, contrast), S


def _folds(rng, w, h, S, pitch, reach=1.0):
    """Hanging folds: -1 (in the shade), 0, 1 (lit) in vertical stripes that wander and fade toward the top."""
    yy, xx = grid(h, w)
    phase = xx / S / pitch + 0.35 * B.cloud(rng, w, h, 2, 0.3, 3)
    wave = np.sin(2 * np.pi * phase) + 0.45 * np.sin(4 * np.pi * phase + 1.3)
    grow = np.clip(0.25 + reach * yy / h, 0, 1)
    return B.cut(wave * grow, 0.55) - B.cut(-wave * grow, 0.45) - 0.6 * B.cut(-wave * grow, 0.95)


def _flame(dr, cx, cy, r, fill=255, inner=0):
    """The Covenant's flame: one body with two licks, hollow round a drop."""
    body = [(0.0, -1.25), (0.22, -0.78), (0.62, -0.92), (0.50, -0.42), (0.86, 0.02), (0.74, 0.58), (0.34, 0.92),
            (0.0, 1.0), (-0.34, 0.92), (-0.74, 0.58), (-0.80, 0.0), (-0.44, -0.36), (-0.36, -0.76), (-0.12, -0.70)]
    drop = [(0.02, -0.34), (0.34, 0.20), (0.32, 0.56), (0.0, 0.78), (-0.32, 0.56), (-0.32, 0.22)]
    dr.polygon([(cx + r * x, cy + r * y) for x, y in smooth_outline(body)], fill=fill)
    dr.polygon([(cx + r * x, cy + r * y) for x, y in smooth_outline(drop)], fill=inner)


def _lantern(dr, cx, cy, r, fill=255, inner=0):
    """The Wardens' lantern: a ring, a cap, a cage with a burning star."""
    dr.ellipse([cx - 0.24 * r, cy - 1.30 * r, cx + 0.24 * r, cy - 0.82 * r], outline=fill, width=max(1, round(0.10 * r)))
    dr.polygon([(cx - 0.55 * r, cy - 0.52 * r), (cx, cy - 0.98 * r), (cx + 0.55 * r, cy - 0.52 * r)], fill=fill)
    dr.polygon([(cx - 0.52 * r, cy - 0.46 * r), (cx + 0.52 * r, cy - 0.46 * r), (cx + 0.66 * r, cy + 0.66 * r),
                (cx - 0.66 * r, cy + 0.66 * r)], fill=fill)
    dr.polygon([(cx - 0.36 * r, cy - 0.32 * r), (cx + 0.36 * r, cy - 0.32 * r), (cx + 0.46 * r, cy + 0.52 * r),
                (cx - 0.46 * r, cy + 0.52 * r)], fill=inner)
    dr.polygon(HANG.star_points(cx, cy + 0.12 * r, 0.40 * r, 0.14 * r, 4), fill=fill)
    dr.rectangle([cx - 0.74 * r, cy + 0.72 * r, cx + 0.74 * r, cy + 0.92 * r], fill=fill)


def smooth_outline(points, steps=6):
    """A closed outline bent smoothly through its points."""
    return [tuple(p) for p in spline(points, steps, closed=True)]


def banner(rng, W, H, cloth, dark, trim_col, emblem, S=2):
    """A team's banner: folds, a double border, the emblem in a ring, a swallow tail."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    img = np.broadcast_to(C.rgb(cloth), (h, w, 3)).astype(np.float32)
    side = np.minimum(np.minimum(x, W - x), y - 6)
    img = B.over(img, trim_col, B.cut(4.2 - side, 0.0) + B.cut(0.6 - np.abs(side - 6.2), 0.0))
    cx, cy, r = w / 2, h * 0.42, 15.5 * S
    m = ORN.mask(w, h, lambda dr, ox, oy: (_flame if emblem == "flame" else _lantern)(dr, cx, cy, r), wrap=False)
    ring = np.abs(np.hypot(xx - cx, yy - cy) / S - 21.0)
    img = B.over(img, dark, np.maximum(m, B.cut(1.0 - ring, 0.0)))
    for k in range(3):                                          # tassel-like darts under the emblem
        away = np.abs(x - W / 2) + 0.55 * np.abs(y - (0.68 * H + 9 * k))
        img = B.over(img, dark if k % 2 else trim_col, B.cut(3.6 - 0.8 * k - away, 0.0))
    img = B.tone(img, 0.16 * _folds(rng, w, h, S, 15.0))
    img = B.over(img, (96, 70, 48), B.cut(4.5 - y, 0.0))
    img = B.tone(img, 0.28 * B.cut(2.0 - y, 0.0) - 0.35 * B.cut(y, 3.6) * B.cut(-y, -5.2))
    tail = (H - 18.0) + np.abs(x - W / 2) * 0.62 - y
    return B.over(B.tone(img, -0.5 * B.cut(0.9 - np.abs(tail), 0.0)), (28, 24, 26), B.cut(-tail, 0.0)), S


def skill_trim(rng, W, H, S=2):
    """The one skill-route trim of every map: a pale stone lip with ochre chevrons pointing up."""
    w, h, yy, xx = sheet(W, H, S)
    y = yy / S
    img = B.stone(rng, w, h, (164, 154, 140))
    band = np.minimum(y - 14, 50 - y)
    chev = ((xx / S + np.abs(y - 32)) // 8) % 2 == 0
    inside = np.where(chev[..., None], C.rgb((232, 178, 58)), C.rgb((74, 62, 62)))
    img = C.lerp(img, inside, B.cut(band, 0.0)[..., None])
    return B.carve(img, np.where(band > 0, 0.0, 1.0).astype(np.float32), S, depth=2.2, light=0.6), S


def lamp_light(rng, W, H, S=2):
    """Bright amber light: candle flames and lantern panes."""
    t = 0.5 + 0.5 * B.steps(B.cloud(rng, W * S, H * S, 3, 0.7, 3), 4)
    return C.ramp(np.clip(t, 0, 1), [(0.0, (255, 158, 52)), (0.5, (255, 196, 92)), (1.0, (255, 236, 160))]), S


def pad_marker(rng, W, H, *, base, glow, core, S=2):
    """Round rune pad for floors (jump pads, teleporters): fullbright."""
    w, h, yy, xx = sheet(W, H, S)
    img = B.stone(rng, w, h, base, 0.3)
    r = np.hypot(xx - w / 2, yy - h / 2) / S / W
    a = np.arctan2(yy - h / 2, xx - w / 2) / (2 * np.pi)
    m = np.maximum(B.cut(0.016 - np.abs(r - 0.42), 0.0), B.cut(0.009 - np.abs(r - 0.37), 0.0))
    m = np.maximum(m, B.cut(0.012 - np.abs(r - 0.20), 0.0))
    dart = 0.030 * (1.0 - (r - 0.23) / 0.11) - np.abs((a * 8) % 1.0 - 0.5) * r * 2 * np.pi / 8
    m = np.maximum(m, B.cut(dart, 0.0) * (r > 0.23) * (r < 0.34))
    star = 0.15 * (0.42 + 0.58 * np.abs(np.cos(a * 4 * np.pi)) ** 3.0)
    m = np.maximum(m, B.cut(star - r, 0.0)).astype(np.float32)
    return B.over(_glow(img, m, S, glow), core, m), S


def door(rng, W, H, *, stops, iron_col=(62, 60, 72), S=2):
    """Heavy plank door with iron straps, studs and a ring (prop face)."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    img, _ = planks(rng, W, H, stops=stops, plank=16, vertical=True, nails=False, S=S, quiet=False)
    strap = np.zeros((h, w), np.float32)
    for at in (0.15, 0.5, 0.85):
        strap = np.maximum(strap, B.cut(4.6 - np.abs(y - at * H), 0.0))
        studs = 2.0 - np.hypot((x % 16) - 8, y - at * H)
        strap = np.maximum(strap, 0.75 * strap + 0.25 * np.clip(studs, 0, 1))
    img = B.over(img, iron_col, strap > 0.5)
    ring = np.abs(np.hypot(x - 0.80 * W, y - 0.60 * H) - 5.0)
    img = B.over(img, iron_col, B.cut(1.3 - ring, 0.0))
    height = np.maximum(strap, 0.9 * B.cut(1.3 - ring, 0.0))
    frame = np.minimum(np.minimum(x, W - x), np.minimum(y, H - y))
    img = B.tone(img, -0.30 * B.cut(5.0 - frame, 0.0))
    return B.carve(img, np.maximum(height, (frame < 5.0).astype(np.float32)), S, depth=1.8, light=0.6), S


# ---- Fittings every map shares ----

def crate(rng, W, H, *, stops, iron_col=(78, 74, 88), S=2):
    """One side of a packing crate: boards in a frame, a brace across, iron corners."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S / W, yy / S / H
    img, _ = planks(rng, W, H, stops=stops, plank=max(8, H // 4), nails=False, S=S, quiet=False)
    e = np.minimum(np.minimum(x, 1 - x), np.minimum(y, 1 - y))
    brace = B.cut(0.075 - np.abs(x - y) * 0.7071, 0.0)
    frame = B.cut(0.13 - e, 0.0)
    rail = B.wood(rng, w, h, stops, S)
    img = C.lerp(img, B.tone(rail, 0.10), np.maximum(brace, frame)[..., None])
    corner = B.cut(0.16 - np.maximum(np.minimum(x, 1 - x), np.minimum(y, 1 - y)), 0.0)
    img = B.over(img, iron_col, corner)
    bolt = np.hypot(np.minimum(x, 1 - x) - 0.075, np.minimum(y, 1 - y) - 0.075) < 0.022
    height = np.maximum(np.maximum(0.55 * brace, 0.7 * frame), np.maximum(0.9 * corner, bolt)).astype(np.float32)
    return B.carve(img, height, S, depth=2.2, light=0.55), S


def beam(rng, W, H, *, stops, S=2):
    """One squared timber along V with chamfered edges and a drying crack."""
    w, h, yy, xx = sheet(W, H, S)
    img = B.wood(rng, w, h, stops, S)
    e = np.minimum(xx, w - xx) / S
    split = 0.55 * np.clip(1.0 - np.abs(yy / h - 0.45) / 0.3, 0, 1) + 0.4 * (B.cloud(rng, w, h, 3, 1.0, 4) - 0.5)
    lean = np.abs(xx / S - 0.42 * W - 3.0 * np.sin(2 * np.pi * yy / h))
    img = B.tone(img, -0.45 * B.cut(split - lean, 0.0))
    return B.tone(img, np.where(xx < w / 2, 0.14, -0.20) * B.cut(3.2 - e, 0.0) - 0.4 * B.cut(0.5 - e, 0.0)), S


def ladder(rng, W, H, *, stops, S=2):
    """Rungs every 16 units between two rails, before a dark recess."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, (yy / S) % 16.0
    back = B.daub(rng, np.broadcast_to(C.rgb((40, 34, 40)), (h, w, 3)).astype(np.float32), 4, 0.12)
    rail = np.minimum(np.minimum(np.abs(x - 12.0), np.abs(x - 52.0)), 9.0) < 4.0
    rung = (np.abs(y - 8.0) < 2.2) & (x > 12) & (x < 52)
    img = np.where(rung[..., None], B.wood(rng, h, w, stops, S).transpose(1, 0, 2), back)
    img = np.where(rail[..., None], B.wood(rng, w, h, stops, S), img)
    height = np.where(rail, 1.0, np.where(rung, 0.7, 0.0)).astype(np.float32)
    return B.carve(img, height, S, depth=3.0, light=0.55, occlusion=0.6), S


def grating(rng, W, H, *, base, period=16, bar=4, S=2):
    """Wrought iron bars with a knob at every crossing; the rest is air (RGBA cut-out)."""
    w, h, yy, xx = sheet(W, H, S)
    lx, ly = (np.abs((v / S + bar / 2) % period - bar / 2) for v in (xx, yy))
    knob = np.hypot(lx, ly) < 0.95 * bar
    alpha = ((lx < bar / 2) | (ly < bar / 2) | knob).astype(np.float32)
    height = np.where(knob, 1.0, np.clip((bar / 2 - np.minimum(lx, ly)) / 1.2, 0.0, 0.6)).astype(np.float32)
    return B.carve(B.stone(rng, w, h, base, 0.2), height, S, depth=1.6, light=0.7), S, alpha


# The site letters: outlines in a box of 2 x 2 about the middle (y down), and the holes in them.
LETTERS = {
    "A": ([(-0.16, -1.0), (0.24, -1.0), (0.82, 0.72), (1.0, 0.78), (1.0, 1.0), (0.32, 1.0), (0.32, 0.78), (0.44, 0.72),
           (0.32, 0.34), (-0.34, 0.34), (-0.48, 0.72), (-0.34, 0.78), (-0.34, 1.0), (-1.0, 1.0), (-1.0, 0.78),
           (-0.82, 0.72)], [[(-0.02, -0.52), (0.24, 0.10), (-0.26, 0.10)]]),
    "B": ([(-0.86, -1.0), (0.18, -1.0), (0.56, -0.92), (0.76, -0.68), (0.76, -0.36), (0.60, -0.12), (0.40, -0.03),
           (0.70, 0.08), (0.90, 0.34), (0.90, 0.62), (0.70, 0.88), (0.30, 1.0), (-0.86, 1.0), (-0.86, 0.78),
           (-0.66, 0.72), (-0.66, -0.72), (-0.86, -0.78)],
          [[(-0.26, -0.74), (0.12, -0.74), (0.32, -0.60), (0.32, -0.34), (0.12, -0.20), (-0.26, -0.20)],
           [(-0.26, 0.10), (0.20, 0.10), (0.44, 0.24), (0.44, 0.58), (0.20, 0.74), (-0.26, 0.74)]]),
}


def _letter(w, h, letter, r):
    """The mask of a site letter of the radius r (samples) in the middle."""
    outline, holes = LETTERS[letter]

    def shape(dr, ox, oy):
        for part, fill in ((outline, 255), *((hole, 0) for hole in holes)):
            dr.polygon([(w / 2 + r * x, h / 2 + r * y) for x, y in part], fill=fill)
    return ORN.mask(w, h, shape, wrap=False)


def marker(rng, W, H, *, accent, letter, palette, S=2):
    """Site floor marker: flagstones with an inlaid ring of darts and the site letter."""
    w, h, yy, xx = sheet(W, H, S)
    d, ids = slabs(rng, w, h, 5, S)
    img = B.laid(rng, ids, d, S, palette, (92, 84, 78), joint=0.9, edge=(1.2, 1.8))
    r = np.hypot(xx - w / 2, yy - h / 2) / S
    a = np.arctan2(yy - h / 2, xx - w / 2) / (2 * np.pi)
    dart = 4.2 * (1.0 - (r - 36.0) / 9.0) - np.abs((a * 16) % 1.0 - 0.5) * r * 2 * np.pi / 16
    m = np.maximum(B.cut(3.4 - np.abs(r - 53.0), 0.0), B.cut(0.8 - np.abs(r - 47.5), 0.0))
    m = np.maximum(m, B.cut(dart, 0.0) * (r > 36.0) * (r < 45.0))
    img = B.over(img, accent, 0.12 * B.cut(34.0 - r, 0.0))
    letter_ = _letter(w, h, letter, 25.0 * S)
    img = ORN.gilded(rng, img, accent, np.maximum(m, letter_))
    return B.carve(img, 0.6 * np.maximum(m, letter_), S, depth=1.8, light=0.45), S


def sign(rng, W, H, *, accent, letter, stops, S=2):
    """A wooden plaque with a big site letter in a painted frame, for the site entrances."""
    w, h, yy, xx = sheet(W, H, S)
    img, _ = planks(rng, W, H, stops=stops, plank=16, nails=False, S=S, quiet=False)
    e = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy)) / S
    frame = np.maximum(B.cut(4.6 - e, 0.0), B.cut(0.7 - np.abs(e - 7.0), 0.0))
    letter_ = _letter(w, h, letter, 0.30 * W * S)
    img = B.tone(img, -0.25 * B.cut(B.blur(letter_, 1.6 * S), 0.16))
    img = ORN.gilded(rng, img, accent, np.maximum(frame, letter_))
    return B.carve(img, np.maximum(0.8 * frame, letter_), S, depth=2.0, light=0.55), S


def glyph(rng, W, H, *, stone, glow, core, S=2):
    """One warding sign in a ring on dark stone (fullbright)."""
    w, h = W * S, H * S
    img = B.stone(rng, w, h, stone, 0.3)
    c, lw = w / 2, round(1.9 * S)

    def shape(dr, ox, oy):
        r = 24 * S
        dr.ellipse([c - r, c - r, c + r, c + r], outline=255, width=lw)
        dr.line([(c, c - 17 * S), (c, c + 17 * S)], fill=255, width=lw)
        for y in (-4, 9):
            dr.line([(c - 10 * S, c + y * S), (c, c + (y - 9) * S), (c + 10 * S, c + y * S)], fill=255, width=lw)
        for k in range(4):
            a = np.pi / 4 + k * np.pi / 2
            dr.polygon(HANG.star_points(c + np.cos(a) * r, c + np.sin(a) * r, 5 * S, 2 * S, 4), fill=255)
    m = ORN.mask(w, h, shape, wrap=False)
    return B.over(_glow(img, m, S, glow), core, m), S


def magic_circle(img, cx, cy, r, glow, core):
    """A drawn magic circle of the radius r (samples) laid over ``img``: rings, a seven-pointed star, signs between the
    rings, darts round it; everything in thin bright lines with a halo of ``glow``."""
    h, w = img.shape[:2]
    im = Image.new("L", (w, h), 0)
    dr = ImageDraw.Draw(im)
    thin, bold = max(1, round(0.010 * r)), max(1, round(0.020 * r))

    def ring(k, width, x=cx, y=cy):
        dr.ellipse([x - k * r, y - k * r, x + k * r, y + k * r], outline=255, width=width)

    def at(k, a):
        return cx + k * r * np.sin(a), cy - k * r * np.cos(a)
    for k, width in ((1.0, bold), (0.95, thin), (0.76, bold), (0.36, thin), (0.31, bold)):
        ring(k, width)
    points = [at(0.755, 2 * np.pi * 3 * k / 7) for k in range(8)]
    dr.line(points, fill=255, width=bold)
    for k in range(7):
        a = 2 * np.pi * k / 7
        dr.polygon([at(1.0, a - 0.045), at(1.10, a), at(1.0, a + 0.045)], fill=255)
        ring(0.075, thin, *at(0.52, a + np.pi / 7))
    for k in range(28):                                         # signs: strokes and dots in turn
        a = 2 * np.pi * (k + 0.5) / 28
        if k % 4 == 3:
            x, y = at(0.855, a)
            dr.ellipse([x - 2 * thin, y - 2 * thin, x + 2 * thin, y + 2 * thin], fill=255)
            continue
        dr.line([at(0.80, a), at(0.91, a)], fill=255, width=thin)
        side = 1 if k % 4 == 0 else -1
        dr.line([at(0.91, a), at(0.86, a + 0.055 * side)], fill=255, width=thin)
        if k % 4 == 2:
            dr.line([at(0.80, a), at(0.85, a + 0.055)], fill=255, width=thin)
    dr.polygon(HANG.star_points(cx, cy, 0.26 * r, 0.09 * r, 8), fill=255)
    m = np.asarray(im, np.float32) / 255.0
    return B.over(_glow(img, m, r / 60.0, glow), core, m)
