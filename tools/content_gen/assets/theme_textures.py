"""Theme texture sets of the five pre-alpha maps (PREALPHA_PLAN §4.3, §4.4, §6)
and the kit textures every map shares.

One set per map, flat namespace, names <= 15 characters:

  ak_  Ashford Keep      castle at golden hour: sandstone, plaster, timber,
                         flagstones, yard cobbles, grass, roof tile, door
  mw_  Mirewood Abbey    ruined monastery in a marsh: mossy stone, worn
                         flagstones, boardwalk, mud, reeds, stained glass,
                         murky water (*mw_water)
  vt_  Spire of Vel'Thar mage academy: marble, panelling, checker floor,
                         carpet, parquet, book spines, brass, glowing runes,
                         night window
  ef_  Emberforge        dwarven forge: cut basalt, rough rock, iron plate and
                         grate, bronze, ember cracks, lava (*ef_lava), sooty
                         timber
  fm_  Frostmere Harbor  frozen port: tarred timber, harbour stone, frosted
                         cobbles, ice, snow, canvas, crate and barrel faces,
                         shingles, ship deck
  kit_ shared            team banners in the pre-alpha colours (Covenant
                         crimson, Wardens sky blue), the one skill-route trim
                         (principles P22/P23), the jump-pad and teleporter
                         markings

**Visibility (PREALPHA_PLAN §6, principles P33-P36).** Every texture whose
role is ``wall`` or ``floor`` is mid-tone and calm: :func:`calm` sets its
mean value (HSV V) and caps its contrast, so light-clothed Wardens and
dark-clothed Covenant both stand out against it. The asset validator checks
the result on the PNG (``validate.check_theme_textures``). Emissive textures
(runes, ember cracks, lava, windows, glass) are accents for floors and for
surfaces above head height.

Each painter returns ``(img, S)``: a float RGB image authored at ``S`` times
the target size, which :mod:`assets.textures` box-downsamples and quantises
to 64 colours. Random streams are seeded from the texture name.
"""

from __future__ import annotations

from typing import Callable

import numpy as np
from PIL import Image, ImageDraw

from . import common as C
from . import hangings as HANG
from . import noise as N
from . import ornament as ORN
from .paint import calm, cracks, grid, moss_tint, per_id, pick, planks, running_bond, speckle

#: Visibility band of the theme walls and floors (PREALPHA_PLAN §6):
#: mean HSV value, maximum luma standard deviation (contrast) and maximum
#: high-frequency luma deviation (busy patterns) of the 8-bit PNG.
VALUE_RANGE = (0.35, 0.65)
MAX_CONTRAST = 0.09
MAX_BUSY = 0.05
#: Gaussian sigma (texels) separating "high frequency" from the pattern.
BUSY_SIGMA = 3.0

# Team colours (PREALPHA_PLAN §5, D-40).
CRIMSON = (153, 20, 26)
SKY_BLUE = (140, 199, 250)


# ===========================================================================
# Parametric painters
# ===========================================================================

def ashlar(rng, W, H, *, palette, row, widths, mortar, joint=1.4, moss=None, soot=0.0,
           value=0.5, contrast=0.07, S=2):
    """Cut-stone wall in running bond."""
    w, h = W * S, H * S
    ids, dist = running_bond(rng, w, h, row * S, widths, S)
    d = dist / S + N.spectral(rng, h, w, beta=2.2) * 0.8
    stone_m = C.smoothstep(joint - 0.4, joint + 0.5, d)
    surf = N.fbm(rng, h, w, 5, 5)
    stone = pick(rng, ids, palette) * per_id(rng, ids, 0.92, 1.07)[..., None]
    stone = stone * (0.86 + 0.26 * surf[..., None])
    stone *= (1.0 - 0.22 * np.exp(-np.clip(d - joint, 0, None) / 2.5))[..., None]
    stone *= (1.0 - 0.3 * cracks(rng, w, h, 4, 14, 3.0 * S, max(1, S // 2)))[..., None]
    if moss:
        col, a = moss_tint(rng, h, w, np.exp(-np.clip(d - joint, 0, None) / 6.0), moss[1], moss[0], surf)
        stone = C.lerp(stone, col, a)
    if soot:
        stone *= (1.0 - soot * C.smoothstep(0.5, 0.85, N.fbm(rng, h, w, 3, 4)))[..., None]
    mort = C.rgb(mortar) * (0.85 + 0.3 * N.fbm(rng, h, w, 8, 3)[..., None])
    return calm(C.lerp(mort, stone, stone_m[..., None]), value, contrast), S


def flagstones(rng, W, H, *, palette, cells, grout, grout_w=1.6, moss=None, worn=0.05, value=0.5,
               contrast=0.07, S=2):
    """Irregular flagstone floor (cellular)."""
    w, h = W * S, H * S
    f1, f2, cid = N.worley(rng, h, w, cells, cells, jitter=0.75)
    edge = (f2 - f1) / S + N.spectral(rng, h, w, beta=2.0) * 1.0
    stone_m = C.smoothstep(grout_w - 0.5, grout_w + 0.5, edge)
    surf = N.fbm(rng, h, w, 6, 5)
    stone = pick(rng, cid, palette) * per_id(rng, cid, 0.9, 1.07)[..., None]
    stone = stone * (0.86 + 0.26 * surf[..., None]) * (1 + worn * np.exp(-(f1 / S) / 22.0))[..., None]
    stone *= (1.0 - 0.25 * np.exp(-np.clip(edge - grout_w, 0, None) / 3.5))[..., None]
    stone *= (1.0 - 0.3 * cracks(rng, w, h, 5, 16, 3.0 * S, max(1, S // 2), wander=1.0))[..., None]
    if moss:
        col, a = moss_tint(rng, h, w, np.exp(-np.clip(edge - grout_w, 0, None) / 4.0), moss[1], moss[0], surf)
        stone = C.lerp(stone, col, a)
    g = C.rgb(grout) * (0.8 + 0.4 * N.fbm(rng, h, w, 10, 3)[..., None])
    return calm(C.lerp(g, stone, stone_m[..., None]), value, contrast), S


def cobbles(rng, W, H, *, palette, cells, gap, frost=None, value=0.5, contrast=0.07, S=2):
    """Rounded cobbles (setts) with a dome shading per stone."""
    w, h = W * S, H * S
    f1, f2, cid = N.worley(rng, h, w, cells, cells, jitter=0.7)
    edge = (f2 - f1) / S + N.spectral(rng, h, w, beta=2.0) * 0.7
    stone_m = C.smoothstep(1.2, 2.4, edge)
    dome = np.clip(1.0 - (f1 / S) / (0.6 * W / cells), 0.0, 1.0)
    surf = N.fbm(rng, h, w, 8, 4)
    stone = pick(rng, cid, palette) * per_id(rng, cid, 0.9, 1.08)[..., None]
    stone = stone * (0.82 + 0.16 * dome[..., None] + 0.14 * surf[..., None])
    g = C.rgb(gap) * (0.8 + 0.4 * N.fbm(rng, h, w, 10, 3)[..., None])
    img = C.lerp(g, stone, stone_m[..., None])
    if frost:
        fm = C.smoothstep(0.35, 0.7, N.fbm(rng, h, w, 5, 4)) * (1.0 - 0.6 * stone_m)
        img = C.lerp(img, C.rgb(frost), (0.7 * fm)[..., None])
    return calm(img, value, contrast), S


def ground(rng, W, H, *, stops, cells=4, octaves=6, pebbles=None, blades=None, value=0.45, contrast=0.06,
           S=2):
    """Soft natural ground (mud, snow, grass, plaster) from fractal noise."""
    w, h = W * S, H * S
    b = N.fbm(rng, h, w, cells, octaves)
    t = np.clip(0.15 + 0.75 * b + 0.06 * N.spectral(rng, h, w, beta=1.0), 0, 1)
    img = C.ramp(t, stops)
    if pebbles:
        f1, f2, cid = N.worley(rng, h, w, 12, 12, jitter=0.9)
        sel = per_id(rng, cid, 0, 1) < 0.35
        peb = (f1 / S < 2.2) & sel
        img[peb] = img[peb] * 0.4 + C.rgb(pebbles) * 0.6
    if blades:
        bl = cracks(rng, w, h, 260, 3, 1.5 * S, max(1, S // 2), wander=0.3)
        img = C.lerp(img, C.rgb(blades) * (0.8 + 0.4 * b[..., None]), (0.5 * bl)[..., None])
    img += speckle(rng, h, w, 0.01, -0.05, 0.03)[..., None]
    return calm(img, value, contrast), S


def plaster(rng, W, H, *, base, stain, value=0.55, contrast=0.05, S=2):
    w, h = W * S, H * S
    surf = N.fbm(rng, h, w, 4, 6)
    img = C.rgb(base) * (0.9 + 0.16 * surf[..., None])
    stain_m = C.smoothstep(0.55, 0.85, N.fbm(rng, h, w, 2, 4))
    img = C.lerp(img, C.rgb(stain), (0.45 * stain_m)[..., None])
    img *= (1.0 - 0.25 * cracks(rng, w, h, 3, 18, 2.5 * S, max(1, S // 2), wander=1.1))[..., None]
    return calm(img, value, contrast), S


def checker(rng, W, H, *, a, b, tile=64, grout=(70, 66, 60), veins=0.04, value=0.5, contrast=0.08, S=2):
    """Marble checker floor: two mid tones close in value (calm, readable)."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    t = tile * S
    parity = ((xx // t + yy // t) % 2).astype(np.float32)
    vein = 1.0 - np.abs(N.spectral(rng, h, w, beta=2.6))
    vein = C.smoothstep(0.85, 1.0, C.normalize01(N.warp(vein, N.spectral(rng, h, w, beta=3) * 8 * S,
                                                         N.spectral(rng, h, w, beta=3) * 8 * S)))
    surf = N.fbm(rng, h, w, 6, 4)
    img = C.lerp(C.rgb(a), C.rgb(b), parity[..., None]) * (0.94 + 0.1 * surf[..., None])
    img *= (1.0 - veins * 3.0 * vein)[..., None]
    lx, ly = xx % t, yy % t
    jd = np.minimum(np.minimum(lx, t - lx), np.minimum(ly, t - ly)) / S
    img = C.lerp(C.rgb(grout), img, C.smoothstep(0.6, 1.3, jd)[..., None])
    return calm(img, value, contrast), S


def marble(rng, W, H, *, base, vein, blocks=64, value=0.55, contrast=0.06, S=2):
    """Polished marble ashlar with soft veins."""
    w, h = W * S, H * S
    ids, dist = running_bond(rng, w, h, blocks * S, [64, 96, 128], S)
    v = 1.0 - np.abs(N.spectral(rng, h, w, beta=2.4))
    v = C.normalize01(N.warp(v, N.spectral(rng, h, w, beta=3) * 10 * S, N.spectral(rng, h, w, beta=3) * 10 * S))
    img = C.rgb(base) * per_id(rng, ids, 0.95, 1.05)[..., None]
    img = C.lerp(img, C.rgb(vein), (0.6 * C.smoothstep(0.8, 1.0, v))[..., None])
    img *= (1.0 - 0.3 * (dist / S < 0.8))[..., None]
    return calm(img, value, contrast), S


def panelling(rng, W, H, *, stops, frame=12, value=0.42, contrast=0.07, S=2):
    """Wood panelling: rails and stiles around recessed panels."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    img, _ = planks(rng, W, H, stops=stops, plank=W // 2, vertical=True, nails=False, S=S, quiet=False)
    pw = (W // 2) * S
    lx, ly = xx % pw, yy % h
    fr = frame * S
    inside = (lx > fr) & (lx < pw - fr) & (ly > fr) & (ly < h - fr)
    img = np.where(inside[..., None], img * 0.88, img * 1.06)
    bev = (np.abs(lx - fr) < 1.2 * S) | (np.abs(ly - fr) < 1.2 * S)
    img[bev & inside] *= 0.7
    return calm(img, value, contrast), S


def iron(rng, W, H, *, base=(84, 86, 92), rust=(118, 72, 44), plate=64, rust_amt=0.4, value=0.42, contrast=0.07,
         S=2):
    """Riveted iron plates."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    p = plate * S
    lx, ly = xx % p, yy % p
    seam = np.minimum(np.minimum(lx, p - lx), np.minimum(ly, p - ly)) / S
    pid = (yy // p).astype(int) * (w // p) + (xx // p).astype(int)
    mott = N.fbm(rng, h, w, 5, 5)
    img = C.rgb(base) * per_id(rng, pid, 0.93, 1.05)[..., None] * (0.86 + 0.24 * mott[..., None])
    rm = C.smoothstep(0.5, 0.8, N.fbm(rng, h, w, 6, 4)) * (np.exp(-seam / 6.0) + 0.3)
    img = C.lerp(img, C.rgb(rust) * (0.8 + 0.4 * mott[..., None]), np.clip(rust_amt * rm, 0, 0.7)[..., None])
    rx = np.minimum(lx % (16 * S), 16 * S - lx % (16 * S))
    ry = np.minimum(ly % (16 * S), 16 * S - ly % (16 * S))
    rivet = (seam > 2.0) & (seam < 6.0) & (np.hypot(rx, ry) / S < 1.6)
    img[rivet] = img[rivet] * 0.5 + 0.5 * C.rgb(base) * 1.4
    img[seam < 0.8] *= 0.45
    return calm(img, value, contrast), S


def trim(rng, W, H, *, base, band=(0.62, 3), dentil=True, inlay=None, value=0.55, contrast=0.08, S=2):
    """Moulding strip: bevelled bands, optional dentils or a coloured inlay."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    surf = N.fbm(rng, h, w, 4, 4)
    img = C.rgb(base) * (0.88 + 0.2 * surf[..., None])
    per = 32 * S
    lv = yy % per
    edge = (lv < band[1] * S) | (lv > per - band[1] * S)
    img[edge] *= band[0]
    if dentil:
        dm = ((xx // (8 * S)) % 2 == 0) & (lv > 21 * S) & (lv < 27 * S)
        img[dm] *= 0.8
    if inlay is not None:
        im = (lv > 12 * S) & (lv < 16 * S)
        img[im] = C.lerp(img[im], C.rgb(inlay), 0.7)
    img += speckle(rng, h, w, 0.006, -0.04, -0.01)[..., None]
    return calm(img, value, contrast), S


def rock(rng, W, H, *, stops, value=0.42, contrast=0.07, S=2):
    """Rough rock face: warped facets and open cracks."""
    w, h = W * S, H * S
    wx = N.spectral(rng, h, w, beta=3.2) * 9 * S
    wy = N.spectral(rng, h, w, beta=3.2) * 9 * S
    f1, f2, cid = N.worley(rng, h, w, 4, 4, jitter=0.95)
    cid = N.warp_nearest(cid, wx, wy)
    gap = N.warp(f2 - f1, wx, wy)
    base = N.fbm(rng, h, w, 3, 6, gain=0.58)
    t = np.clip(0.5 + per_id(rng, cid, -0.12, 0.12) + 0.45 * (base - 0.5), 0, 1)
    img = C.ramp(t, stops)
    crack = (1.0 - C.smoothstep(0.2 * S, 1.6 * S, gap)) * C.smoothstep(0.42, 0.62, N.fbm(rng, h, w, 3, 3))
    img *= (1.0 - 0.45 * crack)[..., None]
    return calm(img, value, contrast), S


# ===========================================================================
# Special painters (glow, liquids, props, signage)
# ===========================================================================

def glow_cracks(rng, W, H, *, rock_stops, hot, core, S=2):
    """Dark stone floor split by glowing cracks (fullbright accent)."""
    w, h = W * S, H * S
    f1, f2, cid = N.worley(rng, h, w, 5, 5, jitter=0.85)
    wx = N.spectral(rng, h, w, beta=3.0) * 4 * S
    wy = N.spectral(rng, h, w, beta=3.0) * 4 * S
    gap = N.warp(f2 - f1, wx, wy) / S
    t = np.clip(0.45 + per_id(rng, cid, -0.1, 0.1) + 0.3 * (N.fbm(rng, h, w, 6, 5) - 0.5), 0, 1)
    img = C.ramp(t, rock_stops) * 0.7
    glow = np.exp(-gap / 1.2)
    halo = np.exp(-gap / 4.0)
    img = img * (1 - 0.5 * halo[..., None]) + C.rgb(hot) * (0.9 * halo)[..., None]
    return C.lerp(img, C.rgb(core), C.smoothstep(0.5, 0.9, glow)[..., None]), S


def liquid(rng, W, H, *, stops, crest, web=0.55, S=2):
    """Warped liquid surface (water, murky water, lava)."""
    w, h = W * S, H * S
    n1 = N.fbm(rng, h, w, 3, 5)
    n2 = N.warp(N.fbm(rng, h, w, 5, 4), N.spectral(rng, h, w, beta=3.0) * 5 * S,
                N.spectral(rng, h, w, beta=3.0) * 5 * S)
    webm = 1.0 - C.smoothstep(0.0, 0.07, np.abs(n2 - 0.5))
    img = C.ramp(np.clip(0.25 + 0.55 * n1, 0, 1), stops)
    return C.lerp(img, C.rgb(crest), (web * webm)[..., None]), S


def runes(rng, W, H, *, stone, glow, core, S=4):
    """Dark stone band with a row of original glowing glyphs (fullbright)."""
    w, h = W * S, H * S
    img = C.rgb(stone) * (0.8 + 0.3 * N.fbm(rng, h, w, 4, 5)[..., None])
    im = Image.new("L", (w, h), 0)
    dr = ImageDraw.Draw(im)
    lw = max(1, int(1.6 * S))
    n = W // 32
    for i in range(n):
        cx, cy = (i + 0.5) * w / n, h / 2
        r = 10 * S
        kind = int(rng.integers(0, 4))
        dr.ellipse([cx - r, cy - r, cx + r, cy + r], outline=255, width=lw)
        if kind == 0:
            dr.line([(cx, cy - r), (cx, cy + r)], fill=255, width=lw)
        elif kind == 1:
            dr.polygon([(cx, cy - 6 * S), (cx + 6 * S, cy + 5 * S), (cx - 6 * S, cy + 5 * S)], outline=255)
        elif kind == 2:
            dr.line([(cx - 6 * S, cy), (cx + 6 * S, cy)], fill=255, width=lw)
            dr.line([(cx, cy - 6 * S), (cx, cy + 6 * S)], fill=255, width=lw)
        else:
            dr.ellipse([cx - 3 * S, cy - 3 * S, cx + 3 * S, cy + 3 * S], fill=255)
    dr.line([(0, 3 * S), (w, 3 * S)], fill=255, width=lw)
    dr.line([(0, h - 3 * S), (w, h - 3 * S)], fill=255, width=lw)
    g = np.asarray(im, np.float32) / 255.0
    halo = N.blur_wrap(g, 2.5 * S)
    halo /= max(float(halo.max()), 1e-6)
    img = img * (1 - 0.6 * halo[..., None]) + C.rgb(glow) * (0.9 * halo)[..., None]
    return C.lerp(img, C.rgb(core), g[..., None]), S


def stained_glass(rng, W, H, *, palette, lead=(30, 28, 26), S=2):
    """Leaded glass cells (lit from behind: fullbright)."""
    w, h = W * S, H * S
    f1, f2, cid = N.worley(rng, h, w, 4, 3, jitter=0.6)
    img = pick(rng, cid, palette) * (0.85 + 0.25 * N.fbm(rng, h, w, 4, 4)[..., None])
    came = (f2 - f1) / S < 1.6
    yy, xx = grid(h, w)
    frame = (np.minimum(xx, w - xx) < 3 * S) | (np.minimum(yy, h - yy) < 3 * S)
    img[came | frame] = C.rgb(lead)
    return img, S


def night_window(rng, W, H, S=2):
    """Mullioned window onto a starry night sky (fullbright accent)."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    sky = C.ramp(yy / h, [(0.0, (18, 26, 64)), (1.0, (40, 58, 110))])
    stars = rng.random((h, w)) < 0.004
    sky[stars] = C.rgb((230, 236, 255))
    sky = N.blur_wrap(sky, 0.5 * S) * 0.6 + sky * 0.4
    mull = (np.abs(xx - w / 2) < 3 * S) | (np.abs(yy - h * 0.4) < 3 * S) | (np.minimum(xx, w - xx) < 5 * S) \
        | (np.minimum(yy, h - yy) < 5 * S)
    sky[mull] = C.rgb((86, 70, 52))
    return sky, S


def book_spines(rng, W, H, S=2):
    """Two shelves of book spines on dark wood (a prop face: muted colours)."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    img = np.empty((h, w, 3), np.float32)
    img[:] = C.rgb((58, 42, 30))
    cols = [(104, 46, 40), (50, 74, 56), (62, 64, 98), (112, 92, 58), (86, 60, 44), (72, 52, 72), (98, 86, 70)]
    shelf = h // 2
    for s in range(2):
        y0 = s * shelf + 6 * S
        x = 0
        while x < w:
            bw = int(rng.integers(5, 11)) * S
            bh = int(rng.integers(int(shelf * 0.62), shelf - 8 * S))
            col = C.rgb(cols[int(rng.integers(0, len(cols)))]) * rng.uniform(0.85, 1.1)
            x1 = min(w, x + bw)
            img[y0 + shelf - 6 * S - bh:y0 + shelf - 6 * S, x:x1] = col
            band = y0 + shelf - 6 * S - int(bh * 0.25)
            img[band:band + S, x:x1] = C.rgb((150, 124, 70))
            img[y0 + shelf - 6 * S - bh:y0 + shelf - 6 * S, x:x + S] *= 0.6
            x = x1
        img[s * shelf:s * shelf + 6 * S, :] = C.rgb((88, 64, 42))
    return img * (0.9 + 0.15 * N.fbm(rng, h, w, 8, 3)[..., None]), S


def crate_face(rng, W, H, *, stops, frame=(70, 52, 36), S=2):
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    img, _ = planks(rng, W, H, stops=stops, plank=16, nails=False, S=S, quiet=False)
    f = 8 * S
    border = (xx < f) | (xx > w - f) | (yy < f) | (yy > h - f)
    diag = np.abs((xx - f) - (yy - f) * (w - 2 * f) / (h - 2 * f)) < 4 * S
    img[border | (diag & ~border)] = C.rgb(frame) * (0.9 + 0.2 * N.fbm(rng, h, w, 8, 3)[border | (diag & ~border)])[
        ..., None]
    return img, S


def barrel_face(rng, W, H, *, stops, hoop=(64, 62, 60), S=2):
    w, h = W * S, H * S
    yy, _ = grid(h, w)
    img, _ = planks(rng, W, H, stops=stops, plank=12, vertical=True, nails=False, S=S, quiet=False)
    for y in (0.18, 0.82):
        m = np.abs(yy - y * h) < 3 * S
        img[m] = C.rgb(hoop) * 1.1
    return img, S


def shingles(rng, W, H, *, palette, row=16, value=0.42, contrast=0.08, S=2):
    """Overlapping roof shingles / tiles."""
    w, h = W * S, H * S
    ids, dist = running_bond(rng, w, h, row * S, [12, 16, 20], S)
    yy, _ = grid(h, w)
    lv = (yy % (row * S)) / (row * S)
    img = pick(rng, ids, palette) * per_id(rng, ids, 0.9, 1.08)[..., None]
    img *= (0.75 + 0.3 * lv)[..., None]
    img *= (1.0 - 0.4 * (dist / S < 0.8))[..., None]
    img *= (0.9 + 0.15 * N.fbm(rng, h, w, 6, 4))[..., None]
    return calm(img, value, contrast), S


def canvas(rng, W, H, *, base, rope=(120, 98, 66), value=0.5, contrast=0.06, S=2):
    """Woven canvas (or carpet) with an optional rope seam every 64 texels."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    weave = 0.5 + 0.25 * (np.sin(xx * np.pi / S) * np.sin(yy * np.pi / S))
    img = C.rgb(base) * (0.85 + 0.1 * weave[..., None] + 0.12 * N.fbm(rng, h, w, 4, 4)[..., None])
    stain = C.smoothstep(0.6, 0.85, N.fbm(rng, h, w, 3, 4))
    img *= (1.0 - 0.2 * stain)[..., None]
    if rope is not None:
        rope_m = np.abs((yy % (64 * S)) - 32 * S) < 3 * S
        twist = 0.8 + 0.3 * (((xx + yy) // (3 * S)) % 2)
        img[rope_m] = C.rgb(rope) * twist[rope_m][..., None]
    return calm(img, value, contrast), S


def banner(rng, W, H, cloth, dark, trim_col, emblem, S=2):
    """Team banner in the pre-alpha colours."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    folds = 0.5 + 0.5 * np.sin(xx * (2 * np.pi / (16.0 * S)) + N.spectral(rng, h, w, beta=2.5) * 0.6)
    weave = N.fbm(rng, h, w, 16, 3)
    img = C.rgb(cloth) * (0.8 + 0.16 * folds[..., None] + 0.08 * weave[..., None])
    border = (xx < 4 * S) | (xx >= w - 4 * S) | (yy < 10 * S)
    img[border] = C.rgb(trim_col) * (0.85 + 0.2 * weave[border][..., None])
    cx, cy = w / 2, h * 0.42
    im = Image.new("L", (w, h), 0)
    dr = ImageDraw.Draw(im)
    if emblem == "flame":
        dr.polygon([(cx, cy - 24 * S), (cx + 13 * S, cy + 4 * S), (cx + 5 * S, cy + 18 * S),
                    (cx - 5 * S, cy + 18 * S), (cx - 13 * S, cy + 4 * S)], fill=255)
    else:
        dr.rectangle([cx - 10 * S, cy - 13 * S, cx + 10 * S, cy + 15 * S], outline=255, width=3 * S)
        dr.ellipse([cx - 5 * S, cy - 4 * S, cx + 5 * S, cy + 8 * S], fill=255)
        dr.line([(cx, cy - 24 * S), (cx, cy - 13 * S)], fill=255, width=2 * S)
    m = np.asarray(im, np.float32) / 255.0
    img = C.lerp(img, C.rgb(dark), m[..., None] * 0.9)
    notch = (yy > h - 18 * S) & (np.abs(xx - w / 2) < (yy - (h - 18 * S)))
    img[notch] = C.rgb((28, 24, 22))
    return img, S


def skill_trim(rng, W, H, S=2):
    """The one skill-route trim of every map (P23): a pale stone lip with
    ochre chevrons pointing up. Readable from far, not a team colour."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    img = C.rgb((150, 142, 128)) * (0.9 + 0.15 * N.fbm(rng, h, w, 4, 4)[..., None])
    band = (yy > 14 * S) & (yy < 50 * S)
    img[band] = C.rgb((74, 66, 56))
    chev = band & ((((xx + np.abs(yy - 32 * S)) // (8 * S)) % 2) == 0)
    img[chev] = C.rgb((214, 164, 52))
    img[(np.abs(yy - 14 * S) < S) | (np.abs(yy - 50 * S) < S)] *= 0.5
    return img, S


def lamp_light(rng, W, H, S=2):
    """Bright amber light: candle flames and lantern panes. They show only a
    few texels, so every part of it is alike."""
    t = np.clip(0.3 + 0.7 * N.fbm(rng, H * S, W * S, 4, 3), 0, 1)[..., None]
    return C.rgb((255, 150, 40)) * (1 - t) + C.rgb((255, 226, 130)) * t, S


def pad_marker(rng, W, H, *, base, glow, core, S=2):
    """Round rune pad for floors (jump pads, teleporters): fullbright."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    img = C.rgb(base) * (0.8 + 0.3 * N.fbm(rng, h, w, 6, 4)[..., None])
    r = np.hypot(xx - w / 2, yy - h / 2) / S
    ang = np.arctan2(yy - h / 2, xx - w / 2)
    ring = (np.abs(r - 0.4 * W) < 3.0) | (np.abs(r - 0.25 * W) < 2.0)
    spokes = (r < 0.4 * W) & (r > 0.12 * W) & (np.abs(((ang / (np.pi / 4)) % 1.0) - 0.5) < 0.06)
    m = (ring | spokes).astype(np.float32)
    halo = N.blur_wrap(m, 2.0 * S)
    halo /= max(float(halo.max()), 1e-6)
    img = img * (1 - 0.5 * halo[..., None]) + C.rgb(glow) * (0.8 * halo)[..., None]
    return C.lerp(img, C.rgb(core), m[..., None]), S


def grate(rng, W, H, *, base, rust, period=16, bar=4, S=4):
    """Alpha-tested iron grate (RGBA cut-out)."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    lx = (xx + bar * S / 2) % (period * S)
    ly = (yy + bar * S / 2) % (period * S)
    alpha = ((lx < bar * S) | (ly < bar * S)).astype(np.float32)
    img = C.rgb(base) * (0.8 + 0.35 * N.fbm(rng, h, w, 6, 4)[..., None])
    img = C.lerp(img, C.rgb(rust), (0.5 * C.smoothstep(0.5, 0.8, N.fbm(rng, h, w, 5, 4)))[..., None])
    return img, S, alpha


def door(rng, W, H, *, stops, iron_col=(58, 58, 62), S=2):
    """Heavy plank door with iron straps and studs (prop face)."""
    w, h = W * S, H * S
    yy, xx = grid(h, w)
    img, _ = planks(rng, W, H, stops=stops, plank=16, vertical=True, nails=False, S=S, quiet=False)
    for y in (0.15, 0.5, 0.85):
        strap = np.abs(yy - y * h) < 5 * S
        img[strap] = C.rgb(iron_col) * (0.9 + 0.2 * N.fbm(rng, h, w, 8, 3)[strap])[..., None]
        for x in range(8, W, 16):
            stud = (np.hypot(xx - (x + 0.5) * S, yy - y * h) < 2.0 * S)
            img[stud] = C.rgb((110, 108, 104))
    frame = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy)) < 6 * S
    img[frame] *= 0.7
    return img, S


# ===========================================================================
# The sets
# ===========================================================================
# Each entry: name, width, height, mode, role, painter. Roles: wall and floor
# are checked for visibility; band (a wall band: tiles sideways only), trim, prop, accent (emissive), liquid, marker,
# grate are not.

def _w(name, W, H, role, fn, mode="RGB"):
    return (name, W, H, mode, role, fn)


AK_STONE = [(196, 164, 118), (186, 152, 108), (204, 172, 126), (178, 146, 104)]
AK_WOOD = [(0.0, (70, 46, 28)), (0.4, (104, 70, 42)), (0.75, (132, 92, 56)), (1.0, (152, 110, 68))]
MW_STONE = [(116, 124, 108), (104, 112, 98), (124, 128, 114), (98, 106, 96)]
MW_WOOD = [(0.0, (66, 58, 44)), (0.45, (98, 86, 64)), (0.8, (122, 108, 80)), (1.0, (138, 122, 92))]
VT_WOOD = [(0.0, (74, 42, 30)), (0.45, (112, 66, 44)), (0.8, (140, 88, 58)), (1.0, (158, 104, 70))]
EF_BASALT = [(88, 86, 90), (78, 76, 82), (96, 92, 94), (72, 72, 78)]
EF_ROCK = [(0.0, (46, 40, 38)), (0.35, (76, 68, 62)), (0.7, (104, 94, 84)), (1.0, (128, 116, 102))]
EF_WOOD = [(0.0, (40, 32, 26)), (0.5, (66, 52, 40)), (1.0, (92, 74, 56))]
FM_TAR = [(0.0, (46, 40, 36)), (0.5, (70, 60, 52)), (1.0, (96, 84, 72))]
FM_STONE = [(122, 128, 134), (110, 116, 124), (130, 134, 138), (104, 110, 118)]
FM_DECK = [(0.0, (82, 70, 58)), (0.5, (114, 100, 82)), (1.0, (138, 122, 100))]


def _ak_flag(rng, W, H):
    return flagstones(rng, W, H, palette=AK_STONE, cells=4, grout=(110, 92, 70), value=0.62)


def _mw_flag(rng, W, H):
    return flagstones(rng, W, H, palette=MW_STONE, cells=4, grout=(70, 72, 60), moss=((86, 104, 62), 0.5),
                      value=0.48)


def _vt_check(rng, W, H):
    return checker(rng, W, H, a=(176, 168, 156), b=(118, 112, 120), value=0.56)


def _ef_flag(rng, W, H):
    return flagstones(rng, W, H, palette=EF_BASALT, cells=3, grout=(52, 48, 50), value=0.42)


def _fm_cobble(rng, W, H):
    return cobbles(rng, W, H, palette=FM_STONE, cells=7, gap=(80, 86, 96), frost=(200, 214, 230), value=0.55)


def _ak_oldwall(rng, W, H):
    return ORN.flaked(rng, W, H, value=0.61,
                    coat=lambda r, w, h: plaster(r, w, h, base=(214, 194, 160), stain=(176, 146, 104), value=0.66),
                    under=lambda r, w, h: ashlar(r, w, h, palette=[(172, 112, 78), (158, 100, 70), (184, 126, 90)],
                                                 row=16, widths=[32, 32, 24], mortar=(156, 134, 104), value=0.58))


def _mw_ruin(rng, W, H):
    return ORN.flaked(rng, W, H, value=0.52, cover=0.55,
                    coat=lambda r, w, h: plaster(r, w, h, base=(168, 170, 152), stain=(110, 122, 88), value=0.58),
                    under=lambda r, w, h: ashlar(r, w, h, palette=MW_STONE, row=32, widths=[40, 56, 72],
                                                 mortar=(78, 82, 70), moss=((84, 104, 60), 0.6), value=0.48))


def _mw_slab(rng, W, H):
    """A grave slab in the floor: the robed figure worn flat."""
    img, S = HANG.relief(rng, W, H, base=(142, 146, 130), figure="robed", moss=(86, 106, 60))
    return img * 0.45 + 0.55 * C.rgb((118, 122, 106)), S


def _ef_ore(rng, W, H):
    """Rough rock with veins of bronze-bright ore."""
    img, S = rock(rng, W, H, stops=EF_ROCK, value=0.40)
    w, h = W * S, H * S
    vein = 1.0 - np.abs(N.spectral(rng, h, w, beta=2.8))
    m = C.smoothstep(0.90, 0.99, C.normalize01(vein)) * C.smoothstep(0.42, 0.62, N.fbm(rng, h, w, 3, 4))
    img = C.lerp(img, C.rgb((190, 128, 66)) * (0.75 + 0.5 * N.fbm(rng, h, w, 14, 3)[..., None]), (0.8 * m)[..., None])
    return calm(img, 0.43, 0.08), S


THEMES: list[tuple] = [
    # -- Ashford Keep: castle at golden hour --------------------------------
    _w("ak_sandstone", 128, 128, "wall", lambda r, W, H: ashlar(
        r, W, H, palette=AK_STONE, row=32, widths=[48, 64, 80], mortar=(150, 128, 98), value=0.62)),
    _w("ak_plaster", 128, 128, "wall", lambda r, W, H: plaster(
        r, W, H, base=(214, 196, 164), stain=(170, 140, 100), value=0.63)),
    _w("ak_timber", 64, 128, "trim", lambda r, W, H: planks(
        r, W, H, stops=AK_WOOD, plank=32, vertical=True, nails=False, value=0.42)),
    _w("ak_flagstone", 128, 128, "floor", _ak_flag),
    _w("ak_yard", 128, 128, "floor", lambda r, W, H: cobbles(
        r, W, H, palette=[(168, 150, 124), (150, 136, 116), (176, 160, 132)], cells=6, gap=(110, 96, 76),
        value=0.58)),
    _w("ak_planks", 128, 128, "floor", lambda r, W, H: planks(r, W, H, stops=AK_WOOD, value=0.5)),
    _w("ak_grass", 128, 128, "floor", lambda r, W, H: ground(
        r, W, H, stops=[(0.0, (70, 90, 40)), (0.5, (104, 124, 54)), (1.0, (138, 148, 70))],
        blades=(150, 160, 80), value=0.5)),
    _w("ak_rooftile", 128, 128, "prop", lambda r, W, H: shingles(
        r, W, H, palette=[(168, 84, 54), (150, 74, 48), (180, 96, 62)], value=0.55)),
    _w("ak_door", 128, 128, "prop", lambda r, W, H: door(r, W, H, stops=AK_WOOD)),
    # Ashford Keep, second set: bands, panels, ceilings, floors, hangings
    _w("ak_bigstone", 256, 256, "wall", lambda r, W, H: ORN.masonry(
        r, W, H, palette=AK_STONE, rows=[48, 32, 64, 48, 64], widths=[48, 72, 96], mortar=(146, 124, 94), value=0.62)),
    _w("ak_oldwall", 256, 256, "wall", _ak_oldwall),
    _w("ak_panel", 128, 128, "wall", lambda r, W, H: ORN.panel(
        r, W, H, motif="linenfold", timber=AK_WOOD, value=0.46)),
    _w("ak_base", 128, 64, "band", lambda r, W, H: ORN.base_course(r, W, H, base=(176, 146, 106), value=0.54)),
    _w("ak_frieze", 128, 64, "band", lambda r, W, H: ORN.frieze(
        r, W, H, base=(202, 172, 126), motif="quatrefoil", pitch=64, ground=(134, 60, 44), gild=(222, 184, 96),
        value=0.62)),
    _w("ak_column", 64, 128, "trim", lambda r, W, H: ORN.fluted(r, W, H, base=(200, 172, 130), flutes=4, value=0.62)),
    _w("ak_coffer", 128, 128, "trim", lambda r, W, H: ORN.coffers(
        r, W, H, timber=AK_WOOD, field=(120, 48, 40), boss=(206, 164, 78), value=0.42)),
    _w("ak_tile", 256, 256, "floor", lambda r, W, H: ORN.tiles(
        r, W, H, a=(168, 98, 66), b=(206, 170, 112), motif="quarter", grout=(120, 96, 70), value=0.54)),
    _w("ak_herring", 128, 128, "floor", lambda r, W, H: ORN.herringbone(
        r, W, H, palette=[(170, 112, 78), (156, 98, 68), (182, 126, 90)], joint=(120, 98, 74), value=0.54)),
    _w("ak_medal", 256, 256, "prop", lambda r, W, H: HANG.medallion(
        r, W, H, ground=(190, 160, 116), ring=(214, 188, 142), inlay=(150, 66, 48), accent=(98, 66, 44),
        emblem="tower")),
    _w("ak_rug", 128, 256, "prop", lambda r, W, H: HANG.rug(
        r, W, H, field=(134, 40, 42), border=(40, 48, 84), figure=(214, 176, 98), emblem="tower")),
    _w("ak_tapestry", 128, 256, "prop", lambda r, W, H: HANG.tapestry(
        r, W, H, field=(120, 38, 42), border=(44, 58, 92), figure=(226, 190, 112), second=(86, 116, 70),
        emblem="tower")),
    _w("{ak_shield", 64, 64, "grate", lambda r, W, H: HANG.shield(
        r, W, H, field=(158, 44, 40), second=(224, 204, 160), rim=(176, 140, 72), emblem="tower"), "RGBA"),
    _w("ak_rack", 128, 128, "prop", lambda r, W, H: HANG.weapon_rack(r, W, H, wood=AK_WOOD)),
    _w("ak_window", 64, 128, "accent", lambda r, W, H: HANG.lit_window(r, W, H)),
    _w("{ak_ivy", 128, 128, "grate", lambda r, W, H: HANG.ivy(r, W, H, leaf=(112, 134, 62), dark=(52, 66, 34)), "RGBA"),
    # -- Mirewood Abbey: ruined monastery in a marsh -------------------------
    _w("mw_stone", 128, 128, "wall", lambda r, W, H: ashlar(
        r, W, H, palette=MW_STONE, row=32, widths=[40, 56, 72], mortar=(78, 82, 70),
        moss=((84, 104, 60), 0.55), value=0.5)),
    _w("mw_plaster", 128, 128, "wall", lambda r, W, H: plaster(
        r, W, H, base=(170, 172, 156), stain=(112, 122, 92), value=0.6)),
    _w("mw_trim", 64, 64, "trim", lambda r, W, H: trim(r, W, H, base=(148, 150, 136), value=0.56)),
    _w("mw_flag", 128, 128, "floor", _mw_flag),
    _w("mw_board", 128, 128, "floor", lambda r, W, H: planks(r, W, H, stops=MW_WOOD, plank=16, value=0.46)),
    _w("mw_mud", 128, 128, "floor", lambda r, W, H: ground(
        r, W, H, stops=[(0.0, (66, 58, 42)), (0.5, (96, 84, 60)), (1.0, (118, 104, 76))], pebbles=(120, 116, 104),
        value=0.42)),
    _w("mw_reeds", 128, 128, "floor", lambda r, W, H: ground(
        r, W, H, stops=[(0.0, (84, 92, 56)), (0.5, (116, 120, 72)), (1.0, (146, 140, 88))],
        blades=(160, 150, 96), value=0.52)),
    _w("mw_slate", 128, 128, "prop", lambda r, W, H: shingles(
        r, W, H, palette=[(92, 98, 104), (82, 88, 94), (100, 104, 108)], value=0.42)),
    _w("mw_glass", 64, 128, "accent", lambda r, W, H: stained_glass(
        r, W, H, palette=[(70, 110, 160), (150, 60, 60), (180, 150, 70), (70, 130, 90), (110, 80, 150)])),
    _w("*mw_water", 128, 128, "liquid", lambda r, W, H: liquid(
        r, W, H, stops=[(0.0, (34, 42, 30)), (0.5, (52, 64, 44)), (1.0, (74, 86, 60))], crest=(104, 116, 86))),
    # Mirewood Abbey, second set
    _w("mw_bigstone", 256, 256, "wall", lambda r, W, H: ORN.masonry(
        r, W, H, palette=MW_STONE, rows=[64, 32, 48, 64, 48], widths=[40, 64, 88], mortar=(76, 80, 68),
        moss=(84, 106, 58), streaks=0.26, value=0.5)),
    _w("mw_ruin", 256, 256, "wall", _mw_ruin),
    _w("mw_arcade", 128, 128, "wall", lambda r, W, H: ORN.panel(
        r, W, H, motif="tracery", base=(150, 154, 138), value=0.54, contrast=0.057)),
    _w("mw_base", 128, 64, "band", lambda r, W, H: ORN.base_course(
        r, W, H, base=(120, 126, 108), dirt=0.45, value=0.42)),
    _w("mw_frieze", 128, 64, "band", lambda r, W, H: ORN.frieze(
        r, W, H, base=(156, 160, 144), motif="arches", ground=(74, 88, 72), value=0.54)),
    _w("mw_column", 64, 128, "trim", lambda r, W, H: ORN.fluted(r, W, H, base=(150, 154, 138), flutes=4, value=0.54)),
    _w("mw_coffer", 128, 128, "trim", lambda r, W, H: ORN.coffers(
        r, W, H, timber=MW_WOOD, field=(74, 90, 96), boss=(150, 140, 100), value=0.4)),
    _w("mw_tile", 256, 256, "floor", lambda r, W, H: ORN.tiles(
        r, W, H, a=(136, 98, 74), b=(176, 158, 116), motif="quarter", grout=(74, 78, 62), moss=(82, 104, 58),
        worn=0.75, value=0.48)),
    _w("mw_moss", 128, 128, "floor", lambda r, W, H: ground(
        r, W, H, stops=[(0.0, (58, 76, 40)), (0.5, (86, 110, 56)), (1.0, (120, 140, 78))], cells=5,
        blades=(134, 152, 84), value=0.46)),
    _w("mw_slab", 64, 128, "prop", _mw_slab),
    _w("mw_medal", 256, 256, "prop", lambda r, W, H: HANG.medallion(
        r, W, H, ground=(118, 122, 106), ring=(150, 150, 132), inlay=(86, 98, 86), accent=(54, 66, 52),
        emblem="tree", rays=12)),
    _w("mw_tapestry", 128, 256, "prop", lambda r, W, H: HANG.tapestry(
        r, W, H, field=(52, 74, 66), border=(84, 54, 62), figure=(196, 180, 128), second=(120, 132, 84),
        emblem="tree")),
    _w("mw_relief", 64, 128, "prop", lambda r, W, H: HANG.relief(
        r, W, H, base=(158, 160, 146), figure="robed", moss=(88, 108, 62))),
    _w("mw_candle", 64, 128, "accent", lambda r, W, H: HANG.lit_window(
        r, W, H, glass=(236, 196, 120), deep=(150, 104, 62), lead=(40, 42, 36))),
    _w("{mw_vine", 128, 128, "grate", lambda r, W, H: HANG.ivy(
        r, W, H, leaf=(96, 122, 62), dark=(44, 58, 34), bare=0.6), "RGBA"),
    # -- Spire of Vel'Thar: mage academy at night ----------------------------
    _w("vt_marble", 128, 128, "wall", lambda r, W, H: marble(
        r, W, H, base=(196, 192, 184), vein=(140, 136, 140), value=0.62)),
    _w("vt_panel", 128, 128, "wall", lambda r, W, H: panelling(r, W, H, stops=VT_WOOD, value=0.45)),
    _w("vt_plaster", 128, 128, "wall", lambda r, W, H: plaster(
        r, W, H, base=(170, 176, 196), stain=(120, 124, 150), value=0.62)),
    _w("vt_checker", 128, 128, "floor", _vt_check),
    _w("vt_carpet", 128, 128, "floor", lambda r, W, H: canvas(
        r, W, H, base=(128, 52, 64), rope=None, value=0.48)),
    _w("vt_parquet", 128, 128, "floor", lambda r, W, H: planks(
        r, W, H, stops=VT_WOOD, plank=16, nails=False, value=0.48)),
    _w("vt_books", 128, 128, "prop", book_spines),
    _w("vt_brass", 64, 64, "trim", lambda r, W, H: trim(
        r, W, H, base=(176, 142, 74), dentil=False, value=0.62)),
    _w("vt_rune", 128, 32, "accent", lambda r, W, H: runes(
        r, W, H, stone=(40, 44, 62), glow=(90, 150, 255), core=(214, 236, 255))),
    _w("vt_window", 64, 128, "accent", night_window),
    # Spire of Vel'Thar, second set
    _w("vt_ashlar", 256, 256, "wall", lambda r, W, H: ORN.masonry(
        r, W, H, palette=[(166, 170, 190), (154, 158, 180), (176, 178, 196)], rows=[64, 64, 64, 64],
        widths=[64, 96, 128], mortar=(112, 116, 140), streaks=0.08, value=0.6)),
    _w("vt_damask", 128, 128, "wall", lambda r, W, H: ORN.tiles(
        r, W, H, a=(74, 84, 140), b=(118, 124, 170), motif="quarter", grout=(74, 84, 140), worn=0.2, value=0.5,
        contrast=0.05)),
    _w("vt_sigil", 128, 128, "wall", lambda r, W, H: ORN.panel(
        r, W, H, motif="sigil", timber=VT_WOOD, gild=(206, 166, 86), value=0.48, contrast=0.058)),
    _w("vt_base", 128, 64, "band", lambda r, W, H: ORN.base_course(
        r, W, H, base=(108, 104, 122), dirt=0.12, inlay=(200, 160, 84), value=0.46)),
    _w("vt_frieze", 128, 64, "band", lambda r, W, H: ORN.frieze(
        r, W, H, base=(120, 112, 140), motif="meander", ground=(38, 46, 92), gild=(216, 176, 92), value=0.56)),
    _w("vt_column", 64, 128, "trim", lambda r, W, H: ORN.fluted(
        r, W, H, base=(202, 198, 194), flutes=4, gild=(204, 164, 84), value=0.64)),
    _w("vt_stars", 128, 128, "trim", lambda r, W, H: ORN.star_ceiling(r, W, H)),
    _w("vt_coffer", 128, 128, "trim", lambda r, W, H: ORN.coffers(
        r, W, H, timber=VT_WOOD, field=(44, 54, 104), boss=(214, 174, 92), value=0.42)),
    _w("vt_hex", 128, 128, "floor", lambda r, W, H: ORN.hexes(
        r, W, H, palette=[(176, 170, 164), (150, 148, 160), (164, 156, 158)], joint=(108, 104, 112),
        stud=(190, 152, 82), value=0.56)),
    _w("vt_herring", 128, 128, "floor", lambda r, W, H: ORN.herringbone(
        r, W, H, palette=[(142, 90, 58), (124, 76, 50), (156, 104, 68)], joint=(80, 52, 38), value=0.48,
        contrast=0.06)),
    _w("vt_medal", 256, 256, "prop", lambda r, W, H: HANG.medallion(
        r, W, H, ground=(150, 146, 156), ring=(196, 190, 186), inlay=(62, 72, 122), accent=(208, 168, 88),
        emblem="star", rays=24)),
    _w("vt_rug", 128, 256, "prop", lambda r, W, H: HANG.rug(
        r, W, H, field=(46, 56, 110), border=(98, 36, 56), figure=(212, 174, 96), emblem="star")),
    _w("vt_tapestry", 128, 256, "prop", lambda r, W, H: HANG.tapestry(
        r, W, H, field=(40, 50, 104), border=(92, 38, 62), figure=(224, 190, 112), second=(104, 128, 176),
        emblem="star")),
    _w("vt_relief", 64, 128, "prop", lambda r, W, H: HANG.relief(
        r, W, H, base=(196, 192, 190), figure="robed", gild=(204, 164, 84))),
    _w("vt_crystal", 64, 64, "accent", lambda r, W, H: HANG.crystal(
        r, W, H, deep=(36, 60, 160), glow=(96, 150, 255), core=(220, 236, 255))),
    _w("{vt_rail", 64, 64, "grate", lambda r, W, H: HANG.wrought_iron(
        r, W, H, metal=(168, 132, 70), gild=(220, 182, 100)), "RGBA"),
    # -- Emberforge: dwarven forge under a mountain --------------------------
    _w("ef_basalt", 128, 128, "wall", lambda r, W, H: ashlar(
        r, W, H, palette=EF_BASALT, row=32, widths=[64, 96], mortar=(56, 52, 52), soot=0.15, value=0.42)),
    _w("ef_rock", 128, 128, "wall", lambda r, W, H: rock(r, W, H, stops=EF_ROCK, value=0.42)),
    _w("ef_brick", 128, 128, "wall", lambda r, W, H: ashlar(
        r, W, H, palette=[(150, 84, 62), (136, 76, 58), (160, 94, 68)], row=16, widths=[32, 32, 24],
        mortar=(84, 72, 64), soot=0.2, value=0.5)),
    _w("ef_flag", 128, 128, "floor", _ef_flag),
    _w("ef_iron", 128, 128, "floor", lambda r, W, H: iron(r, W, H, value=0.42)),
    _w("ef_timber", 128, 128, "floor", lambda r, W, H: planks(r, W, H, stops=EF_WOOD, plank=16, value=0.38)),
    _w("ef_bronze", 64, 64, "trim", lambda r, W, H: trim(
        r, W, H, base=(150, 104, 58), inlay=(90, 60, 34), value=0.58)),
    _w("{ef_grate", 64, 64, "grate", lambda r, W, H: grate(r, W, H, base=(70, 66, 62), rust=(120, 70, 40)),
       "RGBA"),
    _w("ef_ember", 128, 128, "accent", lambda r, W, H: glow_cracks(
        r, W, H, rock_stops=EF_ROCK, hot=(255, 96, 24), core=(255, 214, 120))),
    _w("*ef_lava", 128, 128, "liquid", lambda r, W, H: liquid(
        r, W, H, stops=[(0.0, (150, 30, 8)), (0.5, (220, 80, 16)), (1.0, (255, 150, 40))], crest=(255, 220, 120),
        web=0.7)),
    # Emberforge, second set
    _w("ef_bigstone", 256, 256, "wall", lambda r, W, H: ORN.masonry(
        r, W, H, palette=[(98, 92, 92), (86, 80, 84), (108, 100, 96), (92, 82, 78)], rows=[64, 64, 32, 64, 32],
        widths=[64, 96, 128], mortar=(56, 50, 50), streaks=0.22, value=0.42)),
    _w("ef_runewall", 128, 128, "wall", lambda r, W, H: ORN.panel(
        r, W, H, motif="hammer", base=(112, 102, 98), value=0.45)),
    _w("ef_ore", 256, 256, "wall", _ef_ore),
    _w("ef_base", 128, 64, "band", lambda r, W, H: ORN.base_course(
        r, W, H, base=(98, 88, 84), dirt=0.35, inlay=(172, 116, 60), value=0.42)),
    _w("ef_frieze", 128, 64, "band", lambda r, W, H: ORN.frieze(
        r, W, H, base=(110, 98, 92), motif="knot", pitch=64, ground=(56, 46, 44), gild=(196, 130, 66), value=0.5)),
    _w("ef_column", 64, 128, "trim", lambda r, W, H: ORN.fluted(
        r, W, H, base=(108, 100, 98), flutes=2, gild=(182, 122, 64), value=0.46)),
    _w("ef_coffer", 128, 128, "trim", lambda r, W, H: ORN.coffers(
        r, W, H, base=(92, 84, 82), field=(62, 52, 50), boss=(186, 124, 62), value=0.38)),
    _w("ef_hex", 128, 128, "floor", lambda r, W, H: ORN.hexes(
        r, W, H, palette=EF_BASALT, stud=(166, 112, 60), value=0.42)),
    _w("ef_tread", 128, 128, "floor", lambda r, W, H: ORN.tread(r, W, H, base=(98, 96, 98), value=0.42)),
    _w("ef_medal", 256, 256, "prop", lambda r, W, H: HANG.medallion(
        r, W, H, ground=(88, 82, 82), ring=(116, 106, 100), inlay=(64, 56, 56), accent=(192, 128, 64),
        emblem="anvil", rays=16)),
    _w("ef_banner", 128, 256, "prop", lambda r, W, H: HANG.tapestry(
        r, W, H, field=(108, 46, 32), border=(48, 42, 44), figure=(214, 148, 72), second=(150, 92, 50),
        emblem="anvil")),
    _w("ef_king", 64, 128, "prop", lambda r, W, H: HANG.relief(
        r, W, H, base=(128, 116, 108), figure="king", gild=(200, 136, 68))),
    _w("{ef_shield", 64, 64, "grate", lambda r, W, H: HANG.shield(
        r, W, H, field=(70, 62, 62), second=(140, 56, 34), rim=(190, 130, 68), emblem="anvil"), "RGBA"),
    _w("ef_rack", 128, 128, "prop", lambda r, W, H: HANG.weapon_rack(r, W, H, wood=EF_WOOD)),
    _w("ef_rune", 128, 32, "accent", lambda r, W, H: runes(
        r, W, H, stone=(52, 44, 42), glow=(255, 110, 32), core=(255, 220, 150))),
    _w("ef_crystal", 64, 64, "accent", lambda r, W, H: HANG.crystal(
        r, W, H, deep=(20, 76, 104), glow=(70, 180, 214), core=(210, 246, 255))),
    # -- Frostmere Harbor: frozen port at dawn -------------------------------
    _w("fm_timber", 128, 128, "wall", lambda r, W, H: planks(
        r, W, H, stops=FM_TAR, plank=16, vertical=True, value=0.38)),
    _w("fm_stone", 128, 128, "wall", lambda r, W, H: ashlar(
        r, W, H, palette=FM_STONE, row=32, widths=[48, 64, 96], mortar=(88, 94, 104), value=0.54)),
    _w("fm_trim", 64, 64, "trim", lambda r, W, H: trim(r, W, H, base=(150, 156, 166), value=0.6)),
    _w("fm_cobble", 128, 128, "floor", _fm_cobble),
    _w("fm_ice", 128, 128, "floor", lambda r, W, H: flagstones(
        r, W, H, palette=[(92, 138, 186), (84, 128, 176), (100, 146, 192)], cells=3, grout=(150, 186, 220),
        grout_w=0.9, value=0.62)),
    _w("fm_snow", 128, 128, "floor", lambda r, W, H: ground(
        r, W, H, stops=[(0.0, (124, 136, 156)), (0.5, (150, 162, 180)), (1.0, (170, 180, 196))], cells=3,
        value=0.64, contrast=0.04)),
    _w("fm_deck", 128, 128, "floor", lambda r, W, H: planks(r, W, H, stops=FM_DECK, plank=16, value=0.48)),
    _w("fm_canvas", 128, 128, "prop", lambda r, W, H: canvas(r, W, H, base=(170, 158, 132), value=0.6)),
    _w("fm_crate", 64, 64, "prop", lambda r, W, H: crate_face(r, W, H, stops=FM_DECK)),
    _w("fm_barrel", 64, 64, "prop", lambda r, W, H: barrel_face(r, W, H, stops=FM_DECK)),
    _w("fm_shingle", 128, 128, "prop", lambda r, W, H: shingles(
        r, W, H, palette=[(70, 64, 60), (80, 72, 66), (62, 58, 56)], value=0.36)),
    # Frostmere Harbor, second set
    _w("fm_bigstone", 256, 256, "wall", lambda r, W, H: ORN.masonry(
        r, W, H, palette=FM_STONE, rows=[48, 64, 32, 64, 48], widths=[48, 72, 104], mortar=(86, 92, 104),
        frost=(204, 216, 232), value=0.55)),
    _w("fm_redboard", 128, 128, "wall", lambda r, W, H: ORN.clapboard(
        r, W, H, paint=(148, 62, 52), wood=(130, 114, 98), value=0.52)),
    _w("fm_blueboard", 128, 128, "wall", lambda r, W, H: ORN.clapboard(
        r, W, H, paint=(72, 104, 138), wood=(130, 122, 112), value=0.5)),
    _w("fm_panel", 128, 128, "wall", lambda r, W, H: ORN.panel(
        r, W, H, motif="anchor", timber=FM_DECK, value=0.46)),
    _w("fm_base", 128, 64, "band", lambda r, W, H: ORN.base_course(r, W, H, base=(118, 124, 132), value=0.46)),
    _w("fm_frieze", 128, 64, "band", lambda r, W, H: ORN.frieze(
        r, W, H, base=(120, 104, 84), motif="waves", ground=(48, 74, 104), gild=(212, 204, 184), value=0.54)),
    _w("fm_column", 64, 128, "trim", lambda r, W, H: ORN.fluted(
        r, W, H, base=(140, 146, 154), flutes=2, value=0.56)),
    _w("fm_coffer", 128, 128, "trim", lambda r, W, H: ORN.coffers(
        r, W, H, timber=FM_TAR, field=(60, 78, 96), boss=(170, 146, 100), value=0.38)),
    _w("fm_slate", 256, 256, "floor", lambda r, W, H: ORN.tiles(
        r, W, H, a=(116, 124, 136), b=(146, 152, 160), motif="cross", grout=(84, 92, 104), worn=0.6, value=0.52)),
    _w("fm_herring", 128, 128, "floor", lambda r, W, H: ORN.herringbone(
        r, W, H, palette=[(118, 104, 86), (104, 90, 74), (130, 116, 98)], joint=(64, 56, 48), value=0.46,
        contrast=0.06)),
    _w("fm_medal", 256, 256, "prop", lambda r, W, H: HANG.medallion(
        r, W, H, ground=(124, 132, 142), ring=(164, 170, 178), inlay=(58, 88, 122), accent=(206, 178, 116),
        emblem="ship", rays=32)),
    _w("fm_rug", 128, 256, "prop", lambda r, W, H: HANG.rug(
        r, W, H, field=(52, 78, 110), border=(130, 52, 44), figure=(222, 212, 186), emblem="ship")),
    _w("fm_sail", 128, 256, "prop", lambda r, W, H: HANG.tapestry(
        r, W, H, field=(186, 178, 156), border=(56, 82, 114), figure=(140, 50, 44), second=(120, 140, 156),
        emblem="ship")),
    _w("fm_relief", 64, 128, "prop", lambda r, W, H: HANG.relief(
        r, W, H, base=(148, 156, 166), figure="mermaid")),
    _w("fm_chart", 128, 128, "prop", HANG.chart),
    _w("fm_window", 64, 128, "accent", lambda r, W, H: HANG.lit_window(
        r, W, H, lead=(58, 52, 50), arched=False)),
    _w("{fm_icicle", 128, 64, "grate", lambda r, W, H: HANG.icicles(r, W, H), "RGBA"),
    _w("{fm_net", 128, 128, "grate", lambda r, W, H: HANG.net(r, W, H), "RGBA"),
    # -- Kit: shared by every map -------------------------------------------
    _w("kit_ban_cov", 64, 128, "prop", lambda r, W, H: banner(r, W, H, CRIMSON, (40, 10, 14), (28, 26, 30),
                                                             "flame")),
    _w("kit_ban_war", 64, 128, "prop", lambda r, W, H: banner(r, W, H, SKY_BLUE, (236, 236, 228),
                                                             (196, 160, 70), "lantern")),
    _w("kit_skill", 64, 64, "trim", skill_trim),
    _w("kit_jumppad", 128, 128, "accent", lambda r, W, H: pad_marker(
        r, W, H, base=(70, 72, 76), glow=(80, 230, 180), core=(220, 255, 240))),
    _w("kit_tele", 128, 128, "accent", lambda r, W, H: pad_marker(
        r, W, H, base=(56, 50, 70), glow=(170, 90, 255), core=(240, 220, 255))),
    _w("kit_lamp", 64, 64, "accent", lamp_light),
    _w("{kit_chain", 16, 128, "grate", lambda r, W, H: HANG.chain(r, W, H), "RGBA"),
    _w("{kit_web", 64, 64, "grate", lambda r, W, H: HANG.web(r, W, H), "RGBA"),
    _w("{kit_iron", 64, 64, "grate", lambda r, W, H: HANG.wrought_iron(r, W, H), "RGBA"),
]

#: name -> role of every theme texture (the validator's visibility check).
ROLES: dict[str, str] = {name: role for name, _, _, _, role, _ in THEMES}

#: Emissive textures: materials.gdf gives them the ``fullbright`` flag.
FULLBRIGHT = {name for name, _, _, _, role, _ in THEMES if role == "accent"}


def specs(make: Callable) -> list:
    """The theme textures as ``assets.textures.TexSpec`` objects (``make`` is
    the TexSpec constructor; the file name of a liquid drops its ``*``)."""
    return [make(name, name.lstrip("*"), W, H, mode, "material", fn) for name, W, H, mode, _, fn in THEMES]


def visibility_metrics(rgb_u8: np.ndarray) -> tuple[float, float, float]:
    """(mean HSV value, luma std, high-frequency luma std) of an 8-bit RGB
    image, all on a 0..1 scale: what the visibility rule measures."""
    a = rgb_u8.astype(np.float32) / 255.0
    lum = C.luminance(a)
    busy = lum - N.blur_wrap(lum, BUSY_SIGMA)
    return float(a.max(axis=2).mean()), float(lum.std()), float(busy.std())
