"""Sky cubemaps: content/textures/sky/<name>_{ft,bk,lf,rt,up,dn}.png.

Two painters live here:

* ``DuskSky`` -- the original dusk sky (``sky_dusk``, the test maps' sky:
  256x256 faces, one shared 64-colour dithered palette). Its output is frozen
  because the render goldens were made with it; do not change that code.
* ``PaintedSky`` -- the pre-alpha painter (PREALPHA_PLAN section 4.3). A sky
  is a ``SkyDef`` parameter set (gradient, sun and moon discs, stars, nebula
  band, aurora, cloud decks, smoke, embers, mist and silhouette layers); the
  painter evaluates it per *direction*, so the six faces are seamless by
  construction. ``SKIES`` holds the five map skies, ``SKY_LIGHTS`` the
  light_environment values that match each one (tools/content_gen/README.md,
  "Sky cubemap").

Face convention (engine axes: +X forward, +Y left, +Z up). Each face image
is what a viewer at the cube centre sees when looking along the face's
forward axis F, with the image's right edge toward R and its top edge toward
T (R = F x T, a right-handed camera):

    face  F    R (image +u)  T (image top)
    ft    +X   -Y            +Z
    bk    -X   +Y            +Z
    lf    +Y   +X            +Z
    rt    -Y   -X            +Z
    up    +Z   +Y            +X     (stand facing -X, look straight up)
    dn    -Z   -Y            +X     (stand facing +X, look straight down)

Sampling a world direction d: pick the face whose F has the largest positive
dot with d, then u = 0.5 + 0.5 * dot(d, R) / dot(d, F) and
v = 0.5 - 0.5 * dot(d, T) / dot(d, F) with (u, v) = (0, 0) at the image's
top-left corner. ``sample_direction`` implements exactly this and the
validator checks every face edge against it.

GL / D3D11 cube upload recipe (both APIs use the same face layout when rows
are uploaded top row first): lookup vector g = (d.x, d.z, d.y); faces in API
order +X, -X, +Y, -Y, +Z, -Z are ft, bk, up rotated 90 deg clockwise,
dn rotated 90 deg clockwise, lf, rt. ``gl_face_images`` builds that list and
validate.py proves it against the per-spec GL face equations.

Angles: azimuth is the engine yaw of a direction, atan2(y, x) in degrees
(0 = +X forward, 90 = +Y left); elevation is degrees above the horizon.
"""

from __future__ import annotations

from dataclasses import dataclass

import numpy as np
from PIL import Image, ImageDraw

from . import common as C
from . import noise as N

FACE_SIZE = 256              # sky_dusk (legacy)
PAINTED_FACE_SIZE = 512      # the painted skies (PROJECT_PLAN 15.2: 6 x 512^2 High)

FACES = ["ft", "bk", "lf", "rt", "up", "dn"]

# (F, R, T) per face in engine axes
FACE_BASIS = {
    "ft": ((1, 0, 0), (0, -1, 0), (0, 0, 1)),
    "bk": ((-1, 0, 0), (0, 1, 0), (0, 0, 1)),
    "lf": ((0, 1, 0), (1, 0, 0), (0, 0, 1)),
    "rt": ((0, -1, 0), (-1, 0, 0), (0, 0, 1)),
    "up": ((0, 0, 1), (0, 1, 0), (1, 0, 0)),
    "dn": ((0, 0, -1), (0, -1, 0), (1, 0, 0)),
}

SUN_AZIMUTH_DEG = -28.0     # a little to the right of +X (toward -Y)
SUN_ELEVATION_DEG = 2.5


def face_directions(face: str, n: int) -> np.ndarray:
    """Unit directions (n, n, 3) for each texel centre of a face."""
    F, R, T = (np.array(v, np.float32) for v in FACE_BASIS[face])
    j = (np.arange(n, dtype=np.float32) + 0.5) / n
    a = 2.0 * j - 1.0                      # -1 left .. +1 right
    b = 1.0 - 2.0 * j                      # +1 top .. -1 bottom
    d = F[None, None, :] + a[None, :, None] * R[None, None, :] + b[:, None, None] * T[None, None, :]
    return d / np.linalg.norm(d, axis=2, keepdims=True)


def sample_direction(d):
    """Return (face, u, v) for a world direction per the documented convention."""
    d = np.asarray(d, np.float64)
    best, best_dot = None, -1e9
    for face in FACES:
        F = np.array(FACE_BASIS[face][0], np.float64)
        dot = float(d @ F)
        if dot > best_dot:
            best, best_dot = face, dot
    F, R, T = (np.array(v, np.float64) for v in FACE_BASIS[best])
    u = 0.5 + 0.5 * float(d @ R) / best_dot
    v = 0.5 - 0.5 * float(d @ T) / best_dot
    return best, u, v


def gl_face_images(images: dict[str, Image.Image]) -> list[Image.Image]:
    """Face images in GL/D3D order (+X,-X,+Y,-Y,+Z,-Z) for lookup vector
    g = (d.x, d.z, d.y)."""
    cw = Image.Transpose.ROTATE_270  # PIL rotates counter-clockwise; 270 == 90 clockwise
    return [images["ft"], images["bk"], images["up"].transpose(cw), images["dn"].transpose(cw),
            images["lf"], images["rt"]]


# ===========================================================================
# sky_dusk (legacy painter; output frozen for the render goldens)
# ===========================================================================

def _hills(az: np.ndarray, rng_seed: int, base: float, amp: float, harmonics: int) -> np.ndarray:
    """Periodic silhouette height (elevation in degrees) as a function of
    azimuth (radians)."""
    r = np.random.default_rng(rng_seed)
    h = np.full(az.shape, base, np.float32)
    for k in range(1, harmonics + 1):
        a = amp * r.uniform(0.3, 1.0) / (k ** 0.9)
        h += a * np.sin(k * az + r.uniform(0, 2 * np.pi))
    return h


class DuskSky:
    """Analytic dusk sky evaluated per direction (seamless across faces)."""

    def __init__(self):
        rng = C.rng_for("sky/dusk")
        self.noise = N.Noise3(rng)
        self.noise2 = N.Noise3(rng)
        self.seed_far = int(rng.integers(1 << 31))
        self.seed_near = int(rng.integers(1 << 31))
        az, el = np.deg2rad(SUN_AZIMUTH_DEG), np.deg2rad(SUN_ELEVATION_DEG)
        self.sun = np.array([np.cos(el) * np.cos(az), np.cos(el) * np.sin(az), np.sin(el)], np.float32)

    def __call__(self, d: np.ndarray, pixel_deg: float) -> np.ndarray:
        x, y, z = d[..., 0], d[..., 1], d[..., 2]
        el = np.rad2deg(np.arcsin(np.clip(z, -1, 1)))
        az = np.arctan2(y, x)
        cs = np.clip(d @ self.sun, -1, 1)

        # --- gradient: zenith indigo -> violet -> mauve -> horizon ember
        t = np.clip(el / 90.0, 0, 1) ** 0.55
        sky = C.ramp(t, [(0.0, (196, 112, 86)), (0.10, (150, 90, 108)), (0.28, (92, 66, 112)),
                         (0.55, (52, 46, 96)), (1.0, (22, 24, 58))])
        # horizon is cooler and dimmer away from the sun
        away = C.smoothstep(0.6, -0.6, cs)
        cool = C.ramp(t, [(0.0, (104, 76, 108)), (0.15, (84, 66, 108)), (0.4, (58, 50, 98)), (1.0, (22, 24, 58))])
        sky = C.lerp(sky, cool, away[..., None] * 0.85)
        # sun glow: wide warm halo + tight bright disc
        wide = np.exp((cs - 1.0) * 5.0) * C.smoothstep(-8.0, 6.0, el)
        tight = np.exp((cs - 1.0) * 90.0)
        disc = C.smoothstep(0.99955, 0.99975, cs)
        sky = sky + C.rgb((255, 150, 70)) * (0.45 * wide)[..., None]
        sky = sky + C.rgb((255, 214, 150)) * (0.6 * tight)[..., None]
        sky = C.lerp(sky, C.rgb((255, 238, 200)), disc[..., None])

        # --- painterly cloud bands (flattened 3D noise on the sphere)
        s = 3.2
        n = self.noise.fbm(x * s + 11.0, y * s - 4.0, z * s * 3.4, octaves=5, gain=0.55)
        n2 = self.noise2.fbm(x * 9.0, y * 9.0, z * 20.0, octaves=3)
        band = C.smoothstep(1.0, 6.0, el) * C.smoothstep(55.0, 18.0, el)
        dens = C.smoothstep(0.50, 0.68, n * 0.85 + n2 * 0.15) * band
        lit = np.clip(wide * 1.6 + 0.15, 0, 1)
        under = C.smoothstep(25.0, 3.0, el)
        cloud_dark = C.rgb((66, 50, 84))
        cloud_lit = C.lerp(C.rgb((206, 112, 96)), C.rgb((250, 176, 110)), (under * lit)[..., None])
        cloud = C.lerp(np.broadcast_to(cloud_dark, sky.shape), cloud_lit, (lit ** 0.7)[..., None])
        # brush-stroke feel: quantise density into a few soft steps
        dens_steps = np.round(dens * 4.0) / 4.0
        dens = 0.5 * dens + 0.5 * dens_steps
        sky = C.lerp(sky, cloud, (0.85 * dens)[..., None])

        # --- below the horizon: dark ground haze
        ground = C.ramp(np.clip(-el / 30.0, 0, 1), [(0.0, (40, 32, 48)), (1.0, (14, 13, 20))])
        aa = max(pixel_deg, 0.05)
        below = C.smoothstep(aa, -aa, el)
        sky = C.lerp(sky, ground, below[..., None])

        # --- distant hills (two silhouette layers, aerial perspective)
        far_h = _hills(az, self.seed_far, 4.2, 2.6, 9)
        near_h = _hills(az, self.seed_near, 1.4, 3.4, 7)
        far_m = C.smoothstep(far_h + aa, far_h - aa, el) * C.smoothstep(-4.0 - aa, -4.0 + aa, el)
        near_m = C.smoothstep(near_h + aa, near_h - aa, el)
        far_col = C.lerp(C.rgb((78, 56, 86)), C.rgb((120, 70, 76)), (wide * 0.8)[..., None])
        sky = C.lerp(sky, far_col, far_m[..., None])
        near_col = C.lerp(C.rgb((34, 28, 44)), C.rgb((54, 36, 44)), (wide * 0.7)[..., None])
        sky = C.lerp(sky, near_col, near_m[..., None])
        return np.clip(sky, 0, 1)


def render_face(sky: DuskSky, face: str, n: int, ss: int = 2) -> np.ndarray:
    d = face_directions(face, n * ss)
    pixel_deg = 90.0 / (n * ss)
    return C.downsample(sky(d, pixel_deg), ss)


def _generate_dusk() -> list[str]:
    sky = DuskSky()
    faces = {f: render_face(sky, f, FACE_SIZE) for f in FACES}
    # one shared 64-colour palette for all faces, Floyd-Steinberg dithered,
    # so gradients do not band and every face uses identical colours
    stacked = np.concatenate([faces[f] for f in FACES], axis=0)
    pal_img = Image.fromarray(C.to_u8(stacked), "RGB").quantize(
        colors=C.TEXTURE_COLOURS, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    written = []
    for f in FACES:
        im = Image.fromarray(C.to_u8(faces[f]), "RGB").quantize(
            palette=pal_img, dither=Image.Dither.FLOYDSTEINBERG).convert("RGB")
        path = C.out_path("textures", "sky", f"sky_dusk_{f}.png")
        C.save_png(im, path)
        written.append(C.rel_content(path))
    return written


def sky_dusk_flat(rng, w, h):
    """The 'sky_dusk' map texture (editor/WAD stand-in): the forward face."""
    sky = DuskSky()
    d = face_directions("ft", w * 2)
    return C.downsample(sky(d, 90.0 / (w * 2)), 2)


# ===========================================================================
# The painted skies: parameter sets
# ===========================================================================
# Colours are (r, g, b) 0..255. Elevations and azimuths in degrees.

Colour = tuple[int, int, int]


@dataclass(frozen=True)
class Gradient:
    """Sky colour by elevation, on the side of the key light (``toward``) and
    opposite it (``away``); both end at the same zenith colour. ``ground`` is
    used below the horizon where no silhouette covers it."""
    toward: tuple[tuple[float, Colour], ...]
    away: tuple[tuple[float, Colour], ...]
    spread: float = 1.5            # higher = the warm side is narrower
    ground: Colour = (30, 30, 34)


@dataclass(frozen=True)
class Body:
    """Sun or moon disc with a halo. A moon is shaded (phase, maria)."""
    az: float
    el: float
    radius: float                  # angular radius
    colour: Colour
    glow: Colour = (0, 0, 0)       # wide halo
    glow_width: float = 10.0       # degrees (1/e falloff)
    corona: float = 0.6            # tight halo strength
    moon: bool = False
    phase: float = 0.0             # moon: 0 = full, 1 = new; lit side toward `phase_az`
    phase_angle: float = 0.0       # moon: roll of the terminator (deg, 0 = lit from the right)
    veiled: float = 0.0            # 0..1: dims the disc (a sun behind an overcast)


@dataclass(frozen=True)
class Stars:
    """Three star grids (faint, medium, bright with glints)."""
    brightness: float = 1.0
    density: float = 1.0           # probability scale for every grid
    horizon_fade: float = 12.0     # degrees above the horizon where stars reach full strength
    dawn_fade: float = 0.0         # 0..1: stars fade toward the key light's azimuth


@dataclass(frozen=True)
class Band:
    """Nebula / milky-way band along a great circle with the pole (az, el)."""
    pole_az: float
    pole_el: float
    width: float                   # degrees (gaussian half width)
    core: Colour
    edge: Colour
    strength: float = 0.5
    dust: float = 0.5              # dark lanes


@dataclass(frozen=True)
class Curtain:
    offset: float                  # plane units from the zenith line
    rotation: float                # degrees: direction the curtain runs
    amp: float = 0.4
    freq: float = 1.2
    phase: float = 0.0
    brightness: float = 1.0


@dataclass(frozen=True)
class Aurora:
    curtains: tuple[Curtain, ...]
    low: Colour = (90, 255, 150)   # bright lower edge
    mid: Colour = (60, 220, 210)
    high: Colour = (120, 70, 200)  # faint top
    width: float = 0.10            # curtain thickness in plane units
    base: float = 1.0              # curtain bottom altitude
    top: float = 2.6               # curtain top altitude
    strength: float = 1.0
    rays: float = 0.55             # vertical ray contrast


@dataclass(frozen=True)
class Clouds:
    """A deck of clouds on a plane above the viewer (perspective toward the
    horizon), lit from the key light: bright rims on the lit side, shaded
    cores, a forward-scatter glow near the light."""
    scale: float                   # cloud altitudes per noise tile (bigger = larger clouds)
    coverage: float                # threshold in noise std units (lower = more cloud)
    shade: Colour
    lit: Colour
    rim: Colour = (255, 255, 255)  # forward scatter near the key light
    softness: float = 0.35
    beta: float = 3.2              # noise spectrum slope (higher = smoother)
    stretch: float = 1.0           # >1 streaks along the wind
    wind: float = 0.0              # degrees
    opacity: float = 1.0
    light_gain: float = 1.6
    steps: int = 4                 # painterly terraces of the lighting
    under_lit: float = 0.0         # 0..1 lit from below (fire glow) instead of the key light
    haze: float = 0.25             # how fast distant cloud melts into the sky colour
    fade_el: float = 4.0           # elevation where the deck fades out at the horizon
    rim_width: float = 14.0        # degrees: forward-scatter glow around the key light
    thin_bright: float = 0.35      # thin cloud edges lighter (silver lining)


@dataclass(frozen=True)
class Rays:
    """God-ray fan below the key light (bright gaps in an overcast)."""
    colour: Colour
    strength: float = 0.25
    count: int = 9
    length: float = 50.0           # degrees from the light


@dataclass(frozen=True)
class Smoke:
    """Smoke columns rising from the horizon: (azimuth, width deg, lean deg, top el)."""
    columns: tuple[tuple[float, float, float, float], ...]
    dark: Colour
    lit: Colour                    # lit from below
    opacity: float = 0.85


@dataclass(frozen=True)
class Embers:
    colour: Colour = (255, 170, 70)
    hot: Colour = (255, 240, 180)
    density: float = 1.0
    brightness: float = 1.0
    max_el: float = 90.0


@dataclass(frozen=True)
class Mist:
    el: float                      # centre elevation
    thickness: float               # degrees
    colour: Colour
    opacity: float = 0.5
    after: int = 0                 # drawn after silhouette layer `after` (-1: before all)


@dataclass(frozen=True)
class Shape:
    """One silhouette element.

    kind: 'hills' (smooth), 'peaks' (jagged, faceted, optional snow),
    'forest' (conifers), 'woods' (round crowns), 'castle', 'roofs',
    'masts' and 'deadtrees' (drawn as sprites: they have overhangs).
    az0/az1: azimuth range (deg; az0 > az1 runs the long way is not
    supported: use two shapes). base/height: elevation of the foot and the
    typical height. count: number of elements. seed: a name for the stream.
    """
    kind: str
    az0: float = -180.0
    az1: float = 180.0
    base: float = 0.0
    height: float = 3.0
    count: int = 12
    seed: str = ""


@dataclass(frozen=True)
class Layer:
    """A silhouette layer: shapes in one colour family (atmospheric perspective:
    far layers light and hazy, near ones dark)."""
    shapes: tuple[Shape, ...]
    top: Colour                    # colour at the crest
    bottom: Colour                 # colour toward the foot
    depth: float = 4.0             # degrees over which top -> bottom
    rim: Colour = (0, 0, 0)        # light on crests facing the key light
    rim_strength: float = 0.0
    lit: Colour | None = None      # peaks: face toward the key light
    snow: Colour | None = None     # peaks: snow cap (lit side; shadow side darkened)
    snow_shadow: Colour | None = None


@dataclass(frozen=True)
class SunLight:
    """light_environment values that match a sky (README, "Sky cubemap")."""
    angle: int                     # yaw the light travels (deg) = key azimuth + 180
    pitch: int                     # negative = downward = -elevation of the source
    light: int                     # _light (ericw _sunlight)
    colour: Colour                 # _color
    ambient: int                   # _ambient (ericw _sunlight2, the sky dome)
    ambient_colour: Colour         # _ambient_color


@dataclass(frozen=True)
class SkyDef:
    name: str
    key_az: float                  # visual key light: warm side, cloud and rim lighting
    key_el: float
    gradient: Gradient
    light: SunLight
    bodies: tuple[Body, ...] = ()
    stars: Stars | None = None
    band: Band | None = None
    aurora: Aurora | None = None
    clouds: tuple[Clouds, ...] = ()        # drawn in order: highest deck first
    rays: Rays | None = None
    smoke: Smoke | None = None
    embers: Embers | None = None
    layers: tuple[Layer, ...] = ()         # far to near
    mists: tuple[Mist, ...] = ()
    horizon_glow: tuple[Colour, float, float] | None = None   # colour, strength, width (deg) at key azimuth


def light_toward(az: float, el: float, light: int, colour: Colour, ambient: int,
                 ambient_colour: Colour) -> SunLight:
    """A light_environment that shines FROM (az, el): angle = az + 180, pitch = -el."""
    return SunLight(int(round(az + 180.0)) % 360, -int(round(el)), light, colour, ambient, ambient_colour)


# ===========================================================================
# Direction-space helpers
# ===========================================================================

def _unit(az: float, el: float) -> np.ndarray:
    a, e = np.deg2rad(az), np.deg2rad(el)
    return np.array([np.cos(e) * np.cos(a), np.cos(e) * np.sin(a), np.sin(e)], np.float32)


def _wrap_deg(a):
    return (a + 180.0) % 360.0 - 180.0


def _hash_u32(*ints) -> np.ndarray:
    """Integer hash of int arrays (uint32 wrap-around arithmetic)."""
    h = np.uint32(0x9E3779B9)
    out = None
    with np.errstate(over="ignore"):
        for i, v in enumerate(ints):
            v = (np.asarray(v).astype(np.int64) & 0xFFFFFFFF).astype(np.uint32)
            x = v * np.uint32(0x85EBCA6B) + np.uint32(((i + 1) * 0x27D4EB2F) & 0xFFFFFFFF)
            out = x if out is None else out ^ (x + h + (out << np.uint32(6)) + (out >> np.uint32(2)))
        x = out
        x ^= x >> np.uint32(16)
        x *= np.uint32(0x7FEB352D)
        x ^= x >> np.uint32(15)
        x *= np.uint32(0x846CA68B)
        x ^= x >> np.uint32(16)
    return x


def _hash01(*ints) -> np.ndarray:
    return (_hash_u32(*ints) >> np.uint32(8)).astype(np.float32) / float(1 << 24)


class _Field2D:
    """A periodic noise tile with pre-blurred levels, sampled bilinearly with
    a level chosen by the footprint (a mip chain for direction-space use)."""

    LEVELS = 8

    def __init__(self, base: np.ndarray):
        self.n = base.shape[0]
        self.levels = [base.astype(np.float32)]
        for k in range(1, self.LEVELS):
            self.levels.append(N.blur_wrap(base, 0.5 * (2 ** k)).astype(np.float32))

    def _bilinear(self, f: np.ndarray, x: np.ndarray, y: np.ndarray) -> np.ndarray:
        n = self.n
        x0 = np.floor(x)
        y0 = np.floor(y)
        tx, ty = x - x0, y - y0
        xi = x0.astype(np.int64) % n
        yi = y0.astype(np.int64) % n
        xj, yj = (xi + 1) % n, (yi + 1) % n
        a = f[yi, xi] + (f[yi, xj] - f[yi, xi]) * tx
        b = f[yj, xi] + (f[yj, xj] - f[yj, xi]) * tx
        return a + (b - a) * ty

    def sample(self, x: np.ndarray, y: np.ndarray, lod: np.ndarray) -> np.ndarray:
        lod = np.clip(lod, 0.0, self.LEVELS - 1.001)
        k0 = np.floor(lod).astype(np.int64)
        t = (lod - k0).astype(np.float32)
        out = np.zeros(x.shape, np.float32)
        for k in range(self.LEVELS - 1):
            sel = k0 == k
            if not sel.any():
                continue
            a = self._bilinear(self.levels[k], x[sel], y[sel])
            b = self._bilinear(self.levels[k + 1], x[sel], y[sel])
            out[sel] = a + (b - a) * t[sel]
        return out


def _terrace(x: np.ndarray, steps: int, sharp: float = 0.35) -> np.ndarray:
    """Soft posterisation: `steps` flat-ish bands joined by smooth ramps
    (painted value steps without hard banding)."""
    if steps <= 0:
        return x
    s = x * steps
    f = np.floor(s)
    r = s - f
    r = C.smoothstep(0.5 - sharp, 0.5 + sharp, r)
    return np.clip((f + r) / steps, 0.0, 1.0)


def _over(dst: np.ndarray, colour, alpha: np.ndarray) -> np.ndarray:
    a = np.clip(alpha, 0.0, 1.0)[..., None]
    return dst + (np.asarray(colour, np.float32) - dst) * a


# ===========================================================================
# Silhouettes: heightfields over azimuth plus sprite strips
# ===========================================================================

HF_SAMPLES = 16384                  # heightfield columns over 360 degrees
STRIP_W = 16384                     # sprite strip width (0.022 deg per pixel)
STRIP_EL = (-6.0, 30.0)             # sprite strip elevation range
STRIP_PX = 360.0 / STRIP_W


class _Heightfield:
    """Crest elevation per azimuth column, plus peak facet data."""

    def __init__(self):
        self.az = -180.0 + (np.arange(HF_SAMPLES, dtype=np.float64) + 0.5) * 360.0 / HF_SAMPLES
        self.h = np.full(HF_SAMPLES, -90.0, np.float64)
        self.apex_az = np.full(HF_SAMPLES, np.nan)
        self.apex_el = np.full(HF_SAMPLES, np.nan)
        self.skew = np.zeros(HF_SAMPLES)
        self.snow = np.full(HF_SAMPLES, 99.0)
        self.foot = np.full(HF_SAMPLES, -90.0)

    def _range(self, az0: float, az1: float) -> np.ndarray:
        if az0 <= -180.0 and az1 >= 180.0:
            return np.ones(HF_SAMPLES, bool)
        return (self.az >= az0) & (self.az <= az1)

    def bump(self, centre: float, value_fn, half_width: float) -> None:
        """Max-combine a shape value_fn(offset_deg) within +-half_width of centre."""
        off = _wrap_deg(self.az - centre)
        sel = np.abs(off) <= half_width
        if sel.any():
            self.h[sel] = np.maximum(self.h[sel], value_fn(off[sel]))


def _add_hills(hf: _Heightfield, s: Shape, rng) -> None:
    sel = hf._range(s.az0, s.az1)
    a = np.deg2rad(hf.az)
    h = np.full(HF_SAMPLES, s.base + s.height * 0.5)
    for k in range(1, 12):
        h += s.height * 0.55 * rng.uniform(0.3, 1.0) / (k ** 1.15) * np.sin(k * a + rng.uniform(0, 2 * np.pi))
    if not (s.az0 <= -180.0 and s.az1 >= 180.0):
        # taper into the ground at the ends of a partial range
        off = np.minimum(hf.az - s.az0, s.az1 - hf.az)
        h = s.base + (h - s.base) * C.smoothstep(0.0, 8.0, off)
    hf.h[sel] = np.maximum(hf.h[sel], h[sel])


def _add_peaks(hf: _Heightfield, s: Shape, rng) -> None:
    span = (s.az1 - s.az0) if not (s.az0 <= -180.0 and s.az1 >= 180.0) else 360.0
    sel = hf._range(s.az0, s.az1)
    hf.h[sel] = np.maximum(hf.h[sel], s.base)
    for i in range(s.count):
        c = s.az0 + span * (i + rng.uniform(0.15, 0.85)) / s.count
        top = s.base + s.height * rng.uniform(0.45, 1.0)
        left = rng.uniform(0.35, 0.8)          # slope: degrees of height per degree of azimuth
        right = rng.uniform(0.35, 0.8)
        jag = rng.uniform(0.0, 1.0, 64)
        skew = rng.uniform(-0.6, 0.6)
        snow_depth = (top - s.base) * rng.uniform(0.25, 0.5)
        half = (top - s.base + 1.0) / min(left, right)

        def value(off, top=top, left=left, right=right, jag=jag):
            slope = np.where(off < 0, left, right)
            v = top - np.abs(off) * slope
            # a jagged crest: small ridged steps along the slope
            t = np.abs(off) * 2.4
            j = np.interp(t % 64, np.arange(64), jag)
            return v - 0.18 * (top - s.base) * j * C.smoothstep(0.0, 1.5, np.abs(off))

        off = _wrap_deg(hf.az - c)
        sel = np.abs(off) <= half
        if not sel.any():
            continue
        v = value(off[sel])
        win = v > hf.h[sel]
        idx = np.nonzero(sel)[0][win]
        hf.h[idx] = v[win]
        hf.apex_az[idx] = c
        hf.apex_el[idx] = top
        hf.skew[idx] = skew
        hf.snow[idx] = top - snow_depth
        hf.foot[idx] = s.base


def _add_trees(hf: _Heightfield, s: Shape, rng, round_crowns: bool) -> None:
    span = (s.az1 - s.az0) if not (s.az0 <= -180.0 and s.az1 >= 180.0) else 360.0
    sel = hf._range(s.az0, s.az1)
    hf.h[sel] = np.maximum(hf.h[sel], s.base)                  # the ground the trees stand on
    for _ in range(s.count):
        c = s.az0 + span * rng.uniform(0.0, 1.0)
        hgt = s.height * rng.uniform(0.55, 1.0)
        base = s.base + rng.uniform(-0.15, 0.15) * s.height
        if round_crowns:
            r = hgt * rng.uniform(0.35, 0.55)
            hf.bump(c, lambda o, b=base, h=hgt, r=r: b + h - r + np.sqrt(np.maximum(r * r - o * o, 0.0)), r)
        else:
            w = hgt * rng.uniform(0.18, 0.28)
            hf.bump(c, lambda o, b=base, h=hgt, w=w: b + h * (1.0 - np.abs(o) / w), w)


def _add_castle(hf: _Heightfield, s: Shape, rng) -> None:
    """A distant castle: curtain wall with crenellations, square towers,
    a keep with a conical roof, and a thin spire."""
    c = 0.5 * (s.az0 + s.az1)
    w = (s.az1 - s.az0) * 0.5
    H = s.height
    wall = s.base + 0.35 * H
    merlon = 0.06 * H
    hf.bump(c, lambda o: wall + merlon * (np.floor(o / (0.05 * H) * 2) % 2), w)
    for t in np.linspace(-w, w, 4):
        tw = 0.09 * H
        th = wall + rng.uniform(0.25, 0.4) * H
        hf.bump(c + t, lambda o, th=th: th + merlon * (np.abs(o) > tw * 0.4), tw)
        if rng.uniform() < 0.6:
            hf.bump(c + t, lambda o, th=th: th + 0.25 * H * (1.0 - np.abs(o) / (tw * 1.25)), tw * 1.25)
    kx = c + rng.uniform(-0.25, 0.25) * w
    kw = 0.16 * H
    kh = wall + 0.55 * H
    hf.bump(kx, lambda o: kh + merlon * (np.floor(o / (0.05 * H) * 2) % 2), kw)
    sx = kx + kw * 0.55
    hf.bump(sx, lambda o: kh + 0.5 * H * (1.0 - np.abs(o) / (0.06 * H)), 0.06 * H)


def _add_roofs(hf: _Heightfield, s: Shape, rng) -> None:
    """Harbour houses and warehouses: gable roofs with chimneys."""
    span = s.az1 - s.az0
    x = s.az0
    while x < s.az1:
        w = span / s.count * rng.uniform(0.6, 1.3)
        eave = s.base + s.height * rng.uniform(0.3, 0.5)
        ridge = eave + s.height * rng.uniform(0.45, 0.7)
        cx = x + w * 0.5
        hw = w * 0.5
        hf.bump(cx, lambda o, e=eave, r=ridge, hw=hw: e + (r - e) * (1.0 - np.abs(o) / hw), hw)
        if rng.uniform() < 0.6:
            ch = ridge + s.height * rng.uniform(0.1, 0.25)
            hf.bump(cx + hw * rng.uniform(-0.6, 0.6), lambda o, ch=ch: np.full(o.shape, ch), s.height * 0.06)
        x += w + span / s.count * rng.uniform(0.0, 0.25)


class _Strip:
    """Sprite strip (azimuth x elevation) for shapes with overhangs."""

    def __init__(self):
        self.rows = int(round((STRIP_EL[1] - STRIP_EL[0]) / STRIP_PX))
        self.im = Image.new("L", (STRIP_W * 2, self.rows * 2), 0)
        self.draw = ImageDraw.Draw(self.im)

    def xy(self, az: float, el: float) -> tuple[float, float]:
        x = ((-az) % 360.0) / STRIP_PX * 2.0            # image right = decreasing azimuth (as seen)
        y = (STRIP_EL[1] - el) / STRIP_PX * 2.0
        return x, y

    def line(self, pts, width_deg: float) -> None:
        w = max(1, int(round(width_deg / STRIP_PX * 2.0)))
        x0 = self.xy(*pts[0])[0]
        a0 = pts[0][0]
        # unwrapped x relative to the first point, so a line never spans the seam the long way
        xy = [(x0 - (a - a0) / STRIP_PX * 2.0, self.xy(a, e)[1]) for a, e in pts]
        for shift in (-STRIP_W * 2, 0, STRIP_W * 2):
            self.draw.line([(x + shift, y) for x, y in xy], fill=255, width=w, joint="curve")

    def done(self) -> np.ndarray:
        a = np.asarray(self.im, np.float32) / 255.0
        a = a.reshape(self.rows, 2, STRIP_W, 2).mean(axis=(1, 3))
        return a

    @staticmethod
    def sample(mask: np.ndarray, az: np.ndarray, el: np.ndarray) -> np.ndarray:
        rows = mask.shape[0]
        x = ((-az) % 360.0) / STRIP_PX - 0.5
        y = (STRIP_EL[1] - el) / STRIP_PX - 0.5
        inside = (y > -1) & (y < rows)
        out = np.zeros(az.shape, np.float32)
        if not inside.any():
            return out
        xs, ys = x[inside], np.clip(y[inside], 0, rows - 1.001)
        x0 = np.floor(xs)
        y0 = np.floor(ys)
        tx, ty = xs - x0, ys - y0
        xi = x0.astype(np.int64) % STRIP_W
        yi = y0.astype(np.int64)
        xj = (xi + 1) % STRIP_W
        yj = np.minimum(yi + 1, rows - 1)
        a = mask[yi, xi] + (mask[yi, xj] - mask[yi, xi]) * tx
        b = mask[yj, xi] + (mask[yj, xj] - mask[yj, xi]) * tx
        out[inside] = a + (b - a) * ty
        return out


def _draw_masts(strip: _Strip, s: Shape, rng) -> None:
    for i in range(s.count):
        az = s.az0 + (s.az1 - s.az0) * (i + rng.uniform(0.2, 0.8)) / s.count
        top = s.base + s.height * rng.uniform(0.7, 1.0)
        strip.line([(az, s.base - 1.0), (az, top)], 0.28)
        n_yards = int(rng.integers(2, 4))
        for k in range(n_yards):
            e = s.base + (top - s.base) * (0.45 + 0.5 * k / n_yards)
            half = (top - s.base) * (0.22 - 0.05 * k)
            tilt = rng.uniform(-0.1, 0.1)
            strip.line([(az - half, e - tilt), (az + half, e + tilt)], 0.16)
        # stays: thin rigging lines down to the deck
        strip.line([(az, top), (az + (top - s.base) * 0.5, s.base + 0.2)], 0.07)
        strip.line([(az, top), (az - (top - s.base) * 0.45, s.base + 0.2)], 0.07)


def _draw_deadtrees(strip: _Strip, s: Shape, rng) -> None:
    def branch(az, el, ang, length, width, depth):
        a2 = az + np.cos(ang) * length * 0.8
        e2 = el + np.sin(ang) * length
        strip.line([(az, el), (a2, e2)], width)
        if depth <= 0 or length < 0.15:
            return
        for _ in range(int(rng.integers(2, 4))):
            branch(a2, e2, ang + rng.uniform(-0.9, 0.9), length * rng.uniform(0.5, 0.72), width * 0.62,
                   depth - 1)

    for i in range(s.count):
        az = s.az0 + (s.az1 - s.az0) * (i + rng.uniform(0.1, 0.9)) / s.count
        hgt = s.height * rng.uniform(0.6, 1.0)
        trunk = hgt * rng.uniform(0.35, 0.5)
        lean = rng.uniform(-0.25, 0.25)
        strip.line([(az, s.base - 0.6), (az + lean * trunk, s.base + trunk)], hgt * 0.07)
        branch(az + lean * trunk, s.base + trunk, np.pi / 2 + lean, hgt - trunk, hgt * 0.05, 3)


class _SilLayer:
    def __init__(self, layer: Layer, name: str, index: int):
        self.layer = layer
        self.hf = _Heightfield()
        self.strip = None
        for k, s in enumerate(layer.shapes):
            rng = C.rng_for(f"sky/{name}/layer{index}/{k}/{s.seed or s.kind}")
            if s.kind == "hills":
                _add_hills(self.hf, s, rng)
            elif s.kind == "peaks":
                _add_peaks(self.hf, s, rng)
            elif s.kind in ("forest", "woods"):
                _add_trees(self.hf, s, rng, round_crowns=(s.kind == "woods"))
            elif s.kind == "castle":
                _add_castle(self.hf, s, rng)
            elif s.kind == "roofs":
                _add_roofs(self.hf, s, rng)
            elif s.kind in ("masts", "deadtrees"):
                if self.strip is None:
                    self.strip = _Strip()
                (_draw_masts if s.kind == "masts" else _draw_deadtrees)(self.strip, s, rng)
            else:
                raise ValueError(f"unknown silhouette shape {s.kind!r}")
        self.mask = self.strip.done() if self.strip is not None else None
        self.strip = None

    def paint(self, sky: np.ndarray, az: np.ndarray, el: np.ndarray, aa: np.ndarray, key_az: float) -> np.ndarray:
        L, hf = self.layer, self.hf
        pos = (az + 180.0) / 360.0 * HF_SAMPLES - 0.5
        h = np.interp(pos, np.arange(HF_SAMPLES), hf.h, period=HF_SAMPLES)
        alpha = C.smoothstep(h + aa, h - aa, el)
        if self.mask is not None:
            alpha = np.maximum(alpha, _Strip.sample(self.mask, az, el))
        on = alpha > 0
        if not on.any():
            return sky
        a, e, hh, aa_on = az[on], el[on], h[on], aa[on]
        depth = np.clip((hh - e) / L.depth, 0.0, 1.0)
        depth = np.where(hh < -45.0, 1.0, depth)            # sprites over open sky
        col = C.lerp(C.rgb(L.top), C.rgb(L.bottom), depth[:, None])
        col_idx = np.round(pos[on]).astype(np.int64) % HF_SAMPLES
        if L.lit is not None:
            apex_az = hf.apex_az[col_idx]
            apex_el = hf.apex_el[col_idx]
            peak = ~np.isnan(apex_az)
            if peak.any():
                off = _wrap_deg(a - np.nan_to_num(apex_az)) + hf.skew[col_idx] * (np.nan_to_num(apex_el) - e)
                toward = np.sign(_wrap_deg(key_az - np.nan_to_num(apex_az)))
                toward = np.where(toward == 0, 1.0, toward)
                w = np.maximum(aa_on * 1.2, 0.03)
                body = C.smoothstep(hf.foot[col_idx] - 0.6, hf.foot[col_idx] + 0.6, e)   # above the foot
                litf = C.smoothstep(-w, w, -off * toward) * peak * body                  # the face toward the light
                lit_col = C.lerp(C.rgb(L.lit), C.rgb(L.bottom), (depth ** 1.5)[:, None] * 0.6)
                col = C.lerp(col, lit_col, litf[:, None])
                if L.snow is not None:
                    snow_line = hf.snow[col_idx] + 0.35 * np.sin(a * 7.3) + 0.25 * np.sin(a * 17.9 + 1.0)
                    snow = C.smoothstep(snow_line - 0.08, snow_line + 0.08, e) * peak
                    snow_col = C.lerp(C.rgb(L.snow_shadow or L.top), C.rgb(L.snow), litf[:, None])
                    col = C.lerp(col, snow_col, snow[:, None])
        if L.rim_strength > 0:
            facing = np.clip(np.cos(np.deg2rad(a - key_az)), 0.0, 1.0) ** 2
            rim = C.smoothstep(0.35, 0.0, hh - e) * facing * L.rim_strength
            col = C.lerp(col, C.rgb(L.rim), rim[:, None])
        out = sky.copy()
        out[on] = sky[on] + (col - sky[on]) * alpha[on][:, None]
        return out


# ===========================================================================
# The painter
# ===========================================================================

class PaintedSky:
    """Evaluates a SkyDef for arrays of unit directions (N, 3)."""

    def __init__(self, sky: SkyDef):
        self.d = sky
        self.key = _unit(sky.key_az, sky.key_el)
        self.cloud_fields = []
        for i, cl in enumerate(sky.clouds):
            rng = C.rng_for(f"sky/{sky.name}/clouds{i}")
            base = N.spectral(rng, 512, 512, beta=cl.beta, aniso=(1.0, cl.stretch))
            detail = N.spectral(rng, 512, 512, beta=2.2, aniso=(1.0, cl.stretch))
            self.cloud_fields.append(_Field2D(base + 0.22 * detail))
        self.noise = N.Noise3(C.rng_for(f"sky/{sky.name}/noise3"))
        self.layers = [_SilLayer(L, sky.name, i) for i, L in enumerate(sky.layers)]

    # -- pieces --------------------------------------------------------------
    def gradient(self, az, el):
        g = self.d.gradient
        e = np.clip(el, 0.0, 90.0)
        tw = C.ramp(e, [(p, c) for p, c in g.toward])
        aw = C.ramp(e, [(p, c) for p, c in g.away])
        f = (0.5 + 0.5 * np.cos(np.deg2rad(az - self.d.key_az))) ** g.spread
        col = C.lerp(aw, tw, f[:, None])
        below = C.smoothstep(0.0, -1.0, el)
        return _over(col, C.rgb(g.ground), below)

    def bodies(self, sky, d, aa_rad):
        """Discs (under the clouds; their glows are added over the clouds)."""
        for b in self.d.bodies:
            c = _unit(b.az, b.el)
            cs = np.clip(d @ c, -1.0, 1.0)
            ang = np.arccos(cs)                                # radians
            r = np.deg2rad(b.radius)
            disc = C.smoothstep(r + aa_rad, r - aa_rad, ang)
            if b.moon:
                # local disc coordinates
                up = np.array([0, 0, 1], np.float32)
                e1 = np.cross(up, c)
                e1 /= np.linalg.norm(e1)
                e2 = np.cross(c, e1)
                x = (d @ e1) / r                               # -1..1 across the disc (left ->)
                y = (d @ e2) / r
                rr = np.clip(x * x + y * y, 0.0, 1.0)
                nz = np.sqrt(1.0 - rr)
                pa = np.deg2rad(b.phase_angle)
                lx, ly = -np.cos(pa), np.sin(pa)
                ph = b.phase * np.pi
                ldir = np.array([lx * np.sin(ph), ly * np.sin(ph), np.cos(ph)])
                lam = np.clip(x * ldir[0] + y * ldir[1] + nz * ldir[2], 0.0, 1.0)
                shade = 0.12 + 0.88 * C.smoothstep(0.0, 0.25, lam)
                mare = self.noise.fbm(x * 1.5 + 3.0, y * 1.5 - 7.0, np.full(x.shape, 0.5, np.float32), octaves=3)
                shade = shade * (1.0 - 0.2 * C.smoothstep(0.45, 0.65, mare)) * (0.8 + 0.2 * nz)
                col = C.rgb(b.colour)[None, :] * shade[:, None]
                sky = sky + (col - sky) * (disc * (1.0 - 0.6 * b.veiled))[:, None]
            else:
                sky = _over(sky, C.rgb(b.colour), disc * (1.0 - 0.75 * b.veiled))
        return sky

    def glows(self, sky, d):
        for b in self.d.bodies:
            c = _unit(b.az, b.el)
            ang = np.rad2deg(np.arccos(np.clip(d @ c, -1.0, 1.0)))
            wide = np.exp(-ang / b.glow_width)
            tight = np.exp(-ang / (b.radius * 2.2)) * b.corona
            col = C.rgb(b.glow)[None, :] * wide[:, None] + C.rgb(b.colour)[None, :] * tight[:, None] * 0.6
            sky = sky + col * (1.0 - sky)                       # screen blend
        return sky

    def stars(self, sky, d, el, az, aa_rad, band_v):
        st = self.d.stars
        fade = C.smoothstep(0.0, st.horizon_fade, el)
        if st.dawn_fade > 0:
            toward = (0.5 + 0.5 * np.cos(np.deg2rad(az - self.d.key_az))) ** 2
            fade = fade * (1.0 - st.dawn_fade * toward * C.smoothstep(60.0, 5.0, el))
        add = np.zeros_like(sky)
        base_px = (np.pi / 2) / PAINTED_FACE_SIZE
        grids = [  # K, probability, size (texels), brightness, glint
            (150.0, 0.55, 0.45, 0.30, 0.0),
            (60.0, 0.55, 0.6, 0.65, 0.0),
            (18.0, 0.45, 0.9, 1.0, 1.0),
        ]
        for gi, (K, prob, size, bright, glint) in enumerate(grids):
            p = d * K
            cell = np.floor(p)
            ix, iy, iz = cell[:, 0], cell[:, 1], cell[:, 2]
            h0 = _hash01(ix, iy, iz, gi * 11 + 1)
            jit = np.stack([_hash01(ix, iy, iz, gi * 11 + 2 + k) for k in range(3)], 1) * 0.6 + 0.2
            sp = cell + jit
            sdir = sp / np.linalg.norm(sp, axis=1, keepdims=True)
            # the star must lie in its own cell, away from the cell's sides
            q = sdir * K - cell
            margin = np.min(np.minimum(q, 1.0 - q), axis=1)
            pr = prob * st.density * (1.0 + 1.5 * band_v)
            exists = (h0 < pr) & (margin > 0.12)
            mag = _hash01(ix, iy, iz, gi * 11 + 6)
            lum = bright * (0.25 + 0.75 * mag ** 3) * st.brightness
            sig = np.sqrt((size * base_px) ** 2 + (0.5 * aa_rad) ** 2)
            dist = np.linalg.norm(d - sdir, axis=1)
            g = np.exp(-0.5 * (dist / sig) ** 2) * (size * base_px / sig) ** 2
            if glint:
                big = mag > 0.6
                spike = np.zeros_like(g)
                if big.any():
                    up = np.array([0, 0, 1], np.float32)
                    t1 = np.cross(up[None, :], sdir)
                    t1 /= np.maximum(np.linalg.norm(t1, axis=1, keepdims=True), 1e-6)
                    t2 = np.cross(sdir, t1)
                    off = d - sdir
                    u = np.abs(np.sum(off * t1, axis=1)) / base_px
                    v = np.abs(np.sum(off * t2, axis=1)) / base_px
                    spike = (np.exp(-u / 2.2) * np.exp(-(v / 0.45) ** 2) +
                             np.exp(-v / 2.2) * np.exp(-(u / 0.45) ** 2)) * 0.45 * big
                g = g + spike
            tint_t = _hash01(ix, iy, iz, gi * 11 + 7)
            tint = C.ramp(tint_t, [(0.0, (170, 190, 255)), (0.55, (240, 240, 255)), (0.85, (255, 236, 200)),
                                   (1.0, (255, 200, 160))])
            add += tint * (g * lum * exists * fade)[:, None]
        return sky + add * (1.0 - 0.5 * sky)

    def band(self, d):
        b = self.d.band
        if b is None:
            return None, np.zeros(d.shape[0], np.float32)
        nrm = _unit(b.pole_az, b.pole_el)
        off = np.rad2deg(np.arcsin(np.clip(d @ nrm, -1, 1)))
        core = np.exp(-(off / b.width) ** 2)
        n1 = self.noise.fbm(d[:, 0] * 3.0 + 5.0, d[:, 1] * 3.0, d[:, 2] * 3.0, octaves=5, gain=0.55)
        n2 = self.noise.fbm(d[:, 0] * 7.0 - 2.0, d[:, 1] * 7.0 + 9.0, d[:, 2] * 7.0, octaves=4)
        cloud = core * (0.35 + 0.9 * C.smoothstep(0.35, 0.72, n1))
        dust = np.exp(-(off / (b.width * 0.45)) ** 2) * C.smoothstep(0.5, 0.68, n2) * b.dust
        v = np.clip(cloud * (1.0 - dust), 0.0, 1.5)
        return v, core

    def apply_band(self, sky, v, el):
        b = self.d.band
        col = C.lerp(C.rgb(b.edge), C.rgb(b.core), C.smoothstep(0.3, 1.0, v)[:, None])
        a = v * b.strength * C.smoothstep(0.0, 15.0, el)
        return sky + col * a[:, None] * (1.0 - sky)

    def aurora(self, sky, d, el):
        au = self.d.aurora
        zc = np.maximum(d[:, 2], 0.03)
        px, py = d[:, 0] / zc, d[:, 1] / zc
        acc = np.zeros_like(sky)
        samples = 18
        alts = np.linspace(au.base, au.top, samples)
        dz = (au.top - au.base) / samples
        for c in au.curtains:
            r = np.deg2rad(c.rotation)
            cr, sr = np.cos(r), np.sin(r)
            for z in alts:
                x = (cr * px + sr * py) * z
                y = (-sr * px + cr * py) * z
                f = c.offset + c.amp * np.sin(c.freq * x + c.phase) + 0.35 * c.amp * np.sin(2.7 * c.freq * x + 1.3 * c.phase)
                fd = c.amp * c.freq * np.cos(c.freq * x + c.phase)
                dist = np.abs(y - f) / np.sqrt(1.0 + fd * fd)
                m = np.exp(-(dist / au.width) ** 2)
                if not (m > 1e-3).any():
                    continue
                rays = 1.0 - au.rays + au.rays * (0.5 + 0.5 * np.sin(x * 23.0 + np.sin(x * 7.1) * 2.0)) * \
                    (0.6 + 0.4 * np.sin(x * 61.0 + 1.7))
                t = (z - au.base) / (au.top - au.base)
                prof = np.exp(-t * 2.6) * C.smoothstep(0.0, 0.06, t + 0.03)
                col = C.ramp(np.full(1, t), [(0.0, au.low), (0.35, au.mid), (1.0, au.high)])[0]
                w = m * rays * prof * dz * c.brightness * 1.6
                acc += col[None, :] * w[:, None]
        fade = C.smoothstep(1.0, 12.0, el)
        acc *= (au.strength * fade)[:, None]
        return sky + acc * (1.0 - 0.6 * sky)

    def clouds(self, sky, d, el, az, aa_rad, base_sky, idx: int):
        cl = self.d.clouds[idx]
        fld = self.cloud_fields[idx]
        n = fld.n
        zc = np.maximum(d[:, 2], 0.012)
        px, py = d[:, 0] / zc, d[:, 1] / zc
        w = np.deg2rad(cl.wind)
        cw, sw = np.cos(w), np.sin(w)
        u = (cw * px + sw * py) / cl.scale * n + 97.0 * (idx + 1)
        v = (-sw * px + cw * py) / cl.scale * n + 31.0 * (idx + 1)
        foot = aa_rad / (zc * zc) / cl.scale * n                 # texels of the tile under one pixel
        lod = np.log2(np.maximum(foot, 1.0))
        F = fld.sample(u, v, lod)
        # light direction in the rotated plane
        if cl.under_lit > 0:
            lx, ly = 0.0, 0.0
        else:
            ka = np.deg2rad(self.d.key_az)
            kx, ky = np.cos(ka), np.sin(ka)
            lx, ly = cw * kx + sw * ky, -sw * kx + cw * ky
        step = 5.0 * np.exp2(lod)
        F2 = fld.sample(u + lx * step, v + ly * step, lod)
        soft = cl.softness + 0.12 * lod
        cov = C.smoothstep(cl.coverage - soft, cl.coverage + soft, F)
        thick = np.clip((F - cl.coverage) / 1.6, 0.0, 1.0)
        light_flat = 0.8 - 0.5 * np.clip(np.sin(np.deg2rad(self.d.key_el)), 0.0, 1.0)
        emboss = np.clip(0.5 + (F - F2) * cl.light_gain * light_flat, 0.0, 1.0)
        lit = np.clip(0.65 * emboss + 0.35 * (1.0 - thick) + cl.thin_bright * (1.0 - cov) * 0.5, 0.0, 1.0)
        if cl.under_lit > 0:
            low = C.smoothstep(55.0, 4.0, el)
            under = np.clip(0.35 + 0.65 * thick, 0.0, 1.0) * (0.08 + 0.92 * low)
            lit = C.lerp(lit, under, cl.under_lit)
        lit = _terrace(lit, cl.steps)
        col = C.lerp(C.rgb(cl.shade), C.rgb(cl.lit), lit[:, None])
        # forward scatter: thin parts near the key light glow
        cs = np.clip(d @ self.key, -1.0, 1.0)
        ang = np.rad2deg(np.arccos(cs))
        scatter = np.exp(-ang / cl.rim_width) * (1.0 - 0.7 * thick)
        col = col + C.rgb(cl.rim)[None, :] * scatter[:, None] * (1.0 - col) * 0.9
        # distance: cloud melts into the sky colour toward the horizon
        dist = 1.0 / zc
        haze = 1.0 - np.exp(-cl.haze * (dist - 1.0))
        col = C.lerp(col, base_sky, (0.85 * haze)[:, None])
        alpha = cov * cl.opacity * C.smoothstep(0.0, cl.fade_el, el)
        return sky + (col - sky) * alpha[:, None]

    def rays(self, sky, d, el):
        r = self.d.rays
        c = self.key
        up = np.array([0, 0, 1], np.float32)
        e1 = np.cross(up, c)
        e1 /= np.linalg.norm(e1)
        e2 = np.cross(c, e1)
        phi = np.arctan2(d @ e2, d @ e1)
        ang = np.rad2deg(np.arccos(np.clip(d @ c, -1, 1)))
        rng = C.rng_for(f"sky/{self.d.name}/rays")
        s = np.zeros_like(phi)
        for k in range(1, 6):
            s += rng.uniform(0.4, 1.0) / k * np.sin(k * r.count * 0.5 * phi + rng.uniform(0, 2 * np.pi))
        streak = C.smoothstep(0.2, 0.9, s)
        below = C.smoothstep(0.2, -0.6, np.sin(phi))          # the fan points down, away from the zenith
        fall = C.smoothstep(r.length, r.length * 0.15, ang) * C.smoothstep(0.0, 4.0, ang)
        a = streak * below * fall * r.strength
        return sky + C.rgb(r.colour)[None, :] * a[:, None] * (1.0 - sky)

    def smoke(self, sky, d, el, az):
        sm = self.d.smoke
        n = self.noise.fbm(d[:, 0] * 6.0 + 1.0, d[:, 1] * 6.0 - 3.0, d[:, 2] * 4.0, octaves=4, gain=0.55)
        n2 = self.noise.fbm(d[:, 0] * 15.0, d[:, 1] * 15.0 + 4.0, d[:, 2] * 15.0, octaves=3)
        total = np.zeros(d.shape[0], np.float32)
        for (a0, width, lean, top) in sm.columns:
            t = np.clip(el / top, 0.0, 1.0)
            centre = a0 + lean * t ** 1.6
            wd = width * (1.0 + 2.2 * t)
            off = np.abs(_wrap_deg(az - centre)) * np.cos(np.deg2rad(el)) / wd
            off = off + (n - 0.5) * 1.4 + (n2 - 0.5) * 0.4
            dens = C.smoothstep(1.0, 0.25, off) * C.smoothstep(top, top * 0.55, el) * C.smoothstep(-2.0, 0.5, el)
            total = np.maximum(total, dens)
        total = _terrace(total, 3, 0.4)
        col = C.lerp(C.rgb(sm.lit), C.rgb(sm.dark), C.smoothstep(0.0, 30.0, el)[:, None] *
                     (0.6 + 0.4 * n)[:, None])
        return sky + (col - sky) * (total * sm.opacity)[:, None]

    def embers(self, sky, d, el, aa_rad):
        em = self.d.embers
        base_px = (np.pi / 2) / PAINTED_FACE_SIZE
        add = np.zeros_like(sky)
        for gi, (K, prob, size) in enumerate([(70.0, 0.008, 0.55), (26.0, 0.035, 0.8)]):
            p = d * K
            cell = np.floor(p)
            ix, iy, iz = cell[:, 0], cell[:, 1], cell[:, 2]
            h0 = _hash01(ix, iy, iz, 900 + gi)
            jit = np.stack([_hash01(ix, iy, iz, 910 + gi * 3 + k) for k in range(3)], 1) * 0.6 + 0.2
            sp = cell + jit
            sdir = sp / np.linalg.norm(sp, axis=1, keepdims=True)
            q = sdir * K - cell
            margin = np.min(np.minimum(q, 1.0 - q), axis=1)
            exists = (h0 < prob * em.density) & (margin > 0.15)
            heat = _hash01(ix, iy, iz, 920 + gi)
            off = d - sdir
            # streaks: drifting upward, so elongate along the vertical
            vert = off[:, 2]
            hor = np.sqrt(np.maximum(np.sum(off * off, axis=1) - vert * vert, 0.0))
            sig = np.sqrt((size * base_px) ** 2 + (0.5 * aa_rad) ** 2)
            g = np.exp(-0.5 * ((hor / sig) ** 2 + (vert / (sig * 2.2)) ** 2)) * (size * base_px / sig) ** 2
            col = C.lerp(C.rgb(em.colour)[None, :], C.rgb(em.hot)[None, :], heat[:, None] ** 2)
            vis = C.smoothstep(-1.0, 3.0, el) * C.smoothstep(em.max_el, em.max_el - 10.0, el)
            add += col * (g * exists * vis * em.brightness * (0.4 + 0.6 * heat))[:, None]
        return sky + add * (1.0 - 0.4 * sky)

    def mist(self, sky, el, az, m: Mist, k: int):
        a = np.deg2rad(az)
        rng = C.rng_for(f"sky/{self.d.name}/mist{k}")
        wav = np.zeros_like(a)
        for j in range(1, 9):
            wav += rng.uniform(0.3, 1.0) / j * np.sin(j * a + rng.uniform(0, 2 * np.pi))
        centre = m.el + 0.35 * m.thickness * wav
        x = (el - centre) / m.thickness
        prof = np.exp(-x * x) * (0.65 + 0.35 * np.sin(a * 5.0 + wav * 2.0))
        return _over(sky, C.rgb(m.colour), prof * m.opacity)

    def horizon_glow(self, sky, el, az):
        colour, strength, width = self.d.horizon_glow
        f = (0.5 + 0.5 * np.cos(np.deg2rad(az - self.d.key_az))) ** 3
        prof = np.exp(-np.maximum(el, 0.0) / width) * C.smoothstep(-2.0, 0.5, el)
        return sky + C.rgb(colour)[None, :] * (f * prof * strength)[:, None] * (1.0 - sky)

    # -- the whole sky -------------------------------------------------------
    def __call__(self, d: np.ndarray, aa_rad: np.ndarray) -> np.ndarray:
        s = self.d
        el = np.rad2deg(np.arcsin(np.clip(d[:, 2], -1.0, 1.0)))
        az = np.rad2deg(np.arctan2(d[:, 1], d[:, 0]))
        aa_deg = np.rad2deg(aa_rad) * 0.7
        sky = self.gradient(az, el)
        if s.horizon_glow is not None:
            sky = self.horizon_glow(sky, el, az)
        band_v, band_core = self.band(d)
        if band_v is not None:
            sky = self.apply_band(sky, band_v, el)
        if s.stars is not None:
            sky = self.stars(sky, d, el, az, aa_rad, band_core)
        if s.aurora is not None:
            sky = self.aurora(sky, d, el)
        sky = self.bodies(sky, d, aa_rad)
        base_sky = sky.copy()
        for i in range(len(s.clouds)):
            sky = self.clouds(sky, d, el, az, aa_rad, base_sky, i)
        sky = self.glows(sky, d)
        if s.rays is not None:
            sky = self.rays(sky, d, el)
        if s.smoke is not None:
            sky = self.smoke(sky, d, el, az)
        if s.embers is not None:
            sky = self.embers(sky, d, el, aa_rad)
        for k, m in enumerate(s.mists):
            if m.after < 0:
                sky = self.mist(sky, el, az, m, k)
        for i, layer in enumerate(self.layers):
            sky = layer.paint(sky, az, el, aa_deg, s.key_az)
            for k, m in enumerate(s.mists):
                if m.after == i:
                    sky = self.mist(sky, el, az, m, k)
        # the ground well below the horizon (the dn face): one quiet colour
        sky = _over(sky, C.rgb(s.gradient.ground), C.smoothstep(-1.5, -10.0, el))
        return np.clip(sky, 0.0, 1.0)


def _all_directions(n: int) -> tuple[np.ndarray, np.ndarray]:
    """Directions (6*n*n, 3) of every texel in FACES order and the angular
    size of each texel (radians)."""
    dirs, sizes = [], []
    for f in FACES:
        d = face_directions(f, n)
        F = np.array(FACE_BASIS[f][0], np.float32)
        fd = np.abs(d @ F)
        dirs.append(d.reshape(-1, 3))
        sizes.append(((2.0 / n) * fd ** 1.5).reshape(-1))
    return np.concatenate(dirs), np.concatenate(sizes)


def paint_faces(sky: SkyDef, n: int = PAINTED_FACE_SIZE) -> dict[str, np.ndarray]:
    """The six faces of a painted sky as float RGB arrays (n, n, 3)."""
    painter = PaintedSky(sky)
    d, px = _all_directions(n)
    out = np.empty((d.shape[0], 3), np.float32)
    chunk = n * n
    for i in range(0, d.shape[0], chunk):
        out[i:i + chunk] = painter(d[i:i + chunk], px[i:i + chunk])
    return {f: out[k * chunk:(k + 1) * chunk].reshape(n, n, 3) for k, f in enumerate(FACES)}


def preview_cross(faces: dict[str, np.ndarray], cell: int = 96) -> Image.Image:
    """Horizontal cross (documentation): row 1 up over ft, row 2 lf ft rt bk
    around the horizon, row 3 dn under ft."""
    def small(f):
        return Image.fromarray(C.to_u8(faces[f])).resize((cell, cell), Image.Resampling.BOX)

    sheet = Image.new("RGB", (cell * 4, cell * 3), (16, 16, 20))
    # the up face is stored with +X at its top (facing -X); rotate so ft is below it
    sheet.paste(small("up").transpose(Image.Transpose.ROTATE_180), (cell, 0))
    for i, f in enumerate(["lf", "ft", "rt", "bk"]):
        sheet.paste(small(f), (i * cell, cell))
    sheet.paste(small("dn"), (cell, 2 * cell))
    return sheet


# ===========================================================================
# The five map skies (PREALPHA_PLAN 4.3)
# ===========================================================================

SKY_GOLD = SkyDef(
    name="sky_gold",
    key_az=140.0, key_el=20.0,
    gradient=Gradient(
        toward=((0, (255, 214, 150)), (4, (250, 196, 136)), (12, (232, 186, 150)), (28, (150, 160, 196)),
                (55, (90, 128, 190)), (90, (70, 112, 184))),
        away=((0, (214, 196, 196)), (5, (184, 184, 204)), (16, (140, 160, 204)), (40, (98, 134, 194)),
              (90, (70, 112, 184))),
        spread=1.4, ground=(70, 66, 60)),
    light=light_toward(140.0, 20.0, 240, (255, 214, 160), 120, (150, 168, 210)),
    bodies=(Body(140.0, 20.0, 1.5, (255, 250, 228), glow=(255, 170, 80), glow_width=16.0, corona=1.0),),
    clouds=(
        # high cirrus streaks overhead, catching orange and pink light
        Clouds(scale=9.0, coverage=0.55, shade=(196, 150, 170), lit=(255, 216, 182), rim=(255, 200, 130),
               softness=0.5, beta=3.0, stretch=5.0, wind=35.0, opacity=0.8, light_gain=1.8, steps=4,
               haze=0.12, fade_el=6.0, rim_width=22.0),
        # scattered altocumulus with bright orange rims
        Clouds(scale=3.6, coverage=0.8, shade=(150, 128, 156), lit=(255, 200, 150), rim=(255, 180, 110),
               softness=0.25, beta=3.4, stretch=1.6, wind=20.0, opacity=0.95, light_gain=2.4, steps=4,
               haze=0.22, fade_el=3.0, rim_width=18.0),
    ),
    layers=(
        Layer((Shape("hills", base=0.8, height=5.0, seed="far"),), top=(178, 160, 176), bottom=(196, 176, 172),
              depth=3.0, rim=(255, 210, 150), rim_strength=0.35),
        Layer((Shape("hills", base=0.3, height=3.4, seed="mid"),
               Shape("castle", az0=-40.0, az1=-25.0, base=2.0, height=6.5, seed="castle"),
               Shape("woods", az0=60.0, az1=120.0, base=1.2, height=1.0, count=60, seed="copse")),
              top=(124, 112, 134), bottom=(140, 126, 130), depth=3.0, rim=(255, 196, 130), rim_strength=0.5),
        Layer((Shape("woods", base=-0.6, height=1.5, count=420, seed="near"),),
              top=(64, 66, 70), bottom=(78, 74, 70), depth=2.0, rim=(240, 170, 100), rim_strength=0.45),
    ),
    mists=(Mist(1.0, 1.4, (236, 206, 176), 0.35, after=0), Mist(0.0, 1.0, (210, 190, 176), 0.3, after=1)),
)

SKY_MIRE = SkyDef(
    name="sky_mire",
    key_az=60.0, key_el=38.0,
    gradient=Gradient(
        toward=((0, (214, 222, 212)), (10, (206, 216, 208)), (40, (196, 210, 206)), (90, (168, 186, 188))),
        away=((0, (190, 202, 198)), (10, (182, 196, 194)), (40, (176, 192, 194)), (90, (168, 186, 188))),
        spread=1.2, ground=(70, 80, 72)),
    light=light_toward(60.0, 38.0, 130, (222, 230, 214), 170, (170, 188, 184)),
    bodies=(Body(60.0, 38.0, 2.2, (250, 252, 236), glow=(240, 244, 226), glow_width=14.0, corona=1.0,
                 veiled=0.6),),
    clouds=(
        # the bright deck: layered grey-teal with pale breaks
        Clouds(scale=7.0, coverage=-0.4, shade=(100, 122, 126), lit=(226, 230, 220), rim=(250, 252, 238),
               softness=0.4, beta=3.4, stretch=1.4, wind=-20.0, opacity=0.97, light_gain=2.0, steps=5,
               haze=0.18, fade_el=2.0, rim_width=26.0, thin_bright=0.6),
        # lower scud: darker wisps drifting under the deck
        Clouds(scale=3.0, coverage=0.9, shade=(96, 112, 114), lit=(170, 182, 178), rim=(220, 226, 214),
               softness=0.4, beta=3.0, stretch=3.0, wind=-28.0, opacity=0.7, light_gain=1.4, steps=3,
               haze=0.3, fade_el=3.0),
    ),
    rays=Rays((250, 250, 230), strength=0.22, count=11, length=55.0),
    layers=(
        Layer((Shape("woods", base=0.0, height=2.6, count=200, seed="far"),
               Shape("forest", base=0.0, height=3.4, count=260, seed="farpines")),
              top=(150, 166, 160), bottom=(176, 188, 182), depth=2.5),
        Layer((Shape("woods", az0=-180.0, az1=-40.0, base=-0.8, height=2.2, count=120, seed="mid"),
               Shape("forest", az0=20.0, az1=180.0, base=-0.8, height=2.6, count=160, seed="midpines")),
              top=(104, 118, 112), bottom=(126, 140, 134), depth=2.5),
        Layer((Shape("hills", base=-1.4, height=1.2, seed="bank"),
               Shape("deadtrees", az0=-170.0, az1=170.0, base=-0.4, height=9.0, count=9, seed="dead")),
              top=(56, 64, 60), bottom=(62, 72, 66), depth=2.0),
    ),
    mists=(Mist(0.5, 1.6, (214, 224, 218), 0.55, after=0), Mist(0.0, 1.2, (204, 214, 208), 0.5, after=1),
           Mist(-0.6, 0.9, (190, 202, 196), 0.35, after=2)),
)

SKY_STARS = SkyDef(
    name="sky_stars",
    key_az=35.0, key_el=40.0,
    gradient=Gradient(
        toward=((0, (46, 44, 88)), (8, (32, 32, 74)), (30, (16, 18, 48)), (90, (8, 9, 26))),
        away=((0, (34, 30, 66)), (8, (24, 22, 58)), (30, (13, 14, 40)), (90, (8, 9, 26))),
        spread=1.5, ground=(12, 12, 22)),
    light=light_toward(35.0, 40.0, 110, (170, 186, 255), 70, (70, 70, 130)),
    bodies=(Body(35.0, 40.0, 9.0, (226, 232, 246), glow=(80, 100, 180), glow_width=9.0, corona=0.45,
                 moon=True, phase=0.3, phase_angle=-20.0),
            Body(-60.0, 55.0, 2.0, (255, 206, 196), glow=(120, 60, 90), glow_width=5.0, corona=0.5,
                 moon=True, phase=0.4, phase_angle=200.0)),
    stars=Stars(brightness=1.15, density=1.0, horizon_fade=8.0),
    band=Band(pole_az=-110.0, pole_el=30.0, width=13.0, core=(176, 150, 255), edge=(70, 60, 170),
              strength=0.55, dust=0.55),
    clouds=(Clouds(scale=8.0, coverage=1.0, shade=(36, 40, 80), lit=(150, 160, 210), rim=(190, 200, 255),
                   softness=0.5, beta=3.0, stretch=3.0, wind=70.0, opacity=0.55, light_gain=1.6, steps=3,
                   haze=0.35, fade_el=10.0, rim_width=18.0),),
    layers=(
        Layer((Shape("peaks", base=-0.5, height=5.0, count=26, seed="range"),), top=(30, 32, 64),
              bottom=(22, 24, 48), depth=3.0, lit=(52, 56, 98), snow=(120, 130, 180), snow_shadow=(50, 54, 96)),
        Layer((Shape("forest", base=-0.8, height=1.6, count=500, seed="pines"),), top=(10, 12, 24),
              bottom=(12, 14, 26), depth=2.0),
    ),
    mists=(Mist(0.2, 1.0, (60, 62, 110), 0.35, after=0),),
)

SKY_EMBER = SkyDef(
    name="sky_ember",
    key_az=-120.0, key_el=4.0,
    gradient=Gradient(
        toward=((0, (255, 140, 50)), (5, (220, 86, 34)), (18, (156, 50, 28)), (45, (120, 38, 24)),
                (90, (100, 32, 24))),
        away=((0, (180, 70, 34)), (5, (150, 52, 30)), (18, (124, 40, 26)), (45, (108, 34, 23)),
              (90, (100, 32, 24))),
        spread=1.2, ground=(26, 12, 10)),
    light=light_toward(-120.0, 70.0, 150, (255, 150, 90), 90, (170, 70, 50)),
    clouds=(
        Clouds(scale=6.0, coverage=0.15, shade=(36, 16, 16), lit=(255, 124, 52), rim=(255, 170, 80),
               softness=0.35, beta=3.3, stretch=1.5, wind=-50.0, opacity=0.95, light_gain=1.6, steps=4,
               under_lit=0.85, haze=0.2, fade_el=2.0, rim_width=20.0, thin_bright=0.0),
        Clouds(scale=2.6, coverage=0.45, shade=(30, 14, 14), lit=(220, 80, 36), rim=(255, 150, 70),
               softness=0.35, beta=3.0, stretch=2.2, wind=-70.0, opacity=0.75, light_gain=1.2, steps=3,
               under_lit=0.9, haze=0.25, fade_el=3.0, thin_bright=0.0),
    ),
    smoke=Smoke(columns=((-120.0, 3.6, -14.0, 75.0), (-60.0, 2.4, 10.0, 50.0), (40.0, 3.0, -18.0, 65.0),
                         (150.0, 2.2, 8.0, 45.0)),
                dark=(30, 18, 18), lit=(200, 84, 40), opacity=0.95),
    embers=Embers(density=1.0, brightness=1.4),
    horizon_glow=((255, 120, 40), 0.55, 6.0),
    layers=(
        Layer((Shape("peaks", base=-0.5, height=9.0, count=22, seed="far"),), top=(92, 34, 28),
              bottom=(120, 46, 30), depth=6.0, lit=(150, 60, 36), rim=(255, 140, 60), rim_strength=0.4),
        Layer((Shape("peaks", base=-1.5, height=6.0, count=30, seed="near"),), top=(14, 8, 8),
              bottom=(20, 10, 9), depth=4.0, lit=(34, 16, 12), rim=(255, 110, 40), rim_strength=0.8),
    ),
    mists=(Mist(0.6, 1.6, (200, 80, 40), 0.35, after=0),),
)

SKY_AURORA = SkyDef(
    name="sky_aurora",
    key_az=110.0, key_el=-6.0,
    gradient=Gradient(
        toward=((0, (250, 214, 150)), (3, (224, 190, 150)), (9, (120, 130, 160)), (25, (42, 62, 108)),
                (60, (18, 30, 66)), (90, (12, 20, 50))),
        away=((0, (64, 78, 114)), (6, (44, 58, 98)), (25, (26, 40, 80)), (60, (16, 26, 60)), (90, (12, 20, 50))),
        spread=2.0, ground=(40, 48, 62)),
    light=light_toward(110.0, 50.0, 120, (180, 210, 235), 110, (90, 120, 160)),
    stars=Stars(brightness=0.9, density=0.8, horizon_fade=14.0, dawn_fade=0.85),
    aurora=Aurora(curtains=(Curtain(offset=0.15, rotation=20.0, amp=0.45, freq=1.1, phase=0.4, brightness=1.0),
                            Curtain(offset=-0.9, rotation=10.0, amp=0.35, freq=1.6, phase=2.0, brightness=0.7),
                            Curtain(offset=1.4, rotation=35.0, amp=0.5, freq=0.8, phase=4.1, brightness=0.6)),
                  width=0.09, strength=1.35),
    clouds=(Clouds(scale=5.0, coverage=1.3, shade=(44, 58, 98), lit=(140, 140, 176), rim=(255, 200, 150),
                   softness=0.45, beta=3.2, stretch=4.0, wind=-15.0, opacity=0.45, light_gain=1.6, steps=3,
                   haze=0.25, fade_el=3.0, rim_width=25.0),),
    horizon_glow=((255, 210, 140), 0.35, 4.0),
    layers=(
        Layer((Shape("peaks", base=-0.5, height=8.0, count=24, seed="range"),), top=(150, 160, 186),
              bottom=(104, 114, 142), depth=5.0, lit=(214, 206, 214), snow=(244, 236, 236),
              snow_shadow=(140, 154, 190)),
        Layer((Shape("peaks", base=-1.0, height=4.0, count=30, seed="hills"),), top=(78, 90, 120),
              bottom=(64, 74, 100), depth=3.0, lit=(150, 156, 180), snow=(210, 214, 228),
              snow_shadow=(92, 106, 140)),
        Layer((Shape("hills", base=-0.9, height=0.5, seed="quay"),
               Shape("roofs", az0=-150.0, az1=-40.0, base=-1.0, height=3.0, count=22, seed="town"),
               Shape("masts", az0=-30.0, az1=30.0, base=0.0, height=11.0, count=4, seed="ships"),
               Shape("roofs", az0=150.0, az1=179.0, base=-1.0, height=2.0, count=4, seed="shed")),
              top=(18, 22, 34), bottom=(20, 24, 36), depth=2.0, rim=(240, 200, 150), rim_strength=0.5),
    ),
    mists=(Mist(0.3, 1.0, (190, 186, 190), 0.3, after=0),),
)

SKIES: dict[str, SkyDef] = {s.name: s for s in (SKY_GOLD, SKY_MIRE, SKY_STARS, SKY_EMBER, SKY_AURORA)}

#: light_environment values matching each sky (README, "Sky cubemap", table).
SKY_LIGHTS: dict[str, SunLight] = {name: s.light for name, s in SKIES.items()}


def _save_painted(name: str) -> list[str]:
    faces = paint_faces(SKIES[name])
    written = []
    for f in FACES:
        path = C.out_path("textures", "sky", f"{name}_{f}.png")
        C.save_png(Image.fromarray(C.to_u8(faces[f]), "RGB"), path)
        written.append(C.rel_content(path))
    path = C.out_path("textures", "sky", f"_{name}_preview.png")
    C.save_png(preview_cross(faces), path)
    written.append(C.rel_content(path))
    return written


def generate() -> list[str]:
    written = _generate_dusk()
    for name in SKIES:
        written += _save_painted(name)
    return written


def flat_standin(name: str):
    """Texture function for the '<name>' map texture (editor/WAD stand-in):
    the forward face of the painted sky, small."""
    def paint(rng, w, h):
        painter = PaintedSky(SKIES[name])
        d = face_directions("ft", w * 2).reshape(-1, 3)
        px = np.full(d.shape[0], (2.0 / (w * 2)), np.float32)
        return C.downsample(painter(d, px).reshape(w * 2, w * 2, 3), 2)
    return paint
