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

Also: the stuck report names what blocks a bot (`a minion of team 1 at ...`)
instead of `brush -1 of model -1`. Tried and dropped (no better than noise
or worse): bots.md §8.

## Verified

* GCC 13 and Clang 18 builds with 0 warnings; 54/54 ctests on both; the
  bot and replay suites under ASan + UBSan (`dev.py test-sanitize` 54/54
  before the Skeleton change; `unit_bots` and `unit_replay` after it).
* `dev.py lint` 11/11 (clang-tidy: 0 findings on the changed files).
* The replay goldens are unchanged: 17/17 scenarios and 2/2 content demos.
* New tests (`bot_awareness_test`, `bot_cover_test`), each of the four
  behaviour tests checked to fail on the tree before the change.
* 80 Normal matches per seed range on `ashford_keep`, before and after on
  the same seeds (table in bots.md §8).
* `dev.py test-bots`: the Covenant at 48.4% of 434 rounds (the 35–65% gate
  failed before, at 65.8%), two demos deterministic, utility and signature
  counts above their bars; Hard beat Easy in 94.9% of the rounds on
  `ashford_gb`.

## Not done, open

* `dev.py test-bots` still fails, on one finding: at seed 1019 a Covenant
  bot fetching the dropped seed is stuck behind its own team's Skeleton in
  the only way (bots.md §5, open since M8). Before the change it failed on
  a round where no bot moved (seed 1006) and on the balance gate. The fix
  belongs to the minions (a Skeleton making way for a teammate), not the
  bots: a decision for `minions.md`.
* The navmesh has polygons inside solid brushes (321 of 716 polygon
  centres on `ashford_keep`); the cover search skips them, other path
  users do not.
* Not run: `dev.py test-render` (no client change), the Windows build (CI).
