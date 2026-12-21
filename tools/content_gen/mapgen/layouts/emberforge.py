"""emberforge: a dwarven forge under a mountain (pre-alpha map, indoors).

docs/design/maps-prealpha.md §5 (the brief), PREALPHA_PLAN §4.2 (size,
timings, spawn sight), map-design-principles.md (P1-P46, the motifs). Sky:
``sky_ember``, seen up the crater shaft over the foundry; lighting: the
indoor recipe (fill lights in every room, fixtures carry the colour) plus
the ``sky_ember`` light_environment, so the shaft's light agrees with the sky.

Plan (+X east, +Y north; playable navmesh 5,896 x 5,512 u)::

   y  x -2752    -2240      -1504  -1088 -704   0   704 1088    1504     2176  2432      3072
 2656                                       [forgemaster's hall]
 2432  +--------- bellows gallery ---------+= WARDEN SPAWN, the  =+----------- pump room -------+
       | (A rotation; iron floor)           |  hearth in the middle |  (B rotation; timber floor)|
 2048  +--[a_north_door]------------+--fm_w_n-+---------------------+-fm_e_n--+----[b_north_door]
 1920 nook | great anvil hall      |   jog      |                  |   jog    |  quench pools   |
       |   | NEXUS A (open, warm): | fm_w_s     |                  |  fm_e_s  |  NEXUS B (tight,|
       |   | plinth + great anvil, |==anvil run=+  +--------------+ +=quench run=| cool): pillar|
       |   | bellows platforms W/E |            |  | FOUNDRY: MID | |          |  ring, wading |
 768   +ledge mouth+stair----------+            |  | big forge N, | |          |  pools, alcove|
       | last chamber (+192)   |                |  | crater shaft,| |  +--[b_south_door]-------+
 224   | shoring W  |  climb E |                |  | gantries W/E | |  | causeway head         |
       | climb W    |          |                |  | ~lava channel~ | |  +pump top+   causeway |~|
       | fork  drift 2         |                |  | =bridges=gap=| |  pump 2  |   (2,500, |l|
 -736  +---drift bend----------+                |  | apron (south | |  |  bend  |    tool   |a|
       drift 1 (underpass)                      |  | bridge heads)| |  pump 1  |    alcove)|v|
       |                                        +--cut W----cut E--+   |       |           |a|
 -1472 |                                        [ crusher hall     ]   |    causeway foot    |
 -2112 +-minehead-+                             ore cut      slag run  |                     |
       | mine cart|=====west adit=====[ore yard]=[ORE GATE]=[slag yard]====east adit========+
 -2912 +----------+                              COVENANT SPAWN

Callouts: ore gate (Covenant spawn, the winch in the middle), ore yard, slag
yard, west adit, minehead, drift, fork, shoring, climb, last chamber, ledge
(A main mouth), anvil (Nexus A), bellows (A's platforms), nook (A splash
nook), anvil run (mid to A), crusher (Covenant mid staging), cut west / east,
apron, west / east bridge, gap (the signature jump), casting floor, gantry
west / east, hooks, forge (mid landmark), crater, forgemaster's hall (Warden
spawn), hearth, bellows gallery, forgemaster's stair west / east, pump room,
quench (Nexus B), pools, alcove (B splash nook), quench run (mid to B),
causeway head, causeway, tool alcove (the lane's cubby), pump tunnel,
causeway foot, east adit.

Lanes. A main: ore yard, west adit, minehead, the drift (an underpass, 160
wide and high, one bend), the climb to the last chamber at +192 and the
ledge: a drop-down one-way of 192 into the anvil hall (448 wide), with a
stair beside it for the way back (the navmesh and the bots walk the stair).
Mid: ore cut / slag run, the crusher hall (a standing crusher base makes
the Covenant walk round it), the two cuts, the apron and the bridges; the
anvil run and the quench run leave the casting floor at its north corners,
where the Wardens' forgemaster's stairs come down. B main: east adit,
causeway foot, the slag causeway (a long hall, 384 wide and 2,500 long, the
lava trench along its east side behind a 40 wall, the tool alcove 128 x 192
on its west side 650 from the head, cover breaks every 500-700), its head
and the south door of the quench pools; the pump tunnel (160 wide, two
bends) is its covered counter-route and comes out at the causeway's north
end, beside the sniper spot.

Motifs (map-design-principles §4): underpass (the drift), drop-down one-way
(the ledge), long hall with a side cubby (the causeway and its tool alcove),
catwalk loop (the crane gantries at +192, each with a stair at both ends),
ring room (Nexus A: a ring round the anvil plinth with three ways in),
fog yard (the apron: 2,176 x 448 between two doors and two bridges).

Skill routes (all wear ``kit_skill``, P23):

1. **Signature: the gap.** A 220 u strafe-jump over the lava channel between
   the bridges (x -64..64, y 192..412), from the apron's middle onto the
   casting floor; saves about 1.5 s over walking to a bridge and back (two
   400 u legs). A miss drops the player into 16 u of lava (40 hp/s); the
   channel wall is a 56 u crouch-jump out, so it costs health, not a life.
   Railings close both channel edges everywhere else.
2. **Crane hooks.** An ingot crate (40), hooks with tops at 96 and 152
   (56 u crouch-jumps) and a 40 jump onto the west gantry (+192) at its
   north end: about 1.5 s faster than walking round to a stair, and an
   off-angle over the west bridge.
3. **Bellows fireball step.** The west bellows platform in the anvil hall
   is 128 high (its whole east face is the lip): a fireball jump from the
   site; the walk is its stair at the north end (2-3 s longer from the
   south side). It reaches the site's anchor.
4. **Mine cart boost.** A 56 mine cart beside the 112 east bellows platform
   (both lips trimmed); the walk is the platform's stair (about 2 s).

Breakable: timber shoring (``func_breakable``) closes the fork's mouth into
the last chamber, a second mouth beside the climb (P29).

Sites. Nexus A, the great anvil (open, warm): 480 x 480 north of the
plinth; anchor: the west bellows platform (sees the ledge, the plant and
the east door); exposed hold: inside the north door and the east platform;
post-plant: behind the plinth's south face and by the east door; splash
nook: the anvil nook (128 deep) in the north-west corner. Nexus B, the
quench pools (tight, cool): a ring of four pillars with two shallow pools
(16 u of ``*water1``: loud, storm spells electrify it); anchor: the
south-east corner over the south door; exposed holds: the north door and
the south-west corner; post-plant: east of the pillars by the east pool and
the west wall; splash nook: the quench alcove (128 deep) on the east wall.
A plaque marks every site entrance.

Landmarks (P37): the great anvil and the bellows (A); the quench pools and
the blue crystal lamps (B); the big brick forge with its ember band and the
crater shaft of ember sky (mid); the lava trench (causeway); the mine carts
(minehead); the hearth (Warden spawn); the winch (Covenant spawn); team
banners in both spawns.

Light plan: the indoor recipe's neutral fill in every roofed room; warm
fixtures (forges, braziers, torches, lava with pulsing ember lights along
the channel and the trench) put the saturated orange on floors, channels
and above head height; walls stay mid-tone basalt (brick only on the forge
and the hearth). Nexus A warm (braziers, torches, the site light), Nexus B
cool (crystal lamps, two cool chandeliers, the site light). The crater
shaft takes the ``sky_ember`` sun and a fill light (a narrow shaft gets
little dome light).

Spawns: no line of sight between the buy zones or from a spawn into the
other side's early reach: each spawn's doors face west and east into yards
or galleries that turn 90 degrees before the map, and a solid block in the
middle of each spawn hall (the winch, the hearth) cuts the eye line from
one door to the other.

Area looks (second pass): a plinth course, a band at 128 and pilasters every
384 on every room wall; the mine has timber frames every 192-256 with cart
rails and hanging lanterns; the anvil hall the great anvil on its plinth, a
floor bellows and wall racks; the foundry iron girders, crucibles and hooks
on chains; the quench dressed stone, blade racks, barrels and steam vents;
the causeway wall pipes, buttresses every 384, the slag ladle and the valve
wheel; the Covenant yards ore heaps and winches. Each site's north door is
288 wide (P25).

Measured (tools/ci/map_report.py, the game's map_rules, 240 u/s navmesh
paths; 2026-12-21): Covenant to A / B 27.0 / 27.2 s, Wardens to A / B
10.9 / 11.2 s, rotation 18.4 s, mid lead 3.4 s (2.9 s when both
bunny-hop), longest sightline 2,852 u (no lane over 3,000), envelope
5,952 x 5,568 u, spawn sight clean, mean luxel 88.8, no dark floor.
Twelve normal bot matches: the Covenant won 58.8% of 267 rounds (A 62%,
B 55%).
"""

from __future__ import annotations

from mapgen import MapFile, NegativeSpace
from mapgen import lighting as L
from mapgen import prefabs as P
from mapgen.brushes import box
from mapgen.mapfile import point_entity

NAME = "emberforge"
TITLE = "Emberforge"
SKY = "sky_ember"
RECIPE = L.INDOOR

ENV_MINS = (-3200, -2976, -128)
ENV_MAXS = (3136, 2720, 832)
SKY_Z = 768                     # the one sky height (the crater shaft)

# The sky_ember light (tools/content_gen/README.md "Sky cubemap", SKY_LIGHTS):
# down the smoke shafts from the glow side.
EMBER_SUN = {"angle": 60, "pitch": -70, "_light": 150, "_color": (255, 150, 90), "_ambient": 90,
             "_ambient_color": (170, 70, 50)}

# Textures --------------------------------------------------------------------
BASALT, ROCK, BRICK = "ef_basalt", "ef_rock", "ef_brick"
FLAG, IRON, TIMBER = "ef_flag", "ef_iron", "ef_timber"
BRONZE, EMBER = "ef_bronze", "ef_ember"
WATER = "*water1"
SKILL = P.SKILL_TRIM

# Themes (floor, wall, ceiling). One floor material per lane end (P38): the
# mine and its last chamber are timber, the mid runs flagstone, A's rotation
# (bellows gallery) iron; B's main (causeway head, pump tunnel) iron, B's
# rotation (pump room) timber.
SPAWN = (FLAG, BASALT, TIMBER)
YARD = (FLAG, BASALT, ROCK)
MINE = (TIMBER, ROCK, ROCK)
CUT = (FLAG, BASALT, ROCK)
FOUNDRY = (FLAG, BASALT, ROCK)
LINK = (FLAG, BASALT, TIMBER)
ANVIL = (FLAG, BASALT, TIMBER)
GALLERY = (IRON, BASALT, TIMBER)
PUMPROOM = (TIMBER, BASALT, TIMBER)
QUENCH = ("stone_floor1", "stone_block1", ROCK)
CAUSE = (FLAG, BASALT, ROCK)
HEAD = (IRON, BASALT, ROCK)
PIPE = (IRON, ROCK, ROCK)
PIT = (BASALT, BASALT, BASALT)
SHAFT = (ROCK, ROCK, SKY)

# Heights ----------------------------------------------------------------------
CHAMBER_Z = 192                 # the last chamber: its ledge is 192 above the anvil floor
GANTRY_Z = 192                  # crane gantries (catwalk loop)
LAVA_FLOOR = -56                # channel and trench floor: a 56 crouch-jump out
LAVA_TOP = -40                  # 16 u of lava
POOL_FLOOR = -16                # quench pools: 16 u of wading water
WEST_PLATFORM_Z = 128           # bellows platform W: fireball step
EAST_PLATFORM_Z = 112           # bellows platform E: mine cart (56) + 56

# Air boxes: name, mins, maxs, theme, sky. The first box listed owns an overlap.
AIR = [
    # Covenant side: the ore gate and its two yards ---------------------------
    ("cs_hall", (-448, -2912, 0), (448, -2496, 256), SPAWN, False),
    ("cs_door_w", (-512, -2864, 0), (-448, -2672, 192), SPAWN, False),
    ("cs_door_e", (448, -2864, 0), (512, -2672, 192), SPAWN, False),
    ("ore_yard", (-1216, -2912, 0), (-512, -2400, 288), YARD, False),
    ("slag_yard", (512, -2912, 0), (1216, -2400, 288), YARD, False),
    # A main: west adit, minehead, the drift (underpass), the climbs, the last chamber
    ("west_adit", (-2304, -2592, 0), (-1216, -2432, 192), MINE, False),
    ("minehead", (-2752, -2912, 0), (-2304, -2112, 320), MINE, False),
    ("drift_1", (-2688, -2112, 0), (-2528, -896, 160), MINE, False),
    ("drift_bend", (-2688, -896, 0), (-2176, -736, 160), MINE, False),
    ("drift_2", (-2336, -736, 0), (-2176, -288, 160), MINE, False),
    ("climb_e", (-2336, -288, 0), (-2176, 224, 384), MINE, False),
    ("fork", (-2688, -736, 0), (-2528, -288, 160), MINE, False),
    ("climb_w", (-2688, -288, 0), (-2528, 224, 384), MINE, False),
    ("last_chamber", (-2752, 224, CHAMBER_Z), (-2048, 704, 384), MINE, False),
    ("ledge_mouth", (-2560, 704, CHAMBER_Z), (-2112, 768, 384), MINE, False),
    # Nexus A: the great anvil hall and the anvil run from mid -----------------
    ("anvil_nook", (-2880, 1792, 0), (-2752, 1920, 160), ANVIL, False),
    ("anvil_hall", (-2752, 768, 0), (-1504, 1920, 384), ANVIL, False),
    ("a_east_door", (-1504, 1472, 0), (-1440, 1664, 192), LINK, False),
    ("a_north_door", (-2432, 1920, 0), (-2144, 2048, 192), GALLERY, False),
    ("anvil_run", (-1440, 1472, 0), (-896, 1664, 224), LINK, False),
    # Warden side ------------------------------------------------------------------
    ("bellows_gallery", (-2560, 2048, 0), (-512, 2432, 288), GALLERY, False),
    ("ws_door_w", (-512, 2112, 0), (-448, 2304, 192), SPAWN, False),
    ("ws_hall", (-448, 2048, 0), (448, 2656, 288), SPAWN, False),
    ("ws_door_e", (448, 2112, 0), (512, 2304, 192), SPAWN, False),
    ("pump_room", (512, 2048, 0), (2432, 2432, 288), PUMPROOM, False),
    ("fm_w_n", (-1024, 1920, 0), (-832, 2048, 224), LINK, False),
    ("fm_w_jog", (-1024, 1728, 0), (-704, 1920, 224), LINK, False),
    ("fm_w_s", (-896, 1408, 0), (-704, 1728, 224), LINK, False),
    ("fm_e_n", (832, 1920, 0), (1024, 2048, 224), LINK, False),
    ("fm_e_jog", (704, 1728, 0), (1024, 1920, 224), LINK, False),
    ("fm_e_s", (704, 1408, 0), (896, 1728, 224), LINK, False),
    # Mid: the foundry hall, its lava channel and the crater shaft --------------
    ("crater", (-320, 640, 512), (320, 1152, SKY_Z), SHAFT, True),
    ("channel", (-1088, 192, LAVA_FLOOR), (1088, 412, 0), PIT, False),
    ("foundry", (-1088, -256, 0), (1088, 1408, 512), FOUNDRY, False),
    # Covenant mid route: ore cut, crusher hall, the cuts ---------------------
    ("ore_cut", (-1024, -2400, 0), (-832, -1472, 192), CUT, False),
    ("slag_run", (832, -2400, 0), (1024, -1472, 192), CUT, False),
    ("crusher", (-1024, -1472, 0), (1024, -896, 320), CUT, False),
    ("cut_w", (-672, -896, 0), (-480, -256, 224), CUT, False),
    ("cut_e", (480, -896, 0), (672, -256, 224), CUT, False),
    # Nexus B: the quench pools and the quench run from mid --------------------
    ("quench_run", (896, 1472, 0), (1440, 1664, 224), LINK, False),
    ("b_west_door", (1440, 1472, 0), (1504, 1664, 192), LINK, False),
    ("pool_w", (1568, 1088, POOL_FLOOR), (1760, 1344, 0), PIT, False),
    ("pool_e", (2176, 1280, POOL_FLOOR), (2368, 1536, 0), PIT, False),
    ("quench_alcove", (2432, 1504, 0), (2560, 1696, 160), QUENCH, False),
    ("quench", (1504, 896, 0), (2432, 1728, 256), QUENCH, False),
    ("b_north_door", (2112, 1728, 0), (2400, 2048, 192), PUMPROOM, False),
    ("b_south_door", (1632, 832, 0), (1920, 896, 192), HEAD, False),
    # B main: the slag causeway, its head and foot, the pump tunnel -------------
    ("causeway_head", (1600, 576, 0), (3072, 832, 256), HEAD, False),
    ("trench", (2944, -1856, LAVA_FLOOR), (3072, 512, 0), PIT, False),
    ("tool_alcove", (2432, -288, 0), (2560, -96, 160), CAUSE, False),
    ("causeway", (2560, -1920, 0), (3072, 576, 384), CAUSE, False),
    ("causeway_foot", (1984, -2912, 0), (2560, -1664, 320), YARD, False),
    ("east_adit", (1216, -2592, 0), (1984, -2432, 192), PIPE, False),
    ("pump_1", (2240, -1664, 0), (2400, -512, 160), PIPE, False),
    ("pump_bend", (1984, -512, 0), (2400, -352, 160), PIPE, False),
    ("pump_2", (1984, -352, 0), (2144, 512, 160), PIPE, False),
    ("pump_top", (2144, 352, 0), (2560, 512, 160), PIPE, False),
]

# Every opening between air boxes, as planned (stacked boxes included).
CONNECTIONS = [
    ("cs_hall", "cs_door_w"), ("cs_hall", "cs_door_e"), ("cs_door_w", "ore_yard"), ("cs_door_e", "slag_yard"),
    ("ore_yard", "west_adit"), ("west_adit", "minehead"), ("minehead", "drift_1"), ("drift_1", "drift_bend"),
    ("drift_bend", "drift_2"), ("drift_bend", "fork"), ("drift_2", "climb_e"), ("fork", "climb_w"),
    ("climb_e", "last_chamber"), ("climb_w", "last_chamber"), ("last_chamber", "ledge_mouth"),
    ("ledge_mouth", "anvil_hall"), ("anvil_nook", "anvil_hall"), ("anvil_hall", "a_east_door"),
    ("anvil_hall", "a_north_door"), ("a_east_door", "anvil_run"),
    ("anvil_run", "fm_w_s"), ("a_north_door", "bellows_gallery"), ("bellows_gallery", "ws_door_w"),
    ("ws_door_w", "ws_hall"), ("ws_hall", "ws_door_e"), ("ws_door_e", "pump_room"),
    ("bellows_gallery", "fm_w_n"), ("fm_w_n", "fm_w_jog"), ("fm_w_jog", "fm_w_s"), ("fm_w_s", "foundry"),
    ("pump_room", "fm_e_n"), ("fm_e_n", "fm_e_jog"), ("fm_e_jog", "fm_e_s"), ("fm_e_s", "foundry"),
    ("crater", "foundry"), ("channel", "foundry"), ("ore_yard", "ore_cut"), ("slag_yard", "slag_run"),
    ("ore_cut", "crusher"), ("slag_run", "crusher"), ("crusher", "cut_w"), ("crusher", "cut_e"),
    ("cut_w", "foundry"), ("cut_e", "foundry"), ("quench_run", "fm_e_s"), ("quench_run", "b_west_door"),
    ("b_west_door", "quench"), ("pool_w", "quench"), ("pool_e", "quench"),
    ("quench_alcove", "quench"), ("quench", "b_north_door"), ("b_north_door", "pump_room"),
    ("quench", "b_south_door"), ("b_south_door", "causeway_head"), ("causeway_head", "causeway"),
    ("pump_2", "pump_top"), ("pump_top", "causeway"), ("trench", "causeway"), ("tool_alcove", "causeway"),
    ("causeway", "causeway_foot"), ("causeway_foot", "east_adit"), ("east_adit", "slag_yard"),
    ("causeway_foot", "pump_1"), ("pump_1", "pump_bend"), ("pump_bend", "pump_2"),
]

# Gameplay volumes ------------------------------------------------------------
COV_ZONE = ((-448, -2912, 0), (448, -2496, 128))
WAR_ZONE = ((-448, 2048, 0), (448, 2656, 128))
COV_SPAWNS = [(-160, -2592), (-80, -2592), (0, -2592), (80, -2592), (160, -2592)]
WAR_SPAWNS = [(-160, 2592), (-80, 2592), (0, 2592), (80, 2592), (160, 2592)]
SITE_A = ((-2304, 1320, 0), (-1824, 1800, 128))
SITE_B = ((1792, 1216, 0), (2272, 1696, 128))
A_CENTRE = (-2064, 1560, 0)
B_CENTRE = (2032, 1456, 0)

# Bridges over the channel (x ranges) and the skill gap between them.
CHANNEL_Y = (192, 412)            # 220 wide: the strafe-jump gap (kit: 216-224)
BRIDGES = ((-544, -352), (352, 544))
DECK_Y = (832, 1024)            # gantry decks (stairs below each end)
HOOK_Y = (976, 1024)            # the crane hooks beside the west deck
GAP_X = (-64, 64)

# Bot hints: (kind, team, x, y[, z]).
HINTS = [
    # Nexus A: plant spots either side of the anvil plinth's north face.
    (P.PLANT, P.BOTH, -2240, 1560), (P.PLANT, P.BOTH, -1888, 1640),
    # A holds: the west bellows platform (anchor: sees the ledge, the plant
    # and the east door), inside the north door, the east bellows platform
    # (exposed: sees the ledge stair).
    (P.COVER, P.WARDENS, -2688, 1328, WEST_PLATFORM_Z), (P.COVER, P.WARDENS, -2336, 1824),
    (P.COVER, P.WARDENS, -1568, 896, EAST_PLATFORM_Z),
    # A post-plant: behind the plinth's south face and the east door's corner.
    (P.COVER, P.COVENANT, -2064, 1200), (P.COVER, P.COVENANT, -1664, 1344),
    # A retakes: from the bellows gallery (north door) and from the anvil run.
    (P.RETAKE, P.WARDENS, -2336, 2240), (P.RETAKE, P.WARDENS, -1216, 1568),
    # Nexus B: plant spots inside the pillar ring and by the west tank.
    (P.PLANT, P.BOTH, 1968, 1456), (P.PLANT, P.BOTH, 2208, 1600),
    # B holds: inside the north door, the south-west corner over the south
    # door (exposed), the south-east corner (anchor: the south door and the
    # pools).
    (P.COVER, P.WARDENS, 2272, 1648), (P.COVER, P.WARDENS, 1600, 1200), (P.COVER, P.WARDENS, 2368, 1040),
    (P.COVER, P.COVENANT, 2368, 1600), (P.COVER, P.COVENANT, 1616, 1584),
    (P.RETAKE, P.WARDENS, 2272, 2240), (P.RETAKE, P.WARDENS, 1216, 1568),
    # Chokes: the two south bridge heads (the rules take the one nearest the
    # middle between the spawns as the contested mid choke), the causeway's
    # north end, the last chamber.
    (P.CHOKE, P.BOTH, -448, 112), (P.CHOKE, P.BOTH, 448, 112),
    (P.CHOKE, P.BOTH, 2752, 448), (P.CHOKE, P.BOTH, -2400, 464, CHAMBER_Z),
    # Sniper spots: the causeway head down the lane; the west gantry over mid.
    (P.SNIPER, P.BOTH, 2752, 704), (P.SNIPER, P.BOTH, -1024, 912, GANTRY_Z),
]


def negative_space() -> NegativeSpace:
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture=SKY, filler=BASALT)
    for name, mins, maxs, (floor, wall, ceil), sky in AIR:
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil, sky=sky)
    ns.check_connections(CONNECTIONS)
    return ns


def build() -> MapFile:
    m = MapFile(TITLE)
    m.world(negative_space().build())
    L.apply(m, RECIPE)
    m.add(point_entity("light_environment", (0, 896, 704), **EMBER_SUN))
    L.map_params(m, RECIPE, (0, 0, 128), SKY)
    _game(m)
    _foundry(m)
    _gantries_and_crane(m)
    _anvil_hall(m)
    _mine(m)
    _quench(m)
    _causeway(m)
    _covenant_side(m)
    _warden_side(m)
    _dressing(m)
    _area_looks(m)
    _fills(m)
    return m


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

def _block(mins, maxs, top=FLAG, sides=BASALT) -> P.Prefab:
    """A world block (platform, landing, bridge deck, furnace) with its own top."""
    return P.Prefab(world=[box(mins, maxs, {"top": top, "all": sides})])


def _detail(mins, maxs, texture) -> P.Prefab:
    return P.Prefab(detail=[box(mins, maxs, texture)])


def _rails(segments, z=0, texture=BRONZE) -> P.Prefab:
    """Railings (40, with clip) along axis-aligned floor segments at height z."""
    return P.merge(P.railing((a[0], a[1], z), (b[0], b[1], z), texture=texture) for a, b in segments)


def _mould(x, y, sx=128, sy=64, glowing=False) -> P.Prefab:
    """A casting mould: crouch cover (40), bronze sides, its top a cooling ingot."""
    top = EMBER if glowing else IRON
    return _detail((x - sx / 2, y - sy / 2, 0), (x + sx / 2, y + sy / 2, P.COVER_CROUCH), {"top": top, "all": BRONZE})


def _cart(x, y, facing="+x") -> P.Prefab:
    """An ore cart, 40 tall (crouch cover), on two axle blocks."""
    f = P.Frame((x, y, 0), facing)
    return P.Prefab(detail=[f.box(-48, 48, -28, 28, 0, P.COVER_CROUCH, {"top": BASALT, "all": IRON}),
                            f.box(-40, -24, -32, 32, 0, 16, BRONZE), f.box(24, 40, -32, 32, 0, 16, BRONZE)])


def _torches(points, recipe=RECIPE) -> P.Prefab:
    """Wall torches: (x, y, z, facing) with z the sconce top."""
    return P.merge(P.wall_torch((x, y, z), facing, recipe, texture=TIMBER) for x, y, z, facing in points)


def _crystals(points) -> P.Prefab:
    """Blue crystal lamps (B's cool identity): (x, y, z, facing)."""
    return P.merge(P.arcane_lantern((x, y, z), facing, RECIPE, colour=L.COOL) for x, y, z, facing in points)


# ---------------------------------------------------------------------------
# Gameplay entities
# ---------------------------------------------------------------------------

def _game(m: MapFile) -> None:
    P.merge([
        P.spawns("covenant", COV_SPAWNS, 90), P.buy_zone(*COV_ZONE, "covenant"),
        P.spawns("wardens", WAR_SPAWNS, 270), P.buy_zone(*WAR_ZONE, "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"),
        P.floor_marker((-2064, 1648, 0), "A", border=BRONZE), P.floor_marker((1968, 1456, 0), "B", border=BRONZE),
        P.sandbox_start((0, 800, 0), 270),
        P.hints(HINTS),
    ]).place(m)


# ---------------------------------------------------------------------------
# Mid: the foundry hall
# ---------------------------------------------------------------------------

def _foundry(m: MapFile) -> None:
    y0, y1 = CHANNEL_Y
    parts = []
    # Lava in the channel between the bridges; bridge decks of iron.
    parts.append(P.lava_pool((-1088, y0, LAVA_FLOOR), (1088, y1, LAVA_TOP), recipe=RECIPE))
    for xa, xb in BRIDGES:
        # A thin iron deck on two bronze girders; the lava glows on its underside.
        parts.append(_block((xa, y0, -16), (xb, y1, 0), top=IRON, sides=BRONZE))
        parts.append(P.Prefab(detail=[box((xa, y0, -32), (xa + 16, y1, -16), BRONZE),
                                      box((xb - 16, y0, -32), (xb, y1, -16), BRONZE)]))
        parts.append(_rails([((xa + 4, y0), (xa + 4, y1)), ((xb - 4, y0), (xb - 4, y1))]))
        parts.append(P.Prefab(entities=[point_entity("light", ((xa + xb) / 2, (y0 + y1) / 2, -28), light=140,
                                                     _color=L.EMBER, wait=0.9, style=L.STYLE_PULSE)]))
    parts.append(P.Prefab(entities=[point_entity("ambient_sound", (x, 284, 0), noise="world/lava_loop", volume=0.4,
                                                 radius=512) for x in (-800, 800)]))
    # Railings along both channel edges, open only at the bridges and the gap.
    open_x = [-1088, BRIDGES[0][0], BRIDGES[0][1], GAP_X[0], GAP_X[1], BRIDGES[1][0], BRIDGES[1][1], 1088]
    segs = []
    for xa, xb in zip(open_x[0::2], open_x[1::2]):
        segs += [((xa, y0 - 4), (xb, y0 - 4)), ((xa, y1 + 4), (xb, y1 + 4))]
    parts.append(_rails(segs))
    # The gap's two lips in the skill trim (as P.skill_gap draws them; built
    # here so the 220 gap does not depend on the kit's range while it moves).
    lip = {"top": SKILL, "all": BASALT}
    parts.append(P.Prefab(detail=[box((GAP_X[0], y0 - 16, 0), (GAP_X[1], y0, 2), lip),
                                  box((GAP_X[0], y1, 0), (GAP_X[1], y1 + 16, 2), lip)]))
    # The big forge: a brick furnace against the north wall with an ember band
    # above head height, two hearths in front (40, crouch cover).
    parts += [
        _block((-256, 1216, 0), (256, 1408, 512), top=BRICK, sides=BRICK),
        _detail((-192, 1208, 160), (192, 1216, 224), EMBER),
        _detail((-272, 1200, 224), (272, 1216, 240), BRONZE),
        P.forge((-144, 1152, 0), "-y", RECIPE), P.forge((144, 1152, 0), "-y", RECIPE),
    ]
    # Cover on the apron (south bridge heads) and the casting floor (40 / 96).
    parts += [
        P.crate_stack((-864, -32, 0), "tall", texture=TIMBER), P.crate_stack((864, -32, 0), "tall", texture=TIMBER),
        _mould(-224, -96), _mould(224, -96),
        # Ingot racks (standing cover) on the apron: they also break the eye
        # lines from the forgemaster's stairs down the cuts.
        P.low_wall((-720, 48, 0), (-560, 48, 0), P.COVER_STAND, 16, texture=BRONZE, cap=IRON),
        P.low_wall((560, 48, 0), (720, 48, 0), P.COVER_STAND, 16, texture=BRONZE, cap=IRON),
        P.crate_stack((-960, -200, 0), "low", texture=TIMBER), P.crate_stack((944, -200, 0), "low", texture=TIMBER),
        P.anvil((-448, 640, 0), "+x", metal=IRON, block=TIMBER), P.anvil((448, 640, 0), "-x", metal=IRON,
                                                                        block=TIMBER),
        _mould(-512, 864, 160, 64, glowing=True), _mould(512, 864, 160, 64, glowing=True),
        _mould(0, 896, 256, 64),
        P.crate_stack((-704, 1232, 0), "tall", texture=TIMBER), P.crate_stack((704, 1232, 0), "tall", texture=TIMBER),
    ]
    # Light: braziers in the apron's corners, torches on the side walls (no
    # light behind the bridge heads, P35).
    parts += [P.brazier((-1024, 128, 0), RECIPE), P.brazier((1024, 128, 0), RECIPE),
              _torches([(-1088, -64, 176, "+x"), (1088, -64, 176, "-x"), (-1088, 1280, 352, "+x"),
                        (1088, 1280, 352, "-x")])]
    P.merge(parts).place(m)


def _gantries_and_crane(m: MapFile) -> None:
    """The crane gantries (catwalk loop): a deck at +192 along the west and
    east walls, a stair at each end; the crane beam over the casting floor
    with the hooks of the crane-hook skill route on the west side."""
    parts = []
    for sx, x_wall in ((-1, -1088), (1, 1088)):
        x_in = x_wall - sx * 128
        lo, hi = min(x_wall, x_in), max(x_wall, x_in)
        xc = (lo + hi) / 2
        parts.append(_detail((lo, DECK_Y[0], GANTRY_Z - 16), (hi, DECK_Y[1], GANTRY_Z), {"top": IRON, "all": BRONZE}))
        # Each stair's foot faces open floor (the navmesh needs a head-on approach).
        parts.append(P.stair_flight((xc, DECK_Y[0] - 288, 0), "+y", 128, GANTRY_Z, IRON))
        parts.append(P.stair_flight((xc, DECK_Y[1] + 288, 0), "-y", 128, GANTRY_Z, IRON))
        rail_end = HOOK_Y[0] if sx < 0 else DECK_Y[1]
        parts.append(_rails([((x_in, DECK_Y[0]), (x_in, rail_end))], GANTRY_Z))
    # Crane beam spanning the hall, a trolley and its hook block.
    parts += [_detail((-960, 1168, 416), (960, 1200, 448), BRONZE),
              _detail((-96, 1152, 384), (96, 1216, 416), IRON),
              _detail((-4, 1180, 256), (4, 1188, 384), IRON),
              _detail((-24, 1160, 224), (24, 1208, 256), IRON)]
    # Crane hooks: an ingot crate (40), hooks with tops at 96 and 152 (56 u
    # crouch-jumps), then a 40 jump onto the west deck. Lips face east.
    hook = {"+x": SKILL, "top": IRON, "all": IRON}
    y0, y1 = HOOK_Y
    ym = (y0 + y1) // 2
    parts += [_detail((-864, y0, 0), (-816, y1, 40), hook),
              _detail((-912, y0, 40), (-864, y1, 96), hook),
              _detail((-960, y0, 120), (-912, y1, 152), hook),
              _detail((-892, ym - 4, 96), (-884, ym + 4, 416), IRON),
              _detail((-940, ym - 4, 152), (-932, ym + 4, 416), IRON),
              _detail((-960, ym - 16, 416), (-840, ym + 16, 448), BRONZE)]
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# Nexus A: the great anvil hall
# ---------------------------------------------------------------------------

def _anvil_hall(m: MapFile) -> None:
    parts = [
        # The stair beside the ledge: a landing at +192 and 12 steps down east.
        _block((-2304, 768, 0), (-2112, 896, CHAMBER_Z), top=TIMBER, sides=BASALT),
        P.stair_flight((-1824, 832, 0), "-x", 128, CHAMBER_Z, TIMBER, walls=BASALT),
        _rails([((-2304, 892), (-2112, 892))], CHAMBER_Z),
        # West bellows platform (fireball step, 128) and its stair at the north end.
        P.fireball_step((-2624, 1328, 0), "-x", WEST_PLATFORM_Z, width=480, depth=128, body=BASALT),
        P.stair_flight((-2688, 1760, 0), "-y", 128, WEST_PLATFORM_Z, TIMBER, walls=BASALT),
        # East bellows platform (112) with the mine cart (56) and its stair.
        P.Prefab(world=[box((-1632, 768, 0), (-1504, 1024, EAST_PLATFORM_Z),
                            {"-x": SKILL, "top": TIMBER, "all": BASALT})]),
        P.stair_flight((-1568, 1192, 0), "-y", 128, EAST_PLATFORM_Z, TIMBER, walls=BASALT),
        P.crouch_ledge((-1728, 992, 0), "+x", width=64, depth=64, body=IRON),
        # The great anvil (the landmark): a stepped plinth, standing cover at
        # 96, carrying an anvil whose face is 216 above the floor.
        _great_anvil(),
        # Bellows on both platforms (timber and bronze, above the deck).
        _detail((-2752, 1120, 224), (-2720, 1248, 320), TIMBER),
        _detail((-2752, 1408, 224), (-2720, 1536, 320), TIMBER),
        _detail((-2720, 1168, 240), (-2696, 1200, 256), BRONZE),
        _detail((-2720, 1456, 240), (-2696, 1488, 256), BRONZE),
        _detail((-1536, 784, 208), (-1504, 880, 304), TIMBER),
        # Site cover (P13 and the second pass): the anvil (head-high), the floor
        # bellows and an ingot stack (96), two low crates and the brazier (40);
        # a first piece within 300 of each entrance, no 60-96 gaps.
        _floor_bellows(-2400, 1264),
        P.crate_stack((-2272, 1744, 0), "tall", texture=TIMBER),
        P.crate_stack((-1784, 1264, 0), "low", texture=TIMBER),
        P.crate_stack((-1728, 1536, 0), "low", texture=TIMBER),
        # Tool racks along the walls.
        _rack((-1504, 1800, 0), "-x", 192, IRON), _rack((-1760, 1920, 0), "-y", 256, IRON),
        _rack((-2752, 960, 0), "+x", 160, IRON), _rack((-2560, 768, 0), "+y", 128, IRON),
        # Warm light: two braziers, torches, the site light.
        P.brazier((-2464, 1040, 0), RECIPE), P.brazier((-1696, 1696, 0), RECIPE),
        _torches([(-2752, 960, 176, "+x"), (-1504, 1400, 176, "-x"), (-2560, 1920, 176, "-y"),
                  (-1728, 1920, 176, "-y"), (-1920, 768, 304, "+y")]),
        P.beams((-2752, 768, 0), (-1504, 1920, 384), "y", spacing=288, texture=TIMBER),
        # Plaques beside every entrance, facing the way attackers come.
        P.plaque((-2624, 704, CHAMBER_Z + 64), "-y", "A"),
        P.plaque((-1376, 1664, 64), "-y", "A"),
        P.plaque((-2080, 2048, 64), "+y", "A"),
    ]
    P.merge(parts).place(m)
    L.site_light(m, A_CENTRE, "A", RECIPE)


# ---------------------------------------------------------------------------
# A main: the mine
# ---------------------------------------------------------------------------

def _mine(m: MapFile) -> None:
    parts = []
    for xc in (-2256, -2608):
        parts.append(P.stair_flight((xc, -288, 0), "+y", 160, CHAMBER_Z, TIMBER, landing=224))
    parts.append(P.barricade((-2608, 216, CHAMBER_Z), "x", 160, 192, texture=TIMBER))
    parts += [
        _cart(-2528, -2752), _cart(-2384, -2336, "+y"),
        P.boulder((-2400, -2240, 0), 40, texture=ROCK, seed=5),
        P.crate_stack((-2688, -2304, 0), "tall", texture=TIMBER),
        P.crate_stack((-2176, 416, CHAMBER_Z), "low", texture=TIMBER),
        _detail((-2544, 560, CHAMBER_Z), (-2448, 616, CHAMBER_Z + 40), {"top": BASALT, "all": IRON}),
        P.beams((-2752, -2912, 0), (-2304, -2112, 320), "y", spacing=256, texture=TIMBER),
        P.beams((-2752, 224, CHAMBER_Z), (-2048, 704, 384), "y", spacing=192, texture=TIMBER),
        P.chandelier((-2528, -2512, 320), 96, recipe=RECIPE),
        _torches([(-2304, -2304, 224, "-x"), (-2752, -2688, 224, "+x"), (-2528, -1824, 128, "-x"),
                  (-2688, -1312, 128, "+x"), (-2528, -1056, 128, "-x"), (-2432, -896, 128, "+y"),
                  (-2176, -512, 128, "-x"), (-2688, -512, 128, "+x"), (-2336, 64, 304, "+x"),
                  (-2528, 64, 304, "-x"), (-2752, 448, CHAMBER_Z + 160, "+x"), (-1856, -2432, 160, "-y")]),
    ]
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# Nexus B: the quench pools
# ---------------------------------------------------------------------------

def _quench(m: MapFile) -> None:
    parts = [
        P.water_pool((1568, 1088, POOL_FLOOR), (1760, 1344, 0), WATER),
        P.water_pool((2176, 1280, POOL_FLOOR), (2368, 1536, 0), WATER),
    ]
    for x, y in ((1856, 1344), (2080, 1344), (1856, 1568), (2080, 1568)):
        parts.append(P.column_square((x, y), 64, 0, 256, BASALT, BRONZE))
    parts += [
        # Site cover: the pillar ring (head-high), two ingot stacks (96), a
        # quench tank, barrels and a crate (40); a first piece within 300 of
        # each entrance, no 60-96 gaps.
        _detail((2176, 896, 0), (2304, 960, 40), {"top": IRON, "all": BRONZE}),
        P.crate_stack((2272, 1216, 0), "tall", texture=TIMBER),
        P.crate_stack((1680, 1520, 0), "tall", texture=TIMBER),
        P.barrels((1840, 1040, 0), 3, sides=TIMBER, top=BRONZE),
        P.crate_stack((1968, 1672, 0), "low", texture=TIMBER),
        # Racks of quenched blades, steam vents by the pools.
        _rack((2432, 1120, 0), "-x", 128, BRONZE), _rack((2432, 1320, 0), "-x", 128, BRONZE),
        _rack((1504, 1200, 0), "+x", 128, BRONZE), _rack((1664, 1728, 0), "-y", 192, BRONZE),
        _vent(1792, 1216), _vent(2144, 1408),
        P.vault_ribs((1504, 896, 0), (2432, 1728, 256), "x", spacing=256, rise=48, texture="stone_block1"),
        # Blue crystal lamps and cool chandeliers (B's identity).
        _crystals([(1504, 1056, 192, "+x"), (2432, 1104, 192, "-x"), (2432, 1424, 192, "-x"),
                   (1792, 1728, 192, "-y"), (2048, 1728, 192, "-y"), (2176, 896, 192, "+y"),
                   (1504, 1360, 192, "+x"), (2400, 1888, 160, "-x"), (2560, 1600, 144, "-x"),
                   (1408, 1664, 176, "-y")]),
        P.chandelier((1744, 1232, 256), 64, recipe=RECIPE, colour=L.COOL),
        P.chandelier((2208, 1104, 256), 64, recipe=RECIPE, colour=L.COOL),
        P.plaque((1968, 832, 64), "-y", "B"),
        P.plaque((1376, 1664, 64), "-y", "B"),
        P.plaque((2048, 2048, 64), "+y", "B"),
    ]
    P.merge(parts).place(m)
    L.site_light(m, B_CENTRE, "B", RECIPE)


# ---------------------------------------------------------------------------
# B main: the slag causeway
# ---------------------------------------------------------------------------

def _causeway(m: MapFile) -> None:
    parts = [
        P.lava_pool((2944, -1856, LAVA_FLOOR), (3072, 512, LAVA_TOP), recipe=RECIPE),
        P.low_wall((2936, -1856, 0), (2936, 512, 0), P.COVER_CROUCH, texture=BASALT, cap=BRONZE),
        P.Prefab(entities=[point_entity("light", (3008, y, 24), light=180, _color=L.EMBER, wait=0.7,
                                        style=L.STYLE_PULSE) for y in range(-1664, 512, 512)]),
        # Cover breaks along the lane (40 and 96, about every 600).
        P.crate_stack((2672, -1472, 0), "tall", texture=TIMBER),
        _cart(2752, -768), P.crate_stack((2656, -128, 0), "tall", texture=TIMBER),
        _detail((2752, 320, 0), (2880, 384, 40), {"top": IRON, "all": BRONZE}),
        P.crate_stack((2496, -192, 0), "low", texture=TIMBER),
        _torches([(2560, -1536, 176, "+x"), (2560, -1024, 176, "+x"), (2560, -512, 176, "+x"),
                  (2560, 192, 176, "+x"), (2432, 832, 176, "-y")]),
        # The pump tunnel: pipes along the ceiling, lamps.
        _detail((2368, -1664, 128), (2400, -512, 160), BRONZE),
        _detail((2112, -352, 128), (2144, 512, 160), BRONZE),
        _torches([(2240, -1216, 128, "+x"), (2240, -736, 128, "+x"), (1984, -96, 128, "+x"),
                  (1984, 352, 128, "+x")]),
    ]
    P.merge(parts).place(m)


def _covenant_side(m: MapFile) -> None:
    parts = [
        P.banner((-192, -2496, 128), "-y", "covenant"), P.banner((192, -2496, 128), "-y", "covenant"),
        # The ore gate's winch: a block in the hall's middle that blocks the
        # eye line from one door to the other.
        _block((-96, -2912, 0), (96, -2656, 256), top=BASALT, sides=BASALT),
        _detail((-112, -2672, 96), (112, -2656, 112), BRONZE),
        _cart(-320, -2832), _cart(320, -2832),
        _cart(-896, -2832), P.crate_stack((-640, -2480, 0), "tall", texture=TIMBER),
        P.crate_stack((640, -2480, 0), "tall", texture=TIMBER), _cart(896, -2832),
        # Crusher bases (standing cover) screen the cuts from the crusher's
        # floor: no eye line from the foundry runs down a cut into the hall.
        P.low_wall((-1024, -1072, 0), (-384, -1072, 0), P.COVER_STAND, 32, texture=BASALT, cap=IRON),
        P.low_wall((384, -1072, 0), (1024, -1072, 0), P.COVER_STAND, 32, texture=BASALT, cap=IRON),
        P.boulder((2480, -2240, 0), 64, P.COVER_STAND, texture=ROCK, seed=3),
        P.boulder((0, -1120, 0), 48, texture=ROCK, seed=6),
        P.crate_stack((2272, -2272, 0), "tall", texture=TIMBER), _cart(2400, -2784),
        _torches([(-352, -2496, 176, "-y"), (352, -2496, 176, "-y"), (-1024, -1184, 224, "+x"),
                  (1024, -1184, 224, "-x"),
                  (-1024, -1936, 144, "+x"), (1024, -1936, 144, "-x"), (-1216, 1664, 160, "-y"),
                  (1216, 1664, 160, "-y"), (2192, -512, 128, "+y"), (-2080, 2048, 176, "+y"), (-672, -576, 160, "+x"),
                  (672, -576, 160, "-x")]),
    ]
    P.merge(parts).place(m)


def _dressing(m: MapFile) -> None:
    """Map-wide dressing: ceiling beams, bronze door frames, a lantern."""
    parts = [
        P.Prefab(entities=[point_entity("light", (2592, -192, 176), light=190, _color=L.CANDLE, wait=0.7)]),
        # The crater shaft: a narrow sky well gets little dome light (fill).
        P.Prefab(entities=[point_entity("light", (0, 896, 640), light=200, _color=(255, 190, 150), wait=0.6)]),
        P.beams((-448, -2912, 0), (448, -2496, 256), "x", spacing=192, texture=TIMBER),
        P.beams((-448, 2048, 0), (448, 2656, 288), "x", spacing=192, texture=TIMBER),
        P.beams((-1024, -1472, 0), (1024, -896, 320), "y", spacing=256, texture=TIMBER),
        P.beams((-2560, 2048, 0), (-512, 2432, 288), "x", spacing=256, texture=TIMBER),
        P.beams((512, 2048, 0), (2432, 2432, 288), "x", spacing=256, texture=TIMBER),
        # Bronze frames on the site and mid doorways.
        P.door_frame((-1472, 1568, 0), "y", 192, 192, 64, BRONZE),
        P.door_frame((1472, 1568, 0), "y", 192, 192, 64, BRONZE),
        P.door_frame((-2288, 1984, 0), "x", 288, 192, 128, BRONZE),
        P.door_frame((2256, 1888, 0), "x", 288, 192, 320, BRONZE),
        P.door_frame((1776, 864, 0), "x", 288, 192, 64, BRONZE),
    ]
    P.merge(parts).place(m)


def _warden_side(m: MapFile) -> None:
    parts = [
        # The forgemaster's hearth: a brick chimney in the middle of the hall
        # that blocks the eye line from one door to the other.
        _block((-96, 2048, 0), (96, 2336, 288), top=BRICK, sides=BRICK),
        _detail((-64, 2336, 0), (64, 2344, 40), {"top": EMBER, "all": BRONZE}),
        P.banner((-256, 2656, 128), "-y", "wardens"), P.banner((256, 2656, 128), "-y", "wardens"),
        _torches([(-448, 2464, 176, "+x"), (448, 2464, 176, "-x"), (-1536, 2432, 176, "-y"),
                  (1536, 2432, 176, "-y")]),
        # Bellows along the gallery (a big leather bellows block each 512).
        _detail((-1792, 2368, 0), (-1600, 2432, 96), TIMBER),
        _detail((-1216, 2368, 0), (-1024, 2432, 96), TIMBER),
        P.barrels((1424, 2384, 0), 3, sides=TIMBER, top=BRONZE),
        P.barrels((1792, 2384, 0), 2, sides=TIMBER, top=BRONZE),
    ]
    P.merge(parts).place(m)


def _fills(m: MapFile) -> None:
    skip = {"channel", "trench", "pool_w", "pool_e", "crater"}
    for name, mins, maxs, _, _ in AIR:
        if name in skip or name.endswith("_door") or name.startswith(("cs_door", "ws_door")):
            continue
        L.fill_lights(m, mins, maxs, RECIPE, L.NEUTRAL)


# ---------------------------------------------------------------------------
# The second pass: props and trims that give each area its own look
# ---------------------------------------------------------------------------

#: Rooms that get a plinth course (16) and a band at 120-128 on every wall
#: stretch between their openings: (name, plinth, band, pilaster texture or None).
TRIMMED = [
    ("foundry", BASALT, IRON, BRICK), ("anvil_hall", BASALT, BRONZE, BRICK), ("quench", BASALT, BRONZE, BASALT),
    ("crusher", BASALT, IRON, BASALT), ("ore_yard", BASALT, IRON, None), ("slag_yard", BASALT, IRON, None),
    ("cs_hall", BASALT, BRONZE, None), ("ws_hall", BASALT, BRONZE, None), ("bellows_gallery", BASALT, BRONZE, BRICK),
    ("pump_room", BASALT, BRONZE, BASALT), ("causeway_foot", BASALT, IRON, None), ("causeway_head", BASALT, IRON, None),
    ("anvil_run", BASALT, BRONZE, None), ("quench_run", BASALT, BRONZE, None), ("cut_w", BASALT, IRON, None),
    ("cut_e", BASALT, IRON, None), ("ore_cut", BASALT, IRON, None), ("slag_run", BASALT, IRON, None),
    ("fm_w_jog", BASALT, BRONZE, None), ("fm_e_jog", BASALT, BRONZE, None),
]
PLINTH_H, BAND_Z, PILASTER_EVERY = 16, 120, 384


def _air(name):
    for n, mins, maxs, _, _ in AIR:
        if n == name:
            return mins, maxs
    raise KeyError(name)


def _wall_segments(name, z_top=BAND_Z + 8, margin=16):
    """The four walls of an air box as (axis, coordinate, sign into the room,
    stretches free of openings) -- an opening is another air box touching
    the wall below ``z_top``."""
    (x0, y0, z0), (x1, y1, _) = _air(name)
    walls = [("x", x0, 1, y0, y1), ("x", x1, -1, y0, y1), ("y", y0, 1, x0, x1), ("y", y1, -1, x0, x1)]
    out = []
    for axis, c, sign, lo, hi in walls:
        cuts = []
        for n, bmin, bmax, _, _ in AIR:
            if n == name or bmax[2] <= z0 or bmin[2] >= z0 + z_top:
                continue
            k, t = (0, 1) if axis == "x" else (1, 0)
            face = bmax[k] if sign > 0 else bmin[k]
            if face == c and bmax[t] > lo and bmin[t] < hi:
                cuts.append((bmin[t] - margin, bmax[t] + margin))
        segs = [(lo, hi)]
        for a, b in sorted(cuts):
            segs = [piece for s0, s1 in segs
                    for piece in ([(s0, s1)] if b <= s0 or a >= s1 else [(s0, a), (b, s1)])
                    if piece[1] - piece[0] >= 32]
        out.append((axis, c, sign, segs))
    return out


def _wall_box(axis, c, sign, s0, s1, z0, z1, depth, texture):
    d0, d1 = sorted((c, c + sign * depth))
    if axis == "x":
        return box((d0, s0, z0), (d1, s1, z1), texture)
    return box((s0, d0, z0), (s1, d1, z1), texture)


def _trims(name, plinth, band, pilaster) -> P.Prefab:
    """A plinth course, a band at 120-128 and (optionally) pilasters every
    384 along every wall stretch of the room (P34: calm, mid-tone, flat)."""
    (_, _, z0), (_, _, z1) = _air(name)
    det = []
    for axis, c, sign, segs in _wall_segments(name):
        for s0, s1 in segs:
            det.append(_wall_box(axis, c, sign, s0, s1, z0, z0 + PLINTH_H, 8, plinth))
            det.append(_wall_box(axis, c, sign, s0, s1, z0 + BAND_Z, z0 + BAND_Z + 8, 4, band))
            if not pilaster:
                continue
            p = s0 + PILASTER_EVERY / 2
            while p + 32 <= s1:
                det.append(_wall_box(axis, c, sign, p - 16, p + 16, z0, z1, 16, pilaster))
                p += PILASTER_EVERY
    return P.Prefab(detail=det)


def _great_anvil() -> P.Prefab:
    """The landmark of Nexus A: a 32 step, a plinth to 96 (standing cover) and
    an anvil whose face is 216 above the floor, a glowing billet on it."""
    x0, x1, y0, y1 = -2208, -1920, 1232, 1488
    return P.Prefab(world=[box((x0, y0, 0), (x1, y1, 32), {"top": BRONZE, "all": BASALT}),
                           box((x0 + 48, y0 + 48, 32), (x1 - 48, y1 - 48, P.COVER_STAND),
                               {"top": BRONZE, "all": BASALT})],
                    detail=[box((-2128, 1312, 96), (-2000, 1408, 128), IRON),
                            box((-2104, 1328, 128), (-2024, 1392, 168), IRON),
                            box((-2176, 1304, 168), (-1952, 1416, 216), {"top": IRON, "all": IRON}),
                            box((-1952, 1328, 176), (-1904, 1392, 216), IRON),
                            box((-2096, 1336, 216), (-2032, 1384, 224), EMBER)])


def _floor_bellows(x, y) -> P.Prefab:
    """A smith's floor bellows: a timber body 96 tall (standing cover) with a
    bronze nozzle toward the anvil."""
    return P.Prefab(detail=[box((x - 64, y - 32, 0), (x + 64, y + 32, P.COVER_STAND), {"top": IRON, "all": TIMBER}),
                            box((x + 64, y - 8, 48), (x + 112, y + 8, 64), BRONZE),
                            box((x - 80, y - 4, 96), (x - 64, y + 4, 120), IRON)])


def _rack(wall, facing, length, tools) -> P.Prefab:
    """A tool or blade rack flush on a wall (16 deep, 128 tall): two posts,
    two rails and a row of hanging tools."""
    f = P.Frame(wall, facing)
    h = length / 2
    det = [f.box(0, 16, -h, -h + 8, 0, 128, TIMBER), f.box(0, 16, h - 8, h, 0, 128, TIMBER),
           f.box(0, 8, -h, h, 40, 48, TIMBER), f.box(0, 8, -h, h, 112, 120, TIMBER)]
    t = -h + 24
    while t + 6 <= h - 16:
        det.append(f.box(4, 10, t, t + 6, 56, 112, tools))
        t += 24
    return P.Prefab(detail=det)


def _vent(x, y) -> P.Prefab:
    """A steam vent by a quench pool: a floor grate, a pale glow, a hiss."""
    return P.Prefab(detail=[box((x - 32, y - 32, 0), (x + 32, y + 32, 2), {"top": "{ef_grate", "all": IRON})],
                    entities=[point_entity("env_glow", (x, y, 48), model="sprites/glow_soft",
                                           rendercolor=(210, 225, 255), scale=1.4, renderamt=70),
                              point_entity("ambient_sound", (x, y, 32), noise="world/water_loop", volume=0.4,
                                           radius=384)])


def _mine_frames(name, along, spacing=224, rails=True) -> P.Prefab:
    """Timber frames (two posts and a cap) every ``spacing`` along a mine
    corridor, and a pair of cart rails down its middle."""
    (x0, y0, z0), (x1, y1, z1) = _air(name)
    free = [segs for axis, _, _, segs in _wall_segments(name, z_top=z1 - z0, margin=24)
            if axis == ("x" if along == "y" else "y")]
    det = []
    lo, hi = (y0, y1) if along == "y" else (x0, x1)
    p = lo + spacing / 2
    while p < hi - 32:
        if not all(any(a <= p - 8 and p + 8 <= b for a, b in segs) for segs in free):
            p += spacing
            continue
        if along == "y":
            det += [box((x0, p - 8, z0), (x0 + 16, p + 8, z1 - 16), TIMBER),
                    box((x1 - 16, p - 8, z0), (x1, p + 8, z1 - 16), TIMBER),
                    box((x0, p - 12, z1 - 16), (x1, p + 12, z1), TIMBER)]
        else:
            det += [box((p - 8, y0, z0), (p + 8, y0 + 16, z1 - 16), TIMBER),
                    box((p - 8, y1 - 16, z0), (p + 8, y1, z1 - 16), TIMBER),
                    box((p - 12, y0, z1 - 16), (p + 12, y1, z1), TIMBER)]
        p += spacing
    if rails:
        c = ((x0 + x1) / 2) if along == "y" else ((y0 + y1) / 2)
        for off in (-28, 24):
            if along == "y":
                det.append(box((c + off, y0, z0), (c + off + 4, y1, z0 + 2), IRON))
            else:
                det.append(box((x0, c + off, z0), (x1, c + off + 4, z0 + 2), IRON))
    return P.Prefab(detail=det)


def _chain(x, y, z0, z1) -> P.Prefab:
    return P.Prefab(detail=[box((x - 2, y - 2, z0), (x + 2, y + 2, z1), IRON)])


def _crucible(x, y, z) -> P.Prefab:
    """A crucible hanging on chains, ember-filled (above head height)."""
    return P.merge([P.Prefab(detail=[box((x - 32, y - 32, z), (x + 32, y + 32, z + 48), {"top": EMBER, "all": BRONZE}),
                                     box((x - 24, y - 24, z - 8), (x + 24, y + 24, z), BRONZE)]),
                    _chain(x - 24, y, z + 48, 512), _chain(x + 24, y, z + 48, 512)])


def _winch(x, y, facing) -> P.Prefab:
    """A winch against a wall: two posts, a drum above head height, a rope."""
    f = P.Frame((x, y, 0), facing)
    return P.Prefab(detail=[f.box(0, 16, -72, -56, 0, 176, TIMBER), f.box(0, 16, 56, 72, 0, 176, TIMBER),
                            f.box(0, 32, -56, 56, 120, 152, {"all": TIMBER}), f.box(14, 18, -2, 2, 40, 120, TIMBER)])


def _area_looks(m: MapFile) -> None:
    parts = [_trims(name, pl, band, pil) for name, pl, band, pil in TRIMMED]
    # The mine: timber frames, cart rails, hanging lanterns, carts.
    parts += [_mine_frames("west_adit", "x"), _mine_frames("drift_1", "y"), _mine_frames("drift_bend", "x"),
              _mine_frames("drift_2", "y"), _mine_frames("fork", "y"),
              _mine_frames("minehead", "y", 256, rails=False)]
    parts += [P.hanging_lantern((x, y, z), 32, RECIPE) for x, y, z in
              ((-2608, -1600, 160), (-2608, -1120, 160), (-2432, -816, 160), (-2400, 464, 384),
               (-2528, -2400, 320))]
    # The casting floor: iron girders, chains, crucibles, hooks.
    parts += [P.Prefab(detail=[box((-1088, y - 12, 472), (1088, y + 12, 512), IRON) for y in (-48, 368, 1280)]
                       + [box((x - 12, -256, 448), (x + 12, 1408, 472), IRON) for x in (-704, 704)])]
    parts += [_crucible(-544, 1056, 304), _crucible(544, 1056, 304), _crucible(-704, 528, 320),
              _crucible(704, 528, 320)]
    parts += [_chain(x, y, 288, 472) for x, y in ((-960, 128), (960, 128), (-416, 1280), (416, 1280))]
    parts += [P.Prefab(detail=[box((x - 12, y - 12, 264), (x + 12, y + 12, 288), IRON) for x, y in
                               ((-960, 128), (960, 128), (-416, 1280), (416, 1280))])]
    parts += [P.Prefab(entities=[point_entity("ambient_sound", (0, 1120, 96), noise="world/forge_loop",
                                              volume=0.6, radius=768)])]
    # The causeway: pipes along the west wall, buttresses every 384, a landmark
    # at each third (the slag ladle, the valve wheel, the head's arch).
    parts.append(P.Prefab(detail=[box((2560, -1920, 176), (2576, 576, 192), BRONZE),
                                  box((2560, -1920, 208), (2576, 576, 224), IRON)]))
    parts += [P.buttress((2560, y, 0), "+x", 64, 320, 48, BASALT) for y in (-1664, -1280, -896, -512, 256)]
    parts += [P.beams((2560, -1920, 0), (3072, 576, 384), "x", spacing=384, texture=IRON)]
    parts += [P.Prefab(detail=[box((2976, -1152, 224), (3056, -1024, 312), BRONZE),
                               box((2984, -1144, 312), (3048, -1032, 320), EMBER)]),
              _chain(2992, -1088, 320, 384), _chain(3040, -1088, 320, 384),
              P.Prefab(entities=[point_entity("light", (3008, -1088, 192), light=200, _color=L.EMBER, wait=0.7)])]
    parts += [P.Prefab(detail=[box((2432, -200, 96), (2440, -184, 176), BRONZE),
                               box((2432, -232, 128), (2440, -152, 144), BRONZE),
                               box((2432, -232, 96), (2440, -152, 104), BRONZE),
                               box((2432, -232, 168), (2440, -152, 176), BRONZE)])]
    parts += [P.Prefab(detail=[box((2560, 560, 0), (2592, 592, 256), BASALT),
                               box((3040, 560, 0), (3072, 592, 256), BASALT),
                               box((2560, 560, 224), (3072, 592, 256), BRONZE)])]
    # The pump tunnel: a second pipe along the other wall.
    parts.append(P.Prefab(detail=[box((2384, -1664, 96), (2400, -512, 112), IRON),
                                  box((1984, -352, 96), (2000, 512, 112), IRON)]))
    # The Covenant's yards: ore and slag heaps, winches.
    parts += [P.boulder((-1120, -2800, 0), 64, texture=ROCK, seed=7),
              P.boulder((1120, -2800, 0), 64, texture=BASALT, seed=9),
              _winch(-648, -2912, "+y"), _winch(648, -2912, "+y")]
    P.merge(parts).place(m)
