"""The growth measures of the soak test on synthetic stats lines."""
import unittest

import soak


def line(t: float, name: str, heap_kib: float) -> str:
    return f"INFO: ds: stats: t={t} map={name} heap={heap_kib * 1024} rss=0 alloc_ticks=0"


class Growth(unittest.TestCase):
    def visits(self, leak_per_visit: float, leak_per_minute: float) -> list[soak.Visit]:
        levels = {"a": 1000.0, "b": 9000.0}
        log = [line(visit * 60 + s, name, levels[name] + visit * leak_per_visit + s / 60 * leak_per_minute)
               for visit, name in enumerate("abab") for s in range(0, 60, 5)]
        return soak.settled(soak.parse_stats("\n".join(log)), "heap", 0.0)

    def test_the_level_of_another_map_is_not_growth(self):
        visits = self.visits(0, 0)
        self.assertEqual([(name, len(seg)) for name, seg in visits], [(n, 9) for n in "abab"])
        self.assertAlmostEqual(soak.slope([seg for _, seg in visits]), 0)
        self.assertEqual(soak.revisit_growth(visits, 0), {"a": 0, "b": 0})

    def test_leaks(self):
        self.assertAlmostEqual(soak.slope([seg for _, seg in self.visits(0, 300)]), 300)
        self.assertAlmostEqual(soak.revisit_growth(self.visits(100, 0), 0)["a"], 100)

    def test_skipped_visits_need_two_more(self):
        self.assertEqual(soak.revisit_growth(self.visits(100, 0), 1), {})
