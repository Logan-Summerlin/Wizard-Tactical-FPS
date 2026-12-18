"""Per-item first-person viewmodels (content/models/viewmodels/v_<item>.gltf and .gqc,
content/textures/models/v_<item>.png): one module per item of content/defs/items.gdf, each
with the object in the hand, its texture regions and its own animation clips. kit.py holds
what they share; README.md is the authoring guide; tools/content_gen/preview.py renders one
module in the engine.

Modules are imported one at a time, by name, so one module's error never hides another's
preview."""

from __future__ import annotations

import importlib

# Module name = item name in items.gdf; the model is models/viewmodels/v_<name>.
ITEMS = (
    "dagger", "arming_sword",
    "hex_wand", "warden_wand", "arcane_darts", "hand_crossbow", "thunder_rod",
    "frostshard_staff", "hellfire_censer", "gale_staff", "hunters_longbow", "fireball_staff",
    "stormcaller_staff", "arcane_lancet", "chain_lightning_tome", "void_lance",
)


def load(name: str):
    return importlib.import_module(f"{__name__}.{name}")


def generate() -> list[str]:
    """Every item's .gltf and .gqc."""
    from . import kit
    return [f for name in ITEMS for f in kit.write(load(name))]


def generate_textures() -> list[str]:
    """Every item's atlas and multipurpose map."""
    from . import kit
    return [f for name in ITEMS for f in kit.paint_atlas(load(name))]
