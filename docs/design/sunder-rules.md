# Sunder rules

| | |
|---|---|
| **Status** | Phase 0 paper design, v1 (2026-12-14). Implemented in Phase 3 (`game/server` rules module) |
| **Owners** | Game designer (systems); gameplay engineer (rules and Rift Seed); network engineer (tick ordering, relevancy) |
| **Inputs** | [PROJECT_PLAN §9.1–9.3](../PROJECT_PLAN.md#93-sunder-rules), §9.11 (minions), §9.12 (economy), §8 (netcode), appendix A |
| **Related** | [economy.md](economy.md), [modes.md](modes.md), [archetypes.md](archetypes.md) |

This is the complete rule set for **Sunder**, the flagship 5v5 mode: the
match and round state machine, every timer in seconds and in ticks, the Rift
Seed's life cycle, the exact order in which the server evaluates the end of a
round within one tick, and the rulings for the edge cases that the plan leaves
open. Cvars marked *(new)* do not exist in PROJECT_PLAN appendix A yet; they
are proposed here.

## 1. Vocabulary

| Term | Meaning |
|---|---|
| Covenant | Ashen Covenant, the attackers. They carry and plant the Rift Seed. |
| Wardens | Lantern Wardens, the defenders. They prevent the plant or Seal the planted seed. |
| Nexus | A Ley Nexus site: a `func_nexus` volume (A or B), point contents `kContentsNexus`. |
| Plant | 3.2 s channel that turns the carried Rift Seed into a planted Rift. |
| Seal | 10 s channel (5 s with a Sealing Sigil) that defuses the planted Rift. |
| Eruption | The planted Rift exploding 40 s after the plant. |
| Live | The part of a round in which players fight, after freeze time. |
| Channel | A held action that roots the player and completes after a duration (plant, Seal). |
| Tick | One server simulation step; 64 Hz by default (128 Hz option), see [ADR-0006](../adr/ADR-0006-fixed-tick-simulation.md). |

## 2. Match flow

```mermaid
stateDiagram-v2
    [*] --> Warmup
    Warmup --> Countdown: all players ready (competitive) or warmup timer ends (casual)
    Countdown --> Warmup: a player un-readies
    Countdown --> FreezeTime: countdown ends, match reset (round 1)
    FreezeTime --> Live: freeze timer ends
    Live --> RiftPlanted: plant completes
    Live --> RoundEnd: a team is eliminated, or the round timer expires (Wardens win)
    RiftPlanted --> RoundEnd: Seal completes (Wardens), Wardens eliminated (Covenant), eruption (Covenant)
    RoundEnd --> FreezeTime: next round of the same half
    RoundEnd --> Halftime: after round 12
    Halftime --> FreezeTime: sides swap, economy resets (round 13, pistol)
    RoundEnd --> OvertimeIntro: 12-12 after round 24, or 3-3 inside an overtime
    OvertimeIntro --> FreezeTime: 10,000 gold each, MR3 halves
    RoundEnd --> MatchEnd: a team reaches its target score
    MatchEnd --> [*]
```

A **pause** (technical or tactical) is not a state of its own: it extends the
current FreezeTime and can only start at the beginning of one (section 9.3).

### 2.1 Phase rules

| Phase | Duration | Move | Cast and damage | Buy | Objective | Respawn | Notes |
|---|---|---|---|---|---|---|---|
| Warmup | `mp_warmup_time` | yes | yes | anywhere, free gold | none (no Rift Seed) | after 1.5 s | Archetype and team changes allowed |
| Countdown | 10 s | yes | **no** | no | none | — | Any `unready` cancels |
| FreezeTime | 15 s | **no** (look only) | no | in buy zone | — | everyone spawns at its start | Rift Seed assigned |
| Live | 1:55 | yes | yes | in buy zone for the first 20 s | plant | no | |
| RiftPlanted | 40 s | yes | yes | no | Seal | no | Round timer replaced by the Rift timer |
| RoundEnd | 7 s | yes | yes (no objective) | no | none | no | Kills still count; minions collapse at its start |
| Halftime | 20 s *(new)* | no | no | no | — | — | Archetype changes; sides swap at its end |
| OvertimeIntro | 15 s *(new)* | no | no | no | — | — | Archetype changes |
| MatchEnd | 15 s *(new)* | yes | no | no | — | — | Scoreboard, MVP, demo stop, then map change |

### 2.2 Score and format

* **Regulation: MR12.** At most 24 rounds; the first team to win **13** wins
  the match immediately (`mp_maxrounds 24`, `mp_match_can_clinch 1`).
* **Halftime** after round 12: sides swap, gold resets to 800, equipment is
  cleared and the loss level resets (section 7).
* **Overtime** at 12–12 when `mp_overtime_enable 1` (competitive default): MR3
  halves with 10,000 gold. The first team to win **4 rounds of an overtime**
  wins the match (final scores 16–x, 19–x, …). At 3–3 another overtime starts.
  With `mp_overtime_enable 0` (casual), 12–12 is a draw.
* Round 1, round 13 and the first round of each overtime half are pistol or
  reset rounds: everyone starts with only the default wand and Dagger.

## 3. Timers

### 3.1 Durations in ticks

Every rule timer is stored and compared in **ticks**, never in floating-point
seconds. Durations convert with `ticks = ceil(seconds × tick_rate)` (computed
once when the cvar changes). The HUD shows `ceil(remaining_ticks / tick_rate)`
seconds.

| Timer | Seconds | Ticks at 64 Hz | Ticks at 128 Hz | Cvar |
|---|---:|---:|---:|---|
| Freeze time | 15 | 960 | 1,920 | `mp_freezetime` |
| Buy window after freeze ends | 20 | 1,280 | 2,560 | `mp_buytime` |
| Round time | 115 | 7,360 | 14,720 | `mp_roundtime` |
| Plant channel | 3.2 | **205** (3.203 s) | **410** | `mp_plant_time` *(new)* |
| Rift timer | 40 | 2,560 | 5,120 | `mp_rift_timer` |
| Seal channel, no Sigil | 10 | 640 | 1,280 | `mp_seal_time` *(new)* |
| Seal channel, with Sigil | 5 | 320 | 640 | `mp_seal_time_sigil` *(new)* |
| Seal checkpoint | 50% | 320 progress units | 640 units | `mp_seal_checkpoint` *(new)*, 0.5 |
| Round-end delay | 7 | 448 | 896 | `mp_round_restart_delay` *(new)* |
| Halftime | 20 | 1,280 | 2,560 | `mp_halftime_duration` *(new)* |
| Match countdown | 10 | 640 | 1,280 | `mp_match_countdown` *(new)* |
| Seed re-pickup lock after a manual drop | 1.0 | 64 | 128 | `mp_seed_pickup_delay` *(new)* |
| Seed safe-position sampling | 0.5 | 32 | 64 | — |

### 3.2 Buying

* Buying is allowed during FreezeTime and for `mp_buytime` seconds after Live
  starts, only while the player's origin is inside a `func_buyzone` of their
  team (point contents `kContentsBuyZone`) and the player is alive.
* The server validates every purchase (phase, zone, gold, carry limits,
  side-exclusive items, archetype discounts) and replies on the reliable
  channel; the client never predicts gold.
* **Refunds** *(new, `mp_buy_refund 1`)*: an item bought this round is sold back
  at full price with the buy-menu "sell" action, while still inside the buy zone
  during FreezeTime, unless it was dropped, picked up by someone else or used.
* **Drops:** foci and wands can be dropped for teammates at any time (`drop`).
  The dropped item keeps its charges. A picked-up item's kill reward goes to
  whoever holds it.

## 4. The Rift Seed

### 4.1 Assignment

At the start of every FreezeTime one Covenant player receives the Rift Seed,
chosen uniformly at random from the connected Covenant players (humans and
bots). Players flagged AFK for the whole previous round are skipped when anyone
else is available. The choice uses the match RNG stream keyed by the round
number, so demos and server logs reproduce it.

### 4.2 Carrying, dropping and picking up

* The seed occupies its own item slot (`slot5`). Carrying it does not change
  movement speed. It glows faintly on the carrier's model and appears on the
  attackers' radar.
* **On death** the seed drops at the carrier's death position with a small
  upward toss. **Manually** (`drop` with the seed selected) it is thrown
  forward at 250 u/s plus 50 u/s upward.
* A dropped seed is a `DroppedItem` entity with simple physics: it bounces off
  the world (restitution 0.3), slides with friction and comes to rest. It never
  rests inside a player clip, liquid volume or sky.
* **Pickup** is automatic for any living Covenant player whose hull touches the
  seed's bounds (16 × 16 × 16, expanded by 8 u). The player who dropped it
  manually cannot pick it up for 1.0 s. When two attackers touch it on the same
  tick, the one whose origin is closer wins; ties go to the lower player slot.
* Wardens, minions, familiars (Hawk) and dead players can never pick it up.

### 4.3 Visibility

| Viewer | Carried seed | Dropped seed | Planted Rift |
|---|---|---|---|
| Covenant | Always on radar and HUD | Always on radar, HUD marker through walls | Always |
| Wardens | Only when the carrier is visible; the glow helps | Only when spotted (line of sight from a Warden; server-computed, like radar spotting) | Always: large dynamic light, map-wide pulse audio, HUD icon |

The relevancy rules ([§8.8](../PROJECT_PLAN.md#88-relevancy-and-anti-wallhack-fog-of-war))
send the seed to attackers always, and to defenders only under the conditions
above.

### 4.4 Out of bounds and hazards

The seed is **returned** to its last safe position when it:

* touches a `trigger_hurt` that deals ≥ 100 damage per second, or lava or slime contents;
* falls below the map's kill height (`info_map_params`) or leaves the world bounds;
* comes to rest inside a `trigger_seed_reset` volume *(new FGD entity)*, which
  mappers place over roofs and other places players cannot reach;
* has not come to rest within 10 s of being dropped.

The **safe position** is sampled every 0.5 s while a grounded attacker carries
the seed on a walkable surface outside any hazard. If there is none, the seed
returns to the map's `info_seed_reset` point *(new)* or the first
`info_player_covenant`. A return plays an attacker-only announcement and moves
the radar marker. Water is not a hazard: a seed dropped in water sinks to the
bottom and can be picked up by swimming to it.

### 4.5 Planting

**Start conditions** (all must hold): the player is a living Covenant player,
the seed is the active item, the player holds the cast or use key, is on the
ground (not on a ladder, not swimming, not standing on a mover), is not
channelling anything else, is not raising the Bulwark or piloting the Hawk, and
the seed position (the player's feet) is inside a `func_nexus` volume.

**During the channel** (205 ticks at 64 Hz): the player is rooted (movement
input is ignored, looking around is allowed), cannot cast or switch items, and
plays the audible plant chant (heard by everyone in range, never culled). The
HUD shows a progress bar to the planter and, if they are in view, to enemies
who can see them.

**The channel is cancelled** (progress resets to 0, no checkpoint) when the
planter:

* dies, disconnects or releases the key;
* becomes airborne or is displaced more than 8 u from where the channel
  started (knockback from Gale, Shield Bash, Fireball splash, including their
  own Fireball);
* leaves the Nexus volume, switches items, casts, or starts a Blink;
* **takes damage from an enemy source** (player, minion, area field,
  explosion), when `mp_channel_interrupt_on_damage 1` *(new, default 1)*.
  Friendly fire and self-damage never interrupt a channel (anti-griefing).

Status effects without damage (Blind, Chill, Marked, Revealed) do not cancel
a channel.

**Completion:** the seed becomes a planted Rift entity at the planter's feet;
the phase becomes RiftPlanted; the Rift timer replaces the remaining round
time; the planter receives +300 gold; a large pulsing dynamic light (radius
400) and map-wide audio start.

### 4.6 The planted Rift

* The Rift erupts `mp_rift_timer` (2,560 ticks) after the plant tick unless
  Sealed. The pulse audio quickens toward the end: pulse interval
  `0.15 + 0.85 × remaining / 40` seconds, then a continuous tone in the last
  second. The HUD shows a pulsing Rift icon; the numeric countdown is hidden on
  competitive servers (`mp_rift_timer_hud 0` *(new)*) and shown in casual play.
* **Eruption** ends the round as a Covenant win (section 5). After the result is
  recorded, the eruption damages every player within `mp_rift_radius` (1,500 u,
  *new*): `500 × (1 − distance / 1,500)`, ignoring wards and walls. These deaths
  are world deaths (no reward) and cost the victims their equipment, so
  Wardens who cannot Seal in time must run to save their gear.
* An Arcane Barrier may not be raised so that it intersects the Rift's use
  cylinder (radius 48 u, height 72 u), so neither side can wall off the Seal.

### 4.7 Sealing

**Start conditions:** a living Warden on the ground, within 64 u of the Rift
(horizontal distance from origin) with an unobstructed trace from eye to the
Rift's centre, holding the use key, not channelling anything else, not raising
the Bulwark or piloting the Hawk, and no other Warden currently sealing.

**Progress** is an integer counter shared by the team for this Rift:

* Total units = `mp_seal_time × tick_rate` (640 at 64 Hz). Each tick of
  sealing adds **1 unit**, or **2 units** if the sealer carries a Sealing Sigil.
  A Sigil sealer finishes a fresh Seal in 320 ticks (5 s) and continues another
  player's partial Seal at double speed.
* The **checkpoint** is `total × mp_seal_checkpoint` = 320 units. When a Seal is
  cancelled, progress drops to 320 if it had reached 320, otherwise to 0.

**During the channel** the sealer is rooted (look only), cannot cast or switch
items, and plays the Seal chant (map-wide, never culled).

**The channel is cancelled** under the same conditions as a plant (death,
disconnect, key release, airborne or displaced more than 8 u, item switch,
cast, Blink, enemy damage when the cvar is on), and also when the sealer moves
out of range or loses the trace to the Rift.

**Completion** (progress reaches the total) ends the round as a Wardens win by
Seal; the sealer receives +300 gold.

The **Sealing Sigil** is Wardens-only equipment (400 gold). It is kept by
survivors, dropped on death, and can be picked up by any Warden.

## 5. End-of-round evaluation: tick order

The server runs one canonical pipeline per tick. Its order is part of the rules:
it decides every tie, and the rules module's unit tests lock it.

| Step | Work | Notes |
|---|---|---|
| 1. Connections | Apply disconnects, reconnects and joins queued since the last tick. | A disconnected player is removed now and counts as dead from this tick (section 9). |
| 2. Commands and movement | For each player in ascending slot order: run the queued `UserCmd`s (pmove, item switches, buy requests), then dropped-item physics, seed pickups and seed returns. | Casts are validated against the state at the **start** of the tick and queued, not executed. |
| 3. Combat | Resolve every queued cast and every continuing effect (projectiles, fields, explosions, beams, minion attacks) against the start-of-tick world, with lag compensation. Damage events are applied in canonical order (event time within the tick, then source entity index). A player whose health reaches 0 dies **at the end of this step**. | Casts from two players in the same tick all resolve, so **trades are possible**. The client-reported `fire_fraction` only orders kill credit, never who survives (it is client-supplied). |
| 4. Channels | For the planter and the sealer: apply cancellation rules (dead, released, displaced, damaged this tick, …), otherwise add progress and detect completion. | A player killed in step 3 cannot complete a channel in step 4. |
| 5. Objectives | Plant complete → RiftPlanted, Rift end tick = now + 2,560, +300 to the planter. Seal complete → **round result: Wardens, Seal** (+300 to the sealer). | Plant completion is not a round end. |
| 6. Eliminations | If no round result yet: Covenant all dead and no Rift planted → **Wardens, elimination**. Wardens all dead → **Covenant, elimination** (whether or not the Rift is planted). Both teams all dead → **Wardens** if no Rift is planted, **Covenant** if it is. Covenant all dead after the plant → no result (the Wardens must still Seal). | Minions and familiars never count as living players. |
| 7. Timers | If no round result yet: Live and the round timer has expired → **Wardens, time**. RiftPlanted and the Rift end tick reached → **Covenant, eruption**. | |
| 8. Round end | If a result was recorded: pay round income ([economy.md §2](economy.md#2-rules)), enter RoundEnd for 448 ticks, collapse all minions, apply the eruption blast if any. | The result tick and reason go into the server log and demo. |
| 9. Snapshot | Build and send snapshots. | |

### 5.1 Same-tick rulings

| Situation on one tick | Ruling | Why |
|---|---|---|
| Plant completes on the tick the round timer expires | **The plant counts**; the Rift timer starts | Channels (step 4–5) resolve before timers (step 7) |
| Seal completes on the eruption tick | **Wardens win** (Seal) | Channels before timers |
| The sealer is killed on the tick the Seal would complete | **Seal fails** | Deaths (step 3) before channels (step 4) |
| The planter is killed on the tick the plant would complete | **Plant fails**; the seed drops | Same |
| Last two players trade kills (one per team), no plant | **Wardens win** (elimination) | Both teams eliminated without a plant: the attack failed |
| Last two players trade kills, Rift planted | **Covenant wins** (elimination) | Nobody is left to Seal |
| Last Warden dies on the round-timer expiry tick, no plant | **Covenant wins** (elimination) | Eliminations before timers |
| Wardens eliminated on the eruption tick | **Covenant wins by elimination** (3,250, not 3,500) | Eliminations before timers |
| Plant completes on the tick the last Warden dies | **Covenant wins by elimination after the plant** (3,250 each, +300 to the planter) | Plant (step 5) before eliminations (step 6) |
| Covenant eliminated after the plant | **Round continues** | The Wardens must still Seal |
| Last Covenant player dies while the Rift is planted, then time runs out | **Covenant wins by eruption** | A planted Rift does not need living attackers |

## 6. Edge cases

| Case | Ruling |
|---|---|
| Plant started at 0:01 and still channelling at 0:00 | Round ends at expiry (Wardens, time) unless the plant completes on that exact tick (5.1). The HUD warns the planter when the remaining time is shorter than the channel. |
| Seed carrier disconnects | The seed drops at their position on step 1 of the next tick (normal drop rules). |
| Seed falls into lava or an unreachable area | Returned to its last safe position (4.4). |
| No living attacker can reach the seed | Nothing special: the round ends by time or elimination. |
| All attackers dead, seed dropped, Wardens alive | Wardens win by elimination immediately. |
| Minion damages the planter or sealer | Cancels the channel (enemy damage). The seal keeps its checkpoint. Minions themselves can never plant, Seal or pick up items. |
| Teammate damages the planter or sealer | Does not cancel the channel. |
| Planter knocked out of the Nexus by their own Fireball | Cancelled (displacement rule). |
| Sealer is Blinded by a Sunburst | Not cancelled; the sealer keeps sealing blind. |
| Arcane Barrier raised on top of the planted Rift | Refused (4.6); the Wizard keeps the charge. |
| Barrier raised onto players | Refused if it would intersect any player or minion hull; the charge is kept. |
| Mage Blinks while channelling | Not possible: starting a Blink cancels the channel first. Blinking with the seed is allowed. |
| Archer pilots the Hawk while carrying the seed | Allowed; the body stays put and can be killed (the seed drops). The Hawk cannot pick up, plant or Seal. |
| Knight raises the Bulwark | Cannot plant or Seal while the shield is up. |
| Necromancer raises a Thrall during RoundEnd | Not possible: minions collapse at RoundEnd and signatures are disabled until the next round. |
| Two Wardens press use on the Rift | The first one (lower slot on a tie) seals; the second gets a "Seal in progress" message. |
| A sealer with a Sigil takes over a partial Seal | Progress continues at 2 units per tick from the shared counter. |
| Round ends while a player is mid-air over a pit | Normal physics continue during RoundEnd; deaths during RoundEnd cost equipment. |
| Kill during RoundEnd | Counts for stats and pays its kill reward ([economy.md §2.1](economy.md#21-income)). No objective actions. |
| A player is killed by the eruption | World death, no reward; equipment lost. |
| Fall or self-inflicted death | No reward unless an enemy damaged the victim within 5 s ([economy.md §2.1](economy.md#21-income)). |
| Team kill | See section 8. |
| Server tick rate is 128 | All tick counts double (3.1); behaviour is otherwise identical. |

## 7. Halftime and overtime

* **Halftime** (after round 12's RoundEnd): 20 s. Players may change archetype
  (§9.5). At its end the teams swap sides; every player's gold is set to 800,
  equipment and corpses are cleared, the loss level resets to 0 and round 13
  starts with FreezeTime. Scores are kept.
* **Overtime** (12–12 after round 24, `mp_overtime_enable 1`): a 15 s
  OvertimeIntro with archetype changes, then MR3 halves. Gold is set to
  `mp_overtime_startmoney` (10,000) at the start of **each** overtime half,
  equipment is cleared and the loss level resets. Teams **keep the sides they
  played in round 24** for the first overtime half and swap after its third
  round (`mp_overtime_swap_at_start 0` *(new)*). The first team to win four
  rounds of the overtime wins the match; 3–3 starts another overtime
  (`mp_overtime_limit 0` = unlimited; tournaments may set a limit and their own
  tiebreaker).

## 8. Team damage and team kills

* Friendly fire is on: **33%** of direct damage (hitscan, projectiles, cones,
  beams, melee) and **50%** of area and utility damage (splash, fields,
  explosions) (`mp_friendlyfire 1`, §9.3). Self-damage is full (Fireball
  jumping costs about 25 HP, §7.7).
* Sunburst blinds everyone with line of sight, teammates and the thrower
  included; blindness is not scaled by friendly fire.
* **A team kill** pays no reward, costs the killer **300 gold**
  (`mp_tkpenalty_gold 300` *(new)*) and counts −1 on their scoreboard.
* `mp_autokick_tk 3` *(new)*: a player with three team kills in one match is
  kicked (competitive) or vote-kick-flagged (casual).
* `mp_tkpunish` *(new)*: 1 in casual (a player who team-killed is slain at the
  start of the next Live phase), 0 in competitive (leagues handle it).
* Team damage never cancels a channel (4.5).

## 9. Disconnects, reconnects, abandons and pauses

### 9.1 Disconnects

* A player who disconnects is removed on step 1 of the next tick. They count as
  dead for eliminations; everything they carried drops (foci, wands, the seed,
  the Sigil); any channel is cancelled; no kill credit is given.
* Their gold, score and archetype are kept for `mp_reconnect_timeout` *(new,
  300 s)*. A player who reconnects during a round joins as a dead spectator and
  spawns at the next FreezeTime with their saved gold; equipment is not restored.

### 9.2 Abandons

* A player who does not return within the timeout, or leaves by choice in a
  competitive match, is marked **abandoned**.
* Competitive: the match continues short-handed. After an abandon, the
  short-handed team may surrender by unanimous team vote
  (`mp_surrender_vote 1` *(new)*), which ends the match as a loss.
* Casual: a bot takes the slot at the next FreezeTime (`mp_bot_fill_abandon 1`
  *(new)*) with the abandoned player's gold.
* If every player of one team is disconnected for 60 s
  (`mp_team_absent_timeout` *(new)*), the other team wins by forfeit.

### 9.3 Pauses

* **Technical pause** (`mp_pause_on_disconnect 1` *(new)* in competitive):
  requested automatically when a player disconnects, or by an admin or team
  captain; it starts at the beginning of the next FreezeTime and lasts until both
  teams un-pause, up to a total of 600 s per team (`mp_tech_pause_budget`
  *(new)*).
* **Tactical timeout:** each team may call `mp_team_timeout_max 2` *(new)*
  timeouts of 30 s per regulation, plus one per overtime. They start at the
  next FreezeTime.
* A pause never interrupts a Live round: server time, Rift timers and channels
  never stop mid-round.

## 10. Warmup, ready-up and match start

Use `jointeam covenant`, `jointeam wardens` or `jointeam auto` before the first playable spawn or during warmup. Auto follows the larger group of the other humans if there is room; with as many on both sides, or nobody else yet, the player stays on the side the server assigned. The server records the resolved side for replay. With no choice the server uses mp_humanteam.

* **Warmup:** players respawn 1.5 s after death at a random spawn of their team,
  receive 16,000 gold on every spawn, can buy anywhere at any time, and can
  change team (within `mp_limitteams`) and archetype freely. There is no Rift
  Seed and no economy; kills are not recorded.
* **Casual:** warmup lasts `mp_warmup_time` (60 s) or until the server is full,
  then the countdown starts.
* **Competitive:** warmup lasts until every rostered player has typed `ready`
  (or pressed the ready button). `unready` withdraws. An admin can force the
  start (`rcon mp_force_start` *(new)*). When everyone is ready, a 10 s countdown
  runs; any `unready` returns to warmup.
* **Side selection:** by default team 1 (the first-listed team) starts as the
  Covenant. An optional **knife round** (`mp_knife_round 1` *(new)*) plays one
  Dagger-only round with no economy; the winners vote for their starting side
  (15 s; no vote keeps the current sides).
* **Match start:** a full match reset (entities, corpses, decals, scores,
  gold 800, loss levels 0), then round 1's FreezeTime. Demo recording starts.

## 11. Spectating

| Viewer | Allowed views | Notes |
|---|---|---|
| Dead player, competitive (`mp_forcecamera 1`) | Living teammates, first person only | No free camera, no third person, no enemy views. A 2 s death cam first shows where they died and their killer's position at the moment of death. When no teammate is alive the view holds on the last teammate's death position. |
| Dead player, casual (`mp_forcecamera 0`) | Any player, first or third person, free camera | |
| Dead player's voice and text | Team channel only; dead players can talk to living teammates (`sv_deadtalk 1` *(new)*) | Leagues may set 0. |
| Server spectator, competitive | Admins and casters only (`sv_spectator_password` *(new)*) | Live server spectators see everything, so public spectating goes through the delayed Seer Relay (Phase 4–5, default 90 s delay). |
| Server spectator, casual | Anyone; free camera; both teams' gold visible | Gold is never shown to players of the other team. |

Spectator data follows the same relevancy rules as the watched player
([§8.8](../PROJECT_PLAN.md#88-relevancy-and-anti-wallhack-fog-of-war)): a
dead player watching a teammate receives exactly what that teammate could know.

## 12. Cvar summary

Existing (PROJECT_PLAN appendix A): `mp_roundtime 115`, `mp_freezetime 15`,
`mp_buytime 20`, `mp_rift_timer 40`, `mp_maxrounds 24`, `mp_startmoney 800`,
`mp_maxmoney 16000`, `mp_friendlyfire 1`, `mp_archetypes 1`,
`mp_archetype_limit 2`.

New in this document (all server cvars, competitive defaults first):

| Cvar | Default | Purpose |
|---|---|---|
| `mp_plant_time` | 3.2 | Plant channel (s) |
| `mp_seal_time` / `mp_seal_time_sigil` | 10 / 5 | Seal channel (s) |
| `mp_seal_checkpoint` | 0.5 | Seal progress kept after an interruption (fraction) |
| `mp_channel_interrupt_on_damage` | 1 | Enemy damage cancels plant and Seal channels |
| `mp_round_restart_delay` | 7 | RoundEnd duration (s) |
| `mp_halftime_duration` | 20 | Halftime (s) |
| `mp_overtime_enable` / `mp_overtime_maxrounds` / `mp_overtime_startmoney` / `mp_overtime_limit` / `mp_overtime_swap_at_start` | 1 / 6 / 10000 / 0 / 0 | Overtime format |
| `mp_match_can_clinch` | 1 | End the match when a team reaches its target |
| `mp_rift_radius` | 1500 | Eruption blast radius (u) |
| `mp_rift_timer_hud` | 0 | Show the numeric Rift countdown |
| `mp_seed_pickup_delay` | 1.0 | Re-pickup lock after a manual drop (s) |
| `mp_buy_refund` | 1 | Sell-back during FreezeTime |
| `mp_tkpenalty_gold` / `mp_autokick_tk` / `mp_tkpunish` | 300 / 3 / 0 | Team-kill handling |
| `mp_reconnect_timeout` / `mp_team_absent_timeout` | 300 / 60 | Disconnect handling (s) |
| `mp_pause_on_disconnect` / `mp_tech_pause_budget` / `mp_team_timeout_max` | 1 / 600 / 2 | Pauses |
| `mp_surrender_vote` / `mp_bot_fill_abandon` | 1 / 0 | Abandons (casual: bot fill 1) |
| `mp_warmup_time` / `mp_match_countdown` / `mp_knife_round` | 0 (until ready) / 10 / 0 | Match start |
| `mp_forcecamera` / `sv_deadtalk` | 1 / 1 | Spectating and voice |
| `mp_starting_loss_level` | 0 | Loss level at the start of each half ([economy.md](economy.md#7-anti-snowball-analysis)) |

## 13. Implementation notes (`game/server`)

The implementation (MVP M3) is described in [sunder.md](sunder.md); its
`SunderState` is the structure below with the score kept per side (swapped
at halftime) and the Seal progress in units.

* The rules module owns one `RoundState` value per match. Everything in it is
  ticks, integers and entity handles, so it can be serialized into demos and
  compared in tests:

```cpp
enum class MatchPhase : uint8_t {
    Warmup, Countdown, FreezeTime, Live, RiftPlanted, RoundEnd, Halftime, OvertimeIntro, MatchEnd
};
enum class RoundEndReason : uint8_t { None, Elimination, Time, Eruption, Seal };

struct RoundState {
    MatchPhase     phase;
    uint32_t       phase_end_tick;       // FreezeTime, RoundEnd, Halftime, ... end
    uint32_t       live_end_tick;        // round timer (Live only)
    uint32_t       rift_end_tick;        // eruption tick (RiftPlanted only)
    uint16_t       round_number;         // 1-based, continues through overtime
    uint8_t        overtime_index;       // 0 = regulation
    uint8_t        score[2];             // per team (not per side)
    uint8_t        loss_level[2];
    EntityHandle   seed;                 // carried, dropped or planted Rift entity
    EntityHandle   planter, sealer;      // channelling players, or none
    uint16_t       plant_progress;       // ticks
    uint16_t       seal_progress;        // units (1 per tick, 2 with a Sigil)
    RoundEndReason result;
    uint8_t        winner;               // team index
    uint32_t       result_tick;
};
```

* The pipeline in section 5 is one function per step, called in order by the
  server tick; no step may reorder events of another.
* Unit tests (doctest, `tests/unit/game/`) must cover every row of 5.1 and of
  section 6 by building a world state, scripting one tick and asserting the
  result, including: plant at expiry, Seal at eruption, sealer death on the
  completion tick, trade kills before and after the plant, checkpoint
  arithmetic with and without a Sigil at 64 and 128 Hz, seed pickup ties,
  seed return after lava, and minion interruption.
