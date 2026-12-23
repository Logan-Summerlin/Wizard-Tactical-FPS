# Quality: Definition of Done, task sequence and gates

| | |
|---|---|
| **Status** | v1, 2026-12-15 (QA-2) |
| **Owners** | QA lead, technical director |
| **Decision** | [ADR-0014](../adr/ADR-0014-quality-gates.md) (builds on [ADR-0012](../adr/ADR-0012-build-ci-testing.md)) |
| **Related** | [coding-guide.md](coding-guide.md) (how code is written; ADR-0017), [PROJECT_PLAN §18](../PROJECT_PLAN.md#18-testing-qa-and-performance-engineering), [architecture.md §10](architecture.md#10-testing), [tests/render/README.md](../../tests/render/README.md), [tests/fuzz/README.md](../../tests/fuzz/README.md), [tests/bench/README.md](../../tests/bench/README.md), [tests/golden/replay/README.md](../../tests/golden/replay/README.md), [hardware-lab.md](hardware-lab.md) |

How a change is finished, which automated checks prove it, and where each
check runs. One command runs any of them: `python3 tools/dev.py <task>`
(section 5).

## 1. Definition of Done

A change is done when all of these hold. Reviewers check the list; CI checks
everything marked **CI**.

| # | Criterion | How it is checked |
|---|---|---|
| 1 | Builds with **0 warnings** on GCC 13, Clang 18 and MSVC 2022 (warnings are errors), strict warning set on every first-party target | **CI** `linux-gcc`, `linux-clang`, `windows-msvc`; `dev.py build` |
| 2 | Every ctest passes on every compiler, also under ASan + UBSan | **CI** `linux-*`, `windows-msvc`; `dev.py test`, `test-sanitize` |
| 3 | New behaviour has tests: unit or property tests for logic, a regression test for every bug fixed (and the minimised input under `tests/fuzz/regressions/` for fuzz finds) | review; ctest |
| 4 | clang-format clean; clang-tidy clean on the changed translation units | **CI** `lint`; `dev.py lint` |
| 5 | Architecture rules hold (module dependencies, include roots, banned APIs in runtime code) | **CI** `lint` (`check_arch.py`) |
| 6 | Every new suppression (`NOLINT`, `#pragma warning`, `-Wno-*`, sanitizer or test skip) carries a written reason; every document, section and ADR a comment cites exists | **CI** `lint` (`check_suppressions.py`, `check_doc_refs.py`) |
| 7 | Approved outputs and gate configuration change only with a trailer: `Golden-Update: <reason>` (tests/golden, bench baselines), `QA-Gate-Change: <reason>` (.clang-tidy, .clang-format, sanitizer suppressions, arch rules, compiler flags, check tools, deleted fuzz regressions) | **CI** `lint` (`check_goldens.py`) |
| 8 | Deterministic simulation stays deterministic: replay goldens within tolerance, two replays bit-identical | **CI** ctest `unit_replay`; nightly `replay.py` on the compiled maps |
| 9 | Loaders and decoders that read untrusted bytes have a fuzz target; its corpus replays clean | **CI** `fuzz_replay_*` ctests, `fuzz-short`; nightly 10 min per target |
| 10 | Graphics changes keep the render test contract and the references (or update them with `--update --reason` and `Golden-Update:`), with 0 graphics validation errors under `-gfxdebug -gfxstrict` | nightly `render_check.py`, `smoke.py`; `dev.py test-render` |
| 11 | No heap allocation in steady-state frames and ticks; memory stays within the tagged budgets (ADR-0011) | `mem_frame_alloc_count`, benchmark JSON `heap_allocs_*`, server `status` |
| 12 | Documentation follows the code: the module's design doc, ADRs for lasting decisions, `docs/design/open-decisions.md` for open questions, the CHANGELOG of any golden | review |

Performance budgets are not part of the Definition of Done on CI machines:
timings on shared runners are informational. Gates are measured on the
hardware lab ([hardware-lab.md](hardware-lab.md)), per milestone.

## 2. The standard task sequence

1. **Read the contract.** The [coding guide](coding-guide.md) once; the
   module's design doc and ADRs; for client or renderer work also [tests/render/README.md §2](../../tests/render/README.md#2-the-render-test-contract).
2. **Write the test first where it is cheap**: a failing unit test for a
   bug, a scenario for a simulation feature, a fuzz seed for a new message.
3. **Implement** within the engine subset (ADR-0001): no exceptions or RTTI
   in runtime code, fixed arrays and tagged allocators, no allocation per
   frame or tick, deterministic math in `game/shared`.
4. **Build and test** locally: `python3 tools/dev.py test` (GCC), then
   `python3 tools/dev.py test --preset linux-clang`.
5. **Run the checks the change touches**:

   | Change touches | Also run |
   |---|---|
   | simulation (`game/shared`, `game/server`), pmove, movers, spells | `dev.py test-replay`; `tools/ci/mutate.py` on the file for logic-heavy changes |
   | parsers, loaders, network decoding | `dev.py test-fuzz --targets <name> --seconds 120` |
   | map entities, the entity schema, a project manifest, the spawner's classes or defaults | `dev.py validate` (`--fix` regenerates the FGD and the catalogue) |
   | threads, jobs, audio mixer, net transports | `dev.py test-tsan` |
   | renderer, client presentation, HUD | `dev.py test-render --xvfb` |
   | hot paths (collision, pmove, snapshots, renderer loops) | `dev.py benchmark` (compare with the baseline) |
   | memory pools, budgets, content sizes, anything loaded per map or per character | `xvfb-run -a python3 tools/ci/mem_check.py --build <build>` (or `dev.py benchmark --xvfb`) |
   | memory or lifetime code | `dev.py test-sanitize` |

6. **Lint**: `python3 tools/dev.py lint` (format, tidy on changed files,
   architecture, suppressions, trailers, tool tests, design docs). While
   iterating, `dev.py lint --touched` checks format and tidy on the files
   changed since the last commit only (seconds to a minute instead of the
   whole branch); run the plain `lint` before pushing.
7. **Document**: design doc, ADR amendment or new ADR, open decisions.
8. **Commit** with the required trailers (section 1, item 7). One logical
   change per commit; a whole-tree reformat is its own commit (listed in
   `.git-blame-ignore-revs`).
9. **Push and watch CI**; MSVC findings count like GCC/Clang ones.

`python3 tools/dev.py verify --xvfb` runs steps 4–6 (and `validate`) in one go.

## 3. What runs where

| Check | Tool | Per push / PR | Nightly | Lab |
|---|---|:---:|:---:|:---:|
| Build, unit, golden, fuzz-replay tests (GCC, Clang, ASan+UBSan, server-only, MSVC) | CMake presets, ctest | ✓ | | |
| MinGW syntax check of the Windows code paths | `mingw_check.py` | ✓ | | |
| Content build, map validation, pack verification | `build_content.py`, `grimc validate --schema`, `pakc verify` | ✓ | | |
| Project definitions of every project: manifest, entity schema, generated FGD and entity catalogue up to date, every map's entities (ADR-0016) | `dev.py validate` (`defc`, `grimc entities`) | ✓ | | |
| Sandbox example end to end (a project on the engine alone: compile, validate, play to the end) | `grimc`, `grim_sandbox` | ✓ | | |
| clang-format, clang-tidy (changed TUs), architecture, suppressions, cited documents and sections, trailers, tool tests, design docs | `lint` job | ✓ | | |
| Short fuzzing (20 s per target) | `fuzz.py` | ✓ | | |
| Render regression, client smoke + timedemo, replay goldens on real maps, 10-minute server soak | `render_check.py`, `smoke.py`, `replay.py`, `soak.py` | | ✓ | |
| ThreadSanitizer: tests, `spike_netsim` (10 clients, bots), dedicated server with live bots | `dev.py test-tsan` | | ✓ | |
| Headless bot matches: 20 MR12 matches of ten Sunder bots and 10 Hard-vs-Easy matches; crash, desync, end, stuck, still, economy and balance checks, each utility at least once per Normal match (MVP_PLAN 5.5 and M6, bots.md 8) | `dev.py test-bots` (`bot_matches.py`) | | ✓ | |
| Coverage (line/function/region, engine and tools) | `coverage.py` | | ✓ | |
| Long fuzzing (10 min per target), corpus merge | `fuzz.py` | | ✓ | |
| Memory of the 2 GB principle: a ten-player benchmark on every shipped map; peak RSS ≤ 640 MB, tracked ≤ 480 MB, each PROJECT_PLAN §3.3 category within budget (a gate: memory does not depend on the runner's speed; [hardware-lab.md §6.1](hardware-lab.md#61-memory-in-ci-informational-and-gate)) | `mem_check.py` (also in `dev.py benchmark`) | | ✓ | |
| Benchmarks against the baseline (informational) | `bench.py` | | ✓ | |
| Frame-rate, memory and load-time gates | `benchmark_world`, `timedemo`, hardware-lab protocol | | | ✓ |
| Mutation score of collision and pmove | `mutate.py` | on demand | | |
| Playtest packages: build both, smoke-test the extracted archives (`-version`, `-benchmap`, the no-argument start, a 60 s server with bots), publish on `mvp-*` tags (packaging.md) | `release` workflow, `package.py`, `package_smoke.py` | on tag / dispatch | | |

## 4. Test kinds

| Kind | Where | Examples |
|---|---|---|
| Unit | `tests/unit/<module>/`, `tests/client/<module>/` | containers, cvars, BSP queries, net codecs, client input |
| Property | `*_property_test.cpp` | delta codecs round-trip random states, entity pools against a model |
| Reference | `*_reference_test.cpp` | PVS against a brute-force visibility, collision against analytic shapes |
| Golden | `tests/golden/pmove`, `tests/golden/replay`, `tests/golden/render` | movement streams (1/64 u), replay checkpoints, reference images |
| Fuzz | `tests/fuzz/` (23 targets) | every loader, parser and network decoder |
| Stress / concurrency | `*_stress_test.cpp`, TSan preset | job system, audio queues, mover cycles, map cycles |
| End to end | `smoke.py`, `soak.py`, `package_smoke.py`, `spike_netsim`, `spike_d_range` | client per map, dedicated server, the extracted playtest package, netcode gate |
| Benchmarks | `tests/bench/` | `grim_bench`, `grim_client_bench`, `timedemo`, `benchmark_world` |
| Mutation | `mutate.py` | share of injected bugs the tests catch |

## 5. tools/dev.py

| Task | Runs |
|---|---|
| `build` | configure + build a preset |
| `lint` | format, tidy (`--changed`: the branch; `--touched`: uncommitted files only; `--full`: the tree), arch, suppressions, doc references, goldens, tool tests, design docs, shaders, MinGW |
| `test` | build + ctest (default preset `dev` when ccache is installed, else `linux-gcc`) |
| `test-sanitize` | `linux-asan` + ctest |
| `test-tsan` | `linux-tsan` + ctest, `spike_netsim`, dedicated server with bots |
| `test-render` | build, content, `render_check.py`, `smoke.py` |
| `test-replay` | `replay.py` (scenarios and content demos) |
| `test-fuzz` | `linux-fuzz` + `fuzz.py` + replay |
| `test-bots` | build, content, `bot_matches.py` (headless bot matches with the balance checks) |
| `benchmark` | `linux-release` `grim_bench` vs the baseline |
| `profile` | `linux-profile` (Tracy, frame pointers), timedemo + world benchmark JSON |
| `coverage` | `linux-coverage` + `coverage.py` |
| `validate` | per project in `PROJECTS`: `defc manifest`, `defc check`, FGD and catalogue drift (`--fix` rewrites them), `grimc entities --werror` on its maps ([projects.md](projects.md), [entity-schema.md](entity-schema.md)) |
| `verify` | lint, GCC tests, validate, Clang tests, sanitizers, replay, render |

`--json PATH` writes `{"tool": "dev", "task", "ok", "summary",
"duration_s", "preset", "steps": [...]}`; each step embeds its tool's own JSON
report. `--dry-run` prints the plan. Exit status 0 / 1 (a step failed) / 2.

## 6. Static analysis policy

* **Warnings.** `cmake/GrimCompilerFlags.cmake`: `-Wall -Wextra` plus the
  strict set (`-Wshadow`, `-Wconversion`, `-Wsign-conversion`, `-Wformat=2`,
  `-Wcast-qual`, `-Wundef`, `-Wextra-semi`, `-Wsuggest-override`,
  `-Wunused-parameter`, `-Wmissing-field-initializers`, GCC's
  `-Wmissing-declarations`/`-Wduplicated-*`/`-Wlogical-op`, Clang's
  `-Wshadow-all`/`-Wmissing-prototypes`/...) on every first-party target
  since QA-2 (`GRIM_STRICT_WARNINGS_EXEMPT` is empty). MSVC: `/W4 /WX` with
  the strict conversions (C4244, C4267) and unused parameters (C4100)
  enabled; the `windows-msvc` CI job also fails on any `D####` (command line)
  or `LNK####` warning, which `/WX` does not cover. Targets set their own
  exception model (CMake's default `/EHsc` is removed from
  `CMAKE_CXX_FLAGS`).
* **clang-tidy 18** (`.clang-tidy`): bugprone, clang-analyzer, concurrency,
  performance, portability and selected core-guidelines, modernize,
  readability and misc checks; every disabled check carries its reason. QA-2
  decisions:
  * `bugprone-suspicious-memory-comparison` stays on. Bit-exact comparisons
    of simulation state (prediction, demos, replays) go through
    `grim::bit_equal` (engine/core/bit_equal.h), the one documented
    `memcmp`.
  * `cppcoreguidelines-init-variables`: **not enabled**. Its 77 findings are
    locals assigned on every path of a following branch or switch. Reads of
    uninitialised values are caught by `-Wuninitialized` /
    `-Wmaybe-uninitialized` (errors), `-Wsometimes-uninitialized` and the
    analyzer's `core.uninitialized` checks; forced dummy initialisers would
    hide exactly those reports.
  * `bugprone-implicit-widening-of-multiplication-result`: **not enabled**.
    Its 90 findings are `u32 × u32` offsets into buffers whose sizes the
    loaders bound far below 2³² (format limits, checked by the loaders and
    fuzzed by 23 targets). Revisit if a format or pool can exceed 4 GiB.

  Coding guide decisions ([coding-guide.md](coding-guide.md), ADR-0017):
  * **Function size.** `readability-function-size` rejects a function
    longer than 150 lines, `readability-function-cognitive-complexity` one
    above 100 (code inside macros is not counted, so doctest `CHECK`s and
    `GRIM_TRY` do not make a function "complex"). The guide asks for about
    60 lines; ADR-0017 says when the limit drops to 100.
  * **Names.** `readability-identifier-naming` checks the convention of
    architecture.md §4; `readability-inconsistent-declaration-parameter-name`
    is **enabled** (QA-2 had left it out as "style only": a parameter that
    is called `m` in the header and `matrix` in the source makes the header
    comment harder to follow). When the two differ, the header's name wins.
  * **Macros.** `cppcoreguidelines-macro-usage` allows only `GRIM_*` and
    `GAME_*` function-like macros; a table macro that is defined, expanded
    and undefined in one place carries a `NOLINT` with that reason.
  * **File-local code** lives in an unnamed namespace
    (`misc-use-anonymous-namespace`); a header never says `using namespace`
    (`check_arch` rule `header-no-using-namespace`).
  * Also enabled: `readability-else-after-return`,
    `readability-simplify-boolean-expr` (no De Morgan rewrites),
    `google-explicit-constructor`, `modernize-use-default-member-init`,
    `misc-unused-parameters`, `modernize-loop-convert`.
  * **Measured and not enabled**, with counts and reasons, in the guide's
    section 12. Two were tried and rejected because their fixes mislead:
    `readability-make-member-function-const` and
    `cppcoreguidelines-prefer-member-initializer`.
  * **clang-tidy's automatic fixes are suggestions.** `tidy.py --fix`
    applies them; read every one. When this guide was adopted, the loop,
    parameter-name and member-initialiser fixes each produced changes that
    compiled and were wrong for the code (a worse name pushed into a header,
    `long` for a fixed-width type, reordered constructor statements).
* **Sanitizers.** ASan + UBSan (GCC preset, every push), TSan (Clang 18,
  nightly), libFuzzer + ASan + UBSan (Clang 18). UBSan and TSan suppressions
  in `tools/ci/ubsan.supp` and `tools/ci/tsan.supp` need reasons.

## 7. Render test contract

The client is driven by render_check.py and smoke.py only through the
command-line options, commands and cvars listed in
[tests/render/README.md §2](../../tests/render/README.md#2-the-render-test-contract);
any client change keeps their meaning. References exist per renderer profile
(today Mesa llvmpipe); a new profile starts as a compare-only report. Updates
go through `render_check.py --update --reason ...`, a `Golden-Update:`
trailer and an image review.

## 8. Known gaps

* D3D11 and hardware-GPU render paths are compiled and syntax-checked, never
  executed in CI; references exist only for llvmpipe.
* Coverage and mutation numbers are reports, not gates.
* Performance gates need the hardware lab (Spike A, Phase 1); llvmpipe runs
  are proxies only.
