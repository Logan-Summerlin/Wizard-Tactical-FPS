"""The texture sets of the maps: one module per theme and one that every map shares, each with a list TEXTURES of
``paint.texture(name, width, height, role, painter, surface=, extra=, painter options)``. Any map may use any set. The
generator writes the pictures and the entries of content/defs/materials.gdf.

Roles: wall, floor and cover (one side of a piece of cover, shown whole) are checked for visibility, because players
must read against them; band (a wall band: tiles sideways only), trim (tiles), prop (shown whole), accent (drawn at full
brightness), liquid and grate (with holes) are not."""

import numpy as np

from .. import common as C, noise as N
from ..paint import TexSpec
from . import ashford, emberforge, frostmere, mirewood, shared, velthar

TEXTURES: list[TexSpec] = [*shared.TEXTURES, *ashford.TEXTURES, *mirewood.TEXTURES, *velthar.TEXTURES,
                           *emberforge.TEXTURES, *frostmere.TEXTURES]
DENSITY = 4     # texels per unit of what the game draws

# The visibility rule for walls, floors and cover: mean HSV value, maximum luma standard deviation (contrast) and
# maximum high-frequency luma deviation (busy patterns) of the 8-bit picture.
VALUE_RANGE = (0.35, 0.65)
MAX_CONTRAST = 0.09
MAX_BUSY = 0.05
# Gaussian sigma (texels) separating "high frequency" from the pattern.
BUSY_SIGMA = 3.0
FLAGS = {"accent": "fullbright", "liquid": "liquid", "grate": "alphatest"}


def visibility_metrics(rgb_u8: np.ndarray) -> tuple[float, float, float]:
    """(mean HSV value, luma std, high-frequency luma std) of an 8-bit RGB image, all on a 0..1 scale."""
    a = rgb_u8.astype(np.float32) / 255.0
    lum = C.luminance(a)
    busy = lum - N.blur_wrap(lum, BUSY_SIGMA)
    return float(a.max(axis=2).mean()), float(lum.std()), float(busy.std())


def material(spec: TexSpec) -> str:
    """The entry of a texture in materials.gdf."""
    lines = [("albedo", f'"textures/hd/{spec.file}"'), ("surface", spec.surface)]
    if spec.role in FLAGS and not any(e.startswith("flags") for e in spec.extra):
        lines.append(("flags", FLAGS[spec.role]))
    lines += [tuple(e.split(None, 1)) for e in spec.extra]
    if not any(key == "lightmap_scale" for key, _ in lines):
        lines.append(("lightmap_scale", "16"))
    body = "".join(f"    {key:<15} {value}\n" for key, value in lines)
    return f'\nmaterial "{spec.name}" {{\n{body}}}\n'
