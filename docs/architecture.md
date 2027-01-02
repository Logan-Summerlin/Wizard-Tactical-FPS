# Architecture

The repository holds one engine, **Grimoire** (`engine/`, namespace `grim`), and one game on it, **SPELLSTRIKE**
(`game/`, `apps/`, `content/`, namespace `game`). `examples/sandbox/` is a second, tiny game that proves the engine
works without the first. This document says which part may use which, how a frame and a tick run, and the rules the
design depends on. How to write the code itself is in the [coding guide](coding-guide.md).

## 1. Modules

| Directory | What it does | May include (besides `engine/core` and `engine/formats`) |
|---|---|---|
| `engine/formats` | on-disk structs shared by tools and runtime: `gbsp.h` maps, `gtex.h` textures, `gmdl.h` models, `gpk.h` packs (headers only) | nothing |
| `engine/core` | memory, containers, math, log, cvars, commands, console model, GDF parser, bitstreams, RNG, time, project manifest, entity schema | – |
| `engine/fs` | virtual file system, packs, user directory | – |
| `engine/bsp` | `.gbsp` loading and validation, leaf and PVS queries, entity text, light grid; a map shared by server and client (`SharedBspMap`) | (`fs` allowed, unused) |
| `engine/collision` | box and ray traces against brushes, contents, movers, hit boxes | (`bsp` allowed, unused: the game hands it the map's lumps) |
| `engine/anim` | `.gmdl` skeletons: sampling, blending, attachments | `fs` |
| `engine/nav` | navmesh loading and path queries (Detour inside) | – |
| `engine/net` | transports (loopback, GameNetworkingSockets, ENet), connection, clock sync, simulated lag and loss | – |
| `engine/platform` | SDL3: window, GL context or D3D11 device, input, paths | – |
| `engine/render` | sokol_gfx: world, models, effects, 2D, fonts, console overlay | `fs bsp collision anim platform` |
| `engine/audio` | miniaudio device, mixer, 3D sound, streams | `fs` |
| `game/shared` | the simulation both sides run: movement, spells, damage math, entity state, protocol, Sunder rules | `fs bsp collision anim` |
| `game/server` | the authoritative world: tick, entities, spells, rounds, bots, minions, snapshots, demos | `game/shared`, non-graphical engine modules |
| `game/client_net` | the client's netcode without graphics: prediction, interpolation, headless clients | `game/shared`, `engine/net`, never `game/server` |
| `game/client` | presentation, HUD, menus, demo playback, the listen server | everything above |
| `apps/` | `spellstrike` (client), `spellstrike_ds` (dedicated server), `spike_netsim` (network load test), `modelview` (model and effect viewer; no game code) | |
| `tools/` | `grimc` maps, `texc` textures, `modelc` models, `pakc` packs, `defc` definitions; Python scripts for content, checks and packaging | non-graphical engine modules |
| `examples/` | other projects | `core fs bsp collision` only |

`tools/ci/check_arch.py` enforces this matrix, the owner of each third-party header (SDL only in `engine/platform`,
sokol only in `engine/render`, miniaudio only in `engine/audio`, the network libraries only in `engine/net`, Detour only
in `engine/nav`) and the constructs banned from runtime code and from the simulation. Every rule carries its reason. A
new module directory needs an entry in its `MODULES` table; an exception to a rule goes into the rule with its reason.

**Build conventions.** Each module directory is one static library made by `grim_add_module` (`cmake/GrimModule.cmake`).
Sources are globbed, so adding a `.cpp` needs no CMake edit. File name suffixes select code: `_win32` / `_posix` by
platform, `_gl` / `_d3d11` by graphics backend; use them for nothing else. A tool `x` is a library `x_lib` plus a
`main.cpp`, so tests link the library. Third-party targets are named `tp_*` (`third_party/CMakeLists.txt`).

## 2. The boundary between engine and game

* The engine names no game (checked by `check_arch.py`). Window title, application name, user directory and log name
  come from the project's manifest (section 7).
* Game knowledge (spells, teams, rounds, prices, entity classes, HUD) stays in `game/`, `apps/` and `content/`. Test for
  an engine or tool change: would it still make sense, unchanged, in a game with no spells and no rounds?
* Nothing is added before its first use: no module, option, format or library "for later".
* Game-specific limits that a general tool needs (map budgets, spawn classes, the navigation agent) live in
  `content/game.gdf` and `content/defs/entities.gdf`, not in the tool.

## 3. Units and conventions

* 1 unit = 1 inch. **+X forward, +Y left, +Z up.** Yaw 0 looks along +X and grows counter-clockwise; **positive pitch
  looks down**, clamped to ±89°. Light directions in maps use the opposite sign (−90 = straight down).
* A player's `origin` is the centre of the hull: 32 × 32 × 72 standing, 36 tall crouched; eyes 64 and 30 above the feet.
* Matrices are column-major. Depth is −1..1 on GL and 0..1 on D3D11; `RenderView` handles it.
* The simulation runs at 64 Hz (`grim::kTickRate`); 1/64 s is exact in binary, so tick time never drifts. All times in
  the simulation are tick numbers; seconds are converted once, at the edge. Cast times are sub-ticks (tick × 256 +
  fraction).

## 4. The server tick

```text
sv_frame()                                        game/server/sv_main.cpp
  net hook before_tick   receive, queue client commands
  nobody connected for sv_hibernate seconds: stop here (the world stands still)
  bots think             queue UserCmds exactly as clients do
  cvars -> MoveVars / GameRules when changed      (recorded as inputs)
  GameWorld::run_tick()                           game/server/gw_world.cpp
    GameSystem::on_tick_begin -> movers -> dummies -> players in slot order (item switch, pmove, touches, +use,
    on_player_cmd: casting) -> entity thinks -> on_tick_end (projectiles, fields, round rules) -> tick += 1
  ConductMonitor         reads how humans aim; who aims like a program is kicked after the tick ([fair play](fair-play.md))
  net hook after_tick    snapshots from events, entity and player state, as far as each client may know them
```

* **`GameWorld`** simulates one map. Everything that can change it is an input: player commands, `player_action` (buy,
  drop, give), settings, joins and leaves. A demo records those inputs, so any match can be replayed exactly.
* **`GameSystem`** (`game/server/game_system.h`) is the extension point: a table of hooks with an order. Sunder (50),
  spells (100), archetypes and minions are systems; new rules should be too, rather than edits to `gw_*.cpp`.
* **Entities** are referred to by `EntityHandle` (index + generation), never by pointer or raw index across ticks. Index
  0 is the world, 1..32 the player slots. Component pools are dense and lose index order on removal, so a system that
  needs a deterministic order iterates entity indices.
* **Components.** `GAME_COMPONENTS` in `game_world.h` lists every component once; pools, clearing, the state hash and
  the state dump follow from it, so a new component needs a row there and its `hash` and dump functions, or it does not
  compile.
* **Sight.** `GameWorld::path_clear` is the one answer to "is there anything solid between these points": world, movers,
  breakables and conjured walls. Blasts, glyphs, chains and bots ask it.
* **Damage** has one entry point, `GameWorld::apply_damage`; it applies hit group, friendly fire, ward, tagging,
  knockback and death in that order.
* **Events** (`GameEvent`) live for one tick and drive sound, effects and HUD. **Config strings** hold what rarely
  changes (map name, model, sound and effect names, player info, HUD state); register names in `on_map_load`, because
  each later addition costs a reliable update per client.

### What resets when

A field lives exactly as long as its row says. Whoever adds state puts it into the struct of its row, or clears it in
the function named there. A unit test plays the same match again after a `map_restart`, the same map and another map,
and compares the worlds; the smoke test does it with a window.

| Lifetime | State | Cleared by |
|---|---|---|
| a life | movement, health, ward, inventory (survivors of a round get theirs back), cooldowns, drift, statuses, channel | `GameWorld::spawn_player`, then every system's `on_player_spawn` |
| a round | who hurt whom, round kills, purchases, signature charges, dropped items, projectiles, fields, minions, conjured walls, the seed and the Rift; broken map walls stand again, timed gates close | `start_round` in `sv_sunder.cpp` |
| a half | gold (also what leavers left to their team), kits, loss levels | `reset_economy` |
| a match | score, round number, kills, deaths, assists, MVPs | `start_match` |
| a map or `map_restart` | the whole `GameWorld`, spell worlds, bot plans, lag-compensation history, the recording | `GameWorld::unload`, every system's `on_map_unload` |
| a connection | command buffer, snapshots, message budgets, the record of what was refused | `NetServer`, one slot per client |
| the process (server) | cvars, definitions until `map` or `reload_defs` reads them again, bans, password failures | – |
| what a client knows of a world | animations, corpses, footsteps, announced scores, buy menu, chosen archetype, held buttons | `forget_world` in `cl_main.cpp`, also on `map_restart` and a jump in a demo |
| a bound map (client) | world geometry, light styles, map effects, ambient loops, occlusion | `unbind_map` |
| the process (client) | models, textures, sounds, effects, cvars, binds | – |

## 5. The client frame

```text
pump events (console, then menus, then binds; the mouse turns the view every frame) -> run console commands
-> listen server: sv_frame() once per accumulated 1/64 s
-> NetClient::update: snapshots, reconcile, build and send commands, predict, interpolate
-> build one ClientFrame from the live game or a demo -> view, events, world, models, effects, HUD, menus -> present
```

Offline play runs a real server in the same process over the loopback transport, so there is one client code path; see
[netcode.md](netcode.md), [client.md](client.md) and [rendering.md](rendering.md). While a menu is open, or
`r_fixed_time` freezes the clock, the local server does not tick; `NetClient::resync_clock` re-syncs when it resumes.

## 6. Rules the design depends on

**Determinism.** Prediction, demos and replay goldens need the same inputs to give the same result on every machine.
Simulation code has no mutable globals, no wall clock, no cvar reads (the server copies cvars into `MoveVars` and
`GameRules`); trigonometry only through `grim::det_*`; random numbers only from streams seeded by the world seed and a
key such as (player, command number); fixed iteration orders; comparisons of state with `grim::bit_equal`. Builds use
`-ffp-contract=off` / `/fp:precise`, never fast-math.

**No exceptions, no RTTI, no allocation per frame or tick** in runtime code. Errors are `grim::Status` and
`grim::Result<T>`. Scratch memory comes from a per-thread arena (`ScratchScope`), everything else
from tagged heaps with budgets; `std::vector` and `std::string` only while loading.

**Untrusted input** (files, packets, console text) is checked where it enters, by bounds-checked readers, and every such
decoder has a fuzz target. Inside, data is trusted.

**Memory.** The client must run on a PC with 2 GB: 640 MB process ceiling, about 480 MB in a match. Every heap byte has
a `MemTag` with a budget (`engine/core/memory.cpp`; `mem_report` prints them): map 64 MB, textures 64, lightmaps 32,
buffers 32, models 96, effects 24, sounds 48, streams 16, UI 16, network and demo 4 each, game 16. GPU memory is tracked
as an estimate. A client with a listen server uses the server's copy of the map, and a map is released before the next
one is loaded, so one map may use 45 of the 64 MB. A dedicated server keeps only what the simulation asks of a map
(`BspMap::drop_render_data`): what it needs of the faces, the surface of each brush and which ones one can see through,
it takes from them while loading.

**Crashes** leave evidence (`engine/core/crash.h`): the log is written every frame and the last one kept as `.prev`, a
crash appends its call stack (Windows: writes a minidump), and a demo is flushed every second, so it plays up to the
end.

**Threads** are created only by the audio device, the network library and the platform layer; the game runs on one. The
audio callback never locks, logs or allocates: the main thread sends it commands through a lock-free queue.

## 7. Projects: manifest and entity schema

`content/game.gdf` is the **manifest**: id, name, version, engine API generation, user directory, tick rate, the
navigation agent, and the map budgets `grimc validate` applies (`min_spec_720p` for every map one plays on, `test_maps`
with a lower light floor for the small test rooms it lists). A host refuses a manifest of another project, another
engine API or another tick rate. Parsing is strict: unknown or repeated keys are errors.

`content/defs/entities.gdf` declares every map entity class once: keys, types, defaults, ranges, spawnflags, editor
presentation, and `role spawn_point` / `role nav_blocker` for the tools. From it `defc` generates
`editor/trenchbroom/spellstrike.fgd`; against it `grimc entities` checks every map. To change an entity:

1. edit `entities.gdf` and, for new behaviour, the spawner; a new class also goes into `kSpawnClasses` in
   `game/server/gw_spawn.cpp`;
2. run `python3 tools/dev.py validate --fix` (regenerates the FGD, checks all maps);
3. run the tests: `unit_game` compares the class list and the defaults of schema and spawner.

`content/defs/defschema.gdf` types every other definition file
([content.md](content.md#2-definition-files-contentdefsgdf)) and names the assets they refer to; `defc defs` reports
unknown keys, wrong types and missing models, sounds, effects or textures.

## 8. Files at run time

`tools/build_content.py` compiles `content/` into `<build>/base/` ([content.md](content.md)). The file system looks a
path up in the user directory first, then in mod directories (`-game <dir>`), then in the base directory; inside one
directory loose files win over `*.gpk` packs. Paths are case-insensitive, `/`-separated and may not contain `..`.
Without `-basedir` a program uses `<exe dir>/base` (a package), else `<exe dir>/../base` (a build tree). Settings, logs,
demos and screenshots go to the user directory: `~/.local/share/Spellstrike` or `%APPDATA%\Spellstrike` (the dedicated
server uses the lower-case name on Linux). Configs run in the order `default.cfg`, `config.cfg`, `autoexec.cfg`, then
the `+commands` of the command line.

## 9. Words used in the code

| Term | Meaning |
|---|---|
| ward, hood | body armour bought in the shop; the hood also covers the head |
| focus, wand, utility | primary weapon, sidearm, thrown item |
| Nexus, Rift Seed, plant, Seal | bomb site, bomb, arming it, defusing it |
| Covenant, Wardens | attackers and defenders |
| archetype, signature | character class with a passive, and its free spell |
| field, glyph, barrier | an area effect on the ground, a proximity trap, a conjured wall |
| pmove | the player movement step (`game/shared/pmove.h`) |
| cvar | console variable: a named setting |
| GDF | the brace-and-list text format of all definition files (`engine/core/gdf.h`) |
| PVS, cluster | what is potentially visible from where in a map; the unit it is stored in |
| luxel | one lightmap texel, 16 units wide |
| golden | an approved output that tests compare against |
| listen server | a server inside one player's client; `spellstrike_ds` is the dedicated one |
