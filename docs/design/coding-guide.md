# Coding guide

| | |
|---|---|
| **Status** | v1, 2026-12-15 |
| **Owners** | Technical director, QA lead |
| **Decision** | [ADR-0017](../adr/ADR-0017-coding-guide.md) (builds on [ADR-0001](../adr/ADR-0001-cpp20-engine-subset.md) and [ADR-0014](../adr/ADR-0014-quality-gates.md)) |
| **Related** | [architecture.md](architecture.md) (layout, layering, conventions), [quality.md](quality.md) (Definition of Done, gates), [core.md](core.md) (the engine's own containers and helpers), [glossary](../glossary.md) |

How code in this repository is written, and why. It is for anyone who changes
the code: a new engineer, a contributor who knows C++ but not game engines,
or an AI agent. Read sections 1 to 3 before your first change; use the rest
as a reference.

The guide adapts a general C++20 guide (correct, clear, simple, fast; KISS,
DRY, YAGNI) to this codebase. Where the general advice and this repository
differ, section 12 says which way we went and why. Section 13 lists the
tools that check each rule, so the rules do not depend on anyone's memory.

## 1. Priorities

When two goals pull in different directions, the earlier one wins:

1. **Correct.** No undefined behaviour, leaks or data races. The simulation
   gives the same result on every machine ([ADR-0006](../adr/ADR-0006-fixed-tick-simulation.md)).
2. **Clear.** Someone new to the file understands it in one pass.
3. **Simple.** The least code and the fewest ideas that solve the problem in
   front of you.
4. **Fast.** Speed matters in a game engine, but only measured speed: change
   code for performance when a benchmark or the profiler shows a cost
   (`python3 tools/dev.py benchmark`, `profile`), and say so in a comment.

The repository's own conventions come before any general rule, including the
ones in this guide's source. A codebase that is the same everywhere is worth
more than a locally better idea.

## 2. Finding your way

* **Every header starts with a comment** that says what the file is for and
  shows how to use it. Start there, not in the `.cpp`.
* **Every module has a design document** in this folder; the table in
  [CLAUDE.md](../../CLAUDE.md#where-things-are) maps directories to documents.
  The document explains the design; the header explains the interface.
* **Names tell you where code lives.** `render_*` functions are in
  `engine/render`, `sv_*` files are the game server, `cl_*` the game client,
  `gw_*` the game world. A file holds one thing and is named after it.
* **Words you do not know** are in the [glossary](../glossary.md) (engine and
  process terms) and in [PROJECT_PLAN Appendix B](../PROJECT_PLAN.md) (game
  terms).
* **Tests show intended use.** `tests/unit/<module>/` mirrors the module
  directories.

## 3. KISS: keep it simple

Write the most direct solution that a C++ programmer without engine
experience can follow.

* **One job per function.** If you need "and" to describe it, split it. A
  function that works through several stages calls one named function per
  stage, so its body reads like a table of contents. This is the whole of
  the map loader's validation (`engine/bsp/bsp_map.cpp`); before this guide
  it was one function of 286 lines:

  ```cpp
  Status BspMap::validate_and_bind() {
      GRIM_TRY(bind_entity_text());
      GRIM_TRY(bind_lumps());
      GRIM_TRY(validate_planes());
      GRIM_TRY(validate_materials());
      GRIM_TRY(validate_vertices_and_indices());
      GRIM_TRY(validate_lightmap_pages());
      GRIM_TRY(validate_faces());
      GRIM_TRY(validate_leafs());
      GRIM_TRY(validate_nodes());
      GRIM_TRY(validate_models());
      GRIM_TRY(validate_tree_shape());
      GRIM_TRY(validate_brushes());
      GRIM_TRY(bind_light_grid());
      return {};
  }
  ```

* **Size.** Aim for functions of about 60 lines or fewer. The hard limit is
  **150 lines** and a **cognitive complexity of 100** (a measure of nested
  branches and loops); clang-tidy rejects anything above. ADR-0017 says when
  the limit is lowered to 100 lines. The tool cannot measure the body of a
  doctest `TEST_CASE`, so the same aim applies there by review: one
  behaviour per test case, `SUBCASE`s for variants.
* **Shared state between steps.** When the steps of one job need the same
  handful of values, put them in a small struct that the steps take as a
  parameter, instead of passing eight arguments or using globals.
* **Flat control flow.** Return early on the error or the trivial case; do
  not nest the main path inside `if`s. No `else` after a `return`.
* **Plain things first.** Start with a function or a struct. Add a class
  hierarchy, a template or a pattern only when a second real case needs it.
* **No clever code.** No template metaprogramming, no surprising operator
  overloads, no macros that hide control flow. `GRIM_TRY` is the one macro
  that returns from the calling function; it exists because error
  propagation is everywhere (section 8).
* **Say the type** unless it is obvious from the right-hand side or noisy
  (`auto it = map.find(key)`, `for (const auto& entry : entries)`).

## 4. DRY: one source of truth

Every rule, constant and format is written down once.

* **Constants have names**: `inline constexpr u32 kMaxTrails = 128;` in the
  header of the module that owns the limit. Mathematical constants come from
  `engine/core/math_scalar.h` (`kPi`, `kTwoPi`, `kDegToRad`).
* **Formats have one definition.** File formats are structs in
  `engine/formats/`; tools write them and the engine reads them through the
  same header. Network fields are one table (`game/shared/net_fields.cpp`).
  Map entities are declared once in `content/defs/entities.gdf`; the editor
  file and the catalogue are generated from it.
* **Rule of three.** Extract a shared function when the same logic appears a
  third time, or when two copies must always change together. Two pieces of
  code that only look alike and change for different reasons stay separate:
  a wrong abstraction costs more than a little repetition.
* **Shared code goes down, not sideways.** A helper used by two modules moves
  to the lowest module both may depend on (`engine/core` for engine-wide
  helpers such as `perpendicular_basis`, `game/shared` for client and
  server). Check [architecture.md §2](architecture.md#2-dependency-rules)
  before adding a dependency.
* **Let the compiler write it**: `bool operator==(const T&) const = default;`
  instead of comparing members by hand.

## 5. YAGNI: build what is needed now

* **No speculative code.** No parameters, options, extension points or
  interfaces "for later". A function nobody calls is deleted, not kept in
  case; version control remembers it. (ADR-0017 records the 106 unused
  functions removed when this guide was adopted.)
* **No commented-out code**, no `#if 0`, no `TODO` without an owner: open
  questions go to [open-decisions.md](open-decisions.md).
* **No new dependency** for something the engine, the standard library or
  twenty lines can do. Third-party code comes through vcpkg only
  ([ADR-0015](../adr/ADR-0015-vcpkg-dependencies.md)).
* **Link what you include.** A CMake target lists the modules whose headers
  it includes and nothing more.
* **Generalise on the second use.** The engine names no game
  ([ADR-0016](../adr/ADR-0016-general-purpose-engine.md)); beyond that rule,
  code becomes general when a second user exists (`examples/sandbox` is the
  second user of the engine).
* **The roadmap follows the same rule.** A module, tool or library is added
  in the phase whose game feature first uses it, and engine work is built in
  a form any game could use
  ([PROJECT_PLAN §19.0](../PROJECT_PLAN.md#190-scope-rules-for-every-phase),
  [ADR-0018](../adr/ADR-0018-roadmap-scope.md)).

## 6. Where code goes

The layout is in [architecture.md §1](architecture.md#1-repository-layout).
The rules that matter day to day:

* **One component per header and source pair**, named for what it holds
  (`trail.h`, `trail.cpp`). Adding a `.cpp` needs no CMake edit.
* **Headers** use `#pragma once`, include what they use with
  repository-rooted paths (`#include "engine/core/log.h"`), and keep
  definitions in the `.cpp` unless they are templates, `constexpr` or small
  `inline` accessors.
* **Namespaces.** Engine code is in `grim`, game code in `game`, each tool in
  its own (`grimc`, `texc`, ...). Helpers used by one file live in an unnamed
  namespace in that file, not behind `static`. A header never says
  `using namespace`: it would change name lookup in every file that includes
  it. Name what the header uses inside its own namespace
  (`using grim::Vec3;`) or write the qualified name. In a `.cpp` file
  `using namespace grim;` is fine.
* **Dependencies point one way.** `engine/*` never includes `game/*`;
  `game/shared` (the simulation) includes no rendering, audio, platform or
  network code, so it can run and be tested headless. `check_arch.py` enforces
  the full matrix.
* **Platform and backend code** lives in files with the suffixes `_win32`,
  `_posix`, `_gl`, `_d3d11`; nothing else uses those suffixes.

## 7. C++ in this repository

Two kinds of code follow different rules ([ADR-0001](../adr/ADR-0001-cpp20-engine-subset.md)):

| | Runtime code: `engine/`, `game/`, `apps/`, `examples/` | Tools and tests: `tools/`, `tests/` |
|---|---|---|
| Errors | `grim::Status`, `grim::Result<T>` (section 8); no exceptions, no RTTI | exceptions (`<tool>::Error`), caught in `main` |
| Containers | `grim::Array`, `FixedArray`, `Pool`, `HashMap`, `FixedString`; `std::vector` and `std::string` only at load time | the standard library |
| Memory | tagged allocators, arenas; nothing allocated per frame or tick | anything |
| Text | `printf`-style `log_*` and `FixedString::format`, checked by the compiler | `std::string`, `printf`-style |

### 7.1 Ownership and lifetime

* **Every resource has one owner that frees it** (RAII): `grim::Array` and
  `grim::Blob` own memory, `mem_new`/`mem_delete` pair inside an owning type,
  `std::lock_guard` owns a lock. No naked `new`/`delete`, no manual
  `lock()`/`unlock()`.
* **Handles, not pointers, across systems.** Renderer and audio objects are
  referred to by small handle structs (`TrailHandle{index, generation}`); a
  stale handle is detected instead of dereferenced.
* **Raw pointers and references never own.** A function that takes `T*` or
  `T&` borrows it for the call. Never return a pointer, reference, `Span` or
  `string_view` to a local.
* **Rule of zero.** If a type needs a destructor, a copy or a move operation,
  it defines or deletes all five.
* **Module-level state** is allowed in engine subsystems behind
  `x_init()`/`x_shutdown()` (one renderer, one audio device). The simulation
  in `game/shared` has none: everything it needs is passed in, which is what
  makes prediction and replays possible.

### 7.2 Types and interfaces

* `const` by default; `constexpr` for what the compiler can compute.
* Initialise variables where they are declared. A local that every branch of
  the next `switch` assigns may be left uninitialised: the compilers and the
  static analyzer reject a read before a write, and a dummy value would hide
  that report (quality.md §6).
* Fixed-width types from `engine/core/types.h`: `u8`…`u64`, `i8`…`i64`,
  `f32`, `f64`, `usize`. No mixed signed and unsigned arithmetic and no
  silent narrowing: both are compile errors.
* Pass small types by value (`Vec3`, handles, `std::string_view`,
  `grim::Span<T>`), others by `const&`. Return by value; return a struct or a
  `Result<T>` rather than several out-parameters. An out-parameter is fine
  where the caller supplies the storage (`bool find(Key, Value* out)`,
  filling a caller's buffer).
* `enum class` for choices; a plain `enum` with a fixed underlying type only
  for bit flags that are combined with `|` (`CVAR_SERVER | CVAR_CHEAT`).
* `nullptr`, `using` aliases, named casts (`static_cast`), never C casts.
* One-argument constructors are `explicit`; overrides say `override`; move
  operations are `noexcept`. `Result` and `Status` are `[[nodiscard]]`, so an
  ignored error does not compile.
* A parameter has the same name in the header and in the `.cpp`.

### 7.3 C++20 features

| Feature | Use |
|---|---|
| Concepts (`std::integral`, `requires`) | yes, to constrain a template instead of a bare `typename T` |
| Defaulted `operator==` / `operator<=>` | yes |
| Designated initialisers (`{.width = 4}`) | yes, for aggregates with several fields |
| Range-based `for`, `std::span`, `std::string_view`, `starts_with`, `contains` | yes |
| `<algorithm>` and `std::ranges` algorithms, views | yes where they read more clearly than a loop; no views that allocate in runtime code |
| `std::format`, iostreams | no (section 12) |
| `std::jthread`, `std::thread` | only inside the job system and the platform layer (`check_arch` rule `runtime-threads`) |
| Coroutines, modules | no |

### 7.4 Macros

Constants, inline functions and templates come first. A macro is allowed for
what the language cannot do (file and line in an assert, a compiler
attribute, a table expanded two ways) and is named `GRIM_*` in the engine or
`GAME_*` in game code so that it cannot be mistaken for a function.

## 8. Errors

One strategy per kind of code, never mixed:

* **Runtime code returns errors as values.** A function that can fail
  returns `grim::Status` (success or an error) or `grim::Result<T>` (a value
  or an error). `GRIM_TRY(expr)` passes an error to the caller:

  ```cpp
  grim::Status save_config(const char* path) {
      GRIM_TRY(write_header(path));   // returns the error if write_header failed
      GRIM_TRY(write_cvars(path));
      return {};                      // success
  }
  ```

  "Not found" as a normal outcome is a `bool`, a null pointer or an invalid
  handle, as the function's comment says.
* **Tools throw.** Each tool has one `Error` type derived from
  `std::runtime_error`; `main` catches it, prints the message and returns a
  non-zero exit code.
* **Asserts are for bugs.** `GRIM_ASSERT(cond)` states something that is
  always true if the code is right (an index within a container the same
  function sized). It is not error handling: never assert on file contents,
  network data or user input.
* **Check at the boundary, trust inside.** Files, packets, console input and
  command lines are validated where they enter (loaders return
  `ErrorCode::Corrupt`; every decoder has a fuzz target). Past that point the
  data is known to be valid and is not re-checked.
* **Never drop an error.** No empty `catch`, no discarded `Status`. Handle it
  or return it.
* **Messages say what failed and with which value**:
  `"gbsp: node 12 plane out of range"`, not `"invalid map"`.

## 9. Comments and names

* **Names do most of the work.** Full words; nouns for types and variables,
  verbs for functions, `is_`/`has_` for booleans. Short names (`i`, `n`, `v`,
  `t`) are fine for a loop index or in a formula a few lines long.
  Style: `snake_case` functions, variables and files; `PascalCase` types;
  `kPascalCase` constants; private members end in `_`.
* **File comment.** Every file starts with a `//` comment. In a header: what
  the file is for, how to use it (a short example), and anything a caller
  must know (units, threading, ownership). In a `.cpp`: one or two lines on
  what it implements, with a pointer to the header.
* **Declarations** get a `//` comment when the name and types do not already
  say everything: preconditions, what is returned on failure, ownership.
* **Inside functions, comment why**, not what: a decision that is not
  obvious, an invariant, a workaround with its cause. Delete a comment that
  repeats the code.
* **Keep comments true.** Change the comment in the same commit as the code.
* **Suppressions carry their reason** in the same comment:
  `// NOLINT(check-name): why this case is fine`.
* **Design documents** explain what spans files; update the module's document
  with the change (quality.md, Definition of Done 12).

## 10. Production readiness

[quality.md](quality.md) is the reference; in short, a change is finished
when it builds with zero warnings on GCC, Clang and MSVC, passes every test
also under the address and undefined-behaviour sanitizers, has a test for new
behaviour and a regression test for every bug, and is clean under
`python3 tools/dev.py lint`. Also:

* **Undefined behaviour is a bug** even when the program seems to work:
  bounds, lifetimes, signed overflow, uninitialised reads.
* **Threads.** Shared mutable state is avoided; where it exists it is guarded
  by a mutex or is a single `std::atomic`, and the header says which thread
  may call what.
* **No machine details in code**: no absolute paths, credentials or host
  names; settings are cvars or command-line options. Nothing secret is
  logged.

## 11. Working practice

1. **Read first.** The header comment, the design document, the tests.
2. **Reuse before writing.** Look in the module, then `engine/core`
   ([core.md](core.md)), then the standard library; only then write new code.
3. **Stay in scope.** Make the smallest change that fully solves the task. No
   unrelated renames or reformatting. Report a problem you notice (in the
   pull request or the status report) instead of fixing it silently.
4. **Build and test.** The standard task sequence is in
   [quality.md §2](quality.md#2-the-standard-task-sequence).
5. **Report honestly.** Say what changed, what was verified and how, and what
   was not.

Before you call a change finished:

- [ ] Zero warnings, all tests pass, `dev.py lint` is clean.
- [ ] No duplicated logic, no unused code, nothing nobody asked for.
- [ ] Every resource has an owner that frees it.
- [ ] Headers and comments describe the code as it now is.
- [ ] No simpler version would do the same job.

## 12. The general guide, rule by rule

What this repository does with each rule of the general C++20 guide.
**Adopted** means as written; **adjusted** means the intent is kept in a
different form; **not adopted** means we deliberately do something else.

| General rule | Here | Why |
|---|---|---|
| Priorities: correct, clear, simple, fast; project conventions first | adopted (§1) | |
| KISS, DRY, YAGNI | adopted (§3–§5) | |
| Layout `include/`, `src/`, `.hpp` | adjusted: module directories, `.h`, repository-rooted includes | the layout predates the guide and names the module in every include |
| One component per file pair, `#pragma once`, unnamed namespaces, no `using namespace` in headers | adopted (§6) | `misc-use-anonymous-namespace`, `check_arch` rule `header-no-using-namespace` |
| "Include exactly what the file uses" | adopted as a rule, not as a gate | `misc-include-cleaner` reports 6,568 findings, most of them umbrella headers (`math.h`) used on purpose |
| One-way dependencies, core logic free of I/O | adopted, stricter: a checked layering matrix | `check_arch.py` |
| One CMake target per library, C++20, no extensions | adopted | `grim_add_module` |
| RAII, no naked `new`/`delete` | adopted with the engine's owners instead of `unique_ptr` in runtime code (§7.1) | tagged allocators and arenas give per-system memory budgets (ADR-0011) |
| Rule of zero or five | adopted | `cppcoreguidelines-special-member-functions` |
| `const` by default | adopted as a rule, not as a gate | `misc-const-correctness` would change 600+ declarations; see ADR-0017 |
| Initialise every variable | adjusted (§7.2) | forced dummy values hide the compilers' uninitialised-read reports |
| `std::string_view`, `std::span` parameters, return by value | adopted (`grim::Span` is the engine's `span`) | |
| No out-parameters | adjusted: allowed where the caller supplies storage (§7.2) | no allocation per frame; `Result<T>` covers the rest |
| `enum class`, `nullptr`, `using`, named casts | adopted; plain `enum` for bit flags only | flag sets are combined with `|` |
| `explicit`, `override`, `noexcept` moves | adopted | clang-tidy, `-Wsuggest-override` |
| `[[nodiscard]]` on results that must be checked | adopted on the types (`Result`, `Status`), not on every function | the type carries it everywhere at once |
| Concepts, defaulted comparisons, designated initialisers, ranges | adopted (§7.3) | |
| `std::format` instead of `printf` | not adopted | runtime code has no allocation and no exceptions; `printf`-style calls are type-checked by the compilers (`GRIM_PRINTF_FMT`, `-Wformat=2`) |
| `std::jthread` | adjusted: threads are created only by the job system and the platform layer | determinism; `check_arch` rule `runtime-threads` |
| No macros for constants or functions | adopted (§7.4) | `cppcoreguidelines-macro-usage` |
| `std::array`/`std::vector`/`std::string` instead of C arrays and strings | not adopted in runtime code; adopted in tools and tests | ADR-0001: fixed arrays and `FixedString` give allocation-free, bounded storage; file formats are plain structs |
| No global mutable state | adjusted (§7.1): none in the simulation, module state in engine subsystems | one device, one renderer; `game/shared` is checked by `check_arch` |
| No mixed-sign arithmetic or silent narrowing | adopted | `-Wconversion -Wsign-conversion` are errors |
| Exceptions for failures, `optional` for "nothing" | adjusted (§8): values in runtime code, exceptions in tools | ADR-0001 |
| `assert` for programmer errors; validate at boundaries; never swallow errors | adopted (§8) | fuzz targets, `bugprone-empty-catch`, `[[nodiscard]]` |
| Names: full words, verbs and nouns, `is_`/`has_` | adopted (§9) | |
| `///` Doxygen comment on every public function | adjusted: a file comment with an example in every header, `//` comments on declarations that need them, design documents | the repository has no Doxygen build; a file comment plus a design document reads better for a newcomer than a comment per function repeating its name |
| Comment why, keep comments accurate, current README | adopted (§9) | |
| Strict warnings as errors, clang-format, clang-tidy, tests, sanitizers | adopted (quality.md) | |
| Pinned dependencies | adopted | vcpkg, ADR-0015 |
| Working practice and the final checklist | adopted (§11) | |

clang-tidy checks that were measured for this guide and left out, with the
number of findings on the whole tree at the time:

| Check | Findings | Why it is not a gate |
|---|---|---|
| `misc-include-cleaner` | 6,568 | umbrella headers are intended |
| `modernize-use-nodiscard` | 771 | `Result`/`Status` are already `[[nodiscard]]`; the rest are accessors |
| `misc-const-correctness` | 628 | style churn in every file for locals the reader can already see are not reassigned |
| `readability-isolate-declaration` | 453 | `f32 x, y, z;` is normal in math code |
| `cppcoreguidelines-avoid-non-const-global-variables` | 414 | cvars and module state are globals by design (§7.1) |
| `cert-err33-c` | 168 | `snprintf`/`fprintf` return values in logging and tools |
| `cppcoreguidelines-pro-type-member-init` | 91 | plain structs filled by loaders and codecs right after declaration |
| `readability-magic-numbers`, `readability-identifier-length`, `readability-braces-around-statements`, `readability-uppercase-literal-suffix` | thousands | formulas, loop indices and the formatting style contradict them |
| `cppcoreguidelines-pro-bounds-*`, `-pro-type-vararg`, `-pro-type-reinterpret-cast` | thousands | fixed arrays, `printf`-style logging and byte codecs are the engine subset (ADR-0001) |
| `readability-make-member-function-const` | 6 | five of the six were test fixtures whose methods change engine state through module functions; `const` would mislead |
| `cppcoreguidelines-prefer-member-initializer` | 12 | the suggested fix moves statements out of constructor bodies whose order matters (a builder call between two assignments) |

## 13. What checks each rule

| Rule | Checked by |
|---|---|
| Formatting | `clang-format` 18 (`tools/ci/format.py`) |
| Warnings, conversions, shadowing, unused code inside a file, `printf` argument types | compiler flags (`cmake/GrimCompilerFlags.cmake`), three compilers in CI |
| Function length and complexity (§3) | clang-tidy `readability-function-size`, `readability-function-cognitive-complexity` |
| Early returns, simple conditions (§3) | `readability-else-after-return`, `readability-simplify-boolean-expr` |
| Naming (§9), same parameter names in header and source (§7.2) | `readability-identifier-naming`, `readability-inconsistent-declaration-parameter-name` |
| `explicit`, member defaults, unused parameters (§7.2) | `google-explicit-constructor`, `modernize-use-default-member-init`, `misc-unused-parameters` |
| Range-based `for`, macros, unnamed namespaces (§6, §7) | `modernize-loop-convert`, `cppcoreguidelines-macro-usage`, `misc-use-anonymous-namespace` |
| Rule of five, `override`, `nullptr`, `using`, casts | clang-tidy (`cppcoreguidelines-special-member-functions`, `modernize-*`, `cppcoreguidelines-pro-type-cstyle-cast`) |
| Layering, banned runtime APIs, header ownership, link dependencies, no `using namespace` in headers (§6, §7) | `tools/ci/check_arch.py` |
| Suppressions have reasons (§9) | `tools/ci/check_suppressions.py` |
| Cited documents, sections and ADRs exist (§9, keep comments true) | `tools/ci/check_doc_refs.py` |
| Memory errors, undefined behaviour, data races | ASan + UBSan on every push, TSan nightly |
| Untrusted input (§8) | fuzz targets, corpus replay in every build |
| Determinism | replay goldens (`dev.py test-replay`) |
| Unused functions across files (§5), duplicated code (§4), comments, names beyond their case | review; ADR-0017 describes the scans used when this guide was adopted |

All of the above run with `python3 tools/dev.py lint` and `test`, and in CI
on every push.
