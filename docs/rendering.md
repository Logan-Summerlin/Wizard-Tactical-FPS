# Rendering

A forward renderer on sokol_gfx: OpenGL 4.1 core everywhere, Direct3D 11 (feature level 11_0) on Windows, chosen at
build time. It draws brush maps with baked lightmaps, skinned models and sprite effects at 60 FPS on integrated
graphics.

| Part | Code |
|---|---|
| Frame, stages, statistics; backends | `engine/render/render.h`, `render_backend_gl.cpp`, `render_backend_d3d11.cpp` |
| World: visibility, lightmaps, materials, sky, fog | `world.h`, `world_vis.h`, `lightmap.h`, `material.h`, `sky.h`, `fog.h` |
| Models, shadows | `model.h`, `shadow.h` |
| Effects: particles, beams, trails, decals, glows, `fx.gdf` | `fx.h`, `fx_defs.h` and one header per kind |
| 2D, fonts, console overlay, debug lines | `draw2d.h`, `font.h`, `console_draw.h`, `debug_draw.h` |
| Quality presets | `presets.cpp` |
| Shaders | `shaders/*.glsl` |

## 1. The frame

Modules register callbacks in numbered **stages** (`kRenderStage…` in `render.h`). `render_end_frame` flushes texture
updates, runs the PrePass stages (uploads, offscreen passes), then one swapchain pass with the Main stages in order:
world, brush entities, props, models, sky, alpha-tested, translucent, effects, viewmodel, screen effects, HUD, menu,
console. Then it takes a requested screenshot and presents.

* Everything renders in gamma space: a shader that writes final colours ends with `grim_apply_gamma`.
* `texture_update` may be called while the frame is recorded, not from a stage: its copies have already run by then.
* Texture views may change after a hot reload; fetch them when building bindings, do not cache them.
* Missing textures draw a checkerboard and log once; `TEX_OPTIONAL` marks those that may be absent.
* Drivers without block compression get textures decoded on the CPU (`r_force_bc_decode 1` tests that path).

## 2. Shaders

`shaders/<name>.glsl` is sokol-shdc's annotated GLSL. CMake compiles each file to `<build>/gen/shaders/<name>.glsl.h`
for both backends with the pinned `sokol-shdc` in `tools/bin`; nothing generated is committed. Adding a file needs no
CMake edit; files starting with `_` are include-only.

* Uniform blocks are std140: use `vec4`, `mat4` and arrays of them.
* Include a generated header in exactly one `.cpp`, after `sokol_gfx.h`.
* Keep the set small. A variant is a second `@program`, not a run-time branch in a hot loop.
* Stay inside what both GL 4.1 and D3D11 feature level 11_0 can do.

## 3. World

`WorldVis` walks the BSP from the camera, keeps the faces that are potentially visible, in the frustum and front-facing,
and batches them by material and lightmap page. Nothing allocates per frame.

* **Lightmaps** are baked by the map compiler. A luxel byte of 128 is full light, so there is room for 2× overbright.
  Faces with animated light styles live on separate pages that are recomposited at 10 Hz, at most `r_lightstyle_budget`
  luxels a frame.
* **Lightmap uploads** go through a queue (`lightmap_queue.h`): only the rectangles of changed faces are uploaded, those
  on the screen first, and a budget per frame bounds the rest.
* **Dynamic lights** (at most 8 per batch, `r_dlights_max`) are tested for a clear line per face, not per pixel: a face
  reached in part is lit as a whole. The answer for a light that stands still is remembered until something solid moves
  (`light_reach_cache.h`).
* **Materials** come from `defs/materials.gdf`, else from the texture's name prefix ([content.md](content.md)).
* **Fog**: linear for the map, plus up to four fog planes and four fog volumes.
* `r_novis`, `r_lockpvs`, `r_fullbright`, `r_lightmap` and `world_stats` show what the renderer does.

## 4. Models and characters

* Models with an ink shell are drawn like cels of an anime (`model_skin_cel` in `shaders/model.glsl`): one flat light
  tone, one flat shadow with a hard edge, a hard rim and a hard glint on metal. The shell is the surface turned inside
  out and widened in screen space, so the line is about two pixels wide at any distance and never thicker than 0.4 u.
  World textures and lightmaps stay painted and soft: the characters stand out from them as cels do from a background.
* Lit by one light-grid sample per instance plus the strongest dynamic lights. LOD 0 to 2 by screen height;
  `r_model_lod_bias` and `r_model_lod_scale` shift the choice. A model in a part of the map that cannot be seen is not
  drawn, nor is its shadow.
* Indices are 16 bits, so a level of detail has at most 65,535 vertices; `modelc` refuses more.
* What a map can show (its characters, items, minions and dummies) is loaded with it, so no first shot waits for a file.
* The multipurpose map `<name>_mp` holds, by channel: **R** specular (cel: the glint), **G** self-illumination, **B**
  the team-colour mask, **A** cel only: how early the shadow falls (0.5 neutral; darker in folds and under a fringe).
* **Readability rules.** Every character gets a light floor (`r_character_light_floor` 0.45) and a rim light in the
  team's outline colour, so nobody hides in shadow. LOD 0 and 1 carry the ink. The game passes the colours; the engine
  knows no teams.
* The viewmodel has its own field of view and a compressed depth range, so it never clips into walls. Effects that must
  leave its tip start at `model_viewmodel_to_world`.
* Shadows: a soft disc on Classic and Low, the projected mesh on Medium and High. A shadow gives nobody away: it falls
  on one plane, ends at the first wall, and shortens so that it never leaves the room of its owner.

## 5. Effects

`content/defs/fx.gdf` composes an effect from components: `sprite glow particles beam trail decal dlight shake sound`.
The header comment of the file and `engine/render/fx_defs.h` list the keys.

* `gameplay true` marks an effect that carries information (a stream, a fog cloud, a trap): it is never thinned by
  `r_particle_density` and never evicted when the pool is full. Set it for anything a player must see.
* Effects of area fields are authored for a radius of 100 and scaled to the field; they show the real edge.
* A spell's effect uses its school's colour (fire orange, storm blue-white, arcane violet, frost cyan, death green),
  never a team colour.
* Look at an effect with `modelview +mv_fx <effect>`, or in the game with `give <item>`.

## 6. Presets

`r_preset classic|low|medium|high` sets a table of cvars (`presets.cpp`); single cvars can be changed afterwards.
Classic aims at the look of 1998 (nearest filtering, chunky luxels, palette), Low at the weakest machines; both skip LOD
0. Medium, which a first start sets, multisamples 4 times and filters 8 times anisotropically: ink lines and floors seen
at a shallow angle need both. A new quality option gets a row in that table; a row
that names no cvar is an error in the log. `r_max_texture_size` (Classic and Low) leaves out the largest mip levels of
world textures when they are loaded.

## 7. The look

The reference is hand-drawn Japanese fantasy animation: figures and weapons as cels with ink lines, in front of painted
backgrounds; soft baked light with coloured bounce, flickering torches, coloured light from spells, additive explosions,
chunky architecture that reads at a glance. No bloom, no depth of field, no post-processing haze.

* Readability beats beauty. Walls and floors are mid-tone and calm at player height; the brightest and darkest values
  belong to characters. Wardens are light (white, gold, pale blue), the Covenant dark (black, navy, crimson): told apart
  by value first, by hue second.
* Strong colour and glow sit above head height or on floors. Nothing decorative stands where people aim.
* Site A is lit warm, site B cool.

## 8. Checking a change

`modelview` shows models, clips and effects without the game: `mv_model <name>`, `mv_anim <clip>`, `mv_team crimson`,
`mv_viewmodel <name>`, `mv_fx <effect>`, `mv_lod <n>`. `r_speeds 1` shows frame time, draws, triangles and memory;
`r_speeds 2` adds the GPU's time per group of stages, where the driver has timer queries. `benchmark_world` writes the
average as `gpu_ms_avg`. Run `python3 tools/dev.py test-render` before pushing ([testing.md](testing.md)). Frame times
from CI or a VM say nothing about real GPUs.
