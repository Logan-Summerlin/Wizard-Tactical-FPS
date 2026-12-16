# Micro-benchmarks (`grim_bench`, `grim_client_bench`)

QA principles section 10 (performance verification). Small, deterministic
workloads of the engine's hot paths, measured with an in-house harness
(`bench.h`; Google Benchmark was considered and rejected: ADR-0012 minimal
vendoring). Frame-level numbers (median / p95 / p99 frame time, 1% lows, draw
calls, triangles, allocations per frame, map load time) come from the client's
`benchmark_world` command (`-benchmap <map>`), not from here.

| Executable | Sources | Links | Built when |
|---|---|---|---|
| `grim_bench` | `bench.cpp`, `bench_alloc.cpp`, `common/*.cpp` | core, fs, bsp, collision, anim, game_shared, game_server (+ `modelc_lib`) | `GRIM_BUILD_TESTS` |
| `grim_client_bench` | `bench.cpp`, `bench_alloc.cpp`, `client/*.cpp` | render, audio (no window, no device) | `GRIM_BUILD_TESTS` and `GRIM_BUILD_CLIENT` |

The minion budget (MVP M8; PROJECT_PLAN 11.1: 0.3 ms per server tick with the
minions at their cap) is `server/world_tick_8_minions` minus its baseline
`server/world_tick_4_players`: one GameWorld tick with eight Skeletons (both
teams' caps) engaging and swinging, and the same tick without them
(`common/minion_bench.cpp`; about 0.044 ms on the dev VM, informational).

ctest `bench_smoke` / `bench_client_smoke` run every benchmark once
(`--samples 1 --min-time 0.001`, a fraction of a second) in every build, so the
benchmarks keep compiling and running (they also check their own results:
a broken fixture or a wrong checksum fails them).

## Running

```sh
# Optimized build (timings from Debug / sanitizer / coverage / fuzz builds are refused by bench.py):
cmake --preset linux-release -B build/linux-release
cmake --build build/linux-release --target grim_bench grim_client_bench

build/linux-release/bin/grim_bench --list                     # names and workloads
build/linux-release/bin/grim_bench --filter '^collision/' --samples 15 --min-time 0.1 --json out.json

# Driver: both executables, K repeats, results JSON, comparison with a baseline:
python3 tools/ci/bench.py --build build/linux-release --repeat 3 --compare tests/bench/baselines/dev-vm.json
python3 tools/ci/bench.py --build build/linux-release --repeat 3 --compare <baseline> --informational   # CI
```

Executable options: `--filter REGEX` (ECMAScript, search), `--samples N` (default 15),
`--min-time S` (target seconds per sample, default 0.1), `--json PATH`, `--list`, `--quiet`.
Exit status 0 ok, 1 a benchmark failed, 2 usage error.

`tools/ci/bench.py` options: see its docstring (`--build`, `--exe`, `--filter`, `--samples`,
`--min-time`, `--repeat`, `--out`, `--compare`, `--threshold`, `--informational`,
`--update-baseline`, `--force`, `--json`). It follows the tools/ci output contract (one line per
finding, `bench: OK|FAIL (...)`, `--json`, exit 0 / 1 / 2).

## What the harness measures

* **Calibration**: the iteration count grows until one run takes half of `--min-time`, then is
  scaled to it; one untimed warm-up run at the final count; then `--samples` timed runs.
* **Only the `for (auto _ : state)` loop is timed.** Setup before it is untimed; expensive
  fixtures (the 2000-brush world, the compiled character) are built once per process in a
  function-local static.
* **Per benchmark**: ns/op median, mean, p95, p99, min, max, stddev and CV over the samples (each
  sample is the mean of `iterations` operations, so the percentiles describe run-to-run stability,
  not single-call latency); heap allocations per operation from the engine's tracked heap
  (`MemStats::total_allocs`) and from global `operator new` (`bench_alloc.cpp` counts every call
  in the process; in TSan builds the sanitizer runtime owns `operator new`, so that count reads 0
  and only the engine heap is counted); optional items per op (ns per item) and bytes per op (MB/s).
* **JSON context**: CPU model (CPUID brand string, `/proc/cpuinfo`), logical cores, CPU governor,
  OS, load average before/after, compiler and version, build type and flags, NDEBUG, sanitizer /
  coverage / fuzz flags, git sha (from `GRIM_BENCH_GIT_SHA`, set by bench.py with a `-dirty` suffix
  for a modified tree; otherwise the sha at configure time).
* **Optimisation barriers**: `grim_bench::do_not_optimize(value)` (the value must be computed and
  may be read), `clobber_memory()` (pending stores happen); GCC / Clang inline asm, MSVC
  `_ReadWriteBarrier` plus an out-of-line pointer escape.

## Benchmarks

Every benchmark's registration line carries a one-line workload description (`--list`), and
the file header says which real situation it models. Inputs are seeded (`grim::Rng`) or
committed files, so every machine runs the same work.

| Group | Benchmarks | Workload |
|---|---|---|
| `collision/` | `trace_ray_4096`, `trace_box_short`, `trace_box_long`, `trace_box_position`, `point_contents`, `box_contents` | the ~2000-brush "city" of `tests/unit/collision/bench_test.cpp` (copied into `common/bench_worlds.h`), 4096 seeded queries per kind |
| `bsp/` | `leaf_for_point`, `cluster_for_point`, `pvs_decompress_row`, `cluster_visible`, `bounds_visible_from` | a synthetic .gbsp built with `GbspWriter` like the unit-test fixture, sized like a real map: 2048 leaves / clusters, ~26% PVS rows |
| `pmove/` | `tick_running`, `tick_jumping`, `tick_crouching` | one `pmove_run` tick replayed from a recorded minute of scripted movement in a box room with crates, stairs and a ramp |
| `core/` | `bitstream_write_snapshot`, `bitstream_read_snapshot`, `gdf_parse_all_defs`, `gdf_parse_fx`, `string_id_hash`, `string_id_runtime`, `hash_string_xxh64`, `hash_map_find_string_id`, `pool_alloc_free`, `handle_map_add_get_remove`, `ring_buffer_push_pop` | a ~900-byte 32-entity snapshot payload, `content/defs/*.gdf`, typical identifiers, container churn |
| `anim/` | `sample_clip`, `character_update`, `server_hitboxes` | the committed blockout character (20 bones), compiled in process with `modelc_lib` (skipped without `GRIM_BUILD_TOOLS`) |
| `audio/` | `mix_1024_frames_8_voices`, `mix_1024_frames_32_voices` | one 1024-frame mixer callback, looping positional voices with occlusion and pitch |
| `render/` | `bc1_decode_512`, `bc3_decode_512`, `bc4_decode_512`, `mip_chain_512_srgb`, `lightstyle_step`, `particles_update_2000` | the BC software fallback (the engine has no BC7 format), mip generation, one 10 Hz light style step at the default 16384-luxel budget, 2000 live particles |

## Baselines and gates

* `baselines/dev-vm.json` is a reference run of the shared development VM (machine and build
  information inside). It exists to show the tooling works and to catch gross regressions during
  development; the VM is shared with other jobs, so its noise is large (see the QA-1 d2-perf
  report for measured run-to-run spreads).
* **CI runs are informational only** (`--informational`): shared, virtualised runners have no
  relation to the minimum-spec hardware (ADR-0012). Regressions there are warnings.
* **Gates apply on the hardware lab only** ([hardware-lab.md](../../docs/design/hardware-lab.md);
  PROJECT_PLAN 18.3: a regression over 5% in the `timedemo` median or 1% lows fails the nightly
  run). A lab baseline per rig belongs next to `dev-vm.json` (`baselines/<rig>.json`), with
  per-benchmark thresholds in its `thresholds_pct` map derived from measured variability on that
  rig (run `--repeat 5` several times and set the threshold above the observed spread).
* **Comparison rule** (`bench.py --compare`): change = median / baseline median - 1; noise =
  sqrt(n_base^2 + n_cur^2) where n is the larger of the sample CV and, with `--repeat`, the
  run-to-run spread of the medians; a regression is change > threshold + noise (default threshold
  10%, `default_threshold_pct` / `thresholds_pct` in the baseline file win over `--threshold`).
  Use `--repeat 3` or more: the per-benchmark minimum of medians is much more stable than one run.
* **Never update a baseline to hide a regression.** Baselines change only when a change is
  intended and measured (before / after numbers in the commit message), with
  `python3 tools/ci/bench.py --build <dir> --repeat 5 --update-baseline tests/bench/baselines/<rig>.json`
  (keeps `thresholds_pct`, `default_threshold_pct` and `notes`) and a `Golden-Update: <reason>`
  commit trailer: `tools/ci/check_goldens.py` rejects baseline changes without it.

## Adding a benchmark

```cpp
// In tests/bench/common/<module>_bench.cpp (or client/ for render/audio), inside the file's
// unnamed namespace:
GRIM_BENCHMARK(bm_thing, "module/thing", "one line: the real situation this models") {
    const Fixture& f = fixture();               // seeded / committed input, built once
    for (auto _ : state) {
        grim_bench::do_not_optimize(f.run());   // one operation per iteration
    }
    state.set_items_per_op(2000);              // optional
}
```

Rules: deterministic input; the cost per operation must not depend on the iteration count
(cycle through a fixed, shuffled set of inputs, or reset state per operation; see
`pmove_bench.cpp`); validate the result once after the loop (`state.error(...)`), so a broken
benchmark fails `bench_smoke`; no work outside the loop that depends on `state.iterations()`.
A new benchmark is reported as "new" by `--compare` until the baseline is updated.
