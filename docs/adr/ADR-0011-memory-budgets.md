# ADR-0011: Memory model and enforced budgets (640 MB ceiling)

| | |
|---|---|
| **Status** | Accepted |
| **Date** | 2026-12-14 |
| **Deciders** | Technical director, rendering engineer, QA lead |
| **Supersedes** | — |
| **Related** | [PROJECT_PLAN §3.3, §5.6, §18.3](../PROJECT_PLAN.md#33-memory-budget-client-minimum-spec); [core.md §2](../design/core.md#2-memory); [hardware-lab.md §4](../design/hardware-lab.md#4-memory-truncation); ADR-0001, ADR-0004, ADR-0013 |

## Context

The minimum spec is a 2 GB Windows 10 laptop with an integrated GPU. After the
OS, drivers and background services, only 0.7–0.9 GB is available, and the
integrated GPU allocates textures and buffers from the same system RAM, so CPU
and GPU memory share one budget. Exceeding it means paging to an HDD or eMMC,
which shows up as multi-second hitches in a match. Memory problems found late
are expensive: they become content cuts. Allocation in the middle of a frame
also costs time and fragments the heap over a 40-minute match.

## Decision

* **Hard ceiling 640 MB** for the client process including estimated GPU
  allocations; **typical match target 480 MB**. Dedicated server: ≤ 128 MB
  per match.
* **Every heap byte carries a tag** (`grim::MemTag`). Each tag has a budget
  derived from plan §3.3 ([core.md §2](../design/core.md#tags-and-budgets)):
  core 28, console 4, map 48, render.textures 64, render.lightmaps 32,
  render.buffers 32, models 64, effects 24, audio.sfx 48, audio.stream 16,
  ui 16, network 4, demo 4, game 16 MB (400 MB tagged); tools and temp are
  unbounded but temp must drain to about zero after loading. The remainder of
  the ceiling covers the executable, driver allocations and headroom.
* **GPU memory is tracked as estimated bytes** by the RHI wrapper
  (`mem_track_external`), under the render tags.
* **Arenas:** permanent (4 MiB), level (32 MiB, reset on map change), frame
  (2 × 2 MiB, double-buffered), scratch (1 MiB per thread). **Fixed pools
  with hard caps:** entities 2,048, particles 4,096, decals 256, voices 48,
  dynamic lights 32, snapshots 32 per client.
* **Zero steady-state allocations:** after a map loads, `mem_set_steady_state(true)`
  makes every heap allocation a warning (an assertion with `mem_strict 1`);
  per-frame data comes from the frame arena.
* **Enforcement:** crossing a budget logs once (asserts with
  `mem_assert_budgets 1` in dev builds); `mem_report` prints the table and
  the process resident size; the content build fails a map or content set that
  would exceed its budget; nightly `timedemo` runs record peak memory per tag
  and fail on any category over budget (§18.3).
* No general-purpose third-party allocator for now; the tagged heap wraps the
  system allocator with a 16-byte header.

## Consequences

### Positive

* Memory regressions are attributed to a system and caught the day they land,
  not at the gate.
* Level changes cannot leak: the level arena is reset as a whole.
* No heap traffic during play: predictable frame times and no fragmentation.
* Budgets are part of the content pipeline, so artists and designers see them.

### Negative

* Every allocation needs a tag; code from third-party libraries is attributed
  only where we route its allocator hooks (miniaudio, stb, sokol support them;
  the driver does not).
* GPU numbers are estimates; the real driver overhead (budgeted 96 MB in the
  plan) has to be measured per driver on the lab rigs.
* Fixed caps can be hit in extreme situations (particle storms); systems must
  degrade gracefully (drop the oldest or least important), never allocate.
* The 16-byte header costs memory for many tiny allocations; pools are used for those.

## Alternatives considered

| Option | Why not |
|---|---|
| Plain `malloc`/`new` with periodic profiling | No attribution, no enforcement; problems surface late. |
| A third-party allocator (mimalloc, rpmalloc) | Faster general allocation, but budgets, tags and steady-state checks would still be ours; can sit under the tagged heap later if profiling justifies it. |
| Hooking global `operator new` | Catches more, but surprises third-party code and tests; we count `mem_alloc` traffic, which is all engine containers use. |
| Streaming assets to lower the peak | Adds a system the period content does not need (a map's assets fit in memory, §3.2) and hurts on HDD and eMMC. |

## Phase 0 evidence and validation

* `engine/core/memory.h` / `memory.cpp` implement tags, budgets, arenas,
  `mem_report` and the steady-state guard, with unit tests
  (`tests/unit/core/memory_test.cpp`).
* Spike A gate: < 250 MB resident on the HD 520 rig. Phase 1 gate: < 300 MB
  with the full sandbox. Both measured on rigs that **physically** have 2 GB
  as well as truncated ones ([hardware-lab.md](../design/hardware-lab.md)).

## Revisit triggers

* Measured driver overhead on a minimum-spec rig exceeds 96 MB.
* A launch map cannot fit its tags after reasonable content optimisation.
* The minimum spec changes (for example to 4 GB), which would allow higher
  budgets for textures and audio.

## References

* PROJECT_PLAN §3.2–3.3 (why 2 GB is achievable, budget table), §5.6 (memory model).
