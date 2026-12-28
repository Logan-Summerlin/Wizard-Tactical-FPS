"""Mirewood Abbey: a ruined monastery in a marsh. See texsets/__init__.py."""

from functools import partial

from .. import common as C, hangings as HANG, ornament as ORN, surfaces as F
from ..paint import texture as T

MW_STONE = [(116, 124, 108), (104, 112, 98), (124, 128, 114), (98, 106, 96)]
MW_WOOD = [(0.0, (66, 58, 44)), (0.45, (98, 86, 64)), (0.8, (122, 108, 80)), (1.0, (138, 122, 92))]


def _mw_slab(rng, W, H, S=2):
    """A grave slab in the floor: the robed figure worn flat."""
    img, S = HANG.relief(rng, W, H, base=(142, 146, 130), figure="robed", moss=(86, 106, 60), S=S)
    return img * 0.45 + 0.55 * C.rgb((118, 122, 106)), S


TEXTURES = [
    # Mirewood Abbey: ruined monastery in a marsh
    T("mw_stone", 128, 128, "wall", F.ashlar, palette=MW_STONE, row=32, widths=[40, 56, 72], mortar=(78, 82, 70),
       moss=((84, 104, 60), 0.55), value=0.5),
    T("mw_plaster", 128, 128, "wall", F.plaster, surface="plaster", base=(170, 172, 156), stain=(112, 122, 92),
      value=0.6),
    T("mw_trim", 64, 64, "trim", F.trim, base=(148, 150, 136), value=0.56),
    T("mw_flag", 128, 128, "floor", F.flagstones, palette=MW_STONE, cells=4, grout=(70, 72, 60),
       moss=((86, 104, 62), 0.5), value=0.48),
    T("mw_board", 128, 128, "floor", F.planks, surface="wood", stops=MW_WOOD, plank=16, value=0.46),
    T("mw_mud", 128, 128, "floor", F.ground, surface="mud", stops=[(0.0, (66, 58, 42)), (0.5, (96, 84, 60)), (1.0,
      (118, 104, 76))],
       pebbles=(120, 116, 104), value=0.42),
    T("mw_slate", 128, 128, "prop", F.shingles, palette=[(92, 98, 104), (82, 88, 94), (100, 104, 108)], value=0.42),
    T("mw_glass", 64, 128, "accent", F.stained_glass, surface="glass",
       palette=[(70, 110, 160), (150, 60, 60), (180, 150, 70), (70, 130, 90), (110, 80, 150)]),
    T("*mw_water", 128, 128, "liquid", F.liquid, "water",
      extra=("alpha 0.75", "warp true", "fog_color 0.16 0.2 0.12"), stops=[(0.0, (34, 42, 30)), (0.5, (52, 64, 44)),
      (1.0, (74, 86, 60))],
       crest=(104, 116, 86)),
    # Mirewood Abbey, second set
    T("mw_bigstone", 256, 256, "wall", ORN.masonry, palette=MW_STONE, rows=[64, 32, 48, 64, 48], widths=[40, 64, 88],
       mortar=(76, 80, 68), moss=(84, 106, 58), streaks=0.26, value=0.5),
    T("mw_ruin", 256, 256, "wall", ORN.flaked, surface="plaster", value=0.52, cover=0.55,
       coat=partial(F.plaster, base=(168, 170, 152), stain=(110, 122, 88), value=0.58),
       under=partial(F.ashlar, palette=MW_STONE, row=32, widths=[40, 56, 72], mortar=(78, 82, 70),
                     moss=((84, 104, 60), 0.6), value=0.48)),
    T("mw_arcade", 128, 128, "wall", ORN.panel, motif="tracery", base=(150, 154, 138), value=0.54, contrast=0.057),
    T("mw_base", 128, 64, "band", ORN.base_course, base=(120, 126, 108), dirt=0.45, value=0.42),
    T("mw_frieze", 128, 64, "band", ORN.frieze, base=(156, 160, 144), motif="arches", ground=(74, 88, 72), value=0.54),
    T("mw_column", 64, 128, "trim", ORN.fluted, base=(150, 154, 138), flutes=4, value=0.54),
    T("mw_coffer", 128, 128, "trim", ORN.coffers, surface="wood", timber=MW_WOOD, field=(74, 90, 96), boss=(150, 140,
      100), value=0.4),
    T("mw_tile", 256, 256, "floor", ORN.tiles, a=(136, 98, 74), b=(176, 158, 116), motif="quarter",
       grout=(74, 78, 62), moss=(82, 104, 58), worn=0.75, value=0.48),
    T("mw_moss", 128, 128, "floor", F.ground, surface="grass", stops=[(0.0, (58, 76, 40)), (0.5, (86, 110, 56)),
      (1.0, (120, 140, 78))],
       cells=5, blades=(134, 152, 84), value=0.46),
    T("mw_slab", 64, 128, "prop", _mw_slab),
    T("mw_medal", 256, 256, "prop", HANG.medallion, ground=(118, 122, 106), ring=(150, 150, 132), inlay=(86, 98, 86),
       accent=(54, 66, 52), emblem="tree", rays=12),
    T("mw_candle", 64, 128, "accent", HANG.lit_window, surface="glass", glass=(236, 196, 120), deep=(150, 104, 62),
      lead=(40, 42, 36)),
    T("{mw_vine", 128, 128, "grate", HANG.ivy, surface="grass", leaf=(96, 122, 62), dark=(44, 58, 34), bare=0.6),
    T("mw_cover_hi", 64, 128, "cover", ORN.cover_block, high=96, base=(150, 154, 138), edge=(196, 190, 132),
       value=0.52),
    T("mw_cover_lo", 64, 64, "cover", ORN.cover_block, high=40, base=(150, 154, 138), edge=(196, 190, 132), value=0.52),
]
