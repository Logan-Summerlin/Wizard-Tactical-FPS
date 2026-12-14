# Spike B: pmove in the movement lab

| | |
|---|---|
| **Status** | Phase 0/1 (2026-12-14): pmove v1 measured; feel panel pending (needs the Phase 1 playable client) |
| **Gate** | PROJECT_PLAN §19.1 Phase 0: "Spike B: pmove in a box map"; exit criterion "movement feel panel approves Spike B" |
| **Tool** | `movelab` (`tools/movelab/`), headless |
| **Inputs** | [pmove.md](pmove.md) (the implementation), [movement-metrics.md](movement-metrics.md) (paper targets, `tools/design/movement_calc.py`), PROJECT_PLAN §7, §14.1, [open-decisions.md](open-decisions.md) D-6, D-11, D-12, D-13 |

Spike B asks whether our pmove, with the PROJECT_PLAN §7.3 constants and the
D-11/D-12 decisions, produces the movement the paper design promised. This
note compares what `movelab` measures on the compiled lab maps with the
movement-metrics sheet, lists the discrepancies, and says what the feel panel
must judge once the client is playable.

## 1. How to reproduce

```sh
cmake --preset dev -B build/dev && ninja -C build/dev movelab grimc
# maps (once): grimc bridge content/maps/lab_movement.map -o build/bsp/base/maps/lab_movement.gbsp \
#     --textures content/textures --ericw tools/bin/ericw-tools --work build/work
build/dev/bin/movelab build/bsp/base/maps/lab_movement.gbsp --report lab.md     # every scenario
build/dev/bin/movelab build/bsp/base/maps/gb_box.gbsp                           # the box map
build/dev/bin/movelab --builtin --scenario bhop,strafe                          # no map needed
```

`movelab` loads the `.gbsp` with `BspMap`, builds the collision world with
`game::build_world_collision`, and classifies the map from its entity lump
(worldspawn `message` `lab_movement ...` / `gb_box ...`, or a `gap_start`
teleport destination plus a `func_ladder`). Feature positions come from the
layout generators (`tools/content_gen/mapgen/layouts/lab_movement.py`,
`gb_box.py`), mirrored in `tools/movelab/lab_scenarios.h`; **every feature is
verified by a collision probe before use** (a ray down must find the expected
floor height, the ladder volume must have ladder contents, the pool must be
liquid), and a missing feature is reported and makes the exit status 1.
Other maps get the spawn-based scenarios (jump, accel, stop, bhop along the
spawn yaw). `--builtin` runs the same scenarios on a CollisionBuilder replica
of lab_movement; **its report is identical to the compiled map's**, which
validates both the ericw-tools bridge collision and the replica used by the
golden tests. Ledge limits, ramp launch speeds and fall damage are measured in
small built-in worlds (bisection), so they are map independent.

Defaults throughout: Dagger (250 u/s), MoveVars defaults (hash
`0x9f1e3856495e01b1`), ideal strafer = wish direction perpendicular to the
velocity every tick (movement-metrics §4.3), perfect bunny-hop timing (jump
on the first grounded tick).

## 2. Summary against the paper targets

| Metric | movement-metrics / plan | Measured (lab_movement.gbsp) | Verdict |
|---|---|---|---|
| Jump apex, air time | 44.97 on tick 21, lands tick 43 | 45.001 (= 44.97 + 1/32 rest), tick 21, tick 43 | match |
| Crouch-jump apex | 62.97, lands crouched tick 47; late ducks 62.36 / 55.88 | 63.001, tick 47; 62.39 / 55.91 | match |
| Max ledge (jump / crouch-jump) | 44.94 / 62.94; plan §7.7 "about 58" | 44.97 / 62.97 | match (the sheet subtracts the 1/32 standoff from the apex but the player also rests 1/32 up); plan text should say "about 62" (already requested in open-decisions) |
| Lab ledges 32/40/48/56/64 | jump ≤ 40; crouch-jump 45–56; 64 never | 32, 40 jump; 48, 56 crouch-jump only; 64 never | match (§14.1 rules hold) |
| Ground acceleration (Dagger) | 50% t9, 90% t22, 100% t31 | 9 / 22 / 31 | match |
| Release / counter-strafe | 14 / 27; 5 / 8; window 9 | 14 / 27; 5 / 8; 9 | match |
| D-11 slow states (fix B) | 0.08–0.41 s to 90% | identical to table E fix B for all six sampled states | match |
| Strafe-jump landing speed | 318.1 / 295.9 / 280.5 | 318.1 / 295.9 / 280.5 | match |
| Bunny hop, 10 hops, Dagger | 272 (cap 1.15 + D-12), 316 (no penalty), 249 (cap 1.0), 493 (uncapped) | 272.0 / 316.3 / 248.9 / 492.7 | match |
| Fall damage | 0 at 192, 13 at 256, 31 at 320, 59 at 448, 85 at 576, fatal at 704 | 0 / 13.0 / 31.2 / 59.4 / 84.7 / lethal | match |
| Ramp launch (model B) | 15° 720, 20° 560, 30° 416, 40° 366, 45° 360 | 719 / 560 / 415 / 365 / 360 | match (D-13 model B implemented) |
| Stairs | 18 walkable, 20 not | 8, 12, 16, 18 walked; 20 blocked; walking down never leaves the ground | match |
| Standable slopes | ≤ 45.57° walk, steeper slide | 30°, 44° walk; 46°, 50° never standable **but holding forward creeps up** | **discrepancy 3.3** |
| Gaps (Dagger, running) | jump 200, crouch-jump 216, ≥ 220 needs strafe-jumping | plain jump 160 (not 192); strafe-jump 192 (not 224); 224 only in Arena | **discrepancy 3.2** |
| Ladder / ivy | 200 u/s | 200 u/s; 320 tower in 2.3 s from the floor, 256 ivy wall in 2.0 s | match |
| Swimming | (not in the sheet) | 175 u/s (0.7 × 250), sink 60 u/s, pool floor to the rim by water jump in 1.1 s | new |
| Surfing (60°) | "emerges from slope rules" | no friction, never grounded, speed kept exactly (400 / 900 u/s for 3 s) while strafing into the ramp; slides to the floor without input | match, see 3.3 |
| Cost | — | 0.9 µs per tick (lab world, RelWithDebInfo GCC), no heap allocation | — |

The pmove numbers agree with the paper simulation to the printed precision
everywhere the sheet has a number: the integrator, ground check and
algorithms are the same model, and pmove adds real collision (1/32 standoff,
step-slide, edge friction).

## 3. Discrepancies and findings

### 3.1 Ledge heights: the 1/32 standoff (no action)

The sheet's "max ledge = apex − 1/32" double counts: the player also *rests*
1/32 above the floor, so the reachable hull bottom is exactly the apex above
the floor (44.97 / 62.97). The map rules (jump 32/40, crouch-jump 56, ≥ 64
unclimbable) keep margins of 4.97 and 6.97 units. Plan §7.7 "about 58" should
read "about 62 (design ledges at 56)" (already on the list in open-decisions).

### 3.2 Gaps: edge friction moves the take-off point (needs a design decision)

`sv_edgefriction 2` doubles friction as soon as the hull's **leading face**
is over the drop (the probe sits 16 units ahead of the centre). A player who
keeps running until the back of the hull reaches the edge (the sheet's table
J assumption) loses so much speed in those 32 units that the jump gets
**shorter**; the best take-off is the moment the leading face reaches the
edge, which forfeits the 32-unit hull bonus the sheet counts. Measured on the
lab gap course with the Dagger:

* plain running jump: clears 160, falls at 192 (sheet: 200);
* ideal strafe-jump: clears 192, falls at 224 (sheet §4.5: "≥ 220 needs
  strafe-jumping");
* a bunny hop does not help in the default rules: with the D-12 penalty the
  second jump takes off at 250 × 1.15 × 0.806 = 232 u/s, slower than running;
  without the penalty (287.5 u/s) it still clears only 192;
* 224 is cleared only with Arena rules (`sv_bhop_cap 0`), and 256/288 by
  nothing measured here.

So the lab's 224–288 gaps are unclearable in competitive Sunder. Options for
the game designer / level design lead: (a) keep edge friction and change the
map rules to "route gaps ≤ 128 (comfortable), 160 jump, 192 strafe-jump
shortcut, never wider outside Arena"; (b) `sv_edgefriction 1` (no ledge
slowdown; gains back ~30 units); (c) probe from the hull centre instead of
the leading face (a pmove change). Recommendation: (a) now, and let the feel
panel try (b), because edge friction is also what makes players stop at
ledges instead of sliding off them (a 250 u/s slide released 14 units before the
edge stops with the hull centre 3.9 units short of the edge with it and 8.7
units past it without; `edge_friction` golden).

### 3.3 Steep slopes are not hard barriers (needs a decision)

Planes with normal z < 0.7 are never ground, as specified. But in the air the
player still accelerates toward the slope: `AirAccelerate` adds up to the
30 u/s wish cap every tick and the slide converts the part into the slope into
motion up it, which beats gravity's along-slope pull (12.5 sin a per tick)
for slopes below about 67°. Holding forward against the lab's 46° and 50°
ramps climbs about 77 units in 4 s (they never become standable and slide
back down as soon as the key is released); on the 60° surf ramps a player
strafing into the ramp keeps exactly its speed and creeps upward at about
15 u/s. Quake-family movement behaves the same way at its frame rates; it is
what lets surfers hold their line.

Consequences: a steep slope only stops a player who does not push into it.
Level design should block with vertical walls or `clip` brushes where a slope
must be a barrier (§14 already prefers walls). If the panel finds the creep
wrong, a pmove option would be to scale air acceleration toward planes with
`normal.z < standable` (not implemented; would change surfing). Proposed as a
new open decision (D-24, owner gameplay engineer (movement)).

### 3.4 Bunny hopping with the D-12 landing penalty

Matches table G exactly, and shows *how*: with the penalty, every hop after
the first takes off at 234 u/s (cap 1.15 × factor 0.806 × 250), below running
speed; the +9% average comes only from air-strafing gains during each hop.
Without the penalty every take-off is 289 u/s (+27%). Uncapped (Arena) speeds
grow 252, 320, 375, 424 ... 642 u/s over ten hops. This is the D-6/D-12 trade
the panel must judge (§4).

### 3.5 Crouching on the ground takes sv_duck_time

The sheet treats crouch states as instant. In pmove the ground crouch lasts
`sv_duck_time` (0.25 s): the speed scale and the eye height follow
`duck_amount`, and the crouched hull (and smaller hitbox, later) applies at the
end. Table E's crouch timings therefore hold from a completed crouch; a
"crouch while running" reaches the crouch speed about 0.25 s later. Crouching
in the air is instant (crouch-jumps unaffected).

### 3.6 Smaller notes

* Air strafing is not scaled by walk or crouch (pmove.md §4 step 6), so
  crouch-jumps keep full air control; table J's crouch-jump gap (+13–16 u)
  comes from the longer air time only.
* Water is new (not in the sheet): swimming is 0.7 × item speed, deep water
  (waist) cancels fall damage, a water jump needs a ledge whose top is below
  the hull top (lab pool rim: 16 above the surface).
* Falling off the gap course into the 64-deep pit lands without damage;
  `trigger_teleport` is game logic, not pmove.
* gb_box: jump, crouch-jump, accel, stop, ledges 40 (jump) and 56
  (crouch-jump only), the 16 × 16 staircase (walked up in 1.8 s) and 5-hop
  bunny chains (273 / 313 / 253 / 393 u/s averages) all as on the lab map.

## 4. What the feel panel should evaluate

The playable client arrives later in Phase 1; until then these numbers are the
spec the panel's builds must show. Blind A/B sessions against the agreed
reference feel (PROJECT_PLAN §7.8), each item with the cvars to switch:

1. **Ground feel**: acceleration (full speed 0.48 s) and counter-strafe stop
   (accurate after 78 ms): crisp or sluggish? (`sv_accelerate`, `sv_friction`,
   `sv_stopspeed`).
2. **Air control and strafe-jumping**: does a 318 u/s landing after one
   strafe-jump feel earned? (`sv_airaccelerate`, `sv_air_wishcap`).
3. **Bunny hopping (D-6, D-12)**: cap 1.15 + penalty (default), cap 1.0 +
   penalty, cap 1.15 without penalty (`sv_bhop_cap`, `sv_landing_penalty`,
   `sv_landing_slow`, `sv_landing_time`). Does the landing slowdown read as
   "risky, not free" or as a bug?
4. **Crouch**: 0.25 s ground transition and the eye glide; crouch-jump
   timing; duck-spam fatigue (3rd press within 1 s → 0.5 s transitions)
   (`sv_duck_time`, `sv_duck_fatigue_*`).
5. **Ledges and gaps**: edge friction at ledges and gap take-offs (§3.2;
   `sv_edgefriction` 2 vs 1).
6. **Slopes and surf**: 44° walkable vs 46° sliding; the slope creep of §3.3;
   surfing the lab corridor.
7. **Stairs**: step-up smoothing (needs the client camera to use
   `kPmEvStep` / `step_height`) and stairs down without airtime.
8. **Ladders**: forward-climbs-up, looking down past 25° climbs down, jump-off
   push 270 u/s (`sv_ladder_down_pitch`, `sv_ladder_jump_speed`); getting onto
   the tower at the top.
9. **Water**: swim speed 0.7×, sinking, the water jump out of the pool.
10. **Landing and falls**: landing slowdown, fall damage thresholds (free up to
    192 u, 13 HP at 256 u).

Record the panel's verdicts in open-decisions (D-6, D-12, D-13 → decided,
the new D-24), update the defaults, regenerate the goldens with that sign-off
(pmove.md §6) and re-run `movelab`.

## 5. Full report (lab_movement.gbsp)

Generated by `movelab build/bsp/base/maps/lab_movement.gbsp` (identical with
`--builtin`). Tick counts are 1-based from the first input tick.

#### Jump (table B)

| Variant | Apex (hull bottom above floor) | Apex tick | Landed on tick | Sheet |
|---|---:|---:|---:|---|
| standing jump | 45.001 | 21 | 43 | 44.97 (+1/32 rest) on tick 21, lands tick 43 |

#### Crouch-jump (table B)

| Variant | Apex (hull bottom above floor) | Apex tick | Landed on tick | Sheet |
|---|---:|---:|---:|---|
| duck from tick 1 | 63.001 | 21 | 47 | 62.97 (+1/32), lands crouched on 47 |
| duck from tick 8 | 63.001 | 21 | 47 | 62.97 (+1/32), lands crouched on 47 |
| duck from tick 16 | 63.001 | 21 | 47 | 62.97 (+1/32), lands crouched on 47 |
| duck from tick 21 | 63.001 | 21 | 47 | 62.97 (+1/32), lands crouched on 47 |
| duck from tick 24 | 62.394 | 24 | 47 | 62.36 |
| duck from tick 30 | 55.906 | 30 | 47 | 55.88 |

#### Ledges (tables A/B, PROJECT_PLAN 7.7, 14.1)

Highest ledge mounted from standing against it (bisection in a built-in world): **jump 44.969**, **crouch-jump 62.969** (sheet: 44.94 / 62.94 = apex - 1/32; the player itself rests 1/32 above the floor, which gives the 1/32 back).


| Ledge | Jump | Crouch-jump | Map rule (14.1) |
|---:|---|---|---|
| 32 | mounted | mounted | jump |
| 40 | mounted | mounted | jump |
| 48 | no | mounted | crouch-jump only |
| 56 | no | mounted | crouch-jump only |
| 64 | no | no | no climb |

#### Ground acceleration (table D) and slow states (table E, D-11 fix B)

| Item speed | 0->50% | 0->90% | 0->100% | 0->240 u/s |
|---:|---:|---:|---:|---:|
| 250 | 9 (141 ms) | 22 (344 ms) | 31 (484 ms) | 26 (406 ms) |
| 240 | 9 (141 ms) | 22 (344 ms) | 31 (484 ms) | 31 (484 ms) |
| 221 | 9 (141 ms) | 22 (344 ms) | 31 (484 ms) | never |
| 200 | 9 (141 ms) | 23 (359 ms) | 31 (484 ms) | never |
| 140 | 12 (188 ms) | 25 (391 ms) | 34 (531 ms) | never |

Sheet (Dagger 250): 50% on tick 9, 90% on 22, 100% on 31.

| State | Target (u/s) | Seconds to 90% | Sheet fix B |
|---|---:|---:|---:|
| Dagger walk | 130.0 | 0.41 | 0.41 |
| Dagger crouch | 85.0 | 0.28 | 0.28 |
| Void Lance crouch | 68.0 | 0.22 | 0.22 |
| Bulwark walk | 72.8 | 0.23 | 0.23 |
| Dagger walk in Rime | 71.5 | 0.23 | 0.23 |
| Bulwark crouch in Rime | 26.2 | 0.08 | 0.08 |

(Crouch states start already crouched: the ground crouch itself takes sv_duck_time.)

#### Stopping and counter-strafing (table D)

| Item | Release: to accurate | Release: to stop | Counter-strafe: to accurate | Counter-strafe: to zero | Accurate window |
|---:|---:|---:|---:|---:|---:|
| 250 | 14 (219 ms) | 27 (422 ms) | 5 (78 ms) | 8 (125 ms) | 9 (141 ms) |
| 221 | 14 (219 ms) | 26 (406 ms) | 5 (78 ms) | 8 (125 ms) | 9 (141 ms) |
| 200 | 14 (219 ms) | 25 (391 ms) | 5 (78 ms) | 8 (125 ms) | 9 (141 ms) |

Sheet (Dagger): release 14 / 27 ticks, counter-strafe 5 / 8 ticks, window 9 ticks. The strafe runs along the spawn's right axis.

#### Bunny hopping (table G): 10 perfect hops, ideal strafer, Dagger

| Rules | Average (u/s) | Sheet (10 hops) | Take-off speed per hop (after the jump tick) |
|---|---:|---:|---|
| cap 1.15 + landing penalty (default) | 272.0 | 272 | 252 234 234 234 234 234 234 234 234 234 |
| cap 1.15, no penalty | 316.3 | 316 | 252 289 289 289 289 289 289 289 289 289 |
| cap 1.0 + penalty | 248.9 | 249 | 252 204 204 204 204 204 204 204 204 204 |
| uncapped (Arena, sv_bhop_cap 0) | 492.7 | 493 | 252 320 375 424 467 507 544 578 611 642 |

#### Strafe-jumping (table F) and gaps (table J)

| Item | Take-off | Landing speed | Sheet | Air path (u) | Air ticks |
|---:|---:|---:|---:|---:|---:|
| 250 | 250.0 | 318.1 | 318.1 | 192 | 43 |
| 221 | 221.0 | 295.9 | 295.9 | 175 | 43 |
| 200 | 200.0 | 280.5 | 280.5 | 164 | 43 |

Gap course (lane 1), Dagger, take-off when the hull front reaches the edge:

| Gap | Plain jump (250) | Strafe-jump (250) | Strafe-jump from a bunny hop, landing penalty (take-off 232) | Same, sv_landing_penalty 0 (take-off 287.5) | Same, Arena sv_bhop_cap 0 (take-off 318) |
|---:|---|---|---|---|---|
| 96 | clears | clears | clears | clears | clears |
| 128 | clears | clears | clears | clears | clears |
| 160 | clears | clears | clears | clears | clears |
| 192 | falls | clears | falls | clears | clears |
| 224 | falls | falls | falls | falls | clears |
| 256 | falls | falls | falls | falls | falls |
| 288 | falls | falls | falls | falls | falls |

Sheet table J (Dagger): 200 with a jump, 216 crouch-jumping, assuming take-off with the hull's back at the edge and no edge friction.

#### Stairs (sv_stepsize 18)

| Step height | Result | Time to the top |
|---:|---|---:|
| 8 | walked up | 63 (984 ms) |
| 12 | walked up | 63 (984 ms) |
| 16 | walked up | 63 (984 ms) |
| 18 | walked up | 63 (984 ms) |
| 20 | blocked | never |

#### Slopes and ramp launches (table I, D-13 model B)

| Ramp | Normal z | Result holding forward 4 s | Height reached | Released: back on the floor |
|---:|---:|---|---:|---|
| 30 deg | 0.866 | walked onto the platform | 128.0 | stays on top |
| 44 deg | 0.719 | walked onto the platform | 128.0 | stays on top |
| 46 deg | 0.695 | never standing on it | 77.1 | yes |
| 50 deg | 0.643 | never standing on it | 76.7 | yes |

Launch speed (lowest ground speed at which running up the ramp leaves the ground, vz > 180 at the ground check), built-in ramps:

| Slope | Measured (u/s) | Sheet model B | Sheet model A |
|---:|---:|---:|---:|
| 15 deg | 719 | 720 | 695 |
| 20 deg | 560 | 560 | 526 |
| 30 deg | 415 | 416 | 360 |
| 40 deg | 365 | 366 | 280 |
| 45 deg | 360 | 360 | 255 |

#### Surfing (lane 2, 60 degree slopes)

| Entry speed (+X) | Input | After 3 s: speed | Vertical drift over the last second (u/s, + = up) | Ticks grounded | Distance |
|---:|---|---:|---:|---:|---:|
| 400 | none | 0 | +0.0 | 140 | 399 |
| 400 | strafe into the ramp | 400 | +14.5 | 0 | 1200 |
| 900 | none | 0 | +0.0 | 140 | 904 |
| 900 | strafe into the ramp | 900 | +14.5 | 0 | 2700 |

#### Ladder and ivy (lane 5)

| Climbable | Height | Time to stand on top | Climb speed |
|---|---:|---:|---:|
| func_ladder (ladder1) | 320 | 147 (2297 ms) | 200 u/s |
| func_ivy (grass1) | 256 | 127 (1984 ms) | 200 u/s |

Sheet: ladder / ivy climb 200 u/s (5.00 s per 1000 u).

#### Water (lane 5 pool, 128 deep)

| Metric | Value | Rule |
|---|---:|---|
| Swim speed underwater (Dagger) | 175.0 u/s | item speed x sv_water_speed_scale 0.7 |
| Idle sink speed | 60.0 u/s | sv_water_sink_speed 60 |
| Pool floor -> water jump -> standing on the rim | 69 (1078 ms) | sv_water_jump_speed 350 |

#### Fall damage (table H)

| Drop (u) | Impact (u/s) | Damage (HP) | Sheet (64 Hz) |
|---:|---:|---:|---:|
| 64 | 318.8 | 0.0 | 0 |
| 192 | 556.2 | 0.0 | 0 |
| 256 | 637.5 | 13.0 | 13 |
| 320 | 718.8 | 31.2 | 31 |
| 448 | 843.8 | 59.4 | 59 |
| 576 | 956.2 | 84.7 | 85 |
| 704 | 1056.2 | 100.0 (lethal) | 100 (fatal) |
