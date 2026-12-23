#!/usr/bin/env python3
"""Image comparison metrics for the render regression tests (QA principles
section 8; tests/render/README.md). Library module used by
tools/ci/render_check.py, with a small command line for ad-hoc comparisons.

Metrics (images are compared as 8-bit RGB; an alpha channel is dropped):

* per-pixel difference d = max over R, G, B of |actual - expected| (0..255)
* ``max_abs``, ``mean_abs``, ``p99_abs``  of d over all pixels
* ``frac_above``  fraction of pixels with d > ``threshold`` (default 16)
* ``mean_luma_diff``  mean luma(actual) - mean luma(expected), signed
* ``ssim``  structural similarity of the luma images (Wang, Bovik, Sheikh,
  Simoncelli 2004): 11x11 Gaussian window, sigma 1.5, K1 0.01, K2 0.03,
  L 255, statistics weighted by the window, "valid" region only (no padding,
  no automatic downsampling), mean of the SSIM map. Luma is Rec. 601:
  Y = 0.299 R + 0.587 G + 0.114 B on the stored (gamma-encoded) values.

Region assertions (rect = [x, y, w, h] in pixels, top-left origin):

* ``mean_color``  the rect's mean RGB is within ``tol`` of ``rgb`` per channel
* ``brighter``    mean luma of rect ``a`` exceeds rect ``b`` by at least ``min_diff``
* ``contrast``    mean lumas of rects ``a`` and ``b`` differ by at least ``min_diff``
  (either way: a subject that must stand out from its background)
* ``not_uniform`` luma standard deviation inside the rect is at least ``min_std``
* ``uniform``     luma standard deviation inside the rect is at most ``max_std``

Diff image: two panels side by side; left = |actual - expected| amplified
(x ``gain``, clipped), right = the expected image at 35% brightness with every
pixel above ``threshold`` painted red.

Command line:
    python3 tools/ci/imgcmp.py ACTUAL.png EXPECTED.png [--threshold 16] [--diff out.png] [--json]
    python3 tools/ci/imgcmp.py --region-mean IMG.png X Y W H

Needs numpy and Pillow (python3-numpy python3-pil). Python >= 3.10.
"""
from __future__ import annotations

import argparse
import json
import sys
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Any, Sequence

import numpy as np

try:
    from PIL import Image
except ImportError:  # pragma: no cover - reported by callers
    Image = None  # type: ignore[assignment]

SSIM_WINDOW = 11
SSIM_SIGMA = 1.5
SSIM_K1 = 0.01
SSIM_K2 = 0.03
SSIM_L = 255.0
DEFAULT_THRESHOLD = 16


# ---------------------------------------------------------------------------
# Loading and conversion
# ---------------------------------------------------------------------------

def load_rgb(path: str | Path) -> np.ndarray:
    """Loads an image as an (H, W, 3) uint8 array (alpha dropped, palette
    and greyscale images expanded)."""
    if Image is None:
        raise RuntimeError("Pillow is not installed (pip install pillow / apt install python3-pil)")
    with Image.open(path) as im:
        return np.asarray(im.convert("RGB"), dtype=np.uint8).copy()


def save_rgb(img: np.ndarray, path: str | Path, optimize: bool = True) -> None:
    """Writes an (H, W, 3) uint8 array as an RGB PNG (zlib level 9 + optimize)."""
    if Image is None:
        raise RuntimeError("Pillow is not installed")
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(np.ascontiguousarray(img, dtype=np.uint8), "RGB").save(path, optimize=optimize, compress_level=9)


def luma(img: np.ndarray) -> np.ndarray:
    """Rec. 601 luma of an (H, W, 3) image as float64 (0..255)."""
    f = img.astype(np.float64)
    return 0.299 * f[..., 0] + 0.587 * f[..., 1] + 0.114 * f[..., 2]


# ---------------------------------------------------------------------------
# SSIM
# ---------------------------------------------------------------------------

def gaussian_kernel_1d(size: int = SSIM_WINDOW, sigma: float = SSIM_SIGMA) -> np.ndarray:
    """Normalised 1D Gaussian (the 2D window is its outer product)."""
    r = (size - 1) / 2.0
    x = np.arange(size, dtype=np.float64) - r
    k = np.exp(-(x * x) / (2.0 * sigma * sigma))
    return k / k.sum()


def _filter_valid(img: np.ndarray, k: np.ndarray) -> np.ndarray:
    """Separable 'valid' correlation of a 2D float image with k (x) k."""
    n = k.shape[0]
    rows = np.lib.stride_tricks.sliding_window_view(img, n, axis=1) @ k   # (H, W-n+1)
    return np.lib.stride_tricks.sliding_window_view(rows, n, axis=0) @ k  # (H-n+1, W-n+1)


def ssim_map(a: np.ndarray, b: np.ndarray, data_range: float = SSIM_L) -> np.ndarray:
    """SSIM map of two equally sized 2D luma images (float), 'valid' region.
    Images smaller than the window give an empty map."""
    if a.shape != b.shape or a.ndim != 2:
        raise ValueError(f"ssim needs two equal 2D images, got {a.shape} and {b.shape}")
    if a.shape[0] < SSIM_WINDOW or a.shape[1] < SSIM_WINDOW:
        return np.zeros((0, 0))
    a = a.astype(np.float64)
    b = b.astype(np.float64)
    k = gaussian_kernel_1d()
    c1 = (SSIM_K1 * data_range) ** 2
    c2 = (SSIM_K2 * data_range) ** 2
    mu_a = _filter_valid(a, k)
    mu_b = _filter_valid(b, k)
    # Weighted (biased) second moments, as in the reference implementation.
    var_a = _filter_valid(a * a, k) - mu_a * mu_a
    var_b = _filter_valid(b * b, k) - mu_b * mu_b
    cov = _filter_valid(a * b, k) - mu_a * mu_b
    num = (2.0 * mu_a * mu_b + c1) * (2.0 * cov + c2)
    den = (mu_a * mu_a + mu_b * mu_b + c1) * (var_a + var_b + c2)
    return num / den


def ssim(a: np.ndarray, b: np.ndarray, data_range: float = SSIM_L) -> float:
    """Mean SSIM of two luma images (1.0 = identical). Too-small images: 1.0
    if equal, else 0.0."""
    m = ssim_map(a, b, data_range)
    if m.size == 0:
        return 1.0 if np.array_equal(a, b) else 0.0
    return float(m.mean())


# ---------------------------------------------------------------------------
# Whole-image metrics
# ---------------------------------------------------------------------------

@dataclass
class Metrics:
    width: int
    height: int
    max_abs: int
    mean_abs: float
    p99_abs: float
    threshold: int
    frac_above: float
    pixels_above: int
    mean_luma_diff: float
    ssim: float

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)


def pixel_diff(actual: np.ndarray, expected: np.ndarray) -> np.ndarray:
    """Per-pixel max-channel absolute difference, (H, W) int."""
    if actual.shape != expected.shape:
        raise ValueError(f"image sizes differ: actual {actual.shape[1]}x{actual.shape[0]}, "
                         f"expected {expected.shape[1]}x{expected.shape[0]}")
    d = np.abs(actual.astype(np.int16) - expected.astype(np.int16))
    return d.max(axis=2).astype(np.int32)


def compare(actual: np.ndarray, expected: np.ndarray, threshold: int = DEFAULT_THRESHOLD) -> Metrics:
    """All metrics of ``actual`` against ``expected`` ((H, W, 3) uint8)."""
    d = pixel_diff(actual, expected)
    n = d.size
    above = int((d > threshold).sum())
    la, le = luma(actual), luma(expected)
    return Metrics(
        width=int(actual.shape[1]),
        height=int(actual.shape[0]),
        max_abs=int(d.max()) if n else 0,
        mean_abs=float(d.mean()) if n else 0.0,
        p99_abs=float(np.percentile(d, 99)) if n else 0.0,
        threshold=int(threshold),
        frac_above=above / n if n else 0.0,
        pixels_above=above,
        mean_luma_diff=float(la.mean() - le.mean()) if n else 0.0,
        ssim=ssim(la, le),
    )


# Tolerance keys understood by check_tolerance (None / missing = not checked).
TOLERANCE_KEYS = ("pixel_threshold", "max_abs", "max_mean_abs", "max_p99_abs", "max_frac_above", "min_ssim",
                  "max_mean_luma_diff")


def check_tolerance(m: Metrics, tol: dict[str, Any]) -> list[tuple[str, str, str]]:
    """Returns (metric, expected, actual) for every violated tolerance.
    ``pixel_threshold`` only selects the threshold of frac_above (pass it to
    compare())."""
    unknown = set(tol) - set(TOLERANCE_KEYS)
    if unknown:
        raise ValueError(f"unknown tolerance keys: {sorted(unknown)}")
    out: list[tuple[str, str, str]] = []

    def lim(key: str) -> Any:
        v = tol.get(key)
        return None if v is None else v

    if (v := lim("max_abs")) is not None and m.max_abs > v:
        out.append(("max_abs", f"<= {v}", f"{m.max_abs}"))
    if (v := lim("max_mean_abs")) is not None and m.mean_abs > v:
        out.append(("mean_abs", f"<= {v}", f"{m.mean_abs:.4f}"))
    if (v := lim("max_p99_abs")) is not None and m.p99_abs > v:
        out.append(("p99_abs", f"<= {v}", f"{m.p99_abs:.2f}"))
    if (v := lim("max_frac_above")) is not None and m.frac_above > v:
        out.append(("frac_above", f"<= {v} (d > {m.threshold})", f"{m.frac_above:.6f} ({m.pixels_above} px)"))
    if (v := lim("min_ssim")) is not None and m.ssim < v:
        out.append(("ssim", f">= {v}", f"{m.ssim:.6f}"))
    if (v := lim("max_mean_luma_diff")) is not None and abs(m.mean_luma_diff) > v:
        out.append(("mean_luma_diff", f"|d| <= {v}", f"{m.mean_luma_diff:+.4f}"))
    return out


# ---------------------------------------------------------------------------
# Regions
# ---------------------------------------------------------------------------

def _rect(img: np.ndarray, rect: Sequence[int]) -> np.ndarray:
    if len(rect) != 4:
        raise ValueError(f"rect must be [x, y, w, h], got {list(rect)}")
    x, y, w, h = (int(v) for v in rect)
    H, W = img.shape[:2]
    if w <= 0 or h <= 0 or x < 0 or y < 0 or x + w > W or y + h > H:
        raise ValueError(f"rect {list(rect)} is empty or outside the {W}x{H} image")
    return img[y:y + h, x:x + w]


def region_mean(img: np.ndarray, rect: Sequence[int]) -> tuple[float, float, float]:
    r = _rect(img, rect).reshape(-1, 3).astype(np.float64).mean(axis=0)
    return float(r[0]), float(r[1]), float(r[2])


def region_luma(img: np.ndarray, rect: Sequence[int]) -> tuple[float, float]:
    """(mean, standard deviation) of the luma inside rect."""
    y = luma(_rect(img, rect))
    return float(y.mean()), float(y.std())


@dataclass
class RegionResult:
    ok: bool
    kind: str
    description: str
    expected: str
    actual: str


def check_region(img: np.ndarray, spec: dict[str, Any]) -> RegionResult:
    """Evaluates one region assertion (see the module docstring)."""
    kind = spec.get("type", "")
    desc = spec.get("name") or kind
    if kind == "mean_color":
        rgb = spec["rgb"]
        tol = float(spec.get("tol", 12))
        got = region_mean(img, spec["rect"])
        ok = all(abs(g - float(e)) <= tol for g, e in zip(got, rgb))
        return RegionResult(ok, kind, desc, f"mean rgb {list(rgb)} +- {tol:g} in {spec['rect']}",
                            "mean rgb [%.1f, %.1f, %.1f]" % got)
    if kind == "brighter":
        la, _ = region_luma(img, spec["a"])
        lb, _ = region_luma(img, spec["b"])
        need = float(spec.get("min_diff", 10))
        return RegionResult(la - lb >= need, kind, desc, f"luma {spec['a']} - luma {spec['b']} >= {need:g}",
                            f"{la:.1f} - {lb:.1f} = {la - lb:.1f}")
    if kind == "contrast":
        la, _ = region_luma(img, spec["a"])
        lb, _ = region_luma(img, spec["b"])
        need = float(spec.get("min_diff", 10))
        return RegionResult(abs(la - lb) >= need, kind, desc, f"|luma {spec['a']} - luma {spec['b']}| >= {need:g}",
                            f"|{la:.1f} - {lb:.1f}| = {abs(la - lb):.1f}")
    if kind == "not_uniform":
        _, sd = region_luma(img, spec["rect"])
        need = float(spec.get("min_std", 4))
        return RegionResult(sd >= need, kind, desc, f"luma std >= {need:g} in {spec['rect']}", f"std {sd:.2f}")
    if kind == "uniform":
        _, sd = region_luma(img, spec["rect"])
        lim = float(spec.get("max_std", 2))
        return RegionResult(sd <= lim, kind, desc, f"luma std <= {lim:g} in {spec['rect']}", f"std {sd:.2f}")
    raise ValueError(f"unknown region assertion type '{kind}' (mean_color, brighter, contrast, not_uniform, uniform)")


def apply_masks(actual: np.ndarray, expected: np.ndarray, masks: Sequence[Sequence[int]]) -> np.ndarray:
    """Copy of ``actual`` where every masked rect is replaced by ``expected``
    (excluded from the comparison: frame-time text and the like)."""
    out = actual.copy()
    for rect in masks:
        x, y, w, h = (int(v) for v in rect)
        _rect(out, rect)  # validates
        out[y:y + h, x:x + w] = expected[y:y + h, x:x + w]
    return out


# ---------------------------------------------------------------------------
# Diff image
# ---------------------------------------------------------------------------

def diff_image(actual: np.ndarray, expected: np.ndarray, threshold: int = DEFAULT_THRESHOLD,
               gain: float = 8.0) -> np.ndarray:
    """(H, 2W, 3) uint8: amplified |diff| | expected dimmed + red mask."""
    d3 = np.abs(actual.astype(np.int16) - expected.astype(np.int16)).astype(np.float64)
    amp = np.clip(d3 * gain, 0, 255).astype(np.uint8)
    mask = d3.max(axis=2) > threshold
    right = (expected.astype(np.float64) * 0.35).astype(np.uint8)
    right[mask] = (255, 0, 0)
    return np.concatenate([amp, right], axis=1)


# ---------------------------------------------------------------------------
# Command line
# ---------------------------------------------------------------------------

def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("images", nargs="*", help="ACTUAL EXPECTED")
    ap.add_argument("--threshold", type=int, default=DEFAULT_THRESHOLD)
    ap.add_argument("--diff", help="write the diff image here")
    ap.add_argument("--json", action="store_true", help="print the metrics as JSON")
    ap.add_argument("--region-mean", nargs=5, metavar=("IMG", "X", "Y", "W", "H"),
                    help="print mean RGB, luma mean and std of a rect")
    args = ap.parse_args(argv)
    try:
        if args.region_mean:
            img = load_rgb(args.region_mean[0])
            rect = [int(v) for v in args.region_mean[1:]]
            mean = region_mean(img, rect)
            lm, sd = region_luma(img, rect)
            print(f"mean rgb {mean[0]:.1f} {mean[1]:.1f} {mean[2]:.1f}  luma {lm:.1f}  std {sd:.2f}")
            return 0
        if len(args.images) != 2:
            ap.error("need ACTUAL and EXPECTED")
        a, e = load_rgb(args.images[0]), load_rgb(args.images[1])
        m = compare(a, e, args.threshold)
        if args.diff:
            save_rgb(diff_image(a, e, args.threshold), args.diff)
    except (OSError, ValueError, RuntimeError) as ex:
        print(f"imgcmp: error: {ex}", file=sys.stderr)
        return 2
    if args.json:
        print(json.dumps(m.to_dict(), indent=1))
    else:
        print(f"max {m.max_abs}  mean {m.mean_abs:.4f}  p99 {m.p99_abs:.2f}  >{m.threshold}: {m.frac_above:.6f} "
              f"({m.pixels_above} px)  luma {m.mean_luma_diff:+.4f}  ssim {m.ssim:.6f}")
    return 0 if m.max_abs == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
