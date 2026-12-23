"""Player-facing dimensions. Cover is 40 (crouch) or 96 (standing), never the 48-72 head-peek band; ledges are 32/40
(jump), 56 (crouch-jump) or >= 64 (not climbable alone)."""

# Crouch cover: a crouching player is hidden, a standing one shoots over it.
COVER_CROUCH = 40
# Standing cover: hides a standing player.
COVER_STAND = 96
COVER_HEIGHTS = (COVER_CROUCH, COVER_STAND)

# The crouch-jump ledge of the skill routes.
LEDGE_CROUCH_JUMP = 56
# A fireball-jump step (only a fireball or wind-leap reaches it).
LEDGE_FIREBALL = (96, 160)
GAP_SKILL = (216, 224)

# Stairs: the navmesh agent climbs 18 units; steps are 16 high.
STEP_HEIGHT = 16
STEP_DEPTH = 24

# Spawns stand this far above the floor (mapgen.SPAWN_Z).
SPAWN_Z = 40


def check_cover_height(height: float) -> None:
    """Raise ValueError unless ``height`` is one of the cover heights."""
    if height not in COVER_HEIGHTS:
        raise ValueError(f"cover height must be {COVER_CROUCH} (crouch) or {COVER_STAND} (standing), got {height}")
