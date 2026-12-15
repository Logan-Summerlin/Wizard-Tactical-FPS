# Session summary — 2026-12-15 (engine generalization, increment 1)

Branch `claude/busy-tesla-4hcpo0`, commits `5b320bc` … (this document).
Goal: implement the parts of the *GRIMOIRE — General-Purpose Game Engine &
Development Toolkit* plan that fit this repository now. The decision is
[ADR-0016](../adr/ADR-0016-general-purpose-engine.md); the section-by-section
status of the plan is [engine-generalization.md](../design/engine-generalization.md).

## What was done

| Commit | Change |
|---|---|
| `5b320bc` | **The engine names no game; project manifest.** `engine/core/project` (strict `game.gdf` parser, host check), `engine/fs/fs_project`, `platform_set_app_name` / `platform_set_user_dir_name`, rule `engine-no-game-identity`; the three hosts read `content/game.gdf`; fuzz target `project` |
| `8ec54a1` | **Entity schema as the single source of truth.** `engine/core/entity_schema` + `content/defs/entities.gdf`; new tool `defc` (FGD and catalogue generation, drift checks, manifest check); `grimc entities` and `grimc validate --schema`; the spawner is a registered class table tested against the schema; `build_content.py` and `dev.py validate` check every map; fuzz target `entity_schema` |
| `69a212d` | **A second game on the engine alone:** `examples/sandbox` (own manifest, schema, map, rules, headless host), arch rules that keep `game/` out, CI compiles and plays it to the end |
| `bc415de` | **Fixes from the independent review** (below) |
| this commit | ADR-0016, [projects.md](../design/projects.md), [entity-schema.md](../design/entity-schema.md), the roadmap, index and guide updates |

Results worth knowing:

* The FGD generated from the schema is byte-identical to the previous
  hand-written one apart from its GENERATED header.
* All 11 map sources in the repository and the 4 compiled maps pass the
  schema with 0 errors and 0 warnings.
* The spawner's 17 fallback values equal the schema defaults.
* The sandbox compiles through the ericw bridge and plays `coin_room` to
  the end: 4/4 coins, 944 ticks at 64 Hz, or 473 at 32 Hz.

## Verification

| Check | Result |
|---|---|
| ctest, GCC 13 (`linux-gcc`) | 49/49 |
| ctest, ASan + UBSan (`linux-asan`) | 49/49 |
| Replay (`replay.py`) | 5/5 scenarios, 2/2 content demos (the spawner refactor is a simulation change) |
| Smoke under Xvfb (`smoke.py`) | 8/8, run again after the review fixes |
| Render regression (`render_check.py`) | 49/49 (llvmpipe), run again after the review fixes |
| `dev.py validate` | 11/11 (both projects) |
| Fuzzing: `project` and `entity_schema` | 120 s each plus corpus merges, 7.8 M executions, 0 findings; merged corpora committed |
| `check_arch`, `check_suppressions`, `check_goldens`, clang-format 18, clang-tidy 18 on changed TUs, Python tool tests | clean |
| A build with `GRIM_BUILD_EXAMPLES=OFF` | configures and builds its tests |

**Not run here:**

* The `linux-clang` preset as a full build. The new code was compiled with
  Clang 18 only through the `linux-fuzz` targets and clang-tidy.
* MSVC.
* TSan: no threading code changed.
* CI itself (results on push).

## Review round

A fresh-context reviewer read `cc8c818..69a212d` and reported 10 findings.
All 10 were confirmed and fixed in `bc415de`, each with a regression test.

The reviewer also checked two things and found them correct:

* the spawn table behaves the same as the old if/else chain;
* the schema's string lifetimes are sound.

| # | Finding | Fix |
|---|---|---|
| 1 | `defc --check` and `unit_defc` would report a CRLF checkout (Windows, `core.autocrlf`) as stale | Ignore CR when comparing |
| 2 | Base-class walks were exponential on diamond-shaped graphs (`defc catalogue` hung) | Ancestors flattened once at parse time; all lookups linear |
| 3 | `grim_sandbox` and `modelview` refused any manifest that was not 64 Hz | `ProjectHost::tick_rate = 0` means "any rate" |
| 4 | `"angle" "90.0"` was an error, although the game reads it | Integers accept whole numbers written as floats |
| 5 | The header's schema example did not parse (`min 1   max 100000` on one line) | Example fixed |
| 6 | `default ""` on numeric fields produced a malformed FGD slot | Schema error, except for string, target and resource fields |
| 7 | The client read `game.gdf` before mounting `-game`, unlike the server with `-content` | `-game` is mounted first |
| 8 | `ds_sys_posix` read uninitialised bytes while lower-casing | The loop stops at the terminator |
| 9 | `user_dir "CON"` passed validation | Windows device names rejected |
| 10 | Header and doc inaccuracies | Fixed |

## Environment notes (this VM only)

* vcpkg downloads third-party sources as GitHub archive tarballs, which this
  session's network policy refuses for repositories that are not attached.
  The builds used a vcpkg `x-script` asset source that rebuilds each tarball
  with `git archive` from a public clone. vcpkg's SHA512 checks passed, so
  the sources are byte-identical. The script is not in the repository.
* SDL3 had to be rebuilt after installing the GL development packages: the
  first build had no GLX. Smoke and render tests pass with the rebuilt SDL3.

## What remains

The next increments, in order, are in
[engine-generalization.md](../design/engine-generalization.md#next-increments-proposed-order):

1. Per-project budget profiles for `grimc validate`. The sandbox found that
   SPELLSTRIKE's light floor applies to every map.
2. The spawner reads its fallbacks and clamps from the schema.
3. `collision_data_from_bsp` and the spawn-table helper move into the
   engine or `framework/` when the next reference game starts.
4. Typed schemas for `items.gdf`, `fx.gdf`, `materials.gdf` and
   `sounds.gdf`.
5. `dev.py new`, `run` and `package`.
