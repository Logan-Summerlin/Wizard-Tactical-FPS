"""ashford_mvp: Ashford Keep, the MVP's shipped map (final layout, temporary art).

MVP_PLAN §4.4 and §4.6, PROJECT_PLAN §14.1-14.4. The layout is the frozen
gray box :mod:`ashford_gb` (same air boxes, openings, spawns, buy zones,
sites, cover and ledge heights, lights); this module builds that map and
finishes it for play:

* **Timed portcullis.** The gatehouse gate is a ``func_portcullis`` that the
  Sunder rules close at every round start and open ``GATE_OPEN_DELAY``
  seconds after the freeze time ends (sandbox: after map start), so the
  Covenant's routes through mid meet the 18-24 s spawn-to-site band and the
  Wardens reach the contested bailey first (§14.1). The gray box's
  touch-opened ``func_door`` is replaced.
* **Bot hints.** ``info_nav_hint`` points for both sites: plant spots,
  Warden holds, Covenant post-plant positions and retake paths, plus the
  map's choke points and sniper spots (game/server/bot_annotations.cpp).
* **Temporary art (§4.6).** The gray-box textures become the Ashford Keep
  set (cobbles, keep walls, trim, the carved A / B site markers); team
  banners hang in the spawns (ember Covenant, azure Wardens); A / B plaques
  mark every site entrance; braziers flank the throne (Nexus A stays warm,
  Nexus B cool).

Three layout decisions of M7 meet the §14.1 timings (docs/design/map-rules.md
2): the timed gate, the spawns (``COVENANT_SPAWNS``, ``WARDEN_SPAWNS``) and a
barricade in the Wardens' corridor to A. Nothing else moves a wall, an
opening or a light of the gray box. The game's map rule checks
(tests/unit/bots/map_rules_test.cpp) measure the compiled map.
"""

from __future__ import annotations

from ..brushes import box, prism
from ..geometry import Face
from ..mapfile import MapFile, brush_entity, point_entity
from . import ashford_gb as gb

NAME = "ashford_mvp"
TITLE = "Ashford Keep (MVP layout)"

#: Seconds after the freeze time ends before the portcullis rises (§14.1:
#: the Covenant's mid routes take 18-24 s and the Wardens reach the bailey
#: 2-4 s earlier; measured by the map rule checks).
GATE_OPEN_DELAY = 8
GATE_SPEED = 96          # units/s: fully open (152 units) 1.6 s after it starts
GATE_LIP = 8

#: Final spawn points (x, y). The gray box spawned both sides in the middle
#: of their rooms; the Covenant now stands in the west half of its yard (the
#: catacomb route to B takes 18 s, not 17.6) and the Wardens in the north-east
#: corner of their hall (7 s to A, not 6.1, and still 7-12 s to B).
COVENANT_SPAWNS = [(-416, -1600), (-352, -1600), (-288, -1600), (-224, -1600), (-160, -1600)]
WARDEN_SPAWNS = [(128, 1680), (208, 1680), (288, 1680), (168, 1600), (248, 1600)]

#: The Warden barricade in ws_south (standing cover: 96 tall).
BARRICADE_MINS = (-192, 1168, 0)
BARRICADE_MAXS = (64, 1200, 96)

#: Gray-box texture -> Ashford Keep texture (temporary art, MVP_PLAN 4.6).
RETEXTURE = {
    "gb_floor": "ak_cobble",
    "gb_wall": "ak_wall",
    "gb_ceil": "wood_plank1",
    "gb_trim": "ak_trim",
    "gb_nexus_a": "ak_nexus_a",
    "gb_nexus_b": "ak_nexus_b",
}

# info_nav_hint kinds and teams (content/defs/entities.gdf).
COVER, SNIPER, CHOKE, PLANT, RETAKE = 0, 1, 2, 3, 4
BOTH, COVENANT, WARDENS = 0, 1, 2

# (hint, team, x, y, floor z). Points stand on the floor; the annotation
# step snaps them onto the navmesh, and the map rule checks require every
# one of them to be reachable from both spawns.
HINTS = [
    # Nexus A: the throne room.
    (PLANT, BOTH, -1136, 1480, 0), (PLANT, BOTH, -960, 1272, 0), (PLANT, BOTH, -1000, 1424, 0),
    (COVER, WARDENS, -1300, 1660, 0), (COVER, WARDENS, -660, 1660, 0),
    (COVER, WARDENS, -1250, 960, 0), (COVER, WARDENS, -680, 1200, 0),
    (COVER, COVENANT, -1560, 1250, 0), (COVER, COVENANT, -1072, 820, 0),
    (RETAKE, WARDENS, -400, 1040, 0), (RETAKE, WARDENS, -1072, 640, 0),
    # Nexus B: the courtyard chapel.
    (PLANT, BOTH, 1300, 780, 0), (PLANT, BOTH, 1530, 1010, 0), (PLANT, BOTH, 1420, 900, 0),
    (COVER, WARDENS, 1350, 1250, 0), (COVER, WARDENS, 1080, 1140, 0),
    (COVER, WARDENS, 1780, 1160, 0), (COVER, WARDENS, 1150, 640, 0),
    (COVER, COVENANT, 1500, 440, 0), (COVER, COVENANT, 1000, 470, 0),
    (RETAKE, WARDENS, 1400, 1450, 0), (RETAKE, WARDENS, 800, 480, 0),
    # Chokes: the gate, its north arch, mid to the Warden side, the A door,
    # the A and B links from mid, the catacomb door and the Warden rotation.
    (CHOKE, BOTH, 0, -1320, 0), (CHOKE, BOTH, 0, -576, 0), (CHOKE, BOTH, 0, 736, 0),
    (CHOKE, BOTH, -1408, 1152, 0), (CHOKE, BOTH, -900, 336, 0), (CHOKE, BOTH, 800, 480, 0),
    (CHOKE, BOTH, 1632, -1520, 0), (CHOKE, BOTH, -384, 1040, 0),
    # Sniper spots: both ends of the rampart (long A), the Warden spawn's view
    # down mid, the east side of the courtyard.
    (SNIPER, BOTH, -1888, -1100, 128), (SNIPER, BOTH, -1888, 1152, 128),
    (SNIPER, BOTH, 0, 1300, 0), (SNIPER, BOTH, 1780, 450, 0),
]

# Banners (texture, x0, y0, facing): 64 wide, 128 tall (z 128..256),
# hanging on a wall; ``facing`` is the direction the cloth faces.
BANNERS = [
    ("ak_banner_cov", -224, -1728, "+y"), ("ak_banner_cov", 160, -1728, "+y"),
    ("ak_banner_war", -224, 1728, "-y"), ("ak_banner_war", 160, 1728, "-y"),
]

# Site plaques (texture, x0, y0, z0, facing): 64 x 64 on a wall next to each
# entrance, readable from the side the attackers or rotating Wardens come from.
PLAQUES = [
    ("ak_sign_a", -1440, 1240, 96, "-x"),     # A main: stair tower, beside the hall door
    ("ak_sign_a", -1152, 700, 64, "+x"),      # A from mid: a_link_n
    ("ak_sign_a", -500, 960, 64, "+y"),       # A from the Warden side: ws_a
    ("ak_sign_b", 800, 560, 64, "-y"),        # B from mid: b_link
    ("ak_sign_b", 1000, 1408, 64, "+y"),      # B from the Warden side: ws_b
    ("ak_sign_b", 1600, -1420, 64, "-x"),     # B main: the catacomb door in the B yard
]

PLAQUE_DEPTH = 4
BANNER_DEPTH = 8


def negative_space():
    """The frozen gray-box air (build_maps.py --preview draws it)."""
    return gb.negative_space()


def build() -> MapFile:
    m = gb.build()
    m.worldspawn.set("message", TITLE)
    _retexture(m)
    _spawns(m)
    _spawn_barricade(m)
    _portcullis(m)
    _hints(m)
    _banners(m)
    _plaques(m)
    _braziers(m)
    return m


# ---------------------------------------------------------------------------
# Finishing steps
# ---------------------------------------------------------------------------

def _retexture(m: MapFile) -> None:
    for e in m.all_entities():
        for b in e.brushes:
            for f in b.faces:
                f.texture = RETEXTURE.get(f.texture, f.texture)


def _spawns(m: MapFile) -> None:
    """The final spawn points: the gray box's rows, moved so both sides meet the §14.1 timings."""
    for cls, points in (("info_player_covenant", COVENANT_SPAWNS), ("info_player_warden", WARDEN_SPAWNS)):
        ents = [e for e in m.entities if e.classname == cls]
        if len(ents) != len(points):
            raise ValueError(f"ashford_mvp: {len(ents)} {cls}, expected {len(points)}")
        for e, (x, y) in zip(ents, points):
            e.set("origin", (x, y, gb.SPAWN_Z))


def _spawn_barricade(m: MapFile) -> None:
    """A standing stone barricade across the west half of ws_south: the Wardens' way to A
    (through ws_a) goes round its east end, which puts Nexus A 7 s from their spawn (§14.1);
    the way to mid and the rotation to B pass east of it."""
    m.world(box(BARRICADE_MINS, BARRICADE_MAXS, gb.DETAIL_STONE))


def _portcullis(m: MapFile) -> None:
    """The gray box's gate func_door becomes the round-timed func_portcullis."""
    doors = [e for e in m.entities if e.classname == "func_door"]
    if len(doors) != 1:
        raise ValueError(f"ashford_mvp: expected the gray box's one gate func_door, found {len(doors)}")
    door = doors[0]
    gate = brush_entity("func_portcullis", door.brushes, open_delay=GATE_OPEN_DELAY, speed=GATE_SPEED,
                        lip=GATE_LIP, sounds=2)
    m.entities[m.entities.index(door)] = gate


def _hints(m: MapFile) -> None:
    for kind, team, x, y, z in HINTS:
        m.add(point_entity("info_nav_hint", (x, y, z + 8), hint=kind, team=team, radius=64))


def _front_face(brush, normal: str):
    want = {"+x": (1, 0, 0), "-x": (-1, 0, 0), "+y": (0, 1, 0), "-y": (0, -1, 0)}[normal]
    for f in brush.faces:
        if tuple(round(c) for c in f.normal) == want:
            return f
    raise ValueError(f"no {normal} face")


def _decal_box(texture: str, x0: float, y0: float, z0: float, w: float, h: float, depth: float,
               facing: str, back: str):
    """A thin box on a wall whose front face shows `texture` exactly once,
    unmirrored for a viewer in front of it (Valve 220: u = p . U + offset)."""
    if facing in ("+y", "-y"):
        y1 = y0 + depth if facing == "+y" else y0 - depth
        mins, maxs = (x0, min(y0, y1), z0), (x0 + w, max(y0, y1), z0 + h)
    else:
        x1 = x0 + depth if facing == "+x" else x0 - depth
        mins, maxs = (min(x0, x1), y0, z0), (max(x0, x1), y0 + w, z0 + h)
    brush = box(mins, maxs, {facing: texture, "all": back})
    f: Face = _front_face(brush, facing)
    # The viewer looks against the normal; their right is look x up.
    right = {"+y": (-1, 0, 0), "-y": (1, 0, 0), "+x": (0, 1, 0), "-x": (0, -1, 0)}[facing]
    left_edge = {"+y": x0 + w, "-y": x0, "+x": y0, "-x": y0 + w}[facing]
    f.u_axis = right
    f.u_offset = -left_edge * (right[0] + right[1])
    f.v_axis = (0, 0, -1)
    f.v_offset = z0 + h
    return brush


def _banners(m: MapFile) -> None:
    brushes = [_decal_box(tex, x0, y0, 128, 64, 128, BANNER_DEPTH, facing, gb.BEAM)
               for tex, x0, y0, facing in BANNERS]
    m.add(brush_entity("func_detail", brushes))


def _plaques(m: MapFile) -> None:
    brushes = [_decal_box(tex, x0, y0, z0, 64, 64, PLAQUE_DEPTH, facing, gb.BEAM)
               for tex, x0, y0, z0, facing in PLAQUES]
    m.add(brush_entity("func_detail", brushes))


def _braziers(m: MapFile) -> None:
    """Two iron braziers flanking the throne dais: Nexus A's warm identity."""
    for x in (-1168, -880):
        m.add(brush_entity("func_detail", [prism((x, 1680), 10, 8, 0, 36, "metal_plate1"),
                                            prism((x, 1680), 20, 8, 36, 48, "metal_plate1")]))
        gb.light(m, (x, 1680, 88), 240, gb.TORCH, gb.STYLE_TORCH, wait=0.5)
        m.add(point_entity("env_glow", (x, 1680, 64), model="sprites/glow_soft", rendercolor=gb.TORCH,
                           scale=0.6, renderamt=200))

