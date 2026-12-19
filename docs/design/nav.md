# Navigation meshes (engine/nav, MVP M5)

How a compiled map knows where an agent can walk, and how game code asks
for paths. Pulled by the bots of the offline MVP
([MVP_PLAN.md](../MVP_PLAN.md) M5; then the Grave Bell skeletons of M8),
under the engine/game boundary of
[PROJECT_PLAN §5.11](../PROJECT_PLAN.md#511-the-enginegame-boundary): the
engine knows walkable surfaces and one agent size, nothing about bots,
minions, sites or teams. Bot code: [bots.md](bots.md).

| Part | Code |
|---|---|
| The lump layout (`kLumpNavMesh`, `NavMeshHeader`) | `engine/formats/gbsp.h` (format version 2) |
| The bake (Recast, one Detour tile) | `tools/grimc/navmesh_bake.{h,cpp}` |
| What grimc takes from the project (manifest `nav` block, budget profile, schema roles) | `tools/grimc/project_settings.{h,cpp}`, `engine/core/project.h`, `engine/core/entity_schema.h` |
| Loading, validation and queries | `engine/nav/nav_mesh.{h,cpp}`, `engine/nav/nav_tile_check.cpp` |
| Tests | `tests/unit/grimc/navmesh_test.cpp`, `tests/unit/core/project_test.cpp`, `tests/fuzz/navmesh_fuzz.cpp` |

Libraries: Recast and Detour 1.6.0 (zlib) from vcpkg
([third_party/VERSIONS.md](../../third_party/VERSIONS.md)). Detour is
runtime code behind `engine/nav` (`tp_detour`); Recast only runs in grimc
(`tp_recast`). `check_arch` keeps both headers there (rules
`thirdparty-detour`, `thirdparty-recast`).

## 1. The bake (grimc)

`grimc bridge` and `grimc convert` bake a navmesh when they get a project
manifest with a `nav` block (`--project content/game.gdf`); the entity
schema (`--schema`) supplies the class roles. `tools/build_content.py`
passes both, so every map in `<build>/base/maps` carries its navmesh.

```text
manifest nav block       SPELLSTRIKE value     meaning
agent_radius             24                    the mesh keeps this far from walls (the 32-unit hull's half diagonal, 22.6, rounded up:
                                               paths keep a hull clear of wall corners whichever way it faces)
agent_height             72                    headroom (standing hull)
agent_climb              18                    highest step (pmove sv_stepsize)
agent_max_slope          45                    steepest floor in degrees (pmove: normal z >= 0.7, 45.6 degrees)
cell_size / cell_height  8 / 2                 voxel size of the bake (world units)
```

1. **Geometry.** The polygons of every brush side (bevels skipped) of every
   brush with player-solid contents (`kMaskPlayerSolid`: solid and player
   clip) in the world model and in the brush entities whose class has `role
   nav_blocker` in the schema (SPELLSTRIKE: `func_wall`, `func_plat`,
   `func_breakable`). Other brush entities, doors in particular, are
   passable: a closed door is opened by walking into it. Each polygon comes
   from clipping a large square on its plane by the brush's other planes,
   fan-triangulated with the winding Recast's slope test expects.
2. **Recast.** The standard pipeline: walkable triangles by slope,
   rasterise, clear the spans inside brushes (below), filter low obstacles, ledges and low ceilings, erode by the
   agent radius, watershed regions (minimum region 16 cells, merge 400),
   contours (max edge 256 u, error 1.3 cells), polygons of up to 6
   vertices, the detail mesh (sample distance 6 cells, error one cell
   height). Axes: Recast is Y-up; the world is Z-up; the bake and
   `engine/nav` both use (x, y, z) → (x, z, −y), a rotation, so windings
   and normals keep their meaning.

   Recast rasterises surfaces, not volumes: under a brush taller than the
   agent (a pillar, a crate stack) the floor's span stays walkable, the
   brush's bottom face merging into it, and baked into an island inside
   the solid. So after rasterising, the bake tests every span in a
   brush's footprint: a point 1 unit above the span's top, at the cell's
   centre, inside the brush (behind all its planes, bevels included)
   makes the span unwalkable. The top of the brush and the floor beside
   it keep their spans.
3. **Reachability.** Polygons no spawn point can walk to (the tops of
   walls and roofs, the outside of the map's hull) get flag 0; the default
   query filter excludes them, so nothing ever snaps to a roof. A spawn
   point is an entity of a `role spawn_point` class; without any, every
   polygon is kept.
4. **The tile.** `dtCreateNavMeshData` builds one tile (BV tree on, no
   off-mesh connections) behind a 64-byte `gbsp::NavMeshHeader` (magic
   `GNAV`, version, the agent, cell sizes, world bounds, polygon count).
   grimc loads the lump with `grim::NavMesh` before writing it: it never
   writes a navmesh the engine refuses. The bake is deterministic (same map
   and options, same bytes; tested).

Results on the shipped maps (`grimc validate --project ... --schema ...`):

| Map | Polygons | Reachable from the spawns |
|---|---:|---:|
| ashford_gb | 394 | 351 |
| ashford_keep | 395 | 352 |
| gb_box | 106 | 87 |
| lab_movement | 366 | 232 |
| spike_d | 130 | 65 |

Before the spans inside brushes were cleared, ashford_gb had 715
polygons, 321 of them with their centre inside a solid; the reachable
floor is the same (lab_movement's one polygon fewer is a region drawn
differently: a grid of sample points lies on the mesh within one cell
of where it did).

Not baked: ladders, jumps and the platform as links (no off-mesh
connections yet; `info_nav_hint` jump links are read by the bots'
annotations, not the bake), water volumes (their floors are walkable),
movers' moving positions.

## 2. Loading and validation (engine/nav)

`grim::NavMesh::load(map.lump_bytes(gbsp::kLumpNavMesh))` copies the lump
(`MemTag::Map`, also every Detour allocation through `dtAllocSetCustom`).
An empty lump is a map without a navmesh (`loaded()` stays false).
Detour trusts its tile data: it derives every section offset from the
header counts and follows every index without checks. So before Detour
sees a byte, `nav_check_tile` checks:

* the Detour magic and version, tile position 0,0,0, every count in range,
  at least one link slot (Detour writes `links[maxLinkCount - 1]`), the
  polygon count equal to the lump header's, no off-mesh connections, one
  detail mesh per polygon;
* that the section sizes, computed in Detour's order with its 4-byte
  alignment, add up to exactly the tile's byte count;
* finite header values and a non-empty bounding box, at least one unit
  wide and deep (Detour divides query positions by the tile size into an
  int tile coordinate), and small enough for the BV tree's 16-bit
  quantization (`bvQuantFactor` times each extent);
* every vertex and detail vertex finite and inside the tile bounds (plus a
  margin);
* per polygon: 3–6 vertices, ground type, vertex indices in range,
  internal neighbours in range, its detail mesh and every detail triangle
  index in range, and at least one detail triangle edge flagged as the
  polygon's boundary (Detour's closest point on the polygon follows those
  edges and reads through a null pointer without one);
* every BV node's polygon index, and every escape index inside the tree.

These checks keep Detour's reads in bounds; they do not prove that the
polygons fit together. Two query guards cover the rest: `find_nearest`
(and so every query that starts from a point) refuses coordinates beyond
±1e8, and `raycast` runs Detour's polygon walk itself, stopping after
`poly_count() + 1` polygons (Detour's own `raycast` has no step limit and
never returns on polygons whose shared edges disagree).

`tests/fuzz/navmesh_fuzz.cpp` feeds hostile lumps to `load` and runs the
queries on whatever loads; `navmesh_test` corrupts a baked lump
(truncation, magic, polygon count, a vertex index, detail edge flags, the
tile size, the BV quantization) and checks the refusal.

## 3. Queries

| Call | Use |
|---|---|
| `find_nearest(p, extents, &out, &ref)` | the closest point of the mesh within a box around `p` |
| `find_path(start, goal, corners)` | a corridor (A*, at most 512 polygons, 4096 search nodes) and its straight-path corners; `partial` when the goal is unreachable (the path ends at the closest reachable point) |
| `path_length(a, b)` | walking distance (negative: no complete path); long paths are measured in legs of 64 corners |
| `raycast(a, b, &fraction)` | a straight walk along the surface: blocked by walls and mesh edges (Detour's walk, run by engine/nav with a step limit: §2) |
| `reachable_poly_count(p)` | flood fill from `p` (coverage checks) |
| `poly_center(i)`, `poly_usable(i)` | code that picks points from polygon centres (bot cover, route vias, sight lines): it skips the polygons that are not `poly_usable` (§1, step 3), whose centres would snap to the floor nearby |

Queries are deterministic for the same mesh and input (Detour uses no
transcendental functions), allocate nothing (the node pool is made at
load), and are not thread-safe (one query object; the server is
single-threaded). Coordinates are world units in the engine's axes.

## 4. Checks

`grimc validate --project game.gdf --schema entities.gdf` (CI, every
compiled map): when the manifest has a `nav` block, the map must carry a
navmesh that loads, every spawn point must be on it, and every spawn point
must walk to the first one. The game's own map rules (plant spots and holds
reachable, spawn-to-site timings from path lengths) are game tests
([bots.md](bots.md) 2, PROJECT_PLAN §14.7).
