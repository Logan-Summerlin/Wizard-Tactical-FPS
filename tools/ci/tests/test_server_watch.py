"""The alarms of tools/package/server_watch.py on made-up counters."""
import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "package"))
import server_watch  # noqa: E402  (path set up above)
from server_watch import Counters, Limits, Watch  # noqa: E402


class Parsing(unittest.TestCase):
    def test_counters(self):
        stat = "cpu  10 1 20 300 9 2 3 40 0 0\ncpu0 1 1 1 1 1 1 1 1 0 0\n"
        net = ("Inter-|   Receive  |  Transmit\n face |bytes packets errs drop fifo frame compressed multicast|bytes\n"
               "    lo: 5 0 0 0 0 0 0 0 5 0 0 0 0 0 0 0\n  eth0:7 0 0 0 0 0 0 0 1000 0 0 0 0 0 0 0\n")
        self.assertEqual(server_watch.parse_counters(stat, net), Counters(36, 40, 385, 1000))

    def test_skips(self):
        def entry(port: int, message: object) -> str:
            return json.dumps({"_SYSTEMD_UNIT": f"spellstrike@{port}.service", "MESSAGE": message})
        journal = "\n".join([entry(1, "INFO: ds: stats: t=1 map=a skips=2 heap=5"), entry(2, "net: hello"),
                             entry(1, "INFO: ds: stats: t=2 map=a skips=3 heap=5"), entry(3, None)])
        self.assertEqual(server_watch.parse_skips(journal), {"spellstrike@1.service": 3})


class Alarms(unittest.TestCase):
    def setUp(self):
        self.watch = Watch(Limits(core=80, steal=5, day_gb=100))
        self.now = Counters(0, 0, 0, 0)
        self.minute(0)

    def minute(self, core: float, steal: float = 0, sent: int = 0, skips: dict[str, int] | None = None) -> list[str]:
        n = self.now
        self.now = Counters(n.busy + int(core * 60), n.steal + int(steal * 60), n.total + 6000, n.sent + sent)
        return self.watch.step(self.now, skips or {})

    def test_a_load_must_last_ten_minutes_and_is_told_once_an_hour(self):
        self.assertEqual([self.minute(90) for _ in range(9)], [[]] * 9)
        self.assertEqual(self.minute(70), [])
        told = [i for i in range(100) if self.minute(90)]
        self.assertEqual(told, [9, 69])

    def test_steal(self):
        alarms = [self.minute(20, steal=6) for _ in range(10)]
        self.assertEqual(alarms[:9], [[]] * 9)
        self.assertIn("steal", alarms[9][0])

    def test_every_new_skip_is_told(self):
        self.assertEqual(self.minute(0, skips={"a": 0}), [])
        self.assertEqual(self.minute(0, skips={"a": 2}), ["a fell behind and skipped ticks 2 times"])
        self.assertEqual(self.minute(0, skips={"a": 2}), [])
        self.assertEqual(self.minute(0, skips={"a": 0}), [])  # started again
        self.assertEqual(len(self.minute(0, skips={"a": 1})), 1)

    def test_the_traffic_of_a_day(self):
        per_minute = 80 * 10**6  # 115 GB in 24 hours
        first = next(i for i in range(2000) if self.minute(0, sent=per_minute))
        self.assertEqual(first, 1250)  # the minute after 100 GB
        quiet = [self.minute(0) for _ in range(1500)]
        self.assertEqual(quiet[-1], [])


if __name__ == "__main__":
    unittest.main()
