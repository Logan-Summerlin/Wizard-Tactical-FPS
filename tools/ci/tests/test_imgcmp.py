"""Image metrics on images whose differences are known."""
import unittest

import imgcmp
import numpy as np


def noise(seed: int = 1, size: tuple[int, int] = (40, 60)) -> np.ndarray:
    return np.random.default_rng(seed).integers(0, 200, (*size, 3), dtype=np.uint8)


class Compare(unittest.TestCase):
    def test_identical(self):
        m = imgcmp.compare(noise(), noise())
        self.assertEqual((m["max_abs"], m["mean_abs"], m["frac_above"], m["ssim"]), (0, 0, 0, 1))

    def test_one_changed_pixel(self):
        image = noise()
        image[3, 4] = (200, 0, 0)
        image[3, 5, 1] ^= 1
        expected = image.copy()
        expected[3, 4] = (170, 5, 0)
        m = imgcmp.compare(image, expected)
        self.assertEqual(m["max_abs"], 30)
        self.assertAlmostEqual(m["mean_abs"], 30 / 2400)
        self.assertAlmostEqual(m["frac_above"], 1 / 2400)

    def test_uniform_shift_keeps_the_structure(self):
        m = imgcmp.compare(noise() + np.uint8(10), noise())
        self.assertAlmostEqual(m["luma_diff"], 10)
        self.assertEqual(m["frac_above"], 0)
        self.assertGreater(m["ssim"], 0.98)

    def test_ssim_of_constant_images(self):
        # Without variance or covariance only the luminance term is left.
        a, b = np.full((11, 11), 100.0), np.full((11, 11), 120.0)
        c1 = 2.55**2
        self.assertAlmostEqual(imgcmp.ssim(a, b), (2 * 100 * 120 + c1) / (100**2 + 120**2 + c1))

    def test_unrelated_images(self):
        self.assertLess(imgcmp.compare(noise(1), noise(2))["ssim"], 0.2)

    def test_violations(self):
        m = {"max_abs": 5, "mean_abs": 0.5, "ssim": 0.9}
        self.assertEqual(imgcmp.violations(m, {"mean_abs": 0.5, "ssim": 0.9}), [])
        self.assertEqual(len(imgcmp.violations(m, {"max_abs": 4, "ssim": 0.95})), 2)

    def test_mask(self):
        image, expected = noise(1), noise(2)
        masked = imgcmp.mask(image, expected, [[5, 10, 20, 8]])
        self.assertTrue((masked[10:18, 5:25] == expected[10:18, 5:25]).all())
        self.assertTrue((masked[:10] == image[:10]).all())


class Regions(unittest.TestCase):
    def setUp(self):
        self.image = np.zeros((20, 40, 3), dtype=np.uint8)
        self.image[:, 20:] = (100, 50, 20)

    def check(self, **spec) -> bool:
        return imgcmp.check_region(self.image, {"name": "test", **spec}) == ""

    def test_assertions(self):
        left, right, both = [0, 0, 20, 20], [20, 0, 20, 20], [10, 0, 20, 20]
        self.assertTrue(self.check(type="mean_color", rect=right, rgb=[95, 55, 20], tol=5))
        self.assertFalse(self.check(type="mean_color", rect=right, rgb=[94, 50, 20], tol=5))
        self.assertTrue(self.check(type="brighter", a=right, b=left, min_diff=50))
        self.assertFalse(self.check(type="brighter", a=left, b=right, min_diff=50))
        self.assertTrue(self.check(type="contrast", a=left, b=right, min_diff=50))
        self.assertTrue(self.check(type="uniform", rect=left, max_std=1))
        self.assertFalse(self.check(type="uniform", rect=both, max_std=1))
        self.assertTrue(self.check(type="not_uniform", rect=both, min_std=20))

    def test_rect_outside_the_image(self):
        with self.assertRaises(ValueError):
            self.check(type="uniform", rect=[30, 0, 20, 5], max_std=1)
