"""velthar_spire: Spire of Vel'Thar, the pre-alpha's vertical indoor map.

docs/design/maps-prealpha.md §4 (the brief), PREALPHA_PLAN §4.2 (size,
timings, spawn sight), map-design-principles.md (rules P1-P46, motifs §4).
A mage academy at night: marble halls, panelled libraries, brass and
glowing runes, the starry sky (`sky_stars`) seen through tall painted
windows, the observatory's dome slit and the atrium's oculus.

Plan (+X east, +Y north; walls x -2880..2880, y -3136..2368; the playable
navmesh is 5,704 x 5,448 u)::

  y
 2368               [ FACULTY: WARDEN SPAWN +192 ]
                fac_w |                           | fac_e
 1792 porch --- west walk ---- [ BALCONY +192 ] ---- east walk ---- lab stair (+192 -> -128)
 1536   |N door        |NW door    |window   NE door|                       |N door
 1408 [ OBSERVATORY: NEXUS A ]  [ ATRIUM floor 0, galleries +192 ]  [ LABS: NEXUS B  -128 ]
      [ dome, pier, slit +256]==[ orrery under the oculus,       ]-E-[bay +32][ still, vats ]
      [ colonnade            ]  [ west gallery stair, north     ]  [broken ]-stair-> labs
  448 [=inner doors==========]  [ stairs, south walks (gap 220)  ]  lab west -128 (under the bay)
      [ CHART HALL +256      ]   S ARCH (THE MID CHOKE)            [=inner doors==========]
 -256 [ split doors          ]  [ STACKS round a solid core      ]  [ LAB STORES -128    ]
      STAIR TOP +256 (split)    [ PORTRAIT HALL                  ]  service hall -128
      GRAND STAIR 0 -> 256      sh doors                            SERVICE STAIR 0 -> -128
 -1664 WEST HALL --------------- ramp W              ramp E ----------- EAST HALL
 -2112                            | [ UNDERCROFT: COVENANT SPAWN -64 ] |
 -3136                            +-------- (the portal) --------------+

Floors (P24, two storeys at most above a lane floor): labs and lab stores
-128, the undercroft -64, the atrium and the south halls 0, the bay +32,
galleries, walks, balcony and faculty hall +192, the observatory and the
chart hall +256. Sky: one height (640), over the dome slit and the oculus.

Callouts: Undercroft (Covenant spawn), Ramps, West / East Hall (with their
South and North legs), Portrait
Hall, Stacks, South Arch (mid choke), Atrium, Orrery, West Gallery, East
Gallery, South Walks, Balcony (the librarian's balcony), West Passage, Grand
Stair, Stair Top, Split Doors, Chart Hall, Dome (Nexus A), Pier, Porch, West
Walk, East Walk, Faculty (Warden spawn), Bay (broken floor), Bay Stair, Lab
West, Labs (Nexus B), Still, Stores, Service Hall, Service Stair, Lab Stair.

Lanes and entrances (P1; every main route walks, P20):
  A: main = West Hall -> Grand Stair -> Stair Top -> Split Doors -> Chart
     Hall -> inner doors (a split ramp: two doors one in the rotation); from
     mid = West Gallery (its stair or the north stair) -> West Passage ->
     east door; Wardens = West Walk -> Porch -> north door.
  B: main = East Hall -> Service Stair -> Service Hall -> Stores -> inner
     doors; from mid = Atrium east door -> Bay -> Bay Stair (and the one-way
     drop through the Bay's broken floor into Lab West -> west door);
     Wardens = East Walk -> Lab Stair -> north door.
  Mid: Ramps -> Portrait Hall -> Stacks (round a solid core) -> South Arch.

Motifs (map-design-principles §4): ring room (the atrium round the orrery,
the labs round the still, the stacks round their core), catwalk loop (the
galleries and south walks, stairs at the north ends and one off the west
gallery), window room over mid (the balcony: a 128 x 72 window 232 over the
atrium floor, a back door to each walk), drop-down one-way (the bay's broken
floor, 160 into Lab West), split ramp (the Stair Top split by a 96 wall for
its last 384 u), fireball step (the orrery's drum).

Skill routes, all on the `kit_skill` trim (P21-P23):
  1. Signature: updraft pad on the atrium floor beside the East Gallery
     (floor -> +192 through a gap in the railing); saves the walk to the
     north-east stair, about 2 s.
  2. Signature: updraft pad in Lab West under the broken floor (-128 -> the
     Bay at +32, the hole's lips trimmed); the way back up the drop, saves
     the walk round through the labs and the Bay Stair, about 2.5 s.
  3. Bookshelf tops under the balcony window: 56, 112, 152, 192, then the
     232 sill (crouch-jump, crouch-jump, jumps); takes the balcony from mid.
  4. Strafe gap (220 u) between the two South Walks over the South Arch:
     crosses mid high without going down, about 2 s.
  5. Fireball step onto the orrery's drum (128 u): a perch over mid.

Landmarks (P37): the portal in the Undercroft, the orrery under the oculus
(atrium), the telescope pier under the dome slit (A: warm candles, brass,
chandeliers), the still and its vats (B: blue-green), the faculty's crest
wall and banners, the grand stair, the violet arcane lanterns of the atrium,
the bookcase rows of the Stacks, the iron Service Hall.

Sites (P13-P16, P26): A is the open site (the Dome, 1,472 x 960, lines up
to about 1,700 u; site 384 x 512 in its north-east): anchor in the
north-east corner (covers the north and east doors and the plant), exposed
hold south of the pier by the inner east door, post-plant west of the pier
(utility reaches the plant from 700 u), splash nook in the north-west corner
behind the colonnade. B is the tight site (the Labs round the still; the
stores and the still break every inside line to under 1,200 u; site 448 x
512 north-west of the still): anchor north-east of the still (covers the
north door and the plant), exposed hold by the inner west door, post-plant
south-east behind the still, splash nook between the shelves on the west
wall.

Light (PREALPHA_PLAN §6, the indoor recipe): bright interiors against the
night; neutral fill everywhere (warm-tinted round A, cool round B); warm
candles, chandeliers and torches in the observatory; blue-green alchemical
lanterns in the labs; violet arcane lanterns in the atrium and the stacks;
the moon (`sky_stars`' light_environment) only through the slit and the
oculus, and cool spot shafts under the painted windows. Measured (full
compile): mean luxel 97.6, no floor luxel under 22%, Nexus A warm, B cool.

Timings (the game's map rules, navmesh paths at 240 u/s; PREALPHA_PLAN §4.2):

  | Metric | Band | As built |
  |---|---|---|
  | Covenant -> A / B | 24-31 s | 26.8 s / 26.9 s |
  | Wardens -> A / B | 10-15 s | 12.1 s (gallery, L-shaped passage) / 13.0 s (lab stair) |
  | Rotation A <-> B | 16-23 s | 19.1 s (through the atrium and the bay); the one-way teleporter A -> B about 7 s (estimate) |
  | Mid lead at the South Arch | 2.5-5 s (bhop >= 1.5) | 4.5 s (bhop 3.8 s) |
  | Longest sightline | <= 4,000, <= 2 over 3,000 | 2,831 u; none over 3,000 |

The outer lanes dog-leg south (West / East Hall -> Hall South -> Hall North)
and the West Passage is an L with its stair at the far end: both lengthen
the Covenant's routes to the sites without touching the spawn exits or the
mid lead (bot matches: Covenant 57% of rounds, A 63%, B 49%).

Spawn sight: none (no line between the buy zones; no spawn point sees a
place the enemy reaches in 8 s): the undercroft's exits turn north up the
ramps, the faculty's exits turn south down the walks' side halls.
"""

from __future__ import annotations

from ..brushes import box, prism
from ..mapfile import MapFile, point_entity
from ..negspace import NegativeSpace
from .. import lighting as L
from .. import prefabs as P

NAME = "velthar_spire"
TITLE = "Spire of Vel'Thar"
SKY = "sky_stars"
RECIPE = L.INDOOR

# Floor heights.
Z_LAB = -128
Z_UC = -64
Z_MID = 0
Z_BAY = 32
Z_GAL = 192
Z_OBS = 256
SKY_Z = 640
GAL_SLAB = 16            # gallery and walkway floor thickness

ENV_MINS = (-2944, -3200, -256)
ENV_MAXS = (2944, 2432, 704)

# Moonlight that agrees with the sky (tools/content_gen/README.md, "Sky
# cubemap": SKY_LIGHTS["sky_stars"], the large moon at azimuth 35, 40 up).
MOON = {"angle": 215, "pitch": -40, "_light": 110, "_color": (170, 186, 255), "_ambient": 70,
        "_ambient_color": (70, 70, 130)}
MOON_COLOUR = (170, 186, 255)
ALCHEMY = (110, 230, 200)        # blue-green lab light (Nexus B identity)

# Themes: (floor, wall, ceiling).
HALL = ("vt_checker", "vt_marble", "vt_plaster")
LIBRARY = ("vt_parquet", "vt_panel", "vt_plaster")
CARPET = ("vt_carpet", "vt_panel", "vt_plaster")
STONE = ("vt_marble", "vt_marble", "vt_plaster")
LAB = ("stone_floor1", "vt_marble", "vt_plaster")
SERVICE = ("metal_plate1", "vt_marble", "vt_plaster")
OBS = ("vt_parquet", "vt_marble", "vt_plaster")
DOOR = ("vt_marble", "vt_marble", "vt_marble")

# name, mins, maxs, theme, sky. A box listed first owns an overlap.
AIR = [
    # Covenant: the portal undercroft and its two ramps --------------------
    ("undercroft", (-512, -3136, Z_UC), (512, -2560, 192), HALL, False),
    ("uc_door_w", (-576, -3072, Z_UC), (-512, -2880, 96), DOOR, False),
    ("uc_door_e", (512, -3072, Z_UC), (576, -2880, 96), DOOR, False),
    ("ramp_w", (-896, -3136, Z_UC), (-576, -2112, 224), STONE, False),
    ("ramp_e", (576, -3136, Z_UC), (896, -2112, 224), STONE, False),
    ("ramp_w_hi", (-896, -2112, 0), (-576, -1600, 224), STONE, False),
    ("ramp_e_hi", (576, -2112, 0), (896, -1600, 224), STONE, False),
    # Lanes out of the Covenant side --------------------------------------
    ("west_hall", (-1664, -1920, 0), (-896, -1664, 288), HALL, False),
    ("west_hall_s", (-2496, -2176, 0), (-1408, -1920, 288), HALL, False),
    ("west_hall_n", (-2624, -1920, 0), (-2240, -1664, 288), HALL, False),
    ("east_hall", (896, -1920, 0), (1664, -1664, 288), HALL, False),
    ("east_hall_s", (1408, -2176, 0), (2496, -1920, 288), HALL, False),
    ("east_hall_n", (2240, -1920, 0), (2624, -1664, 288), HALL, False),
    ("sh_door_w", (-864, -1600, 0), (-672, -1536, 192), DOOR, False),
    ("sh_door_e", (672, -1600, 0), (864, -1536, 192), DOOR, False),
    ("portrait_hall", (-896, -1536, 0), (896, -1088, 320), CARPET, False),
    # Mid: the stacks round their core, the south arch, the atrium ----------
    ("stacks_door", (-128, -1088, 0), (128, -1024, 192), DOOR, False),
    ("stacks_s", (-768, -1024, 0), (768, -704, 256), LIBRARY, False),
    ("stacks_w", (-736, -704, 0), (-160, -448, 256), LIBRARY, False),
    ("stacks_e", (160, -704, 0), (736, -448, 256), LIBRARY, False),
    ("stacks_n", (-768, -448, 0), (768, 64, 256), LIBRARY, False),
    ("s_arch", (-144, 64, 0), (144, 128, 176), DOOR, False),
    ("atrium", (-896, 128, 0), (896, 1408, 512), HALL, False),
    ("oculus", (-192, 576, 512), (192, 960, SKY_Z), HALL, True),
    ("gal_door_w", (-960, 720, Z_GAL), (-896, 864, 352), DOOR, False),
    ("gal_door_nw", (-896, 1408, Z_GAL), (-768, 1536, 352), DOOR, False),
    ("gal_door_ne", (768, 1408, Z_GAL), (896, 1536, 352), DOOR, False),
    ("bal_window", (-64, 1408, 232), (64, 1536, 304), DOOR, False),
    ("e_door", (896, 512, 0), (992, 704, 192), DOOR, False),
    # A: grand stair, stair top, observatory, west passage -----------------
    ("stair_hall_w", (-2880, -1664, 0), (-2368, -1088, 512), STONE, False),
    ("stair_top", (-2880, -1088, Z_OBS), (-2368, -320, 544), STONE, False),
    ("obs_door_sw", (-2880, -320, Z_OBS), (-2672, -256, 416), DOOR, False),
    ("obs_door_se", (-2576, -320, Z_OBS), (-2368, -256, 416), DOOR, False),
    ("chart_hall", (-2880, -256, Z_OBS), (-1408, 384, 480), OBS, False),
    ("obs_inner_w", (-2752, 384, Z_OBS), (-2560, 448, 416), DOOR, False),
    ("obs_inner_e", (-1856, 384, Z_OBS), (-1664, 448, 416), DOOR, False),
    ("observatory", (-2880, 448, Z_OBS), (-1408, 1408, 576), OBS, False),
    ("obs_slit", (-2176, 512, 576), (-2048, 1344, SKY_Z), OBS, True),
    ("obs_door_e", (-1408, 1216, Z_OBS), (-1344, 1344, 416), DOOR, False),
    ("west_passage", (-1344, 704, Z_GAL), (-960, 896, 448), CARPET, False),
    ("west_passage_n", (-1344, 896, Z_GAL), (-1216, 1184, 448), CARPET, False),
    ("west_passage_up", (-1344, 1184, Z_OBS), (-1216, 1344, 448), CARPET, False),
    ("obs_door_n", (-2304, 1408, Z_OBS), (-2112, 1536, 416), DOOR, False),
    ("obs_porch", (-2304, 1536, Z_GAL), (-1856, 1792, 448), CARPET, False),
    # Wardens: walks, balcony, faculty hall ---------------------------------
    ("walk_w", (-1856, 1536, Z_GAL), (-512, 1792, 448), CARPET, False),
    ("bal_door_w", (-512, 1680, Z_GAL), (-448, 1792, 352), DOOR, False),
    ("balcony", (-448, 1536, Z_GAL), (448, 1856, 416), LIBRARY, False),
    ("bal_door_e", (448, 1536, Z_GAL), (512, 1648, 352), DOOR, False),
    ("walk_e", (512, 1536, Z_GAL), (1856, 1792, 448), CARPET, False),
    ("fac_w", (-832, 1792, Z_GAL), (-512, 2304, 448), CARPET, False),
    ("fac_e", (512, 1792, Z_GAL), (832, 2304, 448), CARPET, False),
    ("fac_door_w", (-512, 1984, Z_GAL), (-448, 2176, 352), DOOR, False),
    ("fac_door_e", (448, 1984, Z_GAL), (512, 2176, 352), DOOR, False),
    ("faculty", (-448, 1920, Z_GAL), (448, 2368, 448), LIBRARY, False),
    # B: bay, broken floor, lab west, labs, service hall, lab stair ---------
    ("bay", (992, 320, Z_BAY), (1472, 960, 352), LIBRARY, False),
    ("bay_hole", (1152, 512, 16), (1344, 704, Z_BAY), DOOR, False),
    ("lab_west", (1088, 336, Z_LAB), (1600, 896, 16), LAB, False),
    ("bay_stair", (1472, 448, Z_LAB), (1664, 608, 352), STONE, False),
    ("lab_door_w", (1600, 640, Z_LAB), (1664, 832, 48), DOOR, False),
    ("labs", (1664, 448, Z_LAB), (2752, 1408, 160), LAB, False),
    ("lab_inner_w", (1856, 384, Z_LAB), (2048, 448, 48), DOOR, False),
    ("lab_inner_e", (2496, 384, Z_LAB), (2688, 448, 48), DOOR, False),
    ("lab_stores", (1664, -192, Z_LAB), (2752, 384, 160), SERVICE, False),
    ("lab_door_s", (2432, -256, Z_LAB), (2688, -192, 48), DOOR, False),
    ("svc_hall", (2368, -1088, Z_LAB), (2880, -256, 192), SERVICE, False),
    ("stair_hall_e", (2368, -1664, Z_LAB), (2880, -1088, 320), STONE, False),
    ("lab_door_n", (2368, 1408, Z_LAB), (2560, 1536, 48), DOOR, False),
    ("lab_stair", (1856, 1536, Z_LAB), (2624, 1792, 448), CARPET, False),
]

CONNECTIONS = [
    ("undercroft", "uc_door_w"), ("undercroft", "uc_door_e"), ("uc_door_w", "ramp_w"), ("uc_door_e", "ramp_e"),
    ("ramp_w", "ramp_w_hi"), ("ramp_e", "ramp_e_hi"), ("ramp_w_hi", "west_hall"), ("ramp_e_hi", "east_hall"),
    ("ramp_w_hi", "sh_door_w"), ("ramp_e_hi", "sh_door_e"), ("sh_door_w", "portrait_hall"),
    ("sh_door_e", "portrait_hall"), ("portrait_hall", "stacks_door"), ("stacks_door", "stacks_s"),
    ("stacks_s", "stacks_w"), ("stacks_s", "stacks_e"), ("stacks_w", "stacks_n"), ("stacks_e", "stacks_n"),
    ("stacks_n", "s_arch"), ("s_arch", "atrium"), ("atrium", "oculus"),
    ("west_hall", "west_hall_s"), ("west_hall_s", "west_hall_n"), ("west_hall_n", "stair_hall_w"), ("stair_hall_w", "stair_top"), ("stair_top", "obs_door_sw"),
    ("stair_top", "obs_door_se"), ("obs_door_sw", "chart_hall"), ("obs_door_se", "chart_hall"),
    ("chart_hall", "obs_inner_w"), ("obs_inner_w", "observatory"), ("chart_hall", "obs_inner_e"),
    ("obs_inner_e", "observatory"),
    ("observatory", "obs_slit"), ("observatory", "obs_door_e"), ("obs_door_e", "west_passage_up"), ("west_passage_up", "west_passage_n"),
    ("west_passage_n", "west_passage"),
    ("west_passage", "gal_door_w"), ("gal_door_w", "atrium"), ("observatory", "obs_door_n"),
    ("obs_door_n", "obs_porch"), ("obs_porch", "walk_w"), ("walk_w", "gal_door_nw"), ("gal_door_nw", "atrium"),
    ("walk_w", "bal_door_w"), ("bal_door_w", "balcony"), ("balcony", "bal_window"), ("bal_window", "atrium"),
    ("balcony", "bal_door_e"), ("bal_door_e", "walk_e"),
    ("walk_e", "gal_door_ne"), ("gal_door_ne", "atrium"), ("walk_w", "fac_w"), ("walk_e", "fac_e"),
    ("fac_w", "fac_door_w"), ("fac_door_w", "faculty"), ("fac_e", "fac_door_e"), ("fac_door_e", "faculty"),
    ("walk_e", "lab_stair"), ("lab_stair", "lab_door_n"), ("lab_door_n", "labs"),
    ("atrium", "e_door"), ("e_door", "bay"), ("bay", "bay_hole"), ("bay_hole", "lab_west"),
    ("bay", "bay_stair"), ("bay_stair", "labs"), ("bay_stair", "lab_west"),
    ("lab_west", "lab_door_w"), ("lab_door_w", "labs"), ("lab_stores", "lab_door_s"), ("lab_door_s", "svc_hall"),
    ("lab_stores", "lab_inner_w"), ("lab_inner_w", "labs"), ("lab_stores", "lab_inner_e"), ("lab_inner_e", "labs"),
    ("svc_hall", "stair_hall_e"), ("stair_hall_e", "east_hall_n"),
    ("east_hall_n", "east_hall_s"), ("east_hall_s", "east_hall"),
]

# Boxes that get no fill light of their own (doorways, sky openings, tiny
# shafts): their neighbours light them.
NO_FILL = {"oculus", "obs_slit", "bay_hole", "bal_window", "west_passage_up"}

# Rooms with a solid block inside: their fill grid is laid over these
# parts (x, y), so no light lands in the block.
FILL_SPLIT = {
    "atrium": [((-896, 128), (-128, 1408)), ((128, 128), (896, 1408)), ((-128, 128), (128, 512)),
               ((-128, 1024), (128, 1408))],
    "stair_top": [((-2880, -1088), (-2368, -704)), ((-2880, -704), (-2672, -320)), ((-2576, -704), (-2368, -320))],
}

# Fill colours: a warm cast round A, a cool one round B (P37); neutral elsewhere.
FILL_COLOUR = {"observatory": (255, 222, 186), "chart_hall": (255, 230, 200), "labs": L.COOL, "lab_stores": L.COOL, "lab_west": L.COOL, "lab_stair": L.COOL}

# Site plaques beside every site entrance, readable from the attackers'
# side: (x, y) on the wall face, the floor z, the facing, the site.
PLAQUES = [
    ((896, 768), Z_MID, "-x", "B"), ((-896, 912), Z_GAL, "+x", "A"),
    ((-2672, -448), Z_OBS, "-x", "A"), ((-2576, -448), Z_OBS, "+x", "A"),
    ((-1344, 768), Z_GAL, "+x", "A"), ((-2464, 384), Z_OBS, "-y", "A"), ((-1568, 384), Z_OBS, "-y", "A"),
    ((-2048, 1536), Z_GAL, "+y", "A"), ((1600, 592), Z_LAB, "-x", "B"), ((2784, -256), Z_LAB, "-y", "B"),
    ((2592, 1536), Z_LAB, "+y", "B"), ((1792, 384), Z_LAB, "-y", "B"),
]

SITE_A = ((-1792, 832, Z_OBS), (-1408, 1344, Z_OBS + 128))
SITE_A_CENTRE = (-1600, 1088, Z_OBS)
PIER_A = (-2112, 896)
STILL = ((2304, 768, Z_LAB), (2528, 1024, 160))
SITE_B = ((1856, 896, Z_LAB), (2304, 1408, Z_LAB + 128))
SITE_B_CENTRE = (2080, 1152, Z_LAB)
COV_ZONE = ((-512, -3136, Z_UC), (512, -2560, Z_UC + 128))
WAR_ZONE = ((-448, 1920, Z_GAL), (448, 2368, Z_GAL + 128))
COV_SPAWNS = [(-256, -2912), (-128, -2912), (0, -2912), (128, -2912), (256, -2912)]
WAR_SPAWNS = [(-256, 2176), (-128, 2176), (0, 2176), (128, 2176), (256, 2176)]

# info_nav_hint rows (kind, team, x, y, z = the floor).
HINTS = [
    # Nexus A: plant spots, Warden holds (anchor NE, exposed by the pier),
    # Covenant post-plant (SW desks), retakes from the porch and the passage.
    (P.PLANT, P.BOTH, -1600, 1088, Z_OBS), (P.PLANT, P.BOTH, -1504, 960, Z_OBS),
    (P.COVER, P.WARDENS, -1472, 1200, Z_OBS), (P.COVER, P.WARDENS, -2304, 1312, Z_OBS),
    (P.COVER, P.WARDENS, -1760, 560, Z_OBS),
    (P.COVER, P.COVENANT, -2304, 896, Z_OBS),
    (P.RETAKE, P.WARDENS, -2080, 1664, Z_GAL), (P.RETAKE, P.WARDENS, -1152, 864, Z_GAL),
    # Nexus B.
    (P.PLANT, P.BOTH, 2080, 1152, Z_LAB), (P.PLANT, P.BOTH, 1984, 1024, Z_LAB),
    (P.COVER, P.WARDENS, 2432, 1312, Z_LAB), (P.COVER, P.WARDENS, 1760, 1344, Z_LAB),
    (P.COVER, P.WARDENS, 2176, 576, Z_LAB),
    (P.COVER, P.COVENANT, 2400, 640, Z_LAB),
    (P.RETAKE, P.WARDENS, 2480, 1664, Z_LAB), (P.RETAKE, P.WARDENS, 1376, 640, Z_LAB),
    # Chokes: the contested South Arch nearest the map's middle, the stair
    # top, the service hall and the atrium's east door.
    (P.CHOKE, P.BOTH, 0, 96, Z_MID), (P.CHOKE, P.BOTH, -2624, -768, Z_OBS),
    (P.CHOKE, P.BOTH, 2624, -640, Z_LAB), (P.CHOKE, P.BOTH, 944, 608, Z_MID),
    # Sniper spots: the observatory's south-west corner and the balcony.
    (P.SNIPER, P.BOTH, -2720, -160, Z_OBS), (P.SNIPER, P.BOTH, 0, 1600, Z_GAL),
]


def negative_space() -> NegativeSpace:
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture=SKY, filler="vt_marble")
    for name, mins, maxs, (floor, wall, ceil), sky in AIR:
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil, sky=sky)
    ns.check_connections(CONNECTIONS)
    return ns


# Fixture strengths beyond the recipe's.
MOON_SHAFT = L.Fixture(190, 0.5)      # cool spot under a painted window
ALCHEMY_GLOW = L.Fixture(200, 0.55)   # the still's vapour light
BOOKS = "vt_books"
SHELF_WOOD = "wood_beam1"
TRIM = "vt_brass"


def build() -> MapFile:
    m = MapFile(TITLE)
    m.world(negative_space().build())
    L.apply(m, RECIPE)
    m.add(point_entity("light_environment", (0, 768, 600), **MOON))
    L.map_params(m, RECIPE, (0, 768, 256), SKY)
    _game(m)
    _structure(m)
    _undercroft(m)
    _south_halls(m)
    _stacks(m)
    _atrium(m)
    _orrery(m)
    _a_lane(m)
    _observatory(m)
    _warden_side(m)
    _bay(m)
    _labs(m)
    _b_lane(m)
    _walls_and_ceilings(m)
    _fills(m)
    return m


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

def _window(wall, facing: str, sill: float, width: float = 64, height: float = 128,
            shaft: bool = True) -> P.Prefab:
    """A tall painted night window (`vt_window`, fullbright) in a brass frame
    on the wall point ``wall`` (x, y, floor z), its bottom ``sill`` above the
    floor; with ``shaft`` a cool moonlight spot aimed down into the room."""
    x, y, z = wall
    out = P.window((x, y, z), facing, width, height, sill, 0, frame=TRIM)
    out = out + P.decal((x, y, z + sill), facing, "vt_window", width, height, depth=2, back=TRIM)
    if shaft:
        f = P.Frame((x, y, z), facing)
        out.entities.append(point_entity("light_spot", f.pt(24, 0, sill + height - 16), light=MOON_SHAFT.value,
                                         _color=MOON_COLOUR, mangle=f"{f.yaw} -55 0", _cone=70, _softangle=35,
                                         wait=MOON_SHAFT.wait))
    return out


def _plaque(wall, facing: str, site: str) -> P.Prefab:
    """A site plaque 64 above the floor at the wall point ``wall`` (x, y, floor z)."""
    return P.plaque((wall[0], wall[1], wall[2] + 64), facing, site)


def _banner(wall, facing: str, team: str) -> P.Prefab:
    """A team banner hung 128 above the floor at ``wall`` (x, y, floor z)."""
    return P.banner((wall[0], wall[1], wall[2] + 128), facing, team)


def _stack(x0: float, y0: float, x1: float, y1: float, z: float, height: float = 128) -> P.Prefab:
    """A free-standing double-faced bookcase (standing cover), books on its
    two long faces."""
    long_faces = ("+y", "-y") if x1 - x0 >= y1 - y0 else ("+x", "-x")
    tex = {long_faces[0]: BOOKS, long_faces[1]: BOOKS, "top": "vt_parquet", "all": SHELF_WOOD}
    return P.Prefab(detail=[box((x0, y0, z), (x1, y1, z + height), tex)])


def _cabinet(x0: float, y0: float, x1: float, y1: float, z: float) -> P.Prefab:
    """A 96-tall instrument cabinet (standing cover) with a brass top."""
    return P.Prefab(detail=[box((x0, y0, z), (x1, y1, z + P.COVER_STAND), {"top": TRIM, "all": "vt_panel"})])


def _vat(x: float, y: float, z: float, radius: float = 40) -> P.Prefab:
    """An alchemical vat, 40 tall (crouch cover), its brew glowing."""
    return P.Prefab(detail=[prism((x, y), radius, 8, z, z + P.COVER_CROUCH,
                                  {"top": "rune_glow1", "bottom": TRIM, "all": TRIM})])


def _skill_step(x0: float, x1: float, y_front: float, depth: float, z: float, top: float) -> P.Prefab:
    """A bookcase whose top is a skill-route step (front toward -y): books on
    the front, the `kit_skill` lip along its top edge (P23)."""
    body = box((x0, y_front, z), (x1, y_front + depth, z + top),
               {"-y": BOOKS, "top": "vt_parquet", "all": SHELF_WOOD})
    lip = box((x0, y_front - 4, z + top - 8), (x1, y_front, z + top), P.SKILL_TRIM)
    return P.Prefab(detail=[body, lip])


def _colonnade_y(x: float, y0: float, bays: int, bay: float, z: float, spring: float, top: float,
                 pier: float = 32, depth: float = 32) -> P.Prefab:
    """A row of round arches on square piers along +y from ``y0`` at ``x``,
    on a floor at ``z``, the wall above up to ``z + top``. (``P.arcade``
    builds its piers from z = 0 whatever the floor, so it is not used on
    raised floors.)"""
    parts = []
    hd = depth / 2
    for i in range(bays + 1):
        yc = y0 + i * bay + pier / 2
        parts.append(P.column_square((x, yc), pier, z, z + spring, "vt_marble", TRIM))
        parts.append(P.Prefab(detail=[box((x - hd, yc - pier / 2, z + spring), (x + hd, yc + pier / 2, z + top),
                                          "vt_marble")]))
    for i in range(bays):
        parts.append(P.arch((x, y0 + i * bay + pier + (bay - pier) / 2, z), "y", bay - pier, spring, top, depth,
                            "round", wall="vt_marble", trim=TRIM))
    return P.merge(parts)


def _air(name: str):
    """The (mins, maxs) of the air box ``name``."""
    for n, mins, maxs, _, _ in AIR:
        if n == name:
            return mins, maxs
    raise KeyError(name)


def _pilasters(points, facing: str, z0: float, z1: float, width: float = 32, depth: float = 12) -> P.Prefab:
    """Flat marble pilasters with brass bases and capitals on the wall points
    ``points`` (x, y on the wall face), standing out along ``facing``."""
    out = []
    for x, y in points:
        f = P.Frame((x, y, z0), facing)
        hw = width / 2
        out += [f.box(0, depth, -hw, hw, 12, z1 - z0 - 12, "vt_marble"),
                f.box(0, depth + 4, -hw - 4, hw + 4, 0, 12, TRIM),
                f.box(0, depth + 4, -hw - 4, hw + 4, z1 - z0 - 12, z1 - z0, TRIM)]
    return P.Prefab(detail=out)


def _statue(at, z: float) -> P.Prefab:
    """A scholar's statue: a 64 plinth 96 tall (standing cover) and a robed
    figure above head height."""
    x, y = at
    return P.merge([P.column_square((x, y), 64, z, z + P.COVER_STAND, "vt_marble", TRIM),
                    P.Prefab(detail=[prism((x, y), 22, 8, z + P.COVER_STAND, z + 176, "vt_plaster"),
                                     prism((x, y), 12, 8, z + 176, z + 200, "vt_plaster")])])


def _hoist(y: float, z: float) -> P.Prefab:
    """The Service Hall's hoist: a gantry across the hall (posts against the
    walls, a beam at 288 above the floor) with three crates hanging on
    chains 120-200 above the floor (they break the long lines down the hall)."""
    x0, x1 = 2368, 2880
    top = z + 288
    det = [box((x0, y - 16, z), (x0 + 32, y + 16, top), SHELF_WOOD), box((x1 - 32, y - 16, z), (x1, y + 16, top), SHELF_WOOD),
           box((x0, y - 12, top - 32), (x1, y + 12, top - 8), SHELF_WOOD)]
    for x in (2464, 2576, 2688):
        det += [box((x - 2, y - 2, z + 200), (x + 2, y + 2, top - 32), "metal_plate1"),
                box((x - 40, y - 40, z + 120), (x + 40, y + 40, z + 200), "fm_crate")]
    return P.Prefab(detail=det)


def _openings(name: str):
    """The openings in the walls of the air box ``name``: (side, lo, hi,
    zlo, zhi), side the wall ('-x' = the west wall ...), lo..hi along it."""
    amin, amax = _air(name)
    out = []
    for other, mn, mx, _, _ in AIR:
        if other == name:
            continue
        ov = [min(amax[k], mx[k]) - max(amin[k], mn[k]) for k in range(3)]
        if any(o < 0 for o in ov) or ov[2] <= 0:
            continue
        zlo, zhi = max(amin[2], mn[2]), min(amax[2], mx[2])
        if ov[0] == 0 and ov[1] > 0:
            out.append(("-x" if mx[0] == amin[0] else "+x", max(amin[1], mn[1]), min(amax[1], mx[1]), zlo, zhi))
        elif ov[1] == 0 and ov[0] > 0:
            out.append(("-y" if mx[1] == amin[1] else "+y", max(amin[0], mn[0]), min(amax[0], mx[0]), zlo, zhi))
    return out


def _trim(name: str) -> P.Prefab:
    """A marble plinth course (12 tall) and a brass wainscot cap at 80-88
    round the walls of ``name``, broken at its doorways and plaques."""
    (x0, y0, z0), (x1, y1, _) = _air(name)
    walls = {"-y": (y0, (x0, x1), "+y"), "+y": (y1, (x0, x1), "-y"),
             "-x": (x0, (y0, y1), "+x"), "+x": (x1, (y0, y1), "-x")}
    out = []
    for side, (line, (r0, r1), facing) in walls.items():
        for zr0, zr1, depth, tex in ((0, 12, 4, "vt_marble"), (80, 88, 6, TRIM)):
            cuts = [(lo - 8, hi + 8) for sd, lo, hi, zlo, zhi in _openings(name)
                    if sd == side and zlo < z0 + zr1 and zhi > z0 + zr0]
            for (px, py), *_ in PLAQUES:
                on_x = side in ("-y", "+y") and abs(py - line) <= 8 and r0 <= px <= r1
                on_y = side in ("-x", "+x") and abs(px - line) <= 8 and r0 <= py <= r1
                if on_x or on_y:
                    c = px if on_x else py
                    cuts.append((c - 40, c + 40))
            a = r0
            for lo, hi in sorted(cuts) + [(r1, r1)]:
                if lo - a >= 16:
                    f = P.Frame((line, 0, 0) if side in ("-x", "+x") else (0, line, 0), facing)
                    if side in ("-x", "+x"):
                        out.append(box((min(line, line + depth * f.d[0]), a, z0 + zr0),
                                       (max(line, line + depth * f.d[0]), lo, z0 + zr1), tex))
                    else:
                        out.append(box((a, min(line, line + depth * f.d[1]), z0 + zr0),
                                       (lo, max(line, line + depth * f.d[1]), z0 + zr1), tex))
                a = max(a, hi)
    return P.Prefab(detail=out)


def _columns(points, z0: float, z1: float, radius: float = 20) -> P.Prefab:
    return P.merge(P.column(p, radius, z0, z1, "vt_marble", TRIM) for p in points)


# ---------------------------------------------------------------------------
# Game entities and structural pieces
# ---------------------------------------------------------------------------

def _game(m: MapFile) -> None:
    P.merge([
        P.spawns("covenant", COV_SPAWNS, 90, Z_UC), P.buy_zone(*COV_ZONE, "covenant"),
        P.spawns("wardens", WAR_SPAWNS, 270, Z_GAL), P.buy_zone(*WAR_ZONE, "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"),
        P.sandbox_start((0, 320, Z_MID), 90),
        P.hints(HINTS),
        P.floor_marker(SITE_A_CENTRE, "A", border=TRIM), P.floor_marker(SITE_B_CENTRE, "B", border=TRIM),
        # The Wardens' one-way rotation: behind A (the porch) to behind B
        # (the top of the lab stair, facing down it).
        P.teleporter((-2208, 1696, Z_GAL), "-x", (1728, 1664, Z_GAL), 0, "vt_tele", frame=TRIM, recipe=RECIPE),
        P.merge(_plaque((x, y, z), facing, site) for (x, y), z, facing, site in PLAQUES),
        P.Prefab(entities=[point_entity("ambient_sound", (-2240, 1696, Z_GAL + 64), noise="world/teleport",
                                        volume=0.8, radius=768)]),
    ]).place(m)


def _structure(m: MapFile) -> None:
    """World brushes that shape play: the stairs, the gallery and walkway
    slabs, the split wall, the orrery's drum, the balcony press, the passage
    pier and the still's base."""
    st = {"top": "vt_marble", "all": "vt_marble"}
    slab = {"top": "vt_parquet", "bottom": "vt_plaster", "all": TRIM}
    z0, z1 = Z_GAL - GAL_SLAB, Z_GAL
    P.merge([
        P.stair_flight((-736, -2208, Z_UC), "+y", 320, Z_MID - Z_UC, st),
        P.stair_flight((736, -2208, Z_UC), "+y", 320, Z_MID - Z_UC, st),
        P.stair_flight((-2624, -1472, Z_MID), "+y", 512, Z_OBS - Z_MID, st),
        P.stair_flight((2624, -1280, Z_LAB), "-y", 512, Z_MID - Z_LAB, st, landing=192),
        P.stair_flight((-1280, 1088, Z_GAL), "+y", 128, Z_OBS - Z_GAL, st),
        P.stair_flight((-2080, 1632, Z_GAL), "-y", 448, Z_OBS - Z_GAL, st),
        P.stair_flight((-464, 1344, Z_MID), "-x", 128, Z_GAL, st, landing=16),
        P.stair_flight((464, 1344, Z_MID), "+x", 128, Z_GAL, st, landing=16),
        P.stair_flight((-480, 960, Z_MID), "-x", 128, Z_GAL, st),
        P.stair_flight((920, 608, Z_MID), "+x", 192, Z_BAY - Z_MID, st, landing=24),
        P.stair_flight((1712, 528, Z_LAB), "-x", 160, Z_BAY - Z_LAB, st),
        P.stair_flight((2336, 1664, Z_LAB), "-x", 256, Z_GAL - Z_LAB, st),
        P.Prefab(world=[
            box((-896, 128, z0), (-768, 1408, z1), slab), box((768, 128, z0), (896, 1408, z1), slab),
            box((-768, 128, z0), (-110, 256, z1), slab), box((110, 128, z0), (768, 256, z1), slab),
            box((-2672, -704, Z_OBS), (-2576, -320, 544), "vt_marble"),        # the split wall
            prism((0, 768), 176, 8, Z_MID, 128, {"top": TRIM, "all": "vt_marble"}),   # the orrery's drum
            box((-48, 1632, Z_GAL), (48, 1760, 416), "vt_panel"),              # the librarian's press
            box(STILL[0], STILL[1], "vt_marble"),                              # the still's base
            box((-1600, 928, Z_OBS), (-1536, 1024, 576), "vt_marble"),          # A: the pillar by the east door
            box((1456, 616, Z_LAB), (1504, 688, 16), "vt_marble"),             # lab west: a prop under the floor
            box((-1088, 832, Z_GAL), (-1024, 896, 448), "vt_marble"),          # the passage pier
        ]),
    ]).place(m)


# ---------------------------------------------------------------------------
# Covenant side
# ---------------------------------------------------------------------------

def _undercroft(m: MapFile) -> None:
    """The portal undercroft: the arrival portal on the south wall, crimson
    banners, a ring of columns, the two ramps with their windows."""
    z = Z_UC
    parts = [
        # The portal: a brass-framed arch whose inner faces glow, a violet light.
        P.door_frame((0, -3136, z), "x", 256, 192, 0, TRIM),
        P.decal((0, -3136, z + 16), "+y", "kit_tele", 224, 160, depth=4, back=TRIM),
        P.arch((0, -3120, z), "x", 256, 64, 192, 32, "round", wall="vt_marble", trim=TRIM),
        P.Prefab(entities=[point_entity("light", (0, -3072, z + 128), light=200, _color=(170, 90, 255), wait=0.7,
                                        style=L.STYLE_PULSE),
                           point_entity("env_glow", (0, -3128, z + 96), model="sprites/glow_soft",
                                        rendercolor=(170, 90, 255), scale=1.6, renderamt=150)]),
        _banner((-512, -2752, z), "+x", "covenant"), _banner((-512, -2624, z), "+x", "covenant"),
        _banner((512, -2752, z), "-x", "covenant"), _banner((512, -2624, z), "-x", "covenant"),
        _columns([(-320, -2752), (320, -2752), (-320, -2624), (320, -2624)], z, 192),
        P.door_frame((-544, -2976, z), "y", 192, 160, 64, TRIM), P.door_frame((544, -2976, z), "y", 192, 160, 64, TRIM),
        P.chandelier((0, -2720, 192), 64, recipe=RECIPE, colour=L.CANDLE),
    ]
    for sx in (-1, 1):
        x_out = sx * 896
        face = "+x" if sx < 0 else "-x"
        parts += [_window((x_out, -2880, Z_UC), face, 64), _window((x_out, -2496, Z_UC), face, 64, shaft=False),
                  _window((x_out, -2016, Z_MID), face, 64), _window((sx * 576, -1792, Z_MID),
                                                                      "-x" if sx < 0 else "+x", 64, shaft=False),
                  P.arch((sx * 768, -1568, Z_MID), "x", 192, 96, 192, 64, "round", wall="vt_marble", trim=TRIM),
                  P.arch((sx * 896, -1792, Z_MID), "y", 256, 96, 224, 32, "round", wall="vt_marble", trim=TRIM),
                  P.hanging_lantern((sx * 736, -2496, 224), 64, RECIPE),
                  P.hanging_lantern((sx * 736, -1696, 224), 64, RECIPE)]
    P.merge(parts).place(m)


def _south_halls(m: MapFile) -> None:
    """The West and East Halls (the outer lanes' first leg) and the Portrait
    Hall (the mid approach): ribs, windows on the south wall, plinths and
    display cases as cover every 400-700 u (P31)."""
    parts = []
    for sx in (-1, 1):
        def mx(x, sx=sx):
            return x if sx < 0 else -x
        ns, nn = ("+y", "-y")
        for name in ("west_hall", "west_hall_s", "west_hall_n"):
            (x0, y0, z0), (x1, y1, z1) = _air(name)
            parts.append(P.vault_ribs((min(mx(x0), mx(x1)), y0, z0), (max(mx(x0), mx(x1)), y1, z1), "y",
                                      spacing=256, rise=48, texture="vt_marble"))
        # Windows high on the south walls, pilasters between them.
        for x in (-2304, -1952, -1600, -1152):
            y = -1920 if x == -1152 else -2176
            parts.append(_window((mx(x), y, Z_MID), ns, 128, shaft=x in (-1952, -1152)))
        parts.append(_pilasters([(mx(x), -2176) for x in (-2400, -2112, -1776, -1488)], ns, Z_MID, 288))
        parts.append(_pilasters([(mx(x), -1664) for x in (-1536, -1024)], nn, Z_MID, 288))
        # Statues on plinths (standing cover, head-high) and a display case (crouch).
        parts += [_statue((mx(-2048), -1880), Z_MID), _statue((mx(-1216), -1704), Z_MID),
                  _statue((mx(-2432), -1704), Z_MID),
                  P.Prefab(detail=[box((min(mx(-2256), mx(-2144)), -2176, 0), (max(mx(-2256), mx(-2144)), -2128,
                                                                              P.COVER_CROUCH),
                                       {"top": "{grate1", "all": TRIM})])]
        parts += [P.hanging_lantern((mx(x), y, 288), 72, RECIPE) for x, y in ((-1280, -1792), (-2112, -2048),
                                                                               (-2432, -1728))]
    # Portrait Hall: framed portraits (painted panels) above head height,
    # benches, two display cases (crouch cover), chandeliers.
    for x in (-640, -320, 320, 640):
        parts.append(P.decal((x, -1088, 160), "-y", "vt_panel", 96, 128, depth=4, back=TRIM))
        parts.append(P.door_frame((x, -1092, 160), "x", 96, 128, 0, TRIM))
    parts += [
        P.vault_ribs((-896, -1536, 0), (896, -1088, 320), "x", spacing=384, rise=64, texture="vt_marble"),
        P.bench((-448, -1440, 0), "+y", 160, back=True, texture="vt_parquet"),
        P.bench((448, -1440, 0), "+y", 160, back=True, texture="vt_parquet"),
        P.Prefab(detail=[box((-576, -1264, 0), (-384, -1216, P.COVER_CROUCH), {"top": "{grate1", "all": TRIM}),
                         box((384, -1264, 0), (576, -1216, P.COVER_CROUCH), {"top": "{grate1", "all": TRIM})]),
        P.chandelier((-448, -1312, 320), 96, recipe=RECIPE), P.chandelier((448, -1312, 320), 96, recipe=RECIPE),
        P.door_frame((0, -1056, 0), "x", 256, 192, 64, TRIM),
    ]
    P.merge(parts).place(m)


def _stacks(m: MapFile) -> None:
    """The Stacks: rows of bookcases round the solid reading-room core;
    reading tables; the rows break the long lines from the South Arch."""
    parts = [
        _stack(-704, -896, -320, -864, 0), _stack(320, -896, 704, -864, 0),
        _stack(-704, -224, -384, -192, 0), _stack(384, -224, 704, -224 + 32, 0),
        _stack(-160, -704, 160, -672, 0, 160), _stack(-160, -480, 160, -448, 0, 160),
        P.table((-464, -576, 0), "+y", 128, 48), P.table((464, -576, 0), "+y", 128, 48),
        P.candles((-464, -576, P.COVER_CROUCH), RECIPE), P.candles((464, -576, P.COVER_CROUCH), RECIPE),
        P.bookshelf((-768, -96, 0), "+x", 192, 160), P.bookshelf((768, -96, 0), "-x", 192, 160),
        P.bookshelf((-768, -896, 0), "+x", 192, 160), P.bookshelf((768, -896, 0), "-x", 192, 160),
        P.arcane_lantern((-320, 64, 176), "-y", RECIPE), P.arcane_lantern((320, 64, 176), "-y", RECIPE),
        P.wall_torch((-736, -800, 176), "+x", RECIPE, sound=False), P.wall_torch((736, -800, 176), "-x", RECIPE,
                                                                                  sound=False),
        P.hanging_lantern((0, -864, 256), 64, RECIPE),
        P.hanging_lantern((-576, -960, 256), 64, RECIPE), P.hanging_lantern((576, -960, 256), 64, RECIPE),
        P.door_frame((0, 96, 0), "x", 288, 176, 64, TRIM),
        P.beams((-768, -448, 0), (768, 64, 256), "x", spacing=192, texture=SHELF_WOOD),
    ]
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# Mid: the library atrium
# ---------------------------------------------------------------------------

def _atrium(m: MapFile) -> None:
    """Galleries on columns, railings, ribs, violet lanterns, windows, the
    bookshelf route to the balcony window and the east updraft."""
    gz = Z_GAL
    parts = [
        _columns([(-784, y) for y in (384, 640, 896, 1152)] + [(784, y) for y in (384, 640, 896, 1152)]
                 + [(x, 240) for x in (-608, -352, 352, 608)], 0, Z_GAL - GAL_SLAB, 16),
        P.railing((-768, 256, gz), (-768, 896, gz), texture=TRIM),
        P.railing((-768, 1024, gz), (-768, 1280, gz), texture=TRIM),
        P.railing((-768, 256, gz), (-112, 256, gz), texture=TRIM),
        P.railing((112, 256, gz), (768, 256, gz), texture=TRIM),
        P.railing((768, 256, gz), (768, 1024, gz), texture=TRIM),
        P.railing((768, 1152, gz), (768, 1280, gz), texture=TRIM),
        P.skill_gap((-110, 192, gz), "+x", 220, 128, body=TRIM),
        P.vault_ribs((-896, 128, 0), (896, 1408, 512), "x", spacing=320, rise=96, texture="vt_marble"),
        # Bookcases under the galleries (standing cover along the walls).
        P.bookshelf((-896, 448, 0), "+x", 192, 128), P.bookshelf((-896, 1056, 0), "+x", 192, 128),
        P.bookshelf((896, 320, 0), "-x", 160, 128), P.bookshelf((896, 1056, 0), "-x", 192, 128),
        # Reading desks round the orrery (crouch cover).
        P.table((-448, 768, 0), "+y", 128, 48), P.table((448, 1088, 0), "+y", 128, 48),
        P.table((-384, 448, 0), "+x", 128, 48),
        # Bookshelf tops to the balcony window: 56, 112, 152, 192, then the 232 sill.
        _skill_step(256, 320, 1344, 64, 0, P.LEDGE_CROUCH_JUMP),
        _skill_step(192, 256, 1344, 64, 0, 112),
        _skill_step(128, 192, 1344, 64, 0, 152),
        _skill_step(-64, 128, 1344, 64, 0, 192),
        P.Prefab(detail=[box((-64, 1404, 228), (64, 1408, 232), P.SKILL_TRIM)]),
        # Updraft: atrium floor to the East Gallery (railing gap above it).
        P.jump_pad((688, 1088, Z_MID), 256, recipe=RECIPE),
        # Arch frames.
        P.door_frame((-928, 792, gz), "y", 144, 160, 64, TRIM), P.door_frame((944, 608, 0), "y", 192, 192, 96, TRIM),
        P.door_frame((-832, 1472, gz), "x", 128, 160, 128, TRIM), P.door_frame((832, 1472, gz), "x", 128, 160, 128, TRIM),
        # Chandeliers and the violet lanterns of the atrium.
        P.chandelier((-448, 448, 512), 160, recipe=RECIPE), P.chandelier((448, 448, 512), 160, recipe=RECIPE),
        P.chandelier((-448, 1088, 512), 160, recipe=RECIPE), P.chandelier((448, 1088, 512), 160, recipe=RECIPE),
    ]
    for y in (384, 1152):
        parts += [P.arcane_lantern((-896, y, gz + 160), "+x", RECIPE), P.arcane_lantern((896, y, gz + 160), "-x", RECIPE)]
    for x in (-576, 576):
        parts.append(P.arcane_lantern((x, 1408, 160), "-y", RECIPE))
    for y in (576, 1280):
        parts += [_window((-896, y, gz), "+x", 96, shaft=y == 576), _window((896, y, gz), "-x", 96, shaft=y == 1280)]
    for x in (-448, 448):
        parts.append(_window((x, 128, gz), "+y", 96, shaft=False))
    P.merge(parts).place(m)


def _orrery(m: MapFile) -> None:
    """The great orrery under the oculus: the drum (a fireball step, its rim
    on the skill trim), the spindle, the sun and two planets on brass rings."""
    cx, cy = 0, 768
    ring_z = 288
    parts = [P.Prefab(detail=[
        prism((cx, cy), 184, 8, 100, 120, P.SKILL_TRIM),
        prism((cx, cy), 16, 8, 128, 352, TRIM),
        prism((cx, cy), 48, 12, 352, 448, "rune_glow1"),
        box((cx - 224, cy - 4, ring_z), (cx + 224, cy + 4, ring_z + 8), TRIM),
        box((cx - 4, cy - 224, ring_z + 24), (cx + 4, cy + 224, ring_z + 32), TRIM),
        prism((cx + 224, cy), 24, 8, ring_z - 20, ring_z + 28, "vt_marble"),
        prism((cx, cy - 224), 16, 8, ring_z + 8, ring_z + 48, "vt_marble"),
    ])]
    parts.append(P.Prefab(entities=[
        point_entity("light", (cx + 96, cy - 96, 260), light=200, _color=(255, 200, 150), wait=0.6),
        point_entity("env_glow", (cx, cy, 400), model="sprites/glow_soft", rendercolor=(255, 210, 160), scale=1.4,
                     renderamt=170)]))
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# A: the grand stair and the observatory
# ---------------------------------------------------------------------------

def _a_lane(m: MapFile) -> None:
    parts = [
        _window((-2880, -1536, Z_MID), "+x", 192, 64, 192), _window((-2880, -1216, Z_MID), "+x", 288, 64, 192, False),
        _window((-2368, -1280, Z_MID), "-x", 288, 64, 192),
        _window((-2880, -896, Z_OBS), "+x", 96), _window((-2880, -512, Z_OBS), "+x", 96, shaft=False),
        P.chandelier((-2624, -1376, 512), 160, recipe=RECIPE, colour=L.CANDLE),
        P.chandelier((-2624, -896, 544), 128, recipe=RECIPE, colour=L.CANDLE),
        P.arch((-2496, -1664, 0), "x", 256, 96, 224, 32, "round", wall="vt_marble", trim=TRIM),
        P.arch((-2776, -288, Z_OBS), "x", 208, 56, 160, 64, "round", wall="vt_marble", trim=TRIM),
        P.arch((-2472, -288, Z_OBS), "x", 208, 56, 160, 64, "round", wall="vt_marble", trim=TRIM),
        P.wall_torch((-2672, -512, Z_OBS + 176), "-x", RECIPE), P.wall_torch((-2576, -512, Z_OBS + 176), "+x", RECIPE),
        # West passage (A from mid): a carpet runner, lanterns, windows.
        _window((-1152, 704, Z_GAL), "+y", 128, shaft=False),
        P.hanging_lantern((-1216, 784, 448), 96, RECIPE),
        P.door_frame((-1376, 944, Z_OBS), "y", 128, 160, 64, TRIM),
    ]
    P.merge(parts).place(m)


def _observatory(m: MapFile) -> None:
    """Nexus A, the open site: a colonnade splits the chart aisle (west, where
    the split doors come in) from the dome floor; the telescope pier under
    the dome slit; instrument cabinets and desks; candles and brass (warm)."""
    z = Z_OBS
    px, py = PIER_A
    tube = [box((px - 24, py - 48 + 64 * i, z + 256 + 24 * i), (px + 24, py + 16 + 64 * i, z + 304 + 24 * i), TRIM)
            for i in range(5)]
    parts = [
        P.Prefab(world=[prism((px, py), 80, 8, z, 576, "vt_marble")]),
        P.Prefab(detail=[prism((px, py), 120, 8, z, z + P.COVER_CROUCH, {"top": TRIM, "all": "vt_marble"})] + tube),
        _colonnade_y(-2496, 480, 3, 256, z, 176, 320),
        # Site cover (P13): two cabinets (standing), a desk and a globe stand (crouch).
        _cabinet(-1536, 768, -1472, 864, z), _cabinet(-1856, 1152, -1760, 1216, z),
        P.table((-1696, 880, z), "+x", 96, 48), P.candles((-1696, 880, z + P.COVER_CROUCH), RECIPE),
        P.Prefab(detail=[prism((-1504, 1232), 28, 8, z, z + P.COVER_CROUCH, {"top": TRIM, "all": "vt_marble"})]),
        # Desks west of the pier: the Covenant's post-plant cover.
        P.table((-2112, 576, z), "+y", 128, 48), P.candles((-2112, 576, z + P.COVER_CROUCH), RECIPE),
        P.table((-2112, 256, z), "+y", 128, 48), P.candles((-2088, 256, z + P.COVER_CROUCH), RECIPE),
        # The chart aisle: desks, cabinets and shelves.
        P.table((-2624, 96, z), "+y", 128, 48), P.candles((-2624, 96, z + P.COVER_CROUCH), RECIPE),
        P.door_frame((-2656, 416, z), "x", 192, 160, 64, TRIM), P.door_frame((-1760, 416, z), "x", 192, 160, 64, TRIM),
        _cabinet(-2880, 640, -2816, 768, z), _cabinet(-1472, 128, -1408, 256, z),
        P.bookshelf((-2880, 1088, z), "+x", 192, 160), P.bookshelf((-2624, 1408, z), "-y", 256, 160),
        # Warm light: chandeliers, candles, torches, the site light.
        P.chandelier((-2624, 0, 480), 112, recipe=RECIPE, colour=L.CANDLE),
        P.chandelier((-2624, 1088, 576), 160, recipe=RECIPE, colour=L.CANDLE),
        P.chandelier((-1856, 64, 480), 112, recipe=RECIPE, colour=L.CANDLE),
        P.chandelier((-1664, 1152, 576), 160, recipe=RECIPE, colour=L.CANDLE),
        P.wall_torch((-1408, 640, z + 176), "-x", RECIPE), P.wall_torch((-1408, 1088, z + 176), "-x", RECIPE),
        P.wall_torch((-2880, 256, z + 176), "+x", RECIPE),
        _window((-2880, 832, z), "+x", 128, 64, 192, shaft=False), _window((-2880, -96, z), "+x", 96),
        _window((-2624, 1408, z), "-y", 128, 64, 192, shaft=False), _window((-1600, 1408, z), "-y", 128, 64, 192),
        _window((-1856, -256, z), "+y", 96, shaft=False),
        P.door_frame((-2208, 1472, z), "x", 192, 160, 128, TRIM),
    ]
    P.merge(parts).place(m)
    L.site_light(m, SITE_A_CENTRE, "A", RECIPE)


# ---------------------------------------------------------------------------
# Warden side: faculty hall, walks, balcony, porch
# ---------------------------------------------------------------------------

def _warden_side(m: MapFile) -> None:
    z = Z_GAL
    parts = [
        _banner((-160, 2368, z), "-y", "wardens"), _banner((160, 2368, z), "-y", "wardens"),
        P.decal((0, 2368, z + 280), "-y", "vt_rune", 128, 32, depth=4, back=TRIM),
        P.bookshelf((-448, 2208, z), "+x", 192, 160), P.bookshelf((448, 2208, z), "-x", 192, 160),
        P.chandelier((-224, 2144, 448), 112, recipe=RECIPE), P.chandelier((224, 2144, 448), 112, recipe=RECIPE),
        P.table((-256, 2304, z), "+y", 160, 48), P.table((256, 2304, z), "+y", 160, 48),
        P.candles((-256, 2304, z + P.COVER_CROUCH), RECIPE), P.candles((256, 2304, z + P.COVER_CROUCH), RECIPE),
        P.bench((-256, 1984, z), "-y", 160), P.bench((256, 1984, z), "-y", 160),
        P.beams((-1856, 1536, z), (-512, 1792, 448), "y", spacing=256, texture=SHELF_WOOD),
        P.beams((512, 1536, z), (1856, 1792, 448), "y", spacing=256, texture=SHELF_WOOD),
        # The librarian's balcony: a desk at the window, shelves, candles.
        P.table((-160, 1600, z), "+y", 96, 48), P.candles((-160, 1600, z + P.COVER_CROUCH), RECIPE),
        P.bookshelf((-448, 1600, z), "+x", 96, 128), P.bookshelf((448, 1760, z), "-x", 96, 128),
        P.bookshelf((-256, 1856, z), "-y", 256, 160), P.bookshelf((256, 1856, z), "-y", 256, 160),
        P.hanging_lantern((0, 1600, 416), 96, RECIPE),
        P.door_frame((-480, 1736, z), "y", 112, 160, 64, TRIM), P.door_frame((480, 1592, z), "y", 112, 160, 64, TRIM),
        # Porch: windows, a torch by the teleporter.
        _window((-2304, 1600, z), "+x", 96, shaft=False), P.hanging_lantern((-2016, 1696, 448), 96, RECIPE),
    ]
    for x in (-1600, -1216, 1216, 1600):
        parts.append(_window((x, 1792, z), "-y", 96, shaft=x in (-1216, 1600)))
    for x in (-1408, -896, 896, 1408):
        parts.append(P.hanging_lantern((x, 1664, 448), 80, RECIPE))
    for sx in (-1, 1):
        parts += [P.door_frame((sx * 480, 2080, z), "y", 192, 160, 64, TRIM),
                  _window((sx * 832, 2048, z), "-x" if sx > 0 else "+x", 96, shaft=False)]
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# B: the bay, the labs and the service lane
# ---------------------------------------------------------------------------

def _bay(m: MapFile) -> None:
    """The broken reading bay: rubble round the hole (the drop-down), the
    hole's lips on the skill trim (the updraft lands there), shelves."""
    zb = Z_BAY
    lip = {"top": P.SKILL_TRIM, "all": "vt_marble"}
    parts = [
        P.Prefab(detail=[box((1136, 496, zb), (1360, 512, zb + 2), lip), box((1136, 704, zb), (1360, 720, zb + 2), lip),
                         box((1136, 512, zb), (1152, 704, zb + 2), lip), box((1344, 512, zb), (1360, 704, zb + 2), lip)]),
        P.boulder((1424, 400, zb), 40, P.COVER_CROUCH, texture="vt_marble", seed=11),
        P.boulder((1056, 368, zb), 36, P.COVER_CROUCH, texture="vt_marble", seed=12),
        P.bookshelf((1472, 832, zb), "-x", 192, 160), P.bookshelf((1216, 960, zb), "-y", 224, 160),
        P.hanging_lantern((1248, 800, 352), 96, RECIPE, colour=L.COOL),
        _window((1472, 384, zb), "-x", 96),
        # Under the floor: the updraft back up, the lab west door.
        P.jump_pad((1248, 608, Z_LAB), 208, recipe=RECIPE),
        P.door_frame((1632, 736, Z_LAB), "y", 192, 160, 64, TRIM),
        P.arcane_lantern((1088, 640, Z_LAB + 120), "+x", RECIPE, colour=ALCHEMY),
        P.arcane_lantern((1600, 384, Z_LAB + 120), "-x", RECIPE, colour=ALCHEMY),
        P.arcane_lantern((1376, 896, Z_LAB + 120), "-y", RECIPE, colour=ALCHEMY),
        P.hanging_lantern((944, 608, 192), 32, RECIPE),
    ]
    P.merge(parts).place(m)


def _labs(m: MapFile) -> None:
    """Nexus B, the tight site: vats and shelves in a ring round the still,
    blue-green alchemical light; the stores south of it (where the service
    hall comes in) behind a wall with two doors."""
    z = Z_LAB
    (sx0, sy0, _), (sx1, sy1, _) = STILL
    cx, cy = (sx0 + sx1) / 2, (sy0 + sy1) / 2
    parts = [
        P.Prefab(detail=[box((sx0 - 8, sy0 - 8, 120), (sx1 + 8, sy1 + 8, 160), TRIM),
                         box((sx0 - 8, sy0 - 8, z), (sx1 + 8, sy1 + 8, z + 16), TRIM)]),
        # Site cover (P13): two shelves (standing), two vats (crouch).
        _stack(2176, 512, 2240, 672, z, 160),
        _stack(1920, 1248, 1984, 1344, z, P.COVER_STAND), _stack(2240, 1024, 2304, 1120, z, P.COVER_STAND),
        _vat(2176, 960, z), _vat(1920, 1152, z),
        # The ring round the still: vats, shelves.
        _vat(2624, 704, z, 32), _vat(2624, 1120, z, 32), _stack(2304, 1184, 2400, 1248, z, P.COVER_STAND),
        P.bookshelf((2752, 960, z), "-x", 192, 192), P.bookshelf((1664, 1216, z), "+x", 192, 192),
        P.bookshelf((2240, 1408, z), "-y", 256, 160),
        # The stores: crates, a work table, shelves.
        _vat(2112, 160, z), _vat(1824, 0, z, 32),
        _stack(2000, 64, 2064, 192, z, 160), P.crate_stack((2304, 128, z), "tall", texture="fm_crate"),
        P.crate_stack((2624, 192, z), "low", texture="fm_crate"), _stack(2464, 40, 2560, 104, z, 192),
        P.bookshelf((1664, 0, z), "+x", 192, 192), P.bookshelf((2752, 0, z), "-x", 192, 192),
        P.table((1856, -96, z), "+x", 128, 48), P.candles((1856, -96, z + P.COVER_CROUCH), RECIPE, colour=ALCHEMY),
        P.door_frame((1952, 416, z), "x", 192, 176, 64, TRIM), P.door_frame((2592, 416, z), "x", 192, 176, 64, TRIM),
        
        P.door_frame((2560, -224, z), "x", 256, 176, 64, TRIM), P.door_frame((2464, 1472, z), "x", 192, 176, 128, TRIM),
    ]
    for wall, facing in (((1664, 576), "+x"), ((2752, 1280), "-x"), ((2752, 640), "-x"), ((1856, 1408), "-y"),
                         ((1856, -192), "+y"), ((2752, 96), "-x")):
        parts.append(P.arcane_lantern((wall[0], wall[1], z + 176), facing, RECIPE, colour=ALCHEMY))
    parts += [P.Prefab(entities=[
        point_entity("light", (cx, sy0 - 48, 80), light=ALCHEMY_GLOW.value, _color=ALCHEMY, wait=ALCHEMY_GLOW.wait,
                     style=L.STYLE_PULSE),
        point_entity("env_glow", (cx, sy0 - 16, 96), model="sprites/glow_soft", rendercolor=ALCHEMY, scale=1.2,
                     renderamt=170)])]
    P.merge(parts).place(m)
    L.site_light(m, SITE_B_CENTRE, "B", RECIPE, height=224)


def _b_lane(m: MapFile) -> None:
    """The east stair down and the service hall: iron floor, crates, pipes."""
    z = Z_LAB
    parts = [
        _window((2880, -1536, Z_LAB), "-x", 224, 64, 192), _window((2368, -1216, z), "+x", 288, 64, 192, False),
        _window((2880, -960, z), "-x", 96, shaft=False), _window((2880, -576, z), "-x", 96),
        P.chandelier((2624, -1376, 320), 96, recipe=RECIPE, colour=L.COOL),
        P.arch((2496, -1664, 0), "x", 256, 96, 224, 32, "round", wall="vt_marble", trim=TRIM),
        P.crate_stack((2432, -896, z), "tall", texture="fm_crate"), P.crate_stack((2816, -448, z), "low", texture="fm_crate"),
        P.barrels((2800, -800, z), 2, sides="fm_barrel"),
        P.Prefab(detail=[box((2368, -1088, z + 160), (2384, -256, z + 176), "metal_plate1"),
                         box((2864, -1088, z + 144), (2880, -256, z + 160), "metal_plate1")]),
        _hoist(-672, z),
        P.wall_torch((2368, -720, z + 176), "+x", RECIPE, sound=False),
        P.wall_torch((2880, -656, z + 176), "-x", RECIPE, sound=False),
        P.crate_stack((2496, -544, z), "tall", texture="fm_crate"), P.crate_stack((2720, -832, z), "wide", texture="fm_crate"),
        P.hanging_lantern((2624, -768, 192), 64, RECIPE, colour=L.COOL),
        P.hanging_lantern((2624, -416, 192), 64, RECIPE, colour=L.COOL),
        # The lab stair (Wardens' way to B).
        _window((2624, 1664, Z_LAB), "-x", 288, 64, 192), P.hanging_lantern((2144, 1664, 448), 96, RECIPE),
    ]
    P.merge(parts).place(m)


# Rooms that get the plinth course and the wainscot cap (no stairs inside).
TRIMMED = ("undercroft", "west_hall", "west_hall_s", "west_hall_n", "east_hall", "east_hall_s", "east_hall_n",
           "portrait_hall", "stacks_s", "stacks_w", "stacks_e", "stacks_n", "stair_top", "chart_hall", "observatory",
           "walk_w", "walk_e", "balcony", "faculty", "fac_w", "fac_e", "bay", "labs", "lab_stores", "svc_hall")


def _walls_and_ceilings(m: MapFile) -> None:
    """Break the big wall faces (plinths, wainscot caps, pilasters) and the
    flat ceilings (beams, coffers, ribs), and furnish the long rooms: the
    Stair Top's statues, the Chart Hall's globe and chart tables, the
    Portrait Hall's busts."""
    zo = Z_OBS
    parts = [_trim(name) for name in TRIMMED]
    parts += [
        # Stair Top: pilasters, ribs, two statues, a crouch wall before the split.
        _pilasters([(-2880, y) for y in (-992, -704, -416)], "+x", zo, 544),
        _pilasters([(-2368, y) for y in (-992, -704, -416)], "-x", zo, 544),
        P.vault_ribs((-2880, -1088, zo), (-2368, -320, 544), "x", spacing=256, rise=48, texture="vt_marble"),
        _statue((-2832, -832), zo), _statue((-2416, -832), zo),
        P.low_wall((-2720, -768, zo), (-2528, -768, zo), P.COVER_CROUCH, 24, "vt_marble", cap=TRIM),
        # Chart Hall: pilasters, beams, the great globe (head-high), chart tables (crouch).
        _pilasters([(x, -256) for x in (-2240, -1984, -1664)], "+y", zo, 480),
        _pilasters([(x, 384) for x in (-2304, -2048)], "-y", zo, 480),
        _pilasters([(-2880, y) for y in (-224, 96)], "+x", zo, 480),
        P.beams((-2880, -256, zo), (-1408, 384, 480), "y", spacing=256, texture=SHELF_WOOD),
        _globe((-2112, 64), zo),
        P.table((-2560, 160, zo), "+x", 160, 96), P.candles((-2560, 160, zo + P.COVER_CROUCH), RECIPE),
        P.table((-1696, -96, zo), "+x", 160, 96),
        P.hanging_lantern((-2272, 256, 480), 64, RECIPE), P.hanging_lantern((-1568, 256, 480), 64, RECIPE),
        # Portrait Hall: pilasters between the portraits, busts on plinths.
        _pilasters([(x, -1088) for x in (-800, -480, 480, 800)], "-y", 0, 320),
        _pilasters([(x, -1536) for x in (-480, -192, 192, 480)], "+y", 0, 320),
        _statue((-704, -1376), 0), _statue((704, -1376), 0),
        # Service Hall: pilasters; ceiling beams.
        _pilasters([(2368, y) for y in (-960, -448)], "+x", Z_LAB, 192),
        _pilasters([(2880, y) for y in (-800, -384)], "-x", Z_LAB, 192),
        P.beams((2368, -1088, Z_LAB), (2880, -256, 192), "x", spacing=256, texture=SHELF_WOOD),
        # Ceilings elsewhere: ribs in the dome and the undercroft, beams in the
        # labs, stores and bay, coffers in the faculty hall.
        P.vault_ribs((-2880, 448, zo), (-1408, 1408, 576), "x", spacing=320, rise=64, texture="vt_marble"),
        P.vault_ribs((-512, -3136, Z_UC), (512, -2560, 192), "x", spacing=192, rise=32, texture="vt_marble"),
        P.beams((1664, 448, Z_LAB), (2752, 1408, 160), "y", spacing=256, texture=SHELF_WOOD),
        P.beams((1664, -192, Z_LAB), (2752, 384, 160), "y", spacing=256, texture=SHELF_WOOD),
        P.beams((992, 320, Z_BAY), (1472, 960, 352), "x", spacing=192, texture=SHELF_WOOD),
        P.beams((-448, 1920, Z_GAL), (448, 2368, 448), "x", spacing=128, texture=SHELF_WOOD),
        P.beams((-448, 1920, Z_GAL), (448, 2368, 448), "y", spacing=192, texture=SHELF_WOOD, corbels=False),
        _pilasters([(x, 2368) for x in (-352, 352)], "-y", Z_GAL, 448),
    ]
    P.merge(parts).place(m)


def _globe(at, z: float) -> P.Prefab:
    """The Chart Hall's great globe: a brass stand (crouch height) and a
    sphere of three frusta up to 200 (head-high: it breaks the hall's lines)."""
    x, y = at
    sea = {"top": "vt_marble", "bottom": "vt_marble", "all": "vt_panel"}
    return P.Prefab(detail=[prism((x, y), 24, 8, z, z + P.COVER_CROUCH, TRIM),
                            prism((x, y), 56, 12, z + P.COVER_CROUCH, z + 72, sea),
                            prism((x, y), 80, 12, z + 72, z + 168, sea),
                            prism((x, y), 56, 12, z + 168, z + 200, sea),
                            box((x - 4, y - 92, z + 116), (x + 4, y + 92, z + 124), TRIM)])


def _fills(m: MapFile) -> None:
    for name, mins, maxs, _, _ in AIR:
        if name in NO_FILL:
            continue
        for lo, hi in FILL_SPLIT.get(name, [((mins[0], mins[1]), (maxs[0], maxs[1]))]):
            L.fill_lights(m, (lo[0], lo[1], mins[2]), (hi[0], hi[1], maxs[2]), RECIPE,
                          FILL_COLOUR.get(name, L.NEUTRAL))
