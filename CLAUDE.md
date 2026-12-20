# CLAUDE.md

Guidance for AI agents (and humans) working in this repository: SPELLSTRIKE,
a tactical FPS on the custom C++20 "Grimoire" engine. Start with
[README.md](README.md), [docs/PROJECT_PLAN.md](docs/PROJECT_PLAN.md),
[docs/design/architecture.md](docs/design/architecture.md) and the
[coding guide](docs/design/coding-guide.md). Unknown terms are in the
[glossary](docs/glossary.md). The latest status report is the newest file in
[docs/status/](docs/status/).

## Build and test

```bash
python3 tools/fetch_tools.py --only vcpkg   # once: pinned vcpkg in tools/bin/vcpkg (third-party libraries)
cmake --preset linux-gcc            # or dev (ccache), linux-clang, linux-asan, ...; installs the vcpkg deps
cmake --build --preset linux-gcc -j 4
ctest --preset linux-gcc -j 4
python3 tools/fetch_tools.py        # sokol-shdc + ericw-tools (content and shader builds)
python3 tools/build_content.py --bin build/linux-gcc/bin --out build/linux-gcc/base -j 4
```

A fresh Ubuntu machine or container: `python3 tools/setup_env.py` (packages,
MinGW, tools, warm vcpkg cache; `--git-assets` where GitHub archive downloads
are refused).

`python3 tools/dev.py <task>` runs every check the way CI does: `build`,
`lint`, `test`, `test-sanitize`, `test-tsan`, `test-render`, `test-replay`,
`test-fuzz`, `test-bots` (headless bot matches), `benchmark`, `profile`, `coverage`, `validate` (project
definitions; `--fix` regenerates the FGD and entity catalogue), `verify`
(`--json`, `--dry-run`, `--xvfb`). Display steps need Xvfb:
`xvfb-run -a -s "-screen 0 1280x720x24" ...`.

Run the client: `build/linux-gcc/bin/spellstrike -basedir build/linux-gcc/base +map gb_box`
(`+sv_cheats 1` for cheat commands; `+timedemo bhop_ashford_keep` benchmarks).
Dedicated server: `build/linux-gcc/bin/spellstrike_ds -basedir ... +map ashford_gb`.

## Definition of Done

Follow [docs/design/quality.md](docs/design/quality.md) (ADR-0014). In short:

1. 0 warnings on GCC 13, Clang 18 and MSVC (warnings are errors; the strict set
   applies to every first-party target).
2. All ctests pass; ASan + UBSan clean (`dev.py test-sanitize`).
3. Tests for new behaviour; a regression test for every bug fixed.
4. `dev.py lint` clean (`lint --touched` while iterating: only uncommitted
   files): clang-format 18, clang-tidy 18 on changed files,
   `check_arch.py`, `check_suppressions.py`, `check_doc_refs.py` (cited docs
   and sections exist), `check_goldens.py`, tool tests.
5. Simulation changes: replay goldens pass (`dev.py test-replay`).
   Decoder/loader changes: fuzz target + corpus. Threading: `dev.py test-tsan`.
   Rendering/client changes: `dev.py test-render --xvfb`.
   Map entities, `entities.gdf`, `game.gdf` or the spawner's classes and
   defaults: `dev.py validate`.
6. Docs updated (module design doc, ADR, open decisions).

## The standard task sequence

Read the module's design doc → write the failing test → implement → build and
test on GCC and Clang → run the checks the change touches (quality.md §2) →
lint → docs → commit with the required trailers → push and watch CI
(including `windows-msvc`).

## How code is written

[docs/design/coding-guide.md](docs/design/coding-guide.md) (ADR-0017) is the
standard; its reader is a programmer who knows C++ but not this engine. In
short:

* **Priorities:** correct, then clear, then simple, then fast (measured).
  The repository's conventions come before any general rule.
* **KISS:** one job per function; a long job is a list of named steps. Aim
  for about 60 lines; clang-tidy rejects more than **150 lines** or a
  cognitive complexity above **100**. Return early; no `else` after `return`.
* **DRY:** every constant, format and rule has one definition. Share a
  helper at the third copy (or when two copies must change together), in the
  lowest module both users may depend on.
* **YAGNI:** no parameters, options or interfaces "for later"; delete code
  nothing calls; a CMake target links only the modules it includes.
* **Names and files:** `snake_case` functions, variables and files,
  `PascalCase` types, `kPascalCase` constants, private members end in `_`,
  macros only as `GRIM_*` / `GAME_*`; a parameter has the same name in the
  header and the source. Every file starts with a `//` comment saying what it
  is for. File-local helpers go in an unnamed namespace; a header never says
  `using namespace` (name what it uses: `using grim::Vec3;`).
* **Errors:** runtime code returns `grim::Status` / `grim::Result<T>`
  (`GRIM_TRY` propagates); tools throw their `Error`; `GRIM_ASSERT` is for
  bugs only, never for file, network or user input.
* **Working practice:** read the header comment, the design doc and the tests
  first; reuse before writing; stay in scope; report a problem you notice
  instead of fixing it silently; say what you verified and what you did not.
  `tidy.py --fix` output is a suggestion: read every change it makes.

## Rules that bite

* **Engine subset (ADR-0001):** runtime code (engine/, game/, apps/) has no
  exceptions, no RTTI, no allocating std containers per frame/tick; errors are
  `grim::Status` / `grim::Result<T>`. Tools and tests may use the STL.
* **Determinism (ADR-0006):** `game/shared` uses `grim::det_*` math, seeded
  RNG streams, no mutable globals, no cvar reads. `-ffp-contract=off`; never
  fast-math. Compare simulation state with `grim::bit_equal`.
* **Layering:** `engine/*` never includes `game/*`; `game/shared` never
  includes render/audio/platform/net; `game/server` never includes
  render/audio/platform; `examples/*` use only non-graphical engine modules
  (architecture.md §2, enforced by `check_arch.py`).
* **General-purpose engine (ADR-0016):** the engine names no game
  (`engine-no-game-identity`): identity comes from the project manifest
  `content/game.gdf` (docs/design/projects.md). Map entities are declared
  once in `content/defs/entities.gdf`; `editor/trenchbroom/spellstrike.fgd`
  and `docs/design/entity-catalogue.md` are **generated** from it — edit the
  schema, then `dev.py validate --fix` (docs/design/entity-schema.md). A new
  spawnable class goes into the schema and `kSpawnClasses` in
  `game/server/gw_spawn.cpp` together (unit_game checks both).
* **Scope (ADR-0018, PROJECT_PLAN §5.11 and §19.0):** a phase builds the
  game. Game knowledge (spells, teams, rounds, prices, entity classes, HUD)
  stays in `game/`, `apps/` and `content/`. An engine or tool change must
  still make sense, unchanged, in a game with no spells and no rounds, and it
  needs a game feature of the current phase that uses it. Add no module,
  tool, option or library before its first use; PROJECT_PLAN §19.4 lists what
  is not scheduled and what would bring each item back.
* **Files:** adding a `.cpp` needs no CMake edit (globbed). `_win32/_posix`
  and `_gl/_d3d11` suffixes select platform/backend files; don't use them for
  anything else. Includes are repository-rooted (`"engine/core/log.h"`).
* **Suppressions** (`NOLINT`, `-Wno-*`, pragmas, sanitizer/test skips) need a
  reason in the same comment.
* **Commit trailers:** `Golden-Update: <reason>` for tests/golden/** and
  bench baselines; `QA-Gate-Change: <reason>` for .clang-tidy, .clang-format,
  tools/ci/*.supp, arch_rules.json, cmake/GrimCompilerFlags.cmake,
  tools/ci/check_*.py and deleted fuzz regressions. Never regenerate goldens
  to make a test pass without a reason a reviewer can check.
* **Render test contract:** the client keeps every option, command and cvar
  in [tests/render/README.md §2](tests/render/README.md#2-the-render-test-contract)
  with the same meaning. Cheat-protected ones need `sv_cheats 1`; while
  `r_fixed_time` is set the listen server does not tick.
* **Performance numbers** from CI or this VM are informational; gates are
  measured on the hardware lab (docs/design/hardware-lab.md).
* **Content:** map texture names ≤ 15 characters; source assets in
  `content/`, compiled output in `<build>/base`; never commit build output.
* **Third-party code (ADR-0015):** libraries come from vcpkg, never copied into
  the tree. Pins: `vcpkg.json` (baseline + an override per registry port) and
  the overlay ports in `third_party/vcpkg/ports`; `third_party/VERSIONS.md` lists
  them. A new library needs a manifest entry, a `tp_*` target in
  `third_party/CMakeLists.txt` and its include paths in
  `cmake.third_party_headers` of `tools/ci/arch_rules.json`. Triplets carry the
  sanitizer/fuzz instrumentation, so change them with the flags in
  `cmake/GrimCompilerFlags.cmake`.

## Where things are

| Area | Code | Doc |
|---|---|---|
| Core (memory, containers, cvars, console, GDF) | engine/core | docs/design/core.md |
| Files, packs | engine/fs, tools/pakc | docs/design/fs.md |
| Maps, collision | engine/bsp, engine/collision, tools/grimc | render-world.md, collision.md, grimc.md |
| Renderer | engine/render, shaders/ | render.md, render-world.md, render-models-fx.md |
| Audio | engine/audio | audio.md |
| Networking | engine/net, game/client_net, game/server/sv_net | net.md, netcode.md |
| Simulation, movement, spells | game/shared, game/server | game.md, pmove.md, spells.md |
| Game client | game/client, apps/spellstrike | client.md |
| QA tools | tools/ci, tools/dev.py, tests/ | quality.md, tests/*/README.md |
| Coding standard, terms | .clang-tidy, tools/ci/arch_rules.json | coding-guide.md, docs/glossary.md |
| Projects, manifest, entity schema | engine/core/project, engine/core/entity_schema, tools/defc, content/game.gdf, content/defs/entities.gdf | projects.md, entity-schema.md, engine-generalization.md |
| Engine-only example project | examples/sandbox | examples/sandbox/README.md |

## Subagent Delegation Policy
Subagent delegation is a useful way to get more work done while preserving the parent agent's context window. Subagent delegation is useful and should be used when it would be effective. However, subagent delegation should be cost-conscious. Prefer the least expensive model capable of completing the task reliably. Reasoning effort should generally be set to high for subagents, unless a higher level is necessary.

Model Selection

Haiku 5.5 — Default. Use for the majority of subagent calls. Delegate bounded research, codebase exploration, file analysis, documentation, test writing, straightforward implementation, and other well-defined tasks.

Opus 5.5 — Advanced. Use when a task requires substantial reasoning, complex debugging, cross-file implementation, architectural judgment, or when Haiku is unlikely to succeed reliably. Also use for reviewing and integrating complicated work. Opus is also useful for simple tasks requiring vision or simple creative taste.

Fable 5.2 — Exceptional. Use rarely. Reserve for unusually difficult technical problems, complex architectural decisions, challenging research, complex vision problems, problems requiring complex creative taste, or problems that Opus cannot adequately resolve. Prefer using Fable as an expert advisor who produces an analysis or implementation plan for Opus to execute, rather than assigning it routine implementation work.

## Delegation Rules

Strongly favor Haiku. Escalate to Opus when task complexity or demonstrated failure justifies the additional cost.
Escalate from Opus to Fable only when there is a meaningful capability gap, not merely because a task is important.
Do not use multiple agents when a task is cheaper and easier to complete directly.
Prefer parallel subagents only for genuinely independent tasks.
Keep delegated tasks narrowly scoped. Provide only the necessary context, files, and success criteria.
Avoid redundant agents, unnecessary retries, recursive delegation, and excessive token consumption.
The coordinating agent is responsible for evaluating results, resolving conflicts, integrating changes, and verifying correctness.
Guiding principle: Haiku for volume, Opus for complexity, Fable for exceptional difficulty. Optimize for cost per successfully completed task, not maximum model capability or minimum cost per individual call.
