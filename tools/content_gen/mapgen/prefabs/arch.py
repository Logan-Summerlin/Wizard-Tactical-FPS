"""Architecture prefabs: arches, doorways, beams, vault ribs, stairs, railings and parapets. Positions are world
coordinates; `facing` is one of +x -x +y -y. Mouldings that stand out from a wall are ghosts, so players slide past
them."""

import math
from typing import Sequence

from ..brushes import box
from ..brushes import stairs as _stairs
from ..geometry import Brush, TexSpec
from .base import Frame, Prefab, segment_frame
from .metrics import COVER_CROUCH, COVER_STAND, STEP_DEPTH, STEP_HEIGHT


def arch_curve(width: float, kind: str = "round", segments: int = 8) -> list[tuple[float, float]]:
    """Points (t, rise) of an arch's intrados from one springer to the other, ``2 * segments`` slices, t from
    -width/2 to +width/2, integers. ``round``: a semicircle (rise = width / 2). ``flat``: a shallow arc that leaves
    nearly the whole height of a doorway free, so nobody hits their head in a jump."""
    half = width / 2.0
    if kind == "flat":
        rise = min(40.0, width / 5)
        radius = (half * half + rise * rise) / (2 * rise)
        return [(round(t), round(math.sqrt(radius * radius - t * t) - (radius - rise)))
                for t in (-half + width * i / (2 * segments) for i in range(2 * segments + 1))]
    radius = half if kind == "round" else 0.8 * width
    if kind not in ("round", "pointed"):
        raise ValueError(f"arch kind must be 'round', 'pointed' or 'flat', got '{kind}'")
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
    """Fill the top corners of a rectangular doorway so it reads as an arch. ``spring`` is the height (above the
    floor) where the curve starts, ``top`` the doorway's flat top; the apex must fit under it."""
    facing = "+y" if across == "x" else "+x"   # s = through the wall, t = across (to the left of +s)
    f = Frame(center, facing)
    sign = -1 if across == "x" else 1  # +y facing: t points to -x; flip so t follows +across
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


def beams(mins: Sequence[float], maxs: Sequence[float], across: str, spacing: float = 128, size: float = 16,
          depth: float = 24, texture: TexSpec = "wood_beam1", corbels: bool = True) -> Prefab:
    """Timber beams under a flat ceiling: ``mins..maxs`` is the room's air (floor to ceiling)."""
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
    """Segmental ribs under a flat ceiling, spanning the room along ``across``."""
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


def door_frame(center: Sequence[float], across: str, width: float, height: float, depth: float,
               texture: TexSpec = "stone_block1", trim: float = 12, protrude: float = 5) -> Prefab:
    """Jambs and a lintel around both faces of a doorway."""
    f = Frame(center, "+y" if across == "x" else "+x")
    hw, hd = width / 2, depth / 2
    out: list[Brush] = []
    for s0, s1 in ((hd, hd + protrude), (-hd - protrude, -hd)):
        out += [f.box(s0, s1, -hw - trim, -hw, 0, height + trim, texture),
                f.box(s0, s1, hw, hw + trim, 0, height + trim, texture),
                f.box(s0, s1, -hw, hw, height, height + trim, texture)]
    return Prefab(ghost=out)


def doorway(center: Sequence[float], across: str, width: float, height: float, depth: float, wall: str,
            trim: str, kind: str = "flat") -> Prefab:
    """The one doorway of a map: an arch over the opening in a frame."""
    spring = height - arch_rise(width, kind)
    return arch(center, across, width, spring, height, depth, kind, wall, trim) + \
        door_frame(center, across, width, height, depth, trim)


def stair_flight(base: Sequence[float], facing: str, width: float, rise: float, texture: TexSpec = "stone_block1",
                 step: float = STEP_HEIGHT, run: float = STEP_DEPTH, landing: float = 0, walls: TexSpec | None = None,
                 wall_height: float = COVER_CROUCH) -> Prefab:
    """A solid flight of ``rise / step`` steps climbing along ``facing`` from ``base``."""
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


def railing(a: Sequence[float], b: Sequence[float], texture: TexSpec, height: float = COVER_CROUCH,
            post_every: float = 128) -> Prefab:
    """A rail that keeps players on a walkway and hides nobody: posts and two bars from ``a`` to ``b`` (axis-aligned,
    z = the floor). Only a ``clip`` brush is solid; spells and sight pass."""
    f, length = segment_frame(a, b)
    out = [f.box(0, length, -3, 3, height - 5, height, texture), f.box(0, length, -2, 2, 16, 19, texture)]
    n = max(1, int(length // post_every))
    for i in range(n + 1):
        s = min(length - 4, max(4, i * length / n))
        out.append(f.box(s - 4, s + 4, -4, 4, 0, height - 5, texture))
    return Prefab(world=[f.box(0, length, -4, 4, 0, height, "clip")], ghost=out)


def parapet(a: Sequence[float], b: Sequence[float], thickness: float = 24, merlon: float = 48, crenel: float = 48,
            texture: str = "stone_block1", cap: str | None = None) -> Prefab:
    """A crenellated parapet from ``a`` to ``b``: a 40 wall (crouch cover) with 96 merlons."""
    f, length = segment_frame(a, b)
    tex = {"top": cap or texture, "all": texture}
    ht = thickness / 2
    det = [f.box(0, length, -ht, ht, 0, COVER_CROUCH, tex)]
    s = 0.0
    while s + merlon <= length + 1e-6:
        det.append(f.box(s, s + merlon, -ht, ht, COVER_CROUCH, COVER_STAND, tex))
        s += merlon + crenel
    return Prefab(detail=det)
