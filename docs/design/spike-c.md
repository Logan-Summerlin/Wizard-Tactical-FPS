# Spike C: 10 headless clients with prediction under fake lag

*Phase 0 gate (PROJECT_PLAN §19.1): "Spike C stable at 100 ms / 2% loss".*
Design and API: [netcode.md](netcode.md). Lab protocol:
[hardware-lab.md §6–7](hardware-lab.md#6-gate-criteria-and-how-each-is-measured).

## 1. What was built

* The game protocol (netfield delta codec, gamestate with baselines,
  Q3-style snapshots delta-encoded against the newest acknowledged snapshot,
  3-command packets), the server netcode (`NetServer`: command playout
  buffer, PVS relevancy, rate control, event re-sending) and the render-free
  client netcode (`NetClient`: connection states, a command clock steered by
  the server's buffer depth, prediction and reconciliation of the local
  player, 100 ms smoothing, interpolation with at most 2 ticks of
  extrapolation, events, net_graph data).
* `HeadlessClient` with three input generators: random movement, bot routes
  with bunny hops (`content/maps/<map>.route.gdf`) and scripted steps.
* `spellstrike_ds` listens on UDP (`-port`, default 27500) with
  `net_fake*` conditions; `spike_netsim` runs a server and N headless clients
  in one process (ENet over 127.0.0.1 or the loopback transport) or connects
  them to an external `spellstrike_ds`, and prints the report and gate below.

## 2. How to run

```text
# build (dev preset), then:
spike_netsim --basedir build/bsp/base --content content                     # gate condition, 120 s
spike_netsim --basedir build/bsp/base --content content --matrix --report spike-c.md   # 0/0, 100/2, 200/5
spike_netsim --basedir build/bsp/base --content content --seconds 1800       # the 30-minute lab run

# against a dedicated server (fake conditions on both ends):
spellstrike_ds -basedir build/bsp/base -content content -port 27500 +map ashford_gb +net_fakelag 50 +net_fakeloss 2
spike_netsim --basedir build/bsp/base --content content --connect 127.0.0.1:27500 --lag 50 --loss 2
```

Options: `--clients` (10), `--seconds` (120), `--warmup` (2 s, not
measured), `--map` (ashford_gb, falling back to gb_box), `--lag` (one-way ms
on every endpoint's outgoing traffic, so 50 = 100 ms round trip), `--loss`,
`--jitter`, `--dup`, `--behavior mix|random|route|idle` (mix: even clients
follow routes, odd ones move randomly), `--fps` (client frame rate, 128),
`--bots` (server-side bots), `--seed`, `--transport enet|loopback`,
`--showerror 0-2` (`cl_showerror` for every client), `--report FILE`
(Markdown), `--verbose`. Exit status: 0 gate passed, 1 gate failed, 2 usage
or setup error.

**Gate** (100 ms RTT / 2% loss): every client connects and none disconnects
unexpectedly; prediction error rate < 1% of the checked commands, excluding
errors next to other characters (player-player collisions; both rates are
reported); server tick average ≤ 2 ms; average downstream per client ≤ 40
KB/s (1 KB = 1000 bytes).

**What is measured.** A prediction error is a command whose predicted
origin differs from the server's by more than 0.01 u (or velocity by more
than 0.1 u/s); it is classified as in [netcode.md §7.3](netcode.md#73-prediction-errors-cl_showerror).
"Not bit-exact" counts any difference in `PmoveState`. Bandwidth is counted
at the `NetConnection` layer (game payload plus the 10-byte connection
header, reliable traffic included); UDP/IP and ENet framing add about 40
bytes per datagram (about 2.5 KB/s each way at 64 packets per second). Server
tick time in-process is `sv_frame` including the netcode; with `--connect`
it is the server frame time reported in the snapshot headers. RTT is the
`NetConnection` estimate; it includes up to one server tick (15.6 ms) of
processing delay, so the 100 ms condition measures about 128 ms.

## 3. Results

Environment: Linux container, 4 vCPU (Intel Xeon @ 2.30 GHz), GCC 13.3
`-O2` (dev preset), ENet over 127.0.0.1, map `ashford_gb` (gray box, 2 bot
routes), 10 clients (5 route bots, 5 random), 128 client frames per second,
64 Hz server, `sv_snapshotrate 64`, `rate 96000`, `cl_interp_ratio 2`,
120 s measured per condition after 2 s of warm-up.

### 3.1 Condition matrix (in-process, 120 s each)

| Condition | Clients | Disconnects | Pred. errors (all) | excl. player-player | Replays/snapshot avg (max) | Snapshot avg / p95 / max B | Down avg / peak KB/s | Up avg KB/s | Server tick avg / p99 / max ms | Underruns | Clock err (mean abs) ms | Gate |
|---|---:|---:|---:|---:|---:|---|---|---:|---|---:|---:|---|
| 0 ms / 0% loss | 10/10 | 0 | 6882 (8.961%) | 0 (0.000%) | 1.18 (3) | 215 / 320 / 564 | 14.42 / 22.92 | 2.40 | 0.313 / 0.510 / 5.806 | 0.000% | 2.67 | (pass) |
| 100 ms RTT / 2% loss (gate) | 10/10 | 0 | 1697 (2.255%) | 0 (0.000%) | 9.45 (12) | 263 / 416 / 686 | 17.13 / 28.21 | 2.47 | 0.301 / 0.530 / 4.367 | 0.000% | 5.43 | **PASS** |
| 200 ms RTT / 5% loss | 10/10 | 0 | 1076 (1.477%) | 5 (0.007%) | 15.82 (19) | 279 / 432 / 669 | 17.55 / 28.45 | 2.54 | 0.321 / 0.590 / 4.334 | 0.002% | 4.76 | (pass) |

Details per condition:

| | 0 ms / 0% | 100 ms / 2% | 200 ms / 5% |
|---|---:|---:|---:|
| Measured RTT | 10–12 ms | 128–129 ms | 222–223 ms |
| Commands checked | 76 800 | 75 266 | 72 874 |
| Errors by kind: character / mover / server-input / teleport / other | 6882 / 0 / 0 / 0 / 0 | 1697 / 0 / 0 / 0 / 0 | 1071 / 1 / 4 / 0 / 0 |
| Errors per client-minute, all / excluding player-player | 344 / 0 | 85 / 0 | 54 / 0.25 |
| Player-player error avg / max | 0.039 / 4.1 u | 0.333 / 8.4 u | 0.579 / 9.8 u |
| Other errors avg / max | – | – | 2.9 / 4.2 u |
| Server: starved ticks / lost commands / avg buffer | 0 / 0 / 1.18 | 2 / 0 / 1.57 | 5 / 5 / 1.80 |
| Interpolation: extrapolated / frozen frames | 0 / 0 | 0.024% / 0 | 0.180% / 0.002% |
| Relevant entities per snapshot | 14.9 | 13.9 | 13.5 |
| Worst client downstream | 16.4 KB/s | 19.5 KB/s | 21.3 KB/s |
| Server ticks / client frames that allocated | 0 / 0 | 0 / 2 | 1 / 10 |

### 3.2 External dedicated server (100 ms / 2%, 120 s)

`spellstrike_ds -port 27651 +map ashford_gb +net_fakelag 50 +net_fakeloss 2`
and `spike_netsim --connect 127.0.0.1:27651 --lag 50 --loss 2`:

| Clients | Disconnects | Pred. errors (all) | excl. player-player | Replays avg (max) | Snapshot avg / p95 / max B | Down avg / peak KB/s | Up KB/s | Server tick avg / p99 / max ms | Gate |
|---:|---:|---:|---:|---:|---|---|---:|---|---|
| 10/10 | 0 | 4913 (6.600%) | 0 (0.000%) | 9.47 (12) | 266 / 416 / 692 | 17.34 / 26.85 | 2.40 | 0.319 / 0.650 / 3.863 (DS log) | **PASS** |

The server's own summary: 8123 ticks, p99.9 1.47 ms, 4 ticks over 2 ms; 10
connects, 10 disconnects, 0 timeouts, 0 protocol errors; 9 ticks allocated
heap memory (connects and disconnects).

### 3.3 30-minute lab run (100 ms / 2%)

The lab protocol's run (10 clients, 50 + 50 ms, 2% loss, 30 minutes,
in-process over ENet), on the same build, `--seconds 1800`:

| Clients | Disconnects | Pred. errors (all) | excl. player-player | Replays avg (max) | Snapshot avg / p95 / max B | Down avg / peak KB/s | Up KB/s | Server tick avg / p99 / max ms | Underruns | Gate |
|---:|---:|---:|---:|---:|---|---|---:|---|---:|---|
| 10/10 | 0 | 6141 (0.548%) | 32 (0.003%) | 9.45 (12) | 197 / 320 / 578 | 13.00 / 26.29 | 2.60 | 0.315 / 0.600 / 8.180 | 0.000% | **PASS** |

* No crash, no disconnect, no timeout, no stuck client (every client sent
  and received for the whole run; 0 frozen interpolation frames).
* 1 120 932 commands checked: 6109 player-player errors (0.224 u average,
  13.9 u maximum), 16 next to a mover (the portcullis starts moving on a
  touch the client does not predict) and 16 after starved ticks (69 starved
  ticks and 13 lost commands in 30 minutes); 0 teleport or unexplained
  errors. 20.5 errors per client-minute in all, 0.11 excluding
  player-player.
* Server: 0.315 ms average per tick, p99 0.600 ms; the 8.2 ms maximum is
  one tick while compiler jobs shared the machine. 0 server ticks allocated
  heap memory; 16 client frames did (`FakeNetConditions` pool growth, see
  section 6).
* Command buffer at the server 1.98 on average; clock sync error 4.6 ms
  mean absolute; 0.027% of the frames extrapolated, none frozen.

### 3.4 Tests

`grim_tests_netsim` runs the same server and clients in one thread over the
loopback transport with a manual clock (deterministic, identical numbers on
GCC and Clang): 0 ms / 0% (1137 commands checked, 0 errors), 100 ms / 2%
(1820 checked, 0 errors, 9.1 replays per snapshot), 200 ms / 5% / 10 ms
jitter (1125 checked, 1 server-input error), a map restart, a client leaving,
a low `rate` (6000: about a third of the snapshots choked, and reported to
the client), a door ride (0
errors) and a hostile client (malformed packets, time travel, huge rates).
`grim_tests_netproto` covers the codecs, quantisation, budgets and a fuzz of
every decoder. Both pass on GCC, Clang and ASan+UBSan.

## 4. Gate verdict

**Pass.** At 100 ms / 2% loss, 10 clients stayed connected for 30 minutes
with no unexpected disconnect, 0.003% prediction errors outside
player-player contact (0.548% in all), a server tick of about 0.3 ms (16% of
the 2 ms budget) and 13–17 KB/s downstream per client (at most 49% of the 40
KB/s budget in any run). The two-minute runs, in-process and against the
dedicated server, agree. The 200 ms / 5%
condition also passes the same criteria (5 errors in 72 874 commands outside
player-player contact: 4 after starved ticks, 1 next to a mover).

## 5. Bandwidth against the §8.9 estimate

| | §8.9 estimate | Measured (100 ms / 2%) |
|---|---|---|
| Snapshot, typical | 160–370 B | 263 B average, p95 416 B |
| Snapshot, worst | ~900 B (five-way fight with summons) | 692 B maximum |
| Downstream per client | 10–24 KB/s (15–40 KB/s budget, §3.6) | 17.1 KB/s average, 19.5 worst client, 28 KB/s peak |
| Upstream per client | ~6 KB/s (90 B per packet) | 2.5 KB/s (36-byte command packets + 10-byte header) |

The gray-box test is harder than a real round in one way (all 10 players
are visible to each other most of the time on a small map, about 14 relevant
entities per snapshot) and easier in another (no spells, projectiles or
minions yet). Roughly: the header is 19 bytes, each visible moving player
about 20 bytes (origin, velocity, angles and animation fields as 1/8 u and
16-bit deltas), and the rest is the local `PlayerState` delta and events.

## 6. Findings and decisions

* **The command lead must be closed-loop on the server's buffer.** Leading
  the server by `ClockSync`'s estimate alone kept about 7 commands queued at
  the server at 100 ms (7 ticks of extra input latency, 14.5 replays per
  snapshot). Steering the lead from the buffer depth reported in every
  snapshot header (target: minimum depth of 1 over a second) holds the
  buffer at 1.2–1.8 commands at every latency with almost no starvation.
* **Exact `PmoveState` replication makes prediction bit-exact.** The local
  player's movement state is sent as exact floats (13-bit integer
  compaction keeps it small); a lone player is predicted bit for bit at
  every latency and loss tested, mover rides included (doors, portcullis:
  movers are positioned per tick from their replicated `LinearStop`
  trajectories exactly as the server does).
* **Player-player contact dominates the error count.** The other
  characters' commands are unknown to the client, and their origins are
  quantised to 1/8 u. Two jammed bots mispredict on every command by the
  1/32 u of the quantised contact position (hence 0.04 u average error at
  0 ms); the rate (0.5–9% of commands) depends mainly on how long bots stay
  jammed against each other, which varies from run to run. Two client-side
  measures cut the size of these errors: other hulls are moved along their
  velocity to the time the local player moves in that tick (respecting the
  server's slot order), and a hull that overlaps the local player at the
  start of a move is trimmed to touching instead of making pmove start in
  solid and nudge the player 32 u (before: 11 u average, 34 u maximum
  errors in a jam; after: 0.2 u average, under 10 u maximum).
* **Starvation causes the remaining errors.** At 200 ms / 5% a few
  commands still arrive too late after a burst of loss (5 starved ticks in
  120 s), each a correction of about 3 u, smoothed over 100 ms.
* **A disconnecting client must keep flushing.** `FakeNetConditions` delays
  outgoing packets, so `NetClient` keeps polling and flushing its transport
  after `disconnect()`; otherwise the notice never left and the server only
  noticed by timeout.
* **Rare heap allocations in steady state** (16 in the 30-minute run, 64
  bytes each, tag `network`) come from `FakeNetConditions` growing its payload pool to a
  new high-water mark (engine/net, test conditions only); the netcode's own
  per-tick and per-frame paths do not allocate.
* The bot inputs are crude: route bots get stuck on each other often (about
  18 stuck events per bot-minute), which keeps the player-player error
  count high; this is a property of the test, not of the netcode.

## 7. Hardware-lab template row

Results for [hardware-lab.md §7](hardware-lab.md#phase-0-gate-spike-c)
(this container, not a lab rig):

| Date | Build SHA | Clients | Lag / loss / jitter | Duration | Crashes | Disconnects | Server tick avg / max (ms) | Prediction errors per client-minute | Bandwidth per client (KB/s) | Pass? |
|---|---|---:|---|---|---:|---:|---|---:|---:|---|
| 2026-12-14 | (working tree) | 10 | 50+50 ms / 2% / 0 | 30 min | 0 | 0 | 0.315 / 8.180 | 20.5 (0.11 excl. player-player) | 13.0 (worst 14.6, peak 26.3) | Pass (container) |
