# Minions: the Grave Bell's Skeletons (MVP M8)

| | |
|---|---|
| **Status** | Implemented in MVP M8 (the Grave Bell and its Skeletons). The Necromancer's Thrall and its own Skeleton are Phase 4 ([archetypes.md §5](archetypes.md#5-necromancer)) |
| **Inputs** | [PROJECT_PLAN §9.11](../PROJECT_PLAN.md) (minions), §11.1 (their state machine, caps and budget), [utilities.md](utilities.md) (the Grave Bell) |
| **Code** | `game/server/minion_defs.{h,cpp}` (definitions), `game/server/sv_minions.{h,cpp}` (the `minions` GameSystem), `game/server/sv_thrown.cpp` (the bell goes off), `game/server/sv_sunder.cpp` (rewards, the round's end) |

A minion is a small server-driven character a utility raises. The only one in
the MVP is the **Skeleton**: the Grave Bell (`grave_bell`, 500 gold, both
sides) raises two where it comes to rest; they walk on along the throw, fight
the enemy players they see and fall apart after 20 s.

## 1. Definitions

Minions are `minion` blocks of `content/defs/items.gdf` (checked by
`defs/defschema.gdf`); the item that raises them names one in its cast's
`summon { minion skeleton count 2 lifetime 20 advance 1500 }`. A built-in
copy is used when the file is missing; a unit test keeps the two equal.

| Key | Skeleton | Meaning |
|---|---|---|
| `health` | 60 | any headshot kills, whatever the damage |
| `move_speed` | 230 | u/s |
| `damage`, `attack_interval` | 20, 1.0 s | per swing |
| `attack_range` | 64 | reach past its hull's edge |
| `windup` | 0.4 s | the telegraph before a swing lands |
| `sight_range` | 600 | enemies it sees and engages |
| `advance` | 1,500 | walking units along the throw before it guards |
| `rise_time` | 1.0 s | standing up before it acts |
| `think_rate` | 10 | decisions per second |
| `cap_per_team` | 4 | alive per team; raising one more collapses the oldest |
| `kill_reward`, `owner_kill_reward` | 50, 300 | gold for destroying one; the summoning item's kill reward for what it kills |
| `model`, `rise_sound`, `swing_sound`, `death_sound` | | cosmetics |

At most **10 minions** are alive across both teams (`kMaxMinionsAlive`).

## 2. Raising

When a thrown item with a `summon` goes off, `sv_minions_summon` raises
`count` minions side by side (40 u apart, across the throw) at the point,
each a character entity (`EntityType::Minion`, `MinionComponent`) of the
thrower's team, owned by the thrower. Their route: up to `advance` walking
units along the throw's horizontal direction, straight along the navmesh while
that is clear, else a path toward the point the throw points at, cut at that
length. **On a map without a navmesh** they walk straight along the throw
until their hull meets a wall.

## 3. The state machine

Decisions at `think_rate` (staggered by entity index); movement every tick,
with pmove and a command the minion makes itself (so stairs, slopes and
other characters work as for players).

| State | What it does | Leaves for |
|---|---|---|
| Rise | stands for `rise_time` (animation `rise`) | Advance |
| Advance | walks its route; slower than 16 u/s for a second: re-plans; steps aside for a teammate (below) | Engage (an enemy in sight), Guard (route's end) |
| Engage | walks at the nearest living enemy player it sees (re-planned every second); within reach starts a swing: `windup`, then the swing lands if the target is still within 1.25 × reach (backpedalling dodges it); one swing per `attack_interval` | Guard (no target in sight for 2 s) |
| Guard | stands at its route's end, looking along the throw; steps aside for a teammate (below) and guards where it stepped to | Engage |
| Collapse | killed, lifetime over, or (Sunder) the round left Live / RiftPlanted: not solid, lies 1.5 s, removed | — |

**Making way.** A minion that advances or guards (not one that fights)
steps aside for a teammate who walks into it: a living player of its team
within 44 u of it (between centres; 64 u in height) whose command walks at
it (within 60°) for a quarter second in a row. It then walks for a second
to the right of the teammate's way, else to the left (48 u clear of walls),
else straight away from the teammate. A guarding minion then guards where
it stands: back on its spot it would block the way again; an advancing one
walks on to its route's end. An enemy in sight ends the yield (it engages).
Bodies block teammates in this game, and a Skeleton guarding a doorway held
a bot behind it for 10 s in the headless bot matches (`docs/design/bots.md`
§5); human players walking into their own Skeletons get the same courtesy.
The teammate's command is read on the server (`PlayerComponent::last_cmd`),
so humans and bots are treated alike.

Sight is a clear line from its eye to the enemy's eye or feet, blocked by the
world, fog and Arcane Barriers (`sv_vision_blocked`); noclip players are not
seen. Damage it deals is credited to its owner with the summoning item (so
the owner gets that item's kill reward).

## 4. Damage, rewards, rounds

Minions are characters for every weapon: hit boxes (the blockout's), lag
compensation, splash and status effects. Any headshot kills one; body hits
take health with no ward. A Hex Mark bolt is absorbed by a minion. In Sunder
the enemy who destroys one earns its `kill_reward` (50); `clear_round_entities`
removes every minion when a round restarts, and the minions of a round that
ended collapse.

## 5. Clients

Minions are ordinary entities in snapshots (model, animation sequence = the
state, a cycle of 255 while winding up a swing). The client draws them with
the character model in the undead tint (Death green, distinct from both team
colours), names them "Skeleton", shows them on the radar and predicts against
their boxes.

## 6. Budget

PROJECT_PLAN §11.1: 0.3 ms per server tick with the minions at their cap.
The system keeps wall-clock stats (`sv_minion_timing`), and `grim_bench`
measures a world tick with 8 Skeletons (both teams' caps) engaging and
swinging against the same tick without them (`server/world_tick_8_minions`
and `server/world_tick_4_players`, [tests/bench/README.md](../../tests/bench/README.md)):
about 0.044 ms on the dev VM (informational; the gate is the hardware lab).

## 7. Tests

`tests/unit/bots/minion_test.cpp` (the definitions and the built-in copy;
rise, advance and guard; walking straight without a navmesh; engaging, the
wind-up and dodging it; stepping aside for a teammate who walks into one,
and not for one who only stands by; headshots and body hits; the caps and the lifetime;
fog; Sunder rewards and the round's end); the replay scenario `minions`
([tests/golden/replay/README.md](../../tests/golden/replay/README.md)); the
bots' Grave Bell throw (`tests/unit/bots/bot_signature_test.cpp`).
