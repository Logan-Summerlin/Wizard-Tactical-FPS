"""Atlas layout and painters of the roster characters: flat colours, hard-edged shadows, large painted eyes. A 1024 x
1024 albedo and a multipurpose map of the same size (R glint, G self-illumination, B team-colour mask, A where the cel
shadow falls: 0.5 = as lit, less = in shadow sooner, more = lit longer), painted at 2x and downsampled."""

import math
from dataclasses import dataclass

import numpy as np

from .. import common as C, modeltex as T

S = T.S
SIZE = 1024
_UNIT = 2    # texels of the atlas per unit of the table below
_LAYOUT = {
    "face":     (0, 0, 256, 256),      # front of the head, 100 degrees to either side; her left is image right
    "hair":     (256, 0, 128, 256),    # strands run down: roots at the top, tips at the bottom
    "scalp":    (384, 0, 64, 64),      # back of the skull, under the hair
    "skin":     (448, 0, 64, 64),      # plain skin: neck, end caps
    "hand":     (384, 64, 64, 64),     # the glove: cuff at the top, back of the hand, fingers (glove.py)
    "foot":     (448, 64, 64, 64),     # heel at the top, toes at the bottom; u = 0.5 on top of the foot
    "arm":      (384, 128, 64, 128),   # shoulder at the top, wrist at the bottom; u = 0.5 at the front
    "leg":      (448, 128, 64, 128),   # hip at the top, ankle at the bottom; u = 0.5 at the front
    "torso":    (0, 256, 128, 128),    # neck at the top, hips at the bottom; u = 0.5 at the front
    "skirt":    (128, 256, 192, 128),  # waist at the top, hem at the bottom; u = 0.25 at the front, 0.75 at the back
    "cloak":    (320, 256, 96, 128),   # shoulders at the top
    "sleeve":   (416, 256, 96, 128),
    "headgear": (0, 384, 128, 96),
    "brim":     (128, 384, 96, 96),
    "extra_a":  (224, 384, 96, 96),    # extra_*: whatever the character needs
    "extra_b":  (320, 384, 96, 96),
    "extra_c":  (416, 384, 96, 96),
}
RECTS = {name: tuple(_UNIT * n for n in rect) for name, rect in _LAYOUT.items()}
SWATCH_Y, SWATCH_PX, SWATCH_COLUMNS, SWATCH_ROWS = 960, 32, 32, 2
TEAM_GREY = T.TEAM_GREY  # the albedo under the team mask: the team colour multiplies it


@dataclass(frozen=True)
class Scheme:
    """The colours of one side. Shadow tones are the cel shadows of the cloth."""
    side: str
    team: tuple                       # the game's team colour (linear multiplier, 0..1)
    cloth: tuple                      # the main cloth
    cloth_shade: tuple
    cloth_light: tuple
    second: tuple  # second cloth: linings, underskirts, sleeves
    second_shade: tuple
    trim: tuple  # trim and metal: Warden gold, Covenant dark red
    trim_shade: tuple
    metal: tuple  # plate, buckles, settings
    metal_shade: tuple
    outline: tuple                    # the outline shell round the outfit: clothes, hats, capes, boots, ornaments
    outline_glow: float               # its self-illumination (1 = the same colour in any light)
    ink: tuple                        # the outline round skin and hair (face, neck, hands): plain ink, no glow


WARDENS = Scheme(
    side="wardens", team=(0.55, 0.78, 0.98),
    cloth=(240, 238, 232), cloth_shade=(196, 200, 222), cloth_light=(252, 252, 248),
    second=(206, 226, 248), second_shade=(160, 182, 222),
    trim=(236, 196, 96), trim_shade=(186, 140, 66),
    metal=(232, 234, 240), metal_shade=(168, 176, 204),
    outline=(28, 46, 118), outline_glow=1.0, ink=(22, 34, 92),
)
COVENANT = Scheme(
    side="covenant", team=(0.60, 0.08, 0.10),
    cloth=(44, 40, 48), cloth_shade=(28, 26, 34), cloth_light=(70, 64, 76),
    second=(34, 40, 78), second_shade=(24, 28, 56),
    trim=(128, 26, 36), trim_shade=(86, 18, 30),
    metal=(96, 92, 104), metal_shade=(56, 54, 64),
    outline=(170, 22, 32), outline_glow=0.55, ink=(70, 16, 24),
)
NEUTRAL = Scheme(  # what fights for neither side by itself: a raised skeleton, a training dummy
    side="none", team=(1.0, 1.0, 1.0),
    cloth=(150, 138, 120), cloth_shade=(112, 100, 92), cloth_light=(190, 178, 154),
    second=(116, 96, 82), second_shade=(84, 70, 66),
    trim=(170, 120, 62), trim_shade=(124, 84, 50),
    metal=(150, 150, 156), metal_shade=(104, 104, 116),
    outline=(44, 34, 46), outline_glow=0.0, ink=(44, 34, 46),
)
SCHEMES = {"wardens": WARDENS, "covenant": COVENANT, "none": NEUTRAL}


# The face rect in inches on the head: X to her left along the surface, Y up from the eye line.
FACE_ARC = 15.4  # width of the rect (200 degrees around the head)
FACE_TOP, FACE_CHIN, FACE_EYES = 72.6, 62.3, 66.3   # heights of the crown, the chin and the eye line
FACE_HEIGHT = FACE_TOP - FACE_CHIN


@dataclass(frozen=True)
class Swatch:
    """A flat colour of the atlas for small parts (a ribbon, a gem, a horn)."""
    colour: tuple
    spec: float = 0.03
    illum: float = 0.0                # 1 = glows in the dark
    team: bool = False                # True: drawn in the team colour (the colour given is ignored)


def swatch_rects(names) -> dict:
    names = list(names)
    if len(names) > SWATCH_COLUMNS * SWATCH_ROWS:
        raise ValueError(f"{len(names)} swatches (the atlas holds {SWATCH_COLUMNS * SWATCH_ROWS})")
    return {n: ((i % SWATCH_COLUMNS) * SWATCH_PX, SWATCH_Y + (i // SWATCH_COLUMNS) * SWATCH_PX, SWATCH_PX, SWATCH_PX)
            for i, n in enumerate(names)}


def band(x, lo, hi):
    return ((x >= lo) & (x < hi)).astype(np.float32)


def disc(u, v, cu, cv, ru, rv=None):
    return ((((u - cu) / ru) ** 2 + ((v - cv) / (rv or ru)) ** 2) < 1.0).astype(np.float32)


def segment(u, v, a, b, width, aspect=1.0):
    """A line from a to b ((u, v) pairs), `width` thick in u units; aspect = rect width / height."""
    ax, ay = a
    bx, by = b
    px, py = (u - ax), (v - ay) / aspect
    dx, dy = (bx - ax), (by - ay) / aspect
    t = np.clip((px * dx + py * dy) / max(dx * dx + dy * dy, 1e-9), 0.0, 1.0)
    return (np.hypot(px - t * dx, py - t * dy) < width * 0.5).astype(np.float32)


def stripes(x, count, duty=0.5):
    return (((x * count) % 1.0) < duty).astype(np.float32)


def zigzag(u, v, count, top, depth):
    """Below a zigzag line: 1 where v is under the teeth (a pointed hem or a row of fangs)."""
    tooth = np.abs(((u * count) % 1.0) - 0.5) * 2.0
    return (v > top + depth * tooth).astype(np.float32)


def scallop(u, v, count, top, depth):
    """Like zigzag, with round lobes."""
    x = ((u * count) % 1.0) - 0.5
    return (v > top + depth * np.sqrt(np.clip(1.0 - (2.0 * x) ** 2, 0.0, 1.0))).astype(np.float32)


def star(u, v, cu, cv, r, aspect=1.0, points=4):
    """A star with thin points (a sparkle); aspect = rect width / height."""
    x, y = (u - cu) / r, (v - cv) / (r * aspect)
    a = np.arctan2(y, x)
    reach = 0.28 + 0.72 * np.abs(np.cos(a * points / 2.0)) ** 6
    return (np.hypot(x, y) < reach).astype(np.float32)


def scatter(rng, u, v, count, size, aspect=1.0, shape=star, margin=0.08):
    """`count` shapes at random places of the rect."""
    out = np.zeros_like(u)
    for _ in range(count):
        cu, cv = rng.uniform(margin, 1.0 - margin, 2)
        out = np.maximum(out, shape(u, v, cu, cv, size * rng.uniform(0.6, 1.2), aspect))
    return out


def folds(rng, u, v, count, depth=0.75, wobble=0.25):
    """Fold shadows that open toward the bottom of a rect (a skirt, a cloak): each a brush stroke that starts as a
    line, swells and bends a little, with a thin pen line beside every other one."""
    out = np.zeros_like(u)
    top = 1.0 - depth
    for k in range(count):
        a, b, c = rng.uniform(0.0, 1.0, 3)
        start = top + 0.22 * depth * a
        t = np.clip((v - start) / max(1.0 - start, 1e-6), 0.0, 1.0)
        centre = (k + 0.5 + wobble * (b - 0.5)) / count + 0.10 / count * np.sin(3.0 * t + 6.0 * c)
        half = (0.10 + 0.14 * c) / count * t ** 0.65
        out = np.maximum(out, edge(half - np.abs(u - centre), 0.0, 0.0022) * (v > start))
        if k % 2:
            line = (0.0011 + 0.0022 * np.sin(math.pi * np.clip(t * 1.4, 0.0, 1.0))) * (t < 0.71)
            out = np.maximum(out, 0.8 * edge(line - np.abs(u - centre + 0.27 / count), 0.0, 0.0016) * (v > start))
    return out


def flat(u, colour):
    """An image of one colour, shaped like the rect of u."""
    return np.broadcast_to(C.rgb(colour), u.shape + (3,)).astype(np.float32).copy()


def mix(image, colour, mask):
    """image with `colour` (a colour or an image) where mask is 1."""
    c = C.rgb(colour) if isinstance(colour, (tuple, list, str)) else colour
    return image + (c - image) * np.asarray(mask, np.float32)[..., None]


def steps(x, colours):
    """A banded gradient: x in 0..1 picks one of `colours` (no blending: cel shading)."""
    idx = np.clip((np.asarray(x) * len(colours)).astype(int), 0, len(colours) - 1)
    return np.stack([C.rgb(c) for c in colours])[idx]


def shade(colour, factor=0.72, toward=(60, 40, 80)):
    """The shadow tone of a colour: darker and a little toward violet, as cel shadows are."""
    c = np.asarray(colour, np.float64)
    return tuple(int(round(x)) for x in (c * factor + np.asarray(toward) * (1.0 - factor) * 0.35))


class Canvas(T._Atlas):
    """The atlas being painted. put(name, image, spec, illum, team, detail) paints a rect and its masks."""

    def __init__(self, swatches: dict):
        self.swatch_rects = swatch_rects(swatches)
        clash = set(self.swatch_rects) & set(RECTS)
        if clash:
            raise ValueError(f"swatch names {sorted(clash)} are rect names")
        super().__init__(SIZE, {**RECTS, **self.swatch_rects})
        self.body = np.zeros(self.mp.shape[:2], np.float32)  # 1 = skin, hair or eyes (not outfit)
        for name, sw in swatches.items():
            sw = sw if isinstance(sw, Swatch) else Swatch(sw)
            u, _ = self.uv(name)
            self.put(name, flat(u, TEAM_GREY if sw.team else sw.colour), spec=sw.spec, illum=sw.illum,
                     team=1.0 if sw.team else 0.0)

    def uv(self, name):
        """(u, v) of every texel of a rect."""
        return T._uv(self.rects[name])

    def aspect(self, name) -> float:
        _, _, w, h = self.rects[name]
        return w / h

    def put(self, name, layer, spec=0.03, illum=0.0, team=0.0, detail=0.5, body=False):
        """Paints a rect. body=True marks it as skin, hair or eyes: the value rule."""
        super().put(name, layer, spec, illum, team, detail)
        self.set_body(name, 1.0 if body else 0.0)

    def set_body(self, name, mask) -> None:
        """Marks part of a rect as skin, hair or eyes (1) or outfit (0)."""
        ys, xs = T._region(self.rects[name])
        self.body[ys, xs] = np.broadcast_to(np.asarray(mask, np.float32), self.body[ys, xs].shape)

    def px(self, name) -> np.ndarray:
        ys, xs = T._region(self.rects[name])
        return self.img[ys, xs]

    def set_team(self, name, mask, keep_shading=True):
        """Marks part of a rect as team colour: the albedo there becomes the team grey."""
        img, m = self.px(name), np.asarray(mask, np.float32)
        lum = C.luminance(img)
        ref = float(lum[m > 0.5].max()) if (m > 0.5).any() else 1.0
        tone = np.clip(lum / max(ref, 1e-6), 0.45, 1.0) if keep_shading else np.ones_like(lum)
        img[...] = mix(img, C.rgb(TEAM_GREY) * tone[..., None], m)
        self.masks(name)[..., 2] = np.maximum(self.masks(name)[..., 2], m)

    def set_glow(self, name, mask, amount=1.0):
        self.masks(name)[..., 1] = np.maximum(self.masks(name)[..., 1], np.asarray(mask, np.float32) * amount)

    def set_spec(self, name, mask, amount=0.6):
        self.masks(name)[..., 0] = np.maximum(self.masks(name)[..., 0], np.asarray(mask, np.float32) * amount)

    def team_share(self, uvs: np.ndarray) -> np.ndarray:
        """Team mask (0..1) at atlas UVs."""
        x = np.clip((uvs[:, 0] * SIZE * S).astype(int), 0, SIZE * S - 1)
        y = np.clip((uvs[:, 1] * SIZE * S).astype(int), 0, SIZE * S - 1)
        return self.mp[y, x, 2]


def paint_skin(canvas: Canvas, skin, skin_shade) -> None:
    """The plain skin rects: 'skin' and bare 'arm' and 'leg' (paint over them for sleeves, stockings and boots).
    Hands are never bare: glove.paint paints 'hand'."""
    for name in ("skin", "arm", "leg"):
        u, v = canvas.uv(name)
        img = flat(u, skin)
        if name in ("arm", "leg"):
            img = mix(img, skin_shade, band(np.abs(u - 0.5), 0.36, 0.5))  # the back of the limb in shadow
        canvas.put(name, img, spec=0.04, body=True)


def paint_bands(canvas: Canvas, name: str, bands, base=None) -> None:
    """Horizontal bands over a limb rect: [(v0, v1, colour)], top to bottom (a glove, a stocking, a boot with a
    cuff). `base` repaints the whole rect first."""
    u, v = canvas.uv(name)
    img = canvas.px(name) if base is None else flat(u, base)
    clothed = np.zeros_like(u) if base is None else np.ones_like(u)
    for v0, v1, colour in bands:
        img = mix(img, colour, band(v, v0, v1))
        clothed = np.maximum(clothed, band(v, v0, v1))
    canvas.px(name)[...] = img
    ys, xs = T._region(canvas.rects[name])
    canvas.body[ys, xs] *= 1.0 - clothed


def paint_hair(canvas: Canvas, base, dark, light, name: str = "hair", ring=0.2, tips=None, tips_at=0.62, rng=None,
               lines=7) -> None:
    """Anime hair for strands (u runs round a strand, 0.5 on its outside; v from root to tip): a flat base, its flanks
    in the shadow tone, a few pen lines along it and a broken band of light at v = `ring` (0 = none). tips = (colour,
    ...) dyes the ends from v = tips_at down, each colour nearer the tip. Also fills 'scalp' when painting 'hair'."""
    rng = rng or C.rng_for("characters/hair")
    u, v = canvas.uv(name)
    across = np.abs(u - 0.5)
    img = mix(flat(u, base), dark, edge(across, 0.335 + 0.02 * np.sin(v * 9.0), 0.012))
    if ring > 0.0:
        tooth = np.abs(((u * 7.0 + 0.25) % 1.0) - 0.5) * 2.0
        high = np.abs(v - ring - 0.012 * np.sin(u * 17.0)) - 0.034 * (0.25 + 0.75 * (1.0 - tooth) ** 0.7)
        gleam = edge(-high, 0.0, 0.003) * edge(-across, -0.33, 0.01)
        img = mix(img, light, gleam)
        low = np.abs(v - ring - 0.075) - 0.008 * (1.0 - tooth)
        img = mix(img, light, 0.8 * edge(-low, 0.0, 0.002) * (tooth < 0.7) * edge(-across, -0.28, 0.01))
    for k, colour in enumerate(tips or ()):
        start = tips_at + (1.0 - tips_at) * k / len(tips)
        tooth = np.abs(((u * 6.0 + 0.3 * k) % 1.0) - 0.5) * 2.0
        img = mix(img, colour, edge(v, start + 0.09 * tooth, 0.004))
        img = mix(img, shade(colour, 0.78), edge(v, start + 0.09 * tooth, 0.004) * edge(across, 0.335, 0.012))
    pen = shade(dark, 0.82)
    for _ in range(lines):
        cu, top, length = rng.uniform(0.22, 0.78), rng.uniform(0.02, 0.6), rng.uniform(0.12, 0.35)
        t = (v - top) / length
        half = 0.011 * np.sqrt(np.clip(4.0 * t * (1.0 - t), 0.0, 1.0))
        img = mix(img, pen if tips is None else shade(dark, 0.9),
                  0.8 * edge(half - np.abs(u - cu - 0.03 * t), 0.0, 0.004)
                  * (v < tips_at if tips else 1.0))
    canvas.put(name, img, spec=0.03, body=True)
    if name == "hair":
        us, _ = canvas.uv("scalp")
        canvas.put("scalp", flat(us, dark), spec=0.03, body=True)


def edge(x, at, soft):
    """0 below `at`, 1 above it, over a width of about 2 * soft."""
    return np.clip((x - at) / (2.0 * soft) + 0.5, 0.0, 1.0).astype(np.float32)


def line(x, at, half, soft=0.003):
    """1 where x lies within `half` of `at`, with a soft edge: a pen line, a stripe, a piping."""
    return edge(half - np.abs(x - at), 0.0, soft)


# name: (upper lid height, upper lid squareness, lower lid depth, slant of the outer corner (+ = up),
#        height at which the lid cuts the eye off (9 = never))
EYE_SHAPES = {
    "round":  (1.06, 2.3, 0.92, 0.02, 9.0),
    "sharp":  (0.86, 2.7, 0.70, 0.17, 9.0),
    "cat":    (0.94, 2.4, 0.76, 0.24, 9.0),
    "droopy": (1.00, 2.3, 0.86, -0.15, 9.0),
    "sleepy": (1.00, 2.4, 0.84, -0.05, 0.58),
    "gentle": (0.98, 2.1, 0.80, -0.06, 9.0),
}
BROWS = {"soft": 0.0, "stern": -0.26, "worried": 0.24, "raised": 0.08, "flat": 0.0}  # tilt of the inner end


@dataclass(frozen=True)
class Face:
    """An anime face. Sizes are relative (1 = the kit's default); colours are (r, g, b)."""
    skin: tuple = (255, 226, 204)
    skin_shade: tuple = (236, 184, 168)
    hair: tuple = (60, 44, 70)  # the hairline, the temples and the brows
    iris: tuple = (90, 150, 230)
    iris_dark: tuple | None = None        # top of the iris (default: a dark tone of iris)
    iris_light: tuple | None = None       # crescent at the bottom (default: a light tone of iris)
    eye_shape: str = "round"              # EYE_SHAPES
    eye_size: float = 1.0
    eye_gap: float = 1.0                  # distance between the eyes
    eye_height: float = 0.0               # inches up from the default eye line
    pupil: str = "round"                  # round | slit | star | ring | none
    lash: tuple = (44, 30, 40)
    lash_weight: float = 1.0
    eyeshadow: tuple | None = None        # a colour on the upper lid
    brow: str = "soft"                    # BROWS
    brow_colour: tuple | None = None
    mouth: str = "smile"  # MOUTHS
    lip: tuple = (196, 96, 104)
    blush: float = 0.6  # 0 = none
    blush_colour: tuple = (255, 150, 150)
    hairline: float = 4.1                 # inches above the eye line in the middle of the forehead
    marks: tuple = ()                     # mole_l mole_r tear_l tear_r freckles scar_l scar_r stripes fangs sigil


FACE_PX = SIZE * S / 2.0 / FACE_ARC    # samples per inch across the face rect


def _cover(distance):
    """Coverage of a shape from its signed distance in inches (negative inside): an edge one sample soft."""
    return np.clip(0.5 - distance * FACE_PX, 0.0, 1.0).astype(np.float32)


def _ellipse(x, y, cx, cy, rx, ry, turn=0.0):
    a = math.radians(turn)
    dx, dy = (x - cx) * math.cos(a) + (y - cy) * math.sin(a), (y - cy) * math.cos(a) - (x - cx) * math.sin(a)
    return _cover((np.hypot(dx / rx, dy / ry) - 1.0) * min(rx, ry))


def stroke(x, y, points, widths):
    """A brush stroke through points, its width (inches) given at each of them."""
    out = np.full(np.shape(x), 1e9)
    for (x0, y0), (x1, y1), w0, w1 in zip(points, points[1:], widths, widths[1:]):
        dx, dy = x1 - x0, y1 - y0
        t = np.clip(((x - x0) * dx + (y - y0) * dy) / max(dx * dx + dy * dy, 1e-9), 0.0, 1.0)
        out = np.minimum(out, np.hypot(x - x0 - t * dx, y - y0 - t * dy) - 0.5 * (w0 + (w1 - w0) * t))
    return _cover(out)


def _lids(ex, f: Face):
    """The upper and the lower lid over ex (-1 inner .. 1 outer corner), in half eye heights."""
    lid_h, square, low, slant, cut = EYE_SHAPES[f.eye_shape]
    peak = ex + 0.16 * (1.0 - np.clip(ex, -1.0, 1.0) ** 2)  # the lid is highest a little toward the nose
    span = np.clip(1.0 - np.abs(peak) ** square, 0.0, 1.0) ** (1.0 / square)
    upper = np.minimum(lid_h * span, cut + 0.1 * ex) + slant * ex
    lower = -low * np.clip(1.0 - np.abs(ex) ** 2.4, 0.0, 1.0) ** 0.7 + 0.5 * slant * ex
    return upper, lower


def _paint_eye(img, X, Y, side: float, f: Face, dark, light):
    """One eye: white, iris (dark under the lid, bright below), pupil, glints, lashes, crease. Returns the image and
    what of it glows."""
    hw, hh = 1.2 * f.eye_size, 1.16 * f.eye_size
    ex, ey = (X - side * 2.12 * f.eye_gap) / hw * side, (Y - f.eye_height) / hh
    upper, lower = _lids(ex, f)
    inside = _cover(np.maximum(np.maximum((ey - upper) * hh, (lower - ey) * hh), (np.abs(ex) - 1.0) * hw))
    if f.eyeshadow:
        lid = np.exp(-np.clip(ey - upper, 0.0, None) / 0.22) * _cover((np.abs(ex) - 1.1) * hw) * (ey > upper - 0.1)
        img = mix(img, f.eyeshadow, 0.85 * lid)
    img = mix(img, (252, 251, 255), inside)
    img = mix(img, (196, 198, 228), inside * _cover((upper - 0.34 - ey) * hh))
    # the iris: tall, held by both lids; the same light falls into both eyes, so its glints do not mirror
    ix, iy = ex + 0.05, ey - 0.02
    px, wide = ix * side, 0.62
    iris = inside * _ellipse(ix, iy, 0.0, 0.0, wide, 1.0)
    tone = np.clip(0.62 - 0.62 * iy, 0.0, 1.0)
    fill = np.where(tone[..., None] < 0.5, C.rgb(dark) + (C.rgb(f.iris) - C.rgb(dark)) * (tone * 2.0)[..., None],
                    C.rgb(f.iris) + (C.rgb(light) - C.rgb(f.iris)) * (tone * 2.0 - 1.0)[..., None])
    img = mix(img, fill, iris)
    angle, r = np.arctan2(iy, ix / wide), np.hypot(ix / wide, iy)
    rays = (np.cos(angle * 14.0) > 0.45) & (r > 0.52) & (r < 0.86) & (iy < 0.1)
    img = mix(img, light, 0.38 * iris * rays)
    img = mix(img, dark, iris * (1.0 - _ellipse(ix, iy, 0.0, 0.0, wide - 0.085, 0.89)))
    deep = shade(dark, 0.42, (10, 0, 30))
    img = mix(img, deep, 0.62 * iris * _cover((0.42 - iy + 0.12 * ix * ix) * hh))
    if f.pupil != "none":
        img = mix(img, deep, iris * _pupil(ix, iy, f.pupil))
    img = mix(img, light, iris * _ellipse(ix, iy, 0.0, -0.62, 0.33, 0.17))
    glints = np.maximum(_ellipse(px, iy, -0.24, 0.40, 0.19, 0.27, 18.0), _ellipse(px, iy, 0.27, -0.36, 0.10, 0.13))
    glints = inside * np.maximum(glints, _ellipse(px, iy, -0.02, 0.10, 0.05, 0.06))
    img = mix(img, (255, 255, 255), glints)
    return _paint_lashes(img, ex, ey, upper, lower, (hw, hh), f), iris * 0.35 + glints * 0.45


def _pupil(ix, iy, kind: str):
    if kind == "slit":
        return _cover((np.abs(ix) - 0.12 * np.clip(1.0 - (iy / 0.72) ** 2, 0.0, 1.0)) * 1.1)
    if kind == "star":
        return star(ix, iy, 0.0, 0.0, 0.5, points=4)
    ring = _ellipse(ix, iy, 0.0, 0.0, 0.28, 0.44)
    return ring * (1.0 - _ellipse(ix, iy, 0.0, 0.0, 0.15, 0.25)) if kind == "ring" else ring


def _paint_lashes(img, ex, ey, upper, lower, half, f: Face):
    """The upper lash as one brush stroke, heavy at the outer corner and drawn out into a wing; a short line under the
    eye; the fold of the lid."""
    hw, hh = half
    slant = EYE_SHAPES[f.eye_shape][3]
    thick = 0.21 * f.lash_weight * (0.55 + 0.75 * C.smoothstep(-0.8, 0.9, ex))
    band = _cover(np.maximum(np.abs(ey - upper - thick * 0.42) * hh - thick * 0.58 * hh, (np.abs(ex) - 1.02) * hw))
    edge, _ = _lids(np.array([0.93]), f)
    y1, w = float(edge[0]) + 0.05, 0.30 * f.lash_weight
    wings = [((0.86, y1 + 0.03), (1.22, y1 + 0.12 + 0.5 * slant), (1.50, y1 + 0.34 + slant), (w, 0.62 * w, 0.02)),
             ((0.90, y1 - 0.16), (1.12, y1 - 0.20 + 0.3 * slant), (1.28, y1 - 0.13 + 0.6 * slant),
              (0.6 * w, 0.35 * w, 0.01))]
    lash = band
    for a, b, c, widths in wings:
        lash = np.maximum(lash, stroke(ex * hw, ey * hh, [(p[0] * hw, p[1] * hh) for p in (a, b, c)], widths))
    soft = mix(np.broadcast_to(C.rgb(f.lash), img.shape), shade(f.skin_shade, 0.62, (70, 20, 30)),
               0.75 * C.smoothstep(-0.45, -1.0, ex))
    img = mix(img, soft, lash)
    under = _cover(np.maximum(np.abs(ey - lower + 0.02) * hh - 0.034 * f.lash_weight * (0.5 + ex) * hh,
                              np.maximum(0.05 - ex, ex - 0.99) * hw))
    img = mix(img, mix(soft, f.skin_shade, 0.25 * np.ones_like(ex)), 0.85 * under)
    fold = upper + thick + 0.17 + 0.05 * ex
    crease = _cover(np.maximum(np.abs(ey - fold) * hh - 0.022, (np.abs(ex - 0.08) - 0.74) * hw))
    return mix(img, shade(f.skin_shade, 0.86, (120, 40, 50)), 0.8 * crease)


def _brow(X, Y, side: float, f: Face):
    """A tapered stroke, heavy toward the nose."""
    tilt, arch = BROWS[f.brow], 0.03 if f.brow == "flat" else 0.2
    base = 2.02 * f.eye_size + f.eye_height
    at = np.linspace(-0.92, 1.0, 7)
    points = [(side * (2.12 * f.eye_gap + 1.22 * f.eye_size * b), base - tilt * b + arch * (1.0 - b * b)) for b in at]
    return stroke(X, Y, points, [0.13 + 0.07 * (1.0 - b) if i else 0.10 for i, b in enumerate(at)][:-1] + [0.02])


def _mouth(X, Y, f: Face):
    """(line mask, open-mouth mask, fang mask)."""
    y0 = -2.46
    none = np.zeros_like(X)
    w = {"smile": 0.58, "line": 0.36, "open": 0.46, "smirk": 0.58, "pout": 0.27, "fang": 0.58, "frown": 0.44,
         "cat": 0.58}[f.mouth]
    at = np.linspace(-1.0, 1.0, 13)
    if f.mouth == "open":
        x = X / w
        top, low = y0 + 0.1 - 0.05 * (1.0 - x * x), y0 - 0.6 * np.sqrt(np.clip(1.0 - np.abs(x) ** 2.2, 0.0, 1.0)) + 0.08
        cavity = _cover(np.maximum(np.maximum(Y - top, low - Y), np.abs(X) - w))
        lip = stroke(X, Y, [(w * a, y0 + 0.1 - 0.05 * (1.0 - a * a)) for a in at], [0.05 + 0.03 * abs(a) for a in at])
        return lip, cavity, none
    curve = {"smile": lambda a: -0.17 * (1.0 - a * a), "line": lambda a: 0.0,
             "smirk": lambda a: -0.1 * (1.0 - a * a) + 0.13 * a, "pout": lambda a: 0.06 * (1.0 - a * a),
             "fang": lambda a: -0.17 * (1.0 - a * a), "frown": lambda a: 0.15 * (1.0 - a * a),
             "cat": lambda a: -0.15 * abs(math.sin(a * math.pi))}[f.mouth]
    line = stroke(X, Y, [(w * a, y0 + curve(a)) for a in at], [0.035 + 0.05 * (1.0 - a * a) for a in at])
    if f.mouth != "fang" and "fangs" not in f.marks:
        return line, none, none
    base = y0 + curve(0.3 / w)
    return line, none, _cover(np.maximum(np.abs(X - 0.3) - 0.11 * np.clip((Y - base + 0.24) / 0.24, 0.0, 1.0),
                                         Y - base))


def _marks(img, X, Y, f: Face):
    for mark in f.marks:
        side = -1.0 if mark.endswith("_r") else 1.0
        if mark.startswith("mole"):
            img = mix(img, (70, 40, 40), np.hypot(X - side * 2.3, Y + 1.05) < 0.09)
        elif mark.startswith("tear"):  # a teardrop tattoo under the eye
            img = mix(img, f.iris, (np.abs(X - side * 2.6) < 0.13 * (1.0 + (Y + 1.3))) & (Y > -1.75) & (Y < -1.1))
        elif mark.startswith("scar"):
            img = mix(img, f.skin_shade, np.abs((X - side * 2.0) * 0.5 + (Y + 0.2)) < 0.06) if False else \
                mix(img, (214, 140, 140),
                    (np.abs((X - side * 2.0) * 0.7 - (Y + 0.1) * side) < 0.07) & (np.abs(Y) < 1.5))
        elif mark == "freckles":
            for fx, fy in ((1.3, -1.0), (1.7, -1.2), (2.2, -1.05), (2.6, -1.25), (0.5, -1.15)):
                for s in (-1.0, 1.0):
                    img = mix(img, f.skin_shade, np.hypot(X - s * fx, Y - fy) < 0.07)
        elif mark == "stripes":  # two painted stripes on each cheek
            for dy in (-1.2, -1.55):
                img = mix(img, f.iris, (np.abs(np.abs(X) - 2.7) < 0.55) & (np.abs(Y - dy + 0.12 * np.abs(X)) < 0.07))
        elif mark == "sigil":  # a small diamond on the forehead
            img = mix(img, f.iris, (np.abs(X) * 1.6 + np.abs(Y - 2.6)) < 0.34)
    return img


def _paint_cheeks(img, X, Y, side: float, f: Face):
    """A soft blush with three short pen strokes on it."""
    cx, cy = side * 2.75 * f.eye_gap, -1.62
    soft = np.exp(-(((X - cx) / 0.95) ** 2 + ((Y - cy) / 0.46) ** 2) * 1.3)
    img = mix(img, f.blush_colour, min(1.0, f.blush) * 0.62 * soft)
    for k in (-1, 0, 1):
        x = cx + 0.36 * k
        pen = stroke(X, Y, [(x + 0.1, cy + 0.17), (x - 0.1, cy - 0.17)], [0.03, 0.05])
        img = mix(img, shade(f.blush_colour, 0.84, (150, 20, 40)), min(1.0, f.blush) * 0.6 * pen)
    return img


def paint_face(canvas: Canvas, f: Face) -> None:
    """Paints 'face' (and 'skin'-toned ears at its edges). Eyes glow a little, so they read in the dark."""
    u, v = canvas.uv("face")
    X = (u - 0.5) * FACE_ARC
    Y = (FACE_TOP - FACE_EYES) - v * FACE_HEIGHT
    img = flat(u, f.skin)
    # cel shadow: under the fringe, down the sides of the face and under the lower lip
    img = mix(img, f.skin_shade, _cover(f.hairline - 1.0 - 0.05 * X * X - Y))
    img = mix(img, f.skin_shade, _cover(5.0 - 0.10 * Y - np.abs(X)))
    img = mix(img, f.skin_shade, stroke(X, Y, [(-0.2, -2.92), (0.0, -2.95), (0.2, -2.92)], [0.02, 0.1, 0.02]))
    img = mix(img, shade(f.skin_shade, 0.9, (140, 40, 50)), stroke(X, Y, [(0.06, -1.40), (0.10, -1.56)], [0.03, 0.09]))
    img = mix(img, (255, 252, 246), 0.8 * _ellipse(X, Y, -0.05, -1.32, 0.05, 0.08))  # a dot of light on the nose
    for side in (-1.0, 1.0):  # ears
        img = mix(img, f.skin_shade, _ellipse(np.abs(X), Y, 6.75, -0.4, 0.5, 0.9))
        if f.blush > 0.0:
            img = _paint_cheeks(img, X, Y, side, f)
    img = _marks(img, X, Y, f)
    glow = np.zeros_like(u)
    dark = f.iris_dark or shade(f.iris, 0.5, (20, 10, 50))
    light = f.iris_light or tuple(int(c + (255 - c) * 0.55) for c in f.iris)
    for side in (-1.0, 1.0):
        img, bright = _paint_eye(img, X, Y, side, f, dark, light)
        img = mix(img, f.brow_colour or shade(f.hair, 0.8), 0.9 * _brow(X, Y, side, f))
        glow = np.maximum(glow, bright)
    line, cavity, fang = _mouth(X, Y, f)
    img = mix(img, (142, 44, 62), cavity)
    img = mix(img, (240, 134, 142), cavity * _ellipse(X, Y, 0.0, -3.05, 0.36, 0.26))
    img = mix(img, (255, 255, 255), cavity * _cover(-2.47 - Y))  # the upper teeth
    img = mix(img, shade(f.lip, 0.8, (120, 20, 40)), line)
    img = mix(img, (255, 255, 255), fang)
    # hair: above the hairline and down the temples
    hairline = f.hairline + 0.035 * X * X
    img = mix(img, f.hair, np.maximum(_cover(hairline - Y), _cover(5.9 + 0.5 * np.clip(-Y, 0.0, 1.0) - np.abs(X))))
    canvas.put("face", img, spec=0.03, body=True)
    canvas.set_glow("face", glow)
