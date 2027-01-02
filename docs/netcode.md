# Netcode

The server decides everything; clients send what the player wants and predict their own movement and casts. Offline play
uses the same code over an in-process transport. What a modified client could gain is in [fair-play.md](fair-play.md). Hosting a match is described in
[tools/package/HOSTING.md](../tools/package/HOSTING.md).

| Part | Code |
|---|---|
| Transports, connection, clock sync, simulated lag and loss | `engine/net` |
| Field tables and delta codec, messages, snapshots | `game/shared/net_fields.cpp`, `net_protocol.cpp`, `net_snapshot.cpp` |
| Server: connections, command buffer | `game/server/sv_net.cpp` |
| Server: the snapshots of a client, deltas, events to repeat | `game/server/sv_snapshots.cpp` |
| What a client is told: entities, events; who could be seen; the config strings of a team | `game/server/sv_relevancy.cpp`, `sv_sight.cpp`; `game/shared/team_strings.cpp` |
| Lag compensation | `game/server/sv_lagcomp.cpp` |
| Client: prediction, reconciliation, interpolation | `game/client_net` |
| Client: the own player's projectiles | `game/client_net/cl_own_shots.cpp` |
| What a cast looks and sounds like, for both sides | `game/shared/cast_events.cpp` |

## 1. Transports and connections

`net_transport` selects **GameNetworkingSockets** (`gns`, default: encrypted, address challenge, no proof of the host's
identity) or **ENet** (`enet`, plain UDP for private tests). Server and clients must use the same one. The third
transport is loopback, for the listen server and tests. `net_fakelag`, `net_fakeloss`, `net_fakejitter` and
`net_fakedup` disturb the outgoing traffic of any transport, one way, from a seeded generator.

`NetConnection` adds the handshake, 16-bit sequence numbers with acknowledgements, a reliable ordered channel and an
unreliable sequenced one, keepalive and timeout. Unreliable messages fit one 1,200-byte datagram. Their header has 6
bytes while everything arrives: the 32 acknowledgement bits are sent only in those bytes in which one is missing, so up to
10.

Joining: Hello (protocol, build id, password) → Welcome → **gamestate** (map name and hash, settings, config strings,
baselines) → the client loads the map → `begin` → snapshots. The build id and the protocol number must match, because
both sides need the same definitions; a refusal names both versions. Bump `kNetGameProtocol` whenever a message changes.
Texts only one side may read (its HUD, archetypes, gold) are not in the gamestate: they follow with the first snapshots,
in the words of the player's team, and a client hears of a change only when its own text changed. The hash covers what
the simulation reads of a map (`BspMap::simulation_hash`), not the file: an edited map is refused,
one compiled again with other light is not. A client in the server's process gets the server's copy of the map.

A connection must finish its handshake within 3 s, and one address may hold four unfinished ones. `sv_password` guards
joining and `rcon_password` the remote console, which refuses unencrypted connections; five wrong passwords block an
address for a minute.

## 2. Server side

* **Commands.** Each packet carries the newest three commands, so one lost packet costs nothing. The server keeps a
  small buffer per client and runs exactly one command per tick; when the buffer is empty it repeats the last one
  (*starved*), for up to 16 ticks; then a silent client stands still. It sanitises every value and rejects ticks from
  the future. A command carries its *view time*: the moment of the world that the client's last picture showed, to 1/256
  of a tick. It is at least the newest acknowledged snapshot less seven ticks (three of interpolation, four of the
  clock's play), the commands in the same packet and the jitter, and it never goes back. A client may send 256 packets
  and 10 reliable messages a second; the rest is dropped.
* **Snapshots.** After every tick each client gets a delta against the newest snapshot it acknowledged (ring of 32), at
  most 1,190 bytes and within its `rate`. What does not fit is sent later; both ends know exactly what the client holds.
  The header takes about 6 bytes: the low bits of the tick and the gamestate id, from which the client knows the whole
  numbers, and the counters only when they differ from the delta base's.
  Events are repeated until a snapshot carrying them is acknowledged, so none are lost. When there are more
  than fit, the oldest go first, and the last places are kept for events that are more than sound and light: a kill is
  never crowded out by footsteps.
* **Fields** are described once, in the tables of `net_fields.cpp`: a replicated field needs an entry there and nothing
  else. Remote entities are quantised (origin 1/8 u); the player's own `PmoveState` is sent exactly, so prediction can
  continue from it bit for bit. Their own entity is not sent beside it, and `EntityState::pos` is empty for what has no
  trajectory, except for brush models at rest: prediction needs their exact place.
* **Relevancy.** A client receives teammates, movers, Barriers, enemies its team has marked, and whatever is potentially
  visible (PVS) from its eye; the clusters an entity touches are remembered until it moves. Enemies are sent only when
  no wall hides them from where the player is or soon can be; one a teammate has in sight stays as a dot for the radar.
  An event is told as far as the client may know it: by sight, by ear without a name, or as one of the team. Decoration
  that never changes (glows, sprites, ambient loops) is not sent; the client reads it from the map. A dead player gets
  what its living teammates can see, because it watches them. [fair-play.md](fair-play.md#2-what-a-client-can-know) has
  the rules.
* **Lag compensation.** Hitscan, stream, beam and melee casts of humans are traced against the hit boxes at the
  command's view time: what the caster saw is what is hit. Two limits keep that from hurting the others (section 4).
  Projectiles and bots' casts are not rewound. Chain jumps and aura pulses use the present.
* **Order.** What counts is the tick in which the server runs a command, not when it says it was given. Of two casts in
  one tick both count: whoever is killed by one dies when all commands of the tick have run, so two players can kill
  each other. A tick later the dead do nothing any more, also with commands on their way; only their projectiles fly on.

## 3. Client side

* **Prediction** (`predict_player_cmd`) and `GameWorld::run_player_cmd` share the rules of a
  command in `game/shared/player_step.h`: speed with item, zoom and statuses, the move itself, the zoom key, a leap.
  What a rule adds to a player's step belongs there. The client also predicts choosing an item; the gamestate carries the
  slot and the speeds of every item. On each snapshot the client
  restores the server's state at the acknowledged command and replays the newer ones. Corrections fade out over
  `cl_smooth_time` (0.1 s). Hits, kills, gold and health are never predicted.
* **Casts.** The client runs the server's `spell_step` for its own player: charges, cooldowns, recharges, zoom, kick and
  channels are there at once. What a cast looks and sounds like (`cast_events.h`) is shown in the frame that makes the
  command, once: replays show nothing, and the server's event with the same `GameEvent::command` is left out. The
  client cannot know the secret spread, so it draws the tracer itself only for a cast without spread worth seeing
  (0.5 degrees); other tracers, impacts, hits and damage come from the server. So do Barriers: there may be no room for
  one. It needs the server's spell definitions (`NetGamestateInfo::spells_hash`); with others, casts show when the
  server tells of them.
* **Own projectiles** leave the hand with the cast (`cl_own_shots.h`). They fly along the server's path but in the
  player's own time, ahead of the picture of the others, and fall back to that picture on the way, at four fifths of
  their speed. They wait at walls and pass through people: whom they hit is known when the server says so. The server
  does not send them ahead to make up for a ping, so the target can dodge what they see.
* **Command clock.** Commands should arrive just before the tick that runs them. The client steers its lead by the
  buffer depth the server reports in every snapshot header.
* **Two times.** The own player is shown at the tick of their newest command (`LocalView::tick`), everybody else at the
  interpolation time, a round trip and the buffers earlier. Timers in the own `PlayerState` compare with the first.
* **Interpolation.** Other entities are drawn two snapshots in the past (`cl_interp_ratio`), extrapolate for at most two
  ticks, then freeze. The teleport bit prevents interpolation across a jump. The buffer has one size: the clock keeps
  more distance when the jitter grows, and with that 0.1% of the pictures freeze at 30 ms of jitter and 5% loss, while a
  bigger buffer would show everybody later to everybody.

**Expected prediction errors.** Alone, a player is predicted exactly at any latency; an error of kind `other` is a bug.
Errors of kind `character` are normal: they come from bodies touching, whose commands the client cannot know. An error
counts once, at the snapshot that shows it, with its whole size. A slow by an enemy counts once: the client hears of it
half a round trip late.
`cl_showerror 1` logs each error with its kind, `net_graph 3` shows the counters, `net_clients` and `status` the
server's view.

Known limits: triggers (push, teleport) are not predicted; signatures wait for the server; standing on a wall that
slides players off is predicted as standing; a listen server accepts no remote clients.

## 4. High latency

The game is made for less than 60 ms and playable up to 200 ms. A slow connection costs the one who has it: everything
they see is late. It must not cost the others.

**What a rewind may do.** A shot is judged by the shooter's picture, but

* no picture older than `sv_maxunlag` (0.2 s) counts: enough for 150 ms at 144 pictures a second. With more ping a shot
  falls behind a runner by what is missing, at 200 ms by about 15 units: the body is hit, the head often not;
* a target who has reached cover is judged at most `sv_maxunlag_cover` (0.1 s) back. In cover is a target none of whose
  hit boxes had its centre in view of the shooter's eye at that moment. So nobody is shot who passed the corner more
  than a tenth of a second ago, whatever the shooter's ping, and with 60 ms or less nearly every shot made in time
  still counts.

**What that gives.** `tests/unit/netsim/latency_test.cpp` measures it with the real server, clients, items and network
code and players with perfect aim, and keeps it so:

| Round trip | 0 | 30 | 60 | 100 | 150 | 200 ms |
|---|---:|---:|---:|---:|---:|---:|
| shots at the head of a strafing player, aimed at the picture: heads hit | 32 of 32 | 32 | 32 | 32 | 32 | 11 |
| shots at the chest: hits | 32 of 32 | 32 | 32 | 32 | 32 | 32 |
| heads with 15 ms of jitter and 5% loss | 32 of 32 | 32 | 31 | 32 | 20 | 11 |
| chest with 15 ms of jitter and 5% loss: hits | 32 of 32 | 32 | 31 | 32 | 32 | 15 |
| age of the picture at the server | 58 | 98 | 129 | 167 | 207 | 261 ms |
| advantage of one who peeks over one with 20 ms who waits | | 85 (20 ms) | 86 | 83 | 86 | 86 ms |

(144 pictures a second. At 60 the picture is up to 40 ms older: at 100 ms every shot hits, at 150 ms 11 of 32 heads and
every chest, at 200 ms 7 heads and 12 chests.)

* **A ping does not help a peek.** The one who peeks sees the other earlier by what the picture of the one who waits is
  late: their round trip, the interpolation, the command buffer. The peeker's own ping is not in it. It is the ping of
  the one who *waits* that hurts them: 85 ms at 20 ms, 130 at 60, 170 at 100, 260 at 200.
* **Casts** come at the same rate and look the same at every ping.

`net_clients`, `status` and the log give the age of the pictures each player's shots were judged by, how many were older
than the limit and how many targets had reached cover. A server for players far away can set `sv_maxunlag 0.25`: at
200 ms and 144 pictures a second every head is hit then, and players in the open are hit where they were 0.05 s longer
ago. The limit for cover is not touched by it.

## 5. Load check: `spike_netsim`

`spike_netsim` runs a real server and N headless clients that predict their movement and casts, in one process, with simulated lag
and loss, and exits with 1 when its gate fails. It ships in the playtest package.

```bash
build/linux-gcc/bin/spike_netsim --clients 10 --seconds 30 --lag 50 --loss 2
```

* `--lag` is one way, so 50 means 100 ms round trip. `--bots N`, `--map`, `--jitter`, `--transport gns|enet|loopback`
  and `--showerror 1` vary the run; `--report FILE` writes the tables as Markdown.
* `--matrix` runs 0 ms / 0%, 60 ms / 1%, 100 ms / 2%, 150 ms / 2% and 200 ms / 5% in turn; only the row with 100 ms
  decides the exit status.
* `--connect <host[:port]>` puts the clients on an existing server instead of starting one.
* `--match` counts the traffic of a whole Sunder match between ten bots instead, in a few seconds and without a network:
  the server's own code makes the snapshots that each player would get. The result is the same on every run and every
  machine, so `dev.py test-net` compares it with the usual value (`--expect KB/S`, at most 5% more). A change that saves
  traffic lowers the value there; one that needs more says why. It also prints a hash of every byte sent: a change that
  only makes the server faster leaves it as it was, on every map.

All traffic is given as it is on the wire, here and in `net_clients`: 63 bytes a packet more than the transport is handed,
for IP, UDP and encryption (`kNetWireOverhead`).

The gate: every client connects and stays connected, prediction errors on less than 1% of the checked commands (contact
with other characters excluded), a server tick of at most 2 ms on average, at most 40 KB/s down per client, and at most
0.1% of the characters in a player's view unknown to the client (`sight`; the same line says how many behind walls are
known). The timing depends on the machine: do not run it next to a build.

How many matches a machine carries is measured by `tools/ci/server_farm.py` ([testing](testing.md)).
