# ADR-0014: Quality gates, change control and the Definition of Done

| | |
|---|---|
| **Status** | Accepted |
| **Date** | 2026-12-15 |
| **Deciders** | Technical director, QA lead, tools engineer |
| **Supersedes** | — (extends ADR-0012) |
| **Related** | [PROJECT_PLAN §18](../PROJECT_PLAN.md#18-testing-qa-and-performance-engineering); [quality.md](../design/quality.md); [ADR-0001](ADR-0001-cpp20-engine-subset.md), [ADR-0006](ADR-0006-fixed-tick-simulation.md), [ADR-0011](ADR-0011-memory-budgets.md), [ADR-0012](ADR-0012-build-ci-testing.md) |

## Context

ADR-0012 fixed the build, the compilers and the CI matrix. The QA work of
December 2026 (QA-1, QA-2) applied the C++ engine QA principles to the
codebase: it added instrumented build modes, static analysis, fuzzing,
property and replay tests, visual regression, benchmarks, coverage and
mutation testing, and found 25 real bugs (24 in QA-1, one more by the
QA-2 protocol fuzzers). These tools only protect the project if every
change goes through them the same way, and if the outputs they compare
against (goldens, references, baselines) and the gate configuration itself
cannot drift silently. A small team also needs one obvious way to run them.

## Decision

We will treat the following as binding quality gates (details in
[quality.md](../design/quality.md)):

1. **Frameworks.** doctest for every C++ test; an in-house `grim_bench`
   harness for benchmarks (no GoogleTest, no Google Benchmark: one more large
   dependency each, and both need exceptions/RTTI choices that differ from
   the engine subset).
2. **Compilers are equal gates.** GCC 13, Clang 18 and MSVC 2022 all build
   with warnings as errors and the strict warning set (no exempt first-party
   targets; MSVC with C4244/C4267/C4100 on). Clang-only tools (clang-tidy,
   libFuzzer, source-based coverage, TSan) run in Clang 18 presets; LLVM 18
   is installed on the CI runners that use them.
3. **Every push** runs: builds and ctest on all compilers and ASan+UBSan,
   the MinGW syntax check, the content build, the `lint` job (clang-format
   on the whole tree, clang-tidy on the changed translation units and their
   includers, architecture rules, suppression reasons, trailer checks,
   tool tests, design-doc checks) and 20 s of fuzzing per target.
   **Nightly** runs: render regression, client smoke test with timedemo,
   replay goldens on the compiled maps, a server soak, ThreadSanitizer with
   live bots, coverage, 10 minutes of fuzzing per target, benchmarks.
4. **Change control.** Approved outputs (`tests/golden/**`,
   `tests/bench/baselines/**`) change only in commits with a
   `Golden-Update: <reason>` trailer; gate configuration (`.clang-tidy`,
   `.clang-format`, sanitizer suppressions, `arch_rules.json`,
   `cmake/GrimCompilerFlags.cmake`, the `check_*.py` tools, deletions of fuzz
   regressions) only with `QA-Gate-Change: <reason>`. Every suppression of a
   warning, lint check, sanitizer report or test carries a written reason.
   `check_goldens.py` and `check_suppressions.py` enforce both.
5. **Performance gates stay on the hardware lab** (ADR-0012, hardware-lab.md).
   Timings measured in CI are informational.
6. **No save/load tests:** the game has no save files. Demos and snapshots
   are covered by round-trip, fuzz and replay tests instead.
7. **Graphics:** API validation (`-gfxdebug -gfxstrict`, exit code 3) in every
   automated client run; render references per renderer profile (Mesa
   llvmpipe today); the client keeps the render test contract
   (tests/render/README.md §2).
8. **One entry point:** `tools/dev.py` runs every task (build, lint, test,
   sanitizers, TSan, render, replay, fuzz, benchmark, profile, coverage,
   verify) the way CI does, with a JSON report.

## Consequences

### Positive

* A contributor can run exactly what CI runs (`dev.py verify`), so most
  failures are found before the push.
* Goldens, baselines and gates cannot be "fixed" by quietly regenerating
  them; history explains every change.
* Protocol and file decoders are fuzzed continuously, which already found a
  range bug in `move_vars_sanitize` reachable from a hostile server.

### Negative

* Per-push CI time grows (lint, short fuzz). Mitigation: tidy runs on
  changed files only; fuzzing is time-boxed; nightly jobs carry the long runs.
* The strict warning set and tidy checks cost churn on new code. Mitigation:
  each enabled check was measured first; noisy checks are disabled with a
  reason (quality.md §6), and decisions are revisited at gate reviews.
* llvmpipe references do not cover hardware GPUs or D3D11; those paths are
  checked on the lab rigs at milestones.

## Alternatives considered

| Option | Why not |
|---|---|
| GoogleTest + Google Benchmark | Heavier dependencies, exception-based assertions; doctest and `grim_bench` already cover the needs |
| Reviews only, no trailer checks | Golden and gate drift was the most common silent regression source in the QA-1 audit |
| Performance gates in CI | Shared runners vary by tens of percent between runs; gates would flap |
| Whole-tree clang-tidy per push | 30+ minutes on CI runners; changed-files mode plus nightly coverage of the rest is enough |

## Phase 0 evidence and validation

QA-1 (commit `a80f05d`) and QA-2 (December 2026): all configurations build
with 0 warnings; 45 ctests pass on GCC; 23 fuzz targets replay clean; 49
render cases pass with bit-identical repeats; smoke 8/8 including timedemo;
replay goldens within tolerance. Validated continuously by CI.

## Revisit triggers

* A gate flaps (fails without a code change) more than twice in a month.
* Per-push CI exceeds 25 minutes wall time.
* A real bug escapes to a playtest that an existing tool should have caught.
* A new renderer profile (hardware GPU in CI) becomes available.

## References

* [quality.md](../design/quality.md) — the Definition of Done, task sequence and tool map.
* `tools/dev.py`, `tools/ci/*.py`, `.github/workflows/ci.yml`.
