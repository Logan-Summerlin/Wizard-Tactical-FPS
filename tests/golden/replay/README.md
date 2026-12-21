# Replay goldens

Replay regression tests for the deterministic simulation (QA principles
sections 7 and 16, ADR-0006, ADR-0012). A GDEM demo stores the world's
inputs; re-simulating it must give the same game. These goldens catch
regressions in movement, movers, triggers, damage, spells and bots on every
compiler, without compiled content, and (nightly) on the real maps.

| Path | Contents |
|---|---|
| `<scenario>.gdem` | the recorded inputs of a programmatic scenario (GDEM v1, `game/shared/demo.h`) |
| `<scenario>.checkpoints` | canonical state dumps of its re-simulation every 64 ticks and at the last tick, plus a header (ticks, final world hash, recording compiler, spell definition hash, map simulation hash, reason); compact (version 2): a record unchanged since the previous checkpoint is written `<key> =` |
| `content/<name>.gdem`, `.checkpoints` | bunny-hop bot demos on the compiled maps (`ashford_keep`, the shipped map since MVP M7, and `lab_movement`), checkpoints every 256 ticks |
| `CHANGELOG.md` | every golden update: date, reason, compiler, old and new final hashes of the files that changed |
| `../../data/replay/<scenario>.replay.gdf` | the script of a scripted scenario (no code: "Scripted scenarios" below) |

Code: `game/server/sv_state_dump.{h,cpp}` (dump writer, parser, comparator),
`game/server/sv_replay.{h,cpp}` (checkpoint files, replay with checkpoints,
settings drift), `apps/spellstrike_ds/ds_replay.cpp` (console commands),
`tests/unit/replay/` (scenarios and tests), `tools/ci/replay.py` (runner).

## Scenarios (ctest `unit_replay`, binary `grim_tests_replay`)

Every map is built in memory (`tests/unit/replay/replay_scenarios.cpp`); every
input goes through the world's recorded input API and the normal
`DemoRecorder`. Each scenario lists what it must cover; the live run checks
that list, so a scenario that stops exercising its purpose fails instead of
silently testing less.

| Scenario | Ticks | Covers |
|---|---|---|
| `bhop_corridor` | 960 | a route bot bunny-hopping a corridor with a step and a block (air strafing above 250 u/s, D-12 landing penalty, waypoints, no skips) and a wander bot (seeded RNG) |
| `player_collisions` | 640 | four players: head-on collision, sliding, pushing, crouch-jumping onto a crouched player's head (`ground_model` <= -2); a player joining at tick 128 and leaving at 520; a console kill and the respawn |
| `movers_triggers` | 960 | a door opened by touch, then blocked by a player while closing (crush damage, reverse); a plat carrying its rider up to a ledge; `trigger_push` (repeated launches), `trigger_teleport`, `trigger_hurt`; `ent_fire` toggling a switchable light; a console kill |
| `spells` | 960 | Stormcaller bolts (hitscan, falloff at 500/1000/1500 u, ward, ward + hood, a human caster with 2 ticks of interpolation: lag compensation rewinds) on dummies, a strafing dummy and a running, hopping player; Fireball (projectile, direct hit + splash, burn status for 3 s on a warded dummy, splash on the floor and a wall, a fireball jump: self damage, knockback, fall damage), a manual recharge; dummy deaths and respawns |
| `idle_mover_drift` | 960 | 15 s of mostly idle players: a rider on a toggled lift (5 trips), a rider stepping on and off a plat (it cycles), an idle player (must not move by a single bit), an idle and a strafing dummy: numerical drift |
| `sunder_plant_eruption` | 760 | Sunder (MVP M3): a Warden buys a ward in the freeze time (a recorded player action), the Covenant carrier selects the Rift Seed (key 5), runs onto Nexus A and plants (3.2 s), the Rift erupts after 5 s: the Warden next to the Nexus dies, the one beyond the 600 u radius lives; round income, the next round's respawns and seed assignment |
| `sunder_seal` | 832 | Sunder: a plant, then a Warden seals for 250 ticks of a 384-unit Seal, lets go (the 50% checkpoint keeps 192), seals again to the end: the Wardens win by the Seal |
| `arsenal` | 880 | MVP M2: every held item of `content/defs/items.gdf` (the real definitions, not the built-in ones) is given with the cheat `give` and cast at a warded dummy 400 u away: hitscan wands and foci, projectiles (the Frostshard, the Fireball, the Longbow), the Gale Staff's cone, the Void Lance and Longbow zoom, each with one press per cast (D-35); since arsenal v2 stage A also the channels held (the Hellfire Stream, Arc Lightning), chains and Ball Lightning's aura reaching a second dummy, Prism Wand and Arcane Orb casts ricocheting off the floor into the target, every alternate spell in the last third of its item's slot and the Flame Carpet's field; a second player hits a dummy with both melee items. A change to an item definition changes this golden on purpose |
| `sunder_drop_pickup` (scripted) | 560 | Sunder, from `tests/data/replay/sunder_drop_pickup.replay.gdf`: a Warden buys a ward in the freeze time and sells it back, the Covenant carrier drops the Rift Seed, a teammate walks over it (pick-up), takes it in hand and plants it on Nexus A |
| `sunder_halftime_overtime` | 320 | Sunder MR1 with overtime MR1: eliminations (console kills), halftime (side swap, economy reset), 1-1 to overtime (10,000 gold), overtime side swap, match end, a new match starting |
| `bots_plant` | 760 | Sunder bots (MVP M5) on a two-site map with a navmesh baked by grimc: a Covenant bot alone carries the seed onto a Nexus and plants; the Rift erupts |
| `bots_seal` | 960 | a Warden bot fights a god-mode scripted planter, then (the planter killed) walks to the planted Rift and Seals: the Wardens win by the Seal |
| `bots_retake` | 960 | two Warden bots retake a site: they kill the planter and a guard (both lose god at the plant), then Seal |
| `bots_save` | 800 | a 3 s Rift: too late to Seal, the Warden bot saves (runs from the Rift without fighting) and survives outside the blast radius |

## What the tests check

For every scenario (`replay_golden_test.cpp`):

| | Check |
|---|---|
| gate | the committed demo re-simulated: every checkpoint within tolerance of the committed one |
| gate | two replays in one process give identical per-tick world hashes and identical dumps (determinism within a build) |
| gate | a live run (bots and scripted players thinking now, recorded through `DemoRecorder`) matches the checkpoints too, so changes in bot brains or scenario scripts are caught, not only changes of the simulation |
| gate | the scenario's coverage list (above) still holds on the live run |
| gate | the demo was recorded with today's default `MoveVars` and `GameRules` (see "Settings drift") |
| info | the per-tick world hashes against the recorded ones (`REPLAY-HASH` message): bit equality across compilers is not required (ADR-0012); GCC 13 and Clang 18 were measured bit-exact on every scenario and content demo |
| info | whether the live recording is byte-identical to the committed demo; whether the spell definitions changed since the recording (`REPLAY-NOTE`) |

`state_dump_test.cpp` covers the dump format itself: schema (every record kind
appears and follows its field list), parser errors, each tolerance class at
its boundary, difference reports (first entity/field, expected vs actual, file
lines), missing/extra records, escaping, checkpoint files, settings drift and
map identity.

Every scenario test prints one machine-readable line
(`MESSAGE: REPLAY scenario=... status=... checkpoints=... failed=... hash_mismatches=...`)
that `tools/ci/replay.py` parses.

## The canonical state dump

`state_dump_write(world)` (also the dedicated server's `state_dump [file]`)
writes, one record per line and in a fixed order: `statedump 1`, `tick N`,
`world` (map, map simulation hash, RNG seed, entity/player/projectile/name
counts), `movevars` (hash and the fields that differ from the defaults),
`rules`, `cs` (config string hash without the map checksum string, serial),
`lightstyle` (every non-default style: switched lights), `spells` (definition
hash, cast/hit/explosion/rewind counters, lag compensation frames), then every
live entity in index order: `ent` (generation, type, classname, targetname,
target, team, flags, origin, velocity, angles, bounds, owner, model, brush
model, map entity, think tick, effect bits, loop sound, animation, last event,
spawn) followed by its components: `player` / `pmove` / `spell` (slot, health,
ward, held item, inventory, statuses, last command, view angles, kills/deaths,
damage, punch and forced angles; the whole `PmoveState`; charges, reserves,
cast timing, drift), `mover` (state, offsets, move start/length, speed, wait,
return/open ticks, blocked ticks), `trigger` (enabled, activations, pending
hurt ticks), `dummy`, `breakable`, `light`, `projectile` (trajectory, owner,
spell, expiry, damage numbers) and `burn` (the spell system's burn state).

Floats use the shortest text that round-trips (`std::to_chars`), strings escape
every byte outside `!`..`~` plus `\`, `=` and `,` as `\xHH`, entity references
are `index:generation`.

## Tolerance policy

Comparison is per component and absolute. The class of every field is in the
schema table of `game/server/sv_state_dump.cpp`.

| Class | Tolerance | Fields | Why |
|---|---|---|---|
| position | 1/64 u | origins, offsets, bounds, distances, view height, step distance, projectile base and radius | ADR-0012: consistency within 1/64 u is the cross-compiler gate (the pmove goldens use the same number) |
| velocity | 1/16 u/s | velocities, trajectory deltas, fall speed, mover speed, gravity | half the network quantum (velocities travel at 1/8 u/s, `net_fields`): a difference the netcode cannot even transmit. Integrated over one tick it moves the player 1/1024 u, 1/16 of the position tolerance, so a velocity difference that matters shows up as a position difference first |
| angle | 1/256 deg | angles, view angles, punch, drift, dummy yaw | below the 360/65536 deg (0.0055 deg) quantum of `UserCmd` and `Angle16` |
| amount | 1/64 point | health, ward, damage dealt/taken, dummy damage, crush damage, heat | damage is computed from distances (falloff, splash): a position difference inside 1/64 u changes it by far less (Fireball splash, 55 points over 160 u: 1/64 u = 0.005 points); the smallest real change of a damage rule is orders of magnitude larger; the HUD shows integers |
| fraction | 1/1024 | duck amount, speed scale, ground normal, ward penetration | dimensionless 0..1 values: 0.1 %, far below any gameplay step (status slows are 20-45 %) |
| time | 1/1024 s | pmove timers (landing, tag, duck fatigue, ladder cooldown, water jump, duck press age), mover wait | 1/16 of a tick: timers step by exactly 1/64 s, so a larger difference means a timer started on another tick (a real behaviour difference) |
| exact | - | integers, enums, flags, ticks, counts, handles, names, hashes, settings | discrete state: a different value is a different game |
| info | not compared | `movevars nondefault`, `spells defs_hash` | `nondefault` lists the settings that differ from *this build's* defaults, so a changed default changes it even in a faithful replay; the `movevars hash` (exact) covers every value. `defs_hash` identifies the spell table, an input like the map: a changed table is reported (`REPLAY-NOTE`, `replay_check ... spells_changed=1`) and gated by its effect on the simulated state, so a balance change fails exactly the scenarios it changes |

Exact numbers spelled differently by another C library (`3` vs `3.0`) compare
equal. Bit equality of whole dumps and world hashes is reported, not required.

## Map identity

GDEM names its map by the `.gbsp` source checksum, an xxHash64 of the whole
`.bsp` including the lightmaps. ericw-tools' `light` and `vis` are not
deterministic: compiling `content/maps/lab_movement.map` twice gives files
that differ in the lightmaps lump, and one of three `ashford_gb` builds also
differed in one PVS byte (measured), so every content build gets a new
checksum. `map_simulation_hash()` (v2) hashes only what the simulation reads:
entities, planes, materials, models, brushes, brush sides, and each face's
plane, material, flags and bounds (brush surface types); never the PVS,
render vertices, lightmap placement or lighting. The checkpoint header stores
it (`map_sim_hash`). A relit build of the recorded
map (other checksum, same simulation data) is replayed with a NOTE; a map whose
geometry or entities changed is refused (`check=map-changed`): re-record the
golden if the change is intended. State dumps print the simulation hash, not
the checksum, and the config string hash skips the checksum string, so a relit
map gives byte-identical dumps; the world hashes then all differ (they cover
the checksum string), which is informational.

The in-memory scenario maps get a checksum from the scenario's own inputs (box
coordinates, contents, entity text), identical on every compiler: editing a
scenario's map makes its old demo refuse to play.

## Settings drift

A demo replays with the `MoveVars` and `GameRules` it was recorded with, so a
changed default (for example `sv_friction` 5 -> 5.1 in `move_vars.h`) would
not change any replay and the goldens would silently describe an older game.
The tests compare the recorded settings with today's defaults and fail with the
changed field ("movevars friction (sv_friction): recorded 5, now 5.1"); the DS
`replay_check` compares them with the server's cvars. In that case the replay
gate itself still passes (the recorded settings reproduce the recording) and
the live run fails at `movevars hash`. Spell definitions are not in the demo: a
changed definition changes the replay itself, and `REPLAY-NOTE` names the
changed definition hash.

## Running

```sh
cmake --build build/dev --target grim_tests_replay spellstrike_ds
ctest --test-dir build/dev -R unit_replay --output-on-failure   # the scenario goldens
python3 tools/ci/replay.py --build build/dev --base build/lead/base   # + content demos (nightly)
python3 tools/ci/replay.py --build build/dev --only ctest --json replay.json
```

Content demos need the compiled maps (`tools/build_content.py`); without them
they are reported as skipped, never as passed.

Diagnostics:

* `GRIM_REPLAY_ACTUAL_DIR=<dir> grim_tests_replay` (or `replay.py --keep-actual <dir>`) writes the actual checkpoints next to the golden ones: `diff` them.
* `GRIM_REPLAY_TRACE=<scenario> GRIM_REPLAY_TRACE_EVERY=8 grim_tests_replay -tc="replay: trace*" --no-skip` prints positions, movers and events of a live run.
* Dedicated server: `state_dump [file]`, `replay_check <demo> <checkpoints> [actual]`, `replay_checkpoints <demo> <out> [interval] [reason]`.

A failure names the first difference, e.g.
`tick 256: pmove 0 (player 'runner') origin[0] [position]: expected 365.15738, actual 365.17738 (|diff| 0.02 > 0.015625) (expected line 11, actual line 11)`.

### What a regression looks like (measured, QA-2a)

Three deliberate one-line changes, each in a scratch worktree, GCC 13 `dev`:

| Change | Fails | Diagnostic |
|---|---|---|
| `sv_friction` default 5 -> 5.1 (`game/shared/move_vars.h`) | all 5 scenarios (settings-drift check and live run; the replay gate passes, as it must) and both content demos (`[settings-drift]`) | `movevars friction (sv_friction): recorded 5, now 5.1`; live run: `tick 0: movevars hash [exact]`, max position difference 77.7 u |
| default `func_door` speed 100 -> 110 (`game/server/gw_spawn.cpp`) | `movers_triggers` only (replay and live) | `tick 0: mover 35 (func_door) speed[0] [velocity]: expected 100, actual 110`; 839 of 960 tick hashes differ from tick 121 (info) |
| Fireball splash radius 160 -> 150 (built-in spell table) | `spells` only (replay and live); `REPLAY-NOTE` on all five | `tick 256: projectile 42 (spell_projectile) splash_radius[0] [position]: expected 160, actual 150`; 627 tick hashes differ from tick 79 (info) |

A change below the tolerances passes the gate and only shows in the hash
stream: replaying the goldens without a later fix of the mover rider rounding
(`game/shared/mover_push.h`) gave 698 differing tick hashes in
`idle_mover_drift` and a largest position difference of 0.000617 u.

## Updating the goldens

Goldens change only on purpose, never as a reaction to a failing test:

1. Understand the failure: which scenario, which checkpoint, which field
   (`replay.py --keep-actual DIR`, then diff the actual and golden checkpoints).
   A difference you cannot explain is a bug: fix the code, not the golden.
2. If a gameplay change legitimately changes outcomes (a tuned constant, a
   movement or damage rule, a bot behaviour), get the change itself signed off
   (design decision, ADR or issue), then re-record:

   ```sh
   python3 tools/ci/replay.py --build build/dev --base build/lead/base --update \
       --reason "sv_friction 5 -> 5.1 (decision D-xx)"
   ```

   This runs `grim_tests_replay --update-goldens` with
   `GRIM_REPLAY_UPDATE_REASON`, regenerates the content demos
   (`spellstrike_ds -content content +demo_bot <map> bhop 20 <name>`, then
   `+replay_checkpoints`), appends an entry to `CHANGELOG.md` and verifies the
   result. Without a reason nothing is updated. A golden whose re-recording
   differs from the committed files only in its `reason` and `recorded_by`
   header lines is kept as it is (`REPLAY-UNCHANGED`), so an update rewrites
   exactly the goldens the change affects and the CHANGELOG entry names only
   those; when nothing changed, no entry is written.
3. Review the diff: the checkpoints are text, so the reviewer sees which
   fields of which entities changed, and by how much. A scenario whose coverage
   list fails after the change must be redesigned, not re-recorded.
4. Commit with the trailer `Golden-Update: <reason>` (enforced by
   `tools/ci/check_goldens.py` for `tests/golden/**`) and get an independent
   review of the golden diff (QA principles section 13).

Bug fixes that change outcomes follow the same path; the reason names the bug
and the regression test.

## Adding a scenario

Most scenarios need no code: write a script (next section). A scenario that
needs a new map, a bot brain or inputs that react to the game state is code:
add a map builder and a `Driver` to `replay_scenarios.cpp` (inputs only through
`set_player_cmd`, `add_player`/`remove_player`, `kill_player`, `console_fire`,
`set_move_vars`/`set_rules`; never write world state directly), list what it
covers, add a `TEST_CASE` calling `verify_scenario("<name>")`, and give its map
and configuration a name in `kMaps` / `kConfigs` so scripts can use them too.
Either way, keep it at most 15 s (960 ticks) and the whole set (including
`content/`) under 2 MB (checked by a test; 1 MB until the arsenal and Sunder
scenarios of MVP M2 and M3 took the set to about 1.41 MB; compact checkpoints
brought it to 0.97 MB; 1.5 MB until MVP M8, whose signature and minion
scenarios took the set from 1.50 MB to about 1.66 MB), and record it with `replay.py --update --reason`. A
scenario that needs other rules or items than the defaults gives
`Scenario::config` (the Sunder scenarios: `GameMode::Sunder` with short timers
and an item table with the Rift Seed); its settings-drift check compares
against that configuration. `Scenario::spell_defs` replaces the built-in spell
definitions (the arsenal replays `content/defs/items.gdf`).

## Scripted scenarios

`tests/data/replay/<name>.replay.gdf` is a scenario in data: a map and a
configuration by name, the players, inputs at ticks and the coverage it must
keep. The format is documented in `tests/unit/replay/replay_script.h`; an
example:

```text
scenario sunder_drop_pickup
covers   "Sunder (scripted): a purchase sold back, the Rift Seed dropped, picked up and planted"
map      sunder                 // corridor collisions movers spells drift sunder arsenal
config   sunder                 // sunder plant seal flow arsenal (optional)
ticks    560
player carrier covenant         // slot order; none|covenant|wardens [bot]
player mate covenant
player keeper wardens
at 20  keeper action buy ward   // give drop buy sell ready unready [item]
at 56  carrier select objective // one tick: a slot name, next, prev or last
at 72  carrier cmd yaw 180 forward 127           // held until the player's next cmd
at 208 mate cmd toward 0 0 stop 24 forward 127 buttons use
at 300 keeper kill              // and: at <tick> world fire <targetname>
expect event planted == 1       // game or mode events counted over the run
expect at 559 keeper alive == 1 // alive health ward gold kills deaths x y z
```

Every script becomes a scenario of `grim_tests_replay` ("replay: scripted
scenarios"), verified exactly like the programmatic ones (replay, determinism,
live run, coverage, settings drift); its goldens are
`tests/golden/replay/<name>.gdem` / `.checkpoints`. A script that does not
parse fails "replay: scripted scenarios load" with the file and line. Write the
script, run
`GRIM_REPLAY_TRACE=<name> grim_tests_replay -tc="replay: trace*" --no-skip`
to see where the players go, then record it with
`replay.py --update --reason "..."` (only the new scenario is written).
