"""What the load test of many servers makes of /proc and of the servers' logs."""
import unittest

import server_farm
from common import InfraError
from server_farm import CoreTimes, Result, Sample


def stats(p99: float, skips: int) -> str:
    return f"INFO: ds: stats: t=5.0 map=keep ticks=320 p99_ms={p99} skips={skips} rss=1\n"


class Measures(unittest.TestCase):
    def test_proc(self):
        stat = "cpu  9 9 9 9 9 9 9 9 0 0\ncpu0 1 2 3 40 5 6 7 8 0 0\ncpu1 0 0 0 0 0 0 0 0 0 0\n"
        self.assertEqual(server_farm.parse_core(stat, 0), CoreTimes(busy=19, steal=8, total=72))
        with self.assertRaises(InfraError):
            server_farm.parse_core(stat, 2)
        self.assertEqual(server_farm.parse_process_jiffies("12 (a ) b) S 1 1 1 0 -1 4 5 0 6 0 70 30 0 0 20"), 100)

    def test_result_counts_the_window_only(self):
        hz = server_farm.TICK_HZ
        before = Sample(100.0, 1000, CoreTimes(0, 0, 0))
        after = Sample(110.0, 1000 + 5 * hz, CoreTimes(6 * hz, hz, 10 * hz))
        early = stats(9.0, 4)
        logs = [(early, early + stats(0.5, 4) + stats(0.7, 4)), (early, early + stats(1.5, 6)),
                (early, early + stats(0.6, 4))]
        r = server_farm.result_of(before, after, logs, 2048)
        self.assertEqual(r, Result(servers_pct=50.0, core_pct=60.0, steal_pct=10.0, p99_median_ms=0.7, p99_worst_ms=1.5,
                                   skips=2, memory_mib=2.0, gates=None))
        with self.assertRaises(InfraError):
            server_farm.result_of(before, after, [(early, early)], 0)

    def test_compare(self):
        def runs(*pct: float) -> list[Result]:
            return [Result(p, p, 0, 1.0, 1.0, 0, 100.0, 15) for p in pct]
        lines = server_farm.compare(runs(60, 50, 70), runs(30, 45, 40))
        self.assertEqual(lines[0], "processor: 60.00% (50.00 to 70.00) -> 40.00% (30.00 to 45.00), -33%")


if __name__ == "__main__":
    unittest.main()
