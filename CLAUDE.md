# CLAUDE.md

Rules for everyone, human or AI, who changes this repository: SPELLSTRIKE, a tactical FPS on the C++20 engine Grimoire.
The documents are listed in [README.md](README.md); start with [docs/architecture.md](docs/architecture.md) and
[docs/coding-guide.md](docs/coding-guide.md).

## Build and test

```bash
python3 tools/fetch_tools.py        # once per checkout, before configuring: vcpkg, sokol-shdc, ericw-tools
cmake --preset linux-gcc            # or dev (ccache), linux-clang, linux-asan, linux-server, ...
cmake --build --preset linux-gcc -j 4
ctest --preset linux-gcc -j 4
python3 tools/build_content.py --bin build/linux-gcc/bin --out build/linux-gcc/base -j 4
```

A fresh Ubuntu machine: `python3 tools/setup_env.py` (`--git-assets` where GitHub archive downloads are refused).
`python3 tools/dev.py <task>` runs every check as CI does; [docs/testing.md](docs/testing.md) says which one a change
needs. A program with a window needs a display: `xvfb-run -a -s "-screen 0 1280x720x24" <command>` (`dev.py` does that
itself).

Run: `build/linux-gcc/bin/spellstrike +map gb_box` (`+sv_cheats 1` for cheats), server:
`build/linux-gcc/bin/spellstrike_ds +map ashford_gb`.

## Done means

1. No warnings on GCC 13, Clang 18 and MSVC; all tests pass, also with `dev.py test-sanitize`.
2. A test for new behaviour, a regression test for every bug fixed.
3. `dev.py lint` is clean, and so are the checks for what you touched (simulation: `test-replay`; client and rendering:
   `test-render`; threads: `test-tsan`; loaders: `test-fuzz`; entities, manifest and layouts: `validate`).
4. The document that describes the behaviour is updated. Say what you verified and what you did not.

## Rules that bite

* **Runtime code** (`engine/`, `game/`, `apps/`): no exceptions, no RTTI, no allocation per frame or tick. Errors are
  `grim::Status` and `grim::Result<T>`; `GRIM_ASSERT` is for bugs, never for file, network or user input. Tools and
  tests may use the STL and throw.
* **Determinism:** `game/shared` uses `grim::det_*` math and seeded random streams, no mutable globals and no cvar
  reads. Never fast-math.
* **Layers** (checked by `check_arch.py`): `engine` never includes `game` and names no game; `game/shared` includes no
  render, audio, platform or net; `game/server` no render, audio or platform.
* **Predicted code runs twice:** what a command does to speed, movement and zoom is in `game/shared/player_step`, what a
  cast costs in `spell_step` and what it looks and sounds like in `game/shared/cast_events`. Any
  other change to `GameWorld::run_player_cmd` that a client predicts needs the same change in `predict_player_cmd`.
* **Scope:** no parameters, options or modules "for later"; delete code that nothing calls.
* **Entities** are declared in `content/defs/entities.gdf` and in the spawner table (`game/server/gw_spawn.cpp`)
  together; the FGD is generated (`dev.py validate --fix`).
* **Generated files are not edited.** `content/maps/*.map` come from
  `tools/content_gen/mapgen/layouts`; shader headers come from `shaders/*.glsl` and the built-in definitions from
  `content/defs` during the build. Change the source.
* **Goldens** change only with a reason a reviewer can check, never to make a test pass.
* **The client's options, commands and cvars used by the render tests** keep their meaning
  ([list](docs/testing.md#screenshots)).
* **Suppressions** (`NOLINT`, disabled warnings, skipped tests) give their reason in the same comment.
* **Libraries** come from vcpkg, pinned in `vcpkg.json` and `third_party/vcpkg/ports`, never copied into the tree. A new
  one also needs a `tp_*` target in `third_party/CMakeLists.txt` and an entry in `third_party/VERSIONS.md`.
* **Performance numbers** from CI or a VM are information, not a gate.
* **Never commit** build output or secrets.

## Style in short

Correct, then clear, then simple, then fast. One job per function; clang-tidy rejects functions over 150 lines.
`snake_case` functions, variables and files, `PascalCase` types, `kPascalCase` constants, private members end in `_`.
Every file starts with a comment that says what it is for. New `.cpp` files are found by CMake automatically; `_win32`,
`_posix`, `_gl` and `_d3d11` suffixes select the platform. Includes start at the repository root. Read the header, the
document and the tests of a module before changing it, and reuse before writing. Stay in scope; report other problems
instead of fixing them silently.

## Where things are

| Area | Code | Document |
|---|---|---|
| Core, files, maps, collision | `engine/core`, `fs`, `bsp`, `collision` | [architecture](docs/architecture.md) |
| Renderer | `engine/render`, `shaders` | [rendering](docs/rendering.md) |
| Client, audio, demos | `game/client`, `engine/audio`, `apps/spellstrike` | [client](docs/client.md) |
| Network, prediction | `engine/net`, `game/client_net`, `game/server/sv_net.cpp`, `sv_snapshots.cpp` | [netcode](docs/netcode.md) |
| What a client may know, cheats | `game/server/sv_relevancy.cpp`, `sv_sight.cpp`, `sv_conduct.cpp` | [fair play](docs/fair-play.md) |
| Movement, spells, rounds | `game/shared`, `game/server` | [gameplay](docs/gameplay.md) |
| Bots, navigation | `game/server/bot_*`, `engine/nav` | [bots](docs/bots.md) |
| Maps | `tools/content_gen/mapgen`, `tools/grimc` | [maps](docs/maps.md) |
| Art, sound, definitions | `content`, `tools/content_gen`, `texc`, `modelc`, `defc` | [content](docs/content.md) |
| Review pages: maps, weapons, characters | `tools/review` | [review](docs/review.md) |
| Checks, CI | `tools/dev.py`, `tools/ci`, `tests` | [testing](docs/testing.md) |
| Why it is like this | | [decisions](docs/decisions.md) |
