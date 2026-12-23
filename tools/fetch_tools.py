#!/usr/bin/env python3
"""Downloads the pinned external tools into tools/bin/ (not committed). What is already there is kept.

  vcpkg  the package manager of the third-party libraries: a clone of the registry at the baseline of vcpkg.json (the
         version overrides need its history), with the vcpkg program its bootstrap script downloads
  shdc   sokol-shdc, which compiles shaders/*.glsl into headers for client builds
  ericw  ericw-tools (qbsp, vis, light), GPL: run as separate processes by grimc bridge, never linked
"""
from __future__ import annotations

import argparse
import io
import json
import platform
import subprocess
import sys
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BIN = ROOT / "tools" / "bin"
HOST = platform.system()  # Linux, Windows, Darwin
EXE = ".exe" if HOST == "Windows" else ""

VCPKG_REPO = "https://github.com/microsoft/vcpkg.git"
SHDC_URL = "https://raw.githubusercontent.com/floooh/sokol-tools-bin/4f5b2796806875dcf0a5a5dfa9f9dab462726a5e/bin"
SHDC_DIR = {"Linux": "linux", "Windows": "win32", "Darwin": "osx"}
ERICW_URL = "https://github.com/ericwa/ericw-tools/releases/download/v0.18.1/ericw-tools-v0.18.1"
ERICW_SUFFIX = {"Linux": "Linux", "Windows": "win64"}


def download(url: str) -> bytes:
    print(f"  downloading {url}", flush=True)
    with urllib.request.urlopen(url, timeout=120) as response:
        return response.read()


def write_program(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    path.chmod(0o755)


def fetch_vcpkg() -> None:
    repo = BIN / "vcpkg"
    baseline = json.loads((ROOT / "vcpkg.json").read_text(encoding="utf-8"))["builtin-baseline"]

    def git(*args: str, check: bool = True) -> subprocess.CompletedProcess:
        return subprocess.run(["git", *args], cwd=repo, check=check, capture_output=True, text=True)

    if not (repo / ".git").exists():
        print(f"  cloning {VCPKG_REPO}", flush=True)
        subprocess.run(["git", "clone", "--quiet", VCPKG_REPO, str(repo)], check=True)
    current = git("rev-parse", "HEAD").stdout.strip() == baseline
    if not current:
        if git("cat-file", "-e", f"{baseline}^{{commit}}", check=False).returncode != 0:
            git("fetch", "--quiet", "origin")
        git("-c", "advice.detachedHead=false", "checkout", "--quiet", baseline)
    if not current or not (repo / f"vcpkg{EXE}").exists():  # the registry commit pins the program too
        script = "bootstrap-vcpkg.bat" if HOST == "Windows" else "bootstrap-vcpkg.sh"
        subprocess.run([str(repo / script), "-disableMetrics"], cwd=repo, check=True)


def fetch_shdc() -> None:
    path = BIN / f"sokol-shdc{EXE}"
    if not path.exists():
        write_program(path, download(f"{SHDC_URL}/{SHDC_DIR[HOST]}/{path.name}"))


def fetch_ericw() -> None:
    out = BIN / "ericw-tools"
    if (out / f"qbsp{EXE}").exists():
        return
    if HOST not in ERICW_SUFFIX:
        print("ericw-tools: no binaries for this system; build them from source")
        return
    with zipfile.ZipFile(io.BytesIO(download(f"{ERICW_URL}-{ERICW_SUFFIX[HOST]}.zip"))) as z:
        for name in z.namelist():  # ericw-tools-<version>/bin/<file>
            path = Path(name)
            if path.parent.name == "bin" and not name.endswith("/"):
                write_program(out / path.name, z.read(name))


TOOLS = {"vcpkg": fetch_vcpkg, "shdc": fetch_shdc, "ericw": fetch_ericw}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--only", default=",".join(TOOLS), help="comma-separated tools (default: all)")
    names = ap.parse_args().only.split(",")
    if not set(names) <= set(TOOLS):
        ap.error(f"--only: a tool is not one of {', '.join(TOOLS)}")
    for name in names:
        TOOLS[name]()
        print(f"{name}: ready in {BIN}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
