# Content tools: texc, modelc and engine/anim

This note documents the texture compiler (`tools/texc`), the model compiler
(`tools/modelc`) and the runtime side of models, `engine/anim`
([PROJECT_PLAN §6.5, §6.6, §15.2, §15.4, §16](../PROJECT_PLAN.md#16-tools-and-content-pipeline)).
The binding file formats are [`engine/formats/gtex.h`](../../engine/formats/gtex.h)
and [`engine/formats/gmdl.h`](../../engine/formats/gmdl.h); the source asset
conventions are in [`tools/content_gen/README.md`](../../tools/content_gen/README.md).
Both tools are driven by `tools/build_content.py`:

```text
texc  <in.png> -o <out.gtex> [--palette 0] [--format rgba8]        textures/**, sprites/*
texc  --cubemap <n>_ft <n>_bk <n>_lf <n>_rt <n>_up <n>_dn -o <n>.gtex   textures/sky/
modelc <file.gqc> -o <out.gmdl> --content <content_root>          models/**/*.gqc
```

Both exit 0 on success and non-zero on any error (1 = bad input, 2 = bad
command line), write their output atomically (`<out>.tmp` + rename) and print
warnings on stderr.

## 1. texc

```text
texc <in.png|in.tga> -o <out.gtex> [--format auto|bc1|bc3|bc4|rgba8|r8] [--max-size N]
     [--palette N] [--dither] [--no-mip-palette] [--no-mips] [--alpha-test] [--fullbright]
     [--linear|--srgb] [--level 0..18] [-q]
texc --cubemap <ft> <bk> <lf> <rt> <up> <dn> -o <out.gtex> [options]
texc --info <file.gtex> [--png <preview.png>]       header, size check, mip-0 preview
```

### 1.1 Pipeline

1. **Load** with stb_image (PNG, TGA, ...) as 8-bit RGBA; the file's channel
   count is kept (1/2 channels = grayscale).
2. **Classify** by the file stem: `{name` = alpha-tested; `detail_*` = detail
   map; `detail_*`, `*_mp`, `*_n`, `*_nrm`, `*_mask` = linear data (no gamma
   in filtering, no `kFlagSrgb`). `--alpha-test`, `--linear`, `--srgb`
   override. Blended images whose every texel has `max(R,G,B) <= A` (the
   asset convention for additive sprites) are *premultiplied-friendly* and are
   filtered in stored space so every mip keeps `RGB <= A`.
3. **Format** (`--format auto`): BC4 for grayscale `detail_*`; BC3 when any
   texel has alpha < 255 or the texture is alpha-tested; otherwise BC1.
   Explicit BC1 on an image with alpha warns that alpha is dropped; BC4/R8 on
   colour input keep the red channel.
4. **Size**: non-power-of-two sides are resized to the next lower power of
   two (warning); then both sides are halved until the larger one is
   `<= --max-size` (default 2048). Resizing is an area-weighted (box) filter
   in linear light; `gtex::Header::source_width/height` keep the authored size.
5. **Colour bleeding** for alpha-tested textures: texels with alpha < 0.5
   take the average colour of their opaque neighbours, ring by ring (wrapping,
   textures tile), so bilinear filtering never pulls hole colour into edges.
6. **Palette** (colour textures only; default 256 colours, `--palette 0`
   disables, `build_content.py` disables it for `textures/models/*` and
   sprites). See §1.2. Cube maps share one palette across their six faces.
7. **Mips** (unless `--no-mips`): a full chain to 1x1, each level a 2x2 box
   filter of the previous *float* level. Colour is converted sRGB -> linear,
   averaged, and converted back (gamma-correct; a 0/255 checkerboard becomes
   188, not 128); alpha is averaged linearly. Alpha-tested textures average
   colour weighted by alpha and rescale each level's alpha so its coverage at
   the 0.5 test matches mip 0 (bisection on the scale factor, after Castaño,
   *Computing Alpha Mipmaps*). When a palette is used, every lower mip is
   mapped back to the same palette (palette-aware mips, `--no-mip-palette`
   turns this off), so distant surfaces keep the posterised look.
8. **Encode** with rgbcx (bc7enc_rdo; `rgbcx::init` once, ideal BC1 mode,
   level 16 by default): BC1 with 3-colour blocks allowed but never the
   transparent selector (renderers sample BC1 as RGBA), BC3 via
   `encode_bc3_hq`, BC4 via `encode_bc4_hq`. Blocks of mips smaller than 4x4
   replicate their edge texels. The byte size of a mip is
   `max(1, (w+3)/4) * max(1, (h+3)/4) * {8 BC1/BC4, 16 BC3}` (`w*h*4` RGBA8,
   `w*h` R8), which is exactly what `engine/render`'s `gtex_parse` expects.
9. **Write** the header and `face x mip` records (`u32 byte_size` + data,
   rows top first). Flags: `kFlagAlphaTest`, `kFlagCubemap`,
   `kFlagFullbright` (`--fullbright`), `kFlagSrgb` (colour data),
   `kFlagNoMips`, `kFlagPalettized` (a palette was applied).

### 1.2 Palette quantisation

The period look of PROJECT_PLAN §6.5: textures are reduced to N colours
before compression.

* Texel weights are their alpha (holes do not take palette entries).
* If the image already uses `<= N` distinct colours, the palette is exactly
  those colours (lossless; true for every current placeholder texture, which
  the asset generator limits to 64 colours).
* Otherwise: a histogram on 6 bits per channel accumulates the **linear-light**
  colour of each bin; median cut repeatedly splits the box with the largest
  weighted squared error at the weighted median of its widest axis; six
  rounds of k-means (Lloyd) refine the centroids; centroids are converted to
  sRGB and de-duplicated. Texels map to the nearest entry by Euclidean
  distance in linear RGB, optionally with serpentine Floyd-Steinberg error
  diffusion in linear light (`--dither`, mip 0 only).
* Measured on a noisy full-gamut test image: 30.0 / 25.5 / 19.9 dB sRGB PSNR
  for 256 / 64 / 16 colours (PIL's sRGB median cut: 31.6 / 26.8 / 21.8 dB;
  linear-light clustering spends fewer entries on dark colours).

### 1.3 Cube maps

Inputs are the six sky faces in build order **ft, bk, lf, rt, up, dn**. The
asset convention (content_gen README): face image *k* is what a viewer at the
cube centre sees looking along **F**, image right = **R**, image top = **T**
(engine axes: +X forward, +Y left, +Z up):

| Sky face | F | R (+u) | T (-v) |
|---|---|---|---|
| ft | +X | -Y | +Z |
| bk | -X | +Y | +Z |
| lf | +Y | +X | +Z |
| rt | -Y | -X | +Z |
| up | +Z | +Y | +X |
| dn | -Z | -Y | +X |

For a direction **d** on face *k*:
`u = 0.5 + 0.5 * dot(d, R) / dot(d, F)`, `v = 0.5 - 0.5 * dot(d, T) / dot(d, F)`
(u = 0 at the left edge, v = 0 at the top row).

**Goal:** the renderer samples the cube map with the engine-space direction
*directly*: `texture(sky_cube, d)` with `d = (x, y, z)` in engine axes, no
swizzle. The GPU then applies the standard cube rules (OpenGL 4.6 §8.13,
table 8.19; D3D11 uses the same face layout when rows are uploaded top row
first), with `r = d`:

| gtex face | major axis | sc | tc |
|---|---|---|---|
| 0 (+X) | +rx | -rz | -ry |
| 1 (-X) | -rx | +rz | -ry |
| 2 (+Y) | +ry | +rx | +rz |
| 3 (-Y) | -ry | +rx | -rz |
| 4 (+Z) | +rz | +rx | -ry |
| 5 (-Z) | -rz | -rx | -ry |

`s = 0.5 (sc / |ma| + 1)` runs along a stored row and `t = 0.5 (tc / |ma| + 1)`
down the rows (t = 0 is the first stored row).

**Construction.** For every texel (column *i*, row *j*) of gtex face *k* texc
takes the texel centre `sc = (i + 0.5) / N * 2 - 1`, `tc = (j + 0.5) / N * 2 - 1`,
inverts the table row to get the direction (e.g. +X: `d = (1, -tc, -sc)`),
and reads the sky face along the same axis at `(u, v)` from the formulas
above. Texel centres land on texel centres, so this is an exact pixel
permutation. Working each row through:

| gtex face | d(sc, tc) | source texel (u, v) | transform |
|---|---|---|---|
| +X | (1, -tc, -sc) | ft (t, s) | transpose |
| -X | (-1, -tc, sc) | bk (1-t, 1-s) | anti-transpose |
| +Y | (sc, 1, tc) | lf (s, 1-t) | vertical flip |
| -Y | (sc, -1, -tc) | rt (1-s, t) | horizontal flip |
| +Z | (sc, -tc, 1) | up (1-t, 1-s) | anti-transpose |
| -Z | (-sc, -tc, -1) | dn (t, s) | transpose |

(u, v and s, t in [0, 1]; "1-t" means the mirrored coordinate.) The faces
look rotated/mirrored when viewed as flat images; that is expected, because
the engine's right-handed axes are fed straight into the cube lookup.

**Verification.** `tests/unit/texc/texc_test.cpp` builds six faces with a
unique colour per texel, assembles the cube, and for every face centre, two
named directions and 5,000 random directions checks that an independent
implementation of the GL lookup (`r = d`) returns the texel the asset
convention says is seen along **d**; it also checks the transform table
above. Cross-check: on the real `sky_dusk` faces the result is identical, in
20,000 random directions, to the asset agent's validated recipe (lookup
`(d.x, d.z, d.y)` with faces `ft, bk, up+90°, dn+90°, lf, rt`).

Renderer note: sky geometry can pass the engine-space view direction to
`texture(samplerCube, dir)` unchanged on both GL and D3D11.

## 2. modelc

```text
modelc <file.gqc> -o <out.gmdl> [--content <content_root>] [-q]
modelc --dump <file.gmdl>          print bones, clips, hit boxes, attachments, events
```

### 2.1 The .gqc sidecar

GDF parsed with `grim::gdf_parse` (schema shared with the content generator):

```text
model <name> {
    source "models/characters/blockout.gltf"   // relative to --content (falls back to
                                                //   the .gqc's folder / <name>.gltf)
    scale 39.3701                              // glTF metres -> engine inches
    fps 30                                     // optional sampling rate (default 30)
    lod 0 "Body_LOD0"                          // glTF mesh (or node) name; repeat a LOD
    lod 1 "Body_LOD1" 0.25                     //   index to add meshes; optional screen
    lod 2 "Body_LOD2" 0.1                      //   height (defaults 0.25 / 0.1)
    anim idle loop                             // clips to export, in this order
    hitbox { bone head  group head  mins -4.2 -4 -4.5  maxs 4.5 4 8.2 }
    attachment { name focus  bone hand_r  offset 0 -3.2 -0.6 }   // optional: angles p y r
    event { anim cast  frame 6  name cast_release }
}
```

Without `lod` lines every mesh node of the file is LOD0. Hit groups:
`generic head chest stomach arm leg` (or the numeric `gmdl::HitGroup`).
Unknown keys inside `hitbox`/`attachment`/`event` are errors; unknown model
keys are warnings.

### 2.2 Axis conversion

glTF (+Y up, +Z forward = the model faces +Z, +X = model's left, metres) to
engine (+X forward, +Y left, +Z up, inches):

```text
engine = s * C * gltf,   C = | 0 0 1 |      (engine.x = gltf.z,
                             | 1 0 0 |       engine.y = gltf.x,
                             | 0 1 0 |       engine.z = gltf.y)
```

`C` is a cyclic permutation with det +1, a proper rotation, so handedness and
triangle winding are preserved (glTF front faces are counter-clockwise, and
so are gmdl's when seen from outside in engine space). Consequences:

* points: `p_e = s C p_g`; directions/normals: `n_e = C n_g`;
* quaternions: `q_e = (q.z, q.x, q.y, q.w)` (`C R(a, θ) Cᵀ = R(C a, θ)`);
* per-axis scale: `(s.z, s.x, s.y)`;
* affine transforms: `M_e = A M_g A⁻¹` with `A = s C` (rotation part
  `C R Cᵀ`, translation `s C t`); inverse bind matrices convert the same way.

UVs are copied unchanged: glTF's origin is the image's top-left and texc
stores rows top first, so `uv` samples the uploaded texture directly.

### 2.3 Skeleton

* One skin per model (meshes on different skins are an error), at most 48
  joints. Bones are the skin's joints ordered so **parents precede children**
  (skin order otherwise kept); vertex joint indices are remapped.
* A joint's parent bone is its nearest ancestor that is a joint; transforms
  of non-joint nodes in between (or above a root joint) are folded into the
  joint's local transform (and into every animation key of that joint).
* Bind pose: the nodes' rest TRS converted to engine space (`bind_translation`,
  `bind_rotation`, `bind_scale`, parent-relative). Model-space bind matrices
  are the product down the chain, and `inverse_bind` (row-major 3x4) is their
  inverse, **recomputed in engine space**.
* The glTF `inverseBindMatrices` are converted and compared with the
  recomputed ones (tolerance 1e-4 on the 3x3, 1e-3 units + 1e-5 relative on
  the translation). On a mismatch modelc warns and uses the glTF matrices
  (the vertices were bound with them), deriving the bind TRS from them so the
  bind pose still reproduces the mesh. All current content agrees exactly.
* Rigid models (no skin) have **no bones**; attachments and hit boxes then use
  `kModelOriginBone` (0xFFFFFFFF, defined in `engine/anim/model.h`) and are
  stored in model space. Their bone name may be any node (its world origin)
  or `root`/`origin`.

### 2.4 Geometry

* Primitives: triangles (strips and fans converted); other modes are skipped
  with a warning. Missing normals are generated (area-weighted smooth).
* Skinned vertices are taken in skin space (glTF ignores the mesh node's
  transform for skinned meshes). Rigid vertices are placed by their node's
  world transform (normals by its inverse transpose; a mirroring transform
  flips the winding). A rigid mesh inside a skinned model follows its nearest
  ancestor joint (weight 255).
* Skin weights: up to 8 influences (`JOINTS_0/1`, `WEIGHTS_0/1`); the two
  strongest are kept (ties: lower bone first), renormalised, and quantised so
  `weights[0] + weights[1] == 255`. Single-influence vertices store the same
  bone twice with weights 255/0.
* One gmdl mesh per (LOD, material), materials by glTF material **name**
  (`"default"` when absent; truncated to 63 characters with a warning). LODs
  are stored in order, LOD0 `screen_height` = 0.
* Quantisation over every vertex of every LOD:
  `position = q / 65535 * pos_scale + pos_offset` (u16 per axis; the float
  range is nudged up so the float constants cover the maximum),
  `uv = q / 65535 * uv_scale + uv_offset`, normals octahedral snorm16
  (the best of the four floor/ceil roundings, decoded with the runtime
  decoder). Reported error on the content: <= 0.00055 in.
* Per mesh: identical quantised vertices are merged
  (`meshopt_generateVertexRemap`), degenerate triangles dropped, then
  `meshopt_optimizeVertexCache` and `meshopt_optimizeVertexFetch`. Indices are
  mesh-local (`base_vertex` is added) and 16-bit when the model has
  <= 65535 vertices (`index_size` 2), else 32-bit.

### 2.5 Animation clips

* Each `anim` names a glTF animation (error if missing). Channels on joints
  are sampled; channels on other nodes and morph weights are ignored (warning).
* Sampling: `fps` (30) over the clip duration `D` = the latest key time.
  `num_frames = ceil(D * fps - 0.001) + 1`; frame *i* samples time
  `min(i / fps, D)`. A clip whose length is not a whole number of frames
  (v_staff `cast`, 0.35 s) therefore gets one extra frame that holds the end
  pose, and its runtime duration `(num_frames - 1) / fps` is rounded up to
  the next 1/30 s.
* Interpolation per glTF: LINEAR (translation lerp, rotation **slerp** on the
  shortest arc), STEP, CUBICSPLINE (Hermite with the stored tangents).
* Keys: per frame, per bone, local translation (float) and rotation as a
  snorm16 quaternion, sign-normalised (`w >= 0`) after conversion to engine
  space. Animated scale is not representable in `AnimKey`; it is ignored with
  a warning (bind scale is used).
* Keyframe reduction (PROJECT_PLAN §15.4) is not possible with the v1 format,
  which stores every frame.

### 2.6 Hit boxes, attachments, events, bounds

* **Hit boxes** in the .gqc are model-space engine units at the bind pose,
  relative to the bone's bind origin. modelc transforms the 8 corners
  `origin + corner` by the bone's inverse bind matrix and stores their AABB
  in bone space. For axis-aligned binds (every current joint) that is exact;
  otherwise the box grows and modelc warns when its volume grows by more than
  30%.
* **Attachments** (`name bone offset [angles]`): position `origin + offset`
  in model space converted to bone space; rotation = inverse of the bone's
  bind rotation times the optional model-space `angles` (pitch yaw roll,
  `grim::angles_to_quat`), so at the bind pose an attachment's axes are the
  model axes.
* **Events**: clip index + frame (in output frames, i.e. 30 fps) + name,
  sorted by (clip, frame). A frame beyond the clip is an error.
* **Bounds**: after writing, modelc loads the result with `grim::Model`
  (full validation), samples every frame of every clip with the runtime
  (`sample_anim`, `compute_model_space`, `compute_skin_matrices`), skins every
  vertex with its two quantised weights, and patches the header's culling
  bounds to cover the bind pose and every animated pose.

### 2.7 Summary output (current content)

| Model | LOD0 / LOD1 / LOD2 (verts, tris) | Bones | Clips | Hit boxes | Attach. | Events | Bytes |
|---|---|---:|---:|---:|---:|---:|---:|
| characters/blockout | 1566/2116, 1070/1118, 532/458 | 20 | 7 | 16 | 6 | 6 | 188,720 |
| characters/covenant (hooded robe, long cloak) | 1884/2666, 1327/1544, 761/630 | 20 | 7 | 16 | 6 | 6 | 211,680 |
| characters/warden (pointed hat, mantle, cape) | 1730/2302, 1219/1324, 697/590 | 20 | 7 | 16 | 6 | 6 | 201,424 |
| characters/`<roster>` (ten models; [client.md §4.1](client.md#41-the-character-roster)) | LOD0 7,806–9,088 tris with the outline shell, LOD1 1,518–2,170, LOD2 584–914 | 25–34 | 7 | 16 | 6 | 6 | 374,272–455,296 |
| viewmodels/v_staff | 2392/2828 | 4 | 4 | 0 | 2 | 1 | 77,936 |
| viewmodels/`v_<item>` (sixteen models; [client.md §4.2](client.md#42-viewmodel-clips)) | 1,718–2,574 tris | 4–14 | 5–6 | 0 | 2 | 1–2 | 71,936–150,720 |
| props/crate | 24/12 | 0 | 0 | 0 | 0 | 0 | 816 |
| props/torch | 192/184 | 0 | 0 | 0 | 1 | 0 | 5,264 |

The roster characters and the item viewmodels are listed one by one in
[tools/content_gen/README.md](../../tools/content_gen/README.md). The
faction mages share the blockout's skeleton, clips, hit boxes,
attachments and events; their robes, cloaks and headgear are cloth sheets
skinned to the same bones (`tools/content_gen/assets/models.py`), so the
silhouette is a little larger than the hit boxes (the tip of the Warden's
hat stands 4 u above the head box) and cloth can pass through the floor in
the death clip. Blockout culling bounds `(-52.4, -35.8, 0) - (31.2, 35.8, 74.9)` (the death
clip lies down along -X; bind pose `(-5.1, -35.8, 0.1) - (7.7, 35.8, 72.2)`).
Each model compiles in < 20 ms; all 37 textures + the sky + 13 sprites in
about 1 s with `build_content.py -j 2` (total output 1.9 MB).

## 3. engine/anim

`#include "engine/anim/model.h"` / `"engine/anim/anim.h"`, namespace `grim`.

* `Model::load(std::span<const u8>, MemTag tag = MemTag::Models, u32 flags)`
  copies and validates a .gmdl: magic/version/flags, index size, counts vs
  `kMaxBones`/`kMaxLods`, every section inside the file (overflow-safe),
  every name NUL-terminated, mesh/LOD ranges, every index `< mesh.num_vertices`,
  vertex bones `< num_bones` and weights summing to 255, bone parents `-1 <=
  parent < index`, finite floats (bounds, quantisation, bind data, keys,
  hit boxes, attachments), clip frame counts/fps/data ranges, hit box bones
  and groups, attachment bones, event clip/frame. Corrupt data returns an
  error and leaves the model empty. `Model::load_file(vfs_path, ...)` reads
  through engine/fs first. `MODEL_LOAD_NO_GEOMETRY` skips vertices
  and indices (dedicated server); `release_geometry()` frees them after the
  GPU upload.
* Accessors: geometry spans (`vertices()`, `index_data()`, `index(i)`),
  meshes/LODs (`lod_meshes`, `select_lod(screen_fraction)`), dequantisation
  (`quantization()`, `vertex_position/normal/uv`, `decode_oct_normal`),
  `bounds()`, bones (`find_bone`, `bone_parent`, `inverse_bind` as `Mat4`,
  bind TRS), clips (`find_anim`, `anim_duration`, `anim_loops`,
  `anim_frame`), hit boxes, attachments (`find_attachment`), events
  (`event_id(i)` is the `StringId` of the name: `== "footstep"_sid`).
* `Pose` (local TRS, 48 bones), `pose_set_bind`,
  `sample_anim(model, clip, t, loop, pose[, mask])` (lerp translations,
  nlerp rotations between neighbouring frames; loop wraps at the duration,
  otherwise clamps), `blend_poses`, `blend_masked` with a `BoneMask`
  (`bone_mask_subtree(model, "spine")` for upper-body layers,
  `bone_mask_with_ancestors`, `bone_mask_hitboxes` for server-side partial
  evaluation of the ~15 hit box bones).
* `compute_model_space(model, pose, Mat4 out[] [, mask])`,
  `compute_skin_matrices(model, model_space, SkinMatrix out[])` (3x4
  row-major, 48 x 12 floats = the GPU uniform block), `skin_transform_point`.
* `attachment_transform(model, model_space, i)` -> model-space `Mat4`.
* `hitbox_obbs(model, model_space, entity, HitboxObb out[])`: world-space
  `{center, axes[3], half_extents}` (layout-compatible with
  `grim::Obb` in engine/collision) plus `group`, `bone`, `hitbox`.
* `anim_events_crossed(model, clip, t0, t1, loop, u32 out[])`: events whose
  time is in `[t0, t1)` (unwrapped clip times, once per loop cycle; a loop's
  last frame is the next cycle's frame 0), in time order.

Nothing in sampling, blending, matrices, hit boxes or events allocates.

## 4. Tests

* `tests/unit/texc`: BC1/BC3/BC4 encode + an independent reference decoder
  with PSNR bounds (also on content textures: 42-44 dB for the placeholder
  set), mip chain sizes, NPOT resize and size clamp, gamma-correct and
  premultiplied filtering, palette colour counts and quality, alpha coverage
  preservation (thin twigs: plain mips lose ~45% coverage by mip 2, texc keeps
  it within 0.06), the cube map orientation test (§1.3), header fields and
  format choice, CLI exit codes.
* `tests/unit/modelc`: a synthetic three-joint skinned bar (joints listed out
  of order, rotated binds, LINEAR/STEP/CUBICSPLINE clips) checks axis
  conversion, weight renormalisation, bind-pose skinning, clip sampling against
  glTF-space references, hit box round trips and the inflation warning,
  attachments, events, embedded vs external buffers (identical output),
  rigid props, error paths, the content models and random corruption of a
  compiled model.
* `tests/unit/anim`: a hand-written .gmdl (independent of modelc) for
  sampling, blending, masks, matrices, attachments, OBBs, events, structural
  corruption, every truncation and 3,000 random bit-flip trials (ASan/UBSan
  clean).
