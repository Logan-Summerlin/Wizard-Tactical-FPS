"""The glove check of the content validator (tools/content_gen/assets/validate.py): it accepts the
committed atlases and rejects a hand painted in its owner's skin tone.

Run: python3 -m unittest discover -s tools/ci/tests -p 'test_gloves.py'
"""

import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "content_gen"))

from assets import characters, layout, validate  # noqa: E402
from assets.characters.paint import RECTS        # noqa: E402

ATLASES = REPO / "content" / "textures" / "models"


def paint_region(name: str, rect, colour, out: Path) -> list[str]:
    """The errors of the check when one region of an atlas has one colour."""
    im = Image.open(ATLASES / f"{name}.png").convert("RGB")
    x, y, w, h = rect
    im.paste(tuple(colour), (x, y, x + w, y + h))
    im.save(out / f"{name}.png")
    report = validate.Report()
    validate.check_gloves(report, out)
    return report.errors


class GloveCheckTest(unittest.TestCase):
    def test_committed_atlases_have_gloves(self):
        report = validate.Report()
        validate.check_gloves(report, ATLASES)
        self.assertEqual(report.errors, [])
        self.assertGreater(report.checks, len(characters.ROSTER))

    def test_bare_character_hand_is_rejected(self):
        name = characters.ROSTER[0]
        with tempfile.TemporaryDirectory() as tmp:
            errors = paint_region(name, RECTS["hand"], characters.load(name).SKIN, Path(tmp))
        self.assertEqual(len(errors), 1, errors)
        self.assertIn(name, errors[0])

    def test_bare_viewmodel_hand_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            errors = paint_region("v_dagger", layout.VSTAFF["glove_finger"], validate.BARE_HANDS, Path(tmp))
        self.assertEqual(len(errors), 1, errors)
        self.assertIn("v_dagger", errors[0])


if __name__ == "__main__":
    unittest.main()
