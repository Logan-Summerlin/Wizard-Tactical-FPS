# Model and effects renderer (renderer v1, models + FX half)

Status: Phase 1, renderer v1. Owner area: `engine/render/{scene,model,sprite,particle,beam,trail,decal,glow,shadow,fx}*`,
`shaders/{model,sprite,shadow}.glsl`, `content/defs/fx.gdf`, `apps/modelview/`.
Companion of `docs/design/render-world.md` (BSP world, lightmaps, sky, fog, presets).
PROJECT_PLAN references: 6.6 (models), 6.7 (effects), 6.9 (viewmodel), 6.10 (shadows), 6.11 (presets and
readability), 5.6 (budgets), 9.14 (school colours), 10.3 / 15.5 (effect kits).

Everything here runs on the main thread, allocates only at init / load time, and draws through render stages
registered with the render core (`render_register_stage`). The CPU-only parts (definitions, pools, beams, decal
clipping, light picking, skinning reference) are unit tested without a GPU.

## 1. Frame integration

```
render_init(...);                    // render core (world agent / app)
render_scene_init();                 // this family: pipelines, pools, sprites.gdf + fx.gdf
world_init();                        // world renderer (render-world.md)
...
// map load
BspMap map; map.load(...); CollisionWorld cw; cw.build(...);
render_scene_set_map(&map, &cw);     // light grid, decal faces, glow/shadow traces
world_load(map);
...
// every frame
render_begin_frame();
render_set_view(view);               // RenderView from render_view_compute
fx_update(dt, view);                 // effects advance; records sprites/particles/beams/dlights
... game: render_add_model(), fx_spawn(), fx_set_origin(), glow_add() (env_glow), render_add_dlight() ...
render_end_frame();                  // stages draw in order
...
// map change
fx_stop_all(); render_scene_set_map(nullptr, nullptr); world_unload(); map.unload();
// shutdown
render_scene_shutdown(); render_shutdown();
```

`fx_update` may be called before or after the game's own `render_add_*` calls of the same frame; everything is
consumed when the stages run inside `render_end_frame`. Dynamic lights added by effects go through
`render_add_dlight` (lights.h, 32 per frame), so they light the world, models and decals' neighbours alike.

Without a map (menus, modelview) models use `kNeutralLightSample`, glows are never occluded, decals are not
placed and blob shadows fall on the plane z = model origin.

## 2. Render stages

| order | name            | content                                                                 |
|------:|-----------------|-------------------------------------------------------------------------|
| 300   | `props`         | `MODEL_PROP` instances, GPU instanced by (model, LOD, mirrored)          |
| 400   | `models`        | opaque characters, minions, other models                                |
| 450   | `shadows`       | planar projected shadows (stencil, one darkening per pixel)              |
| 650   | `fx_ground`     | decals and blob shadows (polygon offset, alpha, no depth write)          |
| 700   | `models_alpha`  | models with `alpha < 1`, back to front (max 64)                          |
| 800   | `effects`       | beams/alpha-tested sprites, alpha sprites/particles, additive, glows     |
| 900   | `viewmodel`     | `MODEL_VIEWMODEL` instances, viewmodel projection, compressed depth      |
| 910   | `fx_viewmodel`  | effects spawned with `FX_SPAWN_VIEWMODEL` (staff-tip flares, cast sparks) |
| 1420  | `scene_rspeeds` | `r_speeds >= 1`: this family's counters, bottom-right box                |

The `effects` stage sorts all quads of the frame with one 64-bit key: layer (beams, alpha, additive, glow), blend,
depth (alpha back to front; additive by texture), texture. Each sort run becomes one draw call from one stream
buffer (16384 quads; 8192 for the ground layer). Glows are drawn last without depth test, faded by occlusion.

## 3. Scene binding and settings (scene.h)

`render_scene_set_map(map, collision)` binds the BSP (light grid, faces for decals) and the collision world
(glow occlusion, shadow ground traces, decal placement). `render_scene_light_at(p)`,
`render_scene_trace(from, to)` and `render_scene_visible(from, to)` are the shared queries.

Settings follow the preset (`r_preset`, owned by the world renderer's presets module; unknown / `auto` = Medium)
unless the family's own cvar is set:

| cvar                 | default | meaning                                                                  |
|----------------------|---------|--------------------------------------------------------------------------|
| `r_model_lighting`   | -1      | -1 preset (Classic/Low per vertex, Medium per pixel, High per pixel + specular), 0/1/2 |
| `r_shadows`          | -1      | -1 preset (Classic/Low blob, Medium/High planar), 0 blob, 1 planar (matches the presets table) |
| `r_drawshadows`      | 1       | 0 disables character shadows                                             |
| `r_dlights_max`      | preset  | (presets module) dynamic lights per model 2/4/6/8; `r_model_dlights` (-1) is the fallback when absent |
| `r_particle_density` | -1      | cosmetic particle density: -1 preset (0.5 Classic/Low, 1 Medium/High), else 0..1; gameplay particles are never thinned |
| `r_decals`           | 1       | 0: no new decals, existing hidden                                         |
| `r_decal_time`       | -1      | decal lifetime seconds; -1 preset 15/15/30/60                             |
| `r_model_lod_scale`  | 1       | multiplies every model's LOD switch heights (2 = each LOD from twice the screen size); 1 on every preset |
| `r_model_lod_bias`   | 0       | LOD steps added after the choice, clamped (presets 1/1/0/0: Classic and Low never draw LOD 0, so no outline shell) |
| `r_character_light_floor` | 0.45 | least light of `MODEL_MIN_LIGHT` instances, a fraction of full light (0..1) |
| `r_character_rim`    | 1       | strength of the rim light (× `ModelInstance::rim_color`; 0 = off, ..2)   |
| `r_character_rim_exponent` | 2 | fresnel exponent of the rim (0.5..8); shrinks beyond 400 units (below) |
| `viewmodel_fov`      | 68      | horizontal viewmodel FOV (54..110, archived)                              |
| `r_drawmodels`       | 1       | cheat: draw models                                                        |
| `r_draweffects`      | 1       | cheat: draw sprites, particles, beams, trails, glows, decals              |

`render_scene_stats()` returns last frame's counters (models, draws, triangles, props, culled, sprites, particles
drawn/alive, beams, trails, decals, glows, effects, shadows, quads, batches, dlights).

## 4. Models (model.h)

### Cache and instances

`model_get(name)` loads `models/<name>.gmdl` (accepts `characters/blockout`, `models/...`, and `.gmdl/.gltf/.glb/.gqc`
suffixes), refcounted, 256 entries. Missing or corrupt files log once and yield a 16-unit placeholder cube.
Vertices are uploaded raw (20-byte quantised `gmdl::Vertex`, decoded in the vertex shader); indices are rebased
to 32 bit. Mesh materials `models/x` load `textures/models/x` (albedo, sRGB) and `textures/models/x_mp`
(multipurpose map, linear). The CPU geometry is released after upload; skeleton, clips, hit boxes and
attachments stay in `model_data(h)` for the game.

`render_add_model(ModelInstance)` queues one instance for the current frame (1024 instances, 256 skinned per frame).
The skin matrices (`compute_skin_matrices`, 3x4, up to 48 bones) are copied.

### Shading

* Multipurpose map (`_mp`): **R** specular mask (High only), **G** self-illumination (unlit, ×1.25), **B** team
  colour mask. Albedo is multiplied by `mix(1, team.rgb, B * team.a)` (×255/196 so the authored mid-grey
  tabard reaches the team colour). The engine names no team colour: the game passes `team_color`
  (SPELLSTRIKE: `game/client/cl_team_colors.h`, crimson (0.60, 0.08, 0.10) and sky blue (0.55, 0.78, 0.98),
  decision D-40).
* Readability (PREALPHA_PLAN §6; the game decides who gets it, props and the viewmodel have neither):
  * **Light floor** (`MODEL_MIN_LIGHT`): `light = max(light, r_character_light_floor)` per channel before the
    albedo multiply, so the lit colour never falls under floor × albedo (0.45: a character in an unlit corner
    still shows 45% of its paint). Dynamic lights and the light grid add on top as before.
  * **Rim light** (`ModelInstance::rim_color`, zero = none): `rim_color × r_character_rim × (1 − max(N·V, 0))^k`
    added after lighting, so silhouette edges glow in the colour the game passes (SPELLSTRIKE: blue-white
    (0.45, 0.62, 1.0) round the light Wardens, bright crimson (1.0, 0.22, 0.24) round the dark Covenant). k is
    `r_character_rim_exponent` up to 400 units from the eye, then k × 400 / distance but not under 1
    (`model_rim_exponent`), so the edge keeps a few pixels at 900 units instead of thinning to nothing. Per
    vertex in `*_vl` (the vertex shader computes the factor), per pixel in `*_pl`. Cost: one normalize, one
    dot, one `pow`, one multiply-add; no texture, no pass.
  * Self-illuminated texels (G = 1) take neither: `mix(lit + rim, base × 1.25, G)` keeps a glowing outline
    shell (the Covenant's crimson shell) at full brightness whatever the light, floor or rim.
  The uniforms: `model_fs_params.look` (rgb = rim colour × strength, a = floor) and `eye_pos.w` (the exponent)
  in the dynamic-light block.
* Light: one light-grid sample per instance (bounds centre, `light_origin` with `MODEL_LIGHT_ORIGIN`, the eye
  for the viewmodel): `ambient + directed * wrap(N.L)` with wrap = max((N.L + 0.5) / 1.5, 0), plus the N strongest
  dynamic lights (`model_pick_dlights`: attenuation at the closest point of the world bounds × luminance;
  `kDLightNoModels` skipped; the viewmodel only takes `kDLightViewmodel` lights or lights whose radius reaches
  the eye; a light counts only when `render_scene_visible` gives it a clear line to the closest point of the
  bounds or their centre, for the viewmodel to the eye, so a flash behind a wall lights no model on the near
  side). Per-vertex variant on Classic/Low, per-pixel on Medium/High, Blinn specular (mask R) on High.
  `MODEL_FULLBRIGHT` ignores lighting.
* Programs: `model_skin_vl/pl` (GPU skinning, 2 bones per vertex), `model_inst_vl/pl` (instanced props). Up to 8
  dynamic lights per draw.

### Culling, LOD, stages

Instances are frustum culled with their transformed bounds (`MODEL_NO_CULL` skips). LOD:
`model_select_lod(model, screen_fraction * 2^-lod_bias, r_model_lod_scale, r_model_lod_bias)` = the model's choice
(`.gqc` screen heights) for the fraction divided by the scale, plus the bias steps, clamped; `force_lod` overrides
and the viewmodel always draws LOD 0. Planar shadows project the next coarser LOD than the one drawn (a
character's LOD 0 carries the outline shell, which doubled the shadow's triangles; D-36). Opaque models draw
at 400, props at 300 (instanced, per-instance light grid sample, per-group dynamic lights), translucent models at
700, the viewmodel at 900. `MODEL_DEPTH_HACK` compresses depth into the near range; `MODEL_MIRROR` mirrors +Y and
flips the winding.

### Viewmodel

Flag `MODEL_VIEWMODEL`: drawn with `render_viewmodel_projection(view, viewmodel_fov)` (own FOV, depth compressed
into the nearest `kViewmodelDepthFraction` so it never clips into walls), lit at the eye. Place it at the eye with
`model_transform(view.origin, view.angles)` (plus bob/sway). `MODEL_MIRROR` gives left-handed viewmodels.
Effects that must leave the staff tip on screen (tracers, beams, projectiles) start at
`model_viewmodel_to_world(view, tip_world_point, viewmodel_fov)`: the main-view point with the same pixel and
view depth as the viewmodel-space point. Spawn first-person cast flares with `FX_SPAWN_VIEWMODEL`.

### Shadows (shadow.h)

* Blob (Classic/Low or `r_shadows 0`): a soft dark disc on the ground below the model (trace down 256 units, the
  ground must face up, `normal.z > 0.3`); alpha `0.5 * (1 - height / 256)`, radius from the bounds.
* Planar (Medium/High or `r_shadows 1`): the skinned mesh projected along the light-grid direction (raised to at
  least 30° above the plane) onto the ground plane found by the trace, premultiplied black at 0.5, stencil so
  overlapping triangles darken once. Props and the viewmodel cast no shadow; `MODEL_NO_SHADOW` opts out.

## 5. Sprites (sprite.h)

Definitions come from `sprites/sprites.gdf` (texture sheet, frames, columns, rows, frame_size, fps, loop, render
alpha|additive|alphatest|glow, orientation facing|axial, usage). One texel is one world unit at scale 1.
`sprite_add(SpriteDrawDesc)` draws one quad this frame: `scale`, `rotation`, `color` (rgb tint, a fade), `time` or
`frame`, `axis` for axial sprites, `min_pixels` (projected size floor at 720p, scaled with resolution) and flags
`SPRITE_NO_DEPTH`, `SPRITE_VIEWMODEL`, `SPRITE_RANDOM_FRAME`. Helpers: `sprite_frame_at`, `sprite_duration`,
`sprite_frame_uv` (half-texel inset). The batcher outputs premultiplied colour: additive sprites never darken.

## 6. Glows and flares (glow.h)

`glow_add(GlowDesc)` every frame the glow should show: additive, no depth test, drawn last. Occlusion: an eye→glow
trace through the bound collision world (stopping 4 units short); the visibility of each `id` (`glow_make_id`)
fades toward the trace result over 0.1 s. At most 128 traces per frame (round robin), 1024 cached ids, entries
dropped after 2 s unseen. Size: `screen_size` (constant pixels at 720p) or `size` world units with a `min_pixels`
floor (readability: a projectile core stays ≥ 2 px at 3000 units at 720p; the kits use 3–4 px).
`fade_distance` fades env_glow halos with distance. `GLOW_NO_OCCLUSION`, `GLOW_VIEWMODEL`. A glow is drawn
without a depth test, so one with `occlusion false` shows through walls: no effect of `fx.gdf` sets it (the
cast flares did until the playtest of 2026-12-17; a viewmodel-layer glow is never occluded either way).

Map `env_glow` and `env_sprite` entities are the game's job: read them from the entity list and call `glow_add`
and `sprite_add` each frame (the client: `game/client/cl_map_fx.cpp`; modelview: `apps/modelview/mv_scene.cpp`).

## 7. Particles (particle.h)

Pool of 4096 (PROJECT_PLAN 5.6), dense, swap-remove, no allocation after init. `particle_spawn(ParticleSpawn)`:
origin, velocity, life, size start/end, colour start/end (rgba), gravity (× 800 u/s²), drag (1/s), rotation and
spin, sprite and frame, kind `Sprite` or `Pixel` (Quake II style squares clamped to `pixel_min..pixel_max` pixels at
720p), flags `PARTICLE_GAMEPLAY` (may replace the cosmetic particle closest to death when full),
`PARTICLE_ANIMATE`, `PARTICLE_VIEWMODEL`, `PARTICLE_ADDITIVE`, `PARTICLE_ALPHA`, `PARTICLE_NEAR_FADE` (own effects fade
within ~80 units of the camera). A full pool drops cosmetic spawns (`particle_pool_stats().dropped`).
`fx_update` simulates the pool; games that spawn particles directly need nothing else.

## 8. Beams (beam.h)

`beam_add(BeamDesc)` per frame: a camera-facing ribbon from `start` to `end` with `segments` (≤ 64) jittered points.
Noise: displacement ≤ `noise` on each of two perpendicular axes, tapered towards the ends
(`min(1, 4 min(t, 1 - t))`), endpoints exact, re-randomised `noise_rate` times per second (20 Hz default) from
`beam_noise_seed(seed, time, rate)`. Up to 4 branches (forks of `branch_length` × the remaining length,
`branch_width` × width). Texture tiles every `tile_length` units and scrolls. `min_pixels` (default 2) keeps
distant bolts readable. Additive by default (`BEAM_ALPHA`), `BEAM_VIEWMODEL`.

## 9. Trails (trail.h)

`trail_create(TrailDesc, start)` → handle; `trail_set_head` every frame; `trail_release` on impact (the tail fades
and frees itself). Ring of ≤ 32 points added every `min_distance` units, points live `life` seconds, width /
colour interpolate head → tail. 128 trails. The fx system manages trails for `trail` components.

## 10. Decals (decal.h)

`decal_add(DecalDesc)`: Quake 3 style mark fragments. A projector box (half size across, `depth` along the normal,
rotation about the normal) gathers the world model's faces from the BSP leafs touching it, skips sky, liquid,
nodraw and alpha-tested faces and faces not facing the decal (dot ≤ 0.1), clips each triangle against the box's six
planes (Sutherland–Hodgman) and stores up to 96 vertices with planar UVs and per-vertex light sampled on the CPU from
the face's lightmap (all light-style layers, current style values) or the light grid. 256 decals, the oldest is
reused; lifetime from `r_decal_time` / preset, then `fade_time`. Drawn at 650 with polygon offset and a 0.25 unit
lift. `render_scene_set_map` clears them.

## 11. Effect system (fx.h, fx_defs.h)

### API

```
FxId id = fx_find("explosion_fire");            // at load; kFxNone when unknown
FxSpawnParams p; p.origin = hit; p.normal = n;   // + direction, end/has_end, velocity, scale, tint, alpha,
                                                 //   owner_key, flags, seed
FxHandle h = fx_spawn(id, p);                     // or fx_spawn("name", p)
fx_set_origin(h, pos);                            // attached effects (projectiles)
fx_set_motion(h, pos, dir, vel);                  // + travel direction / velocity
fx_set_endpoints(h, start, end);                  // beams
fx_stop(h, /*immediate*/ false);                  // emitters stop, lights fade, trails detach
fx_alive(h); fx_stop_all(); fx_active_count();
fx_update(dt, view);                              // once per frame
FxSoundEvent ev[16]; u32 n = fx_drain_sound_events(ev, 16);   // game plays them (sounds.gdf names)
f32 shake = fx_shake_at(eye);                    // game turns it into a view offset
```

Spawn flags: `FX_SPAWN_VIEWMODEL` (sprites, glows, particles, beams in the viewmodel layer; dlights get
`kDLightViewmodel`), `FX_SPAWN_OWNER` (particles fade near the camera: the local player's own effects),
`FX_SPAWN_NO_DECAL`, `FX_SPAWN_NO_SOUND`, `FX_SPAWN_NO_DLIGHT`.

Pool: 512 instances. When full, the oldest cosmetic effect is replaced; an effect is never evicted while it is
`gameplay`, so a spawn into a pool full of gameplay effects fails (invalid handle).

Lifecycle: a component starts after `delay`, is active for `duration` (0 = automatic, see below) and fades over
`fade_out`. One-shot effects free themselves when every component is done; persistent effects (any looping
sprite, glow, beam, trail, dlight without duration, or emitter with `rate`) live until `fx_stop` or
`max_lifetime` (default 30 s). A stopped effect's trails are released and fade on their own.

Typical game use:

| event | call |
|-------|------|
| cast (third person) | `fx_spawn(cast_fx, {origin = staff tip, direction = aim})` |
| cast (first person) | same with `FX_SPAWN_VIEWMODEL`, origin = staff tip in viewmodel space |
| projectile | `h = fx_spawn(projectile trail fx, ...)` at launch; `fx_set_motion` every frame; `fx_stop(h, false)` on impact |
| hitscan tracer / bolt | `fx_spawn(tracer beam, {origin = model_viewmodel_to_world(tip) or muzzle, end = hit, has_end = true})` |
| impact | `fx_spawn(impact_fx, {origin = hit, normal = plane normal, direction = shot dir})` (decal/scorch come from the effect) |
| surface impact | `surfaces.gdf impact_fx` names (`impact_stone`, ...) |

### fx.gdf format

```
effect <name> {
    gameplay     true|false     // gameplay effect: never thinned by r_particle_density, never evicted
    placeholder  true|false     // informational
    max_lifetime <seconds>      // persistent effects only (default 30)
    <component> { <key> <values> ... }
    sound "<sounds.gdf name>"   // shorthand for sound { name "..." }
}
```

Components: `sprite glow particles beam trail decal dlight shake sound` (at most 16 per effect, 2048 in total,
256 effects). Later definitions of a name replace earlier ones. GDF single-line blocks hold one identifier-like
value per statement (`glow { sprite flare_cast  size 26 }`).

Common keys (all components):

| key | default | meaning |
|-----|---------|---------|
| `delay` | 0 | seconds before the component starts |
| `duration` | 0 | active seconds; 0 = automatic: flipbook length for non-looping sprites, 0.3 s for shakes, instant for decals/sounds/particle bursts, until `fx_stop` for looping sprites, glows, emitters (`rate`), beams, trails, dlights |
| `fade_out` | 0 | seconds of fade after the active phase / `fx_stop` |
| `offset x y z` | 0 0 0 | world-axis offset |
| `normal_offset` | 0 | along the spawn normal |
| `direction_offset` | 0 | along the spawn direction |
| `sprite <name>` | — | sprites.gdf name (required for sprite, particles (unless `pixel`), decal; optional elsewhere) |
| `color r g b` / `color_end r g b` | 1 1 1 / = color | linear colour over the component's life |
| `alpha a [end]` / `alpha_end` | 1 / = alpha | opacity over life |
| `tint true|false` | true | multiply by `FxSpawnParams::tint` |
| `scale_with_spawn` | true | multiply sizes by `FxSpawnParams::scale` (dlight radius by its square root) |
| `blend sprite|additive|alpha` | sprite | override the sprite's render mode |
| `cosmetic true` | false | opt this component out of the effect's gameplay flag (extra sparks) |
| `pulse <hz> [amount]` | 0 0.5 | brightness pulse (sprite, glow, dlight) |

Per component:

* `sprite`: `scale s [end]` (1), `rotation` deg (0), `random_rotation` (false), `min_pixels` (0), `axial` (false:
  axial along the spawn direction).
* `glow`: `size` world units (32), `min_pixels` px@720p (0 = the 2 px readability floor), `screen_size` px@720p
  (0), `fade_distance` (0), `occlusion` (true), `random_rotation`.
* `particles`: `count` burst (0, ≤ 1024), `rate` per second (0, ≤ 4096), `shape point|sphere|box|cone|ring`
  (point: the origin; sphere: in a ball of `radius`; box: in world-axis `extents`; cone: on a disc of `radius`
  across the axis; ring: on the circle of `radius` across the axis, the edge of an area), `radius` (0),
  `extents x y z` (box), `cone_angle` half angle deg (30), `axis normal|direction|back|up|random|outward` (normal;
  outward: from the component origin to the particle's start point, so a ring spreads across the spawn normal), `speed min max` (0 0), `life min max` (0.5 1), `size start [end]` (4, end = start), `gravity` (0, × 800),
  `drag` (0), `spin min max` deg/s, `random_frame`, `animate`, `pixel` + `pixel_size min max` (1 3),
  `inherit_velocity` fraction (0), `along_path` (emit along the moved path: projectile trails).
  Cosmetic counts and rates are multiplied by `render_scene_particle_density()`.
* `beam`: `width` (8), `segments` (12, ≤ 64), `noise` (6), `noise_rate` Hz (20), `scroll` repeats/s (0),
  `tile_length` (128), `branches` (0, ≤ 4), `branch_length` (0.4), `min_pixels` (0 = 2 px). Uses `end` when the spawn
  params have `has_end` (else the beam runs 512 units along the direction).
* `trail`: `width head [tail]` (8 0), `life` point life (0.4), `min_distance` (12), `max_points` (32),
  `min_pixels` (0 = 1.5 px), `blend`.
* `decal`: `size` half width (32), `depth` (= size), `lifetime` (preset), `random_rotation`, `fade_out`.
* `dlight`: `color`, `radius start [end]` (required), `intensity` (1), `flicker` 0..1, `flags [ viewmodel no_world
  no_models ]`.
* `shake`: `amplitude`, `radius` (512), `frequency` (20), `duration` (0.3).
* `sound`: `name "<sound>"`, `delay`. Sounds are hints (`fx_drain_sound_events`); the fx system plays nothing.

### Kits in content/defs/fx.gdf

Fully authored (Phase 1 slice): `fire_cast`, `fireball` (projectile: core flipbook 3 px floor, 4 px glow floor,
ember trail, ember emitter along the path, flickering orange light), `ember`, `explosion_fire` (two flipbooks,
glow, sparks, pixel sparks, smoke, scorch decal, 380→260 unit light, shake), `scorch`, `storm_cast`, `storm_bolt`
(gameplay beam ≥ 2 px with a fork, cosmetic white core, 20 Hz), `bolt_impact`. Placeholders built from the
existing sprites cover every other name used by items.gdf and surfaces.gdf: `hex_cast arcane_cast hex_bolt
arcane_bolt chain_lightning void_trail void_impact frost_impact censer_flames gale_blast pixel impact_generic
impact_stone impact_wood impact_metal impact_dirt impact_plaster impact_glass impact_water dust_land
footstep_dust spawn_flash`. School colours follow 9.14 (fire orange-red, storm blue-white, arcane violet, frost
cyan-white); team colours never appear in effects.

Arsenal v2 (arsenal-v2.md 3; still placeholders built from the existing sprites, readable first):

| Effect | Spell | Look |
|---|---|---|
| `censer_stream` | Hellfire Stream (channel) | additive jet of flame tongues from 56 units ahead of the focus, widening with the 9° cone and dying at 420 (speed × life); embers; a light walking 160 units along the jet. The caster's own is drawn at 0.18 opacity ([client.md](client.md) 4.3) |
| `fire_pool` | Flame Carpet, Dragonfire Flask | ring of tall flames on a glowing band at the field's edge, lower flames inside, a scorch decal, a flickering light |
| `rime_field`, `rime_burst` | Rime Rune | frost mist, a pale glow band and crystals along the edge, thin mist inside; the burst is a wave of frost rolling out to 180 |
| `sanctuary_field`, `sanctuary_bloom` | Sanctuary Rune | a fence of rising gold sparks and a soft gold band at the edge, motes inside, a pulsing warm light; the bloom spreads a gold ring to 150 |
| `glyph_thrown`, `glyph_armed`, `glyph_blast` | Snare Glyph (and the Rime Rune in flight) | frost-blue spark with a trail; armed: a faint ring of sparks (radius 16) and a slow pulsing glow; going off: a frost wave out to the 150 blast radius, flash, shake |
| `arc_beam` | Arc Lightning | blue-white beam with a white core in a faint violet halo |
| `ball_lightning` | Ball Lightning | crackling orb, sparks, and a halo of soft violet-blue glows at its 150 aura radius (the zaps are `storm_bolt` tracers) |
| `prism_bolt`, `prism_impact` | Prism Bolt | violet-white spark with a thin violet streak; violet burst at each bounce (half size) |
| `arcane_orb` | Arcane Orb | violet orb with a violet streak and motes (bounces: `void_impact`, half size) |
| `gale_blast` | Gale Blast, Wind Leap | pale green puffs and wind streaks along the aim, and a ring of air bursting across the aim (aimed at the floor for a leap, round the caster's feet) |
| `wall_rise_dust` | Ice Wall, Stone Bulwark (cast impact_fx) | a low puff of dust at the centre of the base |
| `ice_wall_rise`, `ice_wall_break`, `stone_wall_rise`, `stone_wall_break` | Ice Wall, Stone Bulwark | spawned by the client at four points along the wall's base ([client.md](client.md) 9): ice crystals and frost mist thrown up while it rises, shards and mist when it goes down; dust and grit, then chunks and a dust cloud |

Field effects (`fire_pool`, `rime_field`, `sanctuary_field`, `fog_cloud`) are drawn at scale = field radius / 100,
so they are authored for a field of radius 100 (`fog_cloud` keeps its size: `scale_with_spawn false`). The Cinder
Bomb, the chain arcs of Thunderclap, Lightning Bolt and Arc Lightning and the Ball Lightning's zaps use the authored
`fireball`, `explosion_fire` and `storm_bolt` unchanged.

## 12. Shaders

* `shaders/model.glsl`: `model_skin_vl`, `model_skin_pl`, `model_inst_vl`, `model_inst_pl` (oct-normal decode,
  quantised positions/UVs, 48 × 3x4 bone palette, wrapped Lambert, ≤ 8 dlights, team mask, self-illumination,
  specular on High).
* `shaders/sprite.glsl`: `sprite` (premultiplied output; additive alpha 0; alpha-test variant via uniform).
* `shaders/shadow.glsl`: `shadow` (skinned planar projection).

Generated headers live in `engine/render/shaders_gen/` (`python3 tools/gen_shaders.py`).

## 13. Budgets

| pool | size |
|------|------|
| model cache | 256 models |
| model instances / skinned per frame | 1024 / 256 |
| sprites per frame | 2048 |
| effect quads per frame | 16384 (+ 8192 ground) |
| particles | 4096 |
| beams per frame | 128 (64 segments, 4 branches) |
| trails | 128 × 32 points |
| decals | 256 × 96 vertices |
| glows per frame / cache / traces | 512 / 1024 / 128 |
| shadows per frame | 128 |
| effect instances / definitions / components | 512 / 256 / 2048 |
| dynamic lights per frame (lights.h) / per model | 32 / 8 |

## 14. modelview (apps/modelview)

Developer viewer: `modelview [-map <name>] [-bench N] [+commands]`. Camera WASD/Space/C, mouse look with
MOUSE2, `F` fireball, `G` storm bolt, `` ` `` console.

Commands: `mv_model <name> [count]`, `mv_anim <clip|index|bind> [all]`, `mv_time <t>`, `mv_play`,
`mv_team crimson|sky|none|<r g b> [all|last]` (`ember` / `azure` are the old names of the same two colours, kept
for `tools/content_gen/preview.py` and smoke.py; modelview links no game code, so it repeats the game's two
values), `mv_rim none|<r g b> [all|last]` (the game's character look: that rim colour and the light floor; `0 0 0`
is the floor alone), `mv_lod <n|-1> [all|last]`, `mv_fx <effect> [scale]`,
`mv_fx_loop <effect> <interval>`, `mv_beam [effect]`, `mv_viewmodel <name|none> [clip] [left]`,
`mv_vm_anim <clip> [t]`, `mv_fireball`, `mv_storm`, `mv_dlight [r g b radius]`, `mv_props`, `mv_clear`,
`mv_stress`, `mv_debug`, `setpos x y z`, `setang p y r`, `getpos`, `quit`. Cvars: `mv_speed`, `mv_hud`, `mv_grid`,
`mv_mouselook`, `mv_fov`, `mv_fixed_dt` (fixed frame time for reproducible screenshots).

`-bench N` builds the stress scene (32 skinned characters, 20 looping storm bolts, ~4000 particles), renders 30
warm-up frames then N frames and prints the average and 99th percentile frame time and the scene counters.
`+mv_clear` and `+mv_model ...` on the same command line measure a scene of your own instead (D-36 below).

### Cost of the characters (D-36)

Ten roster characters (`mv_model` × 10, `mv_anim run all`, one per roster model, ~520 units from the camera),
`modelview -bench 300` at 1280x720, median of 3 runs. **Informational: llvmpipe on the shared 4-core dev VM**
(software rasterisation, so triangles cost CPU time; other agents were building at the same time); the gate is
the hardware lab ([hardware-lab.md](hardware-lab.md)). The roster as measured predates the repaint: 8,502
triangles per character at LOD 0 with the shell, 1,931 at LOD 1, 750 at LOD 2 (limits now 13,000 / 2,500 / 950).

| Scene (Medium unless noted) | model tris | frame tris (with shadows) | draw calls | avg ms | p99 ms |
|---|---:|---:|---:|---:|---:|
| empty grid | 0 | 696 | 2 | 4.5 | 16.1 |
| 10 × LOD 0 + shell | 85,022 | 105,027 | 22 | 39.9 | 82.6 |
| 10 × LOD 1 | 19,305 | 27,507 | 22 | 22.1 | 28.6 |
| 10 × LOD 2 | 7,502 | 15,704 | 22 | 16.6 | 30.1 |
| 10 × LOD 0 + shell, Low (blob shadows) | 85,022 | 85,742 | 13 | 31.8 | 47.7 |
| 10 × LOD 1, Low | 19,305 | 20,025 | 13 | 13.4 | 32.7 |
| 10 × automatic LOD, Low (LOD 2: the bias) | 7,502 | 8,222 | 13 | 7.1 | 10.8 |

One draw call per character (one mesh per LOD) plus one per planar shadow. Before the shadow change the planar
shadows of ten LOD 0 characters cost another 85,000 triangles (the shell included); they now cost 20,000. CPU:
animation sampling and skin matrices of ten characters stay under the run-to-run noise of the VM (< 0.1 ms per
frame; `client.characters` in the client benchmark's `cpu_ms_avg`: 0.06 ms with ten bots on ashford_keep), the
opaque model stage (`render.models`: culling, LOD, light picking, uniforms, submission) 0.9 ms. No per-frame
allocation (`heap_allocs_per_frame` 0).

Decided: the outline shell stays on LOD 0 only; Classic and Low never draw LOD 0 (`r_model_lod_bias 1`), so a
character costs at most 2,500 triangles there; Medium and High use the generator's thresholds unchanged
(`r_model_lod_scale 1`). Recommended thresholds for the generator (`.gqc` `lod <i> "<mesh>" <screen height>`): LOD 1
below **0.20** of the screen height (about 340 units for a 76-unit character at 90° horizontal FOV, 16:9), LOD 2
below **0.07** (about 970 units), instead of 0.14 / 0.05 (480 / 1,350 units): the 13,000-triangle LOD 0 then only
draws where a character is over 140 pixels tall at 720p, and the 2,500-triangle LOD 1 where it is over 50.

## 15. Tests

`tests/client/render/fx_defs_test.cpp` (sprites.gdf / fx.gdf parse cleanly, every items.gdf / surfaces.gdf
effect and sprite name resolves, frame selection, parser rules), `fx_primitives_test.cpp` (particle pool, beam
noise, decal clipping, glow readability and fades, shadow helpers), `fx_system_test.cpp` (effect lifecycles,
attachment, stop, sounds, lights, shakes, pool priorities, density, zero allocations), `model_test.cpp` (LOD with the scale and the steps, the rim exponent over distance, the presets' LOD and sky rows,
light picking, skinning reference vs engine/anim, viewmodel mapping, light grid through the scene binding,
quality cvars). None needs a GPU.

## 16. Limitations (v1)

* Models are frustum culled only (no PVS test); fog is not applied to models and effects; no environment
  cubemap reflections (High has a specular highlight only); no soft particles.
* Decals stick to the world model only (not brush entities), are lit from the lightmaps on the CPU at placement
  (later light-style changes and dynamic lights do not relight them).
* Particles do not collide.
* Planar shadows can overhang ledges (no stencil clip to the receiving surface); props cast no shadows.
* At most 128 prop groups (model × LOD × mirrored) per frame are instanced; further groups are skipped.
