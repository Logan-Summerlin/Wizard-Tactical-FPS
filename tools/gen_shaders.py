#!/usr/bin/env python3
"""Regenerates the committed sokol-shdc headers in engine/render/shaders_gen/.

Every shaders/<name>.glsl (except include-only files whose name starts with
'_') is compiled with sokol-shdc into engine/render/shaders_gen/<name>.glsl.h
for the two Grimoire backends (ADR-0004):

    glsl410   desktop GL 4.1 core (SOKOL_GLCORE, Linux / SteamOS)
    hlsl5     Direct3D 11 (SOKOL_D3D11, Windows)

The generated headers are committed, so normal builds never need sokol-shdc.
Run this script after editing anything in shaders/ and commit the results:

    python3 tools/gen_shaders.py            # regenerate everything
    python3 tools/gen_shaders.py --check    # fail if a header is out of date

The script fails loudly (non-zero exit, compiler output on stderr) when the
tool is missing or any shader fails to compile; nothing is written for a
failed shader. Output is deterministic: the command line is not embedded
(--no-log-cmdline), so regenerating unchanged shaders gives identical bytes.

sokol-shdc is fetched by tools/fetch_tools.py into tools/bin/ (not vendored);
set SOKOL_SHDC=/path/to/sokol-shdc to use another binary.
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SHADER_DIR = ROOT / "shaders"
OUT_DIR = ROOT / "engine" / "render" / "shaders_gen"
SLANGS = "glsl410:hlsl5"


def find_shdc() -> Path:
    env = os.environ.get("SOKOL_SHDC")
    if env:
        p = Path(env)
        if not p.is_file():
            sys.exit(f"gen_shaders: SOKOL_SHDC={env} does not exist")
        return p
    exe = "sokol-shdc.exe" if os.name == "nt" else "sokol-shdc"
    p = ROOT / "tools" / "bin" / exe
    if p.is_file():
        return p
    found = shutil.which("sokol-shdc")
    if found:
        return Path(found)
    sys.exit("gen_shaders: sokol-shdc not found (run tools/fetch_tools.py or set SOKOL_SHDC)")


def compile_one(shdc: Path, src: Path, out: Path, tmpdir: Path) -> None:
    cmd = [
        str(shdc),
        "--input", str(src),
        "--output", str(out),
        "--slang", SLANGS,
        "--format", "sokol",
        "--ifdef",
        "--no-log-cmdline",
        "--errfmt", "gcc",
        "--tmpdir", str(tmpdir) + os.sep,
    ]
    result = subprocess.run(cmd, cwd=SHADER_DIR, capture_output=True, text=True)
    if result.returncode != 0 or not out.is_file():
        sys.stderr.write(result.stdout)
        sys.stderr.write(result.stderr)
        raise RuntimeError(f"sokol-shdc failed for {src.relative_to(ROOT)} (exit {result.returncode})")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true",
                        help="do not write; exit 1 if any committed header differs from a fresh build")
    parser.add_argument("names", nargs="*", help="only these shaders (file stems), default: all")
    args = parser.parse_args()

    shdc = find_shdc()
    sources = sorted(p for p in SHADER_DIR.glob("*.glsl") if not p.name.startswith("_"))
    if args.names:
        wanted = set(args.names)
        sources = [p for p in sources if p.stem in wanted]
        missing = wanted - {p.stem for p in sources}
        if missing:
            sys.exit(f"gen_shaders: unknown shader(s): {', '.join(sorted(missing))}")
    if not sources:
        sys.exit("gen_shaders: no shaders found in shaders/")

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    failures = 0
    stale = 0
    with tempfile.TemporaryDirectory(prefix="grim_shdc_") as tmp:
        tmpdir = Path(tmp)
        for src in sources:
            final = OUT_DIR / f"{src.name}.h"
            staged = tmpdir / f"{src.name}.h"
            try:
                compile_one(shdc, src, staged, tmpdir)
            except RuntimeError as e:
                print(f"gen_shaders: ERROR: {e}", file=sys.stderr)
                failures += 1
                continue
            new_bytes = staged.read_bytes()
            old_bytes = final.read_bytes() if final.is_file() else None
            if args.check:
                if new_bytes != old_bytes:
                    print(f"gen_shaders: out of date: {final.relative_to(ROOT)}", file=sys.stderr)
                    stale += 1
                continue
            if new_bytes != old_bytes:
                final.write_bytes(new_bytes)
                print(f"gen_shaders: wrote {final.relative_to(ROOT)}")
            else:
                print(f"gen_shaders: unchanged {final.relative_to(ROOT)}")

    if failures:
        print(f"gen_shaders: {failures} shader(s) failed", file=sys.stderr)
        return 1
    if stale:
        print(f"gen_shaders: {stale} header(s) out of date; run tools/gen_shaders.py", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
