"""Emberforge: a dwarven forge under a mountain. See texsets/__init__.py."""

import numpy as np

from .. import brushwork as B, hangings as HANG, ornament as ORN, surfaces as F
from ..paint import calm, texture as T

EF_BASALT = [(88, 86, 90), (78, 76, 82), (96, 92, 94), (72, 72, 78)]
EF_ROCK = [(0.0, (46, 40, 38)), (0.35, (76, 68, 62)), (0.7, (104, 94, 84)), (1.0, (128, 116, 102))]
EF_WOOD = [(0.0, (40, 32, 26)), (0.5, (66, 52, 40)), (1.0, (92, 74, 56))]


def _ef_ore(rng, W, H, S=2):
    """Rough rock with veins of bronze-bright ore."""
    img, S = F.rock(rng, W, H, stops=EF_ROCK, value=0.40, S=S)
    w, h = W * S, H * S
    _, gap, _ = F.facets(rng, w, h, 7, S)
    wide = np.clip(5.0 * B.cloud(rng, w, h, 5, 1.0, 4) - 1.9, 0.0, None)
    vein = wide - gap
    img = B.tone(img, -0.30 * B.cut(vein + 0.8, 0.0))
    img = B.over(img, (202, 134, 66), B.cut(vein, 0.0))
    img = B.tone(img, B.cut(vein, 0.0) * 0.30 * B.steps(B.cloud(rng, w, h, 20, 1.0, 2), 3))
    return calm(img, 0.43, 0.08), S


TEXTURES = [
    # Emberforge: dwarven forge under a mountain
    T("ef_basalt", 128, 128, "wall", F.ashlar, palette=EF_BASALT, row=32, widths=[64, 96], mortar=(56, 52, 52),
       soot=0.15, value=0.42),
    T("ef_rock", 128, 128, "wall", F.rock, stops=EF_ROCK, value=0.42),
    T("ef_brick", 128, 128, "wall", F.ashlar, palette=[(150, 84, 62), (136, 76, 58), (160, 94, 68)], row=16,
       widths=[32, 32, 24], mortar=(84, 72, 64), soot=0.2, value=0.5),
    T("ef_flag", 128, 128, "floor", F.flagstones, palette=EF_BASALT, cells=3, grout=(52, 48, 50), value=0.42),
    T("ef_iron", 128, 128, "floor", F.iron, surface="metal", value=0.42),
    T("ef_timber", 128, 128, "floor", F.planks, surface="wood", stops=EF_WOOD, plank=16, value=0.38),
    T("ef_bronze", 64, 64, "trim", F.trim, metal=True, surface="metal", base=(150, 104, 58), inlay=(90, 60, 34), value=0.58),
    T("ef_ember", 128, 128, "accent", F.glow_cracks, rock_stops=EF_ROCK, hot=(255, 96, 24), core=(255, 214, 120)),
    T("*ef_lava", 128, 128, "liquid", F.liquid, "water",
      extra=("flags liquid fullbright", "alpha 1", "warp true", "fog_color 0.9 0.3 0.05"),
       stops=[(0.0, (150, 30, 8)), (0.5, (220, 80, 16)), (1.0, (255, 150, 40))], crest=(255, 220, 120), web=0.7),
    # Emberforge, second set
    T("ef_bigstone", 256, 256, "wall", ORN.masonry,
       palette=[(98, 92, 92), (86, 80, 84), (108, 100, 96), (92, 82, 78)], rows=[64, 64, 32, 64, 32],
       widths=[64, 96, 128], mortar=(56, 50, 50), streaks=0.22, value=0.42),
    T("ef_runewall", 128, 128, "wall", ORN.panel, motif="hammer", base=(112, 102, 98), value=0.45),
    T("ef_ore", 256, 256, "wall", _ef_ore),
    T("ef_base", 128, 64, "band", ORN.base_course, base=(98, 88, 84), dirt=0.35, inlay=(172, 116, 60), value=0.42),
    T("ef_frieze", 128, 64, "band", ORN.frieze, base=(110, 98, 92), motif="knot", pitch=64, ground=(56, 46, 44),
       gild=(196, 130, 66), value=0.5),
    T("ef_column", 64, 128, "trim", ORN.fluted, base=(108, 100, 98), flutes=2, gild=(182, 122, 64), value=0.46),
    T("ef_coffer", 128, 128, "trim", ORN.coffers, base=(92, 84, 82), field=(62, 52, 50), boss=(186, 124, 62),
       value=0.38),
    T("ef_hex", 128, 128, "floor", ORN.hexes, palette=EF_BASALT, stud=(166, 112, 60), value=0.42),
    T("ef_tread", 128, 128, "floor", ORN.tread, surface="metal", base=(98, 96, 98), value=0.42),
    T("ef_medal", 256, 256, "prop", HANG.medallion, ground=(88, 82, 82), ring=(116, 106, 100), inlay=(64, 56, 56),
       accent=(192, 128, 64), emblem="anvil", rays=16),
    T("ef_banner", 128, 256, "prop", HANG.tapestry, surface="carpet", field=(108, 46, 32), border=(48, 42, 44),
      figure=(214, 148, 72),
       second=(150, 92, 50), emblem="anvil"),
    T("ef_king", 64, 128, "prop", HANG.relief, base=(128, 116, 108), figure="king", gild=(200, 136, 68)),
    T("ef_rune", 128, 32, "accent", F.runes, stone=(52, 44, 42), glow=(255, 110, 32), core=(255, 220, 150)),
    T("ef_cover_hi", 64, 128, "cover", ORN.cover_block, high=96, base=(92, 86, 88), edge=(226, 140, 62), value=0.42),
    T("ef_cover_lo", 64, 64, "cover", ORN.cover_block, high=40, base=(92, 86, 88), edge=(226, 140, 62), value=0.42),
]
