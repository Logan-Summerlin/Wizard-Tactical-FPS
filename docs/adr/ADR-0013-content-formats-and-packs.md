# ADR-0013: Content formats and packs (.gtex, .gmdl, .gpk) and the content build

| | |
|---|---|
| **Status** | Accepted |
| **Date** | 2026-12-14 |
| **Deciders** | Technical director, tools engineer, rendering engineer, art director |
| **Supersedes** | — |
| **Related** | [PROJECT_PLAN §5.8, §15, §16](../PROJECT_PLAN.md#16-tools-and-content-pipeline); [formats.md](../design/formats.md); [architecture.md §6](../design/architecture.md#6-runtime-directories-and-content-flow); ADR-0004, ADR-0005, ADR-0011 |

## Context

Load times on the minimum spec (HDD or eMMC, a 2-core CPU) must stay short,
and loaded data must fit the budgets of ADR-0011. Runtime parsing of authoring
formats (PNG, glTF, WAV collections) costs CPU and temporary memory. `sv_pure`
servers must be able to verify that clients use unmodified textures, models,
sounds and shaders (§5.8, §17). Modders must be able to add content with the
same tools we use. ADR-0005 covers maps (`.gbsp`); this record covers the other
runtime formats, packs and the content build.

## Decision

* **Own binary formats, designed for direct loading**, each defined in one
  header-only file in `engine/formats/` that both tools and the engine include:
  `gtex.h`, `gmdl.h`, `gpk.h` (and `gbsp.h`, ADR-0005). Shared rules:
  little-endian; plain structs with explicit padding and `static_assert`ed
  sizes; offsets, never pointers; a magic and a version, **readers reject any
  other version** and a layout change bumps the version and rebuilds all
  content; every offset and count is untrusted and bounds-checked; parsers are fuzzed.
* **`.gtex`** (from `texc`): BC1/BC3/BC4 via rgbcx, plus RGBA8 and R8; palette
  quantisation for the period look; gamma-correct, palette-aware mips; cube
  maps in engine axis order. Renderers without BC support decode to RGBA8 on
  the CPU at load (ADR-0004).
* **`.gmdl`** (from `modelc`, glTF 2.0 + a `.gqc` GDF sidecar): 16-bit
  quantised positions and UVs, octahedral normals, meshoptimizer ordering,
  up to 3 LODs, ≤ 48 bones with 2 weights per vertex, animation keys with
  snorm16 quaternions, hitboxes, attachments and animation events.
* **`.gpk`** (from `pakc`): a table of contents **sorted by xxHash64 of the
  normalised path**, binary-searched with a name check; each file stored as
  **one whole-file LZ4-HC block** (or stored raw when that is not smaller),
  16-byte aligned; a per-file content hash; a **manifest checksum** over the
  table of contents that `sv_pure` servers compare.
* Sounds stay WAV (16-bit PCM) until `sndc` lands; definitions stay GDF text
  (ADR-0010).
* **Content build:** `tools/build_content.py` runs `texc`, `modelc`, `grimc`
  and `pakc` from `content/` into `<build>/base/`. Dev builds load loose files
  first (and fall back to source formats where a loader supports it); release
  builds load packs. Compiled output is never committed; CI builds it.

## Consequences

### Positive

* Loading is mostly sequential reads plus `memcpy` or direct GPU upload: fast on
  HDD and eMMC, little temporary memory.
* One definition of each format for writer and reader; layout mistakes fail at
  compile time.
* `sv_pure` has a cheap, exact check (one 64-bit checksum per pack).
* Modders use the same tools and formats.

### Negative

* Format changes require rebuilding all content (acceptable while content is
  built by CI; a migration story is needed once the community ships content,
  Phase 5).
* Whole-file compression means a pack cannot serve partial reads of a file
  without decompressing all of it; fine for "load the map's assets at start",
  wrong for streaming (which we do not do).
* We maintain three compilers and their tests.
* Two orderings in `.gbsp` and one LOD rule in `.gmdl` are not yet stated in
  the headers; [formats.md §2.8 and §5.2](../design/formats.md#28-open-points-in-the-gbsp-contract)
  list them with proposals for the technical director to confirm.

## Alternatives considered

| Option | Why not |
|---|---|
| DDS or KTX2 textures | DDS lacks our flags (alpha test, palettised, fullbright); KTX2 brings a larger spec and Basis transcoding we do not need. A thin own header is simpler. |
| glTF at run time | JSON parsing and buffer conversion at load, more temporary memory, no hitboxes or events without extensions. |
| MD3, IQM or other existing model formats | Missing hitbox, attachment and event data, or not quantised the way we want. |
| Zip packs | Per-file deflate is slower to decode than LZ4 on weak CPUs; the central directory is at the end; no hashed lookup. |
| zstd at run time | Better ratio, slower decode; kept for download patches (Phase 5). |
| Chunked compression (64 KiB blocks) | Needed only for partial reads or streaming, which the load model avoids. |

## Phase 0 evidence and validation

* `engine/formats/gtex.h`, `gmdl.h`, `gpk.h`, `gbsp.h` exist with layout
  `static_assert`s; [formats.md](../design/formats.md) documents every field
  and records the sizes (for example `.gpk` header 48 bytes, TOC entry 40,
  `.gtex` header 28, `.gmdl` header 160).
* rgbcx, LZ4 1.10.0, xxHash 0.8.3, cgltf 1.15 and meshoptimizer 0.24 are pinned
  (vendored until ADR-0015, now from vcpkg).
* `tools/content_gen` generates the Phase 0 placeholder content and
  `tools/build_content.py` compiles it into `<build>/base/`.
* Validation: Spike A loads its map's textures through `.gtex`; Phase 1 gate
  loads all sandbox content from packs within the memory budget.

## Revisit triggers

* Map load time above 10 s on the HD 520 rig's HDD.
* Pack sizes become a distribution problem (consider zstd for packs, not only patches).
* Community content needs format stability across versions (add a migration path).

## References

* [formats.md](../design/formats.md); PROJECT_PLAN §5.8, §15.2–15.3, §16.
