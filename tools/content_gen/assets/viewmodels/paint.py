"""The materials of the held objects, painted as a cel painter does: a flat tone, a drawn shadow, a hard light and pen
lines. Every painter takes the (u, v) grids of a rect and returns its picture; `Tone` holds the three values of a
material. The engine adds light and shadow (shaders/model.glsl), so nothing here is shaded softly."""

import math
from dataclasses import dataclass

import numpy as np

from .. import common as C, layout as L, modeltex as T
from ..characters.paint import band, edge, flat, mix, shade, stroke


@dataclass(frozen=True)
class Tone:
    """A material: its flat colour, its drawn shadow, its light and its pen line (derived unless given)."""
    base: tuple
    dark: tuple | None = None
    light: tuple | None = None
    pen: tuple | None = None

    def __post_init__(self):
        lift = tuple(min(255, int(c + (255 - c) * 0.38)) for c in self.base)
        for name, value in (("dark", shade(self.base, 0.66)), ("light", lift), ("pen", shade(self.base, 0.36))):
            if getattr(self, name) is None:
                object.__setattr__(self, name, value)


@dataclass(frozen=True)
class Gem:
    """A glowing stone: its deep, its middle and its brightest colour."""
    deep: tuple
    mid: tuple
    light: tuple


# Every material of the shared rects; an item's PALETTE overrides what differs.
PALETTE = {
    "sleeve": Tone((74, 62, 86)), "wrap": Tone((108, 74, 52)), "wood": Tone((112, 74, 48)),
    "metal": Tone((150, 152, 170)), "trim": Tone((222, 172, 78)),
    "crystal": Gem((84, 30, 160), (170, 96, 245), (244, 226, 255)),
    "glove": Tone((132, 92, 64)), "glove_trim": Tone((104, 64, 146)), "glove_metal": Tone((222, 176, 88)),
    "glove_gem": Gem((90, 36, 160), (190, 124, 255), (250, 236, 255)), "stitch": (236, 206, 150),
    "ink": (34, 20, 34), "ink_glow": (128, 86, 170), "dark": (30, 22, 34),
}


# ---- materials ----

def metal(u, v, tone: Tone, lines: bool = True):
    """Polished metal round a part: a broad light, a thin second one, a dark reflection of the ground; a pen line along
    both ends of the rect."""
    img = mix(flat(u, tone.base), tone.dark, edge(u, 0.60, 0.004) * edge(-u, -0.86, 0.004))
    img = mix(img, tone.light, edge(u, 0.20, 0.004) * edge(-u, -0.34, 0.004))
    img = mix(img, tone.light, edge(u, 0.385, 0.003) * edge(-u, -0.405, 0.003))
    img = mix(img, tone.light, 0.7 * edge(u, 0.915, 0.003) * edge(-u, -0.95, 0.003))
    if lines:
        img = mix(img, tone.pen, np.maximum(edge(-v, -0.03, 0.004), edge(v, 0.97, 0.004)))
    return img


def wood(rng, u, v, tone: Tone, grain: int = 9, knots: int = 3):
    """Wood along v: pen strokes of grain that part round the knots, a shadow down one side, a few lights."""
    img = mix(flat(u, tone.base), tone.dark, edge(u + 0.03 * np.sin(v * 21.0), 0.66, 0.006) * edge(-u, -0.97, 0.004))
    places = [(rng.uniform(0.15, 0.6), rng.uniform(0.1, 0.9)) for _ in range(knots)]
    push = np.zeros_like(u)
    for cu, cv in places:
        push += 0.05 * np.sign(u - cu) * np.exp(-((v - cv) / 0.045) ** 2 - ((u - cu) / 0.16) ** 2)
    x = u - push
    for k in range(grain):
        cu, cv, length = (k + rng.uniform(0.2, 0.8)) / grain, rng.uniform(0.0, 1.0), rng.uniform(0.15, 0.4)
        t = np.abs(((v - cv + 0.5) % 1.0) - 0.5) / length
        half = 0.010 * np.sqrt(np.clip(1.0 - t, 0.0, 1.0))
        wave = cu + 0.012 * np.sin(v * 30.0 + 9.0 * cu)
        img = mix(img, tone.pen if k % 3 else tone.light, 0.85 * edge(half - np.abs(x - wave), 0.0, 0.003))
    for cu, cv in places:
        r = np.hypot((u - cu) / 0.055, (v - cv) / 0.018)
        img = mix(img, tone.pen, edge(-np.abs(r - 0.85), -0.22, 0.05))
        img = mix(img, tone.dark, edge(-r, -0.6, 0.05))
    return img


def leather(u, v, tone: Tone, turns: float = 7.0, slant: float = 0.5):
    """A strip wound round a grip: every turn has a light upper edge and a pen line under it."""
    turn = (v * turns + slant * u) % 1.0
    img = mix(flat(u, tone.base), tone.dark, edge(turn, 0.62, 0.02))
    img = mix(img, tone.light, edge(turn, 0.10, 0.02) * edge(-turn, -0.24, 0.02))
    return mix(img, tone.pen, np.maximum(edge(turn, 0.93, 0.015), edge(-turn, -0.03, 0.015)))


def crystal(u, v, gem: Gem, facets: int = 6):
    """A cut stone: each facet flat in its own value, a bright core line, a glint near the top."""
    k = np.floor(u * facets)
    value = 0.34 + 0.30 * ((k * 0.618) % 1.0) + 0.42 * (1.0 - np.abs(v - 0.42) * 1.6)
    value = value - 0.28 * edge(v, 0.80 - 0.12 * ((k * 0.37) % 1.0), 0.004)
    ramp = np.where(value[..., None] < 0.5, C.rgb(gem.deep) + (C.rgb(gem.mid) - C.rgb(gem.deep)) *
                    np.clip(value * 2.0, 0, 1)[..., None],
                    C.rgb(gem.mid) + (C.rgb(gem.light) - C.rgb(gem.mid)) * np.clip(value * 2.0 - 1.0, 0, 1)[..., None])
    x = (u * facets) % 1.0
    img = mix(ramp.astype(np.float32), gem.light, 0.85 * edge(-np.minimum(x, 1.0 - x), -0.045, 0.012))
    return mix(img, (255, 255, 255), edge(0.09 - np.abs(x - 0.42) - 0.9 * np.abs(v - 0.30), 0.0, 0.01) * (k % 2 == 0))


def cloth(rng, u, v, tone: Tone, count: int = 6):
    """Cloth with fold shadows running along v."""
    img = flat(u, tone.base)
    for k in range(count):
        cu, bend, start = (k + rng.uniform(0.25, 0.75)) / count, rng.uniform(-0.5, 0.5), rng.uniform(0.0, 0.4)
        t = np.clip((v - start) / (1.0 - start), 0.0, 1.0)
        half = (0.02 + 0.10 * rng.uniform(0.4, 1.0) * t) / count * 1.6
        img = mix(img, tone.dark, edge(half - np.abs(u - cu - 0.05 * bend * t), 0.0, 0.003) * (v > start))
    return img


# ---- drawing on materials ----

def border(img, u, v, tone: Tone, width: float = 0.06, aspect: float = 1.0):
    """A raised rim round a rect: a light and a pen line inside it. aspect = rect width / height."""
    d = np.minimum(np.minimum(u, 1.0 - u), np.minimum(v, 1.0 - v) / aspect)
    img = mix(img, tone.light, edge(-d, -width, 0.004))
    return mix(img, tone.pen, edge(d, width, 0.004) * edge(-d, -width * 1.35, 0.004))


def depth(x, y, outline):
    """How far each point (x, y) lies inside a closed outline [(x, y), ...], negative outside: in inches when the texels
    of a sculpt.Sculpt.plate are given in its own plane. What is drawn at equal depths runs parallel to the contour: a
    ground edge, a rim, a pen line."""
    ring = np.asarray(outline, np.float64)
    far, inside = np.full(np.shape(x), 1e9), np.zeros(np.shape(x), bool)
    for (x0, y0), (x1, y1) in zip(ring, np.roll(ring, -1, axis=0)):
        dx, dy = x1 - x0, y1 - y0
        t = np.clip(((x - x0) * dx + (y - y0) * dy) / max(dx * dx + dy * dy, 1e-9), 0.0, 1.0)
        far = np.minimum(far, np.hypot(x - x0 - t * dx, y - y0 - t * dy))
        if y0 != y1:
            inside ^= ((y0 > y) != (y1 > y)) & (x < x0 + (y - y0) * dx / dy)
    return np.where(inside, far, -far)


def scroll(u, v, count: int = 2, width: float = 0.03):
    """A mask of vine scrolls that wind along v, `count` to the rect's length: engraving, inlay, embroidery."""
    out = np.zeros_like(u)
    for k in range(count):
        side = 1.0 if k % 2 == 0 else -1.0
        cv = (k + 0.5) / count
        turns = np.linspace(0.0, 1.0, 26)
        radius = 0.30 * (1.0 - turns) ** 0.8 + 0.03
        angle = math.pi * 0.5 + side * turns * 4.6 * math.pi / 2.0
        points = [(0.5 + side * 0.10 + r * math.cos(a), cv + r * math.sin(a) / count * 1.5) for r,
                  a in zip(radius, angle)]
        out = np.maximum(out, _line(u, v, points, [width * (1.0 - 0.55 * t) for t in turns]))
        leaf = [(0.5 - side * 0.12, cv - 0.18 / count), (0.5 - side * 0.33, cv - 0.02 / count)]
        out = np.maximum(out, _line(u, v, leaf, [width * 2.2, 0.004]))
    stem = [(0.5 + 0.16 * math.sin(t * count * math.pi), t) for t in np.linspace(0.0, 1.0, 8 * count + 1)]
    return np.maximum(out, _line(u, v, stem, [width * 0.8] * len(stem)))


def _line(u, v, points, widths):
    """characters.paint.stroke in rect shares instead of inches (the edge two samples soft)."""
    out = np.full(np.shape(u), 1e9)
    for (x0, y0), (x1, y1), w0, w1 in zip(points, points[1:], widths, widths[1:]):
        dx, dy = x1 - x0, y1 - y0
        t = np.clip(((u - x0) * dx + (v - y0) * dy) / max(dx * dx + dy * dy, 1e-9), 0.0, 1.0)
        out = np.minimum(out, np.hypot(u - x0 - t * dx, v - y0 - t * dy) - 0.5 * (w0 + (w1 - w0) * t))
    return edge(-out, 0.0, 0.005)


# Glyphs as strokes in a unit box, drawn by `runes`.
_GLYPHS = (((0.5, 0.0), (0.5, 1.0), None, (0.5, 0.15), (0.9, 0.45), None, (0.5, 0.5), (0.9, 0.8)),
           ((0.2, 1.0), (0.2, 0.0), (0.8, 0.5), (0.2, 0.5)),
           ((0.5, 0.0), (0.9, 0.5), (0.5, 1.0), (0.1, 0.5), (0.5, 0.0), None, (0.5, 0.35), (0.5, 0.65)),
           ((0.1, 0.0), (0.5, 0.4), (0.9, 0.0), None, (0.5, 0.4), (0.5, 1.0), None, (0.2, 0.75), (0.8, 0.75)),
           ((0.15, 0.1), (0.85, 0.1), (0.3, 0.55), (0.85, 0.95), (0.15, 0.95)),
           ((0.2, 0.0), (0.2, 1.0), None, (0.8, 0.0), (0.8, 1.0), None, (0.2, 0.3), (0.8, 0.65)))


def runes(rng, u, v, count: int, across: float = 0.5, width: float = 0.05, size=(0.5, 0.62)):
    """A mask of a column of glyphs down the rect, centred at u = across; size = their share of the column's width and
    of the pitch."""
    out = np.zeros_like(u)
    for k in range(count):
        glyph = _GLYPHS[int(rng.integers(0, len(_GLYPHS)))]
        x0, y0 = across - size[0] / 2.0, (k + 0.5 - size[1] / 2.0) / count
        run: list = []
        for p in (*glyph, None):
            if p is None:
                out = np.maximum(out, _line(u, v * count * size[0] / size[1], [(x, y * count * size[0] / size[1])
                                                                                for x, y in run], [width] * len(run)))
                run = []
            else:
                run.append((x0 + p[0] * size[0], y0 + p[1] * size[1] / count))
    return out


# ---- the shared rects ----

def paint_common(atlas, palette: dict, rng) -> None:
    """The materials every item shares, in its palette."""
    def put(name, img, spec=0.0, illum=0.0):
        atlas.put(name, img, spec=spec, illum=illum, detail=0.5)

    def uv(name):
        return T._uv(L.VSTAFF[name])
    u, v = uv("sleeve")
    sleeve = cloth(rng, u, v, palette["sleeve"])
    put("sleeve", mix(sleeve, palette["sleeve"].pen, edge(v, 0.80, 0.01)))    # in the shadow of the cuff
    u, v = uv("wrap")
    put("wrap", leather(u, v, palette["wrap"]))
    u, v = uv("wood")
    put("wood", wood(rng, u, v, palette["wood"]))
    for name in ("metal", "trim"):
        u, v = uv(name)
        put(name, metal(u, v, palette[name]), spec=0.6)
    u, v = uv("crystal")
    put("crystal", crystal(u, v, palette["crystal"]), illum=0.9)
    for name, colour, illum in (("cap_wood", palette["wood"].dark, 0.0), ("cap_metal", palette["metal"].dark, 0.0),
                                ("ink", palette["ink"], 0.0), ("ink_glow", palette["ink_glow"], 0.35),
                                ("glow", palette["crystal"].light, 1.0), ("dark", palette["dark"], 0.0)):
        put(name, flat(uv(name)[0], colour), illum=illum)


__all__ = ["PALETTE", "Gem", "Tone", "band", "border", "cloth", "crystal", "depth", "edge", "flat", "leather", "metal",
           "mix", "paint_common", "runes", "scroll", "shade", "stroke", "wood"]
