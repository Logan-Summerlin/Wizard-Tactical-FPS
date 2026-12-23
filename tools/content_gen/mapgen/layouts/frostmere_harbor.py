"""frostmere_harbor: Frostmere Harbor, a frozen port at dawn under an aurora (pre-alpha map).

Brief: docs/design/maps-prealpha.md section 6; sizes and timings PREALPHA_PLAN §4.2; rules P1-P49
docs/design/map-design-principles.md. Half outdoors: a snowed-in market square between red and blue timber houses,
the market hall in the west (Nexus A, warm), a ship frozen into the boathouse in the east (Nexus B, cool).

Plan (+X east, +Y north; one character is 36 u wide, one row 80 u; ``=`` is a passage through a wall)::

    1560                                         [                   ]==[                 ]
    1480                                         [                   ]==[                 ]
    1400                 [                    ]==[  HARBOUR-MASTER   ]==[                 ]
    1320                 [                    ]==[      Wardens      ]  [  KEEPERS' YARD  ]
    1240                 [     CHANDLERY      ]==[                   ]  [                 ]
    1160                 [                    ]  [                   ]  [                 ]
    1080                 [                    ]                         [                 ]
    1000                  =====   =====                                 ====       ======
     920                  =====   [    ]  [                 ]         [    ]       ======
     840                  =====   [    ]==[    SAILMAKER    ][       ][    ]       ======
     760   [                   ]  [    ]==[ loft +176 above ]         [KEEP]     [                   ]
     680   [                   ]  [CHND]  [                 ]         [ ERS]     [                   ]
     600   [    MARKET HALL    ]  [ROW ]                              [LANE]     [     BOATHOUSE     ]
     520   [      NEXUS A      ]==[    ]                     [       ][    ]     [      NEXUS B      ]
     440   [    hearth (w),    ]==[    ]                     [       ]  [  ]     [  ship's deck 0,   ]
     360   [ gallery +176 (ne) ]  [    ]                      =====    [[  ]][  ][      ice -64      ]
     280   [                   ]  [ MKT  ][            ][          ]   [[  ]][  ][                   ]
     200   [                   ]  [ ROW  ][            ][          ]   [ICE][   ][                   ]
     120   [                   ]          [            ][          ]   [CEL][   ][                   ]
      40               ======             [   SQUARE   ][ (bridge  ]   [LAR]              [      ] ==
     -40   [                  ]           [  fountain  ][  +176)   ][ NETS ]             [          ]
    -120   [    FORECOURT     ]           [            ][          ][      ]             [  BASIN   ]
    -200   [                  ]           [            ][          ]   [  ]              [ ice -64  ]
    -280   =====                          [            ][          ]   [  ]              [          ]
    -360   [            ]                  =====              =====    [  ]              [          ]
    -440   [   CHART    ]                  =====              =====    [  ]              [          ]
    -520   [    ROOM    ]        [    ][       ]             [      ][    ]    [      ]==[          ]
    -600   [            ][LEDGR ][    ][       ]             [      ][    ]    [      ]==[          ]
    -680   [            ]        [    ]                              [    ]    [      ]  [          ]
    -760           [     ]       [COOP]  [                        ]  [ CUS]    [ FISH ]  [          ]
    -840           [     ]       [ERS ]  [      CUSTOMS HOUSE     ]==[TOMS]    [HOUSE ]  [          ]
    -920           [ROPE ]       [ROW ]==[    loft +176 above:    ]==[ ROW]    [      ]  [          ]
   -1000           [WALK ]       [    ]==[    way to the bridge   ]  [    ]====[      ]==[          ]
   -1080           [     ]       [    ]  [                        ]  [    ]====[      ]==[   QUAY   ]
   -1160           [     ]       [    ]  [                        ]  [    ]              [          ]
   -1240            ======        ====                                =====              [          ]
   -1320            [                  ]  [                       ] [                ]   [          ]
   -1400            [                  ]==[                       ] [                ]   [          ]
   -1480            [     COOPERAGE    ]==[         COVE          ] [  CUSTOMS YARD  ]   [          ]
   -1560            [                  ]  [       Covenant        ]=[                ]===[          ]
   -1640            [                  ]  [                       ]=[                ]===[          ]
   -1720            [                  ]  [                       ]=[                ]===[          ]

Callouts: Cove (Covenant spawn, the beached longship), Cooperage, Ropewalk, Chart Room, Ledgers, Forecourt, Coopers'
Row, Customs House (its Loft above), Customs Yard (the whale ribs), Customs Row, Fish House, Quay (Crane, Net Shed),
Basin, Square (Fountain, Bridge), Market Row, Chandlers' Row, Market Hall (Nexus A: Hearth, Counters, Gallery),
Boathouse (Nexus B: Ship, Prow, Stage), Nets, Ice Cellar, Sailmaker (its Loft above), Chandlery, Keepers' Lane and
Yard (the anchor), Harbour-master's Hall (Warden spawn).

Lanes. A main = cooperage -> ropewalk -> chart room -> forecourt -> the hall's south door. B main = customs yard ->
quay -> basin -> the water gate (ice) or the sea door (landing stage); the fish house is the covered way beside the
quay. Mid = Coopers' Row or Customs Row -> the square, then Market Row (A) or the net passage (B). Above mid runs the
high route: customs house stair -> loft -> covered bridge (+176) -> sail loft -> Chandlers' Row -> the gallery of A.
Under it the ice cellar (-176) leads from Customs Row into the boathouse. The Wardens reach A by the chandlery or
Chandlers' Row, B by the keepers' yard or the net passage, mid by the sail loft or the keepers' lane.

Sites. A, the market hall (open, 768 x 768): south door (224), east door (160), the Wardens' north door (192) and the
gallery's loft door. Two crate stacks, the counters and the stair are standing cover; a cask, two crates, two stalls
and barrels are crouch cover. B, the boathouse (tight, 768 x 768): water gate (288, on the ice), sea door (96), the
ice cellar's stair (144), the net passage (160) and the Wardens' north door (224). The ship's hull is the cover: her
deck (0) and the walkways round her are 64 above the ice, four flights lead up; the mast's housing, the bow and cargo
stand on the deck, bulwarks (40) run round it.

Skill routes (each lip marked with ``kit_skill``, P23; margins from movement-metrics.md):

1. Signature, the market climb: the counters in A, 56 (crouch-jump, 6.9 to spare), 96 (a jump of 40, 5.0 to spare),
   152 (crouch-jump), then the gallery (176): behind the Wardens' hold without its stair.
2. The coopers' climb: crates in Coopers' Row, 56 / 96 / 152, into the hatch of the customs loft (176): onto the
   bridge without the stair in the customs house.
3. The bridge gap: a break in the west parapet to drop 176 beside the fountain (no damage: a drop is safe to 210).
4. The crane base on the quay: 56 (crouch-jump), then 96: an off-angle over the quay and the basin.

Set pieces: the beached longship and the ship in the boathouse (serpent heads, shields, sail), the frozen mermaid
fountain, the covered bridge on its arches, the harbour crane with its treadwheel and crate, the hearth of the market
hall, the whale ribs over the way to the quay, the keepers' anchor, the lighthouse and two ice-bound ships in the
harbour (scenery).

Light plan: ``sky_aurora`` with a low rose-gold sun from the north-north-west (where the sky picture glows), a bright
aurora ambient and a soft dawn fill in the streets, which the sun does not reach. Amber fill, lanterns, chandeliers
and hearths in the houses; ice-blue fill and lanterns in the boathouse and the cellar. Minlight 108 keeps the shadow
sides of the streets readable. Snow and ice are blue-grey mid-tones, and fights happen in front of plain boards or
plaster (P34, P49), so both teams read.

The sky is open: the yards end at the eaves (288; 384 beside the five tall houses) and one body of air up to z 768
lies over all roofs. ``negative_space()`` returns the playable rooms and yards only; ``_add_scenery`` joins that air and
the harbour to the built map. The tools that read ``negative_space()`` (plan, light per room, P47 room sizes) thus see
the yards as the rooms they are for players.

Timings, measured by the game's map rules (navmesh paths at 240 u/s): Covenant -> A 13.5 s, -> B 14.5 s, Wardens -> A
7.6 s, -> B 7.9 s, rotation 12.2 s, mid lead 0.9 s (0.75 s bunny-hopping), first contact 7.4 s in the square, 4
engagement areas (3 early), mid detour A 2.3 s, B 1.5 s, longest sightline 2,181 u, navmesh envelope 3,304 x 3,240 u,
spawn sight 0 / 0. Light: floor mean 141, darkest luxel 49, no room over 4:1. 82 textures, 19.4 MB of map data, 6,000
to 34,000 triangles in view at eight measured places.

Bot balance: docs/design/maps-prealpha.md, section 7.

Warnings of map_report that stay, by design: the five openings of the high route count as 112 tall because the yards
of ``negative_space()`` end at the eaves (they are 128); the square is two rooms with an open seam 672 wide under the
bridge, whose piers and arches divide it; the walkways, the stage and the hull in the boathouse are 64 above the ice
(floors reached by flights of steps, not cover: 64 is just over a crouch-jump).
"""

from __future__ import annotations

import dataclasses
import math
from typing import Iterable, NamedTuple, Sequence

from .. import MapFile, NegativeSpace
from .. import dressing as D
from .. import lighting as L
from .. import prefabs as P
from ..brushes import box, prism
from ..geometry import Brush, TexSpec
from ..mapfile import point_entity
from ..negspace import AirBox, Walls
from ..textures import texture_size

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
SEA = -80             # the harbour ice beyond the quay (scenery, behind a clip wall)

# The town: sky over everything inside it, the outermost RING of it with sky on its sides too.
TOWN = (-1728, -1824, 2368, 1696)
RING = 32
ENV_MINS = (-1760, -1856, -256)
ENV_MAXS = (2400, 1728, SKY_Z + 32)

TRIM = "fm_trim"
TIMBER = "fm_timber"
WOOD = {"top": "fm_deck", "all": TIMBER}
ROOF_SNOW = {"top": "fm_snow", "bottom": TIMBER, "all": "fm_shingle"}
BASE = ("fm_base", 64)
FRIEZE = ("fm_frieze", 64)
FOOT = ("fm_stone", 40)

# Light: a low rose-gold sun from the north-north-west, where the sky glows, under a bright aurora.
ICE_BLUE = (140, 190, 255)
ICE_FILL = (172, 204, 255)
DAWN = (255, 214, 190)
COSY = (255, 214, 170)
OUTDOOR = dataclasses.replace(
    L.OVERCAST, name="aurora_dawn", minlight_color=(230, 232, 250),
    sun={"angle": 294, "pitch": -40, "_light": 185, "_color": (255, 190, 150), "_ambient": 580,
         "_ambient_color": (196, 214, 255), "_penumbra": 3},
    fog=((150, 150, 190), 2400, 9000), minlight=108)
INDOOR = dataclasses.replace(L.INDOOR, fill=L.Fixture(245, 0.4), fixtures={
    "lantern": L.Fixture(150, 0.6), "chandelier": L.Fixture(140, 0.55), "torch": L.Fixture(180, 0.6),
    "forge": L.Fixture(200, 0.6), "candles": L.Fixture(120, 0.8), "site": L.Fixture(120, 0.5)})
LOW_ROOM = dataclasses.replace(L.INDOOR, fill=L.Fixture(230, 0.4), fill_spacing=288)      # up to 224 high
PASSAGE = dataclasses.replace(L.INDOOR, fill=L.Fixture(140, 0.5))                          # up to 224 long
STREET = dataclasses.replace(L.INDOOR, fill=L.Fixture(165, 0.45))

# Doors walked through from south to north (the others run east-west).
DOORS_NORTH_SOUTH = ("coop_n", "coop_e", "chart_n", "sq_sw", "sq_se", "sq_ne", "cy_n", "a_south", "a_north", "ch_s",
                     "ky_s", "b_north", "sea_door")

# floor, wall, ceiling of a room.
SKINS: dict[str, tuple[str, str | Walls, str]] = {
    "door": ("fm_cobble", TIMBER, TIMBER),
    "stone_door": ("fm_cobble", "fm_stone", "fm_stone"),
    # Streets and yards: painted boards or plaster on a stone foot.
    "red": ("fm_snow", Walls("fm_redboard", FOOT), SKY),
    "blue": ("fm_snow", Walls("fm_blueboard", FOOT), SKY),
    "plaster": ("fm_cobble", Walls("ak_plaster", FOOT), SKY),
    "stone_yard": ("fm_snow", "fm_bigstone", SKY),
    "work_yard": ("fm_snow", Walls("ak_plaster", ("fm_bigstone", 96)), SKY),
    "quay": ("fm_deck", Walls("fm_redboard", FOOT), SKY),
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
}

# name, mins, maxs, skin, open to the sky.
ROOMS = [
    # --- the Covenant's half ----------------------------------------------------------------
    ("cove", (-512, -1760, 0), (384, -1312, EAVES), "stone_yard", True),
    ("cove_w", (-576, -1696, 0), (-512, -1504, 160), "stone_door", False),
    ("cove_e", (384, -1728, 0), (448, -1536, 160), "stone_door", False),
    ("cooperage", (-1280, -1760, 0), (-576, -1248, 224), "cooperage", False),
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
    ("sea_door", "boathouse"),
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
    (-1312, -1792, -512, -1184, EAVES, 190, "x", TIMBER),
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
BRIDGE = (0, 160)                 # x of the covered bridge
FOUNTAIN = (-150, -16)
CHART_TABLE = (-1390, -510)
NET_SHED = (1392, -980, 1632, -820)
GALLERY = (-1120, 592, -864, 832)
HULL = (1152, 256, 1408, 704)

# info_nav_hint rows (kind, team, x, y[, z]).
HINTS = [
    # Nexus A: plants, Warden holds, Covenant post-plants, retakes.
    (P.PLANT, P.BOTH, -1248, 440), (P.PLANT, P.BOTH, -1392, 300), (P.PLANT, P.BOTH, -1104, 592),
    (P.COVER, P.WARDENS, -1570, 720), (P.COVER, P.WARDENS, -960, 500), (P.COVER, P.WARDENS, -1000, 700, UP),
    (P.COVER, P.WARDENS, -1584, 180),
    (P.COVER, P.COVENANT, -1080, 140), (P.COVER, P.COVENANT, -1424, 130),
    (P.RETAKE, P.WARDENS, -992, 1000), (P.RETAKE, P.WARDENS, -690, 500),
    # Nexus B: plants on the deck and on the ice, holds, post-plants, retakes.
    (P.PLANT, P.BOTH, 1210, 470, 0), (P.PLANT, P.BOTH, 1350, 400, 0), (P.PLANT, P.BOTH, 1090, 300, ICE),
    (P.COVER, P.WARDENS, 1600, 640, 0), (P.COVER, P.WARDENS, 1110, 796, 0), (P.COVER, P.WARDENS, 924, 150, 0),
    (P.COVER, P.WARDENS, 1330, 660, 0),
    (P.COVER, P.COVENANT, 1470, 250, ICE), (P.COVER, P.COVENANT, 960, 320, ICE),
    (P.RETAKE, P.WARDENS, 1072, 960), (P.RETAKE, P.WARDENS, 660, 420),
    # Chokes: the square under the bridge (contested), the market's south door, the water gate, the bridge.
    (P.CHOKE, P.BOTH, 80, -40), (P.CHOKE, P.BOTH, -1072, -40), (P.CHOKE, P.BOTH, 1360, -60, ICE),
    # Sniper spots: the quay's south end, the bridge.
    (P.SNIPER, P.BOTH, 1250, -1400), (P.SNIPER, P.BOTH, 80, 320, UP),
]


def negative_space() -> NegativeSpace:
    """The playable rooms and yards (what players walk in and the tools measure). The open sky over the
    roofs and the frozen harbour are scenery: :func:`_add_scenery` joins them to the built map only."""
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture=SKY, filler="fm_stone")
    for name, mins, maxs, skin, sky in ROOMS:
        floor, wall, ceil = SKINS[skin]
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=TIMBER if sky else ceil, sky=sky)
    ns.check_connections(CONNECTIONS)
    return ns


def _add_scenery(ns: NegativeSpace) -> None:
    """The air above the town and the frozen harbour east of the quay. The yards end at the eaves and open
    into it, so roofs, masts and towers stand against the sky from everywhere."""
    for a in ns.air:
        a.sky = False
    x1, y0, y1 = TOWN[2], TOWN[1] + 2 * RING, TOWN[3] - 2 * RING
    ns.add("harbour_s", (1632, y0, SEA), (x1 - RING, 0, EAVES), floor="fm_ice", wall="rock1")
    ns.add("harbour_n", (1696, 0, SEA), (x1 - RING, y1, EAVES), floor="fm_ice", wall="rock1")
    ns.add("horizon", (x1 - RING, y0, SEA), (x1, y1, EAVES), floor="fm_ice", wall=SKY)
    for i, (mins, maxs, wall) in enumerate(_sky_cells()):
        ns.add(f"sky_{i}", mins, maxs, floor=SKY if wall == SKY else "fm_snow", wall=wall, sky=True)


def _sky_cells() -> list[tuple[tuple, tuple, str]]:
    """The town cut into boxes from the eaves to the sky: over a tall house they start at HIGH_EAVES;
    the outer ring has sky on its sides."""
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


# ---------------------------------------------------------------------------
# Small parts
# ---------------------------------------------------------------------------

def _box(mins: Sequence[float], maxs: Sequence[float], texture: TexSpec) -> P.Prefab:
    """One detail box."""
    return P.Prefab(detail=[box(mins, maxs, texture)])


def _deck(mins: Sequence[float], maxs: Sequence[float]) -> P.Prefab:
    """A boarded floor on timbers: the structural walk surfaces."""
    return P.Prefab(world=[box(mins, maxs, WOOD)])


def _frustum(x: float, y: float, z0: float, z1: float, r0: float, r1: float, texture: TexSpec, sides: int = 8) -> Brush:
    """An upright n-gon that narrows (or widens) from r0 to r1."""
    ring = [(math.cos(math.tau * (i + 0.5) / sides), math.sin(math.tau * (i + 0.5) / sides)) for i in range(sides)]
    return P.solid_between([(x + r0 * c, y + r0 * s, z0) for c, s in ring],
                           [(x + r1 * c, y + r1 * s, z1) for c, s in ring], texture)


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


def _polyline(points: Sequence[Sequence[float]], width: float, texture: TexSpec) -> list[Brush]:
    return [_strut(a, b, width, texture) for a, b in zip(points, points[1:])]


def _bulwark(a: Sequence[float], b: Sequence[float], z0: float, z1: float, thick: float, texture: TexSpec) -> Brush:
    """An upright board wall from a to b (x, y) in any direction."""
    length = math.hypot(b[0] - a[0], b[1] - a[1])
    nx, ny = -(b[1] - a[1]) / length * thick / 2, (b[0] - a[0]) / length * thick / 2
    poly = [(a[0] + nx, a[1] + ny), (a[0] - nx, a[1] - ny), (b[0] - nx, b[1] - ny), (b[0] + nx, b[1] + ny)]
    return P.solid_between([(x, y, z0) for x, y in poly], [(x, y, z1) for x, y in poly], texture)


def _framed(mins: Sequence[float], maxs: Sequence[float], texture: str, top: str) -> Brush:
    """A box whose four sides show ``texture`` once each, whatever their size (crates, panelled chests)."""
    b = box(mins, maxs, {"top": top, "all": texture})
    tw, th = texture_size(texture)
    for face in b.faces:
        if abs(face.normal[2]) > 0.5:
            continue
        axis = 0 if abs(face.u_axis[0]) > 0.5 else 1
        lo, width, height = mins[axis] * face.u_axis[axis], maxs[axis] - mins[axis], maxs[2] - mins[2]
        # Inset by a quarter texel, like the kit's pictures: no face edge falls exactly on a luxel.
        face.scale_u, face.scale_v = width / (tw - 0.5), height / (th - 0.5)
        face.u_offset, face.v_offset = 0.25 - lo / face.scale_u, 0.25 + maxs[2] / face.scale_v
    return b


#: How a pile of crates reaches a height in courses (cover heights, and the steps of the market climb).
COURSES = {40: (40,), 56: (56,), 96: (56, 40), 152: (56, 40, 56)}


def _crates(mins: Sequence[float], maxs: Sequence[float], snow: bool = False) -> P.Prefab:
    """A pile of crates that fills the box ``mins..maxs``: courses of crates about 64 wide, the upper ones a
    little smaller, so the pile reads as cargo and not as one block."""
    out, z = [], mins[2]
    courses = COURSES[round(maxs[2] - mins[2])]
    for k, high in enumerate(courses):
        pad, last = 2 * k, k == len(courses) - 1
        nx, ny = (max(1, round((maxs[i] - mins[i]) / 64)) for i in (0, 1))
        w, d = (maxs[0] - mins[0]) / nx, (maxs[1] - mins[1]) / ny
        for i in range(nx):
            for j in range(ny):
                x, y = mins[0] + i * w, mins[1] + j * d
                out.append(_framed((x + pad, y + pad, z), (x + w - pad, y + d - pad, z + high),
                                   "fm_crate" if (i + j + k) % 3 else "crate1",
                                   "fm_snow" if snow and last else "fm_deck"))
        z += high
    return P.Prefab(detail=out)


def _crate(x: float, y: float, height: float = P.COVER_CROUCH, z: float = 0, size: float = 64,
           snow: bool = False) -> P.Prefab:
    h = size / 2
    return _crates((x - h, y - h, z), (x + h, y + h, z + height), snow)


def _fir(x: float, y: float, z: float = 0, height: float = 290) -> P.Prefab:
    """A snow-laden fir: three skirts of branches, green below and white above, the lowest above head height."""
    out, step = [], (height - 108) / 3.3
    for i in range(3):
        z0, r = z + 106 + i * step, 62 - 15 * i
        out += [_frustum(x, y, z0, z0 + step * 0.8, r, r * 0.5, "mw_moss", 8),
                _frustum(x, y, z0 + step * 0.55, z0 + step * 1.35, r * 0.78, r * 0.16, "fm_snow", 8)]
    return P.Prefab(detail=[prism((x, y), 9, 6, z, z + 110, "wood_beam1")], ghost=out)


def _lantern_row(points: Iterable[Sequence[float]], ceiling: float, colour, drop: float = 40) -> P.Prefab:
    glass = "vt_crystal" if colour == ICE_BLUE else "ak_window"
    return P.merge(P.hanging_lantern((x, y, ceiling), drop, INDOOR, colour, glass=glass) for x, y in points)


def _lamp(x: float, y: float) -> P.Prefab:
    """A street lamp with an amber light."""
    return P.lamp_post((x, y, 0), 168, OUTDOOR, L.CANDLE)


def _coil(x: float, y: float, z: float = 0, turns: int = 3) -> P.Prefab:
    """A coil of rope, 8 per turn (three turns: 24, stepped over in a jump)."""
    return P.Prefab(detail=[prism((x, y), 26 - 3 * i, 10, z + 8 * i, z + 8 * i + 8, "fm_canvas")
                            for i in range(turns)])


def _staves(b: Brush, x: float, y: float, top: float) -> Brush:
    """Turn the barrel texture round the sides of an 8-sided brush: 24 texels per side, its hoops level, its upper
    edge (the barrel's lid) at height ``top``."""
    for k, face in enumerate(f for f in b.faces if abs(f.normal[2]) < 0.9):
        flat = math.hypot(face.normal[0], face.normal[1])
        across = (-face.normal[1] / flat, face.normal[0] / flat, 0)
        face.u_axis, face.v_axis = across, (0, 0, -1)
        face.scale_u, face.scale_v = 0.6, P.COVER_CROUCH / 63.5
        face.u_offset = 12.3 + 24 * k - (x * across[0] + y * across[1]) / face.scale_u
        face.v_offset = 0.25 + top / face.scale_v
    return b


def _barrels(floor: Sequence[float], count: int, top: str = "wood_plank1") -> P.Prefab:
    """A cluster of 1-4 bellied barrels, 40 high: crouch cover."""
    x, y, z = floor
    out, high = [], z + P.COVER_CROUCH
    skin = {"top": top, "all": "fm_barrel"}
    for dx, dy in ((0, 0), (36, 0), (18, 33), (-18, 33))[:count]:
        cx, cy = x + dx, y + dy
        out += [_staves(_frustum(cx, cy, z, z + 20, 14, 18, skin), cx, cy, high),
                _staves(_frustum(cx, cy, z + 20, high, 18, 14, skin), cx, cy, high)]
    return P.Prefab(detail=out)


def _stack(mins: Sequence[float], maxs: Sequence[float], along: str, radius: float, texture: TexSpec,
           snow: bool = False) -> P.Prefab:
    """Round things lying in layers that fill the box ``mins..maxs``: firewood, rolls of sailcloth. A solid core
    closes the gaps, so it is honest cover."""
    i, j = (0, 1) if along == "x" else (1, 0)
    out = [box([m + 5 for m in mins[:2]] + [mins[2]], [m - 5 for m in maxs], texture)]
    n, layers = round((maxs[j] - mins[j]) / (2 * radius)), round((maxs[2] - mins[2]) / (2 * radius))
    for a in range(n):
        for b in range(layers):
            c, z, inset = mins[j] + (2 * a + 1) * radius, mins[2] + (2 * b + 1) * radius, 4 * ((a * 2 + b) % 3 == 0)
            ends = []
            for end in (mins[i] + inset, maxs[i] - inset):
                ring = [
                    (c + radius * math.cos(math.tau * (k + 0.5) / 6), z + radius * math.sin(math.tau * (k + 0.5) / 6))
                    for k in range(6)]
                ends.append([(end, u, v) if along == "x" else (u, end, v) for u, v in ring])
            out.append(P.solid_between(ends[0], ends[1], texture))
    if snow:
        out.append(box((*(m + 2 for m in mins[:2]), maxs[2] - 3), (*(m - 2 for m in maxs[:2]), maxs[2] + 3), "fm_snow"))
    return P.Prefab(detail=out)


def _trodden(*paths: Sequence[Sequence[float]]) -> P.Prefab:
    """Paths trodden through the snow, down to the cobbles: flat convex polygons whose crossings differ by a hair in
    height, so that they do not flicker. Nobody collides with them."""
    return P.Prefab(ghost=[P.solid_between([(x, y, 0) for x, y in path], [(x, y, 0.5 + 0.25 * i) for x, y in path],
                                           {"top": "fm_cobble", "all": "skip"}) for i, path in enumerate(paths)])


def _sledge(x: float, y: float, facing: str) -> P.Prefab:
    """A loaded sledge, 40 high: crouch cover."""
    f = P.Frame((x, y, 0), facing)
    det = [
        f.box(-48, 48, -24, 24, 12, 18, "fm_deck"),
        f.box(-40, 28, -20, 20, 18, 40, {"top": "fm_snow", "all": "fm_canvas"})]
    for t in (-20, 20):
        det += _polyline([f.pt(-52, t, 4), f.pt(48, t, 4), f.pt(66, t, 14), f.pt(70, t, 28)], 6, "wood_beam1")
    return P.Prefab(detail=det)


def _heap(x: float, y: float, r: float = 52) -> P.Prefab:
    """Shovelled snow, 40 high at its top: soft crouch cover in the corners of the streets."""
    out = []
    for dx, dy, k, h in ((0, 0, 1, 40), (0.7, 0.4, 0.75, 25), (-0.55, -0.5, 0.75, 20)):
        cx, cy, rk = x + dx * r * 0.7, y + dy * r * 0.7, r * k
        out += [
            _frustum(cx, cy, 0, h * 0.6, rk, rk * 0.72, "fm_snow"),
            _frustum(cx, cy, h * 0.6, h, rk * 0.72, rk * 0.25, "fm_snow")]
    return P.Prefab(detail=out)


def _fish_line(a: Sequence[float], b: Sequence[float]) -> P.Prefab:
    """Stockfish drying on a line from a to b, above head height."""
    n = round(math.dist(a, b) / 26)
    along = 0 if abs(b[0] - a[0]) > abs(b[1] - a[1]) else 1
    out = [_strut(a, b, 3, "fm_canvas")]
    for i in range(1, n):
        c = [a[k] + (b[k] - a[k]) * i / n for k in range(3)]
        half = [(0, 0), (8, -14), (0, -38), (-8, -14)]
        pts = [[(c[0] + u, c[1] + d, c[2] + w) if along == 0 else (c[0] + d, c[1] + u, c[2] + w) for u, w in half]
               for d in (-1, 1)]
        out.append(P.solid_between(pts[0], pts[1], "fm_stone"))
    return P.Prefab(ghost=out)


# ---------------------------------------------------------------------------
# House fronts and roofs
# ---------------------------------------------------------------------------

#: The white boards of a house front stand this far off the wall (ghosts: nobody snags on them).
BOARD = 5


class Front(NamedTuple):
    """How the houses round one street or yard look, and what hangs and lies in it."""

    room: str
    post: str = TRIM
    sides: str = "+x-x+y-y"
    doors: tuple = ()      # house doors nobody goes through: (x, y, facing)
    keep: tuple = ()       # wall places something else takes (banners, plaques): no window within 100
    signs: tuple = ()      # shop signs: (x, y, facing)
    pennants: tuple = ()   # strings of pennants: (from, to), each (x, y)
    paths: tuple = ()      # trodden paths: convex polygons


FRONTS = (
    Front("cove", TIMBER, keep=((-320, -1312), (-64, -1312), (192, -1312)),
          paths=(((-400, -1480), (250, -1500), (300, -1400), (120, -1352), (-360, -1360)),
                 ((-512, -1696), (-420, -1696), (-260, -1420), (-360, -1360), (-512, -1504)),
                 ((210, -1420), (262, -1590), (384, -1716), (384, -1552), (300, -1400)))),
    Front("customs_yard", TIMBER, doors=((830, -1248, "-y"),),
          paths=(((448, -1712), (1088, -1712), (1088, -1552), (448, -1552)),
                 ((520, -1590), (690, -1580), (660, -1248), (524, -1248)))),
    Front("coopers_row", doors=((-832, -940, "+x"),), signs=((-832, -1040, "+x"),),
          pennants=(((-828, -880), (-612, -930)),),
          paths=(((-790, -560), (-776, -1184), (-664, -1184), (-654, -540)),)),
    Front("coopers_jog",
          paths=(((-832, -660), (-600, -630), (-400, -600), (-420, -500), (-640, -500), (-832, -540)),
                 ((-470, -448), (-468, -620), (-330, -600), (-300, -448)))),
    Front("customs_row", doors=((704, -760, "-x"),), signs=((704, -660, "-x"),),
          pennants=(((484, -640), (700, -700)),),
          paths=(((528, -820), (530, -1184), (654, -1184), (652, -470), (540, -480)),)),
    Front("customs_jog",
          paths=(((240, -590), (420, -616), (630, -590), (640, -470), (440, -474), (250, -490)),
                 ((230, -600), (396, -590), (410, -448), (230, -448)))),
    Front("quay", sides="-x-y", doors=((1184, -1330, "+x"),)),
    Front("basin", sides="-x+y"),
    Front("square_w", sides="-x+y-y", doors=((-370, 352, "-y"), (-100, -320, "+y")),
          signs=((-160, -320, "+y"), (-470, 352, "-y")),
          pennants=(((-508, 230), (0, 150)), ((-508, -190), (0, -230))),
          paths=(((-472, -320), (-296, -320), (-170, -110), (-300, -70), (-420, -210)),
                 ((-512, 140), (-400, 90), (-280, 40), (-190, 92), (-370, 260), (-512, 340)),
                 ((-330, -60), (-250, -170), (-70, -170), (0, -110), (0, 104), (-80, 150), (-240, 140), (-326, 40)))),
    Front("square_e", sides="+x+y-y", pennants=(((160, 40), (444, 60)),),
          paths=(((0, -104), (448, -122), (448, 26), (190, 88), (0, 104)),
                 ((232, -320), (408, -320), (396, -200), (372, -70), (268, -70), (246, -190)),
                 ((176, 190), (180, 0), (290, -10), (408, 352), (232, 352)))),
    Front("market_row", TIMBER, doors=((-650, 128, "+y"),), signs=((-560, 128, "+y"),),
          pennants=(((-796, 250), (-516, 210)),)),
    Front("chandlers_row", TIMBER, doors=((-576, 480, "-x"),), signs=((-576, 590, "-x"),),
          pennants=(((-796, 540), (-580, 500)),)),
    Front("forecourt", doors=((-1250, -224, "+y"),), keep=((-1072, 0),), signs=((-1150, -224, "+y"),),
          paths=(((-1628, -224), (-1448, -224), (-1240, -180), (-1100, -150), (-1130, -60), (-1500, -90)),
                 ((-1230, -150), (-1010, -140), (-966, 0), (-1176, 0)))),
    Front("keepers_jog",
          paths=(((226, 530), (232, 424), (420, 430), (620, 480), (590, 580), (400, 560)),)),
    Front("keepers_lane", doors=((736, 640, "-x"),), signs=((736, 560, "-x"),),
          paths=(((560, 500), (690, 490), (724, 960), (592, 960), (566, 730)),)),
    Front("keepers_yard", TIMBER,
          paths=(((576, 1384), (720, 1240), (800, 1340), (700, 1500), (576, 1556)),
                 ((588, 1024), (728, 1024), (800, 1340), (680, 1330), (620, 1180)),
                 ((720, 1330), (780, 1180), (968, 1024), (1176, 1024), (980, 1230), (800, 1360)))),
)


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


def _lit_window(x: float, y: float, z: float, facing: str, frame: str, light: bool) -> P.Prefab:
    """A lit window 48 x 96 in a wooden frame with snow on its sill; every second one also glows on the snow."""
    f = P.Frame((x, y, z), facing)
    out = P.hanging((x, y, z), facing, "fm_window", 96, back=frame)
    out.ghost += [
        f.box(0, 1.5, -33, 33, -8, 105, frame),
        f.box(0, 12, -36, 36, -8, 3, {"top": "fm_snow", "all": frame})]
    if light:
        out.entities.append(point_entity("light", f.pt(40, 0, 32), light=130, _color=L.CANDLE, wait=1.1))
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


def _house_fronts(ns: NegativeSpace, front: Front) -> P.Prefab:
    """The fronts round a street: boards, icicles and lit windows above head height on every free wall."""
    out, room = P.Prefab(), ns.get(front.room)
    timbered = isinstance(room.wall, Walls) and room.wall.field == "ak_plaster"
    for run in D.wall_runs(ns, front.room, EAVES - 100, EAVES):
        if run.side in front.sides:
            out += _front_run(run, front.post)
            if timbered and run.length >= 96:
                out += _timbering(run)
    taken = [*front.doors, *front.keep]
    windows = [w for w in D.spots(ns, front.room, 72, 120, 112, 250, front.sides, 32)
               if all(math.dist(w[:2], t[:2]) > 100 for t in taken)]
    for i, (x, y, z, facing) in enumerate(windows):
        out += _lit_window(x, y, z, facing, front.post, i % 2 == 0)
    out += P.merge(_front_door(x, y, facing, front.post) for x, y, facing in front.doors)
    out += P.merge(_signboard(x, y, 172, facing) for x, y, facing in front.signs)
    out += P.merge(_bunting((*a, 262), (*b, 262)) for a, b in front.pennants)
    return out + _trodden(*front.paths)


def _front_door(x: float, y: float, facing: str, frame: str = TRIM) -> P.Prefab:
    """A closed house door 56 wide on a snowy step, under a little porch roof, a small lamp beside it."""
    f = P.Frame((x, y, 0), facing)
    out = P.hanging((x, y, 0), facing, "door_wood1", 112, back=frame)
    out.ghost += [
        f.box(0, 7, -36, -28, 0, 118, frame),
        f.box(0, 7, 28, 36, 0, 118, frame),
        f.box(0, 8, -36, 36, 112, 120, frame),
        f.prism_t([(0, 122), (36, 112), (36, 117), (0, 142)], -50, 50,
                  {"top": "fm_snow", "bottom": TIMBER, "all": "fm_shingle"})]
    out.detail.append(f.box(0, 22, -40, 40, 0, 8, {"top": "fm_snow", "all": "fm_stone"}))
    out.ghost += [f.box(0, 10, 44, 48, 100, 104, "metal_plate1"), f.box(6, 14, 42, 50, 84, 100, "ak_window")]
    return out


def _signboard(x: float, y: float, z: float, facing: str) -> P.Prefab:
    """A shop sign on an iron arm: the harbour's ship, painted on both sides."""
    f = P.Frame((x, y, z), facing)
    out = P.Prefab(ghost=[f.box(0, 56, -1.5, 1.5, 44, 47, "metal_plate1"), f.box(12, 48, -2, 2, 0, 40, TIMBER)])
    for t, side in ((2, f.left), (-2, f.right)):
        out += P.decal(f.pt(30, t, 2), side, "fm_medal", 36, 36, 2, TIMBER, 36 / 256)
    return out


def _bunting(a: Sequence[float], b: Sequence[float], sag: float = 26) -> P.Prefab:
    """A string of pennants across a street, for the winter market."""
    n = max(4, round(math.dist(a, b) / 48))
    pts = [tuple(a[k] + (b[k] - a[k]) * i / n - (sag * 4 * (i / n) * (1 - i / n) if k == 2 else 0) for k in range(3))
           for i in range(n + 1)]
    along = 0 if abs(b[0] - a[0]) >= abs(b[1] - a[1]) else 1
    out = _polyline(pts, 2, "fm_canvas")
    for i, (p, q) in enumerate(zip(pts, pts[1:])):
        c, z = [(p[k] + q[k]) / 2 for k in range(2)], (p[2] + q[2]) / 2
        tri = [(-12, 0), (12, 0), (0, -32)]

        def at(u: float, w: float, side: float) -> tuple[float, float, float]:
            return (c[0] + u, c[1] + side, z + w) if along == 0 else (c[0] + side, c[1] + u, z + w)
        out.append(P.solid_between([at(u, w, -0.6) for u, w in tri], [at(u, w, 0.6) for u, w in tri],
                                   ("vt_carpet", "plaster1", "vt_damask", "vt_brass")[i % 4]))
    return P.Prefab(ghost=out)


def _roofs() -> P.Prefab:
    """Snowed-in gable roofs over every house, some swept bare to the shingles, with chimneys."""
    out = P.Prefab()
    for i, (x0, y0, x1, y1, z, rise, ridge, gable) in enumerate(ROOFS):
        top = "fm_shingle" if i % 4 == 2 else "fm_snow"
        cover = {"top": top, "bottom": TIMBER, "all": "fm_shingle"}
        out += P.gable_roof((x0, y0, z), (x1, y1, z + rise), ridge, cover, gable, 16)
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        x, y = (x0 + (x1 - x0) * 0.27, cy) if ridge == "x" else (cx, y0 + (y1 - y0) * 0.27)
        if rise > 120:
            out += _chimney(round(x), round(y), z + rise * 0.6, z + rise + 48)
    return out


def _chimney(x: float, y: float, z0: float, z1: float) -> P.Prefab:
    return P.Prefab(detail=[
        box((x - 24, y - 24, z0), (x + 24, y + 24, z1), "fm_bigstone"),
        box((x - 30, y - 30, z1), (x + 30, y + 30, z1 + 10), {"top": "fm_snow", "all": "fm_stone"})])


def _wheel(center: Sequence[float], axis: str, radius: float, thick: float, rim: TexSpec, spokes: int = 3) -> P.Prefab:
    """An upright spoked wheel (``axis`` x or y is its axle): treadwheel, spinning wheel, cart wheel, helm."""
    x, y, z = center

    def at(r: float, a: float, d: float) -> tuple[float, float, float]:
        u, v = r * math.cos(a), r * math.sin(a)
        return (x + d, y + u, z + v) if axis == "x" else (x + u, y + d, z + v)

    out, n, r1 = [], 12, radius * 0.82
    for i in range(n):
        a, b = math.tau * i / n, math.tau * (i + 1) / n
        ring = [(radius, a), (radius, b), (r1, b), (r1, a)]
        out.append(
            P.solid_between([at(r, t, -thick / 2) for r, t in ring], [at(r, t, thick / 2) for r, t in ring], rim))
    for i in range(spokes):
        a = math.pi * i / spokes
        out.append(_strut(at(r1, a, 0), at(-r1, a, 0), max(3.0, radius / 12), TIMBER))
    return P.Prefab(detail=out)


# ---------------------------------------------------------------------------
# Mid: the harbour square, the frozen mermaid fountain, the covered bridge
# ---------------------------------------------------------------------------

def _mermaid(x: float, y: float, z: float, k: float = 1.35) -> list[Brush]:
    """The mermaid of the harbour's arms, looking south: her tail curls round the plinth, one arm holds a lantern up."""
    f = P.Frame((x, y, 0), "-y")

    def limb(points: Sequence[Sequence[float]], widths: Sequence[float], texture: str = "fm_column") -> list[Brush]:
        pts = [f.pt(s * k, t * k, z + h * k) for s, t, h in points]
        return [_strut(a, b, w * k, texture) for a, b, w in zip(pts, pts[1:], widths)]

    def body(z0: float, z1: float, r0: float, r1: float, texture: str = "fm_column") -> Brush:
        return _frustum(x, y, z + z0 * k, z + z1 * k, r0 * k, r1 * k, texture)

    out = [body(0, 24, 18, 14, "fm_bigstone"), body(24, 44, 14, 9), body(44, 64, 9, 14), body(64, 71, 14, 5),
           body(70, 78, 6, 8), body(78, 90, 8, 4)]
    out += limb([(6, 4, 14), (24, 12, 6), (32, 30, 5), (24, 46, 16), (10, 50, 34)], (18, 14, 11, 8), "fm_bigstone")
    out += limb([(10, 50, 32), (18, 62, 48)], (6,), "fm_bigstone")
    out += limb([(10, 50, 32), (-4, 58, 50)], (6,), "fm_bigstone")
    out += limb([(-2, -13, 64), (8, -24, 82), (10, -22, 106)], (6, 5))
    out += limb([(-2, 13, 64), (12, 20, 46), (20, 8, 38)], (6, 5))
    out += limb([(-6, 0, 86), (-13, 0, 66), (-12, 2, 38)], (11, 9))
    lx, ly = f.pt(10 * k, -22 * k)[:2]
    out += [box((lx - 9, ly - 9, z + 106 * k), (lx + 9, ly + 9, z + 109 * k), TRIM),
            box((lx - 6, ly - 6, z + 109 * k), (lx + 6, ly + 6, z + 122 * k), "ak_window"),
            _frustum(lx, ly, z + 122 * k, z + 130 * k, 12, 3, TRIM, 4)]
    return out


def _fountain() -> P.Prefab:
    """The frozen fountain. Its rim is crouch cover; the ice frozen round the plinth (96) is the solid mass
    that keeps the square's south doors and Chandlers' Row out of each other's sight."""
    x, y = FOUNTAIN
    ring = [(x + 108 * math.cos(math.tau * (i + 0.5) / 8), y + 108 * math.sin(math.tau * (i + 0.5) / 8))
            for i in range(9)]
    rim = [_bulwark(a, b, 0, 40, 16, {"top": "fm_snow", "all": "fm_stone"}) for a, b in zip(ring, ring[1:])]
    rim += [prism((x, y), 104, 8, 0, 28, "fm_ice"), _frustum(x, y, 28, 60, 70, 54, "fm_ice"),
              _frustum(x, y, 60, 96, 54, 46, "fm_ice"), prism((x, y), 48, 8, 96, 104, {"top": "fm_snow", "all": TRIM})]
    out = P.Prefab(detail=rim + _mermaid(x, y, 104))
    out.entities += [point_entity("light", (x - 50, y - 50, 236), light=170, _color=L.CANDLE, wait=0.8),
                     point_entity("env_glow", (x - 30, y - 14, 258), model="sprites/glow_soft", rendercolor=L.CANDLE,
                                  scale=0.6, renderamt=170)]
    return out


def _bridge() -> P.Prefab:
    """The covered bridge, z 176, between the customs loft and the sail loft: boarded parapets, an open band to
    see and cast through, a snowed-in roof, on two stone piers and three arches. The gap in its west parapet
    (skill trim) is a way to drop beside the fountain."""
    x0, x1 = BRIDGE
    cx, y0, y1 = (x0 + x1) / 2, -320, 352
    board = {"top": "fm_deck", "all": "fm_redboard"}
    out = P.Prefab(world=[
        box((x0, y0, 160), (x1, y1, UP), WOOD),
        box((x1 - 8, y0, UP), (x1, y1, UP + 40), board),
        box((x0, y0, UP), (x0 + 8, 24, UP + 40), board),
        box((x0, 120, UP), (x0 + 8, y1, UP + 40), board)])
    out += _box((x0 - 2, 24, 170), (x0 + 14, 120, UP + 1), {"top": P.SKILL_TRIM, "all": P.SKILL_TRIM})
    ys = [y0 + 8 + i * (y1 - y0 - 16) / 6 for i in range(7)]
    for x, side in ((x0, -1), (x1 - 8, 9)):
        out += _box((x, y0, 284), (x + 8, y1, 304), TIMBER)
        out.detail += [box((x - 2, y - 6, UP - 24), (x + 10, y + 6, 304), TIMBER) for y in ys]
        for a, b in zip(ys, ys[1:]):                                                     # braces under the roof
            out.ghost += [_strut((x + side, a + 5, 256), (x + side, a + 30, 288), 6, TIMBER),
                          _strut((x + side, b - 5, 256), (x + side, b - 30, 288), 6, TIMBER)]
    out += P.gable_roof((x0 - 8, y0, 304), (x1 + 8, y1, 408), "y", ROOF_SNOW, "fm_redboard", 20)
    for y in (-160, 128):
        out += _box((x0 + 8, y, 0), (x1 - 8, y + 48, 160), "fm_bigstone")
    for y, width in ((-240, 160), (8, 240), (264, 176)):
        out += P.arch((cx, y, 0), "y", width, 160 - width / 2, 160, 144, "round", "fm_bigstone", "fm_stone")
    out += _lantern_row([(cx, y) for y in (-240, 16, 272)], 304, L.CANDLE, 28)
    out += _lantern_row([(cx, 8)], 160, L.CANDLE, 30)
    for x, facing in ((x0, "-x"), (x1, "+x")):
        out += P.merge(P.ivy((x, y, 160), facing, 128, 28, "{fm_icicle") for y in (-250, -90, 180, 280))
    return out


def _stall(x: float, y: float, facing: str, width: float, cloth: str, goods: str) -> P.Prefab:
    """A market stall, its back to a wall: a counter (40, crouch cover), a striped awning above head height,
    ``goods`` on the counter: fish on ice, or casks and bales."""
    f, w = P.Frame((x, y, 0), facing), width / 2
    out = [f.box(40, 64, -w, w, 0, 34, "wood_plank1"), f.box(36, 68, -w - 2, w + 2, 34, 40, "fm_deck")]
    out += [f.box(s, s + 6, t, t + 6, 0, 116, TIMBER) for s in (2, 62) for t in (-w, w - 6)]
    n = max(4, round(width / 20))
    for i in range(n):
        t0, t1 = -w - 8 + i * (width + 16) / n, -w - 8 + (i + 1) * (width + 16) / n
        strip = cloth if i % 2 else "fm_canvas"
        out += [
            f.prism_t([(0, 140), (84, 112), (84, 116), (0, 145)], t0, t1, strip),
            f.box(82, 85, t0, t1, 104, 114, strip)]
    ghost = []
    if goods == "fish":
        ghost.append(f.box(42, 62, -w + 8, w - 8, 40, 44, "ef_crystal"))
        for i in range(int((width - 24) // 14)):
            t = -w + 16 + i * 14
            ghost.append(f.prism_z([(44, t), (52, t - 3), (59, t), (52, t + 3)], 44, 47, "metal_plate1"))
    else:
        for i in range(int((width - 24) // 30)):
            t = -w + 24 + i * 30
            ghost.append(
                f.box(44, 60, t - 9, t + 9, 40, 50 + 3 * (i % 3), ("vt_carpet", "wood_plank1", "fm_canvas")[i % 3]))
    return P.Prefab(detail=out, ghost=ghost)


def _kiosk(f: P.Frame, depth: float, width: float) -> P.Prefab:
    """A herring seller's hut against a wall: red boards, a snowed-in roof, a lit hatch with a counter under it."""
    w = width / 2
    out = P.Prefab(detail=[f.box(0, depth, -w, w, 0, 128, {"-z": "skip", "all": "fm_redboard"}),
                           f.box(0, depth + 2, -w - 2, w + 2, 0, 16, "fm_stone"),
                           f.box(depth, depth + 12, -w + 8, w - 8, 34, 40, "fm_deck"),
                           f.prism_s([(-w - 14, 122), (w + 14, 122), (0, 178)], -2, depth + 16, ROOF_SNOW)])
    for t in (-w, w - 8):
        out.detail.append(f.box(depth, depth + 3, t, t + 8, 16, 122, TRIM))
    for t, side in ((-w, f.right), (w, f.left)):
        e = 3 if t > 0 else -3
        out.detail.append(f.box(depth - 8, depth, min(t, t + e), max(t, t + e), 16, 122, TRIM))
        out += P.hanging(f.pt(depth * 0.55, t, 34), side, "fm_window", 80, back=TIMBER)
    out += P.hanging(f.pt(depth, 0, 42), f.front, "fm_window", 80, back=TIMBER)
    out.entities.append(point_entity("light", f.pt(depth + 40, 0, 88), light=140, _color=L.CANDLE, wait=1.0))
    return out


def _square() -> P.Prefab:
    """The harbour square round the bridge: stalls, fish crates and lamps."""
    # Fish crates against the west wall: they hide Chandlers' Row from the south-west door.
    out = _crates((-512, -48, 0), (-400, 32, 96), True) + _crate(-368, -12)
    out += _crates((-256, -320, 0), (-176, -204, 96), True) + _crate(-452, -286)
    out += _barrels((-200, 300, 0), 3, "fm_snow")
    # East half: a stall and a stack, so the two east doors do not see each other either.
    out += _stall(448, -240, "-x", 128, "vt_carpet", "fish") + _crates((256, -92, 0), (320, -28, 96), True)
    out += _kiosk(P.Frame((448, 152, 0), "-x"), 144, 112)
    return out + P.merge(_lamp(x, y) for x, y in ((-330, 200), (-36, -270), (420, -150)))


# ---------------------------------------------------------------------------
# The Covenant's half: the cove, the customs house, cooperage, ropewalk, chart room
# ---------------------------------------------------------------------------

def _boat(f: P.Frame, length: float, beam: float, side: float, hull: TexSpec = "fm_deck",
          inside: str = "fm_deck") -> P.Prefab:
    """A clinker-built hull on the ground at the frame's origin, bow along the frame's front, ``side`` high."""
    h, q, b = length / 2, length / 4, beam / 2
    deck = [(-h, 0), (-q, -b), (q, -b), (h, 0), (q, b), (-q, b)]
    lip = min(10.0, side / 5)
    out = [P.solid_between([f.pt(s * 0.62, t * 0.62, 0) for s, t in deck], [f.pt(s, t, side - lip) for s, t in deck],
                           {"top": inside, "all": hull})]
    rim = [f.pt(s, t) for s, t in deck]
    z = f.origin[2] + side
    out += [
        _bulwark(a[:2], c[:2], z - lip - 4, z, min(10.0, beam / 10), TIMBER) for a, c in zip(rim, rim[1:] + rim[:1])]
    return P.Prefab(detail=out)


def _ship(f: P.Frame, length: float, beam: float, side: float, mast: float,
          sail: tuple[float, float] | None) -> P.Prefab:
    """A longship: a hull with a curled, gilt-headed stem and stern, a mast, and a set sail (its foot, its height)."""
    h = length / 2
    out = _boat(f, length, beam, side)
    for e in (1, -1):
        curl = [(h * 0.72, 4), (h * 0.96, side * 0.9), (h * 1.05, side * 1.4), (h * 1.03, side * 1.95),
                (h * 0.95, side * 2.2), (h * 0.87, side * 2.02)]
        pts = [f.pt(e * s, 0, z) for s, z in curl]
        for i, (a, b, w) in enumerate(zip(pts, pts[1:], (0.15, 0.14, 0.12, 0.1, 0.13))):
            out.detail.append(_strut(a, b, max(6.0, beam * w), TIMBER if i < 3 else "ef_bronze"))
    x, y = f.pt(0, 0)[:2]
    out.detail.append(prism((x, y), max(4, beam / 16), 8, f.origin[2] + side - 12, f.origin[2] + mast, "wood_beam1"))
    if sail:
        foot, height = sail
        wide = height / 2 + 12
        out.detail.append(
            _strut(f.pt(0, -wide, foot + height + 6), f.pt(0, wide, foot + height + 6), max(5.0, beam / 14),
                   "wood_beam1"))
        reach = beam / 16 + 2
        out += P.hanging(f.pt(reach, 0, foot), f.front, "fm_sail", height, back="fm_canvas")
        out += P.hanging(f.pt(-reach, 0, foot), f.back, "fm_sail", height, back="fm_canvas")
    return out


def _cove() -> P.Prefab:
    """The Covenant's landing: a beached longship on rollers, fires, their banners on the customs house wall."""
    ship = P.Frame((-64, -1610, 14), "-x")
    out = _ship(ship, 560, 150, 82, 260, (120, 150))
    out += P.Prefab(detail=[_strut((x, -1680, 7), (x, -1540, 7), 14, "wood_beam1") for x in (-200, -64, 72)])
    for i, x in enumerate((-180, -122, -64, -6, 52)):
        out += P.shield((x, -1532, 50), "+y", "{ak_shield" if i % 2 else "{ef_shield", 44)
    out += P.brazier((-400, -1352, 0), OUTDOOR) + P.brazier((320, -1370, 0), OUTDOOR)
    out += P.merge(P.banner((x, -1312, 136), "-y", "covenant") for x in (-320, -64, 192))
    out += _crate(-478, -1346) + _barrels((330, -1480, 0), 3, "fm_snow")
    return out


def _customs_yard() -> P.Prefab:
    """The bonded yard: the ribs of a whale over the way to the quay, stacked cargo, a sledge."""
    out = P.Prefab()
    for x in (896, 976, 1056):
        for e in (1, -1):
            pts = [(x, -1632 + e * 120, 0), (x, -1632 + e * 132, 90), (x, -1632 + e * 104, 170),
                   (x, -1632 + e * 50, 214), (x, -1632, 224)]
            out.detail += [_strut(a, b, w, "plaster1") for a, b, w in zip(pts, pts[1:], (16, 14, 11, 8))]
    out += _crates((704, -1650, 0), (800, -1554, 96), True) + _crate(752, -1522)
    out += _barrels((1000, -1330, 0), 4, "fm_snow") + _fir(500, -1700) + _fir(720, -1310, 0, 230)
    return out + _lamp(560, -1400)


def _customs_house(ns: NegativeSpace) -> P.Prefab:
    """The customs hall with its great weigh scale, and the office loft that leads onto the bridge."""
    out = P.stair_flight((-480, -768, 0), "+x", 128, UP, WOOD)
    out += P.railing((-432, -836, UP), (-216, -836, UP), texture=TIMBER)
    for x in (-160, 160):
        for y in (-1088, -800):
            out += P.column((x, y), 18, 0, 160, "fm_column", TRIM)
    # The weigh scale: a beam on a post, a platform with a bale, a stack of weights.
    out += P.Prefab(detail=[
        box((-24, -968, 0), (24, -920, 96), "fm_bigstone"),
        box((-8, -952, 96), (8, -936, 144), TIMBER),
        _strut((-120, -944, 146), (120, -944, 132), 12, TIMBER),
        box((92, -968, 0), (140, -920, 40), "metal_plate1")])
    out += _crate(-120, -944)
    for x, z in ((-120, 142), (120, 128)):
        out += P.chain((x, -944, z), z - 40)
    out += _crate(-480, -1140, 96) + _crate(-416, -1144) + _barrels((320, -1140, 0), 4)
    out += P.table((300, -760, 0), "+x", 128) + P.candles((330, -760, 40), INDOOR)
    out += P.floor_inlay((0, -780, 0), "fm_medal", 128, "+y", TRIM, disc=True)
    # The loft: ledgers and a desk, windows to the row.
    out += P.bookshelf((-300, -1184, UP), "+y", 192) + P.bookshelf((40, -1184, UP), "+y", 192)
    out += P.table((-40, -960, UP), "+y", 128) + P.candles((-40, -930, UP + 40), INDOOR) + _crate(300, -1040, 96, UP)
    out += _crate(-120, -780, 40, UP) + P.floor_inlay((-40, -960, UP), "fm_rug", 144, "+x", TIMBER)
    out += P.merge(P.hanging((x, y, z), s, "fm_window", 96, back=TRIM)
                   for x, y, z, s in D.spots(ns, "customs_loft", 64, 48, 100, 240, "+x"))
    out += P.hanging((416, -950, UP + 56), "-x", "fm_chart", 96, back=TRIM)
    out += _lantern_row([(-300, -1040), (0, -1040), (260, -860)], 160, L.CANDLE, 28)
    return out + _lantern_row([(-300, -960), (120, -960)], 352, L.CANDLE, 72)


def _cooperage(ns: NegativeSpace) -> P.Prefab:
    """The cooperage: a cask as tall as a man on the bench, staves, racks of barrels, the hoop forge."""
    out = P.forge((-944, -1712, 0), "+y", INDOOR, "ef_brick", hood=224)
    out += _box((-1008, -1760, 0), (-880, -1744, 224), "ef_brick")
    out += P.merge(_box((x, -1760, 0), (x + 16, -1672, 128), "ef_brick") for x in (-1008, -896))
    cask = P.Frame((-1010, -1490, 0), "+x")
    out.detail += [cask.box(-60, 60, -44, 44, 0, 12, TIMBER), *_cask(cask, 60, 42, 54)]
    for x in (-1216, -1152):
        for z in (20, 58, 96):
            out.detail += _cask(P.Frame((x, -1720, 0), "+y"), 36, 18, z + 4)
    out += _box((-1250, -1760, 0), (-1118, -1684, 4), TIMBER)
    out += _crate(-608, -1440, 96) + _crate(-608, -1376) + _barrels((-760, -1300, 0), 3)
    out += P.table((-1230, -1430, 0), "+y", 144, 56) + _barrels((-1240, -1300, 0), 1)
    out += P.weapon_rack((-1280, -1580, 0), "+x", "ak_rack", 128, TIMBER)
    out += P.merge(P.hanging((x, y, z), s, "fm_window", 88, back=TIMBER)
                   for x, y, z, s in D.spots(ns, "cooperage", 64, 108, 88, 260, "+y-y", 40))
    return out + _lantern_row([(-1150, -1420), (-760, -1500)], 224, L.CANDLE, 60)


def _cask(f: P.Frame, half: float, radius: float, z: float) -> list[Brush]:
    """A cask lying along the frame's front, its middle at height z: two bellied halves, lids, iron hoops."""

    def ring(s: float, r: float) -> list[tuple[float, float, float]]:
        return [
            f.pt(s, r * math.cos(math.tau * (i + 0.5) / 8), z + r * math.sin(math.tau * (i + 0.5) / 8))
            for i in range(8)]

    out = []
    for e in (1, -1):
        out.append(P.solid_between(ring(0, radius), ring(e * half, radius * 0.8), "fm_deck"))
        out.append(P.solid_between(ring(e * half, radius * 0.68), ring(e * (half + 1.5), radius * 0.68), "wood_plank1"))
        out += [
            P.solid_between(ring(e * half * at - 3, radius * r), ring(e * half * at + 3, radius * r), "metal_plate1")
            for at, r in ((0.3, 1.0), (0.85, 0.89))]
    return out


def _ropewalk_and_chart_room() -> P.Prefab:
    """The ropewalk (the great wheel, hawsers under the roof) and the pilots' chart room."""
    out = _wheel((-1320, -1080, 92), "x", 60, 16, TIMBER, 4) + _box((-1344, -1092, 0), (-1328, -1068, 96), TIMBER)
    for x in (-1290, -1216, -1142):
        out.ghost.append(_strut((x, -1184, 152), (x, -736, 152), 6, "fm_canvas"))
    out += _crate(-1312, -960) + _coil(-1124, -1000) + _coil(-1124, -930, 0, 2)
    out += _crates((-1184, -900, 0), (-1088, -836, 96))
    # Chart room: the great chart table, instruments, shelves.
    x, y = CHART_TABLE
    out += P.Prefab(detail=[_framed((x - 88, y - 56, 0), (x + 88, y + 56, 34), "vt_panel", TIMBER)])
    out += _box((x - 96, y - 64, 34), (x + 96, y + 64, 40), {"top": "fm_deck", "all": TIMBER})
    out += P.merge(P.floor_inlay((x + e * 48, y, 40), "fm_chart", 88, "+y", TIMBER) for e in (-1, 1))
    out += P.floor_inlay((x, y, 0), "fm_rug", 224, "+x", TIMBER)
    out += P.bookshelf((-1632, -560, 0), "+x", 192, 144) + P.bookshelf((-1250, -736, 0), "+y", 160, 144)
    out += _globe(-1560, -340) + _globe(-1180, -340)
    out += P.merge(P.hanging((*p, 104), s, "fm_chart", 96, back="ef_bronze")
                   for *p, s in ((-1120, -420, "-x"), (-1300, -288, "-y"), (-1500, -736, "+y")))
    out += P.chandelier((x, y, 240), 72, 36, INDOOR) + _lantern_row([(-1216, -960)], 192, L.CANDLE, 40)
    # The ledger passage: pigeonholes.
    out += P.merge(P.hanging((x, -528, 40), "-y", "vt_books", 80, back=TIMBER) for x in (-1040, -912))
    return out + _lantern_row([(-976, -600)], 144, L.CANDLE, 24)


def _globe(x: float, y: float) -> P.Prefab:
    """A sea globe in a wooden cradle, 40 to its frame: crouch cover."""
    return P.Prefab(detail=[
        _frustum(x, y, 0, 30, 14, 24, TIMBER),
        prism((x, y), 28, 8, 30, 40, TIMBER),
        _frustum(x, y, 40, 52, 18, 24, "fm_blueboard"),
        _frustum(x, y, 52, 68, 24, 24, "fm_blueboard"),
        _frustum(x, y, 68, 80, 24, 14, "fm_blueboard")])


# ---------------------------------------------------------------------------
# The east: fish house, quay, basin, the frozen harbour
# ---------------------------------------------------------------------------

def _fish_house() -> P.Prefab:
    """The fish house, the covered way beside the quay: gutting tables, tubs, the smoke oven, hooks on rails."""
    oven = P.Frame((832, -800, 0), "+x")
    out = P.Prefab(detail=[
        oven.box(0, 44, -64, 64, 0, 208, "ef_brick"),
        oven.box(0, 64, -64, -40, 0, 208, "ef_brick"),
        oven.box(0, 64, 40, 64, 0, 208, "ef_brick"),
        oven.box(0, 64, -40, 40, 0, 24, "fm_stone"),
        oven.box(0, 64, -40, 40, 92, 208, "ef_brick"),
        oven.box(0, 76, -76, 76, 104, 120, "fm_stone"),
        oven.box(44, 46, -40, 40, 24, 92, "ef_ember"),
        oven.box(46, 60, -40, 40, 24, 32, "ef_ember")])
    out.ghost += [oven.box(60, 62, t - 1.5, t + 1.5, 24, 92, "metal_plate1") for t in (-30, -15, 0, 15, 30)]
    out.entities += [point_entity("light", (944, -800, 60), light=190, _color=L.EMBER, wait=0.7, style=L.STYLE_TORCH)]
    out += P.table((1000, -1040, 0), "+x", 144, 56) + _barrels((870, -1080, 0), 2)
    out += _crates((992, -850, 0), (1120, -786, 96)) + _crate(1088, -754) + _crate(872, -580, 96)
    for x in (930, 1030):
        out += _box((x - 3, -1120, 178), (x + 3, -512, 184), "metal_plate1")
        out += P.merge(P.chain((x, y, 178), 30, "hook") for y in range(-1060, -540, 130))
        out += _fish_line((x, -1040, 174), (x, -560, 174))
    return out + _lantern_row([(980, -960), (980, -640)], 208, L.CANDLE, 44)


def _crane() -> P.Prefab:
    """The harbour crane on its stone base (96, a crouch-jump up by the skill step): treadwheel, mast, a jib over
    the quay with a crate on the chain. The base keeps the quay and the basin out of each other's sight."""
    stone = {"top": "fm_deck", "all": "fm_bigstone"}
    out = _box((1184, -512, 0), (1376, -416, 96), stone)
    out += _box((1376, -496, 0), (1440, -432, 56), {"top": "fm_deck", "+x": P.SKILL_TRIM, "all": "fm_bigstone"})
    x, y = 1240, -464
    out.detail += [
        box((x - 16, y - 16, 96), (x + 16, y + 16, 424), TIMBER),
        _strut((x - 90, y, 372), (x + 330, y, 452), 18, TIMBER),
        _strut((x, y, 250), (x + 190, y, 414), 14, TIMBER),
        box((x - 116, y - 26, 336), (x - 64, y + 26, 384), "fm_stone"),
        _strut((x, y, 424), (x + 300, y, 450), 3, "metal_plate1")]
    out += _wheel((x, y + 40, 168), "y", 56, 28, "wood_plank1", 4)
    return out + P.chain((x + 316, y, 444), 250, "crate")


def _net_shed() -> P.Prefab:
    """The net shed on the quay: a small blue house, nets drying on its walls; it bends the long view down the quay."""
    x0, y0, x1, y1 = NET_SHED
    out = _box((x0, y0, 0), (x1, y1, 160), {"-z": "skip", "all": "fm_blueboard"})
    out += P.gable_roof((x0, y0, 160), (x1, y1, 248), "x", ROOF_SNOW, "fm_blueboard", 14)
    for x in (x0, x1 - 12):
        out.detail += [box((x, y0 - 3, 0), (x + 12, y0, 160), TRIM), box((x, y1, 0), (x + 12, y1 + 3, 160), TRIM)]
    out += P.hanging(((x0 + x1) / 2, y0, 48), "-y", "fm_window", 96, back=TRIM)
    out += P.ivy(((x0 + x1) / 2 + 70, y1, 144), "+y", 96, 110, "{fm_net")
    out += P.ivy((x0, (y0 + y1) / 2, 150), "-x", 120, 100, "{fm_net")
    return out


def _quay() -> P.Prefab:
    """The quay along the frozen water: bollards, lamps, an upturned boat, cargo; the crane at its north end."""
    out = _crane() + _net_shed()
    for y in range(-1700, -400, 160):                                                            # bollards
        if not NET_SHED[1] - 20 < y < NET_SHED[3] + 20:
            out.detail += [prism((1610, y), 11, 8, 0, 32, "metal_plate1"),
                           prism((1610, y), 15, 8, 32, 40, "metal_plate1")]
    out += P.merge(_lamp(1600, y) for y in (-1580, -1140, -700))
    out += P.Prefab(detail=[_frustum(1290, -1290, 0, 40, 72, 30, "fm_redboard", 6)])                 # an upturned boat
    out += _crates((1184, -1180, 0), (1280, -1116, 96), True) + _crate(1500, -1240, 96) + _crate(1444, -1224)
    out += _barrels((1560, -760, 0), 3, "fm_snow") + _crate(1240, -700)
    out += _coil(1560, -1420) + _heap(1220, -1440, 36)
    out += P.merge(P.ivy((1632, y, -2), "+x", 192, 48, "{fm_icicle") for y in range(-1664, 0, 192))
    return out


def _basin() -> P.Prefab:
    """The basin in front of the boathouse: ice 64 below the quay, a frozen-in rowing boat, the landing stage that
    runs along its east side to the sea door."""
    out = P.stair_flight((1360, -288, ICE), "-y", 288, -ICE, "fm_deck")
    out += _deck((1504, -384, ICE), (1632, 0, 0)) + _deck((1184, -384, ICE), (1216, -192, 0))
    out += _boat(P.Frame((1290, -110, ICE), "+y"), 190, 72, 40, "fm_redboard", "fm_snow")
    # The boathouse front: the raised leaves of the water gate in a timber frame, the harbour's arms on the gable.
    out += P.merge(P.hanging((x, 0, 74), "-y", "ak_door", 136, back=TIMBER) for x in (1288, 1432))
    out.detail += [box((1200, -10, ICE), (1216, 0, 220), TIMBER), box((1504, -10, 64), (1520, 0, 220), TIMBER),
                   box((1200, -12, 64), (1520, 0, 76), TIMBER), box((1200, -10, 210), (1520, 0, 222), TIMBER)]
    out += P.decal((1288, 0, 396), "-y", "fm_medal", 144, 144, 6, TIMBER, 144 / 256)
    return out + _crate(1420, -200, 96, ICE) + _lamp(1610, -200)


def _lighthouse(x: float, y: float) -> P.Prefab:
    """The lighthouse on its rock in the frozen harbour: seen over the roofs from every yard on the east side."""
    out = P.Prefab(detail=[
        _frustum(x, y, SEA, SEA + 70, 260, 190, "rock1", 9),
        _frustum(x, y, SEA + 70, SEA + 110, 190, 140, {"top": "fm_snow", "all": "rock1"}, 9)])
    z, r = SEA + 110, 96.0
    for i in range(6):
        out.detail.append(_frustum(x, y, z, z + 92, r, r - 8, "ak_plaster" if i % 2 else "fm_redboard", 12))
        z, r = z + 92, r - 8
    out.detail += [prism((x, y), 68, 12, z, z + 10, TRIM), _frustum(x, y, z + 10, z + 62, 34, 34, "ak_window", 8),
                   _frustum(x, y, z + 62, z + 104, 48, 4, "ef_bronze", 8)]
    out.entities += [
        point_entity("env_glow", (x, y, z + 36), model="sprites/glow_soft", rendercolor=(255, 210, 140), scale=3.2,
                     renderamt=220)]
    return out


def _harbour() -> P.Prefab:
    """The frozen harbour, scenery behind the clip wall at the quay's edge: two moored ships, floes, the lighthouse."""
    edge = TOWN[2] - RING
    out = P.Prefab(world=[box((1632, -1760, SEA), (1640, 0, SKY_Z), "clip")])
    out += _ship(P.Frame((1850, -1290, SEA), "-y"), 640, 210, 130, 520, (190, 250))
    out += _ship(P.Frame((2130, -420, SEA), "+x"), 380, 130, 90, 380, None)
    out += _lighthouse(2060, 640)
    for i, (x, y, r) in enumerate(((1780, -760, 60), (1990, -860, 90), (2230, -1000, 70), (1760, -180, 70),
                                   (2200, -60, 80), (2250, -1560, 90), (1900, 1200, 90), (1800, 240, 50))):
        out.detail.append(_frustum(x, y, SEA, SEA + 12 + 4 * (i % 3), r, r - 14, "fm_snow", 6 + i % 2))
    for i, y in enumerate(range(-1700, 1660, 240)):                                  # the far shore
        h = (70, 120, 90, 150, 100)[i % 5]
        out.detail.append(
            P.solid_between([(edge - 60, y, SEA), (edge, y, SEA), (edge, y + 240, SEA), (edge - 60, y + 240, SEA)],
                            [(edge - 30, y + 60, SEA + h), (edge, y + 60, SEA + h), (edge, y + 180, SEA + h),
                             (edge - 30, y + 180, SEA + h)], {"top": "fm_snow", "all": "rock1"}))
    return out


# ---------------------------------------------------------------------------
# Nexus A: the market hall
# ---------------------------------------------------------------------------

def _hearth(f: P.Frame, height: float) -> P.Prefab:
    """A great hearth: a stone chimney breast 240 wide, a fire a man could walk into, a mantel, two mermaid reliefs."""
    out = P.Prefab(detail=[f.box(0, 64, -120, -64, 0, 128, "fm_bigstone"), f.box(0, 64, 64, 120, 0, 128, "fm_bigstone"),
                           f.box(0, 8, -64, 64, 0, 128, "stone_brick1"), f.box(0, 80, -132, 132, 128, 144, TRIM),
                           f.prism_t([(0, 144), (64, 144), (40, 230), (0, 230)], -112, 112, "fm_bigstone"),
                           f.box(0, 40, -112, 112, 230, height, "fm_bigstone"),
                           f.box(8, 56, -56, 56, 0, 10, "ef_basalt"), f.box(16, 48, -44, 44, 10, 18, "ef_ember")])
    for t, tilt in ((-22, 10), (4, -12), (24, 8)):
        out.detail.append(_strut(f.pt(20, t, 24), f.pt(48, t + tilt, 30), 12, "wood_beam1"))
    out.entities += [P.flame(f.pt(s, t, 18), high) for s, t, high in ((30, -26, 56), (38, 0, 76), (30, 24, 60))]
    for t in (-92, 92):
        out += P.hanging(f.pt(64, t, 8), f.front, "fm_relief", 112, back=TRIM)
    pos = f.pt(96, 0, 72)
    out.entities += [
        point_entity("light", pos, light=230, _color=L.TORCH, wait=0.5, style=L.STYLE_TORCH),
        point_entity("env_glow", f.pt(40, 0, 40), model="sprites/glow_soft", rendercolor=L.EMBER, scale=1.3,
                     renderamt=200),
        point_entity("ambient_sound", f.pt(48, 0, 48), noise="world/torch_loop", volume=0.8, radius=640)]
    return out


def _market(ns: NegativeSpace) -> P.Prefab:
    """Nexus A: the market hall. Stalls and fish counters round an inlaid floor, the hearth in the west wall, the
    gallery in the north-east corner over the Wardens' door, sails hung from a coffered ceiling."""
    x0, y0, x1, y1 = GALLERY
    out = _hearth(P.Frame((-1632, 440, 0), "+x"), 352)
    out += P.hanging((-1591, 440, 238), "+x", "kit_ban_war", 100, back=TIMBER)
    out += _deck((x0, y0, 160), (x1, y1, UP)) + P.stair_flight((x0 - 264, 768, 0), "+x", 128, UP, WOOD)
    # The gallery's boarded parapet is crouch cover: a Warden's second angle on the south door.
    board = {"top": TIMBER, "all": "fm_deck"}
    out += _box((x0, y0, UP), (x1, y0 + 8, UP + 40), board) + _box((x0, y0 + 8, UP), (x0 + 8, 704, UP + 40), board)
    # The fish counters under the gallery's edge: 56 (skill lip), 96, 152, then the gallery: the signature climb.
    out += _box((-1312, 528, 0), (-1248, 592, 56),
                {"top": "fm_deck", "-x": P.SKILL_TRIM, "-y": P.SKILL_TRIM, "all": "fm_crate"})
    out += _crates((-1248, 528, 0), (-1184, 592, 96)) + _crates((-1184, 528, 0), (-1120, 592, 152))
    # Standing cover on the floor, stalls along the walls.
    out += _crates((-1184, 240, 0), (-1088, 304, 96)) + _crate(-1216, 272) + _crate(-1424, 448, 96)
    cask = P.Frame((-1410, 250, 0), "+x")
    out.detail += [cask.box(-56, 56, -40, 40, 0, 12, TIMBER), *_cask(cask, 56, 42, 54)]
    out += _stall(-1376, 64, "+y", 176, "vt_carpet", "fish")
    out += _stall(-864, 290, "-x", 144, "vt_damask", "bales")
    out += P.merge(_barrels((x, y, 0), 1) for x, y in ((-1040, 400), (-1008, 384)))
    out += _crate(-1540, 640)
    for x, y in ((-1480, 176), (-1480, 660), (-1000, 176)):
        out += P.column((x, y), 20, 0, 352, "fm_column", TRIM, 10)
    out += P.column((x0 + 24, y0 + 24), 14, 0, 160, "fm_column", TRIM)
    out += P.floor_inlay((-1300, 400, 0), "fm_medal", 208, "+y", TRIM, disc=True) + P.floor_marker((-1080, 440, 0), "A")
    out += P.merge(P.hanging((x, y, z), s, "fm_sail", 176, back=TIMBER)
                   for x, y, z, s in D.spots(ns, "market", 96, 144, 176, 280, "-x+y-y", 24))
    out += P.plaque((-1200, 64, 64), "+y", "A") + P.plaque((-920, 0, 64), "-y", "A")
    out += P.plaque((-800, 390, 64), "+x", "A")
    out += P.chandelier((-1340, 440, 352), 96, 48, INDOOR) + P.chandelier((-1090, 330, 352), 96, 40, INDOOR)
    out += _bunting((-1480, 176, 300), (-1000, 176, 300)) + _bunting((-1480, 176, 300), (-1480, 660, 300))
    return out + P.wall_torch((-864, 200, 168), "-x", INDOOR) + _lantern_row([(-992, 700)], 160, L.CANDLE, 20)


def _forecourt() -> P.Prefab:
    """The market's forecourt: carts and hay under snow, firs, the fishmonger's sign over the hall's door."""
    out = _cart(-1330, -60) + _heap(-940, -190, 44) + _crate(-930, -36)
    out += _stack((-1060, -224, 0), (-964, -172, 96), "y", 12, "wood_beam1", True)
    out += _fir(-1580, -50) + _fir(-1400, -190, 0, 230) + _barrels((-1240, -200, 0), 2, "fm_snow")
    out += _lamp(-1220, -36)
    return out


def _cart(x: float, y: float) -> P.Prefab:
    """A two-wheeled cart loaded with snowed-in crates: 40 at the bed, 96 at the load."""
    out = _deck((x - 72, y - 30, 24), (x + 72, y + 30, 40)) + _crates((x - 56, y - 28, 40), (x + 40, y + 28, 96), True)
    for e in (1, -1):
        out += _wheel((x, y + e * 36, 26), "y", 26, 6, TIMBER, 4)
    out += _box((x - 66, y - 26, 0), (x + 66, y + 26, 24), "wood_beam1")
    return out + P.Prefab(
        detail=[_strut((x + 72, y + e * 22, 34), (x + 130, y + e * 22, 8), 5, "wood_beam1") for e in (1, -1)])


# ---------------------------------------------------------------------------
# Nexus B: the boathouse and the icebound ship; the ice cellar
# ---------------------------------------------------------------------------

def _icebound_ship() -> P.Prefab:
    """The ship frozen into the boathouse, her deck (z 0) 64 above the ice: a solid clinker hull, bulwarks (crouch
    cover) with gaps at the gangways, higher at the bow, a carved prow with a gilded serpent's head."""
    x0, y0, x1, y1 = HULL
    cx, tip = (x0 + x1) / 2, y0 - 80
    side = {"top": "fm_deck", "all": "fm_deck"}
    bow = [(x0, y0), (cx, tip), (x1, y0)]
    out = P.Prefab(world=[box((x0, y0, ICE), (x1, y1, 0), side),
                          P.solid_between([(x, y, ICE) for x, y in bow], [(x, y, 0) for x, y in bow], side)])
    # Planking: strakes that stand further out the higher they are.
    outline = [(x0, y1), (x0, y0), (cx, tip), (x1, y0), (x1, y1)]
    for z, out_by, colour in ((-52, 3, TIMBER), (-34, 6, "fm_redboard"), (-16, 9, TIMBER)):
        out.detail += [_bulwark(a, b, z, z + 14, 2 * out_by, colour) for a, b in zip(outline, outline[1:])]
    rails = [((x0 + 6, y0), (x0 + 6, 400)), ((x0 + 6, 528), (x0 + 6, y1)), ((x1 - 6, y0), (x1 - 6, 448)),
             ((x1 - 6, 576), (x1 - 6, y1)), ((x0, y1 - 6), (1216, y1 - 6)), ((1344, y1 - 6), (x1, y1 - 6))]
    out.detail += [_bulwark(a, b, 0, 36, 10, "fm_redboard") for a, b in rails]
    out.detail += [_bulwark(a, b, 36, 40, 16, TIMBER) for a, b in rails]
    for corner in (bow[0], bow[2]):                       # the bow's bulwarks rise from 40 to 96 at the stem
        ends = [[(x, y - 6, 0), (x, y + 6, 0), (x, y + 6, top), (x, y - 6, top)]
                for (x, y), top in ((corner, 40), (bow[1], 96))]
        out.detail.append(P.solid_between(ends[0], ends[1], "fm_redboard"))
    neck = [(cx, tip + 6, ICE), (cx, tip - 12, 30), (cx, tip - 26, 92), (cx, tip - 14, 142), (cx, tip + 6, 176),
            (cx, tip - 8, 204)]
    for i, (a, b, w) in enumerate(zip(neck, neck[1:], (26, 26, 24, 21, 20))):
        out.detail.append(_strut(a, b, w, TIMBER if i < 3 else "ef_bronze"))
    out.detail += [_strut((cx, tip - 2, 208), (cx, tip - 52, 192), 24, "ef_bronze"),
                   _strut((cx, tip - 6, 190), (cx, tip - 44, 174), 11, "ef_bronze"),
                   _strut((cx - 7, tip + 4, 212), (cx - 12, tip + 30, 236), 7, "ef_bronze"),
                   _strut((cx + 7, tip + 4, 212), (cx + 12, tip + 30, 236), 7, "ef_bronze")]
    out.detail += [box((cx - 13, tip - 30, 204), (cx + 13, tip - 22, 211), "ak_window")]                 # the eyes
    for i, y in enumerate((290, 336, 382, 556, 602, 648)):
        shield = "{ak_shield" if i % 2 else "{ef_shield"
        out += P.shield((x0 - 6, y, 0), "-x", shield, 40)
        if not 430 < y < 594:
            out += P.shield((x1 + 6, y, 0), "+x", shield, 40)
    return out + _rigging()


def _rigging() -> P.Prefab:
    """The ship's mast in its housing (standing cover), her yard with the half-set sail, shrouds and stays."""
    x0, y0, x1, _ = HULL
    mx, my = (x0 + x1) / 2, 420
    out = P.Prefab(detail=[_framed((mx - 44, my - 28, 0), (mx + 44, my + 28, 96), "vt_panel", "fm_deck"),
                           prism((mx, my), 12, 8, 96, 352, "wood_beam1"),
                           _strut((mx - 118, my, 300), (mx + 118, my, 300), 14, "wood_beam1"),
                           _strut((mx - 112, my, 282), (mx + 112, my, 282), 22, "fm_canvas")])
    out += P.hanging((mx, my - 13, 132), "-y", "fm_sail", 150, back="fm_canvas")
    out += P.hanging((mx, my + 13, 132), "+y", "fm_sail", 150, back="fm_canvas")
    out += P.merge(_lantern_row([(mx + e * 104, my)], 292, L.CANDLE, 40) for e in (1, -1))
    for ex, ey in ((x0 + 6, 300), (x0 + 6, 560), (x1 - 6, 300), (x1 - 6, 600)):
        out.ghost.append(_strut((ex, ey, 40), (mx, my, 330), 3, "fm_canvas"))
    out.ghost.append(_strut((mx, y0 - 70, 170), (mx, my, 336), 3, "fm_canvas"))
    return out


def _boathouse(ns: NegativeSpace) -> P.Prefab:
    """Nexus B: the boathouse. The ship is the cover; walkways at her deck's height run round three sides, the ice
    between is 64 lower. Nets, spars and sails hang from the trusses."""
    out = _icebound_ship()
    out += _deck((896, 704, ICE), (1664, 832, 0)) + _deck((896, 64, ICE), (960, 224, 0))
    out += _deck((1536, 64, ICE), (1664, 704, 0))
    out += _deck((1408, 448, ICE), (1536, 704, 0))
    out += P.stair_flight((960, 608, ICE), "+y", 128, -ICE, WOOD)
    out += P.stair_flight((1056, 144, ICE), "-x", 160, -ICE, WOOD)
    out += P.stair_flight((1056, 464, ICE), "+x", 128, -ICE, WOOD)
    # Cargo on deck, on the walkways and on the ice.
    out += _crate(1200, 592, 96, 0, 56) + _crate(1330, 290, 40) + _crate(1632, 420, 96) + _crate(1632, 484)
    out += _crates((1200, 768, 0), (1296, 832, 96)) + _crates((932, 352, ICE), (996, 448, ICE + 96))
    out += _crate(1440, 200, 96, ICE) + _crate(964, 320, 40, ICE)
    out += _barrels((1450, 780, 0), 3) + _crate(1110, 736, size=56) + _barrels((940, 204, 0), 1)
    for y in (180, 448, 716):                                                         # trusses, icicles under them
        out.detail += [
            box((896, y - 10, 296), (1664, y + 10, 316), TIMBER),
            box((1270, y - 8, 316), (1290, y + 8, 352), TIMBER)]
        for e in (1, -1):
            out.detail += [_strut((1280 + e * 384, y, 232), (1280 + e * 300, y, 300), 14, TIMBER),
                           _strut((1280 + e * 140, y, 312), (1280 + e * 60, y, 350), 12, TIMBER)]
            out += P.ivy((1280 + e * 250, y + 9, 298), "+y", 260, 36, "{fm_icicle")
            out += P.ivy((1280 + e * 250, y - 9, 298), "-y", 260, 36, "{fm_icicle")
    # High windows with the night in them; nets and the harbour's sails under them.
    for x, y, z, s in D.spots(ns, "boathouse", 72, 280, 100, 250, "+x-x", 40):
        out += P.hanging((x, y, z), s, "vt_window", 104, back=TIMBER)
    out += P.merge(P.ivy((x, y, z + 110), s, 150, 110, "{fm_net")
                   for x, y, z, s in D.spots(ns, "boathouse", 150, 160, 110, 250, "+x-x", 40))
    out += P.merge(P.hanging((x, 832, 136), "-y", "fm_sail", 176, back=TIMBER) for x in (1260, 1400, 1540))
    out += _hung_boat(1016, 330)
    for x, y, r, h in ((1500, 420, 46, 14), (920, 580, 40, 16), (1180, 90, 44, 12), (1130, 690, 34, 14),
                       (1516, 84, 40, 16)):                                              # drifted snow
        out.detail.append(_frustum(x, y, ICE, ICE + h, r, r * 0.6, "fm_snow", 7))
    out += P.floor_marker((1090, 330, ICE), "B") + P.floor_marker((1280, 330, 0), "B")
    out += P.plaque((1000, 832, 64), "-y", "B") + P.plaque((896, 260, 40), "+x", "B")
    lamps = [(1090, 180), (1470, 180), (1090, 716), (1470, 716), (1180, 448), (1400, 448)]
    return out + _lantern_row(lamps, 296, ICE_BLUE, 48)


def _hung_boat(x: float, y: float) -> P.Prefab:
    """A rowing boat laid up for the winter, slung from the roof on two chains."""
    out = _boat(P.Frame((x, y, 176), "+y"), 210, 66, 40, "fm_redboard")
    return out + P.merge(P.chain((x, y + e * 70, 352), 140) for e in (1, -1))


def _ice(mins: Sequence[float], maxs: Sequence[float]) -> P.Prefab:
    """Blocks of harbour ice stacked in courses, with dark joints and a dusting of snow."""
    out = [box([m + 3 for m in mins[:2]] + [mins[2]], [m - 3 for m in maxs], "ef_basalt")]
    n, high = round((maxs[1] - mins[1]) / 32), (40, 28, 28)
    z = mins[2]
    for k in range(1 if maxs[2] - mins[2] < 50 else 3):
        for i in range(n):
            y, w, pad = mins[1] + (maxs[1] - mins[1]) * i / n, (maxs[1] - mins[1]) / n, 1 + 2 * ((i + k) % 2)
            out.append(box((mins[0] + pad, y + 1, z + 1), (maxs[0] - pad, y + w - 1, z + high[k]),
                           {"top": "fm_snow", "all": "fm_ice"}))
        z += high[k]
    return P.Prefab(detail=out)


def _cellar() -> P.Prefab:
    """The ice cellar under the row: blocks of harbour ice in straw, a blue glow, icicles."""
    out = P.stair_flight((624, -184, CELLAR), "-y", 160, -CELLAR, "stone_floor1")
    out += P.stair_flight((728, 312, CELLAR), "+x", 144, 112, "stone_floor1")
    out += P.vault_ribs((544, -160, CELLAR), (704, 384, -32), "x", 176, 20, 40, 16, "fm_stone")
    out += _ice((544, -80, CELLAR), (600, 16, CELLAR + 96)) + _ice((544, 16, CELLAR), (600, 72, CELLAR + 40))
    out += _ice((648, 128, CELLAR), (704, 192, CELLAR + 96)) + _barrels((570, 330, CELLAR), 1)
    out += P.merge(
        P.ivy((x, y, -32), s, 160, 36, "{fm_icicle")
        for x, y, s in ((544, 0, "+x"), (544, 200, "+x"), (704, -20, "-x")))
    return out + _lantern_row([(624, -40), (624, 250)], -32, ICE_BLUE, 24)


# ---------------------------------------------------------------------------
# The north: chandlery, sailmaker, the harbour-master's hall, the keepers' yard
# ---------------------------------------------------------------------------

def _chandlery(ns: NegativeSpace) -> P.Prefab:
    """The ship chandler's shop: counters, shelves, rope and lanterns, a ship's wheel over the door."""
    out = P.bookshelf((-720, 1472, 0), "-y", 256, 128) + P.bookshelf((-1120, 1250, 0), "+x", 224, 128)
    out += _box((-880, 1180, 0), (-640, 1228, 34), "fm_panel") + _box((-888, 1172, 34), (-632, 1236, 40), "fm_deck")
    out += _coil(-830, 1204, 40, 2) + P.candles((-680, 1204, 40), INDOOR)
    out += _crates((-480, 1024, 0), (-400, 1104, 96)) + _crate(-1060, 1420, 96) + _crate(-990, 1430)
    out += _barrels((-480, 1410, 0), 4) + _coil(-1050, 1120)
    out += _wheel((-420, 1466, 176), "y", 40, 8, "wood_plank1", 4)
    out += P.floor_inlay((-760, 1320, 0), "fm_rug", 128, "+x", TIMBER)
    out += P.merge(
        P.hanging((x, y, z), s, "fm_window", 96, back=TRIM)
        for x, y, z, s in D.spots(ns, "chandlery", 64, 112, 96, 400, "-y+x"))
    return out + _lantern_row([(-940, 1290), (-700, 1140), (-460, 1240)], 240, L.CANDLE, 72)


def _sailmaker(ns: NegativeSpace) -> P.Prefab:
    """The sailmaker's house: cutting tables below, the sail loft above it with the bridge's north door."""
    out = P.stair_flight((64, 928, 0), "-x", 128, UP, WOOD) + P.railing((-200, 860, UP), (16, 860, UP), texture=TIMBER)
    out += _box((-340, 740, 34), (-180, 836, 40), {"top": "fm_canvas", "all": TIMBER})
    out += _box((-324, 752, 0), (-196, 824, 34), "wood_beam1")
    out += _stack((-60, 640, 0), (36, 704, 96), "x", 16, "fm_canvas") + _crate(-28, 736)
    out += _stack((-480, 944, 0), (-352, 992, 96), "x", 12, "fm_canvas") + _barrels((140, 640, 0), 2)
    out += P.merge(P.hanging((x, 608, 40), "+y", "fm_sail", 112, back="fm_canvas") for x in (-400, -200))
    out += _lantern_row([(-260, 690), (60, 800)], 160, L.CANDLE, 28)
    # The loft: sails hung to dry, a spinning wheel, bales.
    out += P.merge(
        P.hanging((x, y, z), s, "fm_sail", 140, back=TIMBER)
        for x, y, z, s in D.spots(ns, "sail_loft", 80, 26, 140, 260, "+y-y", 32))
    out += _wheel((-440, 940, UP + 48), "y", 40, 8, "wood_plank1", 4)
    out += _box((-460, 920, UP), (-420, 960, UP + 10), TIMBER)
    out += _stack((-300, 700, UP), (-236, 796, UP + 96), "y", 16, "fm_canvas") + _crate(60, 700, 40, UP)
    out += _crate(120, 560, 96, UP)
    out += P.merge(
        P.hanging((x, y, z), s, "fm_window", 96, back=TRIM)
        for x, y, z, s in D.spots(ns, "sail_loft", 64, 48, 100, 260, "+x-x", 40))
    return out + _lantern_row([(-380, 640), (-60, 620), (100, 860)], 352, L.CANDLE, 72)


def _masters_hall() -> P.Prefab:
    """The harbour-master's hall, where the Wardens start: his hearth, the model of the ship, the harbour's arms."""
    out = _hearth(P.Frame((128, 1600, 0), "-y"), 240)
    out += P.floor_inlay((128, 1380, 0), "fm_medal", 176, "+y", TRIM, disc=True)
    out += P.merge(P.banner((x, 1600, 96), "-y", "wardens") for x in (-108, 364))
    out += P.merge(P.hanging((x, 1152, 104), "+y", "fm_sail", 112, back=TIMBER) for x in (-108, 364))
    out += P.Prefab(detail=[_framed((64, 1168, 0), (192, 1232, 40), "vt_panel", "fm_deck")])
    out += _ship(P.Frame((128, 1200, 40), "+x"), 108, 32, 16, 66, (22, 34))
    out += P.bookshelf((-256, 1510, 0), "+x", 128, 144) + P.bookshelf((512, 1240, 0), "-x", 128, 144)
    out += P.hanging((-256, 1190, 112), "+x", "fm_chart", 64, back="ef_bronze")
    return out + P.chandelier((128, 1390, 240), 64, 44, INDOOR)


def _anchor(x: float, y: float) -> P.Prefab:
    """The great anchor on its plinth, the keepers' memorial: standing cover."""
    out = _box((x - 56, y - 40, 0), (x + 56, y + 40, 40), {"top": "fm_snow", "all": "fm_bigstone"})
    bars = [((0, 40), (0, 200), 14), ((-44, 176), (44, 176), 12), ((-62, 96), (-44, 60), 14), ((-44, 60), (0, 44), 16),
            ((0, 44), (44, 60), 16), ((44, 60), (62, 96), 14), ((-74, 88), (-56, 112), 8), ((74, 88), (56, 112), 8)]
    out.detail += [_strut((x + a[0], y, a[1]), (x + b[0], y, b[1]), w, "metal_plate1") for a, b, w in bars]
    out += _wheel((x, y, 210), "y", 14, 6, "metal_plate1", 0)
    return out + _box((x - 28, y - 12, 40), (x + 28, y + 12, 96), "fm_bigstone")


def _keepers() -> P.Prefab:
    """The keepers' yard with the great anchor, firs and a boat laid up for the winter; the lane down to the square."""
    out = _anchor(800, 1440) + _fir(640, 1540) + _fir(1220, 1080) + _fir(1100, 1540, 0, 230)
    out += P.Prefab(detail=[_frustum(1180, 1400, 0, 40, 76, 38, "fm_redboard", 6)])
    out += _stack((944, 1536, 0), (1040, 1598, 96), "y", 12, "wood_beam1", True)
    out += _barrels((620, 1070, 0), 3, "fm_snow") + _crate(1010, 1080, 96, snow=True)
    out += _lamp(730, 1200) + _lamp(560, 700)
    return out + _crates((640, 720, 0), (736, 784, 96), True) + _crate(704, 816)


# ---------------------------------------------------------------------------
# Streets, passages, doors
# ---------------------------------------------------------------------------

def _coopers_climb() -> P.Prefab:
    """Crates under the customs loft's hatch, 56 (skill lip), 96, 152, then the hatch at 176: a second way up to the
    bridge, for those who crouch-jump."""
    trim = {"top": "fm_deck", "+y": P.SKILL_TRIM, "-x": P.SKILL_TRIM, "all": "fm_crate"}
    out = _box((-672, -672, 0), (-608, -608, 56), trim) + _crates((-672, -736, 0), (-608, -672, 96))
    return out + _crates((-672, -800, 0), (-608, -736, 152))


def _streets() -> P.Prefab:
    """The rows on both sides of the customs house and Chandlers' Row with the gallery's link bridge."""
    out = _coopers_climb() + _barrels((-640, -1080, 0), 3, "fm_snow")
    out += _lamp(-810, -560) + _lamp(500, -700) + _lamp(-600, 400)
    out += _crate(672, -1140, 96, snow=True) + _crate(512, -1150, snow=True)
    out += _deck((-800, 640, 160), (-576, 768, UP))
    out += P.merge(P.railing((-800, y, UP), (-576, y, UP), texture=TIMBER) for y in (644, 764))
    out += _crate(-760, 880, 96, snow=True) + _crate(-540, 170, snow=True)
    out += _heap(-800, -484) + _heap(-340, -606, 40) + _heap(236, -606, 40) + _heap(236, 540, 30)
    out += _sledge(-800, -720, "+y") + _sledge(664, -520, "-y")
    return out + _barrels((-740, 200, 0), 2, "fm_snow")


def _net_passage(ns: NegativeSpace) -> P.Prefab:
    """The net loft's passage between the square and the boathouse: nets on racks, floats, a workbench."""
    out = P.merge(P.ivy((x, y, z + 100), s, 128, 100, "{fm_net") for room in ("net_passage", "net_bend", "sm_e")
                  for x, y, z, s in D.spots(ns, room, 128, 48, 100, 200, margin=12))
    out += P.table((660, -96, 0), "+x", 96) + _crate(616, 440, 96) + _barrels((700, 300, 0), 2)
    return out + _lantern_row([(540, -48), (656, 140), (656, 380), (820, 144)], 160, L.CANDLE, 24)


def _doors() -> P.Prefab:
    """Every passage through a wall: a round stone arch in the stone houses, a timber frame in the others."""
    out = P.Prefab()
    for name, mins, maxs, skin, _ in ROOMS:
        if skin not in ("door", "stone_door"):
            continue
        cx, cy = (mins[0] + maxs[0]) / 2, (mins[1] + maxs[1]) / 2
        w, d, h = maxs[0] - mins[0], maxs[1] - mins[1], maxs[2] - mins[2]
        across, width, depth = ("x", w, d) if name in DOORS_NORTH_SOUTH else ("y", d, w)
        if skin == "stone_door":
            out += P.arch((cx, cy, mins[2]), across, width, h - width / 2, h, depth, "round", "fm_stone", "fm_bigstone")
        out += P.door_frame((cx, cy, mins[2]), across, width, h, depth, TIMBER if skin == "door" else TRIM)
    return out


# ---------------------------------------------------------------------------
# Rooms' architecture, light, gameplay
# ---------------------------------------------------------------------------

#: Cornices, wall shafts and ceiling beams of the roofed rooms.
STYLES = {
    "cooperage": D.Style("fm_timber", 16, "wood_beam1", TIMBER, 240, 24, TIMBER, 160, 20),
    "ropewalk": D.Style("fm_timber", 12, None, None, beams="wood_beam1", beam_every=128, beam_size=16),
    "chart": D.Style(TRIM, 16, "fm_column", TRIM, 224, 32),
    "ledger": D.Style("fm_timber", 12),
    "customs": D.Style(TRIM, 12, beams=TIMBER, beam_every=192, beam_size=16),
    "customs_loft": D.Style("fm_timber", 12, "wood_beam1", TIMBER, 240, 20, TIMBER, 192, 20),
    "fish_house": D.Style("fm_timber", 12, beams=TIMBER, beam_every=150, beam_size=16),
    "market": D.Style(TRIM, 20, "fm_column", TRIM, 256, 36),
    "boathouse": D.Style("fm_timber", 16, "wood_beam1", TIMBER, 256, 28),
    "net_passage": D.Style("fm_timber", 12, beams=TIMBER, beam_every=112, beam_size=14),
    "net_bend": D.Style("fm_timber", 12, beams=TIMBER, beam_every=112, beam_size=14),
    "sailmaker": D.Style("fm_timber", 12, beams=TIMBER, beam_every=144, beam_size=16),
    "sail_loft": D.Style("fm_timber", 14, "wood_beam1", TIMBER, 240, 20, TIMBER, 176, 20),
    "chandlery": D.Style(TRIM, 16, "wood_beam1", TIMBER, 256, 28),
    "master": D.Style(TRIM, 16, "fm_column", TRIM, 256, 32),
}

#: Colour of the fill light of the roofed rooms; the others get the cosy default.
FILL_COLOURS = {
    "boathouse": ICE_FILL, "water_gate": ICE_FILL, "cellar": ICE_FILL, "cel_stair": ICE_FILL, "cel_low": ICE_FILL,
    "cel_e": ICE_FILL, "sea_door": ICE_FILL, "fish_house": L.NEUTRAL, "master": L.NEUTRAL}

#: Rooms that want more or less of it: dark floors and stairs up, doors next to the bright boathouse down.
FILL_LIFT = {
    "chart": 1.4, "sailmaker": 1.3, "sail_well": 2.0, "a_north": 2.2, "bridge_s": 1.3, "bridge_n": 1.3,
    "square_w": 1.3, "square_e": 1.4, "forecourt": 1.2, "boathouse": 1.15, "master": 0.9, "a_loft": 0.6,
    "sail_w": 0.6, "a_south": 0.8, "market_row": 1.15, "keepers_yard": 0.4,
    "net_bend": 0.75, "b_west": 0.4, "b_north": 0.4, "water_gate": 0.4, "sea_door": 0.4}

#: Rooms filled only where the net shed and the loft stair leave the grid free.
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
        mins, maxs = FILL_AREAS.get(a.name, (a.mins, a.maxs))
        L.fill_lights(m, mins, maxs, _fill_recipe(a), DAWN if a.sky else FILL_COLOURS.get(a.name, COSY))
    L.site_light(m, (-1240, 440, 0), "A", INDOOR)
    L.site_light(m, (1280, 432, 0), "B", INDOOR)


def _gameplay() -> P.Prefab:
    """Spawns, buy zones, the two Nexuses, the bots' hints."""
    return P.merge([
        P.spawns("covenant", COVENANT_SPAWNS, COVENANT_EXITS), P.buy_zone(*COVENANT_ZONE, "covenant"),
        P.spawns("wardens", WARDEN_SPAWNS, WARDEN_EXITS), P.buy_zone(*WARDEN_ZONE, "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"), P.sandbox_start((-330, 60, 0), 270), P.hints(HINTS),
    ])


def build() -> MapFile:
    """The whole map. The rooms are dressed on the playable space alone, so the scenery cannot change them."""
    m = MapFile(TITLE)
    ns = negative_space()
    built = negative_space()
    _add_scenery(built)
    m.world(built.build())
    P.merge(D.dress(ns, room, style) for room, style in STYLES.items()).place(m)
    for front in FRONTS:
        _house_fronts(ns, front).place(m)
    for area in (_customs_house, _cooperage, _market, _boathouse, _chandlery, _sailmaker, _net_passage):
        area(ns).place(m)
    for part in (_square(), _fountain(), _bridge(), _cove(), _customs_yard(), _ropewalk_and_chart_room(),
                 _fish_house(), _quay(), _basin(), _forecourt(), _cellar(), _masters_hall(), _keepers(), _streets(),
                 _doors(), _roofs(), _harbour(), _gameplay()):
        part.place(m)
    _lights(m, ns)
    return m
