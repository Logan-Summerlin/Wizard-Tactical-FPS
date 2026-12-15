#!/usr/bin/env python3
"""Unit tests for tools/ci/render_check.py and tools/ci/smoke.py without a GPU:
cases-file validation, case selection (same_as / culling partners), the client
command lines, profile names, the committed cases.json against the committed
references, the exit codes of usage and infrastructure errors, and whole runs
against fake client executables (Python scripts that write a screenshot,
benchmark JSON and log lines): pass on identical images, fail on a changed
image, --update writing references + CHANGELOG, --repeat catching a
nondeterministic client, smoke assertions (exit codes, validation errors,
benchmark JSON, RSS, negative control).

POSIX only for the fake-client runs (executable scripts); needs numpy + Pillow.

Usage:
    python3 tools/ci/tests/test_render_check.py      (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import io
import json
import os
import sys
import tempfile
import textwrap
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path
from unittest import mock

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import render_check  # noqa: E402  (path set up above)
import smoke  # noqa: E402

ROOT = HERE.parents[2]

FAKE_CLIENT = textwrap.dedent("""\
    #!{python}
    # Fake spellstrike / modelview for tools/ci tests: understands -userdir, -width,
    # -height, -benchmap, +commands. Env: FAKE_VALUE (grey level), FAKE_NOISE (random
    # pixels), FAKE_EXIT (exit code), FAKE_ERROR (log an ERROR line), FAKE_MISSING
    # (log a missing-texture warning).
    import json, os, random, sys
    from PIL import Image
    a = sys.argv[1:]
    def opt(name, default=None):
        return a[a.index(name) + 1] if name in a else default
    user = opt("-userdir"); w = int(opt("-width", 64)); h = int(opt("-height", 36))
    cmds, cur = [], None
    for x in a:
        if x.startswith("+"):
            cur = [x[1:]]; cmds.append(cur)
        elif cur is not None and not (x.startswith("-") and not x[1:2].isdigit()):
            cur.append(x)
        else:
            cur = None
    print("Spellstrike (fake)")
    print("render: GL | llvmpipe (LLVM 20.1.2, 256 bits) | 4.5 (Core Profile) Mesa 25.2.8")
    print("render: graphics API validation on, strict (-gfxstrict)")
    value = int(os.environ.get("FAKE_VALUE", "100"))
    if any(c[0] == "r_fullbright" and c[1:] == ["1"] for c in cmds):
        value += 60
    if os.environ.get("FAKE_NOVIS_DIFF") and any(c[0] == "r_novis" and c[1:] == ["1"] for c in cmds):
        value += 40   # r_novis 1 draws something the PVS view does not
    errors = 1 if any(c[0] == "r_gfx_selftest" for c in cmds) else 0
    for c in cmds:
        if c[0] == "screenshot":
            img = Image.new("RGB", (w, h), (value, value, value))
            px = img.load()
            for y in range(h):
                for x in range(0, w, 8):
                    px[x, y] = px[x + 1, y] = (value // 4, value // 4, 255)
            if os.environ.get("FAKE_NOISE"):
                for _ in range(50):
                    px[random.randrange(w), random.randrange(h)] = (random.randrange(256), 0, 0)
            os.makedirs(os.path.join(user, "screenshots"), exist_ok=True)
            img.save(os.path.join(user, "screenshots", c[1] + ".png"))
        if c[0] == "world_stats":
            nv = any(k[0] == "r_novis" and k[1:] == ["1"] for k in cmds)
            print("world_stats: leaf 3 cluster 2 draw_all %d pvs_leafs 4 visible_leafs 3 surfaces 10 triangles %d "
                  "batches 2" % (1 if nv else 0, 300 if nv else 100))
        if c[0] == "cmdlist":
            print("cmdlist (fake)")
    bm = opt("-benchmap")
    if bm:
        os.makedirs(os.path.join(user, "benchmarks"), exist_ok=True)
        json.dump({{"map": bm, "frames": int(os.environ.get("FAKE_FRAMES", "200")), "avg_fps": 100.0,
                   "rss_peak_mb": 120.0}},
                  open(os.path.join(user, "benchmarks", bm + ".json"), "w"))
    if os.environ.get("FAKE_ERROR"):
        print("ERROR: something broke")
    if os.environ.get("FAKE_MISSING"):
        print("WARNING: render: texture '%s' not found (.gtex/.png/.tga)" % os.environ["FAKE_MISSING"])
    errors = int(os.environ.get("FAKE_GFX_ERRORS", errors))
    print("render: shut down (%d graphics validation error(s))" % errors)
    sys.exit(int(os.environ.get("FAKE_EXIT", "3" if errors and "-gfxstrict" in a else "0")))
    """)

FAKE_TEXC = textwrap.dedent("""\
    #!{python}
    import sys, shutil
    a = sys.argv[1:]
    shutil.copyfile(a[0], a[a.index("-o") + 1])
    """)


def write_exe(path: Path, text: str) -> None:
    path.write_text(text.format(python=sys.executable), encoding="utf-8")
    path.chmod(0o755)


def make_build(root: Path, maps: tuple[str, ...] = ("fake_map",)) -> Path:
    b = root / "build"
    (b / "bin").mkdir(parents=True)
    (b / "base" / "maps").mkdir(parents=True)
    (b / "base" / "default.cfg").write_text("// fake\n")
    for m in maps:
        (b / "base" / "maps" / f"{m}.gbsp").write_bytes(b"GBSP")
    for exe in ("spellstrike", "modelview"):
        write_exe(b / "bin" / exe, FAKE_CLIENT)
    write_exe(b / "bin" / "texc", FAKE_TEXC)
    return b


def cases_doc(cases: list[dict], checks: list[dict] | None = None) -> dict:
    return {"version": 1,
            "defaults": {"size": [64, 36], "time": 0.05, "wait": 2,
                         "app_cvars": {"spellstrike": {"cl_drawhud": "0"}, "modelview": {"mv_hud": "0"}},
                         "tolerance": {"pixel_threshold": 16, "max_frac_above": 0.002, "max_mean_abs": 1.0,
                                       "min_ssim": 0.995, "max_mean_luma_diff": 0.5}},
            "cases": cases, "checks": checks or []}


def run_main(mod, argv: list[str]) -> tuple[int, str]:
    out, err = io.StringIO(), io.StringIO()
    with redirect_stdout(out), redirect_stderr(err):
        code = mod.main(argv)
    return code, out.getvalue() + err.getvalue()


class CasesFileTest(unittest.TestCase):
    def load(self, doc: dict):
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "cases.json"
            p.write_text(json.dumps(doc, indent=1))
            return render_check.load_cases(p)

    def test_valid_and_defaults(self) -> None:
        cases, checks, _ = self.load(cases_doc([
            {"name": "a", "map": "m", "camera": [1, 2, 3, 4, 5], "cvars": {"r_fog": "0"}},
            {"name": "b", "app": "modelview", "tolerance": {"min_ssim": 0.9}, "size": [80, 40]}]))
        a, b = cases
        self.assertEqual(a.cvars, [("cl_drawhud", "0"), ("r_fog", "0")])
        self.assertEqual(a.size, (64, 36))
        self.assertEqual(a.tolerance["min_ssim"], 0.995)
        self.assertEqual(b.tolerance["min_ssim"], 0.9)
        self.assertEqual(b.tolerance["max_mean_abs"], 1.0)
        self.assertEqual(b.cvars, [("mv_hud", "0")])
        self.assertEqual(b.size, (80, 40))
        self.assertGreater(a.line, 0)
        self.assertEqual(checks, [])

    def test_rejects_bad_files(self) -> None:
        bad = [
            cases_doc([{"name": "A", "map": "m"}]),                                 # name pattern
            cases_doc([{"name": "a", "map": "m"}, {"name": "a", "map": "m"}]),      # duplicate
            cases_doc([{"name": "a", "map": "m", "zoom": 2}]),                      # unknown key
            cases_doc([{"name": "a"}]),                                             # spellstrike needs a map
            cases_doc([{"name": "a", "map": "m", "camera": [1, 2, 3]}]),            # camera arity
            cases_doc([{"name": "a", "map": "m", "same_as": "nope"}]),              # dangling same_as
            cases_doc([{"name": "a", "map": "m", "app": "doom"}]),                  # app
            cases_doc([{"name": "a", "map": "m"}], [{"type": "speed", "pvs": "a", "novis": "a"}]),
            cases_doc([{"name": "a", "map": "m"}], [{"type": "culling", "pvs": "a", "novis": "zz"}]),
            {"version": 2, "cases": []},
        ]
        for doc in bad:
            with self.assertRaises(render_check.UsageError, msg=json.dumps(doc)[:120]):
                self.load(doc)

    def test_selection_pulls_partners(self) -> None:
        cases, checks, _ = self.load(cases_doc(
            [{"name": "v", "map": "m", "stats": True}, {"name": "v_novis", "map": "m", "stats": True, "same_as": "v"},
             {"name": "x", "map": "m"}, {"name": "y", "map": "m", "same_as": "x"}],
            [{"type": "culling", "pvs": "v", "novis": "v_novis"}]))
        sel, chk = render_check.select_cases(cases, checks, "v_novis")
        self.assertEqual([c.name for c in sel], ["v", "v_novis"])
        self.assertEqual(len(chk), 1)
        sel, chk = render_check.select_cases(cases, checks, "y")
        self.assertEqual([c.name for c in sel], ["x", "y"])
        self.assertEqual(chk, [])
        self.assertEqual(len(render_check.select_cases(cases, checks, None)[0]), 4)
        with self.assertRaises(render_check.UsageError):
            render_check.select_cases(cases, checks, "nothing*")

    def test_argv(self) -> None:
        cases, _, _ = self.load(cases_doc([
            {"name": "s", "map": "rt_x", "camera": [-400, 0, 96.5, -10, 0], "cvars": {"r_novis": "1"},
             "commands": ["testdlight 1 0.4 0.1 300"], "stats": True},
            {"name": "m", "app": "modelview", "map": "rt_y", "camera": [1, 2, 3, 4, 5], "commands": ["mv_fx scorch 2"]}]))
        b = render_check.Build(Path("/b"), Path("/b/bin"), Path("/b/base"))
        a = render_check.case_argv(cases[0], b, Path("/g"), Path("/u"), ["r_fullbright 1"])
        tail = a[a.index("-gfxstrict") + 1:]
        self.assertEqual(tail, ["+sv_cheats", "1", "+r_fixed_time", "0.05", "+cl_drawhud", "0", "+r_novis", "1", "+map", "rt_x",
                                "+setviewpos", "-400", "0", "96.5", "-10", "0", "+testdlight", "1", "0.4", "0.1", "300",
                                "+r_fullbright", "1", "+wait", "2", "+screenshot", "s", "+world_stats", "+wait", "2",
                                "+quit"])
        for flag in ("-basedir", "-game", "-userdir", "-width", "-height", "-gfxdebug", "-nomessagebox"):
            self.assertIn(flag, a)
        m = render_check.case_argv(cases[1], b, Path("/g"), Path("/u"), [])
        self.assertEqual(m[m.index("-map") + 1], "rt_y")
        tail = m[m.index("-gfxstrict") + 1:]
        self.assertEqual(tail[:12], ["-map", "rt_y", "+r_fixed_time", "0.05", "+mv_fixed_dt", "0.016", "+mv_hud", "0",
                                     "+setpos", "1", "2", "3"])
        self.assertIn("+setang", tail)
        self.assertLess(tail.index("+setang"), tail.index("+mv_fx"))

    def test_profiles(self) -> None:
        self.assertEqual(render_check.profile_from_renderer("GL", "llvmpipe (LLVM 20.1.2, 256 bits)"), "llvmpipe")
        self.assertEqual(render_check.profile_from_renderer("GL", "NVIDIA GeForce RTX 3060/PCIe/SSE2"),
                         "gl-nvidia-geforce-rtx-3060-pcie-sse2")
        self.assertIsNone(render_check.profile_from_renderer(None, None))


class CommittedCasesTest(unittest.TestCase):
    """The committed cases.json is consistent with the maps and references."""

    def test_committed_cases(self) -> None:
        cases, checks, _ = render_check.load_cases(render_check.DEFAULT_CASES)
        self.assertGreaterEqual(len(cases), 40)
        golden = render_check.GOLDEN / "llvmpipe"
        content_maps = {p.stem for p in (ROOT / "content" / "maps").glob("*.map")}
        for c in cases:
            with self.subTest(case=c.name):
                if c.reference:
                    self.assertTrue((golden / f"{c.name}.png").exists(), f"missing reference for {c.name}")
                if c.map:
                    self.assertTrue((render_check.TEST_MAPS / f"{c.map}.map").exists() or c.map in content_maps, c.map)
                self.assertTrue(c.purpose, "every case states its purpose")
                w, h = c.size
                rects = [r for spec in c.regions for r in (spec.get("rect"), spec.get("a"), spec.get("b")) if r] + c.masks
                for x, y, rw, rh in rects:
                    self.assertTrue(0 <= x and 0 <= y and x + rw <= w and y + rh <= h, f"rect {[x, y, rw, rh]}")
        refs = {p.stem for p in golden.glob("*.png")}
        self.assertEqual(refs - {c.name for c in cases}, set(), "orphan reference images")
        self.assertTrue(any(c.size == (1280, 720) for c in cases))
        self.assertTrue(checks)


@unittest.skipIf(os.name == "nt", "fake executables are POSIX scripts")
class FakeRunTest(unittest.TestCase):
    def setUp(self) -> None:
        self.td = tempfile.TemporaryDirectory()
        self.root = Path(self.td.name)
        self.build = make_build(self.root)
        self.golden = self.root / "golden"
        self.cases = self.root / "cases.json"
        self.cases.write_text(json.dumps(cases_doc(
            [{"name": "one", "map": "fake_map", "purpose": "p",
              "regions": [{"type": "not_uniform", "rect": [0, 0, 64, 36], "min_std": 5}]},
             {"name": "one_novis", "map": "fake_map", "stats": True, "cvars": {"r_novis": "1"}, "reference": False,
              "same_as": "one", "purpose": "p"},
             {"name": "one_pvs", "map": "fake_map", "stats": True, "purpose": "p"}],
            [{"type": "culling", "pvs": "one_pvs", "novis": "one_novis", "max_ratio": 0.5}]), indent=1))
        patches = [mock.patch.object(render_check, "GOLDEN", self.golden),
                   mock.patch.dict(os.environ, {"DISPLAY": ":fake"}, clear=False)]
        for p in patches:
            p.start()
            self.addCleanup(p.stop)
        for k in ("FAKE_VALUE", "FAKE_NOISE", "FAKE_EXIT", "FAKE_ERROR", "FAKE_GFX_ERRORS", "FAKE_FRAMES", "FAKE_NOVIS_DIFF"):
            os.environ.pop(k, None)

    def tearDown(self) -> None:
        self.td.cleanup()

    def rc(self, *extra: str) -> tuple[int, str, dict]:
        js = self.root / "report.json"
        code, out = run_main(render_check, ["--build", str(self.build), "--case-file", str(self.cases),
                                            "--out", str(self.root / "out"), "-q", "--json", str(js), *extra])
        return code, out, json.loads(js.read_text())

    def test_update_then_compare(self) -> None:
        code, out, _ = self.rc()
        self.assertEqual(code, 2, out)                      # no references: compare-only
        self.assertIn("compare-only", out)
        code, out, _ = self.rc("--update")
        self.assertEqual(code, 2, out)                      # --reason required
        code, out, _ = self.rc("--update", "--reason", "initial fake references")
        self.assertEqual(code, 0, out)
        self.assertTrue((self.golden / "llvmpipe" / "one.png").exists())
        self.assertTrue((self.golden / "llvmpipe" / "one_pvs.png").exists())
        self.assertFalse((self.golden / "llvmpipe" / "one_novis.png").exists())
        log = (self.golden / "CHANGELOG.md").read_text()
        self.assertIn("initial fake references", log)
        self.assertIn("one, one_pvs", log)
        meta = json.loads((self.golden / "llvmpipe" / "profile.json").read_text())
        self.assertEqual(meta["mesa"], "25.2.8")
        code, out, rep = self.rc()
        self.assertEqual(code, 0, out)
        self.assertTrue(rep["ok"])
        self.assertEqual(rep["counts"]["passed"], 3)
        # A changed image fails with a diff and a repro command; the reference is untouched.
        os.environ["FAKE_VALUE"] = "130"
        code, out, rep = self.rc()
        self.assertEqual(code, 1, out)
        f = [x for x in rep["findings"] if x["check"] == "reference"]
        self.assertTrue(f and f[0]["severity"] == "error" and "--cases one" in f[0]["repro"])
        self.assertEqual(f[0]["file"], self.cases.as_posix())
        self.assertTrue((self.root / "out" / "cases" / "one" / "diff.png").exists())
        # A perturbation through --perturb also fails, and --update refuses it.
        os.environ.pop("FAKE_VALUE")
        code, out, _ = self.rc("--perturb", "r_fullbright 1")
        self.assertEqual(code, 1, out)
        code, out, _ = self.rc("--perturb", "r_fullbright 1", "--update", "--reason", "should be refused")
        self.assertEqual(code, 2, out)

    def test_failures_are_reported(self) -> None:
        self.rc("--update", "--reason", "initial fake references")
        os.environ["FAKE_NOISE"] = "1"
        code, out, rep = self.rc("--repeat", "2", "--cases", "one")
        self.assertEqual(code, 1, out)
        self.assertIn("nondeterministic", {x["check"] for x in rep["findings"]})
        os.environ.pop("FAKE_NOISE")
        os.environ["FAKE_ERROR"] = "1"
        code, out, rep = self.rc("--cases", "one")
        self.assertEqual(code, 1)
        self.assertIn("error-log", {x["check"] for x in rep["findings"]})
        os.environ.pop("FAKE_ERROR")
        os.environ["FAKE_EXIT"] = "3"
        code, out, rep = self.rc("--cases", "one")
        self.assertEqual(code, 1)
        self.assertIn("gfx-validation", {x["check"] for x in rep["findings"]})
        os.environ.pop("FAKE_EXIT")
        # Region assertion: a uniform image is not "not_uniform"; --update refuses to store it.
        self.cases.write_text(self.cases.read_text().replace('"min_std": 5', '"min_std": 200'))
        code, out, rep = self.rc("--cases", "one", "--update", "--reason", "region must block this")
        self.assertEqual(code, 1, out)
        self.assertIn("update-refused", {x["check"] for x in rep["findings"]})

    def test_culling_and_same_as(self) -> None:
        self.rc("--update", "--reason", "initial fake references")
        code, out, rep = self.rc()
        self.assertEqual(code, 0, out)
        res = json.loads((self.root / "out" / "results.json").read_text())
        cull = [c for c in res["cases"] if c.get("type") == "culling"][0]
        self.assertEqual((cull["pvs"], cull["novis"], cull["ok"]), (100, 300, True))
        self.cases.write_text(self.cases.read_text().replace('"max_ratio": 0.5', '"max_ratio": 0.2'))
        code, out, rep = self.rc()
        self.assertEqual(code, 1, out)
        self.assertIn("culling", {x["check"] for x in rep["findings"]})
        os.environ["FAKE_NOVIS_DIFF"] = "1"
        code, out, rep = self.rc("--cases", "one_novis")
        self.assertEqual(code, 1, out)
        self.assertIn("same-as", {x["check"] for x in rep["findings"]})
        self.assertTrue((self.root / "out" / "cases" / "one_novis" / "same_as_diff.png").exists())
        os.environ.pop("FAKE_NOVIS_DIFF")

    def test_infrastructure_errors(self) -> None:
        code, out = run_main(render_check, ["--build", str(self.root / "nope"), "--case-file", str(self.cases)])
        self.assertEqual(code, 2)
        with mock.patch.dict(os.environ, {"DISPLAY": "", "WAYLAND_DISPLAY": ""}):
            if sys.platform.startswith("linux"):
                code, out = run_main(render_check, ["--build", str(self.build), "--case-file", str(self.cases)])
                self.assertEqual(code, 2)
                self.assertIn("no display", out)
        (self.build / "base" / "default.cfg").unlink()
        code, out = run_main(render_check, ["--build", str(self.build), "--case-file", str(self.cases)])
        self.assertEqual(code, 2)
        self.assertIn("content", out)
        code, out = run_main(render_check, ["--case-file", str(self.cases), "--list"])
        self.assertEqual(code, 0)
        self.assertIn("one_novis", out)


@unittest.skipIf(os.name == "nt", "fake executables are POSIX scripts")
class SmokeTest(unittest.TestCase):
    def setUp(self) -> None:
        self.td = tempfile.TemporaryDirectory()
        self.root = Path(self.td.name)
        self.build = make_build(self.root, maps=("gb_box", "lab_movement"))
        p = mock.patch.dict(os.environ, {"DISPLAY": ":fake"}, clear=False)
        p.start()
        self.addCleanup(p.stop)
        for k in ("FAKE_VALUE", "FAKE_NOISE", "FAKE_EXIT", "FAKE_ERROR", "FAKE_GFX_ERRORS", "FAKE_FRAMES", "FAKE_NOVIS_DIFF",
                  "FAKE_MISSING"):
            os.environ.pop(k, None)

    def tearDown(self) -> None:
        self.td.cleanup()

    def smoke(self, *extra: str) -> tuple[int, str, dict]:
        js = self.root / "smoke.json"
        code, out = run_main(smoke, ["--build", str(self.build), "--maps", "gb_box,lab_movement", "--seconds", "1",
                                     "-q", "--json", str(js), *extra])
        return code, out, json.loads(js.read_text())

    def test_pass_and_skips(self) -> None:
        (self.build / "bin" / "modelview").unlink()
        code, out, rep = self.smoke()
        self.assertEqual(code, 0, out)
        self.assertTrue(rep["ok"])
        skipped = {s["what"]: s["reason"] for s in rep["skipped"]}
        self.assertIn("not built", skipped["server"])
        self.assertIn("timedemo not implemented yet", skipped["timedemo"])
        self.assertIn("modelview", skipped)
        res = json.loads((self.build / "smoke" / "results.json").read_text())
        steps = {s["step"]: s for s in res["steps"]}
        self.assertEqual(steps["client_gb_box"]["frames"], 200)
        self.assertEqual(steps["selftest"]["exit_code"], 3)
        self.assertEqual(steps["selftest"]["gfx_validation_errors"], 1)

    def test_failures(self) -> None:
        os.environ["FAKE_ERROR"] = "1"
        code, out, rep = self.smoke("--skip", "modelview,modelview_bench")
        self.assertEqual(code, 1, out)
        self.assertIn("error-log", {f["check"] for f in rep["findings"]})
        os.environ.pop("FAKE_ERROR")
        os.environ["FAKE_FRAMES"] = "0"
        code, out, rep = self.smoke("--skip", "modelview,modelview_bench")
        self.assertEqual(code, 1, out)
        self.assertIn("benchmark", {f["check"] for f in rep["findings"]})
        os.environ.pop("FAKE_FRAMES")
        os.environ["FAKE_MISSING"] = "textures/models/v_staff_mp"
        code, out, rep = self.smoke("--skip", "modelview,modelview_bench")
        self.assertEqual(code, 1, out)
        self.assertIn("missing-asset", {f["check"] for f in rep["findings"]})
        self.assertIn("v_staff_mp", out)
        os.environ.pop("FAKE_MISSING")
        code, out, rep = self.smoke("--skip", "modelview,modelview_bench", "--max-rss-mb", "0.001")
        self.assertEqual(code, 1, out)
        self.assertIn("memory", {f["check"] for f in rep["findings"]})
        os.environ["FAKE_EXIT"] = "0"      # the selftest no longer exits 3: the negative control must fail
        code, out, rep = self.smoke("--skip", "client,modelview,modelview_bench")
        self.assertEqual(code, 1, out)
        self.assertIn("exit-code", {f["check"] for f in rep["findings"]})
        os.environ.pop("FAKE_EXIT")
        os.environ["FAKE_GFX_ERRORS"] = "2"  # exit 3, but not exactly the one deliberate error
        code, out, rep = self.smoke("--skip", "client,modelview,modelview_bench")
        self.assertEqual(code, 1, out)
        self.assertEqual({f["check"] for f in rep["findings"]}, {"gfx-selftest"})
        os.environ.pop("FAKE_GFX_ERRORS")

    def test_infrastructure(self) -> None:
        code, out = run_main(smoke, ["--build", str(self.root / "nope")])
        self.assertEqual(code, 2)
        code, out = run_main(smoke, ["--build", str(self.build), "--maps", "ashford_gb"])
        self.assertEqual(code, 2)
        self.assertIn("maps not compiled", out)
        code, out = run_main(smoke, ["--build", str(self.build), "--skip", "bogus"])
        self.assertEqual(code, 2)
        if sys.platform.startswith("linux"):
            with mock.patch.dict(os.environ, {"DISPLAY": "", "WAYLAND_DISPLAY": ""}):
                code, out = run_main(smoke, ["--build", str(self.build), "--maps", "gb_box"])
                self.assertEqual(code, 2)


if __name__ == "__main__":
    unittest.main()
