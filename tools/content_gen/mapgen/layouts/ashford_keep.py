"""ashford_keep: Ashford Keep rebuilt at the pre-alpha size (golden hour).

docs/design/maps-prealpha.md §2 and PREALPHA_PLAN §4.2: the MVP map
(``ashford_keep``) played at least 30% too small and let the Wardens see
the Covenant from their spawn through mid. This is a new layout, designed
from the brief at the new size, not an enlargement of the old boxes. A
castle at golden hour (``sky_gold``): the Covenant's siege camp lies
outside the curtain wall in the south, the Wardens start inside the keep in
the north, and the gatehouse, the curtain wall and the keep stand between
them.

Plan (+X east, +Y north; wall to wall 5,600 x 4,544 u, one sky height z 576)::

   y 1984 [hall NE]-[gallery W]--+         +--[gallery E]--+    [chapel nook]
    1728 [ GREAT HALL  ]       keep W [north   keep E      [ CHAPEL COURT     ]
         [ NEXUS A, dais,]       |    passage]  |          [ NEXUS B, tombs,  ]
         [ pillar ring   ]       | [ KEEP:     ]|          [ aisle roof (E)   ]
    1280 [tower]-[W door ]       | [ WARDEN    ]|          [                  ]
         [ stair ] [S door]      | [ SPAWN     ]|          +--pergola--+ crypt stair
     640    |    |   cloister    +--[ INNER BAILEY ]--+       |           |  (z -192)
            |    |   walk  armoury-[ MID: well house,]-[ garden ]       bend
            |ram-|stables          [ wagon, battle-  ]                   |
            |part| (z 0)           [ ments, window rm]               catacombs
            |z192|                 [ gate hall       ]                   |
            |    |alcove           [ PORTCULLIS      ]               crypt well
            |    |                 [ barbican ]-[sap]                    |
   -1856 [stable gate]-[ OUTER WARD WEST ]   |    [ OUTER WARD EAST ]-[ east lists ]
   -2560 [               ]-|screen|-[ SIEGE CAMP: COVENANT SPAWN ]-|screen|-[       ]
        x -2800                              0                                  2800

Callouts: **camp** (Covenant spawn), **west ward**, **east ward**, **screens**
(the palisades outside the camp gates), **sap** (the trench to the gate),
**barbican**, **gate** (the portcullis and the gate hall), **murder stair**,
**window room**, **battlements**, **bailey** (mid), **well** (the well house),
**wagon**, **armoury**, **cloister** (the A link north), **rampart**,
**alcove**, **stable gate**, **stables**, **tower** (the stair tower),
**hall** (Nexus A), **dais**, **nook**, **keep** (Warden spawn), **keep
west / keep east**, **north passage**, **gallery**, **garden**, **pergola**
(the garden walk), **lists** (east lists), **crypt well**, **catacombs**,
**bend**, **crypt stair**, **court** (Nexus B), **tombs**, **aisle roof**,
**chapel nook**.

Lanes (P1): A main = west ward -> rampart (z 192) or the stables beside it
(z 0, its covered counter-route) -> tower -> the hall's west door (288).
Mid = sap -> barbican -> portcullis -> gate hall -> bailey; from the bailey
the armoury and the cloister lead to the hall's south door (288), the garden
and the pergola to the court's south-west gate (288). B main = east ward ->
lists -> crypt well -> catacombs (one bend) -> crypt stair (192) into the
court. Wardens: keep west -> north passage / gallery -> hall NE door (192);
keep east -> gallery -> court NW (288); both keep passages also open south
into the bailey's north corners. One entrance per site can be sealed by a
256 wall (P25): A's NE door and B's catacombs.

Sites (P13-P16, P26). **A, the great hall** (tight, 960 x 832, roofed):
cover of mixed heights - a long table stood on end (96) cuts the west door's
line to the plant area, a weapon rack (40, the south door's first cover), an
iron-bound chest (40, the NE door's), a toppled chandelier (24), an
overturned bench (16), the dais (16) with the high-backed throne (96) and a
suit of armour on a stand; seven pillars ring the dais. A timber screen in
front of the NE door makes a screens passage (that entrance opens as an L).
Anchor at the SE of the throne (-1568 1536), exposed hold at the NW corner
(-2080 1632); post-plant spots by the west door (-2080 992) and the SE corner
(-1312 992); splash nook behind the dais (192 x 192). **B, the chapel court**
(open, 1,344 x 960, sky): the saint's statue on its plinth (96) cuts the
pergola gate's line to the plant area; two tombs (40), a fallen column drum
(32) and two pews carried out of the chapel (16). The founder's tomb (96)
inside the pergola gate, the churchyard wall (192, with its gate pier; the
NW door opens through a 288-deep yard east along the north wall) and the
crypt's headhouse wall (192, the stair top opens east and west) are each
entrance's first cover. Measured on the compiled BSP (eye height, a 32 u
grid, the middle of each doorway): no spot in either site sees all three
entrances. Anchor at the foot of the aisle roof (2384 1344), exposed hold in
the churchyard yard (1344 1664), a third in the chapel nook (2112 1856);
post-plant spots by the headhouse (2272 976) and the pergola (1376 960).

Motifs (map-design-principles §4): **gate-timed choke** (the portcullis,
``open_delay`` 9.5, the map's one timed gate) into a **fog yard** (the bailey,
1,088 x 992); a **window room over mid** (above the gate hall: two 64-wide
murder windows, 64 x 72 and barred by a grate (sight and spells pass,
players do not), reached by the murder stair from the gate hall and from the
battlements); a **long hall with a side cubby** (the
rampart, 2,496 long, 288 wide, the guard alcove 608-800 u from its defended
end) with its covered counter-route (the stable row: the same length, its
gate turned so the west ward cannot see down it); an **underpass** (the
catacombs, 192 wide, 160 high, one bend); a **fireball step** (the
signature route); a **ring** of pillars round the dais at Nexus A.

Sight (PREALPHA_PLAN §4.2): the camp's gates open west and east behind
palisade screens 384 high, so the exits turn north into the wards and no
line runs ward - camp - ward; the sap leaves the camp's north-west corner and
turns east into the barbican, so no line from the camp reaches the gate
(the rules count any portcullis as open). The gate's leaves are solid oak,
so the teams first see each other when it rises: the gate starts to rise at
9.5 s and is open at 10.25 s, and the Wardens reach the gate hall's north
mouth at about 8.2 s, so first contact is about 10 s down the gate hall, as
P5 asks (the Wardens' time is estimated from the rules' route times; a delay
of 10 s takes the mid lead out of its band). The keep's
spawn hall has only west
and east doors into north-south passages; its south wall is the bailey's
north wall. An armoury weapon rack (96) and the offset bailey doors stop the
cloister - bailey - garden line; the north passage is offset from the
galleries for the same reason.

Skill routes (all on ``kit_skill``, P23):

1. **Signature: fireball step, wagon to battlement.** From the wagon bed
   (40) beside the gate's north mouth a fireball jump reaches the battlement
   (192, 152 above the bed) through a gap in its parapet. Jump impulse 268.3
   plus the Fireball's self-knockback 400 at point blank gives about 668 u/s
   up, an apex near 280 u (plus 18 crouched): about 125 u of margin, and it
   still clears with half the knockback. A plain jump (45) or a standing
   fireball (about 100 + 18) does not reach it. The walk is the
   battlement stair in the bailey's south-west corner, about 2.5 s longer.
   Reaches the battlements and the window room: a high angle over the
   bailey and a way behind Covenant players in the gate hall.
2. **Crouch-jump onto the well house** (a 56 platform in the bailey; the
   well ring makes it crouch cover): an off-angle over the bailey's cover.
   The crouch-jump clears 62.94 (movement-metrics table B): 6.9 u of
   margin; a plain jump (44.97) does not.
3. **Aisle roof at Nexus B:** a 56 plinth and from it the chapel's aisle
   roof (112) along the court's east wall: a high hold over the plant area;
   the way down is a 112 drop. Both steps are 56 (6.9 u margin each).

Landmarks (P37): camp - the trebuchet frame, crimson banners, braziers;
wards - the palisade screens with torches, tents, the cart, siege ladders;
rampart - piers 40 proud every 384 (staggered pockets), the banner (south
third), the brazier (middle third), the timber hoarding (north third);
alcove - the hanging lantern; stables - the
lanterns over the stalls; tower - the landing brazier; hall - the throne on
its dais between two braziers, three chandeliers; barbican - the vaulted
ceiling; gate - the portcullis; bailey - the well house; battlements - the
two banners; armoury - the weapon rack and the shelf; keep - sky-blue
banners and the pier; garden - the fountain and its trees; lists - the tilt
fence, the tent and banners; catacombs - candle niches; court - the
saint's statue, the violet lanterns, the rose window and the chapel nook.
Large walls (hall, keep, gate hall, barbican, court, bailey) carry a string
course at 128 and pilasters every 256-320; blind windows in the hall and the
keep; Warden banners in the hall.

Light plan: golden hour (``L.GOLDEN_HOUR``) with the sun of
``SKY_LIGHTS['sky_gold']`` (low warm sun from azimuth 140, elevation 20:
angle 320, pitch -20, light 240, colour 255 214 160); the sky dome keeps the
recipe's ambient 400 (the sky's own 120 left yards on the light floor in the
kit's tests). With a 20-degree sun every 576 wall casts a 1,500 u shadow, so
yard floors live on the sky dome plus a soft high fill grid (``YARD_FILL``,
flat enough for P33's 4:1); narrow sky lanes (rampart, lists, crypt well,
battlements) get the full fill. Roofed rooms get ``L.fill_lights``. Nexus A
is warm (torches, braziers, chandeliers, the warm site light), Nexus B cool
(violet arcane lanterns, the cool fill and site light).

As built (``tools/ci/map_report.py``, full compile, and the game's map rules
on the navmesh at 240 u/s; 2026-12-21, second pass):

==========================  ============================================
Envelope (navmesh)          5,544 x 4,488 u (walls 5,600 x 4,544)
Covenant -> A / B           25.1 s / 25.0 s (both through mid, after the gate)
Wardens -> A / B            10.9 s / 12.1 s
Rotation A <-> B            17.3 s (north passage and galleries)
Mid lead                    3.1 s (bunny-hop 4.0 s) at the gate hall's north
                            end (0 -592), the choke hint nearest the middle
Longest sightline           3,487 u, one lane over 3,000 (stables -> tower)
Spawn sight                 0 lines between buy zones, 0 early-reach lines
Light                       mean luxel 97.4, 0.0% of floor under 22%
Bots (6 x MR12, Normal)     147 rounds, Covenant 51.7%, no stuck bot
==========================  ============================================
"""

from __future__ import annotations

from .. import lighting as L
from .. import prefabs as P
from ..brushes import box, prism, wedge
from ..mapfile import MapFile, point_entity
from ..negspace import NegativeSpace

NAME = "ashford_keep"
TITLE = "Ashford Keep"
SKY = "sky_gold"

SKY_Z = 576
ENV_MINS = (-2832, -2592, -224)
ENV_MAXS = (2832, 2016, 608)

#: The one timed gate (P19): seconds after the freeze time.
GATE_DELAY = 9.5
#: Floors above the yards: the rampart, the battlements and the window room.
WALK_Z = 192
#: The catacombs' floor.
CRYPT_Z = -192
#: Rampart piers (y) on the west and east walls, 384 apart and staggered.
RAMPART_PIERS_W = (-1664, -1280, -896, -512, -128, 256)
RAMPART_PIERS_E = (-1472, -1088, -704, -320, 448)
#: Hay bales are low cover (32, P32).
BALE_H = 32
#: The palisade screens outside the camp gates (tall enough to block every eye line).
SCREEN_H = 384
PALISADE = {"top": "ak_timber", "all": "wood_plank1"}

#: Golden hour with the sun of SKY_LIGHTS["sky_gold"] (az 140, el 20).
SUN = {"angle": 320, "pitch": -20, "_light": 240, "_color": (255, 214, 160), "_ambient": 400,
       "_ambient_color": (190, 200, 230), "_penumbra": 2}
OUT = L.GOLDEN_HOUR
IN = L.INDOOR

# Themes: (floor, wall, ceiling).
YARD = ("ak_yard", "ak_sandstone", "ak_timber")
WARD = ("ak_cobble", "ak_sandstone", "ak_timber")
WALK = ("ak_flagstone", "ak_sandstone", "ak_timber")
GATE = ("ak_cobble", "ak_sandstone", "stone_block1")
HALL = ("ak_planks", "ak_plaster", "ak_timber")
KEEP = ("ak_planks", "ak_plaster", "ak_timber")
STABLE = ("ak_planks", "ak_plaster", "ak_timber")
CLOISTER = ("ak_flagstone", "ak_plaster", "ak_timber")
GARDEN = ("ak_grass", "ak_sandstone", "ak_timber")
COURT = ("ak_flagstone", "ak_sandstone", "ak_timber")
CRYPT = ("stone_floor1", "rock1", "rock1")
TRIM = "ak_trim"
STONE = {"top": "ak_flagstone", "all": "ak_sandstone"}

# name, mins, maxs, theme, open sky. The first box listed owns an overlap.
AIR = [
    # Covenant side ---------------------------------------------------------
    ("camp", (-640, -2560, 0), (640, -1984, SKY_Z), YARD, True),
    ("camp_wdoor", (-768, -2368, 0), (-640, -2176, 192), WARD, False),
    ("camp_edoor", (640, -2368, 0), (768, -2176, 192), WARD, False),
    ("ward_w", (-2800, -2560, 0), (-768, -1856, SKY_Z), WARD, True),
    ("ward_e", (768, -2560, 0), (2800, -1856, SKY_Z), WARD, True),
    ("sap", (-576, -1984, 0), (-384, -1648, 192), GATE, False),
    ("barbican", (-576, -1648, 0), (256, -1392, 256), GATE, False),
    # Mid: the gatehouse and the inner bailey --------------------------------
    ("gate_hall", (-128, -1392, 0), (128, -432, 176), GATE, False),
    ("murder_stair", (128, -1104, 0), (320, -816, 352), GATE, False),
    ("window_room", (-320, -816, WALK_Z), (320, -592, 352), KEEP, False),
    ("win_1", (-96, -592, 232), (-32, -560, 304), GATE, False),
    ("win_2", (32, -592, 232), (96, -560, 304), GATE, False),
    ("win_door", (192, -592, WALK_Z), (320, -560, 320), GATE, False),
    ("battle_w", (-544, -560, WALK_Z), (0, -432, SKY_Z), WALK, True),
    ("battle_e", (0, -560, WALK_Z), (544, -432, SKY_Z), WALK, True),
    ("bailey", (-544, -432, 0), (544, 560, SKY_Z), YARD, True),
    ("bw_door", (-672, 96, 0), (-544, 288, 224), GATE, False),
    ("armoury", (-1600, -32, 0), (-672, 288, 256), CLOISTER, False),
    ("cloister", (-1920, -32, 0), (-1600, 832, 224), CLOISTER, False),
    ("be_door", (544, -128, 0), (768, 64, 224), GATE, False),
    ("garden", (768, -224, 0), (1536, 352, SKY_Z), GARDEN, True),
    ("pergola", (1216, 352, 0), (1504, 832, 256), CLOISTER, False),
    # A lane: rampart, stables, tower ----------------------------------------
    ("rampart", (-2800, -1856, WALK_Z), (-2512, 640, SKY_Z), WALK, True),
    ("alcove", (-2512, -160, WALK_Z), (-2384, 32, 352), WALK, False),
    ("stable_gate", (-2256, -1856, 0), (-2064, -1664, 176), STABLE, False),
    ("stables", (-2512, -1792, 0), (-2256, 640, 176), STABLE, False),
    ("tower", (-2800, 640, 0), (-2240, 1280, 448), GATE, False),
    # Nexus A: the great hall ------------------------------------------------
    ("hall_wdoor", (-2240, 960, 0), (-2176, 1248, 224), GATE, False),
    ("hall", (-2176, 896, 0), (-1216, 1728, 352), HALL, False),
    ("hall_nook", (-1792, 1728, 0), (-1600, 1920, 192), HALL, False),
    ("hall_sdoor", (-1920, 832, 0), (-1632, 896, 224), GATE, False),
    ("hall_ne", (-1408, 1728, 0), (-1216, 1792, 224), GATE, False),
    # Warden side: the keep ---------------------------------------------------
    ("keep", (-384, 640, 0), (384, 1152, 288), KEEP, False),
    ("kw_door", (-544, 832, 0), (-384, 1024, 224), GATE, False),
    ("ke_door", (384, 832, 0), (544, 1024, 224), GATE, False),
    ("keep_w", (-736, 320, 0), (-544, 1984, 256), KEEP, False),
    ("keep_e", (544, 320, 0), (736, 1984, 256), KEEP, False),
    ("keep_n", (-544, 1600, 0), (544, 1792, 224), KEEP, False),
    ("gallery_w", (-1408, 1792, 0), (-736, 1984, 224), KEEP, False),
    ("gallery_e", (736, 1792, 0), (1504, 1984, 224), KEEP, False),
    # Nexus B: the chapel court ----------------------------------------------
    ("court", (1216, 832, 0), (2560, 1792, SKY_Z), COURT, True),
    ("court_nook", (1984, 1792, 0), (2240, 1984, 192), COURT, False),
    # B lane: the east lists and the catacombs -------------------------------
    ("lists", (2240, -1856, 0), (2800, -768, SKY_Z), YARD, True),
    ("crypt_well", (2432, -768, CRYPT_Z), (2688, -480, SKY_Z), CRYPT, True),
    ("cata_a", (2464, -480, CRYPT_Z), (2656, 352, -32), CRYPT, False),
    ("cata_b", (1984, 352, CRYPT_Z), (2656, 544, -32), CRYPT, False),
    ("cata_up", (1984, 544, CRYPT_Z), (2176, 832, 176), CRYPT, False),
]

# Every opening between air boxes, as planned. Anything else is a bug.
CONNECTIONS = [
    ("camp", "camp_wdoor"), ("camp", "camp_edoor"), ("camp", "sap"),
    ("camp_wdoor", "ward_w"), ("camp_edoor", "ward_e"),
    ("sap", "barbican"), ("barbican", "gate_hall"),
    ("gate_hall", "murder_stair"), ("murder_stair", "window_room"), ("gate_hall", "bailey"),
    ("window_room", "win_1"), ("window_room", "win_2"), ("window_room", "win_door"),
    ("win_1", "battle_w"), ("win_2", "battle_e"), ("win_door", "battle_e"),
    ("battle_w", "battle_e"), ("battle_w", "bailey"), ("battle_e", "bailey"),
    ("bailey", "bw_door"), ("bw_door", "armoury"), ("armoury", "cloister"), ("cloister", "hall_sdoor"),
    ("bailey", "be_door"), ("be_door", "garden"), ("garden", "pergola"), ("pergola", "court"),
    ("ward_w", "rampart"), ("ward_w", "stable_gate"), ("stable_gate", "stables"), ("rampart", "alcove"),
    ("rampart", "tower"), ("stables", "tower"), ("tower", "hall_wdoor"),
    ("hall_wdoor", "hall"), ("hall", "hall_nook"), ("hall", "hall_sdoor"), ("hall", "hall_ne"),
    ("hall_ne", "gallery_w"),
    ("keep", "kw_door"), ("keep", "ke_door"), ("kw_door", "keep_w"), ("ke_door", "keep_e"),
    ("keep_w", "bailey"), ("keep_e", "bailey"), ("keep_w", "keep_n"), ("keep_e", "keep_n"),
    ("keep_w", "gallery_w"), ("keep_e", "gallery_e"), ("gallery_e", "court"),
    ("court", "court_nook"), ("court", "cata_up"),
    ("ward_e", "lists"), ("lists", "crypt_well"), ("crypt_well", "cata_a"), ("cata_a", "cata_b"),
    ("cata_b", "cata_up"),
]

#: Trees (floor points): yards, the bailey, the garden, the court.
TREES = [(-1088, -2048), (-2464, -2432), (1088, -2048), (2624, -2432), (-384, 480), (896, -96), (1344, 256),
         (1344, -128), (1440, 1280)]
#: Solid things standing in yards that fill lights must not sit in (x0, y0, x1, y1).
YARD_OBSTACLES = [(-1056, -2592, -928, -2080), (928, -2592, 1056, -2080)] + \
    [(x - 144, y - 144, x + 144, y + 144) for x, y in TREES]

# Gameplay volumes.
COV_ZONE = ((-640, -2560, 0), (640, -1984, 128))
WAR_ZONE = ((-384, 640, 0), (384, 1152, 128))
SITE_A = ((-1952, 1056, 0), (-1440, 1568, 128))
SITE_B = ((1792, 1152, 0), (2432, 1664, 128))
SITE_A_C = (-1696, 1312)
SITE_B_C = (2112, 1408)
COV_SPAWNS = [(-256, -2304), (-128, -2304), (0, -2304), (128, -2304), (256, -2304)]
WAR_SPAWNS = [(-192, 960), (-64, 960), (64, 960), (192, 960), (0, 832)]

# Bot hints: (kind, team, x, y[, floor z]) -- docs/design/map-rules.md §1.
HINTS = [
    # Nexus A (the great hall).
    (P.PLANT, P.BOTH, -1696, 1312), (P.PLANT, P.BOTH, -1856, 1152),
    (P.COVER, P.WARDENS, -1568, 1536), (P.COVER, P.WARDENS, -2080, 1632), (P.COVER, P.WARDENS, -1696, 1680, 16),
    (P.COVER, P.COVENANT, -2080, 992), (P.COVER, P.COVENANT, -1312, 992),
    (P.RETAKE, P.WARDENS, -1312, 1760), (P.RETAKE, P.WARDENS, -1760, 864),
    # Nexus B (the chapel court).
    (P.PLANT, P.BOTH, 2112, 1408), (P.PLANT, P.BOTH, 1952, 1248),
    (P.COVER, P.WARDENS, 2384, 1344), (P.COVER, P.WARDENS, 1344, 1664), (P.COVER, P.WARDENS, 2112, 1856),
    (P.COVER, P.COVENANT, 2272, 976), (P.COVER, P.COVENANT, 1376, 960),
    (P.RETAKE, P.WARDENS, 1312, 1760), (P.RETAKE, P.WARDENS, 1376, 640),
    # Chokes: the contested mid choke (the gate's north mouth, nearest to the
    # middle between the spawns), the rampart's tower end, the crypt stair.
    (P.CHOKE, P.BOTH, 0, -592), (P.CHOKE, P.BOTH, -2656, 512, WALK_Z), (P.CHOKE, P.BOTH, 2080, 768, 0),
    (P.CHOKE, P.BOTH, 1376, 736),
    # Sniper spots: the rampart's tower end, the window room.
    (P.SNIPER, P.BOTH, -2656, 576, WALK_Z), (P.SNIPER, P.BOTH, -160, -656, WALK_Z),
]


def negative_space() -> NegativeSpace:
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture=SKY, filler="ak_sandstone")
    for name, mins, maxs, (floor, wall, ceil), sky in AIR:
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil, sky=sky)
    ns.check_connections(CONNECTIONS)
    return ns


def build() -> MapFile:
    m = MapFile(TITLE)
    m.world(negative_space().build())
    _lighting(m)
    _gameplay(m)
    _camp(m)
    _wards(m)
    _gatehouse(m)
    _bailey(m)
    _a_link(m)
    _rampart_and_stables(m)
    _tower_and_hall(m)
    _keep(m)
    _garden(m)
    _court(m)
    _catacombs(m)
    _place(m, [P.tree((x, y, 0), leaves="ak_grass") for x, y in TREES])
    _walls(m)
    _fills(m)
    return m


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

def _place(m: MapFile, parts) -> None:
    P.merge(parts).place(m)


def _wagon(x: float, y: float, facing: str = "+x") -> P.Prefab:
    """A hay wagon: a 40 bed (crouch cover) on four wheels, a shaft."""
    f = P.Frame((x, y, 0), facing)
    det = [f.box(-80, 80, -40, 40, 16, 40, {"top": "ak_planks", "all": "wood_beam1"})]
    for s in (-56, 56):
        for t in (-44, 40):
            det.append(f.box(s - 16, s + 16, t, t + 4, 0, 32, "wood_beam1"))
    det.append(f.box(80, 144, -4, 4, 20, 28, "wood_beam1"))
    return P.Prefab(detail=det)


def _tomb(x: float, y: float, along: str, height: int = P.COVER_CROUCH) -> P.Prefab:
    """A stone tomb chest, 40 or 96 tall (crouch or standing cover)."""
    hx, hy = (64, 32) if along == "x" else (32, 64)
    # One clean box (P36: cover with clean edges; a plinth lip snagged a bot).
    return P.Prefab(detail=[box((x - hx, y - hy, 0), (x + hx, y + hy, height),
                                {"top": "stone_block1", "all": "ak_sandstone"})])


def _statue(x: float, y: float) -> P.Prefab:
    """A saint on a 96 x 96 plinth: the plinth (96) is standing cover, the
    figure above it (to 208) a landmark."""
    return P.Prefab(detail=[box((x - 48, y - 48, 0), (x + 48, y + 48, P.COVER_STAND),
                                {"top": TRIM, "all": "ak_sandstone"}),
                            prism((x, y), 22, 8, P.COVER_STAND, 176, "stone_block1"),
                            prism((x, y), 12, 8, 176, 200, "stone_block1"),
                            box((x - 40, y - 6, 144), (x + 40, y + 6, 156), "stone_block1")])


def _gap(c: float, half: float = 40) -> tuple[float, float]:
    return (c - half, c + half)


def _walls(m: MapFile) -> None:
    """Break the large blank walls: string courses at 128, pilasters every
    256-384, blind windows and banners (keeping clear of doors and fixtures)."""
    W = _dress_wall
    parts = [
        # Great hall (Nexus A).
        W((-2176, 896), (-1216, 896), "+y", 0, 352, [(-1944, -1608), _gap(-2048), _gap(-1504)]),
        W((-2176, 1728), (-1216, 1728), "-y", 0, 352,
          [(-1816, -1576), (-1432, -1216), _gap(-1984), _gap(-1472), _gap(-1936)]),
        W((-2176, 896), (-2176, 1728), "+x", 0, 352, [(936, 1272), _gap(1440), _gap(1600)]),
        W((-1216, 896), (-1216, 1728), "-x", 0, 352,
          [_gap(1088), _gap(1280), _gap(1184), _gap(1376), _gap(1536, 64)], every=288),
        P.banner((-1216, 1184, 176), "-x", "wardens"), P.banner((-1216, 1376, 176), "-x", "wardens"),
        P.banner((-2176, 1312, 176), "+x", "wardens"),
        _blind_window((-1216, 1536), "-x", 0),
        # The keep (Warden spawn).
        W((-384, 1152), (384, 1152), "-y", 0, 288, [_gap(-192), _gap(192), _gap(0, 112)], every=256),
        W((-384, 640), (384, 640), "+y", 0, 288, [_gap(-224, 64), _gap(224, 64)], every=256),
        W((-384, 640), (-384, 1152), "+x", 0, 288, [(808, 1048), _gap(704)], every=256),
        W((384, 640), (384, 1152), "-x", 0, 288, [(808, 1048), _gap(704)], every=256),
        _blind_window((-224, 640), "+y", 0), _blind_window((224, 640), "+y", 0),
        # Gate hall and barbican.
        W((-128, -1392), (-128, -432), "+x", 0, 176, [_gap(-1152), _gap(-704), (-1416, -1336)], every=256),
        W((128, -1392), (128, -432), "-x", 0, 176, [(-1128, -792), _gap(-560), (-1416, -1336)], every=256),
        W((-576, -1648), (256, -1648), "+y", 0, 256, [(-600, -360)], every=256),
        W((-576, -1392), (256, -1392), "-y", 0, 256, [(-152, 152)], every=256),
        # Chapel court (Nexus B).
        W((1216, 832), (1216, 1792), "+x", 0, 384, [_gap(1152), _gap(1536)]),
        W((1216, 832), (2560, 832), "+y", 0, 384, [(1192, 1528), (1960, 2200), _gap(1728)]),
        W((1216, 1792), (2560, 1792), "-y", 0, 384, [(1192, 1528), (1960, 2264), _gap(1600), _gap(2432)]),
        W((2560, 832), (2560, 1088), "-x", 0, 384, [_gap(960)]),
        # Bailey (mid).
        W((-544, 560), (544, 560), "-y", 0, 384, [_gap(-288, 48), _gap(288, 48), _gap(0), (96, 176)]),
        W((-544, -432), (-544, 560), "+x", 0, 384, [(-448, -128), _gap(-288), (72, 312), (296, 584)]),
        W((544, -432), (544, 560), "-x", 0, 384, [(-448, -128), _gap(-288), (-152, 88), (296, 584)]),
    ]
    _place(m, parts)


def _rampart_piers() -> P.Prefab:
    """Piers on the rampart's walls: 64 wide, 40 proud, walk to 512."""
    det = []
    for y in RAMPART_PIERS_W:
        det.append(box((-2800, y - 32, WALK_Z), (-2760, y + 32, 512), {"top": TRIM, "all": "ak_sandstone"}))
    for y in RAMPART_PIERS_E:
        det.append(box((-2552, y - 32, WALK_Z), (-2512, y + 32, 512), {"top": TRIM, "all": "ak_sandstone"}))
    return P.Prefab(detail=det)


def _hoarding(wall_x: float, y0: float, y1: float) -> P.Prefab:
    """A timber hoarding on the rampart's west wall: a deck 96 deep at 192
    above the walk on four corbels (nothing below head height)."""
    z = WALK_Z + 192
    det = [box((wall_x, y0, z), (wall_x + 96, y1, z + 16), "ak_timber"),
           box((wall_x + 88, y0, z + 16), (wall_x + 96, y1, z + 64), "wood_plank1")]
    for y in range(y0 + 16, y1, 80):
        det.append(box((wall_x, y, z - 40), (wall_x + 48, y + 16, z), "wood_beam1"))
    return P.Prefab(detail=det)


def _tent(x: float, y: float, along: str) -> P.Prefab:
    """A ridge tent, 160 x 96 and 96 tall, solid to the ground (standing cover
    that casts no shade on the floor, P33)."""
    f = P.Frame((x, y, 0), "+x" if along == "x" else "+y")
    tex = {"slope": "fm_canvas", "all": "wood_beam1"}
    det = [f.prism_s([(-48, 0), (0, P.COVER_STAND), (48, 0)], -80, 80, tex)]
    det += [f.box(s0, s0 + 8, -4, 4, P.COVER_STAND - 8, P.COVER_STAND + 16, "wood_beam1") for s0 in (-88, 80)]
    return P.Prefab(detail=det)


def _bales(x: float, y: float, count: int = 2, along: str = "x") -> P.Prefab:
    """Hay bales, 64 x 40 and 32 tall (low cover), in a row."""
    det = []
    for i in range(count):
        cx, cy = (x + i * 72, y) if along == "x" else (x, y + i * 72)
        hx, hy = (32, 20) if along == "x" else (20, 32)
        det.append(box((cx - hx, cy - hy, 0), (cx + hx, cy + hy, BALE_H), {"top": "ak_grass", "all": "ak_timber"}))
    return P.Prefab(detail=det)


def _ladder(x: float, wall_y: float, z: float = 0, run: int = 192, rise: int = 320) -> P.Prefab:
    """A siege ladder leaning on a north wall (``wall_y``), its foot ``run``
    south of it: two rails and rungs, all detail."""
    f = P.Frame((x, wall_y - run, z), "+y")
    det = []
    for t in (-28, 20):
        det.append(f.prism_t([(0, 0), (12, 0), (run, rise), (run - 12, rise)], t, t + 8, "wood_beam1"))
    for k in range(1, rise // 40):
        zz = k * 40
        s0 = run * zz / rise
        det.append(f.box(round(s0) - 4, round(s0) + 4, -20, 20, zz, zz + 6, "wood_beam1"))
    return P.Prefab(detail=det)


def _dress_wall(a: tuple, b: tuple, facing: str, z0: float, top: float, gaps=(), every: float = 320,
                course: bool = True, pilasters: bool = True) -> P.Prefab:
    """Break a blank wall: a string course (8 proud) at ``z0 + 128`` and
    pilasters (32 wide, 16 proud, floor to ``top``) every ``every`` units.
    ``a``..``b`` runs along the wall face (x, y); ``facing`` points into the
    room; ``gaps`` are (lo, hi) ranges along the wall (doors, fixtures) both
    pieces keep clear of."""
    horiz = a[1] == b[1]
    lo, hi = (min(a[0], b[0]), max(a[0], b[0])) if horiz else (min(a[1], b[1]), max(a[1], b[1]))
    fixed = a[1] if horiz else a[0]
    d = {"+x": 1, "-x": -1, "+y": 1, "-y": -1}[facing]

    def piece(u0, u1, out, z_lo, z_hi, tex):
        w0, w1 = sorted((fixed, fixed + d * out))
        if horiz:
            return box((u0, w0, z_lo), (u1, w1, z_hi), tex)
        return box((w0, u0, z_lo), (w1, u1, z_hi), tex)

    det = []
    if course:
        cuts = sorted((max(lo, g0), min(hi, g1)) for g0, g1 in gaps if g1 > lo and g0 < hi)
        u = lo
        for g0, g1 in cuts + [(hi, hi)]:
            if g0 - u >= 32:
                det.append(piece(u, g0, 8, z0 + 120, z0 + 128, TRIM))
            u = max(u, g1)
    if pilasters:
        u = lo + every / 2
        while u < hi - 48:
            if all(not (g0 - 48 < u < g1 + 48) for g0, g1 in gaps):
                det.append(piece(u - 16, u + 16, 16, z0, top, {"all": "ak_sandstone"}))
            u += every
    return P.Prefab(detail=det)


def _blind_window(wall: tuple, facing: str, z0: float) -> P.Prefab:
    """A blind window: a trim frame round a recessed timber panel on a solid
    wall, sill 144 above the floor (nothing to see through)."""
    return P.merge([P.decal((wall[0], wall[1], z0 + 144), facing, "ak_timber", 96, 128, 2),
                    P.window((wall[0], wall[1], z0), facing, 96, 128, 144, 0, frame=TRIM)])


def _stall_row(x0: float, x1: float, y0: float, y1: float, every: float) -> P.Prefab:
    """Stable stall partitions against the west wall (96 standing cover)."""
    out = []
    y = y0
    while y <= y1:
        out.append(P.low_wall((x0, y, 0), (x1, y, 0), P.COVER_STAND, 16, "ak_timber", cap="wood_beam1"))
        y += every
    return P.merge(out)


# ---------------------------------------------------------------------------
# Lighting and gameplay
# ---------------------------------------------------------------------------

def _lighting(m: MapFile) -> None:
    ws = m.worldspawn
    ws.set("_minlight", OUT.minlight)
    ws.set("_minlight_color", OUT.minlight_color)
    ws.set("_bouncescale", OUT.bouncescale)
    m.add(point_entity("light_environment", (0, 0, 520), **SUN))
    L.map_params(m, OUT, (0, 0, 128), SKY)


def _gameplay(m: MapFile) -> None:
    _place(m, [
        P.spawns("covenant", COV_SPAWNS, 90), P.buy_zone(*COV_ZONE, "covenant"),
        P.spawns("wardens", WAR_SPAWNS, 270), P.buy_zone(*WAR_ZONE, "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"),
        P.sandbox_start((0, 0, 0), 270),
        P.hints(HINTS),
        P.floor_marker((SITE_A_C[0], SITE_A_C[1], 0), "A", 192),
        P.floor_marker((SITE_B_C[0], SITE_B_C[1], 0), "B", 192),
        # Solid oak leaves (not a grate): nobody sees through the gate while it is shut.
        P.portcullis((0, -1376, 0), "x", 256, 176, open_delay=GATE_DELAY, texture="ak_door"),
    ])


# ---------------------------------------------------------------------------
# Covenant side
# ---------------------------------------------------------------------------

def _camp(m: MapFile) -> None:
    parts = [
        # Crimson banners on the curtain (north wall) and the palisade gates.
        P.banner((-320, -1984, 160), "-y", "covenant"), P.banner((320, -1984, 160), "-y", "covenant"),
        P.banner((-640, -2448, 128), "+x", "covenant"), P.banner((640, -2448, 128), "-x", "covenant"),
        P.door_frame((-704, -2272, 0), "y", 192, 192, 128, TRIM),
        P.door_frame((704, -2272, 0), "y", 192, 192, 128, TRIM),
        P.door_frame((-480, -1984, 0), "x", 192, 192, 0, "ak_timber"),
        # Supply piles along the south palisade (no canopies: they shade the floor), the trebuchet.
        P.crate_stack((-512, -2496, 0), "wide"), P.barrels((-352, -2512, 0), 2),
        P.crate_stack((512, -2496, 0), "low"), P.barrels((384, -2512, 0), 3),
        P.crate_stack((-416, -2112, 0), "tall"), P.crate_stack((-320, -2112, 0), "low"),
        P.crate_stack((-160, -2048, 0), "wide"),
        P.wall_torch((544, -1984, 176), "-y", OUT), P.wall_torch((-160, -1984, 176), "-y", OUT),
        P.brazier((-576, -2048, 0), OUT), P.brazier((576, -2464, 0), OUT),
        # Torches on the screens light the gate strips the screens shade.
        P.wall_torch((-960, -2448, 176), "+x", OUT), P.wall_torch((-960, -2240, 176), "+x", OUT),
        P.wall_torch((960, -2448, 176), "-x", OUT), P.wall_torch((960, -2240, 176), "-x", OUT),
    ]
    # Palisade screens outside the two camp gates: the exits turn north into
    # the wards, and no line runs ward to camp to ward along the south wall.
    m.world([box((-1024, -2560, 0), (-960, -2112, SCREEN_H), PALISADE),
             box((960, -2560, 0), (1024, -2112, SCREEN_H), PALISADE)])
    # Trebuchet frame in the camp's north-east: two A-frames and an arm, all above head height.
    tre = []
    for x in (224, 416):
        tre += [box((x - 8, -2112, 0), (x + 8, -2096, 256), "wood_beam1"),
                box((x - 8, -2016, 0), (x + 8, -2000, 256), "wood_beam1")]
    tre += [box((208, -2064, 240), (432, -2048, 256), "wood_beam1"),
            box((304, -2192, 248), (336, -1872 - 128, 264), "wood_beam1"),
            box((288, -2112, 0), (352, -2000, 40), {"top": "ak_planks", "all": "wood_beam1"})]
    parts.append(P.Prefab(detail=tre))
    _place(m, parts)


def _wards(m: MapFile) -> None:
    parts = [
        # West ward: the rampart stair (world steps) and siege debris.
        P.stair_flight((-2656, -2144, 0), "+y", 256, WALK_Z, "ak_sandstone", walls="ak_sandstone"),
        P.boulder((-1600, -2240, 0), 56, P.COVER_STAND, seed=1), P.boulder((-1984, -2048, 0), 40, seed=2),
        P.boulder((-1184, -2400, 0), 44, seed=5),
        P.crate_stack((-1408, -1984, 0), "tall"), P.crate_stack((-2112, -2368, 0), "wide"),
        P.low_wall((-2240, -2176, 0), (-1856, -2176, 0), P.COVER_CROUCH, 24, "ak_sandstone", cap=TRIM),
        P.buttress((-1600, -1856, 0), "-y", 64, 384, 64, "ak_sandstone"),
        P.buttress((-1088, -1856, 0), "-y", 64, 384, 64, "ak_sandstone"),
        P.door_frame((-2160, -1856, 0), "x", 192, 176, 0, "ak_timber"),
        # East ward: a camp of broken carts and rocks before the lists.
        P.boulder((1600, -2240, 0), 56, P.COVER_STAND, seed=3), P.boulder((1984, -2400, 0), 40, seed=6),
        P.crate_stack((1408, -1984, 0), "tall"), P.crate_stack((2112, -2112, 0), "wide"),
        _wagon(1184, -2368, "+x"),
        P.buttress((1600, -1856, 0), "-y", 64, 384, 64, "ak_sandstone"),
        P.buttress((1088, -1856, 0), "-y", 64, 384, 64, "ak_sandstone"),
        # East lists: the tilt barrier down the middle and hay bales.
        P.fence((2520, -1664, 0), (2520, -1088, 0), P.COVER_CROUCH, "wood_beam1"),
        P.crate_stack((2368, -1408, 0), "low", texture="ak_planks"),
        P.crate_stack((2688, -1216, 0), "tall", texture="ak_planks"),
        P.crate_stack((2368, -896, 0), "wide", texture="ak_planks"),
        P.brazier((2304, -1792, 0), OUT),
        # Yard dressing (cover and landmarks off the running lines): tents,
        # hay bales, a cart, siege ladders on the north walls, barrels.
        _tent(-2304, -2480, "x"), _bales(-1792, -2512, 3), _wagon(-1856, -1968, "+x"),
        _ladder(-1280, -1856), P.barrels((-1136, -2480, 0), 3),
        _tent(2400, -2480, "x"), _bales(1696, -1952, 2), _ladder(1344, -1856), P.barrels((2720, -1952, 0), 3),
        _tent(2720, -1440, "y"), _bales(2304, -1600, 2, "y"), P.barrels((2736, -1760, 0), 2),
        P.banner((2800, -1280, 160), "-x", "covenant"), P.banner((2240, -1088, 160), "+x", "covenant"),
    ]
    _place(m, parts)


# ---------------------------------------------------------------------------
# Mid: gatehouse and bailey
# ---------------------------------------------------------------------------

def _gatehouse(m: MapFile) -> None:
    parts = [
        P.vault_ribs((-576, -1648, 0), (256, -1392, 256), "x", spacing=192, rise=64, texture="stone_block1"),
        P.wall_torch((-576, -1520, 176), "+x", IN), P.wall_torch((256, -1520, 176), "-x", IN),
        P.door_frame((0, -1392, 0), "x", 256, 176, 0, TRIM),
        P.door_frame((0, -432, 0), "x", 256, 176, 0, TRIM),
        P.vault_ribs((-128, -1392, 0), (128, -432, 176), "y", spacing=192, rise=32, texture="stone_block1"),
        P.wall_torch((-128, -1152, 144), "+x", IN), P.wall_torch((-128, -704, 144), "+x", IN),
        P.wall_torch((128, -560, 144), "-x", IN),
        # The murder stair up to the window room.
        P.stair_flight((224, -1104, 0), "+y", 192, WALK_Z, "ak_sandstone"),
        # Window room: frames and a table of maps.
        # Murder windows: 64 x 72 openings barred by a grate (func_wall): sight
        # and spells pass, players do not.
        P.window((-64, -592, WALK_Z), "-y", 64, 72, 40, 32, frame=TRIM, pane="{grate1"),
        P.window((64, -592, WALK_Z), "-y", 64, 72, 40, 32, frame=TRIM, pane="{grate1"),
        P.bookshelf((-160, -816, WALK_Z), "+y", 160, 128),
        P.beams((-320, -816, WALK_Z), (320, -592, 352), "x", spacing=128, texture="ak_timber"),
        # Battlements: a crenellated parapet on the bailey side, the
        # gatehouse banner and the stairs from the bailey's south corners.
        # The parapet leaves a gap over the wagon (the signature route lands there).
        P.parapet((-416, -444, WALK_Z), (-368, -444, WALK_Z), texture="ak_sandstone", cap=TRIM),
        P.parapet((-176, -444, WALK_Z), (416, -444, WALK_Z), texture="ak_sandstone", cap=TRIM),
        P.stair_flight((-480, -144, 0), "-y", 128, WALK_Z, "ak_sandstone", walls="ak_sandstone"),
        P.stair_flight((480, -144, 0), "-y", 128, WALK_Z, "ak_sandstone", walls="ak_sandstone"),
        P.banner((-288, -560, 256), "+y", "wardens"), P.banner((288, -560, 256), "+y", "covenant"),
        # The signature skill route: the battlement lip over the wagon.
        P.Prefab(detail=[box((-352, -436, WALK_Z - 16), (-192, -432, WALK_Z), "kit_skill")]),
        _wagon(-272, -376, "+x"),
    ]
    _place(m, parts)


def _bailey(m: MapFile) -> None:
    # Well house: a 56 platform (crouch-jump, kit_skill lips), the well ring
    # (40 on the platform: 96 from the floor) and a roof on four posts.
    cx, cy = 160, 192
    h = 96
    plat = box((cx - h, cy - h, 0), (cx + h, cy + h, P.LEDGE_CROUCH_JUMP),
               {"top": "ak_flagstone", "+x": "kit_skill", "-x": "kit_skill", "+y": "kit_skill",
                "-y": "kit_skill", "all": "ak_sandstone"})
    well = [prism((cx, cy), 40, 8, P.LEDGE_CROUCH_JUMP, P.COVER_STAND, "stone_block1")]
    roof_z = 232
    posts = [box((cx + sx - 8, cy + sy - 8, P.LEDGE_CROUCH_JUMP), (cx + sx + 8, cy + sy + 8, roof_z), "wood_beam1")
             for sx in (-80, 80) for sy in (-80, 80)]
    roof = [wedge((cx - 112, cy - 112, roof_z), (cx, cy + 112, roof_z + 64), "+x", "ak_rooftile"),
            wedge((cx, cy - 112, roof_z), (cx + 112, cy + 112, roof_z + 64), "-x", "ak_rooftile")]
    m.world([plat])
    parts = [
        P.Prefab(detail=well + posts + roof),
        # Cover: a stack by each keep door, a low wall, barrels, a cart.
        P.crate_stack((-352, 352, 0), "tall"), P.crate_stack((352, 416, 0), "low"),
        P.low_wall((-320, -96, 0), (-128, -96, 0), P.COVER_CROUCH, 24, "ak_sandstone", cap=TRIM),
        P.crate_stack((256, -224, 0), "wide"), P.barrels((-160, 160, 0), 3),
        P.door_frame((-544, 192, 0), "y", 192, 224, 0, TRIM), P.door_frame((544, -32, 0), "y", 192, 224, 0, TRIM),
        P.arch((-544, 440, 0), "y", 240, 112, 256, 32, "round", wall="ak_sandstone", trim=TRIM),
        P.arch((544, 440, 0), "y", 240, 112, 256, 32, "round", wall="ak_sandstone", trim=TRIM),
        P.buttress((-288, 560, 0), "-y", 64, 384, 64, "ak_sandstone"),
        P.buttress((288, 560, 0), "-y", 64, 384, 64, "ak_sandstone"),
        P.wall_torch((-544, -288, 176), "+x", OUT), P.wall_torch((544, -288, 176), "-x", OUT),
        P.wall_torch((0, 560, 176), "-y", OUT),
        _bales(-448, -16, 2, "y"), _ladder(128, 560), P.barrels((-160, 448, 0), 2),
    ]
    _place(m, parts)


def _a_link(m: MapFile) -> None:
    parts = [
        P.beams((-1600, -32, 0), (-672, 288, 256), "x", spacing=160, texture="ak_timber"),
        P.bookshelf((-1280, 288, 0), "-y", 192, 128),
        # The weapon rack (96) across the armoury's north half: no eye line runs
        # cloister -> armoury -> bailey -> garden.
        P.low_wall((-1024, 96, 0), (-1024, 288, 0), P.COVER_STAND, 24, "ak_timber", cap="wood_beam1"),
        P.table((-800, 0, 0), "+x"), P.crate_stack((-1408, 0, 0), "low"),
        P.wall_torch((-1008, -32, 176), "+y", IN),
        P.wall_torch((-1920, 384, 160), "+x", IN), P.wall_torch((-1600, 640, 160), "-x", IN),
        P.crate_stack((-1792, 512, 0), "low"),
        P.plaque((-1600, 768, 96), "-x", "A"),
    ]
    _place(m, parts)


# ---------------------------------------------------------------------------
# A lane: rampart, stables, stair tower, great hall
# ---------------------------------------------------------------------------

def _rampart_and_stables(m: MapFile) -> None:
    parts = [
        # Rhythm: wall piers 40 proud every 384, staggered west and east, make
        # shallow pockets; cover sits in the pockets at mixed heights.
        _rampart_piers(),
        P.crate_stack((-2768, -1472, WALK_Z), "tall"),
        P.low_wall((-2600, -1280, WALK_Z), (-2512, -1280, WALK_Z), P.COVER_STAND, 48, "ak_sandstone", cap=TRIM),
        P.brazier((-2760, -704, WALK_Z), OUT),
        P.low_wall((-2600, -896, WALK_Z), (-2512, -896, WALK_Z), P.COVER_STAND, 48, "ak_sandstone", cap=TRIM),
        P.low_wall((-2800, -320, WALK_Z), (-2712, -320, WALK_Z), P.COVER_CROUCH, 48, "ak_sandstone", cap=TRIM),
        P.low_wall((-2600, 256, WALK_Z), (-2512, 256, WALK_Z), P.COVER_STAND, 48, "ak_sandstone", cap=TRIM),
        P.crate((-2768, 448, WALK_Z), 64, 32, "ak_planks"),
        # Landmarks at the thirds: the south banner, the middle brazier in a west
        # pocket, the north hoarding (a timber gallery on corbels, above head).
        P.banner((-2760, -1088, WALK_Z + 160), "+x", "wardens"),
        P.barrels((-2784, 48, WALK_Z), 3),
        _hoarding(-2800, 320, 576),
        # The guard alcove: a hanging lantern (its landmark) and an arch.
        P.hanging_lantern((-2432, -64, 352), 48, recipe=IN),
        P.arch((-2512, -64, WALK_Z), "y", 192, 64, 160, 16, "round", wall="ak_sandstone", trim=TRIM),
        # Stables: stalls along the west side, hay, lanterns.
        _stall_row(-2512, -2400, -1536, 448, 256),
        P.crate_stack((-2320, -1216, 0), "low", texture="ak_planks"),
        P.crate_stack((-2320, -192, 0), "tall", texture="ak_planks"),
        P.beams((-2512, -1856, 0), (-2256, 640, 176), "x", spacing=256, texture="ak_timber"),
    ]
    for y in (-1536, -768, 0, 384):
        parts.append(P.hanging_lantern((-2384, y, 176), 40, recipe=IN))
    _place(m, parts)


def _tower_and_hall(m: MapFile) -> None:
    # Tower: a landing at rampart height and a flight down to the floor.
    m.world(box((-2800, 640, 0), (-2512, 896, WALK_Z), STONE))
    parts = [
        P.stair_flight((-2656, 1184, 0), "-y", 256, WALK_Z, "ak_sandstone"),
        P.railing((-2512, 640, WALK_Z), (-2512, 896, WALK_Z), texture="wood_beam1"),
        P.brazier((-2752, 704, WALK_Z), IN),
        P.wall_torch((-2240, 768, 176), "-x", IN),
        P.door_frame((-2208, 1104, 0), "y", 288, 224, 64, TRIM),
        P.plaque((-2240, 896, 96), "-x", "A"),
    ]
    _place(m, parts)
    _hall(m)


def _hall(m: MapFile) -> None:
    cx, cy = SITE_A_C
    # Dais (16, a step) and the high-backed throne at its north edge.
    m.world(box((cx - 128, 1440, 0), (cx + 128, 1632, 16), {"top": "ak_planks", "all": TRIM}))
    # The throne's high back (96 above the dais, 224 wide) screens the NE door from the west door.
    m.world(box((cx - 112, 1600, 16), (cx + 112, 1632, 112), {"top": TRIM, "all": "ak_timber"}))
    parts = [
        # Ring of pillars round the dais (standing cover in the plant area).
        P.column((cx - 288, 1120), 24, 0, 352, "ak_sandstone", TRIM),
        P.column((cx + 288, 1120), 24, 0, 352, "ak_sandstone", TRIM),
        P.column((cx - 352, 1440), 24, 0, 352, "ak_sandstone", TRIM),
        P.column((cx + 352, 1440), 24, 0, 352, "ak_sandstone", TRIM),
        P.column((cx - 240, 1680), 24, 0, 352, "ak_sandstone", TRIM),
        P.column((-1680, 1524), 24, 0, 352, "ak_sandstone", TRIM),
        # The screens passage: a timber screen (224) in front of the NE door
        # turns that entrance into an L, so no spot in the hall watches all
        # three doors.
        P.Prefab(detail=[box((-1472, 1584, 0), (-1216, 1600, 224), {"top": "wood_beam1", "all": "ak_timber"}),
                         box((-1472, 1576, 0), (-1456, 1608, 232), "wood_beam1")]),
        # A suit of armour on its stand closes the last line from the west door
        # past the throne into the screens passage.
        P.Prefab(detail=[prism((-1856, 1248), 16, 8, 0, 88, "metal_plate1"),
                         prism((-1856, 1248), 10, 8, 88, 108, "metal_plate1")]),
        # Site cover (5 pieces plus the dais and throne): a long table stood on
        # end (96) cuts the west door's line to the plant area; a weapon rack
        # (40) is the south door's first cover, an iron-bound chest (40) the NE
        # door's; a toppled chandelier (24) and an overturned bench (16) are low.
        P.Prefab(detail=[box((-1960, 1184, 0), (-1936, 1296, P.COVER_STAND), {"top": "ak_planks",
                                                                              "all": "wood_plank1"})]),
        P.low_wall((-1840, 1072, 0), (-1712, 1072, 0), P.COVER_CROUCH, 24, "ak_timber", cap="wood_beam1"),
        P.Prefab(detail=[box((-1424, 1520, 0), (-1360, 1584, P.COVER_CROUCH), {"top": "metal_plate1",
                                                                               "all": "ak_timber"})]),
        P.Prefab(detail=[prism((-1600, 1216), 48, 8, 0, 24, "metal_plate1"),
                         box((-1560, 1212, 0), (-1488, 1220, 8), "metal_plate1")]),
        P.Prefab(detail=[box((-1856, 1424, 0), (-1728, 1440, 16), "wood_plank1")]),
        P.brazier((cx - 96, 1560, 16), IN), P.brazier((cx + 96, 1560, 16), IN),
        P.chandelier((cx, 1056, 352), 96, recipe=IN), P.chandelier((-1408, 1312, 352), 96, recipe=IN),
        P.chandelier((-2000, 1312, 352), 96, recipe=IN),
        P.beams((-2176, 896, 0), (-1216, 1728, 352), "y", spacing=192, texture="ak_timber"),
        P.door_frame((-1776, 896, 0), "x", 288, 224, 0, TRIM),
        P.door_frame((-1312, 1728, 0), "x", 192, 224, 0, TRIM),
        P.plaque((-1152, 1792, 96), "+y", "A"),
        P.decal((cx, 1920, 32), "-y", "ak_door", 128, 128, 4),
    ]
    for pos, facing in (((-2176, 1440), "+x"), ((-2176, 1600), "+x"), ((-1216, 1088), "-x"), ((-1216, 1280), "-x"),
                        ((-1984, 1728), "-y"), ((-1472, 1728), "-y"), ((-2048, 896), "+y"), ((-1504, 896), "+y")):
        parts.append(P.wall_torch((pos[0], pos[1], 176), facing, IN))
    _place(m, parts)
    L.site_light(m, (cx, cy, 0), "A", IN)


# ---------------------------------------------------------------------------
# Warden side: the keep
# ---------------------------------------------------------------------------

def _keep(m: MapFile) -> None:
    parts = [
        P.banner((-192, 1152, 128), "-y", "wardens"), P.banner((192, 1152, 128), "-y", "wardens"),
        P.banner((-384, 704, 128), "+x", "wardens"), P.banner((384, 704, 128), "-x", "wardens"),
        P.beams((-384, 640, 0), (384, 1152, 288), "x", spacing=128, texture="ak_timber"),
        P.door_frame((-464, 928, 0), "y", 192, 224, 160, TRIM), P.door_frame((464, 928, 0), "y", 192, 224, 160, TRIM),
        P.bench((-256, 704, 0), "+x", 128, back=True), P.bench((256, 704, 0), "+x", 128, back=True),
        P.table((0, 1088, 0), "+x", 192), P.candles((0, 1088, 40), IN),
        P.column_square((0, 704), 48, 0, 288, "ak_sandstone", TRIM),
    ]
    _place(m, parts)


# ---------------------------------------------------------------------------
# B: garden, chapel court
# ---------------------------------------------------------------------------

def _garden(m: MapFile) -> None:
    # Fountain: a 40 basin (crouch cover) with a 96 centre (standing cover).
    fx, fy = 1120, 64
    m.world([prism((fx, fy), 96, 8, 0, P.COVER_CROUCH, {"top": "stone_block1", "all": "ak_sandstone"})])
    parts = [
        P.Prefab(detail=[prism((fx, fy), 24, 8, P.COVER_CROUCH, P.COVER_STAND, "ak_sandstone"),
                         prism((fx, fy), 48, 8, P.COVER_STAND, P.COVER_STAND + 16, TRIM)]),
        P.bush((928, 256, 0), 40), P.bush((1376, 64, 0), 32),
        P.low_wall((864, 128, 0), (1024, 128, 0), P.COVER_STAND, 24, "ak_sandstone", cap=TRIM),
        P.bench((1120, -160, 0), "+y", 128),
        # Pergola: timber frame along the walk.
        P.beams((1216, 352, 0), (1504, 832, 256), "x", spacing=96, texture="ak_timber"),
        P.wall_torch((1216, 592, 160), "+x", IN),
        P.door_frame((1360, 832, 0), "x", 288, 256, 0, TRIM),
        P.plaque((1216, 768, 96), "+x", "B"), P.plaque((1184, 1984, 96), "-y", "B"),
    ]
    _place(m, parts)


def _court(m: MapFile) -> None:
    cx, cy = SITE_B_C
    # Aisle roof (112) along the east wall, and its 56 tomb plinth.
    m.world([box((2432, 1088, 0), (2560, 1600, 112), {"top": "ak_rooftile", "-x": "kit_skill", "-y": "kit_skill",
                                                      "all": "ak_sandstone"}),
             box((2368, 1024, 0), (2496, 1088, P.LEDGE_CROUCH_JUMP), {"top": "stone_block1", "-x": "kit_skill",
                                                                      "-y": "kit_skill", "all": "ak_sandstone"})])
    parts = [
        # Site cover (6 pieces): the saint's statue on its plinth (96) cuts the
        # pergola gate's line to the plant area; two tombs (40); a fallen
        # column drum (32) and two pews carried out of the chapel (16).
        _statue(1856, 1216),
        _tomb(2048, 1504, "x"), _tomb(2272, 1296, "y"),
        P.Prefab(detail=[box((2160, 1568, 0), (2320, 1608, 32), {"top": "stone_block1", "all": "ak_sandstone"})]),
        P.bench((1984, 1328, 0), "+y", 128), P.bench((2240, 1488, 0), "+y", 96),
        # First cover at each entrance: the founder's tomb by the pergola gate,
        # the churchyard wall by the NW door, the headhouse by the crypt stair.
        # The founder's tomb (96) just inside the pergola gate: that gate's
        # first cover, and it hides the gate from the court's north strip.
        P.Prefab(detail=[box((1440, 944, 0), (1632, 1024, P.COVER_STAND), {"top": "stone_block1",
                                                                           "all": "ak_sandstone"})]),
        # The churchyard wall (192) with its gate pier: the NW door opens
        # through a 288-deep yard east along the north wall, not into the whole
        # court. The crypt's headhouse wall (192) turns the stair top east and
        # west. With them no spot in the court sees all three entrances.
        P.Prefab(detail=[box((1216, 1472, 0), (1856, 1504, 192), {"top": TRIM, "all": "ak_sandstone"}),
                         box((1808, 1440, 0), (1856, 1520, 224), {"top": TRIM, "all": "ak_sandstone"}),
                         box((1920, 1024, 0), (2240, 1056, 192), {"top": TRIM, "all": "ak_sandstone"})]),
        P.railing((2432, 1600, 112), (2560, 1600, 112), texture="wood_beam1"),
        # Chapel front: a pointed arch over the nook, a rose window above.
        P.arch((2112, 1792, 0), "x", 256, 64, 192, 32, "round", wall="ak_sandstone", trim=TRIM),
        P.decal((2112, 1984, 16), "-y", "ak_door", 128, 160, 4),
        P.arcane_lantern((1984, 1888, 160), "+x", IN), P.arcane_lantern((2240, 1888, 160), "-x", IN),
        P.decal((2112, 1792, 320), "-y", "rune_glow1", 96, 96, 4),
        P.door_frame((2080, 832, 0), "x", 192, 176, 0, TRIM),
        P.door_frame((1360, 1792, 0), "x", 288, 224, 0, TRIM),
        P.plaque((1984, 736, 96), "+x", "B"),
    ]
    for pos, facing in (((1216, 1152), "+x"), ((1216, 1536), "+x"), ((2560, 960), "-x"), ((1600, 1792), "-y"),
                        ((2432, 1792), "-y"), ((1728, 832), "+y")):
        parts.append(P.arcane_lantern((pos[0], pos[1], 192), facing, OUT))
    _place(m, parts)
    L.site_light(m, (cx, cy, 0), "B", IN)


def _catacombs(m: MapFile) -> None:
    parts = [
        P.stair_flight((2560, -480, CRYPT_Z), "-y", 256, WALK_Z, "stone_floor1", walls="rock1"),
        P.stair_flight((2080, 544, CRYPT_Z), "+y", 192, WALK_Z, "stone_floor1"),
    ]
    # Bone niches (decals) and sarcophagi along the tunnel, candles.
    for y in (-320, 0, 256):
        parts.append(P.candles((2640, y, CRYPT_Z + 48), IN))
        parts.append(P.Prefab(detail=[box((2640, y - 32, CRYPT_Z), (2656, y + 32, CRYPT_Z + 48), "stone_block1")]))
    for x in (2400, 2304):
        parts.append(P.candles((x, 528, CRYPT_Z + 48), IN))
        parts.append(P.Prefab(detail=[box((x - 32, 528, CRYPT_Z), (x + 32, 544, CRYPT_Z + 48), "stone_block1")]))
    _place(m, parts)


# ---------------------------------------------------------------------------
# Fill lights
# ---------------------------------------------------------------------------

#: Roofed rooms whose fixtures light them on their own (or that are openings).
NO_FILL = {"win_1", "win_2", "win_door", "hall_sdoor", "kw_door", "ke_door"}
#: Sky boxes too narrow or too shadowed for the sky dome alone: full fill.
SKY_FILL = {"rampart", "lists", "crypt_well", "battle_w", "battle_e"}
#: Yards in the long shadow of the low sun: a softer fill grid (the sky dome
#: gives them about 55-60 on its own; rooms want 70-175).
YARD_FILL = {"camp": 170, "ward_w": 150, "ward_e": 150, "bailey": 180, "garden": 240, "court": 180}
YARD_SPACING = 448
#: High and long-reaching, so the fill is flat (P33: 4:1 at most).
YARD_LIGHT_Z = 320
YARD_WAIT = 0.35


def _fills(m: MapFile) -> None:
    for name, mins, maxs, _, sky in AIR:
        if name in NO_FILL:
            continue
        colour = L.COOL if name in ("cata_a", "cata_b", "cata_up", "court_nook", "court") else L.NEUTRAL
        if sky:
            if name in YARD_FILL:
                _yard_fill(m, mins, maxs, YARD_FILL[name], colour)
            elif name in SKY_FILL:
                top = (maxs[0], maxs[1], mins[2] + 288)
                L.fill_lights(m, mins, top, OUT, colour)
            continue
        L.fill_lights(m, mins, maxs, IN, colour)


def _yard_fill(m: MapFile, mins, maxs, value: int, colour) -> None:
    """A soft grid of fill lights YARD_LIGHT_Z above a yard's floor, YARD_SPACING apart."""
    nx = max(1, round((maxs[0] - mins[0]) / YARD_SPACING))
    ny = max(1, round((maxs[1] - mins[1]) / YARD_SPACING))
    fixture = L.Fixture(value, YARD_WAIT)
    for i in range(nx):
        for j in range(ny):
            x = mins[0] + (i + 0.5) * (maxs[0] - mins[0]) / nx
            y = mins[1] + (j + 0.5) * (maxs[1] - mins[1]) / ny
            x, y = _clear_spot(x, y, mins, maxs)
            L.light(m, (round(x), round(y), mins[2] + YARD_LIGHT_Z), fixture, colour)


def _clear_spot(x: float, y: float, mins, maxs) -> tuple[float, float]:
    """Step a yard light out of trees and screens (qbsp warns on a light in solid)."""
    for dx, dy in ((0, 0), (192, 0), (-192, 0), (0, 192), (0, -192), (192, 192), (-192, -192), (320, 0), (-320, 0)):
        px, py = x + dx, y + dy
        inside = mins[0] + 32 < px < maxs[0] - 32 and mins[1] + 32 < py < maxs[1] - 32
        if inside and not any(a < px < c and b < py < d for a, b, c, d in YARD_OBSTACLES):
            return px, py
    raise ValueError(f"no clear spot for a yard light near ({x}, {y})")
