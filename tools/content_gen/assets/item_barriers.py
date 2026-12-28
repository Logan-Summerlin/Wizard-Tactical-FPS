"""The walls of the item barriers: the Frostshard Staff's Ice Wall (pale ice, drawn translucent) and the Stone
Bulwark (opaque grey stone), rigid slabs like the Arcane Barrier at their items' sizes."""

import numpy as np

from . import brushwork as B, common as C, ornament as ORN, surfaces as F
from .mesh import MeshBuilder
from .models import write_rigid
from .modeltex import S, _canvas, _paint, _uv
from .paint import running_bond

TEX_SIZE = 512
RECTS = {
    "face": (0, 0, 512, 384),   # front and back
    "edge": (0, 448, 512, 64),  # top and sides
}

# name: (width along engine +Y, height, thickness along engine +X), the items.gdf barrier sizes.
WALLS = {"ice_wall": (192.0, 112.0, 16.0), "bulwark": (192.0, 40.0, 24.0)}


def build_wall(width: float, height: float, thickness: float) -> MeshBuilder:
    """A slab `width` wide (engine +Y = glTF +X), `thickness` thick."""
    mb = MeshBuilder(TEX_SIZE, RECTS, skinned=False)
    mb.box((0.0, height / 2, 0.0), (width / 2, height / 2, thickness / 2),
           rects={"*": "edge", "+z": "face", "-z": "face"})
    return mb


def _save(name: str, face, edge) -> list[str]:
    img = _canvas(TEX_SIZE)
    _paint(img, RECTS["face"], face)
    _paint(img, RECTS["edge"], edge)
    C.finish_rgb(img, C.out_path("textures", "models", f"{name}.png"), supersample=S)
    return [f"textures/models/{name}.png"]


def paint_ice():
    """Pale blue ice in broad facets with white edges and a frosted rim (the client draws it translucent)."""
    rng = C.rng_for("modeltex/ice_wall")
    u, v = _uv(RECTS["face"])
    h, w = u.shape
    tint, gap, _ = F.facets(rng, w, h, 7, h / 112.0, 0.9)
    face = C.ramp(np.clip(0.5 + 0.34 * tint, 0, 1),
                  [(0.0, (112, 170, 226)), (0.5, (164, 212, 246)), (1.0, (222, 244, 255))])
    face = B.daub(rng, face, 9, 0.05, 3, 0.7)
    lit = B.cut(B.facing(gap)[0], 0.2)
    face = B.over(face, (250, 254, 255), 0.6 * B.cut(1.8 - gap, 0.0) * lit)
    face = B.over(face, (250, 254, 255), B.cut(0.42 - gap, 0.0))
    rough = 0.05 * B.cloud(rng, w, h, 9, 1.0, 4)
    face = B.over(face, (240, 250, 255), B.cut(0.045 + rough - np.minimum(v, 1 - v), 0.0))
    u, _ = _uv(RECTS["edge"])
    edge = np.broadcast_to(C.rgb((234, 247, 255)), (*u.shape, 3)).astype(np.float32)
    return _save("ice_wall", face, B.daub(rng, edge, 9, 0.05))


def paint_stone():
    """Grey fitted blocks under a coping, a carved ward in the middle (the client draws it opaque)."""
    rng = C.rng_for("modeltex/bulwark")
    u, v = _uv(RECTS["face"])
    h, w = u.shape
    unit = w / 192.0                                            # samples per unit along the wall
    ids, dist = running_bond(rng, w, h, h // 3, [40, 48, 56], w // 192)
    palette = [(126, 122, 122), (112, 110, 114), (138, 132, 126)]
    face = B.laid(rng, ids, dist / unit, unit, palette, (62, 58, 62), joint=1.1, edge=(1.6, 2.4))
    ward = ORN.mask(w, h, lambda dr, ox, oy: dr.ellipse(
        [w / 2 - 0.13 * w, h / 2 - 0.13 * w * h * 192 / (w * 40), w / 2 + 0.13 * w,
         h / 2 + 0.13 * w * h * 192 / (w * 40)],
        outline=255, width=round(3.0 * unit)), wrap=False)
    coping = (v < 0.12).astype(np.float32)
    face = B.carve(face, np.maximum(ward, coping), unit, depth=2.4, light=0.6)
    u, _ = _uv(RECTS["edge"])
    return _save("bulwark", face, B.stone(rng, *u.shape[::-1], (146, 140, 134), 0.25))


def generate() -> list[str]:
    return paint_ice() + paint_stone() + [f for name, size in WALLS.items() for f in write_rigid(
        f"props/{name}", build_wall(*size).build(), f"models/{name}")]
