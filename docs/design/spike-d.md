# Spike D: data-driven spells (Fireball and Stormcaller)

*Phase 0 gate (PROJECT_PLAN 19.1, ADR-0010): Fireball and a lightning bolt
built from GDF definitions in the gray-box map.* Architecture and API:
[spells.md](spells.md).

## 1. What was built

* Both spells come from `content/defs/items.gdf` through the VFS (23 items
  with cast blocks, 3 drift patterns, **0 warnings**); nothing about them is
  hard-coded. The same loader reads every other v1 item (cones, bursts,
  per-charge resources, melee) and warns on unknown keys.
* **Stormcaller** (hitscan): 36 damage, falloff 0.98 per 500 u, head x4,
  ward penetration 77.5 %, wall penetration 2, spread by movement state
  (stand 0.30 / crouch 0.20 / walk 1.10 / run 6.0 / air 14.0 degrees),
  perfect first cast after 0.4 s idle, the `drift/storm_arc_v1` Arcane Drift
  pattern, Shock aim punch, water electrification, 30 / 90 charges with a
  2.5 s recharge, 0.100 s refire in sub-ticks, lag-compensated.
* **Fireball** (projectile): 1650 u/s linear trajectory replicated as
  `EntityState::pos`, radius 8, 65 direct (no hit groups) + splash 55 over
  160 u with linear falloff and line of sight, 70 % ward penetration, Burn
  (4 dps, 3 s) on direct hits, breaks wood, self-damage x0.45 and
  self-knockback 400 u/s (Fireball jumping), 4 / 12 charges, 2.8 s
  recharge, 1.0 s refire. Alt cast: the Greater Fireball (hold 1.2 s,
  release, 2 charges, telegraph bit).
* 16 oriented hit boxes per character from the blockout model (or the
  identical built-in table), three poses, one second of lag compensation
  history with rewind/restore.
* `content/maps/spike_d.map`: the range (shooter at (-1536, 0), 15 training
  dummies at 250 / 500 / 1000 / 2000 / 3000 u x no ward / ward / ward + hood,
  each on its own bearing). It compiles with the grimc bridge in 0.5 s
  (`--fast`, 810 faces, 6 brushes).

## 2. Acceptance run

The harness `spike_d_range` (`game/server/sv_spell_range.cpp`) adds a
scripted shooter, taps the Stormcaller at the centre of the head, chest,
pelvis (stomach) and left thigh box of every dummy until it dies (0.45 s
between taps: first-cast accuracy, no drift), sprays the nearest unwarded
dummy with automatic fire and drift compensation, fires Fireballs at every
dummy and one at the floor in front of the nearest, then measures Fireball
jumps. Each row is compared with the float model of
[ttk-tables.md](ttk-tables.md) (falloff applied at the measured distance).

```
spellstrike_ds -basedir build/<you>/base -userdir build/<you>/user -content content -fast \
    +map spike_d +spike_d_range +quit
```

Result on `spike_d.gbsp` with the compiled `blockout.gmdl` hit boxes and
`defs/items.gdf` through the VFS (GCC and Clang identical, 10 835 ticks):
**77 trials, 0 mismatches.** The same run on `ashford_gb` (its 3 dummies at
about 500 u) also has 0 mismatches. `tests/unit/spells/acceptance_test.cpp`
runs it on an in-memory copy of the range on every build (built-in hit boxes
and definitions).

### 2.1 Stormcaller: bolts to kill (first-hit damage to health)

| Distance | Ward | Head | Chest | Stomach | Legs | ttk-tables.md (chest / stomach / head) |
|---:|---|---|---|---|---|---|
| 244 u | none | 1 (142.58) | 3 (35.65) | 3 (44.56) | 4 (26.73) | 3 / 3 / kills |
| 244 u | ward | 1 (142.58) | 4 (27.63) | 3 (34.53) | 5 (20.72) | 4 / 3 / kills |
| 244 u | ward + hood | 1 (110.50) | 4 (27.63) | 3 (34.53) | 5 (20.72) | 4 / 3 / kills through a hood |
| 493 u | none | 1 (141.15) | 3 (35.29) | 3 (44.11) | 4 (26.47) | 3 / 3 / kills |
| 493 u | ward | 1 | 4 (27.35) | 3 (34.18) | 5 (20.51) | 4 / 3 |
| 493 u | ward + hood | 1 (109.39) | 4 | 3 | 5 | 4 / 3 / kills |
| 993 u | none | 1 (138.33) | 3 (34.58) | 3 (43.23) | 4 (25.94) | 3 / 3 |
| 993 u | ward | 1 | 4 (26.80) | 3 (33.50) | 5 (20.10) | 4 / 3 |
| 993 u | ward + hood | 1 (107.20) | 4 | 3 | 5 | 4 / 3 / kills |
| 1993 u | none | 1 (132.85) | **4** (33.21) | 3 (41.52) | 5 (24.91) | 4 (breakpoint 1905 u) / 3 |
| 1993 u | ward | 1 | 4 (25.74) | **4** (32.17) | 6 (19.31) | 4 / 4 |
| 1993 u | ward + hood | 1 (102.96) | 4 | 4 | 6 | 4 / 4 / kills (to 2716 u) |
| 2993 u | none | 1 (127.59) | 4 (31.90) | 3 (39.87) | 5 (23.92) | 4 / 3 |
| 2993 u | ward | 1 | **5** (24.72) | 4 (30.90) | 6 (18.54) | 5 (breakpoint 2716 u) / 4 |
| 2993 u | ward + hood | **2** (98.88) | 5 | 4 | 6 | hooded one-shot ends at 2716 u |

Per-hit numbers match ttk-tables.md section 2 and 6.1 exactly (for example
36 x 0.98^(244/500) = 35.65; warded chest 27.63 to health and 3.98 to the
ward). TTK at the bolt rate: 3 bolts = 0.200 s, 4 = 0.300 s, 5 = 0.400 s.
**Spray test** (automatic fire, perfect recoil control, 244 u, unwarded
chest): 3 bolts, **0.200 s** from the first to the killing bolt, measured on
the sub-tick cast times (the 64 Hz tick alone would give 0.1875 s).

### 2.2 Fireball

| Distance | Ward | Casts to kill | First impact to health (direct + splash) | Model |
|---:|---|---:|---:|---|
| 229 / 478 / 978 / 1978 / 2980 u | none | 1 | 119.98 / 118.70 / 118.09 / 118.19 / 119.43 | 1 (ttk-tables 9: 120, dead) |
| same | ward | 2 | 83.65 / 82.89 / 82.63 / 82.88 / 83.61 | 2 (84 to health, 16 HP left) |
| same | ward + hood | 2 | 83.35 / 82.75 / 82.66 / 83.12 / 83.96 | 2 |
| splash only, 64 u in front of the nearest dummy (ward) | ward | - | 22.86 | 22.86 (linear falloff from the centre to the hull) |

The splash is measured to the target's hull (GameWorld::apply_radius_damage),
so a fireball that touches a hand or the head box outside the hull loses up
to 2 % of the splash; the harness compares against the falloff at the
measured explosion centre.

### 2.3 Fireball jumping (PROJECT_PLAN 7.7)

| Move | Height gained (feet) | Self damage |
|---|---:|---:|
| plain jump | 45.0 u | - |
| fireball at the feet, standing | +99.9 u | 24.75 HP |
| jump + fireball in the same command, looking straight down | **+253.0 u** | **24.18 HP** splash (+12.35 HP fall damage landing back on the same floor) |

24.75 HP point blank is the plan's "about 25 HP" (55 x 0.45). The combined
jump reaches 253 u, 5.6 times a normal jump, enough for any ledge in the
gray-box maps. Landing back on the starting floor arrives at about 636 u/s,
above `sv_fall_safe` 580, so the round trip costs another 12 HP: fireball
jumps onto ledges higher than about 43 u avoid it. **Design question:**
either accept it (the jump costs about 37 HP when it does not reach a ledge)
or raise `sv_fall_safe` / lower `self_knockback`; tracked for the movement
feel panel.

## 3. What a client must draw

All effects come from replicated state and events (`effect_events.h`):

| Moment | Data | Effect / sound names (fx.gdf, sounds.gdf) |
|---|---|---|
| Stormcaller cast | `Spell/Cast` (eye, aim, dlight 0.55 0.65 1.0 r 180 0.06 s), `Fx` cast flare, `Sound` near + far layer | `storm_cast`; `spells/storm_cast`, `spells/storm_cast_far` |
| Bolt tracer | `Spell/Tracer`: start = eye (draw from the staff tip in first person), end point, 12 segments, noise 6 | `storm_bolt` |
| Bolt impact | `Impact` (point, normal, surface, hit group, damage), `Fx` decal | `bolt_impact`, `scorch` |
| Fireball cast | `Spell/Cast` (dlight 1.0 0.55 0.2 r 220), `Fx`, `Sound`, `Spell/Projectile` (predict_id) | `fire_cast`; `spells/fireball_cast` |
| Fireball flight | Projectile entity: trajectory, `anim_seq` flight fx, `anim_cycle` trail fx, `loop_sound`, entity event Spell parm = spell id; dlight from the item definition (r 220 while alive) | `fireball`, `ember`; `spells/fireball_loop` |
| Fireball impact | `Spell/Explosion` (centre, normal, splash radius 160, dlight), `Fx` impact + decal, `Sound` | `explosion_fire`, `scorch`; `spells/fireball_explode` |
| Greater Fireball charge | `Spell/ChargeStart`, `kEfSpellCharging` on the caster (telegraph glow for everyone) | (fx to be authored) |
| Hits | `DamageTaken` (group, headshot, ward hit/broke, killed), `Spell/Status` (Shock 0.1 s, Burn 3 s) | `ui/hitmarker`, `ui/headshot`, `ui/ward_break`, `ui/kill_confirm` |
| Resources | `Spell/DryFire`, `RechargeStart/Done`, `kEfSpellRecharging` | `spells/dryfire` |

Prediction (PROJECT_PLAN 8.5): the client runs `spell_step()` with the
replicated `PlayerSpellState`, spends the charge, plays the cast and spawns a
local projectile with the same `projectile_trajectory()`; the server's
projectile carries the same `predict_id = (command_number << 5) | slot`.
Spread needs the match seed (`spell_rng(seed, slot, command_number)`), which
the netcode decides how to reveal (PROJECT_PLAN 10.5).

## 4. Performance

* 10 human players casting continuously (5 Stormcallers spraying with lag
  compensation, 5 Fireballs) on the range: **0.05 ms per tick** (GCC -O2,
  development container), far inside the 2 ms budget.
* The acceptance harness simulates 10 835 ticks in 77 ms wall time
  including logging.
* No heap allocation per tick (`world_test.cpp`); `SpellWorld` is one
  560 KB allocation per map (definitions 100 KB, lag history 172 KB, scratch
  hit boxes 2 x 120 KB, burns 40 KB).

## 5. Verification

`grim_tests_spells` (31 cases) on GCC and Clang, ASan + UBSan, MinGW syntax
check of every runtime file: definitions (content and built-in equal,
malformed input, fuzzing), the cast step (charges/refire/recharge, switch,
deploy, semi-auto, bursts, charge-up, spread cone statistics per movement
state, first cast, drift, prediction equivalence), traces (penetration
table, projectile boxes, hit box posing), lag compensation (ring,
interpolation, clamping, rewind/restore, a strafing dummy hit 8 ticks in the
past), the world (fireball path on the trajectory and impact point, splash
falloff/line of sight/ward/self damage, burn, hit groups, demos replay
deterministically, no per-tick allocation, a cross-compiler golden state
hash) and the acceptance run above.

## 6. Open items

* Latency catch-up for slow projectiles and fast-projectile rewinds need the
  netcode's RTT (Spike C).
* The fall damage after a fireball jump (2.3) needs a design decision.
* Beam, thrown, field, summon and zoom primitives are parsed only.
