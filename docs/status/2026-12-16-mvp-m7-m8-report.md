# Status report — MVP milestones M7 and M8

Branch `claude/clever-carson-13jbu3`. Goal: implement and complete M7
(Ashford Keep's final layout and temporary art) and M8 (archetypes and the
Grave Bell) of [MVP_PLAN.md](../MVP_PLAN.md) §6.

## Summary

| Milestone | State | Exit criterion |
|---|---|---|
| M7 Ashford Keep final layout, temporary art | Done (checks); playtester pending | The map passes every §4.4 check (map rules, `grimc validate`) and the §4.6 rules; render references for the map and the faction looks. Bot matches on it pass every check except the Hard-vs-Easy skill check (open, below) |
| M8 Archetypes and Grave Bell | Done (headless and listen-server checks); human playtest pending | 20 headless matches with archetypes on pass every check; a listen-server client plays a match with archetypes on without an error; with `mp_archetypes 0` every M3 test passes unchanged |

## M7 — what was done

Design: [map-rules.md](../design/map-rules.md),
[content/maps/README.md](../../content/maps/README.md),
[client.md](../design/client.md) 4. Built on a parallel branch and merged.

* `ashford_keep`, generated from the frozen gray box: a timed portcullis the
  Sunder rules close at round start and open 8 s into the round, the
  Wardens' barricade, final spawns, 34 bot hints; the Play Offline,
  `server.cfg` and bot-match map. `ashford_gb` stays a test map.
* The game's map rule checks (`game/server/map_rules.{h,cpp}`): spawn-to-site
  timings with the gate, rotation, the mid-choke lead, sightlines, buy zone,
  Nexus and hint coverage; in unit tests and on the compiled map in
  `dev.py validate` and CI's content job.
* Temporary art (all from `tools/content_gen`): the Keep's textures, banners,
  plaques and braziers; Covenant (hood) and Warden (helm) models; school
  colours; far cast layers, throw and impact sounds, chants, music; the M8
  assets (Barrier model, signature, bell and Skeleton sounds and effects).
* `timedemo bhop_ashford_keep` and `-benchmap ashford_keep`; five render
  references (`ship_keep_*`, `mv_factions`).

## M8 — what was done

Design: [archetypes.md](../design/archetypes.md) §9,
[minions.md](../design/minions.md) (new), [bots.md](../design/bots.md) §9,
[client.md](../design/client.md) §9.

* **Archetypes** (`game/shared/archetypes.*`, `game/server/sv_archetypes.*`):
  `mp_archetypes` (0 in code, 1 in `server.cfg` and the menu),
  `mp_archetype_limit`; picks as a recorded player action in the pick
  windows, a random pick within the limit at spawn; one signature charge per
  round on `+spell` (Q); Studious and Soul Siphon.
* **Arcane Barrier**: placement under the crosshair (a ghost while held),
  rises, blocks movement (server and prediction), spells and sight, takes
  600 damage, lasts 10 s, relevant to everyone. **Hex Mark**: a bolt that
  Marks the first enemy player (+10% damage, seen through walls by the
  team, a radar dot), refunds a charge on the kill.
* **Grave Bell and Skeletons** (`game/server/sv_minions.*`,
  `minion_defs.*`): the §11.1 state machine at 10 Hz on the navmesh (or
  straight without one), caps, headshot kills, rewards, the round's end.
* **Client**: HUD slot and Marked warning, the Barrier and its ghost, the
  undead and Marked tints, menu rows (`ui_offline_archetypes`,
  `cl_archetype`).
* **Bots**: picks by role, Barriers on chokes and around a plant, the Hex
  Mark on a new target, the Grave Bell on the execute and the retake; a Mark
  feeds the team's knowledge.
* **Tests**: `archetype_test`, `minion_test`, `bot_signature_test`, menu
  tests; replay goldens `signatures` and `minions` (`arsenal` and
  `utility_throws` re-recorded for the bell's cast; the golden budget grows
  to 2 MB with a reason); the minion budget in `grim_bench`
  (`server/world_tick_8_minions`, about 0.044 ms per tick for 8 Skeletons
  here against 0.3 ms); a fuzz target for the archetype definitions.

## Bugs found and fixed (each with a regression test)

* Headless matches on `ashford_keep` (M7) found bots stuck for 10 s against a
  doorway's edge (pmove slid them along the wall at a crawl: they now walk
  along a wall in their way) and jammed at the timed gate (bots queueing
  counted as stuck and asked the ones in front to step aside: they now
  wait). The Covenant's post-plant hints were dropped (now its guard spots),
  and an execute could start before the team could pass the gate (now no
  earlier than the stage time).
* The Wardens' rotation flipped between the sites at every update when
  enemies stood within the rotate radius of both.
* `BotSim` (tests) handed the archetype override a temporary string (a
  dangling view).

## Verified (this container, GCC 13 and Clang 18)

* GCC and Clang builds with 0 warnings; ctest 53/53 on both.
* `dev.py validate` 12/12 (the map rules ran in the unit tests on the
  compiled map); `check_doc_refs`, `check_arch`, `check_suppressions`,
  `check_goldens`, `format --changed`, clang-tidy 18 on every changed and
  dependent translation unit (141), 330 tool tests.
* Replay: 17/17 ctest scenarios (Clang included).
* Headless matches (`bot_matches.py --check-balance`, archetypes on): on
  `ashford_keep` 20 Normal matches pass every check (Covenant 39.8%, per
  match 63.7 Barriers, 100.1 Hex Marks, 6.1 Grave Bells, two demos
  deterministic); on `ashford_gb` 20 + 10 pass every check (40.8%, Hard
  83.9%).
* A listen-server client under Xvfb (llvmpipe, strict validation), the
  local player and nine bots, archetypes on, 3,000 frames: exit 0, no error
  line, 0 validation errors.

* `dev.py test-sanitize` (ASan + UBSan): 53/53 (configured before the
  `archetypedefs` fuzz target was added; its corpus replays clean in the
  GCC and Clang ctests).
* `dev.py test-render --xvfb`: 54/54 render cases (llvmpipe) and smoke 9/9.
* `replay.py`: 17/17 ctest scenarios and 2/2 content demos (both content
  demos re-recorded: the Grave Bell's cast changes the spell definitions'
  hash and adds config strings; their movement is unchanged).

## Not verified / open

* **Bot skill on `ashford_keep`:** Hard bots beat Easy bots in 64.8% of the
  rounds there (80% expected): Hard attackers lose to Easy defenders far more
  than on the gray box. `dev.py test-bots` and the nightly job check skill
  on `ashford_gb` until the attack is tuned ([bots.md](../design/bots.md) 8).
* Windows (MSVC) builds and the CI jobs: CI does not run on this branch.
* No libFuzzer session of the new `archetypedefs` target (its corpus replays
  in ctest).
* A picker panel with counts per archetype (the menu row, `cl_archetype`,
  the console command and the HUD slot are the interface).
* The human playtest of the map's readability (M7) and of archetypes (M8);
  a Tracy profile on the hardware lab.
