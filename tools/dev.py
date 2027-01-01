#!/usr/bin/env python3
"""The developer and CI tasks of the repository. A task stops at its first failing step.

  build          configure and build a preset (--preset, --target)
  lint           clang-format, architecture rules, tool tests, clang-tidy on the changed files (--full: on all), and the
                 Windows syntax check when MinGW is installed
  test           build and ctest
  test-sanitize  the same with ASan and UBSan (linux-asan)
  test-tsan      the same with ThreadSanitizer (linux-tsan), then network clients and a server with live bots
  test-render    render references, the smoke test and the memory check (needs a display; uses xvfb-run without one)
  test-replay    replay goldens of the scenarios and of the compiled maps
  test-net       network clients and bots with lag and loss on two shipped maps
  test-fuzz      every fuzz target for --seconds (linux-fuzz)
  test-bots      headless bot matches on the shipped maps, and Hard against Easy bots
  coverage       coverage report (linux-coverage)
  validate       manifests, entity schemas, definitions, the generated FGD (--fix writes it), map entities and map rules
  verify         lint, test, validate, test with Clang, test-sanitize, test-replay, test-render
"""
from __future__ import annotations

import argparse
import os
import re
import shlex
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[1]
CI = ROOT / "tools" / "ci"
PY = sys.executable
TASKS = ("build", "lint", "test", "test-sanitize", "test-tsan", "test-render", "test-replay", "test-net", "test-fuzz",
         "test-bots", "coverage", "validate", "verify")
SOURCE_DIRS = ("engine", "game", "apps", "tools", "tests", "examples")
TSAN_ENV = {"TSAN_OPTIONS": f"halt_on_error=1:second_deadlock_stack=1:suppressions={CI / 'tsan.supp'}"}
# A project's manifest, entity schema, generated FGD and map sources; the game also has typed definition files.
PROJECTS = (
    ("spellstrike", "content", "editor/trenchbroom/spellstrike.fgd", ("content/maps/*.map", "tests/data/maps/*.map")),
    ("sandbox", "examples/sandbox/content", "examples/sandbox/editor/sandbox.fgd",
     ("examples/sandbox/content/maps/*.map",)),
)
DEFSCHEMA = "content/defs/defschema.gdf"  # types every other definition file, except the entity schema


def definitions() -> list[str]:
    files = sorted(f.relative_to(ROOT).as_posix() for f in (ROOT / "content" / "defs").glob("*.gdf"))
    return [f for f in files if f not in (DEFSCHEMA, "content/defs/entities.gdf")]


def step(*command: Any, env: dict[str, str] | None = None, ok: tuple[int, ...] = (0,)) -> None:
    argv = [str(c) for c in command]
    print(f"dev: {shlex.join(argv)}", flush=True)
    code = subprocess.run(argv, cwd=ROOT, env={**os.environ, **(env or {})}).returncode
    if code not in ok:
        sys.exit(f"dev: FAILED (exit {code}): {shlex.join(argv)}")


def git(*args: str) -> list[str]:
    return subprocess.run(["git", *args], cwd=ROOT, check=True, capture_output=True, text=True).stdout.splitlines()


class Tasks:
    def __init__(self, a: argparse.Namespace) -> None:
        self.a = a
        self.built: set[str] = set()

    def dir(self, preset: str) -> Path:
        return ROOT / "build" / preset

    def tool(self, script: str, *args: Any, preset: str = "", display: bool = False) -> None:
        xvfb = display and sys.platform == "linux" and not os.environ.get("DISPLAY")
        prefix = ["xvfb-run", "-a", "-s", "-screen 0 1280x720x24"] if xvfb else []
        step(*prefix, PY, CI / script, "--build", self.dir(preset or self.a.preset), *args)

    # --- building ---

    def build(self, preset: str = "", targets: tuple[str, ...] = ()) -> None:
        preset, targets = preset or self.a.preset, targets or tuple(self.a.target)
        if preset in self.built:
            return
        ccache = [f"-DCMAKE_{lang}_COMPILER_LAUNCHER=ccache" for lang in ("C", "CXX")] if shutil.which("ccache") else []
        step("cmake", "--preset", preset, "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON", *ccache)
        step("cmake", "--build", self.dir(preset), "-j", self.a.jobs, *(["--target", *targets] if targets else []))
        if not targets:
            self.built.add(preset)

    def content(self) -> None:
        step(PY, "tools/build_content.py", "--bin", self.dir(self.a.preset) / "bin", "-j", self.a.jobs)

    def test(self, preset: str = "") -> None:
        preset = preset or self.a.preset
        self.build(preset)
        step("ctest", "--preset", preset, "-j", self.a.jobs)  # the preset has the sanitizers' options

    # --- checks ---

    def lint(self) -> None:
        tracked = [f for f in git("ls-files", *SOURCE_DIRS) if f.endswith((".cpp", ".h")) and (ROOT / f).exists()]
        step("clang-format-18", "--dry-run", "--Werror", *tracked)
        step(PY, CI / "check_arch.py")
        print("dev: tool tests", flush=True)
        if subprocess.run([PY, "-m", "unittest", "discover", "-s", "tests"], cwd=CI).returncode != 0:
            sys.exit("dev: FAILED: tool tests")
        self.tidy(tracked)
        step(PY, CI / "mingw_check.py")

    def tidy(self, tracked: list[str]) -> None:
        """clang-tidy on the changed sources, and for each changed header on one source that includes it."""
        build = self.dir("linux-clang")
        if not (build / "compile_commands.json").is_file():
            step("cmake", "--preset", "linux-clang", "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON")
        shaders = [f"gen/shaders/{f.name}.h" for f in (ROOT / "shaders").glob("[a-z]*.glsl")]
        step("cmake", "--build", build, "--target", *shaders)
        changed = set(tracked if self.a.full else git("diff", "--name-only", "--merge-base", self.a.base))
        text = {f: (ROOT / f).read_text(encoding="utf-8") for f in tracked}
        files = {f for f in changed if f in text and f.endswith(".cpp")}
        headers = [f for f in changed if f in text and f.endswith(".h")]
        for header in headers:
            users = [f for f in tracked if f'#include "{header}"' in text[f]]
            sources = [f for f in users if f.endswith(".cpp")]
            if not files & set(sources):
                files |= set(sources[:1])
            if not sources:  # only other headers include it: check one source of theirs
                headers += [f for f in users if f not in headers]
        known = (build / "compile_commands.json").read_text(encoding="utf-8")
        files = sorted(f for f in files if f'{ROOT / f}"' in known)  # not the sources of other platforms
        if files:
            step("run-clang-tidy-18", "-clang-tidy-binary", shutil.which("clang-tidy-18"), "-p", build, "-quiet", "-j",
                 self.a.jobs, *(f"^{re.escape(str(ROOT / f))}$" for f in files))

    def validate(self) -> None:
        self.build(targets=("defc", "grimc", "texc", "modelc", "grim_tests_bots"))
        self.content()
        bins = self.dir(self.a.preset) / "bin"
        for name, content, fgd, maps in PROJECTS:
            schema = f"{content}/defs/entities.gdf"
            step(bins / "defc", "manifest", f"{content}/game.gdf", "--id", name)
            step(bins / "defc", "check", schema)
            step(bins / "defc", "fgd", schema, "-o", fgd, *([] if self.a.fix else ["--check"]))
            files = sorted(m.relative_to(ROOT) for pattern in maps for m in ROOT.glob(pattern))
            step(bins / "grimc", "entities", "--schema", schema, *files, "--werror")
        step(bins / "defc", "defs", DEFSCHEMA, *definitions(), "--werror", "--content", "content")
        base = self.dir(self.a.preset) / "base"
        step(bins / "grim_tests_bots", "-tc=map rules*", "--no-intro",
             env={"GRIM_MAP_RULES_BASE": str(base), "GRIM_MAP_RULES_REQUIRED": "1"})

    # --- tests with content ---

    def test_sanitize(self) -> None:
        self.test("linux-asan")

    def test_tsan(self) -> None:
        self.build(targets=("texc", "modelc", "grimc"))
        self.content()
        self.test("linux-tsan")
        base, bins = self.dir(self.a.preset) / "base", self.dir("linux-tsan") / "bin"
        # Exit 1 is spike_netsim's timing gate, which means nothing at this speed; a data race exits 66.
        step(bins / "spike_netsim", "--clients", 10, "--seconds", 20, "--lag", 50, "--loss", 2, "--behavior", "mix",
             "--bots", 2, "--basedir", base, "--map", "ashford_gb", env=TSAN_ENV, ok=(0, 1))
        bots = ["+bot_add", "a", "", "covenant", "+bot_add", "b", "", "wardens", "+bot_add", "c", "wander"]
        step(bins / "spellstrike_ds", "-basedir", base, "-ip", "127.0.0.1", "-port", 0, "-ticks", 1280,
             "+map", "ashford_gb", *bots, env=TSAN_ENV)

    def test_render(self) -> None:
        self.build()
        self.content()
        for script in ("render_check.py", "smoke.py", "mem_check.py"):
            self.tool(script, display=True)

    def test_replay(self) -> None:
        self.build()
        self.content()
        self.tool("replay.py")

    def test_net(self) -> None:
        """Real server, real items, two shipped maps: the gate of spike_netsim on connections, prediction and tick time,
        and the traffic of a bot match against its usual value."""
        self.build()
        self.content()
        tree = self.dir(self.a.preset)
        # kB/s per player. The bytes do not depend on the machine: lower the value when a change saves traffic.
        for name, traffic in (("ashford_keep", 9.8), ("frostmere_harbor", 10.0)):
            step(tree / "bin" / "spike_netsim", "--match", "--seconds", 240, "--lag", 30, "--loss", 1, "--expect",
                 traffic, "--basedir", tree / "base", "--content", "content", "--map", name)
            step(tree / "bin" / "spike_netsim", "--clients", 10, "--seconds", 20, "--lag", 50, "--loss", 2, "--behavior",
                 "mix", "--bots", 4, "--basedir", tree / "base", "--content", "content", "--map", name)

    def test_fuzz(self) -> None:
        self.build("linux-fuzz", tuple(f"grim_fuzz_{f.name[:-9]}" for f in (ROOT / "tests/fuzz").glob("*_fuzz.cpp")))
        self.tool("fuzz.py", "--seconds", self.a.seconds, "-j", max(1, self.a.jobs // 2), preset="linux-fuzz")

    def test_bots(self) -> None:
        self.build()
        self.content()
        self.tool("bot_matches.py", "--matches", self.a.matches, "--demos", 2, "--check-balance", "-j", self.a.jobs)
        # On the gray box: the skill gap on the shipped maps is not tuned to the 80% bar.
        self.tool("bot_matches.py", "--map", "ashford_gb", "--matches", 0, "--skill-matches", 10, "--check-balance",
                  "-j", self.a.jobs)

    def coverage(self) -> None:
        self.build("linux-coverage")
        self.tool("coverage.py", "-j", self.a.jobs, preset="linux-coverage")

    def verify(self) -> None:
        for task in (self.lint, self.test, self.validate, lambda: self.test("linux-clang"), self.test_sanitize,
                     self.test_replay, self.test_render):
            task()


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("task", choices=TASKS)
    ap.add_argument("--preset", default="dev" if shutil.which("ccache") else "linux-gcc", help="(default %(default)s)")
    ap.add_argument("--target", action="append", default=[], help="build: only this target (repeatable)")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--base", default="origin/main", help="lint: files changed since this commit")
    ap.add_argument("--full", action="store_true", help="lint: clang-tidy on every file")
    ap.add_argument("--fix", action="store_true", help="validate: write the FGD instead of checking it")
    ap.add_argument("--seconds", type=int, default=60, help="test-fuzz: seconds per target")
    ap.add_argument("--matches", type=int, default=8, help="test-bots: matches per shipped map")
    a = ap.parse_args()
    getattr(Tasks(a), a.task.replace("-", "_"))()
    print(f"dev: {a.task} OK")


if __name__ == "__main__":
    main()
