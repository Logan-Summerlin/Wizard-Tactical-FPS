"""Frostmere Harbor: a timber harbour in the snow. See texsets/__init__.py."""

from .. import hangings as HANG, ornament as ORN, surfaces as F
from ..paint import texture as T

FM_TAR = [(0.0, (46, 40, 36)), (0.5, (70, 60, 52)), (1.0, (96, 84, 72))]
FM_STONE = [(122, 128, 134), (110, 116, 124), (130, 134, 138), (104, 110, 118)]
FM_DECK = [(0.0, (82, 70, 58)), (0.5, (114, 100, 82)), (1.0, (138, 122, 100))]

TEXTURES = [
    # Frostmere Harbor: frozen port at dawn
    T("fm_timber", 128, 128, "wall", F.planks, surface="wood", stops=FM_TAR, plank=16, vertical=True, value=0.38),
    T("fm_stone", 128, 128, "wall", F.ashlar, palette=FM_STONE, row=32, widths=[48, 64, 96], mortar=(88, 94, 104),
       value=0.54),
    T("fm_trim", 64, 64, "trim", F.trim, base=(150, 156, 166), value=0.6),
    T("fm_cobble", 128, 128, "floor", F.cobbles, palette=FM_STONE, cells=7, gap=(80, 86, 96), frost=(200, 214, 230),
       value=0.55),
    T("fm_ice", 128, 128, "floor", F.flagstones, surface="ice", palette=[(92, 138, 186), (84, 128, 176), (100, 146,
      192)], cells=3,
       grout=(150, 186, 220), grout_w=0.9, value=0.62),
    T("fm_snow", 128, 128, "floor", F.ground, surface="snow", stops=[(0.0, (124, 136, 156)), (0.5, (150, 162, 180)),
                                                    (1.0, (170, 180, 196))], cells=3, value=0.64, contrast=0.04),
    T("fm_deck", 128, 128, "floor", F.planks, surface="wood", stops=FM_DECK, plank=16, value=0.48),
    T("fm_canvas", 128, 128, "prop", F.canvas, surface="wood", base=(170, 158, 132), value=0.6),
    T("fm_shingle", 128, 128, "prop", F.shingles, surface="wood", palette=[(70, 64, 60), (80, 72, 66), (62, 58, 56)],
      value=0.36),
    # Frostmere Harbor, second set
    T("fm_bigstone", 256, 256, "wall", ORN.masonry, palette=FM_STONE, rows=[48, 64, 32, 64, 48], widths=[48, 72, 104],
       mortar=(86, 92, 104), frost=(204, 216, 232), value=0.55),
    T("fm_redboard", 128, 128, "wall", ORN.clapboard, surface="wood", paint=(148, 62, 52), wood=(130, 114, 98),
      value=0.52),
    T("fm_blueboard", 128, 128, "wall", ORN.clapboard, surface="wood", paint=(72, 104, 138), wood=(130, 122, 112),
      value=0.5),
    T("fm_panel", 128, 128, "wall", ORN.panel, surface="wood", motif="anchor", timber=FM_DECK, value=0.46),
    T("fm_base", 128, 64, "band", ORN.base_course, base=(118, 124, 132), value=0.46),
    T("fm_frieze", 128, 64, "band", ORN.frieze, surface="wood", base=(120, 104, 84), motif="waves", ground=(48, 74,
      104),
       gild=(212, 204, 184), value=0.54),
    T("fm_column", 64, 128, "trim", ORN.fluted, base=(140, 146, 154), flutes=2, value=0.56),
    T("fm_coffer", 128, 128, "trim", ORN.coffers, surface="wood", timber=FM_TAR, field=(60, 78, 96), boss=(170, 146,
      100), value=0.38),
    T("fm_slate", 256, 256, "floor", ORN.tiles, a=(116, 124, 136), b=(146, 152, 160), motif="cross",
       grout=(84, 92, 104), worn=0.6, value=0.52),
    T("fm_herring", 128, 128, "floor", ORN.herringbone, surface="wood", palette=[(118, 104, 86), (104, 90, 74), (130,
      116, 98)],
       joint=(64, 56, 48), value=0.46, contrast=0.06),
    T("fm_medal", 256, 256, "prop", HANG.medallion, ground=(124, 132, 142), ring=(164, 170, 178), inlay=(58, 88, 122),
       accent=(206, 178, 116), emblem="ship", rays=32),
    T("fm_sail", 128, 256, "prop", HANG.tapestry, surface="carpet", field=(186, 178, 156), border=(56, 82, 114),
      figure=(140, 50, 44),
       second=(120, 140, 156), emblem="ship"),
    T("fm_window", 64, 128, "accent", HANG.lit_window, surface="glass", lead=(58, 52, 50), arched=False),
    T("{fm_icicle", 128, 64, "grate", HANG.icicles, surface="ice"),
    T("fm_cover_hi", 64, 128, "cover", ORN.cover_block, surface="wood", high=96, timber=FM_DECK, edge=(206, 216,
      226), value=0.46),
    T("fm_cover_lo", 64, 64, "cover", ORN.cover_block, surface="wood", high=40, timber=FM_DECK, edge=(206, 216, 226),
      value=0.46),
]
