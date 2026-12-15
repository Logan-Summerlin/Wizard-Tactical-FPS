# ADR-0018: The roadmap builds the game; engine and tool work is pulled by need, and no native map compiler is scheduled

| | |
|---|---|
| **Status** | Accepted; the last sentence of decision 7 (Recast added in Phase 3 with the first minion) is superseded by [ADR-0019](ADR-0019-offline-mvp.md) (2026-12-15): Recast comes with the offline MVP, pulled first by bots |
| **Date** | 2026-12-15 |
| **Deciders** | Technical director (requested the direction), tools engineer, producer |
| **Supersedes** | ADR-0005, the "Phase 3: the native `grimc` replaces the bridge" step of its **Decision** and its first revisit trigger (the rest of ADR-0005 stands: BSP, PVS, lightmaps, `.gbsp` and the ericw-tools bridge) |
| **Related** | [PROJECT_PLAN §5.11, §14.5, §18.5, §19](../PROJECT_PLAN.md#190-scope-rules-for-every-phase); [ADR-0016](ADR-0016-general-purpose-engine.md) (general-purpose engine); [ADR-0017](ADR-0017-coding-guide.md) (coding guide, YAGNI); [ADR-0015](ADR-0015-vcpkg-dependencies.md) (libraries); [engine-generalization.md](../design/engine-generalization.md); [grimc.md](../design/grimc.md) |

## Context

The project plan was written before any code existed. Since then three things
changed.

* **The engine became general-purpose** (ADR-0016). `engine/` names no game,
  projects describe themselves in a manifest, and a second project
  (`examples/sandbox`) is built on the engine alone in CI. The plan still
  described the engine and the game as one thing, and its roadmap mixed game
  features with engine features in one list.
* **The coding guide made "build what is needed now" a rule** (ADR-0017,
  [coding-guide.md](../design/coding-guide.md) §5). Enacting it removed 106
  functions that nothing called and the CMake links to modules that a target
  did not include.
  The roadmap, however, still scheduled modules, tools and libraries that no
  current feature needs.
* **The ericw-tools bridge works.** ADR-0005 introduced it as a temporary path
  until a native compiler replaced it in Phase 3. Today `grimc` drives
  ericw-tools for every map, converts the result into our own `.gbsp` format,
  builds the collision brushes and the light grid itself, and checks the
  result with the engine's own loader ([grimc.md](../design/grimc.md)). The
  native compiler would be our own CSG, BSP, portal, visibility and radiosity
  code plus the Embree library: a large body of new code whose output is what
  the bridge already delivers.

Two failures are possible from here. The game's needs could leak into the
engine (a spell name in the renderer, a round rule in the map compiler), which
would undo ADR-0016. Or the codebase could grow ahead of its use (tools,
layers and libraries "for later"), which is the cost ADR-0017 set out to stop.
The roadmap is where both are decided, so the roadmap needs written rules.

## Decision

1. **Each phase builds the game.** From Phase 2 on, a phase's deliverables are
   SPELLSTRIKE features, content and things a player, designer, level designer
   or server operator uses. Engine work is never a deliverable on its own
   (PROJECT_PLAN §19.0, rule 1).
2. **Engine and tool work is pulled by a game need of the current phase and is
   built in general form.** The test is: *would this change still make sense,
   unchanged, in a game with no spells and no rounds?* If not, it belongs in
   `game/`, `apps/` or `content/`, or it is split into a general part and a
   game part (§5.11, §19.0 rule 2). The roadmap lists each engine item next to
   the game feature that pulls it (§19.1, second table).
3. **The engine is not narrowed.** No phase removes an engine capability or
   fixes one to SPELLSTRIKE's value. Where a general tool still carries this
   game's names or numbers, the next phase that touches it moves them into the
   project's files. Known today: `grimc validate` has SPELLSTRIKE's budget
   limits as its defaults (`tools/grimc/gbsp_report.h`) and a list of this
   game's spawn class names (`tools/grimc/gbsp_report.cpp`). Phase 2 moves
   both into the budget profile and the entity schema.
4. **Nothing before its first use.** No module, library, tool, option, file
   format or abstraction is added for a later phase. A library enters
   `vcpkg.json` in the change that first calls it (ADR-0015 says how).
5. **Reuse first.** To deliver a feature, try in this order: data in an
   existing definition file, an existing engine module, an existing library or
   external tool, new code. New code that duplicates a working external tool
   needs an ADR.
6. **Growth is measured at every gate.** The gate report lists the size of the
   first-party code and its change since the previous gate, every new module,
   tool and library with its first user, every engine change with the need
   that pulled it, and the result of the unused-code scan. Anything without a
   user is removed before the gate passes (§18.5).
7. **No native map compiler is scheduled.** The ericw-tools bridge is the map
   pipeline for 1.0. `grimc` keeps its present job: drive the external
   compilers, convert to `.gbsp`, and validate. Embree is not added. Recast is
   added in Phase 3 for the navmesh lump, with the first minion.
8. **These items are not scheduled either**, and each has a written condition
   in PROJECT_PLAN §19.4: the `sndc` sound compiler, a Blender add-on,
   in-engine editors (Dear ImGui), the Clay layout library, a master server
   and back-end services of our own, the Seer Relay, zstd patches, HRTF audio,
   a Metal backend, a scripting VM, and the `framework/` and `sdk/` layers
   with further example games. When a condition is met, the item enters the
   phase table with its reason.

## Consequences

### Positive

* The engine stays reusable: every engine change has passed the boundary test,
  and the sandbox project in CI fails if the engine stops working without the
  game.
* The codebase grows only with the game. The largest single piece of planned
  new code (the native compiler) and one library (Embree) are avoided, and
  the smaller tools and libraries of §19.4 wait for a real need.
* A reviewer can check a phase's scope against a table instead of judging each
  idea from scratch.
* Level designers keep one compile path. ADR-0005 expected two paths whose
  lighting had to be kept alike until Phase 3.

### Negative

* The map pipeline depends on an external GPL program for good. Mitigation:
  the version is pinned and fetched by `tools/fetch_tools.py`, it runs as a
  separate process and is never linked, and `.gbsp` is our own format, so the
  converter is the only code that knows the external one.
* The bridge's limits stay: texture names of at most 15 characters in a flat
  namespace, and `light` and `vis` output that is not bit-for-bit
  reproducible (open decision D-28 covers map identity).
* Lighting features are limited to what ericw-tools' `light` produces, plus
  what the converter can add. A feature beyond that reopens this decision.
* Some tools that artists and designers might like (a Blender add-on, an
  in-game spell editor) arrive later than the first plan said, or not at all.
  The conditions in §19.4 are meant to be met quickly when the pain is real:
  each names a measurement or a finding at a gate.
* The gate report gets longer by one section.

## Alternatives considered

| Option | Why not |
|---|---|
| Keep the plan as written (native compiler in Phase 3, all tools scheduled) | It schedules a large amount of code with no present user. That contradicts ADR-0017, and it spends Phase 3 engineering time on a tool instead of on the Sunder slice |
| Build the native compiler later, on a fixed date (Phase 5) | A date is not a need. If the bridge still delivers what the maps need, the work is still unjustified; if it does not, the conditions bring the work back earlier |
| Remove the possibility entirely (decide "never") | The conditions are real: a missing lighting feature, compile times, or a licence problem would each justify the work |
| Split the repository into an engine repository and a game repository now | The boundary is already checked by tools in one repository. A split adds versioning and release work with no second team to serve; it can follow when a second production game exists |
| Put all planned engine features into the engine first ("finish the engine, then build the game") | This is how engines grow features no game uses. ADR-0016 already chose extraction on real need |

## Phase 0 evidence and validation

* Every committed map compiles through the bridge in the content build and in
  CI, and each `.gbsp` passes the engine's loader before it is written
  ([grimc.md](../design/grimc.md) §5).
* The render regression (49 reference images), the replay goldens and the
  timedemo benchmarks all run on bridge-compiled maps.
* `examples/sandbox` compiles its own map through the same pipeline with its
  own entity schema, which shows the pipeline is not tied to SPELLSTRIKE.
* What is not measured yet: the compile time of a final-quality launch map.
  The first one is Ashford Keep in Phase 3, and its full compile time is
  recorded in that gate report against the 10-minute condition.

## Revisit triggers

* The game needs a lighting or visibility feature that ericw-tools cannot
  produce and the converter cannot add.
* A full-quality compile of a launch map takes more than 10 minutes on a
  workstation.
* A licence or maintenance problem stops us from giving modders ericw-tools as
  a separate program, or a new release changes the output we depend on and no
  pinned release remains usable.
* A gate report shows engine changes that no listed game need pulled, or game
  names in engine code: the rules are not working and need a stronger check.
* A second production game starts on Grimoire: review rule 1 (one game per
  roadmap) and the `framework/` condition of ADR-0016.

## References

* [PROJECT_PLAN §5.11](../PROJECT_PLAN.md#511-the-enginegame-boundary),
  [§14.5](../PROJECT_PLAN.md#145-map-build-pipeline),
  [§18.5](../PROJECT_PLAN.md#185-codebase-health-at-every-gate),
  [§19.0](../PROJECT_PLAN.md#190-scope-rules-for-every-phase),
  [§19.4](../PROJECT_PLAN.md#194-not-scheduled)
* [ADR-0005](ADR-0005-bsp-pvs-lightmaps.md), [ADR-0016](ADR-0016-general-purpose-engine.md),
  [ADR-0017](ADR-0017-coding-guide.md)
* [coding-guide.md](../design/coding-guide.md) §5 (YAGNI)
