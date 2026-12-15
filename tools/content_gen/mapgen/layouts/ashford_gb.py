"""ashford_gb: Ashford Keep layout v0, the lit gray-box for the Phase 1 gate.

PROJECT_PLAN §14.4 (Ashford Keep, "a besieged castle at dusk") and §19.3
sprint 2 ("Gray-box Ashford Keep layout v0"). The Phase 1 exit criterion is
"bunny-hop through a lit gray-box map", and this is that map.

Layout (+X east, +Y north; envelope 4064 x 3584 x 800 units, play space z -160..512)::

          A tower  [ A great hall  ]         [ Warden ]           [ chapel   ]
          (stairs) [ Nexus A, warm ]--ws_a--[ spawn  ]----ws_b---[ Nexus B  ]
             |     [  torches      ]   ws_south          [ courtyard, sky   ]
         rampart          |            mid_north         [ walkway, ladder  ]
          (long A,    a_link_n             |          b_link       |
          ~2700 u     a_link -------[ inner bailey ]------+     catacomb exit
          sightline)                [ mid, plat lift ]          crypt
             |                       gate_north                  |
          A yard                    [ gatehouse ]          catacomb tunnel
             |                       portcullis               (z = -160)
          a_approach ------[ Covenant spawn ]-------b_approach  B yard -- stairs down

Every space is an axis-aligned *air box*; :class:`mapgen.NegativeSpace`
fills the rest of the envelope with structural solid, so the map cannot
leak and walls are as thick as the gaps between boxes. The intended
openings are asserted (``CONNECTIONS``), so an accidental hole between two
rooms fails the build. Props, stairs, ramps and cover are added as world
brushes or func_detail inside the air.

Metrics (§14.1): corridors 160 wide, doorways 128-256 wide and 128-192
tall, crouch cover 40, standing cover 96, ledges 40/56, sky at z=512.
Approximate run paths at 240 u/s (polylines through the doorways; see
content/maps/README.md): Covenant -> A 5550 u / 23 s by the rampart, 3600 u /
15 s through mid; Covenant -> B 4400 u / 18 s by the catacombs, 3200 u / 13 s
through mid; Warden -> A 1700 u / 7 s, Warden -> B 2000 u / 8.5 s; Warden
rotation A <-> B 3700 u / 15.5 s. The mid routes are shorter than the
plan's 18-24 s, which the portcullis timer compensates for (v1 tuning item).
"""

from __future__ import annotations

from ..brushes import box, prism, ramp, ramp_run, stairs
from ..mapfile import MapFile, brush_entity, point_entity
from ..negspace import NegativeSpace

NAME = "ashford_gb"
TITLE = "Ashford Keep (gray-box v0)"

SKY_Z = 512
SPAWN_Z = 40
ENV_MINS = (-2080, -1792, -224)
ENV_MAXS = (1984, 1792, 576)

# Texture themes: (floor, wall, ceiling). Hero areas use castle textures,
# connective tissue uses the gray-box set.
GB = ("gb_floor", "gb_wall", "gb_ceil")
TRIM = ("gb_floor", "gb_trim", "gb_trim")
HALL = ("stone_floor1", "stone_brick1", "wood_plank1")
GATE = ("stone_floor1", "stone_block1", "wood_plank1")
ARCH = ("stone_floor1", "stone_block1", "stone_block1")
CRYPT = ("stone_floor1", "rock1", "rock1")
COURT = ("dirt1", "stone_brick1", "sky_dusk")
CHAPEL = ("stone_floor1", "plaster1", "wood_plank1")
RAMPART = ("stone_floor1", "stone_brick1", "sky_dusk")

# name, mins, maxs, theme, open sky. Order matters where boxes nest: the
# first box listed owns the overlap (site markers before their rooms).
AIR = [
    # Covenant side ---------------------------------------------------------
    ("cs_yard", (-448, -1728, 0), (448, -1280, SKY_Z), GB, True),
    ("a_approach", (-1600, -1600, 0), (-448, -1440, 160), GB, False),
    ("b_approach", (448, -1600, 0), (704, -1440, 160), GB, False),
    # A lane: yard, long rampart, stair tower --------------------------------
    ("a_yard", (-2016, -1728, 0), (-1600, -1216, SKY_Z), GB, True),
    ("rampart", (-2016, -1216, 128), (-1760, 960, SKY_Z), RAMPART, True),
    ("a_tower", (-2016, 960, 0), (-1440, 1344, 384), HALL, False),
    ("a_door_w", (-1440, 1088, 0), (-1376, 1216, 128), ARCH, False),
    # Nexus A: the great hall / throne room ---------------------------------
    ("a_site", (-1184, 1216, 0), (-864, 1536, 384), ("gb_nexus_a",) + HALL[1:], False),
    ("a_hall", (-1376, 896, 0), (-576, 1728, 384), HALL, False),
    ("a_link", (-1152, 256, 0), (-640, 416, 160), GB, False),
    ("a_link_n", (-1152, 416, 0), (-992, 896, 160), GB, False),
    # Mid: gatehouse and inner bailey ----------------------------------------
    ("gate_door", (-96, -1280, 0), (96, -1216, 160), ARCH, False),
    ("gatehouse", (-256, -1216, 0), (256, -640, 256), GATE, False),
    ("gate_north", (-96, -640, 0), (96, -512, 160), ARCH, False),
    ("bailey", (-640, -512, 0), (640, 576, SKY_Z), GB, True),
    ("mid_north", (-80, 576, 0), (80, 896, 160), GB, False),
    # Warden spawn and rotations ---------------------------------------------
    ("ws_south", (-192, 896, 0), (192, 1280, 192), GB, False),
    ("ws", (-320, 1280, 0), (320, 1728, 256), GB, False),
    ("ws_a", (-576, 960, 0), (-192, 1120, 160), GB, False),
    ("ws_b", (320, 1408, 0), (1152, 1536, 160), GB, False),
    # Nexus B: courtyard and chapel -------------------------------------------
    ("b_link", (640, 400, 0), (960, 560, 160), GB, False),
    ("b_site", (1216, 704, 0), (1600, 1088, SKY_Z), ("gb_nexus_b",) + COURT[1:], True),
    ("b_court", (960, 384, 0), (1856, 1216, SKY_Z), COURT, True),
    ("b_chapel_door", (1280, 1216, 0), (1536, 1280, 192), ARCH, False),
    ("chapel_window", (1568, 1216, 64), (1632, 1280, 160), ARCH, False),
    ("b_chapel", (1152, 1280, 0), (1664, 1664, 320), CHAPEL, False),
    # B lane: yard and catacombs ---------------------------------------------
    ("b_yard", (704, -1728, 0), (1600, -1216, SKY_Z), GB, True),
    ("cata_door", (1600, -1600, 0), (1664, -1440, 128), CRYPT, False),
    ("cata_entry", (1664, -1600, -160), (1920, -1088, 160), CRYPT, False),
    ("cata_tunnel", (1728, -1088, -160), (1888, -128, -16), CRYPT, False),
    ("cata_crypt", (1408, -128, -160), (1888, 128, 0), CRYPT, False),
    ("cata_exit", (1408, 128, -160), (1600, 384, 160), CRYPT, False),
]

# Every opening between air boxes, as planned. Anything else is a bug.
CONNECTIONS = [
    ("cs_yard", "a_approach"), ("cs_yard", "b_approach"), ("cs_yard", "gate_door"),
    ("a_approach", "a_yard"), ("a_yard", "rampart"), ("rampart", "a_tower"),
    ("a_tower", "a_door_w"), ("a_door_w", "a_hall"), ("a_site", "a_hall"),
    ("a_hall", "a_link_n"), ("a_hall", "ws_a"), ("a_link", "a_link_n"), ("a_link", "bailey"),
    ("gate_door", "gatehouse"), ("gatehouse", "gate_north"), ("gate_north", "bailey"),
    ("bailey", "mid_north"), ("bailey", "b_link"), ("mid_north", "ws_south"),
    ("ws_south", "ws"), ("ws_south", "ws_a"), ("ws", "ws_b"), ("ws_b", "b_chapel"),
    ("b_link", "b_court"), ("b_site", "b_court"), ("b_court", "b_chapel_door"),
    ("b_court", "chapel_window"), ("b_chapel_door", "b_chapel"), ("chapel_window", "b_chapel"),
    ("b_court", "cata_exit"), ("b_approach", "b_yard"), ("b_yard", "cata_door"),
    ("cata_door", "cata_entry"), ("cata_entry", "cata_tunnel"), ("cata_tunnel", "cata_crypt"),
    ("cata_crypt", "cata_exit"),
]

# Light colours (0-255) and styles (content/defs/lightstyles.gdf).
TORCH = (255, 150, 60)
LANTERN = (170, 110, 255)
CANDLE = (255, 190, 120)
NEUTRAL = (255, 240, 220)
STYLE_TORCH = 1      # torch flicker
STYLE_PULSE = 2      # slow pulse (arcane lanterns)
STYLE_CANDLE = 4     # candle

DETAIL_STONE = {"top": "stone_floor1", "all": "stone_block1"}
CRATE = "crate1"
WOOD = "wood_plank1"
BEAM = "wood_beam1"


def negative_space() -> NegativeSpace:
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture="sky_dusk", filler="gb_wall")
    for name, mins, maxs, (floor, wall, ceil), sky in AIR:
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil, sky=sky)
    ns.check_connections(CONNECTIONS)
    return ns


def build() -> MapFile:
    m = MapFile(TITLE)
    m.worldspawn.set("_minlight", 32)       # 12% light floor (§14.3), see gb_box
    m.worldspawn.set("_bouncescale", 0.5)   # bridge WAD has no pixels, see gb_box
    ns = negative_space()
    m.world(ns.build())

    _covenant_side(m)
    _a_lane(m)
    _great_hall(m)
    _mid(m)
    _warden_side(m)
    _courtyard_and_chapel(m)
    _catacombs(m)
    _corridor_lights(m)

    # Moonlit dusk: cool sun from the north-east plus a dim sky dome.
    m.add(point_entity("light_environment", (0, 0, 448), angle=225, pitch=-65, _light=180,
                       _color=(165, 175, 255), _ambient=110, _ambient_color=(120, 130, 200)))
    m.add(point_entity("info_map_params", (0, 0, 128), roundtime=115, palette="ashford_dusk",
                       fog_color=(48, 52, 72), fog_start=1536, fog_end=6000, skyname="sky_dusk"))
    return m


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

def detail(m: MapFile, brushes) -> None:
    m.add(brush_entity("func_detail", brushes))


def crate(x: float, y: float, size: float = 64, height: float | None = None, z: float = 0):
    h = size if height is None else height
    return box((x - size / 2, y - size / 2, z), (x + size / 2, y + size / 2, z + h), CRATE)


def light(m: MapFile, pos, value: float, color, style: int = 0, wait: float | None = None) -> None:
    keys: dict[str, object] = {"light": value, "_color": color}
    if style:
        keys["style"] = style
    if wait is not None:
        keys["wait"] = wait
    m.add(point_entity("light", pos, **keys))


def torch(m: MapFile, wall_pos, normal: str, z: float = 160) -> None:
    """Wall torch: a wooden sconce on the wall, a flickering orange light in
    front of it and a looping crackle."""
    x, y = wall_pos
    dx, dy = {"+x": (1, 0), "-x": (-1, 0), "+y": (0, 1), "-y": (0, -1)}[normal]
    # Sconce: 16 deep from the wall, 16 wide, 32 tall.
    sx0, sx1 = (x, x + 16 * dx) if dx else (x - 8, x + 8)
    sy0, sy1 = (y, y + 16 * dy) if dy else (y - 8, y + 8)
    m.add(brush_entity("func_detail", box((min(sx0, sx1), min(sy0, sy1), z - 32),
                                         (max(sx0, sx1), max(sy0, sy1), z), BEAM)))
    pos = (x + 32 * dx, y + 32 * dy, z + 16)
    light(m, pos, 230, TORCH, STYLE_TORCH, wait=0.6)
    m.add(point_entity("ambient_sound", pos, noise="world/torch_loop", volume=0.6, radius=400))


def lantern(m: MapFile, wall_pos, normal: str, z: float = 176, value: float = 220) -> None:
    """Arcane lantern: a glowing rune block on the wall with a violet,
    slowly pulsing light (Nexus B colour identity)."""
    x, y = wall_pos
    dx, dy = {"+x": (1, 0), "-x": (-1, 0), "+y": (0, 1), "-y": (0, -1)}[normal]
    sx0, sx1 = (x, x + 16 * dx) if dx else (x - 8, x + 8)
    sy0, sy1 = (y, y + 16 * dy) if dy else (y - 8, y + 8)
    m.add(brush_entity("func_detail", box((min(sx0, sx1), min(sy0, sy1), z - 24),
                                         (max(sx0, sx1), max(sy0, sy1), z), "rune_glow1")))
    pos = (x + 32 * dx, y + 32 * dy, z - 8)
    light(m, pos, value, LANTERN, STYLE_PULSE, wait=0.5)
    m.add(point_entity("env_glow", (x + 20 * dx, y + 20 * dy, z - 12), model="sprites/glow_soft",
                       rendercolor=LANTERN, scale=0.5, renderamt=180))


# ---------------------------------------------------------------------------
# Areas
# ---------------------------------------------------------------------------

def _covenant_side(m: MapFile) -> None:
    # Spawn yard: 5 spawns facing north, buy zone over the whole yard.
    for x in (-256, -128, 0, 128, 256):
        m.add(point_entity("info_player_covenant", (x, -1600, SPAWN_Z), angle=90))
    m.add(brush_entity("func_buyzone", box((-448, -1728, 0), (448, -1280, 128), "trigger"), team=1))
    m.world([crate(-352, -1376), crate(-352, -1440, 48), crate(352, -1376, 64, 40)])
    # B yard cover.
    m.world([crate(960, -1344), crate(1024, -1344, 48), crate(1344, -1600, 64, 40),
             box((1152, -1504, 0), (1280, -1472, 40), {"top": "gb_trim", "all": "gb_wall"})])


def _a_lane(m: MapFile) -> None:
    # A yard: a 20 degree ramp up to the rampart (z=128) along the west wall.
    run = ramp_run(128, 20.0)
    brush, _ = ramp((-1888, -1216 - run, 0), "+y", 256, 128, 20.0,
                    {"slope": "stone_floor1", "all": "stone_block1"})
    m.world(brush)
    m.world([crate(-1696, -1312), crate(-1696, -1376, 48), crate(-1888, -1664, 64, 40)])
    # Rampart cover: low crates and one standing block, keeping the long
    # north-south sightline (~2700 units from the yard to the tower) open.
    m.world([
        crate(-1824, -640, 64, 40, z=128),
        box((-2016, -160, 128), (-1952, -64, 224), DETAIL_STONE),
        crate(-1824, 448, 64, 40, z=128),
        box((-2016, 640, 128), (-1984, 704, 184), DETAIL_STONE),  # 56 crouch-jump step
    ])
    # Stair tower: landing at rampart height, 8 steps of 16 down to the floor.
    m.world(box((-2016, 960, 0), (-1760, 1344, 128), DETAIL_STONE))
    m.world(stairs((-1504, 1152, 0), "-x", 384, 16, 32, 8, DETAIL_STONE))
    light(m, (-1632, 1152, 320), 260, TORCH, STYLE_TORCH, wait=0.45)
    light(m, (-1888, 1152, 320), 220, NEUTRAL, wait=0.5)
    m.add(point_entity("ambient_sound", (-1632, 1152, 320), noise="world/torch_loop", volume=0.5,
                       radius=400))


def _great_hall(m: MapFile) -> None:
    # Nexus A volume (plant zone) over the gb_nexus_a floor marker.
    m.add(brush_entity("func_nexus", box((-1184, 1216, 0), (-864, 1536, 128), "trigger"), site="A"))
    # Throne dais and throne against the north wall.
    m.world(box((-1120, 1632, 0), (-928, 1728, 24), {"top": "wood_plank1", "all": "stone_block1"}))
    m.world(box((-1056, 1680, 24), (-992, 1728, 120), "stone_block1"))
    # Six octagonal stone pillars (func_detail: they do not split vis).
    detail(m, [prism((x, y), 32, 8, 0, 384, "stone_block1") for x in (-1264, -688) for y in (1040, 1312, 1584)])
    # Site cover: a low crate pair and a standing stone block.
    m.world([crate(-1088, 1312, 64, 40), crate(-1088, 1376, 48),
             box((-944, 1424, 0), (-880, 1520, 96), DETAIL_STONE)])
    # Warm identity: eight flickering wall torches plus a dim warm fill.
    for pos, normal in (((-1376, 1000), "+x"), ((-1376, 1560), "+x"), ((-576, 1300), "-x"),
                        ((-576, 1600), "-x"), ((-1280, 1728), "-y"), ((-736, 1728), "-y"),
                        ((-1296, 896), "+y"), ((-800, 896), "+y")):
        torch(m, pos, normal)
    for y in (1120, 1504):   # two warm chandeliers (static)
        light(m, (-976, y, 320), 260, (255, 190, 130), wait=0.4)


def _mid(m: MapFile) -> None:
    # Portcullis: a vertical func_door in the gate doorway; opens upward on
    # first touch and stays open (a round timer will drive it in Phase 3).
    m.add(brush_entity("func_door", box((-96, -1256, 0), (96, -1240, 160), "metal_plate1"),
                       angle=-1, speed=64, lip=8, wait=-1, sounds=2))
    # Gatehouse pillars and lights.
    detail(m, [prism((x, y), 24, 8, 0, 256, "stone_block1") for x in (-176, 176) for y in (-1056, -800)])
    light(m, (0, -1056, 208), 220, NEUTRAL, wait=0.5)
    light(m, (0, -800, 208), 220, NEUTRAL, wait=0.5)
    # Inner bailey: battlement (z=192) along the south wall, reached by a
    # func_plat lift (drawn raised; it starts lowered with its top at z=8).
    m.world(box((-640, -512, 0), (-256, -384, 192), DETAIL_STONE))
    m.world(box((-640, -400, 192), (-272, -384, 232), "stone_block1"))  # 40-unit parapet
    m.add(brush_entity("func_plat", box((-256, -512, 8), (-128, -384, 192),
                                         {"top": "metal_plate1", "all": "wood_plank1"}),
                       height=184, speed=150, sounds=1))
    # Well (40-unit ledge / crouch cover), crates and a low wall.
    m.world(prism((384, -224), 56, 8, 0, 40, "stone_block1"))
    m.world([crate(-480, -96), crate(-480, -32, 48), crate(480, 256, 64, 40),
             box((-384, 336, 0), (-256, 368, 40), "stone_block1"),
             box((256, 448, 0), (384, 512, 56), DETAIL_STONE)])  # 56-unit crouch-jump ledge
    # Sandbox start and three training dummies near mid.
    m.add(point_entity("info_player_start", (0, -256, SPAWN_Z), angle=90))
    for x, y in ((-256, 192), (0, 320), (256, 192)):
        m.add(point_entity("info_target_dummy", (x, y, SPAWN_Z), angle=270, health=100, respawn=3))
    light(m, (-608, 64, 256), 200, NEUTRAL, wait=0.5)
    light(m, (608, 64, 256), 200, NEUTRAL, wait=0.5)


def _warden_side(m: MapFile) -> None:
    for x in (-192, -96, 0, 96, 192):
        m.add(point_entity("info_player_warden", (x, 1600, SPAWN_Z), angle=270))
    m.add(brush_entity("func_buyzone", box((-320, 1280, 0), (320, 1728, 128), "trigger"), team=2))
    light(m, (-160, 1504, 224), 220, NEUTRAL, wait=0.5)
    light(m, (160, 1504, 224), 220, NEUTRAL, wait=0.5)


def _courtyard_and_chapel(m: MapFile) -> None:
    m.add(brush_entity("func_nexus", box((1216, 704, 0), (1600, 1088, 128), "trigger"), site="B"))
    # Site cover.
    m.world([box((1280, 896, 0), (1344, 1024, 96), DETAIL_STONE), crate(1472, 800, 64, 40),
             box((1088, 640, 0), (1216, 672, 40), "stone_block1")])
    # Wooden walkway along the east wall (func_detail) on four posts, with a
    # ladder at its south end.
    detail(m, [box((1728, 512, 128), (1856, 1088, 144), {"top": WOOD, "all": BEAM})]
           + [box((1736, y - 8, 0), (1752, y + 8, 128), BEAM) for y in (528, 720, 912, 1072)])
    m.add(brush_entity("func_ladder", box((1760, 496, 0), (1824, 512, 160), "ladder1")))
    # Alpha-tested grate in the chapel window (func_wall: blocks movement,
    # not sight).
    m.add(brush_entity("func_wall", box((1568, 1244, 64), (1632, 1252, 160), "{grate1")))
    # Cool identity: violet arcane lanterns with a slow pulse.
    for pos, normal in (((960, 704), "+x"), ((960, 1152), "+x"), ((1856, 448), "-x"),
                        ((1856, 1152), "-x"), ((1152, 1600), "+x"), ((1664, 1600), "-x")):
        lantern(m, pos, normal)
    # Chapel: a pew either side of the aisle, altar, soft fill light.
    m.world([box((x0, 1328, 0), (x0 + 160, 1360, 40), {"top": WOOD, "all": BEAM}) for x0 in (1200, 1456)])
    m.world(box((1344, 1600, 0), (1472, 1648, 48), "stone_block1"))
    light(m, (1408, 1472, 272), 240, (220, 215, 255), wait=0.45)
    m.add(point_entity("ambient_sound", (1408, 800, 256), noise="world/wind_loop", volume=0.5, radius=1536))


def _catacombs(m: MapFile) -> None:
    # Entry: landing at yard level, 10 steps of 16 down to z=-160.
    m.world(box((1664, -1600, -160), (1920, -1440, 0), DETAIL_STONE))
    m.world(stairs((1792, -1200, -160), "-y", 256, 16, 24, 10, DETAIL_STONE))
    # Exit into the courtyard: 10 steps up plus a 16-unit landing.
    m.world(stairs((1504, 128, -160), "+y", 192, 16, 24, 10, DETAIL_STONE))
    m.world(box((1408, 368, -160), (1600, 384, 0), DETAIL_STONE))
    # Crypt sarcophagi (crouch cover).
    m.world([box((1488, -80, -160), (1584, -32, -120), "stone_block1"),
             box((1680, 32, -160), (1776, 80, -120), "stone_block1")])
    # Candles: dim, warm, flickering.
    for y in (-960, -640, -320):
        light(m, (1744, y, -64), 190, CANDLE, STYLE_CANDLE, wait=0.7)
    light(m, (1792, -1344, 64), 180, CANDLE, STYLE_CANDLE, wait=0.6)
    light(m, (1648, 0, -48), 190, CANDLE, STYLE_CANDLE, wait=0.7)
    light(m, (1504, 256, 64), 160, CANDLE, STYLE_CANDLE, wait=0.8)
    m.add(point_entity("ambient_sound", (1808, -640, -96), noise="world/wind_loop", volume=0.25, radius=768))


def _corridor_lights(m: MapFile) -> None:
    """Neutral fill lights in the gray connective corridors."""
    for pos in ((-1408, -1520, 128), (-1024, -1520, 128), (-640, -1520, 128),   # a_approach
                (576, -1520, 128),                                              # b_approach
                (-896, 336, 128), (-1072, 656, 128),                            # a_link
                (0, 736, 128), (0, 1088, 160),                                  # mid_north, ws_south
                (-384, 1040, 128),                                              # ws_a
                (544, 1472, 128), (928, 1472, 128),                             # ws_b
                (800, 480, 128)):                                               # b_link
        light(m, pos, 190, NEUTRAL, wait=0.6)
