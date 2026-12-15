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
engine/nav/       (Phase 3) Detour navmesh queries
game/shared/      deterministic simulation: pmove, entities, spells, damage, usercmds
game/server/      authoritative world: tick loop, entity think, movers, spells, net server
game/client/      client app: listen server + NetClient, input, camera, presentation, HUD, demos
game/client_net/  render-free client netcode: NetClient, prediction, interpolation, headless inputs
apps/spellstrike/     client + listen server executable
apps/spellstrike_ds/  headless dedicated server
tools/            grimc (maps), texc (textures), modelc (models), pakc (packs),
                  content_gen/ (procedural placeholder content), build_content.py
content/          source assets: maps/*.map, textures/*.png, models/*.gltf, sounds/*.wav,
                  sprites/*.png, defs/*.gdf, cfg/*.cfg, fonts/*.ttf
editor/trenchbroom/  TrenchBroom game configuration and FGD
shaders/          GLSL with sokol-shdc annotations; generated headers live in
                  engine/render/shaders_gen/ and are committed
tests/unit/       doctest unit tests (non-graphical), one sub-folder per module
tests/client/     doctest tests that link the client modules but open no window
tests/golden/     golden movement streams and expectations
third_party/      vendored dependencies (VERSIONS.md, LICENSES.md)
```

## 2. Dependency rules

```
formats  <- every module and tool (header-only, no code)
core     <- everything
fs       <- bsp, anim, render, audio, tools
bsp      <- collision, render, game, grimc
collision<- game/shared, render (glow occlusion, decals), grimc (light grid)
anim     <- game/shared (hitboxes), render (skinning), modelc
net      <- game/server, game/client
platform, render, audio  <- game/client only
```

* `engine/*` never includes `game/*`.
* `game/shared` never includes render, audio, platform or net.
* `game/server` never includes render, audio or platform, so `spellstrike_ds`
  links neither SDL3, sokol nor miniaudio.
* Tools may link any non-graphical engine module.

## 3. Build conventions

* Each module directory is one static library built by `grim_add_module`
  (cmake/GrimModule.cmake). Sources are globbed: **adding a `.cpp` needs no
  CMake edit**.
* Platform-specific files are suffixed `_win32.cpp` / `_posix.cpp`;
  graphics-backend files are suffixed `_gl.cpp` / `_d3d11.cpp`. The helper
  filters them automatically. Do not use those suffixes for anything else.
* Includes are rooted at the repository: `#include "engine/core/log.h"`.
* Unit tests: add `tests/unit/<module>/<name>_test.cpp` (doctest; the single
  `DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN` lives in `tests/unit/main.cpp`).
  Test data lives in `tests/data/`; the macros `GRIM_SOURCE_DIR` and
  `GRIM_TEST_DATA_DIR` give absolute paths.
* Presets: `dev` (prebuilt SDL3 in /opt/sdl3, ccache), `linux-gcc`,
  `linux-clang`, `linux-asan`, `linux-server` (no client), `windows-msvc`.
  Each agent/developer can use a private build dir: `cmake --preset dev -B build/<name>`.

## 4. Code conventions (ADR-0001)

* C++20. Runtime code (engine/, game/, apps/) builds with **no exceptions and
  no RTTI**; errors are return values (`bool`, `grim::Result<T>`, `grim::Status`).
* Warnings are errors on GCC, Clang and MSVC (see cmake/GrimCompilerFlags.cmake).
* Never `-ffast-math`; `-ffp-contract=off`. Simulation code in `game/shared`
  uses only `grim::` deterministic math helpers for trigonometry
  (`grim::det_sin`, `det_cos`, `det_atan2`) and seeded RNG streams.
* Naming: `snake_case` files, functions and variables; `PascalCase` types;
  `kPascalCase` constants; `GRIM_` macros; private members end in `_`.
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
```

* The VFS search path is `<basedir>` (default `<exe_dir>/../base`, override
  with `-basedir <path>`), then `*.gpk` packs found in it, then the user
  directory (`~/.local/share/spellstrike`, `%APPDATA%/Spellstrike`). Later
  entries override earlier ones.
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
