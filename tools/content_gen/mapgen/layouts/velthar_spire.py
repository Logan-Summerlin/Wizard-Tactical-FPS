"""velthar_spire: Spire of Vel'Thar, a mage academy tower at night (pre-alpha map).

Brief: docs/design/maps-prealpha.md section 4; sizes and timings PREALPHA_PLAN §4.2; rules P1-P46
docs/design/map-design-principles.md. The vertical map of the set, all indoors: the labs lie at -128, the
students' floor at 0, the masters' floor at +96, the gallery and the observatory at +176. Everything outside
the windows is ``sky_stars``.

Plan (+X east, +Y north; one character is 40 u wide, one row 96 u; ``=`` is a doorway)::

    y
  1440                         [         ]==[              ]=[           ]
  1344                         [  CLOCK  ]==FACULTY: Wardens=[   HERB    ]
  1248                         [ LANDING ]  [     +96      ] [  GARDEN   ]
  1152        [          ][up]=[   +96   ]                   [    +96    ]
  1056        [ PORCH (T)][ ]==[         ][                 ][(t) ]  [   ]
   960           ====          [         ][PORTRAIT GALLERY ][    ]  [   ]
   864   [                  ]  [         ][      +96        ][    ]  [down
   768   [                  ]          [up  [ dn]                    [   ]
   672   [                  ]          [ ]  [   ]                    [cel]
   576   [    OBSERVATORY   ]          [ ]  [N STACKS]               =====
   480   [      NEXUS A     ]          [ ]         ====             [                 ]
   384   [       +176       ] [  ]  [                    ]          [                 ]
   288   [                  ]=STAR  [                    ]          [                 ]
   192   [                  ]=PASS=[ LIBRARY ATRIUM: MID ]   [CEL-]=[  LABS: NEXUS B  ]
    96   [                  ] [  ]==[ floor 0,            ]  [LAR ]=[      -128       ]
     0   [        ]                 [ orrery core,       ]   [    ] [                 ]
   -96   [        ]                 [ gallery +176       ]   [down] [                 ]
  -192   [  +176  ]                 [                    ]==[     ]=[ <- the hatch    ]
  -288   [        ]                 [                    ]==[STORES=[                 ]
  -384   [   up   ]                 [                    ]                   [  ]
  -480   [        ]                     =====                                RUNES
  -576   [        ]                     [S STACKS]                           [  ]
  -672   [  GRAND ]                   [                ]                     [        ]
  -768   [  STAIR ]                   [                ]                     [  SIGIL ]
  -864   [   0    ]          [      ]=[     ROTUNDA    ]===[   ]             [  -128  ]
  -960   [        ][PASSAGE][ STUDY ]=[        0       ]===[   ]             [        ]
 -1056   [        ]          [      ] [                ]   [   ] [           ]    [   ]
 -1152         ====            ====                        [CLO]=[           ]    RUNES
 -1248         [                     ]                     [AKS] [  LECTURE  ]    [   ]
 -1344         [                     ]                     [ 0 ] [   HALL    ]    [down
 -1440         [      DORMITORY      ]  [               ]==[   ] [     0     ]    [   ]
 -1536         [          0          ]==[ PORTAL CRYPT  ]==[   ] [           ]=RUNE HEAD
 -1632         [                     ]==[ Covenant    0 ]  [   ] [           ]==[  0  ]
      x      -1300                     -100      200          600    1000        1500

Callouts: Portal (Covenant spawn), Dormitory, Cloaks (the cloak hall), Lecture, Rune Head, Runes, Sigil, Study,
Passage, Rotunda, South Stacks, Library (the atrium), Gallery, Orrery, Grand Stair, Ledges, Star Passage,
Observatory (Nexus A), Porch, Landing (the clock landing), Faculty (Warden spawn), Portraits, North Stacks,
Herb Garden, Cellar, Stores, Hatch, Labs (Nexus B), Still, Basin.

Lanes: A main = dormitory -> grand stair (+176) -> observatory; mid = cloaks or study -> rotunda -> south stacks ->
library, then the gallery and the star passage (A) or the stores (B); B main = cloaks -> lecture hall -> rune
corridor (down to -128) -> sigil chamber -> labs. The study joins the A lane to mid, the cloak hall the B lane.
The Wardens reach mid by the north stacks (floor) or the gallery stair, A by the porch, B by the herb garden and
the cellar stair. Their rotation is the porch, the landing, the portraits and the herb garden; the one-way
teleporter (T -> t) shortens the way from A to B to about 8.6 s (route length, not measured by the rules).

Sites. A, the observatory (open, warm, 512 x 512 under the dome): the grand stair (192, main), the star passage
(160, mid), the porch (192, rotation). The telescope's pier is the one cover in the middle; two bookcases and
four columns stand round it, a desk and two instruments are crouch cover. B, the labs (tight, cool, 512 x 512):
the rune corridor (192, main), the cellar door (160, mid), the hatch (128, a drop from the stores), the north
door (192, rotation). The still, three potion racks and the condenser break the view; three benches and the
basin are crouch cover. The basin's water makes steps loud and a Storm spell electrifies it.

Skill routes (all on ``kit_skill``, P23):

1. Signature: the updraft pad in the library's south aisle lifts to the south gallery (the railing has a gap there).
2. The 220 strafe jump across the stair opening of the west gallery: from the south gallery to the star passage
   without going round the ring.
3. Crouch-jumps on three ledges (56, 112, 168) beside the grand stair: an off-angle over it.
4. From the lip of the east gallery onto the orrery's drum (160): the off-angle over both aisles of mid.
5. The hatch: a drop of 128 from the stores into the labs, and the updraft pad under it for the way back.

Set pieces: the orrery on its drum of books with ladders, the telescope under the slit of the dome, the great still
with its swan neck and condenser, the astronomical clock, the forced portal, the crystal in its ring of runes
(sigil chamber), the silver tree of the herb garden, the founder's statue (rotunda), floating candles over the
grand stair.

Light plan: ``L.INDOOR`` with minlight 84. Every room has fill light in its own colour: candlelight in the dormitory,
the study, the lecture hall and the masters' rooms, violet in the portal crypt, the rune corridor and the library,
warm at A, blue at B. The moon (pitch -40, from the north-east like the moon of the sky picture) falls through the
library's oculus and the dome's slit; spot lights stand in for it in windows it does not reach.

Real star windows exist only in the tower's outer walls: a sky brush does not hide the rooms behind it. The other
windows are pictures.

Timings, measured by the game's map rules (navmesh paths at 240 u/s): Covenant -> A 12.6 s, -> B 14.0 s, Wardens -> A
8.0 s, -> B 7.9 s, rotation 12.5 s, mid lead 0.3 s (0.2 s bunny-hopping), first contact 7.1 s, 4 engagement areas
(all early), mid detour A 3.2 s, B 3.9 s, longest sightline 2,188 u, navmesh envelope 3,240 x 3,080 u, spawn sight
0 / 0.

Bot balance: docs/design/maps-prealpha.md, section 7.
"""

from __future__ import annotations

import math
from dataclasses import replace
from typing import Sequence

from ..brushes import box, extrude, prism, stairs
from ..dressing import Style, dress, spots
from ..geometry import Brush, TexSpec, Vec3, v_centroid, v_cross, v_dot, v_norm, v_sub
from ..mapfile import MapFile, point_entity
from ..negspace import NegativeSpace, Walls
from ..prefabs.base import Frame, segment_frame, solid_between
from ..prefabs.signs import align_front
from .. import lighting as L, prefabs as P

NAME = "velthar_spire"
TITLE = "Spire of Vel'Thar"
SKY = "sky_stars"
RECIPE = replace(L.INDOOR, minlight=84)     # a little over the recipe: the many pieces of furniture shade their corners

# Floor heights: labs, the students' floor, the masters' floor, gallery and observatory.
Z_LAB, Z_HALL, Z_MASTER, Z_OBS = -128, 0, 96, 176
SKY_Z = 640
GAL_SLAB = 16

ENV_MINS = (-1632, -1888, -256)
ENV_MAXS = (1696, 1632, 704)

# Moonlight that agrees with sky_stars' large moon (azimuth 35, 40 up).
MOON = {"angle": 215, "pitch": -40, "_light": 330, "_color": (170, 190, 255), "_ambient": 90,
        "_ambient_color": (90, 90, 160)}

# Light colours.
SUNNY = (255, 226, 190)      # rooms lit by candles and hearths
NIGHT = (196, 208, 255)      # rooms lit by the moon
VIOLET = (216, 198, 255)     # rooms lit by runes
MOONBEAM = (170, 190, 255)
ALCHEMY = (110, 220, 235)
RUNE = (150, 130, 255)

# Materials.
MARBLE, BRASS, COLUMN = "vt_marble", "vt_brass", "vt_column"
BOOKS, OAK, PANEL = "vt_books", "wood_beam1", "vt_panel"
IRON, COPPER, EMBERS, AMBER = "metal_plate1", "ef_bronze", "ef_ember", "mw_candle"
GLASS = ("vt_crystal", "ef_crystal", "mw_moss", "rune_glow1", "fm_ice")
#: Where a trim texture has a clear strip, in texels from its top.
METAL_STRIP = {BRASS: 16, COPPER: 8}
BASE, FRIEZE, RUNES = ("vt_base", 64), ("vt_frieze", 64), ("vt_rune", 32)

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
LIBRARY = ("vt_herring", Walls("vt_damask", BASE, FRIEZE), "vt_coffer")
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

# Trim along the ceiling, half columns and beams (kit dressing).
CLASSIC = Style(cornice=MARBLE, shaft=COLUMN, ends=BRASS)
GILDED = Style(cornice=BRASS, shaft=COLUMN, ends=BRASS, cornice_size=12)
TIMBERED = Style(cornice=OAK, cornice_size=12, beams=OAK, beam_every=128, beam_size=16)
PLAIN = Style(cornice=MARBLE, cornice_size=12)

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
    ("labs", "hatch"), ("nook_s", "nook"), ("nook", "nook_w"), ("nook", "rot_w"), ("nook_w", "grand_lo"),
    ("rot_w", "rotunda"), ("rotunda", "rot_dome"), ("rotunda", "rot_e"), ("rotunda", "rot_n"), ("rot_n", "vest"),
    ("vest", "atr_s"), ("atr_s", "atrium"), ("atrium", "oculus"), ("atrium", "gal_w"), ("atrium", "gal_n"),
    ("atrium", "atr_n"), ("atrium", "atr_e"), ("grand_lo", "grand_hi"), ("grand_hi", "obs_s"),
    ("obs_s", "observatory"), ("gal_w", "star"), ("star", "obs_e"), ("obs_e", "observatory"), ("observatory", "dome"),
    ("observatory", "obs_n"), ("dome", "slit"), ("obs_n", "porch"), ("porch", "porch_lo"), ("porch_lo", "porch_door"),
    ("porch_door", "landing"), ("landing", "fac_w"), ("landing", "cross"), ("landing", "stair_up"),
    ("fac_w", "faculty"), ("faculty", "fac_e"), ("fac_e", "herb"), ("cross", "stair_dn"), ("cross", "herb_s"),
    ("stair_up", "gal_n"), ("stair_dn", "vest_n"), ("vest_n", "atr_n"), ("herb", "herb_s"), ("herb", "lab_stair_n"),
    ("lab_stair_n", "lab_land_n"), ("lab_land_n", "labs_n"), ("atr_e", "stores"), ("stores", "lab_stair_w"),
    ("stores", "hatch"), ("lab_stair_w", "lab_land_w"), ("lab_land_w", "labs_w"),
]

# Tall arched windows with the night sky behind them:
# room, wall, position along it, width, sill above the room's floor, height.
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
UNLIT = ("oculus", "slit", "dome", "rot_dome", "hatch", "dorm")
# Colour and strength of the rooms' fill lights.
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

# Doorways whose top is a round arch.
ARCHES = ("portal_w", "portal_e", "dorm_n", "lecture_w", "lecture_e", "nook_s", "rot_w", "rot_e", "rot_n", "obs_s",
          "gal_w", "obs_e", "obs_n", "porch_door", "fac_w", "fac_e", "labs_n", "atr_e", "labs_w", "hatch")

COV_SPAWNS = [(x, -1552) for x in (-96, -16, 64, 144, 224)]
WAR_SPAWNS = [(x, 1376) for x in (32, 112, 192, 272, 352)]
COV_EXITS = ((-320, -1600), (448, -1504))  # to the dormitory, to the cloak hall
WAR_EXITS = ((-160, 1408), (544, 1408))    # to the clock landing, to the herb garden
SITE_A = ((-1376, 208, Z_OBS), (-864, 720, Z_OBS + 128))
SITE_B = ((960, -144, Z_LAB), (1472, 368, Z_LAB + 128))

# info_nav_hint rows (kind, team, x, y, z = the floor).
HINTS = [
    (P.PLANT, P.BOTH, -1120, 400, Z_OBS), (P.PLANT, P.BOTH, -960, 640, Z_OBS),
    (P.COVER, P.WARDENS, -790, 850, Z_OBS), (P.COVER, P.WARDENS, -1450, 850, Z_OBS),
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
    m = MapFile(TITLE)
    ns = negative_space()
    m.world(ns.build())
    L.apply(m, RECIPE)
    m.add(point_entity("light_environment", (0, 0, 600), **MOON))
    L.map_params(m, RECIPE, (0, 0, 420), SKY)
    _game(m)
    _stairs(m)
    _doors_and_windows(m, ns)
    _portal(m, ns)
    _dorm(m, ns)
    _cloaks(m, ns)
    _lecture(m, ns)
    _rune_lane(m, ns)
    _study(m, ns)
    _rotunda(m, ns)
    _atrium(m, ns)
    _orrery(m)
    _grand_stair(m, ns)
    _observatory(m, ns)
    _telescope(m)
    _warden_side(m, ns)
    _herb_garden(m, ns)
    _stores(m, ns)
    _labs(m, ns)
    _still(m)
    _fills(m, ns)
    _steady_flames(m)
    _small_books(m)
    _off_luxel_edges(m)
    return m


# ---------------------------------------------------------------------------
# Shapes the kit does not have
# ---------------------------------------------------------------------------

def _smooth(brushes: list[Brush]) -> list[Brush]:
    """Round metalwork without the bands of the trim textures: every brush shows a clear strip of its
    texture, blown up four times."""
    for b in brushes:
        centre = v_centroid(b.vertices)
        for face in b.faces:
            if face.texture in METAL_STRIP:
                face.scale_u = face.scale_v = 4.0
                face.v_offset = METAL_STRIP[face.texture] - v_dot(centre, face.v_axis) / 4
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


def _pipe(points: Sequence[Sequence[float]], radius: float, texture: TexSpec, sides: int = 8) -> list[Brush]:
    """A bent pipe through ``points`` with mitred joints."""
    dirs = [v_norm(v_sub(b, a)) for a, b in zip(points, points[1:])]
    side = v_norm(v_cross(dirs[0], (0, 0, 1))) if abs(dirs[0][2]) < 0.99 else (1.0, 0.0, 0.0)
    up = v_cross(side, dirs[0])
    ring = [tuple(points[0][k] + radius * (math.cos(t) * side[k] + math.sin(t) * up[k]) for k in range(3))
            for t in (2 * math.pi * (i + 0.5) / sides for i in range(sides))]
    out = []
    for i, d in enumerate(dirs):
        after = dirs[min(i + 1, len(dirs) - 1)]
        n = v_norm(tuple(d[k] + after[k] for k in range(3)))      # the plane of the joint halves the angle
        nxt = []
        for p in ring:
            t = sum((points[i + 1][k] - p[k]) * n[k] for k in range(3)) / sum(d[k] * n[k] for k in range(3))
            nxt.append(tuple(p[k] + t * d[k] for k in range(3)))
        out.append(solid_between(ring, nxt, texture))
        ring = nxt
    return _smooth(out)


def _ring(centre: Sequence[float], radius: float, width: float, thick: float, texture: TexSpec, tilt: float = 0,
          yaw: float = 0, parts: int = 24) -> list[Brush]:
    """A flat band bent to a circle round ``centre``: ``width`` along the radius (inwards from ``radius``),
    ``thick`` across, its plane turned by ``yaw`` and tilted by ``tilt`` degrees (90: upright)."""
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
    return [_tube((x, y, z + z0), (x, y, z + z1), r0, r1, texture, sides)
            for (r0, z0), (r1, z1) in zip(rows, rows[1:])]


def _wall_disc(centre: Sequence[float], facing: str, texture: str, size: float, depth: float = 4) -> P.Prefab:
    """A round picture texture on a wall, ``size`` across; ``centre`` is on the wall face."""
    f = Frame((centre[0], centre[1], centre[2] - size / 2), facing)
    r = 0.485 * size
    poly = [(r * math.cos(2 * math.pi * i / 24), size / 2 + r * math.sin(2 * math.pi * i / 24)) for i in range(24)]
    brush = f.prism_s(poly, 0, depth, {f.front: texture, "all": BRASS})
    front = next(fc for fc in brush.faces if tuple(round(c) for c in fc.normal) == (*f.d, 0))
    align_front(front, f, size / 2, size, size / 256 if texture.endswith("_medal") else size / 128)
    return P.Prefab(detail=[brush])


def _wrap(brush: Brush, top: float | None = None) -> Brush:
    """Texture axes along the walls of a many-sided block instead of the world axes, so nothing is
    stretched on its slanting sides; ``top``: the height where a band texture has its upper edge."""
    for face in brush.faces:
        nx, ny, nz = face.normal
        if abs(nz) < 1e-6 and min(abs(nx), abs(ny)) > 1e-6:
            face.u_axis, face.v_axis = (-ny, nx, 0.0), (0.0, 0.0, -1.0)
        if abs(nz) < 1e-6 and top is not None:
            face.v_offset = top
    return brush


def _cut_corners(m: MapFile, ns: NegativeSpace, room: str, size: float, corners: str = "sw se nw ne") -> None:
    """Fill corners of a room at 45 degrees with its own wall bands: an eight-sided room."""
    r = ns.get(room)
    for c in corners.split():
        x, dx = (r.mins[0], size) if c[1] == "w" else (r.maxs[0], -size)
        y, dy = (r.mins[1], size) if c[0] == "s" else (r.maxs[1], -size)
        for lo, hi, texture, band in r.wall_spans():
            foot = lo - 8 if lo == r.mins[2] else lo         # rooted in the floor: it is a wall, not a block on it
            wedge = extrude([(x, y), (x + dx, y), (x, y + dy)], "z", foot, hi, texture)
            m.world(_wrap(wedge, hi if band else None))


def _rail(a: Sequence[float], b: Sequence[float]) -> P.Prefab:
    """A wrought brass railing, 40 high: bars that hide nobody, a hand rail, posts and a clip brush."""
    f, length = segment_frame(a, b)
    bars = f.box(0, length, -0.5, 0.5, 0, 36, {f.left: "{vt_rail", f.right: "{vt_rail", "all": "skip"})
    for face in bars.faces:
        face.scale_u = face.scale_v = 0.5625
        face.v_offset = (f.origin[2] + 36) / 0.5625
    det = [f.box(0, length, -3, 3, 36, 40, BRASS)] + [f.box(s - 4, s + 4, -4, 4, 0, 44, BRASS) for s in (4, length - 4)]
    return P.Prefab(world=[f.box(0, length, -4, 4, 0, 40, "clip")], detail=_smooth(det), ghost=[bars])


def _case(x0: float, y0: float, x1: float, y1: float, z: float) -> P.Prefab:
    """A bookcase that stands free, 96 high: books on its long sides, oak ends, a cornice."""
    sides = ("+y", "-y") if x1 - x0 >= y1 - y0 else ("+x", "-x")
    tex = {sides[0]: BOOKS, sides[1]: BOOKS, "all": OAK}
    return P.Prefab(detail=[box((x0, y0, z), (x1, y1, z + 88), tex),
                            box((x0 - 3, y0 - 3, z + 88), (x1 + 3, y1 + 3, z + 96), OAK)])


def _block(x0: float, y0: float, x1: float, y1: float, z: float, height: float, body: str, top: str) -> P.Prefab:
    """A solid piece of furniture with a top board 2 proud."""
    return P.Prefab(detail=[box((x0, y0, z), (x1, y1, z + height - 4), body),
                            box((x0 - 2, y0 - 2, z + height - 4), (x1 + 2, y1 + 2, z + height), top)])


def _lantern(x: float, y: float, z: float, drop: float, value: int = 150) -> P.Prefab:
    """A brass lantern of amber glass hanging ``drop`` below the ceiling point."""
    dim = replace(RECIPE, fixtures={"lantern": L.Fixture(value, 0.6)})      # 150: they hang low, no hot spots
    return P.hanging_lantern((x, y, z), drop, dim, L.CANDLE, IRON, AMBER)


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


# ---------------------------------------------------------------------------
# Rules of the game, stairs, openings
# ---------------------------------------------------------------------------

def _game(m: MapFile) -> None:
    P.merge([
        P.spawns("covenant", COV_SPAWNS, COV_EXITS), P.buy_zone((-288, -1712, 0), (416, -1392, 128), "covenant"),
        P.spawns("wardens", WAR_SPAWNS, WAR_EXITS, Z_MASTER),
        P.buy_zone((-128, 1216, Z_MASTER), (512, 1536, Z_MASTER + 128), "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"), P.sandbox_start((64, -1470, 0), 90), P.hints(HINTS),
    ]).place(m)


def _flight(m: MapFile, base: Vec3, facing: str, width: float, count: int, runner: str | None = None) -> None:
    """A flight of 16 x 24 steps; ``runner`` lays a carpet down its middle half."""
    if not runner:
        m.world(stairs(base, facing, width, 16, 24, count, MARBLE))
        return
    f = Frame(base, facing)
    q = width / 4
    for t0, t1, top in ((-width / 2, -q, MARBLE), (-q, q, runner), (q, width / 2, MARBLE)):
        for i in range(count):
            m.world(f.box(i * 24, (i + 1) * 24, t0, t1, 0, (i + 1) * 16, {"top": top, f.back: top, "all": MARBLE}))


def _stairs(m: MapFile) -> None:
    _flight(m, (-1328, -560, 0), "+y", 256, 11, "vt_carpet")
    _flight(m, (1504, -1248, Z_LAB), "-y", 192, 8)
    _flight(m, (688, 64, Z_LAB), "-y", 224, 8)
    _flight(m, (976, 752, Z_LAB), "+y", 224, 14)
    _flight(m, (-16, 720, 0), "+y", 192, 6, "vt_carpet")
    _flight(m, (-256, 832, Z_MASTER), "-y", 128, 5, "vt_carpet")
    _flight(m, (-704, 1104, Z_MASTER), "-x", 224, 5, "vt_carpet")
    _flight(m, (-376, -260, 0), "+y", 144, 11, "vt_carpet")
    # The long stairs down get a ceiling that follows them.
    m.world([extrude([(-1440, 176), (-1216, 176), (-1216, 80)], "x", 1408, 1600, "vt_plaster"),
             extrude([(1088, 320), (752, 320), (752, 80)], "x", 864, 1088, "vt_plaster"),
             extrude([(-128, 192), (64, 192), (64, 64)], "x", 576, 800, "vt_plaster")])


def _doors_and_windows(m: MapFile, ns: NegativeSpace) -> None:
    out = []
    for name in ARCHES:
        a = ns.get(name)
        dx, dy = a.maxs[0] - a.mins[0], a.maxs[1] - a.mins[1]
        across = "x" if dx > dy else "y"
        width, depth = (dx, dy) if across == "x" else (dy, dx)
        height = a.maxs[2] - a.mins[2]
        centre = ((a.mins[0] + a.maxs[0]) / 2, (a.mins[1] + a.maxs[1]) / 2, a.mins[2])
        out += [P.arch(centre, across, width, height - width / 2, height, depth, wall=MARBLE, trim=MARBLE),
                P.door_frame(centre, across, width, height, depth, MARBLE, trim=12, protrude=6)]
    for row in WINDOWS:
        out.append(_night_window(m, row))
    P.merge(out).place(m)


def _night_window(m: MapFile, row: tuple) -> P.Prefab:
    """Stars behind an arched, mullioned window: a sky brush at the back of the alcove."""
    room, side, along, width, sill, height = row
    mins, maxs = _window_air(row)
    facing = {"-x": "+x", "+x": "-x", "-y": "+y", "+y": "-y"}[side]
    k = 0 if side[1] == "x" else 1
    plane = maxs[k] if side[0] == "-" else mins[k]
    f = Frame((plane, along, mins[2]) if k == 0 else (along, plane, mins[2]), facing)
    hw = width / 2
    m.world(f.box(-WINDOW_DEPTH, 8 - WINDOW_DEPTH, -hw, hw, 0, height, SKY))
    det = [f.box(8 - WINDOW_DEPTH, 10, -hw, hw, 0, 6, MARBLE), f.box(0, 10, -hw - 12, hw + 12, -10, 0, MARBLE),
           f.box(0, 5, -hw - 10, -hw, 0, height + 10, MARBLE), f.box(0, 5, hw, hw + 10, 0, height + 10, MARBLE),
           f.box(0, 5, -hw, hw, height, height + 10, MARBLE)]
    for t in ((0,) if width < 96 else (-width / 6, width / 6)):
        det.append(f.box(-22, -18, t - 2, t + 2, 0, height, BRASS))
    for z in range(40, int(height - hw) + 1, 40):
        det.append(f.box(-22, -18, -hw, hw, z - 1.5, z + 1.5, BRASS))
    depth = WINDOW_DEPTH - 8
    return P.Prefab(detail=det) + P.arch(f.pt(-depth / 2, 0, 0), "y" if k == 0 else "x", width, height - hw, height,
                                         depth, wall=MARBLE, trim=MARBLE)


def _painted_window(wall: Sequence[float], facing: str, height: float) -> P.Prefab:
    """A window picture (it glows by itself) in a stone frame, for walls with a room behind them."""
    f = Frame(wall, facing)
    hw = height / 4
    det = [f.box(0, 12, -hw - 14, hw + 14, -12, 0, MARBLE), f.box(0, 8, -hw - 10, -hw, 0, height + 10, MARBLE),
           f.box(0, 8, hw, hw + 10, 0, height + 10, MARBLE), f.box(0, 8, -hw, hw, height, height + 10, MARBLE)]
    return P.hanging(wall, facing, "vt_window", height) + P.Prefab(detail=det)


def _fills(m: MapFile, ns: NegativeSpace) -> None:
    """Base light of every room in its own colour temperature."""
    for a in ns.air:
        if a.name.startswith("win_") or a.name in UNLIT:
            continue
        colour, value = FILL.get(a.name, (L.NEUTRAL, 120))       # doorways get most of their light from the rooms
        L.fill_lights(m, a.mins, a.maxs, _fill(value), colour)


def _fill(value: int) -> L.Recipe:
    return replace(RECIPE, fill=L.Fixture(value, 0.45))


def _steady_flames(m: MapFile) -> None:
    """Lanterns and candles burn steadily here: a face holds four light styles, and halls with torches,
    lanterns, candles and pads would need five."""
    for e in m.entities:
        if e.classname == "light" and e.keys.get("style") in (str(L.STYLE_LANTERN), str(L.STYLE_CANDLE)):
            del e.keys["style"]


def _small_books(m: MapFile) -> None:
    """Book spines at half size: shelves 32 apart read as books, 64 apart as doors."""
    for e in m.all_entities():
        for face in (f for b in e.brushes for f in b.faces if f.texture == BOOKS):
            face.scale_u, face.scale_v = face.scale_u / 2, face.scale_v / 2
            face.u_offset, face.v_offset = face.u_offset * 2, face.v_offset * 2


def _off_luxel_edges(m: MapFile) -> None:
    """Shift every scaled or slanted picture by a tenth of a texel. One that is fitted exactly to its face ends on
    a lightmap sample, where rounding makes the light tool and the map bridge disagree about its size."""
    for e in m.all_entities():
        for face in (f for b in e.brushes for f in b.faces):
            slanted = max(map(abs, face.u_axis)) < 1
            if slanted or not {abs(face.scale_u), abs(face.scale_v)} <= {0.5, 1.0, 2.0, 4.0}:
                face.u_offset += 0.1
                face.v_offset += 0.1


def _hang(ns: NegativeSpace, room: str, texture: str, height: float, spacing: float,
          sides: str = "") -> P.Prefab:
    """The same picture on every free stretch of a room's walls (``sides`` limits them)."""
    width = height / 2 if texture != "fm_chart" else height
    return P.merge(P.hanging((x, y, z), f, texture, height)
                   for x, y, z, f in spots(ns, room, width, 104, height, spacing, sides))


def _ribs(ns: NegativeSpace, name: str, places: Sequence[float], depth: float = 16, piers: bool = True) -> P.Prefab:
    """Round marble arches across the passage ``name`` at ``places`` along it, on piers or on corbels."""
    a = ns.get(name)
    along = 0 if a.maxs[0] - a.mins[0] > a.maxs[1] - a.mins[1] else 1
    lo, hi, height = a.mins[1 - along], a.maxs[1 - along], a.maxs[2] - a.mins[2]
    width = hi - lo - 16
    spring = height - 8 - width / 2         # 8 of stone over the crown
    out = P.Prefab()
    for s in places:
        c = (s, (lo + hi) / 2, a.mins[2]) if along == 0 else ((lo + hi) / 2, s, a.mins[2])
        out += P.arch(c, "y" if along == 0 else "x", width, spring, height, depth, wall=MARBLE, trim=MARBLE)
        foot = a.mins[2] + (0 if piers else spring - 14)
        for t0 in (lo, hi - 8):
            p0, p1 = [s - depth / 2, t0], [s + depth / 2, t0 + 8]
            if along == 1:
                p0.reverse(), p1.reverse()
            out.detail.append(box((*p0, foot), (*p1, a.maxs[2]), MARBLE))
    return out


def _stair_ribs(x: tuple[float, float], floor: Sequence[tuple], ceiling: Sequence[tuple],
                places: Sequence[float]) -> P.Prefab:
    """Marble arches over a stair whose ceiling slopes with it. ``floor`` and ``ceiling``: two (y, z) points each."""
    def at(line: Sequence[tuple], y: float) -> float:
        (y0, z0), (y1, z1) = line
        return z0 + (y - y0) * (z1 - z0) / (y1 - y0)

    out = P.Prefab()
    width = x[1] - x[0] - 16
    for y in places:
        z = round(at(floor, y))
        top = round(at(ceiling, y)) - z + 8         # a flat head in a sloping ceiling: sunk in, so no gap shows
        out += P.arch(((x[0] + x[1]) / 2, y, z), "x", width, top - 8 - width / 2, top, 16, wall=MARBLE, trim=MARBLE)
        out.detail += [box((x0, y - 8, z), (x0 + 8, y + 8, z + top), MARBLE) for x0 in (x[0], x[1] - 8)]
    return out


def _rune_strip(a: Sequence[float], b: Sequence[float]) -> P.Prefab:
    """A glowing line of runes let into the floor from ``a`` to ``b``: the way to the labs."""
    f, length = segment_frame(a, b)
    slab = f.box(0, length, -16, 16, 0, 1, {"top": "vt_rune", "all": MARBLE})
    top = next(fc for fc in slab.faces if fc.normal[2] > 0.5)
    top.u_axis, top.v_axis = (*f.d, 0.0), (-f.p[0], -f.p[1], 0.0)
    left = f.pt(0, 16, 0)
    top.v_offset = left[0] * f.p[0] + left[1] * f.p[1]
    return P.Prefab(detail=[slab])


# ---------------------------------------------------------------------------
# The Covenant's side
# ---------------------------------------------------------------------------

def _portal(m: MapFile, ns: NegativeSpace) -> None:
    """The crypt where the Covenant steps out of a portal it has forced open."""
    y = -1712
    gate = P.Prefab(world=[box((-64, y, 0), (192, y + 80, 8), MARBLE), box((-40, y, 8), (168, y + 64, 16), MARBLE)],
                    detail=_ring((64, y + 20, 120), 104, 20, 24, COLUMN, tilt=90, parts=16))
    for i in range(8):
        a = math.radians(45 * i)
        stud = [(64 + 94 * math.cos(a) + 9 * math.cos(a + t), 120 + 94 * math.sin(a) + 9 * math.sin(a + t))
                for t in (0, math.pi / 2, math.pi, -math.pi / 2)]
        gate.detail.append(extrude(stud, "y", y + 30, y + 38, "vt_crystal"))
    for x in (-104, 232):
        gate.detail += [_tube((x, y + 36, 0), (x, y + 36, 144), 18, 11, MARBLE, 4),
                        _tube((x, y + 36, 144), (x, y + 36, 164), 11, 1, "vt_crystal", 4)]
    P.merge([
        gate, _wall_disc((64, y, 120), "+y", "kit_tele", 180), dress(ns, "portal", replace(CLASSIC, shaft=None)),
        *(P.wall_shaft((x, wy, 0), f, 256, 32, 12, COLUMN, BRASS) for x, wy, f in
          ((-180, y, "+y"), (308, y, "+y"), (-32, -1392, "-y"), (160, -1392, "-y"))),
        _glow((64, y + 72, 120), (170, 100, 255), 230, 0.6, 1.8, L.STYLE_PULSE),
        P.floor_inlay((64, -1520, 0), "ak_rug", 96, "+y"),
        P.banner((-160, -1392, 104), "-y", "covenant"), P.banner((288, -1392, 104), "-y", "covenant"),
        P.hanging((64, -1392, 104), "-y", "vt_tapestry", 128),
        P.brazier((-252, -1428, 0), RECIPE), P.brazier((380, -1676, 0), RECIPE),
        P.crystals((-250, -1676, 0), size=0.55, colour=None), P.cobweb((416, -1392, 240), "-x", 56),
    ]).place(m)


def _bed(head: Sequence[float], facing: str, blanket: str) -> P.Prefab:
    """A student's four-poster: ``head`` is the wall foot behind the pillow."""
    f = Frame(head, facing)
    det = [f.box(0, 96, -26, 26, 0, 24, OAK), f.box(5, 94, -24, 24, 24, 32, blanket),
           f.box(0, 5, -28, 28, 0, 96, PANEL), f.box(6, 20, -16, 16, 32, 37, "plaster1"),
           f.box(0, 98, -30, 30, 120, 126, OAK)]
    for t in (-28, 24):
        det.append(f.box(92, 96, t, t + 4, 0, 120, OAK))
    drapes = [f.box(0, 98, -30, -28, 106, 120, blanket), f.box(0, 98, 28, 30, 106, 120, blanket),
              f.box(96, 98, -28, 28, 106, 120, blanket)]
    return P.Prefab(detail=det, ghost=drapes)


def _desk(x0: float, y0: float, x1: float, y1: float, z: float = 0, lamp: bool = True) -> P.Prefab:
    """A writing desk, 40 high (crouch cover), with an open book and candles."""
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    out = _block(x0, y0, x1, y1, z, 40, PANEL, "vt_parquet")
    out.ghost = [box((cx - 26, cy - 7, z + 40), (cx - 14, cy + 7, z + 42), "plaster1"),
                 box((cx - 13, cy - 7, z + 40), (cx - 1, cy + 7, z + 42), "plaster1")]
    small = replace(RECIPE, fixtures={"candles": L.Fixture(110, 0.8)})
    return out + P.candles((cx + 16, cy, z + 40), small) if lamp else out


def _spyglass(x: float, y: float, z: float) -> P.Prefab:
    """A student's own telescope on three legs, 40 high to the joint."""
    legs = [_tube((x + 20 * math.cos(a), y + 20 * math.sin(a), z), (x, y, z + 42), 2.5, 2.5, OAK, 6)
            for a in (math.radians(30 + 120 * i) for i in range(3))]
    legs += _pipe([(x + 10, y + 22, z + 34), (x - 16, y - 35, z + 62)], 5, BRASS)
    return P.Prefab(detail=legs)


def _dorm(m: MapFile, ns: NegativeSpace) -> None:
    """The students' dormitory: three bays, their dividing walls offset, so the lane winds."""
    m.world([box((-816, -1568, 0), (-784, -1184, 256), PANEL), box((-1040, -1760, 0), (-1008, -1376, 256), PANEL)])
    beds = [((-1280, y, 0), "+x", c) for y, c in ((-1696, "vt_carpet"), (-1512, "fm_blueboard"), (-1336, "vt_carpet"))]
    beds += [((-730, -1184, 0), "-y", "fm_blueboard"), ((-424, -1184, 0), "-y", "vt_carpet")]
    for x0, x1, value in ((-1280, -1040, 190), (-1008, -816, 215), (-784, -352, 228)):
        L.fill_lights(m, (x0, -1760, 0), (x1, -1184, 256), _fill(value), SUNNY)
    P.merge([_bed(*b) for b in beds] + [
        dress(ns, "dorm", TIMBERED), _desk(-500, -1450, -404, -1386), _desk(-968, -1756, -856, -1712),
        _desk(-448, -1756, -368, -1716, lamp=False), _spyglass(-640, -1700, 0), _desk(-690, -1360, -626, -1264),
        P.floor_inlay((-452, -1420, 0), "vt_rug", 128, "+x"),
        P.floor_inlay((-1160, -1424, 0), "vt_rug", 96, "+y"), P.floor_inlay((-912, -1480, 0), "ak_rug", 96, "+y"),
        P.bookshelf((-816, -1400, 0), "-x", 160, 144), P.bookshelf((-1008, -1500, 0), "+x", 160, 144),
        P.hanging((-784, -1420, 104), "+x", "vt_tapestry", 128),
        P.hanging((-352, -1300, 104), "-x", "vt_tapestry", 128),
        P.hanging((-912, -1184, 104), "-y", "vt_relief", 128),
        P.crate((-1090, -1735, 0), 40, 40, "fm_crate"), P.crate((-376, -1270, 0), 40, 40, "fm_crate"),
        _lantern(-568, -1560, 256, 72), _lantern(-912, -1300, 256, 72),
        _lantern(-1110, -1424, 256, 72),
    ]).place(m)


def _wardrobe(wall: Sequence[float], facing: str) -> P.Prefab:
    """A wardrobe of two doors against a wall: standing cover, 28 deep."""
    f = Frame(wall, facing)
    out = P.Prefab(detail=[f.box(0, 24, -68, 68, 0, 128, OAK), f.box(0, 30, -72, 72, 128, 136, OAK)])
    for t in (-33, 33):
        out += P.hanging(f.pt(24, t, 0), facing, "door_wood1", 128)
    return out


def _cloaks(m: MapFile, ns: NegativeSpace) -> None:
    """The cloak hall: the long passage between the spawn, the rotunda and the lecture hall."""
    a = ns.get("cloaks")
    P.merge([
        P.vault_ribs(a.mins, a.maxs, "x", 144, rise=56, texture=MARBLE), P.plaque((672, -1026, 64), "-x", "B"),
        _wardrobe((672, -1340, 0), "-x"),
        _wardrobe((672, -920, 0), "-x"), _hang(ns, "cloaks", "vt_tapestry", 96, 300, "-x"),
        P.hanging((576, -800, 104), "-y", "vt_relief", 88), P.hanging((576, -1664, 104), "+y", "mw_glass", 96),
        P.floor_inlay((576, -1540, 0), "vt_rug", 112, "+y"), P.floor_inlay((576, -1240, 0), "vt_rug", 112, "+y"),
        P.floor_inlay((576, -940, 0), "vt_rug", 112, "+y"), _potted((508, -1636, 0)),
        _lantern(576, -1480, 224, 40), _lantern(576, -1184, 224, 40),
        _lantern(576, -896, 224, 40), P.bench((496, -1180, 0), "+x", 160),
    ]).place(m)


def _lecture(m: MapFile, ns: NegativeSpace) -> None:
    """The lecture hall: three tiers of desks look at a star chart and a globe on the stage."""
    tiers = [box((736, -1696, 0), (1000 - 88 * i, -1296, 16 * (i + 1)), {"top": "vt_parquet", "all": PANEL})
             for i in range(3)]
    stage = box((1160, -1440, 0), (1248, -1088, 16), {"top": "vt_parquet", "all": PANEL})
    globe = P.Prefab(detail=[prism((1204, -1128), 26, 8, 16, 56, PANEL)] + _ball((1204, -1128, 88), 26, "fm_ice"),
                     ghost=_ring((1204, -1128, 88), 36, 6, 6, BRASS, 0, 0, 12))
    desks = [_block(964 - 88 * i, y0, 988 - 88 * i, y1, 16 * (i + 1), 40, PANEL, "vt_parquet")
             for i in range(3) for y0, y1 in ((-1680, -1528), (-1472, -1320))]
    board = P.decal((1248, -1264, 104), "-x", "vt_stars", 208, 120, 4, OAK)
    P.merge(desks + [
        P.Prefab(world=[*tiers, stage]), globe, board, dress(ns, "lecture", replace(CLASSIC, shaft=None)),
        _block(1176, -1424, 1204, -1376, 16, 40, PANEL, "vt_parquet"), P.candles((1190, -1400, 56), RECIPE),
        P.hanging((900, -1024, 104), "-y", "fm_chart", 128), P.hanging((1100, -1024, 104), "-y", "vt_tapestry", 152),
        P.hanging((736, -1400, 120), "+x", "vt_relief", 128), P.hanging((736, -1560, 120), "+x", "vt_relief", 128),
        P.chandelier((1010, -1320, 288), 72, 48, RECIPE), P.bookshelf((800, -1024, 0), "-y", 112, 144),
    ]).place(m)


def _rune_lane(m: MapFile, ns: NegativeSpace) -> None:
    """The rune corridor down to the labs and the sigil chamber at its bend."""
    z = Z_LAB
    x, y = 1392, -784
    pylon = P.Prefab(world=[prism((x, y), 56, 8, z, z + 16, MARBLE), prism((x, y), 44, 8, z + 16, z + 88, "vt_damask"),
                            prism((x, y), 52, 8, z + 88, z + 96, BRASS)],
                     ghost=_ring((x, y, z + 150), 84, 6, 24, "vt_rune", 0, 0, 16))
    _cut_corners(m, ns, "sigil", 96, "sw ne")
    P.merge([
        pylon, P.crystals((x, y, z + 96), size=1.15, colour=RUNE, recipe=RECIPE),
        P.floor_inlay((x, y, z), "vt_medal", 304, "+y", disc=True),
        _ribs(ns, "rune_s", (-1152, -1024), 24, False), _ribs(ns, "rune_n", (-584, -456, -328), 24, False),
        _rune_strip((1504, -1244, z), (1504, -962, z)),
        _rune_strip((1280, -606, z), (1280, -306, z)),
        P.arch((1504, -1452, 0), "x", 192, 112, 208, 24, wall=MARBLE, trim=MARBLE),
        _stair_ribs((1408, 1600), ((-1440, 0), (-1248, z)), ((-1440, 176), (-1216, 80)), (-1370, -1290)),
        _hang(ns, "sigil", "vt_relief", 96, 160), P.arcane_lantern((1600, -1090, z + 150), "-x", RECIPE, RUNE),
        P.arcane_lantern((1184, -456, z + 140), "+x", RECIPE, RUNE),
        P.arcane_lantern((1312, -1456, 140), "+x", RECIPE, RUNE),
        P.hanging((1600, -1568, 96), "-x", "vt_tapestry", 96), P.statue((1560, -1656, 0), "-x", "mage", MARBLE, BRASS),
        _lantern(1440, -1560, 208, 48),
    ]).place(m)


# ---------------------------------------------------------------------------
# The Covenant's half of mid
# ---------------------------------------------------------------------------

def _hearth(wall: Sequence[float], facing: str, height: float) -> P.Prefab:
    """A fireplace with a mantel and a chimney breast up to the ceiling (``height``)."""
    f = Frame(wall, facing)
    det = [f.box(0, 36, -60, -34, 0, 88, MARBLE), f.box(0, 36, 34, 60, 0, 88, MARBLE),
           f.box(0, 6, -34, 34, 0, 88, "ef_brick"), f.box(0, 42, -66, 66, 88, 100, MARBLE),
           f.box(0, 30, -50, 50, 100, height, "stone_brick1"), f.box(6, 34, -34, 34, 0, 6, "ef_brick"),
           f.box(8, 28, -26, 26, 6, 14, EMBERS),
           _tube(f.pt(12, -22, 18), f.pt(24, 20, 18), 5, 5, OAK, 6),
           _tube(f.pt(22, -20, 24), f.pt(12, 18, 26), 4, 4, OAK, 6)]
    pos = f.pt(44, 0, 44)
    out = P.Prefab(detail=det, entities=[point_entity("ambient_sound", pos, noise="world/torch_loop", volume=0.6,
                                                      radius=448)])
    return out + _glow(pos, L.TORCH, 220, 0.6, 0.9, L.STYLE_TORCH)


def _armchair(floor: Sequence[float], facing: str) -> P.Prefab:
    """A padded chair whose back is 40 high (crouch cover)."""
    f = Frame(floor, facing)
    return P.Prefab(detail=[f.box(-20, 20, -14, 14, 0, 16, "vt_carpet"), f.box(-26, -16, -22, 22, 0, 40, "vt_carpet"),
                            f.box(-16, 20, -22, -14, 0, 26, OAK), f.box(-16, 20, 14, 22, 0, 26, OAK)])


def _study(m: MapFile, ns: NegativeSpace) -> None:
    """The students' study: a hearth, chairs and shelves; the crossing of the A lane and mid."""
    P.merge([
        _hearth((-576, -768, 0), "-y", 208), P.hanging((-576, -798, 110), "-y", "fm_chart", 80),
        _armchair((-700, -806, 0), "+x"), _armchair((-452, -806, 0), "-x"),
        P.floor_inlay((-576, -936, 0), "vt_rug", 112, "+x"), dress(ns, "nook", replace(TIMBERED, beam_every=96)),
        P.bookshelf((-696, -1120, 0), "+y", 72, 144), P.bookshelf((-456, -1120, 0), "+y", 72, 144),
        _lantern(-576, -1000, 208, 40), _ribs(ns, "nook_w", (-1112, -928, -744)),
        P.hanging((-1020, -864, 104), "-y", "vt_relief", 64), P.hanging((-836, -1024, 104), "+y", "vt_relief", 64),
        P.plaque((-736, -1070, 64), "+x", "A"), _lantern(-1020, -944, 176, 32), _lantern(-836, -944, 176, 32),
    ]).place(m)


def _rotunda(m: MapFile, ns: NegativeSpace) -> None:
    """The founder's rotunda: an eight-sided hall round the statue of the first archmage."""
    _cut_corners(m, ns, "rotunda", 128)
    _cut_corners(m, ns, "rot_dome", 94)
    cx, cy = 0, -880
    plinth = P.Prefab(world=[prism((cx, cy), 80, 8, 0, 12, MARBLE), prism((cx, cy), 68, 8, 12, 40, "vt_damask")])
    posts = [(-224, -648), (224, -648), (344, -768), (344, -992), (224, -1112), (-224, -1112), (-344, -992),
             (-344, -768)]
    P.merge([P.column(p, 13, 0, 336, COLUMN, BRASS) for p in posts] + [
        plinth, P.statue((cx, cy, 40), "+x", "mage", MARBLE, BRASS, "vt_damask", 1.5),
        P.floor_inlay((cx, cy, 0), "vt_medal", 400, "+x", disc=True),
        P.Prefab(ghost=_ring((cx, cy, 333), 180, 18, 14, BRASS)),
        P.hanging((-128, -1120, 104), "+y", "vt_relief", 128), P.hanging((128, -1120, 104), "+y", "vt_relief", 128),
        P.hanging((0, -1120, 104), "+y", "vt_tapestry", 160), P.hanging((-136, -640, 104), "-y", "vt_tapestry", 144),
        _potted((-128, -1096, 0)), _potted((128, -1096, 0)),
        P.wall_torch((-190, -640, 176), "-y", RECIPE), P.wall_torch((196, -640, 176), "-y", RECIPE),
        P.wall_torch((-190, -1120, 176), "+y", RECIPE), P.wall_torch((190, -1120, 176), "+y", RECIPE),
        _glow((cx, cy, 396), MOONBEAM, 200, 0.6, 1.0),
        _lantern(-64, -544, 192, 36), _lantern(-224, -544, 192, 36),
        P.door_frame((-192, -464, 0), "x", 192, 160, 32, MARBLE, 12, 6),
    ]).place(m)


# ---------------------------------------------------------------------------
# Mid: the library atrium
# ---------------------------------------------------------------------------

def _atrium(m: MapFile, ns: NegativeSpace) -> None:
    """The library: an eight-sided well of books, a ring gallery, the stack core that holds the orrery."""
    _cut_corners(m, ns, "atrium", 96)
    slab = {"top": "vt_parquet", "bottom": "wood_plank1", "all": BRASS}
    z0, z1 = Z_OBS - GAL_SLAB, Z_OBS
    m.world([box((-448, 4, z0), (-304, 448, z1), slab), box((-448, -448, z0), (-304, -216, z1), slab),
             box((-304, 304, z0), (448, 448, z1), slab), box((304, -448, z0), (448, 304, z1), slab),
             box((-304, -448, z0), (304, -304, z1), slab), box((292, -48, z0), (304, 48, z1), slab)])
    # Two walls of shelves carry the gallery and tie into the core: mid is two aisles.
    shelf = {"+y": BOOKS, "-y": BOOKS, "all": OAK}
    fin = {"+x": BOOKS, "-x": BOOKS, "all": OAK}
    m.world([box((-208, -336, 0), (144, -304, z0), shelf), box((-24, -304, 0), (24, -132, 144), fin),
             box((-144, 304, 0), (208, 336, z0), shelf), box((-24, 132, 0), (24, 304, 144), fin)])
    _atrium_gallery(m)
    P.merge([
        dress(ns, "atrium", replace(GILDED, shaft=None)),
        P.Prefab(ghost=_ring((0, 0, 446), 216, 22, 16, BRASS, parts=32)),
        P.jump_pad((96, -240, 0), 224, 96, RECIPE),
        P.bookshelf((448, -48, 0), "-x", 192, 144), P.bookshelf((448, 176, 0), "-x", 192, 144),
        P.bookshelf((-24, 448, 0), "-y", 256, 144), P.bookshelf((-448, 136, 0), "+x", 224, 144),
        P.decal((128, -448, 0), "+y", BOOKS, 256, 144, 4, OAK),
        _desk(-108, 176, -44, 276), _desk(48, 176, 112, 276),
        P.door_frame((240, 480, 0), "x", 192, 160, 64, MARBLE, 12, 6),
        *(_lantern(x, y, z0, 26, 190) for x, y in
          ((376, -60), (376, 260), (-376, 300), (-90, 392), (120, 392), (-190, -392), (40, -392), (300, -392))),
    ]).place(m)


def _atrium_gallery(m: MapFile) -> None:
    """The ring gallery: arches and columns below, railings, shelves, tapestries and the skill routes above."""
    z = Z_OBS
    P.merge([
        P.arcade((304, -316, 0), "+y", 4, 152, 96, 160, 24, 24, wall=MARBLE, trim=BRASS),
        P.column((-304, 304), 14, 0, 160, COLUMN, BRASS), P.column((-304, 160), 14, 0, 160, COLUMN, BRASS),
        _rail((-304, 8, z), (-304, 304, z)), _rail((-304, 304, z), (304, 304, z)), _rail((304, 48, z), (304, 304, z)),
        _rail((304, -304, z), (304, -48, z)), _rail((160, -304, z), (304, -304, z)),
        _rail((-304, -304, z), (32, -304, z)),
        _rail((-304, -304, z), (-304, -216, z)), P.skill_gap((-376, -216, z), "+y", 220, 144),
        P.Prefab(detail=[box((292, -48, z), (308, 48, z + 2), P.SKILL_TRIM)]),
        _balustrade((-376, -260, 0), "+y", -80, -72, 11), P.hanging((-296, -30, 0), "+x", "door_wood1", 96),
        P.floor_inlay((376, 150, z), "vt_rug", 80, "+y"), P.floor_inlay((376, -190, z), "vt_rug", 80, "+y"),
        P.floor_inlay((-130, 376, z), "vt_rug", 80, "+x"), P.floor_inlay((170, 376, z), "vt_rug", 80, "+x"),
        P.floor_inlay((-130, -376, z), "vt_rug", 80, "+x"), P.floor_inlay((170, -376, z), "vt_rug", 80, "+x"),
        P.bookshelf((-110, 448, z), "-y", 96, 144), P.bookshelf((200, 448, z), "-y", 192, 144),
        P.bookshelf((-160, -448, z), "+y", 224, 144), P.bookshelf((160, -448, z), "+y", 224, 144),
        P.bookshelf((-448, 300, z), "+x", 96, 144),
        P.hanging((448, -96, z + 88), "-x", "vt_tapestry", 128), P.hanging((448, 96, z + 88), "-x", "vt_tapestry", 128),
        P.hanging((0, -448, z + 112), "+y", "vt_tapestry", 128),
        P.hanging((-448, -20, z + 96), "+x", "vt_tapestry", 144),
        P.hanging((-448, -200, z + 96), "+x", "vt_relief", 144),
    ]).place(m)


def _floating_candles(points: Sequence[Sequence[float]]) -> P.Prefab:
    """Candles that hang in the air by themselves; the chandeliers give their light."""
    out = P.Prefab()
    for x, y, z in points:
        out.ghost += [prism((x, y), 3, 6, z, z + 16, "ak_plaster"),
                      _tube((x, y, z + 17), (x, y, z + 24), 2, 0.5, "ef_lava", 4)]
    return out


def _balustrade(base: Vec3, facing: str, t0: float, t1: float, count: int) -> P.Prefab:
    """A sloping wall beside a flight of ``count`` steps, 40 above the nosings."""
    f = Frame(base, facing)
    run, rise = 24 * count, 16 * count
    return P.Prefab(detail=[f.prism_t([(0, 0), (run, 0), (run, rise + 40), (0, 56)], t0, t1, MARBLE)])


def _orrery(m: MapFile) -> None:
    """The core of the library: a drum of books with ladders, on it the great brass orrery."""
    z = 288
    m.world([_wrap(prism((0, 0), 144, 8, 0, 144, BOOKS)), prism((0, 0), 152, 8, 144, 160, MARBLE)])
    rings = [((0, 0, z), 74, 7, 5, 8, 0), ((0, 0, z), 112, 8, 6, 20, 25), ((0, 0, z), 150, 9, 6, 11, 130)]
    det = [_tube((0, 0, 160), (0, 0, 176), 40, 30, MARBLE), _tube((0, 0, 176), (0, 0, z - 24), 12, 7, BRASS)]
    ghost = _ball((0, 0, z), 34, AMBER, 12)
    ghost += [b for c, r, w, t, tilt, yaw in rings for b in _ring(c, r, w, t, BRASS, tilt, yaw, 28)]
    planets = ((0, 40, 10, "vt_crystal"), (0, 215, 8, "ef_bronze"), (1, 120, 15, "fm_ice"), (1, 300, 11, "mw_moss"),
               (2, 200, 19, "vt_marble"), (2, 20, 13, "ak_plaster"))
    for i, deg, radius, texture in planets:
        _, r, w, _, tilt, yaw = rings[i]
        a, tt, ty = math.radians(deg), math.radians(tilt), math.radians(yaw)
        u, v = (r - w / 2) * math.cos(a), (r - w / 2) * math.sin(a)
        p = (u * math.cos(ty) - v * math.sin(ty) * math.cos(tt), u * math.sin(ty) + v * math.cos(ty) * math.cos(tt),
             z + v * math.sin(tt))
        ghost += _ball(p, radius, texture)
    ghost += _ring((0, 0, z), 46, 4, 4, BRASS, 90, 60, 20)
    P.merge([
        P.Prefab(detail=det, ghost=ghost), P.hanging((133, 0, 0), "+x", "ladder1", 144),
        P.hanging((-133, 0, 0), "-x", "ladder1", 144), _glow((0, 0, z), L.CANDLE, 250, 0.45, 1.6),
        _glow((0, 0, z + 90), L.CANDLE, 160, 0.6, 0),
    ]).place(m)


# ---------------------------------------------------------------------------
# A: the grand stair, the star passage, the observatory
# ---------------------------------------------------------------------------

def _grand_stair(m: MapFile, ns: NegativeSpace) -> None:
    """The grand stair: a carpet between balustrades under vault ribs; ledges beside it for the quick."""
    base = (-1328, -560, 0)
    for z, y0 in ((0, -472), (56, -384)):          # what the upper ledges stand on
        m.world(box((-1536, y0, z), (-1472, -296, z + 56), "vt_ashlar"))
    m.world(box((-1184, -560, 0), (-1120, -296, Z_OBS), {"top": MARBLE, "all": "vt_ashlar"}))
    ledges = [P.crouch_ledge((-1504, y, z), "+y", 64, 88, "vt_ashlar") for z, y in ((0, -560), (56, -472), (112, -384))]
    P.merge(ledges + [
        _balustrade(base, "+y", 128, 144, 11), _balustrade(base, "+y", -144, -128, 11),
        P.vault_ribs((-1536, -1120, 0), (-1120, 32, 448), "x", 144, 20, 96, 20, MARBLE),
        dress(ns, "grand_hi", CLASSIC), dress(ns, "grand_lo", CLASSIC),
        P.statue((-1156, -620, 0), "-y", "mage", MARBLE, BRASS), _potted((-1152, -330, Z_OBS)),
        P.hanging((-1120, -700, 136), "-x", "vt_tapestry", 208), P.hanging((-1152, -560, 24), "-y", "vt_relief", 120),
        P.hanging((-1120, -132, Z_OBS + 104), "-x", "mw_glass", 144),
        P.hanging((-1216, 32, Z_OBS + 104), "-y", "mw_glass", 144),
        P.hanging((-1400, -1120, 120), "+y", "mw_glass", 240), P.banner((-1300, -1120, 128), "+y", "wardens"),
        P.banner((-1500, -1120, 128), "+y", "wardens"), P.floor_inlay((-1328, -800, 0), "vt_rug", 192, "+y"),
        P.chandelier((-1328, -840, 448), 176, 56, RECIPE), P.chandelier((-1328, -140, 448), 128, 48, RECIPE),
        P.plaque((-1290, 32, Z_OBS + 64), "-y", "A"),
        _floating_candles([(-1420 + 61 * (i * 5 % 4), -1010 + 58 * i, 236 + 11 * i + 23 * (i % 3)) for i in range(13)]),
    ]).place(m)
    _moon_shafts(m, "grand_lo", 230)


def _moon_shafts(m: MapFile, room: str, value: int) -> None:
    """Moonlight from a room's windows down to its floor, for walls the moon itself does not reach."""
    for row in WINDOWS:
        if row[0] != room or row[1] in ("+x", "+y"):
            continue
        mins, maxs = _window_air(row)
        f = Frame((maxs[0], row[2], maxs[2]) if row[1] == "-x" else (row[2], maxs[1], maxs[2]),
                  "+x" if row[1] == "-x" else "+y")
        m.add(point_entity("light_spot", f.pt(-6, 0, -row[3] / 2), light=value, _color=MOONBEAM,
                           mangle=f"{f.yaw} -48 0", _cone=44, _softangle=26, wait=0.4))


def _instrument(x: float, y: float, z: float) -> P.Prefab:
    """An armillary sphere on a plinth 40 high."""
    size = 26
    c = (x, y, z + 40 + size + 6)
    det = [prism((x, y), 24, 8, z, z + 34, MARBLE), prism((x, y), 28, 8, z + 34, z + 40, BRASS),
           _tube((x, y, z + 40), (x, y, c[2] - 4), 4, 3, BRASS, 6)]
    ghost = _ball(c, size * 0.35, "fm_ice")
    ghost += _ring(c, size, 4, 4, BRASS, 90, 45, 12) + _ring(c, size - 5, 4, 4, BRASS, 0, 0, 12)
    return P.Prefab(detail=det, ghost=ghost)


def _observatory(m: MapFile, ns: NegativeSpace) -> None:
    """Nexus A: the open star hall round the telescope, four columns under the dome."""
    z = Z_OBS
    _cut_corners(m, ns, "dome", 128)
    _cut_corners(m, ns, "observatory", 96, "se ne")
    P.merge([
        dress(ns, "observatory", GILDED), dress(ns, "star", replace(GILDED, shaft=None)),
        *(P.column((x, y), 20, z, 496, COLUMN, BRASS) for x in (-1376, -864) for y in (256, 768)),
        P.Prefab(ghost=_ring((-1120, 512, 494), 280, 26, 18, BRASS, parts=32)),
        P.floor_inlay((-1120, 512, z), "vt_medal", 480, "-y", disc=True), P.floor_marker((-1120, 352, z), "A", 96),
        _case(-1468, 330, -1356, 362, z), _case(-868, 392, -836, 520, z),
        _desk(-1000, 736, -888, 784, z), _instrument(-1290, 720, z), _instrument(-1424, 584, z),
        P.bookshelf((-704, 560, z), "-x", 160, 144), P.hanging((-704, 720, z + 104), "-x", "fm_chart", 128),
        P.hanging((-1280, 928, z + 104), "-y", "vt_tapestry", 144),
        P.hanging((-950, 928, z + 104), "-y", "vt_tapestry", 144),
        P.hanging((-1180, 96, z + 104), "+y", "fm_chart", 128), P.hanging((-960, 96, z + 104), "+y", "vt_relief", 144),
        P.brazier((-1480, 880, z), RECIPE), P.wall_torch((-1060, 96, z + 176), "+y", RECIPE),
        P.wall_torch((-704, 450, z + 176), "-x", RECIPE), P.chandelier((-1420, 300, 496), 120, 40, RECIPE),
        P.chandelier((-810, 320, 496), 120, 40, RECIPE), P.chandelier((-810, 800, 496), 120, 40, RECIPE),
        P.floor_inlay((-592, 230, z), "vt_rug", 96, "+y"), _painted_window((-592, 416, z + 28), "-y", 144),
        _painted_window((-1390, 928, z + 104), "-y", 144), _painted_window((-840, 928, z + 104), "-y", 144),
        P.plaque((-448, 260, z + 64), "+x", "A"),
    ]).place(m)
    L.site_light(m, (-1120, 420, z), "A", RECIPE)
    _moon_shafts(m, "observatory", 210)


def _telescope(m: MapFile) -> None:
    """The great telescope of the spire on its pier, aimed through the slit of the dome."""
    x, y, z = -1120, 540, Z_OBS
    d = v_norm((0.60, 0.42, 0.72))
    pivot = (x, y, z + 172)

    def at(s: float) -> Vec3:
        return (pivot[0] + s * d[0], pivot[1] + s * d[1], pivot[2] + s * d[2])

    pier = P.Prefab(world=[prism((x, y), 48, 8, z, z + 16, MARBLE), prism((x, y), 38, 8, z + 16, z + 88, "vt_ashlar"),
                           prism((x, y), 44, 8, z + 88, z + 96, BRASS)])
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
    ring = _ring(pivot, 64, 6, 6, BRASS, 90, 125, 28)
    P.merge([pier, P.Prefab(detail=yoke + barrel, ghost=ring),
             _glow((x - 90, y - 130, z + 150), L.CANDLE, 170, 0.7, 0)]).place(m)


# ---------------------------------------------------------------------------
# The Wardens' side
# ---------------------------------------------------------------------------

def _clock(wall: Sequence[float], facing: str) -> P.Prefab:
    """The astronomical clock: a dial, hands and a pendulum in its case below."""
    f = Frame(wall, facing)
    zc = 200
    dial = _wall_disc(f.pt(8, 0, zc), facing, "vt_medal", 168, 6)
    det = [f.box(0, 8, -96, 96, zc - 96, zc + 96, PANEL), f.box(0, 24, -32, 32, 0, zc - 88, PANEL),
           f.box(0, 28, -36, 36, zc - 92, zc - 84, BRASS), f.box(24, 26, -22, 22, 12, zc - 100, "vt_damask"),
           _tube(f.pt(30, 0, zc - 100), f.pt(30, 8, 44), 2, 2, BRASS, 6),
           _tube(f.pt(28, 9, 36), f.pt(33, 9, 36), 11, 11, BRASS, 12),
           _tube(f.pt(17, 0, zc), f.pt(17, 26, zc + 50), 4, 1.5, OAK, 4),
           _tube(f.pt(19, 0, zc), f.pt(19, -36, zc + 16), 5, 2, OAK, 4)]
    side = "x" if facing[1] == "y" else "y"
    ring = _ring(f.pt(14, 0, zc), 90, 9, 10, BRASS, 90, 0 if side == "x" else 90, 28)
    return dial + P.Prefab(detail=det + ring)


def _warden_side(m: MapFile, ns: NegativeSpace) -> None:
    """The masters' landing with the clock, the faculty hall, the portrait gallery, the porch."""
    z = Z_MASTER
    P.merge([
        dress(ns, "landing", CLASSIC), dress(ns, "faculty", replace(CLASSIC, cornice=OAK)), dress(ns, "porch", PLAIN),
        _clock((-416, 1504, z), "-y"), P.floor_inlay((-416, 1168, z), "vt_medal", 288, "-y", disc=True),
        P.chandelier((-416, 1168, 384), 88, 52, RECIPE), P.bookshelf((-640, 1340, z), "+x", 192, 144),
        P.bookshelf((-192, 1200, z), "-x", 160, 144), _desk(-620, 852, -540, 900, z),
        P.hanging((-640, 940, z + 104), "+x", "vt_tapestry", 144),
        P.hanging((-480, 832, z + 104), "+y", "vt_relief", 144),
        _hearth((192, 1216, z), "+y", 256), P.hanging((192, 1246, z + 110), "+y", "vt_relief", 112),
        P.floor_inlay((192, 1376, z), "vt_rug", 160, "+x"), P.banner((192, 1536, z + 104), "-y", "wardens"),
        P.banner((-64, 1536, z + 104), "-y", "wardens"), P.banner((448, 1536, z + 104), "-y", "wardens"),
        P.bookshelf((-20, 1216, z), "+y", 160, 144), P.bookshelf((404, 1216, z), "+y", 160, 144),
        _armchair((90, 1262, z), "+y"), _armchair((294, 1262, z), "+y"),
        _ribs(ns, "cross", (-182, 106, 336, 566)), _ribs(ns, "gal_n", (462, 580, 698)),
        P.hanging((-320, 521, Z_OBS + 104), "+x", "vt_relief", 64),
        P.hanging((-192, 639, Z_OBS + 104), "-x", "vt_relief", 64),
        P.hanging((192, 1088, z + 96), "-y", "vt_tapestry", 112),
        P.hanging((0, 1088, z + 96), "-y", "vt_relief", 112), P.hanging((384, 1088, z + 96), "-y", "vt_relief", 112),
        P.bench((336, 880, z), "+y", 128), _lantern(96, 976, 320, 48),
        _lantern(320, 976, 320, 48), _lantern(-16, 768, 320, 72),
        _lantern(-256, 600, 352, 48), _lantern(112, 592, 192, 32),
        _wall_disc((-1312, 1104, Z_OBS + 66), "+x", "kit_tele", 92, 2),
        P.teleporter((-1304, 1104, Z_OBS), "+x", (672, 1180, z), 0, "vt_labs", 96, 128, MARBLE, recipe=RECIPE),
        P.floor_inlay((-1010, 1104, Z_OBS), "vt_rug", 96, "+x"),
        P.hanging((-990, 1216, Z_OBS + 104), "-y", "vt_tapestry", 96),
        P.hanging((-900, 992, Z_OBS + 104), "+y", "vt_relief", 96),
        _lantern(-960, 1104, 400, 80), P.plaque((-1000, 992, Z_OBS + 64), "+y", "A"),
    ]).place(m)


def _fern(x: float, y: float, z: float, width: float, height: float, texture: str = "{ak_ivy",
          hang: bool = False) -> list[Brush]:
    """Two crossed sheets of leaves that grow up from ``z`` (the ivy picture upside down) or hang down to it."""
    hw = width / 2
    out = [box((x - hw, y - 0.5, z), (x + hw, y + 0.5, z + height), {"+y": texture, "-y": texture, "all": "skip"}),
           box((x - 0.5, y - hw, z), (x + 0.5, y + hw, z + height), {"+x": texture, "-x": texture, "all": "skip"})]
    for face in (f for b in out for f in b.faces):
        face.scale_u, face.scale_v = width / 128, (height if hang else -height) / 128
        face.v_offset = (z + height if hang else -z) * 128 / height
    return out


def _potted(floor: Sequence[float]) -> P.Prefab:
    """A marble urn with a leafy plant."""
    x, y, z = floor
    return P.urn(floor, MARBLE) + P.Prefab(ghost=_fern(x, y, z + 38, 52, 46))


def _planter(x0: float, y0: float, x1: float, y1: float, z: float, seed: int) -> P.Prefab:
    """A stone trough 40 high full of green; leaves above it hide nobody."""
    out = P.Prefab(detail=[box((x0, y0, z), (x1, y1, z + 40), {"top": "mw_moss", "all": "mw_stone"})])
    n = max(2, int(max(x1 - x0, y1 - y0) // 32))
    for i in range(n):
        t = (i + 0.5) / n
        x, y = (x0 + t * (x1 - x0), (y0 + y1) / 2) if x1 - x0 > y1 - y0 else ((x0 + x1) / 2, y0 + t * (y1 - y0))
        out.ghost += _fern(x, y, z + 39, 44, 34 + (seed * 7 + i * 13) % 24, ("{ak_ivy", "{mw_vine")[(i + seed) % 2])
    return out


def _moon_tree(x: float, y: float, z: float) -> P.Prefab:
    """A silver tree with glowing fruit in a round bed: the heart of the herb garden."""
    det = [prism((x, y), 56, 8, z, z + 32, "mw_stone"),
           prism((x, y), 60, 8, z + 32, z + 40, {"top": "mw_moss", "all": MARBLE}),
           _tube((x, y, z + 40), (x + 6, y - 4, z + 130), 13, 8, "ak_plaster", 8)]
    crown = []
    for i in range(6):
        a = math.radians(60 * i + 15)
        tip = (x + 6 + 62 * math.cos(a), y - 4 + 62 * math.sin(a), z + 176 + 10 * (i % 2))
        det.append(_tube((x + 6, y - 4, z + 126), tip, 5, 2, "ak_plaster", 5))
        crown += [_tube((tip[0], tip[1], tip[2] - 16), tip, 16, 34, "ak_grass", 7),
                  _tube(tip, (tip[0], tip[1], tip[2] + 26), 34, 10, "mw_moss", 7)]
        crown += _fern(tip[0], tip[1], tip[2] - 34, 60, 44, "{ak_ivy", hang=True)
        crown += _ball((tip[0] * 0.7 + x * 0.3, tip[1] * 0.7 + y * 0.3, z + 146), 5, "vt_crystal", 6)
    crown += [_tube((x + 6, y - 4, z + 170), (x + 6, y - 4, z + 200), 30, 46, "mw_moss", 8),
              _tube((x + 6, y - 4, z + 200), (x + 6, y - 4, z + 236), 46, 8, "ak_grass", 8)]
    return P.Prefab(detail=det, ghost=crown) + _glow((x, y, z + 138), ALCHEMY, 220, 0.55, 1.2)


def _herb_garden(m: MapFile, ns: NegativeSpace) -> None:
    """The herb garden under glass and the cellar stair down to the labs."""
    z = Z_MASTER
    P.merge([
        _moon_tree(948, 1380, z), _planter(620, 1460, 800, 1500, z, 1),
        _planter(700, 868, 796, 904, z, 4),
        P.ivy((620, 1504, 352), "-y", 80, 112), P.ivy((830, 1504, 352), "-y", 100, 144),
        P.ivy((1088, 1280, 352), "-x", 64, 160),
        P.ivy((800, 960, 320), "-x", 128, 128, "{mw_vine"), P.ivy((688, 864, 320), "+y", 128, 96, "{mw_vine"),
        P.beams((576, 1088, z), (1088, 1504, 352), "y", 128, 12, 16, OAK, False),
        P.chain((700, 1300, 352), 72, "cage"), _potted((604, 1116, z)),
        P.table((1040, 1160, z), "+y", 96, 48, "vt_parquet"), P.urn((1040, 1190, z + 40), "ef_bronze", "mw_moss", 9),
        _lantern(700, 976, 320, 56),
        P.wall_torch((1088, 890, 90), "-x", RECIPE, L.COOL), P.wall_torch((1088, 700, 20), "-x", RECIPE, L.COOL),
        P.arch((976, 1076, Z_LAB), "x", 224, 336, 448, 24, wall="vt_ashlar", trim=MARBLE),
        P.arch((976, 744, Z_LAB), "x", 224, 96, 208, 16, wall=MARBLE, trim=MARBLE),
        _stair_ribs((864, 1088), ((752, Z_LAB), (1088, z)), ((752, 80), (1088, 320)), (836, 932, 1052)),
        P.Prefab(ghost=_pipe([(874, 1088, 250), (874, 1058, 250), (874, 760, 38), (874, 592, 38)], 5, COPPER)
                 + _pipe([(873, 1088, 234), (873, 1054, 234), (873, 764, 24), (873, 592, 24)], 3, IRON, 6)),
        P.crystals((890, 620, Z_LAB), size=0.55, colour=None), P.crate((1062, 622, Z_LAB), 40, 40, "fm_crate"),
    ]).place(m)


# ---------------------------------------------------------------------------
# B: the stores and the labs
# ---------------------------------------------------------------------------

def _stores(m: MapFile, ns: NegativeSpace) -> None:
    """The alchemists' stores: from mid down to the labs by the stair, or straight through the hatch."""
    z = Z_LAB
    P.merge([
        _stair_ribs((576, 800), ((-128, 0), (64, z)), ((-128, 192), (64, 64)), (-64, 40)),
        P.barrels((536, -150, 0), 2, 16, "fm_barrel"), P.crate((780, -304, 0), 32, 40, "fm_crate"),
        P.chain((720, -270, 192), 36, "hook"), P.beams((512, -320, 0), (800, -128, 192), "y", 96, 12, 16, OAK, False),
        P.Prefab(detail=[box((796, -288, 0), (812, -160, 2), P.SKILL_TRIM)]),
        _lantern(560, -224, 192, 40), _lantern(730, -224, 192, 40),
        P.hanging((688, 224, z + 96), "-y", "vt_relief", 80),
        P.Prefab(ghost=_pipe([(586, -128, 150), (586, -100, 150), (586, 60, 42), (586, 224, 42)], 5, COPPER)
                 + _pipe([(585, -128, 134), (585, -104, 134), (585, 52, 28), (585, 224, 28)], 3, IRON, 6)),
        P.wall_torch((576, 140, z + 140), "+x", RECIPE, L.COOL), P.plaque((544, -128, 64), "-y", "B"),
        P.jump_pad((888, -216, z), 160, 96, RECIPE),
    ]).place(m)


def _glassware(x: float, y: float, z: float, along: str, seed: int = 0) -> P.Prefab:
    """Flasks, a retort and a rack of phials on a bench top at ``z`` (ghosts)."""
    out = []
    for i in range(5):
        t = (i - 2) * 26
        px, py = (x + t, y + (i % 2) * 8 - 4) if along == "x" else (x + (i % 2) * 8 - 4, y + t)
        g = GLASS[(i + seed) % 5]
        r = 6 + (i * 3 + seed) % 4
        if i % 3 == 0:
            out += [_tube((px, py, z), (px, py, z + r), r * 0.6, r, g, 6),
                    _tube((px, py, z + r), (px, py, z + 2 * r), r, 2.5, g, 6),
                    _tube((px, py, z + 2 * r), (px, py, z + 2 * r + 9), 2.5, 3, "plaster1", 6)]
        elif i % 3 == 1:
            out += [_tube((px, py, z), (px, py, z + 15), r * 1.1, 2.5, g, 6),
                    _tube((px, py, z + 15), (px, py, z + 20), 3, 3, OAK, 6)]
        else:
            out += [box((px - 9, py - 3, z), (px + 9, py + 3, z + 5), OAK)]
            out += [_tube((px + k, py, z + 5), (px + k, py, z + 16), 1.8, 1.8, GLASS[(i + j) % 5], 6)
                    for j, k in enumerate((-6, 0, 6))]
    return P.Prefab(ghost=out)


def _flask(x: float, y: float, z: float, radius: float, glass: str, tall: bool) -> list[Brush]:
    """A bottle in two pieces: tall ones are cones, the others bulbs with a neck."""
    if tall:
        return [_tube((x, y, z), (x, y, z + 3.2 * radius), radius, 2, glass, 6)]
    return [_tube((x, y, z), (x, y, z + 1.6 * radius), radius, radius * 0.8, glass, 6),
            _tube((x, y, z + 1.6 * radius), (x, y, z + 2.6 * radius), 2, 2, OAK, 6)]


def _rack(x0: float, y0: float, x1: float, y1: float, z: float, seed: int) -> P.Prefab:
    """A free-standing rack of potions, 96 high: a cupboard, a back board and two shelves on both sides."""
    along = 0 if x1 - x0 > y1 - y0 else 1
    mid = (y0 + y1) / 2 if along == 0 else (x0 + x1) / 2
    if along == 0:
        core = ((x0, mid - 2, z + 34), (x1, mid + 2, z + 92))
        ends = [((x0, y0), (x0 + 5, y1)), ((x1 - 5, y0), (x1, y1))]
    else:
        core = ((mid - 2, y0, z + 34), (mid + 2, y1, z + 92))
        ends = [((x0, y0), (x1, y0 + 5)), ((x0, y1 - 5), (x1, y1))]
    det = [box((x0, y0, z), (x1, y1, z + 34), PANEL), box(*core, "vt_plaster"),
           box((x0, y0, z + 62), (x1, y1, z + 65), OAK), box((x0 - 2, y0 - 2, z + 92), (x1 + 2, y1 + 2, z + 96), OAK)]
    det += [box((*a, z + 34), (*b, z + 92), OAK) for a, b in ends]
    ghost = []
    lo, hi = (x0, x1) if along == 0 else (y0, y1)
    n = int((hi - lo - 16) // 24)
    for k in range(4 * n):
        i, side, shelf = k % n, k // n % 2, k // (2 * n)
        s = lo + 8 + (hi - lo - 16) * (i + 0.5) / n
        t = mid + (9 if side else -9)
        pos = (s, t) if along == 0 else (t, s)
        j = (seed + 3 * i + 2 * side + shelf) % 5
        ghost += _flask(*pos, z + (34, 65)[shelf], 6 + j % 3, GLASS[j], (i + shelf) % 2 == 0)
    return P.Prefab(detail=det, ghost=ghost)


def _rune_circle(x: float, y: float, z: float, radius: float) -> P.Prefab:
    """A circle of glowing runes on the floor."""
    out = []
    width, parts = 24, 24
    step = 2 * math.pi / parts
    for i in range(parts):
        a0, a1, mid = step * i, step * (i + 1), step * (i + 0.5)
        corners = [(x + r * math.cos(a), y + r * math.sin(a)) for r, a in
                   ((radius, a0), (radius, a1), (radius - width, a1), (radius - width, a0))]
        slab = extrude(corners, "z", z, z + 1, {"top": "vt_rune", "all": MARBLE})
        top = next(fc for fc in slab.faces if fc.normal[2] > 0.5)
        n = (math.cos(mid), math.sin(mid), 0.0)
        top.u_axis, top.v_axis = (-n[1], n[0], 0.0), (-n[0], -n[1], 0.0)
        top.scale_v = width / 32
        top.v_offset = (x * n[0] + y * n[1] + radius) / top.scale_v
        out.append(slab)
    return P.Prefab(detail=out)


def _basin(x: float, y: float, z: float) -> P.Prefab:
    """A quenching basin: bubbling water behind a rim 40 high (Storm spells electrify it)."""
    r, w = 64, 12
    rim = [box((x - r, y - r, z), (x + r, y - r + w, z + 40), MARBLE),
           box((x - r, y + r - w, z), (x + r, y + r, z + 40), MARBLE),
           box((x - r, y - r + w, z), (x - r + w, y + r - w, z + 40), MARBLE),
           box((x + r - w, y - r + w, z), (x + r, y + r - w, z + 40), MARBLE)]
    out = P.Prefab(world=rim) + P.water_pool((x - r + w, y - r + w, z), (x + r - w, y + r - w, z + 30), "*water1")
    out.ghost = [b for i in range(5)
                 for b in _ball((x - 26 + 13 * i, y + 20 - (i * 17) % 40, z + 30), 4 + i % 3, "fm_ice", 6)]
    return out + _glow((x, y, z + 70), ALCHEMY, 170, 0.6, 1.2, L.STYLE_PULSE)


def _labs(m: MapFile, ns: NegativeSpace) -> None:
    """Nexus B: the alchemy labs, tight between shelves, benches, the still and the basin."""
    z = Z_LAB
    lamp = replace(RECIPE, fixtures={"arcane": L.Fixture(210, 0.55), "lantern": L.Fixture(190, 0.6)})
    P.merge([
        dress(ns, "labs", replace(CLASSIC, shaft_every=300, beams=OAK, beam_every=208, beam_size=20)),
        _rack(1000, 326, 1160, 358, z, 0), _rack(1006, -260, 1038, -100, z, 1),
        _rack(1436, -70, 1468, 90, z, 3), _block(1060, -30, 1220, 18, z, 40, PANEL, MARBLE),
        _glassware(1140, -6, z + 40, "x"),
        _block(1130, 470, 1330, 512, z, 40, PANEL, MARBLE), _glassware(1230, 490, z + 40, "x", 2),
        _block(1230, 180, 1262, 330, z, 40, PANEL, MARBLE), _glassware(1246, 255, z + 40, "y", 3),
        _basin(1504, -208, z),
        P.crystals((1556, 484, z), size=1.35, colour=ALCHEMY, recipe=RECIPE),
        P.crystals((872, 340, z), size=0.55, colour=None),
        P.crystals((860, 300, 128), size=0.9, down=True, colour=None, seed=2),
        P.bookshelf((1600, 256, z), "-x", 192, 144), P.bookshelf((832, 400, z), "+x", 128, 144),
        P.floor_marker((1140, 144, z), "B", 96), _rune_circle(1140, 144, z, 112),
        P.hanging((1400, 528, z + 104), "-y", "fm_chart", 104),
        P.hanging((960, -304, z + 104), "+y", "vt_relief", 120),
        P.hanging((1110, -304, z + 104), "+y", "fm_chart", 104),
        P.arcane_lantern((832, 270, z + 170), "+x", lamp, ALCHEMY),
        P.arcane_lantern((1600, 60, z + 170), "-x", lamp, ALCHEMY),
        P.arcane_lantern((1120, 528, z + 170), "-y", lamp, ALCHEMY),
        P.arcane_lantern((1420, -304, z + 170), "+y", lamp, ALCHEMY),
        P.hanging_lantern((1100, 140, 128), 56, lamp, ALCHEMY, IRON, "vt_crystal"),
    ]).place(m)
    L.site_light(m, (1216, 112, z), "B", RECIPE)


def _still(m: MapFile) -> None:
    """The great still: a furnace, a copper kettle, a swan neck to the condenser and pipes to the ceiling."""
    x, y, z = 1356, 232, Z_LAB
    det = [prism((x, y), 62, 8, z, z + 8, MARBLE), prism((x, y), 54, 8, z + 8, z + 44, "ef_brick"),
           box((x - 58, y - 16, z + 8), (x - 48, y + 16, z + 30), {"-x": EMBERS, "all": IRON})]
    kettle = ((44, 50), (56, 58), (84, 58), (104, 46), (122, 26), (134, 14), (150, 12))
    det += [_tube((x, y, z + a[0]), (x, y, z + b[0]), a[1], b[1], COPPER, 12) for a, b in zip(kettle, kettle[1:])]
    det += [_tube((x, y, z + 80), (x, y, z + 86), 61, 61, BRASS, 12)]
    neck = ((0, 0, 150), (0, 10, 172), (0, 36, 186), (0, 70, 180), (0, 100, 150), (0, 108, 118))
    det += _pipe([(x + a, y + b, z + c) for a, b, c in neck], 9, COPPER)
    cy = y + 110
    det += [prism((x, cy), 26, 8, z, z + 96, "fm_barrel"), prism((x, cy), 28, 8, z + 96, z + 102, BRASS)]
    coil = [b for i in range(3) for b in _ring((x, cy, z + 106 + 8 * i), 18, 5, 5, COPPER, 0, 0, 12)]
    det += [_tube((x + 30, y - 18, z + 100), (x + 30, y - 18, 128), 5, 5, COPPER, 8),
            _tube((x - 30, y - 34, z + 100), (x - 30, y - 34, 128), 4, 4, IRON, 8)]
    coil += _pipe([(832, y - 18, 106), (x + 30, y - 18, 106)], 5, COPPER)
    P.merge([P.Prefab(detail=det, ghost=coil), _glow((x - 84, y, z + 40), L.EMBER, 130, 0.8, 0.7, L.STYLE_TORCH),
             _glow((x + 40, y + 50, z + 200), ALCHEMY, 140, 0.8, 0.8)]).place(m)
