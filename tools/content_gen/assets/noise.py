"""Tileable noise fields for texture synthesis.

All 2D fields here are periodic over the image size, so textures built from
them tile seamlessly in both directions. ``Noise3`` is a hashed lattice noise
for direction-space evaluation (sky) and time-looped sprites."""

from __future__ import annotations

import numpy as np


def _freq_grid(h: int, w: int):
    fy = np.fft.fftfreq(h)[:, None]
    fx = np.fft.fftfreq(w)[None, :]
    return fy, fx


def spectral(rng: np.random.Generator, h: int, w: int, beta: float = 2.0,
             fmin: float = 0.0, fmax: float = 0.5, aniso: tuple[float, float] = (1.0, 1.0)) -> np.ndarray:
    """1/f^beta noise via FFT filtering of white noise. Periodic by
    construction. aniso=(sy, sx) stretches features: sx > 1 makes features
    longer along x (frequencies along x are scaled up before the falloff).
    Returns zero-mean, unit-std float32."""
    white = rng.standard_normal((h, w))
    fy, fx = _freq_grid(h, w)
    f = np.sqrt((fy * aniso[0]) ** 2 + (fx * aniso[1]) ** 2)
    f[0, 0] = 1.0
    amp = 1.0 / np.power(f, beta / 2.0)
    amp[(f < fmin) | (f > fmax)] = 0.0
    amp[0, 0] = 0.0
    out = np.real(np.fft.ifft2(np.fft.fft2(white) * amp))
    s = out.std()
    return ((out - out.mean()) / (s if s > 0 else 1.0)).astype(np.float32)


def value_noise(rng: np.random.Generator, h: int, w: int, cells_y: int, cells_x: int) -> np.ndarray:
    """Periodic value noise with smoothstep interpolation in [0, 1]."""
    lattice = rng.random((cells_y, cells_x)).astype(np.float32)
    y = np.arange(h, dtype=np.float32) * cells_y / h
    x = np.arange(w, dtype=np.float32) * cells_x / w
    y0 = np.floor(y).astype(int)
    x0 = np.floor(x).astype(int)
    ty = y - y0
    tx = x - x0
    ty = ty * ty * (3 - 2 * ty)
    tx = tx * tx * (3 - 2 * tx)
    y0m, y1m = y0 % cells_y, (y0 + 1) % cells_y
    x0m, x1m = x0 % cells_x, (x0 + 1) % cells_x
    a = lattice[y0m][:, x0m]
    b = lattice[y0m][:, x1m]
    c = lattice[y1m][:, x0m]
    d = lattice[y1m][:, x1m]
    top = a + (b - a) * tx[None, :]
    bot = c + (d - c) * tx[None, :]
    return top + (bot - top) * ty[:, None]


def fbm(rng: np.random.Generator, h: int, w: int, base_cells: int = 4, octaves: int = 5,
        gain: float = 0.5, aspect: float = 1.0) -> np.ndarray:
    """Periodic fractal value noise normalised to [0, 1]. aspect > 1 gives
    more cells along x than y (features stretched vertically)."""
    total = np.zeros((h, w), np.float32)
    amp, norm = 1.0, 0.0
    for o in range(octaves):
        cy = max(1, int(round(base_cells * (2 ** o))))
        cx = max(1, int(round(base_cells * (2 ** o) * aspect)))
        total += amp * value_noise(rng, h, w, min(cy, h), min(cx, w))
        norm += amp
        amp *= gain
    return total / norm


def blur_wrap(img: np.ndarray, sigma: float) -> np.ndarray:
    """Gaussian blur with wrap-around edges (FFT). Works on (H, W) or (H, W, C)."""
    if sigma <= 0:
        return img
    h, w = img.shape[:2]
    fy, fx = _freq_grid(h, w)
    g = np.exp(-2.0 * (np.pi ** 2) * (sigma ** 2) * (fy ** 2 + fx ** 2))
    if img.ndim == 2:
        return np.real(np.fft.ifft2(np.fft.fft2(img) * g)).astype(np.float32)
    out = np.empty_like(img, dtype=np.float32)
    for c in range(img.shape[2]):
        out[..., c] = np.real(np.fft.ifft2(np.fft.fft2(img[..., c]) * g))
    return out


def blur_clamp(img: np.ndarray, sigma: float) -> np.ndarray:
    """Gaussian blur for non-tiling images (zero padding)."""
    if sigma <= 0:
        return img
    pad = int(np.ceil(sigma * 3))
    if img.ndim == 2:
        p = np.pad(img, pad)
        return blur_wrap(p, sigma)[pad:-pad, pad:-pad]
    p = np.pad(img, ((pad, pad), (pad, pad), (0, 0)))
    return blur_wrap(p, sigma)[pad:-pad, pad:-pad]


def warp(field: np.ndarray, dx: np.ndarray, dy: np.ndarray) -> np.ndarray:
    """Sample a periodic field at (x + dx, y + dy) with bilinear filtering."""
    h, w = field.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    sx = xx + dx
    sy = yy + dy
    x0 = np.floor(sx).astype(int)
    y0 = np.floor(sy).astype(int)
    tx = sx - x0
    ty = sy - y0
    x0m, x1m = x0 % w, (x0 + 1) % w
    y0m, y1m = y0 % h, (y0 + 1) % h
    if field.ndim == 3:
        tx = tx[..., None]
        ty = ty[..., None]
    a = field[y0m, x0m]
    b = field[y0m, x1m]
    c = field[y1m, x0m]
    d = field[y1m, x1m]
    return (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty


def warp_nearest(field: np.ndarray, dx: np.ndarray, dy: np.ndarray) -> np.ndarray:
    """Like warp() but nearest-neighbour (for integer id fields)."""
    h, w = field.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    sx = np.round(xx + dx).astype(int) % w
    sy = np.round(yy + dy).astype(int) % h
    return field[sy, sx]


def worley(rng: np.random.Generator, h: int, w: int, grid_y: int, grid_x: int,
           jitter: float = 0.8):
    """Periodic cellular noise on a jittered grid. Returns (F1, F2, cell_id)
    with distances in pixels and cell_id in [0, grid_y*grid_x)."""
    cy = h / grid_y
    cx = w / grid_x
    gy, gx = np.mgrid[0:grid_y, 0:grid_x]
    py = (gy + 0.5 + (rng.random((grid_y, grid_x)) - 0.5) * jitter) * cy
    px = (gx + 0.5 + (rng.random((grid_y, grid_x)) - 0.5) * jitter) * cx
    py = py.ravel().astype(np.float32)
    px = px.ravel().astype(np.float32)
    ids = np.arange(py.size)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    f1 = np.full((h, w), np.inf, np.float32)
    f2 = np.full((h, w), np.inf, np.float32)
    idx = np.zeros((h, w), np.int32)
    for i in range(py.size):
        dy = np.abs(yy - py[i])
        dx = np.abs(xx - px[i])
        dy = np.minimum(dy, h - dy)
        dx = np.minimum(dx, w - dx)
        d = np.sqrt(dx * dx + dy * dy)
        closer = d < f1
        f2 = np.where(closer, f1, np.minimum(f2, d))
        idx = np.where(closer, ids[i], idx)
        f1 = np.where(closer, d, f1)
    return f1, f2, idx


def edge_distance_from_ids(ids: np.ndarray, max_dist: int = 8) -> np.ndarray:
    """Approximate distance (in pixels, wrap-around) from each texel to the
    nearest texel with a different id. Chessboard metric, capped at max_dist."""
    dist = np.full(ids.shape, float(max_dist), np.float32)
    boundary = np.zeros(ids.shape, bool)
    for sy, sx in ((0, 1), (1, 0), (0, -1), (-1, 0)):
        boundary |= ids != np.roll(ids, (sy, sx), axis=(0, 1))
    dist[boundary] = 0.0
    frontier = boundary
    for d in range(1, max_dist):
        grown = frontier.copy()
        for sy, sx in ((0, 1), (1, 0), (0, -1), (-1, 0), (1, 1), (-1, -1), (1, -1), (-1, 1)):
            grown |= np.roll(frontier, (sy, sx), axis=(0, 1))
        newly = grown & (dist > d)
        dist[newly] = float(d)
        frontier = grown
    return dist


class Noise3:
    """Hashed 3D value noise with optional periodicity along z (for seamless
    time loops). Evaluate on arbitrary float coordinate arrays."""

    def __init__(self, rng: np.random.Generator, z_period: int | None = None):
        self.perm = rng.permutation(256).astype(np.int64)
        self.perm = np.concatenate([self.perm, self.perm])
        self.values = rng.random(256).astype(np.float32)
        self.z_period = z_period

    def _hash(self, x, y, z):
        p = self.perm
        return p[(p[(p[x & 255] + y) & 255] + z) & 255]

    def __call__(self, x, y, z):
        x = np.asarray(x, np.float32)
        y = np.asarray(y, np.float32)
        z = np.asarray(z, np.float32)
        xi = np.floor(x).astype(np.int64)
        yi = np.floor(y).astype(np.int64)
        zi = np.floor(z).astype(np.int64)
        tx, ty, tz = x - xi, y - yi, z - zi
        tx = tx * tx * (3 - 2 * tx)
        ty = ty * ty * (3 - 2 * ty)
        tz = tz * tz * (3 - 2 * tz)
        if self.z_period:
            z0 = zi % self.z_period
            z1 = (zi + 1) % self.z_period
        else:
            z0, z1 = zi, zi + 1
        v = self.values
        c000 = v[self._hash(xi, yi, z0)]
        c100 = v[self._hash(xi + 1, yi, z0)]
        c010 = v[self._hash(xi, yi + 1, z0)]
        c110 = v[self._hash(xi + 1, yi + 1, z0)]
        c001 = v[self._hash(xi, yi, z1)]
        c101 = v[self._hash(xi + 1, yi, z1)]
        c011 = v[self._hash(xi, yi + 1, z1)]
        c111 = v[self._hash(xi + 1, yi + 1, z1)]
        x00 = c000 + (c100 - c000) * tx
        x10 = c010 + (c110 - c010) * tx
        x01 = c001 + (c101 - c001) * tx
        x11 = c011 + (c111 - c011) * tx
        y0 = x00 + (x10 - x00) * ty
        y1 = x01 + (x11 - x01) * ty
        return y0 + (y1 - y0) * tz

    def fbm(self, x, y, z, octaves: int = 4, gain: float = 0.5, lacunarity: float = 2.0):
        total = 0.0
        amp, norm, f = 1.0, 0.0, 1.0
        for o in range(octaves):
            if self.z_period:
                # keep z periodic at every octave: integer frequency multiples
                total = total + amp * self(x * f + o * 17.3, y * f + o * 31.7, z * int(f))
            else:
                total = total + amp * self(x * f + o * 17.3, y * f + o * 31.7, z * f + o * 7.1)
            norm += amp
            amp *= gain
            f *= lacunarity
        return total / norm
