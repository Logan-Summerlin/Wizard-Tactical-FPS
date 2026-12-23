# Rendering look: the reference board

| | |
|---|---|
| **Status** | Phase 0 paper design, v1 (2026-12-14). Reviewed at every milestone |
| **Owners** | Rendering engineer and art lead (joint sign-off); VFX/technical artist for effects |
| **Inputs** | [PROJECT_PLAN §6](../PROJECT_PLAN.md#6-rendering-the-late-90s-look) (traits, feature ceiling, presets, integrity), §14.3 (fair lighting), §15 (art specs) |
| **Related** | [formats.md](formats.md) (lightmaps, textures), [hardware-lab.md](hardware-lab.md) (performance), ADR-0004, ADR-0005 |

This is the reference board in words. It describes each visual trait the
renderer and the art must produce, how a reviewer judges it, what to do and
avoid, and the canonical screenshots taken at every milestone. It contains no
third-party images: the team builds its own reference shots from the
screenshot checklist (section 5) and compares builds against them.

## 1. The look in one paragraph

Hard-edged brush architecture with low-resolution, crisp, slightly posterised
textures, lit by soft, blotchy, coloured baked light that glows a little too
bright near fire. Torches flicker; spells throw saturated coloured light that
sweeps across walls and over the caster. Effects are additive flipbooks,
jagged beams and square pixel sparks: chunky and bright, never dense or
smoky. Characters are low-poly and take on the colour of the light around
them. Nothing is blurred, tone-mapped or filtered after the fact. Magic is the
most saturated thing on screen; the world stays muted.

**The ceiling test** (§6.2): any new rendering feature must be something a
high-end 2001 PC engine could plausibly have done. If the answer is "no" or
"only with a lot of explaining", the feature is out.

## 2. Traits and how to judge them

Each trait lists what it should look like, how Grimoire produces it, how a
reviewer checks it, and the usual ways it goes wrong. Debug cvars marked
*(new)* are requested from the renderer.

### 2.1 Soft, blotchy baked lighting with coloured bounce

* **Looks like:** soft shadow edges, visible luxel blotches on large flat
  surfaces, coloured bounce (a red banner tints the stone below it), slightly
  overbright highlights near torches and spell lights.
* **Made by:** radiosity lightmaps at 16 u per luxel (8 for hero areas, 32 for
  big exteriors), bilinear filtered, 2–4 bounces and "dirt" ambient occlusion;
  stored with overbright headroom (the `.gbsp` stores 128 as 1.0, about 2×
  overbright; the GPU page encoding is the renderer's choice, PROJECT_PLAN §6.4
  proposes RGBM).
* **Judge:** `r_lightmap_only 1` *(new)* shows lighting alone: shadows must be
  soft but present, bounce visibly coloured. `r_lightmap_filter 0` must show
  square luxels about 16 u wide. No area in the playable space may fall below
  the 12% ambient floor (§14.3, checked by `grimc`).
* **Fails when:** shadows are pin-sharp (luxels too small or no supersampling),
  lighting is flat (no bounce), seams leak light under walls, or highlights
  clip to flat white over large areas.

### 2.2 Low texel density, crisp textures, limited palettes

* **Looks like:** textures that are visibly low resolution up close but crisp,
  with hand-tuned contrast and a limited, coherent palette per map.
* **Made by:** 64²–256² textures (512² only for rare hero surfaces) at about
  1 texel per unit; `texc` downsamples from 2–4× sources and quantises each
  texture to 256 colours (optionally a shared per-map palette) before BC1/BC3.
* **Judge:** `r_texel_density 1` *(new)* tints surfaces by texels per unit
  (target 0.8–1.2, warn below 0.5 or above 2). At 1280×720 Low, a wall 256 u
  away must read as a clear pattern, not mush. Banding in gradients is fine;
  noise and blur are not.
* **Fails when:** textures are 1k+ (modern density), photo-noisy, have baked
  lighting in the albedo, or are blurred by over-aggressive mip filtering.

### 2.3 Flickering torches and pulsing lights

* **Looks like:** torch-lit walls that breathe and flicker; magical lanterns
  that pulse slowly.
* **Made by:** light styles (`a`–`z` brightness strings at 10 Hz, up to 4 per
  surface) recomposited into the dynamic lightmap pages.
* **Judge:** flicker must be visible but subtle near sightlines (§14.3); the
  dynamic page update must stay under 0.2 ms (`r_speeds`).
* **Fails when:** strobing (contrast too high), everything flickers (style
  overuse), or a flicker masks a player at a choke.

### 2.4 Coloured dynamic light from spells

* **Looks like:** a fireball sweeping orange light along a corridor and over
  its caster; a lightning bolt flashing blue-white; violet arcane glows.
* **Made by:** per-pixel point lights (radius, colour, decay) assigned to BSP
  leaves; at most 4 (Low) to 8 (High) per surface, no shadows.
* **Judge:** fire a Fireball down the gray-box corridor: walls, floor and the
  caster light up orange. Colours follow the school palette (§9.14).
* **Fails when:** lights pop when the per-surface limit is hit (prioritise by
  intensity at the surface), lights bleed through walls into other rooms
  (leaf assignment), or several lights blow out to white.

### 2.5 Additive sprite explosions, glows and lens flares

* **Looks like:** bright flipbook explosions, constant-size glows on lanterns
  that fade when occluded, small lens flares on the brightest lights.
* **Made by:** flipbook sprites (8–16 frames, 64²–128²) with alpha, additive,
  alpha-test and glow modes; glow occlusion by a CPU BSP trace.
* **Judge:** glows fade over about 0.1 s when a pillar passes in front, never
  pop; explosions read in under 250 ms at 720p (pillar 4).
* **Fails when:** glows draw through walls, explosions are smoky and long,
  or sprites sort visibly wrong (alpha sprites need coarse sorting).

### 2.6 Jagged electric beams

* **Looks like:** lightning that is segmented and jittery, re-randomised many
  times a second, with branches for Chain Lightning.
* **Made by:** segmented ribbons with per-segment noise displacement,
  re-randomised at 20 Hz.
* **Judge:** a Stormcaller tracer has about 12 visible segments and visibly
  re-jitters; Chain Lightning arcs to its second target.
* **Fails when:** beams are smooth curves or static textures.

### 2.7 Small, square, coloured particle trails

* **Looks like:** sparks and embers as small square pixels in a few palette
  colours, plus larger sprite particles for smoke-like puffs.
* **Made by:** "pixel" particles (screen-size-clamped quads) and sprite
  particles from a 4,096 pool.
* **Judge:** pixel particles stay 1–3 px squares at any distance; trails behind
  Arcane Darts and Frostshards are readable.
* **Fails when:** particles become soft round blobs or a dense cloud.

### 2.8 Hard-edged, chunky architecture

* **Looks like:** walls, arches and pillars built from convex brushes, faceted
  rather than smooth, with visible structure.
* **Made by:** brush (CSG) geometry, about 1 texel per unit, ≤ 40k visible
  world triangles.
* **Judge:** `r_speeds` visible world triangles stay under 40k typical, 60k
  worst case; arches have 8–16 sides, not 64.
* **Fails when:** imported high-poly meshes replace brushwork, or smooth
  normals blur the facets.

### 2.9 Low-poly characters lit by the world

* **Looks like:** characters that darken in shadow and take on the colour of a
  torch-lit corridor, with a soft, slightly flat shading.
* **Made by:** the light grid (ambient plus directed light per 64 × 64 × 128 cell)
  with wrapped Lambert shading, plus dynamic lights.
* **Judge:** walk a character from a blue-lit room into an orange-lit one: the
  tint changes smoothly; no character is ever pitch black or uniformly bright.
* **Fails when:** characters are lit by a fixed light (they glow in shadows), or
  the light grid is too coarse and pops between cells.

### 2.10 Fine detail on nearby surfaces

* **Made by:** detail textures (BC4 greyscale, multiplied ×2, Medium and up).
* **Judge:** toggling `r_detail` must not change average brightness: a detail
  texture must average mid-grey (128) so ×2 is neutral.
* **Fails when:** detail textures darken or brighten the world, or tile visibly
  at mid distance.

### 2.11 Shiny armour reflecting the environment

* **Made by:** baked environment cubemaps (`env_cubemap`) masked per pixel by
  the multipurpose map's red channel (High preset).
* **Judge:** only metal reflects; reflections are subtle and match the
  surrounding colours.
* **Fails when:** whole characters look chrome, or the reflection comes from
  the wrong room.

### 2.12 Team-coloured armour

* **Made by:** the change-colour mask (multipurpose blue channel) tinted
  crimson (Covenant, 0.60 0.08 0.10) or sky blue (Wardens, 0.55 0.78 0.98)
  (decision D-40; one definition: `game/client/cl_team_colors.h`), with a
  colourblind override. The teams also differ in brightness: the Covenant is
  painted dark, the Wardens light. Every character gets a light floor (45%)
  and a rim light in its team's outline colour
  ([render-models-fx.md](render-models-fx.md) §4), so a dark character in a
  dim corner and a light one against a bright wall both read.
* **Judge:** at 720p Low and 2,000 u, a reviewer names the team of a running
  character in under 250 ms in every lighting condition of the map.
* **Fails when:** team colour competes with school colours on effects. Team
  colour lives only on character masks; spell effects use school colours.
  Covenant crimson and Fire orange-red must stay distinguishable: the crimson
  is darker and redder.

### 2.13 Warping water and painted skies

* **Made by:** turbulent UV-warp on liquids (fixed alpha), cubemap skies (256²
  Low, 512² Medium/High) with optional 3D sky geometry.
* **Judge:** water warps smoothly and slowly; the sky has no visible cube seams.

### 2.14 No post-processing haze

* **Made by:** a forward renderer; no TAA, depth of field, motion blur, film
  grain, vignette, chromatic aberration, tone mapping or auto exposure. The only
  screen effects are gameplay ones (damage flash, Sunburst whiteout, underwater
  warp, fog-inside tint, gamma) and the optional High-only glow and Classic
  palette mode.
* **Judge:** a still frame must look as sharp as the raw textures allow;
  turning `r_msaa` on is the only edge treatment.

## 3. Do and don't

### Textures

| Do | Don't |
|---|---|
| Paint or source at 2–4× and let `texc` downsample and quantise | Ship 1k textures or skip quantisation |
| Keep about 1 texel per unit; use 64, 128 or 256 sizes on a power-of-two grid | Stretch textures to fit brushes |
| Keep crisp edges and hand-tuned contrast | Leave photo noise or JPEG artefacts |
| Keep subtle grime and crevice AO in albedo | Bake directional light or shadows into albedo |
| Use the multipurpose map: R reflection, G self-illumination, B team mask, A detail mask | Use self-illumination everywhere; reserve it for runes, lanterns and Nexus glyphs |
| Follow the bridge name rule: ≤ 15 characters, flat namespace, `sky`, `*`, `{`, `+0` prefixes ([formats.md §6](formats.md#6-the-map-bridge-map-wad2-and-ericw-tools)) | Use directories or long names in map texture names |
| Make detail textures average mid-grey | Make detail textures change brightness |

### Lighting

| Do | Don't |
|---|---|
| Light with visible sources (torches, lanterns, windows, sky) | Place invisible fill lights everywhere |
| Give Nexus A a warm identity and Nexus B a cool one (§14.3) | Light both sites the same |
| Respect the 12% ambient floor in playable space | Make pitch-black corners for camping |
| Keep light styles subtle near sightlines | Strobe lights where players fight |
| Use 8 u luxels only in hero areas | Use 8 u luxels map-wide (memory and bake time) |
| Avoid strong backlighting at chokes unless it is symmetric | Silhouette one team at a choke |
| Keep spell dynamic lights short (0.06–0.5 s) and coloured by school | Leave long-lived dynamic lights that eat the per-surface budget |

### Effects

| Do | Don't |
|---|---|
| Use few, large, bright particles | Use dense clouds of tiny particles |
| Make every spell kit complete: cast flare (1st and 3rd person), tracer or projectile, impact, dynamic light, decal, lingering field | Ship a spell without an impact or light |
| Keep gameplay effects identical on every preset (fog, fire, frost, Sunburst, projectiles, minions, barriers, the Rift) | Scale gameplay effects with quality settings |
| Keep an enemy projectile ≥ 2 px at 3,000 u at 720p (glow sprites scale up with distance) | Let projectiles vanish at range |
| Fade your own spell particles near the camera; keep first-person flares small and brief | Fill the caster's screen with their own effects |
| Use school colours on effects and team colours on characters | Mix team colours into spell effects |
| Re-randomise beams at 20 Hz | Use static beam textures |

### Models and characters

| Do | Don't |
|---|---|
| Read team first, archetype second | Make archetype accessories louder than team colour |
| Stay within 1,500–2,200 triangles (LOD0), ≤ 48 bones, ≤ 2 weights per vertex | Exceed the bone or weight limits (GPU skinning) |
| Use animations for deaths (deterministic corpses) | Use ragdolls |

## 4. Fair-play and readability checks

Every milestone review also checks (§6.11, §9.14, §14.3):

* Brightness and gamma are clamped on competitive servers; with gamma at the
  clamp limits, no new information appears in dark areas.
* Fog Scroll opacity, fire and frost fields, Sunburst whiteout, minions,
  Barriers and the Rift look the same on Classic, Low, Medium and High.
* Each school is identifiable from its effect alone in under 250 ms at 720p
  Low, including in the colourblind palettes.
* Alpha-tested foliage is never distance-culled.

## 5. Screenshot checklist

Captured with the `screenshot` command at every milestone review, on the
hardware lab's HD 520 rig (Low) and the desktop rig (High), at 1280×720 and
1920×1080. Camera positions are stored as `setpos x y z; setang p y r` lines in
`content/cfg/review_shots.cfg` *(new)* so every build is shot from the same
place. File names: `<milestone>_<id>_<preset>_<renderer>.png` (renderer from
`r_info`, for example `d3d11` or `gl`). Shots are kept in the art review
folder (Git LFS), never in the code tree.

| ID | Scene | Presets | What the reviewer checks |
|---|---|---|---|
| S01 | Gray-box atrium, wide shot, no players | All | Overall look: luxel softness, bounce colour, texel density, no post-processing |
| S02 | Same view, `r_lightmap_only 1` | Low | Lighting alone: soft shadows, bounce, no leaks, ambient floor |
| S03 | Same view, `r_lightmap_filter 0` | Classic | Chunky 16 u luxels visible |
| S04 | Torch-lit corridor, 3 frames 100 ms apart | Low, High | Light-style flicker is visible and subtle |
| S05 | Fireball in flight down the corridor | Low, High | Orange dynamic light on walls and caster, ember trail, ≤ per-surface limit without popping |
| S06 | Stormcaller tracer at 1,500 u | Low | 12-segment jagged beam, blue-white light flash, impact sparks |
| S07 | Chain Lightning hitting two targets | High | Branching arcs, brightest non-Rift light |
| S08 | Fog Scroll from inside and outside | Classic, High | Identical opacity on both presets |
| S09 | Sunburst whiteout and afterimage | Low | Afterimage of the previous frame, then fade |
| S10 | Two characters per team, blue-lit then orange-lit room | Low, High | Light-grid tinting, team colour readable at 2,000 u |
| S11 | Knight with plate under a lantern | High | Masked cubemap reflection on metal only |
| S12 | Water channel and sky | Medium | UV warp, no cube seams, 3D sky depth |
| S13 | Nexus A and Nexus B | Low | Warm versus cool site identity |
| S14 | Darkest playable corner, gamma at the competitive clamp | Low | Ambient floor holds; no hidden information |
| S15 | Same scene, Classic with `r_palette_mode 1` | Classic | 256-colour ordered dither, nearest filtering |
| S16 | `r_speeds` overlay in the busiest view | Low | Draw calls, triangles, lights and particles within §3.5 budgets |

## 6. Review process

* **Phase 0, sprint 1:** this board is reviewed against the pillars; the art lead
  produces palette-quantisation test textures (sprint 2).
* **Spike A (Phase 0 gate):** S01–S03 and S16 on the HD 520 rig with
  ericw-tools-compiled lightmaps.
* **Phase 1 gate and every later milestone:** the full checklist. Regressions
  are filed with the shot ID, the previous milestone's shot for comparison, and
  `r_speeds` and `mem_report` output.
