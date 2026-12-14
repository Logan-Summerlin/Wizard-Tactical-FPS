#!/usr/bin/env python3
"""Windows portability check without Windows (ADR-0012, CI row "MinGW-w64").

Compiles every runtime translation unit (engine/, game/, apps/) with
x86_64-w64-mingw32-g++ -fsyntax-only, the way the Windows build sees them:
*_posix.cpp and *_gl.cpp files are skipped, *_win32.cpp and *_d3d11.cpp files
are included, and SOKOL_D3D11 is defined (the Windows default backend). A
second pass with SOKOL_GLCORE covers the GL backend files on Windows.

Runtime code is compiled with -fno-exceptions -fno-rtti, like the real build.
Exit code 1 if any file fails. Usage:

    python3 tools/ci/mingw_check.py [-j N] [--compiler x86_64-w64-mingw32-g++]
                                    [paths ...]   (default: engine game apps)
"""
from __future__ import annotations

import argparse
import concurrent.futures as cf
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

INCLUDES = [
    ".",
    "third_party/sokol",
    "third_party/stb",
    "third_party/SDL3/include",
    "third_party/miniaudio",
    "third_party/enet/include",
    "third_party/lz4",
    "third_party/xxhash",
    "third_party/tracy/public",
    "third_party/cgltf",
    "third_party/meshoptimizer/src",
    "third_party/doctest",
]

FLAGS = [
    "-std=c++20", "-fsyntax-only", "-fno-exceptions", "-fno-rtti",
    "-Wall", "-Wextra", "-Werror",
    "-Wno-unused-parameter", "-Wno-missing-field-initializers",
    "-Wno-stringop-overflow", "-Wno-class-memaccess",
    "-DWIN32_LEAN_AND_MEAN", "-DNOMINMAX",
]


def collect(paths: list[str], backend: str) -> list[Path]:
    files: list[Path] = []
    for p in paths:
        base = ROOT / p
        for f in sorted(base.rglob("*.cpp")):
            name = f.name
            if name.endswith("_posix.cpp"):
                continue
            if backend == "d3d11" and name.endswith("_gl.cpp"):
                continue
            if backend == "gl" and name.endswith("_d3d11.cpp"):
                continue
            files.append(f)
    return files


def check(compiler: str, f: Path, backend: str) -> tuple[Path, str, int, str]:
    define = "-DSOKOL_D3D11" if backend == "d3d11" else "-DSOKOL_GLCORE"
    cmd = [compiler, *FLAGS, define]
    for inc in INCLUDES:
        # Third-party headers are system headers: their warnings are not ours.
        cmd += (["-I", str(ROOT / inc)] if inc == "." else ["-isystem", str(ROOT / inc)])
    cmd.append(str(f))
    proc = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    return f, backend, proc.returncode, proc.stderr


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("paths", nargs="*", default=["engine", "game", "apps"])
    ap.add_argument("--compiler", default="x86_64-w64-mingw32-g++")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 2)
    args = ap.parse_args()

    if shutil.which(args.compiler) is None:
        print(f"mingw_check: compiler '{args.compiler}' not found", file=sys.stderr)
        return 2

    jobs: list[tuple[Path, str]] = []
    d3d_files = collect(args.paths, "d3d11")
    jobs += [(f, "d3d11") for f in d3d_files]
    # GL pass: only files whose meaning depends on the backend.
    gl_files = [f for f in collect(args.paths, "gl") if f.name.endswith("_gl.cpp") or "render" in f.parts]
    jobs += [(f, "gl") for f in gl_files]

    failures = 0
    with cf.ThreadPoolExecutor(max_workers=args.jobs) as ex:
        for f, backend, rc, err in ex.map(lambda j: check(args.compiler, *j), jobs):
            rel = f.relative_to(ROOT).as_posix()
            if rc != 0:
                failures += 1
                print(f"FAIL [{backend}] {rel}\n{err}")
    print(f"mingw_check: {len(jobs)} compiles, {failures} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
