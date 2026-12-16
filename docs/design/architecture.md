# Grimoire Engine Architecture (Phase 0–1)

This note is the working contract between modules. It refines
[PROJECT_PLAN §5](../PROJECT_PLAN.md#5-engine-architecture-grimoire-engine)
with the concrete decisions taken while building Phases 0 and 1. Decisions
with lasting consequences are recorded as ADRs in [`docs/adr/`](../adr/).

## 1. Repository layout

```text
CMakeLists.txt, CMakePresets.json, cmake/     build system (ADR-0012)
engine/formats/   on-disk formats shared by tools and runtime (header-only):
                  gbsp.h (maps), gpk.h (packs), gtex.h (textures), gmdl.h (models)
engine/core/      memory, containers, math, hashing, log, cvars, commands, console
                  buffer, GDF parser, bitstreams, RNG, time, jobs, profiling
engine/platform/  SDL3: window, GL context / D3D11 device, input events, paths   [client]
engine/fs/        virtual filesystem, search paths, .gpk packs
engine/bsp/       .gbsp loading, leaf lookup, PVS, entity lump, light grid queries
engine/collision/ brush traces (ray, AABB sweep), point contents, movers, hit boxes
engine/anim/      .gmdl skeleton + animation sampling and blending
engine/render/    sokol_gfx RHI, world, models, effects, 2D, fonts           [client]
engine/audio/     miniaudio device, mixer, 3D spatialisation, occlusion      [client]
engine/net/       transports (loopback, ENet UDP), fake lag/loss, channels
engine/nav/       navmesh loading, validation and Detour path queries (MVP M5, nav.md)
game/shared/      deterministic simulation: pmove, entities, spells, damage, usercmds
game/server/      authoritative world: tick loop, entity think, movers, spells, net server
game/client/      client app: listen server + NetClient, input, camera, presentation, HUD, demos
game/client_net/  render-free client netcode: NetClient, prediction, interpolation, headless inputs
apps/spellstrike/     client + listen server executable
apps/spellstrike_ds/  headless dedicated server
examples/sandbox/ a second project on the engine alone (ADR-0016): code/ (rules,
                  sandbox_game), host/ (grim_sandbox), content/ (game.gdf, entity
                  schema, map), editor/ (generated FGD); never includes game/
tools/            grimc (maps), texc (textures), modelc (models), pakc (packs),
                  defc (definitions: schema checks, FGD and catalogue generation),
                  content_gen/ (procedural placeholder content), build_content.py
content/          source assets: game.gdf (project manifest), maps/*.map, textures/*.png,
                  models/*.gltf, sounds/*.wav, sprites/*.png, defs/*.gdf (entities.gdf:
                  the entity schema), cfg/*.cfg, fonts/*.ttf
editor/trenchbroom/  TrenchBroom game configuration and FGD (generated from the entity schema)
shaders/          GLSL with sokol-shdc annotations; generated headers live in
                  engine/render/shaders_gen/ and are committed
tests/unit/       doctest unit tests (non-graphical), one sub-folder per module
tests/client/     doctest tests that link the client modules but open no window
tests/golden/     golden movement streams and expectations
third_party/      dependency targets (tp_*), vcpkg overlay ports and triplets,
                  VERSIONS.md, LICENSES.md; the libraries come from vcpkg
                  (vcpkg.json, ADR-0015)
```

## 2. Dependency rules

`A <- B` means B depends on A. The graph below is the direct link graph of
the CMake targets (`engine/CMakeLists.txt`, `game/CMakeLists.txt`,
`apps/CMakeLists.txt`, `tools/CMakeLists.txt`); `[client]` targets exist
only with `GRIM_BUILD_CLIENT=ON` (not in the `linux-server` preset).

```
formats          <- every module and tool (INTERFACE target grim_formats: headers, no code)
core             <- everything
fs               <- anim, render, audio, game/shared, pakc, texc, modelc, grimc, movelab
bsp              <- render, game/shared, grimc, movelab                 (bsp itself: core only)
collision        <- render (glow occlusion, decals), game/shared, movelab  (core only; never bsp)
anim             <- render (skinning), game/shared (hitboxes), modelc
net              <- game/server, game/client_net, game/client
nav              <- game/server, grimc                                  (nav itself: core only; Detour inside)
platform         <- render, game/client, modelview                      [client]
render, audio    <- game/client, modelview                               [client]
game/shared      <- game/server, game/client_net, game/client, movelab
game/server      <- game/client (listen server), spellstrike_ds, spike_netsim, movelab
game/client_net  <- game/client, spike_netsim
game/client      <- spellstrike                                          [client]
sandbox_game     <- grim_sandbox, tests/unit/sandbox  (examples/sandbox: core, fs, bsp, collision only)
```

* `engine/*` never includes or links `game/*`, and names no game: window
  titles, SDL's application name and the user directory come from the
  host's project manifest (`game.gdf`, [projects.md](projects.md)); rule
  `engine-no-game-identity` rejects a game name in engine code or string
  literals (ADR-0016).
* `examples/*` (other projects) use only the non-graphical engine modules:
  rules `layer-example-code`, `layer-example-host` and the link ban
  `link-examples-engine-only` keep `game/*` and graphics out of them.
* `game/shared` never includes render, audio, platform or net, nor
  `game/server` or the client netcode.
* `game/server` and `game/client_net` use only the non-graphical engine
  modules and `game/shared`; `game/client_net` reaches the server only
  through `engine/net`, never through `game/server`. The link closures of
  `game_shared`, `game_server`, `game_client_net`, `spellstrike_ds` and
  `spike_netsim` contain neither SDL3, sokol, miniaudio nor `grim_platform` /
  `grim_render` / `grim_audio` / `game_client`.
* Tools link only non-graphical engine modules; `movelab` is the one tool
  that also links game code (2.1).
* Third-party headers have one owner each: SDL3 only in `engine/platform`,
  sokol only in `engine/render`, miniaudio only in `engine/audio`, ENet only
  in `engine/net`, Tracy only in `engine/core/profile.*`. Windows, POSIX and
  GL system headers only in `_win32` / `_d3d11`, `_posix` and `_gl` files
  (tests may include them under a platform `#if`).

**Enforcement.** `tools/ci/check_arch.py` checks these rules on every push
(CI `lint` job; locally `python3 tools/dev.py lint`). Every rule and
exception lives in `tools/ci/arch_rules.json` with a `why`; changing that
file needs a `QA-Gate-Change: <reason>` commit trailer (`check_goldens.py`).
It checks `#include` edges between components against the layering matrix,
include cycles, files outside every declared component (a new module
directory needs a component and a layering rule), the header ownership
above, banned runtime tokens (section 4) and the CMake target graph (unknown
or cyclic dependencies, banned targets in link closures, and every include of
another target's header backed by a transitive link dependency).

```sh
python3 tools/ci/check_arch.py                         # whole tree; exit 0 OK, 1 findings, 2 usage/config
python3 tools/ci/check_arch.py --list-rules            # every rule id with its why
python3 tools/ci/check_arch.py --only game/shared      # findings in one path
python3 tools/ci/check_arch.py --check layering --json out.json
```

### 2.1 Where the real graph differs from the sketch above

The Phase 0 version of this section was a sketch; `check_arch` measured the
tree against it. The differences, and what happens to each:

| Deviation | Why | Status |
|---|---|---|
| `engine/render` depends on `engine/platform` (`grim_render DEPS grim_platform`; `render.cpp` and both backends include `platform.h`). The sketch had platform used by `game/client` only | the window, the GL context and the D3D11 device belong to the platform layer; the render backends need them for the swapchain and present | accepted (rule `layer-render`) |
| `engine/bsp` does not use `engine/fs`, and `engine/collision` does not use `engine/bsp` (both link `grim_core` only). The sketch had `fs <- bsp` and `bsp <- collision` | `BspMap::load` takes a byte span; the game hands `CollisionWorld::build` the collision lumps of a loaded map ([collision.md](collision.md) §1) | accepted. `arch_rules.json` still permits both edges; an include would fail `cmake-include-unlinked` until the CMake dependency is added |
| `grimc` does not use `engine/collision`. The sketch had `collision <- grimc (light grid)` | the light grid traces its own double-precision brushes (`tools/grimc/brush_trace.h`); grimc uses `engine/bsp` (writer, loader self-check, `validate`) | accepted: `grimc` links `grim_core` and `grim_bsp` only. Its unit tests link `grim_collision` themselves (`map_property_test` traces the compiled collision lumps with the engine) |
| `texc` links `grim_formats` only (it includes just `engine/formats/gtex.h`) | the texture compiler writes the container format and needs no engine code | accepted. Targets declare the modules whose headers they include and nothing more ([coding-guide.md](coding-guide.md) §5); `check_arch` checks includes against links, not the reverse, so an unused link is found by review |
| `movelab` (a tool) links `game_shared` (pmove) | Spike B runs pmove headless against compiled maps ([spike-b.md](spike-b.md)) | accepted (rule `layer-tool-movelab`); it still may not link anything graphical (`link-tools-no-graphics`) |
| `apps/modelview` links render, audio and platform but no game code | engine development tool for models and effects ([render-models-fx.md](render-models-fx.md)) | accepted (rule `layer-app-modelview`) |
| `game/client` links `game/server` | the client runs the listen server in process (section 8, [client.md](client.md)) | accepted (rule `layer-game-client`) |
| Tests include tool internals and game code: `tests/unit` may include `tools/*` (per-tool test directories link `<tool>_lib`) and the headless game modules; `tests/bench` includes `game/shared` (pmove benchmark) and `tools/modelc` (builds its fixture in process); `tests/client` links `game_client` | tests exercise libraries, never executables (`apps/*` sources are not linked into tests) | accepted (rules `layer-tests-*`). Non-graphical test targets may not link client modules (`link-unit-tests-no-client`), so `linux-server` builds them |
| `tests/fuzz/{netproto,snapshot,usercmd,demo}_fuzz.cpp` and `game_fuzz_common.h` include `game/shared` (their CMake targets link `game_shared`) | QA-2 fuzz targets for the game protocol, snapshots, user commands and demos (commit `2c5019a`) | accepted: rule `layer-tests-fuzz` allows `game/shared` (QA-2); `game/server` and the client modules stay out |
| `engine/collision/collision_builder.*` uses `std::vector` / `std::map` in a runtime module | load/test-time builder of `.gbsp`-layout data for tests, the pmove golden worlds and `movelab`; never called per frame or tick | accepted (allowlist entry for `runtime-allocating-std`) |
| `apps/spellstrike_ds/ds_sys_win32.cpp` creates a thread outside the job system | Windows console input: `ReadFile` on a console or pipe cannot be polled, so one reader thread hands lines to the tick loop through a locked ring; the POSIX twin polls without a thread | accepted (allowlist entry for `runtime-threads`) |

## 3. Build conventions

* Each engine and game module directory is one static library built by
  `grim_add_module` (cmake/GrimModule.cmake). Sources are globbed: **adding a
  `.cpp` needs no CMake edit**. The other target kinds:

  | Kind | Helper | Targets | Notes |
  |---|---|---|---|
  | header-only module | `add_library(... INTERFACE)` | `grim_formats` | `engine/formats` has no code (`check_arch` rejects a `.cpp` there) |
  | runtime module | `grim_add_module` (KIND `RUNTIME`) | `grim_*`, `game_*` | no exceptions, no RTTI |
  | executable | `grim_add_executable` | `spellstrike`, `spellstrike_ds`, `spike_netsim`, `modelview` | built only when the directory has sources; client ones only with `GRIM_BUILD_CLIENT` |
  | tool | `grim_tool` (tools/CMakeLists.txt) | `<name>_lib` (every `.cpp` but `main.cpp`) + `<name>` | KIND `TOOL`: exceptions, RTTI and the STL allowed; tests link `<name>_lib` |
  | tests | tests/CMakeLists.txt | `grim_tests_<dir>`, `grim_client_tests_<dir>`, `grim_fuzz_<name>`, `grim_bench`, `grim_client_bench` | KIND `TEST` |

* Platform-specific files are suffixed `_win32.cpp` / `_posix.cpp`;
  graphics-backend files are suffixed `_gl.cpp` / `_d3d11.cpp`.
  `grim_add_module` filters both kinds; `grim_add_executable` and `grim_tool`
  filter only `_win32` / `_posix` (no `_gl` / `_d3d11` file exists outside
  `engine/`). Do not use those suffixes for anything else; `check_arch`
  keeps Windows, POSIX and GL headers inside them (section 2).
* Includes are rooted at the repository: `#include "engine/core/log.h"`.
* Unit tests: add `tests/unit/<dir>/<name>_test.cpp` (doctest; the single
  `DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN` lives in `tests/unit/main.cpp`). Each
  directory becomes `grim_tests_<dir>` (ctest `unit_<dir>`) linking
  `_links_<dir>` from tests/CMakeLists.txt if set, else `<dir>_lib` when
  `<dir>` is a tool, else every non-client library (`GRIM_ALL_SERVER_LIBS`).
  `grim_tests` (all unit tests in one binary, plus the tool libraries) is
  built for convenience and not registered with ctest. Client-module tests go
  in `tests/client/<dir>/` (`grim_client_tests_<dir>`; links `game_client`
  unless the directory is `render`, `audio` or `platform`). Test data lives in
  `tests/data/`; the macros `GRIM_SOURCE_DIR` and `GRIM_TEST_DATA_DIR` give
  absolute paths.
* Presets (CMakePresets.json, output in `build/<preset>`): `linux-gcc`,
  `linux-clang` (the `clang` on `PATH`), `linux-clang18` (pinned
  `clang-18`), `linux-asan` (GCC, ASan + UBSan), `linux-server` (no client,
  no SDL3), `linux-debug`, `linux-release`, `linux-profile` (Tracy, frame
  pointers), `linux-tsan`, `linux-coverage`, `linux-fuzz` (the last three on
  `linux-clang18`), `dev` (linux-gcc with ccache) and
  `windows-msvc` (Visual Studio 17 2022). Toolchain versions:
  [third_party/VERSIONS.md](../../third_party/VERSIONS.md#toolchain).
  Configuring installs the third-party libraries with vcpkg (fetched once with
  `python3 tools/fetch_tools.py --only vcpkg`) for a triplet that follows the
  instrumentation options (`cmake/GrimVcpkg.cmake`, ADR-0015).
  Each agent/developer can use a private build dir: `cmake --preset dev -B build/<name>`.

## 4. Code conventions (ADR-0001)

The full coding standard, with the reasons and the tool that checks each
rule, is [coding-guide.md](coding-guide.md) (ADR-0017). The points below are
the ones the architecture depends on.

* C++20. Runtime code (engine/, game/, apps/) builds with **no exceptions and
  no RTTI**; errors are return values (`bool`, `grim::Result<T>`, `grim::Status`).
* Warnings are errors on GCC, Clang and MSVC (see cmake/GrimCompilerFlags.cmake).
* Never `-ffast-math`; `-ffp-contract=off`. Simulation code in `game/shared`
  uses only `grim::` deterministic math helpers for trigonometry
  (`grim::det_sin`, `det_cos`, `det_atan2`) and seeded RNG streams.
* Naming: `snake_case` files, functions and variables; `PascalCase` types;
  `kPascalCase` constants; `GRIM_` (engine) and `GAME_` (game) macros; private
  members end in `_`. clang-tidy checks the names (`readability-identifier-naming`).
* Namespaces: `grim` for the engine (optionally `grim::<module>`), `game` for game code.
* Header-only, non-allocating standard library facilities are fine everywhere
  (`<span>`, `<string_view>`, `<algorithm>`, `<atomic>`, `<cstring>`,
  `<cmath>`, `<type_traits>`). Allocating standard containers (`std::vector`,
  `std::string`, `std::unordered_map`) are allowed in **tools, tests and
  load-time code only**, never in per-frame/per-tick paths. Runtime code
  prefers `grim::Array`, `grim::FixedArray`, `grim::Pool`, `grim::HashMap`.
* No heap allocation in steady-state frames: per-frame scratch memory comes
  from the frame arena; long-lived memory from tagged heaps or the level arena.
* Engine subsystems may keep module-level state (`render_init()`/`render_shutdown()`);
  `game/shared` code may not use mutable globals.

## 5. Coordinate system and units

* 1 unit = 1 inch. **+X forward, +Y left, +Z up** (Quake axes).
* `Angles { pitch, yaw, roll }` in degrees. Yaw 0 looks down +X and grows
  counter-clockwise (toward +Y). **Positive pitch looks down** (Quake
  convention), clamped to ±89.
* `angle_vectors(angles, forward, right, up)`: `right` points to the player's right (−Y at yaw 0).
* Matrices (`grim::Mat4`) are column-major (GLSL convention, also what
  sokol-shdc expects for HLSL). Projection depth range is selected per
  backend (GL: −1..1, D3D11: 0..1).
* Simulation runs at a fixed **64 Hz** tick (`grim::kTickRate`, `kTickSeconds = 1/64`).

## 6. Runtime directories and content flow

```text
content/  --(tools/build_content.py: texc, modelc, grimc, pakc)-->  <build>/base/
                                                                     maps/*.gbsp
                                                                     textures/*.gtex
                                                                     models/*.gmdl
                                                                     sounds/*.wav
                                                                     sprites/*.gtex
                                                                     defs/*.gdf
                                                                     fonts/*.ttf
                                                                     default.cfg
                                                                     game.gdf
```

* Before ericw-tools runs, `build_content.py` checks every map's entities
  against `content/defs/entities.gdf` (`grimc entities --werror`,
  [entity-schema.md](entity-schema.md)).
* Hosts read `game.gdf` after mounting the base directory and before
  mounting the user directory it names ([projects.md](projects.md) §2).

* The VFS search path is `<basedir>` (default `<exe_dir>/base`, else
  `<exe_dir>/../base` ([fs.md](fs.md)); override with `-basedir <path>`), then `*.gpk` packs found in it, then the user
  directory named by the manifest's `user_dir` (SPELLSTRIKE:
  `~/.local/share/Spellstrike` for the client, `~/.local/share/spellstrike`
  for the dedicated server, `%APPDATA%/Spellstrike`). Later entries override
  earlier ones.
* Loaders try compiled formats first and fall back to source formats in dev
  builds (e.g. `textures/x.gtex`, then `textures/x.png`).
* Map texture names follow the bridge rule: **≤ 15 characters, flat
  namespace** (`gb_floor`, `stone_brick1`). Prefixes: `sky` sky, `*` liquid,
  `{` alpha-tested, `+0`..`+9` animated; tool textures `clip`, `skip`,
  `hint`, `trigger`, `origin`, `nodraw`.

## 7. Map pipeline (Phase 1 bridge, ADR-0005)

```text
TrenchBroom .map (Valve 220)
   └─ grimc bridge
        ├─ writes a temp copy: injects `_wad`, translates Grimoire entities
        │  (light_environment → _sunlight keys, light_spot → light + _cone, …)
        ├─ writes a names-only WAD2 from content/textures sizes
        ├─ runs ericw-tools as separate processes:
        │     qbsp -bsp2 -notex ; vis ; light -bspxlit -extra4 -bounce
        └─ converts BSP2 + BSPX RGBLIGHTING (+ .lit fallback) + the .map brushes
           into .gbsp: triangulated vertex/index buffers, lightmap atlas pages
           (static and dynamic), PVS, collision brushes with axial bevels,
           light grid, materials, entity text.
```

ericw-tools v0.18.1 writes an empty `BRUSHLIST`, so collision brushes come
from the `.map` source, paired with BSP sub-models by entity order.

The bridge began as the Phase 1 path and is now the map pipeline for 1.0: a
native compiler is not scheduled ([ADR-0018](../adr/ADR-0018-roadmap-scope.md)).

## 8. Main loops

Client (`game/client`, [client.md](client.md)):

```text
init: core -> fs -> configs -> platform window -> render -> render scene -> world -> audio -> client
loop: pump events -> mouse look (every frame) -> console commands
      -> listen server: sv_frame() per accumulated 1/64 s (game/server, NetServer)
      -> NetClient::update: snapshots in, reconcile, build + send UserCmds, predict, interpolate
      -> view (predicted eye or free camera) -> events -> models/effects -> viewmodel -> HUD -> present
```

The Phase 1 sandbox already runs through the loopback transport: the
client's listen server is a `NetServer` on a `LoopbackTransport`, and the
local player is predicted and reconciled like a remote one (the plan had
this for Phase 2; doing it now keeps one client code path). Spike C
exercises the same code with fake lag and ten headless clients.

## 9. Console and cvars

* Cvars are static objects registered at start-up (`grim::Cvar`), with flags
  `ARCHIVE`, `CHEAT`, `REPLICATED`, `USERINFO`, `COMPETITIVE_LOCKED`,
  `READONLY`, `DEVELOPER`, `SERVER`.
* Commands are registered with `grim::ConCommand` or `grim::cmd_register`.
* Configs execute in order `default.cfg` → `config.cfg` → `autoexec.cfg`;
  `+cmd` command-line arguments execute after configs.
* `game/shared` never reads cvars directly. The server copies replicated
  cvars into a `MoveVars`/rules struct each tick and passes it to pmove.

## 10. Testing

* `grim_tests` (doctest) runs on every compiler in CI: core, fs, bsp,
  collision, pmove goldens, net, anim, tools' pure functions.
* Golden movement tests (`tests/golden/`) replay recorded `UserCmd` streams
  through pmove against a built-in test world and compare trajectories with
  committed expectations (tolerance 1/64 unit). Update with
  `grim_tests --update-goldens` only with a design sign-off.
* Graphics are smoke-tested under Xvfb + Mesa llvmpipe in CI (`timedemo`,
  screenshots); performance gates are measured on the hardware lab
  ([hardware-lab.md](hardware-lab.md)).
