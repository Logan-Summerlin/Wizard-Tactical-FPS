"""The items: first-person viewmodels (content/models/viewmodels/v_<item>.*, content/textures/models/v_<item>.png) and
what others see in a character's hand (content/models/world/w_<item>.*), one module per item of
content/defs/items.gdf. kit.py describes what a module defines; glove.py holds the gloved arms.
`preview.py viewmodel <item> --out <dir>` renders one."""

import importlib

from .. import common as C

# Module name = item name in items.gdf; the model is models/viewmodels/v_<name>.
ITEMS = (
    "dagger", "arming_sword",
    "hex_wand", "warden_wand", "prism_wand", "hand_crossbow", "thunder_rod",
    "frostshard_staff", "hellfire_censer", "gale_staff", "hunters_longbow", "fireball_staff",
    "stormcaller_staff", "arcane_lancet", "chain_lightning_tome", "void_lance",
)


def load(name: str):
    return importlib.import_module(f"{__name__}.{name}")


def _write(name: str) -> list[str]:
    from . import kit
    return kit.write(load(name)) + kit.write_world(load(name))


def _paint(name: str) -> list[str]:
    from . import kit
    return kit.paint_atlas(load(name))


def generate() -> list[str]:
    """Every item's .glb and .gqc, in the own hands and in another's."""
    return C.each(_write, ITEMS)


def generate_textures() -> list[str]:
    """Every item's atlas and multipurpose map."""
    return C.each(_paint, ITEMS)
