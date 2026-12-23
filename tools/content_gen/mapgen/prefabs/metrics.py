"""Player-facing dimensions the prefabs are built to (PROJECT_PLAN §14.1,
docs/design/movement-metrics.md, map-design-principles P22/P32).

Only these heights are used for things players stand behind or climb onto:
cover is 40 (crouch) or 96 (standing), never the 48-72 "head-peek" band;
ledges are 32/40 (jump), 56 (crouch-jump) or >= 64 (not climbable alone).
"""

from __future__ import annotations

#: Crouch cover: a crouching player is hidden, a standing one shoots over it.
COVER_CROUCH = 40
#: Standing cover: hides a standing player.
COVER_STAND = 96
COVER_HEIGHTS = (COVER_CROUCH, COVER_STAND)

#: Ledges a plain jump clears.
LEDGE_JUMP = (32, 40)
#: The crouch-jump ledge of the skill routes.
LEDGE_CROUCH_JUMP = 56
#: A fireball-jump step (only a fireball or wind-leap reaches it).
LEDGE_FIREBALL = (96, 160)
#: Gaps: a plain running jump clears 160 with every item and up to 200 with the
#: Dagger (movement-metrics table J), so a skill gap (a strafe-jump, or a jump
#: that arrives hopping) is 216-224.
GAP_RUN = 160
GAP_SKILL = (216, 224)

#: Stairs: the navmesh agent climbs 18 units; steps are 16 high.
STEP_HEIGHT = 16
STEP_DEPTH = 24

#: Spawns stand this far above the floor (mapgen.SPAWN_Z).
SPAWN_Z = 40

#: Doorways: main lanes 192-320 wide, connectors 96-160 (principle P7).
DOOR_MAIN = (192, 320)
DOOR_CONNECTOR = (96, 160)
#: Doors are at least this tall (hull 72 + a jump).
DOOR_HEIGHT_MIN = 128


def check_cover_height(height: float) -> None:
    """Raise ValueError unless ``height`` is one of the cover heights."""
    if height not in COVER_HEIGHTS:
        raise ValueError(f"cover height must be {COVER_CROUCH} (crouch) or {COVER_STAND} (standing), got {height}")
