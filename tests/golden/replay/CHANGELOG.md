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
