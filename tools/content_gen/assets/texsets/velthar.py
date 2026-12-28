"""Spire of Vel'Thar: a mage academy at night. See texsets/__init__.py."""

from .. import hangings as HANG, ornament as ORN, surfaces as F
from ..paint import texture as T

VT_WOOD = [(0.0, (74, 42, 30)), (0.45, (112, 66, 44)), (0.8, (140, 88, 58)), (1.0, (158, 104, 70))]

TEXTURES = [
    # Spire of Vel'Thar: mage academy at night
    T("vt_marble", 128, 128, "wall", F.marble, base=(196, 192, 184), vein=(140, 136, 140), value=0.62),
    T("vt_panel", 128, 128, "wall", F.panelling, surface="wood", stops=VT_WOOD, value=0.45),
    T("vt_plaster", 128, 128, "wall", F.plaster, surface="plaster", base=(170, 176, 196), stain=(120, 124, 150),
      value=0.62),
    T("vt_checker", 128, 128, "floor", F.checker, a=(176, 168, 156), b=(118, 112, 120), value=0.56),
    T("vt_carpet", 128, 128, "floor", F.canvas, surface="carpet", base=(128, 52, 64), rope=None, value=0.48),
    T("vt_parquet", 128, 128, "floor", F.planks, surface="wood", stops=VT_WOOD, plank=16, nails=False, value=0.48),
    T("vt_books", 128, 128, "prop", F.book_spines, surface="wood"),
    T("vt_brass", 64, 64, "trim", F.trim, metal=True, surface="metal", base=(176, 142, 74), dentil=False, value=0.62),
    T("vt_rune", 128, 32, "accent", F.runes, stone=(40, 44, 62), glow=(90, 150, 255), core=(214, 236, 255)),
    T("vt_window", 64, 128, "accent", F.night_window, surface="glass"),
    # Spire of Vel'Thar, second set
    T("vt_ashlar", 256, 256, "wall", ORN.masonry, palette=[(166, 170, 190), (154, 158, 180), (176, 178, 196)],
       rows=[64, 64, 64, 64], widths=[64, 96, 128], mortar=(112, 116, 140), streaks=0.08, value=0.6),
    T("vt_damask", 128, 128, "wall", ORN.tiles, surface="plaster", a=(74, 84, 140), b=(118, 124, 170), motif="quarter",
       grout=(74, 84, 140), worn=0.2, value=0.5, contrast=0.05),
    T("vt_sigil", 128, 128, "wall", ORN.panel, surface="wood", motif="sigil", timber=VT_WOOD, gild=(206, 166, 86),
      value=0.48,
       contrast=0.058),
    T("vt_base", 128, 64, "band", ORN.base_course, base=(108, 104, 122), dirt=0.12, inlay=(200, 160, 84), value=0.46),
    T("vt_frieze", 128, 64, "band", ORN.frieze, base=(120, 112, 140), motif="meander", ground=(38, 46, 92),
       gild=(216, 176, 92), value=0.56),
    T("vt_column", 64, 128, "trim", ORN.fluted, base=(202, 198, 194), flutes=4, gild=(204, 164, 84), value=0.64),
    T("vt_stars", 128, 128, "trim", ORN.star_ceiling, surface="plaster"),
    T("vt_coffer", 128, 128, "trim", ORN.coffers, surface="wood", timber=VT_WOOD, field=(44, 54, 104), boss=(214,
      174, 92),
       value=0.42),
    T("vt_hex", 128, 128, "floor", ORN.hexes, palette=[(176, 170, 164), (150, 148, 160), (164, 156, 158)],
       joint=(108, 104, 112), stud=(190, 152, 82), value=0.56),
    T("vt_herring", 128, 128, "floor", ORN.herringbone, surface="wood", palette=[(142, 90, 58), (124, 76, 50), (156,
      104, 68)],
       joint=(80, 52, 38), value=0.48, contrast=0.06),
    T("vt_medal", 256, 256, "prop", HANG.medallion, ground=(150, 146, 156), ring=(196, 190, 186), inlay=(62, 72, 122),
       accent=(208, 168, 88), emblem="star", rays=24),
    T("vt_tapestry", 128, 256, "prop", HANG.tapestry, surface="carpet", field=(40, 50, 104), border=(92, 38, 62),
       figure=(224, 190, 112), second=(104, 128, 176), emblem="star"),
    T("vt_crystal", 64, 64, "accent", HANG.crystal, surface="glass", deep=(36, 60, 160), glow=(96, 150, 255),
      core=(220, 236, 255)),
    T("vt_cover_hi", 64, 128, "cover", ORN.cover_block, surface="wood", high=96, timber=VT_WOOD, edge=(222, 184,
      104), value=0.44),
    T("vt_cover_lo", 64, 64, "cover", ORN.cover_block, surface="wood", high=40, timber=VT_WOOD, edge=(222, 184, 104),
      value=0.44),
]
