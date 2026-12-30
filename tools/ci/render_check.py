#!/usr/bin/env python3
"""Render regression tests: a screenshot per case of tests/render/cases.json, from a fixed camera at a frozen clock.

Each case starts the client (or modelview) with graphics validation on and a fresh user directory. The run must exit 0
without an error line, and its screenshot must match tests/golden/render/<profile>/<case>.png within the tolerance, or
the image of another case (same_as), and satisfy the case's region assertions. The profile comes from the renderer the
client logs. The rt_* maps are generated (tests/render/make_maps.py) and compiled into the output directory; the other
maps come from <build>/base. A failing case leaves actual.png and diff.png in <out>/cases/<case>.

  xvfb-run -a -s "-screen 0 1280x720x24" python3 tools/ci/render_check.py --cases 'light_*,vis_*'

--update writes the references of the selected cases instead of comparing; review the images before committing them.
"""
from __future__ import annotations

import fnmatch
import json
import re
import shlex
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Any

import imgcmp
from common import (CONTENT, ERICW, ROOT, InfraError, Proc, Report, arguments, binary, main_status, need_display, parse,
                    run)

CASES = ROOT / "tests" / "render" / "cases.json"
TEST_TEXTURES = ROOT / "tests" / "render" / "textures"
GOLDEN = ROOT / "tests" / "golden" / "render"


def load_cases(selection: str) -> tuple[list[dict[str, Any]], dict[str, float]]:
    """The cases matching a comma-separated list of patterns, each after the case it is compared with."""
    doc = json.loads(CASES.read_text(encoding="utf-8"))
    by_name = {c["name"]: c for c in doc["cases"]}
    names = [n for n in by_name if any(fnmatch.fnmatchcase(n, p.strip()) for p in selection.split(","))]
    if not names:
        raise InfraError(f"--cases {selection} matches no case")
    needed = {by_name[n]["same_as"] for n in names if "same_as" in by_name[n]}
    return [c for n, c in by_name.items() if n in names or n in needed], doc["tolerance"]


def tool(cmd: list[Any]) -> None:
    p = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
    if p.returncode != 0:
        raise InfraError(f"{shlex.join(map(str, cmd))}\n{p.stdout}{p.stderr}")


def build_test_content(build: Path, out: Path, maps: set[str]) -> Path:
    """The test maps and their texture as a game directory on top of base/ (grimc --reuse skips what is up to date)."""
    game, sources, textures = out / "game", out / "maps", out / "textures"
    textures.mkdir(parents=True, exist_ok=True)
    for png in [*(CONTENT / "textures").glob("*.png"), *TEST_TEXTURES.glob("*.png")]:
        shutil.copy2(png, textures)  # grimc reads the texture sizes from one directory
    (game / "textures").mkdir(parents=True, exist_ok=True)
    for png in TEST_TEXTURES.glob("*.png"):  # exact colours: the filtering cases test the sampler, not texc's palette
        tool([binary(build, "texc"), png, "-o", game / "textures" / f"{png.stem}.gtex", "--palette", "0", "-q"])
    tool([sys.executable, ROOT / "tests" / "render" / "make_maps.py", sources])
    (game / "maps").mkdir(exist_ok=True)
    for name in sorted(m for m in maps if (sources / f"{m}.map").is_file()):
        tool([binary(build, "grimc"), "bridge", sources / f"{name}.map", "-o", game / "maps" / f"{name}.gbsp",
              "--textures", textures, "--materials", CONTENT / "defs" / "materials.gdf", "--ericw", ERICW,
              "--work", out / "work", "--threads", "2", "--reuse"])
    return game


def case_argv(case: dict[str, Any], build: Path, game: Path, user: Path, perturb: str) -> list[Any]:
    app = case.get("app", "spellstrike")
    width, height = case.get("size", (640, 360))
    argv = [binary(build, app), "-basedir", build / "base", "-game", game, "-userdir", user, "-width", width,
            "-height", height, "-gfxdebug", "-gfxstrict"]
    commands = [f"r_fixed_time {case.get('time', 0.05)}"]
    camera = case.get("camera")
    if app == "spellstrike":
        argv += ["-windowed", "-nomessagebox"]
        commands = ["sv_cheats 1", *commands, "cl_drawhud 0", "r_vsync 0"]  # cheats: the clock and the camera
    else:
        argv += ["-map", case["map"]] if "map" in case else []
        commands += ["mv_fixed_dt 0.016", "mv_hud 0"]
    commands += [f"{k} {v}" for k, v in case.get("cvars", {}).items()]
    if app == "spellstrike":
        commands.append(f"map {case['map']}")
        commands += ["setviewpos " + " ".join(f"{v:g}" for v in camera)] if camera else []
    elif camera:
        commands += ["setpos {:g} {:g} {:g}".format(*camera[:3]), "setang {:g} {:g} 0".format(*camera[3:])]
    commands += [*case.get("commands", []), *filter(None, perturb.split(";"))]
    commands += [f"wait {case.get('wait', 10)}", f"screenshot {case['name']}"]
    commands += (["world_stats"] if app == "spellstrike" else []) + ["wait 2", "quit"]
    for command in commands:
        words = shlex.split(command)
        argv += ["+" + words[0], *words[1:]]
    return argv


def triangles(p: Proc) -> int:
    m = re.search(r"^world_stats: .*\btriangles (\d+)", p.log, re.M)
    return int(m.group(1)) if m else 0


def renderer(p: Proc) -> tuple[str, dict[str, str]]:
    """The profile name and what the client says about its renderer."""
    m = re.search(r"^render: (?P<backend>GL|D3D11) \| (?P<renderer>.+?) \| (?P<version>.+)$", p.log, re.M)
    if not m:
        raise InfraError(f"the client named no renderer (no window?):\n{p.log[-2000:]}")
    slug = re.sub(r"[^a-z0-9]+", "-", f"{m['backend']} {m['renderer']}".lower()).strip("-")[:64]
    return ("llvmpipe" if "llvmpipe" in slug else slug), m.groupdict()


class Checker:
    def __init__(self, a: Any, rep: Report, tolerance: dict[str, float], game: Path) -> None:
        self.a, self.rep, self.tolerance, self.game = a, rep, tolerance, game
        self.runs: dict[str, tuple[Proc, Any]] = {}
        self.golden: Path | None = None

    def set_profile(self, p: Proc) -> None:
        profile, driver = renderer(p)
        self.golden, made_with = GOLDEN / profile, GOLDEN / profile / "profile.json"
        if self.a.update:
            made_with.parent.mkdir(parents=True, exist_ok=True)
            made_with.write_text(json.dumps(driver, indent=2) + "\n", encoding="utf-8")
        elif not made_with.is_file():
            raise InfraError(f"no references for the renderer {driver} (--update makes {self.golden})")
        elif not driver.items() <= (old := json.loads(made_with.read_text(encoding="utf-8"))).items():
            self.rep.say(f"note: rendered with {driver}, the references with {old}")

    def compare(self, case: dict[str, Any], image: Any, other: Any, tolerance: dict[str, float],
                diff: Path) -> list[str]:
        if other.shape != image.shape:
            return [f"size {image.shape[1]}x{image.shape[0]}, expected {other.shape[1]}x{other.shape[0]}"]
        image = imgcmp.mask(image, other, case.get("masks", []))
        metrics = imgcmp.compare(image, other)
        problems = imgcmp.violations(metrics, tolerance)
        if problems:
            imgcmp.save_rgb(imgcmp.diff_image(image, other), diff)
        self.rep.say(f"{case['name']}: " + ", ".join(f"{k} {v:.5g}" for k, v in metrics.items()))
        return problems

    def render(self, case: dict[str, Any], out: Path) -> tuple[Proc, Any, list[str]]:
        p = run(case_argv(case, self.a.build, self.game, out / "user", self.a.perturb), out, 90)
        if self.golden is None:
            self.set_profile(p)
        problems = p.problems() + ([] if p.gfx_errors == 0 else [f"graphics validation errors: {p.gfx_errors}"])
        shot = out / "user" / "screenshots" / f"{case['name']}.png"
        if not shot.is_file():
            return p, None, [*problems, "no screenshot"]
        return p, imgcmp.load_rgb(shot), problems

    def check(self, case: dict[str, Any]) -> None:
        name, out = case["name"], self.a.out / "cases" / case["name"]
        shutil.rmtree(out, ignore_errors=True)
        p, image, problems = self.render(case, out)
        if image is not None:
            self.runs[name] = (p, image)
            imgcmp.save_rgb(image, out / "actual.png")
            for i in range(1, self.a.repeat):
                _, again, more = self.render(case, out / f"run{i + 1}")
                problems += more or self.compare(case, again, image, {"max_abs": 0}, out / f"run{i + 1}.png")
            if not re.search(case.get("log", ""), p.log):
                problems.append(f"the log has no '{case['log']}'")
            problems += filter(None, (imgcmp.check_region(image, spec) for spec in case.get("regions", [])))
            if "same_as" in case:
                problems += self.check_same(case, p, image, out)
            elif case.get("reference", True):
                problems += self.check_reference(case, image, out, bool(problems))
        for problem in problems:
            self.rep.fail(f"{name}: {problem} ({case['about']}; {out})")

    def check_reference(self, case: dict[str, Any], image: Any, out: Path, failed: bool) -> list[str]:
        reference = self.golden / f"{case['name']}.png"
        if self.a.update:
            if not failed:
                imgcmp.save_rgb(image, reference)
            return []
        if not reference.is_file():
            return [f"no reference {reference}"]
        tolerance = {**self.tolerance, "frac_above": case.get("frac_above", self.tolerance["frac_above"])}
        return self.compare(case, image, imgcmp.load_rgb(reference), tolerance, out / "diff.png")

    def check_same(self, case: dict[str, Any], p: Proc, image: Any, out: Path) -> list[str]:
        """The same image as another case has. With max_triangles this one draws without the PVS, and the other one must have
        drawn fewer triangles."""
        if case["same_as"] not in self.runs:
            return [f"{case['same_as']} has no image to compare with"]
        with_pvs, other = self.runs[case["same_as"]]
        problems = self.compare(case, image, other, {"max_abs": 0}, out / "diff.png")
        if "max_triangles" not in case:
            return problems
        ratio = triangles(with_pvs) / max(triangles(p), 1)
        if not 0 < ratio <= case["max_triangles"]:
            problems.append(f"the PVS draws {ratio:.3f} of the triangles, expected at most {case['max_triangles']}")
        return problems


def main() -> int:
    ap = arguments(__doc__)
    ap.add_argument("--cases", default="*", help="comma-separated name patterns (default: all)")
    ap.add_argument("--update", action="store_true", help="write the references instead of comparing with them")
    ap.add_argument("--repeat", type=int, default=1, help="render each case N times: every image must be identical")
    ap.add_argument("--perturb", default="", help="extra console commands ('a; b'): which cases notice?")
    a, rep = parse(ap)
    need_display()
    if a.update and a.perturb:
        raise InfraError("--update cannot be combined with --perturb")
    cases, tolerance = load_cases(a.cases)
    checker = Checker(a, rep, tolerance, build_test_content(a.build, a.out, {c.get("map", "") for c in cases}))
    for case in cases:
        checker.check(case)
    done = "references written to" if a.update else "compared with"
    return rep.finish(f"{len(cases)} cases, {done} {checker.golden}")


if __name__ == "__main__":
    main_status(main)
