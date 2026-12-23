#!/usr/bin/env python3
"""Download the external tools into tools/bin/ (not committed).

  * vcpkg        (MIT)   package manager for the third-party libraries
                         (ADR-0015). A full clone of microsoft/vcpkg checked
                         out at the builtin-baseline of vcpkg.json (the version
                         overrides there need the registry's history), plus the
                         vcpkg tool that its bootstrap script downloads.
                         cmake/GrimVcpkg.cmake finds it in tools/bin/vcpkg.
  * sokol-shdc   (zlib)  shader cross-compiler, used to regenerate
                         engine/render/shaders_gen/*.h from shaders/*.glsl
  * ericw-tools  (GPL)   qbsp / vis / light: the Phase 1 map compiler bridge.
                         Run only as separate processes, never linked
                         (PROJECT_PLAN §4.4, §22).

Usage:  python3 tools/fetch_tools.py [--only vcpkg|shdc|ericw]
"""
from __future__ import annotations

import argparse
import io
import json
import os
import platform
import shutil
import stat
import subprocess
import sys
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BIN = ROOT / "tools" / "bin"

SHDC_COMMIT = "4f5b2796806875dcf0a5a5dfa9f9dab462726a5e"
SHDC_URLS = {
    "linux": f"https://raw.githubusercontent.com/floooh/sokol-tools-bin/{SHDC_COMMIT}/bin/linux/sokol-shdc",
    "windows": f"https://raw.githubusercontent.com/floooh/sokol-tools-bin/{SHDC_COMMIT}/bin/win32/sokol-shdc.exe",
    "darwin": f"https://raw.githubusercontent.com/floooh/sokol-tools-bin/{SHDC_COMMIT}/bin/osx/sokol-shdc",
}

VCPKG_REPO = "https://github.com/microsoft/vcpkg.git"

ERICW_VERSION = "v0.18.1"
ERICW_URLS = {
    "linux": f"https://github.com/ericwa/ericw-tools/releases/download/{ERICW_VERSION}/ericw-tools-{ERICW_VERSION}-Linux.zip",
    "windows": f"https://github.com/ericwa/ericw-tools/releases/download/{ERICW_VERSION}/ericw-tools-{ERICW_VERSION}-win64.zip",
}


def host() -> str:
    s = platform.system().lower()
    if s.startswith("win"):
        return "windows"
    if s == "darwin":
        return "darwin"
    return "linux"


def download(url: str) -> bytes:
    print(f"  downloading {url}")
    with urllib.request.urlopen(url, timeout=120) as r:
        return r.read()


def make_executable(p: Path) -> None:
    p.chmod(p.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)


def fetch_shdc() -> None:
    h = host()
    name = "sokol-shdc.exe" if h == "windows" else "sokol-shdc"
    dst = BIN / name
    if dst.exists():
        print(f"sokol-shdc already present: {dst}")
        return
    data = download(SHDC_URLS[h])
    dst.write_bytes(data)
    make_executable(dst)
    print(f"sokol-shdc -> {dst}")


def vcpkg_baseline(root: Path = ROOT) -> str:
    """The vcpkg registry commit the manifest is pinned to (vcpkg.json builtin-baseline)."""
    return json.loads((root / "vcpkg.json").read_text(encoding="utf-8"))["builtin-baseline"]


def _git(*args: str, cwd: Path | None = None) -> str:
    return subprocess.run(["git", *args], cwd=cwd, check=True, capture_output=True, text=True).stdout.strip()


def fetch_vcpkg() -> None:
    dst = BIN / "vcpkg"
    commit = vcpkg_baseline()
    exe = dst / ("vcpkg.exe" if host() == "windows" else "vcpkg")
    if not (dst / ".git").exists():
        print(f"  cloning {VCPKG_REPO} (full history: vcpkg.json overrides need it)")
        subprocess.run(["git", "clone", "--quiet", VCPKG_REPO, str(dst)], check=True)
    head = _git("rev-parse", "HEAD", cwd=dst)
    rebootstrap = not exe.exists()
    if head != commit:
        if subprocess.run(["git", "cat-file", "-e", f"{commit}^{{commit}}"], cwd=dst,
                          capture_output=True).returncode != 0:
            print("  fetching the vcpkg registry")
            subprocess.run(["git", "fetch", "--quiet", "origin"], cwd=dst, check=True)
        subprocess.run(["git", "-c", "advice.detachedHead=false", "checkout", "--quiet", commit], cwd=dst, check=True)
        rebootstrap = True   # the vcpkg tool version is pinned by the registry commit
    if rebootstrap:
        script = "bootstrap-vcpkg.bat" if host() == "windows" else "bootstrap-vcpkg.sh"
        subprocess.run([str(dst / script), "-disableMetrics"], cwd=dst, check=True)
        print(f"vcpkg {commit[:12]} -> {dst}")
    else:
        print(f"vcpkg already present at the baseline {commit[:12]}: {dst}")


def fetch_ericw() -> None:
    h = host()
    if h not in ERICW_URLS:
        print("ericw-tools: no prebuilt binaries for this host; build from source.")
        return
    dst = BIN / "ericw-tools"
    marker = dst / ("qbsp.exe" if h == "windows" else "qbsp")
    if marker.exists():
        print(f"ericw-tools already present: {dst}")
        return
    data = download(ERICW_URLS[h])
    dst.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        for info in z.infolist():
            if info.is_dir():
                continue
            parts = Path(info.filename).parts
            # ericw-tools-vX-Linux/bin/<file>  ->  tools/bin/ericw-tools/<file>
            if "bin" not in parts:
                continue
            rel = Path(*parts[parts.index("bin") + 1:])
            out = dst / rel
            out.parent.mkdir(parents=True, exist_ok=True)
            with z.open(info) as src, open(out, "wb") as f:
                shutil.copyfileobj(src, f)
            if h != "windows":
                make_executable(out)
    print(f"ericw-tools {ERICW_VERSION} -> {dst}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--only", choices=["vcpkg", "shdc", "ericw"], help="fetch only one tool")
    args = ap.parse_args()
    BIN.mkdir(parents=True, exist_ok=True)
    if args.only in (None, "vcpkg"):
        fetch_vcpkg()
    if args.only in (None, "shdc"):
        fetch_shdc()
    if args.only in (None, "ericw"):
        fetch_ericw()
    return 0


if __name__ == "__main__":
    sys.exit(main())
