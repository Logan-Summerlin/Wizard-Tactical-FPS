"""emberforge: a dwarven forge under a mountain (indoors, sky_ember down three shafts).

docs/design/maps-prealpha.md §5 (the brief), docs/PREALPHA_PLAN.md §4.2 (the bands),
docs/design/map-design-principles.md (P1-P48). Everything is carved, tight and hot: no room is longer than 1,024.

Plan (north up; a character is 42 x 100 units, `#` rock, `~` lava, `=` a bridge, `(O)` the anvil and the vat; walls
thinner than a character are left out)::

  ##################################               #################################
  ##################################   RUNE HALL   #################################
  ###########                        Warden spawn                       ############
  ###########   bellows gallery                           pump room     ############
  ###########                     ###################                   ############
  ###########      ###########   ####################   ##########    ##############
  ###########      ###########                          ##########    ##############
  ###                   ######                          ##########    ##############
  ###    ANVIL HALL     #########        hoard          ##########                 #
  ###     NEXUS A       #########                       ##########      QUENCH     #
  king       (O)        #########                       ##########      NEXUS B    #
                             ##############    ############             (O)        #
  ###                    run ###                        ### run                    #
  ###                   ##                                    ####                 #
  ###    #################                                    ####                 #
  ###    #######################~~~=====~~BLAST~~~===~~~######################     #
  ###    #######################~~~=====~FURNACE~~===~~~##################         #
  ###    #######################                        ################## valves  #
  ###    #######################                        ##################    #   ##
  ##             ###############  foundry               ##################
  ##             ###############                        ##################        ~~
  ##   shoring   ##################    #######    ########################        ~~
  ##             ##################    #######                  ##########        ~~
  ##             #####                  tally                   ##########causeway~~
  #########    #######     crusher      ######    press     stair#########        ~~
  ########drift                         ######                        ####        ~~
  #########    #######                  ######                        ####        ~~
  ##          ########     ################################     ##    ##           #
  ##          #######             ###################            #                 #
  ## minehead                     ##               ##            #######           #
  ##            adit   ore yard   ##   ORE GATE       slag yard  #######boiler room#
  ##          #######               Covenant spawn ##                              #
  ##          #######                              ##            culvert           #
  ##################################################################################

The crane walk (+160) runs from the stair north along the foundry's east wall, over the lava.

Callouts: ore gate, ore yard, slag yard, crusher, tally, press, adit, minehead, timber cut, drift, shoring, A main,
anvil hall (Nexus A), king, hearth, platform, anvil run, foundry, west / east bridge, furnace, crane walk, stair,
arch (f_n), hoard, rune stone, bellows, pump room, wheel, quench (Nexus B), vat, tank, basin, quench run, valve
room, window, causeway, stack, ladle, boiler room, culvert, pump tunnel.

Lanes. A main is the mine: rock, timber frames and crystals, 160-192 wide with two caverns, up a wooden stair to the
shoring chamber (+64) and down corner steps into the hall. Mid: the crusher hall and the press hall, joined by the
tally, each open on the foundry by one arch. The furnace fills the middle of the floor, so nobody sees through mid;
the lava channel leaves two bridges (192 and 128) and the crane walk, which goes over it along the east wall. B main
is brick and slag: the boiler room, the causeway beside its trench, then the valve room or its window. The timber cut
(crusher to drift) and the pump tunnel (press to boiler room) let a team change its mind before contact.

Sites. A (warm) is open round the anvil's dais: main, king and platform west, anvil run east, a_north. B (cool) is
tight, four steps down, round the quench vat: b_main and its window south, quench run west, b_north. The rotation
runs through the rune hall or, faster and exposed, over the foundry's north floor.

Skill routes (every ledge wears the hazard trim):
  1. the channel's west end, a 220 strafe jump over lava that skips the west bridge's corner;
  2. two pig-iron steps (56, 112) up to the crane walk (160): three crouch-jumps instead of the stair;
  3. the valve window, a 56 crouch-jump out of the causeway to the head of B's steps;
  4. the bellows platform (128) in A: a fireball jump at its east lip instead of its stair.

Set pieces: the blast furnace (four stoves, taps that pour, barred mouths, a stack into the smoke shaft), the crane
and its crucible, the great anvil under its hammer, the hearth, two kings, the ore crusher, the drop press, the
winding frame, the cart track, the slag chute, the quench vat with a blade in it, the water wheel, the great
bellows, the boiler, the rune stone in the hoard.

Light. The indoor recipe: a fill light per room, warm in the forge, neutral in the mine, ice blue round B; torches,
lanterns and every fire add their own. Ember rune strips mark the ways to A, ice-blue ones the ways to B. Molten metal
has a steady light above it (see _core).

Measured (tools/ci/map_report.py emberforge, 240 u/s): Covenant to A 13.4 s, to B 13.9 s; Wardens 6.8 and 7.8 s;
rotation 11.0 s; mid lead 1.7 s; first contact 7.1 s, five fights by 10 s (west bridge 7.1, east bridge 7.2, A main
7.8, crane walk 7.9, B main 8.5); through mid to A +1.6 s, to B +3.7 s; longest sightline 2,408, one lane over 2,200
(bellows gallery, rune hall, pump room); no spawn sight; 71 textures, mean luxel 89.

Known deviation: every way into a site is under 256 wide, so one wall seals any one of them (P25); each site has two
others. The report's "contrast" warnings come from floor under crates and columns, which nobody sees: without it the
worst room is at 3.9:1 (P33).
"""

from __future__ import annotations

import math
from dataclasses import replace

from .. import dressing as D
from .. import lighting as L
from .. import prefabs as P
from ..brushes import box, extrude
from ..geometry import Brush
from ..mapfile import MapFile, point_entity
from ..negspace import NegativeSpace, Walls

NAME = "emberforge"
TITLE = "Emberforge"
SKY = "sky_ember"
RECIPE = L.INDOOR

ENV_MINS, ENV_MAXS = (-1856, -1856, -192), (1792, 1600, 640)
SKY_Z = 576                     # the one sky height: the tops of the smoke shafts

# The sky_ember light (tools/content_gen/README.md "Sky cubemap"), down the smoke shafts.
EMBER_SUN = {"angle": 60, "pitch": -70, "_light": 170, "_color": (255, 150, 90), "_ambient": 160,
             "_ambient_color": (200, 100, 70)}

# Heights ----------------------------------------------------------------------
LEDGE_Z = 64                    # the shoring chamber and the A main mouth above the anvil hall
CRANE_Z = 160                   # the crane walk
QUENCH_Z = -64                  # the quench floor, four steps below the rest
LAVA_FLOOR, LAVA_TOP = -56, -40  # 16 u of lava; the bank is a 56 crouch-jump out

# Textures ---------------------------------------------------------------------
BASALT, BIGSTONE, BRICK, ROCK, ORE, RUNEWALL = ("ef_basalt", "ef_bigstone", "ef_brick", "ef_rock", "ef_ore",
                                                "ef_runewall")
FLAG, HEX, IRON, TREAD, TIMBER = "ef_flag", "ef_hex", "ef_iron", "ef_tread", "ef_timber"
BRONZE, COLUMN, COFFER, EMBER, RUNE = "ef_bronze", "ef_column", "ef_coffer", "ef_ember", "ef_rune"
FIRE = "*ef_lava"            # on ghost brushes: molten metal, moving, fullbright
GLASS = "ak_window"          # fullbright: lantern glass
PLATE, BEAM, PLANK, GOLD = "metal_plate1", "wood_beam1", "wood_plank1", "vt_brass"
BASE, FRIEZE = ("ef_base", 64), ("ef_frieze", 64)
COLD_BASE, COLD_FRIEZE = ("fm_base", 64), ("fm_frieze", 64)
SKILL = P.SKILL_TRIM

# What each kind of room is made of: floor, walls, ceiling.
LOOKS = {
    "gate": (FLAG, Walls(BASALT, BASE, FRIEZE), TIMBER),
    "gate_door": (FLAG, BASALT, TIMBER),
    "yard": ("dirt1", Walls(ROCK, ("fm_stone", 32)), "rock1"),
    "slag": (TREAD, Walls(BRICK, BASE), IRON),
    "cut": (FLAG, Walls(BASALT, BASE), ROCK),
    "crusher": (FLAG, Walls(BASALT, BASE), TIMBER),
    "press": (IRON, Walls(BIGSTONE, BASE, FRIEZE), COFFER),
    "mine": ("dirt1", ROCK, ROCK),
    "cavern": ("rock1", ORE, ROCK),
    "shoring": (PLANK, ORE, ROCK),
    "foundry": (HEX, Walls(BIGSTONE, BASE, FRIEZE), ROCK),
    "pit": (BASALT, BRICK, BASALT),
    "shaft": (BRICK, BRICK, SKY),
    "crane": (TREAD, Walls(BRICK, BASE), IRON),
    "link": (FLAG, Walls(BIGSTONE, BASE), TIMBER),
    "anvil": (FLAG, Walls(BIGSTONE, BASE, FRIEZE), COFFER),
    "niche": (HEX, RUNEWALL, COFFER),
    "hoard": (HEX, Walls(RUNEWALL, BASE, FRIEZE), COFFER),
    "bellows": (TIMBER, Walls(BRICK, BASE), TIMBER),
    "hall": (HEX, Walls(RUNEWALL, BASE, FRIEZE), COFFER),
    "pump": ("fm_deck", Walls("fm_bigstone", COLD_BASE, COLD_FRIEZE), "fm_timber"),
    "cold_link": ("fm_slate", Walls("fm_stone", COLD_BASE), "fm_timber"),
    "quench": ("vt_hex", Walls("fm_bigstone", COLD_BASE, COLD_FRIEZE), "fm_coffer"),
    "valve": (TREAD, Walls("fm_stone", COLD_BASE), IRON),
    "causeway": (FLAG, Walls(BASALT, BASE, FRIEZE), ROCK),
    "boiler": (IRON, Walls(BASALT, BASE), TIMBER),
    "pipe": (IRON, BRICK, IRON),
}

# Air boxes: name, mins, maxs, look. The first box listed owns an overlap.
AIR = [
    # The Covenant's side: the ore gate, its two yards, the two halls before mid ------------
    ("ore_gate", (-320, -1792, 0), (320, -1424, 256), "gate"),
    ("gate_w", (-384, -1776, 0), (-320, -1616, 160), "gate_door"),
    ("gate_e", (320, -1600, 0), (384, -1440, 160), "gate_door"),
    ("ore_sky", (-816, -1664, 304), (-560, -1408, SKY_Z), "yard"),
    ("ore_yard", (-944, -1760, 0), (-384, -1248, 304), "yard"),
    ("slag_yard", (384, -1760, 0), (912, -1312, 240), "slag"),
    ("ore_cut", (-880, -1248, 0), (-704, -1152, 176), "cut"),
    ("slag_cut", (672, -1312, 0), (848, -1152, 176), "cut"),
    ("crusher", (-896, -1152, 0), (-160, -736, 272), "crusher"),
    ("tally", (-160, -896, 0), (112, -752, 160), "cut"),
    ("press", (112, -1152, 0), (704, -704, 256), "press"),
    ("crane_well", (704, -1152, 0), (864, -704, 336), "press"),
    # A main: the mine -----------------------------------------------------------------------
    ("adit", (-1216, -1600, 0), (-944, -1424, 176), "mine"),
    ("minehead", (-1664, -1760, 0), (-1216, -1216, 288), "cavern"),
    ("timber_cut", (-1184, -1120, 0), (-896, -960, 160), "mine"),
    ("drift", (-1376, -1216, 0), (-1184, -832, 224), "mine"),
    ("shoring", (-1664, -832, LEDGE_Z), (-1120, -352, 320), "shoring"),
    ("a_main", (-1632, -352, LEDGE_Z), (-1440, 96, 256), "mine"),
    # Nexus A: the anvil hall, and its way from mid --------------------------------------------
    ("king_niche", (-1728, 352, 0), (-1632, 544, 256), "niche"),
    ("anvil_hall", (-1632, 96, 0), (-832, 864, 352), "anvil"),
    ("anvil_run_w", (-832, 224, 0), (-624, 384, 176), "link"),
    ("anvil_run_e", (-752, 64, 0), (-496, 224, 176), "link"),
    ("a_north", (-1264, 864, 0), (-1040, 1024, 192), "link"),
    # Mid: the foundry round the blast furnace --------------------------------------------------
    ("smoke_shaft", (-208, -352, 352), (304, 188, SKY_Z), "shaft"),
    ("channel", (-496, -192, LAVA_FLOOR), (528, 28, 0), "pit"),
    ("foundry", (-496, -576, 0), (528, 352, 352), "foundry"),
    ("f_sw", (-352, -736, 0), (-176, -576, 192), "cut"),
    ("f_se", (112, -704, 0), (256, -576, 176), "cut"),
    ("f_n", (-32, 352, 0), (144, 464, 208), "link"),
    ("crane_s", (704, -704, CRANE_Z), (832, -352, 336), "crane"),
    ("crane_door", (528, -480, CRANE_Z), (704, -352, 336), "crane"),
    # The Wardens' side: the rune hall, the gallery, the pump room, the hoard behind mid -----------
    ("rune_hall", (-320, 1152, 0), (320, 1504, 272), "hall"),
    ("hall_w", (-384, 1168, 0), (-320, 1312, 160), "gate_door"),
    ("hall_e", (320, 1168, 0), (384, 1312, 160), "gate_door"),
    ("bellows", (-1280, 1024, 0), (-384, 1312, 272), "bellows"),
    ("wheel_pit", (672, 1200, -64), (928, 1312, 0), "pit"),
    ("pump_room", (384, 1024, 0), (1216, 1312, 272), "pump"),
    ("hoard_w", (-576, 736, 0), (-448, 1024, 176), "link"),
    ("hoard_e", (384, 896, 0), (512, 1024, 176), "cold_link"),
    ("hoard", (-448, 464, 0), (512, 896, 240), "hoard"),
    # Nexus B: the quench pools, their way from mid and from the pump room ------------------------
    ("quench_run_w", (528, 64, 0), (768, 224, 144), "cold_link"),
    ("quench_run_e", (672, 224, 0), (944, 384, 144), "cold_link"),
    ("basin", (1440, 560, QUENCH_Z - 16), (1648, 720, QUENCH_Z), "quench"),
    ("quench", (944, 64, QUENCH_Z), (1664, 736, 208), "quench"),
    ("b_north", (960, 736, 0), (1120, 1024, 176), "cold_link"),
    # B main: the boiler room, the slag causeway, the valve room -----------------------------------
    ("b_main", (1472, -128, 0), (1664, 64, 176), "valve"),
    ("valve_room", (1280, -320, 0), (1664, -128, 224), "valve"),
    ("cause_n", (1280, -384, 0), (1440, -320, 192), "valve"),
    ("valve_window", (1504, -384, 56), (1632, -320, 184), "valve"),
    ("trench", (1600, -1152, LAVA_FLOOR), (1696, -448, 0), "pit"),
    ("slag_sky", (1408, -672, 336), (1664, -448, SKY_Z), "shaft"),
    ("causeway", (1280, -1216, 0), (1696, -384, 336), "causeway"),
    ("boiler_room", (1216, -1760, 0), (1664, -1216, 288), "boiler"),
    ("culvert", (912, -1760, 0), (1216, -1600, 176), "pipe"),
    ("pump_tunnel", (864, -1136, 0), (1104, -992, 160), "pipe"),
    ("pump_bend", (960, -1376, 0), (1104, -1136, 160), "pipe"),
    ("pump_mouth", (1104, -1376, 0), (1216, -1232, 160), "pipe"),
]
SKY_BOXES = ("ore_sky", "smoke_shaft", "slag_sky")

# Gameplay volumes ------------------------------------------------------------
COV_ZONE = ((-320, -1792, 0), (320, -1424, 128))
WAR_ZONE = ((-320, 1152, 0), (320, 1504, 128))
COV_SPAWNS = [(x, -1600) for x in (-160, -80, 0, 80, 160)]
WAR_SPAWNS = [(x, 1400) for x in (-160, -80, 0, 80, 160)]
COV_EXITS = ((-352, -1696), (352, -1520))  # to the ore yard, to the slag yard
WAR_EXITS = ((-352, 1240), (352, 1240))    # to the bellows gallery, to the pump room
SITE_A = ((-1440, 336, 0), (-992, 784, 128))
SITE_B = ((1072, 224, QUENCH_Z), (1488, 640, QUENCH_Z + 128))
ANVIL = (-1216, 480)            # the great anvil's dais
VAT = (1280, 432)               # the quench vat
FURNACE = (48, -82)             # the blast furnace

CHANNEL_Y = (-192, 28)          # 220: the strafe-jump gap
BRIDGE_W, BRIDGE_E = (-352, -160), (272, 400)
DECK_X = (416, 528)             # the crane walk along the foundry's east wall

# Bot hints: (kind, team, x, y[, z]).
HINTS = [
    (P.PLANT, P.BOTH, -1216, 700), (P.PLANT, P.BOTH, -1050, 400),
    (P.COVER, P.WARDENS, -1568, 800, 128), (P.COVER, P.WARDENS, -1000, 800), (P.COVER, P.WARDENS, -1392, 784),
    (P.COVER, P.COVENANT, -1216, 250), (P.COVER, P.COVENANT, -900, 420),
    (P.RETAKE, P.WARDENS, -1152, 1100), (P.RETAKE, P.WARDENS, -680, 144),
    (P.PLANT, P.BOTH, 1280, 580, QUENCH_Z), (P.PLANT, P.BOTH, 1180, 300, QUENCH_Z),
    (P.COVER, P.WARDENS, 1180, 690, QUENCH_Z), (P.COVER, P.WARDENS, 1000, 560, QUENCH_Z),
    (P.COVER, P.WARDENS, 1540, 500, QUENCH_Z),
    (P.COVER, P.COVENANT, 1400, 200, QUENCH_Z), (P.COVER, P.COVENANT, 1600, 300, QUENCH_Z),
    (P.RETAKE, P.WARDENS, 1040, 1100), (P.RETAKE, P.WARDENS, 640, 144),
    (P.CHOKE, P.BOTH, -256, -82), (P.CHOKE, P.BOTH, 336, -82), (P.CHOKE, P.BOTH, -1536, -100, LEDGE_Z),
    (P.CHOKE, P.BOTH, 1360, -350),
    (P.SNIPER, P.BOTH, 472, 100, CRANE_Z), (P.SNIPER, P.BOTH, 1360, -450),
]


def negative_space() -> NegativeSpace:
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture=SKY, filler=BASALT)
    for name, mins, maxs, look in AIR:
        floor, wall, ceil = LOOKS[look]
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil, sky=name in SKY_BOXES)
    return ns


def build() -> MapFile:
    m = MapFile(TITLE)
    ns = negative_space()
    m.world(ns.build())
    L.apply(m, RECIPE)
    m.add(point_entity("light_environment", (280, -330, 520), **EMBER_SUN))
    L.map_params(m, RECIPE, (-240, -400, 128), SKY)
    _game(m)
    _signs(m)
    for area in (_ore_gate, _ore_yard, _slag_yard, _crusher, _press, _mine, _shoring, _furnace, _foundry, _crane_walk,
                 _anvil_hall, _great_anvil, _quench, _quench_works, _causeway, _boiler_and_valves, _rune_hall, _hoard,
                 _bellows, _pump_room):
        area(m, ns)
    _dress_rooms(m, ns)
    _fills(m, ns)
    return m


# ---------------------------------------------------------------------------
# Shapes the kit has no prefab for
# ---------------------------------------------------------------------------

def _world(mins, maxs, tex) -> P.Prefab:
    return P.Prefab(world=[box(mins, maxs, tex)])


def _detail(mins, maxs, tex) -> P.Prefab:
    return P.Prefab(detail=[box(mins, maxs, tex)])


def _light(x, y, z, value, wait, colour, style=0) -> P.Prefab:
    keys = {"style": style} if style else {}
    return P.Prefab(entities=[point_entity("light", (x, y, z), light=value, wait=wait, _color=colour, **keys)])


def _hot(mins, maxs) -> P.Prefab:
    """Glowing metal: a block with a skin of light over it."""
    return P.Prefab(detail=[box(mins, maxs, EMBER)],
                    ghost=[box([v - 0.5 for v in mins], [v + 0.5 for v in maxs], FIRE)])


def _torch(wall, facing) -> P.Prefab:
    return P.wall_torch(wall, facing, RECIPE)


def _brazier(floor) -> P.Prefab:
    """The kit's brazier with two smaller tongues beside its flame."""
    x, y, z = floor
    return P.brazier(floor, RECIPE) + P.Prefab(entities=[P.flame((x - 9, y - 6, z + 38), 36),
                                                         P.flame((x + 9, y + 5, z + 38), 42)])


def _lantern(ceiling, drop, colour=L.CANDLE) -> P.Prefab:
    """The kit's lantern with a warm (or, on the quench side, an ice-blue) glass."""
    return P.hanging_lantern(ceiling, drop, RECIPE, colour, glass="vt_crystal" if colour is L.COOL else GLASS)


def _core(x, y, z, value=300) -> P.Prefab:
    """The steady heart of a fire: the walls round molten metal keep a warm light under the flicker."""
    return _light(x, y, z, value, 1.5, L.EMBER)


def _sound(x, y, z, noise, volume=0.5, radius=512) -> P.Prefab:
    return P.Prefab(entities=[point_entity("ambient_sound", (x, y, z), noise=noise, volume=volume, radius=radius)])


def _aligned(brush: Brush) -> Brush:
    """Run the texture of every slanted side along its own face (the kit's
    world axes stretch it by up to 1.41 on a diagonal wall)."""
    for f in brush.faces:
        nx, ny, nz = f.normal
        flat = math.hypot(nx, ny)
        if abs(nz) < 0.8 and min(abs(nx), abs(ny)) > 0.05:
            f.u_axis, f.v_axis = (round(-ny / flat, 6), round(nx / flat, 6), 0.0), (0.0, 0.0, -1.0)
    return brush


def _drum(cx, cy, z0, z1, r0, r1, tex, sides=12, lean=(0, 0)) -> Brush:
    """An upright n-sided frustum with radius r0 at z0 and r1 at z1; ``lean`` moves its top."""
    unit = [(math.cos(math.radians((360 * i + 180) / sides)), math.sin(math.radians((360 * i + 180) / sides)))
            for i in range(sides)]
    return _aligned(P.solid_between([(cx + r0 * c, cy + r0 * s, z0) for c, s in unit],
                                    [(cx + lean[0] + r1 * c, cy + lean[1] + r1 * s, z1) for c, s in unit], tex))


def _barrel_roll(axis, lo, hi, centre, r, tex, sides=10) -> Brush:
    """A lying cylinder along ``axis`` from lo to hi; ``centre`` is (y, z) for x and (x, z) for y."""
    ring = [(centre[0] + r * math.cos(math.radians((360 * i + 180) / sides)),
             centre[1] + r * math.sin(math.radians((360 * i + 180) / sides))) for i in range(sides)]
    return extrude(ring, axis, lo, hi, tex)


def _pipe(axis, lo, hi, centre, r=12, tex=PLATE, flange=BRONZE, every=192) -> P.Prefab:
    """A pipe with flanges every ``every`` units (above head height or against a wall)."""
    n = max(1, round((hi - lo) / every))
    rings = [lo + (hi - lo) * i / n for i in range(n + 1)]
    det = [_barrel_roll(axis, lo, hi, centre, r, tex, 8)]
    det += [_barrel_roll(axis, max(lo, c - 5), min(hi, c + 5), centre, r + 5, flange, 8) for c in rings]
    return P.Prefab(detail=det)


def _wheel(axis, lo, hi, centre, r, rim=16, spokes=6, paddles=0, tex=TIMBER, hub=BRONZE) -> P.Prefab:
    """A wheel in the plane across ``axis`` between lo and hi: rim, hub, spokes and paddles beyond the rim."""
    cx, cz = centre

    def at(radius, deg):
        return cx + radius * math.cos(math.radians(deg)), cz + radius * math.sin(math.radians(deg))

    det = [extrude([at(r - rim, 30 * i), at(r, 30 * i), at(r, 30 * i + 30), at(r - rim, 30 * i + 30)], axis, lo, hi,
                   tex)
           for i in range(12)]
    det.append(_barrel_roll(axis, lo - 6, hi + 6, centre, r * 0.17, hub, 8))
    mid = (lo + hi) / 2
    for i in range(spokes):
        a = 360 * i / spokes + 9
        off = math.degrees(math.asin(min(0.9, 5 / (r * 0.15))))
        wide = math.degrees(5 / (r - rim))
        det.append(extrude([at(r * 0.15, a - off), at(r - rim, a - wide), at(r - rim, a + wide), at(r * 0.15, a + off)],
                           axis, mid - 5, mid + 5, tex))
    for i in range(paddles):
        a = 360 * i / paddles + 5
        det.append(extrude([at(r, a - 2), at(r + 20, a - 1.5), at(r + 20, a + 1.5), at(r, a + 2)], axis, lo, hi, PLANK))
    return P.Prefab(detail=det)


def _cart(x, y, z=0, facing="+x", load=ORE) -> P.Prefab:
    """An ore cart: 40 to the top of its load (crouch cover)."""
    f = P.Frame((x, y, z), facing)
    lo = [f.pt(s, t, 10) for s, t in ((-36, -20), (36, -20), (36, 20), (-36, 20))]
    hi = [f.pt(s, t, 34) for s, t in ((-46, -28), (46, -28), (46, 28), (-46, 28))]
    det = [P.solid_between(lo, hi, IRON), f.box(-48, 48, -30, 30, 30, 35, BRONZE),
           P.solid_between([f.pt(s, t, 35) for s, t in ((-42, -24), (42, -24), (42, 24), (-42, 24))],
                           [f.pt(s, t, 40) for s, t in ((-26, -14), (26, -14), (26, 14), (-26, 14))], load)]
    for s in (-24, 24):
        det.append(f.box(s - 10, s + 10, -26, 26, 0, 14, PLATE))
    return P.Prefab(detail=det)


def _track(axis, lo, hi, across, z=0) -> P.Prefab:
    """Cart rails and sleepers (ghosts: nothing to stumble over)."""
    f = P.Frame((0, 0, z), "+x")

    def slab(a, b, c0, c1, h, tex):
        return f.box(a, b, c0, c1, 0, h, tex) if axis == "x" else f.box(c0, c1, a, b, 0, h, tex)

    out = [slab(lo, hi, across + o - 2, across + o + 2, 4, PLATE) for o in (-24, 24)]
    n = int((hi - lo) // 32)
    out += [slab(lo + 32 * i + 10, lo + 32 * i + 20, across - 36, across + 36, 2, BEAM) for i in range(n)]
    return P.Prefab(ghost=out)


def _timber_frame(ns, room, axis, at) -> P.Prefab:
    """A mine frame across a passage that runs along ``axis``: two posts, a cap, two braces."""
    a = ns.get(room)
    k = 1 if axis == "x" else 0
    lo, hi, z0, z1 = a.mins[k], a.maxs[k], a.mins[2], a.maxs[2]
    s0, s1 = at - 8, at + 8
    polys = [[(lo, z0), (lo + 14, z0), (lo + 14, z1), (lo, z1)], [(hi - 14, z0), (hi, z0), (hi, z1), (hi - 14, z1)],
             [(lo + 14, z1 - 18), (hi - 14, z1 - 18), (hi - 14, z1), (lo + 14, z1)],
             [(lo + 14, z1 - 50), (lo + 46, z1 - 18), (lo + 30, z1 - 18), (lo + 14, z1 - 36)],
             [(hi - 14, z1 - 50), (hi - 46, z1 - 18), (hi - 30, z1 - 18), (hi - 14, z1 - 36)]]
    return P.Prefab(detail=[extrude(p, axis, s0, s1, BEAM) for p in polys])


def _haunches(ns, room, size, tex, seed=0) -> P.Prefab:
    """Rough rock where walls and ceiling meet, so a cave has no box corners."""
    r = ns.get(room)
    top = r.maxs[2]
    out = []
    for n, run in enumerate(D.wall_runs(ns, room, top - size, top, 48)):
        f = P.Frame(run.point(run.lo, top), run.facing)
        sign = 1 if f.p[1 if run.side in ("-x", "+x") else 0] > 0 else -1
        count = max(1, round(run.length / 112))
        for i in range(count):
            k = 0.55 + 0.45 * (((n * 5 + i * 3 + seed) % 7) / 6)
            a, b = run.length * i / count, run.length * (i + 1) / count
            d, h = size * k, size * (1.45 - k)
            out.append(f.prism_t([(0, -h), (d * 0.45, -h * 0.75), (d, 0), (0, 0)], sign * a, sign * b, tex))
    return P.Prefab(detail=out)


def _crag(x, y, z0, z1, r, tex, seed=0) -> P.Prefab:
    """A rough rock pier from floor to ceiling, narrower in the middle; set it into a wall or a corner."""
    pts = [(math.radians(51.4 * i + seed * 23), r * (0.8 + 0.2 * ((i * 3 + seed) % 4) / 3)) for i in range(7)]
    zm = z0 + (z1 - z0) * (0.45 + 0.05 * (seed % 3))

    def ring(z, k):
        return [(x + k * d * math.cos(a), y + k * d * math.sin(a), z) for a, d in pts]

    return P.Prefab(detail=[_aligned(P.solid_between(ring(z0, 1), ring(zm, 0.72), tex)),
                            _aligned(P.solid_between(ring(zm, 0.72), ring(z1, 1.12), tex))])


def _shard(tri, z0, z1) -> P.Prefab:
    """A broken edge of a roof: the triangle ``tri`` (its first point against the wall) thins out upward."""
    x, y = tri[0]
    ccw = (tri[1][0] - x) * (tri[2][1] - y) - (tri[1][1] - y) * (tri[2][0] - x) > 0
    pts = tri if ccw else tri[::-1]
    return P.Prefab(detail=[_aligned(P.solid_between([(a, b, z0) for a, b in pts],
                                                     [(x + 0.3 * (a - x), y + 0.3 * (b - y), z1) for a, b in pts],
                                                     ROCK))])


def _chamfer(ns, room, corner, size, cornice=None) -> P.Prefab:
    """Cuts a room's corner ("-x+y" and so on) with a diagonal wall in the room's own bands. The lowest band runs
    the whole height and the others stand 2 proud of it, so no part of it ends at the height of a ledge."""
    a = ns.get(room)
    x, y = a.mins[0] if "-x" in corner else a.maxs[0], a.mins[1] if "-y" in corner else a.maxs[1]
    sx, sy = 1 if "-x" in corner else -1, 1 if "-y" in corner else -1

    def slab(d, lo, hi, tex) -> Brush:
        return _aligned(extrude([(x, y), (x + sx * d, y), (x, y + sy * d)], "z", lo, hi, tex))

    spans = a.wall_spans()
    out = [slab(size, a.mins[2], a.maxs[2], spans[0][2])]
    for lo, hi, name, band in spans[1:]:
        brush = slab(size + 2, lo, hi, name)
        for f in brush.faces if band else ():
            f.v_offset = hi % 64
        out.append(brush)
    if cornice:
        out.append(slab(size + 24, a.maxs[2] - 20, a.maxs[2], cornice))
    return P.Prefab(detail=out)


def _corbels(points, facing, z, tex=PLATE) -> P.Prefab:
    """Brackets under a gallery: (x, y) on the wall, the gallery's underside at z."""
    return P.Prefab(detail=[P.Frame((x, y, 0), facing).prism_t([(0, z - 36), (64, z - 8), (64, z), (0, z)], -6, 6, tex)
                            for x, y in points])


def _bars(x, y, z, rows, tex=GOLD, along="x") -> P.Prefab:
    """A stack of ingots: ``rows`` layers, each 8 high and one bar shorter than the one below."""
    det = []
    for r in range(rows):
        n = rows + 1 - r
        for i in range(n):
            c = (i - (n - 1) / 2) * 20
            lo, hi = ((c - 9, -16), (c + 9, 16)) if along == "x" else ((-16, c - 9), (16, c + 9))
            det.append(box((x + lo[0], y + lo[1], z + 8 * r), (x + hi[0], y + hi[1], z + 8 * r + 8), tex))
    return P.Prefab(detail=det)


# ---------------------------------------------------------------------------
# Gameplay entities and signs
# ---------------------------------------------------------------------------

def _game(m: MapFile) -> None:
    P.merge([
        P.spawns("covenant", COV_SPAWNS, COV_EXITS), P.buy_zone(*COV_ZONE, "covenant"),
        P.spawns("wardens", WAR_SPAWNS, WAR_EXITS), P.buy_zone(*WAR_ZONE, "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"),
        P.sandbox_start((-256, 160, 0), 270), P.hints(HINTS),
    ]).place(m)


def _signs(m: MapFile) -> None:
    """Site markers, a plaque beside every way into a site, and rune strips along the ways: ember to A, ice to B."""
    warm = [(-752, 144, 112, "+x"), (-728, 384, 112, "-y"), (-624, 64, 112, "+y"), (-1264, 944, 116, "+x"),
            (-1040, 944, 116, "-x"), (-576, 800, 112, "+x"), (-448, 960, 112, "-x")]
    cold = [(768, 144, 96, "-x"), (608, 224, 96, "-y"), (840, 384, 96, "-y"), (672, 304, 96, "+x"),
            (960, 880, 112, "+x"),
            (1120, 880, 112, "-x"), (1472, -36, 104, "+x"), (1664, -36, 104, "-x"), (384, 960, 112, "+x")]
    P.merge([P.decal((x, y, z), f, RUNE, 128, 32, 3, BRONZE) for x, y, z, f in warm]
            + [P.decal((x, y, z), f, "vt_rune", 128, 32, 3, "fm_trim") for x, y, z, f in cold]).place(m)
    P.merge([
        P.floor_marker((-1216, 704, 0), "A", border=BRONZE), P.floor_marker((1280, 592, QUENCH_Z), "B", border=BRONZE),
        P.plaque((-1376, -352, LEDGE_Z + 64), "-y", "A"), P.plaque((-496, 276, 64), "+x", "A"),
        P.plaque((-976, 1024, 64), "+y", "A"),
        P.plaque((1440, -128, 64), "-y", "B"), P.plaque((528, -20, 96), "-x", "B"),
        P.plaque((1168, 1024, 64), "+y", "B"),
        P.banner((-216, -1792, 112), "+y", "covenant"), P.banner((216, -1792, 112), "+y", "covenant"),
        P.banner((-232, 1504, 112), "-y", "wardens"), P.banner((232, 1504, 112), "-y", "wardens"),
    ]).place(m)


# ---------------------------------------------------------------------------
# The Covenant's side
# ---------------------------------------------------------------------------

def _ore_gate(m: MapFile, ns: NegativeSpace) -> None:
    """The Covenant's spawn: the mountain's great gate, barred, under its winch."""
    f = P.Frame((0, -1792, 0), "+y")
    door = {"all": "ak_door"}
    det = [f.box(0, 10, -100, -2, 0, 176, door), f.box(0, 10, 2, 100, 0, 176, door)]
    for z in (24, 88, 152):
        det += [f.box(10, 13, -100, -2, z, z + 10, PLATE), f.box(10, 13, 2, 100, z, z + 10, PLATE)]
    det.append(f.box(13, 22, -92, 92, 64, 78, BEAM))                                      # the bar
    for t in (-1, 1):
        det += [f.box(0, 28, t * 104, t * 136, 0, 14, BRONZE), f.box(0, 22, t * 107, t * 133, 14, 176, COLUMN),
                f.box(0, 28, t * 104, t * 136, 176, 188, BRONZE)]
    det.append(f.box(0, 26, -140, 140, 188, 220, BIGSTONE))
    det.append(_barrel_roll("x", -84, 84, (-1752, 236), 12, BEAM))                        # the winch drum
    det += [box((x - 6, -1772, 220), (x + 6, -1732, 256), PLATE) for x in (-90, 90)]
    P.merge([
        P.Prefab(detail=det), P.decal((0, -1766, 188), "+y", RUNE, 256, 32, 2, BRONZE),
        P.chain((-60, -1752, 226), 60), P.chain((60, -1752, 226), 60),
        P.weapon_rack((-192, -1424, 0), "-y", "ak_rack"), P.weapon_rack((192, -1424, 0), "-y", "ak_rack"),
        P.shield((-40, -1424, 116), "-y", "{ef_shield", 56), P.shield((40, -1424, 116), "-y", "{ef_shield", 56),
        P.crate((272, -1736, 0), 64, 40, "fm_crate"), P.crate((272, -1744, 40), 48, 48, "fm_crate"),
        P.barrels((-280, -1480, 0), 3, sides="fm_barrel"), P.barrels((228, -1752, 0), 1, sides="fm_barrel"),
        _lantern((-160, -1600, 232), 56), _lantern((160, -1600, 232), 56),
    ]).place(m)


def _ore_yard(m: MapFile, ns: NegativeSpace) -> None:
    """A cave whose roof has fallen in: ember sky over the ore heaps and the head of the cart track."""
    parts = [
        _haunches(ns, "ore_yard", 72, ROCK, 1),
        _crag(-944, -1248, 0, 304, 74, ROCK, 1), _crag(-944, -1752, 0, 304, 92, ORE, 2),
        _crag(-384, -1256, 0, 304, 70, ROCK, 5),
        _crag(-600, -1248, 0, 304, 52, ORE, 4), _crag(-944, -1372, 0, 304, 44, ROCK, 6),
        P.boulder((-480, -1712, 0), 60, P.COVER_CROUCH, ORE, seed=2),
        P.boulder((-640, -1712, 0), 74, P.COVER_STAND, ORE, seed=3),
        P.boulder((-748, -1728, 0), 44, P.COVER_CROUCH, ROCK, seed=6),
        _track("x", -944, -440, -1512), _cart(-500, -1512), P.crate((-428, -1392, 0), 64, 40, "crate1"),
        # The hoist over the hole: two timbers, a pulley and its load.
        _detail((-880, -1548, 288), (-496, -1532, 304), BEAM), _detail((-880, -1492, 288), (-496, -1476, 304), BEAM),
        P.Prefab(detail=[_barrel_roll("y", -1532, -1492, (-664, 300), 18, BRONZE)]),
        P.chain((-664, -1512, 296), 104, "crate"),
        P.stalactites((-440, -1330, 304), ROCK, 90, 1), P.stalactites((-890, -1640, 304), ROCK, 70, 2),
        _torch((-384, -1540, 150), "-x"), P.lamp_post((-560, -1300, 0), 150, RECIPE),
        _light(-688, -1536, 470, 220, 0.5, (255, 150, 100)),
    ]
    # The broken rim of the roof hangs into the hole.
    parts += [_shard([(-816, -1664), (-776, -1610), (-816, -1550)], 304, 430),
              _shard([(-560, -1530), (-606, -1440), (-560, -1408)], 304, 440),
              _shard([(-816, -1408), (-800, -1452), (-690, -1408)], 304, 410),
              _shard([(-560, -1664), (-560, -1600), (-660, -1664)], 304, 420)]
    P.merge(parts).place(m)


def _slag_yard(m: MapFile, ns: NegativeSpace) -> None:
    """Slag from the furnaces runs down a brick chute into pots that wait on the iron floor."""
    f = P.Frame((512, -1312, 0), "-y")
    parts = [P.Prefab(detail=[
        f.prism_t([(0, 0), (72, 0), (72, 40), (0, 136)], -48, 48, {"top": EMBER, "slope": EMBER, "all": BRICK}),
        f.box(0, 88, -72, -48, 0, 152, BRICK), f.box(0, 88, 48, 72, 0, 152, BRICK),
        f.box(0, 92, -76, 76, 152, 176, BASALT), f.box(0, 64, -60, 60, 176, 240, BRICK),
        f.box(72, 88, -48, 48, 0, 40, {"top": EMBER, "all": BRICK})])]
    for x, y in ((452, -1690), (600, -1712)):
        parts.append(_slag_pot(x, y))
    parts += [
        _slag_pot(640, -1520), P.crate_stack((868, -1500, 0), "tall", "crate1"),
        _pipe("x", 384, 912, (-1744, 160), 11), _pipe("x", 384, 912, (-1740, 196), 14, IRON),
        P.hanging((912, -1420, 104), "-x", "ef_rack", 112), P.barrels((416, -1380, 0), 2, sides="fm_barrel"),
        _lantern((720, -1600, 240), 56),
        _light(512, -1420, 96, 230, 0.55, L.EMBER, L.STYLE_PULSE),
        _sound(512, -1400, 60, "world/lava_loop"),
    ]
    P.merge(parts).place(m)


def _slag_pot(x, y) -> P.Prefab:
    """A slag pot on its bogie, 40 to its glowing top (crouch cover)."""
    det = [box((x - 26, y - 26, 0), (x + 26, y + 26, 10), PLATE), _drum(x, y, 10, 34, 22, 32, IRON),
           _drum(x, y, 34, 40, 35, 35, BRONZE)]
    return P.Prefab(detail=det, ghost=[_drum(x, y, 40, 41, 29, 29, FIRE)]) + _core(x, y, 172, 260)


def _crucible(x, y, z, beam, along="x") -> P.Prefab:
    """A crucible of molten metal: its bottom at z, two chains (side by side ``along``) up to the beam's underside."""
    dx, dy = (1, 0) if along == "x" else (0, 1)
    det = [_drum(x, y, z, z + 54, 26, 38, IRON), _drum(x, y, z + 24, z + 32, 36, 36, BRONZE),
           _drum(x, y, z + 54, z + 66, 41, 41, BRONZE),
           box((x - 44 * dx - 4 * dy, y - 44 * dy - 4 * dx, z + 66),
               (x + 44 * dx + 4 * dy, y + 44 * dy + 4 * dx, z + 76), PLATE)]
    return P.merge([P.Prefab(detail=det, ghost=[_drum(x, y, z + 66, z + 68, 34, 34, FIRE)]), _core(x, y, beam - 10)]
                   + [P.chain((x + 18 * o * dx, y + 18 * o * dy, beam), beam - z - 74) for o in (-1, 1)])


def _crusher(m: MapFile, ns: NegativeSpace) -> None:
    """The ore crusher: two toothed rolls under a hopper, a gear on each axle."""
    x0, x1, y0, y1 = -640, -448, -1040, -912
    yc = (y0 + y1) // 2
    det = [box((x0, y0, 40), (x0 + 20, y1, 140), IRON), box((x1 - 20, y0, 40), (x1, y1, 140), IRON),
           box((x0 + 20, yc - 6, 40), (x1 - 20, yc + 6, 150), ORE)]
    for y in (yc - 32, yc + 32):
        det.append(_barrel_roll("x", x0 + 20, x1 - 20, (y, 92), 24, PLATE, 8))
        for i in range(5):
            x = x0 + 34 + 31 * i
            det.append(_barrel_roll("x", x - 5, x + 5, (y, 92), 31, BRONZE, 6))
    lo = [(x0 + 16, y0 + 12, 140), (x1 - 16, y0 + 12, 140), (x1 - 16, y1 - 12, 140), (x0 + 16, y1 - 12, 140)]
    hi = [(x0 - 24, y0 - 24, 236), (x1 + 24, y0 - 24, 236), (x1 + 24, y1 + 24, 236), (x0 - 24, y1 + 24, 236)]
    det += [P.solid_between(lo, hi, TIMBER), box((x0 - 28, y0 - 28, 236), (x1 + 28, y1 + 28, 272), {"all": BRONZE})]
    P.merge([
        P.Prefab(detail=det), _world((x0, y0, 0), (x1, y1, 40), {"top": ORE, "all": BIGSTONE}),
        _wheel("x", x1 + 2, x1 + 12, (yc - 32, 104), 40, 10, 4, 12, BRONZE, PLATE),
        _wheel("x", x0 - 12, x0 - 2, (yc + 32, 104), 40, 10, 4, 12, BRONZE, PLATE),
        _detail((-880, -880, 0), (-816, -752, 40), {"top": ORE, "all": TIMBER}),
        _cart(-256, -1060, facing="+y"), P.crate_stack((-208, -1112, 0), "low", "fm_crate"),
        P.boulder((-420, -792, 0), 40, P.COVER_CROUCH, ORE, seed=4),
        P.hanging((-528, -736, 104), "-y", "ef_rack", 112), P.hanging((-380, -1152, 100), "+y", "ef_banner", 128),
        _torch((-896, -860, 170), "+x"), _torch((-560, -1152, 170), "+y"),
        _torch((-160, -1000, 170), "-x"), P.cobweb((-160, -736, 272), "-x", 56),
        P.barrels((-24, -872, 0), 2, sides="fm_barrel"), _lantern((-24, -824, 160), 36),
        _bars(40, -776, 0, 3, PLATE), _sound(-544, -976, 120, "world/forge_loop", 0.35, 448),
    ]).place(m)


def _press(m: MapFile, ns: NegativeSpace) -> None:
    """The drop press: a ram between two iron posts over a glowing billet, and the smiths' benches."""
    x0, x1, y0, y1 = 240, 368, -976, -864
    xc, yc = (x0 + x1) // 2, (y0 + y1) // 2
    det = [box((x0, y0 + 8, 40), (x0 + 24, y1 - 8, 212), IRON), box((x1 - 24, y0 + 8, 40), (x1, y1 - 8, 212), IRON),
           box((x0 - 8, y0, 212), (x1 + 8, y1, 236), BRONZE), box((x0 + 24, yc - 4, 40), (x1 - 24, yc + 4, 212), PLATE),
           box((x0 + 28, y0 + 12, 40), (x1 - 28, y1 - 12, 56), PLATE),
           box((x0 + 26, y0 + 14, 108), (x1 - 26, y1 - 14, 164), PLATE),
           box((x0 + 26, y0 + 10, 104), (x1 - 26, y1 - 10, 112), BRONZE),
           _drum(xc, yc, 164, 212, 16, 16, BRONZE, 8), _drum(xc, yc, 236, 256, 26, 26, PLATE, 8)]
    P.merge([
        P.Prefab(detail=det), _world((x0, y0, 0), (x1, y1, 40), {"top": IRON, "all": BIGSTONE}),
        _hot((x0 + 40, y0 + 20, 56), (x1 - 40, y1 - 20, 68)), _light(xc, y0 - 32, 84, 190, 0.7, L.EMBER),
        _light(xc, y1 + 32, 84, 190, 0.7, L.EMBER),
        P.table((560, -752, 0), "+x", 128, 48), P.anvil((480, -920, 0), "+y"), P.anvil((560, -1040, 0), "-x"),
        _bars(384, -1116, 0, 5, PLATE), P.crate_stack((152, -1112, 0), "tall", "crate1"),
        P.weapon_rack((512, -1152, 0), "+y", "ef_rack"), P.hanging((400, -704, 112), "-y", "ef_king", 128),
        P.shield((336, -704, 128), "-y", "{ef_shield", 64), P.shield((464, -704, 128), "-y", "{ef_shield", 64),
        P.chandelier((536, -920, 256), 72, 40, RECIPE), _torch((112, -1010, 170), "+x"),
        _torch((864, -920, 200), "-x"), _sound(xc, yc, 100, "world/forge_loop", 0.4, 448),
    ]).place(m)


# ---------------------------------------------------------------------------
# A main: the mine
# ---------------------------------------------------------------------------

def _mine(m: MapFile, ns: NegativeSpace) -> None:
    """The minehead (a winding frame over its shaft, crystals), the cart track, the drift up to the ledge."""
    x, y = -1530, -1530
    legs = [[(x + sx * 56 + dx, y + sy * 56 + dy, 40) for dx, dy in ((-7, -7), (7, -7), (7, 7), (-7, 7))] for sx, sy in
            ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    tops = [[(x + sx * 20 + dx, y + sy * 20 + dy, 212) for dx, dy in ((-7, -7), (7, -7), (7, 7), (-7, 7))] for sx, sy in
            ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    det = [P.solid_between(a, b, BEAM) for a, b in zip(legs, tops)]
    det += [box((x - 36, y - 36, 40), (x + 36, y + 36, 42), {"top": "{ef_grate", "all": PLATE}),
            box((x - 34, y - 34, 212), (x + 34, y + 34, 224), BEAM)]
    parts = [
        P.Prefab(detail=det), _world((x - 72, y - 72, 0), (x + 72, y + 72, 40), {"top": PLANK, "all": BEAM}),
        _wheel("y", y - 6, y + 6, (x, 232), 34, 8, 4, 0, BEAM), P.chain((x, y, 212), 168),
        _light(x, y, 100, 170, 0.8, (110, 210, 230), L.STYLE_PULSE),
        _haunches(ns, "minehead", 84, ORE, 3), _haunches(ns, "drift", 40, ROCK, 2), _haunches(ns, "adit", 34, ROCK, 4),
        _crag(-1664, -1216, 0, 288, 96, ORE, 3), _crag(-1664, -1760, 0, 288, 110, ROCK, 1),
        _crag(-1216, -1760, 0, 288, 96, ORE, 5),
        _crag(-1664, -1380, 0, 288, 48, ROCK, 6), _crag(-1440, -1760, 0, 288, 56, ROCK, 2),
        P.crystals((-1580, -1650, 0), "ef_crystal", 1.35, colour=(90, 200, 230), seed=1),
        P.crystals((-1600, -1290, 0), "ef_crystal", 0.55, colour=None, seed=2),
        P.crystals((-1360, -1730, 288), "ef_crystal", 0.8, True, (90, 200, 230), seed=3),
        P.stalactites((-1440, -1400, 288), ROCK, 100, 2), P.stalactites((-1290, -1640, 288), ORE, 80, 4),
        P.stalactites((-1600, -1460, 288), ROCK, 90, 5),
        _track("x", -1300, -944, -1512), _track("y", -1476, -932, -1296), _cart(-1296, -1440, 0, "+y"),
        P.Prefab(ghost=[_drum(-1296, -1512, 0, 3, 44, 44, {"top": IRON, "all": BRONZE}, 16)]),
        P.crate_stack((-1500, -1262, 0), "low", "crate1"),
    ]
    parts += [_timber_frame(ns, "adit", "x", c) for c in (-1200, -1080, -960)]
    parts += [_timber_frame(ns, "drift", "y", c) for c in (-1200, -940)]
    parts += [_timber_frame(ns, "timber_cut", "x", c) for c in (-1130, -1000, -912)]
    parts += [_world((-1376, -928 + 24 * i, 0), (-1184, -832, 16 * (i + 1)), PLANK) for i in range(4)]
    parts += [_lantern((a, b, z), d) for a, b, z, d in
              ((-1080, -1470, 158, 30), (-1280, -1060, 224, 60), (-1060, -1040, 160, 34))]
    P.merge(parts).place(m)


def _shoring(m: MapFile, ns: NegativeSpace) -> None:
    """The last chamber of the mine, on the ledge: cribbed timber, crystals, and the mouth over the anvil hall."""
    z = LEDGE_Z
    crib = []
    for i in range(16):
        lo, hi = z + 16 * i, z + 16 * i + 16
        if i % 2:
            crib += [box((-1460 + a, -616, lo), (-1444 + a, -552, hi), BEAM) for a in (0, 48)]
        else:
            crib += [box((-1460, -616 + a, lo), (-1396, -600 + a, hi), BEAM) for a in (0, 48)]
    parts = [
        P.Prefab(detail=crib), _world((-1458, -614, z), (-1398, -554, 320), ROCK), _haunches(ns, "shoring", 80, ORE, 5),
        _haunches(ns, "a_main", 44, ROCK, 1),
        _crag(-1664, -832, z, 320, 100, ORE, 4), _crag(-1120, -832, z, 320, 80, ROCK, 2),
        _crag(-1120, -352, z, 320, 104, ORE, 6),
        _crag(-1664, -540, z, 320, 50, ROCK, 3), _crag(-1330, -352, z, 320, 44, ROCK, 1),
        P.crystals((-1216, -440, z), "ef_crystal", 1.35, colour=(90, 200, 230), seed=4),
        P.crystals((-1560, -780, z), "ef_crystal", 0.55, colour=None, seed=5),
        P.crystals((-1230, -640, 320), "ef_crystal", 0.9, True, (90, 200, 230), seed=6),
        P.stalactites((-1500, -700, 320), ROCK, 110, 1), P.stalactites((-1340, -440, 320), ORE, 90, 3),
        _detail((-1180, -760, z), (-1120, -600, z + 40), {"top": PLANK, "all": BEAM}), _cart(-1568, -600, z, "+y"),
        _lantern((-1300, -720, 320), 100), _lantern((-1536, -440, 320), 100),
        _lantern((-1536, -120, 256), 56), P.cobweb((-1120, -600, 320), "-x", 64),
    ]
    parts += [_timber_frame(ns, "a_main", "y", c) for c in (-336, -190, -44, 80)]
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# Mid: the foundry
# ---------------------------------------------------------------------------

def _furnace(m: MapFile, ns: NegativeSpace) -> None:
    """The blast furnace: a brick tower between four hot-blast stoves, glowing mouths north and south, a tap each
    side that pours into the channel, and a chimney that stands free in the smoke shaft."""
    cx, cy = FURNACE
    det = [_drum(cx, cy, LAVA_FLOOR, 24, 170, 170, BASALT, 16), _drum(cx, cy, 24, 200, 162, 150, BRICK, 16),
           _drum(cx, cy, 120, 134, 164, 164, BRONZE, 16), _drum(cx, cy, 200, 216, 160, 160, BRONZE, 16),
           _drum(cx, cy, 216, 336, 150, 108, IRON, 16), _drum(cx, cy, 336, 352, 116, 116, BRONZE, 16),
           _drum(cx, cy, 352, 500, 100, 84, BRICK, 16),
           _drum(cx, cy, 500, 516, 94, 94, {"top": EMBER, "all": BRONZE}, 16)]
    parts = [P.Prefab(detail=det), _pipe("y", cy + 120, 352, (cx, 300), 20, IRON)]
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = cx + sx * 166, cy + sy * 138
            parts.append(P.Prefab(detail=[
                _drum(x, y, LAVA_FLOOR, 16, 60, 60, BASALT), _drum(x, y, 16, 196, 54, 54, IRON),
                _drum(x, y, 92, 102, 57, 57, BRONZE), _drum(x, y, 196, 208, 58, 58, BRONZE),
                _drum(x, y, 208, 240, 52, 34, PLATE), _drum(x, y, 240, 252, 34, 10, PLATE)]))
        # The tap: a stone spout and the metal that falls from it.
        lip = cx + sx * 190
        parts += [P.Prefab(detail=[box((min(cx + sx * 150, lip), cy - 22, 28), (max(cx + sx * 150, lip), cy + 22, 40),
                                       BASALT),
                                   box((min(cx + sx * 150, lip), cy - 14, 40), (max(cx + sx * 150, lip), cy + 14, 43),
                                       EMBER)],
                           world=[box((min(lip, lip + sx * 8), cy - 14, LAVA_TOP),
                                      (max(lip, lip + sx * 8), cy + 14, 43), "*ef_lava")]),
                  _light(cx + sx * 230, cy, 40, 230, 0.6, L.EMBER), _core(cx + sx * 206, cy, -10)]
    for facing in ("+y", "-y"):
        f = P.Frame((cx, cy, 0), facing)
        parts.append(P.Prefab(detail=[
            f.box(140, 182, -58, -36, 0, 112, BASALT), f.box(140, 182, 36, 58, 0, 112, BASALT),
            f.box(140, 186, -62, 62, 112, 136, BIGSTONE), f.box(140, 156, -36, 36, 0, 112, EMBER),
            f.box(158, 182, -36, 36, 0, 12, {"top": EMBER, "all": BASALT})]))
        bars = [f.box(172, 175, t - 2, t + 2, 12, 112, PLATE)
                for t in (-24, -8, 8, 24)] + [f.box(156, 157, -36, 36, 12, 112, FIRE)]
        x, y, z = f.pt(236, 0, 72)
        parts += [P.Prefab(ghost=bars), _light(x, y, z, 210, 0.5, L.EMBER, L.STYLE_TORCH), _core(*f.pt(190, 0, 64)),
                  P.decal(f.pt(186, 0, 112), facing, RUNE, 96, 24, 2, BRONZE, 0.75)]
    parts += [_sound(cx, cy + 180, 60, "world/forge_loop", 0.7, 768), _light(cx, -310, 470, 230, 0.45, (255, 170, 120)),
              _light(cx, 150, 470, 230, 0.45, (255, 170, 120))]
    P.merge(parts).place(m)


def _foundry(m: MapFile, ns: NegativeSpace) -> None:
    """The casting floor: the lava channel, its two bridges, the crane and its crucible, moulds and pig iron."""
    y0, y1 = CHANNEL_Y
    parts = [P.lava_pool((a, y0, LAVA_FLOOR), (b, y1, LAVA_TOP), recipe=RECIPE) for a, b in ((-496, -112), (208, 528))]
    for a, b in (BRIDGE_W, BRIDGE_E):
        parts += [_world((a, y0, -12), (b, y1, 0), {"top": TREAD, "all": IRON}),
                  _detail((a, y0, -28), (a + 12, y1, -12), BRONZE), _detail((b - 12, y0, -28), (b, y1, -12), BRONZE)]
    rails = [((x, y0), (x, y1)) for x in (BRIDGE_W[0] + 4, BRIDGE_W[1] - 4, BRIDGE_E[0] + 4, BRIDGE_E[1] - 4)]
    rails += [((a, y), (b, y)) for y in (y0 - 4, y1 + 4) for a, b in ((BRIDGE_E[1], 528),)]
    parts += [P.railing((*a, 0), (*b, 0), texture=PLATE) for a, b in rails]
    # The signature jump: 220 over the lava along the west wall, straight into the anvil run.
    parts.append(P.skill_gap((-424, y0, 0), "+y", 220, 128, body=BASALT))
    # The crane: two runway beams, a bridge over the channel, the crucible on its chains.
    parts += [_detail((-496, -560, 300), (-476, 336, 324), PLATE), _detail((-196, -560, 300), (-176, 336, 324), PLATE),
              _detail((-496, -96, 324), (-176, -68, 348), BRONZE), _detail((-446, -106, 304), (-402, -58, 324), PLATE),
              _crucible(-424, -82, 160, 306), _core(-424, -82, 0), _core(464, -82, 0)]
    # Cover: the mould rack at the bridge's north head, a mould bed, pig iron, a ladle.
    parts += [_ingot_rack(-200, 76), _mould_bed(-404, 296), _mould_bed(48, 176, 56),
              _bars(-456, -440, 0, 5, PLATE, "y"), _bars(-456, -330, 0, 5, PLATE, "y"),
              _hopper(-226, -424), _slag_pot(-60, -420), _bars(80, -380, 0, 5, PLATE),
              P.crate_stack((480, -536, 0), "tall", "crate1"),
              P.barrels((420, -548, 0), 2, sides="fm_barrel")]
    parts += [P.hanging((-32, -576, 112), "+y", "ef_king", 160), P.hanging((-440, -576, 112), "+y", "ef_banner", 144),
              P.hanging((360, -576, 112), "+y", "ef_banner", 144), P.hanging((-496, -330, 112), "+x", "ef_banner", 144),
              _chamfer(ns, "foundry", "-x+y", 88, BRONZE), _torch((-496, -480, 176), "+x"),
              _torch((-200, 352, 176), "-y"), _torch((440, -576, 176), "+y"),
              _sound(-300, -82, 0, "world/lava_loop"), _sound(400, -82, 0, "world/lava_loop")]
    P.merge(parts).place(m)


def _mould_bed(x, y, half=80) -> P.Prefab:
    """A sand bed with ingots cooling in it: crouch cover."""
    det = [box((x - half, y - 24, 0), (x + half, y + 24, 36), {"top": "dirt1", "all": TIMBER})]
    n = int(half // 20)
    return P.merge([P.Prefab(detail=det), _core(x, y, 172, 260)]
                   + [_hot((x + (i - (n - 1) / 2) * 36 - 11, y - 16, 36), (x + (i - (n - 1) / 2) * 36 + 11, y + 16, 39))
                                            for i in range(n)])


def _hopper(x, y) -> P.Prefab:
    """A coke hopper on legs of plate, 96 to its rim: standing cover before the west bridge."""
    lo = [(x + a * 22, y + b * 18, 24) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    hi = [(x + a * 36, y + b * 28, 88) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    return P.Prefab(world=[box((x - 24, y - 20, 0), (x + 24, y + 20, 24), PLATE)],
                    detail=[P.solid_between(lo, hi, IRON),
                            box((x - 40, y - 32, 88), (x + 40, y + 32, 96), {"top": ORE, "all": BRONZE})])


def _ingot_rack(x, y) -> P.Prefab:
    """A shelf wagon of fresh ingots, 96 tall: standing cover at the head of the west bridge."""
    parts = [_world((x - 36, y - 34, 0), (x + 36, y + 34, 96), IRON),
             P.Prefab(detail=[box((x - 48, y - 38, z), (x + 48, y + 38, z + 6), PLATE) for z in (6, 36, 66, 90)])]
    parts += [_hot((x + sx * 41 - 5, y + dy - 9, z), (x + sx * 41 + 5, y + dy + 9, z + 9)) for sx in (-1, 1)
              for z in (12, 42, 72)
              for dy in (-22, 0, 22)]
    return P.merge(parts) + _core(x, y, 172, 260)


def _crane_walk(m: MapFile, ns: NegativeSpace) -> None:
    """The high way through mid: up from the press hall, along the east wall, down a walled stair in the north."""
    x0, x1 = DECK_X
    z = CRANE_Z
    skill = {"-y": SKILL, "-x": SKILL, "all": IRON}
    parts = [
        _world((x0, -480, z - 12), (x1, 352, z), {"top": TREAD, "all": IRON}),
        _detail((x0, -480, z - 24), (x0 + 10, 256, z - 12), BRONZE),
        P.stair_flight((768, -944, 0), "+y", 128, z, IRON, walls=BIGSTONE),
        P.stair_flight((176, 304, 0), "+x", 96, z, IRON),
        # The stair's wall: from the steps nobody looks down into the south half.
        _world((176, 240, 0), (x0, 256, 352), {"-y": BRICK, "all": BRICK}),
        _detail((168, 236, 0), (184, 260, 352), COLUMN),
        _detail((176, 236, 136), (x0, 240, 152), BRONZE),
        P.railing((x0 + 4, -480, z), (x0 + 4, -400, z), texture=PLATE),
        P.railing((x0 + 4, -272, z), (x0 + 4, 240, z), texture=PLATE),
        _corbels([(x1, y) for y in range(-440, 340, 128) if not 40 < y < 240], "-x", z - 12),
        # Pig-iron steps up to the walk: 56, 112 and the deck, each a crouch-jump.
        _world((368, -400, 0), (x0, -336, 56), skill), _world((368, -336, 0), (x0, -272, 112), skill),
        _torch((832, -520, z + 104), "-x"), _torch((528, -200, z + 104), "-x"),
        _torch((528, 180, z + 104), "-x"), _pipe("y", -704, -352, (846 - 28, z + 150), 10),
        P.weapon_rack((640, -352, z), "-y", "ef_rack", 112), _lantern((300, 304, 352), 60),
        _lantern((472, 304, 352), 60),
    ]
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# Nexus A: the anvil hall
# ---------------------------------------------------------------------------

def _anvil_hall(m: MapFile, ns: NegativeSpace) -> None:
    """The hall round the anvil: the mine's steps, four columns, the great hearth, the bellows platform, the king."""
    parts = [_world((-1632, 96, 0), (-1344 - 24 * i, 288 - 24 * i, 16 * (i + 1)), {"top": HEX, "all": BIGSTONE})
             for i in range(4)]
    parts += [P.column((x, y), 24, 0, 352, COLUMN, BRONZE) for x in (-1424, -976) for y in (336, 640)]
    parts += [_detail((x - 14, 96, 324), (x + 14, 864, 352), COLUMN) for x in (-1424, -976)]
    parts += [_detail((-1632, y - 14, 320), (-832, y + 14, 352), COLUMN) for y in (336, 640)]
    parts += [_chamfer(ns, "anvil_hall", "+x+y", 120, BRONZE), _chamfer(ns, "anvil_hall", "+x-y", 96, BRONZE)]
    # The great hearth on the east wall.
    f = P.Frame((-832, 584, 0), "-x")
    parts.append(P.Prefab(detail=[
        f.box(0, 96, -96, -72, 0, 128, BIGSTONE),
        f.box(0, 96, 72, 96, 0, 128, BIGSTONE), f.box(0, 104, -104, 104, 128, 148, BRONZE),
        f.box(0, 4, -72, 72, 40, 128, EMBER), f.prism_t([(0, 148), (96, 148), (44, 300), (0, 300)], -80, 80, BRICK),
        f.box(0, 44, -60, 60, 300, 352, BRICK)], world=[f.box(0, 88, -72, 72, 0, 40, {"top": EMBER, "all": BRICK})]))
    parts.append(P.Prefab(entities=[P.flame(f.pt(d, t, 38), h) for d, t, h in (
        (30, -46, 58), (36, -12, 88), (30, 22, 76), (34, 52, 60), (62, -30, 40), (66, 6, 50), (62, 38, 42))]))
    parts += [_core(*f.pt(60, 0, 122), 380), _light(*f.pt(120, 0, 80), 170, 0.5, L.EMBER, L.STYLE_TORCH),
              _sound(*f.pt(60, 0, 60), "world/fire_loop", 0.6)]
    # The bellows platform: 128 high, the walk is its stair, the shortcut a fireball jump at its lip.
    parts += [_world((-1632, 736, 0), (-1488, 864, 128), {"+x": SKILL, "top": TIMBER, "all": BIGSTONE}),
              P.stair_flight((-1584, 544, 0), "+y", 96, 128, HEX, walls=BIGSTONE),
              _giant_bellows((-1600, 850, 128), "+x", 88, 48, 72)]
    # The king in his niche.
    parts += [P.arch((-1656, 448, 0), "y", 192, 152, 256, 48, wall=BIGSTONE, trim=COLUMN),
              _world((-1722, 400, 0), (-1640, 496, 40), {"top": HEX, "all": BASALT}),
              P.statue((-1684, 448, 0), "+x", "king", COLUMN, BRONZE, scale=1.6),
              _light(-1610, 448, 200, 300, 0.7, L.WARM), P.decal((-1640, 448, 6), "+x", RUNE, 96, 24, 2, BRONZE, 0.75)]
    # Cover: a tall crate and ingots by the ways in; the smiths' tools.
    parts += [P.crate_stack((-1340, 812, 0), "tall", "crate1"), _bars(-1080, 236, 0, 5, PLATE),
              P.anvil((-1130, 772, 0), "+x"),
              P.weapon_rack((-1500 + 60, 864, 0), "-y", "ef_rack", 112), _brazier((-1290, 140, 0)),
              P.chandelier((-1290, 640, 352), 112, 44, RECIPE), P.chandelier((-1130, 200, 352), 112, 44, RECIPE)]
    P.merge(parts).place(m)
    L.site_light(m, (ANVIL[0], ANVIL[1] + 200, 0), "A", RECIPE)
    L.site_light(m, (ANVIL[0], ANVIL[1] - 200, 0), "A", RECIPE)


def _great_anvil(m: MapFile, ns: NegativeSpace) -> None:
    """The landmark of Nexus A: an anvil as long as a cart on an eight-sided dais, and the hammer that hangs over it."""
    x, y = ANVIL
    det = [_drum(x, y, 0, 12, 188, 188, {"top": HEX, "all": BRONZE}, 8),
           _drum(x, y, 12, 24, 156, 156, {"top": FLAG, "all": COLUMN}, 8),
           _drum(x, y, 24, 36, 124, 124, {"top": HEX, "all": BRONZE}, 8)]

    def slab(hx0, hy0, z0, hx1, hy1, z1, tex, dx=0.0):
        det.append(P.solid_between([(x + a * hx0, y + b * hy0, z0) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))],
                                   [(x + dx + a * hx1, y + b * hy1, z1) for a,
                                    b in ((-1, -1), (1, -1), (1, 1), (-1, 1))], tex))

    slab(72, 44, 36, 72, 44, 48, IRON)                  # foot, waist, body, face
    slab(68, 40, 48, 36, 26, 76, IRON)
    slab(36, 26, 76, 66, 36, 100, IRON)
    slab(72, 38, 100, 72, 38, 134, PLATE)
    slab(76, 40, 134, 76, 40, 140, BRONZE)
    det += [P.solid_between([(x + 72, y - 30, 106), (x + 72, y + 30, 106), (x + 72, y + 30, 136),
                             (x + 72, y - 30, 136)],
                            [(x + 128, y - 5, 126), (x + 128, y + 5, 126), (x + 128, y + 5, 136),
                             (x + 128, y - 5, 136)], PLATE),
            box((x - 100, y - 30, 112), (x - 72, y + 30, 136), PLATE)]
    # The hammer: a head as big as a man, banded, on a shaft that goes up through the ceiling.
    det += [box((x - 34, y - 58, 206), (x + 34, y + 58, 262), IRON),
            box((x - 37, y - 61, 214), (x + 37, y - 46, 254), BRONZE),
            box((x - 37, y + 46, 214), (x + 37, y + 61, 254), BRONZE),
            box((x - 13, y - 13, 262), (x + 13, y + 13, 352), TIMBER),
            box((x - 40, y - 40, 336), (x + 40, y + 40, 352), BRONZE)]
    P.merge([P.Prefab(detail=det), _hot((x - 30, y - 12, 140), (x + 34, y + 12, 148)), P.chain((x, y - 50, 352), 90),
             P.chain((x, y + 50, 352), 90),
             _light(x, y - 90, 176, 200, 0.6, L.EMBER), _light(x, y + 90, 176, 200, 0.6, L.EMBER)]).place(m)


def _giant_bellows(floor, facing, length, half, height) -> P.Prefab:
    """A smith's bellows: two boards hinged at the nozzle (toward ``facing``), leather folds between them."""
    f = P.Frame(floor, facing)
    hinge = length * 0.18
    det = []

    def leaf(a, b, hw, tex):
        """The wedge between two boards' heights at the back; all meet at the hinge."""
        lo, hi = 18 + (a - 18) * hinge / length, 18 + (b - 18) * hinge / length
        det.append(f.prism_t([(length - hinge, lo), (0, a), (0, b), (length - hinge, hi + 2)], -hw, hw, tex))

    folds = 5
    step = (height - 14) / folds
    leaf(0, 7, half, TIMBER)
    for i in range(folds):
        leaf(7 + step * i, 7 + step * i + step, half - (4 if i % 2 else 10), "vt_carpet")
    leaf(height - 7, height, half, TIMBER)
    det += [f.box(length - hinge, length + 10, -9, 9, 10, 26, BRONZE),
            f.box(-6, 0, -5, 5, height - 7, height + 16, BRONZE)]
    return P.Prefab(detail=det)


# ---------------------------------------------------------------------------
# Nexus B: the quench pools
# ---------------------------------------------------------------------------

def _quench(m: MapFile, ns: NegativeSpace) -> None:
    """The sunken pools: steps from three sides, four columns, water that storm spells electrify, crystals."""
    q = QUENCH_Z
    step = {"top": "fm_slate", "all": "fm_trim"}
    parts = [_world((944, 224, q), (1040 - 24 * i, 384, q + 16 * (i + 1)), step) for i in range(4)]
    parts += [_world((960, 640 + 24 * i, q), (1120, 736, q + 16 * (i + 1)), step) for i in range(4)]
    parts += [_world((1472, 64, q), (1664, 160 - 24 * i, q + 16 * (i + 1)), step) for i in range(4)]
    parts += [P.column((x, y), 24, q, 208, "fm_column", "fm_trim") for x,
              y in ((1120, 232), (1456, 272), (1120, 560), (1440, 520))]
    parts += [P.water_pool((1440, 560, q - 16), (1648, 720, q), "*water1", (110, 200, 235)),
              _chamfer(ns, "quench", "-x-y", 96, "fm_trim"), _sound(1540, 640, q, "world/water_loop", 0.5)]
    # Ice-blue runes round the walls, crystals on the floor and under the vault.
    parts += [P.decal((x, y, z), f, "vt_rune", 128, 32, 3, "fm_trim") for x, y, z, f in
              ((1664, 198, 60, "-x"), (1664, 400, 72, "-x"), (1272, 736, 48, "-y"), (1110, 64, 48, "+y"),
               (1324, 64, 48, "+y"), (944, 520, 48, "+x"))]
    parts += [P.crystals((1622, 600, q), "ef_crystal", 0.9, colour=(90, 190, 240), seed=2),
              P.crystals((1622, 208, q), "ef_crystal", 0.55, colour=(90, 190, 240), seed=5),
              P.crystals((1010, 130, q), "ef_crystal", 1.0, colour=(90, 190, 240), seed=1),
              P.crystals((1560, 330, 208), "ef_crystal", 0.9, True, (110, 190, 250), seed=7),
              P.crystals((1030, 480, 208), "ef_crystal", 0.9, True, (110, 190, 250), seed=8)]
    parts += [P.vault_ribs((944, 64, q), (1664, 736, 208), "y", 224, 20, 56, 20, "fm_column")]
    P.merge(parts).place(m)
    L.site_light(m, (1280, 300, q), "B", RECIPE, 200)
    L.site_light(m, (1300, 640, q), "B", RECIPE, 200)


def _quench_works(m: MapFile, ns: NegativeSpace) -> None:
    """What the pools are for: the great vat with a blade steaming over it, pipes, tanks and barrels."""
    q = QUENCH_Z
    x, y = VAT
    det = [_drum(x, y, q + 84, q + 96, 90, 90, {"top": "fm_trim", "all": BRONZE}, 16),
           _drum(x, y, q + 14, q + 24, 84, 84, BRONZE, 16), _drum(x, y, q + 56, q + 66, 87, 87, BRONZE, 16),
           _drum(x, y, q + 96, q + 97, 76, 76, {"top": "fm_ice", "all": BRONZE}, 16),
           # The blade on its hooks, still glowing at the point.
           box((x - 6, y - 14, 66), (x + 6, y + 14, 150), PLATE),
           box((x - 8, y - 34, 150), (x + 8, y + 34, 158), BRONZE), box((x - 6, y - 6, 158), (x + 6, y + 6, 180), BEAM)]
    parts = [P.Prefab(world=[_drum(x, y, q, q + 84, 82, 86, "fm_barrel", 16)], detail=det),
             _hot((x - 5, y - 13, 44), (x + 5, y + 13, 66)), P.chain((x, y - 28, 208), 50),
             P.chain((x, y + 28, 208), 50),
             _light(x - 48, y, 56, 130, 0.8, (150, 215, 255)), _light(x + 48, y, 56, 130, 0.8, (150, 215, 255))]
    # Pipes along the north and east walls, a spout into the basin.
    parts += [_pipe("x", 1130, 1664, (716, 150), 14, PLATE, "fm_trim"),
              _pipe("x", 1130, 1664, (722, 112), 9, BRONZE, "fm_trim"),
              _pipe("y", 160, 736, (1648, 150), 12, PLATE, "fm_trim"),
              P.Prefab(detail=[box((1530, 690, 20), (1558, 736, 44), "fm_trim")],
                       world=[box((1536, 684, q), (1552, 690, 40), "*water1")])]
    parts += [_world((1388, 88, q), (1444, 192, q + 84), "fm_bigstone"),
              _detail((1384, 84, q + 84), (1448, 196, q + 96), {"top": "fm_ice", "all": "fm_trim"}),
              _detail((1140, 660, q), (1236, 708, q + 40), {"top": "fm_ice", "all": IRON}),
              P.crate((1070, 470, q), 56, 40, "fm_crate"), P.crate_stack((984, 588, q), "tall", "fm_crate"),
              P.barrels((1560, 460, q), 3, sides="fm_barrel"),
              P.weapon_rack((1664, 400, q), "-x", "ak_rack", 112), _lantern((832, 304, 144), 28, L.COOL),
              _lantern((620, 144, 144), 28, L.COOL), _lantern((1040, 880, 176), 40, L.COOL)]
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# B main: the slag causeway
# ---------------------------------------------------------------------------

def _causeway(m: MapFile, ns: NegativeSpace) -> None:
    """The long hall beside the slag trench, under a smoke shaft: the stack in its middle, pipes, a ladle."""
    parts = [P.lava_pool((1600, -1152, LAVA_FLOOR), (1696, -448, -16), recipe=RECIPE),
             P.low_wall((1592, -1152, 0), (1592, -1024, 0), P.COVER_CROUCH, 16, BIGSTONE, BRONZE),
             P.low_wall((1592, -672, 0), (1592, -544, 0), P.COVER_CROUCH, 16, BIGSTONE, BRONZE),
             P.railing((1592, -1024, 0), (1592, -672, 0), texture=PLATE),
             P.railing((1592, -544, 0), (1592, -448, 0), texture=PLATE)]
    x, y = 1424, -792
    stack = [_drum(x, y, 24, 270, 58, 50, BRICK), _drum(x, y, 104, 116, 60, 60, BRONZE),
             _drum(x, y, 270, 336, 56, 72, BRONZE)]
    parts.append(P.Prefab(world=[_drum(x, y, 0, 24, 68, 68, BASALT)], detail=stack))
    parts += [_hot((x + dx - 9, y - 17, 35), (x + dx + 9, y + 17, 83)) for dx in (-57, 57)]                # its grates
    parts += [_light(x - 100, y, 60, 180, 0.8, L.EMBER)]
    parts += [P.buttress((1280, yy, 0), "+x", 56, 300, 40, BIGSTONE) for yy in (-1120, -952, -624, -464)]
    parts += [_pipe("y", -1216, -384, (1296, 180), 12, PLATE), _pipe("y", -1216, -384, (1292, 214), 8, BRONZE)]
    parts += [_detail((1632, -1216, 296), (1652, -384, 320), PLATE), _crucible(1642, -560, 150, 296, "y")]
    parts += [_light(1648, yy, 28, 210, 0.8, L.EMBER) for yy in (-1090, -930, -770, -610, -490)]
    parts += [_light(1536, -560, 480, 240, 0.45, (255, 160, 110)),
              P.crate_stack((1548, -1060, 0), "tall", "crate1"), _bars(1530, -480, 0, 5, PLATE), _slag_pot(1510, -600),
              _torch((1280, -1036, 160), "+x"), _torch((1280, -544, 160), "+x"),
              _sound(1640, -800, 0, "world/lava_loop", 0.5, 640)]
    # The valve window: a 56 sill from the trench side, straight to the head of the quench stair.
    parts += [_detail((1504, -392, 48), (1632, -384, 56), SKILL), _detail((1504, -388, 0), (1632, -384, 48), SKILL),
              _detail((1496, -388, 184), (1640, -384, 196), BRONZE)]
    P.merge(parts).place(m)


def _boiler_and_valves(m: MapFile, ns: NegativeSpace) -> None:
    """The boiler room at the lane's foot and the valve room at its head: one pipe runs from the one to the other."""
    parts = [P.Prefab(detail=[
        _barrel_roll("x", 1384, 1624, (-1676, 92), 74, IRON, 14),
        _barrel_roll("x", 1372, 1386, (-1676, 92), 80, BRONZE, 14),
        _barrel_roll("x", 1496, 1508, (-1676, 92), 78, BRONZE, 14),
        _barrel_roll("x", 1622, 1636, (-1676, 92), 80, BRONZE, 14),
        box((1420, -1616, 0), (1492, -1592, 88), BIGSTONE),
        box((1432, -1592, 20), (1480, -1590, 72), EMBER), box((1428, -1590, 72), (1484, -1584, 80), BRONZE),
        _drum(1564, -1676, 164, 288, 18, 18, PLATE, 10), _drum(1440, -1676, 164, 288, 12, 12, BRONZE, 10)],
        ghost=[box((1434, -1590, 22), (1478, -1589, 70), FIRE)]), _world((1384, -1744, 0), (1624, -1608, 40), BRICK),
        _light(1456, -1540, 60, 210, 0.55, L.EMBER, L.STYLE_TORCH), _core(1456, -1560, 170),
        P.hanging((1540, -1608, 60), "+y", "ef_medal", 40), _sound(1456, -1600, 60, "world/fire_loop", 0.6),
        P.boulder((1610, -1300, 0), 60, P.COVER_CROUCH, BASALT, seed=2),
        P.boulder((1624, -1390, 0), 48, P.COVER_CROUCH, BASALT, seed=5),
        P.crate_stack((1256, -1420, 0), "tall", "crate1"),
        _torch((1664, -1480, 180), "-x"), _lantern((1380, -1340, 288), 88),
        P.hanging((1216, -1500, 110), "+x", "ef_rack", 112),
        _pipe("x", 912, 1216, (-1740, 152), 10), _pipe("y", -1376, -992, (978, 140), 10),
        _pipe("y", -1360, -992, (978, 112), 7, BRONZE, PLATE),
        _lantern((1064, -1680, 176), 36), _lantern((1032, -1200, 160), 30)]
    # The valve room.
    parts += [_wheel("x", 1286, 1294, (-224, 132), 40, 9, 4, 0, BRONZE, PLATE),
              _pipe("y", -320, -128, (1652, 150), 12, PLATE, "fm_trim"),
              _pipe("y", -320, -128, (1654, 118), 8, BRONZE, "fm_trim"),
              P.Prefab(detail=[_drum(1648, -304, 0, 224, 12, 12, PLATE, 8),
                               _drum(1648, -276, 0, 224, 9, 9, BRONZE, 8),
                               _barrel_roll("x", 1280, 1300, (-224, 132), 9, PLATE, 8)]),
              P.hanging((1360, -128, 112), "-y", "ef_medal", 56), P.barrels((1312, -160, 0), 1, sides="fm_barrel"),
              _lantern((1440, -224, 224), 60, L.NEUTRAL), _lantern((1568, -20, 176), 40, L.COOL)]
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# The Wardens' side
# ---------------------------------------------------------------------------

def _rune_hall(m: MapFile, ns: NegativeSpace) -> None:
    """The Wardens' spawn: the first king on his plinth between columns, runes burning in the walls."""
    parts = [P.floor_inlay((0, 1264, 0), "ef_medal", 208, "-y", BRONZE, disc=True),
             _world((-52, 1440, 0), (52, 1504, 40), {"top": HEX, "all": BASALT}),
             P.statue((0, 1468, 0), "-y", "king", COLUMN, BRONZE, scale=1.6)]
    parts += [P.column((x, y), 20, 0, 272, COLUMN, BRONZE) for x in (-104, 104) for y in (1476,)]
    parts += [P.decal((x, y, 160), f, RUNE, w, w / 4, 3, BRONZE, w / 128) for x, y, f, w in
              ((-320, 1408, "+x", 80), (320, 1408, "-x", 80), (-196, 1152, "+y", 128), (196, 1152, "+y", 128))]
    parts += [P.hanging((-80, 1152, 104), "+y", "ef_banner", 144), P.hanging((80, 1152, 104), "+y", "ef_banner", 144),
              P.weapon_rack((-320, 1408, 0), "+x", "ef_rack", 88),
              P.weapon_rack((320, 1408, 0), "-x", "ef_rack", 88), _brazier((-270, 1200, 0)),
              _brazier((270, 1200, 0)),
              P.chandelier((0, 1330, 272), 72, 40, RECIPE), _light(0, 1420, 190, 160, 0.8, L.WARM)]
    P.merge(parts).place(m)


def _heap(x, y, r) -> P.Prefab:
    """Coins poured into a corner, 40 high."""
    return P.Prefab(detail=[_drum(x, y, 0, 24, r, r * 0.72, GOLD, 9), _drum(x, y, 24, 40, r * 0.72, r * 0.2, GOLD, 9)])


def _hoard(m: MapFile, ns: NegativeSpace) -> None:
    """The hoard behind mid: the rune stone that screens the arch, gold round it, the old kings' reliefs."""
    x0, x1, y0, y1 = -64, 208, 592, 656
    parts = [_world((x0, y0, 0), (x1, y1, 240), {"all": BIGSTONE}),
             _world((x0 - 8, y0 - 8, 0), (x1 + 8, y1 + 8, 40), {"top": BRONZE, "all": BASALT}),
             _detail((x0 - 8, y0 - 8, 200), (x1 + 8, y1 + 8, 216), BRONZE)]
    for y, f in ((y0, "-y"), (y1, "+y")):
        parts += [P.decal((x, y, z), f, RUNE, 128, 32, 3, BRONZE) for x in (4, 140) for z in (112, 160)]
        parts += [_light((x0 + x1) / 2, y + (-48 if f == "-y" else 48), 130, 170, 0.8, L.EMBER)]
    parts += [_bars(-300, 520, 0, 5), _bars(-190, 500, 0, 3), _bars(400, 520, 0, 5), _bars(-120, 850, 0, 5),
              _bars(20, 860, 0, 3), _heap(-404, 852, 56), _heap(480, 484, 48),
              _detail((-430, 480, 0), (-366, 560, 40), {"top": GOLD, "all": TIMBER}),
              P.crate_stack((468, 700, 0), "tall", "crate1"), P.barrels((330, 860, 0), 2, sides="fm_barrel"),
              P.crate((-250, 700, 0), 56, 40, {"top": GOLD, "all": TIMBER})]
    parts += [P.hanging((-120, 464, 104), "+y", "ef_king", 128), P.hanging((232, 464, 104), "+y", "ef_king", 128),
              P.weapon_rack((512, 580, 0), "-x", "ef_rack", 128), P.hanging((-448, 620, 112), "+x", "ef_banner", 112),
              P.shield((-288, 896, 120), "-y", "{ef_shield", 72), P.shield((224, 896, 120), "-y", "{ef_shield", 72),
              P.floor_inlay((56, 780, 0), "ef_medal", 176, "+y", BRONZE, disc=True),
              P.chandelier((-256, 700, 240), 56, 36, RECIPE), P.chandelier((360, 700, 240), 56, 36, RECIPE)]
    P.merge(parts).place(m)


def _bellows(m: MapFile, ns: NegativeSpace) -> None:
    """The bellows gallery: two great bellows blow into the main that runs overhead to the furnace."""
    parts = [_world((-1216, 1240, 0), (-1000, 1312, 28), BASALT), _world((-800, 1240, 0), (-584, 1312, 28), BASALT),
             _giant_bellows((-1208, 1272, 28), "+x", 190, 34, 100),
             _giant_bellows((-792, 1272, 28), "+x", 190, 34, 100),
             P.Prefab(detail=[_drum(x, 1272, 28, 60, 14, 14, BRONZE, 8) for x in (-1002, -586)]
                      + [_drum(x, 1272, 60, 220, 9, 9, BRONZE, 8) for x in (-1002, -586)]),
             _pipe("x", -1280, -384, (1272, 220), 18, PLATE), P.table((-880, 1072, 0), "+x", 112, 44),
             P.anvil((-660, 1072, 0), "+x"), P.barrels((-1240, 1070, 0), 2, sides="fm_barrel"),
             P.crate_stack((-420, 1070, 0), "low", "crate1"),
             P.hanging((-760, 1024, 110), "+y", "ef_rack", 112), P.hanging((-880, 1312, 120), "-y", "ef_king", 112),
             _torch((-1280, 1160, 170), "+x"), _torch((-900, 1024, 170), "+y"),
             _torch((-640, 1024, 170), "+y"), _lantern((-512, 880, 176), 40),
             _lantern((-1152, 944, 192), 40)]
    P.merge(parts).place(m)


def _pump_room(m: MapFile, ns: NegativeSpace) -> None:
    """The water wheel in its race: it drives the pumps that fill the quench pools."""
    x, z = 800, 46
    parts = [P.water_pool((672, 1200, -64), (928, 1312, -24), "*water1", (120, 190, 230)),
             _wheel("y", 1228, 1284, (x, z), 100, 18, 6, 12, TIMBER, BRONZE),
             _detail((x - 10, 1192, 0), (x + 10, 1206, 40), PLATE),
             P.Prefab(detail=[_barrel_roll("y", 1194, 1312, (x, z), 8, PLATE, 8)]),
             # The flume that feeds the wheel, and its water.
             _detail((x + 6, 1236, 186), (928, 1276, 194), PLANK),
             _detail((x + 6, 1230, 186), (928, 1236, 206), TIMBER),
             _detail((x + 6, 1276, 186), (928, 1282, 206), TIMBER),
             P.Prefab(world=[box((x + 6, 1236, 194), (928, 1276, 200), "*water1"),
                             box((x - 4, 1240, 156), (x + 4, 1272, 200), "*water1")]),
             P.railing((672, 1196, 0), (780, 1196, 0), texture=PLATE),
             P.railing((820, 1196, 0), (928, 1196, 0), texture=PLATE),
             _pipe("x", 384, 672, (1296, 170), 14, PLATE, "fm_trim"),
             _pipe("x", 928, 1216, (1296, 170), 14, PLATE, "fm_trim"),
             P.Prefab(detail=[_drum(1000, 1284, 0, 88, 26, 26, "fm_barrel", 10),
                              _drum(1000, 1284, 88, 104, 28, 12, BRONZE, 10),
                              _drum(1000, 1284, 104, 170, 7, 7, PLATE, 8)]),
             P.crystals((1180, 1276, 0), "ef_crystal", 0.8, colour=(110, 190, 250), seed=3),
             P.crate_stack((560, 1284, 0), "tall", "fm_crate"),
             P.barrels((1150, 1060, 0), 3, sides="fm_barrel"), P.hanging((620, 1024, 104), "+y", "fm_chart", 96),
             P.hanging((800, 1024, 110), "+y", "ef_rack", 96),
             P.crystals((560, 1160, 272), "ef_crystal", 0.7, True, (130, 190, 250), seed=4),
             _lantern((680, 1110, 272), 72, L.COOL), _lantern((1060, 1120, 272), 72, L.COOL),
             _sound(x, 1240, 0, "world/water_loop", 0.6, 640)]
    P.merge(parts).place(m)


# ---------------------------------------------------------------------------
# Whole rooms: mouldings, beams, frames, and the light they stand in
# ---------------------------------------------------------------------------

STYLES = {
    "ore_gate": D.Style(cornice=BRONZE, cornice_size=12, beams=BEAM, beam_every=160),
    "slag_yard": D.Style(cornice=BASALT, cornice_size=20, beams=PLATE, beam_every=224, beam_size=20),
    "crusher": D.Style(beams=BEAM, beam_every=176, shaft=BEAM, ends=BRONZE, shaft_width=20, shaft_every=288),
    "press": D.Style(cornice=BRONZE, shaft=COLUMN, ends=BRONZE, shaft_every=288),
    "crane_well": D.Style(cornice=BRONZE),
    "foundry": D.Style(cornice=BRONZE, cornice_size=20, shaft=COLUMN, ends=BRONZE),
    "anvil_hall": D.Style(cornice=BRONZE, cornice_size=20, shaft=COLUMN, ends=BRONZE),
    "rune_hall": D.Style(cornice=BRONZE, cornice_size=20, shaft=COLUMN, ends=BRONZE),
    "hoard": D.Style(cornice=GOLD, shaft=COLUMN, ends=BRONZE, shaft_every=240),
    "bellows": D.Style(cornice=BEAM, cornice_size=20, beams=BEAM, beam_every=192),
    "pump_room": D.Style(cornice="fm_trim", beams="fm_timber", beam_every=224, shaft="fm_column", ends="fm_trim"),
    "anvil_run_w": D.Style(beams=BEAM, beam_every=96), "anvil_run_e": D.Style(beams=BEAM, beam_every=96),
    "a_north": D.Style(cornice=BRONZE), "hoard_w": D.Style(beams=BEAM, beam_every=96),
    "tally": D.Style(beams=BEAM, beam_every=128), "crane_s": D.Style(beams=BEAM, beam_every=112),
    "quench_run_w": D.Style(cornice="fm_trim"), "quench_run_e": D.Style(cornice="fm_trim"),
    "b_north": D.Style(cornice="fm_trim"), "b_main": D.Style(cornice="fm_trim"),
    "quench": D.Style(cornice="fm_trim", cornice_size=20, shaft="fm_column", ends="fm_trim", shaft_every=224),
    "causeway": D.Style(cornice=BASALT, cornice_size=28),
    "boiler_room": D.Style(cornice=BEAM, cornice_size=20, beams=BEAM, beam_every=176),
    "valve_room": D.Style(cornice="fm_trim"),
    "crane_door": D.Style(cornice=BRONZE),
}


def _dress_rooms(m: MapFile, ns: NegativeSpace) -> None:
    parts = [D.dress(ns, room, style) for room, style in STYLES.items()]
    # Arches in the ways to the sites and to mid.
    for name, across, kind, wall, trim in (
            ("f_sw", "x", "round", BASALT, BRONZE), ("f_se", "x", "round", BASALT, BRONZE),
        ("f_n", "x", "pointed", BIGSTONE, BRONZE),
            ("a_north", "x", "round", BIGSTONE, BRONZE), ("b_north", "x", "round", "fm_stone", "fm_trim"),
            ("cause_n", "x", "round", "fm_stone", "fm_trim"), ("ore_cut", "x", "round", BASALT, BRONZE),
        ("slag_cut", "x", "round", BASALT, BRONZE)):
        a = ns.get(name)
        width = a.maxs[0] - a.mins[0]
        depth = min(24, a.maxs[1] - a.mins[1])
        rise = P.arch_rise(width, kind)
        top = a.maxs[2]
        for y in {a.mins[1] + depth / 2, a.maxs[1] - depth / 2}:
            parts.append(P.arch(((a.mins[0] + a.maxs[0]) / 2, y, 0), across, width, top - rise, top, depth, kind, wall,
                                trim))
    P.merge(parts).place(m)


# Fill light by room: colour and strength (x the recipe's), and for rooms with something solid in the middle where
# the lights hang. Weak fills belong to small rooms and to those with a fire of their own.
AMBER, HEARTH, CAVE, ICE = (255, 218, 176), (255, 200, 150), (255, 226, 196), (196, 220, 255)
FILL = {
    "ore_gate": (AMBER, 1.15), "gate_w": (AMBER, 0.5), "gate_e": (AMBER, 0.6), "ore_yard": (CAVE, 1.5),
    "slag_yard": (HEARTH, 1.4),
    "crusher": (AMBER, 1.0), "tally": (AMBER, 1.0), "ore_cut": (AMBER, 0.5), "slag_cut": (AMBER, 0.8),
    "press": (AMBER, 0.75),
    "adit": (CAVE, 0.6), "minehead": (CAVE, 0.95), "timber_cut": (CAVE, 0.6), "drift": (CAVE, 0.45),
    "shoring": (CAVE, 0.75),
    "a_main": (CAVE, 1.2), "anvil_hall": (AMBER, 0.85), "a_north": (AMBER, 0.6),
    "foundry": (HEARTH, 0.95), "f_n": (HEARTH, 0.45), "f_se": (HEARTH, 0.8), "hoard": (HEARTH, 0.8),
    "hoard_w": (AMBER, 0.85),
    "rune_hall": (AMBER, 0.65), "hall_w": (AMBER, 0.65), "hall_e": (AMBER, 0.45), "bellows": (AMBER, 1.15),
    "causeway": (HEARTH, 1.1), "boiler_room": (HEARTH, 0.75), "culvert": (HEARTH, 1.1),
    "pump_tunnel": (HEARTH, 1.1), "pump_bend": (HEARTH, 0.6), "pump_mouth": (HEARTH, 0.9),
    "pump_room": (ICE, 0.9), "hoard_e": (ICE, 0.7), "quench": (ICE, 0.95), "b_north": (ICE, 0.7), "b_main": (ICE, 0.65),
    "quench_run_w": (ICE, 1.0), "quench_run_e": (ICE, 0.9), "valve_room": (ICE, 1.0), "cause_n": (L.NEUTRAL, 0.6),
}
FILL_AT = {
    "foundry": [(-330, -420), (-330, 190), (340, -420), (340, 140), (60, -440), (60, 230)],
    "anvil_hall": [(-1430, 200), (-1000, 180), (-1470, 500), (-950, 480), (-1330, 720), (-1080, 730), (-1556, 640)],
    "crusher": [(-760, -940), (-300, -940)], "press": [(180, -1040), (480, -1020), (560, -820)],
    "hoard": [(-280, 640), (72, 540), (72, 790), (380, 640)], "minehead": [(-1340, -1600), (-1440, -1330)],
    "shoring": [(-1230, -700), (-1540, -480), (-1260, -470), (-1560, -740)], "rune_hall": [(-160, 1280), (160, 1280)],
    "quench": [(1080, 160), (1080, 640), (1560, 220), (1540, 560), (1290, 300)],
    "causeway": [(1360, -1080), (1520, -900), (1360, -520)],
    "boiler_room": [(1330, -1500), (1500, -1360)], "pump_room": [(500, 1130), (800, 1110), (1100, 1140)],
    "drift": [(-1296, -1100), (-1280, -900)],
}
NO_FILL = ("ore_sky", "smoke_shaft", "slag_sky", "channel", "trench", "wheel_pit", "basin", "valve_window",
           "king_niche", "crane_well")


def _fills(m: MapFile, ns: NegativeSpace) -> None:
    for a in ns.air:
        if a.name in NO_FILL:
            continue
        colour, k = FILL.get(a.name, (L.NEUTRAL, 1.0))
        recipe = replace(RECIPE, fill=L.Fixture(round(RECIPE.fill.value * k), RECIPE.fill.wait))
        if a.name not in FILL_AT:
            L.fill_lights(m, a.mins, a.maxs, recipe, colour)
            continue
        z = min(a.maxs[2] - 48, a.mins[2] + 224)
        for x, y in FILL_AT[a.name]:
            L.light(m, (x, y, z), recipe.fill, colour)
    L.light(m, (784, -1060, 240), L.Fixture(143, RECIPE.fill.wait),
            AMBER)            # the crane well, over its stair's foot
