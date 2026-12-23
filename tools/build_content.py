#!/usr/bin/env python3
"""Builds the runtime content: content/ -> <build>/base.

  textures, sprites  texc         png -> gtex; textures/sky/<name>_{ft,bk,lf,rt,up,dn}.png -> one cube map
  models             modelc       gqc (and its glb) -> gmdl
  maps               build_maps.py (generated .map sources), then grimc bridge (ericw-tools) -> gbsp
  copy               configs, definitions, fonts, sounds, music, bot routes, the manifest, and the demos of the replay
                     goldens (base/demos)
  pack               pakc         everything above -> pak0.gpk (with --pack; the loose files stay)

An output is built again when an input or the tool is newer; a map repeats only the compile steps whose input changed
(grimc --reuse). --force builds everything in full.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parent.parent
CONTENT = ROOT / "content"
EXE = ".exe" if os.name == "nt" else ""
STAGES = ("textures", "sprites", "models", "maps", "copy", "pack")

SKY_FACES = ("ft", "bk", "lf", "rt", "up", "dn")  # +X, -X, +Y, -Y, +Z, -Z: the order of texc --cubemap
# The renderer decodes a sky to RGBA8 and makes its own mips. sky_dusk keeps the default palette and BC1: the render
# references were made with it.
SKY_OPTIONS = ("--format", "rgba8", "--palette", "0", "--no-mips")
PALETTE_SKIES = {"sky_dusk"}
SPRITE_OPTIONS = ("--palette", "0", "--format", "rgba8")

# Stage "copy": source directory, output directory below base/, file patterns.
COPIES = (("content/sounds", "sounds", ("*.wav", "*.ogg", "*.gdf")), ("content/music", "music", ("*.wav", "*.ogg")),
          ("content/defs", "defs", ("*.gdf",)), ("content/fonts", "fonts", ("*.ttf", "*.txt")),
          ("content/cfg", "", ("*.cfg",)), ("content/sprites", "sprites", ("*.gdf",)),
          ("content/maps", "maps", ("*.route.gdf",)),
          ("tests/golden/replay/content", "demos", ("*.gdem", "*.checkpoints")))


@dataclass
class Job:
    output: Path  # below the output directory
    inputs: list[Path]
    command: list[Any]  # without "-o <output>"


def fullbright_textures() -> set[Path]:
    """The sources of the albedo textures of fullbright materials: texc records the flag in the texture."""
    text = re.sub(r"//[^\n]*", "", (CONTENT / "defs" / "materials.gdf").read_text(encoding="utf-8"))
    out = set()
    for body in re.findall(r'material\s+"[^"]*"\s*\{([^}]*)\}', text):
        flags = re.search(r"^\s*flags\s+(.*)$", body, re.M)
        albedo = re.search(r'^\s*albedo\s+"([^"]+)"', body, re.M)
        if flags and albedo and "fullbright" in flags[1].split():
            out.add(CONTENT / f"{albedo[1]}.png")
    return out


class Builder:
    def __init__(self, bin_dir: Path, out: Path, jobs: int, *, ericw: Path | None = None, fast: bool = False,
                 force: bool = False) -> None:
        self.bin, self.out, self.jobs = bin_dir.resolve(), out.resolve(), jobs
        self.ericw = (ericw or ROOT / "tools" / "bin" / "ericw-tools").resolve()
        self.fast, self.force = fast, force
        self.work = self.bin.parent / "content_work"
        self.built = 0
        self.failures: list[str] = []

    def tool(self, name: str) -> Path:
        path = self.bin / (name + EXE)
        if not path.is_file():
            raise SystemExit(f"error: {path} not found (build the '{name}' target first)")
        return path

    def stale(self, output: Path, inputs: list[Path]) -> bool:
        if self.force or not output.exists():
            return True
        built = output.stat().st_mtime
        return any(p.exists() and p.stat().st_mtime > built for p in inputs)

    def run_job(self, job: Job) -> None:
        output = self.out / job.output
        output.parent.mkdir(parents=True, exist_ok=True)
        t0 = time.monotonic()
        command = [str(c) for c in (*job.command, "-o", output)]
        p = subprocess.run(command, capture_output=True, text=True)
        if p.returncode != 0 or not output.exists():
            self.failures.append(str(job.output))
            print(f"FAILED {job.output} (exit {p.returncode})\n  $ {' '.join(command)}")
            print(p.stdout[-4000:] + p.stderr[-4000:], flush=True)
            return
        self.built += 1
        print(f"  built {job.output} ({time.monotonic() - t0:.1f}s)", flush=True)

    def run_jobs(self, jobs: list[Job]) -> None:
        stale = [j for j in jobs if self.stale(self.out / j.output, [*j.inputs, Path(j.command[0])])]
        with concurrent.futures.ThreadPoolExecutor(max_workers=self.jobs) as pool:
            list(pool.map(self.run_job, stale))

    def texture_jobs(self) -> list[Job]:
        texc, source, fullbright = self.tool("texc"), CONTENT / "textures", fullbright_textures()
        jobs = []
        for png in sorted(source.rglob("*.png")):
            name = png.relative_to(source)
            if png.name.startswith("_") or name.parts[0] == "sky":
                continue
            options = ["--palette", "0"] if name.parts[0] == "models" else []
            inputs = [png]
            if png in fullbright:
                options.append("--fullbright")
                inputs.append(CONTENT / "defs" / "materials.gdf")
            jobs.append(Job("textures" / name.with_suffix(".gtex"), inputs, [texc, png, *options]))
        for front in sorted((source / "sky").glob("*_ft.png")):
            name = front.stem.removesuffix("_ft")
            faces = [front.with_name(f"{name}_{face}.png") for face in SKY_FACES]
            options = () if name in PALETTE_SKIES else SKY_OPTIONS
            jobs.append(Job(Path("textures/sky") / f"{name}.gtex", faces, [texc, "--cubemap", *faces, *options]))
        return jobs

    def textures(self) -> None:
        self.run_jobs(self.texture_jobs())

    def sprites(self) -> None:
        texc = self.tool("texc")
        self.run_jobs([Job(Path("sprites") / f"{png.stem}.gtex", [png], [texc, png, *SPRITE_OPTIONS])
                       for png in sorted((CONTENT / "sprites").glob("*.png"))])

    def models(self) -> None:
        modelc = self.tool("modelc")
        self.run_jobs([Job(gqc.relative_to(CONTENT).with_suffix(".gmdl"), [gqc, gqc.with_suffix(".glb")],
                           [modelc, gqc, "--content", CONTENT]) for gqc in sorted((CONTENT / "models").rglob("*.gqc"))])

    def maps(self) -> None:
        grimc = self.tool("grimc")
        manifest, schema = CONTENT / "game.gdf", CONTENT / "defs" / "entities.gdf"
        if subprocess.run([sys.executable, ROOT / "tools/content_gen/build_maps.py", "--if-stale"]).returncode != 0:
            self.failures.append("maps: tools/content_gen/build_maps.py")
            return
        sources = sorted((CONTENT / "maps").glob("*.map"))
        # A wrong key or a dangling target fails here, before the long compiles.
        if subprocess.run([grimc, "entities", "--schema", schema, *sources, "--werror"]).returncode != 0:
            self.failures.append("maps: entities do not match content/defs/entities.gdf")
            return
        if not (self.ericw / f"qbsp{EXE}").is_file():
            print(f"  skipping maps: no ericw-tools in {self.ericw} (tools/fetch_tools.py)")
            return
        options = ["--textures", CONTENT / "textures", "--ericw", self.ericw, "--project", manifest, "--schema", schema,
                   *(["--fast"] if self.fast else []), *([] if self.force else ["--reuse"])]
        self.run_jobs([Job(Path("maps") / f"{m.stem}.gbsp", [m, manifest, schema],
                           [grimc, "bridge", m, "--work", self.work / "maps" / m.stem, *options]) for m in sources])

    def copy_file(self, source: Path, output: Path) -> None:
        if self.stale(output, [source]):
            output.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, output)
            self.built += 1

    def copy(self) -> None:
        self.copy_file(CONTENT / "game.gdf", self.out / "game.gdf")
        for source, output, patterns in COPIES:
            for path in (f for pattern in patterns for f in (ROOT / source).rglob(pattern)):
                self.copy_file(path, self.out / output / path.relative_to(ROOT / source))

    def pack(self) -> None:
        stage = self.work / "pack_stage"
        shutil.rmtree(stage, ignore_errors=True)
        shutil.copytree(self.out, stage, ignore=shutil.ignore_patterns("*.gpk"))
        self.run_job(Job(Path("pak0.gpk"), [], [self.tool("pakc"), "build", stage]))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bin", type=Path, required=True, help="directory with texc, modelc, grimc and pakc")
    ap.add_argument("--out", type=Path, help="output directory (default <bin>/../base)")
    ap.add_argument("--only", help=f"comma-separated stages: {', '.join(STAGES)}")
    ap.add_argument("--ericw", type=Path, help="ericw-tools directory (default tools/bin/ericw-tools)")
    ap.add_argument("--fast", action="store_true", help="fast, darker map compiles")
    ap.add_argument("--pack", action="store_true", help="also build pak0.gpk")
    ap.add_argument("--force", action="store_true", help="build everything, up to date or not")
    ap.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    a = ap.parse_args()
    out = a.out or a.bin.resolve().parent / "base"
    builder = Builder(a.bin, out, a.jobs, ericw=a.ericw, fast=a.fast, force=a.force)
    stages = a.only.split(",") if a.only else [s for s in STAGES if s != "pack" or a.pack]
    t0 = time.monotonic()
    for stage in stages:
        if stage not in STAGES:
            ap.error(f"unknown stage '{stage}'")
        print(f"== {stage}", flush=True)
        getattr(builder, stage)()
    print(f"content: {builder.built} built, {len(builder.failures)} failed in {time.monotonic() - t0:.1f}s -> {out}")
    for failure in builder.failures:
        print(f"  failed: {failure}")
    return 1 if builder.failures else 0


if __name__ == "__main__":
    sys.exit(main())
