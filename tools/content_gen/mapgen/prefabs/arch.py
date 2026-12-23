"""Architecture prefabs: arches and arcades, columns, buttresses, ceilings
(timber beams, vault ribs), windows, door frames, stairs, railings, low
walls and crenellated parapets.

Positions are world coordinates; ``facing`` is one of ``+x -x +y -y``. Small
or decorative geometry is ``func_detail`` (P42); only low walls and parapets,
which players fight over, can be put in the world with ``structural=True``.
"""

from __future__ import annotations

import math
from typing import Sequence

from ..brushes import box, prism
from ..brushes import stairs as _stairs
from ..geometry import Brush, TexSpec
from ..mapfile import brush_entity, point_entity
from .base import Frame, Prefab, segment_frame, solid_between
from .metrics import COVER_CROUCH, COVER_STAND, STEP_DEPTH, STEP_HEIGHT, check_cover_height


# ---------------------------------------------------------------------------
# Arches
# ---------------------------------------------------------------------------

def arch_curve(width: float, kind: str = "round", segments: int = 8) -> list[tuple[float, float]]:
    """Points (t, rise) of an arch's intrados from one springer to the other,
    ``2 * segments`` slices, t from -width/2 to +width/2, integers.

    ``round``: a semicircle (rise = width / 2). ``pointed``: two arcs of
    radius 0.8 * width meeting at the apex (a gothic arch)."""
    half = width / 2.0
    radius = half if kind == "round" else 0.8 * width
    if kind not in ("round", "pointed"):
        raise ValueError(f"arch kind must be 'round' or 'pointed', got '{kind}'")
    pts = []
    for i in range(2 * segments + 1):
        t = -half + width * i / (2 * segments)
        centre = (-half + radius) if t <= 0 else (half - radius)
        rise = math.sqrt(max(0.0, radius * radius - (t - centre) ** 2))
        pts.append((round(t), round(rise)))
    return pts


def arch_rise(width: float, kind: str = "round") -> int:
    """Height of the apex above the springing line."""
    return max(r for _, r in arch_curve(width, kind))


def arch(center: Sequence[float], across: str, width: float, spring: float, top: float, depth: float,
         kind: str = "round", wall: str = "stone_block1", trim: str | None = None, segments: int = 8) -> Prefab:
    """Fill the top corners of a rectangular doorway so it reads as an arch.

    ``center`` is the middle of the doorway on its floor; the opening spans
    ``width`` along the world axis ``across`` ('x' or 'y') and is ``depth``
    thick (the wall). ``spring`` is the height (above the floor) where the
    curve starts, ``top`` the doorway's flat top; the apex must fit under
    it. The intrados (the curved underside) takes ``trim``."""
    facing = "+y" if across == "x" else "+x"   # s = through the wall, t = across (to the left of +s)
    f = Frame(center, facing)
    sign = -1 if across == "x" else 1          # +y facing: t points to -x; flip so t follows +across
    pts = arch_curve(width, kind, segments)
    if spring + max(r for _, r in pts) > top:
        raise ValueError(f"arch apex {spring + max(r for _, r in pts)} is above the doorway top {top}")
    tex = {"bottom": trim or wall, "slope": trim or wall, "all": wall}
    out: list[Brush] = []
    for (t0, r0), (t1, r1) in zip(pts, pts[1:]):
        z0, z1 = spring + r0, spring + r1
        if z0 >= top and z1 >= top:
            continue
        poly = [(sign * t0, z0), (sign * t1, z1), (sign * t1, top), (sign * t0, top)]
        poly = _dedupe(poly)
        if len(poly) >= 3:
            out.append(f.prism_s(poly, -depth / 2, depth / 2, tex))
    return Prefab(detail=out)


def _dedupe(poly):
    out = []
    for p in poly:
        if not out or out[-1] != p:
            out.append(p)
    if len(out) > 1 and out[0] == out[-1]:
        out.pop()
    return out


def arcade(start: Sequence[float], along: str, bays: int, bay: float, spring: float, top: float,
           depth: float = 32, pier: float = 32, kind: str = "round", wall: str = "stone_block1",
           trim: str | None = None, capital: str | None = None) -> Prefab:
    """A row of ``bays`` arches on square piers, from ``start`` (the outer
    face of the first pier, on the floor) along ``along``. Each bay is
    ``bay`` units centre to centre; the piers are ``pier`` square and
    ``depth`` deep; the wall above the arches rises to ``top``. All detail."""
    f = Frame(start, along)
    out = Prefab()
    hd = depth / 2
    z = f.origin[2]
    for i in range(bays + 1):
        s0 = i * bay
        out = out + column_square(f.pt(s0 + pier / 2, 0, 0), pier, z, z + spring, wall, capital or trim)
    for i in range(bays):
        mid = f.pt(i * bay + pier + (bay - pier) / 2, 0, 0)
        ax = "x" if along in ("+x", "-x") else "y"
        out = out + arch(mid, ax, bay - pier, spring, top, depth, kind, wall, trim)
    # Piers carry the wall above the springing line up to the top.
    for i in range(bays + 1):
        out.detail.append(f.box(i * bay, i * bay + pier, -hd, hd, spring, top, wall))
    return out


# ---------------------------------------------------------------------------
# Columns and buttresses
# ---------------------------------------------------------------------------

def column(center: Sequence[float], radius: float, z0: float, z1: float, shaft: str = "stone_block1",
           ends: str | None = None, sides: int = 8) -> Prefab:
    """A round (n-gon) column with a base and a capital 8 wider and 12 tall."""
    x, y = center[0], center[1]
    ends = ends or shaft
    out = [prism((x, y), radius, sides, z0 + 12, z1 - 12, shaft),
           prism((x, y), radius + 8, sides, z0, z0 + 12, ends),
           prism((x, y), radius + 8, sides, z1 - 12, z1, ends)]
    return Prefab(detail=out)


def column_square(center: Sequence[float], size: float, z0: float, z1: float, shaft: str = "stone_block1",
                  ends: str | None = None) -> Prefab:
    """A square pier ``size`` wide with a plinth and an impost 8 wider."""
    x, y = center[0], center[1]
    h = size / 2
    ends = ends or shaft
    out = [box((x - h, y - h, z0 + 12), (x + h, y + h, z1 - 8), shaft),
           box((x - h - 4, y - h - 4, z0), (x + h + 4, y + h + 4, z0 + 12), ends),
           box((x - h - 4, y - h - 4, z1 - 8), (x + h + 4, y + h + 4, z1), ends)]
    return Prefab(detail=out)


def buttress(wall_point: Sequence[float], facing: str, width: float = 64, height: float = 256,
             depth: float = 64, texture: TexSpec = "stone_block1") -> Prefab:
    """A two-stage buttress against a wall: ``wall_point`` is on the wall
    face at floor level, ``facing`` points away from the wall."""
    f = Frame(wall_point, facing)
    hw = width / 2
    h1 = round(height * 0.55)
    d2 = round(depth * 0.6)
    lower = f.prism_t([(0, 0), (depth, 0), (depth, h1), (0, h1 + depth // 2)], -hw, hw, texture)
    upper = f.prism_t([(0, h1 + depth // 2 - 1), (d2, h1 + depth // 2 - 1 - d2 // 2), (d2, height - d2),
                       (0, height)], -hw + 8, hw - 8, texture)
    return Prefab(detail=[lower, upper])


# ---------------------------------------------------------------------------
# Ceilings
# ---------------------------------------------------------------------------

def beams(mins: Sequence[float], maxs: Sequence[float], across: str, spacing: float = 128, size: float = 16,
          depth: float = 24, texture: TexSpec = "wood_beam1", corbels: bool = True) -> Prefab:
    """Timber beams under a flat ceiling: ``mins..maxs`` is the room's air
    (floor to ceiling); beams span the room along ``across`` ('x' or 'y'),
    ``spacing`` apart, ``size`` wide and ``depth`` tall, with a corbel under
    each end."""
    (x0, y0, _), (x1, y1, z1) = mins, maxs
    out: list[Brush] = []
    span_lo, span_hi = (x0, x1) if across == "x" else (y0, y1)
    cross_lo, cross_hi = (y0, y1) if across == "x" else (x0, x1)
    n = int((cross_hi - cross_lo) // spacing)
    first = cross_lo + (cross_hi - cross_lo - (n - 1) * spacing) / 2 if n > 0 else cross_lo
    for i in range(max(n, 0)):
        c = round(first + i * spacing)
        lo, hi = c - size / 2, c + size / 2
        parts = [(span_lo, span_hi, z1 - depth, z1)]
        if corbels:
            parts += [(span_lo, span_lo + 24, z1 - depth - 24, z1 - depth),
                      (span_hi - 24, span_hi, z1 - depth - 24, z1 - depth)]
        for a, b, za, zb in parts:
            if across == "x":
                out.append(box((a, lo, za), (b, hi, zb), texture))
            else:
                out.append(box((lo, a, za), (hi, b, zb), texture))
    return Prefab(detail=out)


def vault_ribs(mins: Sequence[float], maxs: Sequence[float], across: str, spacing: float = 192, rib: float = 16,
               rise: float = 96, thickness: float = 16, texture: TexSpec = "stone_block1") -> Prefab:
    """Segmental ribs under a flat ceiling, spanning the room along
    ``across``: each rib springs ``rise`` below the ceiling at the walls and
    meets the ceiling in the middle (a barrel vault's transverse arches)."""
    (x0, y0, _), (x1, y1, z1) = mins, maxs
    span = (x1 - x0) if across == "x" else (y1 - y0)
    chord = span / 2
    radius = (chord * chord + rise * rise) / (2 * rise)
    segs = 12
    pts = []
    for i in range(segs + 1):
        t = -chord + span * i / segs
        pts.append((round(t), round(z1 - rise + (math.sqrt(radius * radius - t * t) - (radius - rise)))))
    cross_lo, cross_hi = (y0, y1) if across == "x" else (x0, x1)
    n = int((cross_hi - cross_lo) // spacing)
    first = cross_lo + (cross_hi - cross_lo - (n - 1) * spacing) / 2 if n > 0 else cross_lo
    out: list[Brush] = []
    for k in range(max(n, 0)):
        c = round(first + k * spacing)
        centre = ((x0 + x1) / 2, c, 0) if across == "x" else (c, (y0 + y1) / 2, 0)
        f = Frame(centre, "+y" if across == "x" else "+x")
        sign = -1 if across == "x" else 1
        for (t0, za), (t1, zb) in zip(pts, pts[1:]):
            top_a, top_b = min(z1, za + thickness), min(z1, zb + thickness)
            poly = _dedupe([(sign * t0, za), (sign * t1, zb), (sign * t1, top_b), (sign * t0, top_a)])
            if len(poly) >= 3 and (top_a > za or top_b > zb):
                out.append(f.prism_s(poly, -rib / 2, rib / 2, texture))
    return Prefab(detail=out)


# ---------------------------------------------------------------------------
# Windows and doors
# ---------------------------------------------------------------------------

def window(center: Sequence[float], facing: str, width: float, height: float, sill: float, wall_depth: float,
           frame: TexSpec = "stone_block1", pane: str | None = None,
           shaft: tuple[float, tuple] | None = None) -> Prefab:
    """Frame a window opening the layout left in a wall.

    ``center`` is the middle of the opening's bottom edge on the wall face
    that looks into the room (z = the room floor), ``facing`` points into
    the room, ``sill`` is the opening's bottom above the floor. Adds a sill
    and a surround 8 wide, an optional ``pane`` (``func_wall``: an
    alpha-tested grate such as ``{grate1`` or a glass texture) in the middle
    of the wall, and an optional light shaft: a ``light_spot`` in the opening
    aimed into the room and down, ``(value, colour)``."""
    f = Frame(center, facing)
    hw = width / 2
    det = [
        f.box(0, 8, -hw - 8, hw + 8, sill - 8, sill, frame),          # sill
        f.box(0, 4, -hw - 8, -hw, sill, sill + height, frame),        # jambs
        f.box(0, 4, hw, hw + 8, sill, sill + height, frame),
        f.box(0, 4, -hw - 8, hw + 8, sill + height, sill + height + 8, frame),  # lintel
    ]
    out = Prefab(detail=det)
    if pane:
        mid = -wall_depth / 2
        out.entities.append(brush_entity("func_wall", f.box(mid - 2, mid + 2, -hw, hw, sill, sill + height, pane)))
    if shaft:
        value, colour = shaft
        pos = f.pt(-wall_depth + 4, 0, sill + height - 8)
        out.entities.append(point_entity("light_spot", pos, light=value, _color=colour, mangle=f"{f.yaw} -40 0",
                                         _cone=70, _softangle=30, wait=0.5))
    return out


def door_frame(center: Sequence[float], across: str, width: float, height: float, depth: float,
               texture: TexSpec = "stone_block1", trim: float = 8, protrude: float = 4) -> Prefab:
    """Jambs and a lintel around both faces of a doorway: ``center`` is the
    middle of the opening on its floor, the opening spans ``width`` along
    ``across`` and is ``depth`` thick, ``height`` tall."""
    f = Frame(center, "+y" if across == "x" else "+x")
    hw, hd = width / 2, depth / 2
    det: list[Brush] = []
    for s0, s1 in ((hd, hd + protrude), (-hd - protrude, -hd)):
        det += [f.box(s0, s1, -hw - trim, -hw, 0, height + trim, texture),
                f.box(s0, s1, hw, hw + trim, 0, height + trim, texture),
                f.box(s0, s1, -hw, hw, height, height + trim, texture)]
    return Prefab(detail=det)


# ---------------------------------------------------------------------------
# Stairs
# ---------------------------------------------------------------------------

def stair_flight(base: Sequence[float], facing: str, width: float, rise: float, texture: TexSpec = "stone_block1",
                 step: float = STEP_HEIGHT, run: float = STEP_DEPTH, landing: float = 0, walls: TexSpec | None = None,
                 wall_height: float = COVER_CROUCH) -> Prefab:
    """A solid flight of ``rise / step`` steps climbing along ``facing``
    from ``base`` (middle of the first riser, on the floor), with an
    optional top ``landing`` and sloped side walls ``wall_height`` above the
    nosing line (16 thick, outside ``width``). Steps are world brushes (the
    navmesh and players stand on them); the side walls are detail."""
    count = int(round(rise / step))
    if abs(count * step - rise) > 1e-6:
        raise ValueError(f"rise {rise} is not a multiple of the step height {step}")
    out = Prefab(world=_stairs(tuple(base), facing, width, step, run, count, texture, landing=landing))
    if walls:
        f = Frame(base, facing)
        length = count * run + landing
        hw = width / 2
        prof = [(0, 0), (length, 0), (length, rise + wall_height), (count * run, rise + wall_height),
                (0, step + wall_height)]
        for t0, t1 in ((hw, hw + 16), (-hw - 16, -hw)):
            out.detail.append(f.prism_t(prof, t0, t1, walls))
    return out


def switchback(base: Sequence[float], facing: str, width: float, rise: float, texture: TexSpec = "stone_block1",
               step: float = STEP_HEIGHT, run: float = STEP_DEPTH, turn: str = "left") -> Prefab:
    """Two flights joined by a half-landing that turns back 180 degrees.

    The first flight climbs half the ``rise`` along ``facing`` from ``base``;
    the landing is ``2 * width`` across and ``width`` deep; the second flight
    climbs back beside the first, on its ``turn`` side. Footprint:
    ``count / 2 * run + width`` along ``facing`` by ``2 * width`` across."""
    half = rise / 2
    n = int(round(half / step))
    if abs(n * step - half) > 1e-6:
        raise ValueError("half the rise must be a multiple of the step height")
    f = Frame(base, facing)
    side = 1 if turn == "left" else -1
    first = _stairs(tuple(base), facing, width, step, run, n, texture)
    land_s = n * run
    landing = f.box(land_s, land_s + width, -width / 2 if side > 0 else width / 2,
                    width * 1.5 if side > 0 else -width * 1.5, 0, half, texture)
    back = {"+x": "-x", "-x": "+x", "+y": "-y", "-y": "+y"}[facing]
    second_base = f.pt(land_s, side * width, half)
    second = _stairs(second_base, back, width, step, run, n, texture)
    # The second flight's steps stand on the landing height: raise them by building from z = half.
    return Prefab(world=first + [landing] + second)


def spiral_stairs(center: Sequence[float], z0: float, z1: float, radius: float = 96, post: float = 16,
                  per_turn: int = 16, start_deg: float = 0.0, ccw: bool = True, texture: TexSpec = "stone_block1",
                  post_texture: TexSpec | None = None, step: float = STEP_HEIGHT) -> Prefab:
    """A spiral stair round a central post (towers): pie-slice steps
    ``step`` thick, ``per_turn`` per revolution (headroom per turn =
    per_turn * step), from z0 up to z1. Step brushes are world brushes."""
    count = int(round((z1 - z0) / step))
    cx, cy = center[0], center[1]
    span = 360.0 / per_turn
    steps: list[Brush] = []
    for i in range(count):
        a0 = math.radians(start_deg + (i * span if ccw else -i * span))
        a1 = math.radians(start_deg + ((i + 1) * span if ccw else -(i + 1) * span))
        pts = [(cx + r * math.cos(a), cy + r * math.sin(a)) for r, a in ((post, a0), (radius, a0), (radius, a1), (post, a1))]
        pts = [(round(x), round(y)) for x, y in pts]
        if not ccw:
            pts = pts[::-1]
        top = z0 + (i + 1) * step
        lo = [(x, y, top - step) for x, y in pts]
        hi = [(x, y, top) for x, y in pts]
        steps.append(solid_between(lo, hi, texture))
    core = prism((cx, cy), post, 8, z0, z1 + 64, post_texture or texture)
    return Prefab(world=steps, detail=[core])


# ---------------------------------------------------------------------------
# Railings, low walls, parapets
# ---------------------------------------------------------------------------

def railing(a: Sequence[float], b: Sequence[float], height: float = COVER_CROUCH, post_every: float = 64,
            texture: TexSpec = "wood_beam1") -> Prefab:
    """Posts and a top rail from ``a`` to ``b`` (axis-aligned, z = the floor),
    plus a ``clip`` brush so players cannot slip through. Spells and sight
    pass between the posts."""
    f, length = segment_frame(a, b)
    det = [f.box(0, length, -3, 3, height - 6, height, texture)]
    n = max(1, int(length // post_every))
    for i in range(n + 1):
        s = min(length - 3, max(3, i * length / n))
        det.append(f.box(s - 3, s + 3, -3, 3, 0, height - 6, texture))
    clip = f.box(0, length, -4, 4, 0, height, "clip")
    return Prefab(world=[clip], detail=det)


def low_wall(a: Sequence[float], b: Sequence[float], height: float = COVER_CROUCH, thickness: float = 16,
             texture: str = "stone_block1", cap: str | None = None, structural: bool = False) -> Prefab:
    """A wall from ``a`` to ``b`` (axis-aligned, z = the floor) ``height``
    tall (40 crouch cover or 96 standing cover only), ``thickness`` centred
    on the line; ``cap`` textures its top."""
    check_cover_height(height)
    f, length = segment_frame(a, b)
    br = f.box(0, length, -thickness / 2, thickness / 2, 0, height, {"top": cap or texture, "all": texture})
    return Prefab(world=[br]) if structural else Prefab(detail=[br])


def parapet(a: Sequence[float], b: Sequence[float], thickness: float = 24, merlon: float = 48, crenel: float = 48,
            texture: str = "stone_block1", cap: str | None = None) -> Prefab:
    """A crenellated parapet from ``a`` to ``b``: a 40 wall (crouch cover)
    with 96 merlons (standing cover) every ``merlon + crenel`` units."""
    f, length = segment_frame(a, b)
    tex = {"top": cap or texture, "all": texture}
    ht = thickness / 2
    det = [f.box(0, length, -ht, ht, 0, COVER_CROUCH, tex)]
    s = 0.0
    while s + merlon <= length + 1e-6:
        det.append(f.box(s, s + merlon, -ht, ht, COVER_CROUCH, COVER_STAND, tex))
        s += merlon + crenel
    return Prefab(detail=det)


__all__ = ["arch", "arch_curve", "arch_rise", "arcade", "beams", "buttress", "column", "column_square",
           "door_frame", "low_wall", "parapet", "railing", "spiral_stairs", "stair_flight", "switchback",
           "vault_ribs", "window"]
