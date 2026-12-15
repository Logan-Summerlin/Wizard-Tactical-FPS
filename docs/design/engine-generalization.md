# Engine generalization: the plan, mapped onto this repository

| | |
|---|---|
| **Status** | Increment 1 implemented 2026-12-15; living document, updated with each increment |
| **Owners** | Technical director, tools engineer, QA lead |
| **Decision** | [ADR-0016](../adr/ADR-0016-general-purpose-engine.md); what the roadmap schedules of it: [ADR-0018](../adr/ADR-0018-roadmap-scope.md), [PROJECT_PLAN §19.0](../PROJECT_PLAN.md#190-scope-rules-for-every-phase) |
| **Source** | *GRIMOIRE — General-Purpose Game Engine & Development Toolkit* (final high-level synthesis; builds on PROJECT_PLAN §§4–5, 16–19, the QA principles and the QA plan) |
| **Related** | [projects.md](projects.md), [entity-schema.md](entity-schema.md), [architecture.md](architecture.md), [quality.md](quality.md), [examples/sandbox/README.md](../../examples/sandbox/README.md) |

The plan's goal: each successive game on Grimoire needs less new engine code,
less manual labour and less time to a tested, playable state — without a
rewrite, without relaxing SPELLSTRIKE's budgets, determinism or competitive
integrity, and without speculative abstractions. This page says, section by
section, what of the plan is **done**, what this repository **already had**,
what was **adjusted** for this repository, and what is **deferred** (with the
trigger that should start it).

## Increment 1 (2026-12-15) in one paragraph

The engine no longer names a game (identity comes from the host); every
project has a strict, versioned manifest (`game.gdf`); map entities are
declared once in a typed schema from which the TrenchBroom FGD and an entity
catalogue are generated and against which every map is validated, in the
content build, in `dev.py validate` and in CI; the game's spawner is a
registered class table that tests compare with the schema; and a second,
engine-only project (`examples/sandbox`) is compiled through the real map
pipeline and played to the end in CI. Commits `5b320bc`, `8ec54a1`,
`69a212d`, `bc415de` (review fixes) and the docs commit after them.

## §1–2 Vision and principles

Adopted as the direction (ADR-0016). Two principles drive what was built
first: **one source of truth** (the schema) and **extract when a real
consumer needs it** (the sandbox is that consumer).

## §3 Architecture and dependency boundaries

| Plan | Status |
|---|---|
| `engine/` game-independent | **Already** for code (`link-engine-no-game`, layering); **done** for identity: rule `engine-no-game-identity`, `platform_set_app_name` / `platform_set_user_dir_name` |
| `games/` for projects | **Adjusted**: `game/` + `apps/` + `content/` stay SPELLSTRIKE's project (a move would churn every path for no behaviour); new projects live in `examples/` |
| `sdk/`, `framework/` layers | **Deferred** until a primitive has two consumers (trigger: ADR-0016 revisit triggers). First candidates: `collision_data_from_bsp` (`game/shared/world_collision.cpp`, re-implemented in 4 lines by the sandbox) and the spawn-table pattern (`gw_spawn.cpp`, `sandbox_world.cpp`) |
| `tests/`, `examples/`, `docs/` | `examples/` **added** with its own `check_arch` components, layering (`layer-example-*`) and link bans (`link-examples-engine-only`) |
| Simulation/presentation separation; server without presentation | **Already** (`link-headless-no-client`, `game/shared` rules) |
| C++20 subset, CMake/Ninja, SDL3, sokol_gfx, miniaudio, BSP/PVS/lightmaps | **Already**; runtime token rules now also cover `examples/**` |

## §4 Generalize the existing SPELLSTRIKE systems

| Current design | Status |
|---|---|
| Hardcoded `EntityType` | **Partly**: map classes are now registered (`kSpawnClasses`) and declared in the schema with stable class names. The `EntityType` enum stays: it is replicated (`EntityState`) and recorded in demos, so registered type ids need a protocol and GDEM version bump; **deferred** until a second game shares the simulation |
| Spell effects and costs | **Already** data-driven (ADR-0010, `items.gdf`); generic actions/abilities **deferred** (no second consumer) |
| `pmove`, controllers | **Deferred**. The sandbox has its own 30-line controller; pmove keeps its goldens and mutation scores |
| `UserCmd`, snapshots, netfields | **Already** table-driven (`net_fields.h`); versioned command schemas **deferred** |
| Sunder rounds, teams, economy | **Already** data in `modes.gdf`/`economy.gdf`; a modes framework **deferred** |
| Minion and bot logic | **Deferred** |
| Relevancy and fog of war | **Deferred** (game-owned security policy, unchanged) |
| HUD, team colours | **Deferred** |
| Tactical annotations in `grimc` | **Partly**: `grimc` validates entities against a project's schema (`grimc entities`, `validate --schema`); registered compiler extensions **deferred** |
| Fixed limits and budgets | **Partly**: `budget_profile` in the manifest (informational). Found by the sandbox: `grimc validate` applies SPELLSTRIKE's budgets (light floor, 48 MB, 8 pages, 512 entities) to every map — move them into per-project budget profiles **(next)** |
| SPELLSTRIKE launch targets and paths | **Done** for identity and user paths (manifest); a generic host executable **deferred** (each project has its own small host; the sandbox host is 90 lines) |

The 64 Hz SPELLSTRIKE profile is unchanged; hosts refuse a manifest with
another rate.

## §5 Entity and gameplay architecture

| Plan | Status |
|---|---|
| Type registry, declarative entity definitions | **Done** for map entities: registered spawn table + schema |
| One schema → FGD, inspector, validation, API catalogue, serialization | FGD, validation and catalogue **done** (`defc`, `grimc`); inspector widgets and serialization descriptors **deferred** (no inspector yet; netfields are hand-written tables) |
| Replicated/persisted fields explicitly opted in | **Already** (netfields); the schema grants no network visibility (ADR-0016) |
| Typed events, timers, conditions, actions | **Deferred**: maps use `target`/`targetname` (checked: dangling targets are errors). Trigger: the first designer-built sequence the current movers/triggers cannot express |
| Gameplay framework (controllers, damage, projectiles, ...) | **Deferred** (see §3) |
| GDF for data, C++ for behaviour, no scripting VM | **Already**, kept |
| Statically linked registered modules | **Already**, kept |

## §6 Standard game projects and developer API

| Plan | Status |
|---|---|
| Versioned `game.gdf` manifest | **Done** ([projects.md](projects.md)): identity, versions, engine API, user dir, start map, tick rate, budget profile; strict parser, fuzzed |
| `code/{shared,server,client}`, `content/`, `config/`, `tests/`, `docs/` | **Adjusted**: the sandbox uses `code/`, `host/`, `content/`, `editor/`; SPELLSTRIKE keeps its layout |
| Select only needed modules | **Already** at link level (the sandbox links four engine modules) |
| Common hosts, templates | **Deferred**; `examples/sandbox` is the template (README, *Making another project*) |
| Intent-level public API with explicit errors | **Already** the engine's style (`Status`/`Result`, documented headers) |
| `.gpk`, VFS overrides, cvars, hot reload | **Already**; the manifest is read through the VFS, so packs and game directories can override it |

## §7 Auxiliary programs and content pipeline

| Tool | Status |
|---|---|
| `grimc` | **Already** (bridge, convert, info, validate, `--fast`); **added** `entities` and `validate --schema` |
| `texc`, `modelc`, `pakc` | **Already** |
| `sndc` | **Deferred** (sounds are copied as WAV; no conversion needed yet) |
| `defc` / schema exporter | **Done** (new C++ tool: `check`, `fgd`, `catalogue`, `manifest`) |
| TrenchBroom integration | FGD now **generated**; game config, compile and engine profiles **already** exist |
| Blender add-on, object/event workbench, runtime inspector | **Deferred** (no consumer yet; console, `net_graph`, `r_speeds`, `world_stats`, `mem_report` exist) |
| Project CLI | **Partly**: `dev.py validate` is project-aware (`PROJECTS`); `new`, `run`, `assets`, `package` **deferred** |
| Source vs compiled assets; cached, invalidated builds | **Already** (`build_content.py` stale checks; compiled packs are CI artifacts) |

## §8 Unified development and verification interface

`tools/dev.py` stays the one entry point. **Added** `validate [--fix]`
(manifest, schema, generated FGD/catalogue, map entities for every project;
part of `verify`). **Already**: `build lint test test-sanitize test-tsan
test-render test-replay test-fuzz benchmark profile coverage verify`, JSON
reports, `--dry-run`. **Deferred**: `new`, `run`, `assets`, `package`.

## §9 Coding standards, linters and architectural gates

All gates of ADR-0014 **already** in place and unchanged. **Added**:
`engine-no-game-identity`; the `examples/` components, layering and link ban;
`examples/` in format, tidy, suppressions and coverage. The plan's
*content/contracts* checks: schema checks, generated-file drift, manifest
versions and map references **done** (`dev.py validate`, `unit_defc`,
`unit_grimc`); asset budgets per project **next** (§4 budgets row).

## §10 Automated test architecture

doctest and `grim_bench` **already**. **Added**: module contract tests
(`spawn_schema_test`: schema classes == spawn table, spawner fallbacks ==
schema defaults; `unit_sandbox`), auxiliary-tool tests (`unit_defc`,
`unit_grimc` entity checks: every repository map passes with 0 warnings),
parser tests (`project_test`, `entity_schema_test`, `project_fs_test`) and
fuzz targets `project` and `entity_schema` with merged corpora.

## §11 Replay, visual QA, runtime safety and performance

**Already** in place (replay goldens and hashes, render regression on
llvmpipe, ASan/UBSan/TSan, lab-only performance gates). Increment 1 was
checked with them: replay 5/5 scenarios + 2/2 demos, smoke 8/8, render
49/49, ctest 49/49 on GCC and under ASan + UBSan. Per-project budget profiles: **deferred** (§4).

## §12 Continuous integration and release gates

Presets **already** match the plan. **Added** to the `content` job: `dev.py
validate`, `grimc validate --schema` on compiled maps, and the sandbox end to
end (compile, validate, run to completion).

## §13 Independent review and test integrity

**Already** the process of ADR-0014 / quality.md (outside CI). Increment 1
was reviewed by a fresh-context reviewer before merge: 10 findings, all fixed
with regression tests in `bc415de` ([session summary](../status/2026-12-15-engine-generalization-summary.md#review-round)).

## §14 Documentation and SDK usability

**Added**: ADR-0016, [projects.md](projects.md), [entity-schema.md](entity-schema.md),
the generated [entity-catalogue.md](entity-catalogue.md), this roadmap,
`examples/sandbox/README.md`; updated architecture.md, quality.md, CLAUDE.md,
the design and ADR indexes, `tests/fuzz/README.md`, the TrenchBroom README.
`AGENTS.md` **adjusted**: CLAUDE.md is the agent guide (one file, no
duplicated policy).

## §15 Implementation order

| Stage | Status |
|---|---|
| A. Boundaries + QA-1 | QA-1 **already** done; boundaries **done** (identity, examples rules) |
| B. Reusable foundation | Manifest, schema, registry pattern, editor fixtures **done**; exit gate *"a small sandbox loads and runs without SPELLSTRIKE-specific engine dependencies"* **met** (`examples/sandbox`, in CI). Generic hosts **deferred** |
| C. Gameplay + QA-2 | QA-2 **already** done; shared gameplay primitives **deferred** |
| D. Toolchain | `defc`, generated FGD/catalogue, content validators **done**; workbench, inspector, packaging CLI **deferred** |
| E. Prove reuse | **Minimal proof done** (sandbox). An arena FPS and a dungeon/adventure reference game are the next consumers that should drive `framework/` |
| F. SDK stabilization | **Deferred**: `kEngineApiVersion` 1 exists as the hook for the version policy |

## §16 Measures of success

Recorded for increment 1: the sandbox needed **0 lines in `game/`** and its
own code is two small files (rules, host); a new project gets validation,
editor definitions and CI checks from two GDF files and one `PROJECTS` entry.
Tracking of *engine edits per game* and *time to playable prototype* starts
with the next reference game.

## Next increments (proposed order)

The project plan schedules an increment only when a game feature of the
current phase pulls it, or when it removes game-specific names or numbers
from a general tool (ADR-0018). By that rule items 1 and 4 are in Phase 2 of
[PROJECT_PLAN §19.1](../PROJECT_PLAN.md#191-phases); item 2 goes with the next
change to the spawner; items 3 and 5 and further reference games wait for a
second project ([§19.4](../PROJECT_PLAN.md#194-not-scheduled)).

1. Per-project budget profiles for `grimc validate` (and the lab), named by
   `budget_profile` (found by the sandbox).
2. Spawner reads fallbacks and clamps from the schema at map load (removes
   the remaining duplication; needs a replay run, values are equal today).
3. Move `collision_data_from_bsp` into the engine and start `framework/` with
   the registered spawn-table helper, when the next reference game starts.
4. Typed schemas for the other definition files (`items.gdf`, `fx.gdf`,
   `materials.gdf`, `sounds.gdf`), reusing `entity_schema`'s value checks.
5. `dev.py new <id>` from the sandbox template; `dev.py run`/`package`.
