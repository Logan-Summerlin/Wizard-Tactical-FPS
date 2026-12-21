"""Plan-view (top-down) PNG previews of generated maps, for layout review.

Not part of the compile pipeline: ``build_maps.py --preview DIR`` writes one
image per map so a designer can check proportions, routes and entity
placement without opening TrenchBroom.

Colours: air boxes are shaded by floor height (darker = lower, blue tint =
open sky), brushes are outlined (world grey, brush entities by class), point
entities are dots (spawns orange/blue, lights yellow, other entities white).
:func:`render_annotated` (tools/ci/map_report.py) adds sites, buy zones,
lights in their colour, bot hints, a coordinate grid and the screenshot
viewpoints.
"""

from __future__ import annotations

import math
from pathlib import Path
from typing import Iterable, Sequence

from .mapfile import Entity, MapFile
from .negspace import AirBox

_ENTITY_COLOURS = {
    "info_player_covenant": (255, 140, 40),
    "info_player_warden": (70, 140, 255),
    "info_player_start": (80, 255, 80),
    "info_target_dummy": (255, 80, 200),
    "light": (255, 230, 90),
}
_BRUSH_COLOURS = {
    "worldspawn": (150, 150, 150),
    "func_detail": (170, 120, 70),
    "func_nexus": (255, 60, 60),
    "func_buyzone": (60, 200, 60),
    "func_ladder": (255, 255, 0),
    "func_ivy": (0, 255, 0),
    "func_door": (0, 255, 255),
    "func_plat": (0, 200, 255),
    "func_wall": (200, 200, 255),
    "trigger_teleport": (255, 0, 255),
}


def render_plan(m: MapFile, path: Path, air: Iterable[AirBox] = (), scale: float = 0.2,
                margin: int = 16) -> None:
    drawn = _draw_plan(m, air, scale, margin)
    if drawn is None:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    drawn[0].save(path)


def _draw_plan(m: MapFile, air: Iterable[AirBox], scale: float, margin: int):
    """The plan image, its ImageDraw and the world -> pixel function."""
    from PIL import Image, ImageDraw  # optional dependency, only for previews

    ents = m.all_entities()
    xs: list[float] = []
    ys: list[float] = []
    for e in ents:
        for b in e.brushes:
            xs += [b.mins[0], b.maxs[0]]
            ys += [b.mins[1], b.maxs[1]]
    if not xs:
        return None
    x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
    w = int((x1 - x0) * scale) + 2 * margin
    h = int((y1 - y0) * scale) + 2 * margin
    img = Image.new("RGB", (w, h), (20, 20, 24))
    d = ImageDraw.Draw(img)

    def px(x: float, y: float) -> tuple[float, float]:
        # +Y is up in the image (north at the top).
        return margin + (x - x0) * scale, h - margin - (y - y0) * scale

    air = sorted(air, key=lambda a: a.mins[2])
    zmin = min((a.mins[2] for a in air), default=0.0)
    zmax = max((a.mins[2] for a in air), default=1.0)
    for a in air:
        t = 0.0 if zmax == zmin else (a.mins[2] - zmin) / (zmax - zmin)
        base = int(60 + 120 * t)
        col = (base, base, min(255, base + 60)) if a.sky else (base, base, base)
        p0, p1 = px(a.mins[0], a.maxs[1]), px(a.maxs[0], a.mins[1])
        d.rectangle([p0, p1], fill=col)
    for a in air:
        cx, cy = px((a.mins[0] + a.maxs[0]) / 2, (a.mins[1] + a.maxs[1]) / 2)
        d.text((cx - 3 * len(a.name), cy - 5), a.name, fill=(255, 255, 255))
    for e in ents:
        col = _BRUSH_COLOURS.get(e.classname, (220, 220, 220))
        for b in e.brushes:
            if e.classname == "worldspawn" and air:
                continue  # structural solid is implied by the air boxes
            p0, p1 = px(b.mins[0], b.maxs[1]), px(b.maxs[0], b.mins[1])
            d.rectangle([p0, p1], outline=col)
    for e in ents:
        if e.brushes or "origin" not in e.keys:
            continue
        x, y, _ = (float(v) for v in e.keys["origin"].split())
        cx, cy = px(x, y)
        col = _ENTITY_COLOURS.get(e.classname, (255, 255, 255))
        r = 3 if e.classname == "light" else 4
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=col)
    return img, d, px


#: info_nav_hint kinds: (letter, colour) on the annotated plan.
_HINT_MARKS = {0: ("H", (90, 230, 90)), 1: ("S", (255, 90, 90)), 2: ("C", (255, 210, 60)), 3: ("P", (255, 120, 255)),
               4: ("R", (90, 200, 255)), 5: ("J", (200, 200, 200)), 6: ("J", (200, 200, 200)),
               7: ("X", (160, 160, 160))}


def render_annotated(m: MapFile, path: Path, air: Iterable[AirBox] = (),
                     views: Iterable[tuple[str, Sequence[float], float]] = (), scale: float = 0.2,
                     margin: int = 24) -> None:
    """The plan view for map_report.py: rooms and brushes as render_plan,
    plus sites and buy zones (filled outlines and labels), lights in their
    own colour, bot hints as letters (H hold, S sniper, C choke, P plant,
    R retake, J jump link), spawns, a 512-unit grid with coordinates, and
    the numbered screenshot viewpoints with their view direction."""
    drawn = _draw_plan(m, air, scale, margin)
    if drawn is None:
        return
    img, d, px = drawn
    w, h = img.size
    for gx in range(-8192, 8193, 512):
        p = px(gx, 0)[0]
        if 0 <= p < w:
            d.line([(p, 0), (p, h)], fill=(60, 60, 70))
            d.text((p + 2, 2), str(gx), fill=(150, 150, 160))
    for gy in range(-8192, 8193, 512):
        p = px(0, gy)[1]
        if 0 <= p < h:
            d.line([(0, p), (w, p)], fill=(60, 60, 70))
            d.text((2, p + 2), str(gy), fill=(150, 150, 160))
    for e in m.entities:
        if e.classname in ("func_nexus", "func_buyzone") and e.brushes:
            b = e.brushes[0]
            p0, p1 = px(b.mins[0], b.maxs[1]), px(b.maxs[0], b.mins[1])
            col = (255, 60, 60) if e.classname == "func_nexus" else (60, 220, 60)
            d.rectangle([p0, p1], outline=col, width=3)
            label = f"NEXUS {e.keys.get('site', 'A')}" if e.classname == "func_nexus" else \
                {"1": "COVENANT BUY", "2": "WARDEN BUY"}.get(e.keys.get("team", "0"), "BUY")
            d.text((p0[0] + 4, p0[1] + 4), label, fill=col)
    for e in m.entities:
        if e.brushes or "origin" not in e.keys:
            continue
        x, y, _ = (float(v) for v in e.keys["origin"].split())
        cx, cy = px(x, y)
        if e.classname in ("light", "light_spot"):
            col = tuple(int(c) for c in e.keys.get("_color", "255 255 255").split()[:3])
            d.ellipse([cx - 4, cy - 4, cx + 4, cy + 4], fill=col, outline=(0, 0, 0))
        elif e.classname == "info_nav_hint":
            letter, col = _HINT_MARKS.get(int(e.keys.get("hint", 0)), ("?", (255, 255, 255)))
            d.rectangle([cx - 5, cy - 6, cx + 5, cy + 6], fill=(0, 0, 0))
            d.text((cx - 3, cy - 6), letter, fill=col)
    for i, (label, pos, yaw) in enumerate(views):
        cx, cy = px(pos[0], pos[1])
        a = math.radians(yaw)
        d.line([(cx, cy), (cx + 22 * math.cos(a), cy - 22 * math.sin(a))], fill=(255, 255, 255), width=2)
        d.ellipse([cx - 6, cy - 6, cx + 6, cy + 6], outline=(255, 255, 255), width=2)
        d.text((cx + 8, cy + 4), f"{i + 1} {label}", fill=(255, 255, 255))
    path.parent.mkdir(parents=True, exist_ok=True)
    img.save(path)


def entity_summary(ents: Iterable[Entity]) -> dict[str, int]:
    out: dict[str, int] = {}
    for e in ents:
        out[e.classname] = out.get(e.classname, 0) + 1
    return dict(sorted(out.items()))
