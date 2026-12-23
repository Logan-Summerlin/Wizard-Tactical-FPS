# Game netcode (Spike C)

The game network protocol and the server and client netcode of SPELLSTRIKE.
It sits on `engine/net` ([net.md](net.md): transports, `NetConnection`,
`ClockSync`) and on the game simulation ([game.md](game.md): `GameWorld`,
`EntityState` / `PlayerState`, `UserCmd`, pmove). Decisions:
[ADR-0007](../adr/ADR-0007-authoritative-server-netcode.md) (authoritative
server, snapshots, prediction) and
[ADR-0008](../adr/ADR-0008-transport-abstraction.md). Plan references:
[§3.6](../PROJECT_PLAN.md#36-network-budget), §5.4, §5.7, §8.1–8.6, §8.9,
§8.11, §17. The Phase 0 measurement is in [spike-c.md](spike-c.md).

| Path | Contents |
|---|---|
| `game/shared/net_fields.{h,cpp}` | Netfield tables of `EntityState`, `PlayerState`, `GameEvent`, `UserCmd` and the delta codec |
| `game/shared/net_protocol.{h,cpp}` | Message ids, limits, gamestate, baselines, config strings, `begin`, command packets |
| `game/shared/net_snapshot.{h,cpp}` | Snapshot encoder (budgeted) and decoder |
| `game/server/sv_net.{h,cpp}` | `NetServer`: the `ServerNetHook` of the dedicated or listen server |
| `game/client_net/cl_net.{h,cpp}` | `NetClient`: connection, timing, prediction, reconciliation, smoothing, interpolation, events, net_graph data |
| `game/client_net/cl_predict.{h,cpp}` | `PredictionWorld`, `predict_player_cmd` (the client mirror of `GameWorld::run_player_cmd`) |
| `game/client_net/cl_cvars.{h,cpp}` | Client cvars (`cl_*`, `rate`) |
| `game/client_net/cl_input.{h,cpp}` | Input generators: `RandomInput`, `RouteInput`, `ScriptedInput` |
| `game/client_net/headless_client.{h,cpp}` | `HeadlessClient`: a `NetClient` plus an input generator, no render or audio |
| `apps/spellstrike_ds/main.cpp` | Dedicated server: GNS or ENet on `-port` (default `sv_port` 27500), `FakeNetConditions`, `NetServer` |
| `apps/spike_netsim/main.cpp` | Spike C harness: a server and N headless clients, report and gate |
| `tests/unit/netproto/` | Codec tests (`grim_tests_netproto`) |
| `tests/unit/netsim/` | In-process server + clients over loopback with simulated conditions (`grim_tests_netsim`) |

Rules everywhere: C++20, no exceptions, no RTTI, no heap allocation per tick
or frame (only at `init`/`start`, connect and map loads), deterministic, every
decoder bounds-checked. `game/shared` never reads cvars and never includes
`engine/net`: its codecs only produce and parse byte buffers.

## 1. Overview

```text
client (NetClient)                                   server (NetServer, a ServerNetHook of sv_main)
  CmdSource::build_cmd ──► UserCmd ring (128)          before_tick: poll transport, handshakes,
  predict_player_cmd (local player)                     command playout buffer → GameWorld::set_player_cmd
  kClcMove: 3 newest cmds, every command tick ───────►  GameWorld::run_tick()
                                                        after_tick: per client, relevant entities +
  snapshot ring (32) ◄──── kSvcSnapshot (unreliable) ─── PlayerState + events + config strings,
  reconcile: server state + replay unacked cmds          delta vs newest acked snapshot, within `rate`
  interpolate remote entities at interp tick
  release events, smooth corrections, net_graph
```

Everything below the game protocol (handshake, sequencing, acks, delivery
callbacks, reliable channel, keepalive, timeouts, the `ClockSync` estimate of
server time) is `engine/net`. Every game payload starts with a one-byte
message id; the game protocol version is `kNetGameProtocol` (0x53500003),
checked by the `NetConnection` Hello/Welcome handshake.

## 2. Connection flow and client states

Hello connect data is `b=<build>&p=<password>` (63 bytes total). The password occupies the rest of the field. The server checks it before logging a build or accepting. Codes 261 and 262 mean bad password and incompatible build. Protocol 0x53500003 requires matching packaged definitions.

```text
client                                       server
NetConnection Hello(name) ─────────────────►  accept (sv_maxclients, sv_maxplayers)
                         ◄─────────────────── Welcome
                         ◄─────────────────── kSvcGamestate (reliable)
load maps/<map>.gbsp, check checksum, build collision
kClcBegin(gamestate id, rate, interp, snapshot rate) ─►  add the player to the world
                         ◄─────────────────── kSvcSnapshot (unreliable, every snapshot interval)
kClcMove (3 newest cmds) ─────────────────►   (unreliable, every command tick)
                         ◄─────────────────── kSvcConfigStrings (reliable, only on overflow)
```

`NetClientState`: `Disconnected` → `Connecting` (transport + handshake) →
`Loading` (welcomed; waiting for the gamestate or loading its map) → `Primed`
(`begin` sent; waiting for the first snapshot) → `Active` (snapshots flowing,
commands sent). A map change or `map_restart` makes the server send a new
`kSvcGamestate` with a new gamestate id; the client goes back to `Loading`
(reloading the map only when name or checksum changed) and answers with a
new `begin`. Snapshots and command packets carry the gamestate id and are
ignored when stale. A map that is missing or has the wrong checksum
disconnects with `kNetGameDisconnectMapLoad`.

Disconnect reasons above the engine's: `kNetGameDisconnectMapLoad` (257),
`kNetGameDisconnectBadMessage` (258, malformed reliable message, or more than
256 malformed unreliable packets), `kNetGameDisconnectWorldFull` (259),
`kNetGameDisconnectUser` (260). `NetClient::unexpected_disconnects()` counts
every disconnect the client did not ask for (timeouts, kicks, refusals).

## 3. Netfields and the delta codec

`net_fields.h` describes the replicated PODs field by field (`NetField`:
name, byte offset, size, wire bits, `NetFieldKind`, scale), ordered by how
often the field changes. Built-in tables: `EntityState` (43 fields),
`PlayerState` (97 fields; `server_tick` is implied by the snapshot tick and
padding is not sent), `GameEvent` (15 fields; its tick is written per group),
`UserCmd` (11 fields). `net_fields_self_check()` validates offsets, sizes,
overlaps and bit counts; the netproto tests call it.

A delta of `next` against `base`:

```text
lc       index of the last changed field + 1 (0 = identical), table.lc_bits wide
per field i < lc:
  changed  1 bit
  nonzero  1 bit (0: the new value is zero, nothing else follows)
  value    kind-specific
```

| Kind | Encoding | Used for |
|---|---|---|
| `UInt` / `SInt` | `bits` bits, saturating | health, ammo, flags, bounds, ids |
| `Float` | exact f32: `0` + 13-bit biased integer when the value is an integer in [-4096, 4095] (and not -0.0), else `1` + 32 raw bits; NaN/Inf rejected by the decoder | every `PmoveState` float, trajectories, timers |
| `Fixed` | `round(v * scale)` in signed `bits` | entity origin (18 bits, 1/8 u, ±16384 u), entity velocity (16 bits, 1/8 u/s, ±4096 u/s) |
| `Angle16` / `Angle8` | 65536 / 256 steps per turn | view angles |
| `VarUInt` | `var_u32` (7-bit groups) | durations, counters |
| `VarDelta` | zig-zag `var_i32` of `value - base` (mod 2^32) | command numbers, ticks |

Fields are compared after quantisation, so "unchanged" means "the same on the
wire" and `net_quantize_copy` reproduces exactly what a client holds. The
local player's `PmoveState` is sent **exactly** (Float), not quantised: the
client restores the server state bit for bit before replaying commands, which
is why prediction of a lone player is bit-exact (section 7.3). Remote
entities use the §8.4 fixed-point encodings. A malformed delta (lc out of
range, non-finite float, truncation) makes the decoder return false; the
partial output is discarded. `BitMark` saves and restores a `BitWriter`
position for "try to add, undo if it does not fit".

## 4. Messages

All messages are bit-packed (`grim::BitWriter`, LSB first). Limits:
unreliable payload `kNetGamePayloadBytes` = 1190 bytes (1200 minus the
10-byte connection header), reliable `kNetGameReliableBytes` = 256 KiB − 1.

### 4.1 `kSvcGamestate` (reliable)

A length-prefixed build id (1–31 bytes) follows sim_version. Check both against the local version before loading the map.

`NetGamestateInfo` (protocol, `kGameSimVersion`, gamestate id, tick rate,
server tick, snapshot interval, the client's player slot or 0xFF, map name
`[A-Za-z0-9_-]`, map checksum, `MoveVars`, `GameRules`, config string serial,
item count and every item's move speed for predicting item switches), then
every non-empty config string, then the baselines: the `EntityState` of every
non-player entity at map load, as deltas against a default state. About 9 KB
for a gray-box map. Text is sanitised to printable ASCII on decode.

### 4.2 `kClcBegin` (reliable)

`NetBegin{gamestate_id, rate, interp_ticks, snapshot_rate}`. The server clamps
`rate` to [`kMinRate` 4000, `kMaxRate` 1000000]; every tick the smaller of
that and `sv_maxrate` (0 = no cap; a cap below `kMinRate` counts as `kMinRate`)
fills the client's rate bucket, so a changed cap applies to connected clients. It clamps
`interp_ticks` to 8 and the snapshot rate to `sv_snapshotrate`; the snapshot
interval is `ceil(64 / rate)` ticks.

### 4.3 `kClcMove` (unreliable)

`NetCmdPacket{gamestate_id, need_full_snapshot, newest_snapshot_tick, count,
cmds[3]}`: the newest command and the two before it (§3.6), oldest first,
consecutive command numbers; the first is a delta against a zero `UserCmd`,
each next against its predecessor. Typically 36 bytes (+10 header). The
decoder rejects counts outside 1..3 and non-consecutive numbers.

`UserCmd` fields set by the client netcode: `command_number` (increments per
command tick, never 0), `tick` = floor of the received server time in ticks
(the newest server tick the player has seen; `tick − interp_ticks` is the
rendered tick that lag compensation rewinds to), `interp_ticks` =
`cl_interp_ratio`. The `CmdSource` fills angles, movement, buttons,
`fire_fraction` and `item_select`.

### 4.4 `kSvcSnapshot` (unreliable)

```text
u8     kSvcSnapshot
u16    gamestate id
u32    tick                       world ticks simulated (= PlayerState::server_tick)
var    delta back                 tick − delta base tick; 0 = baselines
u8     flags                      kSnapMoveVars 1, kSnapRules 2, kSnapCmdStarved 4, kSnapNoPlayer 8
u8     cmd_buffer                 commands queued at the server for this client
u16    cmd_starved, cmd_lost      cumulative counters (wrap)
u16    choked                     cumulative snapshots skipped by `rate` (wraps)
u16    server frame time          10 µs units (saturates)
var    config string serial
[MoveVars] [GameRules]            count + raw 32-bit patterns, when changed since the base
config strings   { 1, var index, var serial back, string }* 0
player state     PlayerState delta vs the base's (or the default)
events           { 1, var tick back, GameEvent delta vs zero }* 0, var events-complete back
entities         { 1, var number gap, removed bit, [EntityState delta] }* 0
```

* **Delta base.** The server keeps the last 32 snapshot frames per client
  (`kSnapshotBackup`); `NetConnection` delivery callbacks mark a frame as
  acknowledged, and each new snapshot is a delta against the newest
  acknowledged frame that is still in the ring (else against the baselines).
  The client keeps the same 32 frames; a missing base sets
  `need_full_snapshot` in its next command packet and the server falls back
  to the baselines.
* **Entities.** Entities of the base that the snapshot does not mention are
  unchanged. An entity not in the base is a delta against its baseline (or a
  default state). `removed` means no longer relevant (or freed). At most
  `kMaxSnapshotEntities` (256) per snapshot.
* **Events.** The server keeps 32 ticks of events (128 per tick). Every
  relevant event of the ticks after the last acknowledged
  `events_complete_tick` is re-sent until a snapshot that carried it is
  acknowledged, so a lost snapshot loses no event; a tick's events are sent
  all or none, and `events_complete_tick` tells the client which ticks it now
  has completely. The client plays each event once. Events older than 31
  ticks are not re-sent.
* **Config strings.** Each string carries its serial; up to 32 changes
  (`kMaxSnapshotConfigStrings`) and 384 bytes go in the snapshot, more
  overflow to a reliable `kSvcConfigStrings` message.
* **Budget.** The encoder never exceeds `budget_bytes` (the payload limit or
  the remaining `rate` tokens). Events may use the budget minus 256 bytes;
  entities that do not fit keep their base state on both ends (new ones are
  left out) and are sent in a later snapshot. The frame the encoder returns
  is exactly what the client will hold, so later deltas stay consistent.

## 5. Server: `NetServer`

`NetServer` implements `ServerNetHook` (`game/server/sv_main.h`) over any
`grim::Transport` that already listens. `sv_main` calls `before_tick` /
`after_tick` around `GameWorld::run_tick()` and `on_map_loaded` /
`on_map_unloading` around map loads; `poll_idle()` keeps connections alive
while no map runs.

### 5.1 Connections

The handshake is refused when `sv_maxclients` connections exist or when the
world could not take another player (`players in the world + connected
clients without a slot + 1 > sv_maxplayers`). An accepted client gets the
gamestate at once (or as soon as a map loads); on `begin` its player is added
with `GameWorld::add_player` and snapshots start. Disconnects, timeouts
(`net_timeout`) and kicks remove the player. `stop()` disconnects everyone;
keep polling a few frames so the notices go out.

### 5.2 Command playout buffer

Each client has a buffer of up to 64 commands (`sv_cmd_maxbuffer` caps the
depth that is kept, oldest dropped first). Every command packet carries 3
commands; already known numbers are counted as redundant. Validation:
`usercmd_sanitize`, `tick` not more than 2 ticks in the future (rejected) and
not more than 128 ticks old or going backwards (clamped), stale gamestate ids
rejected. The first command runs once `sv_cmd_prebuffer` (2) commands are
queued; then exactly one command runs per tick, in command-number order.
When the buffer is empty the last command is repeated without one-shot
actions and keeps its number, so the acknowledgement does not advance
(**starved**); numbers that never arrived are counted as **lost**. Each
snapshot reports the buffer depth and the cumulative starved / lost counters,
which the client uses to steer its command clock (section 6.2).

### 5.3 Snapshots

After each tick, for every active client whose snapshot interval has passed:

1. **Relevant set** (sorted by entity number): the client's own player, every
   solid brush-model entity (movers, doors, breakables: needed for
   prediction), teammates (team ≠ none), and every other entity whose bounds
   are potentially visible from the cluster of the player's eye
   (`BspMap::bounds_visible_from`; `sv_pvs 0` sends everything). A dead
   player spectates teammates and changes between them without asking the
   server, so its snapshots also hold what every living teammate's eye can
   see (`client_eyes` in `sv_net.cpp`; until 2026-12-23 they followed the
   dead body, and the enemies vanished from a spectator's view). Info,
   trigger and light entities are sent only when they have a model.
2. **Events**: global events, events of relevant entities or of the own
   player, and positional events within 2048 u or in a visible cluster of
   one of those eyes.
3. **Rate**: a token bucket per client fills at `rate` bytes per second (at
   most 0.25 s of burst); a snapshot is skipped when the bucket is empty
   (choke, counted and reported in the next header), and the encoder budget
   is the smaller of 1190 bytes and the tokens left.
4. Encode against the newest acknowledged frame (section 4.4) and send
   unreliably; the delivery callback records the acknowledgement.

The per-client frame ring (2048 entity slots, contiguous frames) and every
scratch buffer are allocated in `start()`; the tick path does not allocate.

### 5.4 Server cvars and commands

sv_password gates joining. Five failures in a rolling minute block that IP for one minute. rcon_password enables independent administration with the same limit. Reliable kClcRcon (19) carries a password and a command. kSvcPrint (4) returns one line. Strings have varint byte lengths and limits of 63 and 511 bytes. Require encryption unless sv_rcon_unsafe is explicitly enabled for development on both ends.

| Cvar | Default | Range | Meaning |
|---|---|---|---|
| `sv_maxclients` | 16 | 1–32 | Connections accepted (read at `start`) |
| `sv_port` | 27500 | 0–65535 | UDP port of `spellstrike_ds` (overridden by `-port`) |
| `sv_snapshotrate` | 64 | 1–128 | Snapshots per second (capped by the tick rate) |
| `sv_maxrate` | 0 | 0–1000000 | Server cap of a client's `rate` (0 = none; values below 4000 count as 4000) |
| `sv_cmd_maxbuffer` | 16 | 2–60 | Commands kept per client |
| `sv_cmd_prebuffer` | 2 | 0–8 | Commands to wait for before the first one runs |
| `sv_pvs` | 1 | 0–1 | PVS relevancy: the player's eye, and for a dead player the eyes of its living teammates |

Console commands: `net_clients` (one line per client: number, name, state,
player slot, RTT, loss in/out, KB/s in/out, choke, commands executed /
starved / lost, buffer depth), `kick <client number|name>`. `status` prints
the same lines through `print_status`.
`net_fakelag`, `net_fakeloss`, `net_fakejitter`, `net_fakedup` are the
engine's `FakeNetConditions` cvars (one-way, applied to outgoing traffic).

### 5.5 Robustness

Every decoder returns false on malformed input. A malformed reliable message
disconnects the client (`kNetGameDisconnectBadMessage`); malformed unreliable
packets are dropped and counted, and a client that sends more than 256 is
disconnected. Command values are sanitised, rates and interpolation clamped,
command ticks checked for time travel. The netsim hostile-client test and the
netproto fuzz test (bit flips and truncation of every message type) cover
this.

## 6. Client: `NetClient`

`NetClient` owns one `NetConnection`, a `ClockSync`, the map and collision of
the current gamestate, the last 32 snapshot frames (8192 entity slots), the
last 128 commands and the event queue. It has no global state except the
cvars it reads when `NetClientConfig::use_cvars` is set, so many can run in
one process. `update(now, input)` order:

1. poll the transport (handshake, gamestate → map load → `begin`, snapshots →
   frame ring and `ClockSync` samples);
2. reconcile with the newest snapshot (section 7.2);
3. `ClockSync::update`;
4. generate the due commands: `CmdSource::build_cmd`, predict, send with the
   two previous ones;
5. interpolate remote entities (section 8);
6. release due events, build the local view, update statistics and
   `NetGraph`;
7. flush the transport (also after a disconnect, so the notice goes out).

### 6.1 Server time

`ClockSync` (engine/net) turns snapshot ticks and local arrival times into a
smoothed `received_server_time()` (the server time of the newest state the
client has, minus one-way latency, drift-corrected) and
`interpolation_tick()` = received server time − `cl_interp_ratio` ticks.

### 6.2 Command clock

Commands must arrive at the server just before the tick that runs them: too
late starves the server (a repeated command and a misprediction), too early
adds input latency. The client runs a command clock at the tick rate:

```text
target = received_server_time × tick_rate + lead
clock += dt × tick_rate × (1 + clamp((target − clock) × 2 / tick_rate, ±5 %))
resnap when |target − clock| > 16 ticks; at most 8 commands per frame
```

`lead` is a closed loop on the server's playout buffer, evaluated every 64
snapshots (one second) from the depths the snapshot headers report: if the
server starved or lost commands, `lead += 2`; else if the minimum depth was
below `cl_cmd_margin` (1), `lead += 1`; else if it was more than 0.5 above
it, `lead −= min(0.5 × excess, 2)`; `lead` stays within ±32 ticks. The result
is a server buffer of 1–2 commands at any latency (spike_netsim averages:
1.2 at 0 ms, 1.6 at 100 ms / 2%, 1.8 at 200 ms / 5%; about 3 with 10 ms of
jitter) and an input latency of RTT + 1–2 ticks. `NetClientConfig::adaptive_lead = false` disables the loop.

A listen server that stops ticking for a while (the client's pause menu,
[client.md](client.md) 8) leaves the client's local clock ahead of every
later snapshot. `NetClient::resync_clock()`, called when the world resumes,
resets `ClockSync` and the command clock so both start again from the next
snapshot; without it the gap would end in a resnap, a burst of commands and
a lead that drifts to compensate (regression test in `netsim_test.cpp`).

## 7. Prediction and reconciliation

### 7.1 What is predicted

`predict_player_cmd` mirrors `GameWorld::run_player_cmd` for the local player
(`game/client_net/cl_predict.cpp`, kept in step with `gw_players.cpp`):

1. brush movers move to their position for the command's server tick and push
   a rider or an overlapped player (the replicated `LinearStop` trajectories
   evaluated at `tick − start + 1`, as `run_movers` does);
2. item selection (`item_select`, move speed from the gamestate's item speeds);
3. `pmove` against the world, the movers and the hulls of the other
   characters, or noclip. The hulls are the players and dummies of the newest
   snapshot, moved horizontally along their replicated velocity to where they
   are when the local player moves in that tick (at most 16 ticks ahead;
   `run_tick` moves dummies first, then players in slot order, so a player in
   a higher slot has not moved yet). A hull that overlaps the local player's
   hull at the start of the move is trimmed along its shallowest axis until
   it only touches (`PredictionWorld::fit_boxes`): the server put the player
   there, so the overlap is a client artefact (1/8 u origin quantisation,
   extrapolation) that would otherwise make pmove start in solid and nudge
   the player up to 32 u away;
4. fall damage (the `kPmFallDamage` tag; death when it would kill).

`PredictionWorld::prepare` takes the snapshot's characters and brush entities;
nothing is allocated, and the same input gives the same output.

### 7.2 Reconciliation

On each new snapshot the client takes the server's `PlayerState` (the state
after the command `ps.command_number`, run on tick `snapshot tick − 1`) and
replays every newer command it has sent, each on its expected tick (`snapshot
tick + k − 1` for the k-th unacknowledged command). The replay count is about
RTT/tick + 1: 1.2–1.7 at 0 ms, 9.4 at 100 ms, 16 at 200 ms (well under
0.1 ms).
Acknowledgements beyond the newest sent command are clamped, and the compare
and replay loops are bounded by the 128-command ring, so a hostile server
cannot make the client spin.

### 7.3 Prediction errors (`cl_showerror`)

Before replaying, the client compares its prediction of the acknowledged
command with the server's result. An **error** is an origin difference above
0.01 u or a velocity difference above 0.1 u/s; `pred_exact_mismatch` also
counts any bit difference of `PmoveState`. Each error is classified by what
happened between the previous acknowledgement and this one:

| Kind | Condition |
|---|---|
| `teleport` | spawn, teleport or death (the server's `forced_angles_seq` or `alive` changed) |
| `character` | another character's hull was within reach (24 u plus its speed × the prediction horizon), or the player stood on one: **player-player collisions** |
| `mover` | the player touched or rode a brush mover |
| `server-input` | the server starved or lost commands in the window |
| `other` | unexplained (should be 0) |

`cl_showerror 1` logs each error (command, tick, distance, kind); `2` adds
the first differing field and a second line with the predicted and server
origin, velocity and ground. A lone player is predicted bit-exactly at every
tested latency and loss; mover rides are exact; errors come from other
characters (whose own commands the client cannot know; a player pressed
against another one is typically off by the 1/32 u of the quantised contact
position on every command) and from starvation.

### 7.4 Smoothing

When reconciliation moves the newest predicted position, the difference is
added to a correction offset that decays linearly to zero over
`cl_smooth_time` (0.1 s), so the view does not snap. Corrections larger than
64 u, teleports and deaths snap. `LocalView::origin` = position interpolated
between the last two predicted ticks by the command clock's fraction
(`alpha`) + the decaying correction; `LocalView::correction` is the offset
applied this frame.

## 8. Interpolation and events

Remote entities are drawn at `interpolation_tick()` (`cl_interp_ratio`
snapshots, 31.25 ms at the default 2). For each frame the client finds the
snapshots on either side of that time and interpolates origin, velocity and
angles; entities with a trajectory (`pos.type` not stationary: projectiles,
movers) are evaluated with `trajectory_position_at` at the interpolation
time. An entity whose `handle` changed or whose `kEfTeleport` effect bit
toggled is not interpolated across the change (teleport bit: respawn,
Blink). When the interpolation time passes the newest snapshot (loss, late
packets) entities **extrapolate** along their velocity for at most 2 ticks
and then **freeze** until a newer snapshot arrives (§8.6);
`NetClientStats::interp_extrapolated` / `interp_frozen` count those frames.
The own player is excluded from `entity()`; it is drawn from `local_view()`.

Server events are queued when their snapshot arrives and released when the
interpolation time reaches `event.tick + 1` (the snapshot that shows the
state after the event), so sounds and effects line up with the interpolated
world. `predicted_event()` lists pmove events (footsteps, jumps, landings) of
commands predicted for the first time this frame, for immediate local sounds.

## 9. Diagnostics: `NetGraph` and statistics

`NetClient::net_graph()` returns the data for `net_graph 1–3` (§8.11):
ping and jitter (`NetConnection`), incoming/outgoing loss, choke (snapshots
the server skipped for our `rate` in the last ~64 snapshots), bytes per
second in and out, last and average snapshot size, prediction error count and
last error, server frame time (from the snapshot header), the server's
command buffer depth, the command lead, the interpolation delay in ms, whether
entities are extrapolating, and the newest snapshot tick. `stats()`
(`NetClientStats`) has the cumulative counters (snapshot size histogram,
stale / malformed / missing-base snapshots, commands, prediction per kind,
replays, smoothing snaps, interpolation, events, server-side
starved/lost/choked). `NetServer::client_info()` and `stats()` are the
server's view.

## 10. Client cvars

| Cvar | Default | Range | Meaning |
|---|---|---|---|
| `cl_interp_ratio` | 2 | 1–3 | Interpolation delay in snapshots |
| `cl_smooth_time` | 0.1 | 0–1 | Seconds over which prediction corrections are smoothed (0 = snap) |
| `cl_showerror` | 0 | 0–2 | Log prediction errors (1) and the first differing field (2) |
| `cl_predict` | 1 | 0–1 | Predict the local player (0: show the server state) |
| `cl_cmd_margin` | 1 | 0–8 | Target minimum depth of the server's command buffer (ticks) |
| `cl_snapshotrate` | 64 | 1–128 | Snapshots per second requested |
| `rate` | 96000 | 4000–1000000 | Downstream bytes per second the server may send |

`cl_net_config_from_cvars(cfg)` copies them into a `NetClientConfig`;
`NetClient` does it every frame when `use_cvars` is true.

## 11. Using the netcode

### 11.1 Rendering client

```cpp
game::cl_net_link();                       // registers the cl_* cvars
game::NetClient net;
game::NetClientConfig cfg;  cfg.name = "player";
net.init(cfg);                             // allocates; maps come from the VFS
grim::EnetTransport udp;  grim::FakeNetConditions fake(udp);   // net_fake* cvars
net.connect(fake, address);                // address: EnetTransport::resolve(host, 27500)

// every frame:
net.update(grim::time_seconds(), &input);  // input: a CmdSource; build_cmd once per command tick
if (net.state() == game::NetClientState::Active) {
    const game::LocalView& me = net.local_view();      // eye = me.origin + (0, 0, me.view_offset)
    for (u32 i = 0; i < net.entity_count(); ++i) draw(net.entity(i));
    for (const game::GameEvent& e : net.events()) play(e);
    for (u32 i = 0; i < net.predicted_event_count(); ++i) play_local(net.predicted_event(i));
    hud(net.net_graph());
}
```

The renderer loads its own copy of the map when `net.gamestate().map_name`
changes (or reuses `net.map()`, valid from `Primed` on). Mouse look should
update the view every frame; `build_cmd` writes the current angles into each
command. `CmdSource::build_cmd` must not block; it is called 0–8 times per
`update`.

### 11.2 Listen server (one process)

```cpp
grim::LoopbackHub hub;
grim::LoopbackTransport server_link(hub), client_link(hub);
server_link.listen(0, game::kMaxPlayers);
game::NetServer server;  server.start(server_link, game::NetServerConfig{});
game::sv_set_net_hook(&server);
net.connect(client_link, grim::NetAddress::loopback());
// per frame: if (sv_running()) sv_frame(); else server.poll_idle();  net.update(now, &input);
```

Either side can wrap its transport in `FakeNetConditions`. One `NetServer`
serves one transport, so a listen server that also accepts UDP clients needs
a transport that multiplexes loopback and ENet (future work).

### 11.3 Dedicated server

```text
spellstrike_ds [-port N] [-ip ADDR] [-nonet] -basedir DIR [-content DIR] +map ashford_gb [+net_fakelag 50 +net_fakeloss 2]
```

Without `-nonet` it listens on UDP `-port` (default `sv_port`, 27500) on
every interface (or the IPv4 address given with `-ip`) through
`EnetTransport` wrapped in `FakeNetConditions` and installs a `NetServer`;
between maps it keeps polling the clients. At exit it logs the tick timing
summary and a net line (connects, refused, disconnects, timeouts, protocol
errors, snapshots and bytes), then disconnects everyone.

### 11.4 Headless clients

```cpp
game::HeadlessConfig hc;
hc.net.name = "bot1";  hc.net.use_cvars = false;
hc.behavior = game::HeadlessBehavior::Route;  hc.seed = 7;   // Idle, Random, Route, Scripted
game::HeadlessClient* bot = grim::mem_new<game::HeadlessClient>(grim::MemTag::Network);
bot->init(hc);  bot->connect(transport, address);
// per frame: bot->update(now);
```

`Route` loads `maps/<map>.route.gdf` when a gamestate arrives and follows a
route with `RouteInput` (bunny-hopping on open stretches, side-stepping and
jumping when stuck); without routes it falls back to `Random`. `Scripted`
plays the steps added with `script().add(...)` in a loop.

## 12. Limits and future work

* Prediction covers movement, movers, item switches and fall damage. Spell
  casts, charges and knockback are not predicted yet (§8.5 predicted casts
  and projectiles with `predict_id` are Phase 2 work).
* Other characters are predicted only as hulls moving at their last known
  velocity; collisions with them mispredict and are smoothed (section 7.3).
* Lag compensation (`sv_lagcomp`, spells module) rewinds to `cmd.tick −
  cmd.interp_ticks + fire_fraction`; the netcode fills `tick` and
  `interp_ticks` as defined in 4.3.
* A snapshot holds at most 256 entities and 64 events; the server holds 128
  events per tick.
* One `NetServer` serves one transport; a listen server that also accepts
  UDP clients needs a transport multiplexer.
* No encryption or authentication beyond the handshake (Phase 4, §17).
