# Maps

How maps are made, compiled and judged. Generated maps come from Python layouts; hand-made ones from
[TrenchBroom](../editor/trenchbroom/README.md).

> **`content/maps/*.map` are generated files.** Git ignores them. `tools/build_content.py` writes
> them from `tools/content_gen/mapgen/layouts/<map>.py` whenever they are missing or older than the generator. To change
> a map, change its layout script. You may open a generated map in TrenchBroom to look around, but **edits made there
> are not tracked and are overwritten** the next time the generator or a layout changes.

## 1. The maps

| Map | What it is |
|---|---|
| `ashford_keep`, `mirewood_abbey`, `velthar_spire`, `emberforge`, `frostmere_harbor` | the five shipped maps, listed in `content/defs/maps.gdf`. The docstring of each layout holds its plan, callouts, skill routes and light plan |
| `ashford_gb` | the test keep: a small, complete Sunder map in gray, in the design of the shipped ones. It stays still while they are improved, so tests can rely on it |
| `ashford_mvp` | the same plan in Ashford's art, for the render cases, the bot tests and the bunny-hop demo |
| `gb_box`, `lab_movement` | gray boxes: a room with one of each obstacle and mover, lanes for every movement skill |
| `spike_d` | a firing range with 15 dummies (`+spike_d_range`) |
| `tests/data/maps/`, `rt_*` | small rooms for the tool and render tests; only these may be darker than the light floor |

**When the design changes, so does the test keep.** It passes the same rules as the shipped maps, so the tests
never prove something about a kind of map the game no longer has. Change the plan in `ashford_gb.py` (the art follows),
then its `.route.gdf` files, the coordinates in `tests/render/cases.json` and the goldens
([testing.md](testing.md#2-goldens)).

## 2. The work loop

1. Draw three lanes, the middle and three entrances per site on paper (section 5).
2. Write the layout (section 3): air boxes first, then spawns, sites, hints and lights.
3. Run the report, look at its pictures, fix, repeat:

   ```bash
   python3 tools/ci/map_report.py my_map --build build/linux-gcc --out /tmp/my_map
   ```

   It compiles in the `--out` directory only and reuses unchanged steps: moving a spawn takes seconds, changing a light
   only relights. `plan.png` shows the plan with hints and lights, `pace.png` which team reaches each place first,
   `contact.png` eye-level views. `--fast` skips bounce light (rooms read about 40% darker), `--no-shots` the pictures,
   `--bots 8` plays matches.
4. When it is clean, register the layout: import it in `mapgen/layouts/__init__.py`, append it to `ALL`, add it to
   `content/defs/maps.gdf`, and build the content.

## 3. The layout contract

A module `mapgen/layouts/<name>.py` defines:

| Name | Meaning |
|---|---|
| `NAME`, `TITLE` | the map name (the file name) and the title players see |
| `build() -> MapFile` | the whole map; deterministic: no clock, no unseeded randomness |
| `negative_space() -> NegativeSpace` | optional: lets the report draw rooms and check their sizes and doorways |

```python
ns = NegativeSpace((-3200, -2800, -256), (3200, 2800, 768), sky_texture="sky_gold", filler="ak_sandstone")
ns.add("court", (-1536, -1024, 0), (512, 1024, 512), floor="ak_yard", wall="ak_sandstone", sky=True)
ns.add("corr_e", (512, -96, 0), (768, 96, 192), floor="ak_flagstone", wall="ak_sandstone", ceil="ak_timber")
ns.check_connections([("court", "corr_e")])        # every opening, as planned
m = MapFile(TITLE)
m.world(ns.build())
P.spawns("covenant", points, exits).place(m)       # from mapgen import prefabs as P, lighting as L, dressing as D
```

* **Describe the air, not the walls.** Everything outside the boxes is solid, so a map cannot leak. Boxes that share a
  face are connected; a doorway is a small box between two rooms. `check_connections` turns an accidental hole into an
  error.
* All sky-topped boxes have the same top height.
* Structure (walls, stairs, ledges, piers) is world geometry, cover is `func_detail`, and trim is a **ghost**
  (`func_detail_illusionary`: drawn, never solid), so that a player who runs along a wall never catches on it. The
  prefabs do this.
* **What stands on a floor is in one table.** `COVER` lists every loose piece as (corner, opposite corner, height,
  floor), `PIERS` everything that carries a ceiling, each group under a comment that says what it is for. `P.cover` and
  `P.pier` build them in the map's `SKIN`. What has no line in these tables does not stand there.
* Use the **prefabs** in `mapgen/prefabs/` (`arch cover decor lights signs gameplay`; `metrics` holds the allowed
  heights): they have the right cover heights, clip brushes, lights and sounds. `P.merge([...]).place(m)` puts many into
  one `func_detail`. `dressing.dress` gives a room its cornice, pilasters, beams and floor border, `dressing.passage` a
  doorway its arch and frame; both keep clear of openings and heads.
* **Fire hangs on walls.** `dressing.fires` builds a table of (point on the wall, facing, great or not) into
  `P.wall_torch`; `P.hearth` is a fire behind a grate in a recess of the wall, listed in `AIR` like a room.
* `kit_skill` marks jumpable ledges and gap edges of skill routes and nothing else.

**Light** (`mapgen/lighting.py`): pick `GOLDEN_HOUR`, `OVERCAST` or `INDOOR`, call `L.apply` and `L.map_params`,
`L.fill_lights` in every roofed room, `L.site_light` at both sites, and place fixtures. A compiled luxel byte is about
half the light value and 128 is full bright. The sky only lights what sees much of it, so narrow shafts need fill lights
too. One face holds at most four light styles: leave the `style` off some fixtures in a hall with many.

**What Sunder needs**

* five `info_player_covenant` and five `info_player_warden` inside their team's `func_buyzone`, plus one
  `info_player_start`; every spawn looks at a way out;
* two `func_nexus` with `site` A and B, 384 to 640 u across;
* `info_map_params` with the sky name (its default would win over the sky texture);
* `info_nav_hint` points for the bots, on the walkable floor:

| Kind | Meaning | At least |
|---|---|---|
| 0 | cover: with team Wardens or both, a hold; with team Covenant, a post-plant spot | 2 and 1 per site |
| 1 | sniper spot | 1 |
| 2 | choke; the one nearest the middle is the contested one | 1 |
| 3 | plant spot, inside the Nexus | 1 per site |
| 4 | retake path | 1 per site |
| 5, 6, 7 | jump, crouch-jump, avoid | – |

## 4. Compiling

```text
.map -> grimc bridge -> ericw-tools qbsp, vis, light -> convert -> .gbsp (geometry, PVS, lightmaps, collision, light grid, navmesh)
```

* `grimc` translates entities the external tools do not know (`light_environment` becomes sun keys, `light_spot` a
  `light`), runs the tools as child processes, converts the result, bakes the navmesh and refuses to write a file the
  engine would reject. Its errors name the brush, light or entity at fault with its line.
* Collision comes from the `.map` brushes, not from the BSP. The entity text comes from the source map too.
* `func_wall`, `func_plat` and `func_breakable` block the navmesh (`role nav_blocker`); doors do not. There are no links
  for jumps or drops.
* A light with a `targetname` gets a switchable style from 32 up, by first appearance.
* `grimc validate` checks the budgets of `content/game.gdf`: 45 MB in memory, 8 lightmap pages, 512 entities, at most 1%
  of the luxels below the light floor (22%; 12% for the test rooms in `test_maps`), spawns in the open and connected on
  the navmesh.
* `grimc info <file.gbsp>` prints what a map consists of.

**When a map is compiled again.** `tools/build_content.py` remembers what each map was made from: its `.map`, the sizes
of the textures it names, the materials, the schema, the compiler and its options. A changed layout rewrites and
compiles its own map only. `spike_d` and `lab_movement` are always compiled fast, because nobody judges their light. A
map made with `--fast` is never taken for a full one. Files of a deleted layout are deleted with it.

## 5. The rules a map must pass

`spellstrike_ds -nonet +map <name> +map_rules +quit` measures a compiled map; `map_report.py` and `dev.py validate` run
it for the shipped maps and the test keep. Times are at 240 u/s along the navmesh. The limits live in
`game/server/map_rules.h`.

| Rule | Limit |
|---|---|
| Covenant spawn to each site / Wardens to each site / site to site | 12–18 s / 5–10 s / 7–14 s |
| Rushing teams first see each other | after 7–10 s, in at least 2 places |
| Separate places where the rushes meet within 15 s | 3–5 |
| Wardens reach the middle earlier by | 0–2.5 s, and never later when both teams bunny-hop |
| Way to a site through the middle | at most 4 s longer than the fastest |
| Longest view; views over 2,200 u | 2,800 u; at most 2 |
| Walkable area | 2,800–4,200 × 2,200–3,500 u |
| Views between the buy zones, or from a spawn to where the enemy can be within 7 s | none; gratings and windows count as open |

`map_report.py` adds: mean light 85–150, no room over 1,152 u long and no yard over 1,408 u, at least 90 different
textures (a warning until the map is in `maps.gdf`), allowed cover and ledge heights. Bots should give each side 35–65%
of the rounds over 20 matches.

It also fails on **clutter**: anything solid between 18 and 104 u above a floor must be at least 48 u long, enough to
hide behind, and a solid thing against a wall must stand at least 24 u out from it. What is smaller hides nobody and
only stops people: remove it, make it cover, or make it a ghost. The report prints how many solid things a map has.
And it fails on a **fire within reach**: a flame burns over 104 u up on a wall, or in the recess of a hearth.

What needs no compile (spawns, sites, doorways, rooms, clutter, fires) is checked for the shipped maps
and the test keep by the tool tests, so by `dev.py lint` and on every push.

Contact comes too early: put a bend or a solid mass between the first two places that see each other (the report names
them). Too late: shorten the lane; 1 s of running is 240 u, and spawn to spawn through the middle is about 3,600 to
4,200 u.

## 6. Design rules the tools do not check

**Form follows function.** A map is a place to fight in, not a place to furnish. Every wall, step, block and light has
a job in the round, and whoever adds one can name it: it is cover for a hold or a post-plant, it cuts a view, it splits
a way in two, it opens a route, or it shows where one is. What has no job is left out, however nice it looks. Beauty
comes from the shape of the rooms, the architecture that carries them, the textures and the light. So there are no
crates, barrels, tables, carts, trees or rubble; a landmark is part of the building, stands on a piece of cover or rises
over the roofs; spawns are empty; and the edge of the map is a wall one can see, never a railing with a clip brush.

**One look for cover.** All cover of a map is the same plain block with a bright line under its top edge, so a player
knows from across a yard what hides them and what they can shoot over. A room has the least that makes it work: usually
one block between two doors, and three to six pieces on a site that serve attackers and defenders alike. A piece
stands flush with a wall or leaves at least 64 u: players squeeze through less, bots do not, and a corner behind it
becomes a trap for them.

**Layout.** Three lanes and three to five connectors that tie the middle to both lanes on both sides. Each site has
three or more entrances, one strong and one exposed hold, and can be retaken from two directions. No strong position has
only one approach. A timed gate, if any, opens within 12 s and is never the only way.

**Sizes.** Main doorways 192–320 u, connectors 96–160 u, nothing between 64 and 96. A fog cloud is 288 u across and a
wall 192–256 u wide, so a doorway of up to 256 u can be sealed by one spell: no more than one such entrance per site is
the aim, and the compact maps miss it.

**Heights.** Cover is 40 (crouching) or 96 (standing) and never in between, so nobody shows only a head. Ledges are
32–40 (jump), 56 (crouch-jump) or 64 and more (not alone). Gaps on main routes are at most 160 u.

**Skill routes.** Three to six per map, each optional, saving at most 3 s, marked with `kit_skill`. Every main route
works without a jump.

**Fair fights.** Cover works from both directions. Long views have a covered way round. No bright light behind a
doorway. Walls at player height are plain and mid-tone; decoration is flat or hangs above 104 u. Each lane has its own
floor near the site, so steps tell where an attack comes from.

**Orientation.** One landmark per area, plaques at the forks, and the colour of the fire: amber torches lead to A, blue
ones (witch fire) to B. The round medallion in the floor marks a Nexus and nothing else.

**Speed.** Every lane bends at least once, outdoor walls are 288 u or higher, small geometry is detail.
