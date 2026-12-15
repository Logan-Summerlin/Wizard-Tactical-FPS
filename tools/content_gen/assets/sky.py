"""Dusk sky cubemap: content/textures/sky/sky_dusk_{ft,bk,lf,rt,up,dn}.png.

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
"""

from __future__ import annotations

import numpy as np
from PIL import Image

from . import common as C
from . import noise as N

FACE_SIZE = 256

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


def gl_face_images(images: dict[str, Image.Image]) -> list[Image.Image]:
    """Face images in GL/D3D order (+X,-X,+Y,-Y,+Z,-Z) for lookup vector
    g = (d.x, d.z, d.y)."""
    cw = Image.Transpose.ROTATE_270  # PIL rotates counter-clockwise; 270 == 90 clockwise
    return [images["ft"], images["bk"], images["up"].transpose(cw), images["dn"].transpose(cw),
            images["lf"], images["rt"]]


def generate() -> list[str]:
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
