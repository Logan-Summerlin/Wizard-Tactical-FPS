# Session summary — 2026-12-15 (coding guide and roadmap scope)

Branch `claude/intelligent-hypatia-dslcon`, commits `db6166e` … (this
document), on top of `d504c9a`. Two requests:

1. Examine a general C++20 coding guide for agents, adopt what fits this
   repository, and enact it so that the codebase is maintainable and ready
   for a programmer who knows C++ but not this engine. Decision:
   [ADR-0017](../adr/ADR-0017-coding-guide.md); the standard is
   [coding-guide.md](../design/coding-guide.md).
2. Update the project plan to the repository's current direction, with a
   roadmap that builds the game on the general-purpose engine and does not
   grow the codebase ahead of need. Decision:
   [ADR-0018](../adr/ADR-0018-roadmap-scope.md);
   [PROJECT_PLAN](../PROJECT_PLAN.md) is now v0.2.

## What was done

| Commit | Change |
|---|---|
| `db6166e` | **YAGNI:** 106 functions that nothing called, and the state only they read, are deleted (519 lines) |
| `11248cf` | **Bug fix:** `sv_maxrate` was stored and never applied; the server now caps each client's rate. Two regression tests in the netsim suite |
| `3196995` | **YAGNI:** CMake targets link only the modules whose headers they include |
| `75e7808` | **Bug fix:** `tidy.py --fix` reported "fixes applied" when clang-tidy had failed. One tool test |
| `208d6c4` | **Mechanical rules:** every finding of the new clang-tidy checks fixed by hand or after reading the automatic fix (names, `else` after `return`, unnamed namespaces, range loops, parameter names, macros, `explicit`) |
| `1769993` | **DRY:** `SpriteByName`, `perpendicular_basis` and `gfx_debug_requested` replace their copies |
| `77fe2e1` | **Headers:** six test helper headers name what they use instead of `using namespace grim;`. New `check_arch` rule `header-no-using-namespace` |
| `4691827`, `ae1da80` | **Orientation:** every first-party source file starts with a comment that says what it holds (23 files had none) |
| `0394398` … `d04d1d3` (10 commits) | **KISS:** the 27 functions over 150 lines or over a cognitive complexity of 100 are split into named steps (table below) |
| `f30e9e4` | **DRY:** the client's and the model viewer's console front ends are one engine class, `grim::ConsoleHost`, with a unit test |
| `52ce145` | **YAGNI:** four leftovers found during the splits (an unused local, an unread counter, two ignored parameters, an unused test struct) |
| `3e91131` | `render.md`: the console commands come from `ConsoleHost` |
| `20eb8ce` | The coding guide, ADR-0017, the [glossary](../glossary.md), "New to the code?" in the README, CLAUDE.md, the design and ADR indexes, quality.md, architecture.md |
| `30e9021` | `.clang-tidy`: 12 new checks with their options (function size 150 lines, cognitive complexity 100, naming, macros, and others) |
| `357f429` | PROJECT_PLAN v0.2, ADR-0018 and the documents that follow from it |

### The split functions

Sizes are clang-tidy's line count; "cc" is cognitive complexity.

| Function | Before | After |
|---|---|---|
| `convert_bsp` (`tools/grimc/convert.cpp`) | 657 lines, cc 339 | 26 lines |
| `read_bsp2` (`tools/grimc/bsp2.cpp`) | cc 140 | 29 lines |
| `build_light_grid` (`tools/grimc/light_grid.cpp`) | cc 129 | 38 lines |
| `compile_model`, `add_primitive` (`tools/modelc/compile.cpp`) | cc 294, cc 124 | 42 and 37 lines |
| `parse_gqc` (`tools/modelc/gqc.cpp`) | cc 136 | 19 lines |
| `Model::parse` (`engine/anim/model.cpp`) | cc 128 | 21 lines |
| `BspMap::validate_and_bind` (`engine/bsp/bsp_map.cpp`) | 286 lines, cc 177 | 15 lines |
| `CollisionWorld::build` (`engine/collision/collision_world.cpp`) | 218 lines | 54 lines |
| `parse_class` (`engine/core/entity_schema.cpp`) | 112 lines, cc 115 | 18 lines |
| `update_component` (`engine/render/fx.cpp`), `parse_key` (`fx_defs.cpp`) | cc 108, cc 102 | 42 and 3 lines |
| `lightmaps_update`, `WorldVis::init`, `WorldVis::update` (`engine/render`) | over the limits | 48, 16 and 55 lines |
| `spell_step` (`game/shared/spell_cast.cpp`) | cc 344 | 56 lines, cc 22 |
| `SpellTable::parse_cast` (`game/shared/spell_defs.cpp`) | cc 220 | 45 lines, cc 34 |
| `net_write_snapshot` (`game/shared/net_snapshot.cpp`) | 168 lines | 16 lines |
| `main` of `spellstrike` and of `spellstrike_ds` | 265 and 218 lines | 27 and 39 lines |
| `parse_options` (`apps/spike_netsim`) | cc 107 | 19 lines |
| Six test and fuzz functions (pmove golden scenarios 414 lines, three fuzz generators, the netfields round trip, the test model builder) | over the limits | 13 to 65 lines |

Function sizes over the whole tree, tests included (measured with `lizard`):

| | Base `d504c9a` | Now |
|---|---|---|
| Functions | 6,518 | 6,692 |
| 60 lines or fewer | 96.1 % | 96.5 % |
| 101 to 150 lines | 52 | 48 |
| More than 150 lines | 24 | 0 ordinary functions; 3 test cases (see "Limits") |
| Longest | 657 | 149 (ordinary function) |
| Cyclomatic complexity above 50 | 22 | 5 |

### The project plan

PROJECT_PLAN v0.2 states the direction the repository already took and puts
rules on the roadmap:

* **§5.11 The engine/game boundary:** three rules (game knowledge stays in
  the game; the engine gains general capabilities only; the engine is not
  narrowed to fit the game), one test for an engine change, and a table that
  places every feature area on one side or the other.
* **§19.0 Scope rules for every phase:** a phase builds the game; engine and
  tool work is pulled by a game need of the current phase and built in
  general form; nothing is added before its first use; reuse comes before
  new code; growth is measured at each gate (§18.5).
* **§19.1:** what is built today, then one table of game deliverables per
  phase and one table of the engine and tool work each phase pulls, each
  item with the game feature that needs it.
* **§19.4 Not scheduled:** twelve items with the condition that brings each
  back.
* §5.2, §5.3 and §5.10 now describe the tree as it is; §4.4 gives each
  library a status; §14.5 to §14.7 and §16 describe the real map pipeline
  and tools.

**One planned deliverable was withdrawn, and the lead should confirm it:**
the native map compiler (own CSG, BSP, visibility and radiosity code with
Embree) that ADR-0005 scheduled for Phase 3. The ericw-tools bridge builds
every map today, so the plan keeps the bridge for 1.0 and lists three
conditions that bring the native compiler back (§14.5, ADR-0018). ADR-0005's
status line records the partial supersede; nothing else in it changed.

The plan also records one place where a general tool is still narrowed to
this game: `grimc validate` carries SPELLSTRIKE's budget limits as defaults
and a list of its spawn class names (`tools/grimc/gbsp_report.{h,cpp}`).
Phase 2 moves both into the project's files. No code was changed for this.

## Verification

Run on the final code of this branch unless a row says otherwise.

| Check | Result |
|---|---|
| Build, GCC 13 (`linux-gcc`) and Clang 18 (`linux-clang`) | 0 warnings |
| ctest, GCC 13 and Clang 18 | 49/49 each |
| ctest, ASan + UBSan (`dev.py test-sanitize`) | 49/49 |
| TSan (`dev.py test-tsan`) | OK, 5/5 steps: ctest 49/49, `spike_netsim` with 10 clients and 2 bots, the dedicated server with bots; no reports. Run because the light grid's worker function was split |
| Replay goldens (`dev.py test-replay`) | OK: 5/5 scenarios, 2/2 content demos |
| `dev.py validate` (both projects) | OK, 11/11 steps |
| Render regression and smoke under Xvfb (`dev.py test-render --xvfb`) | OK: render regression 49/49 (llvmpipe), smoke 8/8 |
| clang-tidy 18, whole tree, new configuration | 0 findings in 344 translation units |
| `dev.py lint` (format, tidy on changed files, `check_arch`, suppressions, goldens, tool tests, design docs, shaders, MinGW syntax) | OK, 10/10 steps: clang-tidy on the 236 changed files 0 findings, `check_arch` 0 errors, 69 suppressions all with a reason (54 at the base; 15 more came with the new checks, for example macros that a third-party header expands by name), `check_goldens` 24 commits with 3 protected changes and their trailers, 280 tool tests, MinGW 190 compiles |
| Server-only build (`linux-server`) | builds with 0 warnings; ctest 41/41 |
| Content compilers against the base commit | 51/51 model, texture and pack outputs byte-identical; 36/36 map conversions byte-identical (file, exit code, console text) between a `grimc` built from `d504c9a` and the final one; 4,000 damaged inputs give identical results (1,777 of them errors) |
| Markdown links in the changed documents | all resolve (script check) |
| Benchmarks, informational (`dev.py benchmark`; base against final on this VM) | 27 of 36 within 2 %; five faster and three slower, each on unchanged machine code; see [Benchmarks](#benchmarks-informational) |

Each split was also compared old against new by the agent that made it,
before it was merged:

| Split | Comparison | Result |
|---|---|---|
| Spell state machine | 30 million random commands; 10,100 definition tables | bit-exact; identical |
| Snapshot encoder | 7,335 encodes beside a copy of the old encoder | identical |
| Map loader, collision build, entity schema | 47,305, 51,305 and 30,941 inputs | identical |
| Model compiler and loader | 150 compiler runs, 170 scripts, 382 loads | identical |
| Map compiler | 36 conversions; 20,000 damaged inputs and more on intermediate states | identical |
| Fuzz generators, netfields test, pmove goldens | per-input traces; 42 scenarios | identical |
| Renderer, client and server entry points, console | 49 reference images before and after (48 bit-identical; `hud_rspeeds` differs only in masked timing text); client logs; real key events into old and new client | identical |
| `spike_netsim` option parser | 2,003,080 command lines | identical |

**Not run:**

* **CI.** GitHub Actions started no job for any push of this branch. Every
  job ends within three seconds with no steps and a message from GitHub
  about the account's billing or spending limit; it is not a build or test
  failure. Runs on `main` end the same way (`cc8c818`, `d504c9a`); the last
  run that started was at 14:02 UTC on 2026-12-15. The checks in the table
  above were run locally with `dev.py`, the way CI runs them.
* **MSVC.** Nothing in this VM builds with it, and CI's `windows-msvc` job,
  which is the check, did not start (see above). So no MSVC build of this
  branch exists yet. A MinGW syntax pass over the Windows-only files is part
  of `dev.py lint` and passes. Two things to watch when the job runs:
  designated initialisers on aggregates with reference members (the spell
  split), and `u32 dims[3]` in `build_light_grid`, now initialised.
* **The hardware lab.** The benchmark gates are measured on the lab
  ([hardware-lab.md](../design/hardware-lab.md)); the numbers below are from
  this VM and are informational. The splits add function calls in loaders
  and tools, and in three per-frame or per-tick paths (`WorldVis::update`,
  `fx` component updates, `spell_step`). No benchmark covers those three
  paths directly, so the lab run and the `timedemo` numbers are the check
  for them.

### Benchmarks (informational)

`dev.py benchmark` compares the final code with the committed VM baseline
(`tests/bench/baselines/dev-vm.json`). It passes: 26 of 28 benchmarks are
within the noise threshold and two are reported slower,
`core/gdf_parse_all_defs` (+16 %) and `core/gdf_parse_fx` (+18 %). That
comparison does not separate this branch from everything else: the VM ran
most benchmarks 4 to 8 % slower than the baseline file today, and
`content/defs/entities.gdf` (878 lines) was added after the baseline was
recorded, so "parse every definition file" parses more than it did.

For a like-for-like comparison I built `grim_bench` and `grim_client_bench`
from the base commit `d504c9a` as well and ran base and final in turn,
three times each, on this VM (36 benchmarks; the medians of the three runs):

| Result | Benchmarks |
|---|---|
| Within 2 % | 27 of 36 |
| Faster in the final code, in all three runs | `core/string_id_hash` -22 %, `core/hash_map_find_string_id` -15 %, `render/bc3_decode_512` -14 %, `render/bc1_decode_512` -10 %, `render/bc4_decode_512` -6 % |
| Slower in the final code, in all three runs | `core/gdf_parse_fx` +8 %, `core/gdf_parse_all_defs` +5 %, `bsp/pvs_decompress_row` +5 % |
| Unstable | `core/pool_alloc_free`: 2.9, 3.8 and 5.8 ns in the final runs against 2.8 to 3.0 ns for base; the committed baseline records a noise band of 38 % for it |

For each of the nine benchmarks that differ, I compared the machine code of
the function under test between the two builds (`objdump -d` on the object
files, addresses removed) and found it identical: `gdf.cpp.o`,
`bsp_vis.cpp.o` and `string_id.cpp.o` are identical; every function of
`texture_codec.cpp.o` except `mip_downsample` is identical (the texture
decoders are among them); `memory.cpp.o` differs only in one string label;
and the benchmark functions that contain the inlined hash, hash-map and pool
code are identical. The one function that compiled differently is the
benchmark's own loop around the definition parser (`bench_gdf`), because its
file's benchmarks moved into the unnamed namespace; that loop costs
nanoseconds per pass and the parser takes 80 to 300 microseconds.

The differences therefore most likely come from where the compiler and
linker placed unchanged code, which shifts whenever anything in the program
changes, and not from a change in what the code does. Two limits: I did not
find out which placement effect causes each difference, and for the
definition parser I compared the parser, the allocator and the string-id
code, not every function they call.

## Limits of the checks

* The shared reference-output script first used for the clean-up commits
  never compared compiled maps: a path mistake gave it no map commands, so
  "51/51" covered models, textures and packs only. The agent that split
  `grimc` found this. The comparison against a `grimc` built from the base
  commit (table above) closes the gap for the whole branch.
* clang-tidy's size check does not see the bodies of doctest `TEST_CASE`s (a
  function whose header comes from a macro). Three test cases are longer
  than 150 lines by a plain count: `tests/unit/fs/gpk_test.cpp` (169),
  `tests/unit/net/enet_test.cpp` (167),
  `tests/unit/core/containers_property_test.cpp` (154). They were left as
  they are; the guide asks for short test cases by review.
* A mutation of floating-point summation order in the collision build's
  bevel step was not detected by the old-against-new comparison there; that
  code is a verbatim move.
* Some error paths were reached by no comparison input (five map-loader
  messages, a few model-compiler messages). Their code was moved unchanged.

## Noticed, not fixed

Found while reading the code; outside the scope of this change. None was
changed silently.

**Possible bugs or behaviour questions**

* `game/shared/spell_cast.cpp`, `pull_trigger`: a held non-automatic primary
  without a new press also suppresses the alt trigger on that command.
* `spell_cast.cpp`, `last_cast_time`: after a burst, the idle time used for
  first-cast accuracy can be over-estimated.
* `spell_cast.cpp`, charge-up release: the charged cast fires at once even if
  the next allowed cast time is later than this tick.
* `game/shared/spell_defs.cpp`, `on_water`: a malformed number and unknown
  tokens are ignored without a warning. The dlight colour is read with three
  calls inside one argument list, so the order of warnings can differ between
  compilers (values are not affected).
* `tests/fuzz/net_fuzz.cpp`: several input reads inside one argument list;
  the same corpus file can mean different things under GCC and Clang.
* `tests/unit/netproto/netfields_property_test.cpp`: the final "nothing else
  changed" round trip computes `ok` and never checks it.
* `engine/render/fx.cpp`, `update_sprite`: `if (d.axial) { }` holds only a
  comment; the `axial` key has no effect there.
* `apps/spellstrike_ds/main.cpp`: the failure paths of the network start
  return without freeing the transports or shutting down the server and the
  filesystem. `apps/spellstrike/main.cpp`: a failed `platform_init` returns
  without `memory_shutdown`, and the failure paths shut down in a different
  order from the normal exit.
* `apps/spike_netsim`: numbers are parsed as `f32` (`--seed` above 2^24
  loses precision, `--clients 2.7` is accepted as 2); `--help` exits with 2.
* `tools/modelc/compile.cpp`, `build_skeleton`: the result of `inverse()` is
  ignored. The skin attribute errors do not say which weight set failed.

**Probably unreachable or redundant code**

* `engine/anim/model.cpp`: the final "gmdl: truncated" check in
  `Model::parse`.
* `tools/grimc/light_grid.cpp`, `write_cell`: the "never write the all-zero
  solid pattern" fix-up.
* `tools/grimc/convert.cpp`: `MaterialTable::material_flags_` repeats
  `materials_[i].flags`.
* `engine/render/lightmap.cpp`: the per-face recomposite sequence exists
  twice (`recomposite_pending_faces`, `cmd_lightmap_profile`).
* `ConsoleHost::handle_key`: its return value is never used.

**Documentation and comments**

* `engine/render/console_host.h`: the key list is slightly off (only
  CTRL+BACKSPACE deletes a word; CTRL+A and CTRL+E are not listed).
* `spell_cast.cpp`: the phase numbers in comments differ from
  [spells.md](../design/spells.md) §4. `entity_state.h`: the comment on
  `next_cast_tick` says ticks; the field holds sub-ticks.
* `world_vis.cpp`: the step numbers in `WorldVis::update` run 1, 2, 3, 4, 6,
  4b.
* `engine/bsp/entity_list.h`: the usage example in the file comment names a
  SPELLSTRIKE entity class.

**Benchmark tooling**

* `tests/bench/baselines/dev-vm.json` was recorded before
  `content/defs/entities.gdf` existed, so `core/gdf_parse_all_defs` is
  compared with a smaller input and is reported as slower on every run.
  Refreshing the baseline needs a `Golden-Update:` reason; I left it.
* `dev.py benchmark` builds only `grim_bench`. The eight client benchmarks
  are then reported as "in the baseline but not in this run" unless
  `grim_client_bench` was built by hand.

**Under the gates, above the aim of 60 lines** (candidates for the next
clean-up): `fx_update` (80 lines, cc 81), `fx_defs_parse` (102),
`lightmaps_load` (115), `WorldVis::collect_models` (86), `build_skeleton`
(117), `parse_field` in the entity schema (94 lines, cc exactly 100),
`entity_schema_validate` (93 lines, cc 92), `NetClient::handle_snapshot`
(148), `BotBrain::think_route` (142).

## Environment notes (this VM only)

* vcpkg downloads go through a local asset script because the VM's proxy
  serves only some hosts; nothing in the repository depends on it.
* MinGW (`g++-mingw-w64-x86-64-posix`) was installed with apt for the syntax
  check.
* The function splits were made by seven agents working in parallel in
  separate git worktrees, each with a written brief; their commits were
  cherry-picked in order and the whole tree was verified again afterwards.
* Performance numbers from this VM are informational (CLAUDE.md).

## What remains

* CI: once GitHub Actions starts jobs again, re-run the workflow on this
  branch and read `windows-msvc` in particular. Until then the first
  Definition of Done item (0 warnings on MSVC) is open.
* The lead's confirmation of the native-compiler deferral (ADR-0018).
* The items under "Noticed, not fixed".
* Phase 2 clean-up from the plan: budget profile and schema-driven spawn
  classes for `grimc validate`.
