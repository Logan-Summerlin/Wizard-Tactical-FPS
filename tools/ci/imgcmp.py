"""Image comparison for the render tests: whole-image metrics, tolerances and region assertions on 8-bit RGB images.

Needs numpy and Pillow. Luma is Rec. 601 on the stored (gamma-encoded) values.
"""
from __future__ import annotations

from pathlib import Path
from typing import Any, Sequence

import numpy as np
from PIL import Image

THRESHOLD = 16  # a pixel whose largest channel difference is above this counts in frac_above


def load_rgb(path: Path) -> np.ndarray:
    with Image.open(path) as im:
        return np.asarray(im.convert("RGB"), dtype=np.uint8).copy()


def save_rgb(img: np.ndarray, path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(np.ascontiguousarray(img, dtype=np.uint8), "RGB").save(path, optimize=True, compress_level=9)


def luma(img: np.ndarray) -> np.ndarray:
    return img.astype(np.float64) @ np.array([0.299, 0.587, 0.114])


def ssim(a: np.ndarray, b: np.ndarray) -> float:
    """Mean SSIM (Wang et al. 2004) of two luma images at least 11 pixels wide and high: an 11 x 11 Gaussian window with
    sigma 1.5, K1 0.01, K2 0.03, L 255, computed where the window fits ("valid")."""
    x = np.arange(11) - 5.0
    k = np.exp(-x * x / 4.5)
    k /= k.sum()

    def blur(img: np.ndarray) -> np.ndarray:
        rows = np.lib.stride_tricks.sliding_window_view(img, 11, axis=1) @ k
        return np.lib.stride_tricks.sliding_window_view(rows, 11, axis=0) @ k

    c1, c2 = (0.01 * 255) ** 2, (0.03 * 255) ** 2
    ma, mb = blur(a), blur(b)
    var_a, var_b, cov = blur(a * a) - ma * ma, blur(b * b) - mb * mb, blur(a * b) - ma * mb
    return float(np.mean((2 * ma * mb + c1) * (2 * cov + c2) / ((ma * ma + mb * mb + c1) * (var_a + var_b + c2))))


def compare(actual: np.ndarray, expected: np.ndarray) -> dict[str, float]:
    """The metrics of two images of one size. A pixel's difference is its largest channel difference."""
    d = np.abs(actual.astype(np.int16) - expected.astype(np.int16)).max(axis=2)
    la, le = luma(actual), luma(expected)
    return {"max_abs": int(d.max()), "mean_abs": float(d.mean()), "frac_above": float((d > THRESHOLD).mean()),
            "luma_diff": abs(float(la.mean() - le.mean())), "ssim": 1.0 if d.max() == 0 else ssim(la, le)}


def violations(metrics: dict[str, float], tolerance: dict[str, float]) -> list[str]:
    """The metrics beyond `tolerance`: a lower bound for ssim, an upper bound for the others."""
    out = []
    for name, limit in tolerance.items():
        value = metrics[name]
        if value < limit if name == "ssim" else value > limit:
            out.append(f"{name} {value:.6g} ({'at least' if name == 'ssim' else 'at most'} {limit:g})")
    return out


def region(img: np.ndarray, rect: Sequence[int]) -> np.ndarray:
    x, y, w, h = rect
    if w <= 0 or h <= 0 or x < 0 or y < 0 or x + w > img.shape[1] or y + h > img.shape[0]:
        raise ValueError(f"rect {list(rect)} is empty or outside the {img.shape[1]}x{img.shape[0]} image")
    return img[y:y + h, x:x + w]


def check_region(img: np.ndarray, spec: dict[str, Any]) -> str:
    """Evaluates one assertion on the image; returns what is wrong, or "".

    mean_color   the mean of `rect` is within `tol` of `rgb` in every channel
    brighter     the mean luma of rect `a` exceeds that of rect `b` by at least `min_diff`
    contrast     the mean lumas of `a` and `b` differ by at least `min_diff`, either way
    not_uniform  the luma of `rect` has a standard deviation of at least `min_std`
    uniform      ... of at most `max_std`
    """
    kind = spec["type"]
    if kind == "mean_color":
        got = region(img, spec["rect"]).reshape(-1, 3).mean(axis=0)
        ok = bool((np.abs(got - spec["rgb"]) <= spec["tol"]).all())
        actual = f"mean rgb {got.round(1).tolist()}"
    elif kind in ("brighter", "contrast"):
        diff = float(luma(region(img, spec["a"])).mean() - luma(region(img, spec["b"])).mean())
        ok = (abs(diff) if kind == "contrast" else diff) >= spec["min_diff"]
        actual = f"luma difference {diff:.1f}"
    elif kind in ("not_uniform", "uniform"):
        std = float(luma(region(img, spec["rect"])).std())
        ok = std >= spec["min_std"] if kind == "not_uniform" else std <= spec["max_std"]
        actual = f"luma std {std:.2f}"
    else:
        raise ValueError(f"unknown region assertion '{kind}'")
    return "" if ok else f"region '{spec['name']}': {actual}, expected {kind} {spec}"


def mask(actual: np.ndarray, expected: np.ndarray, rects: Sequence[Sequence[int]]) -> np.ndarray:
    """`actual` with the masked rects (frame-time text and the like) replaced by `expected`."""
    out = actual.copy()
    for rect in rects:
        region(out, rect)[:] = region(expected, rect)
    return out


def diff_image(actual: np.ndarray, expected: np.ndarray) -> np.ndarray:
    """Two panels: the amplified difference, and the dimmed expected image with the differing pixels in red."""
    d = np.abs(actual.astype(np.int16) - expected.astype(np.int16))
    marked = (expected * 0.35).astype(np.uint8)
    marked[d.max(axis=2) > THRESHOLD] = (255, 0, 0)
    return np.concatenate([np.clip(d * 8, 0, 255).astype(np.uint8), marked], axis=1)
