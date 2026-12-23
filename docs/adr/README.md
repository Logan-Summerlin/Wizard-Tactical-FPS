# Architecture Decision Records

An Architecture Decision Record (ADR) captures one significant decision: the
context that forced it, what was decided, what it costs, what else was
considered and what would make us revisit it. ADRs are short, numbered and
never rewritten; a changed decision gets a new ADR that supersedes the old one.

PROJECT_PLAN §4.6 asks for the plan's major choices to become ADR-0001 through
ADR-0012 in Phase 0. Content formats turned out to deserve their own record, so
there are thirteen. **All of them must be Accepted, with their deciders listed,
for the Phase 0 gate** (§19.1, "all ADRs signed").

## Index

| ADR | Title | Status | Date |
|---|---|---|---|
| [0000](ADR-0000-template.md) | Template | — | — |
| [0001](ADR-0001-cpp20-engine-subset.md) | C++20 "engine subset" as the implementation language | Accepted | 2026-12-14 |
| [0002](ADR-0002-custom-engine.md) | Build a custom engine (Grimoire) instead of licensing one | Accepted | 2026-12-14 |
| [0003](ADR-0003-sdl3-platform-layer.md) | SDL3 as the platform layer | Accepted | 2026-12-14 |
| [0004](ADR-0004-sokol-gfx-rhi.md) | sokol_gfx RHI: D3D11 on Windows, GL 4.1 core elsewhere; sokol-shdc shaders | Accepted | 2026-12-14 |
| [0005](ADR-0005-bsp-pvs-lightmaps.md) | Brush-based BSP + PVS + baked lightmaps; .gbsp and the ericw-tools bridge | Accepted | 2026-12-14 |
| [0006](ADR-0006-fixed-tick-simulation.md) | Fixed 64 Hz simulation tick with variable-rate rendering | Accepted | 2026-12-14 |
| [0007](ADR-0007-authoritative-server-netcode.md) | Authoritative server, snapshots, prediction and lag compensation | Accepted | 2026-12-14 |
| [0008](ADR-0008-transport-abstraction.md) | Transport abstraction: ENet and loopback now, GameNetworkingSockets for release | Accepted | 2026-12-14 |
| [0009](ADR-0009-miniaudio-mixer.md) | miniaudio with a custom mixer and spatialiser | Accepted | 2026-12-14 |
| [0010](ADR-0010-data-driven-spells.md) | Data-driven spells (GDF) composed from C++ primitives, no scripting VM in the simulation | Accepted | 2026-12-14 |
| [0011](ADR-0011-memory-budgets.md) | Memory model and enforced budgets (640 MB ceiling) | Accepted | 2026-12-14 |
| [0012](ADR-0012-build-ci-testing.md) | Build system, vendored dependencies, CI and testing strategy | Accepted | 2026-12-14 |
| [0013](ADR-0013-content-formats-and-packs.md) | Content formats and packs (.gtex, .gmdl, .gpk) and the content build | Accepted | 2026-12-14 |
| [0014](ADR-0014-quality-gates.md) | Quality gates, change control and the Definition of Done | Accepted | 2026-12-15 |
| [0015](ADR-0015-vcpkg-dependencies.md) | Third-party dependencies through vcpkg instead of vendoring (supersedes the vendoring part of 0012) | Accepted | 2026-12-15 |
| [0016](ADR-0016-general-purpose-engine.md) | Grow Grimoire into a general-purpose engine incrementally: project manifests, typed entity schemas, an engine-only example project | Accepted | 2026-12-15 |
| [0017](ADR-0017-coding-guide.md) | One coding guide for the repository, adapted from a general C++20 guide and kept by tools (function size, naming, macros, headers) | Accepted | 2026-12-15 |
| [0018](ADR-0018-roadmap-scope.md) | The roadmap builds the game; engine and tool work is pulled by need and stays general; no native map compiler is scheduled (supersedes the Phase 3 compiler step of 0005) | Accepted | 2026-12-15 |
| [0019](ADR-0019-offline-mvp.md) | Build an offline MVP first: Sunder 5v5 against bots on one map with final layout and temporary art, shipped as a downloadable playtest build (supersedes the Recast timing in decision 7 of 0018) | Accepted | 2026-12-15 |
| [0020](ADR-0020-static-runtime-release-packages.md) | Link the C and C++ runtimes statically into release packages (`GRIM_STATIC_RUNTIME`: `/MT` and `x64-windows-static` on Windows, `-static-libstdc++` on Linux), so a playtest build needs no redistributable | Proposed | 2026-12-15 |
| [0021](ADR-0021-online-play.md) | Online play with a friend | Accepted for implementation | 2026-12-20 |
| [0022](ADR-0022-prealpha-spellcraft.md) | The pre-alpha "Spellcraft": spells composed from new primitives (not renamed guns) with the MVP's stop-to-cast aiming kept, five rule-checked maps, light and dark team schemes with a value rule, memory measured on every map | Accepted | 2026-12-21 |

Design-level decisions that are not architectural (rules, balance, business)
are tracked in [docs/design/open-decisions.md](../design/open-decisions.md).
When one of them has lasting technical consequences it also gets an ADR here.

## When to write an ADR

Write one when a decision:

* is expensive to reverse (a language, a library, a file format, a protocol);
* crosses module boundaries or changes the module contract in
  [docs/design/architecture.md](../design/architecture.md);
* changes a budget, a platform floor or a third-party licence;
* is asked for by the plan, a gate review or the technical director.

Bug fixes, refactors inside one module and tuning values do not need one.

## Process

1. **Propose.** Copy [ADR-0000-template.md](ADR-0000-template.md) to
   `ADR-NNNN-short-title.md` with the next free number. Set the status to
   **Proposed**, fill in every section and list the deciders by **role**, not
   name (technical director, rendering engineer, network and server engineer,
   gameplay engineer, tools engineer, game designer, producer, QA lead).
2. **Review.** Open a pull request containing only the ADR (plus any evidence
   it links to). The deciders review it; anyone may comment. Evidence beats
   opinion: link spike results, measurements or prototypes.
3. **Decide.** The technical director (or the producer, for non-technical
   records) merges the ADR with status **Accepted** and the decision date, or
   with status **Rejected** and a one-paragraph reason. A rejected ADR is kept:
   it records why the idea was turned down.
4. **Index.** Add the ADR to the table above in the same pull request.

## Statuses

| Status | Meaning |
|---|---|
| Proposed | Under review; not yet binding |
| Accepted | Binding; code and docs follow it |
| Rejected | Considered and turned down (kept for the record) |
| Deprecated | No longer relevant (the feature was removed), not replaced |
| Superseded by ADR-NNNN | Replaced by a newer decision |

## Changing a decision

ADRs are immutable once accepted, so their history stays readable.

* **Supersede:** write a new ADR whose metadata says `Supersedes: ADR-XXXX`
  and whose context explains what changed. In the old ADR, change only the
  status line to `Superseded by ADR-YYYY (date)` and add the link. Update the
  index.
* **Amend:** a clarification that does not change the decision (a renamed
  file, a version bump within the same decision, a new piece of evidence) may be
  appended to an `## Amendments` section at the end of the ADR, dated and with
  the role of whoever approved it. If an amendment would change what the
  decision says, write a superseding ADR instead.
* **Revisit triggers:** every ADR lists the conditions that should reopen it.
  Gate reviews check them.
