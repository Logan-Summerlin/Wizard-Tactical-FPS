"""mirewood_abbey: a ruined monastery in a marsh under a bright overcast (half outdoors, sky_mire).

docs/design/maps-prealpha.md §3 (the brief), docs/PREALPHA_PLAN.md §4.2 (the bands),
docs/design/map-design-principles.md (P1-P49). Compact: no room is longer than 736, no yard longer than 1,312.

Plan (north up; a character is 42 x 100 units, `#` solid, `~` open water, `===` the broken jetty's two ends, `==` the
boarded arch, `w` the parlour window, `v` stairs down to the undercroft, `*` the hole in the garth, `^` the lych-gate;
walls thinner than a character are left out)::

  #####               ############################################################
  #####   REFECTORY   ############################################################
  ##### Warden spawn     warming #################################################
  #####                   house    library                    ####################
  #####    #############                       SCRIPTORIUM                ~~~~~~~~
  #####    #############         ###########     NEXUS B                  ~~~~~~~~
  #####        #########         ###########                  ##          ~~~~~~~~
  #####vestry                    ###########                  ##          ~~~~~~~~
  #####        #########         ###########                  ##   marsh  ~~~~~~~~
  #########    ##############    ######################    #####   north  ~~~~~~~~
  #              ############    ###################         ###          ~~~~~~~~
  #    choir     ###########       cloister          parlour  w           ~~~~~~~~
  #              ###########    o  o   o   o  o    #         ###          ~===~~~~
  #  ROOFLESS    ###########         garth         ##    ########         #~~~~~~~
  #    NAVE      ###########    o             o    ##  v ########boathouse#~~~~~~~
  #   NEXUS A          #####          (O)          ##    ########    ######~~~~~~~
  #                    #####    o             o    #############          ~===~~~~
  #              #slype#####                *      #############          ~~~~~~~~
  #              ##             o  o   o   o  o    #############          ~~~~~~~~
  #              ##                                ######                 ~~~~~~~~
  #              #####    #####################    ######      #          ~~~~~~~~
  #              ###       ####################    #####larder #   marsh  ~~~~~~~~
  #              ==        ########   ## sacristy              #   south  ~~~~~~~~
  ####       #######physic ######## v ##                       #          ~~~~~~~~
  ####       #######garden ########   ##   #####################          ~~~~~~~~
  ####       #######       #######                  ############          ~~~~~~~~
  ###              ##    #########                  ############          ~~~~~~~~
  ###              #                  CHAPTER (o)   ####              ^   ~~~~~~~~
  ###    narthex   #  infirmary          HOUSE      ####                  ~~~~~~~~
  ###                            #                           GRAVEYARD    ~~~~~~~~
  ######################################################  Covenant spawn  ~~~~~~~~
  ######################################################                  ~~~~~~~~
  ######################################################                  ~~~~~~~~

The undercroft (floor -192, water 24 deep) lies under the south half of the cloister and joins the two `v`.

Callouts: graveyard, lych-gate, cross, chapter house, sacristy, infirmary, narthex, tomb, nave (Nexus A), choir,
triforium, slype, physic garden, boards, cloister (north / east / south / west walk), garth, fountain, hole,
undercroft, ledge, parlour, window, scriptorium (Nexus B), lectern, larder, marsh south, boathouse, jetty, marsh
north, refectory, vestry, warming house, library.

Lanes. A main: chapter house, infirmary, narthex, then up the nave under its broken piers; the physic garden is its
branch (through the boards into the south nave, or by the slype). Mid: the sacristy leads into the cloister's
south-east corner, the Wardens come in at the north-west; the fountain in the garth hides one half from the other and
the ring's corners cut every long view. From mid the slype goes to A and the parlour to B. Low route: the stair in the
chapter house's north wall, the flooded undercroft (storm spells electrify its water), the stair up to the parlour. B
main: the sacristy's east door and the larder, or the lych-gate, to the marsh walk; then the boathouse to the
scriptorium's east door.

Sites. A (warm, open): the nave between two rows of piers; ways in: the south nave, the slype, the vestry door on the
choir. B (cool, tight): the scriptorium cut into three aisles by book presses; ways in: the parlour door, the marsh
door, the library. The Wardens rotate by the vestry passage, the warming house and the library, or over the cloister.

Skill routes (every ledge wears the hazard trim, P23):
  1. the broken jetty outside the boathouse, a 220 strafe jump (the signature): a miss wades back;
  2. the parlour window, a 56 crouch-jump between the marsh and the parlour;
  3. the triforium, crouch-jumps at 56, 112 and 168 onto a gallery over the south nave;
  4. a book press in the scriptorium, 56 and then 112;
  5. the undercroft's dry ledge, 56 over the water that carries lightning and sound;
  6. the hole in the garth, a drop into the undercroft (one way).

Set pieces: the nave's great window with its tracery and what is left of the glass, the cloister fountain with its
figure, the bell tower, the lych-gate, the chapter house's one pillar and its vault, the founder's tomb, the warming
house's hearth, the lectern dais, the boathouse with a punt under the rafters, the ruined arches out in the water.

Light. The overcast recipe with a veiled sun from the north-east (the sky's painted glow). A fill light per room
colours it: warm in the ranges, cool in the scriptorium and the parlour, green in the undercroft; braziers warm the
nave. Candles, lanterns and window pictures show where the light comes from. A and B signs hang at every fork.

Data budget. Thousands of small slopes (arches, trees, ribs) would cut the BSP into too many leaves, so whatever
nobody can touch stands in one func_wall per 1,024-unit square (see _place).

Measured by tools/ci/map_report.py at 240 u/s: Covenant to A 14.7 s, to B 13.3 s; Wardens to A 5.7 s, to B 7.2 s;
rotation 10.8 s; mid lead 1.7 s; first contact 7.3 s; 4 early and 5 engagement areas; detours 2.9 and 1.5 s; longest
sightline 2,375 u (one lane over 2,200); no spawn sight; playable floor 3,176 x 3,096 u; mean luxel 111; 75 textures;
map data 33 MB.
"""

from __future__ import annotations

import math
from dataclasses import replace

from .. import dressing as D
from .. import lighting as L
from .. import prefabs as P
from ..brushes import box, prism, stairs
from ..mapfile import MapFile, brush_entity, point_entity
from ..negspace import NegativeSpace, Walls

NAME = "mirewood_abbey"
TITLE = "Mirewood Abbey"
SKY = "sky_mire"

ROOF_Z = 288                # the tops of the yards' walls: the roofs stand on them, under the open sky
SKY_Z = 704                 # one sky height
ENV_MINS = (-1696, -1888, -256)
ENV_MAXS = (2272, 1568, 768)
FAR_X = 2208                # where the open water ends in a wooded bank (scenery)
UC_Z = -192                 # the undercroft's floor and ceiling, and its wading water (24 deep: nobody swims)
UC_CEIL = -32
UC_WATER = UC_Z + 24
MERE_Z = -64                # the marsh's bed and its water surface
MERE_TOP = -14
JETTY_Z = -40               # the bed under the broken jetty: a missed jump wades out
CHOIR_Z = 32                # the nave's choir, two steps up
OVERHEAD = 96               # details that start higher are left out of the BSP (see _place)
SILL_Z = 208                # the sill of the nave's great window

# The overcast recipe turned to the painted sky's veiled sun (azimuth 60, elevation 38).
MW = replace(L.OVERCAST, minlight=104, fill=L.Fixture(225, 0.5),
             fixtures={"brazier": L.Fixture(250, 0.55), "site": L.Fixture(215, 0.6)},
             sun={"angle": 240, "pitch": -38, "_light": 150, "_color": (240, 234, 206), "_ambient": 520,
                  "_ambient_color": (212, 217, 206), "_penumbra": 8})
FIRE = (255, 206, 150)      # braziers and hearths in Nexus A
LAMP = (120, 205, 210)      # the scriptorium's blue-green glass lamps

# Theme rows: (floor, wall, ceiling).
BASE = ("mw_base", 64)
FRIEZE = ("mw_frieze", 64)
BLIND = ("mw_arcade", 128)  # a dado of blind arches, one panel high
DOOR = ("mw_flag", "mw_stone", "mw_stone")
GRAVE = ("mw_reeds", Walls("mw_bigstone", BASE), "mw_stone")
MARSH = ("mw_mud", Walls("mw_bigstone", BASE), "mw_stone")
MERE = ("mw_mud", "mw_mud", "mw_stone")
OPEN = ("mw_slate", SKY, "mw_stone")
CHAPTER = ("mw_tile", Walls("mw_plaster", BLIND, FRIEZE), "mw_stone")
SACRISTY = ("vt_checker", Walls("mw_plaster", ("vt_panel", 128), FRIEZE), "ak_timber")
INFIRMARY = ("ak_planks", Walls("mw_plaster", BASE), "mw_board")
NARTHEX = ("mw_flag", Walls("mw_bigstone", BASE, FRIEZE), "mw_coffer")
NAVE = ("mw_flag", Walls("mw_ruin", BASE), "mw_stone")
WINDOW = ("mw_slab", "mw_stone", "mw_stone")
GARDEN = ("mw_moss", Walls("mw_ruin", BASE), "mw_stone")
SLYPE = ("stone_floor1", Walls("mw_stone", BLIND), "mw_plaster")
CLOISTER = ("mw_flag", Walls("mw_bigstone", BLIND), "mw_stone")
REFECTORY = ("ak_herring", Walls("mw_plaster", BASE, FRIEZE), "mw_coffer")
VESTRY = ("vt_parquet", Walls("mw_plaster", ("vt_panel", 128), FRIEZE), "ak_timber")
WARMING = ("ak_yard", Walls("mw_bigstone", BASE), "mw_board")
LIBRARY = ("vt_parquet", Walls("mw_stone", BLIND), "mw_coffer")
SCRIPT = ("vt_checker", Walls("vt_plaster", ("vt_base", 64), FRIEZE), "mw_coffer")
PARLOUR = ("vt_hex", Walls("mw_bigstone", BASE, FRIEZE), "mw_stone")
UNDER = ("mw_mud", Walls("mw_bigstone", BASE), "mw_stone")
LARDER = ("stone_floor1", Walls("ak_oldwall", BASE), "mw_board")
BOATS = ("fm_deck", "fm_timber", "mw_board")

# name, mins, maxs, theme, open to the sky. The first box listed owns an overlap.
AIR = [
    # Covenant: graveyard and lych-gate, chapter house, sacristy ----------------
    ("graveyard", (704, -1728, 0), (1456, -1184, ROOF_Z), GRAVE, True),
    ("lych", (1232, -1184, 0), (1392, -1120, 192), DOOR, False),
    ("ch_e", (512, -1472, 0), (704, -1312, 176), DOOR, False),
    ("chapter", (-224, -1504, 0), (512, -992, 272), CHAPTER, False),
    ("ch_n", (0, -992, 0), (160, -864, 176), DOOR, False),
    ("sacristy", (0, -864, 0), (480, -640, 208), SACRISTY, False),
    ("sac_n", (320, -640, 0), (480, -480, 192), DOOR, False),
    # A lane: infirmary, narthex, the physic garden, the roofless nave ----------
    ("ch_w", (-288, -1312, 0), (-224, -1152, 176), DOOR, False),
    ("infirmary", (-800, -1504, 0), (-288, -1120, 224), INFIRMARY, False),
    ("inf_w", (-864, -1472, 0), (-800, -1312, 176), DOOR, False),
    ("narthex", (-1440, -1504, 0), (-864, -1024, 256), NARTHEX, False),
    ("nave_s", (-1424, -1024, 0), (-1136, -800, 224), DOOR, False),
    ("nave", (-1536, -800, 0), (-960, 512, ROOF_Z), NAVE, True),
    ("window", (-1424, 512, SILL_Z), (-1104, 540, ROOF_Z), WINDOW, True),
    ("window_sky", (-1424, 540, SILL_Z), (-1104, 544, SKY_Z), OPEN, True),
    ("inf_n", (-784, -1120, 0), (-624, -1056, 176), DOOR, False),
    ("garden", (-832, -1056, 0), (-544, -512, ROOF_Z), GARDEN, True),
    ("gard_n", (-720, -512, 0), (-560, -448, 176), DOOR, False),
    ("gard_w", (-960, -768, 0), (-832, -640, 144), DOOR, False),
    # Mid: the cloister and the slype to the nave -------------------------------
    ("cloister", (-480, -480, 0), (480, 480, ROOF_Z), CLOISTER, True),
    ("slype_e", (-736, -448, 0), (-480, -288, 192), SLYPE, False),
    ("slype_m", (-864, -448, 0), (-704, 0, 192), SLYPE, False),
    ("slype_w", (-960, -160, 0), (-864, 0, 192), SLYPE, False),
    # Wardens: refectory, vestry, warming house, library passage ----------------
    ("refectory", (-1376, 1120, 0), (-736, 1504, 240), REFECTORY, False),
    ("ref_s", (-1360, 960, 0), (-1200, 1120, 176), DOOR, False),
    ("vestry", (-1376, 640, 0), (-1040, 960, 208), VESTRY, False),
    ("nave_n", (-1200, 512, 0), (-1040, 640, 192), DOOR, False),
    ("vest_e", (-1040, 704, 0), (-672, 832, 160), DOOR, False),
    ("ref_e", (-736, 1184, 0), (-672, 1344, 176), DOOR, False),
    ("warming", (-672, 640, 0), (-288, 1376, 240), WARMING, False),
    ("cl_n", (-448, 480, 0), (-288, 640, 176), DOOR, False),
    ("library", (-288, 1088, 0), (192, 1248, 192), LIBRARY, False),
    # Nexus B: the scriptorium, the parlour in front of it ----------------------
    ("scriptorium", (192, 640, 0), (928, 1216, 272), SCRIPT, False),
    ("parlour", (544, 240, 0), (896, 576, 208), PARLOUR, False),
    ("par_n", (640, 576, 0), (800, 640, 176), DOOR, False),
    ("par_w", (480, 320, 0), (544, 480, 176), DOOR, False),
    ("par_e", (896, 304, 56), (1040, 464, 192), DOOR, False),
    ("scr_e", (928, 960, 0), (1040, 1152, 192), DOOR, False),
    # The flooded undercroft below the south half of mid ------------------------
    ("uc_s", (-208, -992, UC_Z), (-48, -672, 144), UNDER, False),
    ("uc_hall", (-208, -672, UC_Z), (432, -16, UC_CEIL), UNDER, False),
    ("uc_hole", (160, -288, UC_CEIL), (288, -160, 0), DOOR, False),
    ("uc_e", (432, -208, UC_Z), (736, -48, UC_CEIL), UNDER, False),
    ("uc_n", (576, -48, UC_Z), (736, 240, 144), UNDER, False),
    # B lane: larder, the boardwalk through the marsh, the boathouse ------------
    ("e_pass", (480, -832, 0), (736, -672, 176), DOOR, False),
    ("larder", (736, -832, 0), (976, -320, 192), LARDER, False),
    ("lard_e", (976, -480, 0), (1040, -320, 176), DOOR, False),
    ("marsh_s", (1040, -1120, 0), (1456, -32, ROOF_Z), MARSH, True),
    ("boat_s", (1072, -32, 0), (1248, 0, 176), BOATS, False),
    ("boathouse", (1072, 0, 0), (1440, 224, 192), BOATS, False),
    ("boat_n", (1264, 224, 0), (1424, 256, 176), BOATS, False),
    ("marsh_n", (1040, 256, 0), (1456, 1184, ROOF_Z), MARSH, True),
    # The open sky over the yards: wider than they are, so roofs and towers show.
    ("up_grave", (608, -1824, ROOF_Z), (1456, -1152, SKY_Z), OPEN, True),
    ("up_marsh_s", (944, -1120, ROOF_Z), (1456, 64, SKY_Z), OPEN, True),
    ("up_marsh_n", (944, 192, ROOF_Z), (1456, 1280, SKY_Z), OPEN, True),
    ("up_cloister", (-668, -544, ROOF_Z), (560, 672, SKY_Z), OPEN, True),
    ("up_nave", (-1632, -832, ROOF_Z), (-864, 540, SKY_Z), OPEN, True),
    ("up_garden", (-856, -1120, ROOF_Z), (-512, -576, SKY_Z), OPEN, True),
    # The marsh beyond the railings (scenery): open sky to the horizon, water below.
    ("far_grave", (1456, -1728, 0), (1968, -1184, SKY_Z), OPEN, True),
    ("far_s", (1456, -1120, 0), (FAR_X, -32, SKY_Z), OPEN, True),
    ("jetty", (1472, -32, 0), (1888, 256, SKY_Z), OPEN, True),
    ("far_n", (1456, 256, 0), (FAR_X, 1184, SKY_Z), OPEN, True),
    ("mere_grave", (1456, -1728, MERE_Z), (1968, -1184, 0), MERE, False),
    ("mere_s", (1456, -1120, MERE_Z), (FAR_X, -32, 0), MERE, False),
    ("mere_jetty", (1472, -32, MERE_Z), (1888, 256, 0), MERE, False),
    ("mere_n", (1456, 256, MERE_Z), (FAR_X, 1184, 0), MERE, False),
]

A_CENTRE = (-1248, 64)
B_CENTRE = (592, 928)
SITE_A = ((-1472, -160, 0), (-1024, 288, 128))
SITE_B = ((368, 704, 0), (816, 1152, 128))
COV_ZONE = ((704, -1728, 0), (1456, -1248, 128))
WAR_ZONE = ((-1376, 1120, 0), (-736, 1504, 128))
COV_SPAWNS = [(1104, -1560), (1232, -1560), (1360, -1560), (1168, -1640), (1296, -1640)]
COV_EXITS = ((1312, -1152), (608, -1392))  # the lych-gate, to the chapter house
WAR_EXITS = ((-1280, 1040), (-704, 1264))  # to the vestry, to the warming house
WAR_SPAWNS = [(-1184, 1328), (-1056, 1328), (-928, 1328), (-1120, 1424), (-992, 1424)]
MID_CHOKE = (216, 0)

HINTS = [
    # Nexus A: plant in the open and behind the west pier; holds on the choir, behind the east pier and
    # at the slype's mouth; post-plants in the south nave; retakes from the vestry and the slype.
    (P.PLANT, P.BOTH, -1248, 64), (P.PLANT, P.BOTH, -1376, 200),
    (P.COVER, P.WARDENS, -1104, 448, CHOIR_Z), (P.COVER, P.WARDENS, -1456, 432, CHOIR_Z),
    (P.COVER, P.WARDENS, -1040, 200), (P.COVER, P.WARDENS, -1248, -632),
    (P.COVER, P.COVENANT, -1040, -400), (P.COVER, P.COVENANT, -1460, -300),
    (P.RETAKE, P.WARDENS, -1184, 800), (P.RETAKE, P.WARDENS, -784, -240),
    # Nexus B: holds behind the presses and the lectern; post-plants by the two attacker doors.
    (P.PLANT, P.BOTH, 592, 928), (P.PLANT, P.BOTH, 448, 1040),
    (P.COVER, P.WARDENS, 256, 928), (P.COVER, P.WARDENS, 320, 688), (P.COVER, P.WARDENS, 640, 1184, 16),
    (P.COVER, P.WARDENS, 848, 1184),
    (P.COVER, P.COVENANT, 880, 720), (P.COVER, P.COVENANT, 976, 1056),
    (P.RETAKE, P.WARDENS, -64, 1168), (P.RETAKE, P.WARDENS, 392, 400),
    # Chokes: the garth's east side (the contested one), the narthex arch, the marsh door, the parlour stair.
    (P.CHOKE, P.BOTH, *MID_CHOKE), (P.CHOKE, P.BOTH, -1280, -912), (P.CHOKE, P.BOTH, 1008, 1056),
    (P.CHOKE, P.BOTH, 656, 272),
    # Snipers: the marsh's north end, the choir down the nave, the cloister's north-west corner.
    (P.SNIPER, P.BOTH, 1376, 1120), (P.SNIPER, P.BOTH, -1344, 400, CHOIR_Z), (P.SNIPER, P.BOTH, -392, 392),
]


def negative_space() -> NegativeSpace:
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture=SKY, filler="mw_stone")
    for name, mins, maxs, (floor, wall, ceil), sky in AIR:
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil, sky=sky)
    return ns


def build() -> MapFile:
    m = MapFile(TITLE)
    ns = negative_space()
    m.world(_skip_hidden(ns.build(), ns.air))
    L.apply(m, MW, (0, 300, 448))
    L.map_params(m, MW, (0, 300, 128), SKY)
    parts: list[P.Prefab] = []
    for step in (_game, _doorways, _graveyard, _chapter_house, _sacristy, _infirmary, _narthex, _garden, _nave,
                 _great_window, _nave_skyline, _slype, _cloister, _garth, _cloister_skyline, _undercroft, _larder,
                 _marsh_south, _boathouse, _marsh_north, _mere, _parlour, _scriptorium, _refectory, _vestry,
                 _warming_house, _library):
        parts += step(ns)
    _place(m, small_books(P.merge(parts)))
    _lights(m, ns)
    return m


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------


def _skip_hidden(brushes: list, air: list) -> list:
    """Texture ``skip`` on every structural face that touches no air box: qbsp
    keeps the faces between ordinary solid and the sky brushes of the open
    marsh and the roofs, and would draw, light and count them as floor."""
    for b in brushes:
        lo, hi = b.mins, b.maxs
        for f in b.faces:
            n = f.normal
            k = max(range(3), key=lambda i: abs(n[i]))
            at = hi[k] if n[k] > 0 else lo[k]
            o = [i for i in range(3) if i != k]
            if not any((a.mins[k] == at if n[k] > 0 else a.maxs[k] == at)
                       and all(min(a.maxs[i], hi[i]) - max(a.mins[i], lo[i]) > 0 for i in o) for a in air):
                f.texture = "skip"
    return brushes


def _place(m: MapFile, p: P.Prefab) -> None:
    """Add everything to the map. What nobody can touch (over head height, over the wall tops, out in
    the water) becomes a ``func_wall`` per 1,024-unit square: as details of the world its thousand
    small slopes would cut the BSP into more leaves than the data budget holds, and vault ribs would
    throw the fill lights' shadows over the ceilings."""
    apart: dict[tuple[int, int], list] = {}

    def within_reach(brushes: list) -> list:
        near = []
        for b in brushes:
            x, y, z = b.mins
            overhead = z >= OVERHEAD or z >= UC_Z + 84 and b.maxs[2] <= UC_CEIL
            if overhead or x >= 1470 and not -200 < y < 360:
                apart.setdefault((int((x + b.maxs[0]) // 2048), int((y + b.maxs[1]) // 2048)), []).append(b)
            else:
                near.append(b)
        return near

    P.Prefab(p.world, within_reach(p.detail), p.entities, within_reach(p.ghost)).place(m)
    for square in sorted(apart):
        m.add(brush_entity("func_wall", apart[square]))


def slab(mins: tuple, maxs: tuple, tex) -> P.Prefab:
    """A structural box players stand on or hide behind."""
    return P.Prefab(world=[box(mins, maxs, tex)])


def block(mins: tuple, maxs: tuple, tex) -> P.Prefab:
    """A detail box."""
    return P.Prefab(detail=[box(mins, maxs, tex)])


def patch(x0: float, y0: float, x1: float, y1: float, tex: str, z: float = 0) -> P.Prefab:
    """Another floor material on a floor: a slab one unit high nobody notices as a step, its edges
    sloped so that they catch the light."""
    foot, top = ([(x0 - k, y0 - k, h), (x1 + k, y0 - k, h), (x1 + k, y1 + k, h), (x0 - k, y1 + k, h)]
                 for k, h in ((4, z), (0, z + 1)))
    return P.Prefab(detail=[P.solid_between(foot, top, tex)])


def ngon(x: float, y: float, r0: float, r1: float, z0: float, z1: float, tex, sides: int = 8, phase: float = 22.5,
         shift: tuple[float, float] = (0, 0)):
    """A frustum (or, with ``shift``, a leaning one) round a vertical axis."""
    ring = [(math.cos(math.radians(phase + 360 * i / sides)), math.sin(math.radians(phase + 360 * i / sides)))
            for i in range(sides)]
    return P.solid_between([(x + r0 * c, y + r0 * s, z0) for c, s in ring],
                           [(x + shift[0] + r1 * c, y + shift[1] + r1 * s, z1) for c, s in ring], tex)


def bar(poly_sz: list, x: float, y: float, z: float, deg: float, half: float, tex):
    """A plank ``2 * half`` thick cut to a convex polygon that stands in the vertical plane through (x, y)
    along ``deg``: ribs, braces, spars at any angle."""
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    sides = [[(x + a * c - t * s, y + a * s + t * c, z + h) for a, h in poly_sz] for t in (-half, half)]
    return P.solid_between(sides[0], sides[1], tex)


def arc(f: P.Frame, t: float, z: float, r0: float, r1: float, a0: float, a1: float, n: int, s0: float, s1: float,
        tex) -> list:
    """A curved stone bar in the wall plane of ``f``: the ring sector between
    radii r0 and r1 and angles a0..a1 (degrees, 0 = +t, 90 = up) round (t, z)."""
    out = []
    for i in range(n):
        b, e = (math.radians(a0 + (a1 - a0) * k / n) for k in (i, i + 1))
        out.append(f.prism_s([(t + r * math.cos(a), z + r * math.sin(a))
                              for r, a in ((r0, b), (r1, b), (r1, e), (r0, e))], s0, s1, tex))
    return out


def pointed(f: P.Frame, t: float, z: float, width: float, thick: float, s0: float, s1: float, tex, n: int = 5) -> list:
    """The bar of a pointed arch ``width`` wide springing at height z (the kit's 0.8 proportion)."""
    r = 0.8 * width
    apex = math.degrees(math.acos((r - width / 2) / r))
    k = r - width / 2
    return (arc(f, t - k, z, r, r + thick, 0, apex, n, s0, s1, tex)
            + arc(f, t + k, z, r, r + thick, 180 - apex, 180, n, s0, s1, tex))


def shingled(p: P.Prefab, tex: str = "mw_slate") -> P.Prefab:
    """Lay the courses of a roof level: world-aligned axes put them on their side
    on every slope under 45 degrees that faces +x or -x (kit gap)."""
    for b in p.detail:
        for f in b.faces:
            nx, ny, nz = f.normal
            if f.texture == tex and abs(nz) > 0.05 and abs(nx) + abs(ny) > 0.05:
                k = math.hypot(nx, ny)
                f.u_axis = (-ny / k, nx / k, 0)
                f.v_axis = (nx * nz / k, ny * nz / k, -k)
    return p


def small_books(p: P.Prefab) -> P.Prefab:
    """Show the bookcase picture at half size: at full size its books are as tall as a monk."""
    for b in p.detail:
        for f in b.faces:
            if f.texture == "vt_books":
                f.scale_u = f.scale_v = 0.5
    return p


def lean_roof(a: tuple, b: tuple, facing: str, depth: float, rise: float, z: float = ROOF_Z,
              gable: str = "mw_stone") -> P.Prefab:
    """A slate slope on a wall top: its eave runs from ``a`` to ``b`` along the wall face that looks
    ``facing`` (into the yard), the roof climbs ``rise`` over ``depth`` away from it."""
    f0, length = P.segment_frame(a, b)
    f = P.Frame((a[0], a[1], z), facing)
    end = length * (f0.d[0] * f.p[0] + f0.d[1] * f.p[1])
    prof = [(14, -6), (14, 2), (-depth, rise), (-depth, 0)]
    return shingled(P.Prefab(detail=[f.prism_t(prof, min(0, end), max(0, end),
                                               {"slope": "mw_slate", "top": "mw_slate", "all": gable})]))


def chimney(x: float, y: float, height: float, z: float = ROOF_Z) -> P.Prefab:
    return P.Prefab(detail=[box((x - 20, y - 20, z), (x + 20, y + 20, z + height), "mw_stone"),
                            box((x - 26, y - 26, z + height), (x + 26, y + 26, z + height + 10), "mw_trim"),
                            ngon(x, y, 12, 9, z + height + 10, z + height + 34, "ak_rooftile")])


def yew(x: float, y: float, z: float = 0, size: float = 1.0, seed: int = 0, lobes: int = 12) -> P.Prefab:
    """An old yew: a split trunk with roots (cover), limbs, a crown of leaf lobes (fewer far off) whose
    underside is over head height, and hanging sprays that break its outline (ghost)."""
    k, turn = size, 0.7 * seed
    out = P.Prefab(detail=[ngon(x, y, 26 * k, 15 * k, z, z + 40 * k, "wood_beam1", 7),
                           ngon(x, y, 15 * k, 11 * k, z + 40 * k, z + 120 * k, "wood_beam1", 7, 22, (6 * k, 0)),
                           ngon(x + 6 * k, y, 11 * k, 5 * k, z + 120 * k, z + 230 * k, "wood_beam1", 6, 22,
                                (-12 * k, 6 * k))])
    for i in range(4):
        a = turn + 1.57 * i + 0.4
        c, d = math.cos(a), math.sin(a)
        out.detail += [ngon(x + 10 * k * c, y + 10 * k * d, 7 * k, 4 * k, z + (92 + 9 * i) * k, z + (170 + 8 * i) * k,
                            "wood_beam1", 5, 0, (58 * k * c, 58 * k * d)),
                       ngon(x + 24 * k * c, y + 24 * k * d, 9 * k, 6 * k, z, z + 16 * k, "wood_beam1", 5, 0,
                            (-10 * k * c, -10 * k * d))]
    for i in range(lobes):
        ring, a = i % 3, turn + 2.4 * i
        reach = (76, 52, 20)[ring] * k
        r = (50 + 5 * (i * 7 % 4)) * k
        cx, cy, h = x + reach * math.cos(a), y + reach * math.sin(a), z + ((128, 176, 222)[ring] + 7 * (i % 4)) * k
        leaf = ("mw_moss", "ak_grass")[(i + seed) % 2]
        out.detail += [ngon(cx, cy, r * 0.72, r, h, h + 20 * k, leaf, 7, 23 * i),
                       ngon(cx, cy, r, r * 0.42, h + 20 * k, h + 58 * k, leaf, 7, 23 * i)]
    for facing, (dx, dy) in P.FACINGS.items():
        out += P.ivy((x + 72 * k * dx, y + 72 * k * dy, z + 158 * k), facing, 150 * k, 52 * k, "{mw_vine")
    return out


def dead_tree(x: float, y: float, z: float, height: float = 300, seed: int = 0, bark: str = "fm_timber") -> P.Prefab:
    """A drowned tree: a leaning trunk that narrows, four bare limbs with a twig each."""
    turn = 47 * seed
    lean = (14 * math.cos(turn), 14 * math.sin(turn))
    det = [ngon(x, y, 16, 10, z, z + height * 0.5, bark, 6, 10, lean),
           ngon(x + lean[0], y + lean[1], 10, 3, z + height * 0.5, z + height, bark, 6, 10, (-2 * lean[0], lean[1]))]
    for i, (h, reach) in enumerate(((0.42, 92), (0.55, 78), (0.68, 60), (0.8, 40))):
        a = math.radians(turn * 57 + 137 * i)
        c, s = math.cos(a), math.sin(a)
        k = h * 2 if h < 0.5 else 1 - (h - 0.5) * 2
        bx, by, bz = x + lean[0] * k, y + lean[1] * k, z + height * h
        det += [ngon(bx, by, 6, 3, bz, bz + reach * 0.6, bark, 5, 0, (reach * 0.8 * c, reach * 0.8 * s)),
                ngon(bx + reach * 0.5 * c, by + reach * 0.5 * s, 3, 1, bz + reach * 0.38, bz + reach, bark, 4, 0,
                     (reach * 0.3 * s, -reach * 0.3 * c))]
    return P.Prefab(detail=det)


def reeds(x: float, y: float, z: float, seed: int = 0, count: int = 9, high: float = 70) -> P.Prefab:
    """A clump of reeds: in the open water, or low as rank grass on a yard's floor."""
    det = []
    for i in range(count):
        a = 2.4 * i + seed
        r = 7 * math.sqrt(i) + 2
        h = high * (1 + ((i * 37 + seed * 23) % 60) / 70)
        det.append(ngon(x + r * math.cos(a), y + r * math.sin(a), 2.6, 0.6, z, z + h, "mw_reeds", 3, 40 * i,
                        (0.12 * h * math.cos(a), 0.12 * h * math.sin(a))))
    return P.Prefab(ghost=det)


def turf(x: float, y: float, rx: float, ry: float, tex: str, seed: int = 0) -> P.Prefab:
    """An irregular patch of another ground, one unit proud (points at uneven angles of an ellipse).
    It may run into a wall: the wall cuts it."""
    turns = [math.radians(36 * i + (i * 7 + seed * 5) % 23) for i in range(10)]
    foot, top = ([(x + k * rx * math.cos(a), y + k * ry * math.sin(a), z) for a in turns]
                 for k, z in ((1.06, 0), (1, 1)))
    return P.Prefab(detail=[P.solid_between(foot, top, tex)])


def tufts(places: tuple, high: float = 13) -> P.Prefab:
    """Rank grass on a yard's floor."""
    return P.merge(reeds(x, y, 0, i, 5, high) for i, (x, y) in enumerate(places))


def fluted(b, along: str):
    """Turn a lying shaft's texture so that its flutes run along it."""
    d = (1, 0, 0) if along == "x" else (0, 1, 0)
    for f in b.faces:
        n = f.normal
        if abs(n[0] * d[0] + n[1] * d[1]) < 0.1:
            f.u_axis, f.v_axis = (n[1] * d[2] - n[2] * d[1], n[2] * d[0] - n[0] * d[2], n[0] * d[1] - n[1] * d[0]), d
    return b


def panelled(x: float, y: float, r: float, z0: float, z1: float, tex: str) -> P.Prefab:
    """An octagonal drum with the picture ``tex`` (64 x 128) once on each side, squeezed to its height."""
    b = ngon(x, y, r, r, z0, z1, tex)
    for f in b.faces:
        nx, ny, nz = f.normal
        if abs(nz) < 0.1:
            f.u_axis, f.v_axis = (-ny, nx, 0), (0, 0, -1)
            f.u_offset = 32 - (x * -ny + y * nx)
            f.scale_v = (z1 - z0) / 127.5
            f.v_offset = 0.25 + z1 / f.scale_v
    return P.Prefab(detail=[b])


def punt(x: float, y: float, z: float, along: str = "x", length: float = 224, beam: float = 80) -> P.Prefab:
    """A flat-bottomed boat with raked ends; its gunwale is crouch cover (40) on land."""
    f = P.Frame((x, y, z), "+x" if along == "x" else "+y")
    hl, hb = length / 2, beam / 2
    side = [(-hl, 28), (-hl + 40, 0), (hl - 40, 0), (hl, 28), (hl, P.COVER_CROUCH), (-hl, P.COVER_CROUCH)]
    det = [f.prism_t(side, -hb, -hb + 6, "fm_deck"), f.prism_t(side, hb - 6, hb, "fm_deck"),
           f.box(-hl + 40, hl - 40, -hb, hb, 0, 6, "fm_deck")]
    for k in (-1, 1):
        det += [f.prism_t([(k * hl, 28), (k * (hl - 40), 0), (k * (hl - 40), 6), (k * (hl - 6), 34), (k * hl, 34)],
                          -hb, hb, "fm_deck"),
                f.box(k * (hl - 14), k * hl, -hb, hb, 34, P.COVER_CROUCH, "wood_beam1")]
    det += [f.box(s - 8, s + 8, -hb, hb, 22, 27, "wood_beam1") for s in (-44, 36)]
    return P.Prefab(detail=det + [f.prism_s([(-14, 27), (-10, 27), (-10, 31), (-14, 31)], -hl + 20, hl + 30,
                                            "wood_beam1")])


def drum(x: float, y: float, along: str, length: float, z: float = 0) -> P.Prefab:
    """A fallen column: an octagon 40 across, crouch cover, in two broken lengths."""
    f = P.Frame((x, y, z), "+x" if along == "x" else "+y")
    r, k = P.COVER_CROUCH / 2, 8
    octagon = [(-k, 0), (k, 0), (r, r - k), (r, r + k), (k, 2 * r), (-k, 2 * r), (-r, r + k), (-r, r - k)]
    cut = -length / 2 + length * 0.62
    return P.Prefab(detail=[fluted(f.prism_s(octagon, a, b, "mw_column"), along)
                            for a, b in ((-length / 2, cut), (cut + 10, length / 2))])


def fragment(x: float, y: float, along: str, length: float = 120, seed: int = 0) -> P.Prefab:
    """A piece of a fallen wall that still stands (standing cover, 104 and more): a broken top and a
    carved slab in a blind arch on both sides."""
    f = P.Frame((x, y, 0), "+x" if along == "x" else "+y")
    hl, side = length / 2, -1 if seed % 2 else 1
    out = P.Prefab(detail=[f.prism_t([(-hl, 0), (hl, 0), (hl, 104 + 12 * (seed % 3)), (side * hl * 0.3, 142),
                                      (-hl, 116 + 9 * (seed % 2))], -13, 13, "mw_ruin"),
                           f.box(-hl - 5, hl + 5, -18, 18, 0, 10, "mw_trim")])
    for facing in (f.left, f.right):
        out += P.Prefab(ghost=pointed(P.Frame(P.Frame((x, y, 0), facing).pt(13, 0, 0), facing), 0, 44, 60, 8, 0, 4,
                                      "mw_trim", 4))
        out += P.hanging(P.Frame((x, y, 14), facing).pt(12, 0, 0), facing, "mw_relief", 80)
    return out


def rubble(x: float, y: float, r: float, seed: int = 0, z: float = 0) -> P.Prefab:
    """Fallen ashlar: one block of crouch-cover height leaning over a few low ones."""
    det = [ngon(x, y, r, r * 0.84, z, z + P.COVER_CROUCH, "mw_bigstone", 5, 31 * seed, (5 - 2 * (seed % 4), 4))]
    for i in range(4):
        a = 1.3 * seed + 1.6 * i
        s = r * (0.34 + 0.08 * (i % 3))
        det.append(ngon(x + (r + s * 0.4) * math.cos(a), y + (r + s * 0.4) * math.sin(a), s, s * 0.8, z,
                        z + 8 + 4 * (i % 3), "mw_stone", 5, 47 * i, (3, -2)))
    return P.Prefab(detail=det)


def shrub(x: float, y: float, seed: int = 0) -> P.Prefab:
    """A clipped herb bush in four lobes (crouch cover)."""
    det = []
    for i, (reach, r, high) in enumerate(((0, 21, 40), (17, 15, 27), (18, 13, 31), (16, 16, 24))):
        a = seed + 2.1 * i
        cx, cy = x + reach * math.cos(a), y + reach * math.sin(a)
        leaf = ("mw_moss", "ak_grass")[(i + seed) % 2]
        det += [ngon(cx, cy, r * 0.8, r, 0, high * 0.45, leaf, 7, 20 * i),
                ngon(cx, cy, r, r * 0.5, high * 0.45, high, leaf, 7, 20 * i)]
    return P.Prefab(detail=det)


def pier(x: float, y: float, height: float, z: float = 0) -> P.Prefab:
    """A nave pier: a round core with four engaged shafts on a stepped base. Under 150 it is a stump
    (standing cover) broken on the slant."""
    broken = height < 150
    top = height - 24 if broken else height
    det = [ngon(x, y, 42, 42, z, z + 10, "mw_trim"), ngon(x, y, 38, 34, z + 10, z + 20, "mw_stone"),
           ngon(x, y, 26, 26, z + 20, z + top, "mw_column", 12)]
    for i in range(4):
        a = math.radians(90 * i)
        det.append(ngon(x + 25 * math.cos(a), y + 25 * math.sin(a), 8, 8, z + 20,
                        z + top - (14 * (i % 3) if broken else 0), "mw_column", 6))
    if broken:
        det.append(ngon(x, y, 26, 15, z + top, z + height, "mw_stone", 12, 22.5, (8, -5)))
    else:
        det += [ngon(x, y, 32, 42, z + top, z + top + 16, "mw_trim"),
                ngon(x, y, 44, 44, z + top + 16, z + top + 24, "mw_trim")]
    return P.Prefab(detail=det)


def cluster(x: float, y: float, height: float) -> P.Prefab:
    """A corner pier of the cloister: an octagon with a slender shaft on each diagonal."""
    det = [ngon(x, y, 34, 30, 0, 14, "mw_trim"), ngon(x, y, 23, 23, 14, height - 14, "mw_column"),
           ngon(x, y, 26, 34, height - 14, height, "mw_trim")]
    det += [ngon(x + 24 * math.cos(math.radians(a)), y + 24 * math.sin(math.radians(a)), 6, 6, 14, height - 14,
                 "mw_plaster", 6)
            for a in (45, 135, 225, 315)]
    return P.Prefab(detail=det)


def tomb(x: float, y: float, along: str, length: float = 112, z: float = 0) -> P.Prefab:
    """A tomb chest (40, crouch cover) with a slab effigy on its lid."""
    f = P.Frame((x, y, z), "+x" if along == "x" else "+y")
    hl = length / 2
    return P.Prefab(detail=[f.box(-hl, hl, -26, 26, 0, 6, "mw_trim"),
                            f.box(-hl + 4, hl - 4, -22, 22, 6, 32, "mw_relief"),
                            f.box(-hl, hl, -26, 26, 32, P.COVER_CROUCH, "mw_trim"),
                            f.prism_t([(-hl + 14, 40), (hl - 14, 40), (hl - 30, 47), (-hl + 14, 47)], -11, 11,
                                      "mw_plaster")])


def founder_tomb(x: float, y: float) -> P.Prefab:
    """The founder's tomb: a chest before a gabled slab (standing cover, 128 wide) carved on both sides."""
    f = P.Frame((x, y, 0), "-y")
    out = P.Prefab(detail=[f.box(-12, 12, -64, 64, 0, 100, "mw_stone"), f.box(-15, 15, -68, 68, 100, 108, "mw_trim"),
                           f.prism_s([(-68, 108), (68, 108), (0, 146)], -12, 12, "mw_stone")])
    out.detail += [f.box(-16, 16, t - 6, t + 6, 0, 122, "mw_plaster") for t in (-62, 62)]
    for facing in ("-y", "+y"):
        out += P.merge(P.hanging(P.Frame((x + t, y, 8), facing).pt(12, 0, 0), facing, "mw_relief", 88)
                       for t in (-28, 28))
    return out + tomb(x, y - 38, "x")


def headstone(x: float, y: float, facing: str, kind: int = 0) -> P.Prefab:
    """A gravestone (40, crouch cover): a round-headed slab, a cross or a leaning pillar."""
    f = P.Frame((x, y, 0), facing)
    if kind == 1:
        return P.Prefab(detail=[f.box(-10, 10, -18, 18, 0, 8, "mw_stone"), f.box(-4, 4, -5, 5, 8, 40, "mw_trim"),
                                f.box(-4, 4, -16, 16, 22, 31, "mw_trim")])
    head = [(-17, 0), (17, 0), (17, 28), (11, 37), (0, 40), (-11, 37), (-17, 28)]
    return P.Prefab(detail=[f.box(-10, 10, -22, 22, 0, 5, "mw_moss"), f.prism_s(head, -5, 5, "mw_stone")])


def vault(x: float, y: float, z0: float, z1: float, reach: list, tex: str = "mw_plaster") -> P.Prefab:
    """The ribs that spring from a pillar at height z0 to a ceiling at z1, one per ``(degrees, length)``
    of ``reach``: a quarter-ellipse of five straight pieces out of the pillar's core."""
    core, rise = 19, z1 - z0
    det = [ngon(x, y, 22, 22, z0, z1, tex)]
    for deg, length in reach:
        turn = [math.radians(18 * i) for i in range(6)]
        pts = [(core + (length - core) * (1 - math.cos(t)), rise * math.sin(t)) for t in turn]
        for (a0, h0), (a1, h1) in zip(pts, pts[1:]):
            poly = [(a0, h0), (a1, h1), (a1, min(rise, h1 + 14)), (a0, min(rise, h0 + 14))]
            det.append(bar(poly if h1 < rise else poly[:2] + poly[3:], x, y, z0, deg, 7, tex))
    return P.Prefab(detail=det)


def hood(center: tuple, facing: str, width: float, spring: float, kind: str) -> P.Prefab:
    """A moulding round an arched doorway on the wall face that looks ``facing``, with its two corbels."""
    f = P.Frame(center, facing)
    hw = width / 2
    if kind == "pointed":
        det = pointed(f, 0, spring, width + 12, 10, 0, 6, "mw_trim")
    else:
        det = arc(f, 0, spring, hw + 6, hw + 16, 0, 180, 8, 0, 6, "mw_trim")
    det += [f.box(0, 9, k * (hw + 4), k * (hw + 20), spring - 14, spring, "mw_trim") for k in (-1, 1)]
    return P.Prefab(detail=det)


def candle_corbel(x: float, y: float, facing: str, z: float = 120) -> P.Prefab:
    """A stone corbel on a wall with a cluster of candles on it (above head height)."""
    f = P.Frame((x, y, z), facing)
    return P.Prefab(detail=[f.prism_t([(0, -20), (4, -20), (22, -6), (22, 0), (0, 0)], -13, 13, "mw_trim")]) + \
        P.candles(f.pt(11, 0, 0), MW)


def pictures(ns: NegativeSpace, room: str, textures: tuple, width: float, z: float, height: float, spacing: float = 256,
             sides: str = "", skip: tuple = ()) -> P.Prefab:
    """Wall pictures on the free wall stretches of a room, the ``textures`` in turn."""
    return P.merge(P.hanging((x, y, h), f, textures[i % len(textures)], height)
                   for i, (x, y, h, f) in enumerate(D.spots(ns, room, width, z, height, spacing, sides, skip=skip)))


def shelf(x: float, y: float, along: str, length: float, height: float = 128) -> P.Prefab:
    """A free-standing double bookcase (standing cover): books on both long sides."""
    f = P.Frame((x, y, 0), "+x" if along == "x" else "+y")
    hl = length / 2
    return P.Prefab(detail=[f.box(-hl, hl, -15, 15, 0, height - 6, {f.left: "vt_books", f.right: "vt_books",
                                                                     "all": "vt_panel"}),
                            f.box(-hl - 4, hl + 4, -19, 19, height - 6, height, "wood_beam1"),
                            f.box(-hl - 2, hl + 2, -17, 17, 0, 6, "wood_beam1")])


def desk(x: float, y: float, facing: str) -> P.Prefab:
    """A copyist's desk (40, crouch cover): closed front, sloped top, an open book, a candle."""
    f = P.Frame((x, y, 0), facing)
    return P.Prefab(detail=[f.box(8, 24, -40, 40, 0, 32, "vt_panel"),
                            f.prism_t([(-20, 26), (24, 34), (24, 40), (-20, 32)], -44, 44, "wood_plank1"),
                            f.box(-20, 8, -44, -38, 0, 27, "wood_beam1"), f.box(-20, 8, 38, 44, 0, 27, "wood_beam1"),
                            f.prism_t([(-10, 34), (12, 38), (12, 40), (-10, 36)], -14, 14, "plaster1")]) + \
        P.bench(f.pt(-44, 0), facing, 64)


def basin(x: float, y: float, r: float, high: float, water: float, tex: str = "mw_stone", z: float = 0) -> P.Prefab:
    """An octagonal stone basin, its rim ``high`` above the floor, filled to ``water``."""
    out = P.Prefab(world=[ngon(x, y, r - 12, r - 12, z + 4, z + water, "*mw_water")],
                   detail=[ngon(x, y, r - 12, r - 12, z, z + 4, "mw_mud")])
    ring = [(math.cos(math.radians(22.5 + 45 * i)), math.sin(math.radians(22.5 + 45 * i))) for i in range(8)]
    for (c0, s0), (c1, s1) in zip(ring, ring[1:] + ring[:1]):
        foot = [(x + k * c, y + k * s) for k, c, s in ((r, c0, s0), (r, c1, s1), (r - 12, c1, s1), (r - 12, c0, s0))]
        lip = [(x + k * c, y + k * s) for k, c, s in ((r + 5, c0, s0), (r + 5, c1, s1), (r - 15, c1, s1),
                                                      (r - 15, c0, s0))]
        for poly, lo, hi, t in ((foot, 0, high - 8, tex), (lip, high - 8, high, "mw_trim")):
            out.detail.append(P.solid_between([(*p, z + lo) for p in poly], [(*p, z + hi) for p in poly], t))
    return out


# ---------------------------------------------------------------------------
# Areas
# ---------------------------------------------------------------------------

#: Stone doorways: air box, the axis one walks along, the arch's kind.
ARCHES = [("lych", "y", "pointed"), ("ch_e", "x", "pointed"), ("ch_w", "x", "pointed"), ("ch_n", "y", "pointed"),
          ("sac_n", "y", "pointed"), ("inf_w", "x", "round"), ("inf_n", "y", "round"), ("nave_s", "y", "round"),
          ("gard_n", "y", "round"), ("ref_s", "y", "round"), ("ref_e", "x", "round"), ("nave_n", "y", "pointed"),
          ("vest_e", "x", "round"), ("cl_n", "y", "pointed"), ("par_n", "y", "pointed"), ("par_w", "x", "pointed"),
          ("scr_e", "x", "round"), ("slype_e", "x", "pointed"), ("slype_w", "x", "pointed")]

HALL = D.Style(cornice="mw_trim", shaft="mw_column", ends="mw_trim")
TIMBERED = D.Style(cornice="wood_beam1", cornice_size=12, beams="ak_timber")
YARD = D.Style(cornice="mw_trim")


def _game(ns: NegativeSpace) -> list[P.Prefab]:
    return [
        P.spawns("covenant", COV_SPAWNS, COV_EXITS), P.buy_zone(*COV_ZONE, "covenant"),
        P.spawns("wardens", WAR_SPAWNS, WAR_EXITS), P.buy_zone(*WAR_ZONE, "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"),
        P.sandbox_start((0, -250, 0), 90), P.hints(HINTS),
        P.floor_marker((*A_CENTRE, 1), "A", border="mw_trim"), P.floor_marker((*B_CENTRE, 0), "B", border="mw_trim"),
        # Breakable (P29): the boarded arch from the physic garden, a second way into the south nave.
        P.barricade((-896, -704, 0), "y", 128, 144, texture="mw_board"),
    ]


def _doorways(ns: NegativeSpace) -> list[P.Prefab]:
    """An arch at each mouth of every stone doorway, with a hood moulding toward the room."""
    out = []
    for name, axis, kind in ARCHES:
        a = ns.get(name)
        k = 0 if axis == "x" else 1
        width = a.maxs[1 - k] - a.mins[1 - k]
        top = a.maxs[2] - a.mins[2]
        spring = top - P.arch_rise(width, kind)
        for end, facing, inward in ((a.mins[k], "-" + axis, 1), (a.maxs[k], "+" + axis, -1)):
            at = [(a.mins[i] + a.maxs[i]) / 2 for i in range(2)] + [a.mins[2]]
            at[k] = end + 12 * inward
            out.append(P.arch(at, "y" if axis == "x" else "x", width, spring, top, 24, kind, "mw_stone", "mw_trim", 6))
            at[k] = end
            out.append(P.Prefab(ghost=hood(at, facing, width, spring, kind).detail))
    return out


def lych_gate(x: float, y: float) -> P.Prefab:
    """The lych-gate over the way out of the graveyard (landmark): six oak posts on dwarf walls,
    braces, a steep slate roof whose ridge runs along the path, a lantern in the gable."""
    x0, x1, y0 = x - 104, x + 104, y - 144
    out = P.Prefab()
    for k in (x0, x1):
        out += P.low_wall((k, y0, 0), (k, y - 8, 0), P.COVER_CROUCH, 24, "mw_stone", "mw_trim")
        out.detail += [box((k - 7, yy - 7, 40), (k + 7, yy + 7, 136), "ak_timber") for yy in (y0 + 10, y - 72, y - 16)]
        out.detail.append(box((k - 8, y0 - 14, 136), (k + 8, y, 150), "ak_timber"))
        inward = 0 if k == x0 else 180
        out.detail += [bar([(0, 98), (38, 136), (28, 136), (0, 110)], k, yy, 0, inward, 4, "ak_timber")
                       for yy in (y0 + 10, y - 72)]
    out.detail += [box((x0, yy - 6, 138), (x1, yy + 6, 150), "ak_timber") for yy in (y0 + 10, y - 72)]
    out += shingled(P.gable_roof((x0 - 8, y0 - 12, 150), (x1 + 8, y, 262), "y", "mw_slate", "ak_timber", 20))
    return out + P.hanging_lantern((x, y0 + 40, 150), 24, MW, glass="mw_candle")


def _graveyard(ns: NegativeSpace) -> list[P.Prefab]:
    out = [
        D.dress(ns, "graveyard", YARD), lych_gate(1312, -1184),
        patch(1256, -1440, 1368, -1184, "mw_flag"), patch(704, -1448, 1368, -1336, "mw_flag"),
        turf(812, -1628, 150, 120, "mw_moss", 1), turf(1010, -1200, 190, 90, "mw_moss", 2),
        turf(1440, -1560, 90, 200, "mw_moss", 3), turf(1180, -1728, 260, 60, "ak_grass", 4),
        turf(760, -1390, 60, 40, "mw_mud", 5), turf(1040, -1540, 130, 70, "ak_grass", 6),
        tufts(((730, -1500), (870, -1560), (960, -1700), (1090, -1200), (1180, -1640), (1430, -1420), (1390, -1680),
               (990, -1470), (840, -1230), (1200, -1220))),
        P.banner((704, -1256, 132), "+x", "covenant"), P.banner((704, -1528, 132), "+x", "covenant"),
        yew(812, -1628, seed=1), P.statue((1420, -1392, 0), "-x", "mage", "mw_stone", "mw_trim"),
        tomb(1112, -1244, "x"), tomb(960, -1660, "x", 128), P.candles((906, -1660, 40), MW),
        # The preaching cross: three steps and a tall shaft (standing cover).
        P.Prefab(detail=[ngon(908, -1284, 52, 52, 0, 14, "mw_trim"), ngon(908, -1284, 36, 36, 14, 28, "mw_stone"),
                         ngon(908, -1284, 24, 22, 28, 60, "mw_stone"), ngon(908, -1284, 13, 9, 60, 168, "mw_column"),
                         box((880, -1289, 168), (936, -1279, 180), "mw_trim"),
                         box((902, -1290, 160), (914, -1278, 208), "mw_trim")]),
        P.ivy((1100, -1184, ROOF_Z - 16), "-y", 256, 160, "{mw_vine"),
        P.ivy((704, -1660, 272), "+x", 128, 128, "{mw_vine"),
        P.ivy((1400, -1728, 272), "+y", 128, 128, "{ak_ivy"), P.ivy((1000, -1728, 272), "+y", 256, 128, "{mw_vine"),
        P.lamp_post((1190, -1400, 0), 150, MW, glass="mw_candle"),
    ]
    out += [headstone(x, y, f, k) for x, y, f, k in (
        (1000, -1600, "+y", 0), (900, -1500, "+x", 1),
        (1000, -1216, "-y", 0), (1050, -1216, "-y", 1), (780, -1230, "-y", 0), (1090, -1700, "+y", 0),
        (1160, -1700, "+y", 1), (1230, -1700, "+y", 0), (1300, -1690, "+y", 1), (1420, -1600, "-x", 0),
        (1420, -1500, "-x", 0), (744, -1560, "+x", 1))]
    out += [P.buttress((x, -1728, 0), "+y", 48, 256, 28, "mw_stone") for x in (928, 1072, 1328)]
    out += [P.buttress((704, y, 0), "+x", 48, 270, 32, "mw_stone") for y in (-1500, -1284)]
    # Skyline: the chapter house's steep roof, the trees outside the south wall.
    out += [lean_roof((704, -1728), (704, -1184), "+x", 96, 150), chimney(664, -1300, 150),
            lean_roof((704, -1184), (1456, -1184), "-y", 32, 26),
            yew(760, -1776, ROOF_Z - 60, 0.9, 2, 9), dead_tree(980, -1782, ROOF_Z, 260, 1),
            yew(1150, -1790, ROOF_Z - 80, 1.0, 0, 9), dead_tree(1330, -1780, ROOF_Z, 230, 4)]
    return out


def _chapter_house(ns: NegativeSpace) -> list[P.Prefab]:
    """The chapter house: one pillar in the middle that carries the whole vault (landmark)."""
    x, y = 144, -1248
    reach = [(0, 210), (45, 230), (90, 200), (135, 230), (180, 210), (225, 230), (270, 200), (315, 230)]
    return [
        P.floor_inlay((x, y, 0), "mw_medal", 448, disc=True),
        P.Prefab(detail=[ngon(x, y, 44, 44, 0, 12, "mw_trim"), ngon(x, y, 36, 28, 12, 24, "mw_stone"),
                         ngon(x, y, 24, 24, 24, 150, "mw_column", 12), ngon(x, y, 26, 40, 150, 170, "mw_trim")]),
        vault(x, y, 160, 272, reach), D.dress(ns, "chapter", HALL),
        P.merge(P.decal((wx, -1504, 134), "+y", "mw_glass", 64, 128) for wx in (-144, 16, 272, 432)),
        P.merge(P.hanging((wx, -992, 136), "-y", "mw_relief", 112) for wx in (240, 440)),
        # The monks' stone bench along the south wall, the abbot's seat, two tombs (crouch cover).
        slab((-160, -1504, 0), (512, -1480, 16), {"top": "mw_trim", "all": "mw_stone"}),
        slab((104, -1504, 0), (184, -1464, 16), {"top": "vt_carpet", "all": "mw_trim"}),
        block((108, -1504, 16), (180, -1494, 118), "vt_sigil"),
        tomb(392, -1056, "x"), tomb(-152, -1420, "y"),
        P.statue((472, -1240, 0), "-x", "mage", "mw_column", "mw_trim"),
        candle_corbel(-224, -1376, "+x"), candle_corbel(512, -1256, "-x"), candle_corbel(232, -992, "-y", 116),
    ]


def _sacristy(ns: NegativeSpace) -> list[P.Prefab]:
    return [
        D.dress(ns, "sacristy", TIMBERED), P.floor_inlay((240, -752, 0), "vt_rug", 96, "+x"),
        # The vestment presses (standing cover) screen the way in from the cloister door.
        block((176, -672, 0), (304, -640, 104), {"-y": "vt_panel", "all": "ak_timber"}),
        block((172, -676, 104), (308, -640, 112), "wood_beam1"),
        P.table((250, -836, 0), "+x", 128, 40, "wood_plank1", "wood_beam1"), P.candles((210, -836, 40), MW),
        P.hanging((250, -864, 80), "+y", "mw_tapestry", 112), P.chandelier((240, -752, 208), 56, 30, MW),
        candle_corbel(0, -700, "+x"), P.cobweb((0, -640, 196), "+x", 48),
    ]


def bed(x: float, y: float, facing: str, tex: str = "fm_canvas") -> P.Prefab:
    """An infirmary cot: a low mattress (one step) and a headboard of crouch-cover height at its back."""
    f = P.Frame((x, y, 0), facing)
    return P.Prefab(detail=[f.box(0, 6, -26, 26, 0, P.COVER_CROUCH, "ak_timber"), f.box(6, 92, -24, 24, 4, 14, tex),
                            f.box(6, 30, -18, 18, 14, 18, "plaster1"), f.box(6, 92, -26, 26, 0, 4, "wood_beam1")])


def screen(x: float, y: float, along: str, length: float) -> P.Prefab:
    """A canvas screen on a timber frame (96: standing cover)."""
    f = P.Frame((x, y, 0), "+x" if along == "x" else "+y")
    hl = length / 2
    return P.Prefab(detail=[f.box(-hl, hl, -3, 3, 8, 90, "fm_canvas"),
                            f.box(-hl - 4, hl + 4, -5, 5, 90, 96, "wood_beam1"),
                            *(f.box(s - 4, s + 4, -10, 10, 0, 90, "wood_beam1") for s in (-hl, hl))])


def _infirmary(ns: NegativeSpace) -> list[P.Prefab]:
    herbs = [(-700, -1200), (-560, -1160), (-430, -1200), (-620, -1300)]
    return [
        D.dress(ns, "infirmary", TIMBERED), P.merge(bed(x, -1504, "+y") for x in (-624, -528, -432, -336)),
        screen(-576, -1372, "y", 112), screen(-384, -1400, "x", 96),
        P.table((-500, -1160, 0), "+x", 128, 48, "ak_planks", "wood_beam1"), P.candles((-540, -1160, 40), MW),
        P.urn((-316, -1140, 0), "mw_stone", "mw_moss"), P.barrels((-770, -1240, 0), 2, sides="fm_barrel"),
        P.bookshelf((-370, -1120, 0), "-y", 96, 112, books="vt_books", frame="ak_timber"),
        pictures(ns, "infirmary", ("mw_candle",), 64, 104, 104, 128, "-y"),
        P.hanging((-800, -1216, 108), "+x", "mw_tapestry", 104),
        P.merge(P.chain((x, y, 212), 30) + P.Prefab(ghost=[
            ngon(x + 7 * i, y + 5 * (-1) ** i, 7, 2, 150 - 6 * i, 184, ("mw_moss", "ak_grass", "mw_reeds")[i], 5)
            for i in (0, 1, 2)])
                for x, y in herbs),
        P.hanging_lantern((-520, -1264, 224), 56, MW, glass="mw_candle"),
        P.hanging_lantern((-736, -1392, 224), 56, MW, glass="mw_candle"),
    ]


def _narthex(ns: NegativeSpace) -> list[P.Prefab]:
    """The narthex: a font under the porch, the founders' slabs in its floor."""
    return [
        D.dress(ns, "narthex", HALL), basin(-1152, -1264, 48, P.COVER_CROUCH, 32),
        P.floor_inlay((-1000, -1200, 0), "mw_slab", 64), P.floor_inlay((-1304, -1200, 0), "mw_slab", 64),
        P.floor_inlay((-1152, -1424, 0), "mw_slab", 64, "+x"), P.floor_inlay((-1000, -1392, 0), "mw_slab", 64, "+x"),
        P.statue((-1392, -1424, 0), "+x", "mage", "mw_column", "mw_trim"),
        founder_tomb(-992, -1120),
        P.bench((-1184, -1484, 0), "+y", 192, True, "ak_planks"), tomb(-1408, -1260, "y"),
        pictures(ns, "narthex", ("mw_relief", "mw_tapestry"), 64, 104, 104, 192),
        P.plaque((-1100, -1024, 64), "-y", "A"),
        P.chandelier((-1152, -1264, 256), 72, 40, MW),
        candle_corbel(-1440, -1100, "+x"), candle_corbel(-952, -1024, "-y"),
        P.cobweb((-864, -1504, 240), "-x", 56),
    ]


def planter(x0: float, y0: float, x1: float, y1: float, crop: str) -> P.Prefab:
    """A raised herb bed one step high."""
    return P.Prefab(detail=[box((x0, y0, 0), (x1, y1, 12), "ak_timber"),
                            box((x0 + 4, y0 + 4, 12), (x1 - 4, y1 - 4, 16), crop)])


def _garden(ns: NegativeSpace) -> list[P.Prefab]:
    """The physic garden: herb beds, a dipping well, vines on every wall."""
    return [
        D.dress(ns, "garden", YARD), patch(-752, -1056, -640, -900, "mw_flag"),
        patch(-752, -900, -592, -512, "mw_flag"),
        planter(-832, -1000, -776, -860, "mw_reeds"), planter(-616, -1000, -544, -820, "ak_grass"),
        planter(-616, -776, -560, -620, "mw_reeds"), basin(-792, -580, 36, P.COVER_CROUCH, 30),
        P.urn((-576, -1032, 0), "mw_stone", "mw_moss"), P.urn((-568, -548, 0), "mw_stone", "ak_grass"),
        P.crate_stack((-700, -872, 0), "tall", "fm_crate"),
        P.ivy((-544, -900, 280), "-x", 256, 160, "{mw_vine"), P.ivy((-832, -900, 280), "+x", 192, 128, "{ak_ivy"),
        P.ivy((-544, -640, 280), "-x", 192, 128, "{ak_ivy"), P.ivy((-640, -512, 280), "-y", 128, 96, "{mw_vine"),
        P.hanging((-832, -960, 120), "+x", "mw_relief", 112),
        lean_roof((-832, -1056), (-544, -1056), "+y", 60, 70), lean_roof((-544, -1056), (-544, -576), "-x", 30, 40),
        yew(-690, -1096, ROOF_Z - 90, 0.8, 3),
    ]


def _nave(ns: NegativeSpace) -> list[P.Prefab]:
    """Nexus A: the roofless nave. Two rows of piers, three of the ten broken; the choir two steps up."""
    cx, cy = A_CENTRE
    out = [
        # The choir and its steps, the way down to the vestry.
        slab((-1536, 352, 0), (-960, 512, CHOIR_Z), {"top": "mw_tile", "all": "mw_trim"}),
        slab((-1536, 328, 0), (-960, 352, 16), {"top": "mw_flag", "all": "mw_trim"}),
        slab((-1200, 512, 0), (-1040, 560, CHOIR_Z), {"top": "mw_flag", "all": "mw_trim"}),
        slab((-1200, 560, 0), (-1040, 584, 16), {"top": "mw_flag", "all": "mw_trim"}),
        turf(-1530, -200, 90, 380, "mw_moss", 1), turf(-960, -420, 100, 240, "mw_moss", 2),
        turf(-1300, -720, 130, 60, "mw_reeds", 3), turf(-960, 170, 80, 150, "mw_reeds", 4),
        tufts(((-1500, -480), (-1480, 20), (-1000, -360), (-1000, 130), (-1360, -760), (-1500, 240), (-1130, -480),
               (-1420, -240), (-1010, -760))),
        P.floor_inlay((cx, cy, 0), "mw_medal", 320, disc=True),
        P.floor_inlay((-1190, -330, 0), "mw_slab", 64, "+x"), P.floor_inlay((-1330, -210, 0), "mw_slab", 64),
        # The high altar under the great window, candles and two braziers (warm).
        block((-1420, 452, CHOIR_Z), (-1292, 492, 72), {"top": "mw_trim", "-y": "mw_relief", "all": "mw_stone"}),
        block((-1428, 448, 72), (-1284, 496, 78), "mw_trim"),
        P.candles((-1396, 470, 78), MW), P.candles((-1316, 470, 78), MW),
        P.brazier((-1496, 384, CHOIR_Z), MW, FIRE), P.brazier((-1000, 384, CHOIR_Z), MW, FIRE),
        P.brazier((-1000, -220, 0), MW, FIRE), P.brazier((-1500, 220, 0), MW, FIRE), D.dress(ns, "nave", YARD),
    ]
    west, east = -1408, -1088
    out += [pier(west, y, 240) for y in (-560, -344, -128, 304)] + [pier(west, 88, 112)]
    out += [pier(east, y, 240) for y in (-344, 88, 304)] + [pier(east, y, 104) for y in (-560, -128)]
    # Two bays of the west arcade still stand, one of the east.
    for x, y in ((west, -452), (west, -236), (east, 196)):
        out += [P.arch((x, y, 264), "y", 164, 2, 140, 30, "pointed", "mw_stone", "mw_trim", 6),
                block((x - 15, y - 108, 264), (x + 15, y - 82, 404), "mw_stone"),
                block((x - 15, y + 82, 264), (x + 15, y + 108, 404), "mw_stone"),
                block((x - 19, y - 108, 404), (x + 19, y + 60, 412), "mw_trim")]
    # Fallen stone: crouch cover on the site, one head-high heap on the way in.
    out += [drum(cx + 90, cy - 116, "x", 136), drum(-1270, -430, "y", 150), drum(-1130, -690, "x", 120),
            tomb(cx - 40, cy + 170, "x"), fragment(-1168, -560, "x", 112, 1), turf(-1168, -560, 92, 50, "mw_moss", 6),
            rubble(-1010, -520, 34, 6), rubble(-1330, -740, 30, 2)]
    # Skill route: rubble crouch-jumps onto a piece of the triforium that still hangs on the west wall.
    out += [skill_step(-1536, -716, -1460, -656, 56, "-y"), skill_step(-1536, -656, -1460, -596, 112, "-y"),
            skill_step(-1536, -596, -1460, -400, 168, "-y"),
            P.low_wall((-1466, -520, 168), (-1466, -400, 168), P.COVER_CROUCH, 12, "mw_stone", "mw_trim")]
    out += [P.ivy((x, y, z), f, w, h, t) for x, y, z, f, w, h, t in (
        (-1536, -200, 280, "+x", 384, 192, "{mw_vine"), (-1536, 160, 280, "+x", 192, 128, "{ak_ivy"),
        (-960, -420, 280, "-x", 256, 160, "{mw_vine"), (-960, 180, 280, "-x", 256, 128, "{ak_ivy"),
        (-1040, -800, 280, "+y", 160, 160, "{mw_vine"), (-1460, -800, 280, "+y", 100, 128, "{ak_ivy"))]
    out += [P.hanging((-960, y, 108), "-x", "mw_relief", 128) for y in (-440, 250)]
    out += [P.hanging((-1536, y, 108), "+x", "mw_relief", 128) for y in (-20, 420)]
    out += [P.statue((-1000, 468, CHOIR_Z), "-y", "mage", "mw_column", "mw_trim"),
            P.plaque((-864, -208, 64), "+x", "A"),
            P.plaque((-832, -808, 64), "+x", "A"), P.plaque((-1232, 640, 64), "+y", "A")]
    return out


def skill_step(x0: float, y0: float, x1: float, y1: float, top: float, lip: str, z: float = 0) -> P.Prefab:
    """A block of a crouch-jump route: the edge one climbs over wears a strip of the skill trim (P23)."""
    edge = (x0, y0 - 2, x1, y0) if lip == "-y" else (x0 - 2, y0, x0, y1)
    return slab((x0, y0, z), (x1, y1, z + top), {"top": "mw_flag", "all": "mw_stone"}) + \
        block((edge[0], edge[1], z + top - 12), (edge[2], edge[3], z + top), P.SKILL_TRIM)


def _great_window(ns: NegativeSpace) -> list[P.Prefab]:
    """The nave's great window (landmark): a gable end that stands alone against the sky, four
    lights under two arches and a rose; the glass of two lights is still there."""
    cx, half, z0, spring, top = -1264, 160, SILL_Z, 352, 592
    f = P.Frame((cx, 526, 0), "-y")          # t runs along +x
    wall, s0, s1 = "mw_stone", -14, 14
    out = P.arch((cx, 526, ROOF_Z), "x", 2 * half, spring - ROOF_Z, top - ROOF_Z, 28, "pointed", wall, "mw_trim", 10)
    det = [f.prism_s([(-272, ROOF_Z), (-half, ROOF_Z), (-half, 592), (-272, 540)], s0, s1, wall),
           f.prism_s([(half, ROOF_Z), (236, ROOF_Z), (236, 490), (half, 566)], s0, s1, wall),
           f.prism_s([(236, ROOF_Z), (304, ROOF_Z), (304, 420), (236, 452)], s0, s1, wall),
           f.prism_s([(-half, top), (0, top), (0, 666)], s0, s1, wall),
           f.prism_s([(0, top), (84, top), (84, 627), (0, 666)], s0, s1, wall),
           f.prism_s([(84, top), (half, top), (118, 604)], s0, s1, wall),
           # The coping, the pinnacle on the whole side, a cross on the apex.
           f.prism_s([(-280, 536), (0, 666), (0, 676), (-280, 546)], s0 - 4, s1 + 4, "mw_trim"),
           f.box(s0 - 2, s1 + 2, -272, -240, 540, 596, "mw_stone"), f.box(-4, 4, -5, 5, 670, 700, "mw_trim"),
           f.box(-4, 4, -14, 14, 684, 691, "mw_trim")]
    det.append(P.solid_between([f.pt(s, t, 596) for s, t in ((-18, -274), (-18, -238), (18, -238), (18, -274))],
                               [f.pt(s, t, 640) for s, t in ((-2, -258), (-2, -254), (2, -254), (2, -258))], "mw_trim"))
    # Tracery: mullions, two sub-arches, a small arch over each light, the rose.
    det += [f.box(-6, 6, t - w, t + w, z0, spring + h, "mw_trim") for t, w, h in ((-80, 4, 0), (0, 6, 40), (80, 4, 0))]
    det += [b for t in (-80, 80) for b in pointed(f, t, spring, 148, 9, -6, 6, "mw_trim", 6)]
    det += [b for t in (-116, -42, 42, 116) for b in pointed(f, t, spring, 62, 6, -4, 4, "mw_trim", 4)]
    det += arc(f, 0, 506, 44, 54, 0, 360, 16, -6, 6, "mw_trim")
    det += [b for i in range(6) for b in arc(f, 25 * math.cos(math.radians(60 * i)),
                                             506 + 25 * math.sin(math.radians(60 * i)),
                                             13, 18, 60 * i - 130, 60 * i + 130, 7, -4, 4, "mw_trim")]
    det.append(f.box(-7, 7, -half, half, z0 + 66, z0 + 73, "mw_trim"))
    # What is left of the glass: two whole lights, shards in the others.
    glass = [f.box(-1, 1, -156, -85, z0, spring, "mw_glass"), f.box(-1, 1, 6, 76, z0, spring - 60, "mw_glass"),
             f.prism_s([(-76, z0), (-6, z0), (-6, z0 + 120), (-76, z0 + 60)], -1, 1, "mw_glass"),
             f.prism_s([(84, z0), (156, z0), (84, z0 + 90)], -1, 1, "mw_glass")]
    sill = block((cx - half - 12, 506, SILL_Z - 8), (cx + half + 12, 512, SILL_Z), "mw_trim")
    return [out, P.Prefab(detail=det, ghost=glass), sill, P.ivy((-1120, 512, 420), "-y", 100, 220, "{mw_vine"),
            P.ivy((-1488, 512, 500), "-y", 96, 240, "{ak_ivy"), P.ivy((-1040, 512, 400), "-y", 128, 192, "{mw_vine")]


def _nave_skyline(ns: NegativeSpace) -> list[P.Prefab]:
    """The clerestory on the west wall (three windows of six), the crossing's stub, the slype's roof."""
    out = []
    bay, first = 216, -776
    heights = (90, 176, 176, 210, 96, 176, 176)
    for i, h in enumerate(heights):
        y = first + bay * i
        out.append(block((-1566, max(-832, y - 24), ROOF_Z), (-1538, min(540, y + 24), ROOF_Z + h), "mw_stone"))
    for i in (1, 2, 5):
        y = first + bay * i + bay / 2
        f = P.Frame((-1552, y, ROOF_Z), "+x")
        width = min(168, 2 * (516 - y)) if i == 5 else 168
        out += [P.arch((-1552, y, ROOF_Z), "y", width, 34, 168, 28, "pointed", "mw_stone", "mw_trim", 6),
                block((-1572, y - bay / 2, ROOF_Z + 168), (-1532, min(540, y + bay / 2), ROOF_Z + 178), "mw_trim"),
                P.Prefab(detail=[f.box(-4, 4, -4, 4, 0, 96, "mw_trim")]
                         + [b for t in (-42, 42) for b in pointed(f, t, 34, 72, 7, -4, 4, "mw_trim", 4)])]
    out += [rubble(-1556, y, 30, 4, ROOF_Z) for y in (-640, 0)]
    # The crossing: a pier that still carries the spring of the tower arch over the choir.
    f = P.Frame((-930, 440, 0), "-y")
    out += [slab((-960, 408, ROOF_Z), (-896, 472, 560), "mw_stone"),
            block((-968, 400, 404), (-888, 480, 418), "mw_trim"),
            P.Prefab(detail=arc(f, -230, 418, 204, 232, 6, 58, 7, -18, 18, "mw_stone")
                     + [ngon(-928, 440, 40, 22, 560, 600, "mw_stone", 7, 0, (8, 6))])]
    out += [lean_roof((-960, -520), (-960, 80), "-x", 96, 120), chimney(-900, -300, 150),
            lean_roof((-1536, -800), (-960, -800), "+y", 32, 30)]
    return out


def _slype(ns: NegativeSpace) -> list[P.Prefab]:
    return [
        *(D.dress(ns, r, D.Style(cornice="mw_trim")) for r in ("slype_e", "slype_m")),
        P.statue((-744, -36, 0), "-y", "mage", "mw_column", "mw_trim"), patch(-832, -448, -736, 0, "mw_tile"),
        candle_corbel(-864, -330, "+x", 134), candle_corbel(-704, -180, "-x", 134),
        candle_corbel(-600, -288, "-y", 134),
        P.vault_ribs((-736, -448, 0), (-480, -288, 192), "y", 128, 12, 40, 12, "mw_trim"),
        P.vault_ribs((-864, -448, 0), (-704, 0, 192), "x", 128, 12, 40, 12, "mw_trim"),
        P.crate((-840, -420, 0), 40, P.COVER_CROUCH, "fm_crate"),
    ]


def _cloister(ns: NegativeSpace) -> list[P.Prefab]:
    """Mid: the arcade ring round the garth. The walks are 176 wide under a slate lean-to."""
    g, w = 304, 480
    out = []
    for start, along in (((-g, -g, 0), "+x"), ((-g, g, 0), "+x"), ((-g, -g, 0), "+y"), ((g, -g, 0), "+y")):
        out.append(P.arcade(start, along, 4, 144, 104, 192, 28, 32, "pointed", "mw_stone", "mw_trim"))
    out += [cluster(x, y, 192) for x in (-g, g) for y in (-g, g)]
    # Dwarf walls (crouch cover) with a pair of colonnettes close the end bays; the two middle bays are open.
    for a0, a1 in ((-g + 20, -g + 144), (g - 144, g - 20)):
        for k in (-g, g):
            mid = (a0 + a1) / 2
            out += [P.low_wall((a0, k, 0), (a1, k, 0), P.COVER_CROUCH, 24, "mw_stone", "mw_trim"),
                    P.low_wall((k, a0, 0), (k, a1, 0), P.COVER_CROUCH, 24, "mw_stone", "mw_trim"),
                    P.Prefab(detail=[ngon(*c, 6, 6, 40, 186, "mw_column", 8) for c in ((mid, k), (k, mid))])]
    # The walks' roofs: a boarded ceiling on beams, slate above, hipped at the corners.
    for x0, y0, x1, y1, across in ((-w, -w, w, -g + 16, "y"), (-w, g - 16, w, w, "y"),
                                   (-w, -g + 16, -g + 16, g - 16, "x"), (g - 16, -g + 16, w, g - 16, "x")):
        out += [slab((x0, y0, 192), (x1, y1, 208), {"bottom": "mw_board", "all": "mw_trim"}),
                P.beams((x0, y0, 0), (x1, y1, 192), across, 144, 12, 12, "ak_timber", corbels=False)]
    for a, b, facing in (((-w, 288), (w, 288), "-y"), ((-w, -288), (w, -288), "+y"), ((288, -w), (288, w), "-x"),
                         ((-288, -w), (-288, w), "+x")):
        out.append(lean_roof(a, b, facing, 192, 70, 208))
    # Stone benches and lights along the walks.
    out += [slab((-240, -480, 0), (240, -464, 16), {"top": "mw_trim", "all": "mw_stone"}),
            slab((464, -240, 0), (480, 240, 16), {"top": "mw_trim", "all": "mw_stone"}),
            slab((-480, -200, 0), (-464, 280, 16), {"top": "mw_trim", "all": "mw_stone"})]
    # Encaustic bands across the walks in front of the four ways in, lanterns under the beams.
    out += [patch(x0, y0, x1, y1, "mw_tile") for x0, y0, x1, y1 in (
        (320, -464, 464, -320), (-464, 320, -320, 464), (-464, -448, -320, -288), (320, 320, 464, 480))]
    out += [P.hanging_lantern((x, y, 192), 34, MW, glass="mw_candle") for x, y in (
        (392, -392), (-392, -368), (-392, 392), (392, 400), (0, -392), (0, 392))]
    out += [candle_corbel(x, y, f, 134) for x, y, f in ((-480, 60, "+x"), (480, 40, "-x"), (0, -480, "+y"),
                                                         (100, 480, "-y"))]
    out += [P.plaque((-480, -232, 64), "+x", "A"), P.plaque((480, 280, 64), "-x", "B")]
    return out


def _garth(ns: NegativeSpace) -> list[P.Prefab]:
    """The garth: moss, crossing paths, the lavatorium (landmark) that hides one half from the
    other, an old yew, a tomb, and the hole where the undercroft's vault fell in."""
    return [
        patch(-284, -284, 148, 284, "mw_moss"), patch(148, -148, 284, 284, "mw_moss"),
        patch(-40, -304, 40, 304, "mw_flag", 1), patch(-304, -40, 304, 40, "mw_flag", 1),
        lavatorium(0, 0), yew(-204, 196, 0, 0.74, 2), tomb(-196, -212, "x", 96),
        P.urn((212, 212, 0), "mw_trim", "mw_reeds"), shrub(-244, -110, 1),
        shrub(110, 240, 2), shrub(230, 120, 3),
        # The hole: a kerb of fallen stones on its two open sides.
        P.low_wall((152, -168, 0), (152, -240, 0), P.COVER_CROUCH, 20, "mw_stone", "mw_trim"),
        rubble(236, -140, 26, 5),
    ]


def lavatorium(x: float, y: float) -> P.Prefab:
    """The monks' washing fountain: a basin, a drum with the saints' slabs, a dripping bowl, a figure."""
    out = basin(x, y, 142, P.COVER_CROUCH, 30)
    out.detail += [ngon(x, y, 88, 88, 0, 14, "mw_trim"), *panelled(x, y, 83, 14, 112, "mw_relief").detail,
                   ngon(x, y, 84, 118, 112, 132, "mw_trim"), ngon(x, y, 118, 118, 132, 142, "mw_trim"),
                   ngon(x, y, 106, 106, 142, 143, "mw_moss"), ngon(x, y, 40, 26, 143, 160, "mw_stone")]
    for i in range(8):
        a = math.radians(22.5 + 45 * i)
        out.detail.append(ngon(x + 83 * math.cos(a), y + 83 * math.sin(a), 8, 8, 14, 112, "mw_plaster", 6))
    # Water runs over the bowl's lip on its four diagonals.
    for a in (45, 135, 225, 315):
        cx, cy = round(x + 121 * math.cos(math.radians(a))), round(y + 121 * math.sin(math.radians(a)))
        out.world.append(box((cx - 3, cy - 3, 30), (cx + 3, cy + 3, 132), "*mw_water"))
    return out + P.statue((x, y, 124), "-y", "mage", "mw_column", "mw_trim", scale=1.1)


def bell_tower(x: float, y: float, half: float = 84) -> P.Prefab:
    """The bell tower over the cloister's corner (landmark of the skyline): two stages, a belfry
    with a bell, pinnacles, a slate spire."""
    z0, z1, z2, z3 = ROOF_Z, 470, 596, 702
    h = half
    out = P.Prefab(detail=[box((x - h, y - h, z0), (x + h, y + h, z1), "mw_bigstone"),
                           box((x - h - 6, y - h - 6, z1), (x + h + 6, y + h + 6, z1 + 10), "mw_trim"),
                           box((x - h - 6, y - h - 6, z2), (x + h + 6, y + h + 6, z2 + 10), "mw_trim"),
                           box((x - h + 14, y - h + 14, z1 + 10), (x + h - 14, y + h - 14, z1 + 12), "mw_board")])
    for sx in (-1, 1):
        for sy in (-1, 1):
            cx, cy = x + sx * (h - 10), y + sy * (h - 10)
            out.detail += [box((cx - 10, cy - 10, z1 + 10), (cx + 10, cy + 10, z2), "mw_stone"),
                           ngon(cx, cy, 12, 1, z2 + 10, z2 + 60, "mw_trim", 4, 45)]
    for facing in P.FACINGS:
        dx, dy = P.FACINGS[facing]
        at = (x + dx * (h - 10), y + dy * (h - 10), z1 + 10)
        out += P.arch(at, "y" if dx else "x", 2 * h - 40, 18, z2 - z1 - 10, 20, "pointed", "mw_stone", "mw_trim", 5)
        out += P.hanging((x + dx * h, y + dy * h, z0 + 64), facing, "mw_candle", 96)
    out.detail += [ngon(x, y, 32, 14, z1 + 34, z1 + 80, "vt_brass", 10), ngon(x, y, 5, 5, z1 + 80, z2, "wood_beam1", 6),
                   ngon(x, y, (h - 8) * 1.414, 2, z2 + 10, z3, "mw_slate", 4, 45)]
    return out


def _cloister_skyline(ns: NegativeSpace) -> list[P.Prefab]:
    """What rises over the cloister's walls: the bell tower, the ranges' roofs, chimneys, a yew."""
    return [
        bell_tower(-570, 556), D.dress(ns, "cloister", YARD),
        lean_roof((-480, -480), (-480, 470), "+x", 128, 130), lean_roof((480, -480), (480, 480), "-x", 80, 90),
        lean_roof((-480, -480), (480, -480), "+y", 80, 90),
        shingled(P.gable_roof((-460, 500, ROOF_Z), (540, 668, ROOF_Z + 130), "x", "mw_slate", "mw_bigstone", 20)),
        chimney(-600, -120, 190), chimney(-600, 190, 170), chimney(200, 584, 190), chimney(520, 200, 130),
    ]


def _undercroft(ns: NegativeSpace) -> list[P.Prefab]:
    """The flooded undercroft (the low route): wading water that storm spells electrify, squat
    pillars under vault ribs, a dry ledge along two walls (skill route) and the light of the hole."""
    rise = UC_CEIL + 80
    out = [
        P.Prefab(world=stairs((-128, -704, UC_Z), "-y", 160, 16, 24, 12, "mw_trim")
                 + stairs((656, -48, UC_Z), "+y", 160, 16, 24, 12, "mw_trim")),
        P.water_pool((-208, -760, UC_Z), (432, -16, UC_WATER), "*mw_water"),
        P.water_pool((432, -208, UC_Z), (736, 0, UC_WATER), "*mw_water"),
        skill_step(-208, -600, -144, -80, 56, "-y", UC_Z), skill_step(-208, -80, 432, -16, 56, "-x", UC_Z),
        P.vault_ribs((-208, -992, 0), (-48, -672, 144), "x", 96, 12, 32, 12, "mw_trim"),
        P.vault_ribs((576, 0, 0), (736, 240, 144), "x", 96, 12, 32, 12, "mw_trim"),
        P.vault_ribs((432, -208, 0), (576, -48, UC_CEIL), "y", 72, 12, 40, 12, "mw_trim"),
    ]
    around = [(45 * i, 108 if i % 2 else 92) for i in range(8)]
    for x, y in ((-16, -500), (-16, -230), (312, -500), (344, -290)):
        out += [P.Prefab(detail=[ngon(x, y, 34, 34, UC_Z, UC_Z + 16, "mw_trim"),
                                 ngon(x, y, 24, 24, UC_Z + 16, rise - 166, "mw_column", 8),
                                 ngon(x, y, 24, 36, rise - 166, rise - 150, "mw_trim")]),
                vault(x, y, rise - 156, UC_CEIL, around)]
    # Sarcophagi stand in the water (crouch cover), a heap of the fallen vault under the hole.
    out += [tomb(130, -600, "x", 112, UC_Z), tomb(380, -400, "y", 96, UC_Z),
            P.candles((96, -612, UC_Z + 40), MW), P.candles((368, -440, UC_Z + 40), MW),
            P.candles((-176, -420, UC_Z + 56), MW),
            rubble(120, -170, 30, 1, UC_Z),
            P.hanging((-208, -850, -34), "+x", "mw_relief", 112), candle_corbel(-48, -850, "-x", 24),
            P.hanging((576, 100, -34), "+x", "mw_relief", 112), candle_corbel(736, 100, "-x", 24),
            P.hanging((-208, -640, UC_Z + 60), "+x", "mw_relief", 96), P.urn((-176, -48, UC_Z + 56), "mw_stone"),
            P.stalactites((60, -350, UC_CEIL), "mw_stone", 28, 2),
            P.stalactites((400, -580, UC_CEIL), "mw_stone", 24, 5)]
    out += [vigil_lamp(x, y, f, z) for x, y, f, z in ((432, -330, "-x", -88), (100, -672, "+y", -88),
                                                      (736, -128, "-x", -88), (-208, -330, "+x", -76),
                                                      (150, -16, "-y", -76))]
    return out


def vigil_lamp(x: float, y: float, facing: str, z: float) -> P.Prefab:
    """A blue-green glass lamp in an iron bracket on a wall."""
    f = P.Frame((x, y, z), facing)
    return P.Prefab(detail=[f.box(0, 14, -2, 2, 14, 18, "metal_plate1"), f.box(6, 22, -8, 8, -12, 8, "vt_crystal"),
                            f.box(4, 24, -10, 10, 8, 14, "metal_plate1"),
                            f.box(4, 24, -10, 10, -16, -12, "metal_plate1")],
                    entities=[point_entity("light", f.pt(40, 0, -4), light=210, _color=(176, 224, 206), wait=0.6)])


def _larder(ns: NegativeSpace) -> list[P.Prefab]:
    """The cellarer's larder: smoked eels on hooks, barrels, a cutting table."""
    out = [
        D.dress(ns, "larder", D.Style(cornice="wood_beam1", cornice_size=12, beams="wood_beam1", beam_every=128)),
        P.table((900, -800, 0), "+x", 96, 44, "ak_planks", "wood_beam1"),
        P.barrels((768, -344, 0), 3, sides="fm_barrel"),
        P.crate_stack((848, -600, 0), "tall", "fm_crate"), P.barrel((950, -520, 0), 16, "fm_barrel"),
        P.bookshelf((976, -690, 0), "-x", 128, 112, books="ak_rack", frame="wood_beam1"),
        P.hanging_lantern((856, -470, 192), 40, MW, glass="mw_candle"),
        P.hanging_lantern((620, -752, 176), 32, MW, glass="mw_candle"),
        P.cobweb((976, -832, 176), "-x", 48),
    ]
    out += [P.chain((x, y, 192), 34) for x, y in ((800, -700), (800, -640), (920, -420), (800, -440))]
    out += [P.Prefab(detail=[ngon(x, y, 9, 4, 128, 148, "ak_rooftile", 7), ngon(x, y, 4, 2, 148, 160, "plaster1", 5)])
            for x, y in ((800, -700), (920, -420))]
    out += [P.Prefab(detail=[ngon(x + k, y, 1, 3, 126, 160, "fm_slate", 5) for k in (-5, 1, 7)])
            for x, y in ((800, -640), (800, -440))]
    return out


def boardwalk(x0: float, y0: float, x1: float, y1: float, along: str) -> P.Prefab:
    """A plank walk 8 above the mud: planks across the way on two bearers, a post at each corner."""
    out = P.Prefab(world=[box((x0, y0, 0), (x1, y1, 8), {"top": "fm_deck", "all": "wood_beam1"})])
    ends = [(x, y) for x in (x0 - 4, x1 + 4) for y in (y0 + 16, y1 - 16)] if along == "y" else \
        [(x, y) for x in (x0 + 16, x1 - 16) for y in (y0 - 4, y1 + 4)]
    out.ghost += [ngon(x, y, 5, 5, 0, 26, "wood_beam1", 6) for x, y in ends]
    return out


def marsh_rail(y0: float, y1: float, x: float = 1448) -> P.Prefab:
    """A post-and-rope railing along the water (crouch cover height) with a clip wall behind it."""
    return P.fence((x, y0, 0), (x, y1, 0), P.COVER_CROUCH, "wood_beam1", 96) + \
        P.Prefab(world=[box((1456, y0, 0), (1464, y1, 512), "clip")])


def net_rack(x: float, y: float, along: str, length: float = 128) -> P.Prefab:
    """Nets drying on poles (96): they screen, they do not stop a bolt."""
    f = P.Frame((x, y, 0), "+x" if along == "x" else "+y")
    hl = length / 2
    return P.Prefab(detail=[*(ngon(*f.pt(s, 0)[:2], 5, 4, 0, 104, "wood_beam1", 6) for s in (-hl, hl)),
                            f.box(-hl - 8, hl + 8, -3, 3, 92, 98, "wood_beam1")],
                    ghost=[f.box(-hl, hl, -1, 1, 14, 92, "{fm_net")])


def _marsh_south(ns: NegativeSpace) -> list[P.Prefab]:
    """The marsh walk: planks over mud between the abbey's buttressed wall and the open water."""
    out = [
        D.dress(ns, "marsh_s", YARD), boardwalk(1256, -1120, 1368, -640, "y"), boardwalk(1104, -752, 1256, -640, "x"),
        boardwalk(1104, -640, 1216, -32, "y"), turf(1050, -820, 60, 330, "mw_reeds", 1),
        turf(1450, -440, 110, 230, "mw_reeds", 2), turf(1450, -900, 74, 240, "mw_moss", 3),
        turf(1060, -300, 40, 160, "mw_moss", 4),
        tufts(((1080, -1060), (1230, -1010), (1400, -820), (1420, -500), (1350, -250), (1070, -420), (1290, -200),
               (1240, -480), (1430, -1000), (1080, -700))),
        marsh_rail(-1120, -160), punt(1172, -920, 0, "y", 208), dead_tree(1408, -640, 0, 330, 1),
        fragment(1320, -560, "x", 128, 2), turf(1320, -560, 86, 44, "mw_moss", 7), rubble(1380, -330, 36, 4),
        P.crate_stack((1080, -200, 0), "low", "fm_crate"), P.barrel((1424, -1080, 0), 16, "fm_barrel"),
        P.ivy((1040, -620, 280), "+x", 256, 192, "{mw_vine"), P.ivy((1040, -160, 280), "+x", 192, 128, "{ak_ivy"),
        P.ivy((1160, -1120, 280), "+y", 128, 160, "{mw_vine"), P.hanging((1040, -560, 108), "+x", "mw_relief", 112),
        lean_roof((1040, -1120), (1040, -32), "+x", 80, 96), chimney(976, -640, 170), chimney(976, -220, 140),
        lean_roof((1040, -32), (1476, -32), "-y", 96, 110, gable="fm_timber"),
    ]
    out += [P.buttress((1040, y, 0), "+x", 48, 256, 36, "mw_stone") for y in (-1000, -720, -260)]
    out += [P.hanging((1040, y, 120), "+x", "mw_candle", 96) for y in (-860, -200)]
    return [*out, weatherboard(-36, -32, 1040, 1456, (1072, 1248)), *_jetty()]


def weatherboard(y0: float, y1: float, x0: float, x1: float, door: tuple[float, float]) -> P.Prefab:
    """The boathouse's end wall toward a yard: upright boards, corner posts, a beam over the door."""
    d0, d1 = door
    out = P.Prefab(detail=[box((a, y0, z), (b, y1, ROOF_Z), "fm_timber")
                           for a, b, z in ((x0, d0, 0), (d0, d1, 176), (d1, x1, 0))])
    out.detail += [box((x - 6, y0 - 2, 0), (x + 6, y1 + 2, ROOF_Z), "ak_timber")
                   for x in (x0 + 6, d0 - 6, d1 + 6, x1 - 6)]
    out.detail.append(box((x0, y0 - 3, 176), (x1, y1 + 3, 190), "ak_timber"))
    return out


def _jetty() -> list[P.Prefab]:
    """The broken jetty (the map's strafe jump, P23): two planked ends 220 apart outside the
    boathouse; who falls wades back to the steps on the south end."""
    x0, x1, lip, far = 1456, 1632, 2, 222
    plank = {"top": "fm_deck", "all": "wood_beam1"}
    out = [
        slab((x0, -160, MERE_Z), (1576, lip, 0), plank), slab((1576, -160, MERE_Z), (x1, -70, 0), plank),
        slab((1576, -70, MERE_Z), (x1, -46, -14), plank), slab((1576, -46, MERE_Z), (x1, -22, -28), plank),
        slab((1576, -22, MERE_Z), (x1, far, JETTY_Z), "mw_mud"),
        slab((1472, lip, MERE_Z), (1576, far, JETTY_Z), "mw_mud"),
        slab((x0, far, MERE_Z), (x1, 352, 0), plank), P.skill_gap((1524, lip, 0), "+y", far - lip, 104, body="fm_deck"),
        P.fence((1464, -152, 0), (x1, -152, 0), P.COVER_CROUCH, "wood_beam1"),
        P.fence((x1 - 6, -152, 0), (x1 - 6, -70, 0), P.COVER_CROUCH, "wood_beam1"),
        P.fence((1464, 344, 0), (x1, 344, 0), P.COVER_CROUCH, "wood_beam1"),
        P.fence((x1 - 6, 226, 0), (x1 - 6, 344, 0), P.COVER_CROUCH, "wood_beam1"),
        P.Prefab(world=[box((x0, -168, 0), (x1 + 8, -160, 512), "clip"),
                        box((x1, -160, -64), (x1 + 8, 360, 512), "clip"),
                        box((x0, 352, 0), (x1 + 8, 360, 512), "clip")]),
        # The boathouse's side to the water: boards, posts, a shuttered light, the roof over it.
        block((1456, -36, -40), (1478, 260, ROOF_Z), "fm_timber"), P.hanging((1478, 112, 110), "+x", "mw_candle", 88),
        shingled(P.Prefab(detail=[P.Frame((1472, -32, ROOF_Z - 16), "+x").prism_t(
            [(26, 0), (26, 8), (-8, 60), (-8, 0)], 0, 288, {"slope": "fm_shingle",
                                                            "all": "fm_timber"})]), "fm_shingle"),
        P.barrel((1616, 300, 0), 16, "fm_barrel"), P.lamp_post((1610, -130, 0), 150, MW, glass="mw_candle"),
    ]
    out.append(P.Prefab(detail=[ngon(x, y, 7, 6, JETTY_Z, z, "wood_beam1", 6) for x, y, z in
                                ((1484, 40, 6), (1560, 96, -4), (1500, 160, 10), (1556, 196, -2))]))
    return out


def _boathouse(ns: NegativeSpace) -> list[P.Prefab]:
    """The boathouse: a punt slung under the rafters, oars, nets and floats."""
    out = [
        D.dress(ns, "boathouse", D.Style(beams="fm_timber", beam_every=112, beam_size=16)),
        punt(1256, 112, 126, "x", 240, 72), P.chain((1190, 112, 192), 30), P.chain((1330, 112, 192), 30),
        P.crate_stack((1108, 180, 0), "tall", "fm_crate"), P.barrels((1404, 40, 0), 3, sides="fm_barrel"),
        net_rack(1150, 214, "x", 96), P.hanging_lantern((1392, 150, 192), 40, MW, glass="mw_candle"),
        P.hanging_lantern((1110, 60, 192), 40, MW, glass="mw_candle"),
        P.hanging_lantern((1404, 60, 192), 40, MW, glass="mw_candle"),
        P.hanging_lantern((1190, 180, 192), 40, MW, glass="mw_candle"),
        P.hanging((1072, 60, 60), "+x", "fm_chart", 64),
    ]
    out.append(P.Prefab(ghost=[ngon(1300 + 22 * i, 6, 3, 2, 0, 150, "wood_plank1", 5, 0, (8 - 5 * i, -3))
                               for i in range(3)]))
    for name, z in (("boat_s", 176), ("boat_n", 176)):
        a = ns.get(name)
        y = a.mins[1] if name == "boat_s" else a.maxs[1]
        out.append(P.door_frame(((a.mins[0] + a.maxs[0]) / 2, y, 0), "x", a.maxs[0] - a.mins[0], z, 8, "fm_timber"))
    return out


def _marsh_north(ns: NegativeSpace) -> list[P.Prefab]:
    """The marsh under the scriptorium's windows: the walk turns to its east door."""
    out = [
        D.dress(ns, "marsh_n", YARD), boardwalk(1288, 256, 1400, 1000, "y"), boardwalk(1040, 1000, 1400, 1112, "x"),
        turf(1060, 680, 90, 260, "mw_reeds", 1), turf(1456, 800, 60, 380, "mw_moss", 2),
        turf(1200, 330, 80, 60, "mw_moss", 3), turf(1230, 760, 60, 130, "ak_grass", 4), marsh_rail(352, 1184),
        tufts(((1080, 520), (1240, 500), (1220, 760), (1420, 460), (1430, 980), (1070, 930), (1130, 330), (1260, 900),
               (1420, 1140), (1210, 1170))),
        fragment(1190, 640, "x", 128, 3), turf(1190, 640, 90, 46, "mw_moss", 7), punt(1128, 860, 0, "x", 160, 72),
        net_rack(1232, 420, "y", 112), dead_tree(1090, 548, 0, 340, 3),
        P.crate_stack((1416, 720, 0), "low", "fm_crate"), rubble(1180, 1150, 32, 2),
        P.plaque((1040, 936, 64), "+x", "B"),
        P.ivy((1040, 660, 280), "+x", 256, 192, "{mw_vine"), P.ivy((1300, 1184, 280), "-y", 256, 160, "{mw_vine"),
        P.ivy((1120, 256, 280), "+y", 128, 128, "{ak_ivy"), P.barrels((1080, 1160, 0), 2, sides="fm_barrel"),
        lean_roof((1040, 256), (1040, 1184), "+x", 80, 110), chimney(980, 420, 170), chimney(980, 1100, 180),
        lean_roof((1040, 256), (1476, 256), "+y", 60, 70, gable="fm_timber"),
        lean_roof((1040, 1184), (1456, 1184), "-y", 80, 60),
    ]
    out += [P.hanging((1040, y, 128), "+x", "mw_glass", 128) for y in (560, 740, 850)]
    out += [P.buttress((1040, y, 0), "+x", 40, 256, 32, "mw_stone") for y in (650, 795)]
    out.append(weatherboard(256, 260, 1040, 1456, (1264, 1424)))
    return out


def _mere(ns: NegativeSpace) -> list[P.Prefab]:
    """The marsh beyond the railings: water, reeds, drowned trees, a sunk punt, a ruined arch, and
    a wooded bank that hides where the water ends."""
    out = [P.water_pool((x0, y0, MERE_Z), (x1, y1, MERE_TOP), "*mw_water") for x0, y0, x1, y1 in (
        (1456, -1728, 1968, -1184), (1456, -1120, FAR_X, -32), (1472, -32, 1888, 256), (1456, 256, FAR_X, 1184))]
    out.append(P.Prefab(world=[box((1456, -1728, 0), (1464, -1184, 512), "clip")]))
    out.append(P.fence((1448, -1728, 0), (1448, -1184, 0), P.COVER_CROUCH, "metal_plate1", 64))
    for i in range(46):
        y = -1700 + 63 * i
        if not -190 < y < 380 and not -1210 < y < -1100:
            out.append(reeds(1500 + (i * 97) % 420, y, MERE_TOP - 10, i, 7))
    # The bank: low mounds, a yew on every third.
    shore = [(FAR_X - 40 + 24 * (i % 3), y) for i, y in enumerate((*range(-1080, -40, 106), *range(300, 1180, 106)))]
    shore += [(1862, y) for y in (10, 112, 220)] + [(1938, y) for y in range(-1680, -1200, 106)]
    shore += [(1560 + 116 * i, y) for i in range(6) for y in (1190, -1114)]
    shore += [(1560 + 116 * i, y) for i in range(4) for y in (-1734, -1190)]
    shore += [(1950 + 90 * i, y) for i in range(3) for y in (-38, 262)]
    for i, (x, y) in enumerate(shore):
        high = 46 + (i * 29) % 44
        out.append(P.Prefab(detail=[ngon(x, y, 120, 46, MERE_TOP - 8, high,
                                         ("mw_reeds", "ak_grass", "mw_moss")[i % 3], 7, 31 * i)]))
        if i % 3 == 1 and x > 1700:
            out.append(yew(x - 30, y, high - 20, 0.8 + 0.2 * (i % 2), i, 8))
    out += [dead_tree(x, y, MERE_Z, h, s, "wood_beam1") for x, y, h, s in (
        (1640, -1560, 380, 0), (1700, -900, 420, 2), (1560, -420, 340, 5), (1690, 520, 420, 3), (1600, 930, 360, 6),
        (1780, 90, 380, 1), (1850, -1300, 420, 4))]
    out += [punt(1590, -700, MERE_TOP - 22, "y", 200),
            P.arch((1700, 720, MERE_Z), "y", 128, 150, 262, 36, "pointed", "mw_ruin", "mw_trim"),
            P.arch((1790, -560, MERE_Z), "y", 128, 150, 262, 36, "pointed", "mw_ruin", "mw_trim")]
    out += [block((x - 18, y0, MERE_Z), (x + 18, y1, top), "mw_ruin") for x, y0, y1, top in (
        (1700, 610, 656, 150), (1700, 784, 836, 230), (1790, -676, -624, 210), (1790, -496, -440, 120))]
    return out


def _parlour(ns: NegativeSpace) -> list[P.Prefab]:
    """The parlour: the hub under the scriptorium; its window opens on the marsh (skill route)."""
    sill = {"top": "mw_trim", "all": P.SKILL_TRIM}
    return [
        D.dress(ns, "parlour", HALL), P.statue((864, 544, 0), "-y", "mage", "mw_column", "mw_trim"),
        P.vault_ribs((544, 240, 0), (896, 576, 208), "x", 112, 14, 64, 14, "mw_plaster"),
        block((890, 300, 46), (896, 468, 56), sill), block((1040, 300, 46), (1046, 468, 56), sill),
        P.column_square((968, 304), 20, 56, 192, "mw_stone", "mw_trim"),
        P.column_square((968, 464), 20, 56, 192, "mw_stone", "mw_trim"),
        P.low_wall((744, 248, 0), (744, 312, 0), P.COVER_CROUCH, 16, "mw_stone", "mw_trim"),
        P.bench((840, 256, 0), "+y", 96, True, "ak_planks"), P.crate((580, 540, 0), 40, P.COVER_CROUCH, "fm_crate"),
        P.plaque((600, 576, 64), "-y", "B"),
        P.hanging_lantern((720, 420, 208), 48, MW, LAMP, glass="vt_crystal"), candle_corbel(544, 280, "+x"),
    ]


def lectern_dais(x: float, y: float) -> P.Prefab:
    """The reader's dais (landmark of Nexus B): one step, a carved lectern with an open book."""
    f = P.Frame((x, y, 16), "-y")
    out = slab((x - 104, y, 0), (x + 104, y + 72, 16), {"top": "vt_carpet", "all": "mw_trim"})
    out.detail += [ngon(x, y + 34, 26, 26, 16, 24, "mw_trim"), ngon(x, y + 34, 12, 12, 24, 56, "mw_column"),
                   f.prism_t([(-46, 50), (-18, 40), (-18, 46), (-46, 56)], -26, 26, "ak_timber"),
                   f.prism_t([(-43, 55), (-21, 47), (-21, 50), (-43, 58)], -20, 20, "plaster1")]
    for k in (-88, 88):
        out.detail += [ngon(x + k, y + 40, 10, 10, 16, 22, "metal_plate1"),
                       ngon(x + k, y + 40, 3, 3, 22, 96, "metal_plate1", 6),
                       ngon(x + k, y + 40, 4, 12, 90, 96, "metal_plate1")]
        out += P.candles((x + k, y + 40, 96), MW, LAMP)
    return out


def _scriptorium(ns: NegativeSpace) -> list[P.Prefab]:
    """Nexus B: the scriptorium. Free-standing presses cut it into three aisles; cool light."""
    out = [
        D.dress(ns, "scriptorium", D.Style("mw_trim", 16, "mw_column", "mw_trim", 256, 32, "ak_timber", 192, 20)),
        lectern_dais(592, 1144),
        shelf(352, 1128, "y", 176), shelf(400, 800, "y", 160, 112), shelf(808, 840, "y", 176, 112),
        skill_step(780, 700, 836, 748, 56, "-x"),
        desk(560, 760, "+y"), desk(688, 1040, "+x"), desk(480, 1000, "-x"),
        P.floor_inlay((592, 1096, 0), "vt_rug", 72), P.floor_inlay((260, 760, 0), "vt_rug", 96, "+x"),
        P.bookshelf((192, 800, 0), "+x", 192, 144, frame="vt_panel"),
        P.bookshelf((420, 640, 0), "+y", 224, 144, frame="vt_panel"),
        P.bookshelf((928, 800, 0), "-x", 192, 144, frame="vt_panel"), P.urn((896, 1184, 0), "mw_stone", "mw_reeds"),
        P.hanging((592, 1216, 112), "-y", "mw_tapestry", 144), P.ivy((880, 1216, 256), "-y", 96, 96, "{mw_vine"),
        P.plaque((620, 640, 64), "+y", "B"),
        P.table((880, 900, 0), "+y", 64, 40), P.candles((880, 900, 40), MW, LAMP),
    ]
    out += [P.hanging((x, 1216, 118), "-y", "mw_glass", 128) for x in (272, 432, 752)]
    out += [P.hanging((x, 640, 160), "+y", "mw_candle", 96) for x in (560, 860)]
    out += [P.hanging_lantern((x, y, 272), 72, MW, LAMP, glass="vt_crystal")
            for x, y in ((448, 832), (736, 832), (448, 1040), (736, 1040), (262, 1130), (256, 720))]
    return out


def _refectory(ns: NegativeSpace) -> list[P.Prefab]:
    """The refectory (Warden start): long tables, the reader's pulpit, tapestries."""
    return [
        D.dress(ns, "refectory", D.Style("mw_trim", 16, "mw_column", "mw_trim", 256, 32)),
        P.table((-1340, 1320, 0), "+y", 256, 48, "ak_planks", "ak_timber"), P.bench((-1300, 1320, 0), "+x", 224),
        P.table((-1056, 1484, 0), "+x", 320, 40, "ak_planks", "ak_timber"), P.candles((-1140, 1484, 40), MW),
        P.candles((-980, 1484, 40), MW), P.candles((-1340, 1260, 40), MW),
        P.barrels((-764, 1480, 0), 2, sides="fm_barrel"),
        # The reader's pulpit on a corbelled foot in the corner by the door.
        P.Prefab(detail=[ngon(-776, 1152, 14, 30, 60, 90, "mw_stone"), ngon(-776, 1152, 34, 34, 90, 128, "vt_panel"),
                         ngon(-776, 1152, 38, 38, 128, 134, "mw_trim"), ngon(-776, 1152, 12, 12, 0, 60, "mw_column")]),
        pictures(ns, "refectory", ("mw_candle",), 64, 104, 104, 160, "+y"),
        P.bench((-1000, 1140, 0), "+y", 192, True, "ak_planks"),
        P.hanging((-1000, 1120, 80), "+y", "mw_tapestry", 128), P.banner((-1376, 1200, 120), "+x", "wardens"),
        P.banner((-1376, 1440, 120), "+x", "wardens"), P.banner((-736, 1424, 120), "-x", "wardens"),
        P.weapon_rack((-860, 1120, 0), "+y"), P.chandelier((-1216, 1312, 240), 64, 44, MW),
        P.chandelier((-896, 1312, 240), 64, 44, MW),
    ]


def _vestry(ns: NegativeSpace) -> list[P.Prefab]:
    return [
        D.dress(ns, "vestry", TIMBERED), P.floor_inlay((-1210, 800, 0), "vt_rug", 112),
        P.bookshelf((-1376, 860, 0), "+x", 128, 112, books="vt_panel", frame="ak_timber"),
        P.bookshelf((-1300, 640, 0), "+y", 112, 112, books="vt_panel", frame="ak_timber"),
        P.statue((-1344, 744, 0), "+x", "mage", "mw_column", "mw_trim"),
        P.hanging((-1110, 960, 80), "-y", "mw_tapestry", 112),
        P.chandelier((-1210, 800, 208), 48, 32, MW), P.bench((-1060, 890, 0), "-x", 96, False, "ak_planks"),
        candle_corbel(-1040, 672, "-x", 124),
    ]


def hearth_block(x: float, y: float) -> P.Prefab:
    """The warming house's great chimney (landmark): a fire on two sides, its breast up to the ceiling."""
    x0, x1, y0, y1 = x - 64, x + 64, y - 64, y + 64
    out = P.Prefab(world=[box((x0, y0, 0), (x1, y0 + 20, 240), "mw_bigstone"),
                          box((x0, y1 - 20, 0), (x1, y1, 240), "mw_bigstone"),
                          box((x - 14, y0 + 20, 0), (x + 14, y1 - 20, 240), "mw_bigstone"),
                          box((x0, y0 + 20, 60), (x - 14, y1 - 20, 240), "mw_bigstone"),
                          box((x + 14, y0 + 20, 60), (x1, y1 - 20, 240), "mw_bigstone")])
    out.detail += [box((x0 - 10, y0 - 10, 92), (x1 + 10, y1 + 10, 102), "mw_trim"),
                   box((x0 - 4, y0 - 4, 228), (x1 + 4, y1 + 4, 240), "mw_trim")]
    for facing in ("+x", "-x"):
        f = P.Frame((x, y, 0), facing)
        out.detail += [f.box(16, 60, -42, 42, 0, 12, "ef_ember"), f.box(24, 36, -36, 36, 12, 22, "wood_beam1"),
                       f.box(44, 54, -32, 38, 12, 20, "wood_beam1"), f.box(60, 64, -44, 44, 0, 6, "mw_trim")]
        out.entities += [point_entity("light", f.pt(88, 0, 40), light=260, _color=(255, 150, 70), wait=0.7, style=1),
                         point_entity("env_sprite", f.pt(44, 0, 30), model="sprites/ember", scale=0.5, framerate=10,
                                      rendercolor=(255, 180, 110)),
                         point_entity("env_glow", f.pt(50, 0, 26), model="sprites/glow_soft",
                                      rendercolor=(255, 150, 80), scale=0.7, renderamt=190)]
        out += P.hanging(f.pt(64, 0, 110), facing, "mw_relief", 104)
    out.entities.append(point_entity("ambient_sound", (x, y - 72, 40), noise="world/fire_loop", volume=0.6, radius=384))
    return out


def _warming_house(ns: NegativeSpace) -> list[P.Prefab]:
    return [
        D.dress(ns, "warming", D.Style(cornice="wood_beam1", cornice_size=12, beams="ak_timber", beam_every=184)),
        hearth_block(-480, 960), P.bench((-620, 960, 0), "+x", 160, True, "ak_planks"),
        P.bench((-316, 940, 0), "-x", 160, True, "ak_planks"),
        P.table((-480, 1344, 0), "+x", 128, 44, "ak_planks", "wood_beam1"), P.candles((-510, 1344, 40), MW),
        P.chain((-600, 700, 240), 90, "cauldron"), P.barrels((-644, 1080, 0), 2, sides="fm_barrel"),
        P.crate((-320, 1344, 0), 40, P.COVER_CROUCH, "fm_crate"), P.hanging((-600, 640, 108), "+y", "mw_relief", 112),
        pictures(ns, "warming", ("mw_tapestry", "mw_candle"), 64, 104, 104, 224, "+y"),
        P.hanging_lantern((-480, 1200, 240), 64, MW, glass="mw_candle"),
        P.hanging_lantern((-480, 760, 240), 64, MW, glass="mw_candle"),
        P.plaque((-288, 1060, 64), "-x", "B"),
    ]


def _library(ns: NegativeSpace) -> list[P.Prefab]:
    return [
        D.dress(ns, "library", D.Style("mw_trim", 12)), P.bookshelf((-48, 1248, 0), "-y", 256, 128, frame="vt_panel"),
        P.vault_ribs((-288, 1088, 0), (192, 1248, 192), "y", 120, 12, 36, 12, "mw_trim"),
        P.hanging((-160, 1088, 72), "+y", "mw_candle", 96), P.hanging((64, 1088, 72), "+y", "mw_candle", 96),
        P.floor_inlay((-48, 1160, 0), "vt_rug", 64, "+x"),
        P.hanging_lantern((-48, 1160, 192), 36, MW, LAMP, glass="vt_crystal"),
        candle_corbel(-240, 1088, "+y", 124),
    ]


def _lights(m: MapFile, ns: NegativeSpace) -> None:
    """An even fill in every roofed room (the lamps only colour it), the site lights, the marsh's sounds."""
    cool, warm, green, grey = (190, 214, 218), (255, 238, 214), (186, 218, 208), (232, 236, 226)
    tones = {"scriptorium": (cool, 1), "parlour": (cool, 1), "uc_hall": (green, 0.8), "uc_e": (green, 0.9),
             "uc_s": (green, 1.3), "uc_n": (cool, 1), "refectory": (warm, 0.92), "warming": (warm, 1),
             "vestry": (warm, 1.1), "infirmary": (warm, 1), "sacristy": (warm, 1), "larder": (warm, 1.5),
             "chapter": ((255, 246, 228), 1.32), "sac_n": (grey, 1.1), "vest_e": (warm, 1.4), "lych": (grey, 0.4),
             "boathouse": (warm, 0.8), "boat_s": (warm, 0.4), "lard_e": (warm, 0.6),
             "ch_n": (grey, 0.9), "slype_m": (grey, 1.15)}
    for a in ns.air:
        if not a.sky and not a.name.startswith(("mere_", "uc_hole", "boat_n")):
            tone, gain = tones.get(a.name, (grey, 1))
            L.fill_lights(m, a.mins, a.maxs, replace(MW, fill=L.Fixture(round(MW.fill.value * gain), MW.fill.wait)),
                          tone)
    # Roofed or narrow parts of the open yards: the sky's light hardly reaches their floor.
    L.fill_lights(m, (-832, -1056, 0), (-544, -512, 260), MW, (216, 232, 214))
    L.fill_lights(m, (-1536, -800, 0), (-960, -260, 260), replace(MW, fill=L.Fixture(190, 0.5)), (240, 236, 214))
    for x0, y0, x1, y1 in ((-480, -480, 480, -304), (-480, 304, 480, 480), (-480, -304, -304, 304),
                           (304, -304, 480, 304)):
        L.fill_lights(m, (x0, y0, 0), (x1, y1, 192), MW, (232, 236, 220))
    L.site_light(m, A_CENTRE, "A", MW)
    L.site_light(m, B_CENTRE, "B", MW)
    m.add(point_entity("light", (224, -224, -20), light=210, _color=(222, 228, 214), wait=0.5))
    for x, y, z, noise, volume, radius in (
            (1560, -640, 40, "world/marsh_loop", 0.7, 1100), (1560, 700, 40, "world/marsh_loop", 0.7, 1000),
            (1500, -1450, 40, "world/marsh_loop", 0.6, 900), (0, 0, 60, "world/water_loop", 0.6, 520),
            (120, -340, -140, "world/water_loop", 0.5, 640), (-1264, 480, 300, "world/wind_loop", 0.45, 900)):
        m.add(point_entity("ambient_sound", (x, y, z), noise=noise, volume=volume, radius=radius))
