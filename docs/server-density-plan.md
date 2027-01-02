# Plan: 30 matches on one $6 server

**Status:** a plan. Nothing of it is in the game yet. The server changes of stage 1 were built and measured as a
prototype outside the repository; the traffic changes of stage 2 were computed from whole matches, but for the events,
which were also built.

**The goal:** 30 servers of Spellstrike at once, ten players each, on one Vultr `vhp-1c-1gb-amd` (1 shared vCPU, 1 GB
RAM, 25 GB disk, $6 a month), with less than 5 TB of traffic a month. Gameplay, gunplay, movement and graphics stay as
they are.

**In short:**

| All 30 matches full, day and night | Needed | Today | After the plan | |
|---|---:|---:|---:|---|
| **Traffic** a month | < 5 TB | 7.9 TB | **3.4 TB** | computed from whole bot matches |
| **Memory** of all servers | < 700 MB | 564 MB, 670 at the start | **307 MB** | measured |
| **Processor**, one core of the test machine | < 80% | not possible: 100%, ticks are skipped | **73 to 83%** after stage 1, about **70 to 75%** after stage 2 | measured; the last value computed |

* **Traffic and memory fit** with room to spare. The traffic even stays inside the 4 TB that cost nothing extra.
* **The processor is the limit, and it is tight.** The prototype carried 30 full matches on one core of our test machine
  without a skipped tick, with about a fifth of the core to spare. Whether a *shared* Vultr core can do that all day is
  unknown. Stage 0 finds out for a few cents, before anything is built.
* **If it cannot:** two of the same servers with 15 matches each cost $12, bring 6 TB, and one failure ends half as many
  matches. That is the safer purchase in any case ([section 7](#7-if-one-core-is-not-enough)).

## 1. What the machine allows

**Traffic.** Vultr counts only [what a server sends][usage]; what players send to us is free. The plan has 2 TB, each
account gets [another 2 TB][caps] a month for all its machines together, and beyond that a GB [costs $0.01][rate]. So
5 TB would cost $10 on top of the $6.

[usage]: https://docs.vultr.com/support/platform/billing/how-is-bandwidth-usage-calculated
[caps]: https://docs.vultr.com/support/platform/billing/how-are-bandwidth-caps-calculated
[rate]: https://docs.vultr.com/support/platform/billing/what-is-the-bandwidth-overage-rate

5 TB for 300 players over 730 hours is **6.3 kB/s for each player, on average**. Today it is 10.0. That is enough for
189 players day and night, so with matches that are half empty today's build is already below 5 TB. This plan reaches
the goal with every place taken all the time.

**Memory.** Of 1 GB a small Linux needs 150 to 200 MB. That leaves about 700 MB, or 23 MB for a match.

**Processor.** A tick lasts 15.6 ms, so each of 30 matches gets 0.52 ms of it if the core does nothing else, for
everything: simulation, snapshots, encryption and the kernel's work. At 80% load ticks still started on time in our
tests; above that they wait for each other. Less is better, because other customers use the same processor.

## 2. Where we are

30 servers on one core, ten real clients each over encrypted UDP, all running, jumping and casting without a pause,
every match recorded as the [hosting guide](hosting-regions.md) has it:

| | Today | Prototype of stage 1 |
|---|---:|---:|
| Core in use | 100% | 73 to 83% |
| Ticks skipped in 15 s | 333 | 0 |
| Longest tick | 217 ms | 4 to 10 ms |
| 99% of the ticks start at most this late | | 0.8 to 2.5 ms |
| Memory of all servers | 566 MB | 307 MB |
| Matches that pass the gate of `spike_netsim` | **0 of 30** | **30 of 30** |

Measured in turns with 15 servers, so that today's build has room, **one match of ten people needs 4.8% of the core
today and 2.8% with the prototype (−43%)**. Other matches cost less:

| Compared with ten people | |
|---|---:|
| Five people and five bots | 80% |
| One person and nine bots | 55% |
| Nobody, asleep (`sv_hibernate`) | 4% |

A bot needs no snapshots and no encryption, so a full match of people is the worst case. The numbers of this plan are
for 30 of them.

### Where the time goes

| Share of a server's time | Today | Prototype | |
|---|---:|---:|---|
| Encoding snapshots | 32% | 18% | a third of it looked for changed texts, for every client in every tick |
| Kernel: sending, receiving, switching | 17% | 19% | |
| Movement and traces | 13% | 12% | |
| Network library, encryption, clock, locks | 18% | 21% | |
| What each client may know | 5% | 8% | |
| Everything else | 15% | 22% | |

The prototype's shares are of a smaller total, and were taken before the last two parts of step 1.3. Neither column has
recordings, which are 15% of today's cost.

### Where the memory goes

Each server has 18.5 MB of its own; 11 MB of program and libraries exist once for all of them.

| MB | | Needed by a server? |
|---:|---|---|
| 9.9 | the map file, kept whole | a third of it. The rest is triangles, lightmaps and light for the client |
| 4.4 | snapshots and events of ten clients | yes |
| 2.0 | world, items, bots | yes |
| 2.2 | libraries, console, static tables | yes |

**A trap:** while it loads a map a server needs up to 35 MB, because the file is in memory twice. 30 servers that start
together peaked at 670 MB. Started 0.3 s apart, those of the prototype never passed 307 MB.

### Where the traffic goes

A packet has 156 bytes on average, and **69 of them are not ours**: 63 for IP, UDP and encryption, 6 for the connection.
So sending fewer packets saves as much as making them smaller.

| kB/s per player | Share of a match | Today | Stage 2, smaller packets | and fewer packets |
|---|---:|---:|---:|---:|
| Freeze time, end of a round | 33 to 41% | 7.0 | 5.2 | **1.8** |
| Dead, watching | 9 to 16% | 11 to 13 | 7.0 | **3.9** |
| Alive, nobody near | 18 to 27% | 10.1 | 5.9 | 5.9 |
| Alive, in a fight | 23 to 29% | 13.3 | 7.1 | 7.1 |
| **Whole match, four maps** | | **10.0** | **6.1** | **4.3** |
| Busiest 1% of the seconds | | 23.7 | 10.6 | 10.2 |

(60 ms round trip and 1% loss. At 150 ms the three values of a whole match are 12.2, 6.5 and 4.6.)

## 3. What does not change

* 64 ticks a second. 64 snapshots a second for every living player while a round runs. Two ticks of interpolation.
* Lag compensation, the hit and peek tables of [netcode.md](netcode.md#4-high-latency), and prediction.
* What a client can know ([fair-play.md](fair-play.md)).
* Every picture and sound. All changes are in the server, the network code and the shared collision queries; nothing in
  rendering is touched. Others' view direction arrives to 0.09° (up and down to 0.35°) and their speed to 1 unit a
  second. Both are only for drawing them: hits are decided by the server's own values.

**How that is checked.** The prototype replayed recordings of 150,000 ticks on all five maps: every state was the same,
bit for bit, as in today's build. The snapshots of whole matches had the same sizes before and after the changes to the
encoder, and the unit tests of the simulation, the network and the bots pass. Each step below has to do the same.

## 4. The steps

Every step stands alone and is measured with the farm test of stage 0.

### Stage 0: measure the real machine (small; do this first)

1. Bring the test into the repository as `tools/ci/server_farm.py`: N servers pinned to one core, clients on the others
   or on another machine, and a report of core use, late ticks, skipped ticks, memory and the gate of `spike_netsim`.
2. Rent a `vhp-1c-1gb-amd` for a few hours ($0.008 an hour), and a second, larger machine in the same region for the
   clients.
3. Run today's package with 5, 10 and 15 recorded matches, each for 30 minutes, at different times of the day. Note the
   use of the core, the `steal` column of `vmstat 5`, and late ticks.

**Decide with the result.** Stages 1 and 2 together bring a recorded match to about 52% of what it costs today.

| One match on Vultr with today's build | 30 matches after stages 1 and 2 | So |
|---|---|---|
| up to 4.8% of the core (our test machine) | 75% or less | go on |
| 4.8 to 5.5% | 75 to 86% | go on, but plan for two machines |
| more, or `steal` above 5% | no room | two machines or a larger plan; the work still halves the cost |

### Stage 1: a cheaper server (no change of the protocol)

Built as a prototype, but for 1.8. Together −43% of the processor and 18.5 → 9.9 MB for a match. The prototype also
sent events in two copies (2.1), so a small part of the 43% belongs to stage 2.

| Step | What | Where | Processor, memory | Size |
|---|---|---|---|---|
| 1.1 | **Load only what a server reads.** Read the lumps for entities, planes, nodes, leafs, visibility, models, brushes and navmesh; take which brushes one can see through and the surface of each brush from the faces while loading, then free the faces | `engine/bsp/bsp_map`, `map_rules_sight.cpp`, `gw_world.cpp` | **−8.6 MB**, and no peak of 35 MB when the file is not read whole first | medium |
| 1.2 | **Look for changed texts only when one changed.** Compare the serial of the table with that of the delta base before walking through every text | `net_snapshot.cpp` | **−19%** for 1.2 to 1.4 together | tiny |
| 1.3 | **Compare before converting.** A field whose 32 bits are the same needs no rounding; write bits eight bytes at a time; walk through the entities that exist, not all numbers; remember in which part of the map an event lies, since every client asks | `net_fields.cpp`, `bitstream.h`, `sv_relevancy.cpp` | | small |
| 1.4 | **Collect the brushes near a player once per move.** A move asks the same few brushes again and again. Ties between brushes do not depend on their order, so the results are the same | `collision_trace.cpp`, `pmove_world.cpp` | movement takes 40% less; the client's prediction gains too | medium |
| 1.5 | **Hash the world once a second in a recording,** not every tick. A replay still finds any difference, to the second instead of the tick | `gw_world.cpp`, `sv_demo.cpp`, a new demo version | **−15%** | small |
| 1.6 | **No thread for the network library.** GNS can be polled by us (`SteamNetworkingSockets_SetManualPollMode`): once before the tick and once after the snapshots | `gns_transport.cpp` | **−7%**, and a tenth of the switches between threads | small |
| 1.7 | **Take turns.** Each server starts its ticks at its own place in the 15.6 ms: number 7 of 30 at 7/30 | `tick_pacer.h`, `spellstrike_ds` | none, but ticks start on time: with 30 servers 3% instead of 7% came more than 1 ms late, on a fuller core 43% instead of 86% | small |
| 1.8 | **One map at a time.** A lock file in `/run/spellstrike` lets one server load while the others wait; a load takes about 50 ms. A sleeping server polls 10 times a second instead of 64 | `sv_main.cpp`, `spellstrike_ds` | no peak when all start; 30 empty servers about 1% of the core instead of 5% (computed) | small |

The three shares were measured one after another; the faster writing of bits and the remembered places came last and are
only in the total.

**Watch for:**

* **1.6 can cost latency.** With one poll per tick every snapshot left a tick later, and the round trip grew from 47 to
  62 ms. With the second poll it is 47 again. The test must compare the round trip with the old build. The two functions
  are in the library, but its installed headers do not declare them.
* **1.1 and a local game.** A listen server shares its map with the client, which needs everything. Only the dedicated
  server may leave lumps out.
* **1.4** must fall back to the full query when a move leaves the collected box, or when something in the map moved.

**Tests:** `test-replay`, `test-sanitize`, `test-net`, `test-tsan` (1.6), `test-fuzz` (the map loader, demos). New unit
tests: a trace with and without the collected brushes gives the same result for random boxes on every map; a server's
map answers every query like the whole one; a round trip over GNS with manual polling.

### Stage 2: less traffic (new protocol number)

Steps 2.1 to 2.3 are steps 2, 4 and 5 of the [traffic plan](network-traffic-plan.md), which has their design; they are
shelved there. This plan needs them.

| Step | What | kB/s in a whole match | Size | Risk |
|---|---|---:|---|---|
| Today | | 10.0 | | |
| 2.1 | **Events in two copies,** not repeated until acknowledged (five times at 60 ms), then packed by kind. Two copies alone were measured: 9.1, and 17 instead of 23 in the busiest seconds | | medium | medium |
| 2.2 | **Tighter characters:** the difference from where the last speed would have put them | | medium | low |
| 2.3 | **"As you predicted":** one bit instead of the player's own state when the client's hash matches | **6.1** after 2.1 to 2.3 | medium | medium |
| 2.4 | **Fewer packets when nothing can happen:** 16 a second in freeze time and at the end of a round, 32 for the dead | **4.3** | medium | low |

**2.3 covers more than in the older plan:** the hash also takes in charges, cooldowns and the item in hand, because the
client now runs the server's `spell_step` itself. In the load test 96% of 15,841 commands gave the same movement, and
all but four the same cast state.

**2.4 is a smaller version of step 6 there,** without its risk. That step also slowed the packets of living players with
no enemy near, where a mistake would be felt. It would save another 0.6 kB/s and is not needed.

* The header says in how many ticks the next snapshot comes (1, 2 or 4), and the client's interpolation follows it.
  `kLeadWindow` has to count ticks instead of snapshots.
* A packet goes out at once when something concerns the player: an event of the round, a purchase, damage, a new life.
* The full rate is back half a second before the freeze time ends, while nobody can move yet.
* Frozen or dead is known to everyone, so the rhythm of the packets gives nothing away.

**What it is worth.** All 300 places taken, day and night:

| | kB/s per player | TB a month | Beyond the free 4 TB |
|---|---:|---:|---:|
| Today | 10.0 | 7.9 | $39 |
| After 2.1 to 2.3 | 6.1 | 4.8 | $8 |
| **After 2.4** | **4.3** | **3.4** | – |
| ... everybody with a ping of 150 ms | 4.6 | 3.7 | – |
| ... people who fight all the time they live | 4.9 | 3.9 | – |
| ... a fight without freeze time and deaths, never seen | 7.1 | 5.6 | $16 |

Fewer packets also cost less processor: with 32 snapshots a second instead of 64 a match needs 15% less. With 43 on
average it is 10%, which brings 30 matches from 78 to 83% of the core to 70 to 75%. What smaller packets save in
encoding comes on top. This is computed, not measured.

**Tests:** those named in the traffic plan for each step; `latency_test` unchanged; no more frozen pictures than today
at 30 ms of jitter and 5% loss, for the dead too; the value of `test-net` goes down with each step.

### Stage 3: the machine (small)

1. **System:** a minimal Debian or Ubuntu without a desktop, snap or unattended reboots, and 1 GB of swap as a safety
   net that is normally empty.
2. **Service:** the unit of [hosting-regions.md](hosting-regions.md#3-setting-up-a-region) with ports 27501 to 27530,
   and in addition `MemoryMax=64M` and a place in the tick for each instance (1.7).
3. **Settings:** `sv_hibernate 60`. `sv_autorecord 2` instead of 5: a match of 40 minutes takes about 40 MB, so five of
   each server would fill 6 GB of the 25.
4. **Alarms:** sent traffic above 130 GB a day (that is 4 TB a month), the core above 80% for ten minutes, `skips`
   rising in the `ds: stats:` lines, `steal` above 5%.
5. **Grow slowly:** 10 matches for a week, then 20, then 30.

Update [hosting-regions.md](hosting-regions.md) with what was measured. Its 32 MB for a match count the shared program
each time, and its 20 matches a core were measured without recordings.

### Stage 4: a reserve, only if the numbers call for it

| Idea | Would bring | Why it waits |
|---|---|---|
| Our own encrypted datagrams instead of GNS | up to 24 bytes a packet (about 1 kB/s, −24%); a fifth of the processor (measured with ENet, which has no encryption) | We would write security code ourselves, which [decisions.md](decisions.md) rules out |
| Dead and frozen players send fewer packets too (step 7 of the traffic plan) | less work in the kernel; no traffic that is billed | costs more than it brings until the processor is short |

## 5. Tried or calculated, and not worth it

| Idea | Result |
|---|---|
| Entropy coding of the snapshots, with tables trained on other maps | 5% less traffic after stage 2. By then most of a packet is its headers, which cannot be coded |
| AVX2, link-time and profile-guided optimization | no more than 4%, less than the measurements vary |
| All matches in one process | Memory and switching were the reasons for it, and stage 1 solves both. It would take apart every global of the server, and one crash would end 30 matches |
| 32 snapshots a second for everyone | every peek is seen 31 ms later |
| No encryption | everybody on the way could read and change a match |
| Fewer ticks | changes movement and gunplay, which must stay |

## 6. Order

| | Stage | Result |
|---|---|---|
| 1 | 0: measure on Vultr | we know whether one core can do it |
| 2 | 1.2, 1.3, 1.5, 1.6, 1.7 | small steps, most of the processor time |
| 3 | 1.1, 1.8 | half the memory |
| 4 | 1.4 | the last part of stage 1. **30 servers run; traffic is below 5 TB up to 189 players on average** |
| 5 | 2.1 to 2.4 | below 5 TB with every place taken |
| 6 | 3, with the farm test on Vultr again | in operation |

**Done means:** on the rented machine, 30 recorded matches of ten run for an hour with

* the core at 80% or less, no skipped tick, and 99% of the ticks at most 2 ms late;
* all servers together below 400 MB, also while they start;
* at most 4.6 kB/s for each player in `spike_netsim --match`;
* the gate of `spike_netsim` passed by every match, and `latency_test` and the replays unchanged.

## 7. If one core is not enough

| | A month | Core for 15 or 30 matches | Traffic included | |
|---|---:|---|---:|---|
| One `vhp-1c-1gb-amd` | $6 | 30 on one | 4 TB | the goal; no reserve |
| **Two `vhp-1c-1gb-amd`** | **$12** | 15 on each, about 40% | 6 TB | room for bad hours of a shared core; can be in two regions |
| One `vhp-2c-2gb-amd` | $18 | 30 on two | 6 TB | one machine to look after |

(Prices from [Vultr's list](https://api.vultr.com/v2/plans?per_page=500) on 2 January 2027, with the 2 TB of the
account.)

| Risk | Answer |
|---|---|
| The core is shared: other customers can slow it for minutes, and Vultr may object to constant load. We found no rule of Vultr about either | stage 0; ask their support; two machines |
| The Vultr core is slower than ours. One [review](https://betterstack.com/community/guides/web-servers/vultr-review/) of the same series names an EPYC Genoa at 3.25 GHz, which is probably at least as fast | stage 0 |
| The network card costs more than our test's loopback. 30 matches are 19,000 packets a second in and 13,000 to 19,000 out | stage 0; with clients on another machine |
| People play differently from bots: more movement, fewer pauses | the load test never pauses; the table in 2.4 has the worse cases; measure a real match with `net_clients` |
| One machine is one failure: 30 matches end together | two machines |

## 8. How this was measured

On 2 January 2027, commit `c146d5a`, in a virtual machine with four cores of a 2.1 GHz Xeon.

* **Processor and memory:** N `spellstrike_ds` pinned to core 0, `spike_netsim` with ten clients for each on the other
  three, over GNS on the loopback interface, 30 ms added to what clients send, 1% loss, Sunder on all five maps with one
  second of freeze time. 10 to 15 s after a pause to settle. Time of the processes from `/proc`, use of the core from
  `/proc/stat`, profiles with `perf`. Runs of the two builds took turns. **The same test varies by 10 to 20% over an
  hour**, because this machine is shared as well: compare builds only in turns.
* **Starting 30 servers:** with a hard limit on their memory (cgroup).
* **Traffic:** `spike_netsim --match`, six minutes on each map, ten hard bots. A model in the test encoded the same
  snapshots once more in the form of stage 2, each with its own acknowledged base, loss and events, and counted the
  bits. The older plan had 6.7 kB/s where this one has 6.1; the model here also shortens the header and compares charges
  and cooldowns with the prediction.

**Not covered:** a rented machine, the public internet, people, a run of hours, and Windows. The prototype ran the
network side with load-test clients, not with the game's window. The bits of stage 2 were counted, but only the two
copies of events were sent and decoded. How the slower rates look to a dead player is open.
