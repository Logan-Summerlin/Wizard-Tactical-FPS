# Gameplay as implemented

The rules of SPELLSTRIKE and where they live. Numbers are data: `content/defs/items.gdf` (items, casts, minions),
`economy.gdf`, `modes.gdf`, `archetypes.gdf`; cvars override mode settings. This document explains the model and the
rulings that are not obvious from the data.

| Part | Code |
|---|---|
| Rules without a world: round evaluation, economy, Seal arithmetic, HUD string | `game/shared/sunder.cpp` |
| Rounds, objective, buying, mode settings | `game/server/sv_sunder.cpp`, `sv_sunder_objective.cpp`, `sv_sunder_buy.cpp`, `sv_mode.cpp` |
| Movement | `game/shared/pmove.cpp`, `pmove_move.cpp`, `move_vars.h` (every variable with default and meaning) |
| Item and spell definitions, the cast step, statuses | `game/shared/items.cpp`, `spell_defs.cpp`, `spell_cast.cpp`, `status.cpp` |
| Executing casts: hits, projectiles, fields, walls, traps | `game/server/sv_combat.cpp`, `sv_deliveries.cpp`, `sv_thrown.cpp`, `sv_barrier.cpp`, `sv_glyph.cpp` |
| Damage and ward | `game/shared/damage.cpp`, `game/server/gw_damage.cpp` |
| Archetypes, minions | `game/server/sv_archetypes.cpp`, `sv_minions.cpp` |

## 1. Sunder

Two teams of five. The **Covenant** attacks: one of them carries the **Rift Seed** and must plant it at **Nexus A** or
**B**. The **Wardens** defend, or **Seal** a planted Rift before it erupts. Nobody respawns within a round.

**Match flow.** Warmup, countdown, then rounds of freeze time → live → (Rift planted) → round end. A full match is MR12
(24 rounds, sides swap after 12, first to 13); the menu's short match is MR8. A tie goes to overtime: MR3 halves, 10,000
gold at each half, first to four wins, repeated until decided. A match ends as soon as a side cannot be caught.

| Timer (cvar) | Default | Timer (cvar) | Default |
|---|---|---|---|
| freeze `mp_freezetime` | 15 s | plant `mp_plant_time` | 3.2 s |
| buying after the freeze `mp_buytime` | 20 s | Rift `mp_rift_timer` | 40 s |
| round `mp_roundtime` | 115 s | Seal `mp_seal_time`, `mp_seal_time_sigil` | 10 s, 5 s |
| between rounds `mp_round_restart_delay` | 7 s | halftime `mp_halftime_duration` | 20 s |

**Who wins a round**

| Event | Winner |
|---|---|
| All Covenant dead with no Rift planted, or the round timer runs out before a plant | Wardens |
| All Wardens dead, planted or not | Covenant |
| The Rift erupts | Covenant |
| The Rift is Sealed | Wardens |
| All Covenant dead after a plant | nobody yet: the Wardens must still Seal |

**One tick decides ties**, in this order: deaths → plant and Seal channels → eliminations → timers. So casts of the same
tick all resolve and trades are possible; a player killed on the tick a channel would finish has not finished it; a
plant that completes as the round timer expires counts; a Seal that completes on the eruption tick wins; if the last two
players trade kills, the Wardens win without a plant and the Covenant with one. `tests/unit/game/sunder_rules_test.cpp`
locks these rulings.

**A new round** gives the map back as it was: broken walls stand again, timed gates close, and everything conjured,
thrown or dropped is gone. A new match, a half and overtime start with fresh gold and the free items ([what resets
when](architecture.md#what-resets-when)). Nobody spawns at the enemy's side: when all spawn points of the team are
taken, a player gets a free place beside one.

**The seed.** Given to a random Covenant player each round, dropped on death or with `drop`, picked up by touching it
(only by the Covenant; by the dropper after 1 s). In lava, slime, deep water or out of the world it returns to its last
safe position. The Covenant always sees it on the radar, the Wardens only when they spot it.

**Channels.** Planting needs the feet inside the Nexus volume; Sealing needs to be within 64 u of the Rift with a clear
line. The player holds use, stands on the ground and must not move their feet more than 8 u; crouching is no move.
Damage from an enemy (never from a teammate or oneself) interrupts either. A plant starts over; a Seal that had reached
half keeps that half, for any Warden to continue. A Sealing Sigil doubles the speed.

**Eruption** hurts everyone within 1,500 u for 500 × (1 − distance / radius), through walls and wards, so Wardens who
cannot Seal should run to save their equipment.

**Settings.** `mp_mode sunder` selects the mode at the next map load. `modes.gdf` and `economy.gdf` override the
built-in defaults, and an `mp_*` cvar that has been set overrides both, also when it is set to its default; `reset`
gives the file its say again. `GAME_SUNDER_RULES` in `game/shared/game_rules.h` is the one table of these rules: a row
names the field, its default and limits, its key in the file and its cvar, and everything else but the schema follows
from it. A map's own `roundtime` key is stored but Sunder does not apply it. `+exec dev_sunder.cfg` starts Sunder with
short timers and cheats for testing.

## 2. Economy

| Income | Gold |
|---|---|
| Start of each half | 800 |
| Win by elimination or time / by eruption or Seal | 3,250 / 3,500 each |
| Loss, by loss level 0–4 | 1,400, 1,900, 2,400, 2,900, 3,400 each |
| Covenant loses after planting | +800 each |
| Plant or Seal | +300 to the player |
| Kill | the item's `kill_reward`: usually 300; melee 1,500, Censer and Gale 900, Frostshard 600, Void Lance 100 |
| Destroying a Skeleton / killing a teammate | +50 / −300 |

A loss raises the team's loss level by one; a win lowers it by **one step** instead of resetting it, so a single stolen
round does not ruin a losing team. Maximum 16,000 gold. A death by the world or by one's own spell credits the last
enemy who hurt the victim within 5 s.

Survivors keep everything; the dead lose everything, and their focus and wand drop. Everyone respawns with their side's
free wand and a Dagger. Buying needs the team's buy zone and the buy time; a player carries up to four utilities, each
up to its `max_carry`. An unused item bought this round can be sold back during the freeze time; a ward sold back leaves
the ward and hood the player had before. A player who leaves sells back what can be sold; their gold stays with the
team, and the next one who joins it gets that instead of the start money. The server decides every purchase and the
client never predicts gold. The
client draws the menu the server sent, but the server accepts any item sold to that side, listed or not.

## 3. Damage

Health 100, ward up to 100. Hit groups: head × the item's `headshot_mult` (4 when unset), stomach 1.25, chest and arms
1, legs 0.75. Area damage has no hit group. The ward absorbs the share that the cast's `ward_pen` does not let through
and loses half a point per point absorbed; when it runs out the rest reaches health. Head hits ignore the ward unless
the player has a hood. Friendly fire: 33% of direct and 50% of area damage. A hit slows the victim to 55% speed,
recovering over 0.4 s.

Fall damage starts at an impact speed of 580 u/s (a drop of about 210 u) and kills at 1,024 u/s (655 u).

## 4. Movement

The feel is GoldSrc's: accelerate, strafe in the air, hop. `pmove_run` is a pure function of state, command and world
that server and client both run.

* Speed comes from the held item (200–250 u/s), × 0.52 walking (silent, also while turning), × 0.34 crouched.
* Air: `sv_airaccelerate 12` with a wish-speed clamp of 30 u/s, which is what makes strafe-jumping and surfing work.
* Bunny-hopping is a travelling skill, not a fighting one: a jump is capped at `sv_bhop_cap` (1.20) × the item's speed,
  and every landing slows the player to 80%, recovering over 0.5 s.
* `sv_accelerate_min_speed` (120) floors the ground acceleration rate; without it friction beats acceleration at low
  speeds (crouched, chilled) and the player never reaches the target speed.
* Slopes up to 45° (normal z ≥ 0.7) are ground. In the air a player can still creep up slopes of up to about 67°, so a
  surface that must stop them is 70° or steeper, or has a `clip` brush.

| What a player can do | Units |
|---|---|
| Step up without jumping | 18 |
| Jump onto / crouch-jump onto | 40 / 56 (62 at the very limit) |
| Clear a gap: running jump / strafe-jump | 160 / 192 reliably, 216–224 as a skill gap |
| Headroom to jump standing | 117 |

Maps are built to these dimensions ([maps.md](maps.md)).

## 5. Items and casting

An item has a slot, a side, a price, a move speed and up to two casts, on the primary and the alternate button. The
principles of the arsenal:

* **Press to cast.** One cast per press with flat damage. The exception is a **channel**: the Hellfire Stream and Arc
  Lightning are held and spend fuel, 16 ticks a second.
* **Stop, then cast.** Accuracy is a table by movement state (`stand crouch walk run air`); at up to 34% of the item's
  speed, crouch-walking included, a caster counts as accurate. The **first cast** after 0.2 s of rest, with drift and
  view kick settled, uses its own, usually perfect, spread. Rapid casts climb a **drift** pattern the player can learn.
* **Every spell has an answer.** Projectiles are dodged, streams outranged, walls broken, melted or walked round, fields
  put out or waited out, traps seen and blasted.
* **Rules go by tag.** No code names an item.

| Slot | Items (alternate spell in brackets) |
|---|---|
| Melee | Dagger (stab); the Arming Sword is defined but not in the buy menu |
| Wand | Hex Wand (Covenant, free), Warden Wand (Wardens, free), Prism Wand (bolts ricochet), Thunder Rod (chains); the Hand Crossbow is defined but not in the buy menu |
| Focus, both sides | Frostshard Staff (Ice Wall), Hunter's Longbow (zoom), Fireball Staff (Cinder Bomb), Chain Lightning Tome, Void Lance (zoom) |
| Focus, Covenant | Hellfire Censer (Flame Carpet), Stormcaller Staff (Ball Lightning) |
| Focus, Wardens | Gale Staff (Wind Leap), Arcane Lancet (Arcane Orb) |
| Utility | Fog Scroll, Sunburst Rune, Dragonfire Flask, Thunder Rune, Rime Rune, Grave Bell, Sanctuary Rune, Snare Glyph, Stone Bulwark; the Scrying Eye is defined but not usable |
| Equipment | Ward, Ward + Hood, Sealing Sigil (Wardens) |

**The cast step** (`spell_step`) is a pure function of definitions, player state and command, run by the server after
movement and by the client for prediction. What a cast looks and sounds like is built from its result in
`game/shared/cast_events.cpp`, for both. The server then executes the shots:

| Delivery | Behaviour worth knowing |
|---|---|
| `hitscan`, `cone`, `melee` | rewound to what the caster saw, less far for a target who has reached cover ([lag compensation](netcode.md#4-high-latency)); hitscan penetrates thin brushes by surface resistance |
| `beam`, `stream` | channels; a stream hits everyone in its cone in clear sight once per tick, damage falling with distance |
| `projectile` | not lag compensated; may splash, ricochet (`bounces`), carry an `aura`, leave a `field`, pass through characters |
| `thrown` | wound up while held, thrown on release: primary long, alternate short, both medium; goes off by its `fuse` |
| `barrier` | a wall at the aimed floor point, snapped to the nearest world axis; refused, keeping the charges, on slopes, without headroom or on top of someone |
| `leap` | pushes the caster away from the aim direction |

`chain` jumps to the nearest enemies in sight. Knockback applies before damage, so fireball jumps work and cost health.

**Statuses** are expiry ticks: Burn (4 damage/s), Chill (speed × 0.80; a second Chill deepens to Rime), Rime (× 0.55),
Shock (aim punch), Grounded (cannot jump), Blind, Marked, Revealed.

| Interaction | Key or code |
|---|---|
| Fog blocks sight for eyes, bots, radar and flashes along 48 u or more of cloud | `blocks_vision` |
| Fog and frost put out fire | `extinguishes [ fire ]` |
| Thunder opens fog for 3 s | `parts_fog` |
| A Sunburst in fog blinds only those inside the same cloud | `spell_flash_duration` |
| Fire breaks wood and does double damage to ice walls | `breaks`, `weak_to fire 2.0` |
| Sanctuary heals the thrower's team and ends Burn | a `heal` field |
| Conjured walls stop blasts like stone does | `GameWorld::path_clear` |
| Any blast destroys the Snare Glyphs it reaches; a team has at most three armed; one whose floor is gone falls | `sv_glyph.cpp` |

Only players trigger glyphs and field effects; Skeletons and dummies do not.

## 6. Archetypes

The menu and `server.cfg` turn them on (`mp_archetypes 1`). The cvar's own default is 0, the **Classic** rule set
without passives and signatures, which scripts and tests use. Two archetypes are playable; the other four in
`archetypes.gdf` are designs whose signatures have no code. At most three players of a team share one
(`mp_archetype_limit`), so a team of five fits into the two. Players pick with
`archetype wizard|warlock|auto` in warmup, countdown, halftime and the first freeze time of a half.

| | Passive | Signature (Q; one free charge per round, only while a round is live) |
|---|---|---|
| Wizard | recharges 15% faster | **Arcane Barrier**: hold for a preview, release to raise a wall 256 × 128 × 16 with 600 health for 10 s |
| Warlock | +15 health per kill | **Hex Mark**: a bolt that Marks the first enemy for 4 s: seen through walls by the Warlock's team, +10% damage taken; the charge returns if the target dies Marked |

## 7. Skeletons

The Grave Bell raises two Skeletons that walk up to 1,500 u along the throw and then guard. They have 60 health, die to
any headshot, wind up for 0.4 s before a swing, last 20 s and step aside for teammates. At most 4 stand per team and 10
in all. Their kills pay the summoner. They move with `pmove` on the navmesh; on a map without one they walk straight.

## 8. Adding or changing an item

A hitscan, cone, melee, projectile, thrown or barrier item needs no code:

1. Add the `item` block to `content/defs/items.gdf`, copied from the closest item; effects come from `fx.gdf`, sounds
   from `sounds.gdf`. Start the map again to load it; from then on `reload_defs` (needs `sv_cheats 1`) loads
   new numbers into the running game. `give <item>` puts it in your hand.
2. List it in the `buy_menu` of `modes.gdf`, in the buy lists of `bots.gdf` if bots should use it, and in `held.gdf`
   (what the third-person model holds).
3. Give it a viewmodel and sounds ([content.md](content.md)); a missing viewmodel falls back to the staff.
4. Run `python3 tools/dev.py validate` and the tests, then update the goldens that cover every item: `spread_drift` and
   the `arsenal` replay ([testing.md](testing.md)). `spellstrike_ds … +map spike_d +spike_d_range` prints shots to kill
   by range and hit group; `spell_info <item>` prints what was parsed.

A new **setting** of a cast is a field in `spell_defs.h`, one line in the settings table of its block in
`spell_defs.cpp` (which parses it, checks its range, knows its key and adds it to the hash of the definitions), and its
key in `defschema.gdf`; a unit test compares the last two.

A behaviour the deliveries cannot express is a new primitive in `spell_defs`, `spell_cast` and `sv_combat` with unit
tests, never a special case for one item.
