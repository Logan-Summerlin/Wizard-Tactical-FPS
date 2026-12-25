"""Frostmere Harbor, a frozen port at dawn (`sky_aurora`), half outdoors: timber houses round a square, the market hall
in the west (Nexus A), a ship frozen into the boathouse in the east (Nexus B).

The A lane goes through the ropewalk and the chart room to the market; the B lane along the quay to the basin and over
the ice into the boathouse; mid is the square under the covered bridge, with the ice cellar as a way round. The
streets are bare cobbles, snow lies only along the walls: whatever stands in one is in COVER, with the reason it stands
there."""

import dataclasses
import math
from typing import Sequence

from .. import MapFile, NegativeSpace, dressing as D, lighting as L, prefabs as P
from ..brushes import box, prism
from ..geometry import Brush, TexSpec
from ..mapfile import point_entity
from ..negspace import AirBox, Walls

NAME = "frostmere_harbor"
TITLE = "Frostmere Harbor"
SKY = "sky_aurora"

# Heights.
EAVES = 288           # the houses' walls end here; above is open sky over the roofs
HIGH_EAVES = 384      # ... of the five tall houses (market, boathouse, customs house and its gate, sail loft)
SKY_Z = 768           # the one sky height
UP = 176              # the lofts, the covered bridge, the market gallery
ICE = -64             # the ice under the boathouse and in the basin: 64 below the quay, not climbable
CELLAR = -176         # the ice cellar's floor

# The town: sky over everything inside it, the outermost RING of it with sky on its sides too.
TOWN = (-1728, -1824, 2144, 1696)
RING = 32
ENV_MINS = (-1760, -1856, -256)
ENV_MAXS = (2176, 1728, SKY_Z + 32)

TRIM = "fm_trim"
TIMBER = "fm_timber"
WOOD = {"top": "fm_deck", "all": TIMBER}
ROOF_SNOW = {"top": "fm_snow", "bottom": TIMBER, "all": "fm_shingle"}
BASE = ("fm_base", 64)
FRIEZE = ("fm_frieze", 64)
FOOT = ("fm_stone", 40)
SKIN = P.Skin("fm_cover_hi", "fm_cover_lo", TRIM, "fm_column")

# Light: a low rose-gold sun from the north-north-west, where the sky glows, under a bright aurora.
ICE_BLUE = (140, 190, 255)
ICE_FILL = (172, 204, 255)
DAWN = (255, 214, 190)
COSY = (255, 214, 170)
OUTDOOR = dataclasses.replace(L.OVERCAST, name="aurora_dawn", minlight_color=(230, 232, 250),
                              sun={"angle": 294, "pitch": -40, "_light": 185, "_color": (255, 190, 150),
                                   "_ambient": 580, "_ambient_color": (196, 214, 255), "_penumbra": 3},
                              fixtures={"torch": L.Fixture(150, 0.8), "great_torch": L.Fixture(160, 0.7)},
                              fog=((150, 150, 190), 2400, 9000), minlight=108)
INDOOR = dataclasses.replace(L.INDOOR, fill=L.Fixture(245, 0.4), fixtures={
    "lantern": L.Fixture(150, 0.6), "torch": L.Fixture(180, 0.65), "great_torch": L.Fixture(190, 0.6),
    "site": L.Fixture(120, 0.5)})
LOW_ROOM = dataclasses.replace(L.INDOOR, fill=L.Fixture(250, 0.4), fill_spacing=320)  # up to 224 high
PASSAGE = dataclasses.replace(L.INDOOR, fill=L.Fixture(140, 0.5))  # up to 224 long
STREET = dataclasses.replace(L.INDOOR, fill=L.Fixture(165, 0.45))

# Doors walked through from south to north (the others run east-west).
DOORS_NORTH_SOUTH = ("coop_n", "coop_e", "chart_n", "sq_sw", "sq_se", "sq_ne", "cy_n", "a_south", "a_north", "ch_s",
                     "ky_s", "b_north", "sea_door")

# floor, wall, ceiling of a room.
SKINS: dict[str, tuple[str, str | Walls, str]] = {
    "door": ("fm_cobble", TIMBER, TIMBER),
    "stone_door": ("fm_cobble", "fm_stone", "fm_stone"),
    # Streets and yards: painted boards or plaster on a stone foot.
    "red": ("fm_cobble", Walls("fm_redboard", FOOT), SKY),
    "blue": ("fm_cobble", Walls("fm_blueboard", FOOT), SKY),
    "plaster": ("fm_cobble", Walls("ak_plaster", FOOT), SKY),
    "stone_yard": ("fm_cobble", "fm_bigstone", SKY),
    "work_yard": ("fm_cobble", Walls("ak_plaster", ("fm_bigstone", 96)), SKY),
    "quay": ("fm_deck", Walls("fm_blueboard", ("fm_bigstone", 96)), SKY),
    "basin": ("fm_ice", Walls("fm_blueboard", ("fm_bigstone", 64)), SKY),
    # Rooms.
    "cooperage": ("ak_yard", Walls(TIMBER, FOOT), "mw_board"),
    "ropewalk": ("fm_deck", Walls("fm_blueboard", ("wood_plank1", 64)), "ef_timber"),
    "chart": ("vt_parquet", Walls("fm_panel", BASE, FRIEZE), "fm_coffer"),
    "ledger": ("wood_plank1", Walls("ak_plaster", ("vt_panel", 64)), "ef_timber"),
    "customs": ("vt_checker", Walls("fm_stone", BASE), "mw_board"),
    "customs_loft": ("ef_timber", Walls("ak_plaster", ("wood_plank1", 64)), "mw_board"),
    "fish": ("ef_flag", Walls("vt_plaster", ("stone_brick1", 72)), "ef_timber"),
    "market": ("fm_slate", Walls("fm_bigstone", BASE, FRIEZE), "fm_coffer"),
    "gallery": ("fm_deck", TIMBER, TIMBER),
    "boathouse": ("fm_ice", Walls(TIMBER, ("fm_bigstone", 128)), "ef_timber"),
    "net": ("fm_deck", Walls("mw_plaster", ("wood_plank1", 72)), "mw_board"),
    "sailmaker": ("wood_plank1", Walls("ak_plaster", ("fm_redboard", 64)), "mw_board"),
    "sail_loft": ("mw_board", Walls("ak_panel", None, FRIEZE), "ef_timber"),
    "chandlery": ("fm_herring", Walls("fm_redboard", BASE, FRIEZE), "mw_board"),
    "master": ("vt_herring", Walls("fm_panel", BASE, FRIEZE), "fm_coffer"),
    "cellar": ("stone_floor1", Walls("stone_brick1", ("fm_ice", 40)), "fm_stone"),
    "bridge": ("fm_deck", TIMBER, TIMBER),
    "hearth": ("ef_ember", "ef_brick", "ef_brick"),
}

# name, mins, maxs, skin, open to the sky.
ROOMS = [
    # --- the Covenant's half ----------------------------------------------------------------
    ("cove", (-512, -1760, 0), (384, -1312, EAVES), "stone_yard", True),
    ("cove_w", (-576, -1696, 0), (-512, -1504, 160), "stone_door", False),
    ("cove_e", (384, -1728, 0), (448, -1536, 160), "stone_door", False),
    ("cooperage", (-1280, -1760, 0), (-576, -1248, 224), "cooperage", False),
    ("coop_fire", (-1024, -1816, 40), (-864, -1760, 168), "hearth", False),
    ("coop_n", (-1280, -1248, 0), (-1088, -1184, 160), "door", False),
    ("coop_e", (-800, -1248, 0), (-640, -1184, 160), "door", False),
    ("ropewalk", (-1344, -1184, 0), (-1088, -736, 192), "ropewalk", False),
    ("chart", (-1632, -736, 0), (-1120, -288, 240), "chart", False),
    ("ledger", (-1120, -672, 0), (-832, -528, 144), "ledger", False),
    ("chart_n", (-1632, -288, 0), (-1440, -224, 160), "door", False),
    ("coopers_row", (-832, -1184, 0), (-608, -448, EAVES), "blue", True),
    ("coopers_jog", (-608, -640, 0), (-288, -448, EAVES), "red", True),
    ("sq_sw", (-480, -448, 0), (-288, -320, 160), "stone_door", False),
    ("customs", (-544, -1184, 0), (416, -704, 160), "customs", False),
    ("cus_w", (-608, -1024, 0), (-544, -864, 144), "stone_door", False),
    ("cus_e", (416, -960, 0), (480, -800, 144), "stone_door", False),
    ("cus_well", (-432, -832, 160), (-216, -704, UP), "customs_loft", False),
    ("customs_loft", (-544, -1184, UP), (416, -704, 352), "customs_loft", False),
    ("loft_hatch", (-608, -816, UP), (-544, -720, 304), "door", False),
    ("customs_yard", (448, -1760, 0), (1088, -1248, EAVES), "work_yard", True),
    ("cy_n", (512, -1248, 0), (672, -1184, 160), "stone_door", False),
    ("cy_e", (1088, -1728, 0), (1184, -1536, 176), "stone_door", False),
    ("customs_row", (480, -1184, 0), (704, -448, EAVES), "red", True),
    ("customs_jog", (192, -640, 0), (480, -448, EAVES), "blue", True),
    ("sq_se", (224, -448, 0), (416, -320, 160), "stone_door", False),
    ("fish_house", (832, -1120, 0), (1120, -512, 208), "fish", False),
    ("fish_fire", (776, -880, 40), (832, -720, 168), "hearth", False),
    ("fh_w", (704, -1088, 0), (832, -928, 144), "door", False),
    ("fh_ne", (1120, -672, 0), (1184, -512, 144), "door", False),
    ("fh_se", (1120, -1088, 0), (1184, -928, 144), "door", False),
    ("quay", (1184, -1760, 0), (1632, -384, EAVES), "quay", True),
    # --- mid ---------------------------------------------------------------------------------
    ("square_w", (-512, -320, 0), (0, 352, EAVES), "red", True),
    ("square_e", (0, -320, 0), (448, 352, EAVES), "blue", True),
    ("bridge_s", (0, -704, UP), (160, -320, 304), "bridge", False),
    ("bridge_n", (0, 352, UP), (160, 480, 304), "bridge", False),
    ("cel_stair", (544, -448, CELLAR), (704, -160, 144), "cellar", False),
    ("cellar", (544, -160, CELLAR), (704, 384, -32), "cellar", False),
    ("cel_low", (704, 240, CELLAR), (768, 384, -32), "cellar", False),
    ("cel_e", (768, 240, CELLAR), (896, 384, 96), "cellar", False),
    # --- Nexus A -------------------------------------------------------------------------------
    ("forecourt", (-1632, -224, 0), (-896, 0, EAVES), "red", True),
    ("a_south", (-1184, 0, 0), (-960, 64, 224), "stone_door", False),
    ("market", (-1632, 64, 0), (-864, 832, 352), "market", False),
    ("market_fire", (-1688, 352, 40), (-1632, 528, 184), "hearth", False),
    ("a_east", (-864, 416, 0), (-800, 576, 160), "stone_door", False),
    ("a_loft", (-864, 640, UP), (-800, 768, 304), "gallery", False),
    ("a_north", (-1088, 832, 0), (-896, 1024, 160), "stone_door", False),
    ("market_row", (-800, 128, 0), (-512, 352, EAVES), "plaster", True),
    ("chandlers_row", (-800, 352, 0), (-576, 960, EAVES), "plaster", True),
    # --- Nexus B -------------------------------------------------------------------------------
    ("basin", (1184, -384, ICE), (1632, 0, EAVES), "basin", True),
    ("water_gate", (1216, 0, ICE), (1504, 64, 64), "boathouse", False),
    ("sea_door", (1536, 0, 0), (1632, 64, 144), "door", False),
    ("boathouse", (896, 64, ICE), (1664, 832, 352), "boathouse", False),
    ("net_passage", (448, -128, 0), (736, 32, 160), "net", False),
    ("net_bend", (576, 32, 0), (736, 480, 160), "net", False),
    ("b_west", (736, 64, 0), (896, 224, 160), "net", False),
    ("b_north", (960, 832, 0), (1184, 1024, 160), "door", False),
    # --- the Wardens' half ---------------------------------------------------------------------
    ("master", (-256, 1152, 0), (512, 1600, 240), "master", False),
    ("master_fire", (48, 1600, 40), (208, 1656, 168), "hearth", False),
    ("master_w", (-320, 1216, 0), (-256, 1408, 160), "door", False),
    ("master_e", (512, 1376, 0), (576, 1568, 160), "door", False),
    ("chandlery", (-1120, 1024, 0), (-320, 1472, 240), "chandlery", False),
    ("ch_s", (-784, 960, 0), (-592, 1024, 160), "door", False),
    ("sailmaker", (-512, 608, 0), (192, 992, 160), "sailmaker", False),
    ("sm_w", (-576, 704, 0), (-512, 864, 144), "door", False),
    ("sm_e", (192, 768, 0), (512, 896, 144), "net", False),
    ("sail_well", (-200, 864, 160), (16, 992, UP), "sail_loft", False),
    ("sail_loft", (-512, 480, UP), (160, 992, 352), "sail_loft", False),
    ("sail_w", (-576, 640, UP), (-512, 768, 304), "gallery", False),
    ("keepers_yard", (576, 1024, 0), (1280, 1600, EAVES), "stone_yard", True),
    ("ky_s", (576, 960, 0), (736, 1024, 160), "stone_door", False),
    ("keepers_lane", (512, 480, 0), (736, 960, EAVES), "blue", True),
    ("keepers_jog", (192, 416, 0), (512, 576, EAVES), "red", True),
    ("sq_ne", (224, 352, 0), (416, 416, 160), "stone_door", False),
]

CONNECTIONS = [
    ("cove", "cove_w"), ("cove", "cove_e"), ("cove_w", "cooperage"), ("cooperage", "coop_n"),
    ("cooperage", "coop_e"), ("coop_n", "ropewalk"), ("ropewalk", "chart"), ("chart", "ledger"),
    ("ledger", "coopers_row"), ("chart", "chart_n"), ("chart_n", "forecourt"), ("coop_e", "coopers_row"),
    ("coopers_row", "coopers_jog"), ("coopers_jog", "sq_sw"), ("sq_sw", "square_w"),
    ("coopers_row", "cus_w"), ("cus_w", "customs"), ("customs", "cus_e"), ("cus_e", "customs_row"),
    ("customs", "cus_well"), ("cus_well", "customs_loft"), ("customs_loft", "loft_hatch"),
    ("loft_hatch", "coopers_row"), ("customs_loft", "bridge_s"), ("bridge_s", "square_e"),
    ("cove_e", "customs_yard"), ("customs_yard", "cy_n"), ("customs_yard", "cy_e"), ("cy_n", "customs_row"),
    ("cy_e", "quay"), ("customs_row", "customs_jog"), ("customs_jog", "sq_se"), ("sq_se", "square_e"),
    ("customs_row", "fh_w"), ("fh_w", "fish_house"), ("fish_house", "fh_ne"), ("fish_house", "fh_se"),
    ("fh_ne", "quay"), ("fh_se", "quay"), ("quay", "basin"), ("customs_row", "cel_stair"),
    ("cel_stair", "cellar"), ("cellar", "cel_low"), ("cel_low", "cel_e"), ("cel_e", "boathouse"),
    ("square_w", "square_e"), ("square_w", "market_row"), ("square_e", "net_passage"), ("square_e", "sq_ne"),
    ("square_e", "bridge_n"), ("bridge_n", "sail_loft"), ("market_row", "chandlers_row"),
    ("forecourt", "a_south"), ("a_south", "market"), ("market", "a_east"), ("a_east", "chandlers_row"),
    ("market", "a_loft"), ("a_loft", "chandlers_row"), ("market", "a_north"), ("a_north", "chandlery"),
    ("chandlers_row", "sail_w"), ("sail_w", "sail_loft"), ("chandlers_row", "sm_w"), ("sm_w", "sailmaker"),
    ("sailmaker", "sail_well"), ("sail_well", "sail_loft"), ("sailmaker", "sm_e"), ("sm_e", "keepers_lane"),
    ("chandlers_row", "ch_s"), ("ch_s", "chandlery"), ("chandlery", "master_w"), ("master_w", "master"),
    ("master", "master_e"), ("master_e", "keepers_yard"), ("keepers_yard", "ky_s"), ("ky_s", "keepers_lane"),
    ("keepers_yard", "b_north"), ("b_north", "boathouse"), ("keepers_lane", "keepers_jog"),
    ("keepers_jog", "sq_ne"), ("keepers_lane", "net_bend"), ("net_bend", "net_passage"), ("net_bend", "b_west"),
    ("b_west", "boathouse"), ("basin", "water_gate"), ("water_gate", "boathouse"), ("basin", "sea_door"),
    ("sea_door", "boathouse"), ("cooperage", "coop_fire"), ("fish_house", "fish_fire"), ("market", "market_fire"),
    ("master", "master_fire"),
]

# Houses taller than EAVES: x0, y0, x1, y1 (to the edges of the yards beside them).
TALL_HOUSES = [
    (-608, -1312, 480, -640),  # the customs house
    (-288, -640, 192, -320),   # its gatehouse, over the bridge's south end
    (-576, 352, 192, 1024),    # the sailmaker's house
    (-1664, 0, -800, 864),     # the market hall
    (880, 0, 1696, 864),       # the boathouse
]

# Gable roofs: x0, y0, x1, y1, eaves, rise, ridge axis, gable wall.
ROOFS = [
    (-608, -1312, -245, -640, HIGH_EAVES, 168, "y", "fm_redboard"),
    (-245, -1312, 117, -640, HIGH_EAVES, 200, "y", "ak_plaster"),
    (117, -1312, 480, -640, HIGH_EAVES, 168, "y", "fm_blueboard"),
    (-288, -632, 192, -320, HIGH_EAVES, 150, "y", "fm_redboard"),
    (-576, 352, -192, 1024, HIGH_EAVES, 176, "y", "fm_redboard"),
    (-192, 352, 192, 1024, HIGH_EAVES, 176, "y", "ak_plaster"),
    (-1664, 0, -800, 832, HIGH_EAVES, 232, "y", "fm_bigstone"),
    (880, 0, 1696, 864, HIGH_EAVES, 232, "y", "fm_blueboard"),
    (-1312, -1792, -512, -1200, EAVES, 190, "x", TIMBER),
    (-1696, -1792, -1312, -752, EAVES, 160, "y", TIMBER),
    (-1312, -1184, -832, -752, EAVES, 150, "y", TIMBER),
    (-1696, -752, -832, -224, EAVES, 180, "x", "fm_redboard"),
    (-896, -448, -512, 128, EAVES, 180, "y", "ak_plaster"),
    (-1696, 960, -320, 1520, EAVES, 190, "x", "fm_redboard"),
    (-320, 1088, 576, 1664, EAVES, 210, "x", "ak_plaster"),
    (192, 576, 512, 1024, EAVES, 150, "y", TIMBER),
    (448, -448, 880, -16, EAVES, 170, "x", "fm_blueboard"),
    (448, -16, 880, 416, EAVES, 170, "x", "fm_redboard"),
    (704, -1248, 1184, -448, EAVES, 190, "y", TIMBER),
    (880, -448, 1184, 0, EAVES, 130, "y", "fm_redboard"),
    (736, 480, 880, 1024, EAVES, 70, "y", TIMBER),
]

# Spawns, buy zones, sites.
COVENANT_SPAWNS = [(-296, -1408), (-216, -1456), (-136, -1408), (-56, -1456), (24, -1408)]
WARDEN_SPAWNS = [(-32, 1424), (48, 1360), (128, 1424), (208, 1360), (288, 1424)]
COVENANT_EXITS = ((-544, -1600), (416, -1632))  # to the cooperage, to the customs yard
WARDEN_EXITS = ((-288, 1312), (544, 1472))      # to the chandlery, to the keepers' yard
COVENANT_ZONE = ((-512, -1760, 0), (384, -1312, 128))
WARDEN_ZONE = ((-256, 1152, 0), (512, 1600, 128))
SITE_A = ((-1472, 208, 0), (-1008, 672, 128))
SITE_B = ((1024, 176, ICE), (1536, 688, 112))

# Landmarks.
BRIDGE = (0, 160)  # x of the covered bridge
GALLERY = (-1120, 592, -864, 832)
HULL = (1152, 256, 1408, 704)

# Everything that stands on a floor: corner, opposite corner, height, floor.
LOW, HIGH = P.COVER_CROUCH, P.COVER_STAND
COVER = [
    # The Covenant's half: one block in each room and yard, between its two doors.
    ((-1008, -1512), (-912, -1464), HIGH, 0), ((-1184, -904), (-1088, -840), HIGH, 0),
    ((-1440, -528), (-1312, -496), LOW, 0),
    ((704, -1648), (800, -1552), HIGH, 0), ((640, -1172), (704, -1108), HIGH, 0), ((1024, -848), (1120, -784), HIGH, 0),
    # The customs house: a block in the hall; in the loft one place to stand and one to crouch, toward the bridge.
    ((-48, -976), (48, -928), HIGH, 0), ((256, -1072), (320, -1008), HIGH, UP), ((-56, -1008), (-24, -880), LOW, UP),
    # The square: a block by either door the Covenant come through, one that hides the two east doors from each other,
    # one in the open west half against the view from Chandlers' Row, and a low wall toward the bridge's foot.
    ((-512, -48), (-400, 32), HIGH, 0), ((-256, -320), (-176, -208), HIGH, 0), ((240, -96), (336, -32), HIGH, 0),
    ((320, 104), (448, 200), HIGH, 0), ((-208, -64), (-112, 32), HIGH, 0), ((-240, 240), (-112, 272), LOW, 0),
    # The cellar: two blocks of masonry by turns, so that nobody sees its whole length.
    ((544, -80), (600, 16), HIGH, CELLAR), ((648, 128), (704, 224), HIGH, CELLAR),
    # The way to A: two blocks in the forecourt, against the chart room's door and the square's.
    ((-1376, -96), (-1280, -32), HIGH, 0), ((-1056, -224), (-960, -160), HIGH, 0),
    # Nexus A: a block against the south door, one by the hearth, a low wall for the post-plant; the gallery's parapet
    # is a Warden's second angle on the south door.
    ((-1184, 240), (-1088, 304), HIGH, 0), ((-1456, 416), (-1392, 512), HIGH, 0), ((-1376, 240), (-1248, 272), LOW, 0),
    ((-1120, 592), (-864, 616), LOW, UP), ((-1120, 616), (-1096, 704), LOW, UP),
    ((-656, 176), (-624, 304), LOW, 0), ((-800, 848), (-736, 912), HIGH, 0),
    # The B lane: high and low by turns along the quay; the crane's foot, a perch over the basin (skill route).
    ((1184, -1184), (1280, -1120), HIGH, 0), ((1424, -1280), (1520, -1232), HIGH, 0),
    ((1248, -720), (1376, -688), LOW, 0),
    ((1184, -512), (1376, -416), HIGH, 0), ((1296, -144), (1392, -96), HIGH, ICE), ((576, 408), (640, 472), HIGH, 0),
    # Nexus B: the ship's bulwarks and the housing of her mast on deck, a block on each walkway and two on the ice.
    ((1152, 256), (1176, 400), LOW, 0), ((1152, 528), (1176, 704), LOW, 0), ((1384, 256), (1408, 448), LOW, 0),
    ((1384, 576), (1408, 704), LOW, 0), ((1232, 392), (1328, 448), HIGH, 0), ((1600, 384), (1664, 448), HIGH, 0),
    ((1200, 768), (1296, 832), HIGH, 0), ((928, 352), (992, 448), HIGH, ICE), ((1424, 160), (1488, 256), HIGH, ICE),
    # The Wardens' half.
    ((-480, 1024), (-416, 1120), HIGH, 0), ((-832, 1184), (-704, 1216), LOW, 0), ((-64, 608), (32, 672), HIGH, 0),
    ((-336, 768), (-208, 800), LOW, 0), ((-304, 704), (-240, 800), HIGH, UP), ((96, 528), (160, 592), HIGH, UP),
    ((752, 1344), (848, 1408), HIGH, 0), ((640, 720), (736, 784), HIGH, 0),
]
# Piers: middle, size, floor, top.
PIERS = [
    *(((x, y), (56, 56), 0, 160) for x in (-160, 160) for y in (-1088, -800)),    # the customs hall
    *(((x, y), (64, 64), 0, 352) for x, y in ((-1480, 176), (-1480, 660), (-1000, 176))),  # the market hall
    ((-1088, 624), (56, 56), 0, 160),                                              # its gallery
    ((1528, -912), (208, 64), 0, EAVES),                                          # bends the long view down the quay
]

# info_nav_hint rows (kind, team, x, y[, z]).
HINTS = [
    # Nexus A: plants, Warden holds, Covenant post-plants, retakes.
    (P.PLANT, P.BOTH, -1248, 440), (P.PLANT, P.BOTH, -1392, 300), (P.PLANT, P.BOTH, -1104, 560),
    (P.COVER, P.WARDENS, -1570, 720), (P.COVER, P.WARDENS, -960, 500), (P.COVER, P.WARDENS, -1000, 700, UP),
    (P.COVER, P.WARDENS, -1584, 180),
    (P.COVER, P.COVENANT, -1080, 140), (P.COVER, P.COVENANT, -1424, 130),
    (P.RETAKE, P.WARDENS, -992, 1000), (P.RETAKE, P.WARDENS, -690, 500),
    # Nexus B: plants on the deck and on the ice, holds, post-plants, retakes.
    (P.PLANT, P.BOTH, 1210, 470, 0), (P.PLANT, P.BOTH, 1350, 400, 0), (P.PLANT, P.BOTH, 1090, 300, ICE),
    (P.COVER, P.WARDENS, 1600, 640, 0), (P.COVER, P.WARDENS, 1110, 796, 0), (P.COVER, P.WARDENS, 924, 150, 0),
    (P.COVER, P.WARDENS, 1330, 660, 0),
    (P.COVER, P.COVENANT, 1456, 288, ICE), (P.COVER, P.COVENANT, 960, 320, ICE),
    (P.RETAKE, P.WARDENS, 1072, 960), (P.RETAKE, P.WARDENS, 660, 420),
    # Chokes: the square under the bridge (contested), the market's south door, the water gate, the bridge.
    (P.CHOKE, P.BOTH, 80, -40), (P.CHOKE, P.BOTH, -1072, -40), (P.CHOKE, P.BOTH, 1360, -60, ICE),
    # Sniper spots: the quay's south end, the bridge.
    (P.SNIPER, P.BOTH, 1250, -1400), (P.SNIPER, P.BOTH, 80, 320, UP),
]


def negative_space() -> NegativeSpace:
    """The playable rooms and yards (what players walk in and the tools measure)."""
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture=SKY, filler="fm_stone")
    for name, mins, maxs, skin, sky in ROOMS:
        floor, wall, ceil = SKINS[skin]
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=TIMBER if sky else ceil, sky=sky)
    ns.check_connections(CONNECTIONS)
    return ns


def _add_sky(ns: NegativeSpace) -> None:
    """The air above the town."""
    for a in ns.air:
        a.sky = False
    for i, (mins, maxs, wall) in enumerate(_sky_cells()):
        ns.add(f"sky_{i}", mins, maxs, floor=SKY if wall == SKY else "fm_snow", wall=wall, sky=True)


def _sky_cells() -> list[tuple[tuple, tuple, str]]:
    """The town cut into boxes from the eaves to the sky: over a tall house they start at HIGH_EAVES."""
    x0, y0, x1, y1 = TOWN
    xs = sorted({x0, x0 + RING, x1 - RING, x1, *(v for h in TALL_HOUSES for v in (h[0], h[2]))})
    ys = sorted({y0, y0 + RING, y1 - RING, y1, *(v for h in TALL_HOUSES for v in (h[1], h[3]))})

    def kind(i: int, j: int) -> tuple[int, str]:
        cx, cy = (xs[i] + xs[i + 1]) / 2, (ys[j] + ys[j + 1]) / 2
        if not (x0 + RING < cx < x1 - RING and y0 + RING < cy < y1 - RING):
            return EAVES, SKY
        tall = any(h[0] < cx < h[2] and h[1] < cy < h[3] for h in TALL_HOUSES)
        return (HIGH_EAVES if tall else EAVES), TIMBER
    out = []
    for j in range(len(ys) - 1):
        i = 0
        while i < len(xs) - 1:
            end = i + 1
            while end < len(xs) - 1 and kind(end, j) == kind(i, j):
                end += 1
            bottom, wall = kind(i, j)
            out.append(((xs[i], ys[j], bottom), (xs[end], ys[j + 1], SKY_Z), wall))
            i = end
    return out


# ---- Small parts ----

def _deck(mins: Sequence[float], maxs: Sequence[float]) -> P.Prefab:
    """A boarded floor on timbers: the structural walk surfaces."""
    return P.slab(mins, maxs, WOOD)


def _strut(a: Sequence[float], b: Sequence[float], width: float, texture: TexSpec) -> Brush:
    """A square bar from point a to point b, in any direction (spars, ropes, ribs, bulwarks)."""
    h = width / 2
    dx, dy, dz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
    flat = math.hypot(dx, dy)
    if abs(dz) >= flat:
        offs = [(-h, -h, 0), (h, -h, 0), (h, h, 0), (-h, h, 0)]
    else:
        px, py = -dy / flat * h, dx / flat * h
        offs = [(px, py, -h), (-px, -py, -h), (-px, -py, h), (px, py, h)]
    return P.solid_between([tuple(a[i] + o[i] for i in range(3)) for o in offs],
                           [tuple(b[i] + o[i] for i in range(3)) for o in offs], texture)


def _step(x0: float, y0: float, x1: float, y1: float, high: float, lips: str = "") -> P.Prefab:
    """A block of a climb; the sides a player jumps up at (``lips``) wear the skill trim."""
    trim = {side: P.SKILL_TRIM for side in ("+x", "-x", "+y", "-y") if side in lips}
    return P.block((x0, y0, 0), (x1, y1, high), {"top": "fm_deck", **trim, "all": "fm_stone"})


def _bulwark(a: Sequence[float], b: Sequence[float], z0: float, z1: float, thick: float, texture: TexSpec) -> Brush:
    """An upright board wall from a to b (x, y) in any direction."""
    length = math.hypot(b[0] - a[0], b[1] - a[1])
    nx, ny = -(b[1] - a[1]) / length * thick / 2, (b[0] - a[0]) / length * thick / 2
    poly = [(a[0] + nx, a[1] + ny), (a[0] - nx, a[1] - ny), (b[0] - nx, b[1] - ny), (b[0] + nx, b[1] + ny)]
    return P.solid_between([(x, y, z0) for x, y in poly], [(x, y, z1) for x, y in poly], texture)


# ---- House fronts and roofs ----

BOARD = 5  # the white boards of a house front stand this far off the wall (ghosts: nobody snags on them)

# The house fronts round the streets and yards: the room and its corner boards.
FRONTS = [("cove", TIMBER), ("customs_yard", TIMBER), ("coopers_row", TRIM), ("coopers_jog", TRIM),
          ("customs_row", TRIM),
          ("customs_jog", TRIM), ("quay", TRIM), ("square_w", TRIM), ("square_e", TRIM), ("market_row", TIMBER),
          ("chandlers_row", TIMBER), ("forecourt", TRIM), ("keepers_jog", TRIM), ("keepers_lane", TRIM),
          ("keepers_yard", TIMBER)]


def _front_run(run: D.Run, post: str) -> P.Prefab:
    """Corner boards, eaves board and icicles of one free stretch of house front."""
    out = P.Prefab()
    a, b = run.point(run.lo, 0), run.point(run.hi, 0)
    f = P.Frame(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, 0), run.facing)
    half = run.length / 2
    for t in (-half + 8, half - 8):
        out.ghost.append(f.box(0, BOARD, t - 8, t + 8, 0, EAVES - 16, post))
    out.ghost.append(f.box(0, BOARD + 3, -half, half, EAVES - 16, EAVES, post))
    out += P.ivy(f.pt(4, 0, EAVES - 16), run.facing, run.length, 40, "{fm_icicle")
    return out


def _timbering(run: D.Run) -> P.Prefab:
    """Half-timbering on a plastered front: posts every 130 or so, two rails, a brace in every other field."""
    a, b = run.point(run.lo, 0), run.point(run.hi, 0)
    f = P.Frame(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, 0), run.facing)
    n = max(1, round(run.length / 130))
    half, field = run.length / 2, run.length / n
    out = [f.box(0, 4, -half, half, z, z + 10, TIMBER) for z in (104, 246)]
    for i in range(n):
        t = -half + i * field
        if i:
            out.append(f.box(0, 4, t - 5, t + 5, 114, 246, TIMBER))
        lean = (t + 6, t + field - 6) if i % 2 else (t + field - 6, t + 6)
        out.append(
            f.prism_s([(lean[0] - 5, 114), (lean[0] + 5, 114), (lean[1] + 5, 160), (lean[1] - 5, 160)], 0, 3, TIMBER))
    return P.Prefab(ghost=out)


def _lit_window(x: float, y: float, z: float, facing: str, frame: str) -> P.Prefab:
    """A lit window 48 x 96 in a wooden frame with snow on its sill."""
    f = P.Frame((x, y, z), facing)
    out = P.hanging((x, y, z), facing, "fm_window", 96, back=frame)
    out.ghost += [f.box(0, 1.5, -33, 33, -8, 105, frame),
                  f.box(0, 12, -36, 36, -8, 3, {"top": "fm_snow", "all": frame})]
    return out


def _house_fronts(ns: NegativeSpace) -> list[P.Prefab]:
    """The fronts round the streets: boards, icicles, and lit windows above head height where no fire or sign hangs."""
    out = []
    taken = [at[:2] for at, *_ in (*AMBER_STREETS, *BLUE_STREETS, *PLAQUES, *BANNERS)]
    for name, post in FRONTS:
        room = ns.get(name)
        plaster = isinstance(room.wall, Walls) and room.wall.field == "ak_plaster"
        for run in D.wall_runs(ns, name, EAVES - 100, EAVES):
            out.append(_front_run(run, post))
            if plaster and run.length >= 96:
                out.append(_timbering(run))
        for run in D.wall_runs(ns, name, 112, 224, 112):
            n = max(1, round(run.length / 260))
            for i in range(n):
                at = run.point(round(run.lo + run.length * (i + 0.5) / n), 120)
                if all(math.dist(at[:2], t) > 72 for t in taken):
                    out.append(_lit_window(*at, run.facing, post))
    return out


def _roofs() -> P.Prefab:
    """Snowed-in gable roofs over every house, some swept bare to the shingles."""
    out = P.Prefab()
    for i, (x0, y0, x1, y1, z, rise, ridge, gable) in enumerate(ROOFS):
        top = "fm_shingle" if i % 4 == 2 else "fm_snow"
        out += P.gable_roof((x0, y0, z), (x1, y1, z + rise), ridge, {"top": top, "bottom": TIMBER, "all": "fm_shingle"},
                            gable,
                            16)
    return out


def _lighthouse(x: float, y: float) -> P.Prefab:
    """The lighthouse behind the harbour wall: over the roofs it shows from every yard which way is east."""
    out, z, r = P.Prefab(), EAVES, 84.0
    for i in range(3):
        out.detail.append(P.frustum(x, y, z, z + 92, r, r - 8, "ak_plaster" if i % 2 else "fm_redboard", 12))
        z, r = z + 92, r - 8
    out.detail += [prism((x, y), 74, 12, z, z + 10, TRIM), P.frustum(x, y, z + 10, z + 62, 38, 38, "ak_window", 8),
                   P.frustum(x, y, z + 62, z + 104, 52, 4, "ef_bronze", 8)]
    out.entities.append(point_entity("env_glow", (x, y, z + 36), model="sprites/glow_soft", rendercolor=(255, 210, 140),
                                     scale=3.2, renderamt=220))
    return out


# ---- Areas ----

def _bridge() -> P.Prefab:
    """The covered bridge, z 176, from the customs loft to the sail loft; a gap in its west parapet to drop through."""
    x0, x1 = BRIDGE
    cx, y0, y1 = (x0 + x1) / 2, -320, 352
    board = {"top": "fm_deck", "all": "fm_redboard"}
    out = P.Prefab(world=[
        box((x0, y0, 160), (x1, y1, UP), WOOD),
        box((x1 - 8, y0, UP), (x1, y1, UP + 40), board),
        box((x0, y0, UP), (x0 + 8, 24, UP + 40), board),
        box((x0, 120, UP), (x0 + 8, y1, UP + 40), board)],
        ghost=[box((x0 - 2, 24, 170), (x0 + 14, 120, UP + 1), P.SKILL_TRIM)])
    for x in (x0, x1 - 8):
        out += P.block((x, y0, 284), (x + 8, y1, 304), TIMBER)
        out.ghost += [box((x - 2, y - 6, UP - 24), (x + 10, y + 6, 304), TIMBER) for y in range(y0 + 8, y1, 164)]
    out += P.gable_roof((x0 - 8, y0, 304), (x1 + 8, y1, 408), "y", ROOF_SNOW, "fm_redboard", 20)
    for y in (-160, 128):
        out += P.block((x0 + 8, y, 0), (x1 - 8, y + 48, 160), "fm_bigstone")
    for y, width in ((-240, 160), (8, 240), (264, 176)):
        out += P.arch((cx, y, 0), "y", width, 160 - P.arch_rise(width, "flat"), 160, 144, "flat", "fm_bigstone",
                      "fm_stone")
    for x, facing in ((x0, "-x"), (x1, "+x")):
        out += P.merge(P.ivy((x, y, 160), facing, 128, 28, "{fm_icicle") for y in (-250, -90, 180, 280))
    return out


def _climbs() -> P.Prefab:
    """The skill routes over blocks of 56, 96 and 152: in Coopers' Row up to the customs loft's hatch, in the market up
    to its gallery, on the quay up to the crane's foot."""
    return P.merge([
        _step(-672, -672, -608, -608, 56, "+y-x"), _step(-672, -736, -608, -672, 96),
        _step(-672, -800, -608, -736, 152),
        _step(-1312, 528, -1248, 592, 56, "-x-y"), _step(-1248, 528, -1184, 592, 96),
        _step(-1184, 528, -1120, 592, 152),
        _step(1376, -496, 1440, -432, 56, "+x")])


def _stairs_and_floors() -> P.Prefab:
    """The stairs, and the floors that are not the bottom of a room."""
    x0, y0, x1, y1 = GALLERY
    return P.merge([
        P.stair_flight((-480, -768, 0), "+x", 128, UP, WOOD), P.railing((-432, -836, UP), (-216, -836, UP), TIMBER),
        P.stair_flight((64, 928, 0), "-x", 128, UP, WOOD), P.railing((-200, 860, UP), (16, 860, UP), TIMBER),
        P.stair_flight((624, -184, CELLAR), "-y", 160, -CELLAR, "stone_floor1"),
        P.stair_flight((728, 312, CELLAR), "+x", 144, 112, "stone_floor1"),
        _deck((x0, y0, 160), (x1, y1, UP)), P.stair_flight((x0 - 264, 768, 0), "+x", 128, UP, WOOD),
        _deck((-800, 640, 160), (-576, 768, UP)),
        *(P.railing((-800, y, UP), (-576, y, UP), TIMBER) for y in (644, 764)),
        # The basin: down to the ice, and the landing stage to the sea door.
        P.stair_flight((1360, -288, ICE), "-y", 288, -ICE, "fm_deck"), _deck((1504, -384, ICE), (1632, 0, 0)),
        # The boathouse: walkways round the ice, stairs up from it, one onto the ship.
        _deck((896, 704, ICE), (1664, 832, 0)), _deck((896, 64, ICE), (960, 224, 0)),
        _deck((1536, 64, ICE), (1664, 704, 0)),
        _deck((1408, 448, ICE), (1536, 704, 0)), P.stair_flight((960, 608, ICE), "+y", 128, -ICE, WOOD),
        P.stair_flight((1056, 144, ICE), "-x", 160, -ICE, WOOD),
        P.stair_flight((1056, 464, ICE), "+x", 128, -ICE, WOOD)])


def _icebound_ship() -> P.Prefab:
    """The ship frozen into the boathouse: her deck (z 0) is Nexus B's high ground, 64 above the ice. The mast with the
    set sail and the dragon's head at the bow hang over everybody's heads."""
    x0, y0, x1, y1 = HULL
    cx, tip = (x0 + x1) / 2, y0 - 80
    bow = [(x0, y0), (cx, tip), (x1, y0)]
    out = P.Prefab(world=[box((x0, y0, ICE), (x1, y1, 0), "fm_deck"),
                          P.solid_between([(x, y, ICE) for x, y in bow], [(x, y, 0) for x, y in bow], "fm_deck")])
    outline = [(x0, y1), (x0, y0), (cx, tip), (x1, y0), (x1, y1)]
    for z, out_by, colour in ((-52, 3, TIMBER), (-34, 6, "fm_redboard"), (-16, 9, TIMBER)):
        out.ghost += [_bulwark(a, b, z, z + 14, 2 * out_by, colour) for a, b in zip(outline, outline[1:])]
    neck = [(cx, tip + 6, ICE), (cx, tip - 12, 30), (cx, tip - 26, 92), (cx, tip - 14, 142), (cx, tip + 6, 176),
            (cx, tip - 8, 204)]
    out.ghost += [_strut(a, b, w, TIMBER if i < 3 else "ef_bronze")
                  for i, (a, b, w) in enumerate(zip(neck, neck[1:], (26, 26, 24, 21, 20)))]
    out.ghost += [_strut((cx, tip - 2, 208), (cx, tip - 52, 192), 24, "ef_bronze"),
                  _strut((cx, tip - 6, 190), (cx, tip - 44, 174), 11, "ef_bronze"),
                  *(_strut((cx + 7 * e, tip + 4, 212), (cx + 12 * e, tip + 30, 236), 7, "ef_bronze") for e in (1, -1)),
                  box((cx - 13, tip - 30, 204), (cx + 13, tip - 22, 211), "ak_window")]
    my = 420
    out.detail += [prism((cx, my), 12, 8, HIGH, 352, "wood_beam1"),
                   _strut((cx - 118, my, 300), (cx + 118, my, 300), 14, "wood_beam1")]
    for y, facing in ((my - 13, "-y"), (my + 13, "+y")):
        out += P.hanging((cx, y, 132), facing, "fm_sail", 160, back="fm_canvas")
    return out


def _doors(ns: NegativeSpace) -> P.Prefab:
    """Every passage through a wall: a shallow arch in a stone or a timber frame."""
    stone, timber = ("fm_stone", TRIM), ("fm_timber", "wood_beam1")
    return P.merge(D.passage(ns, name, "y" if name in DOORS_NORTH_SOUTH else "x",
                             *(stone if skin == "stone_door" else timber))
                   for name, _, _, skin, _ in ROOMS if skin in ("door", "stone_door"))


# ---- Rooms' architecture, light, gameplay ----

STREETS = D.Style(border="fm_snow", border_width=40)
PANELLED = D.Style(TRIM, 16, "fm_column", TRIM, border=TRIM)
TIMBERED = D.Style(TIMBER, 12, beams=TIMBER, beam_every=144, beam_size=16, border="wood_beam1", border_width=16)
STYLES = {
    **{name: STREETS for name, *_, sky in ROOMS if sky and name not in ("quay", "basin")},
    "cooperage": TIMBERED, "ropewalk": TIMBERED, "chart": PANELLED, "ledger": D.Style(TIMBER, 12), "customs": TIMBERED,
    "customs_loft": TIMBERED, "fish_house": TIMBERED, "market": dataclasses.replace(PANELLED, cornice_size=20),
    "boathouse": D.Style(TIMBER, 16, "wood_beam1", TIMBER, beams=TIMBER, beam_every=192), "net_passage": TIMBERED,
    "net_bend": TIMBERED, "sailmaker": TIMBERED, "sail_loft": TIMBERED, "chandlery": PANELLED, "master": PANELLED,
}


def _rooms(ns: NegativeSpace) -> P.Prefab:
    """Every room's own architecture, hearths where a wall is thick enough, the harbour's sails in the market."""
    out = P.merge(D.dress(ns, room, style) for room, style in STYLES.items())
    a = ns.get("cellar")
    out += P.vault_ribs(a.mins, a.maxs, "x", 176, 20, 40, 16, "fm_stone")
    for name, facing in (("coop_fire", "+y"), ("fish_fire", "+x"), ("market_fire", "+x"), ("master_fire", "-y")):
        out += P.hearth(ns.get(name), facing, 180, "fm_stone", TRIM)
    out += P.merge(P.hanging(at, facing, "fm_sail", 176, TIMBER) for at, facing in (
        ((-1632, 240, 152), "+x"), ((-1632, 640, 152), "+x"), ((-1344, 64, 152), "+y"), ((-1300, 832, 200), "-y")))
    return out


# Colour of the fill light of the roofed rooms; the others get the cosy default.
FILL_COLOURS = {
    "boathouse": ICE_FILL, "water_gate": ICE_FILL, "cellar": ICE_FILL, "cel_stair": ICE_FILL, "cel_low": ICE_FILL,
    "cel_e": ICE_FILL, "sea_door": ICE_FILL, "fish_house": L.NEUTRAL, "master": L.NEUTRAL}

# Rooms that want more or less of it: dark floors and stairs up, doors next to the bright boathouse down.
FILL_LIFT = {
    "chart": 1.4, "sailmaker": 1.3, "sail_well": 2.0, "a_north": 2.2, "bridge_s": 1.3, "bridge_n": 1.3,
    "square_w": 1.3, "square_e": 1.4, "forecourt": 1.2, "boathouse": 1.15, "master": 0.9, "a_loft": 0.6,
    "sail_w": 0.6, "a_south": 0.8, "market_row": 1.15, "keepers_yard": 0.4,
    "net_bend": 0.75, "b_west": 0.4, "b_north": 0.4, "water_gate": 0.4, "sea_door": 0.4}

# Rooms filled only where the quay's bend and the loft stair leave the grid free.
FILL_AREAS = {"quay": ((1184, -1760, 0), (1392, -384, EAVES)), "sailmaker": ((-512, 608, 0), (192, 864, 160))}


def _fill_recipe(a: AirBox) -> L.Recipe:
    """How strong the fill of an air box is: the smaller and lower the room, the less it needs."""
    if a.sky:
        recipe = STREET
    elif max(a.maxs[0] - a.mins[0], a.maxs[1] - a.mins[1]) <= 224:
        recipe = PASSAGE
    else:
        recipe = LOW_ROOM if a.maxs[2] - a.mins[2] <= 224 else INDOOR
    lift = FILL_LIFT.get(a.name, 1.0)
    return dataclasses.replace(recipe, fill=L.Fixture(round(recipe.fill.value * lift), recipe.fill.wait))


def _lights(m: MapFile, ns: NegativeSpace) -> None:
    """Sun, sky and fog; an even fill in every roofed room, amber in the houses, ice blue in the boathouse and the
    cellar; a soft lift in the streets, whose snow the low sun does not reach."""
    L.apply(m, OUTDOOR, (0, -200, 260))
    L.map_params(m, OUTDOOR, (0, -200, 128), SKY)
    for a in ns.air:
        if a.name.endswith("_fire"):
            continue
        mins, maxs = FILL_AREAS.get(a.name, (a.mins, a.maxs))
        L.fill_lights(m, mins, maxs, _fill_recipe(a), DAWN if a.sky else FILL_COLOURS.get(a.name, COSY))
    L.site_light(m, (-1240, 440, 0), "A", INDOOR)
    L.site_light(m, (1280, 432, 0), "B", INDOOR)


PLAQUES = [((-1200, 64, 72), "+y", "A"), ((-920, 0, 72), "-y", "A"), ((-800, 390, 72), "+x", "A"),
           ((1000, 832, 72), "-y", "B"),
           ((896, 260, 40), "+x", "B"), ((448, 60, 72), "-x", "B")]
BANNERS = [((x, -1312, 136), "-y", "covenant") for x in (-320, -64, 192)] + [
    ((x, 1600, 96), "-y", "wardens") for x in (-108, 364)]

# The fires on the walls: point on the wall, direction it faces, a great one or not. Amber leads to A, blue to B.
AMBER_STREETS = [
    ((-64, -1760, 144), "+y", True), ((384, -1424, 136), "-x", False), ((-512, -1408, 136), "+x", False),
    ((-832, -1000, 136), "+x", False), ((-832, -620, 136), "+x", False), ((-448, -640, 136), "+y", False),
    ((-512, -180, 144), "+x", True), ((-430, 352, 144), "-y", True), ((-90, -320, 136), "+y", False),
    ((-656, 128, 136), "+y", False), ((-576, 528, 144), "-x", True), ((-576, 912, 136), "-x", False),
    ((-1500, 0, 136), "-y", False), ((-896, -112, 144), "-x", True), ((-1240, -224, 136), "+y", False),
]
BLUE_STREETS = [
    ((448, -1392, 144), "+x", True), ((900, -1248, 136), "-y", False), ((480, -1072, 136), "+x", False),
    ((704, -760, 136), "-x", False), ((336, -640, 136), "+y", False), ((1184, -1400, 144), "+x", True),
    ((1632, -1480, 136), "-x", False), ((1632, -1100, 136), "-x", False), ((1632, -620, 144), "-x", True),
    ((1184, -192, 80), "+x", True), ((1632, -150, 136), "-x", False), ((448, 250, 144), "-x", True),
    ((448, -240, 136), "-x", False), ((1280, 1312, 136), "-x", False), ((860, 1600, 144), "-y", True),
    ((736, 640, 136), "-x", False), ((352, 576, 136), "-y", False),
]
AMBER_FIRES = [
    ((-1280, -1504, 144), "+x", True), ((-720, -1760, 128), "+y", False), ((-944, -1248, 128), "-y", False),
    ((-1344, -960, 128), "+x", False), ((-1120, -408, 128), "-x", False), ((-1632, -512, 128), "+x", False),
    ((-976, -672, 116), "+y", False), ((0, -1184, 120), "+y", False), ((-544, -1104, 120), "+x", False),
    ((-64, -1184, 304), "+y", False), ((416, -944, 304), "-x", False), ((-864, 240, 144), "-x", True),
    ((-1520, 64, 144), "+y", True), ((-1632, 740, 136), "+x", False), ((-864, 704, 304), "-x", False),
    ((-1496, 832, 144), "-y", True), ((-256, 1504, 128), "+x", False), ((512, 1264, 128), "-x", False),
    ((-128, 1152, 128), "+y", False), ((384, 1152, 128), "+y", False), ((-1120, 1250, 128), "+x", False),
    ((-720, 1472, 128), "-y", False), ((-300, 608, 120), "+y", False), ((192, 688, 120), "-x", False),
    ((-400, 992, 120), "-y", False), ((-512, 560, 304), "+x", False), ((-100, 992, 304), "-y", False),
]
BLUE_FIRES = [
    ((832, -600, 128), "+x", False), ((976, -1120, 128), "+y", False), ((624, -448, 104), "+y", False),
    ((544, 112, -76), "+x", False), ((704, -60, -76), "-x", False), ((832, 384, -20), "-y", False),
    ((592, -128, 120), "+y", False), ((736, 380, 120), "-x", False), ((816, 224, 120), "-y", False),
    ((352, 896, 112), "-y", False), ((896, 496, 80), "+x", True), ((1136, 64, 80), "+y", True),
    ((1664, 192, 144), "-x", True), ((1664, 580, 144), "-x", True), ((1360, 832, 144), "-y", True),
    ((1100, 832, 136), "-y", False),
]


def _fires() -> P.Prefab:
    """The torches, and lanterns under the bridge and on it, where no wall is near."""
    lanterns = [P.hanging_lantern((80, y, z), 28, INDOOR, glass="ak_window")
                for y, z in ((8, 160), (-160, 304), (190, 304))]
    return D.fires(AMBER_STREETS, OUTDOOR, L.TORCH) + D.fires(BLUE_STREETS, OUTDOOR, L.WITCH_FIRE) + \
        D.fires(AMBER_FIRES, INDOOR, L.TORCH) + D.fires(BLUE_FIRES, INDOOR, L.WITCH_FIRE) + P.merge(lanterns)


def _gameplay() -> P.Prefab:
    """Spawns, buy zones, the two Nexuses, the bots' hints, the signs."""
    return P.merge([P.spawns("covenant", COVENANT_SPAWNS, COVENANT_EXITS), P.buy_zone(*COVENANT_ZONE, "covenant"),
                    P.spawns("wardens", WARDEN_SPAWNS, WARDEN_EXITS), P.buy_zone(*WARDEN_ZONE, "wardens"),
                    P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"), P.sandbox_start((-330, 60, 0), 270), P.hints(HINTS),
                    P.floor_inlay((-1240, 408, 0), "fm_medal", 256, "+y", TRIM, disc=True),
                    P.floor_marker((-1240, 408, 1), "A", 112), P.floor_marker((1090, 330, ICE), "B"),
                    P.floor_marker((1280, 328, 0), "B", 112),
                    *(P.plaque(*row) for row in PLAQUES), *(P.banner(*row) for row in BANNERS)])


def build() -> MapFile:
    """The whole map. The rooms are dressed on the playable space alone, so the sky above cannot change them."""
    m = MapFile(TITLE)
    ns = negative_space()
    built = negative_space()
    _add_sky(built)
    m.world(built.build())
    P.merge([*(P.cover(a, b, h, SKIN, z) for a, b, h, z in COVER),
             *(P.pier(at, size, z0, z1, SKIN) for at, size, z0, z1 in PIERS),
             _gameplay(), _stairs_and_floors(), _climbs(), _doors(ns), _bridge(), _icebound_ship(), _rooms(ns),
             *_house_fronts(ns), _roofs(), _lighthouse(1960, 640), _fires()]).place(m)
    _lights(m, ns)
    return m
