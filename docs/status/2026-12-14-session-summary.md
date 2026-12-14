# Session summary — 2026-12-14

Branch `claude/focused-euler-angmde`: commits `f74d772` … `a80f05d`, plus this file.
Goal of the session: implement Phase 0 and Phase 1 of [PROJECT_PLAN.md](../PROJECT_PLAN.md) (§19.1),
then apply the C++ engine QA principles to the project.

CI: `9a80d5a` (before the QA work) is green on every job. CI for `a80f05d` and this docs-only commit was still
running when this file was written; its MinGW Windows syntax job had passed. Check the latest GitHub Actions run of the branch.

## What was done

### Phase 0 / Phase 1 engineering

| Area | Delivered |
|---|---|
| Build and CI | CMake presets + Ninja, vendored dependencies (`third_party/VERSIONS.md`), per-module doctest executables. CI matrix: GCC, Clang, ASan+UBSan, server-only, MinGW syntax check of Windows code, MSVC, content build. |
| Phase 0 documents | ADR-0001 … ADR-0013. Paper designs: modes, economy, archetypes, spell list v1, TTK tables, Sunder rules, movement metrics, hardware lab spec. Open-decisions log (`docs/design/open-decisions.md`). One design doc per module. |
| Engine core | Arenas and containers, cvars, console and commands, logging, jobs, deterministic math, GDF data format, Tracy hooks. |
| Files and content | VFS + `.gpk` packs (`pakc`), BSP runtime + `grimc` bridge (ericw-tools BSP2 → `.gbsp`), `texc`, `modelc` + skeletal animation runtime. Gray-box maps `gb_box`, `ashford_gb`, `lab_movement`, `spike_d`; procedural placeholder assets. |
| Platform, render, audio | SDL3 platform and raw input; sokol_gfx renderer (GL 4.1 core / D3D11). World: lightmaps, light styles, PVS, sky, dynamic lights. Models and effects: skinned models, viewmodel, sprites, particles, beams, trails, decals, fonts and 2D. `modelview` tool. Audio v1 on miniaudio. |
| Spike A | World renderer on a TrenchBroom map compiled with ericw-tools: lightmaps and PVS. |
| Spike B | pmove v1 with golden tests (1/64 u tolerance across compilers); `movelab`. |
| Spike C | Snapshot/delta protocol, server and client netcode with prediction, 10 headless clients (`spike_netsim`), dedicated server `spellstrike_ds`. At 100 ms / 2 % loss: 0 disconnects, 0 % prediction errors except player-vs-player contact (see open items). |
| Spike D | Data-driven spells (Fireball, lightning), game world, damage and wards, movers, route bots, GDEM demo recording. `spike_d_range`: 77 trials, 0 mismatches. |

### QA work (the "QA principles" request)

QA decisions:

- **Test and benchmark frameworks:** keep doctest, not GoogleTest; use an in-house `grim_bench`, not Google Benchmark.
- **Compiler gates:** GCC, Clang and MSVC are equal gates. Clang-only tools (tidy, fuzzing, coverage, TSan) run in Clang presets.
- **Performance gates:** these stay on lab hardware (ADR-0012); timings measured in CI are informational only.
- **Save/load testing:** not applicable, because the game has no save files. Demos and snapshots are covered by round-trip and replay tests instead.

Delivered in `a80f05d`:

- **Build configurations:** debug, release, profile, TSan, coverage and libFuzzer presets.
- **Static analysis:**
  - Strict warning set for engine and tools; game code is exempt for now.
  - `.clang-format` and `.clang-tidy` with `tools/ci/format.py` and `tidy.py`.
- **Gate checks:**
  - `check_arch.py`: layering rules.
  - `check_suppressions.py`: every suppression needs a written reason.
  - `check_goldens.py`: golden and gate changes need `Golden-Update:` / `QA-Gate-Change:` commit trailers.
- **Graphics validation:**
  - Validation through sokol, GL KHR_debug and the D3D11 debug layer.
  - `-gfxdebug` / `-gfxstrict` (exit code 3 on errors) and `r_gfx_selftest`.
  - Debug groups around render stages; Tracy frame marks in profile builds.
- **Property, reference and stress tests:**
  - Core, BSP/PVS, collision, grimc, pmove, netfields, snapshots, damage, demos and loop pacing.
  - Concurrency stress tests, clean under TSan.
- **Fuzzing:** 19 libFuzzer targets over every engine and tool loader and parser. The corpus replays in every build as ctest `fuzz_replay_*`; `tools/ci/fuzz.py` runs, replays and merges.
- **Replay goldens:** canonical server state checkpoints for 5 scenarios plus 2 bunny-hop demos on real maps (`tools/ci/replay.py`).
- **Visual regression:**
  - 6 generated test maps, 49 cases and 47 llvmpipe reference images (`render_check.py`, `imgcmp.py`).
  - `smoke.py` (client and server) and `soak.py`.
- **Benchmarks, coverage and mutation testing:**
  - 36 benchmarks with a dev-VM baseline (`bench.py`).
  - `coverage.py`: 74 % line coverage of engine and tools.
  - `mutate.py`: share of injected bugs caught (mutation score) on collision and pmove raised from 43–81 % to 84–94 %.

The QA work found and fixed 24 real bugs, each with a regression test; the commit message of `a80f05d` lists them. Examples:

- UB on non-finite or aliasing input in core containers and deterministic math.
- A `+command` line break running a second command.
- grimc writing `.gbsp` files the engine rejects.
- Riders sinking into movers.
- Bots losing their routes after a map change.
- Dropped game events.
- Damage overflowing to infinity.

Local verification at `a80f05d`:

- Every configuration (GCC dev, release, server, ASan; Clang strict, TSan, fuzz, coverage) builds with 0 warnings, and ctest passes 40/40 (server-only build: 33/33).
- MinGW syntax check, replay, render (bit-identical on repeat), smoke, soak and the benchmark comparison all pass.

## Outstanding

### QA-2 (the rest of the QA work)

1. **Game code under the new gates:**
   - Fix the strict-warning findings (9 under GCC), then clear `GRIM_STRICT_WARNINGS_EXEMPT`.
   - Fix the clang-tidy findings (54 in 87 translation units; start with `gw_damage.cpp:87`, `sv_replay.cpp:60`, `sv_state_dump.cpp:531`). This also covers `spell_trace.h:36` and `move_vars.h` macro parentheses.
2. **Fuzzers** for network packets, snapshots, user commands and GDEM demo files.
3. **`tools/dev.py`** with build, lint, test, test-sanitize, test-tsan, test-render, test-replay, test-fuzz, benchmark, profile, coverage and verify; JSON output.
4. **CI jobs:**
   - Per push: a lint job (format, tidy `--changed`, arch, suppressions, goldens with `fetch-depth: 0`, the Python tool tests) and a short fuzz.
   - Nightly: TSan, coverage, long fuzz, render check, benchmarks, soak, smoke and replay.
   - Install LLVM 18 on the runners.
5. **Docs:**
   - `docs/design/quality.md`, ADR-0014 and `CLAUDE.md`: Definition of Done, the standard task sequence, the render test contract.
   - Architecture deviations found by `check_arch`, in `architecture.md` §2/§3.
   - Toolchain pins in `third_party/VERSIONS.md` and missing rows in the design-doc index.
   - Notes from the agents: collision NaN behaviour, pmove ceiling comment, grimc self-validation, `r_fixed_time` / `world_stats` / `cl_drawhud`.
6. **One whole-tree clang-format commit:** about 343 files change.
7. **MSVC strict parity:** re-enable C4244/C4267/C4100. This needs Windows CI iterations.
8. **Remaining test gaps:**
   - 11 pmove mutation survivors.
   - Decide `cppcoreguidelines-init-variables` and `bugprone-implicit-widening-of-multiplication-result`.
   - Run TSan on `spellstrike_ds` and `spike_netsim` with live bots.
9. **An independent review round** with fixes.

### Phase 0

The engineering deliverables are done. What remains needs people, hardware or the game client:

- **Hardware lab:** buy the rigs and measure the Spike A gate (≥ 200 FPS on the HD 520 rig, < 250 MB). So far only llvmpipe has been measured.
- **Movement feel panel** for Spike B, including decisions D-6, D-12 and D-24.
- **ADR sign-off.**
- **Spike C, player-vs-player prediction errors:** 7.8 % of predictions in the 40 s run, all of them from players touching each other. They are excluded from the gate for now; either fix them or record that decision.
- **Spike D in the visible client, Skirmish loop with 2–10 players, Playtest #1:** all need the game client.

### Phase 1

Done:

- Core, platform and raw input, renderer v1.
- Brush collision and movers, pmove v1 with golden tests.
- `texc`/`modelc`, BSP2 → `.gbsp` converter, audio v1.
- Server-side demo recording.

Outstanding:

- **Wave 3D, the game client:** the playable sandbox.
  - `game/client`, input → user commands, a loopback server, HUD.
  - `apps/spellstrike` replaces the current map viewer.
  - `record` / `playdemo` / `timedemo` with JSON output.
  - It must keep the render test contract (`tests/render/README.md` §2) and `-gfxdebug` / `-gfxstrict`; cheats stay gated.
- **Wave 4:**
  - Integration; smoke and timedemo runs on Xvfb.
  - Phase 1 gate measurement: bunny-hop through a lit gray-box map at ≥ 100 FPS at 720p with < 300 MB RAM. The final numbers must come from the min-spec rigs; llvmpipe serves as a proxy.
  - Review, CI green, gate reports, README/BUILDING.
  - Plan §10.3 text for decision D-20.

### Decisions and known limitations to record

- **ericw `light` is not deterministic,** so a map's checksum changes on every rebuild. Replays identify maps by a hash of their simulation data instead.
- **Fireball-jump fall damage:** undecided.
- **GDEM demos** do not record `sv_unlag`, `sv_maxunlag` or `sv_hitbox_model`.
- **Never run here:**
  - The D3D11 and hardware-GPU render paths.
  - The MSVC builds of the new `tests/bench` and `tests/fuzz` (CI will be their first run).
- **Render references** exist only for Mesa 25.2.8 llvmpipe.
- **Missing content textures:** `textures/test_cube`, `v_staff_mp`, `props_mp`.

## Resuming

```bash
cmake --preset dev
```

```bash
cmake --build --preset dev && ctest --preset dev
```

```bash
python3 tools/build_content.py --bin build/dev/bin --out build/dev/base -j 4
```

```bash
python3 tools/ci/replay.py --build build/dev --base build/dev/base
```

Then run `render_check.py` and `smoke.py` (both on Xvfb), and `check_arch.py`, `check_suppressions.py` and `python3 -m unittest discover -s tools/ci/tests`.
Usage for the QA tools is in their docstrings and in `tests/{fuzz,bench,render}/README.md` and `tests/golden/*/README.md`.
