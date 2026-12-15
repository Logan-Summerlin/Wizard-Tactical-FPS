# Wave 4 gate report (llvmpipe proxy), 2026-12-15

Phase 1 gate (PROJECT_PLAN, Phase 1 "First Light"): bunny-hop through a lit
gray-box map at **≥ 100 FPS at 720p with < 300 MB RAM**. The gate is decided
on the min-spec rigs of the hardware lab ([hardware-lab.md](../design/hardware-lab.md)),
which do not exist yet. This report is the **llvmpipe proxy** measurement the
plan allows meanwhile: informational, not a pass or fail (ADR-0012).

## Method

* Build: `linux-release` (GCC 13.3, `-O2`, no graphics validation), content
  built with the same tools (`build_content.py`).
* Machine: cloud VM, 4 vCPUs (Intel Xeon @ 2.10 GHz), Xvfb 1280x720x24, Mesa
  25.2.8 llvmpipe (LLVM 20, 256-bit), GL 4.5 core. The software rasteriser
  shares the 4 vCPUs with the game.
* Runs: `spellstrike -width 1280 -height 720 -windowed -nosound`:
  * `+timedemo bhop_ashford_gb` and `+timedemo bhop_lab_movement`: the
    committed bunny-hop bot demos (20 s, 1280 ticks), one tick per frame,
    played through the full client (world, characters, effects, HUD).
  * `-benchmap <map> -benchseconds 10` on all four maps (the Spike A camera
    path, client HUD on).
* Preset `medium` (default.cfg). Every run exited 0 with 0 heap allocations
  per frame.

## Results

| Run | Frames | Avg FPS | Median ms | p99 ms | 1% low FPS | Peak RSS MB | Draw calls |
|---|---|---|---|---|---|---|---|
| timedemo `bhop_ashford_gb` | 1280 | 62.4 | 15.8 | 23.9 | 30.9 | 159.9 | 15.8 |
| timedemo `bhop_lab_movement` | 1280 | 73.5 | 13.3 | 18.9 | 44.2 | 155.7 | 10.2 |
| benchmap `gb_box` | 799 | 79.9 | 12.3 | 16.1 | | 153.5 | 11.5 |
| benchmap `lab_movement` | 837 | 83.7 | 10.9 | 19.2 | | 158.2 | 6.4 |
| benchmap `ashford_gb` | 808 | 80.8 | 11.9 | 22.9 | 41.7 | 161.7 | 13.1 |
| benchmap `spike_d` | 814 | 81.4 | 11.5 | 19.0 | | 157.3 | 12.5 |

Where the frame goes (`ashford_gb` benchmap, `cpu_ms_avg`): `render.frame`
12.27 ms, of which the engine's own CPU work is about 0.5 ms (world opaque
0.24, models 0.06, shadows 0.06, lightstyles 0.07, visibility 0.02, sky
0.03, 2D 0.03); the remaining ~11.7 ms is the llvmpipe driver rasterising
inside the GL calls and the present. Simulation: 0.048 ms per tick
(`ashford_gb` timedemo) and 0.027 ms (`lab_movement`). A/B on `ashford_gb`:
viewmodel and HUD off change the frame time by less than the run-to-run
spread (87.3 / 84.2 / 83.4 / 82.6 FPS), so the client adds no measurable
cost over the world renderer.

## Verdict

* **Memory: meets the gate by a wide margin** on the proxy: peak RSS 154 to
  162 MB against < 300 MB (tracked engine memory 83 MB; llvmpipe itself is a
  large part of the RSS).
* **Frame rate: below 100 FPS on the proxy** (62 to 84 FPS), limited by
  software rasterisation of 1280x720 on 4 shared vCPUs. The CPU-side work
  (~0.5 ms render + 0.05 ms simulation per frame) is about 5% of the 10 ms
  budget, so the proxy cannot predict the HD 520 result. Spike A measured the
  world renderer alone at 107 to 128 FPS on llvmpipe in an earlier session; the
  difference is the machine, not the client (see the A/B above).
* **Gate status: open.** It is decided by hardware lab protocol 5.2 on R1 (HD
  520), which needs the rigs.

## Defects found by the gate run (fixed)

* A release rebuild of `ashford_gb` differed from the recording in one PVS
  byte (ericw `vis` is not deterministic either), and the client refused the
  relit map: `map_simulation_hash` v2 now covers only what the simulation
  reads (D-28; replay goldens updated by substitution, regression test).
* `+timedemo` exited 0 when the demo could not start, so a gate or smoke run
  could pass without measuring anything: the client now exits 1, and
  `smoke.py` requires the timedemo report with frames > 0.

## Other Wave 4 checks (same day)

* `smoke.py` under Xvfb (`linux-gcc`, `-gfxdebug -gfxstrict`): 7/7 steps
  (three maps, negative control, modelview, dedicated server, timedemo), 0
  validation errors, 0 missing assets, client peak RSS 167 MB.
* `replay.py`: 5/5 scenarios and 2/2 content demos, on two different content
  builds.
* `dev.py test-tsan`: 5/5 steps, including `spike_netsim` (10 clients, 2 live
  bots, 50 ms lag, 2% loss) and `spellstrike_ds` with bots for 1280 ticks.
* CI on `e0c4a73`: every job green, MSVC with `/WX` and 0 warnings of any
  kind, the 20 s fuzz run of all 23 targets.
