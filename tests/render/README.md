# Render regression tests and the client smoke test

Automated visual verification (QA principles section 8) and the client's
end-to-end smoke test (section 5). Everything here runs headless under Xvfb
with Mesa llvmpipe and is deterministic: two runs on one machine give
bit-identical screenshots.

| Path | What |
|---|---|
| `tests/render/cases.json` | the cases: map, camera, frozen time, cvars, commands, tolerances, region assertions |
| `tests/render/make_maps.py` | generator of the purpose-built test maps (mapgen, deterministic, `--check`) |
| `tests/data/maps/render/rt_*.map` | the test maps (generated, committed; Valve 220, open them in TrenchBroom) |
| `tests/render/textures/*.png` | test-only textures (`rt_checker`) |
| `tests/golden/render/<profile>/*.png` | approved reference images per renderer profile ([README](../golden/render/README.md)) |
| `tests/golden/render/CHANGELOG.md` | every reference update: date, cases, reason (appended by `--update`) |
| `tools/ci/render_check.py` | runs the cases, compares, reports (tools/ci output contract) |
| `tools/ci/imgcmp.py` | image metrics library + CLI (`tools/ci/tests/test_imgcmp.py`) |
| `tools/ci/smoke.py` | end-to-end smoke test: client per map, negative control, modelview, dedicated server, timedemo |

## 1. Running

Needs a build with `spellstrike`, `modelview`, `grimc`, `texc` and the
`content` target (shipping maps in `<build>/base`), ericw-tools in
`tools/bin/ericw-tools` (`python3 tools/fetch_tools.py --only ericw`), Python
>= 3.10 with numpy and Pillow, and a display (Xvfb).

```sh
cmake --build build/dev --target spellstrike modelview grimc texc content
xvfb-run -a -s "-screen 0 1280x720x24" python3 tools/ci/render_check.py --build build/dev
python3 tools/ci/render_check.py --build build/dev --repeat 2          # also proves determinism
python3 tools/ci/render_check.py --build build/dev --cases 'light_*,trans_grate' --json out.json
python3 tools/ci/render_check.py --build build/dev --list
python3 tools/ci/render_check.py --build build/dev --perturb "r_fullbright 1"   # sensitivity check (must fail)
python3 tools/ci/imgcmp.py actual.png expected.png --diff diff.png              # ad-hoc comparison
python3 tools/ci/tests/test_imgcmp.py                                           # metric unit tests
```

Output (`--out`, default `<build>/render_check`):

* `cases/<name>/actual.png`, `diff.png` (left: |actual - expected| x 8; right:
  the reference dimmed with every pixel above the threshold in red),
  `same_as_diff.png`, `log.txt` (client log), `cmd.txt` (exact client command
  line: run it without `+quit` to look around), `user1/` (the run's user dir);
* `results.json`: per case metrics, tolerances, pass/fail, paths, world
  statistics, the repro command; per culling check the counters and ratio;
* `game/`: the compiled test maps and textures (cached by content hash: map
  source, grimc binary, materials.gdf, texture PNGs, ericw-tools files).

Exit status 0 = all passed; 1 = failures (every finding names the case line in
`cases.json`, expected / actual and a repro command); 2 = infrastructure (no
build, content, ericw-tools, display, numpy / Pillow) or a renderer profile
without references (compare-only report: images are rendered and checked
against the region assertions, PVS identity and culling checks, but nothing
is compared with references).

A full run (59 cases, 55 with references, both apps) takes about 25 s on the
4-core dev VM; `--repeat 2` about 45 s.

## 2. The render test contract

Use `menu_open online` for Join. The console form is `connect <host[:port]> [password]`. Keep credentials out of screenshot scripts and command lines.

render_check.py and smoke.py drive the client only through these command-line
options, console commands and cvars. The game client (`apps/spellstrike`,
`game/client`, [docs/design/client.md](../../docs/design/client.md)), which
replaced the Phase 0 viewer, **keeps them with the same meaning**
(engine side: [render.md §9](../../docs/design/render.md#9-screenshots-automation-r_speeds)).
Cheat-protected ones (`r_fixed_time`, `setviewpos`, `model_offset`,
`testdlight`, `lightstyle`, `lightstyle_time`, `benchmark_world`,
`r_gfx_selftest`) need `sv_cheats 1` on the client's listen server; both
tools pass it first (`-benchmap` is a command-line option and needs no cheats). While `r_fixed_time` freezes the render clock the listen
server does not tick, so the world stands still and no screenshot depends on
frame timing; until a snapshot arrives the camera is the free camera at the
spawn (the old viewer's spawn view, no viewmodel):

| Item | Meaning |
|---|---|
| `-basedir <dir>`, `-game <dir>` | content root, extra game directory on top (test maps and textures) |
| `-userdir <dir>` | writable user dir; screenshots land in `<userdir>/screenshots/<name>.png`, benchmarks in `<userdir>/benchmarks/<map>.json`; a fresh dir per run, so no `config.cfg` carries over |
| `-width N -height N -windowed -nomessagebox` | exact drawable size, no dialogs |
| `-gfxdebug -gfxstrict` | graphics API validation on; exit code 3 when any validation error was counted |
| `+cmd args ...` | console commands after the configs, executed in order; `wait N` defers the rest by N frames |
| `map <name>` | loads `maps/<name>.gbsp` synchronously (server, client and world renderer: the loopback handshake is pumped before `map` returns) and spawns at the first `info_player_*` |
| `setviewpos x y z pitch yaw` | camera = eye position, degrees, positive pitch looks down (activates the free camera: no viewmodel) |
| `r_fixed_time <s>` (cheat) | **render-time freeze**: `RenderFrame::time` = s, `dt` = 0, light style clock = s (wins over the game's clock). Freezes light styles, liquid warp, animated / scrolling textures, sprite animation, decal fade, the console cursor. `-1` = live. Implemented in `engine/render` (`render_time_frozen()`), so the game client gets it for free |
| `lightstyle_time <s>` (cheat) | viewer: light style clock only (kept; `r_fixed_time` supersedes it) |
| `cl_drawhud 0` | hides the HUD and the free camera's status line (which shows frame times); not the console, `r_speeds` or the viewmodel |
| `screenshot <name>` | reads back the **next** finished frame (after 2D) as `<name>.png`; anything changed later in the same frame's command buffer is still in that frame, so always `screenshot x; wait 1` before changing the scene |
| `world_stats` | logs one line `world_stats: leaf L cluster C draw_all 0/1 pvs_leafs N visible_leafs N surfaces N triangles N batches N sky_faces N liquid_faces N brush_models N dlights N` for the last frame (keys stable, new ones appended) |
| `testdlight r g b radius` (cheat) | a dynamic light 64 units in front of the camera |
| `model_offset <n> x y z [yaw]` | moves brush entity `*n` |
| `quit` | clean exit (exit code 0, or 3 under `-gfxstrict` with validation errors) |
| `r_*` cvars | `r_novis`, `r_fullbright`, `r_lightmap`, `r_lightmap_filter`, `r_texture_filter`, `r_anisotropy`, `r_fog`, `r_wateralpha`, `r_speeds`, `r_dlights`, `r_gamma`, `r_vsync`, `r_gfx_selftest` (one deliberate validation error) |
| `-benchmap <map> -benchseconds N` | smoke.py: load, fly the benchmark path N s, write the JSON (`frames`, `rss_peak_mb`, ...), quit |
| `cmdlist <filter>` | smoke.py probes for a `timedemo` command |
| `timedemo <name>` | plays `demos/<name>.gdem` one tick per frame, writes `benchmarks/timedemo_<name>.json`, quits when given on the command line (exit code 1 if the demo cannot start) |
| log format | `ERROR: ` / `FATAL: ` prefixes for error lines; `render: GL \| <renderer> \| <version>` names the renderer (profile); `render: shut down (N graphics validation error(s))` at exit |

modelview (development tool) has its own small contract: `-basedir`, `-game`,
`-userdir`, `-width/-height`, `-gfxdebug/-gfxstrict`, `-map <name>` (command
line), `-bench N`, `setpos x y z`, `setang pitch yaw roll`, `mv_fixed_dt <s>`
(fixed simulation step, applied from the frame whose commands set it),
`r_fixed_time`, `mv_hud 0/1`, `mv_*` model and effect commands, `clear`,
`toggleconsole`, `screenshot`, `quit`. Cheats are enabled (no server).

## 3. Determinism

Every case runs in a new process with a new user directory and:

* `r_fixed_time <case time>` (default 0.05 s): render clock frozen (section 2);
* spellstrike: `cl_drawhud 0`, `r_vsync 0`; modelview: `mv_hud 0` and
  `mv_fixed_dt 0.016`, so effects, particles, beams, projectiles and animations
  advance by exactly 16 ms per frame and the screenshot is taken N frames after
  the spawn (the fx RNG is seeded, the stress RNG too);
* timing text that cannot be frozen (the `r_speeds` CPU-time fields) is masked
  (`masks`, excluded from comparisons and from the determinism check).

`--repeat N` renders every case N times and requires bit-identical PNGs
(masks excepted). On this VM (Mesa 25.2.8 llvmpipe, LLVM 20.1.2) all cases
are bit-identical over 3 runs (modelview cases: 8 runs), also under a fresh
`xvfb-run` server. Without the freeze (`--perturb "r_fixed_time -1" --repeat 2`)
six cases differ between runs (the liquid views: warp; `hud_rspeeds`: fps text);
see section 6.

## 4. Cases (`cases.json`)

```json
{"version": 1,
 "defaults": {"app": "spellstrike", "size": [640, 360], "time": 0.05, "wait": 10, "mv_dt": 0.016,
              "cvars": {}, "app_cvars": {"spellstrike": {...}, "modelview": {...}},
              "tolerance": {...}, "subsystem": "engine/render"},
 "cases": [{"name": "light_shadow", "map": "rt_light", "camera": [-256, -360, 240, 38, 90],
            "cvars": {"r_lightmap": "1"}, "commands": ["testdlight 1 0.4 0.1 300"],
            "tolerance": {"min_ssim": 0.99}, "masks": [[x, y, w, h]],
            "regions": [{"type": "brighter", "a": [x, y, w, h], "b": [x, y, w, h], "min_diff": 40}],
            "same_as": "other_case", "same_as_tolerance": {"max_abs": 0}, "stats": true,
            "reference": true, "purpose": "...", "subsystem": "engine/render/world"}],
 "checks": [{"type": "culling", "name": "...", "pvs": "vis_room_a", "novis": "vis_room_a_novis",
             "metric": "triangles", "max_ratio": 0.6}]}
```

| Key | Meaning |
|---|---|
| `name` | `[a-z0-9_]+`, unique; the reference is `tests/golden/render/<profile>/<name>.png` |
| `app` | `spellstrike` (map viewer / client) or `modelview` |
| `map` | `rt_*`: compiled from `tests/data/maps/render`; otherwise `<build>/base/maps` (shipping maps). modelview: optional `-map` |
| `camera` | `[x, y, z, pitch, yaw]`; spellstrike `setviewpos`, modelview `setpos` + `setang`; omitted = spawn / modelview default |
| `time`, `size`, `wait` | `r_fixed_time`, viewport, frames between the setup and the screenshot |
| `cvars` | set before the map loads (after `defaults.cvars` and `app_cvars`) |
| `commands` | console commands after the camera is placed (`mv_fx`, `testdlight`, ...) |
| `tolerance` | merged over the defaults: `pixel_threshold` (16), `max_frac_above`, `max_mean_abs`, `max_p99_abs`, `max_abs`, `min_ssim`, `max_mean_luma_diff` (see `imgcmp.py`) |
| `masks` | rects `[x, y, w, h]` (pixels, top-left origin) excluded from comparisons |
| `regions` | assertions on the actual image, independent of the reference: `mean_color` (`rect`, `rgb`, `tol`), `brighter` (`a`, `b`, `min_diff` luma), `contrast` (`a`, `b`, `min_diff`: either way round), `not_uniform` (`min_std`), `uniform` (`max_std`) |
| `same_as` | the image must match that case's image (default exactly); used for PVS on vs `r_novis 1` |
| `stats` | run `world_stats` after the screenshot and keep the counters (culling checks) |
| `reference` | `false`: no reference image (only `same_as` / regions) |
| `checks: culling` | PVS case `draw_all 0`, r_novis case `draw_all 1`, and `metric(pvs) / metric(novis) <= max_ratio`: culling actually removes geometry |

Default tolerances (chosen from the measurements in section 6): pixel
threshold 16, at most 0.2% of the pixels above it, mean absolute difference
<= 1.0, SSIM >= 0.995, |mean luma difference| <= 0.5. Identical renders give
0 / 0 / 1.0 / 0. The modelview model and effect cases (`mv_props`, `mv_skinned`,
`mv_team`, `mv_factions`, `mv_roster`, `mv_viewmodel`, `mv_viewmodel_item`,
`mv_fireball`, `mv_particles`, `mv_beam`) use
`max_frac_above` 0.0005: their subject covers a small part of the frame, so a
whole-frame 0.2% would let a change of the model itself (e.g. its texture
filtering: 150-400 pixels) pass.

### Case list (59)

| Group | Cases | Feature |
|---|---|---|
| rt_hall | `hall_trilinear`, `hall_nearest`, `hall_bilinear`, `hall_aniso16` | texture filtering toward the horizon (regions: trilinear band uniform, nearest band aliased) |
| | `hall_perspective`, `hall_perspective_720` (1280x720) | perspective-correct interpolation |
| | `hall_fog` | linear fog (region: far end = fog colour) |
| rt_depth | `depth_brushes`, `depth_closeup`, `depth_model_offset` | interpenetrating brush entities, brush entity transform |
| | `nearclip_wall`, `nearclip_corner` | near-plane clipping (eye 3 / 6 units from walls) |
| | `hud_rspeeds` | `r_speeds 1` overlay (timing fields masked) |
| rt_light | `light_shadow`, `light_lightmap_only`, `light_luxels` | lightmaps, shadows, lightmap UVs (nearest luxels) |
| | `light_colour` | coloured lights (regions: red, green, blue pools) |
| | `light_style_on`, `light_style_off` | light style 6 at t 0.05 (z) / 0.25 (a) (regions flip) |
| | `light_dlight` | dynamic light (regions: warm pool) |
| rt_sky | `sky_front`, `sky_back`, `sky_up` | sky cube map in three directions |
| rt_trans | `trans_water_above`, `trans_water_opaque`, `trans_water_below`, `trans_grate` | translucent warped water, alpha test |
| rt_vis | `vis_room_a` (+`_novis`), `vis_hall` (+`_novis`) | PVS: identical images with `r_novis 1`, culling ratio checks |
| shipping | `ship_gb_box_spawn`, `ship_gb_box_overview`, `ship_lab_water`, `ship_lab_corridor`, `ship_ash_spawn`, `ship_ash_hall`, `ship_ash_court` | the three shipping maps from `<build>/base` |
| modelview | `mv_props`, `mv_skinned`, `mv_team`, `mv_factions`, `mv_roster`, `mv_viewmodel`, `mv_viewmodel_item` | static / instanced and skinned models at a frozen animation time, team colours, the faction models, two roster characters, the staff viewmodel and an item viewmodel in its recharge clip |
| | `mv_look_dark_corner`, `mv_look_bright_wall` (no reference: region assertions only) | PREALPHA_PLAN §6 on `rt_light`: a Covenant character with the game's look (`mv_rim`: light floor and crimson rim) 350 units away in the unlit corner must be 8 luma brighter than the corner; a light-painted Warden in front of the lit west wall must differ from it by 30. With today's art both pass without the floor and rim too; they guard the repainted dark Covenant (a scratch atlas darkened to 20% gives 5.0 vs 3.9 luma without them, 14.3 vs 3.9 with them) |
| | `mv_explosion`, `mv_fireball`, `mv_beam`, `mv_particles`, `mv_decals` | effects at a fixed simulation step: sprites, particles, glow, trail, lightning beam, decals on a lit world |
| | `mv_hud`, `mv_console` | 2D: HUD text, console with scrollback and input line |

## 5. Test maps

`python3 tests/render/make_maps.py` writes `tests/data/maps/render/rt_*.map`
with the mapgen library (`tools/content_gen/mapgen`); `--check` fails when a
committed map differs from the generator. Each map compiles in under 2 s
(`grimc bridge`, full ericw-tools quality). Entities are validated against
`editor/trenchbroom/spellstrike.fgd`. When a layout changes, update the
cameras and region rects in `cases.json` and the references (section 7).

`rt_checker` (128x128, 4x4 cells of 32 texels and a small red orientation
mark) is compiled with `texc --palette 0`: the shipping pipeline's palette
mips would posterise a two-colour checkerboard (its mips map back to black,
white or the red mark), which would test texc's palette rather than the GPU's
filtering. The shipping-map cases cover palettised textures.

## 6. Sensitivity (the tests catch real regressions)

Measured on the dev VM with the initial references and the default
tolerances (QA-1; `--perturb "<commands>"`, or a copy of `cases.json` with
every camera moved +1 unit along X). "Fail" = failing cases out of 49 (the two
`*_novis` cases have no reference, so they only fail when the PVS view and the
r_novis view disagree):

| Perturbation | Fail | Cases that still pass, and why |
|---|---:|---|
| none, `--repeat 2` (also under a fresh `xvfb-run` server, maps recompiled) | 0 | every metric exact: max 0, SSIM 1.0; all runs bit-identical |
| `r_fullbright 1` | 36 | modelview grid scenes (no world), `sky_up` (sky is not lightmapped) |
| `r_lightmap 1` | 34 | the same, plus the two cases that already use `r_lightmap 1` |
| camera +1 unit in X | 44 | `sky_up` (a translation does not change the sky), the two spawn-camera cases (not moved) |
| `r_texture_filter bilinear` (default trilinear) | 21 | dark or untextured views and modelview (models / sprites keep their samplers), `hall_bilinear` (already bilinear) and `hall_perspective_720` (SSIM 0.9984: at 1280x720 the minification differences are smaller); the other five rt_hall cases fail |
| `r_texture_filter nearest` | 39 | `hall_nearest` (already nearest), the two lightmap-only views, `sky_front` / `sky_up` (the sky has its own sampler), `mv_particles`, `mv_hud`, `mv_console` (small sprites / font atlas) |
| `r_lightmap_filter 0` (nearest luxels) | 25 | rt_hall (uniform minlight), modelview, `light_luxels` (already 0) |
| `r_gamma 1.1` | 47 | (all; detected by the mean / luma metrics: no pixel moves by more than 9) |
| `r_fixed_time 0.35` (instead of 0.05) | 11 | everything without animated light styles in view, liquids or texture animation |
| `r_dlights 0` | 1 | only `light_dlight` uses a world dynamic light |
| `r_fixed_time -1` (live clock) with `--repeat 2` | 8 | 6 cases are no longer bit-identical between runs (the four rt_trans cases, `ship_lab_water`: liquid warp; `hud_rspeeds`: fps text) and the two light-style-off cases miss the frozen 'a' frame |

## 7. Changing references

Only with `--update --reason "..."`, never because a comparison failed and
never automatically. See [tests/golden/render/README.md](../golden/render/README.md)
for the policy (`Golden-Update:` commit trailer, independent review of the
images and diffs, CHANGELOG entry).

## 8. Smoke test (`tools/ci/smoke.py`)

```sh
xvfb-run -a -s "-screen 0 1280x720x24" python3 tools/ci/smoke.py --build build/linux-gcc   # CI nightly
python3 tools/ci/smoke.py --build build/dev --maps gb_box --seconds 2 --json smoke.json
```

Steps and assertions are in the script's docstring: per shipping map the
client with `-gfxdebug -gfxstrict` at 1280x720 flies the benchmark path
(`-benchmap`, default 4 s) and takes a screenshot (exit 0, no ERROR/FATAL
lines, 0 validation errors, benchmark JSON with frames > 0, peak RSS < 300 MB
(`os.wait4` rusage), non-blank screenshot); the `r_gfx_selftest` negative
control must exit 3 with exactly one validation error; modelview with the
`mv_*` effects and `modelview -bench`; the dedicated server
(`spellstrike_ds -ticks 320 +map ...`) when its binary exists; a timedemo
step when the client has a `timedemo` command (else skipped: "timedemo not
implemented yet"). Results in `<build>/smoke/` (`results.json`, per-step
logs, screenshots, benchmark JSONs).
