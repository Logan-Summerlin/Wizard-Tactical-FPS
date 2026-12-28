"""What every map shares: team banners, markers and signs, and a plain material of each kind. See
texsets/__init__.py."""

from .. import ornament as ORN, surfaces as F
from ..paint import texture as T

CRIMSON = (166, 24, 34)     # the team colours
SKY_BLUE = (136, 198, 250)
GREY = [(128, 122, 116), (114, 110, 108), (138, 132, 122), (106, 104, 104)]
SAND = [(156, 148, 132), (146, 138, 124), (164, 154, 136)]
WOOD = [(0.0, (62, 42, 30)), (0.35, (94, 64, 42)), (0.7, (120, 86, 54)), (1.0, (146, 108, 68))]
AMBER, AZURE = (240, 160, 60), (92, 174, 246)       # Nexus A and B
GRAIN = ('detail "textures/detail_grain"', "detail_scale 4")   # earth and rock are rough from near by

TEXTURES = [
    # ---- Teams, sites and the marks of the game ----
    T("kit_ban_cov", 64, 128, "prop", F.banner, "wood", cloth=CRIMSON, dark=(40, 12, 20), trim_col=(226, 172, 74),
      emblem="flame"),
    T("kit_ban_war", 64, 128, "prop", F.banner, "wood", cloth=SKY_BLUE, dark=(244, 246, 244), trim_col=(214, 168, 72),
      emblem="lantern"),
    T("kit_skill", 64, 64, "trim", F.skill_trim),
    T("kit_jumppad", 128, 128, "accent", F.pad_marker, "metal", base=(70, 72, 80), glow=(60, 220, 176),
      core=(222, 255, 242)),
    T("kit_tele", 128, 128, "accent", F.pad_marker, base=(58, 50, 74), glow=(164, 84, 255), core=(242, 222, 255)),
    T("kit_lamp", 64, 64, "accent", F.lamp_light, "glass"),
    T("ak_trim", 64, 64, "trim", F.trim, base=(158, 148, 130)),
    T("ak_nexus_a", 128, 128, "prop", F.marker, extra=("lightmap_scale 8",), accent=AMBER, letter="A", palette=SAND),
    T("ak_nexus_b", 128, 128, "prop", F.marker, extra=("lightmap_scale 8",), accent=AZURE, letter="B", palette=SAND),
    T("ak_sign_a", 64, 64, "prop", F.sign, "wood", accent=AMBER, letter="A", stops=WOOD),
    T("ak_sign_b", 64, 64, "prop", F.sign, "wood", accent=AZURE, letter="B", stops=WOOD),
    # ---- Plain materials ----
    T("stone_brick1", 256, 256, "wall", ORN.masonry, palette=GREY, rows=[32] * 8, widths=[48, 64, 80], value=0.46,
      mortar=(80, 74, 70)),
    T("stone_floor1", 256, 256, "floor", F.flagstones, palette=GREY, cells=7, grout=(74, 68, 62), value=0.46),
    T("stone_block1", 128, 128, "wall", F.ashlar, palette=SAND, row=64, widths=[48, 64, 80], mortar=(96, 90, 82),
      value=0.54),
    T("wood_plank1", 128, 128, "floor", F.planks, "wood", stops=WOOD, value=0.44),
    T("wood_beam1", 64, 128, "trim", F.beam, "wood", stops=WOOD),
    T("metal_plate1", 128, 128, "trim", F.iron, "metal", base=(104, 108, 120)),
    T("{grate1", 64, 64, "grate", F.grating, "metal", base=(104, 102, 112)),
    T("rock1", 256, 256, "wall", F.rock, extra=GRAIN,
      stops=[(0.0, (62, 58, 60)), (0.5, (104, 98, 94)), (1.0, (146, 138, 126))],
      value=0.44),
    T("dirt1", 128, 128, "floor", F.ground, "dirt", extra=GRAIN, value=0.42, pebbles=(150, 138, 122),
      stops=[(0.0, (76, 56, 42)), (0.5, (112, 86, 62)), (1.0, (142, 114, 82))]),
    T("grass1", 128, 128, "floor", F.ground, "grass", value=0.44, cells=5, blades=(150, 178, 86),
      stops=[(0.0, (56, 80, 42)), (0.5, (88, 118, 56)), (1.0, (124, 150, 76))]),
    T("plaster1", 128, 128, "wall", F.plaster, "plaster", base=(204, 192, 168), stain=(150, 130, 100), value=0.6),
    T("roof_tile1", 128, 128, "prop", F.shingles, palette=[(156, 76, 54), (138, 66, 48), (170, 88, 62)], value=0.5),
    T("crate1", 64, 64, "prop", F.crate, "wood", stops=WOOD),
    T("door_wood1", 128, 256, "prop", F.door, "wood", stops=WOOD),
    T("rune_glow1", 64, 64, "accent", F.glyph, stone=(48, 46, 60), glow=(150, 72, 240), core=(238, 214, 255)),
    T("ladder1", 64, 128, "trim", F.ladder, "wood", stops=WOOD),
    T("*water1", 128, 128, "liquid", F.liquid, "water", extra=("alpha 0.6", "warp true", "fog_color 0.18 0.26 0.32"),
      stops=[(0.0, (18, 46, 62)), (0.5, (28, 72, 88)), (1.0, (46, 104, 116))], crest=(142, 200, 200)),
]
