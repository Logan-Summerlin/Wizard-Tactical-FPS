"""The character roster (content/models/characters/<name>.gltf and .gqc,
content/textures/models/<name>.png and <name>_mp.png): ten anime-style mages, five per side,
one module each. kit.py, rig.py and paint.py hold what they share; README.md is the authoring
guide; example.py is a worked example (not in the roster); tools/content_gen/preview.py renders
one module in the engine.

The game's own list of the roster is game/client/cl_roster.cpp: a character added here is added
there too (tools/content_gen/assets/validate.py checks that both name the same models).

Modules are imported one at a time, by name, so one module's error never hides another's
preview."""

from __future__ import annotations

import importlib

# Module name = model name: models/characters/<name>.
COVENANT = ("cinder_witch", "grave_warlock", "blood_hexer", "storm_oni", "thorn_shaman")
WARDENS = ("star_scholar", "frost_oracle", "lantern_knight", "gale_dancer", "moon_priestess")
ROSTER = COVENANT + WARDENS


def load(name: str):
    return importlib.import_module(f"{__name__}.{name}")


def generate() -> list[str]:
    """Every character's .gltf and .gqc."""
    from . import kit
    return [f for name in ROSTER for f in kit.write(load(name))]


def generate_textures() -> list[str]:
    """Every character's atlas and multipurpose map."""
    from . import kit
    return [f for name in ROSTER for f in kit.paint_atlas(load(name))]
