# Grimoire sandbox — a second game on the engine

A deliberately tiny game that shares no code with SPELLSTRIKE. It exists to
prove, and keep proving in CI, that a project on Grimoire needs only the
engine (ADR-0016, [engine-generalization.md](../../docs/design/engine-generalization.md)):

* **its own identity** — [`content/game.gdf`](content/game.gdf) (project
  manifest, `engine/core/project.h`): name, version, engine API, tick rate,
  start map;
* **its own entity set** — [`content/defs/entities.gdf`](content/defs/entities.gdf)
  (entity schema, `engine/core/entity_schema.h`), from which
  [`editor/sandbox.fgd`](editor/sandbox.fgd) is generated for TrenchBroom;
* **its own level** — [`content/maps/coin_room.map`](content/maps/coin_room.map)
  and two placeholder textures, compiled by the same `grimc` bridge as
  SPELLSTRIKE's maps;
* **its own rules** — [`code/`](code/) (`sandbox_game`): a runner spawns at
  `info_player_start`, steers toward the nearest `item_coin`, falls under
  gravity, slides along brushes (sidestepping when blocked head-on) and
  collects coins until none is left. Map entities are validated against the
  schema and spawned through a table of registered classes, like
  `game/server/gw_spawn.cpp`;
* **its own host** — [`host/main.cpp`](host/main.cpp) (`grim_sandbox`):
  headless, fixed tick at the manifest's rate.

Nothing here includes `game/`: `tools/ci/check_arch.py` (rules
`layer-example-*`, `link-examples-engine-only`) fails the build otherwise.
The sandbox links `grim_core`, `grim_fs`, `grim_bsp` and `grim_collision`
only.

## Run it

```bash
cmake --build --preset linux-gcc --target grim_sandbox grimc
mkdir -p build/linux-gcc/sandbox/maps
build/linux-gcc/bin/grimc bridge examples/sandbox/content/maps/coin_room.map \
    -o build/linux-gcc/sandbox/maps/coin_room.gbsp \
    --textures examples/sandbox/content/textures --ericw tools/bin/ericw-tools \
    --work build/linux-gcc/sandbox/work
build/linux-gcc/bin/grim_sandbox -basedir examples/sandbox/content -game build/linux-gcc/sandbox
# sandbox: coin_room "Coin room": 4/4 coins, score 10, 944 ticks (14.75 s at 64 Hz), state ...: FINISHED
```

Exit status 0 when every coin was collected, 1 when the tick limit
(`-ticks N`, default 60 simulated seconds) ran out, 2 when the project or the
map failed to load (an entity that fails the schema, such as a SPELLSTRIKE
`info_target_dummy`, is refused with its key and reason).

## Checks

| Check | Where |
|---|---|
| Manifest, schema, generated FGD, map entities | `python3 tools/dev.py validate` (project `sandbox` in `PROJECTS`) |
| Rules: schema = spawn table, the runner finishes coin_room around the pillar, determinism, tick rate from the manifest, refused maps | `tests/unit/sandbox` (ctest `unit_sandbox`) |
| Compile, `grimc validate --schema`, run to the end | CI `content` job |

## Making another project

Copy this directory, rename the project id in `game.gdf` (and the
`expected_id` of the host), replace the entity schema and the rules, add a
`Project(...)` entry to `PROJECTS` in `tools/dev.py`, and list the new
targets in `examples/CMakeLists.txt` and the `examples/*` component and
layering entries of `tools/ci/arch_rules.json`.
