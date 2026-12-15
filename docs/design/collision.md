# engine/collision — brush collision, movers and hitboxes

`engine/collision` (target `grim_collision`) answers every geometric question
the simulation asks about the map: swept-box traces for player movement
([PROJECT_PLAN §7.4–7.5](../PROJECT_PLAN.md#75-core-algorithms)), ray traces
for hitscan and projectiles, point/box contents for liquids, ladders, triggers
and Nexus/buy zones, and ray-vs-hitbox tests for lag compensation
([§8.7](../PROJECT_PLAN.md#87-lag-compensation)). It depends only on
`grim_core` and the header-only `engine/formats/gbsp.h`; it never includes
`engine/bsp` (the game hands it the collision lumps of a loaded map).

| Header | Contents |
|---|---|
| `collision.h` | `kDistEpsilon`, `CollisionData`, `TraceResult`, `CollisionWorld`, `CollisionStats`, `Obb`, `trace_box_vs_aabb`, `ray_vs_aabb`, `ray_vs_obb` |
| `collision_builder.h` | `CollisionBuilder`, `RampDir` (programmatic worlds for tests and pmove goldens) |
| `collision_internal.h`, `collision_geometry.h` | implementation details (clip kernel, slab tests, polytopes, bevels) |

## 1. Data flow

```text
.gbsp lumps (engine/bsp)  ──┐
                            ├─ CollisionData { planes, brushes, sides, models }  (spans, borrowed)
CollisionBuilder::data() ───┘          │
                                       ▼
                       CollisionWorld::build(data, MemTag::Map)
                         validate → exact brush polytopes → bevels → per-model BVH
                                       │
       trace / trace_model / point_contents / box_contents / models_touching_box
```

`CollisionData` is the exact `.gbsp` layout: a brush is the intersection of
the back half-spaces of its sides' planes, sides flagged `kSideBevel` are
axial bevels added by the compiler, `Model::first_brush/num_brushes` select
each model's brushes (model 0 = world, model N = brush entity `*N`),
`Model::origin` is the rotation origin of a brush entity. `build()` copies
everything it needs, so the spans only have to live during the call.

## 2. API

```cpp
grim::CollisionWorld world;
GRIM_TRY(world.build(map_collision_data));            // load time, allocates (MemTag::Map)

// pmove: sweep the standing hull one tick
grim::TraceResult tr = world.trace(origin, origin + vel * dt,
                                   {-16, -16, 0}, {16, 16, 72}, grim::gbsp::kMaskPlayerSolid);
if (tr.all_solid) { /* stuck: nudge out */ }
origin = tr.end_pos;
if (tr.hit()) vel = clip_velocity(vel, tr.normal);

// hitscan
grim::TraceResult shot = world.trace(eye, eye + dir * 8192.0f, {}, {}, grim::gbsp::kMaskShot);

// movers (server, each tick a door moves)
world.set_model_origin(door_model, door_offset);            // translation from the compiled position
world.set_model_transform(rot_door, {}, yaw_degrees);        // yaw about gbsp::Model::origin
world.set_model_solid(door_model, false);                    // open doors can be made non-solid

// liquids, ladders, zones, triggers
u32 c = world.point_contents(feet + Vec3(0, 0, 1), grim::gbsp::kMaskLiquid);
u32 z = world.box_contents(origin + mins, origin + maxs);    // OR of overlapping brushes
world.models_touching_box(player_bounds, grim::gbsp::kContentsTrigger,
                          [&](u32 model) { fire_trigger(model); });
```

### `TraceResult`

| Field | Meaning |
|---|---|
| `fraction` | 0..1 along start → end where the box stopped; 1 = nothing hit |
| `end_pos` | `start + (end - start) * fraction`; exactly `end` when nothing was hit, exactly `start` at fraction 0 |
| `normal` | world-space unit normal of the hit plane (rotated for rotated models); zero on a miss or `all_solid` |
| `plane_dist` | `dot(normal, p) == plane_dist` for points `p` on the hit brush face (world space, translation/rotation applied, **not** expanded by the box) |
| `contents` | contents of the hit brush; on a miss with `start_solid`, the OR of the contents of the brushes the start is inside |
| `model` | −1 none, 0 world, N brush model `*N` |
| `brush` | index into `CollisionData::brushes` (the `.gbsp` Brushes lump), −1 none |
| `start_solid` | the start position is inside a participating brush |
| `all_solid` | start and end inside the same brush: `fraction == 0`, `end_pos == start` |

### `CollisionWorld`

| Member | Notes |
|---|---|
| `Status build(const CollisionData&, MemTag = MemTag::Map)` | validates and builds; on error the world is left empty (`built() == false`) |
| `void clear()` / `bool built()` | |
| `void set_model_origin(u32, Vec3 offset)` | translation of brush model N relative to its compiled position |
| `void set_model_yaw(u32, f32 deg)` / `set_model_transform(u32, Vec3, f32 deg)` | yaw (counter-clockwise from above) about `Model::origin`, then translation |
| `void set_model_solid(u32, bool)` | non-solid models are skipped by `trace`, `point_contents`, `box_contents`, `models_touching_box` |
| `model_count / model_solid / model_offset / model_yaw / model_contents / model_world_bounds` | `model_world_bounds` is the AABB at the current transform (empty for unknown models) |
| `TraceResult trace(start, end, mins, maxs, content_mask, skip_model = -1) const` | all solid models except `skip_model`; `mins == maxs == 0` is a ray, `start == end` a position test |
| `TraceResult trace_model(model, start, end, mins, maxs, mask) const` | one model, **ignores** the solid flag; unknown model → miss |
| `u32 point_contents(p, mask = ~0u) const` | OR of brushes containing `p` (boundary inclusive) |
| `u32 box_contents(mins, maxs, mask = ~0u) const` | OR of brushes overlapping the box (touching counts) |
| `u32 models_touching_box(bounds, mask, fn) const` | calls `fn(model)` for each solid brush model (index ≥ 1) with a matching brush overlapping the box; returns the count. Function-pointer form: `(bounds, mask, void(*)(u32, void*), void* user)` |
| `CollisionStats stats() const` | counts, memory, build time (also printed by `col_stats`) |

Free functions: `trace_box_vs_aabb(start, end, mins, maxs, box_mins, box_maxs,
contents = kContentsSolid)` (player/minion hulls; identical epsilon rules,
bit-identical to a world trace against a one-box world), `ray_vs_aabb(origin,
dir, max_dist, mins, maxs, &t, &normal)` and `ray_vs_obb(origin, dir,
max_dist, const Obb&, &t, &normal)` (exact slab tests, no epsilon, boundary
inclusive; `t` is in units of `dir`'s length; a ray starting inside hits at
`t = 0` with `normal = -normalize(dir)`; `Obb::axes` must be orthonormal).

Console: **`col_stats`** prints, for every built world, models, brushes,
planes (bevels, of which axial/edge were added), BVH nodes and depth, dropped
brushes, memory and build time.

## 3. Trace semantics

The algorithm is the classic box-vs-convex-brush clip, implemented from its
public description (PROJECT_PLAN §7.5, §22: clean room, no Quake code):

1. The box `[mins, maxs]` becomes its centre and half extents `e`; the trace
   sweeps the centre from `start + c` to `end + c`.
2. For each plane `(n, d)` of a brush the plane is pushed out by the box's
   support distance `d' = d + |n.x| e.x + |n.y| e.y + |n.z| e.z` (the
   Minkowski sum of brush and box, exact once bevels are present). Distances
   `d1`, `d2` of the start and end centres are taken against `d'`.
3. Per plane:
   * `d1 >= 0` (start in front or **touching**): if `d2 >= d1` (not
     approaching) or `d2 >= kDistEpsilon` (ends clear), the brush cannot stop
     the move → miss. Otherwise it is an *entry*: `f = (d1 − ε) / (d1 − d2)`,
     the time at which the box is `ε` in front of the plane; the brush's entry
     is the maximum over planes.
   * `d1 < 0`, `d2 < 0`: stays behind, ignored.
   * `d1 < 0 <= d2`: an *exit* at the exact crossing `f = d1 / (d1 − d2)`; the
     brush's exit is the minimum over planes.
4. If the start is behind every plane the brush is `start_solid` (and
   `all_solid` when the end is behind every plane too). Otherwise the brush is
   hit when entry < exit, at `max(entry, 0)`.
5. The earliest hit over all participating brushes (`contents & mask != 0`)
   of all solid models wins. Exact ties go to the lowest model, then the
   lowest brush index, so the result never depends on BVH traversal order.

Consequences (all covered by tests):

* A blocked box stops `kDistEpsilon` = 1/32 unit in front of the surface
  (measured along the normal, against the box's support plane); a box that
  starts closer than that does not move closer (fraction 0). It is never
  pulled back behind its start.
* **Touching is outside.** A box whose face lies exactly on a brush face is
  not inside it: moving along the face is free (no "snag on seams" between
  adjacent floor or wall brushes, even at exact contact), moving into it hits
  at fraction 0, moving away is free. Position tests report `all_solid` only
  for strict overlap.
* A trace that does not start inside a brush never ends inside one. Two
  details make this hold where Quake II/III can fail: the entry starts at
  −∞ (Quake III starts it at −1 and ignores very negative entries, which lets
  a box resting within ε of a face creep into it), and exits are exact
  (Quake pushes them ε inward, which lets a box skim through a brush corner;
  if another brush stops the move during the skim, the box is left inside).
  The randomized property tests check this with an independent exact
  separating-axis test; an offline run with the final kernel (777k random
  traces and 18000 slide-move runs of 200 ticks in 300 random worlds) found
  no penetration and no stuck state. `trace_test` contains the constructed
  corner-skim case that fails with Quake III's exit rule.
* `start_solid` brushes do not clip the move: a box slightly inside a brush
  can move out of it (Quake behaviour). `all_solid` means stuck: the game
  should nudge the player (pmove's job).
* Rays (`mins == maxs`) use the same kernel with zero extents.
* Non-finite input or coordinates beyond ±1e7 return a blocked result
  (`all_solid`, fraction 0) instead of propagating NaNs (3.1).

### 3.1 Non-finite and out-of-range input

Every entry point checks its input first (`ray_vs_obb` right after moving
the ray into the box frame), so NaN, ±inf and absurd coordinates never reach
the clip kernel, the BVH walk or the results. A query coordinate is
**usable** when it is finite and within ±1e7 on every axis
(`kMaxQueryCoord`, `collision_internal.h`: beyond it the slab arithmetic
could overflow; maps live inside ±65536). What each entry point does
otherwise:

| Call | Unusable input | Result |
|---|---|---|
| `trace`, `trace_model` | `start`, `end`, `mins` or `maxs` | **blocked in place**: `fraction 0`, `start_solid` and `all_solid` set, `contents 0`, `model`/`brush` −1, `normal` zero; `end_pos = start` if `start` is finite, else `(0, 0, 0)` |
| `trace_box_vs_aabb` | any of the six vectors | the same blocked result |
| `point_contents` | `p` | `0` (empty) |
| `box_contents` | either corner | `0` (empty) |
| `models_touching_box` | either corner, or an empty (inverted) box | `0`, `fn` is never called |
| `ray_vs_aabb`, `ray_vs_obb` | non-finite origin, direction or box (only finiteness is checked, no ±1e7 limit), or `max_dist` NaN or negative | `false` (no hit); `max_dist = +inf` is allowed |
| `set_model_origin` / `set_model_yaw` / `set_model_transform` | non-finite offset or yaw | ignored: the model keeps its previous transform |
| `build` | non-finite plane normal or distance, zero normal, non-finite model origin | `ErrorCode::Corrupt`, world left empty (section 5) |
| `CollisionBuilder::add_*` | non-finite shape parameters | `−1`, nothing emitted (section 8) |

The two kinds of query deliberately disagree: a trace treats an unusable
position as solid (a mover never passes through it, a hitscan never hits
past it), a contents query reports nothing (a NaN is never "in water" or
"in a trigger"). So `point_contents(p) == 0` does not mean `p` is a valid
open position; callers that can hold corrupt positions check
`grim::is_finite` themselves. pmove does: `pmove_run` zeroes a non-finite
velocity component and, for a non-finite origin, zeroes the velocity, sets
`kPmStuck` and traces nothing ([pmove.md](pmove.md)), so the `(0, 0, 0)`
`end_pos` of a NaN start never becomes a player position.

Contract tests: `trace_test` ("degenerate and hostile input"),
`trace_mutation_test` (all-solid implies start-solid for unusable input;
contents queries of unusable coordinates are empty, one bad corner is
enough), `shapes_test` / `shapes_mutation_test` (`trace_box_vs_aabb` and
each `ray_vs_aabb` argument), `builder_test` (NaN/inf planes and origins).
The `gbsp` fuzz target (`tests/fuzz/gbsp_fuzz.cpp`) builds collision worlds
from arbitrary `.gbsp` images and requires `0 ≤ fraction ≤ 1` and a valid
`model` for every trace; everything runs under ASan + UBSan.

## 4. Bevels

Sweeping a box against expanded brush planes is exact only if the plane set
contains every face normal of the Minkowski sum: the brush faces, the box
faces (axial planes) and the cross products of brush edges with box edges.
Without them the expanded planes of a sharp edge or corner stick out past the
true sum and boxes catch on invisible extensions.

* **Axial bevels** come with the data (`kSideBevel`, written by grimc and by
  `CollisionBuilder`); `build()` adds any that are missing.
* **Edge bevels** (not in the `.gbsp` contract) are added by `build()`: for
  every non-axial polytope edge and each axis, the plane containing the edge
  and that axis direction, when it supports the brush and its normal is new.
  An octahedron gets 12; boxes, yawed boxes and simple ramps get none.

All bevels use the float normal and a distance taken from the exact polytope
vertices, rounded outward, so they never cut into the brush. Every
runtime-added bevel is counted in `CollisionStats`.

## 5. Build: validation and runtime structures

`build()` treats the data as untrusted (PROJECT_PLAN §17):

* limits: 65536 models, 4 Mi brushes, 16 Mi sides/planes; every index and
  range is checked with overflow-safe arithmetic → `ErrorCode::Corrupt` /
  `LimitExceeded`, world left empty;
* non-finite or zero plane normals, non-finite distances or model origins →
  `Corrupt`; non-unit normals are renormalised;
* per brush, the exact polytope is computed in double precision (each face
  polygon clipped by every other plane and a ±131072 world box). Brushes with
  no volume, unbounded (open) brushes, brushes with more than 128 sides and
  brushes with empty contents are **dropped** (counted in
  `stats().dropped_brushes`), not fatal. Stored brush bounds are ignored and
  recomputed from the vertices. Planes that do not touch the polytope are
  dropped;
* with no models at all, every brush forms the world model.

Runtime layout (`MemTag::Map`, no per-query allocation):

| Array | Element | Notes |
|---|---|---|
| `planes_` | `Vec4` (normal.xyz, dist), 16 B | contiguous per brush (input planes, then bevels) |
| `brushes_` | `RtBrush`, 40 B | exact bounds, plane range, contents, source brush index; contiguous per model, in BVH leaf order |
| `nodes_` | `RtNode`, 32 B | bounds + OR of contents; leaf: `count << 28 | first brush` (≤ 15), inner: left child (right = left + 1) |
| `models_` | `RtModel` | local/world bounds, transform, root node, contents, solid flag |

One BVH per model, built top-down with a 16-bin SAH on all three axes
(leaves of ≤ 4 brushes; object-median splits below depth 32; depth ≤ 60).
The build is deterministic (stable partitions, total-order sorts).

Queries traverse front-to-back with a 64-entry stack, skipping subtrees whose
contents do not match the mask or whose bounds (grown by the box extents plus
2ε) the sweep reaches only after the best fraction so far; inside a leaf each
brush is first culled by its own bounds. Movers are tested in their compiled
frame: the sweep is translated (and rotated by −yaw) into model space.

## 6. Movers

* Translation (`set_model_origin`) is exact: the sweep is moved by −offset.
* Yaw rotation about `Model::origin` (`set_model_yaw/transform`): the sweep is
  rotated into model space and the box is replaced by the AABB of the rotated
  box (`|cos| e.x + |sin| e.y`, …). This is conservative (never lets a box
  into the door) and exact for multiples of 90°; at 45° a 32×32 hull is
  treated as 45×45 against that model. Normals and `plane_dist` are rotated
  back to world space. Pitch/roll are not supported.
* `trace_model` is the mover's own query (e.g. "would the door's new pose
  overlap this player?": a position test of the player's hull).
* Non-solid models are invisible to everything but `trace_model`.

## 7. Determinism, threading, performance

* All arithmetic is IEEE float with `-ffp-contract=off` (no FMA) and no
  fast-math; rotation uses `det_sincos`. A determinism test hashes builder
  output and 4000 mixed queries; GCC 13 (RelWithDebInfo), Clang 18 and the
  Debug ASan build produce the same hash. MSVC is expected to match
  (`/fp:precise`, SSE2) but has not been run yet.
  `CollisionBuilder` also uses deterministic trigonometry (`det_tan`,
  `det_sincos`), so golden worlds are bit-identical everywhere.
* Const queries are thread-safe and allocation-free (the benchmark asserts no
  tracked heap allocation across 600k queries). `build`, `clear` and the
  `set_model_*` calls must not race with queries on the same world.
* Benchmark (`grim_tests_collision -tc="benchmark*"`, 1996-brush "city" world:
  floors, crates, yawed walls, ramps, stairs, octahedra, cut boxes, clip and
  water, 16 door models; RelWithDebInfo, one core of the CI container):

  | Query (100k each) | GCC 13 | Clang 18 |
  |---|---:|---:|
  | player box, one-tick move (≤ 16 units) | 0.61 µs | 0.45 µs |
  | ray up to 4096 units | 0.82 µs | 0.64 µs |
  | player box, up to 1024 units | 0.81 µs | 0.65 µs |
  | player box, position test | 0.51 µs | 0.47 µs |
  | point_contents | 0.27 µs | 0.23 µs |
  | box_contents (hull) | 0.33 µs | 0.27 µs |
  | build (1996 brushes → 15.6k planes, 2.3k nodes, depth 14) | 6.3 ms | 6.9 ms |

## 8. CollisionBuilder

Builds `CollisionData` in the `.gbsp` layout for tests and the pmove golden
worlds (load/test-time only; owns `std::vector`s):

| Call | Shape |
|---|---|
| `add_box(mins, maxs, contents)` | axis-aligned box |
| `add_wedge(min_corner, footprint, RampDir, low_height, high_height, contents)` | footprint box with a sloped top rising in `RampDir` |
| `add_ramp(min_corner, footprint, RampDir, angle_deg, base_height = 0, contents)` | wedge whose top makes `angle_deg` with the horizontal |
| `add_stairs(min_corner, RampDir, count, run, rise, width, contents)` | `count` solid steps (consecutive brushes, lowest first) |
| `add_yawed_box(center, half_extents, yaw_deg, contents)` | box rotated about the vertical axis (diagonal walls, pillars) |
| `add_convex(Span<const Plane>, contents)` | any convex brush; bounds from plane intersection |
| `begin_model(rotation_origin)` / `end_model()` | brush models (do not nest) |
| `data()`, `planes()`, `brushes()`, `sides()`, `models()` | the emitted arrays (planes deduplicated) |

`add_*` return the brush index **within its model** (−1 for invalid shapes:
empty, inverted, unbounded, non-finite); `global_brush_index(model, local)`
gives the emitted index reported in `TraceResult::brush`. Model 0's brushes
come first even if added after a model. Every brush gets the axial bevels it
lacks (flagged); edge bevels are left to `CollisionWorld::build`, matching
what grimc writes.

## 9. Tests (`tests/unit/collision`, `grim_tests_collision`)

* `trace_test`: rays and boxes against a cube from all six sides, corners and
  edges; ε stop distance; touching/grazing/parallel moves; start/all solid;
  slopes (normal, fraction, standability); content masks (player clip blocks
  `kMaskPlayerSolid`, not `kMaskShot`); tie-breaking; hostile input; the
  corner-skim regression (exact exits).
* `slide_test`: Quake-style slide moves with velocity clipping: floors and
  walls made of adjacent boxes (no seam snags), 1-unit and ½-unit brushes at
  20000 u/s, inner corners and creases, axial bevels at a diamond pillar,
  edge bevels at an octahedron (cross-checked with an exact SAT), stairs.
* `contents_test`: nested water/lava/ladder/buy-zone volumes, water depth
  sampling, `box_contents`, `models_touching_box` with triggers, masks and
  moved/disabled models.
* `models_test`: translated, disabled, skipped and rotated doors, plane
  distances of moved models, rotated-door penetration property.
* `shapes_test`: `trace_box_vs_aabb` bit-identical to a one-box world over
  20000 random sweeps; `ray_vs_aabb`; `ray_vs_obb` against rotated boxes.
* `property_test`: random worlds (boxes, yawed boxes, ramps, octahedra, cut
  boxes): end positions never penetrate (exact SAT), blocked boxes rest
  within ε of the hit plane; BVH = brute-force reference on axial worlds;
  results independent of brush order and rebuilds; `point_contents` agrees
  with exact containment.
* `builder_test`: gbsp layout, bevel flags, bounds, plane sharing, invalid
  shapes, corrupt data (ranges, indices, NaN planes, origins), dropped
  brushes, byte-level fuzzing, stats and `col_stats`.
* `trace_mutation_test`, `shapes_mutation_test`: tests written against
  surviving mutants of `tools/ci/mutate.py` (each names the mutation it
  kills), including the unusable-input contract of 3.1.
* `determinism_test`: cross-compiler result hash. `bench_test`: the numbers
  above plus the no-allocation check.

All tests pass under `linux-asan` (ASan + UBSan).

## 10. Notes for pmove (next wave)

* Use `kMaskPlayerSolid` for players and `kMaskShot` for spells/hitscan.
* Categorize position by tracing 2 units down; the ground normal is
  `tr.normal` (standable when `normal.z >= 0.7`).
* A box resting on a surface is ~1/32 above it; a trace that starts within
  ε of a surface and moves into it returns fraction 0 with that plane's normal
  — clip the velocity and continue (the 4-bump FlyMove handles it).
* Treat `all_solid` as stuck (nudge out), `start_solid` alone as "may move".
* Player-vs-player hulls: `trace_box_vs_aabb` with the same rules.
* Golden worlds: build them with `CollisionBuilder`. Draw random numbers in
  sequenced statements (not as several arguments of one call: argument
  evaluation order differs between GCC and Clang).

## 11. Known limitations

* Rotation is yaw-only and uses the conservative rotated-box AABB.
* No capsule/sphere sweeps and no per-face surface materials (the `.gbsp`
  brush sides carry no material; footstep materials need a separate query).
* The world model has no top-level structure over brush models; with the
  expected few dozen movers per map the per-model loop costs a few ns each.
