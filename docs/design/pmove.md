# pmove v1: player movement

| | |
|---|---|
| **Status** | Phase 1 (2026-12-14): pmove v1, golden tests, Spike B movement lab |
| **Code** | `game/shared/usercmd.h`, `move_vars.h`, `pmove.h`, `pmove.cpp` (tick), `pmove_move.cpp` (7.5 algorithms), `pmove_world.cpp` (CollisionPmoveWorld), `world_collision.h`; `game/server/sv_movevars.h`; `tools/movelab/` |
| **Tests** | `tests/unit/pmove/` (`grim_tests_pmove`), goldens in `tests/golden/pmove/` |
| **Inputs** | [PROJECT_PLAN §7](../PROJECT_PLAN.md#7-movement-system), §5.4, §8.3, §8.5, §9.6; [movement-metrics.md](movement-metrics.md) (acceptance targets); [open-decisions.md](open-decisions.md) D-11, D-12, D-13; [collision.md](collision.md) (trace semantics) |
| **Measurements** | [spike-b.md](spike-b.md) |

pmove is the deterministic player movement shared by the server and the
predicting client. One `pmove_run()` call advances one player by exactly one
64 Hz tick. It is written from the plan's description of Quake-family movement
(PROJECT_PLAN §7.5, §22): no code was taken from any other engine.

## 1. API

### 1.1 UserCmd (`game/shared/usercmd.h`, PROJECT_PLAN §8.3)

```cpp
struct UserCmd {              // 20 bytes, no padding, trivially copyable
    u32 command_number;       // +1 per command
    u32 tick;                 // client's estimate of the server tick
    u16 pitch, yaw;           // 16-bit angles (360/65536 deg); pitch is two's complement
    i8  forward, side, up;    // -127..127; side > 0 = RIGHT, up > 0 = swim up
    u8  fire_fraction;        // sub-tick moment of the cast press, 0..255
    u16 buttons;              // UserCmdButton bits
    u8  item_select;          // slot change request, 0 = none
    u8  interp_ticks;         // client interpolation delay (server validates)
};
```

| Bit | Button | Bind | pmove use |
|---:|---|---|---|
| 0 | `kButtonCast` | +attack | — |
| 1 | `kButtonAlt` | +attack2 | — |
| 2 | `kButtonJump` | +jump | jump, swim up, ladder jump-off, water jump |
| 3 | `kButtonDuck` | +duck | crouch, swim down |
| 4 | `kButtonWalk` | +walk | ground speed × `sv_walk_scale`, silent footsteps |
| 5 | `kButtonUse` | +use | — |
| 6 | `kButtonRecharge` | +reload | — |
| 7 | `kButtonInspect` | inspect | — |
| 8 | `kButtonDrop` | drop | — |
| 9 | `kButtonScore` | +showscores | — |
| 10 | `kButtonSpell` | signature/utility quick-cast | — |
| 11–15 | reserved | | cleared by `usercmd_sanitize` |

Helpers: `usercmd_set_angles(cmd, Angles)` (pitch clamped to ±89 then
quantised with `grim::angle_to_u16`), `usercmd_pitch/yaw/angles(cmd)` (the
**dequantised** angles; pmove only ever reads these, so client and server
agree bit for bit), `usercmd_button`, `usercmd_sanitize` (network input:
axes −128 → −127, reserved bits cleared, pitch clamped to ±`kMaxPitchSteps`
= 16202 steps ≈ 89.003°; idempotent), `usercmd_equal` / `==`, `usercmd_hash`
(xxHash64 of a fixed little-endian serialisation).

### 1.2 MoveVars (`game/shared/move_vars.h`)

Plain struct of 43 four-byte fields (f32, or u32 for switches and counts), one
per tunable, with the defaults of §3 below. The field list is the X-macro
`GAME_MOVE_VARS(X)` (type, field, default, default text, cvar, min, max, help),
from which the struct, `move_var_infos()` (name/cvar/range/offset table),
`move_var_get/set(vars, index, f32)`, `move_vars_hash()` (xxHash64 of
`kMoveVarsVersion` and every field's bits, little-endian), `move_vars_sanitize()`
(non-finite → default, clamp to [min, max], switches to 0/1,
`fall_fatal > fall_safe`) and `move_vars_equal()` are generated. Add a field
only at the end of a group and bump `kMoveVarsVersion`.

### 1.3 Server cvars (`game/server/sv_movevars.h`)

One `grim::Cvar` per field, flags `CVAR_REPLICATED | CVAR_SERVER`, generated
from the same X-macro (so names, defaults and ranges cannot drift):

```cpp
game::MoveVars vars = game::sv_move_vars();   // cvars -> MoveVars, sanitised (43 atomic loads)
grim::Cvar* c = game::sv_movevar_cvar(i);     // i < kMoveVarCount, move_var_infos() order
u32 n = game::sv_movevars_modified_count();   // changes when any movement cvar changes
game::sv_movevars_reset();                    // back to the defaults
```

The server builds `MoveVars` each tick (or when `sv_movevars_modified_count()`
changes) and replicates the `sv_*` values; the client builds the identical
struct from the replicated cvars. `game/shared` never reads cvars.

### 1.4 pmove (`game/shared/pmove.h`)

```cpp
game::CollisionPmoveWorld world(&collision_world);   // PmoveWorld over a CollisionWorld
world.set_boxes(other_player_boxes);                 // optional, Span<const PmoveBox>, borrowed
game::PmoveState st = game::pmove_spawn_state(spawn_origin);
game::pmove_drop_to_floor(st, vars, world);          // spawns are 4 units above the floor
game::PmoveInput in;  in.cmd = &cmd;  in.max_speed = item_move_speed;  in.speed_scale = status_scale;
game::PmoveEvents ev;
game::pmove_run(st, in, vars, world, &ev);           // one tick
```

| Type | Contents |
|---|---|
| `PmoveState` | 120-byte POD, 4-byte fields only: `origin` (hull centre), `velocity`, `ground_normal`, `water_jump_velocity`, `view_offset` (smoothed eye height above the origin), `duck_amount` (0..1), `duck_fatigue_timer`, `duck_press_age[2]`, `landing_timer`, `tag_timer`, `water_jump_timer`, `ladder_cooldown`, `fall_speed`, `step_distance`, `ground_model` (−1 none, 0 world, N `*N`, ≤ −2 PmoveBox −2−i), `ground_brush`, `ground_contents`, `flags` (`PmoveFlags`), `water_level` 0–3, `water_contents`, `air_ticks`. Everything that must be predicted; the netcode snapshots, restores and compares it byte for byte (`pmove_state_equal`, `pmove_state_hash`). |
| `PmoveFlags` | `kPmOnGround`, `kPmDucked` (crouched hull), `kPmDuckHeld`, `kPmJumpHeld` (previous tick's buttons, for press detection), `kPmOnLadder`, `kPmWaterJump`, `kPmStuck` |
| `PmoveInput` | `const UserCmd* cmd` (null = no input), `f32 max_speed` (held item's `move_speed` from items.gdf), `f32 speed_scale` (status effects: Rime 0.55, Chill, ...), `bool no_jump` (the Grounded status, arsenal-v2 2.8: the jump button reads as up; the server and the client's prediction both set it from the replicated status) |
| `PmoveWorld` | abstract: `trace(start, end, mins, maxs, mask)`, `point_contents(p)`, `box_contents(abs_mins, abs_maxs)`, `surface_at(ground_trace)` (footstep surface hint, default 0). Virtual calls, no RTTI. Implementations must be deterministic and allocation-free. |
| `CollisionPmoveWorld` | the ready implementation: `CollisionWorld` + borrowed `PmoveBox` list (`trace_box_vs_aabb` per box; earliest hit wins, ties to the world, then the lowest box; a box hit reports `model = −2 − index`), `set_skip_model(i)` (e.g. the mover being ridden), `set_brush_surfaces(Span<const u8>)` (surface id per brush for `surface_at`) |
| `PmoveEvents` | `flags` (`PmoveEventFlags`: jumped, landed, fall damage, footstep, enter/leave water, head under/out, ladder on/off/jump, water jump, duck, unduck, stuck, unstuck, step, duck fatigue), `land_speed`, `fall_damage` (HP), `fall_lethal`, `footstep_audible`, `footstep_surface`, `ground_contents/model/brush`, `water_contents`, `step_height` (vertical change from stair steps this tick, for camera smoothing), `unstuck_offset` |

Helpers: `pmove_on_ground`, `pmove_ducked`, `pmove_hull_mins/maxs`,
`pmove_feet_z`, `pmove_eye_position` (smoothed camera eye),
`pmove_hull_eye_offset` (unsmoothed hull eye: 28 / 12; casts leave from the
smoothed eye, `spell_eye`),
`pmove_landing_factor`, `pmove_tag_factor`, `pmove_apply_tag` (call from the
damage code), `pmove_fall_damage(speed, vars, &lethal)`,
`pmove_effective_speed`. The §7.5 algorithms are public for other movers and
tests: `pmove_accelerate` (with the D-11 rate floor), `pmove_air_accelerate`,
`pmove_friction`, `pmove_clip_velocity`, `pmove_slide_move` (FlyMove).

### 1.5 World collision glue (`game/shared/world_collision.h`)

`collision_data_from_bsp(const BspMap&)` returns the `CollisionData` spans of
the map's Planes/Brushes/BrushSides/Models lumps;
`build_world_collision(map, world, tag = MemTag::Map)` builds the
`CollisionWorld` (error `InvalidArgument` if the map is not loaded). This is
the only place where engine/bsp meets engine/collision.

## 2. Conventions

* Units, axes and angles follow [architecture.md §5](architecture.md#5-coordinate-system-and-units):
  1 unit = 1 inch, +X forward, +Y left, +Z up; yaw counter-clockwise from +X;
  **positive pitch looks down**, clamped to ±89.
* **`origin` is the centre of the hull.**

  | | mins | maxs | eye above origin | eye above feet |
  |---|---|---|---:|---:|
  | standing | (−16, −16, −36) | (16, 16, 36) | 28 | 64 |
  | crouched | (−16, −16, −18) | (16, 16, 18) | 12 | 30 |

* A player resting on a floor has its hull bottom **1/32 above it**
  (`kDistEpsilon`, the trace standoff): standing on z = 0 means
  `origin.z = 36.03125`. All "apex above the floor" numbers include it.
* Map spawn points are placed 40 above the floor (hull half height 36 + 4,
  `tools/content_gen/mapgen` `SPAWN_Z`): `pmove_spawn_state(origin)` then
  `pmove_drop_to_floor()` (traces down up to 64 units) puts the player on the
  floor; without the drop the player falls 4 units on the first ticks.
* **Crouching on the ground** keeps the feet planted: `duck_amount` ramps
  0 → 1 over `sv_duck_time` (16 ticks) and, when it reaches 1, the hull
  switches to crouched and the origin moves down 18. **Crouching in the air**
  switches the hull at once, symmetric about the origin: the hull bottom
  rises 18 (legs up; PROJECT_PLAN §7.4 step 2). This is what makes the
  crouch-jump apex 63 regardless of when the duck is pressed before the apex.
* **Standing up** needs room: on the ground the hull grows upward (origin +18,
  position test of the standing hull), in the air symmetrically (bottom drops
  18). Without room the player stays crouched (under a ceiling, or in the air
  with a floor right below the raised legs) and retries every tick. On the
  ground the hull switches as soon as there is room, then `duck_amount` ramps
  back to 0 for the view and animation.
* **Eye smoothing.** `view_offset` is moved toward its target at
  34 / `sv_duck_time` u/s (34 = 64 − 30, the eye travel of a full ground
  crouch). Target: 12 with the crouched hull; 28 − 34 × `duck_amount` with the
  standing hull. Every hull switch adjusts `view_offset` by the origin shift,
  so the eye never jumps (a ground crouch lowers the eye linearly from 64 to
  30 above the feet over 16 ticks; an air crouch lowers it 16 units over 7.5
  ticks). Hitboxes/animation should follow `duck_amount` and the hull.
  Stair steps move the origin up to 18 in a tick; `kPmEvStep` with
  `step_height` lets the client camera smooth them.

## 3. Movement variables (every cvar)

All are `REPLICATED | SERVER` cvars registered by `game/server/sv_movevars.cpp`.
Generated from `GAME_MOVE_VARS`; the range is what `move_vars_sanitize` and the
cvar clamp enforce.

| Cvar | MoveVars field | Default | Range | Meaning |
|---|---|---:|---|---|
| `sv_gravity` | `gravity` (f32) | 800 | 0 .. 10000 | Gravity (u/s²) |
| `sv_maxspeed` | `maxspeed` (f32) | 320 | 0 .. 2000 | Hard cap on any wish speed (u/s); real speed comes from the held item |
| `sv_accelerate` | `accelerate` (f32) | 5.5 | 0 .. 100 | Ground acceleration |
| `sv_airaccelerate` | `airaccelerate` (f32) | 12 | 0 .. 1000 | Air acceleration |
| `sv_air_wishcap` | `air_wishcap` (f32) | 30 | 0 .. 2000 | Air wish-speed clamp (target only; the rate uses the full wish speed) |
| `sv_friction` | `friction` (f32) | 5 | 0 .. 100 | Ground friction |
| `sv_stopspeed` | `stopspeed` (f32) | 80 | 0 .. 1000 | Minimum control speed of ground friction (u/s) |
| `sv_stepsize` | `stepsize` (f32) | 18 | 0 .. 64 | Highest step walked up, and snapped down (u) |
| `sv_jump_impulse` | `jump_impulse` (f32) | 268.3 | 0 .. 2000 | Vertical speed set by a jump (u/s) |
| `sv_walk_scale` | `walk_scale` (f32) | 0.52 | 0 .. 1 | Ground wish speed multiplier while walking |
| `sv_duck_scale` | `duck_scale` (f32) | 0.34 | 0 .. 1 | Ground wish speed multiplier fully crouched |
| `sv_duck_time` | `duck_time` (f32) | 0.25 | 0.001 .. 5 | Ground crouch/stand transition time (s) |
| `sv_bhop_cap` | `bhop_cap` (f32) | 1.20 | 0 .. 100 | Jump horizontal speed cap as a multiple of item speed (0 = uncapped) |
| `sv_landing_penalty` | `landing_penalty` (u32) | 1 | 0 .. 1 | Landing stamina slowdown (D-12) on/off |
| `sv_autobunnyhop` | `autobunnyhop` (u32) | 0 | 0 .. 1 | Holding jump re-jumps on landing |
| `sv_edgefriction` | `edgefriction` (f32) | 2 | 0 .. 100 | Friction multiplier near ledges |
| `sv_fall_safe` | `fall_safe` (f32) | 580 | 0 .. 100000 | Impact speed with no fall damage (u/s) |
| `sv_fall_fatal` | `fall_fatal` (f32) | 1024 | 1 .. 100000 | Impact speed that is lethal (u/s) |
| `sv_tagging` | `tagging` (f32) | 0.55 | 0 .. 1 | Speed multiplier right after being hit |
| `sv_tagging_time` | `tagging_time` (f32) | 0.4 | 0 .. 10 | Recovery time of tagging (s) |
| `sv_accelerate_min_speed` | `accelerate_min_speed` (f32) | 120 | 0 .. 2000 | D-11: floor of the ground acceleration rate (u/s) |
| `sv_landing_time` | `landing_time` (f32) | 0.5 | 0 .. 10 | D-12: landing penalty duration (s) |
| `sv_landing_slow` | `landing_slow` (f32) | 0.8 | 0 .. 1 | D-12: speed factor right after landing |
| `sv_landing_min_air_ticks` | `landing_min_air_ticks` (u32) | 4 | 0 .. 10000 | D-12: airborne ticks before a landing is penalised |
| `sv_standable_normal` | `standable_normal` (f32) | 0.7 | 0 .. 1 | Floors need a normal z of at least this |
| `sv_ground_max_vz` | `ground_max_vz` (f32) | 180 | 0 .. 10000 | Upward speed above which the player is airborne (u/s) |
| `sv_maxvelocity` | `maxvelocity` (f32) | 3500 | 1 .. 100000 | Per-axis velocity clamp (u/s) |
| `sv_duck_fatigue_window` | `duck_fatigue_window` (f32) | 1 | 0 .. 10 | A 3rd duck press within this many seconds of the 1st fatigues |
| `sv_duck_fatigue_time` | `duck_fatigue_time` (f32) | 1 | 0 .. 10 | Duration of duck fatigue (s) |
| `sv_duck_fatigue_slow` | `duck_fatigue_slow` (f32) | 2 | 1 .. 10 | Crouch transition time multiplier while fatigued |
| `sv_ladder_speed` | `ladder_speed` (f32) | 200 | 0 .. 2000 | Ladder climb and strafe speed (u/s) |
| `sv_ladder_down_pitch` | `ladder_down_pitch` (f32) | 25 | −89 .. 89 | Looking down more than this (deg) makes forward climb down |
| `sv_ladder_jump_speed` | `ladder_jump_speed` (f32) | 270 | 0 .. 2000 | Horizontal push of a jump off a ladder (u/s) |
| `sv_ladder_cooldown` | `ladder_cooldown` (f32) | 0.25 | 0 .. 5 | No ladder re-attach for this long after a jump-off (s) |
| `sv_water_speed_scale` | `water_speed_scale` (f32) | 0.7 | 0 .. 1 | Swim speed as a multiple of item speed |
| `sv_water_accelerate` | `water_accelerate` (f32) | 10 | 0 .. 100 | Acceleration while swimming |
| `sv_water_friction` | `water_friction` (f32) | 1 | 0 .. 100 | Water friction per second, times the water level (2 or 3) |
| `sv_water_sink_speed` | `water_sink_speed` (f32) | 60 | 0 .. 1000 | Idle drift down in water without input (u/s) |
| `sv_water_jump_speed` | `water_jump_speed` (f32) | 350 | 0 .. 2000 | Vertical speed of a jump out of water onto a ledge (u/s) |
| `sv_water_jump_push` | `water_jump_push` (f32) | 50 | 0 .. 1000 | Horizontal push toward the ledge during a water jump (u/s) |
| `sv_water_jump_time` | `water_jump_time` (f32) | 1 | 0 .. 10 | Longest water jump state (s) |
| `sv_fall_damage_scale` | `fall_damage_scale` (f32) | 100 | 0 .. 10000 | Fall damage (HP) at sv_fall_fatal |
| `sv_footstep_distance` | `footstep_distance` (f32) | 80 | 1 .. 10000 | Ground travel per footstep event (u) |

Fixed constants (`pmove.h`): hull and eye sizes (§2), `kGroundTraceDistance`
2, `kPmoveMaxBumps` 4, `kPmoveMaxClipPlanes` 5, `kPmoveOverclip` 1.001,
`kEdgeProbeAhead` 16, `kEdgeProbeExtraDepth` 16, `kWaterJumpProbeAhead` 8,
`kFootstepSilentTolerance` 2 u/s, `kStopEpsilon` 0.1 u/s.

## 4. One tick (PROJECT_PLAN §7.4 order)

`dt = kTickSecondsF = 1/64`. `pmove_run` clears the events, then:

0. **Housekeeping.** Timers count down (`landing`, `tag`, `duck_fatigue`,
   `ladder_cooldown`, `water_jump`; `duck_press_age[]` count up to 1000 s); an
   expired water jump ends; velocity components are clamped to
   ±`sv_maxvelocity` (non-finite → 0); the command is read (axes / 127,
   −128 → −127; pitch clamped to ±89; `flat_forward/right` from the yaw only,
   `view_forward` with the pitch, via `grim::angle_vectors` = deterministic
   trig); effective speed = clamp(`max_speed` × `speed_scale` × tag factor, 0,
   `sv_maxspeed`). A non-finite origin (corrupt snapshot) sets `kPmStuck`
   and returns. **Stuck check:** a position test of the current hull; if it
   overlaps solid, nudges are tried at distances 1/8, 1/4, 1/2, 1, 2, 4, 8,
   16, 24, 32 in 26 fixed directions each (up first, then ±X, ±Y, down, the
   horizontal diagonals, the upper and lower 3D diagonals); the first free
   position wins (`kPmEvUnstuck`, `unstuck_offset`). If none is free the
   velocity is zeroed, `kPmStuck` set (`kPmEvStuck` once) and the tick ends.
1. **Categorize** (also step 9). Water level from point contents
   (`kMaskLiquid`): 1 = feet (hull bottom + 1), 2 = waist (the origin), 3 =
   eyes (origin + hull eye offset); `water_contents` = the liquid bits of the
   deepest wet sample. Ground: if `vz ≤ sv_ground_max_vz` and not rising in
   water (level ≥ 2 or water-jumping with `vz > 0`), trace the hull 2 units
   down; grounded when it hits a plane with `normal.z ≥ sv_standable_normal`
   (and not all-solid). Grounded: snap to the trace end (rest 1/32 above the
   floor), record `ground_normal/model/brush/contents`, **set `vz = 0`**
   (model B, below). Airborne → grounded is a **landing** (see step 9).
2. **Duck** (§2). A duck *press* is the button going down. **Duck fatigue:**
   if the press before the previous one is at most `sv_duck_fatigue_window`
   (1 s) old — i.e. this is the 3rd press within 1 s — the player is fatigued
   for `sv_duck_fatigue_time` (1 s, refreshed by every further qualifying
   press, `kPmEvDuckFatigue`); while fatigued the ground transition and the
   eye smoothing take `sv_duck_time × sv_duck_fatigue_slow` (0.5 s). Ground
   transition progress `duck_amount += dt / (duck_time × slow)`.
3. **Ladders.** On a ladder when `ladder_cooldown` is 0, not water-jumping,
   and the hull overlaps or touches a brush with `kContentsLadder`
   (`box_contents`; `func_ladder` / `func_ivy` volumes). `kPmEvLadderOn/Off`
   on changes.
4. **Jump** (ground only; ladder and water jumps below). Requires: jump held
   (never while `PmoveInput::no_jump`: the button counts as up, so a press
   when Grounded ends is a new press),
   grounded, water level < 2, not on a ladder, newly pressed (jump not held
   last tick) unless `sv_autobunnyhop`, and not crouched under a ceiling (if
   crouched, the standing hull must fit at origin + 18). Then the **bunny-hop
   cap**: if `sv_bhop_cap > 0`, horizontal speed is limited to
   effective speed × `sv_bhop_cap` × landing factor; `vz = sv_jump_impulse`
   (set, not added); ground cleared; `kPmEvJumped`. The tick continues as an
   air move, so **friction is skipped on the jump tick**.
5. **Friction** (grounded only; skipped on the jump tick): §7.5 `Friction`
   with `control = max(speed, sv_stopspeed)`, times `sv_edgefriction` when
   **near an edge**: a ray from the hull bottom, 16 units ahead of the centre
   in the horizontal velocity direction (the hull's leading face), traced down
   `sv_stepsize` + 16 = 34 units, finds nothing (and does not start in
   solid). Speeds below 0.1 u/s become exactly 0 (the 7.5 code would leave a
   perpetual creep).
6. **Wish velocity.** `wish = flat_forward × fmove + flat_right × smove`
   (pitch ignored), `wishdir = normalize(wish)`, input fraction
   `min(|wish|, 1)` (diagonals are not faster). Ground wish speed =
   fraction × effective speed × `min(walk ? sv_walk_scale : 1,
   lerp(1, sv_duck_scale, duck_amount))` × landing factor, capped at
   `sv_maxspeed`. **Air** wish speed = fraction × effective speed (walking and
   crouching only scale ground movement, so crouch-jumps keep full air
   control; status effects and tagging do apply).
7. **Ground move.** `vz = 0`; `pmove_accelerate` with the **D-11 rate floor**
   (`step = min(sv_accelerate × max(wishspeed, sv_accelerate_min_speed) × dt,
   wishspeed − current)`); then **step-slide**: (a) a plain slide move (the
   FlyMove below); if it touched nothing, done. (b) Otherwise from the start:
   trace up `sv_stepsize` (less under a ceiling), slide at that height with
   the original velocity, trace back down by the height gained. If that lands
   on something with `normal.z < sv_standable_normal`, or the down trace is
   all-solid, use (a). (c) Keep whichever result moved further horizontally
   (ties: (a)); the stepped result takes its horizontal velocity from the
   stepped slide and `vz` from (a) — **D-13 model B**: on a slope (a) clips the
   horizontal velocity against the slope plane, giving `vz = v sin a cos a`
   while (b) keeps the full horizontal speed. `kPmEvStep` when (a) hit a wall
   and the step rose ≥ 1. Then **stay on ground**: unless the player jumped
   this tick or `vz > sv_ground_max_vz` (a ramp launch), if the 2-unit ground
   trace finds nothing, trace the hull down `sv_stepsize`; a standable hit
   (not start-solid) snaps the player down (stairs and slopes going down never
   become airborne; `kPmEvStep` with a negative height).
8. **Air move.** `pmove_air_accelerate` (target capped at `sv_air_wishcap`,
   rate from the full wish speed), `vz −= g dt / 2`, slide move, and unless the
   slide hit a standable floor, `vz −= g dt / 2` (exact for constant gravity:
   positions lie on the analytic parabola). `fall_speed` records `−vz` at the
   impact point (after the first half if the slide hit the floor, after the
   second half otherwise).
   * **Slide move** (`pmove_slide_move`, Quake's FlyMove in our own code): up
     to 4 traces; each hit plane is recorded (up to 5; any progress clears the
     list) and the velocity is clipped (overbounce `kPmoveOverclip` 1.001, the
     plan's "tiny overbounce", components < 1e-4 snap to 0) against one plane
     such that it does not move into any other; if no single plane works, two
     planes form a crease (slide along `normalize(cross(n0, n1))`), three or
     more stop the move; hitting an already recorded plane again (dot > 0.99,
     float noise) adds the normal (1 u/s) instead; a velocity that turns
     against the entry velocity stops dead (no jitter in sharp corners);
     all-solid zeroes the velocity.
   * **Surfing** emerges: planes with `normal.z < 0.7` are never ground, so the
     player stays airborne with no friction and the slide clips gravity along
     the ramp.
   * **Ladder move** replaces 4–8 while on a ladder: jump newly pressed → push
     off horizontally at `sv_ladder_jump_speed` along the wish direction (or
     backward without input), `ladder_cooldown` starts, `kPmEvLadderJump`, the
     tick continues as an air move. Otherwise velocity is set (no gravity, no
     friction): horizontal = (flat_forward × fmove + flat_right × smove) ×
     `sv_ladder_speed` (clamped to it), vertical = (fmove × climb + up) ×
     `sv_ladder_speed` clamped, where climb = −1 when pitch >
     `sv_ladder_down_pitch` (looking down 25°+) else +1. Pressing forward
     into the ladder climbs at 200 u/s (the wall behind it blocks the
     horizontal part); at the top the horizontal part carries the player onto
     the ledge; strafing moves sideways off it.
   * **Water move** replaces 4–8 at water level ≥ 2 (unless water-jumping):
     wish = view_forward × fmove + flat_right × smove, + up, +1 with jump, −1
     with duck; no input → sink at `sv_water_sink_speed`; swim speed = fraction
     × effective speed × `sv_water_speed_scale`; water friction
     `speed × sv_water_friction × water_level × dt`; `pmove_accelerate` with
     `sv_water_accelerate` (no rate floor); slide move; no gravity.
     **Water jump:** at water level 2 with jump held, if a solid point is 8
     units in front of the hull (24 ahead of the centre) at origin + 8 and the
     point above it at the hull top is not solid, velocity = flat_forward ×
     `sv_water_jump_push` + up × `sv_water_jump_speed`, `kPmWaterJump` for up to
     `sv_water_jump_time`; during it the player moves ballistically (gravity,
     no acceleration) with the horizontal push re-applied every tick; it ends
     on landing, at the timer, or when falling back into level ≥ 2 water.
9. **Re-categorize** (step 1 again), then:
   * **Landing** (airborne → grounded): `kPmEvLanded` with `land_speed =
     fall_speed`; **fall damage** unless water level ≥ 2 (see below); **landing
     penalty (D-12)**: if `sv_landing_penalty` and the player was airborne for at
     least `sv_landing_min_air_ticks` (4) ticks, `landing_timer =
     sv_landing_time` (0.5 s). Landing factor `m = 1 − (1 − sv_landing_slow) ×
     landing_timer / sv_landing_time` (0.80 right after the landing, linear to
     1.0); it scales the ground wish speed and the bunny-hop cap of a jump made
     while it runs. The timer is decremented at the start of each tick, so a
     perfect bunny hop (jump on the first grounded tick) sees m = 0.80625.
   * `air_ticks` = consecutive ticks ended airborne (0 on the ground).
   * **Footsteps**: on the ground at both ends of the tick (not on a ladder,
     water < 2), horizontal travel accumulates in `step_distance`; every
     `sv_footstep_distance` (80) units `kPmEvFootstep` fires with
     `footstep_audible = horizontal speed > effective speed × sv_walk_scale +
     2` (walking and crouch-walking are silent, PROJECT_PLAN §7.6),
     `footstep_surface = PmoveWorld::surface_at(ground trace)` and the ground
     brush/model/contents (collision has no per-face materials; the game maps
     brushes to `surfaces.gdf` types through `set_brush_surfaces`).
   * Water events: level 0 → >0 enter, >0 → 0 leave, → 3 head under, 3 → <3
     head out (`water_contents`).
   * Velocity clamp; eye smoothing (§2); `kPmJumpHeld` = this tick's jump button.

### Fall damage curve (PROJECT_PLAN §7.3, §9.6)

`pmove_fall_damage(v)`: 0 for `v ≤ sv_fall_safe` (580 u/s, a 210-unit drop);
`sv_fall_damage_scale × (v − safe) / (fatal − safe)` in between (linear;
100 HP = full health, §9.6); at `v ≥ sv_fall_fatal` (1024 u/s, a 655-unit drop)
`fall_lethal` is set and the damage is `sv_fall_damage_scale`: the game kills
the player regardless of health and ward. Landing in water at level ≥ 2 takes
no fall damage. Measured: 256 u → 13.0 HP, 320 → 31.2, 448 → 59.4, 704 →
lethal (spike-b.md).

### Ceilings

Nothing in pmove treats a ceiling specially; head bumps, low steps and
crawl spaces fall out of the slide move and the duck rules:

* **Classification.** `pmove_slide_move` sorts every plane it hits by its
  normal: `normal.z ≥ sv_standable_normal` (0.7) is a floor,
  `normal.z < −sv_standable_normal` a ceiling, anything in between a wall.
  A downward-facing plane with `−0.7 ≤ normal.z < 0` (an overhang within
  about 45.6° of vertical) therefore counts as a **wall**. The
  `PmoveSlideResult::ceiling` flag is informational: no pmove code reads it
  (only `pmove_mutation_test` checks it); the air move only asks whether a
  floor was hit.
* **Head bump** (jumping or being launched into a ceiling). The trace stops
  1/32 below the face and the velocity is clipped like against any other
  plane, with overbounce `kPmoveOverclip` 1.001: against a flat ceiling the
  horizontal velocity is kept and `vz` becomes `−0.001 × vz` (a bump at
  262 u/s leaves −0.26 u/s), then the second gravity half applies
  (−6.25 u/s), so the player starts falling at once with no extra downward
  push. The rest of the tick is spent sliding along the ceiling (up to 4
  traces). A sloped ceiling keeps the velocity component along the plane, so
  the player slides along it, possibly further up. Jump headroom: 117 units
  standing, 99 crouch-jumping ([movement-metrics.md](movement-metrics.md)).
* **Steps under a ceiling.** The step-up trace of the step-slide stops below
  the ceiling, so it rises less than `sv_stepsize`; with no room at all
  (`raised ≤ 0`) the plain slide is used. A step is climbed only if the hull
  fits between the step top and the ceiling.
* **Crouched under a ceiling.** Standing up is a position test of the
  standing hull: on the ground at origin + 18 (the feet stay planted: the
  ceiling must be at least 72 + 1/32 above the floor; touching counts as
  free), in the air at the current origin (18 units free above and below the
  crouched hull). Without room the player stays crouched and retries every
  tick. **Jumping while crouched on the ground uses the same test**
  (`room_to_stand`): the jump is refused whenever the player could not stand
  up, even where the crouched hull would have room to rise (a 60-unit crawl
  space leaves it 24 units). The refused press is not stored: without
  `sv_autobunnyhop` the player must press jump again once out (test
  `pmove: crouched under a ceiling stays crouched and cannot jump`, golden
  `duck_under_ceiling`).

Code comments versus behaviour: the comment `// crouched under a ceiling`
on the `room_to_stand` check in `ground_jump` (`pmove.cpp`) names the usual
case, but the condition is "the standing hull does not fit at origin + 18",
whatever blocks it. The `PmoveSlideResult` field comments in `pmove.h`
("`wall`: a non-standable plane facing up or sideways", "`ceiling`: a plane
facing down") are inexact for overhangs, which set `wall` (see
Classification).

## 5. Determinism rules

* No allocation, no globals (the only static is a const empty `UserCmd`), no
  unordered containers, fixed iteration orders (nudge table, clip planes,
  boxes by index). No RNG.
* IEEE float with `-ffp-contract=off`, no fast-math (compiler policy);
  `std::sqrt` is correctly rounded; trigonometry only through `grim::det_*`
  (`angle_vectors`, `det_atan2` in the lab tools). No float→int conversions in
  the simulation except the clamped, NaN-safe ones in `usercmd_sanitize` and
  `move_var_set`.
* Angles are taken from the quantised `UserCmd`, never from client floats.
* `PmoveState`, `UserCmd` and `MoveVars` are padding-free PODs (static
  asserts), so byte hashing and `memcmp` are well defined.
* Verified: the golden hashes and the 4000-tick tour hashes are identical on
  GCC 13 (RelWithDebInfo), Clang 18 (RelWithDebInfo) and GCC ASan+UBSan
  (Debug). MSVC (`/fp:precise`, SSE2) is expected to match but has not run.

## 6. Golden tests

`tests/unit/pmove/pmove_golden_test.cpp` defines scenarios: a world (the
built-in lab replica, or a small purpose-built world), an item speed, MoveVars,
a setup and a command script (scripts may read the state, e.g. the ideal
autostrafer or "jump when the hull front reaches the edge"; that stays
deterministic). Each scenario records every tick; the golden file
`tests/golden/pmove/<name>.golden` (text, human-diffable) holds the tick count,
the final origin/velocity in decimal **and** hex floats, the final flags, a
sample every 8 ticks plus the last tick, the MoveVars hash and an xxHash64 over
every tick's bit-exact `PmoveState`.

* **Pass/fail:** same tick and sample counts; every sample and the final
  values within **1/64 unit** (positions) and **1/64 u/s** (velocities).
* **Informational:** a different state hash, MoveVars hash or flags prints a
  MESSAGE (a bit-level change that stayed inside the tolerance). Each scenario
  is also recorded twice and must hash identically.
* Scenarios (43): jumps (`jump_flat`, `crouch_jump_flat`), ground speed
  (`accel_dagger`, `release_stop_dagger`, `counterstrafe_dagger`,
  `crouch_walk_voidlance`, `walk_dagger`, `tagged_run`), air
  (`strafe_jump_ideal_dagger`, `bhop10_dagger_cap115` (the MVP cap, set
  explicitly), `bhop10_dagger_cap120` (the default), `_uncapped`,
  `_nopenalty`, `landing_penalty_run`), gaps (`gap_160_jump`, `gap_192_jump`,
  `gap_192_strafejump`, `gap_224_strafejump`), ledges (`ledge_40_jump`,
  `ledge_48_jump`, `ledge_56_crouchjump`, `ledge_64_crouchjump`), stairs
  (`stairs_12/16/18/20`, `stairs_down_16`), slopes (`slope_30_walk`,
  `slope_46_slide`, `ramp_launch_30`, `surf_60`), ladder (`ladder_climb`,
  `ladder_down_jumpoff`), `water_swim`, crouching (`duck_under_ceiling`,
  `duck_spam_fatigue`), edges and corners (`edge_friction`, `edge_walk_off`,
  `corner_crease`, `corner_box`), falls (`fall_256`, `fall_704`),
  `stuck_nudge`. The description line of each file says what it locks.
* **Updating goldens** (`grim_tests_pmove --update-goldens`, which rewrites
  every file) is allowed only with a **design sign-off** (PROJECT_PLAN §7.8):
  a deliberate feel change approved by the game designer, or a decided open
  item (D-6, D-12 confirmation, D-13). The commit must say why, and the
  movement-metrics numbers and spike-b.md must be re-checked
  (`movelab --builtin`). A pure refactor must leave every golden passing
  without an update (the hash may change only if the tolerance still holds,
  which should itself be explained).

Other tests in `grim_tests_pmove`: the movement-metrics targets (jump and
crouch-jump apex and air time, true ledge limits by bisection, acceleration,
release and counter-strafe ticks, D-11 slow states, strafe-jump landing
speeds, bunny-hop averages for four rule sets, fall damage), features (lab
stairs 8–20, step 18 not 19, stairs down without airtime, ramps 30/44 vs
46/50, model B launch near 416 u/s at 30°, surfing, ladder, pool, crouching
under a ceiling, eye smoothing and duck fatigue, edge friction, creases and
corners, stuck handling, landing penalty curve, tagging, autobunnyhop and
the pogo rule, silent footsteps), properties (bit-identical replays,
snapshot/restore/replay as prediction does, 20,000 random ticks in 8 random
worlds with velocity kicks never inside solid by an exact SAT check, player
boxes and boosting), the compiled `lab_movement.gbsp` through
`build_world_collision` (skipped with a MESSAGE when `build/bsp` is absent),
UserCmd/MoveVars/cvar tests and a benchmark (0.9 µs per tick on the lab
world, no tracked heap allocation).

**Mutation testing** (`tools/ci/mutate.py`, QA principles §13).
`pmove_mutation_test.cpp` holds the tests written against surviving mutants;
each case names the mutants it kills. Scores of the default invocation
(`--target grim_tests_pmove`, seed 1, 80 sampled mutants per file; all 35 of
`pmove_world.cpp`), QA-2 round (2026-12-15):

| File | Before | After |
|---|---|---|
| `pmove.cpp` | 78.5 % (62/79, 17 survivors) | 96.2 % (76/79, 3 survivors) |
| `pmove_move.cpp` | 95.0 % (76/80, 4 survivors) | 97.5 % (78/80, 2 survivors) |
| `pmove_world.cpp` | 91.4 % (32/35, 3 survivors) | 91.4 % (32/35, 3 survivors) |

Rules the QA-2 tests pin, beyond §4: `air_ticks` saturates at 2^30; a
landing reports the ground model/brush/contents; fatigue starts at the 3rd
duck press, not the 2nd; a ramp is not a stair (no `kPmEvStep` when the plain
slide hit only floors) while a wall exactly 1 unit high is; a ledge whose top
is below origin + 8 gives no water jump; catching a ladder ends a fall
(`fall_speed` 0, no fall damage after climbing down); `sv_footstep_distance`
and `sv_duck_time` below their cvar minimums act as 1 unit and 1 ms; an
expired water jump clears its push; buttons held while stuck are still
recorded (no new press once free); a failed water jump clears its timer, so
the next one may start at once; `sv_tagging_time` 0 disables a running tag; a
plane with `normal.z` exactly `−sv_standable_normal` is a wall; a slide
velocity perpendicular to the entry velocity (dot = 0) stops like a reversal.

The 8 remaining survivors are **equivalent mutants** (no observable change):

* `pmove.cpp` `approach()`: `value > target` → `>=`. At `value == target`
  the mutant returns `max(target − step, target)` = target, the same value
  (it differs only for a negative step, i.e. `sv_duck_fatigue_slow` < 0,
  outside its 1..10 range).
* `pmove.cpp` `try_water_jump()`: `s.velocity = s.water_jump_velocity`
  deleted. `vz` is set on the next line and `water_jump_move()`, which always
  runs right after a successful `try_water_jump()`, sets `vx, vy` from
  `water_jump_velocity` before anything reads them.
* `pmove.cpp` `ladder_move()`: `fmove * climb` → `fmove / climb`. `climb` is
  ±1, and x × ±1 = x / ±1 exactly in IEEE arithmetic.
* `pmove_move.cpp` `pmove_slide_move()`: `num_planes >= kPmoveMaxClipPlanes`
  → `>`, and its `velocity = Vec3()` deleted. Unreachable: every bump records
  at most one plane, so at most `kPmoveMaxBumps` (4) < `kPmoveMaxClipPlanes`
  (5) planes are ever recorded; the check is a guard for a future change of
  the constants.
* `pmove_world.cpp` `CollisionPmoveWorld::trace()`: the "box missed" skip
  `fraction >= 1` → `> 1` and `1.0f` → `2.0f`. Without the skip a miss
  (fraction 1, not start-solid, not all-solid) is merged, and `merge_trace`
  keeps the current result for it (not earlier, start_solid unchanged); the
  skip is only a shortcut.
* `pmove_world.cpp`: `tr.brush = -1` deleted. `trace_box_vs_aabb` already
  reports brush −1 (collision.h), so the assignment only restates it.

## 7. Notes for the netcode and the game

* Prediction: keep a ring of `PmoveState` per command; on a snapshot restore
  the server's state at the acknowledged command and replay the rest
  (`pmove_state_equal` to count prediction errors). The test "snapshot,
  restore and replay" shows replays are exact.
* The world the client predicts against must contain the same movers at the
  same transforms and the same player boxes as the server's (other players
  at their interpolated positions are a source of prediction error, §8.5).
* Movers (doors, plats) are the server's job: carry players standing on
  `ground_model` N by the mover's delta before pmove; use `set_skip_model`
  only for special cases.
* Knockback (Fireball jumping): add to `PmoveState::velocity` before the next
  `pmove_run`; more than 180 u/s upward makes the player airborne.
* Tagging: call `pmove_apply_tag(state, vars)` when damage lands.

## 8. Known limitations

* No ground-mover velocity inheritance (riding plats, jumping off movers).
* Ladders use contents only (no ladder plane normal): the climb direction is
  chosen by view pitch, and a jump-off pushes along the wish direction or
  backward.
* Water current, slime/lava damage and drowning are gameplay, not pmove.
* The edge probe is a single ray: a narrow beam under the leading face
  counts as floor.
* Air acceleration lets a player holding forward creep up non-standable
  slopes below about 67° (the 30 u/s air wish cap beats gravity's along-slope
  pull at 64 Hz); see spike-b.md.
