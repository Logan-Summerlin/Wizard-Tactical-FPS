"""Signs and pictures: team banners, site plaques and floor markers, wall hangings, floor inlays. Each shows its texture
exactly once, unmirrored. All are ghosts: a player slides along a wall and over a floor without touching one."""

from typing import Sequence

from ..brushes import box, prism
from ..geometry import Brush, Face
from ..textures import texture_size
from .base import FACINGS, Frame, Prefab

# Team banners (Covenant crimson, Wardens sky blue).
BANNERS = {"covenant": "kit_ban_cov", "wardens": "kit_ban_war"}
# Site plaques and floor markers (warm A, cool B).
PLAQUES = {"A": "ak_sign_a", "B": "ak_sign_b"}
MARKERS = {"A": "ak_nexus_a", "B": "ak_nexus_b"}


def decal(wall: Sequence[float], facing: str, texture: str, width: float, height: float, depth: float = 4,
          back: str = "wood_beam1") -> Prefab:
    """A ``width`` x ``height`` panel on a wall, ``wall`` under its bottom middle."""
    f = Frame(wall, facing)
    hw = width / 2
    brush = f.box(0, depth, -hw, hw, 0, height, {facing: texture, "all": back})
    front = next(fc for fc in brush.faces if tuple(round(c) for c in fc.normal) == (*f.d, 0))
    align_front(front, f, hw, height)
    return Prefab(ghost=[brush])


def align_front(face: Face, f: Frame, hw: float, height: float) -> None:
    """Show the texture once on a panel's front, its top left corner at the panel's."""
    fit_across(face, f, -hw, 2 * hw, 1)
    fit_down(face, f.origin[2] + height, height)


def fit_across(face: Face, f: Frame, left: float, width: float, repeats: int) -> None:
    """Fit ``repeats`` pictures side by side into ``width`` units of a wall from ``left`` (along the frame's t)."""
    face.u_axis = (f.p[0], f.p[1], 0)
    edge = f.pt(0, left, 0)
    face.scale_u, face.u_offset = _fit(width, repeats * texture_size(face.texture)[0],
                                       edge[0] * f.p[0] + edge[1] * f.p[1])


def fit_down(face: Face, top: float, height: float) -> None:
    """Fit one picture into ``height`` units of a wall below ``top``."""
    face.v_axis = (0, 0, -1)
    face.scale_v, face.v_offset = _fit(height, texture_size(face.texture)[1], -top)


def _fit(size: float, texels: float, start: float) -> tuple[float, float]:
    """(texture scale, offset) that put texel 0 at ``start`` and the last one ``size`` units on. A picture that is not
    at its own size is inset by a quarter texel: no edge of it falls exactly on a luxel."""
    if size == texels:
        return 1.0, -start
    fitted = size / (texels - 0.5)
    return fitted, 0.25 - start / fitted


def fitted_box(mins: Sequence[float], maxs: Sequence[float], side: str, top: str, panel: float = 64,
               high: float | None = None) -> Brush:
    """A box whose four sides show ``side`` in whole pictures about ``panel`` wide; with ``high`` one picture stands for
    that height, measured down from the box's top."""
    brush = box(mins, maxs, {"top": top, "all": side})
    names = {d: name for name, d in FACINGS.items()}
    for face in brush.faces:
        normal = tuple(round(c) for c in face.normal)
        if normal[2]:
            continue
        f = Frame(((mins[0] + maxs[0]) / 2, (mins[1] + maxs[1]) / 2, mins[2]), names[normal[:2]])
        width = maxs[1] - mins[1] if normal[0] else maxs[0] - mins[0]
        fit_across(face, f, -width / 2, width, max(1, round(width / panel)))
        if high:
            fit_down(face, maxs[2], high)
    return brush


def banner(wall: Sequence[float], facing: str, team: str) -> Prefab:
    """A 64 x 128 team banner (``team``: covenant or wardens)."""
    return decal(wall, facing, BANNERS[team], 64, 128, 6)


def plaque(wall: Sequence[float], facing: str, site: str) -> Prefab:
    """A 64 x 64 A / B plaque beside a site entrance, readable from the side the attackers come from."""
    return decal(wall, facing, PLAQUES[site.upper()], 64, 64)


def hanging(wall: Sequence[float], facing: str, texture: str, height: float | None = None,
            back: str = "wood_beam1") -> Prefab:
    """A picture texture on a wall (tapestry, relief, window) at its own proportions: as tall as its texels, or
    ``height`` units. ``wall`` is under its bottom middle."""
    tw, th = texture_size(texture)
    height = height or th
    return decal(wall, facing, texture, tw * height / th, height, 4, back)


def floor_inlay(center: Sequence[float], texture: str, width: float | None = None, facing: str = "+y",
                border: str = "stone_block1", thickness: float = 1, disc: bool = False) -> Prefab:
    """A picture texture on the floor (medallion, slab), ``width`` units wide at its own proportions; its top points
    along ``facing``. ``disc`` cuts the picture's circle out (the ``*_medal`` textures)."""
    tw, th = texture_size(texture)
    ht = (width or tw) / 2
    hs = ht * th / tw
    f = Frame(center, facing)
    faces = {"top": texture, "all": border}
    if disc:
        x, y, z = center
        brush = prism((x, y), 0.96 * ht, 24, z, z + thickness, faces)
    else:
        brush = f.box(-hs, hs, -ht, ht, 0, thickness, faces)
    top = next(fc for fc in brush.faces if fc.normal[2] > 0.5)
    corner = f.pt(hs, ht, 0)  # the picture's top left, seen from above
    top.u_axis, top.v_axis = (-f.p[0], -f.p[1], 0), (-f.d[0], -f.d[1], 0)
    top.scale_u, top.u_offset = _fit(2 * ht, tw, corner[0] * top.u_axis[0] + corner[1] * top.u_axis[1])
    top.scale_v, top.v_offset = _fit(2 * hs, th, corner[0] * top.v_axis[0] + corner[1] * top.v_axis[1])
    return Prefab(ghost=[brush])


def floor_marker(center: Sequence[float], site: str, size: float = 128, border: str = "ak_trim") -> Prefab:
    """The carved site marker (A warm, B cool) on the floor."""
    return floor_inlay(center, MARKERS[site.upper()], size, border=border, thickness=2)
