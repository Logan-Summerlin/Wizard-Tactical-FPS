"""The clutter check of the map report: which solid things in a room it accepts."""
import unittest
from types import SimpleNamespace

import map_report
from map_report import Brush, Ent, MapReport, Source


class Clutter(unittest.TestCase):
    def findings(self, *boxes, entity="func_detail", texture="wall"):
        """What the check says of boxes (corner, opposite corner) in one room of 512 x 512 x 256."""
        src = Source("room", "")
        src.air = [SimpleNamespace(name="room", mins=(0, 0, 0), maxs=(512, 512, 256), sky=False)]
        src.ents[entity].append(Ent(entity, {}, [Brush(a, b, {texture}) for a, b in boxes]))
        rep = MapReport("test")
        map_report.check_clutter(src, rep)
        return [f for f in rep.findings if "solid thing" in f]

    def test_a_prop_is_clutter_and_cover_is_not(self):
        self.assertEqual(len(self.findings(((200, 200, 0), (232, 232, 40)))), 1)
        self.assertEqual(self.findings(((200, 200, 0), (296, 232, 40))), [])

    def test_props_that_touch_are_one_thing(self):
        self.assertEqual(self.findings(((200, 200, 0), (232, 232, 40)), ((232, 200, 0), (264, 232, 40))), [])

    def test_trim_that_catches_a_player_at_a_wall(self):
        self.assertEqual(len(self.findings(((0, 200, 0), (8, 296, 256)))), 1)
        self.assertEqual(self.findings(((0, 200, 0), (32, 296, 256))), [])

    def test_what_no_player_touches_is_no_clutter(self):
        self.assertEqual(self.findings(((200, 200, 0), (232, 232, 16))), [])  # a step
        self.assertEqual(self.findings(((200, 200, 128), (232, 232, 160))), [])  # over the heads
        self.assertEqual(self.findings(((200, 200, 0), (232, 232, 40)), entity="func_detail_illusionary"), [])
        self.assertEqual(self.findings(((200, 200, 0), (232, 232, 40)), texture="clip"), [])


if __name__ == "__main__":
    unittest.main()
