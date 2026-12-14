# ADR-0010: Data-driven spells (GDF) composed from C++ primitives, no scripting VM in the simulation

| | |
|---|---|
| **Status** | Accepted |
| **Date** | 2026-12-14 |
| **Deciders** | Technical director, gameplay engineer, game designer |
| **Supersedes** | — |
| **Related** | [PROJECT_PLAN §10](../PROJECT_PLAN.md#10-spell-system-architecture); [spell-list-v1.md](../design/spell-list-v1.md); [core.md §8](../design/core.md#8-gdf-grimoire-definition-format); [formats.md §7](../design/formats.md#7-gdf-definitions); ADR-0006, ADR-0007 |

## Context

The arsenal has about 30 items and 4 signature spells per side, and balance
will change weekly during playtests. Designers must tune and create spells
without engineering help, with hot reload. The same definition must drive the
server's authoritative logic, the client's prediction and the cosmetic effects,
so they cannot drift. Simulation code must stay deterministic and fast
(ADR-0006): ten players, twelve minions and sixty projectiles in ≤ 2 ms per
tick. Modders will later ship their own items.

## Decision

* **Items, spells, archetypes, modes, economy, materials, surfaces, sounds,
  sprites and light styles are defined in GDF** (Grimoire Definition Format),
  a small brace-and-list text format with comments, parsed by
  `engine/core/gdf.h` into an arena-backed document, with
  `file:line: message` errors and hostile-input limits.
* A spell is a **composition of a fixed set of C++ effect primitives**
  (§10.3): `Hitscan`, `Projectile`, `Beam`, `Cone`, `Thrown`, `AreaField`,
  `Explosion`, `Summon`, `Barrier`, `Blink`, `Familiar`, `ApplyStatus`,
  `Reveal`, `Impulse`, plus client-only cosmetic hooks (`fx`, `sound`,
  `dlight`, `decal`, `tracer`, `screen_shake`).
* **Elemental interactions are tag rules** between fields and impacts
  (`fire` vs `frost`, `fog` vs `blast`), in one table, never special cases in
  individual spells.
* **No scripting VM runs in the simulation.** New behaviour that the
  primitives cannot express becomes a new primitive or a new parameter, reviewed
  as code. (UI and tools may use scripting later; the tick never does.)
* Definitions are loaded at map start, validated (schema, references, economy
  sanity) and **hashed into the gamestate**, so client and server provably run
  the same numbers; dev builds hot-reload them.
* Spread and drift randomness comes from the seeded stream
  `(match_seed, player, command_number)` (ADR-0006).

## Consequences

### Positive

* Designers iterate on numbers without builds; the Spell Workbench (§10.6) can
  write values back to GDF.
* Prediction, server logic and effects read one definition: no drift.
* Primitives are small, testable and deterministic; the damage model gets unit
  tests (§18.1), and the design team's calculators
  ([ttk-tables.md](../design/ttk-tables.md)) read the same numbers.
* Mods can add items within the primitive set without native code.

### Negative

* Truly new mechanics need engineering time. Mapping the v1 arsenal already
  found five gaps (melee hull and backstab, a directional `Guard` status, the
  flash selector, draw-time scaling, missing numbers;
  [spell-list-v1.md §9](../design/spell-list-v1.md#9-gaps-found-while-mapping-items-to-primitives)).
* GDF needs its own validator and documentation; there is no off-the-shelf
  editor support beyond syntax highlighting.
* Definition hashes make every balance change a content version change for
  servers and demos.

## Alternatives considered

| Option | Why not |
|---|---|
| Lua (or another VM) per spell | Garbage collection and interpreter cost on the tick; determinism and prediction across client and server become hard to guarantee; a larger attack surface for mods. |
| Hard-coded C++ per item | Every balance change needs an engineer and a build; client and server copies can drift. |
| JSON or YAML | No comments (JSON) or a large, ambiguous grammar (YAML); verbose for designers; we would still validate a schema. |
| Visual node graphs | Tooling cost far above a 30-item arsenal's needs; hard to diff and review. |

## Phase 0 evidence and validation

* `engine/core/gdf.h` / `gdf.cpp` implement the parser, with unit tests in
  `tests/unit/core/`.
* `content/defs/items.gdf` defines the v1 arsenal. `tools/design/arsenal.csv`
  is the design team's copy, and `tools/design/check_arsenal.py` reports
  **0 mismatches** between them
  ([spell-list-v1.md §10](../design/spell-list-v1.md#10-data-consistency-with-the-runtime-definitions)).
* Every v1 item maps to primitives in [spell-list-v1.md](../design/spell-list-v1.md).
* **Spike D** (Phase 0): Fireball and a lightning bolt built from GDF
  definitions in the gray-box map.

## Revisit triggers

* More than a third of new items in a content drop need new primitives.
* Definition-driven code measurably exceeds the 2 ms tick budget.
* The modding community needs behaviour that the primitives cannot express
  (consider a sandboxed, non-simulation scripting layer then).

## References

* PROJECT_PLAN §10 (spell system), §9.6–9.13 (combat numbers).
