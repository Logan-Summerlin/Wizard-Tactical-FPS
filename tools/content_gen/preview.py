#!/usr/bin/env python3
"""Renders one generated model in the engine and writes contact sheets, so a viewmodel or a
character can be judged by eye while its generator module is being written.

    python3 tools/content_gen/preview.py viewmodel hex_wand --out /tmp/p/hex_wand
    python3 tools/content_gen/preview.py viewmodel hex_wand --out /tmp/p/hex_wand --clip cast --times 0,0.03,0.06,0.1
    python3 tools/content_gen/preview.py character cinder_witch --out /tmp/p/cinder_witch
    python3 tools/content_gen/preview.py character cinder_witch --out /tmp/p/cinder_witch --sheets face,clips
    python3 tools/content_gen/preview.py character cinder_witch --out /tmp/p/cinder_witch --sheets backgrounds,foci

Character sheets: turnaround (+ bind), face (with the hands and feet), clips (clips_move,
clips_actions, clips_full: every clip of assets/clips.py), lods (+ ingame), backgrounds (dark,
mid-grey and bright rooms: backdrop models written into <out>/content, since modelview has no
clear-colour command) and foci (her holding each held focus: modelview cannot draw a model at
another model's attachment, so a stand-in carrying the focus on a copy of her skeleton is
written into <out>/content and spawned with her).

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
# The clip sheets: (sheet, [(clip, times, camera angle)]). Every clip of assets/clips.py is shown.
CHARACTER_CLIPS = (
    ("clips_move", [("idle", (0.5,), 30), ("idle_alt", (0.7, 2.2, 3.2), 30), ("walk", (0.0, 0.25, 0.5), 60),
                    ("walk_back", (0.0, 0.25, 0.5), 60), ("run", (0.0, 0.2, 0.4), 60), ("run_back", (0.0, 0.2, 0.4), 60),
                    ("strafe_left", (0.0, 0.2, 0.4, 0.6), 0), ("strafe_right", (0.0, 0.2, 0.4, 0.6), 0),
                    ("crouch_idle", (0.0, 1.0), 40), ("crouch_walk", (0.0, 0.3, 0.6, 0.9), 60), ("jump", (0.1, 0.4), 40),
                    ("fall", (0.0, 0.3), 40), ("land", (0.04, 0.11, 0.2), 40)]),
    ("clips_actions", [("cast", (0.12, 0.21, 0.4), 40), ("cast_wand", (0.08, 0.14, 0.21), 40),
                       ("cast_stream", (0.0, 0.5), 40), ("cast_tome", (0.0, 0.5), 30),
                       ("cast_bow", (0.18, 0.45, 0.66), 70), ("cast_throw", (0.2, 0.3, 0.4), 60),
                       ("melee", (0.1, 0.18, 0.26), 30), ("recharge", (0.3, 0.55, 0.95), 30),
                       ("flinch", (0.06, 0.17), 30)]),
    ("clips_full", [("plant", (0.0, 1.0), 50), ("seal", (0.0, 0.5, 1.0), 50), ("death", (0.4, 0.8, 1.2), 90),
                    ("death_front", (0.4, 0.8, 1.2), 90), ("death_left", (0.4, 0.8, 1.2), 0),
                    ("death_right", (0.4, 0.8, 1.2), 0), ("victory", (0.3, 0.75, 2.5), 25),
                    ("defeat", (0.9, 1.8, 2.5), 40)]),
)
# Backdrops of the `backgrounds` sheet: albedo shown at x1.25 (they glow: G = 1), so the screen
# shows a dark, a mid-grey and a bright room colour.
BACKDROPS = (("dark", (16, 15, 20)), ("mid", (100, 100, 100)), ("bright", (188, 186, 176)))
CARRIER_SHIFT = 56.0          # modelview steps a model spawned on another this far to the camera's right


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


def _camera(angle_deg: float, dist: float, height: float, target_z: float, fwd: float = 0.0,
            left: float = 0.0) -> list[str]:
    """Camera on a circle round a point of the model (`fwd` inches in front of her, `left` to her
    left, at height target_z); angle 0 looks at her front, 90 at her left side."""
    a = math.radians(180.0 + angle_deg)
    cx, cy = MODEL_AT[0] - fwd, MODEL_AT[1] - left           # she faces the start camera: -X
    x, y = cx + dist * math.cos(a), cy + dist * math.sin(a)
    pitch = math.degrees(math.atan2(height - target_z, dist))
    return [f"setpos {x:.2f} {y:.2f} {height:.2f}", f"setang {pitch:.2f} {math.degrees(a) + 180.0:.2f} 0"]


def _team_command(team: str) -> str:
    """mv_team with the kit's colour of a side (the engine's own constants may still be older)."""
    from assets.characters import paint as P
    if team == "none":
        return "mv_team none"
    side = {"crimson": "covenant", "sky": "wardens"}[team]
    return "mv_team " + " ".join(f"{c:g}" for c in P.SCHEMES[side].team)


def write_focus_carrier(mod, focus: str) -> list[str]:
    """modelview cannot draw a model at another model's attachment, so the preview writes a
    stand-in: the focus skinned rigidly to hand_r of a copy of her skeleton, with her clips. The
    copy is shifted so that, spawned right after her (modelview then steps it CARRIER_SHIFT units
    to the camera's right), it stands exactly where she stands."""
    import numpy as np
    from assets import common as C
    from assets import foci, models as M
    from assets.characters import kit
    from assets.mesh import Mesh
    b = kit.built(mod)
    sk = b.rig.sk
    spec = [(n, sk.names[p] if p >= 0 else None, tuple(sk.world[i] + (-CARRIER_SHIFT, 0.0, 0.0)))
            for i, (n, p) in enumerate(zip(sk.names, sk.parents))]
    shifted = M.make_skeleton(spec)
    item, _tip = foci.build(focus)
    hand = sk.index["hand_r"]
    offset = next(o for n, bone, o in M.BLOCKOUT_ATTACHMENTS if n == "focus")
    pos = item.positions + (shifted.world[hand] + np.asarray(offset)).astype(np.float32)
    joints = np.zeros((len(pos), 4), np.uint8)
    joints[:, 0] = hand
    weights = np.zeros((len(pos), 4), np.float32)
    weights[:, 0] = 1.0
    mesh = Mesh(pos * M.INCH_TO_M, item.normals, item.uvs, item.indices, joints, weights)
    name = f"carrier_{mod.NAME}_{focus}"
    path = C.out_path("models", "preview", f"{name}.gltf")
    M._export_skeletal(path, shifted, [("Body_LOD0", mesh)], f"models/{foci.ATLAS}",
                       f"../../textures/models/{foci.ATLAS}.png", b.clips)
    M._write_gqc(path.with_suffix(".gqc"), name, f"models/preview/{name}.gltf", [(0, "Body_LOD0")],
                 [(c[0], c[2], c[1]) for c in b.clips], [], [], [], ["Preview stand-in (preview.py)."])
    return [f"models/preview/{name}.gltf", f"models/preview/{name}.gqc"]


def write_backdrops() -> list[str]:
    """A wall and a floor in one flat glowing colour each (modelview has no clear colour command)."""
    import numpy as np
    from assets import common as C, models as M, modeltex as T
    from assets.mesh import MeshBuilder
    out = []
    for name, colour in BACKDROPS:
        rects = {"c": (0, 0, 16, 16)}
        mb = MeshBuilder(16, rects, skinned=False)
        mb.box((0.0, 150.0, -4.0), (420.0, 150.0, 4.0), rects={"*": "c"})              # wall, facing +Z
        mb.box((0.0, -2.2, 300.0), (420.0, 2.0, 300.0), rects={"*": "c"})              # floor toward the camera
        atlas = T._Atlas(16, rects)
        u, _ = T._uv(rects["c"])
        atlas.put("c", np.broadcast_to(C.rgb(colour), u.shape + (3,)).astype(np.float32).copy(), spec=0.0,
                  illum=1.0, detail=0.0)
        tex = atlas.save(f"preview_bg_{name}")
        p = C.out_path("models", "preview", f"bg_{name}.gltf")
        M._export_rigid(p, f"bg_{name}", mb.build(), f"models/preview_bg_{name}",
                        f"../../textures/models/preview_bg_{name}.png")
        M._write_gqc(p.with_suffix(".gqc"), f"bg_{name}", f"models/preview/bg_{name}.gltf", [(0, f"bg_{name}")],
                     [], [], [], [], ["Preview backdrop (preview.py)."])
        out += tex + [f"models/preview/bg_{name}.gltf", f"models/preview/bg_{name}.gqc"]
    return out


class CharacterPreview:
    """The sheets of one character."""

    def __init__(self, args, build: Path, out: Path, mod):
        self.args, self.build, self.out, self.mod = args, build, out, mod
        self.game = out / "game"
        self.team = args.team or {"covenant": "crimson", "wardens": "sky"}[mod.TEAM]
        from assets.characters import kit
        self.focus = kit.focus(mod)

    def spawn(self, team=None, focus="own", extra=()) -> list[str]:
        """Clears the scene and puts her (and her focus) at MODEL_AT, facing the start camera."""
        focus = self.focus if focus == "own" else focus
        cmds = ["mv_clear", "setpos 0 0 56", "setang 0 0 0", _team_command(team or self.team),
                f"mv_model characters/{self.mod.NAME} 1"]
        if focus:
            cmds.append(f"mv_model preview/carrier_{self.mod.NAME}_{focus} 1")
        for name in extra:                                     # backdrops: 70 units behind her
            cmds += ["setpos 70 0 56", "setang 0 0 0", f"mv_model preview/{name} 1"]
        return cmds + ["mv_fov 40"]

    def render(self, size, shots):
        return render(self.build, self.game, self.out, size, shots)

    def turnaround(self):
        views = (("front", 0), ("front 3/4", 40), ("left side", 90), ("back 3/4", 140), ("back", 180), ("right side", 270))
        shots = [(f"turn{i}", (self.spawn() + ["mv_anim idle all", "mv_time 0.5"] if i == 0 else [])
                  + _camera(a, 168.0, 43.0, 41.0)) for i, (_, a) in enumerate(views)]
        images = self.render(CHARACTER_SIZE, shots)
        sheet(self.out / "turnaround.png", [(views[i][0], images[f"turn{i}"]) for i in range(len(views))], 6)
        pose = [("bind pose (T), front", self.spawn(focus=None) + ["mv_anim bind all"] + _camera(0, 200.0, 43.0, 41.0)),
                ("bind pose (T), back", _camera(180, 200.0, 43.0, 41.0))]
        images = self.render((600, 540), [(f"bind{i}", c) for i, (_, c) in enumerate(pose)])
        sheet(self.out / "bind.png", [(pose[i][0], images[f"bind{i}"]) for i in range(2)], 2)

    def face(self):
        # (label, angle, distance, camera height, (forward, left, height) of the point looked at)
        views = (("face", 0, 30.0, 66.5, (0, 0, 66.5)), ("face 3/4", 40, 30.0, 66.5, (0, 0, 66.5)),
                 ("profile", 90, 30.0, 66.5, (0, 0, 66.5)), ("bust", 15, 62.0, 58.0, (0, 0, 58.0)),
                 ("from above", 20, 62.0, 96.0, (0, 0, 66.0)), ("back of head", 180, 34.0, 67.0, (0, 0, 67.0)),
                 ("right hand (idle)", -40, 22.0, 54.0, (15.0, -11.5, 49.0)),
                 ("left hand (idle)", 60, 22.0, 44.0, (8.0, 14.0, 38.0)), ("feet", 25, 44.0, 16.0, (2.0, 0.0, 4.0)))
        shots = []
        for i, (_, a, dist, height, (fwd, left, z)) in enumerate(views):
            pre = self.spawn(focus=None) + ["mv_anim idle all", "mv_time 0.5"] if i == 0 else []
            shots.append((f"face{i}", pre + _camera(a, dist, height, z, fwd, left)))
        images = self.render((420, 420), shots)
        sheet(self.out / "face.png", [(views[i][0], images[f"face{i}"]) for i in range(len(views))], 3)

    def clips(self):
        for name, clips in CHARACTER_CLIPS:
            shots, labels = [], []
            for clip, times, angle in clips:
                for t in times:
                    pre = self.spawn() if not shots else []
                    shots.append((f"clip{len(shots):02d}", pre + [f"mv_anim {clip} all", f"mv_time {t}"]
                                  + _camera(angle, 196.0, 44.0, 36.0)))
                    labels.append(f"{clip} {t:g}s")
            images = self.render((300, 400), shots)
            sheet(self.out / f"{name}.png", [(labels[i], images[s[0]]) for i, s in enumerate(shots)], 8)

    def lods(self):
        shots = []
        for lod in (0, 1, 2):
            pre = self.spawn(focus=None) + ["mv_anim idle all", "mv_time 0.5"] if lod == 0 else []
            shots.append((f"lod{lod}", pre + [f"mv_lod {lod} all"] + _camera(25, 168.0, 43.0, 41.0)))
        images = self.render(CHARACTER_SIZE, shots)
        sheet(self.out / "lods.png", [(f"LOD {i}", images[f"lod{i}"]) for i in range(3)], 3)
        self.ingame()

    def _far_cells(self, shots_spec, tag) -> list:
        """Renders 1280x720 frames at the game's 90 degree view and crops round her."""
        from PIL import Image
        images = self.render((1280, 720), [(n, c) for n, c, _ in shots_spec])
        cells = []
        for fname, _, label in shots_spec:
            im = Image.open(images[fname])
            half = 110 if "350" in fname else 45
            crop = im.crop((640 - half, 360 - half, 640 + half, 360 + half)).resize((330, 330), Image.NEAREST)
            p = self.out / "cells" / f"{tag}_{fname}.png"
            p.parent.mkdir(exist_ok=True)
            crop.save(p)
            cells.append((label, p))
        return cells

    def ingame(self):
        """As a player sees her across a room: the game's 90 degree view, both team colours."""
        spec = []
        for tc in ("crimson", "sky"):
            for dist in (350.0, 900.0):
                spec.append((f"far_{tc}_{int(dist)}", self.spawn(team=tc) + ["mv_fov 90", "mv_lod -1 all",
                             "mv_anim idle all", "mv_time 0.5"] + _camera(20, dist, 56.0, 40.0),
                             f"in game, {tc} at {int(dist)} units"))
        sheet(self.out / "ingame.png", self._far_cells(spec, "ingame"), 4)

    def backgrounds(self):
        """Her team read and outline against a dark, a mid-grey and a bright room, near and at
        350 and 900 units."""
        near, far = [], []
        for name, _ in BACKDROPS:
            spawn = self.spawn(extra=(f"bg_{name}",)) + ["mv_time 0.5"]       # new models start in idle
            near.append((f"bg_{name}", spawn + _camera(30, 168.0, 43.0, 41.0)))
            for dist in (350.0, 900.0):
                far.append((f"bg_{name}_{int(dist)}", spawn + ["mv_fov 90", "mv_lod -1 all"]
                            + _camera(20, dist, 56.0, 40.0), f"{name} room, {int(dist)} units"))
        images = self.render(CHARACTER_SIZE, near)
        from PIL import Image
        cells = []
        for (n, _), (bg, _c) in zip(near, BACKDROPS):
            full = Image.open(images[n]).convert("RGB")
            im = Image.new("RGB", (330, 330), full.getpixel((2, 2)))
            small = full.resize((round(full.width * 330 / full.height), 330), Image.BILINEAR)
            im.paste(small, ((330 - small.width) // 2, 0))
            p = self.out / "cells" / f"{n}_near.png"
            p.parent.mkdir(exist_ok=True)
            im.save(p)
            cells.append((f"{bg} room, near", p))
        far_cells = self._far_cells(far, "bg")
        order = []
        for i in range(len(BACKDROPS)):
            order += [cells[i], far_cells[2 * i], far_cells[2 * i + 1]]
        sheet(self.out / "backgrounds.png", order, 3)

    def foci(self):
        """Her holding each focus class: idle, the cast thrust and the cast_wand flick."""
        from assets import foci
        shots, labels = [], []
        for focus in foci.FOCI:
            for clip, t, angle in (("idle", 0.5, -35), ("cast", 0.21, -60), ("cast_wand", 0.14, -40)):
                pre = self.spawn(focus=focus) if not shots or clip == "idle" else []
                shots.append((f"focus{len(shots):02d}", pre + [f"mv_anim {clip} all", f"mv_time {t}"]
                              + _camera(angle, 120.0, 52.0, 46.0)))
                labels.append(f"{focus}: {clip} {t:g}s")
        images = self.render((300, 360), shots)
        sheet(self.out / "foci.png", [(labels[i], images[s[0]]) for i, s in enumerate(shots)], 6)


CHARACTER_SHEETS = ("turnaround", "face", "clips", "lods", "backgrounds", "foci")


def preview_character(args, build: Path, out: Path) -> None:
    from assets import foci
    from assets.characters import kit
    mod = importlib.import_module(f"assets.characters.{args.name}")
    content, game = out / "content", out / "game"
    os.environ["GRIM_CONTENT_DIR"] = str(content)
    sheets = [s.strip() for s in (args.sheets or ",".join(CHARACTER_SHEETS)).split(",")]
    unknown = [s for s in sheets if s not in CHARACTER_SHEETS]
    if unknown:
        raise PreviewError(f"unknown sheet {unknown} ({', '.join(CHARACTER_SHEETS)})")
    try:
        report = kit.report(mod)
        written = kit.write(mod, strict=False) + kit.paint_atlas(mod) + foci.paint()
    except ValueError as e:
        raise PreviewError(str(e)) from e
    for line in report:
        print(line)
    carriers = (set(foci.FOCI) if "foci" in sheets else set()) | {kit.focus(mod)}
    for focus in sorted(carriers):
        written += write_focus_carrier(mod, focus)
    if "backgrounds" in sheets:
        written += write_backdrops()
    compile_assets(build, content, game, written)
    shutil.copy(content / "textures" / "models" / f"{mod.NAME}.png", out / "atlas.png")
    pv = CharacterPreview(args, build, out, mod)
    for name in sheets:
        getattr(pv, name)()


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
    ap.add_argument("--sheets", help="character: comma list of turnaround, face, clips, lods, backgrounds, foci "
                    "(default: all)")
    ap.add_argument("--team", choices=("crimson", "sky", "none"), help="character: team colour (default: her side's)")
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
