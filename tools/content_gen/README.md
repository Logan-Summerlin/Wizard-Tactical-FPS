# tools/content_gen — procedural placeholder content

Phase 0/1 needs real content to load long before artists deliver any. Everything
under `content/textures`, `content/sprites`, `content/sounds` and
`content/models` is generated here by deterministic Python (numpy + Pillow),
written from scratch for this project: no third-party art, audio, fonts or
trademarks are used (PROJECT_PLAN §22).

| Script | Output | Owner |
|---|---|---|
| `generate_assets.py` (this package: `assets/`) | textures, sky, model textures, sprites, sounds, models | assets |
| `build_maps.py` | `content/maps/*.map` (gray-box and test maps) | maps agent; see that script for details |

The maps reference the texture names listed below; `build_maps.py` is not part
of this package.

## Quick start

```sh
python3 tools/content_gen/generate_assets.py                 # generate everything, then validate
python3 tools/content_gen/generate_assets.py --only sounds   # textures,sky,modeltex,sprites,sounds,models,preview
python3 tools/content_gen/generate_assets.py --validate-only # re-check the files on disk
python3 tools/content_gen/generate_assets.py --content /tmp/x  # generate into another content root
python3 tools/content_gen/assets/validate.py                 # validator on its own (exit 1 on failure)
```

* **Deterministic:** each random stream is seeded from the asset name
  (`common.rng_for`), so a re-run reproduces byte-identical files with the
  same Python/numpy/Pillow versions, and adding an asset never changes another.
* **Fast:** about 5 s for everything on one core.
* **Small:** about 3.5 MB in total (budget 15 MB).
* **Requirements:** Python 3.10+, numpy, Pillow. No network, no SciPy.

## Inventory

### World textures — `content/textures/<name>.png`

All are palette-quantised to at most 64 colours (median cut) and stored as RGB
PNG (RGBA for `{` alpha-tested textures). `texc` re-palettises and compresses.
Material textures are authored at 2x/4x, box-downsampled and **tile seamlessly**
(the validator checks it). No baked lighting: only subtle crevice grime.

| Name (map/material) | File | Size | Notes |
|---|---|---|---|
| `gb_floor` | `gb_floor.png` | 128×128 | dev gray-box, darker grey (92), 16/64-unit grid, faint size label |
| `gb_wall` | `gb_wall.png` | 128×128 | dev gray-box, mid grey (128) |
| `gb_ceil` | `gb_ceil.png` | 128×128 | dev gray-box (112) |
| `gb_trim` | `gb_trim.png` | 64×64 | dev trim with two recessed bands |
| `gb_orange` | `gb_orange.png` | 128×128 | team ember (attackers) gray-box |
| `gb_blue` | `gb_blue.png` | 128×128 | team azure (defenders) gray-box |
| `gb_nexus_a` | `gb_nexus_a.png` | 128×128 | floor marker: warm ring + large "A" |
| `gb_nexus_b` | `gb_nexus_b.png` | 128×128 | floor marker: cool ring + large "B" |
| `stone_brick1` | `stone_brick1.png` | 256×256 | running-bond castle stone, mortar, moss |
| `stone_floor1` | `stone_floor1.png` | 256×256 | irregular flagstones |
| `stone_block1` | `stone_block1.png` | 128×128 | large dressed ashlar blocks |
| `wood_plank1` | `wood_plank1.png` | 128×128 | horizontal floor planks, nails |
| `wood_beam1` | `wood_beam1.png` | 64×128 | vertical timber beam (grain along v) |
| `metal_plate1` | `metal_plate1.png` | 128×128 | riveted iron plates with rust |
| `{grate1` | `{grate1.png` | 64×64 RGBA | iron grate, binary alpha cut-out (alpha 0 = hole) |
| `rock1` | `rock1.png` | 256×256 | natural rock face |
| `dirt1` | `dirt1.png` | 128×128 | earth with pebbles |
| `grass1` | `grass1.png` | 128×128 | muted grass with bare patches |
| `plaster1` | `plaster1.png` | 128×128 | stained plaster |
| `roof_tile1` | `roof_tile1.png` | 128×128 | clay roof tiles; ridge toward the image top, eaves toward the bottom |
| `crate1` | `crate1.png` | 64×64 | crate face (world brush version) |
| `door_wood1` | `door_wood1.png` | 128×256 | plank door, iron straps, ring handle at the right |
| `rune_glow1` | `rune_glow1.png` | 64×64 | glowing violet warding glyph on dark stone (use as fullbright/self-illum) |
| `ladder1` | `ladder1.png` | 64×128 | ladder rails + rungs on a dark backing, tiles vertically |
| `*water1` | **`water1.png`** | 128×128 | liquid; see naming rule below |
| `sky_dusk` | `sky_dusk.png` | 128×128 | sky-surface stand-in for the editor/WAD (the forward face); the renderer uses the cubemap |
| `clip` `skip` `hint` `trigger` `origin` `nodraw` | `<name>.png` | 64×64 | tool textures, labelled, distinct colours |
| — | `detail_grain.png` | 128×128 **L** | detail texture, mean exactly 128 so "multiply ×2" is neutral |
| — | `_preview_sheet.png` | 1000×466 | contact sheet of all world textures (documentation only) |

**Naming rules (bridge rule, architecture §6):** ≤ 15 characters, flat
namespace. File lookup is `content/textures/<name>.png`, with one exception:
names starting with `*` (liquids) drop the `*` in the file name, because `*`
is not a legal file-name character on Windows. So the map/material name
`*water1` maps to `content/textures/water1.png`. The `{` prefix is kept
(`{grate1.png`). Files whose name starts with `_` are documentation, not
textures; content builds should skip them.

### Sky cubemap — `content/textures/sky/sky_dusk_{ft,bk,lf,rt,up,dn}.png`

Six 256×256 RGB faces, one shared 64-colour palette (Floyd-Steinberg dithered
so the gradient does not band). Dusk gradient, sun glow just above the horizon
toward the front-right, painterly cloud bands and two layers of distant hill
silhouettes around the horizon.

Engine axes: **+X forward, +Y left, +Z up**. Each face image is what a viewer at
the cube centre sees looking along the face's forward axis **F**, with the
image's right edge toward **R** and its top edge toward **T** (R = F × T, an
ordinary right-handed camera):

| Face | F (looking along) | R (image right, +u) | T (image top, −v) | Same as |
|---|---|---|---|---|
| `ft` | +X | −Y | +Z | looking forward |
| `bk` | −X | +Y | +Z | looking back |
| `lf` | +Y | +X | +Z | looking left |
| `rt` | −Y | −X | +Z | looking right |
| `up` | +Z | +Y | +X | stand facing −X, look straight up |
| `dn` | −Z | −Y | +X | stand facing +X, look straight down |

Sampling a world direction **d**: choose the face whose F has the largest
`dot(d, F)`, then

```
u = 0.5 + 0.5 * dot(d, R) / dot(d, F)        (u = 0 at the image's left edge)
v = 0.5 - 0.5 * dot(d, T) / dot(d, F)        (v = 0 at the image's top row)
```

**GL / D3D11 upload recipe** (both APIs use the same face layout when rows are
uploaded top row first): sample with the lookup vector `g = (d.x, d.z, d.y)` and
upload the faces in API order +X, −X, +Y, −Y, +Z, −Z as
`ft, bk, up rotated 90° clockwise, dn rotated 90° clockwise, lf, rt`.
`assets/sky.py::gl_face_images` builds that list; `validate.py` checks it
against the GL face equations (OpenGL 4.6, table 8.19) and checks that every
face edge is seamless with its neighbour under the convention above.

### Model textures — `content/textures/models/`

| File | Size | Content |
|---|---|---|
| `blockout.png` | 256×256 RGB | character albedo atlas: head (face at u = 0.5), torso, arm, leg, hand, foot, neck, caps, tabard, pauldron, belt, plus a painted legend |
| `blockout_mp.png` | 256×256 RGBA | multipurpose map (PROJECT_PLAN §6.5): **R** specular/reflection mask (pauldrons, buckle, strap), **G** self-illumination (chest rune gem), **B** team change-colour mask (tabard panel and pauldron band), **A** detail-texture mask (cloth/leather 1.0, metal 0.6, skin 0.35) |
| `covenant.png`, `warden.png` | 256×256 RGB | faction mage atlases, one layout (`MAGE` in `assets/layout.py`): head, robe above the waist (torso), robe below it (skirt, front at u = 0.25), sleeve, cloak outside and lining, headgear (hood, or hat crown), mantle, hat brim, belt, hand, foot, neck, dark insides (shadow), caps. The Covenant's cloth is ash brown with dark piping, the Wardens' is grey-blue with brass piping |
| `covenant_mp.png`, `warden_mp.png` | 256×256 RGBA | their multipurpose maps. **B** team mask (about a quarter of each atlas): the stripe down the front of the robe, the hem band, the cuffs, the cloak's border, sigil and lining, the whole hood (Covenant), the hat, the underside of its brim and the mantle (Wardens). **G**: the amulet gem. **R**: amulet setting, belt buckle, hat band buckle, mantle clasp |
| `v_staff.png` | 256×256 RGB | viewmodel atlas: sleeve, gloved hand, fingers, leather grip, staff wood, metal, glowing violet crystal |
| `props.png` | 128×128 RGB | crate face, crate top, torch wood, torch iron, pitch-soaked torch head |

Team-colour regions are painted light grey (≈196) in the albedo so the
renderer can multiply by the team colour where `B` is set. UV rects are in
`assets/layout.py` (shared by the painter and the mesh builder).

## Sprites — `content/sprites/*.png` + `sprites.gdf`

All RGBA. **Additive/glow** sprites have a black background and are
premultiplied-friendly (RGB ≤ A, A = brightest channel). **Alpha** sprites use
straight alpha with the RGB bled into transparent texels. Flipbook frames are
row-major from the top-left.

| Sprite | Sheet | Frames | fps | Render | Orientation | Usage |
|---|---|---|---|---|---|---|
| `fireball` | 512×64 | 8 (8×1, 64²) | 15, loop | additive | facing | effect |
| `explosion_fire` | 256×256 | 16 (4×4, 64²) | 24 | additive | facing | effect |
| `glow_soft` | 64×64 | 1 | 0 | glow | facing | effect (white, tinted) |
| `flare_cast` | 64×64 | 1 | 0 | glow | facing | effect (white star flare, tinted) |
| `spark` | 16×16 | 1 | 0 | additive | facing | particle |
| `pixel` | 4×4 | 1 | 0 | alpha | facing | particle (solid white, Quake II-style pixel particles) |
| `smoke_puff` | 256×64 | 4 (4×1, 64²) | 0 (variants) | alpha | facing | particle |
| `ember` | 16×16 | 1 | 0 | additive | facing | particle |
| `beam_lightning` | 128×32 | 1 | 0 | additive | axial | beam (soft core along +u, tiles along u; the beam renderer displaces geometry) |
| `bolt_impact` | 256×32 | 8 (8×1, 32²) | 20 | additive | facing | effect (blue-white) |
| `scorch` | 64×64 | 1 | 0 | alpha | facing | decal |
| `frost_patch` | 64×64 | 1 | 0 | alpha | facing | decal |
| `crosshair` | 32×32 | 1 | 0 | alpha | facing | hud (plus centred on texel corner 16,16) |

`sprites.gdf` schema (one block per sprite):

```text
sprite <name> {
    texture      "sprites/<name>"   // relative to content/, no extension
    frames       <n>
    columns      <n>                // frame grid, row-major from the top-left
    rows         <n>
    frame_size   <w> <h>            // pixels
    fps          <f>                // 0 = static, or frames are random variants
    loop         true|false
    render       additive|alpha|alphatest|glow
    orientation  facing|axial
    usage        effect|particle|beam|decal|hud
}
```

## Sounds — `content/sounds/**/*.wav` + `sounds.gdf`

16-bit PCM mono WAV, 44100 Hz except `spells/dryfire`, `world/door_stop`,
`world/torch_loop` and `world/wind_loop` at 22050 Hz (period crunch). Every
file peaks at exactly −1 dBFS. Perceived level (maximum momentary K-weighted
loudness, BS.1770-style) is matched per sound: quiet sounds are raised with
gentle saturation, loud ones get a `volume` below 1.0 in `sounds.gdf`, so
`file × volume` lands on the sound's target. Loops are synthesised with
circular operations only (FFT-shaped noise, whole-cycle modulation, wrapped
events), so **the whole file loops seamlessly: loop start = first sample, loop
end = last sample**. One-shots start and end in silence.

| Sound | Length | Loop | Audible | Class | Priority |
|---|---|---|---|---|---|
| `player/footstep_stone1..4` | 0.24 s | no | 1100 | footstep | 8 |
| `player/footstep_wood1..2` | 0.30 s | no | 1100 | footstep | 8 |
| `player/jump` | 0.40 s | no | 800 | footstep | 7 |
| `player/land` | 0.45 s | no | 1100 | footstep | 8 |
| `player/land_hard` | 0.65 s | no | 1400 | footstep | 8 |
| `player/hurt` | 0.50 s | no | 1200 | voice | 7 |
| `spells/fireball_cast` | 0.85 s | no | 2400 | spell | 9 |
| `spells/fireball_loop` | 2.00 s | **yes** | 900 | spell | 6 |
| `spells/fireball_explode` | 1.90 s | no | 3000 | spell | 9 |
| `spells/storm_cast` (crack + zap, near layer) | 0.65 s | no | 2600 | spell | 9 |
| `spells/storm_cast_far` (low distant layer) | 1.80 s | no | 3000 | spell | 8 |
| `spells/bolt_impact` | 0.42 s | no | 1500 | spell | 7 |
| `spells/dryfire` | 0.20 s | no | 400 | spell | 5 |
| `world/door_move` | 2.00 s | **yes** | 1500 | world | 4 |
| `world/door_stop` | 0.75 s | no | 1500 | world | 4 |
| `world/plat_move` | 1.50 s | **yes** | 1500 | world | 4 |
| `world/torch_loop` | 3.00 s | **yes** | 400 | world | 2 |
| `world/wind_loop` | 6.00 s | **yes** | 2048 | world | 1 |
| `world/water_splash` | 0.95 s | no | 1000 | world | 6 |
| `ui/click`, `ui/hitmarker`, `ui/headshot`, `ui/kill_confirm`, `ui/ward_break` | 0.07–0.85 s | no | 0 (2D) | ui | 10 |
| `ui/buy`, `ui/round_start`, `ui/round_win`, `ui/round_lose`, `objective/planted`, `objective/sealed`, `objective/seed_pickup` (Sunder, MVP M3) | short | no | 0 (2D) | ui | 10 |
| `objective/rift_pulse`, `objective/erupt` | short / long | no | 1500, 4000 | world | 9, 10 |
| `world/item_pickup` | 0.25 s | no | 800 | world | 6 |
| `player/spawn` | 0.90 s | no | 900 | world | 6 |
| `spells/hex_cast`, `warden_cast`, `darts_cast`, `crossbow_cast`, `frost_cast`, `censer_cast`, `gale_cast`, `bow_release`, `lancet_cast`, `void_cast` (temporary item casts, MVP M2) | 0.3–0.9 s | no | 400–3000 | spell | 8–9 |
| `spells/lancet_cast_far`, `spells/void_cast_far` (far layers) | 1.2 s, 1.8 s | no | 4000, 5000 | spell | 8 |
| `spells/chain_loop` | 1.00 s | **yes** | 1500 | spell | 7 |

`sounds.gdf` schema (one single-line block per sound; the name is the path
under `sounds/` without extension):

```text
sound "<path>" { file "sounds/<path>.wav"  volume <0..1>  loop true|false  audible <units>
                 class footstep|spell|world|ui|voice  priority <0..10> }
```

`audible 0` means a 2D/local sound (UI). Higher `priority` = more important;
lower-priority voices are stolen first.

## Models — `content/models/**.gltf` + `.gqc`

glTF 2.0, one `.gltf` JSON file per model with one embedded base64 buffer.
Convention: **metres, +Y up, +Z forward (the model faces +Z), +X = the
model's left**. One bufferView per accessor (no byteStride); vertex views have
target 34962, index views 34963, animation/inverse-bind views have none;
POSITION and animation inputs carry exact min/max; JOINTS_0 is UNSIGNED_BYTE
VEC4, WEIGHTS_0 FLOAT VEC4 summing to 1 with at most 2 non-zero influences;
indices UNSIGNED_SHORT. Materials reference their PNG by relative URI so
viewers show them textured; the engine binds by material **name**. Verified
with the validator and with the vendored cgltf (`cgltf_validate`).

**Every joint has an identity bind rotation** (bind pose = translations only),
so bone space is model space shifted to the joint, and the inverse bind
matrices are pure translations.

### `characters/blockout.gltf` — skinned humanoid, 72 in (1.83 m), T-pose bind

* Meshes `Body_LOD0` (2116 tris), `Body_LOD1` (1118, 53%), `Body_LOD2` (458,
  22%), all on the same skin; material `models/blockout`.
* 20 joints (parents precede children), bind positions in inches, glTF axes:

| Joint | Parent | Position (x, y, z) in |
|---|---|---|
| `root` | — | 0, 0, 0 (ground, between the feet) |
| `pelvis` | root | 0, 38, 0 |
| `spine` | pelvis | 0, 44, 0 |
| `chest` | spine | 0, 51, 0 |
| `neck` | chest | 0, 60.5, 0 |
| `head` | neck | 0, 64, 0 |
| `clavicle_l` / `clavicle_r` | chest | ±1.5, 58, 0 |
| `upper_arm_l` / `upper_arm_r` | clavicle | ±7.5, 58, 0 |
| `forearm_l` / `forearm_r` | upper_arm | ±18.5, 58, 0 |
| `hand_l` / `hand_r` | forearm | ±28.5, 58, 0 |
| `thigh_l` / `thigh_r` | pelvis | ±4, 37, 0 |
| `shin_l` / `shin_r` | thigh | ±4, 20.5, 0 |
| `foot_l` / `foot_r` | shin | ±4, 3.5, 0 |

(`_l` = +X = the model's left.) Elbows, knees, shoulders, hips, wrists, ankles,
neck and spine have 75/25 and 50/50 blend rings, never more than 2 joints per
vertex.

* Animations, 30 fps, LINEAR, every joint has a rotation channel and
  `root`/`pelvis` have translation channels (locomotion is in place; the
  engine moves the entity). Loops repeat their first key at the end. Feet are
  placed with two-bone IK (heel/ball roll), and every frame is ground-clamped
  so no LOD0 vertex goes below the floor.

| Anim | Duration | Keys | Loop | Notes |
|---|---|---|---|---|
| `idle` | 2.0 s | 61 | yes | ready stance, right hand forward holding a focus, breathing |
| `walk` | 1.0 s | 31 | yes | IK feet; left heel strike at frame 0, right at 15 |
| `run` | 0.8 s | 25 | yes | IK feet, forward lean, arm pump; left at 0, right at 12 |
| `crouch_idle` | 2.0 s | 61 | yes | hunched kneel, right knee down; eye ≈ 34.5 in, head top ≈ 39.6 in (crouched hull 36, gameplay eye 30) |
| `cast` | 0.6 s | 19 | no | right-arm thrust, release at frame 6 |
| `death` | 1.2 s | 37 | no | falls backwards, lies on its back (feet toward +Z) |
| `jump` | 0.4 s | 13 | no | crouch, push-off, airborne tuck (hold the last frame) |

* Attachments (engine units/axes, from the bone): `hand_r`, `hand_l`, `focus`
  (right palm, where a held focus goes), `eyes`, `chest`, `overhead`.
* Events: `footstep` (walk 0/15, run 0/12), `cast_release` (cast 6),
  `body_drop` (death 28).
* Hitboxes (16): `head` (head+neck), `chest`, `spine`→stomach,
  `pelvis`→stomach, `upper_arm`/`forearm`/`hand` ×2 → arm, `thigh`/`shin`/`foot`
  ×2 → leg; tight AABBs of the LOD0 vertices weighted ≥ 0.5 to each bone, so
  neighbouring boxes meet at the blend rings.

### `characters/covenant.gltf`, `characters/warden.gltf` — the faction mages (temporary art, MVP M7)

Robed mages on the blockout's rig: the same 20 joints, animations,
attachments, events and hit boxes (the `.gqc` files differ from
`blockout.gqc` only in the model name and source). Hit boxes are the bare
blockout's, so cloth and headgear are not targets. Each has its own material
and atlas (`models/covenant`, `models/warden`); `blockout.png` is not used.

| Model | `Body_LOD0` | `Body_LOD1` | `Body_LOD2` | Outfit |
|---|---|---|---|---|
| `covenant` (Ashen Covenant, attackers) | 2666 tris | 1544 | 630 | deep pointed hood with a cowl over the shoulders, all in the team colour; cloak down the back to the ankles |
| `warden` (Lantern Wardens, defenders) | 2302 tris | 1324 | 590 | pointed hat with a wide brim and a shoulder mantle, both in the team colour; cape to the knees that ends in a point |

* Shared (`build_mage_mesh`): the blockout's torso, neck, head, hands and
  feet; a floor-length robe (a skirt from the waist to 3 in above the floor)
  with a belt; wide sleeves that open into a bell at the wrist. **The legs
  are not in the mesh**: only the boots show under the hem.
* Cloth is skinned to the existing joints, two per vertex
  (`_hang_weights`): below the hips a vertex follows the pelvis and the foot
  of its own side, with the foot's share growing toward the hem; the hem
  itself follows only the feet (blended from one foot to the other across
  the middle 8 in), so it strides with the legs and stays above the floor.
  A cloak follows the chest and spine on the back and hangs like the skirt
  below the hips, so the two never cross. Hood and hat follow the head;
  cowl and mantle follow the chest.
* Hood and cloak are open sheets with a second, inward-facing side (models
  are drawn with back-face culling): the hood's inside is dark, the cloak's
  lining is the team colour.
* Known limits of cloth without cloth bones: in `death` the corpse lies on
  its cloak, which ends up under the floor (up to 5 in); in `crouch_idle`
  the robe bunches at the knees; in `cast` the raised sleeve passes through
  the cowl or mantle at the shoulder.

### `viewmodels/v_staff.gltf` — first-person staff (2828 tris)

* Joints: `root` (0, 0, 0) → `arm_r` (elbow, −7.7, −11.4, −0.4 in) → `hand_r`
  (wrist, −6.1, −6.7, 10.2) → `staff` (grip on the staff axis, −5.4, −5.2, 12.5).
* Authored for `viewmodel_fov 68` with the camera at the model origin looking
  down glTF +Z (engine +X): the gloved hand sits lower-right and the staff
  points up and forward so the violet crystal rests right of and just below
  the crosshair. Material `models/v_staff`.
* Animations: `idle` 2.0 s loop (subtle sway), `cast` 0.35 s (recoil thrust;
  keys every 1/30 s plus an exact end key at 0.35), `draw` 0.5 s (raise from
  below), `inspect` 2.0 s (bring the staff in, spin it in the hand, return).
  `root` has a translation channel; all joints have rotation channels.
* Attachments: `focus_tip` (bone `staff`, crystal centre), `hand_r`.
  Event: `cast_release` at cast frame 1.

### `viewmodels/v_<item>.gltf` — item viewmodels (temporary art, MVP M2)

`v_dagger`, `v_sword`, `v_wand`, `v_lance`, `v_tome`, `v_censer`, `v_bow`,
`v_crossbow` (1150–1450 tris each; `ITEM_VIEWMODELS` in `assets/models.py`):
the staff viewmodel's skeleton, arm, hand, animations, attachments and atlas
(`models/v_staff`) holding another object built from the atlas's wood, wrap,
metal and crystal regions around the grip. `focus_tip` sits at the object's
tip (blade point, wand crystal, censer ball, nocked arrow, bolt). Final art
replaces them in Phase 3.

### `props/crate.gltf` (12 tris) and `props/torch.gltf` (184 tris)

Rigid (no skin): scene node `root` (identity) with the mesh node as its child.
Material `models/props`. The crate is 32×32×32 in with its origin at the
centre of its base. The torch's origin is the wall mount point: the wall plane
is glTF z = 0 and the torch sticks out along +Z (engine +X). Attachment
`flame` (bone `root` = the model origin on rigid models) marks where the fire
sprite and light go.

### `.gqc` sidecar schema (GDF)

```text
model <name> {
    source "models/characters/blockout.gltf"    // relative to content/
    scale 39.3701                               // glTF metres -> engine inches
    lod 0 "Body_LOD0"                           // glTF mesh name per LOD; optional 3rd value =
    lod 1 "Body_LOD1" 0.25                      //   min projected screen-height fraction
    lod 2 "Body_LOD2" 0.1
    anim idle loop                              // animations to export; 'loop' optional
    anim cast
    hitbox { bone head  group head  mins -4.2 -4 -4.5  maxs 4.5 4 8.2 }
    attachment { name focus  bone hand_r  offset 0 -3.2 -0.6 }
    event { anim cast  frame 6  name cast_release }
}
```

* Hitbox `group`: `generic | head | chest | stomach | arm | leg` (gmdl
  `HitGroup`).
* **Hitbox mins/maxs and attachment offsets are engine units on engine axes
  (+X forward, +Y left, +Z up), measured from the bone's bind-pose origin
  with model-space orientation.** Because every bind rotation is identity,
  that is also the bone-space orientation; modelc only has to convert the
  axes and stay relative to the bone.
* modelc's axis conversion: `engine.x = gltf.z, engine.y = gltf.x,
  engine.z = gltf.y`, then multiply positions by `scale`.
* Event frames index 30 fps frames from the start of the animation.
* GDF single-line rule: inside braces on one line, the first token after a key
  is a value; every further unquoted token starting with a letter or `_` starts
  a new key.

## Validation

`assets/validate.py` re-opens every file and checks: exact texture names,
sizes and modes, ≤ 64 colours, seamless tiling, detail mean 128, sky seams and
the GL upload recipe; sprite sheet sizes, premultiplied additive sprites with
clear frame borders, `sprites.gdf` ↔ files; WAV format/rate, −1 dBFS peaks,
loop seams, silent one-shot tails, loudness × volume vs target,
`sounds.gdf` ↔ files; glTF structure (buffers, views, targets, alignment,
accessor bounds, normals, UV range, node hierarchy), skins (inverse binds,
joint indices < joint count, weights sum to 1, ≤ 2 influences), triangle
budgets, animations (LINEAR, 30 fps, durations, unit quaternions, valid
targets), `.gqc` references (meshes, animations, bones, event frames); the
faction mages (skeleton, animation keys and `.gqc` entries equal to the
blockout's, at most twice its triangles per LOD, no vertex below the floor in
any animation but `death`, team mask over at least 15% of the atlas); total
size < 15 MB.

## Package layout

```text
generate_assets.py     entry point (steps, timing, validation)
assets/common.py       paths, seeding, colour ramps, PNG finalisation (quantise)
assets/font.py         original 5x7 bitmap font for labels
assets/noise.py        tileable noise: spectral, value/fBm, cellular, warps, 3D lattice
assets/textures.py     world, gray-box, tool, detail textures; preview sheet
assets/sky.py          dusk cubemap, face convention, GL recipe
assets/layout.py       UV atlas rects shared by models and model textures
assets/modeltex.py     blockout, faction mage, v_staff and props atlases
assets/sprites.py      sprites + sprites.gdf
assets/dsp.py          filters, envelopes, loudness, WAV I/O
assets/sounds.py       sound designs + sounds.gdf
assets/quat.py         quaternion helpers
assets/mesh.py         tubes, boxes and cloth sheets with UVs, skin weights, auto-smooth normals
assets/gltf.py         glTF 2.0 writer
assets/models.py       skeletons, IK, animations, meshes, .gqc writer
assets/gdf.py          minimal GDF reader (validator only)
assets/validate.py     validator
```

To change an asset, edit its generator and re-run; commit the regenerated
files together with the code change. Do not hand-edit generated files.
