#!/usr/bin/env python3
"""Builds the runtime content: content/ -> <build>/base.

  textures, sprites  texc         png -> gtex; textures/sky/<name>_{ft,bk,lf,rt,up,dn}.png -> one cube map
  models             modelc       gqc (and its glb) -> gmdl
  maps               build_maps.py (generated .map sources), then grimc bridge (ericw-tools) -> gbsp
  copy               configs, definitions, fonts, sounds, music, bot routes, the manifest, and the demos of the replay
                     goldens (base/demos)
  pack               pakc         everything above -> pak0.gpk (with --pack; the loose files stay)

An output is built again when its command, its tool or an input changed since it was built (<build>/content_work/
built.json has the record of every output), and deleted when its source is gone. A map repeats only the compile steps
whose input changed (grimc --reuse). --force builds everything in full. --watch builds again whenever a source changes;
with `spellstrike -dev` the running game shows the result.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import functools
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
from collections.abc import Sequence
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
# Maps for measuring movement and spells, whose light nobody judges: the quick compile saves minutes.
QUICK_MAPS = {"spike_d", "lab_movement"}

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


@functools.lru_cache(maxsize=None)
def content_hash(path: Path, _size: int, _mtime_ns: int) -> str:
    """The hash of a file. Size and time only keep the cache right when the file changes under --watch."""
    return hashlib.blake2b(path.read_bytes(), digest_size=16).hexdigest()


def file_hash(path: Path) -> str:
    if not path.is_file():
        return "missing"
    st = path.stat()
    return content_hash(path, st.st_size, st.st_mtime_ns)


def map_textures(source: Path) -> list[Path]:
    """The texture files a .map names: the compiler takes size and colour from them."""
    names = {n.lower() for n in re.findall(r"^\(.*\)\s+(\S+)\s+\[", source.read_text(encoding="utf-8"), re.M)}
    return sorted(p for p in (CONTENT / "textures").rglob("*.png") if p.stem.lower() in names)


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
        self.record_path = self.work / "built.json"
        # Output (below out) -> [stage, hash of what it was built from].
        self.record: dict[str, list[str]] = {}
        if self.record_path.is_file():
            data = json.loads(self.record_path.read_text(encoding="utf-8"))
            self.record = data.get(str(self.out), {})

    def tool(self, name: str) -> Path:
        path = self.bin / (name + EXE)
        if not path.is_file():
            raise SystemExit(f"error: {path} not found (build the '{name}' target first)")
        return path

    def save_record(self) -> None:
        self.work.mkdir(parents=True, exist_ok=True)
        data = {}
        if self.record_path.is_file():
            data = json.loads(self.record_path.read_text(encoding="utf-8"))
        data[str(self.out)] = self.record
        self.record_path.write_text(json.dumps(data, indent=1, sort_keys=True), encoding="utf-8")

    def key(self, inputs: list[Path], command: list[Any]) -> str:
        """What an output is built from: the tool, its arguments and the contents of the inputs."""
        parts = [str(c) for c in command[1:]] + [file_hash(p) for p in inputs]
        if command:
            parts.append(file_hash(Path(command[0])))
        return hashlib.blake2b("\0".join(parts).encode(), digest_size=16).hexdigest()

    def fresh(self, output: Path, key: str) -> bool:
        built = self.record.get(output.as_posix())
        return not self.force and built is not None and built[1] == key and (self.out / output).is_file()

    def remove_orphans(self, stage: str, outputs: set[str]) -> None:
        """Deletes what a stage once built and no longer has a source for."""
        for name in [n for n, (s, _) in self.record.items() if s == stage and n not in outputs]:
            (self.out / name).unlink(missing_ok=True)
            del self.record[name]
            print(f"  deleted {name}: its source is gone")

    def run_job(self, job: Job) -> bool:
        output = self.out / job.output
        output.parent.mkdir(parents=True, exist_ok=True)
        t0 = time.monotonic()
        command = [str(c) for c in (*job.command, "-o", output)]
        self.record.pop(job.output.as_posix(), None)
        p = subprocess.run(command, capture_output=True, text=True)
        if p.returncode != 0 or not output.exists():
            self.failures.append(str(job.output))
            print(f"FAILED {job.output} (exit {p.returncode})\n  $ {' '.join(command)}")
            print(p.stdout[-4000:] + p.stderr[-4000:], flush=True)
            return False
        self.built += 1
        print(f"  built {job.output} ({time.monotonic() - t0:.1f}s)", flush=True)
        return True

    def run_jobs(self, stage: str, jobs: list[Job], *, skip: set[str] = frozenset(), extra: Sequence[str] = ()) -> None:
        """Builds what is stale but for `skip`. The `extra` arguments change nothing in the output."""
        keys = {j.output.as_posix(): self.key(j.inputs, j.command) for j in jobs}

        def run(job: Job) -> None:
            name = job.output.as_posix()
            if name in skip or self.fresh(job.output, keys[name]):
                return
            if self.run_job(Job(job.output, job.inputs, [*job.command, *extra])):
                self.record[name] = [stage, keys[name]]

        with concurrent.futures.ThreadPoolExecutor(max_workers=self.jobs) as pool:
            list(pool.map(run, jobs))
        self.remove_orphans(stage, set(keys))
        self.save_record()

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
        self.run_jobs("textures", self.texture_jobs())

    def sprites(self) -> None:
        texc = self.tool("texc")
        self.run_jobs("sprites", [Job(Path("sprites") / f"{png.stem}.gtex", [png], [texc, png, *SPRITE_OPTIONS])
                                  for png in sorted((CONTENT / "sprites").glob("*.png"))])

    def models(self) -> None:
        modelc = self.tool("modelc")
        self.run_jobs("models", [Job(gqc.relative_to(CONTENT).with_suffix(".gmdl"), [gqc, gqc.with_suffix(".glb")],
                                     [modelc, gqc, "--content", CONTENT])
                                 for gqc in sorted((CONTENT / "models").rglob("*.gqc"))])

    def maps(self) -> None:
        grimc = self.tool("grimc")
        manifest, schema = CONTENT / "game.gdf", CONTENT / "defs" / "entities.gdf"
        if subprocess.run([sys.executable, ROOT / "tools/content_gen/build_maps.py", "--if-stale"]).returncode != 0:
            self.failures.append("maps: tools/content_gen/build_maps.py")
            return
        sources = sorted((CONTENT / "maps").glob("*.map"))
        # A wrong key or a dangling target fails here, before the long compiles. It stops its own map only.
        good = []
        for m in sources:
            if subprocess.run([grimc, "entities", "--schema", schema, m, "--werror"],
                              stdout=subprocess.DEVNULL).returncode == 0:
                good.append(m)
            else:
                self.failures.append(f"maps/{m.stem}: entities do not match content/defs/entities.gdf")
        if not (self.ericw / f"qbsp{EXE}").is_file():
            print(f"  skipping maps: no ericw-tools in {self.ericw} (tools/fetch_tools.py)")
            return
        shared = [manifest, schema, CONTENT / "defs" / "materials.gdf",
                  *(self.ericw / f"{tool}{EXE}" for tool in ("qbsp", "vis", "light"))]
        jobs = []
        for m in sources:
            options = ["--textures", CONTENT / "textures", "--ericw", self.ericw, "--project", manifest,
                       "--schema", schema, *(["--fast"] if self.fast or m.stem in QUICK_MAPS else [])]
            jobs.append(Job(Path("maps") / f"{m.stem}.gbsp", [m, *shared, *map_textures(m)],
                            [grimc, "bridge", m, "--work", self.work / "maps" / m.stem, *options]))
        self.run_jobs("maps", jobs, skip={f"maps/{m.stem}.gbsp" for m in sources if m not in good},
                      extra=[] if self.force else ["--reuse"])

    def copy(self) -> None:
        files = {Path("game.gdf"): CONTENT / "game.gdf"}
        for source, output, patterns in COPIES:
            for path in (f for pattern in patterns for f in (ROOT / source).rglob(pattern)):
                files[Path(output) / path.relative_to(ROOT / source)] = path
        for output, path in files.items():
            key = self.key([path], [])
            if not self.fresh(output, key):
                (self.out / output).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(path, self.out / output)
                self.record[output.as_posix()] = ["copy", key]
                self.built += 1
        self.remove_orphans("copy", {o.as_posix() for o in files})
        self.save_record()

    def pack(self) -> None:
        stage = self.work / "pack_stage"
        shutil.rmtree(stage, ignore_errors=True)
        shutil.copytree(self.out, stage, ignore=shutil.ignore_patterns("*.gpk"))
        self.run_job(Job(Path("pak0.gpk"), [], [self.tool("pakc"), "build", stage]))


    def run(self, stages: list[str]) -> bool:
        """Runs the stages and says what was built."""
        self.built, self.failures = 0, []
        t0 = time.monotonic()
        for stage in stages:
            print(f"== {stage}", flush=True)
            getattr(self, stage)()
        print(f"content: {self.built} built, {len(self.failures)} failed in {time.monotonic() - t0:.1f}s -> {self.out}")
        for failure in self.failures:
            print(f"  failed: {failure}")
        return not self.failures


def source_times() -> dict[Path, int]:
    folders = (CONTENT, ROOT / "tools" / "content_gen" / "mapgen", ROOT / "tests" / "golden" / "replay" / "content")
    generated = {CONTENT / "maps" / f"{p.stem}.map" for p in (folders[1] / "layouts").glob("[a-z]*.py")}
    files = (p for folder in folders for p in folder.rglob("*") if p.suffix != ".pyc" and p not in generated)
    return {p: p.stat().st_mtime_ns for p in files if p.is_file()}


def watch(builder: Builder, stages: list[str]) -> None:
    """Builds whenever a source changed. Ends with Ctrl+C."""
    seen = source_times()
    print("watching the content (Ctrl+C ends)", flush=True)
    while True:
        time.sleep(0.5)
        now = source_times()
        if now != seen:
            seen = now
            builder.run(stages)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bin", type=Path, required=True, help="directory with texc, modelc, grimc and pakc")
    ap.add_argument("--out", type=Path, help="output directory (default <bin>/../base)")
    ap.add_argument("--only", help=f"comma-separated stages: {', '.join(STAGES)}")
    ap.add_argument("--ericw", type=Path, help="ericw-tools directory (default tools/bin/ericw-tools)")
    ap.add_argument("--fast", action="store_true", help="fast, darker map compiles")
    ap.add_argument("--pack", action="store_true", help="also build pak0.gpk")
    ap.add_argument("--force", action="store_true", help="build everything, up to date or not")
    ap.add_argument("--watch", action="store_true", help="keep running and build what changes")
    ap.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    a = ap.parse_args()
    out = a.out or a.bin.resolve().parent / "base"
    builder = Builder(a.bin, out, a.jobs, ericw=a.ericw, fast=a.fast, force=a.force)
    stages = a.only.split(",") if a.only else [s for s in STAGES if s != "pack" or a.pack]
    unknown = set(stages) - set(STAGES)
    if unknown:
        ap.error(f"unknown stage '{sorted(unknown)[0]}'")
    ok = builder.run(stages)
    if a.watch:
        try:
            watch(builder, stages)
        except KeyboardInterrupt:
            return 0
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
