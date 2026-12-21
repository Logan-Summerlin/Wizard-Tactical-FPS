#!/usr/bin/env python3
"""Unit tests for tools/ci/imgcmp.py: the SSIM implementation against a
brute-force per-window reference and closed-form values, the whole-image
metrics, tolerance checks, region assertions, masks, the diff image, PNG
round trips and the command-line exit codes. Needs numpy and Pillow.

Usage:
    python3 tools/ci/tests/test_imgcmp.py      (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import io
import math
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import imgcmp  # noqa: E402  (path set up above)

C1 = (0.01 * 255.0) ** 2
C2 = (0.03 * 255.0) ** 2


def ssim_bruteforce(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    """Wang et al. 2004, written out per window position with an explicit
    normalised 11x11 Gaussian (no separable filtering, no vectorisation)."""
    n, sigma = 11, 1.5
    r = (n - 1) // 2
    w = np.zeros((n, n))
    for i in range(n):
        for j in range(n):
            w[i, j] = math.exp(-((i - r) ** 2 + (j - r) ** 2) / (2 * sigma * sigma))
    w /= w.sum()
    H, W = a.shape
    out = np.zeros((H - n + 1, W - n + 1))
    for y in range(H - n + 1):
        for x in range(W - n + 1):
            pa = a[y:y + n, x:x + n]
            pb = b[y:y + n, x:x + n]
            ma = float((w * pa).sum())
            mb = float((w * pb).sum())
            va = float((w * (pa - ma) ** 2).sum())
            vb = float((w * (pb - mb) ** 2).sum())
            cv = float((w * (pa - ma) * (pb - mb)).sum())
            out[y, x] = ((2 * ma * mb + C1) * (2 * cv + C2)) / ((ma * ma + mb * mb + C1) * (va + vb + C2))
    return out


def checker(h: int, w: int) -> np.ndarray:
    yy, xx = np.mgrid[0:h, 0:w]
    return np.where((xx + yy) % 2 == 0, 1.0, -1.0)


class SsimTest(unittest.TestCase):
    def test_kernel(self) -> None:
        k = imgcmp.gaussian_kernel_1d()
        self.assertEqual(k.shape, (11,))
        self.assertAlmostEqual(float(k.sum()), 1.0, places=15)
        np.testing.assert_allclose(k, k[::-1], rtol=0, atol=0)
        # exp(-x^2 / (2 sigma^2)) ratios
        self.assertAlmostEqual(float(k[6] / k[5]), math.exp(-1 / (2 * 1.5 ** 2)), places=14)
        self.assertEqual(int(np.argmax(k)), 5)

    def test_identical_is_one(self) -> None:
        rng = np.random.default_rng(1)
        a = rng.integers(0, 256, (40, 50)).astype(np.float64)
        self.assertEqual(imgcmp.ssim(a, a), 1.0)

    def test_matches_bruteforce_reference(self) -> None:
        rng = np.random.default_rng(7)
        for shape in ((11, 11), (17, 23), (30, 19)):
            a = rng.integers(0, 256, shape).astype(np.float64)
            b = np.clip(a + rng.normal(0, 25, shape), 0, 255)
            fast = imgcmp.ssim_map(a, b)
            ref = ssim_bruteforce(a, b)
            self.assertEqual(fast.shape, ref.shape)
            np.testing.assert_allclose(fast, ref, rtol=0, atol=1e-10)
            self.assertAlmostEqual(imgcmp.ssim(a, b), float(ref.mean()), places=10)

    def test_constant_images_closed_form(self) -> None:
        for ma, mb in ((100.0, 100.0), (100.0, 140.0), (0.0, 255.0), (30.0, 31.0)):
            a = np.full((16, 16), ma)
            b = np.full((16, 16), mb)
            want = (2 * ma * mb + C1) / (ma * ma + mb * mb + C1)   # sigma = cov = 0: structure term C2/C2
            self.assertAlmostEqual(imgcmp.ssim(a, b), want, places=9)

    def test_checkerboard_closed_form(self) -> None:
        # a = c + d*X, b = c2 + d2*X with X a 1-pixel +-1 checkerboard. Under
        # the symmetric window the local mean is c +- d*s^2 (s = sum_i w_i
        # (-1)^i, sign by window parity), the variance d^2 (1 - s^4) and the
        # covariance d*d2 (1 - s^4), so the SSIM map takes two known values.
        k = imgcmp.gaussian_kernel_1d()
        s = float(sum(k[i] * (-1) ** i for i in range(11)))
        h, w = 31, 40
        X = checker(h, w)
        for c, d, c2, d2 in ((128.0, 40.0, 128.0, 40.0), (128.0, 40.0, 120.0, 10.0), (60.0, 50.0, 200.0, -30.0)):
            a = c + d * X
            b = c2 + d2 * X
            m = imgcmp.ssim_map(a, b)
            vals = []
            for y in range(m.shape[0]):
                for x in range(m.shape[1]):
                    sign = X[y + 5, x + 5]                       # centre texel decides the parity
                    mua, mub = c + sign * d * s * s, c2 + sign * d2 * s * s
                    va, vb = d * d * (1 - s ** 4), d2 * d2 * (1 - s ** 4)
                    cv = d * d2 * (1 - s ** 4)
                    vals.append(((2 * mua * mub + C1) * (2 * cv + C2)) / ((mua * mua + mub * mub + C1) * (va + vb + C2)))
            self.assertAlmostEqual(float(m.mean()), float(np.mean(vals)), places=9)
        # Inverted structure gives a negative SSIM.
        self.assertLess(imgcmp.ssim(128.0 + 40.0 * X, 128.0 - 40.0 * X), -0.9)

    def test_symmetric_and_bounded(self) -> None:
        rng = np.random.default_rng(3)
        a = rng.integers(0, 256, (25, 33)).astype(np.float64)
        b = rng.integers(0, 256, (25, 33)).astype(np.float64)
        self.assertAlmostEqual(imgcmp.ssim(a, b), imgcmp.ssim(b, a), places=12)
        v = imgcmp.ssim(a, b)
        self.assertTrue(-1.0 <= v < 0.2)

    def test_small_and_mismatched(self) -> None:
        a = np.zeros((5, 5))
        self.assertEqual(imgcmp.ssim(a, a), 1.0)
        self.assertEqual(imgcmp.ssim(a, a + 1), 0.0)
        with self.assertRaises(ValueError):
            imgcmp.ssim_map(np.zeros((20, 20)), np.zeros((20, 21)))


def rgb(h: int, w: int, value=(100, 100, 100)) -> np.ndarray:
    img = np.zeros((h, w, 3), dtype=np.uint8)
    img[:] = value
    return img


class MetricsTest(unittest.TestCase):
    def test_identical(self) -> None:
        rng = np.random.default_rng(5)
        a = rng.integers(0, 256, (36, 64, 3)).astype(np.uint8)
        m = imgcmp.compare(a, a.copy())
        self.assertEqual((m.max_abs, m.mean_abs, m.p99_abs, m.pixels_above, m.frac_above), (0, 0.0, 0.0, 0, 0.0))
        self.assertEqual(m.ssim, 1.0)
        self.assertEqual(m.mean_luma_diff, 0.0)
        self.assertEqual((m.width, m.height), (64, 36))

    def test_single_pixel(self) -> None:
        a = rgb(20, 30)
        b = a.copy()
        b[3, 4] = (100, 140, 90)  # max channel diff 40
        m = imgcmp.compare(b, a, threshold=16)
        self.assertEqual(m.max_abs, 40)
        self.assertEqual(m.pixels_above, 1)
        self.assertAlmostEqual(m.frac_above, 1 / 600)
        self.assertAlmostEqual(m.mean_abs, 40 / 600)
        self.assertEqual(m.p99_abs, 0.0)
        self.assertLess(m.ssim, 1.0)

    def test_threshold_is_strict(self) -> None:
        a = rgb(10, 10)
        b = rgb(10, 10, (116, 100, 100))  # exactly 16
        self.assertEqual(imgcmp.compare(b, a, threshold=16).pixels_above, 0)
        self.assertEqual(imgcmp.compare(b, a, threshold=15).pixels_above, 100)

    def test_luma_shift(self) -> None:
        a = rgb(16, 16, (50, 60, 70))
        b = rgb(16, 16, (60, 70, 80))
        m = imgcmp.compare(b, a)
        self.assertAlmostEqual(m.mean_luma_diff, 10.0, places=9)
        self.assertAlmostEqual(imgcmp.compare(a, b).mean_luma_diff, -10.0, places=9)
        self.assertAlmostEqual(float(imgcmp.luma(rgb(1, 1, (255, 0, 0)))[0, 0]), 0.299 * 255)

    def test_p99(self) -> None:
        a = rgb(10, 100)
        b = a.copy()
        b[0, :20] = (200, 100, 100)  # 20 of 1000 pixels differ by 100
        m = imgcmp.compare(b, a)
        self.assertEqual(m.p99_abs, 100.0)
        b2 = a.copy()
        b2[0, :5] = (200, 100, 100)  # 0.5%: the 99th percentile is still 0
        self.assertEqual(imgcmp.compare(b2, a).p99_abs, 0.0)

    def test_size_mismatch(self) -> None:
        with self.assertRaises(ValueError):
            imgcmp.compare(rgb(10, 10), rgb(10, 11))

    def test_check_tolerance(self) -> None:
        a = rgb(20, 20)
        b = a.copy()
        b[:2, :] = (180, 100, 100)  # 40 px differ by 80
        m = imgcmp.compare(b, a)
        self.assertEqual(imgcmp.check_tolerance(m, {}), [])
        v = imgcmp.check_tolerance(m, {"max_frac_above": 0.05, "max_abs": 50, "min_ssim": 0.999,
                                       "max_mean_abs": 100, "max_mean_luma_diff": 100, "max_p99_abs": 255})
        names = [x[0] for x in v]
        self.assertEqual(sorted(names), ["frac_above", "max_abs", "ssim"])
        with self.assertRaises(ValueError):
            imgcmp.check_tolerance(m, {"max_bogus": 1})
        self.assertEqual(imgcmp.check_tolerance(m, {"max_abs": None}), [])


class RegionTest(unittest.TestCase):
    def setUp(self) -> None:
        self.img = rgb(40, 60, (20, 20, 20))
        self.img[0:10, 0:10] = (200, 40, 30)
        self.img[20:40, 30:60] = np.random.default_rng(2).integers(0, 256, (20, 30, 3))

    def test_mean_color(self) -> None:
        ok = imgcmp.check_region(self.img, {"type": "mean_color", "rect": [0, 0, 10, 10], "rgb": [205, 40, 30], "tol": 6})
        self.assertTrue(ok.ok, ok)
        bad = imgcmp.check_region(self.img, {"type": "mean_color", "rect": [0, 0, 10, 10], "rgb": [40, 200, 30], "tol": 6})
        self.assertFalse(bad.ok)
        self.assertIn("200.0", bad.actual)

    def test_brighter(self) -> None:
        self.assertTrue(imgcmp.check_region(self.img, {"type": "brighter", "a": [0, 0, 10, 10], "b": [10, 0, 10, 10],
                                                       "min_diff": 30}).ok)
        self.assertFalse(imgcmp.check_region(self.img, {"type": "brighter", "a": [10, 0, 10, 10], "b": [0, 0, 10, 10],
                                                        "min_diff": 1}).ok)

    def test_contrast(self) -> None:
        # Either way round: a dark subject on a light background and a light one on a dark background.
        for a, b in (([0, 0, 10, 10], [10, 0, 10, 10]), ([10, 0, 10, 10], [0, 0, 10, 10])):
            self.assertTrue(imgcmp.check_region(self.img, {"type": "contrast", "a": a, "b": b, "min_diff": 30}).ok)
        self.assertFalse(imgcmp.check_region(self.img, {"type": "contrast", "a": [0, 0, 10, 10], "b": [0, 0, 10, 10],
                                                        "min_diff": 1}).ok)

    def test_uniformity(self) -> None:
        self.assertTrue(imgcmp.check_region(self.img, {"type": "not_uniform", "rect": [30, 20, 30, 20], "min_std": 20}).ok)
        self.assertFalse(imgcmp.check_region(self.img, {"type": "not_uniform", "rect": [10, 10, 20, 10]}).ok)
        self.assertTrue(imgcmp.check_region(self.img, {"type": "uniform", "rect": [10, 10, 20, 10], "max_std": 0.5}).ok)

    def test_bad_specs(self) -> None:
        with self.assertRaises(ValueError):
            imgcmp.check_region(self.img, {"type": "mean_color", "rect": [50, 30, 20, 20], "rgb": [0, 0, 0]})
        with self.assertRaises(ValueError):
            imgcmp.check_region(self.img, {"type": "mean_color", "rect": [0, 0, 0, 5], "rgb": [0, 0, 0]})
        with self.assertRaises(ValueError):
            imgcmp.check_region(self.img, {"type": "sparkle", "rect": [0, 0, 5, 5]})

    def test_masks(self) -> None:
        a = rgb(10, 10, (0, 0, 0))
        e = rgb(10, 10, (90, 90, 90))
        out = imgcmp.apply_masks(a, e, [[2, 3, 4, 5]])
        self.assertEqual(int((imgcmp.pixel_diff(out, e) == 0).sum()), 20)
        self.assertTrue((a == 0).all())  # input untouched


class FilesTest(unittest.TestCase):
    def test_diff_image(self) -> None:
        a = rgb(8, 12, (100, 100, 100))
        e = a.copy()
        e[1, 2] = (150, 100, 100)
        e[5, 5] = (104, 100, 100)
        e[6, 7] = (116, 100, 100)  # exactly the threshold: not masked
        d = imgcmp.diff_image(a, e, threshold=16, gain=4)
        self.assertEqual(d.shape, (8, 24, 3))
        self.assertEqual(tuple(d[1, 2]), (200, 0, 0))       # 50 * 4
        self.assertEqual(tuple(d[5, 5]), (16, 0, 0))        # below threshold: amplified only
        self.assertEqual(tuple(d[1, 12 + 2]), (255, 0, 0))  # red mask on the right panel
        self.assertEqual(tuple(d[5, 12 + 5]), (36, 35, 35))  # dimmed expected
        self.assertEqual(tuple(d[6, 12 + 7]), (40, 35, 35))

    def test_png_round_trip_drops_alpha(self) -> None:
        from PIL import Image
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "a.png"
            rgba = np.zeros((6, 7, 4), dtype=np.uint8)
            rgba[..., 0] = 10
            rgba[..., 3] = 255
            Image.fromarray(rgba, "RGBA").save(p)
            img = imgcmp.load_rgb(p)
            self.assertEqual(img.shape, (6, 7, 3))
            q = Path(td) / "sub" / "b.png"
            imgcmp.save_rgb(img, q)
            np.testing.assert_array_equal(imgcmp.load_rgb(q), img)

    def test_cli(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            a, b, c = (Path(td) / n for n in ("a.png", "b.png", "c.png"))
            imgcmp.save_rgb(rgb(20, 20), a)
            imgcmp.save_rgb(rgb(20, 20), b)
            img = rgb(20, 20)
            img[0, 0] = (0, 0, 0)
            imgcmp.save_rgb(img, c)
            out = io.StringIO()
            with redirect_stdout(out):
                self.assertEqual(imgcmp.main([str(a), str(b)]), 0)
                self.assertEqual(imgcmp.main([str(c), str(b), "--diff", str(Path(td) / "d.png")]), 1)
            self.assertTrue((Path(td) / "d.png").exists())
            self.assertIn("max 100", out.getvalue())
            err = io.StringIO()
            with redirect_stderr(err):
                self.assertEqual(imgcmp.main([str(a), str(Path(td) / "missing.png")]), 2)
            with redirect_stdout(io.StringIO()):
                self.assertEqual(imgcmp.main(["--region-mean", str(a), "0", "0", "5", "5"]), 0)


if __name__ == "__main__":
    unittest.main()
