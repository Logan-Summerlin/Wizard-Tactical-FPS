#!/usr/bin/env python3
"""Prepares an Ubuntu 24.04 machine or cloud container: the apt packages, tools/fetch_tools.py, and one configure run
per preset, which fills vcpkg's binary cache: later build directories need not compile the third-party libraries.

--git-assets makes vcpkg rebuild GitHub's archive downloads from git clones (tools/vcpkg_git_assets.py), for networks
that refuse the archives. Set GRIM_VCPKG_GIT_ASSETS=1 in later sessions too, unless the cache has every library.
"""
from __future__ import annotations

import argparse
import os
import shlex
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APT_PACKAGES = {
    # The compilers are named to upgrade them: vcpkg's cache keys hash the compiler, so that machines share compiled
    # libraries only with the same build of it (.github/workflows/library-cache.yml).
    "build": "gcc-13 g++-13 ninja-build ccache pkg-config python3-numpy python3-pil",
    "client": "libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxkbcommon-dev "
              "libwayland-dev wayland-protocols libgl1-mesa-dev libegl1-mesa-dev libasound2-dev libpulse-dev "
              "libdbus-1-dev libudev-dev",
    "clang": "clang-18 llvm-18 libclang-rt-18-dev clang-format-18 clang-tidy-18 clang-tools-18",
    "display": "xvfb mesa-utils libgl1-mesa-dri",
    "mingw": "g++-mingw-w64-x86-64-posix",
}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--packages", default=",".join(APT_PACKAGES), help="groups of apt packages (default %(default)s)")
    ap.add_argument("--no-apt", action="store_true", help="skip the apt packages")
    ap.add_argument("--no-fetch", action="store_true", help="skip tools/fetch_tools.py")
    ap.add_argument("--presets", default="linux-gcc linux-asan", help='presets to configure ("" for none)')
    ap.add_argument("--git-assets", action="store_true", help="rebuild GitHub archives from git clones")
    ap.add_argument("--dry-run", action="store_true", help="print the commands only")
    a = ap.parse_args()
    root = [] if os.geteuid() == 0 else ["sudo"]
    steps = []
    if a.packages and not a.no_apt:
        apt = [*root, "env", "DEBIAN_FRONTEND=noninteractive", "apt-get", "-q", "-y"]
        packages = [name for group in a.packages.split(",") for name in APT_PACKAGES[group].split()]
        steps += [[*apt, "update"], [*apt, "install", "--no-install-recommends", *packages]]
    if not a.no_fetch:
        steps.append([sys.executable, "tools/fetch_tools.py"])
    steps += [["cmake", "--preset", preset] for preset in a.presets.split()]
    env = {**os.environ, **({"GRIM_VCPKG_GIT_ASSETS": "1"} if a.git_assets else {})}
    for step in steps:
        print(f"setup_env: {shlex.join(step)}", flush=True)
        if not a.dry_run and subprocess.run(step, cwd=ROOT, env=env).returncode != 0:
            print(f"setup_env: FAILED: {step[0]}", file=sys.stderr)
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
