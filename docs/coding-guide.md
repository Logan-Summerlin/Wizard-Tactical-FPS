# Coding guide

For anyone who changes the code: an engineer new to the project, or an AI agent. The conventions of the repository come
before any general rule. Layout and layering are in [architecture.md](architecture.md), tests in
[testing.md](testing.md).

## 1. Priorities

When two goals pull apart, the earlier one wins:

1. **Correct.** No undefined behaviour, leaks or races; the simulation gives the same result everywhere.
2. **Clear.** Someone new to the file understands it in one pass.
3. **Simple.** The least code and the fewest ideas that solve the problem in front of you.
4. **Fast.** Only where a measurement shows a cost; say so in a comment.

## 2. Simplicity

* **One job per function.** A long job is a list of named steps, so the body reads like a table of contents. Aim for 60
  lines; clang-tidy rejects more than 150 lines or a cognitive complexity above 100. State that several steps share goes
  in a small struct they take as a parameter.
* **Flat control flow.** Return early on errors and trivial cases; no `else` after `return`.
* **Plain things first.** A function or a struct before a class hierarchy or a template. No clever macros or template
  metaprogramming; `GRIM_TRY` is the one macro that returns from its caller.
* **Write each rule once.** Constants, formulas and formats have one definition: file formats in `engine/formats/`,
  network fields in `game/shared/net_fields.cpp`, map entities in `content/defs/entities.gdf`. Share a helper at the
  third copy, or at the second when both must always change together, in the lowest module both users may depend on.
  Code that only looks alike stays separate.
* **Build what is needed now.** No options, parameters or interfaces for later; delete what nothing calls; no
  commented-out code. No new dependency for what twenty lines can do.
* **Generalise at the second use.**

## 3. Two kinds of code

| | Runtime: `engine/`, `game/`, `apps/`, `examples/` | Tools and tests: `tools/`, `tests/` |
|---|---|---|
| Errors | `grim::Status`, `grim::Result<T>`; no exceptions, no RTTI | the tool's `Error` exception, caught in `main` |
| Containers | `grim::Array`, `FixedArray`, `HashMap`, `FixedString`; `std::vector` and `std::string` only while loading | the standard library |
| Memory | tagged allocators and arenas; nothing allocated per frame or tick | anything |
| Text | `printf`-style `log_*` and `FixedString::format`, checked by the compiler | anything |

Header-only, non-allocating parts of the standard library (`<span>`, `<string_view>`, `<algorithm>`, `<atomic>`) are
fine everywhere. Not used: `std::format`, iostreams, coroutines, modules, `std::thread` outside the platform
layer.

## 4. C++ rules

* **Ownership.** Every resource has one owner that frees it (`Array`, `Blob`, `mem_new` / `mem_delete` in an owning
  type, `lock_guard`). Raw pointers and references only borrow. Objects of other systems are named by handles (index +
  generation), so a stale one is detected instead of dereferenced. A type that needs a destructor defines or deletes all
  five special members.
* **State.** Engine subsystems may keep module state behind `x_init()` / `x_shutdown()`. `game/shared` has none.
* **Types.** `u8`…`u64`, `i8`…`i64`, `f32`, `f64`, `usize` from `engine/core/types.h`. No mixed-sign arithmetic, no
  silent narrowing (compile errors). `const` by default. `enum class`; a plain `enum` only for flags combined with `|`.
* **Interfaces.** Small types by value, others by `const&`; return by value, a struct or a `Result<T>`. Out-parameters
  only where the caller supplies the storage. One-argument constructors are `explicit`, overrides say `override`. A
  parameter has the same name in header and source.
* **Locals** are initialised where declared, except one that every branch of the next `switch` assigns: a dummy value
  would hide the compiler's uninitialised-read report.
* **Headers** use `#pragma once`, repository-rooted includes (`#include "engine/core/log.h"`) and never
  `using namespace`; name what they use (`using grim::Vec3;`). File-local helpers live in an unnamed namespace.
* **Macros** are `GRIM_*` or `GAME_*`, only for what the language cannot do.
* **Bit-level state comparisons** use `grim::bit_equal`, not `memcmp` or `==` on floats.

## 5. Errors

* Runtime code returns errors as values: `GRIM_TRY(expr)` passes one to the caller. "Not found" as a normal outcome is a
  `bool`, a null pointer or an invalid handle.
* `GRIM_ASSERT` states what is always true if the code is right. Never assert on files, packets, console or user input.
* Check at the boundary, trust inside: loaders and decoders validate every offset, count and range and return
  `ErrorCode::Corrupt`; later code does not re-check.
* Never drop an error. Messages say what failed and with which value: `"gbsp: node 12 plane out of range"`.

## 6. Names and comments

* `snake_case` functions, variables and files, `PascalCase` types, `kPascalCase` constants, private members end in `_`.
  Full words; `is_` / `has_` for booleans. Prefixes tell where code lives: `sv_` server, `cl_` client, `gw_` game world,
  `bot_` bots.
* Every file starts with a `//` comment: what it is for and, in a header, what a caller must know (units, threads,
  ownership).
* Comment **why**, not what: a decision that is not obvious, an invariant, a workaround with its cause. Change the
  comment with the code. Do not cite documents, tickets or dates in comments.
* A suppression (`NOLINT`, `-Wno-*`, a pragma, a sanitizer or test skip) carries its reason in the same comment.

## 7. Working practice

1. Read the header comment, the document of the area and the tests in `tests/unit/<module>/` first.
2. Reuse before writing: the module, then `engine/core`, then the standard library.
3. Write the failing test, make it pass, and add a regression test for every bug you fix.
4. Stay in scope. Report a problem you notice instead of fixing it silently.
5. Say what you verified and what you did not.

Automatic fixes of clang-tidy are suggestions: read each one. Some checks are off on purpose because they fight the code
base (`misc-include-cleaner`: umbrella headers are intended; `misc-const-correctness`, `modernize-use-nodiscard`: churn
without a finding; `cppcoreguidelines-prefer-member-initializer`: its fix reorders statements that depend on their
order).
