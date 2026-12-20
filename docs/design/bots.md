# Bots that play Sunder (MVP M5–M8)

How the offline MVP's bots work: what they know, how they decide, how they
move and fight, and how they are tested. The rules they play are
[sunder-rules.md](sunder-rules.md) ([sunder.md](sunder.md) for the code);
the plan is [MVP_PLAN.md](../MVP_PLAN.md) §5 and
[PROJECT_PLAN §11.2](../PROJECT_PLAN.md#112-bots). Paths come from
[nav.md](nav.md). Utility use (§6) is MVP M6; the utilities themselves
are [utilities.md](utilities.md). Archetype picks and signature spells (§9)
are MVP M8 ([archetypes.md](archetypes.md)).

| Part | Code |
|---|---|
| Skill levels, names, buy lists (`defs/bots.gdf`) | `game/server/bot_defs.{h,cpp}`, `content/defs/bots.gdf` |
| Map annotations (sites, plant spots, holds, stage and entry points, chokes) | `game/server/bot_annotations.{h,cpp}` |
| The Covenant's routes to a site, a bot's detour around a character | `game/server/bot_routes.{h,cpp}` |
| The Covenant's plays (formation, tempo, routes) | `game/server/bot_plays.{h,cpp}` |
| Shared types (output, team knowledge, sight, plans, context) | `game/server/bot_context.h` |
| Perception, team plans, step-aside requests, match monitors | `game/server/bot_director.{h,cpp}` |
| The Sunder brain (goals, movement, aim, channels, buying) | `game/server/bot_sunder.{h,cpp}` |
| Cover: the nearest place out of the enemies' sight that still sees the site | `game/server/bot_cover.{h,cpp}` |
| Utility use: when to throw what, the throw solver, the throw | `game/server/bot_utility.{h,cpp}` |
| Archetype picks, the Barrier and Hex Mark rules, the Barrier cast (M8) | `game/server/bot_signature.{h,cpp}` |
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
* the Covenant's **routes** to the site (below), each with its **stage
  point**, 900 walking units short of the site (`kStageBack`), and its
  **stage time**: seconds from the Covenant's spawn to the stage point at a
  run, waiting at timed portcullises on the way (the map rules' route
  timing, [map-rules.md](map-rules.md));
* the **Wardens' entry**: on the Wardens' path, 480 units short of the site
  (`kEntryBack`), what a Covenant guarding a planted Rift watches;
* the walking length from each team's spawn to each site and the map's middle.

**Routes** (`bot_derive_routes`, up to 4 per site, `BotSite::route`). Route
0 is the shortest way from the Covenant's spawn; the others are the map's
other lanes to the site. No hint marks them: they are found on the navmesh.
A route is the shortest way from the spawn through one **via** point to the
site; every navmesh polygon's centre is a candidate via, tried from the
shortest route to the longest. One is kept when its route

* is at most 1.5 times as long as the shortest,
* stays 300 u clear of the site's centre before the via (it does not walk
  through the site and come back),
* really goes through the via (the shortest way between the points 400 u
  before and after it is no shortcut past it: no dead end),
* runs **apart** from every route kept before for 600 u or more. A point
  of it is apart when it is further than 192 u from the other route and no
  straight walk on the same floor leads to it: only walls make another
  lane, so a wide arc through an open yard or the other side of a pillar is
  the same route.

A bot on a route walks to the via first, then to its goal (§5). On
`ashford_keep` this gives three routes per site: to A through mid and the
A link, through mid and the Wardens' side, and long A over the rampart; to
B through mid and the B link, through the catacombs, and the deep flank
through the Wardens' spawn (2,960–4,980 u, stage times 15–23 s). A room
without walls between spawn and site has one route. The derivation makes
two path queries per navmesh polygon and site (tens of milliseconds on
`ashford_keep`, at map load).

Cover hints with team covenant are a site's **post-plant spots** (where the
Covenant guards a planted Rift from); the other cover hints are Warden holds.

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
  world, closed doors and fog that is not parted: `sv_vision_blocked`,
  utilities.md §6). A blinded bot sees nothing.
* **Hearing** (every tick): running footsteps (1,100 u) and casts give a
  last known position with an error of 15% of the distance (seeded). A cast
  carries as far as its item's cast sound says (`audible` in `items.gdf`:
  the Hand Crossbow 400 u, the Warden Wand 1,800 u, the Stormcaller 2,600 u;
  2,000 u for a signature or an item without one). An enemy that hits a bot
  is known to it the same way (the damage indicator a player sees).
* **Alerts:** each bot keeps the latest enemy it heard or was hit by
  (`BotSight::alert`, the nearer one when two sound in the same tick). A bot
  that is not fighting, throwing or planting turns toward it for 3 s; without
  one, toward an enemy its team saw or heard within 900 u of it in the last
  2 s (a teammate's call). Placing a sound takes the skill's reaction time
  before the view turns (then at the full turn rate), and the bot pre-aims
  where the enemy would come out: the first corner (at least 96 u away) of
  the walking path toward it, not the wall in between. Walking on, it looks
  that way while it moves (playtest 2026-12-16: bots noticed nothing they did
  not see).
* **Sharing:** what one bot sees or hears is known to its team at once
  (players share it on voice).

## 4. Team plans

At the start of each freeze time, per team (`BotDirector::make_plans`):

* **Economy** (`bot_team_economy`): the first round of each half is a
  pistol round; an average of 3,700 gold or more buys fully; 2,000 or more
  forces after three losses in a row or facing match point; otherwise eco.
* **Covenant:** a **play** (`bot_choose_play`, below): a target site, a
  formation, a tempo and the route of each group.
* **Wardens:** 2–1–2: two per site, one rotator in the middle, the first
  site chosen at random. A human Warden counts as a holder of the site
  nearest to them (MVP_PLAN §5.4); bots fill the other places. When the
  team knows of two enemies within 1,000 units of a site (seen or heard in
  the last 4 s), the Wardens rotate there.

**The Covenant's plays** (playtest 2026-12-17: the attackers stacked up and
walked one of two paths as a group of five, every round). A play is

* the **site**: 55% for the one with the shorter walk;
* the **formation**: who goes where.

  | Formation | Main group | Second group | Chance |
  |---|---|---|---|
  | stack | everyone, one route | none | 30% |
  | split | three (the carrier with them) | two (one of 2–3 bots) on another route to the same site | 30% |
  | lurk | four | one bot waits on a route to the **other** site and comes over at the execute | 20% |
  | fake | three | two show at the other site, then come over at the execute | 20% |

  A split needs a second route to the site and two bots; a lurk three bots;
  a fake four; lurk and fake are not played in a rush (nobody waits for the
  second group). The chances are shared among the formations the round
  allows. The carrier is always in the main group; the second group is
  drawn at random from the others;
* the **tempo**: rush (25%, every eco, and when the site is less than 1.5
  staging distances from the spawn: no staging), default (50%: execute
  12–26 s into the round) or late (25%: at 26–37% of the round time, 30–43 s
  of 115 s). The execute is never before both groups can have staged: the
  longer stage time plus 4 s to regroup;
* the **route** of each group, drawn from the routes of its site.

A play is never the same as the previous round's (up to 8 redraws). On
`ashford_keep` (three routes per site) five bots that can buy have 126
plays: per site 9 stacks (3 routes × 3 tempos), 18 splits (6 pairs of
routes × 3 tempos), 18 lurks and 18 fakes (3 routes × the 3 routes of the
other site × 2 tempos); 600 drawn rounds gave 117 different ones in the unit
test. The server log names each: `bots: round 7: covenant full, split A
(routes 0 and 2), late; wardens full`. **Open:** a human on the Covenant is
not told the play (no HUD line, no radio call): the bots stage and execute
by their plan wherever the human goes.

## 5. The brain

Each bot runs `SunderBot::think` every tick; its goal is re-chosen at 10 Hz
(`BotGoal`): buy (freeze time), stage, execute, plant (the carrier), guard
(the Covenant after a plant), pick up a dropped seed (the closest Covenant
bot), hold, rotate, retake, Seal, save, hunt (the last enemies: go to where
the team last knew one). After a plant:

* the Covenant guards from the site's post-plant spots (cover hints with
  team covenant), watching the Rift; on a map without any, from the site's
  holds, watching the Wardens' entry; as soon as a Seal starts, every
  Covenant bot goes for the Rift;
* one Warden Seals, the others cover it from the holds nearest the Rift. The
  director keeps the team's sealer (`TeamPlan::sealer`): the Warden bot
  closest to the Rift; it keeps the job while it lives, and when it dies the
  closest of the others takes over. Only bots are chosen: a human Warden
  Seals on their own (the bots cover whoever is Sealing). Until 2026-12-19
  each bot chose once, at the plant, and nobody took over from a dead sealer
  while two or more Wardens lived: the survivors of a won retake stood around
  the Rift until it erupted (in 80 headless matches, the fix alone took the
  eruptions from 106 rounds to 6); when the Rift's time left is below 60% of the Seal time plus the
  walk, the Wardens save: they run toward their spawn and take no fight
  beyond 400 units;
* **retakes** (playtest 2026-12-16: a lone sealer walked into the guards):
  while the team knows of an enemy within 1,000 u of the Rift (seen or heard
  in the last 5 s), no Warden Seals. They regroup at the Wardens' entry until
  two of them (or every one alive) are no further from the Rift than the
  entry plus 400 u, or 10 s have passed since the plant; then all of them,
  the sealer too, go to where the nearest of those enemies was last known.
  Within 800 u of an enemy the team knows of, retaking Wardens walk
  (`+walk`, silent footsteps). When the site is clear the sealer Seals,
  watching where an enemy was last known (the Seal needs no aim; else the
  Covenant's stage point), and does not start a Seal within a second of
  hearing an enemy closer than 800 u. When the Seal must start now to beat
  the Rift (time left below the Seal time, the walk at 250 u/s and 3 s), the
  sealer goes regardless.

**The approach.** A Covenant bot follows its group's approach (site and
route, `SunderBot::decide_approach`): it leads its path to the route's via
point until it is within 96 u of it on the same floor (`walk_route`), then
to its goal. Until the execute tick (unless the tempo is rush) the goal is
the route's stage point, spread out for everyone but the carrier; from then
on it is the play's site: the carrier plants, the others execute. A second
group that staged at the other site (lurk, fake) drops its route at the
execute and takes the shortest way over. A bot that leaves the approach
(a planted Rift, a dropped seed, the hunt for the last enemies) is off its
route for the rest of the round.

**Movement.** Paths come from the navmesh (re-planned when the goal moves
96 units, every 2 s and after a stall). A bot skips path corners it can
slide to in a straight line (the world only: characters move). A wall
within a step (24 u) of its way turns the walk along the wall at full
length (`bot_slide_along_walls`): pressed into the edge of a doorway, pmove
alone slid a bot along it at a crawl. In front of a timed portcullis that
is about to open (its open time set, or rising) with its way blocked (the
gate or teammates queueing at it), a bot waits: it neither counts as stuck
nor asks teammates to step aside. So does a bot (below 40 u/s) whose way an
Arcane Barrier blocks: the navmesh does not know Barriers, and one dissolves
within its 10 s (a Covenant bot walked into its teammate's Barrier for 10 s
in a headless match, seed 1007). Local
avoidance: a character within 48 units on the way makes the bot steer 60°,
then 90°, to the side that is clear of walls and characters, right first,
so two bots meeting head-on pass each other; the chosen side is kept for
24 ticks so a bot on the edge of a wall's reach does not flip each tick.
**Stuck recovery:** a bot that wanted to move but moved less than 32 units
in a second jumps and strafes, re-plans, and, when a teammate is in its way,
asks that bot to step aside: the director passes the request on and the
teammate walks across the asker's way for a second (right, left or away,
chosen once per request; fighting bots step aside too, a bot planting or
Sealing on its spot does not). When the character in its way is not a
player (a Skeleton guarding a gap does not step aside), the bot takes a
**detour** (`bot_find_detour`): of the walks through one navmesh polygon
centre within 1,024 u that stay 48 u clear of the blocker, the shortest;
it walks to that point first (for at most 8 s), then on. In a headless
match (seed 1007) a Warden stood for 10 s behind his team's two Skeletons
in the 80 u gap between a pillar and the wall of the great hall; with the
blocker in the only way there is no detour. Since 2026-12-19 a bot's own
team's Skeleton steps aside for it when it keeps walking into it
([minions.md](minions.md) §3); an enemy Skeleton it shoots (Fighting,
below). Only a dummy or another fixed character in the only way still holds
a bot. A bot
whose hull overlaps another player's walks straight out of it. A bot still stuck after 10 s logs
`bots: <name> stuck for 10 s at ..., blocked by ...` (the headless check):
a player by name, another entity by its type, team and position (`a minion
of team 1 at ...`), else the brush.

**Movement noise.** A walk drifts up to 10° off the path (a new drift every
0.5–1.25 s, eased; none within 128 u of the next corner, so doorways are
taken as planned).

**Fighting.** The target is the closest enemy the bot sees; a new target
starts the reaction clock. The bot notices it halfway through its reaction
time (until then it carries on, and its view does not turn), and draws an
aim error that settles while it tracks, down to a floor that keeps
wandering (a new point every 0.25–0.6 s: the aim never rests on a target).
The aim follows a filtered estimate of the target that lags a moving one
by the skill's `track_lag`; projectiles are led by the estimated velocity.
A bot fires when its view is within the target's size plus half its error
and wander, so it misses like a player. Bots strafe between casts (at a
random speed; one strafe in five stands still), and stop to cast with the
skill's chance. Every item of the MVP casts once per press (playtest
2026-12-17: no automatic fire, no charged or drawn casts), and a press
before the item can cast again is wasted, so a bot presses when its item is
ready, at a human rate (`trigger_ready`): at most every `tap_interval`
(varied by −15% to +30%), and up to half a `tap_interval` late after an
item slower than that. Empty items recharge. Out of a fight the view
wanders by 1.5°.

* **Melee.** A bot with only a melee item left (its charges and reserve
  spent) runs at its target and swings once in reach. Melee items have no
  charges; until 2026-12-19 a bot took "no charges" for empty and never
  swung, so Wardens with only their daggers and a Covenant bot stood in
  sight of each other until the round ran out (headless match, seed 1023).
* **Skeletons.** With no enemy player in sight, a bot shoots the nearest
  enemy minion it sees within 1,500 u (field of view, a clear line to its
  head, no fog between) at the head, standing, after its reaction time: any
  headshot kills a Skeleton. Not while saving, planting or Sealing. Until
  2026-12-19 bots shot only players: a Warden stood 10 s behind a Covenant
  Skeleton that guarded the only doorway on its way (seeds 1002 and 1054).

**Cover** (`take_cover`, `bot_find_cover`; headless matches 2026-12-19:
two or more attackers saw 67% of the Wardens killed on their hold, and half
of them died to an attacker they were not fighting). A Warden holding a site
or rotating to one, before a plant, that sees two or more enemies at once
while under fire (an enemy hit it within the last second) falls back: of
the navmesh polygon centres within 640 u (a walk of 800 u at most) that
queries use (`NavMesh::poly_usable`: not a roof), that none of those enemies sees at eye or waist height,
that lie no closer to any of them and that still see the site's centre, the
nearest by walk. It backs off along the path, casting on the way, and holds
there for 2 s, watching the first corner of the path toward the nearest of
them (they come round it one at a time, into its aim); then it goes back to
its post. In cover and seen by several again, it looks for the next cover
after a second. The site in view matters: cover that gave the site up let
the Covenant plant more (its share of the rounds went up); cover that keeps
the planter in sight brought it down. So does being under fire: two enemies
in sight who do not shoot at the bot are no crossfire, and a bot that hid
from them gave up its post for nothing. The rotator in the middle holds no
site and takes no cover.

**Channels.** The carrier presses use with its feet inside the Nexus;
the sealer presses it within 56 units of the Rift. Damage interrupts both
(the rules); the bot presses again.

**Aim and skill** (`defs/bots.gdf`, reloadable with `reload_defs`):

| Setting | Easy | Normal | Hard |
|---|---|---|---|
| Reaction (first sight to first cast; ×0.85–1.35; the view turns after half) | 550 ms | 420 ms | 300 ms |
| Aim error at the first cast (cone) | 9° | 6° | 4° |
| Aim floor (the wander that never settles) | 2.5° | 1.6° | 0.9° |
| Tracking lag behind a moving target | 220 ms | 150 ms | 100 ms |
| Tracking (turn rate, overshoot) | 170°/s, 40% | 260°/s, 25% | 380°/s, 15% |
| Aims at the head | never | 20% | 45% |
| Stops before casting | no | half the time | always |
| Presses of the trigger, at least every (and up to half of it late) | 400 ms | 300 ms | 220 ms |

The playtest of 2026-12-16 found the M5–M8 levels (200–450 ms reactions, an
error that settled to nothing, a trigger pressed every other tick) too fast
and too accurate even on Easy: the levels above aim at an average human
player.

## 6. Utilities (M6)

**Buying.** After the primary, the ward and the Sigil, a bot on a full or
forced buy spends what is left on utilities its skill level throws
(`utility` in `defs/bots.gdf`: Easy only fog, Normal and Hard all five),
one per item, from the side's `utility` list starting at a place that
depends on its slot, so a team carries a mix.

**When** (`bot_choose_throw`, every 16 ticks while the bot is alive, not
fighting and not planting or Sealing). What a utility does comes from its
definition (fog: a field that blocks sight; Sunburst: a Blind; fire: a fire
field; Thunder: a blast; Grave Bell: a summon, M8), so no rule names an item.
In this order:

| Utility | When | Where |
|---|---|---|
| Dragonfire | Wardens, before a plant: the team knows of an enemy (seen or heard in the last 2 s) within 450 u of a plant spot | that plant spot |
| | Covenant, after the plant: a Warden is Sealing | the Rift |
| Thunder | the team knows of two enemies within 450 u of each other (last 4 s), or of one holding the site the bot executes on or the Rift it retakes (within 500 u), 450–1,400 u away (out of its own blast) | between them / on it |
| | the other team's fog within 600 u of the bot's goal | the cloud (it parts it) |
| Fog | Covenant, in the first 8 s of the execute, within 1,600 u of the site | the Wardens' entry (`warden_entry`, or a mapper's choke hint within 600 u of it) |
| | Wardens, retaking or Sealing a planted Rift, within 1,600 u | the Rift |
| Grave Bell (M8) | Covenant, in the first 8 s of the execute, 400–1,600 u from the site | the site's centre (the Skeletons rise there and walk on along the throw, toward the Wardens' entry) |
| | Wardens retaking a planted Rift, 400–1,600 u from it | the Rift |
| Sunburst | executing, retaking, rotating or hunting: an enemy the team knows of (last 2 s) that the bot does not see, 300–1,200 u away | 140 u short of the enemy, and only where cover hides the burst from the thrower |

A utility of the same kind already lying there or in flight, or claimed by
a teammate who has started a throw (the director keeps the team's claims,
`TeamPlan::claim_*`), is not thrown again. After a throw starts the bot
waits 2 s before the next.

**Lineups** (`bot_aim_throw`). A lineup is computed from where the bot
stands: for each strength (short, medium, long) and each arc (low, then
high, at most 75° up), the ballistic aim to the target, flown with the
server's own `thrown_simulate` against the map's brushes, then up to three
secant corrections of the aimed distance (bounces, rolls and fuses make
where it goes off any function of it). The first throw that goes off within
the request's tolerance (120–200 u; a Sunburst may burst up to 240 u above
or below) is used; none: the bot gives up. Mapper hints (`info_nav_hint`
chokes) choose the targets; the throw is always computed.

**The throw** (`BotThrower`): select the utility, stand still (below
20 u/s), turn to the aim at the skill's turn rate, hold the strength's
buttons for 4 ticks, release; given up after 3 s or when a fight starts.
Each release logs `bots: <name> (<level>) throws <fog|sunburst|fire|thunder|grave_bell>`
(the headless utility check, §8).

## 7. Population

With mp_bots enabled a human can take a bot slot even when the world is full. A warmup side change frees a place on the destination side and refills the previous side. Two humans near separate sites occupy both holds.

`mp_bots 1` keeps both Sunder teams at `mp_team_size` players (5): before
the brains think, the host removes the last-joined bot of a team that is
too large and adds bots to a team that is too small (`sv_bots_balance`). A
human who joins a full server takes a bot's place (`sv_bots_make_room`: a
bot of the joining team, else of the other); when the human leaves, a bot
fills the slot again. `bot_fill` fills both teams once; `bot_difficulty`
(0 easy, 1 normal, 2 hard) is the skill of bots added from then on.
`bot_add <name> sunder <team> [difficulty]` adds one Sunder bot by hand.
`bot_debug <slot>` logs a bot's state twice a second (64: every bot).

## 8. Tests

* Unit tests (`tests/unit/bots`, on a programmatic two-site map whose
  navmesh grimc bakes, with a spawn door, a training dummy and a wall):
  the definitions and their built-in copy (`bot_defs_test`), economy, site
  choice and the human holder (`bot_team_test`), sight through walls, field
  of view, blindness and fog (`bot_perception_test`), the throw solver and
  the utility kinds (`bot_utility_test`), the annotations and hints
  (`bot_annotations_test`), a carrier walking to plant, five a side finishing
  a match with no bot stuck, and determinism (`bot_sunder_test`); hearing
  footsteps (after the reaction time), casts at their item's range and a hit
  from behind, the retake (no Seal into a held site, the silent walk in, a
  Seal when it must start now), a human trigger rate where every press
  casts, and an aim that never rests (`bot_awareness_test`, playtests
  2026-12-16 and 2026-12-17); waiting at a Barrier across the way
  (`bot_signature_test`); the routes of a map of two lanes, of an open room
  and of the compiled `ashford_keep`, 15 or more different plays with every
  formation and tempo and none twice in a row, what a small team and an eco
  round may play, and a split, a fake and a lurk staged and walked by five
  bots (`bot_plays_test`, on a map of two lanes); the detour around a
  character in a gap (`bot_sunder_test`); M7–M8:
  walking along a wall, waiting at a timed gate and the post-plant spots
  (`bot_sunder_test`, on a variant of the map with a timed portcullis and
  hints, and the doorway regression on the compiled `ashford_keep`), the
  stage time (`bot_annotations_test`, `bot_team_test`), archetype picks,
  the Barrier and Hex Mark rules, the Grave Bell throw and a match with
  archetypes (`bot_signature_test`); the sealer's job passing to the closest
  Warden when it dies (`bot_awareness_test`); the cover search, a holder
  under fire from two enemies falling back out of their sight with the site
  in view and one that is not under fire keeping its post, a bot with only
  its dagger closing in and hitting, and a bot shooting the enemy Skeletons
  it sees (`bot_cover_test`, on a map with a pillar beside each site's hold);
  a bot getting past its own team's Skeleton guarding the only way
  (`bot_sunder_test`).
* Replay scenarios with bots (`tests/golden/replay/README.md`): `bots_plant`,
  `bots_seal`, `bots_retake`, `bots_save` (Hard bots since the 2026-12-16
  playtest, so the retake's two kills and the Seal fit the 15 s scenario).
* Headless matches (`tools/ci/bot_matches.py`; `dev.py test-bots`; the
  nightly `nightly-bots` job): ten bots play full MR12 matches on
  `spellstrike_ds -nonet -fast`, one process per match and seed; a run
  fails on a crash, a desync of a recorded demo, a match that does not end,
  a round both sides are alive in where no bot moved for 30 s, a bot stuck
  for 10 s, gold above the cap or a buy without the gold. With
  `--check-balance` it also fails when a side wins outside 35–65% of the
  rounds at Normal, Hard bots win fewer than 80% of their rounds against
  Easy bots, or Normal bots throw one of the four utilities less than once
  per match on average (MVP_PLAN M6 exit).

**Headless matches 2026-12-19** (the Wardens' bots: the sealer's job passes
on, cover under fire, melee, Skeletons; §5), `ashford_keep`, GCC 13, this
VM, 80 Normal matches per seed range, the same seeds before and after:

| The Covenant's share of the rounds | Seeds 1000–1079 | Seeds 5000–5079 |
|---|---|---|
| Before | 63.5% of 1,769 | 62.8% of 1,746 |
| The sealer's job passes on | 56.6% | |
| ... and cover (on sight alone) | 55.4% | 53.6% |
| ... and melee | 53.6% | 52.6% |
| ... cover only under fire | 50.5% | 51.2% |
| ... and Skeletons: after | 52.0% of 1,778 | 51.8% of 1,804 |

A run of 40 matches moves by about ±1.5 points. `dev.py test-bots` (20
matches from seed 1000): the Covenant at 48.4% of 434 rounds (65.8% before,
outside the 35–65% gate), two demos deterministic; Hard beat Easy in 94.9%
of the rounds on `ashford_gb` (97.0% before). Tried and dropped, each no
better than noise or worse: rotating Wardens taking only the holds behind
the site (from every Covenant route), the rotator waiting halfway between
the two sites' Wardens' entries instead of the map's middle (it saw the
Covenant stage less: 66.0%), holders throwing the Sunburst, a retake that
remembers the guards for 15 s instead of 5 (more eruptions), cover that
gives the site up (more plants: 66.3%), cover held for 3 s instead of 2,
and cover on any sound as well as a sighting. Before the change, the
Wardens lost 2.6 players before the plant for every 1.9 of the Covenant's;
at a plant the Covenant usually had four or five alive to the Wardens' two
or three, and at even numbers the retake's fights went the Wardens' way.

Then (the same day) Skeletons step aside for a teammate who walks into
them ([minions.md](minions.md) §3): at seed 1019 of `dev.py test-bots` a
Covenant bot fetching the dropped seed had stood behind a Covenant Skeleton
guarding beside it. With it, the same 80 matches per seed range: the
Covenant at 52.9% and 51.2% (no change beyond noise), no bot stuck behind a
Skeleton; `dev.py test-bots` passes every check (the Covenant at 47.1% of
429 rounds, Hard beat Easy in 95.6%).

**Navmesh inside solids (fixed 2026-12-19).** The bake left polygons inside
solid brushes (321 of the 716 polygon centres of `ashford_keep`, most of
them inside the floor slab under the map at z −158, others under pillars).
They were cut off from the spawns, so path queries never used them, but the
code that picks points from polygon centres did: a centre inside a pillar
passed every sight test, and the path to it snapped to the floor beside
the pillar. The bake now clears the spans inside brushes ([nav.md](nav.md)
§1: 395 polygons, none in a solid, the same floor), and the cover search,
route vias, detours and the sightline rule skip the polygons queries do not
use (`NavMesh::poly_usable`; roofs). The 80 matches per seed range play out
exactly as before, with the same rates and stuck reports (the cover search
already dropped points in a solid).

**Open:** a Warden stuck with nothing in its way at (612 559) (seed 1063) and
a bot at (−954 1214) beside a plant spot (seed 5071) stay stuck on a mesh
with no polygon in a solid; (1080 1424) has not come back since the cover
change. Four Covenant bots wedged in one spot (seed 5071) block each other.
A Covenant carrier in a fight keeps the seed in hand and does not cast. A Skeleton's hit is reported to the bot it hits as
a hit by the Skeleton's owner (the alert turns it toward the owner).

**Playtest 2026-12-17** (press-to-fire wands at a third to a half of the
old rate of fire, D-35; the Covenant's plays, §4; the detour, §5),
`ashford_keep`, GCC 13, this VM: 20 Normal matches from seed 1000 passed
every check: 441 rounds, the Covenant at 59.6% of them (50.6% before), no
bot stuck, two demos deterministic. The Covenant's share is inside the
35–65% gate but 9 points up: the Wardens' 2–1–2 hold and their rotation
were made for one group on the shortest path. What part of it comes from
the plays and what from the slower wands was not measured. The 10
Hard-vs-Easy matches on `ashford_gb`: Hard at 97.0% (93.5% before).
**Open:** Warden bots that read a split or a fake (hold the rotator until
the seed is seen, rotate on the second contact).

**Playtest 2026-12-16** (weapon damage halved, D-34; the hearing, retake
and human-like aim above), `ashford_keep`, GCC 13, this VM: 20 Normal
matches from seed 1000 passed every check with the Covenant at 50.6% of the
rounds (M8: 39.8%), no bot stuck, two demos deterministic; the 10
Hard-vs-Easy matches on `ashford_gb`: Hard at 93.5%. Rounds by outcome (20
matches; M8 in brackets): no plant, Wardens eliminate 127 (156), Covenant
eliminate 16 (5); planted, the Wardens Seal 93 (131), the Rift erupts 17
(62), the Wardens die on the retake 192 (123). **Open:** a lone Warden no
longer runs at the Rift, but bot against bot the Covenant now wins 69% of
the planted rounds (M8: 58.5%): with slower, less accurate aim and half the
damage, fights last longer and the side holding positions (after a plant,
the Covenant guards) wins more of them. Measured contributions (each mechanism
turned off alone, 20 matches, before the reaction delay on sounds and the
close-range spray were added): hearing alerts and trigger rates about 11
points each. Candidates: Warden utility on every retake, Covenant guards
that peek less, or a shorter Seal.

Since M8 the headless matches play with archetypes on (`--archetypes 1`,
as `server.cfg`; `--archetypes 0` is the Classic rule set) and also count
the Grave Bell's throws and the signature casts (`bots: NAME (LEVEL)
raises the barrier` / `throws the hex_mark`); with `--check-balance` and
archetypes on, Normal bots must raise the Barrier and throw the Hex Mark
at least once per match on average. Since M7 the default map is
`ashford_keep`. **Open:** on `ashford_keep` Hard bots beat Easy bots in
about 65% of the rounds (64.8% of 196 rounds, 10 matches from seed 2000,
archetypes on), short of the 80% bar: Hard attackers lose to Easy
defenders far more than on the gray box (Hard Covenant won 56% of its
rounds, Hard Wardens 84%). Until that is tuned, `dev.py test-bots` and the
nightly job run the skill matches on `ashford_gb` (same layout, no timed
gate) and every other check on `ashford_keep`.

Measured on `ashford_keep` (GCC 13, this VM), M8, archetypes on: 20 Normal
matches from seed 1000 passed every check with the Covenant at 39.8% of the
rounds, no bot stuck, two demos deterministic, and per Normal match 15.6
fog, 18.1 Sunburst, 7.4 Dragonfire, 19.3 Thunder and 6.1 Grave Bell throws,
63.7 Barriers and 100.1 Hex Marks (the 10 Hard-vs-Easy matches: 64.8%). On
`ashford_gb`, the same run passed every check: the Covenant at 40.8%, Hard at
83.9%, 18.8 Barriers and 83.8 Hex Marks per match.

Measured on `ashford_gb` (GCC 13, this VM), M5: 20 Normal and 6
Hard-vs-Easy matches from seed 1000 passed with the Covenant at 41.7% and
Hard at 83.9% (two recorded demos re-simulated identically); 20 + 10 from
seed 5000 with the Covenant at 39.5% and Hard at 88.4%. M6, with
utilities: 20 + 10 from seed 1000 passed with the Covenant at 43.6%, Hard
at 89.7%, and per Normal match 8.65 fog, 9.4 Sunburst, 3.95 Dragonfire and
6.4 Thunder throws (two demos deterministic); from seed 5000 the Covenant
at 41.0%, Hard at 89.0%, and 9.4 fog, 9.25 Sunburst, 4.2 Dragonfire and
7.65 Thunder throws per Normal match.

## 9. Archetypes and signatures (M8)

With archetypes on (`mp_archetypes 1`, [archetypes.md](archetypes.md)) the
bots pick, cast their signature and use what a Mark tells their team
(`game/server/bot_signature.{h,cpp}`). Like the utility rules, no rule names
an archetype: a role wants a signature by its delivery (a Barrier or a bolt).

* **Picks** (every half second while picks are open:
  `sv_archetype_pick_open`): the Warden rotator (`M` in the 2–1–2 plan) and
  the Covenant bots that lead the execute onto the site centre (even slots)
  want the bolt (the Warlock); the site's holders and the other Covenant bots
  the Barrier (the Wizard). When the team's limit is reached the bot takes
  the other one, else keeps what it has (with a limit of 2 and two playable
  archetypes the fifth player of a team plays the Classic loadout). A pick
  is the recorded player action `archetype`; a bot never asks for what it
  already plays.
* **Arcane Barrier** (checked every 16 ticks like a throw, while alive, not
  fighting and not planting or Sealing; one charge per round): a Warden
  holding or rotating to a site with an enemy the team knows of (last 2 s)
  within 1,800 u of it raises it on the choke hint (or, without one, the
  point 400 u out on the Covenant's approach from the stage point) within
  1,600 u of the site that lies closest to that enemy, between the enemy
  and the site; a Covenant bot raises it 220 u from a teammate who is
  planting (or the planted Rift, while guarding) toward the Wardens' entry.
  The floor point must be 192 u to 85% of the range away, in sight, and not
  within 400 u of a Barrier of the bot's team. The cast (`BotBarrierCaster`):
  stand, turn the view onto the floor point, press only when
  `sv_barrier_placement` takes the view's placement within 96 u of it, hold
  the key 6 ticks (the ghost shows), release; given up after 2 s or when a
  fight starts. Each release logs `bots: NAME (LEVEL) raises the barrier`.
* **Hex Mark**: on the enemy a Warlock bot has just started fighting, once
  its reaction time has passed and the view is on the target, unless that
  enemy is Marked already: one press (the bolt flies at the press), released
  the next tick; once per target per round. Each logs `bots: NAME (LEVEL)
  throws the hex_mark`.
* **Marks**: a Marked enemy is reported to the marker's team every sight
  update (its position, as a report, not a sighting), as the client shows it
  through walls to human players.
* **Grave Bell**: a utility kind of its own (§6).

