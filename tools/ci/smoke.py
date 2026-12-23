#!/usr/bin/env python3
"""End-to-end smoke test of the client, modelview and the dedicated server
(QA principles section 5 "end-to-end"; tests/render/README.md describes the
render test contract the client keeps).

Steps (each one a separate process with a fresh user directory):

  client:<map>     for every shipping map: spellstrike -gfxdebug -gfxstrict at
                   1280x720, -benchmap <map> -benchseconds N (loads the map, flies
                   the benchmark path, writes benchmarks/<map>.json, quits) and a
                   screenshot of the first map frame. Asserts: exit code 0, no
                   ERROR / FATAL log line, 0 graphics validation errors, the
                   benchmark JSON with frames > 0, peak RSS < --max-rss-mb, a
                   non-blank screenshot, no "texture '...' not found"
                   warning (a shipping run asks only for content that exists).
  selftest         negative control: +sv_cheats 1 +r_gfx_selftest (a cheat command) under -gfxstrict must exit 3
                   with exactly the validation error it triggers (proves the
                   validation layer and the exit-code path work).
  modelview        modelview -map <first map> with models, an animation and the
                   mv_* effects (explosion, beam, fireball, storm bolt, viewmodel,
                   props), a screenshot, quit: same assertions as client:<map>.
  modelview_bench  modelview -bench N (stress scene: skinned models, ~4000
                   particles, beams): exit 0, no errors, the bench summary line.
  server           only if bin/spellstrike_ds exists: +map <first map> for
                   --server-ticks ticks (5 s at 64 Hz) on a free loopback port,
                   then quit: exit 0, no error lines. Otherwise "skipped".
  timedemo         only if the client has a `timedemo` command (probed with
                   cmdlist) and a demo file is available: exit 0, no error line,
                   benchmarks/timedemo_<demo>.json with frames > 0. Otherwise
                   "skipped" ("timedemo not implemented yet").

Output in <out> (default <build>/smoke): one directory per step (log.txt,
cmd.txt, user dir with screenshots / benchmarks), results.json (per step:
status, exit code, duration, peak RSS, benchmark numbers, screenshot path).

Usage:
    python3 tools/ci/smoke.py --build build/linux-gcc [--json out.json]
    xvfb-run -a -s "-screen 0 1280x720x24" python3 tools/ci/smoke.py --build build/linux-gcc
    python3 tools/ci/smoke.py --build build/dev --maps gb_box --seconds 2 --skip modelview_bench

Options:
  --build DIR        build directory with bin/ (or bin/<config>/) and base/ (content target)
  --config NAME      multi-config generators: binaries in DIR/bin/NAME
  --maps LIST        comma-separated maps (default: the test maps and the five shipped maps)
  --seconds N        benchmark seconds per map (default 4)
  --max-rss-mb MB    peak resident memory limit per client run (default 400)
  --server-ticks N   dedicated server ticks (default 320 = 5 s)
  --timedemo NAME    demo for the timedemo step (default: first demos/*.gdem in base/)
  --skip STEPS       comma-separated steps to skip (client, selftest, modelview,
                     modelview_bench, server, timedemo); listed under "skipped"
  --timeout S        per process (default: 90 + benchmark seconds)
  --out DIR          output directory (default <build>/smoke)
  --json PATH        tools/ci output-contract report
  -q, --quiet        no progress lines

Output: one line per finding "path:line: [check] message" (path = the
executable's source directory), then "smoke: OK (summary)" or "smoke: FAIL
(summary)". Exit status: 0 ok, 1 failures, 2 usage or infrastructure error
(build / content missing, no display).

Python >= 3.10, stdlib only (Pillow, when installed, is used for the
non-blank screenshot check; otherwise that check is listed as skipped).
"""
from __future__ import annotations

import argparse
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
TOOL = "smoke"
EXE = ".exe" if os.name == "nt" else ""
ANSI = re.compile(r"\x1b\[[0-9;]*m")
STEPS = ("client", "selftest", "modelview", "modelview_bench", "server", "timedemo")
SRC = {"spellstrike": "apps/spellstrike/main.cpp", "modelview": "apps/modelview/main.cpp",
       "spellstrike_ds": "apps/spellstrike_ds/main.cpp"}
SUBSYSTEM = {"spellstrike": "apps/spellstrike", "modelview": "apps/modelview", "spellstrike_ds": "apps/spellstrike_ds"}


class InfraError(Exception):
    pass


@dataclass
class Report:
    findings: list[dict[str, Any]] = field(default_factory=list)
    skipped: list[dict[str, str]] = field(default_factory=list)
    counts: dict[str, int] = field(default_factory=dict)

    def add(self, check: str, message: str, app: str, *, severity: str = "error", expected: str | None = None,
            actual: str | None = None, repro: str | None = None) -> None:
        self.findings.append({"severity": severity, "subsystem": SUBSYSTEM.get(app, app), "file": SRC.get(app),
                              "line": None, "check": check, "message": message, "expected": expected,
                              "actual": actual, "repro": repro})

    def skip(self, what: str, reason: str) -> None:
        self.skipped.append({"what": what, "reason": reason})

    def errors(self) -> int:
        return sum(1 for f in self.findings if f["severity"] == "error")


@dataclass
class Proc:
    exit_code: int | None = None
    timed_out: bool = False
    log: str = ""
    duration: float = 0.0
    max_rss_mb: float | None = None
    argv: list[str] = field(default_factory=list)


def rel(p: Path | str) -> str:
    p = Path(p)
    try:
        return p.resolve().relative_to(ROOT).as_posix()
    except ValueError:
        return p.as_posix()


def run(argv: list[str], cwd: Path, timeout: float) -> Proc:
    """Runs a child, capturing stdout+stderr; on POSIX also its peak RSS
    (os.wait4 rusage, per child)."""
    res = Proc(argv=argv)
    t0 = time.monotonic()
    logf = cwd / "log.txt"
    with open(logf, "wb") as out:
        p = subprocess.Popen(argv, stdout=out, stderr=subprocess.STDOUT, cwd=str(cwd))
        deadline = t0 + timeout
        if hasattr(os, "wait4"):
            while True:
                pid, status, ru = os.wait4(p.pid, os.WNOHANG)
                if pid == p.pid:
                    res.exit_code = os.waitstatus_to_exitcode(status)
                    p.returncode = res.exit_code
                    # ru_maxrss: kilobytes on Linux, bytes on macOS.
                    res.max_rss_mb = ru.ru_maxrss / (1024.0 * 1024.0 if sys.platform == "darwin" else 1024.0)
                    break
                if time.monotonic() > deadline:
                    p.kill()
                    p.wait()
                    res.timed_out = True
                    break
                time.sleep(0.05)
        else:
            try:
                res.exit_code = p.wait(timeout=timeout)
            except subprocess.TimeoutExpired:
                p.kill()
                p.wait()
                res.timed_out = True
    res.duration = time.monotonic() - t0
    res.log = ANSI.sub("", logf.read_bytes().decode("utf-8", "replace"))
    (cwd / "cmd.txt").write_text(" ".join(shlex.quote(a) for a in argv) + "\n", encoding="utf-8")
    return res


def error_lines(log: str) -> list[str]:
    return [ln for ln in log.splitlines() if ln.startswith(("ERROR: ", "FATAL: "))]


MISSING_ASSET = re.compile(r"^WARNING: (?:render: texture|world: sky cube map|materials: detail texture) '([^']+)'[^\n]* not found",
                           re.M)


def missing_assets(log: str) -> list[str]:
    """Assets a shipping client run asked for and did not find (optional
    ones load with TEX_OPTIONAL and are never reported)."""
    return [m.group(1) for m in MISSING_ASSET.finditer(log)]


def gfx_errors(log: str) -> int | None:
    m = re.search(r"render: shut down \((\d+) graphics validation error", log)
    return int(m.group(1)) if m else None


def screenshot_blank(path: Path) -> tuple[bool | None, str]:
    """(True if blank, description); None when Pillow is missing."""
    try:
        from PIL import Image, ImageStat
    except ImportError:
        return None, "Pillow not installed"
    with Image.open(path) as im:
        st = ImageStat.Stat(im.convert("L"))
    sd = st.stddev[0]
    return sd < 2.0, f"luma mean {st.mean[0]:.1f}, std {sd:.1f}"


def main(argv: list[str] | None = None) -> int:
    t_start = time.monotonic()
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", required=False)
    ap.add_argument("--config")
    ap.add_argument("--maps", default="gb_box,lab_movement,ashford_gb,ashford_mvp,ashford_keep,mirewood_abbey,"
                                       "velthar_spire,emberforge,frostmere_harbor")
    ap.add_argument("--seconds", type=float, default=4.0)
    # An early warning well under the hard ceiling of 640 MB, which mem_check.py holds with ten players
    # (PROJECT_PLAN 3.3). The richest shipped map peaks at 330 MB here; 300 was Phase 1's gate.
    ap.add_argument("--max-rss-mb", type=float, default=400.0)
    ap.add_argument("--server-ticks", type=int, default=320)
    ap.add_argument("--timedemo")
    ap.add_argument("--skip", default="")
    ap.add_argument("--timeout", type=float)
    ap.add_argument("--out")
    ap.add_argument("--json")
    ap.add_argument("-q", "--quiet", action="store_true")
    args = ap.parse_args(argv)
    report = Report()
    results: list[dict[str, Any]] = []

    def finish(code: int, summary: str) -> int:
        for f in report.findings:
            extra = ""
            if f.get("expected") is not None or f.get("actual") is not None:
                extra = f" (expected {f.get('expected')}, actual {f.get('actual')})"
            print(f"{f['file'] or TOOL}:{f['line'] or 0}: [{f['check']}] {f['severity']}: {f['message']}{extra}")
        for s in report.skipped:
            print(f"{TOOL}: skipped {s['what']}: {s['reason']}")
        print(f"{TOOL}: {'OK' if code == 0 else 'FAIL'} ({summary})")
        if args.json:
            doc = {"tool": TOOL, "ok": code == 0, "summary": summary, "duration_s": round(time.monotonic() - t_start, 3),
                   "counts": report.counts, "findings": report.findings, "skipped": report.skipped}
            Path(args.json).parent.mkdir(parents=True, exist_ok=True)
            Path(args.json).write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
        return code

    skip = {s.strip() for s in args.skip.split(",") if s.strip()}
    try:
        if not args.build:
            raise InfraError("--build is required")
        unknown = skip - set(STEPS)
        if unknown:
            raise InfraError(f"--skip: unknown steps {sorted(unknown)} (known: {', '.join(STEPS)})")
        root = Path(args.build).resolve()
        cands = [root / "bin" / args.config] if args.config else [root / "bin", root / "bin" / "Release",
                                                                  root / "bin" / "RelWithDebInfo", root / "bin" / "Debug"]
        bindir = next((c for c in cands if (c / ("spellstrike" + EXE)).exists()), None)
        if bindir is None:
            raise InfraError(f"no spellstrike{EXE} in {', '.join(map(str, cands))} (build the spellstrike target)")
        base = root / "base"
        if not (base / "default.cfg").exists():
            raise InfraError(f"{base} has no compiled content (cmake --build {args.build} --target content)")
        maps = [m.strip() for m in args.maps.split(",") if m.strip()]
        missing = [m for m in maps if not (base / "maps" / f"{m}.gbsp").exists()]
        if missing:
            raise InfraError(f"maps not compiled in {rel(base)}/maps: {', '.join(missing)} (ericw-tools missing when "
                             f"the content target ran? python3 tools/fetch_tools.py --only ericw)")
        if sys.platform.startswith("linux") and not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY")):
            raise InfraError("no display (DISPLAY / WAYLAND_DISPLAY unset): run under xvfb-run -a -s '-screen 0 1280x720x24'")
    except InfraError as ex:
        print(f"{TOOL}: error: {ex}", file=sys.stderr)
        return finish(2, f"infrastructure error: {ex}")

    out = Path(args.out).resolve() if args.out else root / "smoke"
    # Only this tool's own outputs are removed (never a whole --out directory).
    for stale in ("client_*", "selftest", "modelview", "modelview_bench", "server", "timedemo"):
        for d in out.glob(stale):
            if d.is_dir():
                shutil.rmtree(d)
    (out / "results.json").unlink(missing_ok=True)
    out.mkdir(parents=True, exist_ok=True)
    timeout = args.timeout or (90.0 + args.seconds)
    client = str(bindir / ("spellstrike" + EXE))

    def step_dir(name: str) -> tuple[Path, Path]:
        d = out / name
        u = d / "user"
        u.mkdir(parents=True)
        return d, u

    def progress(msg: str) -> None:
        if not args.quiet:
            print(f"  {msg}", flush=True)

    def common_checks(name: str, app: str, p: Proc, entry: dict[str, Any], repro: str, want_exit: int = 0) -> bool:
        ok = True
        if p.timed_out:
            report.add("timeout", f"{name}: did not finish within {timeout:g} s; log {rel(out / name / 'log.txt')}", app,
                       repro=repro)
            return False
        if p.exit_code != want_exit:
            report.add("exit-code", f"{name}: exit code {p.exit_code}{' (graphics validation errors)' if p.exit_code == 3 else ''}"
                       f"; log {rel(out / name / 'log.txt')}", app, expected=str(want_exit), actual=str(p.exit_code),
                       repro=repro)
            ok = False
        errs = error_lines(p.log)
        if want_exit == 0:
            for e in errs[:5]:
                report.add("error-log", f"{name}: error-level log line: {e}", app, repro=repro)
            ok = ok and not errs
        entry["error_lines"] = len(errs)
        return ok

    # --- client per map -------------------------------------------------------
    first_map = maps[0]
    if "client" in skip:
        report.skip("client", "--skip client")
    for m in maps if "client" not in skip else []:
        name = f"client_{m}"
        d, u = step_dir(name)
        argv_ = [client, "-basedir", str(base), "-userdir", str(u), "-width", "1280", "-height", "720", "-windowed",
                 "-nomessagebox", "-gfxdebug", "-gfxstrict", "-benchmap", m, "-benchseconds", f"{args.seconds:g}",
                 "+screenshot", f"smoke_{m}"]
        repro = " ".join(shlex.quote(a) for a in argv_)
        p = run(argv_, d, timeout)
        entry: dict[str, Any] = {"step": name, "exit_code": p.exit_code, "duration_s": round(p.duration, 2),
                                 "max_rss_mb": round(p.max_rss_mb, 1) if p.max_rss_mb is not None else None,
                                 "log": rel(d / "log.txt"), "command": repro}
        ok = common_checks(name, "spellstrike", p, entry, repro)
        missing = missing_assets(p.log)
        entry["missing_assets"] = missing
        for a in missing[:5]:
            report.add("missing-asset", f"{name}: the client asked for '{a}', which the content does not provide", "spellstrike",
                       repro=repro)
        ok = ok and not missing
        ge = gfx_errors(p.log)
        entry["gfx_validation_errors"] = ge
        if ge is None:
            report.add("gfx-validation", f"{name}: no 'render: shut down (N graphics validation error(s))' line", "spellstrike",
                       repro=repro)
            ok = False
        elif ge != 0:
            report.add("gfx-validation", f"{name}: graphics validation errors", "spellstrike", expected="0",
                       actual=str(ge), repro=repro)
            ok = False
        if "graphics API validation on" not in p.log:
            report.add("gfx-validation", f"{name}: -gfxdebug did not enable graphics API validation (no 'render: graphics "
                       f"API validation on' line)", "spellstrike", severity="warning", repro=repro)
        bench_json = u / "benchmarks" / f"{m}.json"
        bench: dict[str, Any] = {}
        if bench_json.exists():
            try:
                bench = json.loads(bench_json.read_text(encoding="utf-8"))
            except (OSError, json.JSONDecodeError) as ex:
                report.add("benchmark", f"{name}: unreadable benchmark JSON: {ex}", "spellstrike", repro=repro)
                ok = False
        else:
            report.add("benchmark", f"{name}: no benchmark JSON", "spellstrike", expected=rel(bench_json), actual="missing",
                       repro=repro)
            ok = False
        if bench:
            frames = int(bench.get("frames", 0))
            for k in ("frames", "avg_fps", "median_ms", "p95_ms", "p99_ms", "rss_peak_mb", "heap_allocs_per_frame",
                      "camera_in_solid_frames", "map_load_ms", "draw_calls_avg", "world_tris_avg"):
                if k in bench:
                    entry[k] = bench[k]
            entry["benchmark_json"] = rel(bench_json)
            if frames <= 0:
                report.add("benchmark", f"{name}: benchmark measured no frames", "spellstrike", expected="> 0",
                           actual=str(frames), repro=repro)
                ok = False
        rss = p.max_rss_mb if p.max_rss_mb is not None else (float(bench["rss_peak_mb"]) if "rss_peak_mb" in bench else None)
        entry["peak_rss_mb"] = round(rss, 1) if rss is not None else None
        if rss is None:
            report.skip(f"{name} peak RSS", "no rusage and no rss_peak_mb in the benchmark JSON")
        elif rss >= args.max_rss_mb:
            report.add("memory", f"{name}: peak RSS above the limit", "spellstrike", expected=f"< {args.max_rss_mb:g} MB",
                       actual=f"{rss:.1f} MB", repro=repro)
            ok = False
        shot = u / "screenshots" / f"smoke_{m}.png"
        if shot.exists():
            entry["screenshot"] = rel(shot)
            blank, desc = screenshot_blank(shot)
            entry["screenshot_stats"] = desc
            if blank is None:
                report.skip(f"{name} screenshot content check", desc)
            elif blank:
                report.add("screenshot", f"{name}: screenshot is blank ({desc})", "spellstrike", repro=repro)
                ok = False
        else:
            report.add("screenshot", f"{name}: no screenshot written", "spellstrike", expected=rel(shot), actual="missing",
                       repro=repro)
            ok = False
        entry["ok"] = ok
        results.append(entry)
        progress(f"{name}: {'ok' if ok else 'FAIL'} (exit {p.exit_code}, {p.duration:.1f} s, "
                 f"{entry.get('frames', 0)} frames, peak RSS {entry['peak_rss_mb']} MB)")

    # --- negative control + timedemo probe -------------------------------------
    has_timedemo = None
    if "selftest" in skip:
        report.skip("selftest", "--skip selftest")
    else:
        name = "selftest"
        d, u = step_dir(name)
        argv_ = [client, "-basedir", str(base), "-userdir", str(u), "-width", "640", "-height", "360", "-windowed",
                 "-nomessagebox", "-gfxdebug", "-gfxstrict", "+sv_cheats", "1", "+cmdlist", "timedemo", "+r_gfx_selftest",
                 "+wait", "5", "+quit"]
        repro = " ".join(shlex.quote(a) for a in argv_)
        p = run(argv_, d, timeout)
        entry = {"step": name, "exit_code": p.exit_code, "duration_s": round(p.duration, 2), "log": rel(d / "log.txt"),
                 "command": repro}
        ok = common_checks(name, "spellstrike", p, entry, repro, want_exit=3)
        ge = gfx_errors(p.log)
        entry["gfx_validation_errors"] = ge
        if ge != 1:
            report.add("gfx-selftest", f"{name}: r_gfx_selftest must produce exactly one validation error", "spellstrike",
                       expected="1", actual=str(ge), repro=repro)
            ok = False
        has_timedemo = bool(re.search(r"^timedemo\s", p.log, re.M))
        entry["has_timedemo_command"] = has_timedemo
        entry["ok"] = ok
        results.append(entry)
        progress(f"{name}: {'ok' if ok else 'FAIL'} (exit {p.exit_code}, {ge} validation error(s))")

    # --- modelview ---------------------------------------------------------------
    mv = bindir / ("modelview" + EXE)
    for name in ("modelview", "modelview_bench"):
        if name in skip:
            report.skip(name, f"--skip {name}")
            continue
        if not mv.exists():
            report.skip(name, f"{rel(mv)} not built")
            continue
        d, u = step_dir(name)
        argv_ = [str(mv), "-basedir", str(base), "-userdir", str(u), "-width", "1280", "-height", "720", "-gfxdebug",
                 "-gfxstrict"]
        if name == "modelview":
            argv_ += ["-map", first_map]
            for c in ("mv_model characters/blockout 4", "mv_anim run all", "mv_team ember all", "mv_props",
                      "mv_fx explosion_fire", "mv_beam", "mv_fireball", "mv_storm", "mv_dlight 1 0.5 0.2 300",
                      "mv_viewmodel viewmodels/v_staff idle", "wait 60", "screenshot smoke_modelview", "mv_debug",
                      "wait 2", "quit"):
                parts = c.split()
                argv_ += ["+" + parts[0], *parts[1:]]
        else:
            argv_ += ["-bench", "120"]
        repro = " ".join(shlex.quote(a) for a in argv_)
        p = run(argv_, d, timeout)
        entry = {"step": name, "exit_code": p.exit_code, "duration_s": round(p.duration, 2),
                 "max_rss_mb": round(p.max_rss_mb, 1) if p.max_rss_mb is not None else None, "log": rel(d / "log.txt"),
                 "command": repro}
        ok = common_checks(name, "modelview", p, entry, repro)
        ge = gfx_errors(p.log)
        entry["gfx_validation_errors"] = ge
        if ge != 0:
            report.add("gfx-validation", f"{name}: graphics validation errors", "modelview", expected="0", actual=str(ge),
                       repro=repro)
            ok = False
        if p.max_rss_mb is not None and p.max_rss_mb >= args.max_rss_mb:
            report.add("memory", f"{name}: peak RSS above the limit", "modelview", expected=f"< {args.max_rss_mb:g} MB",
                       actual=f"{p.max_rss_mb:.1f} MB", repro=repro)
            ok = False
        if name == "modelview":
            shot = u / "screenshots" / "smoke_modelview.png"
            if not shot.exists():
                report.add("screenshot", f"{name}: no screenshot written", "modelview", repro=repro)
                ok = False
            else:
                entry["screenshot"] = rel(shot)
                blank, desc = screenshot_blank(shot)
                entry["screenshot_stats"] = desc
                if blank:
                    report.add("screenshot", f"{name}: screenshot is blank ({desc})", "modelview", repro=repro)
                    ok = False
                elif blank is None:
                    report.skip(f"{name} screenshot content check", desc)
            stats = re.search(r"^stats: (.*)$", p.log, re.M)
            entry["scene_stats"] = stats.group(1) if stats else None
        else:
            m = re.search(r"modelview bench: (\d+) frames at (\d+)x(\d+): avg ([\d.]+) ms \(([\d.]+) fps\), p99 ([\d.]+) ms",
                          p.log)
            if not m:
                report.add("benchmark", f"{name}: no 'modelview bench:' summary line", "modelview", repro=repro)
                ok = False
            else:
                entry.update({"frames": int(m.group(1)), "avg_ms": float(m.group(4)), "p99_ms": float(m.group(6))})
        entry["ok"] = ok
        results.append(entry)
        progress(f"{name}: {'ok' if ok else 'FAIL'} (exit {p.exit_code}, {p.duration:.1f} s)")

    # --- dedicated server ---------------------------------------------------------
    ds = bindir / ("spellstrike_ds" + EXE)
    if "server" in skip:
        report.skip("server", "--skip server")
    elif not ds.exists():
        report.skip("server", f"{rel(ds)} not built (dedicated server binary missing)")
    else:
        name = "server"
        d, u = step_dir(name)
        argv_ = [str(ds), "-basedir", str(base), "-userdir", str(u), "-ip", "127.0.0.1", "-port", "0",
                 "-ticks", str(args.server_ticks), "-stats", "1", "+map", first_map]
        repro = " ".join(shlex.quote(a) for a in argv_)
        p = run(argv_, d, timeout)
        entry = {"step": name, "exit_code": p.exit_code, "duration_s": round(p.duration, 2),
                 "max_rss_mb": round(p.max_rss_mb, 1) if p.max_rss_mb is not None else None, "log": rel(d / "log.txt"),
                 "command": repro}
        ok = common_checks(name, "spellstrike_ds", p, entry, repro)
        entry["stats_lines"] = len(re.findall(r"ds: stats:", p.log))
        entry["ok"] = ok
        results.append(entry)
        progress(f"{name}: {'ok' if ok else 'FAIL'} (exit {p.exit_code}, {p.duration:.1f} s)")

    # --- timedemo ---------------------------------------------------------------
    if "timedemo" in skip:
        report.skip("timedemo", "--skip timedemo")
    elif has_timedemo is None:
        report.skip("timedemo", "the selftest step (command probe) did not run")
    elif not has_timedemo:
        report.skip("timedemo", "timedemo not implemented yet (the client has no timedemo command)")
    else:
        demo = args.timedemo
        if not demo:
            demos = sorted((base / "demos").glob("*.gdem")) if (base / "demos").is_dir() else []
            demo = demos[0].stem if demos else None
        if not demo:
            report.skip("timedemo", "no demo file (base/demos/*.gdem) and no --timedemo NAME")
        else:
            name = "timedemo"
            d, u = step_dir(name)
            argv_ = [client, "-basedir", str(base), "-userdir", str(u), "-width", "1280", "-height", "720", "-windowed",
                     "-nomessagebox", "-gfxdebug", "-gfxstrict", "+timedemo", demo]
            repro = " ".join(shlex.quote(a) for a in argv_)
            p = run(argv_, d, timeout)
            entry = {"step": name, "exit_code": p.exit_code, "duration_s": round(p.duration, 2), "log": rel(d / "log.txt"),
                     "command": repro}
            ok = common_checks(name, "spellstrike", p, entry, repro)
            report_json = u / "benchmarks" / f"timedemo_{Path(demo).stem}.json"
            frames = 0
            try:
                td = json.loads(report_json.read_text(encoding="utf-8"))
                frames = int(td.get("frames", 0))
                for k in ("frames", "avg_fps", "p99_ms", "rss_peak_mb", "relit_map"):
                    if k in td:
                        entry[k] = td[k]
            except (OSError, ValueError) as ex:
                entry["report_error"] = str(ex)
            if frames <= 0:
                report.add("timedemo", f"{name}: no timedemo report with frames > 0", "spellstrike",
                           expected=rel(report_json), actual=entry.get("report_error", f"frames {frames}"), repro=repro)
                ok = False
            entry["ok"] = ok
            results.append(entry)
            progress(f"{name}: {'ok' if ok else 'FAIL'} (exit {p.exit_code}, {frames} frames)")

    (out / "results.json").write_text(json.dumps({"steps": results, "skipped": report.skipped,
                                                  "max_rss_mb_limit": args.max_rss_mb}, indent=1) + "\n",
                                      encoding="utf-8")
    passed = sum(1 for r in results if r.get("ok"))
    report.counts.update({"steps": len(results), "passed": passed, "failed": len(results) - passed,
                          "skipped": len(report.skipped)})
    rss = [r["peak_rss_mb"] for r in results if r.get("peak_rss_mb") is not None]
    summary = (f"{passed}/{len(results)} step(s) passed, {len(report.skipped)} skipped"
               + (f", client peak RSS max {max(rss):.0f} MB" if rss else "") + f"; results {rel(out / 'results.json')}")
    return finish(1 if report.errors() or passed != len(results) else 0, summary)


if __name__ == "__main__":
    sys.exit(main())
