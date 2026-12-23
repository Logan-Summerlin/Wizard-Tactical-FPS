# Content formats

| | |
|---|---|
| **Status** | v1 (2026-12-14), describes format version 1 of every file |
| **Owners** | Technical director (format contracts); tools engineer (writers); module owners (readers) |
| **Source of truth** | The headers in [`engine/formats/`](../../engine/formats/): `gbsp.h`, `gpk.h`, `gtex.h`, `gmdl.h`. This document explains them; if the two disagree, the header wins and this document is fixed. GDF syntax: [`engine/core/gdf.h`](../../engine/core/gdf.h) |
| **Decisions** | [ADR-0005](../adr/ADR-0005-bsp-pvs-lightmaps.md) (maps and the bridge), [ADR-0013](../adr/ADR-0013-content-formats-and-packs.md) (textures, models, packs, content build) |

## 1. Overview

| File | Contents | Written by | Read by | Magic |
|---|---|---|---|---|
| `.gbsp` | Compiled map: geometry, BSP, PVS, collision, lightmaps, light grid, entities | `grimc` | `engine/bsp` (render, collision, server relevancy) | `GBSP` |
| `.gpk` | Pack of files with a hashed table of contents | `pakc` | `engine/fs` | `GPK1` |
| `.gtex` | Texture or cube map with mips, block-compressed | `texc` | `engine/render` | `GTEX` |
| `.gmdl` | Model: quantised meshes, LODs, skeleton, animations, hitboxes, attachments, events | `modelc` | `engine/anim`, `engine/render` | `GMDL` |
| `.map` | Level source (Valve 220), from TrenchBroom | level designers | `grimc` | text |
| `.gqc` | Model compile sidecar (GDF) next to a glTF file | artists / `content_gen` | `modelc` | text |
| `*.gdf` | Definitions: materials, sprites, sounds, items, archetypes, modes, … | designers / `content_gen` | game and engine loaders | text |

**Rules shared by every binary format**

* Little-endian. Every struct is plain old data with explicit padding and no
  pointers; files are read by copying or mapping structs directly, after
  validation.
* A header starts with a four-character magic (stored as a little-endian
  `uint32_t`, so the bytes on disk spell the name) and a `uint32_t` version.
  **Readers reject any other version.** A layout change bumps the version, and
  the tools rebuild all content; there is no in-place migration.
* Every offset and count from a file is untrusted: readers bounds-check offsets,
  sizes, counts and every cross-index before use (§4.1, §17), and the parsers
  are fuzzed.
* Hashes are xxHash64 (seed 0) unless stated otherwise.
* World units are inches; axes are +X forward, +Y left, +Z up
  ([architecture.md §5](architecture.md#5-coordinate-system-and-units)).

## 2. `.gbsp`: compiled maps

### 2.1 Header (216 bytes)

| Field | Type | Meaning |
|---|---|---|
| `magic` | u32 | `0x50534247` ("GBSP") |
| `version` | u32 | 1 |
| `flags` | u32 | `kHeaderHasVis` (the visibility lump holds a real PVS), `kHeaderHasColorLight` (lightmaps came from coloured data), `kHeaderFromBridge` (converted from ericw-tools BSP2) |
| `lump_count` | u32 | 16 (`kLumpCount`) |
| `lumps[16]` | {u32 offset, u32 size} | Byte offset from the start of the file and byte size of each lump; every lump starts at a 16-byte aligned offset |
| `source_checksum` | u64 | xxh64 of the source `.bsp` (bridge) or `.map` (native compiler) |
| `source_name` | char[64] | Map name, NUL-terminated (`gb_sandbox`) |

Conventions: planes satisfy `dot(normal, p) == dist`, "front" is `dot > dist`.
Cross-lump indices are `u32`, with `kNone = 0xFFFFFFFF` for "none".

### 2.2 Lumps

| # | Lump | Element | Size | Notes |
|---:|---|---|---:|---|
| 0 | Entities | `char[]` | — | Quake-style entity text `{ "key" "value" }`, NUL-terminated |
| 1 | Planes | `Plane` | 20 | `normal[3]`, `dist`, `type` (0/1/2 axial X/Y/Z, 3 non-axial) |
| 2 | Materials | `Material` | 72 | `name[64]` (as authored, lower case), texture `width`/`height` (u16), `flags` |
| 3 | Vertices | `Vertex` | 40 | `pos[3]`, `uv[2]` (already normalised by the material size), `lm_uv[2]` (normalised to the face's lightmap page), `normal[3]`. One vertex buffer for the whole map, all models |
| 4 | Indices | `u32` | 4 | Triangle list, absolute into Vertices |
| 5 | Faces | `Face` | 136 | Section 2.3 |
| 6 | Nodes | `Node` | 36 | World BSP tree (model 0): `plane`, `children[2]` (front, back), bounds |
| 7 | Leafs | `Leaf` | 40 | `contents`, `cluster`, bounds, `first_leaf_face`, `num_leaf_faces` |
| 8 | LeafFaces | `u32` | 4 | Face indices referenced by leafs |
| 9 | Visibility | `VisHeader` + data | 8 + … | Section 2.4 |
| 10 | Models | `Model` | 56 | 0 = world, N = brush entity `*N`: bounds, rotation `origin`, face range, brush range, `head_node` (world only; −1 otherwise) |
| 11 | Brushes | `Brush` | 40 | Convex collision brushes, grouped per model: side range, `contents`, bounds |
| 12 | BrushSides | `BrushSide` | 8 | `plane` (the brush is on its back side), `flags` (`kSideBevel`) |
| 13 | LightmapPages | `LightmapPage` | 8 | `width`, `height` (u16), `flags` (`kPageDynamic`) |
| 14 | Lightmaps | `u8[]` | — | RGB luxel samples (section 2.5) |
| 15 | LightGrid | `LightGridHeader` + `LightGridCell[]` | 40 + 8 each | Section 2.6 |
| 16 | NavMesh | `NavMeshHeader` + one Detour tile | 64 + … | Format version 2 (MVP M5): the navmesh grimc bakes for the project's agent; empty = none. engine/nav validates the tile before Detour reads it ([nav.md](nav.md)) |

### 2.3 Faces

| Field | Meaning |
|---|---|
| `first_index`, `num_indices` | Triangles in Indices (a multiple of 3) |
| `first_vertex`, `num_vertices` | The face's vertices, contiguous in Vertices |
| `plane`, `material` | Indices into Planes and Materials |
| `flags` | `kFaceSky`, `kFaceLiquid`, `kFaceNoDraw`, `kFaceAlphaTest`, `kFaceNoLight` (no lightmap: fullbright, sky, liquids) |
| `lm_page` | Lightmap page, −1 if unlit |
| `lm_x`, `lm_y`, `lm_w`, `lm_h` | The face's luxel block inside its page (top-left, excluding padding) and its size |
| `lm_offset` | Byte offset into the Lightmaps lump of the face's first style layer, `kNone` if unlit |
| `styles[4]` | Light style of each lightmap layer; 255 (`kStyleUnused`) means the layer is absent |
| `mins`, `maxs` | World-space bounds |
| `tex_vecs[2][4]` | World position → texture UV: `u = dot(p, tex_vecs[0].xyz) + tex_vecs[0].w` (already normalised) |
| `lm_vecs[2][4]` | World position → lightmap page UV (0..1), valid when `lm_page ≥ 0` |

Material name prefixes and flags: `sky` → `kMatSky`, `*` → `kMatLiquid`,
`{` → `kMatAlphaTest`, tool textures (`clip`, `skip`, `hint`, `trigger`,
`origin`, `nodraw`) → `kMatNoDraw`, `+0`..`+9` → `kMatAnimated`;
`kMatFullbright` comes from the material definition.

### 2.4 BSP tree and visibility

* `Node::children[i] ≥ 0` is a node index; `< 0` is leaf `−(children[i] + 1)`.
  Child 0 is the front side.
* **Leaf 0** is the shared outside/solid leaf, as in Quake. A leaf's `cluster`
  is its PVS row, −1 for solid or outside leafs. Leafs that see the same
  share a cluster.
* **PVS:** `num_clusters` rows of `row_bytes = (num_clusters + 7) / 8` bytes;
  bit *c* of a decompressed row means cluster *c* is potentially visible. After
  the 8-byte `VisHeader` come `u32 row_offsets[num_clusters]` (relative to the
  lump start) and the compressed rows. Rows use Quake's run-length scheme: a
  zero byte is followed by a count byte giving the number of zero bytes to
  emit; any other byte is copied. Without `kHeaderHasVis`, every cluster sees
  every other one.
* The same PVS drives rendering and server relevancy (§8.8).

### 2.5 Lightmaps

* A lit face has one layer per used entry of `styles[]`. Each layer is
  `lm_w × lm_h × 3` bytes (RGB); layers are consecutive starting at
  `lm_offset`, in `styles[]` order.
* **Encoding:** byte value / 128 (`kLuxelOne`) is linear light, so 255 is about
  2× overbright. The GPU-side page encoding (for example RGBM, PROJECT_PLAN §6.4)
  is the renderer's choice and not part of the file.
* **Pages:** faces are packed into pages (default 1,024 × 1,024 luxels, padding
  around each block). Faces that use only static lighting live on static pages,
  uploaded once. Faces with animated light styles live on pages flagged
  `kPageDynamic`, which the renderer recomposites at 10 Hz from the style layers
  and the current style values, re-uploading only what changed.
* Light style values come from `content/defs/lightstyles.gdf` (letters `a`–`z`
  at 10 Hz, `(letter − 'a') / 12`; styles 32–63 are switchable lights).

### 2.6 Light grid

* `LightGridHeader`: `origin[3]`, `cell_size[3]` (default 64, 64, 128),
  `dims[3]`. Cell (x, y, z) has its centre at `origin + (x, y, z) × cell_size`.
* `LightGridCell` (8 bytes): `ambient[3]` and `directed[3]` (byte / 128 =
  linear light) and the direction *toward* the dominant light, as
  `dir_lat = round(acos(z) / π × 255)` (0 = straight up) and
  `dir_lon = round((atan2(y, x) + π) / 2π × 255) & 255`. Decode with
  `lat = dir_lat / 255 × π`, `lon = dir_lon / 255 × 2π − π`,
  `dir = (sin lat cos lon, sin lat sin lon, cos lat)`.
* Characters, minions, props and dropped items sample it (trilinear between
  cells) for ambient plus wrapped-Lambert directional lighting (§6.4, §6.6).
* With the Phase 1 bridge the grid is computed by `grimc` from the map's light
  entities, not taken from ericw-tools.

### 2.7 Collision

* A brush is the intersection of the back half-spaces of its sides' planes.
  Brushes carry **axial bevel planes** (sides flagged `kSideBevel`) so that
  axis-aligned box sweeps are exact against brush edges and corners.
* `Brush::contents` is a bitmask shared by collision, pmove, render and gameplay:

| Bit | Name | Meaning |
|---|---|---|
| 0 | `kContentsSolid` | World solid |
| 1–3 | `kContentsWater`, `Slime`, `Lava` | Liquids |
| 4 | `kContentsSky` | Sky |
| 5 | `kContentsLadder` | `func_ladder` / `func_ivy` |
| 6 | `kContentsPlayerClip` | `clip` brushes: block players and minions, not spells |
| 7 | `kContentsMonsterClip` | Blocks minions |
| 8 | `kContentsTrigger` | Trigger volumes |
| 9 | `kContentsNexus` | `func_nexus` (plant zones) |
| 10 | `kContentsBuyZone` | `func_buyzone` |
| 11 | `kContentsDetail` | Informational |

Masks: `kMaskPlayerSolid = Solid | PlayerClip`, `kMaskShot = Solid`,
`kMaskLiquid = Water | Slime | Lava`.

### 2.8 Open points in the `.gbsp` contract

Two orderings are not stated in `gbsp.h` yet. Readers and `grimc` must agree,
so the header should say it explicitly (proposal in brackets):

* The luxel order inside a lightmap layer (row-major, `lm_w` luxels per row,
  top row first, matching the block's placement in its page).
* The cell order of the light grid (x fastest, then y, then z:
  `index = x + dims.x × (y + dims.y × z)`).

## 3. `.gpk`: packs

### 3.1 Layout

```text
Header            48 bytes
TocEntry[count]   40 bytes each, sorted by path_hash ascending
names             NUL-terminated normalised paths
data              file blobs, each 16-byte aligned, LZ4 block or stored
```

| Header field | Type | Meaning |
|---|---|---|
| `magic` | u32 | `0x314B5047` ("GPK1") |
| `version` | u32 | 1 |
| `file_count` | u32 | Number of entries |
| `flags` | u32 | Reserved, 0 |
| `toc_offset`, `names_offset`, `names_size` | u64 | Locations of the TOC and the names block |
| `manifest_checksum` | u64 | xxh64 of the TOC bytes (`file_count × 40` bytes) |

| TocEntry field | Type | Meaning |
|---|---|---|
| `path_hash` | u64 | xxh64 of the normalised path |
| `data_offset` | u64 | From the start of the pack |
| `content_hash` | u64 | xxh64 of the uncompressed bytes |
| `stored_size` | u32 | Bytes on disk |
| `size` | u32 | Uncompressed bytes |
| `name_offset` | u32 | Into the names block |
| `flags` | u32 | `kEntryLz4`: the data is one LZ4 block of `stored_size` bytes |

### 3.2 Paths, lookup and compression

* **Normalisation** (`fs::normalize_path`): lower case, `/` separators, no
  leading `./` or `/`, no `..` segments. `textures/gb_floor.gtex`.
* **Lookup:** normalise, hash, binary-search the TOC by `path_hash`, then compare
  the stored name (two paths with the same hash must never be confused). `pakc`
  refuses to build a pack with a hash collision.
* **Compression:** `pakc` compresses each file as one whole-file LZ4 block with
  LZ4-HC and keeps the compressed form only if it is smaller; readers use
  `LZ4_decompress_safe` with the known `size`. Whole-file blocks suit the "load
  everything at map start, read sequentially" model on slow HDD and eMMC storage.
* **Search order:** loose files in the base directory, then `*.gpk` packs in it,
  then the user directory; later entries override earlier ones
  ([architecture.md §6](architecture.md#6-runtime-directories-and-content-flow)).
* **`sv_pure`:** the server sends the `manifest_checksum` of each of its packs in
  the gamestate; a client whose packs differ (modified textures, models, sounds
  or shaders) is refused (§5.8). Dev builds may verify `content_hash` on load.

## 4. `.gtex`: textures

### 4.1 Layout

```text
Header (28 bytes)
for face in [0, face_count):        1, or 6 for cube maps
  for mip in [0, mip_count):        largest first
    u32 byte_size
    u8  data[byte_size]             rows top first; 4x4 blocks for BC formats
```

| Header field | Type | Meaning |
|---|---|---|
| `magic`, `version` | u32 | `0x58455447` ("GTEX"), 1 |
| `width`, `height` | u16 | Size of mip 0 |
| `format` | u8 | Section 4.2 |
| `mip_count` | u8 | ≥ 1 |
| `face_count` | u8 | 1, or 6 with `kFlagCubemap` |
| `reserved` | u8 | 0 |
| `flags` | u32 | `kFlagAlphaTest` (`{` textures), `kFlagCubemap`, `kFlagFullbright`, `kFlagSrgb` (informational: Grimoire renders in gamma space), `kFlagNoMips`, `kFlagPalettized` (quantised to 256 colours) |
| `source_width`, `source_height` | u32 | Authored size before downsampling (UVs normalise by `width`/`height`) |

### 4.2 Pixel formats

| Value | Format | Bytes | Used for |
|---:|---|---|---|
| 0 | RGBA8 | 4 per texel | Uncompressed output on request, UI |
| 1 | BC1 | 8 per 4×4 block | Opaque colour (1-bit alpha allowed) |
| 2 | BC3 | 16 per 4×4 block | Colour with alpha |
| 3 | BC4 | 8 per 4×4 block | Single channel: detail and mask maps |
| 4 | R8 | 1 per texel | Uncompressed single channel |

Mip *m* is `max(1, width >> m)` by `max(1, height >> m)`; a block-compressed mip
is `ceil(w / 4) × ceil(h / 4)` blocks. `texc` builds mips with gamma-correct,
palette-aware filtering and compresses with rgbcx; renderers without BC support
decode to RGBA8 at load.

**Cube maps** store faces in the order +X, −X, +Y, −Y, +Z, −Z of the **engine**
axes (forward, back, left, right, up, down). `tools/build_content.py` maps sky
images `<name>_ft, _bk, _lf, _rt, _up, _dn` to those faces; the renderer remaps
them to the graphics API's cube convention.

## 5. `.gmdl`: models

### 5.1 Layout

A 160-byte header with counts and section offsets; each section starts at the
offset given in the header, 16-byte aligned.

| Section | Element | Size | Count field |
|---|---|---:|---|
| Vertices | `Vertex` | 20 | `num_vertices` |
| Indices | u16 if `index_size == 2`, else u32 | 2 or 4 | `num_indices` |
| Meshes | `Mesh` | 80 | `num_meshes` |
| LODs | `Lod` | 16 | `num_lods` (1–3) |
| Bones | `Bone` | 124 | `num_bones` (0 for rigid models, ≤ 48) |
| Anims | `Anim` | 48 | `num_anims` |
| Anim data | `AnimKey` | 20 | `anim_data_size` bytes |
| Hitboxes | `Hitbox` | 32 | `num_hitboxes` |
| Attachments | `Attachment` | 64 | `num_attachments` |
| Events | `Event` | 40 | `num_events` |

Header extras: `flags` (`kFlagSkinned`), model `bounds_min/max`, and the
dequantisation constants `pos_scale/pos_offset` and `uv_scale/uv_offset`.

### 5.2 Vertices and meshes

* `position = q / 65535 × pos_scale + pos_offset` per axis (16-bit, inside the
  model bounds); `uv = q / 65535 × uv_scale + uv_offset`.
* `normal_oct` is an octahedral unit vector in snorm16.
* Skinning: `bones[2]` and `weights[2]` with `weights[0] + weights[1] == 255`;
  at most 48 bones per model, skinned on the GPU with 3×4 matrices in one
  uniform block (§6.6).
* `Mesh`: an index range, `base_vertex` (added to every index), vertex count and a
  `material[64]` name (`models/staff_storm`). `Lod`: a mesh range and
  `min_screen_height`.

**LOD selection needs a decision.** `gmdl.h` says "use this LOD while the
projected height fraction ≥ `min_screen_height` (LOD0: 0)". Read literally,
LOD0 (threshold 0) always qualifies. The `.gqc` files written so far give
thresholds that decrease with the LOD index (LOD1 0.25, LOD2 0.1), which fits
"use LOD *i* once the fraction drops below its threshold". `modelc` and the
renderer must agree on one rule and `gmdl.h` must state it.

### 5.3 Skeleton and animation

* `Bone`: `name[32]`, `parent` (−1 for roots; parents always precede
  children), the local bind pose (translation, quaternion x y z w, scale) and
  `inverse_bind` (model space → bone space, row-major 3×4).
* `Anim`: `name[32]`, `num_frames`, `fps` (default 30), `flags` (`kAnimLoop`),
  `data_offset`. Its keys are `num_frames × num_bones` `AnimKey` records,
  frame-major, at `ofs_anim_data + data_offset`.
* `AnimKey`: local translation (float[3]) and rotation (snorm16 quaternion). Scale
  is not animated.

### 5.4 Hitboxes, attachments and events

* `Hitbox`: `bone`, `group`, `mins`, `maxs` (an oriented box in bone space).
  Hitboxes never change with LOD. Groups and their damage multipliers (§9.6):

| Value | Group | Multiplier |
|---:|---|---|
| 0 | Generic | ×1.0 |
| 1 | Head | per item (×4 bolts and arrows, ×3 darts, shards and crossbow bolts, ×1.5 beams and cones) |
| 2 | Chest | ×1.0 |
| 3 | Stomach | ×1.25 |
| 4 | Arm | ×1.0 |
| 5 | Leg | ×0.75 |

* `Attachment`: `name[32]` (`focus_tip`, `hand_r`), `bone`, translation and
  rotation in bone space.
* `Event`: `anim`, `frame`, `name[32]` (`footstep`, `cast_release`), fired when
  playback crosses the frame.

## 6. The map bridge: `.map`, WAD2 and ericw-tools

Phase 1 compiles maps with ericw-tools v0.18.1 as **separate processes** (GPL,
never linked) and converts the result to `.gbsp`
([architecture.md §7](architecture.md#7-map-pipeline-phase-1-bridge-adr-0005),
[ADR-0005](../adr/ADR-0005-bsp-pvs-lightmaps.md)). This bridge is the map
pipeline for 1.0: a native compiler is not scheduled
([ADR-0018](../adr/ADR-0018-roadmap-scope.md) lists what would bring it back).

**Source.** TrenchBroom saves `.map` files in the Valve 220 format with the FGD
and game configuration in `editor/trenchbroom/`.

**Texture names (bridge rule).** At most **15 characters** (the WAD2/miptex name
field is 16 bytes with its terminator), lower case, **flat namespace** (no
directories). Prefixes: `sky` sky, `*` liquid, `{` alpha-tested, `+0`..`+9`
animated frames; tool textures `clip`, `skip`, `hint`, `trigger`, `origin`,
`nodraw`. A liquid keeps `*` in the map but not on disk (`*` is not a legal
Windows file name character): `*water1` is `content/textures/water1.png`.

**Steps** (`grimc` bridge mode):

1. Write a temporary copy of the `.map`: inject the `_wad` key and translate
   Grimoire entities into the keys ericw-tools understands (for example
   `light_environment` → `_sunlight` keys, `light_spot` → `light` with `_cone`).
2. Write a **names-only WAD2**: one miptex entry per texture name with its size
   (from `content/textures`), so texture names and sizes survive compilation
   without embedding pixels.
3. Run `qbsp -bsp2 -notex`, then `vis`, then `light -bspxlit -extra4 -bounce`
   (coloured light in the BSPX `RGBLIGHTING` lump, 4×4 supersampling, bounced
   light). A `.lit` file is used if `RGBLIGHTING` is missing.
4. Convert BSP2 + BSPX (+ `.lit`) + the `.map` brushes into `.gbsp`:
   triangulated faces in one vertex and index buffer, lightmaps repacked into
   static and dynamic pages, the PVS, materials (from `materials.gdf`), the
   entity text, collision brushes with axial bevels and a light grid computed
   from the light entities. The header gets `kHeaderFromBridge`.

**Collision brushes come from the `.map` source**, because ericw-tools v0.18.1
writes an empty BSPX `BRUSHLIST` even with `-wrbrushes`. Brush entities are
paired with the BSP's sub-models (`*1`, `*2`, …) by entity order: the *n*-th
brush entity that `qbsp` turns into a sub-model is model `*n` (entities merged
into the world, such as `func_group` and `func_detail`, are skipped), and the
pairing is checked by comparing bounds.

`tools/build_content.py --fast` runs reduced-quality `vis` and light for gray-box
iteration (§14.5 `-fast`).

## 7. GDF definitions

GDF (Grimoire Definition Format) is the text format for every definition file.
The parser is `engine/core/gdf.h`; its header comment is the specification.
In short:

* A **statement** is a key followed by values up to the end of the line.
  Quoted strings are single tokens; `//` and `/* */` are comments; keys are
  case-sensitive.
* A statement may end with `{` to open a block of child statements
  (`item stormcaller_staff {`); `[ … ]` attaches a flat list of tokens
  (`on_hit [ status shock 0.10  decal scorch ]`).
* **Single-line block rule:** inside a block written on one line, every
  unquoted word after the first value starts a new key, so
  `resource { type charges   charges 30   reserve 90 }` holds three statements.
  Numbers and quoted strings are always values.
* Accessors return defaults for missing or malformed values; nesting depth is
  limited to 64.

| File | Defines |
|---|---|
| `content/defs/materials.gdf` | World materials (7.3) |
| `content/defs/surfaces.gdf` | Surface types: footsteps, impacts, decals, penetration resistance |
| `content/defs/lightstyles.gdf` | Light style patterns and switchable-style range |
| `content/defs/items.gdf` | The arsenal ([spell-list-v1.md](spell-list-v1.md)), checked against `tools/design/arsenal.csv` |
| `content/defs/archetypes.gdf` | Archetypes, passives, signatures ([archetypes.md](archetypes.md)) |
| `content/defs/economy.gdf` | Round economy ([economy.md](economy.md)) |
| `content/defs/modes.gdf` | Modes, Spellbook page costs and default books ([modes.md](modes.md)) |
| `content/sprites/sprites.gdf` | Sprites (7.2) |
| `content/sounds/sounds.gdf` | Sounds (7.4) |
| `content/models/**/<name>.gqc` | Model compile sidecars (7.1) |

### 7.1 `.gqc`: model compile sidecar

One `.gqc` next to each glTF 2.0 source; `modelc` reads both and writes `.gmdl`.

```text
model blockout {
    source "models/characters/blockout.gltf"
    scale 39.3701                       // glTF metres -> engine inches
    lod 0 "Body_LOD0"
    lod 1 "Body_LOD1" 0.25
    lod 2 "Body_LOD2" 0.1
    anim idle loop
    anim cast
    hitbox { bone head  group head  mins -4.2 -4 -4.5  maxs 4.5 4 8.2 }
    attachment { name focus  bone hand_r  offset 0 -3.2 -0.6 }
    event { anim cast  frame 6  name cast_release }
}
```

| Statement | Meaning |
|---|---|
| `model <name> { … }` | One model; `<name>` names the output |
| `source "<path>"` | glTF file, relative to `content/` |
| `scale <f>` | Uniform scale applied on import (39.3701 converts metres to inches); `modelc` also converts glTF axes to engine axes |
| `lod <index> "<mesh>" [<screen height>]` | glTF mesh used for LOD *index* (0–2) and its switch threshold (see the open point in 5.2) |
| `anim <name> [loop]` | A glTF animation to import, sampled at 30 fps; `loop` sets `kAnimLoop` |
| `hitbox { bone group mins maxs }` | Hit box on a bone; `group` is `head`, `chest`, `stomach`, `arm`, `leg` or `generic`; mins/maxs in engine units and axes from the bone's bind-pose origin; `modelc` converts to bone space |
| `attachment { name bone offset }` | Named attachment point, offset like hit boxes |
| `event { anim frame name }` | Animation event marker |

Viewmodels have no hit boxes; characters must cover head, chest, stomach, arms
and legs, and hit boxes never depend on the LOD.

### 7.2 `sprites.gdf`

```text
sprite explosion_fire {
    texture      "sprites/explosion_fire"   // relative to content/, no extension
    frames       16
    columns      4                          // frames are row-major from the top-left
    rows         4
    frame_size   64 64
    fps          24                         // 0 = static, or a random variant per particle
    loop         false
    render       additive                   // additive | alpha | alphatest | glow
    orientation  facing                     // facing | axial
    usage        effect                     // effect | particle | beam | decal | hud
}
```

Additive and glow sprites are drawn on black (alpha = intensity); white sprites
are tinted at run time.

### 7.3 `materials.gdf`

```text
material "stone_brick1" {
    albedo          "textures/stone_brick1"   // relative to the base dir, no extension
    surface         stone                     // surfaces.gdf: footsteps, impacts, penetration
    detail          "textures/detail_grain"   // optional, Medium preset and up
    detail_scale    8                         // detail repeats per albedo repeat
    flags           fullbright                // optional: alphatest | fullbright | nodraw | sky | liquid
    lightmap_scale  16                        // units per luxel: 8 hero, 32 vast surfaces
}
```

The material name is the map texture name (bridge rule). Prefix conventions are
recognised without an entry. PROJECT_PLAN §6.5 also plans `normal` (High preset,
dynamic lights) and `multipurpose` (reflection, self-illumination, team mask,
detail mask) keys, added when the renderer supports them.

### 7.4 `sounds.gdf`

```text
sound "spells/storm_cast" { file "sounds/spells/storm_cast.wav"  volume 0.69  loop false  audible 2600  class spell  priority 9 }
```

| Key | Meaning |
|---|---|
| `file` | 16-bit PCM mono WAV, 44,100 Hz (some 22,050 Hz for period crunch), peak −1 dBFS |
| `volume` | Linear gain to the sound's loudness target |
| `loop` | The whole file loops |
| `audible` | Maximum audible distance in units; 0 = 2D (UI) |
| `class` | `footstep`, `spell`, `world`, `ui`, `voice` (attenuation curve and mixing group) |
| `priority` | 0–10; lower priorities are stolen first when voices run out |

Far layers are separate sound entries (`spells/storm_cast_far`) referenced by
the item's `cast_sound { … far_layer … }`. A sound compiler (`sndc`: IMA-ADPCM
and Ogg Vorbis outputs, §12.3) is not scheduled; it is built when the audio
memory budget needs it (PROJECT_PLAN §19.4).
