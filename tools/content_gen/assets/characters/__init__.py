"""The characters (content/models/characters/<name>.*, content/textures/models/<name>.png and <name>_mp.png): the roster
of ten mages, five per side, and two that nobody plays, one module each. kit.py describes what a module defines;
rig.py, paint.py and glove.py hold what they share. `preview.py character <name> --out <dir>` renders one."""

import importlib

from .. import common as C

# Module name = model name: models/characters/<name>.
COVENANT = ("cinder_witch", "grave_warlock", "blood_hexer", "storm_oni", "thorn_shaman")
WARDENS = ("star_scholar", "frost_oracle", "lantern_knight", "gale_dancer", "moon_priestess")
ROSTER = COVENANT + WARDENS
EXTRAS = ("bone_servant", "straw_dummy")  # a death mage's raised skeleton, the training dummy of the practice range


def load(name: str):
    return importlib.import_module(f"{__name__}.{name}")


def _write(name: str) -> list[str]:
    from . import kit
    return kit.write(load(name))


def _paint(name: str) -> list[str]:
    from . import kit
    return kit.paint_atlas(load(name))


def generate() -> list[str]:
    """Every character's .glb and .gqc."""
    return C.each(_write, ROSTER + EXTRAS)


def generate_textures() -> list[str]:
    """Every character's atlas and multipurpose map."""
    return C.each(_paint, ROSTER + EXTRAS)
