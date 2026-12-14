# ADR-0001: C++20 "engine subset" as the implementation language

| | |
|---|---|
| **Status** | Accepted |
| **Date** | 2026-12-14 |
| **Deciders** | Technical director, rendering engineer, network and server engineer, tools engineer |
| **Supersedes** | — |
| **Related** | [PROJECT_PLAN §4.1, §4.6](../PROJECT_PLAN.md#4-programming-language-and-technology-stack); [architecture.md §4](../design/architecture.md#4-code-conventions-adr-0001); ADR-0006, ADR-0011, ADR-0012 |

## Context

Grimoire is a custom engine (ADR-0002) that must run a 5v5 match at 60 FPS on
a 2 GB laptop with an integrated GPU, inside a 640 MB ceiling (ADR-0011), and
run an authoritative server in ≤ 2 ms per tick. Every library we plan to use
(SDL3, sokol, miniaudio, GameNetworkingSockets, Recast/Detour, Embree, Tracy,
Dear ImGui, LZ4, xxHash) is C or C++, and nearly all public material on BSP
renderers, Quake-family movement and Source-style netcode is C or C++. The
team needs first-class debuggers, profilers (Visual Studio, RenderDoc, PIX,
Tracy, perf) and sanitizers, and a large hiring pool.

The plan's weighted evaluation (§4.1) scored C++20 4.50, C11 3.90, Rust 3.75,
C#/.NET 3.60, Odin 3.45 and Zig 3.20. C++'s weakness is memory safety,
concentrated in code that parses untrusted input (packets, packs, maps, GDF).

## Decision

We will implement the engine, game, server and tools in **C++20**, on MSVC 2022,
GCC 13+ and Clang 17+ (CI uses GCC 13 and Clang 18), and use a restricted
**engine subset** in runtime code (`engine/`, `game/`, `apps/`):

* **No exceptions and no RTTI** (`-fno-exceptions -fno-rtti`; `/GR- /EHs-c-`
  with `_HAS_EXCEPTIONS=0`). Errors are return values: `bool`,
  `grim::Result<T>`, `grim::Status`.
* **No heap allocation in steady-state frames.** Long-lived memory comes from
  tagged heaps and the level arena, per-frame memory from the frame arena
  (ADR-0011). Allocating standard containers (`std::vector`, `std::string`,
  `std::unordered_map`) are allowed in tools, tests and load-time code only;
  runtime code uses `grim::Array`, `FixedArray`, `Pool`, `HashMap`, `StringId`.
  Header-only, non-allocating standard facilities (`<span>`, `<string_view>`,
  `<algorithm>`, `<atomic>`, `<cmath>`, `<type_traits>`) are fine everywhere.
* **Data-oriented and POD-first.** Virtual functions only at module seams (RHI,
  transport, filesystem backends, allocator interface).
* **Deterministic shared simulation** (`game/shared`): no mutable globals, no
  wall-clock reads, seeded RNG streams keyed by tick and entity, `grim::det_*`
  trigonometry, `-ffp-contract=off` / `/fp:precise`, never `-ffast-math`
  (ADR-0006).
* **Untrusted input** is read only through bounds-checked `BitReader` /
  `ByteReader` types, and every parser is fuzzed (ADR-0012).
* Tools may use the full standard library and exceptions (`KIND TOOL` in
  `cmake/GrimCompilerFlags.cmake`); tests may use exceptions (doctest).
* Naming and layout follow [architecture.md §4](../design/architecture.md#4-code-conventions-adr-0001).

## Consequences

### Positive

* Best performance and memory control, no garbage collector and no hidden
  runtime: the 640 MB ceiling and the 8 ms main-thread budget are achievable.
* Direct use of every planned library without bindings.
* Best-in-class debugging, profiling and sanitizer support on every platform.
* Console SDKs are C++, so a later port stays possible.
* The subset is enforced by compiler flags per target kind, not by reviews alone.

### Negative

* Memory-safety bugs are possible. Mitigations: bounds-checked readers for all
  untrusted data, fuzzing of every parser, ASan and UBSan CI builds,
  warnings as errors, clang-tidy.
* Without exceptions, standard library calls that throw (allocation in
  `std::vector`, `std::stoi`) must not be used in runtime code; engine
  containers replace them. New engineers need onboarding to the subset.
* C++ compile times are long; mitigated by per-module static libraries, ccache
  in the `dev` preset and keeping headers light.

## Alternatives considered

| Option | Why not |
|---|---|
| Rust | Strongest alternative (memory safety in parsers). Lost on ecosystem fit: its main graphics stack (wgpu) no longer has a Direct3D 11 backend, our best path on old Intel iGPUs; longer compile times; gameplay iteration friction; smaller pool of engine programmers with BSP/netcode experience. |
| C11 | Viable (the Quake engines are C), but C++ gives safer abstractions for containers, tools and RAII-style scopes at no runtime cost. |
| C# / .NET (FNA) | Garbage-collection pauses and runtime memory overhead conflict with a competitive shooter on 2 GB machines. |
| Odin, Zig | Promising, but ecosystem, tooling, hiring and language-stability risk for a 24-month production. |

## Phase 0 evidence and validation

* The build applies the subset per target kind: `grim_apply_flags(RUNTIME)`
  adds `-fno-exceptions -fno-rtti` (or `/GR- /EHs-c-`), warnings as errors,
  `-ffp-contract=off`, x86-64-v2; `TOOL` and `TEST` keep exceptions.
* `engine/core` (memory, containers, cvars, console, GDF parser, bitstreams,
  hashing, deterministic math) is written in the subset and covered by doctest
  unit tests in `tests/unit/core/`.
* Validation continues through the Phase 0 spikes (A–D) and the Phase 1 gate,
  which must hit their performance and memory numbers with this code.

## Revisit triggers

* Memory-safety defects in parsers keep reaching playtests despite fuzzing:
  consider writing the packet and pack parsers in a memory-safe language behind
  a C ABI.
* A clean CI build of the whole tree exceeds 15 minutes on the standard runner.
* A target platform requires a different language or runtime.

## References

* PROJECT_PLAN §4.1 (language evaluation), §4.6 (coding standard), §17 (security).
* `cmake/GrimCompilerFlags.cmake`, `engine/core/`.
