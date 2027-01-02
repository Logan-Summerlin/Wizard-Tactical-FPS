# Testing

`python3 tools/dev.py <task>` runs each check the way CI does. A change needs a test for new behaviour, a regression
test for every bug fixed, and no warnings on GCC 13, Clang 18 and MSVC.

| Task | What it does | Run it when you changed |
|---|---|---|
| `build`, `test` | compile; all unit, golden and fuzz-replay tests | anything |
| `lint` | clang-format, architecture rules, tool tests (with the design rules of every Sunder map), clang-tidy on the files changed since `origin/main`, Windows syntax check | anything |
| `test-sanitize` | the tests with ASan and UBSan | anything that handles memory |
| `test-replay` | replay goldens, including those on the compiled maps | simulation, spells, movement, bots |
| `test-render` | screenshots against references, client smoke test, memory check | rendering, client, shaders |
| `test-net` | `spike_netsim`: ten clients and four bots with lag and loss on two shipped maps; the traffic of a bot match against its usual value | network, prediction, spells, replicated fields, events |
| `test-tsan` | ThreadSanitizer on the tests, `spike_netsim` and a server with bots | threads, atomics, audio, network |
| `test-fuzz` | fuzz every parser | a loader, a decoder, a message |
| `test-bots` | headless bot matches with balance checks | bots, maps, items, rules |
| `validate` | manifest, all definition files, entity schema, generated FGD, maps' entities, the map rules on the shipped maps and the test keep; it builds the content first | `content/defs`, `game.gdf`, layouts, spawn code |
| `coverage` | line and branch coverage by module | – |
| `verify` | everything a pull request needs | before pushing |

`dev.py` starts a virtual display itself when there is none. For a single tool write
`xvfb-run -a -s "-screen 0 1280x720x24" <command>`.

**CI** (`.github/workflows/ci.yml`) builds and tests every push with GCC, Clang, the sanitizers and MSVC, checks the
content, runs `lint` and fuzzes briefly. The slow checks (rendering, memory, replays on maps, ThreadSanitizer, bot
matches, soak) run every night. `release.yml` builds the packages and
`library-cache.yml` the compiled libraries of cloud sessions ([BUILDING.md](../BUILDING.md)).

## 1. Unit tests

doctest. A file in `tests/unit/<module>/` is picked up automatically and builds into `grim_tests_<module>` (ctest
`unit_<module>`); client modules are in `tests/client/<module>/` (ctest `client_<module>`) and open no window.

```bash
ctest --preset linux-gcc -R unit_spells
build/linux-gcc/bin/grim_tests_spells -tc="*lockout*"
```

Simulation tests build a small world in memory (`tests/unit/game/game_test_util.h`), so they need no compiled content.
Property tests use fixed seeds and print the seed on failure. Do not weaken an assertion to make a test pass, and do not
put wall-clock limits into unit tests.

## 2. Goldens

A golden is a committed expected result. **Never regenerate one only to make a test pass**: say in the commit why the
new result is right, in words a reviewer can check.

| Golden | Update with |
|---|---|
| `tests/golden/pmove`: movement paths | `grim_tests_pmove --update-goldens` |
| `tests/golden/spells`: spread and drift | `grim_tests_spells -tc="spread and drift*" --update-goldens` |
| `game/shared/hitbox_builtin.h`: hit boxes of the blockout model | `grim_tests_modelc -tc="hitbox builtin table*" --update-goldens` |
| `tests/golden/replay`: replays | `python3 tools/ci/replay.py --update --reason "why"` |
| `tests/golden/render`: screenshots | `python3 tools/ci/render_check.py --update --cases <pattern>` |

### Replays

A replay golden is a demo `<scenario>.gdem` (the recorded inputs) and a `<scenario>.checkpoints` file with full state
dumps at regular ticks. The test simulates the demo again and compares its dumps with the file, field by field. **The
gate is that comparison, within the tolerances of `DumpTolerances` in `game/server/sv_state_dump.h`**: positions to 1/64
u, health to 1/64, whole numbers exactly. One golden has to hold on GCC, Clang and MSVC, whose maths libraries differ in
the last bits. The hash of every tick is compared too, but a difference is only reported.

* Scenarios are code in `tests/unit/replay/replay_scenarios.cpp`.
* `tests/golden/replay/content/` holds demos on real maps. They are skipped where the map is not compiled.
* When a replay differs, look at the first differing checkpoint and field, and find the cause before updating.

### Screenshots

`tests/render/cases.json` lists the cases; [tests/render/README.md](../tests/render/README.md) says how to add one.
References belong to one renderer profile (`llvmpipe`, Mesa's software renderer, on Ubuntu 24.04); on another renderer
the tool says that it has no references.

**The client contract.** These tools drive the game through its command line, so the following keep their meaning:

* options `-basedir -game -userdir -width -height -windowed -nomessagebox -gfxdebug -gfxstrict -benchmap -benchseconds`;
* commands `map`, `wait N` (frames), `setviewpos x y z pitch yaw`, `screenshot <name>`, `world_stats`, `testdlight`,
  `model_offset`, `lightstyle_time`, `timedemo`, `quit`; `map` returns when the map is playable;
* cvars `r_fixed_time <s>` (freezes the render clock **and** the listen server, so a picture does not depend on timing),
  `cl_drawhud`, `r_vsync` and the `r_*` switches used in the cases. Cheats need `sv_cheats 1` first;
* log lines starting with `ERROR:` or `FATAL:` and the `render: GL | <renderer> | <version>` line; exit code 3 after
  validation errors under `-gfxstrict`.

## 3. Fuzzing

Everything that reads bytes from a file or the network has a target `tests/fuzz/<name>_fuzz.cpp`. Every build replays
the corpus and all past crashes as ctest `fuzz_replay_<name>`; the `linux-fuzz` preset (Clang) searches for new ones.
See [tests/fuzz/README.md](../tests/fuzz/README.md).

## 4. Bots, network, memory, endurance

* **Bot matches:** `tools/ci/bot_matches.py --build <build> --matches 20`; what fails is listed in [bots.md](bots.md).
* **Network load:** `spike_netsim` with its gate, see [netcode.md](netcode.md).
* **Many matches on one machine:** `tools/ci/server_farm.py` pins 15 servers to one core, each with a recorded match of
  ten clients who fight without a pause, and prints their share of the core, tick times and memory. It fails when a
  server skips ticks or a gate of `spike_netsim` fails. `--against <other build>` runs two builds in turns and compares
  them: the way to show that a change makes the server cheaper, because one run differs from the next by up to 15%.
  `--role servers` and `--role clients --host <address>` are its two halves on two machines.
* **Latency:** `tests/unit/netsim/latency_test.cpp` lets players with perfect aim fight at 0 to 300 ms with jitter and
  loss, each with their own connection: do shots hit, for how long is somebody in cover still hit, whom does a peek
  favour, do own casts show at once. What moves its limits is a decision about balance ([netcode.md](netcode.md#4-high-latency)).
* **Cheats:** `tests/unit/netsim/fair_play_test.cpp` runs modified clients against a real server, `relevancy_test.cpp`
  asks what one client is told, `tests/unit/spells/conduct_test.cpp` measures the conduct monitor with simulated hands
  and programs. A new kind of event or state needs a case in `relevancy_test.cpp` ([fair-play.md](fair-play.md)).
* **Movement:** `movelab <map.gbsp>` (or `--builtin`) runs jumps, bunny hops, ledges, stairs, surf, ladders and water
  through the real player movement and prints the measured speeds, heights and distances as Markdown.
* **Memory:** `tools/ci/mem_check.py` plays each shipped map with ten players and fails above 640 MB resident or 480 MB
  tracked, or when one category is over its budget. This limit holds on any machine.
* **Smoke:** `tools/ci/smoke.py` flies through every map, starts `modelview` and the server, plays a demo, changes
  between two maps in one process and looks at every item and character. `--steps` picks single steps.
* **Soak:** `tools/ci/soak.py --minutes 60` runs the server with short Sunder rounds, bots and map changes and fails
  when memory grows or passes 32 MB.

## 5. Sanitizers and suppressions

Reports from the sanitizers are errors. `tools/ci/tsan.supp` and `tools/ci/ubsan.supp` name third-party code only. A
`NOLINT`, a disabled warning or a skipped test needs its reason in the same comment.

## 6. Performance

Frame and tick times measured in CI or on a VM are information, not a gate: there is no GPU and the CPU is shared. The
target is 60 FPS at 1280 × 720 on an Intel HD 520 with 2 GB of RAM. To compare two builds on one machine:

```bash
spellstrike +map ashford_keep +sv_cheats 1 +benchmark_world
spellstrike +timedemo bhop_ashford_mvp
```

Both write JSON to `benchmarks/` in the user directory. `gpu_ms_avg` in it is the GPU's own time, 0 where the driver has
no timer queries. The `linux-profile` preset builds with the Tracy client; the zones cover the tick, the snapshots, the
client's update and the render stages.

## 7. After a crash

The user directory has all there is: `<name>.log` with the call stack at its end (Windows: `<name>.log.dmp`, a
minidump), `<name>.log.prev` of the start before, and with `sv_autorecord` the demo of the match up to the last second,
which `demo_verify` runs again. A release keeps the symbols of its programs in an archive of its own: put it beside the
program and `gdb` or Visual Studio names the lines.
