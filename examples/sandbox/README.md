# Sandbox: a second game on the engine

A tiny headless game that shares no code with SPELLSTRIKE: a runner collects the coins of one room. It proves on every
build that a project needs only the engine, and it is the starting point for another one. It links `grim_core`,
`grim_fs`, `grim_bsp` and `grim_collision`; the architecture check refuses anything from `game/`.

| Path | Contents |
|---|---|
| `content/game.gdf` | the project manifest: name, version, tick rate, start map |
| `content/defs/entities.gdf` | its map entities; `editor/sandbox.fgd` is generated from it |
| `content/maps/coin_room.map` | its map |
| `code/`, `host/main.cpp` | its rules and its program, `grim_sandbox` |

```bash
cmake --build --preset linux-gcc --target grim_sandbox grimc
build/linux-gcc/bin/grimc bridge examples/sandbox/content/maps/coin_room.map \
    -o build/linux-gcc/sandbox/maps/coin_room.gbsp --textures examples/sandbox/content/textures \
    --ericw tools/bin/ericw-tools --work build/linux-gcc/sandbox/work
build/linux-gcc/bin/grim_sandbox -basedir examples/sandbox/content -game build/linux-gcc/sandbox
```

It exits with 0 when every coin was collected, 1 when the time ran out, 2 when the project or the map did not load.

**Another project:** copy this directory, change the id in `game.gdf` and in the host, replace the entities and the
rules, add a line to `PROJECTS` in `tools/dev.py`, and add the new directories to `examples/CMakeLists.txt` and to
`MODULES` in `tools/ci/check_arch.py`.
