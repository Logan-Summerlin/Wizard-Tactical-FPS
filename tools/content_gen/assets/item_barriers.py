"""The walls of the item barriers: the Frostshard Staff's Ice Wall (pale ice, drawn translucent) and the Stone
Bulwark (opaque grey stone), rigid slabs like the Arcane Barrier at their items' sizes."""

import numpy as np

from . import common as C, noise as N
from .mesh import MeshBuilder
from .models import write_rigid
from .modeltex import S, _canvas, _paint, _uv

TEX_SIZE = 64
RECTS = {
    "face": (0, 0, 64, 48),   # front and back
    "edge": (0, 48, 64, 16),  # top and sides
}

# name: (width along engine +Y, height, thickness along engine +X), the items.gdf barrier sizes.
WALLS = {"ice_wall": (192.0, 112.0, 16.0), "bulwark": (192.0, 40.0, 24.0)}


def build_wall(width: float, height: float, thickness: float) -> MeshBuilder:
    """A slab `width` wide (engine +Y = glTF +X), `thickness` thick."""
    mb = MeshBuilder(TEX_SIZE, RECTS, skinned=False)
    mb.box((0.0, height / 2, 0.0), (width / 2, height / 2, thickness / 2),
           rects={"*": "edge", "+z": "face", "-z": "face"})
    return mb


def paint_ice():
    """Pale blue ice with white cracks and a frosted rim (the client draws it translucent)."""
    rng = C.rng_for("modeltex/ice_wall")
    img = _canvas(TEX_SIZE)
    u, v = _uv(RECTS["face"])
    h, w = u.shape
    body = C.lerp(C.rgb((150, 200, 235)), C.rgb((220, 240, 255)), N.fbm(rng, h, w, 4, 4)[..., None])
    cracks = N.fbm(rng, h, w, 10, 3)
    body[np.abs(cracks - 0.5) < 0.02] = C.rgb((245, 252, 255))
    body[np.minimum(v, 1 - v) < 0.05] = C.rgb((235, 248, 255))
    _paint(img, RECTS["face"], body)
    u, _ = _uv(RECTS["edge"])
    _paint(img, RECTS["edge"], np.broadcast_to(C.rgb((230, 245, 255)), u.shape + (3,)).copy())
    C.finish_rgb(img, C.out_path("textures", "models", "ice_wall.png"), supersample=S)
    return ["textures/models/ice_wall.png"]


def paint_stone():
    """Grey fitted stone blocks with dark mortar (the client draws it opaque)."""
    rng = C.rng_for("modeltex/bulwark")
    img = _canvas(TEX_SIZE)
    u, v = _uv(RECTS["face"])
    h, w = u.shape
    body = C.rgb((118, 116, 110)) * (0.8 + 0.35 * N.fbm(rng, h, w, 6, 5)[..., None])
    rows = 3
    row = np.floor(v * rows)
    shift = (row % 2) * 0.125
    mortar = (np.abs(((v * rows) % 1.0) - 0.5) > 0.44) | (np.abs((((u + shift) * 4) % 1.0) - 0.5) > 0.46)
    body[mortar] = C.rgb((62, 60, 58))
    _paint(img, RECTS["face"], body)
    u, v = _uv(RECTS["edge"])
    eh, ew = u.shape
    edge = C.rgb((132, 130, 124)) * (0.85 + 0.25 * N.fbm(rng, eh, ew, 6, 4)[..., None])
    _paint(img, RECTS["edge"], edge)
    C.finish_rgb(img, C.out_path("textures", "models", "bulwark.png"), supersample=S)
    return ["textures/models/bulwark.png"]


def generate() -> list[str]:
    return paint_ice() + paint_stone() + [f for name, size in WALLS.items() for f in write_rigid(
        f"props/{name}", build_wall(*size).build(), f"models/{name}")]
