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
  `blind`, `explosion`, `parts_fog`, `extinguishes`; utilities.md). Keys of
  later phases (beam `chain`, `summon`, `reveal`...) are accepted silently;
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
   others need a new press. Cast time = max(press, next cast time), where the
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

### 5.4 Status effects

Statuses are expiry ticks (`status_end_tick`). Burn deals 1 damage every 16
ticks after the hit (12 over 3 s, refreshes the expiry, keeps the cadence;
dummies too via `SpellWorld::burns`); Shock is an aim punch (up to 2 degrees
up, fading over 8 ticks) on the view and the casts; Chill/Rime scale movement
speed. The server writes `speed_scale` each tick.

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
ChargeStart/Cancel, Status, Electrify, Melee. Projectile entities replicate
their trajectory; `EntityState::anim_seq` = flight fx id, `anim_cycle` =
trail fx id, `loop_sound`, and the entity event `Spell` with `event_parm` =
spell id (item x 2 + cast). Player telegraphs: `kEfSpellCharging`,
`kEfSpellRecharging` (effect bits 12-13).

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

Beam, Summon, Barrier, Blink, Familiar and Reveal are parsed but not
executed, nor is any cast that uses a gameplay key of a later phase
(Chain Lightning's beam, the Rime Rune's slowing field, the Grave Bell, the
Scrying Eye; the buy menu shows them as not yet available). Thrown and
AreaField are executed since MVP M6 for the four MVP utilities
([utilities.md](utilities.md), with its own known limits); Chill does not
stack; burn kill credit uses the burn's recorded attacker; slow projectiles
get no latency catch-up yet; `next_cast_tick` in sub-ticks wraps after 72
hours of one map; dummies take statuses only as Burn; `defc defs` checks
types and ranges, not that referenced sounds, effects and models exist.
