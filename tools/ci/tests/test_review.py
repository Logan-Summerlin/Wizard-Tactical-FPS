"""The review pages (tools/review): they show everything the game has, what they repeat of the game's source agrees with
it, and the walk through a map visits every room. No build and no compile."""
import json
import re
import struct
import sys
import unittest
from types import SimpleNamespace

from common import CONTENT, ROOT

sys.path[:0] = [str(ROOT / "tools" / "content_gen"), str(ROOT / "tools" / "review")]
import catalogue  # noqa: E402  (path set up above)
import tour  # noqa: E402
from assets import viewmodels  # noqa: E402


def entries(data):
    return {e["id"]: e for g in data["groups"] for e in g["entries"]}


def clips_in(model):
    """The names in the script, found in another way than catalogue does."""
    lines = (CONTENT / "models" / f"{model}.gqc").read_text(encoding="utf-8").splitlines()
    return {ln.split()[1] for ln in lines if ln.split()[:1] == ["anim"]}


class Catalogue(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.weapons, cls.characters = catalogue.weapons(), catalogue.characters()

    def test_every_item_of_the_hand_is_shown(self):
        shown = entries(self.weapons)
        self.assertLessEqual(set(viewmodels.ITEMS), set(shown))
        items = catalogue.definitions("items.gdf", "item")
        self.assertEqual({n for n, i in items.items() if catalogue.value(i, "slot") not in ("equipment", "objective")},
                         set(shown))

    def test_every_weapon_with_a_model_has_an_idle_picture(self):
        shown = entries(catalogue.idle(self.weapons))
        self.assertEqual(set(shown), set(viewmodels.ITEMS))
        self.assertEqual([e["source"] for e in shown.values() if not (ROOT / e["source"]).is_file()], [])

    def test_every_clip_of_a_weapon_is_shown(self):
        for name in viewmodels.ITEMS:
            first = entries(self.weapons)[name]["views"][0]
            self.assertEqual({c["name"] for c in first["clips"]}, clips_in(f"viewmodels/v_{name}"), name)

    def test_every_character_and_clip_is_shown(self):
        shown = entries(self.characters)
        voices = catalogue.definitions("voices.gdf", "voice")
        self.assertLessEqual(set(voices), set(shown))
        for name, entry in shown.items():
            clips = entry["views"][0]["clips"]
            self.assertEqual({c["name"] for c in clips}, clips_in(f"characters/{name}"), name)
            self.assertNotIn("Other", {c["group"] for c in clips}, "a new clip needs a place in CLIP_GROUPS")

    def test_a_packed_model_has_its_textures_inside(self):
        path = catalogue.models_of(self.weapons)[0]
        packed = catalogue.pack_model(path)
        length = struct.unpack_from("<I", packed, 12)[0]
        doc, binary = json.loads(packed[20:20 + length]), packed[28 + length:]
        self.assertEqual(struct.unpack_from("<I", packed, 8)[0], len(packed))
        self.assertEqual(doc["buffers"][0]["byteLength"], len(binary))
        for image in doc["images"]:
            view = doc["bufferViews"][image["bufferView"]]
            self.assertEqual(binary[view["byteOffset"]:][:4], b"\x89PNG")

    def test_an_event_lies_inside_its_clip(self):
        for data in (self.weapons, self.characters):
            for entry in entries(data).values():
                for clip in (c for v in entry["views"] for c in v["clips"]):
                    for frame, name in clip.get("events", ()):
                        self.assertLessEqual(frame / 30, clip["seconds"], (entry["id"], clip["name"], name))


class SameAsTheGame(unittest.TestCase):
    def test_the_cast_clips_are_those_of_held_gdf(self):
        header = (CONTENT / "defs" / "held.gdf").read_text(encoding="utf-8")
        table = dict(re.findall(r"^//   (\w+) +(cast\w*|melee)\b", header, re.M))
        del table["class"]      # the heading
        self.assertEqual(table, catalogue.CAST_CLIPS)

    def test_the_viewer_has_the_numbers_of_the_renderer(self):
        viewer = (ROOT / "tools/review/web/viewer.js").read_text(encoding="utf-8")
        model = (ROOT / "engine/render/model.cpp").read_text(encoding="utf-8")
        for ours, theirs in (("INK_PIXELS", "kInkPixels"), ("INK_MAX", "kInkMaxUnits"),
                             ("INK_LINES", "kInkReferenceLines"), ("SELF_ILLUM", "kSelfIllumScale")):
            number = [re.search(rf"\b{name} = ([\d.]+)", text) for name, text in ((ours, viewer), (theirs, model))]
            self.assertEqual(float(number[0][1]), float(number[1][1].rstrip(".")), ours)


def box(name, mins, maxs, sky=False):
    return SimpleNamespace(name=name, mins=mins, maxs=maxs, sky=sky)


class Tour(unittest.TestCase):
    # Three rooms in a row, a fourth behind the first, the sky above the second.
    AIR = (box("a", (0, 0, 0), (512, 512, 256)), box("ab", (512, 200, 0), (560, 328, 128)),
           box("b", (560, 0, 0), (1072, 512, 256), sky=True), box("c", (1072, 0, 0), (1584, 512, 256)),
           box("d", (-256, 0, 0), (0, 512, 256)), box("b_sky", (560, 0, 256), (1072, 512, 512), sky=True))

    def test_doors_and_the_sky_are_no_rooms(self):
        self.assertEqual([a.name for a in self.AIR if tour.is_room(a, self.AIR)], ["a", "b", "c", "d"])

    def test_a_yard_with_a_hole_in_its_floor_is_a_room(self):
        yard = box("yard", (0, 0, 0), (512, 512, 512), sky=True)
        self.assertTrue(tour.is_room(yard, (yard, box("cellar", (0, 0, -256), (128, 128, 0)))))

    def test_the_walk_visits_every_room_once_and_the_near_ones_first(self):
        self.assertEqual(tour.walk(self.AIR, {"a", "b", "c", "d"}, "c"), ["c", "b", "a", "d"])


if __name__ == "__main__":
    unittest.main()
