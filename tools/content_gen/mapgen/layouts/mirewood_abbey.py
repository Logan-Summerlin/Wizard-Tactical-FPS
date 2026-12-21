"""mirewood_abbey: Mirewood Abbey, a ruined monastery in a marsh (pre-alpha map).

Brief: docs/design/maps-prealpha.md §3; sizes and timings PREALPHA_PLAN §4.2;
rules P1-P46 docs/design/map-design-principles.md. A bright overcast
(``sky_mire``): soft, nearly shadowless daylight over the cloister garth, the
roofless nave and the marsh; fill lights and fixtures in the roofed ranges.

Plan (+X east, +Y north; floor z = 0 unless noted, sky at z = 512)::

  y
  2100 [ transept ]==w_pass==[w_range]==== n_pass ====[e_range]==e_pass==[ scriptorium hall ]
       [ (rotation)]          [  |  ]   [ DORMITORY ]  [  |  ]          [ stair to gallery  ]
  1500   crossing             [  |  ]===[ W spawn  ]===[  |  ]             |  scr_n
       [ roofless   ]  side   [  |  ]   (doors W, E)   [  |  ]       [ SCRIPTORIUM: NEXUS B ]
  1000 [ nave:      ]--chapel [cl_nw]                  [cl_ne]       [ gallery N + E (+176) ]
       [ NEXUS A    ]         [  CLOISTER: arcade ring round the garth (MID), ]   |    |
   400 [ triforium  ]=tri_stair [ bell-tower stump in the middle               ]=parlour=+ scr_w
       [ ledge (E)  ]=slype====[                                                ]  |  cellar stair
     0 [            ]          [ chapter passage (SW): the contested mid choke  ]  |  (barricade)
       [ fallen     ]                   |                                    undercroft (z -128,
  -700 [ columns    ]           [ chapter house ]                            flooded, one bend)
       [ narthex ]--porch(barricade)   |                                         |
 -1000 west door  spur (strafe gap)   pass_s                                 sluice house
       |          ditch               [ outer cellar ]                           |
       boardwalk W                    |                                     causeway E
 -2400 boardwalk S ---- boathouse --[ LANDING: Covenant spawn ]-- tollhouse -- causeway S
       (marsh water behind fences)    (boats in the mere)        (marsh water behind fences)
      x -2800              -1200        0                1200                    2800

Callouts: Landing (Covenant spawn), Boathouse, Boardwalk (S and W legs), Spur,
Ditch, Narthex, Porch, Nave (Nexus A), Chapel (the nave's side chapel),
Triforium, Crossing, Transept, Slype, Cellar, Pass, Chapter (chapter house),
Choke (the chapter passage), Garth, Arcade (north / south / east / west walk),
Stump (the bell tower's stump), Ranges (west / east range), North Pass,
Dormitory (Warden spawn), Tollhouse, Causeway (S and E legs), Sluice,
Undercroft (south and north legs), Cellar Stair, Parlour, Scriptorium
(Nexus B), Gallery, Scriptorium Hall.

Lanes: A main = boardwalk -> narthex -> nave (long hall with a side cubby);
mid = cellar -> pass -> chapter house -> chapter passage -> cloister, then
the slype (A) or the parlour (B); B main = causeway -> sluice -> flooded
undercroft (underpass) -> scriptorium. The Wardens' rotation is the north
pass behind the dormitory (transept - ranges - scriptorium hall); it never
crosses the garth (P17).

Motifs (map-design-principles §4): long hall with a side cubby (the nave and
its chapel), ring room / fog yard (the cloister: an arcade ring round a
768 x 768 garth; one 288 u fog cloud beside the stump cuts the garden in two,
the ring always has a second way round), underpass (the undercroft, one bend,
shallow water), drop-down one-way (the triforium ledge, 192 above the nave),
catwalk loop (the scriptorium gallery on two sides with stairs at both ends),
split approaches by breakables (P29).

Sites. A, the nave (open, warm). Entrances: the narthex door (288, main),
the crossing (288, rotation), the slype door (192: the one entrance a 256 wall
seals, P25) and the triforium door (288, a drop-down). Anchor: the crossing's
east corner; a forward hold behind the tomb by the narthex door; exposed
hold: the side chapel (the splash nook); post-plants behind the fallen column
and the altar wall. B, the scriptorium (tight, cool). Entrances: the west door (288), where the
parlour (mid) and the undercroft (main, up the cellar stair) meet in front of
the site; the hall door (192, rotation: with it B has two sealable entrances,
a P25 deviation taken for balance); and the boarded undercroft stair head in
the south-east (288, breakable: P29's second way in). Two 96 screens face the
west and south doors; the east gallery is a perch with a parapet toward the
west door. The Nexus is in the room's north half.

Skill routes (all on ``kit_skill``, P23):

1. Signature: the strafe-jump gap (220, kit 216-224) on the broken spur of the boardwalk
   (from boardwalk S at x -2272 to the narthex porch). It cuts the boardwalk's
   corner to the narthex: about 2.5 s saved once the porch barricade is
   down. A missed jump lands in shallow water; the ditch leads back to the
   boardwalk.
2. Rubble crouch-jumps (56 / 112 / 168) from the nave floor onto the
   triforium ledge: an off-angle over the nave without the slype stair.
3. Fireball step (128) onto the bell tower's stump in the garth: the
   off-angle over mid.
4. Crouch-jump (56) onto the dry sluice walk along the undercroft's east wall:
   a quiet way through the loud water.

Breakables (P29): the narthex porch (second way into the narthex; the first is
the west door) and the boarded undercroft stair head in the scriptorium's
south-east (B's second way in from the undercroft).

Landmarks: the moored boats (landing), the slipway boat (boathouse), the
broken spur (marsh), the high altar and the side chapel's candles (nave), the
bell tower's stump and two yews (garth), the round pillar (chapter house),
the dormitory's beds and banners, the sluice gate (sluice house), the copying
desks and green lamps (scriptorium).

Light plan: the overcast recipe with the direction and colour of
``SKY_LIGHTS["sky_mire"]`` (tools/content_gen/assets/sky.py: veiled sun at
azimuth 60, elevation 38 -> angle 240, pitch -38, colour 222 230 214) and the
recipe's bright sky dome; fill lights in every roofed room; warm braziers and
candles at A, cool glass lamps at B.

Timings, measured by the game's map rules (navmesh paths at 240 u/s):
Covenant -> A 25.1 s, -> B 26.5 s (the parlour and undercroft legs bent and
lengthened in the second pass), Wardens -> A 10.6 s, -> B 11.4 s, rotation
21.5 s, mid lead 4.1 s (3.4 s bunny-hopping), longest sightline 2,850 u,
navmesh envelope 5,696 x 4,712 u; spawn sight 0 / 0.

Bot balance (Normal bots of 2026-12-21, 20 matches from seed 1000 and 20 from
seed 2000): Covenant 55.1% (A 50.8%, B 60.8%) and 64.4% (A 58.3%, B 70.7%);
together 60.0% (A 54.5%, B 66.4%). B's 77.5% before that date came from the
bots, not the map (docs/design/bots.md 5: a bot aimed at the hidden chest of an
enemy whose head showed, a carrier fought with the seed in its hand). A
redesign of B tried on that day (a loft over the parlour with a parapet, a
192 west door, a second Warden door) measured worse with the corrected bots
(64.4% together, B 74.2%) and was not kept.
"""

from __future__ import annotations

from dataclasses import replace

from ..brushes import box, prism, stairs
from ..mapfile import MapFile, brush_entity, point_entity
from ..negspace import NegativeSpace
from .. import lighting as L
from .. import prefabs as P

NAME = "mirewood_abbey"
TITLE = "Mirewood Abbey"
SKY = "sky_mire"

SKY_Z = 512                 # one sky height (P41: walls >= 384 round every outdoor area)
ENV_MINS = (-3456, -3392, -256)
ENV_MAXS = (3712, 2240, 576)
POOL_Z = -96                # the marsh beside the walks: scenery behind fences and a full-height clip
WATER_TOP = -8              # marsh water surface
UC_Z = -128                 # undercroft floor
UC_WATER = UC_Z + 24        # shallow wading water (24 deep): nobody swims
DITCH_Z = -80               # the spur's channel and the ditch
DITCH_WATER = DITCH_Z + 24
GAP = 220                   # the signature strafe-jump gap (kit: 216-224, movement-metrics table J)
TRIFORIUM_Z = 192           # the nave's triforium ledge (drop-down one-way, P24 safe fall)
GALLERY_Z = 176             # the scriptorium gallery

# The overcast recipe turned to the painted sky's veiled sun (SKY_LIGHTS["sky_mire"]).
MW = replace(L.OVERCAST, minlight=96, fill=L.Fixture(240, 0.5),
             sun={"angle": 240, "pitch": -38, "_light": 170, "_color": (222, 230, 214),
                  "_ambient": 600, "_ambient_color": (206, 216, 214), "_penumbra": 8})
GLASS_LAMP = (110, 200, 205)  # B's blue-green glass lamps

# Theme rows: (floor, wall, ceiling).
LANDING = ("mw_flag", "mw_stone", "mw_stone")
POOL = ("mw_mud", "mw_stone", "mw_stone")
BOARDS = ("mw_board", "mw_stone", "mw_stone")
SHED = ("mw_board", "mw_plaster", "mw_board")
SPUR = ("mw_mud", "mw_stone", "mw_stone")
NARTHEX = ("mw_reeds", "mw_stone", "mw_board")
NAVE = ("mw_flag", "mw_stone", "mw_stone")
CHAPEL = ("mw_flag", "mw_plaster", "mw_plaster")
SLYPE = ("mw_board", "mw_plaster", "mw_board")
HALL = ("mw_flag", "mw_plaster", "mw_board")
STONE = ("mw_flag", "mw_stone", "mw_stone")
DORM = ("mw_board", "mw_plaster", "mw_board")
CHAPTER = ("mw_flag", "mw_plaster", "mw_stone")
UNDER = ("mw_mud", "mw_stone", "mw_stone")
SCRIPT = ("mw_flag", "mw_plaster", "mw_board")
CAUSEWAY = ("mw_flag", "mw_stone", "mw_stone")

# name, mins, maxs, theme, open sky. The first box listed owns an overlap.
AIR = [
    # Covenant: the landing and its three exits --------------------------------
    ("landing", (-512, -2784, 0), (512, -2208, SKY_Z), LANDING, True),
    ("land_pool", (-512, -2784, POOL_Z), (512, -2592, 0), POOL, False),
    ("land_w", (-576, -2400, 0), (-512, -2208, 192), LANDING, False),
    ("land_e", (512, -2592, 0), (576, -2416, 192), LANDING, False),
    ("cellar_door", (-512, -2208, 0), (-320, -2144, 192), STONE, False),
    # A main: boathouse, boardwalk, spur and ditch, narthex ---------------------
    ("boathouse", (-1152, -2656, 0), (-576, -2208, 256), SHED, False),
    ("bh_w", (-1216, -2624, 0), (-1152, -2432, 192), SHED, False),
    ("boardwalk_s", (-2752, -2816, 0), (-1216, -2272, SKY_Z), BOARDS, True),
    ("bws_pool", (-2752, -2816, POOL_Z), (-1216, -2624, 0), POOL, False),
    ("boardwalk_w", (-2880, -2272, 0), (-2560, -768, SKY_Z), BOARDS, True),
    ("bww_pool", (-2880, -2272, POOL_Z), (-2752, -768, 0), POOL, False),
    ("spur", (-2368, -2272, DITCH_Z), (-2176, -1152, SKY_Z), SPUR, True),
    ("ditch", (-2144, -2272, DITCH_Z), (-1984, -1568, SKY_Z), SPUR, True),
    ("channel", (-2176, -1792, DITCH_Z), (-2144, -1568, SKY_Z), SPUR, True),
    ("porch", (-2368, -1152, 0), (-2176, -1088, 192), NARTHEX, False),
    ("west_door", (-2560, -1024, 0), (-2368, -832, 224), NARTHEX, False),
    ("narthex", (-2368, -1088, 0), (-1792, -704, 288), NARTHEX, False),
    ("nave_door", (-2080, -704, 0), (-1792, -640, 256), NAVE, False),
    # Nexus A: the roofless nave, its side chapel, triforium, crossing, transept
    ("nave", (-2368, -640, 0), (-1792, 1472, SKY_Z), NAVE, True),
    ("side_chapel", (-2496, 1024, 0), (-2368, 1216, 224), CHAPEL, False),
    ("nave_e", (-1792, 64, 0), (-1728, 256, 176), SLYPE, False),
    ("tri_door", (-1792, 288, TRIFORIUM_Z), (-1728, 576, 320), STONE, False),
    ("crossing", (-2224, 1472, 0), (-1936, 1536, 256), HALL, False),
    ("transept", (-2368, 1536, 0), (-1600, 2048, 320), HALL, False),
    # Mid -> A: the slype (an S) and the triforium stair -----------------------
    ("slype_w", (-1728, 64, 0), (-1280, 256, 192), SLYPE, False),
    ("slype_mid", (-1280, 64, 0), (-1088, 512, 192), SLYPE, False),
    ("slype_e", (-1088, 320, 0), (-640, 512, 192), SLYPE, False),
    ("tri_stair", (-1728, 288, 0), (-1280, 576, 352), STONE, False),
    ("cl_w", (-640, 320, 0), (-576, 512, 192), SLYPE, False),
    # Statue niches (P37 landmarks; their statues stand out of the lanes).
    ("niche_nave_s", (-2432, -416, 0), (-2368, -320, 192), NAVE, False),
    ("niche_nave_n", (-2432, 400, 0), (-2368, 496, 192), NAVE, False),
    ("niche_ch_w", (-512, -1024, 0), (-448, -928, 192), CHAPTER, False),
    ("niche_ch_e", (448, -1024, 0), (512, -928, 192), CHAPTER, False),
    ("niche_slype", (-1024, 512, 0), (-928, 576, 192), SLYPE, False),
    # Mid: cellar, pass, chapter house, chapter passage, cloister ---------------
    ("cellar", (-640, -2144, 0), (640, -1824, 224), STONE, False),
    ("cellar_n", (256, -1824, 0), (448, -1760, 192), STONE, False),
    ("pass_s", (256, -1760, 0), (448, -1216, 224), STONE, False),
    ("chapter", (-448, -1216, 0), (448, -704, 288), CHAPTER, False),
    ("chapter_pass", (-448, -704, 0), (-256, -160, 224), STONE, False),
    ("cloister", (-576, -160, 0), (576, 992, SKY_Z), STONE, True),
    # Wardens: ranges, dormitory, north pass -----------------------------------
    ("w_pass", (-1600, 1536, 0), (-960, 1728, 192), HALL, False),
    ("w_range", (-960, 800, 0), (-640, 1824, 224), HALL, False),
    ("cl_nw", (-640, 800, 0), (-576, 992, 192), HALL, False),
    ("dorm_w", (-640, 1152, 0), (-448, 1344, 192), DORM, False),
    ("dorm", (-448, 1120, 0), (448, 1568, 256), DORM, False),
    ("dorm_e", (448, 1152, 0), (640, 1344, 192), DORM, False),
    ("n_pass", (-640, 1632, 0), (640, 1824, 192), HALL, False),
    ("e_range", (640, 800, 0), (960, 1824, 224), HALL, False),
    ("e_pass", (960, 1536, 0), (1600, 1728, 192), HALL, False),
    ("scr_hall", (1600, 1536, 0), (2432, 2112, 320), HALL, False),
    # Mid -> B: the parlour (an S) and the cellar stair -------------------------
    ("cl_e", (576, -32, 0), (640, 160, 192), SLYPE, False),
    ("parlour", (640, -32, 0), (1152, 160, 192), SLYPE, False),
    ("parlour_mid", (1152, -32, 0), (1344, 1088, 192), SLYPE, False),
    ("parlour_e", (1344, 896, 0), (1536, 1088, 192), SLYPE, False),
    ("parlour_s", (1536, 704, 0), (1664, 1088, 192), SLYPE, False),
    ("scr_w", (1664, 704, 0), (1728, 992, 192), SLYPE, False),
    ("cellar_stair", (1344, 256, UC_Z), (1856, 448, 192), UNDER, False),
    # B main: tollhouse, causeway, sluice, undercroft --------------------------
    ("tollhouse", (576, -2656, 0), (1152, -2208, 256), SHED, False),
    ("th_e", (1152, -2400, 0), (1216, -2208, 192), SHED, False),
    ("causeway_s", (1216, -2816, 0), (3008, -2208, SKY_Z), CAUSEWAY, True),
    ("cws_pool", (1216, -2816, POOL_Z), (3008, -2624, 0), POOL, False),
    ("causeway_e", (2816, -2208, 0), (3136, -1152, SKY_Z), CAUSEWAY, True),
    ("cwe_pool", (3008, -2208, POOL_Z), (3136, -1152, 0), POOL, False),
    ("sluice_door", (2816, -1152, 0), (3008, -1088, 224), STONE, False),
    ("sluice", (2240, -1088, 0), (3008, -640, 256), STONE, False),
    ("uc_stair_s", (2304, -640, UC_Z), (2560, -448, 256), UNDER, False),
    ("uc_s", (2304, -448, UC_Z), (2560, 256, 96), UNDER, False),
    ("uc_n", (1856, 256, UC_Z), (2560, 448, 96), UNDER, False),
    ("uc_stair_n", (2016, 448, UC_Z), (2304, 640, 192), UNDER, False),
    # Nexus B: the scriptorium and its doors -----------------------------------
    ("scriptorium", (1728, 640, 0), (2432, 1472, 352), SCRIPT, False),
    ("scr_n", (2208, 1472, 0), (2400, 1536, 176), HALL, False),
]

CONNECTIONS = [
    ("landing", "land_pool"), ("landing", "land_w"), ("landing", "land_e"), ("landing", "cellar_door"),
    ("land_w", "boathouse"), ("boathouse", "bh_w"), ("bh_w", "boardwalk_s"), ("boardwalk_s", "bws_pool"),
    ("boardwalk_s", "boardwalk_w"), ("boardwalk_w", "bww_pool"),
    ("boardwalk_s", "spur"), ("boardwalk_s", "ditch"), ("spur", "channel"), ("channel", "ditch"), ("spur", "porch"),
    ("porch", "narthex"), ("boardwalk_w", "west_door"), ("west_door", "narthex"), ("narthex", "nave_door"),
    ("nave_door", "nave"), ("nave", "side_chapel"), ("nave", "nave_e"), ("nave", "tri_door"),
    ("nave", "crossing"), ("crossing", "transept"), ("nave_e", "slype_w"), ("tri_door", "tri_stair"),
    ("slype_w", "slype_mid"), ("slype_mid", "slype_e"), ("slype_mid", "tri_stair"), ("slype_e", "cl_w"),
    ("cl_w", "cloister"), ("nave", "niche_nave_s"), ("nave", "niche_nave_n"), ("chapter", "niche_ch_w"),
    ("chapter", "niche_ch_e"), ("slype_e", "niche_slype"),
    ("cellar_door", "cellar"), ("cellar", "cellar_n"), ("cellar_n", "pass_s"), ("pass_s", "chapter"),
    ("chapter", "chapter_pass"), ("chapter_pass", "cloister"),
    ("transept", "w_pass"), ("w_pass", "w_range"), ("w_range", "cl_nw"), ("cl_nw", "cloister"),
    ("w_range", "dorm_w"), ("dorm_w", "dorm"), ("dorm", "dorm_e"), ("dorm_e", "e_range"),
    ("w_range", "n_pass"), ("n_pass", "e_range"),
    ("e_range", "e_pass"), ("e_pass", "scr_hall"), ("scr_hall", "scr_n"),
    ("scr_n", "scriptorium"),
    ("cloister", "cl_e"), ("cl_e", "parlour"), ("parlour", "parlour_mid"), ("parlour_mid", "parlour_e"),
    ("parlour_e", "parlour_s"), ("parlour_s", "scr_w"), ("scr_w", "scriptorium"), ("parlour_mid", "cellar_stair"),
    ("cellar_stair", "uc_n"),
    ("landing", "land_e"), ("land_e", "tollhouse"), ("tollhouse", "th_e"), ("th_e", "causeway_s"),
    ("causeway_s", "cws_pool"), ("causeway_s", "causeway_e"), ("causeway_e", "cwe_pool"),
    ("causeway_e", "sluice_door"), ("sluice_door", "sluice"),
    ("sluice", "uc_stair_s"), ("uc_stair_s", "uc_s"), ("uc_s", "uc_n"), ("uc_n", "uc_stair_n"),
    ("uc_stair_n", "scriptorium"),
]

# The open marsh beyond the railings of the outdoor lanes (the outer side; the
# abbey's own walls stay on the inner side): each stretch is an upper sky box
# with sky walls (the horizon) over a lower box of water whose floor is the sky
# texture too (seen through the water it reads as the sky's reflection, and it
# is not a playable floor). The navmesh does not change: a clip on the railing.
FAR = [
    ("land_far", (-512, -3296), (512, -2784)),
    ("bws_far", (-2752, -3328), (-1216, -2816)),
    ("sw_far", (-3392, -3328), (-2752, -2272)),
    ("bww_far", (-3392, -2272), (-2880, -768)),
    ("cws_far", (1216, -3328), (3008, -2816)),
    ("se_far", (3008, -3328), (3648, -2208)),
    ("cwe_far", (3136, -2208), (3648, -1152)),
]
# Water slots under the two lane ends that open onto the marsh, so no hidden
# ground under a walk touches the marsh's horizon walls.
AIR += [("bws_end", (-2752, -2624, POOL_Z), (-2736, -2272, 0), POOL, False),
        ("cws_end", (2992, -2624, POOL_Z), (3008, -2208, 0), POOL, False)]
CONNECTIONS += [("bws_end", "boardwalk_s"), ("bws_end", "sw_far_lo"), ("bws_end", "bws_pool"),
                ("cws_end", "causeway_s"), ("cws_end", "se_far_lo"), ("cws_end", "cws_pool")]
for _name, (_x0, _y0), (_x1, _y1) in FAR:
    AIR.append((_name, (_x0, _y0, 0), (_x1, _y1, SKY_Z), (SKY, SKY, SKY), True))
    AIR.append((_name + "_lo", (_x0, _y0, POOL_Z), (_x1, _y1, 0), (SKY, "mw_mud", SKY), False))
CONNECTIONS += [(n, n + "_lo") for n, _, _ in FAR] + [
    ("land_far", "landing"), ("land_far_lo", "land_pool"),
    ("bws_far", "boardwalk_s"), ("bws_far_lo", "bws_pool"), ("bws_far", "sw_far"), ("bws_far_lo", "sw_far_lo"),
    ("sw_far", "boardwalk_s"), ("sw_far_lo", "bws_pool"), ("sw_far", "boardwalk_w"), ("sw_far_lo", "bww_pool"),
    ("sw_far", "bww_far"), ("sw_far_lo", "bww_far_lo"), ("bww_far", "boardwalk_w"), ("bww_far_lo", "bww_pool"),
    ("cws_far", "causeway_s"), ("cws_far_lo", "cws_pool"), ("cws_far", "se_far"), ("cws_far_lo", "se_far_lo"),
    ("se_far", "causeway_s"), ("se_far_lo", "cws_pool"), ("se_far", "causeway_e"), ("se_far_lo", "cwe_pool"),
    ("se_far", "cwe_far"), ("se_far_lo", "cwe_far_lo"), ("cwe_far", "causeway_e"), ("cwe_far_lo", "cwe_pool"),
]

# Gameplay volumes.
COV_ZONE = ((-512, -2592, 0), (512, -2208, 128))
WAR_ZONE = ((-448, 1120, 0), (448, 1568, 128))
COV_SPAWNS = [(-128, -2336), (0, -2336), (128, -2336), (-64, -2448), (64, -2448)]
WAR_SPAWNS = [(-128, 1440), (0, 1440), (128, 1440), (-64, 1344), (64, 1344)]
SITE_A = ((-2336, 832, 0), (-1824, 1344, 128))
SITE_B = ((1856, 1008, 0), (2304, 1456, 128))
A_CENTRE = (-2080, 1088)
B_CENTRE = (2080, 1232)
MID_CHOKE = (-352, -224)

HINTS = [
    # Nexus A: plant spots, Warden holds (anchor at the crossing, the east stump,
    # the exposed chapel), Covenant post-plants, retakes from the transept and the slype.
    (P.PLANT, P.BOTH, -2080, 1088), (P.PLANT, P.BOTH, -2240, 928),
    (P.COVER, P.WARDENS, -1872, 1408), (P.COVER, P.WARDENS, -2432, 1120),
    (P.COVER, P.WARDENS, -1888, 1184), (P.COVER, P.WARDENS, -1920, -400),
    (P.COVER, P.COVENANT, -1984, 592), (P.COVER, P.COVENANT, -2272, 1296),
    (P.RETAKE, P.WARDENS, -2080, 1792), (P.RETAKE, P.WARDENS, -1504, 160),
    # Nexus B: anchor on the east gallery behind its parapet, holds behind the
    # two screens that face the attacker doors and under the north gallery;
    # post-plants by the west door and the south stair.
    (P.PLANT, P.BOTH, 2080, 1264), (P.PLANT, P.BOTH, 1968, 1136),
    (P.COVER, P.WARDENS, 2368, 1056, GALLERY_Z + 16), (P.COVER, P.WARDENS, 2000, 1440),
    (P.COVER, P.WARDENS, 1968, 1000), (P.COVER, P.WARDENS, 2176, 1072),
    (P.COVER, P.COVENANT, 1824, 768), (P.COVER, P.COVENANT, 2368, 760),
    (P.RETAKE, P.WARDENS, 1888, 1840), (P.RETAKE, P.WARDENS, 1600, 960),
    # Chokes: the contested mid choke (the chapter passage's north mouth), the
    # narthex west door, the undercroft bend, the slype.
    (P.CHOKE, P.BOTH, MID_CHOKE[0], MID_CHOKE[1]), (P.CHOKE, P.BOTH, -2464, -928),
    (P.CHOKE, P.BOTH, 2208, 352, UC_Z), (P.CHOKE, P.BOTH, -1504, 160),
    # Sniper spots: down the nave from the triforium, along the boardwalk, the cloister's NE corner.
    (P.SNIPER, P.BOTH, -1856, -64, TRIFORIUM_Z), (P.SNIPER, P.BOTH, -2656, -896),
    (P.SNIPER, P.BOTH, 480, 896),
]


def negative_space() -> NegativeSpace:
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture=SKY, filler="mw_stone")
    for name, mins, maxs, (floor, wall, ceil), sky in AIR:
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil, sky=sky)
    ns.check_connections(CONNECTIONS)
    return ns


def build() -> MapFile:
    m = MapFile(TITLE)
    ns = negative_space()
    m.world(_skip_hidden(ns.build(), ns.air))
    L.apply(m, MW, (0, 400, 448))
    L.map_params(m, MW, (0, 400, 128), SKY)
    parts: list[P.Prefab] = []
    for step in (_game, _landing, _marsh, _narthex_and_nave, _slype, _mid_lane, _cloister, _warden_side,
                 _range_pillars,
                 _parlour, _causeway_and_undercroft, _scriptorium, _dress_interiors, _dress_marsh,
                 _open_marsh):
        parts += step()
    P.merge(parts).place(m)
    _lights(m)
    return m


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------


def _skip_hidden(brushes: list, air: list) -> list:
    """Texture ``skip`` on every structural face that touches no air box.

    The open marsh puts sky-walled solid next to ordinary solid; qbsp keeps
    the faces between solid and sky brushes, so without this the tops of the
    hidden solid under the horizon would be drawn, lit and counted as floor
    (kit gap: NegativeSpace gives such faces its fill texture)."""
    for b in brushes:
        lo, hi = b.mins, b.maxs
        for f in b.faces:
            n = f.normal
            k = max(range(3), key=lambda i: abs(n[i]))
            at = hi[k] if n[k] > 0 else lo[k]
            o = [i for i in range(3) if i != k]
            touches = any((a.mins[k] == at if n[k] > 0 else a.maxs[k] == at)
                          and all(min(a.maxs[i], hi[i]) - max(a.mins[i], lo[i]) > 0 for i in o) for a in air)
            if not touches:
                f.texture = "skip"
    return brushes

def _air(name: str):
    for row in AIR:
        if row[0] == name:
            return row[1], row[2]
    raise KeyError(name)


def mere(x0: float, y0: float, x1: float, y1: float, edge: tuple) -> list[P.Prefab]:
    """Marsh water in the pool box x0..x1, y0..y1 (scenery), fenced off along
    ``edge`` ((ax, ay), (bx, by), side) with a clip wall up to the sky so
    nobody falls in (the brief: the marsh is not a place to get stuck)."""
    (ax, ay), (bx, by), side = edge
    water = P.water_pool((x0, y0, POOL_Z), (x1, y1, WATER_TOP), "*mw_water")
    fence = P.fence((ax, ay, 0), (bx, by, 0), texture="mw_board", post_every=192)
    if ax == bx:
        clip = box((ax - 8 if side < 0 else ax, min(ay, by), 0), (ax if side < 0 else ax + 8, max(ay, by), SKY_Z),
                   "clip")
    else:
        clip = box((min(ax, bx), ay - 8 if side < 0 else ay, 0), (max(ax, bx), ay if side < 0 else ay + 8, SKY_Z),
                   "clip")
    return [water, fence, P.Prefab(world=[clip])]


def boat(cx: float, cy: float, z: float, length: float = 256, beam: float = 96, along: str = "x") -> P.Prefab:
    """A flat-bottomed punt: hull sides, thwarts and a stern bench (detail)."""
    f = P.Frame((cx, cy, z), "+x" if along == "x" else "+y")
    hl, hb = length / 2, beam / 2
    hull = {"all": "mw_board"}
    det = [f.box(-hl, hl, -hb, hb, 0, 8, hull),
           f.box(-hl, hl, -hb, -hb + 8, 8, 40, hull), f.box(-hl, hl, hb - 8, hb, 8, 40, hull),
           f.box(-hl, -hl + 8, -hb, hb, 8, 40, hull), f.box(hl - 8, hl, -hb, hb, 8, 40, hull),
           f.box(-24, -8, -hb, hb, 24, 32, "wood_beam1"), f.box(hl - 48, hl - 8, -hb, hb, 20, 28, "wood_beam1")]
    return P.Prefab(detail=det)


def fallen_column(cx: float, cy: float, along: str, length: float, z: float = 0) -> P.Prefab:
    """A column lying on the floor: an octagon 40 across (crouch cover, P32)."""
    f = P.Frame((cx, cy, z), "+x" if along == "x" else "+y")
    r = P.COVER_CROUCH / 2
    k = 8
    octagon = [(-k, 0), (k, 0), (r, r - k), (r, r + k), (k, 2 * r), (-k, 2 * r), (-r, r + k), (-r, r - k)]
    return P.Prefab(detail=[f.prism_s(octagon, -length / 2, length / 2, "mw_stone")])


def stump(cx: float, cy: float, height: float = P.COVER_STAND, radius: float = 28) -> P.Prefab:
    """A broken pier (standing cover) with its base."""
    return P.column((cx, cy), radius, 0, height, "mw_stone", "mw_trim")


def skill_block(x0: float, y0: float, x1: float, y1: float, top: float, lip: str, z: float = 0) -> P.Prefab:
    """A world block whose lip face (``lip``) wears the skill trim (P23)."""
    return P.Prefab(world=[box((x0, y0, z), (x1, y1, z + top), {lip: P.SKILL_TRIM, "top": "mw_stone",
                                                                 "all": "mw_stone"})])


def slab(x0: float, y0: float, x1: float, y1: float, z0: float, z1: float, top: str = "mw_board",
         side: str = "wood_beam1") -> P.Prefab:
    """A walkway slab (galleries, ledges, landings): a world brush players stand on."""
    return P.Prefab(world=[box((x0, y0, z0), (x1, y1, z1), {"top": top, "all": side})])


def _wall_box(a: tuple, b: tuple, facing: str, z0: float, z1: float, depth: float, tex) -> object:
    """A strip on the wall face from ``a`` to ``b`` (an axis-aligned line on
    the face), ``depth`` deep into the room along ``facing``."""
    dx, dy = P.FACINGS[facing]
    if dx:
        x0, x1 = sorted((a[0], a[0] + dx * depth))
        return box((x0, min(a[1], b[1]), z0), (x1, max(a[1], b[1]), z1), tex)
    y0, y1 = sorted((a[1], a[1] + dy * depth))
    return box((min(a[0], b[0]), y0, z0), (max(a[0], b[0]), y1, z1), tex)


def dress(a: tuple, b: tuple, facing: str, height: float, bay: float = 0, string: float = 0,
          spring: float = 0) -> P.Prefab:
    """A wall face from ``a`` to ``b`` (facing into the room): a plinth course
    with a moss band above it, an optional string course at ``string``, and
    with ``bay`` pilasters every ``bay`` units carrying blind arches that
    spring at ``spring`` (all detail; 16 deep at most, so lanes keep their
    width)."""
    det = [_wall_box(a, b, facing, 0, 16, 8, {"top": "mw_trim", "all": "mw_trim"}),
           _wall_box(a, b, facing, 16, 40, 3, "mw_reeds")]
    if string:
        det.append(_wall_box(a, b, facing, string, string + 8, 8, "mw_trim"))
    out = P.Prefab(detail=det)
    if not bay:
        return out
    along = "x" if a[1] == b[1] else "y"
    k = 0 if along == "x" else 1
    lo, hi = sorted((a[k], b[k]))
    n = max(1, int(round((hi - lo) / bay)))
    step = (hi - lo) / n
    dx, dy = P.FACINGS[facing]
    top = string or height
    for i in range(n + 1):
        c = lo + i * step
        c0, c1 = max(lo, c - 16), min(hi, c + 16)
        pa = (c0, a[1]) if along == "x" else (a[0], c0)
        pb = (c1, a[1]) if along == "x" else (a[0], c1)
        out.detail.append(_wall_box(pa, pb, facing, 0, top, 16, "mw_stone"))
    for i in range(n):
        c = round(lo + (i + 0.5) * step)
        width = int(step - 32) // 16 * 16
        rise = width // 2
        if spring and spring + rise <= top:
            centre = (c, a[1] + 4 * dy, 0) if along == "x" else (a[0] + 4 * dx, c, 0)
            out = out + P.arch(centre, along, width, spring, top, 8, "round", wall="mw_stone", trim="mw_trim")
    return out


def statue(x: float, y: float, facing: str, candle: bool = False) -> P.Prefab:
    """A saint on a plinth (40, crouch cover; the figure tops out at 152)."""
    f = P.Frame((x, y, 0), facing)
    oct_lo = [(14, 0), (10, 10), (-10, 10), (-14, 0), (-10, -10), (10, -10)]
    det = [f.box(-24, 24, -24, 24, 0, P.COVER_CROUCH, {"top": "mw_trim", "all": "mw_stone"}),
           f.prism_z(oct_lo, 40, 128, "mw_stone"), f.box(-6, 6, -6, 6, 128, 148, "mw_plaster"),
           f.box(6, 14, -16, 16, 96, 104, "mw_stone")]
    out = P.Prefab(detail=det)
    return out + P.candles(f.pt(18, 10, P.COVER_CROUCH), MW) if candle else out


def tomb(x: float, y: float, along: str, length: float = 112, candle: bool = False) -> P.Prefab:
    """A tomb chest (40, crouch cover) with a carved effigy on its lid."""
    f = P.Frame((x, y, 0), "+x" if along == "x" else "+y")
    hl = length / 2
    out = P.Prefab(detail=[f.box(-hl, hl, -24, 24, 0, P.COVER_CROUCH, {"top": "mw_trim", "all": "mw_stone"}),
                           f.box(-hl + 12, hl - 12, -12, 12, P.COVER_CROUCH, P.COVER_CROUCH + 6, "mw_plaster")])
    if candle:
        out = out + P.candles(f.pt(hl - 6, 16, P.COVER_CROUCH), MW)
    return out


def masonry(x: float, y: float, seed: int, height: float = P.COVER_CROUCH) -> P.Prefab:
    """Fallen masonry: a broken block of the vault (40 or 96)."""
    return P.boulder((x, y, 0), 40, height, texture="mw_stone", seed=seed)


def dead_tree(x: float, y: float, z: float = POOL_Z, height: float = 352, seed: int = 0) -> P.Prefab:
    """A dead marsh tree: a bare trunk and three snapped branches (scenery)."""
    det = [prism((x, y), 12, 8, z, z + height, "wood_beam1")]
    sx, sy = (1, 0) if seed % 2 else (0, 1)
    for i, (h, ln) in enumerate(((0.5, 72), (0.68, 56), (0.84, 40))):
        d = 1 if i % 2 == 0 else -1
        zb = round(z + height * h)
        a0, a1 = sorted((0, d * ln))
        if sx:
            det.append(box((x + a0, y - 4, zb), (x + a1, y + 4, zb + 8), "wood_beam1"))
        else:
            det.append(box((x - 4, y + a0, zb), (x + 4, y + a1, zb + 8), "wood_beam1"))
    return P.Prefab(detail=det)


def reeds(x: float, y: float, z: float = POOL_Z, count: int = 6) -> P.Prefab:
    """A clump of ``count`` reeds standing in the marsh water (scenery)."""
    offs = [(0, 0, 112), (14, 6, 96), (-12, 10, 120), (8, -14, 104), (-6, -10, 88), (18, -4, 80)][:count]
    return P.Prefab(detail=[box((x + dx - 2, y + dy - 2, z), (x + dx + 2, y + dy + 2, z + h), "mw_reeds")
                            for dx, dy, h in offs])


def lantern_post(x: float, y: float, arm: str) -> P.Prefab:
    """A mooring post in the water with a lantern on an arm (the marsh's
    landmarks every 384 or so; ``arm`` points toward the walk)."""
    dx, dy = P.FACINGS[arm]
    post = box((x - 6, y - 6, POOL_Z), (x + 6, y + 6, 112), "wood_beam1")
    bar = box((min(x, x + dx * 28) - (0 if dx else 3), min(y, y + dy * 28) - (3 if dx else 0), 104),
              (max(x, x + dx * 28) + (0 if dx else 3), max(y, y + dy * 28) + (3 if dx else 0), 112), "wood_beam1")
    return P.Prefab(detail=[post, bar]) + P.hanging_lantern((x + dx * 24, y + dy * 24, 104), 24, MW)


def ruined_arch(cx: float, cy: float, across: str, span: float, pier: float = 48, depth: float = 64,
                segments: int = 8) -> P.Prefab:
    """A freestanding ruined arch over a walk: two piers (standing cover at
    the edges of the lane) and a round arch with a broken lintel."""
    spring, rise = 160, span // 2
    top = spring + rise + 16
    hd = depth / 2
    if across == "y":
        piers = [box((cx - hd, cy - span / 2 - pier, 0), (cx + hd, cy - span / 2, top + 48), "mw_stone"),
                 box((cx - hd, cy + span / 2, 0), (cx + hd, cy + span / 2 + pier, top + 32), "mw_stone"),
                 box((cx - hd, cy - span / 2 - pier, top), (cx + hd, cy + span / 4, top + 40), "mw_stone")]
    else:
        piers = [box((cx - span / 2 - pier, cy - hd, 0), (cx - span / 2, cy + hd, top + 48), "mw_stone"),
                 box((cx + span / 2, cy - hd, 0), (cx + span / 2 + pier, cy + hd, top + 32), "mw_stone"),
                 box((cx - span / 2 - pier, cy - hd, top), (cx + span / 4, cy + hd, top + 40), "mw_stone")]
    return P.Prefab(detail=piers) + P.arch((cx, cy, 0), across, span, spring, top, depth, "round",
                                            wall="mw_stone", trim="mw_trim", segments=segments)


def net_rack(x: float, y: float, along: str) -> P.Prefab:
    """Fishing nets drying on a rack in the water (scenery)."""
    f = P.Frame((x, y, POOL_Z), "+x" if along == "x" else "+y")
    return P.Prefab(detail=[f.box(-56, -48, -4, 4, 0, 176, "wood_beam1"), f.box(48, 56, -4, 4, 0, 176, "wood_beam1"),
                            f.box(-56, 56, -4, 4, 168, 176, "wood_beam1"), f.box(-48, 48, -1, 1, 64, 168, "{grate1")])


# ---------------------------------------------------------------------------
# Areas
# ---------------------------------------------------------------------------

def _game() -> list[P.Prefab]:
    return [
        P.spawns("covenant", COV_SPAWNS, 90), P.buy_zone(*COV_ZONE, "covenant"),
        P.spawns("wardens", WAR_SPAWNS, 270), P.buy_zone(*WAR_ZONE, "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"),
        P.sandbox_start((96, 96, 0), 90), P.hints(HINTS),
        P.floor_marker((A_CENTRE[0], A_CENTRE[1], 0), "A", border="mw_trim"),
        P.floor_marker((B_CENTRE[0], B_CENTRE[1], 0), "B", border="mw_trim"),
        # Breakables (P29): the narthex porch and the undercroft's cellar door.
        P.barricade((-2272, -1096, 0), "x", 192, 176, texture="mw_board"),
        # The undercroft's old stair head into the scriptorium is boarded: the
        # undercroft now climbs the cellar stair and meets the parlour at the
        # one west door; fire reopens the stair head as a second way in (P29).
        P.barricade((2160, 632, 0), "x", 288, 192, texture="mw_board"),
    ]


def _landing() -> list[P.Prefab]:
    out = mere(-512, -2784, 512, -2592, ((-512, -2592), (512, -2592), -1))
    out += [
        boat(-224, -2688, WATER_TOP - 16), boat(208, -2704, WATER_TOP - 16, 224, 80),
        P.banner((128, -2208, 128), "-y", "covenant"), P.banner((320, -2208, 128), "-y", "covenant"),
        P.crate_stack((-416, -2288, 0), "tall"), P.crate_stack((416, -2288, 0), "low"),
        P.barrels((384, -2496, 0), 3, sides="wood_beam1"),
        P.crate((-416, -2512, 0), 64, P.COVER_CROUCH),
        P.door_frame((-416, -2176, 0), "x", 192, 192, 64, "mw_trim"),
        P.door_frame((-544, -2304, 0), "y", 192, 192, 64, "mw_trim"),
        P.door_frame((544, -2504, 0), "y", 176, 192, 64, "mw_trim"),
    ]
    # Boathouse: a punt on its slipway, nets and crates; tollhouse: the toll counter.
    out += [boat(-864, -2528, 0, 288, 96), P.crate_stack((-1056, -2304, 0), "wide"),
            P.beams((-1152, -2656, 0), (-576, -2208, 256), "y", 192, texture="wood_beam1"),
            P.table((864, -2272, 0), "+x", 128), P.crate_stack((688, -2560, 0), "tall"),
            P.barrels((1040, -2560, 0), 2, sides="wood_beam1"),
            P.beams((576, -2656, 0), (1152, -2208, 256), "y", 192, texture="wood_beam1")]
    return out


def _marsh() -> list[P.Prefab]:
    """Boardwalk S and W, the broken spur (signature strafe gap) and its ditch."""
    out = mere(-2752, -2816, -1216, -2624, ((-2752, -2624), (-1216, -2624), -1))
    out += mere(-2880, -2272, -2752, -768, ((-2752, -2272), (-2752, -768), -1))
    # Boardwalk cover (P31: a piece every 384-768): fish crates, a net rack, a hut corner.
    out += [P.crate_stack((-1536, -2336, 0), "low"), P.crate_stack((-1984, -2560, 0), "tall"),
            P.boulder((-2560, -2400, 0), 48, P.COVER_CROUCH, seed=2),
            P.crate_stack((-2592, -1856, 0), "tall"), P.crate_stack((-2720, -1344, 0), "low"),
            P.barrels((-2736, -1056, 0), 2, sides="wood_beam1"),
            P.tree((-2688, -2752, POOL_Z), trunk=10, leaves="mw_reeds"),
            P.tree((-2816, -1856, POOL_Z), trunk=10, leaves="mw_reeds")]
    # The spur: two platforms, the gap between them over the channel (P22: 192).
    sx0, sx1 = -2368, -2176
    gap_lo, gap_hi = -1792, -1792 + GAP
    out += [slab(sx0, -2272, sx1, gap_lo, DITCH_Z, 0, "mw_board", "mw_stone"),
            slab(sx0, gap_hi, sx1, -1152, DITCH_Z, 0, "mw_board", "mw_stone"),
            P.skill_gap((-2272, gap_lo, 0), "+y", GAP, 192, body="mw_board"),
            P.water_pool((sx0, gap_lo, DITCH_Z), (sx1, gap_hi, DITCH_WATER), "*mw_water"),
            # The ditch: three steps down from the boardwalk, wading water, a way back for a missed jump.
            P.Prefab(world=stairs((-2064, -2176, DITCH_Z), "-y", 160, 16, 24, 4, "mw_stone")),
            P.water_pool((-2144, -2176, DITCH_Z), (-1984, -1568, DITCH_WATER), "*mw_water"),
            P.water_pool((-2176, gap_lo, DITCH_Z), (-2144, gap_hi, DITCH_WATER), "*mw_water")]
    # Broken boardwalk stubs at the gap's lips and posts standing in the water.
    for y in (gap_lo + 48, gap_lo + 120):
        out.append(P.Prefab(detail=[box((-2352, y, DITCH_Z), (-2336, y + 16, 24), "wood_beam1"),
                                    box((-2208, y, DITCH_Z), (-2192, y + 16, 24), "wood_beam1")]))
    return out


def _narthex_and_nave() -> list[P.Prefab]:
    out = [
        P.beams((-2368, -1088, 0), (-1792, -704, 288), "x", 192, texture="wood_beam1"),
        P.door_frame((-2464, -928, 0), "y", 192, 224, 192, "mw_trim"),
        P.arch((-1936, -672, 0), "x", 288, 96, 256, 64, "round", wall="mw_stone", trim="mw_trim"),
        P.arch((-2080, 1504, 0), "x", 288, 96, 256, 64, "round", wall="mw_stone", trim="mw_trim"),
        P.plaque((-2176, -704, 64), "-y", "A"), P.plaque((-1736, 256, 48), "+x", "A"),
        P.plaque((-2272, 1536, 64), "+y", "A"),
        P.bench((-2000, -1024, 0), "+y", 160, back=True),
        P.low_wall((-1904, -864, 0), (-1904, -768, 0), P.COVER_STAND, texture="mw_stone", cap="mw_trim"),
    ]
    # Nave piers: the west row stands to the clerestory, the east row carries the
    # triforium; some are broken to standing-cover stumps.
    for y in (-448, -96, 608, 960, 1312):
        out.append(P.column((-2304, y), 24, 0, 448, "mw_stone", "mw_trim"))
    for y in (-448, 608, 960, 1312):
        out.append(P.column((-1856, y), 24, 0, TRIFORIUM_Z - 16, "mw_stone", "mw_trim"))
    for x in (-2368, -1792):
        for y in (-256, 352, 1120):
            out.append(P.buttress((x, y, 192), "+x" if x < -2000 else "-x", 64, 256, 48, "mw_stone"))
    # Lane cover down the nave (P31) and the site's cover (P13: 3 standing, 2 crouch).
    out += [fallen_column(-2160, -256, "y", 192), stump(-2048, 96), fallen_column(-1984, 592, "x", 224),
            stump(-2208, 880), stump(-1952, 1264), fallen_column(-2016, 960, "x", 160),
            P.low_wall((-2304, 1296), (-2176, 1296), P.COVER_CROUCH, texture="mw_stone", cap="mw_trim"),
            # The high altar at the crossing (landmark) and two warm braziers.
            P.Prefab(world=[box((-2352, 1344, 0), (-2272, 1440, P.COVER_STAND), {"top": "mw_trim",
                                                                                 "all": "mw_stone"})]),
            P.brazier((-2320, 1248, 0), MW), P.brazier((-1840, 1424, 0), MW),
            # Side chapel: altar and candles (warm; the splash nook).
            P.Prefab(world=[box((-2496, 1072, 0), (-2448, 1168, P.COVER_CROUCH), {"top": "mw_trim",
                                                                                  "all": "mw_stone"})]),
            P.candles((-2472, 1120, P.COVER_CROUCH), MW),
            P.arch((-2368, 1120, 0), "y", 192, 96, 224, 32, "round", wall="mw_stone", trim="mw_trim")]
    # The triforium ledge (drop-down one-way, P24) with a parapet broken in the
    # middle, and the rubble crouch-jumps up to it (skill route 2).
    out += [slab(-1920, -128, -1792, 576, TRIFORIUM_Z - 16, TRIFORIUM_Z, "mw_flag", "mw_stone"),
            P.parapet((-1912, -128, TRIFORIUM_Z), (-1912, 128, TRIFORIUM_Z), 16, texture="mw_stone", cap="mw_trim"),
            P.parapet((-1912, 384, TRIFORIUM_Z), (-1912, 576, TRIFORIUM_Z), 16, texture="mw_stone", cap="mw_trim"),
            skill_block(-1920, -320, -1792, -272, P.LEDGE_CROUCH_JUMP, "-y"),
            skill_block(-1920, -272, -1792, -224, 2 * P.LEDGE_CROUCH_JUMP, "-y"),
            skill_block(-1920, -224, -1792, -128, 3 * P.LEDGE_CROUCH_JUMP, "-y")]
    # The crossing and transept (the Wardens' way in): torches and benches.
    out += [P.wall_torch((-2368, 1792, 176), "+x", MW), P.wall_torch((-1600, 1904, 176), "-x", MW),
            P.bench((-2208, 1984, 0), "-y", 192, back=True), P.bench((-1824, 1984, 0), "-y", 192, back=True),
            P.beams((-2368, 1536, 0), (-1600, 2048, 320), "y", 192, texture="wood_beam1"),
            P.banner((-1984, 2048, 160), "-y", "wardens")]
    return out


def _slype() -> list[P.Prefab]:
    """Mid -> A: an S of passages, and the stair up to the triforium."""
    out = [P.Prefab(world=stairs((-1280, 432, 0), "-x", 288, 16, 24, 12, "mw_stone", landing=160)),
           P.arch((-1760, 160, 0), "y", 192, 80, 176, 64, "round", wall="mw_stone", trim="mw_trim"),
           P.crate_stack((-1184, 448, 0), "low"), P.barrels((-1600, 96, 0), 2, sides="wood_beam1")]
    return out


def _mid_lane() -> list[P.Prefab]:
    """Covenant side of mid: the outer cellar, the pass, the chapter house and its passage."""
    out = [P.crate_stack((-448, -1920, 0), "wide"), P.barrels((128, -2064, 0), 3, sides="wood_beam1"),
           P.crate_stack((512, -2048, 0), "tall"), P.crate_stack((352, -1440, 0), "low"),
           P.vault_ribs((-640, -2144, 0), (640, -1824, 224), "y", 256, rise=48, texture="mw_stone"),
           # Chapter house: stone benches round the walls, the round pillar (landmark), a lectern.
           P.column((0, -960), 48, 0, 288, "mw_stone", "mw_trim"),
           P.bench((-416, -960, 0), "+x", 320), P.bench((416, -960, 0), "-x", 320),
           P.crate((192, -1120, 0), 64, P.COVER_STAND, {"top": "mw_trim", "all": "mw_stone"}),
           P.vault_ribs((-448, -1216, 0), (448, -704, 288), "y", 224, rise=64, texture="mw_stone"),
           P.arch((-352, -176, 0), "x", 192, 112, 224, 32, "round", wall="mw_stone", trim="mw_trim")]
    return out


def _cloister() -> list[P.Prefab]:
    """Mid: the arcade ring round the garth. Walks 192 wide, roofed at 224 (a
    lean-to of slate); the garth 768 square with the bell tower's stump."""
    gx0, gy0, gx1, gy1 = -384, 32, 384, 800
    roof = 224
    out: list[P.Prefab] = []
    # Arcades on the four garth edges: 4 bays of 184 on 32 piers (768 each side).
    for start, along in (((gx0, gy0, 0), "+x"), ((gx0, gy1, 0), "+x"), ((gx0, gy0, 0), "+y"), ((gx1, gy0, 0), "+y")):
        out.append(P.arcade(start, along, 4, 184, 112, roof, depth=32, pier=32, wall="mw_stone", trim="mw_trim"))
    # Dwarf walls (40, crouch cover) in the end bays; the two middle bays of each side stay open.
    for a, b in (((gx0 + 32, gy0), (gx0 + 184, gy0)), ((gx1 - 184, gy0), (gx1 - 32, gy0)),
                 ((gx0 + 32, gy1), (gx0 + 184, gy1)), ((gx1 - 184, gy1), (gx1 - 32, gy1)),
                 ((gx0, gy0 + 32), (gx0, gy0 + 184)), ((gx0, gy1 - 184), (gx0, gy1 - 32)),
                 ((gx1, gy0 + 32), (gx1, gy0 + 184)), ((gx1, gy1 - 184), (gx1, gy1 - 32))):
        out.append(P.low_wall((a[0], a[1], 0), (b[0], b[1], 0), P.COVER_CROUCH, 24, texture="mw_stone", cap="mw_trim"))
    # Walk roofs (world: they shade the walks and close the ring's top) and slate lean-tos.
    walks = [(-576, -160, 576, gy0 + 16), (-576, gy1 - 16, 576, 992), (-576, gy0 + 16, gx0 + 16, gy1 - 16),
             (gx1 - 16, gy0 + 16, 576, gy1 - 16)]
    for x0, y0, x1, y1 in walks:
        out.append(P.Prefab(world=[box((x0, y0, roof), (x1, y1, roof + 16),
                                       {"bottom": "mw_board", "all": "mw_slate"})]))
    out += [P.Prefab(detail=[box((-576, -160, roof + 16), (576, gy0 - 64, roof + 64), "mw_slate"),
                             box((-576, gy1 + 64, roof + 16), (576, 992, roof + 64), "mw_slate"),
                             box((-576, gy0 - 64, roof + 16), (gx0 - 64, gy1 + 64, roof + 64), "mw_slate"),
                             box((gx1 + 64, gy0 - 64, roof + 16), (576, gy1 + 64, roof + 64), "mw_slate")])]
    # The garth: reeds and grass, the bell tower's stump (fireball step, skill
    # route 3), two yews, two tombs (crouch cover), low hedges.
    out += [P.Prefab(detail=[box((gx0 + 16, gy0 + 16, 0), (gx1 - 16, gy1 - 16, 2), "mw_reeds")]),
            P.fireball_step((0, 336, 2), "+y", 128, 160, 160, body="mw_stone"),
            P.tree((-224, 608, 2), leaves="mw_reeds"), P.tree((224, 192, 2), leaves="mw_reeds"),
            P.Prefab(world=[box((-256, 160, 2), (-160, 224, P.COVER_CROUCH), {"top": "mw_trim", "all": "mw_stone"}),
                            box((160, 576, 2), (256, 640, P.COVER_CROUCH), {"top": "mw_trim", "all": "mw_stone"})]),
            P.bush((-256, 400, 2), 28, "mw_reeds"), P.bush((256, 400, 2), 28, "mw_reeds"),
            ]
    return out


def _warden_side() -> list[P.Prefab]:
    out = [P.banner((-128, 1568, 128), "-y", "wardens"), P.banner((128, 1568, 128), "-y", "wardens"),
           P.beams((-448, 1120, 0), (448, 1568, 256), "x", 192, texture="wood_beam1")]
    # Dormitory beds (16 high: steps, not cover) along the walls, and a chest.
    for x in (-352, -192, 192, 352):
        out.append(P.Prefab(detail=[box((x - 40, 1488, 0), (x + 40, 1568, 16), {"top": "mw_plaster",
                                                                                "all": "wood_beam1"})]))
    out += [P.crate((0, 1184, 0), 64, P.COVER_CROUCH, "wood_beam1"), P.candles((0, 1184, P.COVER_CROUCH), MW),
            P.beams((-960, 800, 0), (-640, 1824, 224), "x", 256, texture="wood_beam1"),
            P.beams((640, 800, 0), (960, 1824, 224), "x", 256, texture="wood_beam1"),
            P.wall_torch((-960, 1280, 176), "+x", MW, sound=False),
            P.arcane_lantern((960, 1280, 176), "-x", MW, colour=GLASS_LAMP)]
    return out


def _range_pillars() -> list[P.Prefab]:
    """The chimney stacks of the dormitory's warming rooms in the two ranges:
    they break the sight line along the north pass (P9)."""
    return [P.Prefab(world=[box((x - 48, 1600, 0), (x + 48, 1760, 224), "mw_stone")]) for x in (-800, 800)]


def _parlour() -> list[P.Prefab]:
    """Mid -> B: an S of passages and the cellar stair down to the undercroft."""
    return [P.Prefab(world=stairs((1536, 352, UC_Z), "-x", 192, 16, 24, 8, "mw_stone")),
            P.crate_stack((1248, 64, 0), "low"), P.barrels((1376, 1040, 0), 2, sides="wood_beam1"),
            P.plaque((1600, 704, 64), "+y", "B"),
            P.door_frame((1696, 848, 0), "y", 288, 192, 64, "mw_trim")]


def _causeway_and_undercroft() -> list[P.Prefab]:
    out = mere(1216, -2816, 3008, -2624, ((1216, -2624), (3008, -2624), -1))
    out += mere(3008, -2208, 3136, -1152, ((3008, -2208), (3008, -1152), 1))
    out += [P.crate_stack((1664, -2560, 0), "tall"), P.boulder((2048, -2560, 0), 48, P.COVER_STAND, seed=5),
            P.crate_stack((2400, -2336, 0), "low"), P.crate_stack((2848, -1856, 0), "tall"),
            P.crate_stack((2976, -1440, 0), "low"),
            P.tree((2944, -2752, POOL_Z), trunk=10, leaves="mw_reeds"),
            P.tree((3072, -1856, POOL_Z), trunk=10, leaves="mw_reeds"),
            # Sluice house: the sluice gate (landmark) and its wheel housing.
            P.Prefab(world=[box((2240, -1088, 0), (2304, -768, P.COVER_STAND), {"top": "mw_trim",
                                                                                "all": "mw_stone"})]),
            P.Prefab(detail=[box((2272, -960, P.COVER_STAND), (2288, -896, 224), "metal_plate1"),
                             box((2856, -800, 0), (3008, -784, 224), "{grate1")]),
            P.crate_stack((2496, -960, 0), "low"),
            # Undercroft: stairs down at the south, up at the north, the shallow water.
            P.Prefab(world=stairs((2432, -448, UC_Z), "-y", 256, 16, 24, 8, "mw_stone")),
            P.Prefab(world=stairs((2160, 448, UC_Z), "+y", 288, 16, 24, 8, "mw_stone")),
            P.water_pool((2304, -448, UC_Z), (2560, 256, UC_WATER), "*mw_water"),
            P.water_pool((1856, 256, UC_Z), (2560, 448, UC_WATER), "*mw_water"),
            P.water_pool((1536, 256, UC_Z), (1856, 448, UC_WATER), "*mw_water"),
            # The dry sluice walk (skill route 4): a 56 ledge along the east wall.
            skill_block(2496, -320, 2560, 192, P.LEDGE_CROUCH_JUMP, "-x", UC_Z),
            P.vault_ribs((2304, -448, UC_Z), (2560, 256, 96), "x", 192, rise=40, texture="mw_stone"),
            P.plaque((2016, 560, 48), "+x", "B")]
    # Undercroft cover (P31): casks standing in the water, clear of the sluice walk.
    out += [P.barrels((2336, -160, UC_Z), 2, sides="wood_beam1"), P.barrels((2480, 336, UC_Z), 2, sides="wood_beam1")]
    return out


def _scriptorium() -> list[P.Prefab]:
    x0, y0, x1, y1 = 1728, 640, 2432, 1472
    out = [
        # Gallery on the north and east walls, one stair at the west end: the east
        # gallery is a perch over the south stair that attackers cannot walk up to.
        slab(x0, 1344, x1, y1, GALLERY_Z, GALLERY_Z + 16),
        slab(2304, 904, x1, 1344, GALLERY_Z, GALLERY_Z + 16),
        P.Prefab(world=stairs((1792, 1080, 0), "+y", 128, 16, 24, 12, "mw_board")),
        P.railing((2304, 904, GALLERY_Z + 16), (2432, 904, GALLERY_Z + 16), texture="wood_beam1"),
        P.railing((1856, 1344, GALLERY_Z + 16), (2304, 1344, GALLERY_Z + 16), texture="wood_beam1"),
        P.railing((2304, 904, GALLERY_Z + 16), (2304, 1344, GALLERY_Z + 16), texture="wood_beam1"),
        # Desks (crouch cover), shelves (standing cover), the lectern.
        P.table((2208, 1120, 0), "+x", 128),
        # Screens (96, standing cover) that face the two attacker doors, and the
        # gallery anchor's parapet: it hides the anchor from the west door and
        # leaves it the south stair.
        P.low_wall((2112, 1008, 0), (2240, 1008, 0), P.COVER_STAND, texture="mw_stone", cap="mw_trim"),
        P.low_wall((1920, 944, 0), (1920, 1056, 0), P.COVER_STAND, texture="mw_stone", cap="mw_trim"),
        P.Prefab(detail=[box((2304, 992, GALLERY_Z + 16), (2320, 1120, GALLERY_Z + 16 + P.COVER_STAND),
                             {"top": "mw_trim", "all": "mw_stone"})]),
        P.bookshelf((2000, 1400, 0), "-y", 128, 128, books="vt_books"),
        P.bookshelf((2176, 1400, 0), "-y", 96, 128, books="vt_books"),
        P.plaque((2144, 1536, 64), "+y", "B"),
        # Scriptorium hall: the copyists' long tables and a lamp.
        P.table((1824, 1888, 0), "+x", 160), P.table((2176, 1888, 0), "+x", 160),
        P.bench((1824, 1840, 0), "+y", 160), P.bench((2176, 1840, 0), "+y", 160),
        P.arcane_lantern((2432, 1824, 176), "-x", MW, colour=GLASS_LAMP),
        P.beams((x0, y0, 0), (x1, y1, 352), "x", 192, texture="wood_beam1"),
    ]
    # Glass windows (fullbright mw_glass) above head height, and the cool lamps.
    for x in (1824, 2016, 2208):
        out.append(P.decal((x, 640, 192), "+y", "mw_glass", 64, 128))
    for y in (800, 1056):
        out.append(P.decal((2432, y, 224), "-x", "mw_glass", 64, 96))
    out += [P.arcane_lantern((1728, 1024, 176), "+x", MW, colour=GLASS_LAMP),
            P.arcane_lantern((2432, 736, 160), "-x", MW, colour=GLASS_LAMP),
            P.arcane_lantern((2016, 1472, 320), "-y", MW, colour=GLASS_LAMP)]
    return out


def _corbel_candles(x: float, y: float, facing: str, z: float = 120) -> P.Prefab:
    """A stone corbel on a wall with a cluster of candles on it."""
    dx, dy = P.FACINGS[facing]
    lo = (min(x, x + 20 * dx) - (0 if dx else 12), min(y, y + 20 * dy) - (12 if dx else 0), z - 8)
    hi = (max(x, x + 20 * dx) + (0 if dx else 12), max(y, y + 20 * dy) + (12 if dx else 0), z)
    return P.Prefab(detail=[box(lo, hi, "mw_trim")]) + P.candles((x + 10 * dx, y + 10 * dy, z), MW)


def _dress_interiors() -> list[P.Prefab]:
    """The drowned abbey's rooms: plinth, moss and string courses, pilasters
    with blind arches in the passages, statues in niches, tombs, broken pews
    and fallen masonry (one head-high and one or two chest-high pieces on
    every long line)."""
    nave_s = 352            # the nave's string course (above the triforium door)
    out = [
        # Chapter passage (the mid choke): blind arcades either side, candles.
        dress((-448, -704), (-448, -160), "+x", 224, bay=272, spring=80),
        dress((-256, -704), (-256, -160), "-x", 224, bay=272, spring=80),
        _corbel_candles(-432, -432, "+x"), _corbel_candles(-272, -432, "-x"),
        # Slype: blind arcades, a broken pew (chest-high), a saint (head-high) at the jog.
        dress((-1728, 64), (-1280, 64), "+y", 192, bay=224, spring=80),
        dress((-1728, 256), (-1280, 256), "-y", 192, bay=224, spring=80),
        dress((-1088, 64), (-1088, 320), "-x", 192, bay=256, spring=64),
        dress((-1088, 320), (-640, 320), "+y", 192, bay=224, spring=80),
        dress((-1088, 512), (-1024, 512), "-y", 192), dress((-928, 512), (-640, 512), "-y", 192),
        P.bench((-1504, 96, 0), "+y", 128, back=True), statue(-1120, 96, "-x"), statue(-976, 552, "-y", candle=True),
        _corbel_candles(-1504, 240, "-y"), _corbel_candles(-864, 336, "+y"),
        # Nave: plinth, moss and string courses on every face, saints in the
        # west niches, tombs and broken pews down the south lane, fallen vault.
        dress((-2368, -640), (-2368, -416), "+x", 512, string=nave_s),
        dress((-2368, -320), (-2368, 400), "+x", 512, string=nave_s),
        dress((-2368, 496), (-2368, 1024), "+x", 512, string=nave_s),
        dress((-2368, 1216), (-2368, 1472), "+x", 512, string=nave_s),
        dress((-1792, -640), (-1792, 64), "-x", 512, string=nave_s),
        dress((-1792, 256), (-1792, 1472), "-x", 512, string=nave_s),
        dress((-2368, -640), (-2080, -640), "+y", 512, string=nave_s),
        dress((-2368, 1472), (-2224, 1472), "-y", 512, string=nave_s),
        dress((-1936, 1472), (-1792, 1472), "-y", 512, string=nave_s),
        statue(-2400, -368, "+x", candle=True), statue(-2400, 448, "+x", candle=True),
        tomb(-2224, -480, "y", candle=True), tomb(-1968, -448, "x"),
        P.bench((-2064, -96, 0), "+y", 128, back=True), P.bench((-2176, 352, 0), "+y", 160, back=True),
        masonry(-2272, -560, 3), masonry(-2240, 704, 6),
        # Narthex: courses, a blind arcade on the east wall, a tomb, a saint, rubble.
        dress((-2368, -704), (-2080, -704), "-y", 288, string=200),
        dress((-2176, -1088), (-1792, -1088), "+y", 288, string=200),
        dress((-2368, -1088), (-2368, -1024), "+x", 288, string=200),
        dress((-2368, -832), (-2368, -704), "+x", 288, string=200),
        dress((-1792, -1088), (-1792, -704), "-x", 288, bay=192, string=200, spring=96),
        tomb(-2208, -880, "x", candle=True), statue(-1840, -1040, "-x"), masonry(-2304, -768, 8),
        # Chapter house: courses, saints in the side niches, a tomb by the passage.
        dress((-256, -704), (448, -704), "-y", 288, string=208),
        dress((-448, -1216), (256, -1216), "+y", 288, string=208),
        dress((-448, -1216), (-448, -1024), "+x", 288, string=208),
        dress((-448, -928), (-448, -704), "+x", 288, string=208),
        dress((448, -1216), (448, -1024), "-x", 288, string=208),
        dress((448, -928), (448, -704), "-x", 288, string=208),
        statue(-488, -976, "+x", candle=True), statue(488, -976, "-x", candle=True), tomb(-96, -816, "x", candle=True),
        # Sluice house: courses and the wreck of a punt (chest-high cover).
        dress((2240, -1088), (2816, -1088), "+y", 256, string=176),
        dress((2560, -640), (3008, -640), "-y", 256, string=176),
        dress((3008, -1088), (3008, -640), "-x", 256, string=176),
        boat(2720, -928, 0, 192, 80), P.barrels((2912, -704, 0), 3, sides="wood_beam1"),
    ]
    return out


def _dress_marsh() -> list[P.Prefab]:
    """The outdoor half: lantern posts every 384 along the walks (landmarks),
    reeds and dead trees in the water, boats and net racks, and a ruined arch
    over each long leg (piers are standing cover at the lane's edges)."""
    out = [lantern_post(x, -2616, "+y") for x in (-480, 480)]
    out += [lantern_post(x, -2640, "+y") for x in (-2560, -2176, -1792, -1408)]
    out += [lantern_post(-2768, y, "+x") for y in (-2080, -1696, -1312, -944)]
    out += [lantern_post(x, -2640, "+y") for x in (1408, 1792, 2176, 2560, 2944)]
    out += [lantern_post(3024, y, "-x") for y in (-2016, -1632, -1248)]
    out += [lantern_post(-2360, -1176, "+x")]
    out += [reeds(x, y, count=4) for x, y in ((448, -2752), (-16, -2768), (400, -2650), (-2400, -2760), (-1984, -2770),
                                     (-1600, -2750), (-1300, -2770), (-2848, -2150), (-2830, -1700),
                                     (-2850, -900), (1300, -2770), (2050, -2760), (2860, -2770), (3080, -2150),
                                     (3090, -1600))]
    out += [dead_tree(-448, -2720, seed=1), dead_tree(-2240, -2752, seed=0), dead_tree(-1408, -2760, seed=1),
            dead_tree(-2848, -1280, seed=0), dead_tree(1600, -2760, seed=1), dead_tree(2560, -2750, seed=0),
            dead_tree(3080, -1300, seed=1)]
    out += [boat(-1800, -2730, WATER_TOP - 16, 224, 80), boat(2200, -2730, WATER_TOP - 16, 224, 80),
            net_rack(-2100, -2700, "x"), net_rack(1700, -2690, "x")]
    out += [ruined_arch(-1856, -2448, "y", 224), ruined_arch(-2656, -1520, "x", 128, pier=32),
            ruined_arch(2240, -2416, "y", 288), ruined_arch(2912, -1504, "x", 128, pier=32)]
    return out


def bank(cx: float, cy: float, facing: str, length: float) -> P.Prefab:
    """The far shore: a steep dark bank (128 above the water) against the sky
    wall, ``facing`` into the marsh; too steep to be a floor."""
    f = P.Frame((cx, cy, 0), facing)
    return P.Prefab(detail=[f.prism_t([(0, POOL_Z), (112, POOL_Z), (0, 128)], -length / 2, length / 2, "mw_mud")])


def islet(x: float, y: float, seed: int) -> P.Prefab:
    """A low mud islet in the marsh, its top just above the water."""
    return P.boulder((x, y, POOL_Z), 112, P.COVER_STAND, texture="mw_reeds", seed=seed)


def broken_column(x: float, y: float, height: float = 224) -> P.Prefab:
    """A column standing in the water, broken off at ``height``."""
    return P.column((x, y), 24, 0, height, "mw_stone", "mw_trim")


def _open_marsh() -> list[P.Prefab]:
    """The outer side of the landing, the boardwalks and the causeways: open
    water to a low dark bank under the sky, behind full-height clips on the
    railings (and across the two lane ends that now open onto the water).
    Islets with a ruined arch or a broken column, reed beds, dead trees, posts
    and a half-sunk boat; nothing tall within 200 of a railing. Floors stay
    within the envelope band (the far water's floor is sky)."""
    # The far water is a 4-unit surface in a brush entity (nobody can reach it
    # past the clips): one face per stretch, no liquid leafs in the world
    # and no cuts round the reeds and islets standing in it (map memory).
    out = [P.Prefab(entities=[brush_entity("func_wall", [
        box((x0, y0, WATER_TOP - 4), (x1, y1, WATER_TOP), "*mw_water") for _, (x0, y0), (x1, y1) in FAR])])]
    out += [P.Prefab(world=[box((-2752, -2624, 0), (-2736, -2272, SKY_Z), "clip"),
                            box((2992, -2624, 0), (3008, -2208, SKY_Z), "clip")]),
            P.fence((-2756, -2624, 0), (-2756, -2272, 0), texture="mw_board", post_every=192),
            P.fence((3012, -2624, 0), (3012, -2208, 0), texture="mw_board", post_every=192)]
    # The far shore.
    out += [bank(0, -3296, "+y", 1024), bank(-1984, -3328, "+y", 1536), bank(-3072, -3328, "+y", 640),
            bank(-3392, -2800, "+x", 1056), bank(-3392, -1520, "+x", 1504), bank(2112, -3328, "+y", 1792),
            bank(3328, -3328, "+y", 640), bank(3648, -2768, "-x", 1120), bank(3648, -1680, "-x", 1056)]
    # Islets with ruins.
    out += [islet(-2000, -3136, 1), ruined_arch(-2000, -3136, "x", 128, pier=32, segments=4),
            islet(-1424, -3056, 2), broken_column(-1424, -3056),
            islet(2304, -3152, 3), ruined_arch(2304, -3152, "x", 128, pier=32, segments=4),
            islet(1664, -3072, 4), broken_column(1664, -3072, 160)]
    # Reed beds, dead trees, posts, a half-sunk boat (the far parts of the
    # west and east waters stay within 160 of the old walls: the envelope band).
    beds = [(-352, -2992), (288, -3120), (-2560, -3040), (-2208, -3216), (-1728, -3200), (-1280, -3216),
            (-2944, -2944), (-2960, -2496), (-2944, -2080), (-2960, -1792), (-2944, -1184), (1440, -3200),
            (1984, -3216), (2752, -3120), (3184, -2944), (3184, -2464), (3184, -1952), (3184, -1360)]
    for i, (x, y) in enumerate(beds):
        out.append(reeds(x + 8 * (i % 3), y, WATER_TOP - 4, 3))
    out += [dead_tree(x, y, WATER_TOP - 4, 268, seed=i) for i, (x, y) in enumerate(
        ((320, -3184), (-2400, -3200), (-1120, -3104), (-2960, -2768), (-2960, -1600), (2048, -3104),
         (2944, -3200), (3184, -2640), (3184, -1792)))]
    out += [P.Prefab(detail=[box((x - 6, y - 6, WATER_TOP - 4), (x + 6, y + 6, 72), "wood_beam1")])
            for x, y in ((-128, -2944), (160, -3040), (-1600, -2992), (-2960, -1376), (2560, -3008), (3200, -1600))]
    out += [P.Prefab(detail=[d for d in boat(-160, -3088, WATER_TOP - 32, 224, 80).detail]),
            boat(2016, -2960, WATER_TOP - 32, 192, 80)]
    return out


def _lights(m: MapFile) -> None:
    """Fill lights in every roofed room (doorways excepted: their rooms light
    them), in the narrow outdoor lanes and over the marsh pools; the site
    lights. B's rooms take the cool fill."""
    cool = {"scriptorium", "scr_hall", "uc_n", "uc_stair_n"}
    dense = {"slype_mid", "slype_w", "chapter_pass", "dorm", "chapter", "uc_n", "cellar", "parlour"}
    open_yards = {"landing", "boardwalk_s", "nave", "cloister", "causeway_s", "boardwalk_w"}
    soft = replace(MW, fill=L.Fixture(150, 0.6), fill_spacing=512)
    for name, mins, maxs, _, sky in AIR:
        if name in open_yards or name.endswith(("_far", "_far_lo")):
            continue
        cx, cy = (mins[0] + maxs[0]) / 2, (mins[1] + maxs[1]) / 2
        if min(maxs[0] - mins[0], maxs[1] - mins[1]) <= 64:    # doorways: one soft light
            if name in ("porch", "west_door"):          # lit enough by the marsh's sky
                continue
            z = 176 if name.startswith("niche") else max(mins[2], 0) + 112    # above a niche's statue
            L.light(m, (round(cx), round(cy), z), L.Fixture(150, 0.6))
            continue
        z0 = max(mins[2], 0) if sky or maxs[2] <= 0 else mins[2]
        lo = (mins[0], mins[1], z0)
        hi = (maxs[0], maxs[1], min(maxs[2], z0 + 288) if maxs[2] > 0 else 288)
        if name in ("w_range", "e_range"):      # the chimney stack stands where the third light would
            hi = (maxs[0], 1536, maxs[2])
            L.light(m, (mins[0] + 64 if mins[0] > 0 else maxs[0] - 64, 1776, 176), L.Fixture(200, 0.5))
        if name in ("spur", "ditch", "channel", "boardwalk_w"):
            recipe = MW                         # narrow sky lanes: the dome barely reaches their floors
        elif sky or maxs[2] <= 0:
            recipe = soft                       # the marsh pools (scenery)
        else:
            recipe = replace(MW, fill_spacing=256 if name == "slype_mid" else 320) if name in dense else MW
        L.fill_lights(m, lo, hi, recipe, L.COOL if name in cool else L.NEUTRAL)
    # The cloister walks: fill under the roofs.
    for x, y in ((-480, -64), (0, -64), (480, -64), (-480, 896), (0, 896), (480, 896), (-480, 416), (480, 416)):
        L.light(m, (x, y, 176), L.Fixture(200, 0.5))
    L.site_light(m, (A_CENTRE[0], A_CENTRE[1], 0), "A", MW)
    L.site_light(m, (B_CENTRE[0], B_CENTRE[1], 0), "B", MW)
