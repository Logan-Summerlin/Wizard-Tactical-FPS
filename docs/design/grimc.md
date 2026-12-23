# grimc and engine/bsp: the Phase 1 map pipeline

| | |
|---|---|
| **Status** | Phase 1 (2026-12-14): ericw-tools bridge + `.gbsp` runtime |
| **Code** | `engine/bsp/` (runtime, `grim_bsp`), `tools/grimc/` (`grimc`, `grimc_lib`) |
| **Tests** | `tests/unit/bsp/` (`grim_tests_bsp`), `tests/unit/grimc/` (`grim_tests_grimc`), fixtures in `tests/data/maps/` |
| **Contracts** | [`engine/formats/gbsp.h`](../../engine/formats/gbsp.h), [formats.md §2, §6](formats.md), [ADR-0005](../adr/ADR-0005-bsp-pvs-lightmaps.md), [architecture.md §7](architecture.md#7-map-pipeline-phase-1-bridge-adr-0005), [mapgen README](../../tools/content_gen/mapgen/README.md) (bridge translation table) |

```text
content/maps/x.map ──grimc bridge──▶ <work>/x/{x.map, grim_bridge.wad}
                                      qbsp -bsp2 -notex ; vis ; light -bspxlit -extra4 -bounce
                                      <work>/x/x.bsp (+ BSPX RGBLIGHTING)
                     ──convert──────▶ base/maps/x.gbsp ──engine/bsp BspMap::load──▶ render / collision / server
```

## 1. Command line

```text
grimc bridge <map.map> -o <out.gbsp> --textures <content/textures> --ericw <dir>
             [--work <dir>] [--materials <gdf>] [--fast] [--keep] [--lit]
             [--threads N] [--allow-warnings] [--no-light-grid] [--reuse]
grimc convert --bsp <x.bsp> --map <x.map> [--lit <x.lit>] --textures <dir> -o <out.gbsp>
             [--materials <gdf>] [--threads N] [--no-light-grid]
grimc info <file.gbsp>
grimc validate <file.gbsp> [--max-dark-percent P] [--schema <entities.gdf>]
grimc entities --schema <entities.gdf> <file.map|file.gbsp>... [--werror]
```

`entities` checks map sources (before compilation) or compiled maps against a
project's entity schema and prints `path:line: error|warning: class: key:
message` ([entity-schema.md](entity-schema.md) §2 lists the rules);
`build_content.py` runs it with `--werror` before ericw-tools.

Exit status: 0 success, 1 failure, 2 usage error.

* `--work` defaults to `<temp>/grimc_work`; each map uses `<work>/<name>/`
  (stale `.bsp/.prt/.pts/.lit/.log` of that name are removed first).
* `--materials` defaults to `<textures>/../defs/materials.gdf` (i.e.
  `content/defs/materials.gdf`); a missing file is not an error.
* `--fast`: `vis -fast` and `light -bspxlit` only (no `-extra4 -bounce`).
* `--keep` keeps `.prt` and `.lit` (always kept: `.bsp`, `.map`, `.wad`,
  `.log`, `.pts`). `--lit` also runs light with `-lit` (writes `<name>.lit`,
  used to produce the test fixture).
* `--threads N` is passed to `vis` and `light` (`-threads N`) and used for
  the light grid (0 = all cores).
* `--allow-warnings` turns unexpected tool warnings into warnings instead of
  a failure.
* `--reuse` skips the steps whose input did not change since the last compile
  in the same `--work` directory (§2.1). `tools/ci/map_report.py` and
  `tools/build_content.py` use it (`--full` and `--force` turn it off); a
  build in a clean directory, as CI's, compiles everything.

Example (what `tools/build_content.py` should run):

```text
grimc bridge content/maps/ashford_gb.map -o build/base/maps/ashford_gb.gbsp \
    --textures content/textures --ericw tools/bin/ericw-tools --work build/work
```

## 2. Bridge steps

The C++ bridge implements the same behaviour as the Python reference
`tools/content_gen/bridge_check.py` and the table in the mapgen README:

1. **Parse** the `.map` (`map_file.h`): Valve 220 **and** Quake standard
   faces (`( p0 ) ( p1 ) ( p2 ) tex [ u ] [ v ] rot sx sy` or
   `tex xoff yoff rot sx sy`, optional trailing Quake 2 numbers). Texture
   names are whitespace-separated words (`{grate1`, `*water1` are plain
   names). Point text and everything after the texture are kept verbatim so
   the copy only differs where the bridge edits it. Patches and brush
   primitives are rejected. Errors are `file:line: what`.
2. **Translate** a copy for ericw-tools (`bridge_translate.h`): `"_wad"
   "grim_bridge.wad"` (and `wad` removed); `light_environment` (at most one,
   point entity) → worldspawn `_sunlight` (from `_light` `n` or `r g b n`,
   default 200), `_sun_mangle "yaw pitch 0"` (from `mangle`, else `angle`
   (0) and `pitch` (−90)), `_sunlight_color` (`_color` or the Source-style
   colour), `_sunlight2` (`_ambient`), `_sunlight2_color`,
   `_sunlight_penumbra`; `light_spot` → `light`, its `angle` dropped,
   `_cone` (40) → `angle`, `mangle` default `0 -90 0`;
   `light_style_controller` dropped; bare liquid names → `*` names (a
   material `*x` in materials.gdf makes `x` an alias). Names are validated
   (≤ 15 chars, lower case, no spaces).
3. **WAD2** (`build_names_only_wad`): `"WAD2"`, count, directory offset; one
   40-byte miptex header (`name[16]`, width, height, 4 zero offsets) per
   texture used plus all tool textures; directory entries type `0x44`.
   Sizes come from `content/textures/<stem>.png` (header only, stb_image;
   `*` dropped from the stem), unknown textures are 64×64 with a warning.
4. **Run** `qbsp -bsp2 -notex -wadpath <work> <work>/<name>.map`, `vis`,
   `light` as child processes (`process_posix.cpp`: fork/execve with a pipe;
   `process_win32.cpp`: CreateProcess) in `<work>`, with
   `LD_LIBRARY_PATH=<ericw>` on Linux. All output goes to
   `<work>/<name>.log` (rewritten after each step, so it replaces qbsp's own
   log with the full transcript).
5. **Fail** on a non-zero exit, a leak (`<name>.pts` exists or the qbsp
   output says `Reached occupant` / `Leak file written` / `LEAK`; the message
   names the pointfile to load in TrenchBroom), and on `WARNING` lines (qbsp)
   or `WARNING`/`ERROR`/`Error` lines (vis, light) except the harmless qbsp
   ones (`Multiple info_player_start entities`, `No info_player_coop/
   deathmatch`).
6. **Convert** (section 3). `RGBLIGHTING` from BSPX, else `<name>.lit`, else
   grayscale (replicated to RGB, with a warning).

### 2.1 Reusing the last compile (`--reuse`)

`compile_cache.h`. qbsp and vis read the brushes, light reads the brushes and
the lights; every other entity only ends in the entity text of the `.gbsp`,
which the conversion takes from the source map. A compile with `--reuse`
leaves `<work>/<name>/<name>.record`: a hash of what qbsp and vis read, a hash
of what light read (each with the tools' own files and options) and the
origins of the point entities.

| What changed | What runs |
|---|---|
| nothing, or spawns, hints, sites' settings, items, sounds | the conversion (a few seconds) |
| lights, what they aim at, the sun and worldspawn's lighting keys | `qbsp -onlyents` (new entity text in the kept `.bsp`), light, the conversion |
| a brush, a brush entity, a texture's size, an option, an ericw-tools file | everything |

A point entity at a new place inside something solid (or out in the void)
compiles everything, so that a leak is still found. A failed or interrupted
compile leaves no record. The `.gbsp` is the one a full compile writes, but
for the checksum of the `.bsp` in its header (`compile_cache_test.cpp`; with
several threads two full compiles already differ in the last bit of a few
luxels, because light adds the bounces in the order its threads finish).

### 2.2 What the errors say

`compile_advice.h` turns the usual failures into the brush, light or entity at
fault, with its bounds, texture and line in the `.map`:

| Failure | What grimc adds |
|---|---|
| A light inside a solid brush (light: "couldn't nudge light in solid") | checked before qbsp: the light, its line, the brush it is in |
| "Too many light styles on a face" | one line per brush, with the light styles near it and how far they are: a face holds style 0 and three others |
| "New portal was clipped away in CutNodePortals_r" | the brush beside the sliver, and to put its corners on the grid or make it `func_detail` |
| A leak | the entity the void reaches and the place where the way out leaves the map |
| "face lightmaps overlap" (grimc) | the texture and position of the faces whose lightmap size the light tool rounds differently |

## 3. Conversion (BSP2 → .gbsp)

### 3.1 Reading BSP2

`bsp2.h` reads the 15 BSP2 lumps (32-bit indices, float node/leaf bounds,
28-byte faces, 44-byte nodes and leafs, 64-byte models) and the BSPX
directory that follows them (4-byte aligned, `"BSPX"`, count, then
`{char name[24]; i32 offset, length}`). Every offset, size and cross index
(edges → vertices, surfedges → edges, faces → planes/texinfo/edge ranges,
nodes → planes/children/faces, leafs → marksurfaces, models → faces/head
node) is checked before use; corrupt files throw. Values that are copied
into the `.gbsp` must already pass the engine loader's rules (section 4.1):
vertices, planes, texinfo vectors, node/leaf/model bounds and model origins
must be finite, and plane normals unit length within the loader's tolerance
(squared length in [0.98, 1.02]). The miptex lump keeps the names
(lower-cased) and sizes thanks to the names-only WAD.

### 3.2 Faces, vertices and triangles

* Faces stay **1:1** with the BSP faces, so model face ranges and leaf faces
  keep their indices.
* The polygon comes from the surfedges (consecutive duplicates removed). Its
  winding is made **counter-clockwise seen from the front** (Newell normal
  compared with the face normal; documented in `gbsp.h`), then
  fan-triangulated. Polygons with collinear vertices (qbsp's T-junction
  fixes) are triangulated as a **centroid fan** (one extra vertex), because a
  corner fan would produce zero-area triangles and drop the T-junction
  vertex. Every triangle is non-degenerate.
* Per vertex: position, face normal (plane normal flipped by `side`),
  texture UV `= (dot(p, s.xyz) + s.w) / width` (and `t` / height), lightmap
  UV (3.3).
* `Face::plane` is the plane facing the same way as the face (a flipped
  plane is added to the shared Planes lump when `side` is 1).
* `Face::tex_vecs` = texinfo vectors divided by the texture size;
  `Face::lm_vecs` map positions to page UVs; `mins/maxs` from the polygon.
* **NoDraw faces** (materials flagged `kMatNoDraw`: clip, skip, hint,
  trigger, origin, nodraw): recorded (plane, material, bounds, flags
  `kFaceNoDraw | kFaceNoLight`) but with **no vertices and no indices**
  (`num_vertices = num_indices = 0`, `first_*` at the current buffer end).
  Renderers can skip them without looking at materials. In practice qbsp
  emits faces only for `trigger` (brush-entity triggers); the others never
  reach the BSP.
* Materials: one per BSP miptex (same index); flags from the name prefixes
  (`sky` → sky, `*`/`!` → liquid, `{` → alpha test, `+0..+9` → animated,
  tool textures → nodraw) OR the `flags` statement of `materials.gdf`
  (`fullbright` for `rune_glow1`, …). Face flags follow the material.
* Sub-models with an origin brush: qbsp moves them so the origin is at 0 and
  writes `"origin"` into the BSP entity; grimc moves faces back to map space
  and stores the origin in `Model::origin`. Brushes are in map space too.

### 3.3 Lightmaps

* Extents follow Quake: `s = dot(v, vecs[0].xyz) + vecs[0].w` over the
  polygon; `texturemins = floor(min / 16) * 16`; width in luxels
  `= ceil(max / 16) − floor(min / 16) + 1` (same for t). Luxel `(i, j)`'s
  centre is at texture coordinate `texturemins + 16 * (i, j)`.
* Only faces with `lightofs ≥ 0`, at least one style, and a material that is
  not sky, liquid, nodraw or fullbright get a lightmap (`kFaceNoLight`
  otherwise). Data ranges are checked against the lighting lump.
* Layers are copied in the face's `styles[]` order (style 0 is not always
  first); RGB from `RGBLIGHTING`/`.lit` at `(lightofs + layer·w·h + i) · 3`.
  The luxel byte values are kept as written by ericw (its 0.5 range scale:
  byte 128 ≈ light value 256, which is `kLuxelOne` = 1.0; `_minlight 32` →
  byte 16 = 12.5%).
* **Atlas** (`lightmap_atlas.h`): blocks of `(w + 2) × (h + 2)` (1-luxel
  border) packed with a skyline bottom-left packer into 1024² pages, sorted
  by height then width (deterministic). Faces whose styles are all 0 go to
  static pages; a face with any other style goes to a `kPageDynamic` page.
  Each page is then shrunk to its used extent rounded up to 16. The
  renderer fills the border by replicating edge luxels.
* `Face::lm_x/lm_y` = interior block (border excluded); `lm_w/lm_h`; all
  layers at `lm_offset` (row-major, `lm_w` per row).
* Lightmap UV: `u = ((s − texturemins_s) / 16 + 0.5 + lm_x) / page_width`
  (same for v), i.e. luxel centres fall exactly on texel centres
  (texel `lm_x + i` has its centre at `(lm_x + i + 0.5) / page_width`).
  Vertices stay within `[lm_x + 0.5, lm_x + lm_w − 0.5]` luxels.

### 3.4 Tree, leafs and PVS

* Only the world tree (model 0) is exported: nodes reachable from
  `headnode[0]`, renumbered depth-first (root = node 0). Leafs keep their
  BSP numbering `0 .. max world leaf` (leaf 0 = shared solid leaf).
* Leaf contents: −1 empty → 0, −2 solid → `kContentsSolid`, −3/−4/−5 →
  water/slime/lava, −6 sky → `kContentsSky | kContentsSolid`, anything else →
  solid.
* Clusters: leafs `1 .. visleafs` whose row in the BSP is the same one (the
  same `visofs`) share a cluster, numbered in leaf order; solid leafs get −1.
  The vis tool works on the portals of the structural walls, so all the leafs
  that detail brushes cut out of one open space share a row: the shipped maps
  have 10,000–18,000 leafs and 230–560 clusters. A cluster per leaf would
  need up to 39 MB for the same visibility.
* Rows: the Quake row (one bit per leaf) is decompressed (leniently); a
  cluster sees every cluster with a leaf in it, and itself. The rows are
  recompressed in the gbsp RLE (same scheme). A leaf without a row gets an
  all-visible row. Without vis data the Visibility lump is empty and
  `kHeaderHasVis` is clear.

### 3.5 Collision brushes and model pairing

From the `.map` (ericw-tools v0.18.1 writes an empty `BRUSHLIST`),
`map_brushes.h`:

* Planes per face: `normal = normalize(cross(p0 − p1, p2 − p1))`,
  `dist = dot(normal, p1)` (outward), snapped (near-axial normals → exact
  axes, distances within 1e-4 of an integer → integer), deduplicated.
* Polytope: a large winding on each plane is clipped by all the other planes
  (double precision); planes without a face are dropped (redundant). A brush
  is **degenerate** (warning, skipped) if a face has collinear points, fewer
  than 4 faces remain, or it has no thickness (≤ 0.01) along a face normal or
  an axis. Bounds come from the polytope corners.
* **Axial bevels**: for each of ±X, ±Y, ±Z without a face plane, a plane at
  the bounds flagged `kSideBevel`.
* Contents (texture rule): skip/hint faces ignored (skip/hint-only brushes
  are not collision brushes); all-origin brush → `Model::origin` = its bounds
  centre, excluded; any sky face → `Solid | Sky`; all liquid → water / slime
  (`*slime*`) / lava (`*lava*`), non-solid; all clip → `PlayerClip`;
  otherwise `Solid` (nodraw, trigger on world brushes). `materials.gdf`
  `contents` statements (`playerclip`, `skip`, `hint`, `origin`, `solid`,
  `trigger`) override the name rules.
* Entities: `worldspawn`, `func_group` → model 0; `func_detail*` → model 0
  with `kContentsDetail` added (`func_detail_illusionary`: no collision);
  every other entity with brushes is a sub-model `*N` in entity order:
  `func_ladder`/`func_ivy` → `Ladder`, `func_water` → water, `trigger_*` →
  `Trigger`, `func_nexus` → `Nexus`, `func_buyzone` → `BuyZone`,
  `func_illusionary`/`env_fog_volume` → no brushes, `func_door`,
  `func_plat`, `func_wall`, `func_breakable`, `func_portcullis` (and unknown
  classes, with a warning) → texture rule.
* **Pairing check**: the BSP entity lump's entities with `"model" "*N"` must
  be exactly the predicted sub-model entities, same classnames, `*1 .. *N`
  in order, and the BSP must have N + 1 models; otherwise the conversion
  fails naming the first mismatch. The BSP model bounds must also overlap the
  brushes (a > 8 unit difference is a warning).
* `Model`: bounds = BSP bounds ∪ brush bounds, `origin`, face range, brush
  range (brushes grouped per model, model 0 first), `head_node` 0 for the
  world and −1 otherwise.

### 3.6 Entity text

Built from the **source** map (Grimoire-only entities and keys survive,
including `light_environment` and `light_spot` with their original keys),
with `"model" "*N"` added to sub-model entities (and `"origin"` when qbsp
added one). Point entities keep their own `model` keys (`env_glow`
sprites).

### 3.7 Light grid

`light_grid.h`, computed by grimc (not by ericw):

* Cells of 64 × 64 × 128 units over the world model's bounds; `origin =
  mins + cell / 2`; `dims = ceil(size / cell)`; if the grid would exceed
  131,072 cells (1 MB) the cell size grows by 12.5% steps until it fits.
  Cell order x fastest (gbsp.h).
* A cell whose centre is in solid (world BSP leaf solid/sky, or inside a
  solid world brush) is moved to the first open point among ±0.25 and ±0.45
  cell along each axis; if none is open the cell is **solid: 8 zero bytes**,
  which samplers skip (an open cell is never all zero).
* **Direct light**: `light` and `light_spot` entities with style 0 and no
  `targetname` (animated and switchable lights are excluded: the grid is
  static). ericw falloff: `delay 0` linear `light − dist·wait` (or
  `light · (1 − dist/_falloff)`), `1` `light / (dist·wait/128)`, `2`
  `light / (dist·wait/128)²`, `3` constant, `5` `light / (dist·wait/128 +
  1)²`; colour `_color` normalised to a maximum of 1; spot cone `_cone`
  (full angle) with `_softangle` falloff; visible when the segment to the
  light (stopping 1 unit short) misses every solid world brush
  (segment-vs-convex-brush clipping with an AABB tree, `brush_trace.h`).
* **Sun**: from `light_environment` (or worldspawn `_sunlight` keys);
  visible when a ray toward the sun first hits a sky brush or leaves the
  world.
* Units: lightmap bytes with ericw's 0.5 range scale (`value / 2`), so a
  grid byte means the same as a luxel byte (128 = 1.0).
* `directed` = sum of visible light colours × values; `direction` = their
  unit vectors weighted by luminance (straight up when unlit).
* `ambient` = per channel max(`_minlight · 0.5 · _minlight_color`, bounce +
  dome), where bounce = 0.5 × the average static (style-0) luxel of the
  first lit surfaces hit by 6 axis rays (Quake-style light point traced down
  the world BSP), and dome = `_sunlight2 · 0.5 · colour ·` the fraction of
  16 upper-hemisphere rays reaching the sky.

## 4. Runtime: engine/bsp

### 4.1 BspMap (`engine/bsp/bsp_map.h`)

```cpp
grim::BspMap map;
GRIM_TRY(map.load(bytes /*Span<const u8>*/, grim::MemTag::Map));   // copies + validates
i32 leaf = map.leaf_for_point(eye);                // -1 without a tree
i32 cluster = map.cluster_for_point(eye);          // -1 in solid
const u8* row = map.pvs_row(cluster);              // never null
bool vis = map.cluster_visible(a, b);              // conservative (true if either is -1)
map.for_each_leaf_in_bounds(box, [&](i32 leaf) { ... });
u32 n = map.leafs_in_bounds(box, Span<i32>(buf, 64));   // no allocation
bool seen = map.bounds_visible_from(cluster, box);
grim::LightSample s = map.sample_light_grid(p);    // ambient, directed, direction
```

* `load` copies the file into one tagged block and validates **everything**
  before binding spans: header (magic, version, lump count), every lump's
  16-byte alignment, bounds and element-size multiple; finite floats; unit
  plane normals and plane types; material names terminated and sizes > 0;
  every index (vertices, planes, materials, pages, leaf faces, brush sides);
  face index ranges (multiple of 3) **inside the face's own vertex range**;
  styles a prefix; lightmap blocks inside their page and layer data inside
  the Lightmaps lump; node children in range and the tree a real tree (each
  node reached once from the head, depth ≤ 1024); leaf face ranges and
  clusters; models (only model 0 has a head node); brushes (4..1024 sides,
  valid bounds); PVS header, row offsets and every row's RLE decode; light
  grid dims (≤ 16 M cells) against the lump size; entity text
  NUL-terminated. Errors return `ErrorCode::Corrupt` (or `LimitExceeded` /
  `Unsupported`) with a message naming the element.
* Accessors return spans: `planes() materials() vertices() indices() faces()
  nodes() leafs() leaf_faces() models() brushes() brush_sides()
  lightmap_pages() lightmap_data() visibility_data() light_grid_header()
  light_grid_cells()`, plus `entities_text() header() name() file_size()
  memory_bytes()`, `face_layer_count(face)`, `face_lightmap_layer(f, l)`,
  `model_bounds/model_origin/model_brushes/world_bounds`.
* **PVS storage**: all rows are decompressed into a bit matrix at load when
  `num_clusters × row_bytes ≤ 16 MB` (thread-safe queries); otherwise rows
  are decoded on demand into a 64-row round-robin cache (then
  `pvs_row`/`cluster_visible`/`bounds_visible_from` must be called from one
  thread, and a returned row pointer is valid until 64 further misses).
  Clusters −1 / out of range and maps without vis get an all-visible row.
* Points exactly on a node plane go to the front child (`d ≥ 0`), for both
  `leaf_for_point` and `leafs_in_bounds`.
* Queries never allocate (`leafs_in_bounds` uses a fixed stack of
  `kMaxTreeDepth + 2` entries).

### 4.2 Light grid sampling

`sample_light_grid(p)`: fractional cell coordinates `(p − origin) /
cell_size`, clamped to `[0, dims − 1]`; trilinear weights over the 8
surrounding cells; all-zero (solid) cells are skipped and the weights
renormalised; ambient/directed are averaged (byte / 128), the direction is
the luminance-weighted average of the decoded cell directions (decode:
`lat = dir_lat / 255 · π`, `lon = dir_lon / 255 · 2π − π`). With no grid, or
all 8 cells solid, it returns `kNeutralLightSample` (0.5 ambient, 0.5 from
straight above).

### 4.3 EntityList (`engine/bsp/entity_list.h`)

Parses Quake entity text with the core `Tokenizer` (punctuation `{}`,
comments allowed) into one arena block (text copy + ranges + key/value
views). `count() classname(i) value(i, key)` (last duplicate wins; empty if
missing) `has() pair_count() key()/value_at()` `value_f32/value_i32/
value_vec3/try_value_vec3/origin` `value_angles` (`angles` = pitch yaw roll,
else `angle` = yaw; the −1/−2 up/down specials are returned as yaw for the
caller) `find_first(class) for_each_class(class, fn) model_index(i)`
(`"*N"` → N, else −1). Limits: 16,384 entities, 1,024 keys per entity, keys
≤ 255 and values ≤ 4,095 characters.

### 4.4 GbspWriter (`engine/bsp/gbsp_writer.h`)

Load-time/tool code that assembles a `.gbsp` from spans (from `grim::Array`
or `std::vector`): `set_entities/planes/…/lightmaps`,
`set_visibility_rows(num_clusters, decompressed rows)` (compresses),
`set_visibility_lump(raw)`, `set_light_grid(header, cells)`, `set_raw(id,
…)`, `set_flags`, `set_source(name, checksum)`, `write(Array<u8>&)`. The
header comes first, then the lumps in id order at 16-byte aligned offsets;
the entity text always gets its NUL. `gbsp_build_visibility()` and
`vis_compress_row/vis_decompress_row/vis_count_bits` (`bsp_vis.h`) are
shared with the loader.

## 5. Validation (`grimc validate`, `grimc info`)

**grimc never writes a `.gbsp` the engine rejects.** `convert_bsp`
(`tools/grimc/convert.cpp`, used by both `grimc bridge` and `grimc
convert`) serialises the map with `GbspWriter`, then loads the bytes with
the engine's own loader, `BspMap::load` (section 4.1), before returning
them. If the loader refuses, grimc fails (exit status 1) with
`<name>: converted map fails the engine's validation: <loader message>`, and
no output file is written (the file is written only after `convert_bsp`
returns). The check exists because values that are valid floats in the
BSP2 can still overflow once offset or scaled (found by fuzzing: finite
texture vectors gave an infinite vertex texture coordinate, "gbsp: vertex
46 is not finite"); the BSP2 reader rejects what it can recognise up front
(section 3.1). The self-check covers `BspMap::load` only:
`EntityList::parse` runs in `grimc validate`, and `CollisionWorld::build`
only when the game loads the map. Tests:
`tests/unit/grimc/fuzz_regression_test.cpp` ("convert_bsp never returns a
.gbsp the engine rejects", plus the BSP2 reader and light grid
regressions); the `grimc_bsp2` fuzz target requires every `.gbsp` that
`convert_bsp` returns to load, and accepts a refusal only for values that
overflow float.

`validate` checks a written file: it loads it with `BspMap` (section 4.1;
a file that does not load fails with `FAIL (does not load)`), then checks,
failing with exit status 1:

| Check | Limit |
|---|---|
| Map data in memory (file copy + PVS matrix) | ≤ `map_memory_mb` of the budget profile (26 MB for SPELLSTRIKE: a listen server holds the map twice in the 64 MB of PROJECT_PLAN §3.3) |
| Lightmap pages | ≤ 8 (§3.3) |
| Entities | ≤ 512 (§14.1) |
| Light floor: luxels of lit, drawn, non-sky, non-liquid faces whose nominal brightness (all style layers at 1.0, luminance) is below the profile's `light_floor_percent` of 1.0 (default 12%, byte < 15.36; SPELLSTRIKE's shipped maps 22%, byte < 28.16) | ≤ `max_dark_percent` (1%; `--max-dark-percent` overrides) |
| Spawn points (the schema's `role spawn_point` classes; SPELLSTRIKE: `info_player_start/covenant/warden/deathmatch`, `info_teleport_destination`) | in an open leaf |
| Navmesh (when the manifest has a `nav` block) | the lump loads; every spawn point is on the mesh and walks to the first one ([nav.md](nav.md) 4) |

The limits come from the project (MVP M5, PROJECT_PLAN §14.7):
`--project game.gdf` reads the manifest's budget profile for the map and
its `nav` block. The profile is the `budget` block whose `maps [ ... ]`
list names the file's stem (`gb_box` for `maps/gb_box.gbsp`), else the one
`budget_profile` names; without either, the defaults in the table
([projects.md](projects.md) 1). Why a map list in the manifest and not a
grimc option the content build passes: the CI job validates every compiled
map with one command line, and a map's limits must not depend on who runs
grimc. SPELLSTRIKE (PREALPHA_PLAN §6) checks its shipped maps at a 22%
light floor (`min_spec_720p`) and lists its gray-box, lab, range and test
maps (and the MVP layout) in a second profile, `test_maps`, which takes
every value of `min_spec_720p` (`base`) but keeps the MVP's 12%; a new map
is checked at 22% until someone lists it. The engine knows neither number's
meaning: a profile is a set of limits a project names. `--schema entities.gdf`
supplies the spawn classes (class roles, [entity-schema.md](entity-schema.md))
and checks the entity lump: errors are failures, warnings are notes.
Without a schema, spawn points are not checked. grimc names no game class.

`grimc bridge` and `grimc convert` take the same two options to bake the
navmesh ([nav.md](nav.md) 1).

The report names the profile (`budget profile: <id>`, or `(grimc
defaults)`) and prints one stable line for tools:

```text
  light_stats: mean_luxel=62.94 min_luxel=16.00 dark_percent=0.000 light_floor=15.36
```

(luxel luminance, 128 = full brightness; the map tooling of PREALPHA_PLAN
§4.4, `map_report.py`, checks the mean against the game's brightness band of
§6, which grimc does not know). It also reports the PVS share visible from the spawn clusters. `info` prints
lump sizes and counts, faces by kind, lightmap pages (static/dynamic, sizes),
luxel statistics, leafs by contents, PVS statistics (average and worst
visible clusters), brushes by contents and bevels, every model, the light
grid, entities and a memory estimate (map data, GPU lightmaps as RGBA8, GPU
vertex/index buffers).

## 6. Results on the committed maps

`grimc bridge … --textures content/textures --ericw tools/bin/ericw-tools`
(full quality), then `grimc validate`:

| Map | Faces (drawn) | Triangles | Pages (static + dynamic) | Clusters | PVS visible avg / from spawns | Brushes (source) | Models | Grid | Bridge time | Result |
|---|---|---|---|---|---|---|---|---|---|---|
| gb_box | 548 (548) | 1,768 | 1 + 1 | 61 | 99.2% / 100% (one open room) | 35 (35) | 1 | 33×33×5 | 3.1 s | PASS |
| lab_movement | 2,701 (2,587) | 7,640 | 1 + 0 | 155 | 25.7% / 49.4% | 190 (190) | 4 | 83×49×7 | 14.4 s | PASS |
| ashford_gb | 2,046 (1,964) | 7,424 | 1 + 1 | 370 | 23.3% / 22.0% (78% culled) | 223 (223) | 9 | 64×56×7 | 3.7 s | PASS |

All spawns are in open leafs; no luxel is below the floor (the maps use
`_minlight 32`); all maps are well under every budget (ashford: 1.65 MB of
map data).

## 7. Tests and fixtures

* `tests/unit/bsp/`: writer → `BspMap` round trip (every accessor, leaf and
  cluster lookup, PVS matrix and on-demand cache with 12,000 clusters,
  `leafs_in_bounds`, `bounds_visible_from`, light grid sampling incl. solid
  cells and clamping), RLE round trips, corruption (every header field,
  truncation at every 37th byte, bad indices of every kind, cycles, shared
  subtrees, PVS offsets/overruns, grid dims, 4,000 random multi-byte
  corruptions, random garbage files) — clean under ASan/UBSan
  (`cmake --preset linux-asan -B build/bsp-asan -DGRIM_BUILD_CLIENT=OFF`),
  EntityList parsing and malformed input.
* `tests/unit/grimc/`: `.map` parser (Valve 220, Quake standard with Q2
  extras, plane orientation, round trip, errors with line numbers),
  translation table, WAD2 layout, materials, brush polytopes, bevels,
  degenerate/redundant planes, contents rules, entity roles and model
  numbering, the brush tracer, the atlas packer (no overlaps, borders,
  static/dynamic split, determinism), the light grid (falloffs, encoding, a
  synthetic scene with shadows and solid cells, size clamp, sources from
  entities), child processes, and the **fixture**:
  `tests/data/maps/test_room.map` (two rooms joined by an L-shaped
  corridor, a `func_door`, a detail crate, a clip brush, a wedge, a static
  light and a style-1 light), compiled once with
  `grimc bridge … --keep --lit` and committed as `test_room.bsp` (BSPX
  RGBLIGHTING) and `test_room.lit`. The tests check the BSP2/BSPX reader,
  `.lit` = RGBLIGHTING, face count (114), door pairing (`*1`, one brush),
  brush counts and contents, leaf for the spawn point, PVS (room B is not
  visible from the spawn room), CCW winding and plane/UV consistency for
  every triangle, lightmap layers/pages/borders, the light floor, the light
  grid, determinism and pairing-mismatch errors.
  Regenerate with `python3 tests/data/maps/make_test_room.py` and the command
  in its docstring.

## 8. Known limitations (Phase 1)

* Collision brushes are written with axial bevels only (no edge bevels).
  Box sweeps are still exact at runtime: `CollisionWorld::build` adds the
  missing edge bevels at load ([collision.md §4](collision.md#4-bevels)).
* The light grid ignores animated/switchable lights and brush entities
  (doors) as occluders; bounce is an estimate from the lightmaps, not a
  radiosity solution.
* qbsp's own `<name>.log` is replaced by grimc's transcript.
* `light_environment` default pitch: the bridge uses −90 (mapgen README /
  Python reference); the FGD shows −60 as the editor default. Maps should
  set `pitch` explicitly.
