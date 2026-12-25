"""Mirewood Abbey, a ruined monastery in a marsh under a bright overcast (`sky_mire`), half outdoors and compact: no
room is longer than 736, no yard longer than 1,312.

The A lane goes through the infirmary to the roofless nave; the B lane follows the precinct wall past the boathouse to
the scriptorium; mid is the cloister, whose walks run round an open garth, with the flooded undercroft below it.
Everything that stands on a floor is in COVER or PIERS, with the reason it stands there."""

import math
from dataclasses import replace

from .. import dressing as D, lighting as L, prefabs as P
from ..brushes import box, stairs
from ..mapfile import MapFile, point_entity
from ..negspace import NegativeSpace, Walls

NAME = "mirewood_abbey"
TITLE = "Mirewood Abbey"
SKY = "sky_mire"

ROOF_Z = 288                # the tops of the yards' walls: the roofs stand on them, under the open sky
SKY_Z = 704                 # one sky height
ENV_MINS = (-1696, -1888, -256)
ENV_MAXS = (1760, 1600, 768)
UC_Z = -192                 # the undercroft's floor and ceiling, and its wading water (24 deep: nobody swims)
UC_CEIL = -32
UC_WATER = UC_Z + 24
CANAL_Z = -40               # the canal's bed: a missed jump wades out
CHOIR_Z = 32                # the nave's choir, two steps up
SILL_Z = 208                # the sill of the nave's great window

# The overcast recipe turned to the painted sky's veiled sun (azimuth 60, elevation 38).
MW = replace(L.OVERCAST, minlight=94, fill=L.Fixture(240, 0.5),
             fixtures={"torch": L.Fixture(200, 0.7), "great_torch": L.Fixture(200, 0.65),
                       "site": L.Fixture(150, 0.7)},
             sun={"angle": 240, "pitch": -38, "_light": 150, "_color": (240, 234, 206), "_ambient": 540,
                  "_ambient_color": (212, 217, 206), "_penumbra": 8})
SKIN = P.Skin("mw_cover_hi", "mw_cover_lo", "mw_trim", "mw_column")

# Theme rows: (floor, wall, ceiling).
BASE = ("mw_base", 64)
FRIEZE = ("mw_frieze", 64)
BLIND = ("mw_arcade", 128)  # a dado of blind arches, one panel high
DOOR = ("mw_flag", "mw_stone", "mw_stone")
GRAVE = ("mw_flag", Walls("mw_bigstone", BASE), "mw_stone")
MARSH = ("mw_flag", Walls("mw_bigstone", BASE), "mw_stone")
CANAL = ("mw_flag", Walls("mw_bigstone", BASE), "mw_stone")
BED = ("mw_mud", "mw_bigstone", "mw_stone")
HEARTH = ("ef_ember", "ef_brick", "ef_brick")
OPEN = ("mw_slate", SKY, "mw_stone")
CHAPTER = ("mw_flag", Walls("mw_plaster", BLIND, FRIEZE), "mw_stone")
SACRISTY = ("vt_checker", Walls("mw_plaster", ("vt_panel", 128), FRIEZE), "ak_timber")
INFIRMARY = ("ak_planks", Walls("mw_plaster", BASE), "mw_board")
NARTHEX = ("mw_flag", Walls("mw_bigstone", BASE, FRIEZE), "mw_coffer")
NAVE = ("mw_flag", Walls("mw_ruin", BASE), "mw_stone")
WINDOW = ("mw_slab", "mw_stone", "mw_stone")
GARDEN = ("mw_flag", Walls("mw_ruin", BASE), "mw_stone")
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
    ("ref_fire", (-1136, 1504, 40), (-976, 1560, 168), HEARTH, False),
    ("warm_fire", (-728, 896, 40), (-672, 1056, 168), HEARTH, False),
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
    # The canal beside the boathouse, open to the sky: its bed lies under the gap of the strafe jump (skill route).
    ("canal", (1456, -160, 0), (1632, 352, ROOF_Z), CANAL, True),
    ("canal_bed", (1456, 2, CANAL_Z), (1632, 222, 0), BED, False),
    ("canal_steps", (1576, -70, CANAL_Z), (1632, 2, 0), BED, False),
    ("boathouse", (1072, 0, 0), (1440, 224, 192), BOATS, False),
    ("boat_n", (1264, 224, 0), (1424, 256, 176), BOATS, False),
    ("marsh_n", (1040, 256, 0), (1456, 1184, ROOF_Z), MARSH, True),
    # The open sky over the yards: wider than they are, so roofs and towers show.
    ("up_grave", (608, -1824, ROOF_Z), (1536, -1152, SKY_Z), OPEN, True),
    ("up_marsh_s", (944, -1120, ROOF_Z), (1536, 64, SKY_Z), OPEN, True),
    ("up_marsh_n", (944, 192, ROOF_Z), (1536, 1280, SKY_Z), OPEN, True),
    ("up_cloister", (-668, -544, ROOF_Z), (560, 672, SKY_Z), OPEN, True),
    ("up_nave", (-1632, -832, ROOF_Z), (-864, 540, SKY_Z), OPEN, True),
    ("up_garden", (-856, -1120, ROOF_Z), (-512, -512, SKY_Z), OPEN, True),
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

# Everything that stands on a floor: corner, opposite corner, height, floor.
LOW, HIGH = P.COVER_CROUCH, P.COVER_STAND
GARTH = 304  # half the open square of the cloister: the middle line of its arcade
COVER = [
    # The Covenant's rooms: a nook that hides the way to the cloister from the way to the larder.
    ((176, -720), (224, -640), HIGH, 0),
    # The A lane: one block in each room between its two doors.
    ((-576, -1360), (-480, -1312), HIGH, 0), ((-1040, -1152), (-944, -1104), HIGH, 0),
    ((-1232, -1264), (-1104, -1232), LOW, 0), ((-728, -888), (-632, -840), HIGH, 0),
    # Nexus A: a block that cuts the long view up the nave; low walls south and north of the site, for the hold and for
    # the post-plant; the altar on the choir, the Wardens' raised hold.
    ((-1296, -472), (-1200, -424), HIGH, 0), ((-1328, -112), (-1200, -80), LOW, 0),
    ((-1296, 192), (-1168, 224), LOW, 0),
    ((-1328, 416), (-1200, 448), LOW, CHOIR_Z),
    # Mid: the well-head in the middle of the garth stops every line from walk to walk; the end bays of the arcade are
    # walled up breast-high; a kerb by the hole into the undercroft.
    ((-64, -64), (64, 64), HIGH, 0), ((128, -288), (152, -160), LOW, 0),
    *(((a, GARTH * k - 12), (a + 144, GARTH * k + 12), LOW, 0) for a in (-272, 128) for k in (-1, 1)),
    *(((GARTH * k - 12, a), (GARTH * k + 12, a + 144), LOW, 0) for a in (-272, 128) for k in (-1, 1)),
    # The undercroft: low walls in the water between the piers, on the way from either stair to the hole.
    ((80, -624), (208, -592), LOW, UC_Z), ((368, -440), (400, -312), LOW, UC_Z), ((72, -176), (104, -80), LOW, UC_Z),
    # The B lane: a screen in the larder, then high and low by turns along the precinct wall.
    ((808, -624), (904, -576), HIGH, 0), ((1200, -656), (1296, -608), HIGH, 0), ((1296, -368), (1424, -336), LOW, 0),
    ((1168, 576), (1264, 624), HIGH, 0), ((1296, 832), (1424, 864), LOW, 0),
    # The parlour: a wall at the head of the undercroft's stair.
    ((736, 240), (760, 304), LOW, 0),
    # Nexus B: three presses cut the hall into aisles, one against each way in; two low desks between them.
    ((336, 1024), (384, 1152), HIGH, 0), ((384, 736), (432, 864), HIGH, 0), ((784, 768), (832, 896), HIGH, 0),
    ((544, 752), (672, 784), LOW, 0), ((688, 1008), (720, 1136), LOW, 0),
]
# Piers: middle, size, floor, top.
NAVE_X, NAVE_Y = (-1408, -1088), (-576, -288, 0, 288)
PIERS = [
    ((144, -1248), (72, 72), 0, 272),        # the chapter house: its one pillar carries the vault and parts the ways
    ((-480, 960), (128, 128), 0, 240),       # the warming house: hides the cloister's door from the refectory's
    *(((x, y), (64, 64), 0, 240) for x in NAVE_X for y in NAVE_Y),
    *(((x * GARTH, y * GARTH), (64, 64), 0, 192) for x in (-1, 1) for y in (-1, 1)),
    *(((a, k * GARTH), (56, 56), 0, 192) for a in (-100, 100) for k in (-1, 1)),
    *(((k * GARTH, a), (56, 56), 0, 192) for a in (-100, 100) for k in (-1, 1)),
    *(((x, y), (56, 56), UC_Z, UC_CEIL) for x, y in ((-16, -500), (-16, -230), (312, -500), (344, -240))),
]

# Bot hints: (kind, team, x, y[, floor z]).
HINTS = [
    (P.PLANT, P.BOTH, -1248, 64), (P.PLANT, P.BOTH, -1376, 144),
    (P.COVER, P.WARDENS, -1264, 480, CHOIR_Z), (P.COVER, P.WARDENS, -1456, 432, CHOIR_Z),
    (P.COVER, P.WARDENS, -1040, 160), (P.COVER, P.WARDENS, -1264, -40),
    (P.COVER, P.COVENANT, -1040, -400), (P.COVER, P.COVENANT, -1460, -300),
    (P.RETAKE, P.WARDENS, -1184, 800), (P.RETAKE, P.WARDENS, -784, -240),
    (P.PLANT, P.BOTH, 592, 928), (P.PLANT, P.BOTH, 448, 1040),
    (P.COVER, P.WARDENS, 280, 1088), (P.COVER, P.WARDENS, 320, 704), (P.COVER, P.WARDENS, 608, 1160),
    (P.COVER, P.WARDENS, 848, 1184),
    (P.COVER, P.COVENANT, 880, 720), (P.COVER, P.COVENANT, 976, 1056),
    (P.RETAKE, P.WARDENS, -64, 1168), (P.RETAKE, P.WARDENS, 392, 400),
    (P.CHOKE, P.BOTH, 216, 0), (P.CHOKE, P.BOTH, -1280, -912), (P.CHOKE, P.BOTH, 1008, 1056),
    (P.CHOKE, P.BOTH, 656, 272),
    (P.SNIPER, P.BOTH, 1376, 1120), (P.SNIPER, P.BOTH, -1264, 384, CHOIR_Z), (P.SNIPER, P.BOTH, -392, 392),
]


def negative_space() -> NegativeSpace:
    ns = NegativeSpace(ENV_MINS, ENV_MAXS, sky_texture=SKY, filler="mw_stone")
    for name, mins, maxs, (floor, wall, ceil), sky in AIR:
        ns.add(name, mins, maxs, floor=floor, wall=wall, ceil=ceil, sky=sky)
    return ns


def build() -> MapFile:
    """The whole map: solid shell, gameplay entities, cover, architecture, fire and light."""
    m = MapFile(TITLE)
    ns = negative_space()
    m.world(ns.build())
    L.apply(m, MW, (0, 300, 448))
    L.map_params(m, MW, (0, 300, 128), SKY)
    parts = [P.cover(a, b, h, SKIN, z) for a, b, h, z in COVER] + [P.pier(at, size, z0, z1, SKIN)
                                                                  for at, size, z0, z1 in PIERS]
    for area in (_game, _doorways, _rooms, _chapter_house, _nave, _great_window, _cloister, _undercroft, _b_lane,
                 _skyline,
                 _fires):
        parts += area(ns)
    P.merge(parts).place(m)
    _lights(m, ns)
    return m


# ---- Helpers ----


def bar(poly_sz: list, x: float, y: float, z: float, deg: float, half: float, tex):
    """A plank ``2 * half`` thick cut to a convex polygon that stands in the vertical plane through (x, y) along
    ``deg``: ribs, braces, spars at any angle."""
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    sides = [[(x + a * c - t * s, y + a * s + t * c, z + h) for a, h in poly_sz] for t in (-half, half)]
    return P.solid_between(sides[0], sides[1], tex)


def arc(f: P.Frame, t: float, z: float, r0: float, r1: float, a0: float, a1: float, n: int, s0: float, s1: float,
        tex) -> list:
    """A curved stone bar in the wall plane of ``f``: the ring sector between radii r0 and r1 and angles a0..a1."""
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
    """Lay the courses of a roof level: world-aligned axes put them on their side on every slope under 45 degrees
    that faces +x or -x (kit gap)."""
    for b in p.detail:
        for f in b.faces:
            nx, ny, nz = f.normal
            if f.texture == tex and abs(nz) > 0.05 and abs(nx) + abs(ny) > 0.05:
                k = math.hypot(nx, ny)
                f.u_axis = (-ny / k, nx / k, 0)
                f.v_axis = (nx * nz / k, ny * nz / k, -k)
    return p


def lean_roof(a: tuple, b: tuple, facing: str, depth: float, rise: float, z: float = ROOF_Z,
              gable: str = "mw_stone") -> P.Prefab:
    """A slate slope on a wall top: its eave runs from ``a`` to ``b`` along the wall face that looks ``facing``."""
    f0, length = P.segment_frame(a, b)
    f = P.Frame((a[0], a[1], z), facing)
    end = length * (f0.d[0] * f.p[0] + f0.d[1] * f.p[1])
    prof = [(14, -6), (14, 2), (-depth, rise), (-depth, 0)]
    return shingled(P.Prefab(detail=[f.prism_t(prof, min(0, end), max(0, end),
                                               {"slope": "mw_slate", "top": "mw_slate", "all": gable})]))


def vault(x: float, y: float, z0: float, z1: float, reach: list, tex: str = "mw_plaster") -> P.Prefab:
    """The ribs that spring from a pillar at height z0 to a ceiling at z1, one per ``(degrees, length)`` of
    ``reach``: a quarter-ellipse of five straight pieces out of the pillar's core."""
    core, rise = 19, z1 - z0
    ribs = []
    for deg, length in reach:
        turn = [math.radians(18 * i) for i in range(6)]
        pts = [(core + (length - core) * (1 - math.cos(t)), rise * math.sin(t)) for t in turn]
        for (a0, h0), (a1, h1) in zip(pts, pts[1:]):
            poly = [(a0, h0), (a1, h1), (a1, min(rise, h1 + 14)), (a0, min(rise, h0 + 14))]
            ribs.append(bar(poly if h1 < rise else poly[:2] + poly[3:], x, y, z0, deg, 7, tex))
    return P.Prefab(ghost=ribs)


def skill_step(x0: float, y0: float, x1: float, y1: float, top: float, lip: str, z: float = 0) -> P.Prefab:
    """A block of a crouch-jump route: the edge one climbs over wears a strip of the skill trim."""
    edge = (x0, y0 - 2, x1, y0) if lip == "-y" else (x0 - 2, y0, x0, y1)
    return P.slab((x0, y0, z), (x1, y1, z + top), {"top": "mw_flag", "all": "mw_stone"}) + \
        P.block((edge[0], edge[1], z + top - 12), (edge[2], edge[3], z + top), P.SKILL_TRIM)


# ---- Areas ----

# Doorways: air box, the axis one walks along.
ARCHES = [("lych", "y"), ("ch_e", "x"), ("ch_w", "x"), ("ch_n", "y"), ("sac_n", "y"), ("inf_w", "x"), ("inf_n", "y"),
          ("nave_s", "y"), ("gard_n", "y"), ("gard_w", "x"), ("ref_s", "y"), ("ref_e", "x"), ("nave_n", "y"),
          ("vest_e", "x"),
          ("cl_n", "y"), ("par_n", "y"), ("par_w", "x"), ("scr_e", "x"), ("slype_e", "x"), ("slype_w", "x"),
          ("e_pass", "x"),
          ("lard_e", "x"), ("boat_s", "y"), ("boat_n", "y")]

HALL = D.Style("mw_trim", 16, "mw_column", "mw_trim", border="mw_trim")
PLAIN = D.Style("mw_trim", 12, border="mw_trim")
TIMBERED = D.Style("wood_beam1", 12, beams="ak_timber", border="mw_trim")
YARD = D.Style("mw_trim", 16, "mw_column", "mw_trim", 320, border="mw_trim")
STYLES = {
    "graveyard": YARD, "garden": YARD, "nave": D.Style("mw_trim", 16, border="mw_trim"), "marsh_s": YARD,
    "marsh_n": YARD,
    "canal": D.Style("mw_trim", 16), "chapter": HALL, "narthex": HALL, "refectory": HALL, "parlour": HALL,
    "scriptorium": replace(HALL, beams="ak_timber", beam_every=192, beam_size=20), "sacristy": TIMBERED,
    "infirmary": TIMBERED, "vestry": TIMBERED, "warming": TIMBERED, "larder": TIMBERED,
    "boathouse": D.Style(beams="fm_timber", beam_every=112, beam_size=16), "library": PLAIN, "slype_e": PLAIN,
    "slype_m": PLAIN,
}


def _game(ns: NegativeSpace) -> list[P.Prefab]:
    """Spawns, sites, bot hints, and the signs that lead from one to the other."""
    return [
        P.spawns("covenant", COV_SPAWNS, COV_EXITS), P.buy_zone(*COV_ZONE, "covenant"),
        P.spawns("wardens", WAR_SPAWNS, WAR_EXITS), P.buy_zone(*WAR_ZONE, "wardens"),
        P.nexus(*SITE_A, "A"), P.nexus(*SITE_B, "B"), P.sandbox_start((-200, -200, 0), 90), P.hints(HINTS),
        P.floor_inlay((*A_CENTRE, 0), "mw_medal", 320, disc=True),
        P.floor_marker((*A_CENTRE, 1), "A", border="mw_trim"),
        P.floor_inlay((*B_CENTRE, 0), "vt_medal", 320, disc=True),
        P.floor_marker((*B_CENTRE, 1), "B", border="mw_trim"),
        # Breakable: the boarded arch from the physic garden, a second way into the south nave.
        P.barricade((-896, -704, 0), "y", 128, 144, texture="mw_board"),
        *(P.plaque(at, facing, site) for at, facing, site in (
            ((-1100, -1024, 72), "-y", "A"), ((-480, -232, 72), "+x", "A"), ((-832, -808, 72), "+x", "A"),
            ((-1232, 640, 72), "+y", "A"), ((480, 280, 72), "-x", "B"), ((600, 576, 72), "-y", "B"),
            ((1040, 936, 72), "+x", "B"), ((-288, 1060, 72), "-x", "B"))),
        *(P.banner((704, y, 132), "+x", "covenant") for y in (-1256, -1528)),
        *(P.banner((-1376, y, 104), "+x", "wardens") for y in (1200, 1424)),
    ]


def _doorways(ns: NegativeSpace) -> list[P.Prefab]:
    return [D.passage(ns, name, axis, "mw_stone", "mw_trim") for name, axis in ARCHES]


def _rooms(ns: NegativeSpace) -> list[P.Prefab]:
    """Every room's own architecture, and windows where there is a yard or the open marsh outside."""
    out = [D.dress(ns, room, style) for room, style in STYLES.items()]
    out += [P.vault_ribs((-736, -448, 0), (-480, -288, 192), "y", 128, 12, 40, 12, "mw_trim"),
            P.vault_ribs((-864, -448, 0), (-704, 0, 192), "x", 128, 12, 40, 12, "mw_trim"),
            P.vault_ribs((-288, 1088, 0), (192, 1248, 192), "y", 120, 12, 36, 12, "mw_trim"),
            P.vault_ribs((544, 240, 0), (896, 576, 208), "x", 112, 14, 64, 14, "mw_plaster"),
            P.hearth(ns.get("ref_fire"), "-y", 180, "mw_stone", "mw_trim"),
            P.hearth(ns.get("warm_fire"), "+x", 180, "mw_stone", "mw_trim")]
    windows = [((x, 1216, 112), "-y", "mw_glass", 128) for x in (314, 560)]
    windows += [((x, -1504, 134), "+y", "mw_glass", 128) for x in (-102, 144, 390)]
    windows += [((x, 1504, 104), "-y", "mw_candle", 104) for x in (-1256, -856)]
    windows += [((x, -1504, 104), "+y", "mw_candle", 104) for x in (-1296, -1008, -704, -400)]
    windows += [((1040, y, 128), "+x", "mw_glass", 128) for y in (588, 836)]
    return out + [P.hanging(*window[:3], window[3], "mw_trim") for window in windows]


def _chapter_house(ns: NegativeSpace) -> list[P.Prefab]:
    """The vault that springs from the one pillar in the middle (landmark)."""
    reach = [(0, 210), (45, 230), (90, 200), (135, 230), (180, 210), (225, 230), (270, 200), (315, 230)]
    return [vault(144, -1248, 160, 272, reach)]


def _nave(ns: NegativeSpace) -> list[P.Prefab]:
    """Nexus A: the roofless nave. Its two arcades still stand against the sky; the choir is two steps up."""
    out = [
        P.slab((-1536, 352, 0), (-960, 512, CHOIR_Z), {"top": "mw_tile", "all": "mw_trim"}),
        P.slab((-1536, 328, 0), (-960, 352, 16), {"top": "mw_flag", "all": "mw_trim"}),
        P.slab((-1200, 512, 0), (-1040, 560, CHOIR_Z), {"top": "mw_flag", "all": "mw_trim"}),
        P.slab((-1200, 560, 0), (-1040, 584, 16), {"top": "mw_flag", "all": "mw_trim"}),
        # Skill route: three crouch-jumps up to a walk along the west wall that looks down the nave.
        skill_step(-1536, -716, -1460, -656, 56, "-y"), skill_step(-1536, -656, -1460, -596, 112, "-y"),
        skill_step(-1536, -596, -1460, -400, 168, "-y"), P.cover((-1484, -520), (-1460, -400), LOW, SKIN, 168),
    ]
    for x in NAVE_X:
        for a, b in zip(NAVE_Y, NAVE_Y[1:]):
            out.append(P.arch((x, (a + b) / 2, 240), "y", b - a - 64, 2, 176, 36, "pointed", "mw_stone", "mw_trim", 6))
        out += [P.block((x - 18, y - 32, 240), (x + 18, y + 32, 416), "mw_stone") for y in NAVE_Y]
        out.append(P.block((x - 22, NAVE_Y[0] - 32, 416), (x + 22, NAVE_Y[-1] + 32, 426), "mw_trim"))
    out += [P.ivy((x, y, 272), f, w, h, "{mw_vine") for x, y, f, w, h in (
        (-1536, -40, "+x", 256, 144), (-960, -440, "-x", 256, 144), (-960, 200, "-x", 192, 128))]
    return out


def _great_window(ns: NegativeSpace) -> list[P.Prefab]:
    """The nave's great window (landmark): a gable end that stands alone against the sky, four lights under two
    arches and a rose; the glass of two lights is still there."""
    cx, half, z0, spring, top = -1264, 160, SILL_Z, 352, 592
    f = P.Frame((cx, 526, 0), "-y")  # t runs along +x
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
    sill = P.block((cx - half - 12, 506, SILL_Z - 8), (cx + half + 12, 512, SILL_Z), "mw_trim")
    return [out, P.Prefab(detail=det, ghost=glass), sill]


def _cloister(ns: NegativeSpace) -> list[P.Prefab]:
    """Mid: the arcade round the garth, under a slate lean-to. Three bays a side; one passes only through the middle."""
    g, w = GARTH, 480
    out = [P.statue((0, 0, HIGH), "-y", "mage", "mw_column", "mw_trim", scale=1.2)]
    for k in (-g, g):
        for middle, wide in ((-200, 144), (0, 144), (200, 144)):
            out += [P.arch((middle, k, 0), "x", wide, 118, 192, 32, "round", "mw_stone", "mw_trim", 6),
                    P.arch((k, middle, 0), "y", wide, 118, 192, 32, "round", "mw_stone", "mw_trim", 6)]
    # The walks' roofs: a boarded ceiling on beams, slate above, hipped at the corners.
    for x0, y0, x1, y1, across in ((-w, -w, w, -g + 16, "y"), (-w, g - 16, w, w, "y"),
                                   (-w, -g + 16, -g + 16, g - 16, "x"), (g - 16, -g + 16, w, g - 16, "x")):
        out += [P.slab((x0, y0, 192), (x1, y1, 208), {"bottom": "mw_board", "all": "mw_trim"}),
                P.beams((x0, y0, 0), (x1, y1, 192), across, 144, 12, 12, "ak_timber", corbels=False)]
    for a, b, facing in (((-w, 288), (w, 288), "-y"), ((-w, -288), (w, -288), "+y"), ((288, -w), (288, w), "-x"),
                         ((-288, -w), (-288, w), "+x")):
        out.append(lean_roof(a, b, facing, 192, 70, 208))
    # The garth is grass, quartered by two paths.
    lawn = [box((x0, y0, 0), (x1, y1, 0.75), "mw_moss") for x0, x1 in ((-272, -48), (48, 272))
            for y0, y1 in ((48, 272),)]
    lawn += [box((-272, -272, 0), (-48, -48, 0.75), "mw_moss"), box((48, -160, 0), (272, -48, 0.75), "mw_moss"),
             box((48, -272, 0), (160, -160, 0.75), "mw_moss")]
    return out + [P.Prefab(ghost=lawn)]


def _undercroft(ns: NegativeSpace) -> list[P.Prefab]:
    """The flooded undercroft (the low route): two stairs, a hole to drop through, a dry ledge along the wall."""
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
    return out + [vault(*at, UC_CEIL - 76, UC_CEIL, around) for at, _, z0, _ in PIERS if z0 == UC_Z]


def _b_lane(ns: NegativeSpace) -> list[P.Prefab]:
    """The canal with the map's strafe jump round the boathouse, and the parlour's window on the marsh."""
    lip, far = 2, 222
    sill = {"top": "mw_trim", "all": P.SKILL_TRIM}
    return [
        P.slab((1576, -70, CANAL_Z), (1632, -46, -14), "mw_trim"),
        P.slab((1576, -46, CANAL_Z), (1632, -22, -28), "mw_trim"),
        P.water_pool((1456, lip, CANAL_Z), (1632, far, -16), "*mw_water"),
        P.skill_gap((1516, lip, 0), "+y", far - lip, 112, body="mw_flag"),
        P.Prefab(ghost=[box((890, 300, 46), (896, 468, 56), sill), box((1040, 300, 46), (1046, 468, 56), sill)]),
    ]


def bell_tower(x: float, y: float, half: float = 84) -> P.Prefab:
    """The bell tower over the cloister's corner (landmark of the skyline)."""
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
                           P.frustum(cx, cy, z2 + 10, z2 + 60, 12, 1, "mw_trim", 4)]
    for facing in P.FACINGS:
        dx, dy = P.FACINGS[facing]
        at = (x + dx * (h - 10), y + dy * (h - 10), z1 + 10)
        out += P.arch(at, "y" if dx else "x", 2 * h - 40, 18, z2 - z1 - 10, 20, "pointed", "mw_stone", "mw_trim", 5)
        out += P.hanging((x + dx * h, y + dy * h, z0 + 64), facing, "mw_candle", 96)
    out.detail += [P.frustum(x, y, z1 + 34, z1 + 80, 32, 14, "vt_brass", 10, 22.5),
                   P.frustum(x, y, z1 + 80, z2, 5, 5, "wood_beam1", 6, 22.5),
                   P.frustum(x, y, z2 + 10, z3, (h - 8) * 1.414, 2, "mw_slate", 4)]
    return out


def _skyline(ns: NegativeSpace) -> list[P.Prefab]:
    """What rises over the yards' walls: the bell tower over mid, by which one finds one's way, and slate roofs."""
    out = [bell_tower(-570, 556),
           shingled(P.gable_roof((-460, 500, ROOF_Z), (540, 668, ROOF_Z + 130), "x", "mw_slate", "mw_bigstone", 20))]
    return out + [lean_roof(a, b, facing, depth, rise) for a, b, facing, depth, rise in (
        ((704, -1728), (704, -1184), "+x", 96, 150), ((1040, -1120), (1040, -32), "+x", 80, 96),
        ((1040, 256), (1040, 1184), "+x", 80, 110), ((1040, 1184), (1456, 1184), "-y", 80, 60),
        ((1040, -32), (1472, -32), "-y", 96, 110), ((1040, 256), (1472, 256), "+y", 60, 70),
        ((-480, -480), (-480, 470), "+x", 128, 130), ((480, -480), (480, 480), "-x", 80, 90),
        ((-480, -480), (480, -480), "+y", 60, 70), ((-832, -1056), (-544, -1056), "+y", 60, 70),
        ((-544, -1056), (-544, -576), "-x", 30, 40), ((-960, -520), (-960, 80), "-x", 96, 120),
        ((-1536, -800), (-960, -800), "+y", 32, 30))]


# The fires on the walls: point on the wall, direction it faces, a great one or not.
AMBER_FIRES = [
    ((892, -1728, 144), "+y", True), ((1268, -1728, 144), "+y", True), ((1456, -1592, 144), "-x", True),
    ((1456, -1320, 144), "-x", True), ((1100, -1184, 144), "-y", True), ((836, -1184, 144), "-y", True),
    ((-224, -1408, 128), "+x", False), ((-224, -1072, 128), "+x", False), ((512, -1232, 128), "-x", False),
    ((248, -992, 128), "-y", False), ((424, -992, 128), "-y", False), ((330, -864, 128), "+y", False),
    ((0, -752, 128), "+x", False), ((-800, -1216, 128), "+x", False), ((-288, -1408, 128), "-x", False),
    ((-456, -1120, 128), "-y", False), ((-552, -1504, 128), "+y", False), ((-1440, -1384, 144), "+x", True),
    ((-1440, -1144, 144), "+x", True), ((-864, -1168, 144), "-x", True), ((-970, -1024, 128), "-y", False),
    ((-832, -930, 144), "+x", True), ((-544, -920, 144), "-x", True), ((-544, -648, 144), "-x", True),
    ((-832, -576, 128), "+x", False), ((-1536, -240, 144), "+x", True), ((-1536, 144, 144), "+x", True),
    ((-960, -400, 144), "-x", True), ((-960, 144, 144), "-x", True), ((-1480, -800, 128), "+y", False),
    ((-1048, -800, 128), "+y", False), ((-1536, 440, 160), "+x", False), ((-1000, 512, 160), "-y", False),
    ((-592, -288, 128), "-y", False), ((-864, -304, 128), "+x", False), ((-704, -144, 128), "-x", False),
    ((-1084, 1120, 128), "+y", False), ((-852, 1120, 128), "+y", False), ((-736, 1424, 128), "-x", False),
    ((-1376, 800, 128), "+x", False), ((-1120, 960, 128), "-y", False), ((-1040, 896, 128), "-x", False),
    ((-288, 864, 128), "-x", False), ((-288, 1312, 128), "-x", False), ((-560, 640, 128), "+y", False),
    ((-480, 1376, 128), "-y", False), ((-480, 96, 128), "+x", False), ((-80, -480, 128), "+y", False),
]
BLUE_FIRES = [
    ((480, -80, 128), "-x", False), ((96, 480, 128), "-y", False), ((-48, 1088, 128), "+y", False),
    ((-200, 1248, 128), "-y", False), ((100, 1248, 128), "-y", False), ((192, 752, 144), "+x", True),
    ((192, 976, 144), "+x", True), ((928, 720, 144), "-x", True), ((528, 640, 144), "+y", True),
    ((864, 1216, 144), "-y", True), ((816, 240, 128), "+y", False), ((896, 520, 128), "-x", False),
    ((544, 528, 128), "+x", False), ((608, -832, 128), "+y", False), ((736, -496, 128), "+x", False),
    ((976, -656, 128), "-x", False), ((856, -832, 128), "+y", False), ((1040, -960, 144), "+x", True),
    ((1040, -640, 144), "+x", True), ((1040, -176, 144), "+x", True), ((1456, -640, 144), "-x", True),
    ((1456, -320, 144), "-x", True), ((1352, -32, 144), "-y", True), ((1072, 112, 128), "+x", False),
    ((1440, 112, 128), "-x", False), ((1456, 490, 144), "-x", True), ((1456, 1046, 144), "-x", True),
    ((1152, 256, 144), "+y", True), ((1144, 1184, 144), "-y", True), ((1632, -60, 128), "-x", False),
    ((1632, 290, 128), "-x", False), ((1456, 112, 128), "+x", False), ((432, -440, -76), "-x", False),
    ((192, -672, -76), "+y", False), ((736, -128, -76), "-x", False), ((-208, -344, -64), "+x", False),
    ((112, -16, -64), "-y", False), ((-208, -832, -20), "+x", False), ((576, 96, -20), "+x", False),
]


def _fires(ns: NegativeSpace) -> list[P.Prefab]:
    return [D.fires(AMBER_FIRES, MW, L.TORCH), D.fires(BLUE_FIRES, MW, L.WITCH_FIRE)]


def _lights(m: MapFile, ns: NegativeSpace) -> None:
    """An even fill in every roofed room (the fires only colour it), the site lights, the sounds."""
    cool, warm, green, grey = (190, 214, 218), (255, 238, 214), (186, 218, 208), (232, 236, 226)
    tones = {"scriptorium": (cool, 0.8), "parlour": (cool, 0.9), "uc_hall": (green, 0.8), "uc_e": (green, 0.9),
             "uc_s": (green, 1.3), "uc_n": (cool, 1), "refectory": (warm, 0.92), "warming": (warm, 1),
             "vestry": (warm, 1.1), "infirmary": (warm, 0.9), "sacristy": (warm, 1), "larder": (warm, 1.5),
             "chapter": ((255, 246, 228), 1.0), "sac_n": (grey, 1.1), "vest_e": (warm, 1.4), "lych": (grey, 0.4),
             "boathouse": (warm, 0.8), "boat_s": (warm, 0.4), "lard_e": (warm, 0.6),
             "ch_n": (grey, 0.9), "slype_m": (grey, 1.15)}
    for a in ns.air:
        if not a.sky and not a.name.startswith(("canal", "uc_hole")) and not a.name.endswith("_fire"):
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
            (1250, -640, 40, "world/marsh_loop", 0.5, 900), (1250, 700, 40, "world/marsh_loop", 0.5, 900),
            (120, -340, -140, "world/water_loop", 0.5, 640), (1540, 110, 0, "world/water_loop", 0.5, 480),
            (-1264, 480, 300, "world/wind_loop", 0.45, 900)):
        m.add(point_entity("ambient_sound", (x, y, z), noise=noise, volume=volume, radius=radius))
