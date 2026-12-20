#!/usr/bin/env python3
"""Build a SPELLSTRIKE playtest package (docs/design/packaging.md, MVP_PLAN §7):
the release layout from a build directory and a compiled content directory,
an archive and its SHA-256 checksum.

  python3 tools/package.py --build build/linux-release --content build/linux-release/base --out dist
                           [--version V | --milestone m1] [--platform linux|windows] [--config Release]
  python3 tools/package.py --print-version [--milestone m1]

Layout inside the archive:

  SPELLSTRIKE/
    spellstrike | SPELLSTRIKE.exe   the client (finds base/ next to itself)
    spellstrike_ds[.exe]            the dedicated server (release smoke test, LAN games)
    base/pak0.gpk                   all compiled content (build_content.py --pack)
    base/*.cfg                      the configs of the content directory (also in the pack);
                                    default.cfg names the Play Offline map (ui_offline_map)
    PLAYTEST.md                     how to start, controls, known issues, bug reports
    LICENSES/                       third-party licences (vcpkg's copyright files of the
                                    libraries in the client: vcpkg.json's dependencies and
                                    its "client" feature) and asset licences found in the
                                    content directory (e.g. the fonts' OFL), README.txt

Output in --out: the staged folder SPELLSTRIKE/, the archive
SPELLSTRIKE-mvp-<version>-<platform>-x64.tar.gz (Linux) or .zip (Windows) and
<archive>.sha256 (sha256sum format).

Version (MVP_PLAN §7.1): --version; else the build's SPELLSTRIKE_BUILD_ID
(CMakeCache.txt) unless it is "dev"; else <milestone>-<YYYYMMDD>-<short commit>
(the commit date in UTC, so the id of a commit never changes). A --version that
differs from a build id other than "dev" is an error: the archive name and the
game must name the same build. --print-version prints the default id; the
release workflow passes it to CMake (-DSPELLSTRIKE_BUILD_ID) before building.

Exit status: 0 ok, 1 error (missing build output or content, stale pack,
no Play Offline map, missing licence, version mismatch). Python >= 3.10, stdlib only.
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
TEMPLATES = ROOT / "tools" / "package"
TOOL = "package"
TOP = "SPELLSTRIKE"
PACK = "pak0.gpk"
PLATFORMS = ("linux", "windows")
# Build id: the same rule as SPELLSTRIKE_BUILD_ID in apps/CMakeLists.txt.
VERSION_RE = re.compile(r"^[0-9A-Za-z][0-9A-Za-z.+-]*$")
# Milestone: a name (m1, rc2) or a release number (1.0, the mvp-1.0 tag of MVP_PLAN M9).
MILESTONE_RE = re.compile(r"^[a-z0-9]+(\.[a-z0-9]+)*$")
# Asset licence files in the content directory (fonts/ShareTechMono-OFL.txt, ...).
ASSET_LICENCE_RE = re.compile(r"(?i)(ofl|licen[cs]e|copying)")
# executable name in <build>/bin -> name in the package, per platform.
EXECUTABLES = {
    "linux": {"spellstrike": "spellstrike", "spellstrike_ds": "spellstrike_ds", "spike_netsim": "spike_netsim"},
    "windows": {"spellstrike.exe": "SPELLSTRIKE.exe", "spellstrike_ds.exe": "spellstrike_ds.exe", "spike_netsim.exe": "spike_netsim.exe"},
}


class Error(Exception):
    pass


# --- version -------------------------------------------------------------------

def git(*args: str) -> str:
    try:
        out = subprocess.run(["git", *args], cwd=ROOT, check=True, capture_output=True, text=True)
    except (OSError, subprocess.CalledProcessError) as ex:
        raise Error(f"git {' '.join(args)} failed ({ex}); pass --version") from ex
    return out.stdout.strip()


def git_commit() -> tuple[str, datetime.date]:
    """Short hash and UTC commit date of HEAD."""
    short = git("rev-parse", "--short=7", "HEAD")
    stamp = int(git("show", "-s", "--format=%ct", "HEAD"))
    return short, datetime.datetime.fromtimestamp(stamp, datetime.timezone.utc).date()


def default_version(milestone: str) -> str:
    if not MILESTONE_RE.match(milestone):
        raise Error(f"--milestone '{milestone}': lower-case letters and digits, parts separated by '.' (e.g. m1 or 1.0)")
    short, date = git_commit()
    return f"{milestone}-{date:%Y%m%d}-{short}"


def resolve_version(requested: str | None, build_id: str | None, milestone: str) -> str:
    """The package version: see the module docstring."""
    built = build_id if build_id and build_id != "dev" else None
    if requested and built and requested != built:
        raise Error(f"--version {requested} but the executables were built as {built} "
                    f"(SPELLSTRIKE_BUILD_ID): reconfigure with -DSPELLSTRIKE_BUILD_ID={requested} or drop --version")
    version = requested or built or default_version(milestone)
    if not VERSION_RE.match(version):
        raise Error(f"version '{version}': use letters, digits, '.', '+' and '-' only")
    return version


# --- build directory -----------------------------------------------------------

def read_cmake_cache(build: Path) -> dict[str, str]:
    cache = build / "CMakeCache.txt"
    if not cache.is_file():
        raise Error(f"{cache} not found: --build must be a configured CMake build directory")
    values: dict[str, str] = {}
    for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
        m = re.match(r"^([A-Za-z0-9_.+-]+):[A-Z_]+=(.*)$", line)
        if m:
            values[m.group(1)] = m.group(2)
    return values


def find_bin_dir(build: Path, platform: str, config: str | None) -> Path:
    """<build>/bin, or <build>/bin/<config> of a multi-config generator (Visual Studio)."""
    client = next(iter(EXECUTABLES[platform]))
    cands = [build / "bin" / config] if config else [build / "bin", build / "bin" / "Release",
                                                     build / "bin" / "RelWithDebInfo"]
    for c in cands:
        if (c / client).is_file():
            return c
    raise Error(f"no {client} in {', '.join(str(c) for c in cands)} (build the spellstrike target)")


def runtime_ports(manifest: Path) -> list[str]:
    """vcpkg ports linked into the client: the manifest's dependencies and its "client" feature."""
    doc = json.loads(manifest.read_text(encoding="utf-8"))
    deps = list(doc.get("dependencies", []))
    deps += doc.get("features", {}).get("client", {}).get("dependencies", [])
    names = {d if isinstance(d, str) else d["name"] for d in deps}
    if "gamenetworkingsockets" in names:
        names.update(("openssl", "protobuf", "abseil", "utf8-range"))
    return sorted(names)


# --- staging -------------------------------------------------------------------

def offline_map(default_cfg: Path) -> str:
    """The map of the main menu's Play Offline: the ui_offline_map line of default.cfg ("" when missing)."""
    if not default_cfg.is_file():
        return ""
    m = re.search(r'^\s*ui_offline_map\s+"?([^"\s]+)', default_cfg.read_text(encoding="utf-8"), re.M)
    return m.group(1) if m else ""


def check_content(content: Path) -> Path:
    """The pack must exist, be newer than every loose file, and hold the map Play Offline loads."""
    pack = content / PACK
    if not pack.is_file():
        raise Error(f"{pack} not found: build the content with "
                    f"python3 tools/build_content.py --bin <build>/bin --out {content} --pack")
    pack_time = pack.stat().st_mtime
    newer = sorted(str(f.relative_to(content)) for f in content.rglob("*")
                   if f.is_file() and f.suffix != ".gpk" and f.stat().st_mtime > pack_time)
    if newer:
        raise Error(f"{pack} is older than {len(newer)} file(s) of the content directory (first: {newer[0]}): "
                    f"rebuild it with tools/build_content.py --pack, and copy the directory only with its "
                    f"file times (tar, cp -p; a workflow artifact loses them)")
    m = offline_map(content / "default.cfg")
    if not m:
        raise Error(f"{content / 'default.cfg'} sets no ui_offline_map (the map of the main menu's Play Offline)")
    if not (content / "maps" / f"{m}.gbsp").is_file():
        raise Error(f"default.cfg: Play Offline loads map '{m}', but {content / 'maps' / (m + '.gbsp')} does not exist")
    return pack


def collect_licences(build: Path, cache: dict[str, str], content: Path, dest: Path) -> list[str]:
    """Copies the licences into dest; returns the README lines describing them."""
    triplet = cache.get("VCPKG_TARGET_TRIPLET")
    if not triplet:
        raise Error("the build has no VCPKG_TARGET_TRIPLET: packages need the vcpkg install tree for the "
                    "third-party licences (configure with GRIM_VCPKG=ON, the default)")
    share = build / "vcpkg_installed" / triplet / "share"
    lines = ["Licences of the third-party code and assets in this game.", "", "Libraries:", ""]
    dest.mkdir(parents=True)
    for port in runtime_ports(ROOT / "vcpkg.json"):
        src = share / port / "copyright"
        if not src.is_file():
            raise Error(f"no licence for '{port}': {src} not found")
        shutil.copy2(src, dest / f"{port}.txt")
        lines.append(f"  {port}.txt")
    lines += ["", "Assets:", ""]
    for f in sorted(p for p in content.rglob("*") if p.is_file() and ASSET_LICENCE_RE.search(p.name)):
        rel = f.relative_to(content)
        (dest / rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(f, dest / rel)
        lines.append(f"  {rel.as_posix()}")
    return lines


def stage(args: argparse.Namespace, version: str, cache: dict[str, str]) -> Path:
    build, content, out = Path(args.build).resolve(), Path(args.content).resolve(), Path(args.out).resolve()
    pack = check_content(content)
    bindir = find_bin_dir(build, args.platform, args.config)
    root = out / TOP
    if root.exists():
        shutil.rmtree(root)  # only the staged folder this tool writes
    base = root / "base"
    base.mkdir(parents=True)
    for src_name, dst_name in EXECUTABLES[args.platform].items():
        src = bindir / src_name
        if not src.is_file():
            raise Error(f"{src} not found (build the {src_name.split('.')[0]} target)")
        shutil.copy2(src, root / dst_name)
    shutil.copy2(pack, base / PACK)
    for cfg in sorted(content.glob("*.cfg")):
        shutil.copy2(cfg, base / cfg.name)
    shutil.copy2(TEMPLATES / "HOSTING.md", root / "HOSTING.md")
    notes = (TEMPLATES / "PLAYTEST.md").read_text(encoding="utf-8").replace("@BUILD_ID@", version)
    (root / "PLAYTEST.md").write_text(notes, encoding="utf-8", newline="\n")
    lines = collect_licences(build, cache, content, root / "LICENSES")
    (root / "LICENSES" / "README.txt").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    return root


# --- archive -------------------------------------------------------------------

def archive_name(version: str, platform: str) -> str:
    ext = "zip" if platform == "windows" else "tar.gz"
    return f"{TOP}-mvp-{version}-{platform}-x64.{ext}"


def write_archive(root: Path, path: Path) -> None:
    """Archives root (as SPELLSTRIKE/...) in sorted order; tar keeps the executable bits."""
    files = sorted(p for p in root.rglob("*") if p.is_file())
    if path.suffix == ".zip":
        with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for f in files:
                z.write(f, f"{TOP}/{f.relative_to(root).as_posix()}")
        return

    def normalise(info: tarfile.TarInfo) -> tarfile.TarInfo:
        info.uid = info.gid = 0
        info.uname = info.gname = ""
        return info

    with tarfile.open(path, "w:gz", compresslevel=9) as t:
        for f in files:
            t.add(f, f"{TOP}/{f.relative_to(root).as_posix()}", recursive=False, filter=normalise)


def write_checksum(path: Path) -> Path:
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            digest.update(chunk)
    out = path.with_name(path.name + ".sha256")
    out.write_text(f"{digest.hexdigest()}  {path.name}\n", encoding="utf-8", newline="\n")
    return out


# --- main ----------------------------------------------------------------------

def parse_args(argv: list[str] | None) -> argparse.Namespace:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", help="CMake build directory (bin/, CMakeCache.txt, vcpkg_installed/)")
    ap.add_argument("--content", help="compiled content directory with pak0.gpk (e.g. <build>/base)")
    ap.add_argument("--out", default="dist", help="output directory (default dist)")
    ap.add_argument("--version", help="package version (default: see above)")
    ap.add_argument("--milestone", default="m1", help="milestone of the default version (default m1)")
    ap.add_argument("--platform", choices=PLATFORMS, default="windows" if os.name == "nt" else "linux")
    ap.add_argument("--config", help="multi-config generators: binaries in <build>/bin/<config>")
    ap.add_argument("--print-version", action="store_true", help="print the default version and exit")
    args = ap.parse_args(argv)
    if not args.print_version and (not args.build or not args.content):
        ap.error("--build and --content are required")
    return args


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    try:
        if args.print_version:
            print(resolve_version(args.version, None, args.milestone))
            return 0
        cache = read_cmake_cache(Path(args.build).resolve())
        version = resolve_version(args.version, cache.get("SPELLSTRIKE_BUILD_ID"), args.milestone)
        if cache.get("SPELLSTRIKE_BUILD_ID", "dev") == "dev":
            print(f"{TOOL}: note: the executables say build 'dev'; configure with "
                  f"-DSPELLSTRIKE_BUILD_ID={version} so the game names this package")
        root = stage(args, version, cache)
        archive = Path(args.out).resolve() / archive_name(version, args.platform)
        write_archive(root, archive)
        checksum = write_checksum(archive)
    except Error as ex:
        print(f"{TOOL}: error: {ex}", file=sys.stderr)
        return 1
    print(f"{TOOL}: {archive} ({archive.stat().st_size / (1 << 20):.1f} MiB), {checksum.name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
