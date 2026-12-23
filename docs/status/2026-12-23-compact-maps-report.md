# Compact maps, gloves, richer rooms, the spectator view — 2026-12-23

Work on `claude/beautiful-keller-2g71w6` after the lead's playtest of the
pre-alpha. The four requests, in the lead's order: shrink all maps so that
rushing teams meet within 7 to 10 s and the Covenant reaches a site in 12 to
18 s; gloves on all hands; more textures and more beautiful maps; the
spectated player's weapon and the enemies must not vanish. Decision
[D-42](../design/open-decisions.md).

## What was built

| Request | What | Where |
|---|---|---|
| 1. Compact maps | All five maps built anew: about 60% of the old length and width, two rushes see each other after 7 s, meet in 4 or 5 places, and mid ties into both lanes on both sides of the front. No room longer than 1,152 u | [maps-prealpha.md](../design/maps-prealpha.md), `tools/content_gen/mapgen/layouts/` |
| 1. Rules that keep them so | `map_rules` measures the first contact, the engagement areas and what the way through mid costs; new bands for size and times; room sizes in `map_report` | [map-rules.md](../design/map-rules.md) §2, `game/server/map_rules_contact.cpp` |
| 1. Bots at the new pace | The Covenant's execute times were made for the old distances: it stood at its staging points for up to 20 s. They follow the map now, with more rushes | [bots.md](../design/bots.md) §4, `game/server/bot_director.cpp` |
| 2. Gloves | Ten characters, the blockout and the mages; all seventeen first-person items share a padded glove with a flared gauntlet in the item's colours. The validator refuses skin tones on a glove | `tools/content_gen/assets/characters/glove.py`, `viewmodels/glove.py` |
| 3. Textures and beauty | 85 new textures; walls with a base course and a frieze, laid floors, coffered ceilings; statues, fountains, chandeliers, trees, tapestries; 71 to 84 textures a map (20 to 32 before) | `tools/content_gen/mapgen/prefabs/decor.py`, `dressing.py`, [mapgen README](../../tools/content_gen/mapgen/README.md) |
| 3. Fire and light | The game draws a map's glows and flames: until now every torch was a dark prop in the game and only burnt in the model viewer. Lava glows at full brightness | `game/client/cl_map_fx.cpp`, [client.md](../design/client.md) §4 |
| 4. Spectating | The server sends a dead player what the living teammates can see (it followed the body), and the view shows the spectated player's item | `game/server/sv_net.cpp`, `game/client/cl_viewed.cpp` |

Faults found on the way and fixed, each with a test or a check:

* **Map memory.** The converter wrote a visibility row per BSP leaf, though
  the leafs that detail brushes cut out of one space all see the same. The
  detailed maps went to 63–84 MB of the 48 MB map budget. Leafs that see the
  same share a cluster now: 14–24 MB a map, files 26–50% smaller, and what
  every leaf sees is unchanged ([grimc.md](../design/grimc.md) §3.4).
* **Bots with a channelled item.** A bot whose trigger was down when it drew
  the Chain Lightning Tome held it without casting, for up to six seconds.
* **Spawns that look at a wall.** The compact maps' spawn rooms open to the
  sides, and every player started with a wall in view. Each spawn point looks
  at its nearest way out now, and `map_report` fails one that does not.
* **HUD.** The seed carrier's hint ran into the list of items.

## The maps as built

Rule values from `map_rules` on the compiled maps; round shares from 24
Normal bot matches a map (2,655 rounds; no bot got stuck, no round stood
still).

| Map | Envelope (u) | Covenant to A / B (s) | Wardens to A / B (s) | Rotation (s) | Mid lead (s) | First contact (s); areas | Longest sightline (u) | Mean luxel | Textures | Covenant round share |
|---|---|---|---|---|---|---|---|---|---|---|
| `ashford_keep` | 3,384 × 3,272 | 13.0 / 12.4 | 7.9 / 7.5 | 11.9 | 0.3 | 7.1; 4 | 2,250 (one lane over 2,200) | 110.8 | 84 | 56.5% of 503 rounds (A 51.4%, B 60.1%) |
| `mirewood_abbey` | 3,176 × 3,096 | 14.7 / 13.3 | 5.7 / 7.2 | 10.8 | 1.7 | 7.3; 5 | 2,375 (one lane) | 111.4 | 75 | 53.7% of 510 rounds (A 48.6%, B 58.6%) |
| `velthar_spire` | 3,240 × 3,080 | 12.6 / 14.0 | 8.0 / 7.9 | 12.5 | 0.3 | 7.1; 4 | 2,188 | 91.4 | 72 | 44.8% of 581 rounds (A 46.6%, B 42.6%) |
| `emberforge` | 3,424 × 3,296 | 13.4 / 13.9 | 6.8 / 7.8 | 11.0 | 1.7 | 7.1; 5 | 2,408 (one lane) | 89.4 | 71 | 51.7% of 538 rounds (A 45.0%, B 60.2%) |
| `frostmere_harbor` | 3,304 × 3,240 | 13.5 / 14.5 | 7.6 / 7.9 | 12.2 | 0.9 | 7.4; 4 | 2,181 | 118.3 | 82 | 55.8% of 523 rounds (A 58.9%, B 52.1%) |

Before: 5,500–5,900 u long, 25–27 s to a site, 3.4–4.6 s of Warden lead at
mid, 20–32 textures.

## Tools for map work

Asked for by the lead during the work; each is in `tools/ci/map_report.py`
or `grimc`:

| Tool | What it does |
|---|---|
| Reuse of unchanged compile steps | A second report in the same `--out` compiles only what changed ([grimc.md](../design/grimc.md) §2.1): on Ashford Keep a full report takes 83 s, after moving a spawn 6.5 s, after changing a light 78 s
on this machine (the lighting is most of a compile). `build_content.py` uses it too: a new `grimc`
converts the maps again without compiling them |
| Pacing picture | `pace.png`: every room in the colour of the team that is there first, the front in white, each engagement area with the time of the first sight |
| Bot matches | `--bots N` plays matches on the fresh compile: stuck bots and standing rounds fail, lopsided sites warn |
| Clear compile errors | A light in a wall, too many light styles, a leak, a sliver, a lightmap mismatch: named with the brush, its texture, bounds and line, and the fix. A light in a wall is found before the compile, not at its end |

## Verified

On this machine, on the final tree:

* GCC 13 and Clang 18: 0 warnings; 54/54 ctests, the map rules of all five
  maps on the compiled maps among them.
* ASan + UBSan: 54/54, no report.
* Replay goldens 17/17 and both content demos; none changed. Render cases
  59/59 without a new reference; the gloves' six references were updated with
  their commit.
* `mem_check.py` with ten players on each map: peak RSS 285–333 MB of 640,
  tracked 154–188 MB of 480, every category inside its budget. Map data has
  64 MB instead of 48 ([D-43](../design/open-decisions.md)): Mirewood Abbey
  needs 57, because a client with a listen server holds the map twice.
* Bots: the table above; no stuck bot and no standing round in 120 matches of
  the final maps and 40 more after the spawn points were turned (47–57% for the Covenant on every map).
* The asset validator (232,914 checks), `dev.py validate`'s steps, the tool
  tests, the map kit's self test.
* Looked at in the running game: each map from its spawn in a live match with
  bots, about 60 eye-level views of each map, all gloves in the model viewer.

## Not done, open

* **No person has played the new maps.** The bands are the lead's, measured
  on the navmesh at running speed; whether they feel right is the next
  playtest's question.
* **Bots do not use scopes.** Two bots with Void Lances can miss each other
  at long range until both are out of charges; in one of 537 rounds on
  Ashford Keep nobody moved for 30 s because of it.
* **P25** (one wall seals at most one entrance of a site) is not met on the
  compact maps: every doorway is under 256 u wide, so one wall can seal any
  one of them. Each site keeps at least two other ways in.
* **Skill routes** are checked against the movement metrics by numbers; none
  was timed by a player.
* **Frame time** is only known on this machine's software renderer. The maps
  draw more than before; the hardware lab has to say whether 60 FPS holds.
