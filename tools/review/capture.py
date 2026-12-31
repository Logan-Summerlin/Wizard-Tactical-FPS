"""Pictures and recordings of the running game for the review pages: every function starts a program of the build with a
script of console commands and collects the screenshots it wrote."""
from __future__ import annotations

import os
import shutil
import subprocess
from pathlib import Path
from typing import Any, Sequence

from common import InfraError, binary, run

Shot = tuple[str, Sequence[str]]    # name of the screenshot, console commands before it

RECORD_SIZE = (960, 540)
TICKS_PER_FRAME = 2                 # of 64 a second: recordings have 32 frames a second
WARM_UP = 60                        # frames until the item is drawn and the models stand still

# Where items are recorded: the Wardens' solar of Ashford Keep, an open room with dark walls. The player stands at one
# end and looks along the room, an idle bot is the target.
STUDIO, STUDIO_X, STUDIO_Y, TARGET_Y, STAND = "ashford_keep", 1472, -290, 20, 40


def screenshots(program: str, build: Path, out: Path, size: Sequence[int], setup: Sequence[str], shots: Sequence[Shot],
                settle: int = 2, keep: bool = False) -> Path:
    """Runs client or modelview through `setup` and `shots`, waiting `settle` frames after each; returns the directory
    with <name>.png of each shot. With `keep`, pictures that the same commands made before are used again."""
    user = out / "user"
    made = user / "screenshots"
    script = [c for name, commands in shots for c in (*commands, f"screenshot {name}", f"wait {settle}")]
    text = "\n".join([*script, "quit"]) + "\n"
    if keep and (user / "review.cfg").is_file() and (user / "review.cfg").read_text(encoding="utf-8") == text and all(
            (made / f"{name}.png").is_file() for name, _ in shots):
        return made
    shutil.rmtree(out, ignore_errors=True)
    user.mkdir(parents=True)
    (user / "review.cfg").write_text(text, encoding="utf-8")
    before = [w for c in setup for w in ("+" + c).split()]
    screen = f"-screen 0 {max(size[0], 1280)}x{max(size[1], 720)}x24"
    display = [] if os.environ.get("DISPLAY") else ["xvfb-run", "-a", "-s", screen]
    p = run([*display, binary(build, program), "-basedir", build / "base",
             "-userdir", user, "-nosound", "-windowed", "-nomessagebox", "-width", size[0], "-height", size[1], *before,
             "+exec", "review.cfg"], out, 900)
    missing = [name for name, _ in shots if not (made / f"{name}.png").is_file()]
    if p.problems() or missing:
        raise InfraError(f"{program}: {'; '.join(p.problems()) or 'missing pictures: ' + ', '.join(missing[:5])} "
                         f"(log {out})")
    return made


def map_pictures(build: Path, work: Path, name: str, views: Sequence[tuple[str, Sequence[float], float, float]],
                 keep: bool) -> Path:
    """(picture, eye, pitch, yaw) of a map without HUD and hands, 1280 x 720; the clock stands still."""
    return screenshots("spellstrike", build, work, (1280, 720), [
        "sv_cheats 1", f"map {name}", "r_fixed_time 0.05", "cl_drawhud 0", "wait 5"], [
        (shot, [f"setviewpos {eye[0]} {eye[1]} {eye[2]} {pitch:g} {yaw:g}", "wait 2"])
        for shot, eye, pitch, yaw in views],
                       keep=keep)


def recording(build: Path, work: Path, item: str, seconds: float, presses: Sequence[tuple[float, float, str]],
              target_y: float = TARGET_Y, pitch: float = 0.0) -> Path:
    """Frames of a player who uses `item`: presses are (from, to, attack or attack2) in seconds."""
    frames = round(seconds * 64 / TICKS_PER_FRAME)
    keys: dict[int, list[str]] = {}
    for start, end, button in presses:
        first = round(start * 64 / TICKS_PER_FRAME)
        last = max(first + 1, round(end * 64 / TICKS_PER_FRAME))
        keys.setdefault(first, []).append(f"+{button}")
        keys.setdefault(last, []).append(f"-{button}")
    # `step` holds the world and runs one tick in each following frame; the last of them is the picture.
    shots = [(f"f{i:03}", [*keys.get(i, []), f"step {TICKS_PER_FRAME}", f"wait {TICKS_PER_FRAME - 1}"])
             for i in range(frames)]
    setup = ["bot_add target idle", "wait 5", f"setpos {STUDIO_X} {target_y} {STAND} target", "setang 0 270 0 target",
             "god target", f"give {item}", f"setpos {STUDIO_X} {STUDIO_Y} {STAND}", f"setang {pitch:g} 90 0",
             f"wait {WARM_UP}", "step 1", "wait 2"]
    shots[0] = (shots[0][0], [*setup, *shots[0][1]])
    return screenshots("spellstrike", build, work, RECORD_SIZE, [
        "sv_cheats 1", f"map {STUDIO}", "cl_drawhud 0", "wait 5"], shots, settle=1)


def idle_picture(build: Path, work: Path, item: str, keep: bool) -> Path:
    """What a player who stands still and holds `item` sees, 1920 x 1080 without HUD. The world runs tick by tick from
    the moment the item is given, so every item is seen at the same time: 2 s, long after it is drawn (0.5 s)."""
    ticks = 128
    made = screenshots("spellstrike", build, work, (1920, 1080), [
        "sv_cheats 1", f"map {STUDIO}", "cl_drawhud 0", "wait 5"], [
        (item, [f"setpos {STUDIO_X} {STUDIO_Y} {STAND}", "setang 0 90 0", f"give {item}", f"step {ticks}",
                f"wait {ticks - 1}"])], keep=keep)
    return made / f"{item}.png"


def encode(frames: Path, video: Path) -> None:
    if not shutil.which("ffmpeg"):
        raise InfraError("ffmpeg is needed for the recordings (apt install ffmpeg)")
    video.parent.mkdir(parents=True, exist_ok=True)
    # A key frame every 8 frames, so that the page can step and scrub.
    p = subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-framerate", str(64 // TICKS_PER_FRAME), "-i",
                        str(frames / "f%03d.png"), "-c:v", "libx264", "-preset", "slow", "-crf", "24", "-g", "8",
                        "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(video)], capture_output=True, text=True)
    if p.returncode != 0:
        raise InfraError(f"ffmpeg: {p.stderr[-500:]}")


def portraits(build: Path, work: Path, models: Sequence[tuple[str, str, Sequence[float], Sequence[float]]]) -> Path:
    """(picture, model, mask colour, rim colour) of characters, from the chest up, in the studio's light."""
    def look(distance: float, height: float) -> str:
        return f"setpos {STUDIO_X} {TARGET_Y - distance} {height}"

    cells: list[Shot] = []
    for picture, model, mask, rim in models:
        colours = [f"mv_{kind} {' '.join(f'{v:g}' for v in value) if value else 'none'}" for kind, value in
                   (("team", mask), ("rim", rim))]
        cells.append((picture, ["mv_clear", look(128, 56), "setang 0 90 0", *colours, f"mv_model {model}",
                                "mv_anim idle all", "mv_time 0.5", look(42, 63), "wait 2"]))
    argv_setup: list[Any] = ["sv_cheats 1", "r_fixed_time 1", "mv_hud 0", "mv_fov 40"]
    return screenshots("modelview", build, work, (384, 384), argv_setup, cells)
