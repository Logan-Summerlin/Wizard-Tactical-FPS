#!/usr/bin/env python3
"""Render regression tests: screenshots from fixed cameras at a frozen render
clock, compared with approved reference images (QA principles section 8;
tests/render/README.md is the full documentation, including the render test
contract the client must keep).

For every selected case in tests/render/cases.json the client (spellstrike
map viewer, or modelview for models and effects) is started with
-gfxdebug -gfxstrict, a fresh user directory and the case's map, camera,
cvars and commands; it takes one screenshot and quits. The screenshot is then
checked:

* against tests/golden/render/<profile>/<case>.png: max / mean / p99 absolute
  difference, fraction of pixels above a threshold, mean luma difference and
  SSIM on luma (tools/ci/imgcmp.py), within the case's tolerances;
* region assertions (mean colour, A brighter than B, (non-)uniform);
* "same_as": the image must match another case's image (PVS vs r_novis 1);
* checks: "culling" compares world_stats counters of two cases (PVS on / off);
* the client must exit 0 (3 = graphics validation errors under -gfxstrict),
  log no ERROR/FATAL line and write the screenshot.

Test maps (tests/data/maps/render/rt_*.map) are compiled with grimc bridge
(ericw-tools) into <out>/game/maps, test textures (tests/render/textures) with
texc into <out>/game/textures; both are cached by content hash. Shipping maps
come from <build>/base (cmake --build <build> --target content).

Usage:
    python3 tools/ci/render_check.py --build build/dev [--cases 'rt_*,ship_*'] [--json out.json]
    python3 tools/ci/render_check.py --build build/dev --repeat 2        # also prove determinism
    python3 tools/ci/render_check.py --build build/dev --cases hall_trilinear \\
        --update --reason "why the image changes"                       # writes references + CHANGELOG
    python3 tools/ci/render_check.py --build build/dev --list

Options:
  --build DIR        build directory: DIR/bin (or DIR/bin/<config>) and DIR/base
  --config NAME      multi-config generators: binaries in DIR/bin/NAME (default: auto)
  --profile NAME     reference set (tests/golden/render/<NAME>); default: from the renderer
                     string the client logs ("llvmpipe" for Mesa llvmpipe). A profile without
                     references gives a compare-only report and exit 2.
  --cases GLOBS      comma-separated fnmatch patterns of case names (default: all); cases named
                     by same_as / checks are added automatically
  --case-file PATH   cases file (default tests/render/cases.json)
  --out DIR          output directory (default <build>/render_check): cases/<name>/{actual,
                     diff}.png, log.txt, cmd.txt; results.json; the compiled game directory
  --repeat N         render every case N times; all runs must be bit-identical (default 1)
  --timeout S        per client run (default 90)
  --perturb CMDS     extra console commands (';'-separated) before every screenshot: sensitivity
                     checks ("r_fullbright 1"); refused with --update
  --update           write the references of the selected cases (only cases whose run passed
                     its other checks) and append to tests/golden/render/CHANGELOG.md; needs
                     --reason. Never run automatically on a failure; the commit needs a
                     "Golden-Update:" trailer (tools/ci/check_goldens.py) and an independent review.
  --reason TEXT      why the references change (required by --update)
  --list             print the cases and exit
  --json PATH        tools/ci output-contract report
  -q, --quiet        no per-case progress lines

Output: one line per finding "path:line: [check] message" (path:line = the case in the cases
file), then "render_check: OK (summary)" or "render_check: FAIL (summary)". Exit status: 0 ok,
1 failures, 2 usage or infrastructure error (build, content, ericw-tools, display or Pillow /
numpy missing; unknown profile without references).

Python >= 3.10; needs numpy and Pillow (tools/ci/imgcmp.py).
"""
from __future__ import annotations

import argparse
import datetime as _dt
import fnmatch
import hashlib
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[2]
TOOL = "render_check"
DEFAULT_CASES = ROOT / "tests" / "render" / "cases.json"
GOLDEN = ROOT / "tests" / "golden" / "render"
TEST_MAPS = ROOT / "tests" / "data" / "maps" / "render"
TEST_TEXTURES = ROOT / "tests" / "render" / "textures"
EXE = ".exe" if os.name == "nt" else ""
ANSI = re.compile(r"\x1b\[[0-9;]*m")
NAME_RE = re.compile(r"^[a-z0-9_]+$")
RENDERER_RE = re.compile(r"^render: (GL|D3D11) \| (.+?) \| (.+)$")
WORLD_STATS_RE = re.compile(r"^world_stats: (.*)$")

CASE_KEYS = {"name", "purpose", "app", "map", "camera", "time", "size", "wait", "cvars", "commands", "tolerance",
             "masks", "regions", "same_as", "same_as_tolerance", "stats", "reference", "subsystem", "mv_dt"}
DEFAULT_KEYS = {"app", "size", "time", "wait", "cvars", "tolerance", "subsystem", "mv_dt", "app_cvars"}
CHECK_KEYS = {"type", "name", "pvs", "novis", "metric", "max_ratio", "purpose"}


class UsageError(Exception):
    """Bad command line or cases file (exit 2)."""


class InfraError(Exception):
    """Missing build, tools, display, ... (exit 2)."""


# ---------------------------------------------------------------------------
# Report (tools/ci output contract)
# ---------------------------------------------------------------------------

@dataclass
class Report:
    findings: list[dict[str, Any]] = field(default_factory=list)
    skipped: list[dict[str, str]] = field(default_factory=list)
    counts: dict[str, int] = field(default_factory=dict)

    def add(self, severity: str, check: str, message: str, *, file: str | None, line: int | None,
            subsystem: str = "engine/render", expected: str | None = None, actual: str | None = None,
            repro: str | None = None) -> None:
        self.findings.append({"severity": severity, "subsystem": subsystem, "file": file, "line": line,
                              "check": check, "message": message, "expected": expected, "actual": actual,
                              "repro": repro})

    def skip(self, what: str, reason: str) -> None:
        self.skipped.append({"what": what, "reason": reason})

    def errors(self) -> int:
        return sum(1 for f in self.findings if f["severity"] == "error")

    def print_findings(self) -> None:
        for f in self.findings:
            loc = f"{f['file'] or TOOL}:{f['line'] or 0}"
            extra = ""
            if f.get("expected") is not None or f.get("actual") is not None:
                extra = f" (expected {f.get('expected')}, actual {f.get('actual')})"
            print(f"{loc}: [{f['check']}] {f['severity']}: {f['message']}{extra}")

    def write_json(self, path: str, ok: bool, summary: str, duration: float) -> None:
        doc = {"tool": TOOL, "ok": ok, "summary": summary, "duration_s": round(duration, 3), "counts": self.counts,
               "findings": self.findings, "skipped": self.skipped}
        Path(path).parent.mkdir(parents=True, exist_ok=True)
        Path(path).write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")


def rel(p: Path | str) -> str:
    p = Path(p)
    try:
        return p.resolve().relative_to(ROOT).as_posix()
    except ValueError:
        return p.as_posix()


# ---------------------------------------------------------------------------
# Cases file
# ---------------------------------------------------------------------------

@dataclass
class Case:
    name: str
    raw: dict[str, Any]
    line: int
    app: str
    map: str | None
    camera: list[float] | None
    time: float
    size: tuple[int, int]
    wait: int
    cvars: list[tuple[str, str]]
    commands: list[str]
    tolerance: dict[str, Any]
    masks: list[list[int]]
    regions: list[dict[str, Any]]
    same_as: str | None
    same_as_tolerance: dict[str, Any]
    stats: bool
    reference: bool
    subsystem: str
    mv_dt: float
    purpose: str


def _cvar_list(obj: Any, where: str) -> list[tuple[str, str]]:
    if obj is None:
        return []
    if not isinstance(obj, dict):
        raise UsageError(f"{where}: cvars must be an object {{name: value}}")
    return [(str(k), str(v)) for k, v in obj.items()]


def load_cases(path: Path) -> tuple[list[Case], list[dict[str, Any]], dict[str, Any]]:
    try:
        text = path.read_text(encoding="utf-8")
        doc = json.loads(text)
    except (OSError, json.JSONDecodeError) as ex:
        raise UsageError(f"cannot read {path}: {ex}") from ex
    if doc.get("version") != 1:
        raise UsageError(f"{path}: unsupported version {doc.get('version')!r} (expected 1)")
    lines = text.splitlines()

    def line_of(name: str) -> int:
        pat = re.compile(r'"name"\s*:\s*"' + re.escape(name) + '"')
        for i, ln in enumerate(lines, 1):
            if pat.search(ln):
                return i
        return 0

    defaults = doc.get("defaults", {})
    if set(defaults) - DEFAULT_KEYS:
        raise UsageError(f"{path}: unknown defaults keys {sorted(set(defaults) - DEFAULT_KEYS)}")
    cases: list[Case] = []
    seen: set[str] = set()
    for raw in doc.get("cases", []):
        name = raw.get("name", "")
        where = f"{rel(path)}: case '{name}'"
        if not NAME_RE.match(name):
            raise UsageError(f"{where}: name must match [a-z0-9_]+")
        if name in seen:
            raise UsageError(f"{where}: duplicate name")
        seen.add(name)
        unknown = set(raw) - CASE_KEYS
        if unknown:
            raise UsageError(f"{where}: unknown keys {sorted(unknown)}")
        app = raw.get("app", defaults.get("app", "spellstrike"))
        if app not in ("spellstrike", "modelview"):
            raise UsageError(f"{where}: app must be spellstrike or modelview")
        if app == "spellstrike" and not raw.get("map"):
            raise UsageError(f"{where}: spellstrike cases need a map")
        cam = raw.get("camera")
        if cam is not None and (not isinstance(cam, list) or len(cam) != 5):
            raise UsageError(f"{where}: camera must be [x, y, z, pitch, yaw]")
        size = raw.get("size", defaults.get("size", [640, 360]))
        tol = dict(defaults.get("tolerance", {}))
        tol.update(raw.get("tolerance", {}))
        app_cvars = defaults.get("app_cvars", {}).get(app, {})
        cvars = _cvar_list(defaults.get("cvars"), where) + _cvar_list(app_cvars, where) + _cvar_list(raw.get("cvars"), where)
        cases.append(Case(
            name=name, raw=raw, line=line_of(name), app=app, map=raw.get("map"), camera=cam,
            time=float(raw.get("time", defaults.get("time", 0.05))),
            size=(int(size[0]), int(size[1])), wait=int(raw.get("wait", defaults.get("wait", 10))),
            cvars=cvars, commands=[str(c) for c in raw.get("commands", [])], tolerance=tol,
            masks=raw.get("masks", []), regions=raw.get("regions", []), same_as=raw.get("same_as"),
            same_as_tolerance=raw.get("same_as_tolerance", {"max_abs": 0}), stats=bool(raw.get("stats", False)),
            reference=bool(raw.get("reference", True)), subsystem=raw.get("subsystem", defaults.get("subsystem", "engine/render")),
            mv_dt=float(raw.get("mv_dt", defaults.get("mv_dt", 0.016))), purpose=raw.get("purpose", "")))
    names = {c.name for c in cases}
    for c in cases:
        if c.same_as and c.same_as not in names:
            raise UsageError(f"{rel(path)}: case '{c.name}': same_as '{c.same_as}' does not exist")
    checks = doc.get("checks", [])
    for chk in checks:
        if set(chk) - CHECK_KEYS:
            raise UsageError(f"{rel(path)}: check {chk.get('name')}: unknown keys {sorted(set(chk) - CHECK_KEYS)}")
        if chk.get("type") != "culling":
            raise UsageError(f"{rel(path)}: check {chk.get('name')}: unknown type {chk.get('type')!r}")
        for k in ("pvs", "novis"):
            if chk.get(k) not in names:
                raise UsageError(f"{rel(path)}: check {chk.get('name')}: {k} case {chk.get(k)!r} does not exist")
    return cases, checks, doc


def select_cases(cases: list[Case], checks: list[dict[str, Any]], globs: str | None) -> tuple[list[Case], list[dict[str, Any]]]:
    if not globs:
        return cases, checks
    pats = [g.strip() for g in globs.split(",") if g.strip()]
    want = {c.name for c in cases if any(fnmatch.fnmatchcase(c.name, p) for p in pats)}
    if not want:
        raise UsageError(f"--cases {globs!r} matches no case")
    sel_checks = [k for k in checks if k["pvs"] in want or k["novis"] in want]
    for k in sel_checks:
        want |= {k["pvs"], k["novis"]}
    by_name = {c.name: c for c in cases}
    changed = True
    while changed:
        changed = False
        for n in list(want):
            dep = by_name[n].same_as
            if dep and dep not in want:
                want.add(dep)
                changed = True
    return [c for c in cases if c.name in want], sel_checks


# ---------------------------------------------------------------------------
# Build lookup and test content
# ---------------------------------------------------------------------------

@dataclass
class Build:
    root: Path
    bin: Path
    base: Path

    def exe(self, name: str) -> Path:
        return self.bin / (name + EXE)


def find_build(build: str, config: str | None) -> Build:
    root = Path(build).resolve()
    if not root.is_dir():
        raise InfraError(f"build directory {build} does not exist")
    cands = [root / "bin" / config] if config else [root / "bin", root / "bin" / "Release", root / "bin" / "RelWithDebInfo",
                                                    root / "bin" / "Debug"]
    for c in cands:
        if (c / ("spellstrike" + EXE)).exists():
            b = Build(root, c, root / "base")
            break
    else:
        raise InfraError(f"no spellstrike{EXE} in {', '.join(str(c) for c in cands)} (build the spellstrike target)")
    if not (b.base / "default.cfg").exists():
        raise InfraError(f"{b.base} has no compiled content (cmake --build {build} --target content)")
    return b


def sha256_file(path: Path, h: Any) -> None:
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)


def ericw_dir() -> Path:
    return ROOT / "tools" / "bin" / "ericw-tools"


def build_test_content(build: Build, out: Path, maps: set[str], report: Report, quiet: bool) -> Path:
    """Compiles the rt_* maps used by the selected cases and the test
    textures into <out>/game (cached by content hash). Returns the game dir."""
    game = out / "game"
    texc = build.exe("texc")
    if not texc.exists():
        raise InfraError(f"{texc} missing (build the texc target)")
    # Test textures: --palette 0 keeps exact colours and plain gamma-correct
    # mips, so the filtering cases test the GPU sampler, not texc's palette
    # posterisation (the shipping-map cases cover palettised textures).
    for png in sorted(TEST_TEXTURES.glob("*.png")):
        dst = game / "textures" / (png.stem + ".gtex")
        h = hashlib.sha256()
        sha256_file(png, h)
        sha256_file(texc, h)
        key = h.hexdigest()
        keyfile = dst.with_suffix(".gtex.key")
        if dst.exists() and keyfile.exists() and keyfile.read_text().strip() == key:
            continue
        dst.parent.mkdir(parents=True, exist_ok=True)
        r = subprocess.run([str(texc), str(png), "-o", str(dst), "--palette", "0", "-q"], capture_output=True, text=True)
        if r.returncode != 0:
            raise InfraError(f"texc failed for {rel(png)}: {r.stdout}{r.stderr}")
        keyfile.write_text(key + "\n")
    test_maps = sorted(m for m in maps if (TEST_MAPS / f"{m}.map").exists())
    if not test_maps:
        return game
    grimc = build.exe("grimc")
    if not grimc.exists():
        raise InfraError(f"{grimc} missing (build the grimc target)")
    ew = ericw_dir()
    qbsp = ew / ("qbsp" + EXE)
    if not qbsp.exists():
        raise InfraError(f"ericw-tools not found in {rel(ew)} (python3 tools/fetch_tools.py --only ericw); "
                         "the render test maps cannot be compiled")
    # grimc reads texture sizes from one directory: content/textures plus the test textures.
    texdir = out / "work" / "textures"
    texdir.mkdir(parents=True, exist_ok=True)
    for src in list((ROOT / "content" / "textures").glob("*.png")) + list(TEST_TEXTURES.glob("*.png")):
        dst = texdir / src.name
        if not dst.exists() or dst.stat().st_size != src.stat().st_size or dst.stat().st_mtime < src.stat().st_mtime:
            shutil.copy2(src, dst)
    materials = ROOT / "content" / "defs" / "materials.gdf"
    common = hashlib.sha256()
    sha256_file(grimc, common)
    sha256_file(materials, common)
    for p in sorted(texdir.glob("*.png")):
        common.update(p.name.encode())
        sha256_file(p, common)
    for p in sorted(ew.iterdir()):
        if p.is_file():
            common.update(f"{p.name}:{p.stat().st_size}".encode())
    for m in test_maps:
        src = TEST_MAPS / f"{m}.map"
        dst = game / "maps" / f"{m}.gbsp"
        h = common.copy()
        sha256_file(src, h)
        key = h.hexdigest()
        keyfile = dst.with_suffix(".gbsp.key")
        if dst.exists() and keyfile.exists() and keyfile.read_text().strip() == key:
            report.counts["maps_cached"] = report.counts.get("maps_cached", 0) + 1
            continue
        dst.parent.mkdir(parents=True, exist_ok=True)
        cmd = [str(grimc), "bridge", str(src), "-o", str(dst), "--textures", str(texdir), "--materials", str(materials),
               "--ericw", str(ew), "--work", str(out / "work" / "maps"), "--threads", "2"]
        t0 = time.monotonic()
        r = subprocess.run(cmd, capture_output=True, text=True)
        (out / "work").mkdir(parents=True, exist_ok=True)
        (out / "work" / f"{m}.grimc.log").write_text(r.stdout + r.stderr, encoding="utf-8")
        if r.returncode != 0 or not dst.exists():
            report.add("error", "map-compile", f"grimc bridge failed for {m} (exit {r.returncode}); log "
                       f"{rel(out / 'work' / (m + '.grimc.log'))}", file=rel(src), line=None, subsystem="tools/grimc",
                       repro=" ".join(shlex.quote(c) for c in cmd))
            continue
        keyfile.write_text(key + "\n")
        report.counts["maps_compiled"] = report.counts.get("maps_compiled", 0) + 1
        if not quiet:
            print(f"  compiled {m} ({time.monotonic() - t0:.1f} s)", flush=True)
    return game


# ---------------------------------------------------------------------------
# Running a case
# ---------------------------------------------------------------------------

@dataclass
class RunResult:
    ok: bool = False
    exit_code: int | None = None
    timed_out: bool = False
    image: Any = None             # numpy array (H, W, 3)
    log: str = ""
    errors: list[str] = field(default_factory=list)
    gfx_errors: int | None = None
    renderer: str | None = None
    backend: str | None = None
    version: str | None = None
    stats: dict[str, int] = field(default_factory=dict)
    duration: float = 0.0
    argv: list[str] = field(default_factory=list)
    no_window: bool = False


def case_argv(case: Case, build: Build, game: Path, user: Path, perturb: list[str]) -> list[str]:
    w, h = case.size
    tail: list[str] = []
    if case.app == "spellstrike":
        argv = [str(build.exe("spellstrike")), "-basedir", str(build.base), "-game", str(game), "-userdir", str(user),
                "-width", str(w), "-height", str(h), "-windowed", "-nomessagebox", "-gfxdebug", "-gfxstrict"]
        # sv_cheats 1 first: the game client's listen server grants the cheat-protected
        # contract items (r_fixed_time, setviewpos, model_offset) only with it.
        pre = ["sv_cheats 1", f"r_fixed_time {case.time:g}"] + [f"{k} {v}" for k, v in case.cvars] + [f"map {case.map}"]
        if case.camera:
            pre.append("setviewpos " + " ".join(f"{v:g}" for v in case.camera))
    else:
        argv = [str(build.exe("modelview")), "-basedir", str(build.base), "-game", str(game), "-userdir", str(user),
                "-width", str(w), "-height", str(h), "-gfxdebug", "-gfxstrict"]
        if case.map:
            argv += ["-map", case.map]
        pre = [f"r_fixed_time {case.time:g}", f"mv_fixed_dt {case.mv_dt:g}"] + [f"{k} {v}" for k, v in case.cvars]
        if case.camera:
            x, y, z, pitch, yaw = case.camera
            pre += [f"setpos {x:g} {y:g} {z:g}", f"setang {pitch:g} {yaw:g} 0"]
    cmds = pre + case.commands + perturb + [f"wait {case.wait}", f"screenshot {case.name}"]
    if case.stats:
        cmds.append("world_stats")
    cmds += ["wait 2", "quit"]
    for c in cmds:
        parts = shlex.split(c)
        argv.append("+" + parts[0])
        argv += parts[1:]
    return argv


def run_case(case: Case, build: Build, game: Path, out: Path, run_index: int, perturb: list[str],
             timeout: float) -> RunResult:
    import imgcmp  # local: numpy / Pillow checked in main

    res = RunResult()
    cdir = out / "cases" / case.name
    user = cdir / f"user{run_index}"
    if user.exists():
        shutil.rmtree(user)
    user.mkdir(parents=True)
    argv = case_argv(case, build, game, user, perturb)
    res.argv = argv
    t0 = time.monotonic()
    try:
        p = subprocess.run(argv, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout, cwd=str(cdir))
        res.exit_code = p.returncode
        res.log = ANSI.sub("", p.stdout.decode("utf-8", "replace"))
    except subprocess.TimeoutExpired as ex:
        res.timed_out = True
        res.log = ANSI.sub("", (ex.stdout or b"").decode("utf-8", "replace"))
    res.duration = time.monotonic() - t0
    (cdir / f"log{run_index}.txt").write_text(res.log, encoding="utf-8")
    if run_index == 1:
        (cdir / "cmd.txt").write_text(" ".join(shlex.quote(a) for a in argv) + "\n", encoding="utf-8")
        shutil.copyfile(cdir / f"log{run_index}.txt", cdir / "log.txt")
    for ln in res.log.splitlines():
        if ln.startswith(("ERROR: ", "FATAL: ")):
            res.errors.append(ln)
        m = RENDERER_RE.match(ln)
        if m and not res.renderer:
            res.backend, res.renderer, res.version = m.group(1), m.group(2), m.group(3)
        m = re.match(r"^render: shut down \((\d+) graphics validation error", ln)
        if m:
            res.gfx_errors = int(m.group(1))
        m = WORLD_STATS_RE.match(ln)
        if m:
            toks = m.group(1).split()
            res.stats = {toks[i]: int(toks[i + 1]) for i in range(0, len(toks) - 1, 2) if re.match(r"^-?\d+$", toks[i + 1])}
        if "Could not create the game window" in ln or "cannot create the window" in ln:
            res.no_window = True
    shot = user / "screenshots" / f"{case.name}.png"
    if shot.exists():
        res.image = imgcmp.load_rgb(shot)
        if run_index == 1:
            imgcmp.save_rgb(res.image, cdir / "actual.png", optimize=False)
    res.ok = (not res.timed_out and res.exit_code == 0 and not res.errors and res.image is not None)
    return res


# ---------------------------------------------------------------------------
# Profiles and references
# ---------------------------------------------------------------------------

def profile_from_renderer(backend: str | None, renderer: str | None) -> str | None:
    if not renderer:
        return None
    if "llvmpipe" in renderer.lower():
        return "llvmpipe"
    slug = re.sub(r"[^a-z0-9]+", "-", f"{backend or 'gfx'} {renderer}".lower()).strip("-")
    return slug[:64]


def renderer_info(r: RunResult) -> dict[str, str]:
    info = {"backend": r.backend or "", "renderer": r.renderer or "", "version": r.version or ""}
    m = re.search(r"Mesa (\d+\.\d+\.\d+)", r.version or "")
    if m:
        info["mesa"] = m.group(1)
    m = re.search(r"LLVM (\d+\.\d+\.\d+)", r.renderer or "")
    if m:
        info["llvm"] = m.group(1)
    return info


def append_changelog(profile: str, names: list[str], reason: str, info: dict[str, str]) -> None:
    path = GOLDEN / "CHANGELOG.md"
    if not path.exists():
        path.write_text("# Render reference changelog\n\nAppended by `tools/ci/render_check.py --update --reason ...`; "
                        "newest last. See README.md for the update policy.\n", encoding="utf-8")
    today = _dt.date.today().isoformat()
    lines = [f"\n## {today}: profile {profile}, {len(names)} case(s)\n",
             f"- Reason: {reason}",
             f"- Renderer: {info.get('backend', '')} | {info.get('renderer', '')} | {info.get('version', '')}",
             f"- Cases: {', '.join(names)}"]
    with open(path, "a", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def main(argv: list[str] | None = None) -> int:
    t_start = time.monotonic()
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build")
    ap.add_argument("--config")
    ap.add_argument("--profile")
    ap.add_argument("--cases")
    ap.add_argument("--case-file", default=str(DEFAULT_CASES))
    ap.add_argument("--out")
    ap.add_argument("--repeat", type=int, default=1)
    ap.add_argument("--timeout", type=float, default=90.0)
    ap.add_argument("--perturb", default="")
    ap.add_argument("--update", action="store_true")
    ap.add_argument("--reason")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--json")
    ap.add_argument("-q", "--quiet", action="store_true")
    args = ap.parse_args(argv)
    report = Report()

    def finish(code: int, summary: str) -> int:
        report.print_findings()
        ok = code == 0
        print(f"{TOOL}: {'OK' if ok else 'FAIL'} ({summary})")
        if args.json:
            report.write_json(args.json, ok, summary, time.monotonic() - t_start)
        return code

    try:
        cases, checks, _doc = load_cases(Path(args.case_file))
        if args.list:
            for c in cases:
                print(f"{c.name:28s} {c.app:11s} {c.map or '-':14s} {c.size[0]}x{c.size[1]}  {c.purpose}")
            return 0
        if not args.build:
            raise UsageError("--build is required")
        if args.update and not (args.reason and len(args.reason.strip()) >= 8):
            raise UsageError("--update needs --reason TEXT (at least 8 characters): why do the references change?")
        if args.update and args.perturb:
            raise UsageError("--update cannot be combined with --perturb")
        if args.repeat < 1:
            raise UsageError("--repeat must be >= 1")
        if args.profile and not re.match(r"^[a-z0-9][a-z0-9_.-]*$", args.profile):
            raise UsageError("--profile must be lower case [a-z0-9_.-]")
        selected, sel_checks = select_cases(cases, checks, args.cases)
        try:
            import numpy  # noqa: F401
            import PIL  # noqa: F401
        except ImportError as ex:
            raise InfraError(f"{ex.name} is not installed (apt install python3-numpy python3-pil)") from ex
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import imgcmp

        build = find_build(args.build, args.config)
        if sys.platform.startswith("linux") and not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY")):
            raise InfraError("no display (DISPLAY / WAYLAND_DISPLAY unset): run under xvfb-run -a -s '-screen 0 1280x720x24'")
        if any(c.app == "modelview" for c in selected) and not build.exe("modelview").exists():
            raise InfraError(f"{build.exe('modelview')} missing (build the modelview target)")
        out = Path(args.out).resolve() if args.out else build.root / "render_check"
        out.mkdir(parents=True, exist_ok=True)
        maps = {c.map for c in selected if c.map}
        for m in sorted(maps):
            if not (TEST_MAPS / f"{m}.map").exists() and not (build.base / "maps" / f"{m}.gbsp").exists():
                raise InfraError(f"map {m}: neither tests/data/maps/render/{m}.map nor {rel(build.base)}/maps/{m}.gbsp "
                                 f"(cmake --build {args.build} --target content)")
        if not args.quiet:
            print(f"{TOOL}: {len(selected)} case(s), building test content in {rel(out / 'game')}", flush=True)
        game = build_test_content(build, out, maps, report, args.quiet)
    except UsageError as ex:
        print(f"{TOOL}: error: {ex}", file=sys.stderr)
        return finish(2, f"usage error: {ex}")
    except InfraError as ex:
        print(f"{TOOL}: error: {ex}", file=sys.stderr)
        return finish(2, f"infrastructure error: {ex}")

    case_file_rel = rel(args.case_file)
    perturb = [c.strip() for c in args.perturb.split(";") if c.strip()]
    by_name = {c.name: c for c in selected}
    first: dict[str, RunResult] = {}
    failed_run: set[str] = set()
    profile_info: dict[str, str] = {}

    def repro(case: Case) -> str:
        parts = ["python3", "tools/ci/render_check.py", "--build", rel(build.root), "--cases", case.name]
        if args.profile:
            parts += ["--profile", args.profile]
        if args.case_file != str(DEFAULT_CASES):
            parts += ["--case-file", rel(args.case_file)]
        if args.perturb:
            parts += ["--perturb", args.perturb]
        return " ".join(shlex.quote(p) for p in parts)

    # --- run -----------------------------------------------------------------
    for case in selected:
        cdir = out / "cases" / case.name
        for stale in ("actual.png", "diff.png", "same_as_diff.png"):
            (cdir / stale).unlink(missing_ok=True)
        runs: list[RunResult] = []
        for k in range(1, args.repeat + 1):
            r = run_case(case, build, game, out, k, perturb, args.timeout)
            runs.append(r)
        r = runs[0]
        first[case.name] = r
        if not profile_info and r.renderer:
            profile_info = renderer_info(r)
        if not args.quiet:
            print(f"  {case.name}: exit {r.exit_code}{' (timeout)' if r.timed_out else ''}, {r.duration:.1f} s", flush=True)
        loc = dict(file=case_file_rel, line=case.line, subsystem=case.subsystem, repro=repro(case))
        logp = rel(cdir / "log.txt")
        if r.timed_out:
            report.add("error", "timeout", f"{case.name}: client did not finish within {args.timeout:g} s; log {logp}", **loc)
        elif r.exit_code == 3:
            report.add("error", "gfx-validation", f"{case.name}: graphics validation errors under -gfxstrict "
                       f"(exit 3); log {logp}", expected="0 errors", actual=str(r.gfx_errors), **loc)
        elif r.exit_code != 0:
            report.add("error", "exit-code", f"{case.name}: client exit code {r.exit_code}; log {logp}",
                       expected="0", actual=str(r.exit_code), **loc)
        for e in r.errors[:5]:
            report.add("error", "error-log", f"{case.name}: error-level log line: {e}", **loc)
        if r.image is None:
            report.add("error", "no-screenshot", f"{case.name}: no screenshot written; log {logp}", **loc)
        elif r.image.shape[1] != case.size[0] or r.image.shape[0] != case.size[1]:
            report.add("error", "screenshot-size", f"{case.name}: screenshot size differs from the requested viewport",
                       expected=f"{case.size[0]}x{case.size[1]}", actual=f"{r.image.shape[1]}x{r.image.shape[0]}", **loc)
            r.ok = False
        if case.stats and not r.stats and r.ok:
            report.add("error", "world-stats", f"{case.name}: no world_stats line in the log; log {logp}", **loc)
            r.ok = False
        for k, rk in enumerate(runs[1:], start=2):
            if rk.image is None or r.image is None:
                continue
            # Masked rects (frame-time text) are excluded here as in the reference comparison.
            img_k = imgcmp.apply_masks(rk.image, r.image, case.masks) if case.masks and rk.image.shape == r.image.shape \
                else rk.image
            if img_k.shape != r.image.shape or not (img_k == r.image).all():
                m = imgcmp.compare(img_k, r.image) if img_k.shape == r.image.shape else None
                report.add("error", "nondeterministic", f"{case.name}: run {k} differs from run 1 (the frozen render "
                           f"must be bit-identical)", expected="identical",
                           actual=(f"max {m.max_abs}, {m.pixels_above} px > {m.threshold}" if m else "size differs"), **loc)
                r.ok = False
        if not r.ok:
            failed_run.add(case.name)
    report.counts["cases"] = len(selected)
    report.counts["runs"] = len(selected) * args.repeat

    if all(c.name in failed_run for c in selected) and any(first[c.name].no_window for c in selected):
        report.add("error", "infrastructure", "the client could not create a window (no GL 4.1 / display)",
                   file=case_file_rel, line=None)
        return finish(2, "infrastructure error: no window")

    # --- profile -------------------------------------------------------------
    auto_profile = profile_from_renderer(profile_info.get("backend"), profile_info.get("renderer"))
    profile = args.profile or auto_profile
    compare_only = False
    if not profile:
        report.skip("reference comparison", "renderer string not found in any client log")
        compare_only = True
        profile = "unknown"
    ref_dir = GOLDEN / profile
    have_refs = ref_dir.is_dir() and any(ref_dir.glob("*.png"))
    if not have_refs and not args.update:
        compare_only = True
        report.skip(f"reference comparison (profile {profile})",
                    f"no references in {rel(ref_dir)}; renderer: {profile_info.get('renderer', '?')}. Review "
                    f"<out>/cases/*/actual.png and create them with --profile {profile} --update --reason ...")
    meta_path = ref_dir / "profile.json"
    if have_refs and meta_path.exists() and profile_info:
        try:
            meta = json.loads(meta_path.read_text(encoding="utf-8"))
            if meta.get("renderer") != profile_info.get("renderer") or meta.get("version") != profile_info.get("version"):
                report.add("warning", "renderer-mismatch", f"profile {profile}: the references were made with a different "
                           f"renderer / driver version; small differences are expected",
                           file=rel(meta_path), line=None, expected=f"{meta.get('renderer')} | {meta.get('version')}",
                           actual=f"{profile_info.get('renderer')} | {profile_info.get('version')}")
        except (OSError, json.JSONDecodeError):
            pass

    # --- compare -------------------------------------------------------------
    results: list[dict[str, Any]] = []
    update_ok: list[str] = []
    for case in selected:
        r = first[case.name]
        cdir = out / "cases" / case.name
        loc = dict(file=case_file_rel, line=case.line, subsystem=case.subsystem, repro=repro(case))
        entry: dict[str, Any] = {"name": case.name, "purpose": case.purpose, "app": case.app, "map": case.map,
                                 "size": list(case.size), "exit_code": r.exit_code, "duration_s": round(r.duration, 2),
                                 "actual": rel(cdir / "actual.png") if r.image is not None else None,
                                 "log": rel(cdir / "log.txt"), "command": " ".join(shlex.quote(a) for a in r.argv),
                                 "repro": repro(case), "stats": r.stats, "problems": []}
        case_ok = case.name not in failed_run
        if r.image is not None:
            # Region assertions (on the actual image).
            region_fail = False
            for spec in case.regions:
                try:
                    rr = imgcmp.check_region(r.image, spec)
                except (ValueError, KeyError) as ex:
                    report.add("error", "region-spec", f"{case.name}: bad region assertion {spec}: {ex}", **loc)
                    region_fail = True
                    continue
                if not rr.ok:
                    region_fail = True
                    report.add("error", "region", f"{case.name}: region assertion '{rr.description}' ({rr.kind}) failed",
                               expected=rr.expected, actual=rr.actual, **loc)
            entry["regions_ok"] = not region_fail
            case_ok = case_ok and not region_fail
            # same_as: identical (or within tolerance) to another case's image.
            if case.same_as:
                other = first.get(case.same_as)
                if other is None or other.image is None:
                    report.add("error", "same-as", f"{case.name}: case {case.same_as} has no image to compare with", **loc)
                    case_ok = False
                elif other.image.shape != r.image.shape:
                    report.add("error", "same-as", f"{case.name}: size differs from {case.same_as}", **loc)
                    case_ok = False
                else:
                    tol = dict(case.same_as_tolerance)
                    m = imgcmp.compare(r.image, other.image, int(tol.pop("pixel_threshold", imgcmp.DEFAULT_THRESHOLD)))
                    viol = imgcmp.check_tolerance(m, tol)
                    entry["same_as"] = {"case": case.same_as, "metrics": m.to_dict(), "ok": not viol}
                    if viol:
                        imgcmp.save_rgb(imgcmp.diff_image(r.image, other.image, m.threshold), cdir / "same_as_diff.png",
                                        optimize=False)
                        report.add("error", "same-as", f"{case.name}: image differs from case {case.same_as} "
                                   f"(diff {rel(cdir / 'same_as_diff.png')})",
                                   expected="; ".join(f"{v[0]} {v[1]}" for v in viol),
                                   actual="; ".join(f"{v[0]} {v[2]}" for v in viol), **loc)
                        case_ok = False
            # Reference comparison.
            ref = ref_dir / f"{case.name}.png"
            entry["expected"] = rel(ref) if case.reference else None
            if case.reference and not compare_only:
                if not ref.exists():
                    if not args.update:
                        report.add("error", "missing-reference", f"{case.name}: no reference image for profile {profile}",
                                   expected=rel(ref), actual="missing", **loc)
                        case_ok = False
                else:
                    exp = imgcmp.load_rgb(ref)
                    if exp.shape != r.image.shape:
                        msg = (f"{case.name}: reference size differs", f"{exp.shape[1]}x{exp.shape[0]}",
                               f"{r.image.shape[1]}x{r.image.shape[0]}")
                        sev = "info" if args.update else "error"
                        report.add(sev, "reference-size", msg[0], expected=msg[1], actual=msg[2], **loc)
                        case_ok = case_ok and args.update
                    else:
                        tol = dict(case.tolerance)
                        thr = int(tol.pop("pixel_threshold", imgcmp.DEFAULT_THRESHOLD))
                        cmp_img = imgcmp.apply_masks(r.image, exp, case.masks) if case.masks else r.image
                        m = imgcmp.compare(cmp_img, exp, thr)
                        viol = imgcmp.check_tolerance(m, tol)
                        entry["metrics"] = m.to_dict()
                        entry["tolerance"] = case.tolerance
                        if m.max_abs > 0:
                            imgcmp.save_rgb(imgcmp.diff_image(cmp_img, exp, thr), cdir / "diff.png", optimize=False)
                            entry["diff"] = rel(cdir / "diff.png")
                        if viol:
                            sev = "info" if args.update else "error"
                            report.add(sev, "reference", f"{case.name}: differs from the {profile} reference "
                                       f"({case.purpose or 'see cases file'}); diff {rel(cdir / 'diff.png')}",
                                       expected="; ".join(f"{v[0]} {v[1]}" for v in viol),
                                       actual="; ".join(f"{v[0]} {v[2]}" for v in viol), **loc)
                            case_ok = case_ok and args.update
                        elif m.max_abs > 0:
                            report.add("info", "reference", f"{case.name}: within tolerance but not identical "
                                       f"(max {m.max_abs}, mean {m.mean_abs:.3f}, ssim {m.ssim:.5f})", **loc)
            if args.update and case.reference and case_ok and case.name not in failed_run:
                update_ok.append(case.name)
            elif args.update and case.reference:
                report.add("error", "update-refused", f"{case.name}: reference not written (the run or its region / "
                           f"same_as checks failed)", **loc)
        entry["ok"] = case_ok
        results.append(entry)

    # --- checks (culling) ----------------------------------------------------
    for chk in sel_checks:
        a, b = first.get(chk["pvs"]), first.get(chk["novis"])
        metric = chk.get("metric", "triangles")
        name = chk.get("name", f"{chk['pvs']} vs {chk['novis']}")
        ca = by_name[chk["pvs"]]
        loc = dict(file=case_file_rel, line=ca.line, subsystem="engine/render/world", repro=repro(ca))
        if not a or not b or metric not in a.stats or metric not in b.stats:
            report.add("error", "culling", f"{name}: world_stats {metric} missing (pvs {a.stats if a else None}, "
                       f"novis {b.stats if b else None})", **loc)
            continue
        va, vb = a.stats[metric], b.stats[metric]
        ratio = va / vb if vb else float("inf")
        limit = float(chk.get("max_ratio", 0.8))
        problems = []
        if a.stats.get("draw_all") != 0:
            problems.append("the PVS case drew everything (draw_all 1)")
        if b.stats.get("draw_all") != 1:
            problems.append("the r_novis case did not draw everything (draw_all 0)")
        if not ratio <= limit:
            problems.append(f"PVS {metric} {va} / r_novis {vb} = {ratio:.3f} > {limit}")
        results.append({"check": name, "type": "culling", "metric": metric, "pvs": va, "novis": vb,
                        "ratio": round(ratio, 4), "max_ratio": limit, "ok": not problems})
        report.counts["culling_ratio_x1000_" + chk["pvs"]] = int(round(ratio * 1000))
        if problems:
            report.add("error", "culling", f"{name}: culling does not remove geometry: " + "; ".join(problems),
                       expected=f"{metric} ratio <= {limit}", actual=f"{va}/{vb} = {ratio:.3f}", **loc)

    # --- update ----------------------------------------------------------------
    if args.update:
        if update_ok:
            ref_dir.mkdir(parents=True, exist_ok=True)
            for n in update_ok:
                imgcmp.save_rgb(first[n].image, ref_dir / f"{n}.png", optimize=True)
            meta = {"profile": profile, **profile_info, "updated": _dt.date.today().isoformat()}
            meta_path.write_text(json.dumps(meta, indent=2) + "\n", encoding="utf-8")
            append_changelog(profile, update_ok, args.reason.strip(), profile_info)
            report.counts["references_written"] = len(update_ok)
            print(f"{TOOL}: wrote {len(update_ok)} reference(s) to {rel(ref_dir)} and appended "
                  f"{rel(GOLDEN / 'CHANGELOG.md')}; commit them with a 'Golden-Update: <reason>' trailer and have "
                  f"the images reviewed")

    (out / "results.json").write_text(json.dumps({"profile": profile, "renderer": profile_info, "compare_only": compare_only,
                                                  "cases": results}, indent=1) + "\n", encoding="utf-8")
    n_fail = sum(1 for e in results if not e.get("ok", True))
    report.counts["failed"] = n_fail
    report.counts["passed"] = sum(1 for e in results if e.get("ok") and "name" in e)
    summary = (f"{len(selected)} case(s), profile {profile}{' (compare-only)' if compare_only else ''}, "
               f"{report.counts['passed']} passed, {n_fail} failed, {report.errors()} error finding(s); "
               f"results {rel(out / 'results.json')}")
    if report.errors():
        return finish(1, summary)
    if compare_only and not args.update:
        return finish(2, summary + "; no reference comparison")
    return finish(0, summary)


if __name__ == "__main__":
    sys.exit(main())
