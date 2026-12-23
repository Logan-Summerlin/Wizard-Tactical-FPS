"""The character roster (content/models/characters/<name>.*, content/textures/models/<name>.png and <name>_mp.png):
ten mages, five per side, one module each. kit.py describes what a module defines; rig.py, paint.py and glove.py
hold what they share. `preview.py character <name> --out <dir>` renders one."""

import importlib

# Module name = model name: models/characters/<name>.
COVENANT = ("cinder_witch", "grave_warlock", "blood_hexer", "storm_oni", "thorn_shaman")
WARDENS = ("star_scholar", "frost_oracle", "lantern_knight", "gale_dancer", "moon_priestess")
ROSTER = COVENANT + WARDENS


def load(name: str):
    return importlib.import_module(f"{__name__}.{name}")


def generate() -> list[str]:
    """Every character's .glb and .gqc."""
    from . import kit
    return [f for name in ROSTER for f in kit.write(load(name))]


def generate_textures() -> list[str]:
    """Every character's atlas and multipurpose map."""
    from . import kit
    return [f for name in ROSTER for f in kit.paint_atlas(load(name))]
