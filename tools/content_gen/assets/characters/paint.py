"""Atlas layout and painters of the roster characters (anime style: flat
colours, hard-edged shadows, large painted eyes).

One character has a 512 x 512 albedo atlas and a multipurpose map of the same
size (R specular, G self-illumination, B team-colour mask, A detail mask;
PROJECT_PLAN 6.5). `RECTS` is the layout every character uses; a module adds
flat-colour swatches of its own (SWATCHES). A `Canvas` is painted at 2x and
downsampled.

Inside a rect, u runs left to right and v top to bottom, both 0..1. What the
kit's body parts expect in each rect is in the comments of RECTS.
"""

from __future__ import annotations

import math
from dataclasses import dataclass

import numpy as np

from .. import common as C
from .. import modeltex as T

S = T.S
SIZE = 512
RECTS = {
    "face":     (0, 0, 256, 256),      # front of the head, 100 degrees to either side; her left is image right
    "hair":     (256, 0, 128, 256),    # strands run down: roots at the top, tips at the bottom
    "scalp":    (384, 0, 64, 64),      # back of the skull, under the hair
    "skin":     (448, 0, 64, 64),      # plain skin: neck, end caps
    "hand":     (384, 64, 64, 64),     # wrist at the top, finger tips at the bottom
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
SWATCH_Y, SWATCH_PX, SWATCH_COLUMNS, SWATCH_ROWS = 480, 16, 32, 2
TEAM_GREY = T.TEAM_GREY               # the albedo under the team mask: the team colour multiplies it

# ===========================================================================
# Team schemes (PREALPHA_PLAN 5): light Wardens, dark Covenant
# ===========================================================================

@dataclass(frozen=True)
class Scheme:
    """The colours of one side. The game multiplies the team panels (TEAM_GREY under the B mask)
    by `team`; everything else is painted. Shadow tones are the cel shadows of the cloth."""
    side: str
    team: tuple                       # the game's team colour (linear multiplier, 0..1)
    cloth: tuple                      # the main cloth
    cloth_shade: tuple
    cloth_light: tuple
    second: tuple                     # second cloth: linings, underskirts, sleeves
    second_shade: tuple
    trim: tuple                       # trim and metal: Warden gold, Covenant dark red
    trim_shade: tuple
    metal: tuple                      # plate, buckles, settings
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
SCHEMES = {"wardens": WARDENS, "covenant": COVENANT}


def team_rgb(side: str) -> tuple:
    """The team colour as 0..255 (what a team panel looks like in the game, before light)."""
    return tuple(int(round(c * 255.0)) for c in SCHEMES[side].team)


# The face rect in inches on the head: X to her left along the surface, Y up from the eye line.
FACE_ARC = 15.4                       # width of the rect (200 degrees around the head)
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


# ===========================================================================
# Masks and fields (arrays shaped like u and v; 1 inside, 0 outside)
# ===========================================================================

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
    """Hard-edged fold shadows that open toward the bottom of a rect (a skirt, a cloak)."""
    phase = rng.uniform(0.0, 1.0, count + 1)
    k = np.clip((u * count).astype(int), 0, count - 1)
    x = (u * count) % 1.0
    centre = 0.5 + wobble * (phase[k] - 0.5)
    width = 0.42 * np.clip((v - (1.0 - depth)) / depth, 0.0, 1.0) * (0.6 + 0.8 * phase[k + 1])
    return ((x > centre) & (x < centre + width)).astype(np.float32)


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


# ===========================================================================
# Canvas
# ===========================================================================

class Canvas(T._Atlas):
    """The atlas being painted. put(name, image, spec, illum, team, detail)
    paints a rect and its masks; px(name) and masks(name) are views for
    changing a painted rect in place."""

    def __init__(self, swatches: dict):
        self.swatch_rects = swatch_rects(swatches)
        clash = set(self.swatch_rects) & set(RECTS)
        if clash:
            raise ValueError(f"swatch names {sorted(clash)} are rect names")
        super().__init__(SIZE, {**RECTS, **self.swatch_rects})
        self.body = np.zeros(self.mp.shape[:2], np.float32)     # 1 = skin, hair or eyes (not outfit)
        for name, sw in swatches.items():
            sw = sw if isinstance(sw, Swatch) else Swatch(sw)
            u, _ = self.uv(name)
            self.put(name, flat(u, TEAM_GREY if sw.team else sw.colour), spec=sw.spec, illum=sw.illum,
                     team=1.0 if sw.team else 0.0, detail=0.0)

    def uv(self, name):
        """(u, v) of every texel of a rect."""
        return T._uv(self.rects[name])

    def aspect(self, name) -> float:
        _, _, w, h = self.rects[name]
        return w / h

    def put(self, name, layer, spec=0.03, illum=0.0, team=0.0, detail=0.0, body=False):
        """Paints a rect. body=True marks it as skin, hair or eyes: the value rule (kit.check)
        measures the outfit, everything else."""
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
        """Marks part of a rect as team colour: the albedo there becomes the team grey (with the
        painted light and shadow kept), and the game multiplies it by the team's colour."""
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


# ===========================================================================
# Skin, limbs, hair
# ===========================================================================

def paint_skin(canvas: Canvas, skin, skin_shade, nails=None) -> None:
    """The plain skin rects: 'skin', 'hand', and bare 'arm' and 'leg' (paint over them for
    sleeves, gloves, stockings and boots)."""
    for name in ("skin", "hand", "arm", "leg"):
        u, v = canvas.uv(name)
        img = flat(u, skin)
        if name in ("arm", "leg"):
            img = mix(img, skin_shade, band(np.abs(u - 0.5), 0.36, 0.5))          # the back of the limb in shadow
        if name == "hand":
            img = mix(img, skin_shade, band(v, 0.0, 0.08))
            if nails:
                img = mix(img, nails, band(v, 0.9, 1.0) * stripes(u, 8, 0.6))
        canvas.put(name, img, spec=0.04, body=True)


def paint_bands(canvas: Canvas, name: str, bands, base=None) -> None:
    """Horizontal bands over a limb rect: [(v0, v1, colour)], top to bottom (a glove, a stocking,
    a boot with a cuff). `base` repaints the whole rect first."""
    u, v = canvas.uv(name)
    img = canvas.px(name) if base is None else flat(u, base)
    clothed = np.zeros_like(u) if base is None else np.ones_like(u)
    for v0, v1, colour in bands:
        img = mix(img, colour, band(v, v0, v1))
        clothed = np.maximum(clothed, band(v, v0, v1))
    canvas.px(name)[...] = img
    ys, xs = T._region(canvas.rects[name])
    canvas.body[ys, xs] *= 1.0 - clothed


def paint_hair(canvas: Canvas, base, dark, light, name: str = "hair", ring=0.26, streaks=9, rng=None) -> None:
    """Anime hair: flat base, hard-edged dark streaks that widen toward the tips, and a zigzag
    highlight ring at v = `ring` (0 = none). Also fills 'scalp' when painting 'hair'."""
    rng = rng or C.rng_for("characters/hair")
    u, v = canvas.uv(name)
    img = flat(u, base)
    img = mix(img, dark, folds(rng, u, v, streaks, depth=0.85, wobble=0.5))
    img = mix(img, dark, band(v, 0.9, 1.0) * stripes(u + 0.03, streaks, 0.5))
    if ring > 0.0:
        tooth = np.abs(((u * streaks * 1.5) % 1.0) - 0.5) * 2.0
        img = mix(img, light, band(v, ring + 0.035 * tooth, ring + 0.06 + 0.02 * tooth))
    canvas.put(name, img, spec=0.1, body=True)
    if name == "hair":
        us, _ = canvas.uv("scalp")
        canvas.put("scalp", flat(us, dark), spec=0.05, body=True)


# ===========================================================================
# The face
# ===========================================================================

# name: (upper lid height, upper lid squareness, lower lid depth, slant of the outer corner (+ = up),
#        height at which the upper lid is cut flat: a half-closed eye)
EYE_SHAPES = {
    "round":  (1.00, 2.2, 0.80, 0.00, 9.0),
    "sharp":  (0.78, 3.0, 0.55, 0.22, 9.0),
    "cat":    (0.86, 2.6, 0.60, 0.34, 9.0),
    "droopy": (0.92, 2.2, 0.74, -0.22, 9.0),
    "sleepy": (0.95, 2.4, 0.70, -0.06, 0.42),
    "gentle": (0.90, 2.0, 0.66, -0.10, 9.0),
}
BROWS = {"soft": 0.0, "stern": -0.26, "worried": 0.24, "raised": 0.08, "flat": 0.0}     # tilt of the inner end
MOUTHS = ("smile", "line", "open", "smirk", "pout", "fang", "frown", "cat")


@dataclass(frozen=True)
class Face:
    """An anime face. Sizes are relative (1 = the kit's default); colours are (r, g, b)."""
    skin: tuple = (255, 226, 204)
    skin_shade: tuple = (236, 184, 168)
    hair: tuple = (60, 44, 70)            # the hairline, the temples and the brows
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
    mouth: str = "smile"                  # MOUTHS
    lip: tuple = (196, 96, 104)
    blush: float = 0.6                    # 0 = none
    blush_colour: tuple = (255, 150, 150)
    hairline: float = 4.1                 # inches above the eye line in the middle of the forehead
    marks: tuple = ()                     # mole_l mole_r tear_l tear_r freckles scar_l scar_r stripes fangs sigil


def _eye(X, Y, side: float, f: Face):
    """Masks of one eye in face inches: white, iris tones, pupil, highlights, lashes."""
    lid_h, square, low, slant, cut = EYE_SHAPES[f.eye_shape]
    hw, hh = 1.14 * f.eye_size, 1.02 * f.eye_size
    ex = (X - side * 2.1 * f.eye_gap) / hw * side            # -1 inner corner .. +1 outer corner
    ey = (Y - f.eye_height) / hh                             # +1 up
    span = np.clip(1.0 - np.abs(ex) ** square, 0.0, 1.0) ** (1.0 / square)
    upper = np.minimum(lid_h * span, cut) + slant * ex
    lower = -low * np.clip(1.0 - np.abs(ex) ** 2, 0.0, 1.0) ** 0.6 + 0.4 * slant * ex
    inside = (np.abs(ex) < 1.0) & (ey < upper) & (ey > lower)
    ix, iy = ex + 0.06, ey - 0.02
    iris_r = np.hypot(ix / 0.66, iy / 0.98)
    iris = inside & (iris_r < 1.0)
    out = {
        "white": inside, "white_shade": inside & (ey > upper - 0.3),
        "iris": iris, "iris_rim": iris & (iris_r > 0.84), "iris_top": iris & (iy > 0.18),
        "iris_low": iris & (np.hypot(ix / 0.5, (iy + 0.5) / 0.4) < 1.0),
        "glint": inside & (np.hypot((ix * side + 0.26) / 0.2, (iy - 0.42) / 0.24) < 1.0),
        "glint_small": inside & (np.hypot((ix * side - 0.3) / 0.1, (iy + 0.42) / 0.12) < 1.0),
    }
    pupil_r = {"round": (0.26, 0.4), "slit": (0.09, 0.62), "ring": (0.3, 0.44), "star": (0.3, 0.44)}.get(f.pupil)
    if pupil_r:
        d = np.hypot(ix / pupil_r[0], iy / pupil_r[1])
        pupil = d < 1.0
        if f.pupil == "ring":
            pupil &= d > 0.55
        if f.pupil == "star":
            pupil = star(ix, iy, 0.0, 0.0, 0.46, points=4) > 0.5
        out["pupil"] = iris & pupil
    w = 0.2 * f.lash_weight
    thick = w * (0.75 + 0.75 * np.clip(ex, -1.0, 1.0) ** 2 + 0.5 * np.clip(ex, 0.0, 1.0))
    out["lash"] = (np.abs(ex) < 1.06) & (ey >= upper - 0.05) & (ey < upper + thick)
    wing_x = ex - 1.0
    out["lash"] |= (wing_x > -0.1) & (wing_x < 0.42) & (np.abs(ey - (upper + 0.1 + (0.5 + slant) * wing_x)) <
                                                         0.18 * f.lash_weight * (1.0 - wing_x / 0.42))
    out["lash_low"] = (ex > 0.1) & (ex < 1.0) & (np.abs(ey - lower) < 0.045 * f.lash_weight)
    out["crease"] = (np.abs(ex) < 0.8) & (np.abs(ey - (upper + thick + 0.2)) < 0.035)
    out["shadow"] = (np.abs(ex) < 1.05) & (ey >= upper) & (ey < upper + thick + 0.34)
    return out


def _brow(X, Y, side: float, f: Face):
    bx = (X - side * 2.1 * f.eye_gap) / (1.25 * f.eye_size) * side
    tilt = BROWS[f.brow]
    line = 1.8 * f.eye_size + f.eye_height + tilt * (-bx) + (0.0 if f.brow == "flat" else 0.2 * (1.0 - bx * bx))
    return (np.abs(bx) < 1.0) & (np.abs(Y - line) < 0.085 * (1.25 - 0.5 * bx))


def _mouth(X, Y, f: Face):
    """(line mask, open-mouth mask, fang mask)."""
    y0 = -2.42
    none = np.zeros_like(X, bool)
    w = {"smile": 0.62, "line": 0.42, "open": 0.5, "smirk": 0.6, "pout": 0.3, "fang": 0.6, "frown": 0.5,
         "cat": 0.62}[f.mouth]
    x = X / w
    if f.mouth == "open":
        cavity = (np.abs(x) < 1.0) & (Y < y0 + 0.08) & (Y > y0 - 0.55 * np.sqrt(np.clip(1.0 - x * x, 0.0, 1.0)))
        return none, cavity, none
    curve = {"smile": -0.2 * (1.0 - x * x), "line": 0.0 * x, "smirk": -0.1 * (1.0 - x * x) + 0.12 * x,
             "pout": 0.06 * (1.0 - x * x), "fang": -0.2 * (1.0 - x * x), "frown": 0.16 * (1.0 - x * x),
             "cat": -0.16 * np.abs(np.sin(x * math.pi))}[f.mouth]
    line = (np.abs(x) < 1.0) & (np.abs(Y - (y0 + curve)) < 0.05)
    fang = none
    if f.mouth == "fang" or "fangs" in f.marks:
        fang = (np.abs(X - 0.3) < 0.09) & (Y < y0 + curve) & (Y > y0 + curve - 0.2 + np.abs(X - 0.3) * 1.6)
    return line, none, fang


def _marks(img, X, Y, f: Face):
    for mark in f.marks:
        side = -1.0 if mark.endswith("_r") else 1.0
        if mark.startswith("mole"):
            img = mix(img, (70, 40, 40), np.hypot(X - side * 2.3, Y + 1.05) < 0.09)
        elif mark.startswith("tear"):                      # a teardrop tattoo under the eye
            img = mix(img, f.iris, (np.abs(X - side * 2.6) < 0.13 * (1.0 + (Y + 1.3))) & (Y > -1.75) & (Y < -1.1))
        elif mark.startswith("scar"):
            img = mix(img, f.skin_shade, np.abs((X - side * 2.0) * 0.5 + (Y + 0.2)) < 0.06) if False else \
                mix(img, (214, 140, 140), (np.abs((X - side * 2.0) * 0.7 - (Y + 0.1) * side) < 0.07) & (np.abs(Y) < 1.5))
        elif mark == "freckles":
            for fx, fy in ((1.3, -1.0), (1.7, -1.2), (2.2, -1.05), (2.6, -1.25), (0.5, -1.15)):
                for s in (-1.0, 1.0):
                    img = mix(img, f.skin_shade, np.hypot(X - s * fx, Y - fy) < 0.07)
        elif mark == "stripes":                            # two painted stripes on each cheek
            for dy in (-1.2, -1.55):
                img = mix(img, f.iris, (np.abs(np.abs(X) - 2.7) < 0.55) & (np.abs(Y - dy + 0.12 * np.abs(X)) < 0.07))
        elif mark == "sigil":                              # a small diamond on the forehead
            img = mix(img, f.iris, (np.abs(X) * 1.6 + np.abs(Y - 2.6)) < 0.34)
    return img


def paint_face(canvas: Canvas, f: Face) -> None:
    """Paints 'face' (and 'skin'-toned ears at its edges). Eyes glow a little, so they read in
    the dark."""
    u, v = canvas.uv("face")
    X = (u - 0.5) * FACE_ARC
    Y = (FACE_TOP - FACE_EYES) - v * FACE_HEIGHT
    img = flat(u, f.skin)
    # cel shadow: under the fringe, down the sides of the face and under the lower lip
    img = mix(img, f.skin_shade, (Y > f.hairline - 1.15 - 0.05 * X * X) | (np.abs(X) > 4.6 - 0.12 * (Y < -1.5)))
    img = mix(img, f.skin_shade, (np.abs(X) < 0.3) & (np.abs(Y + 2.86) < 0.06))
    img = mix(img, f.skin_shade, (np.abs(X - 0.05) < 0.07) & (np.abs(Y + 1.45) < 0.12))           # the nose
    for side in (-1.0, 1.0):                                                                       # ears
        img = mix(img, f.skin_shade, (np.abs(np.abs(X) - 6.75) < 0.5) & (np.abs(Y + 0.4) < 0.9))
        if f.blush > 0.0:
            cheek = np.hypot((X - side * 2.6 * f.eye_gap) / 0.95, (Y + 1.42) / 0.4) < 1.0
            img = img + (C.rgb(f.blush_colour) - img) * (cheek * min(1.0, f.blush) * 0.7)[..., None]
            hatch = cheek & (((X * side + Y) * 4.5) % 1.0 < 0.22)
            img = mix(img, f.blush_colour, hatch * (f.blush > 0.8))
    img = _marks(img, X, Y, f)
    glow = np.zeros_like(u)
    dark = f.iris_dark or shade(f.iris, 0.5, (20, 10, 50))
    light = f.iris_light or tuple(int(c + (255 - c) * 0.55) for c in f.iris)
    for side in (-1.0, 1.0):
        e = _eye(X, Y, side, f)
        if f.eyeshadow:
            img = mix(img, f.eyeshadow, e["shadow"])
        img = mix(img, f.skin_shade, e["crease"])
        img = mix(img, (250, 250, 255), e["white"])
        img = mix(img, (206, 208, 232), e["white_shade"])
        img = mix(img, f.iris, e["iris"])
        img = mix(img, dark, e["iris_top"])
        img = mix(img, light, e["iris_low"])
        img = mix(img, dark, e["iris_rim"])
        if "pupil" in e:
            img = mix(img, shade(dark, 0.45, (0, 0, 20)), e["pupil"])
        img = mix(img, (255, 255, 255), e["glint"] | e["glint_small"])
        img = mix(img, f.lash, e["lash"] | e["lash_low"])
        img = mix(img, f.brow_colour or shade(f.hair, 0.8), _brow(X, Y, side, f))
        glow = np.maximum(glow, e["iris"] * 0.35 + (e["glint"] | e["glint_small"]) * 0.4)
    line, cavity, fang = _mouth(X, Y, f)
    img = mix(img, f.lip, line)
    img = mix(img, (120, 40, 60), cavity)
    img = mix(img, (236, 130, 140), cavity & (Y < -2.72))
    img = mix(img, (255, 255, 255), fang)
    # hair: above the hairline and down the temples
    hairline = f.hairline + 0.035 * X * X
    img = mix(img, f.hair, (Y > hairline) | (np.abs(X) > 5.9 + 0.5 * np.clip(-Y, 0.0, 1.0)))
    canvas.put("face", img, spec=0.03, body=True)
    canvas.set_glow("face", glow)
