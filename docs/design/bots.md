# Bots that play Sunder (MVP M5–M6)

How the offline MVP's bots work: what they know, how they decide, how they
move and fight, and how they are tested. The rules they play are
[sunder-rules.md](sunder-rules.md) ([sunder.md](sunder.md) for the code);
the plan is [MVP_PLAN.md](../MVP_PLAN.md) §5 and
[PROJECT_PLAN §11.2](../PROJECT_PLAN.md#112-bots). Paths come from
[nav.md](nav.md). Utility use (throws, lineups) is MVP M6.

| Part | Code |
|---|---|
| Skill levels, names, buy lists (`defs/bots.gdf`) | `game/server/bot_defs.{h,cpp}`, `content/defs/bots.gdf` |
| Map annotations (sites, plant spots, holds, stage and entry points, chokes) | `game/server/bot_annotations.{h,cpp}` |
| Shared types (output, team knowledge, sight, plans, context) | `game/server/bot_context.h` |
| Perception, team plans, step-aside requests, match monitors | `game/server/bot_director.{h,cpp}` |
| The Sunder brain (goals, movement, aim, channels, buying) | `game/server/bot_sunder.{h,cpp}` |
| The host loop | `game/server/sv_main.cpp` (`sv_frame`) |
| Population (`mp_bots`, `bot_fill`, `bot_difficulty`), `bot_debug`, `bot_annotations` | `game/server/sv_bots.cpp` |
| Headless matches | `tools/ci/bot_matches.py`, `apps/spellstrike_ds` (`-matches`) |

## 1. Principles

* **Bots are players.** A bot's brain produces a `UserCmd` each tick and,
  between ticks, the same player actions a human's commands make (`buy`,
  `drop`): the world cannot tell a bot from a human beyond a flag. Demos
  record the commands, not the brain, so a bot match replays without bot
  code (PROJECT_PLAN §11.2).
* **Fair information.** A bot reads only what a player could know: its own
  state, what it or a teammate has seen or heard (§3), the objective state
  the HUD shows its team (sunder-rules.md 4: attackers always know where
  the seed is; defenders know a planted Rift's site and whether a Seal is
  running). Difficulty changes reaction and aim, never information.
* **Deterministic.** Brains use seeded streams (`grim::rng_stream` keyed by
  the world seed, the slot and the round) and the engine's deterministic
  math; the same world and seed give the same commands (the bot replay
  scenarios and `bot_sunder_test` check it).
* **Game code.** Everything here is in `game/server`; `engine/nav` knows
  nothing about bots. Fixed-size tables: no allocation after a map load.

## 2. Annotations

When a map loads, the director builds the bot tables from the compiled map
(`BotAnnotations::build`): the two Nexus volumes (`func_nexus`, their site
letters), the spawn points per team (their centre) and the `info_nav_hint`
points (`hint`: cover, sniper spot, choke, plant spot, retake path, jump and
crouch-jump links, avoid; `team`; `radius`). Every point is snapped onto the
navmesh; a point off the mesh is dropped with a warning. A hint belongs to
the nearest site. What hints do not give is derived:

* a site without plant-spot hints plants at its Nexus centre;
* up to four holds per site: points on the mesh in 16 directions at 384 and
  768 units (alternating) with a line of sight to the centre and a path to it;
* the **stage point**: on the Covenant's path from its spawn, 900 walking
  units short of the site (`kStageBack`);
* the **Wardens' entry**: on the Wardens' path, 480 units short of the site
  (`kEntryBack`), what a Covenant guarding a planted Rift watches;
* the walking length from each team's spawn to each site and the map's middle.

A map needs two sites on the mesh for the plans (`ready()`); the console
command `bot_annotations [hints]` prints the tables, or the derived points
as `info_nav_hint` entity text to paste into a `.map`.

## 3. Perception

Per team, the director keeps what the team knows about each enemy: the
last known position and tick, whether the report was a sighting, and
whether a teammate sees it now (`TeamKnowledge`).

* **Sight** (`bot_can_see`, every 6 ticks per bot, staggered by slot): an
  enemy within 120° of the bot's view and 4,000 units, with a clear shot
  line from the bot's eye to the enemy's eye, chest or feet (blocked by the
  world and closed doors; from M6 by fog). A blinded bot sees nothing.
* **Hearing:** running footsteps (1,100 u) and casts (2,000 u) give a last
  known position with an error of 15% of the distance (seeded).
* **Sharing:** what one bot sees or hears is known to its team at once
  (players share it on voice).

## 4. Team plans

At the start of each freeze time, per team (`BotDirector::make_plans`):

* **Economy** (`bot_team_economy`): the first round of each half is a
  pistol round; an average of 3,700 gold or more buys fully; 2,000 or more
  forces after three losses in a row or facing match point; otherwise eco.
* **Covenant:** a target site (55% for the one with the shorter walk), a
  style (rush in 25% of the rounds, on every eco and when the site is less
  than 1.5 staging distances from the spawn; else default: wait at the stage
  point, then execute 12–26 s into the round).
* **Wardens:** 2–1–2: two per site, one rotator in the middle, the first
  site chosen at random. A human Warden counts as a holder of the site
  nearest to them (MVP_PLAN §5.4); bots fill the other places. When the
  team knows of two enemies within 1,000 units of a site (seen or heard in
  the last 4 s), the Wardens rotate there.

## 5. The brain

Each bot runs `SunderBot::think` every tick; its goal is re-chosen at 10 Hz
(`BotGoal`): buy (freeze time), stage, execute, plant (the carrier), guard
(the Covenant after a plant), pick up a dropped seed (the closest Covenant
bot), hold, rotate, retake, Seal, save, hunt (the last enemies: go to where
the team last knew one). After a plant:

* the Covenant guards from the site's holds, watching the Wardens' entry; as
  soon as a Seal starts, every Covenant bot goes for the Rift;
* one Warden Seals (the closest to the Rift at the plant keeps the job; the
  next takes over if it dies), the others cover it from the holds nearest
  the Rift; when the Rift's time left is below 60% of the Seal time plus the
  walk, the Wardens save: they run toward their spawn and take no fight
  beyond 400 units.

**Movement.** Paths come from the navmesh (re-planned when the goal moves
96 units, every 2 s and after a stall). A bot skips path corners it can
slide to in a straight line (the world only: characters move). Local
avoidance: a character within 48 units on the way makes the bot steer 60°,
then 90°, to the side that is clear of walls and characters, right first,
so two bots meeting head-on pass each other; the chosen side is kept for
24 ticks so a bot on the edge of a wall's reach does not flip each tick.
**Stuck recovery:** a bot that wanted to move but moved less than 32 units
in a second jumps and strafes, re-plans, and, when a teammate is in its way,
asks that bot to step aside: the director passes the request on and the
teammate walks across the asker's way for a second (right, left or away,
chosen once per request; fighting bots step aside too, a bot planting or
Sealing on its spot does not). A bot whose hull overlaps another player's
walks straight out of it. A bot still stuck after 10 s logs
`bots: <name> stuck for 10 s at ..., blocked by ...` (the headless check).

**Fighting.** The target is the closest enemy the bot sees; a new target
starts the reaction clock and draws an aim error that settles while it
tracks. Projectiles are led. Bots strafe between casts, and stop to cast
with the skill's chance; automatic items hold the trigger, the others
re-press; charge items are drawn; empty items recharge.

**Channels.** The carrier presses use with its feet inside the Nexus;
the sealer presses it within 56 units of the Rift. Damage interrupts both
(the rules); the bot presses again.

**Aim and skill** (`defs/bots.gdf`, reloadable with `reload_defs`):

| Setting | Easy | Normal | Hard |
|---|---|---|---|
| Reaction (first sight to first cast) | 450 ms | 300 ms | 200 ms |
| Aim error at the first cast (cone) | 6° | 3.5° | 2° |
| Tracking (turn rate, overshoot) | 200°/s, 35% | 320°/s, 20% | 480°/s, 10% |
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
`bot_add <name> sunder <team> [difficulty]` adds one Sunder bot by hand.
`bot_debug <slot>` logs a bot's state twice a second (64: every bot).

## 7. Tests

* Unit tests (`tests/unit/bots`, on a programmatic two-site map whose
  navmesh grimc bakes, with a spawn door, a training dummy and a wall):
  the definitions and their built-in copy (`bot_defs_test`), economy, site
  choice and the human holder (`bot_team_test`), sight through walls, field
  of view and blindness (`bot_perception_test`), the annotations and hints
  (`bot_annotations_test`), a carrier walking to plant, five a side finishing
  a match with no bot stuck, and determinism (`bot_sunder_test`).
* Replay scenarios with bots (`tests/golden/replay/README.md`): `bots_plant`,
  `bots_seal`, `bots_retake`, `bots_save`.
* Headless matches (`tools/ci/bot_matches.py`; `dev.py test-bots`; the
  nightly `nightly-bots` job): ten bots play full MR12 matches on
  `spellstrike_ds -nonet -fast`, one process per match and seed; a run
  fails on a crash, a desync of a recorded demo, a match that does not end,
  a round both sides are alive in where no bot moved for 30 s, a bot stuck
  for 10 s, gold above the cap or a buy without the gold. With
  `--check-balance` it also fails when a side wins outside 35–65% of the
  rounds at Normal, or Hard bots win fewer than 80% of their rounds against
  Easy bots.

Measured on `ashford_gb` (GCC 13, this VM): 20 Normal and 6 Hard-vs-Easy
matches from seed 1000 passed with the Covenant at 41.7% and Hard at 83.9%
(two recorded demos re-simulated identically); 20 + 10 from seed 5000 with
the Covenant at 39.5% and Hard at 88.4%.
