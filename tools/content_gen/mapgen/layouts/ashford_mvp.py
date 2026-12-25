"""The test keep in Ashford's art: the plan of ashford_gb.py, unchanged, with the shipped maps' textures, dressing and
golden light. The render references, the bot tests and the bunny-hop demo need a finished map that does not move
whenever a shipped one is improved."""

import dataclasses

from .. import dressing as D, lighting as L, prefabs as P
from ..mapfile import MapFile
from ..negspace import NegativeSpace, Walls
from . import ashford_gb as gb

NAME = "ashford_mvp"
TITLE = "Ashford Keep (test keep)"

SUN = {**L.GOLDEN_HOUR.sun, "angle": 320, "pitch": -44, "_light": 190, "_ambient": 540, "_color": (255, 208, 148)}
LOOK = gb.Look(
    themes={
        "yard": ("ak_yard", Walls("ak_bigstone", ("ak_base", 64)), "ak_timber"),
        "room": ("ak_planks", Walls("ak_plaster", ("ak_base", 64)), "ak_timber"),
        "door": ("ak_flagstone", "ak_sandstone", "ak_sandstone"),
        "hall": ("ak_herring", Walls("ak_panel", ("ak_base", 64), ("ak_frieze", 64)), "ak_coffer"),
        "chapel": ("ak_flagstone", Walls("ak_oldwall", ("ak_base", 64), ("ak_frieze", 64)), "vt_stars"),
        "crypt": ("fm_slate", Walls("fm_bigstone", ("fm_base", 64)), "fm_stone"),
        "stair": ("ak_flagstone", "ak_sandstone", "ak_timber"),
        "hearth": ("ef_ember", "ef_brick", "ef_brick")},
    skin=P.Skin("ak_cover_hi", "ak_cover_lo", "ak_sandstone", "ak_column"),
    crypt_skin=P.Skin("fm_cover_hi", "fm_cover_lo", "fm_trim", "fm_stone"),
    frame=("ak_sandstone", "ak_sandstone"), steps="ak_flagstone", sky="sky_gold",
    outdoors=dataclasses.replace(L.GOLDEN_HOUR, minlight=96, sun=SUN, fixtures={
        "torch": L.Fixture(150, 0.8), "great_torch": L.Fixture(130, 0.8), "site": L.Fixture(130, 0.7)}))

HALL = D.Style("ak_sandstone", 16, "ak_column", "ak_sandstone", border="ak_sandstone")
BEAMED = D.Style("ak_timber", 12, beams="ak_timber", beam_every=144, border="ak_sandstone")
YARD = D.Style(pilaster="ak_column", ends="ak_sandstone", border="ak_sandstone", bay=320)
STYLES = {
    "a_hall": HALL, "war_hall": HALL, "chapel": D.Style("ak_sandstone", 16, border="ak_sandstone"),
    **{room: BEAMED for room in ("gatehouse", "postern", "stores", "armoury", "a_rear", "b_rear")},
    **{yard: YARD for yard in ("cov_yard", "bailey", "b_court")},
    "cata_crypt": D.Style("fm_trim", 12, border="fm_stone"),
}

# What hangs on the walls says where one is: the teams' colours at their spawns, a plaque at every fork, the stained
# glass of the chapel. The point under its bottom middle, and the way it faces.
BANNERS = [("covenant", (-160, -1312, 128), "-y"), ("covenant", (160, -1312, 128), "-y"),
           ("wardens", (-160, 1760, 96), "-y"), ("wardens", (160, 1760, 96), "-y")]
PLAQUES = [("A", (-1160, -1152, 64), "-y"), ("A", (-640, 424, 64), "+x"), ("A", (-1144, 1216, 64), "+y"),
           ("B", (1160, -1152, 64), "-y"), ("B", (640, 300, 64), "-x"), ("B", (1056, 1440, 64), "-x")]
GLASS = [((1664, y, 112), "-x") for y in (1024, 1152, 1280)]


def negative_space() -> NegativeSpace:
    return gb.negative_space(LOOK)


def build() -> MapFile:
    m = gb.build(TITLE, LOOK)
    ns = negative_space()
    P.merge([
        *(D.dress(ns, room, style) for room, style in STYLES.items()),
        *(P.banner(at, facing, team) for team, at, facing in BANNERS),
        *(P.plaque(at, facing, site) for site, at, facing in PLAQUES),
        *(P.hanging(at, facing, "mw_glass", 128) for at, facing in GLASS),
        *(P.floor_inlay((x, y, 0), medal, 320, disc=True)
          for (x, y), medal in ((gb.CENTRES["A"], "ak_medal"), (gb.CENTRES["B"], "vt_medal"))),
    ]).place(m)
    return m
