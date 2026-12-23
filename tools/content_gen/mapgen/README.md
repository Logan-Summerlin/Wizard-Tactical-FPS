# mapgen: the map kit and the Valve 220 map generator

`mapgen` is a small Python library that writes TrenchBroom-compatible
**Valve 220** `.map` files, plus the layouts of the committed maps and the
**map kit** of the pre-alpha (PREALPHA_PLAN §4.4): prefabs, theme textures,
lighting recipes and `tools/ci/map_report.py`. The first half of this file
is the **authoring guide** a map author follows; the second half is the
library and bridge reference (`grimc bridge` / `bridge_check.py`, ADR-0005,
`docs/design/architecture.md` §7, the ericw-tools translation table).

```text
tools/content_gen/
  build_maps.py          generate content/maps/*.map (deterministic; --check, --preview DIR)
  bridge_check.py        compile maps with ericw-tools via the bridge steps; print stats
  assets/theme_textures.py  the five theme texture sets and the kit textures (patterns: paint.py, ornament.py, hangings.py)
  mapgen/
    geometry.py          vectors, Face, Brush, plane winding, Valve 220 texture axes
    brushes.py           box, extrude, wedge, ramp, ridge, slope_strip, stairs, prism, hollow_room
    negspace.py          NegativeSpace: air boxes -> sealed structural solid
    dressing.py          a room's free wall runs; cornices, shafts, beams and hanging places on them
    mapfile.py           MapFile/Entity writer, minimal .map reader
    textures.py          texture table (names, sizes, prefixes, liquid file names)
    lighting.py          lighting recipes: golden_hour, overcast, indoor; fill and site lights
    prefabs/             the prefab library (arch, props, decor, lights, signs, gameplay, metrics)
    fgd.py               FGD parser; maps are validated against spellstrike.fgd
    gdf_check.py         syntax and cross-reference checks for content/defs/*.gdf
    preview.py           plan-view PNGs (build_maps --preview; map_report's annotated plan)
    selftest.py          geometry, layouts and prefab self-test
    layouts/             gb_box, lab_movement, ashford_gb, ashford_mvp (test maps); the five shipped maps
tools/ci/map_report.py   compile one map in a scratch directory and report on it
```

# Part 1: authoring a pre-alpha map

## 1. The work loop

1. Paper plan: three lanes, the mid choke, each site's three entrances
   (map-design-principles P1), the motifs of its §4 you use, the skill routes.
2. Write the layout module (section 2) with gray-box textures or the theme
   straight away; air boxes first, then spawns, sites, hints and lights.
3. Run the report, look at the pictures, fix, repeat:

   ```sh
   python3 tools/ci/map_report.py tools/content_gen/mapgen/layouts/my_map.py --out /tmp/r/my_map
   python3 tools/ci/map_report.py my_map --out /tmp/r/my_map --fast --no-shots   # quick layout pass
   python3 tools/ci/map_report.py my_map --out /tmp/r/my_map --no-shots --bots 8  # is it fair?
   ```

   It compiles the map into `--out` (never into `content/` or `build/`),
   prints every finding, and writes `plan.png`, `pace.png`, `shots/*.png` and
   `contact.png` there. Read `plan.png` and `contact.png` every iteration, and
   `pace.png` while the layout moves: it shows who is first in every room,
   where the front runs and where two rushes meet.
   Use the same `--out` again: only what changed is compiled (a moved spawn or
   hint takes seconds, a light the lighting alone; `--full` compiles all).
   `--fast` skips the bounce and supersampling passes: rooms read about 40%
   darker, so judge light only on a full compile.
4. When the report is clean (exit status 0) and the bot matches of
   PREALPHA_PLAN §4.5 pass, register the layout (section 2), run
   `build_maps.py`, fill in the map's section of `content/maps/README.md`.

## 2. The layout module contract

A layout is a module in `mapgen/layouts/` that exposes:

| Name | What |
|---|---|
| `NAME` | the map name: `content/maps/<NAME>.map`, `+map <NAME>` |
| `TITLE` | worldspawn `message` |
| `build() -> MapFile` | the whole map, **deterministic** (no clocks, no unseeded randomness; `selftest.py` builds every layout twice and compares) |
| `negative_space() -> NegativeSpace` | optional: the air boxes; `build_maps.py --preview` and `map_report.py` draw them and check doorways, rooms and yards |

`build_maps.py` imports `mapgen.layouts.ALL`, builds each layout, checks
every entity class and key against `editor/trenchbroom/spellstrike.fgd`
(fails otherwise) and writes the `.map`. **Register a map** by importing its
module in `layouts/__init__.py` and appending it to `ALL` -- only when it is
finished: a registered map is compiled by every content build and CI.
`map_report.py` takes an unregistered layout by module name or file path.

## 3. Negative space: describe the air

```python
from mapgen import MapFile, NegativeSpace
from mapgen import lighting as L
from mapgen import prefabs as P

ns = NegativeSpace((-3200, -2800, -256), (3200, 2800, 768), sky_texture="sky_gold", filler="ak_sandstone")
ns.add("court", (-1536, -1024, 0), (512, 1024, 512), floor="ak_yard", wall="ak_sandstone", sky=True)
ns.add("corr_e", (512, -96, 0), (768, 96, 192), floor="ak_flagstone", wall="ak_sandstone", ceil="ak_timber")
ns.check_connections([("court", "corr_e"), ...])   # every opening, as planned
m = MapFile(TITLE)
m.world(ns.build())
```

* Rooms, corridors and doorways are **air boxes**; everything else in the
  envelope becomes solid, so the map cannot leak and walls are as thick as
  the gaps you leave. Two boxes that share a face area are connected: a
  doorway is a small box between two rooms (its size is the doorway).
* Every sky-topped box has **the same top height** (one sky height per map).
* A box listed first owns an overlap (site floor markers before their room).
* `check_connections` makes an accidental hole a build error.
* The sky hides nothing: a room behind a sky face is drawn through it when it
  is potentially visible. Put real sky windows only in outer walls, and use a
  painted window (`vt_window`, `ak_window`) between two rooms.
* `wall=` takes one texture or a `Walls` (from `mapgen.negspace`): a base
  course, the field and a frieze, flush, each band's texture lined up with
  the band, the frieze dropped in low rooms:
  `Walls("ef_bigstone", ("ef_base", 64), ("ef_frieze", 64))`.
* Floors of different heights are boxes at different `z`; ramps and stairs
  are brushes added inside the air.

## 4. Prefabs (`mapgen.prefabs`)

Every function returns a `Prefab`; `prefab.place(m)` adds its world
brushes, its detail brushes (one `func_detail`) and its entities;
`P.merge([...]).place(m)` places many with one `func_detail`. Positions are
world coordinates, `facing` is `+x -x +y -y`, `across` is the axis `x` or
`y` a doorway spans. Pass the theme's texture names. All heights players
fight over come from `prefabs.metrics`: cover 40 (crouch) or 96 (standing),
ledges 40 / 56 / >= 64, skill gaps 216-224 (P22, P32).

**Architecture** (`prefabs.arch`)

| Prefab | One line |
|---|---|
| `arch(center, across, width, spring, top, depth, kind="round"/"pointed", wall=, trim=)` | `P.arch((560, 0, 0), "y", 192, 96, 192, 32, trim="ak_trim")` rounds the top of a 192 x 192 doorway; the curve takes `trim` |
| `arcade(start, along, bays, bay, spring, top, depth=, pier=)` | `P.arcade((-1536, 1040, 0), "+x", 8, 252, 114, 224, wall="ak_sandstone", trim="ak_trim")`: piers with arches between, wall up to `top` |
| `column(center, radius, z0, z1, shaft, ends)` / `column_square(...)` | `P.column((928, -480), 24, 0, 320, "vt_marble", "vt_brass")`: shaft with base and capital |
| `buttress(wall_point, facing, width, height, depth)` | `P.buttress((512, 600, 0), "-x", 64, 320, 64, "ak_sandstone")` |
| `beams(mins, maxs, across, spacing, ...)` | `P.beams(room_mins, room_maxs, "y", 256, texture="ak_timber")`: timber beams and corbels under a flat ceiling |
| `vault_ribs(mins, maxs, across, spacing, rise)` | `P.vault_ribs(hall_mins, hall_maxs, "x", 320, rise=80, texture="vt_marble")` |
| `window(center, facing, width, height, sill, wall_depth, frame=, pane=, shaft=)` | frames an opening the layout left; `pane="{grate1"` adds a see-through `func_wall`; `shaft=(260, colour)` a `light_spot` aimed into the room |
| `door_frame(center, across, width, height, depth, texture)` | jambs and lintel on both faces of a doorway |
| `stair_flight(base, facing, width, rise, texture, landing=, walls=)` | `P.stair_flight((-1056, -928, 0), "+x", 192, 192, walls="ak_sandstone")`: 16-high steps (world brushes), sloped side walls |
| `switchback(base, facing, width, rise, turn=)` | two flights and a half landing, returning beside the first |
| `spiral_stairs(center, z0, z1, radius=, per_turn=, start_deg=)` | pie-slice steps round a post (towers); 16 steps per turn = 256 headroom |
| `railing(a, b, height=40)` | posts, a top rail and a `clip` brush |
| `low_wall(a, b, height=40 or 96, cap=, structural=)` | cover wall; any other height is an error |
| `parapet(a, b, merlon=, crenel=)` | a 40 wall with 96 merlons |

**Props** (`prefabs.props`, all `func_detail`)

| Prefab | One line |
|---|---|
| `crate(floor, size, height)` / `crate_stack(floor, "low"/"tall"/"wide")` | 40 or 96 tops only; `tall` = a 56 step plus a crate |
| `barrel(floor)` / `barrels(floor, count)` | 40 tall; `sides="fm_barrel"` |
| `table(floor, facing)` | top at 40 |
| `bench(floor, facing, back=False)` | seat 16; `back=True` is a pew (40) |
| `bookshelf(floor, facing, length, height)` | >= 96, front face `vt_books` |
| `anvil(floor, facing)` | 40 |
| `forge(floor, facing, recipe, hood=ceiling)` | 40 hearth with `ef_ember` coals, its light, glow and crackle |
| `market_stall(floor, facing, canopy=)` | counter 40, canopy 108-136 |
| `tree(floor, leaves=)` | canopy underside 128 above the floor |
| `bush(floor, radius)` | solid 40: cover, not concealment (keep out of sight lines) |
| `boulder(floor, radius, 40 or 96, seed=)` | irregular frusta (off-grid vertices, exact planes) |
| `fence(a, b)` | posts, rails and a `clip` brush |

**Decoration** (`prefabs.decor`; heads stop at 72, so what hangs on a wall
stays above `P.CLEAR_HEIGHT` 104 or has no collision)

| Prefab | One line |
|---|---|
| `statue(floor, facing, "mage"/"king"/"knight", stone, trim)` | a figure on a plinth: solid standing cover |
| `urn(floor, stone, plant=)`, `lamp_post(floor, height, recipe)` | a planter (cover 40, the plant is drawn only), a street lamp with its light |
| `crystals(base, texture, size, down=)` / `stalactites(ceiling, texture, length)` | a glowing cluster with its light / dripstone |
| `wall_shaft(wall, facing, top, ...)`, `cornice(a, b, facing, texture)` | a half pillar on a corbel, a moulding under a ceiling (`dressing.dress` places both) |
| `ivy(wall, facing, width, height, texture)`, `cobweb(corner, facing)`, `shield(wall, facing, texture)` | cut-out sheets on a wall, no collision |
| `chain(ceiling, length, load)` | a chain with a `hook`, `cauldron`, `crate` or `cage` |
| `weapon_rack(floor, facing, texture)` | a rack against a wall |
| `gable_roof(mins, maxs, ridge, texture, gable)` | a pitched roof for the skyline |

Parts in `Prefab.ghost` become one `func_detail_illusionary`: drawn, but
players and spells pass (leaves, hangings).

**Light fixtures** (`prefabs.lights`): each places its `light` (strength
from the recipe), and a glow or a sound as the shipped maps do.

| Prefab | Light |
|---|---|
| `wall_torch(wall, facing, recipe)` | torch, style 1 flicker, ember sprite, `world/torch_loop` |
| `brazier(floor, recipe)` | fire 88 above the floor, style 1, glow, crackle; 40 tall (cover) |
| `hanging_lantern(ceiling, drop, recipe)` | candle colour, style 8 sway, glow |
| `arcane_lantern(wall, facing, recipe)` | violet, style 2 pulse, glow (cool site identity) |
| `candles(top, recipe)` | style 4, small glow |
| `chandelier(ceiling, drop, radius, recipe, colour=)` | an iron ring with eight candles: static fill for a hall |

**Signage** (`prefabs.signs`): `banner(wall, facing, "covenant"/"wardens")`
(64 x 128, crimson / sky blue, hang the bottom at 128), `plaque(wall,
facing, "A"/"B")` (64 x 64 beside each site entrance, facing the side
attackers come from), `floor_marker(center, "A"/"B", size=128)` (the carved
marker as a 2-unit slab), `hanging(wall, facing, texture, height=)` (a
tapestry, window, relief or shield at its own proportions),
`floor_inlay(center, texture, width, facing, disc=)` (a rug, or a round
medallion with `disc=True`). The texture faces exactly once and unmirrored.

**Gameplay** (`prefabs.gameplay`)

| Prefab | One line |
|---|---|
| `spawns(team, [(x, y), ...], exits)` | five `info_player_covenant` / `info_player_warden`, 40 above the floor, each looking at the nearest of `exits`, the doorways (x, y) out of the spawn room |
| `buy_zone(mins, maxs, team)` | `func_buyzone`; every spawn inside it |
| `nexus(mins, maxs, "A"/"B")` | the plant volume, 384-640 across (P13) |
| `sandbox_start(floor, yaw)` | the `info_player_start` every map needs (qbsp warns without one and the bridge fails) |
| `nav_hint(kind, x, y, z, team)` / `hints(rows)` | `info_nav_hint` (section 7) |
| `water_pool(mins, surface, "*mw_water")` | liquid world brush (Storm spells electrify it); dig the pool as an air box |
| `lava_pool(mins, surface, "*ef_lava", dmg=40)` | lava, a burning `trigger_hurt`, an orange light |
| `jump_pad(floor, height)` | `trigger_push` angle -1 (straight up; speed from `push_speed`), marked plate, glow, light |
| `teleporter(source, facing, dest, dest_yaw, name)` | framed doorway with `trigger_teleport` -> `info_teleport_destination`, pads and violet lights at both ends |
| `portcullis(center, across, width, height, open_delay=8)` | the one timed gate a map may have (P19: optional, open within 12 s); a grate, so it counts as open for sight |
| `barricade(center, across, width)` | `func_breakable` wood (P29: never the only way in) |
| `crouch_ledge(floor, facing)` | a 56 ledge whose lip wears `kit_skill` |
| `skill_gap(edge, facing, gap=220)` | trims both lips of a 216-224 strafe-jump gap |
| `fireball_step(floor, facing, height=128)` | a 96-160 ledge only a fireball jump reaches |

Every skill route wears the **one trim, `kit_skill`** (P23): ochre chevrons on
a dark band. Do not use it for anything else.

**Dressing a room** (`mapgen.dressing`): the free stretches of a room's walls
come from the neighbouring air boxes, so nothing hangs over a door.

```python
HALL = D.Style(cornice="ak_trim", shaft="ak_column", ends="ak_trim", beams="ak_timber")
D.dress(ns, "hall", HALL).place(m)                              # cornice, wall shafts, ceiling beams
P.merge(P.hanging((x, y, z), f, "ak_tapestry", 160)
        for x, y, z, f in D.spots(ns, "hall", 96, z=112, height=160)).place(m)
```

## 5. Themes

| Map | Prefix | Sky | Recipe |
|---|---|---|---|
| `ashford_keep` | `ak_` | `sky_gold` | golden_hour |
| `mirewood_abbey` | `mw_` | `sky_mire` | overcast |
| `velthar_spire` | `vt_` | `sky_stars` (through its windows) | indoor |
| `emberforge` | `ef_` | `sky_ember` (through the smoke shafts) | indoor |
| `frostmere_harbor` | `fm_` | `sky_aurora` | overcast (the quay's sky), fill lights and fixtures indoors |

The set of each map is in `tools/content_gen/README.md` ("Theme sets"):
walls and floors are mid-tone and calm (checked), one floor material per site
lane (P38), emissive textures above head height or on floors. `sky_dusk`
stays for the test maps. Mix in the generic set (`stone_*`, `wood_*`,
`metal_plate1`, `{grate1`, `crate1`) where a theme has no piece.

## 6. Lighting (`mapgen.lighting`)

```python
L.apply(m, L.GOLDEN_HOUR, sun_origin=(0, 0, 448))          # worldspawn keys + light_environment
L.map_params(m, L.GOLDEN_HOUR, (0, 0, 128), "sky_gold")    # info_map_params: round time 100, sky, fog
L.fill_lights(m, room_mins, room_maxs, L.INDOOR)           # every roofed room and every narrow sky shaft
L.site_light(m, nexus_centre, "A", L.INDOOR)               # warm A, cool B
P.wall_torch((x, y, 176), "+x", L.INDOOR).place(m)         # fixtures take the recipe for their strength
```

| Recipe | worldspawn | sun / sky dome (`light_environment`) | fill (value / wait / spacing) |
|---|---|---|---|
| `GOLDEN_HOUR` | `_minlight 64` warm (255 236 214), `_bouncescale 0.5` | `_light 220` (255 206 150), yaw 225, pitch -45; `_ambient 400` (190 200 230) | 220 / 0.5 / 384 |
| `OVERCAST` | `_minlight 72` (236 240 244) | `_light 150`, pitch -60, `_penumbra 8`; `_ambient 340` (214 222 230) | 220 / 0.5 / 384 |
| `INDOOR` | `_minlight 64` (240 236 255) | none | 220 / 0.45 / 384 |

`_minlight 64` is the 22% light floor with a little margin (ericw writes
about half the light value: byte 29.6 >= 28.2). Fixture strengths
(`lighting.DEFAULT_FIXTURES`): torch 230 / 0.6, brazier 220 / 0.55,
lantern 200 / 0.6, arcane 220 / 0.5, candles 160 / 0.8, forge 240 / 0.5, lava
200 / 0.6, pad 160 / 0.8, chandelier 220 / 0.55, site 170 / 0.7.
`fill_lights` hangs its grid 48 under the ceiling but no higher than 224
above the floor, and dims rooms lower than 288 (a 160 corridor gets 70%).

**Measured** (ericw-tools v0.18.1 through `grimc bridge`, full quality;
mean = grimc's mean luxel over all lit faces, 128 = full bright; floor =
upward faces; dark = floor luxels under 22%):

| Map | Recipe | mean | floor mean / min | dark | rooms |
|---|---|---|---|---|---|
| lab: 1536 yard (walls 512), roofed arcade, hall, corridor | golden_hour | 106.5 | 113.4 / 29.6 | 0% | |
| same | overcast | 99.3 | 109.6 / 33.1 | 0% | |
| same, the yard roofed | indoor | 100.9 | 110.4 / 29.6 | 0% | |
| kit demo: 2048 court, cloister, tower, library hall, foundry | golden_hour | 99.0 | 112.7 / 29.6 | 0% | court 128, cloister 85, tower 85, hall 111, foundry 157 |
| same | overcast | 95.6 | 110.3 / 33.1 | 0% | court 123 |

What the experiments showed:

* Indoor fill is steep: 190 / 0.5 every 384 gave a mean of 61; 210 / 0.5
  every 320 gave 99; 220 / 0.45 every 384 gave 105; 230 / 0.45 gave 118 and
  the first blown luxels; 240 / 0.45 every 320 gave 172 (3.4% blown).
* The sky dome only lights what sees much sky. With `_ambient 140` the
  court's shadows sat on the light floor; a 512 x 256 x 512 light well stays
  at `_minlight` even with `_ambient 400`, so narrow sky shafts get fill
  lights. A pitch of -45 keeps the shadows of 512 walls about 512 long.
* Fixtures add up: a site with fill, a site light, a forge, two braziers and
  lava reached a floor mean of 210 (glare); one brazier less and the site
  light at 170 / 0.7 brought it to 157. Keep a room's floor mean in 70-175
  (`map_report` warns per room) and its 5th-to-95th percentile ratio under
  4:1 (P33).
* `--fast` compiles (no bounce) read indoor rooms about 40% darker.
* A face holds four light styles, or the compile fails. A hall with torches,
  lanterns, candles and pads needs five with the steady light: drop the
  `style` key of some of them.

## 7. Spawns, sites, hints and map parameters

* Five `info_player_covenant` and five `info_player_warden` (`P.spawns`),
  each inside its team's `func_buyzone` (team 1 Covenant, 2 Wardens), plus
  one `info_player_start` (`P.sandbox_start`).
* Two `func_nexus` volumes, `site` A and B, 384-640 across, over the
  floor markers.
* `info_map_params` via `L.map_params`: `roundtime 100`, `skyname` = the
  map's sky (also the sky surface texture of `NegativeSpace`), fog from the
  recipe.
* Bot hints (`info_nav_hint`, `P.hints` rows `(kind, team, x, y[, z])`,
  z = the floor; docs/design/map-rules.md §1). The map rules need, per site:
  **>= 1 plant spot** (kind 3) inside the Nexus, **>= 2 Warden holds** (kind
  0, team Wardens or both), **>= 1 Covenant post-plant** (kind 0, team
  Covenant), **>= 1 retake path** (kind 4); per map **>= 1 choke** (kind 2;
  the one nearest the middle between the spawns is the contested mid choke)
  and **>= 1 sniper spot** (kind 1). Every hint within 96 of the navmesh and
  reachable from both spawns. Kinds 5 and 6 mark jump and crouch-jump links,
  7 places bots avoid. Keep deciding chokes to about four (P3).

## 8. Size, timing and sight (PREALPHA_PLAN §4.2)

| Metric | Band |
|---|---|
| Playable envelope | long side 2,800-4,200 u, short side 2,200-3,500 u |
| Covenant spawn -> each Nexus (240 u/s) | 12-18 s |
| Warden spawn -> each Nexus | 5-10 s |
| Warden rotation A <-> B | 7-14 s |
| First contact of two rushes | 7-10 s, in at least 2 areas |
| Areas where the rushes meet within 15 s | 3-5 |
| The Covenant's way to a site through mid | at most 4 s longer than its fastest |
| Wardens' lead at the mid choke | 0-2.5 s, never behind when both bunny-hop (288 u/s) |
| Longest sightline | <= 2,800 u; at most two lanes over 2,200, each with a cover break |
| Largest room / yard | 1,152 u long and 1,000k u² / 1,408 u and 1,500k u² (P47) |
| Different textures | at least 28 (P48); the shipped maps use 45 and more |
| Round time | 100 s (`L.ROUND_TIME`) |

**Fast contact, how to get it.** Every route between the spawns crosses the
*front*, the places both teams reach at the same time; each separate piece of
it is one engagement area ([map-rules.md](../../../docs/design/map-rules.md) 2).
At 240 u/s one second is 240 u:

* spawn to spawn through mid is about 3,600-4,200 u;
* on a site lane, Covenant spawn -> site plus Warden spawn -> site is at most
  about 4,800 u (for example 3,200 + 1,500 u), or the contact there comes
  after 10 s;
* a contact before 7 s means a long view across the front: put a bend, an
  offset door or a solid mass within about 500 u on either side of it;
* join mid to both lanes on both halves: the routes overlap, and the detour
  through mid stays small.

**Spawn sight:** no line of sight between the two buy zones, and none from a
team's spawn points to any place the other team can reach in the first 7 s
of a round. Gratings, windows and other `func_wall` / mover brushes count as
**open** -- block sight with world or `func_detail` geometry. `map_report`
traces every pair of points 64 apart in both buy zones at eye height and
from every spawn point into the other buy zone; the 7-second part is the
game's map rules.

## 9. Performance (P40-P42)

* Every lane bends at least once (an L or S) between spawn and site; no
  straight open run longer than 2,800 u.
* All non-structural geometry is `func_detail` (the prefabs do this); only
  air-box solid, stairs, ledges and large cover blocks are world brushes.
* One sky height; outdoor areas walled >= 288 high; rooms and yards by P47
  (`map_report` measures them).
* Budgets: `grimc validate` (map data, lightmap pages, 512 entities).

## 10. The checklist

Before calling a map done (with map-design-principles §5):

- [ ] `map_report.py` exits 0: entities, compile (no leak, no warning),
      `grimc validate`, brightness band 85-150, light floor, envelope, spawn
      sight, hint counts, round time; no `room-light`, `contrast`,
      `heights` or `doorway` warning left without a reason.
- [ ] The game's map rules pass (`map_report` shows them when the build has
      the `map_rules` command).
- [ ] Looked at `plan.png` and `contact.png`: both sites, mid, each spawn,
      every sniper and choke hint.
- [ ] Three lanes, three entrances per site, 3-6 skill routes in `kit_skill`
      (P1, P21-P23); A warm, B cool; a landmark per area (P37).
- [ ] Twenty Normal bot matches: each side 35-65% (PREALPHA_PLAN §4.5).
- [ ] Registered in `layouts/__init__.py`; `build_maps.py --check` clean;
      `selftest.py` passes; the map's section of `content/maps/README.md`.

## 11. What `map_report.py` checks

| Section | Checks |
|---|---|
| source | FGD and schema; 5 spawns per team inside their buy zones; sites A and B (size); `info_map_params` round time 100; one `light_environment`; at most one portcullis, open within 12 s; <= 2 breakables; hint counts per site; cover and ledge tops (no 41-55 or 57-79 tall brush on a floor, stairs excepted); doorway widths (P7's 64-96 gap, heights < 128, > 576 wide) and room and yard sizes (P47) from the air boxes; at least 28 different textures (P48); lights round each site warm / cool; `kit_skill` faces |
| compile | `grimc bridge --reuse`: leak or tool warning = error, with the brush, light or entity at fault (docs/design/grimc.md 2.1 and 2.2) |
| validate | `grimc validate` (budgets, PVS, navmesh); mean luxel 85-150 |
| light | floor luxels under 22% <= 1% with the darkest spots and their positions; blown luxels; each room's floor mean (70-175) and 4:1 contrast; each site's floor colour and the floor materials within 768 u |
| sight | buy zone to buy zone and spawn points to the other buy zone; each spawn point looks at least 320 u far, through a doorway and not at a wall |
| envelope | the playable floor's extent |
| rules | `spellstrike_ds +map X +map_rules`: `map_rules: <key> = <value> [<lo>..<hi>] PASS/FAIL` lines and the verdict; "not available in this build" when the server does not know the command |
| bots | with `--bots N`: N matches of `tools/ci/bot_matches.py` on this compile (about 10 s each). A crash, a stuck bot or a round where nobody moves = error; the Covenant's share of the rounds outside 35-65%, or over 64% at one site, = warning, from 100 rounds on (5 matches). The final word is the 20 matches of the checklist |
| pictures | `pace.png` (each room in the colour of the team that is there first when both rush, white where both are there at once; the engagement areas with the time of the first sight; from the server's `map_pace`), `plan.png` (rooms, sites, buy zones, hints, lights in colour, numbered viewpoints), `shots/*.png` and `contact.png` from each spawn, each site (toward the attackers and back), the mid choke, every sniper and choke hint, each turned to the most open direction |

Output follows the tools/ci contract: one line per finding, the sections,
`map_report: OK (...)` or `FAIL (...)`; `--json` writes the findings,
metrics, rules and picture paths; exit status 0, 1 or 2 (missing binaries).
It uses `build/stable/bin` and `build/stable/base` unless `--bin` / `--base`
say otherwise and takes screenshots with `xvfb-run` one process at a time.

# Part 2: library and bridge reference

## Library

```python
from mapgen import MapFile, box, ramp, stairs, hollow_room, Opening, point_entity, brush_entity

m = MapFile("My map")
m.worldspawn.set("_minlight", 32)
m.world(hollow_room((-512, -512, 0), (512, 512, 256), 32,
                    floor="gb_floor", walls="gb_wall", ceiling="gb_ceil",
                    openings=[Opening("+x", center=0, width=128, height=128)]))
brush, run = ramp((0, 0, 0), "+x", width=128, height=64, angle_deg=30,
                  texture={"slope": "gb_blue", "all": "gb_trim"})
m.world(brush)
m.add(point_entity("info_player_start", (0, 0, 40), angle=0))
m.write(Path("content/maps/my_map.map"))
```

* **Output format**: header lines `// Game: Spellstrike` and `// Format: Valve`,
  `"mapversion" "220"` on worldspawn, one face per line:
  `( p0 ) ( p1 ) ( p2 ) texture [ ux uy uz uoff ] [ vx vy vz voff ] rot su sv`.
  Numbers are integers where possible, otherwise at most 6 decimals.
* **Plane winding**: the outward normal is `normalize(cross(p0 - p1, p2 - p1))`
  (the brush lies behind every face plane). Plane points are always real
  vertices of the face (chosen as the largest triangle), so they stay on the
  integer grid whenever the geometry does. Every brush is validated: convex,
  closed, outward faces, no duplicate planes, names at most 15 characters.
* **Texture axes**: world-aligned ("paraxial") Valve 220 axes, scale 1
  (1 texel per unit): floors and ceilings project on XY (`[1 0 0] [0 -1 0]`),
  walls facing X on YZ (`[0 1 0] [0 0 -1]`), walls facing Y on XZ
  (`[1 0 0] [0 0 -1]`); sloped faces use their dominant axis, ties going to
  the floor projection (a 45 degree ramp is textured like a floor).
* **Texture specs**: a name, or a mapping with selectors `+x -x +y -y +z -z`,
  `slope` (non-axial faces), `top` / `bottom` / `sides`, `all`.
* **Shapes**: `box`, `extrude` (any convex profile along an axis), `wedge`
  (slope inside a box), `ramp` (exact angle; returns the run), `ridge`
  (double-sided surf ramp), `slope_strip` (sideways slope for surf corridors),
  `stairs` (step height, depth, count, optional landing), `prism` (n-gon
  pillar), `hollow_room` (sealed room whose interior is exactly the given box,
  with doorway/window `Opening`s made by splitting walls; no CSG).
* **NegativeSpace**: describe a level as axis-aligned *air boxes* inside an
  envelope; everything else becomes greedily merged structural boxes, each
  face textured from the air it touches (floor / wall / ceiling or sky). A
  merged brush never mixes sky with other textures, because qbsp makes a whole
  brush sky if any face is sky. `check_connections()` asserts the openings
  between air boxes match the plan. Keep sky-topped boxes at one height.
* **Spawns** are placed `SPAWN_Z = 40` above the floor (hull half-height 36
  plus 4).

## The Phase 1 bridge steps (what grimc bridge and bridge_check.py do)

1. Copy the `.map` to a work directory (`build/mapcheck/<map>/` for the
   checker).
2. Translate entities for ericw-tools (table below) and inject
   `"_wad" "grim_bridge.wad"` into worldspawn (removing any `wad` key).
3. Canonicalise texture names: bare liquid file names become their `*` map
   names (`water1` -> `*water1`, see "Texture names").
4. Write a **names-only WAD2** `grim_bridge.wad`: header `"WAD2"`, lump count,
   directory offset; one lump per texture of type `0x44` (miptex),
   compression 0, containing only the 40-byte miptex header
   (`char name[16]; u32 width, height; u32 offsets[4] = 0`). Include every
   texture the map uses **plus all tool textures** (`clip skip hint trigger
   origin nodraw`): qbsp looks up `skip` even when it is unused. Sizes come
   from `content/textures/<file>.png`, falling back to the texture table.
5. Run, with `LD_LIBRARY_PATH=<ericw-tools dir>` on Linux:

   ```text
   qbsp  -bsp2 -notex -wadpath <work> <work>/<map>.map
   vis   <work>/<map>.bsp                         (bridge_check --fast: vis -fast)
   light -bspxlit -extra4 -bounce <work>/<map>.bsp (bridge_check --fast: no -extra4)
   ```

6. Fail on a leak: a `<map>.pts` file, or qbsp output containing
   `Reached occupant`, `Leak file written` or `LEAK`; fail on a non-zero exit
   code of any tool and on `WARNING` lines (the checker allows only
   `Multiple info_player_start entities` and `No info_player_coop/deathmatch
   entities in level`).
7. Read the BSP2: textures keep their names and sizes in the miptex lump
   (with `-notex` the miptex headers are written without pixels), lighting is
   in the BSPX `RGBLIGHTING` lump (3 bytes per luxel; a face's layer `i` is at
   `(lightofs + i * w * h) * 3`). ericw-tools v0.18.1 writes an **empty**
   `BRUSHLIST` even with `-wrbrushes`, so collision brushes must come from the
   `.map` source, paired with BSP sub-models by brush-entity order (qbsp
   numbers sub-models `*1..*N` in entity order, skipping `func_detail` and
   `func_group`, which it merges into the world).

Facts verified with ericw-tools v0.18.1:

* `-bounce` takes no argument when followed by the bsp path.
* The light lumps are stored with a 0.5 range scale: a luxel byte is about
  `light value / 2`, and `_minlight 32` produces byte 16. With the engine's
  `kLuxelOne = 128` (128 == 1.0), **`_minlight 32` is the 12.5% light floor**
  of PROJECT_PLAN §14.3. Our maps set it on worldspawn.
* Without texture pixels ericw bounces light as if every surface were
  white, which roughly doubles indoor light; our maps set
  `"_bouncescale" "0.5"` to compensate. Both keys are ordinary ericw
  worldspawn keys and pass through the bridge unchanged.
* Lightmap layers are stored in the face's style order, and style 0 is not
  always first (a face lit by a style-2 lantern can store style 2 first).
* `light` treats any entity whose classname starts with `light` as a light
  source, which is why the Grimoire-only `light_*` entities must be
  translated or removed.

### ericw-tools translation table

| Source entity / key (Grimoire, spellstrike.fgd) | Written for ericw-tools | Notes |
|---|---|---|
| worldspawn (all) | + `"_wad" "grim_bridge.wad"`, `wad` removed | |
| worldspawn `_minlight`, `_minlight_color`, `_bouncescale`, `_dirt` | unchanged | ericw keys |
| `light_environment` (at most one) | removed; worldspawn gets: | point entity |
|   `_light` `n` (or Source style `r g b n`) | `_sunlight` `n` (and `_sunlight_color r g b`) | default 200 |
|   `_color` `r g b` | `_sunlight_color` `r g b` | 0-255 |
|   `angle` (yaw), `pitch` (default -90), or `mangle` `yaw pitch roll` | `_sun_mangle` `yaw pitch 0` | pitch -90 = straight down (ericw/Source light convention) |
|   `_ambient` `n` | `_sunlight2` `n` | sky dome |
|   `_ambient_color` `r g b` | `_sunlight2_color` `r g b` | |
|   `_penumbra` `deg` | `_sunlight_penumbra` `deg` | |
| `light_spot` | classname `light` | |
|   `mangle` `yaw pitch roll` | `mangle` unchanged (default `0 -90 0`) | ericw spotlight direction |
|   `_cone` (full outer angle, default 40) | `angle` | ericw's spot cone key is `angle`; any `angle` key on the spot is dropped first |
|   `_softangle` | `_softangle` unchanged | inner cone |
|   `light`, `_color`, `style`, `wait`, `delay`, `_falloff`, `_deviance`, `_samples`, `targetname` | unchanged | |
| `light` | unchanged | ericw semantics: `light`, `_color`, `style`, `wait` (fade scale), `delay` (formula), `_falloff`, `targetname` (gets a switchable style 32-63) |
| `light_style_controller` | removed | runtime only; would otherwise become a light |
| `env_*`, `ambient_sound`, `info_*`, `prop_static`, `trigger_*`, other point entities | unchanged | copied to the BSP entity lump, ignored by the tools |
| `func_detail` | unchanged | merged into the world by qbsp, does not seal or split vis |
| other brush entities (`func_door`, `func_plat`, `func_wall`, `func_ladder`, `func_ivy`, `func_buyzone`, `func_nexus`, `trigger_*`, ...) | unchanged | become sub-models `*N` |
| face texture = bare liquid file name (`water1`) | `*water1` | qbsp needs the `*` prefix for liquid contents |

The `.gbsp` entity lump should be built from the **source** `.map` entities
(not the ericw copy) so the Grimoire-only entities and keys survive; the BSP
entity lump only supplies the `"model" "*N"` numbering, which follows the
brush-entity order above.

## Texture names

Map texture names (bridge rule, architecture §6): at most **15 characters**,
lower case, one flat namespace. Prefixes: `sky*` sky, `*` liquid, `{`
alpha-tested, `+0`..`+9` animated; tool textures `clip skip hint trigger
origin nodraw`. The file for a name is `content/textures/<name>.png`, except
that liquids drop the `*` (not a legal Windows file name character):
`*water1` -> `textures/water1.png` (`mapgen.textures.texture_file`), and the
bare name is accepted as an alias (`mapgen.textures.map_name`).

## Map conventions used by the MVP maps

The pre-alpha maps use the recipes of Part 1, section 6 instead of the
`_minlight 32` floor below.

* Sealed: the shell (or `NegativeSpace` envelope) encloses everything; point
  entities are never placed inside solids.
* Lights: `_minlight 32`, `_bouncescale 0.5`; most point lights use
  `wait` 0.25-0.6 so they reach the floor from ceiling height. Styles follow
  `content/defs/lightstyles.gdf` (1 torch flicker, 2 slow pulse, 4 candle).
* Sky: `sky_dusk` ceilings, sun from a `light_environment`.
* Every entity class and key must exist in `editor/trenchbroom/spellstrike.fgd`
  (`build_maps.py` fails otherwise).
