"""World textures (content/textures/*.png): gray-box dev textures, tool
textures, material textures, the detail texture and a preview contact sheet.

Art direction (PROJECT_PLAN 15.1/15.3): grounded dark fantasy, muted earthy
palettes, crisp hand-painted look, ~1 texel per unit, no baked lighting in
albedo except subtle crevice grime. Every material texture is authored at 2x
(or 4x) and box-downsampled, tiles seamlessly, and is quantised to <= 64
colours.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Callable

import numpy as np
from PIL import Image, ImageDraw

from . import common as C
from . import font
from . import noise as N


@dataclass(frozen=True)
class TexSpec:
    name: str            # map/material name (<= 15 chars, flat namespace)
    file: str            # path relative to content/textures (without .png)
    width: int
    height: int
    mode: str            # "RGB", "RGBA" or "L"
    group: str           # graybox | tool | material | sky | detail
    func: Callable


# ===========================================================================
# Shared painting helpers
# ===========================================================================

def _grid_coords(h, w):
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    return yy + 0.5, xx + 0.5


def _wrap_draw(draw_fn, w, h):
    """Call draw_fn(dx, dy) for the 9 periodic offsets so strokes crossing an
    edge reappear on the opposite side (seamless tiling)."""
    for oy in (-h, 0, h):
        for ox in (-w, 0, w):
            draw_fn(ox, oy)


def _random_walk_mask(rng, w, h, count, length, step, width, wrap=True, wander=0.6):
    """Thin crack-like polylines drawn into an L-mode mask (0..1 float)."""
    im = Image.new("L", (w, h), 0)
    dr = ImageDraw.Draw(im)
    for _ in range(count):
        x, y = rng.random() * w, rng.random() * h
        ang = rng.random() * 2 * np.pi
        pts = [(x, y)]
        n = int(length * (0.5 + rng.random()))
        for _ in range(n):
            ang += (rng.random() - 0.5) * wander
            x += np.cos(ang) * step
            y += np.sin(ang) * step
            pts.append((x, y))

        def _d(ox, oy, pts=pts):
            dr.line([(px + ox, py + oy) for px, py in pts], fill=255, width=width)
        if wrap:
            _wrap_draw(_d, w, h)
        else:
            _d(0, 0)
    return np.asarray(im, np.float32) / 255.0


def _speckle(rng, h, w, density, lo, hi):
    """Sparse random specks: returns a float field in [lo, hi] where speckled
    and 0 elsewhere (signed contribution)."""
    m = rng.random((h, w)) < density
    v = rng.uniform(lo, hi, (h, w)).astype(np.float32)
    return np.where(m, v, 0.0).astype(np.float32)


def _running_bond(rng, w, h, row_h, widths, S):
    """Brick/block layout. widths are target-resolution block widths; the
    layout is periodic in x and y. Returns (block_id, dist_to_joint, row,
    local_u, local_v) at supersampled resolution."""
    rows = h // row_h
    ids = np.zeros((h, w), np.int32)
    dist = np.zeros((h, w), np.float32)
    lu = np.zeros((h, w), np.float32)
    lv = np.zeros((h, w), np.float32)
    rowi = np.zeros((h, w), np.int32)
    xs = np.arange(w, dtype=np.float32) + 0.5
    next_id = 0
    for r in range(rows):
        # choose widths that sum exactly to w (in supersampled px)
        cuts = []
        total = 0
        while True:
            bw = int(rng.choice(widths)) * S
            if total + bw > w - min(widths) * S:
                bw = w - total
                cuts.append(bw)
                break
            cuts.append(bw)
            total += bw
        cum = np.concatenate([[0], np.cumsum(cuts)]).astype(np.float32)
        offset = float(rng.integers(0, w // S)) * S
        u = (xs - offset) % w
        block = np.searchsorted(cum, u, side="right") - 1
        block = np.clip(block, 0, len(cuts) - 1)
        dx = np.minimum(u - cum[block], cum[block + 1] - u)
        y0 = r * row_h
        ys = np.arange(y0, y0 + row_h, dtype=np.float32) + 0.5
        dy = np.minimum(ys - y0, y0 + row_h - ys)
        ids[y0:y0 + row_h] = (block + next_id)[None, :]
        dist[y0:y0 + row_h] = np.minimum(dx[None, :], dy[:, None])
        lu[y0:y0 + row_h] = (u - cum[block])[None, :]
        lv[y0:y0 + row_h] = (ys - y0)[:, None]
        rowi[y0:y0 + row_h] = r
        next_id += len(cuts)
    return ids, dist, rowi, lu, lv


def _per_id(rng, ids, values):
    """Pick a random entry of `values` (array-like rows) per id."""
    n = int(ids.max()) + 1
    values = np.asarray(values, np.float32)
    pick = rng.integers(0, len(values), n)
    return values[pick][ids]


def _per_id_scalar(rng, ids, lo, hi):
    n = int(ids.max()) + 1
    return rng.uniform(lo, hi, n).astype(np.float32)[ids]


def _grain(rng, h, w, along_x: bool, stretch=10.0, rings=0.0):
    """Wood grain field in [0,1]: anisotropic noise plus optional growth rings."""
    aniso = (1.0, stretch) if along_x else (stretch, 1.0)
    g = N.spectral(rng, h, w, beta=1.6, aniso=aniso)
    g2 = N.spectral(rng, h, w, beta=2.4, aniso=aniso)
    field = g * 0.6 + g2 * 0.8
    if rings > 0:
        yy, xx = _grid_coords(h, w)
        coord = yy if along_x else xx
        warpf = N.spectral(rng, h, w, beta=3.0, aniso=aniso) * 2.0
        field = field + 0.9 * np.sin(coord * rings + warpf)
    return C.normalize01(field)


# ===========================================================================
# Gray-box (developer) textures
# ===========================================================================

def _graybox(w, h, base, label=None, line16=0.86, line64=0.64, label_alpha=0.22):
    img = np.empty((h, w, 3), np.float32)
    img[:] = C.rgb(base)
    yy, xx = np.mgrid[0:h, 0:w]
    l16 = (xx % 16 == 0) | (yy % 16 == 0)
    l64 = (xx % 64 == 0) | (yy % 64 == 0)
    img[l16] *= line16
    img[l64] = C.rgb(base) * line64
    if label:
        font.draw_text(img, label, 3, h - 10, (0.0, 0.0, 0.0), alpha=label_alpha)
    return img


def gb_floor(rng, w, h):
    return _graybox(w, h, (92, 92, 92), f"{w}x{h}")


def gb_wall(rng, w, h):
    return _graybox(w, h, (128, 128, 128), f"{w}x{h}")


def gb_ceil(rng, w, h):
    return _graybox(w, h, (112, 112, 116), f"{w}x{h}")


def gb_trim(rng, w, h):
    img = _graybox(w, h, (150, 150, 150), None, line16=0.92, line64=0.70)
    yy = np.arange(h)[:, None]
    # two recessed bands give an obvious "trim" read in the editor
    band = ((yy >= 20) & (yy < 24)) | ((yy >= 40) & (yy < 44))
    img[np.broadcast_to(band, (h, w))] *= 0.72
    font.draw_text(img, f"{w}x{h}", 3, 27, (0, 0, 0), alpha=0.22)
    return img


def gb_orange(rng, w, h):
    return _graybox(w, h, (176, 104, 52), f"{w}x{h}")


def gb_blue(rng, w, h):
    return _graybox(w, h, (60, 112, 176), f"{w}x{h}")


def _nexus(w, h, base, accent, letter):
    img = _graybox(w, h, base, f"{w}x{h}")
    yy, xx = _grid_coords(h * 4, w * 4)
    cx, cy = w * 2, h * 2
    r = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2) / 4.0
    ring = (np.abs(r - 50.0) < 3.5).astype(np.float32)
    ring = C.downsample(ring, 4)
    acc = C.rgb(accent)
    img = img * (1 - ring[..., None]) + acc * ring[..., None]
    # inner disc slightly tinted so the marker reads from a distance
    disc = C.downsample((r < 46.5).astype(np.float32), 4)
    img = img * (1 - 0.18 * disc[..., None]) + acc * 0.18 * disc[..., None]
    font.draw_text_centered(img, letter, w // 2 + 1, h // 2 + 1, (0.0, 0.0, 0.0), scale=8, alpha=0.5)
    font.draw_text_centered(img, letter, w // 2, h // 2, acc, scale=8)
    return img


def gb_nexus_a(rng, w, h):
    return _nexus(w, h, (96, 86, 76), (232, 150, 56), "A")


def gb_nexus_b(rng, w, h):
    return _nexus(w, h, (76, 86, 98), (72, 158, 232), "B")


# ===========================================================================
# Tool textures (64x64, editor readability first)
# ===========================================================================

def _tool(w, h, c1, c2, label, pattern="diag", text=(1, 1, 1)):
    yy, xx = np.mgrid[0:h, 0:w]
    if pattern == "diag":
        m = ((xx + yy) // 8) % 2 == 0
    elif pattern == "check":
        m = ((xx // 8) + (yy // 8)) % 2 == 0
    elif pattern == "hatch":
        m = (((xx + yy) % 12) < 3) | (((xx - yy) % 12) < 3)
    else:
        m = np.zeros((h, w), bool)
    img = np.where(m[..., None], C.rgb(c1), C.rgb(c2)).astype(np.float32)
    # border
    border = (xx == 0) | (yy == 0) | (xx == w - 1) | (yy == h - 1)
    img[border] = C.rgb(c2) * 0.5
    # label plate
    tw, th = font.text_size(label)
    x0 = (w - tw) // 2 - 2
    y0 = (h - th) // 2 - 2
    img[y0:y0 + th + 4, x0:x0 + tw + 4] = np.array([0.05, 0.05, 0.06], np.float32)
    font.draw_text(img, label, x0 + 2, y0 + 2, text)
    return img


def tool_clip(rng, w, h):
    return _tool(w, h, (184, 64, 168), (124, 40, 112), "CLIP")


def tool_skip(rng, w, h):
    return _tool(w, h, (52, 104, 104), (36, 72, 72), "SKIP", "check")


def tool_hint(rng, w, h):
    return _tool(w, h, (214, 60, 72), (150, 34, 44), "HINT", "hatch")


def tool_trigger(rng, w, h):
    return _tool(w, h, (228, 146, 40), (172, 100, 22), "TRIGGER")


def tool_origin(rng, w, h):
    img = _tool(w, h, (48, 96, 208), (32, 64, 150), "ORIGIN", "none")
    yy, xx = _grid_coords(h, w)
    r = np.sqrt((xx - w / 2) ** 2 + (yy - h / 2) ** 2)
    ring = np.abs(r - 26) < 1.0
    cross = ((np.abs(xx - w / 2) < 1.0) | (np.abs(yy - h / 2) < 1.0)) & (r > 8)
    img[ring | cross] = np.array([0.9, 0.95, 1.0], np.float32)
    tw, th = font.text_size("ORIGIN")
    x0 = (w - tw) // 2
    y0 = (h - th) // 2
    img[y0 - 2:y0 + th + 2, x0 - 2:x0 + tw + 2] = np.array([0.05, 0.05, 0.06], np.float32)
    font.draw_text(img, "ORIGIN", x0, y0, (1, 1, 1))
    return img


def tool_nodraw(rng, w, h):
    return _tool(w, h, (208, 196, 64), (160, 150, 40), "NODRAW", "check", text=(1, 1, 0.85))


# ===========================================================================
# Material textures
# ===========================================================================

STONE_GREYS = [(118, 112, 104), (104, 100, 96), (128, 121, 110), (98, 95, 92),
               (112, 106, 98), (122, 118, 112), (108, 102, 92)]


def stone_brick1(rng, W, H, S=2):
    w, h = W * S, H * S
    ids, dist, rowi, lu, lv = _running_bond(rng, w, h, 32 * S, [48, 56, 64, 72, 80, 96], S)
    fine = N.spectral(rng, h, w, beta=1.2, fmin=0.02)
    chip_n = N.spectral(rng, h, w, beta=2.2)
    d = dist / S + chip_n * 0.9 - np.clip(N.spectral(rng, h, w, beta=1.5), 1.2, None) * 1.2
    mortar_hw = 1.6
    stone_m = C.smoothstep(mortar_hw - 0.4, mortar_hw + 0.4, d)

    base = _per_id(rng, ids, [C.rgb(c) for c in STONE_GREYS])
    bright = _per_id_scalar(rng, ids, 0.9, 1.08)[..., None]
    surface = N.fbm(rng, h, w, base_cells=6, octaves=5)
    stone = base * bright * (0.82 + 0.36 * surface[..., None])
    stone *= (1.0 + 0.06 * fine[..., None])
    # pits and flecks
    stone += _speckle(rng, h, w, 0.010, -0.12, -0.05)[..., None]
    stone += _speckle(rng, h, w, 0.006, 0.04, 0.08)[..., None]
    # crevice grime near joints (the only "lighting" we bake)
    grime = np.exp(-np.clip(d - mortar_hw, 0, None) / 3.0)
    stone *= (1.0 - 0.30 * grime)[..., None]
    cracks = _random_walk_mask(rng, w, h, 7, 22, 3.0 * S, max(1, S // 2), wander=0.9)
    stone *= (1.0 - 0.45 * cracks)[..., None]
    # damp moss creeping from the lower joints
    moss_n = N.fbm(rng, h, w, base_cells=3, octaves=4)
    moss = C.smoothstep(0.62, 0.8, moss_n) * np.exp(-np.clip(d - mortar_hw, 0, None) / 5.0)
    stone = C.lerp(stone, C.rgb((70, 80, 52)) * (0.8 + 0.4 * surface[..., None]), (0.55 * moss)[..., None])

    mortar = C.rgb((74, 68, 60)) * (0.75 + 0.45 * N.fbm(rng, h, w, 8, 4)[..., None])
    img = C.lerp(mortar, stone, stone_m[..., None])
    return img, S


def stone_floor1(rng, W, H, S=2):
    w, h = W * S, H * S
    f1, f2, cid = N.worley(rng, h, w, 5, 5, jitter=0.75)
    edge = (f2 - f1) / S + N.spectral(rng, h, w, beta=2.0) * 1.1
    grout = 1.7
    stone_m = C.smoothstep(grout - 0.5, grout + 0.5, edge)
    warm = [(122, 114, 102), (108, 104, 98), (130, 124, 112), (100, 96, 90),
            (116, 108, 96), (126, 116, 100), (94, 92, 90)]
    base = _per_id(rng, cid, [C.rgb(c) for c in warm])
    bright = _per_id_scalar(rng, cid, 0.88, 1.08)[..., None]
    surf = N.fbm(rng, h, w, 6, 5)
    stone = base * bright * (0.84 + 0.32 * surf[..., None])
    # foot-worn centres are slightly smoother/paler (wear, not light)
    worn = np.exp(-(f1 / S) / 22.0)
    stone = stone * (1 + 0.05 * worn[..., None])
    stone += _speckle(rng, h, w, 0.012, -0.10, -0.04)[..., None]
    stone += _speckle(rng, h, w, 0.005, 0.03, 0.07)[..., None]
    grime = np.exp(-np.clip(edge - grout, 0, None) / 3.5)
    stone *= (1.0 - 0.32 * grime)[..., None]
    cracks = _random_walk_mask(rng, w, h, 6, 18, 3.0 * S, max(1, S // 2), wander=1.0)
    stone *= (1.0 - 0.4 * cracks)[..., None]
    dirt = C.rgb((62, 54, 44)) * (0.7 + 0.5 * N.fbm(rng, h, w, 10, 3)[..., None])
    img = C.lerp(dirt, stone, stone_m[..., None])
    return img, S


def stone_block1(rng, W, H, S=2):
    w, h = W * S, H * S
    ids, dist, rowi, lu, lv = _running_bond(rng, w, h, 64 * S, [48, 64, 80], S)
    chip = N.spectral(rng, h, w, beta=2.4)
    d = dist / S + chip * 0.7
    stone_m = C.smoothstep(0.7, 1.4, d)
    sand = [(150, 142, 126), (140, 134, 120), (158, 148, 130), (134, 128, 118)]
    base = _per_id(rng, ids, [C.rgb(c) for c in sand])
    bright = _per_id_scalar(rng, ids, 0.92, 1.06)[..., None]
    surf = N.fbm(rng, h, w, 4, 5)
    yy, xx = _grid_coords(h, w)
    tooling = 0.5 + 0.5 * np.sin((xx + yy) * (2 * np.pi / (3.0 * S)) + N.spectral(rng, h, w, beta=2.5) * 1.5)
    stone = base * bright * (0.86 + 0.24 * surf[..., None]) * (0.97 + 0.04 * tooling[..., None])
    stone += _speckle(rng, h, w, 0.008, -0.08, -0.03)[..., None]
    grime = np.exp(-np.clip(d - 1.0, 0, None) / 2.5)
    stone *= (1.0 - 0.25 * grime)[..., None]
    cracks = _random_walk_mask(rng, w, h, 3, 16, 3.0 * S, max(1, S // 2), wander=0.8)
    stone *= (1.0 - 0.35 * cracks)[..., None]
    joint = C.rgb((88, 82, 72))
    img = C.lerp(np.broadcast_to(joint, stone.shape), stone, stone_m[..., None])
    return img, S


WOOD_PALETTE = [(0.0, (56, 38, 24)), (0.35, (88, 60, 38)), (0.7, (112, 80, 50)), (1.0, (138, 102, 64))]


def wood_plank1(rng, W, H, S=2):
    w, h = W * S, H * S
    plank_h = 16 * S
    rows = h // plank_h
    yy, xx = _grid_coords(h, w)
    row = (yy // plank_h).astype(int)
    ly = yy - row * plank_h
    # one butt joint per plank at a random x
    joints = rng.integers(0, W, rows) * S
    ux = (xx - joints[row]) % w
    plank_id = row * 2 + (ux > w / 2).astype(int)
    grain = _grain(rng, h, w, along_x=True, stretch=12.0, rings=2 * np.pi / (5.0 * S))
    tone = _per_id_scalar(rng, plank_id, 0.25, 0.75)
    t = np.clip(tone + (grain - 0.5) * 0.7, 0, 1)
    img = C.ramp(t, WOOD_PALETTE)
    gap_y = np.minimum(ly, plank_h - ly)
    gap_x = np.minimum(ux, w - ux)
    gap = np.minimum(gap_y, gap_x)
    grime = np.exp(-gap / (1.6 * S))
    img *= (1.0 - 0.35 * grime)[..., None]
    gap_m = (gap_y < 0.8 * S) | (gap_x < 0.8 * S)
    img[gap_m] = C.rgb((30, 21, 14))
    # nails near the butt joints
    for r in range(rows):
        for side in (-1, 1):
            nx = (joints[r] + side * 3 * S) % w
            for ny in (r * plank_h + 4 * S, r * plank_h + 12 * S):
                m = (np.abs(xx - nx) < 1.0 * S) & (np.abs(yy - ny) < 1.0 * S)
                img[m] = C.rgb((40, 38, 36))
    img += _speckle(rng, h, w, 0.004, -0.06, -0.02)[..., None]
    return img, S


def wood_beam1(rng, W, H, S=2):
    w, h = W * S, H * S
    yy, xx = _grid_coords(h, w)
    grain = _grain(rng, h, w, along_x=False, stretch=14.0, rings=2 * np.pi / (6.0 * S))
    t = np.clip(0.42 + (grain - 0.5) * 0.75, 0, 1)
    img = C.ramp(t, [(0.0, (46, 32, 20)), (0.4, (74, 52, 34)), (0.75, (96, 68, 44)), (1.0, (118, 86, 56))])
    # chamfered, grimy long edges
    edge = np.minimum(xx, w - xx) / S
    img *= (1.0 - 0.45 * np.exp(-edge / 3.0))[..., None]
    # drying checks (long vertical cracks)
    checks = np.zeros((h, w), np.float32)
    for _ in range(3):
        cx = rng.uniform(10, W - 10) * S
        y0 = rng.uniform(0, H) * S
        length = rng.uniform(30, 70) * S
        wob = N.spectral(rng, h, 1, beta=3.0)[:, 0] * 1.2 * S
        dy = (yy - y0) % h
        m = (dy < length) & (np.abs(xx - cx - wob[:, None]) < 0.6 * S)
        checks[m] = 1.0
    img *= (1.0 - 0.6 * checks)[..., None]
    # a knot
    kx, ky = rng.uniform(16, W - 16) * S, rng.uniform(0, H) * S
    dy = np.minimum(np.abs(yy - ky), h - np.abs(yy - ky))
    r = np.sqrt(((xx - kx) / 1.0) ** 2 + (dy / 1.6) ** 2) / S
    knot = np.exp(-(r / 3.0) ** 2)
    ring = 0.5 + 0.5 * np.cos(r * 2.2)
    img *= (1.0 - 0.45 * knot * (0.6 + 0.4 * ring))[..., None]
    return img, S


IRON = (72, 74, 80)
RUST = (112, 66, 38)


def metal_plate1(rng, W, H, S=2):
    w, h = W * S, H * S
    yy, xx = _grid_coords(h, w)
    plate = 64 * S
    lx = xx % plate
    ly = yy % plate
    seam_d = np.minimum(np.minimum(lx, plate - lx), np.minimum(ly, plate - ly)) / S
    pid = (yy // plate).astype(int) * 2 + (xx // plate).astype(int)
    mott = N.fbm(rng, h, w, 5, 5)
    base = C.rgb(IRON) * _per_id_scalar(rng, pid, 0.92, 1.06)[..., None]
    img = base * (0.82 + 0.3 * mott[..., None])
    blot = C.smoothstep(0.55, 0.75, N.fbm(rng, h, w, 3, 4))
    img *= (1.0 - 0.18 * blot)[..., None]
    # scratches
    scr = _random_walk_mask(rng, w, h, 40, 6, 2.0 * S, 1, wander=0.15)
    img += (0.05 * scr)[..., None]
    # rivets along every plate edge, 16 units apart
    rivet = np.zeros((h, w), np.float32)
    ring = np.zeros((h, w), np.float32)
    for gy in range(0, H, 16):
        for gx in range(0, W, 16):
            on_edge_x = (gx % 64) == 0
            on_edge_y = (gy % 64) == 0
            if not (on_edge_x or on_edge_y):
                continue
            for oy in (-4, 4) if on_edge_y else (0,):
                for ox in (-4, 4) if on_edge_x else (0,):
                    if on_edge_x and on_edge_y and (ox == 0 or oy == 0):
                        continue
                    cx = ((gx + ox) % W + 0.5) * S if on_edge_x else (gx + 8.5) * S
                    cy = ((gy + oy) % H + 0.5) * S if on_edge_y else (gy + 8.5) * S
                    dx = np.abs(xx - cx)
                    dx = np.minimum(dx, w - dx)
                    dy = np.abs(yy - cy)
                    dy = np.minimum(dy, h - dy)
                    r = np.sqrt(dx * dx + dy * dy) / S
                    rivet = np.maximum(rivet, (r < 1.8).astype(np.float32))
                    ring = np.maximum(ring, ((r >= 1.8) & (r < 2.6)).astype(np.float32))
    img = C.lerp(img, C.rgb((112, 112, 118)), (0.85 * rivet)[..., None])
    img *= (1.0 - 0.45 * ring)[..., None]
    # rust bleeding from seams and rivets
    rust_n = N.fbm(rng, h, w, 6, 4)
    rust_m = C.smoothstep(0.45, 0.8, rust_n) * (np.exp(-seam_d / 6.0) + 0.6 * N.blur_wrap(ring, 2.0 * S))
    img = C.lerp(img, C.rgb(RUST) * (0.8 + 0.4 * rust_n[..., None]), np.clip(rust_m, 0, 0.75)[..., None])
    seam = seam_d < 0.8
    img[seam] = C.rgb((28, 28, 32))
    img *= (1.0 - 0.3 * np.exp(-seam_d / 1.5))[..., None]
    return img, S


def grate1(rng, W, H, S=4):
    w, h = W * S, H * S
    yy, xx = _grid_coords(h, w)
    period = 16 * S
    bar = 4 * S
    lx = (xx + bar / 2) % period
    ly = (yy + bar / 2) % period
    bx = lx < bar
    by = ly < bar
    alpha = (bx | by).astype(np.float32)
    mott = N.fbm(rng, h, w, 6, 4)
    img = C.rgb((64, 62, 60)) * (0.8 + 0.35 * mott[..., None])
    rust = C.smoothstep(0.5, 0.8, N.fbm(rng, h, w, 5, 4))
    img = C.lerp(img, C.rgb(RUST), (0.6 * rust)[..., None])
    # darker bar edges, bolts at the crossings
    ex = np.minimum(lx, bar - lx)
    ey = np.minimum(ly, bar - ly)
    edge = np.where(bx & by, np.maximum(ex, ey), np.where(bx, ex, ey)) / S
    img *= (1.0 - 0.35 * np.exp(-edge / 0.7))[..., None]
    cross = bx & by
    cxd = np.abs(lx - bar / 2) / S
    cyd = np.abs(ly - bar / 2) / S
    bolt = cross & (np.sqrt(cxd ** 2 + cyd ** 2) < 1.3)
    img[bolt] = C.rgb((96, 94, 90))
    return img, S, alpha


def rock1(rng, W, H, S=2):
    w, h = W * S, H * S
    yy, xx = _grid_coords(h, w)
    wx = N.spectral(rng, h, w, beta=3.2) * 9 * S
    wy = N.spectral(rng, h, w, beta=3.2) * 9 * S
    # broken facets: domain-warped cells, each with its own tone
    f1, f2, cid = N.worley(rng, h, w, 4, 4, jitter=0.95)
    cid = N.warp_nearest(cid, wx, wy)
    gap = N.warp(f2 - f1, wx, wy)
    facet = _per_id_scalar(rng, cid, -0.12, 0.12)
    base = N.fbm(rng, h, w, 3, 6, gain=0.58)
    ridged = 1.0 - np.abs(N.spectral(rng, h, w, beta=2.3))
    ridged = C.normalize01(N.warp(ridged, wx * 0.6, wy * 0.6))
    grain = N.spectral(rng, h, w, beta=0.9, fmin=0.08)
    t = np.clip(0.48 + facet + 0.45 * (base - 0.5) + 0.25 * (ridged - 0.5) + 0.035 * grain, 0, 1)
    img = C.ramp(t, [(0.0, (40, 37, 34)), (0.3, (68, 63, 58)), (0.55, (94, 88, 79)),
                     (0.8, (118, 110, 97)), (1.0, (140, 131, 115))])
    # crevices: only part of the facet borders are open cracks
    open_edge = C.smoothstep(0.42, 0.62, N.fbm(rng, h, w, 3, 3))
    crack = (1.0 - C.smoothstep(0.2 * S, 1.6 * S, gap)) * open_edge
    img *= (1.0 - 0.55 * crack)[..., None]
    grime = (1.0 - C.smoothstep(0.0, 6.0 * S, gap)) * open_edge
    img *= (1.0 - 0.2 * grime)[..., None]
    img *= (1.0 - 0.2 * C.smoothstep(0.3, 0.0, ridged))[..., None]
    ochre = C.smoothstep(0.62, 0.85, N.fbm(rng, h, w, 4, 4))
    img = C.lerp(img, C.rgb((112, 92, 66)) * (0.75 + 0.5 * base[..., None]), (0.4 * ochre)[..., None])
    lichen = C.smoothstep(0.68, 0.76, N.fbm(rng, h, w, 10, 3)) * (t > 0.5)
    img = C.lerp(img, C.rgb((96, 102, 66)), (0.45 * lichen)[..., None])
    img += _speckle(rng, h, w, 0.012, -0.07, 0.05)[..., None]
    return img, S


def dirt1(rng, W, H, S=2):
    w, h = W * S, H * S
    b = N.fbm(rng, h, w, 4, 6)
    t = np.clip(0.2 + 0.7 * b + 0.15 * N.spectral(rng, h, w, beta=1.0) * 0.4, 0, 1)
    img = C.ramp(t, [(0.0, (60, 46, 34)), (0.45, (92, 72, 52)), (0.8, (114, 90, 64)), (1.0, (128, 104, 76))])
    f1, f2, cid = N.worley(rng, h, w, 12, 12, jitter=0.9)
    f1 = f1 + N.spectral(rng, h, w, beta=1.8) * 0.8 * S
    size = np.clip(_per_id_scalar(rng, cid, -2.0, 3.6), 0, None) * S
    peb = C.smoothstep(size + 0.3 * S, size - 0.3 * S, f1) * (size > 0)
    pcol = _per_id(rng, cid, [C.rgb(c) for c in [(118, 110, 98), (96, 90, 82), (134, 122, 104), (84, 76, 66)]])
    pcol = pcol * (0.85 + 0.3 * N.fbm(rng, h, w, 16, 2)[..., None])
    halo = np.exp(-np.clip(f1 - size, 0, None) / (0.8 * S)) * (size > 0.8 * S)
    img *= (1.0 - 0.22 * halo)[..., None]
    img = C.lerp(img, pcol, peb[..., None])
    img += _speckle(rng, h, w, 0.03, -0.08, 0.06)[..., None]
    return img, S


def grass1(rng, W, H, S=2):
    w, h = W * S, H * S
    soil = dirt1(np.random.default_rng(rng.integers(1 << 32)), W, H, S)[0]
    patch = N.fbm(rng, h, w, 3, 4)
    base = C.rgb((50, 58, 34)) * (0.8 + 0.4 * N.fbm(rng, h, w, 8, 3)[..., None])
    bare = C.smoothstep(0.32, 0.22, patch)
    img = C.lerp(base, soil, bare[..., None])
    canvas = Image.fromarray(C.to_u8(img), "RGB")
    dr = ImageDraw.Draw(canvas)
    greens = [(64, 80, 40), (76, 92, 46), (90, 104, 54), (104, 114, 60), (118, 118, 66), (58, 70, 36), (82, 84, 46)]
    n_blades = int(1800 * (W * H) / (128 * 128))
    for _ in range(n_blades):
        x, y = rng.random() * w, rng.random() * h
        px, py = int(x) % w, int(y) % h
        if bare[py, px] > 0.6 and rng.random() < 0.85:
            continue
        ang = -np.pi / 2 + rng.normal(0, 0.7)
        ln = rng.uniform(3, 7) * S
        col = greens[rng.integers(len(greens))]
        x2, y2 = x + np.cos(ang) * ln, y + np.sin(ang) * ln

        def _d(ox, oy, x=x, y=y, x2=x2, y2=y2, col=col):
            dr.line([(x + ox, y + oy), (x2 + ox, y2 + oy)], fill=col, width=max(1, S // 2 + 1))
        _wrap_draw(_d, w, h)
    img = np.asarray(canvas, np.float32) / 255.0
    img *= (0.9 + 0.2 * N.fbm(rng, h, w, 4, 3)[..., None])
    return img, S


def plaster1(rng, W, H, S=2):
    w, h = W * S, H * S
    mott = N.fbm(rng, h, w, 4, 6)
    img = C.rgb((176, 166, 146)) * (0.9 + 0.14 * mott[..., None])
    stain_n = N.fbm(rng, h, w, 2, 5)
    stain = C.smoothstep(0.55, 0.78, stain_n)
    img = C.lerp(img, C.rgb((142, 124, 94)), (0.5 * stain)[..., None])
    # vertical damp streaks
    streak = C.normalize01(N.spectral(rng, h, w, beta=2.0, aniso=(10.0, 1.0)))
    img *= (1.0 - 0.12 * C.smoothstep(0.6, 0.9, streak))[..., None]
    cracks = _random_walk_mask(rng, w, h, 5, 20, 2.5 * S, 1, wander=1.1)
    img *= (1.0 - 0.35 * cracks)[..., None]
    # a couple of chipped spots showing brick underneath
    chips = C.smoothstep(0.80, 0.86, N.fbm(rng, h, w, 3, 5))
    img = C.lerp(img, C.rgb((118, 70, 52)) * (0.8 + 0.3 * mott[..., None]), chips[..., None])
    img += _speckle(rng, h, w, 0.012, -0.08, -0.03)[..., None]
    return img, S


def roof_tile1(rng, W, H, S=2):
    w, h = W * S, H * S
    yy, xx = _grid_coords(h, w)
    th = 16 * S
    tw = 16 * S
    row = (yy // th).astype(int)
    ly = yy - row * th

    def tile_u(r):
        off = (r % 2) * (tw // 2)
        u = (xx - off) % tw
        return u, ((xx - off) // tw).astype(int) % (W // 16)
    u0, col0 = tile_u(row)
    curve = th - 4.0 * S * ((u0 - tw / 2) / (tw / 2)) ** 2
    below = ly > curve
    rows_n = H // 16
    row_eff = np.where(below, (row + 1) % rows_n, row)
    u1, col1 = tile_u(row_eff)
    col = np.where(below, col1, col0)
    u = np.where(below, u1, u0)
    tid = row_eff * 64 + col
    terra = [(138, 74, 52), (122, 66, 48), (150, 86, 58), (112, 62, 46), (132, 80, 56), (144, 78, 50)]
    base = _per_id(rng, tid, [C.rgb(c) for c in terra])
    surf = N.fbm(rng, h, w, 8, 4)
    img = base * (0.85 + 0.3 * surf[..., None])
    # vertical gap between neighbouring tiles
    gap = np.minimum(u, tw - u) / S
    img *= (1.0 - 0.5 * np.exp(-gap / 0.8))[..., None]
    # grime under the overlapping edge of the row above (only for pixels that
    # belong to the lower row)
    dist_to_edge = np.where(below, (ly - curve) / S, 99.0)
    img *= (1.0 - 0.45 * np.exp(-dist_to_edge / 1.6))[..., None]
    moss = C.smoothstep(0.66, 0.8, N.fbm(rng, h, w, 6, 4))
    img = C.lerp(img, C.rgb((84, 92, 56)), (0.6 * moss)[..., None])
    img += _speckle(rng, h, w, 0.01, -0.06, 0.03)[..., None]
    return img, S


def _crate_face(rng, W, H, S, frame=8):
    """Wooden crate face (also used for the prop atlas)."""
    w, h = W * S, H * S
    yy, xx = _grid_coords(h, w)
    fr = frame * W / 64.0 * S
    grain_h = _grain(rng, h, w, along_x=True, stretch=10.0, rings=2 * np.pi / (4.0 * S))
    grain_v = _grain(rng, h, w, along_x=False, stretch=10.0, rings=2 * np.pi / (4.0 * S))
    pine = [(0.0, (92, 66, 40)), (0.5, (138, 102, 62)), (1.0, (166, 128, 82))]
    inner_planks = 3
    pw = (w - 2 * fr) / inner_planks
    plank_idx = np.clip(((xx - fr) // pw).astype(int), 0, inner_planks - 1)
    tone = np.array([0.45, 0.55, 0.5])[plank_idx]
    img = C.ramp(np.clip(tone + (grain_v - 0.5) * 0.6, 0, 1), pine)
    lx = (xx - fr) - plank_idx * pw
    pgap = np.minimum(lx, pw - lx)
    img *= (1.0 - 0.4 * np.exp(-pgap / (1.0 * S)))[..., None]
    # diagonal brace (bottom-left to top-right)
    diag = np.abs((xx - fr) - ((h - fr) - yy)) / np.sqrt(2)
    brace_w = fr * 0.85
    brace = diag < brace_w
    bimg = C.ramp(np.clip(0.4 + (grain_h - 0.5) * 0.6, 0, 1), pine)
    img = np.where(brace[..., None], bimg * 0.92, img)
    img *= (1.0 - 0.35 * np.exp(-np.abs(diag - brace_w) / (1.0 * S)))[..., None]
    # frame
    in_frame_x = (xx < fr) | (xx > w - fr)
    in_frame_y = (yy < fr) | (yy > h - fr)
    fimg_h = C.ramp(np.clip(0.36 + (grain_h - 0.5) * 0.6, 0, 1), pine)
    fimg_v = C.ramp(np.clip(0.36 + (grain_v - 0.5) * 0.6, 0, 1), pine)
    img = np.where(in_frame_y[..., None], fimg_h, np.where(in_frame_x[..., None], fimg_v, img))
    fd = np.minimum.reduce([np.abs(xx - fr), np.abs(xx - (w - fr)), np.abs(yy - fr), np.abs(yy - (h - fr))])
    img *= (1.0 - 0.45 * np.exp(-fd / (0.9 * S)))[..., None]
    edge = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy))
    img *= (1.0 - 0.4 * np.exp(-edge / (1.0 * S)))[..., None]
    # nails at the frame corners
    for cx in (fr / 2, w - fr / 2):
        for cy in (fr / 2, h - fr / 2):
            m = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2) < 1.1 * S * W / 64.0
            img[m] = C.rgb((44, 42, 40))
    return img


def crate1(rng, W, H, S=4):
    return _crate_face(rng, W, H, S), S


def door_wood1(rng, W, H, S=2):
    w, h = W * S, H * S
    yy, xx = _grid_coords(h, w)
    widths = np.array([26, 25, 26, 25, 26]) * S
    cum = np.concatenate([[0], np.cumsum(widths)])
    pid = np.clip(np.searchsorted(cum, xx, side="right") - 1, 0, 4)
    lx = xx - cum[pid]
    grain = _grain(rng, h, w, along_x=False, stretch=14.0, rings=2 * np.pi / (5.0 * S))
    tone = np.array([0.42, 0.5, 0.38, 0.47, 0.44])[pid]
    oak = [(0.0, (44, 30, 20)), (0.45, (78, 54, 36)), (0.8, (100, 70, 46)), (1.0, (120, 86, 56))]
    img = C.ramp(np.clip(tone + (grain - 0.5) * 0.7, 0, 1), oak)
    gap = np.minimum(lx, widths[pid] - lx) / S
    img *= (1.0 - 0.5 * np.exp(-gap / 1.0))[..., None]
    edge = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy)) / S
    img *= (1.0 - 0.35 * np.exp(-edge / 2.0))[..., None]
    iron = C.rgb((58, 58, 62)) * (0.8 + 0.35 * N.fbm(rng, h, w, 6, 4)[..., None])
    rust = C.smoothstep(0.55, 0.8, N.fbm(rng, h, w, 5, 4))
    iron = C.lerp(iron, C.rgb(RUST), (0.5 * rust)[..., None])
    for y0 in (40, 196):
        band = (yy >= y0 * S) & (yy < (y0 + 12) * S)
        bd = np.clip(np.minimum(yy - y0 * S, (y0 + 12) * S - yy) / S, 0, None)
        shade = (1.0 - 0.35 * np.exp(-bd / 1.0))[..., None]
        img = np.where(band[..., None], iron * shade, img)
        # crevice grime just outside the strap
        near = (~band) & (np.minimum(np.abs(yy - y0 * S), np.abs(yy - (y0 + 12) * S)) < 2 * S)
        img[near] *= 0.7
        for rx in range(8, W, 16):
            m = np.sqrt((xx - rx * S) ** 2 + (yy - (y0 + 6) * S) ** 2) < 1.6 * S
            img[m] = C.rgb((100, 98, 96))
    # lock plate + ring handle
    plate = (np.abs(xx - 104 * S) < 6 * S) & (np.abs(yy - 128 * S) < 11 * S)
    img = np.where(plate[..., None], iron * 1.05, img)
    key = (np.abs(xx - 104 * S) < 1.2 * S) & (yy > 130 * S) & (yy < 136 * S)
    img[key] = C.rgb((12, 10, 10))
    r = np.sqrt((xx - 104 * S) ** 2 + (yy - 146 * S) ** 2) / S
    ring = np.abs(r - 7.0) < 1.4
    img[ring] = C.rgb((88, 86, 84))
    img[(np.abs(r - 7.0) >= 1.4) & (np.abs(r - 7.0) < 2.2)] *= 0.65
    return img, S


def rune_glow1(rng, W, H, S=4):
    w, h = W * S, H * S
    yy, xx = _grid_coords(h, w)
    mott = N.fbm(rng, h, w, 4, 5)
    stone = C.rgb((44, 44, 52)) * (0.8 + 0.35 * mott[..., None])
    cracks = _random_walk_mask(rng, w, h, 3, 14, 2.0 * S, 1, wander=1.0)
    stone *= (1.0 - 0.4 * cracks)[..., None]
    # original warding glyph: outer ring, central stave, two chevrons, 4 nodes
    im = Image.new("L", (w, h), 0)
    dr = ImageDraw.Draw(im)
    c = w / 2
    lw = int(2.2 * S)
    R = 24 * S
    dr.ellipse([c - R, c - R, c + R, c + R], outline=255, width=lw)
    dr.line([(c, c - 17 * S), (c, c + 17 * S)], fill=255, width=lw)
    dr.line([(c - 10 * S, c - 4 * S), (c, c - 13 * S), (c + 10 * S, c - 4 * S)], fill=255, width=lw, joint="curve")
    dr.line([(c - 10 * S, c + 9 * S), (c, c), (c + 10 * S, c + 9 * S)], fill=255, width=lw, joint="curve")
    for ang in (0, 90, 180, 270):
        a = np.deg2rad(ang + 45)
        px, py = c + np.cos(a) * R, c + np.sin(a) * R
        rr = 3.2 * S
        dr.ellipse([px - rr, py - rr, px + rr, py + rr], fill=255)
    glyph = np.asarray(im, np.float32) / 255.0
    halo = N.blur_wrap(glyph, 3.0 * S)
    halo = halo / max(halo.max(), 1e-6)
    wide = N.blur_wrap(glyph, 7.0 * S)
    wide = wide / max(wide.max(), 1e-6)
    violet = C.rgb((150, 64, 236))
    core = C.rgb((236, 208, 255))
    img = stone * (1 - 0.7 * halo[..., None]) + violet * (0.9 * halo + 0.35 * wide)[..., None]
    img = C.lerp(img, core, glyph[..., None])
    return img, S


def ladder1(rng, W, H, S=2):
    w, h = W * S, H * S
    yy, xx = _grid_coords(h, w)
    back = C.rgb((34, 30, 28)) * (0.8 + 0.4 * N.fbm(rng, h, w, 4, 4)[..., None])
    grain_v = _grain(rng, h, w, along_x=False, stretch=12.0, rings=2 * np.pi / (4.0 * S))
    grain_h = _grain(rng, h, w, along_x=True, stretch=12.0, rings=2 * np.pi / (4.0 * S))
    wood = [(0.0, (70, 50, 32)), (0.5, (112, 82, 52)), (1.0, (140, 104, 66))]
    img = back.copy()
    # cast-shadow-free grime band behind the rungs/rails
    ly = yy % (16 * S)
    rung = (ly >= 6 * S) & (ly < 10 * S) & (xx >= 12 * S) & (xx < 52 * S)
    rail = ((xx >= 8 * S) & (xx < 16 * S)) | ((xx >= 48 * S) & (xx < 56 * S))
    rung_img = C.ramp(np.clip(0.5 + (grain_h - 0.5) * 0.6, 0, 1), wood)
    rail_img = C.ramp(np.clip(0.45 + (grain_v - 0.5) * 0.6, 0, 1), wood)
    img = np.where(rung[..., None], rung_img, img)
    rd = np.minimum(np.abs(ly - 6 * S), np.abs(ly - 10 * S)) / S
    img = np.where(rung[..., None], img * (1.0 - 0.3 * np.exp(-rd / 0.8))[..., None], img)
    img = np.where(rail[..., None], rail_img, img)
    ed = np.minimum.reduce([np.abs(xx - 8 * S), np.abs(xx - 16 * S), np.abs(xx - 48 * S), np.abs(xx - 56 * S)]) / S
    img = np.where(rail[..., None], img * (1.0 - 0.35 * np.exp(-ed / 0.9))[..., None], img)
    for cx in (12 * S, 52 * S):
        m = (np.abs(xx - cx) < 1.0 * S) & (np.abs(ly - 8 * S) < 1.0 * S)
        img[m] = C.rgb((40, 40, 42))
    return img, S


def water1(rng, W, H, S=2):
    w, h = W * S, H * S
    n1 = N.fbm(rng, h, w, 3, 5)
    wx = N.spectral(rng, h, w, beta=3.0) * 5 * S
    wy = N.spectral(rng, h, w, beta=3.0) * 5 * S
    n2 = N.warp(N.fbm(rng, h, w, 5, 4), wx, wy)
    web = 1.0 - C.smoothstep(0.0, 0.06, np.abs(n2 - 0.5))
    t = np.clip(0.3 + 0.5 * n1, 0, 1)
    img = C.ramp(t, [(0.0, (16, 38, 48)), (0.5, (24, 58, 68)), (1.0, (38, 82, 92))])
    img = C.lerp(img, C.rgb((70, 124, 128)), (0.55 * web)[..., None])
    crest = (web > 0.8) & (n1 > 0.6)
    img[crest] = C.lerp(img[crest], C.rgb((120, 164, 160)), 0.5)
    return img, S


def detail_grain(rng, W, H):
    """Grayscale detail texture centred on 128 (multiply x2 is neutral)."""
    hi = N.spectral(rng, H, W, beta=0.6, fmin=0.15)
    mid = N.spectral(rng, H, W, beta=1.4, fmin=0.04)
    specks = _speckle(rng, H, W, 0.02, -1.5, 1.5)
    f = hi * 0.6 + mid * 0.45 + specks
    f = (f - f.mean()) / f.std()
    vals = 128.0 + f * 15.0
    q = np.clip(np.round(vals), 0, 255)
    # nudge so the 8-bit mean is exactly 128 (within rounding)
    for _ in range(8):
        err = q.mean() - 128.0
        if abs(err) < 0.05:
            break
        q = np.clip(np.round(vals - err), 0, 255)
        vals = vals - err
    return q.astype(np.float32) / 255.0


# ===========================================================================
# Ashford Keep set (MVP M7: the temporary art pass; MVP_PLAN 4.6)
# ===========================================================================
# Readable placeholders: cobbled yards and lanes, the keep's darker rubble
# walls, trim on ledge tops, the two site floor markers (warm A, cool B),
# team banners at the spawns and A / B plaques at the site entrances.

def ak_cobble(rng, W, H, S=2):
    w, h = W * S, H * S
    f1, f2, cid = N.worley(rng, h, w, 6, 6, jitter=0.7)
    edge = (f2 - f1) / S + N.spectral(rng, h, w, beta=2.0) * 0.8
    stone_m = C.smoothstep(1.4, 2.6, edge)
    tones = [(104, 98, 90), (92, 88, 84), (112, 104, 94), (86, 82, 78), (98, 92, 86)]
    base = _per_id(rng, cid, [C.rgb(c) for c in tones])
    bright = _per_id_scalar(rng, cid, 0.88, 1.1)[..., None]
    dome = np.clip(1.0 - (f1 / S) / 12.0, 0.0, 1.0)
    surf = N.fbm(rng, h, w, 8, 4)
    stone = base * bright * (0.80 + 0.20 * dome[..., None] + 0.16 * surf[..., None])
    stone += _speckle(rng, h, w, 0.01, -0.08, -0.03)[..., None]
    mud = C.rgb((58, 50, 40)) * (0.7 + 0.5 * N.fbm(rng, h, w, 10, 3)[..., None])
    return C.lerp(mud, stone, stone_m[..., None]), S


def ak_wall(rng, W, H, S=2):
    w, h = W * S, H * S
    ids, dist, rowi, lu, lv = _running_bond(rng, w, h, 16 * S, [24, 32, 40, 48], S)
    d = dist / S + N.spectral(rng, h, w, beta=2.2) * 1.0
    stone_m = C.smoothstep(0.9, 1.7, d)
    greys = [(84, 80, 76), (74, 72, 70), (92, 86, 80), (68, 66, 64), (80, 76, 70)]
    base = _per_id(rng, ids, [C.rgb(c) for c in greys])
    bright = _per_id_scalar(rng, ids, 0.86, 1.08)[..., None]
    surf = N.fbm(rng, h, w, 5, 5)
    stone = base * bright * (0.82 + 0.34 * surf[..., None])
    grime = np.exp(-np.clip(d - 1.2, 0, None) / 3.0)
    stone *= (1.0 - 0.28 * grime)[..., None]
    # soot streaks running down from the top (a besieged keep)
    soot = C.smoothstep(0.55, 0.85, N.fbm(rng, h, w, 3, 4))
    stone *= (1.0 - 0.25 * soot)[..., None]
    mortar = C.rgb((52, 48, 44)) * (0.8 + 0.4 * N.fbm(rng, h, w, 8, 3)[..., None])
    return C.lerp(mortar, stone, stone_m[..., None]), S


def ak_trim(rng, W, H, S=2):
    w, h = W * S, H * S
    yy, xx = _grid_coords(h, w)
    surf = N.fbm(rng, h, w, 4, 4)
    img = C.rgb((150, 140, 122)) * (0.86 + 0.24 * surf[..., None])
    # a bevelled band with dentils: reads as "edge / ledge" from a distance
    band = (yy % (32 * S) < 3 * S) | (yy % (32 * S) > 29 * S)
    img[band] *= 0.62
    dent = ((xx // (8 * S)) % 2 == 0) & ((yy % (32 * S)) > 22 * S) & ((yy % (32 * S)) < 28 * S)
    img[dent] *= 0.78
    img += _speckle(rng, h, w, 0.008, -0.06, -0.02)[..., None]
    return img, S


def _ak_marker(rng, W, H, accent, letter, S=2):
    """Site floor marker: flagstones with a carved rune ring and the site letter."""
    img, _ = stone_floor1(rng, W, H, S)
    h, w = img.shape[:2]
    yy, xx = _grid_coords(h, w)
    r = np.sqrt((xx - w / 2) ** 2 + (yy - h / 2) ** 2) / S
    acc = C.rgb(accent)
    ring = C.smoothstep(3.0, 1.5, np.abs(r - 52.0))
    ticks = (np.abs(r - 44.0) < 3.0) & ((np.floor(np.arctan2(yy - h / 2, xx - w / 2) / (np.pi / 12)) % 2) == 0)
    img = C.lerp(img, acc, (0.9 * ring)[..., None])
    img[ticks] = img[ticks] * 0.5 + acc * 0.5
    img = img * (1 - 0.15 * (r < 40)[..., None]) + acc * 0.15 * (r < 40)[..., None]
    font.draw_text_centered(img, letter, w // 2 + S, h // 2 + S, (0.0, 0.0, 0.0), scale=8 * S, alpha=0.5)
    font.draw_text_centered(img, letter, w // 2, h // 2, acc, scale=8 * S)
    return img, S


def ak_nexus_a(rng, W, H):
    return _ak_marker(rng, W, H, (236, 150, 52), "A")


def ak_nexus_b(rng, W, H):
    return _ak_marker(rng, W, H, (80, 166, 240), "B")


def _ak_banner(rng, W, H, cloth, dark, emblem, S=2):
    """A hanging cloth banner in a team colour (team first, MVP_PLAN 4.6)."""
    w, h = W * S, H * S
    yy, xx = _grid_coords(h, w)
    folds = 0.5 + 0.5 * np.sin(xx * (2 * np.pi / (16.0 * S)) + N.spectral(rng, h, w, beta=2.5) * 0.6)
    weave = N.fbm(rng, h, w, 16, 3)
    img = C.rgb(cloth) * (0.78 + 0.18 * folds[..., None] + 0.10 * weave[..., None])
    # dark border and a pole sleeve at the top
    border = (xx < 4 * S) | (xx >= w - 4 * S) | (yy < 10 * S)
    img[border] = C.rgb(dark) * (0.85 + 0.2 * weave[border][..., None])
    # a simple original emblem in the middle
    im = Image.new("L", (w, h), 0)
    dr = ImageDraw.Draw(im)
    cx, cy = w / 2, h * 0.45
    if emblem == "flame":
        dr.polygon([(cx, cy - 22 * S), (cx + 12 * S, cy + 4 * S), (cx + 4 * S, cy + 16 * S),
                    (cx - 4 * S, cy + 16 * S), (cx - 12 * S, cy + 4 * S)], fill=255)
    else:  # lantern
        dr.rectangle([cx - 9 * S, cy - 12 * S, cx + 9 * S, cy + 14 * S], outline=255, width=3 * S)
        dr.ellipse([cx - 5 * S, cy - 4 * S, cx + 5 * S, cy + 8 * S], fill=255)
        dr.line([(cx, cy - 22 * S), (cx, cy - 12 * S)], fill=255, width=2 * S)
    m = np.asarray(im, np.float32) / 255.0
    img = C.lerp(img, C.rgb(dark), m[..., None] * 0.85)
    # swallowtail cut at the bottom is drawn as a darker notch (brush art keeps the shape square)
    notch = (yy > h - 18 * S) & (np.abs(xx - w / 2) < (yy - (h - 18 * S)))
    img[notch] = C.rgb((28, 24, 22))
    return img, S


def ak_banner_cov(rng, W, H):
    return _ak_banner(rng, W, H, (214, 104, 34), (70, 30, 16), "flame")


def ak_banner_war(rng, W, H):
    return _ak_banner(rng, W, H, (54, 120, 214), (18, 34, 70), "lantern")


def _ak_sign(rng, W, H, accent, letter, S=2):
    """A wooden plaque with a big site letter, for the site entrances."""
    img, _ = wood_plank1(rng, W, H, S)
    h, w = img.shape[:2]
    yy, xx = _grid_coords(h, w)
    frame = (xx < 4 * S) | (xx >= w - 4 * S) | (yy < 4 * S) | (yy >= h - 4 * S)
    img[frame] = C.rgb(accent) * 0.55
    font.draw_text_centered(img, letter, w // 2 + S, h // 2 + S, (0.0, 0.0, 0.0), scale=6 * S, alpha=0.6)
    font.draw_text_centered(img, letter, w // 2, h // 2, C.rgb(accent), scale=6 * S)
    return img, S


def ak_sign_a(rng, W, H):
    return _ak_sign(rng, W, H, (240, 160, 64), "A")


def ak_sign_b(rng, W, H):
    return _ak_sign(rng, W, H, (96, 176, 244), "B")


# ===========================================================================
# Registry
# ===========================================================================

def _specs() -> list[TexSpec]:
    from . import sky as SKY
    from . import theme_textures as THEME
    T = TexSpec
    return [
        T("gb_floor", "gb_floor", 128, 128, "RGB", "graybox", gb_floor),
        T("gb_wall", "gb_wall", 128, 128, "RGB", "graybox", gb_wall),
        T("gb_ceil", "gb_ceil", 128, 128, "RGB", "graybox", gb_ceil),
        T("gb_trim", "gb_trim", 64, 64, "RGB", "graybox", gb_trim),
        T("gb_orange", "gb_orange", 128, 128, "RGB", "graybox", gb_orange),
        T("gb_blue", "gb_blue", 128, 128, "RGB", "graybox", gb_blue),
        T("gb_nexus_a", "gb_nexus_a", 128, 128, "RGB", "graybox", gb_nexus_a),
        T("gb_nexus_b", "gb_nexus_b", 128, 128, "RGB", "graybox", gb_nexus_b),
        T("stone_brick1", "stone_brick1", 256, 256, "RGB", "material", stone_brick1),
        T("stone_floor1", "stone_floor1", 256, 256, "RGB", "material", stone_floor1),
        T("stone_block1", "stone_block1", 128, 128, "RGB", "material", stone_block1),
        T("wood_plank1", "wood_plank1", 128, 128, "RGB", "material", wood_plank1),
        T("wood_beam1", "wood_beam1", 64, 128, "RGB", "material", wood_beam1),
        T("metal_plate1", "metal_plate1", 128, 128, "RGB", "material", metal_plate1),
        T("{grate1", "{grate1", 64, 64, "RGBA", "material", grate1),
        T("rock1", "rock1", 256, 256, "RGB", "material", rock1),
        T("dirt1", "dirt1", 128, 128, "RGB", "material", dirt1),
        T("grass1", "grass1", 128, 128, "RGB", "material", grass1),
        T("plaster1", "plaster1", 128, 128, "RGB", "material", plaster1),
        T("roof_tile1", "roof_tile1", 128, 128, "RGB", "material", roof_tile1),
        T("crate1", "crate1", 64, 64, "RGB", "material", crate1),
        T("door_wood1", "door_wood1", 128, 256, "RGB", "material", door_wood1),
        T("rune_glow1", "rune_glow1", 64, 64, "RGB", "material", rune_glow1),
        T("ladder1", "ladder1", 64, 128, "RGB", "material", ladder1),
        T("*water1", "water1", 128, 128, "RGB", "material", water1),
        T("ak_cobble", "ak_cobble", 128, 128, "RGB", "material", ak_cobble),
        T("ak_wall", "ak_wall", 128, 128, "RGB", "material", ak_wall),
        T("ak_trim", "ak_trim", 64, 64, "RGB", "material", ak_trim),
        T("ak_nexus_a", "ak_nexus_a", 128, 128, "RGB", "material", ak_nexus_a),
        T("ak_nexus_b", "ak_nexus_b", 128, 128, "RGB", "material", ak_nexus_b),
        T("ak_banner_cov", "ak_banner_cov", 64, 128, "RGB", "material", ak_banner_cov),
        T("ak_banner_war", "ak_banner_war", 64, 128, "RGB", "material", ak_banner_war),
        T("ak_sign_a", "ak_sign_a", 64, 64, "RGB", "material", ak_sign_a),
        T("ak_sign_b", "ak_sign_b", 64, 64, "RGB", "material", ak_sign_b),
        T("sky_dusk", "sky_dusk", 128, 128, "RGB", "sky", SKY.sky_dusk_flat),
        *[T(n, n, 128, 128, "RGB", "sky", SKY.flat_standin(n)) for n in SKY.SKIES],  # painted skies (sky.py)
        T("clip", "clip", 64, 64, "RGB", "tool", tool_clip),
        T("skip", "skip", 64, 64, "RGB", "tool", tool_skip),
        T("hint", "hint", 64, 64, "RGB", "tool", tool_hint),
        T("trigger", "trigger", 64, 64, "RGB", "tool", tool_trigger),
        T("origin", "origin", 64, 64, "RGB", "tool", tool_origin),
        T("nodraw", "nodraw", 64, 64, "RGB", "tool", tool_nodraw),
    ] + THEME.specs(T)


WORLD_TEXTURES = None  # populated lazily (sky module imports this one)


def world_textures() -> list[TexSpec]:
    global WORLD_TEXTURES
    if WORLD_TEXTURES is None:
        WORLD_TEXTURES = _specs()
    return WORLD_TEXTURES


DETAIL = TexSpec("detail_grain", "detail_grain", 128, 128, "L", "detail", detail_grain)


def generate() -> list[str]:
    written = []
    for spec in world_textures():
        rng = C.rng_for("tex/" + spec.name)
        path = C.out_path("textures", spec.file + ".png")
        res = spec.func(rng, spec.width, spec.height)
        if spec.mode == "RGBA":
            img, S, alpha = res
            C.finish_rgba_cutout(img, alpha, path, supersample=S)
        elif isinstance(res, tuple):
            img, S = res
            C.finish_rgb(img, path, supersample=S)
        else:
            C.finish_rgb(res, path)
        written.append(C.rel_content(path))
    rng = C.rng_for("tex/detail_grain")
    path = C.out_path("textures", DETAIL.file + ".png")
    C.save_gray(detail_grain(rng, DETAIL.width, DETAIL.height), path)
    written.append(C.rel_content(path))
    return written


# ===========================================================================
# Preview contact sheet
# ===========================================================================

def make_preview_sheet() -> str:
    from . import sky as SKY
    entries = [(s.name, C.content_dir() / "textures" / (s.file + ".png")) for s in world_textures()]
    entries.append(("detail_grain", C.content_dir() / "textures" / "detail_grain.png"))
    for face in SKY.FACES:
        entries.append((f"sky_{face}", C.content_dir() / "textures" / "sky" / f"sky_dusk_{face}.png"))
    cols, cell, thumb = 10, 100, 84
    rows = (len(entries) + cols - 1) // cols
    sheet = np.zeros((rows * (cell + 12) + 18, cols * cell, 3), np.float32)
    sheet[:] = C.rgb((22, 22, 26))
    font.draw_text(sheet, "SPELLSTRIKE PLACEHOLDER WORLD TEXTURES (GENERATED)", 6, 5, (0.85, 0.8, 0.7))
    for i, (label, path) in enumerate(entries):
        im = Image.open(path)
        if im.mode == "RGBA":
            bg = Image.new("RGBA", im.size, (40, 40, 48, 255))
            checker = np.indices(im.size[::-1]).sum(axis=0) // 4 % 2
            bgarr = np.asarray(bg).copy()
            bgarr[checker == 1, :3] = (70, 70, 80)
            im = Image.alpha_composite(Image.fromarray(bgarr, "RGBA"), im)
        im = im.convert("RGB")
        sw, sh = im.size
        scale = thumb / max(sw, sh)
        tw, th = max(1, int(round(sw * scale))), max(1, int(round(sh * scale)))
        resample = Image.NEAREST if scale >= 1 else Image.BOX
        t = np.asarray(im.resize((tw, th), resample), np.float32) / 255.0
        r, c = divmod(i, cols)
        x0 = c * cell + (cell - tw) // 2
        y0 = 18 + r * (cell + 12) + (thumb - th) // 2 + 4
        sheet[y0:y0 + th, x0:x0 + tw] = t
        txt = label.upper()
        txt = txt if len(txt) <= 16 else txt[:15] + "."
        tw_, _ = font.text_size(txt)
        font.draw_text(sheet, txt, c * cell + (cell - tw_) // 2, 18 + r * (cell + 12) + thumb + 8, (0.78, 0.78, 0.74))
    path = C.out_path("textures", "_preview_sheet.png")
    C.save_png(Image.fromarray(C.to_u8(sheet), "RGB"), path)
    return C.rel_content(path)
