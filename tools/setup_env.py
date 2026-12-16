#!/usr/bin/env python3
"""Prepare a Linux machine or cloud container to build and test the repository.

Runs, in order (each step can be skipped):

  1. apt packages: the Ubuntu 24.04 list of BUILDING.md section 1 (compilers,
     Ninja, ccache, the client's X11/Wayland/GL/audio headers, Xvfb, numpy and
     Pillow) plus the MinGW-w64 cross compiler (`dev.py lint` runs the Windows
     syntax check with it). Needs root or sudo.          [--no-apt]
  2. tools/fetch_tools.py: the pinned vcpkg, sokol-shdc and ericw-tools.
  3. The vcpkg binary cache: configures each preset of --presets once (default
     linux-gcc and linux-asan), so vcpkg builds the third-party libraries of
     their triplets now and stores them in its binary cache
     (VCPKG_DEFAULT_BINARY_CACHE, default ~/.cache/vcpkg/archives). Later
     build directories of those triplets, also `dev.py test-sanitize`, then
     restore the libraries instead of rebuilding them.    [--presets ""]

--git-assets makes vcpkg rebuild GitHub archive downloads with git
(tools/vcpkg_git_assets.py; the CMake option GRIM_VCPKG_GIT_ASSETS, set here
through the environment variable of the same name) for networks that refuse
GitHub's archive URLs but allow git clones. Set GRIM_VCPKG_GIT_ASSETS=1 in
the environment of later sessions too, unless the binary cache has every
library they need.

As a cloud environment's setup script (it runs in the directory that holds
the checkout):

    cd Wizard-Tactical-FPS && python3 tools/setup_env.py --git-assets

Usage:  python3 tools/setup_env.py [--no-apt] [--no-fetch] [--presets "linux-gcc linux-asan"]
                                   [--git-assets] [--dry-run]
Exit status 0 when every step passed, 1 when one failed. Python >= 3.10, stdlib only.
"""
from __future__ import annotations

import argparse
import os
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# BUILDING.md section 1 (the CI list), plus the MinGW-w64 cross compiler.
APT_PACKAGES = (
    "ninja-build", "ccache", "clang-18", "llvm-18", "libclang-rt-18-dev", "clang-format-18", "clang-tidy-18",
    "libx11-dev", "libxext-dev", "libxrandr-dev", "libxcursor-dev", "libxi-dev", "libxss-dev", "libxfixes-dev",
    "libxkbcommon-dev", "libwayland-dev", "wayland-protocols", "libgl1-mesa-dev", "libegl1-mesa-dev",
    "libasound2-dev", "libpulse-dev", "libdbus-1-dev", "libudev-dev", "pkg-config", "xvfb", "mesa-utils",
    "libgl1-mesa-dri", "python3-numpy", "python3-pil", "g++-mingw-w64-x86-64-posix",
)
DEFAULT_PRESETS = "linux-gcc linux-asan"


def apt_commands(is_root: bool) -> list[list[str]]:
    sudo = [] if is_root else ["sudo"]
    env = ["env", "DEBIAN_FRONTEND=noninteractive"]
    return [sudo + ["apt-get", "update", "-q"],
            sudo + env + ["apt-get", "install", "-y", "-q", "--no-install-recommends", *APT_PACKAGES]]


def plan(args: argparse.Namespace, is_root: bool) -> list[tuple[str, list[str]]]:
    """The (name, command) steps to run, in order."""
    steps: list[tuple[str, list[str]]] = []
    if not args.no_apt:
        names = ("apt update", "apt install")
        steps += list(zip(names, apt_commands(is_root)))
    py = sys.executable or "python3"
    if not args.no_fetch:
        steps.append(("fetch tools", [py, "tools/fetch_tools.py"]))
    for preset in args.presets.split():
        steps.append((f"vcpkg cache: {preset}", ["cmake", "--preset", preset]))
    return steps


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--no-apt", action="store_true", help="skip the apt packages")
    ap.add_argument("--no-fetch", action="store_true", help="skip tools/fetch_tools.py")
    ap.add_argument("--presets", default=DEFAULT_PRESETS,
                    help=f"presets to configure for the vcpkg binary cache (default \"{DEFAULT_PRESETS}\"; "
                         "\"\" for none)")
    ap.add_argument("--git-assets", action="store_true",
                    help="rebuild GitHub archive downloads with git (GRIM_VCPKG_GIT_ASSETS=1)")
    ap.add_argument("--dry-run", action="store_true", help="print the commands only")
    args = ap.parse_args(argv)

    is_root = hasattr(os, "geteuid") and os.geteuid() == 0
    if not args.no_apt and not is_root and not shutil.which("sudo"):
        print("setup_env: apt packages need root or sudo (or pass --no-apt)", file=sys.stderr)
        return 1
    env = dict(os.environ)
    if args.git_assets:
        env["GRIM_VCPKG_GIT_ASSETS"] = "1"
    for name, cmd in plan(args, is_root):
        print(f"setup_env: {name}: {' '.join(shlex.quote(c) for c in cmd)}", flush=True)
        if args.dry_run:
            continue
        code = subprocess.run(cmd, cwd=ROOT, env=env, check=False).returncode
        if code != 0:
            print(f"setup_env: {name}: FAILED (exit {code})", file=sys.stderr)
            return 1
    print("setup_env: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
