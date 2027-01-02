#!/usr/bin/env python3
"""Soak test of the dedicated server: ten bots play Sunder rounds for --minutes, with a map change every
--map-cycle-minutes; optionally network clients (spike_netsim --connect) with lag and loss take the places of some.

The server's own stats lines (spellstrike_ds -stats: tick times, allocating ticks, tracked heap, resident memory) are
checked after a warm-up:
  run      the server stays alive, logs no error or sanitizer report and exits 0 after `quit`; so do the net clients
  play     rounds end on every map
  memory   the resident memory and the tracked heap neither grow within a map visit (least-squares slope with one
           intercept per visit) nor between visits of the same map, and the peak stays under --max-rss-mib
  timing   run-wide tick p99, ticks that allocate, and the 64 Hz loop never more than 250 ms behind
A sanitized build skips the resident memory and tick time limits: they measure the sanitizer.
"""
from __future__ import annotations

import os
import re
import shutil
import socket
import statistics
import subprocess
import time
from pathlib import Path
from typing import Any

from common import CONTENT, ROOT, Report, arguments, binary, cmake_cache, main_status, map_list, parse

SANITIZER = re.compile(r"ERROR: \w+Sanitizer|runtime error:|SUMMARY: \w+Sanitizer")
ROUND = re.compile(r"sunder: round \d+ to the ")
STATS_SECONDS = 5
SETTLE_SECONDS = 15  # of each map visit, not used for the growth checks
MAX_GROWTH_KIB_PER_MIN = 256.0
MAX_P99_MS = 2.0
MAX_ALLOC_TICKS_PER_MIN = 2.0

Visit = tuple[str, list[dict[str, float]]]


def parse_stats(log: str) -> list[Visit]:
    """The stats lines (t in seconds; heap and rss in bytes), grouped by map visit."""
    visits: list[Visit] = []
    for line in re.findall(r"ds: stats: (.*)$", log, re.M):
        values = dict(word.split("=", 1) for word in line.split())
        name = values.pop("map")
        if not visits or visits[-1][0] != name:
            visits.append((name, []))
        visits[-1][1].append({k: float(v) for k, v in values.items()})
    return visits


def settled(visits: list[Visit], key: str, from_s: float) -> list[tuple[str, list[tuple[float, float]]]]:
    """(minutes, KiB) samples of each visit, without its settling time and everything before from_s."""
    return [(name, [(s["t"] / 60, s[key] / 1024) for s in samples
                    if s["t"] >= max(from_s, samples[0]["t"] + SETTLE_SECONDS)]) for name, samples in visits]


def slope(segments: list[list[tuple[float, float]]]) -> float | None:
    """The common least-squares slope of the segments, one intercept each: another map's level is not growth."""
    sxx = sxy = 0.0
    for seg in (s for s in segments if len(s) >= 3):
        mx, my = (statistics.fmean(p[i] for p in seg) for i in (0, 1))
        sxx += sum((x - mx) ** 2 for x, _ in seg)
        sxy += sum((x - mx) * (y - my) for x, y in seg)
    return sxy / sxx if sxx > 0 else None


def revisit_growth(visits: list[tuple[str, list[tuple[float, float]]]], skip: int) -> dict[str, float]:
    """Per map: KiB per minute between the medians of its first visit (after `skip` visits) and its last."""
    out = {}
    for name in dict.fromkeys(n for n, _ in visits):
        points = [tuple(statistics.median(p[i] for p in seg) for i in (0, 1)) for n, seg in visits if n == name and seg]
        if len(points) >= skip + 2:
            (x0, y0), (x1, y1) = points[skip], points[-1]
            out[name] = (y1 - y0) / (x1 - x0)
    return out


def check(rep: Report, visits: list[Visit], warmup: float, max_rss_mib: float, sanitized: bool) -> str:
    samples = [s for _, v in visits for s in v]
    last, peak = samples[-1], max(s["rss"] for s in samples) / 2**20
    after = [s for s in samples if s["t"] >= warmup]
    allocs = sum(s["alloc_ticks"] for s in after) / max((last["t"] - warmup) / 60, 1 / 60)
    if allocs > MAX_ALLOC_TICKS_PER_MIN:
        rep.fail(f"{allocs:.1f} ticks per minute allocate after the warm-up, at most {MAX_ALLOC_TICKS_PER_MIN:g}")
    if last["skips"] > 0:
        rep.fail(f"the server fell more than 250 ms behind {last['skips']:.0f} times")
    if not sanitized and last["run_p99_ms"] >= MAX_P99_MS:
        rep.fail(f"tick time p99 {last['run_p99_ms']:.3f} ms, under {MAX_P99_MS:g} expected")
    if not sanitized and peak > max_rss_mib:
        rep.fail(f"peak resident memory {peak:.1f} MiB, at most {max_rss_mib:g}")
    summary = [f"peak {peak:.1f} MiB, tick p99 {last['run_p99_ms']:.3f} ms, {allocs:.1f} allocating ticks/min"]
    # The first visit of each map warms the C allocator up; the tracked heap is exact and compares from the first.
    for key, from_s, skip in (("heap", 0.0, 0), ("rss", warmup, 1)):
        segments = settled(visits, key, from_s)
        growth = slope([seg for _, seg in settled(visits, key, warmup)])
        rates = {"within visits": growth} if growth is not None else {}
        rates |= {f"between visits of {name}": rate for name, rate in revisit_growth(segments, skip).items()}
        summary.append(f"{key} growth " + (f"{max(rates.values()):+.1f} KiB/min at most" if rates else "not measured"))
        for where, rate in rates.items():
            if rate > MAX_GROWTH_KIB_PER_MIN and not (sanitized and key == "rss"):
                rep.fail(f"{key} grows {rate:.0f} KiB/min {where}, at most {MAX_GROWTH_KIB_PER_MIN:g}")
    return ", ".join(summary)


def net_client_args(a: Any, port: int) -> list[Any]:
    seconds = max(10.0, a.minutes * 60 - 20)
    return [binary(a.build, "spike_netsim"), "--connect", f"127.0.0.1:{port}", "--clients", a.net_clients,
            "--seconds", f"{seconds:.0f}", "--lag", f"{a.lag:g}", "--loss", f"{a.loss:g}",
            "--basedir", a.build / "base", "--content", CONTENT]


def serve(a: Any, rep: Report, maps: list[str], env: dict[str, str]) -> str:
    """Runs the server for a.minutes, changing maps through its console; returns its log."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
    network = ["-nonet"]
    if a.net_clients:
        network = ["-ip", "127.0.0.1", "-port", port, "+net_fakelag", f"{a.lag:g}", "+net_fakeloss", f"{a.loss:g}"]
    argv = [binary(a.build, "spellstrike_ds"), "-basedir", a.build / "base", "-userdir", a.out / "user",
            "-content", CONTENT, "-stats", STATS_SECONDS, *network,
            "+sv_maxplayers", max(10, a.net_clients), "+mp_mode", "sunder", "+mp_archetypes", 1, "+mp_bots", 1,
            "+mp_match_countdown", 0, "+mp_freezetime", 3, "+mp_roundtime", 30, "+mp_maxrounds", 6, "+map", maps[0]]
    log, errors = a.out / "server.txt", a.out / "server_errors.txt"
    clients = None
    with open(log, "wb") as stdout, open(errors, "wb") as stderr:
        start = time.monotonic()
        server = subprocess.Popen([str(w) for w in argv], stdin=subprocess.PIPE, stdout=stdout, stderr=stderr,
                                  text=True, env=env, cwd=a.out)
        if a.net_clients:
            time.sleep(5)  # the map loads
            with open(a.out / "clients.txt", "wb") as f:
                clients = subprocess.Popen([str(w) for w in net_client_args(a, port)], stdout=f, stderr=f, env=env)
        changes = 1
        while server.poll() is None and time.monotonic() - start < a.minutes * 60:
            if a.map_cycle_minutes and time.monotonic() - start >= changes * a.map_cycle_minutes * 60:
                server.stdin.write(f"map {maps[changes % len(maps)]}\n")
                server.stdin.flush()
                changes += 1
            time.sleep(0.2)
        if server.poll() is not None:
            rep.fail(f"the server exited during the run (status {server.returncode}), log {log}")
        try:
            if clients and clients.wait(timeout=60) != 0:
                rep.fail(f"spike_netsim: exit status {clients.returncode}, log {a.out / 'clients.txt'}")
            if server.poll() is None:
                server.communicate("quit\n", timeout=30)
                if server.returncode != 0:
                    rep.fail(f"the server exited with status {server.returncode} after quit, log {log}")
        except subprocess.TimeoutExpired as e:
            rep.fail(f"{Path(e.cmd[0]).name} did not end in time, log {log}")
        finally:
            for child in filter(None, (server, clients)):
                child.kill()
                child.wait()
    return "".join(f.read_text(encoding="utf-8", errors="replace") for f in (log, errors))


def main() -> int:
    ap = arguments(__doc__)
    ap.add_argument("--minutes", type=float, default=10.0)
    ap.add_argument("--maps", default="shipped", help="map cycle, comma-separated (default: the shipped maps)")
    ap.add_argument("--map-cycle-minutes", type=float, default=1.0, help="0: stay on the first map")
    ap.add_argument("--net-clients", type=int, default=0)
    ap.add_argument("--lag", type=float, default=50.0, help="one-way ms, applied by the server and by the clients")
    ap.add_argument("--loss", type=float, default=2.0, help="percent, applied by the server and by the clients")
    ap.add_argument("--warmup-minutes", type=float, default=1.0)
    ap.add_argument("--max-rss-mib", type=float, default=32.0, help="(default %(default)g: a map that stays in "
                    "memory after the next one was loaded is too much)")
    a, rep = parse(ap)
    maps = map_list(a.maps, [a.build / "base"])
    sanitized = bool(cmake_cache(a.build).get("GRIM_SANITIZE"))
    shutil.rmtree(a.out / "user", ignore_errors=True)
    env = {**os.environ, "TERM": "dumb",
           "UBSAN_OPTIONS": f"print_stacktrace=1:halt_on_error=1:suppressions={ROOT / 'tools/ci/ubsan.supp'}"}
    log = serve(a, rep, maps, env)
    for line in [ln for ln in log.splitlines() if SANITIZER.search(ln) or ln.startswith(("ERROR: ", "FATAL: "))][:20]:
        rep.fail(f"log line: {line.strip()[:200]}")
    played = {name for name, text in re.findall(r"map '(\w+)' loaded(.*?)(?=map '\w+' loaded|\Z)", log, re.S)
              if ROUND.search(text)}
    if set(maps[:max(1, int(a.minutes / (a.map_cycle_minutes or a.minutes)))]) - played:
        rep.fail(f"rounds ended only on {', '.join(sorted(played)) or 'no map'}")
    visits = parse_stats(log)
    summary = check(rep, visits, a.warmup_minutes * 60, a.max_rss_mib, sanitized) if visits else "no stats lines"
    if not visits:
        rep.fail("the server printed no stats lines")
    return rep.finish(f"{a.minutes:g} minutes, {len(visits)} map visits, {summary}", visits=visits)


if __name__ == "__main__":
    main_status(main)
