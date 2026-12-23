"""What the theme set painters share: per-block colour, running bond, cracks, boards, and `calm`, the visibility rule
(walls and floors stay in a quiet value range, so players read against them)."""

from dataclasses import dataclass
from functools import partial
from typing import Callable

import numpy as np
from PIL import Image, ImageDraw

from . import common as C, noise as N


@dataclass(frozen=True)
class TexSpec:
    name: str  # map/material name (<= 15 chars, flat namespace)
    width: int
    height: int
    func: Callable       # func(rng, width, height) -> image, (image, samples per texel) or (image, samples, alpha)
    mode: str            # "RGB" or "RGBA"
    role: str            # what the validator checks (theme_textures.THEMES)

    @property
    def file(self) -> str:
        """Path relative to content/textures, without .png."""
        return self.name.lstrip("*")


def texture(name, W, H, fn, /, mode="RGB", role="", **options) -> TexSpec:
    """One texture painted by ``fn(rng, W, H, **options)``."""
    return TexSpec(name, W, H, partial(fn, **options), mode, role)


def grid(h, w):
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    return yy + 0.5, xx + 0.5


def sheet(W, H, S):
    """(w, h, yy, xx): the size of a texture painted at S samples per texel and its sample centres."""
    return W * S, H * S, *grid(H * S, W * S)


def per_id(rng, ids, lo, hi):
    n = int(ids.max()) + 1
    return rng.uniform(lo, hi, n).astype(np.float32)[ids]


def pick(rng, ids, colours):
    n = int(ids.max()) + 1
    cols = np.stack([C.rgb(c) for c in colours])
    return cols[rng.integers(0, len(cols), n)][ids]


def speckle(rng, h, w, density, lo, hi):
    m = rng.random((h, w)) < density
    return np.where(m, rng.uniform(lo, hi, (h, w)), 0.0).astype(np.float32)


def calm(img, value: float, contrast: float = 0.07):
    """Set the mean HSV value of ``img`` to ``value`` and scale its deviation from the mean so the luma standard
    deviation is at most ``contrast``: the visibility rule for theme walls and floors."""
    img = np.clip(img, 0.0, 1.0)
    for _ in range(6):
        v = float(img.max(axis=2).mean())
        img = np.clip(img * (value / max(v, 1e-6)), 0.0, 1.0)
        std = float(C.luminance(img).std())
        if std > contrast:
            mean = img.reshape(-1, 3).mean(axis=0)
            img = np.clip(mean + (img - mean) * (contrast / std), 0.0, 1.0)
    return img


def running_bond(rng, w, h, row_h, widths, S):
    """Brick/block layout periodic in x and y: (block id, distance to the nearest joint in supersampled pixels)."""
    rows = h // row_h
    ids = np.zeros((h, w), np.int32)
    dist = np.zeros((h, w), np.float32)
    xs = np.arange(w, dtype=np.float32) + 0.5
    next_id = 0
    for r in range(rows):
        cuts, total = [], 0
        while True:
            bw = int(rng.choice(widths)) * S
            if total + bw > w - min(widths) * S:
                cuts.append(w - total)
                break
            cuts.append(bw)
            total += bw
        cum = np.concatenate([[0], np.cumsum(cuts)]).astype(np.float32)
        u = (xs - float(rng.integers(0, w // S)) * S) % w
        block = np.clip(np.searchsorted(cum, u, side="right") - 1, 0, len(cuts) - 1)
        dx = np.minimum(u - cum[block], cum[block + 1] - u)
        y0 = r * row_h
        ys = np.arange(y0, y0 + row_h, dtype=np.float32) + 0.5
        dy = np.minimum(ys - y0, y0 + row_h - ys)
        ids[y0:y0 + row_h] = (block + next_id)[None, :]
        dist[y0:y0 + row_h] = np.minimum(dx[None, :], dy[:, None])
        next_id += len(cuts)
    return ids, dist


def cracks(rng, w, h, count, length, step, width, wander=0.8):
    im = Image.new("L", (w, h), 0)
    dr = ImageDraw.Draw(im)
    for _ in range(count):
        x, y = rng.random() * w, rng.random() * h
        ang = rng.random() * 2 * np.pi
        pts = [(x, y)]
        for _ in range(int(length * (0.5 + rng.random()))):
            ang += (rng.random() - 0.5) * wander
            x += np.cos(ang) * step
            y += np.sin(ang) * step
            pts.append((x, y))
        for oy in (-h, 0, h):
            for ox in (-w, 0, w):
                dr.line([(px + ox, py + oy) for px, py in pts], fill=255, width=width)
    return np.asarray(im, np.float32) / 255.0


def moss_tint(rng, h, w, near_joint, amount, colour, surf):
    m = C.smoothstep(0.55, 0.8, N.fbm(rng, h, w, 3, 4)) * near_joint
    return C.rgb(colour) * (0.8 + 0.4 * surf[..., None]), np.clip(amount * m, 0, 1)[..., None]


def planks(rng, W, H, *, stops, plank=16, vertical=False, gap=(30, 22, 16), tone=(0.3, 0.7), nails=True,
           value=0.45, contrast=0.06, S=2, quiet=True):
    """Wooden boards; ``vertical`` runs the boards along Y of the image."""
    w, h, yy, xx = sheet(W, H, S)
    a, b = (xx, yy) if vertical else (yy, xx)
    span = w if not vertical else h
    ph = plank * S
    row = (a // ph).astype(int)
    la = a - row * ph
    joints = rng.integers(0, span // S, int(row.max()) + 1) * S
    ub = (b - joints[row]) % span
    pid = row * 2 + (ub > span / 2).astype(int)
    aniso = (12.0, 1.0) if vertical else (1.0, 12.0)
    grain = C.normalize01(N.spectral(rng, h, w, beta=1.6, aniso=aniso) * 0.6
                          + N.spectral(rng, h, w, beta=2.4, aniso=aniso) * 0.8)
    t = np.clip(per_id(rng, pid, *tone) + (grain - 0.5) * (0.4 if quiet else 0.6), 0, 1)
    img = C.ramp(t, stops)
    ga = np.minimum(la, ph - la)
    gb = np.minimum(ub, span - ub)
    gd = np.minimum(ga, gb)
    soft = 0.45 if quiet else 1.0  # floors and walls: quieter joints
    img *= (1.0 - 0.3 * soft * np.exp(-gd / (1.6 * S)))[..., None]
    gm = (ga < 0.8 * S) | (gb < 0.8 * S)
    img[gm] = C.lerp(img[gm], C.rgb(gap), soft)
    if nails:
        for r in range(int(row.max()) + 1):
            for side in (-1, 1):
                nb = (joints[r] + side * 3 * S) % span
                for na in (r * ph + 4 * S, r * ph + ph - 4 * S):
                    m = (np.abs(b - nb) < 1.0 * S) & (np.abs(a - na) < 1.0 * S)
                    img[m] = C.rgb((44, 42, 40))
    if not quiet:
        return img, S
    return calm(img, value, contrast), S
