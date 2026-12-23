#!/usr/bin/env python3
"""Runs the tests of a coverage build (linux-coverage preset) and reports line and branch coverage per module.

Writes <out>/html/index.html and <out>/coverage.json. There is no threshold: only failing tests fail.
"""
from __future__ import annotations

import json
import os
import shutil
import subprocess
from collections import defaultdict
from pathlib import Path

from common import ROOT, InfraError, arguments, cmake_cache, main_status, parse, run

FIRST_PARTY = ("engine", "game", "apps", "tools")


def llvm(*args: str) -> str:
    p = subprocess.run([f"{args[0]}-18", *args[1:]], capture_output=True, text=True)
    if p.returncode != 0:
        raise InfraError(f"{' '.join(args[:2])}: {p.stderr[-2000:]}")
    return p.stdout


def main() -> int:
    ap = arguments(__doc__)
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 2)
    a, rep = parse(ap)
    if cmake_cache(a.build).get("GRIM_COVERAGE") != "ON":
        raise InfraError(f"{a.build} is not a coverage build (linux-coverage preset)")
    raw, merged = a.out / "raw", a.out / "merged.profdata"
    shutil.rmtree(raw, ignore_errors=True)
    tests = json.loads(subprocess.run(["ctest", "--test-dir", a.build, "--show-only=json-v1"], capture_output=True,
                                      text=True, check=True).stdout)["tests"]
    p = run(["ctest", "--test-dir", a.build, "-j", a.jobs, "--output-on-failure"], a.out / "ctest", 3600,
            {"LLVM_PROFILE_FILE": str(raw / "%m-%p.profraw")})
    if p.code != 0:
        rep.fail(f"tests failed, the coverage is incomplete (log {a.out / 'ctest'})")
    llvm("llvm-profdata", "merge", "-sparse", *map(str, raw.glob("*.profraw")), "-o", str(merged))
    first, *more = dict.fromkeys(t["command"][0] for t in tests)
    options = [first, *(w for exe in more for w in ("-object", exe)), f"-instr-profile={merged}",
               r"-ignore-filename-regex=/(third_party|vcpkg_installed|build|tests)/"]
    llvm("llvm-cov", "show", "-format=html", f"-output-dir={a.out / 'html'}", *options)
    modules: dict[str, dict[str, list[int]]] = defaultdict(lambda: {"lines": [0, 0], "branches": [0, 0]})
    for f in json.loads(llvm("llvm-cov", "export", "-summary-only", *options))["data"][0]["files"]:
        parts = Path(os.path.relpath(f["filename"], ROOT)).parts
        for name in ["/".join(parts[:2]), "total"] if parts[0] in FIRST_PARTY else []:
            for kind, sums in modules[name].items():
                sums[0] += f["summary"][kind]["covered"]
                sums[1] += f["summary"][kind]["count"]
    percent = {name: {kind: round(100 * done / max(count, 1), 1) for kind, (done, count) in kinds.items()}
               for name, kinds in sorted(modules.items())}
    for name, kinds in percent.items():
        rep.say(f"{name:24} lines {kinds['lines']:5.1f}%  branches {kinds['branches']:5.1f}%")
    (a.out / "coverage.json").write_text(json.dumps(percent, indent=1) + "\n", encoding="utf-8")
    return rep.finish(f"{len(tests)} tests, lines {percent['total']['lines']}%, {a.out / 'html/index.html'}")


if __name__ == "__main__":
    main_status(main)
