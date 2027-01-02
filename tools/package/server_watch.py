#!/usr/bin/env python3
"""Watches a Linux machine that runs Spellstrike servers as systemd units `spellstrike@<port>`, and raises an alarm when

  core     the processor was busier than --core percent in each of the last ten minutes
  steal    other customers of the host took more than --steal percent of it in each of the last ten minutes
  skips    a server fell behind and skipped ticks (`skips` in its `ds: stats:` lines; start it with `-stats 60`)
  traffic  the machine sent more than --day-gb in the last 24 hours

An alarm is a line in the output, and a run of --notify with the text as its last argument. It comes again after an hour
if its cause is still there. The watch only tells: it stops no match.

  server_watch.py --notify /usr/local/bin/tell-me
"""
from __future__ import annotations

import argparse
import json
import re
import shlex
import socket
import subprocess
import sys
import time
from collections import deque
from dataclasses import dataclass, field
from pathlib import Path

MINUTE = 60
LASTING = 10  # minutes a load must last
DAY = 24 * 60  # minutes
REPEAT = 60  # minutes until the same alarm comes again


@dataclass
class Counters:
    """What the kernel has counted since the start of the machine."""
    busy: int
    steal: int
    total: int
    sent: int  # bytes, on all interfaces but the loopback


def parse_counters(stat: str, net_dev: str) -> Counters:
    user, nice, system, idle, iowait, irq, softirq, steal = map(int, stat.split("\n", 1)[0].split()[1:9])
    busy = user + nice + system + irq + softirq
    sent = sum(int(m[2].split()[8]) for m in re.finditer(r"^\s*(\S+):(.*)$", net_dev, re.M) if m[1] != "lo")
    return Counters(busy, steal, busy + steal + idle + iowait, sent)


def parse_skips(journal: str) -> dict[str, int]:
    """The newest `skips` of each server in lines of `journalctl -o json`."""
    skips = {}
    for line in journal.splitlines():
        entry = json.loads(line)
        m = re.search(r"ds: stats: .*\bskips=(\d+)", str(entry.get("MESSAGE")))
        if m:
            skips[entry.get("_SYSTEMD_UNIT", "?")] = int(m[1])
    return skips


@dataclass
class Limits:
    core: float
    steal: float
    day_gb: float


@dataclass
class Watch:
    """Takes the counters once a minute and says what is wrong."""
    limits: Limits
    last: Counters | None = None
    core: deque[float] = field(default_factory=lambda: deque(maxlen=LASTING))
    steal: deque[float] = field(default_factory=lambda: deque(maxlen=LASTING))
    sent: deque[int] = field(default_factory=lambda: deque(maxlen=DAY))
    skips: dict[str, int] = field(default_factory=dict)
    minute: int = 0
    told: dict[str, int] = field(default_factory=dict)  # alarm -> the minute it was raised

    def step(self, now: Counters, skips: dict[str, int]) -> list[str]:
        """The alarms of this minute."""
        self.minute += 1
        found = {}
        if self.last and now.total > self.last.total:
            total = now.total - self.last.total
            self.core.append(100 * (now.busy - self.last.busy) / total)
            self.steal.append(100 * (now.steal - self.last.steal) / total)
            self.sent.append(max(0, now.sent - self.last.sent))
        self.last = now
        for name, unit, values, limit in (("core", "processor busy", self.core, self.limits.core),
                                          ("steal", "processor taken by others (steal)", self.steal, self.limits.steal)):
            if len(values) == LASTING and min(values) > limit:
                found[name] = (f"{unit}: {sum(values) / LASTING:.0f}% on average for {LASTING} minutes, "
                               f"at most {limit:g}%")
        for server, count in skips.items():
            before = self.skips.get(server, 0)
            if count > before:  # a restarted server counts from 0
                found[f"skips {server}"] = f"{server} fell behind and skipped ticks {count - before} times"
        self.skips.update(skips)
        gb = sum(self.sent) / 1e9
        if gb > self.limits.day_gb:
            found["traffic"] = f"traffic: {gb:.0f} GB sent in 24 hours, at most {self.limits.day_gb:g}"
        alarms = []
        for name, text in found.items():
            if name.startswith("skips") or self.minute - self.told.get(name, -REPEAT) >= REPEAT:
                self.told[name] = self.minute
                alarms.append(text)
        return alarms


def read_skips(since: float) -> dict[str, int]:
    command = ["journalctl", "--unit", "spellstrike@*", "--since", f"@{since:.0f}", "--output", "json", "--quiet"]
    journal = subprocess.run(command, capture_output=True, text=True)
    if journal.returncode:  # also while no server has written a line yet
        print(f"server_watch: skips unknown: {journal.stderr.strip()}", file=sys.stderr, flush=True)
    return parse_skips(journal.stdout)


def raise_alarm(text: str, notify: list[str]) -> None:
    text = f"{socket.gethostname()}: {text}"
    print(f"ALARM: {text}", flush=True)
    if not notify:
        return
    try:
        subprocess.run([*notify, text], check=True, timeout=30)
    except (OSError, subprocess.SubprocessError) as e:
        print(f"server_watch: --notify failed: {e}", file=sys.stderr, flush=True)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--core", type=float, default=80.0, help="percent (default %(default)g)")
    ap.add_argument("--steal", type=float, default=5.0, help="percent (default %(default)g)")
    ap.add_argument("--day-gb", type=float, default=100.0, help="of this machine (default %(default)g)")
    ap.add_argument("--notify", type=shlex.split, default=[], help="command to run with the text of each alarm")
    a = ap.parse_args()
    watch = Watch(Limits(a.core, a.steal, a.day_gb))
    print(f"server_watch: core {a.core:g}%, steal {a.steal:g}%, {a.day_gb:g} GB a day", flush=True)
    since = time.time()
    while True:
        now = time.time()
        counters = parse_counters(Path("/proc/stat").read_text(), Path("/proc/net/dev").read_text())
        for text in watch.step(counters, read_skips(since)):
            raise_alarm(text, a.notify)
        since = now
        time.sleep(MINUTE)


if __name__ == "__main__":
    main()
