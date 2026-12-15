# Game modes

| | |
|---|---|
| **Status** | Phase 0 paper design, v1 (2026-12-14) |
| **Owners** | Game designer (systems); gameplay engineers (rules modules); server/network engineer (configs, bots fill) |
| **Inputs** | [PROJECT_PLAN §9.2](../PROJECT_PLAN.md#92-game-modes), §9.3, §9.13, §19 (when each mode is built), appendix A |
| **Related** | [sunder-rules.md](sunder-rules.md), [economy.md](economy.md), [archetypes.md](archetypes.md) |

Every mode runs on the same authoritative server, the same movement and the
same spells; a mode is a **rules module** plus a **cvar bundle**. Offline play
runs a real server in-process over the loopback transport (§5.3), so every mode
exercises the networked code path.

## 0. Framework

* `mp_mode` *(new)* selects the rules module: `sunder`, `spellbook`, `skirmish`,
  `arena`, `retakes` or `practice`. It takes effect on the next `map` command.
* Configs execute in this order on a map load: `server.cfg` → the mode bundle
  (`cfg/<bundle>.cfg`, below) → `cfg/maps/<map>.cfg` if present. Admins pick a
  bundle with `exec`, and `mapcycle.txt` lines may name one
  (`ashford_keep sunder_comp`).
* Mode data lives in [`content/defs/modes.gdf`](../../content/defs/modes.gdf)
  (timers, team sizes, respawn, default Spellbooks, page costs); cvars override
  the matching values at run time.
* Shared mode cvars *(all new)*: `mp_economy` (gold and buying on/off),
  `mp_respawn` and `mp_respawn_delay`, `mp_spawn_protection` (seconds; ends
  early when the player moves or casts), `mp_timelimit` (minutes),
  `mp_fraglimit`, `mp_teamplay`, `mp_free_loadout` (loadout menu instead of the
  shop), `mp_signature_cooldown` (seconds between signature charges in modes
  without rounds), `mp_buy_anywhere`.
* Bundles below list only what differs from the defaults in PROJECT_PLAN
  appendix A and [sunder-rules.md §12](sunder-rules.md#12-cvar-summary).
  The `.cfg` files themselves live in `content/cfg/` and are created when each
  mode is implemented (Phase 2–4).

| Mode | Players | Economy | Respawn | Archetypes | Built in |
|---|---|---|---|---|---|
| Sunder | 5v5 | Gold | No | Yes (Classic: no) | Phase 3 |
| Sunder: Spellbook | 5v5 | Page budget | No | Yes | Phase 4 |
| Skirmish | up to 8v8 | Free loadout | Yes | Yes | Phase 2 |
| Arena | 2–12 FFA | Map pickups | Yes | No | Phase 4 |
| Retakes | 3v4 / 4v5 | Dealt loadouts | No | Yes | Phase 4 |
| Practice | 1 + bots | Unlimited | Optional | Yes | Phase 4 (sandbox earlier) |

## 1. Sunder

The flagship competitive mode: attack or defend two Ley Nexus sites with the
Rift Seed, Counter-Strike-style economy, one life per round. The complete rules
are in [sunder-rules.md](sunder-rules.md) and the economy in
[economy.md](economy.md).

Three bundles cover the common rule sets:

```cfg
// cfg/sunder_comp.cfg: competitive / ranked / league default
mp_mode sunder
sv_tickrate 64
sv_pure 1
mp_maxrounds 24            // MR12, first to 13
mp_overtime_enable 1       // MR3 overtimes, 10,000 gold
mp_warmup_time 0           // warmup until every player is ready
mp_forcecamera 1           // dead players watch living teammates, first person
mp_friendlyfire 1
mp_tkpunish 0
mp_archetypes 1
mp_archetype_limit 2
mp_pause_on_disconnect 1
mp_rift_timer_hud 0
mp_bot_fill_abandon 0
sv_bhop_cap 1.15
sv_landing_penalty 1
```

```cfg
// cfg/sunder_casual.cfg: public servers and offline play with bots
exec sunder_comp
mp_maxrounds 16            // proposal: first to 9, halftime after 8
mp_overtime_enable 0       // 8-8 is a draw
mp_warmup_time 60
mp_forcecamera 0
mp_tkpunish 1
mp_rift_timer_hud 1
mp_pause_on_disconnect 0
mp_bot_fill_abandon 1
bot_quota 10               // bots fill empty slots
```

```cfg
// cfg/sunder_classic.cfg: the "Classic" rule set for leagues (decided, D-2)
exec sunder_comp
mp_archetypes 0            // no passives, no signatures, everyone carries the Dagger
```

A LAN or tournament server adds `sv_tickrate 128` (every rule timer doubles in
ticks, [sunder-rules.md §3.1](sunder-rules.md#31-durations-in-ticks)) and
sets `mp_overtime_limit` to the event's rules.

## 2. Sunder: Spellbook

Sunder's objective with **no economy**: before the match each player builds
five Spellbooks with a 10-page budget and picks one at the start of every round
(Search-and-Destroy style). Fast onboarding and casual competitive play.

**Rules**

* Sunder rules apply unchanged (plant, Seal, timers, round flow) except:
  no gold, no kill rewards, no loss bonus, no shop. Survivors do **not** keep
  equipment: every round starts from the chosen book.
* **Choosing:** during FreezeTime press 1–5 (or click) to pick a book. The
  default is the book used last round; a player who never chose gets book 1.
* **Page costs** (§9.13): Void Lance 5; Stormcaller, Lancet, Chain Lightning 4;
  Fireball Staff, Longbow 3; Frostshard, Censer, Gale 2; Thunder Rod, Hand
  Crossbow, Arcane Darts 1; each utility item 1 (Grave Bell 2); Ward 1;
  Ward + Hood 2; Sealing Sigil 1. Default wands, the Dagger and the
  archetype's signature are free.
* **Limits:** one primary, one wand, one armour tier, normal utility limits
  (4 slots, 5 for a Mage, per-item maximums). The server validates a book when
  it is chosen; an invalid book is refused with a reason and book 1 is used.
* **Side substitution:** books are side-neutral. On the other side,
  side-exclusive items are swapped for their counterpart (Stormcaller ↔ Arcane
  Lancet, Hellfire Censer ↔ Gale Staff, Hex Wand ↔ Warden Wand). A Sealing Sigil
  in a book is unused on the Covenant side (the editor warns).
* **Archetype passives** that change gold prices (Knight, Necromancer) have no
  page equivalent by default. Proposal to playtest: the Necromancer's Grave Bell
  costs 1 page instead of 2; the Knight's wards stay at 1 and 2 pages.
* **Format (proposal):** MR6, first to 7, halftime after round 6, MR2
  overtimes. Shorter matches suit a mode without economic swings.
* Books are stored in the player's profile (`spellbooks.cfg` in the user
  directory) and sent to the server on connect.

**Default books** for new players (`spellbook_default` in
[`content/defs/modes.gdf`](../../content/defs/modes.gdf); 10 pages each,
utility within 4 slots):

| Book | Contents | Pages |
|---|---|---:|
| Rifler (the §9.13 example) | Stormcaller (4), Ward + Hood (2), Fog (1), Sunburst × 2 (2), Thunder Rune (1) | 10 |
| Long Watch | Void Lance (5), Ward + Hood (2), Fog (1), Sunburst (1), Thunder Rune (1) | 10 |
| Pyromancer | Fireball Staff (3), Thunder Rod (1), Ward + Hood (2), Dragonfire (1), Fog (1), Sunburst (1), Thunder Rune (1) | 10 |
| Skirmisher | Frostshard (2), Thunder Rod (1), Ward + Hood (2), Grave Bell (2), Fog (1), Sunburst (1), Thunder Rune (1) | 10 |
| Gravecaller | Hunter's Longbow (3), Thunder Rod (1), Ward + Hood (2), Grave Bell (2), Fog (1), Scrying Eye (1) | 10 |

```cfg
// cfg/spellbook.cfg
exec sunder_casual
mp_mode spellbook
mp_economy 0
mp_maxrounds 12            // proposal: MR6, first to 7
mp_overtime_enable 1
mp_overtime_maxrounds 4    // MR2 overtimes
mp_spellbook_pages 10      // (new)
mp_spellbook_count 5       // (new)
```

## 3. Skirmish

Team deathmatch with respawns and free spell selection. Warm-up, aim practice,
and the first networked mode (Phase 2's "First Blood" gate is a 10-player
Skirmish).

**Rules**

* Up to 8v8. No objective; a kill scores 1 for the team, a team kill −1.
* The match ends at `mp_fraglimit` team kills or `mp_timelimit` minutes; the
  higher score wins, a tie is a draw.
* **Free loadout:** a loadout menu (same layout as the shop, no prices) opens
  with the buy key at any time while in a spawn area. Side-exclusive items stay
  side-exclusive. Armour (Ward + Hood) and a full utility belt are free.
* **Respawn** 3 s after death at the team spawn point farthest from visible
  enemies (spawn points are `info_player_covenant` / `info_player_warden` plus
  optional `info_skirmish_spawn` *(new)* on Sunder maps). Spawn protection 1.5 s.
* Signatures recharge every 30 s (`mp_signature_cooldown 30`).
* Friendly fire off. Corpses fade after 10 s (no round to persist through).
* Phase 2 builds Skirmish with the six Phase 2 items before shops, archetypes
  and utility exist; the bundle is the same.

```cfg
// cfg/skirmish.cfg
mp_mode skirmish
mp_economy 0
mp_free_loadout 1
mp_respawn 1
mp_respawn_delay 3
mp_spawn_protection 1.5
mp_fraglimit 75
mp_timelimit 10
mp_friendlyfire 0
mp_signature_cooldown 30
mp_forcecamera 0
mp_archetypes 1
```

## 4. Arena

Quake-style free-for-all with map pickups and uncapped bunny-hopping. The
movement showcase and community fun mode.

**Rules**

* 2–12 players, every player for themselves. The first to `mp_fraglimit`
  kills, or the best score at `mp_timelimit`, wins. A suicide scores −1.
* Players spawn with the Dagger and a neutral wand (Warden Wand statistics), no
  ward and no utility. Everything else comes from **map pickups**:

| Pickup | Effect | Respawn |
|---|---|---:|
| Focus pickup (`item_focus`, any primary) | Gives that focus with full charges | 30 s |
| Wand pickup (`item_wand`) | Gives that wand | 20 s |
| Utility pickup (`item_utility`) | One utility item | 20 s |
| Ward shard (`item_ward_shard`) | +25 ward, up to 100 | 20 s |
| Ward (`item_ward`) | 100 ward with Hood | 30 s |
| Mana Flask (`item_mana_flask`) | Refills every charge reserve | 20 s |
| Rune of Haste (`item_power_rune`) | +30% movement speed for 15 s | 90 s, announced 10 s before |
| Rune of Fury (`item_power_rune`) | +50% damage for 15 s, loud aura and light visible through the map | 90 s, announced 10 s before |

* There is no health pickup: wards are the only sustain (the no-regeneration rule
  of §9.6 holds everywhere).
* **Movement:** uncapped bunny-hopping and no landing penalty
  ([movement-metrics.md table G](movement-metrics.md#5-derived-metrics-generated):
  about +97% average speed over ten hops). Fireball jumping is the signature
  movement trick.
* Archetypes off (FFA purity; signatures like Barrier and Thrall do not fit a
  free-for-all). Respawn 2 s, spawn protection 1 s.
* Arena needs the pickup entities in the FGD (Phase 4) and Arena-specific maps
  or Arena layouts of existing maps (`info_map_params` flag).

```cfg
// cfg/arena.cfg
mp_mode arena
mp_teamplay 0
mp_economy 0
mp_pickups 1               // (new)
mp_archetypes 0
mp_respawn 1
mp_respawn_delay 2
mp_spawn_protection 1
mp_fraglimit 30
mp_timelimit 10
sv_bhop_cap 0              // uncapped
sv_landing_penalty 0
mp_forcecamera 0
```

## 5. Retakes

Rounds start **after** a plant at a random site. Practises post-plant play, the
part of Sunder that decides the most rounds.

**Rules**

* 3v4 or 4v5: the Covenant (the planted side) is always one player short.
* Each round picks Nexus A or B at random; the Rift is already planted at one
  of the site's `info_retake_plant` *(new FGD entity)* positions. Covenant
  players spawn inside the site at `info_retake_covenant` points, Wardens at
  `info_retake_warden` points around the site's entrances.
* FreezeTime 3 s (look only). The round is the Rift timer (40 s, already
  running from the end of FreezeTime). The Covenant wins by eruption or by
  eliminating the Wardens; the Wardens win only by Sealing.
* **Dealt loadouts:** no economy. Each round each player is dealt a loadout
  card from a weighted pool: full kit (rifle, Ward + Hood, two utility) 60%,
  force kit (SMG-class or Censer/Gale, Ward, one utility) 25%, pistol kit
  (upgraded wand, Ward) 15%. At most one Void Lance per team per round.
  One Warden always gets a Sealing Sigil.
* **Rotation:** if the Wardens win, their top scorer swaps sides with the
  Covenant's lowest scorer (keeping the 3v4 or 4v5 shape); otherwise teams stay.
  Every 10 rounds the teams are rebalanced by score.
* Archetypes on; signatures available from the first tick of the round.
* Ends at `mp_timelimit`; there is no match score, only player scores.

```cfg
// cfg/retakes.cfg
mp_mode retakes
mp_economy 0
mp_freezetime 3
mp_retake_kits "full:60 force:25 pistol:15"   // (new)
mp_retake_sigil 1                               // (new)
mp_timelimit 20
mp_forcecamera 0
mp_archetypes 1
```

## 6. Practice

Offline: one player plus optional bots, unlimited gold, trajectory preview
for thrown runes. Learn lineups, maps and spells.

**Rules and tools**

* Listen server with `sv_cheats 1`; unlimited gold; buy anywhere at any time;
  infinite charges optional; no round timer by default; the Rift Seed can be
  planted to practise post-plant positions.
* **Trajectory preview:** while holding a thrown rune, the predicted arc,
  bounces and the landing point are drawn (`sv_throw_preview 1` *(new)*,
  practice only; it is a `CHEAT` cvar).
* **Lineup tools** *(new commands)*: `practice_rethrow` re-throws the last utility
  from the same position and angles; `practice_lineup_save <name>` /
  `practice_lineup_load <name>` store and restore a position and view angles.
* **Bot control:** `bot_add [covenant|wardens] [difficulty]`, `bot_kick`,
  `bot_stop 1` (freeze bots), `bot_place` (put a bot where the player aims),
  `bot_mimic 1` (bots copy the player's inputs, for testing peeks).
* Free archetype switching (`archetype <name>`), `noclip`, `god`,
  `mp_restartgame`.

```cfg
// cfg/practice.cfg
mp_mode practice
sv_cheats 1
mp_economy 1
mp_unlimited_gold 1        // (new)
mp_buy_anywhere 1
mp_buytime 0               // 0 = no limit in practice (new semantics)
mp_freezetime 0
mp_roundtime 3600
sv_infinite_charges 0      // (new) set 1 for lineup sessions
sv_throw_preview 1
mp_respawn 1
mp_respawn_delay 1
bot_quota 0
```
