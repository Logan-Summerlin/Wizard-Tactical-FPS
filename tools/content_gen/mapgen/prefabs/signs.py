"""Signage and pictures: team banners, A / B plaques at site entrances, site
floor markers, wall hangings and floor inlays. Each is a thin box whose front
(or top) face shows the texture exactly once, unmirrored (the texture offsets
are computed); all are ``func_detail``.
"""

from __future__ import annotations

from typing import Sequence

from ..brushes import prism
from ..geometry import Face
from ..textures import texture_size
from .base import Frame, Prefab

#: Team banners in the pre-alpha colours (Covenant crimson, Wardens sky blue).
BANNERS = {"covenant": "kit_ban_cov", "wardens": "kit_ban_war"}
#: Site plaques and floor markers (warm A, cool B).
PLAQUES = {"A": "ak_sign_a", "B": "ak_sign_b"}
MARKERS = {"A": "ak_nexus_a", "B": "ak_nexus_b"}


def decal(wall: Sequence[float], facing: str, texture: str, width: float, height: float, depth: float = 4,
          back: str = "wood_beam1", scale: float = 1.0) -> Prefab:
    """A ``width`` x ``height`` panel on a wall. ``wall`` is the wall point
    under the panel's bottom middle (z = its bottom edge), ``facing`` points
    out of the wall. The front face maps the texture once (``scale`` units
    per texel), the other faces take ``back``."""
    f = Frame(wall, facing)
    hw = width / 2
    brush = f.box(0, depth, -hw, hw, 0, height, {facing: texture, "all": back})
    front = next(fc for fc in brush.faces if tuple(round(c) for c in fc.normal) == (*f.d, 0))
    align_front(front, f, hw, height, scale)
    return Prefab(detail=[brush])


def align_front(face: Face, f: Frame, hw: float, height: float, scale: float = 1.0) -> None:
    """Show the texture once on a panel's front, its top left corner at the
    panel's. Valve 220: u = p . U / scale + offset. The viewer looks against the face
    normal, so their right is the frame's +t; the panel's left edge (u = 0)
    is at t = -hw, its top (v = 0) at the panel top."""
    right = (f.p[0], f.p[1], 0)
    left_edge = f.pt(0, -hw, 0)
    face.u_axis = right
    face.v_axis = (0, 0, -1)
    face.scale_u, face.u_offset = _fit(2 * hw, scale, left_edge[0] * right[0] + left_edge[1] * right[1])
    face.scale_v, face.v_offset = _fit(height, scale, -(f.origin[2] + height))


def _fit(size: float, scale: float, start: float) -> tuple[float, float]:
    """(texture scale, offset) that put texel 0 at ``start`` along a face axis
    of ``size`` units. A scaled picture is inset by a quarter texel: its edges
    must not fall exactly on a luxel, where the light tool and the bridge may
    round the lightmap's size differently."""
    if scale == 1.0:
        return 1.0, -start
    fitted = size / (size / scale - 0.5)
    return fitted, 0.25 - start / fitted


def banner(wall: Sequence[float], facing: str, team: str) -> Prefab:
    """A 64 x 128 team banner (``team``: covenant or wardens); hang its
    bottom 128 above the floor so it stays above head height."""
    return decal(wall, facing, BANNERS[team], 64, 128, 8)


def plaque(wall: Sequence[float], facing: str, site: str) -> Prefab:
    """A 64 x 64 A / B plaque beside a site entrance, readable from the side
    the attackers come from (bottom 64 above the floor)."""
    return decal(wall, facing, PLAQUES[site.upper()], 64, 64, 4)


def hanging(wall: Sequence[float], facing: str, texture: str, height: float | None = None,
            back: str = "wood_beam1") -> Prefab:
    """A picture texture on a wall (tapestry, relief, shield, rack, window)
    at its own proportions: as tall as its texels, or ``height`` units.
    ``wall`` is under its bottom middle. 4 units deep: hang what hangs
    beside a path with its bottom at 96 or higher."""
    tw, th = texture_size(texture)
    scale = (height or th) / th
    return decal(wall, facing, texture, tw * scale, th * scale, 4, back, scale)


def floor_inlay(center: Sequence[float], texture: str, width: float | None = None, facing: str = "+y",
                border: str = "stone_block1", thickness: float = 1, disc: bool = False) -> Prefab:
    """A picture texture on the floor (medallion, rug, slab), ``width`` units
    wide at its own proportions; its top points along ``facing``. ``disc``
    cuts the picture's circle out (the ``*_medal`` textures). A 1-unit slab:
    nobody notices the step."""
    tw, th = texture_size(texture)
    scale = (width or tw) / tw
    f = Frame(center, facing)
    hs, ht = th * scale / 2, tw * scale / 2
    faces = {"top": texture, "all": border}
    if disc:
        x, y, z = center
        brush = prism((x, y), 0.96 * ht, 24, z, z + thickness, faces)
    else:
        brush = f.box(-hs, hs, -ht, ht, 0, thickness, faces)
    top = next(fc for fc in brush.faces if fc.normal[2] > 0.5)
    corner = f.pt(hs, ht, 0)                       # the picture's top left, seen from above
    top.u_axis, top.v_axis = (-f.p[0], -f.p[1], 0), (-f.d[0], -f.d[1], 0)
    top.scale_u, top.u_offset = _fit(2 * ht, scale, corner[0] * top.u_axis[0] + corner[1] * top.u_axis[1])
    top.scale_v, top.v_offset = _fit(2 * hs, scale, corner[0] * top.v_axis[0] + corner[1] * top.v_axis[1])
    return Prefab(detail=[brush])


def floor_marker(center: Sequence[float], site: str, size: float = 128, border: str = "ak_trim") -> Prefab:
    """The carved site marker (A warm, B cool) as a 2-unit slab on the floor
    (a step the player walks over), its texture centred once."""
    return floor_inlay(center, MARKERS[site.upper()], size, border=border, thickness=2)


__all__ = ["align_front", "banner", "decal", "floor_inlay", "floor_marker", "hanging", "plaque", "BANNERS", "MARKERS",
           "PLAQUES"]
