# Plan: 30 matches on two $6 servers

**Status:** a plan. Nothing of it is in the game yet. The changes of step 2 were built and measured as a prototype
outside the repository.

**The goal:** 30 matches of ten players at once, 15 on each of two Vultr `vhp-1c-1gb-amd` (1 shared vCPU, 1 GB RAM, 25
GB disk, $6 a month each), with less than 5 TB of traffic a month from each. The plan has only changes that cannot be
felt: what the server sends, when it sends it, and every result of the simulation stay the same.

**In short:** today's build already carries 15 full matches on a core of our test machine. Four changes save another
30% of the processor and almost half of the memory, as a reserve.

| One server with 15 full, recorded matches | There is | Today | After the plan |
|---|---:|---:|---:|
| Processor, one core of the test machine | 100% | 64 to 74% | **45 to 49%** |
| 99% of the ticks are done within | 15.6 ms | 1.4 to 1.8 ms | **0.6 ms** |
| Memory | about 800 MB | 286 MB | **160 MB** |
| Traffic a month, every place taken day and night | 5 TB | 4.0 TB | 4.0 TB |
| Matches that pass the gate of `spike_netsim` | 15 | 15 | 15 |

**The open question** is the processor of the rented machine, which other customers share. Step 1 measures it, before
anything is built.

## 1. What it costs

$12 a month for both servers. Vultr counts only [what a server sends][usage]. Each plan has 2 TB, the account gets
[another 2 TB][caps] a month, and a GB beyond these 6 TB [costs $0.01][rate].

| Players at once, average over the month | TB a month, both servers | Extra |
|---:|---:|---:|
| 100 | 2.6 | – |
| 190 | 5.0 | – |
| 227 | 6.0 | – |
| 300: every place taken day and night | 7.9 | $19 |

The traffic is 10.0 kB/s for each player over a whole match, and 12.2 if everybody has a ping of 150 ms. Even then a
full server stays below 5 TB, at 4.8. This plan does not change the traffic.

[usage]: https://docs.vultr.com/support/platform/billing/how-is-bandwidth-usage-calculated
[caps]: https://docs.vultr.com/support/platform/billing/how-are-bandwidth-caps-calculated
[rate]: https://docs.vultr.com/support/platform/billing/what-is-the-bandwidth-overage-rate

## 2. The steps

### Step 1: measure the real machine (small; do this first)

1. Bring the load test into the repository as `tools/ci/server_farm.py`: N servers pinned to one core, `spike_netsim`
   with ten clients for each on other cores or on another machine, and a report of core use, tick times, memory and the
   gate.
2. Rent one `vhp-1c-1gb-amd` for a few hours ($0.008 an hour), and a second machine in the same region for the clients.
3. Run today's package with 5, 10 and 15 recorded matches, each for 30 minutes, at different times of the day. Note the
   use of the core and the `steal` column of `vmstat 5`.

| One match of ten on Vultr, today's build | 15 matches today | after step 2 | So |
|---|---:|---:|---|
| up to 5.3% of the core (test machine: 4.2 to 5.0%) | up to 80% | up to 56% | open both servers at once; step 2 is reserve |
| 5.3 to 7.5% | 80 to 113% | 56 to 79% | step 2 first |
| more, or `steal` above 5% | | | fewer matches on each server, and a third one |

### Step 2: work the server does for nothing

Each change stands alone, and today's build is the reference for all of them. Together they save 30% of the processor
and 46% of the memory of a match.

| | What | Where | Brings | Size |
|---|---|---|---|---|
| 2.1 | **Hash the world once a second in automatic recordings** (`sv_autorecord`), not every tick | `gw_world.cpp`, `sv_demo.cpp` | 15% of the processor | small |
| 2.2 | **Look for changed texts only when one changed.** Today every text is looked at for every client in every tick. Compare the serial of the table with that of the delta base first | `net_snapshot.cpp` | most of the other 15%, with 2.3 | tiny |
| 2.3 | **Skip work whose result is known:** a field whose 32 bits are the same needs no rounding; walk through the entities that exist, not through all numbers; write bits eight bytes at a time; look up once in which part of the map an event lies, not once for each client | `net_fields.cpp`, `bitstream.h`, `sv_relevancy.cpp` | | small |
| 2.4 | **Keep only the part of a map that a server reads.** Two thirds of the file are triangles and light for the client. Take from the faces what the server needs (surfaces, and which brushes one can see through), then free the rest | `engine/bsp/bsp_map`, `map_rules_sight.cpp`, `gw_world.cpp` | 8.6 MB for each match | medium |

2.4 comes last: 15 matches fit into the memory without it.

**Why none of them can be felt:**

* **2.1** touches only the recording. A replay runs every tick as before and still finds any difference, to the second
  instead of the tick. Recordings made with `record` and the replay goldens keep a hash for every tick. Playback has to
  skip the ticks without one; the prototype wrote such recordings but did not play them.
* **2.2 and 2.3** are ways to the same bytes. Every snapshot has to be the same as before, bit for bit.
* **2.4** touches the map only while it loads. A mistake would show at the start of a map and not in a fight. A local
  game shares its map with the client, which needs all of it, so only the dedicated server frees anything.

**Done means,** for each of them:

* `spike_netsim --match` prints a hash of all snapshot bytes, and it is the same before and after on all five maps;
* `test-replay` passes without a new golden, and recordings of bot matches from the build before give the same state in
  every tick;
* `test`, `test-sanitize`, `test-net` and `test-fuzz` pass; round trip and prediction errors in `spike_netsim` are
  those of the build before;
* 2.4: a unit test asks a server's map and the whole one the same questions on every map;
* `server_farm.py` with 15 matches, in turns with the build before, shows the gain. A change that brings nothing is not
  merged.

### Step 3: run it (small)

1. Set up both machines as in [hosting-regions.md](hosting-regions.md#3-setting-up-a-region), with ports 27501 to
   27515, and 1 GB of swap that is normally empty. They can stand in two regions.
2. Set alarms: the core above 80% for ten minutes, `skips` rising in the `ds: stats:` lines, `steal` above 5%, and more
   than 200 GB sent in a day by both together (that is 6 TB a month). Nothing may stop a running match by itself, so no
   hard limit on memory.
3. Start with 5 matches on each, and go to 10 and 15 when a week was quiet.
4. Correct [hosting-regions.md](hosting-regions.md): its 32 MB for a match count the shared program each time (it is
   18.5 MB, and 11 MB once for all), and its 20 matches a core were measured without recordings.

## 3. Left out

These save more, but each could be felt if something went wrong, or is not needed for 15 matches.

| Change | Why not |
|---|---|
| Fewer packets to frozen and dead players; events in two copies; tighter characters; "as you predicted" | They change what clients get and when, in interpolation, events or prediction. They would bring the traffic of a whole match from 10.0 to about 4.3 kB/s, which saves at most $19 a month. They stay shelved in the [traffic plan](network-traffic-plan.md) |
| Running the network library without its own thread | Saves 7%. The first version added 15 ms to the round trip |
| Collecting the brushes near a player once per move | Saves about 4%, and is in the code that moves players |
| A fixed place for each server in the 15.6 ms of a tick | No difference with 15 servers: one tick in a thousand starts more than 1 ms late, with and without it |
| Starting servers one after another | 15 at once need 338 MB at their peak, which fits |
| All matches in one process | One crash would end all of them |
| Our own encrypted transport | Security code of our own, which [decisions.md](decisions.md) rules out |
| 30 matches on one server | With only the changes of this plan the core is at 95%, and 3 of 30 matches fail the gate |

## 4. How this was measured

On 2 January 2027, commit `c146d5a`, in a virtual machine with four cores of a 2.1 GHz Xeon.

* **Processor and memory:** 15 `spellstrike_ds` pinned to one core, `spike_netsim` with ten clients for each on the
  other three, over encrypted UDP on the loopback interface, 30 ms added to what clients send, 1% loss. Sunder on all
  five maps with one second of freeze time; the clients run, jump and cast without a pause. Five pairs of runs, 10 to
  15 s each, today's build and the prototype in turns, because this machine is shared too and one run differs from the
  next by up to 15%.
* **The same results:** recordings of 150,000 ticks on all five maps gave the same state in every tick, the 1,152,000
  snapshots of five bot matches were the same byte for byte, and the unit tests of the simulation, the maps, the
  network and the bots pass.
* **Traffic:** `spike_netsim --match`, six minutes on each map, ten hard bots, 60 ms round trip and 1% loss.

**Not covered:** a rented machine and its network card, the public internet, people, and runs of hours. Ten people are
the most expensive match: with five bots it costs 80%, with nine 55%.
