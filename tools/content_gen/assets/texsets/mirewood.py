"""Mirewood Abbey: a ruined monastery in a marsh. Sage, lichen, bone and wet slate, with faded rose and old gold where
the monks once painted. See texsets/__init__.py."""

from functools import partial

import numpy as np
from PIL import Image, ImageDraw

from .. import brushwork as B, common as C, hangings as HANG, ornament as ORN, patterns as PAT, pictures as PIC, \
    surfaces as F
from ..paint import calm, sheet, texture as T

# Stone by the building it is in: sage outside, bone inside, wet slate along the marsh.
MW_STONE = [(116, 124, 108), (104, 112, 98), (124, 128, 114), (98, 106, 96)]
MW_BONE = [(190, 182, 158), (178, 171, 149), (198, 190, 168), (170, 164, 144)]
MW_SLATE = [(122, 124, 118), (110, 114, 110), (132, 133, 124), (104, 109, 107)]
MW_FIELD = [(134, 134, 116), (118, 122, 106), (148, 144, 124), (108, 116, 108)]
MW_ROSE = [(166, 138, 120), (154, 126, 112), (176, 150, 130)]
MOSS = (92, 110, 62)
GOLD = (204, 172, 100)
MW_WOOD = [(0.0, (66, 58, 44)), (0.45, (98, 86, 64)), (0.8, (122, 108, 80)), (1.0, (138, 122, 92))]
MW_OAK = [(0.0, (72, 60, 46)), (0.45, (108, 91, 68)), (0.8, (134, 116, 88)), (1.0, (150, 132, 102))]
MW_SILVER = [(0.0, (84, 84, 78)), (0.5, (118, 118, 108)), (1.0, (148, 146, 132))]     # wood in the rain
GLASS = [(116, 156, 192), (200, 120, 112), (232, 202, 124), (126, 172, 134), (158, 134, 180)]


def _worn(img, base):
    """A relief trodden nearly flat."""
    return img * 0.45 + 0.55 * C.rgb(base)


def _mw_slab(rng, W, H, S=2):
    """A grave slab in the floor: the robed figure worn flat."""
    img, S = HANG.relief(rng, W, H, base=(142, 146, 130), figure="robed", moss=(86, 106, 60), S=S)
    return _worn(img, (118, 122, 106)), S


def _mw_cross(rng, W, H, S=2):
    """A grave slab in the floor: a wheel cross on a stepped foot, a line of worn letters round the edge."""
    w, h, _, _ = sheet(W, H, S)
    letters = rng.random(22) < 0.8

    def draw(dr, ox, oy):
        u, x, y = w / 64.0, w / 2, h * 0.30
        dr.ellipse([x - 15 * u, y - 15 * u, x + 15 * u, y + 15 * u], outline=255, width=round(3.5 * u))
        dr.rectangle([x - 3 * u, y - 21 * u, x + 3 * u, h * 0.80], fill=255)
        dr.rectangle([x - 21 * u, y - 3 * u, x + 21 * u, y + 3 * u], fill=255)
        for i in range(3):
            dr.rectangle([x - (9 + 5 * i) * u, h * 0.80 + 4 * i * u, x + (9 + 5 * i) * u, h * 0.80 + (4 * i + 3) * u],
                         fill=255)
        dr.rectangle([4 * u, 4 * u, w - 4 * u, h - 4 * u], outline=255, width=round(1.2 * u))
        for i in range(22):
            for at in (7.4 * u, w - 7.4 * u):
                if letters[i]:
                    dr.rectangle([at - 1.2 * u, (10 + 5 * i) * u, at + 1.2 * u, (12 + 5 * i + i % 3) * u], fill=255)
    m = ORN.mask(w, h, draw, wrap=False)
    img = B.carve(B.stone(rng, w, h, (152, 154, 138)), 0.8 * m, S, depth=3.0, light=0.7)
    img = B.growth(rng, B.crack(rng, img, S, 3), S, (86, 106, 60), np.full((h, w), 0.4, np.float32), 0.25)
    return _worn(img, (126, 128, 112)) * 1.06, S


def _mw_maze(rng, W, H, S=2):
    """The labyrinth in the floor of the narthex: the old one of seven rounds, laid square. One path, no branches."""
    w, h, yy, xx = sheet(W, H, S)
    u, v = xx / S, yy / S
    s = W / 21.0                                        # from round to round
    d = [None] + [(9 - k) * s for k in range(1, 8)]     # how far round k (1 = the outermost) lies from the middle
    left = {1: 1.5, 2: 1.5, 3: 0.5, 4: 0.5, 5: 1.5, 6: 1.5, 7: 0.5}      # where it ends beside the way in, in s
    right = {1: 0.5, 2: 1.5, 3: 1.5, 4: 0.5, 5: 0.5, 6: 1.5, 7: 1.5}
    turns = [(-0.5, 9.7 * s, d[3]), (1.5, d[3], d[2]), (-1.5, d[2], d[1]), (0.5, d[1], d[4]), (-0.5, d[4], d[7]),
             (1.5, d[7], d[6]), (-1.5, d[6], d[5]), (0.5, d[5], 0.0)]

    def path(dr, ox, oy):
        def line(points):
            wide = 0.62 * s * S
            pts = [((W / 2 + x) * S, (H / 2 + y) * S) for x, y in points]
            for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
                dr.rectangle([min(x0, x1) - wide / 2, min(y0, y1) - wide / 2, max(x0, x1) + wide / 2,
                              max(y0, y1) + wide / 2], fill=255)
        for k in range(1, 8):
            line([(-left[k] * s, d[k]), (-d[k], d[k]), (-d[k], -d[k]), (d[k], -d[k]), (d[k], d[k]),
                  (right[k] * s, d[k])])
        for x, y0, y1 in turns:
            line([(x * s, y0), (x * s, y1)])
        dr.ellipse([(W / 2 - 1.1 * s) * S, (H / 2 - 1.1 * s) * S, (W / 2 + 1.1 * s) * S, (H / 2 + 1.1 * s) * S],
                   fill=255)
    m = ORN.mask(w, h, path, wrap=False)
    dark, light = (B.stone(rng, w, h, c, 0.3) for c in ((104, 92, 82), (190, 178, 148)))
    img = C.lerp(dark, light, m[..., None])
    edge = np.minimum(np.minimum(u, W - u), np.minimum(v, H - v))
    img = B.over(img, (150, 106, 90), B.cut(edge, 2.5) * B.cut(6.5 - edge, 0.0) * (1 - m))
    joint = np.minimum(np.abs((u / s) % 2 - 1), np.abs((v / s) % 2 - 1)) * s
    img = B.tone(B.daub(rng, img, 5, 0.06, 4), -0.22 * B.cut(0.45 - joint, 0.0))
    return B.carve(B.crack(rng, img, S, 8), 0.4 * m, S, depth=1.4, light=0.4), S


def _mw_tide(rng, W, H, S=2):
    """The foot of a wall that stands in the water: weed up to the tide mark, a pale line of lime over it."""
    img, S = ORN.base_course(rng, W, H, base=(116, 126, 122), dirt=0.2, value=0.44, S=S)
    w, h, yy, _ = sheet(W, H, S)
    mark = yy / h - 0.52 + 0.30 * (B.cloud(rng, w, h, 5, 1.0, 4) - 0.5)
    img = B.tone(img, 0.20 * B.cut(0.035 - np.abs(mark + 0.05), 0.0))
    weed = B.tone(np.broadcast_to(C.rgb((66, 92, 66)), img.shape).astype(np.float32),
                  0.16 * B.steps(B.cloud(rng, w, h, 14, 0.4, 3), 4))
    return calm(C.lerp(img, weed, (0.8 * B.cut(mark, 0.0))[..., None]), 0.42, 0.075), S


def _mw_herbs(rng, W, H, S=2):
    """A bed of the physic garden: low green herbs in flower."""
    img, S = F.ground(rng, W, H, stops=[(0.0, (62, 82, 52)), (0.5, (92, 114, 68)), (1.0, (124, 142, 90))], cells=7,
                      blades=(144, 162, 104), S=S)
    im = Image.new("L", (W * S, H * S), 0)
    dr = ImageDraw.Draw(im)
    for _ in range(W * H // 300):
        x, y, r = rng.random() * W * S, rng.random() * H * S, rng.uniform(1.1, 1.9) * S
        tint = int(rng.integers(1, 4)) * 80
        for ox in (-W * S, 0, W * S):
            for oy in (-H * S, 0, H * S):
                for a in np.arange(5) * 2 * np.pi / 5:
                    cx, cy = x + ox + r * np.cos(a), y + oy + r * np.sin(a)
                    dr.ellipse([cx - 0.62 * r, cy - 0.62 * r, cx + 0.62 * r, cy + 0.62 * r], fill=tint)
    m = np.asarray(im)
    for tint, colour in ((80, (212, 200, 168)), (160, (196, 136, 128)), (240, (156, 146, 184))):
        img = B.over(img, colour, 0.9 * (m == tint))
    return calm(img, 0.46, 0.08), S


def _mw_sundial(rng, W, H, S=2):
    """A sundial painted on the wall: hour lines from the foot of the gnomon, a rose border, the shadow at ten."""
    w, h, yy, xx = sheet(W, H, S)
    img = B.daub(rng, np.broadcast_to(C.rgb((182, 174, 148)), (h, w, 3)).astype(np.float32), 5, 0.05, 4)
    cx, cy, r = w / 2, h * 0.27, 0.62 * h
    a, away = np.arctan2(xx - cx, yy - cy), np.hypot(xx - cx, yy - cy) / r
    hour = np.abs((a / (np.pi / 13) + 0.5) % 1.0 - 0.5) * away * r * np.pi / 13 / S
    down = np.abs(a) < np.pi / 2
    img = B.over(img, (110, 88, 82), 0.85 * B.cut(0.75 - hour, 0.0) * (away > 0.36) * (away < 0.86) * down)
    for k in (0.36, 0.86, 1.0):
        img = B.over(img, (110, 88, 82), 0.85 * B.cut(0.008 - np.abs(away - k), 0.0) * down)
    img = B.over(img, (182, 124, 112), 0.8 * B.cut(0.05 - np.abs(away - 0.93), 0.0) * down * (hour > 1.6))
    sun = np.hypot(xx - cx, yy - cy) / S
    ray = 12.0 + 4.0 * np.abs((a * 6 / np.pi) % 1.0 - 0.5)
    img = ORN.gilded(rng, img, GOLD, B.cut(ray - sun, 0.0))
    img = B.tone(img, -0.42 * B.cut(1.8 - np.abs((xx - cx) + 0.42 * (yy - cy)) / S, 0.0) * (yy > cy) * (away < 0.72))
    rod = B.cut(1.7 - np.abs(xx - cx) / S, 0.0) * (yy > cy) * (away < 0.66)
    img = B.over(img, (70, 66, 70), rod)
    e = np.minimum(np.minimum(xx, w - xx), np.minimum(yy, h - yy)) / S
    img = B.over(img, (150, 154, 138), B.cut(5.0 - e, 0.0))
    return B.carve(B.crack(rng, img, S, 3), np.maximum(rod, B.cut(5.0 - e, 0.0)), S, depth=3.0, light=0.6), S


def _mw_fresco(rng, W, H, S=2):
    """The painted wall of the chapter house: the tree of life between the sun and the moon, faded, the plaster gone in
    places."""
    w, h, yy, xx = sheet(W, H, S)
    x, y, cx = xx / S, yy / S, W / 2
    wall = B.daub(rng, np.broadcast_to(C.rgb((206, 196, 168)), (h, w, 3)).astype(np.float32), 5, 0.05, 3)
    img = B.daub(rng, np.broadcast_to(C.rgb((138, 156, 158)), wall.shape).astype(np.float32), 4, 0.06, 4)
    for colour, top, waves in (((134, 148, 116), 0.70, 2), ((108, 126, 88), 0.82, 3)):
        img = B.over(img, colour, B.cut(y - H * (top + 0.04 * np.sin(2 * np.pi * waves * x / W + 9 * top)), 0.0))
    scrolls = [(s * dx, dy, r, s) for s in (-1, 1) for dx, dy, r in ((21, 30, 13), (50, 42, 14), (31, 68, 12),
                                                                     (66, 74, 10))]

    def tree(dr, ox, oy):
        dr.polygon([((cx + a) * S, b * S) for a, b in ((-11, 112), (-5, 92), (-3.4, 20), (3.4, 20), (5, 92), (11, 112),
                                                       (3, 107), (-3, 107))], fill=255)
        for dx, dy, r, s in scrolls:
            t = np.linspace(0, 1, 16)[:, None]
            a, b, c = np.array([0, dy + r + 13]), np.array([dx * 0.45, dy + r]), np.array([dx, dy + r])
            turn = np.linspace(0, 2.5 * np.pi, 46)[:, None]
            curl = np.hstack([dx + s * np.sin(turn) * r * (1 - turn / 11), dy + np.cos(turn) * r * (1 - turn / 11)])
            pts = np.vstack([(1 - t) ** 2 * a + 2 * t * (1 - t) * b + t * t * c, curl])
            for i, (p, q) in enumerate(zip(pts, pts[1:])):
                dr.line([((cx + p[0]) * S, p[1] * S), ((cx + q[0]) * S, q[1] * S)], fill=255,
                        width=round((3.6 - 2.2 * i / len(pts)) * S))

    def leaves(dr, ox, oy):
        for dx, dy, r, s in scrolls:
            for k in range(7):
                a = 0.5 + 0.62 * k
                px, py = cx + dx + s * np.sin(a) * (r + 3.4), dy + np.cos(a) * (r + 3.4)
                along = np.array([s * np.sin(a + 0.7), np.cos(a + 0.7)])
                side = np.array([along[1], -along[0]])
                dr.polygon([tuple((np.array([px, py]) + along * u * 5.6 + side * v * 2.3) * S)
                            for u, v in ((-1, 0), (-0.2, 1), (1, 0), (-0.2, -1))], fill=255)

    def fruit(dr, ox, oy):
        for dx, dy, r, _ in [*scrolls, (0, 17, 13, 1)]:
            dr.ellipse([(cx + dx - 0.36 * r) * S, (dy - 0.36 * r) * S, (cx + dx + 0.36 * r) * S, (dy + 0.36 * r) * S],
                       fill=255)
    for draw, colour in ((tree, (112, 88, 70)), (leaves, (98, 120, 80)), (fruit, (172, 100, 90))):
        m = ORN.mask(w, h, draw, wrap=False)
        img = B.tone(B.over(img, colour, m), -0.25 * B.cut(B.blur(m, 0.5 * S), 0.2) * (1 - m))
    sun, a = np.hypot(x - 21, y - 24), np.arctan2(y - 24, x - 21)
    img = B.over(img, GOLD, B.cut(9.0 + 5.0 * np.abs((a * 6 / np.pi) % 1.0 - 0.5) - sun, 0.0))
    moon = np.minimum(10.0 - np.hypot(x - W + 21, y - 24), np.hypot(x - W + 26, y - 21) - 9.0)
    img = B.over(img, (226, 218, 186), B.cut(moon, 0.0))
    e = np.minimum(np.minimum(x, W - x), np.minimum(y, H - y))
    img = B.over(B.over(img, (160, 104, 92), B.cut(8.0 - e, 0.0)), GOLD, B.cut(1.0 - np.abs(e - 6.4), 0.0))
    img = C.lerp(img, wall, (0.22 + 0.10 * B.steps(B.cloud(rng, w, h, 5, 1.0, 4), 3))[..., None])
    f = B.cloud(rng, w, h, 3, 1.0, 6)
    gone = B.cut(f, float(np.quantile(f, 0.86)))
    return B.crack(rng, B.carve(C.lerp(img, wall, gone[..., None]), 1.0 - gone, S, depth=2.0, light=0.4), S, 7), S


def _mw_harvest(rng, W, H, S=2):
    """The abbey's fields at harvest: stubble in furrows, sheaves in rows, woods and hills behind."""
    img, S = PIC.landscape(rng, W, H, view="golden", subject="trees", frame=(176, 142, 82), S=S)
    _, _, yy, xx = sheet(W, H, S)
    x, y = xx / S, yy / S
    top = H * (0.62 + 0.035 * np.sin(2 * np.pi * x / W + 1.0))
    e = np.minimum(np.minimum(x, W - x), np.minimum(y, H - y))
    field = B.cut(y - top, 0.0) * B.cut(e, 7.0)
    near = np.clip((y - top) / (H * 0.36), 0.02, 1.0)
    furrow = np.abs(((x - W * 0.45) / (0.25 + near) / 9.0) % 1.0 - 0.5)
    straw = B.daub(rng, np.broadcast_to(C.rgb((206, 170, 98)), img.shape).astype(np.float32), 5, 0.06, 4)
    img = C.lerp(img, B.tone(straw, -0.20 * B.cut(0.10 - furrow, 0.0)), field[..., None])
    for at, count, tall in ((0.70, 9, 7.0), (0.80, 7, 11.0), (0.90, 5, 16.0)):
        for i in range(count):
            u = (x - W * (0.06 + 0.88 * (i + rng.uniform(0.3, 0.7)) / count)) / tall
            v = (H * at - y) / tall
            body = np.minimum(np.minimum(v, 1.0 - v), 0.13 + 0.42 * np.abs(v - 0.45) - np.abs(u))
            sheaf = B.tone(np.broadcast_to(C.rgb((224, 188, 110)), img.shape),
                           -0.30 * B.cut(u, 0.07) - 0.35 * B.cut(0.05 - np.abs(v - 0.45), 0.0))
            shade = B.cut(0.09 - np.abs(v), 0.0) * B.cut(0.5 - np.abs(u - 0.25), 0.0)
            img = B.tone(img, -0.30 * shade * B.cut(e, 7.0))
            img = C.lerp(img, sheaf, (B.cut(body, 0.0) * B.cut(e, 7.0))[..., None])
    return img, S


YARDS = [
    # ---- Outside: sage stone, fieldstone, limewash that falls off, slate where the marsh begins ----
    T("mw_stone", 128, 128, "wall", F.ashlar, palette=MW_STONE, row=32, widths=[40, 56, 72], mortar=(78, 82, 70),
      moss=(MOSS, 0.3), value=0.52),
    T("mw_bigstone", 256, 256, "wall", ORN.masonry, palette=MW_STONE, rows=[64, 32, 48, 64, 48], widths=[40, 64, 88],
      mortar=(76, 80, 68), moss=(98, 112, 74), streaks=0.26, value=0.52),
    T("mw_field", 256, 256, "wall", PAT.rubble, palette=MW_FIELD, mortar=(92, 92, 78), cells=8, moss=MOSS, value=0.5),
    T("mw_ruin", 256, 256, "wall", ORN.flaked, surface="plaster", value=0.56, cover=0.62,
      coat=partial(F.plaster, base=(182, 180, 158), stain=(128, 134, 104), value=0.60),
      under=partial(F.ashlar, palette=MW_STONE, row=32, widths=[40, 56, 72], mortar=(78, 82, 70), moss=(MOSS, 0.4),
                    value=0.48)),
    T("mw_roselime", 256, 256, "wall", ORN.flaked, surface="plaster", value=0.56, cover=0.68,
      coat=partial(F.plaster, base=(190, 170, 150), stain=(164, 138, 118), value=0.60),
      under=partial(PAT.rubble, palette=MW_FIELD, mortar=(92, 92, 78), cells=9, value=0.5)),
    T("mw_slatewall", 256, 256, "wall", ORN.masonry, palette=MW_SLATE, rows=[48, 32, 64, 32, 48, 32],
      widths=[48, 72, 104], mortar=(74, 82, 88), moss=(94, 112, 92), streaks=0.24, value=0.5),
    T("mw_diaper", 256, 256, "wall", PAT.bond, palette=[(156, 148, 130), (144, 137, 121), (166, 157, 137)],
      header=(112, 118, 118), mortar=(108, 110, 102), pattern="diaper", value=0.52, contrast=0.062),
    T("mw_quay", 256, 256, "wall", PAT.rubble, palette=MW_SLATE, mortar=(78, 84, 80), cells=10, moss=(78, 100, 76),
      value=0.46),
    T("mw_gravel", 256, 256, "floor", F.ground, surface="dirt", cells=9, pebbles=(188, 184, 164), value=0.54,
      stops=[(0.0, (128, 124, 106)), (0.5, (150, 146, 126)), (1.0, (168, 164, 144))]),
    T("mw_moss", 256, 256, "floor", F.ground, surface="grass", cells=7, blades=(136, 146, 98), value=0.45,
      stops=[(0.0, (72, 80, 54)), (0.5, (98, 106, 70)), (1.0, (124, 132, 90))]),
    T("mw_herbs", 128, 128, "floor", _mw_herbs, surface="grass"),
    T("mw_flag", 256, 256, "floor", F.flagstones, palette=MW_STONE, cells=8, grout=(70, 72, 60), moss=(MOSS, 0.3),
      value=0.5),
    T("mw_cobble", 128, 128, "floor", F.cobbles, palette=[(150, 146, 124), (134, 134, 114), (160, 154, 132)], cells=8,
      gap=(92, 98, 72), value=0.52),
    T("mw_setts", 256, 256, "floor", F.cobbles, palette=MW_SLATE, cells=13, gap=(66, 80, 72), value=0.48),
    T("mw_boardwalk", 256, 256, "floor", F.planks, surface="wood", stops=MW_SILVER, plank=16, value=0.5),
    T("mw_mud", 128, 128, "floor", F.ground, surface="mud", pebbles=(120, 116, 104), value=0.42,
      stops=[(0.0, (66, 58, 42)), (0.5, (96, 84, 60)), (1.0, (118, 104, 76))]),
    T("*mw_water", 128, 128, "liquid", F.liquid, "water", extra=("alpha 0.75", "warp true", "fog_color 0.16 0.2 0.12"),
      stops=[(0.0, (34, 42, 30)), (0.5, (52, 64, 44)), (1.0, (74, 86, 60))], crest=(120, 134, 96), web=0.4),
    T("mw_slate", 128, 128, "prop", F.shingles, palette=[(92, 98, 104), (82, 88, 94), (100, 104, 108)], value=0.42),
    T("mw_tileroof", 128, 128, "prop", F.shingles, palette=[(156, 116, 98), (142, 106, 92), (130, 120, 96)], value=0.5),
    T("mw_shingle", 128, 128, "prop", F.shingles, surface="wood", palette=[(120, 114, 100), (106, 102, 92), (132, 124,
      108)], row=21, value=0.44),
    T("mw_thatch", 128, 128, "prop", PAT.thatch, surface="grass", value=0.47,
      stops=[(0.0, (92, 84, 62)), (0.5, (140, 128, 96)), (1.0, (174, 162, 124))]),
    T("mw_copper", 128, 128, "prop", F.shingles, surface="metal", palette=[(104, 146, 128), (92, 132, 118), (118, 156,
      136)], value=0.5),
    T("{mw_vine", 128, 128, "grate", HANG.ivy, surface="grass", leaf=(96, 122, 62), dark=(44, 58, 34), bare=0.6),
    T("{mw_creeper", 128, 128, "grate", HANG.ivy, surface="grass", leaf=(150, 104, 84), dark=(74, 50, 46), bare=0.55),
]

STONE_ROOMS = [
    # ---- The vaulted rooms: bone ashlar and limewash, rose and gold ----
    T("mw_bone", 256, 256, "wall", ORN.masonry, palette=MW_BONE, rows=[48, 48, 64, 48, 48], widths=[64, 88, 112],
      mortar=(142, 136, 116), streaks=0.10, value=0.6),
    T("mw_lime", 256, 256, "wall", F.plaster, surface="plaster", base=(204, 194, 166), stain=(172, 156, 124),
      value=0.62),
    T("mw_plaster", 128, 128, "wall", F.plaster, surface="plaster", base=(170, 172, 156), stain=(112, 122, 92),
      value=0.6),
    T("mw_arcade", 128, 128, "wall", ORN.panel, motif="tracery", base=(150, 154, 138), value=0.54, contrast=0.057),
    T("mw_blind", 128, 128, "wall", ORN.panel, motif="tracery", base=(192, 182, 154), value=0.58, contrast=0.055),
    T("mw_web", 128, 128, "trim", F.ashlar, palette=MW_BONE, row=32, widths=[32, 40, 48], mortar=(136, 130, 110),
      value=0.58, contrast=0.055),
    T("mw_vault", 128, 128, "trim", PAT.vault, web=(202, 192, 164), rib=(174, 164, 138), boss=(200, 164, 92),
      value=0.58),
    T("mw_base", 128, 64, "band", ORN.base_course, base=(120, 126, 108), dirt=0.45, value=0.44),
    T("mw_bonebase", 256, 64, "band", ORN.base_course, base=(172, 162, 136), dirt=0.25, inlay=(160, 110, 96),
      value=0.52),
    T("mw_rosefrieze", 128, 64, "band", ORN.frieze, base=(196, 184, 154), motif="quatrefoil", pitch=64,
      ground=(158, 104, 94), gild=GOLD, value=0.58),
    T("mw_trim", 64, 64, "trim", F.trim, base=(148, 150, 136), value=0.56),
    T("mw_column", 64, 128, "trim", ORN.fluted, base=(150, 154, 138), flutes=4, value=0.54),
    T("mw_shaft", 64, 128, "trim", ORN.fluted, base=(192, 184, 160), flutes=4, gild=(196, 160, 92), value=0.6),
    T("mw_egg", 128, 32, "band", PAT.strip, base=(192, 182, 154), motif="egg", value=0.58),
    T("mw_leaf", 128, 32, "band", PAT.strip, base=(158, 160, 140), motif="leaf", value=0.54),
    T("mw_dogtooth", 128, 32, "band", PAT.strip, base=(138, 142, 124), motif="chevron", value=0.5),
    # Floors.
    T("mw_naveflr", 256, 256, "floor", ORN.tiles, a=(150, 148, 130), b=(116, 124, 112), motif="diamond",
      grout=(84, 88, 72), moss=MOSS, worn=0.8, value=0.52, contrast=0.062),
    T("mw_choir", 128, 128, "floor", PAT.mosaic, design="stars", tessera=2, joint=(136, 126, 106), value=0.58,
      contrast=0.06,
      colours=[(204, 194, 164), (134, 124, 108), (180, 146, 126), (212, 186, 122)]),
    T("mw_tile", 256, 256, "floor", ORN.tiles, a=(150, 124, 106), b=(190, 176, 142), motif="quarter",
      grout=(94, 86, 70), worn=0.6, value=0.52),
    T("mw_check", 128, 128, "floor", F.checker, a=(180, 172, 148), b=(136, 140, 122), grout=(104, 104, 90),
      value=0.56, contrast=0.07),
    T("mw_pave", 256, 256, "floor", ORN.masonry, palette=[(150, 150, 134), (138, 140, 126), (160, 158, 140)],
      rows=[64, 64, 64, 64], widths=[64, 80, 96], mortar=(94, 98, 82), streaks=0.0, value=0.5),
    T("mw_kerb", 128, 128, "floor", ORN.tiles, a=(152, 150, 132), b=(152, 150, 132), tile=32, motif="plain",
      grout=(108, 108, 94), value=0.54, contrast=0.05),
    T("mw_rosekerb", 128, 128, "floor", ORN.tiles, a=(156, 118, 102), b=(196, 182, 146), tile=32, motif="diamond",
      grout=(110, 96, 80), worn=0.35, value=0.54, contrast=0.055),
]

HOUSE = [
    # ---- Where the monks lived: oak, timber framing, brick, painted ceilings ----
    T("mw_timbering", 128, 128, "wall", PAT.half_timber, surface="plaster", plaster=(204, 192, 160), stops=MW_OAK,
      value=0.56, contrast=0.084),
    T("mw_linen", 128, 128, "wall", ORN.panel, surface="wood", motif="linenfold", timber=MW_OAK, value=0.47),
    T("mw_wainscot", 128, 64, "band", F.panelling, surface="wood", stops=MW_OAK, frame=8, value=0.45),
    T("mw_press", 128, 96, "band", F.panelling, surface="wood", stops=[(0.0, (76, 72, 58)), (0.5, (110, 105, 86)),
      (1.0, (138, 132, 110))], frame=9, value=0.44),
    T("mw_rosecloth", 128, 128, "wall", PAT.damask, surface="plaster", base=(154, 108, 98), figure=(180, 136, 118),
      value=0.54),
    T("mw_sagecloth", 128, 128, "wall", PAT.damask, surface="plaster", base=(104, 120, 92), figure=(136, 148, 114),
      value=0.52),
    T("mw_brick", 128, 128, "wall", PAT.bond, palette=MW_ROSE, header=(140, 112, 104), mortar=(172, 158, 134),
      value=0.54, contrast=0.06),
    T("mw_oldbrick", 256, 256, "wall", ORN.flaked, surface="plaster", value=0.57, cover=0.7,
      coat=partial(F.plaster, base=(200, 190, 164), stain=(168, 154, 124), value=0.62),
      under=partial(F.ashlar, palette=MW_ROSE, row=16, widths=[32, 32, 24], mortar=(170, 156, 132), value=0.54)),
    T("mw_glaze", 128, 128, "wall", PAT.wall_tiles, colours=[(120, 144, 120), (156, 168, 144)], joint=(78, 96, 82),
      pattern="check", value=0.54, contrast=0.055),
    T("mw_batten", 128, 128, "wall", PAT.batten, surface="wood", stops=MW_SILVER, paint=(108, 134, 120), value=0.48),
    T("mw_pearl", 128, 32, "band", PAT.strip, base=(184, 176, 148), motif="bead", gild=(126, 146, 120), value=0.56),
    T("mw_bead", 128, 32, "band", PAT.strip, surface="wood", base=(132, 104, 72), motif="bead", gild=(170, 132, 108),
      value=0.48),
    T("mw_beam", 64, 128, "prop", F.beam, surface="wood", stops=MW_OAK),
    T("mw_tarbeam", 64, 128, "prop", F.beam, surface="wood", stops=MW_SILVER),
    # Ceilings.
    T("mw_board", 128, 128, "floor", F.planks, surface="wood", stops=MW_WOOD, plank=16, value=0.46),
    T("mw_joists", 128, 128, "trim", PAT.beams, surface="wood", stops=MW_OAK, between=(204, 194, 166), value=0.5),
    T("mw_rosejoists", 128, 128, "trim", PAT.beams, surface="wood", stops=MW_OAK, between=(172, 140, 122), value=0.48),
    T("mw_rosecoffer", 128, 128, "trim", ORN.coffers, surface="wood", timber=MW_OAK, field=(150, 94, 84), boss=GOLD,
      value=0.44),
    # Floors.
    T("mw_herring", 128, 128, "floor", ORN.herringbone, surface="wood", grained=True, joint=(84, 66, 48),
      palette=[(144, 116, 80), (130, 102, 70), (156, 128, 92)], value=0.5, contrast=0.055),
    T("mw_scrubbed", 256, 256, "floor", F.planks, surface="wood", stops=[(0.0, (112, 98, 74)), (0.5, (146, 130, 100)),
      (1.0, (172, 156, 122))], plank=32, value=0.54),
    T("mw_chevron", 128, 128, "floor", PAT.parquet, surface="wood", stops=MW_OAK, pattern="chevron", value=0.48,
      contrast=0.055),
    T("mw_sactile", 128, 128, "floor", ORN.tiles, a=(174, 166, 142), b=(110, 116, 104), tile=32, motif="cross",
      grout=(116, 106, 88), worn=0.4, value=0.55, contrast=0.055),
    T("mw_basket", 128, 128, "floor", PAT.bond, palette=MW_ROSE, mortar=(116, 104, 86), pattern="basket", value=0.5,
      contrast=0.06),
    T("mw_terracotta", 128, 128, "floor", ORN.hexes, palette=[(164, 134, 112), (152, 122, 103), (174, 146, 122)],
      joint=(108, 90, 74), value=0.52),
    T("mw_quarry", 256, 256, "floor", ORN.tiles, a=(158, 132, 104), b=(158, 132, 104), tile=32, motif="plain",
      grout=(110, 96, 78), value=0.52, contrast=0.052),
]

MARSH_ROOMS = [
    # ---- The B side: slate, blue cloth and books; the flooded undercroft below ----
    T("mw_bluecloth", 128, 128, "wall", PAT.damask, surface="plaster", base=(112, 122, 130), figure=(142, 149, 150),
      value=0.54),
    T("mw_books", 128, 128, "prop", F.book_spines, surface="wood"),
    T("mw_slatebase", 128, 64, "band", ORN.base_course, base=(122, 125, 118), dirt=0.4, value=0.44),
    T("mw_bluebase", 128, 64, "band", F.panelling, surface="wood", stops=MW_WOOD, frame=8, value=0.44),
    T("mw_bluefrieze", 128, 64, "band", ORN.frieze, base=(176, 174, 158), motif="knot", pitch=64, ground=(80, 100, 122),
      gild=GOLD, value=0.56),
    T("mw_wavefrieze", 128, 64, "band", ORN.frieze, base=(160, 166, 162), motif="waves", ground=(88, 110, 118),
      value=0.54),
    T("mw_slatetrim", 64, 64, "trim", F.trim, base=(146, 148, 140), value=0.54),
    T("mw_slateshaft", 64, 128, "trim", ORN.fluted, base=(156, 157, 148), flutes=4, value=0.56),
    T("mw_coffer", 128, 128, "trim", ORN.coffers, surface="wood", timber=MW_WOOD, field=(74, 90, 96), boss=(150, 140,
      100), value=0.4),
    T("mw_stars", 128, 128, "trim", ORN.star_ceiling, surface="plaster", night=(86, 98, 108), gold=(214, 188, 120),
      value=0.44),
    T("mw_bluetile", 256, 256, "floor", ORN.tiles, a=(176, 170, 148), b=(112, 126, 134), motif="quarter",
      grout=(104, 110, 110), worn=0.5, value=0.54, contrast=0.065),
    T("mw_starwood", 128, 128, "floor", PAT.parquet, surface="wood", stops=MW_WOOD, inlay=(182, 162, 118),
      pattern="star", value=0.48),
    T("mw_hex", 128, 128, "floor", ORN.hexes, palette=[(144, 152, 154), (128, 138, 142), (154, 160, 156)],
      joint=(88, 98, 100), value=0.52, contrast=0.06),
    T("mw_bluekerb", 128, 128, "floor", ORN.tiles, a=(116, 128, 136), b=(182, 180, 162), tile=32, motif="diamond",
      grout=(94, 102, 104), worn=0.35, value=0.52, contrast=0.055),
    T("mw_crypt", 256, 256, "wall", PAT.rubble, palette=[(124, 134, 124), (110, 122, 114), (136, 144, 130)],
      mortar=(78, 88, 80), cells=9, moss=(78, 102, 72), value=0.48),
    T("mw_scale", 128, 128, "wall", PAT.wall_tiles, colours=[(96, 134, 126), (118, 152, 138)], joint=(58, 84, 80),
      pattern="scale", value=0.5, contrast=0.06),
    T("mw_tide", 256, 64, "band", _mw_tide),
    T("mw_cellar", 128, 128, "trim", PAT.rubble, palette=[(130, 132, 120), (118, 122, 112), (138, 140, 126)],
      mortar=(88, 94, 84), cells=6, flatness=1.2, value=0.48, contrast=0.05),
    T("mw_silt", 128, 128, "floor", F.ground, surface="mud", value=0.42, pebbles=(120, 128, 116),
      stops=[(0.0, (58, 66, 54)), (0.5, (84, 92, 74)), (1.0, (106, 114, 90))]),
    T("mw_step", 128, 128, "floor", F.ashlar, palette=MW_SLATE, row=64, widths=[64, 64], mortar=(78, 86, 90),
      value=0.5),
]

PICTURES = [
    # ---- Pictures, windows, inlays, cover ----
    T("mw_glass", 64, 128, "accent", F.stained_glass, surface="glass",
      palette=[(70, 110, 160), (150, 60, 60), (180, 150, 70), (70, 130, 90), (110, 80, 150)]),
    T("mw_rose", 128, 128, "accent", PIC.rose_window, surface="glass", palette=GLASS, stone=(140, 132, 110)),
    T("mw_tall", 64, 128, "accent", PIC.tall_window, surface="glass", glass=(250, 246, 212), deep=(166, 188, 174),
      stone=(134, 126, 104)),
    T("mw_triple", 96, 176, "accent", PIC.tall_window, surface="glass", glass=(222, 234, 226), deep=(118, 146, 164),
      stone=(104, 110, 110), lights=3),
    T("mw_candle", 64, 128, "accent", HANG.lit_window, surface="glass", glass=(236, 196, 120), deep=(150, 104, 62),
      lead=(40, 42, 36)),
    T("mw_fresco", 192, 128, "prop", _mw_fresco, surface="plaster"),
    T("mw_harvest", 192, 96, "prop", _mw_harvest, surface="wood"),
    T("mw_marsh", 192, 96, "prop", PIC.landscape, surface="wood", view="marsh", subject="trees", frame=(176, 142, 82)),
    T("mw_chart", 192, 128, "prop", PIC.chart, surface="wood", paper=(214, 200, 162), sea=(140, 166, 164),
      frame=(104, 90, 66)),
    T("mw_astrolabe", 128, 128, "prop", PIC.dial, face=(82, 104, 130), ink=(216, 194, 136), hand=(226, 200, 134),
      ring=(190, 156, 88), kind="astrolabe"),
    T("mw_clock", 128, 128, "prop", PIC.dial, face=(214, 208, 184), ink=(70, 66, 62), hand=(88, 74, 72),
      ring=(178, 148, 88)),
    T("mw_sundial", 128, 128, "prop", _mw_sundial, surface="plaster"),
    T("mw_shield", 96, 128, "prop", PIC.shield, wall=(190, 180, 154), field=(98, 120, 92), second=(208, 196, 160),
      charge=(62, 58, 50), emblem="tree", division="quarter"),
    T("mw_shield2", 96, 128, "prop", PIC.shield, wall=(190, 180, 154), field=(152, 92, 86), second=(208, 196, 160),
      charge=(200, 166, 92), emblem="star", division="chevron"),
    T("mw_tapestry", 128, 256, "prop", HANG.tapestry, surface="carpet", field=(98, 116, 90), border=(142, 86, 80),
      figure=(208, 184, 124), second=(170, 122, 104), emblem="tree"),
    T("mw_rug", 128, 256, "prop", PIC.rug, surface="carpet", field=(146, 104, 94), border=(92, 102, 90),
      figure=(208, 190, 146), second=(110, 126, 132)),
    T("mw_jars", 128, 128, "prop", PIC.shelf, surface="wood", stops=MW_OAK, back=(70, 62, 52),
      colours=((120, 148, 122), (186, 176, 146), (164, 112, 94), (112, 132, 148))),
    T("mw_crocks", 128, 64, "prop", PIC.shelf, surface="wood", stops=MW_WOOD, rows=2, back=(66, 58, 46),
      colours=((168, 124, 96), (190, 178, 148), (132, 118, 92))),
    T("mw_saint", 64, 128, "prop", HANG.relief, base=(182, 174, 150), figure="robed", moss=(104, 120, 74)),
    T("mw_naiad", 64, 128, "prop", HANG.relief, base=(142, 152, 142), figure="mermaid", moss=(82, 108, 76)),
    T("mw_slab", 64, 128, "prop", _mw_slab),
    T("mw_cross", 64, 128, "prop", _mw_cross),
    T("mw_maze", 256, 256, "prop", _mw_maze),
    T("mw_medal", 256, 256, "prop", HANG.medallion, ground=(136, 136, 118), ring=(186, 176, 146), inlay=(140, 94, 82),
      accent=(78, 70, 58), emblem="tree", rays=12),
    T("mw_bluemedal", 256, 256, "prop", HANG.medallion, ground=(140, 146, 146), ring=(186, 186, 172),
      inlay=(80, 102, 126), accent=(204, 176, 108), emblem="star", rays=16),
    T("mw_cover_hi", 64, 128, "cover", ORN.cover_block, high=96, base=(150, 154, 138), edge=(196, 190, 132),
      value=0.52),
    T("mw_cover_lo", 64, 64, "cover", ORN.cover_block, high=40, base=(150, 154, 138), edge=(196, 190, 132), value=0.52),
]

TEXTURES = [*YARDS, *STONE_ROOMS, *HOUSE, *MARSH_ROOMS, *PICTURES]
