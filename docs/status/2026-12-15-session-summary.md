# Session summary — 2026-12-15

Branch `claude/magical-mayer-xz6vum`, commits `b0509f0` … (this document).
Goal: complete the outstanding tasks of the
[2026-12-14 session summary](2026-12-14-session-summary.md): the rest of QA-2,
Phase 1 Wave 3D (the game client) and Wave 4 (integration and gate
measurement), and record the decisions it listed.

## What was done

### Wave 3D: the game client (`04383fb`)

`game/client` (module `game_client`, [client.md](../design/client.md)) drives
`apps/spellstrike`, which replaces the map viewer:

* **Listen server and network:** a loopback listen server (`map`, `listen`,
  `connect`, `disconnect`, `reconnect`) using the real `NetClient` /
  `NetServer` code with prediction.
* **Input and view:** input → user commands (counted buttons, item slots,
  `lastinv`). The view shows characters, projectiles, effects, sounds and
  the viewmodel.
* **HUD:** health and ward, items and charges, kill feed, hit marker,
  `net_graph`, speed and FPS.
* **Demos:**
  * `record` / `stop`.
  * `playdemo` (visual, through `sv_set_demo_viewer`) and `demo_verify`.
  * `timedemo`: writes `benchmarks/timedemo_<name>.json`; from the command
    line it quits, with exit code 1 if the demo cannot start.
  * Relit maps are accepted through `demos/<name>.checkpoints`.
* **Contract kept:**
  * The render test contract ([tests/render/README.md §2](../../tests/render/README.md)).
  * `-gfxdebug` / `-gfxstrict`.
  * Cheat commands need `sv_cheats 1`.
  * While `r_fixed_time` is set, the listen server does not tick.

### QA-2 (all nine items)

| Item | Delivered |
|---|---|
| 1. Game code under the gates | Strict warning set on every first-party target (`GRIM_STRICT_WARNINGS_EXEMPT` empty, `b0509f0`); clang-tidy clean (55 findings fixed, `grim::bit_equal` for bit-exact state compares, `314d308`) |
| 2. Fuzzers | `netproto`, `snapshot`, `usercmd`, `demo` targets with corpora, dictionaries and regressions (23 targets in all); one real bug fixed (`move_vars` `fall_safe` clamp). The image target caps decodes at 1024² so 8192² claims no longer time out (`c68a9ca`) |
| 3. `tools/dev.py` | One entry point for every check (`build`, `lint`, `test`, `test-sanitize`, `test-tsan`, `test-render`, `test-replay`, `test-fuzz`, `benchmark`, `profile`, `coverage`, `verify`), `--json`, `--dry-run`, `--xvfb` |
| 4. CI | LLVM 18 on the Linux runners. New jobs: `lint` (format, tidy on changed files, arch, suppressions, goldens, tool tests, design checks) and `fuzz` (20 s per target). Nightly: render/smoke/replay/soak, TSan with live bots, coverage, 10-minute fuzz, benchmarks |
| 5. Docs | [quality.md](../design/quality.md) and [ADR-0014](../adr/ADR-0014-quality-gates.md) (Definition of Done); CLAUDE.md; architecture deviations; VERSIONS toolchain pins; design-doc index; BUILDING.md |
| 6. Format | Whole-tree clang-format 18 (`d959c23`, listed in `.git-blame-ignore-revs`) |
| 7. MSVC parity | C4100, C4244 and C4267 enabled; the census found 0 warnings. `/WX` is back on, and the job fails on any `D####` or `LNK####` warning. Fixed 98 D9025 (`/EHsc` vs `/EHs-c-`) warnings (`35586ca`) |
| 8. Test gaps | pmove mutation survivors: 16 killed and 8 equivalent, each with a reason in [pmove.md §6](../design/pmove.md). Scores: `pmove.cpp` 78.5 → 96.2 %, `pmove_move.cpp` 95.0 → 97.5 %. `init-variables` and `implicit-widening` stay off, with reasons in `.clang-tidy`. TSan is clean on `spike_netsim` (10 clients, 2 bots, lag/loss) and on `spellstrike_ds` with bots |
| 9. Independent review | See "Review round" below |

### Wave 4

* **Integration:**
  * `smoke.py` under Xvfb passes 7/7 steps, timedemo included. A new check
    makes the client steps fail on any missing texture; `TEX_OPTIONAL`
    marks legitimately absent ones such as `_mp` maps and `test_cube`.
  * The render regression passes 49/49.
  * `replay.py` passes 5/5 scenarios and 2/2 content demos.
* **Gate measurement:** [2026-12-15-wave4-gate-report.md](2026-12-15-wave4-gate-report.md).
  * The proxy is llvmpipe at 720p.
  * Memory: 154–162 MB, against the < 300 MB gate.
  * Frame rate: 62–84 FPS on a software rasteriser, limited by rasterisation.
  * Engine CPU work is about 0.5 ms per frame and simulation 0.05 ms per tick.
  * The gate stays open until the HD 520 rig measures it.
* **Two defects found by the gate run, both fixed with regression tests:**
  * ericw `vis` is not deterministic either. A rebuild changed one PVS byte
    and the relit map was refused. `map_simulation_hash` v2 now covers only
    what the simulation reads; the goldens were updated by substitution,
    every other line byte-identical (`c6a9e30`).
  * A failed command-line `timedemo` exited 0 (`9c16203`).
* **Docs:**
  * README status and building sections; BUILDING.md, with its commands
    verified.
  * PROJECT_PLAN §10.3 text for D-20.

### Decisions recorded ([open-decisions.md](../design/open-decisions.md))

| Decision | Status | Summary |
|---|---|---|
| D-20 | Plan text applied | Numbers stay open under D-19 |
| D-26 | Open | Fall damage after a fireball jump |
| D-27 | Open, known limitation | GDEM does not record `sv_unlag`, `sv_maxunlag` or `sv_hitbox_model` |
| D-28 | Decided, hash v2 | Map identity of relit builds |
| D-29 | Provisional | Player-contact prediction errors are accepted and kept out of the Spike C gate |

## Review round

An independent reviewer read every commit of the session except the
whole-tree format. It reported 9 findings; all 9 were confirmed against the
code and fixed in one commit (after this summary's other work):

| # | Finding | Fix |
|---|---|---|
| 1 | On a remote no-cheat server, `sv_cheats 1; freecam 1` in one command buffer gave a noclip camera, because replicated cvars were never locked | `cvar_set_replicated_locked` while connected remotely; cheats are off until the server's rules arrive; `freecam_revoke_cheats` turns off the free camera, test lights, frozen light clock and console benchmark whenever the server disallows cheats (verified against two live dedicated servers) |
| 2 | Switching demos could keep the renderer bound to a freed map (same-address reuse; `stopdemo; benchmark_world` read freed memory) | `demo_stop` unbinds the client before freeing the world (`cl_demo_world_released`) |
| 3 | A relit-map acceptance outlived its demo | One-shot: consumed by the next `DemoPlayback::begin()` (unit test) |
| 4 | A toggled brush entity that left the PVS could come back invisible but solid | Visibility pushed to the renderer is tracked per brush model, not per entity presentation |
| 5 | Below about 8 FPS the listen server's tick backlog grew without bound and was fast-forwarded later | `FixedTimestep::drop_whole_steps()` when the 8-tick cap is hit (unit test) |
| 6 | `+playdemo` quit the client at the end, against the contract | Only `timedemo` quits |
| 7 | `testdlight`, `lightstyle`, `lightstyle_time` and `benchmark_world` were not cheat-gated | `CMD_CHEAT`; `-benchmap` arms a one-shot internal start, so smoke runs need no cheats (smoke caught the first attempt) |
| 8 | `TEX_OPTIONAL` returned the checker for an invalid name | Invalid handle, as documented |
| 9 | `cl_init` leaked on a network init failure | Undoes its setup |

The scenario runs that verified #1 also found a defect the review missed:
`connect host; disconnect` aborted the client ("pure virtual method called").
The disconnected `NetClient` kept polling the ENet transport that the client
had just deleted. Fix: `NetClient::release_transport()`, called before the
transport is destroyed. Its regression test crashes without the fix.

## What remains (needs people, hardware or a later phase)

* **Hardware lab:**
  * Buy the rigs.
  * Measure Spike A (≥ 200 FPS on HD 520, < 250 MB).
  * Measure the Phase 1 gate (≥ 100 FPS at 720p, < 300 MB).
* **Movement feel panel:** D-6, D-12, D-24 and D-26.
* **ADR sign-off.**
* **Playtest #1:** a Skirmish loop with 2–10 players.
* **Never run here:**
  * The D3D11 path on a real GPU (CI compiles it and runs its unit tests).
  * Hardware-GPU rendering.
* **Render references** exist only for Mesa 25.2.8 llvmpipe.

## Resuming

```bash
python3 tools/dev.py verify --json build/verify.json
```

```bash
python3 tools/dev.py test-render --xvfb
```
