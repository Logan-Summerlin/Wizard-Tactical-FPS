"""The test keep in gray: a small, complete Sunder map in the design of the shipped ones, kept still so that tests can
rely on it. ashford_mvp is the same plan in Ashford's art.

Two teams on one axis, a bailey between them and a site on either hand. The A lane climbs from the yard onto the
rampart and comes down into the great hall; the B lane dives through the catacombs and comes up in the courtyard; mid
is the bailey round its donjon, with a timed gate on the Covenant's west way in and an open postern in the east. It
holds what the shipped maps do not need and the game still knows: a portcullis, a grate one sees through, a ramp.

Whatever stands on a floor is in COVER or PIERS, with the reason it stands there."""

import dataclasses
from typing import NamedTuple

from .. import dressing as D, lighting as L, prefabs as P
from ..brushes import box, ramp, ramp_run
from ..mapfile import MapFile, brush_entity, point_entity
from ..negspace import NegativeSpace, Walls

NAME = "ashford_gb"
TITLE = "Ashford Keep (gray box)"

SKY_Z = 384
WALK_Z = 128     # the rampart
CRYPT_Z = -160   # the catacombs
ENV_MINS, ENV_MAXS = (-1792, -1824, -224), (1728, 1824, SKY_Z + 32)

RAMP_ANGLE = 20.0
GATE_DELAY = 8   # seconds after the freeze time; the postern is open from the start
GATE_SPEED = 96  # units/s: a player fits under it 0.75 s later


class Look(NamedTuple):
    """What the plan is built of."""

    themes: dict[str, tuple[str, str | Walls, str]]  # kind of room: floor, wall, ceiling
    skin: P.Skin                                     # cover and piers
    crypt_skin: P.Skin                               # ... in the catacombs
    frame: tuple[str, str]                           # doorways: wall, trim
    steps: str
    sky: str
    outdoors: L.Recipe


INDOORS = dataclasses.replace(L.INDOOR, fill=L.Fixture(205, 0.45))
GRAY = Look(
    themes={"yard": ("gb_floor", "gb_wall", "gb_ceil"), "room": ("gb_floor", "gb_wall", "gb_ceil"),
            "door": ("gb_floor", "gb_trim", "gb_trim"), "hall": ("gb_floor", "gb_wall", "gb_ceil"),
            "chapel": ("gb_floor", "gb_wall", "gb_ceil"), "crypt": ("gb_floor", "gb_trim", "gb_trim"),
            "stair": ("gb_floor", "gb_trim", "gb_trim"), "hearth": ("gb_orange", "gb_trim", "gb_trim")},
    skin=P.GRAY_SKIN, crypt_skin=P.GRAY_SKIN, frame=("gb_trim", "gb_trim"), steps="gb_floor", sky="sky_dusk",
    outdoors=dataclasses.replace(L.OVERCAST, minlight=84, fixtures={
        "torch": L.Fixture(150, 0.8), "great_torch": L.Fixture(150, 0.75), "site": L.Fixture(130, 0.7)}))

# The air: name, mins, maxs, kind, open sky. The first box listed owns an overlap.
AIR = [
    # The Covenant's side: the spawn yard, a yard to either lane, a room from each to mid ------
    ("cov_yard", (-352, -1760, 0), (352, -1312, SKY_Z), "yard", True),
    ("cov_w", (-448, -1744, 0), (-352, -1552, 160), "door", False),
    ("cov_e", (352, -1744, 0), (448, -1552, 160), "door", False),
    ("a_yard", (-1088, -1760, 0), (-448, -1152, SKY_Z), "yard", True),
    ("b_yard", (448, -1760, 0), (1088, -1152, SKY_Z), "yard", True),
    ("gate_door", (-832, -1152, 0), (-672, -1088, 160), "door", False),
    ("gatehouse", (-896, -1088, 0), (-480, -512, 224), "room", False),
    ("gate_north", (-640, -512, 0), (-480, -448, 160), "door", False),
    ("postern_door", (672, -1152, 0), (832, -1088, 160), "door", False),
    ("postern", (480, -1088, 0), (896, -512, 224), "room", False),
    ("postern_north", (480, -512, 0), (640, -448, 160), "door", False),
    # The A lane: the rampart, its stair, the great hall (Nexus A) -----------------------------
    ("a_corner", (-1472, -1408, 0), (-1088, -1152, SKY_Z), "yard", True),
    ("a_ramp", (-1472, -1152, 0), (-1216, -928, SKY_Z), "yard", True),
    ("rampart", (-1472, -928, WALK_Z), (-1216, -192, SKY_Z), "yard", True),
    ("a_stair", (-1472, -192, 0), (-1216, 0, 304), "stair", False),
    ("a_south", (-1440, 0, 0), (-1248, 64, 176), "door", False),
    ("a_hall", (-1664, 64, 0), (-896, 832, 304), "hall", False),
    ("hall_fire", (-1720, 400, 40), (-1664, 560, 168), "hearth", False),
    ("a_north", (-1104, 832, 0), (-912, 1216, 176), "door", False),
    # The B lane: the catacombs, the courtyard (Nexus B), the chapel ---------------------------
    ("b_corner", (1088, -1408, 0), (1472, -1152, SKY_Z), "yard", True),
    ("cata_stair", (1216, -1152, CRYPT_Z), (1472, -848, 176), "crypt", False),
    ("cata_tunnel", (1248, -848, CRYPT_Z), (1440, -448, -16), "crypt", False),
    ("cata_crypt", (1056, -448, CRYPT_Z), (1536, -192, 0), "crypt", False),
    ("cata_exit", (1088, -192, CRYPT_Z), (1280, 64, 176), "crypt", False),
    ("b_court", (896, 64, 0), (1664, 832, SKY_Z), "yard", True),
    ("b_north", (1312, 832, 0), (1504, 896, 176), "door", False),
    ("chapel_window", (1568, 832, 64), (1632, 896, 160), "door", False),
    ("chapel", (1120, 896, 0), (1664, 1408, 272), "chapel", False),
    ("chapel_west", (1056, 1232, 0), (1120, 1392, 160), "door", False),
    # Mid: the bailey, its ways to the sites ----------------------------------------------------
    ("bailey", (-640, -448, 0), (640, 448, SKY_Z), "yard", True),
    ("a_link", (-896, 224, 0), (-640, 384, 176), "door", False),
    ("b_link", (640, 96, 0), (896, 256, 176), "door", False),
    # The Wardens' side: the spawn hall, a room behind either site, a room from each to mid ----
    ("war_hall", (-352, 1312, 0), (352, 1760, 256), "hall", False),
    ("war_w", (-448, 1344, 0), (-352, 1536, 160), "door", False),
    ("war_e", (352, 1344, 0), (448, 1536, 160), "door", False),
    ("a_rear", (-1152, 1216, 0), (-448, 1760, 224), "room", False),
    ("b_rear", (448, 1216, 0), (1056, 1760, 224), "room", False),
    ("stores_north", (-800, 1152, 0), (-640, 1216, 160), "door", False),
    ("stores", (-832, 512, 0), (-480, 1152, 208), "room", False),
    ("stores_south", (-640, 448, 0), (-480, 512, 160), "door", False),
    ("armoury_north", (640, 1152, 0), (800, 1216, 160), "door", False),
    ("armoury", (480, 512, 0), (832, 1152, 208), "room", False),
    ("armoury_south", (480, 448, 0), (640, 512, 160), "door", False),
]

# Every opening between air boxes, as planned. Anything else is a bug.
CONNECTIONS = [
    ("cov_yard", "cov_w"), ("cov_yard", "cov_e"), ("cov_w", "a_yard"), ("cov_e", "b_yard"),
    ("a_yard", "gate_door"), ("gate_door", "gatehouse"), ("gatehouse", "gate_north"), ("gate_north", "bailey"),
    ("b_yard", "postern_door"), ("postern_door", "postern"), ("postern", "postern_north"), ("postern_north", "bailey"),
    ("a_yard", "a_corner"), ("a_corner", "a_ramp"), ("a_ramp", "rampart"), ("rampart", "a_stair"),
    ("a_stair", "a_south"), ("a_south", "a_hall"),
    ("a_hall", "hall_fire"), ("a_hall", "a_north"), ("a_north", "a_rear"),
    ("b_yard", "b_corner"), ("b_corner", "cata_stair"), ("cata_stair", "cata_tunnel"), ("cata_tunnel", "cata_crypt"),
    ("cata_crypt", "cata_exit"), ("cata_exit", "b_court"), ("b_court", "b_north"), ("b_court", "chapel_window"),
    ("b_north", "chapel"), ("chapel_window", "chapel"), ("chapel", "chapel_west"), ("chapel_west", "b_rear"),
    ("bailey", "a_link"), ("a_link", "a_hall"), ("bailey", "b_link"), ("b_link", "b_court"),
    ("war_hall", "war_w"), ("war_hall", "war_e"), ("war_w", "a_rear"), ("war_e", "b_rear"),
    ("a_rear", "stores_north"), ("stores_north", "stores"), ("stores", "stores_south"), ("stores_south", "bailey"),
    ("b_rear", "armoury_north"), ("armoury_north", "armoury"), ("armoury", "armoury_south"),
    ("armoury_south", "bailey"),
]

SITE_A = ((-1472, 256, 0), (-1024, 704, 128))
SITE_B = ((1088, 256, 0), (1536, 704, 128))
CENTRES = {"A": (-1248, 480), "B": (1312, 480)}
SPAWN_ROW = (-160, -80, 0, 80, 160)
COV_Y, WAR_Y = -1600, 1440
COV_EXITS, WAR_EXITS = ((-400, -1648), (400, -1648)), ((-400, 1440), (400, 1440))

# Everything that stands on a floor: corner, opposite corner, height, floor.
LOW, HIGH = P.COVER_CROUCH, P.COVER_STAND
COVER = [
    # The Covenant's yards: one block in each, from which the way to mid is held against a push.
    ((-832, -1424), (-736, -1376), HIGH, 0), ((736, -1424), (832, -1376), HIGH, 0),
    # The rampart: a low wall to shoot over, then a place to stand, before the stair into the hall.
    ((-1408, -752), (-1280, -720), LOW, WALK_Z), ((-1312, -480), (-1216, -416), HIGH, WALK_Z),
    # Nexus A: a block against the south door, one against the link, low walls for the post-plant and for the hold.
    ((-1408, 208), (-1280, 256), HIGH, 0), ((-1104, 416), (-1040, 512), HIGH, 0),
    ((-1312, 592), (-1184, 624), LOW, 0), ((-1504, 384), (-1472, 512), LOW, 0),
    # Nexus B: the same for the catacombs' stair, the link and the chapel's door.
    ((1136, 208), (1232, 256), HIGH, 0), ((1040, 400), (1104, 496), HIGH, 0),
    ((1248, 592), (1376, 624), LOW, 0), ((1504, 368), (1536, 496), LOW, 0),
    # The bailey: on either flank a block between the doors of the two teams, one across the line from link to link,
    # and a low wall that faces each team's doors.
    ((-640, -48), (-464, 16), HIGH, 0), ((464, -48), (640, 16), HIGH, 0), ((-352, 176), (-288, 352), HIGH, 0),
    ((-64, -352), (64, -320), LOW, 0), ((64, 320), (192, 352), LOW, 0),
    # The crypt: a low wall between the tunnel and the stair up.
    ((1168, -336), (1296, -304), LOW, CRYPT_Z),
    # The Wardens' rooms: a block in each that hides the way to mid from the way to the site.
    ((-848, 1424), (-752, 1472), HIGH, 0), ((736, 1424), (832, 1472), HIGH, 0),
    # The chapel: the altar, a low hold on the courtyard's door.
    ((1344, 1088), (1472, 1120), LOW, 0),
]
# Piers: middle, size, room. The screens hide one door of a small room from the other.
PIERS = [
    ((0, 0), (256, 256), "bailey"),  # the donjon
    ((-656, -800), (176, 32), "gatehouse"), ((656, -800), (176, 32), "postern"),
    ((-640, 832), (176, 32), "stores"), ((640, 832), (176, 32), "armoury"),
    *(((x, y), (56, 56), "a_hall") for x in (-1536, -1024) for y in (192, 704)),
]

# Bot hints: (kind, team, x, y[, floor z]).
HINTS = [
    (P.PLANT, P.BOTH, -1248, 480), (P.PLANT, P.BOTH, -1360, 330), (P.PLANT, P.BOTH, -1140, 460),
    (P.COVER, P.WARDENS, -1600, 768), (P.COVER, P.WARDENS, -960, 700), (P.COVER, P.WARDENS, -1536, 450),
    (P.COVER, P.COVENANT, -1344, 160), (P.COVER, P.COVENANT, -960, 200),
    (P.RETAKE, P.WARDENS, -1008, 1000), (P.RETAKE, P.WARDENS, -768, 304),
    (P.PLANT, P.BOTH, 1312, 480), (P.PLANT, P.BOTH, 1420, 340), (P.PLANT, P.BOTH, 1170, 440),
    (P.COVER, P.WARDENS, 1408, 1160), (P.COVER, P.WARDENS, 960, 760), (P.COVER, P.WARDENS, 1600, 432),
    (P.COVER, P.COVENANT, 1184, 150), (P.COVER, P.COVENANT, 960, 300),
    (P.RETAKE, P.WARDENS, 1408, 1000), (P.RETAKE, P.WARDENS, 768, 176),
    (P.CHOKE, P.BOTH, 240, -60), (P.CHOKE, P.BOTH, -240, 60), (P.CHOKE, P.BOTH, -1344, 32), (P.CHOKE, P.BOTH, 1184, 40),
    (P.SNIPER, P.BOTH, -1344, -860, WALK_Z), (P.SNIPER, P.BOTH, 1344, -800, CRYPT_Z),
]

# The fires: point on the wall, direction it faces, a great one or not. Amber leads to A, blue to B.
AMBER_YARDS = [
    ((-960, -1152, 144), "-y", True), ((-1088, -1600, 144), "+x", True), ((-448, -1350, 144), "-x", True),
    ((-1216, -820, WALK_Z + 128), "-x", True), ((-1216, -400, WALK_Z + 128), "-x", True),
    ((-352, -1420, 144), "+x", True), ((-640, 100, 144), "+x", True), ((-640, -220, 144), "+x", True),
]
AMBER_ROOMS = [
    ((-896, -800, 136), "+x", True), ((-480, -640, 136), "-x", False), ((-1472, -96, 224), "+x", False),
    ((-1100, 64, 144), "+y", True), ((-896, 640, 144), "-x", True), ((-1344, 832, 144), "-y", True),
    ((-1664, 240, 144), "+x", True), ((-832, 900, 136), "+x", False), ((-480, 740, 136), "-x", False),
    ((-1000, 1760, 136), "-y", True), ((-640, 1760, 136), "-y", True), ((-352, 1640, 144), "+x", True),
]
BLUE_YARDS = [
    ((960, -1152, 144), "-y", True), ((1088, -1600, 144), "-x", True), ((448, -1350, 144), "+x", True),
    ((352, -1420, 144), "-x", True), ((640, 340, 144), "-x", True), ((640, -220, 144), "-x", True),
    ((896, 440, 144), "+x", True), ((1664, 300, 144), "-x", True), ((1664, 640, 144), "-x", True),
    ((1100, 832, 144), "-y", True), ((1440, 64, 144), "+y", True),
]
BLUE_ROOMS = [
    ((896, -800, 136), "-x", True), ((480, -640, 136), "+x", False), ((1216, -960, 48), "+x", False),
    ((1440, -680, CRYPT_Z + 120), "-x", False), ((1536, -320, CRYPT_Z + 120), "-x", False),
    ((1056, -320, CRYPT_Z + 120), "+x", False), ((832, 900, 136), "-x", False), ((480, 740, 136), "+x", False),
    ((600, 1760, 136), "-y", True), ((900, 1760, 136), "-y", True), ((352, 1640, 144), "-x", True),
    ((1420, 1408, 144), "-y", True), ((1120, 1060, 144), "+x", True),
]


def negative_space(look: Look = GRAY) -> NegativeSpace:
    """The air players move through, every opening checked against the plan."""
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture=look.sky, filler=look.frame[0])
    for name, mins, maxs, kind, sky in AIR:
        floor, wall, ceil = look.themes[kind]
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil, sky=sky)
    ns.check_connections(CONNECTIONS)
    return ns


def build(title: str = TITLE, look: Look = GRAY) -> MapFile:
    """The whole map: solid shell, gameplay entities, stairs, cover, doorways, fire and light."""
    m = MapFile(title)
    ns = negative_space(look)
    m.world(ns.build())
    for parts in (_gameplay(), _ways_up(look), _cover(ns, look), _doorways(ns, look), _fires(look)):
        parts.place(m)
    _gate_and_grate(m)
    _lights(m, ns, look)
    return m


def _gameplay() -> P.Prefab:
    """Spawns, buy zones, the two Nexus sites with their markers, the bots' hints."""
    return P.merge([
        P.spawns("covenant", [(x, COV_Y) for x in SPAWN_ROW], COV_EXITS),
        P.spawns("wardens", [(x, WAR_Y) for x in SPAWN_ROW], WAR_EXITS),
        P.buy_zone((-352, -1760, 0), (352, -1312, 128), "covenant"),
        P.buy_zone((-352, 1312, 0), (352, 1760, 128), "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"),
        *(P.floor_marker((x, y, 0), site, 128) for site, (x, y) in CENTRES.items()),
        P.sandbox_start((300, -360, 0), 90), P.hints(HINTS)])


def _ways_up(look: Look) -> P.Prefab:
    """The ramp onto the rampart and the three stairs (world brushes: the navmesh stands on them)."""
    slope, _ = ramp((-1344, -928 - ramp_run(WALK_Z, RAMP_ANGLE), 0), "+y", 256, WALK_Z, RAMP_ANGLE,
                    {"slope": look.steps, "all": look.frame[0]})
    return P.merge([
        P.Prefab(world=[slope]),
        P.stair_flight((-1344, 0, 0), "-y", 256, WALK_Z, look.steps),
        P.stair_flight((1344, -848, CRYPT_Z), "-y", 256, -CRYPT_Z, look.steps, landing=64),
        P.stair_flight((1184, -192, CRYPT_Z), "+y", 192, -CRYPT_Z, look.steps, landing=16)])


def _cover(ns: NegativeSpace, look: Look) -> P.Prefab:
    parts = [P.cover(a, b, h, look.crypt_skin if z == CRYPT_Z else look.skin, z) for a, b, h, z in COVER]
    return P.merge(parts + [P.pier(at, size, ns.get(room).mins[2], ns.get(room).maxs[2], look.skin)
                            for at, size, room in PIERS])


def _doorways(ns: NegativeSpace, look: Look) -> P.Prefab:
    """Every doorway is a shallow arch in a frame."""
    out = P.Prefab()
    for name, mins, maxs, kind, _ in AIR:
        if kind != "door" or name == "chapel_window":
            continue
        walls = {side for a, b in CONNECTIONS if name in (a, b)
                 for side in _sides(ns.get(name), ns.get(b if a == name else a))}
        out += D.passage(ns, name, walls.pop(), *look.frame)
    return out


def _sides(door, room) -> set[str]:
    """The axis along which one walks from a doorway into the room beside it."""
    return {"xy"[k] for k in (0, 1) if door.maxs[k] == room.mins[k] or door.mins[k] == room.maxs[k]}


def _gate_and_grate(m: MapFile) -> None:
    """The portcullis in the Covenant's west way to mid, and the iron grate in the chapel's window: it stops players,
    not eyes, so a Warden in the chapel sees the seed being planted."""
    m.add(brush_entity("func_portcullis", box((-832, -1128, 0), (-672, -1112, 160), "metal_plate1"),
                       open_delay=GATE_DELAY, speed=GATE_SPEED, lip=8, sounds=2))
    m.add(brush_entity("func_wall", box((1568, 860, 64), (1632, 868, 160), "{grate1")))


def _fires(look: Look) -> P.Prefab:
    return D.fires(AMBER_YARDS, look.outdoors, L.TORCH) + D.fires(BLUE_YARDS, look.outdoors, L.WITCH_FIRE) + \
        D.fires(AMBER_ROOMS, INDOORS, L.TORCH) + D.fires(BLUE_ROOMS, INDOORS, L.WITCH_FIRE)


def _lights(m: MapFile, ns: NegativeSpace, look: Look) -> None:
    """Sun and sky for the yards, an even fill in every roofed room, the hearth, the sites' warm and cool lights."""
    L.apply(m, look.outdoors, (0, 300, SKY_Z - 32))
    L.map_params(m, look.outdoors, (0, 300, 128), look.sky)
    for a in ns.air:
        if not a.sky and a.name not in ("hall_fire", "chapel_window"):
            L.fill_lights(m, a.mins, a.maxs, INDOORS)
    P.hearth(ns.get("hall_fire"), "+x", 170, *look.frame).place(m)
    for site, (x, y) in CENTRES.items():
        L.site_light(m, (x, y, 0), site, look.outdoors if site == "B" else INDOORS)
    m.add(point_entity("ambient_sound", (1312, 480, 256), noise="world/wind_loop", volume=0.5, radius=1200))
