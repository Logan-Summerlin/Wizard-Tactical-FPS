#!/usr/bin/env python3
"""Renders one generated model in the engine and writes contact sheets, so a viewmodel or a character can be judged by
eye while its module is being written. Only that module is generated (into <out>/content, never content/), compiled
into <out>/game and shown by modelview on top of a build's base content.

    python3 tools/content_gen/preview.py viewmodel hex_wand --out /tmp/p/hex_wand [--clip cast --times 0,0.03,0.06]
    python3 tools/content_gen/preview.py character cinder_witch --out /tmp/p/cinder_witch [--sheets face,clips]

Needs a build with modelview, modelc, texc and the base content, Xvfb, numpy and Pillow.
"""

import argparse
import dataclasses
import importlib
import math
import os
import shutil
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))

from assets import common as C, models as M, modeltex as T, viewmodels  # noqa: E402
from assets.mesh import MeshBuilder  # noqa: E402

# The clip sheets of a character: {sheet: [(clip, times, camera angle)]}, every clip of assets/clips.py.
CLIP_SHEETS = {
    "clips_move": [
        ("idle", (0.0, 0.7), 30), ("idle_alt", (0.6, 1.5, 1.85, 2.4), 30), ("crouch_idle", (0.0,), 60),
        ("walk", (0.0, 0.1, 0.2, 0.3), 65), ("run", (0.0, 0.07, 0.13, 0.2, 0.27, 0.34, 0.4, 0.5), 65),
        ("walk_back", (0.0, 0.2), 65), ("run_back", (0.0, 0.07, 0.13, 0.2), 65),
        ("strafe_left", (0.0, 0.1, 0.2, 0.3), 10), ("strafe_right", (0.0, 0.1, 0.2, 0.3), 10),
        ("crouch_walk", (0.0, 0.15, 0.3), 65)],
    "clips_actions": [
        ("cast", (0.11, 0.17, 0.2, 0.34), 50), ("cast_wand", (0.07, 0.13, 0.2), 50), ("cast_stream", (0.0,), 50),
        ("cast_tome", (0.0, 0.5, 0.75), 30), ("cast_bow", (0.18, 0.55, 0.66), 70),
        ("cast_throw", (0.18, 0.29, 0.38), 60),
        ("melee", (0.09, 0.17, 0.25), 40), ("recharge", (0.28, 0.5, 0.78, 1.62), 40), ("flinch", (0.06, 0.16), 40),
        ("jump", (0.07, 0.16, 0.4), 50), ("fall", (0.3,), 50), ("land", (0.06, 0.11), 50)],
    "clips_full": [
        ("plant", (0.0, 0.4), 50), ("seal", (0.0, 0.3), 50), ("death", (0.1, 0.4, 0.7, 1.2), 90),
        ("death_front", (0.1, 0.4, 0.7, 1.2), 90), ("death_left", (0.1, 0.4, 0.7, 1.2), 0),
        ("death_right", (0.4, 1.2), 0), ("victory", (0.22, 0.48, 0.74, 1.05, 2.0), 25),
        ("defeat", (0.8, 1.45, 2.3), 40)],
}
SHEETS = ("turnaround", "face", "clips", "lods", "backgrounds", "items")
# The rooms of `backgrounds`; they glow, so the screen shows the albedo at x1.25: dark, mid-grey and bright.
BACKDROPS = {"dark": (16, 15, 20), "mid": (100, 100, 100), "bright": (188, 186, 176)}
SUPERSAMPLE = 2               # pictures are rendered this many times larger and scaled down (modelview has no MSAA)
CARRIER_SHIFT = 56.0          # modelview steps a model spawned on another this far to the camera's right
MODEL_AT = (128.0, 0.0)       # where mv_model puts the model: 128 units in front of the start camera


class PreviewError(Exception):
    pass


def find_build(arg: str | None) -> Path:
    for b in [Path(arg)] if arg else [REPO / "build" / n for n in ("linux-gcc", "dev", "linux-clang")]:
        if all((b / "bin" / t).exists() for t in ("modelview", "modelc", "texc")) and (b / "base").is_dir():
            return b
    raise PreviewError("no build with bin/modelview, bin/modelc, bin/texc and base/")


def run(cmd, **kw) -> str:
    p = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, **kw)
    if p.returncode != 0:
        raise PreviewError(f"{Path(str(cmd[0])).name} failed ({p.returncode}):\n{p.stdout[-3000:]}{p.stderr[-3000:]}")
    return p.stdout + p.stderr


def compile_assets(build: Path, out: Path, written: list[str]) -> None:
    """modelc for every .gqc and texc for every .png of `written` (paths relative to <out>/content)."""
    for rel in written:
        src, dst = out / "content" / rel, out / "game" / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        if rel.endswith(".gqc"):
            run([build / "bin" / "modelc", src, "-o", dst.with_suffix(".gmdl"), "--content", out / "content"])
        elif rel.endswith(".png"):
            run([build / "bin" / "texc", src, "-o", dst.with_suffix(".gtex"), "--palette", "0"])


def render_sheet(build: Path, out: Path, name: str, size, columns: int, cells, crosshair=False) -> None:
    """Runs modelview once and writes <out>/<name>.png: cells is [(label, console commands before the screenshot[, half
    size of the square to crop round the middle])]."""
    user = out / "user"
    shutil.rmtree(user, ignore_errors=True)
    user.mkdir(parents=True)
    commands = ["r_fixed_time 1", "mv_fixed_dt 0.016", "mv_hud 0", "mv_grid 0"]
    for i, (_, cmds, *_) in enumerate(cells):
        commands += [*cmds, "wait 2", f"screenshot cell{i:03d}", "wait 2"]
    argv = [build / "bin" / "modelview", "-basedir", build / "base", "-game", out / "game", "-userdir", user,
            "-width", size[0] * SUPERSAMPLE, "-height", size[1] * SUPERSAMPLE]
    for c in commands + ["quit"]:
        head, *rest = c.split()
        argv += ["+" + head, *rest]
    if not os.environ.get("DISPLAY"):
        argv = ["xvfb-run", "-a", "-s",
                f"-screen 0 {max(size[0] * SUPERSAMPLE, 1280)}x{max(size[1] * SUPERSAMPLE, 720)}x24",
                *argv]
    for line in run(argv, env=dict(os.environ, LIBGL_ALWAYS_SOFTWARE="1"), timeout=600).splitlines():
        if "WARNING" in line and any(w in line for w in ("model", "anim", "texture")):
            print("  modelview:", line.strip())
    tiles = []
    for i, (label, _, *crop) in enumerate(cells):
        im = Image.open(user / "screenshots" / f"cell{i:03d}.png").convert("RGB").resize(size, Image.BOX)
        cx, cy = im.width // 2, im.height // 2
        if crop:
            im = im.crop((cx - crop[0], cy - crop[0], cx + crop[0], cy + crop[0])).resize((330, 330), Image.NEAREST)
        d = ImageDraw.Draw(im)
        if crosshair:
            d.line([(cx - 6, cy), (cx + 6, cy)], fill=(0, 255, 0))
            d.line([(cx, cy - 6), (cx, cy + 6)], fill=(0, 255, 0))
        d.rectangle([0, 0, 8 + 6 * len(label), 13], fill=(0, 0, 0))
        d.text((3, 1), label, fill=(255, 255, 120))
        tiles.append(im)
    w, h = tiles[0].size
    canvas = Image.new("RGB", (columns * w, math.ceil(len(tiles) / columns) * h), (40, 40, 48))
    for i, im in enumerate(tiles):
        canvas.paste(im, ((i % columns) * w, (i // columns) * h))
    canvas.save(out / f"{name}.png")
    print(f"  wrote {out / name}.png  ({canvas.width}x{canvas.height}, {len(tiles)} frames)")


def preview_viewmodel(args, build: Path, out: Path) -> None:
    from assets.viewmodels import kit
    mod = importlib.import_module(f"assets.viewmodels.{args.name}")
    rig = kit.make_rig(mod)
    for problem in kit.check(mod, rig):
        print("  CHECK FAILED:", problem)
    print(f"{mod.NAME}: {kit.build_mesh(mod, rig)[0].triangle_count} triangles with the ink shell, "
          f"joints {rig.sk.names}")
    compile_assets(build, out, kit.write(mod, strict=False) + kit.write_world(mod) + kit.paint_atlas(mod))
    clips = {name: dur for name, dur, _, _ in mod.ANIMS}
    if args.clip and args.clip not in clips:
        raise PreviewError(f"no clip '{args.clip}' (have: {', '.join(clips)})")
    for clip in [args.clip] if args.clip else clips:
        n = args.frames or (4 if clip == "idle" else 8)
        times = [clips[clip] * i / (n - 1) for i in range(n)]
        if args.times and args.clip:
            times = [float(x) for x in args.times.split(",")]
        spawn = f"mv_viewmodel viewmodels/{mod.NAME} {clip}" + (" left" if args.left_handed else "")
        cells = [(f"{clip} {t:.3f}s", [spawn, f"mv_vm_anim {clip} {t:.4f}"]) for t in times]
        render_sheet(build, out, clip, (512, 288), min(4, len(cells)), cells, crosshair=True)
    if not args.clip or args.world:
        # What a character holds, from the angles others see: the origin is the fist, the far picture the far mesh.
        views = {"left": (90, 78.0), "right": (-90, 78.0), "front": (35, 78.0), "back": (145, 78.0),
                 "above": (60, 60.0, 50.0), "far": (60, 420.0)}
        render_sheet(build, out, "world", (400, 400), 3, [
            (name,
             (["mv_clear", "setpos 0 0 0", "setang 0 0 0", f"mv_model world/w_{args.name} 1", "mv_fov 60"] if i == 0
                    else []) + camera(v[0], v[1], v[2] if len(v) > 2 else 6.0, 6.0)) for i, (name, v) in
            enumerate(views.items())])


def camera(angle: float, dist: float, height: float, target_z: float, fwd: float = 0.0, left: float = 0.0) -> list[str]:
    """Camera on a circle round a point of the model."""
    a = math.radians(180.0 + angle)
    x = MODEL_AT[0] - fwd + dist * math.cos(a)  # she faces the start camera: -X
    y = MODEL_AT[1] - left + dist * math.sin(a)
    pitch = math.degrees(math.atan2(height - target_z, dist))
    return [f"setpos {x:.2f} {y:.2f} {height:.2f}", f"setang {pitch:.2f} {angle + 360.0:.2f} 0"]


def write_item_carrier(mod, item: str) -> list[str]:
    """modelview cannot draw a model at another model's attachment: a stand-in, the item's world model skinned to
    hand_r of a copy of her skeleton with her clips."""
    from assets.characters import kit
    from assets.viewmodels import kit as item_kit
    b = kit.built(mod)
    sk = b.rig.sk
    shifted = M.make_skeleton([(n, sk.names[p] if p >= 0 else None, tuple(sk.world[i] + (-CARRIER_SHIFT, 0.0, 0.0)))
                               for i, (n, p) in enumerate(zip(sk.names, sk.parents))])
    held = viewmodels.load(item)
    mesh, _ = item_kit.world_mesh(held, item_kit.make_rig(held), 1)
    hand = sk.index["hand_r"]
    offset = next(o for n, _, o in M.BLOCKOUT_ATTACHMENTS if n == "focus")
    pos = mesh.positions + (shifted.world[hand] + np.asarray(offset)).astype(np.float32)
    joints, weights = np.zeros((len(pos), 4), np.uint8), np.zeros((len(pos), 4), np.float32)
    joints[:, 0], weights[:, 0] = hand, 1.0
    return M.write_skeletal(f"preview/carrier_{mod.NAME}_{item}", shifted,
                            [("Body_LOD0", dataclasses.replace(mesh, positions=pos, joints=joints, weights=weights))],
                            f"models/{held.NAME}", b.clips) + item_kit.paint_atlas(held)


def write_backdrops() -> list[str]:
    """A wall and a floor in one flat glowing colour each (modelview has no clear colour command)."""
    out, rects = [], {"c": (0, 0, 16, 16)}
    for name, colour in BACKDROPS.items():
        mb = MeshBuilder(16, rects, skinned=False)
        mb.box((0.0, 150.0, -4.0), (420.0, 150.0, 4.0), rects={"*": "c"})              # wall, facing +Z
        mb.box((0.0, -2.2, 300.0), (420.0, 2.0, 300.0), rects={"*": "c"})              # floor toward the camera
        atlas = T._Atlas(16, rects)
        texels = np.broadcast_to(C.rgb(colour), (*T._uv(rects["c"])[0].shape, 3)).astype(np.float32).copy()
        atlas.put("c", texels, spec=0.0, illum=1.0, detail=0.0)
        out += atlas.save(f"preview_bg_{name}")
        out += M.write_rigid(f"preview/bg_{name}", mb.build(), f"models/preview_bg_{name}")
    return out


def character_sheet(mod, sheet: str, team: str, own_item: str):
    """(name, image size, columns, cells) of the pictures of one of SHEETS."""
    from assets.characters import paint as P

    def spawn(item=own_item, team=team, extra=(), pose=("mv_anim idle all", "mv_time 0.5")) -> list[str]:
        """Clears the scene and puts her (and what she holds) at MODEL_AT, facing the start camera."""
        colour = "none" if team == "none" else " ".join(f"{c:g}" for c in P.SCHEMES[team].team)
        cmds = ["mv_clear", "setpos 0 0 56", "setang 0 0 0", f"mv_team {colour}", f"mv_model characters/{mod.NAME} 1"]
        if item:
            cmds.append(f"mv_model preview/carrier_{mod.NAME}_{item} 1")
        for name in extra:  # backdrops: 70 units behind her
            cmds += ["setpos 70 0 56", "setang 0 0 0", f"mv_model preview/{name} 1"]
        return cmds + ["mv_fov 40", *pose]

    def poses(clips, dist, height, target):
        return [(f"{clip} {t:g}s", [f"mv_anim {clip} all", f"mv_time {t}", *camera(angle, dist, height, target)])
                for clip, times, angle in clips for t in times]

    def first(setup, cells):
        """The setup before the first cell's commands; the scene then stays."""
        return [(cells[0][0], setup + cells[0][1]), *cells[1:]]

    def far(dist):
        return ["mv_fov 90", "mv_lod -1 all", *camera(20, dist, 56.0, 40.0)]

    body = (168.0, 43.0, 41.0)
    if sheet == "turnaround":
        views = {"front": 0, "front 3/4": 40, "left side": 90, "back 3/4": 140, "back": 180, "right side": 270}
        yield "turnaround", (380, 540), 6, first(spawn(), [(n, camera(a, *body)) for n, a in views.items()])
        yield "bind", (600, 540), 2, first(spawn(None, pose=["mv_anim bind all"]), [
            (f"bind pose (T), {n}", camera(a, 200.0, 43.0, 41.0)) for n, a in (("front", 0), ("back", 180))])
    elif sheet == "face":
        # label: angle, distance, camera height, height of the point looked at, forward, left
        views = {"face": (0, 30.0, 66.5, 66.5), "face 3/4": (40, 30.0, 66.5, 66.5), "profile": (90, 30.0, 66.5, 66.5),
                 "bust": (15, 62.0, 58.0, 58.0), "from above": (20, 62.0, 96.0, 66.0),
                 "back of head": (180, 34.0, 67.0, 67.0), "right hand (idle)": (-40, 22.0, 54.0, 49.0, 15.0, -11.5),
                 "left hand (idle)": (60, 22.0, 44.0, 38.0, 8.0, 14.0), "feet": (25, 44.0, 16.0, 4.0, 2.0)}
        yield "face", (420, 420), 3, first(spawn(None), [(n, camera(*v)) for n, v in views.items()])
    elif sheet == "clips":
        for name, clips in CLIP_SHEETS.items():
            yield name, (300, 400), 8, first(spawn(), poses(clips, 196.0, 44.0, 36.0))
    elif sheet == "lods":
        yield "lods", (380, 540), 3, first(spawn(None), [
            (f"LOD {i}", [f"mv_lod {i} all", *camera(25, *body)]) for i in range(3)])
        # As a player sees her across a room: the game's 90 degree view, both team colours.
        yield "ingame", (1280, 720), 4, [(f"in game, {side} at {dist} units", spawn(team=side) + far(dist), half)
                                         for side in ("covenant", "wardens") for dist, half in ((350, 110), (900, 45))]
    elif sheet == "backgrounds":
        yield "backgrounds", (1280, 720), 3, [
            (f"{name} room, {dist} units", spawn(extra=(f"bg_{name}",), pose=["mv_time 0.5"]) + far(dist), half)
            for name in BACKDROPS for dist, half in ((168, 190), (350, 110), (900, 45))]
    else:
        clips = (("idle", (0.5,), -35), ("cast", (0.21,), -60), ("cast_wand", (0.14,), -40))
        yield "items", (300, 360), 9, [cell for item in viewmodels.ITEMS for cell in first(spawn(item), [
            (f"{item}: {label}", cmds) for label, cmds in poses(clips, 120.0, 52.0, 46.0)])]


def preview_character(args, build: Path, out: Path) -> None:
    from assets.characters import kit
    mod = importlib.import_module(f"assets.characters.{args.name}")
    sheets = args.sheets.split(",") if args.sheets else SHEETS
    if not set(sheets) <= set(SHEETS):
        raise PreviewError(f"sheets are {', '.join(SHEETS)}")
    if "clips" not in sheets:
        kit.PREVIEW_CLIPS = {"idle", "cast", "cast_wand"} if "items" in sheets else {"idle"}
    print("\n".join(kit.report(mod)))
    written = kit.write(mod, strict=False) + kit.paint_atlas(mod) + write_backdrops()
    for item in viewmodels.ITEMS if "items" in sheets else [mod.HOLDS] if mod.HOLDS else []:
        written += write_item_carrier(mod, item)
    compile_assets(build, out, written)
    for name in sheets:
        for sheet in character_sheet(mod, name, args.team or mod.TEAM, mod.HOLDS):
            render_sheet(build, out, *sheet)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("kind", choices=("viewmodel", "character"))
    ap.add_argument("name", help="module name in assets/viewmodels or assets/characters")
    ap.add_argument("--out", required=True, type=Path, help="work and output directory")
    ap.add_argument("--build", help="build directory (default: build/linux-gcc)")
    ap.add_argument("--clip", help="viewmodel: only this clip")
    ap.add_argument("--times", help="viewmodel, with --clip: comma-separated times in seconds")
    ap.add_argument("--frames", type=int, help="viewmodel: frames per clip")
    ap.add_argument("--world", action="store_true",
                    help="viewmodel, with --clip: also the model others see in the hand")
    ap.add_argument("--left-handed", action="store_true", help="viewmodel: mirrored, as with cl_righthand 0")
    ap.add_argument("--sheets", help="character: comma-separated subset of " + ", ".join(SHEETS))
    ap.add_argument("--team", choices=("covenant", "wardens", "none"), help="character: team colour (default: her own)")
    args = ap.parse_args(argv)
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    os.environ["GRIM_CONTENT_DIR"] = str(out / "content")
    try:
        (preview_viewmodel if args.kind == "viewmodel" else preview_character)(args, find_build(args.build), out)
    except (PreviewError, ValueError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
