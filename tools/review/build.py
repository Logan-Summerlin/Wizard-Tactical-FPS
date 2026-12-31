#!/usr/bin/env python3
"""Builds the review pages: web pages on which the maps, weapons and characters can be looked at closely and notes on
them can be written (docs/review.md).

  maps        a walk through every room of the shipped maps in screenshots of the game, with a plan
  weapons     every weapon and utility: first person, in a character's hand, alone, and recorded in the game
  characters  every character with all clips
  idle        every weapon as a player sees it who stands still, in large screenshots of the game

  python3 tools/review/build.py                     # all of them into build/review/<page>
  python3 tools/review/build.py maps --maps emberforge
  python3 -m http.server -d build/review            # then open http://localhost:8000/maps/

Needs a build with its content, a display or xvfb-run, numpy and Pillow, and ffmpeg for the weapons.
"""
from __future__ import annotations

import argparse
import base64
import json
import shutil
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import Any, Iterable

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tools" / "ci"), str(ROOT / "tools" / "content_gen"), str(Path(__file__).resolve().parent)]

import numpy as np  # noqa: E402  (paths set up above)
from PIL import Image  # noqa: E402

import capture  # noqa: E402
import catalogue  # noqa: E402
import tour  # noqa: E402
from common import InfraError, main_status, map_list  # noqa: E402
from map_report import Bsp, load_source  # noqa: E402

WEB = Path(__file__).resolve().parent / "web"
PITCH = 4                   # degrees down: where a player's eyes rest
THUMB = 96
# What the layouts abbreviate in the names of their rooms.
SHORT = {"n": "north", "s": "south", "e": "east", "w": "west", "ne": "north-east", "sw": "south-west",
         "se": "south-east", "nw": "north-west", "m": "middle", "dn": "down", "lo": "lower part",
         "hi": "upper part", "a": "A", "b": "B", "uc": "undercroft", "sq": "square", "fh": "fish house",
         "sm": "sailmaker", "f": "foundry", "gal": "gallery", "vest": "vestibule", "land": "landing"}
ROWS = 8                    # pictures of a map in one file
PAGES = {
    "maps": ("maps.html", "Map walkthrough", "", "A walk through every room of a game's maps in screenshots, with a "
             "plan that shows where each was taken. Step from view to view, click a picture to pin a note, and keep a "
             "list of suggested edits. Also known as a level review or map tour."),
    "weapons": ("models.html", "Weapon viewer", "Every weapon and utility, with all animations.",
                "A 3D viewer of a game's weapons: play, slow down and step through every animation in first person, in "
                "a character's hand and recorded in the game, and write notes on what should change. Also known as an "
                "armoury or weapon gallery."),
    "characters": ("models.html", "Character viewer", "Every character, with all animations.",
                   "A 3D viewer of a game's characters: turn each one round, play, slow down and step through every "
                   "animation, change what they hold, and write notes on what should change. Also known as a character "
                   "gallery or model viewer."),
    "idle": ("idle.html", "Weapons at idle", "Every weapon as a player holds it, in screenshots of the game.",
             "Large screenshots of every weapon of a game, held at idle in first person. Click one to enlarge it and "
             "write a note on what should change. Also known as a weapon gallery or viewmodel sheet."),
}
SCRIPTS = {"maps": ("maps.js", "notes.js"), "idle": ("idle.js", "notes.js")}        # the others: the 3D viewer


def write_page(page: str, out: Path, data: dict[str, Any]) -> None:
    template, title, intro, search = PAGES[page]
    html = (WEB / template).read_text(encoding="utf-8")
    for mark, text in (("@TITLE@", title), ("@INTRO@", intro), ("@SEARCH@", search)):
        html = html.replace(mark, text)
    (out / "index.html").write_text(html, encoding="utf-8")
    for name in ("style.css", *SCRIPTS.get(page, ("models.js", "viewer.js", "notes.js"))):
        shutil.copyfile(WEB / name, out / name)
    (out / "data.json").write_text(json.dumps(data, indent=1) + "\n", encoding="utf-8")


def save_picture(source: Path, target: Path, size: tuple[int, int], crop: Any = None) -> None:
    target.parent.mkdir(parents=True, exist_ok=True)
    with Image.open(source) as im:
        im.convert("RGB").resize(size, Image.Resampling.LANCZOS, crop).save(target, quality=82, method=4)


def spoken(name: str, rooms: Iterable[str]) -> str:
    """A room's name in a layout as words: hatch_stair -> Hatch stair, cel_e -> Cellar east. A part that begins the name
    of another room stands for it."""
    def whole(part: str) -> str:
        longer = [r for r in rooms if r.startswith(part) and "_" not in r]
        return SHORT.get(part, part) if part in rooms or len(part) < 2 or not longer else min(longer, key=len)

    words = " ".join(whole(part) for part in name.split("_"))
    return words[0].upper() + words[1:]


def map_data(src: Any, stops: list[tour.Stop], about: str) -> dict[str, Any]:
    """A map's part of data.json (web/maps.js)."""
    boxes = {a.name: a for a in src.air}
    middle = {t: [(a + b) / 2 for a, b in zip(*src.sites()[t[-1]])] if t.startswith("Nexus") else
              [(a + b) / 2 for a, b in zip(boxes[s.room].mins, boxes[s.room].maxs)] for s in stops for t in s.tags}
    names = {s.room for s in stops}
    drawn = [a for a in src.air if a.name in names or not tour.is_overhead(a, src.air)]
    return {
        "id": src.name, "title": src.ents["worldspawn"][0].keys.get("message", src.name), "about": about,
        "source": f"tools/content_gen/mapgen/layouts/{src.name}.py",
        "air": [{"id": a.name, "x": a.mins[0], "y": a.mins[1], "w": a.maxs[0] - a.mins[0], "h": a.maxs[1] - a.mins[1],
                 "z": a.mins[2]} for a in drawn],
        "marks": [{"text": t[-1] if t.startswith("Nexus") else t.split()[0], "x": p[0], "y": p[1]}
                  for t, p in middle.items()],
        "rooms": [{"id": s.room, "name": spoken(s.room, names), "tags": s.tags, "floor": boxes[s.room].mins[2],
                   "size": [boxes[s.room].maxs[k] - boxes[s.room].mins[k] for k in range(3)]} for s in stops],
        "shots": [{"id": f"{src.name}/{s.room}-{i + 1}", "room": s.room, "eye": eye, "pitch": PITCH, "yaw": yaw,
                   "name": f"{s.room}-{i + 1}"} for s in stops for i, (eye, yaw) in enumerate(s.views)],
    }


def stack_pictures(shots: list[dict[str, Any]], made: Path, out: Path, name: str) -> None:
    """Puts the pictures of a map below each other, ROWS in a file, and tells each shot where it is."""
    for n in range(0, len(shots), ROWS):
        group = shots[n:n + ROWS]
        pictures = [Image.open(made / f"{s.pop('name')}.png").convert("RGB") for s in group]
        strip = Image.new("RGB", (pictures[0].width, pictures[0].height * len(group)))
        for row, (shot, picture) in enumerate(zip(group, pictures)):
            strip.paste(picture, (0, row * picture.height))
            shot.update(picture=f"pictures/{name}-{n // ROWS + 1}.webp", row=row, rows=len(group))
        (out / "pictures").mkdir(exist_ok=True)
        strip.save(out / group[0]["picture"], quality=82, method=4)


def build_map(src: Any, a: argparse.Namespace, out: Path) -> dict[str, Any]:
    name = src.name
    bsp = a.build / "content_work" / "maps" / name / name / f"{name}.bsp"
    if not bsp.is_file():
        raise InfraError(f"{bsp} is missing (tools/build_content.py --only maps --force)")
    data = map_data(src, tour.tour(src, Bsp(bsp)), catalogue.about(f"../mapgen/layouts/{name}.py")[0])
    made = capture.map_pictures(a.build, a.out / "work" / name, name, [
        (s["name"], s["eye"], s["pitch"], s["yaw"]) for s in data["shots"]], a.keep)
    stack_pictures(data["shots"], made, out, name)
    print(f"  {name}: {len(data['rooms'])} rooms, {len(data['shots'])} pictures", flush=True)
    return data


def build_maps(a: argparse.Namespace, out: Path) -> dict[str, Any]:
    shutil.rmtree(out / "pictures", ignore_errors=True)
    sources = [load_source(n) for n in map_list(a.maps, [a.build / "base"])]
    with ThreadPoolExecutor(a.jobs) as pool:
        return {"page": "maps", "maps": list(pool.map(lambda src: build_map(src, a, out), sources))}


def write_models(data: dict[str, Any], out: Path) -> None:
    shutil.rmtree(out / "models", ignore_errors=True)
    (out / "models").mkdir(parents=True)
    for source in catalogue.models_of(data):
        (out / "models" / source.name).write_bytes(catalogue.pack_model(source))


def add_thumbs(data: dict[str, Any], thumbs: Path) -> None:
    for e in (e for g in data["groups"] for e in g["entries"]):
        e["thumb"] = "data:image/webp;base64," + base64.b64encode((thumbs / f"{e['id']}.webp").read_bytes()).decode()


def telling_frame(frames: Path) -> Path:
    """The frame of a utility's recording that shows most of its effect, without being washed out by a flash."""
    def small(path: Path) -> Any:
        with Image.open(path) as im:
            return np.asarray(im.convert("L").resize((48, 27)), dtype=float)

    paths = sorted(frames.glob("f*.png"))
    first = small(paths[0])[:, :32]         # without the hand

    def change(path: Path) -> float:
        now = small(path)[:, :32]
        return float(np.abs(now - first).mean()) if now.mean() < 190 else 0.0

    return max(paths[1::4], key=change)


def record(job: tuple[str, dict[str, Any]], a: argparse.Namespace, out: Path, thumbs: Path) -> None:
    name, r = job
    video, thumb = out / "clips" / f"{name}_{r['name']}.mp4", thumbs / f"{name}.webp"
    if a.keep and video.is_file() and thumb.is_file():
        return
    options = {k: r[k] for k in ("target_y", "pitch") if k in r}
    work = a.out / "work" / f"{name}_{r['name']}"
    frames = capture.recording(a.build, work, name, r["seconds"], r["presses"], **options)
    capture.encode(frames, video)
    if r["name"] == "cast":         # the hand and what it holds; of a utility, what it does
        utility = r["label"] == "Use"
        frame = telling_frame(frames) if utility else frames / "f000.png"
        crop = (210, 0, 750, 540) if utility else (500, 80, 960, 540)
        save_picture(frame, thumb, (THUMB, THUMB), crop)
    shutil.rmtree(work)
    print(f"  {name}: {r['label'].lower()}", flush=True)


def build_weapons(a: argparse.Namespace, out: Path) -> dict[str, Any]:
    data = catalogue.weapons()
    write_models(data, out)
    items = catalogue.definitions("items.gdf", "item")
    jobs = [(e["id"], r) for g in data["groups"] for e in g["entries"] for r in catalogue.recordings(items[e["id"]])]
    with ThreadPoolExecutor(a.jobs) as pool:
        list(pool.map(lambda job: record(job, a, out, a.out / "work" / "thumbs"), jobs))
    add_thumbs(data, a.out / "work" / "thumbs")
    return data


def build_characters(a: argparse.Namespace, out: Path) -> dict[str, Any]:
    data = catalogue.characters()
    write_models(data, out)
    entries = [e for g in data["groups"] for e in g["entries"]]
    teams = {**data["teams"], None: {"mask": [], "rim": []}}
    looks = [teams[e["views"][0]["team"]] for e in entries]
    made = capture.portraits(a.build, a.out / "work" / "portraits", [
        (e["id"], f"characters/{e['id']}", look["mask"], look["rim"]) for e, look in zip(entries, looks)])
    for e in entries:
        save_picture(made / f"{e['id']}.png", a.out / "work" / "thumbs" / f"{e['id']}.webp", (THUMB, THUMB))
    add_thumbs(data, a.out / "work" / "thumbs")
    print(f"  {len(entries)} characters")
    return data


def build_idle(a: argparse.Namespace, out: Path) -> dict[str, Any]:
    data = catalogue.idle(catalogue.weapons())
    entries = [e for g in data["groups"] for e in g["entries"]]

    def take(entry: dict[str, Any]) -> None:
        made = capture.idle_picture(a.build, a.out / "work" / f"{entry['id']}_idle", entry["id"], a.keep)
        save_picture(made, out / entry["picture"], (1920, 1080))

    with ThreadPoolExecutor(a.jobs) as pool:
        list(pool.map(take, entries))
    print(f"  {len(entries)} weapons")
    return data


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("pages", nargs="*", choices=[[], *PAGES], help="(default: all)")
    ap.add_argument("--build", type=Path, default=ROOT / "build" / "linux-gcc")
    ap.add_argument("--out", type=Path, default=ROOT / "build" / "review")
    ap.add_argument("--maps", default="shipped", help="comma-separated maps (default: %(default)s)")
    ap.add_argument("-j", "--jobs", type=int, default=4, help="programs that run at the same time")
    ap.add_argument("--keep", action="store_true",
                    help="use the pictures and recordings of the last time; for work on the pages")
    a = ap.parse_args()
    a.build, a.out = a.build.resolve(), a.out.resolve()
    builders = {"maps": build_maps, "weapons": build_weapons, "characters": build_characters,
                "idle": build_idle}
    for page in a.pages or PAGES:
        out = a.out / page
        out.mkdir(parents=True, exist_ok=True)
        print(f"{page}:", flush=True)
        write_page(page, out, builders[page](a, out))
        print(f"  wrote {out}")
    return 0


if __name__ == "__main__":
    main_status(main)
