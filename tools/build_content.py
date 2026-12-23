#!/usr/bin/env python3
"""Build runtime content: content/  ->  <out>/  (default <build>/base).

Compiles source assets with the Grimoire tools and copies data files:

  textures/**/*.png        texc   -> textures/**/*.gtex
  textures/sky/<n>_{ft,bk,lf,rt,up,dn}.png
                           texc --cubemap -> textures/sky/<n>.gtex
  sprites/*.png            texc   -> sprites/*.gtex   (+ sprites.gdf copied)
  models/**/*.gqc          modelc -> models/**/*.gmdl
  maps/*.map               grimc bridge (ericw-tools) -> maps/*.gbsp
  sounds/**, music/**, defs/**, fonts/**, cfg/*.cfg, game.gdf
                           copied
  maps/*.route.gdf         copied (bot routes, next to the .gbsp)
  tests/golden/replay/content/*.{gdem,checkpoints}
                           copied -> demos/ (timedemo / playdemo demos; the
                           checkpoints carry the map simulation hash, so a
                           relit map build still plays them)
  --pack                   pakc   -> pak0.gpk (everything above, loose files kept)

Incremental: an output is rebuilt only when it is older than its inputs or
the tool binary, and a map only by the compile steps whose input changed
(grimc bridge --reuse, docs/design/grimc.md 2.1); --force rebuilds everything
in full. Usage:

  python3 tools/build_content.py --bin build/dev/bin [--out build/dev/base]
                                 [--only textures,sprites,models,maps,copy]
                                 [--fast] [--pack] [-j N] [--force]
"""
from __future__ import annotations

import argparse
import re
import concurrent.futures as cf
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONTENT = ROOT / "content"
EXE = ".exe" if os.name == "nt" else ""

# Cube face suffixes in the order texc --cubemap expects:
# +X (engine forward), -X, +Y (engine left), -Y, +Z (up), -Z (down).
SKY_FACES = ["ft", "bk", "lf", "rt", "up", "dn"]
# Sky cube maps are stored full colour: the renderer decodes every sky to
# RGBA8 and builds its own mip chain (engine/render/sky.cpp), so the default
# palette + BC1 only cost quality (blocky, blotchy gradients) and the stored
# mips are never read. sky_dusk keeps the old build: the render goldens were
# made with it.
SKY_TEXC_OPTIONS = ["--format", "rgba8", "--palette", "0", "--no-mips"]
SKY_LEGACY_BUILD = {"sky_dusk"}


class Builder:
    def __init__(self, args: argparse.Namespace) -> None:
        self.bin = Path(args.bin).resolve()
        self.out = Path(args.out).resolve() if args.out else (self.bin.parent / "base")
        self.force = args.force
        self.fast = args.fast
        self.jobs = args.jobs
        self.ericw = Path(args.ericw).resolve() if args.ericw else ROOT / "tools" / "bin" / "ericw-tools"
        self.work = self.bin.parent / "content_work"
        self.failures: list[str] = []
        self.built = 0
        self.skipped = 0

    # -- helpers -------------------------------------------------------------
    def tool(self, name: str) -> Path:
        p = self.bin / (name + EXE)
        if not p.exists():
            raise SystemExit(f"error: tool '{name}' not found at {p} (build the '{name}' target first)")
        return p

    def stale(self, output: Path, inputs: list[Path], tool: Path | None = None) -> bool:
        if self.force or not output.exists():
            return True
        out_m = output.stat().st_mtime
        deps = list(inputs) + ([tool] if tool else [])
        return any(d.exists() and d.stat().st_mtime > out_m for d in deps)

    def run(self, label: str, cmd: list[str], output: Path) -> bool:
        output.parent.mkdir(parents=True, exist_ok=True)
        t0 = time.time()
        proc = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
        dt = time.time() - t0
        if proc.returncode != 0 or not output.exists():
            msg = f"FAILED {label} (exit {proc.returncode})\n  $ {' '.join(map(str, cmd))}\n{proc.stdout[-4000:]}{proc.stderr[-4000:]}"
            print(msg, flush=True)
            self.failures.append(label)
            return False
        print(f"  built {label} ({dt:.1f}s)", flush=True)
        self.built += 1
        return True

    def parallel(self, jobs: list[tuple]) -> None:
        if not jobs:
            return
        with cf.ThreadPoolExecutor(max_workers=self.jobs) as ex:
            list(ex.map(lambda j: self.run(*j), jobs))

    # -- helpers -------------------------------------------------------------
    @staticmethod
    def fullbright_textures() -> set[str]:
        """Albedo paths (relative to content/, no extension) of materials whose
        flags include 'fullbright' in defs/materials.gdf. texc records the flag
        in the .gtex header (kFlagFullbright)."""
        gdf = CONTENT / "defs" / "materials.gdf"
        if not gdf.exists():
            return set()
        text = re.sub(r"//[^\n]*", "", gdf.read_text(encoding="utf-8"))
        result: set[str] = set()
        for m in re.finditer(r'material\s+"[^"]*"\s*\{([^}]*)\}', text):
            body = m.group(1)
            flags = re.search(r"^\s*flags\s+([^\n]*)$", body, re.M)
            albedo = re.search(r'^\s*albedo\s+"([^"]+)"', body, re.M)
            if flags and albedo and "fullbright" in flags.group(1).split():
                result.add(albedo.group(1).lower())
        return result

    # -- stages --------------------------------------------------------------
    def textures(self) -> None:
        print("== textures")
        texc = self.tool("texc")
        src_root = CONTENT / "textures"
        materials = CONTENT / "defs" / "materials.gdf"
        fullbright = self.fullbright_textures()
        jobs = []
        for png in sorted(src_root.rglob("*.png")):
            rel = png.relative_to(src_root)
            if png.name.startswith("_") or rel.parts[0] == "sky":
                continue
            out = self.out / "textures" / rel.with_suffix(".gtex")
            key = ("textures/" + rel.with_suffix("").as_posix()).lower()
            inputs = [png] + ([materials] if key in fullbright else [])
            if not self.stale(out, inputs, texc):
                self.skipped += 1
                continue
            cmd = [texc, png, "-o", out]
            if rel.parts[0] == "models":
                cmd += ["--palette", "0"]
            if key in fullbright:
                cmd += ["--fullbright"]
            jobs.append((f"textures/{rel.as_posix()}", cmd, out))
        # Sky cube maps: textures/sky/<name>_<face>.png
        sky_dir = src_root / "sky"
        if sky_dir.is_dir():
            names = sorted({p.stem.rsplit("_", 1)[0] for p in sky_dir.glob("*_ft.png")})
            for name in names:
                faces = [sky_dir / f"{name}_{f}.png" for f in SKY_FACES]
                if not all(f.exists() for f in faces):
                    print(f"  warning: sky '{name}' is missing faces")
                    continue
                out = self.out / "textures" / "sky" / f"{name}.gtex"
                if not self.stale(out, faces, texc):
                    self.skipped += 1
                    continue
                options = [] if name in SKY_LEGACY_BUILD else SKY_TEXC_OPTIONS
                jobs.append((f"textures/sky/{name}", [texc, "--cubemap", *faces, "-o", out, *options], out))
        self.parallel(jobs)

    def sprites(self) -> None:
        print("== sprites")
        texc = self.tool("texc")
        src_root = CONTENT / "sprites"
        jobs = []
        for png in sorted(src_root.glob("*.png")):
            out = self.out / "sprites" / (png.stem + ".gtex")
            if not self.stale(out, [png], texc):
                self.skipped += 1
                continue
            jobs.append((f"sprites/{png.name}", [texc, png, "-o", out, "--palette", "0", "--format", "rgba8"], out))
        self.parallel(jobs)
        self.copy_tree(src_root, self.out / "sprites", patterns=["*.gdf"])

    def models(self) -> None:
        print("== models")
        modelc = self.tool("modelc")
        src_root = CONTENT / "models"
        jobs = []
        for gqc in sorted(src_root.rglob("*.gqc")):
            rel = gqc.relative_to(src_root)
            out = self.out / "models" / rel.with_suffix(".gmdl")
            gltf = gqc.with_suffix(".gltf")
            if not self.stale(out, [gqc, gltf], modelc):
                self.skipped += 1
                continue
            jobs.append((f"models/{rel.as_posix()}", [modelc, gqc, "-o", out, "--content", CONTENT], out))
        self.parallel(jobs)

    def maps(self) -> None:
        print("== maps")
        grimc = self.tool("grimc")
        # Entities against the schema first (engine/core/entity_schema.h): a
        # typo in a key or a dangling target fails here, before ericw-tools.
        sources = sorted((CONTENT / "maps").glob("*.map"))
        check = subprocess.run([str(grimc), "entities", "--schema", str(CONTENT / "defs" / "entities.gdf"),
                                *map(str, sources), "--werror"], capture_output=True, text=True)
        if check.returncode != 0:
            print(check.stdout + check.stderr, end="")
            self.failures.append("maps: entities do not match content/defs/entities.gdf (grimc entities)")
            return
        if not (self.ericw / ("qbsp" + EXE)).exists():
            print(f"  skipping maps: ericw-tools not found in {self.ericw} (run tools/fetch_tools.py)")
            return
        jobs = []
        for m in sorted((CONTENT / "maps").glob("*.map")):
            out = self.out / "maps" / (m.stem + ".gbsp")
            # The manifest's nav block and the schema's roles decide the navmesh bake.
            project = [CONTENT / "game.gdf", CONTENT / "defs" / "entities.gdf"]
            if not self.stale(out, [m, *project], grimc):
                self.skipped += 1
                continue
            cmd = [grimc, "bridge", m, "-o", out, "--textures", CONTENT / "textures",
                   "--ericw", self.ericw, "--work", self.work / "maps" / m.stem,
                   "--project", project[0], "--schema", project[1]]
            if self.fast:
                cmd.append("--fast")
            if not self.force:
                cmd.append("--reuse")  # a new grimc or entity converts again, without qbsp, vis and light
            jobs.append((f"maps/{m.name}", cmd, out))
        self.parallel(jobs)

    def copy_tree(self, src: Path, dst: Path, patterns: list[str]) -> None:
        if not src.is_dir():
            return
        for pat in patterns:
            for f in src.rglob(pat):
                if f.is_dir():
                    continue
                out = dst / f.relative_to(src)
                if self.force or not out.exists() or f.stat().st_mtime > out.stat().st_mtime:
                    out.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(f, out)
                    self.built += 1

    def copy(self) -> None:
        print("== data files")
        self.copy_tree(CONTENT / "sounds", self.out / "sounds", ["*.wav", "*.ogg", "*.gdf"])
        self.copy_tree(CONTENT / "music", self.out / "music", ["*.wav", "*.ogg"])  # streamed by the client
        self.copy_tree(CONTENT / "defs", self.out / "defs", ["*.gdf"])
        self.copy_tree(CONTENT / "fonts", self.out / "fonts", ["*.ttf", "*.txt"])
        self.copy_tree(CONTENT / "cfg", self.out, ["*.cfg"])
        # Project manifest (engine/core/project.h): the hosts read <base>/game.gdf.
        self.out.mkdir(parents=True, exist_ok=True)
        shutil.copy2(CONTENT / "game.gdf", self.out / "game.gdf")
        # Bot routes live next to the compiled map (maps/<map>.route.gdf).
        self.copy_tree(CONTENT / "maps", self.out / "maps", ["*.route.gdf"])
        # Bunny-hop demos of the shipping maps (replay goldens): timedemo / playdemo.
        self.copy_tree(ROOT / "tests" / "golden" / "replay" / "content", self.out / "demos",
                       ["*.gdem", "*.checkpoints"])

    def pack(self) -> None:
        print("== pack")
        pakc = self.tool("pakc")
        stage = self.work / "pack_stage"
        if stage.exists():
            shutil.rmtree(stage)
        shutil.copytree(self.out, stage, ignore=shutil.ignore_patterns("*.gpk"))
        out = self.out / "pak0.gpk"
        self.run("pak0.gpk", [pakc, "build", stage, "-o", out], out)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bin", required=True, help="directory containing texc/modelc/grimc/pakc")
    ap.add_argument("--out", help="output base directory (default: <bin>/../base)")
    ap.add_argument("--only", help="comma list: textures,sprites,models,maps,copy,pack")
    ap.add_argument("--ericw", help="ericw-tools directory (default tools/bin/ericw-tools)")
    ap.add_argument("--fast", action="store_true", help="fast map compiles (grimc --fast)")
    ap.add_argument("--pack", action="store_true", help="also build pak0.gpk")
    ap.add_argument("--force", action="store_true", help="rebuild everything")
    ap.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    args = ap.parse_args()

    b = Builder(args)
    stages = ["textures", "sprites", "models", "maps", "copy"]
    if args.only:
        stages = [s.strip() for s in args.only.split(",") if s.strip()]
    elif args.pack:
        stages.append("pack")
    t0 = time.time()
    for s in stages:
        getattr(b, s)()
    print(f"content: {b.built} built, {b.skipped} up to date, {len(b.failures)} failed "
          f"in {time.time() - t0:.1f}s -> {b.out}")
    if b.failures:
        print("failures:\n  " + "\n  ".join(b.failures))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
