# Map rules and Ashford Keep's final layout (MVP M7)

How SPELLSTRIKE checks that a compiled map plays the way the plan says, and
what the shipped map, `ashford_keep`, is made of. The plan is
[MVP_PLAN.md](../MVP_PLAN.md) §4.4, §4.6 and M7; the rules are
[PROJECT_PLAN §14.1](../PROJECT_PLAN.md#141-scale-and-metrics) (metrics),
§14.3 (lighting) and §14.7 (validation). Map sources and their generator:
[content/maps/README.md](../../content/maps/README.md).

| Part | Code |
|---|---|
| The rules (timings, sightlines, coverage) | `game/server/map_rules.{h,cpp}` |
| Tests (the rules on a small map, then on `ashford_keep`) | `tests/unit/bots/map_rules_test.cpp` |
| The layout | `tools/content_gen/mapgen/layouts/ashford_keep.py` (finishes `ashford_gb.py`) |
| The timed portcullis in a Sunder round | `game/server/sv_sunder.cpp` (`close_gates`, `time_gates`) |
| Running them | `python3 tools/dev.py validate` (when `<build>/base` has the map), the CI `content` job |

## 1. Two layers of validation

`grimc validate` checks what any project's map needs: the map loads, the
budget profile of the manifest (map data, lightmap pages, entities), the
light floor, spawns in open space, PVS, the navmesh's reach from the spawns
and every entity against the schema ([grimc.md](grimc.md)). It knows nothing
about sites or rounds.

The game's map rules are game code: `map_rules_check(world)` reads the map
through the engine's loader (a `GameWorld`), builds the bots' annotations
(`BotAnnotations`: the two Nexus volumes, the spawn centres, the
`info_nav_hint` points; [bots.md](bots.md) 2) and measures:

| Rule | Limit | How |
|---|---|---|
| Navmesh, both sites on it, the two spawns on one connected mesh | yes | `NavMesh::reachable_poly_count` from both spawn centres |
| Every team spawn inside its team's buy zone | 0 outside | `GameWorld::in_buy_zone` |
| Covenant spawn -> each Nexus | 18-24 s | the fastest route (below) |
| Warden spawn -> each Nexus | 7-12 s | |
| Rotation Nexus A <-> Nexus B | 12-18 s | |
| The Wardens' lead at the contested mid choke | 2-4 s | Covenant time minus Warden time to the choke hint nearest to the middle between the spawns |
| Plant spot hints per site, all inside the Nexus | >= 1, 0 outside | `info_nav_hint` kind 3, nearest site |
| Warden hold hints per site | >= 2 | kind 0, team Wardens or both |
| Covenant post-plant hints per site | >= 1 | kind 0, team Covenant |
| Retake path hints per site | >= 1 | kind 4 |
| Choke and sniper spot hints | >= 1 each | kinds 2 and 1 |
| Hints off the navmesh, hints unreachable from a spawn | 0 | snapped within 96 u; a complete path from both spawns |
| Longest sightline | <= 4,000 u | standing eyes (64 u) over every pair of playable navmesh polygons more than 2,400 u apart |

**Timings.** A route is a navmesh path at 240 u/s (a rifle's run) from a
spawn centre to a Nexus centre: the fastest of the direct path and the paths
through each choke hint, so a route that a gate makes slow is beaten by the
lane around it. A route that crosses a timed portcullis waits there until
the gate lets a standing player through: `open_delay` seconds after the
freeze time ends plus 72 u of rise at the gate's speed (`map_route_seconds`).

**Playable polygons.** The mesh also covers the roof of the map's sealing
brushes; the sightline rule only uses polygons queries use
(`NavMesh::poly_usable`, [nav.md](nav.md) §1) with a path from the
Covenant spawn. (A path query snaps a roof's centre to the floor below, so
the path alone let roofs through: until 2026-12-19 the rule measured 3,804
u from a point at (−2043 −1595) no spawn reaches.)

## 2. Ashford Keep (`ashford_keep`)

The gray box `ashford_gb` (Phase 1, frozen for M5) stays as a test map; the
shipped map is built from its layout by `ashford_keep.py`, which only adds
to it, plus three layout decisions taken in M7 to meet the §14.1 timings:

1. **The timed portcullis.** The gatehouse gate is a `func_portcullis`
   (`open_delay` 8, speed 96): the Sunder rules close it at every round
   start and it rises 8 s after the freeze time ends (sandbox: 8 s after the
   map starts). It was a `func_door` that opened on the first touch, which
   made the Covenant's mid routes 13-15 s.
2. **Spawns.** The Covenant stands in the west half of its yard (the
   catacomb route to B was 17.6 s); the Wardens stand in the north-east
   corner of their hall.
3. **The Warden barricade.** A 96-unit stone barricade across the west half
   of `ws_south` (`x -192..64, y 1168..1200`): the Wardens' way to A goes
   round its east end (it was 6.1 s); the way to mid and to B is unchanged.
   It is standing cover, and leaves a 128-unit main corridor.

Measured on the compiled map (`map_rules_test`, GCC 13):

| Rule | ashford_keep |
|---|---:|
| Covenant -> A / B | 22.3 s (through mid, after the gate) / 18.8 s (catacombs) |
| Wardens -> A / B | 7.2 s / 7.3 s |
| Rotation A <-> B | 12.4 s |
| Wardens' lead at the mid choke (the gate's north arch) | 2.3 s |
| Longest sightline | 3,714 u (A yard to the catacomb door, along the south approaches: (−1952 −1600) to (1760 −1483)) |
| Hints | 3 plant spots, 4 Warden holds, 2 post-plant spots and 2 retake paths per site; 8 chokes; 4 sniper spots |

`grimc validate` with the project's budget profile: map data 1.84 / 48 MB,
lightmap pages 2 / 8, 144 / 512 entities, no luxel under the light floor
(min 16, mean 63), 76% of clusters culled from the spawns.

**Temporary art (§4.6).** The gray-box textures become the Ashford Keep set
(`ak_cobble`, `ak_wall`, `ak_trim`, `wood_plank1` ceilings), the site floors
carry carved A / B markers (`ak_nexus_a` warm, `ak_nexus_b` cool), banners in
the team colours hang in both spawns (`ak_banner_cov`, `ak_banner_war`), an
A or B plaque (`ak_sign_a`, `ak_sign_b`) marks every site entrance, and two
braziers flank the throne. Nexus A keeps its torches (warm), Nexus B its
violet lanterns and moonlight (cool). Players read team first: the Covenant
model wears a robe, an ember hood and a cloak, the Warden model a robe, an azure pointed hat and a mantle
([client.md](client.md)). All of it is generated by `tools/content_gen`
(original, deterministic); final art is Phase 3 and keeps this layout.

## 3. Bots and the gate

Bots walk the navmesh, where the portcullis is passable (only `nav_blocker`
classes cut the mesh, [nav.md](nav.md) 1). A bot that reaches the closed gate
waits under it until it rises (at most about 8 s after the freeze time, under
the 10 s stuck report). Headless matches on `ashford_keep`: the M7 status
report.

## 4. Known limits

* Timings use one speed for everyone (240 u/s); a team carrying slower
  items arrives later, a bunny-hopper earlier.
* "Fastest route" is the direct path or a path through one choke hint: a
  map whose best route needs two detours around a gate would be measured
  too slow.
* The sightline rule samples polygon centres (at most 1,200 polygons): a
  sightline between two points of large polygons can be a little longer.
