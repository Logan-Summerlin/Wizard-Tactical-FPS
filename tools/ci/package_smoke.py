#!/usr/bin/env python3
"""Smoke test of an extracted playtest package: the executables run from its folder and must find base/ on their own.

  version    client -version names the package's base/ and the build id (no window)
  benchmap   the client's benchmark on the Play Offline map
  menu       a start without arguments opens the main menu and loads no map
  playtest   the console commands of the menu's Play Offline: the map, nine bots, a connected client
  server     spellstrike_ds with the same match for --server-seconds; meanwhile two network clients (spike_netsim) join
             with the server's password and one is refused without it (runs of 30 s or more)
The client steps run with graphics validation on and need a display.
"""
from __future__ import annotations

import json
import re
import secrets
import shutil
import socket
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import Any

from common import EXE, ROOT, InfraError, Report, absolute, arguments, main_status, need_display, run

sys.path.insert(0, str(ROOT / "tools"))
from package import EXECUTABLES, offline_map  # noqa: E402  (path set up above)

STEPS = ("version", "benchmap", "menu", "playtest", "server")
CLIENT, SERVER, NETSIM = EXECUTABLES["windows" if EXE else "linux"].values()


def join_problems(package: Path, out: Path, port: int, password: str) -> list[str]:
    """Two clients play with the password; one without it is refused. Exit 1 of the first is only its timing gate."""
    time.sleep(2)  # the server loads its map
    problems = []
    for name, count, key in (("join", 2, password), ("refused", 1, "")):
        p = run([package / NETSIM, "--basedir", package / "base", "--connect", f"localhost:{port}", "--clients", count,
                 "--seconds", "2", "--warmup", "1", "--behavior", "random", "--lag", "0", "--loss", "0",
                 "--side", "wardens"], out / name, 22, {"SPELLSTRIKE_PASSWORD": key})
        if password in p.log:
            problems.append("the password appears in the clients' output")
        played = "connections ok" in p.log and p.log.count("joined wardens") == 2 \
            and re.search(r"snapshots: [1-9]\d* received", p.log) and p.code in (0, 1)
        if name == "join" and not played:
            problems.append("two clients with the password could not play")
        if name == "refused" and ("wrong password" not in p.log or p.code == 0):
            problems.append("a client without the password was not refused")
    return problems


def serve(package: Path, out: Path, match: list[Any], seconds: int) -> tuple[Any, list[str]]:
    argv = [package / SERVER, "-userdir", out / "user", "-ticks", 64 * seconds]
    if seconds < 30:
        return run([*argv, "-nonet", *match], out, seconds + 120), []
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
    password = secrets.token_hex(10)
    cfg = out / "user" / "smoke.cfg"
    cfg.parent.mkdir(parents=True)
    cfg.write_text(f'sv_password "{password}"\nmp_warmup_time 120\n', encoding="utf-8")
    try:
        with ThreadPoolExecutor(max_workers=1) as pool:
            joins = pool.submit(join_problems, package, out, port, password)
            p = run([*argv, "-ip", "127.0.0.1", "-port", port, "+exec", "smoke.cfg", *match], out, seconds + 120)
            return p, joins.result() + (["the password appears in the server's log"] if password in p.log else [])
    finally:
        cfg.unlink()


def check_step(a: Any, step: str, map_name: str) -> list[str]:
    out = a.out / step
    shutil.rmtree(out, ignore_errors=True)
    client = [a.package / CLIENT, "-nomessagebox", "-userdir", out / "user", "-width", 1280, "-height", 720,
              "-windowed", "-gfxdebug", "-gfxstrict"]
    # What the menu's Start runs (offline_start_commands in game/client/cl_menu.cpp).
    match = ["+mp_mode", "sunder", "+mp_maxrounds", 16, "+mp_archetypes", 1, "+mp_bots", 1, "+map", map_name]
    problems: list[str] = []
    if step == "server":
        p, problems = serve(a.package, out, match, a.server_seconds)
    else:
        p = run({"version": [client[0], "-nomessagebox", "-version"],
                 "benchmap": [*client, "-benchmap", map_name, "-benchseconds", a.bench_seconds],
                 "menu": [*client, "-benchframes", a.playtest_frames],
                 "playtest": [*client, "-benchframes", a.playtest_frames, *match]}[step], out, 300)
    problems += p.problems()

    def need(ok: Any, problem: str) -> None:
        problems.extend([] if ok else [problem])

    if step in ("benchmap", "menu", "playtest"):
        problems += p.render_problems()
    if step in ("version", "server") and a.build_id:
        need(f"(build {a.build_id})" in p.log, f"the log does not name build {a.build_id}")
    if step == "version":
        need((a.package / "base").as_posix() in p.log.replace("\\", "/"), "the log does not name the package's base/")
    if step == "benchmap":
        result = out / "user" / "benchmarks" / f"{map_name}.json"
        need(result.is_file() and json.loads(result.read_text(encoding="utf-8"))["frames"] > 0, "no benchmark result")
    if step == "menu":
        need(re.search(r"^menu: main$", p.log, re.M), "the main menu did not open")
        need(not re.search(r"^map: \S+ ready", p.log, re.M), "a map was loaded")
    if step in ("playtest", "server"):
        need(f"map: {map_name} ready" in p.log, f"map {map_name} was not loaded")
        bots, want = len(re.findall(r"^bot_add: ", p.log, re.M)), 9 if step == "playtest" else 10
        need(bots == want or (step == "server" and bots > want), f"{bots} bots joined, expected {want}")
    if step == "playtest":
        need("connected to" in p.log, "the client did not connect to its own server")
    if step == "server":
        need(f"ds: {64 * a.server_seconds} ticks on {map_name}" in p.log, "no tick summary of the full run")
    return problems


def main() -> int:
    ap = arguments(__doc__)
    ap.add_argument("--package", type=absolute, required=True, help="the extracted SPELLSTRIKE folder")
    ap.add_argument("--build-id", help="the build id the executables must report")
    ap.add_argument("--steps", default=",".join(STEPS))
    ap.add_argument("--bench-seconds", type=int, default=10)
    ap.add_argument("--playtest-frames", type=int, default=1800)
    ap.add_argument("--server-seconds", type=int, default=60)
    a = ap.parse_args()
    a.out = a.out or a.package.parent / "package_smoke"
    rep = Report("package_smoke", a.json)
    steps = a.steps.split(",")
    map_name = offline_map(a.package / "base" / "default.cfg")
    if not map_name or not set(steps) <= set(STEPS):
        raise InfraError(f"{a.package} is not a playtest package, or a step is not one of {', '.join(STEPS)}")
    if set(steps) - {"version", "server"}:
        need_display()
    for step in steps:
        problems = check_step(a, step, map_name)
        rep.say(f"{step}: {'FAIL' if problems else 'ok'}")
        for problem in problems:
            rep.fail(f"{step}: {problem} (log {a.out / step})")
    return rep.finish(f"{len(steps)} steps")


if __name__ == "__main__":
    main_status(main)
