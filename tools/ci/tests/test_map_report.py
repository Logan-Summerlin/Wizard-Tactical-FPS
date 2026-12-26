"""The design rules of the map report: what it says of small made-up rooms, and that every Sunder map, shipped or for
tests, keeps them. No compile: the layouts are built in memory."""
import unittest
from types import SimpleNamespace

import map_report
from common import shipped_maps
from map_report import Brush, Ent, MapReport, Source

TEST_KEEPS = ("ashford_gb", "ashford_mvp")


def room(name="room", size=512):
    """A room with its corner at the origin, 256 high."""
    return SimpleNamespace(name=name, mins=(0, 0, 0), maxs=(size, 512, 256), sky=False)


class Clutter(unittest.TestCase):
    def findings(self, *boxes, entity="func_detail", texture="wall"):
        """What the check says of boxes (corner, opposite corner) in one room."""
        src = Source("room", "", air=[room()])
        src.ents[entity].append(Ent(entity, {}, [Brush(a, b, {texture}) for a, b in boxes]))
        rep = MapReport("test")
        map_report.check_clutter(src, rep)
        return rep.findings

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


class Fires(unittest.TestCase):
    def findings(self, z, size=512):
        src = Source("room", "", air=[room(size=size)])
        src.ents["env_sprite"].append(Ent("env_sprite", {"model": "sprites/flame", "origin": f"32 256 {z}"}, []))
        rep = MapReport("test")
        map_report.check_fires(src, rep)
        return rep.findings

    def test_fire_burns_over_the_heads_or_in_a_hearth(self):
        self.assertEqual(self.findings(150), [])
        self.assertEqual(len(self.findings(40)), 1)  # a brazier
        self.assertEqual(self.findings(40, size=56), [])  # a recess


class Layouts(unittest.TestCase):
    def test_every_sunder_map_keeps_the_design_rules(self):
        for name in (*shipped_maps(), *TEST_KEEPS):
            with self.subTest(name):
                rep = MapReport(name)
                map_report.check_source(map_report.load_source(name), rep)
                self.assertEqual(rep.findings, [])


if __name__ == "__main__":
    unittest.main()
