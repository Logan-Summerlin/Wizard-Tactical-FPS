# Netcode

The server decides everything; clients send what the player wants and predict their own movement and casts. Offline play
uses the same code over an in-process transport. Hosting a match is described in
[tools/package/HOSTING.md](../tools/package/HOSTING.md).

| Part | Code |
|---|---|
| Transports, connection, clock sync, simulated lag and loss | `engine/net` |
| Field tables and delta codec, messages, snapshots | `game/shared/net_fields.cpp`, `net_protocol.cpp`, `net_snapshot.cpp` |
| Server: connections, command buffer, relevancy, snapshots | `game/server/sv_net.cpp` |
| Lag compensation | `game/server/sv_lagcomp.cpp` |
| Client: prediction, reconciliation, interpolation | `game/client_net` |

## 1. Transports and connections

`net_transport` selects **GameNetworkingSockets** (`gns`, default: encrypted, address challenge, no proof of the host's
identity) or **ENet** (`enet`, plain UDP for private tests). Server and clients must use the same one. The third
transport is loopback, for the listen server and tests. `net_fakelag`, `net_fakeloss`, `net_fakejitter` and
`net_fakedup` disturb the outgoing traffic of any transport, one way, from a seeded generator.

`NetConnection` adds the handshake, 16-bit sequence numbers with acknowledgements, a reliable ordered channel and an
unreliable sequenced one, keepalive and timeout. Unreliable messages fit one 1,200-byte datagram.

Joining: Hello (protocol, build id, password) → Welcome → **gamestate** (map name and checksum, settings, config
strings, baselines) → the client loads the map → `begin` → snapshots. The build id and the protocol number must match,
because both sides need the same definitions; a refusal names both versions. Bump `kNetGameProtocol` whenever a message
changes. `sv_password` guards joining and `rcon_password` the remote console, which refuses unencrypted connections;
five wrong passwords block an address for a minute.

## 2. Server side

* **Commands.** Each packet carries the newest three commands, so one lost packet costs nothing. The server keeps a
  small buffer per client and runs exactly one command per tick; when the buffer is empty it repeats the last one
  (*starved*). It sanitises every value and rejects ticks from the future.
* **Snapshots.** After every tick each client gets a delta against the newest snapshot it acknowledged (ring of 32), at
  most 1,190 bytes and within its `rate`. What does not fit is sent later; both ends know exactly what the client holds.
  Events are repeated until a snapshot carrying them is acknowledged, so none are lost.
* **Fields** are described once, in the tables of `net_fields.cpp`: a replicated field needs an entry there and nothing
  else. Remote entities are quantised (origin 1/8 u); the player's own `PmoveState` is sent exactly, so prediction can
  continue from it bit for bit.
* **Relevancy.** A client receives teammates, movers, and whatever is potentially visible (PVS) from its eye. This is
  also the defence against wall hacks. A dead player gets what its living teammates can see, because it watches them.
  Marked enemies and barriers are always sent to those who may see them.
* **Lag compensation.** Hitscan, stream, beam and melee casts of humans are traced against the hit boxes at the time the
  caster saw, at most `sv_maxunlag` (0.2 s) back. Projectiles and bots' casts are not rewound. Chain jumps and aura
  pulses use the present.

## 3. Client side

* **Prediction** (`predict_player_cmd`) mirrors `GameWorld::run_player_cmd` and must be kept in step with it. It
  includes choosing an item, for which the gamestate carries the slot of every item. On each snapshot the client
  restores the server's state at the acknowledged command and replays the newer ones. Corrections fade out over
  `cl_smooth_time` (0.1 s). Hits, kills, gold and health are never predicted.
* **Command clock.** Commands should arrive just before the tick that runs them. The client steers its lead by the
  buffer depth the server reports in every snapshot header.
* **Interpolation.** Other entities are drawn two snapshots in the past (`cl_interp_ratio`), extrapolate for at most two
  ticks, then freeze. The teleport bit prevents interpolation across a jump.

**Expected prediction errors.** Alone, a player is predicted exactly at any latency; an error of kind `other` is a bug.
Errors of kind `character` are normal: they come from bodies touching, whose commands the client cannot know.
`cl_showerror 1` logs each error with its kind, `net_graph 3` shows the counters, `net_clients` and `status` the
server's view.

Known limits: the quick switch to the last item is confirmed by the server a round trip later; triggers (push, teleport)
are not predicted; standing on a wall that slides players off is predicted as standing; a listen server accepts no
remote clients.

## 4. Load check: `spike_netsim`

`spike_netsim` runs a real server and N headless clients that predict their movement, in one process, with simulated lag
and loss, and exits with 1 when its gate fails. It ships in the playtest package.

```bash
build/linux-gcc/bin/spike_netsim --clients 10 --seconds 30 --lag 50 --loss 2
```

* `--lag` is one way, so 50 means 100 ms round trip. `--bots N`, `--map`, `--jitter`, `--transport gns|enet|loopback`
  and `--showerror 1` vary the run; `--report FILE` writes the tables as Markdown.
* `--matrix` runs 0 ms / 0%, 100 ms / 2% and 200 ms / 5% in turn; only the middle row decides the exit status.
* `--connect <host[:port]>` puts the clients on an existing server instead of starting one.

The gate: every client connects and stays connected, prediction errors on less than 1% of the checked commands (contact
with other characters excluded), a server tick of at most 2 ms on average, at most 40 KB/s down per client. The timing
depends on the machine: do not run it next to a build.
