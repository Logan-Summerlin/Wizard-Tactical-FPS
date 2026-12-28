"""Ashford Keep: a castle at golden hour. Warm limestone outside, every building with its own walls and roof; inside,
the Covenant's side is brick, ochre and red, the Wardens' side oak, damask and blue. See texsets/__init__.py."""

from functools import partial

import numpy as np

from .. import (brushwork as B, common as C, hangings as HANG, noise as N, ornament as ORN, patterns as P,
                pictures as X, surfaces as F)
from ..paint import calm, per_id, sheet, texture as T
from .shared import GRAIN

AK_STONE = [(196, 164, 118), (186, 152, 108), (204, 172, 126), (178, 146, 104)]
AK_PALE = [(214, 200, 172), (204, 188, 160), (222, 208, 182), (198, 184, 158)]      # the chapel's and the hall's stone
AK_GREY = [(168, 162, 156), (156, 150, 148), (178, 170, 160), (148, 144, 144)]      # the Wardens' tower
AK_CRYPT = [(150, 146, 142), (138, 136, 136), (158, 154, 148), (130, 130, 134)]     # what lies under the ground
AK_BRICK = [(172, 108, 80), (158, 96, 72), (184, 122, 92), (164, 112, 90)]
AK_WOOD = [(0.0, (70, 46, 28)), (0.4, (104, 70, 42)), (0.75, (132, 92, 56)), (1.0, (152, 110, 68))]
AK_OAK = [(0.0, (78, 60, 44)), (0.5, (120, 96, 70)), (1.0, (160, 132, 98))]         # paler, and not red by firelight
AK_ASH = [(0.0, (92, 86, 80)), (0.5, (138, 130, 118)), (1.0, (172, 164, 150))]      # weathered boards
AK_GOLD = (222, 184, 96)
AK_BLUE = (62, 92, 140)
AK_CREAM = (214, 196, 160)


# ---- Painters only this castle needs ----

def _ak_fans(rng, W, H, *, palette, joint, fan=128, sett=8, value=0.55, contrast=0.07, S=2):
    """A street of setts laid in fans: rows of small stones in arcs, each fan over the two below it."""
    w, h, yy, xx = sheet(W, H, S)
    x, y, r = xx / S, yy / S, fan / 2
    ids, d = np.zeros((h, w), np.int64), np.full((h, w), 99.0, np.float32)
    rows, cols = round(H / r), round(W / fan)
    for k in range(rows + 1, -2, -1):
        c = np.floor((x - r * (k % 2)) / fan)
        dx, dy = x - r * (k % 2) - (c + 0.5) * fan, y - k * r
        away, turn = np.hypot(dx, dy), np.arctan2(dx, dy) / (2 * np.pi) + 0.5
        ring = np.floor(away / sett)
        count = np.maximum(1, np.round(2 * np.pi * (ring + 0.5) / 1.15))
        at = turn * count + 0.5 * (ring % 2)
        along, long = (at % 1.0) * 2 * np.pi * away / count, 2 * np.pi * away / count
        own = np.minimum(np.minimum(away % sett, sett - away % sett), np.minimum(along, long - along))
        stone = ((k % rows) * cols + c % cols) * 8192 + ring * 128 + np.floor(at) % count
        on = away < r
        ids = np.where(on, stone, ids).astype(np.int64)
        d = np.where(on, own, np.minimum(d, np.abs(away - r))).astype(np.float32)
    _, ids = np.unique(ids, return_inverse=True)
    img = B.laid(rng, ids.reshape(h, w), d, S, palette, joint, joint=0.75, edge=(1.1, 1.7), rough=0.5, cells=8)
    return calm(img, value, contrast), S


def _ak_lined(rng, W, H, *, base, stain, line, value=0.62, contrast=0.05, S=2):
    """Plaster painted with the joints of ashlar and a small flower on every other stone, as castles had it."""
    img, S = F.plaster(rng, W, H, base=base, stain=stain, value=value, S=S)
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    row = np.floor(y / 32)
    u, v = (x + 32 * (row % 2)) % 64 - 32, y % 32 - 16
    d = np.minimum(32 - np.abs(u), 16 - np.abs(v))
    dry = 0.55 * B.cloud(rng, w, h, 12, 1.0, 3)                                 # where the brush ran dry
    img = B.over(img, line, 0.62 * B.cut(0.95 - dry - d, 0.0) + 0.42 * B.cut(0.62 - dry - np.abs(d - 3.0), 0.0))
    r, a = np.hypot(u, v), np.arctan2(v, u)
    other = (np.floor((x + 32 * (row % 2)) / 64) + row) % 2 == 0
    flower = np.maximum(np.where(r > 1.6, 3.9 + 1.6 * np.cos(a * 5 + 0.5 * np.pi) - r, -1.0), 0.8 - r)
    return calm(B.over(img, line, 0.6 * B.cut(flower, 0.0) * other), value, contrast), S


def _ak_hoarding(rng, W, H, *, paints, stops, value=0.52, contrast=0.08, S=2):
    """The boards along the lists: painted in the colours of the day, worn, under a bare rail."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    k, u = np.floor(x / 16).astype(int), x % 16
    img = C.ramp(per_id(rng, k, 0.5, 0.8), stops)
    coat = np.stack([C.rgb(c) for c in paints])[k % len(paints)]
    rub = B.cloud(rng, w, h, 7, 0.4, 4) + 0.10 * y / H
    img = C.lerp(img, coat, (0.90 * B.cut(-rub, -float(np.quantile(rub, 0.86))))[..., None])
    img = B.grain(rng, img, S, False, spacing=3.0, amount=0.09, offset=per_id(rng, k, 0, 60))
    rail = np.maximum(B.cut(9.0 - y, 0.0), B.cut(y, H - 7.0))
    img = C.lerp(img, B.wood(rng, h, w, stops, S).transpose(1, 0, 2), rail[..., None])
    height = np.maximum(rail, 0.45 * B.cut(np.minimum(u, 16 - u), 0.6)).astype(np.float32)
    nail = np.hypot(u - 8, np.minimum(np.abs(y - 13), np.abs(y - H + 11))) < 0.9
    return calm(B.tone(B.carve(img, height, S, depth=2.6, light=0.5), -0.5 * nail), value, contrast), S


def _ak_painted_beams(rng, W, H, *, stops, between, gild, value=0.42, contrast=0.1, S=2):
    """The great hall's ceiling: heavy joists, and between them painted boards with gold flowers and lines."""
    img, S = P.beams(rng, W, H, stops=stops, between=between, pitch=64, wide=20, value=value, S=S)
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    u, v = (x + 32) % 64 - 32, y % 32 - 16                                      # from the middle of the boards
    r, a = np.hypot(u, v), np.arctan2(v, u)
    m = np.where(r > 2.0, B.cut(6.0 + 2.4 * np.cos(a * 6) - r, 0.0), B.cut(1.2 - r, 0.0))
    bud = np.abs(u) + np.abs(np.abs(v) - 16)
    m = np.maximum(m, np.maximum(B.cut(2.4 - bud, 0.0), B.cut(0.5 - np.abs(np.abs(u) - 17.5), 0.0)))
    return calm(ORN.gilded(rng, img, gild, m), value, contrast), S


def _ak_flowerbed(rng, W, H, *, stops, blades, blossoms, value=0.48, S=2):
    """A strip of garden: grass and blossoms."""
    img, S = F.ground(rng, W, H, stops=stops, blades=blades, cells=5, value=value, S=S)
    w, h = W * S, H * S
    f1, _, ids = N.worley(rng, h, w, 11, 11, jitter=0.8)
    size = np.where(per_id(rng, ids, 0, 1) < 0.42, per_id(rng, ids, 1.7, 2.9), -1.0)
    colour = np.stack([C.rgb(c) for c in blossoms])[per_id(rng, ids, 0, len(blossoms) - 1e-3).astype(int)]
    dist = f1 / S
    img = B.tone(img, -0.25 * B.cut(np.roll(size - dist, (round(0.9 * S), round(0.6 * S)), (0, 1)), 0.0))
    img = C.lerp(img, colour, B.cut(size - dist, 0.0)[..., None])
    return calm(B.over(img, (232, 190, 84), B.cut(0.34 * size - dist, 0.0)), value, 0.06), S


def _escutcheon(x, y):
    """A field > 0 inside a heater shield (pictures.shield draws the same one), in half widths from its middle."""
    curve = 1.42 - np.hypot(np.abs(x) + 0.42, np.maximum(y - 0.10, 0.0) * 0.98)
    return np.minimum(np.minimum(1.0 - np.abs(x), curve), y + 1.05 + 0.10 * np.cos(x * np.pi))


def _ak_shield(rng, W, H, S=2, **coat):
    """A shield cut out of its panel, so that it hangs on any wall."""
    img, S = X.shield(rng, W, H, wall=(60, 48, 40), S=S, **coat)
    w, h, yy, xx = sheet(W, H, S)
    return img, S, B.cut(_escutcheon((xx - w / 2) / (0.40 * w), (yy - 0.47 * h) / (0.40 * w)), 0.0)


def _ak_clock(rng, W, H, S=2, **colours):
    """The clock on the watch tower, cut round."""
    img, S = X.dial(rng, W, H, S=S, **colours)
    w, h, yy, xx = sheet(W, H, S)
    return img, S, B.cut(0.475 * w - np.hypot(xx - w / 2, yy - h / 2), 0.0)


def _gothic(W, H, S):
    """How far inside a pointed arch that fills the picture a sample lies, in units."""
    _, _, yy, xx = sheet(W, H, S)
    x, y, half, spring = np.abs(xx / S - W / 2), yy / S, W / 2 - 2.0, 0.42 * H
    return np.where(y > spring, half - x, 1.9 * half - np.hypot(x + 0.9 * half, np.minimum(y - spring, 0.0)))


def _ak_gothic(rng, W, H, S=2, **window):
    """A traceried window without the wall round its pointed arch."""
    img, S = X.tall_window(rng, W, H, S=S, **window)
    return img, S, B.cut(_gothic(W, H, S), 0.0)


def _ak_stained(rng, W, H, *, palette, stone, S=2):
    """Coloured glass in a pointed arch of stone."""
    img, S = F.stained_glass(rng, W, H, palette=palette, S=S)
    inside, foot = _gothic(W, H, S), H - sheet(W, H, S)[2] / S
    rim = B.cut(4.0 - np.minimum(inside, foot), 0.0)
    img = C.lerp(img, B.carve(B.stone(rng, W * S, H * S, stone), rim, S, depth=2.0, light=0.6), rim[..., None])
    return img, S, B.cut(inside, 0.0)


def _ak_tomb(rng, W, H, *, base, S=2):
    """A knight's tomb in the wall of the crypt: a shield over a sword in a pointed recess, a name below, all stone."""
    w, h, yy, xx = sheet(W, H, S)
    x, y = xx / S - W / 2, yy / S
    recess = np.minimum(_gothic(W, H, S) - 7.0, 0.74 * H - y)
    m = B.cut(recess, 0.0)
    shield = B.cut(_escutcheon(x / (0.24 * W), (y - 0.40 * H) / (0.24 * W)), 0.0)
    tower = ORN.mask(w, h, lambda dr, ox, oy: HANG.EMBLEMS["tower"](dr, w / 2, 0.39 * h, 0.12 * w), wrap=False)
    blade = B.cut(np.minimum(1.9 - np.abs(x), 0.70 * H - y - 1.6 * np.abs(x)), 0.0)
    guard = B.cut(np.minimum(1.5 - np.abs(y - 0.245 * H), 8.0 - np.abs(x)), 0.0)
    guard = np.maximum(guard, B.cut(2.6 - np.hypot(x, y - 0.17 * H), 0.0))
    sword = m * np.maximum(blade * B.cut(y, 0.17 * H), guard)
    img = B.tone(B.stone(rng, w, h, base), -0.34 * m * (1.0 - np.maximum(shield, sword)))
    border = np.abs(np.minimum(np.minimum(W / 2 - np.abs(x), y), H - y) - 4.0) < 0.8
    name = (np.abs((y - 0.79 * H) % 6.0 - 3.0) < 0.6) & (y > 0.79 * H) & (y < 0.92 * H) & (np.abs(x) < 0.30 * W) \
        & (B.cloud(rng, w, h, 9, 0.3, 2) > 0.42)
    height = np.where(m > 0.5, np.maximum(0.55 * sword, 0.7 * shield + 0.25 * tower), 1.0 - 0.4 * border - 0.4 * name)
    return B.carve(img, height.astype(np.float32), S, depth=4.0, light=0.6, occlusion=0.6), S


def _ak_arcade(rng, W, H, *, base, ground, pitch=32, value=0.6, contrast=0.08, S=2):
    """The foot of a chapel's wall: a row of blind round arches on small columns under a moulding."""
    w, h, yy, xx = sheet(W, H, S)
    y, u = yy / S, np.abs(xx / S % pitch - pitch / 2)
    r, spring, foot = pitch / 2 - 3.4, 12.0 + pitch / 2, H - 9.0
    hollow = np.minimum(np.where(y > spring, r - u, r - np.hypot(u, y - spring)), foot - y)
    m = B.cut(hollow, 0.0)
    capital = (np.abs(y - spring - 1.0) < 2.2) | (np.abs(y - foot + 1.8) < 1.8)
    img = B.tone(B.over(B.stone(rng, w, h, base), ground, 0.75 * m), -0.12 * m)
    height = np.where(y < 4, 1.0, np.where(y < 6.5, 0.45, np.where(y > H - 5, 1.0, 0.62)))
    height = np.where((hollow < 2.2) & (y > 8) & (y < foot), 0.85, height)
    height = np.where(capital & (u > r - 1.5), 1.0, height) * (1.0 - m)
    return calm(B.carve(img, height.astype(np.float32), S, depth=3.4, light=0.55, occlusion=0.5), value, contrast), S


def _ak_escutcheons(rng, W, H, *, base, ground, coats, rim, value=0.52, contrast=0.1, S=2):
    """A frieze of small painted shields between two mouldings; ``coats``: (field, second colour) from left to right."""
    w, h, yy, xx = sheet(W, H, S)
    x, y, pitch = xx / S, yy / S, W / len(coats)
    k, edge = np.floor(x / pitch).astype(int), np.minimum(y, H - y)
    u, v = (x % pitch - pitch / 2) / (0.36 * pitch), (y - 0.47 * H) / (0.36 * pitch)
    d = _escutcheon(u, v)
    part = np.where(k % 2 == 0, u, 0.24 - np.abs(v - 0.30 - np.abs(u) * 0.8))
    field, second = (np.stack([C.rgb(c[i]) for c in coats])[k] for i in (0, 1))
    img = B.stone(rng, w, h, base)
    img = B.over(img, ground, 0.85 * B.cut(edge, 8.0))
    img = C.lerp(img, C.lerp(field, second, B.cut(part, 0.0)[..., None]), B.cut(d, 0.0)[..., None])
    border = B.cut(d, 0.0) * B.cut(0.15 - d, 0.0)
    img = ORN.gilded(rng, img, rim, border)
    height = np.where(edge < 3, 1.0, np.where(edge < 6, 0.6, np.where(edge < 8, 0.9, 0.0)))
    height = np.maximum(height, 0.7 * B.cut(d, 0.0) + 0.25 * border).astype(np.float32)
    return calm(B.carve(img, height, S, depth=3.4, light=0.55, occlusion=0.5), value, contrast), S


def _ak_trophy(rng, W, H, *, field, second, rim, S=2):
    """A trophy of arms, cut out: two swords crossed behind a round shield."""
    w, h, yy, xx = sheet(W, H, S)
    k, cx, cy = w / 128.0, w / 2, 0.52 * h

    def lay(shapes):
        """Polygons in units along (a) and across (b) each sword, points down and outward."""
        def draw(dr, ox, oy):
            for sign in (-1, 1):
                for shape in shapes:
                    dr.polygon([(cx + sign * k * (0.68 * a - 0.73 * b), cy + k * (0.73 * a + 0.68 * b))
                                for a, b in shape], fill=255)
        return ORN.mask(w, h, draw, wrap=False)
    blade = lay([[(-30, -4), (50, -3.4), (60, 0), (50, 3.4), (-30, 4)]])
    groove = lay([[(-30, -0.7), (44, -0.6), (44, 0.6), (-30, 0.7)]])
    hilt = lay([[(-33, -13), (-28, -13), (-28, 13), (-33, 13)], [(-47, -2.2), (-33, -2.2), (-33, 2.2), (-47, 2.2)],
                [(-54, 0), (-50, -4), (-46, 0), (-50, 4)]])
    r = np.hypot(xx - cx, yy - cy) / k
    disc = B.cut(27.0 - r, 0.0)
    img = C.lerp(np.zeros((h, w, 3), np.float32), B.metal(rng, w, h, (150, 154, 166)), blade[..., None])
    img = ORN.gilded(rng, B.tone(img, -0.25 * groove), rim, hilt)
    turn = np.floor((np.arctan2(yy - cy, xx - cx) / np.pi + 1.0) * 4).astype(int) % 2 == 0
    face = np.where(turn[..., None], C.rgb(field), C.rgb(second)) * np.ones((h, w, 1), np.float32)
    img = C.lerp(img, B.daub(rng, face, 5, 0.06, 3), disc[..., None])
    gold = disc * np.maximum(B.cut(r, 22.5), B.cut(7.5 - r, 0.0))
    img = ORN.gilded(rng, img, rim, gold)
    height = np.maximum(np.maximum(0.35 * blade, 0.5 * hilt), 0.75 * disc + 0.25 * gold).astype(np.float32)
    out = np.maximum(np.maximum(blade, hilt), disc)
    img = C.lerp(np.broadcast_to(C.rgb((40, 34, 34)), img.shape), img, out[..., None])
    line = B.cut(B.blur(out, 0.7 * S), 0.12)                                    # the pen line round it
    return B.carve(img, height, S, depth=3.2, light=0.6, occlusion=0.6), S, line


# ---- The sets ----

# What the test keep (ashford_mvp) and other maps use too: these stay as they are.
COMMON = [
    T("ak_sandstone", 128, 128, "wall", F.ashlar, palette=AK_STONE, row=32, widths=[48, 64, 80], mortar=(150, 128, 98),
      value=0.62),
    T("ak_plaster", 128, 128, "wall", F.plaster, surface="plaster", base=(214, 196, 164), stain=(170, 140, 100),
      value=0.63),
    T("ak_timber", 64, 128, "trim", F.planks, surface="wood", stops=AK_WOOD, plank=32, vertical=True, nails=False,
      value=0.42),
    T("ak_flagstone", 128, 128, "floor", F.flagstones, palette=AK_STONE, cells=4, grout=(110, 92, 70), value=0.62),
    T("ak_yard", 128, 128, "floor", F.cobbles, palette=[(168, 150, 124), (150, 136, 116), (176, 160, 132)], cells=6,
      gap=(110, 96, 76), value=0.58),
    T("ak_planks", 128, 128, "floor", F.planks, surface="wood", stops=AK_WOOD, value=0.5),
    T("ak_rooftile", 128, 128, "prop", F.shingles, palette=[(168, 84, 54), (150, 74, 48), (180, 96, 62)], value=0.55),
    T("ak_bigstone", 256, 256, "wall", ORN.masonry, palette=AK_STONE, rows=[48, 32, 64, 48, 64], widths=[48, 72, 96],
      mortar=(146, 124, 94), value=0.62),
    T("ak_oldwall", 256, 256, "wall", ORN.flaked, surface="plaster", value=0.61,
      coat=partial(F.plaster, base=(214, 194, 160), stain=(176, 146, 104), value=0.66),
      under=partial(F.ashlar, palette=[(172, 112, 78), (158, 100, 70), (184, 126, 90)], row=16, widths=[32, 32, 24],
                    mortar=(156, 134, 104), value=0.58)),
    T("ak_panel", 128, 128, "wall", ORN.panel, surface="wood", motif="linenfold", timber=AK_WOOD, value=0.46),
    T("ak_base", 128, 64, "band", ORN.base_course, base=(176, 146, 106), value=0.54),
    T("ak_frieze", 128, 64, "band", ORN.frieze, base=(202, 172, 126), motif="quatrefoil", pitch=64,
      ground=(134, 60, 44), gild=(222, 184, 96), value=0.62),
    T("ak_column", 64, 128, "trim", ORN.fluted, base=(200, 172, 130), flutes=4, value=0.62),
    T("ak_coffer", 128, 128, "trim", ORN.coffers, surface="wood", timber=AK_WOOD, field=(120, 48, 40),
      boss=(206, 164, 78), value=0.42),
    T("ak_herring", 128, 128, "floor", ORN.herringbone, palette=[(170, 112, 78), (156, 98, 68), (182, 126, 90)],
      joint=(120, 98, 74), value=0.54, contrast=0.057),
    T("ak_door", 128, 128, "prop", F.door, surface="wood", stops=AK_WOOD),
    T("ak_medal", 256, 256, "prop", HANG.medallion, ground=(190, 160, 116), ring=(214, 188, 142), inlay=(150, 66, 48),
      accent=(98, 66, 44), emblem="tower"),
    T("ak_window", 64, 128, "accent", HANG.lit_window, surface="glass"),
    T("{ak_ivy", 128, 128, "grate", HANG.ivy, surface="grass", leaf=(112, 134, 62), dark=(52, 66, 34)),
    T("ak_cover_hi", 64, 128, "cover", ORN.cover_block, high=96, base=(188, 156, 112), edge=(222, 184, 96), value=0.56),
    T("ak_cover_lo", 64, 64, "cover", ORN.cover_block, high=40, base=(188, 156, 112), edge=(222, 184, 96), value=0.56),
]

WALLS = [
    # Stone, from the sunlit curtain wall down to the crypt
    T("ak_curtain", 256, 256, "wall", ORN.masonry, palette=[(190, 162, 122), (176, 152, 118), (198, 174, 134),
                                                            (168, 150, 122)],
      rows=[64, 48, 48, 32, 64], widths=[56, 80, 112], mortar=(140, 122, 96), moss=(148, 138, 94), streaks=0.24,
      value=0.59),
    T("ak_ashlar", 256, 256, "wall", ORN.masonry, palette=AK_PALE, rows=[64, 64, 64, 64], widths=[64, 96, 128],
      mortar=(168, 152, 126), streaks=0.08, value=0.64, contrast=0.05),
    T("ak_keepstone", 256, 256, "wall", ORN.masonry, palette=AK_GREY, rows=[48, 80, 48, 80], widths=[64, 96, 120],
      mortar=(118, 112, 110), value=0.58),
    T("ak_rustic", 128, 128, "wall", F.ashlar, palette=[(188, 158, 120), (176, 146, 110), (198, 170, 132)], row=64,
      widths=[64, 128], mortar=(120, 100, 76), joint=2.0, value=0.58),
    T("ak_rubble", 256, 256, "wall", P.rubble, palette=[(186, 158, 118), (170, 144, 112), (198, 176, 140),
                                                        (160, 142, 120)],
      mortar=(136, 118, 92), cells=8, value=0.56),
    T("ak_cellar", 256, 256, "wall", P.rubble, palette=AK_CRYPT, mortar=(100, 98, 100), cells=8, value=0.52),
    T("ak_crypt", 256, 256, "wall", ORN.masonry, palette=AK_CRYPT, rows=[64, 48, 64, 80], widths=[64, 96, 128],
      mortar=(96, 94, 98), streaks=0.14, value=0.55),
    # Brick
    T("ak_brick", 128, 128, "wall", P.bond, palette=AK_BRICK, mortar=(190, 170, 142), header=(144, 88, 72),
      value=0.55, contrast=0.055),
    T("ak_diaper", 256, 256, "wall", P.bond, palette=AK_BRICK, mortar=(186, 166, 138), header=(92, 64, 74),
      pattern="diaper", value=0.55, contrast=0.075),
    T("ak_nogging", 128, 128, "wall", ORN.herringbone, palette=[(188, 130, 94), (172, 116, 84), (200, 148, 110)],
      joint=(196, 178, 146), value=0.58, contrast=0.05),
    # Plaster and cloth
    T("ak_ochre", 256, 256, "wall", F.plaster, surface="plaster", base=(224, 184, 124), stain=(184, 134, 82),
      value=0.64),
    T("ak_lime", 256, 256, "wall", F.plaster, surface="plaster", base=(206, 206, 196), stain=(160, 158, 144),
      value=0.64, contrast=0.04),
    T("ak_lined", 128, 128, "wall", _ak_lined, surface="plaster", base=(222, 206, 174), stain=(184, 158, 118),
      line=(158, 78, 56)),
    T("ak_damask", 128, 128, "wall", P.damask, surface="carpet", base=(88, 110, 124), figure=(120, 142, 148),
      value=0.5, contrast=0.045),
    # Wood
    T("ak_batten", 128, 128, "wall", P.batten, surface="wood", stops=AK_ASH, value=0.52),
    T("ak_shopfront", 128, 128, "wall", P.batten, surface="wood", stops=AK_OAK, paint=(92, 124, 104), value=0.48),
    # The bays of the houses in the ward, one brace each, and the one round a window
    T("ak_bay_open", 96, 80, "trim", P.half_timber, surface="plaster", plaster=(222, 204, 170), stops=AK_WOOD,
      brace="none", value=0.62),
    T("ak_bay_cross", 96, 80, "trim", P.half_timber, surface="plaster", plaster=(222, 204, 170), stops=AK_WOOD,
      value=0.62),
    T("ak_bay_knee", 96, 80, "trim", P.half_timber, surface="plaster", plaster=(224, 184, 124), stops=AK_WOOD,
      brace="knee", value=0.62),
    T("ak_bay_herr", 96, 80, "trim", P.half_timber, surface="plaster", plaster=(212, 206, 190), stops=AK_WOOD,
      brace="herring", value=0.62),
]

BANDS = [
    # The feet of the walls
    T("ak_hoarding", 128, 64, "band", _ak_hoarding, surface="wood", paints=[(112, 132, 88), (218, 198, 154)],
      stops=AK_OAK),
    T("ak_dado", 128, 64, "band", F.panelling, surface="wood", stops=AK_OAK, frame=7, value=0.48),
    T("ak_dadoblue", 128, 64, "band", P.batten, surface="wood", stops=AK_OAK, paint=(86, 112, 134), board=16,
      value=0.46),
    T("ak_arcade", 128, 64, "band", _ak_arcade, base=(208, 192, 162), ground=(176, 152, 120)),
    T("ak_hallbase", 128, 64, "band", ORN.base_course, base=(196, 186, 170), inlay=AK_BLUE, dirt=0.14, value=0.56),
    T("ak_cryptbase", 128, 64, "band", ORN.base_course, base=(142, 138, 134), value=0.48),
    T("ak_glazed", 128, 64, "band", P.wall_tiles, colours=[(94, 134, 116), (120, 156, 130)], joint=(62, 84, 76),
      pattern="check", value=0.52),
    # Friezes
    T("ak_vinefrieze", 128, 64, "band", ORN.frieze, base=AK_CREAM, motif="waves", ground=(60, 88, 128), gild=AK_GOLD,
      value=0.6),
    T("ak_hallfrieze", 128, 64, "band", ORN.frieze, base=(210, 196, 170), motif="quatrefoil", pitch=64,
      ground=(132, 118, 108), gild=AK_GOLD, value=0.6),
    T("ak_knotfrieze", 128, 64, "band", ORN.frieze, surface="wood", base=(140, 108, 74), motif="knot", pitch=64,
      ground=(58, 78, 92), gild=(214, 178, 104), value=0.54),
    T("ak_coats", 128, 64, "band", _ak_escutcheons, base=(196, 172, 134), ground=(92, 68, 50), rim=AK_GOLD,
      coats=[((62, 92, 140), (216, 200, 160)), ((150, 58, 48), (222, 184, 104)), ((84, 116, 78), (216, 200, 160)),
             ((206, 168, 88), (72, 66, 84))]),
    # Mouldings under the battlements and the ceilings
    T("ak_bead", 128, 32, "band", P.strip, base=(196, 166, 122), motif="bead", value=0.6),
    T("ak_zigzag", 128, 32, "band", P.strip, base=(190, 158, 114), motif="chevron", value=0.6),
    T("ak_leaf", 128, 32, "band", P.strip, base=(206, 186, 150), motif="leaf", value=0.6),
    T("ak_egg", 128, 32, "band", P.strip, base=(206, 196, 176), motif="egg", gild=AK_GOLD, value=0.6),
    # Pilasters and piers
    T("ak_cryptshaft", 64, 128, "trim", ORN.fluted, base=(152, 148, 144), flutes=2, value=0.54),
    T("ak_quoin", 64, 128, "trim", F.ashlar, palette=[(204, 178, 136), (194, 166, 124), (212, 188, 148)], row=32,
      widths=[32, 64], mortar=(140, 120, 92), value=0.64),
    T("ak_hallshaft", 64, 128, "trim", ORN.fluted, base=(208, 198, 180), flutes=4, gild=AK_GOLD, value=0.62),
    T("ak_oakpost", 64, 128, "trim", F.panelling, surface="wood", stops=AK_OAK, frame=6, value=0.5),
]

FLOORS = [
    # Outside
    T("ak_setts", 256, 256, "floor", _ak_fans, palette=[(168, 156, 140), (154, 144, 134), (182, 166, 142),
                                                        (144, 138, 134)],
      joint=(118, 108, 96), value=0.56, contrast=0.052),
    T("ak_sand", 256, 256, "floor", F.ground, surface="dirt", extra=GRAIN, cells=5, pebbles=(192, 172, 138),
      stops=[(0.0, (150, 118, 80)), (0.5, (178, 146, 102)), (1.0, (200, 170, 124))], value=0.56),
    T("ak_court", 256, 256, "floor", ORN.masonry, palette=[(210, 184, 142), (198, 170, 130), (216, 194, 156),
                                                           (190, 164, 128)],
      rows=[64, 48, 80, 64], widths=[64, 88, 112], mortar=(132, 112, 84), streaks=0.0, value=0.62, contrast=0.06),
    T("ak_mossflag", 256, 256, "floor", F.flagstones, palette=[(172, 158, 134), (160, 148, 128), (182, 168, 142)],
      cells=6, grout=(108, 104, 76), moss=((126, 134, 84), 0.32), value=0.56),
    T("ak_walk", 256, 256, "floor", ORN.masonry, palette=[(200, 172, 130), (188, 160, 120), (208, 184, 144)],
      rows=[32] * 8, widths=[48, 64, 96], mortar=(136, 116, 88), streaks=0.0, value=0.6, contrast=0.055),
    T("ak_gatefloor", 256, 256, "floor", P.rubble, palette=[(172, 148, 116), (156, 138, 114), (184, 162, 130)],
      mortar=(120, 104, 82), cells=9, flatness=1.0, value=0.54),
    T("ak_flowerbed", 128, 128, "floor", _ak_flowerbed, surface="grass", blades=(162, 178, 98),
      stops=[(0.0, (74, 94, 48)), (0.5, (104, 126, 62)), (1.0, (138, 154, 80))],
      blossoms=[(238, 226, 204), (214, 130, 118), (226, 184, 92)]),
    # Tiles and brick
    T("ak_chapeltile", 256, 256, "floor", ORN.tiles, a=(166, 112, 84), b=(204, 172, 128), tile=32, motif="quarter",
      grout=(118, 90, 72), worn=0.5, value=0.56, contrast=0.05),
    T("ak_cloistile", 128, 128, "floor", ORN.tiles, a=(190, 160, 118), b=(146, 84, 62), tile=32, motif="diamond",
      grout=(120, 98, 76), worn=0.45, value=0.56, contrast=0.055),
    T("ak_pamment", 128, 128, "floor", ORN.tiles, a=(186, 138, 104), b=(186, 138, 104), tile=32, motif="plain",
      grout=(128, 104, 82), value=0.56, contrast=0.055),
    T("ak_kitchfloor", 128, 128, "floor", F.checker, a=(196, 180, 152), b=(140, 132, 126), tile=32,
      grout=(104, 92, 80), value=0.58, contrast=0.075),
    T("ak_brickfloor", 128, 128, "floor", P.bond, palette=[(178, 124, 94), (166, 112, 86), (188, 138, 106)],
      mortar=(136, 112, 90), pattern="basket", value=0.54, contrast=0.055),
    # The halls
    T("ak_marble", 256, 256, "floor", F.checker, a=(212, 200, 178), b=(146, 138, 136), tile=64,
      grout=(104, 98, 96), value=0.62, contrast=0.075),
    T("ak_mosaic", 128, 128, "floor", P.mosaic, colours=[(204, 188, 158), (110, 94, 92), (158, 94, 74), (98, 116, 142)],
      joint=(140, 126, 110), value=0.57, contrast=0.06),
    T("ak_inlay", 128, 128, "floor", P.parquet, surface="wood", stops=AK_OAK, inlay=(206, 172, 116), value=0.52),
    T("ak_hexfloor", 256, 256, "floor", ORN.hexes, palette=[(158, 156, 154), (140, 142, 148), (168, 160, 150)],
      across=6, joint=(104, 102, 102), stud=(120, 98, 76), value=0.54),
    T("ak_oldboards", 256, 256, "floor", F.planks, surface="wood", stops=AK_ASH, plank=32, value=0.52),
    # Under the ground
    T("ak_cryptfloor", 256, 256, "floor", ORN.tiles, a=(142, 140, 142), b=(174, 162, 140), motif="cross",
      grout=(98, 96, 98), worn=0.55, value=0.54),
    T("ak_cellarfloor", 256, 256, "floor", F.cobbles, palette=AK_CRYPT, cells=11, gap=(94, 92, 94), value=0.5),
]

CEILINGS = [
    T("ak_web", 128, 128, "trim", F.ashlar, palette=AK_PALE, row=16, widths=[32, 48, 40], mortar=(166, 146, 116),
      value=0.6, contrast=0.05),
    T("ak_cryptweb", 128, 128, "trim", F.ashlar, palette=AK_CRYPT, row=16, widths=[32, 48, 40], mortar=(102, 100, 104),
      value=0.5, contrast=0.05),
    T("ak_vault", 160, 160, "trim", P.vault, web=(204, 184, 148), rib=(184, 152, 110), boss=AK_GOLD, value=0.58),
    T("ak_joists", 128, 128, "trim", P.beams, surface="wood", stops=AK_WOOD, between=(214, 194, 156), value=0.5),
    T("ak_ceilboard", 128, 128, "trim", F.planks, surface="wood", stops=AK_OAK, plank=16, nails=False, value=0.46),
    T("ak_goldbeam", 128, 128, "trim", _ak_painted_beams, surface="wood", stops=AK_WOOD, between=(62, 76, 108),
      gild=(206, 174, 104)),
    T("ak_bluecoffer", 128, 128, "trim", ORN.coffers, surface="wood", timber=AK_OAK, field=(70, 100, 122),
      boss=AK_GOLD, value=0.48),
]

ROOFS = [
    T("ak_slate", 128, 128, "prop", F.shingles, palette=[(98, 112, 134), (88, 100, 124), (112, 124, 142)], value=0.5),
    T("ak_oldtile", 128, 128, "prop", F.shingles, palette=[(176, 118, 76), (156, 98, 66), (190, 140, 92),
                                                           (142, 96, 74)], value=0.54),
    T("ak_thatch", 128, 128, "prop", P.thatch, surface="grass",
      stops=[(0.0, (124, 94, 54)), (0.5, (186, 150, 90)), (1.0, (224, 194, 130))], value=0.6),
    T("ak_copper", 128, 128, "prop", P.wall_tiles, surface="metal", colours=[(104, 158, 142), (122, 172, 152)],
      joint=(60, 96, 92), pattern="scale", value=0.58),
]

PICTURES = [
    # Shields: the castle's, the teams', and the four knights' who ride in the lists
    T("{ak_arms", 96, 128, "grate", _ak_shield, surface="wood", field=(54, 78, 128), second=(210, 176, 98),
      charge=(236, 214, 158), emblem="tower", division="chevron"),
    T("{ak_armscov", 96, 128, "grate", _ak_shield, surface="wood", field=(158, 34, 38), second=(76, 28, 34),
      charge=(236, 188, 92), emblem="flame", division="pale"),
    T("{ak_armswar", 96, 128, "grate", _ak_shield, surface="wood", field=(116, 170, 216), second=(232, 236, 236),
      charge=(206, 160, 70), emblem="lantern", division="pale"),
    T("{ak_knight1", 96, 128, "grate", _ak_shield, surface="wood", field=(88, 122, 84), second=(222, 206, 162),
      charge=(60, 48, 40), emblem="tree", division="quarter"),
    T("{ak_knight2", 96, 128, "grate", _ak_shield, surface="wood", field=(64, 66, 116), second=(116, 118, 168),
      charge=(236, 212, 142), emblem="star", division="bend"),
    T("{ak_knight3", 96, 128, "grate", _ak_shield, surface="wood", field=(206, 148, 70), second=(92, 64, 54),
      charge=(56, 44, 42), emblem="anvil", division="chevron"),
    T("{ak_knight4", 96, 128, "grate", _ak_shield, surface="wood", field=(206, 212, 208), second=(74, 116, 134),
      charge=(60, 78, 96), emblem="ship", division="bend"),
    T("{ak_trophy", 128, 128, "grate", _ak_trophy, surface="metal", field=(78, 112, 148), second=(216, 204, 172),
      rim=(206, 164, 86)),
    # Windows and doors
    T("ak_rose", 128, 128, "accent", X.rose_window, surface="glass", stone=(188, 164, 124),
      palette=[(78, 118, 178), (178, 66, 62), (224, 176, 84), (74, 136, 104), (126, 92, 160)]),
    T("{ak_saints", 96, 192, "grate", _ak_gothic, surface="glass", extra=("flags fullbright alphatest",),
      glass=(246, 206, 124), deep=(150, 70, 92), stone=(126, 108, 86), lights=3),
    T("{ak_lancet", 64, 128, "grate", _ak_gothic, surface="glass", extra=("flags fullbright alphatest",),
      glass=(168, 204, 226), deep=(66, 96, 156), stone=(126, 118, 108)),
    T("{ak_stained", 64, 128, "grate", _ak_stained, surface="glass", extra=("flags fullbright alphatest",),
      stone=(150, 130, 100), palette=[(74, 112, 172), (170, 62, 58), (216, 168, 80), (70, 128, 98), (118, 84, 150)]),
    T("ak_casement", 64, 64, "accent", HANG.lit_window, surface="glass", lead=(66, 44, 30), arched=False),
    T("ak_gate", 128, 128, "prop", X.portcullis, surface="metal", iron=(84, 78, 86)),
    T("ak_housedoor", 96, 160, "prop", X.panel_door, surface="wood", stops=AK_WOOD, leaves=1),
    # Hangings, paintings and rugs
    T("ak_tapestry", 128, 256, "prop", HANG.tapestry, surface="carpet", field=(120, 38, 42), border=(44, 58, 92),
      figure=(226, 190, 112), second=(86, 116, 70), emblem="tower"),
    T("ak_halltap", 128, 256, "prop", HANG.tapestry, surface="carpet", field=(54, 76, 112), border=(118, 50, 46),
      figure=(230, 198, 124), second=(108, 130, 128), emblem="tower"),
    T("ak_landscape", 256, 128, "prop", X.landscape, surface="wood", view="golden"),
    T("ak_chart", 192, 128, "prop", X.chart, surface="wood"),
    T("ak_rug", 128, 256, "prop", X.rug, surface="carpet", field=(74, 100, 130), border=(120, 52, 48),
      figure=(222, 194, 138), second=(46, 60, 88)),
    T("ak_runner", 128, 256, "prop", X.rug, surface="carpet", field=(126, 58, 50), border=(66, 70, 94),
      figure=(200, 168, 118), second=(98, 108, 96)),
    T("ak_shelf", 128, 128, "prop", X.shelf, surface="wood", stops=AK_OAK),
    T("{ak_clock", 128, 128, "grate", _ak_clock, face=(226, 212, 180), ink=(70, 50, 46), hand=(150, 58, 46)),
    T("ak_tomb", 64, 128, "prop", _ak_tomb, base=(156, 152, 146)),
    T("ak_coolmedal", 256, 256, "prop", HANG.medallion, ground=(170, 170, 176), ring=(206, 202, 194),
      inlay=(62, 82, 132), accent=(212, 174, 96), emblem="tower", rays=24),
]

TEXTURES = [*COMMON, *WALLS, *BANDS, *FLOORS, *CEILINGS, *ROOFS, *PICTURES]
