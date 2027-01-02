# Client: menus, HUD, sound, demos

`game/client` turns the replicated state into picture and sound and runs the listen server. Drawing itself is in
[rendering.md](rendering.md), prediction in [netcode.md](netcode.md).

## 1. Start-up and menus

A command line without `+commands` opens the main menu; the first such start also runs `firstrun.cfg`. Scripted starts
get neither, so tests behave the same everywhere. Settings are written to `config.cfg` on exit and when leaving the
settings.

Menus are lists of rows built every frame from the cvars and key binds (`cl_menu.h`), so they always show what the game
uses, and every change goes through a console command or `cvar_set`. They use the HUD's 640 × 360 canvas; there is no UI
library. While a menu is open the local game is paused; on a remote server it goes on. The map picker offers the maps of
`content/defs/maps.gdf` that are built.

`connect <host[:port]> [password]` joins a server; `disconnect`, `reconnect` and `jointeam` do what they say. While
connected, replicated cvars such as `sv_cheats` cannot be changed locally.

## 2. Presentation

* Live play and demos build the same `ClientFrame`, so they look the same. Per-entity state lives in fixed tables by
  entity number and is dropped when the entity's handle changes.
* A dead player watches a living teammate in first person, with their hands, spell and crosshair (`cl_viewed.h`).
* **Characters.** Each team has five; a player shows number `slot % 5` of their team (`cl_roster.cpp`), or anyone of
  the ten without a team, so nothing has to be sent. The choice changes nothing but looks: every character shares one
  skeleton, one set of clips and one hit box table.
* **Animation** (`cl_character_anim.h`) is a base layer for the whole body and an upper-body layer from `spine` up for
  casts, recharges and flinches, then a bend of the spine toward the view pitch. There are clips for four directions;
  between them the hips and legs turn to the way the character really goes. From one gait to the next the step goes on.
* **Held item.** Every item has its own model in a character's hand and on the ground (`models/world/w_<item>`).
  `held.gdf` gives it a focus class, which selects the cast clip and the sound of drawing it.
* **First person.** `cl_viewmodel_anim.h` picks the clip of the item's own model. On top of it the item bobs with the
  steps, trails a turning view, leans into a strafe and dips on a landing (`cl_viewmodel_motion.h`; `cl_bob`,
  `cl_viewmodel_sway`).
* **Minions and dummies** are drawn as characters: a minion with the model its entry in `items.gdf` names, a training
  dummy as `straw_dummy`.
* **Channels** have one start and one stop event; in between the client draws the stream or beam from the replicated
  state.
* **Team colours** are defined once, in `cl_team_colors.h`: crimson for the Covenant, sky blue for the Wardens. The HUD
  uses lighter variants that stay readable on dark panels.

## 3. Sound

`sounds.gdf` declares every sound (`file volume loop audible class priority`); `audible` is the radius in units and 0
means 2D. All sounds are loaded at start-up (48 MB budget) and `sound_play` never loads a file. The mixer has 48 voices;
when they run out it replaces the lowest class and priority first, then the quietest. Objective sounds are never
replaced. Sounds behind walls are muffled (`snd_occlusion`), and the game is silent while its window is not in focus
(`snd_mute_unfocused`). Without an audio device the game runs silent.

**Ambient loops** (`ambient_generic`) come from the map's own text, not from the server (`cl_ambient.cpp`): the client
plays those in reach, with the volume and radius the mapper set, and starts one again whose voice was taken. Only a loop
that the map can switch is replicated.

**Footsteps** come from the surface of the floor (`surfaces.gdf`); walking is silent. **Voice lines**: 16 per character,
with captions, defined in `voices.gdf`; team lines are heard by the team only, and one speaker says one line at a time.
The current voices are generated placeholders; a recording replaces the file of the same name
([content.md](content.md)).

## 4. Demos

`record <name>` restarts the map and records every input of the world; `stop` writes `demos/<name>.gdem` to the user
directory. A demo is replayed by simulating it again, never from stored states:

| Command | Use |
|---|---|
| `playdemo <name>`, `stopdemo` | watch a demo; on the dedicated server, verify it |
| `demo_verify <name>` | simulate it and compare every tick |
| `timedemo <name>` | one tick per frame as fast as possible; writes `benchmarks/timedemo_<name>.json` and quits when given on the command line |
| `demo_bot <map> <route> <seconds> <name>` | record a route bot without a display |
| `demo_jump <s>`, `demo_jump +<s>`, `demo_jump -<s>` | go to a time of the running demo, or that far on or back; back simulates again from the start, about 100 times faster than it plays |
| `demo_watch <name or number>` | watch through the eyes of this player; at the start it is the first human |
| `pause`, `step [ticks]`, `timescale <x>` | hold the world, run single ticks, slow it down; also in a local game with `sv_cheats 1` |

`sv_autorecord N` records every match by itself and keeps the last N as `demos/auto_<date>_<map>.gdem`; a recording is
on the disk up to the last second, also after a crash. A `map_restart` starts a new one. It holds a hash of the world
for one tick in a second, `record` for every tick: `demo_verify` finds any difference in either, to the second or to the
tick.

A demo needs the same map data and definitions it was recorded with. It names its map by a hash of what the simulation
reads, so it also plays on a map that was compiled again with other light.

## 5. Live reload

With `-dev` the client watches the content it loaded and reloads what changes while the game runs: textures, sprites
(`sprites.gdf`), effects (`fx.gdf`), materials (`materials.gdf`), held items (`held.gdf`), sounds (`sounds.gdf` and the
sound files). Keep `python3 tools/build_content.py --bin ... --watch` running beside it, and a saved file shows up
within seconds. Items and rules reload with `reload_defs`, a map with `map`. Models and shaders need a restart.

## 6. Useful commands

| Command | Use |
|---|---|
| `sv_cheats 1`, then `noclip`, `god`, `give <item>`, `setpos`, `setang` | move and equip yourself |
| `freecam 1`, `setviewpos x y z pitch yaw`, `getpos` | look around without a player |
| `cl_showfps 1`, `cl_showspeed 1`, `r_speeds 1`, `net_graph 1..3`, `mem_report` | measure |
| `benchmark_world`, `-benchmap <map> -benchseconds N` | fly the benchmark path and write a report |
| `cl_debug "<views>"` | draw what the game thinks, in a local game or a demo (needs `sv_cheats 1`): `hitboxes`, `lagcomp` (the boxes a cast was judged by), `shots`, `triggers`, `navmesh`, `bots` (goal and path), `entity` (what is under the crosshair) |
| `screenshot [name]`, `status`, `version`, `cvarlist <text>`, `cmdlist <text>` | |
| `ent_list [text]`, `ent_fire <targetname>`, `map_rules`, `map_pace` | inspect a map |

Launch options: `-dev`, `-basedir`, `-game`, `-userdir <dir>`, `-width N -height N -windowed`, `-nosound`,
`-gfxdebug -gfxstrict` (graphics validation; exit code 3 when it found errors).
