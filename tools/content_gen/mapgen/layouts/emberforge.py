"""Emberforge, a dwarven forge under a mountain (indoors; `sky_ember` down three shafts): carved, tight and hot, no
room longer than 1,024.

Three lanes. A main runs through the mine to a ledge over the anvil hall, B main up the causeway beside a trench of
slag, and mid crosses the foundry, whose furnace parts two bridges over lava. Fire burns on the walls: amber on the way
to A, blue on the way to B. Whatever stands on a floor is in COVER, with the reason it stands there."""

import math
from dataclasses import replace

from .. import dressing as D, lighting as L, prefabs as P
from ..brushes import box, extrude
from ..geometry import Brush
from ..mapfile import MapFile, point_entity
from ..negspace import NegativeSpace, Walls

NAME = "emberforge"
TITLE = "Emberforge"
SKY = "sky_ember"
RECIPE = replace(L.INDOOR, minlight=70, fill=L.Fixture(198, 0.45), fixtures={
    "torch": L.Fixture(212, 0.63), "great_torch": L.Fixture(240, 0.58), "site": L.Fixture(140, 0.7)})

ENV_MINS, ENV_MAXS = (-1856, -1856, -192), (1792, 1600, 640)
SKY_Z = 576  # the one sky height: the tops of the smoke shafts

# The sky_ember light, down the smoke shafts.
EMBER_SUN = {"angle": 60, "pitch": -70, "_light": 170, "_color": (255, 150, 90), "_ambient": 160,
             "_ambient_color": (200, 100, 70)}

# Heights ----------------------------------------------------------------------
LEDGE_Z = 64                    # the shoring chamber and the A main mouth above the anvil hall
CRANE_Z = 160                   # the crane walk
QUENCH_Z = -64                  # the quench floor, four steps below the rest
LAVA_FLOOR, LAVA_TOP = -56, -40  # 16 u of lava; the bank is a 56 crouch-jump out

# Textures ---------------------------------------------------------------------
BASALT, BIGSTONE, HALLSTONE, RUBBLE, ROCK, ORE, COLUMNS = (
    "ef_basalt", "ef_bigstone", "ef_hallstone", "ef_rubble", "ef_rock", "ef_ore", "ef_columns")
BRICK, BOND, DIAPER, CHIMNEY, LOGS, PLASTER, STRONG = (
    "ef_brick", "ef_bond", "ef_diaper", "ef_chimney", "ef_logs", "ef_plaster", "ef_strong")
PLATES, COPPER, VERDIGRIS, SLATE, SCALES, LOZENGE = (
    "ef_plates", "ef_copper", "ef_verdigris", "ef_slate", "ef_scales", "ef_lozenge")
FLAG, SETTS, HERRING, GRAVEL, BOARDS, TIMBER, PARQUET = (
    "ef_flag", "ef_setts", "ef_herring", "ef_gravel", "ef_boards", "ef_timber", "ef_parquet")
HEX, CAUSEWAY, INLAY, CHECKER, MOSAIC, WAVES, COLDTILE, IRON, TREAD = (
    "ef_hex", "ef_causeway", "ef_inlay", "ef_checker", "ef_mosaic", "ef_waves", "ef_coldtile", "ef_iron", "ef_tread")
COFFER, STARS, GIRDERS, VAULT, JOISTS, PLASTERED, COLDVAULT = (
    "ef_coffer", "ef_starcoffer", "ef_girders", "ef_vault", "ef_joists", "ef_plasterceil", "ef_coldvault")
BRONZE, COPPERTRIM, IRONTRIM, VERDTRIM = "ef_bronze", "ef_coppertrim", "ef_irontrim", "ef_verdtrim"
COLUMN, REDCOLUMN, IRONCOLUMN, COLDCOLUMN = "ef_column", "ef_redcolumn", "ef_ironcolumn", "ef_coldcolumn"
EMBER, RUNE = "ef_ember", "ef_rune"
FIRE = "*ef_lava"            # on ghost brushes: molten metal, moving, fullbright
# Bands: the texture and its height.
BASE, HALLBASE, IRONBASE, COLDBASE, WAINSCOT = (
    (f"ef_{n}", 64) for n in ("base", "hallbase", "ironbase", "coldbase", "wainscot"))
FRIEZE, BRAID, TRAIN, PIPES, COLDFRIEZE, COLDPIPES = (
    (f"ef_{n}", 64) for n in ("frieze", "braid", "train", "pipes", "coldfrieze", "coldpipes"))
CREST, FRAME = ("ef_crest", 128), ("ef_frame", 128)
SKILL = P.SKILL_TRIM
SKIN = P.Skin("ef_cover_hi", "ef_cover_lo", BRONZE, COLUMN)

# What each kind of room is made of: floor, walls, ceiling. Stone the dwarves cut on the way in, iron and copper where
# they work, the living rock in the mine, red stone and gold in the halls, slate and verdigris where it is cool.
LOOKS = {
    # The mountain gate and its yards
    "gate": (HERRING, Walls(BASALT, BASE, FRIEZE), JOISTS),
    "gate_door": (FLAG, BIGSTONE, JOISTS),
    "yard": (SETTS, Walls(BIGSTONE, BASE, FRIEZE), VAULT),
    "slag": (TREAD, Walls(BOND, IRONBASE, PIPES), GIRDERS),
    "ore_cut": (SETTS, Walls(BASALT, BASE), JOISTS),
    "slag_cut": (TREAD, Walls(BOND, IRONBASE), GIRDERS),
    "crusher": (FLAG, Walls(RUBBLE, BASE, FRIEZE), JOISTS),
    "counting": (PARQUET, Walls("ef_studs", WAINSCOT), PLASTERED),
    "press": (IRON, Walls(PLATES, IRONBASE, TRAIN), GIRDERS),
    "crane": (TREAD, Walls(PLATES, IRONBASE), GIRDERS),
    # The mine
    "adit": (GRAVEL, RUBBLE, ROCK),
    "minehead": (GRAVEL, Walls(ORE, (LOGS, 64)), ROCK),
    "timbered": (BOARDS, LOGS, JOISTS),
    "drift": (GRAVEL, ROCK, ROCK),
    "shoring": (BOARDS, Walls(ORE, (LOGS, 64)), ROCK),
    "a_main": (BOARDS, Walls(ROCK, (LOGS, 64)), JOISTS),
    # The foundry
    "foundry": (HEX, Walls(BIGSTONE, BASE, FRIEZE), COFFER),
    "foundry_door": (HEX, Walls(BIGSTONE, BASE), JOISTS),
    "pit": (BASALT, EMBER, BASALT),
    "shaft": (CHIMNEY, CHIMNEY, SKY),
    "hearth": (EMBER, CHIMNEY, CHIMNEY),
    # The halls
    "anvil": (INLAY, Walls(HALLSTONE, HALLBASE, BRAID), STARS),
    "anvil_run": (INLAY, Walls(DIAPER, HALLBASE), VAULT),
    "back_door": (TIMBER, Walls(DIAPER, HALLBASE), JOISTS),
    "hoard": (CHECKER, Walls(STRONG, BASE, BRAID), COFFER),
    "hoard_door": (CHECKER, Walls(STRONG, BASE), COFFER),
    "barracks": (PARQUET, Walls(PLASTER, WAINSCOT, FRAME), PLASTERED),
    "hall": (MOSAIC, Walls(HALLSTONE, HALLBASE, CREST), VAULT),
    "hall_door": (MOSAIC, HALLSTONE, JOISTS),
    # The cooling rooms
    "pump": (WAVES, Walls(SCALES, COLDBASE, COLDPIPES), "fm_timber"),
    "cold_door": ("fm_deck", Walls("fm_stone", COLDBASE), "fm_timber"),
    "bath": (COLDTILE, Walls(LOZENGE, COLDBASE), "fm_timber"),
    "quench": (COLDTILE, Walls(SLATE, COLDBASE, COLDFRIEZE), "fm_coffer"),
    "basin": (LOZENGE, LOZENGE, "fm_coffer"),
    "valve": (TREAD, Walls(VERDIGRIS, COLDBASE, COLDPIPES), COLDVAULT),
    # B main
    "causeway": (CAUSEWAY, Walls(COLUMNS, BASE), ROCK),
    "boiler": (IRON, Walls(COPPER, IRONBASE, PIPES), GIRDERS),
    "pipe": (IRON, Walls(BRICK, IRONBASE), BOND),
}

# Air boxes: name, mins, maxs, look. The first box listed owns an overlap.
AIR = [
    # The Covenant's side: the ore gate, its two yards, the two halls before mid ------------
    ("ore_gate", (-320, -1792, 0), (320, -1424, 256), "gate"),
    ("gate_w", (-384, -1776, 0), (-320, -1616, 160), "gate_door"),
    ("gate_e", (320, -1600, 0), (384, -1440, 160), "gate_door"),
    ("ore_sky", (-816, -1664, 304), (-560, -1408, SKY_Z), "shaft"),
    ("ore_yard", (-944, -1760, 0), (-384, -1248, 304), "yard"),
    ("slag_yard", (384, -1760, 0), (912, -1312, 240), "slag"),
    ("ore_cut", (-880, -1248, 0), (-704, -1152, 176), "ore_cut"),
    ("slag_cut", (672, -1312, 0), (848, -1152, 176), "slag_cut"),
    ("crusher", (-896, -1152, 0), (-160, -736, 272), "crusher"),
    ("tally", (-160, -896, 0), (112, -752, 160), "counting"),
    ("press", (112, -1152, 0), (704, -704, 256), "press"),
    ("crane_well", (704, -1152, 0), (864, -704, 336), "press"),
    # A main: the mine -----------------------------------------------------------------------
    ("adit", (-1216, -1600, 0), (-944, -1424, 176), "adit"),
    ("minehead", (-1568, -1696, 0), (-1216, -1216, 288), "minehead"),
    ("timber_cut", (-1184, -1120, 0), (-896, -960, 160), "timbered"),
    ("drift", (-1376, -1216, 0), (-1184, -832, 224), "drift"),
    ("shoring", (-1664, -832, LEDGE_Z), (-1184, -352, 320), "shoring"),
    ("a_main", (-1632, -352, LEDGE_Z), (-1440, 96, 256), "a_main"),
    # Nexus A: the anvil hall, and its way from mid --------------------------------------------
    ("hearth_a", (-832, 480, 40), (-776, 688, 168), "hearth"),
    ("anvil_hall", (-1632, 96, 0), (-832, 864, 352), "anvil"),
    ("anvil_run_w", (-832, 224, 0), (-624, 384, 176), "anvil_run"),
    ("anvil_run_e", (-752, 64, 0), (-496, 224, 176), "anvil_run"),
    ("a_north", (-1264, 864, 0), (-1040, 1024, 192), "back_door"),
    # Mid: the foundry round the blast furnace --------------------------------------------------
    ("smoke_shaft", (-208, -352, 352), (304, 188, SKY_Z), "shaft"),
    ("channel", (-496, -192, LAVA_FLOOR), (528, 28, 0), "pit"),
    ("foundry", (-496, -576, 0), (528, 352, 352), "foundry"),
    ("f_sw", (-352, -736, 0), (-176, -576, 192), "foundry_door"),
    ("f_se", (112, -704, 0), (256, -576, 176), "foundry_door"),
    ("f_n", (-32, 352, 0), (144, 464, 208), "foundry_door"),
    ("crane_s", (704, -704, CRANE_Z), (832, -352, 336), "crane"),
    ("crane_door", (528, -480, CRANE_Z), (704, -352, 336), "crane"),
    # The Wardens' side: the rune hall, the gallery, the pump room, the hoard behind mid -----------
    ("rune_hall", (-320, 1152, 0), (320, 1504, 272), "hall"),
    ("hall_w", (-384, 1168, 0), (-320, 1312, 160), "hall_door"),
    ("hall_e", (320, 1168, 0), (384, 1312, 160), "hall_door"),
    ("bellows", (-1280, 1024, 0), (-384, 1312, 272), "barracks"),
    ("pump_room", (384, 1024, 0), (1216, 1312, 272), "pump"),
    ("hoard_w", (-576, 736, 0), (-448, 1024, 176), "hoard_door"),
    ("hoard_e", (384, 896, 0), (512, 1024, 176), "cold_door"),
    ("hoard", (-448, 464, 0), (512, 896, 240), "hoard"),
    # Nexus B: the quench pools, their way from mid and from the pump room ------------------------
    ("quench_run_w", (528, 64, 0), (768, 224, 144), "bath"),
    ("quench_run_e", (672, 224, 0), (944, 384, 144), "bath"),
    ("basin", (1440, 560, QUENCH_Z - 16), (1648, 720, QUENCH_Z), "basin"),
    ("quench", (944, 64, QUENCH_Z), (1664, 736, 208), "quench"),
    ("b_north", (960, 736, 0), (1120, 1024, 176), "cold_door"),
    # B main: the boiler room, the slag causeway, the valve room -----------------------------------
    ("b_main", (1472, -128, 0), (1664, 64, 176), "valve"),
    ("valve_room", (1280, -320, 0), (1664, -128, 224), "valve"),
    ("cause_n", (1280, -384, 0), (1440, -320, 192), "valve"),
    ("valve_window", (1504, -384, 56), (1632, -320, 184), "valve"),
    ("trench", (1600, -1152, LAVA_FLOOR), (1696, -448, 0), "pit"),
    ("slag_sky", (1408, -672, 336), (1664, -448, SKY_Z), "shaft"),
    ("causeway", (1280, -1216, 0), (1696, -384, 336), "causeway"),
    ("hearth_b", (1344, -1816, 40), (1552, -1760, 168), "hearth"),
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
ANVIL = (-1216, 480)            # the great anvil
CISTERN = (1280, 432)           # the quench cistern

FURNACE = (-160, -264, 272, 100)  # the blast furnace between the two bridges
CHANNEL_Y = (-192, 28)  # 220: the strafe-jump gap
BRIDGE_W, BRIDGE_E = (-352, -160), (272, 400)
DECK_X = (416, 528)  # the crane walk along the foundry's east wall

# Everything that stands on a floor: corner, opposite corner, height, floor.
LOW, HIGH = P.COVER_CROUCH, P.COVER_STAND
COVER = [
    # A main: the one spot off the running line that watches both the adit and the drift.
    ((-1504, -1408), (-1408, -1360), HIGH, 0),
    # Nexus A: the seed's shield against the retake door; Wardens shoot over it toward A main.
    ((-1296, 752), (-1168, 784), LOW, 0),
    # Mid, south half: contact cover before the west bridge, and a low wall to trade with the north arch from.
    ((-272, -448), (-176, -400), HIGH, 0), ((80, -416), (208, -384), LOW, 0),
    # Mid, north half, its mirror: the head of the west bridge, the arch, the corner that watches the west bridge.
    ((-256, 136), (-160, 184), HIGH, 0), ((-8, 208), (120, 240), LOW, 0), ((-448, 272), (-320, 304), LOW, 0),
    # B main: regroup in the boiler room, then a bound up either side of the stack; the last one faces the valve room.
    ((1376, -1440), (1504, -1392), HIGH, 0), ((1488, -1072), (1584, -1024), HIGH, 0),
    ((1456, -608), (1584, -576), LOW, 0),
    # Nexus B: the attackers' first cover off the stair; the seed's shield against the north stair; the east side's
    # one hold, back to the wall.
    ((1376, 96), (1440, 192), HIGH, QUENCH_Z), ((1168, 656), (1296, 688), LOW, QUENCH_Z),
    ((1568, 384), (1664, 432), HIGH, QUENCH_Z),
    # The rotations: a buttress halfway along each gallery breaks its length for a retake.
    ((-864, 1024), (-768, 1088), HIGH, 0), ((688, 1024), (784, 1088), HIGH, 0),
]
# Piers from floor to ceiling: middle, size, room. They part a hall so that one peek never shows all of it.
PIERS = [
    ((-544, -976), (192, 128), "crusher"), ((304, -920), (128, 112), "press"),
    ((-1424, -584), (96, 96), "shoring"),                                              # the stack before A main
    *(((x, y), (56, 56), "anvil_hall") for x in (-1424, -976) for y in (336, 640)),    # one per entrance
    *((at, (56, 56), "quench") for at in ((1120, 232), (1456, 272), (1120, 560), (1440, 520))),
    ((1424, -792), (112, 112), "causeway"),                                            # the stack in B main
    ((72, 624), (272, 64), "hoard"),                                                   # the rune stone behind mid
]

# Bot hints: (kind, team, x, y[, z]).
HINTS = [
    (P.PLANT, P.BOTH, -1216, 700), (P.PLANT, P.BOTH, -1050, 400),
    (P.COVER, P.WARDENS, -1568, 800, 128), (P.COVER, P.WARDENS, -1000, 800), (P.COVER, P.WARDENS, -1232, 820),
    (P.COVER, P.COVENANT, -1216, 380), (P.COVER, P.COVENANT, -900, 420),
    (P.RETAKE, P.WARDENS, -1152, 1100), (P.RETAKE, P.WARDENS, -680, 144),
    (P.PLANT, P.BOTH, 1280, 580, QUENCH_Z), (P.PLANT, P.BOTH, 1180, 300, QUENCH_Z),
    (P.COVER, P.WARDENS, 1232, 712, QUENCH_Z), (P.COVER, P.WARDENS, 1000, 560, QUENCH_Z),
    (P.COVER, P.WARDENS, 1610, 470, QUENCH_Z),
    (P.COVER, P.COVENANT, 1350, 140, QUENCH_Z), (P.COVER, P.COVENANT, 1610, 340, QUENCH_Z),
    (P.RETAKE, P.WARDENS, 1040, 1100), (P.RETAKE, P.WARDENS, 640, 144),
    (P.CHOKE, P.BOTH, -256, -82), (P.CHOKE, P.BOTH, 336, -82), (P.CHOKE, P.BOTH, -1536, -100, LEDGE_Z),
    (P.CHOKE, P.BOTH, 1360, -350),
    (P.SNIPER, P.BOTH, 472, 100, CRANE_Z), (P.SNIPER, P.BOTH, 1360, -450),
]

# Doorways and passages with an arch at each mouth: name, the axis one walks along, the arch, its frame.
PASSAGES = [
    ("gate_w", "x", BIGSTONE, BRONZE), ("gate_e", "x", BIGSTONE, BRONZE), ("ore_cut", "y", BASALT, BRONZE),
    ("slag_cut", "y", BOND, IRONTRIM), ("tally", "x", BIGSTONE, BRONZE), ("adit", "x", BIGSTONE, BRONZE),
    ("timber_cut", "x", RUBBLE, IRONTRIM), ("a_north", "y", DIAPER, BRONZE), ("f_sw", "y", BIGSTONE, BRONZE),
    ("f_se", "y", BIGSTONE, IRONTRIM), ("f_n", "y", BIGSTONE, BRONZE), ("hall_w", "x", HALLSTONE, BRONZE),
    ("hall_e", "x", HALLSTONE, BRONZE), ("hoard_w", "y", HALLSTONE, BRONZE), ("hoard_e", "y", SLATE, VERDTRIM),
    ("b_north", "y", SLATE, VERDTRIM), ("cause_n", "y", SLATE, VERDTRIM), ("b_main", "y", SLATE, VERDTRIM),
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
    P.merge([_game(), *(P.cover(a, b, h, SKIN, z) for a, b, h, z in COVER),
             *(P.pier(at, size, ns.get(room).mins[2], ns.get(room).maxs[2], SKIN)
               for at, size, room in PIERS)]).place(m)
    for area in (_gates, _foundry, _crane_walk, _anvil_hall, _quench, _causeway, _halls):
        area(ns).place(m)
    _signs().place(m)
    _architecture(ns).place(m)
    _fires(ns).place(m)
    _fills(m, ns)
    return m


# ---- Shapes the kit has no prefab for ----

def _light(x, y, z, value, wait, colour, style=0) -> P.Prefab:
    keys = {"style": style} if style else {}
    return P.Prefab(entities=[point_entity("light", (x, y, z), light=value, wait=wait, _color=colour, **keys)])


def _sound(x, y, z, noise, volume=0.5, radius=512) -> P.Prefab:
    return P.Prefab(entities=[point_entity("ambient_sound", (x, y, z), noise=noise, volume=volume, radius=radius)])


def _aligned(brush: Brush) -> Brush:
    """Run the texture of every slanted side along its own face."""
    for f in brush.faces:
        nx, ny, nz = f.normal
        flat = math.hypot(nx, ny)
        if abs(nz) < 0.8 and min(abs(nx), abs(ny)) > 0.05:
            f.u_axis, f.v_axis = (round(-ny / flat, 6), round(nx / flat, 6), 0.0), (0.0, 0.0, -1.0)
    return brush


def _chamfer(ns, room, corner, size, cornice) -> P.Prefab:
    """Cuts a room's corner ("-x+y" and so on) with a diagonal wall in the room's own bands: nobody hides there and a
    player running round the room keeps their speed."""
    a = ns.get(room)
    x, y = a.mins[0] if "-x" in corner else a.maxs[0], a.mins[1] if "-y" in corner else a.maxs[1]
    sx, sy = 1 if "-x" in corner else -1, 1 if "-y" in corner else -1

    def slab(d, lo, hi, tex) -> Brush:
        return _aligned(extrude([(x, y), (x + sx * d, y), (x, y + sy * d)], "z", lo, hi, tex))
    out = []
    for lo, hi, name, band in a.wall_spans():
        brush = slab(size, lo, hi, name)
        for f in brush.faces if band else ():
            f.v_offset = hi % 64
        out.append(brush)
    return P.Prefab(world=out, ghost=[slab(size + 20, a.maxs[2] - 16, a.maxs[2], cornice)])


def _framed(wall, facing, texture, width, height, trim, sill=False) -> P.Prefab:
    """A door of the size ``width`` x ``height`` drawn on a wall, or with a ``sill`` a picture, in a frame that
    stands out from it."""
    f = P.Frame(wall, facing)
    hw = width / 2
    bars = [f.box(0, 6, -hw - 12, -hw, 0, height, trim), f.box(0, 6, hw, hw + 12, 0, height, trim),
            f.box(0, 7, -hw - 16, hw + 16, height, height + 12, trim)]
    if sill:
        bars.append(f.box(0, 7, -hw - 16, hw + 16, -12, 0, trim))
    return P.decal(wall, facing, texture, width, height, 3, trim) + P.Prefab(ghost=bars)


# ---- Gameplay entities and signs ----

def _game() -> P.Prefab:
    return P.merge([
        P.spawns("covenant", COV_SPAWNS, COV_EXITS), P.buy_zone(*COV_ZONE, "covenant"),
        P.spawns("wardens", WAR_SPAWNS, WAR_EXITS), P.buy_zone(*WAR_ZONE, "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"),
        P.sandbox_start((-256, 160, 0), 270), P.hints(HINTS),
    ])


def _signs() -> P.Prefab:
    """Site markers, a plaque beside every way into a site, and rune strips along the ways: ember to A, ice to B."""
    warm = [(-752, 144, 112, "+x"), (-728, 384, 112, "-y"), (-624, 64, 112, "+y"), (-1264, 944, 116, "+x"),
            (-1040, 944, 116, "-x"), (-576, 860, 112, "+x"), (-448, 960, 112, "-x"), (-1080, -1424, 112, "-y"),
            (-1376, -1024, 112, "+x"), (-1632, -128, LEDGE_Z + 112, "+x"), (-1440, -128, LEDGE_Z + 112, "-x")]
    cold = [(768, 144, 96, "-x"), (608, 224, 96, "-y"), (840, 384, 96, "-y"), (672, 304, 96, "+x"),
            (960, 880, 112, "+x"), (1120, 880, 112, "-x"), (1472, -36, 104, "+x"), (1664, -36, 104, "-x"),
            (384, 960, 112, "+x"), (1104, -1200, 104, "-x")]
    return P.merge(
        [P.decal((x, y, z), f, RUNE, 128, 32, 3, BRONZE) for x, y, z, f in warm]
        + [P.decal((x, y, z), f, "vt_rune", 128, 32, 3, VERDTRIM) for x, y, z, f in cold]
        + [P.floor_marker((-1216, 640, 0), "A", border=BRONZE),
           P.floor_marker((1280, 592, QUENCH_Z), "B", border=BRONZE),
           P.plaque((-1376, -352, LEDGE_Z + 72), "-y", "A"), P.plaque((-496, 276, 72), "+x", "A"),
           P.plaque((-976, 1024, 72), "+y", "A"), P.plaque((1424, -128, 72), "-y", "B"),
           P.plaque((528, -20, 72), "-x", "B"), P.plaque((1168, 1024, 72), "+y", "B"),
           *(P.banner((x, -1792, 112), "+y", "covenant") for x in (-224, 224)),
           *(P.banner((x, 1504, 112), "-y", "wardens") for x in (-224, 224))])


# ---- The areas ----

def _gates(ns: NegativeSpace) -> P.Prefab:
    """The Covenant's spawn under the barred mountain gate, drawn on the wall; the yard under its smoke shaft; the
    tramway that brings the ore from the mine to the crusher, flush with the floor; the crusher's gears."""
    f = P.Frame((0, -1792, 0), "+y")
    gate = [*(f.box(0, 8, t - 14, t + 14, 0, 188, COLUMN) for t in (-116, 116)),
            f.box(0, 10, -136, 136, 188, 220, BIGSTONE)]
    turn = (-792, -1512)
    track = [P.floor_inlay((x, turn[1], 0), "ef_track", 64, "+x", IRONTRIM) for x in range(-1488, -848, 128)]
    track += [P.floor_inlay((turn[0], y, 0), "ef_track", 64, "+y", IRONTRIM) for y in (-1400, -1272, -1144)]
    return P.merge([
        P.Prefab(ghost=gate), P.decal((0, -1792, 0), "+y", "ef_gate", 204, 187, 4, IRONTRIM),
        P.decal((0, -1782, 188), "+y", RUNE, 256, 32, 2, BRONZE), *track,
        P.floor_inlay((*turn, 0), "ef_turntable", 96, "+y", IRONTRIM),
        _framed((-1568, -1512, 0), "+x", "ef_portcullis", 112, 168, IRONTRIM),
        _framed((-760, -736, 96), "-y", "ef_gears", 96, 96, IRONTRIM, sill=True),
        _light(-688, -1536, 470, 220, 0.5, (255, 150, 100))])


def _foundry(ns: NegativeSpace) -> P.Prefab:
    """Mid: the lava channel, its two bridges with a parapet on the open side, and between them the blast furnace, which
    hides each bridge from the other."""
    x0, y0, x1, y1 = FURNACE
    cx, cy, cut = (x0 + x1) / 2, (y0 + y1) / 2, 72
    plan = [(x0 + cut, y0), (x1 - cut, y0), (x1, y0 + cut), (x1, y1 - cut), (x1 - cut, y1), (x0 + cut, y1),
            (x0, y1 - cut), (x0, y0 + cut)]

    def ring(k: float) -> list[tuple[float, float]]:
        return [(cx + k * (x - cx), cy + k * (y - cy)) for x, y in plan]

    def storey(z0: float, z1: float, k0: float, k1: float, tex) -> Brush:
        return _aligned(P.solid_between([(*p, z0) for p in ring(k0)], [(*p, z1) for p in ring(k1)], tex))
    body = [storey(LAVA_FLOOR, 24, 1, 1, BASALT), storey(24, 200, 1, 1, BRICK)]
    crown = [storey(200, 336, 0.97, 0.62, COPPER), storey(352, 500, 0.5, 0.42, CHIMNEY)]
    bands = [storey(a, b, k, k, BRONZE) for a, b, k in ((120, 132, 1.012), (192, 204, 1.012), (336, 352, 0.66),
                                                        (500, 516, 0.46))]
    parts = [P.Prefab(world=body, detail=crown, ghost=bands)]
    for facing, edge in (("-y", y0), ("+y", y1)):  # the furnace mouths: a glow in the brick, level with it
        f = P.Frame((cx, edge, 0), facing)
        parts += [P.Prefab(ghost=[f.box(0, 1, -40, 40, 24, 112, FIRE), f.box(0, 4, -56, -40, 0, 112, BASALT),
                                  f.box(0, 4, 40, 56, 0, 112, BASALT), f.box(0, 4, -56, 56, 112, 118, BRONZE)]
                           + [f.box(1, 3, t - 2, t + 2, 24, 112, IRON) for t in (-24, -8, 8, 24)]),
                  P.decal(f.pt(0, 0, 144), facing, RUNE, 160, 40, 3, BRONZE),
                  _light(*f.pt(72, 0, 72), 190, 0.5, L.EMBER, L.STYLE_TORCH)]
    c0, c1 = CHANNEL_Y
    parts += [P.lava_pool((a, c0, LAVA_FLOOR), (b, c1, LAVA_TOP), recipe=RECIPE) for a, b in ((-496, -112), (208, 528))]
    for (a, b), open_side in ((BRIDGE_W, "-"), (BRIDGE_E, "+")):
        x = a if open_side == "-" else b - 16
        parts += [P.slab((a, c0, -12), (b, c1, 0), {"top": TREAD, "all": IRON}),
                  P.slab((x, c0, 0), (x + 16, c1, LOW), {"top": BRONZE, "all": "ef_cover_lo"})]
    # The signature jump: 220 over the lava along the west wall, straight into the anvil run.
    parts += [P.skill_gap((-424, c0, 0), "+y", 220, 128, body=BASALT),
              _light(-424, -82, 0, 300, 1.5, L.EMBER), _light(464, -82, 0, 300, 1.5, L.EMBER),
              _light(cx, -310, 470, 230, 0.45, (255, 170, 120)), _light(cx, 150, 470, 230, 0.45, (255, 170, 120)),
              _chamfer(ns, "foundry", "-x+y", 88, BRONZE), _sound(cx, cy + 200, 60, "world/forge_loop", 0.7, 768),
              _sound(-300, -82, 0, "world/lava_loop"), _sound(400, -82, 0, "world/lava_loop")]
    parts += [P.hanging((x, -576, 112), "+y", "ef_banner", 160) for x in (-420, 400)]
    return P.merge(parts)


def _crane_walk(ns: NegativeSpace) -> P.Prefab:
    """The high way through mid: up from the press hall with its gears, along the east wall, down a walled stair in the
    north."""
    x0, x1 = DECK_X
    z = CRANE_Z
    skill = {"-y": SKILL, "-x": SKILL, "top": IRON, "all": BASALT}
    return P.merge([
        P.slab((x0, -480, z - 12), (x1, 352, z), {"top": TREAD, "all": IRON}),
        P.block((x0, -480, z - 24), (x0 + 10, 256, z - 12), BRONZE),
        P.stair_flight((768, -944, 0), "+y", 128, z, IRON, walls=PLATES),
        _framed((592, -704, 84), "-y", "ef_gears", 96, 96, IRONTRIM, sill=True),
        P.stair_flight((176, 304, 0), "+x", 96, z, IRON),
        # The stair's wall: from the steps nobody looks down into the south half.
        P.slab((176, 240, 0), (x0, 256, 352), BIGSTONE),
        P.railing((x0 + 4, -480, z), (x0 + 4, -400, z), BRONZE), P.railing((x0 + 4, -272, z), (x0 + 4, 240, z), BRONZE),
        # Pig-iron steps up to the walk: 56, 112 and the deck, each a crouch-jump.
        P.slab((368, -400, 0), (x0, -336, 56), skill), P.slab((368, -336, 0), (x0, -272, 112), skill)])


def _anvil_hall(ns: NegativeSpace) -> P.Prefab:
    """Nexus A: the mine's steps, the great anvil as the site's middle, and the platform, a high hold with one stair
    and one drop."""
    x, y = ANVIL
    parts = [P.slab((-1632, 96, 0), (-1344 - 24 * i, 288 - 24 * i, 16 * (i + 1)), {"top": INLAY, "all": HALLSTONE})
             for i in range(4)]
    parts += [P.block((a - 14, 96, 324), (a + 14, 864, 352), REDCOLUMN) for a in (-1424, -976)]
    parts += [P.block((-1632, b - 14, 320), (-832, b + 14, 352), REDCOLUMN) for b in (336, 640)]
    parts += [_chamfer(ns, "anvil_hall", "+x+y", 96, BRONZE), _chamfer(ns, "anvil_hall", "+x-y", 96, BRONZE),
              P.hearth(ns.get("hearth_a"), "-x", 170, HALLSTONE, BRONZE, IRON),
              P.hanging((-832, 584, 200), "-x", "ef_god", 124, BRONZE),
              P.hanging((-1152, 864, 212), "-y", "ef_shield", 116, BRONZE)]
    # The platform: a parapet over the site; the shortcut up is a fireball jump at its open lip.
    parts += [P.slab((-1632, 736, 0), (-1488, 864, 128), {"+x": SKILL, "top": TIMBER, "all": HALLSTONE}),
              P.stair_flight((-1584, 544, 0), "+y", 96, 128, INLAY, walls=HALLSTONE),
              P.slab((-1504, 736, 128), (-1488, 800, 128 + LOW), {"top": BRONZE, "all": "ef_cover_lo"})]
    # The great anvil: a plain block to hide behind; what makes it an anvil begins over everyone's head.
    head = [P.solid_between([(x + a * 56, y + b * 28, HIGH) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))],
                            [(x + a * 88, y + b * 40, 124) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))], IRON),
            box((x - 88, y - 40, 124), (x + 88, y + 40, 146), IRON),
            P.solid_between([(x + 88, y - 32, 126), (x + 88, y + 32, 126), (x + 88, y + 32, 146),
                             (x + 88, y - 32, 146)],
                            [(x + 152, y - 5, 138), (x + 152, y + 5, 138), (x + 152, y + 5, 146),
                             (x + 152, y - 5, 146)],
                            IRON)]
    hammer = [box((x - 34, y - 58, 214), (x + 34, y + 58, 270), IRON),
              box((x - 13, y - 13, 270), (x + 13, y + 13, 352), COLUMN)]
    trim = [box((x - 90, y - 42, 120), (x + 90, y + 42, 128), BRONZE),
            box((x - 40, y - 40, 336), (x + 40, y + 40, 352), BRONZE),
            *(box((x - 37, y + a, 222), (x + 37, y + a + 14, 262), BRONZE) for a in (-61, 47)),
            box((x - 40, y - 14, 146), (x + 40, y + 14, 147), FIRE)]
    parts += [P.cover((x - 80, y - 40), (x + 80, y + 40), HIGH, SKIN), P.Prefab(detail=head + hammer, ghost=trim),
              P.floor_inlay((x, y, 0), "ef_medal", 400, "-y", BRONZE, disc=True),
              _light(x, y - 100, 176, 200, 0.6, L.EMBER), _light(x, y + 100, 176, 200, 0.6, L.EMBER)]
    parts += [P.hanging((-1632, b, 112), "+x", "ef_king", 176) for b in (400, 500)]
    parts += [P.hanging((a, 96, 128), "+y", "ef_banner", 160) for a in (-1200, -1010)]
    return P.merge(parts)


def _quench(ns: NegativeSpace) -> P.Prefab:
    """Nexus B: sunken, steps from three sides, the cistern in the middle, and a pool that storm spells electrify."""
    q = QUENCH_Z
    x, y = CISTERN
    step = {"top": COLDTILE, "all": SLATE}
    parts = [P.slab((944, 224, q), (1040 - 24 * i, 384, q + 16 * (i + 1)), step) for i in range(4)]
    parts += [P.slab((960, 640 + 24 * i, q), (1120, 736, q + 16 * (i + 1)), step) for i in range(4)]
    parts += [P.slab((1472, 64, q), (1664, 160 - 24 * i, q + 16 * (i + 1)), step) for i in range(4)]
    parts += [P.cover((x - 80, y - 80), (x + 80, y + 80), HIGH, SKIN, q),
              P.Prefab(ghost=[box((x - 68, y - 68, q + HIGH), (x + 68, y + 68, q + HIGH + 1), "*water1")]),
              P.water_pool((1440, 560, q - 16), (1648, 720, q), "*water1", (110, 200, 235)),
              _chamfer(ns, "quench", "-x-y", 96, VERDTRIM), _sound(1540, 640, q, "world/water_loop", 0.5)]
    parts += [P.decal((a, b, z), f, "vt_rune", 128, 32, 3, VERDTRIM) for a, b, z, f in
              ((1664, 240, 72, "-x"), (1664, 560, 72, "-x"), (1272, 736, 72, "-y"), (1210, 64, 72, "+y"),
               (944, 520, 72, "+x"))]
    parts += [_light(x - 100, y, 60, 130, 0.8, (150, 215, 255)), _light(x + 100, y, 60, 130, 0.8, (150, 215, 255)),
              P.vault_ribs((944, 64, q), (1664, 736, 208), "y", 224, 20, 56, 20, COLDCOLUMN)]
    parts.append(P.hanging((1528, 736, 44), "-y", "ef_serpent", 112, VERDTRIM))     # over the pool
    return P.merge(parts)


def _causeway(ns: NegativeSpace) -> P.Prefab:
    """B main: slag flows beside the way. It takes floor from the lane, not sight, and pushes a careless player's back
    to the wall. The valve window is the fast way in: a 56 sill straight to the head of the quench stair."""
    parts = [P.lava_pool((1600, -1152, LAVA_FLOOR), (1696, -448, -16), recipe=RECIPE),
             P.block((1592, -1152, 0), (1600, -448, 4), IRONTRIM),
             P.hearth(ns.get("hearth_b"), "+y", 180, IRON, COPPERTRIM, IRON),
             *(P.hanging((x, -1760, 206), "+y", "ef_gauge", 64, COPPERTRIM) for x in (1384, 1512)),
             P.hanging((1340, -128, 96), "-y", "ef_gauge", 56, VERDTRIM),
             P.Prefab(ghost=[box((1504, -388, 0), (1632, -384, 56.5), SKILL)])]
    parts += [_light(1648, y, 28, 210, 0.8, L.EMBER) for y in (-1090, -930, -770, -610, -490)]
    return P.merge(parts + [_light(1536, -560, 480, 240, 0.45, (255, 160, 110)),
                            _sound(1640, -800, 0, "world/lava_loop", 0.5, 640)])


def _halls(ns: NegativeSpace) -> P.Prefab:
    """The Wardens' side: the barracks with their picture, doors and rug; the strongroom with its kings and its round
    door, and behind mid the stone with its runes."""
    parts = [*(P.hanging((x, 464, 66), "+y", "ef_king", 108, BRONZE) for x in (-160, 272)),
             P.hanging((-832, 1312, 118), "-y", "ef_volcano", 128),
             P.hanging((-816, 1024, 112), "+y", "ef_chart", 104),
             *(_framed((x, 1312, 0), "-y", "ef_door", 78, 130, "wood_beam1") for x in (-1130, -534)),
             P.floor_inlay((-832, 1184, 0), "ef_rug", 128, "+x", TIMBER),
             _framed((-32, 896, 0), "-y", "ef_vaultdoor", 152, 152, IRONTRIM)]
    for y, f in ((592, "-y"), (656, "+y")):
        parts += [P.decal((x, y, z), f, RUNE, 128, 32, 3, BRONZE) for x in (4, 140) for z in (112, 160)]
        parts.append(_light(72, y + (-48 if f == "-y" else 48), 130, 170, 0.8, L.EMBER))
    return P.merge(parts)


# ---- Whole rooms ----

STONEWORK = D.Style(cornice=BRONZE, pilaster=COLUMN, ends=BRONZE, border=BASALT)
IRONWORK = D.Style(cornice=IRONTRIM, pilaster=IRONCOLUMN, ends=COPPERTRIM, border=IRON)
HALL = D.Style(cornice=BRONZE, cornice_size=20, pilaster=REDCOLUMN, ends=BRONZE, border=BASALT)
COOL = D.Style(cornice=VERDTRIM, pilaster=COLDCOLUMN, ends=VERDTRIM, border=SLATE)
SHORED = D.Style(cornice="wood_beam1", cornice_size=12)
EDGE = D.Style(cornice=BRONZE, cornice_size=12)
COOL_EDGE = D.Style(cornice=VERDTRIM, cornice_size=12)
STYLES = {
    "ore_gate": D.Style(cornice=BRONZE, border=BASALT, beams="wood_beam1", beam_every=160),
    "ore_yard": replace(STONEWORK, cornice_size=20),
    "slag_yard": replace(IRONWORK, beams=IRONTRIM, beam_every=224, beam_size=20),
    "crusher": replace(STONEWORK, beams="wood_beam1", beam_every=176), "press": IRONWORK,
    "crane_well": D.Style(cornice=IRONTRIM),
    "minehead": SHORED, "shoring": SHORED,
    "drift": replace(SHORED, beams="wood_beam1", beam_every=128),
    "a_main": replace(SHORED, beams="wood_beam1", beam_every=112),
    "foundry": replace(STONEWORK, cornice_size=20), "anvil_hall": HALL, "rune_hall": HALL,
    "hoard": replace(STONEWORK, bay=240),
    "bellows": D.Style(cornice=BRONZE, cornice_size=20, pilaster="wood_beam1", ends=BRONZE, bay=300, border=TIMBER,
                       beams="wood_beam1"),
    "anvil_run_w": EDGE, "anvil_run_e": EDGE, "tally": EDGE,
    "crane_s": D.Style(cornice=IRONTRIM, beams="wood_beam1", beam_every=112),
    "crane_door": D.Style(cornice=IRONTRIM),
    "causeway": replace(STONEWORK, cornice_size=28, border=None),
    "boiler_room": replace(IRONWORK, cornice=COPPERTRIM, beams="wood_beam1", beam_every=176),
    "pump_room": replace(COOL, beams="fm_timber", beam_every=224), "quench": replace(COOL, cornice_size=20, bay=224),
    "valve_room": COOL, "quench_run_w": COOL_EDGE, "quench_run_e": COOL_EDGE,
}


def _architecture(ns: NegativeSpace) -> P.Prefab:
    return P.merge([*(D.dress(ns, room, style) for room, style in STYLES.items()),
                    *(D.passage(ns, name, axis, wall, trim) for name, axis, wall, trim in PASSAGES)])


# The fires on the walls: point on the wall, direction it faces, a great one or not.
AMBER_FIRES = [
    ((-200, -1424, 136), "-y", True), ((200, -1424, 136), "-y", True), ((-384, -1500, 136), "-x", True),
    ((-664, -1760, 136), "+y", False), ((912, -1450, 136), "-x", False), ((528, -1312, 136), "-y", True),
    ((-896, -850, 136), "+x", False), ((-560, -1152, 136), "+y", False), ((-160, -1024, 136), "-x", False),
    ((-528, -736, 136), "-y", True), ((112, -1040, 136), "+x", False), ((420, -704, 136), "-y", True),
    ((420, -1152, 136), "+y", False), ((864, -850, 136), "-x", False), ((-1568, -1376, 136), "+x", True),
    ((-1400, -1696, 136), "+y", False), ((-1184, -900, 136), "-x", False), ((-1184, -600, 200), "-x", True),
    ((-1664, -640, 200), "+x", False), ((-496, -460, 144), "+x", True), ((-200, 352, 144), "-y", True),
    ((440, -576, 144), "+y", False), ((-104, -576, 144), "+y", True), ((-1632, 330, 144), "+x", True),
    ((-1400, 864, 144), "-y", True), ((-960, 864, 144), "-y", True), ((-1100, 96, 144), "+y", True),
    ((-832, 430, 144), "-x", False), ((-320, 1404, 144), "+x", True), ((320, 1404, 144), "-x", True),
    ((-1280, 1160, 144), "+x", True), ((-960, 1024, 136), "+y", False), ((-660, 1024, 136), "+y", False),
    ((-448, 600, 136), "+x", True), ((-240, 896, 136), "-y", False), ((1280, -1060, 144), "+x", True),
    ((1280, -560, 144), "+x", True), ((1664, -1480, 144), "-x", False), ((1216, -1500, 144), "+x", False),
    ((528, -200, CRANE_Z + 104), "-x", False), ((528, 180, CRANE_Z + 104), "-x", False),
]
BLUE_FIRES = [
    ((512, 600, 136), "-x", True), ((300, 896, 136), "-y", False), ((1216, 1168, 144), "-x", True),
    ((600, 1312, 144), "-y", True), ((900, 1312, 144), "-y", True), ((870, 1024, 136), "+y", False),
    ((1664, -230, 136), "-x", False), ((1280, -224, 136), "+x", False), ((944, 600, 72), "+x", True),
    ((1320, 64, 72), "+y", True), ((1664, 320, 72), "-x", True), ((1400, 736, 72), "-y", True),
]


def _fires(ns: NegativeSpace) -> P.Prefab:
    return D.fires(AMBER_FIRES, RECIPE, L.TORCH) + D.fires(BLUE_FIRES, RECIPE, L.WITCH_FIRE)


# Fill light by room: colour and strength (x the recipe's), and for rooms with something solid in the middle where the
# lights hang. Weak fills belong to small rooms and to those with a fire of their own.
# The torches are orange enough: the fills are only a little warmer than white, so copper, brick, wood and iron
# keep their own colours.
AMBER, HEARTH, CAVE, ICE = (255, 228, 198), (255, 218, 182), (255, 234, 212), (208, 228, 255)
FILL = {
    "ore_gate": (AMBER, 1.15), "gate_w": (AMBER, 0.5), "gate_e": (AMBER, 0.6), "ore_yard": (CAVE, 1.4),
    "slag_yard": (HEARTH, 1.3),
    "crusher": (AMBER, 1.0), "tally": (AMBER, 1.35), "ore_cut": (AMBER, 0.75), "slag_cut": (AMBER, 0.95),
    "press": (AMBER, 0.85),
    "adit": (CAVE, 1.0), "minehead": (CAVE, 1.0), "timber_cut": (CAVE, 1.3), "drift": (CAVE, 0.8),
    "shoring": (CAVE, 0.85),
    "a_main": (CAVE, 1.6), "anvil_hall": (AMBER, 0.8), "anvil_run_w": (AMBER, 1.2), "anvil_run_e": (AMBER, 1.2),
    "a_north": (AMBER, 0.8),
    "foundry": (HEARTH, 0.95), "f_n": (HEARTH, 0.45), "f_se": (HEARTH, 1.0), "hoard": (HEARTH, 0.85),
    "hoard_w": (AMBER, 1.2),
    "rune_hall": (AMBER, 1.0), "hall_w": (AMBER, 0.8), "hall_e": (AMBER, 0.5), "bellows": (AMBER, 1.05),
    "causeway": (HEARTH, 1.1), "boiler_room": (HEARTH, 0.85), "culvert": (HEARTH, 1.5),
    "pump_tunnel": (HEARTH, 1.7), "pump_bend": (HEARTH, 0.8), "pump_mouth": (HEARTH, 1.4),
    "pump_room": (ICE, 0.95), "hoard_e": (ICE, 0.7), "quench": (ICE, 0.95), "b_north": (ICE, 0.7),
    "b_main": (ICE, 0.7), "quench_run_w": (ICE, 1.5), "quench_run_e": (ICE, 1.3), "crane_s": (AMBER, 1.4),
    "valve_room": (ICE, 1.0),
    "cause_n": (L.NEUTRAL, 0.6),
}
FILL_AT = {
    "foundry": [(-330, -420), (-330, 230), (340, -420), (340, 140), (60, -440), (30, 270)],
    "anvil_hall": [(-1430, 220), (-1000, 200), (-1500, 500), (-920, 480), (-1330, 720), (-1080, 730), (-1556, 640)],
    "crusher": [(-760, -940), (-300, -940)], "press": [(180, -1040), (480, -1020), (560, -820)],
    "hoard": [(-280, 640), (72, 540), (72, 790), (380, 640)], "minehead": [(-1340, -1580), (-1440, -1320)],
    "shoring": [(-1280, -700), (-1560, -480), (-1290, -470), (-1560, -740)], "rune_hall": [(-160, 1300), (160, 1300)],
    "quench": [(1080, 160), (1060, 640), (1560, 260), (1540, 560), (1290, 260)],
    "causeway": [(1340, -1080), (1540, -900), (1340, -520)],
    "boiler_room": [(1330, -1560), (1540, -1340)], "pump_room": [(500, 1150), (800, 1180), (1100, 1160)],
    "drift": [(-1296, -1100), (-1280, -900)],
}
NO_FILL = (*SKY_BOXES, "channel", "trench", "basin", "valve_window", "crane_well", "hearth_a", "hearth_b")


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
    L.light(m, (784, -1060, 240), L.Fixture(143, RECIPE.fill.wait), AMBER)  # the crane well, over its stair's foot
    for (x, y), z, site in ((ANVIL, 0, "A"), (CISTERN, QUENCH_Z, "B")):
        for dy in (-160, 180):
            L.site_light(m, (x, y + dy, z), site, RECIPE, 200)
