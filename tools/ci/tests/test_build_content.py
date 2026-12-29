"""Tests of the incremental content build: what is built again, what is deleted."""
import contextlib
import io
import os
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tools" / "content_gen")]
import build_maps  # noqa: E402  (path set up above)
from build_content import Builder, Job  # noqa: E402

# A compiler that copies its input and appends its options: <tool> <input> [options] -o <output>.
TOOL = """import sys
a = sys.argv[1:]
if "--fail" in a: sys.exit(1)
open(a[-1], "w").write(open(a[0]).read() + " ".join(a[1:-2]))
"""


@unittest.skipIf(os.name == "nt", "the stand-in compiler is a script")
class BuildContent(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.dir = Path(folder.name)
        (self.dir / "bin").mkdir()
        self.tool = self.dir / "bin" / "tool"
        self.tool.write_text(f"#!{sys.executable}\n{TOOL}")
        self.tool.chmod(0o755)
        self.a, self.b, self.shared = (self.dir / n for n in ("a.txt", "b.txt", "shared.txt"))
        for path in (self.a, self.b, self.shared):
            path.write_text(path.stem)

    def build(self, *sources, options=(), force=False, **kwargs):
        """One run of the program: (outputs built, failures)."""
        builder = Builder(self.dir / "bin", self.dir / "base", 2, force=force)
        jobs = [Job(Path("x") / f"{s.stem}.out", [s, self.shared], [self.tool, s, *options]) for s in sources]
        with contextlib.redirect_stdout(io.StringIO()):
            builder.run_jobs("x", jobs, **kwargs)
        return builder.built, len(builder.failures)

    def test_only_what_changed(self):
        self.assertEqual(self.build(self.a, self.b), (2, 0))
        self.assertEqual(self.build(self.a, self.b), (0, 0))
        self.a.write_text("new")
        self.assertEqual(self.build(self.a, self.b), (1, 0))
        self.shared.write_text("new")  # an input every output has
        self.assertEqual(self.build(self.a, self.b), (2, 0))
        self.a.touch()  # a new time alone is no change
        self.assertEqual(self.build(self.a, self.b), (0, 0))
        self.assertEqual(self.build(self.a, self.b, force=True), (2, 0))

    def test_other_options_and_tools_build_again(self):
        self.build(self.a, options=["--fast"])
        self.assertEqual(self.build(self.a), (1, 0))
        self.assertEqual((self.dir / "base/x/a.out").read_text(), "a")
        self.assertEqual(self.build(self.a, extra=["--reuse"]), (0, 0))
        self.tool.write_text(self.tool.read_text() + "# newer\n")
        self.assertEqual(self.build(self.a), (1, 0))

    def test_an_output_without_a_source_is_deleted(self):
        self.build(self.a, self.b)
        other = self.dir / "base/x/own.out"
        other.write_text("not from this build")
        self.build(self.a)
        self.assertFalse((self.dir / "base/x/b.out").exists())
        self.assertTrue(other.exists())

    def test_a_failure_is_tried_again_and_stops_nothing_else(self):
        self.assertEqual(self.build(self.a, options=["--fail"]), (0, 1))
        self.assertEqual(self.build(self.a, options=["--fail"]), (0, 1))
        self.assertEqual(self.build(self.a, self.b, skip={"x/a.out"}), (1, 0))
        self.assertFalse((self.dir / "base/x/a.out").exists())


class BuildMaps(unittest.TestCase):
    def test_generated_maps_without_a_layout_are_deleted(self):
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder)
            text = "// Game: Spellstrike\n// Format: Valve\n// entity 0\n{\n}\n"
            build_maps.write(out / "gone.map", text)
            build_maps.write(out / "gb_box.map", text)
            (out / "drawn.map").write_text(text)
            with contextlib.redirect_stdout(io.StringIO()):
                build_maps.remove_orphans(out)
            self.assertEqual({p.name for p in out.glob("*.map")}, {"gb_box.map", "drawn.map"})


if __name__ == "__main__":
    unittest.main()
