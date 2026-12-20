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
  menu       client with no scripted arguments (only -userdir, window size,
             -gfxdebug -gfxstrict, -benchframes N): the no-argument start opens
             the main menu ("menu: main") and loads no map. Same checks as
             benchmap.
  playtest   client with the console commands of the menu's Play Offline
             (+mp_mode sunder +mp_maxrounds 16 +mp_archetypes 1 +mp_bots 1 +map <map>) for N
             frames: same checks as benchmap, plus "map: <map> ready", the
             client's "connected to" line and nine "bot_add:" lines (both
             teams of mp_team_size 5 filled around the player).
  server     spellstrike_ds -nonet -ticks <64 * --server-seconds> with the same
             commands: the map with ten bots for N seconds in real time: exit 0,
             no error line, every bot added, the "ds: <ticks> ticks on <map>"
             summary.

<map> is the Play Offline map: ui_offline_map in the package's base/default.cfg.

Usage:
    xvfb-run -a -s "-screen 0 1280x720x24" python3 tools/ci/package_smoke.py --package dist/SPELLSTRIKE \\
        [--build-id m1-20261215-ab12cd3] [--steps version,benchmap,menu,playtest,server] [--json out.json]

Options:
  --package DIR        the extracted SPELLSTRIKE folder
  --build-id ID        the build id the executables must report
  --steps LIST         steps to run (default all; e.g. version,server on a
                       machine without a graphics device)
  --bench-seconds N    benchmap seconds (default 10)
  --playtest-frames N  frames of the menu and playtest steps after 30 warm-up frames (default 1800)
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
import socket
import subprocess
import secrets
from concurrent.futures import ThreadPoolExecutor
import sys
import time
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from package import offline_map  # noqa: E402  (path set up above)
from smoke import error_lines, gfx_errors, missing_assets, run  # noqa: E402

TOOL = "package_smoke"
STEPS = ("version", "benchmap", "menu", "playtest", "server")
TICK_RATE = 64
TEAM_SIZE = 5  # mp_team_size: mp_bots fills both teams to it


class InfraError(Exception):
    pass


def executable(package: Path, names: tuple[str, ...]) -> Path:
    for n in names:
        if (package / n).is_file():
            return package / n
    raise InfraError(f"none of {', '.join(names)} in {package}")


def package_map(package: Path) -> str:
    """The Play Offline map of the package (base/default.cfg)."""
    cfg = package / "base" / "default.cfg"
    if not cfg.is_file():
        raise InfraError(f"{cfg} not found: not a playtest package (tools/package.py)")
    name = offline_map(cfg)
    if not name:
        raise InfraError(f"{cfg} sets no ui_offline_map")
    return name


def offline_commands(map_name: str) -> list[str]:
    """What the menu's Start runs (game/client/cl_menu.cpp, offline_start_commands), as +commands."""
    return ["+mp_mode", "sunder", "+mp_maxrounds", "16", "+mp_archetypes", "1", "+mp_bots", "1", "+map", map_name]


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


def step_argv(step: str, ctx: dict[str, Any], user: Path) -> list[str]:
    client = [str(ctx["client"]), *client_args(user)]
    if step == "version":
        return [str(ctx["client"]), "-nomessagebox", "-version"]
    if step == "benchmap":
        return [*client, "-benchmap", ctx["map"], "-benchseconds", str(ctx["bench_seconds"])]
    if step == "menu":
        return [*client, "-benchframes", str(ctx["playtest_frames"])]
    if step == "playtest":
        return [*client, "-benchframes", str(ctx["playtest_frames"]), *offline_commands(ctx["map"])]
    ticks = TICK_RATE * ctx["server_seconds"]
    network = ["-ip", "127.0.0.1", "-port", str(ctx["port"]), "+exec", "smoke.cfg"] if "port" in ctx else ["-nonet"]
    return [str(ctx["server"]), *network, "-userdir", str(user), "-ticks", str(ticks), *offline_commands(ctx["map"])]


def check_match(step: str, log: str, map_name: str, findings: list[str]) -> None:
    """The offline match: the map, and both teams filled with bots around the human (if any)."""
    want = 2 * TEAM_SIZE - (1 if step == "playtest" else 0)
    added = len(re.findall(r"^bot_add: ", log, re.M))
    if added < want or (step == "playtest" and added != want):
        findings.append(f"{step}: {added} bot(s) added, expected {want}")
    if not re.search(rf"map: {re.escape(map_name)} ready", log):
        findings.append(f"{step}: map {map_name} was not loaded")


def check_joins(ctx: dict[str, Any], d: Path, secret: str) -> list[str]:
    """Exercise the packaged transport while the dedicated server runs."""
    exe = executable(ctx["package"], ("spike_netsim", "spike_netsim.exe"))
    errors = []
    time.sleep(2)
    for count in (2, 1):
        env = dict(os.environ, SPELLSTRIKE_PASSWORD=secret if count == 2 else "")
        args = [str(exe), "--basedir", str(ctx["package"] / "base"), "--connect", f"localhost:{ctx['port']}",
                "--clients", str(count), "--seconds", "2", "--warmup", "1", "--behavior", "random", "--lag", "0", "--loss", "0", "--side", "wardens"]
        try:
            result = subprocess.run(args, cwd=d, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    text=True, timeout=22, check=False)
        except subprocess.TimeoutExpired:
            errors.append(f"server: {count} client probe timed out")
            continue
        log = result.stdout
        if secret in log:
            errors.append("server: password appeared in client output")
        (d / f"clients-{count}.txt").write_text(log.replace(secret, "***"), encoding="utf-8")
        if count == 2 and ("connections ok" not in log or log.count("joined wardens") != 2
                           or not re.search(r"snapshots: [1-9]\d* received", log) or result.returncode not in (0, 1)):
            errors.append("server: two authenticated clients could not play")
        if count == 1 and ("wrong password" not in log or result.returncode == 0):
            errors.append("server: missing password did not produce the expected refusal")
    return errors


def run_step(step: str, ctx: dict[str, Any], findings: list[str]) -> dict[str, Any]:
    d = ctx["out"] / step
    user = d / "user"
    user.mkdir(parents=True)
    map_name = ctx["map"]
    n = len(findings)
    if step == "server" and ctx["server_seconds"] >= 30:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.bind(("127.0.0.1", 0))
            ctx = dict(ctx, port=sock.getsockname()[1])
        secret = secrets.token_hex(10)
        cfg = user / "smoke.cfg"
        cfg.write_text(f'sv_password "{secret}"\nmp_warmup_time 120\n', encoding="utf-8")
        try:
            argv = step_argv(step, ctx, user)
            with ThreadPoolExecutor(max_workers=1) as pool:
                joins = pool.submit(check_joins, ctx, d, secret)
                p = run(argv, d, ctx["timeout"])
                findings.extend(joins.result())
                if secret in p.log:
                    findings.append("server: password appeared in log")
        finally:
            cfg.unlink(missing_ok=True)
    else:
        argv = step_argv(step, ctx, user)
        p = run(argv, d, ctx["timeout"])
    check_process(step, p, findings)
    if step == "version":
        base = (ctx["package"] / "base").resolve().as_posix()
        if base not in p.log.replace("\\", "/"):
            findings.append(f"version: the log does not name the package's base folder {base}")
    if step in ("benchmap", "menu", "playtest"):
        check_rendering(step, p, findings)
    if step == "benchmap":
        bench = user / "benchmarks" / f"{map_name}.json"
        frames = json.loads(bench.read_text(encoding="utf-8")).get("frames", 0) if bench.is_file() else 0
        if frames <= 0:
            findings.append(f"benchmap: no benchmark with frames > 0 ({bench})")
    if step == "menu":
        if not re.search(r"^menu: main$", p.log, re.M):
            findings.append("menu: the no-argument start did not open the main menu")
        if re.search(r"^map: \S+ ready", p.log, re.M):
            findings.append("menu: the no-argument start loaded a map")
    if step in ("playtest", "server"):
        check_match(step, p.log, map_name, findings)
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
    needs_display = {"benchmap", "menu", "playtest"} & set(steps)
    if needs_display and sys.platform.startswith("linux") and not os.environ.get("DISPLAY"):
        raise InfraError("no display (DISPLAY unset): run under xvfb-run -a -s '-screen 0 1280x720x24'")
    map_name = package_map(package)
    out = Path(args.out).resolve() if args.out else package.parent / "package_smoke"
    for s in steps:
        shutil.rmtree(out / s, ignore_errors=True)  # only this tool's own step folders
    return {"package": package, "map": map_name, "out": out, "build_id": args.build_id,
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
