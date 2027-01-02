# Fair play

How the game keeps a match honest. The client runs on a PC that belongs to the player, so everything in it can be read
and changed; nothing here trusts it, inspects it or needs a driver on it. Three questions decide what a cheat can gain:

1. **What can it do?** Nothing but press the keys faster. The server simulates everything (section 1).
2. **What can it know?** Little more than the player may know. The rest is not sent (section 2).
3. **What if it plays too well with that?** A player who aims like a program is kicked (section 3).

A change to the protocol, to an event or to a replicated field answers the second question again: who receives it, and
what does it tell them? `tests/unit/netsim/relevancy_test.cpp` is the place to write the answer down.

## 1. What a client can do

A client sends commands (view, movement, buttons), orders (buy, sell, drop, team, ready) and nothing else.

| Attempt | Why it fails |
|---|---|
| speed, fly, teleport, no-clip | the server runs the movement from the commands, one command per tick; more commands wait and are then dropped, copies are ignored |
| cast without charges, faster, out of a wall, through a wall | casts, charges, cooldowns, origin, spread, hits and damage come from the server's world |
| no spread, or aim that allows for it | the spread follows from the match seed. A dedicated server draws a new secret seed for every world (`sv_seed 0`); it is written only into the recording |
| shoot where an enemy was (*backtrack*) | the moment a cast is judged at must fit what the client has seen: not older than the snapshots it has acknowledged, but for the interpolation (3 ticks at most), the play of its clock and its jitter; it never goes back from one command to the next; never more than `sv_maxunlag`, and never more than `sv_maxunlag_cover` for a target who has reached cover |
| lag on purpose | a silent client repeats its last command for 16 ticks, then stands; what it holds back arrives too late and is dropped. Steady latency gains nothing: a peek is not better with it, and who is behind a wall for a tenth of a second is safe from any ping ([netcode.md](netcode.md#4-high-latency)) |
| gold by leaving and joining again | the gold of a leaver stays with the team and goes to whoever joins next |
| floods, malformed or replayed messages | 256 packets and 10 orders a second; what exceeds that is dropped, and a client that goes on is disconnected. Lengths, ranges and ids are checked, and every decoder is fuzzed |
| another build, other definitions, an edited map | refused when joining. This finds mistakes, it is no proof of an honest client |

`net_clients` and `status` print a *record* of each client, and the log has it when a client leaves: how old the pictures
were that its shots were judged by, what was late or lost, which the network does to everybody, and what had to be
corrected or refused. View times are corrected for an honest client in less than one command of a hundred even on a bad
connection, but for a computer that draws fewer than about 20 pictures a second: there it is most of them. Malformed or
flooding messages only come from a broken or modified one.

## 2. What a client can know

Every fact is one of four kinds (`game/server/sv_relevancy.h`):

| Kind | Who is told | What |
|---|---|---|
| seen | whoever could see it within the next moments | the full state |
| heard | whoever is in earshot | the sound, from about where it comes (a grid of a sixteenth of its distance, 16 to 64 units), without a name |
| shared | one team | teammates, gold, charges, the seed, the progress of a plant or a Seal, and enemies a teammate has in sight: a dot on the radar, to 32 units, without speed or direction |
| public | everyone | the score, the clock, who killed whom, movers and Barriers (prediction needs them) |

**Seen.** The PVS of a map only says which rooms can see each other. Of the pairs of places it lets through, four in
five have a wall between them. For enemies `CharacterSight` (`sv_sight.h`) therefore looks along rays, from every place
the player could reach before the next snapshots arrive (latency, interpolation, a lost packet: 0.13 to 0.28 s) to a
body a little larger than it is. Only the fixed walls of the map hide anything: doors, breakables and fog do not. It
errs on the side of telling, because an enemy who pops into view is worse than one known a moment early.
`spike_netsim` measures both errors with dense rays from the eyes of real clients. Ten clients and four bots on Ashford
Keep, 200 ms round trip, 20 ms jitter and 5% loss, six runs of 20 s each:

| | the PVS alone | with the rays |
|---|---|---|
| characters behind walls that the client knows: what a wall hack can show | 13.7% | 2.5% |
| characters in view that the client does not know (the gate: 0.1%) | 0 of 139,702 | 4 of 132,816 |

At 100 ms on three of the shipped maps 0.6 to 4.5% of those behind walls were known. The rays take 0.1 to 0.2 ms of a tick.

**What else gives an enemy away.** These are not told: that a side has spotted or marked an enemy (to the enemy), how
much a hit hurt or what is left of a ward (to anyone but the victim), when somebody buys, an empty focus, a recharge or
a new life out of sight, where in the Nexus the Rift was planted (to a Warden who is far away), and when a text that
only the other side may read has changed. A dead player gets what living teammates can see, and nothing for a corpse as
long as one of them lives. A client without a player is told of no character.

`sv_occlusion 0` and `sv_pvs 0` switch the two tests off, to look for errors in them.

## 3. Who aims like a machine

An aim bot sends legal commands, so no rule can refuse them. The **conduct monitor** (`game/server/sv_conduct.h`)
counts how often the aim of a human shows a pattern that programs leave:

| Sign | Counted | Stands out from |
|---|---|---|
| round trips | the view jumps to an enemy for the tick of a cast and back | 10% of 20 casts |
| one-tick snaps | a turn that ends in a cast happened in one tick, still before and after | 75% of 10 turns |
| instant reactions | from a view held still, a cast hits within 109 ms after the enemy came into sight | 60% of 8 casts |
| same point | one turn after another ends at the same point of the body, to a fifth of a head's radius | 50% of 12 turns |
| locked aim | the aim follows the enemy in the same tick by the same angle | 40% of 96 ticks |

One sign proves nothing. **A player for whom two stand out is kicked** with the text "suspected cheating", and the log
has the counts. With `sv_conduct_kick 0` there is only the log. The gold of a kicked player stays with the team, as that
of everyone who leaves. Bots are not watched, and a listen server kicks nobody.

The signs are judged after every command, so honest aim must not reach two at any moment. `conduct_test.cpp`
(`tests/unit/spells`) measures that with simulated hands and simulated programs:

| Simulated matches of 75 duels | Kicked |
|---|---|
| 2,000 with hands from a beginner's to better than anybody's, on computers with 64, 32, 21 and 16 pictures a second | 0; one sign in 22, nearly all with the fastest hands at 16 pictures a second |
| 40 each with a silent aim bot, a snapping one, and two that turn smoothly like a hand | all, after 18 to 41 casts at the median and 73 at most (25 to 62 s of duels) |
| 40 with a trigger bot | none: it shows one sign |

**These hands are a model**, so how often a real player is kicked by mistake is not known. Before a match that counts,
play some with `sv_conduct_kick 0`, look at the counts of honest players (`conduct`), and correct the limits in
`sv_conduct.cpp`.

A kicked player can connect again, and the counts begin anew. Only a new `sv_password` keeps somebody out.

## 4. When a kick is disputed

Nobody has to review anything. This is for a player who says that they did not cheat, and for correcting the limits.

1. Run the server with `sv_autorecord N`: it keeps the last N matches. A recording holds every command, join, order and
   the seed, so it is the whole match and not a description of it. It has names and must not be public while its players
   play on.
2. `conduct` prints the counts of the running match; `demo_verify <recording>` plays one again, checks that the
   match is the same as it was, and prints its counts. A recording needs the build that made it.
3. `playdemo <recording>` in a client shows the match, `demo_watch <player>` through the eyes of any player, and
   `demo_jump <seconds>` goes to a moment of it.
4. The log has the counts and the record of the client. `kick` removes a player by hand.

What no server can prevent: a program that aims with human errors at an enemy who is in view, another person or a second
screen telling where enemies are, a brighter picture. Known limits of this game: projectiles, thrown items, dropped
items, fields and minions follow the PVS and not the finer test; Barriers are public; a solid
brush counts as a wall even when its faces are not drawn; fog hides nothing from a modified client; ENet is not encrypted; a recording does
not hold `sv_unlag`, `sv_maxunlag` and `sv_maxunlag_cover`, so play it with the settings of the match; the random numbers of spells are
quick, not cryptographic; a listen server is as honest as its host.
