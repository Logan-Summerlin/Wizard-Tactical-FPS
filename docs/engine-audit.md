# Engine audit

An audit of the Grimoire engine and the game SPELLSTRIKE at commit `8a361e1` (December 2026): how it compares with
Quake, GoldSrc, Unreal Engine 5, CryEngine and O3DE, 60 bugs, proposals for optimizations, and changes to the
architecture and the tools. Six optimizations were built and tested in a separate copy; their patch is in
[section 4](#4-patch-for-p1-to-p6).

> **Most of this is done.** [What became of it](#0-what-became-of-it) lists what was changed and what is still open. The
> sections after it describe the state at the audited commit and are kept as they were: line numbers, measurements and
> "today" refer to that commit.

**The core is strong, the diagnostics are weak, and 14 of the 60 bugs are serious.** They cost kills, rounds and
fairness.

| Result | Value |
|---|---|
| Test suites that pass, also with ASan and UBSan | 52 of 52 |
| Server tick with 10 network clients on Ashford Keep, today and with the patch | 1.41–1.48 ms → 0.26–0.28 ms |
| Server map load of Ashford Keep, today and with the patch | 311–322 ms → 42–44 ms |
| Snapshots on Mirewood Abbey at 200 ms round trip, today and with the patch | 35.3 → 14.6 KB/s per client |
| What a server crash leaves behind today | 1 log line; the demo being recorded is lost |
| Calls from the game to the engine's debug drawing | 0 |

0. [What became of it](#0-what-became-of-it)
1. [What to do first](#1-what-to-do-first)
2. [Comparison with other engines](#2-comparison-with-other-engines)
3. [Optimization proposals](#3-optimization-proposals)
4. [Patch for P1 to P6](#4-patch-for-p1-to-p6)
5. [Architecture](#5-architecture)
6. [Tools, iteration and testing](#6-tools-iteration-and-testing)
7. [Bugs](#7-bugs)
8. [How it was checked](#8-how-it-was-checked)

## 0. What became of it

In short; the whole report, bug by bug, is [engine-audit-work.md](engine-audit-work.md).

**Bugs.** All 60 are fixed, and most have a regression test. Without one are:

- L6 and L22 (keyboard events), L13 and L19 (Windows console and file names), L20 (Wayland scaling), L21 (lost D3D11
  device) and the minidump of S8. They could not be run on the Linux machine where the work was done; the Windows code was
  only syntax-checked with MinGW.
- S9, S14 and L2 (the model of a spell wall in a second match, muffled sound and focus, the place of BURNING). They run,
  but no test looks at the result.

**Proposals**

| | State |
|---|---|
| P1 to P7, P9, P11, P12, P14 | done, with the tests they ask for |
| P8 one queued frame on D3D11 | **open:** the proposal wants a measurement on the target machine first |
| P10 fewer character triangles | step 1 (hidden models) done; step 2 (the simpler model from about 335 units) tried and **rejected** by the owner: the loss of detail shows at normal fighting distance |
| P13 sounds at their own sample rate | **open:** needs a blind listening test |
| P15 smaller proposals | done, but for two: drawing near walls first (**open**, needs a GPU) and sky textures as BC1 (**open**, needs an eye for banding) |

P12 was to be done only if at least half of the traces belong to lights that stand still: they were 53 to 81% in four
recordings. The bot detour, box test and scan changes of P15 left 30,000-tick demos on two maps byte-identical and took
10% off the instructions of a headless tick. The replay goldens changed for the bug fixes, not for the proposals.

**Architecture (section 5).** All seven are done. "What resets when" is a table in
[architecture.md](architecture.md#what-resets-when), and tests play the same match again after other maps.

**Tools (section 6).** All eight and the testing gaps are done. Of the two maps to compile fast only `spike_d` is:
`lab_movement` became clearly darker without bounce light, and two render references show it. Also not done is the row
of the comparison table that starts the game at the camera of TrenchBroom: a profile can compile, but it does not know
where the camera is.

**Still to be measured or seen by a person:** everything on Windows, D3D11, Wayland, a real GPU and a real audio device,
play between separate machines, and the release workflow, which only runs on a tag.

## 1. What to do first

Keep the engine. The work it needs is around the core, and the order matters: fix the evidence first, because later work
relies on it.

1. **Make failures visible.** Keep logs and demos after a crash (S8), record every match automatically, repair the
   prediction metric (S12), and fix the checks that pass without checking (M19).
2. **Fix the other serious bugs.** Most are a few lines. Start with lost kills (S1), stuck attack (S2), cancelled plants
   (S3), carried-over kits (S4), visible shadows (S5) and the deletable seed (S6).
3. **Merge P1 to P6.** P1 is one line and gives the largest gain of the three network changes on its own. The patch
   needs tests of its own before it goes in.
4. **See inside the game.** Draw hit boxes, navmesh, triggers and bot goals in the running game. Reload effects, sounds
   and materials without a restart.
5. **Remove the causes.** One reset table, one shared player step and one sight query would together have prevented
   seven of the bugs below (S4, S9, S10, S13, M5, M8, M11).
6. **Measure real hardware.** The target of 60 FPS on an Intel HD 520 has never been measured. Add GPU timers first,
   then tune.

## 2. Comparison with other engines

Each cell says how Grimoire does against that engine for this kind of game, a small 5v5 tactical shooter. The Grimoire
side was measured or read in the code. **The ratings of the other engines are a judgement from general knowledge, not
from tests.**

| Area | Quake | GoldSrc | Unreal 5 | CryEngine | O3DE | Why |
|---|---|---|---|---|---|---|
| Repeatable simulation and tests | better | better | better | better | better | Exact re-simulation, 759 test cases, 29 fuzz targets |
| Tactical shooter networking | better | even | better | better | even | Built in and tested; GoldSrc has decades of proof, O3DE ships prediction and rewind |
| Collision for shooters | better | better | even | even | even | Exact traces for any box size |
| Fits weak PCs | **worse** | **worse** | better | better | better | 409 MB at the peak; the frame rate is unmeasured |
| C++ build time | even | even | better | better | better | Under 3 minutes clean, about 1 s for one file |
| Rendering | better | better | **worse** | **worse** | **worse** | Baked light and flat shadows against full modern pipelines |
| Physics and animation systems | even | even | **worse** | **worse** | **worse** | No rigid bodies, ragdolls or blend graphs |
| Level editing | even | even | **worse** | **worse** | **worse** | External editor and a compile step, as in 1996 |
| Live reload | even | even | **worse** | **worse** | **worse** | Server definitions and textures only |
| Debug views and profiling | even | **worse** | **worse** | **worse** | **worse** | Text commands, render counters, one profiler zone |
| Crash reports and hosting | even | **worse** | **worse** | **worse** | **worse** | No crash handler, map rotation or server browser |
| Scripting and mods | **worse** | **worse** | **worse** | **worse** | **worse** | Definition files only; a deliberate choice |

**What Grimoire does better**

- **Whole matches repeat exactly.** A demo stores inputs, and 30,000 ticks with ten bots came out byte for byte the
  same. That can turn a bug report into a test.
- **Tactical shooter networking is built in:** prediction, delta snapshots, casts timed within a tick, and lag
  compensation by spell type. In Unreal you would write the lag compensation yourself.
- **Limits are enforced.** No heap allocation in a tick, a budget for each kind of memory, 409 MB at the peak across the
  five shipped maps.
- **Collision is exact** for any box size. Quake and GoldSrc move a few fixed hull sizes.
- **Fast to build.** Under 3 minutes from nothing on 4 cores, about 1 second after a change to one server file.

**What it does worse**

- **No picture of what the game thinks.** GoldSrc could draw hit boxes in a running game; Unreal has whole debuggers for
  it. Grimoire has text commands.
- **Slow visual iteration.** A shipped map takes 1 to 3.5 minutes to compile with full light. Effects, sounds, materials
  and shaders need a restart.
- **Plain rendering.** No dynamic shadows beyond flat ones, at most 8 dynamic lights per surface batch, no render scale,
  no GPU timing.
- **Demos cannot be paused or searched,** and a normal one plays only on the exact map build that recorded it. Unreal
  replays have
  [checkpoints to jump to](https://dev.epicgames.com/documentation/en-us/unreal-engine/using-the-replay-system-in-unreal-engine).
- **No physics, ragdolls or animation graphs,** no scripting, no server browser. Most of this is a deliberate choice and
  right for this game.

**What is worth borrowing**

| Engine | Idea | Use here |
|---|---|---|
| Quake | Each entity [remembers the map leaves it touches](https://android.googlesource.com/platform/external/quake/+/gingerbread-mr4-release/quake/src/WinQuake/world.cpp). Torches and ambient sounds are sent once, at sign-on. | P2 and P1 below; P14 for the sounds |
| GoldSrc | Hit boxes and skeletons drawn in the running game | The first in-game debug view to build |
| Unreal 5 | Replay checkpoints; timing views for CPU, GPU and network | Seek in demos; profile scopes on the server. Its newer replication system, [Iris, is still opt-in](https://dev.epicgames.com/documentation/en-us/unreal-engine/introduction-to-iris-in-unreal-engine), so it is no reason to switch. |
| CryEngine | Jump from the editor straight into the game at the camera | A TrenchBroom profile that compiles fast, then starts the game at that spot. Do not adopt the engine: [5.7 LTS, from 2022, is the only version 5 still supported](https://cryengine.com/news/view/cryengine-5-7-long-term-support-is-here). |
| O3DE | A background [asset processor](https://docs.o3de.org/docs/user-guide/assets/asset-processor/) that watches sources and tracks dependencies | A watch mode for `build_content.py` with recorded inputs and options. O3DE itself is active, with [26.10 released in November 2026](https://docs.o3de.org/docs/release-notes/). |

## 3. Optimization proposals

| Proposal | Gain | State | Risk | Effort |
|---|---|---|---|---|
| [P1](#p1-do-not-send-map-decoration) Do not send map decoration | tick 1.4 → 0.53 ms alone; 59% less traffic at 200 ms on Mirewood | built | low | 1 line |
| [P2](#p2-remember-the-clusters-an-entity-touches) Remember the clusters an entity touches | tick 1.4 → 0.74–0.80 ms alone | built | low | 50 lines |
| [P3](#p3-skip-unchanged-entities-with-one-compare) Skip unchanged entities with one compare | tick 1.4 → 1.08–1.18 ms alone | built | low | 1 line |
| [P4](#p4-sort-faces-by-plane-at-map-load) Sort faces by plane at map load | map load 7 to 8 times faster | built | low | 25 lines |
| [P5](#p5-reject-far-players-before-the-exact-trace) Reject far players before the exact trace | movement −40% instructions, client and server | built | low | 3 lines |
| [P6](#p6-two-smaller-server-costs) Two smaller server costs | about 5% of a headless tick | built | low | 25 lines |
| [P7](#p7-sleep-instead-of-spinning-on-the-server) Sleep instead of spinning on the server | 9 to 12% of a core per idle server | proposed | low | small |
| [P8](#p8-queue-one-frame-on-direct3d-11) Queue one frame on Direct3D 11 | up to about 33 ms less input delay at 60 Hz, unmeasured | proposed | medium | small |
| [P9](#p9-load-weapons-and-characters-with-the-map) Load weapons and characters with the map | removes hitches of 2 to 9 ms, once 246 ms | proposed | low | small |
| [P10](#p10-draw-fewer-character-triangles) Draw fewer character triangles | up to 41,500 triangles per distant character | proposed | low, pictures change | small |
| [P11](#p11-update-visible-flickering-light-first) Update visible flickering light first | correct flicker rate; most of the work disappears | proposed | medium | medium |
| [P12](#p12-remember-which-faces-a-light-reaches) Remember which faces a light reaches | up to 0.8 ms per frame with 8 lights | proposed | medium | medium |
| [P13](#p13-keep-sounds-at-their-own-sample-rate) Keep sounds at their own sample rate | 13 of 31 MB | proposed | medium, sound changes | small |
| [P14](#p14-start-ambient-loops-on-the-client) Start ambient loops on the client | 24 to 38 fewer entities; fixes M9 and M10 | proposed | medium | medium |
| [P15](#p15-smaller-proposals) Smaller proposals | see there | proposed | mixed | small each |

**Order.** P1 to P6 together, then P7 to P9, which are small. P10 to P12 need numbers from a real weak GPU first (see
section 1, step 6). P13 needs ears.

**Numbers.** Linux, 4 cores, no GPU. All network times come from this command with loopback transport; `--lag` is one
way:

```bash
build/linux-gcc/bin/spike_netsim --clients 10 --seconds 6 --lag 50 --loss 2 --transport loopback --seed 7 \
    --map ashford_keep --basedir build/linux-gcc/base
```

The same program took 1.1 to 1.75 ms in different sessions, so compare ratios, not milliseconds, and always measure both
versions in the same session.

**P1 to P3 overlap.** They remove the same work in different ways, so their gains do not add up. In one session: today
1.65–1.75 ms, P2 and P3 without P1 0.38 ms, all together 0.30 ms. P1 matters most for traffic, P2 for maps and rounds
with many moving entities.

**Instruction counts** come from `valgrind --tool=callgrind` on a headless server with ten bots and 5,000 ticks:

```bash
valgrind --tool=callgrind build/linux-gcc/bin/spellstrike_ds -basedir build/linux-gcc/base -nonet -fast -ticks 5000 \
    -userdir /tmp/ud +mp_mode sunder +mp_bots 1 +mp_freezetime 2 +map ashford_keep
```

**Rule for all server proposals.** The simulation must not change. A demo stores the inputs and a hash of the state per
tick, so the proof is a demo of 30,000 ticks that is byte-identical before and after, plus unchanged replay goldens. No
proposal here needs a changed simulation golden.

### P1. Do not send map decoration

**Problem.** The server sends the glows, flames and sparks of the map in every snapshot, as far as the client could see
them. The client ignores them: its entity switch in `game/client/cl_view.cpp` does nothing for `EntityType::Effect`,
because `cl_map_fx.cpp` draws them from the map file. They still cost time in every snapshot, and they fill the history
that delta snapshots need.

| Map | Glows and sprites (not needed) | Ambient sounds (needed today, see P14) |
|---|---|---|
| ashford_keep | 193 | 37 |
| mirewood_abbey | 246 | 38 |
| velthar_spire | 245 | 36 |
| emberforge | 176 | 36 |
| frostmere_harbor | 214 | 24 |

The history is a ring of 2,048 entity states per client (`kEntityRingSize`, `sv_net.cpp:53`), and a base is refused when
fewer than 256 slots of distance remain (`sv_net.cpp:926`). With 103 entities per snapshot it holds 17 snapshots, 266
ms. A client with a 200 ms round trip and some loss often has no valid base left and gets a full snapshot instead of a
delta.

**Change.** One case in `replicated_type()` in `game/server/sv_net.cpp`:

```cpp
case EntityType::Effect: return s.brush_model >= 0;
```

An effect with a brush model is a fog volume. It must still be sent, because prediction has to know that it is not
solid. No shipped map has one today.

**Result.** This change alone brings the tick from 1.41–1.48 to 0.53 ms. The table compares today with P1 to P6
together:

| Map, round trip | Entities per snapshot | Average snapshot | Traffic per client |
|---|---|---|---|
| ashford_keep, 100 ms | 90 → 19 | 215 → 215 B | 14.1 → 14.1 KB/s |
| ashford_keep, 200 ms | 89 → 19 | 287 → 242 B | 18.6 → 15.8 KB/s |
| mirewood_abbey, 100 ms | 103 → 20 | 205 → 205 B | 13.5 → 13.5 KB/s |
| mirewood_abbey, 200 ms | 105 → 20 | 554 → 224 B | 35.3 → 14.6 KB/s |
| mirewood_abbey, 300 ms | 107 → 21 | 815 → 251 B | 51.7 → 16.4 KB/s |

**Risk: low.** A future effect that the server switches on and off during a match would no longer reach the client. No
shipped map has a named effect. The entity numbers do not change.

**Tests to add.** A network test with a map that has an `env_glow`, an `env_sprite` and a fog volume: only the fog
volume arrives. Update the copy of `replicated_type()` in `tests/unit/netsim/netsim_test.cpp:35`. Update "Relevancy" in
`docs/netcode.md`.

**Accept when** the 62 render cases pass unchanged (they did with the patch), and at 200 ms on Mirewood the average
snapshot is under 250 B.

### P2. Remember the clusters an entity touches

**Problem.** To decide what a client may see, `ClientEyes::bounds_visible` walks the BSP tree from the root for every
entity, every client and every tick. That was 55% of the time spent on building snapshots, which itself was 88% of a
networked tick. Most entities never move, and all clients ask for the same clusters.

**Change.** Keep the list of PVS clusters per entity (at most 20) in `NetServerState`, together with the bounds it was
made for. Rebuild it with `leafs_in_bounds` when the bounds differ. A client check is then a few bit tests.

- An entity that touches more than 20 clusters falls back to the old walk.
- `on_map_loaded` clears the cache.
- A map without visibility data returns "visible" first, as before.
- The cache takes about 220 KB for 2,048 entities.

**Risk: low.** Two mistakes in the first version show where to look: without the check for visibility data, entities
wholly inside solid were dropped on maps without it; and 16-bit cluster numbers were too small, because
`BspMap::kMaxClusters` is 2^20.

**Verified.** Old and new answers were compared on all 10 maps, with and without visibility data, for boxes that
overflow the list and boxes that touch no cluster: 3.2 million checks, no difference. With the visibility check removed
on purpose, the same comparison reported 101,411 differences, so it can fail.

**Tests to add.** That comparison as a unit test on a small map: random boxes, `bounds_visible_from` as the reference, a
box with more than 20 clusters, a map without visibility data, and a map change.

**Accept when** the comparison finds no difference and the tick is at least 40% shorter with this change alone.

### P3. Skip unchanged entities with one compare

**Problem.** `SnapshotEncoder::write_entities` calls `net_delta_last_changed` for every entity, which compares it field
by field. Most entities are identical to the base.

**Change.** Compare the bytes of the whole `EntityState` first, with `grim::bit_equal` from `engine/core/bit_equal.h`,
in `game/shared/net_snapshot.cpp:243`. A plain `memcmp` does not pass clang-tidy. If the bytes are equal, the fields are
equal. If they differ only in padding, the old comparison still runs and decides, so the output cannot change.

**Risk: low.** With P1 in place this gains less, because fewer idle entities remain. It is one line and still worth it.

**Tests to add.** None beyond the existing network protocol tests: the bytes sent are the same.

**Accept when** snapshots are the same size in `spike_netsim` with a fixed seed.

### P4. Sort faces by plane at map load

**Problem.** `compute_brush_surfaces` in `game/shared/surfaces.cpp` finds the material under each brush side by
comparing it with every face of the model. That is 94% of the server's map load.

**Change.** Collect the faces that have a surface type once per model, sort them by plane distance, and look only at
those within 0.06 of the side's plane. Of several matches, take the lowest face number, as the old loop did.

**Result.**

| Map | Time in the function |
|---|---|
| ashford_keep | 246.5 → 2.2 ms |
| velthar_spire | 383 → 2.3 ms |
| mirewood_abbey | 262 → 2.4 ms |
| frostmere_harbor | 227 → 2.7 ms |
| emberforge | 116 → 1.4 ms |
| ashford_gb | 12.9 → 0.5 ms |

Every process that loads a map gains: each bot match, replay and server test. A listen server loads the map twice, so it
gains twice.

**Risk: low.** The 0.06 window must stay wider than the tolerance in `same_plane`, which is 0.05. Put the tolerance in
one named constant that both use.

**Verified.** The surface of every brush on all 10 maps is the same as before.

**Tests to add.** A unit test on a small map in which two faces match one side: the lower face number wins.

**Accept when** the surfaces of all maps are equal and the function takes under 5 ms on every map.

### P5. Reject far players before the exact trace

**Problem.** Movement traces against every other player and barrier exactly, although nearly all are far away.
`pmove_run` was 42% of a headless tick with ten bots.

**Change.** In `CollisionPmoveWorld::trace` (`game/shared/pmove_world.cpp`) build the bounds of the whole move, widened
by `2 * kDistEpsilon`, and skip every box that does not touch them.

**Result.** 1,898 M → 1,132 M instructions in `pmove_run` over 5,000 ticks. The client gains too, because prediction
replays the same code several times per frame.

**Risk: low, but this is simulation code.** A box that the exact trace would have hit must never be skipped, and a box
that only touches must give the same result. The margin covers the distance at which the exact trace already stops.

**Tests to add.** A property test with fixed seeds: random moves and boxes, many of them touching or nearly touching,
with and without the early reject; results must be bit-identical. Replay goldens must not change.

**Accept when** the property test finds no difference in a million moves and a demo of 30,000 ticks is byte-identical.

### P6. Two smaller server costs

**Bolts.** `run_bolts` in `game/server/sv_archetypes.cpp` places the hit boxes of every character each tick, also when
nothing is in flight. Return early when there is no projectile, but still set `live_dirty`, because the full version
leaves it set. The hook went from 150 M to 18 M instructions.

**History.** `combat_record_history` in `game/server/sv_combat.cpp` places all hit boxes of every character and then
stores only the pose. Split the function: `live_pose` for the history, `live_boxes` for traces. From 139 M to 32 M
instructions in that file.

**Risk: low.** Both were covered by the byte-identical demo with archetypes switched on.

**Tests to add.** A lag compensation test with a crouched and a dead character, if none exists. The history must hold
the same records as before.

**Accept when** the demo is byte-identical.

### P7. Sleep instead of spinning on the server

**Problem.** `sleep_precise` (`engine/core/time.cpp:32`) spins for the last 2 ms before each tick. At 64 ticks per
second that is up to 128 ms per second. An idle server on `ashford_gb` used 1.82 s of CPU time in 15 s, 12% of a core
(another run: 9%). Ten servers on one machine waste about one core.

**Change.** Give the function the spin time as a parameter: `void sleep_precise(f64 seconds, f64 spin_seconds)`. The
client keeps 2 ms. The dedicated server (`apps/spellstrike_ds/main.cpp:254`) passes 0. On Linux the plain sleep woke 83
µs late in the median, which a 15.6 ms tick does not notice, and the pacer corrects the average.

**Risk: low on Linux, open on Windows.** Windows timers can be up to 15.6 ms late by default, and nothing in the
repository raises the resolution. Use a waitable timer with `CREATE_WAITABLE_TIMER_HIGH_RESOLUTION` there, or keep the
spin on Windows until someone has measured it.

**Tests to add.** Extend the test in `tests/unit/core/misc_test.cpp:74`: with 0 spin it never returns early.

**Measure.** CPU time of `spellstrike_ds -ticks 965` against `-ticks 5`; the 99th percentile of the tick start error.

**Accept when** an idle server uses under 1% of a core, and `spike_netsim --transport gns` passes its gate as before.

### P8. Queue one frame on Direct3D 11

**Problem.** `render_backend_d3d11.cpp` never sets the maximum frame latency, so Windows may queue three frames. If the
queue is full, the picture shows input that is up to three frames old: about 50 ms at 60 Hz. **This was read in the
code, not measured;** it applies when vsync or the GPU is the limit.

**Change.** After the device's factory was read (about line 321):

```cpp
IDXGIDevice1* device1 = nullptr;
if (SUCCEEDED(g_d3d.device->QueryInterface(__uuidof(IDXGIDevice1), reinterpret_cast<void**>(&device1)))) {
    device1->SetMaximumFrameLatency(1);
    safe_release(device1);
}
```

**Risk: medium.** With one queued frame the CPU and GPU overlap less. On a weak GPU the frame rate can fall. Measure on
the target machine before it becomes the default; make it a setting only if the measurement shows a real trade.

**Measure.** PresentMon on Windows: "click to photon" or "display latency", and the frame rate, both with vsync on and
off, before and after.

**Accept when** latency falls by at least one frame with vsync on and the frame rate on the Intel HD 520 falls by less
than 3%.

### P9. Load weapons and characters with the map

**Problem.** `viewmodel_for` (`game/client/cl_view.cpp:208`) loads a first-person weapon when it is first drawn.
`load_item_models` (`game/client/cl_character.cpp:104`) loads every held item when the first other character appears.
That is the middle of a round. Measured with files in the disk cache: 2.3 to 6.7 ms per weapon, 5.7 to 8.9 ms per
character. In the first run after the machine started, two weapons took 223 and 246 ms, most likely because the files
came from the disk.

**Change.** At the end of `bind_map` (`game/client/cl_main.cpp:122`) call `load_characters`, `load_item_models` and
`viewmodel_for` for every item in the table. Keep the loading at first use as a fallback for items that appear later
through `reload_defs`.

**Risk: low, with one thing to check.** All models are then in memory at once. The memory check found 86.1 of 96 MB used
for models; if that run did not load every weapon, the budget may be exceeded. Run the check first with everything
loaded.

**Tests to add.** The client smoke test buys and draws every weapon, and the number of `model_get` loads after
`bind_map` is 0.

**Accept when** no model loads after the map is ready and `mem_check` passes.

### P10. Draw fewer character triangles

**Problem.** A character has 52,010 triangles at LOD 0, 10,462 at LOD 1 and 1,080 at LOD 2 (Storm Oni, with the ink
outline). LOD 1 starts below 12% of the screen height, which is about 560 units away at a 90° (4:3) field of view. In
one frame on Ashford Keep two character draws had 78,320 triangles; the whole visible world had 3,210. Models are also
culled by the view frustum only (`engine/render/model.cpp:351`), so a teammate behind three walls is drawn at full
detail. Teammates are always sent by the server.

**Change.**

1. Skip models whose bounds are not in the PVS of the camera's cluster, with `BspMap::bounds_visible_from`. Leave out
   viewmodels, `MODEL_NO_CULL`, cameras outside the world, and characters that must show through walls (Hex Mark). This
   changes no picture.
2. Raise the LOD 1 threshold in the characters' `.gqc` files from 0.12 to 0.20. The change then happens at about 335
   units instead of 560. This changes pictures.

**Risk: low, but a decision is involved.** `docs/decisions.md` line 58 settles 26,500 triangles at LOD 0 for the look of
characters. The outline doubles that number. Step 2 changes that decision's effect and needs the owner's eye: compare
screenshots at 350, 450 and 550 units.

**Tests to add.** Step 1: a render case with a character behind a wall, `r_speeds` counts one model less, the picture is
the same. Step 2: new reference pictures with the reason in the commit.

**Measure.** GPU time on the Intel HD 520 with ten characters in view. If vertex work is not the limit there, skip step
2.

**Accept when** step 1 changes no picture and lowers the triangle count, and step 2 saves at least 0.5 ms on the target
GPU.

### P11. Update visible flickering light first

**Problem.** Faces with flickering light are recomputed ten times per second, with a budget of 16,384 light pixels per
frame (`engine/render/lightmap.cpp:271`). The larger maps have 172,000 to 254,000 such pixels, so at 60 FPS four of the
five larger maps finish only 39 to 44% of the updates that were asked for. The flicker is slower than designed and moves
over the map as a wave. On average only 6 to 12% of those pixels are in view (Ashford Keep: 14,081 of 172,457, at worst
85,878). The work costs 0.14 to 0.22 ms and 156 to 170 KB of upload in nearly every frame.

**Change.**

1. `WorldVis` already knows the visible faces. Hand the visible faces that are pending to `recomposite_pending_faces`
   before the cursor runs over the rest.
2. Do not process hidden faces at all. They stay pending until they become visible.
3. A face that becomes visible must be updated in the same frame, or the old light shows for a moment. Allow going over
   the budget for faces that were not visible in the frame before.

The visibility step must run before the light update in the frame. If the order is the other way round today, use the
visible faces of the last frame for step 1 and accept one frame of delay.

**Risk: medium.** A fast turn can bring many faces into view at once: at worst 85,878 pixels on Ashford Keep and about
132,000 elsewhere. That is five to eight times the present budget in one frame.

**Tests to add.** A unit test with a fake visible list: visible faces first, hidden ones stay pending, a face that
enters the view is done in the same call. The render references must not change.

**Accept when** all visible faces are updated at 10 Hz at 60 FPS on all maps, and the average upload falls by half.

### P12. Remember which faces a light reaches

**Problem.** For each dynamic light and each visible face in range, `light_reaches_face`
(`engine/render/world_vis.cpp:442`) traces up to six lines through the map, in every frame. Time of the whole visibility
step per frame:

| Map | 0 lights | 4 lights | 8 lights | 16 lights | Traces per frame with 16 lights |
|---|---|---|---|---|---|
| ashford_keep | 0.16 ms | 0.53 ms | 0.99 ms | 1.33 ms | 2,508 |
| emberforge | 0.04 ms | 0.30 ms | 0.76 ms | 1.11 ms | 2,882 |

**Change.** Keep the answer per light and face as long as nothing that matters has changed. Store for each light slot
its origin and radius, and two bits per face: tested, reached. Clear a slot when its light moves, changes its radius or
is replaced. Clear all slots when a mover moves or the map changes, because the trace (`render_scene_visible`) also
tests doors.

**Risk: medium.** Lights that move or fade gain nothing, because the tested points depend on the place and the radius.
Many spell lights do one or both. Count in a recorded match how many lights stand still at a constant radius before
building this.

**Tests to add.** For random lights and faces, the cached answer equals the direct one, also after a move, a new radius,
a reused slot and an opened door.

**Accept when** at least half of the traces disappear in a recorded ten-player round. Otherwise do not merge it.

### P13. Keep sounds at their own sample rate

**Problem.** `decode_sound` (`engine/audio/audio_sound.cpp:73`) converts every sound to the rate of the device. 187 of
the 308 files are at 22,050 Hz and take 22.9 MB at 48 kHz instead of 10.5 MB; the other 121 take 7.9 instead of 7.3 MB.

**Change.** Decode at the file's rate. `Mixer::fetch` already resamples each voice with a fixed-point step, so multiply
that step by `source_rate / device_rate` in both places that call `pitch_to_step` (`audio_mixer.cpp:162` and `:198`).
Pass the source rate in the start command. Correct the length in `audio.cpp:582`, which divides by the device rate.

**Risk: medium, because it is audible.** Today miniaudio converts with a low-pass filter. `Mixer::fetch` interpolates
linearly without one, so 22 kHz sounds get faint extra high tones. Two safer versions: use it only for the 160 voice
files, or replace linear by 4-point interpolation when the rates differ.

**Tests to add.** A 1 kHz tone at 22,050 Hz through `audio_mix_offline`: right pitch, right length, extra tones at least
50 dB below. The mixer's CPU time with 48 voices.

**Accept when** a blind comparison by the owner finds no difference and the memory falls by at least 8 MB. The budget is
not at its limit today, so this can wait.

### P14. Start ambient loops on the client

**Problem.** After P1, the 24 to 38 `ambient_sound` entities per map are the largest group of idle entities. The client
uses only their place, their sound and whether they start switched off. Their volume, radius and pitch from the map are
ignored (M10), and a loop that lost its voice never comes back (M9).

**Change.** Let the client read `ambient_sound` from the map file, as `cl_map_fx.cpp` does for glows. Start a loop when
the listener comes within its radius plus a margin, stop it beyond, and check a few of them per frame. `PlayParams`
already has volume, radius and pitch. The server then sends only named ones, which it may switch; no shipped map has
one.

**Risk: medium.** The mix of every map changes, because the authored volumes take effect for the first time. The radii
in the shipped maps are 448 to 900 units.

**Tests to add.** A loop starts within its radius, stops outside, and starts again after its voice was stolen. A named
`ambient_sound` still arrives over the network.

**Accept when** M9 and M10 are fixed, and an idle player far from all sounds uses no voices for them.

### P15. Smaller proposals

| Proposal | Evidence | Change and caution |
|---|---|---|
| Scoreboard strings | `write_player_strings` (`sv_sunder.cpp:425`) formats ten strings every tick: 172 M instructions, 4.5% of a headless tick | Keep the last numbers per slot and skip when nothing changed. `set_player_info(slot, {})` rewrites the string when a player joins or changes team, so the check must also notice that. |
| Spotting | `sunder_run_spotting`: 142 M instructions, 3.8% | Test team, distance and view angle before any trace. Results must stay the same. |
| Entity scan for boxes | `build_character_boxes` (`gw_players.cpp:415`): 226 M instructions, 6%, mostly a scan over all entities for dummies and minions | Skip the scan when both pools are empty. |
| Bot detours | `bot_find_detour_clear` (`bot_routes.cpp:232`) makes up to two path searches per navmesh polygon within 1,024 units: a spike of 0.4 to 2.5 ms | Try polygons in the order of their shortest possible length and stop at the first that cannot win. Equal lengths must still go to the lowest polygon number, or replays change. |
| Draw near walls first | Shaded pixels per screen pixel on Emberforge fall from 1.32 to 1.14 when batches are drawn near to far (Ashford Keep 1.34 → 1.11) | Sort the opaque batches by distance. Check that the extra texture changes cost less than the pixels save. |
| Sky textures | 8.4 MB uncompressed, 1.4 MB as BC1 | Look for banding in the gradients first. |
| Laptops with two GPUs | The game does not ask for the fast one | Export `NvOptimusEnablement` and `AmdPowerXpressRequestHighPerformance` from the client. |
| SSE box test | `segment_vs_bounds`: 3 to 4% of the server's CPU time; results were equal in 180,000 traces | Simulation code: needs a bit-exact test on GCC, Clang and MSVC. |

**Not worth doing:** a depth pre-pass, threads for the simulation, and caching the visibility walk of the camera. Not
needed after P1: a larger history ring. With 20 entities per snapshot the present one holds about 1.4 s.

## 4. Patch for P1 to P6

7 files, 104 lines added, 31 removed, for commit `8a361e1`. It has no new tests and no changes to the documents; both
are needed before a merge. To apply it to a scratch copy, run this in the root of the repository, with `REPORT` set to
the path of this file:

```bash
git worktree add ../grimoire-opt 8a361e1
sed -n '/^```diff$/,/^```$/p' "$REPORT" | sed '1d;$d' > ../grimoire-opt/opt.patch
cd ../grimoire-opt && git apply --check opt.patch && git apply opt.patch
```

Checked with the patch: all 52 test suites with ASan and UBSan; the replay, movement, network, game, spell and bot tests
in the normal build; clang-format, clang-tidy and `check_arch.py` on the changed files; 62 picture comparisons; the
memory check on five maps; a byte-identical demo of 30,000 ticks. Not checked: a build with Clang or MSVC,
ThreadSanitizer, and play on separate machines.

```diff
diff --git a/game/server/sv_archetypes.cpp b/game/server/sv_archetypes.cpp
index e977a52..68d4684 100644
--- a/game/server/sv_archetypes.cpp
+++ b/game/server/sv_archetypes.cpp
@@ -253,6 +253,10 @@ void run_bolts(GameWorld& w) {
     if (!sw) return;
     const u32 tick = w.tick();
     const ArchetypeTable& t = sv_archetypes();
+    if (w.projectiles().size() == 0) {
+        sw->live_dirty = true;
+        return;
+    }
     sw->trace.use_live();
     const u32 hw = w.entities().high_water();
     for (u32 i = 0; i < hw; ++i) {
diff --git a/game/server/sv_combat.cpp b/game/server/sv_combat.cpp
index 59a2d7d..0663715 100644
--- a/game/server/sv_combat.cpp
+++ b/game/server/sv_combat.cpp
@@ -123,8 +123,7 @@ void combat_sound_event(GameWorld& w, EntityHandle source, u16 sound, Vec3 pos,
 
 // ---- ServerSpellTraceWorld ----
 
-bool ServerSpellTraceWorld::live_boxes(const GameWorld& w, const CharacterHitboxModel& model, u32 entity,
-                                       CharacterHitboxSet& out, LagCompRecord* record) {
+bool ServerSpellTraceWorld::live_pose(const GameWorld& w, u32 entity, LagCompRecord& out) {
     if (entity >= kMaxEntities || !w.entities().live(entity)) return false;
     const EntityCore& e = w.entities().at(entity);
     Vec3 feet;
@@ -150,16 +149,20 @@ bool ServerSpellTraceWorld::live_boxes(const GameWorld& w, const CharacterHitbox
     } else {
         return false;
     }
-    if (record) {
-        record->handle = w.entities().handle_of(entity).value;
-        record->feet = feet;
-        record->yaw = yaw;
-        record->entity = static_cast<u16>(entity);
-        record->pose = static_cast<u8>(pose);
-        record->alive = alive ? 1 : 0;
-    }
-    if (!alive) return false;
-    model.place(pose, feet, yaw, out);
+    out.handle = w.entities().handle_of(entity).value;
+    out.feet = feet;
+    out.yaw = yaw;
+    out.entity = static_cast<u16>(entity);
+    out.pose = static_cast<u8>(pose);
+    out.alive = alive ? 1 : 0;
+    return true;
+}
+
+bool ServerSpellTraceWorld::live_boxes(const GameWorld& w, const CharacterHitboxModel& model, u32 entity,
+                                       CharacterHitboxSet& out) {
+    LagCompRecord rec;
+    if (!live_pose(w, entity, rec) || !rec.alive) return false;
+    model.place(static_cast<HitboxPose>(rec.pose), rec.feet, rec.yaw, out);
     return true;
 }
 
@@ -1032,14 +1035,11 @@ void combat_record_history(SpellWorld& sw) {
     GameWorld& w = *sw.world;
     LagCompRecord recs[kLagCompMaxCharacters];
     u32 n = 0;
-    CharacterHitboxSet scratch;
     const u32 hw = w.entities().high_water();
     for (u32 i = 1; i < hw && n < kLagCompMaxCharacters; ++i) {
         if (!w.players().has(i) && !w.dummies().has(i) && !w.minions().has(i)) continue;
-        LagCompRecord rec;
-        ServerSpellTraceWorld::live_boxes(w, *sw.hitboxes, i, scratch, &rec);
-        if (rec.handle == 0) continue;
-        recs[n++] = rec;
+        // The pose only: a cast that rewinds places the boxes of the frame it needs.
+        if (ServerSpellTraceWorld::live_pose(w, i, recs[n])) ++n;
     }
     sw.history.record(w.tick() + 1, recs, n);
 }
diff --git a/game/server/sv_combat.h b/game/server/sv_combat.h
index 15a8ab9..b882d5a 100644
--- a/game/server/sv_combat.h
+++ b/game/server/sv_combat.h
@@ -34,8 +34,9 @@ public:
     u32 character_entity(u32 i) const override;
 
     // Live hit boxes of one character (false when not a live character).
-    static bool live_boxes(const GameWorld& w, const CharacterHitboxModel& model, u32 entity, CharacterHitboxSet& out,
-                           LagCompRecord* record = nullptr);
+    static bool live_boxes(const GameWorld& w, const CharacterHitboxModel& model, u32 entity, CharacterHitboxSet& out);
+    // The pose of a character as the lag compensation keeps it; false for anything else.
+    static bool live_pose(const GameWorld& w, u32 entity, LagCompRecord& out);
 
 private:
     const GameWorld* world_ = nullptr;
diff --git a/game/server/sv_net.cpp b/game/server/sv_net.cpp
index daab044..30545eb 100644
--- a/game/server/sv_net.cpp
+++ b/game/server/sv_net.cpp
@@ -60,6 +60,7 @@ constexpr u32 kCmdMaxViewAgeTicks = 128;   // ... and at most this far behind (2
 constexpr u32 kMaxMalformedPackets = 256;  // disconnect a client after this many malformed packets
 constexpr f32 kEventAudibleRadius = 2048.0f;
 constexpr f64 kRateBurstSeconds = 0.25;
+constexpr u32 kMaxEntityClusters = 20;  // PVS clusters kept per entity; one that touches more walks the tree
 
 // ---- Per-client state ----
 
@@ -137,6 +138,9 @@ bool replicated_type(const EntityState& s) {
         case EntityType::Info:
         case EntityType::Trigger:
         case EntityType::Light: return s.model_id != 0;
+        // Glows and flames: the client draws them from the map (cl_map_fx.h). One with a brush model (a fog
+        // volume) is sent, because prediction must know that it is not solid.
+        case EntityType::Effect: return s.brush_model >= 0;
         default: return true;
     }
 }
@@ -180,6 +184,15 @@ struct NetServerState {
     EntityState* states = nullptr;  // [kMaxEntities] filled once per tick
     u8* state_valid = nullptr;      // [kMaxEntities]
     u32 state_high = 0;
+    // The PVS clusters each entity touches, kept until its bounds change: every client asks for the same ones.
+    struct EntityClusters {
+        grim::Bounds bounds;
+        u32 cluster[kMaxEntityClusters];
+        u8 count = 0;
+        bool valid = false;
+        bool many = false;  // more than fit: walk the tree
+    };
+    EntityClusters clusters[kMaxEntities];
     EventTickSlot* event_history = nullptr;  // [kEventHistoryTicks]
     SnapshotEntity relevant[kMaxSnapshotEntities];
     GameEvent candidates[kMaxEventCandidates];
@@ -838,7 +851,42 @@ struct ClientEyes {
         pvs = (count == 0 || pvs) && cluster[count] >= 0;
         ++count;
     }
-    bool bounds_visible(const GameWorld& w, const grim::Bounds& bounds) const {
+    bool bounds_visible(const GameWorld& w, NetServerState::EntityClusters& ec, const grim::Bounds& bounds) const {
+        if (!pvs || !w.bsp().has_vis()) return true;
+        if (!ec.valid || ec.bounds != bounds) {
+            ec.bounds = bounds;
+            ec.valid = true;
+            ec.many = false;
+            ec.count = 0;
+            struct Ctx {
+                const grim::BspMap* map;
+                NetServerState::EntityClusters* ec;
+            } ctx{&w.bsp(), &ec};
+            w.bsp().leafs_in_bounds(
+                bounds,
+                [](i32 leaf, void* user) {
+                    Ctx& c = *static_cast<Ctx*>(user);
+                    const i32 cl = c.map->leafs()[static_cast<usize>(leaf)].cluster;
+                    if (cl < 0 || c.ec->many) return;
+                    for (u32 k = 0; k < c.ec->count; ++k) {
+                        if (c.ec->cluster[k] == static_cast<u32>(cl)) return;
+                    }
+                    if (c.ec->count == kMaxEntityClusters) {
+                        c.ec->many = true;
+                        return;
+                    }
+                    c.ec->cluster[c.ec->count++] = static_cast<u32>(cl);
+                },
+                &ctx);
+        }
+        if (!ec.many) {
+            for (u32 i = 0; i < count; ++i) {
+                for (u32 k = 0; k < ec.count; ++k) {
+                    if (w.bsp().cluster_visible(cluster[i], static_cast<i32>(ec.cluster[k]))) return true;
+                }
+            }
+            return false;
+        }
         for (u32 i = 0; pvs && i < count; ++i) {
             if (w.bsp().bounds_visible_from(cluster[i], bounds)) return true;
         }
@@ -894,7 +942,7 @@ u32 select_entities(NetServerState& s, const GameWorld& w, const SvClient& c, co
             (static_cast<EntityType>(e.type) == EntityType::Player && team != kTeamNone && e.team == team) ||
             // a Hex Mark of the client's team shows its target through walls; Barriers are walls to predict
             (e.mode_bits & mode_bit_marked_by(team)) != 0 || static_cast<EntityType>(e.type) == EntityType::Barrier ||
-            eyes.bounds_visible(w, entity_bounds(e));
+            eyes.bounds_visible(w, s.clusters[i], entity_bounds(e));
         if (!relevant) continue;
         s.relevant[n].number = static_cast<u16>(i);
         s.relevant[n].state = e;
@@ -1190,6 +1238,7 @@ void NetServer::on_map_loaded(GameWorld& world) {
     s.gamestate_rules_hash = game_rules_hash(world.rules());
     s.gamestate_cs_serial = world.config_strings().serial();
     for (u32 i = 0; i < kEventHistoryTicks; ++i) s.event_history[i].valid = false;
+    for (auto& ec : s.clusters) ec.valid = false;
     for (u32 i = 0; i < s.max_clients; ++i) {
         SvClient& c = s.clients[i];
         if (c.state != ClientState::Connected && c.state != ClientState::Primed && c.state != ClientState::Active)
diff --git a/game/shared/net_snapshot.cpp b/game/shared/net_snapshot.cpp
index 4a2b252..1f12350 100644
--- a/game/shared/net_snapshot.cpp
+++ b/game/shared/net_snapshot.cpp
@@ -3,6 +3,7 @@
 
 #include <cstring>
 
+#include "engine/core/bit_equal.h"
 #include "engine/core/math.h"
 
 namespace game {
@@ -240,7 +241,8 @@ u32 SnapshotEncoder::write_entities(SnapshotEntity* frame_out, u32 frame_capacit
         if (have_b && have_n && base[bi].number == next[ni].number) {
             const SnapshotEntity& b = base[bi++];
             const SnapshotEntity& e = next[ni++];
-            if (net_delta_last_changed(entity_state_fields(), &b.state, &e.state) == 0) {
+            if (grim::bit_equal(b.state, e.state) ||
+                net_delta_last_changed(entity_state_fields(), &b.state, &e.state) == 0) {
                 push_frame(e);
             } else if (write_entity(e.number, b.state, e.state)) {
                 ++res.entities_written;
diff --git a/game/shared/pmove_world.cpp b/game/shared/pmove_world.cpp
index 72bb252..e7985ae 100644
--- a/game/shared/pmove_world.cpp
+++ b/game/shared/pmove_world.cpp
@@ -29,9 +29,12 @@ void merge_trace(TraceResult& best, const TraceResult& other) {
 
 TraceResult CollisionPmoveWorld::trace(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, u32 mask) const {
     TraceResult best = world_ ? world_->trace(start, end, mins, maxs, mask, skip_model_) : miss_result(end);
+    const Vec3 margin(2.0f * grim::kDistEpsilon);
+    const grim::Bounds swept(min(start, end) + min(mins, maxs) - margin, max(start, end) + max(mins, maxs) + margin);
     for (usize i = 0; i < boxes_.size(); ++i) {
         const PmoveBox& box = boxes_[i];
         if ((box.contents & mask) == 0) continue;
+        if (!swept.intersects(grim::Bounds(box.mins, box.maxs))) continue;
         TraceResult tr = grim::trace_box_vs_aabb(start, end, mins, maxs, box.mins, box.maxs, box.contents);
         if (tr.fraction >= 1.0f && !tr.start_solid) continue;
         tr.model = -2 - static_cast<i32>(i);
diff --git a/game/shared/surfaces.cpp b/game/shared/surfaces.cpp
index 3c7e0d8..5dc6460 100644
--- a/game/shared/surfaces.cpp
+++ b/game/shared/surfaces.cpp
@@ -100,7 +100,20 @@ void compute_brush_surfaces(const grim::BspMap& map, const grim::GdfDocument* ma
         mat_surface[i] = s;
     }
 
+    // The faces of a model by plane distance: a side looks only at the faces within same_plane's tolerance.
+    struct FaceRef {
+        f32 dist;
+        u32 face;
+    };
+    grim::Array<FaceRef> refs(grim::MemTag::Temp);
     for (const grim::gbsp::Model& model : models) {
+        refs.clear();
+        for (u32 fi = model.first_face; fi < model.first_face + model.num_faces && fi < faces.size(); ++fi) {
+            const grim::gbsp::Face& face = faces[fi];
+            if (face.plane >= planes.size() || face.material >= mats.size() || !mat_surface[face.material]) continue;
+            refs.push_back({planes[face.plane].dist, fi});
+        }
+        std::sort(refs.begin(), refs.end(), [](const FaceRef& a, const FaceRef& b) { return a.dist < b.dist; });
         for (u32 bi = model.first_brush; bi < model.first_brush + model.num_brushes && bi < brushes.size(); ++bi) {
             const grim::gbsp::Brush& brush = brushes[bi];
             u8 best = 0;
@@ -111,16 +124,17 @@ void compute_brush_surfaces(const grim::BspMap& map, const grim::GdfDocument* ma
                 const grim::gbsp::Plane& plane = planes[side.plane];
                 const bool top = plane.normal[2] >= 0.7f;
                 if (best != 0 && (best_is_top || !top)) continue;
-                for (u32 fi = model.first_face; fi < model.first_face + model.num_faces && fi < faces.size(); ++fi) {
-                    const grim::gbsp::Face& face = faces[fi];
-                    if (face.plane >= planes.size() || face.material >= mats.size()) continue;
-                    if (!same_plane(planes[face.plane], plane) || !overlaps(face, brush)) continue;
-                    const u8 s = mat_surface[face.material];
-                    if (s == 0) continue;
-                    best = s;
-                    best_is_top = top;
-                    break;
+                const FaceRef* it = std::lower_bound(refs.begin(), refs.end(), plane.dist - 0.06f,
+                                                     [](const FaceRef& a, f32 d) { return a.dist < d; });
+                u32 found = 0xFFFFFFFFu;
+                for (; it != refs.end() && it->dist <= plane.dist + 0.06f; ++it) {
+                    if (it->face >= found) continue;
+                    const grim::gbsp::Face& face = faces[it->face];
+                    if (same_plane(planes[face.plane], plane) && overlaps(face, brush)) found = it->face;
                 }
+                if (found == 0xFFFFFFFFu) continue;
+                best = mat_surface[faces[found].material];
+                best_is_top = top;
             }
             out[bi] = best;
         }
```

## 5. Architecture

Seven changes that remove causes instead of symptoms:

| Change | Why | Bugs it would have prevented |
|---|---|---|
| **One table of what resets when** | State is cleared by hand in many files. List every field under life, round, match, map or process, for server and client, and test it by loading two maps in one process. | S4, S9, M5, M8, M11 |
| **One player step for server and client** | `predict_player_cmd` is a hand-kept copy of `run_player_cmd`. Move speed, status, item choice and movement into a shared function. | S13 |
| **One sight query with flags** | Two families of traces exist, and the easier one ignores barriers. | S10 |
| **One list of entity components** | Adding a component means editing clear, unload, free, hash and dump by hand. `GAME_SUNDER_RULES` already shows the pattern: one row, everything generated. | L14 |
| **Identify maps by what the simulation reads** | The hash exists for the replay goldens. Use it when joining and in demos too. | M21, M24 |
| **A real server lifetime** | Add map rotation, behaviour for an empty server and error exit codes, and use 64-bit cast times. | M1, L11 |
| **One map in memory for local games** | A listen server loads the map twice, which is why a map may use only 26 MB. The data does not change after loading. | None; it nearly doubles the room for maps |

I would not rewrite to an entity-component framework, thread the simulation, add a script language or build an editor.
None of them addresses a problem this audit found, and `docs/decisions.md` and `docs/roadmap.md` give good reasons
against the last two.

## 6. Tools, iteration and testing

**What to build, most value for the effort first**

1. **Crash evidence** (small to medium). Flush logs, keep the previous one, write a backtrace or minidump, keep symbols
   of released builds.
2. **Automatic match recording** (small). About 0.9 MB per minute with ten players. Keep the last few and attach them to
   bug reports.
3. **Debug drawing in the game** (medium). Hit boxes, lag-compensated poses, triggers, navmesh, bot goals and spell
   traces. The drawing functions exist.
4. **More live reload** (small each). Effects, sounds, materials and held items. Textures already reload with `-dev`,
   which no document mentions.
5. **Pause, single step and slow motion** for local games, then an entity inspector under the crosshair (small).
6. **Demo pause and jump** (small to medium). Simulating again runs about 145 times faster than real time, so jumping
   forward is cheap.
7. **Profile scopes and GPU timers** (small to medium). The Tracy build has one zone. The cost of the visibility test
   would have been obvious with ten.
8. **A content build that remembers** (medium). Record inputs, options and tools per output, delete orphans, add a watch
   mode.

**What a change costs today**

| Change | Wait | Restart |
|---|---|---|
| Spell number | under 1 s, then `reload_defs` | no |
| Texture | up to 1.5 s | no with `-dev` |
| Effect, sound, material | copy, then start again | yes |
| Shader | rebuild the renderer | yes |
| One server file | 1.1 s | yes |
| `game_world.h` | 15.5 s, 45 files (2 jobs) | yes |
| Map, quick look | about 15 s | no |
| Map, full light | 1 to 3.5 min per shipped map (busy machine) | no |
| Everything | 2 min 56 s code, 7 min 10 s content | |

Two easy savings: the firing range `spike_d` and `lab_movement` are compiled at full light quality (95 s and 70 s)
although nobody judges their looks, and editing one layout rewrites all ten maps.

**Testing gaps**

- Run the network tests with the real items and a real map. Today they use a bare room and five built-in items, so lost
  events and slows were invisible.
- Let the soak test play Sunder rounds.
- Make the release workflow wait for the tests. It publishes after package smoke tests only.

## 7. Bugs

Serious means it changes a round, breaks fairness or destroys evidence. The fixes are proposals; none was built. The
words in brackets say how far each finding was verified:

| Label | Meaning | Count |
|---|---|---|
| ran | found by a reviewer, then run again by the auditor with the same result | 27 |
| read | confirmed by the auditor in the code or in a screenshot, not run again | 12 |
| reviewer ran | reproduced by the reviewer only | 12 |
| not run | found by reading only; treat it as a suspicion | 9 |

### Serious (14)

**S1. Kill and hit events vanish on busy ticks** (network, ran)\
`game/shared/net_snapshot.cpp:182`\
A tick whose events don't fit one packet is never sent and holds back the next half second. A Gale Staff hit at 40 u
made 30 events; the victim received none, and neither player got the Kill. **Fix:** Send as many events of that tick as
fit, kills first, then mark it done.

**S2. Buy menu leaves attack stuck on** (client, read)\
`game/client/cl_buymenu.cpp:180`\
Hold the mouse button, open the buy menu, release: the release is swallowed and the wand keeps casting. **Fix:** Return
false for key releases, as the main menu does.

**S3. Crouching cancels a plant or Seal** (rules, ran)\
`game/server/sv_sunder_objective.cpp:39`\
The 8 u movement limit is measured at the hull centre, which moves 18 u when crouching. Feet moved 0 u; the plant was
cancelled after 16 ticks. **Fix:** Compare the feet position.

**S4. Kit carries over into a new match** (rules, ran)\
`game/server/sv_sunder.cpp:169`\
start_match clears the kits, then start_round stores every living player's kit again. A rematch began with 800 gold plus
a Fireball Staff, 100 ward and hood. Warmup purchases carry over too. **Fix:** Reset the economy before the first round,
as halftime does.

**S5. Shadows show hidden players** (render, read)\
`engine/render/shadow.cpp:90`\
On Medium and High the shadow is flattened onto an endless floor plane and is not stopped by walls, so a full silhouette
lies in the open while its owner stands behind a pillar. **Fix:** Trace along the shadow direction and shorten it to the
first hit.

**S6. One player can delete the Rift Seed** (rules, ran)\
`game/server/sv_sunder_buy.cpp:125`, `game/server/gw_items.cpp:154`\
Free wands can be dropped and rebought without limit. 96 of them fill the dropped-item pool; when the carrier dies the
seed cannot drop and is destroyed, so nobody can plant. **Fix:** When the pool is full, remove the oldest drop that is
not the seed.

**S7. The server tells clients about unseen enemies** (network, ran)\
`game/server/sv_net.cpp:916`, `game/server/sv_sunder.cpp:430`, `game/server/gw_damage.cpp:249`\
Silent footsteps with exact positions reach clients through walls (6 of 6 in the test). Every enemy's gold and the exact
place of every kill are also sent to everyone. A cheat can read all three. **Fix:** Drop inaudible steps of unseen
players; send gold per team; clear the kill position when it is not visible.

**S8. A crash leaves no log and no demo** (tools, ran)\
`engine/core/log.cpp:92`, `game/server/sv_demo.cpp:43`\
After a segmentation fault the server log held 1 line and the demo was an unfinished .tmp file. There is no crash
handler, and the next start overwrites the log. **Fix:** Flush the log each frame and the demo every second, keep the
previous log, write a backtrace or minidump.

**S9. Spell walls drawn with the wrong model** (client, read)\
`game/client/cl_view.cpp:177`\
The model cache survives a map change but the ids do not. In the second match a 112 u Ice Wall was drawn as the 40 u
Bulwark, so players see over a wall that blocks shots. **Fix:** Clear the cache in view_reset.

**S10. Blasts pass through Barriers and Ice Walls** (rules, ran)\
`game/server/gw_damage.cpp:283`\
Area damage checks sight against the map only. A victim behind a Barrier took the same 22.5 damage as in the open;
behind a stone wall, none. Chains, streams and flashes do respect barriers. **Fix:** Test the barriers too. Confirm the
intent first: no document covers it.

**S11. Ghost players after map_restart** (network, ran)\
`game/server/sv_net.cpp:1200`\
A name such as Zoë or a;b is cleaned by the world but not by the network layer, so the client no longer matches its
body. Three restarts turned 1 player into 4 bodies. **Fix:** Match by slot, or store the cleaned name.

**S12. The prediction gate misses real errors** (network, ran)\
`game/client_net/cl_net.cpp:743`\
Each reconcile overwrites the stored prediction, so only an error one snapshot old is counted. The gate counted one 0.29
u error where the visible correction was 11.24 u. **Fix:** Keep the first prediction of each command and compare with
that.

**S13. Slows and zoom speed are not predicted** (network, ran)\
`game/client_net/cl_predict.cpp:265`\
The client keeps using the snapshot's speed after a slow has run out, and does not predict zoom. Corrections of 3 to 11
u at 100 ms round trip. **Fix:** Compute the speed from the status end ticks, as the server does.

**S14. Three audio functions are never called** (client, read)\
`game/client/cl_view.cpp:1151`\
No occlusion function is set, so walls do not muffle sound as documented. Focus changes are not passed on, so
mute-in-background does nothing. Audio is updated only while a map is loaded, so menu music runs dry after about 0.3 s.
**Fix:** Update audio from the main loop, forward focus, set the occlusion trace when a map is bound.

### Medium (24)

**M1. Projectiles break after 72.8 hours on one map** (rules, ran)\
`game/shared/projectile.cpp:8`, `game/shared/spell_cast.cpp:546`\
tick × 256 overflows 32 bits at tick 2^24. From then on every projectile lives 0 ticks. No map rotation exists, so an
always-on server gets there. **Fix:** Carry tick and fraction separately, or use 64 bits.

**M2. map_restart while recording ruins the demo** (server, ran)\
`game/server/sv_main.cpp:419`\
The recorder stays attached while the tick returns to 0. The log says the demo was written; it cannot be played.
**Fix:** Stop the recording first, as map does.

**M3. A typo in map ends the running match** (server, ran)\
`game/server/sv_main.cpp:398`\
The world is unloaded before the new file is looked for. All bots and players lose their game. **Fix:** Check that the
file exists first.

**M4. The fourth Snare Glyph uses freed data** (rules, ran)\
`game/server/sv_glyph.cpp:106`\
Arming it removes the oldest glyph and moves the pool, leaving a reference to the wrong slot. The owner loses the kill,
and a teammate took 20.1 damage instead of 10.0. **Fix:** Fetch the component again after arm().

**M5. Dropping a recharging focus locks the wand** (rules, ran)\
`game/server/gw_items.cpp:119`\
The recharge timer stays. A full wand could not fire for about 3 s. **Fix:** Clear the recharge and burst state when the
held item leaves.

**M6. A dead player can finish a Seal** (rules, ran)\
`game/server/sv_sunder.cpp:709`\
The round rules run before projectiles in a tick, so a Warden killed on the final tick still wins the round. gameplay.md
says the opposite. **Fix:** Run the round rules last. Replay goldens change.

**M7. The fifth player has no archetype** (rules, ran)\
`game/server/sv_archetypes.cpp:84`\
Two archetypes with a limit of 2 give four places per team. A 10-bot match logged 8 picks. **Fix:** Raise the limit to
3, or derive it from team size.

**M8. Your archetype choice is sent once per process** (client, read)\
`game/client/cl_hud_archetype.cpp:69`\
The check compares an address that never changes. From the second match on the server picks at random. **Fix:** Key it
on the gamestate.

**M9. Ambient sounds never come back** (client, read)\
`game/client/cl_view.cpp:694`\
Loops hold a voice even out of range (36 of 48 voices while idle). Once stolen in a fight they are not restarted.
**Fix:** Start loops only within their radius and restart them when stopped.

**M10. Map settings for ambient sound are ignored** (client, read)\
`game/server/gw_spawn.cpp:452`\
volume, radius and pitch are declared and set in every shipped layout, but never read. **Fix:** Start these loops on the
client from the map file.

**M11. Broken barricades stay broken all match** (rules, ran)\
`game/server/sv_sunder.cpp:109`\
Breakables are not restored at the start of a round. This affects Mirewood's barricade. **Fix:** Restore health and
solidity each round, if that is the intent.

**M12. Bots can fail to fetch the dropped seed** (bots, ran)\
`game/server/bot_sunder.cpp:577`\
The closest bot is chosen by straight line every few ticks, so two bots can swap the job for ever: 169 swaps, never
picked up in 80 s. In the reviewer's random drops on Velthar, 7 of 183 were not fetched within 60 s. **Fix:** Keep one
fetcher, chosen by path length.

**M13. A sound overwrites a live sighting** (bots, read)\
`game/server/bot_director.cpp:380`\
An enemy in plain sight is stored as only heard, with a position error. About 11% of the ticks with a visible enemy.
**Fix:** Skip the update while the enemy is visible.

**M14. Hopeless Seals** (bots, reviewer ran)\
`game/server/bot_sunder.cpp:690`\
Bots start a 10 s Seal with 6 to 10 s left and die at the Rift. **Fix:** Use the bot's own remaining Seal time.

**M15. Walking is audible while turning** (rules, ran)\
`game/shared/pmove.cpp:609`\
Turning at 64° per second lifts walking speed to 114 u/s, just over the silent limit, although walking is documented as
silent. **Fix:** Judge by the walk key, or widen the margin.

**M16. TrenchBroom builds have no navmesh** (tools, ran)\
`editor/trenchbroom/CompilationProfiles.cfg:11`\
Both profiles leave out the project and schema options. gb_box got 0 navmesh polygons against 114 from the pipeline, so
bots only wander. **Fix:** Add both options to the profiles.

**M17. Fast or stale maps are kept** (tools, reviewer ran)\
`tools/build_content.py:83`\
A map built with --fast is never replaced by a full build, and changes in materials.gdf do not rebuild maps although
they change collision and light. Dark maps could ship. **Fix:** Record each job's command and all inputs; rebuild when
they differ.

**M18. A deleted layout stops every map build** (tools, reviewer ran)\
`tools/build_content.py:147`\
Its generated .map stays behind, is still compiled, and one error in it stops all maps. **Fix:** Delete generated files
that have no source.

**M19. Checks that pass without checking** (tools, read)\
`tools/dev.py:145`, `tests/unit/spells/hitbox_test.cpp:22`, `tools/ci/soak.py:118`\
validate can test old maps or skip the map rules. The hit box golden is skipped in every CI run. The soak test plays a
sandbox with wandering bots, never a Sunder round. **Fix:** Build content first, fail instead of skipping, soak in
Sunder mode.

**M20. Low and Classic do not shrink textures** (render, read)\
`engine/render/presets.cpp:34`\
Six cvars in the preset table do not exist, r_max_texture_size among them. Low saves 6 MB, all of it from the sky. Three
more in default.cfg log a warning at every start. **Fix:** Delete the rows or build the feature; make an unknown name an
error.

**M21. The map checksum does not cover the map** (maps, reviewer ran)\
`engine/formats/gbsp.h:47`\
It is copied from the intermediate file. A map with half its walls made non-solid kept the same checksum, so an edited
map can join a server. **Fix:** Hash the simulation data at load, as .checkpoints files already do.

**M22. A frozen client keeps walking and firing** (network, ran)\
`game/server/sv_net.cpp:771`\
The server repeats the last command until the 10 s timeout. The player moved 1,018 u. **Fix:** Idle the player after
about 16 missing commands.

**M23. Connection slots are taken before the password** (network, not run)\
`game/server/sv_net.cpp:686`\
16 silent connections from one address can hold a server full for 10 s at a time. **Fix:** Limit connections per address
and shorten the handshake deadline.

**M24. Demos do not play on a rebuilt map** (tools, reviewer ran)\
`game/server/sv_demo.cpp:134`\
Relighting the same map changes its checksum, so a playtester's demo needs their exact package. The documents mention
this, but not that it blocks bug reports. **Fix:** Store the simulation hash in the demo.

### Low (22)

**L1. Quitting a timedemo saves its settings** (client, reviewer ran)\
`apps/spellstrike/main.cpp:542`\
vsync off and no frame cap end up in config.cfg. **Fix:** Restore before saving.

**L2. BURNING is drawn over the gold** (client, read)\
`game/client/cl_hud.cpp:172`, `game/client/cl_hud_sunder.cpp:110`\
Both use the same place on the screen. **Fix:** Move the statuses up in Sunder.

**L3. Music stops instead of fading** (client, reviewer ran)\
`engine/audio/audio_stream.cpp:163`\
The decoder closes at once and only 0.34 s is buffered. **Fix:** Refill until the fade is over.

**L4. Enemy corpses fall again when seen again** (client, not run)\
`game/client/cl_view.cpp:1137`\
The death clip restarts from the beginning. **Fix:** Start at the end of the clip.

**L5. Chat keys do nothing** (client, read)\
`content/cfg/default.cfg:57`\
Y and U are bound to commands that do not exist. **Fix:** Remove the binds or add chat.

**L6. Console closes text input in menus** (client, not run)\
`engine/render/console_host.cpp:70`\
Toggling the console while editing an address leaves the field dead. **Fix:** Restore text input when the console
closes.

**L7. bot_goto and bot_use do nothing in Sunder** (bots, reviewer ran)\
`game/server/sv_commands.cpp:190`\
They drive a brain that Sunder bots do not run, and still log success. **Fix:** Let them override the director, or
refuse.

**L8. Bots know where a plant starts** (bots, not run)\
`game/server/bot_director.cpp:402`\
Human Wardens do not get this information. It conflicts with the fairness rule in bots.md. **Fix:** Require a bot in
earshot or sight.

**L9. Wander bots stop turning after a restart** (bots, reviewer ran)\
`game/server/bot.cpp:84`\
A timer from the old clock is kept. **Fix:** Reset it.

**L10. A warning on every tick** (server, ran)\
`game/server/sv_bots.cpp:51`\
With sv_maxplayers 8 and full teams: 640 warnings in 640 ticks. **Fix:** Stop at the limit and warn once.

**L11. -fast with a wrong map name runs for ever** (server, ran)\
`apps/spellstrike_ds/main.cpp:285`\
A failed +map neither exits nor returns an error, so a script hangs. **Fix:** Exit with an error.

**L12. A background server freezes on terminal input** (server, reviewer ran)\
`apps/spellstrike_ds/ds_sys_posix.cpp:37`\
Reading the terminal from a background job stops the process. **Fix:** Read only in the foreground.

**L13. Closing the Windows console loses the demo** (server, not run)\
`apps/spellstrike_ds/ds_sys_win32.cpp:68`\
The handler returns at once and Windows ends the process. **Fix:** Wait in the handler until shutdown is done.

**L14. Replay checks have gaps** (tools, reviewer ran)\
`game/server/sv_state_dump.cpp:124`\
Minions, barriers and archetypes are compared exactly instead of within tolerances; fields are neither dumped nor
hashed. **Fix:** Add the missing records.

**L15. Refunding ward loses the old ward and hood** (rules, ran)\
`game/server/sv_sunder_buy.cpp:185`\
Buying Ward over 60 ward and hood, then selling it, leaves 0 and no hood. **Fix:** Store what was replaced.

**L16. A sixth player spawns with the enemy** (rules, ran)\
`game/server/gw_players.cpp:197`\
Shipped maps have five spawns per side. **Fix:** Reuse the own side's spawns.

**L17. Snare Glyphs can stick in the air** (rules, ran)\
`game/shared/thrown.cpp:49`\
A glyph that hits a body stays 51 u up and arms there. **Fix:** Let it fall to the floor.

**L18. Number settings accept text** (core, reviewer ran)\
`engine/core/cvar.cpp:149`\
sensitivity 2,5 with a comma becomes 0, below the minimum, and is saved. **Fix:** Refuse text for settings with a range.

**L19. Windows names with umlauts lose the log** (core, not run)\
`engine/core/log.cpp:211`, `game/server/sv_demo.cpp:60`\
These two use fopen with a UTF-8 path, which Windows reads differently. **Fix:** Open with _wfopen.

**L20. Clicks miss on scaled Wayland displays** (render, not run)\
`engine/platform/platform_sdl.cpp:450`\
Mouse positions are not converted to pixels. **Fix:** Multiply by the pixel density.

**L21. A lost D3D11 device leaves a black window** (render, not run)\
`engine/render/render_backend_d3d11.cpp:434`\
The game logs a line and keeps running. **Fix:** Show a message and exit.

**L22. A key sticks when the layout changes** (render, not run)\
`engine/platform/platform_sdl.cpp:165`\
Press and release are mapped separately. **Fix:** Remember the key per scancode.

## 8. How it was checked

The code was built and run on Linux with 4 cores and no GPU. Seven parallel AI reviewers read one subsystem each; the
auditor, also an AI, then ran or read 39 of the 60 findings again. One claim did not hold as written and was tested
again before it was kept. One suspicion was dropped because a test shows that the behaviour is intended. The programs
that reproduced the bugs were not kept, so a second audit has to write its own.

**Passed at commit `8a361e1`:** a clean GCC build without warnings; 52 of 52 test suites, also with ASan and UBSan; bot
matches of 12,000 ticks on all five maps under the sanitizers; the replay goldens on real maps; 62 picture comparisons;
the memory check, 409 MB at the peak; the network gate at 100 ms and 2% loss.

**Not covered**

- Windows, Direct3D 11, Wayland, a real audio device and a real GPU were not run. Findings there come from reading.
- Play between separate machines was not tested.
- Fuzzers were replayed, not run for new cases. ThreadSanitizer, the Clang build and `dev.py lint` were not run.
- The art generators and most test code were not reviewed.

**Corrected since the first version of this report**

- P1 was rated a medium risk, because the client would have to cull the decoration itself. The client never uses it. It
  is one line and low risk.
- That first version counted ambient sounds as decoration. The client still needs them until P14 is done.
- The patch grew from 4 to 7 files. Two mistakes in it were fixed (see P2), and two comparisons that clang-tidy rejects
  were replaced.
