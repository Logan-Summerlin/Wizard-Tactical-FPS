"""frostmere_harbor: Frostmere Harbor, the pre-alpha harbour map (docs/design/maps-prealpha.md §6).

A frozen port at dawn under an aurora (``sky_aurora``). Mostly indoors: a
harbour district of big sheds and halls. The quay is the one outdoor lane
and the frozen dock the one short open piece. +X east, +Y north; the
Covenant start in the south (the slipway shed), the Wardens in the north
(the guild hall). Nexus A (warm) is the market hall in the west, Nexus B
(cool) the deck of a ship frozen into the boathouse in the east.

Plan (x -2880..2880, y -3008..2112; floors at z 0 unless noted)::

  y 2112 +--------------------------------------------------------------------------------+
         |      [ FISH GALLERY z128 ]====[ GUILD HALL z128: Warden spawn ]====[ SAIL GALLERY z128 ]
         |      [FISH ]        sw stair |        | back stair                   [ SAIL LOFT z192 ]
         |      [STAIR]  [CHAND_N]==[ LOBBY ]==[TACKLE_N]  [ OFFICE z192 ]       | catwalk door
    1408 | [nook][ MARKET HALL ]  [C]  | north door        window | side door   [ BOATHOUSE       ]
         | [ Q ][ NEXUS A:      ]==[H]  [ CUSTOMS WAREHOUSE (mid) ]  [TACKLE]===[ catwalk z192,   ]
         | [ U ][ stalls, nook ]  [A]  [ rows, weigh scale,     ]==[STORE ]   [ SHIP: NEXUS B  ]
         | [ A ]=quay door        [N]  [ rafters z192           ]  [      ]===[ deck z64, slip ]
     448 | [ Y ]                  [D]==[ big door (portcullis)  ]wicket    [ water gate     ]
         | [   ]=[ROPEWALK]       [L]       |                      [TALLY]    [ FROZEN DOCK  ]=[PIER]
         | [ c ] [ covered ]      [Y]  [ LOADING BAY ]=============[     ]    [ pier heads   ] [LANE]
         | [ r ] [ shed    ]           [ (bonded yard)]                                  [ICE CELLAR z-224]
         | [ a ] [         ]           [ SEA PASSAGE ]                                    (underpass, one
         | [ n ]=[ROPEWALK ]                 | sea stair                                    bend, up into
         | [ e ]                             |                                              the boathouse)
   -2496 | [foot]=[NET LANE]=[COOPERAGE]=[ SLIPWAY SHED: Covenant ]=[SALT STORE]=[GUTTING SHED]
  -3008  +--------------------------------------------------------------------------------+
         x -2880                               0                                        2880

Callouts: Slipway (Covenant spawn), Cooperage, Net Lane, Quay (Foot, Timber,
Cargo, Hut, Net Shed, Crane), Ropewalk, Market (Nexus A; Fishmonger = the
splash nook, Stalls, Quay Door), Chandlery, Fish Stair, Fish Gallery, Guild
Hall (Warden spawn), Lobby, Office (the window room), Warehouse (mid: Big
Door, Scale, Rows, Rafters), Loading Bay, Sea Stair, Sea Passage, Tally (the
wicket passage), Tackle, Boathouse (Nexus B: Deck, Stern, Bow, Slip,
Catwalk), Sail Gallery, Sail Loft, Dock (Pier heads, Water Gate), Pier Lane,
Ice Cellar, Salt Store, Gutting Shed.

Lanes (P1): A main = the quay (outdoor, snow underfoot) with the ropewalk (a
long covered shed, planks underfoot) as its covered counter-route (P10): it
leaves the quay at the foot and rejoins it behind the crane, the flank of a
holder at the quay door. Mid = sea stair -> loading bay -> big door (the
map's one timed gate, P19, the contested choke) -> warehouse; the tally
passage and its wicket are the slower way round (about 4 s). B main = the
ice cellar (an underpass with one bend, stone underfoot); B second way = the
frozen dock (ice underfoot) through the water gate. Mid reaches A through
the chandlery (wood underfoot) and B through the tackle store (cobbles); the
Wardens' rotations are the fish stair, the sail loft (onto the catwalk and
the bow stair) and the lobby's two passages behind mid (chand_n, tackle_n,
P17). Every main route walks (P20). Entrances: A = quay door, chandlery,
fish stair; B = water gate, cellar door, tackle door, bow stair / catwalk.
Sealable by one 256 wall (P25): A none (all 288-320); B only the cellar door
(the loft door is 288).

Motifs (map-design-principles §4): long hall with a side cubby (the quay and
its net shed), boost tower (the crane), window room over mid (the office),
gate-timed choke (the big door), underpass (the ice cellar), catwalk loop
(the boathouse), fireball step (the stern), drop-downs (the rafters and the
catwalk into their rooms).

Skill routes (P21-P23, every lip on the ``kit_skill`` band):

1. **Signature, the crane boost tower:** the crane plinth near the quay's
   north end is a 128 ledge beside a 56 bollard block. One player crouches
   on the block, the other jumps onto them and is stood up onto the plinth: an
   off-angle over the quay's north half and the quay door (no time saved).
2. **Crate-stack crouch-jumps to the rafters:** the warehouse's north-west
   corner, 56 -> 96 -> 152 -> rafters 192: the rafter walk along the north
   wall, its spine over the rows and the office's side door. Reaches the
   office from mid without the Wardens' back stair (about 2 s).
3. **Fireball step to the stern:** from the slip ice the stern is 144 up;
   the walk (slip steps, walkway, gangplank) is about 2 s longer.
4. **Strafe gap between the pier heads:** 220 between the two pier heads on
   the dock (both 80 above the ice); saves the steps down and up (about 1 s)
   and lands on the west pier head, an off-angle on the water gate.

Skill metrics (movement-metrics.md tables B, E, F, J; the margin is how much
the player has to spare, or how far the route is from being walkable):

* Crane: 56 bollard = crouch-jump (max 62.94, margin 6.9). 128 plinth: from
  the bollard 72 up, more than a crouch-jump (not solo, margin 9.1); with a
  crouched teammate on the bollard 56 + 36 + 62.94 = 154.9 (margin 26.9);
  from the floor on a standing teammate 72 + 62.94 = 134.9 (margin 6.9).
* Crate climb: 56 crouch-jump (6.9), 96 a jump of 40 (apex 44.97, 4.97),
  152 a crouch-jump of 56 (6.9), rafters a jump of 40 (4.97); 0 -> 96 at once
  is out of reach (needs 96 > 62.94).
* Stern: 144 over the slip ice; out of reach on foot (crouch-jump 62.94) and
  with a one-player boost (134.9): margin 9.1. A fireball at the feet gives
  up to 400 u/s (self_knockback, linear falloff): about 100 standing, about
  250-280 with a jump and a duck: about 100 to spare.
* Pier gap 220 (both tops level): a plain running jump covers 168 at 250 u/s
  and about 202 at the hop cap of 300 u/s (0.672 s in the air): short by 52
  and 18. Strafing in the air: about 192 at 250 u/s (short by 28: a crouch-
  jump adds 13-16, still short, so a player arrives hopping) and about 226 at
  300 u/s (6 to spare); at 280 u/s or more the gap is the kit's skill gap.

Site anchors: A, anchor at the fish stair foot (covers the quay door and the
chandlery door), exposed hold in the south-east corner, post-plant behind the
crates in the site's south-east, splash nook = the fishmonger's nook (192
deep, behind a 40 counter). B, anchor on the east catwalk's south end (slip,
water gate and cellar door), exposed hold on the stern, post-plant behind the
deck cargo, splash pocket = the slip under the stern (128 deep).

Retakes (second pass): at A the fish loft, a balcony at z128 off the fish
stair's landing, looks over the market with a crenellated front and drops
128 into the site; a standing screen at the fish stair foot and a crate stack
by the chandlery door cover the Wardens' way in from the post-plant spots
(the site's south-east and south-west). At B the catwalk fronts are
crenellated (cover on the Wardens' second angle), a standing stack covers the
foot of the west stair, and the post-plant spots are on the south deck, out
of sight of the bow stair behind the mast and the bow cargo. The big door is
solid timber leaves with the grate behind: nothing is seen through it until
it rises (first contact at mid about 12.8 s, estimated: the gate passes a
player 12.75 s after the freeze; the wicket way is about 15 s).

Landmarks (P37): the boat on the slipway; the cooperage's barrel rack; the
quay crane and the net shed; the market's chandeliers and stalls; the
warehouse's weigh scale under the office window; the frozen ship and its
mast; the guild hall's banners and columns; the dock's frozen boat.

Light: the quay, the dock and the harbour ice see the aurora sky (the
overcast recipe's strengths, the direction and colours of
``SKY_LIGHTS["sky_aurora"]``, its dome colour brought up to the overcast's
brightness: a cold, bright dawn) plus a cold fill along the sky lanes (their
high walls keep the dome off the floor). Every roofed room gets the kit's
neutral fill (closer in rooms 224 or lower, a dimmer one in doorways); the
market is warm (oil lamps, two chandeliers, Nexus A), the boathouse cool
(ice-blue lanterns and walkway lights, Nexus B). Walls at player height are
dark timber or dark brick (P34): no pale wall behind a hold, so the Wardens'
white and the Covenant's black both read; snow and ice are blue-grey.

Sight screens (P9, P40): the barrel rack, the salt bins, the rope racks in
the ropewalk, chandlery and tackle store, the quay's timber stack, cargo and
hut are solid blocks over eye height that break the long straight lines of
the south row, the ropewalk, the quay and the Wardens' passages.

Dressing: plinths, posts and rails every 320 on the long walls of the
loading bay, warehouse, tally passage and pier lane; bales, barrel piles,
sledges, carts, coils, nets and fish racks; lamp posts every 384 down the
pier lane, in the loading bay and on the dock; drifts along the quay's
sunlit wall and icicles under the dock's eaves.

As built (map_report, ericw full compile; navmesh paths at 240 u/s)::

  Covenant -> A / B        26.4 s / 25.5 s   (band 24-31)
  Wardens  -> A / B        10.9 s / 11.9 s   (band 10-15)
  Rotation A <-> B         20.2 s            (band 16-23)
  Wardens' lead, big door  3.8 s (5.3 s both hopping; portcullis 12 s)
  Longest sightline        2,835 u (no lane over 3,000)
  Envelope (navmesh)       5,704 x 5,064 u
  Spawn sight              none (buy zones, first 8 s)
"""

from __future__ import annotations

import dataclasses

from assets.sky import SKY_LIGHTS  # tools/content_gen is on sys.path for every mapgen user

from mapgen import lighting as L
from mapgen import prefabs as P
from mapgen.brushes import box, prism
from mapgen.mapfile import MapFile, brush_entity, point_entity
from mapgen.negspace import NegativeSpace

NAME = "frostmere_harbor"
TITLE = "Frostmere Harbor"
SKY = "sky_aurora"

# Heights.
SKY_Z = 576           # the one sky height (quay, dock, harbour ice)
NORTH_Z = 128         # the Wardens' band: guild hall, galleries
OFFICE_Z = 192        # the window room's floor (and the rafters, catwalk, sail loft)
DECK_Z = 64           # the ship's deck above the boathouse floor (not climbable solo)
ICE_Z = -80           # the dock's and the slip's ice
CELLAR_Z = -224       # the ice cellar's floor
SCREEN_H = 128        # sight screens (racks, bins): over eye height, under the light
PIER_GAP_WEST = 1892  # the west pier head ends here: a 220 strafe gap to the east one at 2112
CRANE_LEDGE = 128     # the boost tower's ledge (98-134; >= 56 + 64 so the 56 step does not reach it solo)
GATE_DELAY = 12       # the big door rises this long after the freeze (P19: 6-12)

ENV_MINS = (-3264, -3136, -320)
ENV_MAXS = (3008, 2240, 640)

# Textures (floor, wall, ceiling). Walls at player height are mid-tone stone
# or dark timber (P34); floors tell the lanes apart (P38).
SHED = ("fm_deck", "fm_timber", "fm_timber")
STORE = ("fm_cobble", "fm_timber", "fm_timber")
HALL = ("fm_cobble", "fm_timber", "fm_timber")
WARE = ("stone_floor1", "stone_brick1", "fm_timber")
QUAY = ("fm_snow", "fm_timber", SKY)
ROPE = ("fm_deck", "fm_timber", "fm_timber")
CHAND = ("wood_plank1", "fm_timber", "fm_timber")
CELLAR = ("stone_floor1", "stone_brick1", "stone_brick1")
ICE = ("fm_ice", "fm_timber", SKY)
HARBOUR = ("fm_ice", "rock1", SKY)
SLIP = ("fm_ice", "fm_timber", "fm_timber")
BOAT = ("fm_deck", "fm_timber", "fm_timber")
GUILD = ("fm_deck", "fm_timber", "fm_timber")
TRIM = "fm_trim"
CRATE = "fm_crate"
BARREL = "fm_barrel"
WOOD = {"top": "fm_deck", "all": "fm_timber"}
STONE = {"top": "fm_cobble", "all": "fm_stone"}

# name, mins, maxs, theme, sky. Doors are small boxes between rooms.
AIR = [
    # --- Covenant side ---------------------------------------------------------
    ("slip_shed", (-576, -3008, 0), (576, -2496, 320), SHED, False),
    ("shed_w_door", (-640, -2880, 0), (-576, -2688, 192), SHED, False),
    ("shed_e_door", (576, -2880, 0), (640, -2688, 192), SHED, False),
    ("shed_n_door", (192, -2496, 0), (384, -2432, 192), SHED, False),
    ("sea_stair", (192, -2432, 0), (384, -1920, 224), STORE, False),
    ("sea_pass", (-448, -1920, 0), (448, -1760, 224), STORE, False),
    ("bay_door", (-448, -1760, 0), (-256, -1696, 192), STORE, False),
    ("loading_bay", (-640, -1696, 0), (640, -352, 384), STORE, False),
    ("tally_door", (640, -1024, 0), (832, -864, 160), STORE, False),
    ("tally", (832, -1088, 0), (1024, -96, 192), STORE, False),
    ("wicket", (768, -224, 0), (832, -96, 160), STORE, False),
    # --- West: cooperage, net lane, quay, ropewalk -------------------------------
    ("cooperage", (-1664, -3008, 0), (-640, -2496, 288), STORE, False),
    ("coop_door", (-1728, -2880, 0), (-1664, -2624, 192), STORE, False),
    ("net_lane", (-2464, -2880, 0), (-1728, -2624, 224), ROPE, False),
    ("quay", (-2880, -2944, 0), (-2464, 1088, SKY_Z), QUAY, True),
    ("harbour", (-3200, -2944, -128), (-2880, 1088, SKY_Z), HARBOUR, True),
    ("ropewalk", (-2368, -1920, 0), (-2144, 384, 192), ROPE, False),
    ("rope_entry", (-2464, -1856, 0), (-2368, -1664, 192), ROPE, False),
    ("rope_exit", (-2464, 192, 0), (-2368, 384, 192), ROPE, False),
    # --- Nexus A: the market hall -------------------------------------------------
    ("market", (-2400, 448, 0), (-1408, 1408, 384), HALL, False),
    ("quay_door", (-2464, 704, 0), (-2400, 1024, 256), HALL, False),
    ("fish_nook", (-2592, 1152, 0), (-2400, 1344, 192), HALL, False),
    ("chandlery", (-1344, -224, 0), (-1024, 1408, 256), CHAND, False),
    ("chand_w_door", (-1408, 1088, 0), (-1344, 1376, 224), CHAND, False),
    ("chand_e_door", (-1024, -224, 0), (-768, 64, 192), CHAND, False),
    ("fish_stair", (-1824, 1408, 0), (-1536, 2048, 352), HALL, False),
    ("fish_gallery", (-1536, 1856, NORTH_Z), (-512, 2048, 352), GUILD, False),
    ("fish_loft", (-2336, 1408, NORTH_Z), (-1824, 1792, 320), HALL, False),
    ("chand_n", (-1024, 1088, 0), (-448, 1216, 176), STORE, False),
    ("tackle_n", (448, 1024, 0), (1088, 1152, 176), STORE, False),
    # --- Mid: the customs warehouse ------------------------------------------------
    ("big_door", (-144, -352, 0), (144, -288, 224), WARE, False),
    ("warehouse", (-768, -288, 0), (768, 960, 448), WARE, False),
    ("ware_n_door", (-144, 960, 0), (144, 1024, 160), WARE, False),
    ("lobby", (-448, 1024, 0), (448, 1216, 176), STORE, False),
    ("lobby_stair", (-448, 1216, 0), (-256, 1408, 352), STORE, False),
    ("office", (64, 1024, OFFICE_Z), (448, 1344, 384), GUILD, False),
    ("office_win", (192, 960, 224), (320, 1024, 296), GUILD, False),
    ("office_door", (384, 960, OFFICE_Z), (448, 1024, 320), GUILD, False),
    ("office_back", (192, 1344, OFFICE_Z), (320, 1408, 352), GUILD, False),
    ("tackle_door", (768, 640, 0), (1024, 928, 192), STORE, False),
    ("tackle", (1024, 0, 0), (1408, 1088, 256), STORE, False),
    ("tackle_e_door", (1408, 0, 0), (1536, 288, 224), STORE, False),
    # --- Wardens ------------------------------------------------------------------
    ("guild_hall", (-512, 1408, NORTH_Z), (512, 2112, 416), GUILD, False),
    ("sail_gallery", (512, 1472, NORTH_Z), (1536, 1664, 352), GUILD, False),
    ("sail_loft", (1536, 1536, OFFICE_Z), (2432, 1856, 448), GUILD, False),
    ("loft_door", (1840, 1472, OFFICE_Z), (2128, 1536, 384), GUILD, False),
    # --- Nexus B: the boathouse ---------------------------------------------------
    ("boathouse", (1536, -64, 0), (2432, 1472, 448), BOAT, False),
    ("slip", (1760, -64, ICE_Z), (2208, 384, 0), SLIP, False),
    ("water_gate", (1792, -128, ICE_Z), (2176, -64, 256), SLIP, False),
    ("dock", (1472, -768, ICE_Z), (2560, -128, SKY_Z), ICE, True),
    # --- East: salt store, gutting shed, pier lane, ice cellar ---------------------
    ("salt_store", (640, -3008, 0), (1664, -2496, 288), STORE, False),
    ("gut_door", (1664, -2880, 0), (1728, -2624, 192), STORE, False),
    ("gutting_shed", (1728, -3008, 0), (2880, -2496, 288), STORE, False),
    ("pier_lane", (2624, -2496, 0), (2880, -448, 224), STORE, False),
    ("pier_door", (2560, -768, 0), (2624, -512, 224), STORE, False),
    ("cellar_head", (2624, -448, CELLAR_Z), (2880, -64, 224), CELLAR, False),
    ("ice_cellar", (2656, -64, CELLAR_Z), (2816, 640, CELLAR_Z + 128), CELLAR, False),
    ("cellar_bend", (2464, 480, CELLAR_Z), (2656, 640, CELLAR_Z + 128), CELLAR, False),
    ("cellar_stair", (2464, 640, CELLAR_Z), (2624, 1056, 224), CELLAR, False),
    ("cellar_door", (2432, 928, 0), (2464, 1056, 192), CELLAR, False),
]

CONNECTIONS = [
    ("slip_shed", "shed_w_door"), ("slip_shed", "shed_e_door"), ("slip_shed", "shed_n_door"),
    ("shed_n_door", "sea_stair"), ("sea_stair", "sea_pass"), ("sea_pass", "bay_door"), ("bay_door", "loading_bay"),
    ("loading_bay", "big_door"), ("big_door", "warehouse"), ("loading_bay", "tally_door"),
    ("tally_door", "tally"), ("tally", "wicket"), ("wicket", "warehouse"),
    ("shed_w_door", "cooperage"), ("cooperage", "coop_door"), ("coop_door", "net_lane"),
    ("net_lane", "quay"), ("quay", "rope_entry"), ("rope_entry", "ropewalk"), ("quay", "harbour"),
    ("ropewalk", "rope_exit"), ("rope_exit", "quay"),
    ("quay", "quay_door"), ("quay_door", "market"), ("fish_nook", "market"),
    ("market", "chand_w_door"), ("chand_w_door", "chandlery"), ("chandlery", "chand_e_door"),
    ("chand_e_door", "warehouse"), ("chandlery", "chand_n"), ("chand_n", "lobby"), ("lobby", "tackle_n"),
    ("tackle_n", "tackle"), ("market", "fish_stair"), ("fish_stair", "fish_gallery"),
    ("fish_loft", "market"), ("fish_loft", "fish_stair"),
    ("fish_gallery", "guild_hall"),
    ("warehouse", "ware_n_door"), ("ware_n_door", "lobby"), ("lobby", "lobby_stair"),
    ("lobby_stair", "guild_hall"), ("warehouse", "office_win"), ("office_win", "office"),
    ("warehouse", "office_door"), ("office_door", "office"), ("office", "office_back"),
    ("office_back", "guild_hall"),
    ("warehouse", "tackle_door"), ("tackle_door", "tackle"), ("tackle", "tackle_e_door"),
    ("tackle_e_door", "boathouse"),
    ("guild_hall", "sail_gallery"), ("sail_gallery", "sail_loft"), ("sail_loft", "loft_door"),
    ("loft_door", "boathouse"),
    ("boathouse", "slip"), ("slip", "water_gate"), ("boathouse", "water_gate"), ("water_gate", "dock"),
    ("shed_e_door", "salt_store"), ("salt_store", "gut_door"), ("gut_door", "gutting_shed"),
    ("gutting_shed", "pier_lane"), ("pier_lane", "pier_door"), ("pier_door", "dock"),
    ("pier_lane", "cellar_head"), ("cellar_head", "ice_cellar"), ("ice_cellar", "cellar_bend"),
    ("cellar_bend", "cellar_stair"), ("cellar_stair", "cellar_door"), ("cellar_door", "boathouse"),
]

# Spawns, buy zones, sites.
COVENANT_SPAWNS = [(-256, -2688), (-128, -2752), (0, -2688), (128, -2752), (256, -2688)]
WARDEN_SPAWNS = [(-288, 1856), (-160, 1920), (-32, 1856), (96, 1920), (224, 1856)]
COV_ZONE = ((-576, -3008, 0), (576, -2496, 128))
WAR_ZONE = ((-512, 1664, NORTH_Z), (512, 2112, NORTH_Z + 128))
SITE_A = ((-2272, 640, 0), (-1760, 1152, 128))
SITE_B = ((1792, 448, DECK_Z), (2176, 1088, DECK_Z + 128))
SITE_A_CENTRE = (-2016, 896, 0)
SITE_B_CENTRE = (1984, 768, DECK_Z)

# The ship frozen into the boathouse.
HULL = ((1760, 384), (2208, 1152))
BOW_TIP_Y = 1344

# info_nav_hint rows (kind, team, x, y[, z]).
HINTS = [
    # Nexus A: plant, holds (anchor by the fish stair, exposed by the quay door), post-plant, retakes.
    (P.PLANT, P.BOTH, -2016, 896), (P.PLANT, P.BOTH, -2144, 1056), (P.PLANT, P.BOTH, -1856, 736),
    (P.COVER, P.WARDENS, -1600, 1280), (P.COVER, P.WARDENS, -2272, 1216), (P.COVER, P.WARDENS, -1536, 560),
    (P.COVER, P.COVENANT, -1792, 640), (P.COVER, P.COVENANT, -2240, 576),
    (P.RETAKE, P.WARDENS, -2080, 1552, NORTH_Z), (P.RETAKE, P.WARDENS, -1184, 1232),
    # Nexus B: plant on the deck, holds (catwalk anchor, east walkway), post-plant, retakes.
    (P.PLANT, P.BOTH, 1984, 768, DECK_Z), (P.PLANT, P.BOTH, 1920, 640, DECK_Z), (P.PLANT, P.BOTH, 2080, 960, DECK_Z),
    (P.COVER, P.WARDENS, 2368, 704, OFFICE_Z), (P.COVER, P.WARDENS, 2320, 1200), (P.COVER, P.WARDENS, 1600, 640),
    (P.COVER, P.WARDENS, 2048, 480, DECK_Z),
    (P.COVER, P.COVENANT, 2112, 560, DECK_Z), (P.COVER, P.COVENANT, 1856, 448, DECK_Z),
    (P.RETAKE, P.WARDENS, 1984, 1408, OFFICE_Z), (P.RETAKE, P.WARDENS, 2368, 1024, OFFICE_Z),
    # Chokes: the contested big door (inside the gate), quay door, water gate, cellar door.
    (P.CHOKE, P.BOTH, 0, -224), (P.CHOKE, P.BOTH, -2560, 864), (P.CHOKE, P.BOTH, 1984, -224, ICE_Z),
    (P.CHOKE, P.BOTH, 2544, 990, 0),
    # Sniper spots: the quay's north end, the office window, the boathouse catwalk.
    (P.SNIPER, P.BOTH, -2672, 960), (P.SNIPER, P.WARDENS, 256, 1104, OFFICE_Z),
]

ICE_BLUE = (140, 190, 255)
DAWN = (255, 214, 170)
DOME_PEAK = 235


def _outdoor_recipe() -> L.Recipe:
    """The overcast recipe with the aurora sky's light direction and colours
    (tools/content_gen/README.md, "Sky cubemap"): a cold bright dawn."""
    sky = SKY_LIGHTS[SKY]
    sun = dict(L.OVERCAST.sun or {})
    # The aurora's dome colour at the overcast's brightness (the sky's own value is a dim pre-dawn blue).
    peak = max(sky.ambient_colour)
    dome = tuple(round(c * DOME_PEAK / peak) for c in sky.ambient_colour)
    sun.update({"angle": sky.angle, "pitch": sky.pitch, "_color": sky.colour, "_ambient_color": dome})
    return dataclasses.replace(L.OVERCAST, name="aurora_dawn", sun=sun, minlight_color=(226, 234, 246))


OUTDOOR = _outdoor_recipe()
INDOOR = L.INDOOR
#: Rooms this low or lower get their fill lights closer together.
LOW_ROOM = 224
LOW_FILL = dataclasses.replace(INDOOR, fill_spacing=256)
SKY_FILL = dataclasses.replace(INDOOR, fill=L.Fixture(200, 0.5))
DAWN_FILL = (220, 230, 245)
COOL_ROOMS = ("boathouse", "slip", "water_gate", "ice_cellar", "cellar_bend", "cellar_stair", "cellar_head")
NO_FILL = ("office_win",)
#: Rooms whose sight screens shade the floor: closer fill.
DENSE_ROOMS = ("salt_store",)
DENSE_FILL = dataclasses.replace(INDOOR, fill_spacing=320)
#: Doorways get a dimmer light of their own (their rooms light them half).
DOOR_FILL = dataclasses.replace(INDOOR, fill=L.Fixture(170, 0.6))
#: The boathouse: the hull and the catwalks shade the walkways, so its fill is closer.
WALKWAY_LIGHT = L.Fixture(170, 0.6)
#: Lights under the catwalks over the boathouse walkways (the hull and the catwalks shade them).
WALKWAY_LIGHTS = [(1600, 160), (1600, 576), (1600, 1216), (2368, 160), (2368, 1216), (1760, 1280), (2208, 1280)]
ICE_FILL = (180, 208, 255)


def negative_space() -> NegativeSpace:
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture=SKY, filler="fm_stone")
    for name, mins, maxs, (floor, wall, ceil), sky in AIR:
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil, sky=sky)
    ns.check_connections(CONNECTIONS)
    return ns


def build() -> MapFile:
    m = MapFile(TITLE)
    m.world(negative_space().build())
    L.apply(m, OUTDOOR, sun_origin=(-2672, 0, 448))
    L.map_params(m, OUTDOOR, (0, -1200, 128), SKY)
    _game(m)
    _covenant_side(m)
    _quay(m)
    _ropewalk_and_lanes(m)
    _market(m)
    _warehouse(m)
    _wardens(m)
    _boathouse(m)
    _dock_and_cellar(m)
    _harbour_dressing(m)
    _fills(m)
    return m


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

def _solid(mins, maxs, texture=STONE) -> P.Prefab:
    """A world brush players stand on or behind (ledges, plinths, landings)."""
    return P.Prefab(world=[box(mins, maxs, texture)])


def _lipped(mins, maxs, lips, texture=STONE, band: int = 16) -> P.Prefab:
    """A skill ledge: a world block whose top ``band`` wears ``kit_skill`` on the
    faces ``lips`` (the edges a player jumps onto, P23)."""
    split = (mins[0], mins[1], maxs[2] - band)
    lip = {f: P.SKILL_TRIM for f in lips}
    lip.update(texture if isinstance(texture, dict) else {"all": texture})
    body = [box(mins, (maxs[0], maxs[1], maxs[2] - band), texture)]
    if P.COVER_CROUCH < maxs[2] - band - mins[2] < P.COVER_STAND:
        # The body would stand at a head-peek height (P32): build it as a 40 block and a slab on it.
        mid = mins[2] + P.COVER_CROUCH
        body = [box(mins, (maxs[0], maxs[1], mid), texture),
                box((mins[0], mins[1], mid), (maxs[0], maxs[1], split[2]), texture)]
    return P.Prefab(world=body + [box(split, maxs, lip)])


def _detail(mins, maxs, texture=WOOD) -> P.Prefab:
    return P.Prefab(detail=[box(mins, maxs, texture)])


def _crate(x, y, height=P.COVER_STAND, size=64, z=0) -> P.Prefab:
    return P.crate((x, y, z), size, height, CRATE)


def _lanterns(points, z, colour, drop=64) -> list[P.Prefab]:
    """Hanging lanterns; the cool ones have ice glass (the boathouse's and the cellar's identity)."""
    glass = "fm_ice" if colour == ICE_BLUE else "rune_glow1"
    return [P.hanging_lantern((x, y, z), drop, INDOOR, colour, glass=glass) for x, y in points]


def _catwalk_front(a, b) -> P.Prefab:
    """A crenellated timber front on a catwalk edge (40 wall, 96 merlons)."""
    return P.parapet((a[0], a[1], OFFICE_Z), (b[0], b[1], OFFICE_Z), thickness=16, texture="fm_timber", cap="fm_deck")


def _big_door() -> P.Prefab:
    """The warehouse's big door, the map's one timed gate (P19): solid timber leaves on the loading
    bay's side and an iron grate behind them, one ``func_portcullis`` that rises ``GATE_DELAY`` s after
    the freeze. Nobody sees through it until it opens, so first contact at mid waits for the gate."""
    x, y, hw = 0, -320, 144
    leaves = box((x - hw, y - 8, 0), (x + hw, y, 224), {"-y": "door_wood1", "all": "fm_timber"})
    grate = box((x - hw, y, 0), (x + hw, y + 8, 224), "{grate1")
    return P.Prefab(entities=[brush_entity("func_portcullis", [leaves, grate], open_delay=GATE_DELAY, speed=96,
                                           lip=8, sounds=2)])


# ---------------------------------------------------------------------------
# Game entities
# ---------------------------------------------------------------------------

def _game(m: MapFile) -> None:
    parts = [
        P.spawns("covenant", COVENANT_SPAWNS, 90),
        P.buy_zone(*COV_ZONE, "covenant"),
        P.spawns("wardens", WARDEN_SPAWNS, 270, floor_z=NORTH_Z),
        P.buy_zone(*WAR_ZONE, "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"),
        P.sandbox_start((0, -1200, 0), 90),
        P.hints(HINTS),
        P.floor_marker(SITE_A_CENTRE, "A", 128, border=TRIM),
        P.floor_marker(SITE_B_CENTRE, "B", 128, border=TRIM),
        _big_door(),
    ]
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# Covenant side: slipway shed, sea passage, loading bay, tally
# ---------------------------------------------------------------------------

def _covenant_side(m: MapFile) -> None:
    parts = [
        P.beams((-576, -3008, 0), (576, -2496, 320), "x", 256, texture="fm_timber"),
        P.banner((-576, -2592, 128), "+x", "covenant"), P.banner((576, -2592, 128), "-x", "covenant"),
        P.banner((-160, -2496, 128), "-y", "covenant"), P.banner((-416, -2496, 128), "-y", "covenant"),
        P.door_frame((-608, -2784, 0), "y", 192, 192, 64, TRIM), P.door_frame((608, -2784, 0), "y", 192, 192, 64, TRIM),
        P.door_frame((288, -2464, 0), "x", 192, 192, 64, TRIM),
        P.hanging_lantern((-448, -2592, 320), 64, INDOOR, L.CANDLE),
        P.hanging_lantern((-192, -2912, 320), 64, INDOOR, L.CANDLE),
        # Loading bay: roof posts, carts and crates as two-way cover, the bonded counter.
        P.beams((-640, -1696, 0), (640, -352, 384), "y", 320, texture="fm_timber"),
        P.door_frame((-352, -1728, 0), "x", 192, 192, 64, TRIM),
        P.door_frame((0, -320, 0), "x", 288, 224, 64, TRIM),
        P.door_frame((736, -944, 0), "y", 160, 160, 192, TRIM),
        P.crate_stack((-384, -1408, 0), "wide", CRATE), P.crate_stack((384, -1216, 0), "tall", CRATE),
        _crate(-256, -864), _crate(-192, -864, P.COVER_CROUCH),
        _crate(320, -704, P.COVER_CROUCH), _crate(384, -704),
        P.barrels((-512, -1024, 0), 3, sides=BARREL),
        P.low_wall((-128, -1152, 0), (128, -1152, 0), P.COVER_CROUCH, texture="fm_timber", cap="fm_deck"),
        P.wall_torch((-640, -1216, 176), "+x", INDOOR), P.wall_torch((640, -1408, 176), "-x", INDOOR),
    ]
    for x in (-320, 320):
        for y in (-1472, -1024, -576):
            parts.append(P.column_square((x, y), 32, 0, 384, "fm_timber", TRIM))
    # The boat on the slipway: a hull on two cradles along the shed's south wall (the shed's landmark).
    hull = P.Frame((0, -2912, 0), "+x")
    parts.append(P.Prefab(detail=[hull.prism_s([(-48, 16), (48, 16), (88, P.COVER_STAND), (-88, P.COVER_STAND)],
                                               -384, 384, {"top": "fm_deck", "all": "fm_timber"})]))
    for x in (-256, 256):
        parts.append(_detail((x - 16, -2976, 0), (x + 16, -2848, 16), "fm_timber"))
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# West: the quay, the crane, the net shed, the harbour ice
# ---------------------------------------------------------------------------

def _quay(m: MapFile) -> None:
    parts = [
        # The sea edge: a clip wall the height of the sky, bollards and a timber kerb.
        P.Prefab(world=[box((-2888, -2944, 0), (-2880, 1088, SKY_Z), "clip")]),
        _detail((-2880, -2944, 0), (-2864, 1088, 16), {"top": TRIM, "all": "fm_stone"}),
        # The crane: a 112 plinth (the boost tower's ledge) and its 56 bollard step.
        _lipped((-2848, 576, 0), (-2720, 704, CRANE_LEDGE), ("-y", "+x"), STONE),
        _lipped((-2720, 576, 0), (-2656, 640, P.LEDGE_CROUCH_JUMP), ("-y", "+x"), STONE),
        _detail((-2848, 672, CRANE_LEDGE), (-2816, 704, 448), "fm_timber"),
        _detail((-2848, 656, 432), (-2560, 688, 448), "fm_timber"),
        _detail((-2592, 664, 256), (-2588, 680, 432), "metal_plate1"),
        # The net shed: the quay's one cubby, open to the south (visible from the quay foot).
        _solid((-2880, -64, 0), (-2688, -48, 160), "fm_timber"),
        _solid((-2704, -192, 0), (-2688, -48, 160), "fm_timber"),
        _detail((-2880, -208, 160), (-2672, -32, 176), {"top": "fm_shingle", "all": "fm_timber"}),
        # The harbour hut splits the quay's long sightline (P9) into two passes.
        _solid((-2784, -1024, 0), (-2624, -832, 224), {"top": "fm_shingle", "all": "fm_timber"}),
        # A stack of bonded cargo overlapping the hut's line: no straight sightline down the whole quay.
        _solid((-2640, -1792, 0), (-2464, -1664, 160), {"top": "fm_canvas", "all": "fm_crate"}),
        # A timber stack at the quay foot, on the side the cargo leaves open: with the hut and the
        # cargo it breaks every line from the foot to the quay door (P9).
        _solid((-2880, -2432, 0), (-2656, -2304, 160), {"top": "fm_deck", "all": "fm_timber"}),
        # Cargo as cover breaks every 400-700 u (P31).
        _crate(-2560, -2240, P.COVER_CROUCH), P.crate_stack((-2752, -2048, 0), "tall", CRATE),
        P.barrels((-2560, -1536, 0), 3, sides=BARREL), _crate(-2752, -1344, P.COVER_CROUCH),
        P.crate_stack((-2560, -576, 0), "wide", CRATE), _crate(-2784, -384),
        _crate(-2560, 192, P.COVER_CROUCH), P.crate_stack((-2752, 320, 0), "tall", CRATE),
        P.barrels((-2592, 960, 0), 2, sides=BARREL),
        P.plaque((-2464, 1040, 64), "-x", "A"),
        P.door_frame((-2432, 864, 0), "y", 320, 256, 64, TRIM),
    ]
    # Frozen boats in the harbour ice (decor, out of reach behind the clip wall).
    for y in (-1600, -320, 832):
        parts.append(_detail((-3104, y, -128), (-2976, y + 320, -88), {"top": "fm_deck", "all": "fm_timber"}))
    for y in range(-2752, 1088, 384):
        parts.append(P.Prefab(detail=[prism((-2856, y), 12, 8, 0, 40, "fm_timber")]))
    P.merge(parts).place(m)


def _ropewalk_and_lanes(m: MapFile) -> None:
    parts = [
        P.beams((-2368, -1920, 0), (-2144, 384, 192), "x", 256, texture="fm_timber"),
        P.door_frame((-2416, -1760, 0), "y", 192, 192, 96, TRIM),
        P.door_frame((-2416, 288, 0), "y", 192, 192, 96, TRIM),
        P.plaque((-2368, 96, 64), "+x", "A"),
        # Rope racks: two full-height blocks that overlap across the ropewalk, so it is no sniper lane (P9).
        _solid((-2368, -1216, 0), (-2240, -1152, 192), {"all": "fm_timber"}),
        _solid((-2272, -448, 0), (-2144, -384, 192), {"all": "fm_timber"}),
        # Cooperage: barrel stacks against the walls, a work bench.
        P.barrels((-1568, -2944, 0), 3, sides=BARREL), P.barrels((-800, -2944, 0), 3, sides=BARREL),
        P.barrels((-1568, -2592, 0), 2, sides=BARREL), P.table((-1408, -2752, 0), "+x"),
        # The barrel rack: a full-height partition that breaks the south row's east-west sightline.
        _solid((-1024, -2912, 0), (-896, -2624, SCREEN_H), {"top": "fm_deck", "all": "fm_timber"}),
        P.barrels((-960, -2592, 0), 2, sides=BARREL),
        P.beams((-1664, -3008, 0), (-640, -2496, 288), "y", 256, texture="fm_timber"),
        # Net lane and the salt store / gutting shed (east, below): plain covered lanes.
        P.beams((-2464, -2880, 0), (-1728, -2624, 224), "y", 256, texture="fm_timber"),
        # Chandlery: shelves of rope and lamps along the walls (standing cover at the walls only).
        P.bookshelf((-1344, 256, 0), "+x", 192, 128, books="fm_crate", frame="fm_timber"),
        P.bookshelf((-1024, 640, 0), "-x", 192, 128, books="fm_crate", frame="fm_timber"),
        _crate(-1184, 960, P.COVER_CROUCH), _crate(-1216, 128),
        P.door_frame((-896, -80, 0), "y", 288, 192, 256, TRIM),
        # A rope rack at the chandlery's north end: the market -> lobby line is no sightline (P9).
        _solid((-1216, 1088, 0), (-1152, 1216, SCREEN_H), {"top": "fm_deck", "all": "fm_timber"}),
        P.plaque((-1344, 1040, 64), "+x", "A"),
    ]
    for y in range(-1792, 384, 384):
        parts.append(P.bench((-2176, y, 0), "-x", 160, texture="fm_deck", frame="fm_timber"))
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# Nexus A: the market hall
# ---------------------------------------------------------------------------

def _market(m: MapFile) -> None:
    parts = [
        P.beams((-2400, 448, 0), (-1408, 1408, 384), "x", 256, texture="fm_timber"),
        # Stalls as cover (counters 40, canopies over head height), one standing crate block.
        P.market_stall((-2112, 640, 0), "-y", 160, 64, counter="fm_deck", posts="fm_timber"),
        P.market_stall((-1696, 1152, 0), "+y", 160, 64, counter="fm_deck", posts="fm_timber"),
        P.market_stall((-2272, 1088, 0), "+x", 128, 64, counter="fm_deck", posts="fm_timber"),
        P.crate_stack((-1728, 704, 0), "tall", CRATE), _crate(-2048, 1024, P.COVER_CROUCH),
        _crate(-1760, 896), _crate(-1760, 960, P.COVER_CROUCH),
        # The fishmonger's counter across the splash nook (crouch cover, 192 deep nook behind it).
        P.low_wall((-2400, 1168, 0), (-2400, 1328, 0), P.COVER_CROUCH, thickness=24, texture="fm_timber",
                   cap="fm_deck"),
        P.barrels((-2560, 1184, 0), 2, sides=BARREL),
        # Warm oil lamps and two chandeliers.
        P.chandelier((-2048, 768, 384), 128, recipe=INDOOR, colour=L.WARM),
        P.chandelier((-1760, 1088, 384), 128, recipe=INDOOR, colour=L.WARM),
        P.door_frame((-1680, 1408, 0), "x", 288, 224, 0, TRIM),
        # The fish loft: the Wardens' balcony over the market (a second angle from the fish gallery's
        # landing), a crenellated front to fight from and to drop over (128, a safe fall).
        P.parapet((-2336, 1424, NORTH_Z), (-1824, 1424, NORTH_Z), texture="fm_timber", cap="fm_deck"),
        P.beams((-2336, 1408, NORTH_Z), (-1824, 1792, 320), "y", 256, texture="fm_timber"),

        # Cover on the Wardens' way in: a standing screen at the fish stair foot and a crate stack by
        # the chandlery door, out of sight of the post-plant spots.
        P.low_wall((-1824, 1312, 0), (-1664, 1312, 0), P.COVER_STAND, texture="fm_timber", cap="fm_deck"),
        P.crate_stack((-1568, 1200, 0), "tall", CRATE),
        P.plaque((-1536, 1456, 96), "-x", "A"),
    ]
    parts += _lanterns([(-2272, 576), (-1536, 576), (-2272, 1280), (-1536, 1280)], 384, L.CANDLE)
    for x in (-2112, -1664):
        parts.append(P.buttress((x, 448, 0), "+y", 64, 320, 48, "fm_stone"))
    P.merge(parts).place(m)
    L.site_light(m, SITE_A_CENTRE, "A", INDOOR)


# ---------------------------------------------------------------------------
# Mid: the customs warehouse, rafters, office
# ---------------------------------------------------------------------------

def _warehouse(m: MapFile) -> None:
    rafter = {"top": "fm_deck", "all": "fm_timber"}
    parts = [
        P.beams((-768, -288, 0), (768, 960, 448), "x", 320, texture="fm_timber"),
        # The weigh scale in the middle: standing cover and the room's landmark.
        _solid((-96, 288, 0), (96, 416, P.COVER_STAND), {"top": "metal_plate1", "all": "fm_timber"}),
        _detail((-8, 344, P.COVER_STAND), (8, 360, 320), "metal_plate1"),
        _detail((-192, 344, 304), (192, 360, 320), "metal_plate1"),
        # Crate rows (40 and 96 only), aisles between them, cover both ways (P30). The west row
        # stands between the big door and the chandlery door, so mid -> A walks round it.
        P.merge([_crate(-544, y) for y in range(-256, 129, 64)]),
        _crate(-256, -96, P.COVER_CROUCH), _crate(256, -96, P.COVER_CROUCH),
        P.crate_stack((512, 128, 0), "wide", CRATE),
        _crate(-512, 320), _crate(-512, 384, P.COVER_CROUCH), _crate(-512, 576),
        _crate(512, 384), _crate(512, 448, P.COVER_CROUCH), _crate(512, 640),
        _crate(-256, 704, P.COVER_CROUCH), _crate(256, 768, P.COVER_CROUCH),
        _crate(-320, 192, P.COVER_CROUCH), _crate(320, 576, P.COVER_CROUCH),
        # The crate climb to the rafters (skill route): 56 -> 96 -> 152 -> rafters 192.
        _lipped((-704, 576, 0), (-640, 640, P.LEDGE_CROUCH_JUMP), ("-y",), CRATE),
        _solid((-704, 640, 0), (-640, 704, P.COVER_STAND), CRATE),
        _solid((-704, 704, 0), (-640, 768, P.COVER_STAND), CRATE),
        _lipped((-704, 704, P.COVER_STAND), (-640, 768, 152), ("-y",), CRATE),
        # Rafters: a walk along the north wall and a spine over the rows, top at 192.
        _solid((-704, 768, 176), (576, 960, OFFICE_Z), rafter),
        _solid((-32, 448, 176), (32, 768, OFFICE_Z), rafter),
        P.railing((-640, 768, OFFICE_Z), (-32, 768, OFFICE_Z), texture="fm_timber"),
        P.railing((32, 768, OFFICE_Z), (576, 768, OFFICE_Z), texture="fm_timber"),
        # Doors, plaques, lamps.
        P.door_frame((0, 992, 0), "x", 288, 160, 64, TRIM),
        P.door_frame((896, 784, 0), "y", 288, 192, 256, TRIM),
        P.window((256, 960, 0), "-y", 128, 72, 224, 64, frame=TRIM),
        P.plaque((768, 560, 64), "-x", "B"), P.plaque((-768, 128, 64), "+x", "A"),
    ]
    parts += _lanterns([(-448, 0), (448, 0), (-448, 576), (448, 576)], 448, L.CANDLE, drop=96)
    parts += _lanterns([(-320, 864), (320, 864)], 176, L.CANDLE, drop=32)
    for x in (-384, 384):
        parts.append(P.column_square((x, 256), 32, 0, 448, "fm_timber", TRIM))
    # Office: a desk, the harbourmaster's ledger shelf, lantern.
    parts += [P.table((256, 1248, OFFICE_Z), "+x"), P.bookshelf((64, 1184, OFFICE_Z), "+x", 160, 128,
                                                                  books="fm_crate", frame="fm_timber"),
              P.hanging_lantern((160, 1120, 384), 48, INDOOR, L.CANDLE)]
    # Tackle store: coils and crates.
    parts += [_solid((1152, 896, 0), (1216, 1088, SCREEN_H), {"top": "fm_deck", "all": "fm_timber"}),
              P.crate_stack((1216, 448, 0), "tall", CRATE), _crate(1152, 768, P.COVER_CROUCH),
              P.barrels((1312, 960, 0), 2, sides=BARREL), P.door_frame((1472, 144, 0), "y", 288, 224, 128, TRIM),
              P.plaque((1408, 320, 64), "-x", "B")]
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# Wardens: the guild hall, lobby, galleries, sail loft
# ---------------------------------------------------------------------------

def _wardens(m: MapFile) -> None:
    parts = [
        P.beams((-512, 1408, NORTH_Z), (512, 2112, 416), "x", 256, texture="fm_timber"),
        P.banner((-512, 1600, NORTH_Z + 128), "+x", "wardens"), P.banner((512, 1920, NORTH_Z + 128), "-x", "wardens"),
        P.column((-192, 1728), 24, NORTH_Z, 416, "fm_timber", TRIM),
        P.column((192, 1728), 24, NORTH_Z, 416, "fm_timber", TRIM),
        P.banner((-128, 2112, NORTH_Z + 128), "-y", "wardens"), P.banner((128, 2112, NORTH_Z + 128), "-y", "wardens"),
        P.chandelier((0, 1856, 416), 112, recipe=INDOOR, colour=L.CANDLE),
        P.table((0, 1600, NORTH_Z), "+x", 160),
        # Lobby stair (up to the guild hall) and the office's back stair.
        P.stair_flight((-352, 1216, 0), "+y", 192, NORTH_Z, "fm_deck", walls="fm_timber"),
        P.stair_flight((256, 1504, NORTH_Z), "-y", 128, OFFICE_Z - NORTH_Z, "fm_deck"),
        # Fish stair: a landing at the gallery's level and a flight down to the market.
        _solid((-1824, 1600, 0), (-1536, 2048, NORTH_Z), {"top": "fm_deck", "all": "fm_stone"}),
        P.stair_flight((-1680, 1408, 0), "+y", 288, NORTH_Z, "fm_cobble"),
        # Sail gallery: steps up to the loft.
        P.stair_flight((1440, 1568, NORTH_Z), "+x", 192, OFFICE_Z - NORTH_Z, "fm_deck"),
        P.beams((1536, 1536, OFFICE_Z), (2432, 1856, 448), "y", 256, texture="fm_timber"),
        P.hanging_lantern((2176, 1696, 448), 64, INDOOR, L.CANDLE),
        P.crate_stack((1664, 1728, OFFICE_Z), "low", CRATE), P.crate_stack((2304, 1728, OFFICE_Z), "tall", CRATE),
        P.door_frame((1984, 1504, OFFICE_Z), "x", 288, 192, 64, TRIM),
        P.plaque((2176, 1536, OFFICE_Z + 64), "+y", "B"),
    ]
    parts += _lanterns([(-832, 1952), (832, 1568)], 352, L.CANDLE)
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# Nexus B: the boathouse and the ship
# ---------------------------------------------------------------------------

def _hull() -> P.Prefab:
    (x0, y0), (x1, y1) = HULL
    deck = {"top": "fm_deck", "-y": "fm_timber", "all": "fm_timber"}
    stern_lip = {"top": "fm_deck", "-y": P.SKILL_TRIM, "all": "fm_timber"}
    cx = (x0 + x1) / 2
    bow = P.Frame((cx, y1, 0), "+y").prism_z([(0, -(x1 - x0) / 2), (BOW_TIP_Y - y1, 0), (0, (x1 - x0) / 2)], 0,
                                             DECK_Z, deck)
    world = [box((x0, y0, 0), (x1, y1, DECK_Z - 16), deck), box((x0, y0, DECK_Z - 16), (x1, y1, DECK_Z), stern_lip),
             bow]
    return P.Prefab(world=world)


def _boathouse(m: MapFile) -> None:
    (x0, y0), (x1, y1) = HULL
    cat = {"top": "fm_deck", "all": "fm_timber"}
    parts = [
        _hull(),
        P.beams((1536, -64, 0), (2432, 1472, 448), "x", 320, texture="fm_timber"),
        # Catwalk loop at 192 along the west, north and east walls, stairs down at the south ends.
        _solid((1536, 1344, 176), (2432, 1472, OFFICE_Z), cat),
        _solid((1536, 1056, 176), (1664, 1344, OFFICE_Z), cat),
        _solid((2304, 640, 176), (2432, 1344, OFFICE_Z), cat),
        P.stair_flight((1600, 768, 0), "+y", 128, OFFICE_Z, "fm_deck", walls="fm_timber"),
        P.stair_flight((2368, 352, 0), "+y", 128, OFFICE_Z, "fm_deck", walls="fm_timber"),
        # The bow stair: from the north catwalk down onto the bow (the Wardens' way onto the deck).
        P.stair_flight((1984, HULL[1][1], DECK_Z), "+y", 128, OFFICE_Z - DECK_Z, "fm_deck", walls="fm_timber"),
        # Crenellated catwalk fronts: the Wardens' second angle on the deck, with cover to retake from.
        _catwalk_front((1664, 1056), (1664, 1344)), _catwalk_front((2304, 640), (2304, 1344)),
        _catwalk_front((1664, 1344), (1920, 1344)), _catwalk_front((2048, 1344), (2304, 1344)),
        # A standing crate stack on the north walkway: cover where the Wardens come down the west stair.
        P.crate_stack((1600, 1248, 0), "tall", CRATE),
        # Gangplanks: steps up to the deck from the west walkway (mid-ship) and the east walkway (bow).
        P.stair_flight((1664, 768, 0), "+x", 128, DECK_Z, "fm_deck"),
        P.stair_flight((2304, 960, 0), "-x", 128, DECK_Z, "fm_deck"),
        # Slip steps: from the ice up to the walkways.
        P.stair_flight((1856, 192, ICE_Z), "-x", 192, -ICE_Z, "fm_deck"),
        P.stair_flight((2112, 192, ICE_Z), "+x", 192, -ICE_Z, "fm_deck"),
        # Deck: rails with gaps at the gangplanks, the mast, cargo (2 standing, 2 crouch).
        P.railing((x0 + 4, y0 + 8, DECK_Z), (x0 + 4, 704, DECK_Z), texture="fm_timber"),
        P.railing((x0 + 4, 832, DECK_Z), (x0 + 4, y1, DECK_Z), texture="fm_timber"),
        P.railing((x1 - 4, y0 + 8, DECK_Z), (x1 - 4, 896, DECK_Z), texture="fm_timber"),
        P.railing((x1 - 4, 1024, DECK_Z), (x1 - 4, y1, DECK_Z), texture="fm_timber"),
        P.column((1984, 928), 20, DECK_Z + P.COVER_STAND, 448, "fm_timber", TRIM),
        _detail((1952, 896, DECK_Z), (2016, 960, DECK_Z + P.COVER_STAND), {"top": "fm_deck", "all": "fm_timber"}),
        P.crate_stack((1856, 544, DECK_Z), "tall", CRATE), _crate(2112, 640, P.COVER_CROUCH, z=DECK_Z),
        _crate(1888, 1024, P.COVER_CROUCH, z=DECK_Z), _crate(2112, 1056, P.COVER_STAND, z=DECK_Z),
        # Walkway cover and the doors' plaques.
        _crate(2368, 192, P.COVER_CROUCH),
        P.plaque((2432, 1088, 64), "-x", "B"), P.plaque((2240, -128, 32), "-y", "B"),
        P.door_frame((1984, -96, ICE_Z), "x", 384, 320, 64, TRIM),
    ]
    parts += _lanterns([(1648, 160), (2320, 160), (1648, 1216), (2320, 1216), (1984, 1408), (1648, 640), (2320, 800)],
                       448, ICE_BLUE, 96)
    P.merge(parts).place(m)
    L.site_light(m, SITE_B_CENTRE, "B", INDOOR)
    # The dock's two sides (the piers' and the cargo's shade); its middle sees the sky.
    L.light(m, (1600, -432, ICE_Z + 128), WALKWAY_LIGHT, DAWN_FILL)
    L.light(m, (2432, -368, ICE_Z + 128), WALKWAY_LIGHT, DAWN_FILL)
    L.light(m, (1696, -672, 160), WALKWAY_LIGHT, DAWN_FILL)
    for x, y in WALKWAY_LIGHTS:
        L.light(m, (x, y, 144), WALKWAY_LIGHT, ICE_FILL)


# ---------------------------------------------------------------------------
# East: the dock, the pier heads, the pier lane and the ice cellar
# ---------------------------------------------------------------------------

def _dock_and_cellar(m: MapFile) -> None:
    pier = {"top": "fm_deck", "all": "fm_timber"}
    parts = [
        # Pier heads (top 0) with a 220 strafe gap between them; steps down to the ice on their north side.
        _lipped((2112, -768, ICE_Z), (2560, -512, 0), ("-x",), pier),
        _lipped((1472, -768, ICE_Z), (PIER_GAP_WEST, -576, 0), ("+x",), pier),
        P.stair_flight((2336, -416, ICE_Z), "-y", 192, -ICE_Z, "fm_deck"),
        P.stair_flight((1696, -480, ICE_Z), "-y", 192, -ICE_Z, "fm_deck"),
        # Frozen boats and cargo on the ice (cover).
        _solid((1600, -384, ICE_Z), (1792, -256, ICE_Z + P.COVER_STAND), {"top": "fm_deck", "all": "fm_timber"}),
        _crate(2240, -320, P.COVER_CROUCH, z=ICE_Z), P.crate_stack((2432, -224, ICE_Z), "tall", CRATE),
        # Pier lane and gutting shed dressing.
        P.barrels((2752, -1600, 0), 2, sides=BARREL), _crate(2688, -1152, P.COVER_CROUCH),
        P.barrels((2048, -2944, 0), 3, sides=BARREL), P.table((2304, -2752, 0), "+x", 128),
        P.barrels((1024, -2944, 0), 3, sides=BARREL), _crate(1408, -2592, P.COVER_CROUCH),
        # The salt bins: a full-height partition that breaks the south row's east-west sightline.
        _solid((896, -2912, 0), (1024, -2624, SCREEN_H), {"top": "fm_cobble", "all": "fm_timber"}),
        P.beams((640, -3008, 0), (2880, -2496, 288), "y", 320, texture="fm_timber"),
        # Ice cellar: the stair down from the pier lane, the stair up into the boathouse.
        P.stair_flight((2752, -168, CELLAR_Z), "-y", 256, -CELLAR_Z, "fm_stone", run=20),
        P.stair_flight((2544, 640, CELLAR_Z), "+y", 160, -CELLAR_Z, "fm_stone", run=20),
        _solid((2464, 920, CELLAR_Z), (2624, 1056, 0), {"top": "fm_deck", "all": "fm_stone"}),
        P.door_frame((2448, 992, 0), "y", 128, 176, 32, TRIM),
    ]
    parts += _lanterns([(2736, 160), (2736, 512)], CELLAR_Z + 128, ICE_BLUE, 24)
    parts += _lanterns([(2688, -320), (2816, -320)], 224, ICE_BLUE, 64)
    parts += _lanterns([(704, -2560), (1344, -2912), (1408, -2560)], 288, L.CANDLE, 64)
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# Dressing: a working harbour in winter
# ---------------------------------------------------------------------------

#: The small lamps on posts that mark the long lanes (every 384 or so).
POST_LAMP = L.Fixture(120, 0.8)


def _wall(a, b, facing) -> tuple[P.Frame, float, float]:
    """A frame on a wall face (s into the room, t along the wall) and the t range of the segment a..b."""
    f = P.Frame(a, facing)
    tb = (b[0] - a[0]) * f.p[0] + (b[1] - a[1]) * f.p[1]
    return f, min(0.0, tb), max(0.0, tb)


def _dress_wall(a, b, facing, top: float = 192, every: float = 320) -> P.Prefab:
    """Break a plain wall face: a stone plinth 32 high, timber posts every ``every`` and a rail at
    ``top`` (all within 12 of the wall, so no lane narrows)."""
    f, t0, t1 = _wall(a, b, facing)
    det = [f.box(0, 8, t0, t1, 0, 32, {"top": TRIM, "all": "fm_stone"}),
           f.box(0, 6, t0, t1, top - 12, top, "fm_timber")]
    t = t0 + every / 2
    while t < t1:
        det.append(f.box(0, 12, t - 8, t + 8, 0, top, "fm_timber"))
        t += every
    return P.Prefab(detail=det)


def _drift(a, b, facing) -> P.Prefab:
    """A snow drift against a wall: a wedge 48 deep and 32 high at the wall."""
    f, t0, t1 = _wall(a, b, facing)
    return P.Prefab(detail=[f.prism_t([(0, 0), (48, 0), (0, 32)], t0, t1, "fm_snow")])


def _icicles(a, b, facing, eave: float) -> P.Prefab:
    """An eave board along a wall at ``eave`` with icicles hanging under it."""
    f, t0, t1 = _wall(a, b, facing)
    det = [f.box(0, 24, t0, t1, eave, eave + 16, {"top": "fm_snow", "all": "fm_timber"})]
    lengths = (16, 40, 24, 32, 48, 20)
    for i, t in enumerate(range(int(t0) + 24, int(t1) - 8, 40)):
        det.append(f.box(8, 14, t, t + 6, eave - lengths[i % len(lengths)], eave, "fm_ice"))
    return P.Prefab(detail=det)


def _lamp_post(x, y, z=0, colour=L.CANDLE) -> P.Prefab:
    """A lamp on a timber post (a lane's landmark), its light just above the post."""
    det = [box((x - 6, y - 6, z), (x + 6, y + 6, z + 152), "fm_timber"),
           box((x - 8, y - 8, z + 120), (x + 8, y + 8, z + 136), "rune_glow1"),
           box((x - 10, y - 10, z + 136), (x + 10, y + 10, z + 140), "metal_plate1")]
    out = P.Prefab(detail=det)
    if colour == DAWN_FILL:
        # Outdoors the dome lights the floor: the lamp only glows (a lit one made the dock's floor patchy).
        out.entities.append(point_entity("env_glow", (x, y, z + 128), model="sprites/glow_soft",
                                         rendercolor=L.CANDLE, scale=0.4, renderamt=170))
    else:
        out.entities.append(_point_light((x, y, z + 168), POST_LAMP, colour))  # above the post, not in it
    return out


def _point_light(pos, fixture: L.Fixture, colour):
    return point_entity("light", pos, light=fixture.value, _color=tuple(colour), wait=fixture.wait)


def _bale(x, y, z=0, high: bool = False, along: str = "x") -> P.Prefab:
    """A canvas-wrapped bale 40 high (crouch cover); ``high`` stacks a second to 96 (standing cover)."""
    hx, hy = (32, 24) if along == "x" else (24, 32)
    det = [box((x - hx, y - hy, z), (x + hx, y + hy, z + P.COVER_CROUCH), {"top": "fm_canvas", "all": "fm_canvas"})]
    if high:
        det.append(box((x - hx + 4, y - hy + 4, z + P.COVER_CROUCH), (x + hx - 4, y + hy - 4, z + P.COVER_STAND),
                       "fm_canvas"))
    return P.Prefab(detail=det)


def _sledge(x, y, z=0, along: str = "x") -> P.Prefab:
    """A hand sledge: two runners and a bed, 24 high."""
    f = P.Frame((x, y, z), "+x" if along == "x" else "+y")
    return P.Prefab(detail=[f.box(-48, 48, -24, -18, 0, 8, "metal_plate1"),
                            f.box(-48, 48, 18, 24, 0, 8, "metal_plate1"),
                            f.box(-44, 44, -24, 24, 8, 24, {"top": "fm_deck", "all": "fm_timber"})])


def _cart(x, y, z=0, along: str = "x") -> P.Prefab:
    """A hand cart: a bed 40 high (crouch cover) on two wheels, its shafts on the ground."""
    f = P.Frame((x, y, z), "+x" if along == "x" else "+y")
    return P.Prefab(detail=[f.box(-56, 56, -32, 32, 24, P.COVER_CROUCH, {"top": "fm_deck", "all": "fm_timber"}),
                            f.box(-16, 16, -40, -32, 0, 32, "fm_timber"), f.box(-16, 16, 32, 40, 0, 32, "fm_timber"),
                            f.box(56, 104, -28, -24, 0, 6, "fm_timber"), f.box(56, 104, 24, 28, 0, 6, "fm_timber")])


def _coil(x, y, z=0) -> P.Prefab:
    """A coil of rope on the floor, 12 high."""
    return P.Prefab(detail=[prism((x, y), 20, 8, z, z + 12, "fm_canvas")])


def _net(wall, facing, width: float = 128) -> P.Prefab:
    """A net hung on a wall from 96 to 192 (above head height at its foot)."""
    return P.decal((wall[0], wall[1], wall[2] + 96), facing, "{grate1", width, 96, 2, back="fm_timber")


def _fish_rack(a, b, facing) -> P.Prefab:
    """A drying rack against a wall: two posts, three rails and fish hanging from them."""
    f, t0, t1 = _wall(a, b, facing)
    det = [f.box(4, 12, t0, t0 + 8, 0, 112, "fm_timber"), f.box(4, 12, t1 - 8, t1, 0, 112, "fm_timber")]
    for zr in (64, 88, 112):
        det.append(f.box(6, 10, t0, t1, zr - 4, zr, "fm_timber"))
        for t in range(int(t0) + 20, int(t1) - 12, 24):
            det.append(f.box(6, 10, t, t + 6, zr - 22, zr - 4, "fm_barrel"))
    return P.Prefab(detail=det)


def _barrel_pile(x, y, z=0) -> P.Prefab:
    """Three barrels and one on top (80)."""
    return P.barrels((x, y, z), 3, sides=BARREL) + P.barrel((x + 17, y + 12, z + P.COVER_CROUCH), sides=BARREL)


def _harbour_dressing(m: MapFile) -> None:
    """The second dressing pass (wall rhythm, winter props and lamp posts) on the loading bay, the
    warehouse, the tally passage, the pier lane and the dock."""
    parts = [
        # Loading bay.
        _dress_wall((-640, -1696), (-640, -352), "+x", 224), _dress_wall((640, -1696), (640, -1024), "-x", 224),
        _dress_wall((640, -864), (640, -352), "-x", 224), _dress_wall((-256, -1696), (640, -1696), "+y", 224),
        _dress_wall((-640, -352), (-144, -352), "-y", 224), _dress_wall((144, -352), (640, -352), "-y", 224),
        _bale(-544, -1568, high=True), _bale(-480, -1568), _cart(448, -1600), _sledge(-600, -704, along="y"),
        _barrel_pile(512, -480), _coil(-480, -1216), _coil(480, -896),
        _net((640, -1344, 0), "-x"), _net((-640, -864, 0), "+x"),
        _lamp_post(-616, -1536), _lamp_post(-616, -768), _lamp_post(616, -1536), _lamp_post(616, -640),
        # Warehouse.
        _dress_wall((-768, 64), (-768, 960), "+x", 160), _dress_wall((768, -96), (768, 640), "-x", 160),
        _dress_wall((-768, -288), (-144, -288), "+y", 160), _dress_wall((144, -288), (768, -288), "+y", 160),
        _dress_wall((-768, 960), (-144, 960), "-y", 160), _dress_wall((144, 960), (768, 960), "-y", 160),
        _bale(-480, 864, high=True), _bale(-400, 864), _barrel_pile(480, -224), _sledge(-256, 480),
        _coil(200, -200), _coil(608, 864), _net((-768, 640, 0), "+x"), _net((768, 300, 0), "-x"),
        # Tally passage.
        _dress_wall((832, -864), (832, -224), "+x", 160), _dress_wall((1024, -1088), (1024, -96), "-x", 160),
        _bale(1000, -640, high=True, along="y"), P.barrels((856, -400, 0), 2, sides=BARREL), _coil(980, -960),
        _net((1024, -320, 0), "-x"), _lamp_post(842, -560),
        # Pier lane.
        _dress_wall((2624, -2496), (2624, -768), "+x"), _dress_wall((2880, -2496), (2880, -448), "-x"),
        _bale(2848, -2112, high=True, along="y"), _cart(2700, -1344, along="y"), _sledge(2650, -1920, along="y"),
        _fish_rack((2880, -1856), (2880, -1664), "-x"), _coil(2830, -1000), _coil(2660, -560),
        _lamp_post(2868, -2304), _lamp_post(2868, -1920), _lamp_post(2868, -1536), _lamp_post(2868, -1152),
        _lamp_post(2868, -768),
        # Drifts along the quay's sunlit east wall; on the dock icicles under the eaves and lamps on the piers.
        _drift((-2464, -2600), (-2464, -1920), "-x"), _drift((-2464, -1600), (-2464, 128), "-x"),
        _drift((-2464, 448), (-2464, 640), "-x"),
        _icicles((1472, -128), (1792, -128), "-y", 288), _icicles((2176, -128), (2560, -128), "-y", 288),
        _icicles((1472, -768), (2560, -768), "+y", 320),
        _lamp_post(2540, -740, 0, DAWN_FILL), _lamp_post(1490, -740, 0, DAWN_FILL),
        _lamp_post(1496, -152, ICE_Z, DAWN_FILL), _lamp_post(2536, -152, ICE_Z, DAWN_FILL),
        _cart(2200, -720, 0), _fish_rack((1500, -768, 0), (1700, -768, 0), "+y"),
        _sledge(1550, -460, ICE_Z),
    ]
    P.merge(parts).place(m)


def _is_door(mins, maxs) -> bool:
    """A doorway box: at most 128 deep and 320 wide (longer passages are lit as rooms)."""
    return min(maxs[0] - mins[0], maxs[1] - mins[1]) <= 128 and max(maxs[0] - mins[0], maxs[1] - mins[1]) <= 320


def _fills(m: MapFile) -> None:
    """Fill light in every box: the kit's neutral fill in roofed rooms (closer
    in rooms 256 or lower, so corridors and doorways are not dim), a cold dawn
    fill along the sky lanes (their high walls keep most of the dome off the
    floor), ice blue in the boathouse and the cellar, warm in the market."""
    for name, mins, maxs, _, sky in AIR:
        if name in NO_FILL:
            continue
        if sky:
            L.fill_lights(m, mins, maxs, SKY_FILL, DAWN_FILL)
            continue
        low = maxs[2] - mins[2] <= LOW_ROOM
        recipe = DOOR_FILL if _is_door(mins, maxs) else DENSE_FILL if name in DENSE_ROOMS else \
            LOW_FILL if low else INDOOR
        colour = ICE_FILL if name in COOL_ROOMS else DAWN if name == "market" else L.NEUTRAL
        L.fill_lights(m, mins, maxs, recipe, colour)
