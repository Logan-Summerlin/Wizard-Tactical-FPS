# ADR-0012: Build system, vendored dependencies, CI and testing strategy

| | |
|---|---|
| **Status** | Accepted; the vendoring of dependencies is superseded by [ADR-0015](ADR-0015-vcpkg-dependencies.md) (2026-12-15) |
| **Date** | 2026-12-14 |
| **Deciders** | Technical director, tools engineer, QA lead |
| **Supersedes** | — |
| **Related** | [PROJECT_PLAN §4.6, §18](../PROJECT_PLAN.md#18-testing-qa-and-performance-engineering); [architecture.md §3, §10](../design/architecture.md#3-build-conventions); [hardware-lab.md](../design/hardware-lab.md); ADR-0001, ADR-0006, ADR-0011 |

## Context

Three compilers (MSVC, GCC, Clang), two graphics backends, a client, a
headless server and a dozen tools must build reproducibly, without network
access at build time, for a team of about 15 and for modders. Movement and
simulation must stay consistent across compilers (ADR-0006). Graphics code
must be tested in CI machines without GPUs, while performance gates need real
minimum-spec hardware.

## Decision

**Build**

* **CMake ≥ 3.24 with presets** (`linux-gcc`, `linux-clang`, `linux-asan`,
  `linux-server`, `dev`, `windows-msvc`), Ninja on Linux, Visual Studio 2022
  on Windows.
* **All dependencies vendored** in `third_party/` with versions and trims in
  `third_party/VERSIONS.md` and licences in `third_party/LICENSES.md`. No
  package manager. External programs (sokol-shdc, ericw-tools) are fetched by
  `tools/fetch_tools.py`, never linked. *Superseded by
  [ADR-0015](ADR-0015-vcpkg-dependencies.md): dependencies now come from vcpkg,
  pinned to the same versions.*
* **One static library per module**, sources globbed by `grim_add_module`, with
  `_win32`/`_posix` and `_gl`/`_d3d11` suffix filtering.
* **Compiler policy** (`cmake/GrimCompilerFlags.cmake`): C++20; warnings as
  errors (`GRIM_WERROR`) with an MSVC warning list that matches GCC/Clang
  `-Wall -Wextra`; runtime code without exceptions and RTTI; tools and tests
  may use both; `-ffp-contract=off`, `/fp:precise`, never fast-math;
  `-march=x86-64-v2`; third-party code compiled quietly.

**Tests**

* **doctest** unit tests in `tests/unit/<module>/`, one binary (`grim_tests`).
* **Golden movement tests** replay recorded `UserCmd` streams against a test
  world and compare with committed trajectories at **1/64 u tolerance**
  (exact bit equality is not required, because libm and code generation
  differ between compilers; shared code uses `grim::det_*` trigonometry).
  Goldens change only with a design sign-off (`--update-goldens`).
* **Prediction consistency** over the loopback transport: zero prediction
  errors without packet loss.
* **Rendering smoke tests under Xvfb + Mesa llvmpipe** (GL 4.5 core):
  start the client, load a map, run a short `timedemo`, take screenshots,
  check for GL errors and budget violations.
* **Performance gates on the physical hardware lab only**, never on CI
  machines ([hardware-lab.md](../design/hardware-lab.md)).
* Later phases add libFuzzer targets for every parser, network simulation
  matches, bot soaks and nightly sanitizer bot matches (§18.1).

**CI**

| Job | Every commit | Nightly |
|---|---|---|
| Windows, MSVC 2022, D3D11 backend | build, unit tests | — |
| Linux, GCC 13, GL backend | build, unit and golden tests, design-tool checks | `timedemo` smoke under Xvfb |
| Linux, Clang 18 | build, unit and golden tests | — |
| Linux, GCC with ASan + UBSan | unit and golden tests | bot matches (Phase 2+) |
| Linux, MinGW-w64 | syntax-only compile of `_win32` and `_d3d11` files | — |
| Content | build content, GDF validation, `check_arsenal.py`, `update_docs.py --check` | — |
| Lab (self-hosted rigs) | — | `timedemo` perf and memory gates (from Phase 1) |

## Consequences

### Positive

* Builds are offline and reproducible; a modder needs only a compiler and CMake.
* Adding a source file or test needs no CMake edit.
* Compiler-specific behaviour is caught on every commit, including Windows-only
  code on Linux runners (MinGW syntax checks).
* Real rendering is tested without GPUs; performance is measured where it matters.

### Negative

* Vendored code must be updated by hand, one library per commit, with tests.
* Globbing needs a CMake re-configure when files are added (presets and IDEs do this).
* Golden tolerances could hide a small, real drift; the tolerance is tight and
  any golden change needs sign-off.
* The lab needs maintenance and a person responsible for it (QA lead).

## Alternatives considered

| Option | Why not |
|---|---|
| vcpkg or Conan | Network access and version drift at build time; little benefit for ~13 small libraries. *(Revisited in [ADR-0015](ADR-0015-vcpkg-dependencies.md): vcpkg with exact pins and a binary cache.)* |
| Premake, Meson, Bazel | CMake has the best IDE and toolchain support on all three compilers, and every vendored library already supports it. |
| Catch2 or GoogleTest | Heavier to compile; doctest is a single header and fast. |
| Bit-exact goldens | Fails on legitimate libm and code-generation differences between compilers; consistency within 1/64 u is what prediction needs. |
| Performance tests on CI runners | Shared, virtualised hardware has no relation to a 2 GB laptop with an HDD. |

## Phase 0 evidence and validation

* `CMakeLists.txt`, `CMakePresets.json`, `cmake/GrimModule.cmake` and
  `cmake/GrimCompilerFlags.cmake` implement the build policy;
  `third_party/VERSIONS.md` records every pin.
* The core module builds with warnings as errors on GCC and Clang, and its unit
  tests run in `grim_tests`.
* Design tools follow the same rule: `tools/design/*.py` are deterministic, and
  `python3 tools/design/update_docs.py --check` fails if a generated table in
  the design documents is stale.
* The CI workflow itself is added by the lead during integration (Phase 0,
  wave 4) and must cover every row of the table above before the Phase 0 gate.

## Revisit triggers

* Full rebuild of the engine and tools above 10 minutes on a developer machine.
* A dependency needs a build system feature CMake cannot provide.
* Golden tests become flaky across compilers (tolerance or determinism problem).

## References

* PROJECT_PLAN §4.6 (coding standard), §18 (testing and performance engineering).
