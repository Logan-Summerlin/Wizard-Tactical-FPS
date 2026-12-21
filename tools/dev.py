#!/usr/bin/env python3
"""One entry point for the developer and CI tasks of the repository (QA-2;
docs/design/quality.md has the Definition of Done these tasks implement).

Every task runs existing tools (CMake presets, ctest, tools/ci/*.py) in a
fixed order, stops at the first failing step unless --keep-going, and ends
with one summary line. --json writes a machine-readable report:

  {"tool": "dev", "task": "...", "ok": bool, "summary": "...", "duration_s": s,
   "steps": [{"name", "command", "cwd", "exit_code", "ok", "duration_s",
              "skipped", "reason", "report"}]}

where "report" embeds the step tool's own --json output (tools/ci output
contract) when it has one.

Tasks:
  build          configure (if needed) and build a preset            [--preset, --target]
  lint           clang-format, clang-tidy (--changed unless --full; --touched: only files
                 changed since the last commit), architecture,
                 suppressions, documentation references in comments, golden trailers, Python tool tests, design-doc checks,
                 shader freshness (when sokol-shdc is fetched), MinGW syntax check
                 (when the cross compiler is installed)
  test           build + ctest of a preset (default: dev if ccache is installed, else linux-gcc)
  test-sanitize  linux-asan build + ctest (ASan + UBSan)
  test-tsan      linux-tsan build + ctest, then spike_netsim (10 clients) and the
                 dedicated server with live bots under ThreadSanitizer
  test-render    client build + content + render_check.py + smoke.py (needs a
                 display: run under xvfb-run, or --xvfb)
  test-replay    replay goldens (ctest unit_replay + the content demos, replay.py)
  test-fuzz      linux-fuzz build + fuzz.py for --seconds per target (+ replay)
  test-bots      build + content + bot_matches.py: 8 headless MR12 matches of ten Sunder
                 bots on each shipped map (content/defs/maps.gdf; archetypes on) with the
                 failure, side balance (per map),
                 utility (M6) and signature (M8) checks and two demos re-simulated, and
                 10 Hard-vs-Easy matches on the gray box ashford_gb for the skill check
                 (MVP_PLAN 5.5; docs/design/bots.md 8: ashford_keep's skill gap is open)
  validate       project definitions of every project in PROJECTS (ADR-0016): the
                 manifest (game.gdf), the entity schema, the generated FGD and entity
                 catalogue (--fix regenerates them), the definition files (typed, and every
                 sound, effect, model and texture they name exists) and every map's entities;
                 with the shipped map compiled in <build>/base, the game's map rules on it
                 (docs/design/map-rules.md)
  benchmark      grim_bench against the committed baseline (bench.py, informational), then
                 the memory check of the 2 GB principle (mem_check.py, a gate: the client's
                 benchmark with ten players on every shipped map; needs a display)
  profile        linux-profile build (Tracy, frame pointers) + timedemo of the
                 bunny-hop demo and a world benchmark; JSON results in --out
  coverage       linux-coverage build + coverage.py
  verify         the Definition of Done: lint, test (GCC), validate, test (Clang),
                 test-sanitize, test-replay, test-render (if a display or --xvfb)

Usage:
  python3 tools/dev.py test
  python3 tools/dev.py verify --json out/verify.json --xvfb
  python3 tools/dev.py build --preset linux-clang --target spellstrike
  python3 tools/dev.py lint --full
  python3 tools/dev.py lint --touched                # format + tidy on uncommitted changes only (seconds)
  python3 tools/dev.py validate --fix                # regenerate the FGD and the entity catalogue
  python3 tools/dev.py test-fuzz --seconds 30 --targets netproto,snapshot
  python3 tools/dev.py <task> --dry-run          # print the steps only

Options:
  --preset P      CMake preset for build/test (default: dev or linux-gcc, see above)
  --target T      build target (repeatable; default: all)
  -j N            parallel jobs (default: CPU count)
  --json PATH     report (see above)
  --dry-run       print the commands, run nothing
  --keep-going    run every step even after a failure
  --xvfb          wrap display steps in `xvfb-run -a -s "-screen 0 1280x720x24"`
  --full          lint: whole-tree clang-format and clang-tidy instead of --changed
  --touched       lint: clang-format and clang-tidy only on files changed since the last
                  commit (working tree and untracked files: --changed --base HEAD)
  --fix           validate: rewrite generated files instead of checking them
  --seconds N     test-fuzz: seconds per target (default 60); profile: benchmark seconds
  --targets LIST  test-fuzz: comma-separated targets
  --out DIR       profile output (default build/linux-profile/profile)
  -q              summary line only

Exit status: 0 every step passed (or was skipped), 1 a step failed, 2 usage
error. Python >= 3.10, stdlib only.
"""
from __future__ import annotations

import argparse
import json
import os
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Callable

ROOT = Path(__file__).resolve().parents[1]
CI = ROOT / "tools" / "ci"
PY = sys.executable or "python3"
XVFB = ["xvfb-run", "-a", "-s", "-screen 0 1280x720x24"]
TASKS = ("build", "lint", "test", "test-sanitize", "test-tsan", "test-render", "test-replay", "test-fuzz",
         "test-bots", "benchmark", "profile", "coverage", "validate", "verify")
EXE = ".exe" if os.name == "nt" else ""


@dataclass(frozen=True)
class Project:
    """A game project in this repository (engine/core/project.h, ADR-0016). Paths are
    repository-relative; globs select the map sources whose entities `validate` checks."""
    id: str
    manifest: str
    schema: str
    fgd: str | None = None          # generated TrenchBroom FGD
    catalogue: str | None = None    # generated Markdown entity catalogue
    maps: tuple[str, ...] = ()
    def_schema: str | None = None   # typed schema of the definition files (`defc defs`)
    defs: tuple[str, ...] = ()      # definition files checked against it
    content: str | None = None      # content directory: every asset the definitions name must exist in it


PROJECTS = (
    Project("spellstrike", "content/game.gdf", "content/defs/entities.gdf",
            fgd="editor/trenchbroom/spellstrike.fgd", catalogue="docs/design/entity-catalogue.md",
            maps=("content/maps/*.map", "tests/data/maps/*.map", "tests/data/maps/render/*.map"),
            def_schema="content/defs/defschema.gdf",
            defs=("content/defs/items.gdf", "content/defs/fx.gdf", "content/defs/materials.gdf",
                  "content/defs/held.gdf", "content/defs/voices.gdf", "content/defs/maps.gdf"), content="content"),
    # The engine-only example project (examples/sandbox/README.md).
    Project("sandbox", "examples/sandbox/content/game.gdf", "examples/sandbox/content/defs/entities.gdf",
            fgd="examples/sandbox/editor/sandbox.fgd", maps=("examples/sandbox/content/maps/*.map",)),
)


@dataclass
class Step:
    name: str
    command: list[str]
    cwd: Path = ROOT
    env: dict[str, str] = field(default_factory=dict)
    json_arg: bool = False          # the tool takes --json PATH (embedded in the report)
    skip_reason: str | None = None  # set: not run, counts as passed
    timeout: float | None = None
    ok_codes: tuple[int, ...] = (0,)


@dataclass
class Runner:
    dry_run: bool
    keep_going: bool
    quiet: bool
    xvfb: bool
    results: list[dict] = field(default_factory=list)
    failed: bool = False
    built: set = field(default_factory=set)  # (preset, targets) already built in this run

    def run(self, step: Step, display: bool = False) -> bool:
        entry: dict = {"name": step.name, "command": " ".join(shlex.quote(c) for c in step.command),
                       "cwd": os.path.relpath(step.cwd, ROOT), "exit_code": None, "ok": True,
                       "duration_s": 0.0, "skipped": False, "reason": None, "report": None}
        if self.failed and not self.keep_going:
            entry.update(skipped=True, reason="an earlier step failed")
            self.results.append(entry)
            return False
        if step.skip_reason:
            entry.update(skipped=True, reason=step.skip_reason)
            self.results.append(entry)
            if not self.quiet:
                print(f"dev: skip {step.name}: {step.skip_reason}")
            return True
        cmd = list(step.command)
        if display and self.xvfb:
            cmd = XVFB + cmd
            entry["command"] = " ".join(shlex.quote(c) for c in cmd)
        report_path = None
        if step.json_arg:
            fd, report_path = tempfile.mkstemp(prefix="dev_", suffix=".json")
            os.close(fd)
            cmd += ["--json", report_path]
            entry["command"] = " ".join(shlex.quote(c) for c in cmd)
        if not self.quiet:
            print(f"dev: {step.name}: {entry['command']}", flush=True)
        if self.dry_run:
            entry.update(skipped=True, reason="dry run")
            self.results.append(entry)
            return True
        env = dict(os.environ)
        env.update(step.env)
        t0 = time.monotonic()
        try:
            p = subprocess.run(cmd, cwd=step.cwd, env=env, timeout=step.timeout, check=False)
            code = p.returncode
        except FileNotFoundError as e:
            code = 127
            print(f"dev: {step.name}: {e}", file=sys.stderr)
        except subprocess.TimeoutExpired:
            code = 124
            print(f"dev: {step.name}: timed out after {step.timeout} s", file=sys.stderr)
        entry["duration_s"] = round(time.monotonic() - t0, 3)
        entry["exit_code"] = code
        entry["ok"] = code in step.ok_codes
        if report_path:
            try:
                entry["report"] = json.loads(Path(report_path).read_text(encoding="utf-8"))
            except (OSError, ValueError):
                entry["report"] = None
            Path(report_path).unlink(missing_ok=True)
        self.results.append(entry)
        if not entry["ok"]:
            self.failed = True
            print(f"dev: {step.name}: FAILED (exit {code})", file=sys.stderr)
        return entry["ok"]


# ---- helpers -------------------------------------------------------------------------------------------------

def default_preset() -> str:
    # dev = linux-gcc with ccache (third-party libraries come from vcpkg, ADR-0015).
    return "dev" if shutil.which("ccache") else "linux-gcc"


def build_dir(preset: str) -> Path:
    return ROOT / "build" / preset


def have(tool: str) -> bool:
    return shutil.which(tool) is not None


def has_display(args: argparse.Namespace) -> bool:
    return bool(args.xvfb or os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY") or os.name == "nt")


def configure_and_build(r: Runner, preset: str, jobs: int, targets: list[str] | None = None,
                        extra: list[str] | None = None) -> bool:
    key = (preset, tuple(targets or ()), tuple(extra or ()))
    if key in r.built or (preset, (), tuple(extra or ())) in r.built:
        return True  # verify: one build per preset
    bdir = build_dir(preset)
    cfg = ["cmake", "--preset", preset] + (extra or [])
    if have("ccache") and preset != "dev":
        cfg += ["-DCMAKE_C_COMPILER_LAUNCHER=ccache", "-DCMAKE_CXX_COMPILER_LAUNCHER=ccache"]
    if not r.run(Step(f"configure {preset}", cfg)):
        return False
    build = ["cmake", "--build", str(bdir), "-j", str(jobs)]
    for t in targets or []:
        build += ["--target", t]
    ok = r.run(Step(f"build {preset}", build))
    if ok:
        r.built.add(key)
    return ok


def ctest(r: Runner, preset: str, jobs: int, label: str | None = None, env: dict[str, str] | None = None) -> bool:
    cmd = ["ctest", "--test-dir", str(build_dir(preset)), "-j", str(jobs), "--output-on-failure"]
    return r.run(Step(label or f"ctest {preset}", cmd, env=env or {}))


def content(r: Runner, preset: str, jobs: int) -> bool:
    b = build_dir(preset)
    return r.run(Step("content", [PY, "tools/build_content.py", "--bin", str(b / "bin"), "--out", str(b / "base"),
                                  "-j", str(jobs)]))


SAN_ENV = {"ASAN_OPTIONS": "detect_leaks=1:abort_on_error=1",
           "UBSAN_OPTIONS": f"halt_on_error=1:print_stacktrace=1:suppressions={ROOT / 'tools/ci/ubsan.supp'}"}
TSAN_ENV = {"TSAN_OPTIONS": f"halt_on_error=1:second_deadlock_stack=1:suppressions={ROOT / 'tools/ci/tsan.supp'}"}


# ---- tasks -----------------------------------------------------------------------------------------------------

def task_build(r: Runner, a: argparse.Namespace) -> None:
    configure_and_build(r, a.preset, a.jobs, a.target)


def changed_scope(a: argparse.Namespace) -> list[str]:
    """The file selection of format.py and tidy.py: the whole tree (--full), the files changed
    since the last commit (--touched), else the files changed on the branch."""
    if a.full:
        return []
    return ["--changed", "--base", "HEAD"] if a.touched else ["--changed"]


def task_lint(r: Runner, a: argparse.Namespace) -> None:
    r.run(Step("format", [PY, str(CI / "format.py"), "--check"] + changed_scope(a), json_arg=True))
    tidy_build = next((d for d in (ROOT / "build/linux-clang", ROOT / "build/dev") if (d / "compile_commands.json").is_file()),
                      None)
    tidy_skip = None
    if not have("clang-tidy-18") and not have("clang-tidy"):
        tidy_skip = "clang-tidy 18 not installed"
    elif tidy_build is None:
        tidy_skip = "no compile_commands.json (configure linux-clang with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON)"
    tidy_cmd = [PY, str(CI / "tidy.py"), "--build", str(tidy_build or ""), "-j", str(a.jobs)] + changed_scope(a)
    r.run(Step("tidy", tidy_cmd, json_arg=True, skip_reason=tidy_skip))
    r.run(Step("check_arch", [PY, str(CI / "check_arch.py")], json_arg=True))
    r.run(Step("check_suppressions", [PY, str(CI / "check_suppressions.py")], json_arg=True))
    r.run(Step("check_doc_refs", [PY, str(CI / "check_doc_refs.py")], json_arg=True))
    r.run(Step("check_goldens", [PY, str(CI / "check_goldens.py")], json_arg=True))
    r.run(Step("tool tests", [PY, "-m", "unittest", "discover", "-s", "tools/ci/tests", "-q"]))
    r.run(Step("check_arsenal", [PY, "tools/design/check_arsenal.py"]))
    r.run(Step("design docs", [PY, "tools/design/update_docs.py", "--check"]))
    shdc = ROOT / "tools" / "bin" / ("sokol-shdc.exe" if os.name == "nt" else "sokol-shdc")
    r.run(Step("shaders", [PY, "tools/gen_shaders.py", "--check"],
               skip_reason=None if shdc.exists() else "sokol-shdc not fetched (tools/fetch_tools.py)"))
    mingw = shutil.which("x86_64-w64-mingw32-g++-posix") or shutil.which("x86_64-w64-mingw32-g++")
    # Third-party headers: the vcpkg install of any configured client build (mingw_check.find_deps).
    deps = next(iter(sorted(ROOT.glob("build/*/vcpkg_installed/*/include/SDL3/SDL.h"))), None)
    r.run(Step("mingw syntax", [PY, str(CI / "mingw_check.py"), "--compiler", mingw or "", "-j", str(a.jobs)],
               skip_reason="MinGW-w64 cross compiler not installed" if not mingw else
               None if deps else "no vcpkg headers yet (configure a client preset, e.g. cmake --preset linux-gcc)"))


def task_test(r: Runner, a: argparse.Namespace) -> None:
    if configure_and_build(r, a.preset, a.jobs):
        ctest(r, a.preset, a.jobs)


def task_test_sanitize(r: Runner, a: argparse.Namespace) -> None:
    if configure_and_build(r, "linux-asan", a.jobs):
        ctest(r, "linux-asan", a.jobs, env=SAN_ENV)


def task_test_tsan(r: Runner, a: argparse.Namespace) -> None:
    if not configure_and_build(r, "linux-tsan", a.jobs):
        return
    ctest(r, "linux-tsan", a.jobs, env=TSAN_ENV)
    b = build_dir("linux-tsan")
    # Live bots and network clients under TSan (QA-2 item 8): the job system and the
    # ENet/loopback paths with real traffic. Exit 1 is spike_netsim's *timing* gate
    # (server tick <= 2 ms), meaningless at TSan speed; a data race exits 66.
    base = build_dir(a.preset) / "base"
    have_maps = (base / "maps" / "ashford_gb.gbsp").is_file()
    netsim = [str(b / "bin" / "spike_netsim"), "--clients", "10", "--seconds", "20", "--lag", "50", "--loss", "2",
              "--behavior", "mix", "--bots", "2"]
    if have_maps:
        netsim += ["--basedir", str(base), "--map", "ashford_gb"]
    r.run(Step("tsan spike_netsim (10 clients, 2 bots)", netsim, env=TSAN_ENV, timeout=900, ok_codes=(0, 1)))
    r.run(Step("tsan dedicated server + bots",
               [str(b / "bin" / "spellstrike_ds"), "-basedir", str(base), "-ip", "127.0.0.1", "-port", "0",
                "-ticks", "1280", "-stats", "1", "+map", "ashford_gb", "+bot_add", "a", "", "covenant",
                "+bot_add", "b", "", "wardens", "+bot_add", "c", "wander"],
               env=TSAN_ENV, timeout=900,
               skip_reason=None if have_maps else f"no compiled maps in {base} (run the content build)"))


def task_test_render(r: Runner, a: argparse.Namespace) -> None:
    if not has_display(a):
        r.run(Step("render", [], skip_reason="no display (use --xvfb or run under xvfb-run)"))
        return
    preset = a.preset
    if not configure_and_build(r, preset, a.jobs):
        return
    if not content(r, preset, a.jobs):
        return
    b = build_dir(preset)
    r.run(Step("render_check", [PY, str(CI / "render_check.py"), "--build", str(b), "-q"], json_arg=True), display=True)
    r.run(Step("smoke", [PY, str(CI / "smoke.py"), "--build", str(b), "-q"], json_arg=True), display=True)


def task_test_replay(r: Runner, a: argparse.Namespace) -> None:
    preset = a.preset
    if not configure_and_build(r, preset, a.jobs):
        return
    b = build_dir(preset)
    if not (b / "base" / "maps" / f"{MVP_MAP}.gbsp").is_file():
        content(r, preset, a.jobs)
    r.run(Step("replay", [PY, str(CI / "replay.py"), "--build", str(b), "--base", str(b / "base")], json_arg=True))


def task_test_bots(r: Runner, a: argparse.Namespace) -> None:
    preset = a.preset
    if not configure_and_build(r, preset, a.jobs):
        return
    b = build_dir(preset)
    if not (b / "base" / "maps" / "ashford_keep.gbsp").is_file() and not content(r, preset, a.jobs):
        return
    common = [PY, str(CI / "bot_matches.py"), "--build", str(b), "--base", str(b / "base"), "--check-balance",
              "-j", str(a.jobs)]
    # The shipped maps of content/defs/maps.gdf, 8 matches each (40 in all), the first two recorded.
    r.run(Step("bot_matches", common + ["--map", "shipped", "--matches", "8", "--demos", "2"], json_arg=True,
               timeout=5400))
    # The skill check on the gray box (the MVP layout, no timed gate): there Hard bots beat
    # Easy bots in about 65% of the rounds, short of the 80% bar (docs/design/bots.md 8, open).
    r.run(Step("bot_matches_skill", common + ["--map", "ashford_gb", "--matches", "0", "--skill-matches", "10"],
               json_arg=True, timeout=3600))


def task_test_fuzz(r: Runner, a: argparse.Namespace) -> None:
    if not configure_and_build(r, "linux-fuzz", a.jobs):
        return
    cmd = [PY, str(CI / "fuzz.py"), "--build", str(build_dir("linux-fuzz")), "--seconds", str(a.seconds or 60),
           "--jobs", str(max(1, a.jobs // 2))]
    if a.targets:
        cmd += ["--targets", a.targets]
    r.run(Step("fuzz", cmd, json_arg=True))
    r.run(Step("fuzz replay", [PY, str(CI / "fuzz.py"), "--build", str(build_dir("linux-fuzz")), "--replay"],
               json_arg=True))


def task_benchmark(r: Runner, a: argparse.Namespace) -> None:
    preset = "linux-release" if a.preset_explicit is None else a.preset
    if not configure_and_build(r, preset, a.jobs, ["grim_bench"]):
        return
    baseline = ROOT / "tests" / "bench" / "baselines"
    base_files = sorted(baseline.glob("*.json")) if baseline.is_dir() else []
    cmd = [PY, str(CI / "bench.py"), "--build", str(build_dir(preset)), "--informational"]
    if base_files:
        cmd += ["--compare", str(base_files[0])]
    r.run(Step("bench", cmd, json_arg=True))
    # PREALPHA_PLAN §7: memory does not depend on the machine's speed, so this one gates.
    if not has_display(a):
        r.run(Step("mem_check", [], skip_reason="no display (use --xvfb or run under xvfb-run)"))
        return
    if not configure_and_build(r, preset, a.jobs, ["spellstrike", "grimc", "texc", "modelc", "pakc"]):
        return
    if not content(r, preset, a.jobs):
        return
    r.run(Step("mem_check", [PY, str(CI / "mem_check.py"), "--build", str(build_dir(preset))], json_arg=True),
          display=True)


def task_profile(r: Runner, a: argparse.Namespace) -> None:
    preset = "linux-profile"
    if not configure_and_build(r, preset, a.jobs, ["spellstrike", "grimc", "texc", "modelc", "pakc"]):
        return
    if not content(r, preset, a.jobs):
        return
    b = build_dir(preset)
    out = Path(a.out) if a.out else b / "profile"
    out.mkdir(parents=True, exist_ok=True)
    client = [str(b / "bin" / "spellstrike"), "-basedir", str(b / "base"), "-width", "1280", "-height", "720",
              "-windowed", "-nomessagebox", "-nosound"]
    if not has_display(a):
        r.run(Step("profile runs", [], skip_reason="no display (use --xvfb or run under xvfb-run)"))
        return
    r.run(Step("timedemo", client + ["-userdir", str(out / "timedemo"), "+timedemo", "bhop_ashford_mvp"],
               timeout=900), display=True)
    r.run(Step("benchmark_world", client + ["-userdir", str(out / "world"), "-benchmap", "ashford_mvp",
                                            "-benchseconds", str(a.seconds or 20)], timeout=900), display=True)
    if not a.quiet and not r.dry_run:
        for j in sorted(out.rglob("*.json")):
            print(f"dev: profile result {os.path.relpath(j, ROOT)}")
        print("dev: connect the Tracy profiler (v0.12.2) to the running client for zone timelines")


def task_coverage(r: Runner, a: argparse.Namespace) -> None:
    if not configure_and_build(r, "linux-coverage", a.jobs):
        return
    r.run(Step("coverage", [PY, str(CI / "coverage.py"), "--build", str(build_dir("linux-coverage")), "--no-build",
                            "-j", str(a.jobs)], json_arg=True))


def task_validate(r: Runner, a: argparse.Namespace) -> None:
    if not configure_and_build(r, a.preset, a.jobs, ["defc", "grimc"]):
        return
    b = build_dir(a.preset) / "bin"
    defc, grimc = str(b / ("defc" + EXE)), str(b / ("grimc" + EXE))
    check = [] if a.fix else ["--check"]
    for p in PROJECTS:
        r.run(Step(f"{p.id}: manifest", [defc, "manifest", p.manifest, "--id", p.id]))
        r.run(Step(f"{p.id}: entity schema", [defc, "check", p.schema]))
        if p.fgd:
            r.run(Step(f"{p.id}: FGD", [defc, "fgd", p.schema, "-o", p.fgd] + check))
        if p.catalogue:
            r.run(Step(f"{p.id}: entity catalogue", [defc, "catalogue", p.schema, "-o", p.catalogue] + check))
        if p.def_schema:
            refs = ["--content", p.content] if p.content else []
            r.run(Step(f"{p.id}: definitions", [defc, "defs", p.def_schema, *p.defs, "--werror", *refs]))
        maps = sorted({m.relative_to(ROOT).as_posix() for g in p.maps for m in ROOT.glob(g)})
        r.run(Step(f"{p.id}: map entities", [grimc, "entities", "--schema", p.schema, *maps, "--werror"],
                   skip_reason=None if maps else "no map sources"))
    map_rules(r, a)


# The game's own map rules (PROJECT_PLAN 14.7, docs/design/map-rules.md): their tests, including the
# MVP map with the MVP limits when the build has compiled it (tools/build_content.py, dev.py
# test-bots or test-replay).
MVP_MAP = "ashford_mvp"  # the MVP layout, kept as a test map


def map_rules(r: Runner, a: argparse.Namespace) -> None:
    base = build_dir(a.preset) / "base"
    if not (base / "maps" / f"{MVP_MAP}.gbsp").is_file():
        r.run(Step(f"map rules: {MVP_MAP}", [], skip_reason=f"{MVP_MAP} is not compiled in {base} "
                                                          "(tools/build_content.py)"))
        return
    if not configure_and_build(r, a.preset, a.jobs, ["grim_tests_bots"]):
        return
    tests = build_dir(a.preset) / "bin" / ("grim_tests_bots" + EXE)
    r.run(Step(f"map rules: {MVP_MAP}", [str(tests), "-tc=map rules*", "--no-intro"],
               env={"GRIM_MAP_RULES_BASE": str(base), "GRIM_MAP_RULES_REQUIRED": "1"}))


def task_verify(r: Runner, a: argparse.Namespace) -> None:
    task_lint(r, a)
    task_test(r, a)
    task_validate(r, a)  # after test: reuses its full build of the preset
    if a.preset != "linux-clang":
        if configure_and_build(r, "linux-clang", a.jobs):
            ctest(r, "linux-clang", a.jobs)
    task_test_sanitize(r, a)
    task_test_replay(r, a)
    task_test_render(r, a)


TASK_FNS: dict[str, Callable[[Runner, argparse.Namespace], None]] = {
    "build": task_build, "lint": task_lint, "test": task_test, "test-sanitize": task_test_sanitize,
    "test-tsan": task_test_tsan, "test-render": task_test_render, "test-replay": task_test_replay,
    "test-fuzz": task_test_fuzz, "test-bots": task_test_bots, "benchmark": task_benchmark, "profile": task_profile, "coverage": task_coverage,
    "validate": task_validate, "verify": task_verify,
}


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("task", choices=TASKS)
    ap.add_argument("--preset", default=None)
    ap.add_argument("--target", action="append", default=[])
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--json")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--keep-going", action="store_true")
    ap.add_argument("--xvfb", action="store_true")
    ap.add_argument("--full", action="store_true")
    ap.add_argument("--touched", action="store_true")
    ap.add_argument("--fix", action="store_true")
    ap.add_argument("--seconds", type=int, default=None)
    ap.add_argument("--targets", default=None)
    ap.add_argument("--out", default=None)
    ap.add_argument("-q", "--quiet", action="store_true")
    a = ap.parse_args(argv)
    a.preset_explicit = a.preset
    a.preset = a.preset or default_preset()
    if a.full and a.touched:
        print("dev: --full and --touched exclude each other", file=sys.stderr)
        return 2
    if a.xvfb and not have("xvfb-run"):
        print("dev: --xvfb needs xvfb-run", file=sys.stderr)
        return 2
    r = Runner(dry_run=a.dry_run, keep_going=a.keep_going, quiet=a.quiet, xvfb=a.xvfb)
    t0 = time.monotonic()
    TASK_FNS[a.task](r, a)
    ran = [s for s in r.results if not s["skipped"]]
    failed = [s for s in r.results if not s["ok"]]
    skipped = [s for s in r.results if s["skipped"]]
    ok = not failed
    summary = (f"{a.task}: {len(ran) - len(failed)}/{len(ran)} step(s) passed, {len(skipped)} skipped"
               + (f"; failed: {', '.join(s['name'] for s in failed)}" if failed else ""))
    print(f"dev: {'OK' if ok else 'FAIL'} ({summary})")
    if a.json:
        doc = {"tool": "dev", "task": a.task, "ok": ok, "summary": summary,
               "duration_s": round(time.monotonic() - t0, 3), "preset": a.preset, "steps": r.results}
        Path(a.json).parent.mkdir(parents=True, exist_ok=True)
        Path(a.json).write_text(json.dumps(doc, indent=1) + "\n", encoding="utf-8")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
