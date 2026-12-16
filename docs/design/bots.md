# Bots that play Sunder (MVP M5–M6)

How the offline MVP's bots work: what they know, how they decide, how they
move and fight, and how they are tested. The rules they play are
[sunder-rules.md](sunder-rules.md) ([sunder.md](sunder.md) for the code);
the plan is [MVP_PLAN.md](../MVP_PLAN.md) §5 and
[PROJECT_PLAN §11.2](../PROJECT_PLAN.md#112-bots). Paths come from
[nav.md](nav.md).

| Part | Code |
|---|---|
| Skill levels, names, buy lists (`defs/bots.gdf`) | `game/server/bot_defs.{h,cpp}`, `content/defs/bots.gdf` |
| Map annotations (sites, plant spots, holds, chokes, lineups) | `game/server/bot_annotations.{h,cpp}` |
| Team knowledge, sight and hearing | `game/server/bot_perception.{h,cpp}` |
| Team plans (economy, site, roles) | `game/server/bot_team.{h,cpp}` |
| The Sunder brain (goals, movement, aim, channels, buying) | `game/server/bot_sunder.{h,cpp}` |
| The director that runs them in the host | `game/server/bot_director.{h,cpp}`, `game/server/sv_main.cpp` |
| Population (`mp_bots`, `bot_fill`, `bot_difficulty`) | `game/server/sv_bots.cpp` |
| Headless matches | `tools/ci/bot_matches.py`, `apps/spellstrike_ds` |

## 1. Principles

* **Bots are players.** A bot's brain produces a `UserCmd` each tick and,
  between ticks, the same player actions a human's commands make (`buy`,
  `drop`): the world cannot tell a bot from a human beyond a flag. Demos
  record the commands, not the brain, so a bot match replays without bot
  code (PROJECT_PLAN §11.2).
* **Fair information.** A bot reads only what a player could know: its own
  state, what it or a teammate has seen or heard (§3), the objective state
  the HUD shows its team (sunder-rules.md 4: attackers always know where
  the seed is; defenders know a planted Rift's site, a dropped seed only
  when spotted). Difficulty changes reaction and aim, never information.
* **Deterministic.** Brains use seeded streams (`grim::rng_stream` keyed by
  the world seed, the slot and the round) and the engine's deterministic
  math; the same world and seed give the same commands.
* **Game code.** Everything here is in `game/server`; `engine/nav` knows
  nothing about bots.

## 2. Annotations

When a map loads, the director builds the bot tables from the compiled map
(`BotAnnotations::build`): the two Nexus volumes (`func_nexus`, their site
letters), the buy zones and spawn points per team, and the `info_nav_hint`
points (`hint`: cover, sniper spot, choke, plant spot, retake path, jump and
crouch-jump links, avoid; `team`; `radius`). Every point is snapped onto the
navmesh; a point off the mesh is dropped with a warning. What hints do not
give is derived: a site without plant-spot hints gets its Nexus centre;
holds without hints are points on the mesh around the site at 384–768 units
with a line of sight to the plant spot. Each table entry keeps its path
length from both teams' spawns.

## 3. Perception

Per team, the director keeps what the team knows about each enemy: the
last known position and tick, and whether it is in sight now.

* **Sight** (10 Hz per bot): an enemy within 120° of the bot's view and
  with a clear line from the bot's eye to the enemy's head, chest or feet
  (world traces; blocked by the world, closed doors and, from M6, fog
  volumes). A blinded bot sees nothing.
* **Hearing:** running footsteps (1,100 u), landings and casts (2,000 u)
  give a last known position with an error that grows with the distance.
* **Sharing:** what one bot sees or hears is known to its team at once
  (players share it on voice).

## 4. Team plans

At the start of each freeze time, per team:

* **Economy** from the team's gold and the loss ladder: full buy, force,
  eco (wand and utility only) or save; a bot that cannot afford the team's
  buy saves.
* **Covenant:** a target site (weighted random), a style (default: split
  toward the site's approaches then execute at a set time; or rush), and
  the seed carrier (the bot that has it; the plan follows the seed).
* **Wardens:** a hold for each bot from the site holds (2–1–2 by default:
  two per site, one rotator in the middle); after a plant every Warden
  retakes the planted site.

## 5. The brain

Every tick each bot runs `SunderBot::think`; its goal is re-chosen at 10 Hz
by scoring: buy (freeze time), go to the plan position, hold an angle,
fight the closest known enemy, plant (carrier at the target site), guard
the planted Rift, Seal (a Warden with the site clear or nobody left), retake,
pick up a dropped seed (attackers; defenders only when spotted), save (the
round is lost: avoid fights), hunt the last enemy.

Behaviours: path following on the navmesh (re-planned when the goal moves
or progress stalls; doors open on contact), stuck recovery (jump, strafe,
then re-path), aiming with the skill model below, casting when the crosshair
is on the target within the item's spread, recharging behind cover,
channelling with +use while no enemy is in sight.

**Aim and skill** (`defs/bots.gdf`, reloadable):

| Setting | Easy | Normal | Hard |
|---|---|---|---|
| Reaction (first sight to first cast) | 450 ms | 300 ms | 200 ms |
| Aim error at the first cast (cone) | 6° | 3.5° | 2° |
| Tracking (turn rate, overshoot) | slow, large | medium | fast, small |
| Aims at the head | never | 30% | 70% |
| Stops before casting | no | half the time | always |

## 6. Population

`mp_bots 1` keeps both Sunder teams at `mp_team_size` players (5): before
the brains think, the host removes the last-joined bot of a team that is
too large and adds bots to a team that is too small (`sv_bots_balance`). A
human who joins a full server takes a bot's place (`sv_bots_make_room`: a
bot of the joining team, else of the other); when the human leaves, a bot
fills the slot again. `bot_fill` fills both teams once; `bot_difficulty`
(0 easy, 1 normal, 2 hard) is the skill of bots added from then on.
`bot_add <name> sunder <team>` adds one Sunder bot by hand.

## 7. Tests

* Unit tests per layer: economy decisions and site choice
  (`bot_team_test`), perception through walls (`bot_perception_test`), the
  annotations of a small map (`bot_annotations_test`), path following on a
  test map (`bot_sunder_test`).
* Replay scenarios with bots (`tests/data/replay`): a plant, a Seal, a
  retake, a save round.
* Headless matches (`tools/ci/bot_matches.py`): ten bots play full MR12
  matches on the dedicated server; a run fails on a crash, a match that
  does not end, a round where no bot moved for 30 s, a bot stuck for more
  than 10 s, or gold outside 0–16,000. It also reports the rounds each side
  won (35–65% at Normal) and Hard against Easy (≥ 80%).
