"""Ashford Keep: a castle at golden hour. See texsets/__init__.py."""

from functools import partial

from .. import hangings as HANG, ornament as ORN, surfaces as F
from ..paint import texture as T

AK_STONE = [(196, 164, 118), (186, 152, 108), (204, 172, 126), (178, 146, 104)]
AK_WOOD = [(0.0, (70, 46, 28)), (0.4, (104, 70, 42)), (0.75, (132, 92, 56)), (1.0, (152, 110, 68))]

TEXTURES = [
    # Ashford Keep: castle at golden hour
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
    T("ak_door", 128, 128, "prop", F.door, surface="wood", stops=AK_WOOD),
    # Ashford Keep, second set: bands, panels, ceilings, floors, hangings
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
    T("ak_coffer", 128, 128, "trim", ORN.coffers, surface="wood", timber=AK_WOOD, field=(120, 48, 40), boss=(206,
      164, 78),
       value=0.42),
    T("ak_herring", 128, 128, "floor", ORN.herringbone, palette=[(170, 112, 78), (156, 98, 68), (182, 126, 90)],
       joint=(120, 98, 74), value=0.54, contrast=0.057),
    T("ak_medal", 256, 256, "prop", HANG.medallion, ground=(190, 160, 116), ring=(214, 188, 142), inlay=(150, 66, 48),
       accent=(98, 66, 44), emblem="tower"),
    T("ak_tapestry", 128, 256, "prop", HANG.tapestry, surface="carpet", field=(120, 38, 42), border=(44, 58, 92),
       figure=(226, 190, 112), second=(86, 116, 70), emblem="tower"),
    T("ak_window", 64, 128, "accent", HANG.lit_window, surface="glass"),
    T("{ak_ivy", 128, 128, "grate", HANG.ivy, surface="grass", leaf=(112, 134, 62), dark=(52, 66, 34)),
    T("ak_cover_hi", 64, 128, "cover", ORN.cover_block, high=96, base=(188, 156, 112), edge=(222, 184, 96), value=0.56),
    T("ak_cover_lo", 64, 64, "cover", ORN.cover_block, high=40, base=(188, 156, 112), edge=(222, 184, 96), value=0.56),
]
