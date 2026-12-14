#!/usr/bin/env python3
"""Source-based code coverage report (QA principles sections 2 and 15; Clang
-fprofile-instr-generate -fcoverage-mapping, linux-coverage preset).

Runs the selected ctest tests of a coverage build with LLVM_PROFILE_FILE set,
merges the raw profiles with llvm-profdata, and reports line / function /
region / branch coverage per first-party module (engine/<module>,
game/<dir>, tools/<tool>, apps/<app>; tests/ and third_party/ are excluded)
plus an HTML report. Report only: there is no coverage threshold.

Usage:
    python3 tools/ci/coverage.py                                  # build/linux-coverage, all tests
    python3 tools/ci/coverage.py --build build/linux-coverage \\
        --exclude-tests 'unit_(game|spells|netproto|netsim|pmove|replay)' \\
        --targets grim_tests_core,grim_tests_fs,...               # non-game run
    python3 tools/ci/coverage.py --build DIR --no-build --no-html --json out/coverage.json

Options:
  --build DIR           coverage build directory (default build/linux-coverage). If it has no
                        CMakeCache.txt it is configured with the linux-coverage preset (plus the
                        prebuilt SDL3 in /opt/sdl3 and ccache when present).
  --targets LIST        comma-separated targets to build (default: all). Use it to leave out
                        targets that do not build right now.
  --no-build            do not build; use the binaries as they are
  --tests REGEX         ctest -R (default: every test)
  --exclude-tests REGEX ctest -E
  -j N                  parallel build jobs and ctest jobs (default 3)
  --timeout S           ctest per-test timeout (default 900)
  --no-html             skip the HTML report (<build>/coverage/html/index.html)
  --keep-profraw        do not delete earlier raw profiles first (accumulate several runs)
  --json PATH           tools/ci output-contract report
  -q                    summary line only

Outputs in <build>/coverage/: profraw/*.profraw, merged.profdata, report.txt (llvm-cov report),
summary.json (per-module numbers), html/ (llvm-cov show).

Output: one info line per module "engine/core:0: [coverage] lines 90.4% ...", errors for
failed tests, "skipped:" lines for tests whose executables were not built, then
"coverage: OK (...)" or "coverage: FAIL (...)". Exit status: 0 ok, 1 tests failed, 2 usage or
infrastructure error (not a coverage build, llvm tools missing, configure/build failed, no
profile data).

Python >= 3.10, stdlib only.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_arch import Report  # noqa: E402  (shared output contract of the tools/ci checks)

TOOL = "coverage"
ROOT = Path(__file__).resolve().parents[2]
IGNORE_REGEX = r"(^|/)(third_party|tests|build[^/]*)/"
MODULE_ROOTS = ("engine", "game", "tools", "apps")


class InfraError(Exception):
    pass


def run(cmd: list[str], **kw) -> subprocess.CompletedProcess:
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def read_cmake_cache(build: Path) -> dict[str, str]:
    out: dict[str, str] = {}
    cache = build / "CMakeCache.txt"
    if cache.is_file():
        for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
            m = re.match(r"^([A-Za-z_][A-Za-z0-9_]*):[A-Z_]+=(.*)$", line)
            if m:
                out[m.group(1)] = m.group(2)
    return out


def llvm_tool(name: str, cache: dict[str, str]) -> str | None:
    """llvm-profdata / llvm-cov matching the compiler's major version."""
    cxx = cache.get("CMAKE_CXX_COMPILER", "")
    m = re.search(r"-(\d+)(?:\.exe)?$", cxx)
    candidates = []
    if m:
        candidates.append(f"{name}-{m.group(1)}")
    ver = cache.get("CMAKE_CXX_COMPILER_VERSION", "")
    if ver:
        candidates.append(f"{name}-{ver.split('.')[0]}")
    candidates += [f"{name}-18", name]
    for c in candidates:
        p = shutil.which(c)
        if p:
            return p
    return None


def module_of(path: str) -> str | None:
    """engine/core/math.cpp -> engine/core; tools/grimc/x.cpp -> tools/grimc; None = not first-party."""
    rel = path.replace("\\", "/")
    root = ROOT.as_posix().rstrip("/") + "/"
    if rel.startswith(root):
        rel = rel[len(root):]
    elif os.path.isabs(rel):
        return None
    parts = rel.split("/")
    if len(parts) >= 3 and parts[0] in MODULE_ROOTS:
        return f"{parts[0]}/{parts[1]}"
    return None


def pct(covered: int, count: int) -> float:
    return 100.0 * covered / count if count else 100.0


def configure(build: Path, jobs: int, rep: Report) -> None:
    cmd = ["cmake", "--preset", "linux-coverage", "-B", str(build)]
    if Path("/opt/sdl3").is_dir():
        cmd += ["-DGRIM_USE_SYSTEM_SDL3=ON", "-DCMAKE_PREFIX_PATH=/opt/sdl3"]
    if shutil.which("ccache"):
        cmd += ["-DCMAKE_C_COMPILER_LAUNCHER=ccache", "-DCMAKE_CXX_COMPILER_LAUNCHER=ccache"]
    p = run(cmd, cwd=ROOT)
    if p.returncode != 0:
        raise InfraError(f"configure failed: {' '.join(cmd)}\n{(p.stdout + p.stderr)[-2000:]}")
    rep.count("configured", 1)


def build_targets(build: Path, targets: list[str], jobs: int) -> None:
    cmd = ["cmake", "--build", str(build), "-j", str(jobs)]
    for t in targets:
        cmd += ["--target", t]
    p = run(cmd, cwd=ROOT)
    if p.returncode != 0:
        errs = [ln for ln in (p.stdout + p.stderr).splitlines() if "error" in ln.lower()][:20]
        raise InfraError(f"build failed: {' '.join(cmd)}\n" + "\n".join(errs))


def ctest_selection(build: Path, args) -> list[dict]:
    cmd = ["ctest", "--test-dir", str(build), "--show-only=json-v1"]
    if args.tests:
        cmd += ["-R", args.tests]
    if args.exclude_tests:
        cmd += ["-E", args.exclude_tests]
    p = run(cmd, cwd=ROOT)
    if p.returncode != 0:
        raise InfraError(f"ctest --show-only failed: {(p.stdout + p.stderr)[-1000:]}")
    return json.loads(p.stdout).get("tests", [])


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", default="build/linux-coverage")
    ap.add_argument("--targets", default="")
    ap.add_argument("--no-build", action="store_true")
    ap.add_argument("--tests", default="")
    ap.add_argument("--exclude-tests", default="")
    ap.add_argument("-j", "--jobs", type=int, default=3)
    ap.add_argument("--timeout", type=int, default=900)
    ap.add_argument("--no-html", action="store_true")
    ap.add_argument("--keep-profraw", action="store_true")
    ap.add_argument("--json", default=None)
    ap.add_argument("-q", "--quiet", action="store_true")
    try:
        args = ap.parse_args(argv)
    except SystemExit as ex:
        return 0 if ex.code == 0 else 2

    rep = Report(TOOL)
    build = Path(args.build)
    if not build.is_absolute():
        build = (Path.cwd() / build).resolve()
    build_rel = os.path.relpath(build, ROOT).replace("\\", "/") if build.is_relative_to(ROOT) else str(build)
    repro_base = f"python3 tools/ci/coverage.py --build {build_rel}"

    def infra(msg: str) -> int:
        rep.add("coverage-infra", msg.splitlines()[0], severity="error", subsystem="tools/ci",
                actual="\n".join(msg.splitlines()[1:]) or None, repro=repro_base)
        rep.finish(f"infrastructure error: {msg.splitlines()[0]}", args.json, args.quiet)
        return 2

    try:
        if not (build / "CMakeCache.txt").is_file():
            if args.no_build:
                return infra(f"{build_rel} is not configured (no CMakeCache.txt) and --no-build was given")
            configure(build, args.jobs, rep)
        cache = read_cmake_cache(build)
        if cache.get("GRIM_COVERAGE", "").upper() not in ("ON", "1", "TRUE", "YES"):
            return infra(f"{build_rel} is not a coverage build (GRIM_COVERAGE is not ON; use the linux-coverage preset)")
        profdata = llvm_tool("llvm-profdata", cache)
        llvm_cov = llvm_tool("llvm-cov", cache)
        if not profdata or not llvm_cov:
            return infra("llvm-profdata / llvm-cov not found (install llvm-18: llvm-profdata-18, llvm-cov-18)")
        if not args.no_build:
            build_targets(build, [t for t in args.targets.split(",") if t], args.jobs)
        tests = ctest_selection(build, args)
    except InfraError as ex:
        return infra(str(ex))
    if not tests:
        return infra("no ctest test matches the selection")

    out_dir = build / "coverage"
    raw_dir = out_dir / "profraw"
    if raw_dir.is_dir() and not args.keep_profraw:
        shutil.rmtree(raw_dir)
    raw_dir.mkdir(parents=True, exist_ok=True)
    # Stale default-location profiles (GRIM_COVERAGE_PROFILE_FILE) are not ours either.
    env = dict(os.environ)
    env["LLVM_PROFILE_FILE"] = str(raw_dir / "%m-%p.profraw")

    # Executables of the selected tests (built ones only; the rest are reported as skipped).
    objects: list[str] = []
    selected_names = []
    for t in tests:
        cmd = t.get("command") or []
        name = t.get("name", "?")
        exe = Path(cmd[0]) if cmd else None
        if exe is None or not exe.is_file():
            rep.skip(f"ctest {name}", f"executable {exe} not built")
            continue
        selected_names.append(name)
        if str(exe) not in objects:
            objects.append(str(exe))
    if not selected_names:
        return infra("none of the selected tests has a built executable")
    names_rx = "^(" + "|".join(re.escape(n) for n in selected_names) + ")$"
    ctest_cmd = ["ctest", "--test-dir", str(build), "-R", names_rx, "-j", str(args.jobs), "--timeout",
                 str(args.timeout), "--output-on-failure"]
    p = subprocess.run(ctest_cmd, cwd=ROOT, env=env, capture_output=True, text=True)
    log = p.stdout + p.stderr
    (out_dir / "ctest.log").write_text(log, encoding="utf-8")
    failed = re.findall(r"^\s*\d+\s*-\s*(\S+)\s*\((Failed|SEGFAULT|Subprocess aborted|Timeout|Exception|"
                        r"Child aborted|[^)]*)\)", log.split("The following tests FAILED:")[-1], re.M) \
        if "The following tests FAILED:" in log else []
    for name, why in failed:
        rep.add("coverage-test-failed", f"ctest {name} {why}: coverage of this run is incomplete", severity="error",
                subsystem="tests", repro=f"ctest --test-dir {build_rel} -R '^{name}$' --output-on-failure")
    rep.count("tests_run", len(selected_names))
    rep.count("tests_failed", len(failed))

    raws = sorted(raw_dir.glob("*.profraw"))
    if not raws:
        return infra(f"no raw profiles were written to {raw_dir} (is LLVM_PROFILE_FILE honoured?)")
    merged = out_dir / "merged.profdata"
    pm = run([profdata, "merge", "-sparse", *map(str, raws), "-o", str(merged)])
    if pm.returncode != 0:
        return infra(f"llvm-profdata merge failed\n{pm.stderr[-2000:]}")

    obj_args = [objects[0]] + [a for o in objects[1:] for a in ("-object", o)]
    common = ["-instr-profile", str(merged), "-ignore-filename-regex", IGNORE_REGEX]
    ex = run([llvm_cov, "export", "-summary-only", *common, *obj_args])
    if ex.returncode != 0:
        return infra(f"llvm-cov export failed\n{ex.stderr[-2000:]}")
    data = json.loads(ex.stdout)
    rep_txt = run([llvm_cov, "report", *common, *obj_args])
    (out_dir / "report.txt").write_text(rep_txt.stdout, encoding="utf-8")

    kinds = ("lines", "functions", "regions", "branches")
    modules: dict[str, dict[str, list[int]]] = {}
    total = {k: [0, 0] for k in kinds}
    other_files = 0
    for f in data.get("data", [{}])[0].get("files", []):
        mod = module_of(f["filename"])
        if mod is None:
            other_files += 1
            continue
        m = modules.setdefault(mod, {k: [0, 0] for k in kinds} | {"files": [0, 0]})
        m["files"][0] += 1
        for k in kinds:
            s = f["summary"].get(k, {})
            m[k][0] += int(s.get("covered", 0))
            m[k][1] += int(s.get("count", 0))
            total[k][0] += int(s.get("covered", 0))
            total[k][1] += int(s.get("count", 0))

    summary = {"build": build_rel, "tests": selected_names, "objects": [os.path.relpath(o, ROOT) for o in objects],
               "modules": {}, "total": {}}
    for mod in sorted(modules):
        m = modules[mod]
        summary["modules"][mod] = {k: {"covered": m[k][0], "count": m[k][1], "percent": round(pct(*m[k]), 2)}
                                   for k in kinds} | {"files": m["files"][0]}
        msg = (f"lines {pct(*m['lines']):.1f}% ({m['lines'][0]}/{m['lines'][1]}), functions "
               f"{pct(*m['functions']):.1f}%, regions {pct(*m['regions']):.1f}%, branches {pct(*m['branches']):.1f}% "
               f"({m['files'][0]} files)")
        rep.add("coverage", msg, file=mod, severity="info", subsystem=mod)
        for k in kinds:
            rep.count(f"{k}_covered.{mod}", m[k][0])
            rep.count(f"{k}_total.{mod}", m[k][1])
    summary["total"] = {k: {"covered": total[k][0], "count": total[k][1], "percent": round(pct(*total[k]), 2)}
                        for k in kinds}
    # First-party modules with sources that no selected test executable links: they are not in
    # the numbers above at all (not "0%"), so say so explicitly.
    unmeasured = []
    for top in MODULE_ROOTS:
        base = ROOT / top
        if not base.is_dir():
            continue
        for d in sorted(p for p in base.iterdir() if p.is_dir()):
            mod = f"{top}/{d.name}"
            if mod in modules:
                continue
            if any(d.rglob("*.cpp")) or any(d.rglob("*.c")):
                unmeasured.append(mod)
                rep.skip(mod, "no selected test executable links it: not measured (absent from the totals)")
    summary["unmeasured_modules"] = unmeasured
    rep.count("modules_unmeasured", len(unmeasured))
    (out_dir / "summary.json").write_text(json.dumps(summary, indent=1) + "\n", encoding="utf-8")
    for k in kinds:
        rep.count(f"{k}_covered", total[k][0])
        rep.count(f"{k}_total", total[k][1])

    if not args.no_html:
        html = out_dir / "html"
        if html.is_dir():
            shutil.rmtree(html)
        ph = run([llvm_cov, "show", "-format=html", "-output-dir", str(html), "-show-line-counts-or-regions",
                  *common, *obj_args])
        if ph.returncode != 0:
            rep.skip("HTML report", f"llvm-cov show failed: {ph.stderr[-300:]}")
    else:
        rep.skip("HTML report", "--no-html")

    tl = total["lines"]
    summ = (f"{len(modules)} modules ({len(unmeasured)} not measured), lines {pct(*tl):.1f}% ({tl[0]}/{tl[1]}), functions "
            f"{pct(*total['functions']):.1f}%, regions {pct(*total['regions']):.1f}%, branches "
            f"{pct(*total['branches']):.1f}%; {len(selected_names)} tests, {len(failed)} failed; "
            f"{os.path.relpath(out_dir, ROOT) if out_dir.is_relative_to(ROOT) else out_dir}/")
    return rep.finish(summ, args.json, args.quiet)


if __name__ == "__main__":
    sys.exit(main())
