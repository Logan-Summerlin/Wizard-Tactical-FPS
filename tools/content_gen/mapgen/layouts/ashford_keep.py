"""Ashford Keep, a castle stormed at golden hour (`sky_gold`), half outdoors: two teams on one axis, a bailey between
them and a site on either hand. The plainest of the five maps, since every player sees it first.

The A lane crosses the ward, the gatehouse and the tilt yard to the chapel court; the B lane goes through the kitchen
and the undercroft up into the great hall; mid is the bailey behind its broken curtain wall, with the rampart above.
The yards are bare ground: whatever stands in one is in COVER, with the reason it stands there."""

import dataclasses
import math

from .. import dressing as D, lighting as L, prefabs as P
from ..brushes import box, prism
from ..mapfile import MapFile, point_entity
from ..negspace import NegativeSpace, Walls
from ..textures import texture_size

NAME = "ashford_keep"
TITLE = "Ashford Keep"
SKY = "sky_gold"

# The yards' wall tops and the roofs' level: one open sky lies over the whole castle above it.
ROOF_Z = 288
SKY_Z = 896
WALK_Z = 176        # the rampart walk
CRYPT_Z = -128      # the cellar and the undercroft
ENV_MINS = (-1904, -1856, -192)
ENV_MAXS = (1808, 1728, SKY_Z + 16)
SKY_BOX = ((-1888, -1840, ROOF_Z), (1792, 1712, SKY_Z))

# Golden hour with the painted sky's sun (sky_gold: azimuth 140). The disc hangs at 20 degrees; the
# light falls steeper, or every yard floor would lie in the shadow of its own wall.
SUN = {**L.GOLDEN_HOUR.sun, "angle": 320, "pitch": -44, "_light": 190, "_ambient": 540, "_color": (255, 208, 148)}
# The yards' recipe: a bright sky dome and light floor keep the shaded floors readable.
OUT = dataclasses.replace(L.GOLDEN_HOUR, minlight=96, sun=SUN, fixtures={
    "torch": L.Fixture(150, 0.8), "great_torch": L.Fixture(130, 0.8), "site": L.Fixture(130, 0.7)})
IN = dataclasses.replace(L.INDOOR, fill=L.Fixture(205, 0.45))
# Fire is paler here than the kit's torches, or it paints sandstone, oak and brick one red.
FIRE = (255, 196, 132)
# The hall and the undercroft are lit by witch fire: Nexus B is the cool site.
MOON = (204, 216, 255)

# The one cover of the map; what a pier is above its foot goes with its room.
SKIN = P.Skin("ak_cover_hi", "ak_cover_lo", "ak_sandstone", "ak_quoin")
SHAFTS = {"undercroft": "ak_cryptshaft", "hall": "ak_hallshaft", "armoury": "ak_column"}
STEPS = {"top": "ak_walk", "all": "ak_sandstone"}
CURTAIN = {"top": "ak_flagstone", "all": "ak_curtain"}

# Themes: (floor, wall, ceiling). A yard's wall is the castle's; the buildings round it have their own, in FACADES.
BASE = ("ak_base", 64)
BARBICAN = ("ak_yard", Walls("ak_bigstone", BASE, ("ak_zigzag", 32)), "ak_timber")
STREET = ("ak_setts", Walls("ak_bigstone", BASE), "ak_timber")
LISTS = ("ak_sand", Walls("ak_curtain", ("ak_hoarding", 64)), "ak_timber")
COURT = ("ak_court", Walls("ak_bigstone", BASE, ("ak_frieze", 64)), "ak_timber")
BAILEY = ("ak_mossflag", Walls("ak_curtain", BASE, ("ak_bead", 32)), "ak_timber")
GARDEN = ("ak_herring", Walls("ak_oldwall", BASE, ("ak_leaf", 32)), "ak_timber")
WALK = ("ak_walk", "ak_bigstone", "ak_timber")
# The Covenant's side: rough stone, ochre, brick and red.
GATE = ("ak_gatefloor", Walls("ak_rustic", BASE), "ak_web")
GUARD = ("ak_planks", Walls("ak_ochre", ("ak_dado", 64)), "ak_joists")
POSTERN = ("ak_flagstone", Walls("ak_rubble", BASE), "ak_web")
KITCHEN = ("ak_kitchfloor", Walls("ak_brick", ("ak_glazed", 64)), "ak_planks")
LARDER = ("ak_brickfloor", Walls("ak_plaster", ("ak_dado", 64)), "ak_joists")
# The Wardens' side: oak, limewash, damask and blue.
SOLAR = ("ak_inlay", Walls("ak_damask", ("ak_dado", 64), ("ak_knotfrieze", 64)), "ak_bluecoffer")
ARMS = ("ak_hexfloor", Walls("ak_panel", ("ak_hallbase", 64), ("ak_coats", 64)), "ak_ceilboard")
LODGE = ("ak_pamment", Walls("ak_lime", ("ak_dadoblue", 64)), "ak_joists")
STORE = ("ak_oldboards", Walls("ak_batten", BASE), "ak_joists")
CLOISTER = ("ak_cloistile", Walls("ak_plaster", ("ak_arcade", 64)), "ak_joists")
# The two great rooms, warm by Nexus A and cool over Nexus B, and what leads to B.
CHAPEL = ("ak_chapeltile", Walls("ak_lined", ("ak_arcade", 64), ("ak_vinefrieze", 64)), "vt_stars")
HALL = ("ak_marble", Walls("ak_ashlar", ("ak_hallbase", 64), ("ak_hallfrieze", 64)), "ak_goldbeam")
BUTTERY = ("ak_oldboards", Walls("ak_nogging", ("ak_dado", 64)), "ak_ceilboard")
CELLAR = ("ak_cellarfloor", Walls("ak_cellar", ("ak_cryptbase", 64)), "ak_cryptweb")
CRYPT = ("ak_cryptfloor", Walls("ak_crypt", ("ak_cryptbase", 64)), "ak_cryptweb")
HEARTH = ("ef_ember", "ef_brick", "ef_brick")

# Yards, open to the sky: name, mins (x, y, z), maxs (x, y), theme.
YARDS = [
    ("barbican", (-1760, -352, 0), (-1312, 352), BARBICAN),
    ("ward", (-1760, -1088, 0), (-928, -448), STREET),
    ("tilt", (-1312, -1664, 0), (-256, -1152), LISTS),
    ("court", (-160, -1664, 0), (704, -928), COURT),
    ("bailey", (-448, -512, 0), (448, 512), BAILEY),
    ("stair_w", (-896, -832, 0), (-632, -672), WALK),
    ("landing_w", (-632, -832, WALK_Z), (-288, -672), WALK),
    ("ramp_w", (-448, -672, WALK_Z), (-64, -512), WALK),
    ("ramp_back", (-224, -832, WALK_Z), (224, -672), WALK),
    ("ramp_e", (64, -672, WALK_Z), (448, -512), WALK),
    ("landing_e", (288, -832, WALK_Z), (600, -672), WALK),
    ("stair_e", (600, -832, 0), (864, -672), WALK),
    ("balcony", (464, -928, WALK_Z), (592, -832), WALK),
    ("garden", (896, -1088, 0), (1664, -448), GARDEN),
]

# Rooms under a roof: name, mins, maxs, theme.
ROOMS = [
    ("gatehouse", (-1728, -1536, 0), (-1440, -1152, 240), GATE),
    ("guardroom", (-832, -640, 0), (-544, -272, 208), GUARD),
    ("postern", (-448, -1152, 0), (-288, -512, 144), POSTERN),
    ("cloister", (64, -928, 0), (224, -512, 144), CLOISTER),
    ("chapel", (736, -1568, 0), (1216, -1184, 272), CHAPEL),
    ("lodge", (544, -640, 0), (832, -272, 208), LODGE),
    ("keep", (1264, -352, 0), (1680, 352, 256), SOLAR),
    ("kitchen", (-1536, 448, 0), (-928, 1024, 240), KITCHEN),
    ("larder", (-832, 304, 0), (-544, 896, 208), LARDER),
    ("hatch_stair", (-816, 896, CRYPT_Z), (-656, 1120, 160), CELLAR),
    ("hatch_foot", (-816, 1120, CRYPT_Z), (-656, 1248, 16), CELLAR),
    ("cellar_stair", (-1504, 1024, CRYPT_Z), (-1312, 1216, 160), CELLAR),
    ("cellar", (-1536, 1216, CRYPT_Z), (-1152, 1632, 48), CELLAR),
    ("undercroft", (-1152, 1248, CRYPT_Z), (-352, 1632, 64), CRYPT),
    ("crypt_stair", (-352, 1456, CRYPT_Z), (-96, 1632, 176), CRYPT),
    ("hall", (-96, 832, 0), (768, 1664, 272), HALL),
    ("buttery", (-240, 544, 0), (80, 800, 176), BUTTERY),
    ("armoury", (896, 448, 0), (1664, 1088, 224), ARMS),
    ("store", (544, 304, 0), (832, 768, 208), STORE),
    ("kitchen_fire", (-1592, 656, 40), (-1536, 816, 168), HEARTH),
    ("solar_fire", (1680, -80, 40), (1736, 80, 168), HEARTH),
]

# Doorways: name, mins, maxs, the axis the opening spans.
DOORS = [
    ("cov_s", (-1744, -448, 0), (-1552, -352, 176), "x"),
    ("cov_n", (-1520, 352, 0), (-1328, 448, 176), "x"),
    ("gate_n", (-1696, -1152, 0), (-1472, -1088, 208), "x"),
    ("gate_e", (-1440, -1376, 0), (-1312, -1184, 192), "y"),
    ("a_gate", (-256, -1632, 0), (-160, -1440, 192), "y"),
    ("guard_w", (-928, -640, 0), (-832, -480, 176), "y"),
    ("guard_e", (-544, -496, 0), (-448, -304, 176), "y"),
    ("ramp_door_w", (-928, -832, 0), (-896, -672, 176), "y"),
    ("ramp_door_e", (864, -832, 0), (896, -672, 176), "y"),
    ("ne_door", (704, -1088, 0), (896, -928, 176), "y"),
    ("portal", (704, -1472, 0), (736, -1280, 192), "y"),
    ("sacristy", (1024, -1184, 0), (1184, -1088, 160), "x"),
    ("lodge_e", (832, -640, 0), (896, -480, 176), "y"),
    ("lodge_w", (448, -496, 0), (544, -304, 176), "y"),
    ("keep_s", (1280, -448, 0), (1456, -352, 176), "x"),
    ("keep_n", (1488, 352, 0), (1664, 448, 176), "x"),
    ("larder_w", (-928, 736, 0), (-832, 896, 176), "y"),
    ("larder_e", (-544, 304, 0), (-448, 496, 176), "y"),
    ("buttery_s", (-240, 512, 0), (-80, 544, 176), "x"),
    ("hall_s", (-80, 800, 0), (80, 832, 176), "x"),
    ("hall_e", (768, 896, 0), (896, 1088, 192), "y"),
    ("store_e", (832, 592, 0), (896, 752, 176), "y"),
    ("store_w", (448, 304, 0), (544, 496, 176), "y"),
]
# Openings without a door volume of their own (stair heads and feet, the mouths of the covered ways) that get an arch
# too: the middle of the sill, the axis the opening spans, width, height, depth.
OPENINGS = [((-736, 904, 0), "x", 160, 160, 16), ((-736, 1240, CRYPT_Z), "x", 160, 144, 16),
            ((-104, 1544, 0), "y", 176, 176, 16), ((-344, 1544, CRYPT_Z), "y", 176, 192, 16),
            *(((x, y, 0), "x", 160, 144, 16) for x, y in ((-368, -520), (-368, -1144), (144, -520), (144, -920)))]
DOOR_THEME = ("ak_flagstone", "ak_sandstone", "ak_sandstone")
# Doorways of finer or darker stone than the castle's common sandstone: the chapel's and the hall's, and those below.
DOOR_STONE = {**dict.fromkeys(("portal", "sacristy", "ne_door", "hall_s", "hall_e"), "ak_ashlar"),
              **dict.fromkeys(("keep_s", "keep_n", "store_w", "lodge_w", "lodge_e"), "ak_keepstone")}

# The ward is a street: (side of the yard, from, to, ground floor, bays of the upper storey, roof).
HOUSES = [
    ("-x", -1088, -704, "ak_ochre", "ak_bay_cross", "ak_rooftile"),
    ("-x", -704, -448, "ak_bigstone", "ak_bay_herr", "ak_slate"),
    ("+x", -1088, -832, "ak_brick", "ak_bay_knee", "ak_oldtile"),
    ("+x", -832, -448, "ak_bigstone", "ak_bay_cross", "ak_rooftile"),
    ("-y", -1760, -1440, "ak_bigstone", "ak_bay_herr", "ak_slate"),
    ("-y", -1440, -1184, "ak_plaster", "ak_bay_cross", "ak_thatch"),
    ("-y", -1184, -928, "ak_shopfront", "ak_bay_knee", "ak_rooftile"),
    ("+y", -1760, -1520, "ak_bigstone", "ak_bay_cross", "ak_rooftile"),
    ("+y", -1520, -1216, "ak_nogging", "ak_bay_herr", "ak_oldtile"),
    ("+y", -1216, -928, "ak_ochre", "ak_bay_knee", "ak_slate"),
]
STOREY_Z = 208      # where their upper storeys begin
# Stretches of wall that belong to another building than the rest: area -> (side, from, to, walls).
FACADES = {
    "barbican": [("+y", -1760, -1312, Walls("ak_brick", BASE, ("ak_zigzag", 32)))],
    "ward": [(side, lo, hi, Walls(ground, BASE)) for side, lo, hi, ground, *_ in HOUSES],
    "tilt": [("+y", -1312, -256, Walls("ak_oldwall", ("ak_hoarding", 64)))],
    # The chapel's west front, and the cloister range opposite the outer wall.
    "court": [("+x", -1664, -928, Walls("ak_ashlar", ("ak_arcade", 64), ("ak_vinefrieze", 64))),
              ("+y", -160, 704, Walls("ak_ochre", BASE, ("ak_frieze", 64)))],
    # The Wardens' tower in the east, the great hall's range in the north.
    "bailey": [("+x", -512, 512, Walls("ak_keepstone", ("ak_hallbase", 64), ("ak_bead", 32))),
               ("+y", -448, 448, Walls("ak_lime", BASE, ("ak_bead", 32)))],
    "garden": [("+y", 896, 1664, Walls("ak_keepstone", ("ak_hallbase", 64), ("ak_leaf", 32))),
               ("+x", -1088, -448, Walls("ak_diaper", BASE, ("ak_leaf", 32))),
               ("-y", 896, 1664, Walls("ak_ashlar", ("ak_arcade", 64), ("ak_leaf", 32)))],
    "kitchen": [("-x", 592, 880, Walls("ak_glazed"))],      # tiles round the fire
}
FINE_STONE = ("ak_keepstone", "ak_ashlar")      # walls whose battlements are of their own stone

SITE_A = ((96, -1536, 0), (608, -1088, 128))
SITE_B = ((208, 1024, 0), (720, 1472, 128))
COV_ZONE = ((-1760, -352, 0), (-1312, 352, 128))
WAR_ZONE = ((1264, -352, 0), (1680, 352, 128))
SPAWN_ROW = (-160, -80, 0, 80, 160)
COV_X = -1536
WAR_X = 1504
COV_EXITS = ((-1424, 400), (-1648, -400))  # to the kitchen, to the ward
WAR_EXITS = ((1576, 400), (1368, -400))    # to the armoury, to the garden

# Everything that stands on a floor: corner, opposite corner, height, floor.
LOW, HIGH = P.COVER_CROUCH, P.COVER_STAND
COVER = [
    # The ward and the garden, the forks of either team: one block from which both doors toward the enemy are held.
    ((-1248, -752), (-1120, -704), HIGH, 0), ((1120, -752), (1248, -704), HIGH, 0),
    # The tilt yard: the barrier hides a crouching push from the gate's long view; contact cover on either side of it.
    ((-1008, -1328), (-752, -1296), LOW, 0), ((-880, -1552), (-784, -1504), HIGH, 0),
    ((-528, -1376), (-432, -1328), HIGH, 0),
    # Nexus A: cover inside the gate, the founder's monument (the site's middle), the seed's two low shields.
    ((-32, -1424), (16, -1296), HIGH, 0), ((208, -1488), (304, -1392), HIGH, 0),
    ((400, -1472), (528, -1440), LOW, 0), ((152, -1264), (184, -1136), LOW, 0),
    # The chapel: an altar on the portal's axis, the Wardens' low hold.
    ((912, -1440), (944, -1312), LOW, 0),
    # Mid: on each side of the curtain wall one place to stand, across the line on which both teams would see each
    # other as they come in, and one to crouch that faces the other opening.
    ((-272, 80), (-176, 176), HIGH, 0), ((-272, -328), (-240, -200), LOW, 0),
    ((176, -304), (272, -176), HIGH, 0), ((240, 248), (272, 376), LOW, 0),
    # The rampart: one low wall on each side of the watch tower.
    ((-288, -672), (-224, -624), LOW, WALK_Z), ((224, -672), (288, -624), LOW, WALK_Z),
    # Nexus B: cover off the undercroft stair and off the south door, the high table (the site's middle) and a low
    # wall that lets a Warden hold from the east.
    ((32, 1360), (80, 1488), HIGH, 0), ((144, 944), (240, 992), HIGH, 0),
    ((384, 1136), (544, 1184), HIGH, 0), ((592, 1232), (624, 1360), LOW, 0),
]
# Piers from floor to ceiling: middle, size, room. The screens hide one door of a small room from the other.
PIERS = [
    ((-688, -480), (32, 144), "guardroom"), ((688, -480), (32, 144), "lodge"),
    ((-672, 592), (144, 32), "larder"), ((688, 560), (144, 32), "store"),
    *(((x, y), (56, 56), "undercroft") for x in (-960, -576) for y in (1376, 1504)),
    *(((x, y), (56, 56), "hall") for x in (240, 656) for y in (1072, 1424)),
    *(((x, 784), (64, 64), "armoury") for x in (1136, 1424)),
]
# Fill lights of the rooms that need more than one in the middle: a screen stands there, or the ceiling is low.
FILL_AT = {"postern": ((-368, -1040), (-368, -832), (-368, -624)), "cloister": ((144, -824), (144, -616)),
           "guardroom": ((-770, -456), (-600, -456)), "lodge": ((600, -456), (770, -456)),
           "larder": ((-688, 450), (-688, 740)), "store": ((688, 430), (688, 660))}
FOUNDER = (256, -1440)      # the knight on the monument
RELIQUARY = (528, -1204)    # the tomb house the balcony's jump lands on

# Bot hints: (kind, team, x, y[, floor z]).
HINTS = [
    (P.PLANT, P.BOTH, 352, -1312), (P.PLANT, P.BOTH, 224, -1184),
    (P.COVER, P.WARDENS, 640, -1000), (P.COVER, P.WARDENS, 640, -1600), (P.COVER, P.WARDENS, 980, -1376),
    (P.COVER, P.COVENANT, -64, -1360), (P.COVER, P.COVENANT, 160, -1440),
    (P.RETAKE, P.WARDENS, 800, -1008), (P.RETAKE, P.WARDENS, 1040, -1376),
    (P.PLANT, P.BOTH, 464, 1248), (P.PLANT, P.BOTH, 304, 1376),
    (P.COVER, P.WARDENS, 704, 1600), (P.COVER, P.WARDENS, 660, 1296), (P.COVER, P.WARDENS, 280, 960),
    (P.COVER, P.COVENANT, 0, 1424), (P.COVER, P.COVENANT, 464, 1220),
    (P.RETAKE, P.WARDENS, 832, 992), (P.RETAKE, P.WARDENS, 0, 760),
    (P.CHOKE, P.BOTH, 0, 192), (P.CHOKE, P.BOTH, 0, -200), (P.CHOKE, P.BOTH, -208, -1536),
    (P.CHOKE, P.BOTH, -120, 1544),
    (P.SNIPER, P.BOTH, -1200, -1250), (P.SNIPER, P.BOTH, -300, -600, WALK_Z), (P.SNIPER, P.BOTH, 300, -600, WALK_Z),
]


def negative_space() -> NegativeSpace:
    """The air players move through (the report's rooms, yards and doorways)."""
    return _air(yards_open=True)


def _air(yards_open: bool) -> NegativeSpace:
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture=SKY, filler="ak_sandstone")
    top = SKY_Z if yards_open else ROOF_Z
    areas = [(name, mins, (x1, y1, top), theme, yards_open) for name, mins, (x1, y1), theme in YARDS]
    for name, mins, maxs, (floor, wall, ceil), sky in areas + [(*room, False) for room in ROOMS]:
        # Where boxes overlap the first one's textures show: a strip of air along a wall gives it another face.
        for i, (side, lo, hi, front) in enumerate([] if yards_open else FACADES.get(name, [])):
            ns.add(f"{name}_front{i}", *_along(mins, maxs, side, lo, hi), floor=floor, wall=front, ceil=ceil)
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil, sky=sky)
    for name, mins, maxs, _ in DOORS:
        floor, wall, ceil = DOOR_THEME
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil)
    if not yards_open:
        ns.add("sky", *SKY_BOX, floor="ak_rooftile", wall=SKY, ceil=SKY, sky=True)
    return ns


def _along(mins, maxs, side: str, lo: float, hi: float) -> tuple[list[float], list[float]]:
    """The air within 1 unit of a box's wall on ``side``, from ``lo`` to ``hi`` along it."""
    a, b, k = list(mins), list(maxs), "xy".index(side[1])
    a[1 - k], b[1 - k] = lo, hi
    if side[0] == "-":
        b[k] = a[k] + 1
    else:
        a[k] = b[k] - 1
    return a, b


def build() -> MapFile:
    """The whole map: solid shell, gameplay entities, structure, cover, architecture, fire and light."""
    m = MapFile(TITLE)
    ns = negative_space()
    m.world(_air(yards_open=False).build())
    _gameplay(m)
    _structure(m)
    _wall_tops(m, ns)
    _place(m, [P.cover(a, b, h, SKIN, z) for a, b, h, z in COVER]
           + [P.pier(at, size, ns.get(room).mins[2], ns.get(room).maxs[2],
                     SKIN._replace(shaft=SHAFTS.get(room, SKIN.shaft))) for at, size, room in PIERS])
    for parts in (_curtain_wall(), _doors(), _rampart(), _yards(ns), _court(), _rooms(ns), _fires(), _skyline()):
        _place(m, parts)
    _lighting(m, ns)
    return m


# ---- Helpers ----

def _place(m: MapFile, parts: list[P.Prefab]) -> None:
    """Put an area's parts in the map as one detail entity."""
    P.merge(parts).place(m)


def _block(x0, y0, z0, x1, y1, z1, tex) -> P.Prefab:
    return P.block((x0, y0, z0), (x1, y1, z1), tex)


def _ring(x: float, y: float, r: float, sides: int, phase: float = 0.0) -> list[tuple[float, float]]:
    turn = [math.radians(phase + 360 * i / sides) for i in range(sides)]
    return [(x + r * math.cos(a), y + r * math.sin(a)) for a in turn]


def _cone(x: float, y: float, r0: float, r1: float, z0: float, z1: float, tex, sides: int = 8) -> P.Prefab:
    """An upright frustum: spires, tent roofs, cypresses."""
    return P.Prefab(detail=[P.frustum(x, y, z0, z1, r0, r1, tex, sides)])


def _pyramid(x0, y0, x1, y1, z0, z1, tex) -> P.Prefab:
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    lo = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)]
    hi = [(cx + (x - cx) * 0.04, cy + (y - cy) * 0.04, z1) for x, y, _ in lo]
    return P.Prefab(detail=[P.solid_between(lo, hi, tex)])


def _flag(x: float, y: float, z: float, cloth: str) -> P.Prefab:
    return P.Prefab(ghost=[box((x - 2, y - 2, z), (x + 2, y + 2, z + 88), "metal_plate1"),
                           box((x + 2, y - 1, z + 50), (x + 58, y + 1, z + 84), cloth)])


def _merlons(lo: float, hi: float) -> list[float]:
    """Where 32-wide merlons start on a battlement from ``lo`` to ``hi``: one at each corner, about 72 apart."""
    count = max(2, round((hi - lo) / 72))
    return [lo + (hi - lo - 32) * i / (count - 1) for i in range(count)]


def _tower(x0, y0, x1, y1, top: float, spire: float = 0, roof="ak_rooftile", stone="ak_bigstone") -> P.Prefab:
    """A square tower on the roofs: string courses, a corbelled battlement, a spire if asked for."""
    trim = stone if stone in FINE_STONE else "ak_sandstone"
    out = _block(x0, y0, ROOF_Z, x1, y1, top, stone)
    out += _block(x0 - 6, y0 - 6, (ROOF_Z + top) / 2, x1 + 6, y1 + 6, (ROOF_Z + top) / 2 + 12, trim)
    out += _block(x0 - 12, y0 - 12, top - 24, x1 + 12, y1 + 12, top, trim)
    for x in _merlons(x0 - 12, x1 + 12):
        for y in (y0 - 12, y1 - 4):
            out += _block(x, y, top, x + 32, y + 16, top + 32, trim)
    for y in _merlons(y0 - 12, y1 + 12)[1:-1]:
        for x in (x0 - 12, x1 - 4):
            out += _block(x, y, top, x + 16, y + 32, top + 32, trim)
    if spire:
        out += _pyramid(x0 + 4, y0 + 4, x1 - 4, y1 - 4, top, top + spire, roof)
    return out


def _round_tower(x: float, y: float, r: float, z0: float, top: float, cone: float, roof="ak_rooftile",
                 stone="ak_sandstone", head="ak_bigstone") -> P.Prefab:
    """A round tower with a corbelled head under a tiled cone (rounder if it stands on the ground)."""
    sides = 8 if z0 else 12
    det = [prism((x, y), r, sides, z0, top, stone), prism((x, y), r + 8, sides, top - 40, top, head)]
    return P.Prefab(detail=det) + _cone(x, y, r + 18, 2, top, top + cone, roof, sides)


def _timber_house(x0, y0, x1, y1, eaves: float, ridge_z: float, front: str, roof="ak_rooftile",
                  wall="ak_plaster") -> P.Prefab:
    """A half-timbered house on the roofs, its gable and lit windows on the ``front`` side."""
    out = _block(x0, y0, ROOF_Z, x1, y1, eaves, wall)
    ridge = "x" if front in ("+x", "-x") else "y"
    out += P.gable_roof((x0, y0, eaves), (x1, y1, ridge_z), ridge, roof, wall)
    centre = {"-x": (x0, (y0 + y1) / 2), "+x": (x1, (y0 + y1) / 2), "+y": ((x0 + x1) / 2, y1),
              "-y": ((x0 + x1) / 2, y0)}[front]
    f = P.Frame((*centre, ROOF_Z), front)
    half = ((y1 - y0) if ridge == "x" else (x1 - x0)) / 2
    high = eaves - ROOF_Z
    for t in (-half, -half / 3 - 4, half / 3 - 4, half - 8):
        out.detail.append(f.box(0, 5, t, t + 8, 0, high, "ak_timber"))
    for z in (0, high - 8):
        out.detail.append(f.box(0, 6, -half, half, z, z + 8, "ak_timber"))
    for t in (-half * 2 / 3, 0, half * 2 / 3):
        out += P.hanging(f.pt(0, t, 14), front, "ak_casement", high - 28)
    return out


def _frame(run: D.Run, z0: float, z1: float) -> P.Prefab:
    """Half-timbering on a stretch of wall between two heights: sill, head and a stud about every 96."""
    f = P.Frame(run.point((run.lo + run.hi) / 2, z0), run.facing)
    half, high = run.length / 2, z1 - z0
    bays = max(1, round(run.length / 96))
    out = P.Prefab(ghost=[f.box(0, 6, -half, half, 0, 10, "ak_timber"),
                          f.box(0, 6, -half, half, high - 10, high, "ak_timber")])
    for i in range(bays + 1):
        t = max(5 - half, min(half - 5, -half + run.length * i / bays))
        out.ghost.append(f.box(0, 4, t - 5, t + 5, 10, high - 10, "ak_timber"))
    return out


def _timber_frame(ns: NegativeSpace, room: str, z0: float) -> P.Prefab:
    """Half-timbering on all walls of a room from a height up to its ceiling."""
    top = ns.get(room).maxs[2]
    return P.merge(_frame(run, z0, top) for run in D.wall_runs(ns, room, z0, top, 24))


def _houses(ns: NegativeSpace) -> P.Prefab:
    """The upper storeys of the ward's houses: braced bays, every other one with a lit window, under tiled, slated or
    thatched eaves; a buttress of dressed stone where two houses meet."""
    out = P.Prefab()
    high = ROOF_Z - STOREY_Z
    eaves = [(26, high - 12), (26, high - 6), (-72, high + 48), (-72, high - 12)]
    walls = {run.side: run for run in D.wall_runs(ns, "ward", STOREY_Z, ROOF_Z)}
    for side, lo, hi, _, bay, roof in HOUSES:
        run = dataclasses.replace(walls[side], lo=lo, hi=hi)
        f = P.Frame(run.point((lo + hi) / 2, STOREY_Z), run.facing)
        out += _frame(run, STOREY_Z, ROOF_Z)
        out.ghost.append(f.prism_t(eaves, -run.length / 2, run.length / 2, roof))
        bays = round(run.length / 96)
        wide = run.length / bays
        for i in range(bays):
            at, lit = lo + wide * (i + 0.5), i % 2 == 1
            out += P.decal(run.point(at, STOREY_Z), run.facing, "ak_bay_open" if lit else bay, wide, high, 2,
                           "ak_timber")
            if lit:
                out += P.hanging(run.point(at, STOREY_Z + 14), run.facing, "ak_casement", 54)
        if lo > walls[side].lo:
            out += P.pilaster(run.point(lo, 0), run.facing, STOREY_Z, 24, "ak_quoin", "ak_sandstone")
    return out


# ---- Structure ----

def _gameplay(m: MapFile) -> None:
    """Spawns, buy zones, the two Nexus sites and the bots' hints."""
    _place(m, [
        P.spawns("covenant", [(COV_X, y) for y in SPAWN_ROW], COV_EXITS), P.buy_zone(*COV_ZONE, "covenant"),
        P.spawns("wardens", [(WAR_X, y) for y in SPAWN_ROW], WAR_EXITS), P.buy_zone(*WAR_ZONE, "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"), P.sandbox_start((-300, 0, 0), 0), P.hints(HINTS)])


def _structure(m: MapFile) -> None:
    """Stairs (world brushes: players and the navmesh stand on them)."""
    _place(m, [P.stair_flight((-896, -752, 0), "+x", 160, WALK_Z, STEPS),
               P.stair_flight((864, -752, 0), "-x", 160, WALK_Z, STEPS),
               P.stair_flight((-1408, 1216, CRYPT_Z), "-y", 192, -CRYPT_Z, "ak_crypt"),
               P.stair_flight((-736, 1088, CRYPT_Z), "-y", 160, -CRYPT_Z, "ak_crypt"),
               P.stair_flight((-352, 1544, CRYPT_Z), "+x", 176, -CRYPT_Z, "ak_crypt", landing=64)])


def _doors() -> list[P.Prefab]:
    """Every doorway is a shallow arch in a stone frame."""
    out = []
    for centre, across, width, height, depth in OPENINGS:
        stone = "ak_crypt" if centre[2] == CRYPT_Z else "ak_sandstone"
        out.append(P.doorway(centre, across, width, height, depth, stone, stone))
    for name, (x0, y0, z0), (x1, y1, z1), across in DOORS:
        width, depth = (x1 - x0, y1 - y0) if across == "x" else (y1 - y0, x1 - x0)
        out.append(P.doorway(((x0 + x1) / 2, (y0 + y1) / 2, z0), across, width, z1 - z0, depth, "ak_sandstone",
                             DOOR_STONE.get(name, "ak_sandstone")))
    return out


def _wall_tops(m: MapFile, ns: NegativeSpace) -> None:
    """Battlements round the yards over a string course (the ward has eaves), and a player clip above every wall."""
    out = P.Prefab()
    for name, *_ in YARDS:
        for run in D.wall_runs(ns, name, ROOF_Z - 16, ROOF_Z, 16):
            f = P.Frame(run.point((run.lo + run.hi) / 2, ROOF_Z), P.OPPOSITE[run.facing])
            half = run.length / 2
            fronts = [front.field for side, *_, front in FACADES.get(name, []) if side == run.side]
            stone = fronts[0] if fronts and fronts[0] in FINE_STONE else "ak_sandstone"
            out.world.append(f.box(0, 16, -half, half, 0, SKY_Z - ROOF_Z, "clip"))
            if name == "ward":
                continue
            if ns.get(name).mins[2] == 0:
                out.ghost.append(f.box(-4, 0, -half, half, -12, 0, stone))
            count = max(1, int(run.length // 88))
            for i in range(count):
                c = -half + run.length * (i + 0.5) / count
                out.detail.append(f.box(0, 24, c - 26, c + 26, 0, 40, stone))
    out.place(m)


def _curtain_wall() -> list[P.Prefab]:
    """The broken curtain wall across the bailey: an arch in the south, a gap in the north, and by the wall two 56
    ledges (skill route) that lead over its stump."""
    t = 24
    parts = [P.Prefab(world=[box((-t, y0, z0), (t, y1, z1), CURTAIN) for y0, y1, z0, z1 in (
        (-512, -296, 0, 256), (-296, -104, 160, 256), (-104, 104, 0, 256), (296, 368, 0, 216), (368, 416, 0, 160),
        (416, 512, 0, 112))]),
             P.doorway((0, -200, 0), "y", 192, 160, 2 * t, "ak_curtain", "ak_sandstone"),
             P.crouch_ledge((-t - 64, 464, 0), "+x", 80, 64, "ak_curtain"),
             P.crouch_ledge((t + 64, 464, 0), "-x", 80, 64, "ak_curtain")]
    parts += [_block(-t, y, 256, t, y + 48, 292, "ak_curtain") for y in (-508, -412, -316, -220, -124, -28, 56)]
    parts += [P.ivy((side * t, y, z), "+x" if side > 0 else "-x", w, h)
              for side, y, z, w, h in ((-1, -440, 256, 128, 96), (1, 0, 256, 150, 110), (1, 332, 216, 64, 100))]
    return parts


def _rampart() -> list[P.Prefab]:
    """The rampart walk over the south side of the bailey, round the foot of the watch tower: a crenellated parapet with
    a gap to drop through."""
    z = WALK_Z
    out = [P.parapet((x0, -524, z), (x1, -524, z), texture="ak_sandstone")
           for x0, x1 in ((-448, -208), (-112, -64), (64, 448))]
    return out + [P.Prefab(ghost=[box((-208, -540, z), (-112, -512, z + 1), P.SKILL_TRIM)])]


# ---- What the walls look like ----

def _hang(places, texture: str, height: float, back: str = "ak_sandstone") -> list[P.Prefab]:
    """The same picture at several places (x, y, z, facing)."""
    return [P.hanging((x, y, z), facing, texture, height, back) for x, y, z, facing in places]


def _cutout(x: float, y: float, z: float, facing: str, texture: str, height: float) -> P.Prefab:
    """A picture with an outline of its own (shield, clock, arched window) on a wall: its middle over (x, y), its foot
    at ``z``."""
    wide, high = texture_size(texture)
    return P.ivy((x, y, z + height), facing, wide * height / high, height, texture)


def _moulding(x: float, y: float, z: float, facing: str, width: float, texture: str) -> P.Prefab:
    """A carved strip over a doorway, 16 high, in whole repeats of its texture."""
    f = P.Frame((x, y, z), facing)
    strip = f.box(0, 5, -width / 2, width / 2, 0, 16, texture)
    front = next(fc for fc in strip.faces if tuple(round(c) for c in fc.normal) == (*f.d, 0))
    P.signs.fit_across(front, f, -width / 2, width, round(width / 64))
    P.signs.fit_down(front, z + 16, 16)
    return P.Prefab(ghost=[strip])


# Over the doorways that matter: middle of the opening, height over its frame, facing, width, moulding.
MOULDINGS = [
    (-1584, -1088, 220, "+y", 256, "ak_bead"), (-256, -1536, 204, "-x", 256, "ak_zigzag"),
    (704, -1376, 204, "-x", 256, "ak_leaf"), (736, -1376, 204, "+x", 256, "ak_leaf"),
    (768, 992, 204, "-x", 256, "ak_egg"), (0, 832, 188, "+y", 192, "ak_egg"),
    (1368, -352, 188, "+y", 192, "ak_egg"), (1576, 352, 188, "-y", 192, "ak_egg"),
]


def _yards(ns: NegativeSpace) -> list[P.Prefab]:
    """The outer gate behind the Covenant under its arms, the houses round the ward and their doors, the shields of the
    knights along the lists, the clock over the bailey, windows and ivy above the reach of players."""
    x = -1760
    out = [P.decal((x, 0, 0), "+x", "ak_gate", 176, 176, 4, "ak_sandstone"),
           P.Prefab(ghost=[box((x, -112, 0), (x + 10, -88, 192), "ak_column"),
                           box((x, 88, 0), (x + 10, 112, 192), "ak_column"),
                           box((x, -120, 192), (x + 14, 120, 212), "ak_sandstone")]),
           _cutout(x, 0, 214, "+x", "{ak_armscov", 72),
           *(P.banner((x, y, 116), "+x", "covenant") for y in (-200, 200)),
           _houses(ns), *(_moulding(*row) for row in MOULDINGS)]
    out += _hang([(-1760, -960, 0, "+x"), (-1330, -1088, 0, "+y"), (-1400, -448, 0, "-y")], "ak_housedoor", 120,
                 "ak_timber")
    out += [_cutout(x, -1664, 124, "+y", f"{{ak_knight{n}", 104)
            for n, x in enumerate((-1200, -1072, -848, -720), 1)]
    out.append(_cutout(0, -500, 376, "+y", "{ak_clock", 116))
    out += _hang([(448, y, 120, "-x") for y in (-120, 40, 200)] + [(-448, y, 120, "+x") for y in (-160, 40, 200)]
                 + [(-430, -1664, 120, "+y")] + [(1664, y, 112, "-x") for y in (-960, -576)], "ak_window", 128)
    out += [_cutout(at, y, 112, facing, "{ak_lancet", 128)
            for at, y, facing in ((160, 512, "-y"), (330, 512, "-y"), (1360, -1088, "+y"), (1540, -1088, "+y"))]
    out += [P.ivy((a, b, 284), facing, w, h) for a, b, facing, w, h in (
        (-1312, -290, "-x", 96, 150), (-448, -60, "+x", 150, 120), (448, 300, "-x", 128, 130),
        (240, 512, "-y", 128, 110),
        (-360, 512, "-y", 128, 140), (1664, -770, "-x", 200, 150), (1450, -1088, "+y", 150, 130),
        (1540, -448, "-y", 200, 130),
        (-560, -1152, "-y", 128, 100), (-256, -1250, "-x", 150, 120))]
    out += [P.plaque((-256, -1392, 72), "-x", "A"), P.plaque((8, -928, 72), "+y", "A"),
            P.plaque((-32, 512, 72), "-y", "B"),
            P.plaque((896, 1136, 72), "+x", "B"), P.plaque((896, -880, 72), "+x", "A")]
    return out


def _rose_window(x: float, y: float, z: float, r: float) -> P.Prefab:
    """A round stained window facing -x: glass and tracery in one picture, a stone ring round it, a glow in front."""
    f = P.Frame((x, y, z), "-x")
    glass = f.prism_s(_ring(0, 0, r, 16), 0, 3, "ak_rose")
    front = next(fc for fc in glass.faces if fc.normal[0] < -0.5)
    P.signs.fit_across(front, f, -r, 2 * r, 1)
    P.signs.fit_down(front, z + r, 2 * r)
    out = P.Prefab(ghost=[glass])
    inner, outer = _ring(0, 0, r * 0.96, 16), _ring(0, 0, r * 1.14, 16)
    for i in range(16):
        out.ghost.append(f.prism_s([inner[i - 1], outer[i - 1], outer[i], inner[i]], 0, 8, "ak_ashlar"))
    out.entities.append(point_entity("env_glow", (x - 24, y, z), model="sprites/glow_soft",
                                     rendercolor=(255, 190, 120), scale=1.2, renderamt=90))
    return out


def _court() -> list[P.Prefab]:
    """Nexus A: the chapel's west front with its rose window over the portal, the founder on his monument, and the tomb
    house, on whose roof the jump from the balcony lands."""
    x, y = 704, -1376
    f = P.Frame((x, y, 0), "-x")
    gable = [(-232, ROOF_Z), (232, ROOF_Z), (232, ROOF_Z + 16), (0, 500), (-232, ROOF_Z + 16)]
    out = [P.Prefab(detail=[f.prism_s(gable, -32, 0, "ak_ashlar"), f.box(-24, 0, -8, 8, 500, 540, "ak_ashlar"),
                            f.box(-18, -8, -22, 22, 516, 526, "ak_ashlar")])]
    for sign in (-1, 1):
        edge = [(sign * 244, ROOF_Z + 6), (sign * 244, ROOF_Z + 24), (0, 512), (0, 496)]
        out += [P.Prefab(detail=[f.prism_s(edge, -40, 10, "ak_sandstone")]),
                P.pilaster((x, y + sign * 216, 0), "-x", ROOF_Z, 40, "ak_column", "ak_ashlar"),
                P.hanging((x, y + sign * 152, 112), "-x", "ak_window", 128, "ak_ashlar")]
    out += [_rose_window(x, y, 300, 62), P.plaque((x, y - 186, 40), "-x", "A")]
    rx, ry, top = *RELIQUARY, WALK_Z
    out += [P.Prefab(world=[P.fitted_box((rx - 54, ry - 54, 0), (rx + 54, ry + 54, HIGH), "ak_cover_hi", "ak_sandstone",
                                         high=HIGH),
                            P.fitted_box((rx - 54, ry - 54, HIGH), (rx + 54, ry + 54, top), "ak_column",
                                         "ak_flagstone")],
                     ghost=[box((rx - 58, ry - 58, top - 12), (rx + 58, ry + 58, top - 1), "ak_sandstone")]),
            P.skill_gap((528, -928, top), "-y", 220, 112, body="ak_sandstone"),
            P.statue((*FOUNDER, HIGH), "-x", "knight", "ak_column", "metal_plate1", scale=1.25),
            P.floor_inlay((352, -1312, 0), "ak_medal", 320, "-x", disc=True), P.floor_marker((352, -1312, 1), "A", 128)]
    out += _hang([(a, -1664, 104, "+y") for a in (-40, 160, 360, 560)] + [(a, -928, 112, "-y") for a in (-100, 330)],
                 "ak_window", 112)
    tower = [_tower(748, -1790, 908, -1630, 640, 170, "ak_copper", "ak_ashlar")]
    tower += _hang([(748, -1710, 520, "-x"), (828, -1630, 520, "+y")], "ak_window", 88)
    return out + tower


def _vaulted(ns: NegativeSpace, room: str) -> P.Prefab:
    """A passage's flat ceiling painted as a row of vaults, one 160 square bay after the other."""
    (x0, y0, _), (x1, y1, z1) = ns.get(room).mins, ns.get(room).maxs
    sheet = box((x0, y0, z1 - 1), (x1, y1, z1), "ak_vault")
    below = next(fc for fc in sheet.faces if fc.normal[2] < -0.5)
    below.u_axis, below.v_axis, below.u_offset, below.v_offset = (1, 0, 0), (0, -1, 0), -x0, y1
    return P.Prefab(ghost=[sheet])


def _rooms(ns: NegativeSpace) -> list[P.Prefab]:
    """Every room's own architecture; the pictures only where they say something."""
    out = [D.dress(ns, room, style) for room, style in STYLES.items()]
    gate, chapel, under, cellar = (ns.get(n) for n in ("gatehouse", "chapel", "undercroft", "cellar"))
    out += [P.vault_ribs(gate.mins, gate.maxs, "x", 96, rise=64, rib=20, texture="ak_sandstone"),
            P.vault_ribs(chapel.mins, chapel.maxs, "y", 120, rise=96, rib=16, texture="ak_ashlar"),
            P.vault_ribs(under.mins, under.maxs, "y", 192, rise=72, rib=20, texture="ak_crypt"),
            P.vault_ribs(cellar.mins, cellar.maxs, "x", 192, rise=64, rib=18, texture="ak_crypt"),
            _vaulted(ns, "postern"),
            P.hearth(ns.get("kitchen_fire"), "+x", 170, "ak_sandstone", "ak_quoin"),
            P.hearth(ns.get("solar_fire"), "-x", 170, "ak_keepstone", "ak_oakpost"),
            *(_timber_frame(ns, name, 64) for name in ("guardroom", "lodge", "larder", "buttery"))]
    return out + _pictures()


def _pictures() -> list[P.Prefab]:
    """What hangs in the rooms: the teams' arms and colours at their starts, the castle's over Nexus B, stained glass in
    the chapel, the siege's map and the trophies in the armoury, knights' tombs in the crypt."""
    # The solar: the Wardens' arms over the fire, opposite a painting of the valley between their banners.
    out = [_cutout(1680, 0, 194, "-x", "{ak_armswar", 60), P.hanging((1264, 0, 92), "+x", "ak_landscape", 100),
           *(P.banner((1264, y, 60), "+x", "wardens") for y in (-200, 200)),
           P.floor_inlay((1472, 0, 0), "ak_rug", 176, "+y")]
    # The chapel: three lights behind the altar, a carpet before it.
    out += [_cutout(1216, -1376, 84, "-x", "{ak_saints", 160),
            P.floor_inlay((824, -1376, 0), "ak_runner", 88, "-x")]
    out += [_cutout(x, y, 88, facing, "{ak_stained", 120)
            for x, y, facing in ((1216, -1488, "-x"), (1216, -1264, "-x"), (860, -1568, "+y"), (1000, -1568, "+y"),
                                 (1130, -1568, "+y"))]
    # The great hall: its arms between two tapestries on the long wall, lancets round it.
    out += [_cutout(336, 1664, 84, "-y", "{ak_arms", 120),
            P.floor_inlay((464, 1248, 0), "ak_coolmedal", 320, "-x", disc=True),
            P.floor_marker((464, 1248, 1), "B", 128)]
    out += _hang([(48, 1664, 72, "-y"), (650, 1664, 72, "-y"), (424, 832, 72, "+y")], "ak_halltap", 152)
    out += [*(_cutout(x, 1664, 80, "-y", "{ak_lancet", 120) for x in (-32, 128, 256, 416, 574, 728)),
            *(_cutout(-96, y, 80, "+x", "{ak_lancet", 120) for y in (960, 1060, 1300)),
            *(_cutout(768, y, 80, "-x", "{ak_lancet", 120) for y in (1200, 1470, 1580))]
    # The armoury, the kitchen, the crypt.
    out += [P.hanging((1280, 1088, 72), "-y", "ak_tapestry", 128), P.hanging((896, 520, 84), "+x", "ak_chart", 72),
            *(_cutout(x, 1088, 70, "-y", "{ak_trophy", 88) for x in (1056, 1504)),
            P.hanging((-928, 600, 76), "-x", "ak_shelf", 96), P.hanging((-1024, 1024, 76), "-y", "ak_shelf", 96),
            *(P.hanging((x, y, CRYPT_Z + 60), facing, "ak_tomb", 108, "ak_crypt")
              for x, y, facing in ((-944, 1632, "-y"), (-560, 1632, "-y"), (-352, 1352, "-x")))]
    return out


# The fires: point on the wall, direction it faces, a great one or not. Amber leads to A, blue to B.
OUTDOOR_FIRES = [
    ((-1424, -352, 144), "+y", True), ((-1648, 352, 144), "-y", True), ((-1760, -760, 136), "+x", True),
    ((-1430, -1088, 136), "+y", False), ((-928, -900, 136), "-x", False), ((-1000, -1152, 144), "-y", True),
    ((-700, -1152, 144), "-y", True), ((-256, -1330, 144), "-x", False), ((40, -928, 144), "-y", True),
    ((248, -928, 144), "-y", True),
    ((704, -1200, 144), "-x", True), ((-160, -1330, 144), "+x", True), ((-448, -256, 144), "+x", True),
    ((-448, 256, 144), "+x", True), ((448, -240, 144), "-x", True), ((448, 270, 144), "-x", True),
    ((-790, -672, 250), "-y", False), ((770, -672, 250), "-y", False), ((-160, -832, WALK_Z + 88), "+y", False),
    ((160, -832, WALK_Z + 88), "+y", False), ((1420, -448, 144), "-y", True), ((896, -870, 144), "+x", False),
    ((1000, -1088, 144), "+y", True), ((1664, -680, 144), "-x", True),
]
INDOOR_FIRES = [
    ((-1728, -1340, 136), "+x", True), ((-1440, -1430, 136), "-x", True), ((-760, -640, 136), "+y", False),
    ((-620, -272, 136), "-y", False), ((760, -272, 136), "-y", False), ((620, -640, 136), "+y", False),
    ((-1250, 448, 136), "+y", True), ((-1160, 1024, 136), "-y", True), ((-832, 420, 136), "+x", False),
    ((-544, 700, 136), "-x", False), ((736, -1240, 136), "+x", False),
    ((736, -1520, 136), "+x", False), ((832, 400, 136), "-x", False), ((544, 640, 136), "+x", False),
    ((896, 830, 136), "+x", True), ((1664, 784, 136), "-x", True), ((1160, 448, 136), "+y", True),
    ((1370, 352, 136), "-y", True), ((1560, -352, 136), "+y", True),
]
WITCH_FIRES = [
    ((-1330, 1632, CRYPT_Z + 128), "-y", True), ((-1536, 1420, CRYPT_Z + 128), "+x", False),
    ((-768, 1632, CRYPT_Z + 128), "-y", True), ((-960, 1248, CRYPT_Z + 128), "+y", True),
    ((-500, 1248, CRYPT_Z + 128), "+y", True), ((-240, 640, 128), "+x", False), ((80, 672, 128), "-x", False),
    ((-96, 1210, 144), "+x", True), ((200, 832, 144), "+y", True), ((560, 832, 144), "+y", True),
    ((768, 1290, 144), "-x", True), ((200, 1664, 144), "-y", True), ((530, 1664, 144), "-y", True),
]


def _fires() -> list[P.Prefab]:
    return [D.fires(OUTDOOR_FIRES, OUT, FIRE), D.fires(INDOOR_FIRES, IN, FIRE),
            D.fires(WITCH_FIRES, IN, L.WITCH_FIRE)]


OAK = D.Style("ak_timber", 12, beams="ak_timber", beam_every=144, border="ak_timber")
STONE = dataclasses.replace(OAK, border="ak_sandstone")
OPEN_AIR = D.Style(pilaster="ak_quoin", ends="ak_sandstone", border="ak_sandstone", top=ROOF_Z)
STYLES = {
    "keep": D.Style("ak_timber", 12, "ak_oakpost", "ak_timber", border="ak_oldboards"),
    "hall": D.Style("ak_ashlar", 16, "ak_hallshaft", "ak_ashlar", border="ak_mosaic", border_width=64),
    "chapel": D.Style("ak_ashlar", 16, border="ak_ashlar"),
    "armoury": D.Style("ak_timber", 16, "ak_column", "ak_sandstone", beams="ak_timber", beam_every=160,
                       border="ak_sandstone"),
    "kitchen": D.Style("ak_sandstone", 16, "ak_quoin", "ak_sandstone", beams="ak_timber", beam_every=150,
                       border="ak_sandstone"),
    "guardroom": OAK, "larder": STONE, "buttery": OAK, "lodge": STONE, "store": STONE,
    "gatehouse": D.Style("ak_sandstone", 12), "postern": D.Style("ak_sandstone", 12),
    "cloister": D.Style("ak_ashlar", 12, beams="ak_timber", beam_every=104),
    "cellar": D.Style("ak_crypt", 12), "undercroft": D.Style("ak_crypt", 12, border="ak_crypt"),
    "barbican": OPEN_AIR, "court": dataclasses.replace(OPEN_AIR, pilaster="ak_column"),
    "garden": dataclasses.replace(OPEN_AIR, border="ak_flowerbed", border_width=40),
    "bailey": dataclasses.replace(OPEN_AIR, bay=320), "tilt": dataclasses.replace(OPEN_AIR, bay=320),
    "ward": D.Style(border="ak_sandstone"),
}


# ---- The skyline ----

def _donjon() -> list[P.Prefab]:
    """The great tower east of the bailey: corner turrets, a steep roof, the Wardens' colours."""
    out = [_tower(500, -210, 820, 170, 640, stone="ak_keepstone"), _pyramid(530, -180, 790, 140, 640, 800, "ak_slate")]
    for x, y in ((500, -210), (500, 170), (820, -210), (820, 170)):
        out.append(_round_tower(x, y, 40, ROOF_Z, 690, 110, "ak_copper", "ak_keepstone", "ak_ashlar"))
    for y in (-110, 70):
        out += [P.hanging((500, y, z), "-x", "ak_window", 96, "ak_ashlar") for z in (400, 520)]
    out.append(P.decal((500, -20, 360), "-x", "kit_ban_war", 128, 256, 6, "ak_timber"))
    return out + [_flag(660, -20, 796, "kit_ban_war")]


def _skyline() -> list[P.Prefab]:
    """What stands on the roofs, over the yards' battlements: tile and thatch by the Covenant's gate and over Nexus A,
    slate and copper over the Wardens' side and Nexus B."""
    houses = [_timber_house(-1270, -310, -1010, -60, 368, 500, "-x", "ak_oldtile", "ak_ochre"),
              _timber_house(-1250, -30, -1010, 300, 344, 470, "-x"),
              _timber_house(-300, 560, 60, 790, 360, 470, "-y", "ak_slate", "ak_lime"),
              _timber_house(-60, -1820, 420, -1700, 336, 450, "+y", "ak_oldtile", "ak_nogging"),
              _timber_house(-900, -1830, -560, -1710, 330, 440, "+y", "ak_thatch", "ak_lime")]
    towers = [_tower(-86, -688, 86, -500, 520), _flag(0, -594, 520, "kit_ban_war"),
              _tower(-790, -560, -630, -400, 500, 130, "ak_oldtile", "ak_rubble"),
              _tower(1040, -420, 1200, -300, 470, 110, "ak_slate", "ak_keepstone"),
              _round_tower(-520, 590, 64, ROOF_Z, 520, 140, "ak_rooftile", "ak_brick"),
              _round_tower(-1290, -1730, 60, ROOF_Z, 470, 120, "ak_oldtile"),
              _round_tower(-300, -1740, 60, ROOF_Z, 450, 120),
              _round_tower(1730, -1120, 60, ROOF_Z, 480, 130, "ak_copper", "ak_ashlar", "ak_ashlar"),
              _round_tower(1740, -400, 60, ROOF_Z, 540, 130, "ak_slate", "ak_keepstone")]
    roofs = [P.gable_roof((736, -1590, ROOF_Z), (1240, -1162, 470), "x", "ak_rooftile", "ak_ashlar"),
             P.gable_roof((-90, 830, ROOF_Z), (770, 1670, 480), "x", "ak_slate", "ak_ashlar"),
             P.gable_roof((1270, -340, ROOF_Z), (1680, 340, 440), "y", "ak_slate", "ak_lime"),
             P.gable_roof((-1720, -1540, ROOF_Z), (-1440, -1130, 420), "y", "ak_oldtile", "ak_ochre")]
    return houses + towers + roofs + _donjon()


def _lighting(m: MapFile, ns: NegativeSpace) -> None:
    """Sun and sky for the yards, fill lights for the rooms and doorways, the sites' warm and cool lights."""
    L.apply(m, OUT, (0, 0, SKY_Z - 64))
    L.map_params(m, OUT, (0, 0, 256), SKY)
    for name, *_ in ROOMS:
        room = ns.get(name)
        for x, y in FILL_AT.get(name, ()):
            L.light(m, (x, y, min(160, room.maxs[2] - 40)), L.Fixture(200, 0.55), L.NEUTRAL)
        if name in FILL_AT or name.endswith("_fire"):
            continue
        L.fill_lights(m, room.mins, room.maxs, IN, MOON if name in ("hall", "undercroft", "crypt_stair") else L.NEUTRAL)
    for _, (x0, y0, _), (x1, y1, z1), across in DOORS:
        depth = y1 - y0 if across == "x" else x1 - x0
        fill = L.Fixture(180 if depth > 96 else 145, 0.75)  # less daylight reaches into the deep ones
        L.light(m, ((x0 + x1) / 2, (y0 + y1) / 2, z1 - 56), fill, L.NEUTRAL)
    # The stained windows' colours on the chapel floor.
    for x, y, colour in ((820, -1500, (120, 230, 150)), (940, -1500, (255, 96, 90)), (1060, -1500, (110, 130, 255)),
                         (1130, -1376, (190, 120, 255))):
        L.light(m, (x, y, 150), L.Fixture(90, 1.0), colour)
    L.site_light(m, (352, -1312, 0), "A", OUT)
    L.site_light(m, (464, 1248, 0), "B", IN)
