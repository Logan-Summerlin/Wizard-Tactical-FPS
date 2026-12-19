# Warden bots: the Seal passes on, cover under fire, melee, Skeletons — 2026-12-19

Work on `claude/sleepy-johnson-x2uinl`. Goal: the Wardens win at least 40%
of the rounds of Normal bot matches on `ashford_keep` through better bot
behaviour, not tuning. Before: the Covenant at 63.5% and 62.8% of the rounds
(80 matches each from seeds 1000 and 5000); after: 52.0% and 51.8%.

| Change | What the headless matches showed | What changed | Where |
|---|---|---|---|
| The sealer's job passes on | The Warden closest to the Rift at the plant was the only one that would Seal; when it died with two or more Wardens alive, nobody took over and the Rift erupted on a site the Wardens had cleared | The director keeps the team's sealer (`TeamPlan::sealer`): the Warden bot closest to the Rift, until it dies; then the closest of the others. Alone: 63.5% to 56.6% | [bots.md](../design/bots.md) §5, `bot_director.cpp` |
| Cover under fire | Two or more attackers saw 67% of the Wardens killed on their hold; half of them died to an attacker they were not fighting | A Warden holding or rotating to a site, under fire and seeing two or more enemies, backs off (casting) to the nearest point none of them sees that still sees the site, holds the corner they come round for 2 s, then returns to its post | §5, `bot_cover.{h,cpp}`, `bot_sunder.cpp` |
| Melee | Wardens with only their daggers left and a Covenant bot stood in sight of each other until the round ran out | Melee items have no charges: a bot no longer takes them for empty; with only a melee item it runs at its target and swings | §5, `bot_sunder.cpp` |
| Skeletons | A Warden stood 10 s behind a Covenant Skeleton guarding the only doorway on its way: bots shot only players | With no enemy player in sight, a bot shoots the enemy minions it sees (at the head) | §5, `bot_sunder.cpp` |
| Navmesh inside solids | 321 of the 716 polygons of `ashford_keep` lay inside solid brushes (under pillars, inside the floor slab); path queries skipped them, but a cover point picked from a polygon centre inside a pillar passed every sight test and the walk to it ended against the pillar | The bake clears the spans inside brushes (395 polygons, none in a solid, the same floor); code picking points from polygon centres (cover, route vias, detours, the sightline rule) skips the polygons queries do not use (`NavMesh::poly_usable`). The longest sightline of `ashford_keep` is 3,714 u, not 3,804 u: that one started on a polygon no spawn reaches | [nav.md](../design/nav.md) §1 and §3, `navmesh_bake.cpp`, `nav_mesh.{h,cpp}` |
| Skeletons make way | A Covenant bot fetching the dropped seed stood behind its own team's Skeleton guarding the only way (seed 1019, the last finding of `dev.py test-bots`) | A Skeleton advancing or guarding steps aside for a teammate (human or bot) who keeps walking into it, then guards where it stepped to | [minions.md](../design/minions.md) §3, `sv_minions.cpp` |

Also: the stuck report names what blocks a bot (`a minion of team 1 at ...`)
instead of `brush -1 of model -1`. Tried and dropped (no better than noise
or worse): bots.md §8.

## Verified

* GCC 13 and Clang 18 builds with 0 warnings; 54/54 ctests on both; the
  bot and replay suites under ASan + UBSan (`dev.py test-sanitize` 54/54
  before the Skeleton change; `unit_bots` and `unit_replay` after it).
* `dev.py lint` 11/11 (clang-tidy: 0 findings on the changed files).
* The replay goldens are unchanged: 17/17 scenarios and 2/2 content demos
  (the `minions` scenario has no teammate walking into a Skeleton).
* New tests (`bot_awareness_test`, `bot_cover_test`, `minion_test`,
  `bot_sunder_test`), each behaviour test checked to fail without its
  change.
* 80 Normal matches per seed range on `ashford_keep`, before and after on
  the same seeds (table in bots.md §8).
* `dev.py test-bots` 4/4: the Covenant at 47.1% of 429 rounds (the 35–65%
  gate failed before, at 65.8%), no bot stuck, two demos deterministic,
  utility and signature counts above their bars; Hard beat Easy in 95.6%
  of the rounds on `ashford_gb`. With Skeletons making way, 80 matches per
  seed range: the Covenant at 52.9% and 51.2%; no bot stuck behind a
  Skeleton (two other stuck findings in 160 matches: four Covenant bots
  wedged together at seed 5071, a bot at seed 1063 with nothing within 48 u
  of it). With the navmesh fix the same 160 matches play out exactly as
  before (the same rates and stuck reports): no navmesh island caused them.
* Navmesh fix: `navmesh_test` checks that no polygon lies inside the test
  room's pillar or block (it found 2 without the fix) and `poly_usable`;
  a grid of sample points lies on the old and the new mesh alike on
  `ashford_gb`, `ashford_keep` and `gb_box` (on `lab_movement` one edge moved
  within a cell). GCC + Clang ctest 54/54; ASan + UBSan on the grimc, game,
  bots and replay suites; replay goldens unchanged.

## Not done, open

* Not run: `dev.py test-render` (no client change), the Windows build (CI).
