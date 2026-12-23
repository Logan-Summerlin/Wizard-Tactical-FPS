#!/usr/bin/env python3
"""Compiles engine/, game/ and apps/ for Windows with MinGW-w64 -fsyntax-only: all files with the D3D11 backend, and
engine/render and the *_gl files with OpenGL. The third-party and the shader headers come from any built client."""
from __future__ import annotations

import concurrent.futures
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COMPILERS = ("x86_64-w64-mingw32-g++-posix", "x86_64-w64-mingw32-g++")
FLAGS = ["-std=c++20", "-fsyntax-only", "-fno-exceptions", "-fno-rtti", "-Wall", "-Wextra", "-Werror",
         "-Wno-unused-parameter", "-Wno-missing-field-initializers", "-Wno-stringop-overflow", "-Wno-class-memaccess",
         "-DWIN32_LEAN_AND_MEAN", "-DNOMINMAX", '-DGAME_BUILD_ID="dev"', f"-I{ROOT}"]
# Include roots below the vcpkg include directory, as the packages' CMake targets export them.
INCLUDE_ROOTS = ("", "doctest", "tracy", "recastnavigation", "GameNetworkingSockets")


def main() -> int:
    compiler = next(filter(None, map(shutil.which, COMPILERS)), None)
    shaders = next(ROOT.glob("build/*/gen/shaders/world.glsl.h"), None)
    sdl = shaders and next(shaders.parents[2].glob("vcpkg_installed/*/include/SDL3/SDL.h"), None)
    if not compiler or not sdl:
        print("mingw_check: skipped: needs a MinGW-w64 g++ and a client build (cmake --build --preset linux-gcc)")
        return 0
    includes = [w for d in INCLUDE_ROOTS for w in ("-isystem", str(sdl.parents[1] / d))] + [f"-I{shaders.parents[1]}"]
    files = [f for d in ("engine", "game", "apps") for f in sorted((ROOT / d).rglob("*.cpp"))
             if not f.name.endswith("_posix.cpp")]
    jobs = [(f, "SOKOL_D3D11") for f in files if not f.name.endswith("_gl.cpp")]
    jobs += [(f, "SOKOL_GLCORE") for f in files
             if ("render" in f.parts or f.name.endswith("_gl.cpp")) and not f.name.endswith("_d3d11.cpp")]

    def check(job: tuple[Path, str]) -> str:
        cmd = [compiler, *FLAGS, f"-D{job[1]}", *includes, str(job[0])]
        p = subprocess.run(cmd, capture_output=True, text=True)
        return f"{job[0].relative_to(ROOT)} ({job[1]})\n{p.stderr}" if p.returncode else ""

    with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count() or 2) as pool:
        failures = [text for text in pool.map(check, jobs) if text]
    print("\n".join([*failures, f"mingw_check: {len(jobs)} compiles, {len(failures)} failed"]))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
