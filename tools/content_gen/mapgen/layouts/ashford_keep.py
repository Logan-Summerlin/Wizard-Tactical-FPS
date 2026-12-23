"""ashford_keep: Ashford Keep, a castle stormed at golden hour (``sky_gold``), half of it outdoors.

The first map every player sees, so it is the plainest of the five: two teams on one axis, a bailey
between them and a site on either hand. The Covenant has broken the outer gate in the west and starts in
the barbican; the Wardens start in the keep in the east. Nexus A is the chapel court in the south (open,
warm), Nexus B the great hall in the north (roofed, cool).

Plan (+x east, +y north; a column is 46 u, a row 96 u; ``=`` is a doorway, ``"`` a covered way, ``#`` the
curtain wall)::

         +------------------------------+------------------+
         | cellar    UNDERCROFT     stair    throne dais   |
         |            (z -128)        ===                  |
         |                              |     NEXUS B      |
         +--===-----------===-----------+    GREAT HALL    |
             "             "            |                  |  +---------------+
         +--===-------+    "            |                  ====               |
         |            | +-===-+         |                  |  |               |
         |            ===     |      +--+===+---------+----++ |    ARMOURY    |
         |  KITCHEN   | |     |      |buttery         |     ===               |
         |            | larder|      |      |         |     | |               |
         |            | |     |  +---+===---+-------+ |store| |               |
         +===---------+ |     ====        #         ===     | +----------===--+
    +-----===-+         +-----+  |        #         | +-----+         +--===---+
    |         |                  |        =   cask  |                 |        |
    |BARBICAN |                  | well   #         |                 |        |
    |Covenant |                  |        #         |                 |  KEEP  |
    |  spawn  |                  | BAILEY #    oak  | (donjon)        | Warden |
    |         |                  |        =         |                 | spawn  |
    |         |         +-----+  |        #         | +-----+         |        |
    +===------+         |guard|  | wagon  #         | |     |         +===-----+
    +===--------------+ |room ====        #         ===lodge| +--------===----+
    |                 ===-----+--===--------===-----+-+-----===               |
    |                 | +-----+   "          "        +-----+ |               |
    |   OUTER WARD    == stair    " RAMPART  "         stair ==    GARDEN     |
    |                 | +---------"----------"-----balcony--+ |               |
    |     market      |           "    +----===-----------+   |               |
    |                 |           "    |                  =====               |
    ++-===-+--+-------+----------===-+ |                  |   +--===----------+
     |     |  |                      | |                  +------===-+
     |gate-====      TILT YARD       | |     NEXUS A      |          |
     |house|  |       (lists)        | |                  =  chapel  |
     +-----+  |                      ===   CHAPEL COURT   |          |
              |                      | |                  +----------+
              +----------------------+ +------------------+

Callouts: **barbican** (Covenant spawn), **ward**, **market**, **gatehouse**, **tilt yard**, **stand**,
**A gate**, **court** (Nexus A), **founder** (the knight on his plinth), **tomb house**, **chapel**,
**guardroom**, **bailey** (mid), **well**, **wagon**, **oak**, **breach**, **postern** (bailey to tilt yard),
**cloister** (bailey to court), **rampart**, **tower**, **balcony**, **kitchen**, **larder**, **hatch**,
**cellar**, **undercroft**, **crypt stair**, **hall** (Nexus B), **dais**, **buttery**, **armoury**,
**store**, **lodge**, **garden**, **keep** (Warden spawn).

Lanes. A main: ward, gatehouse, tilt yard, A gate. B main: kitchen, cellar or larder hatch, undercroft,
crypt stair. Mid: guardroom or larder, then the bailey, cut in two by the broken curtain wall with an arch
at either end; from mid the cloister leads to A and the buttery to B, each within 4 s of the direct way.
Over mid the rampart joins the ward to the garden, with a balcony over Nexus A. The Wardens reach A through
the garden (the arch by the balcony, or the chapel) and B through the armoury; the shortest rotation runs
through the bailey.

Sites. **A**: the founder's plinth and the tomb house are standing cover, two tomb chests are crouch cover;
entrances from the A gate, the cloister, the garden arch and the chapel, and the drop from the balcony.
**B**: four pillars, long tables, the dais; entrances from the crypt stair, the buttery and the armoury.

Skill routes (all on ``kit_skill``):

1. **The breach** (signature): the curtain wall's north end is a 112 stump with a 56 ledge on either side,
   two crouch-jumps from one half of the bailey to the other, away from both arches.
2. **Tomb house jump**: from the balcony (176) a 220 strafe jump onto the tomb house over Nexus A; missing
   it is a drop into the site.
3. **Rampart drop**: a gap in the parapet (x -208..-112), 176 down into the west bailey.
4. **The royal stand**: a 56 ledge that looks over the tilt barrier.

Set pieces: the stormed outer gate with its battering ram; the ward's half-timbered street and market; the
gatehouse and its raised portcullis; the tilt yard with tents, stand and trebuchet; the chapel front (rose
window, gable, bell tower) and the starred vault inside; the well-house; the fountain garden; the great hall
with its throne and its hearth of cold crystal; the vaulted undercroft. Over the walls: the donjon, towers,
roofs and cypresses.

The sky: one air box lies over all the roofs (``SKY_BOX``), so every yard sees the same skyline; the yards
end at ``ROOF_Z`` in the built map. A player clip stands on every wall top.

Light: a warm sun out of the north-west (azimuth 140, as painted on the sky), falling at 44 degrees so that it
reaches the yards' floors. A is all sun and gold; B is lit by moon-coloured fills, arcane lanterns and crystal
braziers. Rooms between them carry lanterns, torches and hearths; every doorway has a fill light, so the
next room can be read before a player enters it.

As built (``tools/ci/map_report.py``, full compile; bot balance: docs/design/maps-prealpha.md, section 7):

==============================  ==============================================
Envelope (navmesh)              3,384 x 3,272 u
Covenant -> A / B               13.0 s / 12.4 s
Wardens -> A / B                7.9 s / 7.5 s
Rotation A <-> B                11.9 s
Mid lead (bunny-hop)            0.3 s (0.3 s)
First contact                   7.1 s; 4 areas (mid, rampart, A gate, crypt stair)
Detour through mid to A / B     2.8 s / 2.3 s
Longest sightline               2,250 u (gatehouse to court), the only one over 2,200
Spawn sight                     0 / 0
Light                           mean luxel 110.8, no floor under 22%
Map data (budget 26 MB)         13.9 MB
Lightmap pages, entities        2 of 8, 311 of 512
Textures                        84
==============================  ==============================================
"""

from __future__ import annotations

import dataclasses
import math

from .. import dressing as D
from .. import lighting as L
from .. import prefabs as P
from ..brushes import box, prism
from ..mapfile import MapFile, point_entity
from ..negspace import NegativeSpace, Walls

NAME = "ashford_keep"
TITLE = "Ashford Keep"
SKY = "sky_gold"

#: The yards' wall tops and the roofs' level: one open sky lies over the whole castle above it.
ROOF_Z = 288
SKY_Z = 896
WALK_Z = 176        # the rampart walk
CRYPT_Z = -128      # the cellar and the undercroft
ENV_MINS = (-1904, -1856, -192)
ENV_MAXS = (1808, 1728, SKY_Z + 16)
SKY_BOX = ((-1888, -1840, ROOF_Z), (1792, 1712, SKY_Z))

#: Golden hour with the painted sky's sun (SKY_LIGHTS["sky_gold"]: azimuth 140). The disc hangs at 20
#: degrees; the light falls steeper, or every yard floor would lie in the shadow of its own wall.
SUN = {**L.GOLDEN_HOUR.sun, "angle": 320, "pitch": -44, "_light": 208, "_ambient": 600, "_color": (255, 208, 148)}
#: The yards' recipe: a bright sky dome and light floor keep shaded floors inside P33's 4:1.
OUT = dataclasses.replace(L.GOLDEN_HOUR, minlight=104, sun=SUN, fixtures={
    "torch": L.Fixture(150, 0.8), "brazier": L.Fixture(150, 0.7), "lantern": L.Fixture(150, 0.7),
    "site": L.Fixture(150, 0.7)})
#: The rooms' recipe; the kit's forge would burn out the kitchen floor in front of the hearth.
IN = dataclasses.replace(L.INDOOR, fixtures={"forge": L.Fixture(190, 0.7)})
#: Fire in daylight is paler than the kit's torch orange, or it paints the sandstone red.
FIRE = (255, 196, 132)
#: The hall and the undercroft are lit by witch fire: Nexus B is the cool site.
MOON = (204, 216, 255)

STONE = {"top": "ak_flagstone", "all": "ak_sandstone"}
WALL = {"top": "ak_flagstone", "all": "ak_bigstone"}
TRIM = "ak_trim"
OAK = "wood_beam1"

# Themes: (floor, wall, ceiling).
W_YARD = Walls("ak_bigstone", ("ak_base", 64))
YARD = ("ak_yard", W_YARD, "ak_timber")
LISTS = ("ak_grass", W_YARD, "ak_timber")
COURT = ("ak_flagstone", Walls("ak_sandstone", ("ak_base", 64), ("ak_frieze", 64)), "ak_timber")
GARDEN = ("ak_grass", Walls("ak_oldwall", ("ak_base", 64)), "ak_timber")
WALK = ("ak_flagstone", "ak_sandstone", "ak_timber")
#: The ward is a street of houses: a stone ground floor, half-timbering above (_timber_storey).
STREET = ("ak_yard", Walls("ak_plaster", ("ak_bigstone", 208)), "ak_timber")
GATE = ("ak_yard", "ak_sandstone", "stone_block1")
GUARD = ("ak_planks", Walls("ak_plaster", ("ak_base", 64)), "ak_timber")
POSTERN = ("ak_yard", "ak_sandstone", "stone_block1")
CLOISTER = ("ak_herring", "ak_oldwall", "ak_timber")
KITCHEN = ("ak_herring", Walls("ak_oldwall", ("ak_base", 64)), "ak_planks")
LARDER = ("ak_planks", Walls("ak_plaster", ("ak_base", 64)), "ak_timber")
CRYPT = ("stone_floor1", Walls("fm_bigstone", ("fm_base", 64)), "stone_block1")
HALL = ("vt_checker", Walls("ak_bigstone", ("ak_base", 64), ("ak_frieze", 64)), "ak_coffer")
CHAPEL = ("ak_tile", Walls("ak_plaster", ("ak_base", 64), ("ak_frieze", 64)), "vt_stars")
ARMS = ("vt_hex", Walls("ak_panel", ("ak_base", 64)), "ak_timber")
SOLAR = ("vt_parquet", Walls("ak_panel", None, ("ak_frieze", 64)), "ak_coffer")

# Yards, open to the sky: name, mins (x, y, z), maxs (x, y), theme.
YARDS = [
    ("barbican", (-1760, -352, 0), (-1312, 352), YARD),
    ("ward", (-1760, -1088, 0), (-928, -448), STREET),
    ("tilt", (-1312, -1664, 0), (-256, -1152), LISTS),
    ("court", (-160, -1664, 0), (704, -928), COURT),
    ("bailey", (-448, -512, 0), (448, 512), YARD),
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
    ("lodge", (544, -640, 0), (832, -272, 208), GUARD),
    ("keep", (1264, -352, 0), (1680, 352, 256), SOLAR),
    ("kitchen", (-1536, 448, 0), (-928, 1024, 240), KITCHEN),
    ("larder", (-832, 304, 0), (-544, 896, 208), LARDER),
    ("hatch_stair", (-816, 896, CRYPT_Z), (-656, 1120, 160), CRYPT),
    ("hatch_foot", (-816, 1120, CRYPT_Z), (-656, 1248, 16), CRYPT),
    ("cellar_stair", (-1504, 1024, CRYPT_Z), (-1312, 1216, 160), CRYPT),
    ("cellar", (-1536, 1216, CRYPT_Z), (-1152, 1632, 48), CRYPT),
    ("undercroft", (-1152, 1248, CRYPT_Z), (-352, 1632, 64), CRYPT),
    ("crypt_stair", (-352, 1456, CRYPT_Z), (-96, 1632, 176), CRYPT),
    ("hall", (-96, 832, 0), (768, 1664, 272), HALL),
    ("buttery", (-240, 544, 0), (80, 800, 176), LARDER),
    ("armoury", (896, 448, 0), (1664, 1088, 224), ARMS),
    ("store", (544, 304, 0), (832, 768, 208), LARDER),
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
#: Openings without a door volume of their own (stair heads and feet) that get an arch too: the middle of
#: the sill, the axis the opening spans, width, height, depth.
OPENINGS = [((-736, 904, 0), "x", 160, 160, 16), ((-736, 1240, CRYPT_Z), "x", 160, 144, 16),
            ((-104, 1544, 0), "y", 176, 176, 16), ((-344, 1544, CRYPT_Z), "y", 176, 192, 16)]
DOOR_THEME = ("ak_flagstone", "ak_sandstone", "ak_sandstone")

SITE_A = ((96, -1536, 0), (608, -1088, 128))
SITE_B = ((208, 1024, 0), (720, 1472, 128))
COV_ZONE = ((-1760, -352, 0), (-1312, 352, 128))
WAR_ZONE = ((1264, -352, 0), (1680, 352, 128))
SPAWN_ROW = (-160, -80, 0, 80, 160)
COV_X = -1536
WAR_X = 1504
COV_EXITS = ((-1424, 400), (-1648, -400))  # to the kitchen, to the ward
WAR_EXITS = ((1576, 400), (1368, -400))    # to the armoury, to the garden

# Bot hints: (kind, team, x, y[, floor z]) -- docs/design/map-rules.md §1.
HINTS = [
    (P.PLANT, P.BOTH, 352, -1312), (P.PLANT, P.BOTH, 224, -1184),
    (P.COVER, P.WARDENS, 640, -1000), (P.COVER, P.WARDENS, 640, -1600), (P.COVER, P.WARDENS, 800, -1376),
    (P.COVER, P.COVENANT, -96, -1240), (P.COVER, P.COVENANT, 0, -1600),
    (P.RETAKE, P.WARDENS, 800, -1008), (P.RETAKE, P.WARDENS, 960, -1376),
    (P.PLANT, P.BOTH, 464, 1248), (P.PLANT, P.BOTH, 304, 1376),
    (P.COVER, P.WARDENS, 704, 1600), (P.COVER, P.WARDENS, 704, 1140), (P.COVER, P.WARDENS, 240, 900),
    (P.COVER, P.COVENANT, -40, 1400), (P.COVER, P.COVENANT, 0, 1100),
    (P.RETAKE, P.WARDENS, 832, 992), (P.RETAKE, P.WARDENS, 0, 760),
    (P.CHOKE, P.BOTH, 0, 192), (P.CHOKE, P.BOTH, 0, -200), (P.CHOKE, P.BOTH, -208, -1536),
    (P.CHOKE, P.BOTH, -120, 1544),
    (P.SNIPER, P.BOTH, -1200, -1250), (P.SNIPER, P.BOTH, -300, -600, WALK_Z), (P.SNIPER, P.BOTH, 300, -600, WALK_Z),
]


def negative_space() -> NegativeSpace:
    """The air players move through (the report's rooms, yards and doorways)."""
    return _air(yards_open=True)


def _air(yards_open: bool) -> NegativeSpace:
    """The air boxes. ``yards_open``: the yards end in a sky surface of their own, which is how the
    dressing and the report want them; else they open into one sky over all the roofs (the built map)."""
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture=SKY, filler="ak_sandstone")
    for name, mins, (x1, y1), (floor, wall, ceil) in YARDS:
        top = SKY_Z if yards_open else ROOF_Z
        ns.add(name, mins, (x1, y1, top), floor=floor, wall=wall, ceil=ceil, sky=yards_open)
    for name, mins, maxs, (floor, wall, ceil) in ROOMS:
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil)
    for name, mins, maxs, _ in DOORS:
        floor, wall, ceil = DOOR_THEME
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil)
    if not yards_open:
        ns.add("sky", *SKY_BOX, floor="ak_rooftile", wall=SKY, ceil=SKY, sky=True)
    return ns


def build() -> MapFile:
    """The whole map: solid shell, gameplay entities, structure, dressing area by area, light."""
    m = MapFile(TITLE)
    ns = negative_space()
    m.world(_air(yards_open=False).build())
    _gameplay(m)
    _structure(m)
    _doors(m)
    _wall_tops(m, ns)
    _curtain_wall(m)
    for dress in (_barbican, _ward, _gatehouse, _tilt_yard, _chapel_court, _chapel, _garden, _bailey, _keep,
                  _kitchens, _crypt, _great_hall, _armoury, _small_rooms):
        _place(m, dress(ns))
    _place(m, _rampart())
    _place(m, _skyline())
    _lighting(m, ns)
    return m


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

def _place(m: MapFile, parts: list[P.Prefab]) -> None:
    """Put an area's parts in the map as one detail entity."""
    P.merge(parts).place(m)


def _block(x0, y0, z0, x1, y1, z1, tex) -> P.Prefab:
    """One detail box."""
    return P.Prefab(detail=[box((x0, y0, z0), (x1, y1, z1), tex)])


def _ring(x: float, y: float, r: float, sides: int, phase: float = 0.0) -> list[tuple[float, float]]:
    """The corners of a regular polygon."""
    turn = [math.radians(phase + 360 * i / sides) for i in range(sides)]
    return [(x + r * math.cos(a), y + r * math.sin(a)) for a in turn]


def _cone(x: float, y: float, r0: float, r1: float, z0: float, z1: float, tex, sides: int = 8) -> P.Prefab:
    """An upright frustum: spires, tent roofs, cypresses."""
    lo, hi = _ring(x, y, r0, sides, 180 / sides), _ring(x, y, r1, sides, 180 / sides)
    return P.Prefab(detail=[P.solid_between([(a, b, z0) for a, b in lo], [(a, b, z1) for a, b in hi], tex)])


def _pyramid(x0, y0, x1, y1, z0, z1, tex) -> P.Prefab:
    """A four-sided spire."""
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    lo = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)]
    hi = [(cx + (x - cx) * 0.04, cy + (y - cy) * 0.04, z1) for x, y, _ in lo]
    return P.Prefab(detail=[P.solid_between(lo, hi, tex)])


def _flag(x: float, y: float, z: float, cloth: str) -> P.Prefab:
    """A flag on an iron pole."""
    return P.Prefab(ghost=[box((x - 2, y - 2, z), (x + 2, y + 2, z + 88), "metal_plate1"),
                           box((x + 2, y - 1, z + 50), (x + 58, y + 1, z + 84), cloth)])


def _merlons(lo: float, hi: float) -> list[float]:
    """Where 32-wide merlons start on a battlement from ``lo`` to ``hi``: one at each corner, about 72 apart."""
    count = max(2, round((hi - lo) / 72))
    return [lo + (hi - lo - 32) * i / (count - 1) for i in range(count)]


def _tower(x0, y0, x1, y1, top: float, spire: float = 0, roof="ak_rooftile") -> P.Prefab:
    """A square tower on the roofs: string courses, a corbelled battlement, a spire if asked for."""
    out = _block(x0, y0, ROOF_Z, x1, y1, top, "ak_bigstone")
    out += _block(x0 - 6, y0 - 6, (ROOF_Z + top) / 2, x1 + 6, y1 + 6, (ROOF_Z + top) / 2 + 12, "ak_sandstone")
    out += _block(x0 - 12, y0 - 12, top - 24, x1 + 12, y1 + 12, top, "ak_sandstone")
    for x in _merlons(x0 - 12, x1 + 12):
        for y in (y0 - 12, y1 - 4):
            out += _block(x, y, top, x + 32, y + 16, top + 32, "ak_sandstone")
    for y in _merlons(y0 - 12, y1 + 12)[1:-1]:
        for x in (x0 - 12, x1 - 4):
            out += _block(x, y, top, x + 16, y + 32, top + 32, "ak_sandstone")
    if spire:
        out += _pyramid(x0 + 4, y0 + 4, x1 - 4, y1 - 4, top, top + spire, roof)
    return out


def _round_tower(x: float, y: float, r: float, z0: float, top: float, cone: float, roof="ak_rooftile") -> P.Prefab:
    """A round tower with a corbelled head under a tiled cone (rounder if it stands on the ground)."""
    sides = 8 if z0 else 12
    det = [prism((x, y), r, sides, z0, top, "ak_sandstone"),
           prism((x, y), r + 8, sides, top - 40, top, "ak_bigstone")]
    return P.Prefab(detail=det) + _cone(x, y, r + 18, 2, top, top + cone, roof, sides)


def _timber_house(x0, y0, x1, y1, eaves: float, ridge_z: float, front: str, roof="ak_rooftile") -> P.Prefab:
    """A half-timbered house on the roofs, its gable and lit windows on the ``front`` side."""
    out = _block(x0, y0, ROOF_Z, x1, y1, eaves, "ak_plaster")
    ridge = "x" if front in ("+x", "-x") else "y"
    out += P.gable_roof((x0, y0, eaves), (x1, y1, ridge_z), ridge, roof, "ak_plaster")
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
        out += P.hanging(f.pt(0, t, 14), front, "ak_window", high - 28)
    return out


def _wagon(x: float, y: float, along: str, tilt: bool = True) -> P.Prefab:
    """A wagon 160 long and 64 wide: a solid bed 40 tall under a canvas tilt or a load of crates and
    casks (96 and more: standing cover)."""
    f = P.Frame((x, y, 0), along)
    det = [f.box(-80, 80, -28, 28, 0, 40, {"top": "ak_planks", "all": "ak_timber"})]
    for s in (-52, 52):
        for t0, t1 in ((-34, -28), (28, 34)):
            det.append(f.prism_t(_ring(s, 20, 20, 8), t0, t1, OAK))
    if tilt:
        cloth = [(-32, 40), (32, 40), (32, 84), (20, 104), (-20, 104), (-32, 84)]
        hoop = [(-34, 40), (34, 40), (34, 85), (21, 107), (-21, 107), (-34, 85)]
        det.append(f.prism_s(cloth, -72, 72, "fm_canvas"))
        det += [f.prism_s(hoop, s - 3, s + 3, OAK) for s in (-60, 0, 60)]
        return P.Prefab(detail=det)
    det += [f.box(-78, -20, -28, 28, 40, 98, "crate1"), f.box(-16, 30, -28, 28, 40, 88, "ak_door"),
            f.box(-12, 26, -20, 24, 88, 116, "crate1")]
    out = P.Prefab(detail=det)
    for t in (-14, 14):
        out += P.barrel(f.pt(54, t, 40), 13, sides="fm_barrel")
    return out


def _ram(x: float, y: float, along: str) -> P.Prefab:
    """The battering ram that broke the outer gate: an iron-shod trunk slung in a wheeled shed."""
    f = P.Frame((x, y, 0), along)
    det = [f.box(-96, 96, -32, 32, 0, 40, {"top": "ak_planks", "all": "ak_timber"})]
    det += [f.box(s - 5, s + 5, t - 5, t + 5, 40, 100, OAK) for s in (-84, 84) for t in (-34, 34)]
    det += [f.prism_s([(-52, 92), (0, 156), (0, 146), (-44, 90)], -104, 104, "fm_shingle"),
            f.prism_s([(52, 92), (0, 156), (0, 146), (44, 90)], -104, 104, "fm_shingle")]
    for s in (-60, 60):
        for t0, t1 in ((-40, -32), (32, 40)):
            det.append(f.prism_t(_ring(s, 24, 24, 8), t0, t1, "fm_barrel"))
    det += [f.prism_s(_ring(0, 66, 13, 8), -80, 104, OAK), f.prism_s(_ring(0, 66, 16, 8), 104, 128, "metal_plate1")]
    det += [f.box(s - 1, s + 1, t - 1, t + 1, 66, 140, "metal_plate1") for s in (-48, 48) for t in (-13, 13)]
    return P.Prefab(detail=det)


def _bunting(x: float, y0: float, y1: float, z: float) -> P.Prefab:
    """A rope of coloured pennants across a yard, along y."""
    f = P.Frame((x, y0, 0), "+y")
    length = y1 - y0
    segments, per_segment = 5, 3
    hang = [z - 88 * (i / segments) * (1 - i / segments) for i in range(segments + 1)]
    out = P.Prefab()
    for i in range(segments):
        s0, step = length * i / segments, length / segments
        out.ghost.append(f.prism_t([(s0, hang[i]), (s0 + step, hang[i + 1]), (s0 + step, hang[i + 1] + 2),
                                    (s0, hang[i] + 2)], -1, 1, OAK))
        for k in range(per_segment):
            a, b = s0 + step * (k + 0.1) / per_segment, s0 + step * (k + 0.9) / per_segment
            top = hang[i] + (hang[i + 1] - hang[i]) * (k + 0.5) / per_segment
            cloth = ("vt_carpet", "vt_brass", "fm_blueboard", "ak_plaster")[(i * per_segment + k) % 4]
            out.ghost.append(f.prism_t([(a, top), (b, top), ((a + b) / 2, top - 34)], -0.5, 0.5, cloth))
    return out


def _armour(x: float, y: float, facing: str) -> P.Prefab:
    """A suit of plate armour on its stand, 108 tall."""
    f = P.Frame((x, y, 0), facing)
    det = [f.box(-14, 14, -16, 16, 0, 8, OAK), f.box(-5, 5, -10, -3, 8, 46, "metal_plate1"),
           f.box(-5, 5, 3, 10, 8, 46, "metal_plate1"),
           f.prism_s([(-11, 44), (11, 44), (17, 84), (-17, 84)], -9, 9, "metal_plate1"),
           f.box(-7, 7, -23, -15, 54, 86, "metal_plate1"), f.box(-7, 7, 15, 23, 54, 86, "metal_plate1"),
           prism((x, y), 8, 6, 86, 108, "metal_plate1")]
    return P.Prefab(detail=det) + P.shield(f.pt(9, 0, 48), facing, size=28)


def _paving(x0, y0, x1, y1, tex, cut: float = 0) -> P.Prefab:
    """A path or a patch of another ground, half a unit high; ``cut`` takes its corners off."""
    c = cut
    poly = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    if cut:
        poly = [(x0 + c, y0), (x1 - c, y0), (x1, y0 + c), (x1, y1 - c), (x1 - c, y1), (x0 + c, y1), (x0, y1 - c),
                (x0, y0 + c)]
    return P.Prefab(detail=[P.solid_between([(x, y, 0) for x, y in poly], [(x, y, 0.5) for x, y in poly], tex)])


def _timber_frame(ns: NegativeSpace, room: str, z0: float, z1: float) -> P.Prefab:
    """Half-timbering on a room's walls between two heights: sill, head and a stud about every 96."""
    out = P.Prefab()
    for run in D.wall_runs(ns, room, z0, z1, 24):
        f = P.Frame(run.point((run.lo + run.hi) / 2, z0), run.facing)
        half, high = run.length / 2, z1 - z0
        bays = max(1, round(run.length / 96))
        out.ghost += [f.box(0, 6, -half, half, 0, 10, "ak_timber"),
                      f.box(0, 6, -half, half, high - 10, high, "ak_timber")]
        for i in range(bays + 1):
            t = max(5 - half, min(half - 5, -half + run.length * i / bays))
            out.ghost.append(f.box(0, 4, t - 5, t + 5, 10, high - 10, "ak_timber"))
    return out


def _timber_storey(ns: NegativeSpace, room: str, z0: float) -> P.Prefab:
    """A half-timbered upper storey round a yard: a lit window in every other bay, tiled eaves on top."""
    out = _timber_frame(ns, room, z0, ROOF_Z)
    high = ROOF_Z - z0
    eaves = [(26, high - 12), (26, high - 6), (-72, high + 48), (-72, high - 12)]
    for run in D.wall_runs(ns, room, z0, ROOF_Z, 24):
        f = P.Frame(run.point((run.lo + run.hi) / 2, z0), run.facing)
        out.ghost.append(f.prism_t(eaves, -run.length / 2, run.length / 2, "ak_rooftile"))
        bays = max(1, round(run.length / 96))
        for i in range(0, bays, 2):
            out += P.hanging(run.point(run.lo + run.length * (i + 0.5) / bays, z0 + 13), run.facing, "ak_window", 54)
    return out


def _brazier(x: float, y: float, z: float, recipe: L.Recipe, colour, coals: str = "ef_ember") -> P.Prefab:
    """The kit's brazier with glowing coals heaped in it."""
    return P.brazier((x, y, z), recipe, colour) + P.Prefab(
        ghost=[prism((x, y), 15, 8, z + 40, z + 44, coals), prism((x, y), 8, 6, z + 44, z + 50, coals)])


def _pavilion(x: float, y: float, r: float, roof: str) -> P.Prefab:
    """A jousting tent: canvas walls (solid, standing cover), a coloured roof and a pennant."""
    det = [prism((x, y), r, 8, 0, 112, "fm_canvas"), prism((x, y), r + 8, 8, 104, 116, TRIM)]
    return (P.Prefab(detail=det) + _cone(x, y, r + 6, 4, 116, 116 + r * 1.3, roof)
            + _flag(x, y, 110 + r * 1.3, "kit_ban_cov"))


def _cypress(x: float, y: float, z: float, height: float) -> P.Prefab:
    """A cypress; those behind the walls (``z`` below the roofs) show only their crown."""
    out = P.Prefab(detail=[prism((x, y), 8, 6, z, z + 112, OAK)]) if z == 0 else P.Prefab()
    return (out + _cone(x, y, 20, 30, z + 104, z + 150, "mw_moss", 6)
            + _cone(x, y, 30, 2, z + 150, z + height, "mw_moss", 6))


def _oak(x: float, y: float, height: float, spread: float) -> P.Prefab:
    """A broad old tree: a thick trunk and overlapping crowns, their underside 136 above the floor."""
    out = P.Prefab(detail=[prism((x, y), 19, 8, 0, 96, OAK), prism((x, y), 14, 8, 96, height - 60, OAK)])
    crowns = ((0, 0, 1.0, 0.0), (0.62, 0.2, 0.62, -26.0), (-0.5, 0.45, 0.66, -8.0), (0.0, -0.6, 0.62, -30.0))
    for i, (dx, dy, k, dz) in enumerate(crowns):
        cx, cy, r = x + dx * spread, y + dy * spread, spread * k
        low = max(136.0, height * 0.52 + dz)
        leaf = ("ak_grass", "mw_moss", "grass1")[i % 3]
        out += _cone(cx, cy, r * 0.55, r, low, low + r * 0.5, leaf, 8)
        out += _cone(cx, cy, r, r * 0.35, low + r * 0.5, low + r * 1.15, leaf, 8)
    return out


def _sarcophagus(x: float, y: float, along: str) -> P.Prefab:
    """A tomb chest 128 x 64, 40 tall (crouch cover), a carved knight's slab on its lid."""
    hx, hy = (60, 28) if along == "x" else (28, 60)
    out = _block(x - hx, y - hy, 0, x + hx, y + hy, 39, {"top": "ak_sandstone", "all": "mw_arcade"})
    return out + P.floor_inlay((x, y, 39), "mw_slab", 56, "+x" if along == "x" else "+y", "ak_sandstone")


def _lantern(x: float, y: float, ceiling: float, drop: float) -> P.Prefab:
    """The kit's hanging lantern with leaded glass instead of a violet rune."""
    return P.hanging_lantern((x, y, ceiling), drop, IN, glass="ak_window")


def _hang(ns: NegativeSpace, room: str, textures, z: float = 104, height: float = 112, spacing: float = 224,
          sides: str = "") -> P.Prefab:
    """Pictures round a room's free walls, taking turns."""
    out = P.Prefab()
    for i, (x, y, at, facing) in enumerate(D.spots(ns, room, 72, z, height, spacing, sides, 16)):
        texture = textures[i % len(textures)]
        if texture == "{ak_shield":
            out += P.shield((x, y, at + height / 2 - 32), facing, size=64)
        elif texture.startswith("kit_ban"):
            out += P.banner((x, y, at), facing, "covenant" if texture == "kit_ban_cov" else "wardens")
        else:
            out += P.hanging((x, y, at), facing, texture, height)
    return out


# ---------------------------------------------------------------------------
# Structure
# ---------------------------------------------------------------------------

def _gameplay(m: MapFile) -> None:
    """Spawns, buy zones, the two Nexus sites and the bots' hints."""
    _place(m, [
        P.spawns("covenant", [(COV_X, y) for y in SPAWN_ROW], COV_EXITS), P.buy_zone(*COV_ZONE, "covenant"),
        P.spawns("wardens", [(WAR_X, y) for y in SPAWN_ROW], WAR_EXITS), P.buy_zone(*WAR_ZONE, "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"), P.sandbox_start((-300, 0, 0), 0), P.hints(HINTS)])


def _structure(m: MapFile) -> None:
    """Stairs (world brushes: players and the navmesh stand on them)."""
    _place(m, [P.stair_flight((-896, -752, 0), "+x", 160, WALK_Z, STONE),
               P.stair_flight((864, -752, 0), "-x", 160, WALK_Z, STONE),
               P.stair_flight((-1408, 1216, CRYPT_Z), "-y", 192, -CRYPT_Z, "stone_floor1"),
               P.stair_flight((-736, 1088, CRYPT_Z), "-y", 160, -CRYPT_Z, "stone_floor1"),
               P.stair_flight((-352, 1544, CRYPT_Z), "+x", 176, -CRYPT_Z, "stone_floor1", landing=64)])


def _doors(m: MapFile) -> None:
    """Every doorway is a round arch in a stone frame."""
    openings, parts = [*OPENINGS], []
    for _, (x0, y0, z0), (x1, y1, z1), across in DOORS:
        width, depth = (x1 - x0, y1 - y0) if across == "x" else (y1 - y0, x1 - x0)
        openings.append((((x0 + x1) / 2, (y0 + y1) / 2, z0), across, width, z1 - z0, depth))
    for centre, across, width, height, depth in openings:
        parts += [P.arch(centre, across, width, height - width / 2, height, depth, wall="ak_sandstone",
                         trim="stone_block1"),
                  P.door_frame(centre, across, width, height, depth, "stone_block1", trim=14, protrude=5)]
    _place(m, parts)


def _wall_tops(m: MapFile, ns: NegativeSpace) -> None:
    """Battlements round the yards over a string course (the ward has eaves), and a player clip above
    every wall: nobody climbs onto the roofs."""
    out = P.Prefab()
    for name, *_ in YARDS:
        for run in D.wall_runs(ns, name, ROOF_Z - 16, ROOF_Z, 16):
            f = P.Frame(run.point((run.lo + run.hi) / 2, ROOF_Z), P.OPPOSITE[run.facing])
            half = run.length / 2
            out.world.append(f.box(0, 16, -half, half, 0, SKY_Z - ROOF_Z, "clip"))
            if name == "ward":
                continue
            if ns.get(name).mins[2] == 0:
                out.ghost.append(f.box(-4, 0, -half, half, -12, 0, "ak_sandstone"))
            count = max(1, int(run.length // 88))
            for i in range(count):
                c = -half + run.length * (i + 0.5) / count
                out.detail.append(f.box(0, 24, c - 26, c + 26, 0, 40, "ak_sandstone"))
    out.place(m)


def _curtain_wall(m: MapFile) -> None:
    """The broken curtain wall across the bailey: whole and crenellated by the rampart, a ruin in the
    north, where two 56 ledges (skill route) lead over its stump."""
    t = 24
    m.world([box((-t, -512, 0), (t, -296, 256), WALL), box((-t, -296, 192), (t, -104, 256), WALL),
             box((-t, -104, 0), (t, 104, 256), WALL),
             box((-t, 296, 0), (t, 368, 216), WALL), box((-t, 368, 0), (t, 416, 160), WALL),
             box((-t, 416, 0), (t, 512, 112), WALL)])
    _place(m, [P.arch((0, -200, 0), "y", 192, 96, 192, 2 * t, wall="ak_bigstone", trim="stone_block1"),
               P.door_frame((0, -200, 0), "y", 192, 192, 2 * t, "stone_block1", trim=14, protrude=5)])
    _place(m, [P.crouch_ledge((-t - 64, 464, 0), "+x", 80, 64, "ak_bigstone"),
               P.crouch_ledge((t + 64, 464, 0), "-x", 80, 64, "ak_bigstone")])
    tops = [(y, y + 48, 256, 292) for y in (-508, -412, -316, -220, -124, -28)]
    tops += [(68, 104, 256, 280), (296, 324, 216, 244), (368, 388, 160, 178)]
    _place(m, [_block(-t, y0, z0, t, y1, z1, "ak_bigstone") for y0, y1, z0, z1 in tops]
           + [P.ivy((-t, y, z), "-x", w, h) for y, z, w, h in ((60, 256, 88, 150), (-440, 256, 128, 96))]
           + [P.ivy((t, y, z), "+x", w, h) for y, z, w, h in ((-20, 256, 150, 128), (330, 216, 64, 120))])


# ---------------------------------------------------------------------------
# The Covenant's half
# ---------------------------------------------------------------------------

def _barbican(ns: NegativeSpace) -> list[P.Prefab]:
    """The Covenant's camp behind the stormed outer gate."""
    x = -1760
    gate = [_block(x, -88, 0, x + 6, 88, 176, "ak_door"),
            P.arch((x + 10, 0, 0), "y", 176, 88, 200, 20, wall="ak_sandstone", trim="stone_block1"),
            _block(x, -112, 0, x + 20, -88, 200, "ak_sandstone"),
            _block(x, 88, 0, x + 20, 112, 200, "ak_sandstone"),
            _block(x, -120, 200, x + 28, 120, 216, "stone_block1"),
            P.shield((x + 20, 0, 206), "+x", size=72)]
    for y in (-172, 172):
        gate.append(_round_tower(x, y, 56, 0, 352, 96))
        gate.append(P.wall_torch((x + 56, y, 168), "+x", OUT, FIRE))
    camp = [_ram(-1384, 96, "+y"), _pavilion(-1384, -262, 60, "vt_carpet"),
            P.barrels((-1700, 300, 0), 3, sides="fm_barrel"), P.crate_stack((-1350, 290, 0), "tall"),
            P.weapon_rack((-1312, -96, 0), "-x"),
            _brazier(-1590, -300, 0, OUT, FIRE), _brazier(-1560, 300, 0, OUT, FIRE),
            P.floor_inlay((COV_X, 0, 0), "ak_medal", 288, "+x", disc=True)]
    walls = [_hang(ns, "barbican", ("kit_ban_cov", "{ak_shield"), 116, 112, 150, "+x"),
             P.ivy((-1312, -300, 276), "-x", 96, 170), P.ivy((-1312, 300, 280), "-x", 110, 150),
             P.ivy((-1400, -352, 270), "+y", 140, 120)]
    return gate + camp + walls


def _ward(ns: NegativeSpace) -> list[P.Prefab]:
    """The outer ward: the gatehouse front, a market along the south wall, an old oak."""
    front = [_round_tower(-1416, -1088, 52, 0, 420, 130), _round_tower(-1752, -1088, 52, 0, 420, 130),
             _block(-1700, -1088, 232, -1468, -1064, 288, "ak_sandstone"),
             P.shield((-1584, -1064, 236), "+y", size=56),
             P.Prefab(ghost=[box((-1696, -1098, 158), (-1472, -1094, 208), "{grate1")])]
    front += [_block(cx - 8, -1088, 212, cx + 8, -1070, 232, "stone_block1") for cx in range(-1684, -1480, 40)]
    market = [P.market_stall((-1240, -1080, 0), "+y", 144, canopy="vt_carpet"),
              P.market_stall((-1060, -1080, 0), "+y", 128, canopy="fm_blueboard"),
              P.barrels((-1340, -1050, 0), 2, sides="fm_barrel"), P.crate((-1240, -1030, 40), 24, 12, "crate1"),
              P.crate_stack((-968, -1040, 0), "low", "crate1")]
    yard = [_wagon(-1656, -720, "+y", tilt=False), _oak(-1210, -820, 300, 96),
            P.Prefab(detail=[prism((-1210, -820), 52, 8, 0, 16, "stone_block1")]),
            P.lamp_post((-1480, -500, 0), recipe=OUT), P.lamp_post((-968, -900, 0), recipe=OUT),
            _hang(ns, "ward", ("ak_tapestry", "kit_ban_cov", "{ak_shield"), 96, 104, 200, "+x-y+y"),
            P.ivy((-928, -940, 214), "-x", 150, 130), P.ivy((-1110, -1088, 214), "+y", 150, 110),
            P.ivy((-1200, -448, 214), "-y", 170, 120), _timber_storey(ns, "ward", 208),
            _bunting(-1050, -1088, -448, 214), _bunting(-1390, -1088, -448, 214),
            _paving(-1664, -1088, -1504, -448, "ak_herring"), _paving(-1504, -624, -928, -496, "ak_herring")]
    return front + market + yard


def _gatehouse(ns: NegativeSpace) -> list[P.Prefab]:
    """The passage under the gatehouse: groined ribs, open oak leaves, the raised portcullis."""
    room = ns.get("gatehouse")
    return [P.vault_ribs(room.mins, room.maxs, "x", 96, rise=88, rib=20, texture="stone_block1"),
            _block(-1728, -1268, 0, -1720, -1156, 170, "ak_door"),
            _block(-1452, -1504, 0, -1440, -1392, 160, "ak_door"),
            P.weapon_rack((-1728, -1400, 0), "+x"), P.bench((-1584, -1518, 0), "+y", 160),
            P.hanging((-1584, -1536, 104), "+y", "ak_tapestry", 104),
            _lantern(-1584, -1280, 240, 56), _lantern(-1584, -1440, 240, 56),
            P.wall_torch((-1440, -1450, 150), "-x", IN, FIRE, sound=False), P.cobweb((-1728, -1536, 232), "+x", 48)]


def _trebuchet(x: float, y: float) -> P.Prefab:
    """A trebuchet along x: a 40 sledge, two trestles, the long beam and its stone counterweight."""
    out = P.Prefab(detail=[box((x - 100, y - 48, 0), (x + 100, y - 36, 24), OAK),
                           box((x - 100, y + 36, 0), (x + 100, y + 48, 24), OAK),
                           box((x - 76, y - 40, 0), (x + 76, y + 40, 40), {"top": "ak_planks", "all": "ak_timber"}),
                           box((x + 6, y - 34, 40), (x + 70, y + 34, 104),
                               {"top": "ak_planks", "all": "stone_block1"})])
    for side in (-44, 36):
        f = P.Frame((x + 10, y + side, 0), "+x")
        out.detail += [f.prism_t([(-70, 24), (-54, 24), (6, 184), (-6, 184)], 0, 8, OAK),
                       f.prism_t([(54, 24), (70, 24), (6, 184), (-6, 184)], 0, 8, OAK)]
    out.detail.append(box((x + 2, y - 48, 172), (x + 18, y + 48, 186), "metal_plate1"))
    f = P.Frame((x + 10, y, 0), "+x")
    out.ghost += [f.prism_t([(-190, 268), (-186, 278), (62, 158), (58, 144)], -7, 7, OAK),
                  f.box(38, 82, -20, 20, 106, 150, "ak_timber")]
    return out


def _tilt_yard(ns: NegativeSpace) -> list[P.Prefab]:
    """The lists: the tilt barrier, tents, a trebuchet and the royal stand."""
    barrier = [_block(-1060, -1312, 0, -620, -1296, 40, {"top": OAK, "all": "fm_redboard"})]
    barrier += [_block(px - 6, -1316, 0, px + 6, -1292, 40, OAK) for px in range(-1060, -619, 88)]
    stand = [P.crouch_ledge((-800, -1216, 0), "+y", 256, 64, "ak_planks"),
             _block(-936, -1220, 176, -664, -1152, 184, {"bottom": "ak_planks", "all": "vt_carpet"}),
             _block(-936, -1226, 168, -664, -1220, 188, TRIM),
             P.hanging((-800, -1152, 72), "-y", "ak_tapestry", 100)]
    stand += [_block(px - 4, -1216, 56, px + 4, -1208, 176, OAK) for px in (-924, -676)]
    stand += [P.shield((px, -1152, 100), "-y", size=48) for px in (-880, -720)]
    field = [_pavilion(-1204, -1560, 84, "vt_carpet"), _pavilion(-548, -1230, 52, "fm_blueboard"),
             _trebuchet(-820, -1500), P.boulder((-660, -1590, 0), 26, 40, "rock1", 1),
             P.boulder((-700, -1620, 0), 20, 40, "rock1", 2), P.weapon_rack((-440, -1664, 0), "+y"),
             _hang(ns, "tilt", ("kit_ban_war", "{ak_shield", "ak_tapestry", "{ak_shield"), 116, 112, 160, "-y"),
             P.plaque((-256, -1400, 72), "-x", "A"), P.banner((-256, -1300, 128), "-x", "wardens"),
             _bunting(-640, -1664, -1152, 236), P.lamp_post((-290, -1360, 0), recipe=OUT),
             P.ivy((-256, -1210, 270), "-x", 110, 130), P.ivy((-1000, -1664, 280), "+y", 130, 120),
             P.ivy((-560, -1152, 250), "-y", 128, 110)]
    return [_paving(-1180, -1430, -430, -1210, "dirt1", 48), _paving(-1320, -1400, -1100, -1250, "dirt1", 48),
            _paving(-520, -1540, -300, -1330, "dirt1", 48)] + barrier + stand + field


# ---------------------------------------------------------------------------
# Nexus A: the chapel court
# ---------------------------------------------------------------------------

def _rose_window(x: float, y: float, z: float, r: float) -> P.Prefab:
    """A round stained window facing -x: glass, two stone rings and eight mullions, a glow in front."""
    f = P.Frame((x, y, z), "-x")
    out = P.Prefab(detail=[f.prism_s(_ring(0, 0, r, 16), 0, 3, "mw_glass")])
    for r0, r1 in ((r * 0.96, r * 1.14), (r * 0.42, r * 0.5)):
        inner, outer = _ring(0, 0, r0, 16), _ring(0, 0, r1, 16)
        for i in range(16):
            arc = [inner[i - 1], outer[i - 1], outer[i], inner[i]]
            out.detail.append(f.prism_s(arc, 0, 8, "stone_block1"))
    for i in range(8):
        a = math.radians(22.5 + 45 * i)
        c, s = math.cos(a), math.sin(a)
        ends = ((r * 0.45, 2.5), (r * 0.45, -2.5), (r, -2.5), (r, 2.5))
        mullion = [(k * c - w * s, k * s + w * c) for k, w in ends]
        out.detail.append(f.prism_s(mullion, 0, 6, "stone_block1"))
    out.entities.append(point_entity("env_glow", (x - 24, y, z), model="sprites/glow_soft",
                                     rendercolor=(255, 190, 120), scale=1.2, renderamt=90))
    return out


def _chapel_front() -> list[P.Prefab]:
    """The chapel's west front over the court: portal, rose window, buttresses, gable and bell tower."""
    x, y = 704, -1376
    f = P.Frame((x, y, 0), "-x")
    gable = [(-232, ROOF_Z), (232, ROOF_Z), (232, ROOF_Z + 16), (0, 500), (-232, ROOF_Z + 16)]
    out = [P.Prefab(detail=[f.prism_s(gable, -32, 0, "ak_bigstone"), f.box(-24, 0, -8, 8, 500, 540, "stone_block1"),
                            f.box(-18, -8, -22, 22, 516, 526, "stone_block1")])]
    for sign in (-1, 1):
        edge = [(sign * 244, ROOF_Z + 6), (sign * 244, ROOF_Z + 24), (0, 512), (0, 496)]
        out.append(P.Prefab(detail=[f.prism_s(edge, -40, 10, "stone_block1")]))
        out.append(P.buttress((x, y + sign * 216, 0), "-x", 40, 340, 40, "ak_sandstone"))
        out.append(P.hanging((x, y + sign * 152, 112), "-x", "ak_window", 128, "stone_block1"))
        out.append(P.urn((x - 26, y + sign * 128, 0), "ak_sandstone", "ak_grass"))
    out += [_rose_window(x, y, 300, 62), P.plaque((x, y - 186, 48), "-x", "A"),
            _block(x - 14, y - 116, 204, x, y + 116, 218, "stone_block1")]
    tower = [_tower(748, -1790, 908, -1630, 640, 170)]
    for facing, px, py in (("-x", 748, -1710), ("+y", 828, -1630)):
        tower += [P.hanging((px, py, 520), facing, "ak_window", 88, "stone_block1"),
                  P.hanging((px, py, 340), facing, "ak_window", 88, "stone_block1")]
    return out + tower


def _founder(x: float, y: float) -> P.Prefab:
    """The founder's monument: a 96 plinth (standing cover) under a knight."""
    out = _block(x - 48, y - 48, 0, x + 48, y + 48, 12, "stone_block1")
    out += _block(x - 42, y - 42, 12, x + 42, y + 42, 88, "ak_sandstone")
    out += _block(x - 48, y - 48, 88, x + 48, y + 48, 96, "stone_block1")
    return out + P.statue((x, y, 96), "-x", "knight", "ak_column", "metal_plate1", scale=1.35)


def _reliquary(x: float, y: float, top: float) -> P.Prefab:
    """The founder's tomb house: a stone block with carved saints, its flat roof level with the balcony
    (the far side of the 220 jump)."""
    out = _block(x - 56, y - 56, 0, x + 56, y + 56, 12, "stone_block1")
    out += _block(x - 46, y - 46, 12, x + 46, y + 46, top - 16, "ak_bigstone")
    out += _block(x - 56, y - 56, top - 16, x + 56, y + 56, top, {"top": "ak_flagstone", "all": "ak_sandstone"})
    for cx in (x - 46, x + 46):
        for cy in (y - 46, y + 46):
            out += _block(cx - 8, cy - 8, 12, cx + 8, cy + 8, top - 16, "ak_column")
    for facing, dx, dy in (("+x", 46, 0), ("-x", -46, 0), ("+y", 0, 46), ("-y", 0, -46)):
        out += P.hanging((x + dx, y + dy, 20), facing, "mw_relief", 120, "stone_block1")
    return out


def _chapel_court(ns: NegativeSpace) -> list[P.Prefab]:
    """Nexus A: warm, open, the chapel front in the evening sun."""
    cx, cy = 352, -1312
    cover = [_founder(256, -1440), _reliquary(528, -1204, WALK_Z),
             P.skill_gap((528, -928, WALK_Z), "-y", 220, 112, body="ak_sandstone"), _sarcophagus(464, -1456, "x"),
             _sarcophagus(168, -1196, "y"), P.floor_inlay((cx, cy, 0), "ak_medal", 256, "-x", disc=True),
             P.floor_marker((cx, cy, 1), "A", 112)]
    trees = [_cypress(-116, -976, 0, 300), _cypress(-116, -1390, 0, 280), _cypress(660, -1622, 0, 300)]
    walls = [_hang(ns, "court", ("ak_window", "mw_relief"), 104, 112, 176, "-y"),
             _hang(ns, "court", ("ak_tapestry", "{ak_shield"), 104, 112, 176, "-x"),
             P.ivy((560, -1664, 220), "+y", 150, 130), P.ivy((-60, -1664, 222), "+y", 150, 140),
             P.ivy((660, -928, 222), "-y", 80, 150), P.ivy((-40, -928, 222), "-y", 170, 130),
             P.ivy((-160, -1250, 220), "+x", 128, 120),
             P.wall_torch((40, -928, 160), "-y", OUT, FIRE), P.wall_torch((248, -928, 160), "-y", OUT, FIRE),
             P.wall_torch((704, -1124, 160), "-x", OUT, FIRE), P.lamp_post((-110, -1620, 0), recipe=OUT)]
    return _chapel_front() + cover + trees + walls


def _chapel(ns: NegativeSpace) -> list[P.Prefab]:
    """The chapel: a starred vault, pews, the altar under three stained windows."""
    room = ns.get("chapel")
    ribs = P.vault_ribs(room.mins, room.maxs, "y", 120, rise=112, rib=16, texture="stone_block1")
    pews = [P.bench((px, py, 0), "+x", 112, True, "ak_planks", "ak_timber")
            for px in (850, 940) for py in (-1488, -1264)]
    altar = [_block(1120, -1448, 0, 1216, -1304, 16, "ak_flagstone"),
             _block(1156, -1416, 16, 1196, -1336, 56, {"top": "vt_carpet", "all": "mw_arcade"}),
             P.candles((1176, -1400, 56), IN), P.candles((1176, -1352, 56), IN),
             P.statue((1180, -1510, 0), "-x", "mage", "ak_column", "vt_brass"),
             P.statue((1180, -1242, 0), "-x", "mage", "ak_column", "vt_brass")]
    glass = [P.hanging((1216, y, 84 + dz), "-x", "mw_glass", 128, "stone_block1")
             for y, dz in ((-1448, 0), (-1376, 28), (-1304, 0))]
    glass += [P.hanging((x, -1568, 104), "+y", "mw_glass", 112, "stone_block1") for x in (820, 940, 1060)]
    glass += [P.hanging((x, -1184, 104), "-y", "ak_window", 112, "stone_block1") for x in (820, 940)]
    return [ribs, *pews, *altar, *glass, P.chandelier((976, -1376, 272), 104, 36, IN)]


# ---------------------------------------------------------------------------
# Mid: the bailey and the rampart
# ---------------------------------------------------------------------------

def _well_house(x: float, y: float) -> list[P.Prefab]:
    """The well-house: a panelled stone drum (standing cover) under a tiled cone on eight columns."""
    out = [P.Prefab(detail=[prism((x, y), 68, 8, 0, 12, "stone_block1"),
                            prism((x, y), 62, 8, 12, 88, {"top": "stone_block1", "all": "ak_column"}),
                            prism((x, y), 68, 8, 88, 96, "stone_block1"),
                            prism((x, y), 30, 8, 96, 116, "ak_sandstone"),
                            prism((x, y), 66, 8, 152, 162, OAK)]),
           _cone(x, y, 84, 4, 162, 240, "ak_rooftile"), _cone(x, y, 6, 2, 240, 262, "vt_brass", 6)]
    out += [P.Prefab(detail=[prism((cx, cy), 5, 6, 96, 152, "ak_column")]) for cx, cy in _ring(x, y, 54, 8, 22.5)]
    out.append(P.Prefab(ghost=[box((x - 1, y - 1, 116), (x + 1, y + 1, 152), "metal_plate1"),
                               prism((x, y), 9, 8, 118, 134, "fm_barrel")]))
    return out


def _bailey(ns: NegativeSpace) -> list[P.Prefab]:
    """The inner bailey: the well-house and a wagon in the west half, the oak and a wine
    cask in the east."""
    west = [*_well_house(-216, 168), _wagon(-184, -304, "+y"), P.barrels((-420, 60, 0), 2, sides="fm_barrel"),
            P.lamp_post((-60, 0, 0), recipe=OUT)]
    ring = prism((236, -40), 60, 8, 0, 40, {"top": "ak_grass", "all": "ak_sandstone"})
    east = [_oak(236, -40, 330, 112), P.Prefab(detail=[ring]), _tun(220, 236, 0, "+y"),
            P.crate((208, 316, 0), 48, 20, "crate1"), P.barrel((262, 306, 0), sides="fm_barrel"),
            P.crate_stack((128, -300, 0), "tall", "crate1"), P.weapon_rack((448, -120, 0), "-x")]
    walls = [_hang(ns, "bailey", ("kit_ban_war", "ak_window", "{ak_shield"), 128, 112, 150, "+x"),
             _hang(ns, "bailey", ("ak_window", "{ak_shield"), 116, 112, 176, "-x+y"),
             P.ivy((448, 120, 276), "-x", 160, 150), P.ivy((448, -230, 284), "-x", 90, 110),
             P.ivy((330, 512, 280), "-y", 200, 140), P.ivy((-360, 512, 280), "-y", 130, 170),
             P.ivy((-448, -40, 284), "+x", 150, 130), P.ivy((-180, -512, 170), "+y", 130, 100),
             P.ivy((330, -512, 172), "+y", 170, 100)]
    walls += [P.wall_torch((-448, y, 160), "+x", OUT, FIRE) for y in (-256, 256)]
    walls += [P.wall_torch((448, y, 160), "-x", OUT, FIRE) for y in (-272, 272)]
    for x in (-368, 144):       # the mouths of the postern and the cloister
        walls += [P.arch((x, -528, 0), "x", 160, 64, 144, 32, wall="ak_sandstone", trim="stone_block1"),
                  P.door_frame((x, -528, 0), "x", 160, 144, 32, "stone_block1", trim=10, protrude=4)]
    return west + east + walls


def _rampart() -> list[P.Prefab]:
    """The rampart walk over the south side of the bailey, round the foot of the watch tower."""
    z = WALK_Z
    walls = [P.parapet((x0, -524, z), (x1, -524, z), texture="ak_sandstone")
             for x0, x1 in ((-448, -208), (-112, -64), (64, 448))]
    lip = [_block(-208, -540, z, -112, -512, z + 2, P.SKILL_TRIM)]      # the gap for the drop into the bailey
    fittings = [P.crate((-250, -640, z), 48, 40, "crate1"), P.crate_stack((250, -640, z), "low", "crate1"),
                _brazier(-600, -688, z, OUT, FIRE), _brazier(570, -690, z, OUT, FIRE),
                P.barrel((410, -650, z), sides="fm_barrel"), P.barrel((-420, -650, z), sides="fm_barrel"),
                _block(-66, -640, z, -64, -576, z + 100, "ak_door"),
                _block(64, -640, z, 66, -576, z + 100, "ak_door"),
                P.wall_torch((0, -672, z + 84), "-y", OUT, FIRE)]
    fittings += [P.shield((x, -672, z + 48), "+y", size=48) for x in (-330, 330)]
    fittings += [P.wall_torch((x, -672, 250), "-y", OUT, FIRE) for x in (-780, 760)]
    fittings += [P.shield((x, -832, z + 48), "+y", size=48) for x in (-440, -160, 0, 160, 400)]
    fittings += [P.hanging((x, -832, 160), "+y", "ak_tapestry", 104) for x in (-840, 810)]
    fittings += [P.ivy((-80, -832, 284), "+y", 90, 90), P.ivy((-760, -832, 284), "+y", 150, 130),
                 P.ivy((740, -832, 284), "+y", 150, 130), P.ivy((-560, -832, 280), "+y", 90, 90)]
    return walls + lip + fittings


# ---------------------------------------------------------------------------
# The Wardens' half
# ---------------------------------------------------------------------------

def _fountain(x: float, y: float) -> list[P.Prefab]:
    """A round basin 40 tall with running water round a mage."""
    rim = []
    outer, inner = _ring(x, y, 76, 12), _ring(x, y, 62, 12)
    for i in range(12):
        j = (i + 1) % 12
        poly = [outer[i], outer[j], inner[j], inner[i]]
        rim.append(P.solid_between([(*xy, 0) for xy in poly], [(*xy, 40) for xy in poly], "ak_sandstone"))
    water = P.Prefab(world=[prism((x, y), 58, 12, 0, 30, "*water1")])
    statue = P.statue((x, y, 0), "-y", "mage", "ak_column", "vt_brass", scale=1.1)
    return [P.Prefab(detail=rim), water, statue]


def _rose_bed(x0: float, y0: float, x1: float, y1: float) -> P.Prefab:
    """A flower bed a player steps over: a stone kerb, earth, and rose bushes that hide nobody."""
    out = _block(x0, y0, 0, x1, y1, 12, {"top": "dirt1", "all": "stone_block1"})
    long_x = x1 - x0 > y1 - y0
    count = round(((x1 - x0) if long_x else (y1 - y0)) / 34)
    for i in range(count):
        k = (i + 0.5) / count
        x = x0 + (x1 - x0) * (k if long_x else 0.5)
        y = y0 + (y1 - y0) * (0.5 if long_x else k)
        out.ghost += [prism((x, y), 13, 6, 12, 30, "mw_moss"),
                      prism((x + 4, y - 3), 5, 5, 30, 36, "vt_carpet" if i % 3 else "vt_brass")]
    return out


def _garden(ns: NegativeSpace) -> list[P.Prefab]:
    """The keep's garden: a fountain, clipped hedges, fruit trees and herringbone paths."""
    hedge = {"top": "ak_grass", "all": "mw_moss"}
    beds = [_block(1250, -960, 0, 1274, -760, 40, hedge), _block(1274, -960, 0, 1400, -936, 40, hedge),
            _block(1500, -960, 0, 1620, -936, 40, hedge), _block(1596, -936, 0, 1620, -700, 40, hedge)]
    trees = [_oak(1560, -580, 270, 84), P.tree((1180, -1030, 0), 10, 250, 64, leaves="grass1"),
             _cypress(1630, -1050, 0, 300), _cypress(930, -880, 0, 280), _cypress(930, -464, 0, 280)]
    props = [*_fountain(1440, -820), P.bench((1330, -1070, 0), "+y", 128), P.bench((1640, -820, 0), "-x", 112),
             P.lamp_post((1230, -480, 0), recipe=OUT), P.lamp_post((1000, -900, 0), recipe=OUT),
             P.urn((1264, -470, 0), "ak_sandstone", "ak_grass"),
             P.urn((1474, -470, 0), "ak_sandstone", "ak_grass")]
    walls = [_hang(ns, "garden", ("ak_window", "mw_relief", "kit_ban_war"), 112, 112, 170, "+x-y"),
             P.ivy((1664, -900, 280), "-x", 200, 160), P.ivy((1664, -560, 284), "-x", 150, 120),
             P.ivy((1300, -1088, 284), "+y", 150, 150), P.ivy((1560, -1088, 270), "+y", 160, 130),
             P.ivy((1560, -448, 280), "-y", 170, 150), P.ivy((896, -560, 284), "+x", 180, 80)]
    paths = [_paving(896, -624, 1432, -496, "ak_herring"), _paving(1304, -496, 1432, -448, "ak_herring"),
             _paving(1040, -1088, 1168, -624, "ak_herring"), _paving(896, -1072, 1040, -944, "ak_herring"),
             P.Prefab(detail=[prism((1440, -820), 132, 16, 0, 1, "ak_flagstone")])]
    roses = [_rose_bed(1190, -940, 1236, -700), _rose_bed(920, -830, 1020, -790),
             _rose_bed(1500, -1080, 1600, -1040)]
    return beds + trees + props + walls + paths + roses


def _keep(ns: NegativeSpace) -> list[P.Prefab]:
    """The solar in the keep (Warden spawn): panelling, rugs, the great fireplace, books."""
    x0, x1 = 1264, 1680
    fire = [_block(x1 - 40, -88, 0, x1, -56, 96, "ak_sandstone"),
            _block(x1 - 40, 56, 0, x1, 88, 96, "ak_sandstone"),
            _block(x1 - 48, -96, 96, x1, 96, 116, "stone_block1"),
            _block(x1 - 32, -80, 116, x1, 80, 256, "ak_bigstone"),
            _block(x1 - 30, -56, 0, x1, 56, 16, {"top": "ef_ember", "all": "stone_block1"}),
            P.shield((x1 - 32, 0, 150), "-x", size=72), P.candles((x1 - 40, -70, 116), IN),
            P.candles((x1 - 40, 70, 116), IN)]
    glow = P.Prefab(entities=[point_entity("light", (x1 - 70, 0, 64), light=170, wait=0.7,
                                           _color=L.EMBER, style=L.STYLE_TORCH),
                              point_entity("env_glow", (x1 - 30, 0, 40), model="sprites/glow_soft",
                                           rendercolor=L.EMBER, scale=0.9, renderamt=170)])
    rugs = [P.floor_inlay((1400, 0, 0), "ak_rug", 128, "+y"), P.floor_inlay((1580, 0, 0), "vt_rug", 96, "+y")]
    room = [P.column((1390, -210), 20, 0, 256, "ak_column", "stone_block1"),
            P.column((1390, 210), 20, 0, 256, "ak_column", "stone_block1"),
            P.bookshelf((x1, 180, 0), "-x", 128, 128), P.bookshelf((x1, -180, 0), "-x", 128, 128),
            P.weapon_rack((x0, -230, 0), "+x"), P.weapon_rack((x0, 230, 0), "+x"),
            _armour(1300, 316, "-y"),
            P.table((1590, 250, 0), "+y", 96, 48), P.chandelier((1440, 0, 256), 88, 40, IN),
            P.hanging((x0, 0, 72), "+x", "ak_tapestry", 128), P.banner((x0, -110, 80), "+x", "wardens"),
            P.banner((x0, 110, 80), "+x", "wardens"), P.hanging((1380, 352, 104), "-y", "ak_window", 88)]
    return fire + [glow] + rugs + room + [D.dress(ns, "keep", D.Style("ak_trim", 12))]


def _armoury(ns: NegativeSpace) -> list[P.Prefab]:
    """The armoury between the keep and the great hall."""
    pillars = [P.column_square((x, y), 40, 0, 224, "ak_sandstone", "stone_block1")
               for x in (1150, 1410) for y in (690, 900)]
    racks = [P.weapon_rack((x, 1088, 0), "-y") for x in (1080, 1280, 1480)]
    racks += [P.weapon_rack((1664, y, 0), "-x") for y in (640, 860)]
    row = [_armour(x, 478, "+y") for x in (960, 1040, 1120, 1200)]
    props = [P.table((1280, 795, 0), "+x", 144, 56), P.anvil((1580, 1010, 0), "-x"),
             P.barrels((930, 830, 0), 2, sides="fm_barrel"), P.crate_stack((1610, 500, 0), "low", "crate1"),
             P.hanging((896, 820, 96), "+x", "ak_tapestry", 104), P.hanging((1360, 448, 100), "+y", "ef_flag", 104)]
    lamps = [_lantern(x, 795, 224, 40) for x in (1020, 1280, 1540)]
    return (pillars + racks + row + props + lamps
            + [_hang(ns, "armoury", ("{ak_shield",), 100, 96, 128, "-y"),
               D.dress(ns, "armoury", D.Style("ak_timber", 12, beams="ak_timber", beam_every=160))])


# ---------------------------------------------------------------------------
# The B side: kitchens, undercroft, great hall
# ---------------------------------------------------------------------------

def _kitchens(ns: NegativeSpace) -> list[P.Prefab]:
    """The kitchen with its great hearth, and the larder: a wall of shelves across its axis."""
    hearth = [P.forge((-1496, 740, 0), "+x", IN, "ef_brick", hood=240),
              _block(-1536, 660, 0, -1480, 684, 128, "ak_sandstone"),
              _block(-1536, 796, 0, -1480, 820, 128, "ak_sandstone"),
              P.chain((-1440, 740, 240), 84, "cauldron")]
    room = [P.table((-1170, 900, 0), "+x", 160, 56), P.table((-1130, 600, 0), "+y", 128, 56),
            P.bookshelf((-1080, 1024, 0), "-y", 160, 112, books="fm_barrel"),
            P.barrels((-1280, 482, 0), 4, sides="fm_barrel"), P.crate_stack((-980, 990, 0), "low", "crate1"),
            P.chain((-1170, 900, 240), 60, "hook"), P.chain((-1110, 900, 240), 70, "hook"),
            _lantern(-1230, 740, 240, 60), P.wall_torch((-1000, 1024, 160), "-y", IN, FIRE, sound=False),
            P.door_frame((-1408, 1032, 0), "x", 192, 160, 16, "stone_block1", trim=14, protrude=5)]
    larder = [P.bookshelf((-672, 576, 0), "+y", 128, 128, 20, "fm_crate"),
              P.bookshelf((-672, 576, 0), "-y", 128, 128, 20, "fm_barrel"),
              P.bookshelf((-544, 700, 0), "-x", 128, 112, 20, "fm_crate"),
              P.crate_stack((-580, 860, 0), "low", "crate1"), P.barrels((-800, 340, 0), 3, sides="fm_barrel"),
              P.chain((-700, 480, 208), 60, "hook"), P.cobweb((-544, 896, 196), "-x", 48),
              _lantern(-690, 420, 208, 44), _lantern(-690, 740, 208, 44), _timber_frame(ns, "larder", 64, 208)]
    beams = [D.dress(ns, name, D.Style(beams="ak_timber", beam_every=every))
             for name, every in (("kitchen", 150), ("larder", 140))]
    return hearth + room + larder + beams


def _tun(x: float, y: float, z: float, along: str) -> P.Prefab:
    """A great wine cask on its side, 96 tall (standing cover), its head toward ``along``."""
    f = P.Frame((x, y, z), along)
    out = []
    for s0, s1, r in ((-44, -20, 42), (-20, 20, 46), (20, 44, 42)):
        out.append(f.prism_s(_ring(0, 50, r, 8, 22.5), s0, s1, "fm_barrel"))
    out += [f.box(s - 6, s + 6, -40, 40, 0, 12, OAK) for s in (-32, 32)]
    out.append(f.box(44, 52, -4, 4, 22, 30, "vt_brass"))
    return P.Prefab(detail=out)


def _crypt(ns: NegativeSpace) -> list[P.Prefab]:
    """The wine cellar and the vaulted undercroft of the great hall."""
    z = CRYPT_Z
    casks = [_tun(-1480, y, z, "+x") for y in (1290, 1390, 1490, 1590)] + [_tun(-1250, 1580, z, "-y")]
    piers = [P.column((x, y), 22, z, 64, "fm_column", "fm_trim") for x in (-960, -704, -480) for y in (1376, 1504)]
    under, cellar = ns.get("undercroft"), ns.get("cellar")
    vault = [P.vault_ribs(under.mins, under.maxs, "y", 128, rise=88, rib=20, texture="fm_trim"),
             P.vault_ribs(cellar.mins, cellar.maxs, "x", 112, rise=72, rib=18, texture="fm_trim")]
    tombs = [P.hanging((x, 1632, z + 96), "-y", "mw_relief", 80, "stone_block1") for x in (-1040, -832, -592)]
    lights = [P.arcane_lantern((x, 1248, z + 160), "+y", IN, L.COOL, "vt_crystal") for x in (-1000, -560)]
    lights += [P.candles((-1100, 1610, z), IN), _lantern(-832, 1440, 64, 40),
               _lantern(-1330, 1420, 48, 36)]
    webs = [P.cobweb((-352, 1632, 56), "-x", 64), P.cobweb((-1152, 1240, 40), "-x", 48)]
    return casks + piers + vault + tombs + lights + webs


def _throne(x: float, y: float) -> list[P.Prefab]:
    """The dais against the north wall: two steps, the high seat under its canopy."""
    steps = [box((x - 150, y - 128, 0), (x + 150, y, 16), {"top": "vt_carpet", "all": "stone_block1"}),
             box((x - 110, y - 88, 16), (x + 110, y, 32), {"top": "vt_carpet", "all": "stone_block1"})]
    seat = [_block(x - 26, y - 56, 32, x + 26, y - 12, 56, "ak_timber"),
            _block(x - 30, y - 16, 32, x + 30, y - 4, 136, "ak_panel"),
            _block(x - 34, y - 58, 56, x - 24, y - 12, 74, "vt_brass"),
            _block(x + 24, y - 58, 56, x + 34, y - 12, 74, "vt_brass"),
            _block(x - 34, y - 18, 136, x + 34, y - 2, 146, "vt_brass"),
            _block(x - 84, y - 76, 212, x + 84, y, 222, "vt_brass"),
            _block(x - 80, y - 72, 200, x + 80, y - 66, 212, "vt_carpet")]
    cloth = [P.hanging((x, y, 72), "-y", "vt_tapestry", 140), P.hanging((x - 112, y, 104), "-y", "ak_tapestry", 128),
             P.hanging((x + 112, y, 104), "-y", "ak_tapestry", 128)]
    fires = [_brazier(x + dx, y - 24, 16, IN, L.COOL, "vt_crystal") for dx in (-132, 132)]
    return [P.Prefab(world=steps), *seat, *cloth, *fires]


def _ceiling_banner(x: float, y: float, ceiling: float, cloth: str) -> P.Prefab:
    """A banner hung across the hall from the ceiling, its picture on both sides."""
    out = _block(x - 2, y - 44, ceiling - 16, x + 2, y + 44, ceiling - 10, "vt_brass")
    return out + P.hanging((x, y, ceiling - 140), "+x", cloth, 124) + P.hanging((x, y, ceiling - 140), "-x", cloth, 124)


def _great_hall(ns: NegativeSpace) -> list[P.Prefab]:
    """Nexus B: the great hall, cool and close: pillars, long tables, the throne, a cold hearth."""
    pillars = [P.column((x, y), 26, 0, 272, "ak_column", "stone_block1") for x in (256, 640) for y in (1088, 1408)]
    tables = [P.table((330, 1300, 0), "+y", 176, 56), P.bench((280, 1300, 0), "+x", 144),
              P.table((600, 1200, 0), "+y", 144, 56), P.bench((660, 1300, 0), "-x", 144),
              P.table((70, 1250, 0), "+y", 176, 56), P.bench((20, 1250, 0), "-x", 144),
              P.bench((120, 1250, 0), "+x", 144)]
    hearth = [_block(720, 1240, 0, 768, 1272, 104, "ak_sandstone"),
              _block(720, 1400, 0, 768, 1432, 104, "ak_sandstone"),
              _block(712, 1228, 104, 768, 1444, 124, "stone_block1"),
              _block(728, 1250, 124, 768, 1422, 272, "ak_bigstone"), P.crystals((746, 1336, 0), "vt_crystal", 0.8)]
    floor = [P.floor_inlay((464, 1248, 0), "vt_medal", 256, "-x", disc=True), P.floor_marker((464, 1248, 1), "B", 112),
             _paving(400, 1376, 496, 1536, "vt_carpet"), _paving(400, 864, 496, 1120, "vt_carpet")]
    walls = [P.weapon_rack((-96, 1200, 0), "+x"), P.weapon_rack((-96, 1360, 0), "+x"),
             P.weapon_rack((300, 832, 0), "+y"), P.plaque((-96, 1420, 112), "+x", "B"),
             P.statue((-60, 880, 0), "+x", "king", "ak_column", "vt_brass"), _armour(726, 1622, "-y"),
             _hang(ns, "hall", ("vt_window", "vt_tapestry"), 112, 112, 200, "-y"),
             _hang(ns, "hall", ("vt_window", "{ak_shield"), 112, 112, 160, "+x"),
             D.dress(ns, "hall", D.Style("stone_block1", 14, "ak_column", "stone_block1", 220))]
    lamps = [P.arcane_lantern((768, 1140, 168), "-x", IN, L.COOL, "vt_crystal"),
             P.arcane_lantern((160, 832, 168), "+y", IN, L.COOL, "vt_crystal"),
             P.chandelier((160, 1248, 272), 96, 44, IN, MOON), P.chandelier((464, 1420, 272), 96, 44, IN, MOON)]
    banners = [_ceiling_banner(256, 1248, 272, "kit_ban_war"), _ceiling_banner(640, 1248, 272, "kit_ban_war"),
               _ceiling_banner(60, 1100, 272, "vt_tapestry"), _ceiling_banner(60, 1420, 272, "ak_tapestry")]
    return pillars + tables + hearth + floor + walls + lamps + banners + _throne(448, 1664)


def _partition(x: float, y: float, facing: str, cloth: str) -> list[P.Prefab]:
    """A panelled screen across a guardroom's axis: weapons on one side, a hanging on the other."""
    f = P.Frame((x, y, 0), facing)
    return [P.Prefab(detail=[f.box(-10, 10, -68, 68, 0, 136, "ak_panel")]), P.weapon_rack(f.pt(10, 0), facing),
            P.hanging(f.pt(-10, 0, 28), P.OPPOSITE[facing], cloth, 100)]


def _small_rooms(ns: NegativeSpace) -> list[P.Prefab]:
    """The guardrooms and passages round the bailey."""
    guard = [*_partition(-688, -480, "+x", "ak_tapestry"), *_partition(688, -480, "-x", "kit_ban_war"),
             P.bench((-568, -600, 0), "-x", 64), P.table((-780, -320, 0), "+y", 72, 44),
             P.barrels((580, -610, 0), 2, sides="fm_barrel"),
             _lantern(-620, -520, 208, 44), _lantern(620, -520, 208, 44),
             P.hanging((-690, -272, 96), "-y", "ak_tapestry", 96), P.hanging((690, -272, 96), "-y", "kit_ban_war", 96),
             P.wall_torch((-760, -640, 150), "+y", IN, FIRE), P.wall_torch((760, -272, 150), "-y", IN, FIRE)]
    store = [P.bookshelf((688, 768, 0), "-y", 160, 112, 24, "fm_barrel"), P.crate_stack((580, 720, 0), "low", "crate1"),
             P.barrels((790, 340, 0), 3, sides="fm_barrel"), P.crate_stack((690, 520, 0), "tall", "crate1"),
             _lantern(690, 420, 208, 44), _lantern(690, 660, 208, 44)]
    buttery = [P.barrels((-200, 770, 0), 3, sides="fm_barrel"),
               P.bookshelf((40, 544, 0), "+y", 72, 112, 20, "fm_crate"), P.weapon_rack((80, 690, 0), "-x", width=96),
               P.hanging((-240, 660, 88), "+x", "ak_tapestry", 80), _lantern(-80, 672, 176, 30)]
    passages = []
    for name, x, facing, y in (("postern", -448, 1, -832), ("cloister", 224, -1, -720)):
        room = ns.get(name)
        shelf = sorted((x, x + 18 * facing))
        passages += [P.vault_ribs(room.mins, room.maxs, "x", 104, 14, 40, 14, "stone_block1"),
                     _block(shelf[0], y - 16, 48, shelf[1], y + 16, 56, "stone_block1"),
                     P.candles((x + 8 * facing, y, 56), IN)]
    trims = []
    for name, top in (("guardroom", 208), ("lodge", 208), ("store", 208), ("buttery", 176)):
        trims += [D.dress(ns, name, D.Style(beams="ak_timber", beam_every=112)), _timber_frame(ns, name, 64, top)]
    return guard + store + buttery + passages + trims


# ---------------------------------------------------------------------------
# The skyline
# ---------------------------------------------------------------------------

def _donjon() -> list[P.Prefab]:
    """The great tower east of the bailey: corner turrets, a steep roof, the Wardens' colours."""
    out = [_tower(500, -210, 820, 170, 640), _pyramid(530, -180, 790, 140, 640, 800, "mw_slate")]
    for x, y in ((500, -210), (500, 170), (820, -210), (820, 170)):
        out.append(_round_tower(x, y, 40, ROOF_Z, 690, 110, "mw_slate"))
    for y in (-110, 70):
        out += [P.hanging((500, y, z), "-x", "ak_window", 96, "stone_block1") for z in (400, 520)]
    out.append(P.decal((500, -20, 360), "-x", "kit_ban_war", 128, 256, 6, "ak_timber", 2.0))
    return out + [_flag(660, -20, 796, "kit_ban_war")]


def _skyline() -> list[P.Prefab]:
    """What stands on the roofs, over the yards' battlements."""
    houses = [_timber_house(-1270, -310, -1010, -60, 368, 500, "-x"),
              _timber_house(-1250, -30, -1010, 300, 344, 470, "-x"), _timber_house(-300, 560, 60, 790, 360, 470, "-y"),
              _timber_house(-60, -1820, 420, -1700, 336, 450, "+y", "mw_slate"),
              _timber_house(-900, -1830, -560, -1710, 330, 440, "+y")]
    towers = [_tower(-86, -688, 86, -500, 520), _flag(0, -594, 520, "kit_ban_war"),
              _tower(-790, -560, -630, -400, 500, 130), _tower(1040, -420, 1200, -300, 470, 110, roof="mw_slate"),
              _round_tower(-520, 590, 64, ROOF_Z, 520, 140), _round_tower(-1290, -1730, 60, ROOF_Z, 470, 120),
              _round_tower(-300, -1740, 60, ROOF_Z, 450, 120),
              _round_tower(1730, -1120, 60, ROOF_Z, 480, 130, "mw_slate"),
              _round_tower(1740, -400, 60, ROOF_Z, 540, 130, "mw_slate")]
    roofs = [P.gable_roof((736, -1590, ROOF_Z), (1240, -1162, 470), "x", "ak_rooftile", "ak_bigstone"),
             P.gable_roof((-90, 830, ROOF_Z), (770, 1670, 480), "x", "mw_slate", "ak_bigstone"),
             P.gable_roof((1270, -340, ROOF_Z), (1680, 340, 440), "y", "mw_slate", "ak_plaster"),
             P.gable_roof((-1720, -1540, ROOF_Z), (-1440, -1130, 420), "y", "ak_rooftile", "ak_plaster")]
    trees = [_cypress(x, y, ROOF_Z - 110, height)
             for x, y, height in ((-480, -1745, 420), (560, -1760, 400), (640, -1740, 360), (-1160, -1760, 380),
                                  (1300, -1160, 380), (1500, -1150, 400))]
    return houses + towers + roofs + trees + _donjon()


def _lighting(m: MapFile, ns: NegativeSpace) -> None:
    """Sun and sky for the yards, fill lights for the rooms and doorways, the sites' warm and cool lights."""
    L.apply(m, OUT, (0, 0, SKY_Z - 64))
    L.map_params(m, OUT, (0, 0, 256), SKY)
    for name, *_ in ROOMS:
        room = ns.get(name)
        L.fill_lights(m, room.mins, room.maxs, IN, MOON if name in ("hall", "undercroft", "crypt_stair") else L.NEUTRAL)
    for _, (x0, y0, _), (x1, y1, z1), across in DOORS:
        depth = y1 - y0 if across == "x" else x1 - x0
        fill = L.Fixture(165 if depth > 96 else 140, 0.8)       # less daylight reaches into the deep ones
        L.light(m, ((x0 + x1) / 2, (y0 + y1) / 2, z1 - 56), fill, L.NEUTRAL)
    # The stained windows' colours on the chapel floor.
    for x, y, colour in ((820, -1500, (120, 230, 150)), (940, -1500, (255, 96, 90)), (1060, -1500, (110, 130, 255)),
                         (1130, -1376, (190, 120, 255))):
        L.light(m, (x, y, 150), L.Fixture(140, 1.0), colour)
    L.site_light(m, (352, -1312, 0), "A", OUT)
    L.site_light(m, (464, 1248, 0), "B", IN)
