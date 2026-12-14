"""Shared helpers: repository paths, deterministic seeding, colour ramps and
PNG finalisation (downsample + palette quantisation)."""

from __future__ import annotations

import os
import zlib
from pathlib import Path
from typing import Iterable, Sequence

import numpy as np
from PIL import Image

# --------------------------------------------------------------------------
# Paths
# --------------------------------------------------------------------------

REPO_ROOT = Path(__file__).resolve().parents[3]
CONTENT_DIR = REPO_ROOT / "content"

# Bumping this changes every generated asset; keep it fixed unless a full
# re-roll of placeholder content is intended.
BASE_SEED = 0x5E11_57A1

# Palette size used for every world/model texture (art spec: limited palettes).
TEXTURE_COLOURS = 64


def content_dir() -> Path:
    """Content root. Overridable with the GRIM_CONTENT_DIR environment variable
    (used by tests that generate into a scratch directory)."""
    override = os.environ.get("GRIM_CONTENT_DIR")
    return Path(override) if override else CONTENT_DIR


def out_path(*parts: str) -> Path:
    path = content_dir().joinpath(*parts)
    path.parent.mkdir(parents=True, exist_ok=True)
    return path


# --------------------------------------------------------------------------
# Seeding
# --------------------------------------------------------------------------

def seed_for(name: str) -> int:
    """Stable 64-bit seed derived from an asset name (independent of the
    order in which assets are generated)."""
    return (zlib.crc32(name.encode("utf-8")) << 20) ^ BASE_SEED


def rng_for(name: str) -> np.random.Generator:
    return np.random.default_rng(seed_for(name))


# --------------------------------------------------------------------------
# Colour helpers (all float arrays in 0..1, shape (H, W, 3) unless noted)
# --------------------------------------------------------------------------

def rgb(hex_or_tuple) -> np.ndarray:
    """'#RRGGBB' or (r, g, b) 0..255 -> float32 array 0..1."""
    if isinstance(hex_or_tuple, str):
        s = hex_or_tuple.lstrip("#")
        return np.array([int(s[i:i + 2], 16) for i in (0, 2, 4)], np.float32) / 255.0
    return np.asarray(hex_or_tuple, np.float32) / 255.0


def ramp(t: np.ndarray, stops: Sequence[tuple[float, object]]) -> np.ndarray:
    """Map a scalar field t (any shape) through a piecewise-linear colour ramp.
    stops: [(position, colour), ...] with ascending positions."""
    t = np.asarray(t, np.float32)
    pos = np.array([p for p, _ in stops], np.float32)
    cols = np.stack([rgb(c) for _, c in stops])
    out = np.empty(t.shape + (3,), np.float32)
    for ch in range(3):
        out[..., ch] = np.interp(t, pos, cols[:, ch])
    return out


def lerp(a, b, t):
    return a + (b - a) * t


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def normalize01(a: np.ndarray) -> np.ndarray:
    lo, hi = float(a.min()), float(a.max())
    if hi - lo < 1e-12:
        return np.zeros_like(a)
    return (a - lo) / (hi - lo)


def luminance(img: np.ndarray) -> np.ndarray:
    return img[..., 0] * 0.299 + img[..., 1] * 0.587 + img[..., 2] * 0.114


def tint(img: np.ndarray, colour, amount) -> np.ndarray:
    """Multiply-blend toward a colour by amount (scalar or HxW array)."""
    c = rgb(colour) if not isinstance(colour, np.ndarray) else colour
    amount = np.asarray(amount, np.float32)
    if amount.ndim == 2:
        amount = amount[..., None]
    return img * (1.0 - amount) + img * c * amount


# --------------------------------------------------------------------------
# Image output
# --------------------------------------------------------------------------

def to_u8(a: np.ndarray) -> np.ndarray:
    return np.clip(np.round(np.asarray(a, np.float64) * 255.0), 0, 255).astype(np.uint8)


def downsample(img: np.ndarray, factor: int) -> np.ndarray:
    """Box-filter downsample by an integer factor (keeps tiling intact)."""
    if factor == 1:
        return img
    h, w = img.shape[:2]
    shp = (h // factor, factor, w // factor, factor) + img.shape[2:]
    return img.reshape(shp).mean(axis=(1, 3))


def quantize_rgb(img_u8: np.ndarray, colours: int = TEXTURE_COLOURS,
                 dither: bool = False) -> Image.Image:
    """Quantise an RGB uint8 array to <= colours using median cut and return
    an RGB-mode image (texc re-palettises; we keep the PNG in RGB)."""
    im = Image.fromarray(img_u8, "RGB")
    q = im.quantize(colors=colours, method=Image.Quantize.MEDIANCUT,
                    dither=Image.Dither.FLOYDSTEINBERG if dither else Image.Dither.NONE)
    return q.convert("RGB")


def finish_rgb(img: np.ndarray, path: Path, colours: int = TEXTURE_COLOURS,
               supersample: int = 1, dither: bool = False) -> Image.Image:
    """Downsample (if authored at a multiple of the target size), quantise and
    save as an RGB PNG."""
    img = downsample(np.clip(img, 0.0, 1.0), supersample)
    im = quantize_rgb(to_u8(img), colours, dither)
    save_png(im, path)
    return im


def finish_rgba_cutout(img: np.ndarray, alpha: np.ndarray, path: Path,
                       colours: int = TEXTURE_COLOURS, supersample: int = 1) -> Image.Image:
    """Alpha-tested texture: binary alpha (0/255); RGB under transparent texels
    is filled with the mean opaque colour so filtering never bleeds black."""
    img = downsample(np.clip(img, 0.0, 1.0), supersample)
    alpha = downsample(alpha.astype(np.float32), supersample)
    opaque = alpha >= 0.5
    rgb_u8 = to_u8(img)
    q = np.asarray(quantize_rgb(rgb_u8, colours - 1))
    fill = q[opaque].mean(axis=0) if opaque.any() else np.zeros(3)
    q = q.copy()
    q[~opaque] = np.round(fill).astype(np.uint8)
    a = np.where(opaque, 255, 0).astype(np.uint8)
    im = Image.fromarray(np.dstack([q, a]), "RGBA")
    save_png(im, path)
    return im


def save_png(im: Image.Image, path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    # optimize=False keeps encoding fast and byte-stable.
    im.save(path, format="PNG", optimize=False, compress_level=9)


def save_rgba(img: np.ndarray, alpha: np.ndarray, path: Path) -> Image.Image:
    """Unquantised RGBA (sprites: smooth gradients matter more than palettes)."""
    im = Image.fromarray(np.dstack([to_u8(img), to_u8(alpha)]), "RGBA")
    save_png(im, path)
    return im


def save_gray(img: np.ndarray, path: Path) -> Image.Image:
    im = Image.fromarray(to_u8(img), "L")
    save_png(im, path)
    return im


def rel_content(path: Path) -> str:
    return path.relative_to(content_dir()).as_posix()


def log(msg: str) -> None:
    print(msg, flush=True)


def chunks(seq: Iterable, n: int):
    buf = []
    for x in seq:
        buf.append(x)
        if len(buf) == n:
            yield buf
            buf = []
    if buf:
        yield buf
