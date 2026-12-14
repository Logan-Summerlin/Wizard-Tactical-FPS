# Spike A: map viewer and world benchmark

| | |
|---|---|
| **Status** | Done on the dev VM (2026-12-14); hardware lab runs pending (R1 = HD 520 gate rig) |
| **Plan** | PROJECT_PLAN 19.1 Phase 0: "SDL3 + sokol_gfx rendering a map compiled by our tools, with lightmaps and PVS", gate **>= 200 FPS on the HD 520 rig with < 250 MB RAM** ([hardware-lab.md](hardware-lab.md) 6) |
| **Code** | `apps/spellstrike` (viewer: `app_viewer.*`, `app_sysmem_*`), world renderer ([render-world.md](render-world.md)) |
| **Maps** | `content/maps/gb_box.map`, `lab_movement.map`, `ashford_gb.map`, compiled with `grimc bridge` (ericw-tools + our converter) |

## 1. Building and running

```sh
cmake --preset dev -B build/world && cmake --build build/world -j2
# content: grimc's bridge (ericw-tools qbsp / vis / light, then conversion
# to .gbsp with lightmap pages, light styles and the light grid)
for m in gb_box lab_movement ashford_gb; do
  build/world/bin/grimc bridge content/maps/$m.map -o build/world/base/maps/$m.gbsp \
      --textures content/textures --ericw tools/bin/ericw-tools --work build/world/work --threads 2
done
# viewer
build/world/bin/spellstrike -basedir content -game build/world/base +map ashford_gb
# benchmark (writes <userdir>/benchmarks/<map>.json and quits)
build/world/bin/spellstrike -basedir content -game build/world/base \
    -width 1280 -height 720 -benchmap ashford_gb -benchseconds 30
```

`-game <dir>` (or `fs_adddir <dir>` / `+fs_adddir`) mounts an extra game
directory over `-basedir`, so compiled maps never go into `content/`.

### Viewer controls and commands

| | |
|---|---|
| mouse, `W A S D`, `Space` / `Ctrl` (up / down), `Shift` (slow) | noclip flight through the default binds (`+forward` ... `+jump`, `+duck`, `+walk`; `viewer_speed`, default 400 u/s); the console (`` ` ``) releases the mouse |
| `map <name>` / `disconnect` | load `maps/<name>.gbsp` / unload |
| `viewpos` / `setviewpos x y z [pitch yaw]` | print / set the camera (eye position, degrees, positive pitch looks down) |
| `r_speeds 1` | core overlay plus the world lines (leaf, cluster, contents, PVS / visible leaves, surfaces, triangles, batches, dlights, light style timings, lightmap memory) |
| `testdlight [r g b] [radius]` / `testdlight clear` | a dynamic light 64 units ahead of the camera (default 1 0.55 0.2, radius 300) |
| `lightstyle_time <s>` | freeze the light style clock at `s` seconds (`-1` = live); used for deterministic screenshots |
| `lightstyle <n> [pattern]` | print / set a style pattern (`a`..`z`) |
| `model_offset <n> x y z [yaw] [hide]` | move a brush entity (doors, platforms) |
| `benchmark_world [seconds]` | fly the benchmark path (30 s default) and write the JSON |
| `screenshot <name>` | engine screenshot (`<userdir>/screenshots/`) |

The viewer enables cheats (`r_lightmap`, `r_fullbright`, `r_novis`,
`r_lockpvs` ... are cheat cvars) since there is no server.

## 2. Benchmark

`benchmark_world [seconds]` / `-benchmap <map> [-benchseconds n]`:

* **Path:** the map's `info_player_*` (eye height) then `light` /
  `light_spot` origins, points in solid skipped, ordered by a greedy
  nearest-neighbour tour that prefers neighbours reachable in a straight line
  through open space (segments sampled every 8 units against the BSP); where
  none is, the camera cuts to the next point instead of flying through a
  wall. Looping at `benchmark_speed` (400 u/s), looking 256 units ahead,
  pitch clamped to +-30 degrees. Deterministic (no timing dependence besides
  frame time).
* 30 warm-up frames are discarded; vsync and `fps_max` are turned off for the
  run and restored afterwards; samples are allocated before the measured
  frames.
* `p1_low_fps` = average frame rate of the slowest 1% of frames;
  `median_ms`, `p99_ms` from the sorted frame times.
* JSON (`<userdir>/benchmarks/<map>.json`): `map, frames, seconds, avg_fps,
  median_ms, p1_low_fps, p99_ms, max_ms, world_tris_avg, batches_avg,
  visible_leafs_avg, mem_tracked_mb, rss_peak_mb, peak_mem_mb, renderer`
  (the required fields and the hardware-lab protocol's) plus `width, height,
  preset, draw_calls_avg, world_surfaces_avg, camera_in_solid_frames,
  path_points, path_cuts, path_units, heap_allocs_per_frame,
  lightstyle_steps, lightstyle_work_frames, lightstyle_update_avg_ms,
  lightstyle_update_max_ms, lightstyle_composite_avg_ms,
  lightstyle_luxels_avg, lightstyle_upload_kb_avg,
  lightstyle_max_luxels_per_frame, lightstyle_dynamic_luxels, mem_tags_mb
  {tag: MB}, cpu_ms_avg {profile counter: ms per frame}`.
* `rss_peak_mb`: Linux `VmHWM`, Windows `PeakWorkingSetSize`.

## 3. Results (dev VM)

**Rig:** cloud VM, 4 vCPU Intel Xeon 2.3 GHz, 16 GB, no GPU: Mesa 25.2.8
**llvmpipe** (software rasteriser, GL 4.5 core) under Xvfb, 1280x720,
preset medium, GCC 13 RelWithDebInfo. Software rendering makes the absolute
frame rates meaningless for the HD 520 gate; they are recorded as a baseline
for regressions and the CPU-side numbers are representative.

| Map | Frames / 30 s | avg FPS | median ms | 1% low FPS | p99 ms | max ms | world tris | batches | draw calls | visible leafs | tracked MB | RSS peak MB |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| gb_box | 3485 | 116.2 | 8.55 | 81.0 | 11.37 | 16.0 | 536 | 9.2 | 11.2 | 23.3 | 55.2 | 133.0 |
| lab_movement | 3829 | 127.6 | 7.51 | 65.7 | 14.27 | 17.9 | 743 | 4.2 | 6.2 | 12.5 | 58.4 | 135.4 |
| ashford_gb | 3210 | 107.0 | 9.01 | 62.5 | 14.99 | 17.2 | 549 | 13.6 | 15.6 | 37.6 | 60.2 | 140.9 |

Path: gb_box 11 points (8155 units, 0 cuts), lab_movement 59 (34649, 4
cuts), ashford_gb 54 (20457, 10 cuts); 0 frames in solid; 0.00 heap
allocations per frame on every map.

### Stage breakdown (CPU ms per frame, averages over the run)

| Stage | gb_box | lab_movement | ashford_gb |
|---|---:|---:|---:|
| world.lightstyles (all frames) | 0.025 | - | 0.058 |
| world.visibility | 0.030 | 0.031 | 0.030 |
| world.opaque (submit) | 0.293 | 0.259 | 0.281 |
| world.brush | - | <0.001 | 0.011 |
| world.sky | - | - | 0.028 |
| 2d (HUD, overlay) | 0.047 | 0.040 | 0.042 |
| render.frame (whole frame incl. llvmpipe rasterisation and swap) | 8.57 | 7.80 | 9.31 |

The world's own CPU work is about 0.35-0.45 ms per frame; the rest of the
frame time is llvmpipe rasterising on the same CPU. For comparison at the
ashford spawn view: 6.4 ms per frame with the world, 1.7 ms with
`r_drawworld 0` (the clear, HUD and swap).

### Light styles

| Map | dynamic luxels | style steps | work frames | luxels / work frame | update avg ms | of which composite | upload KB avg | max ms |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| gb_box | 27634 | 302 | 446 | 13817 | 0.188 | 0.120 | 122 | 0.45 |
| ashford_gb | 56197 | 302 | 760 | 13480 | 0.243 | 0.160 | 179 | 1.92 |

At the default `r_lightstyle_budget 16384` a style step is spread over 2
(gb_box) to 4 (ashford_gb) frames. gb_box meets the 0.2 ms per update target
on this VM; ashford_gb's average is 0.24 ms because of its many small faces
(see [render-world.md](render-world.md) 4). Lowering the budget to 8192
halves the per-frame cost at the price of 7 frames per step on ashford_gb.

### Memory (MB, tracked by tag)

| Tag | gb_box | lab_movement | ashford_gb |
|---|---:|---:|---:|
| map (32 MB is the core's pre-reserved level arena) | 32.6 | 34.4 | 33.9 |
| core | 10.2 | 10.2 | 10.2 |
| render.textures | 2.8 | 2.8 | 4.8 |
| render.lightmaps | 0.7 | 1.8 | 1.5 |
| render.buffers | 3.5 | 3.7 | 4.4 |
| ui (fonts, 2D) | 4.7 | 4.7 | 4.7 |
| **tracked total** | **55.2** | **58.4** | **60.2** |
| **RSS peak** | **133.0** | **135.4** | **140.9** |

RSS includes the llvmpipe driver, Mesa's shader cache and the X client
libraries; on a hardware driver the GPU-side copies of textures move to
"GPU shared" memory. Both totals are well under the 250 MB gate.

## 4. Gate assessment

| Criterion | Dev VM result | Status |
|---|---|---|
| Map compiled by our tools, lightmaps, PVS | maps compiled with `grimc bridge`; lightmaps with animated styles; PVS culling (ashford_gb: 37.6 of 371 leafs visible on average) | met |
| >= 200 FPS on the HD 520 (R1) | 107-128 FPS on a software rasteriser; CPU work of the world 0.35-0.45 ms per frame | **to be measured on R1** (hardware lab protocol 5.2) |
| < 250 MB RAM | 55-60 MB tracked, 133-141 MB RSS | met on the dev VM; re-check on R1 (`peak_mem_mb`, RSS, GPU shared) |

The submission side is light (4-16 draw calls, ~500-750 world triangles per
frame) and allocation-free, so the R1 result should be bound by fill rate
(1280x720 with fog and lightmaps at MSAA 0 on `low`, 2x on `medium`). The lab
should run `+r_preset low` per the protocol and `medium` for information.

## 5. Verification screenshots

Taken under Xvfb (llvmpipe) with the engine `screenshot` command at
1280x720 and inspected. Configs (run with `+exec <name>` from the user dir):

| Shot | Map, view | Checks |
|---|---|---|
| `gb_box_spawn`, `gb_box_overview` | gb_box spawn, high overview | lightmaps, soft shadows, no seams between faces or pages |
| `gb_box_r_lightmap`, `gb_box_r_fullbright`, `gb_box_chunky_luxels` | same | `r_lightmap 1` (white albedo), `r_fullbright 1`, `r_lightmap_filter 0` (nearest luxels, borders replicated) |
| `gb_box_style_t005_m` / `_t185_q` | floor under a style-11 light, `lightstyle_time 0.05` / `1.85` | style frames `m` vs `q`: mean RGB 107.8/97.1/85.1 vs 115.9/103.1/88.8 |
| `gb_box_style1_a` / `_z` | `lightstyle 1 a` / `z` | dark vs bright warm floor (mean 78.8 vs 116.0) |
| `gb_box_dlight_speeds` | `testdlight`, `r_speeds 1` | orange pool of light on the floor, "dlights 1/1" |
| `ash_spawn`, `ash_sky_yaw000..315`, `ash_sky_up` | ashford_gb courtyard | dusk cube map with the sun glow to the front right (README: "toward the front-right"), linear fog |
| `sky_yaw000..315`, `sky_up`, `sky_up45`, `sky_down` | `r_skytest 1`, `r_drawworld 0` | the whole sky around the eye: horizon level all around, no seams at face edges or at the zenith; the only remaining line is in the content (see 6) |
| `ash_door` / `ash_door_open` | ashford_gb func_door (`*3`), `model_offset 3 0 0 120` | brush entity drawn and lit by `world.brush`, moved |
| `ash_grate` | alpha-tested grate | `{` material discard, room visible through it |
| `ash_torch_t005` / `_t185`, `ash_torch2`, `ash_torch_r_lightmap`, `ash_torch_r_fullbright` | torch-lit hall | flickering torch styles, warm light pools, debug views |
| `lab_spawn`, `lab_water_above`, `lab_water_above_opaque`, `lab_water_below` | lab_movement corridor and pool | translucent warped water (`r_wateralpha 0.6` vs `1`), seen from below the surface (two-sided, contents 0x2 = water in `r_speeds`) |
| `lab_ladder`, `lab_ivy` | func_ladder, func_ivy | brush entities with alpha-tested textures |

Re-running the gb_box set after the light style upload rework (page-ordered
faces, dirty-row uploads, budget 16384) gave pixel-identical images for all
frozen-time shots.

Example config (`gb_box`, abridged):

```
map gb_box
lightstyle_time 0.05
wait 20
screenshot gb_box_spawn
setviewpos 700 600 300 25 225
wait 10
screenshot gb_box_overview
r_lightmap 1
wait 10
screenshot gb_box_r_lightmap
...
quit
```

## 6. Findings

* **Sky face orientation:** loading the cube through the render core
  (faces unrotated in engine order) needed a per-face lookup in the shader,
  and clamping inside each face left a 2-3 pixel line at every edge. The sky
  now builds its own cube with the README's GL / D3D11 recipe and uses
  hardware seamless filtering (render-world.md 7, deviation D2).
* **Content:** `sky_dusk_*.png` are Floyd-Steinberg dithered per face, which
  pushes quantisation error into the last column of each row: e.g. `lf`
  column 255, rows 110-118 is (141, 95, 119) next to (110, 78, 111). It shows
  as a faint 1-texel line at the ft/lf edge (yaw 45). Fix in
  `tools/content_gen/assets/sky.py` (serpentine dithering, or dither the
  faces as one cross so the error crosses edges).
* **llvmpipe and uniform branches:** the fog plane / volume loops cost ~2 ms
  per frame on llvmpipe even when empty; uniform-branch guards removed that.
* **Light styles:** the 10 Hz recomposite is affordable on the CPU
  (5-7 ns per luxel, fixed point) when spread with a per-frame budget.
* `default.cfg` sets the preset-controlled cvars after `r_preset "auto"`,
  overriding the preset (render-world.md D5).
