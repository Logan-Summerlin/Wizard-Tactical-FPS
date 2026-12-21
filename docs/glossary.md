# Glossary: engineering and process terms

Words used in the code, the design documents and the commit history that a
programmer new to game engines, or new to this repository, may not know.

Game and level terms (BSP, brush, PVS, lightmap, hull, pmove, snapshot, tick,
prediction, interpolation, lag compensation, GDF, FGD, RHI, ADR and this
game's own vocabulary) are in
[PROJECT_PLAN Appendix B](PROJECT_PLAN.md#appendix-b-glossary); they are not
repeated here.

## The code

| Term | Meaning |
|---|---|
| **Grimoire** | The engine (`engine/`). Its namespace is `grim`. It knows nothing about any particular game ([ADR-0016](adr/ADR-0016-general-purpose-engine.md)). |
| **Runtime code** | Code that ships in the game or the server: `engine/`, `game/`, `apps/`, `examples/`. It follows the *engine subset*. Tools and tests do not. |
| **Engine subset** | The part of C++20 that runtime code may use: no exceptions, no RTTI, no memory allocation per frame or tick ([ADR-0001](adr/ADR-0001-cpp20-engine-subset.md)). |
| **Module** | One directory under `engine/` or `game/`, built as one static library (`engine/render` is `grim_render`). |
| **Layering** | The rule that modules depend on each other in one direction only (`engine` never includes `game`). The allowed directions are a table checked by `tools/ci/check_arch.py`. |
| **Translation unit (TU)** | One `.cpp` file with everything it includes: what the compiler compiles at once. |
| **RAII** | "Resource acquisition is initialisation": a resource (memory, a file, a lock) belongs to an object whose destructor releases it, so it cannot leak on an early return. |
| **RTTI** | Run-time type information (`dynamic_cast`, `typeid`). Switched off in runtime code. |
| **`Status`, `Result<T>`** | How runtime functions report failure: a return value that is either success (with a value, for `Result<T>`) or an error with a code and a message. `GRIM_TRY(x)` returns the error to the caller. See `engine/core/result.h`. |
| **Assert** | A statement of something that must be true if the code is right (`GRIM_ASSERT`). A failed assert is a bug in the program, never a reaction to bad input. |
| **Handle** | A small value (index plus generation number) that names an object owned by a subsystem, used instead of a pointer. A handle to a destroyed object is detected, not dereferenced. |
| **Arena** | A block of memory handed out front to back and freed all at once. The *frame arena* is emptied every frame; the *level arena* when the map changes. |
| **Tagged allocation** | Every heap allocation names the system it belongs to (`MemTag::Network`), so memory use is counted and capped per system ([ADR-0011](adr/ADR-0011-memory-budgets.md)). |
| **`Span<T>`** | A pointer and a length: a view of someone else's array. It owns nothing. |
| **`FixedArray`, `FixedString`** | An array or string with a maximum size fixed at compile time and no heap allocation. |
| **Cvar** | Console variable: a named setting (`sv_maxrate`, `r_vsync`) that can be read and changed from the in-game console, config files and the command line. |
| **Console** | The drop-down command line inside the game. Commands and cvars are registered in code and typed by the user. |
| **VFS** | Virtual file system (`engine/fs`): the game opens files by a virtual path; the VFS finds them in directories or in `.gpk` pack files. |
| **`.gbsp`, `.gtex`, `.gmdl`, `.gpk`** | The engine's own compiled formats for maps, textures, models and packs. Tools write them; the engine only reads them. Their layouts are in `engine/formats/`. |
| **Content tools** | `grimc` (maps), `texc` (textures), `modelc` (models), `pakc` (packs), `defc` (entity definitions): command-line programs in `tools/` that turn source assets in `content/` into compiled files in the build directory. |
| **Simulation** | The game rules and physics in `game/shared` and `game/server`. It advances in fixed *ticks* and must be *deterministic*. |
| **Deterministic** | The same inputs give bit-for-bit the same results on every machine and compiler. Needed so the client can predict the server and recorded games can be replayed ([ADR-0006](adr/ADR-0006-fixed-tick-simulation.md)). |
| **Dedicated server / listen server** | A server process without graphics (`spellstrike_ds`) / a server that runs inside one player's game client. |
| **Netfield** | One replicated field of an entity or player with its encoding (bits, quantisation), listed in `game/shared/net_fields.cpp`. |
| **Delta compression** | Sending only what changed since a snapshot the receiver is known to have. |
| **Rate** | The number of bytes per second a client asks the server to send it at most (`rate`, capped by `sv_maxrate`). |
| **Job system** | The engine's pool of worker threads (`engine/core/jobs.h`). Runtime code starts no threads of its own. |
| **Thrown delivery, fuse, field** | How a utility is cast (MVP M6, `docs/design/utilities.md`): it is thrown at one of three strengths, flies and bounces, and goes off when its *fuse* says (a timer, coming to rest, the first impact). A *field* is the area it leaves (a fog cloud, a fire pool) for some seconds. |
| **Lineup** | A throw aimed so that the utility goes off at a chosen spot. The bots compute theirs from where they stand (`bot_aim_throw`). |
| **Play (bots)** | What the Covenant's bots do in one round: a site, a formation (stack: one group; split: two groups on two routes; lurk: one bot waits at the other site; fake: two bots show at the other site first), a tempo (rush, default, late) and a route for each group ([bots.md](design/bots.md) §4). |
| **Route (bots)** | One of the map's lanes from the Covenant's spawn to a site, found on the navmesh when the map loads (`game/server/bot_routes.h`). A bot on a route walks to the route's via point first. |
| **Stage (render)** | One step of drawing a frame (world, models, effects, HUD), registered with the renderer and run in order. |
| **Backend** | The graphics API underneath the renderer: OpenGL (`_gl` files) or Direct3D 11 (`_d3d11` files). |
| **Animation layer, upper-body layer** | A character's pose is a *base* layer (the whole body: locomotion or a full-body clip such as a death) with an *upper-body layer* (bones from `spine` up: casts, recharge, flinch) blended over it with a weight that fades in and out ([client.md](design/client.md) §4.1). |
| **Cross-fade** | Changing clips gradually: for a short time the pose is a blend of the old clip and the new one, so nothing jumps. |
| **Aim bend** | The view pitch bent into a character's spine, chest and neck after the animation, so she looks and points where she aims. |
| **Focus class, held focus** | What a third-person character holds (wand, staff, bow, lance, dagger, tome, censer; thrown and none hold nothing): the world model at her `focus` attachment and her cast clip. `content/defs/held.gdf` gives each item its class ([client.md](design/client.md) §4.3). |
| **Voice line, caption** | One of the sixteen spoken lines of a character (`content/defs/voices.gdf`), played on a game event, and its text on the HUD ([client.md](design/client.md) §4.5). A *team line* (a callout) is heard by the speaker's team only. |

## Building and checking

| Term | Meaning |
|---|---|
| **CMake preset** | A named build configuration (`linux-gcc`, `linux-clang`, `linux-asan`, `windows-msvc`) from `CMakePresets.json`. `cmake --preset <name>` configures it into `build/<name>`. |
| **vcpkg** | The package manager that downloads and builds the third-party libraries at pinned versions ([ADR-0015](adr/ADR-0015-vcpkg-dependencies.md)). A *triplet* is its name for a target platform plus build flags. |
| **ctest** | CMake's test runner. `ctest --preset linux-gcc` runs every registered test. |
| **`tools/dev.py`** | One entry point for every check CI runs: `build`, `test`, `lint`, `test-sanitize`, ... ([quality.md §5](design/quality.md#5-toolsdevpy)). |
| **CI** | Continuous integration: the checks GitHub runs on every push (`.github/workflows/`). |
| **Definition of Done (DoD)** | The list a change must satisfy before it is finished ([quality.md §1](design/quality.md#1-definition-of-done)). |
| **Gate** | An automated check that fails the build when a rule is broken. |
| **Lint** | Static checks that do not run the program: formatting, clang-tidy, the architecture rules, suppression reasons. |
| **clang-format** | Formats the source code; the style is `.clang-format`. |
| **clang-tidy** | Static analyzer; the enabled checks and their reasons are in `.clang-tidy`. |
| **Suppression** | A marker that silences one finding (`// NOLINT(check): reason`). Each one needs its reason in the same comment. |
| **Sanitizer** | A build that instruments the program to detect a class of bugs while tests run: **ASan** (memory errors), **UBSan** (undefined behaviour), **TSan** (data races). |
| **Undefined behaviour (UB)** | Code the C++ standard gives no meaning to (reading past an array, signed overflow, using a dangling pointer). It may appear to work and fail later; always a bug. |
| **Unit test / property test** | A test of one piece of logic with fixed inputs / with many generated inputs that must all satisfy a stated property. |
| **Regression test** | A test added with a bug fix that fails without the fix. |
| **Fuzzing** | Feeding a decoder random and mutated input to find crashes. The saved inputs are the *corpus*; they are replayed in every build (`tests/fuzz/`). |
| **Golden** | An approved output (an image, a replay state hash, a benchmark baseline) stored under `tests/golden/` that later runs are compared against. Changing one needs a `Golden-Update:` line in the commit message. |
| **Replay** | A recorded sequence of inputs run through the simulation again; the result must match the golden exactly. |
| **Render test** | Starts the real client, takes screenshots at fixed camera positions and compares them with reference images (`tests/render/`). |
| **Xvfb, llvmpipe** | A virtual display and a software OpenGL driver, used to run the client on machines without a screen or GPU (CI). |
| **Mutation testing** | Deliberately breaking the code in small ways to see whether the tests notice (`tools/ci/mutate.py`). |
| **Commit trailer** | A `Key: value` line at the end of a commit message. `Golden-Update:` and `QA-Gate-Change:` are required when approved outputs or the gates themselves change ([CLAUDE.md](../CLAUDE.md)). |
| **Status report** | A dated summary of a work session in `docs/status/`: what changed, what was verified, what is open. |
| **Hardware lab** | The reference PCs on which performance limits are measured ([hardware-lab.md](design/hardware-lab.md)). Timings from CI are informational only. |

## Third-party libraries

| Name | Used for | Where |
|---|---|---|
| **SDL3** | window, input, OpenGL context | `engine/platform` only |
| **sokol_gfx** | portable graphics API over OpenGL and Direct3D 11 | `engine/render` only |
| **miniaudio** | audio device output | `engine/audio` only |
| **ENet** | UDP networking during prototyping | `engine/net` only |
| **Tracy** | profiler | `engine/core/profile.*` |
| **doctest** | unit test framework | `tests/` |
| **ericw-tools** | external map compiler (`qbsp`, `vis`, `light`) that `grimc` drives | fetched by `tools/fetch_tools.py` |
| **TrenchBroom** | the level editor maps are authored in | not part of the build |

Versions are pinned in `vcpkg.json` and listed in
[third_party/VERSIONS.md](../third_party/VERSIONS.md).
