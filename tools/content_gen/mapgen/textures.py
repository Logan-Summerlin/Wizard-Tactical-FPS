"""The texture names and sizes maps may use, from assets/textures.py."""

from assets import textures as painted    # tools/content_gen is on sys.path for every mapgen user

MAX_TEXTURE_NAME = 15  # what the Quake BSP miptex lump holds
# name -> (width, height) in texels. 1 texel == 1 world unit at scale 1.
WORLD_TEXTURES: dict[str, tuple[int, int]] = {t.name: (t.width, t.height) for t in painted.WORLD_TEXTURES}


def is_sky(name: str) -> bool:
    return name.lower().startswith("sky")


def validate_name(name: str) -> None:
    """Raise ValueError if ``name`` cannot be stored in a BSP miptex lump."""
    if not 0 < len(name) <= MAX_TEXTURE_NAME:
        raise ValueError(f"texture name '{name}' must have 1 to {MAX_TEXTURE_NAME} characters")
    if any(c.isspace() for c in name) or name != name.lower():
        raise ValueError(f"texture name '{name}' must be lower case without spaces")


def texture_size(name: str) -> tuple[int, int]:
    """Size of texture ``name`` in texels. Raises KeyError for unknown names."""
    if name.lower() not in WORLD_TEXTURES:
        raise KeyError(f"unknown texture '{name}' (not in assets/textures.py)")
    return WORLD_TEXTURES[name.lower()]
