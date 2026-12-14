#!/usr/bin/env python3
"""Micro-benchmark driver (QA principles section 10; tests/bench/README.md).

Runs the benchmark executables of an optimized build (grim_bench, and
grim_client_bench when the build has the client), writes one results JSON and
optionally compares it with a baseline.

Usage:
    python3 tools/ci/bench.py --build build/linux-release [--repeat 3] [--out results.json]
    python3 tools/ci/bench.py --build build/linux-release --repeat 3 \\
        --compare tests/bench/baselines/dev-vm.json [--informational]
    python3 tools/ci/bench.py --build build/linux-release --repeat 3 \\
        --update-baseline tests/bench/baselines/dev-vm.json      # needs a Golden-Update trailer
    python3 tools/ci/bench.py --build build/dev --filter '^collision/' --samples 5

Options:
  --build DIR          build directory (bin/grim_bench[.exe] inside; multi-config: --config)
  --config NAME        multi-config generators (Visual Studio): look in bin/NAME/ (default Release)
  --exe NAME           run only this executable (grim_bench, grim_client_bench; repeatable)
  --filter REGEX       benchmarks to run (passed to the executables, ECMAScript regex search)
  --samples N          samples per benchmark (default 15)
  --min-time S         seconds per sample (default 0.1)
  --repeat K           run every executable K times and keep, per benchmark, the run with the
                       lowest median (default 1; use 3 or more for comparisons)
  --out PATH           write the merged results JSON (default <build>/bench/results.json)
  --compare BASELINE   compare medians with a baseline results file (see "Comparison")
  --threshold PCT      default regression threshold in percent (default: the baseline's
                       "default_threshold_pct", else 10); per-benchmark overrides in the
                       baseline's "thresholds_pct" always win
  --informational      never fail: regressions and benchmark errors become warnings, exit 0
                       (CI runners: shared, virtualised hardware); infrastructure errors still exit 2
  --update-baseline P  write the results as baseline P, keeping its thresholds_pct /
                       default_threshold_pct / notes (commit needs a Golden-Update trailer,
                       tools/ci/check_goldens.py; never update a baseline to hide a regression)
  --force              run on a Debug / sanitizer / coverage / fuzz build anyway (numbers are
                       not comparable; the results are marked "forced")
  --timeout S          per executable run (default 1800)
  --json PATH          tools/ci output-contract report
  -q, --quiet          no per-benchmark info lines

Comparison: for each benchmark in both files, change = median / baseline median - 1.
The noise estimate is sqrt(cv_base^2 + cv_cur^2) (the coefficients of variation of
the samples of both runs; with --repeat, the larger of that and the run-to-run spread
of the medians). A benchmark regresses when change > threshold + noise; it improved
when change < -(threshold + noise). Comparing results from different CPU models,
compilers or build types is reported as a warning (the numbers are not comparable).

Output: one line per finding "path:line: [check] message" (path = the benchmark's
source file), then "bench: OK (summary)" or "bench: FAIL (summary)". Exit status:
0 ok, 1 regressions / benchmark errors (not with --informational), 2 usage or
infrastructure error (build or executable missing, refused build type, bad baseline).

Python >= 3.10, stdlib only.
"""
from __future__ import annotations

import argparse
import json
import math
import os
import re
import shlex
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_arch import Report  # noqa: E402  (shared output contract of the tools/ci checks)

TOOL = "bench"
ROOT = Path(__file__).resolve().parents[2]
BENCH_DIR = ROOT / "tests" / "bench"
EXE_SUFFIX = ".exe" if os.name == "nt" else ""
EXECUTABLES = ("grim_bench", "grim_client_bench")
RESULTS_SCHEMA = "grim-bench-results-1"
DEFAULT_THRESHOLD_PCT = 10.0


class InfraError(Exception):
    """Usage or infrastructure problem: exit 2."""


# ---------------------------------------------------------------------------
# Build inspection
# ---------------------------------------------------------------------------
def read_cmake_cache(build: Path) -> dict[str, str]:
    cache = build / "CMakeCache.txt"
    out: dict[str, str] = {}
    if not cache.is_file():
        return out
    for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
        m = re.match(r"^([A-Za-z_][A-Za-z0-9_]*):[A-Z_]+=(.*)$", line)
        if m:
            out[m.group(1)] = m.group(2)
    return out


def truthy(v: str | None) -> bool:
    return (v or "").strip().upper() in ("1", "ON", "YES", "TRUE", "Y")


def build_refusal(cache: dict[str, str], config: str | None) -> str | None:
    """Why this build must not be used for timings (None = fine)."""
    multi = bool(cache.get("CMAKE_CONFIGURATION_TYPES"))
    build_type = (config if multi else cache.get("CMAKE_BUILD_TYPE", "")) or ""
    if build_type.lower() == "debug":
        return f"build type is {build_type} (unoptimized)"
    if build_type == "" and not multi:
        return "CMAKE_BUILD_TYPE is empty (no optimization flags)"
    if cache.get("GRIM_SANITIZE", "").strip():
        return f"sanitizer build (GRIM_SANITIZE={cache['GRIM_SANITIZE']})"
    if truthy(cache.get("GRIM_COVERAGE")):
        return "coverage build (GRIM_COVERAGE=ON)"
    if truthy(cache.get("GRIM_FUZZ")):
        return "fuzz build (GRIM_FUZZ=ON: ASan/UBSan + sancov instrumentation)"
    return None


def context_refusal(ctx: dict) -> str | None:
    """Second guard on what the executable itself reports."""
    if ctx.get("sanitized"):
        return "the executable reports a sanitizer build"
    if ctx.get("coverage"):
        return "the executable reports a coverage build"
    if ctx.get("fuzz"):
        return "the executable reports a fuzz build"
    if str(ctx.get("build_type", "")).lower() == "debug":
        return "the executable reports a Debug build"
    return None


def find_exe(build: Path, name: str, config: str | None) -> Path | None:
    candidates = [build / "bin" / (name + EXE_SUFFIX)]
    if config:
        candidates.insert(0, build / "bin" / config / (name + EXE_SUFFIX))
    for c in candidates:
        if c.is_file():
            return c
    return None


def git_state() -> tuple[str, bool]:
    try:
        sha = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT, capture_output=True, text=True,
                             timeout=30).stdout.strip()
        dirty = bool(subprocess.run(["git", "status", "--porcelain", "--untracked-files=no"], cwd=ROOT,
                                    capture_output=True, text=True, timeout=60).stdout.strip())
        return sha, dirty
    except (OSError, subprocess.SubprocessError):
        return "", False


def bench_sources() -> dict[str, tuple[str, int]]:
    """Benchmark name -> (repo-relative source file, line) of its GRIM_BENCHMARK."""
    out: dict[str, tuple[str, int]] = {}
    rx = re.compile(r'GRIM_BENCHMARK\s*\(\s*\w+\s*,\s*"([^"]+)"')
    for path in sorted(BENCH_DIR.rglob("*.cpp")):
        rel = path.relative_to(ROOT).as_posix()
        for i, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            m = rx.search(line)
            if m:
                out.setdefault(m.group(1), (rel, i))
    return out


# ---------------------------------------------------------------------------
# Running and merging
# ---------------------------------------------------------------------------
def run_exe(exe: Path, args: argparse.Namespace, env: dict[str, str]) -> tuple[dict | None, str, int]:
    with tempfile.TemporaryDirectory(prefix="grim_bench_") as tmp:
        out_json = Path(tmp) / "out.json"
        cmd = [str(exe), "--samples", str(args.samples), "--min-time", str(args.min_time), "--json", str(out_json),
               "--quiet"]
        if args.filter:
            cmd += ["--filter", args.filter]
        try:
            p = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, timeout=args.timeout)
        except subprocess.TimeoutExpired:
            return None, f"timed out after {args.timeout} s", -1
        log = (p.stdout + p.stderr).strip()
        if p.returncode == 2 and "no benchmark matches" in log:
            return {"context": {}, "benchmarks": []}, log, 0
        if not out_json.is_file():
            return None, log or f"exit code {p.returncode}, no JSON written", p.returncode
        try:
            doc = json.loads(out_json.read_text(encoding="utf-8"))
        except json.JSONDecodeError as ex:
            return None, f"invalid JSON from {exe.name}: {ex}", p.returncode
        return doc, log, p.returncode


def flatten(entry: dict, exe: str) -> dict:
    st = entry["ns_per_op"]
    out = {
        "exe": exe,
        "workload": entry.get("workload", ""),
        "median_ns": st["median"],
        "mean_ns": st["mean"],
        "p95_ns": st["p95"],
        "p99_ns": st["p99"],
        "min_ns": st["min"],
        "max_ns": st["max"],
        "stddev_ns": st["stddev"],
        "cv": st["cv"],
        "iterations": entry.get("iterations"),
        "samples": entry.get("samples"),
        "engine_allocs_per_op": entry.get("engine_allocs_per_op", 0.0),
        "new_allocs_per_op": entry.get("new_allocs_per_op", 0.0),
    }
    for k in ("items_per_op", "ns_per_item_median", "bytes_per_op", "mb_per_s_median"):
        if k in entry:
            out[k] = entry[k]
    return out


def merge_runs(runs: list[dict], exe: str) -> tuple[dict, dict, dict]:
    """Per benchmark: keep the run with the lowest median; record every median."""
    benches: dict[str, dict] = {}
    skipped: dict[str, str] = {}
    errors: dict[str, str] = {}
    medians: dict[str, list[float]] = {}
    cvs: dict[str, list[float]] = {}
    for doc in runs:
        for e in doc.get("benchmarks", []):
            name = e["name"]
            if "error" in e:
                errors[name] = e["error"]
                continue
            if "skipped" in e:
                skipped[name] = e["skipped"]
                continue
            flat = flatten(e, exe)
            medians.setdefault(name, []).append(flat["median_ns"])
            cvs.setdefault(name, []).append(flat["cv"])
            if name not in benches or flat["median_ns"] < benches[name]["median_ns"]:
                benches[name] = flat
    for name, b in benches.items():
        ms = medians[name]
        b["medians_ns"] = ms
        b["runs"] = len(ms)
        b["run_spread"] = (max(ms) - min(ms)) / min(ms) if len(ms) > 1 and min(ms) > 0 else 0.0
        b["cv_max"] = max(cvs[name])
    return benches, skipped, errors


def load_results(path: Path) -> dict:
    try:
        doc = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as ex:
        raise InfraError(f"cannot read {path}: {ex}") from ex
    if doc.get("schema") != RESULTS_SCHEMA or not isinstance(doc.get("benchmarks"), dict):
        raise InfraError(f"{path} is not a {RESULTS_SCHEMA} results/baseline file")
    return doc


def noise_of(b: dict) -> float:
    cv = float(b.get("cv_max", b.get("cv", 0.0)) or 0.0)
    return max(cv, float(b.get("run_spread", 0.0) or 0.0))


def fmt_ns(ns: float) -> str:
    if ns >= 1e6:
        return f"{ns / 1e6:.3f} ms"
    if ns >= 1e3:
        return f"{ns / 1e3:.3f} us"
    return f"{ns:.2f} ns"


def compare(rep: Report, cur: dict, base: dict, args: argparse.Namespace, sources: dict, filter_rx) -> None:
    default_thr = args.threshold if args.threshold is not None else float(
        base.get("default_threshold_pct", DEFAULT_THRESHOLD_PCT))
    overrides = base.get("thresholds_pct", {}) or {}
    sev_fail = "warning" if args.informational else "error"
    # Comparability of the two runs.
    for key, label in (("cpu_model", "CPU model"), ("compiler", "compiler"),
                       ("compiler_version", "compiler version"), ("build_type", "build type")):
        b = (base.get("machine", {}) | base.get("build", {})).get(key)
        c = (cur.get("machine", {}) | cur.get("build", {})).get(key)
        if b != c:
            rep.add("bench-baseline-mismatch", f"baseline {label} differs: '{b}' vs '{c}' (numbers are not comparable)",
                    file=args.compare_rel, severity="warning", subsystem="tests/bench", expected=str(b), actual=str(c))
    regressions = improvements = compared = 0
    for name in sorted(set(base["benchmarks"]) | set(cur["benchmarks"])):
        src, line = sources.get(name, (None, None))
        b = base["benchmarks"].get(name)
        c = cur["benchmarks"].get(name)
        if b is None:
            rep.add("bench-new", f"{name}: not in the baseline (new benchmark)", file=src, line=line,
                    severity="info", subsystem="tests/bench")
            continue
        if c is None:
            if filter_rx is None or filter_rx.search(name):
                exe = b.get("exe", "")
                rep.add("bench-missing", f"{name}: in the baseline but not in this run ({exe} not run, "
                        "benchmark removed or failed)", file=src, line=line, severity="warning",
                        subsystem="tests/bench")
            continue
        compared += 1
        thr = float(overrides.get(name, default_thr)) / 100.0
        noise = math.sqrt(noise_of(b) ** 2 + noise_of(c) ** 2)
        change = c["median_ns"] / b["median_ns"] - 1.0 if b["median_ns"] > 0 else 0.0
        limit = thr + noise
        detail = (f"median {fmt_ns(c['median_ns'])} vs baseline {fmt_ns(b['median_ns'])} ({change * 100:+.1f}%), "
                  f"threshold {thr * 100:.1f}% + noise {noise * 100:.1f}%")
        repro = (f"python3 tools/ci/bench.py --build {shlex.quote(args.build_rel)} --filter "
                 f"{shlex.quote('^' + re.escape(name) + '$')} --repeat 3 --compare {shlex.quote(args.compare_rel)}")
        rep.count("bench_change_pct." + name, int(round(change * 100)))
        if change > limit:
            regressions += 1
            rep.add("bench-regression", f"{name}: slower: {detail}", file=src, line=line, severity=sev_fail,
                    subsystem="tests/bench", expected=f"<= {b['median_ns'] * (1 + limit):.4g} ns",
                    actual=f"{c['median_ns']:.4g} ns", repro=repro)
        elif change < -limit:
            improvements += 1
            rep.add("bench-improvement", f"{name}: faster: {detail} (update the baseline with a Golden-Update "
                    "trailer once confirmed)", file=src, line=line, severity="info", subsystem="tests/bench",
                    repro=repro)
        elif not args.quiet:
            rep.add("bench-unchanged", f"{name}: within noise: {detail}", file=src, line=line, severity="info",
                    subsystem="tests/bench")
    rep.count("compared", compared)
    rep.count("regressions", regressions)
    rep.count("improvements", improvements)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", required=True)
    ap.add_argument("--config", default=None)
    ap.add_argument("--exe", action="append", choices=EXECUTABLES)
    ap.add_argument("--filter", default="")
    ap.add_argument("--samples", type=int, default=15)
    ap.add_argument("--min-time", type=float, default=0.1)
    ap.add_argument("--repeat", type=int, default=1)
    ap.add_argument("--out", default=None)
    ap.add_argument("--compare", default=None)
    ap.add_argument("--threshold", type=float, default=None)
    ap.add_argument("--informational", action="store_true")
    ap.add_argument("--update-baseline", default=None)
    ap.add_argument("--force", action="store_true")
    ap.add_argument("--timeout", type=float, default=1800.0)
    ap.add_argument("--json", default=None)
    ap.add_argument("-q", "--quiet", action="store_true")
    try:
        args = ap.parse_args(argv)
    except SystemExit as ex:
        return 0 if ex.code == 0 else 2

    rep = Report(TOOL)

    def infra(msg: str, **kw) -> int:
        rep.add("bench-infra", msg, severity="error", subsystem="tests/bench", **kw)
        rep.finish(f"infrastructure error: {msg}", args.json)
        return 2

    if args.repeat < 1 or args.samples < 1 or not (args.min_time > 0):
        return infra("--repeat, --samples and --min-time must be positive")
    filter_rx = None
    if args.filter:
        try:
            filter_rx = re.compile(args.filter)
        except re.error as ex:
            return infra(f"bad --filter regex: {ex}")
    build = Path(args.build)
    if not build.is_absolute():
        build = (Path.cwd() / build).resolve()
    args.build_rel = os.path.relpath(build, ROOT).replace("\\", "/") if build.is_relative_to(ROOT) else str(build)
    args.compare_rel = None
    if args.compare:
        cp = Path(args.compare).resolve()
        args.compare_rel = os.path.relpath(cp, ROOT).replace("\\", "/") if cp.is_relative_to(ROOT) else str(cp)
    if not build.is_dir():
        return infra(f"build directory {build} does not exist", repro=f"cmake --preset linux-release -B {args.build}")
    cache = read_cmake_cache(build)
    config = args.config or ("Release" if cache.get("CMAKE_CONFIGURATION_TYPES") else None)
    refusal = build_refusal(cache, config) if cache else None
    if not cache:
        rep.skip("CMakeCache.txt check", f"no CMakeCache.txt in {build}; relying on what the executables report")
    if refusal and not args.force:
        return infra(f"refusing to benchmark {args.build_rel}: {refusal}; use an optimized build "
                     "(linux-release, dev) or --force", repro=f"cmake --preset linux-release -B build/linux-release")

    baseline = None
    if args.compare:
        try:
            baseline = load_results(Path(args.compare))
        except InfraError as ex:
            return infra(str(ex))

    names = args.exe or list(EXECUTABLES)
    exes: list[tuple[str, Path]] = []
    for n in names:
        p = find_exe(build, n, config)
        if p is None:
            if n == "grim_client_bench" and not truthy(cache.get("GRIM_BUILD_CLIENT", "ON")):
                rep.skip(n, "build has GRIM_BUILD_CLIENT=OFF")
            else:
                rep.skip(n, f"{n}{EXE_SUFFIX} not found in {args.build_rel}/bin (build it: cmake --build "
                            f"{args.build_rel} --target {n})")
            continue
        exes.append((n, p))
    if not exes:
        return infra(f"no benchmark executable in {args.build_rel}/bin", repro=f"cmake --build {args.build_rel} "
                     "--target grim_bench grim_client_bench")

    sha, dirty = git_state()
    env = dict(os.environ)
    if sha:
        env["GRIM_BENCH_GIT_SHA"] = sha + ("-dirty" if dirty else "")
    sources = bench_sources()

    all_benches: dict[str, dict] = {}
    all_skipped: dict[str, str] = {}
    all_errors: dict[str, str] = {}
    context: dict = {}
    loads: list[float] = []
    for exe_name, exe in exes:
        runs = []
        for k in range(args.repeat):
            doc, log, rc = run_exe(exe, args, env)
            if doc is None:
                all_errors[f"{exe_name} (run {k + 1})"] = log[-2000:]
                src = None
                rep.add("bench-crash", f"{exe_name} run {k + 1} failed: {log[-500:]}", file=src,
                        severity="warning" if args.informational else "error", subsystem="tests/bench",
                        repro=f"{shlex.quote(str(exe))} --samples {args.samples} --min-time {args.min_time}")
                continue
            ctx = doc.get("context", {})
            if ctx:
                why = context_refusal(ctx)
                if why and not args.force:
                    return infra(f"refusing {exe_name}: {why}; use an optimized build or --force")
                if not context:
                    context = ctx
                for key in ("loadavg_1m_before", "loadavg_1m_after"):
                    if isinstance(ctx.get(key), (int, float)) and ctx[key] >= 0:
                        loads.append(float(ctx[key]))
            runs.append(doc)
        benches, skipped, errors = merge_runs(runs, exe_name)
        all_benches.update(benches)
        all_skipped.update(skipped)
        all_errors.update(errors)

    results = {
        "schema": RESULTS_SCHEMA,
        "created_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "repeat": args.repeat,
        "samples": args.samples,
        "min_time_s": args.min_time,
        "filter": args.filter,
        "forced": bool(refusal and args.force),
        "build": {
            "dir": args.build_rel,
            "build_type": context.get("build_type", cache.get("CMAKE_BUILD_TYPE", "")),
            "cxx_flags": context.get("cxx_flags", ""),
            "compiler": context.get("compiler", ""),
            "compiler_version": context.get("compiler_version", ""),
            "ndebug": context.get("ndebug"),
            "sanitize": context.get("sanitize", cache.get("GRIM_SANITIZE", "")),
            "coverage": context.get("coverage"),
            "fuzz": context.get("fuzz"),
        },
        "machine": {
            "cpu_model": context.get("cpu_model", ""),
            "cpu_logical_cores": context.get("cpu_logical_cores"),
            "cpu_governor": context.get("cpu_governor", ""),
            "os": context.get("os", ""),
            "host": context.get("host", ""),
            "loadavg_1m_min": min(loads) if loads else None,
            "loadavg_1m_max": max(loads) if loads else None,
        },
        "git": {"sha": sha, "dirty": dirty},
        "benchmarks": dict(sorted(all_benches.items())),
        "skipped": dict(sorted(all_skipped.items())),
        "errors": dict(sorted(all_errors.items())),
    }

    sev_fail = "warning" if args.informational else "error"
    for name, why in sorted(all_skipped.items()):
        rep.skip(name, why)
    for name, why in sorted(all_errors.items()):
        if " (run " in name:
            continue  # already reported as bench-crash
        src, line = sources.get(name, (None, None))
        rep.add("bench-error", f"{name}: {why}", file=src, line=line, severity=sev_fail, subsystem="tests/bench",
                repro=f"{args.build_rel}/bin/<exe> --filter {shlex.quote('^' + re.escape(name) + '$')}")
    if not args.quiet and baseline is None:
        for name, b in results["benchmarks"].items():
            src, line = sources.get(name, (None, None))
            extra = ""
            if args.repeat > 1:
                extra = f", run-to-run spread {b['run_spread'] * 100:.1f}%"
            allocs = b["engine_allocs_per_op"] + b["new_allocs_per_op"]
            rep.add("bench-result", f"{name}: median {fmt_ns(b['median_ns'])}, p95 {fmt_ns(b['p95_ns'])}, "
                    f"cv {b['cv'] * 100:.1f}%{extra}, allocs/op {allocs:.3g}", file=src, line=line,
                    severity="info", subsystem="tests/bench")

    if baseline is not None:
        compare(rep, results, baseline, args, sources, filter_rx)

    out = Path(args.out) if args.out else build / "bench" / "results.json"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(results, indent=1) + "\n", encoding="utf-8")
    if args.update_baseline:
        bp = Path(args.update_baseline)
        doc = dict(results)
        if bp.is_file():
            try:
                old = json.loads(bp.read_text(encoding="utf-8"))
            except json.JSONDecodeError:
                old = {}
            for key in ("default_threshold_pct", "thresholds_pct", "notes"):
                if key in old:
                    doc[key] = old[key]
        doc.setdefault("default_threshold_pct", DEFAULT_THRESHOLD_PCT)
        doc.setdefault("thresholds_pct", {})
        bp.parent.mkdir(parents=True, exist_ok=True)
        bp.write_text(json.dumps(doc, indent=1) + "\n", encoding="utf-8")
        rep.add("bench-baseline-written", f"baseline written to {bp} (commit it with a Golden-Update trailer)",
                file=None, severity="info", subsystem="tests/bench")

    rep.count("benchmarks", len(all_benches))
    rep.count("skipped", len(all_skipped))
    rep.count("errors", len(all_errors))
    parts = [f"{len(all_benches)} benchmark(s) x {args.repeat} run(s)"]
    if baseline is not None:
        parts.append(f"{rep.counts.get('regressions', 0)} regression(s), {rep.counts.get('improvements', 0)} "
                     f"improvement(s) vs {args.compare_rel}")
    if all_errors:
        parts.append(f"{len(all_errors)} error(s)")
    if all_skipped:
        parts.append(f"{len(all_skipped)} skipped")
    if args.informational:
        parts.append("informational")
    parts.append(f"results {os.path.relpath(out, ROOT) if out.resolve().is_relative_to(ROOT) else out}")
    code = rep.finish("; ".join(parts), args.json)
    return 0 if args.informational else code


if __name__ == "__main__":
    sys.exit(main())
