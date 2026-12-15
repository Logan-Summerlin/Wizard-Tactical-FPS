# ADR-0017: One coding guide for the repository, kept by tools

| | |
|---|---|
| **Status** | Accepted (implemented 2026-12-15) |
| **Date** | 2026-12-15 |
| **Deciders** | Technical director (requested the guide and its adoption), QA lead |
| **Supersedes** | — |
| **Related** | [coding-guide.md](../design/coding-guide.md) (the guide itself), [quality.md](../design/quality.md) §6, [architecture.md](../design/architecture.md) §4, ADR-0001 (engine subset), ADR-0012 (build, CI, testing), ADR-0014 (quality gates), ADR-0015 (vcpkg), ADR-0016 (general-purpose engine) |

## Context

By the end of Wave 4 the rules for writing code here were real but scattered:
a naming table in architecture.md §4, the engine subset in ADR-0001, the
gates in quality.md, and habits visible only in the code. Nothing said how
long a function may be, when a copy of a helper becomes a shared helper, or
what to do with code nobody calls. A newcomer had to infer the standard.

The technical director supplied a general "C++20 coding guide for AI agents"
(priorities correct > clear > simple > fast; KISS, DRY, YAGNI; project
layout; modern C++20; error handling; documentation; production readiness;
working practice) and asked for two things: adopt the parts that fit this
repository, and enact them, so that the code is maintainable and production
ready **for an educated layman programmer**: someone who knows C++ but not
this engine.

The general guide could not be adopted as written. It assumes exceptions,
standard containers, `std::format` and an `include/`/`src/` layout; ADR-0001
bans the first three in runtime code and the repository's layout is module
directories. So each rule needed a decision.

The tree was measured before anything was changed (commit `d504c9a`, about
134,000 lines of first-party C++ and 27,000 of Python):

| Question | Finding |
|---|---|
| Unused code (YAGNI) | 106 functions declared in headers that no file referenced, plus state only they read; 9 link dependencies between CMake targets that no `#include` needed |
| A bug hidden by "unused" code | `NetServerState::max_rate()` had no caller: the server's rate cap `sv_maxrate` was stored and never applied |
| Function size (KISS) | 96 % of about 6,500 functions (tests included) were 60 lines or shorter, but 27 were longer than 150 lines or above a cognitive complexity of 100 (the longest, `convert_bsp`, had 657 lines) |
| Duplication (DRY) | three helpers existed as two or three copies; the model viewer's console front end was a trimmed copy of the client's |
| Naming and style rules nobody checked | 116 names against the convention, 46 file-local functions behind `static` instead of an unnamed namespace, 41 index loops that never used the index, 20 parameters named differently in header and source, 16 function-like macros without the `GRIM_`/`GAME_` prefix |
| Orientation | 23 source files had no file comment; 6 test helper headers opened a namespace (`using namespace grim;`) for their includers |

## Decision

1. **[docs/design/coding-guide.md](../design/coding-guide.md) is the coding
   standard of this repository.** It is written for the newcomer described
   above, and it is binding like the other design documents. Its section 12
   records, rule by rule, what happened to the general guide: adopted,
   adjusted (same intent, different form) or not adopted, each with the
   reason. In summary:
   * **Adopted:** the priorities; KISS, DRY and YAGNI; one component per
     file pair, `#pragma once`, unnamed namespaces, no `using namespace` in
     headers; RAII and the rule of zero or five; `const` by default;
     `enum class`, `nullptr`, `using`, named casts, `explicit`, `override`;
     concepts, defaulted comparisons, designated initialisers; asserts for
     bugs only, validation at the boundary, no swallowed errors; names and
     comments; the working practice (read first, reuse, stay in scope, build
     and test, report honestly).
   * **Adjusted:** layout (module directories, `.h`, repository-rooted
     includes); error handling (`grim::Status` / `grim::Result<T>` in runtime
     code, exceptions in tools); documentation (a file comment with an
     example in every header plus design documents, not a Doxygen comment per
     function); owners (`grim::Array`, arenas, handles instead of
     `std::unique_ptr` in runtime code); out-parameters where the caller
     supplies the storage; plain `enum` for bit flags; module-level state in
     engine subsystems only, none in the simulation; threads only in the job
     system and the platform layer; "initialise every variable" (the QA-2
     decision in quality.md §6 stands).
   * **Not adopted:** `std::format` and iostreams, standard containers and
     the ban on C arrays in runtime code (ADR-0001); coroutines and modules.

2. **A rule that a tool can decide is a gate.** Added to `.clang-tidy`
   (warnings are errors, as for every other check):

   | Rule of the guide | Check | Setting |
   |---|---|---|
   | One job per function | `readability-function-size` | at most 150 lines |
   | | `readability-function-cognitive-complexity` | at most 100; code inside macros is not counted |
   | Flat control flow | `readability-else-after-return`, `readability-simplify-boolean-expr` | no De Morgan rewrites |
   | Names | `readability-identifier-naming` | the convention of architecture.md §4 |
   | | `readability-inconsistent-declaration-parameter-name` | reverses the QA-2 note that called it "style only" |
   | Interfaces | `google-explicit-constructor`, `modernize-use-default-member-init`, `misc-unused-parameters` | |
   | Modern C++ | `modernize-loop-convert`, `misc-use-anonymous-namespace` | |
   | Macros | `cppcoreguidelines-macro-usage` | only `GRIM_*` / `GAME_*` |

   and to `check_arch.py`: rule `header-no-using-namespace` (a header never
   opens a namespace for its includers).

   What no tool decides well stays with review: duplicated logic, unused
   functions across files, whether a comment is true, whether a name is good.

3. **Function limits.** The guide asks for functions of about 60 lines. The
   gate is 150 lines and a cognitive complexity of 100, because a gate must
   be a line nobody argues about: at 150 it rejected 27 functions that every
   reader agreed were too long; at 60 it would reject about 250, many of
   them flat tables, `switch` statements and test scenarios that read well.

4. **Checks that were measured and left out** are listed with their finding
   counts and reasons in the guide's section 12, so nobody has to measure
   them again. The larger ones: `misc-include-cleaner` (6,568 findings,
   mostly umbrella headers used on purpose), `modernize-use-nodiscard` (771;
   `Result` and `Status` already carry `[[nodiscard]]`),
   `misc-const-correctness` (628), `readability-isolate-declaration` (453),
   `cppcoreguidelines-avoid-non-const-global-variables` (414; cvars and
   module state are globals by design). Two small ones were tried and
   rejected because their fixes would mislead:
   `readability-make-member-function-const` (test fixtures that change
   engine state through module functions) and
   `cppcoreguidelines-prefer-member-initializer` (its fix reorders
   constructor bodies whose statements depend on their order).

5. **The tree was brought to the guide in the same change** (the
   "enactment"), in separate commits so each can be reviewed and reverted on
   its own:

   | Rule | What was done |
   |---|---|
   | YAGNI | 106 unused functions and the state only they read were deleted; CMake targets link only the modules they include |
   | Correct | `sv_maxrate` is applied (the rate cap that the unused accessor was meant for), with two regression tests |
   | KISS | the 27 oversized functions were split into named steps (the longest, `convert_bsp`, went from 657 lines to 26), with no change in behaviour |
   | DRY | `SpriteByName`, `perpendicular_basis` and `gfx_debug_requested` replace their copies; the client and the model viewer share one console front end, `grim::ConsoleHost` |
   | Names, modern C++, macros | every finding of the new checks was fixed by hand or with a reasoned suppression (the automatic fixes of clang-tidy were reviewed one by one; several were wrong for this code) |
   | Orientation | every source file starts with a comment; test helper headers name what they use; a [glossary](../glossary.md) explains engine and process terms; README and CLAUDE.md point newcomers to the guide |

6. **Duplication that was examined and left alone** (two copies that differ
   for a reason, under the guide's rule of three):
   * `parse_number` in `engine/core/entity_schema.cpp` (`f64`, trims
     whitespace) and `game/shared/spell_defs.cpp` (`f32`): five-line
     wrappers of the same engine function with different types and rules.
   * `MsHistogram` (`apps/spike_netsim`: 2,000 buckets, sum, maximum and
     average) and `TickHistogram` (`apps/spellstrike_ds`: 400 buckets and an
     overflow count): different ranges and fields for different reports.
   * `next_line` in `game/server/sv_state_dump.cpp` and `sv_replay.cpp`:
     different signatures; ten lines each.
   * `write_file_atomic` in `tools/modelc/cli.cpp` and `tools/texc/cli.cpp`:
     each throws its own tool's `Error`. Sharing them needs a new library for
     tools; that is worth creating at the third use.
   * The `main` functions of the four content tools look alike and parse
     different commands.

## Consequences

### Positive

* One place tells a newcomer how code is written here and why, and the same
  rules are stated to people and to agents (CLAUDE.md points to it).
* The rules that can rot silently (function size, names, macros, file-local
  linkage, parameter names) fail `dev.py lint` and CI instead of depending on
  a reviewer noticing.
* The largest functions in the map compiler, the model compiler, the spell
  system and the loaders now read as a list of named steps; each step can be
  understood and tested alone.
* Less code to read: about 500 lines of unused code are gone.

### Negative

* Splitting a function moves code; `git blame` on those functions now stops
  at the split commits. They are pure moves and are listed in the status
  report of 2026-12-15.
* Step functions need shared state. Where a step would take many
  parameters, a small context struct carries them; that is one more type to
  read. The guide says to prefer this over eight parameters.
* 150 lines is lenient. 48 functions between 101 and 150 lines remain, 52
  before (see revisit triggers).
* The size gate does not see the bodies of doctest `TEST_CASE`s: clang-tidy
  skips a function whose header comes from a macro. By a plain line count
  three test cases are longer than 150 lines (`gpk_test.cpp` 169,
  `enet_test.cpp` 167, `containers_property_test.cpp` 154). They are flat
  lists of checks and were left as they are; review keeps test cases short.
* The naming check has options to maintain (ignored patterns for
  third-party callback names, fuzz entry points, type aliases such as
  `u32`). They are commented in `.clang-tidy`.
* The model viewer's console gained the client's extra shortcuts (paste,
  word movement) as a side effect of sharing the code. Intended, but a
  behaviour change of a developer tool.
* The new checks add about two minutes to a whole-tree clang-tidy run of
  about sixteen (this VM, 4 cores); `dev.py lint` runs clang-tidy on changed
  files only.

## Alternatives considered

| Option | Why not |
|---|---|
| Adopt the general guide as written | It contradicts ADR-0001 (exceptions, standard containers, `std::format` in runtime code) and the repository layout; rewriting the engine to a style guide is the opposite of "project conventions come first", which is the guide's own first rule |
| A document without gates | The 106 unused functions, the `static` helpers and the naming drift all accumulated while review was the only check |
| clang-tidy's default limits (cognitive complexity 25) | 243 functions flagged when measured, most of them flat parsers and validators that read well; a gate that people learn to suppress protects nothing |
| A 60-line gate | about 250 functions; see decision 3 |
| Doxygen comments on every public function | There is no Doxygen build; a comment that repeats a function's name helps a newcomer less than the file comment with a usage example that every header already has |
| Gate `misc-include-cleaner`, `misc-const-correctness`, `modernize-use-nodiscard` | Thousands of edits for rules the code already follows where it matters; see decision 4 |
| A CI check for unused functions | The scan that found the 106 is a text search over declarations and references; it needs a person to read its output (macros, templates and tests produce false positives). It is described below so it can be repeated; the compilers already reject unused file-local code |
| Create `tools/common` now for the two copies of `write_file_atomic` | A library for one ten-line function; rule of three |

## Evidence and validation

* **Unused code:** a script listed every function declared in a first-party
  header and searched all first-party code (engine, game, apps, tools,
  tests, examples) for another mention of its name; each hit was read before
  deletion. The same method works again: declarations from the headers,
  `grep -w` for the name, read what has no reference.
* **Unused links:** `check_arch.py` already knows which target includes
  which module; targets were reduced to that set and the build proves it.
* **No behaviour change from the clean-up:**
  * GCC 13 and Clang 18 build with 0 warnings; ctest passes 49/49 on both
    and under ASan + UBSan; the replay goldens and `dev.py validate` pass.
  * The content compilers write the same bytes as at the base commit
    `d504c9a`: 51 model, texture and pack outputs, and 36 map conversions
    (12 maps with three option sets) compared between a `grimc` built from
    the base commit and the final one (output file, exit code and console
    text). The two compilers also agree on 4,000 deliberately damaged
    inputs, of which 1,777 end in an error.
  * Every split was compared old against new with its own inputs before
    it was merged: the spell state machine over 30 million random
    commands, the snapshot encoder on 7,335 encodes, the map, collision
    and schema loaders on 47,305, 51,305 and 30,941 inputs, the model
    compiler on 150 runs, the option parser on 2 million command lines,
    and the renderer on the 49 reference images. The status report of
    2026-12-15 has the full table and what each comparison did not reach.
* **The bug fix:** the two new netsim tests fail without the fix (the
  client is sent 96,000 bytes/s where the cap is 6,000) and pass with it.
* **The gates hold:** `python3 tools/dev.py lint` is clean on the whole
  tree with the new configuration (clang-tidy 18 over all 344 translation
  units: 0 findings).
* Function sizes after the change (same measurement as in the context
  table, tests included): about 6,700 functions, 96.5 % of them 60 lines
  or shorter, 48 between 101 and 150 lines, and no ordinary function above
  150 (the longest is 149 lines; it was 657). The functions above a
  cyclomatic complexity of 50 fell from 22 to 5.

## Revisit triggers

* The functions between 101 and 150 lines fall to 15 or fewer (48 at
  adoption): lower `readability-function-size.LineThreshold` to 100.
* A third copy of `write_file_atomic`, or any helper shared by two content
  tools beyond the engine modules they already link: create a library for
  tool code and move the copies there.
* An API reference is generated from the headers (Doxygen or similar):
  revisit the comment rule (decision 1, "adjusted").
* A check listed as "measured and left out" drops below about 50 findings
  through other work, or clang-tidy gains an option that removes its false
  positives: enable it.
* A rule of the guide is suppressed (`NOLINT`) more than ten times for the
  same reason: the rule or its option is wrong; change it instead of adding
  the eleventh suppression.

## References

* [docs/design/coding-guide.md](../design/coding-guide.md); the general guide
  it adapts was supplied by the technical director on 2026-12-15.
* [docs/design/quality.md](../design/quality.md) §1 (Definition of Done), §6
  (static analysis policy).
* `.clang-tidy`, `tools/ci/arch_rules.json` (`header-no-using-namespace`).
* Status report: [docs/status/2026-12-15-coding-guide-summary.md](../status/2026-12-15-coding-guide-summary.md).
