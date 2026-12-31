# Review pages

Four web pages to look at the game's maps, weapons and characters closely and to write down what should change. They
show what is in the repository; build them again after a change.

```bash
python3 tools/review/build.py                        # all of them, into build/review
python3 tools/review/build.py maps --maps emberforge
python3 -m http.server -d build/review               # http://localhost:8000/maps/, /weapons/, /characters/, /idle/
```

They need a build with its content, a display or `xvfb-run`, numpy, Pillow, for the weapons `ffmpeg`, and in the browser
the internet (three.js and the font come from a CDN). On four cores the characters take seconds, the maps and the
idle pictures two or three minutes each, the weapons about ten.

| Page | Shows |
|---|---|
| `maps` | a walk through every room of the shipped maps, in screenshots of the game at eye level, with a plan |
| `weapons` | weapons with every clip, in first person, in a character's hand and alone; also utilities; all recorded in the game |
| `characters` | every character with every clip, holding any item |
| `idle` | every weapon as a player sees it who stands still, in large screenshots of the game |

## How they are made

* **Maps** (`tools/review/tour.py`): the rooms are the air boxes of the layout. In each, the script picks the fewest
  views that show its floor and walls, by lines of sight in the compiled BSP. The walk starts at the Covenant's spawn and
  goes on to the nearest room not yet seen.
* **Models** (`tools/review/web/viewer.js`): the pages load the `.glb` and textures of `content/` and draw them with a
  copy of the cel shader of `shaders/model.glsl`, in the light `modelview` uses. **When that shader or its numbers in
  `engine/render/model.cpp` change, change the copy too**; `test_review.py` compares the numbers.
* **Recordings** (`tools/review/capture.py`): the client runs two ticks per picture in the Wardens' solar of Ashford
  Keep, with an idle bot as the target.
* **Idle pictures** come from the same place, without the bot, 2 s after the item is given: each at the same moment.
* What there is to see comes from the definitions, the `.gqc` scripts and the docstrings of the generators
  (`tools/review/catalogue.py`). A new item, character, clip or room appears by itself.

What the pages do not show: the bob and sway of the first-person model, the blending from one clip to the next, and
sound. In the game a cast moves only the upper body over the running legs; the page plays the clip on the whole body.

## Notes

A note says what was on the screen when it was written. Where the page is a claude.ai artifact with the `db` capability,
notes are documents of the collection `notes`; elsewhere they stay in the browser and *Copy all notes* gives them as
text.

| Key | Meaning |
|---|---|
| `page` | `maps`, `weapons`, `characters` or `idle` |
| `target` | `<map>/<room>-<view>`, or `<item or character>/<view>/<clip>`, on `idle` the item alone; names as in the source |
| `label`, `text`, `status`, `at` | the target in words, the suggestion, `open` or `done`, when |
| `context` of a map | `eye`, `pitch`, `yaw` as for `setviewpos`; `pin`: the spot, shares of width and height from the top left |
| `context` of a model | `view`, `clip`, `frame` (30 a second; recordings 32), `seconds`, `camera` (units), `held` |

To act on a note, change the source the page names (the layout, the generator module, `items.gdf`), build the content
and the page, and set the note to `done`.
