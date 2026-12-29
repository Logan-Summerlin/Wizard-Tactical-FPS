# Bots

Bots fill both Sunder teams (`mp_bots 1`), so the game is playable offline and maps can be tested without people. All of
it is game code in `game/server/bot_*.cpp`; `engine/nav` only answers path questions.

| Part | Code |
|---|---|
| Skills, names, buy lists | `content/defs/bots.gdf`, `bot_defs.cpp` |
| What the map offers: plant spots, holds, routes | `bot_annotations.cpp`, `bot_routes.cpp` |
| What a team knows, its plan, rotations and retakes | `bot_director.cpp`, `bot_plays.cpp` |
| Sight and aim point | `bot_sight.cpp` |
| One bot: goal, movement, aim, channels, buying | `bot_sunder.cpp`, `bot_cover.cpp` |
| Throws, alternate spells and walls, signatures | `bot_utility.cpp`, `bot_arsenal.cpp`, `bot_signature.cpp` |
| Team size, difficulty, console commands | `sv_bots.cpp` |

## 1. Principles

* **Bots are players.** A brain produces a `UserCmd` per tick and the same actions a human's console would (`buy`,
  `drop`). The world knows only a flag, and demos replay without any bot code.
* **Fair information.** A bot acts on what it or a teammate saw or heard and on what the HUD shows its team. Difficulty
  changes reaction and aim, never knowledge.
* **Deterministic.** Seeded random streams and `det_*` math: the same world and seed give the same match.
* **Rules read definitions.** What a spell is for follows from its data (blocks sight, blinds, burns, heals, is a wall),
  so a new item of a known kind is used without new code. No rule names an item.

## 2. How a round is played

**Map tables** are built at load from the Nexus volumes, spawns and `info_nav_hint` points; [maps.md](maps.md) lists the
hint kinds. Missing hints are derived. The Covenant's routes to a site are found on the navmesh: ways that are separated
by walls for at least 600 u and at most 1.5 times as long as the shortest.

**Covenant.** Each round draws a play that differs from the last one: a site, a formation (*stack* one group, *split*
two routes to one site, *lurk* one bot waits at the other site, *fake* two show at the other site first), a tempo (rush,
default, late) and the routes. Groups wait at staging points 900 u short of the site; the execute time follows the
length of the routes, so it scales with the map. The carrier plants, the others then guard the Rift.

**Wardens.** Two holders per site and one rotator; a human counts as the holder of the nearest site. They rotate on
information: a plant, enemies near a site, the seed's carrier seen. After a plant they gather and enter together, clear
the site and let the nearest bot Seal, or save their equipment when nobody can finish a Seal any more: the way there,
what is left of the Seal and the Sigil count.

**A dropped seed** has one fetcher, the bot with the shortest way. It keeps the job while it lives.

**Perception.** Sight: 120° and 4,000 u, a clear line to the eyes, chest or shins, no fog, checked every 6 ticks.
Hearing: running steps to 1,100 u, casts as far as their sound carries, with an error of 15% of the distance. A sound
never replaces what someone sees at that moment. A plant is known to the Wardens when one of them sees the planter or is
near enough to hear the call (1,400 u). What one bot knows its team knows.

**Fighting.** A new target starts the reaction time; the aim error then settles to a floor and keeps wandering. A bot
aims at the part of the target that shows, strafes, stops to cast as often as its skill says, and presses the trigger at
a human rate. A Warden under fire from two enemies falls back to cover that still sees the site.

**Movement** follows navmesh corners with local avoidance. A stuck bot jumps, asks the teammate in its way to step
aside, takes a detour, and after 10 s logs `bots: <name> stuck`, which fails the headless checks. Before a wall it
breaks it, walks round or waits; it avoids enemy glyphs it can see.

**Utilities** are thrown at computed lineups: the aim is solved from where the bot stands with the server's own flight
code.

## 3. Trying things out

| Command | Use |
|---|---|
| `mp_bots 1`, `bot_difficulty 0..2`, `bot_fill` | fill the teams, set the skill of bots added from then on |
| `bot_add [name] [idle\|wander\|sunder\|<route>] [team]`, `bot_kick` | single bots; routes come from `content/maps/<map>.route.gdf` |
| `bot_goto <name> <x y z>\|stop`, `bot_use <name> 0\|1` | cheats: send a bot to a place, where it stays until `stop`; hold its use key |
| `cl_debug "bots navmesh"` | draw goals, paths and the navmesh ([client.md](client.md#6-useful-commands)) |
| `bot_debug <slot>` | log one bot's state twice a second (64: all) |
| `bot_annotations [hints]` | print the map tables, or derived points as entity text for a map |

`python3 tools/dev.py test-bots` plays headless matches on every shipped map and fails on a crash, a desync, a stuck
bot, a round in which nobody moves, an economy error, a side winning outside 35–65% of the rounds, or Hard not beating
Easy. A single match: `spellstrike_ds -nonet -fast -matches 1 +mp_mode sunder +mp_bots 1 +map <map>`. Results of 20
matches move by several points between seeds; do not tune against one run.

## 4. Known limits

Bots do not zoom, never use the Wind Leap, and never take a drop or jump link (the navmesh has none). They play their
plan wherever a human teammate goes, and do not tell the human what it is. On `ashford_keep` Hard beats Easy less
clearly than on the test keep, so the skill check runs on `ashford_gb`.
