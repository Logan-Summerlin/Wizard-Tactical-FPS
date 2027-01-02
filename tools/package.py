#!/usr/bin/env python3
"""Builds a playtest package from a build directory and compiled content with pak0.gpk.

  python3 tools/package.py --build build/linux-release --content build/linux-release/base --out dist

Writes <out>/SPELLSTRIKE/ and its archive SPELLSTRIKE-mvp-<version>-<platform>-x64.{tar.gz,zip} with a .sha256 file:
the executables, base/ (the pack and the configs), PLAYTEST.md, HOSTING.md, on Linux server_watch.py, and LICENSES/ (the
libraries of vcpkg.json that the client links, and the licence files of the assets).

Writes the symbols of the executables to <out>/symbols/SPELLSTRIKE-mvp-<version>-<platform>-x64-symbols.zip. They turn the
addresses of a crash report into names: `addr2line -Cfe spellstrike.debug 0x1234` on Linux, the .pdb files on Windows.

The version is the build id the executables were built with (-DSPELLSTRIKE_BUILD_ID), else --version, else
<milestone>-<commit date>-<commit>, which --print-version prints for the build to use.
"""
from __future__ import annotations

import argparse
import datetime
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOP = "SPELLSTRIKE"
# Name in <build>/bin -> name in the package.
EXECUTABLES = {
    "linux": {"spellstrike": "spellstrike", "spellstrike_ds": "spellstrike_ds", "spike_netsim": "spike_netsim"},
    "windows": {"spellstrike.exe": "SPELLSTRIKE.exe", "spellstrike_ds.exe": "spellstrike_ds.exe",
                "spike_netsim.exe": "spike_netsim.exe"},
}
# What GameNetworkingSockets links without the manifest naming it.
GNS_LIBRARIES = ("openssl", "protobuf", "abseil", "utf8-range")


class Error(Exception):
    pass


def default_version(milestone: str) -> str:
    if not re.fullmatch(r"[a-z0-9]+(\.[a-z0-9]+)*", milestone):
        raise Error(f"--milestone '{milestone}': lower-case letters and digits, separated by '.' (m1, 1.0)")
    show = ["git", "show", "-s", "--abbrev=7", "--format=%h %ct"]
    commit, stamp = subprocess.run(show, cwd=ROOT, check=True, capture_output=True, text=True).stdout.split()
    date = datetime.datetime.fromtimestamp(int(stamp), datetime.timezone.utc)
    return f"{milestone}-{date:%Y%m%d}-{commit}"


def resolve_version(requested: str | None, build_id: str, milestone: str) -> str:
    if build_id != "dev" and requested not in (None, build_id):
        raise Error(f"--version {requested}, but the executables were built as {build_id}")
    version = build_id if build_id != "dev" else requested or default_version(milestone)
    if not re.fullmatch(r"[0-9A-Za-z][0-9A-Za-z.+-]*", version):  # the rule of apps/CMakeLists.txt
        raise Error(f"version '{version}': letters, digits, '.', '+' and '-' only")
    return version


def client_libraries(manifest: dict) -> list[str]:
    """The vcpkg ports linked into the client."""
    ports = [*manifest["dependencies"], *manifest["features"]["client"]["dependencies"]]
    names = {p if isinstance(p, str) else p["name"] for p in ports}
    return sorted(names.union(GNS_LIBRARIES if "gamenetworkingsockets" in names else ()))


def offline_map(default_cfg: Path) -> str:
    """The map of the main menu's Play Offline ("" when the config names none)."""
    text = default_cfg.read_text(encoding="utf-8") if default_cfg.is_file() else ""
    m = re.search(r'^\s*ui_offline_map\s+"?([^"\s]+)', text, re.M)
    return m[1] if m else ""


def check_content(content: Path) -> Path:
    """The pack: it must be newer than every loose file, and the content must hold the Play Offline map."""
    pack = content / "pak0.gpk"
    if not pack.is_file():
        raise Error(f"{pack} not found (tools/build_content.py --pack)")
    built = pack.stat().st_mtime
    newer = [f for f in content.rglob("*") if f.is_file() and f.suffix != ".gpk" and f.stat().st_mtime > built]
    if newer:
        raise Error(f"{pack} is older than {newer[0]}: build it again (copies must keep the file times)")
    name = offline_map(content / "default.cfg")
    if not name or not (content / "maps" / f"{name}.gbsp").is_file():
        raise Error(f"the Play Offline map '{name}' (ui_offline_map in default.cfg) is not in {content / 'maps'}")
    return pack


def collect_licences(share: Path, content: Path, dest: Path) -> None:
    dest.mkdir()
    libraries = client_libraries(json.loads((ROOT / "vcpkg.json").read_text(encoding="utf-8")))
    for port in libraries:
        if not (share / port / "copyright").is_file():
            raise Error(f"no licence of '{port}' in {share}")
        shutil.copy2(share / port / "copyright", dest / f"{port}.txt")
    assets = sorted(f.relative_to(content) for f in content.rglob("*")
                    if f.is_file() and re.search(r"(?i)ofl|licen[cs]e|copying", f.name))
    for path in assets:
        (dest / path).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(content / path, dest / path)
    lines = ["Licences of the third-party code and assets in this game.", "", "Libraries:", "",
             *(f"  {port}.txt" for port in libraries), "", "Assets:", "", *(f"  {path.as_posix()}" for path in assets)]
    (dest / "README.txt").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


def stage(a: argparse.Namespace, version: str, triplet: str) -> Path:
    pack = check_content(a.content)
    root = a.out / TOP
    shutil.rmtree(root, ignore_errors=True)
    (root / "base").mkdir(parents=True)
    bin_dir = a.build / "bin" / (a.config or "")
    for source, name in EXECUTABLES[a.platform].items():
        if not (bin_dir / source).is_file():
            raise Error(f"{bin_dir / source} is not built")
        shutil.copy2(bin_dir / source, root / name)
    for path in (pack, *a.content.glob("*.cfg")):
        shutil.copy2(path, root / "base")
    shutil.copy2(ROOT / "tools" / "package" / "HOSTING.md", root)
    if a.platform == "linux":
        shutil.copy2(ROOT / "tools" / "package" / "server_watch.py", root)
    guide = (ROOT / "tools" / "package" / "PLAYTEST.md").read_text(encoding="utf-8").replace("@BUILD_ID@", version)
    (root / "PLAYTEST.md").write_text(guide, encoding="utf-8", newline="\n")
    collect_licences(a.build / "vcpkg_installed" / triplet / "share", a.content, root / "LICENSES")
    return root


def symbols(a: argparse.Namespace, root: Path) -> Path:
    """The symbols of the staged executables in their own folder. The Linux ones are stripped of them."""
    out = a.out / "symbols" / TOP
    shutil.rmtree(out.parent, ignore_errors=True)
    out.mkdir(parents=True)
    for source, name in EXECUTABLES[a.platform].items():
        if a.platform == "windows":
            pdb = (a.build / "bin" / (a.config or "") / source).with_suffix(".pdb")
            if not pdb.is_file():
                raise Error(f"{pdb} is missing: use the preset windows-release")
            shutil.copy2(pdb, out / pdb.name)
            continue
        exe, debug = root / name, out / f"{name}.debug"
        subprocess.run(["objcopy", "--only-keep-debug", exe, debug], check=True)
        subprocess.run(["objcopy", "--strip-debug", f"--add-gnu-debuglink={debug}", exe], check=True)
    return out


def archive(root: Path, path: Path) -> None:
    """The staged folder in sorted order, without the packager's user, and its checksum in sha256sum format."""
    files = sorted(f for f in root.rglob("*") if f.is_file())
    if path.suffix == ".zip":
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for f in files:
                z.write(f, f.relative_to(root.parent).as_posix())
    else:
        def anonymous(info: tarfile.TarInfo) -> tarfile.TarInfo:
            info.uid = info.gid = 0
            info.uname = info.gname = ""
            return info

        with tarfile.open(path, "w:gz", compresslevel=9) as t:
            for f in files:
                t.add(f, f.relative_to(root.parent).as_posix(), recursive=False, filter=anonymous)
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    path.with_name(path.name + ".sha256").write_text(f"{digest}  {path.name}\n", encoding="utf-8", newline="\n")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", type=Path, help="CMake build directory")
    ap.add_argument("--content", type=Path, help="compiled content with pak0.gpk")
    ap.add_argument("--out", type=Path, default=Path("dist"))
    ap.add_argument("--version")
    ap.add_argument("--milestone", default="m1", help="of the default version")
    ap.add_argument("--platform", choices=EXECUTABLES, default="windows" if os.name == "nt" else "linux")
    ap.add_argument("--config", help="binaries in <build>/bin/<config> (Visual Studio)")
    ap.add_argument("--print-version", action="store_true", help="print the default version and exit")
    a = ap.parse_args()
    try:
        if a.print_version:
            print(resolve_version(a.version, "dev", a.milestone))
            return 0
        if not a.build or not a.content:
            ap.error("--build and --content are required")
        cache = dict(re.findall(r"^(\w+):\w+=(.*)$", (a.build / "CMakeCache.txt").read_text(encoding="utf-8"), re.M))
        version = resolve_version(a.version, cache.get("SPELLSTRIKE_BUILD_ID", "dev"), a.milestone)
        root = stage(a, version, cache["VCPKG_TARGET_TRIPLET"])
        path = a.out / f"{TOP}-mvp-{version}-{a.platform}-x64.{'zip' if a.platform == 'windows' else 'tar.gz'}"
        symbol_files = symbols(a, root)
        archive(root, path)
        archive(symbol_files, symbol_files.parent / f"{TOP}-mvp-{version}-{a.platform}-x64-symbols.zip")
    except (Error, OSError, subprocess.CalledProcessError) as e:
        print(f"package: error: {e}", file=sys.stderr)
        return 1
    print(f"package: {path} ({path.stat().st_size / 2**20:.1f} MiB)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
