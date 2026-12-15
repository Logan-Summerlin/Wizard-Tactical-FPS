# ADR-0004: sokol_gfx RHI: D3D11 on Windows, GL 4.1 core elsewhere; sokol-shdc shaders

| | |
|---|---|
| **Status** | Accepted |
| **Date** | 2026-12-14 |
| **Deciders** | Technical director, rendering engineer |
| **Supersedes** | — (changes the plan's GL 3.3 floor; see [open-decisions.md D-23](../design/open-decisions.md)) |
| **Related** | [PROJECT_PLAN §4.5, §6.12, §21 risk 4](../PROJECT_PLAN.md#45-graphics-api-strategy); [hardware-lab.md](../design/hardware-lab.md); ADR-0003, ADR-0011, ADR-0012 |

## Context

The renderer needs only what a 2001-class engine needs (§6.2): vertex and
fragment shaders, uniform blocks, instancing, texture arrays, MSAA and
block-compressed textures. No compute, geometry or tessellation shaders, no
bindless resources. The minimum-spec GPUs are Intel HD 520 and AMD Vega 3, and
the stretch target is HD 4400. On Windows, Intel and AMD integrated GPUs have
historically had far more reliable Direct3D 11 drivers than OpenGL drivers.
Linux and Steam Deck need OpenGL. CI renders smoke tests on Mesa llvmpipe
under Xvfb (ADR-0012). Submission is single-threaded (§5.5), and pipelines
must all be created at map load to avoid hitches (§6.12).

The plan chose sokol_gfx with **OpenGL 3.3** as the non-Windows backend.
Phase 0 found that this is no longer possible with current sokol:

* sokol_gfx at the pinned commit `6658226a` requires a **desktop GL 4.1 core**
  context, and sokol-shdc now emits `glsl410` and `glsl430` only; its GLSL 3.30
  output was dropped.
* Every lab GPU exceeds GL 4.1: HD 520 exposes GL 4.6 (Windows and Mesa),
  Radeon Vega 3 GL 4.6, HD 4400 GL 4.3 on Windows and 4.5 on Mesa. Mesa
  llvmpipe, used in CI, exposes GL 4.5 core. Windows defaults to D3D11 anyway.

## Decision

We will use **sokol_gfx** (pinned at commit
`6658226af31cb10cc5857b188a10925a30409350`) as the rendering hardware
interface, with:

* **Direct3D 11, feature level 11_0** as the Windows backend and default.
* **OpenGL 4.1 core profile** as the backend everywhere else (Linux, SteamOS)
  and as the floor of the GL path. Metal (macOS) later.
* The backend is chosen **at build time** (`GRIM_GFX_BACKEND`: `D3D11` on
  Windows, `GL` elsewhere). Backend-specific files are suffixed `_d3d11.cpp` /
  `_gl.cpp` and filtered by the build. A Windows GL build exists for driver
  triage and CI syntax checks, not for release.
* **Shaders** are written once in sokol-shdc's annotated GLSL in `shaders/`
  and compiled offline by **sokol-shdc** to HLSL 5 and GLSL 4.10 (and MSL
  later). The generated headers are committed in
  `engine/render/shaders_gen/`; sokol-shdc itself is fetched by
  `tools/fetch_tools.py`, not vendored. A fixed, small shader set (about 20
  programs, ≤ 4 compile-time variants each), all pipelines created at map load.
* A thin **`engine/render` RHI wrapper** on top of sokol_gfx owns resource
  creation, tracks estimated GPU memory per budget tag (`render.textures`,
  `render.lightmaps`, `render.buffers`, ADR-0011) and exposes `r_speeds`
  counters.
* If the driver lacks S3TC/BC support, the renderer decodes BC textures to
  RGBA8 on the CPU at load (ADR-0013).
* The renderer stays inside the D3D11 FL 11_0 / GL 4.1 intersection.

## Consequences

### Positive

* D3D11 is the most robust path on Intel and AMD integrated GPUs on Windows.
* GL 4.1 core covers Linux, Steam Deck and Mesa's software rasteriser, so CI can
  smoke-test real rendering.
* A small, explicit API with offline shader compilation: no runtime shader
  compile hitches, no permutation explosion.
* GL 4.1 is also the highest version macOS supports, which keeps a GL fallback
  there possible before Metal.

### Negative

* GPUs and drivers limited to GL 3.3 are excluded from the GL path (for example
  Intel Sandy Bridge on Linux with old Mesa). They are below the minimum spec;
  on Windows they use D3D11 anyway. The plan text (§1, §3.1, §4.2, §4.4, §4.5,
  §5.10, §21 risk 4, §23 #4) must say "GL 4.1 core" instead of "GL 3.3"
  ([open-decisions.md](../design/open-decisions.md)).
* One backend per binary: switching Windows players to GL means shipping or
  downloading a second build. Accepted, because D3D11 is the Windows default by
  design.
* We depend on a small, single-maintainer library at a pinned commit. Mitigation:
  it is pinned to a commit (vendored until ADR-0015, now a vcpkg overlay
  port), small enough to read and patch, and wrapped by our own RHI layer;
  updates are deliberate and tested on the lab.

## Alternatives considered

| Option | Why not |
|---|---|
| Keep GL 3.3 by pinning an older sokol | Loses years of fixes, and current sokol-shdc no longer emits GLSL 3.30, so we would also need our own shader cross-compilation path. No minimum-spec GPU needs 3.3. |
| bgfx | Larger, its own shader language and tooling; more than a 2001-class renderer needs. |
| Our own D3D11 and GL backends | Two RHIs to write and maintain; sokol_gfx already is that thin layer. |
| Vulkan | Driver quality on old Intel iGPUs, much more code, no benefit for this feature set. |
| SDL_GPU (SDL3) | Targets Direct3D 12, Vulkan and Metal; no Direct3D 11 backend, which is our preferred Windows path on old iGPUs. Disabled in our SDL3 build (ADR-0003). |
| wgpu | No Direct3D 11 backend (same reason as ADR-0001's Rust note). |

## Phase 0 evidence and validation

* Verified: the GL 4.1 requirement of sokol_gfx `6658226a` and the
  `glsl410`/`glsl430` outputs of sokol-shdc; GL versions of the lab GPUs and of
  Mesa llvmpipe as listed above.
* sokol_gfx compiles in the build with the backend selected by CMake
  (`third_party/sokol/grim_sokol_impl.c`, `SOKOL_GLCORE` or `SOKOL_D3D11`).
* Spike A (Phase 0 gate) validates the choice on the HD 520 rig: ≥ 200 FPS and
  < 250 MB with D3D11, and the GL backend measured for information
  ([hardware-lab.md §7](../design/hardware-lab.md#7-results-templates)).

## Revisit triggers

* Spike A or later perf gates miss their numbers because of RHI overhead.
* A lab GPU's D3D11 or GL driver shows a blocking bug that sokol cannot work around.
* The macOS port starts (add the Metal backend; consider whether GL stays).
* A sokol update would require more than a few days of renderer changes.

## References

* `third_party/VERSIONS.md` (sokol commit, sokol-shdc), `tools/fetch_tools.py`.
* PROJECT_PLAN §4.5, §6.3 (frame pipeline), §6.12 (performance guardrails).
