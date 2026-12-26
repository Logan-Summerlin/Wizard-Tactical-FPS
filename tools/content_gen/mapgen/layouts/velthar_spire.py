"""Spire of Vel'Thar, a mage academy tower at night (`sky_stars` outside the windows), all indoors and vertical: labs
at -128, the students' floor at 0, the masters' at +96, the gallery and the observatory at +176.

The A lane climbs the grand stair to the observatory; the B lane follows the runes in the floor down to the labs; mid is
the library, two aisles round the drum of the orrery with a ring gallery above. Everything that stands on a floor is in
COVER or PIERS, with the reason it stands there."""

import math
from dataclasses import replace
from typing import Sequence

from .. import dressing as D, lighting as L, prefabs as P
from ..brushes import box, extrude, prism, stairs
from ..geometry import Brush, TexSpec, Vec3, v_centroid, v_cross, v_dot, v_norm, v_sub
from ..mapfile import MapFile, point_entity
from ..negspace import NegativeSpace, Walls
from ..prefabs.base import segment_frame, solid_between
from ..prefabs.signs import align_front

NAME = "velthar_spire"
TITLE = "Spire of Vel'Thar"
SKY = "sky_stars"
RECIPE = replace(L.INDOOR, minlight=74, fixtures={"torch": L.Fixture(174, 0.73), "great_torch": L.Fixture(194, 0.68),
                                              "chandelier": L.Fixture(194, 0.58), "site": L.Fixture(140, 0.7)})

# Floor heights: labs, the students' floor, the masters' floor, gallery and observatory.
Z_LAB, Z_MASTER, Z_OBS = -128, 96, 176
SKY_Z = 640
GAL_SLAB = 16

ENV_MINS = (-1632, -1888, -256)
ENV_MAXS = (1696, 1632, 704)

# Moonlight that agrees with sky_stars' large moon (azimuth 35, 40 up).
MOON = {"angle": 215, "pitch": -40, "_light": 330, "_color": (170, 190, 255), "_ambient": 90,
        "_ambient_color": (90, 90, 160)}

# Light colours.
SUNNY = (255, 226, 190)      # rooms lit by fire
NIGHT = (196, 208, 255)      # rooms lit by the moon
VIOLET = (216, 198, 255)     # rooms lit by runes
MOONBEAM = (170, 190, 255)

# Materials.
MARBLE, BRASS, COLUMN = "vt_marble", "vt_brass", "vt_column"
BOOKS, OAK, PANEL = "vt_books", "wood_beam1", "vt_panel"
IRON, AMBER = "metal_plate1", "mw_candle"
BRASS_STRIP = 16  # where the brass texture has a clear strip, in texels from its top
BASE, FRIEZE, RUNES = ("vt_base", 64), ("vt_frieze", 64), ("vt_rune", 32)
SKIN = P.Skin("vt_cover_hi", "vt_cover_lo", MARBLE, COLUMN)

# Room themes: (floor, walls, ceiling).
CRYPT = ("vt_hex", Walls("vt_ashlar", BASE, FRIEZE), "vt_coffer")
DORM = ("vt_parquet", Walls("vt_damask", BASE), "wood_plank1")
PANELLED = ("vt_herring", Walls(PANEL, BASE), "vt_plaster")
AUDITORIUM = ("vt_parquet", Walls("vt_plaster", BASE, FRIEZE), "vt_coffer")
RUNIC = ("fm_slate", Walls("vt_sigil", BASE, RUNES), "vt_plaster")
SIGIL = ("fm_slate", Walls("vt_damask", BASE, RUNES), "vt_stars")
ROTUNDA = (MARBLE, Walls("vt_ashlar", BASE, FRIEZE), "vt_coffer")
STACKS = ("vt_herring", Walls(BOOKS, BASE), "vt_plaster")
STUDY = ("vt_herring", Walls(PANEL, BASE), "ak_coffer")
# The library's lower walls are its shelves, up to the gallery.
LIBRARY = ("vt_herring", Walls("vt_damask", (BOOKS, 160), FRIEZE), "vt_coffer")
STAIR = (MARBLE, Walls("vt_ashlar", BASE, FRIEZE), "vt_coffer")
STARS = ("vt_carpet", Walls("vt_damask", BASE), "vt_stars")
DOME = ("vt_hex", Walls("vt_ashlar", BASE, FRIEZE), "vt_stars")
MASTERS = ("vt_checker", Walls(PANEL, BASE, FRIEZE), "vt_coffer")
COUNCIL = ("vt_parquet", Walls("vt_damask", BASE, FRIEZE), "ak_coffer")
PASSAGE = ("vt_carpet", Walls("vt_plaster", BASE), "vt_coffer")
PORCH = ("vt_carpet", Walls("vt_plaster", BASE), "vt_stars")
PORTRAITS = ("vt_carpet", Walls("vt_damask", BASE), "vt_plaster")
HERBS = ("ak_flagstone", Walls("vt_plaster", BASE), "mw_coffer")
LABS = ("vt_checker", Walls("vt_plaster", BASE, RUNES), "vt_plaster")
CELLAR = ("vt_hex", Walls("vt_ashlar", BASE, RUNES), "vt_plaster")
STORES = ("mw_board", Walls("vt_ashlar", BASE), "wood_plank1")
DOOR = (MARBLE, MARBLE, MARBLE)
HEARTH = ("ef_ember", "ef_brick", "ef_brick")

# name, mins, maxs, theme, sky. A box listed first owns an overlap.
AIR = [
    # Covenant: the portal crypt, its two exits, the dormitory ------------------------------------
    ("portal", (-288, -1712, 0), (416, -1392, 256), CRYPT, False),
    ("portal_w", (-352, -1680, 0), (-288, -1520, 176), DOOR, False),
    ("portal_e", (416, -1584, 0), (480, -1424, 176), DOOR, False),
    ("dorm", (-1280, -1760, 0), (-352, -1184, 256), DORM, False),
    ("dorm_n", (-1280, -1184, 0), (-1120, -1120, 176), DOOR, False),
    ("cloaks", (480, -1664, 0), (672, -800, 224), PANELLED, False),
    # B lane: the lecture hall, the rune corridor ---------------------------------------------------
    ("lecture_w", (672, -1216, 0), (736, -1056, 176), DOOR, False),
    ("lecture", (736, -1696, 0), (1248, -1024, 288), AUDITORIUM, False),
    ("lecture_e", (1248, -1632, 0), (1312, -1472, 176), DOOR, False),
    ("rune_top", (1312, -1696, 0), (1600, -1440, 208), RUNIC, False),
    ("rune_stair", (1408, -1440, Z_LAB), (1600, -1216, 176), RUNIC, False),
    ("rune_s", (1408, -1216, Z_LAB), (1600, -960, 80), RUNIC, False),
    ("sigil", (1184, -960, Z_LAB), (1600, -608, 112), SIGIL, False),
    ("rune_n", (1184, -608, Z_LAB), (1376, -304, 64), RUNIC, False),
    ("labs", (832, -304, Z_LAB), (1600, 528, 128), LABS, False),
    # The Covenant's half of mid --------------------------------------------------------------------
    ("nook_s", (-656, -1184, 0), (-496, -1120, 176), DOOR, False),
    ("nook", (-736, -1120, 0), (-416, -768, 208), STUDY, False),
    ("nook_w", (-1120, -1024, 0), (-736, -864, 176), PASSAGE, False),
    ("nook_fire", (-656, -768, 40), (-496, -712, 168), HEARTH, False),
    ("rot_w", (-416, -976, 0), (-352, -816, 176), DOOR, False),
    ("rotunda", (-352, -1120, 0), (352, -640, 336), ROTUNDA, False),
    ("rot_dome", (-160, -1040, 336), (160, -720, 432), SIGIL, False),
    ("rot_e", (352, -976, 0), (480, -816, 176), DOOR, False),
    ("rot_n", (0, -640, 0), (160, -608, 176), DOOR, False),
    ("vest", (-288, -608, 0), (160, -480, 192), STACKS, False),
    ("atr_s", (-288, -480, 0), (-96, -448, 160), DOOR, False),
    # Mid: the library atrium -----------------------------------------------------------------------
    ("atrium", (-448, -448, 0), (448, 448, 448), LIBRARY, False),
    ("oculus", (-192, -192, 448), (192, 192, SKY_Z), DOME, True),
    # A: the grand stair, the star passage, the observatory -----------------------------------------
    ("grand_lo", (-1536, -1120, 0), (-1120, -296, 448), STAIR, False),
    ("grand_hi", (-1536, -296, Z_OBS), (-1120, 32, 448), STAIR, False),
    ("obs_s", (-1504, 32, Z_OBS), (-1312, 96, 368), DOOR, False),
    ("gal_w", (-512, 64, Z_OBS), (-448, 224, 352), DOOR, False),
    ("star", (-672, 32, Z_OBS), (-512, 416, 368), STARS, False),
    ("obs_e", (-704, 192, Z_OBS), (-672, 352, 352), DOOR, False),
    ("observatory", (-1536, 96, Z_OBS), (-704, 928, 496), DOME, False),
    ("dome", (-1376, 256, 496), (-864, 768, 608), DOME, False),
    ("slit", (-1184, 288, 608), (-1056, 736, SKY_Z), DOME, True),
    ("obs_n", (-1216, 928, Z_OBS), (-1024, 992, 368), DOOR, False),
    ("porch", (-1312, 992, Z_OBS), (-824, 1216, 400), PORCH, False),
    ("porch_lo", (-824, 992, Z_MASTER), (-704, 1216, 400), PORCH, False),
    ("porch_door", (-704, 1024, Z_MASTER), (-640, 1184, 272), DOOR, False),
    # Wardens: the masters' landing, the faculty, the portrait gallery -------------------------------
    ("landing", (-640, 832, Z_MASTER), (-192, 1504, 384), MASTERS, False),
    ("fac_w", (-192, 1328, Z_MASTER), (-128, 1488, 272), DOOR, False),
    ("faculty", (-128, 1216, Z_MASTER), (512, 1536, 352), COUNCIL, False),
    ("faculty_fire", (112, 1160, 136), (272, 1216, 264), HEARTH, False),
    ("fac_e", (512, 1328, Z_MASTER), (576, 1488, 272), DOOR, False),
    ("cross", (-192, 864, Z_MASTER), (576, 1088, 320), PORTRAITS, False),
    ("stair_up", (-320, 712, Z_MASTER), (-192, 832, 384), STARS, False),
    ("gal_n", (-320, 448, Z_OBS), (-192, 712, 352), STARS, False),
    ("stair_dn", (-112, 672, 0), (80, 864, 320), PANELLED, False),
    ("vest_n", (-112, 512, 0), (336, 672, 192), STACKS, False),
    ("atr_n", (144, 448, 0), (336, 512, 160), DOOR, False),
    # B from the Wardens' side: the herb garden and its stair -----------------------------------------
    ("herb", (576, 1088, Z_MASTER), (1088, 1504, 352), HERBS, False),
    ("herb_s", (576, 864, Z_MASTER), (800, 1088, 320), HERBS, False),
    ("lab_stair_n", (864, 752, Z_LAB), (1088, 1088, 320), CELLAR, False),
    ("lab_land_n", (864, 592, Z_LAB), (1088, 752, 80), CELLAR, False),
    ("labs_n", (896, 528, Z_LAB), (1088, 592, 64), DOOR, False),
    # B from mid: the stores, their stair and the hatch over the labs ---------------------------------
    ("atr_e", (448, -320, 0), (512, -160, 160), DOOR, False),
    ("stores", (512, -320, 0), (800, -128, 192), STORES, False),
    ("lab_stair_w", (576, -128, Z_LAB), (800, 64, 192), CELLAR, False),
    ("lab_land_w", (576, 64, Z_LAB), (800, 224, 64), CELLAR, False),
    ("labs_w", (800, 64, Z_LAB), (832, 224, 48), DOOR, False),
    ("hatch", (800, -288, 0), (832, -160, 128), DOOR, False),
]

# Which air boxes open into each other (checked: no accidental hole between rooms).
CONNECTIONS = [
    ("portal", "portal_w"), ("portal", "portal_e"), ("portal_w", "dorm"), ("portal_e", "cloaks"), ("dorm", "dorm_n"),
    ("dorm", "nook_s"), ("dorm_n", "grand_lo"), ("cloaks", "lecture_w"), ("cloaks", "rot_e"), ("lecture_w", "lecture"),
    ("lecture", "lecture_e"), ("lecture_e", "rune_top"), ("rune_top", "rune_stair"), ("rune_stair", "rune_s"),
    ("rune_s", "sigil"), ("sigil", "rune_n"), ("rune_n", "labs"), ("labs", "labs_n"), ("labs", "labs_w"),
    ("labs", "hatch"), ("nook_s", "nook"), ("nook", "nook_w"), ("nook", "rot_w"), ("nook", "nook_fire"),
    ("nook_w", "grand_lo"),
    ("rot_w", "rotunda"), ("rotunda", "rot_dome"), ("rotunda", "rot_e"), ("rotunda", "rot_n"), ("rot_n", "vest"),
    ("vest", "atr_s"), ("atr_s", "atrium"), ("atrium", "oculus"), ("atrium", "gal_w"), ("atrium", "gal_n"),
    ("atrium", "atr_n"), ("atrium", "atr_e"), ("grand_lo", "grand_hi"), ("grand_hi", "obs_s"),
    ("obs_s", "observatory"), ("gal_w", "star"), ("star", "obs_e"), ("obs_e", "observatory"), ("observatory", "dome"),
    ("observatory", "obs_n"), ("dome", "slit"), ("obs_n", "porch"), ("porch", "porch_lo"), ("porch_lo", "porch_door"),
    ("porch_door", "landing"), ("landing", "fac_w"), ("landing", "cross"), ("landing", "stair_up"),
    ("fac_w", "faculty"), ("faculty", "faculty_fire"), ("faculty", "fac_e"), ("fac_e", "herb"), ("cross", "stair_dn"),
    ("cross", "herb_s"),
    ("stair_up", "gal_n"), ("stair_dn", "vest_n"), ("vest_n", "atr_n"), ("herb", "herb_s"), ("herb", "lab_stair_n"),
    ("lab_stair_n", "lab_land_n"), ("lab_land_n", "labs_n"), ("atr_e", "stores"), ("stores", "lab_stair_w"),
    ("stores", "hatch"), ("lab_stair_w", "lab_land_w"), ("lab_land_w", "labs_w"),
]

# Tall arched windows with the night sky behind them: room, wall, position along it, width, sill above the room's
# floor, height.
WINDOWS = [
    ("dorm", "-y", -568, 64, 112, 112), ("dorm", "-y", -912, 64, 112, 112), ("dorm", "-x", -1424, 64, 112, 112),
    ("dorm", "-x", -1600, 64, 112, 112),
    ("lecture", "-y", 1120, 96, 112, 144), ("lecture", "-y", 880, 96, 112, 144),
    ("grand_lo", "-x", -960, 96, 112, 208), ("grand_lo", "-x", -720, 96, 112, 208),
    ("grand_hi", "-x", -128, 96, 104, 144),
    ("observatory", "-x", 240, 96, 104, 144), ("observatory", "-x", 512, 96, 104, 144),
    ("observatory", "-x", 784, 96, 104, 144),
    ("atrium", "+x", -192, 96, 240, 136), ("atrium", "+x", 0, 96, 240, 136), ("atrium", "+x", 192, 96, 240, 136),
    ("porch", "+y", -1230, 64, 104, 104), ("porch", "+y", -1080, 64, 104, 104),
    ("porch", "+y", -900, 64, 104, 104), ("lab_stair_n", "+x", 1010, 64, 270, 72),
    ("faculty", "+y", 32, 64, 112, 72), ("faculty", "+y", 352, 64, 112, 72),
    ("landing", "+y", -280, 64, 112, 104), ("landing", "+y", -552, 64, 112, 104),
    ("herb", "+y", 704, 96, 104, 136), ("herb", "+y", 960, 96, 104, 136),
    ("herb", "+x", 1376, 96, 104, 136), ("herb", "+x", 1184, 96, 104, 136),
    ("labs", "+x", -176, 64, 120, 88), ("labs", "+x", 112, 64, 120, 88), ("labs", "+x", 400, 64, 120, 88),
]
WINDOW_DEPTH = 40

# Air boxes lit from the room below them or by lights of their own.
UNLIT = ("oculus", "slit", "dome", "rot_dome", "hatch", "dorm", "nook_fire", "faculty_fire")
# Colour and strength of the rooms' fill lights, and a factor for all of them.
FILL_SCALE = 1.0
FILL = {
    "portal": (VIOLET, 220), "nook": (SUNNY, 240), "nook_w": (SUNNY, 150), "cloaks": (SUNNY, 235),
    "lecture": (SUNNY, 225), "rune_top": (VIOLET, 190), "rune_stair": (VIOLET, 220), "rune_s": (VIOLET, 215),
    "sigil": (VIOLET, 260), "rune_n": (VIOLET, 215), "rotunda": (VIOLET, 230), "vest": (SUNNY, 165),
    "atrium": (VIOLET, 265), "vest_n": (SUNNY, 165), "stair_dn": (SUNNY, 240), "stair_up": (SUNNY, 200),
    "gal_n": (VIOLET, 140), "grand_lo": (L.NEUTRAL, 235), "grand_hi": (SUNNY, 205), "observatory": (SUNNY, 215),
    "star": (VIOLET, 230), "porch": (SUNNY, 225), "porch_lo": (SUNNY, 170), "landing": (SUNNY, 215),
    "faculty": (SUNNY, 245), "cross": (SUNNY, 210), "herb": (L.NEUTRAL, 285), "herb_s": (L.NEUTRAL, 210),
    "stores": (SUNNY, 172), "labs": (NIGHT, 255), "lab_stair_n": (NIGHT, 195), "lab_land_n": (NIGHT, 160),
    "lab_stair_w": (NIGHT, 190), "lab_land_w": (NIGHT, 180),
}

# Doorways, all shallow arches in a marble frame: air box, the axis one walks along.
PASSAGES = [("portal_w", "x"), ("portal_e", "x"), ("dorm_n", "y"), ("lecture_w", "x"), ("lecture_e", "x"),
            ("nook_s", "y"),
            ("rot_w", "x"), ("rot_e", "x"), ("rot_n", "y"), ("atr_s", "y"), ("atr_n", "y"), ("atr_e", "x"),
            ("obs_s", "y"),
            ("gal_w", "x"), ("obs_e", "x"), ("obs_n", "y"), ("porch_door", "x"), ("fac_w", "x"), ("fac_e", "x"),
            ("labs_n", "y"), ("labs_w", "x"),
            ("rune_s", "y"), ("rune_n", "y")]

COV_SPAWNS = [(x, -1552) for x in (-96, -16, 64, 144, 224)]
WAR_SPAWNS = [(x, 1376) for x in (32, 112, 192, 272, 352)]
COV_EXITS = ((-320, -1600), (448, -1504))  # to the dormitory, to the cloak hall
WAR_EXITS = ((-160, 1408), (544, 1408))    # to the clock landing, to the herb garden
SITE_A = ((-1376, 208, Z_OBS), (-864, 720, Z_OBS + 128))
SITE_B = ((960, -144, Z_LAB), (1472, 368, Z_LAB + 128))

# Everything that stands on a floor: corner, opposite corner, height, floor.
LOW, HIGH = P.COVER_CROUCH, P.COVER_STAND
COVER = [
    # The Covenant's side: a block that shortens the cloak hall, one between the doors of the lecture hall and of the
    # study, and the founder's monument, round which the rotunda is crossed on either side.
    ((608, -1392), (672, -1296), HIGH, 0), ((928, -1424), (1056, -1376), HIGH, 0),
    ((-624, -968), (-528, -920), HIGH, 0),
    ((-64, -944), (64, -816), HIGH, 0),
    # The B lane: the bend in the sigil chamber is held and entered round one block.
    ((1344, -832), (1440, -736), HIGH, Z_LAB),
    # The A lane: a block at the foot of the grand stair against the long view down it, a low wall at its head.
    ((-1376, -888), (-1280, -840), HIGH, 0), ((-1392, -232), (-1264, -200), LOW, Z_OBS),
    # Mid: two low desks by the north shelves, the only cover from which either aisle can be held.
    ((-112, 192), (-80, 304), LOW, 0), ((80, 192), (112, 304), LOW, 0),
    # Nexus A: the telescope's foot (the site's middle), a block against the south door and one against the east door,
    # low walls for the hold in the north and the post-plant in the south.
    ((-1168, 492), (-1072, 588), HIGH, Z_OBS), ((-1472, 392), (-1376, 440), HIGH, Z_OBS),
    ((-872, 400), (-824, 496), HIGH, Z_OBS), ((-1016, 704), (-888, 736), LOW, Z_OBS),
    ((-1264, 240), (-1136, 272), LOW, Z_OBS),
    # Nexus B: one press against each way in (north door, hatch, rune corridor), low benches between them.
    ((1000, 312), (1128, 360), HIGH, Z_LAB), ((1000, -264), (1048, -136), HIGH, Z_LAB),
    ((1432, -72), (1480, 56), HIGH, Z_LAB), ((1072, -40), (1200, -8), LOW, Z_LAB),
    ((1152, 440), (1280, 472), LOW, Z_LAB), ((1208, 176), (1240, 304), LOW, Z_LAB),
]
# Piers: middle, size, floor, top.
PIERS = [
    *(((x, y), (64, 64), Z_OBS, 496) for x in (-1376, -864) for y in (256, 768)),   # under the observatory's dome
    *(((332, y), (56, 56), 0, Z_OBS - GAL_SLAB) for y in (-100, 100, 304)),   # under the gallery; none by the east door
    ((-332, 304), (56, 56), 0, Z_OBS - GAL_SLAB),
    ((1368, 240), (96, 96), Z_LAB, 128),                                             # the labs' chimney
]

# info_nav_hint rows (kind, team, x, y, z = the floor).
HINTS = [
    (P.PLANT, P.BOTH, -1120, 400, Z_OBS), (P.PLANT, P.BOTH, -960, 640, Z_OBS),
    (P.COVER, P.WARDENS, -952, 768, Z_OBS), (P.COVER, P.WARDENS, -1450, 850, Z_OBS),
    (P.COVER, P.COVENANT, -1450, 200, Z_OBS), (P.RETAKE, P.WARDENS, -1120, 1100, Z_OBS),
    (P.RETAKE, P.WARDENS, -592, 200, Z_OBS),
    (P.PLANT, P.BOTH, 1216, 112, Z_LAB), (P.PLANT, P.BOTH, 1080, 240, Z_LAB),
    (P.COVER, P.WARDENS, 1470, 440, Z_LAB), (P.COVER, P.WARDENS, 900, 440, Z_LAB),
    (P.COVER, P.COVENANT, 1545, 10, Z_LAB), (P.RETAKE, P.WARDENS, 976, 670, Z_LAB),
    (P.RETAKE, P.WARDENS, 690, 150, Z_LAB),
    (P.CHOKE, P.BOTH, -225, 0, 0), (P.CHOKE, P.BOTH, 656, -220, 0),
    (P.SNIPER, P.BOTH, -376, 380, Z_OBS),
]


def _window_air(row: tuple) -> tuple[Vec3, Vec3]:
    """The alcove of a WINDOWS row behind its wall: (mins, maxs)."""
    room, side, along, width, sill, height = row
    (x0, y0, z0), (x1, y1, _) = next((a[1], a[2]) for a in AIR if a[0] == room)
    lo, hi = along - width / 2, along + width / 2
    z = z0 + sill
    d = WINDOW_DEPTH
    span = {"-x": (x0 - d, x0), "+x": (x1, x1 + d), "-y": (y0 - d, y0), "+y": (y1, y1 + d)}[side]
    if side[1] == "x":
        return (span[0], lo, z), (span[1], hi, z + height)
    return (lo, span[0], z), (hi, span[1], z + height)


def negative_space() -> NegativeSpace:
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture=SKY, filler="vt_ashlar")
    for name, mins, maxs, (floor, wall, ceil), sky in AIR:
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil, sky=sky)
    for i, row in enumerate(WINDOWS):
        ns.add(f"win_{i}", *_window_air(row), floor=MARBLE, wall=MARBLE, ceil=MARBLE)
    ns.check_connections(CONNECTIONS + [(row[0], f"win_{i}") for i, row in enumerate(WINDOWS)])
    return ns


def build() -> MapFile:
    """The whole map: solid shell, gameplay entities, stairs, cover, architecture, fire and light."""
    m = MapFile(TITLE)
    ns = negative_space()
    m.world(ns.build())
    L.apply(m, RECIPE)
    m.add(point_entity("light_environment", (0, 0, 600), **MOON))
    L.map_params(m, RECIPE, (0, 0, 420), SKY)
    parts = [P.cover(a, b, h, SKIN, z) for a, b, h, z in COVER] + [P.pier(at, size, z0, z1, SKIN)
                                                                  for at, size, z0, z1 in PIERS]
    for area in (_game, _stairs, _doors_and_windows, _rooms, _covenant_side, _atrium, _atrium_gallery, _orrery,
                 _grand_stair,
                 _observatory, _telescope, _fires):
        parts += area(ns)
    P.merge(parts).place(m)
    for room, value in (("grand_lo", 230), ("observatory", 210)):
        _moon_shafts(m, room, value)
    _fills(m, ns)
    _small_books(m)
    _off_luxel_edges(m)
    return m


# ---- Shapes the kit does not have ----

def _smooth(brushes: list[Brush]) -> list[Brush]:
    """Round brass without the bands of its trim texture."""
    for b in brushes:
        centre = v_centroid(b.vertices)
        for face in b.faces:
            if face.texture == BRASS:
                face.scale_u = face.scale_v = 4.0
                face.v_offset = BRASS_STRIP - v_dot(centre, face.v_axis) / 4
    return brushes


def _tube(a: Sequence[float], b: Sequence[float], r0: float, r1: float, texture: TexSpec, sides: int = 8) -> Brush:
    """A round bar or cone from ``a`` to ``b`` in any direction."""
    d = v_norm(v_sub(b, a))
    side = v_norm(v_cross(d, (0, 0, 1))) if abs(d[2]) < 0.99 else (1.0, 0.0, 0.0)
    up = v_cross(side, d)

    def ring(c, r):
        out = []
        for i in range(sides):
            t = 2 * math.pi * (i + 0.5) / sides
            out.append(tuple(c[k] + r * (math.cos(t) * side[k] + math.sin(t) * up[k]) for k in range(3)))
        return out
    return _smooth([solid_between(ring(a, r0), ring(b, r1), texture)])[0]


def _ring(centre: Sequence[float], radius: float, width: float, thick: float, texture: TexSpec, tilt: float = 0,
          yaw: float = 0, parts: int = 24) -> list[Brush]:
    """A flat band bent to a circle round ``centre``: ``width`` along the radius."""
    ty, tt = math.radians(yaw), math.radians(tilt)
    u = (math.cos(ty), math.sin(ty), 0.0)
    w = (-math.sin(ty) * math.cos(tt), math.cos(ty) * math.cos(tt), math.sin(tt))
    n = v_cross(u, w)

    def pt(a: float, r: float, h: float) -> Vec3:
        return tuple(centre[k] + r * (math.cos(a) * u[k] + math.sin(a) * w[k]) + h * n[k] for k in range(3))
    out = []
    for i in range(parts):
        a0, a1 = 2 * math.pi * i / parts, 2 * math.pi * (i + 1) / parts
        corners = ((a0, radius), (a1, radius), (a1, radius - width), (a0, radius - width))
        out.append(solid_between([pt(a, r, -thick / 2) for a, r in corners], [pt(a, r, thick / 2) for a, r in corners],
                                 texture))
    return _smooth(out)


def _ball(centre: Sequence[float], radius: float, texture: TexSpec, sides: int = 8) -> list[Brush]:
    """A faceted globe: four stacked frusta."""
    x, y, z = centre
    rows = [(math.cos(math.radians(a)) * radius, math.sin(math.radians(a)) * radius) for a in (-78, -40, 0, 40, 78)]
    return [_tube((x, y, z + z0), (x, y, z + z1), r0, r1, texture, sides) for (r0, z0), (r1, z1) in zip(rows, rows[1:])]


def _wrap(brush: Brush, top: float | None = None) -> Brush:
    """Texture axes along the walls of a many-sided block instead of the world axes, so nothing is stretched on its
    slanting sides; ``top``: the height where a band texture has its upper edge."""
    for face in brush.faces:
        nx, ny, nz = face.normal
        if abs(nz) < 1e-6 and min(abs(nx), abs(ny)) > 1e-6:
            face.u_axis, face.v_axis = (-ny, nx, 0.0), (0.0, 0.0, -1.0)
        if abs(nz) < 1e-6 and top is not None:
            face.v_offset = top
    return brush


def _cut_corners(ns: NegativeSpace, room: str, size: float, corners: str = "sw se nw ne") -> P.Prefab:
    """Fill corners of a room at 45 degrees with its own wall bands: an eight-sided room."""
    r = ns.get(room)
    out = P.Prefab()
    for c in corners.split():
        x, dx = (r.mins[0], size) if c[1] == "w" else (r.maxs[0], -size)
        y, dy = (r.mins[1], size) if c[0] == "s" else (r.maxs[1], -size)
        for lo, hi, texture, band in r.wall_spans():
            foot = lo - 8 if lo == r.mins[2] else lo  # rooted in the floor: it is a wall, not a block on it
            wedge = extrude([(x, y), (x + dx, y), (x, y + dy)], "z", foot, hi, texture)
            out.world.append(_wrap(wedge, hi if band else None))
    return out


def _glow(pos: Sequence[float], colour: Sequence[int], value: int = 150, wait: float = 0.8, scale: float = 0.6,
          style: int = 0) -> P.Prefab:
    """A coloured light, with a halo unless ``scale`` is 0, for things that shine."""
    keys = {"light": value, "_color": tuple(colour), "wait": wait}
    if style:
        keys["style"] = style
    out = P.Prefab(entities=[point_entity("light", pos, **keys)])
    if scale:
        out.entities.append(point_entity("env_glow", pos, model="sprites/glow_soft", rendercolor=tuple(colour),
                                         scale=scale, renderamt=150))
    return out


# ---- Rules of the game, stairs, openings ----

def _game(ns: NegativeSpace) -> list[P.Prefab]:
    """Spawns, sites, bot hints, and the signs and runes that lead from one to the other."""
    z = Z_OBS
    return [
        P.spawns("covenant", COV_SPAWNS, COV_EXITS), P.buy_zone((-288, -1712, 0), (416, -1392, 128), "covenant"),
        P.spawns("wardens", WAR_SPAWNS, WAR_EXITS, Z_MASTER),
        P.buy_zone((-128, 1216, Z_MASTER), (512, 1536, Z_MASTER + 128), "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"), P.sandbox_start((64, -1470, 0), 90), P.hints(HINTS),
        P.floor_inlay((-1120, 464, z), "vt_medal", 448, "-y", disc=True), P.floor_marker((-1120, 352, z + 1), "A", 96),
        P.floor_inlay((1140, 128, Z_LAB), "vt_medal", 288, "-y", disc=True),
        P.floor_marker((1140, 128, Z_LAB + 1), "B", 96),
        *(P.plaque(at, facing, site) for at, facing, site in (
            ((672, -1026, 72), "-x", "B"), ((-736, -1070, 72), "+x", "A"), ((-1290, 32, z + 72), "-y", "A"),
            ((-448, 260, z + 72), "+x", "A"), ((-1000, 992, z + 72), "+y", "A"), ((544, -128, 72), "-y", "B"))),
        *(P.banner((x, -1392, 104), "-y", "covenant") for x in (-160, 288)),
        *(P.banner((x, 1536, Z_MASTER + 104), "-y", "wardens") for x in (192, -64, 448)),
        _rune_strip((1504, -1244, Z_LAB), (1504, -962, Z_LAB)), _rune_strip((1280, -606, Z_LAB), (1280, -306, Z_LAB)),
        P.teleporter((-1304, 1104, z), "+x", (672, 1180, Z_MASTER), 0, "vt_labs", 96, 128, MARBLE, recipe=RECIPE),
        P.jump_pad((96, -240, 0), 224, 96, RECIPE), P.jump_pad((888, -216, Z_LAB), 160, 96, RECIPE),
        P.Prefab(ghost=[box((796, -288, 0), (812, -160, 1), P.SKILL_TRIM)]),
    ]


def _rune_strip(a: Sequence[float], b: Sequence[float]) -> P.Prefab:
    """A glowing line of runes let into the floor from ``a`` to ``b``: the way to the labs."""
    f, length = segment_frame(a, b)
    slab = f.box(0, length, -16, 16, 0, 1, {"top": "vt_rune", "all": MARBLE})
    top = next(fc for fc in slab.faces if fc.normal[2] > 0.5)
    top.u_axis, top.v_axis = (*f.d, 0.0), (-f.p[0], -f.p[1], 0.0)
    left = f.pt(0, 16, 0)
    top.v_offset = left[0] * f.p[0] + left[1] * f.p[1]
    return P.Prefab(ghost=[slab])


def _flight(base: Vec3, facing: str, width: float, count: int, runner: str | None = None) -> P.Prefab:
    """A flight of 16 x 24 steps; ``runner`` lays a carpet down its middle half."""
    if not runner:
        return P.Prefab(world=stairs(base, facing, width, 16, 24, count, MARBLE))
    f = P.Frame(base, facing)
    q = width / 4
    return P.Prefab(world=[f.box(i * 24, (i + 1) * 24, t0, t1, 0, (i + 1) * 16,
                                 {"top": top, f.back: top, "all": MARBLE})
                           for t0, t1, top in ((-width / 2, -q, MARBLE), (-q, q, runner), (q, width / 2, MARBLE))
                           for i in range(count)])


def _stairs(ns: NegativeSpace) -> list[P.Prefab]:
    return [
        _flight((-1328, -560, 0), "+y", 256, 11, "vt_carpet"), _flight((1504, -1248, Z_LAB), "-y", 192, 8),
        _flight((688, 64, Z_LAB), "-y", 224, 8), _flight((976, 752, Z_LAB), "+y", 224, 14),
        _flight((-16, 720, 0), "+y", 192, 6, "vt_carpet"), _flight((-256, 832, Z_MASTER), "-y", 128, 5, "vt_carpet"),
        _flight((-704, 1104, Z_MASTER), "-x", 224, 5, "vt_carpet"),
        _flight((-376, -260, 0), "+y", 144, 11, "vt_carpet"),
        # The long stairs down get a ceiling that follows them.
        P.Prefab(world=[extrude([(-1440, 176), (-1216, 176), (-1216, 80)], "x", 1408, 1600, "vt_plaster"),
                        extrude([(1088, 320), (752, 320), (752, 80)], "x", 864, 1088, "vt_plaster"),
                        extrude([(-128, 192), (64, 192), (64, 64)], "x", 576, 800, "vt_plaster")])]


def _doors_and_windows(ns: NegativeSpace) -> list[P.Prefab]:
    arches = [D.passage(ns, name, axis, MARBLE, MARBLE) for name, axis in PASSAGES]
    return arches + [_night_window(row) for row in WINDOWS] + [
        P.door_frame((816, -224, 0), "y", 128, 128, 32, MARBLE)]  # the hatch, too low for an arch


def _night_window(row: tuple) -> P.Prefab:
    """Stars behind an arched, mullioned window: a sky brush at the back of the alcove."""
    room, side, along, width, sill, height = row
    mins, maxs = _window_air(row)
    facing = {"-x": "+x", "+x": "-x", "-y": "+y", "+y": "-y"}[side]
    k = 0 if side[1] == "x" else 1
    plane = maxs[k] if side[0] == "-" else mins[k]
    f = P.Frame((plane, along, mins[2]) if k == 0 else (along, plane, mins[2]), facing)
    hw = width / 2
    sky = f.box(-WINDOW_DEPTH, 8 - WINDOW_DEPTH, -hw, hw, 0, height, SKY)
    det = [f.box(8 - WINDOW_DEPTH, 10, -hw, hw, 0, 6, MARBLE), f.box(0, 10, -hw - 12, hw + 12, -10, 0, MARBLE),
           f.box(0, 5, -hw - 10, -hw, 0, height + 10, MARBLE), f.box(0, 5, hw, hw + 10, 0, height + 10, MARBLE),
           f.box(0, 5, -hw, hw, height, height + 10, MARBLE)]
    for t in ((0,) if width < 96 else (-width / 6, width / 6)):
        det.append(f.box(-22, -18, t - 2, t + 2, 0, height, BRASS))
    for z in range(40, int(height - hw) + 1, 40):
        det.append(f.box(-22, -18, -hw, hw, z - 1.5, z + 1.5, BRASS))
    depth = WINDOW_DEPTH - 8
    arch = P.arch(f.pt(-depth / 2, 0, 0), "y" if k == 0 else "x", width, height - hw, height, depth, wall=MARBLE,
                  trim=MARBLE)
    return P.Prefab(world=[sky], ghost=det + arch.detail)


# ---- Areas ----

CLASSIC = D.Style(MARBLE, 16, COLUMN, BRASS, border=MARBLE)
GILDED = replace(CLASSIC, cornice=BRASS, cornice_size=12)
TIMBERED = D.Style(OAK, 12, beams=OAK, beam_every=128, beam_size=16, border=MARBLE)
PLAIN = D.Style(MARBLE, 12, border=MARBLE)
STYLES = {
    "portal": CLASSIC, "dorm": TIMBERED, "cloaks": PLAIN, "lecture": CLASSIC, "rune_top": PLAIN, "sigil": PLAIN,
    "nook": replace(TIMBERED, beam_every=96), "rotunda": replace(PLAIN, cornice_size=16),
    "atrium": D.Style(BRASS, 12), "grand_lo": CLASSIC, "grand_hi": CLASSIC, "observatory": GILDED,
    "star": replace(GILDED, pilaster=None), "porch": PLAIN, "landing": CLASSIC,
    "faculty": replace(CLASSIC, cornice=OAK),
    "cross": PLAIN, "herb": replace(PLAIN, beams=OAK, beam_every=128, beam_size=16), "stores": TIMBERED,
    "labs": replace(CLASSIC, bay=300, beams=OAK, beam_every=208, beam_size=20),
}


def _rooms(ns: NegativeSpace) -> list[P.Prefab]:
    """Every room's own architecture: trim, beams and vaults, a hearth where there is a wall for it."""
    out = [D.dress(ns, room, style) for room, style in STYLES.items()]
    for name, across, spacing, rise in (("cloaks", "x", 144, 56), ("nook_w", "y", 128, 32), ("cross", "y", 192, 48),
                                        ("gal_n", "x", 96, 32), ("rune_s", "x", 112, 48), ("rune_n", "x", 104, 48)):
        a = ns.get(name)
        out.append(P.vault_ribs(a.mins, a.maxs, across, spacing, rise=rise, texture=MARBLE))
    out += [P.hearth(ns.get("nook_fire"), "-y", 170, MARBLE, BRASS),
            P.hearth(ns.get("faculty_fire"), "+y", 190, MARBLE, BRASS)]
    return out


def _covenant_side(ns: NegativeSpace) -> list[P.Prefab]:
    """The portal the Covenant came through, the walls that wind the way through the dormitory, the founder in his
    rotunda, the ring of runes over the bend of the B lane."""
    y = -1712
    f = P.Frame((64, y, 40), "+y")
    disc = f.prism_s([(78 * math.cos(math.pi * i / 12), 80 + 78 * math.sin(math.pi * i / 12)) for i in range(24)], 0, 4,
                     {"+y": "kit_tele", "all": BRASS})
    align_front(next(fc for fc in disc.faces if fc.normal[1] > 0.5), f, 80, 160)
    cx, cy = 0, -880
    return [
        P.Prefab(ghost=[disc, *_ring((64, y + 6, 120), 100, 22, 12, COLUMN, tilt=90, parts=24)]),
        _glow((64, y + 72, 120), (170, 100, 255), 230, 0.6, 1.8, L.STYLE_PULSE),
        P.Prefab(world=[box((-816, -1568, 0), (-784, -1184, 256), PANEL),
                        box((-1040, -1760, 0), (-1008, -1376, 256), PANEL)]),
        _cut_corners(ns, "rotunda", 128), _cut_corners(ns, "rot_dome", 94), _cut_corners(ns, "sigil", 96, "sw ne"),
        P.statue((cx, cy, HIGH), "+x", "mage", MARBLE, BRASS, scale=1.4),
        P.Prefab(ghost=_ring((cx, cy, 333), 180, 18, 14, BRASS)), _glow((cx, cy, 396), MOONBEAM, 200, 0.6, 1.0),
        P.Prefab(ghost=_ring((1392, -784, Z_LAB + 170), 84, 6, 24, "vt_rune", 0, 0, 16)),
        _glow((1392, -784, Z_LAB + 150), (150, 130, 255), 170, 0.7, 0.8),
    ]


# ---- Mid: the library atrium ----

def _atrium(ns: NegativeSpace) -> list[P.Prefab]:
    """The library: an eight-sided well of books, a ring gallery, the drum that holds the orrery."""
    slab = {"top": "vt_parquet", "bottom": "wood_plank1", "all": BRASS}
    z0, z1 = Z_OBS - GAL_SLAB, Z_OBS
    world = [box((-448, 4, z0), (-304, 448, z1), slab), box((-448, -448, z0), (-304, -216, z1), slab),
             box((-304, 304, z0), (448, 448, z1), slab), box((304, -448, z0), (448, 304, z1), slab),
             box((-304, -448, z0), (304, -304, z1), slab), box((292, -48, z0), (304, 48, z1), slab)]
    # Two walls of shelves carry the gallery and tie into the drum: mid is two aisles.
    shelf = {"+y": BOOKS, "-y": BOOKS, "all": OAK}
    fin = {"+x": BOOKS, "-x": BOOKS, "all": OAK}
    world += [box((-208, -336, 0), (144, -304, z0), shelf), box((-24, -304, 0), (24, -132, 144), fin),
              box((-144, 304, 0), (208, 336, z0), shelf), box((-24, 132, 0), (24, 304, 144), fin)]
    arches = [P.arch((332, y, 0), "y", wide, z0 - P.arch_rise(wide, "flat"), z0, 32, "flat", MARBLE, BRASS)
              for y, wide in ((0, 144), (202, 148))]
    return [P.Prefab(world=world, ghost=_ring((0, 0, 446), 216, 22, 16, BRASS, parts=32)),
            _cut_corners(ns, "atrium", 96),
            *arches]


def _atrium_gallery(ns: NegativeSpace) -> list[P.Prefab]:
    """The ring gallery's railings; the gap over the stair is a strafe jump (skill route)."""
    z = Z_OBS
    rails = [((-304, 8), (-304, 304)), ((-304, 304), (304, 304)), ((304, 48), (304, 304)), ((304, -304), (304, -48)),
             ((160, -304), (304, -304)), ((-304, -304), (32, -304)), ((-304, -304), (-304, -216))]
    return [P.railing((*a, z), (*b, z), BRASS) for a, b in rails] + [
        P.skill_gap((-376, -216, z), "+y", 220, 144), _balustrade((-376, -260, 0), "+y", -80, -72, 11),
        P.Prefab(ghost=[box((292, -48, z), (308, 48, z + 1), P.SKILL_TRIM)])]


def _balustrade(base: Vec3, facing: str, t0: float, t1: float, count: int) -> P.Prefab:
    """A sloping wall beside a flight of ``count`` steps, 40 above the nosings."""
    f = P.Frame(base, facing)
    run, rise = 24 * count, 16 * count
    return P.Prefab(detail=[f.prism_t([(0, 0), (run, 0), (run, rise + 40), (0, 56)], t0, t1, MARBLE)])


def _orrery(ns: NegativeSpace) -> list[P.Prefab]:
    """The core of the library: a drum of books, on it the great brass orrery."""
    z = 288
    drum = [_wrap(prism((0, 0), 144, 8, 0, 144, BOOKS)), prism((0, 0), 152, 8, 144, 160, MARBLE)]
    rings = [((0, 0, z), 74, 7, 5, 8, 0), ((0, 0, z), 112, 8, 6, 20, 25), ((0, 0, z), 150, 9, 6, 11, 130)]
    det = [_tube((0, 0, 160), (0, 0, 176), 40, 30, MARBLE), _tube((0, 0, 176), (0, 0, z - 24), 12, 7, BRASS)]
    ghost = _ball((0, 0, z), 34, AMBER, 12)
    ghost += [b for c, r, w, t, tilt, yaw in rings for b in _ring(c, r, w, t, BRASS, tilt, yaw, 28)]
    planets = ((0, 40, 10, "vt_crystal"), (0, 215, 8, BRASS), (1, 120, 15, "fm_ice"), (1, 300, 11, "vt_crystal"),
               (2, 200, 19, "vt_marble"), (2, 20, 13, "fm_ice"))
    for i, deg, radius, texture in planets:
        _, r, w, _, tilt, yaw = rings[i]
        a, tt, ty = math.radians(deg), math.radians(tilt), math.radians(yaw)
        u, v = (r - w / 2) * math.cos(a), (r - w / 2) * math.sin(a)
        p = (u * math.cos(ty) - v * math.sin(ty) * math.cos(tt), u * math.sin(ty) + v * math.cos(ty) * math.cos(tt),
             z + v * math.sin(tt))
        ghost += _ball(p, radius, texture)
    ghost += _ring((0, 0, z), 46, 4, 4, BRASS, 90, 60, 20)
    return [P.Prefab(world=drum, detail=det, ghost=ghost), _glow((0, 0, z), L.CANDLE, 250, 0.45, 1.6),
            _glow((0, 0, z + 90), L.CANDLE, 160, 0.6, 0)]


# ---- A: the grand stair, the observatory ----

def _grand_stair(ns: NegativeSpace) -> list[P.Prefab]:
    """The grand stair: a carpet between balustrades under vault ribs; three ledges beside it for the quick (skill
    route)."""
    base = (-1328, -560, 0)
    world = [box((-1536, y0, z), (-1472, -296, z + 56), "vt_ashlar") for z, y0 in ((0, -472), (56, -384))]
    world.append(box((-1184, -560, 0), (-1120, -296, Z_OBS), {"top": MARBLE, "all": "vt_ashlar"}))
    return [P.Prefab(world=world), _balustrade(base, "+y", 128, 144, 11), _balustrade(base, "+y", -144, -128, 11),
            *(P.crouch_ledge((-1504, y, z), "+y", 64, 88, "vt_ashlar")
              for z, y in ((0, -560), (56, -472), (112, -384))),
            P.vault_ribs((-1536, -1120, 0), (-1120, 32, 448), "x", 144, 20, 96, 20, MARBLE),
            P.chandelier((-1328, -840, 448), 176, 56, RECIPE), P.chandelier((-1328, -140, 448), 128, 48, RECIPE)]


def _observatory(ns: NegativeSpace) -> list[P.Prefab]:
    """Nexus A: the open star hall, four piers under the dome."""
    return [_cut_corners(ns, "dome", 128), _cut_corners(ns, "observatory", 96, "se ne"),
           P.Prefab(ghost=_ring((-1120, 512, 494), 280, 26, 18, BRASS, parts=32)),
           *(P.chandelier((x, y, 496), 120, 40, RECIPE) for x, y in ((-1440, 540), (-800, 540)))]


def _telescope(ns: NegativeSpace) -> list[P.Prefab]:
    """The great telescope over the cover in the middle of Nexus A, aimed through the slit of the dome (landmark)."""
    x, y, z = -1120, 540, Z_OBS
    d = v_norm((0.60, 0.42, 0.72))
    pivot = (x, y, z + 172)

    def at(s: float) -> Vec3:
        return (pivot[0] + s * d[0], pivot[1] + s * d[1], pivot[2] + s * d[2])
    yoke = [_tube((x, y, z + 96), (x, y, z + 140), 20, 12, IRON, 8)]
    side = v_norm(v_cross(d, (0, 0, 1)))
    for s in (-1, 1):
        a = tuple(pivot[k] + s * 34 * side[k] for k in range(3))
        yoke += [_tube((x + s * 10 * side[0], y + s * 10 * side[1], z + 120), a, 6, 6, BRASS, 6),
                 _tube(a, tuple(pivot[k] + s * 20 * side[k] for k in range(3)), 9, 9, BRASS, 8)]
    barrel = [_tube(at(-84), at(20), 17, 21, BRASS, 12), _tube(at(20), at(150), 25, 29, "vt_damask", 12),
              _tube(at(150), at(164), 33, 33, BRASS, 12), _tube(at(12), at(26), 29, 29, BRASS, 12),
              _tube(at(80), at(90), 31, 31, BRASS, 12), _tube(at(164), at(165), 27, 27, "vt_crystal", 12),
              _tube(at(-104), at(-84), 8, 10, IRON, 8), _tube(at(-112), at(-104), 11, 11, BRASS, 8)]
    ring = _ring(pivot, 66, 8, 8, BRASS, 90, 125, 24)
    return [P.Prefab(detail=yoke + barrel, ghost=ring), _glow((x - 90, y - 130, z + 150), L.CANDLE, 170, 0.7, 0)]


# The fires on the walls: point on the wall, direction it faces, a great one or not.
AMBER_FIRES = [
    ((-170, -1712, 136), "+y", True), ((298, -1712, 136), "+y", True), ((-288, -1456, 128), "+x", False),
    ((-1280, -1288, 128), "+x", False), ((-1160, -1760, 128), "+y", False), ((-740, -1760, 128), "+y", False),
    ((-352, -1352, 128), "-x", False), ((-920, -1184, 128), "-y", False), ((480, -1200, 128), "+x", False),
    ((672, -1480, 128), "-x", False), ((576, -800, 128), "-y", False), ((-416, -1048, 128), "-x", False),
    ((-736, -816, 128), "+x", False), ((-928, -1024, 128), "+y", False), ((-120, -1120, 144), "+y", True),
    ((120, -1120, 144), "+y", True), ((-120, -640, 144), "-y", True), ((-144, -608, 128), "+y", False),
    ((-448, -60, 312), "+x", True), ((0, -448, 312), "+y", True), ((0, 448, 312), "-y", True),
    ((-1536, -840, 144), "+x", True), ((-1120, -722, 144), "-x", True), ((-1408, -1120, 144), "+y", True),
    ((-1120, -160, 312), "-x", True), ((-1216, 32, 304), "-y", False), ((-592, 416, 304), "-y", False),
    ((-592, 32, 304), "+y", False), ((-1536, 376, 320), "+x", True), ((-1536, 648, 320), "+x", True),
    ((-704, 496, 320), "-x", True), ((-1160, 96, 320), "+y", True), ((-944, 928, 320), "-y", True),
    ((-924, 992, 304), "+y", False), ((-1155, 1216, 304), "-y", False), ((-640, 928, 232), "+x", True),
    ((-192, 1208, 232), "-x", True), ((-416, 1504, 224), "-y", False), ((-30, 1216, 224), "+y", False),
    ((410, 1216, 224), "+y", False), ((192, 1088, 224), "-y", False), ((-80, 1088, 224), "-y", False),
    ((-112, 768, 232), "+x", False), ((-192, 580, 304), "-x", False), ((16, 512, 128), "+y", False),
]
BLUE_FIRES = [
    ((736, -1336, 144), "+x", True), ((1248, -1360, 144), "-x", True), ((864, -1024, 144), "-y", True),
    ((1456, -1696, 128), "+y", False), ((1600, -1568, 128), "-x", False), ((1408, -1088, 0), "+x", False),
    ((1600, -1088, 0), "-x", False), ((1184, -784, 8), "+x", True), ((1600, -784, 8), "-x", True),
    ((1376, -456, 0), "-x", False), ((1184, -456, 0), "+x", False), ((832, -48, 8), "+x", True),
    ((832, 400, 8), "+x", True), ((1600, -32, 8), "-x", True), ((1600, 256, 8), "-x", True),
    ((1216, 528, 8), "-y", True), ((1010, -304, 8), "+y", True), ((1488, -304, 0), "+y", False),
    ((448, -280, 312), "-x", True), ((448, 280, 312), "-x", True), ((208, 672, 128), "-y", False),
    ((576, 1208, 224), "+x", False), ((1088, 1280, 232), "-x", True), ((832, 1504, 232), "-y", True),
    ((800, 976, 224), "-x", False), ((1088, 920, 100), "-x", False), ((864, 672, 0), "+x", False),
    ((656, -320, 128), "+y", False), ((576, -32, 60), "+x", False), ((688, 224, 0), "-y", False),
]


def _fires(ns: NegativeSpace) -> list[P.Prefab]:
    """The torches, and lanterns where the gallery hangs too low for one."""
    lanterns = [P.hanging_lantern((x, y, Z_OBS - GAL_SLAB), 26, RECIPE, frame=IRON, glass=AMBER)
                for x, y in ((392, -200), (392, 200), (-392, 330), (-60, 392), (-100, -392), (240, -392))]
    return [D.fires(AMBER_FIRES, RECIPE, L.TORCH), D.fires(BLUE_FIRES, RECIPE, L.WITCH_FIRE), *lanterns]


# ---- Light ----

def _moon_shafts(m: MapFile, room: str, value: int) -> None:
    """Moonlight from a room's windows down to its floor, for walls the moon itself does not reach."""
    for row in WINDOWS:
        if row[0] != room or row[1] in ("+x", "+y"):
            continue
        mins, maxs = _window_air(row)
        f = P.Frame((maxs[0], row[2], maxs[2]) if row[1] == "-x" else (row[2], maxs[1], maxs[2]),
                    "+x" if row[1] == "-x" else "+y")
        m.add(point_entity("light_spot", f.pt(-6, 0, -row[3] / 2), light=value, _color=MOONBEAM,
                           mangle=f"{f.yaw} -48 0", _cone=44, _softangle=26, wait=0.4))


def _fills(m: MapFile, ns: NegativeSpace) -> None:
    """Base light of every room in its own colour temperature."""
    for a in ns.air:
        if a.name.startswith("win_") or a.name in UNLIT:
            continue
        colour, value = FILL.get(a.name, (L.NEUTRAL, 120))  # doorways get most of their light from the rooms
        L.fill_lights(m, a.mins, a.maxs, _fill(value), colour)
    for x0, x1, value in ((-1280, -1040, 190), (-1008, -816, 215), (-784, -352, 228)):  # the dormitory's three bays
        L.fill_lights(m, (x0, -1760, 0), (x1, -1184, 256), _fill(value), SUNNY)
    L.site_light(m, (-1120, 420, Z_OBS), "A", RECIPE)
    L.site_light(m, (1140, 112, Z_LAB), "B", RECIPE)


def _fill(value: int) -> L.Recipe:
    return replace(RECIPE, fill=L.Fixture(round(value * FILL_SCALE), 0.45))


def _small_books(m: MapFile) -> None:
    """Book spines at half size: shelves 32 apart read as books, 64 apart as doors."""
    for e in m.all_entities():
        for face in (f for b in e.brushes for f in b.faces if f.texture == BOOKS):
            face.scale_u, face.scale_v = face.scale_u / 2, face.scale_v / 2
            face.u_offset, face.v_offset = face.u_offset * 2, face.v_offset * 2


def _off_luxel_edges(m: MapFile) -> None:
    """Shift every scaled or slanted picture by a tenth of a texel."""
    for e in m.all_entities():
        for face in (f for b in e.brushes for f in b.faces):
            slanted = max(map(abs, face.u_axis)) < 1
            if slanted or not {abs(face.scale_u), abs(face.scale_v)} <= {0.5, 1.0, 2.0, 4.0}:
                face.u_offset += 0.1
                face.v_offset += 0.1
