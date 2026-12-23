#!/usr/bin/env python3
"""Fuzzes the libFuzzer targets of a GRIM_FUZZ=ON build (linux-fuzz preset). ctest replays the corpora in every build.

Each target runs for --seconds on its corpus (tests/fuzz/corpus/<target>.zip, which CMake unpacks into the build), its
regressions and its dictionary; what it finds stays in <out>/work/<target> for the next run. An input that crashes,
leaks, hangs or runs out of memory is saved in <out>/crashes/<target> with a command that reproduces it: fix the bug,
then add the input to tests/fuzz/regressions/<target>.

--merge then rewrites the corpus archives with the smallest set of inputs that keeps the coverage found. The seed_*
files always stay. Reconfigure the build afterwards to unpack them.
"""
from __future__ import annotations

import concurrent.futures
import re
import shlex
import shutil
import zipfile
from pathlib import Path
from typing import Any

from common import ROOT, InfraError, Proc, Report, arguments, binary, cmake_cache, main_status, parse, run

FUZZ = ROOT / "tests" / "fuzz"
ENV = {"ASAN_OPTIONS": "detect_leaks=1:abort_on_error=1",
       "UBSAN_OPTIONS": f"halt_on_error=1:print_stacktrace=1:suppressions={ROOT / 'tools/ci/ubsan.supp'}"}
LIMITS = ["-rss_limit_mb=2048", "-timeout=5"]


def fuzz(a: Any, target: str) -> tuple[Proc, list[Path]]:
    work, crashes = a.out / "work" / target, a.out / "crashes" / target
    for d in (work, crashes):
        d.mkdir(parents=True, exist_ok=True)
    before = set(crashes.iterdir())
    dictionary = FUZZ / "dict" / f"{target}.dict"
    argv = [binary(a.build, f"grim_fuzz_{target}"), f"-max_total_time={a.seconds}", f"-artifact_prefix={crashes}/",
            *LIMITS, *([f"-dict={dictionary}"] if dictionary.is_file() else []), work,
            a.build / "tests/fuzz/corpus" / target]
    if (FUZZ / "regressions" / target).is_dir():
        argv.append(FUZZ / "regressions" / target)
    p = run(argv, a.out / "logs" / target, a.seconds * 3 + 120, ENV)
    return p, sorted(set(crashes.iterdir()) - before)


def report(rep: Report, log: Path, target: str, p: Proc, inputs: list[Path]) -> None:
    last = re.findall(r"^#(\d+)\s+\w+\s+cov: (\d+) ft: (\d+) corp: (\d+)", p.log, re.M)[-1:]
    rep.say(f"{target}: " + ("{} runs, {} edges, {} features, {} inputs".format(*last[0]) if last else "no result"))
    summary = re.search(r"SUMMARY: (.+)|ERROR: (libFuzzer: .+)|(runtime error: .+)", p.log)
    why = next(filter(None, summary.groups())) if summary else f"exit status {p.code}"
    for path in inputs:
        rep.fail(f"{target}: {why}\n  {shlex.join([p.argv[0], str(path)])}")
    if p.code != 0 and not inputs:
        rep.fail(f"{target}: {why}, no input saved (log {log / target})")


def merge(a: Any, target: str) -> str:
    """Replaces the inputs of the archive that are not seeds; the archive's bytes depend on its inputs alone."""
    archive, merged = FUZZ / "corpus" / f"{target}.zip", a.out / "merged" / target
    shutil.rmtree(merged, ignore_errors=True)
    merged.mkdir(parents=True)
    corpus = a.build / "tests/fuzz/corpus" / target
    p = run([binary(a.build, f"grim_fuzz_{target}"), "-set_cover_merge=1", "-use_counters=0", *LIMITS, merged, corpus,
             a.out / "work" / target], a.out / "logs" / f"{target}_merge", 1800, ENV)
    if p.code != 0:
        raise InfraError(f"merging {target} failed (log {a.out / 'logs' / f'{target}_merge'})")
    inputs = {f.name: f.read_bytes() for f in corpus.glob("seed_*")}
    seeds = set(inputs.values())
    inputs |= {f.name: data for f in merged.iterdir() if (data := f.read_bytes()) not in seeds}
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name in sorted(inputs):
            z.writestr(zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0)), inputs[name], zipfile.ZIP_DEFLATED)
    return f"{len(seeds)} seeds, {len(inputs) - len(seeds)} other inputs, {archive.stat().st_size} bytes"


def main() -> int:
    ap = arguments(__doc__)
    ap.add_argument("--targets", default="", help="comma-separated targets (default: all)")
    ap.add_argument("--seconds", type=int, default=60, help="per target")
    ap.add_argument("--merge", action="store_true", help="write what was found back to tests/fuzz/corpus")
    ap.add_argument("-j", "--jobs", type=int, default=2, help="targets at a time")
    a, rep = parse(ap)
    if cmake_cache(a.build).get("GRIM_FUZZ") != "ON":
        raise InfraError(f"{a.build} is not a GRIM_FUZZ=ON build (linux-fuzz preset)")
    targets = a.targets.split(",") if a.targets else sorted(f.name[:-9] for f in FUZZ.glob("*_fuzz.cpp"))
    for target in targets:
        binary(a.build, f"grim_fuzz_{target}")
    with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as pool:
        if a.seconds:
            for target, result in zip(targets, pool.map(lambda t: fuzz(a, t), targets)):
                report(rep, a.out / "logs", target, *result)
        if a.merge:
            for target, result in zip(targets, pool.map(lambda t: merge(a, t), targets)):
                rep.say(f"{target}: {result}")
    return rep.finish(f"{len(targets)} targets, {a.seconds} s each")


if __name__ == "__main__":
    main_status(main)
