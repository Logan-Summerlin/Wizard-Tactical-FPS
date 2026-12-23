# Sunder: the implementation (MVP M3)

How the rules of [sunder-rules.md](sunder-rules.md) and
[economy.md](economy.md) are built: where the code is, what each part owns,
how it is configured, what the client shows and how it is tested. The rules
documents say *what* happens; this one says *where and how*. Read it with
[game.md](game.md) (the world and its hooks) and [spells.md](spells.md) (the
items).

| Part | Code |
|---|---|
| Round state, pure rules, HUD string | `game/shared/sunder.{h,cpp}` |
| Mode settings (`mp_mode`, `mp_*` cvars, `modes.gdf`, `economy.gdf`, the buy menu, team of a joining player) | `game/server/sv_mode.cpp` |
| The rules module (phases, rounds, economy, hooks) | `game/server/sv_sunder.{h,cpp}` |
| Rift Seed, plant and Seal channels, eruption, radar spotting | `game/server/sv_sunder_objective.cpp` |
| Buying and selling | `game/server/sv_sunder_buy.cpp` |
| Player commands (`give`, `drop`, `buy`, `sell`, `ready`, `unready`, `reload_defs`) | `game/server/sv_player_cmds.cpp` |
| Inventories, dropped items, pick-ups | `game/server/gw_items.cpp` |
| HUD v1, radar, scoreboard, buy menu, spectating | `game/client/cl_hud_sunder.cpp`, `cl_radar.cpp`, `cl_buymenu.cpp`, `cl_hud.cpp`, `cl_main.cpp` |

## 1. Shape

Sunder is a `GameSystem` named `sunder` (order 50, before the spells at 100)
that runs in every world whose `GameRules::mode` is `GameMode::Sunder`. All
of its state that outlives a tick is in the world:

* `SunderState` (`GameWorld::sunder()`): 100 bytes of ticks, integers and
  handles; part of the state hash, the `sunder` record of the state dump
  and the demo checks. It is the `RoundState` of sunder-rules.md 13 with two
  differences: the **score is kept per side** (indexed by team, swapped
  with the sides at halftime, so `score[covenant]` is always the score of
  whoever plays the Covenant now) and the Seal progress is in units (1 per
  tick, 2 with a Sigil at 64 Hz).
* Per player in `PlayerComponent`: gold, kills, deaths, assists, MVPs,
  `mode_flags` (frozen, no cast, can buy, ready, carrier, planting,
  sealing, has Sigil), the inventory.
* A per-world scratch (`SunderScratch`, `sv_sunder_internal.h`) holds only
  what lives inside one tick or one round: the survivors' kits during the
  round-start respawns and this round's purchases (refunds). It is rebuilt
  from the world state, so it needs no place in the hash.

Every decision is a function of the world state and its recorded inputs
(user commands and `player_action`s), so demos and replay goldens replay a
match exactly. `game/shared/sunder.cpp` holds the rules that need no world
(`sunder_evaluate_round`, the economy, the match flow, the Seal arithmetic,
the HUD string) so the tables of the design documents are unit-tested
directly.

### 1.1 The tick

The hooks follow sunder-rules.md 5:

| Hook | What it does |
|---|---|
| `on_tick_begin` | step 0: phase timers (warmup → countdown → freeze → live → round end → halftime / overtime intro → next round, match end); the phase's player restrictions (`kModeFrozen`, `kModeNoCast`, `kModeCanBuy`) |
| `on_player_cmd` | plant and Seal channels start on the +use edge and cancel on release |
| `on_damage` | enemy damage cancels a channel (`mp_channel_interrupt_on_damage`); damage credit for assists |
| `on_player_death` | kill rewards and statistics, the seed and droppable items fall, warmup respawn |
| `on_tick_end` | steps 4–8: channels, plant / Seal completion, eruption, eliminations, timers (`sunder_evaluate_round`), round end; then the seed (returns, pick-ups), radar spotting (10 Hz) and the config strings |
| `on_player_action` | `buy`, `sell`, `ready`, `unready` |

A side with nobody on it counts as alive, so a lone player (or one team of
bots) plays rounds out on the clock instead of winning each by elimination
at once.

### 1.2 Round start

`start_round` first despawns every player, then respawns the playing teams
(so no player is still standing on a spawn point of the other side), gives
each the side's base kit (its free wand and the Dagger) plus what they kept
alive, assigns the seed to a random Covenant player (`world.rng`), and
clears dropped items and the planted Rift. Halftime and each overtime half
reset the economy (start money, loss levels, kits); halftime swaps every
player's team.

## 2. Settings

`mp_mode sunder` (default `sandbox`) selects the mode at the next map load.
`sv_rules_from_cvars()` builds `SunderRules`: the defaults of the design
documents, then `defs/modes.gdf` (`mode sunder`) and `defs/economy.gdf`,
then every `mp_*` cvar the user changed (a cvar left at its default keeps
the GDF value). The world never reads a cvar; the rules travel in
`GameRules` and demos record them.

| Cvar | Default | Rule |
|---|---|---|
| `mp_mode` | `sandbox` | `sandbox` or `sunder` |
| `mp_humanteam` | `auto` | the team of a joining human: `auto` (the smaller side), `covenant` or `wardens` |
| `mp_warmup_time` | 0 | warmup seconds (0 = straight to the countdown) |
| `mp_match_countdown` | 10 | countdown before round 1 |
| `mp_freezetime`, `mp_buytime`, `mp_roundtime` | 15, 20, 115 | round timers |
| `mp_plant_time`, `mp_rift_timer` | 3.2, 40 | plant channel, plant → eruption |
| `mp_seal_time`, `mp_seal_time_sigil`, `mp_seal_checkpoint` | 10, 5, 0.5 | the Seal |
| `mp_channel_interrupt_on_damage` | 1 | enemy damage cancels a channel |
| `mp_round_restart_delay`, `mp_halftime_duration` | 7, 20 | between rounds |
| `mp_maxrounds` | 24 | regulation rounds (MR12; 16 = the short MR8 format of D-22) |
| `mp_overtime_enable`, `mp_overtime_maxrounds`, `mp_overtime_startmoney` | 1, 6, 10000 | overtime (0: 12–12 is a draw) |
| `mp_match_can_clinch` | 1 | the match ends once a team cannot be caught |
| `mp_rift_radius`, `mp_rift_timer_hud` | 1500, 0 | eruption radius; numeric Rift countdown on the HUD |
| `mp_seed_pickup_delay` | 1 | seconds before the dropper can take the seed back |
| `mp_startmoney`, `mp_maxmoney`, `mp_starting_loss_level` | 800, 16000, 0 | economy |
| `mp_buy_refund`, `mp_tkpenalty_gold` | 1, 300 | sell-back in the freeze time; team-kill penalty |

`mp_overtime_limit` and `mp_overtime_swap_at_start` of sunder-rules.md 12
are not implemented (unlimited overtimes, no swap at the start); timeouts,
pauses and abandons (sunder-rules.md 9) are not either.

The **buy menu** is `modes.gdf`'s `buy_menu` block (category → item list),
read by `sv_mode_load_definitions()` (`sv_buy_menu()`). `sv_world_config`
passes it to the world (`GameWorldConfig::buy_menu`), which writes it to
the `kCsBuyMenu` config strings while the mode is Sunder
(`game/shared/buy_menu.h`: one string per category, the category name and
the item ids, `"primary 12 7 9"`). The client draws the menu it decodes from
those strings, so a remote client shows the server's menu, not its own
`modes.gdf`. The server does not check `buy` against the menu: any item for
sale on the player's side can be bought by name (9, known gaps).

## 3. Economy

`sunder_round_income` (win payout by reason, loss bonus by level, the
Covenant planted-and-lost bonus), `sunder_loss_level_after` and
`sunder_add_gold` (cap) implement economy.md 2; kill rewards come from the
killing item's `kill_reward` (`items.gdf`) or the economy default. A team
kill costs `mp_tkpenalty_gold` and a scoreboard kill. A self-inflicted or
world death credits the last enemy who hurt the victim within 5 s (with that
enemy's item), else nobody. Every change of gold emits a `Reward` mode
event (the HUD's "+300" flash). The round MVP is the winning team's player
with the most kills this round (the planter or sealer breaks ties).

## 4. The Rift Seed

The seed is the item `rift_seed` (slot Objective, key 5). One Covenant
player gets it at round start. It drops on death or with `drop` (G) as a
`DroppedItem` entity (game.md 8) that only a Covenant player picks up, the
dropper only after `mp_seed_pickup_delay`. A seed that lands in a hazard
(lava, slime, deep water, out of the world) goes back to its last safe
position (`SeedReturned`). The carrier wears `kModeCarrier`; the dropped
seed is visible on the Covenant radar always and on the Wardens' radar when
spotted.

## 5. Plant, Seal, eruption, spotting

* **Plant:** a living carrier inside a `func_nexus` volume, on solid world
  ground, holding +use, not moving more than 8 units for `plant_time`
  (205 ticks at 64 Hz). The Rift is an entity at the planter's feet; the
  announcement event carries the site letter.
* **Seal:** a living Warden on solid ground within 64 units (horizontally)
  of the Rift with line of sight to it, holding +use. Progress is shared and counted in units: 640 for a full
  Seal, 1 per tick (2 with a Sealing Sigil). A cancelled channel keeps the
  checkpoint (320) once it was reached (`sunder_seal_after_cancel`). The
  Sigil is lost on death.
* **Eruption:** at `rift_end_tick` (unless the Seal completed that tick,
  sunder-rules.md 5.1) every living player within `mp_rift_radius` takes
  500 × (1 − distance / radius) hazard damage that ignores wards and walls
  (a world death), and the Covenant win.
* **Spotting** (every 6 ticks, about 10 Hz): a living player spots an enemy
  inside a 120° view cone with line of sight to its eyes or feet; the bit
  (`kMbSpottedByCovenant` / `kMbSpottedByWardens` in `EntityCore::mode_bits`)
  replicates to the radar.

## 6. Buying

`buy <item>` (a `player_action`, so demos record it) is validated on the
server: phase and buy time, the team's `func_buyzone`, gold, the item's
side, carry limits (`max_carry`), ward and hood rules (the hood upgrade for
`upgrade_cost` over a full ward), and whether the build can use the item
(utilities need the Thrown delivery of M6 and are refused as `NotForSale`).
A refusal is a `BuyRefused` mode event with a `BuyRefusal` reason that the
client prints. `sell <item>` refunds an unused item bought this round during
the freeze time (`mp_buy_refund`). The client never predicts gold.

## 7. What the client gets

| Config string | Content |
|---|---|
| `kCsMode` | `sunder` or `sandbox` |
| `kCsModeState` | `sunder_hud_encode`: phase, round, scores, loss levels, the phase / live / buy / Rift end ticks, the site, planter and Seal channel (start tick, base, rate, total), max rounds, the match winner. Written when it changes; the client computes remaining time from the server tick. `sunder_hud_decode` rejects anything malformed (fuzzed: `sunder_hud_fuzz`). |
| `kCsBuyMenu` .. `+5` | the buy menu, one category per string: `<category> <item id + 1> ...` (`buy_menu_write`); `buy_menu_decode` resolves the ids through `kCsItems` and rejects anything malformed (fuzzed: `sunder_hud_fuzz`). Empty outside Sunder. |
| `kCsPlayers + slot` | `name\team\bot\kills\deaths\assists\gold\mvps\alive` |

Mode events (`GameEventType::Mode`, `ModeEventKind`) drive sounds, banners,
the kill feed's objective lines and the reward flash.

**HUD v1** (`cl_hud_sunder.cpp`, on the 640×360 canvas): top centre score,
round clock and round number, the Rift status (planted, site, quickening
pulse; the numeric countdown only with `mp_rift_timer_hud 1`); bottom left
health, ward and hood; bottom right the held item, charges and the five
item slots; gold with the reward flash; plant and Seal progress bars with
the checkpoint mark; round-end, halftime, overtime and match-end banners;
hints (buy zone, carrier, "hold E"); the spectating line. **Radar**
(`cl_radar.cpp`, top left, turned with the view): Nexus outlines from the
map's `func_nexus` bounds, teammates, the carrier ring, spotted enemies, the
dropped seed and the planted Rift. **Scoreboard** (Tab): both teams with
kills, deaths, assists, gold (own team only), MVPs and dead markers.
**Buy menu** (`cl_buymenu.cpp`, B): categories then items by number key or
mouse, with the price and why an item cannot be bought; it runs `buy
<name>`. **Spectating:** a dead player watches a living teammate in first
person, with that teammate's held item, casts and crosshair on screen
([client.md](client.md) 4); attack cycles to the next one. The server sends
a dead player what its living teammates can see ([netcode.md](netcode.md) 5.3).

On a remote server the client forwards player commands (`buy`, `drop`, ...)
with `kClcCommand`; the server runs them for the sender's slot.

## 8. Tests

| Test | What it locks |
|---|---|
| `tests/unit/game/sunder_rules_test.cpp` | durations in ticks, round evaluation (same-tick rows of sunder-rules.md 5.1), MR12 / MR8 / overtime flow, income and the loss ladder, Seal checkpoint arithmetic, HUD encode / decode |
| `tests/unit/spells/sunder_world_test.cpp` | a world with short timers: match start, kits, carrier, freeze; buying, selling, refusals; kill rewards, income, elimination; team and world kills; same-tick deaths; plant; Seal with checkpoint and Sigil, damage cancel; eruption; seed drop, lava return, pick-up; halftime; overtime; HUD and scoreboard strings; determinism; `reload_defs` |
| Replay goldens `sunder_plant_eruption`, `sunder_seal`, `sunder_halftime_overtime` | the whole loop through recorded inputs, bit for bit (tests/golden/replay/README.md) |
| `tests/unit/game/buy_menu_test.cpp`, `world_test.cpp` | the buy menu strings: write, decode, malformed strings refused; written only in Sunder |
| `sunder_hud_fuzz` | the HUD string and buy menu decoders |

By hand: `cfg/dev_sunder.cfg` (`+exec dev_sunder.cfg`, client or dedicated
server) starts Sunder on `ashford_gb` with short timers (1 s plant, 3 s Seal,
12 s to the eruption, MR2), cheats on and two idle bots, Ash (Covenant, who
gets the seed) and Ember (Wardens). The cheats `setpos`, `setang`, `bot_goto`
and `bot_use` ([game.md](game.md) 12.2) drive them; checked on the
dedicated server:

```text
setpos -1000 1300 40 Ash; bot_goto Ash A; bot_use Ash 1     -> sunder: the Rift Seed is planted at Nexus A
bot_use Ash 0; setpos -1000 1250 40 Ember; bot_goto Ember rift; bot_use Ember 1
                                                            -> sunder: round 1 to the wardens (seal)
```

A full MR12 match with ten wander bots runs to the end on the dedicated
server: `spellstrike_ds -nonet -fast -ticks 240000 +mp_mode sunder
+mp_overtime_enable 0 +map ashford_gb +bot_add ...` (wander bots never
plant, so every round goes to the Wardens on time and the match ends 12–12;
with overtime on, overtimes repeat forever, as the rules say).

## 9. Known gaps

* Bots wander (M5 makes them play); utilities cannot be bought (M6).
* No timeouts, pauses, abandons, reconnect kit restore, `trigger_seed_reset`
  or `mp_overtime_limit`.
* Selecting an item by slot key is not predicted by the client (the server
  confirms it a round trip later).
* The HUD string holds tick numbers: past about 43 hours of one map it no
  longer fits its config string and `sunder_hud_encode` fails cleanly (the
  HUD keeps the last state).
* `buy` is not checked against the buy menu: an item for sale that the menu
  does not list can still be bought from the console.
* The client's mouse position for the buy menu assumes window coordinates
  equal drawable pixels (not true on high-DPI macOS windows).
