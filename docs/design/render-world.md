# World renderer v1

| | |
|---|---|
| **Status** | v1 (2026-12-14), Spike A. Implements PROJECT_PLAN 6.3 steps 1-3, 6 and 8, 6.4, 6.8 (sky, fog, liquids) and the world part of 6.12 (presets) |
| **Code** | `engine/render/world*.{h,cpp}`, `lightmap*.{h,cpp}`, `material*.{h,cpp}`, `sky*.{h,cpp}`, `fog.{h,cpp}`, `presets.{h,cpp}`; shaders `shaders/world.glsl`, `sky.glsl`, `liquid.glsl` |
| **Tests** | `tests/client/render/world_*_test.cpp` (`grim_client_tests_render`) |
| **Client** | `apps/spellstrike` + `game/client` ([client.md](client.md)); free camera and `benchmark_world` in `game/client/cl_freecam.cpp` (formerly the Spike A viewer, [spike-a.md](spike-a.md)) |
| **Related** | [render.md](render.md) (render core, stages, lights), [rendering-look.md](rendering-look.md), [grimc.md](grimc.md) (lightmap packing), [formats.md](formats.md) (`.gbsp`) |

The world renderer draws a loaded `BspMap` (the game client binds the map its NetClient or demo world loaded):
the static world (model 0) and its brush entities, lightmapped with animated
light styles, detail textures, per-batch dynamic lights, fog, a cube-map sky
and translucent warped liquids. It plugs into the render core as stages; it
allocates nothing per frame after `world_load`.

## 1. Usage

```cpp
world_init();                         // once, after render_init() (registers the stages)
BspMap map;  map.load(bytes);         // caller owns the map
world_load(map);                      // keeps &map until world_unload()
// per frame, between render_begin_frame and render_end_frame:
render_set_view(view);                // the stages read frame.view
world_set_model_transform(3, Vec3(0, 0, door_z), 0.0f);   // movers
render_add_dlight(...);               // lights.h, as usual
// queries for gameplay / effects:
world_camera_contents();              // gbsp::kContents* at the eye (underwater tint, sounds)
world_bounds_potentially_visible(b);  // PVS + frustum test for entities
world_unload();                       // before the BspMap dies
world_shutdown();                     // before render_shutdown()
```

`world_load` order: entities parse, light styles (`defs/lightstyles.gdf`
through `render_lightstyles_load`), materials, lightmap pages, visibility
tables, the static vertex buffer (every face of every model, `gbsp::Vertex`
layout, one immutable `GpuBuffer`), the per-frame index `StreamBuffer`, fog,
sky. On any failure everything is unloaded again. `world_load` times on the
dev VM: gb_box 1.0 ms, lab_movement 3.4 ms, ashford_gb 16.8 ms (including the
sky cube: six PNG decodes and mip chains).

## 2. Stages

| Stage | Pass, order | Work |
|---|---|---|
| `world.lightstyles` | PrePass `kRenderStageUploads` | recomposite dynamic lightmap faces whose styles changed, upload dirty rows |
| `world.visibility` | PrePass `kRenderStageUploads + 1` | camera leaf, PVS, frustum, backface, dlight assignment, batches, one index upload |
| `world.opaque` | Main `kRenderStageWorldOpaque` | opaque batches, sorted by (material, lightmap page) |
| `world.brush` | Main `kRenderStageBrushEntities` | brush entities (opaque and alpha-tested), per-model matrix |
| `world.sky` | Main `kRenderStageSky` | sky faces at the far plane (`r_skytest 1`: a cube around the eye) |
| `world.alphatest` | Main `kRenderStageAlphaTest` | `{` world batches (discard below 0.5; alpha-to-coverage with MSAA) |
| `world.liquid` | Main `kRenderStageTranslucent` | liquid faces back to front, alpha blended, depth test without write |
| `world.speeds` | Main `kRenderStageDebugOverlay + 10` | world lines of the `r_speeds 1` overlay (bottom left) |

The lightmap upload runs in the PrePass (outside any render pass) with this
module's own staging buffer and `sg_copy_buffer_to_image`, because the core's
`texture_update()` only accepts updates recorded before `render_end_frame`
flushes them (which happens before the PrePass stages). See deviation D1.

## 3. Materials (`material_defs.*`, `material.*`)

A face's material name (the BSP texture name) resolves, in order:

1. a block in `defs/materials.gdf` with that name (later duplicates replace
   earlier ones; `*name` and `!name` liquids also match a block named with
   the other prefix or none);
2. otherwise the naming rules: `textures/<name>` with a leading `*` dropped
   (liquid), `{` kept (alpha test), and the flags implied by the prefix
   (`sky*` sky, `*`/`!` liquid, `{` alpha test, `+0..+9` animation frames).

Statements of a block (all optional):

| Statement | Meaning |
|---|---|
| `albedo <path>` | albedo texture (default from the naming rule) |
| `detail <path> [scale n]` / `detail_scale n` | detail texture (linear data; `colour *= detail.r * 2` when `r_detail` is on) and its repeats per albedo repeat (default 1) |
| `surface <name>` | surface type from `defs/surfaces.gdf` (footsteps, impacts); default from the flags: water, sky, none, else stone |
| `flags a b ...` | `sky liquid alphatest nodraw fullbright animated` |
| `scroll u v` | UV scroll in texture widths per second (wrapped with `fract`) |
| `alpha a` | liquid opacity at `r_wateralpha 0.6` (default 0.6) |
| `warp true\|false` | liquid UV warp (default true; amplitude 1/16 of a repeat) |
| `fog_color r g b` | 0..1; colour of the liquid's underwater tint (exposed for the game) |
| `skybox <path>` | sky material: the cube map to use |

Animated materials (`+0name` ... `+9name`): frames found consecutively from
`+0` are cycled at 10 fps, selected per batch from `render_time()`. Sky and
`nodraw` materials get `texture_white` and no albedo load. Missing textures
use the core's checker placeholder and are counted in the load log.

## 4. Lightmaps (`lightmap_build.*`, `lightmap.*`)

**Encoding.** Pages are RGBA8 **RGBM with range 4**: `light = rgb * a * 4`
in units where luxel byte 128 (`gbsp::kLuxelOne`) is 1.0, so overbright up
to 4x is kept. The CPU composite (fixed point: weights in 1/4096, `a =
ceil(max * 255 / (512 * 4096))`, a 2^32-scaled reciprocal table) is exact to
`rgbm_error_bound()`; the float reference `rgbm_encode` is used by tests.
Every face rectangle's border texel ring is replicated from its edge
(`lightmap_fill_border`) so bilinear filtering never reads a neighbour.

**Pages.** Pages come from grimc's packer (1024 wide, height as needed).
Static pages (only style-0 layers) are composited once at load into
immutable textures (`MemTag::RenderLightmaps`). Dynamic pages
(`kPageDynamic`) keep a CPU copy; their faces are kept sorted in page order.

**Light styles.** Every 10 Hz step (`render_lightstyle_frame()`), the faces
whose style values changed are marked; at most `r_lightstyle_budget` luxels
(default 16384) are recomposited per frame (round robin, so a larger step
finishes over the next frames), then only the dirty rows are uploaded as
full-width runs straight from the CPU copy (no repacking; runs within 4 rows
are merged; at most 16 copies per frame). The first update after a load is
a full rebuild. `lightmap_profile [runs]` (developer) times a full CPU
recomposite.

Measured on the dev VM (llvmpipe, 4 vCPU Xeon 2.3 GHz, 1280x720, while
rendering; [spike-a.md](spike-a.md)), per frame that does light style work:
gb_box 13.8k luxels, 0.12 ms composite + 0.07 ms upload = **0.19 ms**
average; ashford_gb 13.5k luxels, 0.16 ms + 0.08 ms = **0.24 ms** average
(a full recomposite of its 56k luxels takes 0.41 ms in isolation, 7.3
ns/luxel: its 831 small faces cost more per luxel than gb_box's 199). Worst
frames reach 0.45 / 1.9 ms when llvmpipe waits for the previous frame to
release the page; on a real GPU the upload is a queued driver copy.

| Cvar | Default | |
|---|---|---|
| `r_lightmap_filter` | 1 | (render core) 0 = nearest luxels |
| `r_lightstyles` | 1 | cheat; 0 freezes the dynamic pages |
| `r_lightstyle_budget` | 16384 | archive; luxels per frame, 0 = unlimited |
| `r_fullbright` | 0 | cheat; lightmaps ignored |
| `r_lightmap` | 0 | cheat; lighting on white albedo |

## 5. Visibility and batching (`world_vis.*`)

`WorldVis` is a CPU-only class (unit-tested without a GPU):

1. **Camera leaf** from the BSP tree; cluster -1 (solid or outside the map),
   `r_novis 1`, or a map without PVS: **draw-all** (every face, frustum and
   backface culled). `r_lockpvs 1` freezes the visible face set.
2. **PVS:** leaves whose cluster is visible from the camera cluster get the
   frame's `visframe` stamp; leaves outside the frustum (leaf bounds) are
   skipped.
3. **Faces** of visible leaves: deduplicated with a per-face stamp, backface
   culled (plane distance < -0.01; liquids are drawn from both sides, since
   grimc emits one side), classified by material flags into opaque,
   alpha-tested, sky, liquid or skip (`nodraw`, triggers).
4. **Dynamic lights** (`render_dlights()`, sphere vs. leaf bounds, refined by
   the PVS of the light's cluster) produce a per-face candidate mask. A
   light touches a face when its sphere reaches the face's bounds from the
   front **and a line from the light to the face is clear**
   (`WorldVisInput::light_reaches` = `render_scene_visible`, a ray through
   the collision world to up to six points of the part of the face's bounds
   inside the light's radius: the nearest to the light, the centre and the
   four corners, each 1 unit off the surface and 2 units inside the bounds;
   the first clear line ends the test). So a cast flash behind a wall
   does not light the floor on the near side of the wall; the PVS alone
   only keeps light out of rooms that cannot see the light's room. The
   test is per face, not per pixel: a face the light reaches in part is lit
   as a whole, so light still bends round a corner or a crate by the size
   of one face. Two points were too few: the map compiler cuts a floor
   along the sides of what stands on it, so the nearest point of the floor
   beside a crate is at the crate's foot, and whole floor faces stayed dark
   next to a light that plainly reached them. Cost on the development VM
   (informational): 72 lines for four radius-300 lights on `ashford_keep`
   (+0.05 ms a frame), 724 lines for eight radius-800 lights in the great
   hall (+0.3 to 0.7 ms). A light
   inside something solid (it does not reach its own position) is not
   tested, and neither is anything without a collision world.
5. **Batches:** faces are bucketed per slot (material x lightmap page);
   within a slot the faces no light touches form one batch and the lit
   faces one batch per set of lights, so a face draws with exactly the
   lights that reach it (at most `r_dlights_max`, the strongest by luminance
   x attenuation at the nearest point of the face bounds; at most 8, the
   shader's slots; at most 4096 lit faces a frame, the rest draw unlit).
   The batches are sorted and their indices written into one `u32` scratch
   array uploaded into the frame's `StreamBuffer`. Index layout: `[opaque]
   [alpha-tested] [sky] [liquids, back to front] [brush entity batches]`.
6. **Brush entities** (models >= 1): culled by world-space bounds against the
   frustum and the PVS (`leafs_in_bounds`), batched per model.

The arrays are sized at load (faces, slots, `max_indices`), so the per-frame
work allocates nothing (`heap_allocs_per_frame` 0.00 in every benchmark).

## 6. Shaders

`shaders/world.glsl` (programs `world`, `world_alpha`):

* vs: `view_proj`, `model` (brush entities), `uv_offset` (scroll); attributes
  `position, normal, uv, lm_uv` (gbsp::Vertex).
* fs per frame: inverse gamma, lightmap weight and constant light
  (`r_fullbright`), albedo-to-white (`r_lightmap`), linear fog, up to 4 fog
  planes and 4 fog volumes (each loop behind a uniform branch: llvmpipe
  evaluates them per pixel otherwise; 2.7 ms saved at the ashford spawn).
* fs per batch: detail weight and scale, fullbright, dlight count and up to 8
  dlights (position + radius, colour), the same attenuation as `lights.h`.
* `light = lightmap RGBM decode (rgb * a * 4) + dlights`, `colour = albedo *
  light (* detail * 2)`, fog, gamma.
* `world_alpha`: discards albedo alpha below 0.5 and writes alpha, so the
  alpha-to-coverage pipeline (MSAA only) smooths the edges.

`shaders/liquid.glsl`: UV warp `uv + amp * sin(2 pi (uv.yx * 0.5 + t * 0.15))`,
lightmap if the face has one, else an ambient term sampled from the map's
light grid at the face centre (luminance clamped to 0.12..2), alpha
`clamp(material alpha * r_wateralpha / 0.6)`, the same fog.

`shaders/sky.glsl`: see 7.

## 7. Sky (`sky.*`, `sky_math.h`)

Cube map name: worldspawn (or `info_map_params`) `skyname` ->
`textures/sky/<name>`, else the sky material's `skybox` statement, else
`textures/sky/<sky material name>`.
Faces: a 6-face `.gtex` (texc) or `<name>_ft/_bk/_lf/_rt/_up/_dn.png|.tga`.
Whatever the stored format, the cube is RGBA8 on the GPU with a mip chain
built at load (6 x n^2 x 4 x 4/3 bytes: 8.4 MB at 512^2, 2.1 MB at 256^2), so
the content build stores the painted skies full colour (texc `--format rgba8
--palette 0 --no-mips`; only the legacy `sky_dusk` keeps palette + BC1).
The skies and their matching `light_environment` values:
tools/content_gen/README.md ("Sky cubemap").

Convention: tools/content_gen/README.md ("Sky cubemap"): face `ft` looks
along +X with -Y to its right, etc. `sky.cpp` builds its own cube image with
the README's **GL / D3D11 recipe**: API faces +X -X +Y -Y +Z -Z = `ft, bk,
up rotated 90 degrees clockwise, dn rotated 90 degrees clockwise, lf, rt`, a
full mip chain (sRGB-aware), and the shader samples `g = (d.x, d.z, d.y)`.
Then the hardware's face selection and seamless cube filtering read exactly
the README texel, with correct neighbours across edges. The mip level is
computed from the angular pixel size (implicit derivatives of a cube lookup
are per face). The sky faces are drawn at the far plane (`z = 0.999999 w`,
depth test `LESS_EQUAL`, no depth write) after the opaque world, so they only
fill uncovered pixels. `world_sky_test.cpp` checks the README table, the
recipe against the GL rules for 4753 directions, the rotation helper, and
the seams of the committed faces.

`r_skytest 1` (cheat, developer) draws the sky on a cube around the eye; with
`r_drawworld 0` it shows the whole sky (used for the seam screenshots).

Size: `r_sky_size` (archived; 0 = full size, presets 256 / 256 / 0 / 0) caps
the face size. A bigger sky is halved at load, box-filtered in linear light
(`sky_downscale_face`, the same averaging as the mip chain), until it fits,
so the painted 512x512 skies cost 8.0 MB of GPU memory (six RGBA8 faces and
their mips) on Medium and High and 2.0 MB on Classic and Low, the 6 x 256²
of PROJECT_PLAN §15.2 (the 256² skies are unchanged). One sky is loaded at a
time; the value applies at the next `sky_load` (map load). The client logs
`world: sky <name> (NxN faces, M mips)`; `tools/ci/mem_check.py` reports the
sky's share of the world-texture memory from that line.
`world_sky_test.cpp` checks the size rule and the downscale on a synthetic
512² face.

## 8. Fog (`fog.*`)

* Linear: `fog_color`, `fog_start`, `fog_end` on worldspawn or
  `info_map_params` (`r g b` 0..255, or 0..1).
* `env_fog_plane` (point): slab from origin z down `fog_height` (48),
  `fog_density` (0.01), `fog_color`, `radius` (0 = whole map), `fog_max`.
* `env_fog_volume` (brush): exponential fog in the model's bounds,
  `fog_density` (0.002), `fog_max` (0.85), `fog_color`; the model is hidden.
* Up to 4 planes and 4 volumes; `r_fog 0` (cheat) disables all fog.

## 9. Brush entities

`world_set_model_transform(model, offset, yaw)`: translation from the
compiled position plus yaw (degrees, CCW from above) about
`gbsp::Model::origin`; the same convention as
`CollisionWorld::set_model_transform`. `world_set_model_visible` hides a
model. Hidden models are neither drawn nor lit; `env_fog_volume` models start
hidden. Brush models are drawn by `world.brush` only (never by the world
pass); their faces get lightmaps and dlights like the world.

## 10. Presets (`presets.*`)

`r_preset classic|low|medium|high` (default `medium`; `auto` = medium for
now; not archived, so a saved `config.cfg` keeps the individual values)
sets, when it changes:

| Cvar | classic | low | medium | high |
|---|---|---|---|---|
| r_texture_filter | nearest | bilinear | trilinear | trilinear |
| r_anisotropy | 1 | 1 | 1 | 16 |
| r_lightmap_filter | 0 | 1 | 1 | 1 |
| r_detail | 0 | 0 | 1 | 1 |
| r_dlights_max | 2 | 4 | 6 | 8 |
| r_msaa | 0 | 0 | 2 | 4 |
| r_max_texture_size | 128 | 256 | 512 | 0 |
| r_sky_size (7) | 256 | 256 | 0 | 0 |
| r_model_lod_bias ([render-models-fx.md](render-models-fx.md) §4) | 1 | 1 | 0 | 0 |
| r_model_lighting | 0 | 0 | 1 | 2 |
| r_env_reflections, r_shadows, r_soft_particles | 0 | 0 | 1 | 1 |
| r_normal_maps, r_glow | 0 | 0 | 0 | 1 |
| r_particle_density | 0.5 | 0.5 | 1 | 1 |
| r_palette_mode | 1 | 0 | 0 | 0 |

Rows for cvars that do not exist (yet) are skipped, so other modules only
have to register them. Changing a single cvar afterwards is fine (the preset
name is not reapplied until `r_preset` changes).

## 11. Statistics

`world_stats()` (`WorldStats`): camera leaf, cluster, contents, draw-all,
PVS and visible leaves, surfaces, triangles, batches (opaque, alpha), sky
and liquid faces, brush models, dlights, uniform uploads skipped, index
bytes, visibility CPU time and the light style timings. `r_speeds 1` adds
four world lines to the core overlay; the faces also feed
`render_stats().surfaces`.

The console command **`world_stats`** (`world.cpp`) logs the last frame's
culling counters as one machine-readable line:

```text
world_stats: leaf L cluster C draw_all 0/1 pvs_leafs N visible_leafs N surfaces N triangles N batches N sky_faces N liquid_faces N brush_models N dlights N
```

The keys are stable and new ones are only appended: `render_check.py`
parses the line to compare PVS culling against `r_novis 1` (the `culling`
checks in `tests/render/cases.json`, render test contract in
[tests/render/README.md §2](../../tests/render/README.md#2-the-render-test-contract)).
Without a loaded map it logs `world_stats: no map loaded`. The game client's
`benchmark_world` and `timedemo` reports read the same `world_stats()`
struct. For frozen frames (`r_fixed_time`) and a hidden HUD (`cl_drawhud 0`)
see [render.md §9](render.md#9-screenshots-automation-r_speeds).

## 12. Cvars and commands

| Name | Default | Flags | |
|---|---|---|---|
| `r_drawworld` | 1 | cheat | 0 hides the world |
| `r_novis` | 0 | cheat | ignore the PVS |
| `r_lockpvs` | 0 | cheat | freeze the visible set |
| `r_fullbright`, `r_lightmap` | 0 | cheat | see 4 |
| `r_dlights` | 1 | archive | dynamic lights on the world |
| `r_dlights_max` | 6 | archive | lights per batch (0..8) |
| `r_detail` | 1 | archive | detail texture weight (0..1) |
| `r_wateralpha` | 0.6 | archive | liquid opacity |
| `r_fog` | 1 | cheat | fog |
| `r_skytest` | 0 | cheat, developer | sky cube around the eye |
| `r_sky_size` | 0 | archive | largest sky face (0 = full; see 7) |
| `r_lightstyles`, `r_lightstyle_budget` | 1, 16384 | cheat / archive | see 4 |
| `r_preset` | medium | | see 10 |
| `lightmap_profile [runs]` | | developer command | full light style recomposite timing |
| `world_stats` | | command | logs the last frame's culling counters (11) |

## 13. Deviations and requests upstream

* **D1** `texture_update()` cannot be used from a PrePass stage (the core
  flushes before PrePass). The lightmap module keeps its own staging buffer.
  Request: flush texture updates after the PrePass stages too (or offer a
  "copy now" API for PrePass stages).
* **D2** `texture_load(TEX_CUBEMAP)` uploads the six images unrotated in
  engine order, which does not match hardware cube adjacency (seams with
  seamless filtering). The sky builds its own cube with the README recipe.
  Request: make the core's cube path use the README recipe so the scene's
  environment cube (loaded separately by the fx module) agrees with the sky.
* **D3** `r_dlights_max` defaults to 6 (medium preset) rather than 4; the
  shader supports 8 per batch.
* **D4** Liquids without lightmaps use an ambient term from the light grid
  rather than a constant.
* **D5** `default.cfg` sets `r_preset "auto"` and then the preset-controlled
  cvars individually (`r_dlights_max "4"`, `r_msaa "0"` ...), which overrides
  the preset; recommend removing those lines from `default.cfg`.

## 14. Known gaps (v1)

* Fog volumes are boxes (model bounds); no per-area fog switching; the sky is
  not fogged.
* `r_max_texture_size` and the other future preset rows are only applied if
  some module registers those cvars; `auto` = medium.
* MSAA / alpha-to-coverage only verified for pipeline creation (Xvfb has no
  multisampled default framebuffer); D3D11 compiled (MinGW syntax check) but
  not run.
* Dynamic lights do not light liquids; no 3D sky, no `env_cubemap` probes.
* The line-of-sight test of a dynamic light is per face, not per pixel: a
  face lit through a doorway is lit as a whole, and a floor that runs under
  a `func_detail` brush (a pillar, a crate) is one face on both sides of
  it. Brush entities take lights by their bounds, without the test.
* Light style timings above are llvmpipe numbers; the HD 520 numbers come
  from the hardware lab.
