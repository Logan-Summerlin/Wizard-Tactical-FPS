# Plan: 30 matches on two $6 servers

**Status:** the load test of step 1 and all of step 2 are built. What is left needs the rented machines: the
measurement of step 1 and step 3.

**The goal:** 30 matches of ten players at once, 15 on each of two Vultr `vhp-1c-1gb-amd` (1 shared vCPU, 1 GB RAM, 25
GB disk, $6 a month each), with less than 5 TB of traffic a month from each. Nothing that was changed for it can be
felt: what the server sends, when it sends it, and every result of the simulation stayed the same.

| One server with 15 full, recorded matches | There is | Before | Now |
|---|---:|---:|---:|
| Processor, one core of the test machine | 100% | 50 to 56% | **35 to 40%** |
| 99% of the ticks are done within | 15.6 ms | 0.8 to 1.4 ms | **0.5 to 0.7 ms** |
| Memory | about 800 MB | 288 MB | **159 MB** |
| Traffic a month, every place taken day and night | 5 TB | 4.0 TB | 4.0 TB |
| Matches that pass the gate of `spike_netsim` | 15 | 15 | 15 |

**The open question** is the processor of the rented machine, which other customers share. Step 1 measures it.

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

## 2. What was built

| | What | Where |
|---|---|---|
| 2.1 | **Automatic recordings (`sv_autorecord`) hold the hash of the world once a second,** not every tick. `record` and the replay goldens keep every tick | `sv_demo.cpp`, `demo.cpp` |
| 2.2 | **Changed texts are looked for only when one changed:** the serial of the table is compared with that of the delta base first. Before, every text was looked at for every client in every tick | `net_snapshot.cpp` |
| 2.3 | **No work whose result is known:** a field whose 32 bits are the same is not rounded; only entities that exist are visited; bits are written eight bytes at a time; the part of the map an event lies in is looked up once, not for each client and each repetition | `net_fields.cpp`, `bitstream.cpp`, `sv_relevancy.cpp`, `sv_snapshots.cpp` |
| 2.4 | **A dedicated server keeps only the part of a map it reads.** It takes from the faces which surface each brush has and which ones one can see through, then frees them with the triangles and the light | `BspMap::drop_render_data`, `surfaces.cpp`, `gw_world.cpp` |
| 2.5 | **A freed map goes back to the system.** The plan did not have this: after a few maps glibc kept what was freed, and a server of either build had grown to 33 MB. Now it stays at 13 MB (alone, with ten bots) | `ds::init_memory` |

**Why none of it can be felt:**

* **2.1** touches only the recording. A replay runs every tick as before and still finds any difference, to the second
  instead of the tick. Recordings have format version 2; version 1 is still read.
* **2.2 and 2.3** are ways to the same bytes.
* **2.4** touches the map only while it loads. A local game shares its map with the client, which needs all of it, so
  only the dedicated server frees anything.
* **2.5** changes only how blocks of more than 256 kB are taken and freed. That happens while a map loads, never in a
  tick.

**How that was checked,** against the build of commit `9f3a004`:

* the 1,152,000 snapshots of bot matches of six minutes on all five maps are the same byte for byte
  (`spike_netsim --match` prints their hash);
* recordings of 150,000 ticks on all five maps by the old build give the same state in every tick of the new one;
* no replay golden changed;
* a unit test asks a server's copy of a map and the whole one the same questions, on every map.

## 3. What is left

### Step 1: measure the real machine

1. Rent one `vhp-1c-1gb-amd` for a few hours ($0.008 an hour), and a second machine with at least four cores in the
   same region for the clients.
2. Copy the repository's `tools` and `content/defs` and an unpacked Linux package to both, and open UDP 27501 to 27515
   on the first.
3. Start the two halves, the servers first, with 5, 10 and 15 matches, 30 minutes each, at different times of the day:

   ```bash
   python3 tools/ci/server_farm.py --build SPELLSTRIKE --out farm --role servers --matches 15 --seconds 1800
   ```

   ```bash
   python3 tools/ci/server_farm.py --build SPELLSTRIKE --out farm --role clients --matches 15 --seconds 1800 --host <address>
   ```

   The first prints the use of the core, `steal`, tick times and memory; the second how many matches passed the gate.

| One match of ten on Vultr | 15 matches | So |
|---|---:|---|
| up to 5.3% of the core (test machine: 2.4%) | up to 80% | open both servers at once |
| more, or `steal` above 5% | | fewer matches on each server, and a third one |

### Step 3: run it

1. Set up both machines as in [hosting-regions.md](hosting-regions.md#3-setting-up-a-region), with ports 27501 to 27515
   and the swap of its step 8. They can stand in two regions.
2. The alarms of its step 7 (`server_watch.py`) are set for this plan: the core above 80% or `steal` above 5% for ten
   minutes, a server that skips ticks, and more than 100 GB sent in a day by one machine (6 TB a month by both). Give it
   a `--notify` command.
3. Start with 5 matches on each, and go to 10 and 15 when a week was quiet.

## 4. How this was measured

On 2 January 2027, in a virtual machine with four cores.

* **Processor and memory:** `tools/ci/server_farm.py --against <build of 9f3a004> --pairs 5 --seconds 15`: 15
  `spellstrike_ds` pinned to one core, `spike_netsim` with ten clients for each on the other three, over encrypted UDP on
  the loopback interface, 30 ms added to what clients send, 1% loss. Sunder on all five maps with one second of freeze
  time; the clients run, jump and cast without a pause. Five pairs of runs, both builds in turns; by the medians the new
  one takes 29% less of the core and 45% less memory. On another day the old build took 64 to 74% of a core of such a
  machine: compare only runs made in turns.
* **Traffic:** `spike_netsim --match`, six minutes on each map, ten hard bots, 60 ms round trip and 1% loss.

**Not covered:** a rented machine and its network card, the public internet, people, and runs of hours. Ten people are
the most expensive match: in the prototype of this plan five bots among them made it 80%, nine 55%.
