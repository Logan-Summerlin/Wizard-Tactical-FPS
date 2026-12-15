# ADR-0002: Build a custom engine (Grimoire) instead of licensing one

| | |
|---|---|
| **Status** | Accepted |
| **Date** | 2026-12-14 |
| **Deciders** | Technical director, producer, rendering engineer, network and server engineer |
| **Supersedes** | — |
| **Related** | [PROJECT_PLAN §4.3, §5, §6.2, §21](../PROJECT_PLAN.md#43-build-versus-buy-why-a-custom-engine); [open-decisions.md D-9](../design/open-decisions.md); ADR-0001, ADR-0005 |

## Context

SPELLSTRIKE needs four things at once:

1. **The look of a 2001 PC shooter:** brush-built BSP worlds, PVS, radiosity
   lightmaps, animated light styles, coloured dynamic lights, sprites and beams
   (§6). This is a specific, limited technique set, not a modern renderer.
2. **A 2 GB, integrated-GPU minimum spec** at 60 FPS, with CPU and GPU sharing
   a 640 MB ceiling (§3).
3. **Competitive netcode:** authoritative 64 Hz servers, lag compensation per
   spell class, PVS and line-of-sight fog of war (§8).
4. **Classic PC culture and modding:** console, cvars, demos, `timedemo`,
   community servers, public map tools (pillar 6).

The 2001 feature ceiling is also a scope reducer: the engine to build is a
2001-class engine made with 2026 libraries, tools and hardware headroom.

## Decision

We will build our own engine, **Grimoire**, owned by us, and keep its scope
inside the §6.2 feature ceiling. Everything that is not core to the game's
look, feel or netcode comes from mature, permissively licensed libraries:
SDL3 (ADR-0003), sokol_gfx (ADR-0004), miniaudio (ADR-0009), ENet and later
GameNetworkingSockets (ADR-0008), LZ4, xxHash, stb, cgltf, meshoptimizer,
rgbcx, Tracy, doctest, and later Recast/Detour, Embree, Opus, Dear ImGui and
Clay. Level editing uses TrenchBroom as an external program; the Phase 1 map
compiler bridge uses ericw-tools as external processes (ADR-0005).

The engine stays closed source; the community gets an open modding SDK
(decision D-9).

## Consequences

### Positive

* Exact technical fit: BSP/PVS rendering, lightmaps and light styles, the same
  PVS for server relevancy, Quake-family movement and lag compensation designed
  together.
* A footprint small enough for 2 GB machines and a ~30 MB dedicated server.
* We own the IP: no royalties, no licence constraints on the business model
  (D-1), freedom to ship the closed-engine/open-SDK model (D-9).
* Period techniques are thoroughly documented in public material, which reduces
  research risk.

### Negative

* Engineering cost and schedule risk: the roadmap budgets about six months to a
  playable sandbox (Phases 0–1) before networked gameplay.
* Needs experienced engine programmers (risk #9). Mitigation: clear ADRs and
  design docs, modules with written contracts, contractors with Quake/Source
  modding backgrounds.
* Scope creep (risk #1). Mitigation: the §6.2 ceiling as a hard rule, a
  technical director with veto power over new engine features, phase gates.
* Everything an off-the-shelf engine provides for free (editor integration,
  asset pipeline, profiler UI) must be built or borrowed (TrenchBroom, Tracy).

## Alternatives considered

| Option | Why not |
|---|---|
| Unreal Engine 5 | Memory and GPU floor far above a 2 GB iGPU target; the modern renderer fights the retro look; royalties. |
| Unity 6 | Garbage-collection hitches and runtime overhead; no BSP/PVS/lightmap pipeline of this kind; competitive lag compensation would be custom work anyway. |
| Godot 4 | MIT and lightweight, but no BSP/PVS/radiosity pipeline and high-level networking not built for lag-compensated competitive play; core systems would be rewritten as C++ modules. **Plan C** if the custom engine fails its gates. |
| Quake-family GPL engine (ioquake3, FTEQW, DarkPlaces) | The right technology already working, but the GPL would require releasing the whole game's source; 25-year-old C code that is hard to extend for summons, lag compensation and modern tooling. **Plan B**, only if open-sourcing the game becomes acceptable. |

## Phase 0 evidence and validation

* The repository skeleton (modules, presets, vendored dependencies, format
  contracts) builds with the `linux-gcc` and `dev` presets; `engine/core` is
  implemented with unit tests.
* The Phase 0 gate tests this decision directly: Spike A (SDL3 + sokol_gfx
  rendering an ericw-tools map with lightmaps and PVS at ≥ 200 FPS on the
  HD 520 rig with < 250 MB), Spike B (pmove feel), Spike C (10 clients under
  100 ms / 2% loss) and Spike D (Fireball and lightning in gray-box).

## Revisit triggers

* The Phase 0 gate fails on Spike A's performance or memory numbers, or Spike C's
  stability, with no credible fix inside one extra sprint.
* The Phase 1 gate slips by more than six weeks.
* Engine roles (technical director, rendering, network) cannot be staffed by
  the start of Phase 1.

Any of these triggers a go/no-go review between continuing, Plan C (Godot with
C++ modules) and Plan B (GPL engine, open-source game).

## References

* PROJECT_PLAN §4.3 (build versus buy), §6.2 (feature ceiling), §19 (gates), §21 (risks 1 and 9).
* [hardware-lab.md §6](../design/hardware-lab.md#6-gate-criteria-and-how-each-is-measured) (how the gates are measured).
