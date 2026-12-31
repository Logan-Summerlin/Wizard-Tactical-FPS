# Review pages

Web pages for looking closely at the game's maps, weapons and characters and suggesting edits, without starting the game
or reading code.

| Page | Shows |
|---|---|
| `maps` | a walk through every room of the shipped maps, in screenshots with a plan |
| `weapons` | every weapon with all its animations, in 3D; weapons and utilities recorded in the game |
| `characters` | every character with all its animations, in 3D |
| `idle` | every weapon held at idle, in large screenshots |

## The process

1. **Build** the pages from the current state of the game (below).
2. **Look.** Step through the rooms; play, slow down or stop an animation at the frame you mean.
3. **Write a note** under *Suggest an edit*. It remembers what is on the screen: the room and view, or the weapon or
   character, the animation and the frame. On a map, click the picture first to pin the note to a spot.
4. **Hand the notes over.** On claude.ai they are saved with the page: ask Claude to read them. Anywhere else they stay in
   your browser: press *Copy all notes* and send the text.
5. **Make the edits** in the source that the page names, never in generated files.
6. **Build again**, check the result and press *Mark done*.

The pages are snapshots: they do not change with the game until they are built again.

## Building

The game and its content have to be built first ([BUILDING.md](../../BUILDING.md)). The weapons also need `ffmpeg`, and
without a display `xvfb-run` is used.

```bash
python3 tools/review/build.py                        # all pages, about 15 minutes on four cores
python3 tools/review/build.py idle                   # one page
python3 tools/review/build.py maps --maps emberforge # one map
python3 -m http.server -d build/review               # then open http://localhost:8000/maps/
```

Open the pages through the server, not as files, and with internet access: the 3D viewer comes from a CDN. New rooms,
items, characters and animations appear by themselves. `--keep` reuses the last pictures and recordings; it is for work
on the pages themselves, because it does not notice that the game has changed.

How the pages are made, what they leave out and the format of the notes: [docs/review.md](../../docs/review.md).
