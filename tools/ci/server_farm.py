#!/usr/bin/env python3
"""Many full matches on one processor core: how much of it, and of the memory, do they take?

Starts --matches servers pinned to --server-core, each with its own recorded Sunder match, and for each one a
spike_netsim with ten clients who run, jump and cast without a pause. When all of them are in, it measures for --seconds:
  core     what the servers use of the core, its whole load with the kernel's network code, and what the hypervisor gave
           to others (steal)
  ticks    the 99% tick time of the median and the slowest server, of each in its worst five seconds, and skipped ticks
  memory   of all servers (pages they share count once)
  gate     how many spike_netsim passed
It fails when a server dies or skips ticks, or a gate fails. Times are information: another machine has others.

  server_farm.py                                          15 matches here, the clients on the other cores
  server_farm.py --against ../before/build/linux-gcc      in turns with another build, --pairs times each
  server_farm.py --role servers                           the two halves on two machines; start the servers first
  server_farm.py --role clients --host 203.0.113.7

--build also takes the folder of an unpacked Linux package. Linux only.
"""
from __future__ import annotations

import os
import re
import shutil
import statistics
import subprocess
import time
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Any

from common import CONTENT, InfraError, Report, arguments, absolute, binary, main_status, map_list, parse, shipped_maps

CLIENTS = 10
STATS_SECONDS = 5
JOIN_TIMEOUT = 120.0  # the maps load and the clients connect; on two machines also the time to start the second half
CLIENT_MARGIN = 10  # seconds the clients play beyond the window: they do not all connect at once
LISTENING = re.compile(r"net: server listening on ")
ENTERED = re.compile(r"net: client \d+ '.*' entered the game")
LEFT = re.compile(r"net: (client \d+ '.*' disconnected|dropping client )")
TICK_HZ = os.sysconf("SC_CLK_TCK") if hasattr(os, "sysconf") else 100
# One second of freeze time: everybody fights nearly all the time, and no match waits for anybody.
MATCH = {"sv_maxplayers": CLIENTS, "sv_maxclients": CLIENTS, "mp_mode": "sunder", "mp_team_size": 5, "mp_bots": 0,
         "mp_warmup_time": 0, "mp_match_countdown": 0, "mp_freezetime": 1, "sv_hibernate": 0, "sv_conduct_kick": 0}


@dataclass
class CoreTimes:
    """Jiffies of one core since the start of the machine (/proc/stat)."""
    busy: int
    steal: int
    total: int


def parse_core(stat: str, core: int) -> CoreTimes:
    m = re.search(rf"^cpu{core} (.*)$", stat, re.M)
    if not m:
        raise InfraError(f"no core {core} on this machine")
    user, nice, system, idle, iowait, irq, softirq, steal = map(int, m[1].split()[:8])
    busy = user + nice + system + irq + softirq
    return CoreTimes(busy, steal, busy + idle + iowait + steal)


def parse_process_jiffies(stat: str) -> int:
    """User and system time in /proc/<pid>/stat; the name before them may hold spaces and brackets."""
    fields = stat.rpartition(")")[2].split()
    return int(fields[11]) + int(fields[12])


@dataclass
class Sample:
    """The servers at one moment."""
    seconds: float
    jiffies: int
    core: CoreTimes


@dataclass
class Result:
    servers_pct: float  # of the core
    core_pct: float
    steal_pct: float
    p99_median_ms: float
    p99_worst_ms: float
    skips: int
    memory_mib: float
    gates: int | None  # None: the clients run on another machine


def stats_lines(log: str) -> list[dict[str, float]]:
    lines = (dict(w.split("=", 1) for w in ln.split()) for ln in re.findall(r"ds: stats: (.*)$", log, re.M))
    return [{k: float(v) for k, v in ln.items() if k != "map"} for ln in lines]


def result_of(before: Sample, after: Sample, logs: list[tuple[str, str]], memory_kib: int) -> Result:
    """`logs`: of each server what it had written when the window began, and when it ended."""
    wall = (after.seconds - before.seconds) * TICK_HZ
    total = max(1, after.core.total - before.core.total)
    worst, skips = [], 0
    for start, end in logs:
        window = stats_lines(end[len(start):])
        if not window:
            raise InfraError(f"no stats lines in the window: at least {2 * STATS_SECONDS} seconds are needed")
        worst.append(max(ln["p99_ms"] for ln in window))
        skips += int(window[-1]["skips"] - (stats_lines(start) or [{"skips": 0}])[-1]["skips"])
    return Result(servers_pct=100 * (after.jiffies - before.jiffies) / wall,
                  core_pct=100 * (after.core.busy - before.core.busy) / total,
                  steal_pct=100 * (after.core.steal - before.core.steal) / total,
                  p99_median_ms=statistics.median(worst), p99_worst_ms=max(worst), skips=skips,
                  memory_mib=memory_kib / 1024, gates=None)


def describe(r: Result, matches: int) -> str:
    gates = "" if r.gates is None else f", gate passed by {r.gates} of {matches}"
    return (f"{r.servers_pct:.1f}% of the core ({r.servers_pct / matches:.2f}% a match; core {r.core_pct:.1f}% busy, "
            f"steal {r.steal_pct:.1f}%), ticks p99 {r.p99_median_ms:.2f} ms, slowest server {r.p99_worst_ms:.2f} ms, "
            f"{r.skips} skips, {r.memory_mib:.0f} MiB{gates}")


class Farm:
    """The processes of one run on this machine."""

    def __init__(self, a: Any, build: Path, out: Path) -> None:
        self.a, self.build, self.out = a, build, out
        self.servers: list[subprocess.Popen] = []
        self.clients: list[subprocess.Popen] = []
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir(parents=True)

    def start(self, argv: list[Any], log: Path, cores: set[int]) -> subprocess.Popen:
        with open(log, "wb") as f:
            return subprocess.Popen([str(w) for w in argv], stdin=subprocess.PIPE, stdout=f, stderr=subprocess.STDOUT,
                                    cwd=self.out, preexec_fn=lambda: os.sched_setaffinity(0, cores))

    def data(self, dash: str) -> list[Any]:
        """The compiled content; a build tree reads the definitions from the sources, a package has them in its pack."""
        tree = (self.build / "CMakeCache.txt").is_file()
        return [f"{dash}basedir", self.build / "base", *([f"{dash}content", CONTENT] if tree else [])]

    def start_servers(self) -> None:
        a = self.a
        for i in range(a.matches):
            cvars = MATCH | {"sv_autorecord": 0 if a.no_record else 1, "map": a.map_names[i % len(a.map_names)]}
            plus = [w for name, value in cvars.items() for w in (f"+{name}", value)]
            bind = ["-ip", "127.0.0.1"] if a.role == "both" else []
            self.servers.append(self.start(
                [binary(self.build, "spellstrike_ds"), *self.data("-"), "-userdir", self.out / f"server{i}", *bind,
                 "-port", a.port + i, "-stats", STATS_SECONDS, *plus], self.out / f"server{i}.txt", {a.server_core}))

    def start_clients(self) -> None:
        a = self.a
        cores = set(os.sched_getaffinity(0))
        if a.role == "both" and len(cores) > 1:
            cores -= {a.server_core}
        for i in range(a.matches):
            self.clients.append(self.start(
                [binary(self.build, "spike_netsim"), "--connect", f"{a.host}:{a.port + i}", "--clients", CLIENTS,
                 "--seconds", a.seconds + CLIENT_MARGIN, "--lag", f"{a.lag:g}", "--loss", f"{a.loss:g}", "--seed", i + 1,
                 "--map", a.map_names[i % len(a.map_names)], *self.data("--")],
                self.out / f"clients{i}.txt", cores))

    def log(self, i: int) -> str:
        return (self.out / f"server{i}.txt").read_text(encoding="utf-8", errors="replace")

    def check_alive(self) -> None:
        for i, server in enumerate(self.servers):
            if server.poll() is not None:
                raise InfraError(f"server {i} ended with status {server.returncode}, log {self.out / f'server{i}.txt'}")

    def wait_for(self, line: re.Pattern[str], count: int) -> None:
        """Until the log of every server has `count` such lines."""
        deadline = time.monotonic() + JOIN_TIMEOUT
        while True:
            self.check_alive()
            found = [len(line.findall(self.log(i))) for i in range(len(self.servers))]
            if min(found) >= count:
                return
            if time.monotonic() > deadline:
                raise InfraError(f"after {JOIN_TIMEOUT:.0f} s the logs of the servers have {found} lines "
                                 f"'{line.pattern}', {count} each expected")
            time.sleep(0.5)

    def sample(self) -> Sample:
        jiffies = sum(parse_process_jiffies(Path(f"/proc/{s.pid}/stat").read_text()) for s in self.servers)
        return Sample(time.monotonic(), jiffies, parse_core(Path("/proc/stat").read_text(), self.a.server_core))

    def memory_kib(self) -> int:
        rollups = (Path(f"/proc/{s.pid}/smaps_rollup").read_text() for s in self.servers)
        return sum(int(re.search(r"^Pss:\s+(\d+) kB", text, re.M)[1]) for text in rollups)

    def measure(self) -> Result:
        self.wait_for(ENTERED, CLIENTS)
        logs = [self.log(i) for i in range(len(self.servers))]
        before = self.sample()
        time.sleep(self.a.seconds)
        self.check_alive()
        after = self.sample()
        memory = self.memory_kib()
        pairs = [(start, self.log(i)) for i, start in enumerate(logs)]
        if any(LEFT.search(end) for _, end in pairs):
            raise InfraError(f"players left before the measurement was over, logs in {self.out}")
        return result_of(before, after, pairs, memory)

    def finish_clients(self) -> int:
        """Waits for the clients; returns how many passed their gate."""
        deadline = time.monotonic() + self.a.seconds + JOIN_TIMEOUT
        for c in self.clients:
            try:
                c.wait(timeout=max(1.0, deadline - time.monotonic()))
            except subprocess.TimeoutExpired:
                c.kill()
                c.wait()
        return sum(c.returncode == 0 for c in self.clients)

    def stop(self) -> None:
        for p in self.clients:
            p.kill()
        for s in self.servers:
            if s.poll() is None:
                s.stdin.write(b"quit\n")
                s.stdin.flush()
        for p in (*self.clients, *self.servers):
            try:
                p.wait(timeout=20)
            except subprocess.TimeoutExpired:
                p.kill()
                p.wait()
            p.stdin.close()


def map_names(a: Any) -> list[str]:
    """A build tree is asked for its maps; a package has them in its pack, where only the server finds them."""
    if (a.build / "CMakeCache.txt").is_file():
        return map_list(a.maps, [a.build / "base"])
    return shipped_maps() if a.maps == "shipped" else a.maps.split(",")


def run(a: Any, build: Path, out: Path) -> Result | int:
    """One run: what was measured, or on the machine of the clients how many gates passed."""
    farm = Farm(a, build, out)
    try:
        if a.role != "clients":
            farm.start_servers()
            farm.wait_for(LISTENING, 1)  # the maps are loaded
        if a.role == "servers":
            print(f"  ready: start the clients within {JOIN_TIMEOUT:.0f} s", flush=True)
        if a.role != "servers":
            farm.start_clients()
        if a.role == "clients":
            return farm.finish_clients()
        r = farm.measure()
        if a.role == "both":
            r.gates = farm.finish_clients()
        else:
            farm.wait_for(LEFT, CLIENTS)  # a server that ends first would fail their gate
        return r
    finally:
        farm.stop()


def judge(rep: Report, name: str, r: Result, matches: int) -> None:
    if r.skips:
        rep.fail(f"{name}: the servers fell behind and skipped ticks {r.skips} times")
    if r.gates is not None and r.gates < matches:
        rep.fail(f"{name}: the gate of spike_netsim failed for {matches - r.gates} of {matches} matches")


def compare(before: list[Result], after: list[Result]) -> list[str]:
    """Medians of the runs of two builds, one line for each measure."""
    lines = []
    for key, label, unit in (("servers_pct", "processor", "%"), ("p99_median_ms", "ticks p99", " ms"),
                             ("memory_mib", "memory", " MiB")):
        old, new = ([getattr(r, key) for r in runs] for runs in (before, after))
        a, b = statistics.median(old), statistics.median(new)
        lines.append(f"{label}: {a:.2f}{unit} ({min(old):.2f} to {max(old):.2f}) -> {b:.2f}{unit} ({min(new):.2f} to "
                     f"{max(new):.2f}), {100 * (b - a) / a:+.0f}%")
    return lines


def main() -> int:
    ap = arguments(__doc__)
    ap.add_argument("--matches", type=int, default=15)
    ap.add_argument("--seconds", type=int, default=20, help="length of the measurement (default %(default)s)")
    ap.add_argument("--maps", default="shipped", help="comma-separated, in turn for each match (default: the shipped maps)")
    ap.add_argument("--server-core", type=int, default=0, help="all servers run on this core (default %(default)s)")
    ap.add_argument("--no-record", action="store_true", help="the matches are not recorded (sv_autorecord 0)")
    ap.add_argument("--lag", type=float, default=30.0, help="one-way ms the clients add (default %(default)s)")
    ap.add_argument("--loss", type=float, default=1.0, help="percent of their packets lost (default %(default)s)")
    ap.add_argument("--against", type=absolute, help="another build to run in turns with --build")
    ap.add_argument("--pairs", type=int, default=5, help="runs of each build with --against (default %(default)s)")
    ap.add_argument("--role", choices=("both", "servers", "clients"), default="both")
    ap.add_argument("--host", default="127.0.0.1", help="--role clients: where the servers run")
    ap.add_argument("--port", type=int, default=27501, help="of the first match (default %(default)s)")
    a, rep = parse(ap)
    if not hasattr(os, "sched_setaffinity"):
        raise InfraError("needs Linux")
    if a.against and a.role != "both":
        raise InfraError("--against compares on one machine")
    a.map_names = map_names(a)
    builds = [a.against, a.build] if a.against else [a.build]
    results: dict[Path, list[Result]] = {build: [] for build in builds}
    passed = None
    for n in range(a.pairs if a.against else 1):
        for build in builds:
            r = run(a, build, a.out / ("before" if build == a.against else "run"))
            if isinstance(r, int):
                passed = r
                continue
            results[build].append(r)
            name = str(build) if a.against else "run"
            rep.say(f"{name}: {describe(r, a.matches)}")
            judge(rep, name, r, a.matches)
    data = {str(build): [asdict(r) for r in runs] for build, runs in results.items()}
    if passed is not None:
        if passed < a.matches:
            rep.fail(f"the gate of spike_netsim failed for {a.matches - passed} of {a.matches} matches")
        return rep.finish(f"{passed} of {a.matches} matches passed the gate")
    if a.against:
        for line in compare(results[a.against], results[a.build]):
            rep.say(line)
    return rep.finish(f"{a.matches} matches, {a.seconds} s a run, logs in {a.out}", runs=data)


if __name__ == "__main__":
    main_status(main)
