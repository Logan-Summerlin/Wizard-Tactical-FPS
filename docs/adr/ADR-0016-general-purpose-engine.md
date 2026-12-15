# ADR-0016: Grow Grimoire into a general-purpose engine, incrementally, with SPELLSTRIKE as its first consumer

| | |
|---|---|
| **Status** | Accepted (first increment implemented 2026-12-15) |
| **Date** | 2026-12-15 |
| **Deciders** | Technical director (requested the direction), tools engineer, QA lead |
| **Supersedes** | — |
| **Related** | The *GRIMOIRE — General-Purpose Game Engine & Development Toolkit* plan (summarised and mapped in [engine-generalization.md](../design/engine-generalization.md)); [architecture.md](../design/architecture.md) §2; [projects.md](../design/projects.md); [entity-schema.md](../design/entity-schema.md); ADR-0001 (engine subset), ADR-0006 (fixed tick), ADR-0010 (data-driven spells), ADR-0013 (content formats), ADR-0014 (quality gates) |

## Context

Grimoire was built for one game. By the end of Wave 4 its engine modules were
already game-agnostic in *code* (`engine/*` never includes `game/*`,
`check_arch.py` enforces it), but not in *identity* or *data*:

* `engine/platform` hard-coded the window title, SDL's application name and
  the per-user directory as "Spellstrike";
* nothing described a project: which game a host runs, which engine API it
  targets, its simulation rate and start map were compiled into each app;
* the map entity set existed three times by hand: the TrenchBroom FGD
  (`editor/trenchbroom/spellstrike.fgd`), the spawner's `if/else` chain and its
  fallback values (`game/server/gw_spawn.cpp`), and the docs. Nothing checked
  that they agreed, and nothing checked a map's entities before ericw-tools
  compiled it or the game silently ignored a misspelt key;
* no second program proved that a game could be written on the engine
  without SPELLSTRIKE code.

The general-purpose plan asks for an engine that makes each later game
cheaper (less engine code, less manual work, faster to a tested playable
state) without a rewrite, without relaxing SPELLSTRIKE's budgets, determinism
or competitive integrity, and without speculative abstractions.

## Decision

We will generalise Grimoire **incrementally, where a real consumer needs it**,
keeping SPELLSTRIKE the production driver. Concretely:

1. **The engine names no game.** Hosts pass the project's identity to the
   platform layer (`platform_set_app_name`, `platform_set_user_dir_name`);
   `check_arch.py` rule `engine-no-game-identity` rejects any game name in
   engine code or string literals.
2. **Every project has a versioned manifest**, `game.gdf` at the root of its
   content (`engine/core/project.h`, [projects.md](../design/projects.md)): id,
   name, version, `engine_api`, `content_version`, user directory, start map,
   tick rate, budget profile. Hosts load it through the VFS
   (`engine/fs/fs_project.h`), refuse invalid or foreign data and check the
   engine API window and tick rate. The engine API generation is
   `grim::kEngineApiVersion` (1).
3. **Typed schemas are the single source of truth for definitions**, starting
   with map entities (`engine/core/entity_schema.h`,
   `content/defs/entities.gdf`, [entity-schema.md](../design/entity-schema.md)).
   From the schema we generate the FGD and the entity catalogue (`tools/defc`),
   and with it we validate map sources and compiled maps (`grimc entities`,
   `grimc validate --schema`), the content build and every project's maps
   (`tools/dev.py validate`). Game code registers its classes in a table that
   a unit test compares with the schema, class set and defaults alike. Editor
   metadata never grants network visibility or authority.
4. **Reuse is proved continuously by a second project**, `examples/sandbox`,
   which links only non-graphical engine modules; rules `layer-example-*` and
   `link-examples-engine-only` fail the build if it ever reaches into `game/`.
5. **Layout.** `game/` stays SPELLSTRIKE's project directory (moving it to
   `games/spellstrike/` would churn every path, tool and doc for no behaviour);
   example and future projects live under `examples/`. The plan's `sdk/` and
   `framework/` layers are created when the second consumer of a shared
   gameplay primitive exists, not before (the sandbox's spawn table and
   `collision_data_from_bsp` are the first candidates, see the roadmap).
6. **Unchanged:** C++20 engine subset, static linking of registered game
   modules (no dynamic modules, no scripting VM), the 64 Hz SPELLSTRIKE
   profile, the QA toolchain and gates of ADR-0014. New checks extend them.

The mapping of every section of the plan to *done / existing / adjusted /
deferred* lives in [engine-generalization.md](../design/engine-generalization.md)
and is updated with each increment.

## Consequences

### Positive

* A typo in a map key, a wrong choice value, a dangling `target` or an
  entity the game does not know now fails `grimc entities` before the map is
  compiled, in CI and in `build_content.py`, with `file:line`.
* The FGD, the catalogue and the game cannot drift apart: the FGD and the
  catalogue are generated and drift-checked, and `unit_game` compares the
  schema with the spawn table and its fallback values.
* A new project gets its identity, user directory, validation, editor
  definitions and CI checks by writing two GDF files and one `Project(...)`
  entry; the sandbox is the template.
* Two new parsers of untrusted text got fuzz targets (`project`,
  `entity_schema`) from day one.

### Negative

* Start-up order of the hosts changed: the base directory is mounted before
  the user directory so `game.gdf` can name it. Mitigation: the user
  directory is still mounted on top, the names and paths are unchanged for
  SPELLSTRIKE, game data without a manifest falls back to the built-in
  identity, and smoke (8/8) and the render regression (49/49) pass.
* Two more generated files to keep current. Mitigation: `dev.py validate
  --fix` regenerates them; a unit test and CI fail with the command to run.
* The schema duplicates the spawner's clamp ranges as `min`/`max` for
  validation. The spawner still clamps (it never trusts content), so a range
  edited on one side only produces a validation warning, not wrong
  behaviour; moving the spawner to read ranges from the schema is a roadmap
  item.

## Alternatives considered

| Option | Why not |
|---|---|
| Restructure first (`engine/ sdk/ framework/ games/`), then extract | Months of churn with no consumer to validate the abstractions; the plan itself says not to rewrite working subsystems to make them look generic |
| Schema in C++ (registered descriptors), FGD exported by a tool linking the game | Tools must not use game internals (`layer-tools`); data in GDF is readable by every tool, the runtime and a future editor alike |
| Keep the FGD hand-written and add a consistency test only | Three sources of truth remain; the generator is ~300 lines and reproduced the existing FGD byte for byte |
| Validate map entities in a Python tool | Two validators would drift; the C++ validator is shared by grimc, defc's users, the sandbox's loader and the fuzz target |
| Dynamic game modules / stable binary ABI now | No consumer needs it; static registration is simpler and keeps whole-program warnings and sanitizers |

## Phase 0 evidence and validation

* The FGD generated from `content/defs/entities.gdf` is byte-identical to the
  previous hand-written file apart from its 3-line GENERATED header.
* Every map in the repository (4 content maps, 7 test maps) passes the schema
  with 0 errors and 0 warnings; the 4 compiled maps pass `grimc validate
  --schema`.
* `unit_game` (`spawn_schema_test`): the schema declares exactly the spawned
  classes, and 17 spawner fallbacks equal the schema defaults.
* The sandbox compiles through the same `grimc` bridge and runs to the end
  (4/4 coins in 944 ticks at 64 Hz) with no `game/` code linked.
* Fuzzing: `project` and `entity_schema`, 120 s each plus corpus merge,
  7.8 million executions in all, 0 findings.

## Revisit triggers

* A second consumer needs a gameplay primitive that today lives in
  `game/shared` or `game/server` (controllers, projectiles, triggers and
  movers, inventory): create `framework/` for it (roadmap §4).
* A project needs a tick rate other than 64 Hz in a host that runs the
  SPELLSTRIKE simulation: the host check rejects it until a profile is
  supported and tested.
* `grimc validate` budgets (light floor, map size, lightmap pages, entity
  count) become wrong for a project: move them into a manifest budget
  profile (roadmap §11).
* The engine API generation is bumped: record what changed and which
  manifests must update.

## References

* [engine-generalization.md](../design/engine-generalization.md) — plan-to-repository roadmap
* [projects.md](../design/projects.md), [entity-schema.md](../design/entity-schema.md), [entity-catalogue.md](../design/entity-catalogue.md)
* [examples/sandbox/README.md](../../examples/sandbox/README.md)
