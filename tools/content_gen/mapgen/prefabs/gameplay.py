"""Gameplay prefabs: team spawns, buy zones and sites, bot hints, liquid
pools, jump pads, teleporters, the timed gate and the breakable barricade,
and the skill-route pieces with their one shared trim (P22/P23).

Only entity classes and keys of content/defs/entities.gdf are used.
"""

from __future__ import annotations

import math
from typing import Sequence

from ..brushes import box
from ..mapfile import Entity, brush_entity, point_entity
from .. import lighting as L
from .base import Frame, Prefab
from .metrics import GAP_SKILL, LEDGE_CROUCH_JUMP, LEDGE_FIREBALL, SPAWN_Z
from .signs import floor_inlay

#: The one trim of every skill route: 56 crouch-jump ledges, skill-gap lips
#: and fireball steps all wear it, so players learn to read it (P23).
SKILL_TRIM = "kit_skill"

# info_nav_hint kinds and teams (content/defs/entities.gdf).
COVER, SNIPER, CHOKE, PLANT, RETAKE, JUMP_LINK, CROUCH_JUMP_LINK, AVOID = range(8)
BOTH, COVENANT, WARDENS = 0, 1, 2
TEAMS = {"covenant": COVENANT, "wardens": WARDENS}

#: The shipped maps' round time (one definition, mapgen.lighting).
ROUND_TIME = L.ROUND_TIME


# ---------------------------------------------------------------------------
# Spawns, buy zones, sites, hints
# ---------------------------------------------------------------------------

def spawns(team: str, points: Sequence[Sequence[float]], exits: Sequence[Sequence[float]],
           floor_z: float = 0) -> Prefab:
    """``info_player_covenant`` / ``info_player_warden`` at ``points`` (x, y), ``SPAWN_Z`` above
    ``floor_z``. Each looks at the nearest of ``exits``, the doorways (x, y) out of the spawn room:
    the first thing a player sees is the way to go, not a wall."""
    cls = {"covenant": "info_player_covenant", "wardens": "info_player_warden"}[team]
    out = []
    for x, y in points:
        ex, ey = min(exits, key=lambda e: math.dist(e[:2], (x, y)))
        yaw = round(math.degrees(math.atan2(ey - y, ex - x))) % 360
        out.append(point_entity(cls, (x, y, floor_z + SPAWN_Z), angle=yaw))
    return Prefab(entities=out)


def sandbox_start(floor: Sequence[float], yaw: float) -> Prefab:
    """The ``info_player_start`` every map needs (sandbox and practice
    start; qbsp warns without one, and the bridge fails on that warning)."""
    return Prefab(entities=[point_entity("info_player_start", (floor[0], floor[1], floor[2] + SPAWN_Z),
                                         angle=int(yaw))])


def buy_zone(mins: Sequence[float], maxs: Sequence[float], team: str) -> Prefab:
    """The team's buy zone (every spawn point must be inside it)."""
    return Prefab(entities=[brush_entity("func_buyzone", box(mins, maxs, "trigger"), team=TEAMS[team])])


def nexus(mins: Sequence[float], maxs: Sequence[float], site: str) -> Prefab:
    """The plant volume of site A or B (384-640 across, P13)."""
    return Prefab(entities=[brush_entity("func_nexus", box(mins, maxs, "trigger"), site=site.upper())])


def nav_hint(kind: int, x: float, y: float, z: float = 0, team: int = BOTH, radius: int = 64) -> Entity:
    """One ``info_nav_hint`` standing on the floor at height ``z``."""
    return point_entity("info_nav_hint", (x, y, z + 8), hint=kind, team=team, radius=radius)


def hints(rows: Sequence[tuple]) -> Prefab:
    """Hints from rows ``(kind, team, x, y[, z])`` (the shipped maps' table form)."""
    return Prefab(entities=[nav_hint(r[0], r[2], r[3], r[4] if len(r) > 4 else 0, r[1]) for r in rows])


# ---------------------------------------------------------------------------
# Liquids
# ---------------------------------------------------------------------------

def water_pool(mins: Sequence[float], surface: Sequence[float], texture: str = "*water1",
               light_colour: Sequence[int] | None = None, recipe: L.Recipe = L.INDOOR) -> Prefab:
    """A liquid volume from ``mins`` (the pool's bottom corner) to
    ``surface`` (the opposite corner at the water line). The layout digs the
    pool (an air box below the floor); the liquid is a world brush so Storm
    spells electrify it. Optional light over it (``light_colour``)."""
    out = Prefab(world=[box(mins, surface, texture)])
    if light_colour:
        cx, cy = (mins[0] + surface[0]) / 2, (mins[1] + surface[1]) / 2
        out.entities.append(point_entity("light", (cx, cy, surface[2] + 96), light=recipe.fixture("pad").value,
                                         _color=tuple(light_colour), wait=recipe.fixture("pad").wait))
    return out


def lava_pool(mins: Sequence[float], surface: Sequence[float], texture: str = "*ef_lava", dmg: int = 40,
              recipe: L.Recipe = L.INDOOR) -> Prefab:
    """A lava volume, a fire ``trigger_hurt`` filling it (``dmg`` per second,
    burning) and an orange light above it (the lava itself is fullbright)."""
    x0, y0, z0 = mins
    x1, y1, z1 = surface
    hurt = brush_entity("trigger_hurt", box((x0, y0, z0), (x1, y1, z1 + 8), "trigger"), dmg=dmg, damagetype=1)
    lit = point_entity("light", ((x0 + x1) / 2, (y0 + y1) / 2, z1 + 64), light=recipe.fixture("lava").value,
                       _color=L.EMBER, wait=recipe.fixture("lava").wait, style=L.STYLE_PULSE)
    return Prefab(world=[box(mins, surface, texture)], entities=[hurt, lit])


# ---------------------------------------------------------------------------
# Jump pads and teleporters
# ---------------------------------------------------------------------------

def push_speed(height: float, gravity: float = 800.0) -> int:
    """Upward speed that lifts a player ``height`` units (sv_gravity 800)."""
    return int(math.ceil(math.sqrt(2.0 * gravity * height)))


def jump_pad(floor: Sequence[float], height: float = 256, size: float = 96, recipe: L.Recipe = L.INDOOR,
             colour: Sequence[int] = (80, 230, 180)) -> Prefab:
    """A pad that throws a player straight up by ``height`` units
    (``trigger_push`` angle -1: the game's pushes are vertical or
    horizontal, not both): a marked 2-unit floor plate, the trigger 64 tall
    over it, a glow and a light. Put the ledge it reaches beside it."""
    x, y, z = floor
    h = size / 2
    plate = floor_inlay(floor, "kit_jumppad", size, border="metal_plate1", thickness=2)
    trig = brush_entity("trigger_push", box((x - h + 8, y - h + 8, z + 2), (x + h - 8, y + h - 8, z + 66), "trigger"),
                        angle=-1, speed=push_speed(height))
    ents = [trig,
            point_entity("env_glow", (x, y, z + 24), model="sprites/glow_soft", rendercolor=tuple(colour), scale=0.8,
                         renderamt=160),
            point_entity("light", (x, y, z + 72), light=recipe.fixture("pad").value, _color=tuple(colour),
                         wait=recipe.fixture("pad").wait, style=L.STYLE_PULSE)]
    return plate + Prefab(entities=ents)


def teleporter(source: Sequence[float], facing: str, dest: Sequence[float], dest_yaw: float, name: str,
               width: float = 96, height: float = 128, frame: str = "stone_block1", rune: str = "kit_tele",
               recipe: L.Recipe = L.INDOOR, colour: Sequence[int] = (170, 90, 255)) -> Prefab:
    """A one-way teleporter: a framed doorway at ``source`` (floor, middle, on
    the wall; ``facing`` points out of the wall, at the player who walks in) whose ``trigger_teleport`` sends
    players to the ``info_teleport_destination`` ``name`` at ``dest``
    (floor point), facing ``dest_yaw``. Both ends get a rune pad and a
    violet light; the frame's inner faces glow."""
    f = Frame(source, facing)
    hw = width / 2
    inner = {f.left: rune, f.right: rune, "bottom": rune, "all": frame}
    det = [f.box(-8, 24, -hw - 16, -hw, 0, height + 16, inner), f.box(-8, 24, hw, hw + 16, 0, height + 16, inner),
           f.box(-8, 24, -hw - 16, hw + 16, height, height + 16, inner),
           f.box(-8, 24, -hw, hw, 0, 2, {"top": rune, "all": frame})]
    trig = brush_entity("trigger_teleport", f.box(0, 16, -hw, hw, 2, height, "trigger"), target=name)
    dx, dy, dz = dest
    ents = [trig,
            point_entity("info_teleport_destination", (dx, dy, dz + SPAWN_Z), targetname=name, angle=int(dest_yaw)),
            point_entity("light", f.pt(48, 0, height - 16), light=recipe.fixture("pad").value, _color=tuple(colour),
                         wait=recipe.fixture("pad").wait, style=L.STYLE_PULSE),
            point_entity("env_glow", f.pt(8, 0, height / 2), model="sprites/glow_soft", rendercolor=tuple(colour),
                         scale=1.0, renderamt=140),
            point_entity("light", (dx, dy, dz + 96), light=recipe.fixture("pad").value, _color=tuple(colour),
                         wait=recipe.fixture("pad").wait)]
    det.append(box((dx - 32, dy - 32, dz), (dx + 32, dy + 32, dz + 2), {"top": rune, "all": frame}))
    return Prefab(detail=det, entities=ents)


# ---------------------------------------------------------------------------
# Movers
# ---------------------------------------------------------------------------

def portcullis(center: Sequence[float], across: str, width: float, height: float, open_delay: float = 8,
               speed: int = 96, texture: str = "{grate1", thickness: float = 16) -> Prefab:
    """The map's one timed gate (P19): a ``func_portcullis`` filling a
    doorway (``center`` its floor middle, spanning ``width`` along
    ``across``) that rises ``open_delay`` s after the freeze time. A grate
    texture keeps it see-through (it counts as open for spawn sight)."""
    x, y, z = center
    hw, ht = width / 2, thickness / 2
    mins, maxs = ((x - hw, y - ht, z), (x + hw, y + ht, z + height)) if across == "x" else \
        ((x - ht, y - hw, z), (x + ht, y + hw, z + height))
    gate = brush_entity("func_portcullis", box(mins, maxs, texture), open_delay=open_delay, speed=speed, lip=8,
                        sounds=2)
    return Prefab(entities=[gate])


def barricade(center: Sequence[float], across: str, width: float, height: float = 96, health: int = 150,
              texture: str = "wood_plank1", thickness: float = 16) -> Prefab:
    """A wooden barricade (``func_breakable``, material wood) closing a
    second entrance until spells break it (P29: never the only way in)."""
    x, y, z = center
    hw, ht = width / 2, thickness / 2
    mins, maxs = ((x - hw, y - ht, z), (x + hw, y + ht, z + height)) if across == "x" else \
        ((x - ht, y - hw, z), (x + ht, y + hw, z + height))
    return Prefab(entities=[brush_entity("func_breakable", box(mins, maxs, texture), health=health, material=0)])


# ---------------------------------------------------------------------------
# Skill-route pieces (P21-P23): one trim, fixed heights and gaps
# ---------------------------------------------------------------------------

def _ledge(f: Frame, s0: float, s1: float, hw: float, height: float, body: str) -> list:
    """A block whose lip (the face toward -s) and top edge wear the skill trim."""
    tex = {f.back: SKILL_TRIM, "top": body, "all": body}
    return [f.box(s0, s1, -hw, hw, 0, height, tex)]


def crouch_ledge(floor: Sequence[float], facing: str, width: float = 128, depth: float = 64,
                 body: str = "stone_block1") -> Prefab:
    """A 56-unit ledge (crouch-jump) whose lip faces the player approaching
    along ``facing``; ``floor`` is the middle of the lip at floor level."""
    f = Frame(floor, facing)
    return Prefab(world=_ledge(f, 0, depth, width / 2, LEDGE_CROUCH_JUMP, body))


def fireball_step(floor: Sequence[float], facing: str, height: float = 128, width: float = 128, depth: float = 96,
                  body: str = "stone_block1") -> Prefab:
    """A ledge 96-160 high: only a fireball jump or a wind leap reaches it."""
    if not LEDGE_FIREBALL[0] <= height <= LEDGE_FIREBALL[1]:
        raise ValueError(f"a fireball step is {LEDGE_FIREBALL[0]}-{LEDGE_FIREBALL[1]} high, got {height}")
    f = Frame(floor, facing)
    return Prefab(world=_ledge(f, 0, depth, width / 2, height, body))


def skill_gap(edge: Sequence[float], facing: str, gap: float = 220, width: float = 128, lip: float = 16,
              body: str = "stone_block1") -> Prefab:
    """Trim the two lips of a strafe-jump gap the layout leaves (216-224
    wide; a plain running jump clears up to 200): ``edge`` is the middle of the take-off
    edge at the floor height of both platforms, ``facing`` the jump
    direction. Adds a ``lip``-deep trim strip, 2 units proud, on each edge."""
    if not GAP_SKILL[0] <= gap <= GAP_SKILL[1]:
        raise ValueError(f"a skill gap is {GAP_SKILL[0]}-{GAP_SKILL[1]} wide, got {gap}")
    f = Frame(edge, facing)
    hw = width / 2
    tex = {"top": SKILL_TRIM, "all": body}
    return Prefab(detail=[f.box(-lip, 0, -hw, hw, 0, 2, tex), f.box(gap, gap + lip, -hw, hw, 0, 2, tex)])


__all__ = ["BOTH", "CHOKE", "COVENANT", "COVER", "CROUCH_JUMP_LINK", "JUMP_LINK", "PLANT", "RETAKE", "ROUND_TIME",
           "SKILL_TRIM", "SNIPER", "WARDENS", "AVOID", "barricade", "buy_zone", "crouch_ledge", "fireball_step",
           "hints", "jump_pad", "lava_pool", "nav_hint", "nexus", "portcullis", "push_speed", "sandbox_start",
           "skill_gap", "spawns",
           "teleporter", "water_pool"]
