# Game world (Phase 1 sandbox)

The server-side game simulation of SPELLSTRIKE: entities, the replicable
state, the map's entities, movers, players, damage, the tick, demos, bots and
the dedicated server. It implements PROJECT_PLAN 5.4 (tick), 5.7 (entities),
9.6 (damage) and 19.1 (demos) for the Phase 1 single-player sandbox, and is
the base the spell system (Spike D) and the netcode (Spike C) build on
without editing these files (section 9).

| Path | Contents |
|---|---|
| `game/shared/` | POD types shared with the client: entity handles and table, `EntityState`/`PlayerState`, config strings, events, damage math, items, hit boxes, rules, the GDEM demo format, route files, surfaces. No cvars, no server state. |
| `game/server/` | `GameWorld` (the simulation of one map), game systems, bots, demo recording/playback, and the server host (`sv_main`, cvars and console commands). |
| `apps/spellstrike_ds/` | The headless dedicated server executable. |
| `content/maps/<map>.route.gdf` | Bot routes per map. |
| `tests/unit/game/` | Unit and simulation tests (`grim_tests_game`). |

Rules that hold everywhere: C++20, no exceptions, no RTTI, no heap
allocation per tick after a map is loaded, deterministic (fixed iteration
orders, seeded `grim::Rng` streams, `det_*` trigonometry, `-ffp-contract=off`),
hostile-input robust parsing. `game/shared` never reads cvars; `GameWorld`
never reads cvars either: the host (`sv_main`) turns cvars into settings.

## 1. Overview of a tick

```
sv_frame()                                    game/server/sv_main.cpp
  net hook before_tick      (Spike C: receive, queue client UserCmds)
  bots think                (queue bot UserCmds, exactly like clients)
  MoveVars / GameRules from cvars when changed (recorded inputs)
  GameWorld::run_tick()                       game/server/gw_world.cpp
    1. clear events and per-tick flags; GameSystem::on_tick_begin
    2. movers (entity index order)
    3. training dummies (index order)
    4. players (slot order): respawn, commands (item switch, pmove or noclip,
       movement events, fall damage, touches, +use, GameSystem::on_player_cmd)
    5. think callbacks whose next_think <= tick (index order)
    6. GameSystem::on_tick_end
    7. tick += 1; a demo recorder gets the state hash
  net hook after_tick       (Spike C: snapshots from events + entity/player state)
```

The tick rate is 64 Hz (`grim::kTickRate`); every time in the simulation is a
tick number (`u32`), seconds are converted with `seconds_to_ticks()`
(rounded, 0 for <= 0) at the edge.

## 2. Entities

`game/shared/entity.h`.

* **Handles.** `EntityHandle` packs index (bits 0-10, 0..2047) and generation
  (bits 11-31, 21 bits). Generation 0 never appears in a live handle, so the
  packed value 0 is `kNullEntity`. Freeing an entity bumps the generation
  of its slot (wrapping 2^21 - 1 -> 1); a stale handle then resolves to
  `nullptr`. Always store handles, never raw indices or pointers, across
  ticks.
* **Table.** `EntityTable` holds `kMaxEntities` (2048) `EntityCore` records.
  Index 0 is the world, 1..32 are the player slots (reserved, allocated with
  `alloc_reserved`), dynamic entities use 33..2047 and are allocated from a
  FIFO free list (the most recently freed index is reused last, which keeps
  stale handles stale for as long as possible). `clear()` resets the
  generations, so the same sequence of allocations always produces the same
  handles (determinism, demos).
* **EntityCore** is the common part every entity has: type, team, flags
  (`kEntSolid`, `kEntDamageable`, `kEntDead`, `kEntHidden`, `kEntStatic`,
  `kEntTeleported`, `kEntNoclip`, `kEntGod`, `kEntBot`, `kEntStartOff`,
  `kEntDisabled`), origin, velocity, angles, relative mins/maxs, owner,
  model id (config string), `next_think` (a tick; 0 = none), brush model,
  map entity index, targetname/target (name table ids), loop sound, effect
  bits, animation sequence/cycle, event type/parm/sequence, spawn index and
  tick, classname.
* **Types** (`EntityType`): World, Player, Projectile, AreaField, Minion,
  Barrier, DroppedItem, RiftSeed, Corpse (the plan's 5.7 list) plus Mover,
  Trigger, Info, Dummy, Brush, Light, Sound, Effect, Prop for map entities.
* **Components.** `ComponentPool<T, N>` is a dense pool keyed by entity
  index (swap-remove, O(1) `get(index)`); iteration over `dense()` is NOT in
  index order after removals, so systems that need a deterministic order
  iterate entity indices instead (as the world does). `GameWorld` owns pools
  for players (32), movers (128), triggers (256), dummies (64), breakables
  (128), lights (256) and projectiles (512). Removing an entity removes its
  components.
* **Callbacks.** `GameWorld::funcs(index)` holds per-entity `think`,
  `touch` and `use` function pointers and a `user` pointer (`EntityFuncs`).
  Thinks are one-shot: the world clears `next_think` before calling, the
  callback re-arms it.

## 3. Replicated state

`game/shared/entity_state.h`. Both structs are trivially copyable PODs with
fixed sizes (static_asserts) for delta compression by Spike C.

* **`EntityState`** (120 bytes): number, type, team, handle, origin,
  velocity, angles, model id, owner (index + 1, 0 = none), animation, solid
  kind and quantised box (`i16` mins/maxs) or brush model, effect bits
  (`kEfTeleport` toggles on every discontinuous move so clients never
  interpolate across it; `kEfDead`, `kEfDucked`, `kEfOnGround`, `kEfMoving`,
  `kEfHidden`, `kEfStartOff`, `kEfHurt`, `kEfGod`, `kEfNoclip`,
  `kEfInWater`, `kEfOnLadder`), loop sound, the entity's last event
  (type/parm/sequence: a sequence change means "play it"), health fraction,
  duck fraction, held item, and a `Trajectory` (`Stationary`, `Linear`,
  `Gravity`, `LinearStop`; start tick, duration, gravity, base, delta) that
  clients evaluate with `trajectory_position(tr, tick)` (movers and
  projectiles extrapolate without per-tick updates).
  `GameWorld::fill_entity_state(index, out)` returns false for free slots,
  the world entity and hidden server-only entities (triggers, infos).
* **`PlayerState`** (308 bytes): the owning client's full state: the
  `PmoveState` (prediction), last command number, server tick, entity
  handle, slot, team, health, ward, alive, hood, inventory (item ids + 1),
  held index, item move speed and speed scale, item switch tick, status
  effect end ticks (`StatusEffect`: Burn, Chill, Shock, Marked, Blind, Rime,
  Revealed), view height, punch angles, forced angles and their sequence
  (teleports/spawns set the view), respawn tick, kills/deaths, and
  `PlayerSpellState` (64 bytes reserved for Spike D: charges, reserves,
  cast timing, heat, drift). `GameWorld::fill_player_state(slot, out)`.

## 4. Config strings

`game/shared/config_strings.h`. A fixed table (`kCsCount` = 816 strings of
at most 95 characters) of everything a client needs that rarely changes. A
serial number increments on every change and each string remembers the
serial of its last change, so the netcode sends only strings modified since
a client's last acknowledged serial; `hash()` covers the whole table.

| Index | Contents |
|---|---|
| 0 `kCsVersion` | `"spellstrike sim <kGameSimVersion>"` |
| 1 `kCsMapName` | map name |
| 2 `kCsMapChecksum` | .gbsp source checksum, 16 hex digits |
| 3 `kCsMode` | `"sandbox"` |
| 4 `kCsMapTitle` | worldspawn `message` |
| 5-8 | info_map_params: sky, fog (`"r g b start end"`), palette, round time |
| 9 `kCsModeState` | game mode HUD state (Sunder: `sunder_hud_encode`) |
| 10-15 `kCsBuyMenu` | the mode's buy menu, `<category> <item id + 1> ...` per category (`game/shared/buy_menu.h`; Sunder only, from `GameWorldConfig::buy_menu`) |
| 16.. `kCsModels` (256) | model names; `model_index(name)` finds or adds (1-based, case-insensitive) |
| 272.. `kCsSounds` (256) | sound names (`sound_index`) |
| 528.. `kCsFx` (128) | effect names (`fx_index`) |
| 656.. `kCsLightStyles` (64) | light style patterns `a`-`z`; `""` = the `lightstyles.gdf` default |
| 720.. `kCsPlayers` (32) | per slot `"name\team\bot"` (team `none`/`covenant`/`wardens`, bot 0/1); `""` = empty |
| 752.. `kCsItems` (64) | item name per ItemTable id + 1 |

Indices into the model/sound/fx ranges are what `EntityState::model_id`,
`loop_sound` and event ids carry. Register names in `on_map_load` (after the
map spawned, before players): registering later works but costs a
reliable update per client.

## 5. The world

### 5.1 GameWorld lifecycle

`game/server/game_world.h`. One `GameWorld` simulates one map; it is large
(about 1 MB) and is allocated with `grim::mem_new<GameWorld>(MemTag::Game)`.

* `load_map(name, cfg)` reads `maps/<name>.gbsp` through the VFS;
  `load_map_from_memory(bytes, name, cfg)` takes the bytes (tests). Names are
  validated (`[A-Za-z0-9_-]`, at most 63 characters). Loading builds the
  collision world, computes brush surfaces (5.5), parses the entity lump and
  spawns the map's entities (5.3).
* `restart(cfg)` returns the loaded map to tick 0 with new settings
  (`GameWorldConfig`: MoveVars, GameRules, RNG seed, item/surface/material
  tables). Restarting is how demos and `map_restart` begin.
* Inputs (the only things that change the simulation, all recorded for
  demos): `add_player`, `remove_player`, `set_player_cmd`, `set_move_vars`,
  `set_rules`, `set_player_cheats`, `kill_player`, `console_fire`.
  `set_player_cmd` queues up to 32 commands per player; each tick normally
  runs one (two to eight when more than two are queued, to catch up after a
  burst); a player with no command runs an idle command (last view angles,
  no buttons) so the simulation never waits on the network.
* `state_hash()` hashes every simulated field explicitly (entity cores,
  component pools, players, RNG-relevant state, config strings): two worlds
  with the same hash are in the same state.
* `GameSystem::on_map_load` runs after the map spawned and after every
  restart; `on_map_unload` before unload/restart.
* `game_log(world, level, fmt, ...)` writes a log line about the
  simulation with the world's time in front: `[tick 4829 1:15.45] ...`, plus
  ` r3` inside a Sunder round (`game_log_prefix` builds the prefix). Server
  game code logs through it, so a line in a server log can be matched to a
  demo or replay tick.

### 5.2 Settings

`MoveVars` (pmove, `game/shared/move_vars.h`) and `GameRules`
(`game/shared/game_rules.h`: mode, respawn time, friendly fire on/off and
its direct/area scales 0.33/0.5, fall damage, cheats allowed, dummy respawn
scale) are plain structs of 4-byte fields; the host builds them from cvars
(12.1). `game_rules_sanitize` clamps hostile values. Turning cheats off
clears every player's noclip/god.

### 5.3 Map entities

Spawned in entity-lump order by `game/server/gw_spawn.cpp` through its
table of registered classes (`kSpawnClasses`; `spawn_class_count()` /
`spawn_class_name()`). The classes, keys, defaults and ranges are declared in
the entity schema `content/defs/entities.gdf`, from which the FGD
(`editor/trenchbroom/spellstrike.fgd`) is generated; `unit_game` checks that
the schema and the table list the same classes and that the spawner's
fallbacks equal the schema defaults ([entity-schema.md](entity-schema.md)).
Every entity may have a
`targetname` and a `target`; firing a target (`fire_targets(name)`) calls
the `use` callback of every entity with that targetname in index order
(recursion depth limited to 8). An unknown classname is ignored with one
warning per class per map.

| Class | Behaviour |
|---|---|
| `worldspawn` | `message` -> map title config string |
| `info_player_start`, `info_player_deathmatch` | sandbox spawn points (team none) |
| `info_player_covenant`, `info_player_warden` | team spawn points |
| `info_teleport_destination`, `info_nav_hint`, `info_map_params` | Info entities (hidden); map params fill config strings 5-8 |
| `info_target_dummy` | training dummy (character hull, hit boxes, damage report); `ward` 1 = ward, 2 = ward + hood; flags 1 strafe, 2 crouch; respawns after `respawn` s (scaled by `GameRules::dummy_respawn_scale`) |
| `func_door` | sliding door: `angle` direction (-1 up, -2 down), distance = size along the direction - `lip`, `speed` 100, `wait` 3 (-1 = stay), `dmg` 2 (crush per tick), `health` (shoot to open), flags 1 start open, 4 do not link, 32 toggle, 256 use only. Touching opens it unless it has a targetname or is use-only; +use opens doors without a targetname. Touching side doors are linked and move together. |
| `func_portcullis` | rises `height` (or size - `lip`) at `speed` 48; opens by itself `open_delay` s (default 20) after the map starts unless flag 1 (start open); flag 2: +use opens it |
| `func_plat` | platform: starts lowered by `height` (or size.z - 8), rises when a player stands on it, waits `wait` (3) s at the top, lowers; `speed` 150; flag 1 low trigger |
| `func_wall`, `func_illusionary`, `func_ladder`, `func_ivy` | brush entities (walls toggle solid/hidden when used) |
| `func_breakable` | `health`; flag 1 only fire damage breaks it, 2 immune to martial, 4 breaks when touched at >= 200 u/s; fires its `target` when broken |
| `func_buyzone` (`team`), `func_nexus` (`site` A/B), `func_water` (`liquid` 0 water, 1 slime, 2 lava: 30 dps scaled by depth) | trigger volumes; queried with `in_buy_zone`, `nexus_site_at` |
| `trigger_hurt` | `dmg` per second applied in 0.25 s chunks; `damagetype` 0 hazard, 1 fire, 2 frost, 3 crush, 4 drown, 5 out of bounds (instant kill, ignores god); flag 1 start off, 2 players only; using it toggles |
| `trigger_push` | sets the velocity to `speed` along `angle` (-1 up); upward pushes lift off the ground; flag 1 once |
| `trigger_teleport` | to the `info_teleport_destination` (preferred) or entity named `target`: telefrags overlapping players, drops to the floor, sets the view yaw; flag 1 players only (default), 2 silent, 4 keep momentum (rotated to the destination yaw) |
| `light`, `light_spot` | only lights with a `targetname` become entities: switchable styles (5.4); `light_environment` is compile-time only |
| `light_style_controller` | `style` (default 32) and `pattern` (`a`-`z`): using it toggles the style between the pattern and `a` |
| `env_glow`, `env_sprite`, `env_fog_volume`, `env_fog_plane`, `env_cubemap`, other `env_*` | Effect entities recorded for the client (using toggles hidden) |
| `ambient_sound` | `noise` (sound config string), flag 1 start silent, 2 play once; using toggles the loop or plays it once |
| `prop_static` | Prop entity with its model config string (no collision in Phase 1) |
| `func_detail*`, `func_group` | compile-time only (merged into the world) |

### 5.4 Switchable light styles

Lights with a `targetname` get a switchable style: each distinct targetname,
in first-seen entity order, gets the next style from 32 (up to 63). The
light compiler must assign the same numbers (it is the same rule over the
same entity order). The style's pattern is a config string: on = `"m"` (or
the light's own pattern), off = `"a"`; a light with flag 1 (start off)
starts at `"a"`. `set_light_style(style, pattern)` changes any style and
pushes a `LightStyle` event. Styles 0-31 come from `lightstyles.gdf`
(config string empty = default).

### 5.5 Surfaces, water, ladders

`compute_brush_surfaces` gives every brush a surface type (footsteps,
impacts): each brush side is matched to the render face lying on its plane,
the face's material maps to a surface through `materials.gdf` (`surface`
key), upward sides are preferred; unmatched brushes use the first surface.
Water and ladders are brush contents handled by pmove; the world adds
`Water` events (enter/exit/head under/head out) and lava damage.

### 5.6 Movers

Doors, plats and portcullises move brush models along a straight line with
`CollisionWorld::set_model_origin`. The position is a function of the tick
(start tick, duration), so it is exact and replicable (`Trajectory`
`LinearStop` in `EntityState`). Each tick a moving mover:

1. computes the new offset, finds riders (players on the ground whose
   ground model is this mover) and players overlapping the mover's new pose;
2. moves them by the mover's delta;
3. if a moved player would end inside the world or another mover, the whole
   move is undone and the mover is blocked by that player: it deals `dmg`
   crush damage (no ward, no knockback) and, for plats and doors with a
   `wait` >= 0, reverses; otherwise it keeps pushing next tick.

`MoverStart` / `MoverStop` events and `kEfMoving` + `loop_sound` drive the
client's sounds. `mover_open` / `mover_close` drive movers from code (modes).

## 6. Events

`game/shared/game_events.h`. `GameWorld::events()` is the list of events of
the current tick (cleared at its start, at most 512, `dropped()` counts
overflow). A `GameEvent` (64 bytes) has a type, flags, tick, entity, other
entity, position, normal, `id` (sound/fx config string or item), `id2`,
`iparam`, `fparam`, `fparam2`; the header documents the fields each type
uses. Types: Sound, Fx, Impact, DamageTaken, Kill, Footstep, Jump, Land,
ItemSwitch, MoverStart, MoverStop, Spawn, Teleport, Break, Water,
LightStyle, Use, Message, Spell (Spike D). `DamageTaken.iparam` is the hit
group in bits 0-7 and `DamageEventFlags` above (headshot, ward broke, ward
hit, killed, self, friendly). In addition, `entity_event(h, type, parm)`
stores the last event on the entity itself (`EntityState::event_*`) for
clients that only see the entity.

## 7. Damage

`game/shared/damage.h` (numbers), `game/server/gw_damage.cpp` (world).

### 7.1 The pipeline

`GameWorld::apply_damage(target, DamageInfo)` is the only entry point; all
damage (spells, hazards, falls, crushes, telefrags) goes through it:

1. Movers with health open; breakables lose health (material rules); other
   targets must be damageable characters (players, dummies) that are alive.
2. God mode absorbs everything unless `kDamageIgnoreGod`.
3. Scale: hit group multiplier (area damage always counts as generic),
   self damage x `self_damage_scale` (unless `kDamageNoSelfScale`), friendly
   damage x `friendly_fire_direct` / `friendly_fire_area` (0 when friendly
   fire is off; unless `kDamageNoFriendlyScale`).
4. Ward (`damage_apply_ward`, PROJECT_PLAN 9.6): `kDamageInstantKill` and
   `kDamageNoWard` skip it, and so do head hits unless the target has a
   hood. Otherwise the ward absorbs `dmg * (1 - ward_penetration)` and pays
   half of that (`kWardDrainRate` 0.5) from its points; health takes the
   rest (`dmg * ward_penetration`). If the ward cannot pay (cost >= the
   remaining ward) it breaks: it absorbs only `2 * ward` and the remainder
   reaches health.
5. Tagging: a damaged player is slowed (`pmove_apply_tag`) unless
   `kDamageNoTag`; knockback adds `direction * knockback` unless
   `kDamageNoKnockback`.
6. `DamageTaken` event, dummy report fields, attacker statistics,
   `GameSystem::on_damage`; at 0 health the character dies: `Kill` event,
   kill credit, `on_player_death`, respawn at `tick + respawn_time`
   (`sv_respawn_time`; -1 = never).

`DamageInfo`: amount, attacker, inflictor, hit group, `DamageType`
(Generic, Fire, Frost, Storm, Arcane, Death, Martial, Fall, Crush, Drown,
Hazard, Telefrag, OutOfBounds), item (id + 1), flags, ward penetration,
headshot multiplier (<= 0 = 4.0), self damage scale, point, direction,
knockback. `DamageResult` reports health/ward damage, absorbed, the scaled
amount, ward hit/broke, killed, applied.

### 7.2 Numbers

Health 100, ward up to 100, hit group multipliers: head 4 (per attack,
`headshot_mult`), chest 1, stomach 1.25, arms 1, legs 0.75, generic 1.
Examples (unit-tested in `damage_test.cpp`): a 36-damage Stormcaller bolt
(penetration 0.775) on a warded chest -> 27.9 health, 4.05 ward; a 28-point
Hex Wand hit on an unwarded stomach -> 35; a 65-point hit on 2 points of
ward breaks it and 61 reaches health; a self-inflicted 55-point blast at
self scale 0.45 -> 24.75; friendly fire 30 direct -> 9.9, area -> 15.

Fall damage (when `GameRules::fall_damage`): pmove computes it from the
impact speed (`pmove_fall_damage`: 0 up to `sv_fall_safe` 580 u/s, linear
up to `sv_fall_damage_scale` 100 HP at `sv_fall_fatal` 1024 u/s, lethal at
or above it); the world applies it as `Fall` damage with no ward and no
knockback, lethal falls as instant kills.

### 7.3 Hit boxes

`game/shared/hitbox.h`: Phase 1 characters have six axis-aligned boxes
(head, chest, two arms, stomach, legs) laid out inside the current hull
(standing or crouched, so ducking lowers the head), arms offset by the yaw.
`GameWorld::trace_shot(start, end, ignore, mask)` traces the world and the
hit boxes of alive characters and returns the nearest hit with its entity
and hit group (`WorldTrace`). `trace_hull` sweeps a box (projectiles with a
radius) against the world and character hulls. Animated, lag-compensated
hit boxes replace these in Phase 2 (same `HitGroup` numbering as
`gmdl::HitGroup`).

### 7.4 Area damage and knockback

`apply_radius_damage(RadiusDamage)`: every damageable entity whose bounds
meet the sphere (index order), optional line of sight from the centre to
the target's centre, linear falloff by distance to the target's bounds
(`radius_damage_falloff`), knockback applied first (so a god-mode player
still flies: rocket/fireball jumps), then damage with `kDamageArea`.
`apply_knockback(target, dir, speed)` adds velocity; more than
`sv_ground_max_vz` upward lifts the player off the ground.

## 8. Players and items

* `add_player(name, team, bot, slot)` reserves entity `1 + slot`, sets the
  player config string and spawns. Spawn points: the team's own points
  round-robin skipping occupied ones, then any other point, then the first
  point; the player is dropped to the floor (hull centre 36.03125 above it),
  gets 100 health, the sandbox loadout and forced view angles (`Spawn`
  event).
* **Items.** `ItemTable` loads `defs/items.gdf` (`item` blocks: name,
  display name, models, slot, sides, move speeds, ward points/hood,
  droppable, cost; at most 64; out-of-range values fall back with a
  warning); `load_builtin()` provides dagger, hex wand, warden wand,
  fireball staff, stormcaller staff when the file is missing. The sandbox
  loadout is fireball staff, stormcaller staff, hex wand, dagger.
  `UserCmd::item_select`: 1-8 selects inventory index - 1, 0xFF next, 0xFE
  previous, 0xFD last held, `0xE0 + ItemSlot` the first item of a slot (the
  next one of that slot when one is held; client keys 1-5 for primary, wand,
  melee, utility, Rift Seed); `inventory_select_index` is shared with client
  prediction. The held item's move speed caps pmove's `max_speed`
  (`player_max_speed`). `ItemTable::gdf_node(id)` gives Spike D the item's
  whole GDF block for its own keys. Since MVP M2/M3 an item also has
  `max_carry`, `upgrade_cost`, `kill_reward` and `seal_time` (Sealing Sigil),
  and the slot Objective (the Rift Seed).
* **Inventories and dropped items** (`gw_items.cpp`). The inventory is kept
  in slot order (primary, secondary, melee, utility, objective) with the
  spell charges in the same order. `drop` throws the held droppable item (a
  focus, a wand or the Rift Seed) as a `DroppedItem` entity (at most 96):
  it falls, bounces (restitution 0.3), slides to rest and keeps its charges.
  A living player picks it up by touching it: a primary or a wand only when
  they have none of that slot, the seed only a Covenant player (the mode's
  rules); ties go to the closest player, then the lower slot. A dead
  player's droppable items fall where they died.
* **Player actions.** Inputs that are not part of a `UserCmd` (console
  commands: `give`, `drop`, `buy`, `sell`, `ready`, `unready`) enter the
  world as `player_action(slot, action, arg)` between ticks (like
  `console_fire`), are applied at once and recorded in demos (op
  `PlayerAction`) at that point of the input stream. The world handles
  `give` (with `sv_cheats 1`; it replaces an item of the same primary,
  wand or melee slot) and `drop`; the rest goes to
  `GameSystem::on_player_action` (Sunder: [sunder.md](sunder.md)).
* **Commands.** Each executed command: item switch, pmove against the world,
  movers and the hulls of other alive characters (or noclip at 640 u/s),
  pmove events -> `Jump`, `Footstep` (surface id), `Land` (surface, hard,
  speed), `Water` events and fall damage, then touches (solid movers within
  one unit and trigger/liquid volumes, in index order; plats only for
  riders; nothing after a teleport), +use (edge-triggered eye ray, 72 units,
  doors without targetname), `GameSystem::on_player_cmd`.
* **Cheats** (`rules.cheats`, i.e. `sv_cheats 1`): noclip and god per
  player (`set_player_cheats`).

## 9. Extension points (Spike D spells, Spike C netcode, modes)

Nothing in this list needs an edit to `game/server/gw_*.cpp`:

* **GameSystem** (`game/server/game_system.h`): register a table of hooks
  (`on_map_load`, `on_map_unload`, `on_tick_begin`, `on_player_spawn`,
  `on_player_cmd`, `on_player_death`, `on_damage`, `on_tick_end`,
  `on_entity_free`) with an `order`; hooks run in (order, name) order.
  Since M2/M3 also `on_player_action` (a recorded player action the world
  does not handle itself) and `on_item_added` (an item entered an
  inventory; `fresh` items get full charges).
  At most 16 systems, global, registered between ticks. The spell system
  casts in `on_player_cmd` (the command's buttons, `fire_fraction`, the
  player's `PlayerComponent::spell` state), moves projectiles in
  `on_tick_end`, resets per-life state in `on_player_spawn`.
* **Entities**: `spawn_entity(type, classname)` / `free_entity(h)`; per
  entity `funcs(index)` think/touch/use; `EntityCore` fields replicate
  through `fill_entity_state`.
* **Projectiles**: the `projectiles()` pool (`ProjectileComponent`:
  trajectory, owner, item, spell id, expire tick, client prediction id,
  flags, radius, direct/splash damage, splash radius, penetration, 8 user
  words). The world replicates their trajectory; Spike D moves them
  (`trace_hull`) and calls `apply_damage` / `apply_radius_damage`.
* **Damage and queries**: `apply_damage`, `apply_radius_damage`,
  `apply_knockback`, `kill`, `trace_shot`, `trace_hull`,
  `entities_in_radius`, `character_hitboxes`, `in_buy_zone`,
  `nexus_site_at`.
* **Per-player spell state**: `PlayerComponent::spell` (`PlayerSpellState`,
  replicated in `PlayerState`) and `status_end_tick[]`.
* **Events and config strings**: `push_event`, `entity_event`,
  `config_strings().fx_index(...)`.
* **Netcode**: `ServerNetHook` (`sv_main.h`: `on_map_loaded`,
  `on_map_unloading`, `before_tick`, `after_tick`, `print_status`),
  `set_player_cmd` (queue), `add_player`/`remove_player`,
  `fill_entity_state`, `fill_player_state`, `events()`, config string
  serials, `state_hash()` for desync checks. A client predicts with the same
  `pmove_run` + `CollisionPmoveWorld`, the replicated `MoveVars`, the held
  item's speed (`PlayerState::item_move_speed`, `speed_scale`) and the
  movers' trajectories.
* **Determinism**: use `world.rng(a, b)` (a stream derived from the world
  seed and two keys, e.g. entity index and tick) and never global state;
  store handles; iterate in index order.

## 10. Demos (GDEM)

`game/shared/demo.h` (format, writer, reader), `game/server/sv_demo.h`
(recording and playback through `GameWorld`).

A GDEM demo records the world's inputs, not its state: the header holds the
map (name, checksum), the simulation version, tick rate, RNG seed, the
MoveVars and GameRules field bits, the item table hash and the players at
tick 0; the body holds per tick the commands each player executed (in
execution order), players joining and leaving, settings and cheat changes,
console kills, target firings, player actions and `setpos` / `setang`, and
the world state hash after the tick;
a trailer holds the tick count, the final hash and a checksum of the whole
file. All values are little-endian; the byte layout is documented at the
top of `demo.h` (opcodes 0x01 Tick, 0x02 Cmd, 0x03 AddPlayer, 0x04
RemovePlayer, 0x05 MoveVars, 0x06 Rules, 0x07 Cheats, 0x08 TickEnd, 0x09
KillPlayer, 0x0A FireTargets, 0x0B PlayerAction, 0x0C SetPose, 0xFF End).
The reader treats files as hostile
(every length, slot and count bounds-checked; unknown opcodes, version or
tick rate mismatches are clear errors; a truncated demo plays up to its last
complete tick).

Playback re-simulates: `DemoPlayback::begin` loads the map if needed,
checks the checksum and item hash, restarts the world with the recorded
settings and seed, adds the header's players and puts the world in playback
mode (exactly the recorded commands, no idle synthesis); each `step()`
applies one tick's inputs, runs the tick and compares the state hash. Any
difference is reported (`DemoPlaybackReport::mismatches`, first tick).

Server use: `record <name>` restarts the map (a demo always starts at tick
0) and writes `<userdir>/demos/<name>.gdem` (through a `.tmp` file renamed
on `stop`); `demo_verify <name>` re-simulates it in a separate world and
prints DETERMINISTIC or MISMATCH (`playdemo <name>` does the same on the
dedicated server; in the game client it plays the demo visually through the
viewer the client installs with `sv_set_demo_viewer`, see
[client.md §6](client.md#6-demos)); `demo_bot <map> <route> <seconds> <name>`
produces a bot demo headlessly (12.2).

**Client playback recipe** (timedemo / watching a demo, no networking):

```cpp
GameWorld* w = grim::mem_new<GameWorld>(grim::MemTag::Game);
grim::Array<u8> bytes(grim::MemTag::Demo);  // fs_read("demos/x.gdem")
DemoPlayback play;
GRIM_TRY(play.begin(*w, bytes.span(), cfg));  // cfg: items/surfaces/materials
while (play.step() == DemoPlayback::Step::Tick) {
    // render: fill_entity_state for every index, fill_player_state(slot)
    // for the viewed player, play w->events(); interpolate between ticks
}
play.end();
```

Rendering at a higher frame rate interpolates between the states of two
consecutive ticks (keep the previous tick's `EntityState`s). The demo stores
no camera: follow a player slot's `PlayerState`.

## 11. Bots and routes

`game/server/bot.h`, `game/shared/route.h`.

Bots are players whose `UserCmd`s come from a `BotBrain` instead of a
client; the world only knows a `bot` flag, and demos record their commands,
so playback needs no bot code. Brains are deterministic.

* **Idle** stands still. **Wander** picks a random heading every 0.5-2 s
  (±120°), strafes, hops a quarter of the time, turns around when stuck.
* **Route** follows a route: on open ground it bunny-hops with an
  autostrafe controller (in the air the view follows the velocity and the
  bot strafes perpendicular to it toward the next waypoint; when the
  waypoint is far off the velocity it turns to face it), jumps on the first
  grounded tick, runs (no hops) toward points flagged `run`/`walk`, below
  150 u/s and for 3 s after getting stuck (no 24 units of progress in 1 s);
  after 10 s without progress it skips the waypoint (logged). A waypoint is
  reached within its radius (feet height -48..+96), or when the bot passed
  it along the segment from the previous point. A looping route is joined at
  the nearest point in sight from the spawn (the bot wanders until one is);
  other routes start at their first point. Respawning restarts the route.

**Route files** `maps/<map>.route.gdf` (GDF; loaded by `sv_map` when
present):

```
route bhop {
    description "Lane 0 bunny-hop strip"
    loop        true            // default false
    item        dagger          // item to hold (default dagger)
    point  -320 -1280 0  96 run // x y z(feet) [radius 4..4096, default 48] [flags]
    point  4150 -1200 0  96
}
```

Point flags: `run`, `walk`, `jump` (jump when reached), `crouch`,
`precise`. At most 16 routes per file, 2-128 points per route.

Shipped routes: `lab_movement`: `bhop` (lane 0 east and back, looping) and
`run`; `ashford_gb`: `bhop` (mid, Nexus B courtyard, crypt, B yard,
Covenant spawn, gatehouse; the Phase 1 gate route) and `rotate` (bailey,
Warden spawn, chapel, courtyard). Both are verified on the compiled maps by
`bot_test.cpp` and `demo_bot`.

## 12. The server host and the dedicated server

`game/server/sv_main.h` owns the world, the item/surface/material tables
(loaded once by `sv_init` from `defs/*.gdf`, built-ins when missing), the
routes of the current map, the bot brains, the demo recorder and the
optional `ServerNetHook`. `apps/spellstrike_ds` is the headless executable:

```
spellstrike_ds [-basedir <dir>] [-game <dir>] [-userdir <dir>] [-content <dir>] [-dev]
               [-ticks N] [-fast] [-log <file>] [+exec server.cfg] [+map ashford_gb] [+<command> ...]
```

`-game <dir>` mounts another game directory (loose files and `*.gpk` packs)
over the base, as the client's `-game` does (freshly compiled maps for
`map_rules`); `-content <dir>` mounts a source content directory over the
base directory (route files during development); `-ticks N` exits after N loop iterations;
`-fast` runs ticks back to back (demo generation); console input is read
from stdin without blocking; `quit` or SIGINT/SIGTERM (Ctrl+C) exit. At exit
it prints the tick count, average/max and p50/p99/p99.9 tick time and the
number of ticks that allocated heap memory. `server.cfg` is not executed
automatically: pass `+exec server.cfg`.

### 12.1 Cvars

| Cvar | Default | Meaning |
|---|---|---|
| `sv_cheats` | 0 | allows noclip, god, ent_fire (`CVAR_SERVER | CVAR_REPLICATED`) |
| `sv_maxplayers` | 10 | player slots, humans and bots (1-32) |
| `hostname` | Spellstrike Server | server name |
| `sv_respawn_time` | 3 | seconds before a dead player respawns (-1 never) |
| `mp_friendlyfire` | 1 | friendly fire (scaled 0.33 direct / 0.5 area) |
| `sv_fall_damage` | 1 | fall damage |
| `sv_seed` | 0 | world RNG seed for the next map (0 = default) |
| `sv_dummy_report` | 0 | log every hit on a training dummy |

The game mode (`mp_mode`) and the Sunder `mp_*` cvars are listed in
[sunder.md](sunder.md) 2.

Movement cvars (`sv_gravity`, `sv_maxspeed`, ...) belong to pmove
(`sv_movevars`); the host copies them into the world when they change.

### 12.2 Commands

| Command | Meaning |
|---|---|
| `map <name>` | load a map (bots are kept) |
| `map_restart` | back to tick 0 keeping players |
| `status` | map, tick, timing, players |
| `bot_add [name] [idle\|wander\|<route>] [none\|covenant\|wardens]` | add a bot (route `""` = the map's first route) |
| `bot_kick <name\|slot\|all>` | remove bots |
| `bot_goto <bot> <A\|B\|rift\|x y z>` | cheat: the bot runs straight to a Nexus, the planted Rift or a point (feet position) and stays there; no path finding (walls stop it: `setpos <x y z> <bot>` first) |
| `bot_use <bot> [1\|0]` | cheat: the bot holds use standing still, with the Rift Seed in hand when it carries it: plants on a Nexus, Seals a planted Rift (no value toggles) |
| `record <name>` / `stop` | record a demo (restarts the map) / finish it |
| `playdemo <name>` | dedicated server: re-simulate and verify a demo; game client: play it ([client.md](client.md)) |
| `demo_verify <name>` | re-simulate and verify a demo (every build) |
| `demo_bot <map> <route> <seconds> <name>` | map + one route bot + record + run + verify, back to back |
| `noclip [player]`, `god [player]` | cheats (`sv_cheats 1`) |
| `setpos <x> <y> <z> [player]`, `setang <pitch> <yaw> <roll> [player]` | cheat: move a living player (velocity cleared, no telefrag) or turn its view; recorded (`GameWorld::set_player_pose`, demo op SetPose); a remote client's own player through the server |
| `kill [player]` | suicide (recorded) |
| `give <item> [player]` | cheat: adds an item by name or display name (recorded player action) |
| `drop [player]` | drops the held focus, wand or Rift Seed (recorded) |
| `buy <item> [player]`, `sell <item> [player]` | Sunder buying and sell-back (recorded; [sunder.md](sunder.md) 6) |
| `ready [player]`, `unready [player]` | Sunder warmup ready-up (recorded) |
| `reload_defs` | cheat: reloads `defs/items.gdf` into the running game (same item list, new numbers; refused while recording) |
| `ent_list [filter]` | list entities |
| `ent_fire <targetname>` | use every entity with that name (cheat, recorded) |
| `dummies` | training dummy damage reports |
| `map_rules [mvp]` | checks the loaded map against the game's map rules, pre-alpha or MVP limits, one log line per rule ([map-rules.md](map-rules.md) 3) |

Example: generate and verify the Phase 1 bunny-hop demos:

```
spellstrike_ds -basedir build/game/base -userdir build/game/user -content content -fast \
    +demo_bot ashford_gb bhop 60 bhop_ashford +demo_bot lab_movement bhop 60 bhop_lab +quit
```

## 13. Performance and memory

`GameWorld` allocates only while loading a map (entity lump parsing, brush
surfaces, collision); `run_tick`, bots, recording to a file (64 KiB staging
buffer) and playback do not allocate (checked per tick by the DS summary
and by `demo_test.cpp`). Measured on the development container (GCC -O2,
10 bots, 60 s = 3840 ticks): ashford_gb averages 0.11 ms per tick in real
time (p50 0.10 ms, p99 0.40 ms; the rare multi-millisecond maxima are
scheduler noise after the sleep between ticks) and about 0.01 ms back to
back (`-fast`, warm caches); lab_movement 0.08 ms (p99 0.52 ms). The
budget is 2 ms (PROJECT_PLAN 5.4).

## 14. Known gaps (Phase 1)

* No rotating movers (`func_rotating`, rotating doors); movers are linear.
* `func_water` currents and `prop_static` collision are not implemented.
* Trigger effects (push, teleport) are server-only: clients see the result
  through `kEfTeleport` and forced angles, not predicted.
* Hit boxes are static AABBs per hull, not animated or lag-compensated.
* The portcullis opens `open_delay` after map start; Sunder's freeze time
  will drive it from the rules module (`mover_open`).
* No telefrag on spawn: an occupied point is skipped, and when all are
  occupied players may overlap until they move.
* Brush surfaces are a heuristic (5.5) until the map compiler writes them.
* Route bots have no path finding: routes must be drawn so consecutive
  points are reachable by running/jumping in a straight line.
