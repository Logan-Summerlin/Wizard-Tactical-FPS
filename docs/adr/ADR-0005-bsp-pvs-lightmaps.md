# ADR-0005: Brush-based BSP + PVS + baked lightmaps; .gbsp and the ericw-tools bridge

| | |
|---|---|
| **Status** | Accepted; the Phase 3 step "the native `grimc` replaces the bridge" is superseded by [ADR-0018](ADR-0018-roadmap-scope.md) (2026-12-15) |
| **Date** | 2026-12-14 |
| **Deciders** | Technical director, rendering engineer, tools engineer, level design lead |
| **Supersedes** | — |
| **Related** | [PROJECT_PLAN §6.4, §8.8, §14.5, §16](../PROJECT_PLAN.md#64-world-rendering); [formats.md §2, §6](../design/formats.md); [architecture.md §7](../design/architecture.md#7-map-pipeline-phase-1-bridge-adr-0005); ADR-0002, ADR-0013 |

## Context

The game's look is built on brush (CSG) architecture, radiosity lightmaps with
animated light styles, and a light grid for models (§6.1). The same
precomputed visibility that culls rendering must also drive the server's
network relevancy and anti-wallhack fog of war (§8.8), and the same brushes
drive player collision (box sweeps, §7.5). Level designers author in
TrenchBroom (Valve 220 `.map`). Our native compiler (`grimc` with an Embree
lightmapper and Recast navmesh) is a Phase 3 deliverable, but the renderer,
collision and gameplay need real maps from Phase 0's Spike A.

Phase 0 established how to use ericw-tools v0.18.1 as a bridge:

* `qbsp -bsp2 -notex` with a generated **names-only WAD2** keeps texture
  names and sizes without embedding pixels; `vis`; `light -bspxlit -extra4
  -bounce` produces coloured, supersampled, bounced lighting in BSPX.
* **ericw-tools v0.18.1 writes an empty BSPX `BRUSHLIST` even with
  `-wrbrushes`**, so collision brushes cannot come from its output.
* The WAD2 name field limits texture names to **15 characters** in a flat
  namespace.

## Decision

* **Worlds are brush-based BSP maps.** Visibility is a cluster PVS; lighting is
  baked into lightmaps (16 u per luxel by default) with up to four light styles
  per face; models are lit from a baked light grid.
* **One runtime format, `.gbsp`** (`engine/formats/gbsp.h`, described in
  [formats.md §2](../design/formats.md#2-gbsp-compiled-maps)), regardless of
  which compiler produced it: triangulated faces in a single vertex buffer and
  index buffer; materials; BSP nodes and leafs; PVS; models; convex collision
  brushes **with axial bevel planes**; lightmap atlas pages, with **animated
  light styles on a separate set of dynamic pages**; a light grid; the entity
  text.
* **Phase 1 bridge:** `grimc` runs ericw-tools v0.18.1 as **separate
  processes** (GPL, never linked): it writes a temporary `.map` with translated
  entities and a names-only WAD2, runs `qbsp -bsp2 -notex`, `vis` and
  `light -bspxlit -extra4 -bounce`, then converts BSP2 + BSPX (`.lit` as a
  fallback) into `.gbsp`. **Collision brushes are read from the `.map` source**
  and brush entities are paired with the BSP sub-models by entity order. The
  **light grid is computed by `grimc`** from the light entities.
* **Phase 3:** the native `grimc` (CSG, BSP, portals, PVS, Embree radiosity,
  Recast navmesh, validation) replaces the bridge and writes the same format.
* **Bridge naming rule:** texture names ≤ 15 characters, lower case, flat
  namespace, with the Quake-family prefixes (`sky`, `*`, `{`, `+0`..`+9`) and
  tool textures (`clip`, `skip`, `hint`, `trigger`, `origin`, `nodraw`).

## Consequences

### Positive

* The period look comes from the technique itself, not from post-processing.
* One precomputation (the PVS) serves rendering and anti-cheat relevancy.
* Renderer, collision and gameplay work start in Phase 0 on real compiled maps,
  months before the native compiler exists.
* The engine never depends on a third-party map format at run time; the bridge
  is replaceable without touching `engine/bsp`.

### Negative

* Two map compile paths until Phase 3; the bridge's lighting and the future
  native lighting must look alike (checked with the
  [rendering-look.md](../design/rendering-look.md) screenshots).
* The bridge depends on ericw-tools quirks (the empty `BRUSHLIST`); the version is
  pinned and the converter validates the sub-model pairing by comparing bounds.
* The 15-character, flat texture namespace constrains asset naming
  (documented in [formats.md §6](../design/formats.md#6-the-map-bridge-map-wad2-and-ericw-tools)).
* Large open areas are inefficient for a PVS; level design rules (§14) and hint
  brushes manage it. Full-quality compiles take minutes; `-fast` keeps gray-box
  iteration under 30 s.

## Alternatives considered

| Option | Why not |
|---|---|
| Mesh-based levels with runtime lighting | Loses the look (§6.1) and the PVS; costs GPU time the minimum spec does not have. |
| Runtime portal or occlusion culling only | More CPU per frame; no precomputed relevancy for the server. |
| Load Quake BSP2 directly at run time | Couples the engine to an external format and its limits; we need extra data (light grid, bevelled brushes, dynamic pages) anyway. |
| Write the native `grimc` first | Delays every renderer and gameplay task by months. |
| Other bridge compilers (Quake 3 tools) | GPL as well, older formats; ericw-tools is maintained and supports BSP2, BSPX, coloured light and bounce. |

## Phase 0 evidence and validation

* Verified with ericw-tools v0.18.1: the names-only WAD2 with `-notex`, the
  empty `BRUSHLIST`, and the 15-character name limit (see Context).
* `engine/formats/gbsp.h` defines format version 1 with layout
  `static_assert`s; struct sizes are listed in [formats.md](../design/formats.md).
* `tools/fetch_tools.py` fetches the pinned ericw-tools release; the content
  generator produces gray-box and test `.map` files with bridge-legal names.
* Spike A (Phase 0 gate) renders an ericw-tools-compiled map with lightmaps and
  PVS at ≥ 200 FPS and < 250 MB on the HD 520 rig.

## Revisit triggers

* The native `grimc` reaches parity (Phase 3): retire the bridge.
* A new ericw-tools release changes the output we depend on (re-verify before
  moving the pin).
* Lightmap pages exceed the 32 MB budget on a launch map, or a full compile of a
  launch map exceeds 10 minutes on a workstation.

## References

* [formats.md](../design/formats.md) §2 and §6; `engine/formats/gbsp.h`.
* ericw-tools documentation (compile options); TrenchBroom manual (map format).
