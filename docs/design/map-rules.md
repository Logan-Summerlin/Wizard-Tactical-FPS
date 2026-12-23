# Map rules and Ashford Keep's MVP layout

How SPELLSTRIKE checks that a compiled map plays the way the plans say, and
what the MVP map, `ashford_keep`, is made of. The bands are
[PREALPHA_PLAN §4.2](../PREALPHA_PLAN.md#42-size-and-spawns) for the five
pre-alpha maps (D-41, compact since D-42, [open-decisions.md](open-decisions.md)) and
[PROJECT_PLAN §14.1](../PROJECT_PLAN.md#141-scale-and-metrics) for the MVP
layout ([MVP_PLAN.md](../MVP_PLAN.md) §4.4, §4.6 and M7); the validation is
§14.7. Map sources and their generator:
[content/maps/README.md](../../content/maps/README.md); the design rules
behind the numbers: [map-design-principles.md](map-design-principles.md).

| Part | Code |
|---|---|
| The limit sets, timings, hint coverage, the report and its lines | `game/server/map_rules.{h,cpp}` |
| Sight (`MapSight`), sightlines and lanes, the envelope, spawn sight | `game/server/map_rules_sight.{h,cpp}` |
| Where two rushing teams meet: first contact, engagement areas, the way through mid | `game/server/map_rules_contact.cpp` |
| The console command `map_rules` | `game/server/sv_commands.cpp` |
| Tests (each rule on small baked maps, then the MVP map) | `tests/unit/bots/map_rules_test.cpp` |
| The MVP layout | `tools/content_gen/mapgen/layouts/ashford_keep.py` (finishes `ashford_gb.py`) |
| The timed portcullis in a Sunder round | `game/server/sv_sunder.cpp` (`close_gates`, `time_gates`) |
| Running them | `spellstrike_ds ... +map <name> +map_rules +quit` (§3); `python3 tools/dev.py validate` (the tests, with the MVP map when `<build>/base` has it); the CI `content` job |

## 1. Two layers of validation

`grimc validate` checks what any project's map needs: the map loads, the
budget profile of the manifest for that map (map data, lightmap pages,
entities, the light floor: 22% for SPELLSTRIKE's shipped maps, 12% for the
gray-box and test maps, [projects.md](projects.md) 1), spawns in open
space, PVS, the navmesh's reach from the spawns and every entity against the
schema ([grimc.md](grimc.md) 5). It knows nothing about sites or rounds.

The game's map rules are game code: `map_rules_check(world, limits)` reads
the map through the engine's loader (a `GameWorld`), builds the bots'
annotations (`BotAnnotations`: the two Nexus volumes, the spawn centres, the
`info_nav_hint` points; [bots.md](bots.md) 2) and measures the rules of §2.

## 2. The rules

Two named limit sets (`MapRuleLimits`, `map_rule_limits(MapRuleSet)`): the
member defaults are the **pre-alpha** set, the default everywhere; the
**MVP** set changes the four timing bands and the longest sightline and turns
off the rules the pre-alpha added. Every value is written once.

| Key (report) | Pre-alpha | MVP | How |
|---|---|---|---|
| `navmesh`, `sites_on_navmesh`, `spawns_connected` | yes, 2, yes | same | `NavMesh::reachable_poly_count` from both spawn centres |
| `spawns_outside_buy_zone` | 0 | same | `GameWorld::in_buy_zone` |
| `covenant_to_a_s`, `covenant_to_b_s` | 12–18 s | 18–24 s | the fastest route (below) |
| `wardens_to_a_s`, `wardens_to_b_s` | 5–10 s | 7–12 s | |
| `rotation_s` (Nexus A <-> B) | 7–14 s | 12–18 s | |
| `mid_lead_s` | 0–2.5 s | 2–4 s | Covenant time minus Warden time to the choke hint nearest to the middle between the spawns |
| `mid_lead_bhop_s` | ≥ 0 s | not checked | the same at 288 u/s (`run_speed` x `bhop_cap` 1.20: both sides bunny-hop), the gates still waiting on their timers |
| `a_plant_spot_hints`, `a_plant_spots_outside_nexus` (and `b_`) | ≥ 1, 0 | same | `info_nav_hint` kind 3, nearest site |
| `a_warden_hold_hints` (and `b_`) | ≥ 2 | same | kind 0, team Wardens or both |
| `a_covenant_post_plant_hints` (and `b_`) | ≥ 1 | same | kind 0, team Covenant |
| `a_retake_path_hints` (and `b_`) | ≥ 1 | same | kind 4 |
| `choke_hints`, `sniper_spot_hints` | ≥ 1 each | same | kinds 2 and 1 |
| `hints_off_navmesh`, `hints_unreachable` | 0 | same | snapped within 96 u; a complete path from both spawns |
| `first_contact_s` | 7–10 s | not checked | the first moment a Covenant and a Warden player can see each other when both rush (*Engagement areas* below) |
| `early_engagement_areas` | ≥ 2 | not checked | engagement areas whose own first contact lies in 7–10 s |
| `engagement_areas` | 3–5 | not checked | separate areas in which the rushes meet with a contact within 15 s |
| `mid_detour_a_s`, `mid_detour_b_s` | 0–4 s | not checked | Covenant spawn → contested mid choke → site, minus the fastest way: how well mid ties into both lanes |
| `longest_sightline_u` | ≤ 2,800 u | ≤ 4,000 u | standing eyes (64 u) over every pair of playable navmesh polygons more than 1,800 u (MVP 2,400 u) apart; traced like a spell (`kMaskShot`) |
| `long_sightline_lanes` | ≤ 2 | not checked | clear lines over 2,200 u; a line whose two ends both lie within 512 u of the ends of a lane already counted is that lane |
| `envelope_long_u`, `envelope_short_u` | 2,800–4,200 u, 2,200–3,500 u | not checked | the bounds of the playable navmesh polygons (`NavMesh::poly_bounds`) |
| `spawn_sight_buy_zones` | 0 | not checked | clear lines between the two teams' standing eyes over every spawn point and a grid in each buy zone (≥ 128 u apart, ≤ 128 points a zone) |
| `spawn_sight_early_reach` | 0 | not checked | clear lines from a team's spawn points to every playable polygon the other team reaches within 7 s (both directions) |

**Timings.** A route is a navmesh path at 240 u/s (a rifle's run) from a
spawn centre to a Nexus centre: the fastest of the direct path and the paths
through each choke hint, so a route that a gate makes slow is beaten by the
lane around it. A route that crosses a timed portcullis waits there until
the gate lets a standing player through: `open_delay` seconds after the
freeze time ends plus 72 u of rise at the gate's speed (`map_route_seconds`).
The bunny-hop pass repeats the mid lead at 288 u/s: the Wardens wait at a
gate on their way whatever their speed, so a gate on their side costs them
lead when both sides hop.

**Engagement areas** (`map_rules_contact.cpp`; the lead's principle of
2026-12-23: two teams that run at each other fight within 7 to 10 seconds in
at least two places, and in 3 to 5 places within 15 seconds). Every playable
polygon, and a 128 u grid inside large ones, is a sample with the time each
team needs to run there. The **front** is the samples both teams reach
within 0.6 s of each other. Every route between the spawns crosses the front
exactly where two rushes on it meet, so each connected piece of the front
(samples at most 448 u of walking apart) is one engagement area: a choke, a
court, a site entry. Two doors into the same court join into one area.

* `first_contact_s` is the earliest time *t* at which some place a Covenant
  player reaches by *t* and some place a Warden reaches by *t* have a clear
  line between their eyes. No player can see an enemy earlier, whatever the
  two teams do.
* An area's own contact is the same, among the samples nearer (on foot,
  within 1,500 u) to that area than to any other, and never later than the
  moment both teams stand in it. A contact in 7–10 s makes it an *early* area.

**Playable polygons.** The mesh also covers the roof of the map's sealing
brushes; the rules only use polygons queries use (`NavMesh::poly_usable`,
[nav.md](nav.md) §1): those a spawn point reaches. (A path query snaps a
roof's centre to the floor below, so a path alone let roofs through: until
2026-12-19 the sightline rule measured 3,804 u from a point at (−2043
−1595) no spawn reaches.)

**Spawn sight: what a player sees through** (`MapSight`). The collision
world has no "see-through" contents bit: a grating is a solid brush, so a
spell trace stops at it while the eye does not. The rule traces with
`kMaskShot` and, when the hit brush is see-through, continues from 1 u
inside it (a trace that starts inside a brush leaves it freely), up to 32
layers. A brush is see-through when:

* any of its render faces is alpha-tested (a `{` texture: gratings, fences,
  leaded windows; found through the faces on the brush's sides, the way
  `compute_brush_surfaces` maps brushes to materials), or
* it belongs to a `func_wall` (windows, grates, walls toggled away), a
  `func_portcullis` (bars, open or not), a `func_breakable` of material
  Glass, or a `func_door` that a player can open in the first seconds:
  without a targetname (touch and +use open it), starting open, or opened
  by damage (`health`).

A `func_door` with a targetname opens only when the map triggers it and
counts as **closed**: that is the way to put an opaque door between the
spawns. Everything else of the collision world blocks sight. The choice
keeps the engine out of it (no new contents bit, no recompile of old maps)
and errs towards "visible": a map that passes cannot show a spawn through
anything a player sees through.

**Early reach.** The places a team reaches within 7 s of the freeze ending:
playable polygons whose direct navmesh path from one of the team's spawn
points takes at most 7 s at 240 u/s, gates waiting (`map_direct_seconds`).
The rule looks from every spawn point of the other team at each of them.

Speed of the rules: they run once on a loaded map; on the MVP map the whole
`spellstrike_ds ... +map_rules +quit` run, map load included, takes 0.07 s
on this VM, and the eleven map-rules tests together about 1 s.

## 3. The `map_rules` command

A server command (dedicated and listen server):

```text
map_rules            the pre-alpha limits
map_rules mvp        the MVP limits
```

It checks the loaded map and logs one line per rule, a detail line where a
mapper needs a place, and a verdict:

```text
map_rules: map <map> limits <prealpha|mvp>
map_rules: <key> = <value> [<lo>..<hi>] PASS|FAIL
map_rules: <key> detail: <text>
map_rules: PASS
map_rules: FAIL (<n> rule(s))
```

Values and bounds are printed with `%g` (6 significant digits; `inf` for no
upper bound). A command without a map logs `map_rules: FAIL (no map
running)`; an unknown argument logs the usage only. Headless, against any
compiled map:

```bash
build/linux-gcc/bin/spellstrike_ds -basedir build/linux-gcc/base [-game <dir>] -nonet \
    +map <name> +map_rules +quit
```

`-game <dir>` mounts another game directory over the base (its loose files
and `*.gpk` packs, as the client's `-game`): put a freshly compiled
`maps/<name>.gbsp` (and its `.route.gdf`) there. The process exits 0
whatever the verdict; the tool that reads the log decides. Details:

* `longest_sightline_u detail: from (x y z) to (x y z)`: the two standing
  eyes of the longest clear line.
* `first_contact_s detail: covenant (x y z) and wardens (x y z)`: the
  places (on the floor) of the first two players who see each other. Too
  early: put a bend, a jog or a solid mass between them.
* `engagement_areas detail: (x y) <t> s from (x y) to (x y); ...`: each
  area's meeting place, its contact, and the Covenant and Warden places
  that see each other then.
* `long_sightline_lanes detail: (x y)-(x y) <length> u; ...`: the lanes
  counted, in the order found.
* `envelope_long_u detail: x <min>..<max> y <min>..<max>`: the bounds.
* `spawn_sight_buy_zones detail: covenant (x y z) sees wardens (x y z)`:
  the first pair of eyes (64 u above the floor) with a clear line. The
  value is the number of such pairs.
* `spawn_sight_early_reach detail: <team> spawn (x y z) sees (x y z),
  <other team> reach it in <t> s`: the first spawn point's eye, the eye
  over the polygon it sees, and how soon the enemy stands there. Fix it by
  blocking that line (an opaque world or `func_detail` brush, a door with a
  targetname) or by moving the place out of the enemy's first 7 s.

`map_pace` prints what the contact rules measured, for a picture
(`map_report.py`'s `pace.png`): when each team can stand at each sampled
place, and the engagement areas with the places of their first sight:

```text
map_pace: place <x> <y> <z> covenant <s> wardens <s>
map_pace: area <x> <y> <z> contact <s> from <x> <y> <z> to <x> <y> <z>
```

On the MVP layout the pre-alpha check finds what the lead found: 10 rules
fail, among them the envelope, the long lanes and `wardens spawn (128 1680 66) sees (-77 -1473 66), covenant
reach it in 0.6 s`, a line the length of the map. The bunny-hop lead (3.4
s) and the buy-zone sight (0 pairs) pass. (Measured with the first pre-alpha
limits, 2026-12-20.)

## 4. Ashford Keep, the MVP layout (`ashford_keep`)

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

It is the layout the lead found at least 30% too small, with the Wardens
in sight of the Covenant from their spawn (PREALPHA_PLAN §4.2). It stays in
the tree as a test map, checked with the **MVP limits**
(`map_rules_test`, "the MVP map passes every MVP rule"); it is renamed
`ashford_mvp` when the rebuilt `ashford_keep` arrives (one line in the test,
`kMvpMap`, one in `tools/dev.py`, `MVP_MAP`, and the `test_maps` list of
`content/game.gdf`).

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

## 5. Bots and the gate

Bots walk the navmesh, where the portcullis is passable (only `nav_blocker`
classes cut the mesh, [nav.md](nav.md) 1). A bot that reaches the closed gate
waits under it until it rises (at most about 8 s after the freeze time, under
the 10 s stuck report). Headless matches on `ashford_keep`: the M7 status
report.

## 6. Known limits

* Timings use one speed for everyone (240 u/s, and 288 u/s for the
  bunny-hop pass of the mid lead); a team carrying slower items arrives
  later.
* "Fastest route" is the direct path or a path through one choke hint: a
  map whose best route needs two detours around a gate would be measured
  too slow.
* The sightline and lane rules sample polygon centres (at most 1,200
  polygons): a sightline between two points of large polygons can be a
  little longer, and a corridor that is one long polygon has no ends to
  measure from.
* Lanes are counted greedily in sample order: a line counts as a new lane
  unless both its ends lie within 512 u of a lane already counted, so two
  lines that share one end are two lanes.
* Spawn sight: the early-reach set is measured with direct navmesh paths
  (no detour through a choke hint) from each spawn point, so a gate that a
  detour avoids can make it a little small. A door with a targetname counts
  as closed whatever triggers it; the mapper keeps its trigger out of the
  first 8 s. Polygon centres again: a big polygon is one sample.
* The envelope is the walkable navmesh, 24 u (the agent radius) inside the
  walls on every side: it is 48 u shorter than the floor between the walls.
* First contact is optimistic for the rushers: it takes the fastest path to
  every place, so a team that splits up or stops to throw meets later. The
  samples are 128 u apart, so a contact is known to about half a second.
* An area is a piece of floor, not a tactic: a wide court with two doors on
  one side is one area, a balcony over a hall is its own area when no short
  way joins them.
