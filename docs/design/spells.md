# Spell system (Phase 1 Spike D, MVP M2)

Data-driven spells composed from C++ effect primitives (PROJECT_PLAN 10,
[ADR-0010](../adr/ADR-0010-data-driven-spells.md)). This document describes
the code that exists after Spike D: the definition loader, the cast step that
server and client share, the primitives implemented so far (Hitscan, Cone,
Melee, Projectile with Explosion/splash, Knockback, ApplyStatus, cosmetic
events), hit boxes and lag compensation. Results and numbers are in
[spike-d.md](spike-d.md).

| Path | Contents |
|---|---|
| `game/shared/spell_defs.{h,cpp}` | `SpellTable`: `items.gdf` cast blocks -> fixed structs; `PenetrationTable`; deterministic falloff |
| `game/shared/spell_cast.{h,cpp}` | `spell_step()`: the cast lifecycle for one UserCmd (pure, prediction-ready) |
| `game/shared/spell_trace.{h,cpp}` | `SpellTraceWorld` interface, `spell_trace()` (rays/boxes vs brushes + hit boxes), `hitscan_resolve()` (penetration) |
| `game/shared/projectile.{h,cpp}` | projectile trajectories (sub-tick launch) and the per-tick sweep |
| `game/shared/status.{h,cpp}` | status effects as expiry ticks: speed scale, Shock aim punch, burn constants |
| `game/shared/effect_events.{h,cpp}` | `SpellEventKind` (GameEventType::Spell), spell-owned effect bits, RGB packing |
| `game/shared/hitbox.{h,cpp}`, `hitbox_builtin.h` | model hit boxes (16 OBBs, three poses) + the Phase 1 AABB layout used by `GameWorld::trace_shot` |
| `game/server/sv_spell.{h,cpp}` | the `spells` GameSystem, per-world state, cvars, `spell_info` |
| `game/server/sv_combat.{h,cpp}` | `SpellWorld`; executing shots, projectiles, explosions, statuses on a GameWorld |
| `game/server/sv_lagcomp.{h,cpp}` | hit box history ring and the rewind/restore API (PROJECT_PLAN 8.7) |
| `game/server/sv_spell_range.{h,cpp}` | the Spike D acceptance harness (`spike_d_range`) |
| `content/maps/spike_d.map` | the gray-box spell range (15 dummies) |
| `tests/unit/spells/` | `grim_tests_spells` |

## 1. Rules that hold everywhere

* `game/shared` code reads no cvars, allocates only while loading
  definitions, uses `det_*` trigonometry and seeded `grim::Rng` streams, and is
  bit-for-bit deterministic across compilers (`-ffp-contract=off`, no
  `std::pow`/`std::sin`: `spell_falloff` is an exact-operation series).
* The server never allocates per tick: `SpellWorld` (about 560 KB) is created
  once per map load; traces, rewinds, explosions and events use fixed arrays
  (`world_test.cpp` checks `mem_frame_alloc_count() == 0` over 640 casting ticks).
* All simulation times are ticks; cast times are **sub-ticks** (tick x 256 +
  fraction, `kSubTicks`), so `UserCmd::fire_fraction` is honoured and a
  0.100 s refire is exactly 1638 sub-ticks.

## 2. Server integration

`sv_init()` calls `sv_spells_init()`, which registers the GameSystem `spells`
(order 100). Every GameWorld in the process gets a `SpellWorld` at
`on_map_load` (registry of up to 8 worlds, keyed by pointer; no iteration over
it in the simulation):

| Hook | Work |
|---|---|
| `on_map_load` | `SpellTable` from `defs/items.gdf` (VFS; built-in definitions when absent), `register_ids()` adds every fx/sound name to the config strings, `PenetrationTable` from `defs/surfaces.gdf`, the process-wide hit box model, clear history/burns |
| `on_map_unload` | free the `SpellWorld` (also before `restart`) |
| `on_tick_begin` | burn damage, status speed scales (`PlayerComponent::speed_scale`), cvar settings |
| `on_player_spawn` | `spell_state_reset()`: charges and reserves for the new life |
| `on_player_cmd` | `spell_step()` then `combat_execute_cast()`: casting happens after pmove/touches/+use |
| `on_player_death` | stop burns, clear telegraph bits |
| `on_tick_end` | `combat_run_projectiles()` (index order), then `combat_record_history()` |
| `on_entity_free` | forget per-entity state |

Cvars (`CVAR_SERVER`): `sv_unlag 1`, `sv_maxunlag 0.2`, `sv_spell_log 0`
(one line per spell hit), `sv_hitbox_model "models/characters/blockout.gmdl"`.
Commands: `spell_info [item]`, `spike_d_range [all|storm|fireball|jump]`.

## 3. Definitions (`SpellTable`)

`SpellTable::load_gdf(text, source, items)` parses the whole `items.gdf`
(drift blocks first, then `item` blocks matched to the world's `ItemTable` by
name, so ids line up). Per item: `school` (-> `DamageType`), `resource`
(`charges`, `per_charge`, `heat`, `round`), `primary_cast` / `alt_cast`.

* **Schema.** Every key of the PROJECT_PLAN 10.2 schema and of the v1 arsenal
  is known; Phase 1 reads delivery, timing (interval, automatic, burst,
  charge_time, charges_used), damage (damage/direct_damage, headshot_mult,
  ward_pen, falloff, falloff_range, range, penetration, knockback,
  backstab), accuracy (spread table, first_cast, drift, view_kick),
  projectile (speed, gravity, radius, lifetime, splash, breaks), on_hit
  (status / decal / fx / sound), on_water electrify, cone pellets, and the
  cosmetics (cast_fx, cast_sound with far layer, loop/impact/hit sounds,
  impact_fx, decal, projectile_fx, dlight, tracer). Since MVP M2 also the
  **draw** block (`draw { time min_time speed_min damage_min }`; no shipped
  item has one since D-35, like `automatic`, bursts and `charge_time`: the
  MVP's items cast once per press with a flat damage, and the unit tests
  keep these primitives working on definitions of their own,
  `tests/unit/spells/cast_primitives_gdf.h`), the **zoom** action (`alt_cast { action zoom
  zoom_levels [ 2.5 6.0 ] glint true }`), `spread_zoomed` and the item's
  `move_speed_zoomed`. Since MVP M6 the **Thrown** delivery and its keys
  (`throw`, `fuse`, `bounce`, `stick`, `airburst`, `field`, `on_touch`,
  `blind`, `explosion`, `parts_fog`, `extinguishes`; utilities.md). Since
  arsenal v2 stage A ([arsenal-v2.md](arsenal-v2.md) §2, section 5.4 below)
  the **beam** and **stream** deliveries and `channel`, `tick_rate`
  (another spelling of the interval), `chain { count radius damage_mult }`,
  `aura { radius damage interval }`, `pass_through`, `bounces`,
  `bounce_mult` and the cosmetic `channel_fx`; a projectile may carry a
  `field` and `on_touch` like a thrown item. A channel needs a beam or a
  stream, a chain a hitscan or beam, an aura, `pass_through` and `bounces`
  a projectile: anything else warns and drops the key. Keys of
  later phases (`summon` minions aside: `reveal`, `health`...) are accepted silently;
  a cast that uses one of their gameplay keys is not executed
  (`cast_executable`); anything else warns with `file:line`. `defc defs`
  checks the same files against `content/defs/defschema.gdf` (section 3.1).
* **Robustness.** Only a GDF syntax error fails the load. Malformed or
  out-of-range numbers warn and fall back or clamp (each key has a range),
  unknown deliveries drop the cast, unknown drift names resolve to none,
  hostile token soup is fuzz-tested. At most 48 warnings are printed.
* **Strings to indices.** Drift patterns become indices; statuses become
  `StatusEffect`; `breaks` becomes a material bit mask; fx/sound names become
  config string ids (`register_ids` on the server, `lookup_ids` on a client).
* **Built-in definitions.** `load_builtin()` parses a compiled-in copy of the
  dagger, hex wand, warden wand, fireball staff and stormcaller staff blocks
  and the storm drift; a test asserts `item_hash()` equality with
  `content/defs/items.gdf`. `sim_hash()` covers every simulation value (for
  demos/netcode).

### 3.1 Typed checks and reload

`defc defs content/defs/defschema.gdf <files> [--werror]` (run by
`dev.py validate`) checks `items.gdf`, `fx.gdf` and the material files
against a typed schema: known keys per block, value types, ranges and
enumerations, with `file:line` messages ([entity-schema.md](entity-schema.md)
7). It is the authoring check; the runtime loader stays tolerant (warn and
fall back).

`reload_defs` (cheat, `sv_cheats 1`) re-reads `defs/items.gdf` into the
running game: the item list must stay the same (ids are in inventories and
config strings), numbers and cosmetics change at once
(`sv_reload_definitions`); refused while a demo records. A broken file keeps
the old definitions. `give <item>` (cheat) puts any item in the hand.

## 4. The cast step (`spell_step`)

A pure function of (`SpellTable`, `SpellCaster` = the player after this
command's pmove, `UserCmd`, tick, match seed) that updates
`PlayerSpellState` and returns up to 16 `SpellShot`s. The server runs it in
`on_player_cmd`; a client runs it for prediction with
`spell_caster_from_player_state()` (test: two runs from the same replicated
state produce identical state and shots over 4000 random commands).

Order per command:

1. **Item switch** (held index differs from the one stored in
   `PlayerSpellState::flags`): cancels the recharge, a charge-up and bursts,
   resets the refire and the drift. Charges are kept per inventory slot.
   The world's deploy (`item_switch_tick`, 0.5 s) blocks casting.
2. **Recharge progress**: `charges` refills the whole clip from the reserve
   after `recharge_time`; `per_charge` adds one charge per `recharge_time`
   after `recharge_start` and can be interrupted by casting.
3. **Manual recharge** (`kButtonRecharge`) and, below, **auto recharge** when
   empty once the refire time has passed.
4. **Bursts** (`burst`, `burst_interval`): each cast spends charges.
5. **Charge-up and draw casts.** A charge-up (`charge_time`): hold to charge
   (`kEfSpellCharging` telegraph bit), release after the time to cast,
   release early to cancel. A draw (`draw.time`, PROJECT_PLAN 9.7, D-20):
   release from `draw.min_time` on; `ShotResult::power` grows linearly from
   0 at the minimum to 1 at a full draw, scaling damage from `damage_min`
   and speed from `speed_min` to the full values (`spell_draw_power`).
6. **Triggers**: primary before alt; automatic casts repeat while held,
   others need a new press. A **channel** (`channel true`, arsenal-v2 2.1)
   is an automatic cast whose first tick needs a new press and which goes on
   only while its ticks keep coming: `spell_channel_cast()` says a channel
   of cast k runs when k's trigger was down on the last command, k was the
   last cast and its next tick is not overdue. A tick that cannot be cast
   (no fuel) ends it until the next press; an item switch (the refire is
   reset) or a release ends it at once. `kStepChanneling` and
   `SpellStepResult::channel_cast` report it after the step. **Fuel** is the
   `per_charge` resource of an item with a channel: unlike other per-charge
   items it starts refilling by itself (`recharge_start`, then one charge
   per `recharge_time`) as soon as the item is not casting, and a press
   interrupts the refill. Cast time = max(press, next cast time), where the
   press is `tick*256 + fire_fraction` on the command the button goes down.
   Up to 4 casts per command (intervals shorter than a tick).
7. **Drift recovery** at `recovery` deg/s once the refire time passed and no
   cast happened.

**Zoom** (Void Lance 2.5x / 6x, Longbow 2x): each alt press of a deployed
item with a zoom action steps `PlayerSpellState::zoom` to the next level,
then back to 0; an item switch or a recharge takes the scope down. Zoomed
casts use `spread_zoomed`, the holder moves at `move_speed_zoomed`, the
client divides the FOV by `spell_zoom_factor`, and a `glint` item sets
`kMbZoomGlint` so others see a scope glint (`zoom_glint` fx).

Each cast: spend `charges_used`; movement state from the caster
(`spell_move_state`: Air off the ground; Crouch when crouched at <= 34 % of
the item speed; Stand at <= 34 %; Walk up to (walk_scale + 0.10) x item
speed; Run above; every threshold has a +0.5 u/s tolerance so exactly 34 %,
the crouch-walk speed, is accurate: D-14); **first-cast accuracy** when standing or crouching, the
last cast was at least `first_cast.idle_time` ago (0.2 s for every shipped item) and the drift or
view kick has settled back to zero (so the perfect cast goes where the crosshair points); spread cone sampled
uniformly over the disk with `spell_rng(seed, slot, command_number)`
(PROJECT_PLAN 10.5); aim = view angles + Arcane Drift + Shock flinch. The
drift follows the GDF pattern point by point (cast k sits at pattern[k]),
then wanders by +-`wander` from the same stream; the camera shows
`view_punch` of it (`PlayerComponent::punch_angles`, replicated).

`PlayerSpellState` (64 bytes, replicated in `PlayerState`) is interpreted as:
`charges[i]`, `reserve[i]` per inventory index; `next_cast_tick` = next cast
time **in sub-ticks**; `recharge_end_tick` (tick, 0 none);
`charge_start_tick` = charge start tick + 1 (0 none); `cast_seq`; `heat`
(unused until the tome); `drift_pitch` (+ = aim climbs) and `drift_yaw` (+ =
aim drifts right) in degrees; `drift_index`; `burst_remaining`; `flags`
(`SpellStateFlags`: held index + 1, previous trigger states, last cast was
alt, ready).

## 5. Effect primitives on the server (`sv_combat`)

### 5.1 Hitscan, Cone, Melee

`hitscan_resolve()` traces the bolt from the cast eye (`spell_eye`: the smoothed camera eye,
`pmove_eye_position`, so casts made while crouching or standing up leave from the camera)
against brushes and character hit boxes; the nearest wins (brushes win ties).
Characters stop the bolt. A brush is **penetrated** (PROJECT_PLAN 9.9) when
the cast has power left: the layer's thickness T is measured (forward probe +
backward trace, epsilons removed), its surface resistance R comes from
`surfaces.gdf` (`penetration`: glass 0.5, wood 1, metal 2, stone 4; unknown
surfaces count as stone), the layer costs R x T / 8, the bolt continues only
if the cost is below the remaining power, and the damage scales by
(power - cost) / power. Damage = `damage x base^(distance / range) x
penetration scale`, then `apply_damage` with the hit group (when the cast has
`headshot_mult`), the item's head multiplier and ward penetration. On-hit
statuses follow. Cones are N hitscan pellets inside `cone_angle`; melee is an
8-unit box sweep with no spread and a backstab rule (attack direction within
90 degrees of the victim's facing). Storm bolts crossing a liquid surface
electrify it (`on_water`: 7.5 damage + Shock to characters in the water within
96 units).

### 5.2 Projectile

`spawn_projectile()` creates an `EntityType::Projectile` entity with a
`ProjectileComponent`: `projectile_trajectory()` (Linear, or Gravity with
`gravity x sv_gravity`) launched at the cast's sub-tick time from the eye,
`predict_id = (command_number << 5) | slot`, owner, item + 1, spell id
(item x 2 + cast), expiry. Every tick (`on_tick_end`, entity index order) the
projectile's box (half-size = radius) is swept from its position to
`trajectory_position(traj, tick + 1)` against brushes (`kMaskShot | sky`) and
the live hit boxes of every character except the owner, grown by the radius.
Sky removes it silently; expiry sends Fizzle. Projectiles are not lag
compensated (PROJECT_PLAN 8.7 slow projectiles: spawned at server time; the
forward catch-up of min(RTT/2, 50 ms) needs the netcode's RTT and is not
applied yet).

### 5.3 Impact, Explosion, Knockback

On impact: direct damage to a hit character (no hit groups for the Fireball),
on-hit statuses (Burn), brush entities (doors with health, breakables; the
`breaks` materials break instantly), then `combat_explode()`:
`GameWorld::apply_radius_damage` with the splash radius/damage (linear
falloff to the target's bounds, line of sight from the centre, area damage =
no hit group, the cast's ward penetration), knockback to others and
`self_knockback` / `self_damage_scale` for the caster (Fireball jumping), the
Explosion event, impact fx, decal and sound. The directly hit character also
takes the splash (32.5 + up to 27.5 since D-34).

### 5.4 Arsenal v2 primitives (stage A)

[arsenal-v2.md](arsenal-v2.md) §2. Human casters' stream and beam ticks
are lag compensated like hitscan (`begin_shot_trace` / `end_shot_trace`,
shared by every traced shot).

* **Channel events.** The server compares the step's `kStepChanneling`
  with the caster's `kEfSpellChanneling` bit: the first tick sends a
  `ChannelStart` event (with the cast's flash and sounds), the end a
  `ChannelStop` (also at death and a new life). Channel ticks send no Cast
  event; their hits send Impact events.
* **Stream** (`stream_shot`): every living character but the caster with
  one of three points (head box, chest box, lowest leg box; rewound boxes for
  a human caster) within `range` of the eye, inside `cone_angle` of the aim
  and in clear sight takes `spell_stream_damage()` once per tick: linear
  from `damage` at the eye to `damage x falloff` at the range (the `falloff`
  key is linear for a stream), area damage, no knockback, `on_hit`
  statuses. Breakables of its `breaks` materials it reaches break.
* **Beam**: a hitscan ray (no penetration; its spread table applies per
  tick like any cast's) whose tracer is not sent: clients trace it from the
  caster's view.
* **Chain** (`chain_from`): after a hitscan or beam hit on a character the
  bolt jumps up to `count` times, from the point hit and then from each
  target's chest, to the nearest living character within `radius` in clear
  sight that is not the caster, not on its team and not hit yet; each jump
  deals the previous raw damage (before the hit group) x `damage_mult` as
  area damage with the `on_hit` statuses and sends a Tracer event (the
  cast's `tracer` effect) from the last target to the next. Jumps use the
  live hit boxes.
* **Aura** (`aura_pulse`): every `interval` (first pulse one interval after
  the cast) each character within `radius` of the projectile whose chest is
  in clear sight takes `damage` (area, the cast's `ward_pen`, `on_hit`
  statuses) and a Tracer arc; never the caster or its team. With
  `pass_through` the projectile's sweep ignores characters
  (`projectile_sweep(..., characters = false)`); the world still stops it
  and its splash goes off there.
* **Ricochet** (`ricochet`): a projectile with `bounces` left that hits the
  world (a brush, a brush entity, a Barrier; not the sky) is relaunched from
  the hit point on the next tick with its velocity at the hit mirrored about
  the normal, its direct damage x `bounce_mult` (`ProjectileComponent::user[
  kProjectileBounces]` counts them) and a half-size impact effect and the
  impact sound. A character stops it; after the last bounce the world does.
* **Field on impact**: a projectile cast with a `field` block makes that
  field where it hits (`combat_spawn_field`, shared with the thrown items:
  a pool drops to the floor), then explodes as usual (the Flame Carpet).

### 5.4.1 Arsenal v2 primitives (stage B)

[arsenal-v2.md](arsenal-v2.md) §2.8–2.11.

* **Field effects** (`combat_run_fields`, `field_touch`): every field tick
  (16 ticks) a field with `slow true` refreshes Rime and one with
  `no_jump true` refreshes **Grounded** for 0.5 s (`kFieldStatusSeconds`) on
  every living player inside, both teams; the Status event goes out only
  when the status starts. A field with `heal <hp/s>` gives the owner and the
  owner's team-mates inside `heal x 0.25` health up to 100
  (`kFieldHealCap`; a teamless owner heals only itself), ends their Burn
  (`SpellWorld::burns` and the status) and plays the cast's `hit_sound`.
  Enemies get nothing. A thrown item's field plays the cast's `loop_sound`
  while it lasts. Field tag `holy`.
* **Grounded** (status 7): `PmoveInput::no_jump`; the server sets it from
  the player's statuses, the client's prediction from the replicated
  `status_end_tick` (`cl_predict.cpp`), so a Grounded jump is never
  mispredicted.
* **Proximity fuse** (`sv_glyph.cpp`): a thrown item with `fuse proximity`
  lives `lifetime` seconds (then a Fizzle). When it comes to rest or sticks
  it arms `arm_time` later (`ProjectileComponent::user[5]`, `user[6]`);
  arming shows the `projectile_fx { rest ... }` look (the entity's
  `anim_seq`) and plays the `hit_sound`; past three armed glyphs of a team
  (of the owner, when teamless) the one armed first fizzles. An armed glyph
  goes off (`combat_go_off`) when a living player who is not the thrower and
  not on its team has the nearest point of the hull within
  `trigger_radius` and a clear world line from the glyph to the eye or the
  hull centre. Every splash (`combat_explode`) destroys the settled glyphs
  within its radius in clear sight (a Fizzle; never the exploding item
  itself).
* **on_blast**: after a thrown item's blast (`combat_go_off`), every living
  enemy of the thrower whose hull is within the splash radius in clear sight
  gets the listed statuses (`on_blast [ status rime 2.5 ... ]`, up to 4).
* **Barrier delivery** (`sv_deliveries.cpp`, `sv_barrier.h`): the shared
  barrier code of the Wizard's Arcane Barrier. The shot's eye and aim (no
  spread) choose the floor point (`sv_barrier_placement`: the Barrier's
  rules, with the item's `range` and size). Refused: the shot is dropped
  before its Cast event, the charges come back and a DryFire event goes
  out. Otherwise the caster's standing barrier of the same item goes down
  first (one per item), the wall rises (`sv_barrier_spawn`; the cast's
  `impact_fx` at its base, `impact_sound` when it goes down) and a utility
  (the Bulwark) leaves the inventory. `weak_to <school> <x>`: damage of that
  school's damage type is multiplied in `damage_barrier`. A player standing
  on a barrier that is not `walkable` slides off (`kBarrierSlideSpeed`,
  `GameWorld::slide_off_barrier`; the client does not predict it).
* **Leap delivery**: `self_impulse` u/s along the opposite of the aim
  (`apply_knockback`), and the caster leaves the ground even when the
  impulse is level. Fall damage is the normal curve (D-26).

### 5.5 Status effects

Statuses are expiry ticks (`status_end_tick`). Burn deals 1 damage every 16
ticks after the hit (12 over 3 s, refreshes the expiry, keeps the cadence;
dummies too via `SpellWorld::burns`); Shock is an aim punch (up to 2 degrees
up, fading over 8 ticks) on the view and the casts; Chill/Rime scale movement
speed (the stronger applies: x0.80 and x0.55 do not multiply). A Chill on a
character that is still Chilled **deepens**: Rime for `kChillDeepenSeconds`
(1 s) too, with its own Status event (arsenal-v2 2.12). The server writes
`speed_scale` each tick. Grounded (arsenal-v2 2.8) stops jumps
(`PmoveInput::no_jump`). The HUD names Burn, Chill, Rime and Grounded while
they last.

## 6. Hit boxes and lag compensation

### 6.1 Model hit boxes

`CharacterHitboxModel` holds the 16 hit boxes of `blockout.gqc` (head; chest;
spine and pelvis = stomach; upper arms, forearms, hands = arm; thighs, shins,
feet = leg) as model-space OBBs for three poses: Idle, Run and Crouch,
sampled from the `idle`, `run` and `crouch_idle` clips at t = 0 by
engine/anim (`sample_anim`, `compute_model_space`, `hitbox_obbs`) when the
server can read `models/characters/blockout.gmdl`, otherwise from the
generated `hitbox_builtin.h` (identical numbers; regenerate with
`grim_tests_spells --update-goldens -tc="hitbox builtin table*"`). Per tick a
character's boxes are a yaw rotation and a translation to its feet (pmove
hull bottom). Pose: crouched hull or ground crouch at least half way ->
Crouch; airborne or faster than 60 u/s -> Run; else Idle. Dummies: crouch
flag -> Crouch, strafing -> Run. Ray vs OBB is `grim::ray_vs_obb`.

### 6.2 Phase 1 AABB layout

`character_hitboxes()` / `trace_hitboxes()` (six AABBs) remain for
`GameWorld::trace_shot`, which the spell system does not use.

### 6.3 Lag compensation (`sv_lagcomp`)

`LagCompHistory` records, at the end of every tick, each character's feet,
yaw, pose, alive flag and handle stamped with the snapshot time
(`world.tick() + 1`): 64 frames (1 s), 28 bytes per character per frame.
`LagCompensator::target_time(cmd, now, sv_maxunlag, shot_time)` =
`cmd.tick - cmd.interp_ticks + fire fraction`, clamped to `[now - 0.2 s,
now]`; `rewind()` interpolates every recorded character (snapping across
jumps > 64 u) and builds its boxes into a scratch table; `restore()` drops
it. The world is never moved. Hitscan and melee casts of human players are
rewound (bots and `sv_unlag 0` trace the live boxes); rewinding to the
present is a no-op. Tests drive it with synthetic history and with a
strafing dummy hit 8 ticks in the past.

## 7. Presentation (what clients draw)

Spell code emits GameEvents (full table in `effect_events.h`): generic `Fx`
(cast flare, impact fx, decals with the surface normal), `Sound` (cast with a
`flags = 1` distant layer, impact, hit), `Impact` (hit entity, point, fx,
surface, hit group, damage), and `Spell` events whose kind is in `flags`:
Cast (dlight colour/radius/time), Tracer (start, END POINT in `normal`, beam
fx, segments, noise, flags hit/penetrated), Projectile (spawn, direction,
flight fx, predict_id, speed, scale), Explosion (centre, normal, impact fx,
splash radius, dlight), Fizzle, DryFire, RechargeStart/Done,
ChargeStart/Cancel, Status, Electrify, Melee, ChannelStart/Stop. Projectile entities replicate
their trajectory; `EntityState::anim_seq` = flight fx id, `anim_cycle` =
trail fx id, `loop_sound`, and the entity event `Spell` with `event_parm` =
spell id (item x 2 + cast). Player telegraphs: `kEfSpellCharging`,
`kEfSpellRecharging` (effect bits 12-13) and `kEfSpellChanneling` (bit 14 on
characters; the same bit is `kEfFieldParted` on area fields): while it is set
clients draw the held item's `channel_fx` and play its `loop_sound`
([client.md](client.md) 4.3).

## 8. How to add an item

`python3 tools/new_item.py <name> --like <item> [--display "Name"]` clones an
existing item into the places that must agree (steps 1–3 below: its
`items.gdf` block, its `arsenal.csv` rows and the buy menu), reusing the
template's viewmodel, sounds and effects so `give <name>` works at once, and
prints the rest of this list. `--dry-run` shows what it would change.

| # | Place | What |
|---|---|---|
| 1 | `content/defs/items.gdf` | the `item` block (schema in section 3; `defschema.gdf` types it). A hitscan, cone, melee or projectile item needs no code: pick the delivery, resource and numbers; reference effects from `fx.gdf` and sounds from `sounds.gdf`; add a `drift` block for an automatic focus |
| 2 | `tools/design/arsenal.csv` | one row per attack with the same numbers (`check_arsenal.py` compares them; an attack mapped by name, like the dagger's `stab`, also needs `CAST_FOR_ATTACK` there) |
| 3 | `content/defs/modes.gdf` | the Sunder `buy_menu` list of its category, if it can be bought |
| 4 | `content/defs/fx.gdf` | its cast, impact, trail or beam effects, if it does not reuse existing ones |
| 5 | `tools/content_gen/assets/sounds.py` (`SOUNDS`), `assets/viewmodels/<item>.py` (listed in `ITEMS` of the package's `__init__.py`) | its own sounds and viewmodel: the object in the hand, its atlas and its clips ([the package's guide](../../tools/content_gen/assets/viewmodels/README.md)); `python3 tools/content_gen/generate_assets.py` writes them under `content/` |
| 6 | `docs/design/ttk-tables.md` (and `economy.md`, `movement-metrics.md`) | generated: `python3 tools/design/update_docs.py` |
| 7 | `tests/golden/spells/spread_drift.golden` | every item's spread cone and drift: `grim_tests_spells -tc="spread and drift*" --update-goldens` |
| 8 | `tests/golden/replay/arsenal.*` | the arsenal replay gives and casts every held item: `tools/ci/replay.py --update --reason "..."` |
| 9 | `content/defs/held.gdf` | what third-person characters hold: `held <item> { focus wand\|staff\|bow\|lance\|dagger\|tome\|censer\|thrown\|none }` picks the world model in the hand and the upper-body cast clip ([client.md](client.md) section 4.3); an item missing there is held by its slot's default and the client warns once |

Then check:

* `python3 tools/dev.py validate`: the typed definitions, and that every
  sound, effect, model and texture the item names exists
  ([entity-schema.md](entity-schema.md) 7.1);
* ctest: `ttk_test` compares the item with `ttk-tables.md`, the items test
  fails on any definition warning; `spell_info <item>` on a server reads
  back what was parsed;
* the numbers on the range: `spellstrike_ds ... +map spike_d
  +spike_d_range` prints hits to kill per hit group and range (extend the
  harness trial list for new items);
* in the client: `give <name>` (cheat) and the viewmodel; a missing model
  is logged once (`viewmodel: ... is missing`).

Commit the goldens of steps 7 and 8 with a `Golden-Update:` trailer that
names the item. Behaviour the primitives cannot express (beams with heat,
thrown runes, fields, summons, zoom) becomes a new primitive in `sv_combat` +
a delivery in `spell_step`, reviewed as code (ADR-0010).

## 9. Known limits

Barrier, Leap, Blink, Familiar and Reveal are parsed but not executed, nor
is any cast that uses a gameplay key of a later phase (the Rime Rune's
slowing field, the Scrying Eye; the buy menu shows them as not yet
available); arsenal v2 stage B adds field effects, the proximity fuse, the
barrier and the leap. Chain jumps and aura pulses use the live hit boxes
(no rewind); a chain's first jump is measured from the point hit, not the
first target's chest; a beam's tracer is drawn by clients from the caster's
replicated view (other characters: pitch and yaw at snapshot rate); fuel
refills at whole ticks (0.05 s and 0.04 s round to 3 ticks: 21.3 per second);
the `heat` resource stays parsed and unused. Thrown and
AreaField are executed since MVP M6 for the four MVP utilities
([utilities.md](utilities.md), with its own known limits); Chill does not
stack; burn kill credit uses the burn's recorded attacker; slow projectiles
get no latency catch-up yet; `next_cast_tick` in sub-ticks wraps after 72
hours of one map; dummies take statuses only as Burn; `defc defs` checks
types and ranges, not that referenced sounds, effects and models exist.
