#!/usr/bin/env python3
"""Renders one generated model in the engine and writes contact sheets, so a viewmodel or a
character can be judged by eye while its generator module is being written.

    python3 tools/content_gen/preview.py viewmodel hex_wand --out /tmp/p/hex_wand
    python3 tools/content_gen/preview.py viewmodel hex_wand --out /tmp/p/hex_wand --clip cast --times 0,0.03,0.06,0.1
    python3 tools/content_gen/preview.py character cinder_witch --out /tmp/p/cinder_witch
    python3 tools/content_gen/preview.py character cinder_witch --out /tmp/p/cinder_witch --sheets face,clips

It generates only that module (assets/viewmodels/<name>.py or assets/characters/<name>.py)
into <out>/content, compiles it with modelc and texc into <out>/game, and runs modelview
(apps/modelview) on top of the built base directory under Xvfb. Nothing under content/ is
touched, so several previews can run at once. Sheets are PNG files in <out>.

Needs a build with modelview, modelc, texc and the base content (CLAUDE.md, "Build and test"),
Xvfb, numpy and Pillow.
"""

from __future__ import annotations

import argparse
import fcntl
import importlib
import math
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))

VIEWMODEL_SIZE = (512, 288)
CHARACTER_SIZE = (380, 540)
MAX_RUNNING = 3                # previews rendering at once on this machine (llvmpipe uses every core)
CHARACTER_CLIPS = (("walk", (0.0, 0.25, 0.5)), ("run", (0.0, 0.2, 0.4)), ("crouch_idle", (0.0, 1.0)),
                   ("cast", (0.1, 0.2, 0.4)), ("jump", (0.1, 0.4)), ("death", (0.4, 0.8, 1.2)))


class PreviewError(Exception):
    pass


def find_build(arg: str | None) -> Path:
    candidates = [Path(arg)] if arg else [REPO / "build" / n for n in ("linux-gcc", "dev", "linux-clang")]
    for b in candidates:
        if all((b / "bin" / t).exists() for t in ("modelview", "modelc", "texc")) and (b / "base").is_dir():
            return b
    raise PreviewError("no build with bin/modelview, bin/modelc, bin/texc and base/ (see CLAUDE.md, Build and test)")


def run(cmd, **kw) -> subprocess.CompletedProcess:
    p = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, **kw)
    if p.returncode != 0:
        raise PreviewError(f"{Path(str(cmd[0])).name} failed ({p.returncode}):\n{p.stdout[-3000:]}{p.stderr[-3000:]}")
    return p


def compile_assets(build: Path, content: Path, game: Path, written: list[str]) -> None:
    """modelc for every .gqc and texc for every .png of `written` (paths relative to content)."""
    for rel in written:
        src = content / rel
        if rel.endswith(".gqc"):
            out = game / Path(rel).with_suffix(".gmdl")
            out.parent.mkdir(parents=True, exist_ok=True)
            run([build / "bin" / "modelc", src, "-o", out, "--content", content])
        elif rel.endswith(".png"):
            out = game / Path(rel).with_suffix(".gtex")
            out.parent.mkdir(parents=True, exist_ok=True)
            run([build / "bin" / "texc", src, "-o", out, "--palette", "0"])


class _Slot:
    """One of MAX_RUNNING machine-wide render slots (a file lock)."""

    def __enter__(self):
        root = Path(tempfile.gettempdir()) / "spellstrike_preview_slots"
        root.mkdir(exist_ok=True)
        files = [open(root / f"slot{i}", "w") for i in range(MAX_RUNNING)]
        for f in files:
            try:
                fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except OSError:
                continue
            self.held = f
            break
        else:
            self.held = files[os.getpid() % MAX_RUNNING]
            fcntl.flock(self.held, fcntl.LOCK_EX)
        for f in files:
            if f is not self.held:
                f.close()
        return self

    def __exit__(self, *exc):
        self.held.close()


def render(build: Path, game: Path, out: Path, size, shots: list[tuple[str, list[str]]]) -> dict:
    """Runs modelview once: shots is [(name, console commands before the screenshot)]. Returns
    name -> image path."""
    user = out / "user"
    shutil.rmtree(user, ignore_errors=True)
    user.mkdir(parents=True)
    cmds = ["r_fixed_time 1", "mv_fixed_dt 0.016", "mv_hud 0", "mv_grid 0"]
    for name, pre in shots:
        cmds += pre + ["wait 2", f"screenshot {name}", "wait 2"]
    cmds.append("quit")
    argv = [str(build / "bin" / "modelview"), "-basedir", str(build / "base"), "-game", str(game),
            "-userdir", str(user), "-width", str(size[0]), "-height", str(size[1])]
    for c in cmds:
        parts = c.split()
        argv.append("+" + parts[0])
        argv += parts[1:]
    env = dict(os.environ, LIBGL_ALWAYS_SOFTWARE="1", LP_NUM_THREADS="2")
    if not env.get("DISPLAY"):
        argv = ["xvfb-run", "-a", "-s", f"-screen 0 {max(size[0], 1280)}x{max(size[1], 720)}x24"] + argv
    with _Slot():
        p = subprocess.run(argv, capture_output=True, text=True, env=env, timeout=600)
    log = p.stdout + p.stderr
    (out / "modelview.log").write_text(log)
    if p.returncode != 0:
        raise PreviewError(f"modelview failed ({p.returncode}); see {out / 'modelview.log'}\n{log[-2000:]}")
    for line in log.splitlines():
        if "WARNING" in line and ("model" in line or "anim" in line or "texture" in line):
            print("  modelview:", line.strip())
    images = {name: user / "screenshots" / f"{name}.png" for name, _ in shots}
    missing = [n for n, p_ in images.items() if not p_.exists()]
    if missing:
        raise PreviewError(f"modelview wrote no screenshot for {missing}; see {out / 'modelview.log'}")
    return images


def sheet(path: Path, cells: list[tuple[str, Path]], columns: int, scale: float = 1.0, crosshair=False) -> None:
    """A grid of labelled images."""
    from PIL import Image, ImageDraw
    tiles = []
    for label, src in cells:
        im = Image.open(src).convert("RGB")
        if scale != 1.0:
            im = im.resize((round(im.width * scale), round(im.height * scale)), Image.NEAREST)
        d = ImageDraw.Draw(im)
        if crosshair:
            cx, cy = im.width // 2, im.height // 2
            d.line([(cx - 6, cy), (cx + 6, cy)], fill=(0, 255, 0))
            d.line([(cx, cy - 6), (cx, cy + 6)], fill=(0, 255, 0))
        d.rectangle([0, 0, 8 + 6 * len(label), 13], fill=(0, 0, 0))
        d.text((3, 1), label, fill=(255, 255, 120))
        tiles.append(im)
    w, h = tiles[0].size
    rows = math.ceil(len(tiles) / columns)
    canvas = Image.new("RGB", (columns * w, rows * h), (40, 40, 48))
    for i, im in enumerate(tiles):
        canvas.paste(im, ((i % columns) * w, (i // columns) * h))
    canvas.save(path)
    print(f"  wrote {path}  ({canvas.width}x{canvas.height}, {len(tiles)} frames)")


# ---------------------------------------------------------------------------------- viewmodels

def preview_viewmodel(args, build: Path, out: Path) -> None:
    from assets.viewmodels import kit
    mod = importlib.import_module(f"assets.viewmodels.{args.name}")
    rig = kit.make_rig(mod)
    for problem in kit.check(mod, rig):
        print("  CHECK FAILED:", problem)
    content, game = out / "content", out / "game"
    os.environ["GRIM_CONTENT_DIR"] = str(content)
    mesh, _tip = kit.build_mesh(mod, rig)
    clips = {name: (dur, loop) for name, dur, loop, _ in mod.ANIMS}
    print(f"{mod.NAME}: {mesh.triangle_count} triangles, joints {rig.sk.names}")
    print("  clips: " + ", ".join(f"{n} {d:g} s{' loop' if l else ''}" for n, (d, l) in clips.items()))
    try:
        written = kit.write(mod, strict=False) + kit.paint_atlas(mod)
    except ValueError as e:
        raise PreviewError(str(e)) from e
    compile_assets(build, content, game, written)
    wanted = [args.clip] if args.clip else list(clips)
    for clip in wanted:
        if clip not in clips:
            raise PreviewError(f"no clip '{clip}' (have: {', '.join(clips)})")
        dur = clips[clip][0]
        if args.times and args.clip:
            times = [float(x) for x in args.times.split(",")]
        else:
            n = args.frames or (4 if clip == "idle" else 8)
            times = [dur * i / (n - 1) for i in range(n)]
        hand = " left" if args.left_handed else ""
        shots = [(f"{clip}_{i:02d}", [f"mv_viewmodel viewmodels/{mod.NAME} {clip}{hand}", f"mv_vm_anim {clip} {t:.4f}"])
                 for i, t in enumerate(times)]
        images = render(build, game, out, VIEWMODEL_SIZE, shots)
        sheet(out / f"{clip}.png", [(f"{clip} {t:.3f}s", images[name]) for (name, _), t in zip(shots, times)],
              columns=min(4, len(shots)), crosshair=True)


# ---------------------------------------------------------------------------------- characters

MODEL_AT = (128.0, 0.0)       # where mv_model puts the model: 128 units in front of the start camera


def _camera(angle_deg: float, dist: float, height: float, target_z: float) -> list[str]:
    """Camera on a circle around the model; angle 0 looks at its front, 90 at its left side."""
    a = math.radians(180.0 + angle_deg)
    x, y = MODEL_AT[0] + dist * math.cos(a), MODEL_AT[1] + dist * math.sin(a)
    pitch = math.degrees(math.atan2(height - target_z, dist))
    return [f"setpos {x:.2f} {y:.2f} {height:.2f}", f"setang {pitch:.2f} {math.degrees(a) + 180.0:.2f} 0"]


def preview_character(args, build: Path, out: Path) -> None:
    from assets.characters import kit
    mod = importlib.import_module(f"assets.characters.{args.name}")
    content, game = out / "content", out / "game"
    os.environ["GRIM_CONTENT_DIR"] = str(content)
    try:
        report = kit.report(mod)
        written = kit.write(mod, strict=False) + kit.paint_atlas(mod)
    except ValueError as e:
        raise PreviewError(str(e)) from e
    for line in report:
        print(line)
    compile_assets(build, content, game, written)
    shutil.copy(content / "textures" / "models" / f"{mod.NAME}.png", out / "atlas.png")
    team = args.team or {"covenant": "ember", "wardens": "azure"}[mod.TEAM]
    spawn = ["mv_clear", "setpos 0 0 56", "setang 0 0 0", f"mv_team {team}", f"mv_model characters/{mod.NAME} 1"]
    body = ["mv_fov 40"]                       # a long lens: little perspective distortion
    sheets = [s.strip() for s in (args.sheets or "turnaround,face,clips,lods").split(",")]
    for name in sheets:
        if name == "turnaround":
            views = (("front", 0), ("front 3/4", 40), ("left side", 90), ("back 3/4", 140), ("back", 180),
                     ("right side", 270))
            shots = [(f"turn{i}", (spawn + body + ["mv_anim idle all", "mv_time 0.5"] if i == 0 else [])
                      + _camera(a, 168.0, 43.0, 41.0)) for i, (_, a) in enumerate(views)]
            images = render(build, game, out, CHARACTER_SIZE, shots)
            sheet(out / "turnaround.png", [(views[i][0], images[f"turn{i}"]) for i in range(len(views))], 6)
            pose = [("bind pose (T), front", spawn + body + ["mv_anim bind all"] + _camera(0, 200.0, 43.0, 41.0)),
                    ("bind pose (T), back", _camera(180, 200.0, 43.0, 41.0))]
            images = render(build, game, out, (600, 540), [(f"bind{i}", c) for i, (_, c) in enumerate(pose)])
            sheet(out / "bind.png", [(pose[i][0], images[f"bind{i}"]) for i in range(2)], 2)
        elif name == "face":
            views = (("face", 0, 30.0, 66.5), ("face 3/4", 40, 30.0, 66.5), ("profile", 90, 30.0, 66.5),
                     ("bust", 15, 62.0, 58.0), ("from above", 20, 62.0, 96.0), ("back of head", 180, 34.0, 67.0))
            shots = []
            for i, (_, a, dist, height) in enumerate(views):
                pre = spawn + body + ["mv_anim idle all", "mv_time 0.5"] if i == 0 else []
                shots.append((f"face{i}", pre + _camera(a, dist, height, 66.0 if height > 80 else height)))
            images = render(build, game, out, (420, 420), shots)
            sheet(out / "face.png", [(views[i][0], images[f"face{i}"]) for i in range(len(views))], 3)
        elif name == "clips":
            shots, labels = [], []
            first = True
            for clip, times in CHARACTER_CLIPS:
                for t in times:
                    for a in (30, 150):
                        pre = spawn + body if first else []
                        first = False
                        shots.append((f"clip{len(shots):02d}", pre + [f"mv_anim {clip} all", f"mv_time {t}"]
                                      + _camera(a, 186.0, 43.0, 38.0)))
                        labels.append(f"{clip} {t:g}s {'front' if a < 90 else 'back'}")
            images = render(build, game, out, (300, 400), shots)
            sheet(out / "clips.png", [(labels[i], images[s[0]]) for i, s in enumerate(shots)], 8)
        elif name == "lods":
            shots = []
            for lod in (0, 1, 2):
                pre = spawn + body + ["mv_anim idle all", "mv_time 0.5"] if lod == 0 else []
                shots.append((f"lod{lod}", pre + [f"mv_lod {lod} all"] + _camera(25, 168.0, 43.0, 41.0)))
            images = render(build, game, out, CHARACTER_SIZE, shots)
            sheet(out / "lods.png", [(f"LOD {i}", images[f"lod{i}"]) for i in range(3)], 3)
            # As a player sees her across a room: the game's 90 degree view, both team colours.
            far = []
            for tc in ("ember", "azure"):
                for dist in (350.0, 900.0):
                    far.append((f"far_{tc}_{int(dist)}", ["mv_clear", "setpos 0 0 56", "setang 0 0 0", f"mv_team {tc}",
                                                         f"mv_model characters/{mod.NAME} 1", "mv_fov 90", "mv_lod -1 all",
                                                         "mv_anim idle all", "mv_time 0.5"] + _camera(20, dist, 56.0, 40.0)))
            images = render(build, game, out, (1280, 720), far)
            from PIL import Image
            cells = []
            for fname, _ in far:
                im = Image.open(images[fname])
                half = 110 if "350" in fname else 45
                crop = im.crop((640 - half, 360 - half, 640 + half, 360 + half)).resize((330, 330), Image.NEAREST)
                p = out / "user" / f"{fname}_crop.png"
                crop.save(p)
                cells.append((fname.replace("far_", "in game, ").replace("_", " at ") + " units", p))
            sheet(out / "ingame.png", cells, 4)
        else:
            raise PreviewError(f"unknown sheet '{name}' (turnaround, face, clips, lods)")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("kind", choices=("viewmodel", "character"))
    ap.add_argument("name", help="module name in assets/viewmodels or assets/characters")
    ap.add_argument("--out", required=True, help="scratch directory for this preview (created; reused between runs)")
    ap.add_argument("--build", help="build directory (default: build/linux-gcc, build/dev or build/linux-clang)")
    ap.add_argument("--clip", help="viewmodel: only this clip")
    ap.add_argument("--times", help="viewmodel, with --clip: comma-separated times in seconds")
    ap.add_argument("--frames", type=int, help="viewmodel: frames per clip, evenly spaced (default 8; idle 4)")
    ap.add_argument("--left-handed", action="store_true", help="viewmodel: mirrored, as with cl_righthand 0")
    ap.add_argument("--sheets", help="character: comma list of turnaround, face, clips, lods (default: all)")
    ap.add_argument("--team", choices=("ember", "azure", "none"), help="character: team colour (default: her side's)")
    args = ap.parse_args(argv)
    out = Path(args.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    try:
        build = find_build(args.build)
        (preview_viewmodel if args.kind == "viewmodel" else preview_character)(args, build, out)
    except PreviewError as e:
        print(f"preview: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
