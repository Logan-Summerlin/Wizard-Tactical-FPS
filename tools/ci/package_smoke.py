#!/usr/bin/env python3
"""Smoke test of an extracted playtest package (docs/design/packaging.md,
MVP_PLAN §7.4): the executables run from the package folder with no -basedir,
so the test also proves that they find base/ next to themselves.

Steps (each a separate process with a fresh user directory under --out):

  version    client -version: exit 0; the log names the package's base/ and,
             with --build-id, the build ("(build <id>)"). No window.
  benchmap   client -gfxdebug -gfxstrict -benchmap <map> -benchseconds N:
             exit 0, no ERROR / FATAL line, 0 graphics validation errors, no
             missing asset, benchmarks/<map>.json with frames > 0.
  playtest   client with no scripted arguments (only -userdir, window size,
             -gfxdebug -gfxstrict, -benchframes N): the no-argument start, so
             base/playtest.cfg loads its map and adds its bots. Same checks as
             benchmap, plus "map: <map> ready", one "bot_add:" line per
             bot_add of playtest.cfg and the client's "connected to" line.
  server     spellstrike_ds -nonet -ticks <64 * --server-seconds> +exec
             playtest.cfg: the shipped map with the shipped bots for N seconds
             in real time: exit 0, no error line, every bot added, the
             "ds: <ticks> ticks on <map>" summary.

Usage:
    xvfb-run -a -s "-screen 0 1280x720x24" python3 tools/ci/package_smoke.py --package dist/SPELLSTRIKE \\
        [--build-id m1-20261215-ab12cd3] [--steps version,benchmap,playtest,server] [--json out.json]

Options:
  --package DIR        the extracted SPELLSTRIKE folder
  --build-id ID        the build id the executables must report
  --steps LIST         steps to run (default all; e.g. version,server on a
                       machine without a graphics device)
  --bench-seconds N    benchmap seconds (default 10)
  --playtest-frames N  frames of the playtest step after 30 warm-up frames (default 1800)
  --server-seconds N   dedicated server run (default 60)
  --timeout S          per process (default 300)
  --out DIR            output directory (default <package>/../package_smoke)
  --json PATH          tools/ci output-contract report

Output: one line per finding, then "package_smoke: OK (summary)" or
"package_smoke: FAIL (summary)". Exit status: 0 ok, 1 failures, 2 usage or
infrastructure error (no package, no display). Python >= 3.10, stdlib only.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import sys
import time
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))

from smoke import error_lines, gfx_errors, missing_assets, run  # noqa: E402  (path set up above)

TOOL = "package_smoke"
STEPS = ("version", "benchmap", "playtest", "server")
TICK_RATE = 64


class InfraError(Exception):
    pass


def executable(package: Path, names: tuple[str, ...]) -> Path:
    for n in names:
        if (package / n).is_file():
            return package / n
    raise InfraError(f"none of {', '.join(names)} in {package}")


def playtest_config(package: Path) -> tuple[str, int]:
    """(map, number of bot_add lines) of base/playtest.cfg."""
    cfg = package / "base" / "playtest.cfg"
    if not cfg.is_file():
        raise InfraError(f"{cfg} not found: not a playtest package (tools/package.py)")
    text = cfg.read_text(encoding="utf-8")
    m = re.search(r"^\s*map\s+(\S+)", text, re.M)
    if not m:
        raise InfraError(f"{cfg} loads no map")
    return m.group(1), len(re.findall(r"^\s*bot_add\b", text, re.M))


def check_process(name: str, p: Any, findings: list[str]) -> None:
    """Exit code 0 within the time limit and no error-level log line."""
    if p.timed_out:
        findings.append(f"{name}: did not finish in time")
        return
    if p.exit_code != 0:
        why = " (graphics validation errors)" if p.exit_code == 3 else ""
        findings.append(f"{name}: exit code {p.exit_code}{why}")
    findings += [f"{name}: error line: {e}" for e in error_lines(p.log)[:5]]


def check_rendering(name: str, p: Any, findings: list[str]) -> None:
    """0 graphics validation errors and no missing asset."""
    ge = gfx_errors(p.log)
    if ge != 0:
        findings.append(f"{name}: graphics validation errors: {ge if ge is not None else 'no shutdown line'}")
    findings += [f"{name}: missing asset '{a}'" for a in missing_assets(p.log)[:5]]


def client_args(user: Path) -> list[str]:
    return ["-nomessagebox", "-userdir", str(user), "-width", "1280", "-height", "720", "-windowed", "-gfxdebug",
            "-gfxstrict"]


def run_step(step: str, ctx: dict[str, Any], findings: list[str]) -> dict[str, Any]:
    d = ctx["out"] / step
    user = d / "user"
    user.mkdir(parents=True)
    map_name, bots = ctx["map"], ctx["bots"]
    if step == "version":
        argv = [str(ctx["client"]), "-nomessagebox", "-version"]
    elif step == "benchmap":
        argv = [str(ctx["client"]), *client_args(user), "-benchmap", map_name, "-benchseconds", str(ctx["bench_seconds"])]
    elif step == "playtest":
        argv = [str(ctx["client"]), *client_args(user), "-benchframes", str(ctx["playtest_frames"])]
    else:
        ticks = TICK_RATE * ctx["server_seconds"]
        argv = [str(ctx["server"]), "-nonet", "-userdir", str(user), "-ticks", str(ticks), "+exec", "playtest.cfg"]
    p = run(argv, d, ctx["timeout"])
    n = len(findings)
    check_process(step, p, findings)
    if step == "version":
        base = (ctx["package"] / "base").resolve().as_posix()
        if base not in p.log.replace("\\", "/"):
            findings.append(f"version: the log does not name the package's base folder {base}")
    if step in ("benchmap", "playtest"):
        check_rendering(step, p, findings)
    if step == "benchmap":
        bench = user / "benchmarks" / f"{map_name}.json"
        frames = json.loads(bench.read_text(encoding="utf-8")).get("frames", 0) if bench.is_file() else 0
        if frames <= 0:
            findings.append(f"benchmap: no benchmark with frames > 0 ({bench})")
    if step in ("playtest", "server"):
        added = len(re.findall(r"^bot_add: ", p.log, re.M))
        if added != bots:
            findings.append(f"{step}: {added} bot(s) added, playtest.cfg adds {bots}")
        if not re.search(rf"map: {re.escape(map_name)} ready", p.log):
            findings.append(f"{step}: map {map_name} was not loaded")
    if step == "playtest" and "connected to" not in p.log:
        findings.append("playtest: the client did not connect to its listen server")
    if step == "server" and not re.search(rf"ds: {TICK_RATE * ctx['server_seconds']} ticks on {re.escape(map_name)}",
                                          p.log):
        findings.append("server: no tick summary for the full run")
    if ctx["build_id"] and step in ("version", "server") and f"(build {ctx['build_id']})" not in p.log:
        findings.append(f"{step}: the log does not name build {ctx['build_id']}")
    return {"step": step, "ok": len(findings) == n, "exit_code": p.exit_code, "duration_s": round(p.duration, 1),
            "command": " ".join(argv), "log": str(d / "log.txt")}


def parse_args(argv: list[str] | None) -> argparse.Namespace:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--package", required=True)
    ap.add_argument("--build-id")
    ap.add_argument("--steps", default=",".join(STEPS))
    ap.add_argument("--bench-seconds", type=int, default=10)
    ap.add_argument("--playtest-frames", type=int, default=1800)
    ap.add_argument("--server-seconds", type=int, default=60)
    ap.add_argument("--timeout", type=float, default=300.0)
    ap.add_argument("--out")
    ap.add_argument("--json")
    return ap.parse_args(argv)


def make_context(args: argparse.Namespace, steps: list[str]) -> dict[str, Any]:
    unknown = set(steps) - set(STEPS)
    if unknown:
        raise InfraError(f"--steps: unknown {sorted(unknown)} (known: {', '.join(STEPS)})")
    package = Path(args.package).resolve()
    if not (package / "base").is_dir():
        raise InfraError(f"{package}/base not found: --package is the extracted SPELLSTRIKE folder")
    needs_display = {"benchmap", "playtest"} & set(steps)
    if needs_display and sys.platform.startswith("linux") and not os.environ.get("DISPLAY"):
        raise InfraError("no display (DISPLAY unset): run under xvfb-run -a -s '-screen 0 1280x720x24'")
    map_name, bots = playtest_config(package)
    out = Path(args.out).resolve() if args.out else package.parent / "package_smoke"
    for s in steps:
        shutil.rmtree(out / s, ignore_errors=True)  # only this tool's own step folders
    return {"package": package, "map": map_name, "bots": bots, "out": out, "build_id": args.build_id,
            "client": executable(package, ("SPELLSTRIKE.exe", "spellstrike")),
            "server": executable(package, ("spellstrike_ds.exe", "spellstrike_ds")),
            "bench_seconds": args.bench_seconds, "playtest_frames": args.playtest_frames,
            "server_seconds": args.server_seconds, "timeout": args.timeout}


def main(argv: list[str] | None = None) -> int:
    t0 = time.monotonic()
    args = parse_args(argv)
    steps = [s.strip() for s in args.steps.split(",") if s.strip()]
    findings: list[str] = []
    results: list[dict[str, Any]] = []
    try:
        ctx = make_context(args, steps)
    except InfraError as ex:
        print(f"{TOOL}: error: {ex}", file=sys.stderr)
        code, summary = 2, f"infrastructure error: {ex}"
    else:
        for s in steps:
            results.append(run_step(s, ctx, findings))
            print(f"  {s}: {'ok' if results[-1]['ok'] else 'FAIL'} ({results[-1]['duration_s']} s)", flush=True)
        passed = sum(1 for r in results if r["ok"])
        code, summary = (0 if not findings else 1), f"{passed}/{len(results)} step(s) passed"
    for f in findings:
        print(f"{TOOL}: {f}")
    print(f"{TOOL}: {'OK' if code == 0 else 'FAIL'} ({summary})")
    if args.json:
        doc = {"tool": TOOL, "ok": code == 0, "summary": summary, "duration_s": round(time.monotonic() - t0, 3),
               "counts": {"steps": len(results), "failed": sum(1 for r in results if not r["ok"])},
               "findings": [{"severity": "error", "check": "package-smoke", "message": f} for f in findings],
               "skipped": [], "steps": results}
        Path(args.json).parent.mkdir(parents=True, exist_ok=True)
        Path(args.json).write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
    return code


if __name__ == "__main__":
    sys.exit(main())
