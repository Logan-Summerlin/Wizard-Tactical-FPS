# Replay golden changelog

Appended by `tools/ci/replay.py --update --reason`.

## 2026-12-14 16:11 UTC: initial recording of the replay goldens (QA-2a g1-replay)

- recorded by: gcc 13.3.0 (build directory `build/qa2-g1-replay`)
- `tests/golden/replay/bhop_corridor.checkpoints`: new, final hash 0x888df5741e08c890
- `tests/golden/replay/content/bhop_ashford_gb.checkpoints`: new, final hash 0xabb7dab38909df64
- `tests/golden/replay/content/bhop_lab_movement.checkpoints`: new, final hash 0x897b1b9883ab3471
- `tests/golden/replay/idle_mover_drift.checkpoints`: new, final hash 0xfbc710ab709371c0
- `tests/golden/replay/movers_triggers.checkpoints`: new, final hash 0xf794599ed92fa98e
- `tests/golden/replay/player_collisions.checkpoints`: new, final hash 0xa019be209b3f3aed
- `tests/golden/replay/spells.checkpoints`: new, final hash 0xccafa7e8544252e7
- commit trailer: `Golden-Update: initial recording of the replay goldens (QA-2a g1-replay)`; independent review required (README.md)

## 2026-12-15: map_simulation_hash v2 (only what the simulation reads; ericw vis is not deterministic)

- reason: a Wave 4 rebuild of `ashford_gb` differed from the recording in one
  PVS byte, and `map_simulation_hash` v1 (which also covered the PVS, render
  vertices, faces with their lightmap placement and the BSP tree) refused the
  relit map. v2 hashes entities, planes, materials, models, brushes, brush
  sides and each face's plane, material, flags and bounds (regression test
  "map_simulation_hash ignores render and network data, not simulation data").
- applied by substitution: only the `map_sim_hash` header and the `map_sim=`
  field of the `world` records change; every other line (all state, every
  final hash) is byte-identical to a fresh replay with gcc 13.3.0, and no demo
  was re-recorded.
- `bhop_corridor` 0x7704859ac67d7919 -> 0xe7d9164aef8b8750; `idle_mover_drift`
  0xcda184243a2ae3eb -> 0xe2a33b6602c1f823; `movers_triggers`
  0x2b38582402f2f6aa -> 0x6b5ab681eb2ef744; `player_collisions`
  0xed591fbf7f3fea8c -> 0x92e219f72fd7234c; `spells` 0x68cf1064f9174f61 ->
  0xa7a1066c5b54a542; content `ashford_gb` 0xb73dc888afbe5188 ->
  0xd737205cb7faa950; content `lab_movement` 0xd2ccc6df68cb1e7a ->
  0x33cf9f3cfa8484fb.
- commit trailer: `Golden-Update: map_simulation_hash v2 excludes the PVS and render data (ericw vis is not deterministic)`; independent review required (README.md)

## 2026-12-15: Sunder replay scenarios (MVP M3)

- reason: MVP M3 adds the Sunder rules module; three new scenarios cover the
  plant and eruption, the Seal with its 50% checkpoint, halftime, overtime and
  match end (README.md, Scenarios). The five existing scenarios were not
  re-recorded: their checkpoints are unchanged (a re-record differed only in
  the `reason` line; their demos would only grow by the Sunder rules words of
  the demo header, which older demos may omit).
- state dumps gain the records `sunder`, `economy` (per player) and `dropped`,
  written only in GameMode::Sunder or when a dropped item exists, so the
  existing goldens are byte-identical.
- the golden set budget goes from 1 MB to 1.5 MB (the set was then about 1.27 MB).
- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/sunder_plant_eruption.checkpoints`: new, final hash 0xd0ca8a578aa22072
- `tests/golden/replay/sunder_seal.checkpoints`: new, final hash 0x4bb51a387cb8929c
- `tests/golden/replay/sunder_halftime_overtime.checkpoints`: new, final hash 0xe4b7e38fa8c10b69
- commit trailer: `Golden-Update: MVP M3 Sunder replay scenarios (plant and eruption, Seal checkpoint, halftime and overtime)`; independent review required (README.md)

## 2026-12-15 22:01 UTC: items.gdf gained the Rift Seed (MVP M3): the demos' item data hash changed

- the demos replay the content definitions: the item data hash (the new Rift
  Seed) and the spell definitions hash (MVP M2 parses and hashes the draw and
  zoom keys of the Longbow and the Void Lance) changed. Every position,
  velocity and timer in the checkpoints is unchanged: only the `final_hash`,
  `spells_hash`, `cs hash` (the Rift Seed's item config string) and
  `defs_hash` lines differ.

- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/bhop_corridor.checkpoints`: final hash 0x888df5741e08c890 -> 0x888df5741e08c890 (unchanged)
- `tests/golden/replay/content/bhop_ashford_gb.checkpoints`: final hash 0xabb7dab38909df64 -> 0xca6333b8f80a6f3a (changed)
- `tests/golden/replay/content/bhop_lab_movement.checkpoints`: final hash 0x897b1b9883ab3471 -> 0xa731ef2ae7a297e9 (changed)
- `tests/golden/replay/idle_mover_drift.checkpoints`: final hash 0xfbc710ab709371c0 -> 0xfbc710ab709371c0 (unchanged)
- `tests/golden/replay/movers_triggers.checkpoints`: final hash 0xf794599ed92fa98e -> 0xf794599ed92fa98e (unchanged)
- `tests/golden/replay/player_collisions.checkpoints`: final hash 0xa019be209b3f3aed -> 0xa019be209b3f3aed (unchanged)
- `tests/golden/replay/spells.checkpoints`: final hash 0xccafa7e8544252e7 -> 0xccafa7e8544252e7 (unchanged)
- `tests/golden/replay/sunder_halftime_overtime.checkpoints`: final hash 0xe4b7e38fa8c10b69 -> 0xe4b7e38fa8c10b69 (unchanged)
- `tests/golden/replay/sunder_plant_eruption.checkpoints`: final hash 0xd0ca8a578aa22072 -> 0xd0ca8a578aa22072 (unchanged)
- `tests/golden/replay/sunder_seal.checkpoints`: final hash 0x4bb51a387cb8929c -> 0x4bb51a387cb8929c (unchanged)
- commit trailer: `Golden-Update: items.gdf gained the Rift Seed (MVP M3): the demos' item data hash changed`; independent review required (README.md)

## 2026-12-15: arsenal replay scenario (MVP M2)

- reason: MVP M2 asks for a replay scenario per item; `arsenal` gives and
  casts every held item of `content/defs/items.gdf` (hitscan, projectiles,
  bursts, cones, draws, zoom, melee) at training dummies. Scenarios may now
  name their own spell definitions (`Scenario::spell_defs`).
- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/arsenal.checkpoints`: new, final hash 0x0ba4582157b192ce
- the golden set is now about 1.41 MB (budget 1.5 MB).
- commit trailer: `Golden-Update: MVP M2 arsenal replay scenario (every held item given and cast)`; independent review required (README.md)

## 2026-12-16 01:40 UTC: Compact checkpoints (version 2): records unchanged since the previous checkpoint are written as '<key> ='; every expanded dump and the simulation are unchanged

- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/arsenal.checkpoints`: final hash 0x0ba4582157b192ce -> 0x0ba4582157b192ce (unchanged)
- `tests/golden/replay/bhop_corridor.checkpoints`: final hash 0x888df5741e08c890 -> 0x888df5741e08c890 (unchanged)
- `tests/golden/replay/content/bhop_ashford_gb.checkpoints`: final hash 0xca6333b8f80a6f3a -> 0xc5fc67a86d29b27b (changed)
- `tests/golden/replay/content/bhop_lab_movement.checkpoints`: final hash 0xa731ef2ae7a297e9 -> 0xeb64eacb3fd83c6b (changed)
- `tests/golden/replay/idle_mover_drift.checkpoints`: final hash 0xfbc710ab709371c0 -> 0xfbc710ab709371c0 (unchanged)
- `tests/golden/replay/movers_triggers.checkpoints`: final hash 0xf794599ed92fa98e -> 0xf794599ed92fa98e (unchanged)
- `tests/golden/replay/player_collisions.checkpoints`: final hash 0xa019be209b3f3aed -> 0xa019be209b3f3aed (unchanged)
- `tests/golden/replay/spells.checkpoints`: final hash 0xccafa7e8544252e7 -> 0xccafa7e8544252e7 (unchanged)
- `tests/golden/replay/sunder_halftime_overtime.checkpoints`: final hash 0xe4b7e38fa8c10b69 -> 0xe4b7e38fa8c10b69 (unchanged)
- `tests/golden/replay/sunder_plant_eruption.checkpoints`: final hash 0xd0ca8a578aa22072 -> 0xd0ca8a578aa22072 (unchanged)
- `tests/golden/replay/sunder_seal.checkpoints`: final hash 0x4bb51a387cb8929c -> 0x4bb51a387cb8929c (unchanged)
- the 5 older scenario demos and both content demos were re-recorded as well: their headers had fewer `GameRules` fields (recorded before MVP M3) and the content demos carry this build's map checksum; the replays are unchanged.
- the golden set is now about 0.97 MB (budget 1.5 MB).
- commit trailer: `Golden-Update: Compact checkpoints (version 2): records unchanged since the previous checkpoint are written as '<key> ='; every expanded dump and the simulation are unchanged`; independent review required (README.md)

## 2026-12-16 01:48 UTC: New scripted scenario sunder_drop_pickup (tests/data/replay): a sale, the Rift Seed dropped, picked up by a teammate and planted

- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/sunder_drop_pickup.checkpoints`: new, final hash 0x09c96cc98938414f
- 11 other golden(s) unchanged (files kept)
- commit trailer: `Golden-Update: New scripted scenario sunder_drop_pickup (tests/data/replay): a sale, the Rift Seed dropped, picked up by a teammate and planted`; independent review required (README.md)

## 2026-12-16 08:21 UTC: MVP M5: Sunder bot scenarios (plant, Seal, retake, save)

- new scenarios on an in-memory two-site map with a navmesh baked by grimc (`replay_bots`): the bot director
  thinks every tick like `sv_frame`; scripted Covenant humans (god until the plant) where bots must react
- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`); Clang 18 records byte-identical demos
- `tests/golden/replay/bots_plant.checkpoints`: new, final hash 0x996af6ef4d2223e9
- `tests/golden/replay/bots_seal.checkpoints`: new, final hash 0x8522dd30f1c8ecb4
- `tests/golden/replay/bots_retake.checkpoints`: new, final hash 0x6689d22cb6f3dd40
- `tests/golden/replay/bots_save.checkpoints`: new, final hash 0x4cb2c252854c295e
- 12 other golden(s) unchanged (files kept)
- the golden set is now about 1.43 MiB (budget 1.5 MiB).
- commit trailer: `Golden-Update: MVP M5 Sunder bot replay scenarios (plant, Seal, retake, save)`; independent review required (README.md)

## 2026-12-16 09:40 UTC: MVP M6: utilities: new utility_throws scenario; arsenal re-recorded (items.gdf gained the utilities' effects, so the config strings differ at tick 0)

- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/arsenal.checkpoints`: final hash 0x0ba4582157b192ce -> 0xb129aa629f905be2 (changed)
- `tests/golden/replay/content/bhop_ashford_gb.checkpoints`: final hash 0xc5fc67a86d29b27b -> 0xee5e172a531e28f9 (changed)
- `tests/golden/replay/content/bhop_lab_movement.checkpoints`: final hash 0xeb64eacb3fd83c6b -> 0x98987e83fc722aaf (changed)
- `tests/golden/replay/utility_throws.checkpoints`: new, final hash 0xd12d2eee2c8c76e2
- 13 other golden(s) unchanged (files kept)
- `utility_throws` (496 ticks): the four utilities thrown with the bots' throw solver; coverage checks that the fire
  burns a player, fog puts it out, Thunder parts the fog and a Sunburst blinds a watcher. Clang 18 replays it and the
  re-recorded `arsenal` with 0 hash mismatches.
- the two content demos were rewritten by `--update`: their headers carry the spell definitions' hash and this
  build's map checksum; before the update they replayed with only informational header notes (no state difference).
- the golden set is now about 1.50 MiB (budget 1.5 MiB): the next scenario needs room made first.
- commit trailer: `Golden-Update: MVP M6: utilities: new utility_throws scenario; arsenal re-recorded (items.gdf gained the utilities' effects, so the config strings differ at tick 0)`; independent review required (README.md)

## 2026-12-16 10:50 UTC: MVP M7: arsenal and utility_throws re-recorded (items.gdf gained cast and impact sounds and cast effects, so the config strings differ at tick 0); the content demo bhop_ashford_gb is replaced by a 16 s bhop_ashford_keep (the shipped map's timedemo; the golden set budget)

- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/arsenal.checkpoints`: final hash 0xb129aa629f905be2 -> 0x107bb8664e7bed66 (changed)
- `tests/golden/replay/content/bhop_ashford_gb.checkpoints`: removed (the demo and its checkpoints; `ashford_gb` stays a test map)
- `tests/golden/replay/content/bhop_ashford_keep.checkpoints`: new, final hash 0x5360fda34fefb6c2
- `tests/golden/replay/content/bhop_lab_movement.checkpoints`: final hash 0x98987e83fc722aaf -> 0x1b5e925460701f1d (changed: the content demos load content/defs/items.gdf, so their config strings changed too)
- `tests/golden/replay/utility_throws.checkpoints`: final hash 0xd12d2eee2c8c76e2 -> 0xc8cfa17b034060c1 (changed)
- 13 other golden(s) unchanged (files kept); every changed state dump differs only in the config string hash and the world hashes that cover it
- the golden set is now 1,568,896 bytes (budget 1,572,864): the next scenario needs room made first.
- commit trailer: `Golden-Update: MVP M7: arsenal and utility_throws re-recorded (items.gdf gained cast and impact sounds and cast effects, so the config strings differ at tick 0); the content demo bhop_ashford_gb is replaced by a 16 s bhop_ashford_keep (the shipped map's timedemo; the golden set budget)`; independent review required (README.md)

## 2026-12-16 10:58 UTC: MVP M8: new signatures and minions scenarios; arsenal and utility_throws re-recorded for the Grave Bell's cast (gravity, bounce, summon, cosmetics) in items.gdf

- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/arsenal.checkpoints`: final hash 0x107bb8664e7bed66 -> 0x575ebc5b97c9dd15 (changed)
- `tests/golden/replay/bhop_corridor.checkpoints`: final hash 0x888df5741e08c890 -> 0x888df5741e08c890 (unchanged)
- `tests/golden/replay/bots_plant.checkpoints`: final hash 0x996af6ef4d2223e9 -> 0x996af6ef4d2223e9 (unchanged)
- `tests/golden/replay/bots_retake.checkpoints`: final hash 0x6689d22cb6f3dd40 -> 0x6689d22cb6f3dd40 (unchanged)
- `tests/golden/replay/bots_save.checkpoints`: final hash 0x4cb2c252854c295e -> 0x4cb2c252854c295e (unchanged)
- `tests/golden/replay/bots_seal.checkpoints`: final hash 0x8522dd30f1c8ecb4 -> 0x8522dd30f1c8ecb4 (unchanged)
- `tests/golden/replay/idle_mover_drift.checkpoints`: final hash 0xfbc710ab709371c0 -> 0xfbc710ab709371c0 (unchanged)
- `tests/golden/replay/minions.checkpoints`: new, final hash 0xe75ad7a6fb8d9e97
- `tests/golden/replay/movers_triggers.checkpoints`: final hash 0xf794599ed92fa98e -> 0xf794599ed92fa98e (unchanged)
- `tests/golden/replay/player_collisions.checkpoints`: final hash 0xa019be209b3f3aed -> 0xa019be209b3f3aed (unchanged)
- `tests/golden/replay/signatures.checkpoints`: new, final hash 0xa8cb4d0bca37137c
- `tests/golden/replay/spells.checkpoints`: final hash 0xccafa7e8544252e7 -> 0xccafa7e8544252e7 (unchanged)
- `tests/golden/replay/sunder_drop_pickup.checkpoints`: final hash 0x09c96cc98938414f -> 0x09c96cc98938414f (unchanged)
- `tests/golden/replay/sunder_halftime_overtime.checkpoints`: final hash 0xe4b7e38fa8c10b69 -> 0xe4b7e38fa8c10b69 (unchanged)
- `tests/golden/replay/sunder_plant_eruption.checkpoints`: final hash 0xd0ca8a578aa22072 -> 0xd0ca8a578aa22072 (unchanged)
- `tests/golden/replay/sunder_seal.checkpoints`: final hash 0x4bb51a387cb8929c -> 0x4bb51a387cb8929c (unchanged)
- `tests/golden/replay/utility_throws.checkpoints`: final hash 0xc8cfa17b034060c1 -> 0x13918b010b26ae6b (changed)
- 2 other golden(s) unchanged (files kept)
- commit trailer: `Golden-Update: MVP M8: new signatures and minions scenarios; arsenal and utility_throws re-recorded for the Grave Bell's cast (gravity, bounce, summon, cosmetics) in items.gdf`; independent review required (README.md)

## 2026-12-16 11:58 UTC: MVP M8: the Grave Bell's cast and the Skeleton add config strings (sounds, effects, model); the simulation is unchanged

- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/content/bhop_ashford_keep.checkpoints`: final hash 0x5360fda34fefb6c2 -> 0x9c8fec6a56660688 (changed)
- `tests/golden/replay/content/bhop_lab_movement.checkpoints`: final hash 0x1b5e925460701f1d -> 0x84d220284a2f2e8b (changed)
- 17 other golden(s) unchanged (files kept)
- commit trailer: `Golden-Update: MVP M8: the Grave Bell's cast and the Skeleton add config strings (sounds, effects, model); the simulation is unchanged`; independent review required (README.md)

## 2026-12-16 18:18 UTC: playtest 2026-12-16: weapon damage halved (D-34) and human-like Sunder bots (hearing, retake, aim); bot scenarios at Hard, signatures shooters adjusted

- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/arsenal.checkpoints`: final hash 0x575ebc5b97c9dd15 -> 0xd97d6c5104179002 (changed)
- `tests/golden/replay/bhop_corridor.checkpoints`: final hash 0x888df5741e08c890 -> 0x888df5741e08c890 (unchanged)
- `tests/golden/replay/bots_plant.checkpoints`: final hash 0x996af6ef4d2223e9 -> 0x7177576182f803ed (changed)
- `tests/golden/replay/bots_retake.checkpoints`: final hash 0x6689d22cb6f3dd40 -> 0xd3aec2e01e4aa99b (changed)
- `tests/golden/replay/bots_save.checkpoints`: final hash 0x4cb2c252854c295e -> 0x71f0695338bc8e03 (changed)
- `tests/golden/replay/bots_seal.checkpoints`: final hash 0x8522dd30f1c8ecb4 -> 0x56f677412e7b084f (changed)
- `tests/golden/replay/idle_mover_drift.checkpoints`: final hash 0xfbc710ab709371c0 -> 0xfbc710ab709371c0 (unchanged)
- `tests/golden/replay/minions.checkpoints`: final hash 0xe75ad7a6fb8d9e97 -> 0x314bbb93fbb9f31d (changed)
- `tests/golden/replay/movers_triggers.checkpoints`: final hash 0xf794599ed92fa98e -> 0xf794599ed92fa98e (unchanged)
- `tests/golden/replay/player_collisions.checkpoints`: final hash 0xa019be209b3f3aed -> 0xa019be209b3f3aed (unchanged)
- `tests/golden/replay/signatures.checkpoints`: final hash 0xa8cb4d0bca37137c -> 0xd759b657e65e375e (changed)
- `tests/golden/replay/spells.checkpoints`: final hash 0xccafa7e8544252e7 -> 0x4103c6c0247a88e1 (changed)
- `tests/golden/replay/sunder_drop_pickup.checkpoints`: final hash 0x09c96cc98938414f -> 0x09c96cc98938414f (unchanged)
- `tests/golden/replay/sunder_halftime_overtime.checkpoints`: final hash 0xe4b7e38fa8c10b69 -> 0xe4b7e38fa8c10b69 (unchanged)
- `tests/golden/replay/sunder_plant_eruption.checkpoints`: final hash 0xd0ca8a578aa22072 -> 0xd0ca8a578aa22072 (unchanged)
- `tests/golden/replay/sunder_seal.checkpoints`: final hash 0x4bb51a387cb8929c -> 0x4bb51a387cb8929c (unchanged)
- `tests/golden/replay/utility_throws.checkpoints`: final hash 0x13918b010b26ae6b -> 0x13918b010b26ae6b (unchanged)
- 2 other golden(s) unchanged (files kept)
- commit trailer: `Golden-Update: playtest 2026-12-16: weapon damage halved (D-34) and human-like Sunder bots (hearing, retake, aim); bot scenarios at Hard, signatures shooters adjusted`; independent review required (README.md)

## 2026-12-18 00:09 UTC: Playtest 2026-12-17 (D-35): every item casts once per press at a slower rate with more damage per cast and fewer charges; no draw, burst or Greater Fireball. The Covenant bots follow a play (formation, tempo, route) and walk around a blocking character

- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/arsenal.checkpoints`: final hash 0xd97d6c5104179002 -> 0x43a40fb504e6210d (changed)
- `tests/golden/replay/bhop_corridor.checkpoints`: final hash 0x888df5741e08c890 -> 0x467949cf834293a6 (changed)
- `tests/golden/replay/bots_plant.checkpoints`: final hash 0x7177576182f803ed -> 0x9c0a9cf7b12c542e (changed)
- `tests/golden/replay/bots_retake.checkpoints`: final hash 0xd3aec2e01e4aa99b -> 0xf01bd97f02466f5c (changed)
- `tests/golden/replay/bots_save.checkpoints`: final hash 0x71f0695338bc8e03 -> 0xc85080c3c217ee9e (changed)
- `tests/golden/replay/bots_seal.checkpoints`: final hash 0x56f677412e7b084f -> 0x6b9f7236cf6c9f29 (changed)
- `tests/golden/replay/content/bhop_ashford_keep.checkpoints`: final hash 0x9c8fec6a56660688 -> 0x48c48d5ca74228c8 (changed)
- `tests/golden/replay/content/bhop_lab_movement.checkpoints`: final hash 0x84d220284a2f2e8b -> 0xf5d5bf3f1da47d73 (changed)
- `tests/golden/replay/idle_mover_drift.checkpoints`: final hash 0xfbc710ab709371c0 -> 0xd0929c9efe9bf872 (changed)
- `tests/golden/replay/minions.checkpoints`: final hash 0x314bbb93fbb9f31d -> 0xeac7e66e2a0378e6 (changed)
- `tests/golden/replay/movers_triggers.checkpoints`: final hash 0xf794599ed92fa98e -> 0x88ad0ca069a7b88b (changed)
- `tests/golden/replay/player_collisions.checkpoints`: final hash 0xa019be209b3f3aed -> 0x90e99d222920033a (changed)
- `tests/golden/replay/signatures.checkpoints`: final hash 0xd759b657e65e375e -> 0xee1fdd9694bfffe4 (changed)
- `tests/golden/replay/spells.checkpoints`: final hash 0x4103c6c0247a88e1 -> 0x648bf539828a7236 (changed)
- `tests/golden/replay/sunder_drop_pickup.checkpoints`: final hash 0x09c96cc98938414f -> 0xe6622b7e3a49834f (changed)
- `tests/golden/replay/sunder_halftime_overtime.checkpoints`: final hash 0xe4b7e38fa8c10b69 -> 0x25c536685fef4eac (changed)
- `tests/golden/replay/sunder_plant_eruption.checkpoints`: final hash 0xd0ca8a578aa22072 -> 0x33fc4b99fec3c6ab (changed)
- `tests/golden/replay/sunder_seal.checkpoints`: final hash 0x4bb51a387cb8929c -> 0xea4bf258d4eff2c8 (changed)
- `tests/golden/replay/utility_throws.checkpoints`: final hash 0x13918b010b26ae6b -> 0x4ddfd3069cc48a88 (changed)
- commit trailer: `Golden-Update: Playtest 2026-12-17 (D-35): every item casts once per press at a slower rate with more damage per cast and fewer charges; no draw, burst or Greater Fireball. The Covenant bots follow a play (formation, tempo, route) and walk around a blocking character`; independent review required (README.md)

## 2026-12-18 23:30 UTC: Playtest 2026-12-18: first-cast accuracy after 0.2 s idle (was 0.55-0.85 s) once the drift has settled; Thunder Rod first cast 0; casts leave from the smoothed camera eye

- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/arsenal.checkpoints`: final hash 0x43a40fb504e6210d -> 0x3150a93d538f0346 (changed)
- `tests/golden/replay/bhop_corridor.checkpoints`: final hash 0x467949cf834293a6 -> 0x467949cf834293a6 (unchanged)
- `tests/golden/replay/bots_plant.checkpoints`: final hash 0x9c0a9cf7b12c542e -> 0x9c0a9cf7b12c542e (unchanged)
- `tests/golden/replay/bots_retake.checkpoints`: final hash 0xf01bd97f02466f5c -> 0x90e80bd7a4967949 (changed)
- `tests/golden/replay/bots_save.checkpoints`: final hash 0xc85080c3c217ee9e -> 0xc85080c3c217ee9e (unchanged)
- `tests/golden/replay/bots_seal.checkpoints`: final hash 0x6b9f7236cf6c9f29 -> 0x6b9f7236cf6c9f29 (unchanged)
- `tests/golden/replay/idle_mover_drift.checkpoints`: final hash 0xd0929c9efe9bf872 -> 0xd0929c9efe9bf872 (unchanged)
- `tests/golden/replay/minions.checkpoints`: final hash 0xeac7e66e2a0378e6 -> 0xeac7e66e2a0378e6 (unchanged)
- `tests/golden/replay/movers_triggers.checkpoints`: final hash 0x88ad0ca069a7b88b -> 0x88ad0ca069a7b88b (unchanged)
- `tests/golden/replay/player_collisions.checkpoints`: final hash 0x90e99d222920033a -> 0x90e99d222920033a (unchanged)
- `tests/golden/replay/signatures.checkpoints`: final hash 0xee1fdd9694bfffe4 -> 0xee1fdd9694bfffe4 (unchanged)
- `tests/golden/replay/spells.checkpoints`: final hash 0x648bf539828a7236 -> 0x648bf539828a7236 (unchanged)
- `tests/golden/replay/sunder_drop_pickup.checkpoints`: final hash 0xe6622b7e3a49834f -> 0xe6622b7e3a49834f (unchanged)
- `tests/golden/replay/sunder_halftime_overtime.checkpoints`: final hash 0x25c536685fef4eac -> 0x25c536685fef4eac (unchanged)
- `tests/golden/replay/sunder_plant_eruption.checkpoints`: final hash 0x33fc4b99fec3c6ab -> 0x33fc4b99fec3c6ab (unchanged)
- `tests/golden/replay/sunder_seal.checkpoints`: final hash 0xea4bf258d4eff2c8 -> 0xea4bf258d4eff2c8 (unchanged)
- `tests/golden/replay/utility_throws.checkpoints`: final hash 0x4ddfd3069cc48a88 -> 0x4ddfd3069cc48a88 (unchanged)
- 2 other golden(s) unchanged (files kept)
- commit trailer: `Golden-Update: Playtest 2026-12-18: first-cast accuracy after 0.2 s idle (was 0.55-0.85 s) once the drift has settled; Thunder Rod first cast 0; casts leave from the smoothed camera eye`; independent review required (README.md)

## 2026-12-19 — Online team selection (Linux, GCC 14.2)

- `sunder_halftime_overtime` now records a warmup side change through the player action stream before the first tick. Demo and checkpoints regenerated together.
- Final hash changed from `0x25c536685fef4eac` to `0xc204971638ccc768`. The replay suite reproduced the new checkpoints.
- Commit trailer `Golden-Update: record a warmup team change in the Sunder overtime scenario`. Independent review pending.

## 2026-12-21 00:37 UTC: Arsenal v2 stage A (arsenal-v2.md 2.1-2.7, 2.12): new spell definitions and effect and sound names (config strings) in every scenario; the arsenal scenario gains the stream, beam, chains, Ball Lightning, ricochets, the alternate spells and the Flame Carpet

- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/arsenal.checkpoints`: final hash 0x3150a93d538f0346 -> 0xcd8b383d8441633c (changed)
- `tests/golden/replay/bhop_corridor.checkpoints`: final hash 0x467949cf834293a6 -> 0x251289afe446273a (changed)
- `tests/golden/replay/bots_plant.checkpoints`: final hash 0x9c0a9cf7b12c542e -> 0xa750f543cf17acfb (changed)
- `tests/golden/replay/bots_retake.checkpoints`: final hash 0x90e80bd7a4967949 -> 0xe5fc0c3cea756b4b (changed)
- `tests/golden/replay/bots_save.checkpoints`: final hash 0xc85080c3c217ee9e -> 0xa2e7c904f0b0b19e (changed)
- `tests/golden/replay/bots_seal.checkpoints`: final hash 0x6b9f7236cf6c9f29 -> 0x58832cfe1b03ba6c (changed)
- `tests/golden/replay/idle_mover_drift.checkpoints`: final hash 0xd0929c9efe9bf872 -> 0xb20f9f120eeb12ef (changed)
- `tests/golden/replay/minions.checkpoints`: final hash 0xeac7e66e2a0378e6 -> 0xdfd5cdba94cac8aa (changed)
- `tests/golden/replay/movers_triggers.checkpoints`: final hash 0x88ad0ca069a7b88b -> 0x81dd5903dbe2fcaa (changed)
- `tests/golden/replay/player_collisions.checkpoints`: final hash 0x90e99d222920033a -> 0x0b049b18b20e37c8 (changed)
- `tests/golden/replay/signatures.checkpoints`: final hash 0xee1fdd9694bfffe4 -> 0x922242cd0687c259 (changed)
- `tests/golden/replay/spells.checkpoints`: final hash 0x648bf539828a7236 -> 0x8f233f2c1e0f80a5 (changed)
- `tests/golden/replay/sunder_drop_pickup.checkpoints`: final hash 0xe6622b7e3a49834f -> 0xc6372aba1e1318ab (changed)
- `tests/golden/replay/sunder_halftime_overtime.checkpoints`: final hash 0xc204971638ccc768 -> 0x3cb08f74e12ecc7e (changed)
- `tests/golden/replay/sunder_plant_eruption.checkpoints`: final hash 0x33fc4b99fec3c6ab -> 0x7f51171e935c3b56 (changed)
- `tests/golden/replay/sunder_seal.checkpoints`: final hash 0xea4bf258d4eff2c8 -> 0xbae03304818b9b58 (changed)
- `tests/golden/replay/utility_throws.checkpoints`: final hash 0x4ddfd3069cc48a88 -> 0x9bac757885c53a9d (changed)
- 2 other golden(s) unchanged (files kept)
- commit trailer: `Golden-Update: Arsenal v2 stage A (arsenal-v2.md 2.1-2.7, 2.12): new spell definitions and effect and sound names (config strings) in every scenario; the arsenal scenario gains the stream, beam, chains, Ball Lightning, ricochets, the alternate spells and the Flame Carpet`; independent review required (README.md)

## 2026-12-21 00:37 UTC: Arsenal v2 stage A: the item table changed (prism_wand replaces arcane_darts, Chain Lightning Tome move speed 210)

- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/content/bhop_ashford_keep.checkpoints`: final hash 0x48c48d5ca74228c8 -> 0x373a7c825a319f3f (changed)
- `tests/golden/replay/content/bhop_lab_movement.checkpoints`: final hash 0xf5d5bf3f1da47d73 -> 0xad42de1847e5269e (changed)
- 17 other golden(s) unchanged (files kept)
- commit trailer: `Golden-Update: Arsenal v2 stage A: the item table changed (prism_wand replaces arcane_darts, Chain Lightning Tome move speed 210)`; independent review required (README.md)

## 2026-12-21 01:38 UTC: arsenal v2 stage B: sv_bhop_cap default 1.20 (was 1.15; D-6 revised) changes the recorded MoveVars; items.gdf gains the Ice Wall and Wind Leap alternates, the real Rime Rune and three utilities (move-speed table and item data)

- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/arsenal.checkpoints`: final hash 0xcd8b383d8441633c -> 0xd5439dfb9fff8ca7 (changed)
- `tests/golden/replay/bhop_corridor.checkpoints`: final hash 0x251289afe446273a -> 0x34eb93855f50feea (changed)
- `tests/golden/replay/bots_plant.checkpoints`: final hash 0xa750f543cf17acfb -> 0x39be0d7e86bc5640 (changed)
- `tests/golden/replay/bots_retake.checkpoints`: final hash 0xe5fc0c3cea756b4b -> 0xbd42e027650a6a05 (changed)
- `tests/golden/replay/bots_save.checkpoints`: final hash 0xa2e7c904f0b0b19e -> 0xd1522d4cffab1eec (changed)
- `tests/golden/replay/bots_seal.checkpoints`: final hash 0x58832cfe1b03ba6c -> 0x640663b176e9f6b3 (changed)
- `tests/golden/replay/content/bhop_ashford_keep.checkpoints`: final hash 0x373a7c825a319f3f -> 0xa2ec535013ac76a3 (changed)
- `tests/golden/replay/content/bhop_lab_movement.checkpoints`: final hash 0xad42de1847e5269e -> 0xa8b77e717720beaa (changed)
- `tests/golden/replay/idle_mover_drift.checkpoints`: final hash 0xb20f9f120eeb12ef -> 0x63b4c0c47bba6ea8 (changed)
- `tests/golden/replay/minions.checkpoints`: final hash 0xdfd5cdba94cac8aa -> 0x805b35cd895a1e35 (changed)
- `tests/golden/replay/movers_triggers.checkpoints`: final hash 0x81dd5903dbe2fcaa -> 0x384e9d648a150d10 (changed)
- `tests/golden/replay/player_collisions.checkpoints`: final hash 0x0b049b18b20e37c8 -> 0x72666aea30be672d (changed)
- `tests/golden/replay/signatures.checkpoints`: final hash 0x922242cd0687c259 -> 0x057bd9c7c3773805 (changed)
- `tests/golden/replay/spells.checkpoints`: final hash 0x8f233f2c1e0f80a5 -> 0xfc13596ded8b0145 (changed)
- `tests/golden/replay/sunder_drop_pickup.checkpoints`: final hash 0xc6372aba1e1318ab -> 0x0b5527df957a06cc (changed)
- `tests/golden/replay/sunder_halftime_overtime.checkpoints`: final hash 0x3cb08f74e12ecc7e -> 0x4a3ae13765700676 (changed)
- `tests/golden/replay/sunder_plant_eruption.checkpoints`: final hash 0x7f51171e935c3b56 -> 0xac7810dbac3d4772 (changed)
- `tests/golden/replay/sunder_seal.checkpoints`: final hash 0xbae03304818b9b58 -> 0xfaf71ff62ab12e20 (changed)
- `tests/golden/replay/utility_throws.checkpoints`: final hash 0x9bac757885c53a9d -> 0xe6c0b27fd9c53d87 (changed)
- commit trailer: `Golden-Update: arsenal v2 stage B: sv_bhop_cap default 1.20 (was 1.15; D-6 revised) changes the recorded MoveVars; items.gdf gains the Ice Wall and Wind Leap alternates, the real Rime Rune and three utilities (move-speed table and item data)`; independent review required (README.md)

## 2026-12-21 02:28 UTC: the MVP layout is the test map ashford_mvp since the rebuilt Ashford Keep took its name: the bunny-hop demo is recorded on it as bhop_ashford_mvp (same route, same geometry)

- recorded by: gcc 13.3.0 (build directory `build/linux-gcc`)
- `tests/golden/replay/content/bhop_ashford_mvp.checkpoints`: new, final hash 0xdb91f7bf2a674909
- `tests/golden/replay/content/bhop_lab_movement.checkpoints`: final hash 0xa8b77e717720beaa -> 0x03a3f8cbc4bac0e2 (changed)
- 17 other golden(s) unchanged (files kept)
- commit trailer: `Golden-Update: the MVP layout is the test map ashford_mvp since the rebuilt Ashford Keep took its name: the bunny-hop demo is recorded on it as bhop_ashford_mvp (same route, same geometry)`; independent review required (README.md)
