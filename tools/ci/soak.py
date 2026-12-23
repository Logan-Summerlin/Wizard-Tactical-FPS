#!/usr/bin/env python3
"""Soak test of the dedicated server (QA principles section 5, stress and soak).

Runs spellstrike_ds from a build directory against compiled content with N
server-side bots (route "bhop"/"rotate" bots and wanderers) for M minutes,
optionally cycling maps every K minutes through the DS console (stdin
`map <name>`), and optionally with spike_netsim --connect clients for
sustained network activity. While it runs it samples the resident set size
(/proc/<pid>/status VmRSS) and collects the server's periodic stats lines
(spellstrike_ds -stats N: tick time, allocating ticks, tracked heap, RSS).

Checks (each failure is one finding):
  alive         the server process is alive for the whole run
  exit          it exits cleanly (status 0) after `quit`
  errors        no ERROR:/FATAL: log lines
  sanitizer     no AddressSanitizer / LeakSanitizer / UBSan reports
                (sanitized builds; skipped otherwise)
  rss_slope     memory growth after warm-up: least-squares slope of RSS over
                time with one intercept per map visit (map loads change the
                level, not the slope), each visit without its first
                --settle-seconds, <= --max-growth-kib-per-min
  rss_revisit   for maps visited at least three times: median RSS of the last
                visit minus the second visit (the first visit of each map is
                allocator warm-up), per minute between them,
                <= --max-growth-kib-per-min (catches per-map-change leaks)
  heap_slope,   the same two checks on the engine's tracked heap (spellstrike_ds
  heap_revisit  stats "heap=", mem_total_current): exact, allocator independent;
                the revisit check compares the first and the last visit
  rss_max       peak RSS <= --max-rss-mib (PROJECT_PLAN 5.3: <= 128 MB per match)
                (rss_* and tick_p99 are reported but not gated for sanitized
                builds: shadow memory, quarantine and sanitizer slowdown)
  tick_p99      run-wide tick time p99 (server histogram) < --max-p99-ms
  alloc_ticks   ticks that allocated heap memory, per minute after warm-up,
                <= --max-alloc-ticks-per-min
  skips         the 64 Hz loop never fell > 250 ms behind (ticks skipped)
  net_clients   spike_netsim --connect exits 0 (connected, no unexpected
                disconnects, prediction gate) when --net-clients > 0

Usage:
  python3 tools/ci/soak.py --build build/dev --base build/dev/base [--content content]
      [--minutes 10] [--bots 10] [--map ashford_keep] [--map-cycle-minutes 2]
      [--maps ashford_keep,mirewood_abbey,...] [--net-clients 6 --lag 50 --loss 2]
      [--sample-seconds 5] [--stats-seconds 5] [--warmup-minutes 1] [--settle-seconds 15]
      [--max-growth-kib-per-min 256] [--max-rss-mib 128] [--max-p99-ms 2.0]
      [--max-alloc-ticks-per-min 2] [--json results.json] [--log soak.log] [--quiet]

  --lag is the one-way delay in ms applied to the outgoing traffic of both the
  server (+net_fakelag) and the clients (spike_netsim --lag): 50 = 100 ms RTT.
  --loss is the loss percentage, applied the same way.

Output: one line per finding, "path:line: [check] message", then
"soak: OK (summary)" or "soak: FAIL (summary)". --json PATH writes
{"tool","ok","summary","duration_s","counts","findings","skipped"} plus
"config", "metrics", "rss_series" ([t_s, rss_kib]), "stats" (parsed DS
stats lines) and "maps" (map visits). Exit status: 0 ok, 1 failures,
2 usage or infrastructure error (missing binary/content, server did not start).

Requires Linux (/proc) and Python >= 3.10; stdlib only.
"""
from __future__ import annotations

import argparse
import json
import os
import pty
import re
import shlex
import shutil
import signal
import statistics
import subprocess
import sys
import tempfile
import threading
import time
from dataclasses import dataclass, field
from pathlib import Path

TOOL = "soak"
ROOT = Path(__file__).resolve().parents[2]

DEFAULT_MAPS = ("ashford_keep", "mirewood_abbey", "velthar_spire", "emberforge", "frostmere_harbor")
BOT_BEHAVIORS = ("bhop", "rotate", "wander")  # cycled; a route missing on a map falls back to wander

RE_PORT = re.compile(r"enet: listening on [0-9.]+:(\d+)")
RE_MAP_READY = re.compile(r"^map: ([A-Za-z0-9_-]+) ready in")
RE_ERROR = re.compile(r"^(ERROR|FATAL): ")
RE_SANITIZER = re.compile(
    r"(ERROR: (AddressSanitizer|LeakSanitizer|ThreadSanitizer)|runtime error:|"
    r"SUMMARY: (AddressSanitizer|UndefinedBehaviorSanitizer|LeakSanitizer|ThreadSanitizer))")
RE_STATS = re.compile(r"ds: stats: (.*)$")
RE_NETSIM_SUMMARY = re.compile(r"^(spike_netsim|gate|GATE|clients|prediction|server)\b", re.IGNORECASE)


class InfraError(Exception):
    """Usage or infrastructure problem (exit status 2)."""


# ---------------------------------------------------------------------------
# Pure helpers (unit-tested in tools/ci/tests/test_soak.py)
# ---------------------------------------------------------------------------

def linear_slope(points: list[tuple[float, float]]) -> float | None:
    """Least-squares slope dy/dx of (x, y) points; None if undetermined."""
    if len(points) < 2:
        return None
    mx = sum(p[0] for p in points) / len(points)
    my = sum(p[1] for p in points) / len(points)
    sxx = sum((p[0] - mx) ** 2 for p in points)
    if sxx <= 0.0:
        return None
    sxy = sum((p[0] - mx) * (p[1] - my) for p in points)
    return sxy / sxx


def pooled_slope(segments: list[list[tuple[float, float]]]) -> float | None:
    """Common least-squares slope of several segments, one intercept each.

    The within-segment regression: sum over segments of the centred cross
    products divided by the sum of centred squares. A level change between
    segments (a different map is loaded) does not count as growth.
    """
    sxx = 0.0
    sxy = 0.0
    for seg in segments:
        if len(seg) < 2:
            continue
        mx = sum(p[0] for p in seg) / len(seg)
        my = sum(p[1] for p in seg) / len(seg)
        sxx += sum((p[0] - mx) ** 2 for p in seg)
        sxy += sum((p[0] - mx) * (p[1] - my) for p in seg)
    if sxx <= 0.0:
        return None
    return sxy / sxx


def parse_vmrss_kib(status_text: str) -> int | None:
    """VmRSS in KiB from the text of /proc/<pid>/status."""
    for line in status_text.splitlines():
        if line.startswith("VmRSS:"):
            parts = line.split()
            if len(parts) >= 2 and parts[1].isdigit():
                return int(parts[1])
    return None


def parse_stats_line(line: str) -> dict[str, float | str] | None:
    """key=value pairs of a "ds: stats:" line (numbers as float, map as str)."""
    m = RE_STATS.search(line)
    if not m:
        return None
    out: dict[str, float | str] = {}
    for tok in m.group(1).split():
        if "=" not in tok:
            continue
        k, v = tok.split("=", 1)
        try:
            out[k] = float(v)
        except ValueError:
            out[k] = v
    return out


@dataclass
class Visit:
    """One map visit: [start_s, end_s) of soak time."""
    name: str
    start_s: float
    end_s: float


def split_visits(samples: list[tuple[float, float]], visits: list[Visit], settle_s: float,
                 from_s: float) -> list[tuple[Visit, list[tuple[float, float]]]]:
    """Samples per visit, dropping each visit's first settle_s and anything before from_s."""
    out = []
    for v in visits:
        lo = max(v.start_s + settle_s, from_s)
        seg = [p for p in samples if lo <= p[0] < v.end_s]
        out.append((v, seg))
    return out


def revisit_growth(per_visit: list[tuple[Visit, list[tuple[float, float]]]],
                   min_samples: int = 3, skip_first: int = 0) -> list[dict]:
    """Per map visited more than once: median value change, first vs last visit.

    skip_first visits of every map are not used as the reference (allocator
    warm-up). Returns [{"map", "first_s", "last_s", "delta_kib", "kib_per_min"}].
    """
    by_map: dict[str, list[tuple[Visit, list[tuple[float, float]]]]] = {}
    seen: dict[str, int] = {}
    for v, seg in per_visit:
        seen[v.name] = seen.get(v.name, 0) + 1
        if seen[v.name] <= skip_first:
            continue
        if len(seg) >= min_samples:
            by_map.setdefault(v.name, []).append((v, seg))
    out = []
    for name, lst in by_map.items():
        if len(lst) < 2:
            continue
        (v0, s0), (v1, s1) = lst[0], lst[-1]
        m0 = statistics.median(p[1] for p in s0)
        m1 = statistics.median(p[1] for p in s1)
        t0 = statistics.median(p[0] for p in s0)
        t1 = statistics.median(p[0] for p in s1)
        minutes = (t1 - t0) / 60.0
        out.append({"map": name, "first_s": round(t0, 1), "last_s": round(t1, 1),
                    "delta_kib": round(m1 - m0, 1),
                    "kib_per_min": round((m1 - m0) / minutes, 2) if minutes > 0 else None})
    return out


@dataclass
class Limits:
    max_growth_kib_per_min: float = 256.0
    max_rss_mib: float = 128.0
    max_p99_ms: float = 2.0
    max_alloc_ticks_per_min: float = 2.0
    max_skips: int = 0
    warmup_s: float = 60.0
    settle_s: float = 15.0


@dataclass
class RunData:
    """Everything a run produced, the input of evaluate()."""
    duration_s: float = 0.0
    rss: list[tuple[float, float]] = field(default_factory=list)          # (t_s, KiB)
    stats: list[tuple[float, dict]] = field(default_factory=list)         # (t_s, parsed stats line)
    visits: list[Visit] = field(default_factory=list)
    lines: list[tuple[float, str]] = field(default_factory=list)          # (t_s, log line)
    died_early: bool = False
    exit_code: int | None = None
    exit_after_quit_s: float | None = None
    sanitized: bool = False
    net_clients: int = 0
    netsim_exit: int | None = None
    netsim_lines: list[str] = field(default_factory=list)
    log_path: str = "soak.log"
    server_cmd: str = ""


def finding(check: str, message: str, *, subsystem: str, expected: str = "", actual: str = "",
            line: int = 0, file: str = "", severity: str = "error", repro: str = "") -> dict:
    return {"severity": severity, "subsystem": subsystem, "file": file, "line": line, "check": check,
            "message": message, "expected": expected, "actual": actual, "repro": repro}


def evaluate(run: RunData, lim: Limits, repro: str = "") -> tuple[list[dict], list[dict], dict]:
    """Applies the checks. Returns (findings, skipped, metrics)."""
    findings: list[dict] = []
    skipped: list[dict] = []
    metrics: dict = {}
    log = run.log_path

    def add(check, message, **kw):
        kw.setdefault("file", log)
        kw.setdefault("repro", repro)
        findings.append(finding(check, message, **kw))

    # alive / exit
    if run.died_early:
        add("alive", f"server exited during the run (status {run.exit_code})", subsystem="server",
            expected="running until quit", actual=f"exit {run.exit_code}")
    elif run.exit_code != 0:
        add("exit", f"server did not exit cleanly after quit (status {run.exit_code})", subsystem="server",
            expected="exit 0", actual=f"exit {run.exit_code}")

    # log scan
    errors = []
    sanitizer = []
    for i, (_, text) in enumerate(run.lines, start=1):
        if RE_SANITIZER.search(text):
            sanitizer.append((i, text))
        elif RE_ERROR.match(text):
            errors.append((i, text))
    metrics["error_lines"] = len(errors)
    metrics["warning_lines"] = sum(1 for _, t in run.lines if t.startswith("WARNING: "))
    for i, text in errors[:20]:
        add("errors", f"error log line: {text.strip()[:200]}", subsystem="server", line=i,
            expected="no ERROR/FATAL lines", actual=text.strip()[:200])
    if len(errors) > 20:
        add("errors", f"{len(errors) - 20} more error lines", subsystem="server")
    metrics["sanitizer_reports"] = len(sanitizer)
    if run.sanitized:
        for i, text in sanitizer[:20]:
            add("sanitizer", f"sanitizer report: {text.strip()[:200]}", subsystem="sanitizer", line=i,
                expected="no sanitizer reports", actual=text.strip()[:200])
    else:
        for i, text in sanitizer[:20]:  # still reported if it appears
            add("sanitizer", f"sanitizer-like line: {text.strip()[:200]}", subsystem="sanitizer", line=i)
        skipped.append({"what": "sanitizer reports", "reason": "the build is not sanitized (GRIM_SANITIZE empty)"})

    # memory. Under a sanitizer RSS is not the game's (shadow memory, the
    # quarantine of freed blocks grows until full) and tick times are several
    # times slower: those gates are skipped there (numbers still reported);
    # LeakSanitizer, the tracked heap and the allocation counts still apply.
    rss_gated = not run.sanitized
    rss = run.rss
    metrics["rss_samples"] = len(rss)
    if rss:
        peak = max(p[1] for p in rss)
        metrics["rss_peak_kib"] = peak
        metrics["rss_first_kib"] = rss[0][1]
        metrics["rss_last_kib"] = rss[-1][1]
        if not rss_gated:
            skipped.append({"what": "rss_max, rss_slope, rss_revisit",
                            "reason": f"sanitized build: RSS includes shadow memory and the quarantine "
                                      f"(peak {peak / 1024.0:.1f} MiB, reported only)"})
        elif peak > lim.max_rss_mib * 1024.0:
            add("rss_max", f"peak RSS {peak / 1024.0:.1f} MiB above the budget {lim.max_rss_mib:g} MiB",
                subsystem="memory", expected=f"<= {lim.max_rss_mib:g} MiB", actual=f"{peak / 1024.0:.1f} MiB")
    else:
        skipped.append({"what": "rss_max", "reason": "no RSS samples"})

    per_visit = split_visits(rss, run.visits, lim.settle_s, lim.warmup_s)
    segs = [seg for _, seg in per_visit if len(seg) >= 3]
    slope_s = pooled_slope(segs)
    whole = [p for p in rss if p[0] >= lim.warmup_s]
    metrics["rss_slope_overall_kib_per_min"] = (round(linear_slope(whole) * 60.0, 2)
                                                if linear_slope(whole) is not None else None)
    if slope_s is None:
        if rss_gated:
            skipped.append({"what": "rss_slope", "reason": "fewer than 3 RSS samples after warm-up in every map visit"})
        metrics["rss_slope_kib_per_min"] = None
    else:
        per_min = slope_s * 60.0
        metrics["rss_slope_kib_per_min"] = round(per_min, 2)
        if rss_gated and per_min > lim.max_growth_kib_per_min:
            add("rss_slope", f"RSS grows {per_min:.1f} KiB/min after warm-up (within map visits)",
                subsystem="memory", expected=f"<= {lim.max_growth_kib_per_min:g} KiB/min",
                actual=f"{per_min:.1f} KiB/min")
    # RSS between visits of the same map. The first visit of every map is
    # allocator warm-up: glibc's dynamic mmap threshold keeps memory resident
    # after the first unload (measured: +1.7-2.2 MiB from the first to the
    # second visit of ashford_gb/lab_movement, then flat over 14 more visits;
    # flat from the start with MALLOC_MMAP_THRESHOLD_ fixed). Compared from the
    # second visit on; the first-visit deltas are reported in the metrics.
    metrics["rss_revisits_from_first_visit"] = revisit_growth(per_visit)
    rev = revisit_growth(per_visit, skip_first=1)
    metrics["rss_revisits"] = rev
    if not rev and rss_gated:
        skipped.append({"what": "rss_revisit", "reason": "no map visited three times after warm-up "
                        "(the first visit of each map is allocator warm-up)"})
    for r in rev:
        if rss_gated and r["kib_per_min"] is not None and r["kib_per_min"] > lim.max_growth_kib_per_min:
            add("rss_revisit", f"RSS on {r['map']} grew {r['delta_kib']:.0f} KiB between visits "
                f"({r['kib_per_min']:.1f} KiB/min)", subsystem="memory",
                expected=f"<= {lim.max_growth_kib_per_min:g} KiB/min", actual=f"{r['kib_per_min']:.1f} KiB/min")

    # tick time, allocations, skips (server stats lines)
    if not run.stats:
        skipped.append({"what": "tick_p99, alloc_ticks, skips", "reason": "no 'ds: stats:' lines (server too old?)"})
    else:
        last = run.stats[-1][1]
        p99 = float(last.get("run_p99_ms", 0.0))
        metrics["tick_p99_ms"] = p99
        metrics["tick_run_ticks"] = int(last.get("run_ticks", 0))
        metrics["tick_over_2ms"] = int(last.get("run_over2ms", 0))
        metrics["tick_avg_ms"] = round(statistics.fmean(float(s.get("avg_ms", 0.0)) for _, s in run.stats), 4)
        metrics["tick_interval_p99_max_ms"] = max(float(s.get("p99_ms", 0.0)) for _, s in run.stats)
        metrics["tick_max_ms"] = max(float(s.get("max_ms", 0.0)) for _, s in run.stats)
        if run.sanitized:
            skipped.append({"what": "tick_p99", "reason": f"sanitized build: tick times are not representative "
                                                          f"(p99 {p99:.3f} ms, reported only)"})
        elif p99 >= lim.max_p99_ms:
            add("tick_p99", f"tick time p99 {p99:.3f} ms over the run", subsystem="timing",
                expected=f"< {lim.max_p99_ms:g} ms", actual=f"{p99:.3f} ms")
        after = [s for t, s in run.stats if t >= lim.warmup_s]
        alloc = sum(int(s.get("alloc_ticks", 0)) for s in after)
        minutes = (run.stats[-1][0] - lim.warmup_s) / 60.0 if after else 0.0
        metrics["alloc_ticks_after_warmup"] = alloc
        metrics["alloc_ticks_total"] = int(last.get("alloc_ticks_total", 0))
        if minutes > 0:
            rate = alloc / minutes
            metrics["alloc_ticks_per_min"] = round(rate, 3)
            if rate > lim.max_alloc_ticks_per_min:
                add("alloc_ticks", f"{alloc} allocating ticks after warm-up ({rate:.2f} per minute)",
                    subsystem="memory", expected=f"<= {lim.max_alloc_ticks_per_min:g} per minute",
                    actual=f"{rate:.2f} per minute")
        else:
            skipped.append({"what": "alloc_ticks", "reason": "no stats after warm-up"})
        skips = int(last.get("skips", 0))
        metrics["skips"] = skips
        if skips > lim.max_skips:
            add("skips", f"the 64 Hz loop fell more than 250 ms behind {skips} time(s)", subsystem="timing",
                expected=f"<= {lim.max_skips}", actual=str(skips))
        # The engine's tracked heap (mem_total_current): exact and allocator
        # independent, so a leak of engine allocations shows here first. Gated
        # within visits (slope) and between visits of the same map (revisit).
        heaps = [(t, float(s.get("heap", 0.0)) / 1024.0) for t, s in run.stats]
        metrics["heap_tracked_last_kib"] = round(float(last.get("heap", 0.0)) / 1024.0, 1)
        heap_visits = split_visits(heaps, run.visits, lim.settle_s, lim.warmup_s)
        hs = pooled_slope([seg for _, seg in heap_visits if len(seg) >= 3])
        metrics["heap_tracked_slope_kib_per_min"] = round(hs * 60.0, 3) if hs is not None else None
        if hs is not None and hs * 60.0 > lim.max_growth_kib_per_min:
            add("heap_slope", f"tracked heap grows {hs * 60.0:.1f} KiB/min after warm-up (within map visits)",
                subsystem="memory", expected=f"<= {lim.max_growth_kib_per_min:g} KiB/min",
                actual=f"{hs * 60.0:.1f} KiB/min")
        hrev = revisit_growth(split_visits(heaps, run.visits, lim.settle_s, 0.0))
        metrics["heap_tracked_revisits"] = hrev
        if not hrev:
            skipped.append({"what": "heap_revisit", "reason": "no map visited twice"})
        for r in hrev:
            if r["kib_per_min"] is not None and r["kib_per_min"] > lim.max_growth_kib_per_min:
                add("heap_revisit", f"tracked heap on {r['map']} grew {r['delta_kib']:.0f} KiB between visits "
                    f"({r['kib_per_min']:.1f} KiB/min)", subsystem="memory",
                    expected=f"<= {lim.max_growth_kib_per_min:g} KiB/min", actual=f"{r['kib_per_min']:.1f} KiB/min")

    # network clients
    if run.net_clients > 0:
        metrics["netsim_exit"] = run.netsim_exit
        if run.netsim_exit != 0:
            add("net_clients", f"spike_netsim --connect exited with status {run.netsim_exit}", subsystem="net",
                expected="exit 0 (gate pass)", actual=f"exit {run.netsim_exit}")
    else:
        skipped.append({"what": "net_clients", "reason": "--net-clients 0"})
    return findings, skipped, metrics


def summary_text(ok: bool, findings: list[dict], metrics: dict, run: RunData) -> str:
    def num(key, fmt="{:.2f}"):
        v = metrics.get(key)
        return "n/a" if v is None else fmt.format(v)
    peak = metrics.get("rss_peak_kib")
    parts = [f"{run.duration_s / 60.0:.1f} min", f"{len(run.visits)} map visit(s)",
             f"RSS peak {peak / 1024.0:.1f} MiB" if peak else "RSS n/a",
             f"slope {num('rss_slope_kib_per_min', '{:.1f}')} KiB/min",
             f"tick p99 {num('tick_p99_ms', '{:.3f}')} ms",
             f"alloc ticks/min {num('alloc_ticks_per_min', '{:.2f}')}"]
    if run.net_clients:
        parts.append(f"{run.net_clients} net clients exit {run.netsim_exit}")
    if not ok:
        parts.insert(0, f"{len(findings)} finding(s)")
    return ", ".join(parts)


# ---------------------------------------------------------------------------
# Running
# ---------------------------------------------------------------------------

def read_rss_kib(pid: int) -> int | None:
    try:
        with open(f"/proc/{pid}/status", encoding="ascii", errors="replace") as f:
            return parse_vmrss_kib(f.read())
    except OSError:
        return None


def build_is_sanitized(build: Path) -> bool:
    cache = build / "CMakeCache.txt"
    try:
        for line in cache.read_text(errors="replace").splitlines():
            if line.startswith("GRIM_SANITIZE:"):
                return bool(line.split("=", 1)[1].strip())
    except OSError:
        pass
    return False


def find_binary(build: Path, name: str) -> Path:
    for cand in (build / "bin" / name, build / name, build / "apps" / name / name):
        if cand.is_file() and os.access(cand, os.X_OK):
            return cand
    raise InfraError(f"{name} not found in {build}/bin (build the target first)")


class LineCollector(threading.Thread):
    """Reads a child's output lines, timestamps them and appends them to a log file.

    `fd` is a file descriptor: the master side of a pseudo-terminal, so the
    child's stdio is line buffered and stdout/stderr lines arrive whole, in
    order and on time (a pipe makes stdout block buffered).
    """

    def __init__(self, fd: int, t0: float, log_file, prefix: str = "", echo: bool = False):
        super().__init__(daemon=True)
        self.fd, self.t0, self.log_file, self.prefix, self.echo = fd, t0, log_file, prefix, echo
        self.lines: list[tuple[float, str]] = []
        self.lock = threading.Lock()

    def _emit(self, raw: bytes):
        t = time.monotonic() - self.t0
        text = raw.decode("utf-8", errors="replace").rstrip("\r")
        with self.lock:
            self.lines.append((t, text))
            if self.log_file:
                self.log_file.write(f"[{t:9.3f}] {self.prefix}{text}\n")
        if self.echo:
            print(f"{self.prefix}{text}", flush=True)

    def run(self):
        pending = b""
        while True:
            try:
                chunk = os.read(self.fd, 65536)
            except OSError:  # EIO: the child closed the terminal
                break
            if not chunk:
                break
            pending += chunk
            *whole, pending = pending.split(b"\n")
            for raw in whole:
                self._emit(raw)
        if pending:
            self._emit(pending)
        try:
            os.close(self.fd)
        except OSError:
            pass

    def snapshot(self) -> list[tuple[float, str]]:
        with self.lock:
            return list(self.lines)


def run_soak(args) -> RunData:
    build = Path(args.build).resolve()
    base = Path(args.base).resolve()
    content = Path(args.content).resolve() if args.content else None
    if not (base / "maps").is_dir():
        raise InfraError(f"{base}/maps not found (compiled content: tools/build_content.py)")
    maps = [m for m in args.maps.split(",") if m] if args.maps else list(DEFAULT_MAPS)
    first_map = args.map or maps[0]
    for m in {first_map, *(maps if args.map_cycle_minutes > 0 else [])}:
        if not (base / "maps" / f"{m}.gbsp").is_file():
            raise InfraError(f"map {m} not found: {base}/maps/{m}.gbsp")
    ds = find_binary(build, "spellstrike_ds")
    netsim = find_binary(build, "spike_netsim") if args.net_clients > 0 else None
    if args.bots + args.net_clients > 32:
        raise InfraError("--bots + --net-clients must be <= 32")

    run = RunData(sanitized=args.asan or build_is_sanitized(build), net_clients=args.net_clients)
    userdir = Path(tempfile.mkdtemp(prefix="soak_user_"))
    if args.log:
        log_path = Path(args.log).resolve()
    else:
        fd, tmp_log = tempfile.mkstemp(prefix="soak_", suffix=".log")
        os.close(fd)
        log_path = Path(tmp_log)
    run.log_path = str(log_path)
    env = dict(os.environ)
    env["TERM"] = "dumb"  # no ANSI colours on the pseudo-terminal
    if run.sanitized:
        supp = ROOT / "tools" / "ci" / "ubsan.supp"
        env.setdefault("ASAN_OPTIONS", "detect_leaks=1:halt_on_error=1:abort_on_error=0")
        env.setdefault("UBSAN_OPTIONS", "print_stacktrace=1:halt_on_error=1"
                       + (f":suppressions={supp}" if supp.is_file() else ""))

    cmd = [str(ds), "-basedir", str(base), "-userdir", str(userdir), "-stats", str(args.stats_seconds)]
    if content:
        cmd += ["-content", str(content)]
    if args.net_clients > 0:
        cmd += ["-ip", "127.0.0.1", "-port", "0"]
    else:
        cmd += ["-nonet"]
    cmd += ["+sv_maxplayers", str(max(1, args.bots + args.net_clients))]
    if args.net_clients > 0 and (args.lag > 0 or args.loss > 0):
        cmd += ["+net_fakelag", f"{args.lag:g}", "+net_fakeloss", f"{args.loss:g}"]
    cmd += ["+map", first_map]
    for i in range(args.bots):
        cmd += ["+bot_add", f"soak{i:02d}", BOT_BEHAVIORS[i % len(BOT_BEHAVIORS)]]
    run_cmd_text = " ".join(shlex.quote(c) for c in cmd)
    run.server_cmd = run_cmd_text
    total_s = args.minutes * 60.0
    visits = [Visit(first_map, 0.0, total_s)]

    log_file = open(log_path, "w", encoding="utf-8", errors="replace")
    log_file.write(f"# soak: {run_cmd_text}\n")
    t0 = time.monotonic()
    master, slave = pty.openpty()
    proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=slave, stderr=slave, text=True,
                            env=env, cwd=str(ROOT), bufsize=1)
    os.close(slave)
    collector = LineCollector(master, t0, log_file, echo=args.verbose)
    collector.start()
    netsim_proc = None
    netsim_collector = None
    try:
        # Wait for the first map (and the port when networking).
        port = None
        deadline = time.monotonic() + args.start_timeout
        ready = False
        while time.monotonic() < deadline:
            if proc.poll() is not None:
                break
            for _, text in collector.snapshot():
                m = RE_PORT.search(text)
                if m:
                    port = int(m.group(1))
                if RE_MAP_READY.search(text):
                    ready = True
            if ready and (port or args.net_clients == 0):
                break
            time.sleep(0.1)
        if not ready:
            proc.kill()
            proc.wait()
            collector.join(timeout=2)
            tail = "\n".join(t for _, t in collector.snapshot()[-20:])
            raise InfraError(f"server did not load {first_map} within {args.start_timeout:g} s "
                             f"(exit {proc.returncode}); last lines:\n{tail}\nlog: {log_path}")
        if netsim:
            ncmd = [str(netsim), "--connect", f"127.0.0.1:{port}", "--clients", str(args.net_clients),
                    "--seconds", f"{max(10.0, total_s - (time.monotonic() - t0) - 10.0):.0f}",
                    "--lag", f"{args.lag:g}", "--loss", f"{args.loss:g}", "--basedir", str(base)]
            if content:
                ncmd += ["--content", str(content)]
            log_file.write(f"# netsim: {' '.join(shlex.quote(c) for c in ncmd)}\n")
            nmaster, nslave = pty.openpty()
            netsim_proc = subprocess.Popen(ncmd, stdin=subprocess.DEVNULL, stdout=nslave, stderr=nslave,
                                           env=env, cwd=str(ROOT))
            os.close(nslave)
            netsim_collector = LineCollector(nmaster, t0, log_file, prefix="[netsim] ")
            netsim_collector.start()

        cycle_s = args.map_cycle_minutes * 60.0
        next_change = cycle_s if cycle_s > 0 else float("inf")
        map_index = maps.index(first_map) if first_map in maps else -1
        next_sample = 0.0
        while True:
            now = time.monotonic() - t0
            if proc.poll() is not None:
                run.died_early = True
                break
            if now >= total_s:
                break
            if now >= next_sample:
                kib = read_rss_kib(proc.pid)
                if kib is not None:
                    run.rss.append((round(now, 3), float(kib)))
                next_sample += args.sample_seconds
            if now >= next_change:
                map_index = (map_index + 1) % len(maps)
                name = maps[map_index]
                proc.stdin.write(f"map {name}\n")
                proc.stdin.flush()
                visits[-1].end_s = now
                visits.append(Visit(name, now, total_s))
                next_change += cycle_s
            time.sleep(min(0.2, max(0.0, min(next_sample, next_change, total_s) - now)))

        if not run.died_early:
            # Let the net clients finish first (they exit on their own timer).
            if netsim_proc is not None:
                try:
                    netsim_proc.wait(timeout=max(5.0, args.start_timeout))
                except subprocess.TimeoutExpired:
                    netsim_proc.terminate()
            t_quit = time.monotonic()
            try:
                proc.stdin.write("quit\n")
                proc.stdin.flush()
            except (BrokenPipeError, OSError):
                pass
            try:
                proc.wait(timeout=args.exit_timeout)
                run.exit_after_quit_s = round(time.monotonic() - t_quit, 2)
            except subprocess.TimeoutExpired:
                proc.send_signal(signal.SIGTERM)
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
                run.exit_after_quit_s = None
        run.exit_code = proc.returncode
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()
        if netsim_proc is not None:
            if netsim_proc.poll() is None:
                netsim_proc.kill()
            netsim_proc.wait()
            run.netsim_exit = netsim_proc.returncode
        collector.join(timeout=5)
        if netsim_collector:
            netsim_collector.join(timeout=5)
        log_file.close()
        if not args.keep_userdir:
            shutil.rmtree(userdir, ignore_errors=True)
    run.duration_s = time.monotonic() - t0
    # Exit status by signal -> negative returncode from Popen.
    run.lines = collector.snapshot()
    if netsim_collector:
        run.netsim_lines = [t for _, t in netsim_collector.snapshot()]
    # Map visits from the server's own "map: X ready" lines (precise timing).
    ready_times = [(t, RE_MAP_READY.search(text).group(1)) for t, text in run.lines if RE_MAP_READY.search(text)]
    if ready_times:
        vs = []
        for i, (t, name) in enumerate(ready_times):
            end = ready_times[i + 1][0] if i + 1 < len(ready_times) else run.duration_s
            vs.append(Visit(name, 0.0 if i == 0 else t, end))
        run.visits = vs
    else:
        run.visits = visits
    run.stats = [(t, s) for t, text in run.lines if (s := parse_stats_line(text)) is not None]
    return run


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", required=True, help="build directory with bin/spellstrike_ds")
    ap.add_argument("--base", required=True, help="compiled content directory (maps/*.gbsp)")
    ap.add_argument("--content", default=str(ROOT / "content"), help="source content (route files); '' = none")
    ap.add_argument("--minutes", type=float, default=10.0)
    ap.add_argument("--bots", type=int, default=10)
    ap.add_argument("--map", default="", help="first map (default: first of --maps)")
    ap.add_argument("--maps", default=",".join(DEFAULT_MAPS), help="map cycle, comma-separated")
    ap.add_argument("--map-cycle-minutes", type=float, default=0.0, help="change map every K minutes (0 = never)")
    ap.add_argument("--net-clients", type=int, default=0, help="spike_netsim --connect clients (0 = none)")
    ap.add_argument("--lag", type=float, default=50.0, help="one-way ms on both ends (50 = 100 ms RTT)")
    ap.add_argument("--loss", type=float, default=2.0, help="loss percent on both ends")
    ap.add_argument("--sample-seconds", type=float, default=5.0, help="RSS sampling period")
    ap.add_argument("--stats-seconds", type=int, default=5, help="server stats line period (spellstrike_ds -stats)")
    ap.add_argument("--warmup-minutes", type=float, default=1.0)
    ap.add_argument("--settle-seconds", type=float, default=15.0, help="ignored after each map load (RSS slope)")
    ap.add_argument("--max-growth-kib-per-min", type=float, default=256.0)
    ap.add_argument("--max-rss-mib", type=float, default=128.0)
    ap.add_argument("--max-p99-ms", type=float, default=2.0)
    ap.add_argument("--max-alloc-ticks-per-min", type=float, default=2.0)
    ap.add_argument("--max-skips", type=int, default=0)
    ap.add_argument("--asan", action="store_true", help="treat the build as sanitized (default: from CMakeCache)")
    ap.add_argument("--start-timeout", type=float, default=60.0)
    ap.add_argument("--exit-timeout", type=float, default=30.0)
    ap.add_argument("--json", default="", help="write results JSON here")
    ap.add_argument("--log", default="", help="write the server/netsim log here (default: a temp dir)")
    ap.add_argument("--keep-userdir", action="store_true")
    ap.add_argument("--verbose", action="store_true", help="echo the server output")
    args = ap.parse_args(argv)
    if args.minutes <= 0 or args.bots < 0 or args.net_clients < 0 or args.sample_seconds <= 0 \
            or args.stats_seconds <= 0:
        ap.error("--minutes, --sample-seconds and --stats-seconds must be > 0; --bots/--net-clients >= 0")
    if not sys.platform.startswith("linux"):
        print(f"{TOOL}: FAIL (Linux only: needs /proc/<pid>/status)")
        return 2
    repro = "python3 tools/ci/soak.py " + " ".join(shlex.quote(a) for a in (argv if argv is not None else sys.argv[1:]))
    t_start = time.monotonic()
    try:
        run = run_soak(args)
    except InfraError as e:
        msg = str(e)
        print(f"{TOOL}: FAIL (infrastructure: {msg.splitlines()[0]})")
        if "\n" in msg:
            print(msg, file=sys.stderr)
        if args.json:
            Path(args.json).write_text(json.dumps({
                "tool": TOOL, "ok": False, "summary": f"infrastructure: {msg.splitlines()[0]}",
                "duration_s": round(time.monotonic() - t_start, 2), "counts": {"findings": 0},
                "findings": [], "skipped": [{"what": "soak run", "reason": msg.splitlines()[0]}]}, indent=1))
        return 2
    lim = Limits(max_growth_kib_per_min=args.max_growth_kib_per_min, max_rss_mib=args.max_rss_mib,
                 max_p99_ms=args.max_p99_ms, max_alloc_ticks_per_min=args.max_alloc_ticks_per_min,
                 max_skips=args.max_skips, warmup_s=args.warmup_minutes * 60.0, settle_s=args.settle_seconds)
    findings, skipped, metrics = evaluate(run, lim, repro)
    metrics["exit_after_quit_s"] = run.exit_after_quit_s
    ok = not findings
    summary = summary_text(ok, findings, metrics, run)
    for f in findings:
        print(f"{f['file']}:{f['line']}: [{f['check']}] {f['message']}")
    for s in skipped:
        print(f"{TOOL}: skipped {s['what']}: {s['reason']}")
    netsim_tail = [t for t in run.netsim_lines if t.strip()][-12:]
    if netsim_tail:
        print(f"{TOOL}: spike_netsim (exit {run.netsim_exit}), last lines:")
        for t in netsim_tail:
            print(f"    {t}")
    print(f"{TOOL}: log {run.log_path}")
    print(f"{TOOL}: {'OK' if ok else 'FAIL'} ({summary})")
    if args.json:
        doc = {
            "tool": TOOL, "ok": ok, "summary": summary, "duration_s": round(time.monotonic() - t_start, 2),
            "counts": {"findings": len(findings), "skipped": len(skipped), "rss_samples": len(run.rss),
                       "stats_lines": len(run.stats), "map_visits": len(run.visits),
                       "log_lines": len(run.lines)},
            "findings": findings, "skipped": skipped,
            "config": {"build": args.build, "base": args.base, "content": args.content, "minutes": args.minutes,
                       "bots": args.bots, "maps": args.maps, "map_cycle_minutes": args.map_cycle_minutes,
                       "net_clients": args.net_clients, "lag_ms_one_way": args.lag, "loss_pct": args.loss,
                       "sanitized": run.sanitized, "server_cmd": run.server_cmd,
                       "limits": lim.__dict__},
            "metrics": metrics,
            "rss_series": [[t, kib] for t, kib in run.rss],
            "stats": [dict(t_s=round(t, 3), **s) for t, s in run.stats],
            "maps": [v.__dict__ for v in run.visits],
            "netsim_tail": netsim_tail,
        }
        Path(args.json).write_text(json.dumps(doc, indent=1))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
