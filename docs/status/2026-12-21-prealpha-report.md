# Pre-alpha "Spellcraft": arsenal v2, five maps, ten characters — 2026-12-21

Work on `claude/beautiful-keller-2g71w6`. The brief
([PREALPHA_PLAN.md](../PREALPHA_PLAN.md) §1): turn the MVP into a pre-alpha
that runs on 2 GB of RAM, whose combat is fantasy spellcasting on the MVP's
movement and aiming, and whose ten characters look good and read as two
teams. Decisions are in [ADR-0022](../adr/ADR-0022-prealpha-spellcraft.md).

Two corrections from the lead during the work are part of it: the maps are
at least 30% larger than the MVP's and no spawn sees the other team (both
are rules a map must pass), and casting stays stop-then-cast with the MVP's
aiming system unchanged, with `sv_bhop_cap` at 1.20.

## What was built

| Area | What | Where |
|---|---|---|
| Spell primitives | Channels (held, fuel instead of charges), stream, beam, chain, aura and ricochet deliveries; fields that heal, slow or stop jumping (the Grounded status); a proximity fuse with `on_blast` statuses; walls as one shared barrier delivery; the leap. All data in `items.gdf`: an item is a list of primitives | [arsenal-v2.md](../design/arsenal-v2.md) §2, [spells.md](../design/spells.md), `game/shared/spell_*`, `game/server/sv_deliveries.cpp`, `sv_barrier.{h,cpp}`, `sv_glyph.cpp` |
| Arsenal | 13 held items, most with a second spell: Ice Wall (Frostshard), Hellfire Stream and Flame Carpet (the Censer, now a held stream with fuel), Wind Leap (Gale), Cinder Bomb (Fireball), Arc Lightning (the Tome, a held beam that chains), Ball Lightning (Stormcaller), Arcane Orb (Lancet), the Prism Wand (bolts that ricochet). Four new utilities: Rime Rune (slows, no jumping, puts out fire), Sanctuary Rune (heals, ends Burn), Snare Glyph (a trap), Stone Bulwark (a low wall to plant behind). Fire melts ice, frost puts out fire, blasts clear glyphs | arsenal-v2.md §3 and §4, `content/defs/items.gdf` |
| Aiming and movement | The MVP's spread by movement state, first cast and Arcane Drift, unchanged on every old cast; each new cast takes the values of the closest MVP item. `sv_bhop_cap 1.20`; every landing still slows | arsenal-v2.md §2.13 and §5, [open-decisions.md](../design/open-decisions.md) D-39 |
| Spell effects | Every new spell has an effect that shows its area: the stream, the fire and frost fields at their real radius, the heal circle, glyph states, walls rising and breaking, the arc beam, the orb and the bolt | `content/defs/fx.gdf`, `engine/render/fx.cpp`, [render-models-fx.md](../design/render-models-fx.md) |
| Bots | Bots buy and use every new item by reading its definition (hold a channel in range, wall off a fight they are losing, carpet a choke, heal two hurt team-mates, trap an entrance or the Rift, raise the Bulwark before planting), walk round or break walls, avoid armed glyphs. Wardens rotate on what the team has seen | [bots.md §10](../design/bots.md#10-the-arsenal-v2-and-the-larger-maps-pre-alpha), `game/server/bot_arsenal.{h,cpp}` |
| Three bot faults found on the new maps | A bot aimed at the chest of an enemy of whom it saw only the head (over a parapet) and never hit; a carrier that had the seed in its hand when a fight began kept it there and could not cast; a bot left with its dagger ran straight at its target with a tomb in between. Each ended in a round where nobody moved. Now a bot aims at the part that shows, the carrier draws its weapon in a fight, and closing in follows the navmesh when the straight way is blocked | [bots.md](../design/bots.md) §3 and §5, `game/server/bot_sight.{h,cpp}`, `bot_sunder.cpp` |
| Map rules | A map is checked by the game: size, time from each spawn to each site, rotation, mid lead, longest sightline, lines of sight between the spawns (none allowed), light floor 22%, hints for bots. Principles from community maps of four older shooters, written as numbered rules | [map-design-principles.md](../design/map-design-principles.md), [map-rules.md](../design/map-rules.md), `game/server/map_rules.*` |
| Five maps | `ashford_keep` (castle, outdoor yards), `mirewood_abbey` (abbey in a marsh, outdoor), `velthar_spire` (mage tower), `emberforge` (forge under a mountain), `frostmere_harbor` (ice harbour, indoors). Each from a brief, built with a shared kit of measured pieces, with skill routes (crouch-jumps, 220 u strafe gaps, leap spots). The MVP's map stays as the test map `ashford_mvp` | [maps-prealpha.md](../design/maps-prealpha.md) §7, `tools/content_gen/mapgen/layouts/` |
| Ten characters | Reworked from a new kit: about 12,000 triangles at the nearest level of detail (2,400 and 850 below), 27–37 joints, 30 clips with an upper-body layer and aim pitch, a face atlas, hair and cloth joints, an ink outline. Wardens in white, gold and light blue; Covenant in black, dark red and dark blue. They hold their focus in the world | [client.md](../design/client.md) §4.1 and §4.3, `tools/content_gen/assets/characters/` |
| Voices and sounds | 16 lines per character (160 placeholder sounds made from each caption's rhythm) with captions; footsteps by surface; sounds for every new spell | client.md §4.4 and §4.5, `content/defs/voices.gdf` |
| Skies | One painted sky per map (gold, mire, stars, ember, aurora): clouds in perspective lit by the sun or moon, stars, aurora, smoke, horizon silhouettes, with detail overhead where walled yards show the sky; 512² full-colour faces instead of one dithered 64-colour dusk box with nothing above the horizon band | `tools/content_gen/assets/sky.py`, `content/defs/maps.gdf` |
| Visibility | Team colours at a glance (crimson and sky), a light floor and a rim light on characters, the map light floor at 22%, no post-processing | [rendering-look.md](../design/rendering-look.md) §4, `game/client/cl_team_colors.*` |
| Memory | `mem_check.py` plays a ten-player benchmark on every shipped map and fails over 640 MB peak RSS, 480 MB tracked or a category budget; in `dev.py benchmark` and CI | [hardware-lab.md §6.1](../design/hardware-lab.md#61-memory-in-ci-informational-and-gate), `tools/ci/mem_check.py` |
| Menu | The offline menu picks one of the shipped maps or Random | client.md §8, `game/client/cl_maps.*` |

How it was made: research and the plan first; then a kit and a written
guide for maps and for characters; then one subagent per map and per
character that judged its own work on rendered sheets and bot matches,
each reviewed at least twice; the arsenal in three stages (primitives,
utilities and walls, bots) with the replay goldens re-recorded per stage.

## The maps as built

Rule values from `map_rules` on the compiled maps; round shares from 20
Normal bot matches a map (seeds 1000–1019, the nightly job's set) with the
bots as they are at the end of this work.

| Map | Envelope (u) | Covenant to A / B (s) | Wardens to A / B (s) | Longest sightline (u) | Covenant round share |
|---|---|---|---|---|---|
| `ashford_keep` | 5,544 × 4,488 | 26.6 / 26.5 | 10.9 / 12.1 | 3,487 | 57.0% (A 48.0%, B 64.1%) |
| `mirewood_abbey` | 5,696 × 4,712 | 25.1 / 26.5 | 10.6 / 11.4 | 2,850 | 55.1% (A 50.8%, B 60.8%) |
| `velthar_spire` | 5,704 × 5,448 | 26.8 / 26.9 | 12.1 / 13.0 | 2,831 | 61.6% (A 65.7%, B 56.2%) |
| `emberforge` | 5,896 × 5,512 | 27.0 / 27.2 | 10.9 / 11.2 | 2,852 | 43.5% (A 39.4%, B 48.7%) |
| `frostmere_harbor` | 5,704 × 5,064 | 26.4 / 25.5 | 10.9 / 11.9 | 2,835 | 53.0% (A 68.7%, B 41.7%) |

The MVP's map measured 3,936 × 3,456 with 92 lines of sight between the
spawns; every map above has none.

**What the Mirewood numbers taught.** With the bots of the day before, the
Covenant took Mirewood's site B in 77.5% of its rounds, and the map's
author rebuilt B for it (a loft with a parapet, a narrower door, a second
Warden door): B fell to 63%. Two rounds of those matches had every bot
standing still for 30 s; looking into them showed the three bot faults
above. With the bots corrected, the rebuilt B went back to 74% and the
original B measured 66% (40 matches each, two seed sets), so the original
layout was kept and the rebuild dropped: the imbalance had been the bots',
and the rebuild had "fixed" it by giving the Wardens parapets the bots could
not shoot over.

## Verified

On the last commit of the work, locally unless a line says CI:

* GCC 13 build with 0 warnings; 54/54 ctests (88 bot test cases, the map
  rules of all five maps on the compiled maps among them).
* CI on the branch: GCC 13, Clang 18, ASan + UBSan, the server-only build,
  MinGW syntax, Windows MSVC (D3D11), the content build, lint and 20 s of
  every fuzz target: all nine jobs pass.
* `dev.py lint` 11/11: format, clang-tidy on the 219 translation units the
  branch touches (0 findings), architecture, suppressions, document
  references, trailers, tool tests (364), shaders, MinGW.
* Replay goldens: 17/17 scenarios and 2/2 content demos. Re-recorded during
  the work, each with its reason in the commit: the hop cap and the items
  (stages A and B), the content names (the client merge, the viewmodel
  rename, the MVP map's rename). The bot changes moved none.
* `dev.py validate` 15/15; the content validator on 232,302 checks, content
  at 58 MB of its 64 MB budget.
* `dev.py test-render --xvfb`: 59/59 render cases and the client smoke test
  (14/14, every shipped map loaded with a timedemo).
* Memory (`mem_check.py`, ten players on each shipped map): peak RSS
  253–281 MB against the 640 MB ceiling, 152 MB tracked against 480 MB,
  every category inside its budget.
* `dev.py test-bots` 4/4 (8 matches a map: every map between 49% and 62%
  for the Covenant, no stuck bot, no round without movement, two demos
  deterministic; Hard beat Easy in 89.7% of the rounds) and the nightly
  job's set of 20 matches a map (the table above; no finding).
* Server soak (`soak.py`): 10 minutes with ten bots as the nightly job runs
  it, and 5 minutes changing through the five maps: no memory growth, tick
  p99 0.28 ms, no tick allocating. The second run first reported the loop
  "250 ms behind" at each map change: the dedicated server counted the time
  a map load takes (about 0.4 s on these maps) as lag; it no longer does.
* Every new test checked to fail without its change where it guards a fix
  (the three bot faults, the lint tool's stale-database check).
* Looked at in the running game: both teams at their spawns on all five
  maps, each site and choke from eye level, every new spell cast in the
  test room (sheets sent to the lead; not kept in the repository).

Two tool faults found on the way and fixed: `tidy.py --changed` passed a
new file that the build database did not know yet (a finding reached CI);
`make_seeds.py` deleted the fuzz seeds it could not regenerate.

## Not done, open

* **No person has played it.** Balance is measured with bots, skill routes
  against the movement metrics by numbers, and the feel of the spells by
  watching recordings. A playtest is the next step; the values in
  `items.gdf` are first values.
* **No hardware lab.** Memory is a gate here (it does not depend on the
  machine's speed); frame time was only seen on this VM's software renderer
  and is informational. The 60 FPS gate on the minimum-spec rig
  ([hardware-lab.md](../design/hardware-lab.md)) is not measured.
* **Three sites are above the 64% a site should have** in the 20-match run:
  Frostmere Harbor's A (68.7%), Vel'Thar's A (65.7%) and, over 40 matches,
  Mirewood Abbey's B (66.4%). Each map as a whole is inside the 35–65% gate.
  A site's share moves by several points between runs and between bot
  versions (the two seed sets of Mirewood gave 55.1% and 64.4% for the map),
  so no layout was changed for these; a playtest should decide.
* **Bots:** they buy the Sanctuary and Rime Runes about twenty times more
  often than they throw them; they never use Wind Leap; the Wardens do not
  use the Bulwark; no bot takes Frostmere's fish-loft drop (the navmesh has
  no links for drops). bots.md §10.
* **Effects that still share an older one:** the Cinder Bomb, the chained
  arcs, Ball Lightning's burst and the Arcane Orb's bounce. The caster's
  own view of the Hellfire Stream is a thin haze on purpose (it must not
  hide the target).
* **Placeholders:** the voices are synthesised babble (7.3 MB, to be
  recorded file for file); characters, textures and props are generated by
  code, and the maps are built from a kit. Good enough to judge shape,
  colour and readability, not final art.
* **Small things seen in the last look:** on Emberforge and Frostmere the
  Covenant spawn faces a wall; the radar draws a spotted enemy in the enemy
  team's colour (a choice to confirm).
* **Not built** (arsenal-v2.md §7): deflecting projectiles with the Gale
  Blast, piercing rays, Blink, the Scrying Eye's reveal, heat.
* **Not run:** the nightly jobs that need more than this machine or a
  merge (ThreadSanitizer, coverage, 10 minutes of each fuzz target, the
  benchmarks); nothing here changed threading. They run on the default
  branch every night, or on this branch with a manual run of the `ci`
  workflow. The playtest packages were not built: a manual run of the
  `release` workflow on this branch (milestone `prealpha`) builds and
  smoke-tests the Windows and Linux archives. Mutation tests.
