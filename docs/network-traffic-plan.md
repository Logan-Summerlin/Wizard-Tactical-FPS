# Plan: half the network traffic of a match

**Status:** steps 0, 1 and 3 are built ([what they gave](#what-steps-0-1-and-3-gave)). Steps 2, 4, 5, 6 and 7 are
**shelved**: designed below, not scheduled. "Today" in this document is the state before the first step, commit
`5950e89`. Its sizes are measured; the sizes after each step were computed from the same matches ([section
6](#6-how-this-was-measured)).

**In short:** a server sends each player 13 kB/s in a whole match and 21 kB/s while everybody runs and casts. Most of
that is said twice, said again after it has arrived, or packed too wide. Five changes to the encoding remove 49% of a
whole match and 62% of the busy case. The game keeps its 64 snapshots a second and nobody sees anything later. A sixth
change sends fewer packets to players who are not near a fight; with it a whole match needs 60% less.

## What steps 0, 1 and 3 gave

| kB/s on the wire, per player | Before | After | |
|---|---:|---:|---:|
| Whole match, five maps | 13.3 | 10.0 | −25% |
| Busiest 1% of its seconds | 29.9 | 24.2 | −19% |
| Busy, ten clients over UDP, Ashford Keep | 20.4 | 14.5 | −29% |
| Busy, ten clients over UDP, Frostmere Harbor | 20.9 | 15.5 | −26% |
| Client to server | 6.7 | 6.5 | −4% |

60 ms round trip and 1% loss, 64 packets a second in both directions as before. The goal of half is not reached; that
takes the shelved steps.

**The game is the same.** The builds before and after played the same matches against a simulated network: 1,120
combinations of ping (0 to 300 ms), jitter (to 40 ms), loss (to 20%), duplicated packets and frame rate (15 to 500), on
eight maps, with Sunder bots, movement, casts aimed at the picture, deaths and restarts. Every tick of the server and
everything each client showed in every frame was compared bit for bit. With room for everything in each packet there was
no difference.

With the real limit of 1,200 bytes one remains. A packet that was too full now holds more, so a dropped item or the
spark of an impact comes a packet or more earlier. Which of several sounds or sparks gets the last place can change too,
and whoever touches a character whose place now comes in time is predicted against the newer place. In 350 ordinary
matches, with up to 150 ms and 5% loss, no frame differed; it took heaps of items and ten players in one place, or heavy
loss.

## 1. The goal

Half the bytes a server sends for a match, counted as IP packets: encryption and headers included.

| Kilobytes a second, per player | Today | Goal | After steps 1 to 5 | After step 6 |
|---|---:|---:|---:|---:|
| **Whole match:** Sunder 5v5, with freeze times and dead players | 13.2 | 6.6 | 6.7 (−49%) | **5.3 (−60%)** |
| **Busy:** all ten run, jump and cast without a pause | 20.7 | 10.3 | **7.9 (−62%)** | 7.2 (−65%) |
| Busiest 1% of the seconds of a whole match | 29.8 | | 12.5 | 12.5 |

A match of ten players takes ten times as much. People probably lie between the first two rows: they look around and
move more than bots do, but they also wait and die.

The goal is about the traffic *from* the server: it is the larger part, and the only one in the
[hosting calculation](hosting-regions.md). Players send 6.7 kB/s each in return. Step 7 brings both directions
together to half.

**What may not get worse:**

* 64 snapshots a second and two ticks of interpolation whenever an enemy, a projectile or a hit concerns the player.
* The hit table and the peek table in [netcode.md](netcode.md#4-high-latency).
* Prediction errors, and the characters in view that a client does not know: the gate of `spike_netsim`.
* What a client can know ([fair-play.md](fair-play.md#2-what-a-client-can-know)).

## 2. Where the bytes go

One packet to one player, 60 ms round trip, Ashford Keep:

| Bytes | Whole match | Busy | |
|---|---:|---:|---|
| IP, UDP and encryption | 63 | 63 | the same for every packet, whatever is in it |
| Header of the connection | 10 | 10 | 4 of them say that the last 32 packets arrived |
| Header of the snapshot | 18 | 18 | counters that hardly change, in full |
| The player's own state | 10 | 31 | exact numbers the client has already predicted |
| Teammates | 45 | 107 | |
| The player's own character | 11 | 27 | **the client throws it away** |
| Enemies, projectiles, other things | 16 | 0 | in the busy run the teams never met |
| Events, sent the first time | 5 | 11 | |
| Events, sent again | 18 | 45 | **one copy is needed, five are sent** |
| The rest | 5 | 2 | changed texts, markers |
| **Together** | **201** | **314** | |

One more waste hides in the rows of the characters: **every position is sent twice**, once rounded and once exactly.
`GameWorld::fill_entity_state` copies the origin to `pos.base` also for things that do not fly. That is 22 and 64 bytes
of each packet.

## 3. The steps

Each step stands alone, can be released alone and is measured before the next one begins. All change the protocol: raise
`kNetGameProtocol` each time. Servers and players need the same build anyway.

| Step | Whole match | Busy | Size | Risk |
|---|---:|---:|---|---|
| Today | 13.2 | 20.7 | | |
| 0 Count the traffic | | | small | none |
| 1 Say nothing twice | 11.2 (−15%) | 15.7 (−24%) | small | low |
| 2 Events: two copies, packed | 10.0 (−25%) | 12.4 (−40%) | medium | medium |
| 3 Short headers | 8.8 (−33%) | 11.3 (−45%) | small | low |
| 4 Tighter characters | 7.3 (−45%) | 9.7 (−53%) | medium | low |
| 5 "As you predicted" | 6.7 (−49%) | 7.9 (−62%) | medium | medium |
| 6 Half the packets away from a fight | 5.3 (−60%) | 7.2 (−65%) | large | **high** |
| 7 Client to server | | | medium | medium |

kB/s per player, each row with all steps above it.

### Step 0: count the traffic (built)

Without this nobody can tell whether a step worked, and a doubling has gone unnoticed before
([engine-audit-work.md](engine-audit-work.md)).

* `spike_netsim` and `net_clients` report bytes on the wire: the payload plus 63 bytes a packet. Today they leave those
  out.
* `spike_netsim` gets a mode that encodes the snapshots of all ten players of a bot match, without sending them. With a
  fixed seed the byte counts are the same on every machine, so unlike timings they can be a gate in CI.
* `test-net` fails when the traffic is more than 5% above a committed value. Each later step lowers that value.

### Step 1: say nothing twice (built)

* `Relevancy::view_as` leaves out the player's own entity. `NetClient::interpolate` skips it and the client draws the
  player from `PlayerState`. Its tier must stay `Seen`, because events ask for it.
* `fill_entity_state` and `reduce_to_radar` no longer fill `pos.base` for things without a trajectory. **Except brush
  models:** prediction needs the exact place of a door at rest (`cl_predict.cpp:171`).

**Tests:** `relevancy_test`, prediction on a mover, `test-render`.

### Step 2: events in two copies (shelved)

Today an event is repeated in every snapshot until one that carried it is acknowledged: about five times at 60 ms, more
with a higher ping.

* Send an event in two snapshots in a row. If the first is lost, the second still comes before the event is due, because
  the picture is two ticks late.
* Send it again only when both are known to be lost: no acknowledgement after the round trip plus two ticks. So none is
  lost for good, as now.
* Give events a running number per client, by which the client drops copies. Today "complete up to tick N" does that,
  and it cannot express a gap.
* Pack by kind: a 16-bit entity reference, a position relative to its entity, a 12-bit normal, and the command as a
  distance from the acknowledged one. The average shrinks from 190 to about 95 bits.

Order (kills before footsteps) and the filter of `tell_event` stay as they are. **Watch for:** packets lost in a row.
**Tests:** every kill and damage event arrives exactly once at 5, 10 and 20% loss and with bursts of lost packets.

### Step 3: short headers (built)

* **Connection, 10 → 6 bytes:** of the 32 acknowledgement bits only the bytes in which one is missing are sent.
* **Snapshot, 18 → about 5 bytes:** the low bits of the tick and of the gamestate id; the command buffer in 4 bits;
  the counters (starved, lost, choked) only when they change; the server's frame time twice a second.

**Tests:** `connection_test` with loss, reordering and wrapping numbers; `net_fuzz` and `snapshot_fuzz`.

### Step 4: tighter characters (shelved)

* Send the position as the difference from where the last acknowledged snapshot and its speed would put the character.
  That is usually a few eighths of a unit: 6 bits instead of 20. The precision stays 1/8 unit.
* Send angles and speed as small differences too: yaw to 0.09°, pitch to 0.35°, speed to 1 u/s. They are only for the
  picture, hits are decided by the server's own values.
* Name the few changed rare fields by number, instead of one bit for each of up to 43 fields.

`net_fields.cpp` stays the one place that lists fields: this is a new kind of field there, not a second encoder.

**Watch for:** the speed also moves the boxes of others in the prediction. Errors of kind `character` may not increase;
if they do, keep 1/8 u/s within touching distance. **Tests:** `net_fields_test`, `latency_test`, `snapshot_fuzz`.

### Step 5: "as you predicted" (shelved)

The client calculates its own movement bit for bit like the server: of 68,306 commands compared, 97% gave exactly the
same state. Today the server sends the result all the same, as raw 32-bit numbers.

1. With its newest command the client sends a 32-bit hash of the `PmoveState` it predicted. `CmdSlot::state` already
   keeps that state and never overwrites it.
2. The server runs the command and hashes its own result.
3. If they agree, one bit says so, and both ends use that state as the base of later differences. If not, or if the hash
   was lost, the server sends the state as today, equally fast.

The server never takes anything from the client: a false hash only spoils the liar's own picture. Gold, health, charges
and statuses are sent as now. **Tests:** loss of the packet with the hash, a teleport, a death, a push by another
player, a false hash.

### Step 6: half the packets away from a fight (shelved)

In a whole match 49% of the time no enemy, projectile or hit concerns a player: freeze time (28%), being dead, or
walking across the map. Then a snapshot every second tick is enough. The server decides anew each tick, for each client:

* **Send now** if the client is told of a living enemy or a projectile, of a hit, a kill or a round event, of a sound
  that is not its own team's, or if step 5 found a difference; and for half a second after that.
* **Otherwise** send every second tick.

So the first picture of an enemy is never held back. Only what the client is told in the same snapshot may decide.
Otherwise the rhythm of the packets would betray an enemy behind a wall.

What has to change with it: `kLeadWindow` counts snapshots and has to count ticks, and the interpolation has no spare
snapshot while they come every second tick.

**This step needs a decision after measuring.** Teammates must stay as smooth as today (0.1% frozen pictures at 30 ms
of jitter and 5% loss), and the peek table must not move. If either fails, use it only in the freeze time and for the
dead.

### Step 7: client to server (shelved)

* Pack commands: view time and number relative to the last snapshot, directions in two bits, and the older two as
  differences. With the hash of step 5 a packet shrinks from 105 to 94 bytes.
* A dead or frozen player (47% of the time) sends every second tick. They cannot move, so the server repeating a command
  changes nothing; it must not count as *starved*. The client returns to 64 a second before the freeze time ends.

| Both directions, kB/s per player | Today | After step 6 | After step 7 |
|---|---:|---:|---:|
| Whole match | 19.9 | 12.0 | 9.9 (−50%) |
| Busy | 27.4 | 13.9 | 13.2 (−52%) |

## 4. Order and decisions

1. **Steps 0, 1 and 3 first.** They are small and safe. *Done; the rest is shelved. The order below holds if it is
   taken up again.*
2. **Then 2, 4 and 5.** Measure. With people playing, this may already be half.
3. **Step 6 only if the measurement calls for it.** It is the one step that could be felt.
4. **Step 7 last,** or never if only the server's bill counts.

For every step: `dev.py lint`, `test`, `test-sanitize`, `test-net` and `test-fuzz`; the tick stays below 2 ms on
average; netcode.md is updated, fair-play.md too where a client is told something else.

**What it is worth.** At the 15 kB/s of the [hosting plan](hosting-regions.md), 500 players day and night use 19.7 TB a
month. With steps 2, 4 and 5 it would be about 10 TB, well within the 18 TB that are included, which saves $17. It does
*not* fit more matches on a machine, because there the processor is the limit, at about 20 matches a core. Players on
weak connections gain most: the busiest seconds shrink by more than half.

## 5. The attached analysis, compared with our game

Most of what *Multiplayer FPS Network Traffic Optimization* recommends is built: differences against acknowledged
snapshots, filtering by sight and hearing, decoration drawn from the map, trajectories for projectiles, prediction,
interpolation, redundant commands, a byte budget per client, unreliable snapshots. What it adds here:

| Advice | Here |
|---|---|
| Change masks, quantization, compact fields | steps 1, 3 and 4 |
| Selective reliability, no needless retransmission | step 2 |
| Different rates for different things | step 6 |
| Automatic checks for regressions, counted with all overhead | step 0 |

**Not recommended:**

| Idea | Why not |
|---|---|
| 32 snapshots a second for everybody (`sv_snapshotrate 32`) | The picture of the others would be two more ticks late: 31 ms on every peek |
| 128 a second, the upper end of its table | Twice the packets, and 63 bytes of each are overhead |
| No encryption | It would save up to 35 bytes a packet, but everybody on the way could read and change the match |
| Entropy compression | After step 5 a payload is about 42 bytes with nothing left to repeat |
| Teammates at half rate during a fight | Another 1% of a whole match, for a second clock per character |
| Collecting messages before sending | Saves packets by adding delay |

## 6. How this was measured

On 1 January 2027, commit `5950e89`, in a virtual machine, with a changed copy of the server that is not in the
repository.

* **On the wire:** `spellstrike_ds` with ten `spike_netsim` clients over GNS, packets counted at the network interface.
  Each has 63 bytes more than what the game hands to the transport, in both directions.
* **Whole match:** four maps (Ashford Keep, Mirewood Abbey, Emberforge, Velthar Spire), six minutes each, ten hard bots
  in Sunder. Each bot had a virtual client at 60 ms and 1% loss. Frostmere Harbor gave the same picture.
* **Busy:** ten real load-test clients on Ashford Keep and Frostmere Harbor, 36 s each, freeze time and pauses cut to a
  second.
* **After each step:** for every snapshot the bits of the proposed encoding were counted, with its own acknowledged
  base and its own events. The count for *today* gives 141.0 bytes where the real connections had 141.5.

**With a higher ping the gain grows:** busy at 150 ms and 2% loss it is 25.6 → 8.4 kB/s after step 5 (−67%).

**Not covered:** the sizes after each step were computed before any was built, so what steps 2, 4, 5, 6 and 7 do to the
picture, to prediction and to the processor is open. Steps 2 and 4 leave out some small costs, such as the numbers of
the events; expect a few bytes more. Step 5 assumes that 97% of the states agree, as in the load test. The saving for
dead and frozen players in step 7 is calculated, not counted. No person has played in any of these matches, and bots
stand still more than people: measure a real match with step 0.