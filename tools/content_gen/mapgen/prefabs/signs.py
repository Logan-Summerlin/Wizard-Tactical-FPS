"""Signage: team banners, A / B plaques at site entrances, site floor
markers. Banners and plaques are thin boxes on a wall whose front face shows
the texture exactly once, unmirrored (the texture offsets are computed); all
are ``func_detail``.
"""

from __future__ import annotations

from typing import Sequence

from ..geometry import Face
from .base import Frame, Prefab

#: Team banners in the pre-alpha colours (Covenant crimson, Wardens sky blue).
BANNERS = {"covenant": "kit_ban_cov", "wardens": "kit_ban_war"}
#: Site plaques and floor markers (warm A, cool B).
PLAQUES = {"A": "ak_sign_a", "B": "ak_sign_b"}
MARKERS = {"A": "ak_nexus_a", "B": "ak_nexus_b"}


def decal(wall: Sequence[float], facing: str, texture: str, width: float, height: float, depth: float = 4,
          back: str = "wood_beam1") -> Prefab:
    """A ``width`` x ``height`` panel on a wall. ``wall`` is the wall point
    under the panel's bottom middle (z = its bottom edge), ``facing`` points
    out of the wall. The front face maps the texture once (scale 1:
    width x height texels), the other faces take ``back``."""
    f = Frame(wall, facing)
    hw = width / 2
    brush = f.box(0, depth, -hw, hw, 0, height, {facing: texture, "all": back})
    front = next(fc for fc in brush.faces if tuple(round(c) for c in fc.normal) == (*f.d, 0))
    _align_front(front, f, hw, height)
    return Prefab(detail=[brush])


def _align_front(face: Face, f: Frame, hw: float, height: float) -> None:
    """Valve 220: u = p . U + offset. The viewer looks against the face
    normal, so their right is the frame's +t; the panel's left edge (u = 0)
    is at t = -hw, its top (v = 0) at the panel top."""
    right = (f.p[0], f.p[1], 0)
    left_edge = f.pt(0, -hw, 0)
    face.u_axis = right
    face.u_offset = -(left_edge[0] * right[0] + left_edge[1] * right[1])
    face.v_axis = (0, 0, -1)
    face.v_offset = f.origin[2] + height


def banner(wall: Sequence[float], facing: str, team: str) -> Prefab:
    """A 64 x 128 team banner (``team``: covenant or wardens); hang its
    bottom 128 above the floor so it stays above head height."""
    return decal(wall, facing, BANNERS[team], 64, 128, 8)


def plaque(wall: Sequence[float], facing: str, site: str) -> Prefab:
    """A 64 x 64 A / B plaque beside a site entrance, readable from the side
    the attackers come from (bottom 64 above the floor)."""
    return decal(wall, facing, PLAQUES[site.upper()], 64, 64, 4)


def floor_marker(center: Sequence[float], site: str, size: float = 128, border: str = "ak_trim") -> Prefab:
    """The carved site marker (A warm, B cool) as a 2-unit slab on the floor
    (a step the player walks over), its texture centred once."""
    x, y, z = center
    h = size / 2
    f = Frame((x, y, z), "+x")
    brush = f.box(-h, h, -h, h, 0, 2, {"top": MARKERS[site.upper()], "all": border})
    top = next(fc for fc in brush.faces if fc.normal[2] > 0.5)
    # Floors project on XY with u = x, v = -y: put the texture's corner at (x - h, y + h).
    top.u_offset = -(x - h)
    top.v_offset = y + h
    top.scale_u = top.scale_v = size / 128.0
    top.u_offset /= top.scale_u
    top.v_offset /= top.scale_v
    return Prefab(detail=[brush])


__all__ = ["banner", "decal", "floor_marker", "plaque", "BANNERS", "MARKERS", "PLAQUES"]
